// split_music.h -- SPLIT SCREEN MUSIC (PC SETTINGS > AUDIO > RACE SOUNDS, ini `split_music`, default off): the radio keeps
// playing in a two-player race. The game's race update of its radio (func_003F8C30, the music manager D_01E7A888) stops
// the song and returns when there is more than one player (D_0064D3A0 > 1) [C decomp]. With the setting on, that one
// call is answered here instead: the song is left running, and started with the game's own resume (func_003FC520) if it
// is stopped. The rest of the game's update (the DJ's lines between songs) is skipped, as two players get none anyway.
// The stream itself is run by func_003FC8C0 as always. The modes where the game plays no music for one player either
// (func_00131E40) are left to the game.
// The AUDIO page (func_003F2FE0) leaves out the music's volume in a multiplayer game (func_00131CA0): with the setting
// on, that check answers no while the page is being prepared, and the page then takes its online form (D_01E65499, read
// right after it): the effects' and the music's volume, without the DJ's row (the DJ does not speak in split screen).
// The music skip (func_0012F460: L2 "just pressed" since the last pad read) is asked once a frame, but a split-screen
// frame reads the pads twice before that, so a press is never new by then. With the setting on, the button is compared
// with the previous question instead.
// INTRO MUSIC (ini `intro_music`, default off; one player too): in the race's intro the radio's update is func_003F99F0. It
// plays the DJ's line in World Tour (D_01E900B4 0, the DJ on) and nothing in the other modes; the song, already chosen,
// waits for the race. With the setting on, the race's update starts it there once that update is done (its state 13); in
// split screen, with SPLIT SCREEN MUSIC, it is started at once. The state it leaves lets the song run on into the race
// (func_003FA600 stops it only after state 13), whose own update then goes on from there: the DJ's lines between songs come
// as always.
// Sound and that page only. B3NATIVE_SPLIT_MUSIC=0..3 (1: SPLIT SCREEN MUSIC, 2: INTRO MUSIC, 3: both) overrides the
// settings (tests).
#ifndef B3NATIVE_SPLIT_MUSIC_H
#define B3NATIVE_SPLIT_MUSIC_H

#include "hook_table.h"

#include "b3host/call.h"
#include "b3host/host.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace b3native {

class SplitMusic {
public:
    // the settings' bits, read at every call: SPLIT SCREEN MUSIC, INTRO MUSIC (0: the game's)
    static constexpr int kSplit = 1, kIntro = 2;
    using EnabledFn = int (*)();
    static constexpr b3host::gaddr kRadioRace = 0x003F8C30u;    // func_003F8C30(radio): the radio's update in a race
    static constexpr b3host::gaddr kRadioIntro = 0x003F99F0u;   // func_003F99F0(radio): the radio's update in a race's intro
    static constexpr b3host::gaddr kResume = 0x003FC520u;       // func_003FC520(radio): the song wanted again
    static constexpr b3host::gaddr kPrepare = 0x003FC5D0u;      // func_003FC5D0(radio): the chosen song prepared
    static constexpr b3host::gaddr kPrepared = 0x003FBBB0u;     // func_003FBBB0(radio): ... it is
    static constexpr b3host::gaddr kNoMusicMode = 0x00131E40u;  // func_00131E40(game): a mode without music
    static constexpr b3host::gaddr kAudioPage = 0x003F2FE0u;    // func_003F2FE0(page): the AUDIO page's Prepare
    static constexpr b3host::gaddr kMultiplayer = 0x00131CA0u;  // func_00131CA0(game): a multiplayer game
    static constexpr b3host::gaddr kSkipPressed = 0x0012F460u;  // func_0012F460(controller mapping): the music skip
    static constexpr b3host::gaddr kGame = 0x004EE040u;         // D_004EE040
    static constexpr b3host::gaddr kOnline = 0x01E65499u;       // D_01E65499: online (a byte)
    static constexpr b3host::gaddr kPlayers = 0x0064D3A0u;      // D_0064D3A0: the number of players
    static constexpr b3host::gaddr kFirstMapping = 0x004F5E08u;  // the first controller's mapping (D_004F50C0 + 0xD48)
    static constexpr std::uint32_t kFlags = 0xE8u;              // radio + 0xE8, bit 0: the song is to play
    static constexpr std::uint32_t kState = 0x174u;             // radio + 0x174: the race update's state
    static constexpr std::int32_t kPlaying = 2;                 // ... 2: a song plays
    static constexpr std::int32_t kIntroDone = 13;              // ... 13: the intro's update has nothing (more) to say
    static constexpr std::int32_t kStart = 1;                   // ... 1: the prepared song is started
    static SplitMusic*& instance() { static SplitMusic* p = nullptr; return p; }

