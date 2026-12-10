// spu2thread: the mixer with its mixing on a thread of its own (src/audio/spu2_split.h) against the mixer on one
// thread (Spu2MixerImpl), on the busy random workload of test_spu2_mixer's fingerprint and variants of it: every answer
// the guest gets (run's IRQ samples, NAX / ENVX / VOLX / ENDX read-backs, core 0's wet-bus rings as B3ROUTE reads
// them, read transfers of any area) and every output frame must be the same, with the thread, in check mode, and
// through each trip of the control mode (a voice playing from an output ring or a reverb work area, PMON).
#include "test.h"

#include "../src/audio/spu2_mixer_impl.h"
#include "../src/audio/spu2_split.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

using b3audio::Spu2MixerImpl;
using b3audio::Spu2SplitMixer;
namespace sd = b3audio::sd;

bool presets() {
    if (b3audio::libsd_reverb_presets_loaded()) return true;
    const char* g = std::getenv("B3_GAME_DIR");
    const std::string p = std::string(g ? g : "data/game") + "/IOP/LIBSD.IRX";
    return b3audio::load_libsd_reverb_presets(p.c_str());
}
uint16_t entry(uint16_t p, int hw) { return static_cast<uint16_t>(p | sd::voice(hw)); }

struct Workload {
    bool pmon = false;          // a PMON pair, core 1 voices 16 -> 17 (trips the control mode at once)
    bool masks = true;          // core 0's wet bus switched between voice masks now and then (B3ROUTE's routing)
    uint64_t ring_voice = 0;    // > 0: at this sample a voice keyed on in core 1's voice output ring (a trip)
    uint64_t reverb_voice = 0;  // > 0: ... in core 0's reverb work area
    uint64_t end = 4 * 48000;
};

// Everything the mixer gives out, hashed (FNV-1a 64), and the whole output
struct Result {
    uint64_t hash = 0;
    std::vector<int16_t> out;
    std::string reason;   // the split mixer's trip ("" none)
};

