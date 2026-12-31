// discahead (src/native/read_ahead.h): a file read in sequence comes from the block a worker read ahead -- the same
// bytes as reading it in place, whatever the read sizes, jumps and the file's end; a jump, the first read and a big
// read are the caller's own; B3_DISC_AHEAD off: every read the caller's.
#include "test.h"

#include "read_ahead.h"

#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <chrono>
#include <thread>
#include <vector>

namespace {
namespace fs = std::filesystem;
using b3native::platform::disc::ReadAhead;

std::vector<std::uint8_t> pattern(std::size_t n) {
    std::vector<std::uint8_t> v(n);
    std::uint32_t x = 2463534242u;
    for (auto& b : v) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; b = std::uint8_t(x); }
    return v;
}

struct Fixture {
    fs::path dir = fs::path("build") / "test_read_ahead.d";
    fs::path file;
    std::vector<std::uint8_t> bytes = pattern(3 * 1024 * 1024 + 777);   // (not a whole number of blocks)
    b3asset::disc::File f;
    // (streamslow: a file's read-ahead state outlives its readers -- a test that counts what came from memory has a
    // file of its own)
    explicit Fixture(const char* name = "STREAM.RWS") : file(dir / name) {
        std::error_code ec;
        fs::remove_all(dir, ec);
        fs::create_directories(dir, ec);
        std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
        f.open(file);
    }
    ~Fixture() { std::error_code ec; fs::remove_all(dir, ec); }
};

// the reads (offset, size) through `ra`; true when every byte is the file's; `direct` counts the caller's reads
bool run(Fixture& x, ReadAhead& ra, const std::vector<std::pair<std::uint64_t, std::size_t>>& reads, int& direct) {
    bool same = true;
    for (const auto& [at, n] : reads) {
        std::vector<std::uint8_t> out(n, 0xEE);
        ra.read(x.f, "STREAM.RWS", x.bytes.size(), at, out.data(), n, [&](std::uint64_t o, void* d, std::size_t k) {
            ++direct;
            x.f.read_at(o, d, k);
        });
        same = same && std::equal(out.begin(), out.end(), x.bytes.begin() + std::ptrdiff_t(at));
    }
    return same;
}
}  // namespace

// (an_exit_during_a_slow_read_ahead's child: the first case, so that nothing else runs before it; nothing without
// B3_TEST_EXIT_CHILD)
TEST(the_exit_childs_part) {
    CHECK(true);   // (not the child: nothing to do here)
    if (!std::getenv("B3_TEST_EXIT_CHILD")) return;
    Fixture x;
    ReadAhead::set_enabled(1);
    ReadAhead ra;
    int direct = 0;
    run(x, ra, {{0, 16384}, {16384, 16384}}, direct);   // (the 3rd read from the disc: the worker's, held 5 s)
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    std::fflush(stdout);
    std::exit(0);
}

TEST(sequence_from_the_read_ahead) {
    Fixture x;
    CHECK(x.f.is_open());
    ReadAhead::set_enabled(1);
    ReadAhead ra;
    std::vector<std::pair<std::uint64_t, std::size_t>> reads;
    for (std::uint64_t at = 0; at < x.bytes.size(); at += 16384) reads.push_back({at, std::size_t(std::min<std::uint64_t>(16384, x.bytes.size() - at))});
    int direct = 0;
    CHECK(run(x, ra, reads, direct));
    const std::uint64_t seq = reads.size() - 1;   // (the first read is not in sequence)
    std::printf("  %zu reads of 16 KB: %llu from the read-ahead, %llu in place\n", reads.size(), static_cast<unsigned long long>(ra.hits()),
                static_cast<unsigned long long>(ra.misses()));
    CHECK(ra.hits() + ra.misses() == seq && direct == int(1 + ra.misses()));
    CHECK(ra.hits() >= seq / 2);   // (the worker keeps ahead: most reads are copies)
    CHECK(ra.report("STREAM.RWS").find("disc: STREAM.RWS: " + std::to_string(seq) + " reads in sequence") == 0);
    ReadAhead::set_enabled(-1);
}

TEST(jumps_sizes_and_the_end) {
    Fixture x;
    ReadAhead::set_enabled(1);
    ReadAhead ra;
    // odd sizes in sequence, a jump back, a jump forward, a read past a held block, a big read, the file's last bytes
    std::vector<std::pair<std::uint64_t, std::size_t>> reads = {{0, 100}, {100, 5000}, {5100, 1}, {5101, 70000}, {75101, 3000},
                                                                  {1000, 2048}, {3048, 2048}, {2000000, 4096}, {2004096, 4096},
                                                                  {2008192, ReadAhead::kBig + 1}, {2008192 + ReadAhead::kBig + 1, 512}};
    const std::uint64_t tail = x.bytes.size() - 1500;
    reads.push_back({tail - 2500, 2500});
    reads.push_back({tail, 1500});
    int direct = 0;
    CHECK(run(x, ra, reads, direct));
    CHECK(ra.hits() + ra.reopened() + std::uint64_t(direct) == reads.size());   // (every read: a copy or the caller's)
    CHECK(ra.report("STREAM.RWS").empty());   // (fewer than 64 in sequence: no line)
    ReadAhead::set_enabled(-1);
}

