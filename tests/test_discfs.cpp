// test_discfs -- the disc's files from a folder or a disc image (include/b3asset/discfs.h, iso1). Synthetic ISO 9660
// images written here under build/ (no disc data): nested and mixed-case names, ";1" versions, a file without an
// extension, a directory over two sectors, a multi-extent file, a file past 4 GB in a sparse image, the same volume as
// raw 2352-byte sectors (.bin), concurrent reads; and the host folder path the extracted disc uses.
//
// Optional real check (not part of `make test`: it reads the whole disc): B3_TEST_ISO=<the retail .iso> and
// B3_TEST_ISO_DIR=<the extracted disc folder>: every file of the folder is in the image with the same bytes.
#include "b3asset/discfs.h"
#include "b3asset/language.h"   // 1.0.1: language packs on a disc folder
#include "b3asset/usprogram.h"  // eudisc: the US program from a European one
#include "b3settings/i18n.h"   // discfix: every language the port has (start_words_every_language)
#include "../tools/native/start_words.h"   // discfix
#include "../src/b3asset/reader_pool.h"   // readfix2 [6]
#include <thread>
#include "../tools/native/box_language.h"   // langfix (review)
#include "../tools/native/stop_detail.h"
#include <stdexcept>
#include "test.h"
#include "chd_writer.h"   // chd1
#include "iso_writer.h"

#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <algorithm>
#include <iterator>
#include <map>
#include <thread>
#ifndef _WIN32
#include <unistd.h>   // fsrobust2: geteuid
#endif

namespace fs = std::filesystem;
namespace disc = b3asset::disc;

namespace {

// A folder on a case-sensitive disk (Linux) or not (macOS / Windows defaults: two names that differ only in case are
// one file there)
bool case_sensitive_dir(const fs::path& dir) {
    std::error_code ec;
    fs::create_directories(dir, ec);
    { std::ofstream(dir / "cs_probe") << "1"; }
    const bool sensitive = !fs::exists(dir / "CS_PROBE", ec);
    fs::remove(dir / "cs_probe", ec);
    return sensitive;
}


const fs::path kDir = "build/test_discfs.d";

// the bytes of a test file: a pattern of its seed and offset (every byte position distinct enough)
std::uint8_t pat(std::uint32_t seed, std::uint64_t k) { return std::uint8_t((k * 131 + seed * 7 + (k >> 11) * 17 + (k >> 24)) & 0xFF); }
std::vector<std::uint8_t> pattern(std::uint32_t seed, std::size_t n) {
    std::vector<std::uint8_t> v(n);
    for (std::size_t k = 0; k < n; ++k) v[k] = pat(seed, k);
    return v;
}

// ---- a minimal ISO 9660 writer (cooked 2048-byte sectors) ----
struct Iso {
    std::map<std::uint64_t, std::vector<std::uint8_t>> sectors;   // LBA -> 2048 bytes (the rest of the image: zeros)
    std::uint32_t next = 24;                                      // the next free LBA
    std::uint32_t alloc(std::uint64_t bytes) {
        const std::uint32_t at = next;
        next += std::uint32_t((bytes + 2047) / 2048);
        return at;
    }
    void put(std::uint64_t lba, const std::uint8_t* d, std::size_t n) {
        for (std::size_t o = 0; o < n; o += 2048) {
            auto& s = sectors[lba + o / 2048];
            s.resize(2048);
            std::memcpy(s.data(), d + o, std::min<std::size_t>(2048, n - o));
        }
    }
};
void le32(std::uint8_t* p, std::uint32_t v) { for (int k = 0; k < 4; ++k) p[k] = std::uint8_t(v >> (8 * k)); }
void be32(std::uint8_t* p, std::uint32_t v) { for (int k = 0; k < 4; ++k) p[3 - k] = std::uint8_t(v >> (8 * k)); }
std::vector<std::uint8_t> record(const std::string& name, std::uint32_t lba, std::uint32_t size, std::uint8_t flags) {
    const std::size_t nlen = name.size(), len = 33 + nlen + (nlen % 2 == 0 ? 1 : 0);
    std::vector<std::uint8_t> r(len, 0);
    r[0] = std::uint8_t(len);
    le32(&r[2], lba);
    be32(&r[6], lba);
    le32(&r[10], size);
    be32(&r[14], size);
    r[25] = flags;
    r[28] = 1;   // volume sequence number
    r[31] = 1;
    r[32] = std::uint8_t(nlen);
    std::memcpy(&r[33], name.data(), nlen);
    return r;
}
// a directory's extent from its records ("." and ".." first); records never cross a sector
std::vector<std::uint8_t> dir_bytes(const std::vector<std::vector<std::uint8_t>>& recs) {
    std::vector<std::uint8_t> d;
    for (const auto& r : recs) {
        if (d.size() % 2048 + r.size() > 2048) d.resize((d.size() / 2048 + 1) * 2048, 0);
        d.insert(d.end(), r.begin(), r.end());
    }
    d.resize((d.size() + 2047) / 2048 * 2048, 0);
    return d;
}

struct Spec {
    std::map<std::string, std::vector<std::uint8_t>> files;   // expected contents by path ("DATA/GLOBAL.TXD")
    std::uint64_t far_lba = 0;                                // the far file's LBA (sparse image), 0: none
};

// The test volume: / {SYSTEM.CNF, SLUS_210.50, Mixed.Txt, NOEXT., DATA/ (two sectors), TRACKS/EU/C1_V1/
// {STATIC.DAT, STREAMED.DAT}, MULTI.BIN (three extents)} (DATA: 52 files), and with `far` FAR.DAT at LBA 0x240000 (byte offset 4.5 GB)
Iso build(Spec& spec, bool far, bool odd = false) {
    Iso iso;
    const std::uint32_t root = 18, data = 19 /* 2 sectors */, tracks = 21, eu = 22, c1 = 23;
    auto file = [&](const std::string& path, std::uint32_t seed, std::size_t n) {
        auto bytes = pattern(seed, n);
        const std::uint32_t lba = iso.alloc(n);
        iso.put(lba, bytes.data(), bytes.size());
        spec.files[path] = bytes;
        return std::pair<std::uint32_t, std::uint32_t>(lba, std::uint32_t(n));
    };
    const auto cnf = file("SYSTEM.CNF", 1, 60), elf = file("SLUS_210.50", 2, 70000), mixed = file("Mixed.Txt", 3, 5),
               noext = file("NOEXT", 4, 2048), st = file("TRACKS/EU/C1_V1/STATIC.DAT", 5, 3000),
               sm = file("TRACKS/EU/C1_V1/STREAMED.DAT", 6, 9000), empty = file("DATA/EMPTY.BIN", 7, 0);
    // a multi-extent file: three extents of 4096, 2048 and 1000 bytes, not contiguous
    std::vector<std::uint8_t> multi = pattern(8, 4096 + 2048 + 1000);
    const std::uint32_t m1 = iso.alloc(4096);
    iso.alloc(2048);   // a gap
    const std::uint32_t m2 = iso.alloc(2048), m3 = iso.alloc(1000);
    iso.put(m1, multi.data(), 4096);
    iso.put(m2, multi.data() + 4096, 2048);
    iso.put(m3, multi.data() + 6144, 1000);
    spec.files["MULTI.BIN"] = multi;
    std::vector<std::vector<std::uint8_t>> rr = {record(std::string(1, '\0'), root, 2048, 2), record(std::string(1, '\1'), root, 2048, 2),
        record("SYSTEM.CNF;1", cnf.first, cnf.second, 0), record("SLUS_210.50;1", elf.first, elf.second, 0),
        record("Mixed.Txt;1", mixed.first, mixed.second, 0), record("NOEXT.;1", noext.first, noext.second, 0),
        record("DATA", data, 4096, 2), record("TRACKS", tracks, 2048, 2),
        record("MULTI.BIN;1", m1, 4096, 0x80), record("MULTI.BIN;1", m2, 2048, 0x80), record("MULTI.BIN;1", m3, 1000, 0)};
    if (far) {
        spec.far_lba = 0x240000;
        auto bytes = pattern(9, 100000);
        iso.put(spec.far_lba, bytes.data(), bytes.size());
        spec.files["FAR.DAT"] = bytes;
        rr.push_back(record("FAR.DAT;1", std::uint32_t(spec.far_lba), 100000, 0));
    }
    if (odd) {   // fsrobust: names a real disc never has: a byte >= 0x80 (read as Latin-1: CAFÉ) and a separator (left out)
        const auto cafe = file("CAF\xC3\x89.TXT", 11, 300);
        rr.push_back(record("CAF\xC9.TXT;1", cafe.first, cafe.second, 0));
        rr.push_back(record("A/B.TXT;1", cafe.first, cafe.second, 0));
        rr.push_back(record("A\\C.TXT;1", cafe.first, cafe.second, 0));
    }
    std::vector<std::vector<std::uint8_t>> dr = {record(std::string(1, '\0'), data, 4096, 2), record(std::string(1, '\1'), root, 2048, 2),
                                                 record("EMPTY.BIN;1", empty.first, 0, 0)};
    for (int k = 0; k < 50; ++k) {   // long names: the directory needs two sectors
        char n[40];
        std::snprintf(n, sizeof n, "FILE_WITH_A_LONG_NAME_%02d.DAT", k);
        const auto f = file(std::string("DATA/") + n, 100 + k, 10 + k);
        dr.push_back(record(std::string(n) + ";1", f.first, f.second, 0));
    }
    const auto gt = file("DATA/GLOBAL.TXD", 10, 5000);
    dr.push_back(record("GLOBAL.TXD;1", gt.first, gt.second, 0));
    const auto rd = dir_bytes(rr), dd = dir_bytes(dr);
    CHECK(dd.size() == 4096);
    if (dd.size() != 4096) std::printf("  (DATA's directory is %zu bytes, not 2 sectors)\n", dd.size());
    iso.put(root, rd.data(), rd.size());
    iso.put(data, dd.data(), dd.size());
    const auto td = dir_bytes({record(std::string(1, '\0'), tracks, 2048, 2), record(std::string(1, '\1'), root, 2048, 2), record("EU", eu, 2048, 2)});
    const auto ed = dir_bytes({record(std::string(1, '\0'), eu, 2048, 2), record(std::string(1, '\1'), tracks, 2048, 2), record("C1_V1", c1, 2048, 2)});
    const auto cd = dir_bytes({record(std::string(1, '\0'), c1, 2048, 2), record(std::string(1, '\1'), eu, 2048, 2),
                               record("STATIC.DAT;1", st.first, st.second, 0), record("STREAMED.DAT;1", sm.first, sm.second, 0)});
    iso.put(tracks, td.data(), td.size());
    iso.put(eu, ed.data(), ed.size());
    iso.put(c1, cd.data(), cd.size());
    // the volume descriptors: the primary one (logical block size 2048, the root's record), then the terminator
    std::vector<std::uint8_t> pvd(2048, 0), term(2048, 0);
    pvd[0] = 1;
    std::memcpy(&pvd[1], "CD001", 5);
    pvd[6] = 1;
    std::memcpy(&pvd[40], "B3TEST", 6);
    le32(&pvd[80], far ? 0x240000 + 64 : iso.next);
    pvd[128] = 0x00; pvd[129] = 0x08; pvd[130] = 0x08; pvd[131] = 0x00;
    const auto rootrec = record(std::string(1, '\0'), root, 2048, 2);
    std::memcpy(&pvd[156], rootrec.data(), 34);
    term[0] = 255;
    std::memcpy(&term[1], "CD001", 5);
    term[6] = 1;
    iso.put(16, pvd.data(), 2048);
    iso.put(17, term.data(), 2048);
    return iso;
}

// the image as a file: cooked (2048) or raw (2352, mode 1 or mode 2 form 1); sparse where nothing is written
bool write_image(const Iso& iso, const fs::path& path, int raw_mode) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    const std::uint64_t stride = raw_mode ? 2352 : 2048, off = raw_mode == 1 ? 16 : raw_mode == 2 ? 24 : 0;
    std::uint64_t last = 0;
    for (const auto& [lba, s] : iso.sectors) {
        f.seekp(std::streamoff(lba * stride));
        if (raw_mode) {
            std::uint8_t hdr[24] = {0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0};
            hdr[15] = std::uint8_t(raw_mode);
            f.write(reinterpret_cast<const char*>(hdr), std::streamsize(off));
        }
        f.write(reinterpret_cast<const char*>(s.data()), 2048);
        if (raw_mode) {
            const std::vector<char> tail(stride - off - 2048, 0);   // EDC / ECC (not checked by readers)
            f.write(tail.data(), std::streamsize(tail.size()));
        }
        last = std::max(last, lba);
    }
    // the raw images need a sync at sector 16 only; pad the cooked image to its last sector
    return bool(f);
}