    // On the hook table's port layer
    bool install(HookTable& hooks, EnabledFn enabled) {
        if (!hooks.has_row(kRadioRace) || !hooks.has_row(kAudioPage) || !hooks.has_row(kMultiplayer) ||
            !hooks.has_row(kSkipPressed) || !hooks.has_row(kRadioIntro)) {
            std::fprintf(stderr, "split_music: its functions are not native: the game's split screen (no music)\n");
            return false;
        }
        std::string error;
        if (!hooks.install("port:split_music", {{kRadioRace, HookLayer::kPort, &call, &next_},
                                               {kRadioIntro, HookLayer::kPort, &intro, &next_intro_},
                                               {kAudioPage, HookLayer::kPort, &audio_page, &next_page_},
                                               {kMultiplayer, HookLayer::kPort, &multiplayer, &next_multiplayer_},
                                               {kSkipPressed, HookLayer::kPort, &skip_pressed, &next_skip_}}, &error)) {
            std::fprintf(stderr, "split_music: %s: the game's split screen (no music)\n", error.c_str());
            return false;
        }
        enabled_ = enabled;
        if (const char* e = std::getenv("B3NATIVE_SPLIT_MUSIC"); e && e[0] >= '0' && e[0] <= '3' && !e[1]) env_ = e[0] - '0';
        instance() = this;
        return true;
    }

private:
    int setting() const { return env_ >= 0 ? env_ : enabled_ ? enabled_() : 0; }
    bool intro_on() const { return (setting() & kIntro) != 0; }
    static bool mode_has_music() {
        return b3host::guest_fn<int(void*), kNoMusicMode>::call(&b3host::guest_global<unsigned char>(kGame)) == 0;
    }
    // SPLIT SCREEN MUSIC on, two players, and a mode that has music at all
    bool active() const { return (setting() & kSplit) != 0 && b3host::load<std::int32_t>(kPlayers) > 1 && mode_has_music(); }
    // one player offline, in a mode that has music
    static bool one_player() {
        return b3host::load<std::int32_t>(kPlayers) == 1 && b3host::load<std::uint8_t>(kOnline) == 0 && mode_has_music();
    }
    static void audio_page(const b3host::CallArgs& a, b3host::CallResult& r) {
        SplitMusic& p = *instance();
        p.in_audio_page_ = p.active();
        const std::uint8_t online = b3host::load<std::uint8_t>(kOnline);
        p.next_page_(a, r);
        if (p.in_audio_page_) b3host::store<std::uint8_t>(kOnline, online);
        p.in_audio_page_ = false;
    }
    static void multiplayer(const b3host::CallArgs& a, b3host::CallResult& r) {
        SplitMusic& p = *instance();
        if (p.in_audio_page_) {
            b3host::store<std::uint8_t>(kOnline, 1);   // no DJ row; audio_page puts it back
            r.v0 = u_long128{};
            return;
        }
        p.next_multiplayer_(a, r);
    }
    // the button is down now, read where func_0012F460 reads it: a mapped device (+8) or the DualShock (+4)
    static bool skip_down(b3host::gaddr mapping) {
        const b3host::gaddr mapped = b3host::load<std::uint32_t>(mapping + 8u);
        if (mapped && b3host::load<std::uint8_t>(mapped + 8u))
            return b3host::load<std::uint8_t>(mapped + 0x2Du + (b3host::load<std::uint8_t>(mapped + 9u) ? 2u : 24u)) != 0;
        const b3host::gaddr pad = b3host::load<std::uint32_t>(mapping + 4u);
        return pad && b3host::load<std::uint8_t>(pad + 0x26u + 11u) != 0;
    }
    static void skip_pressed(const b3host::CallArgs& a, b3host::CallResult& r) {
        SplitMusic& p = *instance();
        if (!p.active()) {
            p.next_skip_(a, r);
            return;
        }
        const b3host::gaddr mapping = a.gpr[0].w[0];
        bool& was = p.skip_was_down_[mapping == kFirstMapping ? 0 : 1];
        const bool down = skip_down(mapping);
        r.v0 = u_long128{};
        r.v0.w[0] = down && !was ? 1u : 0u;
        was = down;
    }
    static void call(const b3host::CallArgs& a, b3host::CallResult& r) {
        SplitMusic& p = *instance();
        if (!p.active()) {
            p.next_(a, r);
            return;
        }
        p.play(a.gpr[0].w[0]);
    }
    static void intro(const b3host::CallArgs& a, b3host::CallResult& r) {
        SplitMusic& p = *instance();
        const b3host::gaddr radio = a.gpr[0].w[0];
        if (p.active()) {   // split screen: no DJ, the race's answer
            if (p.intro_on()) p.play(radio);
            else p.next_intro_(a, r);
            return;
        }
        // one player: the game's update first (World Tour: the DJ's line); once it has nothing (more) to say, the song
        p.next_intro_(a, r);
        if (p.intro_on() && p.one_player() && b3host::load<std::int32_t>(radio + kState) == kIntroDone) p.start(a, r, radio);
    }
    // one player's song in the intro: the race's update starts it, as it does when the car drives off (its state 1, once the
    // song is prepared), so the jingle it keeps for the next crash is loaded too
    void start(const b3host::CallArgs& a, b3host::CallResult& r, b3host::gaddr radio) {
        void* const self = &b3host::guest_global<unsigned char>(radio);
        if (b3host::load<std::uint8_t>(radio + kFlags) & 1u) {   // started: the intro's update put its own state back
            b3host::store<std::int32_t>(radio + kState, kPlaying);
        } else if (b3host::guest_fn<bool(void*), kPrepared>::call(self)) {
            log(0, "split_music: the song starts in the intro");
            b3host::store<std::int32_t>(radio + kState, kStart);
            next_(a, r);
        } else {
            b3host::guest_fn<void(void*), kPrepare>::call(self);   // (after a skip: the next song)
        }
    }
    void log(int which, const char* text) {
        if (!logged_[which]) std::printf("%s\n", text);
        logged_[which] = true;
    }
    void play(b3host::gaddr radio) {
        log(1, "split_music: the radio plays on in the split screen");
        if (!(b3host::load<std::uint8_t>(radio + kFlags) & 1u))
            b3host::guest_fn<void(void*), kResume>::call(&b3host::guest_global<unsigned char>(radio));
        // the music skip is taken only while the radio's update says "a song plays" (func_003FACC0)
        b3host::store<std::int32_t>(radio + kState, kPlaying);
    }
    void (*next_)(const b3host::CallArgs&, b3host::CallResult&) = nullptr;
    void (*next_intro_)(const b3host::CallArgs&, b3host::CallResult&) = nullptr;
    void (*next_page_)(const b3host::CallArgs&, b3host::CallResult&) = nullptr;
    void (*next_multiplayer_)(const b3host::CallArgs&, b3host::CallResult&) = nullptr;
    void (*next_skip_)(const b3host::CallArgs&, b3host::CallResult&) = nullptr;
    bool in_audio_page_ = false;
    bool skip_was_down_[2] = {};   // the music skip, at the last question (by controller)
    EnabledFn enabled_ = nullptr;
    int env_ = -1;   // B3NATIVE_SPLIT_MUSIC (-1: not set)
    bool logged_[2] = {};   // one player, split screen
};

}  // namespace b3native

#endif
