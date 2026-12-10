// spu2thread: the SPU2-equivalent mixer with its mixing on a thread of its own (docs/audio.md §3.1 "The mixing
// thread"). The game thread keeps a mixer in control mode (Spu2MixerImpl::Mode::Control): everything the guest can
// observe -- ENVX, VOLX, NAX, ENDX, the IRQs and their samples, core 0's wet-bus rings B3ROUTE reads -- exactly as the
// mixer gives it, without the samples nobody reads back. Every call it gets is logged in order (with a voice transfer's
// bytes) and a second, full mixer replays the log on the mixing thread: the same calls at the same sample times give
// the same state and the same output, sample for sample, whenever and however the log is cut into batches.
//
// Hand-off: the log goes to the thread in batches, one when each run() returns (the IOP's clock, at least every 256
// samples). read_output waits until the thread has replayed everything (the output the host reads per VBlank is then
// exactly the inline mixer's, at the same point), and so does sound_ram_exact (a read transfer of any area). A trip of
// the control mode (a voice playing from sound RAM only the full mixer writes; PMON) takes the full mixer's state at
// that sample over and mixes on the game thread from then on, said once on stderr.
//
// B3_SPU2_SPLIT: 0 the mixer on the game thread as before (inline), 1 the mixing thread, check: both mixers on the
// game thread, the control state compared with the full mixer's at every run() and sound RAM at every read of the
// output (a VBlank); a difference is printed and ends the process (exit 3). Unset: the mixing thread on a PC with 4
// or fewer hardware threads (the process's affinity counted; B3_AUTO_CAP_THREADS=<n> stands in for it), where the
// mixer's cost shows and the output queue's adaptive cushion already holds up to 60 ms; inline elsewhere.
#ifndef B3_AUDIO_SPU2_SPLIT_H
#define B3_AUDIO_SPU2_SPLIT_H

#include "spu2_mixer_impl.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace b3audio {

class Spu2SplitMixer final : public Spu2Mixer {
public:
    enum class Kind : uint8_t { Thread, Check };
    explicit Spu2SplitMixer(Kind kind = Kind::Thread, size_t output_frames = 1u << 16);
    ~Spu2SplitMixer() override;

    void set_param(uint64_t t, uint16_t entry, uint16_t value) override;
    void set_addr(uint64_t t, uint16_t entry, uint32_t addr) override;
    void set_switch(uint64_t t, uint16_t entry, uint32_t value) override;
    void set_core_attr(uint64_t t, uint16_t entry, uint16_t value) override;
    void set_effect_attr(uint64_t t, int core, const Spu2EffectAttr& a) override;
    void voice_trans(uint64_t t, int channel, uint32_t spu_addr, const uint8_t* src, uint32_t n) override;
    uint16_t get_param(uint64_t t, uint16_t entry) override;
    uint32_t get_addr(uint64_t t, uint16_t entry) override;
    uint32_t get_switch(uint64_t t, uint16_t entry) override;
    const uint8_t* sound_ram() const override { return ctl_.sound_ram(); }
    const uint8_t* sound_ram_exact() override;
    uint64_t run(uint64_t t, uint32_t* irq_cores) override;
    size_t read_output(int16_t* lr, size_t max_frames) override;
    void set_hard_clip(bool on) override;
    uint64_t time_rendered() const override { return ctl_.time(); }
    void set_output_current(bool on) override { current_ = on; }

    void set_lag(bool on) { lag_ = on && kind_ == Kind::Thread; }   // (on by default with the thread; the tests)

