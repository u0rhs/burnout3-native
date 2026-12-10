// vu0_aot_rt.h -- the runtime of the generated VU0 microprograms (vu0 lane, 2026-11-07; tools/native/vu0_aot.py).
//
// A generated program is retail's VU0 micro code translated pair by pair into C++ (gen/native/vu0/vu0_aot_gen.cpp,
// committed; `make vu0-aot` regenerates it). It reproduces b3asset::Vu1::run with pair_timing = true (the VU0 pair
// timing: one pair per cycle, no stalls) exactly, from a settled core to a settled core, as src/native/vu0_unit.cpp
// runs it:
//   - each pair commits what became visible at its cycle first (MAC / STATUS 4 pairs after the FMAC, CLIP 4 after
//     the CLIP, Q 7 / 13 after DIV-SQRT / RSQRT, P 12 / 18 after the EFU op), then the upper slot is computed from the
//     pre-pair state, then the lower slot runs (memory stores at once), then the lower result, the VI writes and the
//     upper result are written (upper wins a same-register write);
//   - a conditional branch reading a VI the previous pair wrote sees the value before that write (Vu1's branch_vi);
//   - E bit: the next pair runs, then the launch ends; branches take effect after their delay slot.
// Pending flags fit a 4-slot ring: one flag update per pair at most, visible 4 pairs later, and every cycle runs a
// pair, so the entry a cycle commits sits in slot (cycle & 3) and that slot is free again for the pair's own update.
// The interpreter stays the reference in dev builds (make VU0_INTERP=1: -DB3_VU0_INTERP=1): B3_VU0_AOT=0 runs it alone,
// =check runs both on every launch and compares (src/native/vu0_unit.cpp). The shipped game has no interpreter: a
// launch no generated program covers is a fatal error there.
#ifndef B3NATIVE_VU0_AOT_RT_H
#define B3NATIVE_VU0_AOT_RT_H

#include "b3host/host.h"
#include "b3host/ps2float.h"
#include "b3host/ps2float_hw.h"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace b3native::vu0aot {

// The settled VU0 state between two launches, which is all that crosses a launch boundary: b3asset::Vu1's architectural
// fields under the same names (VF / VI / ACC / I / Q / P / R, the flags, TPC), so the generated code reads as the
// interpreter does. Vu0Unit keeps one; a dev build's interpreter runs copy it in and out.
struct Core {
    std::uint32_t vf[32][4] = {{0, 0, 0, 0x3F800000u}};
    std::uint16_t vi[16] = {};
    std::uint32_t acc[4] = {}, I = 0, Q = 0, P = 0, R = 0x3F800000u;
    std::uint32_t mac = 0, status = 0, clip = 0;
    std::uint32_t tpc = 0;
    struct Stats {
        std::uint64_t pairs = 0, cycles = 0, q_read_pending = 0, p_read_pending = 0, branch_vi_backup = 0;
        std::uint64_t flag_reads_prelaunch = 0;
    } stats;
};

namespace fr4 = b3fp::vufast4;   // vu0lanes: the dest lanes at once (ps2float_hw.h)
namespace fr = b3fp::vufast;   // rt1: hw under Ps2FloatEnv (Vu0Unit sets it), or ref with B3_VU0_FLOAT=ref (ps2float_hw.h)

