// sevenzip.cpp -- see sevenzip.h
#include "sevenzip.h"

#include "b3port/fileio.h"   // fsrobust: UTF-8 names, files opened wide on Windows

#include "../native/third_party/libchdr/deps/lzma-26.02/include/LzmaDec.h"   // (its names prefixed CHDR_: chd_libchdr.c)
extern "C" void LzmaDec_InitDicAndState(CLzmaDec* p, BoolInt initDic, BoolInt initState);   // (LzmaDec.c; LZMA2 uses it)

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <set>
#include <system_error>

namespace b3launcher::sevenzip {

namespace {

// ---- CRC-32 (slicing by 8) ----
struct CrcTables {
    std::uint32_t t[8][256];
    CrcTables() {
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
            t[0][i] = c;
        }
        for (std::uint32_t i = 0; i < 256; ++i)
            for (int s = 1; s < 8; ++s) t[s][i] = (t[s - 1][i] >> 8) ^ t[0][t[s - 1][i] & 0xFF];
    }
};
const CrcTables& crc_tables() {
    static const CrcTables t;
    return t;
}

struct Bad {   // a problem found while reading (caught in read / extract)
    std::string why;
};
[[noreturn]] void bad(std::string why) { throw Bad{std::move(why)}; }

// ---- the header's bytes ----
struct In {
    const std::uint8_t* p = nullptr;
    std::size_t n = 0, at = 0;
    std::uint8_t byte() {
        if (at >= n) bad("the archive's header is damaged (it ends early)");
        return p[at++];
    }
    // 7z's numbers: the first byte's leading 1 bits say how many bytes follow
    std::uint64_t number() {
        const std::uint8_t first = byte();
        std::uint8_t mask = 0x80;
        std::uint64_t v = 0;
        for (int i = 0; i < 8; ++i) {
            if (!(first & mask)) return v | (std::uint64_t(first & (mask - 1)) << (8 * i));
            v |= std::uint64_t(byte()) << (8 * i);
            mask >>= 1;
        }
        return v;
    }
    std::size_t count(std::size_t max, const char* what) {
        const std::uint64_t v = number();
        if (v > max) bad(std::string("the archive's header is damaged (too many ") + what + ")");
        return std::size_t(v);
    }
    std::uint32_t u32() {
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i) v |= std::uint32_t(byte()) << (8 * i);
        return v;
    }
    std::uint64_t u64() {
        std::uint64_t v = 0;
        for (int i = 0; i < 8; ++i) v |= std::uint64_t(byte()) << (8 * i);
        return v;
    }
    In slice(std::uint64_t len) {
        if (len > n - at) bad("the archive's header is damaged (a part runs past its end)");
        In s{p + at, std::size_t(len), 0};
        at += std::size_t(len);
        return s;
    }
    void skip(std::uint64_t len) { (void)slice(len); }
    void expect(std::uint8_t id) {
        if (byte() != id) bad("the archive's header is not one this launcher reads");
    }
};

std::vector<bool> bits(In& in, std::size_t n) {
    std::vector<bool> v(n);
    std::uint8_t b = 0, mask = 0;
    for (std::size_t i = 0; i < n; ++i) {
        if (!mask) {
            b = in.byte();
            mask = 0x80;
        }
        v[i] = (b & mask) != 0;
        mask >>= 1;
    }
    return v;
}
std::vector<bool> defined_bits(In& in, std::size_t n) {   // "all are defined" byte, else a bit vector
    if (in.byte()) return std::vector<bool>(n, true);
    return bits(in, n);
}

enum : std::uint8_t {
    kEnd = 0, kHeader = 1, kArchiveProperties = 2, kAdditionalStreamsInfo = 3, kMainStreamsInfo = 4, kFilesInfo = 5,
    kPackInfo = 6, kUnpackInfo = 7, kSubStreamsInfo = 8, kSize = 9, kCRC = 10, kFolder = 11, kCodersUnpackSize = 12,
    kNumUnpackStream = 13, kEmptyStream = 14, kEmptyFile = 15, kAnti = 16, kName = 17, kWinAttributes = 21,
    kEncodedHeader = 23, kDummy = 25,
};

const std::string kCopy("\x00", 1), kLzma("\x03\x01\x01", 3), kLzma2("\x21", 1);

std::string hex(std::string_view s) {
    static const char* d = "0123456789ABCDEF";
    std::string o;
    for (const char c : s) {
        o += d[(static_cast<unsigned char>(c) >> 4) & 15];
        o += d[static_cast<unsigned char>(c) & 15];
    }
    return o;
}
// why a folder's coder cannot be unpacked here ("" when it can)
std::string method_problem(const std::string& m) {
    if (m == kCopy || m == kLzma || m == kLzma2) return {};
    if (m == std::string("\x06\xF1\x07\x01", 4)) return "the archive is encrypted";
    const char* name = m == std::string("\x03\x03\x01\x1B", 4)   ? "BCJ2"
                       : m == std::string("\x03\x03\x01\x03", 4) ? "BCJ"
                       : m == std::string("\x03\x04\x01", 3)     ? "PPMd"
                       : m == std::string("\x04\x01\x08", 3)     ? "Deflate"
                       : m == std::string("\x04\x02\x02", 3)     ? "BZip2"
                       : m == std::string("\x04\x01\x09", 3)     ? "Deflate64"
                                                                 : nullptr;
    return std::string("the archive is packed with a method this launcher does not unpack (") + (name ? name : hex(m).c_str()) +
           "): pack it with LZMA or LZMA2, 7-Zip's usual ones";
}