void check_volume(const fs::path& img, const Spec& spec, const char* what) {
    std::printf("  [%s] %s\n", what, img.string().c_str());
    CHECK(disc::is_image(img));
    CHECK(disc::is_dir(img));
    CHECK(disc::is_dir(img / "DATA"));
    CHECK(disc::is_dir(img / "data"));
    CHECK(disc::is_dir(img / "Tracks" / "eu" / "C1_v1"));
    CHECK(!disc::is_dir(img / "SYSTEM.CNF"));
    CHECK(disc::is_file(img / "SYSTEM.CNF"));
    CHECK(disc::is_file(img / "system.cnf"));
    CHECK(disc::exists(img / "SYSTEM.CNF;1") == false);   // ";1" is not part of the name
    CHECK(disc::is_file(img / "mixed.txt"));
    CHECK(disc::is_file(img / "NOEXT"));
    CHECK(!disc::exists(img / "NOPE"));
    CHECK(!disc::exists(img / "DATA" / "NOPE" / "X"));
    for (const auto& [path, bytes] : spec.files) {
        std::vector<std::uint8_t> got;
        const bool ok = disc::read_file(img / path, got);
        CHECK(ok);
        CHECK(got == bytes);
        CHECK(disc::file_size(img / path) == std::int64_t(bytes.size()));
        if (!ok || got != bytes) std::printf("    %s: %s, %zu bytes of %zu\n", path.c_str(), ok ? "differs" : "not read", got.size(), bytes.size());
    }
    CHECK(disc::file_size(img / "DATA") == -1);
    // a backslash below the image, as a Windows path
    std::vector<std::uint8_t> g;
    CHECK(disc::read_file(img.string() + "/data\\global.txd", g) && g == spec.files.at("DATA/GLOBAL.TXD"));
    // listings: the names as on the disc
    std::vector<std::string> names;
    for (const auto& e : disc::list_dir(img)) names.push_back(e.name + (e.dir ? "/" : ""));
    std::vector<std::string> want = {"SYSTEM.CNF", "SLUS_210.50", "Mixed.Txt", "NOEXT", "DATA/", "TRACKS/", "MULTI.BIN"};
    if (spec.far_lba) want.push_back("FAR.DAT");
    CHECK(names == want);
    CHECK(disc::list_dir(img / "data").size() == 52);
    CHECK(disc::list_dir(img / "tracks/eu/c1_v1").size() == 2);
    CHECK(disc::list_dir(img / "SYSTEM.CNF").empty());
    for (const auto& e : disc::list_dir(img / "tracks" / "eu")) CHECK(e.path == img / "tracks" / "eu" / "C1_V1");
    CHECK(disc::resolve_ci(img, "tracks/eu/c1_v1/static.dat") == img / "TRACKS" / "EU" / "C1_V1" / "STATIC.DAT");
    CHECK(disc::resolve_ci(img, "\\DATA\\Global.Txd") == img / "DATA" / "GLOBAL.TXD");
    CHECK(disc::resolve_ci(img, "DATA/../SYSTEM.CNF").empty());
    CHECK(disc::resolve_ci(img, "DATA/MISSING").empty());
    // File: reads at offsets, across the multi-extent file's extents, past the end
    disc::File f;
    CHECK(f.open(img / "multi.bin"));
    CHECK(f.size() == 7144);
    const auto& m = spec.files.at("MULTI.BIN");
    for (std::uint64_t at : {0ull, 1ull, 4095ull, 4096ull, 6000ull, 6143ull, 6144ull, 7143ull}) {
        std::uint8_t buf[3000];
        const std::int64_t n = f.read_at(at, buf, sizeof buf);
        const std::uint64_t want_n = std::min<std::uint64_t>(sizeof buf, 7144 - at);
        CHECK(n == std::int64_t(want_n));
        CHECK(n > 0 && std::memcmp(buf, m.data() + at, std::size_t(n)) == 0);
    }
    std::uint8_t one;
    CHECK(f.read_at(7144, &one, 1) == 0);
    CHECK(!disc::File().open(img / "DATA"));
    // concurrent readers on one File and on others (the game thread and the renderer's)
    std::atomic<int> bad{0};
    std::vector<std::thread> th;
    for (int t = 0; t < 8; ++t)
        th.emplace_back([&, t] {
            disc::File own;
            if (!own.open(img / "SLUS_210.50")) { ++bad; return; }
            const auto& e = spec.files.at("SLUS_210.50");
            std::uint64_t x = 0x9E3779B97F4A7C15ull * std::uint64_t(t + 1);
            for (int k = 0; k < 400; ++k) {
                x ^= x << 13; x ^= x >> 7; x ^= x << 17;
                const std::uint64_t at = x % e.size();
                std::uint8_t buf[5000];
                const disc::File& use = (k & 1) ? own : f;
                if (&use == &f) {
                    const std::int64_t n = f.read_at(at % 7144, buf, 1000);
                    if (n <= 0 || std::memcmp(buf, m.data() + at % 7144, std::size_t(n)) != 0) ++bad;
                } else {
                    const std::int64_t n = own.read_at(at, buf, sizeof buf);
                    if (n <= 0 || std::memcmp(buf, e.data() + at, std::size_t(n)) != 0) ++bad;
                }
            }
        });
    for (auto& x : th) x.join();
    CHECK(bad == 0);
}

}  // namespace

TEST(cooked_iso) {
    fs::create_directories(kDir);
    Spec spec;
    const Iso iso = build(spec, false);
    CHECK(write_image(iso, kDir / "small.iso", 0));
    check_volume(kDir / "small.iso", spec, "2048-byte sectors");
}

TEST(raw_bin_mode1_and_mode2) {
    Spec spec;
    const Iso iso = build(spec, false);
    CHECK(write_image(iso, kDir / "small_m1.bin", 1));
    check_volume(kDir / "small_m1.bin", spec, "2352-byte sectors, mode 1");
    CHECK(write_image(iso, kDir / "small_m2.bin", 2));
    check_volume(kDir / "small_m2.bin", spec, "2352-byte sectors, mode 2 form 1");
}

TEST(file_past_4gb) {
    Spec spec;
    const Iso iso = build(spec, true);
    const fs::path p = kDir / "sparse.iso";
    CHECK(write_image(iso, p, 0));
    std::error_code ec;
    CHECK(fs::file_size(p, ec) > (4ull << 30));
    check_volume(p, spec, "a file at 4.5 GB (sparse)");
    fs::remove(p, ec);
}

// ---- chd1: CHD images (tests/chd_writer.h) of the same volume ----
namespace {
std::vector<std::uint8_t> file_bytes(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
bool put_file(const fs::path& p, const std::vector<std::uint8_t>& b) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
    return bool(f);
}
// the cooked .iso of the test volume (small.iso) and its files
const std::vector<std::uint8_t>& cooked(Spec& spec) {
    static Spec s;
    static std::vector<std::uint8_t> bytes;
    if (bytes.empty()) {
        fs::create_directories(kDir);
        CHECK(write_image(build(s, false), kDir / "chd_src.iso", 0));
        bytes = file_bytes(kDir / "chd_src.iso");
    }
    spec = s;
    return bytes;
}
// every file of the CHD has the bytes the .iso path gives
void same_as_iso(const fs::path& chd, const Spec& spec) {
    const fs::path iso = kDir / "chd_src.iso";
    int n = 0;
    std::function<void(const fs::path&)> walk = [&](const fs::path& rel) {
        for (const disc::Entry& e : disc::list_dir(rel.empty() ? iso : iso / rel)) {
            if (e.dir) { walk(rel / e.name); continue; }
            std::vector<std::uint8_t> a, b;
            CHECK(disc::read_file(iso / rel / e.name, a));
            const bool ok = disc::read_file(chd / rel / e.name, b);
            CHECK(ok && a == b);
            if (!ok || a != b) std::printf("    %s differs from the .iso's\n", (rel / e.name).generic_string().c_str());
            ++n;
        }
    };
    walk("");
    CHECK(n == int(spec.files.size()));
}
// a CD's data (frames of 2448 bytes): `before` frames of an audio track first (0: none), then the data track (its
// pregap frames stored first when `pregap`), each track padded to 4 frames as chdman writes it
std::vector<std::uint8_t> cd_data(const std::vector<std::uint8_t>& iso, const std::string& type, std::uint32_t before, std::uint32_t pregap,
                                  chdtest::Options& o, bool old_tags = false) {
    std::vector<std::uint8_t> d;
    o.unitbytes = 2448;
    o.hunkbytes = 8 * 2448;
    int track = 1;
    if (before) {
        d.resize(std::size_t((before + 3) / 4 * 4) * 2448, 0x11);
        o.metadata.push_back({"CHT2", "TRACK:1 TYPE:AUDIO SUBTYPE:NONE FRAMES:" + std::to_string(before) + " PREGAP:0 PGTYPE:MODE1 PGSUB:NONE POSTGAP:0"});
        ++track;
    }
    d.resize(d.size() + std::size_t(pregap) * 2448, 0x22);   // the pregap's frames (not the volume)
    const std::vector<std::uint8_t> frames = chdtest::cd_frames(iso, type);
    d.insert(d.end(), frames.begin(), frames.end());
    const std::uint32_t n = pregap + std::uint32_t(frames.size() / 2448);
    if (old_tags)
        o.metadata.push_back({"CHTR", "TRACK:" + std::to_string(track) + " TYPE:" + type + " SUBTYPE:NONE FRAMES:" + std::to_string(n)});
    else
        o.metadata.push_back({"CHT2", "TRACK:" + std::to_string(track) + " TYPE:" + type + " SUBTYPE:RW FRAMES:" + std::to_string(n) +
                                          " PREGAP:" + std::to_string(pregap) + " PGTYPE:" + (pregap ? "V" : "") + type + " PGSUB:RW POSTGAP:0"});
    d.resize(d.size() + std::size_t((4 - n % 4) % 4) * 2448, 0);
    return d;
}
}  // namespace

TEST(chd_dvd) {
    // chdman createdvd: the cooked image in hunks; a plain map (no compressor) and a compressed one (zlib hunks, stored
    // hunks, repeats of an earlier hunk)
    Spec spec;
    const std::vector<std::uint8_t>& iso = cooked(spec);
    chdtest::Options plain;
    plain.hunkbytes = 4096;
    CHECK(put_file(kDir / "dvd_plain.chd", chdtest::write(iso, plain).bytes));
    CHECK(disc::is_chd(kDir / "dvd_plain.chd") && !disc::is_chd(kDir / "chd_src.iso"));
    check_volume(kDir / "dvd_plain.chd", spec, "CHD, DVD, uncompressed");
    same_as_iso(kDir / "dvd_plain.chd", spec);
    chdtest::Options z;
    z.codec = chdtest::Codec::kZlib;
    z.hunkbytes = 8192;
    z.metadata.push_back({"DVD ", ""});
    const chdtest::Image zi = chdtest::write(iso, z);
    CHECK(zi.bytes.size() < iso.size() / 2);   // the pattern files and the zero sectors compress
    CHECK(put_file(kDir / "dvd_zlib.iso", zi.bytes));   // a CHD by its magic, whatever its name
    check_volume(kDir / "dvd_zlib.iso", spec, "CHD, DVD, zlib (named .iso)");
    same_as_iso(kDir / "dvd_zlib.iso", spec);
    CHECK(disc::image_error(kDir / "dvd_zlib.iso").empty());
}

TEST(chd_cd) {
    // chdman createcd: frames of 2352 + 96 bytes, the volume on the data track (MODE1 / MODE2 form 1 user data, as a
    // raw .bin's); cdzl hunks and a plain map; an audio track before it, a pregap stored in the file, the old track tag
    Spec spec;
    const std::vector<std::uint8_t>& iso = cooked(spec);
    struct Case { const char* name; const char* type; chdtest::Codec codec; std::uint32_t before, pregap; bool old_tags; };
    for (const Case& c : {Case{"cd_m2raw.chd", "MODE2_RAW", chdtest::Codec::kCdZlib, 0, 0, false},
                          Case{"cd_m1raw.chd", "MODE1_RAW", chdtest::Codec::kCdZlib, 0, 0, false},
                          Case{"cd_m1.chd", "MODE1", chdtest::Codec::kNone, 0, 0, true},
                          Case{"cd_m2.chd", "MODE2", chdtest::Codec::kCdZlib, 0, 0, false},
                          Case{"cd_audio_first.chd", "MODE2_RAW", chdtest::Codec::kNone, 5, 0, false},
                          Case{"cd_pregap.chd", "MODE1_RAW", chdtest::Codec::kCdZlib, 13, 150, false}}) {
        chdtest::Options o;
        o.codec = c.codec;
        const std::vector<std::uint8_t> data = cd_data(iso, c.type, c.before, c.pregap, o, c.old_tags);
        CHECK(put_file(kDir / c.name, chdtest::write(data, o).bytes));
        check_volume(kDir / c.name, spec, c.name);
        same_as_iso(kDir / c.name, spec);
    }
    // a CD with only an audio track: no data track, no disc image
    chdtest::Options a;
    a.unitbytes = 2448;
    a.hunkbytes = 8 * 2448;
    a.metadata.push_back({"CHT2", "TRACK:1 TYPE:AUDIO SUBTYPE:NONE FRAMES:40 PREGAP:0 PGTYPE:MODE1 PGSUB:NONE POSTGAP:0"});
    CHECK(put_file(kDir / "cd_audio.chd", chdtest::write(std::vector<std::uint8_t>(40 * 2448, 3), a).bytes));
    CHECK(!disc::is_image(kDir / "cd_audio.chd"));
    CHECK(disc::image_error(kDir / "cd_audio.chd").find("data track") != std::string::npos);
}

TEST(chd_concurrent_reads) {
    // the hunk cache shared by threads, with the read-ahead workers: a cache much smaller than the files (B3_CHD_CACHE_KB:
    // hunks evicted and decoded again), sequential readers of two large files beside random readers; every byte right
    std::vector<std::uint8_t> big = pattern(21, 3u << 20), other = pattern(22, 1u << 20);
    for (std::size_t k = 0; k < big.size(); k += 4096) big[k] = std::uint8_t(k >> 12);   // no two hunks alike
    isotest::Writer w;
    w.file("BIG.DAT", big);
    w.file("DATA/OTHER.DAT", other);
    CHECK(w.write((kDir / "conc.iso").string()));
    chdtest::Options z;
    z.codec = chdtest::Codec::kZlib;
    z.hunkbytes = 4096;
    CHECK(put_file(kDir / "conc.chd", chdtest::write(file_bytes(kDir / "conc.iso"), z).bytes));
    setenv("B3_CHD_CACHE_KB", "160", 1);   // 40 hunks
    const bool image = disc::is_image(kDir / "conc.chd");
    unsetenv("B3_CHD_CACHE_KB");
    CHECK(image);
    std::atomic<int> bad{0};
    std::vector<std::thread> th;
    for (int t = 0; t < 8; ++t)
        th.emplace_back([&, t] {
            disc::File f;
            const bool which = t % 2 == 0;
            const std::vector<std::uint8_t>& want = which ? big : other;
            if (!f.open(kDir / "conc.chd" / (which ? "BIG.DAT" : "DATA/OTHER.DAT"))) { ++bad; return; }
            std::vector<std::uint8_t> buf(65536);
            if (t < 4) {   // sequential, 2 KB to 64 KB at a time (RW Audio's and a load's sizes), twice
                for (int pass = 0; pass < 2; ++pass)
                    for (std::uint64_t at = 0; at < want.size();) {
                        const std::size_t n = std::size_t(2048) << ((at / 65536 + std::uint64_t(t)) % 6);
                        const std::int64_t r = f.read_at(at, buf.data(), n);
                        if (r <= 0 || std::memcmp(buf.data(), want.data() + at, std::size_t(r)) != 0) { ++bad; return; }
                        at += std::uint64_t(r);
                    }
            } else {   // random
                std::uint64_t x = 0x9E3779B97F4A7C15ull * std::uint64_t(t + 1);
                for (int k = 0; k < 3000; ++k) {
                    x ^= x << 13; x ^= x >> 7; x ^= x << 17;
                    const std::uint64_t at = x % want.size();
                    const std::int64_t r = f.read_at(at, buf.data(), 1 + std::size_t(x >> 40) % 9000);
                    if (r <= 0 || std::memcmp(buf.data(), want.data() + at, std::size_t(r)) != 0) { ++bad; return; }
                }
            }
        });
    for (auto& x : th) x.join();
    CHECK(bad == 0);
}

