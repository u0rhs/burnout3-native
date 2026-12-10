// vu0_replay -- re-run captured VU0 launches (vu0cap, 1.4.1; src/native/vu0_capture.h) on this build's generated
// programs and compare each result with the record's: registers, flags (STATUS's checked bits), data memory, TPC.
// The exact check of the generated programs on a platform where native_play's B3_VU0_AOT=check cannot run: aarch64 under
// qemu-aarch64 (tools/mac/cross_check.sh), a Mac, or a changed generator / float path on x86.
//   B3_VU0_CAPTURE=build/vu0.cap B3_VU0_AOT=check <native_play run>      (a dev build, VU0_INTERP=1: the interpreter's results)
//   build/vu0_replay build/vu0.cap                                          (B3_VU0_FLOAT=ref: the generated programs on ref)
// The capture holds the game's VU0 data (game-derived: keep it under build/, never commit it); the replay prints counts
// and field names only. Exit 0: every record replayed, none differ.
#include "vu0_capture.h"

#include "b3host/fenv.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <string>

// the generated programs' runaway guards call b3host::fatal; this tool links no host library
[[noreturn]] void b3host::fatal(const std::string& m) {
    std::fprintf(stderr, "vu0_replay: %s\n", m.c_str());
    std::exit(1);
}

