// hdpackdl: the HD Textures page's Download and install (src/b3launcher/hdpack.h) and the 7z reader it unpacks with
// (src/b3launcher/sevenzip.h). Synthetic archives only (no game data): the LZMA / LZMA2 samples of
// tests/sevenzip_samples.h (made by tests/make_sevenzip_samples.py), and archives written here byte by byte (stored
// data, names and attributes of every kind). The download runs against a made-up server (redirects, a stopped
// download continued, a changed file, a server that ignores Range). Writes under build/test_launcher_hdpack.scratch.
#include "test.h"

#include "../src/b3launcher/hdpack.h"
#include "../src/b3launcher/sevenzip.h"
#include "../src/native/sha256.h"
#include "sevenzip_samples.h"
#include "b3port/fileio.h"
#include "b3settings/i18n.h"

#include <algorithm>

#include <cstring>
#include <fstream>
#include <map>
#include <sstream>

namespace fs = std::filesystem;
namespace sz = b3launcher::sevenzip;
namespace hp = b3launcher::hdpack;

namespace {

const fs::path kRoot = fs::path("build") / "test_launcher_hdpack.scratch";

std::string read_file(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::ostringstream s;
    s << f.rdbuf();
    return s.str();
}
void write_file(const fs::path& p, const std::string& b) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << b;
}
fs::path fresh(const std::string& name) {
    const fs::path d = kRoot / name;
    std::error_code ec;
    fs::remove_all(d, ec);
    fs::create_directories(d);
    return d;
}
std::string bytes_of(const unsigned char* p, std::size_t n) { return std::string(reinterpret_cast<const char*>(p), n); }

// the samples' made-up files (tests/make_sevenzip_samples.py makes the same)
std::string big_file() {
    std::string block(4096, '\0');
    for (int i = 0; i < 4096; ++i) block[i] = char(i & 0xFF);
    std::string out;
    for (int k = 0; k < 3 * 1024 * 1024 / 4096; ++k) {
        std::string b = block;
        b[k % 4096] = char(k & 0xFF);
        out += b;
    }
    return out;
}
std::string noise(int n, std::uint32_t seed) {
    std::string out;
    std::uint32_t x = seed;
    for (int i = 0; i < n; ++i) {
        x = (x * 1103515245u + 12345u) & 0x7FFFFFFFu;
        out += char((x >> 16) & 0xFF);
    }
    return out;
}