// the same as src/b3asset/vu1.cpp's (anonymous namespace there)
inline std::uint32_t lane_mac(std::uint32_t v, int lane) {
    std::uint32_t m = 0;
    if ((v & 0x7FFFFFFFu) == 0) m |= 1u << (3 - lane);
    if (v & 0x80000000u) m |= 1u << (7 - lane);
    return m;
}
// vu0fast (2026-12-10): the four lanes of a register as one value (fr4::V4: an SSE2 / NEON vector, or four words
// where there is neither, B3_VU0_NO_SIMD included). A register's dest lanes are written as one 16-byte store (the
// others kept: a blend with its current lanes), so the next pair's 16-byte load of it is forwarded from the store (four
// 4-byte stores cannot be: a stall on every pair of a chain). Lane l is bit l of M (x = 1, w = 8). The values are the same.
using V4 = fr4::V4;
template <unsigned M>
[[gnu::always_inline]] inline V4 v4_blend(V4 o, V4 n) {   // n's lanes in M, o's elsewhere
    static_assert(M != 0 && M <= 15);
    if constexpr (M == 15) {
        return n;
    } else {
#if defined(B3FP_VUFAST4_SSE2)
        const __m128i m = _mm_set_epi32((M & 8) ? -1 : 0, (M & 4) ? -1 : 0, (M & 2) ? -1 : 0, (M & 1) ? -1 : 0);
        return _mm_or_si128(_mm_and_si128(m, n), _mm_andnot_si128(m, o));
#elif defined(B3FP_VUFAST4_NEON)
        const uint32x4_t m = {(M & 1) ? ~0u : 0u, (M & 2) ? ~0u : 0u, (M & 4) ? ~0u : 0u, (M & 8) ? ~0u : 0u};
        return vbslq_u32(m, n, o);
#else
        for (unsigned l = 0; l < 4; ++l)
            if ((M >> l) & 1) o.w[l] = n.w[l];
        return o;
#endif
    }
}
[[gnu::always_inline]] inline V4 v4_set(std::uint32_t x, std::uint32_t y, std::uint32_t z, std::uint32_t w) {
#if defined(B3FP_VUFAST4_SSE2)
    return _mm_set_epi32(static_cast<int>(w), static_cast<int>(z), static_cast<int>(y), static_cast<int>(x));
#elif defined(B3FP_VUFAST4_NEON)
    const uint32x4_t v = {x, y, z, w};
    return v;
#else
    return V4{{x, y, z, w}};
#endif
}
template <int L>
[[gnu::always_inline]] inline std::uint32_t v4_lane(V4 v) {
    static_assert(L >= 0 && L < 4);
#if defined(B3FP_VUFAST4_SSE2)
    if constexpr (L == 0) return static_cast<std::uint32_t>(_mm_cvtsi128_si32(v));
    else return static_cast<std::uint32_t>(_mm_cvtsi128_si32(_mm_shuffle_epi32(v, L)));
#elif defined(B3FP_VUFAST4_NEON)
    return vgetq_lane_u32(v, L);
#else
    return v.w[L];
#endif
}
// a register's lanes M from a value: one 16-byte store (a blend with the register where M is not all four)
template <unsigned M>
[[gnu::always_inline]] inline void store4(std::uint32_t* d, V4 n) {
    if constexpr (M == 15) fr4::v4_store(d, n);
    else fr4::v4_store(d, v4_blend<M>(fr4::v4_load(d), n));
}
template <unsigned M>
[[gnu::always_inline]] inline void store4(std::uint32_t* d, const std::uint32_t* s) { store4<M>(d, fr4::v4_load(s)); }
// the same from four values (the lanes outside M are not used), the vector built in registers (a stack array stored
// lane by lane and loaded whole would stall as the register did)
template <unsigned M>
[[gnu::always_inline]] inline void store4v(std::uint32_t* d, std::uint32_t x, std::uint32_t y, std::uint32_t z, std::uint32_t w) {
    store4<M>(d, v4_set(x, y, z, w));
}
// the MAC bits of the dest lanes M of four results: lane_mac(v[l], l) ORed over them
template <unsigned M>
[[gnu::always_inline]] inline std::uint32_t mac4(V4 x) {
    [[maybe_unused]] static constexpr std::uint8_t kRev[16] = {0, 8, 4, 12, 2, 10, 6, 14, 1, 9, 5, 13, 3, 11, 7, 15};   // lane l -> bit 3 - l
#if defined(B3FP_VUFAST4_SSE2)
    const int sign = _mm_movemask_ps(_mm_castsi128_ps(x)) & static_cast<int>(M);
    const int zero = _mm_movemask_ps(_mm_castsi128_ps(_mm_cmpeq_epi32(_mm_and_si128(x, _mm_set1_epi32(0x7FFFFFFF)),
                                                                      _mm_setzero_si128()))) & static_cast<int>(M);
    return kRev[zero] | (std::uint32_t(kRev[sign]) << 4);
#elif defined(B3FP_VUFAST4_NEON)
    const uint32x4_t bit = {1u, 2u, 4u, 8u};
    const unsigned sign = vaddvq_u32(vandq_u32(vtstq_u32(x, vdupq_n_u32(0x80000000u)), bit)) & M;
    const unsigned zero = vaddvq_u32(vandq_u32(vceqzq_u32(vandq_u32(x, vdupq_n_u32(0x7FFFFFFFu))), bit)) & M;
    return kRev[zero] | (std::uint32_t(kRev[sign]) << 4);
#else
    std::uint32_t m = 0;
    for (unsigned l = 0; l < 4; ++l)
        if ((M >> l) & 1) m |= lane_mac(x.w[l], static_cast<int>(l));
    return m;
#endif
}
template <unsigned M>
[[gnu::always_inline]] inline std::uint32_t mac4(const std::uint32_t* v) { return mac4<M>(fr4::v4_load(v)); }
inline std::uint32_t mac_to_status(std::uint32_t mac) {
    std::uint32_t s = 0;
    if (mac & 0x000F) s |= 1;
    if (mac & 0x00F0) s |= 2;
    if (mac & 0x0F00) s |= 4;
    if (mac & 0xF000) s |= 8;
    return s;
}
inline std::uint32_t ftoi(std::uint32_t b, int frac) {
    const double v = double(b3fp::flt(fr::clamp(b))) * double(1 << frac);
    if (v >= 2147483647.0) return 0x7FFFFFFFu;
    if (v <= -2147483648.0) return 0x80000000u;
    return std::uint32_t(std::int32_t(std::trunc(v)));
}
inline std::uint32_t itof(std::uint32_t b, int frac) { return fr::chop(double(std::int32_t(b)) / double(1 << frac)); }

