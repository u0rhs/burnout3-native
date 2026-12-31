// src/native/read_ahead.cpp (discahead): see read_ahead.h.
#include "read_ahead.h"

#include "b3asset/rwsheader.h"   // streamslow: a stream's segment starts
#include "b3port/fileio.h"   // b3io::u8path
#include "b3port/spawn.h"   // spawnsafe (the worker)

#include <algorithm>
#include <cctype>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <list>
#include <map>
#include <set>
#include <system_error>
#include <thread>
#include <vector>

namespace b3native::platform::disc {

namespace fs = std::filesystem;

namespace {
std::atomic<std::uint64_t> g_starts_bytes{0};   // streamslow: the warm starts' bytes of the states alive
}  // namespace

struct ReadAhead::State {
    ~State() {   // (its warm starts' share given back)
        for (const auto& kv : starts) g_starts_bytes -= kv.second.size();
    }
    std::mutex m;
    std::condition_variable cv;
    b3asset::disc::File f;                   // (a copy shares the open file: reads from any thread; closed while no reader
                                             // has the file open -- its bytes kept, the file opened again by the next)
    int readers = 0;                         // the ReadAheads holding this state
    std::string name;
    std::uint64_t size = 0;
    std::vector<std::uint8_t> head;          // streamslow: the file's first bytes as the game first read them (a re-open's header)
    std::map<std::uint64_t, std::vector<std::uint8_t>> starts;   // streamslow: each segment's first kStart bytes (a stream's
    bool starts_asked = false;                                   // songs / lines: the game's next place is one of them)
    std::list<std::pair<std::uint64_t, std::vector<std::uint8_t>>> seeks;   // streamslow: the first read at each of the last
                                                                             // few places read out of sequence (a song's start: the re-open goes back to it)
    std::uint64_t at = 0;                    // the block held: [at, at + data.size())
    std::vector<std::uint8_t> data;
    bool busy = false;                       // a worker is reading [job_at, job_at + job_n), 64 KB at a time
    std::uint64_t job_at = 0, job_n = 0, trim_to = 0;   // (what lies before trim_to is read: dropped as a block comes)
};

namespace {
std::atomic<int> g_enabled{-1};

bool strcasecmp_ascii(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (std::toupper(static_cast<unsigned char>(a[i])) != std::toupper(static_cast<unsigned char>(b[i]))) return false;
    return true;
}

// streamslow: what is said about a slow read, at most once a second for a file: how long the game waited for it, or
// that a read ahead took long while the game had what it needed (the game's own waits are said by the game's path)
void say(const std::string& name, const char* what, double ms) {
    // (never freed: a worker that finishes a slow read during the exit still finds them)
    static auto& m = *new std::mutex;
    static auto& last = *new std::map<std::string, std::chrono::steady_clock::time_point>;
    const auto now = std::chrono::steady_clock::now();
    {
        std::lock_guard<std::mutex> l(m);
        auto it = last.find(name);
        if (it != last.end() && now - it->second < std::chrono::seconds(1)) return;
        last[name] = now;
    }
    std::printf("disc: %s %s: %.0f ms (the drive was asleep? Windows' Balanced plan lets it)\n", what, name.c_str(), ms);
    std::fflush(stdout);
}

// streamslow: one state per file, kept for the next opener after a close (the race's music opens its file again every
// few seconds: its header and the block held are read from memory then); the 16 files read last
std::shared_ptr<ReadAhead::State> shared_state(const b3asset::disc::File& f, const std::string& name, std::uint64_t size) {
    static auto& m = *new std::mutex;   // (never freed, as say's)
    static auto& kept = *new std::list<std::pair<std::string, std::shared_ptr<ReadAhead::State>>>;
    // (the path as opened -- a mod's file is its own path -- its size and its last change: a file replaced in place is
    // another file; a file in an image: the image's)
    std::error_code ec;
    fs::path stamped = b3io::u8path(f.name());
    long long stamp = 0;
    for (int up = 0; up < 8 && !stamped.empty(); ++up, stamped = stamped.parent_path()) {
        const auto t = fs::last_write_time(stamped, ec);
        if (!ec && fs::is_regular_file(stamped, ec)) { stamp = static_cast<long long>(t.time_since_epoch().count()); break; }
        if (stamped == stamped.parent_path()) break;
    }
    const std::string key = f.name() + '\n' + std::to_string(size) + '\n' + std::to_string(stamp);
    std::lock_guard<std::mutex> l(m);
    for (auto it = kept.begin(); it != kept.end(); ++it)
        if (it->first == key) {
            kept.splice(kept.begin(), kept, it);
            return it->second;
        }
    auto st = std::make_shared<ReadAhead::State>();
    st->f = f;
    st->name = name;
    st->size = size;
    kept.emplace_front(key, st);
    // (over 16: the least recently read file goes -- one that is not a stream first: a track's load opens many files,
    // and the music's song starts must still be there at the race)
    while (kept.size() > 16) {
        auto victim = std::prev(kept.end());
        for (auto it = kept.end(); it != kept.begin();) {
            --it;
            std::lock_guard<std::mutex> g(it->second->m);
            if (!it->second->starts_asked) { victim = it; break; }
        }
        kept.erase(victim);
    }
    return st;
}

// streamslow (a test hook): B3NATIVE_TEST_SLOW_READ=<file name>:<n>:<ms>[,...] -- the n-th read of that file (1 the
// first; the game's own and the read-ahead's, counted together, in the order they start) takes <ms> longer, as a disc
// that wakes up slowly would. Unset: nothing (one check of a static).
void test_slow(const std::string& name) {
    struct Rule { std::string file; std::uint64_t nth; unsigned ms; };
    static const std::vector<Rule>& rules = *new std::vector<Rule>([] {
        std::vector<Rule> r;
        const char* e = std::getenv("B3NATIVE_TEST_SLOW_READ");
        if (!(e && *e)) return r;
        std::string all = e;
        for (std::size_t at = 0; at < all.size();) {
            std::size_t end = all.find(',', at);
            if (end == std::string::npos) end = all.size();
            const std::string one = all.substr(at, end - at);
            at = end + 1;
            const std::size_t c1 = one.find(':'), c2 = one.rfind(':');
            if (c1 == std::string::npos || c2 == c1) continue;
            r.push_back({one.substr(0, c1), std::strtoull(one.c_str() + c1 + 1, nullptr, 10), unsigned(std::strtoul(one.c_str() + c2 + 1, nullptr, 10))});
        }
        return r;
    }());
    if (rules.empty()) return;
    static auto& m = *new std::mutex;
    static auto& count = *new std::map<std::string, std::uint64_t>;
    unsigned wait = 0;
    {
        std::lock_guard<std::mutex> l(m);
        const std::uint64_t k = ++count[name];
        for (const Rule& r : rules)
            if (r.nth == k && strcasecmp_ascii(r.file, name)) wait += r.ms;
    }
    if (wait) {
        std::printf("disc: test: read %s held %u ms (B3NATIVE_TEST_SLOW_READ)\n", name.c_str(), wait);
        std::fflush(stdout);
        std::this_thread::sleep_for(std::chrono::milliseconds(wait));
    }
}

// [pos, pos + n) from memory (true): the file's header as first read, or the block read ahead -- waiting while the
// worker is reading toward it, for its own bytes only (the worker publishes 64 KB at a time); `waited`: the wall time
bool take(ReadAhead::State& a, std::uint64_t pos, void* dst, std::size_t n, double& waited) {
    std::unique_lock<std::mutex> l(a.m);
    if (pos + n <= a.head.size()) {
        std::memcpy(dst, a.head.data() + pos, n);
        return true;
    }
    for (const auto& [at, bytes] : a.seeks)
        if (pos >= at && pos + n <= at + bytes.size()) {
            std::memcpy(dst, bytes.data() + (pos - at), n);
            return true;
        }
    if (auto it = a.starts.upper_bound(pos); it != a.starts.begin()) {
        --it;
        if (pos + n <= it->first + it->second.size()) {
            std::memcpy(dst, it->second.data() + (pos - it->first), n);
            return true;
        }
    }
    const auto t0 = std::chrono::steady_clock::now();
    bool waits = false;
    for (;;) {
        if (pos >= a.at && pos + n <= a.at + a.data.size()) {
            std::memcpy(dst, a.data.data() + (pos - a.at), n);
            break;
        }
        // (the worker reading toward it: its block starts at or before pos, or continues the one held, which holds pos)
        const std::uint64_t job_end = a.job_at + a.job_n;
        const bool coming = a.busy && pos + n <= job_end && (pos >= a.job_at || (pos >= a.at && a.job_at == a.at + a.data.size()));
        if (!coming) {   // (a wait that ended without them -- the worker's read failed -- is said too)
            if (waits) waited = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            return false;
        }
        waits = true;
        a.cv.wait(l);
    }
    if (waits) waited = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return true;
}

// The next block read on a worker while half a block is still held past `end` (the game's next read): the window
// [at, held end) grows at its end and drops what was read; elsewhere (a jump) a new window from `end`. Read and
// published 64 KB at a time, so a read waits for its own bytes, not the whole block.
void next(const std::shared_ptr<ReadAhead::State>& ap, std::uint64_t end, std::size_t n) {
    ReadAhead::State& a = *ap;
    b3asset::disc::File job_file;
    const std::uint64_t block = std::max<std::uint64_t>(ReadAhead::kMin, std::min<std::uint64_t>(16ull * n, ReadAhead::kMax));
    {
        std::lock_guard<std::mutex> l(a.m);
        if (a.busy) return;
        const std::uint64_t held_end = a.at + a.data.size();
        const bool inside = end >= a.at && end <= held_end;
        if (inside && held_end - end >= block / 2) return;   // (enough held ahead)
        const std::uint64_t from = inside ? held_end : end;
        const std::uint64_t want = std::min<std::uint64_t>(block, a.size > from ? a.size - from : 0);
        if (want == 0) return;
        a.busy = true;
        a.job_at = from;
        a.job_n = want;
        a.trim_to = end;
        job_file = a.f;   // (the job's own: the state's may be closed meanwhile)
    }
    try {   // spawnsafe: refused, no read-ahead this time (the game reads as before)
        if (b3port::spawn_refused()) throw std::system_error(std::make_error_code(std::errc::resource_unavailable_try_again));
        std::thread([ap, job_file] {
            ReadAhead::State& w = *ap;
            constexpr std::uint64_t kPiece = 64 * 1024;
            const auto t0 = std::chrono::steady_clock::now();
            test_slow(w.name);
            std::vector<std::uint8_t> buf;
            for (std::uint64_t off = 0;;) {
                const std::uint64_t k = std::min<std::uint64_t>(kPiece, w.job_n - off);
                buf.resize(static_cast<std::size_t>(k));
                const std::int64_t got = job_file.read_at(w.job_at + off, buf.data(), buf.size());
                const bool done = got < std::int64_t(k) || off + k == w.job_n;
                {
                    std::lock_guard<std::mutex> l(w.m);
                    if (got > 0) {
                        buf.resize(static_cast<std::size_t>(got));
                        const std::uint64_t piece_at = w.job_at + off;
                        if (piece_at == w.at + w.data.size()) {   // (the window grows; what was read goes, once)
                            if (off == 0 && w.trim_to >= w.at) {
                                const std::size_t drop = static_cast<std::size_t>(std::min<std::uint64_t>(w.trim_to - w.at, w.data.size()));
                                w.data.erase(w.data.begin(), w.data.begin() + std::ptrdiff_t(drop));
                                w.at += drop;
                            }
                            w.data.insert(w.data.end(), buf.begin(), buf.end());
                        } else {   // (a new window: this piece starts it)
                            w.at = piece_at;
                            w.data.assign(buf.begin(), buf.end());
                        }
                    }
                    if (got < std::int64_t(k)) w.job_n = off + std::uint64_t(got > 0 ? got : 0);   // (an error or the end: the job stops here)
                    // Publish the last bytes and release the job together. Otherwise a reader can
                    // drain the window while next() still sees busy and misses the refill.
                    if (done) w.busy = false;
                }
                w.cv.notify_all();
                if (done) break;   // a new worker may already own the job fields
                off += k;
            }
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            if (ms > ReadAhead::kSlowMs) say(w.name, "a slow read ahead of", ms);
        }).detach();
    } catch (const std::system_error&) {
        b3port::spawn_note("the disc's read-ahead");
        std::lock_guard<std::mutex> l(a.m);
        a.busy = false;
    }
}

// streamslow: a stream's segment starts read on a worker once its header is known (the race's music seeks to a song's
// start right after its header: that read and the next were the game's own, in place, a held frame on a slow disc).
// kStart a segment (two of the game's 64 KB reads), 64 segments a file at most, kStartsAll in all the files kept.
constexpr std::uint64_t kStart = 128 * 1024, kStartsAll = 32ull << 20;
void read_starts_now(ReadAhead::State& w, const b3asset::disc::File& file, std::vector<std::pair<std::uint64_t, std::uint64_t>> places) {
    if (places.size() > 64) places.resize(64);
    for (const auto& [at, size] : places) {
        const std::uint64_t k = std::min<std::uint64_t>(kStart, std::min<std::uint64_t>(size, at < w.size ? w.size - at : 0));
        if (k == 0 || g_starts_bytes.load() + k > kStartsAll) continue;
        std::vector<std::uint8_t> buf(static_cast<std::size_t>(k));
        if (file.read_at(at, buf.data(), buf.size()) != std::int64_t(k)) continue;
        g_starts_bytes += k;
        std::lock_guard<std::mutex> l(w.m);
        w.starts.emplace(at, std::move(buf));
    }
}
void read_starts(const std::shared_ptr<ReadAhead::State>& ap, const b3asset::disc::File& file,
                 std::vector<std::pair<std::uint64_t, std::uint64_t>> places) {
    if (places.size() > 64) places.resize(64);
    try {
        if (b3port::spawn_refused()) throw std::system_error(std::make_error_code(std::errc::resource_unavailable_try_again));
        std::thread([ap, file, places] {
            ReadAhead::State& w = *ap;
            read_starts_now(w, file, places);
        }).detach();
    } catch (const std::system_error&) {
        b3port::spawn_note("the disc's read-ahead");
    }
}
}  // namespace

namespace {
bool rws_name(const std::string& name) {
    return name.size() > 4 && strcasecmp_ascii(name.substr(name.size() - 4), ".RWS");
}
}  // namespace

void ReadAhead::warm(const b3asset::disc::File& f, const std::string& name, std::uint64_t size, std::uint64_t lead) {
    if (!enabled() || size == 0) return;
    auto st = shared_state(f, name, size);
    {
        std::lock_guard<std::mutex> l(st->m);
        if (st->readers == 0) st->f.close();   // (no reader yet: the worker reads with its own copy)
        if (st->starts_asked) return;
        st->starts_asked = true;
    }
    try {   // (on a worker: the header and the segments' starts; the game's reads go on meanwhile, in place if earlier)
        if (b3port::spawn_refused()) throw std::system_error(std::make_error_code(std::errc::resource_unavailable_try_again));
        std::thread([st, lead, f] {
            test_slow(st->name);   // (B3NATIVE_TEST_SLOW_READ: the warm read counts as one)
            if (lead) {   // (a movie: its start)
                const std::uint64_t k = std::min<std::uint64_t>(lead, st->size);
                if (g_starts_bytes.load() + k > kStartsAll) return;
                std::vector<std::uint8_t> b(static_cast<std::size_t>(k));
                if (f.read_at(0, b.data(), b.size()) != std::int64_t(k)) return;
                g_starts_bytes += k;
                std::lock_guard<std::mutex> l(st->m);
                st->starts.emplace(0, std::move(b));
                return;
            }
            std::vector<std::uint8_t> head(static_cast<std::size_t>(std::min<std::uint64_t>(kHead, st->size)));
            if (f.read_at(0, head.data(), head.size()) != std::int64_t(head.size())) return;
            auto places = b3asset::rws::segment_starts(head.data(), head.size());
            {
                std::lock_guard<std::mutex> l(st->m);
                if (st->head.size() < head.size()) st->head = head;
            }
            read_starts_now(*st, f, std::move(places));
        }).detach();
    } catch (const std::system_error&) {
        b3port::spawn_note("the disc's read-ahead");
    }
}

bool ReadAhead::enabled() {
    const int o = g_enabled.load();
    if (o >= 0) return o != 0;
    static const bool on = [] { const char* e = std::getenv("B3_DISC_AHEAD"); return !(e && *e == '0'); }();
    return on;
}
void ReadAhead::set_enabled(int on) { g_enabled.store(on < 0 ? -1 : (on ? 1 : 0)); }

// streamslow (a check): B3NATIVE_DISC_TRACE=<file name>: each of its reads, how it was served and how long the game waited
bool traced(const std::string& name) {
    static const std::string& want = *new std::string([] { const char* e = std::getenv("B3NATIVE_DISC_TRACE"); return std::string(e ? e : ""); }());
    return !want.empty() && strcasecmp_ascii(want, name);
}

void ReadAhead::read(const b3asset::disc::File& f, const std::string& name, std::uint64_t size, std::uint64_t pos, void* dst, std::size_t n,
                     const std::function<void(std::uint64_t, void*, std::size_t)>& direct) {
    if (n == 0) return;
    const bool trace = traced(name);
    const auto tr0 = std::chrono::steady_clock::now();
    const bool seq = pos == last_end_;
    last_end_ = pos + n;
    const bool small = n <= kBig;
    if (enabled() && !st_) {
        st_ = shared_state(f, name, size);
        std::lock_guard<std::mutex> l(st_->m);
        ++st_->readers;
        if (!st_->f.is_open()) st_->f = f;   // (the file again: its handle went with the last reader)
    }
    std::uint64_t held_at = 0, held_end = 0;
    bool busy = false;
    if (trace && st_) {
        std::lock_guard<std::mutex> l(st_->m);
        held_at = st_->at, held_end = st_->at + st_->data.size(), busy = st_->busy;
    }
    double waited = 0;
    const bool from_memory = st_ && take(*st_, pos, dst, n, waited);   // (a big read too, when memory holds it: a movie's warm start)
    if (from_memory) {
        if (seq) ++hits_;
        else ++reopened_;
        if (waited > kSlowMs) say(name, "the game waited for the read ahead of", waited);
    } else {
        if (seq && st_) ++misses_;
        const auto t0 = std::chrono::steady_clock::now();
        test_slow(name);
        direct(pos, dst, n);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (ms > kSlowMs) say(name, "the game waited for a read in place of", ms);
        if (st_ && pos == 0 && n <= kHead) {   // (the file's header: kept for the next opener)
            bool ask = false;
            {
                std::lock_guard<std::mutex> l(st_->m);
                if (st_->head.size() < n) st_->head.assign(static_cast<const std::uint8_t*>(dst), static_cast<const std::uint8_t*>(dst) + n);
                ask = !st_->starts_asked && rws_name(name);
                st_->starts_asked = st_->starts_asked || ask;
            }
            if (ask)   // (a stream: its segments' starts read ahead)
                if (auto places = b3asset::rws::segment_starts(static_cast<const std::uint8_t*>(dst), n); !places.empty())
                    read_starts(st_, f, std::move(places));
        } else if (st_ && !seq && small) {   // (a place read out of sequence: its first bytes kept, the last 4 places)
            std::lock_guard<std::mutex> l(st_->m);
            const std::size_t keep = std::min(n, kHead);
            st_->seeks.emplace_front(pos, std::vector<std::uint8_t>(static_cast<const std::uint8_t*>(dst), static_cast<const std::uint8_t*>(dst) + keep));
            if (st_->seeks.size() > 4) st_->seeks.pop_back();
        }
    }
    if (trace)
        std::printf("disc: trace %s: %llu +%zu %s, held [%llu, %llu)%s, %.1f ms\n", name.c_str(), (unsigned long long)pos, n,
                    from_memory ? (seq ? "from the block" : "from memory (not in sequence)") : seq ? "in place (not held)" : "in place (not in sequence)",
                    (unsigned long long)held_at, (unsigned long long)held_end, busy ? ", the worker busy" : "",
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tr0).count());
    // (not after the header: the stream seeks to its data next, and a block from 2048 would take the place of the one
    // held there)
    if (small && st_ && !(pos == 0 && n <= kHead)) next(st_, pos + n, n);
}