template <class M>
Result run_workload(M& m, const Workload& w) {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](uint64_t v) { for (int k = 0; k < 8; ++k) { h ^= (v >> (8 * k)) & 0xFF; h *= 1099511628211ull; } };
    uint32_t r = 12345;
    auto rnd = [&]() { r = r * 1664525u + 1013904223u; return r >> 8; };
    Result res;
    auto drain = [&]() {
        std::vector<int16_t> b(2 * 4096);
        for (size_t n; (n = m.read_output(b.data(), 4096)) > 0;) res.out.insert(res.out.end(), b.begin(), b.begin() + 2 * n);
    };
    // libsd's graph
    for (uint16_t c = 0; c < 2; ++c) {
        for (uint16_t s : {sd::S_VMIXL, sd::S_VMIXEL, sd::S_VMIXR, sd::S_VMIXER}) m.set_switch(0, static_cast<uint16_t>(s | c), 0xFFFFFF);
        m.set_param(0, static_cast<uint16_t>(sd::P_MMIX | c), c ? 0x0FFC : 0x0FF0);
        m.set_param(0, static_cast<uint16_t>(sd::P_MVOLL | c), 0x3FFF);
        m.set_param(0, static_cast<uint16_t>(sd::P_MVOLR | c), 0x3FFF);
        m.set_param(0, static_cast<uint16_t>(sd::P_BVOLL | c), 0x7FFF);
        m.set_param(0, static_cast<uint16_t>(sd::P_BVOLR | c), 0x7FFF);
    }
    m.set_param(0, sd::P_AVOLL | 1, 0x7FFF);
    m.set_param(0, sd::P_AVOLR | 1, 0x7FFF);
    std::vector<uint8_t> data(0x10000);
    for (std::size_t b = 0; b < data.size(); b += 16) {
        const uint32_t lo = rnd() % 12;
        data[b] = static_cast<uint8_t>(lo | (rnd() % 5) << 4);
        const uint32_t f = rnd() % 16;
        data[b + 1] = static_cast<uint8_t>(f == 0 ? 3 : f == 1 ? 1 : f == 2 ? 4 : 0);
        for (int k = 2; k < 16; ++k) data[b + k] = static_cast<uint8_t>(rnd());
    }
    m.voice_trans(0, 1, 0x10000, data.data(), static_cast<uint32_t>(data.size()));
    for (int c = 0; c < 2; ++c) {
        m.set_addr(0, static_cast<uint16_t>(sd::A_EEA | c), c ? 0x1FFFFF : 0x0FFFFF);
        b3audio::Spu2EffectAttr a;
        a.core = c;
        a.mode = c ? 5 : 2;
        a.depth_l = 0x3000;
        a.depth_r = 0x2800;
        m.set_effect_attr(0, c, a);
        m.set_core_attr(0, static_cast<uint16_t>(sd::C_EFFECT_ENABLE | c), 1);
        m.set_param(0, static_cast<uint16_t>(sd::P_EVOLL | c), 0x3000);
        m.set_param(0, static_cast<uint16_t>(sd::P_EVOLR | c), 0x2800);
    }
    // the variants' own voices: core 1's 16-23 (hw 40-47), which the random key-ons below never take
    auto own = [&](uint64_t t, int hw, uint32_t ssa, uint16_t pitch) {
        m.set_addr(t, entry(sd::VA_SSA, hw), ssa);
        m.set_param(t, entry(sd::VP_PITCH, hw), pitch);
        m.set_param(t, entry(sd::VP_ADSR1, hw), 0x00FF);
        m.set_param(t, entry(sd::VP_ADSR2, hw), 0x1FC0);   // (sustain held)
        m.set_param(t, entry(sd::VP_VOLL, hw), 0x3FFF);
        m.set_param(t, entry(sd::VP_VOLR, hw), 0x3FFF);
        m.set_switch(t, sd::S_KON | 1, 1u << (hw - 24));
    };
    if (w.pmon) {
        own(0, 40, 0x10000, 0x0800);
        own(0, 41, 0x10400, 0x1000);
        m.set_switch(0, sd::S_PMON | 1, 1u << 17);
    }
    m.set_switch(0, sd::S_NON | 0, 1u << 9);    // core 0 voice 9 noise (a wet-bus voice: its samples observable)
    m.set_switch(0, sd::S_NON | 1, 1u << 7);
    m.set_core_attr(0, sd::C_NOISE_CLK | 0, 0x0B);
    m.set_core_attr(0, sd::C_NOISE_CLK | 1, 0x15);
    m.set_core_attr(0, sd::C_IRQ_ENABLE | 1, 1);   // core 1's IRQA on core 0's wet-bus ring, as B3ROUTE's clock
    uint32_t irqa1 = 0x2800;
    m.set_addr(0, sd::A_IRQA | 1, irqa1);
    uint64_t next_key = 0, next_read = 0, next_irq = 0, next_mask = 0, next_xfer = 7000;
    bool ring_done = false, reverb_done = false;
    uint32_t c = 0;
    while (m.time() < w.end) {
        const uint64_t t = m.time();
        if (t >= next_key) {
            for (int n = 0; n < 4; ++n) {
                const int hw = static_cast<int>(rnd() % 40);
                const uint32_t ssa = 0x10000 + (rnd() % 0x1000) * 16;
                const auto vol = static_cast<uint16_t>(rnd() % 0x3FFF);
                const auto adsr2 = static_cast<uint16_t>(rnd());
                const auto adsr1 = static_cast<uint16_t>(rnd());
                const auto pitch = static_cast<uint16_t>(0x400 + rnd() % 0x3000);
                m.set_addr(t, entry(sd::VA_SSA, hw), ssa);
                m.set_param(t, entry(sd::VP_PITCH, hw), pitch);
                m.set_param(t, entry(sd::VP_ADSR1, hw), adsr1);
                m.set_param(t, entry(sd::VP_ADSR2, hw), adsr2);
                m.set_param(t, entry(sd::VP_VOLL, hw), vol);
                m.set_param(t, entry(sd::VP_VOLR, hw), vol);
                m.set_switch(t, static_cast<uint16_t>(sd::S_KON | (hw >= 24)), 1u << (hw % 24));
                if (rnd() % 3 == 0) m.set_param(t, entry(sd::VP_VOLL, hw), static_cast<uint16_t>(0x8000 | (rnd() % 0x7F)));
            }
            const int off = static_cast<int>(rnd() % 40);
            m.set_switch(t, static_cast<uint16_t>(sd::S_KOFF | (off >= 24)), 1u << (off % 24));
            next_key = t + 2000 + rnd() % 6000;
        }
        if (w.masks && t >= next_mask) {   // B3ROUTE's routing: a voice mask to core 0's wet bus, the rest dry
            const uint32_t mask = rnd() & 0xFFFFFF & (rnd() | rnd());
            m.set_switch(t, sd::S_VMIXL | 0, ~mask & 0xFFFFFF);
            m.set_switch(t, sd::S_VMIXR | 0, ~mask & 0xFFFFFF);
            m.set_switch(t, sd::S_VMIXEL | 0, mask);
            m.set_switch(t, sd::S_VMIXER | 0, mask);
            next_mask = t + 1500 + rnd() % 4000;
        }
        if (w.ring_voice && !ring_done && t >= w.ring_voice) {   // a voice in core 1's voice 1 output ring (0x1800)
            own(t, 46, 0x1800, 0x1000);
            ring_done = true;
        }
        if (w.reverb_voice && !reverb_done && t >= w.reverb_voice) {   // a voice in core 0's reverb work area (it ends at 0x0FFFFF)
            own(t, 47, 0x0FFFF0, 0x1000);   // (the work area's last block, whatever the preset's size)
            reverb_done = true;
        }
        if (t >= next_irq) {
            m.set_addr(t, sd::A_IRQA | 0, 0x10000 + (rnd() % 0x1000) * 16);
            m.set_core_attr(t, sd::C_IRQ_ENABLE | 0, 0);
            m.set_core_attr(t, sd::C_IRQ_ENABLE | 0, 1);
            next_irq = t + 5000 + rnd() % 5000;
        }
        if (t >= next_xfer) {   // a read transfer of any area (RWA op 6): the output rings, the reverb area, voice data
            const uint8_t* ram = m.sound_ram_exact();
            uint64_t x = 0;
            for (uint32_t a = 0; a < 0x200000; a += 1) x = x * 31 + ram[a];
            mix(x);
            next_xfer = t + 9000 + rnd() % 9000;
        }
        const uint64_t to = std::min({next_key, next_read, next_irq, next_mask, next_xfer, w.end});
        const uint64_t ti = m.run(std::max(to, t + 1), &c);
        if (c) {
            mix(0x1000000 | ti);
            mix(c);
            if (c & 2) {   // B3ROUTE's phase: core 0's wet bus read, the IRQ moved on
                const uint8_t* ram = m.sound_ram();
                for (uint32_t a = 0x2800; a < 0x3000; a += 8) {
                    uint64_t v = 0;
                    std::memcpy(&v, ram + a, 8);
                    mix(v);
                }
                irqa1 = irqa1 == 0x2800 ? 0x2A00 : 0x2800;
                m.set_core_attr(ti, sd::C_IRQ_ENABLE | 1, 0);
                m.set_addr(ti, sd::A_IRQA | 1, irqa1);
                m.set_core_attr(ti, sd::C_IRQ_ENABLE | 1, 1);
            }
        }
        if (m.time() >= next_read) {
            for (int hw = 0; hw < 48; ++hw) {
                mix(m.get_addr(m.time(), entry(sd::VA_NAX, hw)));
                mix(m.get_param(m.time(), entry(sd::VP_ENVX, hw)));
                mix(m.get_param(m.time(), entry(sd::VP_VOLXL, hw)));
            }
            mix(m.get_switch(m.time(), sd::S_ENDX | 0));
            mix(m.get_switch(m.time(), sd::S_ENDX | 1));
            next_read = m.time() + 997;
            drain();   // (as the host reads, now and then)
        }
    }
    m.set_output_current(true);   // (the lag's last VBlank too)
    drain();
    res.hash = h;
    return res;
}