struct Streams {   // a streams info (the main one, or an encoded header's)
    std::uint64_t pack_pos = 0;
    std::vector<std::uint64_t> pack_sizes;
    struct F {
        std::string method, props;
        bool simple = true;        // one coder, one stream in and out
        std::size_t packed = 1;    // packed streams it reads
        std::uint64_t unpack = 0;  // its final output's size
        bool has_crc = false;
        std::uint32_t crc = 0;
        std::string problem;       // why it cannot be unpacked here ("" when it can)
    };
    std::vector<F> folders;
    struct Sub {
        std::size_t folder;
        std::uint64_t size;
        bool has_crc;
        std::uint32_t crc;
    };
    std::vector<Sub> subs;         // the files' streams, in order
};

void read_pack_info(In& in, Streams& s) {
    s.pack_pos = in.number();
    const std::size_t n = in.count(1u << 20, "packed streams");
    s.pack_sizes.assign(n, 0);
    for (;;) {
        const std::uint8_t t = in.byte();
        if (t == kEnd) break;
        if (t == kSize) {
            for (auto& v : s.pack_sizes) v = in.number();
        } else if (t == kCRC) {
            const auto d = defined_bits(in, n);
            for (const bool x : d)
                if (x) in.u32();
        } else {
            bad("the archive's header is not one this launcher reads (pack info)");
        }
    }
}

void read_unpack_info(In& in, Streams& s) {
    in.expect(kFolder);
    const std::size_t nf = in.count(1u << 20, "folders");
    if (in.byte() != 0) bad("the archive's header is not one this launcher reads (external folders)");
    std::vector<std::size_t> outs(nf);
    std::vector<std::size_t> main_out(nf);
    s.folders.assign(nf, {});
    for (std::size_t f = 0; f < nf; ++f) {
        Streams::F& F = s.folders[f];
        const std::size_t nc = in.count(64, "coders");
        if (nc == 0) bad("the archive's header is damaged (a folder without a coder)");
        std::size_t tin = 0, tout = 0;
        for (std::size_t c = 0; c < nc; ++c) {
            const std::uint8_t flag = in.byte();
            if (flag & 0xC0) bad("the archive's header is not one this launcher reads (a coder's flags)");
            const In id = in.slice(flag & 0x0F);
            std::size_t ni = 1, no = 1;
            if (flag & 0x10) {
                ni = in.count(64, "coder streams");
                no = in.count(64, "coder streams");
            }
            std::string props;
            if (flag & 0x20) {
                const In p = in.slice(in.count(4096, "coder properties"));
                props.assign(reinterpret_cast<const char*>(p.p), p.n);
            }
            if (c == 0) {
                F.method.assign(reinterpret_cast<const char*>(id.p), id.n);
                F.props = props;
            }
            tin += ni;
            tout += no;
            if (ni != 1 || no != 1) F.simple = false;
        }
        if (nc != 1) F.simple = false;
        if (tout == 0 || tin + 1 < tout) bad("the archive's header is damaged (a folder's streams)");
        const std::size_t bonds = tout - 1;
        std::vector<bool> out_bound(tout, false);
        for (std::size_t b = 0; b < bonds; ++b) {
            in.number();   // the in stream
            const std::uint64_t o = in.number();
            if (o >= tout) bad("the archive's header is damaged (a folder's bonds)");
            out_bound[std::size_t(o)] = true;
        }
        F.packed = tin - bonds;
        if (F.packed > 1)
            for (std::size_t k = 0; k < F.packed; ++k) in.number();
        outs[f] = tout;
        main_out[f] = 0;
        for (std::size_t o = 0; o < tout; ++o)
            if (!out_bound[o]) main_out[f] = o;
        F.problem = !F.simple ? "the archive chains more than one method in a folder (BCJ2 or a filter): this launcher unpacks LZMA or LZMA2 alone"
                              : method_problem(F.method);
    }
    in.expect(kCodersUnpackSize);
    for (std::size_t f = 0; f < nf; ++f)
        for (std::size_t o = 0; o < outs[f]; ++o) {
            const std::uint64_t v = in.number();
            if (o == main_out[f]) s.folders[f].unpack = v;
        }
    for (;;) {
        const std::uint8_t t = in.byte();
        if (t == kEnd) break;
        if (t == kCRC) {
            const auto d = defined_bits(in, nf);
            for (std::size_t f = 0; f < nf; ++f)
                if (d[f]) {
                    s.folders[f].has_crc = true;
                    s.folders[f].crc = in.u32();
                }
        } else {
            bad("the archive's header is not one this launcher reads (unpack info)");
        }
    }
}