struct Rt {
    Core& c;
    std::uint32_t* mem;   // VU0 data memory, 256 qwords
    std::uint64_t flag_commits = 0;
    struct Flag { bool v; std::uint32_t mac; } fl[4] = {};   // vu0fast: STATUS's Z S U O from the MAC at the commit
    struct Clip { bool v; std::uint32_t bits; } cl[4] = {};
    bool qp = false, pp = false;
    std::uint64_t qr = 0, pr = 0;
    std::uint32_t qn = 0, qs = 0, pn = 0;
    struct ViWrite { std::uint64_t cycle; std::uint8_t reg; std::uint16_t before; bool eligible; } vh[8] = {};
    unsigned nvh = 0;

    Rt(Core& core, std::uint32_t* data) : c(core), mem(data) {}

    std::uint32_t* qw(std::uint32_t a) { return mem + (a & 255u) * 4; }
    void commit_q() {
        c.Q = qn;
        c.status = (c.status & ~0x30u) | qs | (qs << 6);
        qp = false;
    }
    // vu0fast: the pair count `now` is the generated function's own local (a register), passed in; a member it sat in
    // memory with the rings and was incremented there every pair
    void commit(std::uint64_t now) {
        Flag& f = fl[now & 3];
        if (f.v) {
            c.mac = f.mac;
            const std::uint32_t st = mac_to_status(f.mac);
            c.status = (c.status & ~0xFu) | st | (st << 6);
            f.v = false;
            ++flag_commits;
        }
        Clip& k = cl[now & 3];
        if (k.v) { c.clip = ((c.clip << 6) | k.bits) & 0xFFFFFFu; k.v = false; }
        if (qp && qr <= now) commit_q();
        if (pp && pr <= now) { c.P = pn; pp = false; }
    }
    // vu0flags: commit() in parts, for the generator to emit only the ones that can fire at a pair (vu0_aot.py)
    void commit_flags(std::uint64_t now) {
        Flag& f = fl[now & 3];
        if (f.v) {
            c.mac = f.mac;
            const std::uint32_t st = mac_to_status(f.mac);
            c.status = (c.status & ~0xFu) | st | (st << 6);
            f.v = false;
            ++flag_commits;
        }
    }
    void commit_clip(std::uint64_t now) {
        Clip& k = cl[now & 3];
        if (k.v) { c.clip = ((c.clip << 6) | k.bits) & 0xFFFFFFu; k.v = false; }
    }
    void commit_q_due(std::uint64_t now) { if (qp && qr <= now) commit_q(); }
    void commit_p_due(std::uint64_t now) { if (pp && pr <= now) { c.P = pn; pp = false; } }
    // vu0flags: a VI write no conditional branch within 4 pairs can look behind (Rt::branch_vi): no history entry
    void set_vi(int r, std::uint16_t v, bool) {
        r &= 15;
        if (r != 0) c.vi[r] = v;
    }
    void push_flags(std::uint64_t now, std::uint32_t m) { fl[now & 3] = {true, m}; }
    void push_clip(std::uint64_t now, std::uint32_t bits) { cl[now & 3] = {true, bits}; }
    void clear_clip() { for (Clip& k : cl) k.v = false; }
    // the end of the launch: Vu1::settle's commit(~0): flags in order, then CLIP in order, then Q, then P
    void finish(std::uint64_t now) {
        for (unsigned k = 0; k < 4; ++k) {
            Flag& f = fl[(now + k) & 3];
            if (f.v) {
                c.mac = f.mac;
                const std::uint32_t st = mac_to_status(f.mac);
                c.status = (c.status & ~0xFu) | st | (st << 6);
                f.v = false;
                ++flag_commits;
            }
        }
        for (unsigned k = 0; k < 4; ++k) {
            Clip& q = cl[(now + k) & 3];
            if (q.v) { c.clip = ((c.clip << 6) | q.bits) & 0xFFFFFFu; q.v = false; }
        }
        if (qp) commit_q();
        if (pp) { c.P = pn; pp = false; }
        c.stats.pairs += now;
        c.stats.cycles += now;
    }
    void write_vi(std::uint64_t now, int r, std::uint16_t v, bool eligible) {
        r &= 15;
        if (r == 0) return;
        if (nvh == 8) { std::memmove(vh, vh + 1, 7 * sizeof vh[0]); --nvh; }
        vh[nvh++] = {now, std::uint8_t(r), c.vi[r], eligible};
        c.vi[r] = v;
    }
    std::uint16_t branch_vi(std::uint64_t now, int r, bool in_delay) {
        r &= 15;
        std::uint16_t v = c.vi[r];
        if (r == 0 || in_delay || nvh == 0) return v;
        const ViWrite& n = vh[nvh - 1];
        if (n.cycle + 1 != now || n.reg != r || !n.eligible) return v;
        for (unsigned k = nvh; k-- > 0;) {
            if (now - vh[k].cycle > 4) break;
            if (vh[k].reg == r) {
                if (!vh[k].eligible) break;
                v = vh[k].before;
            }
        }
        if (v != c.vi[r]) ++c.stats.branch_vi_backup;
        return v;
    }
    void flag_read(std::uint64_t base) { if (flag_commits == base) ++c.stats.flag_reads_prelaunch; }
    std::uint32_t qread() { if (qp) ++c.stats.q_read_pending; return c.Q; }
};

// vu0fast: the VF / VI registers the pairs reachable from an entry name (bit r: VF r / VI r) and the ones they write;
// Vu0Unit copies the named ones from the EE's register file into the core and the written ones back
// (tools/native/vu0_aot.py _reg_masks)
struct RegMask {
    std::uint32_t vf_in, vf_out;
    std::uint16_t vi_in, vi_out;
};

// One generated image: its loaded pair range, the SHA-256 of those pairs' words (lower then upper word per pair,
// little-endian; tools/native/vu0_aot_images.sha256), which Vu0Unit matches the micro memory against, and its program.
struct Image {
    const char* name;
    std::uint32_t pairs;                 // pairs 0 .. pairs-1
    const char* sha256;                  // 64 lower-case hex digits
    bool (*run)(Core& c, std::uint32_t* data, std::uint32_t entry);   // false: entry outside the image
    const RegMask* masks;                // per entry pair (0 .. pairs-1)
    bool (*run_safe)(Core& c, std::uint32_t* data, std::uint32_t entry);   // vu0fast: the form every entry may run
                                                                           // (run takes it for an entry retail never uses)
};
const Image* images(unsigned* n);   // gen/native/vu0/vu0_aot_gen.cpp

}  // namespace b3native::vu0aot

#endif