    // ---- inspection (tests, the log) ----
    uint64_t time() const { return ctl_.time(); }
    bool split() const { return !inline_; }   // false: a trip took the full mixer over (for now)
    const char* trip_reason() const { return reason_; }   // the last trip's ("" none)
    uint64_t trips() const { return trips_; }
    uint64_t inline_samples() const { return inline_samples_ + (inline_ ? ctl_.time() - inline_from_ : 0); }
    uint64_t batches() const { return batches_; }
    uint64_t waits() const { return waits_; }      // read_output / sound_ram_exact that found the thread busy
    uint64_t wait_ns() const { return wait_ns_; }  // ... and the time they waited

private:
    enum class Op : uint8_t { Param, Addr, Switch, CoreAttr, Effect, Trans, Advance, HardClip };
    struct Entry {
        Op op;
        uint8_t core = 0;
        uint16_t entry = 0;
        uint32_t value = 0, n = 0, data = 0;   // Trans: n bytes at `data` in the batch's bytes
        uint64_t t = 0;
        Spu2EffectAttr fx{};
    };
    struct Batch {
        std::vector<Entry> ops;
        std::vector<uint8_t> bytes;
    };

    void log(const Entry& e) { if (!inline_) cur_.ops.push_back(e); }
    void flush();          // the current batch to the full mixer (check: replayed at once)
    static constexpr uint64_t kBatchSamples = 256;   // run() posts a batch once it spans this many samples (one wake)
    void sync();           // flush, the full mixer brought to the control mixer's time, and waited for
    void replay(Batch& b); // (on the mixing thread, or the game thread in check mode)
    void worker();
    void promote();        // a trip: the full mixer's state taken over, inline until the control mode can follow again
    void demote();         // ... it can: the split taken up again (a new full mixer from the inline one's state)
    void check(const char* where, bool with_ram);
    template <class F> auto call(F f) {   // a control call; a trip: promoted and called again on the full state
        auto r = f(ctl_);
        if (ctl_.tripped()) {
            promote();
            r = f(ctl_);
        }
        return r;
    }

    Kind kind_;
    Spu2MixerImpl ctl_;                    // the game thread's (control mode until a trip; then the only one, full)
    std::unique_ptr<Spu2MixerImpl> full_;  // the mixing thread's
    bool inline_ = false;
    const char* reason_ = "";
    Batch cur_;
    std::mutex m_;
    std::condition_variable cv_work_, cv_done_;
    std::deque<Batch> queue_;
    uint64_t posted_ = 0;                  // batches posted (game thread)
    uint64_t done_ = 0;                    // ... replayed (under m_)
    bool stop_ = false;
    bool sleeping_ = false;                // the thread waits for work (under m_): a post wakes it
    uint64_t posted_at_ = 0;               // the control mixer's time at the last post
    uint64_t logged_t_ = 0;                // the latest time the full mixer has been given
    static constexpr int kSpinYields = 200;
    std::thread th_;
    uint64_t batches_ = 0, waits_ = 0, wait_ns_ = 0;
    uint64_t trips_ = 0, inline_samples_ = 0, inline_from_ = 0;
    uint64_t busy_ns_ = 0;                 // the thread's time replaying (under m_)
    // the output: the thread's frames, taken out of the full mixer after each batch (under m_), and its time then
    std::deque<int16_t> out_q_;
    uint64_t done_t_ = 0;
    // the frames handed to the host: delivered_ so far; per VBlank (a read_output after the control mixer moved on) up
    // to read_to_, which is the control mixer's time then, or with lag_ the previous VBlank's (the thread has one
    // VBlank to mix them while the game runs on)
    bool lag_ = false;
    bool current_ = false;                 // set_output_current: this VBlank's read without the lag
    uint64_t delivered_ = 0, read_to_ = 0, read_at_ = 0, mark_ = 0;
    size_t take(int16_t* lr, size_t max_frames);   // from out_q_, at most up to read_to_
};

// The mixer native_play uses: B3_SPU2_SPLIT (above); `inline` (0) the plain Spu2MixerImpl
inline constexpr int kSplitMaxThreads = 4;
int hardware_threads();
std::unique_ptr<Spu2Mixer> make_spu2_mixer();

}  // namespace b3audio

#endif