// ---- 7z archives written here: a plain header, one folder of stored data (Copy, or LZMA2's stored chunks) ----
std::string num(std::uint64_t v) {
    int n = 0;
    while (n < 8 && v >= (std::uint64_t(1) << (7 * (n + 1)))) ++n;
    std::string s;
    if (n == 0) return std::string(1, char(v));
    if (n == 8) {
        s += char(0xFF);
        for (int i = 0; i < 8; ++i) s += char(v >> (8 * i));
        return s;
    }
    s += char(((0xFF << (8 - n)) & 0xFF) | (v >> (8 * n)));
    for (int i = 0; i < n; ++i) s += char(v >> (8 * i));
    return s;
}
std::string u32(std::uint32_t v) {
    std::string s;
    for (int i = 0; i < 4; ++i) s += char(v >> (8 * i));
    return s;
}
std::string u64(std::uint64_t v) {
    std::string s;
    for (int i = 0; i < 8; ++i) s += char(v >> (8 * i));
    return s;
}
std::string bitvec(const std::vector<bool>& b) {
    std::string s((b.size() + 7) / 8, '\0');
    for (std::size_t i = 0; i < b.size(); ++i)
        if (b[i]) s[i / 8] = char(s[i / 8] | (0x80 >> (i % 8)));
    return s;
}
std::string utf16(const std::string& u8) {   // ASCII and 2-byte UTF-8 are enough here
    std::string s;
    for (std::size_t i = 0; i < u8.size(); ++i) {
        unsigned c = static_cast<unsigned char>(u8[i]);
        if (c >= 0xC0 && i + 1 < u8.size()) c = ((c & 0x1F) << 6) | (static_cast<unsigned char>(u8[++i]) & 0x3F);
        s += char(c & 0xFF);
        s += char(c >> 8);
    }
    return s;
}
struct WItem {
    std::string name, data;
    bool dir = false;
    std::uint32_t attrib = 0;
    bool has_attrib = false;
};
struct WOpts {
    std::string method = std::string("\x00", 1);   // Copy; "\x21": LZMA2 (stored chunks); anything else: as given
    std::string props;
    bool bad_crc = false;                          // a file's CRC wrong
    std::string raw_body;                          // instead of the data: these packed bytes (unpack size: the files')
};
std::string lzma2_stored(const std::string& d) {
    std::string s;
    for (std::size_t at = 0; at < d.size(); at += 65536) {
        const std::size_t n = std::min<std::size_t>(65536, d.size() - at);
        s += char(at == 0 ? 1 : 2);
        s += char((n - 1) >> 8);
        s += char((n - 1) & 0xFF);
        s += d.substr(at, n);
    }
    return s + std::string(1, '\0');
}
std::string make7z(const std::vector<WItem>& items, const WOpts& o = {}) {
    std::string data;
    std::vector<std::uint64_t> sizes;
    std::vector<std::uint32_t> crcs;
    for (const WItem& it : items)
        if (!it.dir && !it.data.empty()) {
            data += it.data;
            sizes.push_back(it.data.size());
            crcs.push_back(sz::crc32(0, it.data.data(), it.data.size()) ^ (o.bad_crc && crcs.empty() ? 1u : 0u));
        }
    std::string packed = !o.raw_body.empty() ? o.raw_body : o.method == "\x21" ? lzma2_stored(data) : data;
    std::string props = o.props.empty() && o.method == "\x21" ? std::string(1, char(16)) : o.props;
    std::string h = "\x01\x04";
    if (!sizes.empty()) {
        h += std::string("\x06", 1) + num(0) + num(1) + "\x09" + num(packed.size()) + std::string("\x00", 1);
        h += std::string("\x07\x0b", 2) + num(1) + std::string("\x00", 1) + num(1);
        h += char(o.method.size() | (props.empty() ? 0 : 0x20)) + o.method + (props.empty() ? "" : num(props.size()) + props);
        h += "\x0c" + num(data.size()) + std::string("\x00", 1);
        h += "\x08\x0d" + num(sizes.size());
        if (sizes.size() > 1) {
            h += "\x09";
            for (std::size_t k = 0; k + 1 < sizes.size(); ++k) h += num(sizes[k]);
        }
        h += "\x0a\x01";
        for (const std::uint32_t c : crcs) h += u32(c);
        h += std::string("\x00", 1);
    }
    h += std::string("\x00", 1);
    h += "\x05" + num(items.size());
    std::vector<bool> empty, empty_file;
    for (const WItem& it : items) {
        empty.push_back(it.dir || it.data.empty());
        if (it.dir || it.data.empty()) empty_file.push_back(!it.dir);
    }
    if (std::count(empty.begin(), empty.end(), true)) {
        h += num(14) + num(bitvec(empty).size()) + bitvec(empty);
        h += num(15) + num(bitvec(empty_file).size()) + bitvec(empty_file);
    }
    std::string names(1, '\0');
    for (const WItem& it : items) names += utf16(it.name) + std::string(2, '\0');
    h += num(17) + num(names.size()) + names;
    bool any_attr = false;
    for (const WItem& it : items) any_attr = any_attr || it.has_attrib;
    if (any_attr) {
        std::vector<bool> def;
        std::string vals;
        for (const WItem& it : items) {
            def.push_back(it.has_attrib);
            if (it.has_attrib) vals += u32(it.attrib);
        }
        const std::string a = std::string("\x00", 1) + bitvec(def) + std::string("\x00", 1) + vals;
        h += num(21) + num(a.size()) + a;
    }
    h += std::string("\x00\x00", 2);
    const std::string start = u64(packed.size()) + u64(h.size()) + u32(sz::crc32(0, h.data(), h.size()));
    return std::string("7z\xBC\xAF\x27\x1C\x00\x04", 8) + u32(sz::crc32(0, start.data(), start.size())) + start + packed + h;
}

bool read_bytes(const std::string& bytes, sz::Archive& a, std::string* why, const std::string& name = "x.7z", const sz::Limits& lim = {}) {
    const fs::path f = kRoot / name;
    write_file(f, bytes);
    return sz::read(f, a, why, lim);
}

}  // namespace