TEST(chd_damaged) {
    // a cut-short or damaged CHD: no disc image (or a file that cannot be read), a message that says so, no crash
    Spec spec;
    const std::vector<std::uint8_t>& iso = cooked(spec);
    chdtest::Options z;
    z.codec = chdtest::Codec::kZlib;
    z.hunkbytes = 8192;
    const chdtest::Image img = chdtest::write(iso, z);
    auto gone = [](const fs::path& p) {
        const std::string why = disc::image_error(p);
        std::printf("  %s: %s\n", p.filename().string().c_str(), why.c_str());
        CHECK(!disc::is_image(p) && !disc::is_dir(p) && disc::list_dir(p).empty() && !disc::exists(p / "SYSTEM.CNF"));
        CHECK(!why.empty() && why.find(p.string()) != std::string::npos);
        return why;
    };
    // the header only; the map without the hunks; a few bytes
    std::vector<std::uint8_t> cut(img.bytes.begin(), img.bytes.begin() + 124);
    CHECK(put_file(kDir / "cut_header.chd", cut));
    gone(kDir / "cut_header.chd");
    cut.assign(img.bytes.begin(), img.bytes.begin() + std::ptrdiff_t(img.first_hunk + 10));
    CHECK(put_file(kDir / "cut_map.chd", cut));
    CHECK(gone(kDir / "cut_map.chd").find("damaged or cut short") != std::string::npos);
    cut.assign(img.bytes.begin(), img.bytes.begin() + 12);
    CHECK(put_file(kDir / "cut_magic.chd", cut));
    gone(kDir / "cut_magic.chd");
    // the volume descriptor's hunk (sector 16: hunk 4) with a byte changed: its CRC fails
    std::vector<std::uint8_t> bad = img.bytes;
    CHECK(img.hunk_at[4] != 0);
    bad[std::size_t(img.hunk_at[4]) + 3] ^= 0x40;
    CHECK(put_file(kDir / "bad_pvd.chd", bad));
    CHECK(gone(kDir / "bad_pvd.chd").find("damaged") != std::string::npos);
    // the last stored hunk damaged: the volume mounts, the file there cannot be read (an error, not other bytes)
    std::size_t last = img.hunk_at.size();
    while (last > 0 && img.hunk_at[last - 1] == 0) --last;
    CHECK(last > 8);
    bad = img.bytes;
    bad[std::size_t(img.hunk_at[last - 1]) + 1] ^= 0x01;
    CHECK(put_file(kDir / "bad_tail.chd", bad));
    CHECK(disc::is_image(kDir / "bad_tail.chd"));
    int unreadable = 0;
    for (const auto& [path, bytes] : spec.files) {
        std::vector<std::uint8_t> got;
        if (!disc::read_file(kDir / "bad_tail.chd" / path, got)) ++unreadable;
        else CHECK(got == bytes);
    }
    CHECK(unreadable >= 1);
    // the end cut off: the same (the files there unreadable)
    cut.assign(img.bytes.begin(), img.bytes.begin() + std::ptrdiff_t(img.hunk_at[last - 1] + 1));
    CHECK(put_file(kDir / "cut_tail.chd", cut));
    CHECK(disc::is_image(kDir / "cut_tail.chd"));
    unreadable = 0;
    for (const auto& [path, bytes] : spec.files) {
        std::vector<std::uint8_t> got;
        if (!disc::read_file(kDir / "cut_tail.chd" / path, got)) ++unreadable;
    }
    CHECK(unreadable >= 1);
    // a CHD that needs its parent
    z.parent = true;
    CHECK(put_file(kDir / "child.chd", chdtest::write(iso, z).bytes));
    CHECK(gone(kDir / "child.chd").find("parent") != std::string::npos);
    // a CHD of something else (no ISO 9660 volume): not a disc image, as for an .iso, no CHD error
    chdtest::Options plain;
    CHECK(put_file(kDir / "other.chd", chdtest::write(pattern(3, 100000), plain).bytes));
    CHECK(!disc::is_image(kDir / "other.chd") && disc::is_file(kDir / "other.chd") && disc::image_error(kDir / "other.chd").empty());
    CHECK(disc::image_error(kDir / "chd_src.iso").empty() && disc::image_error(kDir / "missing.chd").empty());
}

TEST(odd_names_in_an_image) {
    // fsrobust: a name byte >= 0x80 became an fs::path that throws on Windows (a made image in the game folder ended
    // the launcher); now Latin-1 read as UTF-8, and a name with a separator is not listed
    fs::create_directories(kDir);
    Spec spec;
    const Iso iso = build(spec, false, true);
    const fs::path img = kDir / "odd.iso";
    CHECK(write_image(iso, img, 0));
    bool cafe = false, sep = false;
    for (const disc::Entry& e : disc::list_dir(img)) {
        cafe = cafe || e.name == "CAF\xC3\x89.TXT";
        sep = sep || e.name.find_first_of("/\\") != std::string::npos;
    }
    CHECK(cafe);
    CHECK(!sep);
    std::vector<std::uint8_t> d;
    CHECK(disc::read_file(img / fs::path(std::u8string(u8"CAF\u00C9.TXT")), d) && d == spec.files["CAF\xC3\x89.TXT"]);
    CHECK(!disc::resolve_ci(img, "caf\xC3\x89.txt").empty());   // (the case of the ASCII letters only)
}

TEST(not_an_image) {
    const fs::path p = kDir / "plain.bin";
    { std::ofstream f(p, std::ios::binary); const auto b = pattern(3, 100000); f.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size())); }
    CHECK(!disc::is_image(p));
    CHECK(!disc::is_dir(p));
    CHECK(disc::is_file(p));
    CHECK(!disc::exists(p / "SYSTEM.CNF"));
    CHECK(disc::list_dir(p).empty());
    std::vector<std::uint8_t> d;
    CHECK(disc::read_file(p, d) && d == pattern(3, 100000));
}

TEST(host_folder) {
    const fs::path d = kDir / "folder";
    std::error_code ec;
    fs::remove_all(d, ec);
    fs::create_directories(d / "Data");
    fs::create_directories(d / "TRACKS" / "EU");
    { std::ofstream(d / "Data" / "Global.txd", std::ios::binary) << "txd"; }
    { std::ofstream(d / "SYSTEM.CNF", std::ios::binary) << "BOOT2 = cdrom0:\\SLUS_210.50;1\n"; }
    CHECK(disc::is_dir(d));
    CHECK(!disc::is_image(d));
    CHECK(disc::is_file(d / "SYSTEM.CNF"));
    CHECK(disc::file_size(d / "SYSTEM.CNF") == 30);
    CHECK(disc::resolve_ci(d, "DATA/GLOBAL.TXD") == d / "Data" / "Global.txd");
    CHECK(disc::resolve_ci(d, "data\\global.TXD") == d / "Data" / "Global.txd");
    CHECK(disc::resolve_ci(d, "DATA/NONE").empty());
    std::vector<std::uint8_t> b;
    CHECK(disc::read_file(d / "Data" / "Global.txd", b) && std::string(b.begin(), b.end()) == "txd");
    CHECK(disc::list_dir(d).size() == 3);
    // two names that differ only in case: ambiguous, not found (as the platform's resolver always had it)
    if (case_sensitive_dir(d)) {
        { std::ofstream(d / "a.txt") << "1"; std::ofstream(d / "A.TXT") << "2"; }
        CHECK(disc::resolve_ci(d, "a.txt").empty());
        fs::remove(d / "a.txt");
        fs::remove(d / "A.TXT");
    }
    // a disc image inside the folder: resolved through it
    Spec spec;
    CHECK(write_image(build(spec, false), d / "game.iso", 0));
    CHECK(disc::resolve_ci(d, "GAME.ISO/data/global.txd") == d / "game.iso" / "DATA" / "GLOBAL.TXD");
    disc::File f;
    CHECK(f.open(d / "Data" / "Global.txd") && f.size() == 3);
    char c3[8] = {};
    CHECK(f.read_at(1, c3, 8) == 2 && std::string(c3) == "xd");
}

// fsrobust2: a folder on the way that cannot be listed is a lookup without an answer (`error` set), not a name that is
// not there; an answer, found or not, leaves it clear -- and the failed listing is not kept (the next lookup lists again)
TEST(host_folder_listing_fails) {
#ifndef _WIN32
    if (::geteuid() == 0) return;   // (root lists any folder)
    const fs::path d = kDir / "folder_unlistable";
    std::error_code ec;
    fs::permissions(d / "Sub", fs::perms::owner_all, ec);
    fs::remove_all(d, ec);
    fs::create_directories(d / "Sub");
    { std::ofstream(d / "Sub" / "X.BIN", std::ios::binary) << "x"; }
    bool error = true;
    CHECK(disc::resolve_ci(d, "NONE", &error).empty() && !error);
    CHECK(disc::resolve_ci(d, "sub/x.bin", &error) == d / "Sub" / "X.BIN" && !error);
    fs::remove_all(d, ec);
    fs::create_directories(d / "Sub");
    { std::ofstream(d / "Sub" / "X.BIN", std::ios::binary) << "x"; }
    fs::permissions(d / "Sub", fs::perms::none, ec);
    CHECK(!ec);
    CHECK(disc::resolve_ci(d, "sub/x.bin", &error).empty() && error);
    CHECK(disc::resolve_ci(d, "sub/x.bin").empty());   // (the old form: empty, as before)
    fs::permissions(d / "Sub", fs::perms::owner_all, ec);
    CHECK(disc::resolve_ci(d, "sub/x.bin", &error) == d / "Sub" / "X.BIN" && !error);
    fs::remove_all(d, ec);
#endif
}

// A file copied into a folder whose modification time stays as it was (FAT32 / exFAT / HFS+ may do that): a process
// that keeps running (the launcher) finds it on the next lookup, not only after a restart
TEST(host_folder_added_file_same_time) {
    const fs::path d = kDir / "folder_same_time";
    std::error_code ec;
    fs::remove_all(d, ec);
    fs::create_directories(d);
    { std::ofstream(d / "SYSTEM.CNF", std::ios::binary) << "x"; }
    CHECK(disc::resolve_ci(d, "system.cnf") == d / "SYSTEM.CNF");
    CHECK(disc::resolve_ci(d, "SLUS_210.50").empty());   // (the folder's listing is kept now)
    const fs::file_time_type before = fs::last_write_time(d, ec);
    CHECK(!ec);
    { std::ofstream(d / "SLUS_210.50", std::ios::binary) << "elf"; }
    fs::last_write_time(d, before, ec);   // the folder's time as it was
    CHECK(!ec && fs::last_write_time(d, ec) == before);
    CHECK(disc::resolve_ci(d, "slus_210.50") == d / "SLUS_210.50");
    CHECK(disc::resolve_ci(d, "SYSTEM.CNF") == d / "SYSTEM.CNF");
    CHECK(disc::resolve_ci(d, "NONE").empty());
}

// B3_TEST_ISO + B3_TEST_ISO_DIR: the real disc image against the extracted folder, file by file
TEST(real_disc_image) {
    const char* iso = std::getenv("B3_TEST_ISO");
    const char* dir = std::getenv("B3_TEST_ISO_DIR");
    if (!iso || !dir || !*iso || !*dir) { std::printf("  (B3_TEST_ISO / B3_TEST_ISO_DIR not set: skipped)\n"); return; }
    CHECK(disc::is_image(iso));
    std::size_t files = 0, bytes = 0;
    for (fs::recursive_directory_iterator it(dir), end; it != end; ++it) {
        if (!it->is_regular_file()) continue;
        const std::string rel = fs::relative(it->path(), dir).generic_string();
        std::vector<std::uint8_t> a, b;
        const bool ra = disc::read_file(it->path(), a), rb = disc::read_file(fs::path(iso) / rel, b);
        CHECK(ra && rb && a == b);
        if (!(ra && rb && a == b)) std::printf("    %s: folder %zu bytes, image %s %zu bytes\n", rel.c_str(), a.size(), rb ? "read" : "missing", b.size());
        ++files;
        bytes += a.size();
    }
    std::printf("  %zu files, %.1f MB compared\n", files, bytes / 1048576.0);
    CHECK(files > 0);
}

// i25lang (issue #25): a European GLOBAL table in the US ids -- one string more ("DISCONNECT") before the US 2871
namespace i25 {
std::vector<std::uint8_t> table(const std::vector<std::string>& strs) {
    std::vector<std::uint8_t> b(0x10 + 4 * strs.size(), 0);
    auto put = [&](std::size_t o, std::uint32_t v) { for (int k = 0; k < 4; ++k) b[o + std::size_t(k)] = std::uint8_t(v >> (8 * k)); };
    put(0, 0x69F60308u), put(4, 0xB93622FAu), put(8, std::uint32_t(strs.size())), put(12, 0x10);
    for (std::size_t k = 0; k < strs.size(); ++k) {
        put(0x10 + 4 * k, std::uint32_t(b.size()));
        for (char c : strs[k]) b.push_back(std::uint8_t(c)), b.push_back(0);
        b.push_back(0), b.push_back(0);
    }
    return b;
}
std::string at(const std::vector<std::uint8_t>& b, std::uint32_t id) {
    auto u32 = [&](std::size_t o) { return std::uint32_t(b[o]) | std::uint32_t(b[o + 1]) << 8 | std::uint32_t(b[o + 2]) << 16 | std::uint32_t(b[o + 3]) << 24; };
    std::string s;
    for (std::size_t o = u32(u32(12) + 4 * std::size_t(id)); b[o]; o += 2) s += char(b[o]);
    return s;
}
}  // namespace i25

// discfix: a GLOBAL table as the European discs lay it out (made-up strings `tag` + id, "DISCONNECT" before the US
// game's 2871: 4007 in all) and a HEAD table of 11 -- both ones the game can take (language.h table_ok)
namespace lt {
std::vector<std::uint8_t> global(const std::string& tag) {
    std::vector<std::string> s;
    for (std::uint32_t k = 0; k < b3asset::language::kUsGlobalCount; ++k) s.push_back(tag + std::to_string(k));
    s.insert(s.begin() + b3asset::language::kPalInserted, "DISCONNECT");
    return i25::table(s);
}
std::vector<std::uint8_t> head(const std::string& tag) {
    std::vector<std::string> s;
    for (int k = 0; k < 11; ++k) s.push_back(tag + "H" + std::to_string(k));
    return i25::table(s);
}
void put(const fs::path& p, const std::vector<std::uint8_t>& b) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary | std::ios::trunc).write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
}
std::vector<std::uint8_t> get(const fs::path& p) {
    std::vector<std::uint8_t> b;
    return disc::read_file(p, b) ? b : std::vector<std::uint8_t>{};
}
void set_u32(std::vector<std::uint8_t>& b, std::size_t o, std::uint32_t v) { for (int k = 0; k < 4; ++k) b[o + std::size_t(k)] = std::uint8_t(v >> (8 * k)); }
}  // namespace lt

