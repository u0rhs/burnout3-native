// b3host/ps2float_hw.h -- the PS2 float operations of b3fp::ref (ps2float.h) on the host's float unit (rt1,
// 2026-11-07: VU0 micro mode as C++ spent ~22% of a native race in ref's software operations).
//
// b3fp::hw::add / sub / mul / madd / msub return exactly ref's bits, for code that runs under b3host::Ps2FloatEnv
// (round toward zero, denormals flushed to zero in and out: x86 MXCSR RZ + FTZ + DAZ, AArch64 FPCR RMode RZ + FZ):
//   - operands: ref clamps exponent 255 to signed Fmax (done here) and exponent 0 to signed zero (DAZ / FZ does it);
//   - mul: ref truncates the exact 24 x 24-bit product, overflow -> signed Fmax, below FLT_MIN -> signed zero; RZ gives
//     the same: the truncation, RZ's overflow result is the largest finite value, and a result below FLT_MIN is
//     flushed (tininess before or after rounding agree under RZ);
//   - add / sub: ref truncates the double sum (chop(RN53(a + b))). With exponents at most 28 apart the double sum is
//     exact (24 + 28 bits and a carry fit in 53), so ref's result is RZ of the exact sum -- the host's add here. Further
//     apart the double's round-to-nearest can land on the other side of a binary32 boundary RZ stops at (an exact tie
//     rounded to even back to the larger operand; a power-of-two larger operand, whose lower neighbours are twice as
//     close; test_vufloat found both): those run ref itself in the default environment (rare: a tiny value added to a
//     large one). x - x is +0 in both;
//   - madd / msub: ref's product rounded first, then the sum (as the hardware, not fused), composed the same way.
// vu_div / vu_sqrt / vu_rsqrt (and other ref operations staged in double) depend on round to nearest: hw runs them as
// ref inside a b3host::DefaultFloatEnv scope, operands and result passing through volatiles so that no double
// operation moves across the mode switch.
// Checked against ref op by op (tests/test_vufloat.cpp: random and structured operands, x86 and AArch64) and per launch
// by B3_VU0_AOT=check.
//
// The operations are [[gnu::always_inline]]: the generated VU0 programs are too large for the inliner's own budget, and
// a call per operation (plus vufast's hw / ref test) cost ~12% of a race (perf, rt1). Inlining is safe: the units
// that compute under Ps2FloatEnv are compiled with -frounding-math (Makefile VU0_FP_ENV).
// The environment must be set before the code that uses hw is entered, in a function the compiler cannot inline across
// it: without FENV_ACCESS an inlined float operation may be scheduled before the MXCSR / FPCR write (clang on AArch64
// did, in test_vufloat's first version). Vu0Unit sets Ps2FloatEnv and then calls the program through a pointer.
//
// b3fp::vufast: the operations the VU0 C++ (src/native/vu0_aot_rt.h) calls: hw when B3_VU0_FLOAT is unset or "hw" (the
// caller then runs the launch under Ps2FloatEnv: Vu0Unit), ref when B3_VU0_FLOAT=ref (no environment change).
#ifndef B3HOST_PS2FLOAT_HW_H
#define B3HOST_PS2FLOAT_HW_H
// No fused multiply-add anywhere these operations are inlined: madd / msub round the product first (a fused one is exactly
// the rounding difference ref forbids). The port's flags say -ffp-contract=off; clang's own default would contract on
// arm64 (Apple clang included), so the header says it too for any build that includes it (the replay tool's, a Mac's).
// GCC has no STDC FP_CONTRACT (it warns) and is held by the flag.
#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

#include "b3host/fenv.h"
#include "b3host/ps2float.h"

#include <cstdint>
#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>   // vu0lanes (vufast4)
#elif defined(__aarch64__) && defined(__ARM_NEON)
#include <arm_neon.h>   // vu0neon (vufast4 on AArch64: Apple Silicon, Linux arm64)
#endif
#include <cstdlib>
#include <cstring>