// streamslow: the file's state outlives its reader -- a new reader of the same file (the race's music opens its file
// again every few seconds) has its header and the block held from memory, not read in place on the game's path
TEST(a_reopen_reads_its_header_and_block_from_memory) {
    Fixture x("REOPEN.RWS");
    ReadAhead::set_enabled(1);
    int direct = 0;
    {
        ReadAhead first;
        std::vector<std::pair<std::uint64_t, std::size_t>> reads = {{0, 2048}};
        for (std::uint64_t at = 1000000; at < 1000000 + 40 * 16384; at += 16384) reads.push_back({at, 16384});
        CHECK(run(x, first, reads, direct));
    }
    // Reopen immediately. A pending read covering the requested bytes must also be a hit.
    ReadAhead again;
    int direct2 = 0;
    // the header, then a seek to where the last reader stopped (the block held runs on from there: what was read is
    // dropped as a block comes), then on in sequence: every one from memory
    CHECK(run(x, again, {{0, 2048}, {1000000 + 40 * 16384, 16384}, {1000000 + 41 * 16384, 16384}, {1000000 + 42 * 16384, 16384}}, direct2));
    CHECK(direct2 == 0 && again.reopened() == 2 && again.hits() == 2);
    // the place first read out of sequence (a song's start), long since dropped from the block: from memory too
    ReadAhead third;
    int direct3 = 0;
    CHECK(run(x, third, {{0, 2048}, {1000000, 16384}}, direct3));
    CHECK(direct3 == 0 && third.reopened() == 2);
    ReadAhead::set_enabled(-1);
}