// 1.0.1 (b3asset/language.h): the languages on a disc folder and their one-time import. Synthetic files only (dummy
// bytes, no game text): GLOBAL<code>.BIN needs its HEAD<code>.BIN; the US pair is the game's own (not offered); JA is
// listed but not supported (not imported).
TEST(language_packs_on_a_disc_folder) {
    const fs::path root = fs::path("build") / "test_language";
    std::error_code ec;
    fs::remove_all(root, ec);
    const fs::path disc_dir = root / "disc", pref = root / "pref";
    fs::create_directories(disc_dir / "DATA");
    auto put = [&](const char* name, const std::vector<std::uint8_t>& bytes) { lt::put(disc_dir / "DATA" / name, bytes); };
    const std::vector<std::uint8_t> x{'x'};
    put("GLOBALUS.BIN", lt::global("us"));  put("HEADUS.BIN", lt::head("us"));
    put("GLOBALFR.BIN", lt::global("fr")); put("HEADFR.BIN", lt::head("fr"));
    put("globalit.bin", lt::global("it")); put("HEADIT.BIN", lt::head("it"));   // any case, as the disc layer reads names
    put("GLOBALGE.BIN", lt::global("ge"));                                    // no HEADGE.BIN: not a language
    put("GLOBALJA.BIN", lt::global("ja")); put("HEADJA.BIN", lt::head("ja"));
    put("GLOBAL.TXD", x); put("GLOBALUSX.BIN", x);                            // not GLOBAL<two letters>.BIN
    namespace lang = b3asset::language;
    const auto found = lang::on_disc(disc_dir);
    CHECK(found.size() == 3);
    CHECK(found.size() == 3 && found[0].code == "FR" && found[1].code == "IT" && found[2].code == "JA");
    CHECK(found.size() == 3 && found[0].supported && found[1].supported && !found[2].supported);
    CHECK(found.size() == 3 && found[1].name == "Italiano (Italian)");
    CHECK(lang::file(disc_dir, "it", false).filename() == "globalit.bin");
    CHECK(lang::file(disc_dir, "GE", true).empty() && lang::file(disc_dir, "xyz", false).empty());
    std::string why;
    const auto done = lang::import_from_disc(disc_dir, pref, &why);
    CHECK(done.size() == 2 && done[0].code == "FR" && done[1].code == "IT");
    std::vector<std::uint8_t> b;
    CHECK(disc::read_file(lang::imported_root(pref) / "DATA" / "GLOBALIT.BIN", b) && b == lt::global("it"));
    CHECK(disc::read_file(lang::imported_root(pref) / "DATA" / "HEADFR.BIN", b) && b == lt::head("fr"));
    CHECK(!fs::exists(lang::imported_root(pref) / "DATA" / "GLOBALJA.BIN"));
    // the imported folder reads as a disc: the game's redirect and the settings rows use it
    const auto again = lang::on_disc(lang::imported_root(pref));
    CHECK(again.size() == 2 && again[0].code == "FR" && again[1].code == "IT");
    // langask: the one availability call (the supported imported ones; the disc's JA left out) and its complement, the
    // European languages LANGUAGE asks about
    const auto avail = lang::available(disc_dir);
    CHECK(avail.size() == 2 && avail[0].code == "FR" && avail[1].code == "IT");
    const auto miss = lang::missing({{"FR", "x"}, {"IT", "y"}});
    CHECK(miss.size() == 4 && miss[0].first == "GE" && miss[1].first == "SP" && miss[2].first == "DU" && miss[3].first == "SW");
    CHECK(miss.size() == 4 && miss[0].second == "Deutsch (German)");
    CHECK(lang::missing({}).size() == 6 && lang::missing({{"FR", ""}, {"GE", ""}, {"IT", ""}, {"SP", ""}, {"DU", ""}, {"SW", ""}}).empty());
    // eudisc: a European disc (no GLOBALUS.BIN): available() adds its own languages first, disc_default() is French
    // (else UK English), missing() asks for UK English too; the US disc: no default, its languages not offered
    const fs::path eu = root / "eudisc";
    fs::create_directories(eu / "DATA");
    std::ofstream(eu / "SLES_525.85", std::ios::binary) << "p";   // (discfix D3: a European disc by its program)
    for (const char* c : {"FR", "GE", "IT"}) {
        std::ofstream(eu / "DATA" / (std::string("GLOBAL") + c + ".BIN"), std::ios::binary) << "g";
        std::ofstream(eu / "DATA" / (std::string("HEAD") + c + ".BIN"), std::ios::binary) << "h";
    }
    const auto eu_avail = lang::available(lang::imported_root(pref), eu);
    CHECK(eu_avail.size() == 3 && eu_avail[0].code == "FR" && eu_avail[1].code == "GE" && eu_avail[2].code == "IT");   // (FR IT imported: once)
    CHECK(lang::disc_default(eu) == "FR" && lang::disc_default(disc_dir).empty() && lang::disc_default({}).empty());
    CHECK(lang::available(lang::imported_root(pref), disc_dir).size() == 2);   // a US disc's languages: not its own
    const auto eu_miss = lang::missing({{"FR", ""}, {"GE", ""}, {"IT", ""}}, true);
    CHECK(eu_miss.size() == 4 && eu_miss[0].first == "EN" && eu_miss[0].second == "English (UK)" && eu_miss[1].first == "SP");
    CHECK(lang::missing({{"FR", ""}, {"GE", ""}, {"IT", ""}}).size() == 3);   // (the US disc: no UK English to ask)
    // nothing to import: a reason, no files
    const auto none = lang::import_from_disc(root / "nowhere", root / "pref2", &why);
    CHECK(none.empty() && !why.empty());
    CHECK(lang::normalise("it") == "IT" && lang::normalise("ITA").empty() && lang::normalise("1t").empty());
    fs::remove_all(root, ec);
}

// 1.3.0 (b3asset/language.h dj_*): the DJ voice. Synthetic stand-in banks only (dj_test_bank: headers and zero bytes,
// no game audio). The redirect table, the header checks, the missing-file fallback, and the import (a temporary
// folder renamed into place; cancelled: nothing kept; a bad bank refused).
namespace {
void put_bank(const fs::path& p, const std::vector<std::uint8_t>& b) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
}
}  // namespace

TEST(dj_redirect_table) {
    namespace lang = b3asset::language;
    CHECK(lang::dj_letter("FR") == 'F' && lang::dj_letter("ge") == 'G' && lang::dj_letter("IT") == 'I' && lang::dj_letter("SP") == 'S');
    CHECK(!lang::dj_letter("EN") && !lang::dj_letter("DU") && !lang::dj_letter("SW") && !lang::dj_letter(""));
    CHECK(lang::dj_letter("ja") == 'J' && lang::training_tag("JA") == "JAP");   // jpdisc: the Japanese disc's J_DJ*, TRC_JAP / TRD_JAP
    CHECK(!lang::supported("JA") && lang::supported("JA", true) && lang::supported("FR"));   // (Japanese only with that disc's fonts)
    CHECK(lang::disc_key("tracks\\eu\\c1_v1\\e_djrace.rws") == "TRACKS/EU/C1_V1/E_DJRACE.RWS");
    CHECK(lang::disc_key("\\TRACKS\\E_DJGEN.RWS") == "TRACKS/E_DJGEN.RWS");
    CHECK(lang::dj_counterpart("TRACKS/EU/C1_V1/E_DJRACE.RWS", 'G') == "TRACKS/EU/C1_V1/G_DJRACE.RWS");
    CHECK(lang::dj_counterpart("TRACKS/E_DJGEN.RWS", 'S') == "TRACKS/S_DJGEN.RWS");
    CHECK(lang::dj_counterpart("TRACKS/E_DJMBL.RWS", 'F') == "TRACKS/F_DJMBL.RWS");
    // not an English DJ bank, or no language: no redirect
    CHECK(lang::dj_counterpart("TRACKS/E_DJGEN.RWS", 0).empty());
    CHECK(lang::dj_counterpart("TRACKS/_EATRAX1.RWS", 'G').empty());
    CHECK(lang::dj_counterpart("TRACKS/G_DJGEN.RWS", 'G').empty());
    CHECK(lang::dj_counterpart("SOUND/E_DJGEN.RWS", 'G').empty());
    CHECK(lang::dj_counterpart("TRACKS/EU/C1_V1/STATIC.DAT", 'G').empty());
    CHECK(lang::dj_counterpart("TRACKS/E_DJGEN.AWD", 'G').empty());
    CHECK(lang::dj_counterpart("TRACKS/../E_DJGEN.RWS", 'G').empty());
}

TEST(dj_header_checks) {
    namespace lang = b3asset::language;
    const auto b = lang::dj_test_bank(5, 0x800, "DJMBL");
    lang::RwsHeader h, e;
    std::string why;
    CHECK(lang::rws_header(b.data(), b.size(), b.size(), h, &why) && lang::dj_format(h));
    CHECK(h.segments == 5 && h.layers == 1 && h.bank == "DJMBL" && h.largest_segment == 0x800 && h.data_size == 5 * 0x800);
    // the same bank with longer lines (a German bank): it stands in; another line count, name or codec does not
    const auto longer = lang::dj_test_bank(5, 0x1000, "DJMBL");
    CHECK(lang::rws_header(longer.data(), longer.size(), longer.size(), e) && lang::dj_matches(e, h, &why));
    const auto fewer = lang::dj_test_bank(4, 0x800, "DJMBL"), other = lang::dj_test_bank(5, 0x800, "DJMCR"), codec = lang::dj_test_bank(5, 0x800, "DJMBL", 9);
    CHECK(lang::rws_header(fewer.data(), fewer.size(), fewer.size(), e) && !lang::dj_matches(e, h, &why) && why.find("line count") != std::string::npos);
    CHECK(lang::rws_header(other.data(), other.size(), other.size(), e) && !lang::dj_matches(e, h, &why) && why.find("name") != std::string::npos);
    CHECK(lang::rws_header(codec.data(), codec.size(), codec.size(), e) && !lang::dj_matches(e, h, &why) && why.find("codec") != std::string::npos);
    // broken files: refused with a reason
    CHECK(!lang::rws_header(b.data(), b.size(), b.size() + 1, h, &why));              // truncated / padded
    auto bad = b;
    bad[0] = 0x0E;
    CHECK(!lang::rws_header(bad.data(), bad.size(), bad.size(), h, &why) && why.find("0x80D") != std::string::npos);
    bad = b;
    bad[0x18 + 0x60 + 0x1F] = 0x7F;   // the first line's offset past the data
    CHECK(!lang::rws_header(bad.data(), bad.size(), bad.size(), h, &why) && why.find("segment") != std::string::npos);
    bad = b;
    bad[0x18 + 0x28] = 2;   // two layers: not the DJ's layout
    CHECK(lang::rws_header(bad.data(), bad.size(), bad.size(), h) && !lang::dj_format(h, &why));
    const std::string junk(200, 'x');
    CHECK(!lang::rws_header(reinterpret_cast<const std::uint8_t*>(junk.data()), junk.size(), junk.size(), h, &why));
}

TEST(dj_redirect_and_fallback) {
    namespace lang = b3asset::language;
    const fs::path root = fs::path("build") / "test_dj_redirect";
    std::error_code ec;
    fs::remove_all(root, ec);
    const fs::path us = root / "us", dj = root / "pref" / "languages" / "DJ" / "GE";
    put_bank(us / "TRACKS" / "E_DJGEN.RWS", lang::dj_test_bank(18, 0x800, "DJGEN"));
    put_bank(us / "TRACKS" / "E_DJMBL.RWS", lang::dj_test_bank(5, 0x800, "DJMBL"));
    put_bank(us / "TRACKS" / "EU" / "C1_V1" / "E_DJRACE.RWS", lang::dj_test_bank(38, 0x800, "EU_C1"));
    put_bank(us / "TRACKS" / "US" / "C1_V1" / "E_DJRACE.RWS", lang::dj_test_bank(38, 0x800, "US_C1"));
    put_bank(dj / "TRACKS" / "G_DJGEN.RWS", lang::dj_test_bank(18, 0x1000, "DJGEN"));             // longer lines: fine
    put_bank(dj / "TRACKS" / "g_djmbl.rws", lang::dj_test_bank(4, 0x800, "DJMBL"));               // a line short: English
    put_bank(dj / "TRACKS" / "EU" / "C1_V1" / "G_DJRACE.RWS", lang::dj_test_bank(38, 0x800, "EU_C1"));
    // (no US/C1_V1/G_DJRACE.RWS: that track's DJ stays English)
    std::string why;
    const auto eng = [&](const std::string& k) { return disc::resolve_ci(us, k); };
    CHECK(lang::dj_redirect(dj, 'G', "TRACKS/E_DJGEN.RWS", eng("TRACKS/E_DJGEN.RWS"), &why).filename() == "G_DJGEN.RWS");
    CHECK(lang::dj_redirect(dj, 'G', "TRACKS/EU/C1_V1/E_DJRACE.RWS", eng("TRACKS/EU/C1_V1/E_DJRACE.RWS"), &why).filename() == "G_DJRACE.RWS");
    CHECK(lang::dj_redirect(dj, 'G', "TRACKS/US/C1_V1/E_DJRACE.RWS", eng("TRACKS/US/C1_V1/E_DJRACE.RWS"), &why).empty() && why == "not imported");
    CHECK(lang::dj_redirect(dj, 'G', "TRACKS/E_DJMBL.RWS", eng("TRACKS/E_DJMBL.RWS"), &why).empty() && why.find("line count") != std::string::npos);
    CHECK(lang::dj_redirect(dj, 'G', "TRACKS/_EATRAX1.RWS", eng("TRACKS/E_DJGEN.RWS"), &why).empty() && why.empty());
    CHECK(lang::dj_redirect(dj, 0, "TRACKS/E_DJGEN.RWS", eng("TRACKS/E_DJGEN.RWS"), &why).empty());
    CHECK(lang::dj_redirect({}, 'G', "TRACKS/E_DJGEN.RWS", eng("TRACKS/E_DJGEN.RWS"), &why).empty());
    // the imported folder lists as the disc does (the rows' sizes; the game's "is anything imported")
    const auto v = lang::dj_on_disc(dj);
    CHECK(v.size() == 1 && v[0].code == "GE" && v[0].files.size() == 3);
    fs::remove_all(root, ec);
}