Result inline_result(const Workload& w) {
    Spu2MixerImpl m(1u << 20);
    return run_workload(m, w);
}
Result split_result(const Workload& w, Spu2SplitMixer::Kind kind, bool lag = false) {
    Spu2SplitMixer m(kind, 1u << 20);
    m.set_lag(lag);
    Result r = run_workload(m, w);
    r.reason = m.trip_reason();
    return r;
}

void same(const char* what, const Workload& w, bool expect_trip) {
    const Result a = inline_result(w);
    if (w.pmon || w.ring_voice || w.reverb_voice) {   // (the variant shows in what the guest and the host get)
        const Result base = inline_result(Workload{});
        CHECK(a.hash != base.hash && a.out != base.out);
    }
    for (auto kind : {Spu2SplitMixer::Kind::Thread, Spu2SplitMixer::Kind::Check}) {
        const Result b = split_result(w, kind);
        const bool tripped = !b.reason.empty();
        std::printf("  %s, %s: hash %016llx / %016llx, %zu / %zu frames%s%s\n", what, kind == Spu2SplitMixer::Kind::Thread ? "thread" : "check",
                    static_cast<unsigned long long>(a.hash), static_cast<unsigned long long>(b.hash), a.out.size() / 2, b.out.size() / 2,
                    tripped ? ", tripped: " : "", b.reason.c_str());
        CHECK(a.hash == b.hash);
        CHECK(a.out == b.out);
        CHECK(a.out.size() >= 2 * (w.end - 2));
        CHECK(tripped == expect_trip);
    }
}

