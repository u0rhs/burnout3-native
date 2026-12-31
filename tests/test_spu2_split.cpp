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
#include <mutex>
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
    uint64_t enhanced_on = 0, enhanced_off = 0;   // soundc C6a: SOUND OUTPUT Enhanced from / to (the times taken: Result)
};

// Everything the mixer gives out, hashed (FNV-1a 64), and the whole output
struct Result {
    uint64_t hash = 0;
    std::vector<int16_t> out;
    std::string reason;   // the split mixer's trip ("" none)
    uint64_t on_at = 0, off_at = 0;   // soundc C6a: the samples the Enhanced switches took effect at
};

// sndthread: a read point taken by the thread's own push instead of a read (true: posted)
using PostFn = bool (*)(void* m, uint64_t read_no);
using SinkFn = void (*)(const int16_t* lr, size_t frames);   // (where the read frames go instead of the result)

template <class M>
Result run_workload(M& m, const Workload& w, PostFn post = nullptr, SinkFn sink = nullptr) {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](uint64_t v) { for (int k = 0; k < 8; ++k) { h ^= (v >> (8 * k)) & 0xFF; h *= 1099511628211ull; } };
    uint32_t r = 12345;
    auto rnd = [&]() { r = r * 1664525u + 1013904223u; return r >> 8; };
    Result res;
    uint64_t reads_ = 0;
    auto drain = [&]() {
        std::vector<int16_t> b(2 * 4096);
        for (size_t n; (n = m.read_output(b.data(), 4096)) > 0;) {
            if (sink) sink(b.data(), n);
            else res.out.insert(res.out.end(), b.begin(), b.begin() + 2 * n);
        }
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
    // Without LIBSD the work area is silent. Voice 47 still starts in its last block (the trip),
    // then reads this short ADPCM pulse. Seed the reference and the variant identically.
    if (!b3audio::libsd_reverb_presets_loaded()) {
        const uint8_t pulse[16] = {0x02, 0x01, 0x54, 0x76, 0x45, 0x23, 0x01};
        m.voice_trans(0, 1, 0x100000, pulse, sizeof(pulse));
    }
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
    bool enh_done_on = false, enh_done_off = false;
    while (m.time() < w.end) {
        const uint64_t t = m.time();
        if (w.enhanced_on && !enh_done_on && t >= w.enhanced_on) {   // soundc C6a
            m.set_enhanced(true);
            res.on_at = t;
            enh_done_on = true;
        }
        if (w.enhanced_off && !enh_done_off && t >= w.enhanced_off) {
            m.set_enhanced(false);
            res.off_at = t;
            enh_done_off = true;
        }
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
            if (!post || !post(&m, ++reads_)) drain();   // (as the host reads, now and then; sndthread: or the thread pushes)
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
    Spu2MixerImpl::set_lazy_default(0);   // (the per-sample control mode, B3_SOUND_MODEL=full; the lazy one: split_lazy_*)
    const bool rev = presets();
    std::printf("  (%s)\n", rev ? "with libsd's reverb presets" : "without them: the reverb's address walk alone");
    Workload w;
    same("busy workload, masks switched", w, false);
    w.masks = false;   // libsd's graph: every core 0 voice on the wet bus
    same("busy workload, every voice wet", w, false);
}

TEST(split_trips_take_the_full_mixer_over) {
    Spu2MixerImpl::set_lazy_default(0);   // (the per-sample control mode, B3_SOUND_MODEL=full; the lazy one: split_lazy_*)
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
    Spu2MixerImpl::set_lazy_default(0);   // (the per-sample control mode, B3_SOUND_MODEL=full; the lazy one: split_lazy_*)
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

// sndthread (audit §2.1): the thread delivering the frames itself (set_push, post_out at the read points; every fifth
// read point a waiting read as a VBlank that must be current; a trip and back) -- the same frames, in the same order,
// as the mixer on one thread
namespace direct {
std::mutex mu;
std::vector<int16_t> frames;   // what the device would get, in arrival order (the thread's pushes and the reads)
uint64_t pushed = 0, posts = 0;
void add(const int16_t* lr, size_t n) {
    std::lock_guard<std::mutex> l(mu);
    frames.insert(frames.end(), lr, lr + 2 * n);
}
bool post(void* pm, uint64_t read_no) {
    auto& m = *static_cast<Spu2SplitMixer*>(pm);
    if (read_no % 5 == 0 || !m.can_post()) return false;   // (every fifth: a VBlank that must be current)
    m.post_out(Spu2SplitMixer::Out{});
    ++posts;
    return true;
}
Result run(const Workload& w) {
    frames.clear();
    pushed = posts = 0;
    Result r;
    {
        Spu2SplitMixer m(Spu2SplitMixer::Kind::Thread, 1u << 20);
        m.set_push([](int16_t* lr, size_t n, uint64_t, const Spu2SplitMixer::Out&) {
            add(lr, n);
            std::lock_guard<std::mutex> l(mu);
            pushed += n;
        });
        r = run_workload(m, w, &post, &add);
        r.reason = m.trip_reason();
    }
    std::lock_guard<std::mutex> l(mu);
    r.out = frames;
    return r;
}
}  // namespace direct

TEST(split_thread_pushes_the_frames) {
    Spu2MixerImpl::set_lazy_default(0);   // (the per-sample control mode, B3_SOUND_MODEL=full; the lazy one: split_lazy_*)
    presets();
    for (const bool trip : {false, true}) {
        Workload w;
        if (trip) w.ring_voice = 70000;   // (a trip and back: the waiting reads while inline)
        const Result a = inline_result(w);
        const Result b = direct::run(w);
        std::printf("  thread pushes%s: hash %016llx / %016llx, %zu / %zu frames (%llu pushed by the thread, %llu posts)\n", trip ? " (a trip)" : "",
                    static_cast<unsigned long long>(a.hash), static_cast<unsigned long long>(b.hash), b.out.size() / 2, a.out.size() / 2,
                    static_cast<unsigned long long>(direct::pushed), static_cast<unsigned long long>(direct::posts));
        CHECK(a.hash == b.hash);
        CHECK(a.out == b.out);
        CHECK(direct::pushed > 0 && direct::posts > 0);
        if (trip) CHECK(!b.reason.empty());
    }
}

TEST(split_short_and_idle) {   // nothing happening, and a time that ends mid-batch
    Spu2MixerImpl::set_lazy_default(0);   // (the per-sample control mode, B3_SOUND_MODEL=full; the lazy one: split_lazy_*)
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

// soundc C6a: SOUND OUTPUT Enhanced switched on and off: what the guest gets the same as the exact mixer's (it is the
// played frames' alone); the frames before the switch on and after the switch off the exact ones, those between different
TEST(split_enhanced_output) {
    presets();
    for (int lazy : {0, 1}) {
        Spu2MixerImpl::set_lazy_default(lazy);
        Workload w;
        w.enhanced_on = 60000;
        w.enhanced_off = 150000;
        const Result a = inline_result(Workload{});
        for (auto kind : {Spu2SplitMixer::Kind::Thread, Spu2SplitMixer::Kind::Check}) {
            const Result b = split_result(w, kind);
            const size_t on = 2 * b.on_at, off = 2 * b.off_at;
            const bool before = b.out.size() == a.out.size() && std::equal(a.out.begin(), a.out.begin() + std::ptrdiff_t(on), b.out.begin());
            const bool after = before && std::equal(a.out.begin() + std::ptrdiff_t(off), a.out.end(), b.out.begin() + std::ptrdiff_t(off));
            size_t differ = 0;
            for (size_t k = on; before && k < off; ++k) differ += a.out[k] != b.out[k];
            std::printf("  Enhanced %llu..%llu (%s, %s): guest %s, frames before %s, after %s, %zu of %zu samples between differ\n",
                        (unsigned long long)b.on_at, (unsigned long long)b.off_at, kind == Spu2SplitMixer::Kind::Thread ? "thread" : "check",
                        lazy ? "lazy" : "per sample", a.hash == b.hash ? "same" : "DIFFERS", before ? "same" : "DIFFER", after ? "same" : "DIFFER",
                        differ, off - on);
            CHECK(a.hash == b.hash && before && after);
            CHECK(b.on_at >= w.enhanced_on && b.off_at >= w.enhanced_off && differ > (off - on) / 4);
        }
    }
    Spu2MixerImpl::set_lazy_default(-1);
}

// soundc (the exit drain): the frames the lag held back at the last read, up to that read's point -- not the samples the
// IOP rendered after it (no VBlank's, as with the mixer on one thread) -- and nothing more after them
TEST(split_drain_at_exit) {
    Spu2SplitMixer m(Spu2SplitMixer::Kind::Thread, 1u << 16);
    m.set_lag(true);
    uint32_t irq = 0;
    std::vector<int16_t> x(2 * 4096);
    m.run(800, &irq);
    CHECK(m.read_output(x.data(), 4096) == 0);
    m.run(1600, &irq);
    CHECK(m.read_output(x.data(), 4096) == 800 && m.read_output(x.data(), 4096) == 0);
    m.run(2000, &irq);   // (after the last VBlank's read)
    CHECK(m.drain_at_exit(x.data(), 4096) == 800);
    CHECK(m.drain_at_exit(x.data(), 4096) == 0);
    Spu2SplitMixer c(Spu2SplitMixer::Kind::Check, 1u << 16);   // (no lag: nothing held back)
    c.run(1600, &irq);
    CHECK(c.read_output(x.data(), 4096) == 1600 && c.drain_at_exit(x.data(), 4096) == 0);
}

// soundc (batch C, step C3): the same with the control mode evaluated lazily (src/audio/spu2_lazy.cpp): the random
// workload's voice-fetch IRQs, random envelopes and sweeps, noise and wet-bus masks, and each trip -- equal to the mixer
// on one thread, the thread's output and check mode's state comparison at every run() included
TEST(split_lazy_equals_inline) {
    const bool rev = presets();
    std::printf("  (lazy control mode; %s)\n", rev ? "with libsd's reverb presets" : "without them");
    Spu2MixerImpl::set_lazy_default(1);
    Workload w;
    same("lazy: busy workload, masks switched", w, false);
    w.masks = false;
    same("lazy: busy workload, every voice wet", w, false);
    w = Workload{};
    w.pmon = true;
    same("lazy: PMON", w, true);
    w = Workload{};
    w.ring_voice = 70000;
    same("lazy: a voice in an output ring", w, true);
    w = Workload{};
    w.reverb_voice = 90000;
    same("lazy: a voice in a reverb work area", w, true);
    w = Workload{};
    w.end = 1000;
    same("lazy: short", w, false);
    const Result a = inline_result(Workload{});
    const Result b = direct::run(Workload{});
    CHECK(a.hash == b.hash && a.out == b.out);
    Spu2MixerImpl::set_lazy_default(-1);
}

}  // namespace

TEST_MAIN("spu2_split (the SPU2 mixer's mixing thread against the mixer on one thread)")
