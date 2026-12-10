// spu2thread: the mixer with its mixing on a thread of its own (spu2_split.h)
#include "spu2_split.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(__linux__)
#include <sched.h>
#endif

namespace b3audio {

Spu2SplitMixer::Spu2SplitMixer(Kind kind, size_t output_frames)
    : kind_(kind), ctl_(1), full_(std::make_unique<Spu2MixerImpl>(output_frames)) {
    ctl_.set_mode(Spu2MixerImpl::Mode::Control);
    cur_.ops.reserve(1024);
    if (kind_ == Kind::Thread) th_ = std::thread([this] { worker(); });
    lag_ = kind_ == Kind::Thread;   // (the decision, 2026-12-10: the host's frames one VBlank later)
}

Spu2SplitMixer::~Spu2SplitMixer() {
    if (trips_ > 0 && kind_ == Kind::Thread && ctl_.time() > 0)
        std::fprintf(stderr, "spu2: the mixing thread: %llu trips, %.1f %% of the samples mixed on the game thread\n",
                     static_cast<unsigned long long>(trips_), 100.0 * double(inline_samples()) / double(ctl_.time()));
    if (kind_ == Kind::Thread && std::getenv("B3_SPU2_STATS"))
        std::fprintf(stderr, "spu2: the mixing thread: %llu batches, %llu waits for it, %.1f us each on average; busy %.2f s, %.2f us per 800 samples\n",
                     static_cast<unsigned long long>(batches_), static_cast<unsigned long long>(waits_), waits_ ? wait_ns_ / 1000.0 / waits_ : 0.0,
                     busy_ns_ / 1e9, ctl_.time() ? busy_ns_ / 1000.0 / (double(ctl_.time()) / 800.0) : 0.0);
    if (th_.joinable()) {
        {
            std::lock_guard<std::mutex> l(m_);
            stop_ = true;
        }
        cv_work_.notify_one();
        th_.join();
    }
}

// ---- the log ----

void Spu2SplitMixer::flush() {
    if (inline_ || cur_.ops.empty()) return;
    for (const Entry& e : cur_.ops) logged_t_ = std::max(logged_t_, e.t);
    ++posted_;
    ++batches_;
    if (kind_ == Kind::Check) {   // replayed at once, on this thread
        replay(cur_);
        cur_.ops.clear();
        cur_.bytes.clear();
        done_ = posted_;
        return;
    }
    posted_at_ = ctl_.time();
    bool wake = false;
    {
        std::lock_guard<std::mutex> l(m_);
        queue_.push_back(std::move(cur_));
        wake = sleeping_;
    }
    if (wake) cv_work_.notify_one();   // (a busy thread finds it when it looks)
    cur_ = Batch{};
    cur_.ops.reserve(1024);
}

void Spu2SplitMixer::sync() {
    if (inline_) return;
    if (ctl_.time() > logged_t_ || !cur_.ops.empty()) {   // (nothing new since the last sync: no batch, no wait)
        Entry e{Op::Advance};
        e.t = ctl_.time();
        log(e);
        flush();
    }
    if (kind_ == Kind::Check) return;
    {
        std::lock_guard<std::mutex> l(m_);
        if (done_ == posted_) return;
    }
    ++waits_;
    const auto t0 = std::chrono::steady_clock::now();
    // a short wait first without sleeping (the thread is usually finishing a few hundred samples), then asleep
    for (int k = 0; k < kSpinYields; ++k) {
        std::this_thread::yield();
        std::lock_guard<std::mutex> l(m_);
        if (done_ == posted_) {
            wait_ns_ += static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());
            return;
        }
    }
    std::unique_lock<std::mutex> l(m_);
    cv_done_.wait(l, [this] { return done_ == posted_; });
    wait_ns_ += static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());
}