TEST(dj_import_temp_rename_cancel) {
    namespace lang = b3asset::language;
    const fs::path root = fs::path("build") / "test_dj_import";
    std::error_code ec;
    fs::remove_all(root, ec);
    const fs::path eu = root / "eu", us = root / "us", pref = root / "pref";
    // a European disc with two DJ voices (and the English banks it does not need), a US disc to check against
    for (const char* l : {"G", "I"}) {
        put_bank(eu / "TRACKS" / (std::string(l) + "_DJGEN.RWS"), lang::dj_test_bank(18, 0x4000, "DJGEN"));
        put_bank(eu / "TRACKS" / "EU" / "C1_V1" / (std::string(l) + "_DJRACE.RWS"), lang::dj_test_bank(38, 0x4000, "EU_C1"));
    }
    put_bank(eu / "TRACKS" / "E_DJGEN.RWS", lang::dj_test_bank(18, 0x800, "DJGEN"));
    put_bank(eu / "TRACKS" / "EU" / "C1_V1" / "STATIC.DAT", {1, 2, 3});
    put_bank(us / "TRACKS" / "E_DJGEN.RWS", lang::dj_test_bank(18, 0x800, "DJGEN"));
    put_bank(us / "TRACKS" / "EU" / "C1_V1" / "E_DJRACE.RWS", lang::dj_test_bank(38, 0x800, "EU_C1"));
    const auto found = lang::dj_on_disc(eu);
    CHECK(found.size() == 2 && found[0].code == "GE" && found[1].code == "IT");
    CHECK(found.size() == 2 && found[0].files.size() == 2 && found[0].bytes == found[1].bytes && found[0].bytes > 38 * 0x4000);
    if (found.size() != 2) return;
    std::string why;
    // cancelled at once: nothing kept, not even the temporary folder
    std::atomic<bool> cancel{true};
    lang::DjProgress pr;
    pr.cancel = &cancel;
    CHECK(!lang::dj_import(found[0], pref, us, pr, &why) && why == "cancelled");
    CHECK(!fs::exists(lang::dj_root(pref, "GE")) && !fs::exists(fs::path(lang::dj_root(pref, "GE")).concat(".part")));
    CHECK(lang::dj_imported_bytes(pref, "GE") == 0);
    // cancelled half way (after the first file's first MB): the same
    cancel = false;
    std::uint64_t seen = 0, total = 0;
    pr.step = [&](std::uint64_t d, std::uint64_t t) { seen = d; total = t; if (d > 0) cancel = true; };
    CHECK(!lang::dj_import(found[0], pref, us, pr, &why) && why == "cancelled" && !fs::exists(lang::dj_root(pref, "GE")));
    // the whole import: progress to the end, the files in dj_root, no temporary folder left
    cancel = false;
    pr.step = [&](std::uint64_t d, std::uint64_t t) { seen = d; total = t; };
    CHECK(lang::dj_import(found[0], pref, us, pr, &why));
    CHECK(seen == total && total == found[0].bytes);
    CHECK(lang::dj_imported_bytes(pref, "GE") == found[0].bytes);
    CHECK(fs::exists(lang::dj_root(pref, "GE") / "TRACKS" / "EU" / "C1_V1" / "G_DJRACE.RWS"));
    CHECK(!fs::exists(fs::path(lang::dj_root(pref, "GE")).concat(".part")));
    std::vector<std::uint8_t> a, b;
    CHECK(disc::read_file(lang::dj_root(pref, "GE") / "TRACKS" / "G_DJGEN.RWS", a) && disc::read_file(eu / "TRACKS" / "G_DJGEN.RWS", b) && a == b);
    // imported again over it: replaced in one step, still one copy
    CHECK(lang::dj_import(found[0], pref, us, pr, &why) && lang::dj_imported_bytes(pref, "GE") == found[0].bytes);
    CHECK(!fs::exists(fs::path(lang::dj_root(pref, "GE")).concat(".old")));
    // a bank that does not match the US one (another line count): refused before anything is written
    put_bank(us / "TRACKS" / "EU" / "C1_V1" / "E_DJRACE.RWS", lang::dj_test_bank(37, 0x800, "EU_C1"));
    CHECK(!lang::dj_import(found[1], pref, us, pr, &why) && why.find("line count") != std::string::npos && !fs::exists(lang::dj_root(pref, "IT")));
    // without a US disc to compare: the format alone
    CHECK(lang::dj_import(found[1], pref, {}, pr, &why) && lang::dj_imported_bytes(pref, "IT") == found[1].bytes);
    // a damaged bank on the disc (cut short): refused
    {
        auto broken = lang::dj_test_bank(18, 0x4000, "DJGEN");
        broken.resize(broken.size() - 100);
        put_bank(eu / "TRACKS" / "I_DJGEN.RWS", broken);
        const auto f2 = lang::dj_on_disc(eu);
        CHECK(f2.size() == 2 && !lang::dj_import(f2[1], pref, {}, pr, &why) && why.find("I_DJGEN.RWS") != std::string::npos);
        CHECK(lang::dj_imported_bytes(pref, "IT") == found[1].bytes);   // the earlier import untouched
    }
    // not a language with a DJ of its own
    lang::DjVoice en = found[0];
    en.code = "DU";
    CHECK(!lang::dj_import(en, pref, us, pr, &why));
    // removed: gone, the other language stays
    CHECK(lang::dj_remove(pref, "GE", &why) && lang::dj_imported_bytes(pref, "GE") == 0 && !fs::exists(lang::dj_root(pref, "GE")));
    CHECK(lang::dj_imported_bytes(pref, "IT") == found[1].bytes);
    fs::remove_all(root, ec);
}

TEST(training_videos_redirect_and_import) {
    // 1.3.0: the race training's localized pictures (OVID/TRC_ / TRD_<FRA|GER|ITA|SPA>.M2V): the key mapping, and their
    // import as a pack of its own (stand-in videos: a sequence header and zeros)
    namespace lang = b3asset::language;
    std::string code, en;
    CHECK(lang::training_video("OVID/TRC_GER.M2V", &code, &en) && code == "GE" && en == "OVID/TRC_ENG.M2V");
    CHECK(lang::training_video("OVID/TRD_SPA.M2V", &code, &en) && code == "SP" && en == "OVID/TRD_ENG.M2V");
    CHECK(lang::training_video("OVID/TRD_FRA.M2V", &code) && code == "FR" && lang::training_video("OVID/TRC_ITA.M2V", &code) && code == "IT");
    CHECK(!lang::training_video("OVID/TRC_ENG.M2V") && !lang::training_video("OVID/TRC_DUT.M2V"));
    CHECK(lang::training_video("OVID/TRC_JAP.M2V", &code) && code == "JA");   // jpdisc
    CHECK(!lang::training_video("OVID/MOVIE.RWS") && !lang::training_video("DATA/TRC_GER.M2V") && !lang::training_video("OVID/GERMAN30.M2V"));
    const fs::path root = fs::path("build") / "test_training";
    std::error_code ec;
    fs::remove_all(root, ec);
    const fs::path eu = root / "eu", pref = root / "pref";
    put_bank(eu / "OVID" / "TRC_GER.M2V", lang::training_test_video(0x30000));
    put_bank(eu / "OVID" / "trd_ger.m2v", lang::training_test_video(0x20000));
    put_bank(eu / "OVID" / "TRC_FRA.M2V", lang::training_test_video(0x30000));   // no TRD_FRA: not offered
    put_bank(eu / "OVID" / "TRC_ITA.M2V", std::vector<std::uint8_t>(0x30000, 7)); // not an MPEG-2 video
    put_bank(eu / "OVID" / "TRD_ITA.M2V", lang::training_test_video(0x20000));
    const auto found = lang::training_on_disc(eu);
    CHECK(found.size() == 2 && found[0].code == "GE" && found[1].code == "IT");
    if (found.size() != 2) return;
    CHECK(found[0].files.size() == 2 && found[0].bytes == 0x30004 + 0x20004);
    lang::DjProgress pr;
    std::string why;
    CHECK(lang::pack_import(found[0], pref, {}, pr, lang::Pack::kTraining, &why));
    CHECK(lang::pack_imported_bytes(pref, "GE", lang::Pack::kTraining) == found[0].bytes);
    CHECK(fs::exists(lang::pack_root(pref, "GE", lang::Pack::kTraining) / "OVID" / "TRD_GER.M2V"));
    CHECK(lang::pack_imported_bytes(pref, "GE", lang::Pack::kDj) == 0);   // the DJ pack is another folder
    CHECK(!lang::pack_import(found[1], pref, {}, pr, lang::Pack::kTraining, &why) && why.find("TRC_ITA.M2V") != std::string::npos &&
          !fs::exists(lang::pack_root(pref, "IT", lang::Pack::kTraining)));
    // the folders go through the remover the caller gives (the launcher: b3mod::remove_tree): the pack and its leftovers
    std::vector<fs::path> removed;
    const lang::RemoveTree spy = [&](const fs::path& p) { removed.push_back(p); return lang::remove_all_tree(p); };
    CHECK(lang::pack_remove(pref, "GE", lang::Pack::kTraining, &why, spy) && lang::pack_imported_bytes(pref, "GE", lang::Pack::kTraining) == 0);
    CHECK(removed.size() == 3 && removed[0] == lang::pack_root(pref, "GE", lang::Pack::kTraining));
    removed.clear();
    std::atomic<bool> stop{true};
    pr.cancel = &stop;
    CHECK(!lang::pack_import(found[0], pref, {}, pr, lang::Pack::kTraining, &why, spy) && why == "cancelled" && !removed.empty());
    fs::remove_all(root, ec);
}


TEST(language_table_in_us_ids) {
    namespace L = b3asset::language;
    std::vector<std::string> us, pal;
    for (std::uint32_t k = 0; k < L::kUsGlobalCount; ++k) us.push_back("s" + std::to_string(k));
    pal = us;
    pal.insert(pal.begin() + L::kPalInserted, "DISCONNECT");
    std::vector<std::uint8_t> out;
    CHECK(L::us_order(i25::table(pal), L::kUsGlobalCount, out));
    bool all = true;
    for (std::uint32_t k = 0; k < L::kUsGlobalCount; ++k) all = all && i25::at(out, k) == us[k];
    CHECK(all && out[8] == (L::kUsGlobalCount & 0xFF) && out.size() == i25::table(pal).size());
    CHECK(i25::at(out, 2870) == "s2870" && i25::at(out, 2871) == "s2871" && i25::at(out, 4005) == "s4005");
    // a table already in the US ids: as it is
    const std::vector<std::uint8_t> same = i25::table(us);
    CHECK(L::us_order(same, L::kUsGlobalCount, out) && out == same);
    // discfix (review): another string where DISCONNECT belongs (a fan translation): taken by its count, said in `known`
    std::vector<std::string> other = us;
    other.insert(other.begin() + L::kPalInserted, "D\xC9" "CONNEXION");
    bool known = true;
    CHECK(L::us_order(i25::table(other), L::kUsGlobalCount, out, &known) && !known && i25::at(out, 2871) == "s2871" &&
          i25::at(out, 2870) == "s2870" && i25::at(out, 4005) == "s4005");
    CHECK(L::us_order(i25::table(pal), L::kUsGlobalCount, out, &known) && known);
    std::string why, note;
    CHECK(L::game_global(i25::table(other), false, out, &why, &note) && note.find("2871") != std::string::npos);
    note.clear();
    CHECK(L::game_global(i25::table(pal), false, out, &why, &note) && note.empty());
    // another count, a cut file: another layout (false, out untouched)
    out.clear();
    other = pal;
    other.push_back("more");
    CHECK(!L::us_order(i25::table(other), L::kUsGlobalCount, out) && out.empty());
    std::vector<std::uint8_t> cut = i25::table(pal);
    cut.resize(0x40);
    CHECK(!L::us_order(cut, L::kUsGlobalCount, out));
    // jpdisc: the Japanese table's inserted string is translated (U+5207 U+65AD): the same layout
    std::vector<std::string> ja = us;
    ja.insert(ja.begin() + L::kPalInserted, "XX");
    std::vector<std::uint8_t> jt = i25::table(ja);
    const std::uint32_t o = std::uint32_t(jt[0x10 + 4 * L::kPalInserted]) | std::uint32_t(jt[0x11 + 4 * L::kPalInserted]) << 8 |
                            std::uint32_t(jt[0x12 + 4 * L::kPalInserted]) << 16;
    jt[o] = 0x07, jt[o + 1] = 0x52, jt[o + 2] = 0xAD, jt[o + 3] = 0x65;
    CHECK(L::us_order(jt, L::kUsGlobalCount, out) && i25::at(out, 2871) == "s2871" && i25::at(out, 2870) == "s2870");
    CHECK(L::us_order(jt, L::kUsGlobalCount, out, &known) && known);
    jt[o + 2] = 0xAE;   // (another character: a translation of its own, taken, not a known one)
    CHECK(L::us_order(jt, L::kUsGlobalCount, out, &known) && !known && i25::at(out, 2871) == "s2871");
}

// jpdisc (review): on the Japanese disc a language only when its font draws every character of both its tables
// (drawable); LANGUAGE asks to import none there (missing)
TEST(language_drawable_with_a_font) {
    namespace L = b3asset::language;
    const fs::path root = kDir / "jpdraw";
    fs::create_directories(root / "DATA");
    auto put = [&](const char* name, const std::vector<std::string>& strs) {
        const std::vector<std::uint8_t> t = i25::table(strs);
        std::ofstream(root / "DATA" / name, std::ios::binary).write(reinterpret_cast<const char*>(t.data()), std::streamsize(t.size()));
    };
    put("GLOBALEN.BIN", {"RACE", "Lap 1"});
    put("HEADEN.BIN", {"GO"});
    std::set<char16_t> chars;
    for (const char c : std::string("RACELap 1GO")) chars.insert(char16_t(c));
    CHECK(L::drawable(root, "EN", chars));
    std::set<char16_t> fewer = chars;
    fewer.erase(u'p');
    CHECK(!L::drawable(root, "EN", fewer) && !L::drawable(root, "EN", {}) && !L::drawable(root, "FR", chars));
    const std::vector<std::pair<std::string, std::string>> none;
    CHECK(L::missing(none, true, true).size() == 1 && L::missing(none, true, true)[0].first == "EN" && L::missing(none, true).size() == 7 &&
          L::missing(none).size() == 6);
    // the Japanese disc's fix: a string that is only "½" given as "1/2" (the rest as it is), so the font draws it
    put("GLOBALEN.BIN", {"RACE", "\xBD", "Lap 1"});
    {
        std::vector<std::uint8_t> t;
        CHECK(b3asset::disc::read_file(root / "DATA" / "GLOBALEN.BIN", t));
        const std::vector<std::uint8_t> f = L::japanese_font_fixed(t);
        CHECK(f.size() > t.size() && i25::at(f, 0) == "RACE" && i25::at(f, 1) == "1/2" && i25::at(f, 2) == "Lap 1");
        CHECK(L::japanese_font_fixed(i25::table({"A", "B"})) == i25::table({"A", "B"}));
    }
    std::set<char16_t> with_slash = chars;
    with_slash.insert(u'/'), with_slash.insert(u'2');
    CHECK(L::drawable(root / "x", "EN", with_slash) == false);   // (no such folder)
    CHECK(!L::japanese_program(root) && L::supported("JA", true) && !L::supported("JA"));
}