void read_substreams(In& in, Streams& s, std::size_t max_items) {
    const std::size_t nf = s.folders.size();
    std::vector<std::size_t> per(nf, 1);
    std::uint8_t t = in.byte();
    if (t == kNumUnpackStream) {
        std::size_t total = 0;
        for (auto& v : per) {
            v = in.count(max_items, "files");
            total += v;
            if (total > max_items) bad("the archive has too many files");
        }
        t = in.byte();
    }
    std::vector<std::vector<std::uint64_t>> sizes(nf);
    for (std::size_t f = 0; f < nf; ++f) {
        if (per[f] == 0) continue;
        std::uint64_t sum = 0;
        for (std::size_t k = 0; k + 1 < per[f]; ++k) {
            if (t != kSize) bad("the archive's header is damaged (files' sizes)");
            const std::uint64_t v = in.number();
            if (v > s.folders[f].unpack - sum) bad("the archive's header is damaged (files' sizes)");
            sum += v;
            sizes[f].push_back(v);
        }
        sizes[f].push_back(s.folders[f].unpack - sum);
    }
    if (t == kSize) t = in.byte();
    std::size_t need = 0;   // the digests given here: those a folder's own CRC does not give
    for (std::size_t f = 0; f < nf; ++f)
        if (!(per[f] == 1 && s.folders[f].has_crc)) need += per[f];
    std::vector<bool> def;
    std::vector<std::uint32_t> crcs;
    while (t != kEnd) {
        if (t == kCRC) {
            def = defined_bits(in, need);
            crcs.assign(need, 0);
            for (std::size_t k = 0; k < need; ++k)
                if (def[k]) crcs[k] = in.u32();
        } else {
            bad("the archive's header is not one this launcher reads (substreams)");
        }
        t = in.byte();
    }
    std::size_t d = 0;
    s.subs.clear();
    for (std::size_t f = 0; f < nf; ++f) {
        if (per[f] == 1 && s.folders[f].has_crc) {
            s.subs.push_back({f, sizes[f][0], true, s.folders[f].crc});
            continue;
        }
        for (std::size_t k = 0; k < per[f]; ++k, ++d) {
            const bool has = d < def.size() && def[d];
            s.subs.push_back({f, sizes[f][k], has, has ? crcs[d] : 0});
        }
    }
}

Streams read_streams(In& in, std::size_t max_items) {
    Streams s;
    bool sub = false;
    for (;;) {
        const std::uint8_t t = in.byte();
        if (t == kEnd) break;
        if (t == kPackInfo) read_pack_info(in, s);
        else if (t == kUnpackInfo) read_unpack_info(in, s);
        else if (t == kSubStreamsInfo) {
            read_substreams(in, s, max_items);
            sub = true;
        } else bad("the archive's header is not one this launcher reads (streams)");
    }
    if (!sub)   // one stream a folder
        for (std::size_t f = 0; f < s.folders.size(); ++f)
            s.subs.push_back({f, s.folders[f].unpack, s.folders[f].has_crc, s.folders[f].crc});
    return s;
}

// The folders' places in the file, checked against its size
std::vector<Folder> place_folders(const Streams& s, std::uint64_t file_size) {
    std::vector<Folder> out;
    std::size_t pk = 0;
    std::uint64_t at = 32;
    if (s.pack_pos > file_size) bad("the archive is cut short");
    at += s.pack_pos;
    for (const Streams::F& f : s.folders) {
        Folder F;
        F.method = f.method;
        F.props = f.props;
        F.unpack_size = f.unpack;
        F.has_crc = f.has_crc;
        F.crc = f.crc;
        F.pack_pos = at;
        std::uint64_t size = 0;
        for (std::size_t k = 0; k < f.packed; ++k, ++pk) {
            if (pk >= s.pack_sizes.size()) bad("the archive's header is damaged (packed streams)");
            if (s.pack_sizes[pk] > file_size) bad("the archive is cut short");
            size += s.pack_sizes[pk];
        }
        F.pack_size = size;
        if (at > file_size || size > file_size - at) bad("the archive is cut short");
        at += size;
        out.push_back(std::move(F));
    }
    return out;
}

// ---- a folder's bytes, unpacked as a stream ----

void* sz_alloc(ISzAllocPtr, size_t size) { return std::malloc(size); }
void sz_free(ISzAllocPtr, void* p) { std::free(p); }
const ISzAlloc kAlloc = {sz_alloc, sz_free};

std::FILE* open_read(const fs::path& p) { return b3io::fopen(p, "rb"); }
bool seek(std::FILE* f, std::uint64_t at) {
#ifdef _WIN32
    return _fseeki64(f, static_cast<long long>(at), SEEK_SET) == 0;
#else
    return fseeko(f, static_cast<off_t>(at), SEEK_SET) == 0;
#endif
}

class Packed {   // a folder's packed bytes from the file
public:
    Packed(std::FILE* f, std::uint64_t at, std::uint64_t size) : f_(f), left_(size), buf_(std::size_t(1) << 20) {
        if (!seek(f_, at)) bad("cannot read the archive");
    }
    // the bytes read and not used yet (refilled when there are none; empty: the folder's packed bytes are all used)
    std::pair<const std::uint8_t*, std::size_t> avail() {
        if (pos_ == end_ && left_) {
            const std::size_t want = std::size_t(std::min<std::uint64_t>(left_, buf_.size()));
            const std::size_t got = std::fread(buf_.data(), 1, want, f_);
            if (got != want) bad("cannot read the archive (cut short?)");
            pos_ = 0;
            end_ = got;
            left_ -= got;
        }
        return {buf_.data() + pos_, end_ - pos_};
    }
    void use(std::size_t n) { pos_ += n; }
    std::uint8_t byte() {
        const auto a = avail();
        if (!a.second) bad("the archive's data is damaged (it ends early)");
        use(1);
        return a.first[0];
    }
    bool done() { return pos_ == end_ && !left_; }

private:
    std::FILE* f_;
    std::uint64_t left_;
    std::vector<std::uint8_t> buf_;
    std::size_t pos_ = 0, end_ = 0;
};