void Spu2SplitMixer::replay(Batch& b) {
    Spu2MixerImpl& m = *full_;
    for (const Entry& e : b.ops) {
        switch (e.op) {
        case Op::Param: m.set_param(e.t, e.entry, static_cast<uint16_t>(e.value)); break;
        case Op::Addr: m.set_addr(e.t, e.entry, e.value); break;
        case Op::Switch: m.set_switch(e.t, e.entry, e.value); break;
        case Op::CoreAttr: m.set_core_attr(e.t, e.entry, static_cast<uint16_t>(e.value)); break;
        case Op::Effect: m.set_effect_attr(e.t, e.core, e.fx); break;
        case Op::Trans: m.voice_trans(e.t, e.core, e.value, e.n ? b.bytes.data() + e.data : nullptr, e.n); break;
        case Op::Advance: m.render_to(e.t); break;
        case Op::HardClip: m.set_hard_clip(e.value != 0); break;
        }
    }
}

void Spu2SplitMixer::worker() {
    for (;;) {
        Batch b;
        {
            std::unique_lock<std::mutex> l(m_);
            sleeping_ = true;
            cv_work_.wait(l, [this] { return stop_ || !queue_.empty(); });
            sleeping_ = false;
            if (queue_.empty()) return;   // (stop, nothing left)
            b = std::move(queue_.front());
            queue_.pop_front();
        }
        const auto t0 = std::chrono::steady_clock::now();
        replay(b);
        int16_t buf[2 * 2048];
        std::vector<int16_t> out;
        for (size_t n; (n = full_->read_output(buf, 2048)) > 0;) out.insert(out.end(), buf, buf + 2 * n);
        const uint64_t ns = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());
        {
            std::lock_guard<std::mutex> l(m_);
            ++done_;
            done_t_ = full_->time();
            out_q_.insert(out_q_.end(), out.begin(), out.end());
            busy_ns_ += ns;
        }
        cv_done_.notify_one();
    }
}

void Spu2SplitMixer::promote() {
    sync();   // the full mixer at the control mixer's time: the sample that tripped included, the current call not
    if (th_.joinable()) {
        {
            std::lock_guard<std::mutex> l(m_);
            stop_ = true;
        }
        cv_work_.notify_one();
        th_.join();
    }
    reason_ = ctl_.trip_reason();
    ++trips_;
    if (std::getenv("B3_SPU2_STATS"))   // (each trip; the run's total is said at the end)
        std::fprintf(stderr, "spu2: the mixing thread's control mode cannot follow (%s; voice %d, block 0x%05X) at sample %llu: mixing on "
                     "the game thread until it can\n", reason_, ctl_.trip_voice(), ctl_.trip_block(), static_cast<unsigned long long>(ctl_.time()));
    ctl_.adopt(*full_);
    full_.reset();
    inline_ = true;
    inline_from_ = ctl_.time();
}

void Spu2SplitMixer::demote() {
    full_ = std::make_unique<Spu2MixerImpl>(ctl_);   // (the output drained: nothing of it to carry)
    ctl_.set_mode(Spu2MixerImpl::Mode::Control);
    inline_samples_ += ctl_.time() - inline_from_;
    inline_ = false;
    queue_.clear();
    posted_ = done_ = 0;
    posted_at_ = logged_t_ = ctl_.time();
    stop_ = sleeping_ = false;
    done_t_ = read_at_ = read_to_ = mark_ = ctl_.time();   // (every frame up to here delivered: delivered_ is the time)
    delivered_ = ctl_.time();
    if (kind_ == Kind::Thread) th_ = std::thread([this] { worker(); });
}

void Spu2SplitMixer::check(const char* where, bool with_ram) {
    if (kind_ != Kind::Check || inline_) return;
    sync();
    const std::string d = ctl_.compare_observable(*full_, with_ram);
    if (d.empty()) return;
    std::fprintf(stderr, "spu2 check (B3_SPU2_SPLIT=check): the control mixer differs from the full mixer at sample %llu (%s): %s\n",
                 static_cast<unsigned long long>(ctl_.time()), where, d.c_str());
    std::fflush(stderr);
    std::exit(3);
}

// ---- the calls: the control mixer's answer; logged for the full mixer ----