ReadAhead::~ReadAhead() { release(); }
ReadAhead::ReadAhead(const ReadAhead& o) : st_(o.st_), last_end_(o.last_end_) {
    if (st_) { std::lock_guard<std::mutex> l(st_->m); ++st_->readers; }
}
ReadAhead& ReadAhead::operator=(const ReadAhead& o) {
    if (this != &o) {
        release();
        st_ = o.st_;
        last_end_ = o.last_end_;
        hits_ = misses_ = reopened_ = 0;
        if (st_) { std::lock_guard<std::mutex> l(st_->m); ++st_->readers; }
    }
    return *this;
}
ReadAhead::ReadAhead(ReadAhead&& o) noexcept
    : st_(std::move(o.st_)), last_end_(o.last_end_), hits_(o.hits_), misses_(o.misses_), reopened_(o.reopened_) {}
ReadAhead& ReadAhead::operator=(ReadAhead&& o) noexcept {
    if (this != &o) {
        release();
        st_ = std::move(o.st_);
        last_end_ = o.last_end_, hits_ = o.hits_, misses_ = o.misses_, reopened_ = o.reopened_;
    }
    return *this;
}
// (the last reader of a file gone: its handle goes too -- the bytes stay; Windows lets the player replace or delete the
// file, or remove its drive, as before the kept states)
void ReadAhead::release() {
    if (!st_) return;
    {
        std::lock_guard<std::mutex> l(st_->m);
        if (--st_->readers <= 0) {
            st_->readers = 0;
            st_->f.close();
        }
    }
    st_.reset();
}

std::uint64_t ReadAhead::hits() const { return hits_; }
std::uint64_t ReadAhead::misses() const { return misses_; }
std::string ReadAhead::report(const std::string& name) const {
    const std::uint64_t h = hits(), m = misses();
    if (h + m < 64) return {};
    char b[96];
    std::snprintf(b, sizeof b, ": %llu reads in sequence, %llu from the read-ahead", static_cast<unsigned long long>(h + m),
                  static_cast<unsigned long long>(h));
    return "disc: " + name + b;
}

}  // namespace b3native::platform::disc