class Unpacker {
public:
    Unpacker(std::FILE* f, const Folder& F, const Limits& lim) : in_(f, F.pack_pos, F.pack_size), left_(F.unpack_size) {
        LzmaDec_CONSTRUCT(&dec_);
        if (F.method == kCopy) {
            kind_ = 0;
            return;
        }
        // the dictionary: no larger than the folder (a match never reaches before its start)
        const auto fit = [&](std::uint64_t dict) -> std::uint32_t {
            if (dict > lim.max_dict && dict > F.unpack_size)
                bad("the archive needs more memory to unpack than this launcher allows (a " + std::to_string(dict >> 20) + " MB dictionary)");
            return std::uint32_t(std::max<std::uint64_t>(std::min<std::uint64_t>(dict, F.unpack_size), 4096));
        };
        Byte props[LZMA_PROPS_SIZE];
        if (F.method == kLzma) {
            kind_ = 1;
            if (F.props.size() != 5) bad("the archive's header is damaged (LZMA properties)");
            std::memcpy(props, F.props.data(), 5);
            std::uint32_t dict = 0;
            for (int i = 0; i < 4; ++i) dict |= std::uint32_t(props[1 + i]) << (8 * i);
            dict = fit(dict);
            for (int i = 0; i < 4; ++i) props[1 + i] = Byte(dict >> (8 * i));
        } else {
            kind_ = 2;
            if (F.props.size() != 1 || static_cast<unsigned char>(F.props[0]) > 40) bad("the archive's header is damaged (LZMA2 properties)");
            const unsigned p = static_cast<unsigned char>(F.props[0]);
            const std::uint64_t dict = p == 40 ? 0xFFFFFFFFull : std::uint64_t(2 | (p & 1)) << (p / 2 + 11);
            const std::uint32_t d = fit(dict);
            props[0] = 4;   // lc + lp at most 4 (LZMA2's limit): the largest table a chunk can ask for
            for (int i = 0; i < 4; ++i) props[1 + i] = Byte(d >> (8 * i));
        }
        if (LzmaDec_Allocate(&dec_, props, LZMA_PROPS_SIZE, &kAlloc) != SZ_OK) bad("not enough memory to unpack the archive");
        allocated_ = true;
        LzmaDec_Init(&dec_);
    }
    ~Unpacker() {
        if (allocated_) LzmaDec_Free(&dec_, &kAlloc);
    }
    Unpacker(const Unpacker&) = delete;
    Unpacker& operator=(const Unpacker&) = delete;