// ---- eudisc (1.6.0): the US program's image from a European program (b3asset/usprogram.h) ----
namespace eud {
namespace U = b3asset::usprogram;
// a stand-in "European program": an ELF with one PT_LOAD of `words` at 0x100000 (made-up words, no game data)
std::vector<std::uint8_t> pal_elf(const std::vector<std::uint32_t>& words) {
    std::vector<std::uint8_t> seg(words.size() * 4);
    std::memcpy(seg.data(), words.data(), seg.size());
    std::vector<std::uint8_t> e = U::wrap_elf(seg);
    return e;
}
std::uint32_t word(const std::vector<std::uint8_t>& img, std::uint32_t at) {
    std::uint32_t v = 0xDEADBEEF;
    if (img.size() >= at - U::kVaddr + 4) std::memcpy(&v, img.data() + (at - U::kVaddr), 4);
    return v;
}
}  // namespace eud

TEST(usprogram_rebuild_synthetic) {
    namespace U = b3asset::usprogram;
    // PAL words: 0..63 = 0x1000 + k, 64 = a pointer into PAL 0x100010 (-> US 0x100020 by the map), 65 = string id 2900
    std::vector<std::uint32_t> w(66);
    for (std::uint32_t k = 0; k < 64; ++k) w[k] = 0x1000 + k;
    w[64] = 0x100010;
    w[65] = 2900;
    const std::vector<std::uint8_t> elf = eud::pal_elf(w);
    // US word 4..11 = PAL 0..7 (copy), US 20 = PAL 64 mapped, US 21 = PAL 65 - 1
    static const U::Run runs[] = {{4, 0, 8, 0, 0}, {20, 64, 1, 1, 0}, {21, 65, 1, 2, -1}};
    static const U::Seg map[] = {{0x100000, 0x100010, 0x40}};
    std::vector<std::uint8_t> want(U::kFileBytes, 0);
    for (std::uint32_t k = 0; k < 8; ++k) std::memcpy(want.data() + 4 * (4 + k), &w[k], 4);
    const std::uint32_t p = 0x100020, id = 2899;
    std::memcpy(want.data() + 4 * 20, &p, 4);
    std::memcpy(want.data() + 4 * 21, &id, 4);
    for (const U::Word& c : U::kUsOnlyWords) std::memcpy(want.data() + (c.at - U::kVaddr), &c.value, 4);
    U::Recipe r{{"SLES_TEST.00", std::uint32_t(elf.size()), U::fnv1a64(elf.data(), elf.size())}, U::fnv1a64(want.data(), want.size()),
                runs, 3, map, 1};
    std::vector<std::uint8_t> img;
    std::string why;
    CHECK(U::rebuild(r, elf, img, &why));
    CHECK(img == want);
    CHECK_BITS(eud::word(img, 0x100010), 0x1000);
    CHECK_BITS(eud::word(img, 0x100050), 0x100020);
    CHECK_BITS(eud::word(img, 0x100054), 2899);
    // another program (one byte changed): refused before anything is made
    std::vector<std::uint8_t> other = elf;
    other[0x100] ^= 1;
    CHECK(!U::rebuild(r, other, img, &why) && why.find("not the retail") != std::string::npos);
    // a made image that is not the checked one (the recipe's hash): refused
    U::Recipe bad = r;
    bad.image_fnv ^= 1;
    CHECK(!U::rebuild(bad, elf, img, &why) && why.find("not the checked one") != std::string::npos);
    // a pointer the map does not cover: refused
    static const U::Seg nomap[] = {{0x200000, 0x200000, 4}};
    U::Recipe holes = r;
    holes.map = nomap;
    CHECK(!U::rebuild(holes, elf, img, &why) && why.find("address map") != std::string::npos);
    // a run past the programs: refused
    static const U::Run past[] = {{0, 60, 10, 0, 0}};
    U::Recipe longrun = r;
    longrun.runs = past;
    longrun.nruns = 1;
    CHECK(!U::rebuild(longrun, elf, img, &why));
}

// A fan-translated European program: the retail size, pointers and string ids with other text. Taken, its text in the made
// image; with a pointer or an id changed, another size, or a recipe that does not know its links, refused
TEST(usprogram_translated_copy) {
    namespace U = b3asset::usprogram;
    std::vector<std::uint32_t> w(66);
    for (std::uint32_t k = 0; k < 64; ++k) w[k] = 0x1000 + k;
    w[64] = 0x100010;   // a pointer
    w[65] = 2900;       // a string id
    const std::vector<std::uint8_t> elf = eud::pal_elf(w);
    static const U::Run runs[] = {{4, 0, 8, 0, 0}, {20, 64, 1, 1, 0}, {21, 65, 1, 2, -1}};
    static const U::Seg map[] = {{0x100000, 0x100010, 0x40}};
    U::Recipe r{{"SLES_TEST.00", std::uint32_t(elf.size()), U::fnv1a64(elf.data(), elf.size())}, 0, runs, 3, map, 1};
    r.input.links = U::links_fnv(r, U::load_segment(elf));
    CHECK(r.input.links != 0 && !U::translated_copy(r, elf));   // (the retail file itself is not a translated copy)
    std::vector<std::uint8_t> img;
    std::string why;
    CHECK(!U::rebuild(r, elf, img, &why) && why.find("not the checked one") != std::string::npos);   // (still held to its image)
    auto with = [&](std::size_t word, std::uint32_t v) {
        std::vector<std::uint32_t> x = w;
        x[word] = v;
        return eud::pal_elf(x);
    };
    const std::vector<std::uint8_t> text = with(2, 0x41424344);
    CHECK(U::translated_copy(r, text) && U::rebuild(r, text, img, &why));
    CHECK_BITS(eud::word(img, 0x100018), 0x41424344);
    CHECK_BITS(eud::word(img, 0x100050), 0x100020);
    CHECK_BITS(eud::word(img, 0x100054), 2899);
    CHECK(!U::rebuild(r, with(64, 0x100014), img, &why) && why.find("not the retail") != std::string::npos);
    CHECK(!U::rebuild(r, with(65, 2901), img, &why) && why.find("not the retail") != std::string::npos);
    std::vector<std::uint8_t> longer = text;
    longer.resize(longer.size() + 4, 0);
    CHECK(!U::rebuild(r, longer, img, &why));
    U::Recipe unknown = r;
    unknown.input.links = 0;
    CHECK(!U::rebuild(unknown, text, img, &why) && why.find("not the retail") != std::string::npos);
}

TEST(usprogram_elf_and_disc) {
    namespace U = b3asset::usprogram;
    // the wrapped ELF has the US layout and gives the image back
    std::vector<std::uint8_t> image(U::kFileBytes, 0);
    image[0x123] = 0x5A;
    std::uint32_t va = 0;
    const std::vector<std::uint8_t> elf = U::wrap_elf(image);
    CHECK(U::load_segment(elf, &va) == image && va == U::kVaddr);
    // the generated recipes: every run inside the US segment with a known kind, and the two programs' made images are
    // the same image (pal_recipe.py checked each against the US program; a named word one program's runs also make is
    // set to the same US value after them)
    for (const U::Recipe& r : U::recipes()) {
        bool inside = true;
        for (std::size_t k = 0; k < r.nruns; ++k) {
            const U::Run& run = r.runs[k];
            inside = inside && std::uint64_t(run.us) + run.n <= U::kFileBytes / 4 && run.kind <= 2;
        }
        CHECK(inside);
        // (jpdisc: the Japanese program's image leaves the US fonts zero -- display only, its own fonts given at run time)
        if (std::string(r.input.name) != U::kJpName) CHECK(r.image_fnv == U::recipes()[0].image_fnv);
    }
    // a disc with an unknown European-named program: found by name, refused by content
    fs::create_directories(kDir / "eudisc");
    std::ofstream(kDir / "eudisc" / "SLES_525.85", std::ios::binary) << "not a program";
    CHECK(U::program_on(kDir / "eudisc") == "SLES_525.85");
    U::Program prog;
    std::string why;
    CHECK(!U::load(kDir / "eudisc", prog, &why) && why.find("SLES-52585") != std::string::npos);
    CHECK(!U::load(kDir / "nothing-here", prog, &why) && why.find("no game program") != std::string::npos);
}

// jpdisc: the Japanese program's fonts in the made image (synthetic: a load segment with the pieces' tags where the
// Japanese program has them): copied in order after the US program's end, the dictionaries 0x800-aligned, the image's
// pointers at them, the small text's dictionary 0 (given at Construct), its name "JapanFont", sbrk after the region
TEST(usprogram_jp_fonts) {
    namespace U = b3asset::usprogram;
    std::vector<std::uint8_t> jp(0x420000, 0), image(U::kFileBytes, 0), region;
    auto put = [&](std::vector<std::uint8_t>& b, std::uint32_t at, std::uint32_t v) { std::memcpy(b.data() + (at - U::kVaddr), &v, 4); };
    auto get = [&](const std::vector<std::uint8_t>& b, std::uint32_t at) { std::uint32_t v; std::memcpy(&v, b.data() + (at - U::kVaddr), 4); return v; };
    std::string why;
    CHECK(!U::jp_fonts(jp, image, region, &why) && why.find("not where") != std::string::npos);   // no fonts there
    for (const U::Piece* p : {&U::kJpMenuDef, &U::kJpHeadDef}) put(jp, p->at, 0x76657233u);
    for (const U::Piece* p : {&U::kJpMenuDict, &U::kJpHeadDict}) put(jp, p->at, 0x543C0000u);
    put(jp, U::kJpMenuDef.at + 4, 0x11111111u);
    put(jp, U::kJpMenuDict.at + 4, 0x22222222u);
    CHECK(U::jp_fonts(jp, image, region, &why));
    auto rget = [&](std::uint32_t at) { std::uint32_t v; std::memcpy(&v, region.data() + (at - U::kJpFontRegion), 4); return v; };
    const std::uint32_t menu_def = get(image, 0x004E1584u), small_def = get(image, 0x004E158Cu), menu_dict = get(image, U::kJpMenuDictionary);
    CHECK(menu_def >= U::kJpFontRegion && small_def > menu_def && rget(menu_def) == 0x76657233u && rget(menu_def + 4) == 0x11111111u);
    CHECK(rget(small_def + 4) == 0x11111111u && small_def - menu_def == U::kJpMenuDef.bytes);   // a second copy of the same definition
    CHECK(menu_dict % 0x800 == 0 && rget(menu_dict) == 0x543C0000u && rget(menu_dict + 4) == 0x22222222u);
    CHECK(get(image, U::kJpSmallDictionary) == 0 && rget(get(image, 0x004E1598u)) == 0x543C0000u && rget(get(image, 0x004E1594u)) == 0x76657233u);
    CHECK(std::string(reinterpret_cast<const char*>(region.data() + (get(image, 0x004E1574u) - U::kJpFontRegion))) == "JapanFont");
    CHECK(std::string(reinterpret_cast<const char*>(region.data() + (get(image, 0x004E1578u) - U::kJpFontRegion))) == "JapanHeadFont");
    CHECK(std::string(reinterpret_cast<const char*>(image.data() + (0x004B7378u - U::kVaddr))) == "JapanFont");
    CHECK((U::kJpFontRegion + region.size()) % 0x1000 == 0 && get(image, 0x00484154u) == U::kJpFontRegion + region.size() && region.size() < 0x40000);
    // the made ELF carries them in a second load segment at the region
    const std::vector<std::uint8_t> elf = U::wrap_elf(image, region, U::kJpFontRegion);
    std::uint32_t va = 0;
    CHECK(U::load_segment(elf, &va) == image && va == U::kVaddr);
    std::uint32_t ph2[8];
    std::memcpy(ph2, elf.data() + 0x34 + 32, 32);
    CHECK(elf[0x2C] == 2 && ph2[0] == 1 && ph2[2] == U::kJpFontRegion && ph2[4] == region.size() && ph2[1] + region.size() == elf.size());
    CHECK(std::equal(region.begin(), region.end(), elf.begin() + ph2[1]));
}

// Optional real check (not part of `make test`): B3_TEST_JP_DISC=<the Japanese disc> and B3_TEST_US_DISC: the image
// made from SLPM_657.19 equals the US program with its code zero in every word but the US fonts (zero) and the words the
// fonts set (their pointers, the small text's name, sbrk's start); the fonts' segment as jp_fonts made it
TEST(usprogram_real_jp_disc) {
    namespace U = b3asset::usprogram;
    const char* us = std::getenv("B3_TEST_US_DISC");
    const char* jp = std::getenv("B3_TEST_JP_DISC");
    if (!us || !jp || !*us || !*jp) return t::skip("B3_TEST_US_DISC / B3_TEST_JP_DISC not set");
    U::Program ref, p;
    std::string why;
    CHECK(U::load(us, ref, &why) && !ref.rebuilt);
    const bool ok = U::load(jp, p, &why);
    CHECK(ok && p.rebuilt && p.from == U::kJpName);
    if (!ok) { std::printf("    %s: %s\n", jp, why.c_str()); return; }
    std::vector<std::uint8_t> want = U::load_segment(ref.elf);
    U::fill_code(want.data(), want.size(), 0);
    const std::vector<std::uint8_t> got = U::load_segment(p.elf);
    const std::uint32_t set_words[] = {0x00484154u, 0x004B7378u, 0x004B737Cu, 0x004B7380u, 0x004E1574u, 0x004E1578u,
                                       0x004E1584u, 0x004E1588u, 0x004E158Cu, 0x004E1590u, 0x004E1594u, 0x004E1598u};
    std::size_t differ = 0, fonts_nonzero = 0;
    for (std::size_t i = 0; i + 4 <= got.size(); i += 4) {
        const std::uint32_t a = U::kVaddr + std::uint32_t(i);
        std::uint32_t g, w;
        std::memcpy(&g, got.data() + i, 4);
        std::memcpy(&w, want.data() + i, 4);
        if (a >= 0x00488270u && a < 0x0049A0C8u) { fonts_nonzero += g != 0; continue; }
        if (std::find(std::begin(set_words), std::end(set_words), a) != std::end(set_words)) continue;
        differ += g != w;
    }
    std::printf("    %s: %zu words differ from the US program outside the fonts, %zu non-zero in the US fonts' place\n", jp, differ, fonts_nonzero);
    CHECK(got.size() == want.size() && differ == 0 && fonts_nonzero == 0);
}