TEST(split_equals_inline) {
    const bool rev = presets();
    std::printf("  (%s)\n", rev ? "with libsd's reverb presets" : "without them: the reverb's address walk alone");
    Workload w;
    same("busy workload, masks switched", w, false);
    w.masks = false;   // libsd's graph: every core 0 voice on the wet bus
    same("busy workload, every voice wet", w, false);
}

TEST(split_trips_take_the_full_mixer_over) {
    presets();
    Workload w;
    w.pmon = true;
    same("PMON", w, true);
    w = Workload{};
    w.ring_voice = 70000;
    same("a voice in an output ring", w, true);
    w = Workload{};
    w.reverb_voice = 90000;
    same("a voice in a reverb work area", w, true);
}

TEST(split_with_the_output_lag) {   // the frames a VBlank late (each read: up to the previous read's time), the same frames
    presets();
    Workload w;
    const Result a = inline_result(w);
    const Result b = split_result(w, Spu2SplitMixer::Kind::Thread, true);
    std::printf("  lag: hash %016llx / %016llx, %zu / %zu frames\n", static_cast<unsigned long long>(a.hash), static_cast<unsigned long long>(b.hash),
                a.out.size() / 2, b.out.size() / 2);
    CHECK(a.hash == b.hash && a.out == b.out);
    w.ring_voice = 70000;   // through a trip and back
    const Result c = inline_result(w), d = split_result(w, Spu2SplitMixer::Kind::Thread, true);
    CHECK(c.hash == d.hash && c.out == d.out && !d.reason.empty());
    // a read gives the frames up to the previous read; a current one all of them
    Spu2SplitMixer m(Spu2SplitMixer::Kind::Thread, 1u << 16);
    m.set_lag(true);
    uint32_t irq = 0;
    std::vector<int16_t> x(2 * 4096);
    m.run(800, &irq);
    CHECK(m.read_output(x.data(), 4096) == 0);
    m.run(1600, &irq);
    CHECK(m.read_output(x.data(), 4096) == 800 && m.read_output(x.data(), 4096) == 0);
    m.run(2400, &irq);
    m.set_output_current(true);
    CHECK(m.read_output(x.data(), 4096) == 1600);
}

TEST(split_short_and_idle) {   // nothing happening, and a time that ends mid-batch
    Workload w;
    w.end = 1000;
    same("short", w, false);
    Spu2MixerImpl a(1u << 16);
    Spu2SplitMixer b(Spu2SplitMixer::Kind::Thread, 1u << 16);
    b.set_output_current(true);   // (no lag: all of it at once)
    uint32_t c = 0;
    CHECK(a.run(48000, &c) == 48000 && b.run(48000, &c) == 48000);
    std::vector<int16_t> x(2 * 50000), y(2 * 50000);
    CHECK(a.read_output(x.data(), 50000) == 48000 && b.read_output(y.data(), 50000) == 48000 && x == y);
    CHECK(b.split() && b.batches() > 0);
}

}  // namespace

TEST_MAIN("spu2_split (the SPU2 mixer's mixing thread against the mixer on one thread)")