TEST(crc32_and_sha256_stream) {
    CHECK(sz::crc32(0, "123456789", 9) == 0xCBF43926u);
    CHECK(sz::crc32(sz::crc32(0, "1234", 4), "56789", 5) == 0xCBF43926u);
    CHECK(sz::crc32(0, "", 0) == 0);
    b3native::Sha256 h;
    h.update("abc", 3);
    CHECK(b3native::sha256_hex(h.digest()) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    const std::string d = noise(100000, 3);
    for (const std::size_t step : {1u, 63u, 64u, 65u, 1000u, 99999u}) {   // pieces of every size: the one-shot hash
        b3native::Sha256 s;
        for (std::size_t at = 0; at < d.size(); at += step) s.update(d.data() + at, std::min(step, d.size() - at));
        CHECK(s.digest() == b3native::sha256(d.data(), d.size()));
    }
    for (const std::size_t n : {0u, 55u, 56u, 63u, 64u, 119u, 120u}) {   // the padding's edges
        b3native::Sha256 s;
        s.update(d.data(), n);
        CHECK(s.digest() == b3native::sha256(d.data(), n));
    }
}

TEST(name_guards) {
    for (const char* ok : {"a.dds", "SLUS-21050/replacements/x.dds", "a b/c.d", "caf\xC3\xA9.txt", "a\\b.txt", "console/x", "COM10.txt"})
        CHECK(sz::check_name(ok).empty());
    for (const char* no : {"", "/abs.txt", "\\abs.txt", "C:/x.txt", "C:x", "a/../b", "..", "../x", "./a", "a/./b", "a//b", "a/", "x.",
                           "x ", "con.txt", "a/NUL", "Aux", "lpt1.dds", "COM3", "a:b", "a*b", "a?b", "a<b", "a|b", "a\"b"})
        CHECK(!sz::check_name(no).empty());
    CHECK(!sz::check_name(std::string("a\x01" "b")).empty());
    CHECK(!sz::check_name(std::string(2000, 'a')).empty());
}

TEST(sample1_lzma2_encoded_header) {
    sz::Archive a;
    std::string why;
    CHECK(read_bytes(bytes_of(kSample1, sizeof kSample1), a, &why, "sample1.7z"));
    CHECK(why.empty());
    CHECK(a.items.size() == 6);
    CHECK(a.files == 4);   // three with data, one empty
    const std::string big = big_file(), nz = noise(5000, 7), txt = [] {
        std::string s;
        for (int i = 0; i < 3; ++i) s += "made-up text for the test\n";
        return s;
    }();
    CHECK(a.total == big.size() + nz.size() + txt.size());
    CHECK(a.items[3].name == "SLUS-21050/notes/caf\xC3\xA9 \xF0\x9F\x98\x80.txt");   // UTF-16 (a surrogate pair) to UTF-8
    CHECK(a.items[4].dir && a.items[5].folder == -1 && !a.items[5].dir);
    const fs::path out = fresh("sample1");
    std::size_t calls = 0;
    sz::Progress last;
    sz::Options o;
    o.progress = [&](const sz::Progress& p) { ++calls; last = p; };
    CHECK(sz::extract(kRoot / "sample1.7z", a, out / "x", o, &why));
    CHECK(read_file(out / "x/SLUS-21050/replacements/0123456789abcdef-00000001.dds") == big);
    CHECK(read_file(out / "x/SLUS-21050/replacements/UI/ui-00000002.png") == nz);
    CHECK(read_file(out / b3io::u8path("x/SLUS-21050/notes/caf\xC3\xA9 \xF0\x9F\x98\x80.txt")) == txt);
    CHECK(fs::is_directory(out / "x/SLUS-21050/empty-dir"));
    CHECK(fs::is_regular_file(out / "x/SLUS-21050/empty.txt") && fs::file_size(out / "x/SLUS-21050/empty.txt") == 0);
    CHECK(calls > 3 && last.bytes == a.total && last.files == 4 && last.of == 4);
    // extracting again into the same folder: the names are there already (refused, nothing overwritten)
    CHECK(!sz::extract(kRoot / "sample1.7z", a, out / "x", {}, &why));
}

TEST(sample2_lzma_plain_header) {
    sz::Archive a;
    std::string why;
    CHECK(read_bytes(bytes_of(kSample2, sizeof kSample2), a, &why, "sample2.7z"));
    CHECK(a.items.size() == 2 && a.files == 2);
    const fs::path out = fresh("sample2");
    CHECK(sz::extract(kRoot / "sample2.7z", a, out, {}, &why));
    std::string b;
    for (int i = 0; i < 50; ++i) b += "hello from sample two\n";
    const std::string n = noise(3000, 1);
    CHECK(read_file(out / "pack/a.bin") == n + n + n + n);
    CHECK(read_file(out / "pack/b.txt") == b);
}

TEST(damaged_and_cut_short) {
    const std::string s1 = bytes_of(kSample1, sizeof kSample1);
    sz::Archive a;
    std::string why;
    // the header's last byte changed: its CRC
    std::string h = s1;
    h.back() = char(h.back() ^ 0x40);
    CHECK(!read_bytes(h, a, &why) && why.find("CRC") != std::string::npos);
    // the start header changed
    h = s1;
    h[20] = char(h[20] ^ 1);
    CHECK(!read_bytes(h, a, &why) && why.find("CRC") != std::string::npos);
    // cut short (an incomplete download)
    CHECK(!read_bytes(s1.substr(0, s1.size() - 100), a, &why) && why.find("cut short") != std::string::npos);
    CHECK(!read_bytes(s1.substr(0, 20), a, &why));
    CHECK(!read_bytes("not an archive at all, just some text here", a, &why) && why == "not a 7z archive");
    // a byte of the packed data changed: read, but the unpack stops (CRC or damaged data); nothing left half-said
    std::string d = s1;
    d[32 + 1000] = char(d[32 + 1000] ^ 0x10);
    CHECK(read_bytes(d, a, &why, "damaged.7z"));
    const fs::path out = fresh("damaged");
    CHECK(!sz::extract(kRoot / "damaged.7z", a, out, {}, &why));
    CHECK(why.find("damaged") != std::string::npos);
}

TEST(stored_and_copy) {
    const std::string big = noise(200000, 9);
    for (const char* m : {"\x00", "\x21"}) {
        WOpts o;
        o.method = std::string(m, 1);
        const std::string z = make7z({{"top/a.bin", big}, {"top/sub", "", true}, {"top/sub/b.txt", "bee"}, {"top/e", ""}}, o);
        sz::Archive a;
        std::string why;
        CHECK(read_bytes(z, a, &why, "stored.7z"));
        const fs::path out = fresh("stored");
        CHECK(sz::extract(kRoot / "stored.7z", a, out, {}, &why));
        CHECK(read_file(out / "top/a.bin") == big);   // LZMA2: four stored chunks (the first resets the dictionary)
        CHECK(read_file(out / "top/sub/b.txt") == "bee");
        CHECK(fs::is_regular_file(out / "top/e"));
    }
    // LZMA2: compressed chunks (sample 1's stream), then stored ones continuing it, then the end mark
    std::string raw = bytes_of(kLzma2Raw, sizeof kLzma2Raw);
    CHECK(!raw.empty() && raw.back() == '\0');
    raw.pop_back();
    const std::string tail = noise(70000, 5);
    std::string stored = lzma2_stored(tail);
    stored[0] = 2;   // (no dictionary reset)
    WOpts o;
    o.method = "\x21";
    o.props = std::string(1, char(20));
    o.raw_body = raw + stored;
    const std::string txt = "made-up text for the test\nmade-up text for the test\nmade-up text for the test\n";
    const std::string z = make7z({{"a", big_file()}, {"b", noise(5000, 7)}, {"c", txt}, {"d", tail}}, o);
    sz::Archive a;
    std::string why;
    CHECK(read_bytes(z, a, &why, "mixed.7z"));
    const fs::path out = fresh("mixed");
    CHECK(sz::extract(kRoot / "mixed.7z", a, out, {}, &why));
    CHECK(read_file(out / "a") == big_file() && read_file(out / "c") == txt && read_file(out / "d") == tail);
    // a stored chunk without the dictionary reset first: refused
    o.raw_body = lzma2_stored("abc");
    o.raw_body[0] = 2;
    CHECK(read_bytes(make7z({{"x", "abc"}}, o), a, &why, "nodict.7z"));
    CHECK(!sz::extract(kRoot / "nodict.7z", a, fresh("nodict"), {}, &why) && why.find("damaged") != std::string::npos);
    // a file's CRC wrong
    WOpts bad;
    bad.bad_crc = true;
    CHECK(read_bytes(make7z({{"x", "hello"}, {"y", "world"}}, bad), a, &why, "badcrc.7z"));
    CHECK(!sz::extract(kRoot / "badcrc.7z", a, fresh("badcrc"), {}, &why) && why.find("CRC") != std::string::npos);
}

TEST(refused_before_anything_is_written) {
    sz::Archive a;
    std::string why;
    const auto refused = [&](const std::vector<WItem>& items, const char* word, const WOpts& o = {}, const sz::Limits& lim = {}) {
        why.clear();
        const bool ok = read_bytes(make7z(items, o), a, &why, "refused.7z", lim);
        if (ok || why.find(word) == std::string::npos) std::printf("  refused? %d \"%s\" (want \"%s\")\n", int(ok), why.c_str(), word);
        return !ok && why.find(word) != std::string::npos && a.items.empty();
    };
    CHECK(refused({{"../evil.txt", "x"}}, "\"..\""));
    CHECK(refused({{"a/../../evil.txt", "x"}}, "\"..\""));
    CHECK(refused({{"/etc/evil", "x"}}, "absolute"));
    CHECK(refused({{"\\evil", "x"}}, "absolute"));
    CHECK(refused({{"C:/evil.txt", "x"}}, "drive"));
    CHECK(refused({{"a/b.txt:stream", "x"}}, "drive"));
    CHECK(refused({{"a/nul.dds", "x"}}, "device"));
    WItem link{"a/link", "target", false, 0x8000u | (0xA1FFu << 16), true};
    CHECK(refused({{"a/ok.txt", "x"}, link}, "link"));
    WItem reparse{"a/junction", "", true, 0x10u | 0x400u, true};
    CHECK(refused({reparse}, "link"));
    WItem fifo{"a/fifo", "", false, 0x8000u | (0x11B6u << 16), true};
    CHECK(refused({fifo}, "special"));
    CHECK(refused({{"a/X.dds", "1"}, {"a/x.DDS", "2"}}, "twice"));
    WOpts bcj;
    bcj.method = std::string("\x03\x03\x01\x03", 4);
    CHECK(refused({{"a", "x"}}, "BCJ", bcj));
    WOpts aes;
    aes.method = std::string("\x06\xF1\x07\x01", 4);
    CHECK(refused({{"a", "x"}}, "encrypted", aes));
    sz::Limits small;
    small.max_total = 10;
    CHECK(refused({{"a", "123456"}, {"b", "123456"}}, "larger", {}, small));
    sz::Limits few;
    few.max_items = 2;
    CHECK(refused({{"a", "1"}, {"b", "2"}, {"c", "3"}}, "too many", {}, few));
    // a large dictionary for a large folder: refused when the unpack starts (its memory)
    WOpts dict;
    dict.method = "\x21";
    dict.props = std::string(1, char(38));   // 1 GB
    sz::Limits lim;
    lim.max_dict = 1 << 20;
    const std::string big(3 << 20, 'z');
    CHECK(read_bytes(make7z({{"a", big}}, dict), a, &why, "dict.7z", lim));
    std::string w2;
    CHECK(!sz::extract(kRoot / "dict.7z", a, fresh("dict"), {}, &w2));
    // cancelled: stops at once
    CHECK(read_bytes(bytes_of(kSample1, sizeof kSample1), a, &why, "cancel.7z"));
    std::atomic<bool> cancel{true};
    sz::Options o;
    o.cancel = &cancel;
    bool cancelled = false;
    CHECK(!sz::extract(kRoot / "cancel.7z", a, fresh("cancel"), o, &w2, &cancelled) && cancelled);
}

// ---- the download and install against a made-up server ----
namespace {

struct Server {
    std::map<std::string, std::string> files;      // url -> bytes
    std::map<std::string, std::string> redirects;  // url -> location
    bool ranges = true;                            // answers Range with 206
    std::uint64_t stop_after = 0;                  // > 0: the connection drops after this many bytes of a body (once)
    std::uint64_t asked_from = ~0ull;              // the last request's Range start
    std::vector<std::string> asked;
    std::atomic<bool>* cancel_at_half = nullptr;
    hp::Get get() {
        return [this](const std::string& url, std::uint64_t from, const b3launcher::update::StreamWrite& write) {
            b3launcher::update::Response r;
            asked.push_back(url);
            asked_from = from;
            if (auto it = redirects.find(url); it != redirects.end()) {
                r.ok = true;
                r.status = 302;
                r.location = it->second;
                return r;
            }
            auto it = files.find(url);
            if (it == files.end()) {
                r.ok = true;
                r.status = 404;
                return r;
            }
            const std::string& b = it->second;
            const bool partial = ranges && from > 0;
            const int status = partial ? 206 : 200;
            std::uint64_t at = partial ? from : 0, sent = 0;
            while (at < b.size()) {
                const std::size_t n = std::size_t(std::min<std::uint64_t>(4096, b.size() - at));
                if (stop_after && sent >= stop_after) {
                    stop_after = 0;
                    r.error = "no connection";
                    return r;
                }
                if (!write(status, b.data() + at, n)) {
                    r.error = "could not write the file";
                    return r;
                }
                at += n;
                sent += n;
                if (cancel_at_half && at >= b.size() / 2) cancel_at_half->store(true);
            }
            r.ok = true;
            r.status = status;
            return r;
        };
    }
};

const std::string kGh = "https://github.com/someone/somewhere/releases/download/v1/pack.7z";
const std::string kAssets = "https://release-assets.githubusercontent.com/github-production-release-asset/1/pack?sig=x";

std::string pack_bytes() { return bytes_of(kSample1, sizeof kSample1); }
hp::Options opts(Server& s, const std::string& bytes) {
    hp::Options o;
    o.url = kGh;
    o.sha256 = b3native::sha256_hex(b3native::sha256(bytes.data(), bytes.size()));
    o.bytes = bytes.size();
    o.unpacked = 4 << 20;
    o.get = s.get();
    o.free = [](const fs::path&) { return std::uint64_t(100) << 30; };
    return o;
}

}  // namespace

TEST(url_and_folders) {
    CHECK(hp::url_ready(hp::kUrl));
    CHECK(hp::url_ready(kGh));
    CHECK(!hp::url_ready("http://github.com/a/b/releases/download/v1/x.7z"));
    CHECK(!hp::url_ready("https://example.com/x.7z"));
    CHECK(hp::url_ready(kAssets));
    CHECK(hp::install_from_choice(fs::path("data") / "hd" / "SLUS-21050") == fs::path("data") / "hd");
    CHECK(hp::install_from_choice(fs::path("data") / "hd" / "slus-21050") == fs::path("data") / "hd");
    CHECK(hp::install_from_choice(fs::path("data") / "hd") == fs::path("data") / "hd");
    CHECK(hp::pack_dir(fs::path("x")) == fs::path("x") / "SLUS-21050");
    CHECK(hp::default_install(fs::path("pref")) == fs::path("pref") / "hd-pack");
    CHECK(hp::part_file(fs::path("x")).filename() == ".hd-pack-2492341e4f8a.7z.part");
    CHECK(hp::space_problem(0, 100).empty());   // not known: no check
    CHECK(hp::space_problem(std::uint64_t(10) << 30, std::uint64_t(3) << 30).empty());
    CHECK(hp::space_problem(std::uint64_t(1) << 30, std::uint64_t(3) << 30).find("not enough free space") != std::string::npos);
    CHECK(b3launcher::update::loopback_http_url("http://127.0.0.1:8123/SLUS-21050_2.7z"));
    CHECK(b3launcher::update::loopback_http_url("http://localhost/x"));
    CHECK(!b3launcher::update::loopback_http_url("http://127.0.0.1.example.com/x"));
    CHECK(!b3launcher::update::loopback_http_url("https://127.0.0.1/x"));
}

TEST(install_through_redirects) {
    const fs::path inst = fresh("install");
    Server s;
    const std::string b = pack_bytes();
    s.redirects[kGh] = kAssets;
    s.files[kAssets] = b;
    hp::Options o = opts(s, b);
    std::vector<hp::Step> steps;
    o.progress = [&](const hp::Progress& p) {
        if (steps.empty() || steps.back() != p.step) steps.push_back(p.step);
    };
    const hp::Result r = hp::install(inst, o);
    CHECK(r.ok && r.why.empty() && !r.replaced);
    CHECK(r.dir == inst / "SLUS-21050" && r.files == 4);
    CHECK(read_file(inst / "SLUS-21050/replacements/0123456789abcdef-00000001.dds") == big_file());
    CHECK(s.asked.size() == 2 && s.asked[0] == kGh && s.asked[1] == kAssets);
    // nothing else left in the folder: the archive deleted, no hidden folders
    std::size_t n = 0;
    for (const auto& e : fs::directory_iterator(inst)) n += e.path().filename() != "SLUS-21050";
    CHECK(n == 0);
    CHECK(steps.size() >= 4 && steps.front() == hp::Step::kAsking && steps.back() == hp::Step::kPlacing);
    // again: the old folder replaced (a file only it had is gone)
    write_file(inst / "SLUS-21050/old-only.dds", "old");
    const hp::Result again = hp::install(inst, o);
    CHECK(again.ok && again.replaced && !fs::exists(inst / "SLUS-21050/old-only.dds"));
}

TEST(host_checks) {
    const fs::path inst = fresh("hosts");
    Server s;
    const std::string b = pack_bytes();
    s.redirects[kGh] = "https://example.com/pack.7z";
    s.files["https://example.com/pack.7z"] = b;
    hp::Options o = opts(s, b);
    hp::Result r = hp::install(inst, o);
    CHECK(!r.ok && r.why.find("example.com") != std::string::npos && s.asked.size() == 1);   // never asked
    o.url = "http://github.com/someone/x.7z";
    r = hp::install(inst, o);
    CHECK(!r.ok && r.why.find("https") != std::string::npos);
    o.url = "http://127.0.0.1:9/x.7z";   // a local server: only for the --hdpack-check
    r = hp::install(inst, o);
    CHECK(!r.ok);
    s.files[o.url] = b;
    o.loopback = true;
    r = hp::install(inst, o);
    CHECK(r.ok);
    o.url = kGh;
    s.redirects[kGh] = "http://127.0.0.1:9/x.7z";
    o.loopback = false;
    r = hp::install(inst, o);
    CHECK(!r.ok);   // a redirect to plain http: refused
    CHECK(!fs::exists(hp::part_file(inst, o.sha256)) || hp::part_bytes(inst, o.sha256) == 0);
}

TEST(hash_refusal) {
    const fs::path inst = fresh("hash");
    Server s;
    std::string b = pack_bytes();
    hp::Options o = opts(s, b);
    b[100] = char(b[100] ^ 1);   // the server's file differs from the one checked (same size)
    s.files[kGh] = b;
    const hp::Result r = hp::install(inst, o);
    CHECK(!r.ok && r.why.find("SHA-256") != std::string::npos && r.kept == 0);
    CHECK(!fs::exists(hp::part_file(inst, o.sha256)));   // deleted
    CHECK(!fs::exists(inst / "SLUS-21050"));             // nothing unpacked
    // larger than the pack: stopped, deleted
    s.files[kGh] = pack_bytes() + "extra";
    const hp::Result big = hp::install(inst, o);
    CHECK(!big.ok && big.why.find("larger") != std::string::npos && !fs::exists(hp::part_file(inst, o.sha256)));
    // HTTP 404
    s.files.clear();
    const hp::Result nf = hp::install(inst, o);
    CHECK(!nf.ok && nf.why.find("404") != std::string::npos);
}

TEST(resume_and_restart) {
    const fs::path inst = fresh("resume");
    Server s;
    const std::string b = pack_bytes();
    s.files[kGh] = b;
    s.stop_after = 4096;   // the first try stops early
    hp::Options o = opts(s, b);
    hp::Result r = hp::install(inst, o);
    CHECK(!r.ok && r.kept == 4096 && r.why.find("no connection") != std::string::npos);
    CHECK(hp::part_bytes(inst, o.sha256) == 4096);
    r = hp::install(inst, o);   // continued: asked from byte 4096
    CHECK(r.ok && s.asked_from == 4096);
    CHECK(!fs::exists(hp::part_file(inst, o.sha256)));
    // a server that ignores Range: the whole file again, from its start
    const fs::path inst2 = fresh("restart");
    s.ranges = false;
    s.stop_after = 4096;
    r = hp::install(inst2, o);
    CHECK(!r.ok && r.kept == 4096);
    r = hp::install(inst2, o);
    if (!r.ok) std::printf("  restart: %s\n", r.why.c_str());
    CHECK(r.ok && s.asked_from == 4096 && fs::is_directory(inst2 / "SLUS-21050"));
    // cancelled half way: kept for the next time
    const fs::path inst3 = fresh("cancelled");
    std::atomic<bool> cancel{false};
    s.ranges = true;
    s.cancel_at_half = &cancel;
    o.cancel = &cancel;
    r = hp::install(inst3, o);
    CHECK(r.cancelled && !r.ok && r.kept >= b.size() / 2 && !fs::exists(inst3 / "SLUS-21050"));
    cancel = false;
    s.cancel_at_half = nullptr;
    r = hp::install(inst3, o);
    CHECK(r.ok);
}

TEST(space_and_layout) {
    const fs::path inst = fresh("space");
    Server s;
    const std::string b = pack_bytes();
    s.files[kGh] = b;
    hp::Options o = opts(s, b);
    o.free = [](const fs::path&) { return std::uint64_t(100) << 20; };   // less than the download, the unpacked pack and the spare
    hp::Result r = hp::install(inst, o);
    CHECK(!r.ok && r.why.find("not enough free space") != std::string::npos && s.asked.empty());
    // an archive without a SLUS-21050 folder: refused, an installed pack left as it is
    const std::string other = bytes_of(kSample2, sizeof kSample2);
    s.files[kGh] = other;
    o = opts(s, other);
    write_file(inst / "SLUS-21050/keep.dds", "keep");
    r = hp::install(inst, o);
    CHECK(!r.ok && r.why.find("no SLUS-21050 folder") != std::string::npos);
    CHECK(read_file(inst / "SLUS-21050/keep.dds") == "keep");
    std::size_t n = 0;   // (its checked archive is kept for the next try; no hidden folders)
    for (const auto& e : fs::directory_iterator(inst)) n += e.path().filename() != "SLUS-21050" && e.path().filename() != hp::part_file(inst, o.sha256).filename();
    CHECK(n == 0);
}

// 1.1's rule for the launcher's own words: each in the six languages (include/b3settings/i18n.h; `{}`: a number or path)
TEST(every_string_translated) {
    static const char* const kWords[] = {
        "The launcher downloads it from GitHub, checks it and installs it: about 950 MB to download, 2.4 GB on the disk.",
        "Install to",
        "HD texture pack",
        "Not installed.",
        "Asking GitHub for the HD pack...",
        "Downloading: {} MB.",
        "Checking the download (SHA-256): {} MB.",
        "Unpacking: {} files.",
        "Installed and in use.",
        "Installed, but not in use: Use this pack chooses it.",
        "{} MB downloaded: the next download continues from there.",
        "Stops it.",
        "What has been downloaded is kept: the next download continues from there.",
        "Download again...",
        "Download and install (950 MB)",
        "Downloads the pack (about 950 MB) from GitHub, checks it against the SHA-256 the port checked, unpacks it into the folder above and chooses it for HD Textures.",
        "Change folder...",
        "Where the pack is installed: a SLUS-21050 folder inside the folder you choose (about 2.4 GB).",
        "Use this pack",
        "Chooses the installed pack for HD Textures, as Choose folder does.",
        "Delete partial download",
        "Deletes what has been downloaded so far.",
        "Or download it yourself: extract the .7z archive (7-Zip on Windows, The Unarchiver or Keka on a Mac), then choose the extracted SLUS-21050 folder above.",
        "Opens the pack's download ({}) in your browser.",
        "Download the HD pack again?",
        "Download the HD pack?",
        "The pack in {} is replaced once the new download is checked and unpacked.",
        "The pack folder you chose stays as it is; HD Textures then uses the downloaded pack.",
        "About 950 MB is downloaded.",
        "The HD pack is installed: {} files.",
        "HD Textures uses it from the next start.",
        "Cancelled: {} MB kept; the next download continues from there.",
        "Cancelled: nothing was installed.",
        "The HD pack was not installed.",
        "{} MB kept: the next download continues from there.",
        "The pack goes into {}.",
        "The partial download could not be deleted.",
        "The partial download was deleted.",
        "Choose where the HD pack is installed",
        "Start installs the HD pack here (in a SLUS-21050 folder inside this folder).",
        // and the words it reuses from other pages
        "Putting it in place.", "Cancelling...", "Last change", "Cancel", "Download", "With a controller: the launcher's own folder list.",
        "Folder chosen: in use from the next start.",
    };
    for (const b3settings::i18n::Table& t : b3settings::i18n::kTables) {
        for (const char* w : kWords) {
            bool found = false;
            for (std::size_t k = 0; k < t.count && !found; ++k) found = std::strcmp(t.entries[k].en, w) == 0 && t.entries[k].text[0] != 0;
            if (!found) std::printf("  %s lacks: %s\n", t.code, w);
            CHECK(found);
        }
    }
}

TEST_MAIN("launcher HD pack download (hdpack.h, sevenzip.h)")