// Optional real check (not part of `make test`): B3_TEST_US_DISC=<the US disc, folder or image> and
// B3_TEST_EU_DISCS=<European discs, ';'-separated>: each European program makes the US image, equal to the US program
// in every word it makes (the rest, the code, zero)
TEST(usprogram_real_discs) {
    namespace U = b3asset::usprogram;
    const char* us = std::getenv("B3_TEST_US_DISC");
    const char* eu = std::getenv("B3_TEST_EU_DISCS");
    if (!us || !eu || !*us || !*eu) return t::skip("B3_TEST_US_DISC / B3_TEST_EU_DISCS not set");
    U::Program ref;
    std::string why;
    CHECK(U::load(us, ref, &why) && !ref.rebuilt);
    std::vector<std::uint8_t> want = U::load_segment(ref.elf);
    U::fill_code(want.data(), want.size(), 0);   // a made image is the US one with its code zero, byte for byte
    std::string list = eu;
    for (std::size_t at = 0; at <= list.size();) {
        const std::size_t semi = std::min(list.find(';', at), list.size());
        const std::string disc = list.substr(at, semi - at);
        at = semi + 1;
        if (disc.empty()) continue;
        U::Program p;
        const bool ok = U::load(disc, p, &why);
        CHECK(ok && p.rebuilt);
        if (!ok) { std::printf("    %s: %s\n", disc.c_str(), why.c_str()); continue; }
        const std::vector<std::uint8_t> got = U::load_segment(p.elf);
        std::size_t made = 0, differ = 0;
        for (std::size_t i = 0; i + 4 <= got.size(); i += 4) {
            std::uint32_t g, w;
            std::memcpy(&g, got.data() + i, 4);
            std::memcpy(&w, want.data() + i, 4);
            if (g) { ++made; differ += g != w; }
        }
        std::printf("    %s (%s): %zu non-zero words made, %zu differ from the US program\n", disc.c_str(), p.from.c_str(), made, differ);
        CHECK(got.size() == want.size() && differ == 0 && made > 80000);
        CHECK(got == want);
    }
}

// Optional real checks of the links (not part of `make test`): B3_TEST_EU_DISCS=<untranslated European discs>: each one's
// links are its recipe's; B3_TEST_EU_TRANSLATED=<a fan-translated one>: taken as a translated copy
TEST(usprogram_real_links) {
    namespace U = b3asset::usprogram;
    const char* eu = std::getenv("B3_TEST_EU_DISCS");
    const char* tr = std::getenv("B3_TEST_EU_TRANSLATED");
    if ((!eu || !*eu) && (!tr || !*tr)) return t::skip("B3_TEST_EU_DISCS / B3_TEST_EU_TRANSLATED not set");
    const std::string list = eu ? eu : "";
    for (std::size_t at = 0; at < list.size();) {
        const std::size_t semi = std::min(list.find(';', at), list.size());
        fs::path p;
        const std::string name = U::program_on(list.substr(at, semi - at), &p);
        at = semi + 1;
        std::vector<std::uint8_t> d;
        CHECK(b3asset::disc::read_file(p, d));
        for (const U::Recipe& r : U::recipes()) {
            if (name != r.input.name) continue;
            const std::uint64_t links = U::links_fnv(r, U::load_segment(d));
            std::printf("    %s: links %016llx (its recipe's %016llx)\n", name.c_str(), static_cast<unsigned long long>(links),
                        static_cast<unsigned long long>(r.input.links));
            CHECK(r.input.links == 0 || links == r.input.links);
        }
    }
    if (tr && *tr) {
        U::Program p;
        std::string why;
        CHECK(U::load(tr, p, &why) && p.rebuilt && p.translated);
        CHECK(U::identity_on(tr).rfind(p.from + "#", 0) == 0);
    }
}

// ---- discfix: damaged discs (synthetic tables and images only) ----

// D1: a table is one the game can take only when its strings all lie in it, within the game's block
TEST(language_tables_the_game_can_take) {
    namespace L = b3asset::language;
    std::vector<std::uint8_t> out;
    const std::vector<std::uint8_t> g = lt::global("fr"), h = lt::head("fr");
    CHECK(L::game_global(g, false, out) && i25::at(out, 2871) == "fr2871" && out[8] == (L::kUsGlobalCount & 0xFF));
    CHECK(L::game_global(g, true, out));   // (the Japanese disc's font's fixes: none needed here)
    CHECK(L::head_ok(h) && L::table_ok(out, L::kUsGlobalCount, L::kGlobalBlock));
    auto off = [](const std::vector<std::uint8_t>& t, std::uint32_t k) {
        const std::size_t o = 0x10 + 4 * std::size_t(k);
        return std::uint32_t(t[o]) | std::uint32_t(t[o + 1]) << 8 | std::uint32_t(t[o + 2]) << 16 | std::uint32_t(t[o + 3]) << 24;
    };
    auto refused = [&](std::vector<std::uint8_t> t, const char* what) {
        std::string why;
        const bool ok = L::game_global(t, false, out, &why);
        std::printf("  %s: %s\n", what, ok ? "TAKEN" : why.c_str());
        CHECK(!ok && !why.empty());
    };
    std::vector<std::uint8_t> t = g;
    lt::set_u32(t, 0x10 + 4 * 5, std::uint32_t(t.size() + 10));
    refused(t, "an offset past the end");
    // no stricter than the game (discfix review): a null (offset 0), an odd offset, one into the header -- taken
    t = g, lt::set_u32(t, 0x10 + 4 * 3000, 0);
    CHECK(L::game_global(t, false, out));
    t = g, lt::set_u32(t, 0x10 + 4 * 100, off(g, 100) + 1);
    CHECK(L::game_global(t, false, out));
    t = g, lt::set_u32(t, 0x10 + 4 * 7, 4);
    CHECK(L::game_global(t, false, out));
    t = g, t.resize(t.size() - 2);
    refused(t, "the last string without its end");
    t = g, t.resize(L::kGlobalBlock + 2, 0);
    refused(t, "larger than the game's block");
    t = g, lt::set_u32(t, 12, 0x7FFFFFF0);
    refused(t, "its offset table past the end");
    t = g, lt::set_u32(t, 8, 4005);
    refused(t, "fewer strings than the game asks for");
    t = g, t.resize(0x40);
    refused(t, "cut short");
    refused({}, "empty");
    // many offsets at one string: fine (and checked in one pass)
    t = g;
    for (std::uint32_t k = 0; k < 4000; ++k)
        if (k != L::kPalInserted) lt::set_u32(t, 0x10 + 4 * std::size_t(k), off(g, 4006));
    CHECK(L::game_global(t, false, out));
    // HEAD: 11 strings within 0x800 bytes
    std::string why;
    std::vector<std::string> ten;
    for (int k = 0; k < 10; ++k) ten.push_back("h");
    CHECK(!L::head_ok(i25::table(ten), &why) && !why.empty());
    std::vector<std::uint8_t> big = h;
    big.resize(L::kHeadBlock + 1, 0);
    CHECK(!L::head_ok(big));
    std::vector<std::uint8_t> hb = h;
    lt::set_u32(hb, 0x10 + 4 * 10, std::uint32_t(hb.size()));
    CHECK(!L::head_ok(hb));
    // a string past the ones the game asks for: not looked at (a HEAD of 12, its 12th past the end)
    std::vector<std::string> twelve;
    for (int k = 0; k < 12; ++k) twelve.push_back("h" + std::to_string(k));
    std::vector<std::uint8_t> h12 = i25::table(twelve);
    lt::set_u32(h12, 0x10 + 4 * 11, std::uint32_t(h12.size() + 100));
    CHECK(L::head_ok(h12));
}

// D1, D7: the import checks both tables before it writes; a damaged language is not imported and an earlier import of
// it stays whole (its GLOBAL and HEAD together)
TEST(language_import_refuses_damaged_tables) {
    namespace L = b3asset::language;
    const fs::path root = kDir / "langdamage", disc_dir = root / "disc", pref = root / "pref", data = disc_dir / "DATA";
    std::error_code ec;
    fs::remove_all(root, ec);
    std::vector<std::uint8_t> bad_g = lt::global("it");
    lt::set_u32(bad_g, 0x10 + 4 * 200, std::uint32_t(bad_g.size() + 64));
    std::vector<std::uint8_t> bad_h = lt::head("ge");
    bad_h.resize(bad_h.size() - 2);   // (its last string without its end)
    lt::put(data / "GLOBALFR.BIN", lt::global("fr")), lt::put(data / "HEADFR.BIN", lt::head("fr"));
    lt::put(data / "GLOBALIT.BIN", bad_g), lt::put(data / "HEADIT.BIN", lt::head("it"));
    lt::put(data / "GLOBALGE.BIN", lt::global("ge")), lt::put(data / "HEADGE.BIN", bad_h);
    std::vector<std::uint8_t> huge(L::kGlobalBlock + 100, 0);
    lt::put(data / "GLOBALSP.BIN", huge), lt::put(data / "HEADSP.BIN", lt::head("sp"));
    // an earlier good import of Italian and German
    const fs::path imp = L::imported_root(pref) / "DATA";
    lt::put(imp / "GLOBALIT.BIN", lt::global("it-old")), lt::put(imp / "HEADIT.BIN", lt::head("it-old"));
    lt::put(imp / "GLOBALGE.BIN", lt::global("ge-old")), lt::put(imp / "HEADGE.BIN", lt::head("ge-old"));
    std::string why;
    std::vector<L::Refused> refused;
    const auto done = L::import_from_disc(disc_dir, pref, &why, &refused);
    CHECK(done.size() == 1 && done[0].code == "FR");
    CHECK(lt::get(imp / "GLOBALFR.BIN") == lt::global("fr") && lt::get(imp / "HEADFR.BIN") == lt::head("fr"));
    CHECK(refused.size() == 3);
    for (const auto& r : refused) std::printf("  refused %s (%s): %s\n", r.language.code.c_str(), r.kept ? "earlier import kept" : "none before", r.why.c_str());
    auto refused_as = [&](const char* code, bool kept) {
        return std::any_of(refused.begin(), refused.end(), [&](const L::Refused& r) { return r.language.code == code && r.kept == kept && !r.why.empty(); });
    };
    CHECK(refused_as("IT", true) && refused_as("GE", true) && refused_as("SP", false));
    CHECK(lt::get(imp / "GLOBALIT.BIN") == lt::global("it-old") && lt::get(imp / "HEADIT.BIN") == lt::head("it-old"));
    CHECK(lt::get(imp / "GLOBALGE.BIN") == lt::global("ge-old") && lt::get(imp / "HEADGE.BIN") == lt::head("ge-old"));   // (D7)
    CHECK(!fs::exists(imp / "GLOBALSP.BIN") && !fs::exists(imp / "HEADSP.BIN"));
    for (const auto& e : fs::directory_iterator(imp)) CHECK(e.path().extension() != ".part");
    // a disc with only damaged languages: none imported, why says so
    fs::remove(data / "GLOBALFR.BIN", ec);
    const auto none = L::import_from_disc(disc_dir, root / "pref2", &why, &refused);
    CHECK(none.empty() && refused.size() == 3 && why.find("damaged") != std::string::npos);
    // a fan translation (its 2871 translated too): imported, not called damaged
    std::vector<std::string> fan;
    for (std::uint32_t k = 0; k < L::kUsGlobalCount; ++k) fan.push_back("du" + std::to_string(k));
    fan.insert(fan.begin() + L::kPalInserted, "VERBINDING VERBROKEN");
    const fs::path fan_disc = root / "fandisc";
    lt::put(fan_disc / "DATA" / "GLOBALDU.BIN", i25::table(fan)), lt::put(fan_disc / "DATA" / "HEADDU.BIN", lt::head("du"));
    const auto fan_done = L::import_from_disc(fan_disc, root / "pref3", &why, &refused);
    CHECK(fan_done.size() == 1 && fan_done[0].code == "DU" && refused.empty());
    fs::remove_all(root, ec);
}

// D3: a disc brings its own text by its program (the European and the Japanese ones), not by a missing US table
TEST(own_text_by_the_disc_program) {
    namespace L = b3asset::language;
    const fs::path root = kDir / "owntext";
    std::error_code ec;
    fs::remove_all(root, ec);
    auto disc_with = [&](const char* program) {
        const fs::path d = root / (program ? program : "none");
        fs::create_directories(d / "DATA");
        if (program) std::ofstream(d / program, std::ios::binary) << "p";
        return d;
    };
    CHECK(L::own_text(disc_with("SLES_525.84")) && L::own_text(disc_with("SLES_525.85")) && L::own_text(disc_with("SLPM_657.19")));
    CHECK(!L::own_text(disc_with("SLUS_210.50")) && !L::own_text(disc_with("SLKA_252.06")) && !L::own_text(disc_with(nullptr)));
    CHECK(!L::own_text({}));
    // a US disc without its text table (a damaged copy) is not a European one: no default language, none of its own
    const fs::path us = disc_with("SLUS_210.50");
    lt::put(us / "DATA" / "GLOBALFR.BIN", lt::global("fr")), lt::put(us / "DATA" / "HEADFR.BIN", lt::head("fr"));
    CHECK(L::disc_default(us).empty() && L::available(root / "nothing", us).empty());
    const fs::path eu = disc_with("SLES_525.85");
    lt::put(eu / "DATA" / "GLOBALFR.BIN", lt::global("fr")), lt::put(eu / "DATA" / "HEADFR.BIN", lt::head("fr"));
    CHECK(L::disc_default(eu) == "FR" && L::available(root / "nothing", eu).size() == 1);
    fs::remove_all(root, ec);
}

namespace dmg {
// a small image (isotest::Writer) and its bytes; patch(): a directory record's LBA or size, found by its name
std::vector<std::uint8_t> small_image() {
    isotest::Writer w;
    w.file("SLUS_210.50", pattern(1, 3000));
    w.file("SYSTEM.CNF", pattern(2, 40));
    w.file("DATA/GLOBAL.TXD", pattern(3, 5000));
    w.file("SOUND/AA.BIN", pattern(4, 7000));
    w.file("SOUND/ZZ.BIN", pattern(5, 20000));   // the image's last file
    const fs::path p = kDir / "dmg_src.iso";
    fs::create_directories(kDir);
    CHECK(w.write(p.string()));
    std::vector<std::uint8_t> b;
    std::ifstream f(p, std::ios::binary);
    b.assign(std::istreambuf_iterator<char>(f), {});
    return b;
}
void patch(std::vector<std::uint8_t>& img, const std::string& name, int field, std::uint32_t v) {   // field: 2 LBA, 10 size
    const auto it = std::search(img.begin(), img.end(), name.begin(), name.end());
    CHECK(it != img.end());
    if (it == img.end()) return;
    const std::size_t rec = std::size_t(it - img.begin()) - 33;
    le32(&img[rec + std::size_t(field)], v);
    be32(&img[rec + std::size_t(field) + 4], v);
}
}  // namespace dmg