    // `n` bytes of the folder (fewer only at its end: then an error)
    void read(std::uint8_t* out, std::size_t n) {
        if (n > left_) bad("the archive's data is damaged (its files are larger than its folder)");
        std::size_t got = 0;
        while (got < n) {
            const std::size_t k = kind_ == 0 ? copy(out + got, n - got) : kind_ == 1 ? lzma(out + got, n - got) : lzma2(out + got, n - got);
            if (!k) bad("the archive's data is damaged (it ends early)");
            got += k;
        }
        left_ -= n;
    }
    // at the folder's end: nothing after it (LZMA2: its end mark)
    void finish() {
        if (kind_ == 2 && chunk_left_ == 0 && !ended_ && in_.byte() == 0) ended_ = true;
        if (left_ || (kind_ == 2 && !ended_) || (kind_ != 1 && !in_.done())) bad("the archive's data is damaged (its folder does not end where it should)");
    }

private:
    std::size_t copy(std::uint8_t* out, std::size_t n) {
        const auto a = in_.avail();
        const std::size_t k = std::min(n, a.second);
        std::memcpy(out, a.first, k);
        in_.use(k);
        return k;
    }
    std::size_t lzma(std::uint8_t* out, std::size_t n) {
        for (;;) {
            const auto a = in_.avail();
            SizeT dest = n, src = a.second;
            ELzmaStatus st;
            if (LzmaDec_DecodeToBuf(&dec_, out, &dest, a.first, &src, LZMA_FINISH_ANY, &st) != SZ_OK) bad("the archive's data is damaged");
            in_.use(src);
            if (dest) return dest;
            if (!src) return 0;   // (else input taken in: more to come)
        }
    }
    // LZMA2: chunks of LZMA data (each with its own range coder; the state, properties or dictionary reset as its
    // control byte says) or of stored bytes, a 0 byte at the end
    std::size_t lzma2(std::uint8_t* out, std::size_t n) {
        for (;;) {
            if (std::size_t k = lzma2_piece(out, n); k || stalled_) return k;
        }
    }
    std::size_t lzma2_piece(std::uint8_t* out, std::size_t n) {
        stalled_ = false;
        while (chunk_left_ == 0) {
            if (ended_) return stalled_ = true, 0;
            const std::uint8_t c = in_.byte();
            if (c == 0) {
                ended_ = true;
                return stalled_ = true, 0;
            }
            if (c == 1 || c == 2) {
                std::uint32_t size = std::uint32_t(in_.byte()) << 8;
                size |= in_.byte();
                if (c == 2 && need_dic_) bad("the archive's data is damaged (LZMA2)");
                LzmaDec_InitDicAndState(&dec_, c == 1, False);
                need_dic_ = false;
                need_state_ = true;   // (the next LZMA chunk resets its state)
                stored_ = true;
                chunk_left_ = size + 1;
                pack_left_ = 0;
            } else if (c >= 0x80) {
                std::uint32_t size = std::uint32_t(c & 0x1F) << 16;
                size |= std::uint32_t(in_.byte()) << 8;
                size |= in_.byte();
                std::uint32_t pack = std::uint32_t(in_.byte()) << 8;
                pack |= in_.byte();
                const unsigned mode = (c >> 5) & 3;
                if (mode >= 2) {
                    unsigned b = in_.byte();
                    if (b >= 9 * 5 * 5) bad("the archive's data is damaged (LZMA2 properties)");
                    const unsigned lc = b % 9;
                    b /= 9;
                    const unsigned lp = b % 5, pb = b / 5;
                    if (lc + lp > 4) bad("the archive's data is damaged (LZMA2 properties)");
                    dec_.prop.lc = Byte(lc);
                    dec_.prop.lp = Byte(lp);
                    dec_.prop.pb = Byte(pb);
                    need_props_ = false;
                } else if (need_props_) {
                    bad("the archive's data is damaged (LZMA2)");
                }
                if (mode != 3 && need_dic_) bad("the archive's data is damaged (LZMA2)");
                if (mode == 0 && need_state_) bad("the archive's data is damaged (LZMA2)");
                LzmaDec_InitDicAndState(&dec_, mode == 3, mode >= 1);
                need_dic_ = need_state_ = false;
                stored_ = false;
                chunk_left_ = size + 1;
                pack_left_ = pack + 1;
            } else {
                bad("the archive's data is damaged (LZMA2)");
            }
        }
        if (dec_.dicPos == dec_.dicBufSize) dec_.dicPos = 0;
        const SizeT from = dec_.dicPos;
        const SizeT room = std::min<std::uint64_t>({std::uint64_t(dec_.dicBufSize - from), std::uint64_t(n), std::uint64_t(chunk_left_)});
        if (stored_) {   // stored bytes into the dictionary (as LzmaDec_UpdateWithUncompressed)
            const auto a = in_.avail();
            const std::size_t k = std::min<std::size_t>(room, a.second);
            if (!k) return stalled_ = true, 0;
            std::memcpy(dec_.dic + from, a.first, k);
            in_.use(k);
            dec_.dicPos += k;
            if (dec_.checkDicSize == 0 && dec_.prop.dicSize - dec_.processedPos <= k) dec_.checkDicSize = dec_.prop.dicSize;
            dec_.processedPos += std::uint32_t(k);
        } else {
            const auto a = in_.avail();
            SizeT src = std::min<std::uint64_t>(a.second, pack_left_);
            ELzmaStatus st;
            if (LzmaDec_DecodeToDic(&dec_, from + room, a.first, &src, LZMA_FINISH_ANY, &st) != SZ_OK) bad("the archive's data is damaged");
            in_.use(src);
            pack_left_ -= src;
            if (dec_.dicPos == from && !src) return stalled_ = true, 0;
        }
        const std::size_t k = dec_.dicPos - from;
        std::memcpy(out, dec_.dic + from, k);
        chunk_left_ -= k;
        if (!stored_ && chunk_left_ == 0 && pack_left_ != 0) bad("the archive's data is damaged (LZMA2)");
        return k;   // (0: input taken in, more to come)
    }

    Packed in_;
    std::uint64_t left_;
    int kind_ = 0;   // 0 copy, 1 LZMA, 2 LZMA2
    CLzmaDec dec_;
    bool allocated_ = false;
    // LZMA2
    std::uint64_t chunk_left_ = 0, pack_left_ = 0;
    bool stalled_ = false;   // the last piece could make no progress
    bool stored_ = false, ended_ = false, need_dic_ = true, need_props_ = true, need_state_ = true;
};

// A whole (small) folder into memory: an encoded header
std::string unpack_all(std::FILE* f, const Folder& F, const Limits& lim) {
    if (F.unpack_size > lim.max_header) bad("the archive's header is too large");
    std::string out(std::size_t(F.unpack_size), '\0');
    Unpacker u(f, F, lim);
    u.read(reinterpret_cast<std::uint8_t*>(out.data()), out.size());
    u.finish();
    if (F.has_crc && crc32(0, out.data(), out.size()) != F.crc) bad("the archive's header is damaged (its CRC does not match)");
    return out;
}