namespace {

using namespace b3native;

const char* float_path() {
    if (!b3fp::vufast::kHw) return "ref (B3_VU0_FLOAT=ref)";
#if defined(B3FP_VUFAST4_SIMD) && defined(__aarch64__)
    return "hw, four-lane NEON";
#elif defined(B3FP_VUFAST4_SIMD)
    return "hw, four-lane SSE2";
#else
    return "hw, lane by lane";
#endif
}

// as Vu0Unit's run_generated: the environment set here, the program entered through the image's pointer
[[gnu::noinline]] bool run(const vu0aot::Image& img, vu0aot::Core& c, std::uint32_t* data, std::uint32_t entry, bool safe = false) {
    [[maybe_unused]] std::optional<b3host::Ps2FloatEnv> fenv;
#if defined(B3HOST_HAVE_PS2_FLOAT_ENV)
    if (b3fp::vufast::kHw) fenv.emplace();
#endif
    return (safe ? img.run_safe : img.run)(c, data, entry);
}

// vu0fast: the safe form (every clamp, as run takes for an entry retail never uses) on the record
std::string safe_difference(const vu0aot::Image& img, const vu0cap::Record& rec) {
    vu0aot::Core c{};
    vu0cap::from_regs(rec.pre, c);
    alignas(16) std::uint32_t d[256 * 4];
    std::memcpy(d, rec.pre_data, sizeof d);
    if (!run(img, c, d, rec.entry & 511u, true)) return "refused";
    return vu0cap::first_difference(rec.post, rec.post_data, c, d);
}

// vu0fast: VU0_REPLAY_STRESS=<n>: n variants of each record with exponent-255 values (PS2 numbers beyond IEEE's range,
// which clamp255 turns into Fmax) poured into random VF / ACC lanes and data words (their low 16 bits kept: an ILW count
// unchanged), run by the fast form (run, a retail entry) and the safe one from the same state: the results must be the
// same. A clamp the fast form skipped on a lane that was not provably finite gives an Inf / NaN lane there instead.
std::uint32_t g_rng = 0x2545F491u;
std::uint32_t rnd() { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5; return g_rng; }
std::uint32_t poison(std::uint32_t w) { return (rnd() & 3) == 0 ? (w | 0x7F800000u) : w; }
std::string stress_difference(const vu0aot::Image& img, const vu0cap::Record& rec) {
    vu0aot::Core a{};
    vu0cap::from_regs(rec.pre, a);
    alignas(16) std::uint32_t da[256 * 4];
    std::memcpy(da, rec.pre_data, sizeof da);
    for (unsigned r = 1; r < 32; ++r)
        for (unsigned l = 0; l < 4; ++l) a.vf[r][l] = poison(a.vf[r][l]);
    for (unsigned l = 0; l < 4; ++l) a.acc[l] = poison(a.acc[l]);
    for (unsigned k = 0; k < 256 * 4; ++k) da[k] = poison(da[k]);
    vu0aot::Core b = a;
    alignas(16) std::uint32_t db[256 * 4];
    std::memcpy(db, da, sizeof db);
    const bool ra = run(img, a, da, rec.entry & 511u), rb = run(img, b, db, rec.entry & 511u, true);
    if (ra != rb) return "refused by one form";
    vu0cap::Regs want;
    vu0cap::to_regs(b, want);
    return vu0cap::first_difference(want, db, a, da);
}

struct Count { std::uint64_t n = 0, bad = 0, mask_bad = 0, safe_bad = 0, stress = 0, stress_bad = 0; };

// vu0fast: the launch again with every register outside its entry's in-mask poisoned, then the EE's view as
// Vu0Unit's masked copy leaves it (the out-mask's registers from the core, the rest as before the launch): it must be
// the record's "after". A register the program names without its mask saying so reads poison (or keeps it) and differs.
std::string masked_difference(const vu0aot::Image& img, const vu0cap::Record& rec) {
    const vu0aot::RegMask& m = img.masks[rec.entry & 511u];
    vu0aot::Core p{};
    vu0cap::from_regs(rec.pre, p);
    for (unsigned r = 1; r < 32; ++r)
        if (!((m.vf_in >> r) & 1))
            for (unsigned l = 0; l < 4; ++l) p.vf[r][l] = 0x7F7FDEADu ^ (r << 8) ^ l;
    for (unsigned r = 1; r < 16; ++r)
        if (!((m.vi_in >> r) & 1)) p.vi[r] = static_cast<std::uint16_t>(0xBEE0u ^ r);
    alignas(16) std::uint32_t d[256 * 4];
    std::memcpy(d, rec.pre_data, sizeof d);
    if (!run(img, p, d, rec.entry & 511u)) return "refused";
    for (unsigned r = 1; r < 32; ++r)
        if (!((m.vf_out >> r) & 1)) std::memcpy(p.vf[r], rec.pre.vf[r], 16);
    for (unsigned r = 1; r < 16; ++r)
        if (!((m.vi_out >> r) & 1)) p.vi[r] = rec.pre.vi[r];
    return vu0cap::first_difference(rec.post, rec.post_data, p, d);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: vu0_replay <capture file (B3_VU0_CAPTURE)>\n");
        return 2;
    }
    std::FILE* f = std::fopen(argv[1], "rb");
    char magic[sizeof vu0cap::kMagic];
    if (!f || std::fread(magic, sizeof magic, 1, f) != 1 || std::memcmp(magic, vu0cap::kMagic, sizeof magic) != 0) {
        std::fprintf(stderr, "vu0_replay: %s: not a VU0 capture (B3_VU0_CAPTURE, %.8s)\n", argv[1], vu0cap::kMagic);
        return 2;
    }
    unsigned n_images = 0;
    const vu0aot::Image* images = vu0aot::images(&n_images);
    std::map<std::string, const vu0aot::Image*> by_name;
    for (unsigned k = 0; k < n_images; ++k) by_name[images[k].name] = &images[k];