void Spu2SplitMixer::set_param(uint64_t t, uint16_t entry, uint16_t value) {
    call([&](Spu2MixerImpl& m) { m.set_param(t, entry, value); return 0; });
    Entry e{Op::Param};
    e.t = t;
    e.entry = entry;
    e.value = value;
    log(e);
}

void Spu2SplitMixer::set_addr(uint64_t t, uint16_t entry, uint32_t addr) {
    call([&](Spu2MixerImpl& m) { m.set_addr(t, entry, addr); return 0; });
    Entry e{Op::Addr};
    e.t = t;
    e.entry = entry;
    e.value = addr;
    log(e);
}

void Spu2SplitMixer::set_switch(uint64_t t, uint16_t entry, uint32_t value) {
    call([&](Spu2MixerImpl& m) { m.set_switch(t, entry, value); return 0; });
    Entry e{Op::Switch};
    e.t = t;
    e.entry = entry;
    e.value = value;
    log(e);
}

void Spu2SplitMixer::set_core_attr(uint64_t t, uint16_t entry, uint16_t value) {
    call([&](Spu2MixerImpl& m) { m.set_core_attr(t, entry, value); return 0; });
    Entry e{Op::CoreAttr};
    e.t = t;
    e.entry = entry;
    e.value = value;
    log(e);
}

void Spu2SplitMixer::set_effect_attr(uint64_t t, int core, const Spu2EffectAttr& a) {
    call([&](Spu2MixerImpl& m) { m.set_effect_attr(t, core, a); return 0; });
    Entry e{Op::Effect};
    e.t = t;
    e.core = static_cast<uint8_t>(core);
    e.fx = a;
    log(e);
}

void Spu2SplitMixer::voice_trans(uint64_t t, int channel, uint32_t spu_addr, const uint8_t* src, uint32_t n) {
    call([&](Spu2MixerImpl& m) { m.voice_trans(t, channel, spu_addr, src, n); return 0; });
    if (inline_) return;
    Entry e{Op::Trans};
    e.t = t;
    e.core = static_cast<uint8_t>(channel);
    e.value = spu_addr;
    e.n = n;
    e.data = static_cast<uint32_t>(cur_.bytes.size());
    if (src) cur_.bytes.insert(cur_.bytes.end(), src, src + n);
    else cur_.bytes.resize(cur_.bytes.size() + n, 0);   // (no source: zeros, as the mixer writes them)
    log(e);
}

uint16_t Spu2SplitMixer::get_param(uint64_t t, uint16_t entry) {
    return call([&](Spu2MixerImpl& m) { return m.get_param(t, entry); });
}
uint32_t Spu2SplitMixer::get_addr(uint64_t t, uint16_t entry) {
    return call([&](Spu2MixerImpl& m) { return m.get_addr(t, entry); });
}
uint32_t Spu2SplitMixer::get_switch(uint64_t t, uint16_t entry) {
    return call([&](Spu2MixerImpl& m) { return m.get_switch(t, entry); });
}

uint64_t Spu2SplitMixer::run(uint64_t t, uint32_t* irq_cores) {
    uint64_t r = ctl_.run(t, irq_cores);
    if (ctl_.tripped()) {
        promote();   // (an IRQ in the sample that tripped stays this call's answer; else the rest of the run, full)
        if (*irq_cores == 0) r = ctl_.run(t, irq_cores);
    }
    if (inline_) return r;
    Entry e{Op::Advance};
    e.t = r;
    log(e);
    // a batch per ~256 samples (one wake each): the thread starts on a VBlank's samples while the game is still in it
    if (kind_ == Kind::Check || r >= posted_at_ + kBatchSamples) flush();
    check("run", false);   // (sound RAM at each output read: a VBlank)
    return r;
}

const uint8_t* Spu2SplitMixer::sound_ram_exact() {
    if (inline_) return ctl_.sound_ram();
    sync();
    return full_->sound_ram();
}