std::string utf16_to_utf8(const std::uint8_t* p, std::size_t units) {
    std::string o;
    for (std::size_t i = 0; i < units; ++i) {
        std::uint32_t c = std::uint32_t(p[2 * i]) | std::uint32_t(p[2 * i + 1]) << 8;
        if (c >= 0xD800 && c < 0xDC00) {
            if (i + 1 >= units) bad("a name in the archive is not valid text");
            const std::uint32_t d = std::uint32_t(p[2 * i + 2]) | std::uint32_t(p[2 * i + 3]) << 8;
            if (d < 0xDC00 || d >= 0xE000) bad("a name in the archive is not valid text");
            c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00);
            ++i;
        } else if (c >= 0xDC00 && c < 0xE000) {
            bad("a name in the archive is not valid text");
        }
        if (c < 0x80) o += char(c);
        else if (c < 0x800) {
            o += char(0xC0 | (c >> 6));
            o += char(0x80 | (c & 0x3F));
        } else if (c < 0x10000) {
            o += char(0xE0 | (c >> 12));
            o += char(0x80 | ((c >> 6) & 0x3F));
            o += char(0x80 | (c & 0x3F));
        } else {
            o += char(0xF0 | (c >> 18));
            o += char(0x80 | ((c >> 12) & 0x3F));
            o += char(0x80 | ((c >> 6) & 0x3F));
            o += char(0x80 | (c & 0x3F));
        }
    }
    return o;
}

std::string lower_ascii(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}

void read_files(In& in, const Streams& s, Archive& a, const Limits& lim) {
    const std::size_t n = in.count(lim.max_items, "files");
    if (n > lim.max_items) bad("the archive has too many files");
    std::vector<bool> empty_stream(n, false), empty_file, anti;
    std::vector<std::string> names;
    std::vector<bool> attr_def;
    std::vector<std::uint32_t> attrs(n, 0);
    std::size_t empties = 0;
    for (;;) {
        const std::uint64_t t = in.number();
        if (t == kEnd) break;
        In p = in.slice(in.number());
        switch (t) {
        case kEmptyStream:
            empty_stream = bits(p, n);
            empties = std::size_t(std::count(empty_stream.begin(), empty_stream.end(), true));
            empty_file.assign(empties, false);
            anti.assign(empties, false);
            break;
        case kEmptyFile: empty_file = bits(p, empties); break;
        case kAnti: anti = bits(p, empties); break;
        case kName: {
            if (p.byte() != 0) bad("the archive's header is not one this launcher reads (external names)");
            std::size_t start = p.at;
            while (names.size() < n) {
                if (p.at + 2 > p.n) bad("the archive's header is damaged (names)");
                const bool zero = p.p[p.at] == 0 && p.p[p.at + 1] == 0;
                p.at += 2;
                if (zero) {
                    names.push_back(utf16_to_utf8(p.p + start, (p.at - 2 - start) / 2));
                    start = p.at;
                }
            }
            break;
        }
        case kWinAttributes: {
            attr_def = defined_bits(p, n);
            if (p.byte() != 0) bad("the archive's header is not one this launcher reads (external attributes)");
            for (std::size_t k = 0; k < n; ++k)
                if (attr_def[k]) attrs[k] = p.u32();
            break;
        }
        default: break;   // times, start positions, padding: not used
        }
    }
    if (names.size() != n) bad("the archive's header is damaged (names)");
    std::size_t sub = 0, empty_k = 0;
    std::set<std::string> seen;
    a.items.clear();
    a.total = 0;
    a.files = 0;
    for (std::size_t k = 0; k < n; ++k) {
        Item it;
        it.name = names[k];
        for (char& c : it.name)
            if (c == '\\') c = '/';
        if (const std::string w = check_name(it.name); !w.empty()) bad("the archive has a file named \"" + it.name.substr(0, 120) + "\": " + w);
        const std::uint32_t at = attrs[k];
        if (at & 0x400) bad("the archive has a link (" + it.name.substr(0, 120) + "): refused");
        if (at & 0x8000) {   // the high 16 bits: a Unix mode
            const std::uint32_t type = (at >> 16) & 0xF000;
            if (type == 0xA000) bad("the archive has a link (" + it.name.substr(0, 120) + "): refused");
            if (type != 0 && type != 0x8000 && type != 0x4000) bad("the archive has a special file (" + it.name.substr(0, 120) + "): refused");
        }
        if (empty_stream[k]) {
            const bool file = empty_k < empty_file.size() && empty_file[empty_k];
            if (empty_k < anti.size() && anti[empty_k]) bad("the archive has an item that deletes a file (an \"anti\" item): refused");
            ++empty_k;
            it.dir = !file;
        } else {
            if (sub >= s.subs.size()) bad("the archive's header is damaged (more files than streams)");
            const Streams::Sub& st = s.subs[sub++];
            if (at & 0x10) bad("the archive's header is damaged (a folder with data)");
            it.size = st.size;
            it.has_crc = st.has_crc;
            it.crc = st.crc;
            it.folder = int(st.folder);
            if (!s.folders[st.folder].problem.empty()) bad(s.folders[st.folder].problem);
        }
        if (!it.dir) {
            ++a.files;
            if (it.size > lim.max_total - a.total) bad("the archive is larger once unpacked than this launcher allows");
            a.total += it.size;
        }
        if (!seen.insert(lower_ascii(it.name)).second && !it.dir) bad("the archive names a file twice (" + it.name.substr(0, 120) + ")");
        a.items.push_back(std::move(it));
    }
    if (sub != s.subs.size()) bad("the archive's header is damaged (streams without files)");
}