    auto rec = std::make_unique<vu0cap::Record>();
    const char* se = std::getenv("VU0_REPLAY_STRESS");
    const int stress = se ? std::atoi(se) : 0;
    std::map<std::string, Count> per_image;
    std::uint64_t total = 0, bad = 0, unknown = 0, refused = 0;
    alignas(16) std::uint32_t data[256 * 4];
    bool trailing = false;   // the file ends part-way through a record (a capture cut short: the run killed, a full disk)
    for (;;) {
        const std::size_t got = std::fread(rec.get(), 1, sizeof *rec, f);
        if (got != sizeof *rec) {
            trailing = got != 0 || std::ferror(f);
            break;
        }
        ++total;
        rec->image[sizeof rec->image - 1] = 0;
        const auto it = by_name.find(rec->image);
        if (it == by_name.end()) { ++unknown; continue; }
        Count& k = per_image[rec->image];
        ++k.n;
        vu0aot::Core c{};
        vu0cap::from_regs(rec->pre, c);
        std::memcpy(data, rec->pre_data, sizeof data);
        if (!run(*it->second, c, data, rec->entry & 511u)) { ++refused; ++k.bad; ++bad; continue; }
        const std::string d = vu0cap::first_difference(rec->post, rec->post_data, c, data);
        if (!d.empty()) {
            ++k.bad;
            if (++bad <= 10) std::printf("vu0_replay: record %llu: image %s entry %u: differs first in %s\n",
                                         static_cast<unsigned long long>(total), rec->image, rec->entry & 511u, d.c_str());
        } else if (const std::string sd = safe_difference(*it->second, *rec); !sd.empty()) {
            ++k.bad;
            ++k.safe_bad;
            if (++bad <= 10) std::printf("vu0_replay: record %llu: image %s entry %u: the safe form differs first in %s\n",
                                         static_cast<unsigned long long>(total), rec->image, rec->entry & 511u, sd.c_str());
        } else if (const std::string md = masked_difference(*it->second, *rec); !md.empty()) {
            ++k.bad;
            ++k.mask_bad;
            if (++bad <= 10) std::printf("vu0_replay: record %llu: image %s entry %u: with the register masks differs first in %s\n",
                                         static_cast<unsigned long long>(total), rec->image, rec->entry & 511u, md.c_str());
        }
    }
    std::fclose(f);
    if (stress > 0) {   // (after the plain pass: the poisoned runs need the records again)
        std::FILE* g = std::fopen(argv[1], "rb");
        while (g && std::fread(magic, sizeof magic, 1, g) == 1 && std::fread(rec.get(), 1, sizeof *rec, g) == sizeof *rec) {
            std::fseek(g, -static_cast<long>(sizeof *rec), SEEK_CUR);
            break;
        }
        while (g && std::fread(rec.get(), 1, sizeof *rec, g) == sizeof *rec) {
            rec->image[sizeof rec->image - 1] = 0;
            const auto it = by_name.find(rec->image);
            if (it == by_name.end()) continue;
            Count& k = per_image[rec->image];
            for (int v = 0; v < stress; ++v) {
                ++k.stress;
                if (const std::string d = stress_difference(*it->second, *rec); !d.empty()) {
                    ++k.stress_bad;
                    ++bad;
                    if (k.stress_bad <= 5) std::printf("vu0_replay: stress: image %s entry %u: the fast and safe forms differ first in %s\n",
                                                       rec->image, rec->entry & 511u, d.c_str());
                }
            }
        }
        if (g) std::fclose(g);
    }
    for (const auto& [name, k] : per_image)
        std::printf("vu0_replay: image %s: %llu launches, %llu differ (%llu the safe form only, %llu with the register masks only); "
                    "stress: %llu poisoned runs, %llu fast / safe differ\n", name.c_str(),
                    static_cast<unsigned long long>(k.n), static_cast<unsigned long long>(k.bad),
                    static_cast<unsigned long long>(k.safe_bad), static_cast<unsigned long long>(k.mask_bad),
                    static_cast<unsigned long long>(k.stress), static_cast<unsigned long long>(k.stress_bad));
    std::printf("vu0_replay: %llu launches replayed (float %s): %llu differ, %llu refused, %llu of an image this build lacks%s\n",
                static_cast<unsigned long long>(total - unknown), float_path(), static_cast<unsigned long long>(bad),
                static_cast<unsigned long long>(refused), static_cast<unsigned long long>(unknown), trailing ? "; a truncated record or a read error at the end" : "");
    return (bad == 0 && unknown == 0 && total > 0 && !trailing) ? 0 : 1;
}