// streamslow: the exit while a read ahead is slow (5 s: B3NATIVE_TEST_SLOW_READ) neither waits for it nor touches what
// is gone: this program run again as a child that starts such a read and exits at once
TEST(an_exit_during_a_slow_read_ahead) {
    const auto t0 = std::chrono::steady_clock::now();
    std::error_code ec;
    const std::string self = fs::read_symlink("/proc/self/exe", ec).string();   // (in system()'s shell /proc/self is the shell)
    CHECK(!self.empty());
    const int rc = std::system(("B3_TEST_EXIT_CHILD=1 B3NATIVE_TEST_SLOW_READ=STREAM.RWS:3:5000 '" + self + "' > build/test_read_ahead.child.txt 2>&1 < /dev/null").c_str());
    const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::ifstream in("build/test_read_ahead.child.txt");
    const std::string log((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::printf("  the child: exit %d after %.2f s\n", rc, s);
    CHECK(rc == 0 && s < 2.0 && log.find("held 5000 ms") != std::string::npos);
    std::remove("build/test_read_ahead.child.txt");
}

// streamslow: a warmed file's start (a movie's: ReadAhead::warm with a lead) comes from memory, a big first read too
TEST(a_warm_start_from_memory) {
    Fixture x;
    ReadAhead::set_enabled(1);
    const std::string name = "WARM.M2V";
    const fs::path p = x.dir / name;
    std::ofstream(p, std::ios::binary).write(reinterpret_cast<const char*>(x.bytes.data()), std::streamsize(x.bytes.size()));
    b3asset::disc::File f;
    CHECK(f.open(p));
    ReadAhead::warm(f, name, x.bytes.size(), 600 * 1024);
    std::this_thread::sleep_for(std::chrono::milliseconds(300));   // (the worker's read in)
    ReadAhead ra;
    int direct = 0;
    for (const auto& [at, n] : std::vector<std::pair<std::uint64_t, std::size_t>>{{0, 512 * 1024}, {512 * 1024, 65536}}) {
        std::vector<std::uint8_t> out(n);
        ra.read(f, name, x.bytes.size(), at, out.data(), n, [&](std::uint64_t o, void* d, std::size_t k) { ++direct; f.read_at(o, d, k); });
        CHECK(std::equal(out.begin(), out.end(), x.bytes.begin() + std::ptrdiff_t(at)));
    }
    CHECK(direct == 0);
    ReadAhead::set_enabled(-1);
}

// streamslow (review): the last reader of a file gone, its handle goes too (the player may replace or delete the file,
// or remove its drive): no descriptor of this process points at it; the next reader has the bytes kept and opens it again
namespace {
int fds_on(const fs::path& p) {
    int n = 0;
    std::error_code ec;
    const fs::path want = fs::weakly_canonical(p, ec);
    for (const auto& e : fs::directory_iterator("/proc/self/fd", ec)) {
        std::error_code e2;
        if (fs::read_symlink(e.path(), e2) == want) ++n;
    }
    return n;
}
}  // namespace
TEST(the_last_reader_lets_the_file_go) {
    ReadAhead::set_enabled(1);
    Fixture x("HANDLE.RWS");
    x.f.close();   // (the fixture's own)
    {
        b3asset::disc::File f;
        CHECK(f.open(x.file));
        ReadAhead ra;
        int direct = 0;
        std::vector<std::uint8_t> out(4096);
        ra.read(f, "HANDLE.RWS", x.bytes.size(), 0, out.data(), out.size(), [&](std::uint64_t o, void* d, std::size_t k) { ++direct; f.read_at(o, d, k); });
        ra.read(f, "HANDLE.RWS", x.bytes.size(), 4096, out.data(), out.size(), [&](std::uint64_t o, void* d, std::size_t k) { ++direct; f.read_at(o, d, k); });
        std::this_thread::sleep_for(std::chrono::milliseconds(300));   // (the worker's block in, its copy of the file gone)
    }
    CHECK(fds_on(x.file) == 0);
    b3asset::disc::File g;
    CHECK(g.open(x.file));
    ReadAhead again;
    int direct = 0;
    std::vector<std::uint8_t> out(4096);
    again.read(g, "HANDLE.RWS", x.bytes.size(), 0, out.data(), out.size(), [&](std::uint64_t o, void* d, std::size_t k) { ++direct; g.read_at(o, d, k); });
    CHECK(direct == 0 && std::equal(out.begin(), out.end(), x.bytes.begin()));   // (the header from memory)
    again.read(g, "HANDLE.RWS", x.bytes.size(), 2000000, out.data(), out.size(), [&](std::uint64_t o, void* d, std::size_t k) { ++direct; g.read_at(o, d, k); });
    CHECK(direct == 1 && std::equal(out.begin(), out.end(), x.bytes.begin() + 2000000));   // (elsewhere: read, the file open again)
    ReadAhead::set_enabled(-1);
}

// streamslow (review): read, close, the file replaced by another of the same size, opened again: the new bytes (the
// kept state's key has the file's last change)
TEST(a_replaced_file_is_read_anew) {
    ReadAhead::set_enabled(1);
    Fixture x("REPLACED.RWS");
    x.f.close();
    std::vector<std::uint8_t> out(4096);
    {
        b3asset::disc::File f;
        CHECK(f.open(x.file));
        ReadAhead ra;
        ra.read(f, "REPLACED.RWS", x.bytes.size(), 0, out.data(), out.size(), [&](std::uint64_t o, void* d, std::size_t k) { f.read_at(o, d, k); });
        CHECK(std::equal(out.begin(), out.end(), x.bytes.begin()));
    }
    std::vector<std::uint8_t> other(x.bytes.size());
    for (std::size_t i = 0; i < other.size(); ++i) other[i] = std::uint8_t(x.bytes[i] ^ 0x5A);
    const auto before = fs::last_write_time(x.file);
    std::ofstream(x.file, std::ios::binary | std::ios::trunc).write(reinterpret_cast<const char*>(other.data()), std::streamsize(other.size()));
    if (fs::last_write_time(x.file) == before)   // (a file system whose clock did not move: as a copy two seconds later would)
        fs::last_write_time(x.file, before + std::chrono::seconds(2));
    b3asset::disc::File g;
    CHECK(g.open(x.file));
    ReadAhead again;
    int direct = 0;
    again.read(g, "REPLACED.RWS", other.size(), 0, out.data(), out.size(), [&](std::uint64_t o, void* d, std::size_t k) { ++direct; g.read_at(o, d, k); });
    CHECK(direct == 1 && std::equal(out.begin(), out.end(), other.begin()));   // (not the old header from memory)
    ReadAhead::set_enabled(-1);
}

TEST(off_every_read_in_place) {
    Fixture x;
    ReadAhead::set_enabled(0);
    ReadAhead ra;
    std::vector<std::pair<std::uint64_t, std::size_t>> reads;
    for (std::uint64_t at = 0; at < 1024 * 1024; at += 8192) reads.push_back({at, 8192});
    int direct = 0;
    CHECK(run(x, ra, reads, direct));
    CHECK(direct == int(reads.size()) && ra.hits() == 0 && ra.misses() == 0);
    ReadAhead::set_enabled(-1);
}

TEST(a_closed_reader_leaves_its_worker_safe) {
    Fixture x;
    ReadAhead::set_enabled(1);
    for (int k = 0; k < 50; ++k) {   // (the reader dropped with a worker reading: the worker holds its own state)
        ReadAhead ra;
        int direct = 0;
        CHECK(run(x, ra, {{0, 4096}, {4096, 4096}}, direct));
    }
    ReadAhead::set_enabled(-1);
}

TEST_MAIN("read_ahead (src/native/read_ahead.h: discahead)")