size_t Spu2SplitMixer::take(int16_t* lr, size_t max_frames) {
    std::lock_guard<std::mutex> l(m_);
    const size_t n = static_cast<size_t>(std::min<uint64_t>({max_frames, out_q_.size() / 2, read_to_ - std::min(read_to_, delivered_)}));
    std::copy(out_q_.begin(), out_q_.begin() + std::ptrdiff_t(2 * n), lr);
    out_q_.erase(out_q_.begin(), out_q_.begin() + std::ptrdiff_t(2 * n));
    delivered_ += n;
    return n;
}

size_t Spu2SplitMixer::read_output(int16_t* lr, size_t max_frames) {
    if (inline_) {
        read_to_ = ~uint64_t{0};   // (the thread's frames left from before the trip first, all of them)
        if (const size_t n = take(lr, max_frames)) return n;
        const size_t n = ctl_.read_output(lr, max_frames);
        if (n == 0 && ctl_.control_can_follow()) demote();   // (between VBlanks' reads: the output all read)
        return n;
    }
    if (kind_ == Kind::Check) {
        sync();
        check("the output read", true);
        return full_->read_output(lr, max_frames);
    }
    if (ctl_.time() != read_at_) {   // a new VBlank's read: the frames up to now (lag: up to the previous VBlank's read)
        read_at_ = ctl_.time();
        read_to_ = lag_ && !current_ ? mark_ : read_at_;
        mark_ = read_at_;
        Entry e{Op::Advance};
        e.t = read_at_;
        log(e);
        flush();
        std::unique_lock<std::mutex> l(m_);
        if (done_t_ < read_to_) {
            ++waits_;
            const auto t0 = std::chrono::steady_clock::now();
            cv_done_.wait(l, [this] { return done_t_ >= read_to_; });
            wait_ns_ += static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());
        }
    }
    return take(lr, max_frames);
}

void Spu2SplitMixer::set_hard_clip(bool on) {
    if (inline_) return ctl_.set_hard_clip(on);
    Entry a{Op::Advance};   // (at the control mixer's time, as the inline mixer takes it: get_* may have advanced it unlogged)
    a.t = ctl_.time();
    log(a);
    Entry e{Op::HardClip};
    e.value = on ? 1 : 0;
    log(e);
}

int hardware_threads() {
    if (const char* e = std::getenv("B3_AUTO_CAP_THREADS"); e && *e) return std::atoi(e);   // (dev: as the frame cap's Auto)
    int n = static_cast<int>(std::thread::hardware_concurrency());
#if defined(_WIN32)
    DWORD_PTR proc = 0, sys = 0;
    if (GetProcessAffinityMask(GetCurrentProcess(), &proc, &sys) && proc) {
        int k = 0;
        for (DWORD_PTR m = proc; m; m &= m - 1) ++k;
        if (k > 0 && (n <= 0 || k < n)) n = k;
    }
#elif defined(__linux__)
    cpu_set_t set;
    CPU_ZERO(&set);
    if (sched_getaffinity(0, sizeof set, &set) == 0) {
        const int k = CPU_COUNT(&set);
        if (k > 0 && (n <= 0 || k < n)) n = k;
    }
#endif
    return n;
}

std::unique_ptr<Spu2Mixer> make_spu2_mixer() {
    const char* e = std::getenv("B3_SPU2_SPLIT");
    const std::string v = e ? e : "";
    if (v == "0" || v == "inline") return std::make_unique<Spu2MixerImpl>();
    if (v == "check") return std::make_unique<Spu2SplitMixer>(Spu2SplitMixer::Kind::Check);
    const int threads = hardware_threads();
    if (v != "1" && (threads <= 0 || threads > kSplitMaxThreads)) return std::make_unique<Spu2MixerImpl>();
    std::fprintf(stderr, "spu2: the mixer's own thread (%s; %d hardware threads): the sound reaches the device one VBlank later\n",
                 v == "1" ? "B3_SPU2_SPLIT=1" : "4 or fewer hardware threads", threads);
    return std::make_unique<Spu2SplitMixer>(Spu2SplitMixer::Kind::Thread);
}

}  // namespace b3audio