void write_all(std::FILE* f, const std::uint8_t* p, std::size_t n, const fs::path& path) {
    if (n && std::fwrite(p, 1, n, f) != n) bad("cannot write " + b3io::u8string(path) + " (is the disk full?)");
}

}  // namespace

std::uint32_t crc32(std::uint32_t crc, const void* data, std::size_t len) {
    const CrcTables& T = crc_tables();
    const auto* p = static_cast<const std::uint8_t*>(data);
    std::uint32_t c = ~crc;
    while (len >= 8) {
        const std::uint32_t a = c ^ (std::uint32_t(p[0]) | std::uint32_t(p[1]) << 8 | std::uint32_t(p[2]) << 16 | std::uint32_t(p[3]) << 24);
        c = T.t[7][a & 0xFF] ^ T.t[6][(a >> 8) & 0xFF] ^ T.t[5][(a >> 16) & 0xFF] ^ T.t[4][a >> 24] ^ T.t[3][p[4]] ^ T.t[2][p[5]] ^
            T.t[1][p[6]] ^ T.t[0][p[7]];
        p += 8;
        len -= 8;
    }
    while (len--) c = (c >> 8) ^ T.t[0][(c ^ *p++) & 0xFF];
    return ~c;
}

std::string check_name(std::string_view name) {
    if (name.empty()) return "an empty name";
    if (name.size() > 1024) return "a name too long";
    if (name.front() == '/' || name.front() == '\\') return "an absolute path";
    std::size_t at = 0;
    while (at <= name.size()) {
        std::size_t end = name.find_first_of("/\\", at);
        if (end == std::string_view::npos) end = name.size();
        const std::string_view part = name.substr(at, end - at);
        if (part.empty()) return "an empty part in its path";
        if (part == "." || part == "..") return "\"" + std::string(part) + "\" in its path";
        for (const char c : part) {
            const auto u = static_cast<unsigned char>(c);
            if (u < 0x20 || u == 0x7F) return "a control character in it";
            if (c == ':') return "a drive or a ':' in it";
            if (c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') return "a character Windows does not allow in a name";
        }
        if (part.back() == '.' || part.back() == ' ') return "a part ending in a dot or a space";
        {   // a Windows device name (CON, NUL, COM1, ...), with or without an extension
            std::string stem(part.substr(0, part.find('.')));
            for (char& c : stem)
                if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
            while (!stem.empty() && stem.back() == ' ') stem.pop_back();
            const bool numbered = stem.size() == 4 && (stem.compare(0, 3, "COM") == 0 || stem.compare(0, 3, "LPT") == 0) && stem[3] >= '0' && stem[3] <= '9';
            if (stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL" || numbered) return "a name Windows keeps for a device";
        }
        at = end + 1;
    }
    return {};
}

bool read(const fs::path& file, Archive& a, std::string* why, const Limits& lim) {
    a = Archive{};
    std::unique_ptr<std::FILE, int (*)(std::FILE*)> f(open_read(file), std::fclose);
    try {
        if (!f) bad("cannot open the archive");
        std::error_code ec;
        const std::uint64_t file_size = fs::file_size(file, ec);
        if (ec) bad("cannot open the archive");
        std::uint8_t sig[32];
        if (std::fread(sig, 1, 32, f.get()) != 32 || std::memcmp(sig, "7z\xBC\xAF\x27\x1C", 6) != 0) bad("not a 7z archive");
        if (sig[6] != 0) bad("a 7z archive of a newer format than this launcher reads");
        In start{sig + 12, 20, 0};
        std::uint32_t start_crc = 0;
        for (int i = 0; i < 4; ++i) start_crc |= std::uint32_t(sig[8 + i]) << (8 * i);
        if (crc32(0, sig + 12, 20) != start_crc) bad("the archive is damaged (its start header's CRC does not match)");
        const std::uint64_t next_off = start.u64(), next_size = start.u64();
        const std::uint32_t next_crc = start.u32();
        if (next_size == 0) bad("the archive is empty");
        if (next_off > file_size - 32 || next_size > file_size - 32 - next_off) bad("the archive is cut short (an incomplete download?)");
        if (next_size > lim.max_header) bad("the archive's header is too large");
        std::string header(std::size_t(next_size), '\0');
        if (!seek(f.get(), 32 + next_off) || std::fread(header.data(), 1, header.size(), f.get()) != header.size()) bad("cannot read the archive");
        if (crc32(0, header.data(), header.size()) != next_crc) bad("the archive is damaged (its header's CRC does not match)");
        for (int depth = 0;; ++depth) {
            In in{reinterpret_cast<const std::uint8_t*>(header.data()), header.size(), 0};
            const std::uint8_t t = in.byte();
            if (t == kEncodedHeader) {
                if (depth >= 4) bad("the archive's header is not one this launcher reads");
                Streams s = read_streams(in, lim.max_items);
                if (s.folders.empty()) bad("the archive's header is damaged");
                const std::vector<Folder> fo = place_folders(s, file_size);
                if (!s.folders[0].problem.empty()) bad(s.folders[0].problem);
                header = unpack_all(f.get(), fo[0], lim);
                continue;
            }
            if (t != kHeader) bad("the archive's header is not one this launcher reads");
            Streams s;
            for (;;) {
                const std::uint8_t id = in.byte();
                if (id == kEnd) break;
                if (id == kArchiveProperties) {
                    for (;;) {
                        if (in.number() == 0) break;
                        in.skip(in.number());
                    }
                } else if (id == kAdditionalStreamsInfo) {
                    bad("the archive's header is not one this launcher reads (additional streams)");
                } else if (id == kMainStreamsInfo) {
                    s = read_streams(in, lim.max_items);
                    a.folders = place_folders(s, file_size);
                } else if (id == kFilesInfo) {
                    read_files(in, s, a, lim);
                } else {
                    bad("the archive's header is not one this launcher reads");
                }
            }
            if (a.items.empty() && !s.subs.empty()) bad("the archive's header is damaged (streams without files)");
            break;
        }
    } catch (const Bad& b) {
        a = Archive{};
        if (why) *why = b.why;
        return false;
    } catch (const std::bad_alloc&) {
        a = Archive{};
        if (why) *why = "not enough memory to read the archive";
        return false;
    }
    return true;
}

bool extract(const fs::path& file, const Archive& a, const fs::path& out, const Options& o, std::string* why, bool* cancelled) {
    if (cancelled) *cancelled = false;
    std::unique_ptr<std::FILE, int (*)(std::FILE*)> f(open_read(file), std::fclose);
    Progress pr;
    pr.total = a.total;
    pr.of = a.files;
    std::uint64_t reported = 0;
    const auto report = [&](bool force) {
        if (o.progress && (force || pr.bytes - reported >= (std::uint64_t(4) << 20))) {
            reported = pr.bytes;
            o.progress(pr);
        }
    };
    const Limits lim;
    try {
        if (!f) bad("cannot open the archive");
        std::error_code ec;
        fs::create_directories(out, ec);
        if (ec || !fs::is_directory(out, ec)) bad("cannot create the folder " + b3io::u8string(out));
        // the folders and empty files first; then each folder's files in its stream's order
        for (const Item& it : a.items) {
            if (it.folder >= 0) continue;
            const fs::path p = out / b3io::u8path(it.name);
            if (it.dir) {
                fs::create_directories(p, ec);
                if (ec) bad("cannot create the folder " + b3io::u8string(p));
                continue;
            }
            fs::create_directories(p.parent_path(), ec);
            if (fs::exists(p, ec)) bad("the archive names a file twice (" + it.name.substr(0, 120) + ")");
            std::unique_ptr<std::FILE, int (*)(std::FILE*)> w(b3io::fopen(p, "wb"), std::fclose);
            if (!w || std::fclose(w.release()) != 0) bad("cannot write " + b3io::u8string(p));
            ++pr.files;
        }
        std::vector<std::uint8_t> buf(std::size_t(1) << 20);
        std::vector<std::vector<std::size_t>> by_folder(a.folders.size());   // each folder's items, in its stream's order
        for (std::size_t k = 0; k < a.items.size(); ++k)
            if (a.items[k].folder >= 0 && std::size_t(a.items[k].folder) < a.folders.size()) by_folder[std::size_t(a.items[k].folder)].push_back(k);
        for (std::size_t fi = 0; fi < a.folders.size(); ++fi) {
            if (by_folder[fi].empty()) continue;
            const Folder& F = a.folders[fi];
            Unpacker u(f.get(), F, lim);
            std::uint32_t folder_crc = 0;
            for (const std::size_t k : by_folder[fi]) {
                const Item& it = a.items[k];
                const fs::path p = out / b3io::u8path(it.name);
                fs::create_directories(p.parent_path(), ec);
                if (fs::exists(p, ec)) bad("the archive names a file twice (" + it.name.substr(0, 120) + ")");
                std::unique_ptr<std::FILE, int (*)(std::FILE*)> w(b3io::fopen(p, "wb"), std::fclose);
                if (!w) bad("cannot write " + b3io::u8string(p));
                std::uint32_t crc = 0;
                for (std::uint64_t left = it.size; left;) {
                    if (o.cancel && o.cancel->load()) {
                        if (cancelled) *cancelled = true;
                        bad("cancelled");
                    }
                    const std::size_t k = std::size_t(std::min<std::uint64_t>(left, buf.size()));
                    u.read(buf.data(), k);
                    crc = crc32(crc, buf.data(), k);
                    if (F.has_crc) folder_crc = crc32(folder_crc, buf.data(), k);
                    write_all(w.get(), buf.data(), k, p);
                    left -= k;
                    pr.bytes += k;
                    report(false);
                }
                if (std::fclose(w.release()) != 0) bad("cannot write " + b3io::u8string(p) + " (is the disk full?)");
                if (it.has_crc && crc != it.crc) bad("the archive's data is damaged (" + it.name.substr(0, 120) + ": its CRC does not match)");
                ++pr.files;
                report(true);
            }
            u.finish();
            if (F.has_crc && folder_crc != F.crc) bad("the archive's data is damaged (its CRC does not match)");
        }
    } catch (const Bad& b) {
        if (why) *why = b.why;
        return false;
    } catch (const std::bad_alloc&) {
        if (why) *why = "not enough memory to unpack the archive";
        return false;
    }
    report(true);
    return true;
}

}  // namespace b3launcher::sevenzip