// D4, D2: an image's files against its size; a file past the end refused before its size is allocated; a directory
// past the end, or a tree too large to be a disc's, is no disc image (D8)
TEST(damaged_image_sizes) {
    const std::vector<std::uint8_t> good = dmg::small_image();
    const fs::path ok = kDir / "dmg_ok.iso";
    CHECK(put_file(ok, good));
    CHECK(disc::is_image(ok) && disc::image_ends_inside(ok).empty());
    bool sized = false;
    for (const auto& e : disc::list_dir(ok / "SOUND")) sized = sized || (e.name == "ZZ.BIN" && e.size == 20000);
    CHECK(sized);   // (D4: list_dir gives a file's size)
    // a file whose record claims 2 GB: the image ends inside it
    std::vector<std::uint8_t> b = good;
    dmg::patch(b, "ZZ.BIN;1", 10, 0x7FFFF000u);
    const fs::path big = kDir / "dmg_bigfile.iso";
    CHECK(put_file(big, b));
    CHECK(disc::is_image(big) && disc::image_ends_inside(big) == "SOUND/ZZ.BIN");
    std::vector<std::uint8_t> d;
    CHECK(!disc::read_file(big / "SOUND/ZZ.BIN", d) && d.size() < 0x7FFFF000u);   // (refused, nothing allocated)
    CHECK(disc::file_size(big / "SOUND/ZZ.BIN") == 0x7FFFF000ll);
    disc::File f;
    CHECK(f.open(big / "SOUND/ZZ.BIN") && !f.whole());
    CHECK(disc::read_file(big / "SOUND/AA.BIN", d) && d == pattern(4, 7000));   // (the others as before)
    // a file whose data starts past the end
    b = good;
    dmg::patch(b, "AA.BIN;1", 2, 0x00F00000u);
    CHECK(put_file(kDir / "dmg_farfile.iso", b));
    CHECK(disc::image_ends_inside(kDir / "dmg_farfile.iso") == "SOUND/AA.BIN");
    // the image cut inside its last file (its volume size made to match: the size check alone would not see it)
    b = good;
    b.resize(b.size() - 4096);
    le32(&b[16 * 2048 + 80], std::uint32_t(b.size() / 2048));
    CHECK(put_file(kDir / "dmg_cut.iso", b));
    CHECK(disc::image_ends_inside(kDir / "dmg_cut.iso") == "SOUND/ZZ.BIN");
    // a directory past the end, or of a size past it: no disc image (no tree read from beyond it)
    b = good;
    dmg::patch(b, "SOUND", 2, 0x00F00000u);
    CHECK(put_file(kDir / "dmg_fardir.iso", b));
    CHECK(!disc::is_image(kDir / "dmg_fardir.iso") && disc::image_ends_inside(kDir / "dmg_fardir.iso").empty());
    b = good;
    dmg::patch(b, "SOUND", 10, 60u << 20);
    CHECK(put_file(kDir / "dmg_bigdir.iso", b));
    CHECK(!disc::is_image(kDir / "dmg_bigdir.iso"));
    CHECK(disc::image_ends_inside(kDir / "missing.iso").empty() && disc::image_ends_inside(kDir / "plain.bin").empty());
    // D8: directories that overlap one another (each at another LBA, 8 MB each, one inside the other's extent): past
    // 16 MB of tree, no disc image; one of them alone is still read
    for (const int depth : {1, 2}) {
        Iso iso;
        const std::uint32_t root = 18, first = 20, span = 8u << 20;
        std::vector<std::vector<std::uint8_t>> rr = {record(std::string(1, '\0'), root, 2048, 2), record(std::string(1, '\1'), root, 2048, 2),
                                                     record("D0", first, span, 2)};
        const auto rd = dir_bytes(rr);
        iso.put(root, rd.data(), rd.size());
        for (int k = 0; k < depth; ++k) {
            std::vector<std::vector<std::uint8_t>> dr = {record(std::string(1, '\0'), first + std::uint32_t(k), span, 2),
                                                         record(std::string(1, '\1'), root, 2048, 2)};
            if (k + 1 < depth) dr.push_back(record("D" + std::to_string(k + 1), first + std::uint32_t(k) + 1, span, 2));
            const auto dd = dir_bytes(dr);
            iso.put(first + std::uint32_t(k), dd.data(), dd.size());
        }
        const std::uint32_t last = first + std::uint32_t(depth) + span / 2048 + 2;
        std::vector<std::uint8_t> pvd(2048, 0), term(2048, 0), tail(2048, 0);
        pvd[0] = 1, std::memcpy(&pvd[1], "CD001", 5), pvd[6] = 1;
        le32(&pvd[80], last + 1);
        pvd[128] = 0x00, pvd[129] = 0x08;
        const auto rootrec = record(std::string(1, '\0'), root, 2048, 2);
        std::memcpy(&pvd[156], rootrec.data(), 34);
        term[0] = 255, std::memcpy(&term[1], "CD001", 5), term[6] = 1;
        iso.put(16, pvd.data(), 2048), iso.put(17, term.data(), 2048), iso.put(last, tail.data(), 2048);
        const fs::path p = kDir / ("dmg_overlap" + std::to_string(depth) + ".iso");
        CHECK(write_image(iso, p, 0));
        CHECK(disc::is_image(p) == (depth == 1));
    }
}

// D4 on a CHD: a whole one is whole (no file opened but the last), one cut short ends inside its last file
TEST(chd_ends_inside) {
    Spec spec;
    const std::vector<std::uint8_t>& iso = cooked(spec);
    chdtest::Options z;
    z.codec = chdtest::Codec::kZlib;
    z.hunkbytes = 8192;
    const chdtest::Image img = chdtest::write(iso, z);
    CHECK(put_file(kDir / "ends_ok.chd", img.bytes));
    CHECK(disc::is_image(kDir / "ends_ok.chd") && disc::image_ends_inside(kDir / "ends_ok.chd").empty());
    std::size_t last = img.hunk_at.size();
    while (last > 0 && img.hunk_at[last - 1] == 0) --last;
    std::vector<std::uint8_t> cut(img.bytes.begin(), img.bytes.begin() + std::ptrdiff_t(img.hunk_at[last - 1] + 1));
    CHECK(put_file(kDir / "ends_cut.chd", cut));
    const std::string t = disc::image_ends_inside(kDir / "ends_cut.chd");
    std::printf("  cut CHD ends inside: %s\n", t.c_str());
    CHECK(disc::is_image(kDir / "ends_cut.chd") && !t.empty());
}

// D9: a file held in memory answers for its path (the game's text table in the US ids when it could not be written)
TEST(memory_files) {
    const fs::path p = kDir / "mem" / "GLOBALFR.BIN";
    const std::vector<std::uint8_t> bytes = pattern(9, 5000);
    CHECK(!disc::exists(p));
    disc::set_memory_file(p, std::make_shared<const std::vector<std::uint8_t>>(bytes));
    std::vector<std::uint8_t> d;
    CHECK(disc::exists(p) && disc::is_file(p) && !disc::is_dir(p) && disc::file_size(p) == 5000);
    CHECK(disc::read_file(p, d) && d == bytes);
    CHECK(disc::read_file(kDir / "mem" / "x" / ".." / "GLOBALFR.BIN", d) && d == bytes);   // (by its normal path)
    disc::File f;
    std::uint8_t buf[100];
    CHECK(f.open(p) && f.size() == 5000 && f.whole() && f.read_at(4950, buf, sizeof buf) == 50 && std::memcmp(buf, bytes.data() + 4950, 50) == 0);
    CHECK(f.read_at(5000, buf, 1) == 0);
    disc::set_memory_file(p, nullptr);
    CHECK(!disc::exists(p) && !disc::read_file(p, d));
    CHECK(f.read_at(0, buf, 10) == 10);   // (an open one keeps its bytes)
}

// discfix: the start's boxes about the game's text in every language of the port's tables, each with the English one's
// `{}`s; an unknown or English setting gives the English
// langfix (review): the boxes' language: once settled (English too) no file is read; before that a stop path reads
// nothing and says it in English; a reader that throws: English
// the stop box's error when the run writes no log (stop_detail.h): one line, the home folder and the user name out of it,
// at most kStopDetailMax characters (cut on a character, "..." after it)
TEST(stop_detail_one_line_no_names) {
    using b3native::stop_detail;
    CHECK(stop_detail("cannot read\n/home/alex/b3/game/DATA/X.BIN\r\n(gone)", "/home/alex", "alex") == "cannot read ~/b3/game/DATA/X.BIN (gone)");
    CHECK(stop_detail("C:\\Users\\Alex\\Saves\\profile-1.sav: denied", "C:\\Users\\Alex", "Alex") == "~\\Saves\\profile-1.sav: denied");
    CHECK(stop_detail("c:/users/alex/x and D:\\Games\\alex\\y", "C:\\Users\\Alex", "Alex") == "~/x and D:\\Games\\<user>\\y");
    CHECK(stop_detail("  a  b  ", "", "") == "a b");
    const std::string long_one = std::string(154, 'x') + "\xC3\xA9\xC3\xA9\xC3\xA9" + std::string(40, 'y');
    const std::string cut = stop_detail(long_one, "", "");
    CHECK(cut.size() <= b3native::kStopDetailMax && cut.compare(cut.size() - 3, 3, "...") == 0);
    CHECK((static_cast<unsigned char>(cut[cut.size() - 4]) & 0xC0) != 0xC0);   // (no character cut in two)
    CHECK(stop_detail("short", "/home/alex", "a") == "short");   // (a one-letter user name is not taken out)
    // the no-log bug-report line promises no log, in every language
    for (const b3settings::i18n::Table& t : b3settings::i18n::kTables)
        CHECK(!b3native::start_word(b3native::StartWord::kStopBugReportNoLog, t.code).empty());
    CHECK(b3native::start_word(b3native::StartWord::kStopBugReportNoLog, "").find("log") == std::string::npos);
}

TEST(box_language_reads_only_at_the_start) {
    int reads = 0;
    auto read = [&reads] { ++reads; return std::string("GE"); };
    b3native::BoxLanguage unsettled;
    CHECK(unsettled.get(true, read).empty() && reads == 0);    // a stop path: nothing read, English
    CHECK(unsettled.get(false, read) == "GE" && reads == 1);   // the start: read
    CHECK(unsettled.get(false, [&reads]() -> std::string { ++reads; throw std::runtime_error("unreadable"); }).empty() && reads == 2);
    b3native::BoxLanguage english;
    english.settle("");
    CHECK(english.settled() && english.get(false, read).empty() && english.get(true, read).empty() && reads == 2);
    b3native::BoxLanguage japanese;
    japanese.settle("JA");
    japanese.settle("FR");   // (once)
    CHECK(japanese.get(true, read) == "JA" && japanese.get(false, read) == "JA" && reads == 2);
}

// readfix2 [6]: a decoder given back while another reader's open of a further one is failing (its lock released) must
// wake that reader: it takes the one given back -- it had waited for a notify already sent, for ever
TEST(reader_pool_wakes_a_reader_whose_open_failed) {
    b3asset::ReaderPool<int> pool;
    int first = 1, second = 2;
    int* a = pool.take(&first, 3, [] { return static_cast<int*>(nullptr); });   // (reader A: the image's own handle)
    CHECK(a == &first);
    std::atomic<int*> got{nullptr};
    std::atomic<bool> done{false};
    std::thread b([&] {   // reader B: none free, its open fails -- and A gives its decoder back during that open
        got = pool.take(&first, 3, [&] { pool.give(a); return static_cast<int*>(nullptr); });
        done = true;
    });
    for (int i = 0; i < 300 && !done; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    if (!done) {   // (the old pool: B waits for ever -- the test cannot end it, so it fails the run here)
        std::printf("  FAIL reader B still waiting after 3 s: the give during its failed open was lost\n");
        std::fflush(stdout);
        std::_Exit(1);
    }
    b.join();
    CHECK(got.load() == &first);
    (void)second;
}

TEST(start_words_every_language) {
    namespace B = b3native;
    auto holes = [](const std::string& x) { std::size_t n = 0; for (std::size_t p = x.find("{}"); p != std::string::npos; p = x.find("{}", p + 2)) ++n; return n; };
    for (const b3settings::i18n::Table& t : b3settings::i18n::kTables) {
        const std::string code = t.code;
        const B::StartWords& w = B::start_words(code);
        CHECK(std::string(w.code) == t.code);
        for (int k = 0; k < static_cast<int>(B::StartWord::kCount); ++k) {
            const std::string s = w.word[k], en = B::kStartWords[0].word[k];
            CHECK(!s.empty() && holes(s) == holes(en) && (B::start_word_title(static_cast<B::StartWord>(k)) || s != en));
        }
    }
    {   // (readfix R13: JA in the characters the launcher's Japanese table already uses -- start_words.h's rule, now checked)
        std::string have;
        for (const b3settings::i18n::Table& t : b3settings::i18n::kTables)
            if (std::string(t.code) == "JA")
                for (std::size_t i = 0; i < t.count; ++i) have += t.entries[i].text;
        auto chars = [](const std::string& x) {   // the UTF-8 sequences past ASCII
            std::vector<std::string> v;
            for (std::size_t i = 0; i < x.size();) {
                const unsigned char c = static_cast<unsigned char>(x[i]);
                const std::size_t n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
                if (c >= 0x80) v.push_back(x.substr(i, n));
                i += n;
            }
            return v;
        };
        const B::StartWords& ja = B::start_words("JA");
        bool all = true;
        for (int k = 0; k < static_cast<int>(B::StartWord::kCount); ++k)
            for (const std::string& c : chars(ja.word[k]))
                if (have.find(c) == std::string::npos) { all = false; std::printf("  start word %d: %s not in the launcher's Japanese table\n", k, c.c_str()); }
        CHECK(all);
    }
    CHECK(B::start_word(B::StartWord::kTitleLanguage, "") == "Language" && B::start_word(B::StartWord::kTitleLanguage, "EN") == "Language" &&
          B::start_word(B::StartWord::kTitleLanguage, "XX") == "Language");
    CHECK(B::start_word_f(B::StartWord::kRefusedImported, "FR", {"Italiano (Italian) (x)", "English (US)"}).find("Italiano (Italian) (x)") !=
          std::string::npos);
    CHECK(B::start_word(B::StartWord::kNoText, "") ==
          "The game's text on this disc cannot be read: the disc image or copy is damaged. Make it again from your disc.");
    // saves160: the box names the language by its own name only (the file and what is wrong: the log)
    CHECK(B::start_word_f(B::StartWord::kRefusedImported, "FR", {b3asset::language::own_name("IT"), b3asset::language::own_name("US")}) ==
          "Italiano : le texte du jeu dans cette langue ne peut pas \xC3\xAAtre utilis\xC3\xA9, son fichier est endommag\xC3\xA9. Le jeu affiche "
          "English (US) \xC3\xA0 la place. Importez de nouveau la langue.");
    CHECK(b3asset::language::own_name("GE") == "Deutsch" && b3asset::language::own_name("EN") == "English (UK)" &&
          b3asset::language::own_name("XX") == "XX");
}

TEST_MAIN("test_discfs")