namespace b3fp {
namespace hw {

[[gnu::always_inline]] inline std::uint32_t clamp255(std::uint32_t b) { return (b & kExp) == kExp ? (b & kSign) | kFmax : b; }

[[gnu::always_inline]] inline std::uint32_t mul(std::uint32_t a, std::uint32_t b) { return bits(flt(clamp255(a)) * flt(clamp255(b))); }
// ref's add / sub in the default environment (the double sum rounded to nearest, as ref assumes)
[[gnu::noinline]] inline std::uint32_t add_ref(std::uint32_t a, std::uint32_t b) {
    b3host::DefaultFloatEnv env;
    volatile std::uint32_t va = a, vb = b;
    volatile std::uint32_t r = ref::add(va, vb);
    return r;
}
[[gnu::noinline]] inline std::uint32_t sub_ref(std::uint32_t a, std::uint32_t b) {
    b3host::DefaultFloatEnv env;
    volatile std::uint32_t va = a, vb = b;
    volatile std::uint32_t r = ref::sub(va, vb);
    return r;
}
[[gnu::always_inline]] inline bool far_apart(std::uint32_t a, std::uint32_t b) {   // both non-zero exponents, more than 28 apart
    const int ea = static_cast<int>((a >> 23) & 0xFFu), eb = static_cast<int>((b >> 23) & 0xFFu);
    const int d = ea - eb;
    return ea != 0 && eb != 0 && (d > 28 || d < -28);
}
[[gnu::always_inline]] inline std::uint32_t add(std::uint32_t a, std::uint32_t b) {
    a = clamp255(a);
    b = clamp255(b);
    if (far_apart(a, b)) [[unlikely]] return add_ref(a, b);
    return bits(flt(a) + flt(b));
}
[[gnu::always_inline]] inline std::uint32_t sub(std::uint32_t a, std::uint32_t b) {
    a = clamp255(a);
    b = clamp255(b);
    if (far_apart(a, b)) [[unlikely]] return sub_ref(a, b);
    return bits(flt(a) - flt(b));
}
[[gnu::always_inline]] inline std::uint32_t madd(std::uint32_t acc, std::uint32_t a, std::uint32_t b) { return add(acc, mul(a, b)); }
[[gnu::always_inline]] inline std::uint32_t msub(std::uint32_t acc, std::uint32_t a, std::uint32_t b) { return sub(acc, mul(a, b)); }

#if defined(B3HOST_HAVE_PS2_FLOAT_ENV)
[[gnu::noinline]] inline std::uint32_t vu_div(std::uint32_t n, std::uint32_t d) {
    b3host::DefaultFloatEnv env;
    volatile std::uint32_t vn = n, vd = d;
    volatile std::uint32_t r = ref::vu_div(vn, vd);
    return r;
}
[[gnu::noinline]] inline std::uint32_t vu_sqrt(std::uint32_t x) {
    b3host::DefaultFloatEnv env;
    volatile std::uint32_t vx = x;
    volatile std::uint32_t r = ref::vu_sqrt(vx);
    return r;
}
[[gnu::noinline]] inline std::uint32_t vu_rsqrt(std::uint32_t n, std::uint32_t d) {
    b3host::DefaultFloatEnv env;
    volatile std::uint32_t vn = n, vd = d;
    volatile std::uint32_t r = ref::vu_rsqrt(vn, vd);
    return r;
}
#endif

}  // namespace hw

namespace vufast {
#if defined(B3HOST_HAVE_PS2_FLOAT_ENV)
// hw unless B3_VU0_FLOAT=ref (read once)
inline const bool kHw = [] {
    const char* e = std::getenv("B3_VU0_FLOAT");
    return !(e && std::strcmp(e, "ref") == 0);
}();
#else
inline const bool kHw = false;   // no host float environment to set: ref
#endif
using ref::chop;
using ref::clamp;
using ref::max;
using ref::min;
#if defined(B3HOST_HAVE_PS2_FLOAT_ENV)
[[gnu::always_inline]] inline std::uint32_t add(std::uint32_t a, std::uint32_t b) { return kHw ? hw::add(a, b) : ref::add(a, b); }
[[gnu::always_inline]] inline std::uint32_t sub(std::uint32_t a, std::uint32_t b) { return kHw ? hw::sub(a, b) : ref::sub(a, b); }
[[gnu::always_inline]] inline std::uint32_t mul(std::uint32_t a, std::uint32_t b) { return kHw ? hw::mul(a, b) : ref::mul(a, b); }
[[gnu::always_inline]] inline std::uint32_t madd(std::uint32_t c, std::uint32_t a, std::uint32_t b) { return kHw ? hw::madd(c, a, b) : ref::madd(c, a, b); }
[[gnu::always_inline]] inline std::uint32_t msub(std::uint32_t c, std::uint32_t a, std::uint32_t b) { return kHw ? hw::msub(c, a, b) : ref::msub(c, a, b); }
inline std::uint32_t vu_div(std::uint32_t n, std::uint32_t d) { return kHw ? hw::vu_div(n, d) : ref::vu_div(n, d); }
inline std::uint32_t vu_sqrt(std::uint32_t x) { return kHw ? hw::vu_sqrt(x) : ref::vu_sqrt(x); }
inline std::uint32_t vu_rsqrt(std::uint32_t n, std::uint32_t d) { return kHw ? hw::vu_rsqrt(n, d) : ref::vu_rsqrt(n, d); }
#else
using ref::add;
using ref::madd;
using ref::msub;
using ref::mul;
using ref::sub;
using ref::vu_div;
using ref::vu_rsqrt;
using ref::vu_sqrt;
#endif
}  // namespace vufast

// vu0lanes (1.4.1, issue #15): vufast's FMAC operations on the four lanes of a VU register at once, for the generated VU0
// programs (tools/native/vu0_aot.py emits them for an instruction with two or more dest lanes). out[l] is vufast's
// result for lane l, bit for bit, for every lane in `mask` (bit l: lane l, x = 0); the other lanes of out are unspecified.
// x86 (SSE2) under Ps2FloatEnv: a packed lane is the scalar operation on that lane -- the same rounding (RZ), the same
// flush (FTZ / DAZ), the same inputs -- so the four lanes run as one mulps / addps / subps after the four clamp255s (a
// compare and a blend); a dest lane whose exponents are more than 28 apart (hw's far_apart) is done again by hw::add /
// sub, which run ref there. madd / msub: the product rounded first, then the add, as hw::madd / msub. AArch64 the same on
// NEON (vu0neon, below). Elsewhere (neither, or vufast running ref: B3_VU0_FLOAT=ref) lane by lane through vufast.
namespace vufast4 {
// B3_VU0_NO_SIMD=1 (vu0fast): neither four-lane form, the plain lane-by-lane code on every platform (a test of the path
// a platform without SSE2 / NEON takes)
#if defined(B3HOST_HAVE_PS2_FLOAT_ENV) && (defined(__SSE2__) || defined(_M_X64)) && !B3_VU0_NO_SIMD
namespace detail {
[[gnu::always_inline]] inline __m128i load(const std::uint32_t* p) { return _mm_loadu_si128(reinterpret_cast<const __m128i*>(p)); }
[[gnu::always_inline]] inline __m128i splat(std::uint32_t v) { return _mm_set1_epi32(static_cast<int>(v)); }
[[gnu::always_inline]] inline void store(std::uint32_t* p, __m128i v) { _mm_storeu_si128(reinterpret_cast<__m128i*>(p), v); }
// hw::clamp255 on each lane. vu0fast: as b - (is & (mag - Fmax)) with mag = |b|'s bits and is = (mag > Fmax), a
// signed compare (both below 2^31): mag > Fmax exactly when the exponent is 255, and then b - mag + Fmax = sign | Fmax;
// elsewhere b. Five operations and two constants (it was seven and three)
[[gnu::always_inline]] inline __m128i clamp255(__m128i b) {
    const __m128i fmax = _mm_set1_epi32(static_cast<int>(kFmax));
    const __m128i mag = _mm_and_si128(b, _mm_set1_epi32(0x7FFFFFFF));
    const __m128i is = _mm_cmpgt_epi32(mag, fmax);
    return _mm_sub_epi32(b, _mm_and_si128(is, _mm_sub_epi32(mag, fmax)));
}
// hw::far_apart on each lane, as a 4-bit mask, for clamped lanes (exponents 0..254). vu0fast: the exponent fields
// compared in place (x = a & kExp: the exponent times 2^23, so the difference of two is (ea - eb) * 2^23 with no
// overflow, more than 28 apart when beyond +-28 * 2^23); a zero exponent is never far (hw's rule)
[[gnu::always_inline]] inline int far_lanes(__m128i a, __m128i b) {
    const __m128i e = _mm_set1_epi32(static_cast<int>(kExp)), zero = _mm_setzero_si128();
    const __m128i ea = _mm_and_si128(a, e), eb = _mm_and_si128(b, e);
    const __m128i d = _mm_sub_epi32(ea, eb);
    const __m128i far = _mm_or_si128(_mm_cmpgt_epi32(d, _mm_set1_epi32(28 << 23)), _mm_cmplt_epi32(d, _mm_set1_epi32(-(28 << 23))));
    const __m128i either_zero = _mm_or_si128(_mm_cmpeq_epi32(ea, zero), _mm_cmpeq_epi32(eb, zero));
    return _mm_movemask_ps(_mm_castsi128_ps(_mm_andnot_si128(either_zero, far)));
}
[[gnu::always_inline]] inline __m128i mul(__m128i a, __m128i b) {
    return _mm_castps_si128(_mm_mul_ps(_mm_castsi128_ps(clamp255(a)), _mm_castsi128_ps(clamp255(b))));
}
template <bool CA, bool CB>   // vu0fast: an operand proven finite (exponent below 255) skips its clamp255 (the identity there)
[[gnu::always_inline]] inline __m128i mul_c(__m128i a, __m128i b) {
    if constexpr (CA) a = clamp255(a);
    if constexpr (CB) b = clamp255(b);
    return _mm_castps_si128(_mm_mul_ps(_mm_castsi128_ps(a), _mm_castsi128_ps(b)));
}
// the lanes far_lanes found, again by hw::add / sub (out of line: vu0fast, one copy instead of one per site)
template <bool Sub>
[[gnu::noinline, gnu::cold]] inline void far_fix(std::uint32_t* out, __m128i a, __m128i b, int f) {
    alignas(16) std::uint32_t la[4], lb[4];
    _mm_store_si128(reinterpret_cast<__m128i*>(la), a);
    _mm_store_si128(reinterpret_cast<__m128i*>(lb), b);
    for (unsigned l = 0; l < 4; ++l)
        if ((f >> l) & 1) out[l] = Sub ? hw::sub(la[l], lb[l]) : hw::add(la[l], lb[l]);
}
template <bool Sub>
[[gnu::noinline, gnu::cold]] inline __m128i far_fix_r(__m128i r, __m128i a, __m128i b, int f) {
    alignas(16) std::uint32_t o[4];
    _mm_store_si128(reinterpret_cast<__m128i*>(o), r);
    far_fix<Sub>(o, a, b, f);
    return _mm_load_si128(reinterpret_cast<const __m128i*>(o));
}
// ClampB false: b is a product (mul) of clamped lanes, rounded toward zero -- never exponent 255 (an overflow is Fmax
// under RZ, and no lane is NaN), so its clamp255 is the identity (vu0fast)
template <bool Sub, bool ClampB = true>
[[gnu::always_inline]] inline void addsub(std::uint32_t* out, __m128i a, __m128i b, unsigned mask) {
    a = clamp255(a);
    if constexpr (ClampB) b = clamp255(b);
    const __m128 fa = _mm_castsi128_ps(a), fb = _mm_castsi128_ps(b);
    _mm_storeu_si128(reinterpret_cast<__m128i*>(out), _mm_castps_si128(Sub ? _mm_sub_ps(fa, fb) : _mm_add_ps(fa, fb)));
    if (const int f = far_lanes(a, b) & static_cast<int>(mask)) [[unlikely]]   // (rare: a tiny value added to a large one)
        far_fix<Sub>(out, a, b, f);
}
// vu0fast: the same with the result in a register (the generated programs keep ACC in one across pairs)
template <bool Sub, bool ClampB = true, bool ClampA = true>
[[gnu::always_inline]] inline __m128i addsub_r(__m128i a, __m128i b, unsigned mask) {
    if constexpr (ClampA) a = clamp255(a);
    if constexpr (ClampB) b = clamp255(b);
    const __m128 fa = _mm_castsi128_ps(a), fb = _mm_castsi128_ps(b);
    __m128i r = _mm_castps_si128(Sub ? _mm_sub_ps(fa, fb) : _mm_add_ps(fa, fb));
    if (const int f = far_lanes(a, b) & static_cast<int>(mask)) [[unlikely]] r = far_fix_r<Sub>(r, a, b, f);
    return r;
}
}  // namespace detail
#define B3FP_VUFAST4_SIMD 1
#define B3FP_VUFAST4_SSE2 1
#elif defined(B3HOST_HAVE_PS2_FLOAT_ENV) && defined(__aarch64__) && defined(__ARM_NEON) && !B3_VU0_NO_SIMD
// vu0neon (1.4.1): the same on AArch64 NEON under Ps2FloatEnv (FPCR RMode RZ + FZ, fenv.h). AArch64's Advanced SIMD
// arithmetic rounds and flushes by FPCR exactly as the scalar unit does (unlike AArch32 NEON's fixed "standard" mode), so
// a lane of fmul / fadd / fsub (.4s) is hw's scalar operation on that lane. fmul and fadd stay separate instructions
// (-ffp-contract=off; vmlaq / vfmaq are not used).
namespace detail {
[[gnu::always_inline]] inline uint32x4_t load(const std::uint32_t* p) { return vld1q_u32(p); }
[[gnu::always_inline]] inline uint32x4_t splat(std::uint32_t v) { return vdupq_n_u32(v); }
[[gnu::always_inline]] inline void store(std::uint32_t* p, uint32x4_t v) { vst1q_u32(p, v); }
[[gnu::always_inline]] inline uint32x4_t clamp255(uint32x4_t b) {   // hw::clamp255 on each lane
    const uint32x4_t e = vdupq_n_u32(kExp);
    const uint32x4_t is = vceqq_u32(vandq_u32(b, e), e);
    return vbslq_u32(is, vorrq_u32(vandq_u32(b, vdupq_n_u32(kSign)), vdupq_n_u32(kFmax)), b);
}
[[gnu::always_inline]] inline int far_lanes(uint32x4_t a, uint32x4_t b) {   // hw::far_apart on each lane, as a 4-bit mask
    const uint32x4_t ff = vdupq_n_u32(0xFF);
    const uint32x4_t ea = vandq_u32(vshrq_n_u32(a, 23), ff), eb = vandq_u32(vshrq_n_u32(b, 23), ff);
    const uint32x4_t far = vcgtq_u32(vabdq_u32(ea, eb), vdupq_n_u32(28));
    const uint32x4_t either_zero = vorrq_u32(vceqzq_u32(ea), vceqzq_u32(eb));
    const uint32x4_t m = vbicq_u32(far, either_zero);
    if (vmaxvq_u32(m) == 0) return 0;   // (the common case: no lane)
    const uint32x4_t bit = {1u, 2u, 4u, 8u};
    return static_cast<int>(vaddvq_u32(vandq_u32(m, bit)));
}
[[gnu::always_inline]] inline uint32x4_t mul(uint32x4_t a, uint32x4_t b) {
    return vreinterpretq_u32_f32(vmulq_f32(vreinterpretq_f32_u32(clamp255(a)), vreinterpretq_f32_u32(clamp255(b))));
}
template <bool CA, bool CB>   // vu0fast: as the SSE2 form's mul_c
[[gnu::always_inline]] inline uint32x4_t mul_c(uint32x4_t a, uint32x4_t b) {
    if constexpr (CA) a = clamp255(a);
    if constexpr (CB) b = clamp255(b);
    return vreinterpretq_u32_f32(vmulq_f32(vreinterpretq_f32_u32(a), vreinterpretq_f32_u32(b)));
}
template <bool Sub>
[[gnu::noinline, gnu::cold]] inline void far_fix(std::uint32_t* out, uint32x4_t a, uint32x4_t b, int f) {
    std::uint32_t la[4], lb[4];
    vst1q_u32(la, a);
    vst1q_u32(lb, b);
    for (unsigned l = 0; l < 4; ++l)
        if ((f >> l) & 1) out[l] = Sub ? hw::sub(la[l], lb[l]) : hw::add(la[l], lb[l]);
}
template <bool Sub>
[[gnu::noinline, gnu::cold]] inline uint32x4_t far_fix_r(uint32x4_t r, uint32x4_t a, uint32x4_t b, int f) {
    std::uint32_t o[4];
    vst1q_u32(o, r);
    far_fix<Sub>(o, a, b, f);
    return vld1q_u32(o);
}
template <bool Sub, bool ClampB = true>   // ClampB: as the SSE2 form's (a product rounded toward zero by FPCR)
[[gnu::always_inline]] inline void addsub(std::uint32_t* out, uint32x4_t a, uint32x4_t b, unsigned mask) {
    a = clamp255(a);
    if constexpr (ClampB) b = clamp255(b);
    const float32x4_t fa = vreinterpretq_f32_u32(a), fb = vreinterpretq_f32_u32(b);
    vst1q_u32(out, vreinterpretq_u32_f32(Sub ? vsubq_f32(fa, fb) : vaddq_f32(fa, fb)));
    if (const int f = far_lanes(a, b) & static_cast<int>(mask)) [[unlikely]]   // (rare: a tiny value added to a large one)
        far_fix<Sub>(out, a, b, f);
}
template <bool Sub, bool ClampB = true, bool ClampA = true>   // vu0fast: the result in a register (as the SSE2 form's addsub_r)
[[gnu::always_inline]] inline uint32x4_t addsub_r(uint32x4_t a, uint32x4_t b, unsigned mask) {
    if constexpr (ClampA) a = clamp255(a);
    if constexpr (ClampB) b = clamp255(b);
    const float32x4_t fa = vreinterpretq_f32_u32(a), fb = vreinterpretq_f32_u32(b);
    uint32x4_t r = vreinterpretq_u32_f32(Sub ? vsubq_f32(fa, fb) : vaddq_f32(fa, fb));
    if (const int f = far_lanes(a, b) & static_cast<int>(mask)) [[unlikely]] r = far_fix_r<Sub>(r, a, b, f);
    return r;
}
}  // namespace detail
#define B3FP_VUFAST4_SIMD 1
#define B3FP_VUFAST4_NEON 1
#endif

// The lane-by-lane form (vufast, as the per-lane code was) is taken under B3_VU0_FLOAT=ref and on every platform
// without SSE2. a, b: a register's four lanes; s: one value for every lane (a broadcast field, Q or I); acc: ACC's lanes.
#if defined(B3FP_VUFAST4_SIMD)
[[gnu::always_inline]] inline bool simd() { return vufast::kHw; }
#else
[[gnu::always_inline]] inline constexpr bool simd() { return false; }
#endif

// vu0fast (2026-12-10): the lane-by-lane forms out of line (noinline, cold) where the four-lane form exists, so each
// of the ~400 FMAC sites in the generated programs carries the call only, not a second copy of the operation
#if defined(B3FP_VUFAST4_SIMD)
#define B3FP_VUFAST4_LANES [[gnu::noinline, gnu::cold]] inline
#else
#define B3FP_VUFAST4_LANES [[gnu::always_inline]] inline
#endif
namespace lanes {
B3FP_VUFAST4_LANES void add_vv(std::uint32_t* out, const std::uint32_t* a, const std::uint32_t* b, unsigned mask) {
    for (unsigned l = 0; l < 4; ++l) if ((mask >> l) & 1) out[l] = vufast::add(a[l], b[l]);
}
B3FP_VUFAST4_LANES void add_vs(std::uint32_t* out, const std::uint32_t* a, std::uint32_t s, unsigned mask) {
    for (unsigned l = 0; l < 4; ++l) if ((mask >> l) & 1) out[l] = vufast::add(a[l], s);
}
B3FP_VUFAST4_LANES void sub_vv(std::uint32_t* out, const std::uint32_t* a, const std::uint32_t* b, unsigned mask) {
    for (unsigned l = 0; l < 4; ++l) if ((mask >> l) & 1) out[l] = vufast::sub(a[l], b[l]);
}
B3FP_VUFAST4_LANES void sub_vs(std::uint32_t* out, const std::uint32_t* a, std::uint32_t s, unsigned mask) {
    for (unsigned l = 0; l < 4; ++l) if ((mask >> l) & 1) out[l] = vufast::sub(a[l], s);
}
B3FP_VUFAST4_LANES void mul_vv(std::uint32_t* out, const std::uint32_t* a, const std::uint32_t* b, unsigned mask) {
    for (unsigned l = 0; l < 4; ++l) if ((mask >> l) & 1) out[l] = vufast::mul(a[l], b[l]);
}
B3FP_VUFAST4_LANES void mul_vs(std::uint32_t* out, const std::uint32_t* a, std::uint32_t s, unsigned mask) {
    for (unsigned l = 0; l < 4; ++l) if ((mask >> l) & 1) out[l] = vufast::mul(a[l], s);
}
B3FP_VUFAST4_LANES void madd_vv(std::uint32_t* out, const std::uint32_t* acc, const std::uint32_t* a, const std::uint32_t* b, unsigned mask) {
    for (unsigned l = 0; l < 4; ++l) if ((mask >> l) & 1) out[l] = vufast::madd(acc[l], a[l], b[l]);
}
B3FP_VUFAST4_LANES void madd_vs(std::uint32_t* out, const std::uint32_t* acc, const std::uint32_t* a, std::uint32_t s, unsigned mask) {
    for (unsigned l = 0; l < 4; ++l) if ((mask >> l) & 1) out[l] = vufast::madd(acc[l], a[l], s);
}
B3FP_VUFAST4_LANES void msub_vv(std::uint32_t* out, const std::uint32_t* acc, const std::uint32_t* a, const std::uint32_t* b, unsigned mask) {
    for (unsigned l = 0; l < 4; ++l) if ((mask >> l) & 1) out[l] = vufast::msub(acc[l], a[l], b[l]);
}
B3FP_VUFAST4_LANES void msub_vs(std::uint32_t* out, const std::uint32_t* acc, const std::uint32_t* a, std::uint32_t s, unsigned mask) {
    for (unsigned l = 0; l < 4; ++l) if ((mask >> l) & 1) out[l] = vufast::msub(acc[l], a[l], s);
}
}  // namespace lanes

[[gnu::always_inline]] inline void add_vv(std::uint32_t* out, const std::uint32_t* a, const std::uint32_t* b, unsigned mask) {
#if defined(B3FP_VUFAST4_SIMD)
    if (simd()) [[likely]] { detail::addsub<false>(out, detail::load(a), detail::load(b), mask); return; }
#endif
    lanes::add_vv(out, a, b, mask);
}
[[gnu::always_inline]] inline void add_vs(std::uint32_t* out, const std::uint32_t* a, std::uint32_t s, unsigned mask) {
#if defined(B3FP_VUFAST4_SIMD)
    if (simd()) [[likely]] { detail::addsub<false>(out, detail::load(a), detail::splat(s), mask); return; }
#endif
    lanes::add_vs(out, a, s, mask);
}
[[gnu::always_inline]] inline void sub_vv(std::uint32_t* out, const std::uint32_t* a, const std::uint32_t* b, unsigned mask) {
#if defined(B3FP_VUFAST4_SIMD)
    if (simd()) [[likely]] { detail::addsub<true>(out, detail::load(a), detail::load(b), mask); return; }
#endif
    lanes::sub_vv(out, a, b, mask);
}
[[gnu::always_inline]] inline void sub_vs(std::uint32_t* out, const std::uint32_t* a, std::uint32_t s, unsigned mask) {
#if defined(B3FP_VUFAST4_SIMD)
    if (simd()) [[likely]] { detail::addsub<true>(out, detail::load(a), detail::splat(s), mask); return; }
#endif
    lanes::sub_vs(out, a, s, mask);
}
[[gnu::always_inline]] inline void mul_vv(std::uint32_t* out, const std::uint32_t* a, const std::uint32_t* b, unsigned mask) {
#if defined(B3FP_VUFAST4_SIMD)
    if (simd()) [[likely]] { detail::store(out, detail::mul(detail::load(a), detail::load(b))); return; }
#endif
    lanes::mul_vv(out, a, b, mask);
}
[[gnu::always_inline]] inline void mul_vs(std::uint32_t* out, const std::uint32_t* a, std::uint32_t s, unsigned mask) {
#if defined(B3FP_VUFAST4_SIMD)
    if (simd()) [[likely]] { detail::store(out, detail::mul(detail::load(a), detail::splat(s))); return; }
#endif
    lanes::mul_vs(out, a, s, mask);
}
// madd / msub: ACC +/- a * b with the product rounded first (hw::madd = add(acc, mul(a, b)))
[[gnu::always_inline]] inline void madd_vv(std::uint32_t* out, const std::uint32_t* acc, const std::uint32_t* a, const std::uint32_t* b, unsigned mask) {
#if defined(B3FP_VUFAST4_SIMD)
    if (simd()) [[likely]] { detail::addsub<false, false>(out, detail::load(acc), detail::mul(detail::load(a), detail::load(b)), mask); return; }
#endif
    lanes::madd_vv(out, acc, a, b, mask);
}
[[gnu::always_inline]] inline void madd_vs(std::uint32_t* out, const std::uint32_t* acc, const std::uint32_t* a, std::uint32_t s, unsigned mask) {
#if defined(B3FP_VUFAST4_SIMD)
    if (simd()) [[likely]] { detail::addsub<false, false>(out, detail::load(acc), detail::mul(detail::load(a), detail::splat(s)), mask); return; }
#endif
    lanes::madd_vs(out, acc, a, s, mask);
}
[[gnu::always_inline]] inline void msub_vv(std::uint32_t* out, const std::uint32_t* acc, const std::uint32_t* a, const std::uint32_t* b, unsigned mask) {
#if defined(B3FP_VUFAST4_SIMD)
    if (simd()) [[likely]] { detail::addsub<true, false>(out, detail::load(acc), detail::mul(detail::load(a), detail::load(b)), mask); return; }
#endif
    lanes::msub_vv(out, acc, a, b, mask);
}
[[gnu::always_inline]] inline void msub_vs(std::uint32_t* out, const std::uint32_t* acc, const std::uint32_t* a, std::uint32_t s, unsigned mask) {
#if defined(B3FP_VUFAST4_SIMD)
    if (simd()) [[likely]] { detail::addsub<true, false>(out, detail::load(acc), detail::mul(detail::load(a), detail::splat(s)), mask); return; }
#endif
    lanes::msub_vs(out, acc, a, s, mask);
}

// vu0fast (2026-12-10): the register forms -- the result returned as a V4 (the four lanes in a vector register where
// there is SIMD), ACC taken as one, so the generated programs keep ACC in a local across pairs instead of storing and
// reloading it through memory every pair. Lane for lane the same operations as the forms above.
#if defined(B3FP_VUFAST4_SSE2)
using V4 = __m128i;
#elif defined(B3FP_VUFAST4_NEON)
using V4 = uint32x4_t;
#else
struct V4 { std::uint32_t w[4]; };
#endif
[[gnu::always_inline]] inline V4 v4_load(const std::uint32_t* p) {
#if defined(B3FP_VUFAST4_SIMD)
    return detail::load(p);
#else
    V4 v;
    std::memcpy(v.w, p, 16);
    return v;
#endif
}
[[gnu::always_inline]] inline void v4_store(std::uint32_t* p, V4 v) {
#if defined(B3FP_VUFAST4_SIMD)
    detail::store(p, v);
#else
    std::memcpy(p, v.w, 16);
#endif
}
namespace lanes_r {   // the lane-by-lane forms (lanes::), returned as a V4; the lanes outside mask are 0
B3FP_VUFAST4_LANES V4 add_vv(const std::uint32_t* a, const std::uint32_t* b, unsigned mask) { alignas(16) std::uint32_t o[4] = {}; lanes::add_vv(o, a, b, mask); return v4_load(o); }
B3FP_VUFAST4_LANES V4 add_vs(const std::uint32_t* a, std::uint32_t s, unsigned mask) { alignas(16) std::uint32_t o[4] = {}; lanes::add_vs(o, a, s, mask); return v4_load(o); }
B3FP_VUFAST4_LANES V4 sub_vv(const std::uint32_t* a, const std::uint32_t* b, unsigned mask) { alignas(16) std::uint32_t o[4] = {}; lanes::sub_vv(o, a, b, mask); return v4_load(o); }
B3FP_VUFAST4_LANES V4 sub_vs(const std::uint32_t* a, std::uint32_t s, unsigned mask) { alignas(16) std::uint32_t o[4] = {}; lanes::sub_vs(o, a, s, mask); return v4_load(o); }
B3FP_VUFAST4_LANES V4 mul_vv(const std::uint32_t* a, const std::uint32_t* b, unsigned mask) { alignas(16) std::uint32_t o[4] = {}; lanes::mul_vv(o, a, b, mask); return v4_load(o); }
B3FP_VUFAST4_LANES V4 mul_vs(const std::uint32_t* a, std::uint32_t s, unsigned mask) { alignas(16) std::uint32_t o[4] = {}; lanes::mul_vs(o, a, s, mask); return v4_load(o); }
B3FP_VUFAST4_LANES V4 madd_vv(V4 acc, const std::uint32_t* a, const std::uint32_t* b, unsigned mask) {
    alignas(16) std::uint32_t o[4] = {}, c[4];
    v4_store(c, acc);
    lanes::madd_vv(o, c, a, b, mask);
    return v4_load(o);
}
B3FP_VUFAST4_LANES V4 madd_vs(V4 acc, const std::uint32_t* a, std::uint32_t s, unsigned mask) {
    alignas(16) std::uint32_t o[4] = {}, c[4];
    v4_store(c, acc);
    lanes::madd_vs(o, c, a, s, mask);
    return v4_load(o);
}
B3FP_VUFAST4_LANES V4 msub_vv(V4 acc, const std::uint32_t* a, const std::uint32_t* b, unsigned mask) {
    alignas(16) std::uint32_t o[4] = {}, c[4];
    v4_store(c, acc);
    lanes::msub_vv(o, c, a, b, mask);
    return v4_load(o);
}
B3FP_VUFAST4_LANES V4 msub_vs(V4 acc, const std::uint32_t* a, std::uint32_t s, unsigned mask) {
    alignas(16) std::uint32_t o[4] = {}, c[4];
    v4_store(c, acc);
    lanes::msub_vs(o, c, a, s, mask);
    return v4_load(o);
}
}  // namespace lanes_r
#if defined(B3FP_VUFAST4_SIMD)
#define B3FP_VUFAST4_R(simd_expr, lanes_expr) do { if (simd()) [[likely]] return simd_expr; return lanes_expr; } while (0)
#else
#define B3FP_VUFAST4_R(simd_expr, lanes_expr) return lanes_expr
#endif
// CA / CB (CAcc for ACC): false where the generator proved that operand's dest lanes finite -- clamp255 skipped, the
// same result (the lane-by-lane forms clamp regardless: also the same)
template <bool CA = true, bool CB = true>
[[gnu::always_inline]] inline V4 add_vv_r(const std::uint32_t* a, const std::uint32_t* b, unsigned mask) {
    B3FP_VUFAST4_R((detail::addsub_r<false, CB, CA>(detail::load(a), detail::load(b), mask)), (lanes_r::add_vv(a, b, mask)));
}
template <bool CA = true, bool CB = true>
[[gnu::always_inline]] inline V4 add_vs_r(const std::uint32_t* a, std::uint32_t s, unsigned mask) {
    B3FP_VUFAST4_R((detail::addsub_r<false, CB, CA>(detail::load(a), detail::splat(s), mask)), (lanes_r::add_vs(a, s, mask)));
}
template <bool CA = true, bool CB = true>
[[gnu::always_inline]] inline V4 sub_vv_r(const std::uint32_t* a, const std::uint32_t* b, unsigned mask) {
    B3FP_VUFAST4_R((detail::addsub_r<true, CB, CA>(detail::load(a), detail::load(b), mask)), (lanes_r::sub_vv(a, b, mask)));
}
template <bool CA = true, bool CB = true>
[[gnu::always_inline]] inline V4 sub_vs_r(const std::uint32_t* a, std::uint32_t s, unsigned mask) {
    B3FP_VUFAST4_R((detail::addsub_r<true, CB, CA>(detail::load(a), detail::splat(s), mask)), (lanes_r::sub_vs(a, s, mask)));
}
template <bool CA = true, bool CB = true>
[[gnu::always_inline]] inline V4 mul_vv_r(const std::uint32_t* a, const std::uint32_t* b, unsigned mask) {
    B3FP_VUFAST4_R((detail::mul_c<CA, CB>(detail::load(a), detail::load(b))), (lanes_r::mul_vv(a, b, mask)));
}
template <bool CA = true, bool CB = true>
[[gnu::always_inline]] inline V4 mul_vs_r(const std::uint32_t* a, std::uint32_t s, unsigned mask) {
    B3FP_VUFAST4_R((detail::mul_c<CA, CB>(detail::load(a), detail::splat(s))), (lanes_r::mul_vs(a, s, mask)));
}
template <bool CAcc = true, bool CA = true, bool CB = true>
[[gnu::always_inline]] inline V4 madd_vv_r(V4 acc, const std::uint32_t* a, const std::uint32_t* b, unsigned mask) {
    B3FP_VUFAST4_R((detail::addsub_r<false, false, CAcc>(acc, detail::mul_c<CA, CB>(detail::load(a), detail::load(b)), mask)), (lanes_r::madd_vv(acc, a, b, mask)));
}
template <bool CAcc = true, bool CA = true, bool CB = true>
[[gnu::always_inline]] inline V4 madd_vs_r(V4 acc, const std::uint32_t* a, std::uint32_t s, unsigned mask) {
    B3FP_VUFAST4_R((detail::addsub_r<false, false, CAcc>(acc, detail::mul_c<CA, CB>(detail::load(a), detail::splat(s)), mask)), (lanes_r::madd_vs(acc, a, s, mask)));
}
template <bool CAcc = true, bool CA = true, bool CB = true>
[[gnu::always_inline]] inline V4 msub_vv_r(V4 acc, const std::uint32_t* a, const std::uint32_t* b, unsigned mask) {
    B3FP_VUFAST4_R((detail::addsub_r<true, false, CAcc>(acc, detail::mul_c<CA, CB>(detail::load(a), detail::load(b)), mask)), (lanes_r::msub_vv(acc, a, b, mask)));
}
template <bool CAcc = true, bool CA = true, bool CB = true>
[[gnu::always_inline]] inline V4 msub_vs_r(V4 acc, const std::uint32_t* a, std::uint32_t s, unsigned mask) {
    B3FP_VUFAST4_R((detail::addsub_r<true, false, CAcc>(acc, detail::mul_c<CA, CB>(detail::load(a), detail::splat(s)), mask)), (lanes_r::msub_vs(acc, a, s, mask)));
}
#undef B3FP_VUFAST4_R
}  // namespace vufast4
}  // namespace b3fp

#endif
