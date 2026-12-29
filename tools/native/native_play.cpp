// native_play -- the native game, interactive (play1): boot2's native backend in real time, with the game view in a
// window (pic1's gameview layer + the in-process renderer b3render) and the window as the game's pad (keys and SDL
// gamepads: src/native/input_keys, src/b3replay/nativepad.h). native_boot stays the headless, strict proof tool; this
// is a separate program on the same backend, so boot2's proofs are untouched.
//
//   native_play [--elf <SLUS_210.50>] [--game <disc folder or image>] [--offscreen] [--render-lib <lib>] [--render-args "..."]
//               [--hz 59.94] [--no-pace] [--quit-after <s>] [--keys <vblank>:<scancode>:<0|1>,...] [--strict] [--no-audio]
//
//   --elf / B3_ELF        the retail executable (checked by size and FNV-1a 64); default <game>/SLUS_210.50
//   --game / B3_GAME_DIR  the disc: a folder of its files (DATA, TRACKS, PVEH, ...) or the disc image (.iso / raw .bin /
//                         .chd, read in place: b3asset/discfs.h); the platform and the renderer read it
//   --offscreen           no window (the renderer's offscreen live mode: build/gameview); the pad still takes --keys
//   --hz / --no-pace      real time: each virtual VBlank waits for its wall-clock time (NTSC 59.94 Hz [C PS2 NTSC field
//                         rate]); a host that falls more than 250 ms behind resyncs (counted) instead of bursting
//   --pace-from N       tests: unpaced up to VBlank N, real time from there (a race measured at the game's own rate
//                         without waiting through the front end in real time)
//   --fast-loading on|off fastload1 (tools/native/fast_load.h): a paced run stops pacing while the game's loading screen
//                         is up (the same VBlanks, sooner). Default: PC SETTINGS > GAME > STARTING AND LOADING > FAST LOADING (b3r_fast_loading;
//                         B3NATIVE_FAST_LOADING=0|1 also overrides it). The loading screen's start and end are logged either way
//   --save-screens hide|show autosave1 (tools/native/save_screens.h): the AUTOSAVE page after a race is not shown (the display
//                         holds the page before it; a paced run does not wait through it). Default: PC SETTINGS > SAVES >
//                         SAVE SCREENS (b3r_hide_save_screens; B3NATIVE_SAVE_SCREENS=show|hide also overrides it)
//   --quit-after S        end after S wall-clock seconds (tests); B3NATIVE_MAX_VBLANKS still applies
//   --keys                scripted pad keys (SDL scancodes) at VBlank numbers, through the window pad's own path
//   --keys2               fe1: a second controller (port 2, connected from the start) driven by its own scripted keys
//                         (same format, the default key map, the same driving / menus context): the 2-player modes
//   --strict              no fallback (B3NATIVE_STRICT=1's behaviour): a missing function ends the run; so does a VU0
//                         launch that no generated program covers (vu0n; a dev build would interpret it). nofallback1:
//                         the default build (make NATIVE_FALLBACK=0, every release) has no fallback at all -- no R5900
//                         interpreter in the binary (tools/native/native_fallback.h) -- so a missing function always
//                         ends the run there. Either way the end is the stop path: "native_play: STOPPED: ..." with
//                         the function's address and name in the log, the window held with the message and F10's bug
//                         report until it is closed, a message box, and the run left marked as not ended cleanly
//                         (b3settings/safemode.h: the launcher's "Last run", safe mode after two). Test hook:
//                         B3NATIVE_TEST_MISSING=<hex>[,<hex>] switches those native functions off, so their first call
//                         takes that path (in a NATIVE_FALLBACK=1 build without --strict they run retail instead)
//   --explore-movies      EXPLORATION only (B3NATIVE_MOVIE_STANDIN=1 too): every movie ends at once
//                         (tools/native/explore_standins.h), logged per movie
//   --explore-retail A,B  EXPLORATION only (B3NATIVE_EXPLORE_RETAIL too): these functions (hex) run as retail code
//                         in the fallback, not natively (a known-wrong native version; explore_standins.h)
//   --explore-return A=V  EXPLORATION only (B3NATIVE_EXPLORE_RETURN too): these fallback functions return V at once
//                         without running (an unmodelled platform call the exploration does not need)
//                         The three --explore options and B3NATIVE_DIFF need the fallback: a NATIVE_FALLBACK=1 build
//                         (make NATIVE_FALLBACK=1 build/native_play), not --strict
//   --no-idle-skip        spin through the guest's busy-waits as a proof run does (default: a busy-wait that finds
//                         nothing to do jumps virtual time to the next event: platform::skip_to_next_event)
//   --no-audio            silent (the platform still mixes RW Audio on virtual time; window mode plays it through
//                         b3render's SDL audio device, b3r_audio_push; offscreen runs are always silent)
//   --record-pad FILE     mac4: write the pad reports (per change, with their VBlank) to FILE (tools/native/pad_record.h)
//   --replay-pad FILE     mac4: take the pad reports from a recording instead of the window / --keys (the same run again)
//   --record-replay FILE  replay1: write the session as a replay file (src/native/replay_file.h) at its end: the pads of
//                         both ports, typed text, the card as it was at the boot, the game-side options and settings,
//                         RAM checkpoints. A window run does it by itself with PC SETTINGS > GAME > MODES > RECORD REPLAYS
//                         On (<user data folder>/replays/<date-time>.b3replay, the newest 20 kept)
//   --replay FILE         replay1: play a replay file again (a bare name: one in <user data folder>/replays): the
//                         recorded pads, card (a throwaway copy: the player's own saves are not touched), clock, options
//                         and settings; refused for another disc or port release. The window's controls are ignored but
//                         Start (Esc), which pauses the replay; it ends where the recording did. The checkpoints say
//                         whether it stayed on the recorded timeline
//   --no-movie-skip       mac4: Start / Cross do not end movies (default: they do, tools/native/movie_skip.h; mac5:
//                         while one can be, a corner hint shows the button: PC SETTINGS > GAME > INTERFACE > VIDEO SKIP HINT)
//   --saves DIR           save1: the saves folder (B3NATIVE_SAVES_ROOT; src/native/save_store.h): profile-N.sav files,
//                         active-slot.txt. Default in a window (not --offscreen, not --replay-pad): the user's own,
//                         save_store.h default_saves_root() (beside pc_settings.ini), or the folder chosen on the
//                         launcher's Saves page (launcher.ini saves_dir); otherwise no card unless given.
//                         The card is there from the start (B3NATIVE_CARD_PRESENT_VBLANK=0 unless set), as a PS2's is,
//                         and the game's saves are written back (B3NATIVE_CARD_PERSIST=1 unless set).
//   --mouse LIST          mac5: scripted mouse events through the window's own path (tools/native/menu_mouse.h):
//                         <vblank>:move:<x>:<y> (fractions of the window), <vblank>:down|up|click:<1 left|3 right>
//                         (click: down, up 4 VBlanks later), <vblank>:wheel:<steps, > 0 up>, comma separated
//   --text LIST           mac5: scripted typing: <vblank>:<text>;... ("<BS>" Backspace, "<ENTER>" Enter), as typed in
//                         the window while the game's on-screen keyboard is up
//   --log FILE            test builds: the run log (tools/native/run_log.h): stdout and stderr also go to FILE, and the
//                         pad is recorded beside it (<name>.pads.txt) unless --record-pad names a file. Default in a
//                         window run (not --offscreen, not --replay-pad; B3NATIVE_RUN_LOG=0 or --no-run-log: none):
//                         <user data folder>/logs/run-<YYYYMMDD-HHMMSS>.log; the newest 10 runs are kept
//                         (include/b3report/run_logs.h). The launcher passes it.
//   --mods LIST           modkit1 (the mod kit's loader, include/b3mod/mods.h, docs/modding/DESIGN.md §1): these mods
//                         (ids, comma separated, the first wins; "none": no mods) instead of mods.ini's; env
//                         B3NATIVE_MODS. An id that is not installed or not usable ends the run (exit 2).
//                         Default: a window run takes the mods that are on in <user data folder>/mods.ini (the
//                         launcher's Mods page); an offscreen run (tests, the golden checks) none.
//   --mods-dir DIR        modkit1: the mods folder (env B3NATIVE_MODS_DIR; default <user data folder>/mods)
//                         The active set and its hash are printed at the start ("native_play: mods: ..."), so the
//                         run log and bug reports carry it; a pad recording gets a "mods" line. modkit1b: the set is
//                         passed to the renderer (b3mod::renderer_args), which reads the same mods' files for the
//                         disc files it loads itself; a window run in safe mode (--safe-mode, B3_SAFE_MODE=1, or two
//                         unclean starts in a row: b3settings/safemode.h) takes no mods, --mods included, and says so.
//                         sdk2b (the code-mod SDK, src/native/code_mods.h, docs/modding/DESIGN.md §2): an active mod with
//                         [code] has its library loaded before the game starts (after the port's own hooks, before the
//                         table is sealed); one that does not load (a replace / replace conflict, a refusal, in a
//                         window run a library the launcher was not allowed to run) is left out with its files, and
//                         the set printed again. A window run reads the mods' settings from mod-settings/<id>.ini and
//                         writes mods-state.ini (the launcher's Mods page); an offscreen run takes their defaults.
//                         lua6: an active mod with [script] runs its Lua script (src/native/script_mods.h) through the
//                         same loader, at the same point; with Developer mods on (above) a changed script loads again at a VBlank.
//   --mod-set SPEC        sdk2b: code mods' settings, "[<vblank>:]<mod>.<key>=<value>,..." (no VBlank: from the start;
//                         env B3NATIVE_MOD_SET), recorded like the PC SETTINGS page's changes; a replay ignores them
//   --developer-mods      sdk2b / tune4: Developer mods on for this run (env B3NATIVE_DEVELOPER_MODS=1), whatever
//                         PC SETTINGS > MODS > DEVELOPER MODS says (pc_settings.ini developer_mods: the one switch,
//                         which a window run reads and the launcher's Mods page toggles too; an offscreen run: off).
//                         On: a code mod with [code] platform = yes may hook the platform tier, and the tuning console
//                         is on (unless --tuning off)
//   --tuning on|off       tune4 (the tuning console, tools/native/tuning_console.h, docs/modding/tuning.md): record the
//                         game's tuning registry and give the console (PC SETTINGS > DEVELOPER, F9) to the window
//                         (env B3NATIVE_TUNING=0|1). Default: Developer mods (above: --developer-mods, else in a
//                         window run PC SETTINGS > MODS > DEVELOPER MODS; off by default). Off, nothing is
//                         wrapped. A mod's [tuning] preset, --tune or a recording with tuning edits installs the
//                         registry whatever this says
//   --tune LIST           tune4: scripted edits "<vblank>:<group> | <name>[<i>]=<value>;..." (or 0x<key>[<i>]=...; env
//                         B3NATIVE_TUNE), written at those VBlanks and recorded ("tune" lines / replay entries)
//   --online              online 0b (docs/online-native.md): the PS2 has a network adaptor on a local network: SMAP loads, the
//                         network configuration is answered (one configuration, "PC Network"), the game's ONLINE menu
//                         is not greyed (env B3NATIVE_ONLINE=1). Default off: no adaptor, the no-network message
//   --online-host         online phase 1 (docs/online-native.md section 2): --online, and the embedded lobby answers the game's
//                         DirtySock sessions in-process (redirector, login); every frame each way is logged on stderr
//                         as "[online-host] ..." (env B3NATIVE_ONLINE_HOST=1)
//   --online-join ADDR[:PORT]   online phase 2 (docs/online-native.md 4.3): this copy's lobby is the --online-host copy's, reached over
//                         the overlay link (UDP); with --online-index N (default 1) and --online-port P (the host's link port).
//                         The game's own datagrams between the copies use the real ports P + 1 + N on the loopback.
//   --online-bind ADDR    M5 prep: the link's and the game socket's address (env B3NATIVE_ONLINE_BIND; default 127.0.0.1:
//                         this computer only); the launcher's ONLINE page gives this computer's network address when the
//                         host takes players on its network
//   --online-map          a hosting copy asks its router to forward its UDP ports (NAT-PMP, then UPnP) while it hosts:
//                         an hour's lease renewed, removed as it ends (env B3NATIVE_ONLINE_MAP=1)
//   --online-ready        online on demand (the launcher's Play): the run starts as an offline one (no network adapter,
//                         no socket, fast loading as set); the main menu's ONLINE turns online on (env B3NATIVE_ONLINE_READY=1)
//   --online-host-key HEX   online M7: the host's key fingerprint from the invite code (16 hex digits): an answer
//                         signed by another key is not taken (env B3NATIVE_ONLINE_HOST_KEY)
//   --online-name NAME    the player's name from the launcher (env B3NATIVE_ONLINE_NAME; online M7: its persona, its hello, the account pages)
//   --net-host / --net-join ADDR[:PORT]   online1 (docs/online.md, tools/native/net_play.h): online play in lockstep with
//                         a second native_play: the host is port 1, the joiner port 2 (the local 2-player modes on two
//                         PCs). --net-port, --net-bind, --net-delay N (input delay, VBlanks), --net-check-every N (state
//                         checks), --net-wait S, --net-timeout S, --net-sim L,J,P[,D] (tests: a bad network), --net-code C
//                         (the session code: the host prints one when not given; the joiner must give it). Off: nothing
//                         of it runs
//   (no --game)           without it (and B3_GAME_DIR), a window run takes the launcher's game data folder
//                         (<user data folder>/launcher.ini game_dir); none: a message box says what is missing
//
// Per virtual VBlank (platform::add_vblank_hook: after the INTC handlers, right before the pad model's pad_vblank()):
// pace, then the pad report for this VBlank from the window (b3r_pad_sample) into sif::set_pad_sample(0, ...) (pad2:
// and port 2's from the window's second gamepad, plugged in while one is seated, unless --keys2 / --replay-pad), then
// the window's close request (b3r_quit_requested) ends the run. Closing the window, --quit-after and the VBlank limit
// all end it the same way: main's call unwinds, the game view is closed (the renderer drains its feed), exit 0.
#ifdef _WIN32
// online1 (net_lockstep.h): winsock2 before anything includes <windows.h>, lean (no rpcndr.h: its `#define small char`
// would break the rumble motors' `small` below) and without the min / max macros
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#endif
#include "test_events.h"   // (checks: B3NATIVE_KEYS_ON)
#include "event_keys.h"
#include "b3live/loadtrace.h"   // loadcache: $B3_LOAD_TRACE
#include "moments.h"   // (checks: B3NATIVE_MOMENTS_OUT / _ANCHOR, batch B 6.2)
#include "fiber.h"        // (tidy160: the crash report names a guest thread's stack overflow)
#include "slow_notice.h"   // (tidy160: the two-player "running slowly" notice)
#include "host_panel.h"   // (the renderer's host panel for game-side screens)
#include "sampler.h"   // slowcpu (B3_SAMPLE)
#include "b3host/call.h"
#include "b3host/native_backend.h"
#include "b3port/game_program.h"   // ghvariant: the programs accepted
#include "b3asset/discfs.h"
#include "b3asset/rwsheader.h"   // R52: the streams the game opens first
#include "b3asset/language.h"   // 1.0.1: language packs
#include "b3asset/usprogram.h"  // eudisc: the US program made from a European disc's
#include "audio_sink.h"
#include "b3live/takedown_record.h"   // takedowncam: the lanes record's room
#include "gameview_native.h"
#include "crash_report.h"
namespace b3host::detail { void watch_arm_now(); void watch_disarm_now(); }   // perfA (dev): the write watch (host.cpp), armed at B3_WATCH_AT
#include "explore_standins.h"
#include "fast_load.h"
#include "save_screens.h"
#include "car_select.h"   // carsel1: the car series on L1 / R1
#include "race_time.h"    // todrace: DAY / NIGHT per race on the track pages
#include "state_digest.h" // the behaviour golden (architecture audit §4.2): the game-state digest per race frame
#include "paint_select.h" // paintsel: the car paint panel on SELECT CAR, the game's colour choice there
#include "carousel_models.h"   // paint3: the carousel cars whose picture is not their own (a resolver names them)
#include "input_bindings.h"   // 1.3.0: kRaceTimeThisRelease (night mode held back, the DAY / NIGHT choice with it)
using b3native::input::kRaceTimeThisRelease;
#include "b3settings/settings.h"   // extras: the EXTRAS word's bits
// raceopts: the TIME OF DAY row on SELECT OPTIONS (race_options.h) is held back with it; B3_RACE_TIME_ROW=1 shows it (tests)
namespace { bool extra_on(std::uint32_t bit, const char* env); }   // extras (below, in the file's unnamed namespace)
std::string g_program_made_from;   // eudisc / jpdisc: the disc program the US image was made from ("" the US program)
bool g_jp_fonts = false;           // jpdisc: the image holds the Japanese program's fonts (its program, or the fonts check)
// extras / condrows: EXTRAS > EXPERIMENTAL > NIGHT gives the TIME OF DAY row (Day / Night); B3_RACE_TIME_ROW=1 too (tests)
inline bool race_time_row_wanted() {
    const char* e = std::getenv("B3_RACE_TIME_ROW");
    return kRaceTimeThisRelease || (e && e[0] == '1' && !e[1]) || extra_on(b3settings::kExtraNight, nullptr);
}
// condrows: EXTRAS > EXPERIMENTAL > RAIN gives the WEATHER row (Clear / Rain; race_time.h kWeatherThisRelease);
// B3_WEATHER_ROW=1 too (tests). With both rows, Night + Rain is night rain
inline bool race_weather_row_wanted() {
    const char* e = std::getenv("B3_WEATHER_ROW");
    return b3native::kWeatherThisRelease || (e && e[0] == '1' && !e[1]) || extra_on(b3settings::kExtraRain, nullptr);
}
#include "diff_check.h"
#include "poison_check.h"
#include "pc_menu.h"
#include "game_options.h"   // gameopts: MIRROR MODE, CRASHBREAKER IN EVERY MODE (PC SETTINGS > GAME > GAMEPLAY)
#include "ai_options.h"     // aiopts (GitHub #26): CATCH-UP, RIVAL AGGRESSION, RIVAL FIGHTS, TRAFFIC MANNERS
#include "party_modes.h"    // party1: GAME > PARTY MODES
#include "single_eliminator.h"   // elim1: ELIMINATOR in SINGLE EVENT's SELECT MODE
#include "../../src/b3replay/records.h"   // elim1: the record word's folder (the log)
#include "race_options.h"   // raceopts: TRAFFIC / LAPS / RIVALS rows on SELECT OPTIONS
#include "traffic_check.h"   // trafficcheck: TRAFFIC CHECKING (PC SETTINGS > GAME > GAMEPLAY)
#include "traffic_explosions.h"   // trafficboom: CRASHING MASS, TRAFFIC EXPLOSIONS, CRASHBREAKER TIERS (EXTRAS > GAMEPLAY)
#include "gearbox.h"      // gearbox: TRANSMISSION Manual, the game's own manual gearbox
#include "game_mods.h"      // options3: settings that change what the game does (DEFORMATION)
#include "heavy_race.h"   // heavyseries: HEAVYWEIGHTS on SELECT CAR for Single Event races
#include "title_fast.h"   // titlefast: the title's PRESS START prompt and Start without the game's two-second wait
#include "jp_fonts.h"     // jpdisc: the Japanese disc's fonts in the US code
#include "settings_back.h"   // settingsback: Back on the game's SETTINGS pages keeps the changes
#include "boost_start.h"   // booststart: the game's BOOST START on a standing start
#include "popup_keep.h"    // popupelim: POP-UPS Hidden keeps the Eliminator's caption
#include "traffic_cars.h"   // trafficseries: TRAFFIC / TRAFFIC SPECIAL on SELECT CAR, traffic vehicles driven as race cars
#include "extra_cars.h"     // customseries: the CUSTOM series on SELECT CAR, players' car mods as extra cars
#include "card_silence.h"
#include "online_ui.h"
#include "online_version.h"   // (checks: B3NATIVE_ONLINE_TEST_AUTH)
#include "online_box_guard.h"   // repl-box
#include "online_msgs.h"   // [menus hook] §7: the guard's messages in our words (inert without online_box_guard.h)
#include "online_race.h"   // the online race's hooks: the frame-rate cap, the remote cars' watch
#include "nat_resend.h"   // find M: the players' NAT rows sent again while the ROOM is up (one lost message held the start)
#include "car_picture_guard.h"   // poolfix K: the race's car pictures (a car with no picture never brings the game down)
#include "scene_pool.h"    // poolfix: the menus' 2D object pool (its free count on arriving at the main menu / ONLINE page; empty: said)
#include "contact_diag.h"   // carcontact: player 1's car against the other race cars (checks only: B3NATIVE_CONTACT_DIAG=1)
#include "b3live/remote_smooth.h"   // remotecar (step 5): the remote cars as the renderer draws them
namespace { void (*g_set_clipboard)(const char*) = nullptr; }   // online: the renderer's clipboard (b3r_set_clipboard)
namespace b3native { class MenuMouse; }
namespace { void (*g_request_paste)() = nullptr; b3native::MenuMouse* g_menu_mouse = nullptr; }   // online keypad: PASTE, typing
// online3: the renderer's host panel (QUICK OPTIONS, FRIENDS: OPTIONS; pcpage.h host_panel_*); its opening withholds the
// pad from the game at that VBlank (the main loop's page_hold, as for the paint panel); a check run writes no launcher.ini
namespace {
int (*g_panel_open)(const char*) = nullptr;
void (*g_panel_rows)(const char*) = nullptr;
int (*g_panel_take)(char*, int) = nullptr;
void (*g_panel_close)() = nullptr;
void (*g_panel_base)(const char*) = nullptr;   // online redesign: a screen dimmed under a popup
void (*g_old_page)(int) = nullptr;               // §9 phase A: an old online page current (the renderer draws only the framing)
void (*g_panel_overlay)(const char*) = nullptr;   // the ROOM: a screen over the game's page, the game keeping the input
bool g_panel_opened = false;
bool g_check_run = false;
b3native::SlowNotice g_slow_notice;   // slowfix: the two-player "running slowly" notice, the session's (slow_notice.h)
bool g_online_drove_since_menu = false;   // online quick win: this copy drove a race and no waiting room since (the load next is the one back)
// QUICK OPTIONS' ROUTER PORT: the game's switch (B3NATIVE_ONLINE_MAP_ALLOWED) and launcher.ini's online_map (the
// launcher's "Open my router's port when I host": the launcher takes the file's change, b3launcher online_map_sync)
void set_router_allowed(bool allowed) {
#ifdef _WIN32
    _putenv_s("B3NATIVE_ONLINE_MAP_ALLOWED", allowed ? "1" : "0");
#else
    setenv("B3NATIVE_ONLINE_MAP_ALLOWED", allowed ? "1" : "0", 1);
#endif
    if (g_check_run) { std::printf("native_play: ROUTER PORT %s (a check: launcher.ini not written)\n", allowed ? "Auto" : "Off"); return; }
    const std::filesystem::path ini = b3native::save::user_data_dir() / "launcher.ini";
    // saves160 (L4): the player's launcher.ini read whole first; one that is there but did not read (or read empty) is never
    // written over -- the line alone would have replaced every other setting in it. Written whole or not at all.
    std::string old, text, line;
    const b3io::ReadText got = b3io::read_text(ini, old);
    if (got == b3io::ReadText::kFailed || (got == b3io::ReadText::kRead && old.empty())) {
        std::printf("native_play: ROUTER PORT %s for this session (launcher.ini %s: not written)\n", allowed ? "Auto" : "Off",
                    got == b3io::ReadText::kFailed ? "could not be read" : "read empty");
        return;
    }
    std::istringstream in(old);
    while (std::getline(in, line)) {
        const std::size_t k = line.find_first_not_of(" \t");
        if (k != std::string::npos && line.compare(k, 10, "online_map") == 0) continue;
        text += line + "\n";
    }
    if (!allowed) text += "online_map = 0\n";
    std::string why;
    const bool ok = b3io::replace_file(ini, text, &why);
    std::printf("native_play: ROUTER PORT %s (launcher.ini %s)\n", allowed ? "Auto" : "Off", ok ? "written" : why.c_str());
}
}  // namespace
// B1 (card_service.h long_wait): the sound's quiet flag as the fast-load spans set it, and the renderer's setter -- a
// long save wait marks itself quiet and then puts this state back
namespace { bool g_audio_quiet_state = false; void (*g_audio_quiet_fn)(int) = nullptr; }
namespace { std::int64_t g_vb_woke_ns = 0; b3native::OnlineRace* g_online_race = nullptr; }   // onlinelag: when the game thread's last pacer wait ended
namespace { b3native::ContactDiag* g_contact_diag = nullptr; }   // carcontact
// tidy160: a session's frame that waits long for the other player's input (b3net::Config::waiting): after 3 s a panel
// says so, with Leave -- its row, Esc or the pad's Back ends the session on this side (as closing the window does); it
// closes when the frame comes. Without a renderer (offscreen checks) nothing opens and the wait is as before.
namespace {
struct StallPanel {
    bool open = false, tried = false;
    bool step(double waited_ms) {
        if (waited_ms < 3000.0) return false;
        if (!open) {
            if (tried) return false;   // (once a wait)
            tried = true;
            namespace t = b3native::online_texts;
            const std::string lang = b3native::platform::disc::language_text();
            const std::string leave = t::online_text(t::kRoomLeave, lang);
            const std::string spec = std::string(t::online_text(t::kTwoPlayerWaiting, lang)) + "\topaque\n1\ta\t0\t" + leave + "\t\t" +
                                     "\nkey\ttriangle\tEsc\t" + leave;
            open = b3native::host_panel::open(spec.c_str()) == 1;
            std::printf("native_play: online: waiting %.1f s for the other player's input: %s\n", waited_ms / 1000.0,
                        open ? "the wait shown, with Leave" : "(no panel here)");
            std::fflush(stdout);
            if (!open) return false;
        }
        char ev[64];
        while (b3native::host_panel::take(ev, int(sizeof ev)) > 0)
            if (ev[0] == 'b' || ev[0] == 'x' || ev[0] == 'a') {   // (Leave's row, Back / Esc, or the panel closed)
                std::printf("native_play: online: this player left the wait (%s)\n", ev[0] == 'a' ? "Leave" : "Back");
                std::fflush(stdout);
                return true;
            }
        return false;
    }
    void done() {
        tried = false;
        if (!open) return;
        b3native::host_panel::close();
        (void)b3native::host_panel::opened_now();   // (closed before the game's next VBlank: no page hold, the pad as it is)
        open = false;
    }
};
StallPanel g_stall_panel;
}  // namespace
namespace { b3live::RemoteSmooth::Counts g_rs_counts; }   // extrapcap: the drawn remote cars' stall glides and respawn cuts (the per-600 line)
namespace { std::vector<float> g_drawn_orient; double g_drawn_orient_worst = 0; std::uint64_t g_drawn_orient_worst_vb = 0; }   // remotediag
namespace { std::vector<float> g_near_off_cm, g_near_jump_cm; }   // remotediag: while the game simulates the remote car
namespace { bool g_pad_input = false; b3native::OnlineUi* g_online_ui = nullptr;   // online
            std::unique_ptr<b3native::OnlineBoxGuard> g_online_box_guard; }   // repl-box
#include "card_words.h"   // audit26
#include "card_service.h"   // batch B (B1): the host save service
#include "pad_service.h"   // batch B (B2): direct input
#include "more_rivals.h"
#include "date_format.h"
#include "end_word_hook.h"
#include "takedowns_hook.h"   // TAKEDOWNS (online RACE)
#include "team_trace_hook.h"
#include "replay_view.h"   // replayview: RACE REPLAY, the game's own replay in every offline mode
#include "relaunch.h"   // nextstart: APPLY AND RESTART
#include "wreck_slots.h"  // wreckguard: the 64 crashed-traffic slots bounded
#include "speed_units.h"
#include "save_stats.h"   // gamemods1: START AT reads which profiles the save holds
#include "boot_boost.h"
#include "game_limits.h"
#include "unlock_all.h"   // unlockall: EXTRAS > PROGRESS > UNLOCK EVERYTHING
#include "car_viewer.h"   // gamemods1: the CAR VIEWER from YOUR GARAGE
#include "b3gameview/gameview.h"   // gamemods1: b3gv::set_car_viewer_background   // gamemods1: IDLE PAUSE, END VERY LONG EVENTS   // gamemods1: START AT (the title or the main menu with a profile, without the intro films)
#include "b3live/extra_vehicles.h"   // customvanilla
#include "traffic_peaks.h"      // bumper: the physics manager's limits as traffic fills ($B3NATIVE_TRAFFIC_PEAKS=1)
#include "wt_rival_colours.h"   // wtcolours: RIVAL COLOURS IN WORLD TOUR (the World Tour stage's rival paints)
#include "takedown_pitch.h"   // hudmods: TAKEDOWN STREAK PITCH (the takedown sound's pitch by the streak since the last crash)
#include "dj_modes.h"         // issues #42 / #20: DJ IN SINGLE EVENT, DJ TALKS (Never: the game's own DJ option)
#include "split_music.h"   // splitmusic: SPLIT SCREEN MUSIC (the radio in a two-player race)
#include "training_voice.h"   // 1.3.0 VOICES
#include "online_message.h"
#include "custom_soundtrack.h"
#include "lane_pair_fix.h"
#include "lane_null_road.h"
#include "null_object_guards.h"
#include "traffic_body_watch.h"   // checks only: the traffic vehicles' physics bodies watched (B3NATIVE_TRAFFIC_BODY_WATCH)
#include "online_test_clock.h"   // checks only: the frame clock at each online game's start (B3NATIVE_ONLINE_TEST_CLOCK)
#include "results_name_fix.h"
#include "crash_ram_fix.h"
#include "sound_guard.h"
#include "crash_style_fix.h"
#include "car_stats.h"         // carstats1: GRIP / ACCELERATION on SELECT CAR
#include "turn_signals.h"      // blinkers1: the racers' indicators before bends
#include "extra_explosions.h"  // extraparticles: EXTRA PARTICLES' wreck fireballs in every mode
#include "nemesis.h"           // nemesis: NEMESIS (CAR > RIVALS)
#include "records_router.h"    // records1: the records update and the profile's count, one router for every feature
#include "records_view.h"      // records3: the boards on the RECORDS page and the results page's tags
#include "achievements.h"      // records5: the port's achievements and their popup
#include "road_rage_parts.h"   // rrparts1: every loose part can come off in Road Rage
#include "now_playing_popup.h"
#include "tuning_console.h"   // tune4
#include "debug_health.h"
#include "time_trace.h"
#include "behaviour_digest.h"   // the behaviour golden: the state per game tick, the sound requests (B3NATIVE_STATE_DIGEST ...)
#include "menu_mouse.h"
#include "stall_dump.h"
#ifdef _WIN32
#include <windows.h>
#include <timeapi.h>
#endif
#include "movie_skip.h"
#include "pad_context.h"   // padskip
#include "native_fallback.h"
#if !defined(B3_HW_DEV)
#define B3_HW_DEV 0
#endif
#if B3_HW_DEV
#include "hw_model_dev.h"   // dev builds only (make HW_DEV=1): the DMA chain walker, the PATH3 check
namespace {
b3native::Path3Check g_path3_check;
}
#endif
#include "pad_record.h"
#include "net_play.h"   // online1
#include "two_player.h"   // twoplayer: the local two-player modes over the online link
#include "two_player_menu.h"   // twoplayer: the main menu's ONLINE in a session
#include "start_words.h"       // discfix: the start's boxes about the game's text, in the player's language
#include "language_plan.h"     // twoplayer: what another LANGUAGE / VOICES gives here (the host's taken for a session)
#include "session_movies.h"   // eu2p: the films a session's copies play at other lengths
#include "dmgrig.h"            // eu2p: the host's crash-damage fields in a two-player session
#include "disc_compat.h"       // twoplayer / eudisc: what a session's copies agree on disc-wise
#include "two_player_pair.h"   // (text_parts)
#include "page_hold.h"
#include "run_log.h"
#include "box_language.h"   // langfix: the boxes' language, settled once
#include "stop_detail.h"    // the stop box's error when the run writes no log
#include "render_load.h"   // dll1114: the renderer's load, its diagnosis and message
#include "b3report/run_logs.h"
#include "b3report/version.h"
#include "native_table.h"
#include "platform.h"
#include "platform_sif.h"
#include "platform_vu0.h"
#include "input_keys.h"
#include "save_store.h"
#include "save_zip.h"   // xboxsave: IMPORT SAVE takes a zipped Xbox save
#include "player_key.h"
#include "online_link.h"
#include "port_map.h"
#include "mods_apart.h"   // gameplay mods: their races kept apart
#include "stun.h"
#include "platform_disc.h"
#include "b3mod/mods.h"
#include "b3mod/codemod.h"   // sdk2b: the code mods' settings, trust, the last start's report
#include "code_mods.h"       // sdk2b: the code-mod loader and its API
#include "script_mods.h"     // lua6: script mods (Lua) on that loader
#include "replay_file.h"
#include "replay_stream.h"   // media1: the replay on disk at every checkpoint while it records
#include "replay_card.h"     // media1: the throwaway replay card removed on every way out
#include "stop_signal.h"     // sigterm1: SIGINT / SIGTERM / SIGHUP end the run as QUIT GAME does
#include "b3settings/safemode.h"   // modkit1b: safe mode starts without mods

#include <algorithm>
#include <atomic>
#include <mutex>
#include <array>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <cstring>
#include <pthread.h>   // (MinGW: winpthreads)
#include <cerrno>
#include <csignal>
#ifndef _WIN32
#include <signal.h>
#include <unistd.h>
#include <fcntl.h>
#endif
#ifdef __linux__
#include <sys/syscall.h>   // the replay card's signal handler: getdents64 (async-signal-safe, no allocation)
#include <linux/perf_event.h>   // perf (dev): B3_INSN_COUNT's counter
#include <sys/ioctl.h>
#endif
#ifdef __APPLE__
#include <pthread/qos.h>
#endif
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#include "b3port/fileio.h"   // fsrobust: UTF-8 paths, arguments and folders
#include "b3port/user_dir.h"   // portable mode (1.3.0)
#include "b3port/precise_wait.h"   // audit25: the pacer's wait on Windows
#include <fstream>
#include <iterator>
#include <map>
#include <limits>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <sstream>
#include <thread>
#include <vector>

namespace {

constexpr std::uint64_t kElfSize = 4073816;               // [C] retail SLUS_210.50 (as native_boot)
constexpr std::uint64_t kElfFnv = 0x790a7666929b62eaull;   // [C] FNV-1a 64 of the whole file
constexpr b3host::gaddr kStackTop = 0x01FFFD60u;           // [G] as native_boot

struct PlayEnd : std::runtime_error { using std::runtime_error::runtime_error; };   // window closed / --quit-after

std::string hex32(std::uint32_t v) {
    char b[16];
    std::snprintf(b, sizeof b, "%08X", v);
    return b;
}

b3host::CallArgs args_of(std::initializer_list<std::uint32_t> a) {
    b3host::CallArgs c;
    unsigned i = 0;
    for (std::uint32_t v : a) c.gpr[i++] = b3host::detail::gpr64(b3host::detail::sext32(v));
    c.n_gpr = 8;
    c.n_fpr = 8;
    return c;
}

// The renderer's pad functions (b3render's C ABI, src/b3replay/inproc.cpp)
struct Render {
    int (*open)(const char*) = nullptr;   // b3r_open_main: the renderer runs on this (the main) thread
    int (*run_main)() = nullptr;
    int (*pad_sample)(int, unsigned char*, float) = nullptr;
    void (*pad_key)(int, int) = nullptr;
    int (*focused)() = nullptr;   // mac5: optional (b3r_focused)
    int (*quit_requested)() = nullptr;
    int (*restart_requested)() = nullptr;   // nextstart, optional: b3r_restart_requested (PC SETTINGS' APPLY AND RESTART)
    int (*close)(std::uint32_t) = nullptr;
    int (*perf_on)() = nullptr;   // perf3, optional: b3r_perf_on / b3r_perf_add (B3_PERF_LOG's game-thread stages)
    void (*perf_add)(int, std::uint64_t) = nullptr;
    void (*audio_push)(const std::int16_t*, std::size_t) = nullptr;   // optional (an older b3render: silent)
    unsigned long long (*audio_late)() = nullptr;   // stutter, optional: the output queue's dry runs so far (b3r_audio_late)
    void (*audio_quiet)(int) = nullptr;             // loadaudio, optional: the sound silent on purpose (b3r_audio_quiet)
    int (*feed_full)() = nullptr;                   // trafmem, optional: the shot runner's hold is full (b3r_feed_full)
    unsigned (*feed_hold)() = nullptr;              // trafmem, optional: the hold's poll (b3r_feed_hold)
    int (*tune_script_wait)() = nullptr;            // tuning_check, optional: the F9 overlay script's action not run yet
    void (*pad_context)(int) = nullptr;   // mac4, optional (an older b3render: the menu bindings only)
    int (*settings_open)() = nullptr;     // mac5, optional: open the PC SETTINGS page (1: opened)
    int (*date_format)() = nullptr;       // mac5, optional: b3r_date_format (an older b3render: the game's month/day/year)
    int (*speed_units)() = nullptr;       // units1, optional: b3r_speed_units (an older b3render: the game's miles)
    int (*boot_to)() = nullptr;           // gamemods1, optional: b3r_boot_to (an older b3render: the game's start)
    int (*idle_pause)() = nullptr;        // gamemods1, optional: b3r_idle_pause (an older b3render: the game's)
    int (*long_event_end)() = nullptr;    // gamemods1, optional: b3r_long_event_end (an older b3render: the game's)
    int (*takedown_pitch)() = nullptr;    // hudmods, optional: b3r_takedown_pitch (an older b3render: the game's pitch)
    int (*boost_music)() = nullptr;       // boostmusic, optional: b3r_boost_music (BOOST MUSIC)
    int (*dj_single_event)() = nullptr;   // issue #42, optional: b3r_dj_single_event (DJ IN SINGLE EVENT)
    int (*dj_timing)() = nullptr;         // issue #20, optional: b3r_dj_timing (DJ TALKS: 0 Any time, 1 Between songs)
    void (*game_dj)(int) = nullptr;       // issue #20, optional: b3r_game_dj (the game's DJ option, to the page)
    int (*dj_request)() = nullptr;        // issue #20, optional: b3r_dj_request (the page's Never / back on)
    int (*split_music)() = nullptr;       // splitmusic, optional: b3r_split_music (an older b3render: off)
    int (*music)(char*, int) = nullptr;   // optional: b3r_music, the playlist mode and music folder (custom_soundtrack.h)
    int (*music_volume)() = nullptr;      // optional: b3r_music_volume, CUSTOM MUSIC VOLUME in percent (musicvol1)
    int (*music_loudness)() = nullptr;    // musicloud, optional: b3r_music_loudness (an older b3render: Even out)
    int (*other_music_apps)() = nullptr;  // nowplaying1, optional: b3r_other_music_apps (now_playing_popup.h; an older b3render: off)
    int (*sound_output)() = nullptr;      // audioq, optional: b3r_sound_output (SOUND OUTPUT: 0 Clean, 1 Original, 2 Enhanced; an older b3render: Clean)
    void (*now_playing)(const char*) = nullptr;   // nowplaying1, optional: b3r_now_playing, what is detected (the row's text)
    int (*settings_active)() = nullptr;   // mac5, optional: 1 while the page is open (the game then sees a neutral pad)
    int (*record_replays)() = nullptr;    // replay1, optional: PC SETTINGS > GAME > MODES > RECORD REPLAYS
    int (*photo_row)() = nullptr;         // photorow1, optional: b3r_photo_row (an older b3render: no row)
    int (*game_mods)() = nullptr;         // options3, optional: b3r_game_mods (game_mods.h; an older b3render: none)
    int (*photo_enter)() = nullptr;       // photorow1, optional: b3r_photo_enter, the pause menu's PHOTO MODE row (1: entered)
    void (*set_paused)(int) = nullptr;    // photo mode, optional: the race's pause menu is up (src/b3replay/photomode.h)
    // mac5, optional: the mouse in the game's menus and typed text (tools/native/menu_mouse.h)
    int (*menu_actions)(std::uint32_t*, int) = nullptr;
    void (*text_mode)(int) = nullptr;
    int (*text_take)(char*, int) = nullptr;
    void (*pad_mouse)(int, float, float, int) = nullptr;   // scripted (--mouse)
    void (*pad_text)(const char*) = nullptr;               // scripted (--text)
    void (*set_clipboard)(const char*) = nullptr;          // online, optional: b3r_set_clipboard (the waiting room's COPY CODE)
    // rumble1, optional (an older b3render: no rumble, the requests left pending): PC SETTINGS > RUMBLE (1 on), and the
    // game's motors per port (0 / 1: small 0 / 1, large 0-255) handed to the window's pads each VBlank while it is on
    int (*rumble_mode)() = nullptr;
    void (*rumble)(int, int, int) = nullptr;
    int (*hide_save_screens)() = nullptr; // autosave1, optional: b3r_hide_save_screens (an older b3render: shown)
    int (*fast_loading)() = nullptr;      // fastload1, optional: b3r_fast_loading (an older b3render: off)
    int (*series_shoulders)() = nullptr;  // carsel1, optional: b3r_series_shoulders (an older b3render: off)
    int (*extras)() = nullptr;            // extras, optional: b3r_extras (PC SETTINGS > EXTRAS as one word; an older b3render: 0)
    int (*traffic_check)() = nullptr;     // trafficcheck, optional: b3r_traffic_check (an older b3render: off)
    int (*wt_traffic)() = nullptr;        // wttraffic, optional: b3r_wt_traffic (an older b3render: the game's)
    int (*game_options)() = nullptr;      // gameopts, optional: b3r_game_options (an older b3render: none)
    // carstats1 / blinkers1 / rrparts1, optional (an older b3render: the game's): CAR STATS, TURN SIGNALS, ROAD RAGE PARTS (car_stats.h, turn_signals.h,
    // road_rage_parts.h)
    int (*car_stats)() = nullptr;
    int (*turn_signals)() = nullptr;
    int (*headlight_damage)() = nullptr;   // gh37, optional: b3r_headlight_damage (an older b3render: none)
    int (*takedown_camera)() = nullptr;    // takedowncam, optional: b3r_takedown_camera (an older b3render: none)
    int (*road_rage_parts)() = nullptr;
    int (*extra_particles)() = nullptr;   // extraparticles, optional: b3r_extra_particles (an older b3render: off)
    int (*nemesis)() = nullptr;           // nemesis, optional: b3r_nemesis (an older b3render: off)
    int (*party_keys)() = nullptr;        // party1, optional: b3r_party_keys (an older b3render: no buttons)
    // todrace, optional (an older b3render: no presses, the label never drawn): a track page (race_time.h) is up, and the
    // TIME OF DAY presses the window took there since the last call (race_time.h)
    void (*race_time_page)(int) = nullptr;
    void (*room_keys)(int) = nullptr;   // online waiting room: Enter / Esc on a keyboard (b3r_room_keys)
    int (*results_esc)() = nullptr;   // [menus hook] RESULTS' Esc presses (room keys mode 5)
    int (*results_t)() = nullptr;     // [menus hook] RESULTS' T presses (the chat)
    int (*room_space)() = nullptr;    // [menus hook] the host's Space in the ROOM (ours)
    int (*room_t)() = nullptr;        // [menus hook] the keyboard's T in the ROOM (ours)
    int (*room_esc)() = nullptr;      // roominput: the keyboard's Esc in the ROOM (its Leave, ours)
    int (*results_pad_chat)() = nullptr;   // [menus hook] a pad's R1 on RESULTS
    int (*race_time_presses)() = nullptr;
    int (*night_setting)() = nullptr;   // raceopts, optional: PC SETTINGS > TIME OF DAY (1 Night)
    int (*weather_setting)() = nullptr; // weather, optional: PC SETTINGS > WEATHER (1 Rain)
    int (*rival_choice)(int) = nullptr; // chooserivals, optional: RIVALS' CARS Chosen's slot (race_options.h set_rival_choice)
    int (*wt_rival_colours)() = nullptr; // wtcolours, optional: RIVAL COLOURS IN WORLD TOUR | EIGHT COLOURS << 8 (an older b3render: Game)
    void (*rival_unlocked)(const unsigned char*, int) = nullptr;   // chooserivals, optional: the RIVAL rows' unlocked cars
    int (*unlock_everything)() = nullptr;   // unlockall, optional: EXTRAS > PROGRESS > UNLOCK EVERYTHING (unlock_all.h)
    void (*effects_volume)(int) = nullptr;   // weather, optional: the game's EFFECTS volume (0..100) for the rain's sound
    // paintsel, optional (an older b3render: no panel, the rule not applied): SELECT CAR takes input for a player (-1
    // none), and the game's colour changed there (paint_select.h)
    void (*paint_page)(int) = nullptr;
    void (*paint_game)(int) = nullptr;
    int (*paint_presses)() = nullptr;
    int (*replay_presses)() = nullptr;   // replayview, optional: b3r_replay_presses (REPLAY presses since the last call)
    int (*records_presses)() = nullptr;  // records3, optional: b3r_records_presses (RECORDS BOARD presses since the last call)
    int (*ach_popups)() = nullptr;       // records5, optional: b3r_ach_popups (ACHIEVEMENT POPUPS)
    int (*track_showroom)() = nullptr;   // trackroom, optional: b3r_track_showroom (TRACK SHOWROOM)
    void (*set_replay_showing)(int) = nullptr;   // replaycams, optional: b3r_set_replay_showing (the replay being watched, per VBlank)
    int (*replays)() = nullptr;          // replayview, optional: b3r_replays (RACE REPLAY on)
    int (*shift_presses)(int) = nullptr;   // gearbox: SHIFT UP (1) / SHIFT DOWN (0) presses the window took since the last call     // the CAR PAINT PANEL presses the window took on the page since the last call
    int (*paint_toggle)(int) = nullptr;   // open the panel for a player (1) or ask it to close (0); -1: neither
    void (*fast_forward)(int) = nullptr;  // fastload1, optional: the display shows the newest frame while 1
    void (*game_behind)(int) = nullptr;   // slowcpu, optional: 1 while the game is behind real time (the renderer holds to 60)
    int (*scene_wait)(int) = nullptr;     // loadlag1, optional: a fast load's end waits for the race's scene (fast_load.h)
    // sdk2b, optional (an older b3render: no MODS tab, no textures): the code mods' settings rows for PC SETTINGS >
    // MODS (b3mod::rows_to_text), the page's changes ("<mod>.<key>=<value>", one per call, 0: none), a value changed
    // here (a script, a replay), a mod's texture, the mod set after the code mods loaded (ids, hash)
    void (*mod_rows)(const char*) = nullptr;
    int (*mod_take)(char*, int) = nullptr;
    void (*mod_value)(const char*, const char*) = nullptr;
    void (*mod_texture)(unsigned, unsigned, unsigned, const unsigned char*) = nullptr;
    void (*mods_set)(const char*, const char*) = nullptr;
    void (*set_tune_hooks)(const B3TuneHooks*) = nullptr;   // tune4, optional: the console's variables for the page / F9
    // nofallback1, optional (an older b3render: the window closes 3 s after the game ends, as for any end): the game
    // stopped on a function this build has no native code for -- the window stays with the message (and F10's bug
    // report) until it is closed
    void (*game_stopped)(const char*) = nullptr;
};

// play1: the platform's sound (800 frames per virtual VBlank) to the renderer's audio device; only bytes cross
struct RenderSink : b3audio::AudioSink {
    void (*fn)(const std::int16_t*, std::size_t) = nullptr;
    std::uint64_t frames = 0, audible = 0;   // audible: frames with a sample off zero
    int peak = 0;
    b3native::AudioGate gate;   // fastload1: a fast load's sound muted (fast_load.h)
    // sndthread (audit §2.1): the mixer's thread may push (thread_push); the game thread's per-VBlank settings reach a
    // push through vblank_state, taken at that VBlank's hook either way, so each VBlank's frames get the settings the
    // VBlank hook's push gave them. The counters and the gate under mu.
    mutable std::mutex mu;
    std::atomic<bool> want_muted{false};   // set_muted: applied to the gate at the next push, as gate.set_muted was
    std::atomic<bool> loading{false};      // the loading screen is up (set per VBlank): its sound counted apart
    std::uint64_t load_frames = 0, load_audible = 0;
    int load_peak = 0;
    int last_peak = 0;                // the peak of this VBlank's own frames (fast_load.h: a quiet VBlank)
    void vblank_frames() override { std::lock_guard<std::mutex> l(mu); last_peak = 0; }   // spu2thread: a VBlank's pushes may begin with the previous one's
    void set_muted(bool m) { want_muted = m; }
    int take_last_peak() { std::lock_guard<std::mutex> l(mu); const int p = last_peak; last_peak = 0; return p; }
    // soundc (one mixer path everywhere): the mixer's own thread pushes the frames in every run -- a window's device, an
    // offscreen run, the golden's recording (B3NATIVE_AUDIO_RAW: written as pushed, the mixer's output in sample order) --
    // so the checks run what players run. B3_SPU2_SPLIT=0 keeps the mixer on the game thread (the VBlank hook's reads,
    // spu2_split.h); the push log (B3NATIVE_AUDIO_PUSH_LOG: frames per VBlank of the hook's reads) keeps the hook's reads.
    bool live = false;   // (a window's device: said in the log)
    bool thread_push() const override { return !push_log; }
    std::uint32_t vblank_state() const override { return (want_muted ? 1u : 0u) | (loading ? 2u : 0u); }
    void push(const std::int16_t* lr, std::size_t n) override { push_state(lr, n, vblank_state()); }
    void push_state(const std::int16_t* lr, std::size_t n, std::uint32_t state) override {
        std::lock_guard<std::mutex> l(mu);
        gate.set_muted((state & 1u) != 0);
        const bool loading = (state & 2u) != 0;
        frames += n;
        if (loading) load_frames += n;
        for (std::size_t k = 0; k < 2 * n; k += 2) {
            const int a = std::abs(int(lr[k])), b = std::abs(int(lr[k + 1]));
            if (a || b) { ++audible; if (loading) ++load_audible; }
            peak = std::max(peak, std::max(a, b));
            last_peak = std::max(last_peak, std::max(a, b));
            if (loading) load_peak = std::max(load_peak, std::max(a, b));
        }
        const std::int16_t* out = fn || dev_raw ? gate.apply(lr, n) : nullptr;   // (the gate's state only with a device, as before)
        if (fn && out) fn(out, n);
        if (out && dev_raw) std::fwrite(out, 4, n, dev_raw);
        if (out) dev_frames += n;
        if (wav) {
            std::fwrite(lr, 4, n, wav);
            b3native::g_pcm_frames_written += n;   // (the behaviour golden: the PCM cut by game ticks)
        }
    }
    // spu2thread (checks): B3NATIVE_AUDIO_DEVICE_RAW=<file> the frames as the device gets them (after FAST LOADING's
    // gate), B3NATIVE_AUDIO_PUSH_LOG=<file> per VBlank the frames it got ("<VBlank> <frames>"): tools/native/audio_sim's
    // AUDIO_SIM_PUSHES replays that schedule
    std::FILE* dev_raw = [] { const char* e = std::getenv("B3NATIVE_AUDIO_DEVICE_RAW"); return e && *e ? std::fopen(e, "wb") : nullptr; }();
    std::FILE* push_log = [] { const char* e = std::getenv("B3NATIVE_AUDIO_PUSH_LOG"); return e && *e ? std::fopen(e, "w") : nullptr; }();
    std::uint64_t dev_frames = 0;
    void log_vblank(std::uint64_t v) {
        if (push_log) std::fprintf(push_log, "%llu %llu\n", static_cast<unsigned long long>(v), static_cast<unsigned long long>(dev_frames));
        dev_frames = 0;
    }
    // B3NATIVE_AUDIO_RAW=<file>: the mix as raw s16 stereo 48 kHz (a check of the music without a sound device:
    // ffmpeg -f s16le -ar 48000 -ac 2 -i <file> out.wav)
    std::FILE* wav = [] { const char* e = std::getenv("B3NATIVE_AUDIO_RAW"); return e && *e ? std::fopen(e, "wb") : nullptr; }();
    ~RenderSink() {
        if (wav) std::fclose(wav);
        if (dev_raw) std::fclose(dev_raw);
        if (push_log) std::fclose(push_log);
    }
};

bool g_pace_for_output = false;   // spu2thread: the run is paced (set_output_current_hook)
std::string g_voice_code;   // 1.3.0 VOICES: the voices' language this run ("": English; training_voice.h)
bool g_training_pictures = false;   // ... the imported training pictures in use (the replay's "training_pictures")
std::string g_dj_banks;             // ... the DJ banks redirected (platform::disc::dj_banks; the replay's "dj_banks")
std::string g_dj_content;           // twoplayer (eudisc): what the DJ plays, wherever from (platform::disc::dj_content)
std::uint64_t g_records_word = 0;   // records2: the race's records word now (the records router's board name)
b3native::UnlockAll g_unlock_all;   // unlockall (unlock_all.h)
bool g_playing_replay = false;   // nemesis: a replay is played (g_live.on is also set while one is recorded)
bool g_hide_save_screens = false;   // autosave1: SAVE SCREENS is Hide (latched per VBlank; the poll's hold probe reads it)
bool online_holding() { return g_online_ui && g_online_ui->holding(); }   // (the online UI's instant hub)
bool hold_probe() {   // at each poll: the AUTOSAVE page is up and hidden (the display holds the page before it)
    return (g_hide_save_screens && b3native::autosave_page_up(b3host::load<std::uint32_t>(b3native::kMenuCurrentPage)) &&
            !b3native::message_box_up(b3host::load<std::uint8_t>(b3native::kMessageShown))) ||   // saveflow: a question shows
           online_holding();   // (instant hub: the sign-in's VBlanks behind the frame before the ONLINE press)
}
std::atomic<std::uint64_t> g_accel_calls{0};   // mac4: GetAccelerator calls (the key map's driving context)
b3native::MovieSkip* g_movie_skip = nullptr;   // mac4: the watch callback's target (the game thread's)

struct KeyEvent { std::uint64_t vblank; int scancode; int down; };
// checks only (--strict): B3NATIVE_KEYS_ON (event_keys.h): a step's presses on named moments, through the player's input path
b3native::EventKeys g_event_keys;
std::uint64_t g_event_now = 0;
// [menus hook] checks only (--strict): B3NATIVE_SHOTS_ON="<event>:<delay>,..." -- a screenshot <delay> polls after the named
// moment (the renderer's offscreen runner takes it in poll order with the others: b3r_shot_on_moment); each entry once
// ("<event>:<d1>/<d2>/...": several shots on that one moment, each its delay after it -- 2026-12-23)
struct ShotWant { std::string event; std::vector<unsigned> delays; bool used; };
std::vector<ShotWant> g_shot_wants;
void (*g_shot_on_moment)(unsigned) = nullptr;
void (*g_shot_at)(unsigned) = nullptr;   // moments: a shot of this poll (b3r_shot_at)
// [menus hook] checks only: B3NATIVE_NOW_PLAYING_AT=<moment>:<VBlanks> -- another app's song read from that many VBlanks
// after the named moment (the first time; a screen's shot with EA TRAX's popup over it), not before
std::string g_now_playing_moment;
std::uint64_t g_now_playing_delay = 0;
std::uint64_t g_now_playing_from = 0;
void event_listener(const char* name) {
    if (!g_now_playing_moment.empty() && g_now_playing_moment == name) {
        g_now_playing_moment.clear();
        g_now_playing_from = g_event_now + g_now_playing_delay;
        std::printf("native_play: the event \"%s\": other music apps read from VBlank %llu\n", name, static_cast<unsigned long long>(g_now_playing_from));
    }
    for (ShotWant& w : g_shot_wants) {
        if (w.used || w.event != name || !g_shot_on_moment) continue;
        w.used = true;
        for (const unsigned d : w.delays) {
            g_shot_on_moment(d);
            std::printf("native_play: the event \"%s\": a shot in %u polls\n", name, d);
        }
        break;   // (one entry a moment: a name twice in the list is its first and its second time)
    }
    g_event_keys.event(name, g_event_now);
}
std::vector<KeyEvent> parse_keys(const std::string& s) {
    std::vector<KeyEvent> out;
    std::size_t a = 0;
    while (a < s.size()) {
        std::size_t b = s.find(',', a);
        if (b == std::string::npos) b = s.size();
        unsigned long long v = 0;
        int sc = 0, d = 0;
        if (std::sscanf(s.substr(a, b - a).c_str(), "%llu:%d:%d", &v, &sc, &d) == 3) out.push_back({v, sc, d});
        a = b + 1;
    }
    return out;
}

// mac5: --mouse / --text scripts
struct MouseEvent { std::uint64_t vblank; int kind; float x, y; int n; };   // kind as b3r_pad_mouse: 0 move, 1 down, 2 up, 3 wheel
std::vector<MouseEvent> parse_mouse(const std::string& s) {
    std::vector<MouseEvent> out;
    std::size_t a = 0;
    while (a < s.size()) {
        std::size_t b = s.find(',', a);
        if (b == std::string::npos) b = s.size();
        const std::string item = s.substr(a, b - a);
        unsigned long long v = 0;
        char what[16] = {};
        float x = 0, y = 0;
        int n = 0;
        if (std::sscanf(item.c_str(), "%llu:move:%f:%f", &v, &x, &y) == 3) out.push_back({v, 0, x, y, 0});
        else if (std::sscanf(item.c_str(), "%llu:%15[a-z]:%d", &v, what, &n) == 3) {
            const std::string w = what;
            if (w == "down") out.push_back({v, 1, 0, 0, n});
            else if (w == "up") out.push_back({v, 2, 0, 0, n});
            else if (w == "click") { out.push_back({v, 1, 0, 0, n}); out.push_back({v + 4, 2, 0, 0, n}); }
            else if (w == "wheel") out.push_back({v, 3, 0, 0, n});
        }
        a = b + 1;
    }
    std::stable_sort(out.begin(), out.end(), [](const MouseEvent& p, const MouseEvent& q) { return p.vblank < q.vblank; });
    return out;
}
struct TextEvent { std::uint64_t vblank; std::string text; };
std::vector<TextEvent> parse_text(const std::string& s) {
    std::vector<TextEvent> out;
    std::size_t a = 0;
    while (a < s.size()) {
        std::size_t b = s.find(';', a);
        if (b == std::string::npos) b = s.size();
        const std::string item = s.substr(a, b - a);
        const std::size_t c = item.find(':');
        if (c != std::string::npos) {
            std::string t = item.substr(c + 1);
            for (const auto& [tok, ch] : {std::pair<const char*, char>{"<BS>", '\b'}, {"<ENTER>", '\n'}})
                for (std::size_t k; (k = t.find(tok)) != std::string::npos;) t.replace(k, std::strlen(tok), 1, ch);
            out.push_back({std::strtoull(item.c_str(), nullptr, 10), t});
        }
        a = b + 1;
    }
    return out;
}

// replay1 (src/native/replay_file.h): the environment set / cleared as a replay recorded it
void env_set(const char* name, const std::string& v) {
    b3io::setenv(name, v);   // fsrobust: UTF-8 (Windows: the wide environment; read back with b3io::getenv)
}
void env_unset(const char* name) {
#ifdef _WIN32
    _putenv_s(name, "");
#else
    unsetenv(name);
#endif
}
// A hash of guest RAM below MB 31 (that one holds the stack, which differs harmlessly between hosts), FNV-1a per word.
// ghvariant: `masked` (a recording's "ram_hash" 2, every new one): the 8-byte words that touch the places the known
// program variants change (b3port/game_program.h kVariantRanges) are left out, so a replay recorded with the retail
// program plays back with the patched one and the other way round; a recording without the entry keeps the full hash.
std::uint64_t replay_ram_hash(bool masked) {
    static std::vector<std::uint8_t> buf(0x100000u);
    std::uint64_t h = 0xCBF29CE484222325ull;
    for (b3host::gaddr mb = 0; mb < 0x01F00000u; mb += 0x100000u) {
        b3host::copy_from_guest(buf.data(), mb, 0x100000u);
        for (std::size_t k = 0; k < buf.size(); k += 8) {
            if (masked) {
                const std::uint32_t a = mb + std::uint32_t(k);
                bool skip = false;
                for (const b3port::ProgramRange& r : b3port::kVariantRanges) skip |= a < r.end && a + 8 > r.begin;
                if (skip) continue;
            }
            std::uint64_t w;
            std::memcpy(&w, buf.data() + k, 8);
            h = (h ^ w) * 0x100000001B3ull;
        }
    }
    return h;
}
// The custom music folder's files as the game would play them: "<count>,<fingerprint>" (replay_file.h fingerprint)
// (list: list_audio_files's, when the caller has it: robust (M4) one walk of the folder for the recording's two entries)
std::string music_fingerprint(const std::string& folder, const std::vector<std::string>& list) {
    std::vector<std::pair<std::string, std::uintmax_t>> files;
    for (const std::string& f : list) {
        std::error_code ec;
        const std::uintmax_t size = std::filesystem::file_size(std::filesystem::path(std::u8string(f.begin(), f.end())), ec);
        files.emplace_back(f.size() > folder.size() ? f.substr(folder.size()) : f, ec ? 0 : size);
    }
    char b[48];
    std::snprintf(b, sizeof b, "%zu,%016llx", files.size(), static_cast<unsigned long long>(b3native::replay::fingerprint(files)));
    return b;
}
std::string music_fingerprint(const std::string& folder) { return music_fingerprint(folder, b3music::list_audio_files(folder)); }
// The live settings the game reads while it runs (date format, speed units, music), latched once per VBlank while a replay is
// recorded or played, so the game reads the same values on the same VBlanks
struct LiveSettings {
    bool on = false;
    std::uint64_t nemesis = 0;   // nemesis: the race's nemesis model (the replay's "nemesis" entry; 0 none)
    int date = 0, music_mode = 0;
    bool photo_row = false;   // photorow1: the pause menu's PHOTO MODE row (a recording without the entry: none, as before)
    std::uint32_t game_mods = 0;   // options3 (game_mods.h): the mask (a recording without the entry: none)
    int units = 0;   // units1: SPEED UNITS (tools/native/speed_units.h)
    int boot_to = 0;   // gamemods1: START AT (tools/native/boot_boost.h; a recording without it: the game's start)
    int boot_profile = -1;   // gamemods1: START AT's profile in the save at the boot (1 / 0; -1: not asked, the save read)
    int idle_pause = 1, long_event_end = 1;   // gamemods1: tools/native/game_limits.h (a recording without them: the game's)
    int takedown_pitch = 0;   // hudmods: TAKEDOWN STREAK PITCH (tools/native/takedown_pitch.h; a recording without it: off)
    int dj_single_event = 0, dj_timing = 0;   // issues #42 / #20 (tools/native/dj_modes.h; a recording without them: the game's)
    int split_music = 0;   // splitmusic: SPLIT SCREEN MUSIC (1) | INTRO MUSIC (2) (tools/native/split_music.h; a recording without it: off)
    int music_volume = 100;   // musicvol1: CUSTOM MUSIC VOLUME (custom_soundtrack.h; host audio only, the game never reads it)
    int music_loudness = 1;   // musicloud: CUSTOM MUSIC LOUDNESS (a recording without it: Even out; sound only)
    std::string music_dir;
    std::string now_playing;   // nowplaying1: a replay's latched track (b3nowplaying::encode; empty: none recorded)
    int race_time = 0;         // todrace: the track page's DAY / NIGHT choice (race_time.h; a recording without it: Default)
    unsigned game_options = 0; // gameopts: GAMEPLAY's options asked for (game_option_rules.h bits; a recording without it: none)
    bool car_viewer_request = false;   // gamemods1: a replay's car viewer request on this VBlank ("car_viewer")
    int shift_up = 0, shift_down = 0;   // gearbox: a replay's SHIFT UP / SHIFT DOWN presses for this VBlank ("shift")
    bool party_moon = false;   // party1: MOON JUMP held (the replay's "party_moon" setting; a recording without it: never)
    int party_crash = 0, party_ai = 0;   // party1: a replay's CRASH / AI DRIVER presses for this VBlank ("party_press" events)
    int replay_presses = 0;   // replayview: a recording's REPLAY presses for this VBlank ("replay")
    int records_presses = 0;  // records3: a recording's RECORDS BOARD presses for this VBlank ("records_board")
    bool race_time_row = false;   // raceopts: SELECT OPTIONS' TIME OF DAY row shown (a recording without the entry: none)
    bool race_weather_row = false;   // condrows: SELECT OPTIONS' WEATHER row shown (a recording without the entry: none)
    unsigned wt_traffic = 2;         // wttraffic: TRAFFIC IN WORLD TOUR (the page's index) | its CHECK << 8 (none: the game's)
    unsigned wt_colours = 0;         // wtcolours: RIVAL COLOURS IN WORLD TOUR | EIGHT COLOURS << 8 (none: Game; a session: Game on both copies)
    unsigned traffic_check = 0;   // trafficcheck: TRAFFIC CHECKING asked for (TcMode; a recording without the entry: off)
    bool heavy_series = false; // heavyseries: SELECT CAR's HEAVYWEIGHTS series offered (a recording without the entry: none)
    // extras: PC SETTINGS > EXTRAS' word (b3settings::extras_bits) latched; a recording without the entry: every extra on,
    // as every build before EXTRAS played (its own entries -- heavy_series, race_opts, ... -- say what it had)
    std::uint32_t extras = b3settings::kExtrasAll;
    std::vector<std::pair<b3host::gaddr, std::uint64_t>> demotes;   // extras: this VBlank's "extra_demote" events (slot, donor)
    bool traffic_series = false;   // trafficseries: SELECT CAR's TRAFFIC series offered (a recording without the entry: none)
    bool title_fast = false;   // titlefast: the title's prompt and Start at once (a recording without the entry: the game's wait)
    bool settings_back = false;   // settingsback: Back keeps a SETTINGS page's changes (a recording without the entry: the
                                  // game's cancel)
    bool crash_ram_fix = false;   // crashramfix: the rammers' flags as retail's (a recording without the entry: the draft's, as
                                  // every build before the fix played them)
    // carstats1 / blinkers1 / rrparts1: CAR STATS, TURN SIGNALS, ROAD RAGE PARTS (a recording without an entry: off, as before they existed)
    bool car_stats = false, turn_signals = false, road_rage_parts = false;
    // tidy160: EXTRA PARTICLES -- its wreck fireball sets a bit of the car's damage block (extra_explosions.h): the game's
    // effects then run, with their own random numbers and sound, so the copies of a session and a replay take the latched
    // value (a recording without the entry: off, as every recording before it; a session: the host's)
    bool extra_particles = false;
};
LiveSettings g_live;
// carstats1 / blinkers1 / rrparts1: the rows the game-side hooks read (the latched values while a replay is recorded or played)
int (*g_car_stats)() = nullptr;
int (*g_turn_signals)() = nullptr;
int (*g_headlight_damage)() = nullptr;   // gh37
int (*g_takedown_camera)() = nullptr;    // takedowncam
// takedowncam: each player's CB3TakedownCameraManager (16 bytes; Update 0x394C30, the start func_00395060 [C decomp]):
// +0x0 the victim's race car, +0x4 the timer (s; -1 idle), +0x8 the attacker's race car index (its player camera
// manager's too), +0xE active. Two of them, at the offline stage logic's +0x20 (CB3OfflineStageLogic::Update 0x395490
// updates [0] and [1]); the stage logic is the current stage's +0x1B4 (the stage 0x51BA88: achievements.h). A logic
// without them (another kind of stage) reads as idle: every field is checked against the race car array.
// takedowncam: the route's AI lane network for Revenge's lane cameras (the establishing shot's width test and camera car,
// the orbiting cameras' lane frame), once per route while the row is on: gWorld +0x2C the CB3AILane array (8 bytes
// each, the lane's data at +4), 0x64D358 the lane count, 0x64D354 the node array (16-byte xyz). A lane's data: +0x0 its
// rungs (u16 pairs of node indices; segment s runs from rung s to rung s + 1), +0x8 its segment records (10 bytes: +3
// the type flags (& 7: the segment's kind), +4 / +5 the neighbour lanes, +6 / +8 their segments), +0xC the segment count,
// +0xE looping [C decomp: GetWidth 0x147C10, GetSidePosition 0x146880, LaneIsDriveable 0x148D60]. Read only.
// (sent once a race's stage logic is up; keyed on the route's id -- 0x64D370, the hard-coded track list's 64-bit id --
// with the lane array's place and count, so another route at the same addresses is sent again)
void publish_lane_network() {
    using b3host::load;
    constexpr b3host::gaddr kLanes = 0x00522660u + 0x2Cu, kLaneCount = 0x0064D358u, kNodes = 0x0064D354u, kRouteId = 0x0064D370u;
    constexpr std::uint32_t kMaxSegments = 0x4000;   // (a lane's segments read at most: a bad count never runs away)
    static b3host::gaddr last_nodes = 0, last_first = 0;
    static std::int32_t last_count = -1;
    static std::uint64_t last_route = 0;
    const std::int32_t count = load<std::int32_t>(kLaneCount);
    const b3host::gaddr nodes = load<std::uint32_t>(kNodes) & 0x01FFFFFFu;
    const b3host::gaddr first = count > 0 ? load<std::uint32_t>(kLanes + 4u) & 0x01FFFFFFu : 0;
    const std::uint64_t route = load<std::uint64_t>(kRouteId);
    if (count == last_count && nodes == last_nodes && first == last_first && route == last_route) return;
    last_count = count, last_nodes = nodes, last_first = first, last_route = route;
    std::vector<std::uint8_t> lanes;
    std::uint32_t max_node = 0;
    const int n = count > 0 && count <= 512 && nodes ? count : 0;
    auto put16 = [&](std::uint16_t v) { lanes.push_back(std::uint8_t(v)); lanes.push_back(std::uint8_t(v >> 8)); };
    for (int i = 0; i < n; ++i) {
        const b3host::gaddr d = load<std::uint32_t>(kLanes + 8u * std::uint32_t(i) + 4u) & 0x01FFFFFFu;
        const std::uint16_t segs = d ? std::uint16_t(std::min<std::uint32_t>(load<std::uint16_t>(d + 0xCu), kMaxSegments)) : 0;
        const std::uint8_t loops = d ? load<std::uint8_t>(d + 0xEu) : 0;
        const std::uint16_t rungs = segs == 0 ? 0 : loops ? segs : std::uint16_t(segs + 1);
        if (lanes.size() + 4 + 4u * rungs + 8u * segs + 16 > b3live::kHostLanesMax) {   // (the record's room: no more lanes)
            std::printf("native_play: takedown camera: the AI lanes stop at lane %d of %d (the record's room)\n", i, n);
            break;
        }
        put16(segs);
        lanes.push_back(loops);
        lanes.push_back(0);
        if (segs == 0) continue;
        const b3host::gaddr r = load<std::uint32_t>(d + 0x0u) & 0x01FFFFFFu, g = load<std::uint32_t>(d + 0x8u) & 0x01FFFFFFu;
        for (std::uint32_t k = 0; k < rungs; ++k)
            for (std::uint32_t e = 0; e < 2; ++e) {
                const std::uint16_t v = load<std::uint16_t>(r + 4u * k + 2u * e);
                max_node = std::max<std::uint32_t>(max_node, v);
                put16(v);
            }
        for (std::uint32_t k = 0; k < segs; ++k) {
            const b3host::gaddr q = g + 10u * k;
            lanes.push_back(load<std::uint8_t>(q + 3u));
            lanes.push_back(load<std::uint8_t>(q + 4u));
            lanes.push_back(load<std::uint8_t>(q + 5u));
            lanes.push_back(0);
            put16(load<std::uint16_t>(q + 6u));
            put16(load<std::uint16_t>(q + 8u));
        }
    }
    const std::uint32_t node_count = n ? max_node + 1 : 0;
    std::vector<std::uint8_t> rec(16 + 12 * std::size_t(node_count));
    for (std::uint32_t k = 0; k < node_count; ++k)
        for (std::uint32_t c = 0; c < 3; ++c) {
            const float f = load<float>(nodes + 16u * k + 4u * c);
            std::memcpy(rec.data() + 16 + 12 * k + 4 * c, &f, 4);
        }
    rec.insert(rec.end(), lanes.begin(), lanes.end());
    rec.resize((rec.size() + 15) & ~std::size_t(15));
    std::printf("native_play: takedown camera: the route's AI lanes, %d lanes, %u nodes (%zu bytes)\n", n, node_count, rec.size());
    std::fflush(stdout);
    b3gv_native::set_lane_network(rec, std::uint32_t(n), node_count);
}
// a race car's current AI lane as an index into gWorld +0x2C's lanes and its segment (+0x18B4 the CB3AILane*, +0x18B8 the
// segment: CB3RaceCar's call of CB3AILane::UpdateCurrentAILaneSegment, func_00152770 [C decomp]); 0xFFFF none
b3gv_native::TakedownLane race_car_lane(b3host::gaddr car) {
    using b3host::load;
    constexpr b3host::gaddr kLanes = 0x00522660u + 0x2Cu, kLaneCount = 0x0064D358u;
    b3gv_native::TakedownLane r;
    const b3host::gaddr lane = load<std::uint32_t>(car + 0x18B4u) & 0x01FFFFFFu;
    const std::int32_t count = load<std::int32_t>(kLaneCount);
    if (lane < kLanes || (lane - kLanes) % 8u != 0 || (lane - kLanes) / 8u >= std::uint32_t(std::max(count, 0))) return r;
    r.lane = std::uint16_t((lane - kLanes) / 8u);
    r.seg = load<std::uint16_t>(car + 0x18B8u);
    return r;
}
void publish_takedown_managers() {
    {   // the race cars crashing (+0x18EA, the test CB3TakedownCameraManager::Update makes)
        std::uint8_t mask = 0;
        for (std::uint32_t i = 0; i < 8; ++i)
            if (b3host::load<std::uint8_t>(0x0064D3B0u + 0x27D0u * i + 0x18EAu) != 0) mask |= std::uint8_t(1u << i);
        b3gv_native::set_race_cars_crashing(mask);
    }
    using b3host::load;
    constexpr b3host::gaddr kCurrentStage = 0x0051BA88u, kCars = 0x0064D3B0u;
    constexpr std::uint32_t kCarSize = 0x27D0u;
    const b3host::gaddr stage = load<std::uint32_t>(kCurrentStage) & 0x01FFFFFFu;
    const b3host::gaddr logic = stage ? load<std::uint32_t>(stage + 0x1B4u) & 0x01FFFFFFu : 0;
    if (logic) publish_lane_network();   // (in a race: its lanes are up)
    for (int p = 0; p < 2; ++p) {
        bool active = false;
        float timer = -1.0f;
        std::uint32_t victim = 0, attacker = 0;
        if (logic) {
            const b3host::gaddr m = logic + 0x20u + 16u * std::uint32_t(p);
            const std::uint32_t v = load<std::uint32_t>(m);
            const std::int32_t idx = load<std::int32_t>(m + 0x8u);
            timer = load<float>(m + 0x4u);
            active = load<std::uint8_t>(m + 0xEu) == 1 && idx >= 0 && idx < 8 && v >= kCars && v < kCars + 8u * kCarSize &&
                     (v - kCars) % kCarSize == 0 && std::isfinite(timer) && timer >= 0.0f;
            if (active) victim = v, attacker = kCars + kCarSize * std::uint32_t(idx);
        }
        // the takedown's kind, latched as the camera starts (the stage logic's OnTakedown has just scored it): the
        // attacker's CB3ScoreBonus is inline at the race car's +0x11E4 (its +0x148 the car) and its OnTakedown 0x368680
        // [C decomp] sets +0x12C (car +0x1310) to the signature takedown's index (events 0xAF..0xC2), else -1 -- the
        // field func_00395060 tests to send the camera event 0xB, not 9 -- and +0x6 (car +0x11EA) non-zero for a
        // revenge takedown (event 0xA7)
        static bool was[2] = {false, false};
        static std::uint8_t kind[2] = {0, 0};
        static std::uint32_t linger_victim[2] = {0, 0}, linger_attacker[2] = {0, 0};
        static int linger[2] = {0, 0};
        static int logged = 0;
        if (active && !was[p]) {
            const std::int32_t signature = load<std::int32_t>(attacker + 0x1310u);
            const std::uint8_t revenge = load<std::uint8_t>(attacker + 0x11EAu);
            kind[p] = signature != -1 ? 2 : revenge != 0 ? 1 : 0;
            if (logged++ < 40) {   // (checks: each takedown camera as it starts)
                // (the victim's +0x15BC: its crash started on a world polygon with surface bit 0x8000, B3's signature
                // surfaces -- CB3RaceCarPhysics::DoDrivingWorldCollision [C decomp] -- logged to catch a real one)
                std::printf("native_play: takedown camera: player %d's %s, victim race car %u (signature %d, revenge %u, victim's "
                            "signature surface %u)\n", p + 1, kind[p] == 2 ? "signature takedown" : kind[p] == 1 ? "revenge takedown" : "takedown",
                            (victim - kCars) / kCarSize, signature, revenge, load<std::uint8_t>(victim + 0x15BCu));
                std::fflush(stdout);
            }
        }
        // after the game's end, 120 VBlanks more of the two cars and their lanes (active 0): Revenge's revenge takedown runs
        // 5.55 s, past B3's 4.8 s (drawn only, on the game's race camera by then)
        if (active) linger_victim[p] = victim, linger_attacker[p] = attacker, linger[p] = 120;
        else if (was[p] == false && linger[p] > 0) --linger[p];
        was[p] = active;
        const bool shown = active || linger[p] > 0;
        const std::uint32_t sv = active ? victim : shown ? linger_victim[p] : 0, sa = active ? attacker : shown ? linger_attacker[p] : 0;
        b3gv_native::set_takedown(p, active, timer, sv, sa, shown ? kind[p] : 0, shown ? race_car_lane(sv) : b3gv_native::TakedownLane{},
                                  shown ? race_car_lane(sa) : b3gv_native::TakedownLane{});
    }
}
int (*g_road_rage_parts)() = nullptr;
int (*g_extra_particles)() = nullptr;   // extraparticles (a graphics row: read live, drawn only)
int (*g_nemesis_row)() = nullptr;       // nemesis: CAR > RIVALS > NEMESIS
// gamemods1: START AT main menu: the active save holds profile `slot` (profile-N.sav, else the older profile-N folder)
bool start_at_profile_in_save(int slot) {
    const auto root = b3io::getenv("B3NATIVE_SAVES_ROOT");
    if (!root) return false;
    const std::filesystem::path base = b3io::u8path(*root);
    const int n = b3native::save::read_active_slot(base);
    std::filesystem::path f = base / ("profile-" + std::to_string(n) + ".sav");
    std::error_code ec;
    if (!std::filesystem::exists(f, ec)) f = base / ("profile-" + std::to_string(n));
    const auto profiles = b3native::save::read_profile_stats(f);
    if (!profiles) return false;
    for (const auto& p : *profiles) if (p.index == slot) return true;
    return false;
}
bool car_stats_on() { return g_live.on ? g_live.car_stats : g_car_stats && g_car_stats() != 0; }
bool turn_signals_on() { return g_live.on ? g_live.turn_signals : g_turn_signals && g_turn_signals() != 0; }
bool road_rage_parts_on() { return g_live.on ? g_live.road_rage_parts : g_road_rage_parts && g_road_rage_parts() != 0; }
bool extra_particles_on() { return g_live.on ? g_live.extra_particles : g_extra_particles && g_extra_particles() != 0; }   // (tidy160: latched)
bool nemesis_on() { return g_playing_replay ? g_live.nemesis != 0 : g_nemesis_row && g_nemesis_row() != 0; }
int (*g_photo_row)() = nullptr;   // photorow1: b3r_photo_row
int (*g_game_mods)() = nullptr;   // options3: b3r_game_mods
std::uint32_t game_mods_wanted() { return g_game_mods ? std::uint32_t(g_game_mods()) : 0u; }
// B3_PHOTO_ROW=0|1 overrides PC SETTINGS > GAME > INTERFACE > PHOTO MODE IN PAUSE MENU (the golden runs set 0: the game's own menu);
// no renderer: no row
bool photo_row_wanted() {
    if (const char* e = std::getenv("B3_PHOTO_ROW"); e && (e[0] == '0' || e[0] == '1') && !e[1]) return e[0] == '1';
    return g_photo_row && g_photo_row() != 0;
}
// trafficcheck (traffic_check.h): TRAFFIC CHECK (2 PLAYERS) asked for now (TcMode): $B3NATIVE_TRAFFIC_CHECK (0 / 1 / 2), else
// the setting (no renderer: off)
int (*g_traffic_check)() = nullptr;   // b3r_traffic_check
// wttraffic: EXTRAS > WORLD TOUR's two rows as one word (the page's TRAFFIC index | TRAFFIC CHECK << 8; 2: the game's):
// $B3NATIVE_WT_TRAFFIC="<index>,<check>" (tests, live runs only), else the setting
int (*g_wt_traffic)() = nullptr;   // b3r_wt_traffic
unsigned wt_traffic_wanted() {
    if (const char* e = std::getenv("B3NATIVE_WT_TRAFFIC"); e && *e) {
        unsigned t = 2, c = 0;
        std::sscanf(e, "%u,%u", &t, &c);
        return std::min(t, 6u) | std::min(c, 2u) << 8;   // (bumper: 6 Bumper to bumper)
    }
    return g_wt_traffic ? unsigned(g_wt_traffic()) & 0x307u : 2u;
}
// wttraffic: a World Tour race event on now the two rows apply to: World Tour's one-player stage (+0x1B8 0x0051B928, game
// type 0), not a Crash event (CB3Game::IsCrashMode 0x131E40) nor an event that gives the car (CB3MenuChoices +0x118's
// event, its +8 == 2: SELECT CAR opens on that car, func_00310200)
bool wt_tour_stage() {   // (World Tour's one-player stage current: guest loads only)
    return (b3host::load<std::uint32_t>(0x0051BA88u) & 0x01FFFFFFu) == 0x0051AD00u &&
           (b3host::load<std::uint32_t>(0x0051AD00u + 0x1B8u) & 0x01FFFFFFu) == 0x0051B928u && b3host::load<std::int32_t>(0x01E900B0u + 4u) == 0;
}
bool wt_traffic_race() {
    if (!wt_tour_stage()) return false;
    const std::uint32_t ev = b3host::load<std::uint32_t>(0x01E900B0u + 0x118u) & 0x01FFFFFFu;
    if (ev && b3host::load<std::int32_t>(ev + 8u) == 2) return false;
    return (b3host::call_guest<int>(0x00131E40u, 0x004EE040u) & 0xFF) == 0;
}
unsigned g_wt_race_traffic = 2;   // wttraffic: the World Tour race's, latched at its first sight (2: the game's)
unsigned traffic_check_wanted() {
    const int e = b3native::TrafficCheck::env_override();
    if (e >= 0) return unsigned(e);
    return g_traffic_check ? b3native::traffic_check_normal(unsigned(g_traffic_check())) : 0u;
}
// gameopts (game_options.h): GAMEPLAY's options asked for now: $B3NATIVE_GAME_OPTIONS (the word, 0..8191), else the setting
// (no renderer: none)
int (*g_game_options)() = nullptr;   // b3r_game_options
unsigned game_options_wanted() {
    const unsigned e = b3native::GameOptions::env_override();
    if (e != ~0u) return e;
    return g_game_options ? b3native::game_options_normal(unsigned(g_game_options())) : 0u;
}
// extras (PC SETTINGS > EXTRAS; b3settings::extras_bits): the word asked for now. $B3NATIVE_EXTRAS ("all", or the word as a
// number: the tests' and the golden runs' switch), else the setting (no renderer: 0, the game as it shipped)
int (*g_extras)() = nullptr;   // b3r_extras
// The EXTRAS word a test gives: "all" (settings.h kExtrasAll), "all+<word>" (custcars: "all" and those bits, e.g. a row
// "all" leaves out), or a word
std::uint32_t extras_word(const char* w) {
    if (std::strncmp(w, "all", 3) == 0 && (w[3] == 0 || w[3] == '+'))
        return (b3settings::kExtrasAll | (w[3] ? std::uint32_t(std::strtoul(w + 4, nullptr, 0)) : 0u)) & b3settings::kExtrasMask;
    return std::uint32_t(std::strtoul(w, nullptr, 0)) & b3settings::kExtrasMask;
}
std::uint32_t extras_wanted() {
    // B3NATIVE_EXTRAS_AT=<vblank>:<word> (tests: an extra switched off or on mid-session, with something remembered)
    if (const char* e = std::getenv("B3NATIVE_EXTRAS_AT"); e && *e) {
        unsigned long long at = 0;
        char w[24] = {};
        if (std::sscanf(e, "%llu:%23s", &at, w) == 2 && b3native::platform::vblank_count() >= at) return extras_word(w);
    }
    if (const char* e = std::getenv("B3NATIVE_EXTRAS"); e && *e) return extras_word(e);
    return g_extras ? std::uint32_t(g_extras()) & b3settings::kExtrasMask : 0u;
}
// The word in effect: a replay's latched one, else the one asked for
std::uint32_t extras_now() { return g_live.on ? g_live.extras : extras_wanted(); }
// An extra on now: its own switch first (`env` 0: off, 1: on -- comparisons and tests), else its bit. While a replay is
// recorded or played (g_live.on) the switch is ignored: only B3NATIVE_EXTRAS and the settings make the recorded word
bool extra_on(std::uint32_t bit, const char* env) {
    if (!g_live.on && env)
        if (const char* e = std::getenv(env); e && (e[0] == '0' || e[0] == '1') && !e[1]) return e[0] == '1';
    return (extras_now() & bit) != 0;
}
// extras: NIGHT / RAIN IN WORLD TOUR -- World Tour's own event requests (CB3MenuChoices::RequestNewGameMode 0x30D1B0,
// every mode's request, leaving the one-player stage World Tour's, +0x1B8 0x0051B928, from the World Tour menu), so a
// load is one of its events only after one: noted here, cleared by any other mode's request and on the main menu and
// the title (a later attract demo, two-player race or online load never matches a stale stage record)
struct WorldTourRequest {
    using Entry = void (*)(const b3host::CallArgs&, b3host::CallResult&);
    static inline Entry next = nullptr;
    static inline bool asked = false;
    static void request(const b3host::CallArgs& a, b3host::CallResult& r) {
        next(a, r);
        asked = b3host::load<std::int32_t>(0x01E900B0u + 4u) == 0 && b3host::load<std::uint32_t>(0x0051AD00u + 0x1B8u) == 0x0051B928u;
    }
    static bool install(b3native::HookTable& hooks) {
        std::string error;
        std::vector<b3native::Hook> specs = {{0x0030D1B0u, b3native::HookLayer::kPort, &request, &next}};
        if (!hooks.install("port:world_tour_request", specs, &error)) {
            std::fprintf(stderr, "native_play: world tour request: %s\n", error.c_str());
            return false;
        }
        return true;
    }
};
// perf 3.7 (dev, 2026-12-22): B3_TIME_FUNCS=<hex>[,<hex>...] (up to 6 guest functions) -- the wall time of each one's
// outermost calls (steady clock; a call inside another of its own is part of the outer), on the port layer of the hook
// table; printed at the end with B3_VU0_TIME's table, the game thread's CPU beside it. What a function costs where it
// runs, for checking the gains claimed for the payload levels and the builds. Off: nothing installed.
struct FuncTimers {
    using Entry = void (*)(const b3host::CallArgs&, b3host::CallResult&);
    static constexpr int kMax = 6;
    static inline Entry next[kMax] = {};
    static inline b3host::gaddr addr[kMax] = {};
    static inline std::uint64_t ns[kMax] = {}, calls[kMax] = {};
    static inline int depth[kMax] = {}, n = 0;
    static inline std::chrono::steady_clock::time_point t0[kMax];
    template <int K> static void fn(const b3host::CallArgs& a, b3host::CallResult& r) {
        if (depth[K]++ == 0) t0[K] = std::chrono::steady_clock::now();
        next[K](a, r);
        if (--depth[K] == 0) {
            ns[K] += static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0[K]).count());
            ++calls[K];
        }
    }
    static bool install(b3native::HookTable& hooks) {
        const char* e = std::getenv("B3_TIME_FUNCS");
        if (!e || !*e) return true;
        static constexpr Entry fns[kMax] = {&fn<0>, &fn<1>, &fn<2>, &fn<3>, &fn<4>, &fn<5>};
        std::vector<b3native::Hook> specs;
        for (const char* c = e; *c && n < kMax;) {
            char* end = nullptr;
            const unsigned long v = std::strtoul(c, &end, 16);
            if (end == c) break;
            addr[n] = static_cast<b3host::gaddr>(v);
            specs.push_back({addr[n], b3native::HookLayer::kPort, fns[n], &next[n]});
            ++n;
            c = *end == ',' ? end + 1 : end;
        }
        std::string error;
        if (!hooks.install("port:time_funcs", specs, &error)) {
            std::fprintf(stderr, "native_play: B3_TIME_FUNCS: %s\n", error.c_str());
            return false;
        }
        return true;
    }
    static void report() {
        for (int k = 0; k < n; ++k)
            std::printf("native_play: time func %08X: %.3f s, %llu outermost calls, %.0f ns each\n", static_cast<unsigned>(addr[k]), ns[k] * 1e-9,
                        static_cast<unsigned long long>(calls[k]), calls[k] ? double(ns[k]) / double(calls[k]) : 0.0);
    }
};
// heavyseries (heavy_race.h): the HEAVYWEIGHTS series on SELECT CAR for Single Event races (EXTRAS; B3NATIVE_HEAVY_SERIES)
bool heavy_series_wanted() { return extra_on(b3settings::kExtraHeavyweights, "B3NATIVE_HEAVY_SERIES"); }
// trafficseries (traffic_cars.h): the TRAFFIC series on SELECT CAR (EXTRAS; B3NATIVE_TRAFFIC_SERIES)
bool traffic_series_wanted() { return extra_on(b3settings::kExtraTrafficSeries, "B3NATIVE_TRAFFIC_SERIES"); }
// customseries (extra_cars.h): the CUSTOM / BETA series on SELECT CAR when their folder has a car (EXTRAS, read at the
// start; B3NATIVE_CUSTOM_SERIES for both)
bool custom_series_wanted() { return extra_on(b3settings::kExtraCustomCars, "B3NATIVE_CUSTOM_SERIES"); }
bool beta_series_wanted() { return extra_on(b3settings::kExtraBetaCars, "B3NATIVE_CUSTOM_SERIES"); }
// titlefast (title_fast.h): the title's prompt and Start without the game's wait; B3NATIVE_TITLE_FAST=0: the game's
bool title_fast_wanted() { return b3native::TitleFast::requested(); }
// settingsback (settings_back.h): SETTINGS BACK BUTTON: $B3NATIVE_SETTINGS_BACK (0 / 1), else the setting (no renderer: Keep
// changes, the default)
int (*g_settings_back)() = nullptr;   // b3r_settings_back
bool settings_back_wanted() {
    if (const int e = b3native::settings_back_env(); e >= 0) return e == 1;
    return g_settings_back ? g_settings_back() != 0 : true;
}
std::string g_text_identity;   // twoplayer review: what the language settings decide (the plan's self-check; its parts below)
// eudisc (lead-approved): each player keeps their own text and DJ: the session identity carries them as info only (sent, not
// compared: measured, the game's state is the same with another language's text and DJ but for the race cars' driver-name
// string and the camera, which the session hash leaves out), the disc part compared
std::string g_text_language, g_text_voices;
std::atomic<bool> g_restart{false};   // nextstart: APPLY AND RESTART asked (the run ends, then relaunch.h)
int g_restart_boot_to = 0;             // START AT when it was asked
std::atomic<bool> g_replay_paused{false};   // the viewer paused a replay (the stall watchdog then waits)
std::atomic<bool> g_focus_held{false};    // the window lost the focus and the game holds (the stall watchdog then waits)
// online: the set two players of one game must share -- its mods (b3mod::online_mod_set) and, for each gameplay code mod,
// its settings' values: a host and a joiner whose values differ would play two games. Told to the platform again when a
// value changes (offline: online and in a session the changes are dropped). No gameplay code mod with settings: the
// set's hash as the mods alone give it
void publish_online_mod_set(const b3mod::Overlay& overlay, const b3mod::LiveSettings* settings) {
    const b3mod::OnlineModSet oms = b3mod::online_mod_set(overlay.mods());
    std::string lines;
    if (settings)
        for (const b3mod::SettingRow& row : settings->rows())
            for (const b3mod::ActiveMod& m : overlay.mods())
                if (m.id == row.mod && m.code.present && m.code.gameplay) lines += "set " + row.qualified() + " " + b3mod::value_text(row, row.value) + "\n";
    std::uint64_t h = oms.hash;
    if (h && !lines.empty()) {
        const std::string t = b3mod::hex64(oms.hash) + "\n" + lines;
        h = b3mod::fnv1a64(t.data(), t.size());
    }
    std::string names;
    for (const std::string& n : oms.names) names += (names.empty() ? "" : ", ") + n;
    static std::uint64_t said = 0;
    b3native::platform::online_set_mods(h, names);
    if (h && h != said) std::printf("native_play: mods: online set %s (%s)%s\n", b3mod::hex64(h).c_str(), names.c_str(), lines.empty() ? "" : " with its gameplay settings");
    said = h;
}

// media1 (replay_card.h): the throwaway replay card removed on Ctrl+C / a terminate request. POSIX (sigterm1): the first
// signal ends the run as QUIT GAME does (stop_signal.h), the card going with replay_card_guard; a second one ends the
// process at once, after card_signal_cleanup removes the card's known files and its folder with unlink / rmdir
// (async-signal-safe; paths kept beforehand). Windows: the console control handler runs on a thread of its own: remove_all, then the
// default handler ends the process. The backups/ folder a save makes: its files removed with getdents64 on Linux (no
// allocation); elsewhere it is left. Anything left (that folder, a kill) goes at the next start.
std::filesystem::path g_card_dir_path;
#ifndef _WIN32
char g_card_dir[1024];
char g_card_backups[1100];
char g_card_files[5][1100];
int g_card_nfiles = 0;
void card_signal_backups() {
#ifdef __linux__
    const int fd = open(g_card_backups, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) return;
    alignas(8) char buf[4096];
    for (;;) {
        const long n = syscall(SYS_getdents64, fd, buf, sizeof buf);
        if (n <= 0) break;
        for (long off = 0; off < n;) {   // struct linux_dirent64: d_ino 8, d_off 8, d_reclen 2, d_type 1, d_name
            unsigned short reclen;
            std::memcpy(&reclen, buf + off + 16, sizeof reclen);
            const char* name = buf + off + 19;
            if (!(name[0] == '.' && (!name[1] || (name[1] == '.' && !name[2])))) unlinkat(fd, name, 0);
            off += reclen;
        }
    }
    close(fd);
#endif
    rmdir(g_card_backups);
}
extern "C" void card_signal_cleanup() {
    for (int k = 0; k < g_card_nfiles; ++k) unlink(g_card_files[k]);
    card_signal_backups();
    rmdir(g_card_dir);
}
#else
BOOL WINAPI card_ctrl(DWORD) {
    std::error_code ec;
    std::filesystem::remove_all(g_card_dir_path, ec);
    return FALSE;
}
#endif
void install_card_signals(const std::filesystem::path& dir, const std::filesystem::path& profile) {
    g_card_dir_path = dir;
#ifndef _WIN32
    const std::string d = dir.string();
    if (d.size() >= sizeof g_card_dir) return;
    std::memcpy(g_card_dir, d.c_str(), d.size() + 1);
    for (const std::string& f : {profile.string(), profile.string() + ".bak", profile.string() + ".tmp", profile.string() + ".unfinished",
                                 (dir / "active-slot.txt").string()})
        if (f.size() < sizeof g_card_files[0]) std::memcpy(g_card_files[g_card_nfiles++], f.c_str(), f.size() + 1);
    if (const std::string b = (dir / "backups").string(); b.size() < sizeof g_card_backups) std::memcpy(g_card_backups, b.c_str(), b.size() + 1);
    b3native::stop_signal::set_last(card_signal_cleanup);   // sigterm1: the handler is stop_signal's (main's start)
#else
    (void)profile;
    SetConsoleCtrlHandler(card_ctrl, TRUE);
#endif
}
bool process_alive(std::uint64_t pid) {
#ifndef _WIN32
    return pid <= 0x7FFFFFFFull && (kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM);
#else
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
    if (!h) return GetLastError() == ERROR_ACCESS_DENIED;
    DWORD code = 0;
    const bool alive = GetExitCodeProcess(h, &code) && code == STILL_ACTIVE;
    CloseHandle(h);
    return alive;
#endif
}
std::uint64_t own_pid() {
#ifndef _WIN32
    return static_cast<std::uint64_t>(getpid());
#else
    return static_cast<std::uint64_t>(GetCurrentProcessId());
#endif
}

// What the pad model was given (the check that keys reach set_pad_sample)
struct PadLog {
    std::uint64_t set = 0, non_neutral = 0, changes = 0;
    std::uint64_t first_non_neutral = 0;
    std::array<unsigned char, 32> last{}, first_bytes{};
};

}  // namespace

// lane-noise (2026-11-11): B3NATIVE_GDB_WATCH's hand-over to gdb (tools/native/ram_watch.sh breaks here and sets a
// hardware watchpoint on `host`): one call per watched guest word, at the chosen VBlank
extern "C" __attribute__((noinline, used)) void b3np_gdb_watch(void* host, unsigned guest) { asm volatile("" : : "r"(host), "r"(guest) : "memory"); }

// save1: the SETTINGS page's SAVES tab (src/b3replay/pcpage.h SaveHooks), on the card's profile (save_store.h)
static int save_info(char* folder, int n) {
    b3native::save::ProfileCard* c = b3native::platform::sif::save_profile_card();
    if (!c || n <= 0) return 0;
    std::snprintf(folder, static_cast<std::size_t>(n), "%s", c->root().string().c_str());
    return c->slot();
}
static void save_request(int kind, const char* path) {
    if (b3native::save::ProfileCard* c = b3native::platform::sif::save_profile_card(); c && path)
        c->post(kind == 1 ? b3native::save::ProfileCard::Request::kExport : b3native::save::ProfileCard::Request::kImport, path);
}
static int save_status(char* text, int n) {
    b3native::save::ProfileCard* c = b3native::platform::sif::save_profile_card();
    if (!c || n <= 0) return 0;
    {   // playerpath: a write the game has waited on for more than kSavingNoticeMs: "SAVING..." in the bubble
        static std::int64_t told = 0;
        const std::int64_t since = b3native::CardService::writing_since_ns().load(std::memory_order_relaxed);
        const std::int64_t now = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        if (since && since != told && now - since > std::int64_t(b3native::save::ProfileCard::kSavingNoticeMs) * 1000000) {
            told = since;
            c->announce_saving();
        }
    }
    const auto st = c->status();
    std::snprintf(text, static_cast<std::size_t>(n), "%s", st.text.c_str());
    return static_cast<int>(st.serial);
}

// robust (the checks of the stop paths: tools/native/unclean_check.sh), --strict only: B3NATIVE_TEST_STOP=
//   throw:<VBlank>   the game's thread ends on a std::exception there
//   hang:<VBlank>    the feed closed there (as a closed window ends the renderer), then the game's thread never returns
//   slowquit:<ms>    the game ends as usual, the feed closed, then its thread takes <ms> more on its way out (a save on a
//                    slow disk after the window closed: never taken for a hang)
//   early            the mods' files stop the program before the renderer has started (an exception nothing catches)
// With an explicit --settings in the renderer's arguments, an offscreen run then keeps run_state.ini beside it as a window
// run does (the start's mark, the clean end), so a check sees what the launcher and the next start would.
struct TestStop {
    std::string kind;
    std::uint64_t at = 0;
};
static TestStop g_test_stop;
static std::string g_stop_box_lang;   // robust: the player's LANGUAGE for the stop paths' boxes (start_words.h; "": English)
// the renderer's --settings file in its arguments ("" none)
static std::string settings_in(const std::string& render_args) {
    const std::size_t at = render_args.find("--settings ");
    if (at == std::string::npos) return {};
    std::size_t b = at + 11;
    while (b < render_args.size() && render_args[b] == ' ') ++b;
    std::size_t e = b;
    while (e < render_args.size() && render_args[e] != ' ') ++e;
    return render_args.substr(b, e - b);
}

// test builds: a problem the player must see (a window run): stderr (the run log) and a message box -- Windows'
// own; elsewhere SDL's, from the renderer library's SDL (when it loads)
static void tell_user(const std::string& title, const std::string& text, const std::string& exe_dir) {
    std::fprintf(stderr, "native_play: %s: %s\n", title.c_str(), text.c_str());
    std::fflush(stderr);
#ifdef _WIN32
    (void)exe_dir;
    auto wide = [](const std::string& s) {
        std::wstring w(static_cast<std::size_t>(MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0)), L'\0');
        if (!w.empty()) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), static_cast<int>(w.size()));
        while (!w.empty() && w.back() == L'\0') w.pop_back();
        return w;
    };
    MessageBoxW(nullptr, wide(text).c_str(), wide("Burnout 3 - " + title).c_str(), MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
#else
    using Box = bool (*)(std::uint32_t, const char*, const char*, void*);
    // robust2: the SDL3 the package carries beside native_play first (a bare name is not looked for in the program's
    // folder on macOS, so a renderer that failed to load showed no box there), then the renderer's, then the system's
#ifdef __APPLE__
    const std::string libs[] = {exe_dir + "/libSDL3.0.dylib", exe_dir + "/../Frameworks/libSDL3.0.dylib", exe_dir + "/libb3render.so",
                                "@executable_path/libSDL3.0.dylib", "libSDL3.0.dylib", "libSDL3.dylib"};
#else
    const std::string libs[] = {exe_dir + "/libSDL3.so.0", exe_dir + "/libb3render.so", "libSDL3.so.0"};
#endif
    for (const std::string& l : libs)
        if (void* h = dlopen(l.c_str(), RTLD_NOW | RTLD_LOCAL))
            if (auto box = reinterpret_cast<Box>(dlsym(h, "SDL_ShowSimpleMessageBox"))) {
                box(0x10u /* SDL_MESSAGEBOX_ERROR */, ("Burnout 3 - " + title).c_str(), text.c_str(), nullptr);
                return;
            }
#endif
}

// langfix: the boxes below in the player's LANGUAGE (start_words.h), short: what they leave out (a hash, a reason
// from a library) is in the log, written there before the box. The language: the one the run settled on when it is
// known (a two-player session's host's too), else pc_settings.ini's; none chosen: the disc's own once the game data is
// known (g_box_game: a Japanese or European disc's, as the game's PC SETTINGS page does), else English. Nothing in
// finding it stops a box: whatever throws, English.
// (review: once settled -- English too -- no file is read; a stop path never reads: box_language.h)
static std::string g_box_game;   // the game data folder or image, once the run has it
static b3native::BoxLanguage g_box_lang;
static std::string box_language(bool stop_path = false) noexcept {
    return g_box_lang.get(stop_path, [] {
        b3settings::Settings ls;
        b3settings::load_file(b3io::u8string(b3native::save::user_data_dir() / "pc_settings.ini"), ls);
        std::string lang = b3asset::language::normalise(ls.language);
        if (lang.empty() && !g_box_game.empty()) lang = b3asset::language::normalise(b3asset::language::disc_default(b3io::u8path(g_box_game)));
        return lang;
    });
}
// The box's "the game's log has the details" line, with the log's path: only when this run writes one (else nothing)
static std::string log_details(const std::string& lang) {
    return b3native::runlog::logging() ? "\n\n" + b3native::start_word_f(b3native::StartWord::kLogDetails, lang, {b3native::runlog::state().path})
                                       : std::string();
}
// Up to three names, then "and {} more" (the box stays short)
static std::string name_list(const std::vector<std::string>& names, const std::string& lang) {
    std::string out;
    for (std::size_t k = 0; k < names.size() && k < 3; ++k) out += (k ? ", " : "") + names[k];
    if (names.size() > 3) out = b3native::start_word_f(b3native::StartWord::kAndMore, lang, {out, std::to_string(names.size() - 3)});
    return out;
}
// The stop box's words: the sentence; with no run log, the error in English on one line under it (stop_detail.h: so the
// player has something to pass on; with a log it is there, written before the box); the mods' note; the bug-report line
// (a log promised only when the run writes one); the log's place. Nothing read: the environment's home and user only.
static std::string stop_box_text(const std::string& lang, const std::string& error, const std::string& mods_note) {
    using SW = b3native::StartWord;
    const bool log = b3native::runlog::logging();
    std::string t = b3native::start_word(SW::kStopError, lang);
    if (!log && !error.empty()) {
        const char* home = std::getenv("HOME");
        if (!home || !*home) home = std::getenv("USERPROFILE");
        const char* user = std::getenv("USER");
        if (!user || !*user) user = std::getenv("USERNAME");
        t += "\n" + b3native::stop_detail(error, home ? home : "", user ? user : "");
    }
    if (!mods_note.empty()) t += "\n\n" + mods_note;
    t += "\n\n" + b3native::start_word(log ? SW::kStopBugReport : SW::kStopBugReportNoLog, lang);
    if (log) t += "\n\n" + b3native::start_word_f(SW::kRunLog, lang, {b3native::runlog::state().path});
    return t;
}

// What became of a save the game could not write at its end (the profile card's flush_at_exit): still being saved (the
// last complete one kept), or not written, with the copy the launcher's Saves page offers when one was made
static std::string save_exit_words(const std::string& lang) {
    const b3native::save::ProfileCard* p = b3native::platform::sif::save_profile_card();
    if (p && p->exit_unfinished()) return b3native::start_word(b3native::StartWord::kSaveStillSaving, lang);
    std::string out = b3native::start_word(b3native::StartWord::kSaveNotWritten, lang);
    if (p && !p->exit_copy().empty()) out += " " + b3native::start_word(b3native::StartWord::kSaveCopyKept, lang);
    return out;
}
// A box from the start's words. `more`: what follows the text (each a paragraph, already in `lang`'s words);
// `log`: the log line too. Whatever throws on the way, the box still shows (in English, the words as they are).
static void tell_word(b3native::StartWord title, b3native::StartWord text, const std::string& exe_dir, const std::vector<std::string>& values = {},
                      bool log = false, const std::vector<std::string>& more = {}) {
    std::string lang = box_language();
    for (int attempt = 0; attempt < 2; ++attempt) {
        try {
            std::string body = b3native::start_word_f(text, lang, values);
            for (const std::string& m : more)
                if (!m.empty()) body += "\n\n" + m;
            if (log) body += log_details(lang);
            tell_user(b3native::start_word(title, lang), body, exe_dir);
            return;
        } catch (...) {
            lang.clear();
        }
    }
}

// The launcher's game data folder (<user data folder>/launcher.ini, src/b3launcher/core.h Config: "game_dir = ...")
// T2 (review): read whole; one there that does not read is tried again for a while, then said (*unread) -- never "none"
static std::string launcher_game_dir(bool* unread) {
    *unread = false;
    const std::filesystem::path d = b3native::save::user_data_dir();
    if (d.empty()) return {};
    std::string text;
    b3io::ReadText got = b3io::read_text(d / "launcher.ini", text);
    for (int k = 0; k < 10 && got == b3io::ReadText::kFailed; ++k) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        got = b3io::read_text(d / "launcher.ini", text);
    }
    if (got == b3io::ReadText::kFailed) {
        *unread = true;
        return {};
    }
    std::istringstream f(text);
    std::string line;
    auto trim = [](std::string v) {
        while (!v.empty() && (v.back() == ' ' || v.back() == '\t' || v.back() == '\r')) v.pop_back();
        std::size_t a = 0;
        while (a < v.size() && (v[a] == ' ' || v[a] == '\t')) ++a;
        return v.substr(a);
    };
    while (std::getline(f, line)) {
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos || line.empty() || line[0] == '#') continue;
        if (trim(line.substr(0, eq)) == "game_dir") return b3io::install_resolved(trim(line.substr(eq + 1)), b3io::exe_dir());   // portable mode
    }
    return {};
}

int main(int argc, char** argv) {
    b3native::stop_signal::install();   // sigterm1: first, before anything starts SDL (which would take the signals)
    b3native::platform::online_set_release(b3port::version());   // (§7.2: said to a copy of another version, online_version.h)
    // online M7 (checks): --online-key-fingerprint DIR: the player key in DIR (made there if there is none), its
    // fingerprint printed (16 hex digits, as an invite code pins it), then the end: nothing else runs
    // online (2026-12-11): --online-net-check: what "Get an internet invite code" does, alone: this computer's
    // network address, its internet address from STUN, the router asked for UDP 47100-47101 (a 2-minute lease), the
    // result printed, the mapping removed again and the removal checked; nothing else runs
    if (argc == 2 && std::string(argv[1]) == "--online-net-check") {
        namespace on = b3native::online;
        auto ip = [](std::uint32_t a) { char b[32]; std::snprintf(b, sizeof b, "%u.%u.%u.%u", a >> 24, a >> 16 & 255, a >> 8 & 255, a & 255); return std::string(b); };
        const std::uint32_t lan = on::lan_ip();
        std::printf("net check: this computer on its network: %s (router %s)\n", lan ? ip(lan).c_str() : "none", ip(b3native::portmap::default_gateway(lan)).c_str());
        const b3native::stun::Result st = b3native::stun::query(b3native::stun::default_servers(), 1500);
        if (st.ok) std::printf("net check: internet address %s (port %u as seen by %s)\n", ip(st.ip).c_str(), st.port, st.server.c_str());
        else std::printf("net check: no internet address: %s\n", st.why.c_str());
        if (!lan) return 1;
        b3native::portmap::Opened o = b3native::portmap::open_ports(lan, {47100, 47101}, 120, 2000);
        if (!o.proto) { std::printf("net check: router: UDP 47100, 47101 not opened: %s\n", o.why.c_str()); return 1; }
        std::printf("net check: router: UDP 47100, 47101 opened with %s for %u s (outside: %s)\n", b3native::portmap::proto_name(o.proto), o.lifetime_s,
                    o.external_ip ? ip(o.external_ip).c_str() : "not said");
        b3native::portmap::Opened copy = o;
        if (o.proto == 1) {   // NAT-PMP: each removal's answer (a mapping asked with lifetime 0)
            for (const auto& r : o.reqs)
                std::printf("net check: router: UDP %u removal %s\n", r.internal_port,
                            b3native::portmap::natpmp_unmap(o.gateway, o.natpmp_port, r, 2000) ? "answered by the router (removed)" : "NOT ANSWERED");
            o.proto = 0;
        } else {
            b3native::portmap::close_ports(o, 2000);
            std::printf("net check: router: removed again\n");
        }
        // the router asked whether the mappings are still there (UPnP, read only: NAT-PMP cannot list them)
        b3native::portmap::Upnp u = copy.upnp;
        std::string why;
        if (copy.proto == 3 || b3native::portmap::upnp_discover(&u, 2000, &why)) {
            for (const auto& r : copy.reqs)
                std::printf("net check: router (UPnP list): UDP %u %s\n", r.internal_port,
                            b3native::portmap::upnp_has_mapping(u, r, 2000) ? "STILL MAPPED (remove it in the router's page)" : "not mapped (checked)");
        } else {
            std::printf("net check: router: no UPnP to list its mappings (%s)\n", why.c_str());
        }
        return 0;
    }
    if (argc == 3 && std::string(argv[1]) == "--online-key-fingerprint") {
        b3native::online::PlayerKey k;
        std::string why;
        if (!b3native::online::load_or_create_key(argv[2], &k, &why)) { std::fprintf(stderr, "native_play: %s\n", why.c_str()); return 1; }
        std::printf("%s\n", b3native::online::fingerprint_hex(b3native::online::key_fingerprint(k.pub)).c_str());
        return 0;
    }
    // robust2: Steam's Flatpak sandbox: the host's data folder when it is reachable (save_store.h), else said in the log
    // (printed now, and again once the run log is open: robust2 review 2, so bug reports carry it)
    std::string sandbox_line;
    b3native::save::use_zip_reader();   // xboxsave: IMPORT SAVE takes a zipped Xbox save as its folder
    b3native::save::set_disc_reader([](const std::string& disc_path, std::vector<std::uint8_t>& out) {   // xboxsave: view.ico
        namespace d = b3native::platform::disc;
        const int h = d::open(disc_path);
        if (h < 0) return false;
        const std::int64_t n = d::size(h);
        bool ok = n > 0 && n <= (1 << 20);
        if (ok) {
            out.resize(std::size_t(n));
            ok = d::read(h, out.data(), std::uint32_t(n)) == n;
        }
        d::close(h);
        return ok;
    });
    if (const b3native::save::SandboxData sb = b3native::save::use_host_data_in_sandbox(); sb.sandbox) {
        sandbox_line = "native_play: in a Flatpak sandbox: the data folder is " + sb.dir.string();
        if (sb.host && !sb.left.empty())
            sandbox_line += " (the host's; the settings in the sandbox's own " + sb.left.string() + ", which holds no save, are left there)";
        else if (sb.host) sandbox_line += " (the host's)";
        else if (sb.two) sandbox_line += " (the sandbox's own, which holds saves; the host's holds data too: " + sb.other.string() + ")";
        else sandbox_line += " (the sandbox's own; docs/PLAYING.md: flatpak override --user --filesystem=~/.local/share/b3port com.valvesoftware.Steam)";
        std::fprintf(stderr, "%s\n", sandbox_line.c_str());
    }
#ifdef _WIN32
    // fsrobust: the arguments as UTF-8, as every path in the port (the C runtime's argv is the ANSI code page: a game,
    // saves or mods folder under C:\Users\José or with 東京 in it was mangled; the launcher passes them on a wide command
    // line). The same split as the C runtime's; when the two disagree on the count, the C runtime's argv stays.
    b3io::utf8_args(argc, argv);
#endif
    // vu0 (2026-11-07): native_play runs VU0 micro mode through the generated programs by default
    // (src/native/vu0_aot_rt.h; per launch equal to the interpreter on 3,661,844 launches of navproof14 + races14);
    // B3_VU0_AOT=0 (or check) set by the caller wins -- in a dev build only
    // (vu0n: make VU0_INTERP=1); the default build has no VU0 interpreter, so 1 is its only mode
#ifdef _WIN32
    timeBeginPeriod(1);   // mac5: 1 ms timer resolution for the pacing's sleeps (winmm)
    // winhitch (1.2.1): the process above normal, so busy normal-priority programs (an emulator, a build, a browser)
    // no longer preempt the render thread (BELOW_NORMAL inside the class: base 9, still below the game thread's 10).
    // Measured on a saturated CPU: frames over 50 ms 15-262 -> 1 (the race start). B3_PRIORITY=normal: as before.
    if (const char* pr = std::getenv("B3_PRIORITY"); !(pr && std::strcmp(pr, "normal") == 0))
        SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);
    // winpower (Nova's stutter, 2026-12-16: gone on High performance, back on Balanced): (1) out of Windows' power
    // throttling -- EcoQoS's execution speed (a throttled process runs on slow clocks and parked cores) and, Windows 11,
    // the timer resolution it drops for a process whose window is covered or on another screen (our 1 ms above would
    // become 15.6 ms: the pacing's sleeps late); (2) the game thread (this one) in MMCSS's "Games" task (the system's
    // multimedia scheduler: its share of the CPU kept under load; SDL puts its own WASAPI thread in "Pro Audio"). Both
    // looked up at run time (Windows 10 without the throttling flags: that call fails, harmlessly). B3_WINPOWER=0: neither
    if (const char* wp = std::getenv("B3_WINPOWER"); !(wp && std::strcmp(wp, "0") == 0)) {
        struct ThrottlingState { ULONG version, control, state; };
        using SetInfo = BOOL(WINAPI*)(HANDLE, int, LPVOID, DWORD);
        const SetInfo set_info = reinterpret_cast<SetInfo>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetProcessInformation")));
        ThrottlingState ts{1, 0x1 | 0x4, 0};   // (version 1; EXECUTION_SPEED | IGNORE_TIMER_RESOLUTION, both off; ProcessPowerThrottling = 4)
        bool ok = set_info && set_info(GetCurrentProcess(), 4, &ts, sizeof ts);
        if (!ok && set_info) {   // (Windows 10 before the timer flag: the execution speed alone)
            ts.control = 0x1;
            ok = set_info(GetCurrentProcess(), 4, &ts, sizeof ts);
        }
        std::printf("native_play: winpower: Windows' power throttling %s\n", !set_info ? "not on this system" : ok ? (ts.control & 0x4 ? "off (speed and timer resolution)" : "off (speed)") : "left as is (refused)");
        using AvSet = HANDLE(WINAPI*)(LPCWSTR, LPDWORD);
        HMODULE avrt = LoadLibraryW(L"avrt.dll");
        const AvSet av_set = avrt ? reinterpret_cast<AvSet>(reinterpret_cast<void*>(GetProcAddress(avrt, "AvSetMmThreadCharacteristicsW"))) : nullptr;
        DWORD task = 0;
        const HANDLE mm = av_set ? av_set(L"Games", &task) : nullptr;
        std::printf("native_play: winpower: the game thread in MMCSS \"Games\": %s\n", mm ? "yes" : av_set ? "refused" : "not on this system");
    }
    // the exe and b3render.dll each have their own (static) C runtime: an end the exe's runtime does not see would lose
    // its buffered lines, so they go out at once
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (!std::getenv("B3_VU0_AOT")) _putenv_s("B3_VU0_AOT", "1");   // mingw's C runtime has no setenv
#else
    setenv("B3_VU0_AOT", "1", 0);
#endif
    std::string elf, game, render_lib, render_args, keys, keys2, record_pad, replay_pad, saves, mouse_script, text_script;
    std::string record_replay, replay_file;   // replay1: --record-replay / --replay
    std::string run_log_path;   // --log
    std::string mods_arg, mods_dir;   // modkit1: --mods, --mods-dir
    bool mods_given = false;
    std::string mod_set_arg;          // sdk2b: --mod-set
    bool developer_mods = false;      // sdk2b / tune4: --developer-mods (then the setting: below)
    bool run_log_off = false;   // --no-run-log
    bool safe_mode = false;   // mac5: --safe-mode
    std::uint64_t pace_from = 0;   // --pace-from N (tests): unpaced until VBlank N, then real time
    int save_screens_arg = -1;     // autosave1: --save-screens hide (1) / show (0); -1: B3NATIVE_SAVE_SCREENS, else the setting
    int fast_loading_arg = -1;     // fastload1: --fast-loading on (1) / off (0); -1: B3NATIVE_FAST_LOADING, else the setting
    int tuning_arg = -1;           // tune4: --tuning on (1) / off (0); -1: B3NATIVE_TUNING, else the setting (window runs)
    std::string tune_script;       // tune4: --tune
    bool offscreen = false, pace = true, strict = false, audio = true, explore_movies = false, idle_skip = true;
    // extreme5: what TRAFFIC Extreme is in this run -- x5 with the frame budget's headroom (B3NATIVE_EXTREME_HEADROOM=0:
    // x5 without it). A replay plays as it was recorded: its "extreme_traffic" entry (5h, 5, or 3: a replay of an older
    // recording recorded again), none (a recording from before) x3 with no headroom; the variable is not read then.
    // TEST ONLY: B3NATIVE_EXTREME_X3=1 runs (and records) as a build before extreme5 did -- x3, no headroom, no entry -- so
    // replay_check's REC_ENV can make an old recording whose playback must take that path from the missing entry.
    const bool extreme_x3 = [] { const char* e = std::getenv("B3NATIVE_EXTREME_X3"); return e && e[0] == '1' && !e[1]; }();
    float extreme_scale = extreme_x3 ? 3.0f : 5.0f;
    bool extreme_headroom = !extreme_x3 && [] { const char* e = std::getenv("B3NATIVE_EXTREME_HEADROOM"); return !(e && e[0] == '0' && !e[1]); }();
    bool extreme_entry = !extreme_x3;   // the recording's "extreme_traffic" entry
    // mixedfix: RIVALS' CARS Mixed as now (each rival a different class) or, for a replay recorded before (no
    // "mixed_rivals" entry), as 1.4.0 drew it. TEST ONLY: B3NATIVE_MIXED_V1=1 runs and records as 1.4.0 did (no entry).
    const bool mixed_v1_test = [] { const char* e = std::getenv("B3NATIVE_MIXED_V1"); return e && e[0] == '1' && !e[1]; }();
    bool mixed_v2 = !mixed_v1_test;
    std::vector<int> replay_rival_choice;   // chooserivals: a replay's RIVALS' CARS Chosen cars (its header's rival_choice)
    int replay_unlock_all = -1;   // unlockall: a replay's UNLOCK EVERYTHING (its header's unlock_everything; -1 none: off)
    bool movie_skip_on = true;
    std::string explore_retail = b3native::RetailFor::requested();
    std::string explore_return = b3native::ReturnStandIn::requested();
    double hz = 59.94, quit_after = 0;
    b3native::net::Options net_opt;   // online1 (net_play.h)
    b3native::twoplayer::Args tp_args;   // twoplayer (two_player.h)
    bool net_delay_given = false, net_timeout_given = false;
    for (int k = 1; k < argc; ++k) {
        const std::string s = argv[k];
        auto next = [&]() -> std::string { return k + 1 < argc ? argv[++k] : std::string(); };
        if (s == "--elf") elf = next();
        else if (s == "--game") game = next();
        else if (s == "--offscreen") offscreen = true;
        else if (s == "--data-folder") {   // portable mode (1.3.0): the user data folder this program uses, and why; nothing else
            const b3io::UserDirChoice in_use = b3io::user_dir_choice();
            std::printf("%s\n%s\n", b3io::u8string(in_use.dir).c_str(),
                        in_use.kind == b3io::UserDirKind::kPortable   ? "portable: the appdata folder beside the game"
                        : in_use.kind == b3io::UserDirKind::kOverride ? "given: B3PORT_USER_DIR"
                                                                      : "this computer's user folder");
            return 0;
        }
        else if (s == "--render-lib") render_lib = next();
        else if (s == "--render-args") render_args = next();
        else if (s == "--hz") hz = std::atof(next().c_str());
        else if (s == "--no-pace") pace = false;
        else if (s == "--pace-from") pace_from = std::strtoull(next().c_str(), nullptr, 10);   // perf (tests)
        else if (s == "--fast-loading") {   // fastload1
            const std::string v = next();
            if (v == "on" || v == "1") fast_loading_arg = 1;
            else if (v == "off" || v == "0") fast_loading_arg = 0;
            else { std::fprintf(stderr, "native_play: --fast-loading on|off, not '%s'\n", v.c_str()); return 2; }
        }
        else if (s == "--save-screens") {   // autosave1
            const std::string v = next();
            if (v == "hide") save_screens_arg = 1;
            else if (v == "show") save_screens_arg = 0;
            else { std::fprintf(stderr, "native_play: --save-screens hide|show, not '%s'\n", v.c_str()); return 2; }
        }
        else if (s == "--tuning") {   // tune4
            const std::string v = next();
            if (v == "on" || v == "1") tuning_arg = 1;
            else if (v == "off" || v == "0") tuning_arg = 0;
            else { std::fprintf(stderr, "native_play: --tuning on|off, not '%s'\n", v.c_str()); return 2; }
        }
        else if (s == "--tune") tune_script = next();   // tune4
        else if (s == "--quit-after") quit_after = std::atof(next().c_str());
        else if (s == "--keys") keys = next();
        else if (s == "--keys2") keys2 = next();   // fe1
        else if (s == "--mouse") mouse_script = next();   // mac5
        else if (s == "--text") text_script = next();     // mac5
        else if (s == "--strict") strict = true, g_check_run = true, env_set("B3NATIVE_STRICT_RUN", "1");   // (the renderer's check-only switches)
        else if (s == "--online-ready") env_set("B3NATIVE_ONLINE_READY", "1");   // online on demand: off until the main menu's ONLINE
        else if (s == "--online-no-router") env_set("B3NATIVE_ONLINE_MAP_ALLOWED", "0");   // the player's "Router port: Off"
        else if (s == "--online-lobby") env_set("B3NATIVE_ONLINE_LOBBY_URL", next().c_str());   // launcher.ini online_lobby: the games list's address ("off": none)
        else if (s == "--online-host") { env_set("B3NATIVE_ONLINE", "1"); env_set("B3NATIVE_ONLINE_HOST", "1"); }   // online 1: and the embedded lobby answers
        else if (s == "--online-join") { env_set("B3NATIVE_ONLINE", "1"); env_set("B3NATIVE_ONLINE_HOST", "1"); env_set("B3NATIVE_ONLINE_JOIN", next().c_str()); }   // online phase 2: the host's lobby over the overlay link
        else if (s == "--online-index") env_set("B3NATIVE_ONLINE_INDEX", next().c_str());   // this copy's player number (address 192.168.0.(10 + n))
        else if (s == "--online-port") env_set("B3NATIVE_ONLINE_PORT", next().c_str());     // the host's lobby link port (default 47100)
        else if (s == "--online-bind") env_set("B3NATIVE_ONLINE_BIND", next().c_str());     // M5 prep: this copy's address (default the loopback)
        else if (s == "--online-map") env_set("B3NATIVE_ONLINE_MAP", "1");   // the router's ports opened while hosting
        else if (s == "--online-host-key") env_set("B3NATIVE_ONLINE_HOST_KEY", next().c_str());   // online M7: the invite code's host key fingerprint
        else if (s == "--online-name") env_set("B3NATIVE_ONLINE_NAME", next().c_str());     // online M7: the player's name (persona, hello, account pages)
        else if (s == "--online") env_set("B3NATIVE_ONLINE", "1");   // online 0b: the network adaptor is there (platform_netcfg.cpp)
        else if (s == "--safe-mode") safe_mode = true;   // mac5: low settings for this run (b3settings/safemode.h)
        else if (s == "--no-audio") audio = false;
        else if (s == "--no-idle-skip") idle_skip = false;   // rt1
        else if (s == "--record-pad") record_pad = next();      // mac4
        else if (s == "--replay-pad") replay_pad = next();      // mac4
        else if (s == "--no-movie-skip") movie_skip_on = false;   // mac4
        else if (s == "--record-replay") record_replay = next();   // replay1
        else if (s == "--replay") replay_file = next();             // replay1
        else if (s == "--saves") saves = next();                  // save1
        else if (s == "--log") run_log_path = next();             // test builds: the run log (run_log.h)
        else if (s == "--no-run-log") run_log_off = true;
        else if (s == "--mods") { mods_arg = next(); mods_given = true; }   // modkit1
        else if (s == "--mods-dir") mods_dir = next();
        else if (s == "--mod-set") mod_set_arg = next();   // sdk2b
        else if (s == "--developer-mods") developer_mods = true;
        else if (s == "--explore-movies") explore_movies = true;   // EXPLORATION: every movie ends at once
        else if (s == "--explore-return") explore_return = next();   // EXPLORATION: answered at once
        else if (s == "--explore-retail") explore_retail = next();   // EXPLORATION: retail for these
        else if (s == "--net-host") net_opt.host = true;   // online1
        else if (s == "--net-join") net_opt.join = next();
        else if (s == "--net-bind") net_opt.bind = next();
        else if (s == "--net-port") net_opt.port = static_cast<std::uint16_t>(std::strtoul(next().c_str(), nullptr, 10));
        else if (s == "--net-delay") { net_opt.delay = static_cast<unsigned>(std::strtoul(next().c_str(), nullptr, 10)); net_delay_given = true; }
        else if (s == "--net-check-every") net_opt.check_every = static_cast<unsigned>(std::strtoul(next().c_str(), nullptr, 10));
        else if (s == "--net-wait") net_opt.wait_s = std::atof(next().c_str());
        else if (s == "--net-timeout") { net_opt.timeout_s = std::atof(next().c_str()); net_timeout_given = true; }
        else if (s == "--net-sim") net_opt.sim = next();
        else if (s == "--net-code") net_opt.code = next();   // the session code (the host prints one when it is not given)
        // twoplayer (two_player.h): a session of the local two-player modes over the online link
        else if (s == "--two-player-host") { tp_args.host = true; tp_args.port = static_cast<std::uint16_t>(std::strtoul(next().c_str(), nullptr, 10)); }
        else if (s == "--two-player-peer") tp_args.peer_key = next();
        else if (s == "--two-player-peer-ep") tp_args.peer_ep = next();
        else if (s == "--two-player-join") tp_args.host_ep = next();
        else if (s == "--two-player-pin") tp_args.pin = next();
        else if (s == "--two-player-port") tp_args.port = static_cast<std::uint16_t>(std::strtoul(next().c_str(), nullptr, 10));
        else if (s == "--two-player-code") tp_args.code = next();
        else if (s == "--two-player-lang") { tp_args.adopt = true; tp_args.adopt_setting = next(); if (tp_args.adopt_setting == "-") tp_args.adopt_setting.clear(); }   // (checked below)
        else if (s == "--two-player-voices") tp_args.adopt_voices = std::atoi(next().c_str());
        else { std::fprintf(stderr, "native_play: unknown option %s (see tools/native/native_play.cpp)\n", s.c_str()); return 2; }
    }
    // 1.6.0's b3-lobby (its address built in): a check run's hosts never announce to the players' real list unless the run
    // names an address itself (pkgcheck step 6w: B3NATIVE_ONLINE_LOBBY_URL)
    if (strict && !std::getenv("B3NATIVE_ONLINE_LOBBY_URL")) env_set("B3NATIVE_ONLINE_LOBBY_URL", "off");
    // checks: B3NATIVE_ONLINE_TEST_AUTH=<n> -- this copy's online version as another build's (an invite across versions)
    if (const char* v = std::getenv("B3NATIVE_ONLINE_TEST_AUTH"); strict && v && *v) {
        b3native::online::version::set_test_auth(static_cast<unsigned>(std::atoi(v)));
        std::fprintf(stderr, "native_play: TEST: this copy's online version %u (B3NATIVE_ONLINE_TEST_AUTH)\n", b3native::online::version::auth());
    }
    // checks: B3NATIVE_ONLINE_HAND=1 (pkgcheck's hand set: a player's own ways only) -- a run that also names a switch
    // opening a way a player doesn't have is refused before it starts
    if (const char* h = std::getenv("B3NATIVE_ONLINE_HAND"); strict && h && *h == '1')
        for (const char* v : {"B3NATIVE_ONLINE_TEST_MODE", "B3NATIVE_ONLINE_TEST_PLAYERS", "B3NATIVE_ONLINE_TEST_LAPS", "B3NATIVE_ONLINE_TEST_ACCEPT",
                              "B3NATIVE_ONLINE_TEST_KICK_AT", "B3NATIVE_ONLINE_TEST_NO_REMATCH", "B3NATIVE_ONLINE_TEST_TRACK", "B3NATIVE_ONLINE_UI_TYPED",
                              "B3NATIVE_ONLINE_FRIEND_AT", "B3NATIVE_ONLINE_PUBLIC_AT", "B3NATIVE_RR_TEST_TIME_LIMIT", "B3NATIVE_ONLINE_TEST_CREATE_AFTER",
                              "B3NATIVE_ONLINE_TEST_FULL_OPEN", "B3NATIVE_ONLINE_TEST_CARD_AT_ONCE", "B3NATIVE_TEST_CLIPBOARD", "B3NATIVE_ONLINE_TEST_TAKEDOWNS", "B3NATIVE_TEST_SLAM_EVERY"})
            if (const char* e = std::getenv(v); e && *e) {
                std::fprintf(stderr, "native_play: a hand run (B3NATIVE_ONLINE_HAND=1) with a way-in switch: %s -- refused\n", v);
                return 2;
            }
    if (!strict) {   // online: the checks' own switches, honoured only in a check run (--strict): a stray one on a player's PC is dropped
        for (const char* v : {"B3NATIVE_ONLINE_FRIEND_AT", "B3NATIVE_ONLINE_PUBLIC_AT", "B3NATIVE_ONLINE_LAN_AT", "B3NATIVE_ONLINE_DHT_PRIVATE", "B3NATIVE_ONLINE_RV",
                              "B3NATIVE_ONLINE_TEST_AUTH_FAIL", "B3NATIVE_ONLINE_TEST_LAPS", "B3NATIVE_ONLINE_TEST_NO_REMATCH", "B3NATIVE_ONLINE_TEST_START_DROP_MS", "B3NATIVE_ONLINE_TEST_KICK_AT", "B3NATIVE_ONLINE_TEST_PLAYERS", "B3NATIVE_ONLINE_TEST_FULL_OPEN", "B3NATIVE_KEYS_ON", "B3NATIVE_ONLINE_TEST_LEAVE_MIDLOAD", "B3NATIVE_ONLINE_TEST_RUN", "B3NATIVE_SHOTS_ON", "B3NATIVE_ONLINE_TEST_NO_PORT", "B3NATIVE_ARENA_CHECK", "B3_HUD_OBJDUMP", "B3NATIVE_ONLINE_TEST_CREATE_AFTER",
                              "B3NATIVE_ONLINE_LOBBY_TEST_IP", "B3NATIVE_ONLINE_HOLD_MS", "B3NATIVE_ONLINE_FR_CAP", "B3NATIVE_ONLINE_BEACON_PORT", "B3NATIVE_TEST_STALL",
                              "B3NATIVE_ONLINE_TEST_ACCEPT", "B3NATIVE_ONLINE_TEST_DROP_INVITE", "B3NATIVE_ONLINE_UI_TYPED", "B3NATIVE_TEST_CLIPBOARD", "B3NATIVE_ONLINE_DHT_BOOT",
                              "B3NATIVE_ONLINE_DHT_RECHECK", "B3NATIVE_ONLINE_SEND_GAP", "B3NATIVE_TEST_UNFOCUSED", "B3_PROMPT_TRACE",
                              "B3NATIVE_ONLINE_EXTRAP_CAP", "B3NATIVE_TEST_AI_PACK", "B3NATIVE_TEST_DROP_NAT", "B3NATIVE_NAT_RESEND", "B3NATIVE_TEST_RACE_BASE_SKEW", "B3NATIVE_ONLINE_STALL_SYNC",
                              // jpdisc's proofs (the US program with other fonts or memory: check runs only)
                              "B3NATIVE_JP_FONTS_CHECK", "B3NATIVE_FONTS_MOVED_CHECK", "B3NATIVE_HEAP_START_CHECK", "B3NATIVE_FILL_CHECK",
                              "B3NATIVE_TEST_EXTREME_SCALE", "B3NATIVE_TEST_BUMPER_STOP", "B3NATIVE_TRAFFIC_PEAKS",   // (bumper: its measuring switches)
                              "B3NATIVE_ONLINE_TEST_TRACK", "B3NATIVE_ONLINE_TEST_MODE", "B3NATIVE_ONLINE_TEST_MIDLOAD_HOSTGONE",   // (midleave)
                              "B3NATIVE_ONLINE_TEST_TAKEDOWNS", "B3NATIVE_TEST_SLAM_EVERY",   // (TAKEDOWNS: a made game's Easier, the checks' slam)
                              "B3NATIVE_ONLINE_TEST_AUTH",   // (another build's online version)
                              "B3NATIVE_ONLINE_TEST_JOINLOBBY_CLOSED",   // (lobbyfix: platform_netmsg.cpp)
                              "B3NATIVE_ONLINE_TEST_FULL_OPEN", "B3NATIVE_ONLINE_TEST_CARD_AT_ONCE", "B3NATIVE_ONLINE_TEST_NEWER", "B3NATIVE_ONLINE_TEST_RELEASE_NO_GLOBE", "B3NATIVE_ONLINE_TEST_GLOBE_ROW_OFF", "B3NATIVE_ONLINE_BLOCK_DIRECT",   // (onlfull: a full game answered open; a card on the hub's first frame)
                              // tidy160: the later checks' switches (saves, AI driver, rivals' cars, locked cars, a stalled copy,
                              // the simulated networks, a pulled controller)
                              "B3NATIVE_TEST_SAVE_FAIL", "B3NATIVE_TEST_SAVE_DELAY_MS", "B3NATIVE_TEST_AI_DRIVER", "B3NATIVE_TEST_HUB_NO_BACK", "B3NATIVE_TEST_LAN_LATE_MS", "B3NATIVE_TEST_LAN_SWAP_MS", "B3NATIVE_TEST_RIVAL_CARS",
                              "B3NATIVE_TEST_LOCK_CARS", "B3NATIVE_TWO_PLAYER_TEST_STALL", "B3NATIVE_ONLINE_SIM", "B3NATIVE_ONLINE_LINK_SIM",
                              "B3NATIVE_TEST_PAD_PLUG",
                              "B3NATIVE_ONLINE_LOG_CODES",   // (the rooms' whole codes in the log: online_code.h code_for_log)
                              "B3NATIVE_RACE_LAP_LOG",   // (the lap counter logged: race_options.h's score update hooked, read only)
                              "B3NATIVE_TRAFFIC_BODY_WATCH",   // (the traffic vehicles' physics bodies watched: traffic_body_watch.h)
                              "B3NATIVE_ONLINE_TEST_CLOCK",   // (the frame clock at each online game's start, its uses logged: online_test_clock.h)
                              "B3NATIVE_TEST_SAVE_WORKER_FAIL",   // (playerpath: the save worker's failures, save_check)
                              // carcontact (contact_diag.h): the diagnostic and its test placements, which move a car
                              "B3NATIVE_CONTACT_DIAG", "B3NATIVE_CONTACT_WATCH", "B3NATIVE_TEST_RAM", "B3NATIVE_TEST_RAM_STOP", "B3NATIVE_TEST_SLIDE",
                              "B3NATIVE_TEST_STEER",
                              // switchgate: more_rivals.h's race-changing tests (a pinned track or junction, the grid's and the
                              // finish's tests, the shadow arrays, a random draw at the request), behaviour_digest.h's nudge of
                              // the game's random state, nativepad's pad reopen -- a stray one never changes a player's race
                              "B3NATIVE_MORE_RIVALS_TEST_TRACK", "B3NATIVE_MORE_RIVALS_TEST_GRID", "B3NATIVE_MORE_RIVALS_TEST_FINISH",
                              "B3NATIVE_MORE_RIVALS_TEST_FINISH_AI", "B3NATIVE_MORE_RIVALS_TEST_INIT", "B3NATIVE_MORE_RIVALS_TEST_SHADOW",
                              "B3NATIVE_CRASH_TEST_STAGE", "B3NATIVE_TEST_RANDOM_AT_REQUEST", "B3NATIVE_TEST_NUDGE_RANDOM",
                              "B3NATIVE_PAD_REOPEN_TEST",
                              "B3NATIVE_TEST_SLOW_READ"}) {   // (readfix2: read_ahead.cpp's slowed disc read)
            if (const char* e = std::getenv(v); e && *e) std::printf("native_play: %s ignored (a check's switch: --strict runs only)\n", v);
#ifdef _WIN32
            _putenv_s(v, "");
#else
            unsetenv(v);
#endif
        }
    }
    if (save_screens_arg < 0) save_screens_arg = b3native::save_screens_env();
    // musicring: offscreen (the checks, the golden) the mixer waits for the custom song's decode-ahead worker, so a run's
    // sound is what decoding in place gave; a window (a player) never waits: a slow music folder is a song's silence,
    // never a held game
    // (audit27 checks: B3NATIVE_MUSIC_LIVE=1 runs the live path offscreen: the scan and the loudness on workers, the sound
    // then as timed)
    b3music::set_decode_wait(offscreen && !std::getenv("B3NATIVE_MUSIC_LIVE"));
    b3music::set_test_switches(strict);   // (the checks' B3NATIVE_TEST_MUSIC_*: --strict only)
    // audit22 (save_store.h): a window run's settled saves written on a worker (checks, offscreen: on the game's thread
    // as before; B3NATIVE_CARD_ASYNC=1 runs the worker offscreen)
    if (!offscreen && !std::getenv("B3NATIVE_CARD_ASYNC")) b3io::setenv("B3NATIVE_CARD_ASYNC", "1");
    if (const char* e = std::getenv("B3NATIVE_FAST_LOADING"); fast_loading_arg < 0 && e && *e) fast_loading_arg = *e != '0' ? 1 : 0;
    if (tp_args.on()) {   // twoplayer (two_player.h): a session as --net-host / --net-join's, over the link (set up below)
        net_opt.host = tp_args.host;
        if (!tp_args.host) net_opt.join = "link";
        // (each change remembered and undone on every way back: two_player.h session_env)
        b3native::twoplayer::session_env::set("B3NATIVE_SPLIT_SOLO", tp_args.host ? "1" : "2");   // each copy draws only its own player's view (the renderer)
        // (the ONLINE pages and the online stack off: each copy's would answer the game differently -- an offline run)
        for (const char* n : {"B3NATIVE_ONLINE", "B3NATIVE_ONLINE_READY", "B3NATIVE_ONLINE_HOST", "B3NATIVE_ONLINE_JOIN"})
            b3native::twoplayer::session_env::unset(n);
    }
    if (const auto solo = b3io::getenv("B3NATIVE_SPLIT_SOLO"))   // (twoplayer: whether this run draws one player's view -- checks)
        std::printf("native_play: split screen: player %s's view only\n", solo->c_str());
    else if (tp_args.on() || b3io::getenv("B3NATIVE_TWO_PLAYER_NOTE"))
        std::printf("native_play: split screen: both views\n");
    // tune4: B3NATIVE_TUNE as --tune (read before the online check below, which refuses a tuning script)
    if (const char* e = std::getenv("B3NATIVE_TUNE"); tune_script.empty() && e && *e) tune_script = e;
    if (const char* e = std::getenv("B3NATIVE_TEST_STOP"); e && *e && strict) {   // robust: the stop paths' checks (above)
        const std::string t = e;
        const std::size_t c = t.find(':');
        g_test_stop.kind = t.substr(0, c);
        if (c != std::string::npos) g_test_stop.at = std::strtoull(t.c_str() + c + 1, nullptr, 10);
        std::printf("native_play: TEST (B3NATIVE_TEST_STOP): %s\n", e);
    }
    if (net_opt.on()) {   // online1: what a session cannot have (each would make the two games differ)
        const char* clash = net_opt.host && !net_opt.join.empty() ? "--net-host and --net-join"
                            : !keys2.empty()                      ? "--keys2 (port 2 is the other player)"
                            : !replay_pad.empty()                 ? "--replay-pad"
                            : !replay_file.empty()                ? "--replay"
                            : !text_script.empty()                ? "--text (typed text is not sent yet)"
                            : !tune_script.empty()                ? "--tune"
                            : !mod_set_arg.empty()                ? "--mod-set"
                            : developer_mods                      ? "--developer-mods"
                            : net_opt.delay > 60                  ? "--net-delay above 60"
                                                                  : nullptr;
        if (clash) { std::fprintf(stderr, "native_play: online: not with %s\n", clash); return 2; }
        b3net::Impairment imp;
        if (!net_opt.sim.empty() && !b3net::parse_impairment(net_opt.sim, imp)) {
            std::fprintf(stderr, "native_play: --net-sim <latency ms>,<jitter ms>,<loss %%>[,<duplicate %%>], not '%s'\n", net_opt.sim.c_str());
            return 2;
        }
        if (mods_given && mods_arg != "none") { std::fprintf(stderr, "native_play: online: sessions run without mods (--mods none)\n"); return 2; }
        mods_arg = "none";   // (a window run would take mods.ini's otherwise)
        mods_given = true;
        tuning_arg = 0;      // the tuning console's edits change the game on one side only
    }
    if (const char* e = std::getenv("B3NATIVE_TUNING"); tuning_arg < 0 && e && *e) tuning_arg = *e != '0' ? 1 : 0;   // tune4
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    b3native::install_crash_report();   // a host fault: the native chain + backtrace (tools/native/crash_report.h)
    b3native::g_stack_guard_owner = &b3native::fiber::guard_label;   // tidy160: a guest thread's stack overflow named
    const std::string exe_dir = [&] {
        const std::string self = argv[0];
        const std::size_t cut = self.find_last_of("/\\");
        return cut == std::string::npos ? std::string(".") : self.substr(0, cut);
    }();
    // test builds: the run log (tools/native/run_log.h) -- every window run's output and pad in the user data folder
    {
        const char* env_off = std::getenv("B3NATIVE_RUN_LOG");
        const bool auto_log = !offscreen && replay_pad.empty() && replay_file.empty() && !run_log_off && !(env_off && std::string(env_off) == "0");
        std::filesystem::path log;
        std::error_code ec;
        if (!run_log_path.empty()) log = b3io::u8path(run_log_path);
        else if (auto_log) {
            const std::filesystem::path pref = b3native::save::user_data_dir();
            if (!pref.empty()) log = b3port::runlog::new_run(b3port::runlog::logs_dir(pref), std::time(nullptr)).log;
        }
        if (!log.empty()) {
            if (log.has_parent_path()) std::filesystem::create_directories(log.parent_path(), ec);
            std::string why;
            if (b3native::runlog::start(log, &why)) {
                b3native::g_crash_flush = &b3native::runlog::crash_flush;
                if (record_pad.empty() && replay_pad.empty() && replay_file.empty()) record_pad = b3port::runlog::paths_for_log(log).pads.string();
                b3port::runlog::rotate(log.parent_path());   // the newest kKeepRuns runs stay
            } else {
                std::fprintf(stderr, "native_play: no run log: %s\n", why.c_str());
            }
        }
        // musicexit (Windows): without a run log, stdout and stderr still reach their file or pipe in whole lines
        if (!b3native::runlog::logging() && b3native::runlog::start_lines()) b3native::g_crash_flush = &b3native::runlog::crash_flush;
    }
    {   // the top of every log: the build, the time, the command line
        std::printf("%s\n", b3port::version_line().c_str());
        std::printf("native_play: started %s (local time);", b3port::runlog::stamp(std::time(nullptr)).c_str());
        for (int k = 0; k < argc; ++k) std::printf(" %s", argv[k]);
        std::printf("\n");
        if (b3native::runlog::logging()) std::printf("native_play: run log %s\n", b3native::runlog::state().path.c_str());
        if (b3native::runlog::logging() && !sandbox_line.empty()) std::printf("%s\n", sandbox_line.c_str());   // robust2 review 2
        if (!offscreen) {   // portable mode (1.3.0): which data folder this run uses (include/b3port/user_dir.h)
            const b3io::UserDirChoice in_use = b3io::user_dir_choice();
            std::printf("native_play: data folder %s (%s)\n", b3io::u8string(in_use.dir).c_str(),
                        in_use.kind == b3io::UserDirKind::kPortable ? "portable: appdata beside the game"
                        : in_use.kind == b3io::UserDirKind::kOverride ? "given: B3PORT_USER_DIR" : "this computer's");
            std::error_code dec;
            if (in_use.kind == b3io::UserDirKind::kPortable && std::filesystem::is_directory(in_use.dir, dec) && !b3io::dir_writable(in_use.dir))
                std::printf("native_play: the portable data folder cannot be written (a write-protected drive?): settings and "
                            "saves are not kept this time; a save that fails is copied to %s\n",
                            b3io::u8string(b3io::platform_user_dir() / "unsaved").c_str());
        }
        std::fflush(stdout);
    }
    // replay1: a replay to play (src/native/replay_file.h): read, checked against this disc and port, then its game-side
    // environment, options and card (a throwaway copy) put in place of this run's
    std::optional<b3native::replay::Replay> replay_in;
    // batch B (B1, tools/native/card_service.h): the card answered by the host save service, unless B3NATIVE_CARD_DEVICE=1
    // or a replay recorded before it (no card_timing=instant: it plays on the card's old path, the timing it recorded)
    bool card_instant = [] { const char* e = std::getenv("B3NATIVE_CARD_DEVICE"); return !(e && e[0] == '1' && !e[1]); }();
    // batch B (B2, tools/native/pad_service.h): the pads answered directly, unless B3NATIVE_PAD_DEVICE=1 or a replay
    // recorded before it (no pad_path=direct: it plays on libdbc's pad sockets, the path it recorded)
    bool pad_direct = [] { const char* e = std::getenv("B3NATIVE_PAD_DEVICE"); return !(e && e[0] == '1' && !e[1]); }();
    std::filesystem::path replay_card;   // the throwaway card's folder (removed at the end)
    b3native::replay_card::CardFolder replay_card_guard;   // media1: removed on every return, whatever the way out
    {   // media1: the cards of earlier replays whose process is gone (a kill, a crash)
        std::error_code ec;
        const std::filesystem::path tmp = std::filesystem::temp_directory_path(ec);
        if (!ec && !tmp.empty())
            if (const int gone = b3native::replay_card::sweep_stale_cards(tmp, process_alive); gone > 0)
                std::printf("native_play: replay: %d throwaway memory card%s of earlier replays removed from %s\n", gone, gone == 1 ? "" : "s",
                            tmp.string().c_str());
    }
    if (!replay_file.empty()) {
        // (langfix review: the box names what differs -- the version, the disc, the music folder --; the rest in the log)
        auto refuse = [&](const std::string& text, b3native::StartWord word = b3native::StartWord::kReplayCannot,
                          const std::vector<std::string>& values = {}) {
            std::fprintf(stderr, "native_play: replay: %s\n", text.c_str());
            if (!offscreen) tell_word(b3native::StartWord::kTitleReplay, word, exe_dir, values, word == b3native::StartWord::kReplayCannot);
            return 2;
        };
        if (!replay_pad.empty() || !record_replay.empty()) return refuse("--replay plays a replay alone (not with --replay-pad or --record-replay).");
        std::filesystem::path rp(std::u8string(replay_file.begin(), replay_file.end()));
        if (std::error_code ec; !std::filesystem::exists(rp, ec) && !rp.has_parent_path())   // a bare name: the replays folder's
            rp = b3native::replay::replays_dir(b3native::save::user_data_dir()) / rp;
        const std::string name = rp.filename().string();
        std::string why;
        replay_in = b3native::replay::read_file(rp, &why);
        if (!replay_in) return refuse("The replay " + name + " " + why + ".");
        const b3native::replay::Compat c = b3native::replay::compatible(*replay_in, {kElfSize, kElfFnv, b3port::version(),
                                                                         b3asset::usprogram::release_of(b3asset::usprogram::program_on(b3io::u8path(game)))},
                                                                        b3io::getenv("B3NATIVE_REPLAY_ANY_RELEASE") == "1");   // (the old-replay library)
        if (c.verdict == b3native::replay::Compat::kRefuse) {
            namespace R = b3native::replay;   // (compatible's order: the program, the disc's release, the version)
            const std::string here_rel = b3asset::usprogram::release_of(b3asset::usprogram::program_on(b3io::u8path(game)));
            const std::string* rel = replay_in->option("release");
            const std::string recorded = rel && !rel->empty() ? *rel : std::string("US");
            const bool same_program = replay_in->program_size == kElfSize && replay_in->program_fnv == kElfFnv;
            auto disc_name = [](const std::string& r) { return r == "EU" ? "Europe" : r == "JP" ? "Japan" : r == "KR" ? "Korea" : "USA"; };
            const std::string text = "The replay " + name + " cannot be played here. " + c.text;
            if (same_program && !here_rel.empty() && recorded != here_rel) return refuse(text, b3native::StartWord::kReplayDisc, {disc_name(recorded)});
            if (same_program && R::version_base(replay_in->version) != R::version_base(b3port::version()))
                return refuse(text, b3native::StartWord::kReplayVersion,
                              {std::string(R::version_base(replay_in->version)), std::string(R::version_base(b3port::version()))});
            return refuse(text);
        }
        if (c.verdict == b3native::replay::Compat::kWarn) std::printf("native_play: replay: %s\n", c.text.c_str());
        if (const std::string* form = replay_in->option("ram_hash"); b3port::ram_hash_form(form) < 0)   // ghvariant
            return refuse("The replay " + name + " checks the game's memory in a form this version does not know (ram_hash " + *form +
                          "): it was made by a newer version of the port.", b3native::StartWord::kReplayNewer, {std::string(b3native::replay::version_base(replay_in->version))});
        for (const char* n : b3native::replay::kGameEnv) {
            if (const std::string* v = replay_in->option(std::string("env.") + n)) env_set(n, *v);
            else env_unset(n);
        }
        {   // nfsrow (pc_menu.h): the EXTRAS page as the replay saw it -- "extras_rows" 8 (the demo's row gone), 9 or none (a
            // replay recorded before 1.6, or with the row kept: the retail page)
            const std::string* er = replay_in->option("extras_rows");
            if (!er || *er != "8") env_set("B3NATIVE_NFS_ROW", "1");
            else env_unset("B3NATIVE_NFS_ROW");
        }
        for (const auto& [k, v] : replay_in->options)
            if (k.rfind("music_fp.", 0) == 0 && music_fingerprint(k.substr(9)) != v) {
                std::error_code ec;   // M2: a folder moved or renamed since, said as such
                if (!std::filesystem::is_directory(b3io::u8path(k.substr(9)), ec))
                    return refuse("The replay " + name + " was recorded with your own music from the folder " + k.substr(9) +
                                  ", which is not there now (moved, renamed, or on a drive that is not connected). The game's radio "
                                  "follows those songs: put the folder back there to play this replay.", b3native::StartWord::kReplayMusicGone, {k.substr(9)});
                return refuse("The replay " + name + " was recorded with your own music from the folder " + k.substr(9) +
                              ". The game's radio follows those songs, so it plays the same only with the same music files there, and they are not.",
                          b3native::StartWord::kReplayMusicDiffers, {k.substr(9)});
            }
        for (const auto& [k, v] : replay_in->options)   // eatrax1: the recording's modes of the custom songs, not the file's
            if (k.rfind("music_modes.", 0) == 0) b3native::CustomSoundtrack::seed_modes(k.substr(12), v);
        if (const std::string* o = replay_in->option("idle_skip")) idle_skip = *o == "1";
        if (const std::string* o = replay_in->option("card_timing"); !o || *o != "instant") {   // batch B (B1)
            if (card_instant) std::printf("native_play: replay: recorded with the card's old timing: the card's old path for it\n");
            card_instant = false;
        }
        // perf 3.7 (2026-12-22): 1.6.0 development builds left parts of the PS2 render payload out (rw_payload=0 / 2 in
        // their recordings' OPTS); dropped: stale VU0 registers reached guest RAM. Such a recording plays with the
        // payload built: the same game, its RAM checkpoints may differ (MB 5: a colliding body's contact w lanes; MB 8-9)
        if (const std::string* o = replay_in->option("rw_payload"); o && *o != "1")
            std::printf("native_play: replay: recorded by a 1.6.0 development build with the PS2 render payload left out (rw_payload=%s): "
                        "played with it built (its RAM checkpoints may differ)\n", o->c_str());
        // batch B (B2); TEST ONLY: B3NATIVE_REPLAY_PAD_PATH=direct plays an older replay on the direct path (the proof
        // that it reads the same bytes on the same updates: the replay library played so)
        const char* force = strict ? std::getenv("B3NATIVE_REPLAY_PAD_PATH") : nullptr;   // (check runs only: --strict)
        if (force && std::string(force) == "direct" && pad_direct)
            std::printf("native_play: replay: TEST ONLY: played on the direct pads (B3NATIVE_REPLAY_PAD_PATH)\n");
        else if (const std::string* o = replay_in->option("pad_path"); !o || *o != "direct") {
            if (pad_direct) std::printf("native_play: replay: recorded on the pads' old path: libdbc's pad sockets for it\n");
            pad_direct = false;
        }
        {   // logsched (audit 3.6): the schedule it was recorded on -- no entry: the cycle clock (every replay before it);
            // the logical one with its spin guard's bound (schedule_spin, VBlanks)
            const std::string* o = replay_in->option("schedule");
            const bool logical = o && *o == "logical";
            if (logical != b3native::platform::logical_schedule())
                std::printf("native_play: replay: recorded on the %s schedule: played on it\n", logical ? "logical" : "cycle");
            b3native::platform::set_logical_schedule(logical);
            if (const std::string* sp = replay_in->option("schedule_spin"); logical && sp) {
                const unsigned long n = std::strtoul(sp->c_str(), nullptr, 10);
                if (n == 0 || n > 1000)
                    return refuse("The replay " + name + " has a schedule setting (schedule_spin " + *sp + ") this version does not know: "
                                  "it was made by a newer version of the port.", b3native::StartWord::kReplayNewer, {std::string(b3native::replay::version_base(replay_in->version))});
                b3native::platform::set_spin_vblanks(static_cast<unsigned>(n));
            }
        }
        if (const std::string* o = replay_in->option("extreme_traffic")) {   // extreme5
            if (*o != "5h" && *o != "5" && *o != "3")
                return refuse("The replay " + name + " has TRAFFIC Extreme as \"" + *o + "\", which this version does not know: "
                              "it was made by a newer version of the port.", b3native::StartWord::kReplayNewer, {std::string(b3native::replay::version_base(replay_in->version))});
            extreme_scale = *o == "3" ? 3.0f : 5.0f;
            extreme_headroom = *o == "5h";
        } else {
            extreme_scale = 3.0f;   // (a recording from before extreme5: Extreme was x3, the PS2's budget)
            extreme_headroom = false;
        }
        extreme_entry = true;   // (recorded again: what it played as)
        replay_unlock_all = 0;   // unlockall: a replay plays with the switch it was recorded with (none: before it, off)
        if (const std::string* o = replay_in->option("unlock_everything")) replay_unlock_all = std::atoi(o->c_str()) != 0 ? 1 : 0;
        if (const std::string* o = replay_in->option("rival_choice")) {   // chooserivals: RIVALS' CARS Chosen's cars as recorded
            replay_rival_choice.assign(7, 0);
            std::size_t at = 0;
            for (int i = 0; i < 7 && at <= o->size(); ++i) {
                replay_rival_choice[std::size_t(i)] = std::atoi(o->c_str() + at);
                const std::size_t comma = o->find(',', at);
                if (comma == std::string::npos) break;
                at = comma + 1;
            }
        }
        if (const std::string* o = replay_in->option("mixed_rivals")) {   // mixedfix
            if (*o != "2")
                return refuse("The replay " + name + " has RIVALS' CARS Mixed as \"" + *o + "\", which this version does not know: "
                              "it was made by a newer version of the port.", b3native::StartWord::kReplayNewer, {std::string(b3native::replay::version_base(replay_in->version))});
            mixed_v2 = true;
        } else {
            mixed_v2 = false;   // (a recording from before mixedfix: Mixed drawn as 1.4.0 did)
        }
        std::printf("native_play: replay: TRAFFIC Extreme as recorded: x%d, %s\n", int(extreme_scale),
                    extreme_headroom ? "with the frame budget's headroom" : !replay_in->option("extreme_traffic")
                    ? "the PS2's budget (a recording from before Extreme x5)" : "the PS2's budget");
        if (const std::string* o = replay_in->option("movie_skip")) movie_skip_on = *o == "1";
        if (const std::string* o = replay_in->option("explore_movies")) explore_movies = *o == "1";
        env_unset("B3NATIVE_SAVES_ROOT");
        saves.clear();
        if (replay_in->card) {   // the card as it was at the recording's boot, in a folder of its own
            std::error_code ec;
            replay_card = std::filesystem::temp_directory_path(ec) /
                          b3native::replay_card::folder_name(own_pid(), std::uint64_t(std::chrono::steady_clock::now().time_since_epoch().count()));
            std::filesystem::create_directories(replay_card, ec);
            replay_card_guard.set(replay_card);
            install_card_signals(replay_card, b3native::save::profile_file(replay_card, replay_in->card_slot));
            std::ofstream f(b3native::save::profile_file(replay_card, replay_in->card_slot), std::ios::binary);
            f.write(reinterpret_cast<const char*>(replay_in->card_sav.data()), std::streamsize(replay_in->card_sav.size()));
            f.close();
            if (ec || !f || !b3native::save::write_active_slot(replay_card, replay_in->card_slot, &why))
                return refuse("No room for the replay's memory card in " + replay_card.string() + ".");
            if (!replay_in->boards.empty()) {   // records3: the card's records boards as the recording started (replay_file.h BRDS)
                const std::filesystem::path bdir = replay_card / "records" / std::to_string(replay_in->card_slot);
                std::filesystem::create_directories(bdir, ec);
                for (const auto& [name, bytes] : replay_in->boards) {
                    if (name.empty() || name.find_first_of("/\\.:") != std::string::npos) continue;   // (a file name only)
                    std::ofstream bf(bdir / (name + ".b3rec"), std::ios::binary);
                    bf.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
                }
                std::printf("native_play: replay: its card's %zu records board(s) in the throwaway copy\n", replay_in->boards.size());
            }
            saves = replay_card.string();
            env_set("B3NATIVE_CARD_PERSIST", "1");
            env_set("B3NATIVE_CARD_THROWAWAY", "1");   // saveflow: no folder lock, no SAVED bubble for it (save_store.h)
        }
        std::printf("native_play: replaying %s: recorded %s by %s, %s long (to VBlank %llu), %zu pad ops, %zu checkpoints, %s; "
                    "the window's controls are ignored (Start pauses it)\n",
                    replay_file.c_str(), replay_in->info_value("recorded") ? replay_in->info_value("recorded")->c_str() : "?",
                    replay_in->version.c_str(), b3native::replay::format_length(replay_in->vblanks).c_str(),
                    static_cast<unsigned long long>(replay_in->vblanks), replay_in->pads.size(), replay_in->checks.size(),
                    replay_in->card ? ("its card (profile " + std::to_string(replay_in->card_slot) + ") in a throwaway copy").c_str() : "no memory card");
        std::fflush(stdout);
    }
    if (game.empty()) if (const auto g = b3io::getenv("B3_GAME_DIR")) game = *g;   // fsrobust: the wide value
    // T2 (review): launcher.ini there but not read: the game does not start on a guess (another game folder, the default
    // save folder's saves); said in the player's language (pc_settings.ini's, when that reads)
    auto launcher_ini_unread = [&]() {
        const std::string lang = box_language();   // (langfix: guarded: whatever throws, English)
        const std::string text = b3native::start_word(b3native::StartWord::kSettingsUnread, lang);
        if (!offscreen) tell_user(b3native::start_word(b3native::StartWord::kTitleCannotStart, lang), text, exe_dir);
        std::fprintf(stderr, "native_play: launcher.ini could not be read: not started (%s)\n", text.c_str());
        return 2;
    };
    if (game.empty() && !offscreen) {   // started directly (not by the launcher): the launcher's choice
        bool unread = false;
        game = launcher_game_dir(&unread);
        if (unread) return launcher_ini_unread();
        if (!game.empty()) std::printf("native_play: game data folder from launcher.ini: %s\n", game.c_str());
    }
    if (elf.empty()) if (const auto e = b3io::getenv("B3_ELF")) elf = *e;
    if (elf.empty() && !game.empty()) {   // eudisc: the disc's program, the US one or a European one (b3asset/usprogram.h)
        std::filesystem::path prog;
        elf = b3asset::usprogram::program_on(b3io::u8path(game), &prog).empty() ? game + "/SLUS_210.50" : b3io::u8string(prog);
    }
    g_box_game = game;   // langfix: from here the boxes may take the disc's language (box_language)
    if (elf.empty() || game.empty()) {
        if (!offscreen)
            tell_word(b3native::StartWord::kTitleNoGameData, b3native::StartWord::kNoGameData, exe_dir);
        std::fprintf(stderr, "native_play: --game <disc folder or image (.iso / .bin / .chd)> (or B3_GAME_DIR) needed\n");
        return 2;
    }
    if (!(hz > 1 && hz < 1000)) hz = 59.94;
    // save1: the card is the user's profile file (src/native/save_store.h); B3NATIVE_SAVES_ROOT set by the caller wins
    {
        auto set_env = [](const char* name, const std::string& v) { b3io::setenv(name, v); };   // fsrobust: UTF-8
        const char* given = std::getenv("B3NATIVE_SAVES_ROOT");
        bool ini_unread = false;   // (T2: launcher.ini there but not read: stopped, said -- never the default folder instead)
        const bool asks = saves.empty() && !(given && *given) && !offscreen && replay_pad.empty() && replay_file.empty();
        const std::filesystem::path chosen = asks ? b3native::save::chosen_saves_root(b3native::save::user_data_dir(), &ini_unread)
                                                  : std::filesystem::path();
        if (ini_unread) return launcher_ini_unread();
        if (!saves.empty()) set_env("B3NATIVE_SAVES_ROOT", saves);
        else if (asks && !chosen.empty()) {
            // 1.1: the folder chosen on the launcher's Saves page (launcher.ini saves_dir). Not made when it is not there
            // (a cloud drive or a network share not connected): this run has no memory card, and the player is told
            const std::filesystem::path d = chosen;
            std::error_code ec;
            std::string root;
            if (std::filesystem::is_directory(d, ec)) {
                root = b3io::u8string(d);   // fsrobust: UTF-8 (set wide on Windows; read with b3io::getenv)
            }
            const std::u8string u8 = d.u8string();
            const std::string shown(u8.begin(), u8.end());
            if (!root.empty()) set_env("B3NATIVE_SAVES_ROOT", root);
            else
                tell_word(b3native::StartWord::kTitleSaveFolder, b3native::StartWord::kSaveFolder, exe_dir, {shown});
        } else if (!(given && *given) && !offscreen && replay_pad.empty() && replay_file.empty()) {
            const std::filesystem::path d = b3native::save::default_saves_root();
            std::error_code ec;
            if (!d.empty()) std::filesystem::create_directories(d, ec);
            if (!d.empty() && !ec) set_env("B3NATIVE_SAVES_ROOT", b3io::u8string(d));
            else std::fprintf(stderr, "native_play: no saves folder (%s): no memory card this run\n", d.empty() ? "no user data folder" : ec.message().c_str());
        }
        if (const auto root = b3io::getenv("B3NATIVE_SAVES_ROOT")) {
            if (!std::getenv("B3NATIVE_CARD_PRESENT_VBLANK")) set_env("B3NATIVE_CARD_PRESENT_VBLANK", "0");
            if (!std::getenv("B3NATIVE_CARD_PERSIST")) set_env("B3NATIVE_CARD_PERSIST", "1");   // the game's saves to the .sav
            std::printf("native_play: saves in %s (profile %d)\n", root->c_str(), b3native::save::read_active_slot(b3io::u8path(*root)));
        } else {
            std::printf("native_play: no saves folder (--saves / B3NATIVE_SAVES_ROOT): the game has no memory card\n");
        }
    }

    // modkit1 (mod kit part 1, docs/modding/DESIGN.md §1): the active mods' data overlay in the platform's disc layer.
    // No mods: no overlay (platform_disc.cpp reads the disc exactly as before).
    b3mod::Overlay mod_overlay;
    std::string mod_ids;   // "a,b" (the pad recording's mods line)
    // onlinelag: B3NATIVE_RENDER_EXTRA: more renderer options when the launcher starts the game (e.g. a tester's
    // "--latency-log <csv>"; the launcher passes its environment on)
    if (const char* e = std::getenv("B3NATIVE_RENDER_EXTRA"); e && *e) render_args += std::string(render_args.empty() ? "" : " ") + e;
    std::string mod_render_args;   // modkit1b: the set for the renderer (b3mod::renderer_args)
    int mods_safe_off = 0;         // modkit1b: mods safe mode left off
    // sdk2b: what the code mods' loader needs from here (the installed mods, the selection in order, the folders)
    std::vector<b3mod::Mod> mods_found;
    std::vector<const b3mod::Mod*> mods_selected;
    b3mod::PatchEnv mods_penv;   // patches3: [files] patches, for the first build and the rebuild after code mods load
    std::function<bool(const std::string&)> mods_disc_lacks;   // gameplay mods: the played disc surely lacks a file
    std::filesystem::path mods_pref, mods_root;
    std::string mods_from;
    std::map<std::string, std::string> code_refused, code_digest;   // id -> why it does not load (trust) / the library's SHA-256
    std::string guards_off;   // hostfix: why the guest RAM guards are off this run (empty: on; B3_GUEST_GUARDS=0: the backend)
    {
        if (!mods_given)
            if (const char* e = std::getenv("B3NATIVE_MODS"); e && *e) { mods_arg = e; mods_given = true; }
        if (mods_dir.empty())
            if (const auto e = b3io::getenv("B3NATIVE_MODS_DIR")) mods_dir = *e;
        const std::filesystem::path pref = b3native::save::user_data_dir();
        const std::filesystem::path root = !mods_dir.empty() ? b3io::u8path(mods_dir)
                                           : pref.empty()     ? std::filesystem::path()
                                                              : b3mod::mods_folder(pref);
        std::vector<std::string> ids;
        std::string from;
        if (replay_in && !mods_given) {   // replay1 + modkit1: a replay plays with the mods it was recorded with
            const std::string* rec = replay_in->option("mods.ids");
            mods_arg = rec ? *rec : "none";
            mods_given = true;
        }
        if (mods_given) {
            ids = b3mod::split_ids(mods_arg);
            from = replay_in ? "the replay" : "--mods";
        } else if (!offscreen && !pref.empty()) {
            b3mod::Order order;
            if (b3mod::load_order(b3mod::order_file(pref), order)) {
                ids = b3mod::enabled_ids(order);
                from = "mods.ini";
            }
        }
        // hostfix: the guest RAM guards (b3settings::safe_mode_guards_off): safe mode asked for (the launcher's START IN
        // SAFE MODE: --safe-mode; B3_SAFE_MODE=1) starts with them off, the workaround for a "guest memory overrun" crash.
        // Safe mode chosen after two runs that did not end cleanly (run_state.ini, read here before the renderer writes
        // it, as for the mods below) keeps them on unless the previous run's log shows such an overrun.
        {
            const char* env = std::getenv("B3_SAFE_MODE");
            b3settings::StartDecision d;
            d.forced = d.safe = safe_mode || (env && std::strcmp(env, "1") == 0);
            if (!d.safe && !offscreen && !pref.empty() && !std::getenv("B3_NO_USER_SETTINGS") && render_args.find("--settings") == std::string::npos)
                d = b3settings::start_run(b3settings::load_run_state(b3mod::path_utf8(pref / "run_state.ini")), false);
            bool overrun = false;
            std::string last_log;
            if (d.safe && !d.forced && !pref.empty()) {   // the previous run's log (this run's is the newest)
                const std::filesystem::path dir = b3port::runlog::logs_dir(pref);
                const std::string mine = b3native::runlog::logging() ? b3port::runlog::detail::run_of(b3io::u8path(b3native::runlog::state().path)) : "";
                for (const std::string& r : b3port::runlog::runs(dir))
                    if (r != mine) { last_log = b3mod::path_utf8(dir / (r + ".log")); break; }
                overrun = !last_log.empty() && b3settings::log_shows_guard_overrun(last_log);
            }
            guards_off = b3settings::safe_mode_guards_off(d, overrun);
            if (d.safe && !d.forced)
                std::printf("native_play: safe mode (the last runs did not end cleanly): guest RAM guards %s (%s)\n", guards_off.empty() ? "stay on" : "off",
                            last_log.empty() ? "no earlier run log" : ((overrun ? "a guest memory overrun in " : "no guest memory overrun in ") + last_log).c_str());
        }
        // modkit1b: safe mode starts without mods. The renderer decides safe mode for a window run (b3replay main.cpp:
        // run_state.ini beside pc_settings.ini, then writes it); this reads the same file first, without writing it, so
        // both make the same decision.
        if (!ids.empty() && !offscreen && !pref.empty() && !std::getenv("B3_NO_USER_SETTINGS") && render_args.find("--settings") == std::string::npos) {
            const char* env = std::getenv("B3_SAFE_MODE");
            const bool force = safe_mode || (env && std::strcmp(env, "1") == 0);
            const b3settings::StartDecision d = b3settings::start_run(b3settings::load_run_state(b3mod::path_utf8(pref / "run_state.ini")), force);
            if (d.safe) {
                std::printf("native_play: mods: SAFE MODE (%s): this run starts without mods (%zu on in %s)\n",
                            d.forced ? "asked for" : "the last runs did not end cleanly", ids.size(), from.c_str());
                mods_safe_off = int(ids.size());
                ids.clear();
            }
        }
        mods_pref = pref;
        mods_root = root;
        mods_from = from;
        // sdk2b / tune4: Developer mods, one switch: --developer-mods / B3NATIVE_DEVELOPER_MODS=1, else in a window run
        // PC SETTINGS > MODS > DEVELOPER MODS (pc_settings.ini developer_mods, which the launcher's Mods page
        // toggles too; read here as the renderer will read it: tools/native/tuning_console.h developer_mods_on)
        if (const char* e = std::getenv("B3NATIVE_DEVELOPER_MODS"); e && *e == '1') developer_mods = true;
        if (!developer_mods && !offscreen) developer_mods = b3native::developer_mods_on(render_args, pref);
        // robust: a mod whose files stop the program while they are read here (a patch, a texture), before the renderer
        // has marked this run as running, still counts as a run that did not end cleanly (safe mode after two): the mark
        // the renderer will write, written first; put back as it was once the files are read (any way this scope ends
        // but a crash)
        struct EarlyRunMark {
            std::string path;
            bool had = false;
            b3settings::RunState prev;
            ~EarlyRunMark() {
                if (path.empty() || std::uncaught_exceptions() > 0) return;
                if (had) b3settings::save_run_state(path, prev);
                else std::filesystem::remove(b3io::u8path(path));
            }
        } early_mark;
        const bool early_test = !ids.empty() && !g_test_stop.kind.empty() && !settings_in(render_args).empty();   // (the checks)
        if (early_test ||
            (!ids.empty() && !offscreen && !pref.empty() && !std::getenv("B3_NO_USER_SETTINGS") && render_args.find("--settings") == std::string::npos)) {
            const std::filesystem::path f =
                early_test ? b3io::u8path(settings_in(render_args)).parent_path() / "run_state.ini" : pref / "run_state.ini";
            early_mark.path = b3mod::path_utf8(f);
            std::error_code ec;
            early_mark.had = std::filesystem::exists(f, ec);
            early_mark.prev = b3settings::load_run_state(early_mark.path);
            if (!b3settings::save_run_state(early_mark.path, b3settings::start_run(early_mark.prev, false).now)) early_mark.path.clear();
        }
        if (!ids.empty()) {
            mods_found = b3mod::discover(root);
            const std::vector<b3mod::Mod>& found = mods_found;
            b3mod::Selection sel = b3mod::select(found, ids);
            mods_selected = sel.mods;
            // patches3: [files] patches are applied to this disc's files (B3_DISC_ROOT, else --game, as the platform reads
            // it), the results kept in <mods folder>/.cache; a mod whose patch does not fit this disc is left out
            const auto droot = b3io::getenv("B3_DISC_ROOT");
            const std::filesystem::path disc_root = b3io::u8path(droot ? *droot : !game.empty() ? game : "data/game");
            mods_penv.cache = b3mod::patch_cache(root);
            mods_penv.read_disc = [disc_root](const std::string& key, std::vector<std::uint8_t>& out) {
                const std::filesystem::path p = b3asset::disc::resolve_ci(disc_root, key);
                return !p.empty() && b3asset::disc::read_file(p, out);
            };
            mods_disc_lacks = [disc_root](const std::string& key) {   // (the disc answered, and has no such file)
                bool error = false;
                return b3asset::disc::resolve_ci(disc_root, key, &error).empty() && !error;
            };
            if (g_test_stop.kind == "early")   // (the checks: nothing catches it, as a mod's file that ends the program)
                throw std::runtime_error("test (B3NATIVE_TEST_STOP=early): the mods' files stopped the program before the renderer");
            mod_overlay = b3mod::Overlay::build(sel.mods, true, &mods_penv);
            sel.errors.insert(sel.errors.end(), mod_overlay.errors().begin(), mod_overlay.errors().end());
            for (const std::string& e : sel.errors) std::fprintf(stderr, "native_play: mods: %s (folder %s)\n", e.c_str(), b3mod::path_utf8(root).c_str());
            if (!sel.errors.empty() && replay_in) {   // replay1: the recording's mods are not all here
                const std::string text = "This replay was recorded with the mods " + mods_arg + ". It plays the same only with "
                                         "the same mods installed, and " + sel.errors.front() + ".";
                std::fprintf(stderr, "native_play: replay: %s\n", text.c_str());
                std::vector<std::string> missing;   // (langfix review: the recording's mods not loaded here, named; else all of them)
                for (const std::string& id : ids)
                    if (std::none_of(sel.mods.begin(), sel.mods.end(), [&](const b3mod::Mod* m) { return m->manifest.id == id; })) missing.push_back(id);
                if (missing.empty()) missing = ids;
                if (!offscreen) tell_word(b3native::StartWord::kTitleReplay, b3native::StartWord::kReplayMods, exe_dir, {name_list(missing, box_language())});
                return 2;
            }
            if (!sel.errors.empty() && mods_given) return 2;   // asked for by name (a script): no silent half set
            {   // online (2026-12-12): the set two players of one online game must share (gameplay mods, data files; not drawn-only)
                const b3mod::OnlineModSet oms = b3mod::online_mod_set(mod_overlay.mods());
                std::string names;
                for (const std::string& n : oms.names) names += (names.empty() ? "" : ", ") + n;
                b3native::platform::online_set_mods(oms.hash, names);
                if (oms.hash) std::printf("native_play: mods: online set %s (%s)\n", b3mod::hex64(oms.hash).c_str(), names.c_str());
            }
            for (const std::string& n : sel.notes) std::printf("native_play: mods: %s\n", n.c_str());   // modkit1b: [requires] order
            for (const b3mod::Mod* m : sel.mods)
                for (const std::string& w : m->warnings) std::printf("native_play: mods: %s: %s\n", m->manifest.id.c_str(), w.c_str());
            for (const b3mod::ActiveMod& m : mod_overlay.mods()) {
                std::printf("native_play: mods: %s %s (\"%s\") from %s: %zu files%s%s, mod hash %s\n", m.id.c_str(), m.version.c_str(),
                            m.name.c_str(), b3mod::path_utf8(m.dir).c_str(), m.files.size(),
                            m.patched ? (" (" + std::to_string(m.patched) + " from patches)").c_str() : "",
                            m.textures.empty() ? "" : " and a texture pack", b3mod::hex64(m.hash).c_str());
                for (const std::string& n : m.notes) std::printf("native_play: mods: %s: %s\n", m.id.c_str(), n.c_str());
                mod_ids += (mod_ids.empty() ? "" : ",") + m.id;
                // sdk2b (DESIGN.md §2.5): a code mod is a program; a window run loads only code the user allowed in
                // the launcher (once per mod id and set of files: the SHA-256 over every library in the mod's folder,
                // in mods-trusted.ini). Offscreen runs (tests, scripts naming the mods) are not asked: a test-only
                // behaviour, the launcher never starts the game offscreen. The loader checks the set again right
                // before it loads the library (CodeMods::load).
                if (m.code.present) {
                    std::printf("native_play: mods: %s: contains code (%s%s)\n", m.id.c_str(),
                                m.library.empty() ? "no library for this system" : b3mod::path_utf8(m.library).c_str(),
                                m.code.gameplay ? "; changes gameplay" : "");
                    if (!m.library.empty()) code_digest[m.id] = b3mod::trust_digest(m.dir, m.code, m.script);
                    if (!m.library.empty() && code_digest[m.id].empty())
                        code_refused[m.id] = "its libraries could not be read (to check them against what you allowed)";
                    else if (!offscreen && !m.library.empty() && !b3mod::trusted(pref, m.id, code_digest[m.id]))
                        code_refused[m.id] = "its code is not allowed to run yet (new, or a library in it changed): turn the mod on again on the launcher's Mods page and allow it";
                }
                if (m.script.present) {   // lua6: a script (sandboxed: no trust question, unless it says unsafe = yes)
                    std::printf("native_play: mods: %s: a script (%s; %s)\n", m.id.c_str(), m.script.main_file.c_str(),
                                m.script.unsafe ? "unsafe = yes: may write the game's memory and call or replace its functions"
                                : m.script.gameplay ? "may change gameplay" : "gameplay = no: reads and draws only");
                    // modsec: an unsafe script reaches the game's own code with its values: asked as a code mod is
                    if (m.script.unsafe) {
                        code_digest[m.id] = b3mod::trust_digest(m.dir, m.code, m.script);
                        if (code_digest[m.id].empty())
                            code_refused[m.id] = "its script files could not be read (to check them against what you allowed)";
                        else if (!offscreen && !b3mod::trusted(pref, m.id, code_digest[m.id]))
                            code_refused[m.id] = "its unsafe script is not allowed to run yet (new, or a file in it changed): turn the mod on again on the launcher's Mods page and allow it";
                    }
                }
            }
        }
        if (mod_overlay.empty()) std::printf("native_play: mods: none\n");
        else std::printf("native_play: mods: active (%s; the first wins): %s\n", from.c_str(), b3mod::describe(mod_overlay).c_str());
        b3native::platform::disc::set_overlay(&mod_overlay);
        {   // 1.0.1 (b3asset/language.h): PC SETTINGS > LANGUAGE, the game's text from the player's European disc
            b3settings::Settings ls;
            const std::string sp = b3native::settings_path(render_args, pref);
            const std::string lroot = pref.empty() ? std::string() : b3mod::path_utf8(b3asset::language::imported_root(pref));
            // 1.1: the renderer's PC SETTINGS page lists the same folder's languages (and shows itself in the chosen one)
            if (!lroot.empty()) env_set("B3NATIVE_LANGUAGES_DIR", lroot);
            bool have_settings = !sp.empty() && b3settings::load_file(sp, ls);
            if (tp_args.adopt && !b3native::adoptable_setting(tp_args.adopt_setting, tp_args.adopt_voices)) {   // (not a language to take)
                std::printf("native_play: two-player: the host's language settings (%s, voices %d) not taken: not a language this game has\n",
                            tp_args.adopt_setting.c_str(), tp_args.adopt_voices);
                tp_args.adopt = false;
            }
            if (tp_args.adopt) {   // twoplayer: the host's LANGUAGE / VOICES for this session (its ini not touched; the way back: its own)
                ls.language = tp_args.adopt_setting;
                ls.voices = tp_args.adopt_voices;
                have_settings = true;
                std::printf("native_play: two-player: the host's language settings for this session (%s, voices %d)\n",
                            tp_args.adopt_setting.empty() ? "none" : tp_args.adopt_setting.c_str(), tp_args.adopt_voices);
            }
            const std::string lang_in = ls.language;   // (the settings as given: the language plan's and the pairing's)
            g_stop_box_lang = b3asset::language::normalise(lang_in);   // robust: the stop paths' boxes (start_words.h)
            {   // langfix (review): the boxes' language settled here, read once: from now on no box reads a file
                std::string settled = g_stop_box_lang;
                try {
                    if (settled.empty() && !game.empty()) settled = b3asset::language::normalise(b3asset::language::disc_default(b3io::u8path(game)));
                } catch (...) {
                    settled.clear();
                }
                g_box_lang.settle(settled);
            }
            const int voices_in = ls.voices;
            // eudisc (1.6.0): a European disc has no US text (DATA/GLOBALUS.BIN): its own languages, read from the disc
            // (no import); the settings' LANGUAGE when the disc or the imported folder has it, else the disc's first (UK
            // English on the En/Es/Nl/Sv disc, French on the Fr/De/It one). The game's DJ banks and English movies it
            // lacks come from the disc's languages (platform_disc.h set_dj_voice / set_disc_movies, below)
            // jpdisc: the Japanese disc (SLPM_657.19) likewise has no US text: its own Japanese, DJ and movies, as a
            // European disc's (the game shows them in the Japanese program's fonts, b3asset/usprogram.h jp_fonts)
            const std::string disc_rel = game.empty() ? std::string() : b3asset::usprogram::release_of(b3asset::usprogram::program_on(b3io::u8path(game)));
            const bool eu_disc = !game.empty() && b3asset::language::own_text(b3io::u8path(game));   // (discfix D3: the one rule)
            b3native::disc_info_now().eu = disc_rel == "EU";   // (disc_compat.h: what a two-player session agrees on disc-wise)
            b3native::disc_info_now().jp = disc_rel == "JP";
            b3native::platform::disc::set_japanese_font(disc_rel == "JP");   // (jpdisc: a table the game gets fixed for its font)
            b3native::save::set_exit_copy_release(disc_rel);   // langfix (review): a rescue copy records its disc
            b3native::disc_info_now().kr = !game.empty() &&
                                           b3asset::usprogram::release_of(b3asset::usprogram::program_on(b3io::u8path(game))) == "KR";
            // (twoplayer review: the text a session would use -- the language resolved here, not language_text(), which a
            //  mod's GLOBALUS.BIN overrides in a run with mods; a session runs without them)
            std::string text_code = "disc";
            if (eu_disc) {
                std::vector<std::string> codes;
                for (const auto& l : b3asset::language::on_disc(b3io::u8path(game)))
                    if (l.supported) codes.push_back(l.code);
                const std::string want = have_settings ? b3asset::language::normalise(ls.language) : std::string();
                const bool on_disc = std::find(codes.begin(), codes.end(), want) != codes.end();
                bool imported = !on_disc && !want.empty() && !lroot.empty() && !b3asset::language::file(b3io::u8path(lroot), want, false).empty();
                // jpdisc (review): on the Japanese disc an imported language only when its font draws all of it; else JA, said
                if (imported && disc_rel == "JP" &&
                    !b3asset::language::drawable(b3io::u8path(lroot), want, b3asset::jp::menu_font_chars(b3io::u8path(game)))) {
                    imported = false;
                    std::printf("native_play: Japanese disc: LANGUAGE %s (%s) is imported, but this disc's font cannot draw all of its "
                                "text: the disc's Japanese\n", want.c_str(), b3asset::language::name_of(want).c_str());
                }
                std::string code = want;
                if (!on_disc && !imported) code = b3asset::language::disc_default(b3io::u8path(game));   // (as the settings pages show it)
                // discfix: the boxes below in the player's LANGUAGE (start_words.h), else the disc's own language
                const std::string box_lang = [&] {
                    const std::string c = b3asset::language::normalise(lang_in);
                    return !c.empty() ? c : b3asset::language::disc_default(b3io::u8path(game));
                }();
                // discfix (D1): a language whose tables the game cannot take is refused (platform_disc set_language): English
                // instead (UK English, the disc's or imported), else the disc's default, else its other languages -- said
                std::string refused;   // the first refusal's
                bool set = false;
                for (const b3native::TextTry& t : b3native::text_tries(game, lroot, codes, code, disc_rel == "JP")) {   // (language_plan.h)
                    if (!b3native::platform::disc::set_language(t.from_disc ? game : lroot, t.code)) {
                        if (refused.empty()) refused = b3native::platform::disc::language_problem();
                        continue;
                    }
                    set = true;
                    text_code = code = t.code;
                    std::printf("native_play: %s disc (%s): language %s (%s), %s\n", disc_rel == "JP" ? "Japanese" : "European",
                                b3asset::usprogram::program_on(b3io::u8path(game)).c_str(), t.code.c_str(), b3asset::language::name_of(t.code).c_str(),
                                t.from_disc ? "the disc's own" : ("imported in " + lroot).c_str());
                    if (!refused.empty()) {
                        const std::string text = b3native::start_word_f(b3native::StartWord::kRefusedDisc, box_lang,
                                                                        {b3asset::language::own_name(refused), b3asset::language::own_name(t.code)});
                        if (!offscreen) tell_user(b3native::start_word(b3native::StartWord::kTitleLanguage, box_lang), text, exe_dir);
                        else std::fprintf(stderr, "native_play: language: %s\n", text.c_str());
                    }
                    break;
                }
                ls.language = code;
                if (!set && !b3native::platform::disc::text_from_mod() &&
                    b3asset::disc::resolve_ci(b3io::u8path(game), "DATA/GLOBALUS.BIN").empty()) {
                    // (no text the game can take: a European or Japanese disc has no US table to fall back on -- its tables
                    //  refused, or none there at all: either way it would start into a DATA/GLOBALUS.BIN that is not there)
                    const std::string text = !refused.empty() ? b3native::start_word(b3native::StartWord::kNoText, box_lang)
                                                              : b3native::start_word(b3native::StartWord::kNoLanguageFiles, box_lang);
                    if (!offscreen) tell_user(b3native::start_word(b3native::StartWord::kTitleCannotStart, box_lang), text, exe_dir);
                    else std::fprintf(stderr, "native_play: %s\n", text.c_str());
                    return 2;
                }
                if (!set) std::printf("native_play: European disc: no language of its own found (%s)\n", want.c_str());
            } else if (have_settings && !lroot.empty() && !ls.language.empty()) {
                if (b3native::platform::disc::set_language(lroot, ls.language) && (text_code = b3asset::language::normalise(ls.language), true))
                    std::printf("native_play: language %s (%s), imported in %s\n", ls.language.c_str(), b3asset::language::name_of(ls.language).c_str(), lroot.c_str());
                else if (const std::string refused = b3native::platform::disc::language_problem(); !refused.empty()) {   // discfix (D1)
                    const std::string box_lang = b3asset::language::normalise(ls.language);
                    const std::string text = b3native::start_word_f(b3native::StartWord::kRefusedImported, box_lang,
                                                                    {b3asset::language::own_name(refused), b3asset::language::own_name("US")});
                    if (!offscreen) tell_user(b3native::start_word(b3native::StartWord::kTitleLanguage, box_lang), text, exe_dir);
                    else std::fprintf(stderr, "native_play: language: %s\n", text.c_str());
                    std::printf("native_play: language %s refused; the game's own text (English)\n", ls.language.c_str());
                } else
                    std::printf("native_play: language %s: not imported (%s); the game's own text (English)\n", ls.language.c_str(), lroot.c_str());
            }
            // krdisc: the Korean disc (SLKA_252.06, the English game) has the US table with the European discs' one string
            // more ("DISCONNECT" before the US game's 2871): with no other language chosen, its table in the US ids
            // (platform_disc set_language's us_order); the text is the game's own English ("disc")
            if (!eu_disc && b3native::platform::disc::language_text().empty() &&
                b3asset::usprogram::release_of(b3asset::usprogram::program_on(b3io::u8path(game))) == "KR") {
                if (b3native::platform::disc::set_language(game, "US"))
                    std::printf("native_play: Korean disc (SLKA_252.06): the game's English text, its table in the US ids\n");
                else if (const std::string refused = b3native::platform::disc::language_problem();
                         !refused.empty() && !b3native::platform::disc::text_from_mod()) {   // discfix (D1): no other text there
                    const std::string box_lang = b3asset::language::normalise(ls.language);
                    const std::string text = b3native::start_word(b3native::StartWord::kNoText, box_lang);
                    if (!offscreen) tell_user(b3native::start_word(b3native::StartWord::kTitleCannotStart, box_lang), text, exe_dir);
                    else std::fprintf(stderr, "native_play: %s\n", text.c_str());
                    return 2;
                } else
                    std::printf("native_play: Korean disc (SLKA_252.06): its English table not found; the disc's as it is\n");
            }
            // 1.3.0 VOICES (b3asset/language.h dj_*, training_voice.h): with LANGUAGE French / German / Italian / Spanish and
            // VOICES Language, the race training's narration in it (installed below) and the DJ when its banks are imported.
            // A replay plays with the voices it was recorded with (its "voice" and "dj_voice" options; none: English)
            namespace L = b3asset::language;
            if (!lroot.empty()) b3native::platform::disc::set_languages_root(lroot);   // the training's localized pictures
            std::string voice = !sp.empty() && ls.voices == 0 && L::dj_letter(ls.language) ? L::normalise(ls.language) : std::string();
            std::string dj = voice;
            // eudisc: the DJ's voices on the European disc itself; one without the English banks (Fr/De/It) plays the DJ
            // in the text's language when the disc has it, else its first (2026-12-20: the disc's language by
            // default; the game's own DJ setting still turns it off). Its English movies it lacks: the same language's
            std::vector<L::DjVoice> disc_dj;
            bool disc_english_dj = true;
            if (eu_disc) {
                disc_dj = L::dj_on_disc(b3io::u8path(game));
                disc_english_dj = !b3asset::disc::resolve_ci(b3io::u8path(game), "TRACKS/E_DJGEN.RWS").empty();
                auto has = [&](const std::string& c) {
                    return std::any_of(disc_dj.begin(), disc_dj.end(), [&](const L::DjVoice& v) { return v.code == c; });
                };
                if (!disc_english_dj && (dj.empty() || !has(dj)) && !disc_dj.empty()) dj = has(L::normalise(ls.language)) ? L::normalise(ls.language) : disc_dj.front().code;
                std::string tag = L::training_tag(ls.language);
                if (tag.empty() && !disc_dj.empty()) tag = L::training_tag(dj);
                if (tag.empty() && L::normalise(ls.language) == "DU") tag = "DUT";
                if (tag.empty() && L::normalise(ls.language) == "SW") tag = "SWE";
                b3native::platform::disc::set_disc_movies(tag);
                std::printf("native_play: %s disc: DJ %s%s; movies the disc lacks in English: %s\n", disc_rel == "JP" ? "Japanese" : "European",
                            dj.empty() ? "English" : dj.c_str(),
                            disc_english_dj ? "" : " (no English DJ on this disc)", tag.empty() ? "none" : tag.c_str());
            }
            if (replay_in) {
                const std::string* o = replay_in->option("voice");
                const std::string* d = replay_in->option("dj_voice");
                voice = o ? L::normalise(*o) : std::string();
                dj = d ? L::normalise(*d) : std::string();
            }
            g_voice_code = voice;
            if (!voice.empty()) {
                // the training's pictures: the imported ones when there, else the English; a replay plays the ones it had
                bool pictures = b3native::platform::disc::training_pictures(voice);
                if (replay_in) {
                    const std::string* tp = replay_in->option("training_pictures");
                    const bool want = tp && *tp == "imported";
                    if (want && !pictures) {
                        std::fprintf(stderr, "native_play: replay: recorded with the race training videos in %s, not imported here\n", L::name_of(voice).c_str());
                        if (!offscreen)
                            tell_word(b3native::StartWord::kTitleReplay, b3native::StartWord::kReplayVoice, exe_dir, {L::own_name(voice)});
                        return 2;
                    }
                    pictures = want;
                }
                b3native::platform::disc::use_training_pictures(pictures);
                g_training_pictures = pictures;
                std::printf("native_play: voices %s (%s): the race training's narration, its pictures %s\n", voice.c_str(), L::name_of(voice).c_str(),
                            pictures ? "imported" : "English");
            }
            if (!dj.empty()) {
                const bool dj_on_disc = std::any_of(disc_dj.begin(), disc_dj.end(), [&](const L::DjVoice& v) { return v.code == dj; });
                const std::string droot = dj_on_disc ? game : pref.empty() ? std::string() : b3mod::path_utf8(L::dj_root(pref, dj));
                if (b3native::platform::disc::set_dj_voice(droot, dj)) {
                    const auto disc_env = b3io::getenv("B3_DISC_ROOT");   // (set from --game further on when unset)
                    g_dj_banks = b3native::platform::disc::dj_banks(disc_env ? *disc_env : game);   // every bank decided now (the replay's "dj_banks")
                    g_dj_content = b3native::platform::disc::dj_content(disc_env ? *disc_env : game);   // (the session identity's)
                    std::printf("native_play: dj voice %s (%s), imported in %s; banks %s\n", dj.c_str(), L::name_of(dj).c_str(), droot.c_str(),
                                g_dj_banks.c_str());
                    const std::string* want = replay_in ? replay_in->option("dj_banks") : nullptr;
                    if (replay_in && (!want || *want != g_dj_banks)) {
                        const std::string text = "This replay was recorded with other DJ banks in " + L::name_of(dj) + " (" +
                                                 (want ? *want : std::string("none")) + ", here " + g_dj_banks + "), so it would not play the same.";
                        std::fprintf(stderr, "native_play: replay: %s\n", text.c_str());
                        if (!offscreen) tell_word(b3native::StartWord::kTitleReplay, b3native::StartWord::kReplayCannot, exe_dir, {}, true);
                        return 2;
                    }
                } else if (replay_in) {
                    std::fprintf(stderr, "native_play: replay: recorded with the DJ in %s, not imported here\n", L::name_of(dj).c_str());
                    if (!offscreen) tell_word(b3native::StartWord::kTitleReplay, b3native::StartWord::kReplayVoice, exe_dir, {L::own_name(dj)});
                    return 2;
                } else
                    std::printf("native_play: dj voice %s: not imported (%s); the English DJ\n", dj.c_str(), droot.c_str());
            } else if (!replay_in && ls.voices == 1 && L::dj_letter(ls.language))
                std::printf("native_play: voices: English (VOICES)\n");
            // twoplayer review: what the language settings decide, all of it game-side (the text in guest RAM, the
            // narration, the DJ's banks, the training pictures, the European disc's movies): a session's two copies must
            // have the same (the pairing refuses another, said; the session's identity too)
            const std::string tid_language = "text=" + b3native::LanguagePlan::text_language(text_code);   // (English the same on both discs)
            const std::string tid_voices = "voice=" + voice + ";pictures=" + (g_training_pictures ? "1" : "0") + ";dj=" + dj + ";djfiles=" + g_dj_content;
            const std::string tid_disc = b3native::disc_session_part(b3native::disc_info_now());
            g_text_identity = tid_language + ";" + tid_voices + ";" + tid_disc;
            g_text_language = tid_language;
            g_text_voices = tid_voices;
            b3native::platform::online_set_text_identity(tid_language, tid_voices, tid_disc, L::normalise(lang_in), voices_in);
            {   // twoplayer: the planner (language_plan.h) -- what another setting gives here -- and its check against this start
                const auto disc_env = b3io::getenv("B3_DISC_ROOT");
                const std::string game_c = game, lroot_c = lroot, disc_c = disc_env ? *disc_env : std::string();
                const std::filesystem::path pref_c = pref;
                const bool sp_c = !sp.empty();
                if (!replay_in) {   // (a replay's voices are its own: not the settings')
                    const b3native::LanguagePlan own = b3native::plan_language(game, lroot, pref, !sp.empty(), have_settings, lang_in, voices_in, disc_c);
                    if (own.identity() == g_text_identity) {
                        std::printf("native_play: language plan agrees (%s)\n", g_text_identity.c_str());
                        // (the planner given to the pairing only when it agrees with this start: no host's language taken on a guess)
                        b3native::platform::online_set_language_planner([game_c, lroot_c, pref_c, sp_c, disc_c](const std::string& setting, int voices) -> std::uint64_t {
                            if (!b3native::adoptable_setting(setting, voices)) return 0;
                            const b3native::LanguagePlan p = b3native::plan_language(game_c, lroot_c, pref_c, sp_c, true, setting, voices, disc_c);
                            return b3native::online::TwoPlayerPairing::text_parts(p.part_language(), p.part_voices(), p.part_disc());
                        });
                    } else {
                        std::printf("native_play: language plan DIFFERS: planned %s, applied %s (the host's language is never taken this run)\n",
                                    own.identity().c_str(), g_text_identity.c_str());
                    }
                }
            }
        }
        if (replay_in) {   // replay1: the same mods, file for file (the set hash covers each file's size and bytes)
            const std::string* want = replay_in->option("mods.hash");
            const std::string have = mod_overlay.empty() ? std::string() : b3mod::hex64(mod_overlay.set_hash());
            if ((want ? *want : std::string()) != have) {
                const std::string text = "This replay was recorded with mod set " + (want ? *want : std::string("(no mods)")) +
                                         " and the installed mods give " + (have.empty() ? std::string("(no mods)") : have) +
                                         ": a mod's files differ from the recording's, so it would not play the same.";
                std::fprintf(stderr, "native_play: replay: %s\n", text.c_str());
                if (!offscreen) tell_word(b3native::StartWord::kTitleReplay, b3native::StartWord::kReplayMods, exe_dir,
                                          {name_list(b3mod::split_ids(mods_arg == "none" ? std::string() : mods_arg), box_language())});
                return 2;
            }
        }
        std::string why;
        mod_render_args = b3mod::renderer_args(root, mod_overlay, &why);
        if (!why.empty()) std::printf("native_play: mods: %s: the renderer reads the disc's own files\n", why.c_str());
    }

    // the game view (before the first guest call); its renderer is opened here, not at the first poll, so the window
    // and its pad are there from the start
    b3gv_native::Options ro;
    ro.mode = offscreen ? "offscreen" : "window";
    ro.lib = render_lib;
    // mac5: the console clock (save_card.h rtc_now). A window run reads the player's own date and time; a replay reads
    // the clock its recording names; test runs (scripted keys, offscreen) keep the fixed 2004 one, so they stay exact.
    if (const char* given = std::getenv("B3NATIVE_RTC"); !(given && *given)) {
        std::string rtc;
        if (!replay_pad.empty()) {
            b3native::PadReplay peek;
            if (peek.load(replay_pad, b3native::PadReport{})) rtc = peek.rtc();
        } else if (replay_file.empty() && !offscreen && keys.empty()) {   // (a replay: its own clock, or the fixed one)
            const std::time_t now = std::time(nullptr);
            std::tm lt{}, gt{};
#ifdef _WIN32
            localtime_s(&lt, &now);
            gmtime_s(&gt, &now);
#else
            localtime_r(&now, &lt);
            gmtime_r(&now, &gt);
#endif
            long off = (lt.tm_hour - gt.tm_hour) * 3600L + (lt.tm_min - gt.tm_min) * 60L;
            if (lt.tm_year != gt.tm_year) off += lt.tm_year > gt.tm_year ? 86400L : -86400L;
            else if (lt.tm_yday != gt.tm_yday) off += lt.tm_yday > gt.tm_yday ? 86400L : -86400L;
            rtc = std::to_string(static_cast<long long>(now)) + "," + std::to_string(off);
        }
        if (!rtc.empty()) {
#ifdef _WIN32
            _putenv_s("B3NATIVE_RTC", rtc.c_str());
#else
            setenv("B3NATIVE_RTC", rtc.c_str(), 1);
#endif
            std::printf("native_play: console clock from %s (unix seconds, UTC offset)\n", rtc.c_str());
            b3native::own_env_note("B3NATIVE_RTC");   // readfix (R48): read again by a start again (relaunch.h), not this start's
        }
    }
    ro.args = render_args + (safe_mode ? " --safe-mode" : "") + " --native-pad" + (audio && !offscreen ? " --native-audio" : "") +
              (replay_in ? " --replay-playback" : "") +   // media1: a replay's laps and times are not the player's (records.h)
              mod_render_args + (mods_safe_off ? " --mods-safe-off " + std::to_string(mods_safe_off) : "");   // modkit1b
    ro.game = game;
    ro.vblank = &b3native::platform::vblank_count;
    // mac4: the platform reads the disc's files from B3_DISC_ROOT (platform_sif.cpp disc_root; its default is this PC's
    // data/game or the WSL install): --game is that folder unless B3_DISC_ROOT says otherwise
    if (!game.empty() && !std::getenv("B3_DISC_ROOT")) b3io::setenv("B3_DISC_ROOT", game);   // fsrobust: UTF-8, read with b3io::getenv
    b3gv_native::set_movie_picture(&b3native::platform::movie_picture);   // moviefeed
    if (!b3gv_native::install(ro, exe_dir)) return 2;
    Render r;
    {
        const char* lib = std::getenv("B3PORT_RENDER");
#ifdef _WIN32   // win1: the same b3render.dll the capture loads (LoadLibrary returns the one module)
        // dll1114: a UTF-8 path (gameview_native.cpp), its imports from System32 only; a failure's details go to the
        // run log and the message says what the error means (tools/native/render_load.h)
        unsigned long e = ERROR_MOD_NOT_FOUND;
        HMODULE m = lib ? b3native::render_load::load_renderer(lib, &e) : nullptr;
        if (!m) {
            std::fprintf(stderr, "native_play: cannot load the renderer %s (error %lu)\n", lib ? lib : "(none)", e);
            std::fflush(stderr);
            if (!offscreen)
            {   // (langfix: the box short; the loader's own message in the log)
                std::fprintf(stderr, "native_play: %s\n", b3native::render_load::render_load_message(e, lib ? lib : "b3render.dll",
                                                            b3native::runlog::logging() ? b3native::runlog::state().path : std::string()).c_str());
                tell_word(b3native::StartWord::kTitleCannotStart, b3native::StartWord::kRendererMissing, exe_dir, {}, true);
            }
            return 2;
        }
        auto sym = [m](const char* name) { return reinterpret_cast<void*>(GetProcAddress(m, name)); };
#else
        void* m = lib ? dlopen(lib, RTLD_NOW | RTLD_LOCAL) : nullptr;
        if (!m) {   // robust2: told in a box too (macOS, Linux), as on Windows
            const char* err = dlerror();
            const std::string why = err ? err : "not found";
            std::fprintf(stderr, "native_play: cannot load the renderer %s (%s)\n", lib ? lib : "(none)", why.c_str());
            if (!offscreen)
                tell_word(b3native::StartWord::kTitleCannotStart, b3native::StartWord::kRendererMissing, exe_dir, {}, true);
            return 2;
        }
        auto sym = [m](const char* name) { return dlsym(m, name); };
#endif
        r.open = reinterpret_cast<int (*)(const char*)>(sym("b3r_open_main"));
        r.run_main = reinterpret_cast<int (*)()>(sym("b3r_run_main"));
        r.pad_sample = reinterpret_cast<int (*)(int, unsigned char*, float)>(sym("b3r_pad_sample"));
        r.pad_key = reinterpret_cast<void (*)(int, int)>(sym("b3r_pad_key"));
        g_shot_on_moment = reinterpret_cast<void (*)(unsigned)>(sym("b3r_shot_on_moment"));   // [menus hook] (checks: B3NATIVE_SHOTS_ON)
        g_shot_at = reinterpret_cast<void (*)(unsigned)>(sym("b3r_shot_at"));   // moments (checks: B3NATIVE_MOMENTS_SHOTS)
        r.results_esc = reinterpret_cast<int (*)()>(sym("b3r_results_esc"));   // [menus hook] RESULTS' Esc
        r.results_t = reinterpret_cast<int (*)()>(sym("b3r_results_t"));       // [menus hook] RESULTS' T
        r.room_space = reinterpret_cast<int (*)()>(sym("b3r_room_space"));     // [menus hook] the host's Space in the ROOM
        r.room_t = reinterpret_cast<int (*)()>(sym("b3r_room_t"));             // [menus hook] the keyboard's T in the ROOM
        r.room_esc = reinterpret_cast<int (*)()>(sym("b3r_room_esc"));         // roominput: the keyboard's Esc in the ROOM
        r.results_pad_chat = reinterpret_cast<int (*)()>(sym("b3r_results_pad_chat"));   // [menus hook] a pad's R1 on RESULTS
        r.focused = reinterpret_cast<int (*)()>(sym("b3r_focused"));
        r.pad_context = reinterpret_cast<void (*)(int)>(sym("b3r_pad_context"));
        r.quit_requested = reinterpret_cast<int (*)()>(sym("b3r_quit_requested"));
        r.restart_requested = reinterpret_cast<int (*)()>(sym("b3r_restart_requested"));   // nextstart
        r.close = reinterpret_cast<int (*)(std::uint32_t)>(sym("b3r_close"));
        r.perf_on = reinterpret_cast<int (*)()>(sym("b3r_perf_on"));   // perf3
        r.perf_add = reinterpret_cast<void (*)(int, std::uint64_t)>(sym("b3r_perf_add"));
        r.audio_push = reinterpret_cast<void (*)(const std::int16_t*, std::size_t)>(sym("b3r_audio_push"));
        r.audio_late = reinterpret_cast<unsigned long long (*)()>(sym("b3r_audio_late"));   // stutter
        r.audio_quiet = reinterpret_cast<void (*)(int)>(sym("b3r_audio_quiet"));            // loadaudio
        r.feed_full = reinterpret_cast<int (*)()>(sym("b3r_feed_full"));                    // trafmem
        r.feed_hold = reinterpret_cast<unsigned (*)()>(sym("b3r_feed_hold"));               // trafmem
        r.tune_script_wait = reinterpret_cast<int (*)()>(sym("b3r_tune_script_wait"));      // tuning_check
        r.settings_open = reinterpret_cast<int (*)()>(sym("b3r_settings_open"));
        r.settings_active = reinterpret_cast<int (*)()>(sym("b3r_settings_active"));
        r.set_paused = reinterpret_cast<void (*)(int)>(sym("b3r_set_paused"));   // photo mode
        if (auto set_flush = reinterpret_cast<void (*)(void (*)())>(sym("b3r_set_crash_flush")); set_flush && b3native::g_crash_flush)
            set_flush(b3native::g_crash_flush);   // runlogflake: b3render's uncaught report drains the run log too
        r.photo_row = reinterpret_cast<int (*)()>(sym("b3r_photo_row"));   // photorow1
        r.photo_enter = reinterpret_cast<int (*)()>(sym("b3r_photo_enter"));
        g_photo_row = r.photo_row;
        g_settings_back = reinterpret_cast<int (*)()>(sym("b3r_settings_back"));   // settingsback (an older b3render: none)
        r.game_mods = reinterpret_cast<int (*)()>(sym("b3r_game_mods"));   // options3
        g_game_mods = r.game_mods;
        r.date_format = reinterpret_cast<int (*)()>(sym("b3r_date_format"));   // mac5
        r.speed_units = reinterpret_cast<int (*)()>(sym("b3r_speed_units"));   // units1
        r.boot_to = reinterpret_cast<int (*)()>(sym("b3r_boot_to"));   // gamemods1
        b3native::g_start_at = r.boot_to;   // twoplayer: the host's START AT, both copies' boot
        r.idle_pause = reinterpret_cast<int (*)()>(sym("b3r_idle_pause"));
        r.long_event_end = reinterpret_cast<int (*)()>(sym("b3r_long_event_end"));
        r.takedown_pitch = reinterpret_cast<int (*)()>(sym("b3r_takedown_pitch"));   // hudmods
        r.boost_music = reinterpret_cast<int (*)()>(sym("b3r_boost_music"));         // boostmusic
        r.dj_single_event = reinterpret_cast<int (*)()>(sym("b3r_dj_single_event"));   // issue #42
        r.dj_timing = reinterpret_cast<int (*)()>(sym("b3r_dj_timing"));               // issue #20
        r.game_dj = reinterpret_cast<void (*)(int)>(sym("b3r_game_dj"));
        r.dj_request = reinterpret_cast<int (*)()>(sym("b3r_dj_request"));
        r.split_music = reinterpret_cast<int (*)()>(sym("b3r_split_music"));   // splitmusic
        r.record_replays = reinterpret_cast<int (*)()>(sym("b3r_record_replays"));   // replay1
        r.music = reinterpret_cast<int (*)(char*, int)>(sym("b3r_music"));   // custom soundtrack (remaster-features §6)
        r.music_volume = reinterpret_cast<int (*)()>(sym("b3r_music_volume"));   // musicvol1
        r.music_loudness = reinterpret_cast<int (*)()>(sym("b3r_music_loudness"));   // musicloud
        r.other_music_apps = reinterpret_cast<int (*)()>(sym("b3r_other_music_apps"));   // nowplaying1
        r.sound_output = reinterpret_cast<int (*)()>(sym("b3r_sound_output"));   // audioq
        r.now_playing = reinterpret_cast<void (*)(const char*)>(sym("b3r_now_playing"));
        // save1: the page's SAVES tab drives the card's profile file (export / import on the game's thread)
        if (auto set_hooks = reinterpret_cast<void (*)(int (*)(char*, int), void (*)(int, const char*), int (*)(char*, int))>(
                sym("b3r_set_save_hooks")))
            set_hooks(&save_info, &save_request, &save_status);
        r.menu_actions = reinterpret_cast<int (*)(std::uint32_t*, int)>(sym("b3r_menu_actions"));   // mac5
        r.text_mode = reinterpret_cast<void (*)(int)>(sym("b3r_text_mode"));
        r.text_take = reinterpret_cast<int (*)(char*, int)>(sym("b3r_text_take"));
        r.set_clipboard = reinterpret_cast<void (*)(const char*)>(sym("b3r_set_clipboard"));
        g_set_clipboard = r.set_clipboard;
        g_request_paste = reinterpret_cast<void (*)()>(sym("b3r_request_paste"));
        r.pad_mouse = reinterpret_cast<void (*)(int, float, float, int)>(sym("b3r_pad_mouse"));
        r.pad_text = reinterpret_cast<void (*)(const char*)>(sym("b3r_pad_text"));
        r.rumble_mode = reinterpret_cast<int (*)()>(sym("b3r_rumble_mode"));   // rumble1
        r.rumble = reinterpret_cast<void (*)(int, int, int)>(sym("b3r_rumble"));
        r.fast_loading = reinterpret_cast<int (*)()>(sym("b3r_fast_loading"));     // fastload1
        r.hide_save_screens = reinterpret_cast<int (*)()>(sym("b3r_hide_save_screens"));   // autosave1
        r.series_shoulders = reinterpret_cast<int (*)()>(sym("b3r_series_shoulders"));   // carsel1
        r.extras = reinterpret_cast<int (*)()>(sym("b3r_extras"));   // extras
        r.traffic_check = reinterpret_cast<int (*)()>(sym("b3r_traffic_check"));   // trafficcheck
        r.wt_traffic = reinterpret_cast<int (*)()>(sym("b3r_wt_traffic"));   // wttraffic
        g_wt_traffic = r.wt_traffic;
        g_traffic_check = r.traffic_check;
        g_extras = r.extras;   // extras (logged once the renderer is open: b3r_extras reads its settings file)
        r.game_options = reinterpret_cast<int (*)()>(sym("b3r_game_options"));   // gameopts
        // (gameoptsfix, pre4.2: copied only after the lookup -- before it, g_game_options stayed null from gameopts on, so
        // MIRROR MODE, CRASHBREAKER IN EVERY MODE and the PARTY MODES were never taken from the settings, only from
        // $B3NATIVE_GAME_OPTIONS, which every check of them set)
        g_game_options = r.game_options;
        r.car_stats = reinterpret_cast<int (*)()>(sym("b3r_car_stats"));               // carstats1
        r.turn_signals = reinterpret_cast<int (*)()>(sym("b3r_turn_signals"));         // blinkers1
        r.headlight_damage = reinterpret_cast<int (*)()>(sym("b3r_headlight_damage"));   // gh37
        r.takedown_camera = reinterpret_cast<int (*)()>(sym("b3r_takedown_camera"));     // takedowncam
        r.road_rage_parts = reinterpret_cast<int (*)()>(sym("b3r_road_rage_parts"));   // rrparts1
        r.extra_particles = reinterpret_cast<int (*)()>(sym("b3r_extra_particles"));   // extraparticles
        r.nemesis = reinterpret_cast<int (*)()>(sym("b3r_nemesis"));                   // nemesis
        r.party_keys = reinterpret_cast<int (*)()>(sym("b3r_party_keys"));       // party1
        r.race_time_page = reinterpret_cast<void (*)(int)>(sym("b3r_race_time_page"));   // todrace
        r.room_keys = reinterpret_cast<void (*)(int)>(sym("b3r_room_keys"));   // online waiting room
        r.race_time_presses = reinterpret_cast<int (*)()>(sym("b3r_race_time_presses"));
        r.night_setting = reinterpret_cast<int (*)()>(sym("b3r_night_setting"));   // raceopts
        r.weather_setting = reinterpret_cast<int (*)()>(sym("b3r_weather_setting"));   // weather
        r.rival_choice = reinterpret_cast<int (*)(int)>(sym("b3r_rival_choice"));       // chooserivals
        r.wt_rival_colours = reinterpret_cast<int (*)()>(sym("b3r_wt_rival_colours"));  // wtcolours
        r.rival_unlocked = reinterpret_cast<void (*)(const unsigned char*, int)>(sym("b3r_rival_unlocked"));
        r.unlock_everything = reinterpret_cast<int (*)()>(sym("b3r_unlock_everything"));   // unlockall
        r.effects_volume = reinterpret_cast<void (*)(int)>(sym("b3r_effects_volume"));   // weather
        r.paint_page = reinterpret_cast<void (*)(int)>(sym("b3r_paint_page"));   // paintsel
        r.paint_game = reinterpret_cast<void (*)(int)>(sym("b3r_paint_game"));
        r.paint_presses = reinterpret_cast<int (*)()>(sym("b3r_paint_presses"));
        r.shift_presses = reinterpret_cast<int (*)(int)>(sym("b3r_shift_presses"));   // gearbox
        r.replay_presses = reinterpret_cast<int (*)()>(sym("b3r_replay_presses"));   // replayview
        r.records_presses = reinterpret_cast<int (*)()>(sym("b3r_records_presses"));   // records3
        r.ach_popups = reinterpret_cast<int (*)()>(sym("b3r_ach_popups"));             // records5
        r.track_showroom = reinterpret_cast<int (*)()>(sym("b3r_track_showroom"));     // trackroom
        r.set_replay_showing = reinterpret_cast<void (*)(int)>(sym("b3r_set_replay_showing"));   // replaycams
        r.replays = reinterpret_cast<int (*)()>(sym("b3r_replays"));
        r.paint_toggle = reinterpret_cast<int (*)(int)>(sym("b3r_paint_toggle"));
        g_panel_open = reinterpret_cast<int (*)(const char*)>(sym("b3r_host_panel_open"));   // online3
        g_panel_rows = reinterpret_cast<void (*)(const char*)>(sym("b3r_host_panel_rows"));
        g_panel_take = reinterpret_cast<int (*)(char*, int)>(sym("b3r_host_panel_take"));
        g_panel_close = reinterpret_cast<void (*)()>(sym("b3r_host_panel_close"));
        g_panel_base = reinterpret_cast<void (*)(const char*)>(sym("b3r_host_panel_base"));
        g_old_page = reinterpret_cast<void (*)(int)>(sym("b3r_old_page"));
        g_panel_overlay = reinterpret_cast<void (*)(const char*)>(sym("b3r_host_panel_overlay"));
        {   // the host panel for game-side screens (host_panel.h; the online screens, Single Event's): the renderer's exports
            b3native::host_panel::Fns& hp = b3native::host_panel::fns();
            hp.open = reinterpret_cast<int (*)(const char*)>(sym("b3r_host_panel_open"));
            hp.rows = reinterpret_cast<void (*)(const char*)>(sym("b3r_host_panel_rows"));
            hp.take = reinterpret_cast<int (*)(char*, int)>(sym("b3r_host_panel_take"));
            hp.close = reinterpret_cast<void (*)()>(sym("b3r_host_panel_close"));
            hp.base = reinterpret_cast<void (*)(const char*)>(sym("b3r_host_panel_base"));
            hp.overlay = reinterpret_cast<void (*)(const char*)>(sym("b3r_host_panel_overlay"));
            hp.old_page = reinterpret_cast<void (*)(int)>(sym("b3r_old_page"));
        }
        r.fast_forward = reinterpret_cast<void (*)(int)>(sym("b3r_fast_forward"));
        r.game_behind = reinterpret_cast<void (*)(int)>(sym("b3r_game_behind"));
        r.scene_wait = reinterpret_cast<int (*)(int)>(sym("b3r_scene_wait"));   // loadlag1
        r.mod_rows = reinterpret_cast<void (*)(const char*)>(sym("b3r_mod_rows"));   // sdk2b
        r.mod_take = reinterpret_cast<int (*)(char*, int)>(sym("b3r_mod_take"));
        r.mod_value = reinterpret_cast<void (*)(const char*, const char*)>(sym("b3r_mod_value"));
        r.mod_texture = reinterpret_cast<void (*)(unsigned, unsigned, unsigned, const unsigned char*)>(sym("b3r_mod_texture"));
        r.mods_set = reinterpret_cast<void (*)(const char*, const char*)>(sym("b3r_mods_set"));
        r.set_tune_hooks = reinterpret_cast<void (*)(const B3TuneHooks*)>(sym("b3r_set_tune_hooks"));
        r.game_stopped = reinterpret_cast<void (*)(const char*)>(sym("b3r_game_stopped"));   // nofallback1
        if (!r.open || !r.run_main || !r.pad_sample || !r.pad_key || !r.quit_requested || !r.close) {
            std::fprintf(stderr, "native_play: %s lacks the pad functions (an older b3render)\n", lib);
            return 2;
        }
        const char* args = std::getenv("B3PORT_RENDER_ARGS");
        if (r.open(args ? args : "") != 0) { std::fprintf(stderr, "native_play: b3r_open_main failed\n"); return 2; }
        if (!replay_in) {   // extras: the word the start takes (the extra cars below read it once)
            const std::uint32_t x = extras_wanted();
            std::printf("native_play: extras %08X (%s)%s\n", x, x == 0 ? "none: the game as it shipped" : x == b3settings::kExtrasAll ? "all" : "some",
                        std::getenv("B3NATIVE_EXTRAS") && *std::getenv("B3NATIVE_EXTRAS") ? " from B3NATIVE_EXTRAS" : "");
            // gameoptsfix: GAMEPLAY's / PARTY MODES' word the races will latch (settings_start_check asserts it)
            const unsigned g = game_options_wanted();
            const unsigned wtt = wt_traffic_wanted();   // wttraffic: EXTRAS > WORLD TOUR (the page's TRAFFIC index, its CHECK)
            std::printf("native_play: game options %u (%s)%s; traffic check (2 players) %u%s; world tour traffic %u,%u\n", g,
                        b3native::game_options_name(g).c_str(), b3native::GameOptions::env_override() != ~0u ? " from B3NATIVE_GAME_OPTIONS" : "",
                        traffic_check_wanted(), b3native::TrafficCheck::env_override() >= 0 ? " from B3NATIVE_TRAFFIC_CHECK" : "", wtt & 0xFFu, wtt >> 8 & 3u);
        }
    }
    // replay1: where the replay goes -- --record-replay, or with RECORD REPLAYS On a window session's own file
    std::filesystem::path replay_out;
    bool replay_auto = false;
    if (!record_replay.empty()) replay_out = std::filesystem::path(std::u8string(record_replay.begin(), record_replay.end()));
    else if (replay_file.empty() && replay_pad.empty() && !offscreen && r.record_replays && r.record_replays() != 0) {
        const std::filesystem::path dir = b3native::replay::replays_dir(b3native::save::user_data_dir());
        std::error_code ec;
        if (!dir.empty()) std::filesystem::create_directories(dir, ec);
        if (!dir.empty() && !ec) {
            replay_out = b3native::replay::new_file(dir, std::time(nullptr));
            replay_auto = true;
        } else {
            std::fprintf(stderr, "native_play: replay: no replays folder (%s): this session is not recorded\n", dir.empty() ? "no user data folder" : ec.message().c_str());
        }
    }
    if (!replay_out.empty()) std::printf("native_play: replay: recording this session to %s\n", replay_out.string().c_str());
    std::uint64_t replay_parted = 0;   // a replay that left the recorded timeline: the first VBlank whose checkpoint differed

    // The game on a worker thread, the renderer (window, events) on this one: macOS gives windows to the main thread
    // only (SDL3 / Cocoa), and Linux / Windows do not mind. The worker's stack: 16 MB (deep native call chains).
    int game_rc = 1;
    // nofallback1: the stop path. A call to a function with no native version (MissingNative: always in this build when
    // it has no fallback, else with --strict) ends the game cleanly: the message below in the log, the window held with it
    // (b3r_game_stopped: F10 makes the bug report there), a message box after the window, and the run left marked as not
    // ended cleanly, as a crash leaves it (run_state.ini: the launcher's "Last run" line, safe mode after two such runs).
    std::string stop_text;                     // the message box's text (empty: the game did not stop on a missing function)
    std::string stop_title;                    // robust: its title when the stop path chose one (start_words.h; else "the game stopped")
    std::string save_exit_text;                // fsrobust: the last save not written as it should be (empty: it was)
    std::uint64_t quit_hold_from = 0;          // fsrobust: the VBlank a quit waited from for a save being written
    std::filesystem::path stop_state_path;     // run_state.ini the renderer marked at the start of this window run
    b3settings::RunState stop_state;           // its state at the stop, written back after the renderer's clean end
    const char* test_missing = std::getenv("B3NATIVE_TEST_MISSING");   // test hook (below)
    if (test_missing && !*test_missing) test_missing = nullptr;
    const std::filesystem::path run_state_path = [&]() -> std::filesystem::path {
        // the renderer's: beside its settings file (--settings in the renderer's arguments, else the user's), in a window
        // run only (an offscreen run has none); the test hook with an explicit --settings takes it offscreen too (tests)
        std::string set;
        if (const std::size_t at = render_args.find("--settings "); at != std::string::npos) {
            std::size_t b = at + 11;
            while (b < render_args.size() && render_args[b] == ' ') ++b;
            std::size_t e = b;
            while (e < render_args.size() && render_args[e] != ' ') ++e;
            set = render_args.substr(b, e - b);
        }
        if (offscreen && !((test_missing || !g_test_stop.kind.empty()) && !set.empty())) return {};
        if (!set.empty()) return std::filesystem::path(set).parent_path() / "run_state.ini";
        const std::filesystem::path pref = b3native::save::user_data_dir();
        if (pref.empty() || std::getenv("B3_NO_USER_SETTINGS")) return {};
        return pref / "run_state.ini";
    }();
    // robust (the checks): an offscreen run with B3NATIVE_TEST_STOP and --settings marks the start as the window's
    // renderer does (b3replay main.cpp: start_run, then the clean end below)
    const bool test_run_state = offscreen && !run_state_path.empty() && !g_test_stop.kind.empty();
    if (test_run_state) {
        const b3settings::StartDecision d = b3settings::start_run(b3settings::load_run_state(b3mod::path_utf8(run_state_path)), false);
        b3settings::save_run_state(b3mod::path_utf8(run_state_path), d.now);
        std::printf("native_play: TEST: run state %s: %d unclean runs before this one: %s\n", b3mod::path_utf8(run_state_path).c_str(),
                    d.now.unclean, d.safe ? "this start is a safe one (safe mode)" : "a normal start");
    }
    std::atomic<bool> game_exiting{false};   // robust: the game's thread is past the game, on its way out (a save, the sound)
    // robust: the run state as the renderer wrote it at the start (running), for a stop the renderer does not see (an
    // error in the game's thread, a game that does not end after the window closed)
    const b3settings::RunState run_start_state = [&] {
        b3settings::RunState s = run_state_path.empty() ? b3settings::RunState{} : b3settings::load_run_state(b3mod::path_utf8(run_state_path));
        s.running = true;
        return s;
    }();
    auto play_game = [&]() -> int {
        // whatever way the game ends, the feed is closed, so the renderer (on the main thread) ends too
        struct CloseFeed { Render& r; ~CloseFeed() { r.close(5000); } } close_feed{r};
        b3native::install_crash_stack();   // this (the game's) thread reports a stack overflow too
        b3port::name_this_thread("game");   // split2p: the crash report names the faulting thread
        // online1 (docs/online.md, net_play.h): the other player found and the session agreed before the boot, so both
        // games start from the same state: this game's identity (what must be equal), the host's settings (what the
        // joiner takes over: the game-side environment as a replay sets it, the date format, rumble, delay, checks)
        // twoplayer (two_player.h): before the identity -- the link to the other copy, the host's card taken to a temporary
        // saves folder on both sides (the identity's card is then equal; neither player's own save is touched)
        std::unique_ptr<b3native::twoplayer::LinkTransport> tp_transport;
        std::string tp_peer;
        if (tp_args.on()) {
            std::vector<std::uint8_t> my_card;
            // (paths and names as UTF-8 through b3io: a Windows user folder with other letters works)
            if (tp_args.host)
                if (const auto root = b3io::getenv("B3NATIVE_SAVES_ROOT")) {
                    std::string why;
                    const int slot = b3native::save::read_active_slot(b3io::u8path(*root));
                    if (const auto loaded = b3native::save::load_profile(b3io::u8path(*root), slot, &why)) my_card = b3native::save::write_sav(loaded->dirs);
                }
            b3native::online::PlayerKey tp_key;
            std::string why;
            const auto kd = b3io::getenv("B3NATIVE_ONLINE_KEY_DIR");
            const std::filesystem::path key_dir = kd ? b3io::u8path(*kd) : b3io::user_dir();
            const auto nm = b3io::getenv("B3NATIVE_ONLINE_NAME");
            // (the session's card: a folder of its own, emptied at each start; B3NATIVE_TWO_PLAYER_ROOT: checks, two copies on one machine)
            const auto tr = b3io::getenv("B3NATIVE_TWO_PLAYER_ROOT");
            const std::filesystem::path tp_root = tr ? b3io::u8path(*tr) : b3io::user_dir() / "twoplayer-session";
            b3native::twoplayer::session_env::root() = tp_root;
            if (tp_args.host) {   // eu2p (dmgrig.h): the host's crash-damage fields go to the session, for both copies (read
                                  // before the link opens: the disc's 107 car files, not in its receive loop)
                auto rig = std::make_shared<const std::vector<std::uint8_t>>(b3native::dmgrig::encode(b3native::dmgrig::collect()));
                b3native::twoplayer::blob_providers().push_back([rig] { return b3native::twoplayer::SessionBlob{"dmgrig", *rig}; });
            }
            if (!b3native::online::load_key(key_dir, &tp_key, &why)) why = "no player key (" + why + ")";
            else tp_transport = b3native::twoplayer::connect_link(tp_args, tp_key, nm ? *nm : std::string("Player"), my_card, tp_root, &tp_peer, why);
            if (!tp_transport) {   // the way back: the game as a normal start, on the player's own save, the reason said there
                std::fprintf(stderr, "native_play: two-player: no session: %s\n", why.c_str());
                return b3native::twoplayer::back_to_normal(argv[0], std::vector<std::string>(argv + 1, argv + argc), why);
            }
            {   // eu2p: the host's crash-damage fields over this disc's car files, for the session (dmgrig.h)
                std::string rig_why;
                const int patched = b3native::dmgrig::install(tp_root, &rig_why);
                if (patched < 0) {
                    std::fprintf(stderr, "native_play: two-player: no session: the host's damage data: %s\n", rig_why.c_str());
                    return b3native::twoplayer::back_to_normal(argv[0], std::vector<std::string>(argv + 1, argv + argc),
                                                               "the host's game data did not arrive (" + rig_why + ")");
                }
                std::printf("native_play: two-player: the host's crash-damage data over %d car files%s%s\n", patched,
                            rig_why.empty() ? "" : "; ", rig_why.c_str());
            }
            b3native::twoplayer::session_env::set("B3NATIVE_SAVES_ROOT", b3io::u8string(tp_root));
            // (the host's session data -- two_player.h blob_providers, eudisc's "dmgrig" -- kept there: session-<name>.bin)
            b3native::twoplayer::session_env::set("B3NATIVE_TWO_PLAYER_DATA", b3io::u8string(tp_root));
            net_opt.code = tp_args.code;
            if (!net_delay_given) net_opt.delay = 4;   // (two game ticks at the race's 30 Hz)
            if (!net_timeout_given) net_opt.timeout_s = 30;   // (review: a copy stalled for seconds -- a slow disc -- is waited for)
            std::printf("native_play: two-player: linked with %s; the session's card in %s\n", tp_peer.c_str(), b3io::u8string(tp_root).c_str());
            std::fflush(stdout);
        }
        std::unique_ptr<b3native::net::Session> net;
        bool net_rumble = false;
        bool net_cross_release = false;   // eu2p: the other copy is another release (the behaviour hash)
        std::vector<std::string> session_films;   // eu2p: the films that end as they start (session_movies.h; eusw: a replay's "films")
        std::string session_rig;                  // eusw: the release whose crash damage the session races with (the host's)
        if (net_opt.on()) {
            char hex[24];
            std::snprintf(hex, sizeof hex, "%016llx", static_cast<unsigned long long>(kElfFnv));
            std::string card = "none";
            if (const auto root_text = b3io::getenv("B3NATIVE_SAVES_ROOT")) {   // the card as the game gets it
                const std::filesystem::path root = b3io::u8path(*root_text);
                const int slot = b3native::save::read_active_slot(root);
                std::optional<std::int64_t> fixed;
                if (const char* t = std::getenv("B3NATIVE_CARD_FILE_TIME"); t && *t) fixed = std::strtoll(t, nullptr, 10);
                std::string why;
                const auto loaded = b3native::save::load_profile(root, slot, &why, fixed);
                const b3native::save::Bytes sav = b3native::save::write_sav(loaded ? loaded->dirs : b3native::save::Directories{});
                char c[48];
                std::snprintf(c, sizeof c, "slot %d, %016llx", slot, static_cast<unsigned long long>(b3host::fnv1a64(sav.data(), sav.size())));
                card = c;
            }
            const b3net::Fields identity = {
                {"protocol", std::to_string(b3net::kProtocol)}, {"version", b3port::version()}, {"program", hex},
                {"idle_skip", idle_skip ? "1" : "0"}, {"movie_skip", movie_skip_on ? "1" : "0"},
                {"explore_movies", explore_movies ? "1" : "0"}, {"strict", strict ? "1" : "0"},
                {"explore_retail", explore_retail}, {"explore_return", explore_return},
                {"mods", mod_overlay.empty() ? "none" : b3mod::hex64(mod_overlay.set_hash())}, {"card", card},
                {"card_timing", card_instant ? "instant" : "card"},   // batch B (B1): the card's answers' timing (the frames differ)
                {"pad_path", pad_direct ? "direct" : "device"},       // batch B (B2): the pads' path (the RAM differs)
                // twoplayer review: what the language settings decide (the text in guest RAM, voices, DJ, pictures, disc)
                {"info.text", g_text_language}, {"info.voices", g_text_voices},   // (eudisc: per side, not compared)
                // (disc_compat.h, eudisc's; eu2p: a plain session (no two-player link) sends no damage data -- each copy
                // its own disc's, so the release must be the same)
                {"disc", tp_args.on() ? b3native::disc_session_part(b3native::disc_info_now())
                                      : "dmg=own-" + b3native::disc_release(b3native::disc_info_now())},
                {"info.release", b3native::disc_release(b3native::disc_info_now())},   // (not compared: net_play.h)
                // (eu2p review: what decides the guest RAM beyond the identity -- the disc's program and the text tables
                //  the game reads: the same, raw RAM is compared; else the behaviour)
                {"info.data", b3native::disc_data_identity(b3asset::usprogram::program_on(b3io::u8path(game)))},
                {"info.movies", b3native::session_movies::identity()},   // (eu2p: the films' files, session_movies.h)
                {"schedule", b3native::platform::logical_schedule()                                  // logsched: both copies on one schedule
                                 ? "logical/" + std::to_string(b3native::platform::spin_vblanks()) : std::string("cycle")}};
            // the game-side environment a session does not carry (paths, failure injection, exploration, traces) is off on
            // both sides; the host sends only the session's (net_play.h kSessionEnv), and only values the joiner takes
            for (const char* name : b3native::replay::kGameEnv) {
                const char* e = std::getenv(name);
                if (!e) continue;
                if (!b3native::net::session_env(name) || !b3native::net::valid_setting_value(e)) {
                    std::printf("native_play: online: %s is not used in a session (unset)\n", name);
                    env_unset(name);
                }
            }
            b3net::Fields settings;
            if (net_opt.host) {
                const char* re = std::getenv("B3NATIVE_RUMBLE");
                const bool rumble = re && *re ? *re != '0' : r.rumble_mode && r.rumble_mode() != 0;
                settings = {{"delay", std::to_string(net_opt.delay)}, {"check_every", std::to_string(std::max(1u, net_opt.check_every))},
                            {"date_format", std::to_string(r.date_format ? r.date_format() : 0)}, {"rumble", rumble ? "1" : "0"},
                            // tidy160: EXTRA PARTICLES' fireballs change the game's memory: the host's row on both copies
                            {"extra_particles", r.extra_particles && r.extra_particles() != 0 ? "1" : "0"}};
                for (const char* name : b3native::net::kSessionEnv)
                    if (const char* e = std::getenv(name)) settings.emplace_back(std::string("env.") + name, e);
            }
            std::string why;
            net_opt.quit = [&r] { return r.quit_requested && r.quit_requested() != 0; };   // the window closed while a frame waits
            net_opt.waiting = [](double ms) { return g_stall_panel.step(ms); };            // tidy160: or Leave on the wait's panel
            net = b3native::net::connect(net_opt, identity, settings, why, std::move(tp_transport), tp_peer);
            g_slow_notice.start();   // slowfix: a new session, nothing left over from one before in this run
            if (!net && tp_args.on()) {
                std::fprintf(stderr, "native_play: two-player: no session: %s\n", why.c_str());
                return b3native::twoplayer::back_to_normal(argv[0], std::vector<std::string>(argv + 1, argv + argc), why);
            }
            if (!net) {
                std::fprintf(stderr, "native_play: online: no session: %s\n", why.c_str());
                if (!offscreen) {   // (langfix review: the reason when the player can act on it)
                    const std::string lang = box_language();
                    const std::string said = why == "nobody joined"                       ? b3native::start_word(b3native::StartWord::kOnlineNobody, lang)
                                             : why.rfind("no answer from ", 0) == 0          ? b3native::start_word(b3native::StartWord::kOnlineNoAnswer, lang)
                                             : why.find("game differs from") != std::string::npos ? b3native::start_word(b3native::StartWord::kOnlineDiffers, lang)
                                                                                                  : std::string();
                    tell_word(b3native::StartWord::kTitleOnline, b3native::StartWord::kOnlineFailed, exe_dir, {}, said.empty(), {said});
                }
                return 2;
            }
            // the host's game-side environment, exactly (as a replay sets its recording's); readfix (R48): through session_env,
            // so the way back restores the joiner's own (its clock and time zone among them: B3NATIVE_RTC)
            if (!net_opt.host)
                for (const char* name : b3native::replay::kGameEnv) {
                    if (const std::string* v = net->setting(std::string("env.") + name)) b3native::twoplayer::session_env::set(name, *v);
                    else b3native::twoplayer::session_env::unset(name);
                }
            {   // eu2p: copies whose discs or text differ compare the game's behaviour, not raw RAM (disc_compat.h)
                const std::string* theirs = net->info("release");
                const std::string* their_data = net->info("data");
                const std::string mine = b3native::disc_release(b3native::disc_info_now());
                const std::string my_data = b3native::disc_data_identity(b3asset::usprogram::program_on(b3io::u8path(game)));
                net_cross_release = !theirs || *theirs != mine || !their_data || *their_data != my_data;
                if (net_cross_release)
                    std::printf("native_play: online: the other copy's disc or text differs from this one's (%s %s, here %s %s): the "
                                "state checks compare the game's behaviour (cars, traffic, wrecks, random numbers, timers, flow), not "
                                "raw memory\n", theirs ? theirs->c_str() : "-", their_data ? their_data->c_str() : "-", mine.c_str(), my_data.c_str());
            }
            {   // eu2p: the films the other copy plays at another length (session_movies.h); eusw: the damage's release
                const std::string* theirs = net->info("movies");
                session_films = b3native::session_movies::differing(b3native::session_movies::identity(), theirs ? *theirs : std::string());
                const std::string* host_rel = net->info("release");
                session_rig = net_opt.host || !host_rel ? b3native::disc_release(b3native::disc_info_now()) : *host_rel;
            }
            g_live.on = true;   // the live settings latched for the session: the host's date format, the game's own music
            g_live.date = net->setting("date_format") ? std::atoi(net->setting("date_format")->c_str()) : 0;
            g_live.music_mode = 0;
            g_live.music_dir.clear();
            net_rumble = net->setting("rumble") && *net->setting("rumble") == "1";
            g_live.extra_particles = net->setting("extra_particles") && *net->setting("extra_particles") == "1";   // tidy160
            std::printf("native_play: online: EXTRA PARTICLES' fireballs: %s on both copies (the host's setting)\n", g_live.extra_particles ? "on" : "off");
            std::printf("native_play: online: session %08x with %s: this side is player %d (port %d); input delay %u VBlanks, "
                        "a state check every %u VBlanks; round trip %.1f ms at the start%s%s\n",
                        net->peer->config().session, net->peer_text.c_str(), net->port + 1, net->port + 1, net->peer->config().delay,
                        net->peer->config().check_every, net->rtt_ms, net->sim ? "; simulated network " : "", net->sim ? net_opt.sim.c_str() : "");
            std::fflush(stdout);
        }
        b3native::sampler::start();   // slowcpu: B3_SAMPLE=<file> (off: nothing)
        struct SamplerEnd { ~SamplerEnd() { b3native::sampler::stop_and_write(); } } sampler_end;
        // the backend, as native_boot sets it up
        std::size_t n = 0;
        const b3native::TableEntry* table = b3native::install(n);
        auto nb = std::make_unique<b3host::NativeBackend>(guards_off.empty() ? nullptr : guards_off.c_str());
        std::printf("native_play: %s\n", nb->guard_text().c_str());   // hostfix: bug reports show the guard size
        {
            // iso1: from the disc folder or from inside the disc image (<image>/SLUS_210.50, b3asset/discfs.h)
            std::vector<std::uint8_t> d;
            b3asset::disc::read_file(elf, d);
            std::string err;
            const b3port::KnownProgram* known = b3port::known_program(d.size(), b3host::fnv1a64(d.data(), d.size()));   // ghvariant
            std::string& made_from = g_program_made_from;   // eudisc: a European program, the US image made from it
            if (!known && !d.empty()) {
                b3asset::usprogram::Program prog;
                std::string why;
                if (b3asset::usprogram::load_file(b3io::u8path(elf), prog, &why) && prog.rebuilt) {
                    d = std::move(prog.elf);
                    made_from = prog.from;
                    known = &b3port::kKnownPrograms[0];
                    std::printf("native_play: %s: the %s disc's program; the US program's image made from it (b3asset/usprogram.h: "
                                "its data checked, the code never run)\n", made_from.c_str(),
                                b3asset::usprogram::release_of(made_from) == "KR"   ? "Korean"
                                : b3asset::usprogram::release_of(made_from) == "JP" ? "Japanese"
                                                                                    : "European");
                } else if (const std::string rel = b3asset::usprogram::release_of(b3asset::usprogram::program_on(b3io::u8path(game)));
                           rel == "EU" || rel == "KR" || rel == "JP") {
                    std::fprintf(stderr, "native_play: %s\n", why.c_str());
                }
            }
            g_jp_fonts = b3asset::usprogram::release_of(made_from) == "JP";
            // jpdisc check: B3NATIVE_JP_FONTS_CHECK=<SLPM_657.19 or the Japanese disc> runs the US program with the Japanese
            // program's fonts in place of its own (b3asset/usprogram.h jp_fonts): the golden's behaviour equal to the US
            // fonts' shows the fonts are display only (the shots differ: the text drawn in them)
            if (const char* jf = std::getenv("B3NATIVE_JP_FONTS_CHECK"); jf && *jf && known && made_from.empty()) {
                std::filesystem::path jpp = b3io::u8path(jf);
                if (b3asset::usprogram::program_on(jpp, &jpp) != b3asset::usprogram::kJpName) jpp = b3io::u8path(jf);
                std::vector<std::uint8_t> jd, image = b3asset::usprogram::load_segment(d), region;
                std::string why;
                if (!b3asset::disc::read_file(jpp, jd) || image.size() != b3asset::usprogram::kFileBytes ||
                    !b3asset::usprogram::jp_fonts(b3asset::usprogram::load_segment(jd), image, region, &why)) {
                    std::fprintf(stderr, "native_play: B3NATIVE_JP_FONTS_CHECK=%s: %s\n", jf, why.empty() ? "not the Japanese program" : why.c_str());
                    return 2;
                }
                d = b3asset::usprogram::wrap_elf(image, region, b3asset::usprogram::kJpFontRegion);
                g_jp_fonts = true;
                std::printf("native_play: B3NATIVE_JP_FONTS_CHECK: the US program with the Japanese program's fonts (%zu bytes at %08X)\n",
                            region.size(), b3asset::usprogram::kJpFontRegion);
            }
            // jpdisc check: B3NATIVE_HEAP_START_CHECK=<hex address>: sbrk's heap from there (heap_ptr.39, 0x484154), as the
            // Japanese disc's fonts start it later (the heap's start apart from the fonts' own effect)
            if (const char* hs = std::getenv("B3NATIVE_HEAP_START_CHECK"); hs && *hs && known && d.size() >= 0x100 + b3asset::usprogram::kFileBytes) {
                const std::uint32_t at = std::uint32_t(std::strtoul(hs, nullptr, 16));
                std::memcpy(d.data() + 0x100 + (0x00484154u - b3asset::usprogram::kVaddr), &at, 4);
                std::printf("native_play: B3NATIVE_HEAP_START_CHECK: sbrk's heap from %08X\n", at);
            }
            // jpdisc check: B3NATIVE_FONTS_MOVED_CHECK=1: the US program's own fonts moved as the Japanese disc's are placed
            // (copied to a second load segment at the program's end, the six pointers aimed there, sbrk's heap after them;
            // the US block left zero): with the golden's behaviour equal, the way the fonts are given is neutral and any
            // difference with the Japanese fonts is theirs (their glyphs' work, EE time)
            if (const char* fm = std::getenv("B3NATIVE_FONTS_MOVED_CHECK"); fm && fm[0] == '1' && known && made_from.empty() && !g_jp_fonts) {
                namespace U = b3asset::usprogram;
                std::vector<std::uint8_t> image = U::load_segment(d), region;
                struct P { std::uint32_t ptr, at, bytes; };
                const P pieces[] = {{0x004E1584u, 0x00488270u, 0x16E0u}, {0x004E1588u, 0x00489980u, 0x8380u}, {0x004E1594u, 0x00491D00u, 0x600u},
                                    {0x004E1598u, 0x00492300u, 0x4380u}, {0x004E158Cu, 0x00496680u, 0x1700u}, {0x004E1590u, 0x00497D80u, 0x2348u}};
                for (const P& p : pieces) {
                    while ((U::kJpFontRegion + region.size()) % 0x800) region.push_back(0);
                    const std::uint32_t at = U::kJpFontRegion + std::uint32_t(region.size());
                    region.insert(region.end(), image.begin() + (p.at - U::kVaddr), image.begin() + (p.at - U::kVaddr + p.bytes));
                    std::memcpy(image.data() + (p.ptr - U::kVaddr), &at, 4);
                }
                std::fill(image.begin() + (0x00488270u - U::kVaddr), image.begin() + (0x0049A0C8u - U::kVaddr), std::uint8_t(0));
                while ((U::kJpFontRegion + region.size()) % 0x1000) region.push_back(0);
                const std::uint32_t heap = U::kJpFontRegion + std::uint32_t(region.size());
                std::memcpy(image.data() + (0x00484154u - U::kVaddr), &heap, 4);
                d = U::wrap_elf(image, region, U::kJpFontRegion);
                std::printf("native_play: B3NATIVE_FONTS_MOVED_CHECK: the US fonts moved to %08X (%zu bytes), sbrk from %08X\n", U::kJpFontRegion,
                            region.size(), heap);
            }
            // jpdisc check: B3NATIVE_FILL_CHECK=<hex address>:<hex bytes>:<hex byte>: that memory filled at the load (a second
            // load segment, as the Japanese disc's fonts are): whether anything of the game reads it
            if (const char* fc = std::getenv("B3NATIVE_FILL_CHECK"); fc && *fc && known && made_from.empty() && !g_jp_fonts) {
                unsigned at = 0, n = 0, v = 0;
                if (std::sscanf(fc, "%x:%x:%x", &at, &n, &v) == 3 && n) {
                    std::vector<std::uint8_t> image = b3asset::usprogram::load_segment(d), fill(n, std::uint8_t(v));
                    d = b3asset::usprogram::wrap_elf(image, fill, at);
                    std::printf("native_play: B3NATIVE_FILL_CHECK: %X bytes of %02X at %08X\n", n, v, at);
                }
            }
            if (!known) {
                std::fprintf(stderr, "native_play: %s is not the retail SLUS_210.50 (size %zu)\n", elf.c_str(), d.size());
                const std::string chd = b3asset::disc::image_error(game);   // chd1: a CHD that cannot be read: why
                if (!chd.empty()) std::fprintf(stderr, "native_play: %s\n", chd.c_str());
                if (!offscreen)
                    tell_word(b3native::StartWord::kTitleWrongData, !chd.empty() ? b3native::StartWord::kWrongDataChd
                                                                   : d.empty()    ? b3native::StartWord::kWrongDataNoProgram
                                                                                  : b3native::StartWord::kWrongDataUnknown, exe_dir, {game},
                              chd.empty() && !d.empty());
                return 2;
            }
            if (!known->retail)
                std::printf("native_play: %s: %s (accepted: the port runs the retail code; the patch changes only names and code it "
                            "never runs, b3port/game_program.h)\n", elf.c_str(), known->name);
            {   // the streams the game opens first (b3asset/rwsheader.h): a damaged one ends the game when
                // it is played, a missing EA Trax or movie stream freezes it at boot: said here, and not started
                std::string missing, damaged, mods, mod_files;
                for (const b3asset::rws::Problem& p : b3asset::rws::check_streams(b3io::u8path(game), [&](const std::string& key) {
                         const b3mod::OverlayFile* f = mod_overlay.find(key);
                         return f && !f->host.empty() ? f->host : std::filesystem::path();
                     })) {
                    const b3mod::ActiveMod* who = nullptr;
                    if (!p.from_mod.empty()) mod_overlay.find(p.file, &who);
                    std::fprintf(stderr, "native_play: %s: %s%s%s\n", p.file.c_str(), p.why.c_str(), who ? ", the file of the mod " : "",
                                 who ? (who->name + " (" + b3io::u8string(p.from_mod) + ")").c_str() : "");
                    if (!b3asset::rws::stops_the_game(p)) continue;   // (the game plays on with it: the log line only)
                    std::string& to = who ? mod_files : p.missing ? missing : damaged;
                    to += (to.empty() ? "" : ", ") + p.file;
                    if (who && mods.find(who->name) == std::string::npos) mods += (mods.empty() ? "" : ", ") + who->name;
                }
                if (!missing.empty() || !damaged.empty() || !mod_files.empty()) {
                    if (!offscreen)
                        tell_word(b3native::StartWord::kTitleCannotStart,
                                  !mod_files.empty() ? b3native::StartWord::kStreamModDamaged
                                  : !damaged.empty() ? b3native::StartWord::kStreamDamaged
                                                     : b3native::StartWord::kStreamMissing, exe_dir,
                                  !mod_files.empty() ? std::vector<std::string>{mods, mod_files}
                                                     : std::vector<std::string>{!damaged.empty() ? damaged : missing}, true);
                    return 2;
                }
            }
            // eudisc checks: B3NATIVE_PROGRAM_CODE=zero|poison fills the program's code and jump tables (what a made image
            // has zero; b3asset/usprogram.h kCodeRanges) before the load: with a golden equal but for the RAM hashes of the
            // program's megabytes, nothing reads them
            if (const char* pc = std::getenv("B3NATIVE_PROGRAM_CODE"); pc && *pc && d.size() >= 0x100 + b3asset::usprogram::kFileBytes) {
                const std::uint8_t fill = std::string(pc) == "poison" ? 0xFF : 0;
                // B3NATIVE_PROGRAM_CODE_RANGE=<lo>-<hi> (hex): only the ranges inside [lo, hi) (a bisection of what is read)
                unsigned lo = 0, hi = 0xFFFFFFFFu;
                if (const char* r = std::getenv("B3NATIVE_PROGRAM_CODE_RANGE"); r && *r) std::sscanf(r, "%x-%x", &lo, &hi);
                std::size_t filled = 0;
                for (const b3asset::usprogram::CodeRange& cr : b3asset::usprogram::kCodeRanges) {
                    const std::uint32_t b = std::max<std::uint32_t>(cr.begin, lo), e = std::min<std::uint32_t>(cr.end, hi);
                    if (b >= e) continue;
                    std::memset(d.data() + 0x100 + (b - b3asset::usprogram::kVaddr), fill, e - b);
                    filled += e - b;
                }
                std::printf("native_play: B3NATIVE_PROGRAM_CODE=%s: the program's code and jump tables filled with 0x%02X (%zu bytes in %X-%X)\n", pc,
                            fill, filled, lo, hi);
            }
            if (!nb->load_elf_bytes(d, elf, err)) { std::fprintf(stderr, "native_play: ELF: %s\n", err.c_str()); return 2; }
        }
        b3native::platform::install_hw_model(*nb);
        // the platform mixes on virtual IOP time either way; the sink only plays it (window mode, a device present)
        RenderSink sink;
        sink.fn = audio ? r.audio_push : nullptr;
        sink.live = audio && !offscreen;   // sndthread: the mixer's thread pushes to a live device (RenderSink::thread_push)
        b3native::platform::install_rwa_iop(&sink);
        // spu2thread: the frames of a VBlank FAST LOADING's quiet test reads (a paced loading screen or hidden AUTOSAVE
        // page: fast_load.h, the custom song's hold) reach the host that VBlank; else they may come one VBlank later
        g_pace_for_output = pace;
        b3native::platform::set_output_current_hook([] {
            const std::uint32_t page = b3host::load<std::uint32_t>(b3native::kMenuCurrentPage);
            return g_pace_for_output && (b3native::loading_page_up(page) || b3native::autosave_page_up(page));
        });
        b3host::BackendScope scope(*nb);
        nb->set_stack_pointer(kStackTop);
        std::unique_ptr<b3native::NativeFallback> fallback;   // nofallback1: only in a NATIVE_FALLBACK=1 build
#if B3_NATIVE_FALLBACK
        if (!strict) {
            fallback = std::make_unique<b3native::NativeFallback>(*nb);
            fallback->install_into_backend();
        }
#endif
        const char* const needs_fallback = B3_NATIVE_FALLBACK ? "needs the fallback (not with --strict)"
                                                              : "needs the fallback: a NATIVE_FALLBACK=1 build (make NATIVE_FALLBACK=1 build/native_play)";
        // vu0n: --strict -- a VU0 launch that no generated program covers ends the run (in a dev build with the
        // interpreter too; without it, always)
        b3native::platform::vu0_set_strict(strict);
        // rt1: the guest's busy-waits (RW's _rwDMAForceBufferSwap) jump virtual time to the next event instead of spinning
        // in small cost steps (b3hw_idle_wait -> g_idle_hook); product only -- native_boot (proofs) never sets the hook
        static std::uint64_t idle_skips = 0;
        if (idle_skip)
            b3host::g_idle_hook = [] { if (b3native::platform::skip_to_next_event()) ++idle_skips; };
        struct IdleOff { ~IdleOff() { b3host::g_idle_hook = nullptr; } } idle_off;
        std::unique_ptr<b3native::MovieStandIn> movie_standin;   // EXPLORATION only (tools/native/explore_standins.h)
        if (explore_movies || b3native::MovieStandIn::requested()) {
            movie_standin = std::make_unique<b3native::MovieStandIn>();
            if (!movie_standin->install(*nb)) { std::fprintf(stderr, "native_play: --explore-movies %s\n", needs_fallback); return 2; }
        }
        // mod kit 2a: the one hook table on the native table (src/native/hook_table.h). Every change to what a
        // dispatched address runs goes on it: the port's wrappers below (port layer, in this order: the later one on
        // top), the switch-offs, and from Phase 2b the code mods. After the fallback, whose constructor installs the
        // native table itself.
        b3native::HookTable& hooks = b3native::hook_table();
        if (!hooks.attach(table, n)) { std::fprintf(stderr, "native_play: the hook table does not match the native table\n"); return 2; }
        // batch B (B1, B2): the host save service (card_service.h) and the direct pads (pad_service.h), installed first: what
        // the run says it runs (the online identity before the boot, the replay's OPTS) is what it runs -- a build that
        // cannot install them stops here rather than run the other path under the wrong name
        b3native::CardService card_service;
        b3native::PadService pad_service;
        if (card_instant && !card_service.install(hooks)) { std::fprintf(stderr, "native_play: the host save service could not be installed (B3NATIVE_CARD_DEVICE=1 runs the card's old path)\n"); return 2; }
        if (pad_direct && !pad_service.install(hooks)) { std::fprintf(stderr, "native_play: the direct pads could not be installed (B3NATIVE_PAD_DEVICE=1 runs libdbc's pad sockets)\n"); return 2; }
        if (!FuncTimers::install(hooks)) return 2;   // perf 3.7 (dev): B3_TIME_FUNCS
        std::unique_ptr<b3native::RetailFor> retail_for;   // EXPLORATION only (tools/native/explore_standins.h)
        if (!explore_retail.empty()) {
            if (!fallback) { std::fprintf(stderr, "native_play: --explore-retail %s\n", needs_fallback); return 2; }
            retail_for = std::make_unique<b3native::RetailFor>();
            if (!retail_for->install(*nb, *fallback, explore_retail, hooks)) return 2;
        }
        // nofallback1: the stop path's test hook (B3NATIVE_TEST_MISSING=<hex>[,<hex>]): these native functions switched
        // off on the hook table, so their first call is a call to a function missing from this build (with a fallback
        // and without --strict: retail code in the mini, as --explore-retail)
        static b3host::RowFlag test_missing_off{false};
        if (test_missing) {
            std::vector<b3host::gaddr> addrs;
            for (const char* c = test_missing; *c;) {
                char* e = nullptr;
                const auto a = static_cast<b3host::gaddr>(std::strtoul(c, &e, 16));
                if (e == c) break;
                addrs.push_back(a);
                c = *e == ',' ? e + 1 : e;
            }
            std::string why;
            for (b3host::gaddr a : addrs)
                if (!hooks.has_row(a)) why = hex32(a) + " has no native entry";
            if (addrs.empty() || !why.empty() || !hooks.switch_off("port:test_missing", addrs, &test_missing_off, &why)) {
                std::fprintf(stderr, "native_play: B3NATIVE_TEST_MISSING=%s: %s\n", test_missing, addrs.empty() ? "no address" : why.c_str());
                return 2;
            }
            for (b3host::gaddr a : addrs) {
                if (fallback) fallback->retail_for(a);
                std::printf("native_play: TEST (B3NATIVE_TEST_MISSING): %08X %s switched off: its first call is a function "
                            "missing from this build\n", a, b3host::describe_function(a).c_str());
            }
            std::fflush(stdout);
        }
        std::unique_ptr<b3native::OnlineRace> online_race;   // the online race's hooks (tools/native/online_race.h)
        {
            online_race = std::make_unique<b3native::OnlineRace>();
            static const bool online_run = [] { const char* e = std::getenv("B3NATIVE_ONLINE_HOST"); return e && *e && *e != '0'; }();
            if (online_race->install(hooks, [] { return online_run || b3native::platform::online_in_section(); },
                                     [] { return b3native::platform::vblank_count(); }))
                g_online_race = online_race.get();
            else
                online_race.reset();
        }
        static std::unique_ptr<b3native::ContactDiag> contact_diag;   // carcontact (tools/native/contact_diag.h; --strict runs only)
        if (b3native::ContactDiag::requested()) {
            contact_diag = std::make_unique<b3native::ContactDiag>();
            if (!contact_diag->install(hooks, [] { return b3native::platform::vblank_count(); },
                                       [] { return !b3native::platform::online_in_section() ? 0 : b3native::platform::online_hosted_players() > 0 ? 1 : 2; },
                                       [] { return b3gv_native::poll_count(); }))
                contact_diag.reset();
        }
        g_contact_diag = contact_diag.get();
        std::unique_ptr<b3native::LanePairFix> lane_pair_fix;   // the draft's lane pair line in 0x14CA20 (tools/native/lane_pair_fix.h)
        if (b3native::LanePairFix::requested()) {
            lane_pair_fix = std::make_unique<b3native::LanePairFix>();
            if (!lane_pair_fix->install(hooks)) lane_pair_fix.reset();
        }
        std::unique_ptr<b3native::LaneNullRoad> lane_null_road;   // the AI lane walk past a lane's end (tools/native/lane_null_road.h)
        b3native::LaneNullRoad::configure(g_check_run);   // (its switches only in a check run)
        b3native::lane_compare::configure(g_check_run);   // (checks: B3NATIVE_LANE_COMPARE=1, tools/native/lane_compare.h)
        if (b3native::LaneNullRoad::requested()) {
            lane_null_road = std::make_unique<b3native::LaneNullRoad>();
            if (!lane_null_road->install(hooks)) lane_null_road.reset();
        }
        std::unique_ptr<b3native::NullObjectGuards> null_object_guards;   // rare null objects (tools/native/null_object_guards.h)
        if (b3native::NullObjectGuards::requested(g_check_run)) {
            null_object_guards = std::make_unique<b3native::NullObjectGuards>();
            if (!null_object_guards->install(hooks)) null_object_guards.reset();
        }
        std::unique_ptr<b3native::TrafficBodyWatch> traffic_body_watch;   // checks only (tools/native/traffic_body_watch.h)
        if (b3native::TrafficBodyWatch::requested(g_check_run)) {
            traffic_body_watch = std::make_unique<b3native::TrafficBodyWatch>();
            if (!traffic_body_watch->install(hooks)) traffic_body_watch.reset();
        }
        b3native::OnlineTestClock online_test_clock;   // checks only (tools/native/online_test_clock.h)
        if (std::vector<std::uint16_t> clocks; b3native::OnlineTestClock::requested(g_check_run, clocks)) online_test_clock.install(hooks, clocks);
        std::unique_ptr<b3native::ResultsNameFix> results_name_fix;   // gh40: the results' car name in 0x450EF0 (tools/native/results_name_fix.h)
        if (b3native::ResultsNameFix::requested()) {
            results_name_fix = std::make_unique<b3native::ResultsNameFix>();
            if (!results_name_fix->install(hooks)) results_name_fix.reset();
        }
        std::unique_ptr<b3native::SoundGuard> sound_guard;   // a car's engine wave its bank lacks (tools/native/sound_guard.h)
        b3native::SoundGuard::set_check_run(strict);
        if (b3native::SoundGuard::requested()) {
            sound_guard = std::make_unique<b3native::SoundGuard>();
            if (!sound_guard->install(hooks)) {
                std::printf("sound_guard: not installed (a hooked function is missing from this build)\n");
                sound_guard.reset();
            }
        }
        std::unique_ptr<b3native::CrashStyleFix> crash_style_fix;   // player 2's CRASHBREAKER pop-up (tools/native/crash_style_fix.h)
        if (b3native::CrashStyleFix::requested()) {
            crash_style_fix = std::make_unique<b3native::CrashStyleFix>();
            if (!crash_style_fix->install(hooks)) {
                std::printf("crash_style_fix: not installed (a hooked function is missing from this build)\n");
                crash_style_fix.reset();
            }
        }
        std::unique_ptr<b3native::CrashRamFix> crash_ram_fix;   // the draft's ram flags in 0x1B1240 (tools/native/crash_ram_fix.h)
        // (a replay playing: installed whatever $B3NATIVE_CRASH_RAM_FIX says, the recording's entry decides, as the other
        // gameplay switches follow the recording)
        if (b3native::CrashRamFix::requested() || replay_in) {
            crash_ram_fix = std::make_unique<b3native::CrashRamFix>();
            crash_ram_fix->set_on_query([] { return g_live.on ? g_live.crash_ram_fix : true; });   // (a replay: its entry)
            if (!crash_ram_fix->install(hooks)) crash_ram_fix.reset();
        }
        // carstats1 / blinkers1 / rrparts1 (car_stats.h, turn_signals.h, road_rage_parts.h): their rows from the renderer (latched in replays)
        g_car_stats = r.car_stats;
        g_turn_signals = r.turn_signals;
        g_headlight_damage = r.headlight_damage;   // gh37
        g_takedown_camera = r.takedown_camera;     // takedowncam
        g_road_rage_parts = r.road_rage_parts;
        g_extra_particles = r.extra_particles;   // extraparticles
        g_nemesis_row = r.nemesis;               // nemesis
        // records1 (records_router.h): one wrapper on the records update and on the profile's "this race counts" for every
        // feature that keeps a race's records apart (each registers its rule as it installs); a race kept apart counts for
        // the profile (records_rules.h) -- a replay recorded before records1 (no "progress_rule" entry) with the old rule
        if (!b3native::RecordsRouter::get().install(hooks))
            std::fprintf(stderr, "native_play: records_router not installed: the features keep no records apart\n");
        {
            const std::string* pr = replay_in ? replay_in->option(b3native::kProgressRuleEntry) : nullptr;
            b3native::RecordsRouter::get().set_rule(b3native::progress_rule(replay_in.has_value(), pr ? pr->c_str() : nullptr));
            // records2: the boards beside the card (<saves root>/records/<the active slot>/<the race's options folder>.b3rec)
            const auto broot = b3io::getenv("B3NATIVE_SAVES_ROOT");
            const std::filesystem::path boards_root = broot ? b3io::u8path(*broot) : std::filesystem::path();
            b3native::RecordsRouter::get().set_boards(
                [boards_root]() -> std::filesystem::path {
                    if (boards_root.empty()) return {};
                    const int slot = b3native::save::read_active_slot(boards_root);
                    if (b3native::save::progress_frozen(slot)) return {};   // (saves160: a save imported in this session: none for it)
                    return boards_root / "records" / std::to_string(slot);
                },
                [] { return g_records_word ? b3replay::records::options_folder(g_records_word) : std::string(); },
                [&] { const std::string* rb = replay_in ? replay_in->option(b3native::kBoardsEntry) : nullptr;
                      return b3native::boards_on(replay_in.has_value(), rb ? rb->c_str() : nullptr); }());
        }
        // records3 (records_view.h): the boards on DRIVER DETAILS > RECORDS (RECORDS BOARD) and the results page's tags
        std::unique_ptr<b3native::RecordsView> records_view = std::make_unique<b3native::RecordsView>();
        {
            const auto broot = b3io::getenv("B3NATIVE_SAVES_ROOT");
            const std::filesystem::path boards_root = broot ? b3io::u8path(*broot) : std::filesystem::path();
            const std::string* rb = replay_in ? replay_in->option(b3native::kBoardsEntry) : nullptr;
            if (records_view->install(hooks, [boards_root]() -> std::filesystem::path {
                    if (boards_root.empty()) return {};
                    return boards_root / "records" / std::to_string(b3native::save::read_active_slot(boards_root));
                }, b3native::boards_on(replay_in.has_value(), rb ? rb->c_str() : nullptr), !replay_in.has_value()))
                b3native::RecordsRouter::get().set_board_written([rv = records_view.get()](const std::vector<std::uint8_t>* t) { rv->results_board(t); });
            else
                records_view.reset();
        }
        std::unique_ptr<b3native::Nemesis> nemesis;
        if (b3native::Nemesis::requested()) {
            nemesis = std::make_unique<b3native::Nemesis>();
            const auto sroot = b3io::getenv("B3NATIVE_SAVES_ROOT");
            const std::filesystem::path saves_root = sroot ? b3io::u8path(*sroot) : std::filesystem::path();
            if (!nemesis->install(hooks, [] { return nemesis_on(); }, [] { return g_playing_replay; }, [] { return g_live.nemesis; },
                                  [](unsigned w) { b3gv_native::set_nemesis(w); }, saves_root,
                                  [saves_root] { return saves_root.empty() ? 1 : b3native::save::read_active_slot(saves_root); }))
                nemesis.reset();
        }
        std::unique_ptr<b3native::ExtraExplosions> extra_explosions;
        if (b3native::ExtraExplosions::requested()) {
            extra_explosions = std::make_unique<b3native::ExtraExplosions>();
            if (!extra_explosions->install(hooks, &extra_particles_on)) extra_explosions.reset();
        }
        std::unique_ptr<b3native::CarStats> car_stats;
        if (b3native::CarStats::requested()) {
            car_stats = std::make_unique<b3native::CarStats>();
            if (!car_stats->install(hooks, &car_stats_on)) car_stats.reset();
            b3native::CarStats::set_donor_lookup(&b3native::TrafficCars::donor_of);   // carstatsx: extra / TRAFFIC cars' donors
        }
        std::unique_ptr<b3native::TurnSignals> turn_signals;
        if (b3native::TurnSignals::requested()) {
            turn_signals = std::make_unique<b3native::TurnSignals>();
            if (!turn_signals->install(hooks, &turn_signals_on)) turn_signals.reset();
        }
        std::unique_ptr<b3native::RoadRageParts> road_rage_parts;
        if (b3native::RoadRageParts::requested()) {
            road_rage_parts = std::make_unique<b3native::RoadRageParts>();
            if (!road_rage_parts->install(hooks, &road_rage_parts_on)) road_rage_parts.reset();
        }
        std::unique_ptr<b3native::PcMenu> pc_menu;   // mac5: the main menu's PC SETTINGS / QUIT GAME rows (tools/native/pc_menu.h)
        if (b3native::PcMenu::requested()) {
            pc_menu = std::make_unique<b3native::PcMenu>();
            if (!pc_menu->install(hooks)) pc_menu.reset();
            else {
                pc_menu->set_photo_row_query([] { return g_live.on ? g_live.photo_row : photo_row_wanted(); });   // photorow1
                if (net) pc_menu->set_local_port(net->port);   // tidy160: a session's copies act on their own player's Confirm
                // 1.3.1: the help texts shown in the game's language (the renderer's; the game lays out 1.3.0's)
                pc_menu->set_help_text(b3native::platform::disc::language_text(),
                                       [](b3host::gaddr at, const std::u16string& t) { b3gv_native::set_ticker_text(at, t); });
            }
        }
        std::unique_ptr<b3native::GameOptions> game_options = std::make_unique<b3native::GameOptions>();   // gameopts
        game_options->set_query([] { return g_live.on ? g_live.game_options : game_options_wanted(); });
        if (!game_options->install(hooks)) game_options.reset();
        std::unique_ptr<b3native::PartyModes> party = std::make_unique<b3native::PartyModes>();   // party1 (party_modes.h)
        if (!game_options || !party->install(hooks)) party.reset();
        std::unique_ptr<b3native::SingleEliminator> single_eliminator;   // elim1 (tools/native/single_eliminator.h)
        // A replay recorded before the row existed (no "single_eliminator" option) plays with retail's four modes: its
        // Downs on SELECT MODE meant those rows
        const std::string* elim_opt = replay_in ? replay_in->option("single_eliminator") : nullptr;
        if (replay_in && !(elim_opt && *elim_opt == "1"))
            std::printf("single_eliminator: the replay was recorded without the ELIMINATOR row: SELECT MODE as retail\n");
        else if (replay_in || b3native::SingleEliminator::requested()) {
            // integfix: a replay recorded with the row needs it: B3NATIVE_ELIMINATOR=0 (a comparison switch) is not taken
            // then (its SELECT MODE Downs meant these rows; without them the playback would run apart)
            if (replay_in && !b3native::SingleEliminator::requested())
                std::printf("single_eliminator: B3NATIVE_ELIMINATOR=0 ignored: the replay was recorded with the ELIMINATOR row\n");
            single_eliminator = std::make_unique<b3native::SingleEliminator>();
            // extras: SELECT MODE's ELIMINATOR row with its EXTRAS row on ($B3NATIVE_ELIMINATOR=1: on; a replay: its word)
            single_eliminator->set_row_query([] { return extra_on(b3settings::kExtraEliminator, "B3NATIVE_ELIMINATOR"); });
            if (!single_eliminator->install(hooks)) single_eliminator.reset();
        }
        std::unique_ptr<b3native::RaceOptions> race_opts;   // raceopts: SELECT OPTIONS' own rows (tools/native/race_options.h)
        // replay compatibility: a recording made with the rows says so in its header ("race_opts" 1); one without it (made
        // before them, or with them off) plays on the game's own page, as recorded
        const bool race_opts_on = replay_in ? [&] { const std::string* o = replay_in->option("race_opts"); return o && *o == "1"; }()
                                            : b3native::RaceOptions::requested();
        if (replay_in) std::printf("native_play: replay: SELECT OPTIONS %s\n", race_opts_on ? "with the race option rows (as recorded)"
                                                                                             : "as the game's own (recorded without the race option rows)");
        if (race_opts_on) {
            race_opts = std::make_unique<b3native::RaceOptions>();
            race_opts->set_time_row([] { return g_live.on ? g_live.race_time_row : race_time_row_wanted(); });
            race_opts->set_eliminator_query([&single_eliminator] { return single_eliminator && single_eliminator->selected(); });   // elim1: no LAPS
            race_opts->set_language([] { return b3native::platform::disc::language_text(); });   // the rows' words
            // extras: the SELECT OPTIONS rows the player has on ($B3NATIVE_RACE_OPTS=1: every row; a replay: its word)
            race_opts->set_rows_query([] {
                if (!g_live.on)
                    if (const char* e = std::getenv("B3NATIVE_RACE_OPTS"); e && e[0] == '1' && !e[1]) return b3settings::kExtraRaceRows;
                return extras_now() & b3settings::kExtraRaceRows;
            });
            race_opts->set_clock([] { return b3native::platform::vblank_count(); });   // options3: TRAFFIC PATTERN Varied
            race_opts->set_world_tour_traffic([] { return int(b3native::kRaceTrafficOrder[std::min(g_wt_race_traffic & 0xFFu, 6u)]); });   // wttraffic
            race_opts->set_extreme_scale(extreme_scale);   // extreme5 (a replay: as recorded)
            if (const char* e = std::getenv("B3NATIVE_TEST_EXTREME_SCALE"); e && *e && std::atof(e) > 0) {   // TEST ONLY (bumper: measuring)
                race_opts->set_extreme_scale(float(std::atof(e)));
                std::printf("native_play: TEST TRAFFIC Extreme x%g (B3NATIVE_TEST_EXTREME_SCALE)\n", std::atof(e));
            }
            race_opts->set_mixed_v2(mixed_v2);              // mixedfix (a replay: as recorded)
            race_opts->set_rival_choice([&r, replay_rival_choice](int slot) {   // chooserivals (a replay: as recorded)
                if (!replay_rival_choice.empty()) return slot >= 1 && slot <= 7 ? replay_rival_choice[std::size_t(slot - 1)] : 0;
                return r.rival_choice ? r.rival_choice(slot) : 0;
            });
            race_opts->set_chosen_paints([](unsigned slots) { b3gv_native::set_chosen_paints(slots); });   // wtcolours
            race_opts->set_mixed_traffic([] { return extra_on(b3settings::kExtraMixedTraffic, "B3NATIVE_MIXED_TRAFFIC"); },   // mixedtraffic
                                         [](int cls, std::uint32_t r) -> std::uint64_t {
                                             b3native::TrafficCars* t = b3native::TrafficCars::active();
                                             return t ? t->pick_of_series(cls, r) : 0;
                                         });
            if (const char* e = std::getenv("B3_RACEOPTS_TEST_FINISH"); e && *e) race_opts->set_test_finish(std::atoi(e));   // checks only
            race_opts->set_setting_night([&r] {
                if (const char* e = std::getenv("B3_NIGHT"); e && *e) return e[0] != '0';   // (as the renderer: it wins)
                return kRaceTimeThisRelease && r.night_setting && r.night_setting() == 1;
            });
            race_opts->set_weather_row([] { return g_live.on ? g_live.race_weather_row : race_weather_row_wanted(); });
            race_opts->set_setting_rain([&r] {
                if (const char* e = std::getenv("B3_WEATHER"); e && *e) return e[0] != '0' && e[0] != 'c';   // (as the renderer)
                return b3native::kWeatherThisRelease && r.weather_setting && r.weather_setting() == 1;
            });
            // the LAPS row's "(Default)": the stage's own count in the track's GAMEDATA.BGD (race_choice.h race_bgd_laps), its
            // path and stage id asked of the game as RequestOnePlayerGameMode 0x30C2C0 makes them [C]: the track list's
            // CreateTrackPathFromIndex 0x251A30 (GetTrackIndexFromID 0x2518E0) + kacGameDataFileName, GtIDCompress
            // 0x21AEF0 of "OffSgRcF" (D_0049BA40, RACE's). Once per track (kept for the run).
            race_opts->set_track_laps([](std::uint64_t id) -> int {
                static std::map<std::uint64_t, int> known;
                static std::uint64_t stage = 0;
                if (id == 0) return 0;
                if (const auto it = known.find(id); it != known.end()) return it->second;
                constexpr b3host::gaddr kTrackList = 0x005196A0u, kBuf = b3native::race_options_detail::kScratch;
                if (stage == 0) stage = b3host::call_guest<std::uint64_t>(0x0021AEF0u, 0x0049BA40u);
                const int idx = b3host::call_guest<int>(0x002518E0u, kTrackList, id);
                int laps = 0;
                std::string path;
                if (idx >= 0) {
                    b3host::store<std::uint32_t>(kBuf, 0);
                    b3host::call_guest<void>(0x00251A30u, kTrackList, idx, kBuf, 256);
                    for (b3host::gaddr a = kBuf; a < kBuf + 255u; ++a) {
                        const char c = char(b3host::load<std::uint8_t>(a));
                        if (!c) break;
                        path += c;
                    }
                    const b3host::gaddr name = b3host::load<std::uint32_t>(0x004E1D14u) & 0x01FFFFFFu;   // kacGameDataFileName
                    for (b3host::gaddr a = name; name && a < name + 64u; ++a) {
                        const char c = char(b3host::load<std::uint8_t>(a));
                        if (!c) break;
                        path += c;
                    }
                    std::vector<std::uint8_t> bgd;
                    const std::string host = b3native::platform::disc::resolve(path);
                    if (!host.empty() && b3asset::disc::read_file(b3io::u8path(host), bgd)) laps = b3native::race_bgd_laps(bgd.data(), bgd.size(), stage);
                    for (b3host::gaddr a = kBuf; a < kBuf + 256u; a += 4) b3host::store<std::uint32_t>(a, 0);
                }
                known[id] = laps;
                std::printf("race_options: track %016llx (%s): %d laps\n", static_cast<unsigned long long>(id), path.c_str(), laps);
                std::fflush(stdout);
                return laps;
            });
            if (!race_opts->install(hooks)) race_opts.reset();
        }
        std::unique_ptr<b3native::BoostStart> boost_start;   // booststart (boost_start.h): BOOST START on START Standing
        if (race_opts) {
            boost_start = std::make_unique<b3native::BoostStart>();
            boost_start->set_standing_query([&race_opts] { return race_opts && race_opts->choice().start != 0 && race_opts->race_active(); });
            if (!boost_start->install(hooks)) boost_start.reset();
        }
        // popupelim (popup_keep.h): the primary message's objects while it is an elimination caption, for the renderer
        std::unique_ptr<b3native::PopupKeep> popup_keep = std::make_unique<b3native::PopupKeep>();
        if (!popup_keep->install(hooks, [](const std::uint32_t o[6]) { b3gv_native::set_popup_keep(o); })) popup_keep.reset();
        std::unique_ptr<b3native::TrafficCheck> traffic_check = std::make_unique<b3native::TrafficCheck>();   // trafficcheck
        // the race's TRAFFIC CHECK when it starts: $B3NATIVE_TRAFFIC_CHECK (tests), else a two-player race's the setting's
        // (TRAFFIC CHECK (2 PLAYERS); a replay: its entry), else SINGLE EVENT's SELECT OPTIONS row (raceopts' choice, which
        // a replay holds in its race_options code)
        traffic_check->set_query([&race_opts] {
            // wttraffic (review): World Tour's is its own row's only ($B3NATIVE_WT_TRAFFIC in tests), as before
            // wttraffic $B3NATIVE_TRAFFIC_CHECK never reached it (its stage was not a traffic check stage)
            if (wt_tour_stage()) {
                const unsigned w = g_live.on ? g_live.wt_traffic : wt_traffic_wanted();
                return (w >> 8 & 3u) && wt_traffic_race() ? w >> 8 & 3u : 0u;   // (CHECK Off: no test)
            }
            if (const int e = b3native::TrafficCheck::env_override(); e >= 0) return unsigned(e);
            if ((b3host::load<std::uint32_t>(b3native::kTcCurrentMode) & 0x01FFFFFFu) == b3native::kTcTwoPlayerStage)
                return g_live.on ? g_live.traffic_check : traffic_check_wanted();
            return race_opts && race_opts->race_active() ? unsigned(race_opts->choice().check) : 0u;
        });
        traffic_check->set_language([] { return b3native::platform::disc::language_text(); });   // the caption's words
        if (!traffic_check->install(hooks)) traffic_check.reset();
        if (game_options) game_options->set_checked_touch([&traffic_check](b3host::gaddr pair) { return traffic_check && traffic_check->answers(pair); });   // wreckcontact
        // trafficboom (traffic_explosions.h): CRASHING MASS, TRAFFIC EXPLOSIONS, CRASHBREAKER TIERS -- the GAMEPLAY word's
        // bits 15..20 (game_options' latch); installed after game_options and traffic_check, so its wrappers are on top
        std::unique_ptr<b3native::TrafficExplosions> traffic_boom;
        if (game_options) {
            traffic_boom = std::make_unique<b3native::TrafficExplosions>();
            traffic_boom->set_options([&game_options] {
                if (!game_options) return 0u;
                game_options->refresh();
                return game_options->latched();
            });
            traffic_boom->set_checker([&traffic_check](b3host::gaddr wreck) { return traffic_check ? traffic_check->checker_now(wreck) : 0u; });
            if (!traffic_boom->install(hooks)) traffic_boom.reset();
        }
        // aiopts (ai_options.h; GitHub #26): the AI options -- the GAMEPLAY word's bits 21..27 (game_options' latch). More
        // rivals' GenerateProfile wrapper goes on top of this one later (an extra rival's twin profile is scaled too)
        std::unique_ptr<b3native::AiOptions> ai_options;
        if (game_options) {
            ai_options = std::make_unique<b3native::AiOptions>();
            ai_options->set_options([&game_options] {
                if (!game_options) return 0u;
                game_options->refresh();
                return game_options->latched();
            });
            if (!ai_options->install(hooks)) ai_options.reset();
        }
        // records5 (achievements.h): the port's achievements, judged at a race's post-race setup; never in a replay, and off
        // with $B3NATIVE_ACHIEVEMENTS=0 (race_check / golden runs unless their scenario asks)
        std::unique_ptr<b3native::Achievements> achievements;
        if (!replay_in && b3native::Achievements::requested()) {
            achievements = std::make_unique<b3native::Achievements>();
            static int (*ach_popups)() = nullptr;
            ach_popups = r.ach_popups;
            const auto aroot = b3io::getenv("B3NATIVE_SAVES_ROOT");
            const std::filesystem::path ach_root = aroot ? b3io::u8path(*aroot) : std::filesystem::path();
            b3native::Achievements::Hooks h;
            h.saves_root = [ach_root] {   // (saves160: a save imported in this session: none written for it)
                return ach_root.empty() || b3native::save::progress_frozen(b3native::save::read_active_slot(ach_root)) ? std::filesystem::path() : ach_root;
            };
            h.active_slot = [ach_root] { return ach_root.empty() ? 1 : b3native::save::read_active_slot(ach_root); };
            h.records_word = [] { return g_records_word; };
            h.last_record = [](std::string& board) {
                const auto& u = b3native::RecordsRouter::get().last_update();
                board = u.board;
                return u.new_record;
            };
            h.traffic_counts = [&traffic_check](std::uint64_t& checks, std::uint64_t& extreme, std::uint64_t& takedowns) {
                if (!traffic_check) return;
                checks = traffic_check->counts().checks;
                extreme = traffic_check->counts().extreme_shots;
                takedowns = traffic_check->counts().takedowns;
            };
            h.breaker_fired = [&game_options] { return game_options ? game_options->counts().fired : 0; };
            h.nemesis = [&nemesis](std::uint64_t& takedowns, bool& in_race) {   // records6
                if (!nemesis) return;
                takedowns = nemesis->nemesis_takedowns();
                in_race = nemesis->nemesis_in_race();
            };
            const bool ach_toast = b3native::Achievements::toast_requested();   // ($B3NATIVE_ACH_TOAST=0: race_check / golden)
            h.popups_on = [ach_toast] { return ach_toast && (!ach_popups || ach_popups() != 0); };
            h.show = [](std::uint8_t opacity, const std::string& title) {
                b3gv_native::set_achievement(opacity, title.empty() ? std::string() : "ACHIEVEMENT UNLOCKED|" + title);
            };
            if (!achievements->install(hooks, std::move(h))) achievements.reset();
        }
        std::unique_ptr<b3native::Gearbox> gearbox;   // gearbox (gearbox.h): TRANSMISSION Manual (raceopts' row)
        if (race_opts && b3native::Gearbox::requested()) {
            gearbox = std::make_unique<b3native::Gearbox>();
            gearbox->set_manual_query([&race_opts] { return race_opts && race_opts->manual_gears(); });
            if (!gearbox->install(hooks)) gearbox.reset();
        }
        std::unique_ptr<b3native::HeavyRace> heavy_race = std::make_unique<b3native::HeavyRace>();   // heavyseries (heavy_race.h)
        heavy_race->set_on_query([] { return g_live.on ? g_live.heavy_series : heavy_series_wanted(); });
        if (!heavy_race->install(hooks)) heavy_race.reset();
        std::unique_ptr<b3native::GameMods> game_mods;   // options3 (tools/native/game_mods.h)
        game_mods = std::make_unique<b3native::GameMods>();
        game_mods->set_mask([] { return g_live.on ? g_live.game_mods : game_mods_wanted(); });
        if (!game_mods->install(hooks)) game_mods.reset();
        if (single_eliminator)   // elim1: TIMED ELIMINATION is raceopts' row (its choice for the race on now)
            single_eliminator->set_timed_query([&race_opts] { return race_opts && race_opts->timed_elimination(); });
        std::unique_ptr<b3native::TitleFast> title_fast = std::make_unique<b3native::TitleFast>();   // titlefast (title_fast.h)
        title_fast->set_on_query([] { return g_live.on ? g_live.title_fast : title_fast_wanted(); });
        if (!title_fast->install(hooks)) title_fast.reset();
        // jpdisc: the Japanese disc's program -- its fonts in the made image; the small text's dictionary given here
        std::unique_ptr<b3native::JpFonts> jp_fonts;
        if (g_jp_fonts) {
            jp_fonts = std::make_unique<b3native::JpFonts>();
            if (!jp_fonts->install(hooks)) {
                std::fprintf(stderr, "native_play: the Japanese disc's fonts cannot be set up\n");
                return 2;
            }
        }
        std::unique_ptr<b3native::SettingsBack> settings_back = std::make_unique<b3native::SettingsBack>();   // settingsback
        settings_back->set_keep_query([] { return g_live.on ? g_live.settings_back : settings_back_wanted(); });
        if (!settings_back->install(hooks)) settings_back.reset();
        std::unique_ptr<b3native::ReplayView> replay_view;   // replayview (replay_view.h)
        // RACE REPLAY: on at the start (a replay file: as it was recorded, its "replays" option); off, none of it is hooked
        const bool replays_on = replay_in ? (replay_in->option("replays") && *replay_in->option("replays") == "1")
                                          : (r.replays && r.replays() != 0);
        if (replays_on) {
            replay_view = std::make_unique<b3native::ReplayView>();
            if (!replay_view->install(hooks)) replay_view.reset();
            else if (!replay_in) std::printf("native_play: RACE REPLAY on: the results pages offer Replay\n");   // (extrastart's check)
        }
        std::unique_ptr<b3native::WreckSlots> wreck_slots;   // wreckguard (wreck_slots.h): CrashTrafficBody bounded at 64
        if (b3native::WreckSlots::requested()) {
            wreck_slots = std::make_unique<b3native::WreckSlots>();
            if (!wreck_slots->install(hooks)) wreck_slots.reset();
        }
        // trafficseries (traffic_cars.h): the series on SELECT CAR, and the race's traffic vehicles (B3_TRAFFIC_CARS="player=
        // COMP/CAR18,rivals=COMP/CAR18": tests; gameopts' TUK-TUKS row: set_race_cars)
        static b3native::CarPictureGuard car_picture_guard;   // poolfix K: a car with no picture keeps the slot's (installed before
        car_picture_guard.install(hooks, g_check_run);       //  traffic_cars / extra_cars: below them, it sees the donor's id)
        std::unique_ptr<b3native::TrafficCars> traffic_cars = std::make_unique<b3native::TrafficCars>();
        traffic_cars->set_series_query([] { return g_live.on ? g_live.traffic_series : traffic_series_wanted(); });
        if (const char* e = std::getenv("B3_TRAFFIC_CARS"); e && *e && !traffic_cars->configure(e))
            std::fprintf(stderr, "native_play: B3_TRAFFIC_CARS=%s: not understood\n", e);
        if (!traffic_cars->install(hooks)) traffic_cars.reset();
        if (traffic_cars)   // paint3 (carousel_models.h): a traffic row's thumbnail drawn from its own model (its donor's picture
                            // on the carousel), in the player's paint as the car on show and the race draw it (paint3b: a
                            // traffic vehicle driven in a race is a race car slot's: the player's paint applies); classes 7 / 8
                            // only while the series are offered
                            // (TrafficCars::offered's test: otherwise they are the game's own, with pictures of their own)
            b3native::chain_carousel_resolver([](int c, int i, bool& paintable) -> std::string {
                if (c != b3native::kTrafficClass && c != b3native::kTrafficSpecialClass) return std::string();
                if (!b3native::traffic_series_event(g_live.on ? g_live.traffic_series : traffic_series_wanted(),
                                                    b3host::load<std::int32_t>(b3native::traffic_cars_detail::kChoices + 4u)))
                    return std::string();
                const std::vector<int> cars = b3native::traffic_series_cars(c);
                if (i < 0 || std::size_t(i) >= cars.size()) return std::string();
                paintable = true;
                return b3native::traffic_table()[std::size_t(cars[std::size_t(i)])].name();
            });
        // customseries (extra_cars.h): the cars of the player's folder, after the traffic series. A replay plays with the
        // cars it was made with ("extra_cars" in its header: each slot's donor and file hash) or none (no entry)
        std::unique_ptr<b3native::ExtraCars> extra_cars;
        {
            const std::string* recorded = replay_in ? replay_in->option("extra_cars") : nullptr;
            if (replay_in ? recorded != nullptr : custom_series_wanted() || beta_series_wanted()) {
                auto x = std::make_unique<b3native::ExtraCars>();
                // extras: a kind the player has off is not read. A replay: the kinds its entry names (each car "XCUS/CARn=..." or
                // "XBET/CARn=..."), as the recording read them -- a kind that was off then is not read now either, so the
                // cars of a folder it never saw do not refuse it (the slots are numbered per kind, the custom cars' first:
                // the other kind's cars never move them)
                const bool rec_custom = recorded && (recorded->compare(0, 5, "XCUS/") == 0 || recorded->find(";XCUS/") != std::string::npos);
                const bool rec_beta = recorded && (recorded->compare(0, 5, "XBET/") == 0 || recorded->find(";XBET/") != std::string::npos);
                x->scan((replay_in ? rec_custom : custom_series_wanted()) ? b3native::ExtraCars::custom_dir() : std::filesystem::path(),
                        (replay_in ? rec_beta : beta_series_wanted()) ? b3native::ExtraCars::beta_dir() : std::filesystem::path());
                if (recorded && x->entry() != *recorded) {
                    std::fprintf(stderr, "native_play: replay: made with other custom cars (%s); the cars folder has %s: it cannot play as "
                                 "recorded\n", recorded->c_str(), x->entry().empty() ? "none" : x->entry().c_str());
                    // (the box, as the other refusals: the game's window would otherwise close with no word)
                    if (!offscreen) tell_word(b3native::StartWord::kTitleReplay, b3native::StartWord::kReplayCustomCars, exe_dir, {}, true);
                    return 2;
                }
                x->set_series_query([] { return true; });
                // wtextra: EXTRA CARS IN WORLD TOUR (the EXTRAS word's bit: a replay's own; $B3NATIVE_WT_EXTRA_CARS=0|1 live)
                x->set_world_tour_query([] { return extra_on(b3settings::kExtraWorldTourCars, "B3NATIVE_WT_EXTRA_CARS"); });
                // customrivals: RIVALS USE CUSTOM CARS (the EXTRAS word's bit: a replay's own; $B3NATIVE_CUSTOM_RIVALS=0|1 live)
                x->set_custom_rivals_query([] { return extra_on(b3settings::kExtraCustomRivals, "B3NATIVE_CUSTOM_RIVALS"); });
                // custcars: CUSTOM CARS IN THEIR SERIES (the EXTRAS word's bit: a replay's own; $B3NATIVE_CUSTOM_IN_SERIES=0|1 live)
                x->set_classes_query([] { return extra_on(b3settings::kExtraCustomInSeries, "B3NATIVE_CUSTOM_IN_SERIES"); });
                if (const char* e = std::getenv("B3_EXTRA_CARS"); e && *e && !x->configure(e))
                    std::fprintf(stderr, "native_play: B3_EXTRA_CARS=%s: not understood\n", e);
                if (x->install(hooks)) extra_cars = std::move(x);
            }
        }
        // extras: CUSTOM / BETA off this start (a live run): a remembered car of an off kind -- SELECT CAR's chosen one, the
        // choices' slots, as a save restored from a session that had it -- races as its donor (a car no longer in its
        // folder: COMPCAR1), so nothing looks up an id the game's list lacks. The folders are read for the donors only. Each
        // change is an event of the recording ("extra_demote": the slot and the donor), which playback applies.
        // B3NATIVE_EXTRAS_DEMOTE_TEST=1 (tests): both kinds treated as off here, so a chosen extra car shows it
        struct ExtraOff {
            bool custom = false, beta = false;
            std::vector<b3native::ExtraCar> cars;
            std::uint64_t demoted = 0;
        };
        static ExtraOff extra_off;
        const bool demote_test = [] { const char* e = std::getenv("B3NATIVE_EXTRAS_DEMOTE_TEST"); return e && e[0] == '1'; }();
        if (!replay_in && (demote_test || !custom_series_wanted() || !beta_series_wanted())) {
            extra_off.custom = demote_test || !custom_series_wanted();
            extra_off.beta = demote_test || !beta_series_wanted();
            extra_off.cars = b3native::extra_scan_all(b3native::ExtraCars::custom_dir(), b3native::ExtraCars::beta_dir()).cars;
        }
        if (extra_cars)   // paint3 (carousel_models.h): a CUSTOM / BETA row's thumbnail drawn from its own model (its donor's
                          // picture on the carousel), in the player's paint as the car on show; only while offered
            b3native::chain_carousel_resolver([x = extra_cars.get()](int c, int i, bool& paintable) -> std::string {
                std::string m = x->thumb_model(c, i);
                if (!m.empty()) paintable = true;
                return m;
            });
        static b3native::TwoPlayerMenu two_player_menu;   // twoplayer: ONLINE in a session (two_player_menu.h)
        // (tpreplay: a two-player session's replay played alone has its main menu too -- the ONLINE row not greyed, its
        //  leave box -- else the game's menu, its cursor skipping a greyed ONLINE, parts from the recording)
        const bool tp_replay = replay_in && replay_in->option("two_player") && *replay_in->option("two_player") == "1";
        if (tp_args.on() || tp_replay) two_player_menu.install(hooks, &b3native::platform::disc::language_text);
        std::unique_ptr<b3native::OnlineUi> online_ui;   // online redesign: the ONLINE pages (tools/native/online_ui.h)
        const char* oui = std::getenv("B3NATIVE_ONLINE_UI");   // (0: the game's own online pages: the older checks' tours)
        if ((std::getenv("B3NATIVE_ONLINE") || std::getenv("B3NATIVE_ONLINE_READY")) && !(oui && *oui == '0')) {
            online_ui = std::make_unique<b3native::OnlineUi>();
            // the player's account: the launcher's name and the account from its key (player_key.h account_fields)
            const char* nm = std::getenv("B3NATIVE_ONLINE_NAME");
            const std::string name = nm ? b3native::online::clean_name(nm) : std::string();
            if (!name.empty()) {
                const char* kd = std::getenv("B3NATIVE_ONLINE_KEY_DIR");
                const std::filesystem::path dir = kd && *kd ? std::filesystem::path(kd) : b3io::user_dir();
                b3native::online::PlayerKey key;
                std::string why;
                if (b3native::online::load_or_create_key(dir, &key, &why)) {
                    const auto f = b3native::online::account_fields(name, key);
                    online_ui->set_account(f.account, f.password, name);
                    const char* ma = std::getenv("B3NATIVE_ONLINE_MAP_ALLOWED");
                    online_ui->set_identity(b3native::online::display_name(name, key.number), b3native::online::key_fingerprint(key.pub), !(ma && *ma == '0'));
                } else {
                    std::fprintf(stderr, "online_ui: no player key (%s): the game's own account pages\n", why.c_str());
                }
            }
            online_ui->set_language([] { return std::string(b3native::platform::disc::language_text()); });
            online_ui->set_clipboard([](const char* t) { if (g_set_clipboard) g_set_clipboard(t); });
            online_ui->set_typing([](bool on) { b3native::MenuMouse::port_text() = on; },
                                  [] { return g_menu_mouse ? g_menu_mouse->taken() : std::string(); },
                                  [] { if (g_request_paste) g_request_paste(); });
            {   // online3: the popups (the renderer's host panel)
                b3native::OnlineUi::PanelFns pf;
                pf.open = [](const char* s) { return g_panel_open ? g_panel_open(s) : -1; };
                pf.rows = [](const char* s) { if (g_panel_rows) g_panel_rows(s); };
                pf.take = [](char* b, int n) { return g_panel_take ? g_panel_take(b, n) : 0; };
                pf.close = [] { if (g_panel_close) g_panel_close(); };
                pf.base = [](const char* s) { if (g_panel_base) g_panel_base(s); };
                pf.old_page = [](int on) { if (g_old_page) g_old_page(on); };
                pf.overlay = [](const char* s) { if (g_panel_overlay) g_panel_overlay(s); };
                pf.opened = [] { g_panel_opened = true; };
                online_ui->set_panel(pf);
                online_ui->set_router(&set_router_allowed);
                online_ui->set_dots([](const std::vector<std::uint8_t>& d) { b3gv_native::set_friend_dots(d); });
            online_ui->set_start_prompt([](bool on) { b3gv_native::set_start_prompt(on); });
            online_ui->set_wait_fn([](const std::string& t) { b3gv_native::set_online_wait(t); });   // the corner indicator
            }
            // repl-box (online_box_guard.h): the game's message box and front-end sounds while ONLINE, under online_ui's
            // hooks (installed first: online_ui's on top decide first)
            g_online_box_guard = std::make_unique<b3native::OnlineBoxGuard>();
            if (g_online_box_guard->install(hooks)) {
                b3native::OnlineBoxGuard::Ui gu;
                gu.show = [u = online_ui.get()](const std::string& t, const std::string& title) { u->show_message(t, title); };
                gu.to_hub = [u = online_ui.get()] { u->guard_to_hub(); };   // (a joiner: its own lobby at once)
                gu.ask = [u = online_ui.get()](const std::string& t, const std::string& title, std::function<void(int)> done) {
                    return u->ask_message(t, title, std::move(done));
                };
                gu.language = [] { return std::string(b3native::platform::disc::language_text()); };
                g_online_box_guard->set_ui(gu);
                g_online_box_guard->set_hidden([] { return b3native::OnlineUi::results_on(); });   // (menus' RESULTS: the race's pages under it guarded)
            } else {
                g_online_box_guard.reset();
            }
            if (!online_ui->install(hooks)) {
                online_ui.reset();
                if (g_online_box_guard) g_online_box_guard->set_ui({});   // (no online_ui: the guard's callbacks gone with it)
            }
            g_online_ui = online_ui.get();
#if __has_include("online_box_guard.h")
            if (g_online_box_guard && online_ui) b3native::menus_install_words(*g_online_box_guard, online_ui.get());   // [menus hook] §7
            if (online_ui) b3native::menus_install_ui();   // [menus hook] online's results_up / host_left_words
#endif
        }
        std::unique_ptr<b3native::CardSilence> card_silence;   // save1: no card messages (tools/native/card_silence.h)
        if (b3native::CardSilence::requested() && std::getenv("B3NATIVE_SAVES_ROOT")) {
            card_silence = std::make_unique<b3native::CardSilence>();
            if (!card_silence->install(hooks)) card_silence.reset();
        }
        b3native::MoreRivals::check_run = offscreen;   // (its race-changing test hooks: checks only)
        std::unique_ptr<b3native::MoreRivals> more_rivals;   // MORE RIVALS: up to 8 cars in a RACE (tools/native/more_rivals.h)
        // replay compatibility: a recording made with it says so ("more_rivals" 1); one without it plays with RIVALS up to
        // the game's 5 (its Right on 5 wrapped to 0)
        const bool more_rivals_on = replay_in ? [&] { const std::string* o = replay_in->option("more_rivals"); return o && *o == "1"; }()
                                              : b3native::MoreRivals::requested();
        // (a playback takes B3NATIVE_MORE_RIVALS from the recording -- replay_file.h kGameEnv, set above -- so a =0 given
        // to it is ignored; this refuses only a recording whose own environment says 0 against its header)
        if (more_rivals_on && !b3native::MoreRivals::requested()) {   // (guest RAM was sized without its reservation)
            std::fprintf(stderr, "native_play: the replay was recorded with MORE RIVALS; it cannot play with B3NATIVE_MORE_RIVALS=0\n");
            return 2;
        }
        if (replay_in && !more_rivals_on) std::printf("more_rivals: the replay was recorded without MORE RIVALS: RIVALS up to the game's 5\n");
        if (more_rivals_on) {
            more_rivals = std::make_unique<b3native::MoreRivals>();
            if (!more_rivals->install(hooks)) more_rivals.reset();
            else {
                more_rivals->set_eliminator_query([&single_eliminator] { return single_eliminator && single_eliminator->selected(); });
                // extras: more than 5 rivals only with MORE RIVALS on (a test's B3NATIVE_MORE_RIVALS=6 / 7 forces a field: on)
                more_rivals->set_on_query([] { return b3native::MoreRivals::forced() || extra_on(b3settings::kExtraMoreRivals, "B3NATIVE_MORE_RIVALS"); });
            }
        }
        // extras: MORE RIVALS (RIVALS up to 7) only with its EXTRAS row on ($B3NATIVE_MORE_RIVALS=1: on; a replay: its word)
        if (race_opts && more_rivals)
            race_opts->set_rivals_max([] { return extra_on(b3settings::kExtraMoreRivals, "B3NATIVE_MORE_RIVALS") ? b3native::MoreRivals::kMaxRivals : 0; });
        // replay1 (src/native/replay_file.h): the session recorded (--record-replay, RECORD REPLAYS) or a replay played;
        // either way the live settings below are latched per VBlank (g_live)
        const b3native::replay::Report neutral_report = [] {
            b3native::replay::Report s{};
            std::memcpy(s.data(), b3native::platform::sif::neutral_pad_sample(), 32);
            return s;
        }();
        std::unique_ptr<b3native::replay::Recorder> rrec;
        std::unique_ptr<b3native::replay::StreamWriter> rstream;   // media1: the recording so far, at each checkpoint
        std::unique_ptr<b3native::replay::Player> rplay;
        std::unique_ptr<b3native::TuningConsole> tuning;   // tune4 (installed below, before the table is sealed)
        bool units_recorded = false;   // units1: a "speed_units" entry is in the recording
        bool limits_recorded = false;  // gamemods1: "idle_pause" / "long_event_end" entries are in the recording
        bool game_mods_recorded = false;   // options3: a "game_mods" entry is in the recording
        bool takedown_pitch_recorded = false;   // hudmods: a "takedown_pitch" entry is in the recording
        bool dj_recorded = false;               // issues #42 / #20: the DJ settings' entries are in the recording
        bool split_music_recorded = false;      // splitmusic: a "split_music" entry is in the recording
        bool music_volume_recorded = false;   // musicvol1: a "music_volume" entry is in the recording
        bool music_loudness_recorded = false;   // musicloud: a "music_loudness" entry is in the recording
        bool race_time_recorded = false;   // todrace: a "race_time" entry is in the recording
        bool wt_traffic_recorded = false;  // wttraffic: a "wt_traffic" entry is in the recording
        bool wt_colours_recorded = false;  // wtcolours: a "wt_rival_colours" entry is in the recording
        bool game_options_recorded = false;   // gameopts: a "game_options" entry is in the recording
        bool nemesis_recorded = false;        // nemesis: a "nemesis" entry is in the recording
        bool party_moon_recorded = false;     // party1: the last "party_moon" entry recorded
        unsigned game_options_shown = 0;      // gameopts: the race's latched options last logged / published
        std::uint64_t game_options_fired = 0;  // gameopts: the Crashbreakers fired outside Crash mode, last logged
        std::uint64_t traffic_boom_seen = 0;   // trafficboom: its blasts and Crashbreaker tiers, last logged
        std::uint64_t race_opts_word = 0;  // raceopts: the race's record word last given to the renderer
        bool traffic_check_recorded = false;   // trafficcheck: a "traffic_check" entry is in the recording
        unsigned traffic_check_shown = 0;      // trafficcheck: the race's latched mode last logged / published
        bool race_opts_active = false;     // raceopts: a Single Event stage of the page's mode is the game's mode
        bool heavy_recorded = false;       // heavyseries: a "heavy_series" entry is in the recording
        bool traffic_recorded = false;     // trafficseries: a "traffic_series" entry is in the recording
        bool traffic_racing = false;       // trafficseries: a race with a traffic vehicle as the player's car
        std::uint32_t traffic_shown = 0xFFFFFFFFu;   // trafficseries: SELECT CAR's series << 16 | car last seen
        std::uint32_t extra_shown = 0xFFFFFFFFu;     // customseries: the same for CUSTOM
        bool tuk_set = false;                        // party1: TUK-TUKS given to trafficseries (set_race_cars)
        bool extra_racing = false;                   // customseries: a race with an extra car as the player's car
        bool title_fast_recorded = false;  // titlefast: a "title_fast" entry is in the recording
        bool settings_back_recorded = false;   // settingsback: a "settings_back" entry is in the recording
        bool crash_ram_fix_recorded = false;   // crashramfix: a "crash_ram_fix" entry is in the recording
        int title_seen = 0;                // titlefast: the title page's input (1) and its prompt (2) seen this visit (the log)
        std::uint64_t title_input_vblank = 0;
        bool extra_rows_recorded[4] = {};      // carstats1 / blinkers1 / rrparts1 / tidy160: "car_stats" / "turn_signals" / "road_rage_parts" / "extra_particles" entries are in it
        bool heavy_racing = false;         // heavyseries: a heavyweight race is the game's (records kept apart)
        std::uint32_t heavy_shown = 0xFFFFFFFFu;   // heavyseries: SELECT CAR's series << 16 | car last seen
        auto sample_live = [&](std::uint64_t v) {   // recording: the renderer's values for this VBlank
            char buf[1024] = {};
            // tpreplay: in a session (net) the live settings are the session's latched ones, the same on both copies: the
            // recorder writes them as they are and never samples this PC's own (a side recording alone desynced: its own
            // EXTRAS / options taken mid-session); playback then has the session's values
            if (!net) {   // online1: a session's values stay the latched ones
                g_live.date = r.date_format ? r.date_format() : 0;
                g_live.music_mode = r.music ? r.music(buf, int(sizeof buf - 1)) : 0;
                g_live.music_dir = buf;
            }
            rrec->setting(v, "date_format", std::to_string(g_live.date));
            if (!net) g_live.photo_row = photo_row_wanted();   // photorow1: the row changes the menu's navigation
            rrec->setting(v, "photo_row", g_live.photo_row ? "1" : "0");
            if (!net) g_live.game_mods = game_mods_wanted();   // options3: kept from the first VBlank it is not 0 (as speed units)
            if (g_live.game_mods != 0 || game_mods_recorded) {
                rrec->setting(v, "game_mods", std::to_string(g_live.game_mods));
                game_mods_recorded = true;
            }
            // gameopts: GAMEPLAY's options (they change the race; kept from the first VBlank one is on)
            if (!net) g_live.game_options = game_options ? game_options_wanted() : 0u;
            if (g_live.game_options != 0 || game_options_recorded) {
                rrec->setting(v, "game_options", std::to_string(g_live.game_options));
                game_options_recorded = true;
            }
            // nemesis: the race's nemesis (its model, as hex; kept from the first VBlank there is one)
            if (const std::uint64_t nm = nemesis ? nemesis->current() : 0; nm != 0 || nemesis_recorded) {
                char hx[24];
                std::snprintf(hx, sizeof hx, "%llx", static_cast<unsigned long long>(nm));
                rrec->setting(v, "nemesis", hx);
                nemesis_recorded = true;
            }
            // extras: the word (the SELECT OPTIONS rows, SELECT MODE's ELIMINATOR, RIVALS' range change navigation): every VBlank, first (the rows below
            // follow it)
            if (!net) g_live.extras = extras_wanted();
            rrec->setting(v, "extras", std::to_string(g_live.extras));
            if (!net) g_live.race_time_row = race_time_row_wanted();   // raceopts: the row changes SELECT OPTIONS' navigation
            if (g_live.race_time_row) rrec->setting(v, "race_time_row", "1");
            if (!net) g_live.race_weather_row = race_weather_row_wanted();   // condrows: the WEATHER row (also SELECT OPTIONS' navigation)
            if (!net) g_live.wt_traffic = wt_traffic_wanted();   // wttraffic: kept from the first VBlank it is not the game's
            if (g_live.wt_traffic != 2u || wt_traffic_recorded) {
                rrec->setting(v, "wt_traffic", std::to_string(g_live.wt_traffic));
                wt_traffic_recorded = true;
            }
            if (!net) g_live.wt_colours = r.wt_rival_colours ? unsigned(r.wt_rival_colours()) & 0x103u : 0u;   // wtcolours: as wt_traffic
            if (g_live.wt_colours != 0u || wt_colours_recorded) {
                rrec->setting(v, "wt_rival_colours", std::to_string(g_live.wt_colours));
                wt_colours_recorded = true;
            }
            if (g_live.race_weather_row) rrec->setting(v, "race_weather_row", "1");
            // raceopts: the page's choice from the first VBlank on (kept when it changes; the header says the rows are there)
            if (race_opts) rrec->setting(v, "race_options", race_opts->choice().code());
            // trafficcheck: TRAFFIC CHECKING (it changes the race; kept from the first VBlank it is on)
            if (!net) g_live.traffic_check = traffic_check ? traffic_check_wanted() : 0u;
            if (g_live.traffic_check || traffic_check_recorded) {
                rrec->setting(v, "traffic_check", std::to_string(g_live.traffic_check));
                traffic_check_recorded = true;
            }
            // heavyseries: the series changes SELECT CAR's navigation (kept from the first VBlank it is on)
            if (!net) g_live.heavy_series = heavy_race && heavy_series_wanted();
            if (g_live.heavy_series || heavy_recorded) {
                rrec->setting(v, "heavy_series", g_live.heavy_series ? "1" : "0");
                heavy_recorded = true;
            }
            // trafficseries: the series changes SELECT CAR's navigation (kept from the first VBlank it is on)
            if (!net) g_live.traffic_series = traffic_cars && traffic_series_wanted();
            if (g_live.traffic_series || traffic_recorded) {
                rrec->setting(v, "traffic_series", g_live.traffic_series ? "1" : "0");
                traffic_recorded = true;
            }
            // titlefast: the title's wait changes when Start is taken (kept from the first VBlank it is on)
            if (!net) g_live.title_fast = title_fast && title_fast_wanted();
            if (g_live.title_fast || title_fast_recorded) {
                rrec->setting(v, "title_fast", g_live.title_fast ? "1" : "0");
                title_fast_recorded = true;
            }
            // settingsback: Back on a SETTINGS page keeps its changes (kept from the first VBlank it is on)
            if (!net) g_live.settings_back = settings_back && settings_back_wanted();
            if (g_live.settings_back || settings_back_recorded) {
                rrec->setting(v, "settings_back", g_live.settings_back ? "1" : "0");
                settings_back_recorded = true;
            }
            // crashramfix: the rammers' flags change the race once a rammer without a trailer rams (kept from the first VBlank
            // it is on; a recording without it, as every older one: the draft's flags on playback)
            if (!net) g_live.crash_ram_fix = crash_ram_fix != nullptr;
            if (g_live.crash_ram_fix || crash_ram_fix_recorded) {
                rrec->setting(v, "crash_ram_fix", g_live.crash_ram_fix ? "1" : "0");
                crash_ram_fix_recorded = true;
            }
            // carstats1 / blinkers1 / rrparts1: each row kept from the first VBlank it is on (a recording without the entry: off)
            {
                const bool now[4] = {net ? g_live.car_stats : r.car_stats && r.car_stats() != 0,   // (a session: its latched values)
                                     net ? g_live.turn_signals : r.turn_signals && r.turn_signals() != 0,
                                     net ? g_live.road_rage_parts : r.road_rage_parts && r.road_rage_parts() != 0,
                                     net ? g_live.extra_particles : r.extra_particles && r.extra_particles() != 0};   // (tidy160)
                const char* keys[4] = {"car_stats", "turn_signals", "road_rage_parts", "extra_particles"};
                if (!net) g_live.car_stats = now[0];
                if (!net) g_live.turn_signals = now[1];
                if (!net) g_live.road_rage_parts = now[2];
                if (!net) g_live.extra_particles = now[3];
                for (int k = 0; k < 4; ++k)
                    if (now[k] || extra_rows_recorded[k]) {
                        rrec->setting(v, keys[k], now[k] ? "1" : "0");
                        extra_rows_recorded[k] = true;
                    }
            }
            // units1: kept from the first VBlank it is KM/H (a recording at MPH, the game's, has no entry: as before)
            if (!net) g_live.units = r.speed_units ? (r.speed_units() == 1 ? 1 : 0) : 0;
            if (g_live.units != 0 || units_recorded) {
                rrec->setting(v, "speed_units", std::to_string(g_live.units));
                units_recorded = true;
            }
            // gamemods1: START AT, from the first VBlank (read once, at the boot; a recording at the game's start has none)
            if (v == 0) {
                if (!net) g_live.boot_to = r.boot_to ? r.boot_to() : 0;
                if (const int f = b3native::BootBoost::forced(); f >= 0 && !net) g_live.boot_to = f;
                if (g_live.boot_to != 0) rrec->setting(v, "boot_to", std::to_string(g_live.boot_to));
                // and whether the save holds its profile, read now and kept (a replay does not depend on the local save)
                if (!net) g_live.boot_profile = g_live.boot_to >= 2 ? (start_at_profile_in_save(g_live.boot_to - 2) ? 1 : 0) : -1;
                if (g_live.boot_profile >= 0) rrec->setting(v, "boot_profile", std::to_string(g_live.boot_profile));
            }
            // gamemods1: IDLE PAUSE / END VERY LONG EVENTS, kept from the first VBlank they are off (none: the game's)
            if (!net) g_live.idle_pause = r.idle_pause ? (r.idle_pause() == 0 ? 0 : 1) : 1;
            if (!net) g_live.long_event_end = r.long_event_end ? (r.long_event_end() == 0 ? 0 : 1) : 1;
            if (g_live.idle_pause == 0 || limits_recorded) rrec->setting(v, "idle_pause", std::to_string(g_live.idle_pause));
            if (g_live.long_event_end == 0 || limits_recorded) rrec->setting(v, "long_event_end", std::to_string(g_live.long_event_end));
            limits_recorded = limits_recorded || g_live.idle_pause == 0 || g_live.long_event_end == 0;
            // hudmods: TAKEDOWN STREAK PITCH, kept from the first VBlank it is on (a recording with it off has no entry: as
            // before). It changes which of the game's takedown sounds play, so a replay plays them as recorded
            if (!net) g_live.split_music = r.split_music ? (r.split_music() & 3) : 0;   // (a session: off on both copies)
            if (g_live.split_music != 0 || split_music_recorded) {
                rrec->setting(v, "split_music", std::to_string(g_live.split_music));
                split_music_recorded = true;
            }
            if (!net) g_live.takedown_pitch = r.takedown_pitch ? (r.takedown_pitch() == 1 ? 1 : 0) : 0;
            if (g_live.takedown_pitch != 0 || takedown_pitch_recorded) {
                rrec->setting(v, "takedown_pitch", std::to_string(g_live.takedown_pitch));
                takedown_pitch_recorded = true;
            }
            // issues #42 / #20: DJ IN SINGLE EVENT, DJ TALKS (kept from the first VBlank either is not the game's; sound only)
            if (!net) g_live.dj_single_event = r.dj_single_event ? (r.dj_single_event() == 1 ? 1 : 0) : 0;
            if (!net) g_live.dj_timing = r.dj_timing ? (r.dj_timing() == 1 ? 1 : 0) : 0;
            if (g_live.dj_single_event != 0 || g_live.dj_timing != 0 || dj_recorded) {
                rrec->setting(v, "dj_single_event", std::to_string(g_live.dj_single_event));
                rrec->setting(v, "dj_timing", std::to_string(g_live.dj_timing));
                dj_recorded = true;
            }
            rrec->setting(v, "music", std::to_string(g_live.music_mode) + "|" + g_live.music_dir);
            // musicvol1: CUSTOM MUSIC VOLUME, kept from the first VBlank it is not 100 % (a recording at 100 % has no
            // entry: as before). Sound only: a replay plays the custom songs as loud as they were recorded
            if (!net) g_live.music_volume = r.music_volume ? r.music_volume() : 100;
            if (g_live.music_volume != 100 || music_volume_recorded) {
                rrec->setting(v, "music_volume", std::to_string(g_live.music_volume));
                music_volume_recorded = true;
            }
            if (!net) g_live.music_loudness = r.music_loudness ? r.music_loudness() : 1;   // musicloud: as music_volume (Even out: none)
            if (g_live.music_loudness != 1 || music_loudness_recorded) {
                rrec->setting(v, "music_loudness", std::to_string(g_live.music_loudness));
                music_loudness_recorded = true;
            }
            // the music folder the game would play from (custom_soundtrack.h mode(): the environment wins)
            int mode = g_live.music_mode;
            std::string folder = g_live.music_dir;
            if (const char* e = std::getenv("B3NATIVE_MUSIC_MODE"); e && e[0] >= '0' && e[0] <= '2' && !e[1]) mode = e[0] - '0';
            if (const auto e = b3io::getenv("B3NATIVE_MUSIC_DIR")) folder = *e;
            if (mode != 0 && !folder.empty() && !rrec->replay().option("music_fp." + folder)) {
                const std::vector<std::string> files = b3music::list_audio_files(folder);
                rrec->replay().options.emplace_back("music_fp." + folder, music_fingerprint(folder, files));
                // eatrax1: the custom songs' EA TRAX modes as they are now (custom_soundtrack.h modes_digits)
                rrec->replay().options.emplace_back("music_modes." + folder, b3native::CustomSoundtrack::modes_digits(folder, files));
            }
        };
        bool replay_rumble = false;   // rumble1: playback's acknowledging mode (the recording's "rumble" setting)
        std::string replay_extra_race;   // carpacks: the recording's last race's extra cars ("extra_race" events)
        unsigned extra_race_serial = 0;
        auto apply_live = [&](std::uint64_t v) {   // playback: the recorded values from this VBlank on
            b3native::CustomSoundtrack::replay_vblank();   // review (M2): the VBlank before's music hand-over, what was left
            for (const b3native::replay::SettingOp* op : rplay->settings(v)) {
                if (op->key == "rumble") replay_rumble = op->value == "1";
                else if (op->key == "tune") {   // tune4: a tuning edit, written on this VBlank
                    b3tune::Event ev;
                    if (tuning && b3tune::parse_event_value(op->value, ev)) { ev.vblank = v; tuning->replayed(ev); }
                }
                else if (op->key == "photo_row") g_live.photo_row = op->value == "1";   // photorow1
                else if (op->key == "traffic_check") g_live.traffic_check = b3native::traffic_check_entry(op->value.c_str());   // trafficcheck
                else if (op->key == "game_mods") g_live.game_mods = std::uint32_t(std::strtoul(op->value.c_str(), nullptr, 10));   // options3
                else if (op->key == "game_options") g_live.game_options = b3native::game_options_entry(op->value.c_str());   // gameopts
                else if (op->key == "nemesis") g_live.nemesis = std::strtoull(op->value.c_str(), nullptr, 16);         // nemesis
                else if (op->key == "party_moon") g_live.party_moon = op->value == "1";   // party1
                else if (op->key == "extra_race") replay_extra_race = op->value;   // carpacks: a race's extra cars as recorded
                else if (op->key == "party_press") {   // party1: this VBlank's CRASH / AI DRIVER presses ("c<n> a<n>")
                    int c = 0, a = 0;
                    if (std::sscanf(op->value.c_str(), "c%d a%d", &c, &a) == 2) { g_live.party_crash += c; g_live.party_ai += a; }
                }
                else if (op->key == "race_time_row") g_live.race_time_row = op->value == "1";   // raceopts
                else if (op->key == "race_weather_row") g_live.race_weather_row = op->value == "1";   // condrows
                else if (op->key == "wt_traffic") g_live.wt_traffic = unsigned(std::strtoul(op->value.c_str(), nullptr, 10)) & 0x307u;   // wttraffic
                else if (op->key == "wt_rival_colours") g_live.wt_colours = unsigned(std::strtoul(op->value.c_str(), nullptr, 10)) & 0x103u;   // wtcolours
                else if (op->key == "race_night_row") {}   // (the one-row CONDITIONS of extras' test builds: no meaning now)
                else if (op->key == "title_fast") g_live.title_fast = b3native::title_fast_entry(op->value.c_str());   // titlefast
                else if (op->key == "settings_back") g_live.settings_back = b3native::settings_back_entry(op->value.c_str());   // settingsback
                else if (op->key == "crash_ram_fix") g_live.crash_ram_fix = op->value == "1";   // crashramfix
                else if (op->key == "traffic_series") g_live.traffic_series = b3native::traffic_series_entry(op->value.c_str());   // trafficseries
                else if (op->key == "heavy_series") g_live.heavy_series = b3native::heavy_series_entry(op->value.c_str());   // heavyseries
                else if (op->key == "extras") g_live.extras = std::uint32_t(std::strtoul(op->value.c_str(), nullptr, 10)) & b3settings::kExtrasMask;   // extras
                else if (op->key == "date_format") g_live.date = std::atoi(op->value.c_str());
                else if (op->key == "speed_units") g_live.units = std::atoi(op->value.c_str()) == 1 ? 1 : 0;   // units1
                else if (op->key == "boot_to") g_live.boot_to = std::atoi(op->value.c_str());   // gamemods1
                else if (op->key == "boot_profile") g_live.boot_profile = op->value == "1" ? 1 : 0;
                else if (op->key == "idle_pause") g_live.idle_pause = op->value == "0" ? 0 : 1;
                else if (op->key == "long_event_end") g_live.long_event_end = op->value == "0" ? 0 : 1;
                else if (op->key == "car_stats") g_live.car_stats = op->value == "1";               // carstats1
                else if (op->key == "turn_signals") g_live.turn_signals = op->value == "1";         // blinkers1
                else if (op->key == "road_rage_parts") g_live.road_rage_parts = op->value == "1";   // rrparts1
                else if (op->key == "extra_particles") g_live.extra_particles = op->value == "1";   // tidy160
                else if (op->key == "takedown_pitch") g_live.takedown_pitch = op->value == "1" ? 1 : 0;   // hudmods
                else if (op->key == "dj_single_event") g_live.dj_single_event = op->value == "1" ? 1 : 0;   // issue #42
                else if (op->key == "dj_timing") g_live.dj_timing = op->value == "1" ? 1 : 0;               // issue #20
                else if (op->key == "dj_game") b3native::DjModes::set_game_dj(op->value == "1");            // issue #20 (Never)
                else if (op->key == "split_music") g_live.split_music = std::atoi(op->value.c_str()) & 3;   // splitmusic
                else if (op->key == "now_playing") g_live.now_playing = op->value;   // nowplaying1
                else if (op->key == "music_volume") g_live.music_volume = std::atoi(op->value.c_str());   // musicvol1
                else if (op->key == "music_loudness") g_live.music_loudness = op->value == "0" ? 0 : 1;   // musicloud
                else if (op->key == "race_time") g_live.race_time = std::atoi(op->value.c_str());   // todrace
                else if (op->key == "car_viewer") g_live.car_viewer_request = true;   // gamemods1
                else if (op->key == "extra_demote") {   // extras: a remembered extra car's slot given its donor
                    unsigned at = 0;
                    unsigned long long donor = 0;
                    if (std::sscanf(op->value.c_str(), "%8X:%16llX", &at, &donor) == 2) g_live.demotes.emplace_back(b3host::gaddr(at), std::uint64_t(donor));
                }
                else if (op->key == "replay") g_live.replay_presses += 1;   // replayview: a REPLAY press that was acted on
                else if (op->key == "records_board") g_live.records_presses += 1;   // records3: a RECORDS BOARD press acted on
                else if (op->key == "shift") {   // gearbox: this VBlank's SHIFT UP / SHIFT DOWN presses ("u<n> d<n>")
                    unsigned u = 0, d = 0;
                    if (std::sscanf(op->value.c_str(), "u%u d%u", &u, &d) == 2) { g_live.shift_up += int(u); g_live.shift_down += int(d); }
                }
                else if (op->key == "music_end" || op->key == "music_pos" || op->key == "music_list")   // M2
                    b3native::CustomSoundtrack::replayed(op->key, op->value);
                else if (op->key == "music") {
                    const std::size_t bar = op->value.find('|');
                    g_live.music_mode = std::atoi(op->value.substr(0, bar).c_str());
                    g_live.music_dir = bar == std::string::npos ? std::string() : op->value.substr(bar + 1);
                }
            }
        };
        if (!replay_out.empty()) {
            rrec = std::make_unique<b3native::replay::Recorder>(neutral_report);
            b3native::replay::Replay& h = rrec->replay();
            h.started = static_cast<std::int64_t>(std::time(nullptr));
            {
                const std::time_t now = static_cast<std::time_t>(h.started);
                std::tm lt{}, gt{};
#ifdef _WIN32
                localtime_s(&lt, &now);
                gmtime_s(&gt, &now);
#else
                localtime_r(&now, &lt);
                gmtime_r(&now, &gt);
#endif
                long off = (lt.tm_hour - gt.tm_hour) * 3600L + (lt.tm_min - gt.tm_min) * 60L;
                if (lt.tm_year != gt.tm_year) off += lt.tm_year > gt.tm_year ? 86400L : -86400L;
                else if (lt.tm_yday != gt.tm_yday) off += lt.tm_yday > gt.tm_yday ? 86400L : -86400L;
                h.utc_offset = static_cast<std::int32_t>(off);
            }
            h.version = b3port::version();
            h.program_size = kElfSize;
            h.program_fnv = kElfFnv;
#if defined(_WIN32)
            const char* host = "windows";
#elif defined(__APPLE__)
            const char* host = "macos";
#else
            const char* host = "linux";
#endif
            h.info = {{"recorded", b3port::runlog::stamp(static_cast<std::time_t>(h.started))}, {"host", host}, {"build", b3port::version_line()}};
            h.options = {{"idle_skip", idle_skip ? "1" : "0"}, {"movie_skip", movie_skip_on ? "1" : "0"},
                         {"explore_movies", explore_movies ? "1" : "0"}, {"strict", strict ? "1" : "0"},
                         {"race_opts", race_opts ? "1" : "0"},   // raceopts: SELECT OPTIONS' rows (playback follows it)
                         {"single_eliminator", single_eliminator ? "1" : "0"},   // elim1: SELECT MODE's fifth row
                         {"more_rivals", more_rivals ? "1" : "0"},   // MORE RIVALS: RIVALS up to 7 (playback follows it)
                         {"ram_hash", "2"}};   // ghvariant: the checkpoints leave the program variants' places out
            // M2 (custom_soundtrack.h): the custom songs' ends and positions recorded as events, played back from them
            h.options.emplace_back("music_events", "1");
            h.options.emplace_back("mods_apart", "1");   // mods_apart.h: races with gameplay mods kept apart (playback follows it)
            b3native::CustomSoundtrack::replay_mode() = b3native::CustomSoundtrack::Replay::kRecord;
            if (extra_cars) h.options.emplace_back("extra_cars", extra_cars->entry());   // customseries: the cars (playback checks them)
            {   // nfsrow (pc_menu.h): EXTRAS's rows this run (8: the demo's row gone; 9: kept, or the port's menu rows off)
                const char* nr = std::getenv("B3NATIVE_NFS_ROW");
                const char* pr = std::getenv("B3NATIVE_PC_ROW");
                const bool kept = (nr && nr[0] == '1' && nr[1] == 0) || (pr && pr[0] == '0' && pr[1] == 0);
                h.options.emplace_back("extras_rows", kept ? "9" : "8");
            }
            {   // eusw (replay_file.h compatible): the disc's release, the crash damage's (a session's host's), a session's films
                const std::string rel = b3native::disc_release(b3native::disc_info_now());
                h.options.emplace_back("release", rel);
                if (!session_rig.empty() && session_rig != rel) h.options.emplace_back("rig", session_rig);
                std::string films;
                for (const std::string& f : session_films) films += (films.empty() ? "" : ",") + f;
                if (!films.empty()) h.options.emplace_back("films", films);
            }
            if (mixed_v2) h.options.emplace_back("mixed_rivals", "2");   // mixedfix: Mixed's draw (none: 1.4.0's)
            if (r.rival_choice) {   // chooserivals: RIVALS' CARS Chosen's cars as this run has them (playback uses these)
                std::string v;
                for (int i = 1; i <= 7; ++i) v += (i > 1 ? "," : "") + std::to_string(r.rival_choice(i));
                h.options.emplace_back("rival_choice", v);
            }
            if (r.unlock_everything)   // unlockall: the switch at the recording's start (a change during it is not recorded)
                h.options.emplace_back("unlock_everything", r.unlock_everything() ? "1" : "0");
            h.options.emplace_back(b3native::kProgressRuleEntry, b3native::kProgressRuleNow);   // records1: a race kept apart counts for the profile
            h.options.emplace_back(b3native::kBoardsEntry, "1");   // records2: its races kept apart update their boards
            if (extreme_entry)   // extreme5: TRAFFIC Extreme as this run has it (playback follows it)
                h.options.emplace_back("extreme_traffic", extreme_scale != 5.0f ? "3" : extreme_headroom ? "5h" : "5");
            h.options.emplace_back("replays", replay_view ? "1" : "0");   // replayview: RACE REPLAY (its hooks installed at the start)
            if (tp_args.on()) h.options.emplace_back("two_player", "1");   // tpreplay: a two-player session (its main menu: playback has it)
            h.options.emplace_back("card_timing", card_instant ? "instant" : "card");   // batch B (B1): which card this run has
            h.options.emplace_back("pad_path", pad_direct ? "direct" : "device");   // batch B (B2): which pad path this run has
            if (b3native::platform::logical_schedule()) {   // logsched (none: cycle), with the spin guard's bound
                h.options.emplace_back("schedule", "logical");
                h.options.emplace_back("schedule_spin", std::to_string(b3native::platform::spin_vblanks()));
            }
            for (const char* name : b3native::replay::kGameEnv)
                if (const char* e = std::getenv(name)) h.options.emplace_back(std::string("env.") + name, e);
            if (const std::string g = b3native::tuning_gameplay_ids(mod_overlay); !g.empty()) h.info.emplace_back("gameplay", g);   // tune4
            if (!g_voice_code.empty()) h.options.emplace_back("voice", g_voice_code);   // 1.3.0: the training's narration
            if (!g_voice_code.empty()) h.options.emplace_back("training_pictures", g_training_pictures ? "imported" : "english");
            if (const std::string dj = b3native::platform::disc::dj_voice(); !dj.empty()) {   // and the DJ, bank for bank
                h.options.emplace_back("dj_voice", dj);
                h.options.emplace_back("dj_banks", g_dj_banks);
            }
            if (!mod_overlay.empty()) {   // modkit1: the mod set (playback takes these ids and checks the hash)
                h.options.emplace_back("mods.ids", mod_ids);
                h.options.emplace_back("mods.hash", b3mod::hex64(mod_overlay.set_hash()));
            }
            if (const auto root_s = b3io::getenv("B3NATIVE_SAVES_ROOT")) {   // the card as the game gets it (ProfileCard::attach)
                const std::filesystem::path root = b3io::u8path(*root_s);
                h.card = true;
                h.card_slot = b3native::save::read_active_slot(root);
                std::optional<std::int64_t> fixed;
                if (const char* t = std::getenv("B3NATIVE_CARD_FILE_TIME"); t && *t) fixed = std::strtoll(t, nullptr, 10);
                std::string why;
                const auto loaded = b3native::save::load_profile(root, h.card_slot, &why, fixed);
                h.card_sav = b3native::save::write_sav(loaded ? loaded->dirs : b3native::save::Directories{});   // unreadable: an empty card, as attach
                {   // records3: the card's records boards (replay_file.h BRDS), so the replay's throwaway card has them
                    const std::filesystem::path bdir = root / "records" / std::to_string(h.card_slot);
                    std::error_code bec;
                    std::vector<std::string> files;
                    for (const auto& e : std::filesystem::directory_iterator(bdir, bec)) files.push_back(e.path().filename().string());
                    for (const std::string& name : b3native::board_list(files)) {
                        std::ifstream bf(bdir / (name + ".b3rec"), std::ios::binary);
                        h.boards.emplace_back(name, b3native::replay::Bytes((std::istreambuf_iterator<char>(bf)), std::istreambuf_iterator<char>()));
                    }
                }
            }
            g_live.on = true;
            sample_live(0);
            rstream = std::make_unique<b3native::replay::StreamWriter>(replay_out, replay_auto ? replay_out.parent_path() : std::filesystem::path());
        }
        if (replay_in) {
            rplay = std::make_unique<b3native::replay::Player>(*replay_in);
            if (const std::string* me = replay_in->option("music_events"); me && *me == "1")   // M2: recorded with them
                b3native::CustomSoundtrack::replay_mode() = b3native::CustomSoundtrack::Replay::kPlay;
            g_live.on = true;
            g_playing_replay = true;
            apply_live(0);
        }
        static int (*g_date_format)() = nullptr;   // mac5: SETTINGS > GAME > LANGUAGE AND UNITS > DATE FORMAT (tools/native/date_format.h)
        g_date_format = r.date_format;
        b3native::DateFormat date_format;
        date_format.install(hooks, [] { return g_live.on ? g_live.date : g_date_format ? g_date_format() : 0; });
        static b3native::EndWordHook end_word;   // onlscreens W3: Road Rage's end word, as the game's banner picks it
        end_word.install(hooks);
        static b3native::RrTeamsHook rr_teams;   // onlscreens W3: Road Rage's teams, as the game sets them for a race
        rr_teams.install(hooks);
        static b3native::TakedownsHook takedowns;   // TAKEDOWNS: online RACE's slam rule as Road Rage's when its host chose Easier
        takedowns.install(hooks);
        static b3native::rematch_params::Hook rematch_params;   // onlscreens: a rematch's params as the player's own
        rematch_params.install(hooks);
        static b3native::TeamTraceHook team_trace;   // development: B3NATIVE_RR_TEAM_TRACE=1 -- who changes a Road Rage team
        team_trace.install(hooks);
        static int (*g_speed_units)() = nullptr;   // units1: SETTINGS > GAME > LANGUAGE AND UNITS > SPEED UNITS (tools/native/speed_units.h)
        g_speed_units = r.speed_units;
        b3native::SpeedUnits speed_units;
        speed_units.install(hooks, [] { return g_live.on ? g_live.units : g_speed_units ? g_speed_units() : 0; },
                            [] { return static_cast<std::uint64_t>(b3native::platform::vblank_count()); });
        static int (*g_boot_to)() = nullptr;   // gamemods1: PC SETTINGS > GAME > STARTING AND LOADING > START AT
        g_boot_to = r.boot_to;
        static b3native::BootBoost boot_boost;
        boot_boost.install(hooks, [] { return g_live.on ? g_live.boot_to : g_boot_to ? g_boot_to() : 0; }, [](int slot) {
            // a recording's (or this session's boot-time) answer; else the save now (an older recording: the local save)
            if (g_live.on && g_live.boot_profile >= 0) return g_live.boot_profile == 1;
            return start_at_profile_in_save(slot);
        });
        static int (*g_idle_pause)() = nullptr, (*g_long_event_end)() = nullptr;   // gamemods1: GAME > MODES
        g_idle_pause = r.idle_pause;
        g_long_event_end = r.long_event_end;
        static b3native::GameLimits game_limits;
        game_limits.install(hooks, [] { return g_live.on ? g_live.idle_pause : g_idle_pause ? g_idle_pause() : 1; },
                            [] { return g_live.on ? g_live.long_event_end : g_long_event_end ? g_long_event_end() : 1; });
        WorldTourRequest::install(hooks);   // extras: NIGHT / RAIN IN WORLD TOUR's events (the request noted)
        b3native::scene_pool::EmptyWatch::install(hooks, g_check_run);   // poolfix: an empty (checks: or broken) menu pool said
        static b3native::NatResend nat_resend;   // find M: the NAT rows sent again in the ROOM (checks: B3NATIVE_TEST_DROP_NAT)
        nat_resend.install(hooks, g_check_run);
        g_unlock_all.install(hooks);   // unlockall: UNLOCK EVERYTHING (off unless the setting says so)
        {   // unlockall: held off for an online session (records-plan): the same predicate as OnlineRace's -- the whole run online
            // (--online-host / --online-join), or the player in the ONLINE section; set before any session can start
            static const bool online_run = [] { const char* e = std::getenv("B3NATIVE_ONLINE_HOST"); return e && *e && *e != '0'; }();
            g_unlock_all.set_hold([] { return online_run || b3native::platform::online_in_section(); });
        }
        static b3native::CarViewer car_viewer;   // gamemods1: the retail car viewer, from YOUR GARAGE (car_viewer.h)
        car_viewer.install(hooks, [] { return static_cast<std::uint64_t>(b3native::platform::vblank_count()); });
        static int (*g_takedown_pitch)() = nullptr;   // hudmods: PC SETTINGS > AUDIO > SOUND > TAKEDOWN STREAK PITCH
        g_takedown_pitch = r.takedown_pitch;
        b3native::TakedownPitch takedown_pitch;
        takedown_pitch.install(hooks, [] { return g_live.on ? g_live.takedown_pitch : g_takedown_pitch ? g_takedown_pitch() : 0; },
                               [] { return static_cast<std::uint64_t>(b3native::platform::vblank_count()); });
        static int (*g_dj_single_event)() = nullptr, (*g_dj_timing)() = nullptr;   // issues #42 / #20 (dj_modes.h)
        g_dj_single_event = r.dj_single_event;
        g_dj_timing = r.dj_timing;
        b3native::DjModes dj_modes;
        dj_modes.install(hooks, [] { return g_live.on ? g_live.dj_single_event : g_dj_single_event ? g_dj_single_event() : 0; },
                         [] { return g_live.on ? g_live.dj_timing : g_dj_timing ? g_dj_timing() : 0; });
        b3native::TrafficPeaks traffic_peaks;   // bumper: a check aid ($B3NATIVE_TRAFFIC_PEAKS=1; nothing hooked otherwise)
        traffic_peaks.install(hooks, [] { return static_cast<unsigned long long>(b3native::platform::vblank_count()); });
        b3native::WtRivalColours wt_rival_colours;   // wtcolours (a replay: as recorded)
        {
            // (the live settings' latch: a recording's as recorded, a two-player session's Game on both copies)
            const auto word = [&r] { return g_live.on ? int(g_live.wt_colours) : r.wt_rival_colours ? r.wt_rival_colours() : 0; };
            wt_rival_colours.install(hooks, [word] { return word() & 0xFF; },
                                     [&r, replay_rival_choice](int slot) {
                                         const int v = !replay_rival_choice.empty() ? (slot >= 1 && slot <= 7 ? replay_rival_choice[std::size_t(slot - 1)] : 0)
                                                                                    : r.rival_choice ? r.rival_choice(slot) : 0;
                                         return (v >> 8 & 0xFF) - 1;
                                     },
                                     [word] { return (word() >> 8 & 1) != 0; },
                                     [](unsigned slots) { b3gv_native::set_chosen_paints(slots); });
        }
        static int (*g_split_music)() = nullptr;   // splitmusic: PC SETTINGS > AUDIO > RACE SOUNDS > SPLIT SCREEN MUSIC, INTRO MUSIC
        g_split_music = r.split_music;
        static b3native::SplitMusic split_music;
        split_music.install(hooks, [] { return g_live.on ? g_live.split_music : g_split_music ? g_split_music() : 0; });
        b3native::TrainingVoice training_voice;   // 1.3.0 VOICES: the race training's narration (English: nothing wrapped)
        if (!g_voice_code.empty()) training_voice.install(hooks, g_voice_code);
        // the ONLINE dialog's words: the port's own instead of the PS2's "no network adaptor" (tools/native/online_message.h;
        // B3NATIVE_ONLINE_MESSAGE=0: the game's text)
        b3native::OnlineMessage online_message;
        online_message.set_language(b3native::platform::disc::language_text());   // 1.1: a language pack's words
        online_message.install(hooks);
        // audit26 (tools/native/card_words.h): the card's questions and errors in PC words (no "memory card (PS2)")
        b3native::CardWords card_words;
        card_words.set_language(b3native::platform::disc::language_text());
        card_words.install(hooks);
        g_audio_quiet_fn = r.audio_quiet;
        if (g_audio_quiet_fn)   // a long save wait: the sound's quiet span (card_service.h), then the fast-load state again
            card_service.long_wait = [](bool on) { g_audio_quiet_fn(on ? 1 : (g_audio_quiet_state ? 1 : 0)); };
        static int (*g_music)(char*, int) = nullptr;   // PC SETTINGS > AUDIO > MUSIC (tools/native/custom_soundtrack.h)
        g_music = r.music;
        static int (*g_music_volume)() = nullptr;   // musicvol1: CUSTOM MUSIC VOLUME
        g_music_volume = r.music_volume;
        static int (*g_music_loudness)() = nullptr;   // musicloud: CUSTOM MUSIC LOUDNESS
        g_music_loudness = r.music_loudness;
        b3native::CustomSoundtrack custom_soundtrack;
        custom_soundtrack.set_volume_source([] {   // B3NATIVE_MUSIC_VOLUME=<0..200> overrides it (tests), as _MODE does
            static const int forced = [] {
                const char* e = std::getenv("B3NATIVE_MUSIC_VOLUME");
                return e && *e ? std::clamp(std::atoi(e), 0, 200) : -1;
            }();
            if (forced >= 0) return forced;
            if (g_live.on) return g_live.music_volume;   // replay1: the latched value
            return g_music_volume ? g_music_volume() : 100;
        });
        custom_soundtrack.set_loudness_source([] {   // B3NATIVE_MUSIC_LOUDNESS=0|1 overrides it (tests)
            static const int forced = [] {
                const char* e = std::getenv("B3NATIVE_MUSIC_LOUDNESS");
                return e && (*e == '0' || *e == '1') ? *e - '0' : -1;
            }();
            if (forced >= 0) return forced;
            if (g_live.on) return g_live.music_loudness;   // replay1: the latched value
            return g_music_loudness ? g_music_loudness() : 1;
        });
        if (!std::getenv("B3NATIVE_MUSIC_OFF"))   // B3NATIVE_MUSIC_OFF=1: not installed (comparisons)
            custom_soundtrack.install(hooks, [](char* folder, int max) {
                if (g_live.on) {   // replay1: the latched value
                    if (folder && max > 0) std::snprintf(folder, static_cast<std::size_t>(max), "%s", g_live.music_dir.c_str());
                    return g_live.music_mode;
                }
                return g_music ? g_music(folder, max) : 0;
            });
        // nowplaying1 (tools/native/now_playing_popup.h): another music app's song in the EA TRAX popup, latched per
        // VBlank below (PC SETTINGS > AUDIO > MUSIC > OTHER MUSIC APPS; no poller, no system calls while it is off)
        b3native::NowPlayingSource now_playing_source;
        static b3native::NowPlayingSource* g_now_playing = nullptr;
        g_now_playing = &now_playing_source;
        b3native::NowPlayingPopup now_playing_popup;
        if (!std::getenv("B3NATIVE_NOW_PLAYING_OFF"))
            now_playing_popup.install(hooks, []() -> const b3nowplaying::Track& { return g_now_playing->track(); });
        b3native::NowPlayingSkip now_playing_skip;   // musicskip: the game's music skip to the other app while it plays
        if (!std::getenv("B3NATIVE_NOW_PLAYING_OFF"))
            now_playing_skip.install(hooks, []() { return b3native::CustomSoundtrack::game_music_muted(); },
                                     [](b3nowplaying::Command c) { g_now_playing->request(c); }, rplay != nullptr);
        const int now_playing_env = [] {   // B3NATIVE_NOW_PLAYING=0 / 1: the setting overridden (tests)
            const char* e = std::getenv("B3NATIVE_NOW_PLAYING");
            return e && (e[0] == '0' || e[0] == '1') && !e[1] ? e[0] - '0' : -1;
        }();
        g_now_playing_from = [] {   // B3NATIVE_NOW_PLAYING_AT=<VBlank>: not read before it (tests: a popup on a known frame)
            const char* e = std::getenv("B3NATIVE_NOW_PLAYING_AT");
            if (e && *e && (*e < '0' || *e > '9')) {   // ([menus hook] <moment>:<VBlanks>: from that moment on, event_listener)
                const std::string v = e;
                const std::size_t c = v.find(':');
                g_now_playing_moment = v.substr(0, c);
                g_now_playing_delay = c == std::string::npos ? 0ull : std::strtoull(v.c_str() + c + 1, nullptr, 10);
                return ~0ull;
            }
            return e && *e ? std::strtoull(e, nullptr, 10) : 0ull;
        }();
        bool now_playing_recorded = false;
        std::uint64_t now_playing_line = 0;
        b3native::DebugHealth debug_health;   // TEST ONLY: B3NATIVE_DEBUG_HEALTH=<vblank>:<value> (tools/native/debug_health.h)
        if (b3native::DebugHealth::requested()) debug_health.install(hooks);
        b3native::CallCount call_count;   // debugging: B3NATIVE_CALL_COUNT (tools/native/debug_health.h)
        if (std::getenv("B3NATIVE_CALL_COUNT")) call_count.install(hooks);
        b3native::TimeTrace time_trace;   // sif-lane: B3NATIVE_TIME_TRACE (tools/native/time_trace.h)
        if (b3native::TimeTrace::requested() && !time_trace.install(hooks)) return 2;
        b3native::BehaviourDigest behaviour_digest;   // the behaviour golden (tools/native/behaviour_digest.h)
        if (b3native::BehaviourDigest::requested() && !behaviour_digest.install(hooks)) return 2;
        b3native::g_pcm_position = &b3native::platform::rendered_frames;   // audiocut: the audio item cut at the mixer's frames
        std::unique_ptr<b3native::MenuMouse> menu_mouse;   // mac5: the mouse in the game's menus, typed text (menu_mouse.h)
        if (b3native::MenuMouse::requested()) {
            menu_mouse = std::make_unique<b3native::MenuMouse>();
            if (!menu_mouse->install(hooks, {r.menu_actions, r.text_mode, r.text_take})) menu_mouse.reset();
            g_menu_mouse = menu_mouse.get();
            if (menu_mouse && rplay) menu_mouse->replay_text(true);   // replay1: the recorded typing, not the window's
            if (menu_mouse && net) menu_mouse->replay_text(true);     // online1: typed text is not sent yet: none
        }
        std::unique_ptr<b3native::DiffCheck> diff_check;   // mac5: B3NATIVE_DIFF (tools/native/diff_check.h)
        if (!b3native::DiffCheck::requested().empty()) {
            if (!fallback) { std::fprintf(stderr, "native_play: B3NATIVE_DIFF %s\n", needs_fallback); return 2; }
            diff_check = std::make_unique<b3native::DiffCheck>();
            if (!diff_check->install(*nb, *fallback, b3native::DiffCheck::requested(), table, n, hooks)) return 2;
        }
        std::unique_ptr<b3native::PoisonCheck> poison_check;   // mac5: B3NATIVE_POISON (tools/native/poison_check.h)
        if (b3native::PoisonCheck::requested()) {
            poison_check = std::make_unique<b3native::PoisonCheck>();
            if (!poison_check->install(hooks)) return 2;
        }
        // tune4 (tools/native/tuning_console.h): the tuning registry, when the console is on, a mod has a preset, a script
        // edits, or a recording being played has edits; otherwise nothing is wrapped
        {
            b3native::TuningConsole::Options to;
            to.presets = b3native::tuning_presets(mod_overlay);
            to.console = tuning_arg == 1 || (tuning_arg < 0 && developer_mods);   // the one Developer mods switch (above)
            bool recorded = false;
            if (replay_in)
                for (const b3native::replay::SettingOp& op : replay_in->settings) recorded = recorded || op.key == "tune";
            if (!replay_pad.empty()) {
                b3native::PadReplay peek;
                recorded = peek.load(replay_pad, b3native::PadReport{}) && !peek.tune_lines().empty();
            }
            to.replaying = replay_in || !replay_pad.empty();
            if (!to.replaying) to.script = tune_script;
            to.mods_dir = !mods_dir.empty() ? b3io::u8path(mods_dir) : b3native::save::user_data_dir().empty() ? std::filesystem::path()
                          : b3mod::mods_folder(b3native::save::user_data_dir());
            to.log_registrations = [] { const char* e = std::getenv("B3NATIVE_TUNE_LOG"); return e && *e == '1'; }();
            if (to.console || !to.presets.empty() || !to.script.empty() || recorded) {
                tuning = std::make_unique<b3native::TuningConsole>();
                const bool console = to.console;
                if (!tuning->install(hooks, std::move(to))) {
                    if (!tune_script.empty() || recorded || !b3native::tuning_presets(mod_overlay).empty()) return 2;   // asked for: no half run
                    tuning.reset();
                } else if (console && r.set_tune_hooks) r.set_tune_hooks(tuning->renderer_hooks());
            }
        }
        // sdk2b (src/native/code_mods.h): the code mods' libraries, in load order, after every port wrapper. A mod that
        // does not load is left out with its files (the set rebuilt, the renderer told); fixed for the run from here on.
        std::unique_ptr<b3native::CodeMods> code_mods;
        std::vector<b3mod::SettingSet> mod_sets_start;   // every row's value at the start (recordings: "set 0 ...")
        bool any_code = false;
        for (const b3mod::ActiveMod& m : mod_overlay.mods()) any_code = any_code || m.code.present || m.script.present;   // lua6: scripts too
        if (any_code) {
            b3native::CodeMods::Host h;
            h.port_version = b3port::version_line();
            h.vblank = [] { return b3native::platform::vblank_count(); };
            h.disc_size = [](const std::string& p) -> std::int64_t {
                b3native::platform::disc::File f;
                return f.open(p) ? static_cast<std::int64_t>(f.size) : -1;
            };
            h.disc_read = [](const std::string& p, std::uint64_t off, void* dst, std::uint64_t want) -> std::int64_t {
                b3native::platform::disc::File f;
                if (!f.open(p)) return -1;
                if (off >= f.size) return 0;
                const std::uint64_t k = std::min<std::uint64_t>(want, f.size - off);
                f.read(off, dst, static_cast<std::size_t>(k));
                return static_cast<std::int64_t>(k);
            };
            if (r.mod_texture) h.texture = [&r](std::uint32_t id, std::uint32_t w, std::uint32_t hh, const std::uint8_t* px) { r.mod_texture(id, w, hh, px); };
            if (r.mod_texture) h.texture_free = [&r](std::uint32_t id) { r.mod_texture(id, 0, 0, nullptr); };   // (0 x 0, no pixels: drop it)
            const bool window_values = !offscreen && !mods_pref.empty();
            if (window_values) h.saved_values = [&](const std::string& id) { return b3mod::load_values(b3mod::settings_file(mods_pref, id)); };
            code_mods = std::make_unique<b3native::CodeMods>(hooks, b3native::guest_arena(), h);
            std::vector<b3native::CodeMods::Candidate> cands;
            std::vector<b3mod::ModState> state;
            std::set<std::string> left_out;
            for (const b3mod::ActiveMod& m : mod_overlay.mods()) {
                if (!m.code.present && !m.script.present) continue;
                if (const auto it = code_refused.find(m.id); it != code_refused.end()) {
                    std::printf("native_play: mods: %s: not loaded: %s\n", m.id.c_str(), it->second.c_str());
                    left_out.insert(m.id);
                    b3mod::ModState st;
                    st.id = m.id;
                    st.reason = it->second;
                    st.digest = code_digest[m.id];
                    state.push_back(st);
                    continue;
                }
                if (m.script.present) {   // lua6: a script mod, the same loader (src/native/script_mods.h)
                    cands.push_back(b3native::script_candidate(m, developer_mods, code_digest.count(m.id) ? code_digest[m.id] : std::string()));
                    continue;
                }
                b3native::CodeMods::Candidate k{m.id, m.version, m.dir, m.library, m.code.platform, nullptr, {}, {}};
                k.code = m.code;
                k.trust_digest = code_digest[m.id];   // checked again right before the library loads
                cands.push_back(std::move(k));
            }
            for (const b3native::CodeMods::Result& res : code_mods->load(cands, developer_mods)) {
                b3mod::ModState st;
                st.id = res.id;
                st.loaded = res.loaded;
                st.reason = res.reason;
                st.digest = code_digest[res.id];
                for (const b3mod::SettingRow& row : code_mods->settings().rows())
                    if (row.mod == res.id) st.rows.push_back(row);
                if (!res.loaded) left_out.insert(res.id);
                state.push_back(st);
            }
            if (!offscreen && !mods_pref.empty()) {   // the launcher's Mods page shows it
                std::string why;
                if (!b3mod::save_state(mods_pref, state, &why)) std::fprintf(stderr, "native_play: mods: %s\n", why.c_str());
            }
            if (!left_out.empty()) {   // the set without them: the game and the renderer read none of their files
                std::vector<const b3mod::Mod*> keep;
                for (const b3mod::Mod* m : mods_selected)
                    if (!left_out.count(m->manifest.id)) keep.push_back(m);
                const std::vector<std::string> errors_before = mod_overlay.errors();
                mod_overlay = b3mod::Overlay::build(keep, true, &mods_penv);   // patches3: the same patches, from the cache
                if (tuning) tuning->drop_presets(left_out);   // tune4: and without their [tuning] presets
                for (const std::string& e : mod_overlay.errors())   // printed above already, unless new (the cache went away)
                    if (std::find(errors_before.begin(), errors_before.end(), e) == errors_before.end())
                        std::fprintf(stderr, "native_play: mods: %s (folder %s)\n", e.c_str(), b3mod::path_utf8(mods_root).c_str());
                mod_ids.clear();
                for (const b3mod::ActiveMod& m : mod_overlay.mods()) mod_ids += (mod_ids.empty() ? "" : ",") + m.id;
                b3native::platform::disc::set_overlay(mod_overlay.empty() ? nullptr : &mod_overlay);
                if (mod_overlay.empty()) std::printf("native_play: mods: none (the code mods above did not load)\n");
                else std::printf("native_play: mods: active (%s; the first wins; without the mods that did not load): %s\n", mods_from.c_str(),
                                 b3mod::describe(mod_overlay).c_str());
                if (r.mods_set) r.mods_set(mod_ids.c_str(), mod_overlay.empty() ? "" : b3mod::hex64(mod_overlay.set_hash()).c_str());
                if (replay_in) {   // the recording was made with these mods loaded
                    const std::string* want = replay_in->option("mods.hash");
                    const std::string have = mod_overlay.empty() ? std::string() : b3mod::hex64(mod_overlay.set_hash());
                    if ((want ? *want : std::string()) != have) {
                        const std::string text = "This replay was recorded with a code mod that did not load here, so it would not play the same.";
                        std::fprintf(stderr, "native_play: replay: %s\n", text.c_str());
                        std::vector<std::string> missing;   // (langfix review: the mods that did not load, named)
                        for (const std::string& id : b3mod::split_ids(mods_arg == "none" ? std::string() : mods_arg))
                            if (std::none_of(mod_overlay.mods().begin(), mod_overlay.mods().end(), [&](const b3mod::ActiveMod& m) { return m.id == id; }))
                                missing.push_back(id);
                        if (!offscreen) tell_word(b3native::StartWord::kTitleReplay, b3native::StartWord::kReplayMods, exe_dir, {name_list(missing, box_language())});
                        return 2;
                    }
                }
                if (rrec) {   // the replay file names the set the game ran with
                    auto& info = rrec->replay().info;   // tune4: the mods that change gameplay, of this set
                    info.erase(std::remove_if(info.begin(), info.end(), [](const auto& i) { return i.first == "gameplay"; }), info.end());
                    if (const std::string g = b3native::tuning_gameplay_ids(mod_overlay); !g.empty()) info.emplace_back("gameplay", g);
                    auto& opts = rrec->replay().options;
                    opts.erase(std::remove_if(opts.begin(), opts.end(), [](const auto& o) { return o.first == "mods.ids" || o.first == "mods.hash"; }), opts.end());
                    if (!mod_overlay.empty()) {
                        opts.emplace_back("mods.ids", mod_ids);
                        opts.emplace_back("mods.hash", b3mod::hex64(mod_overlay.set_hash()));
                    }
                }
            }
            // the settings: a replay's recorded values; else --mod-set's (from the start, or at a VBlank)
            b3mod::LiveSettings& ls = code_mods->settings();
            if (rplay) {
                std::vector<b3mod::SettingSet> ev;
                for (const b3native::replay::SettingOp& op : replay_in->settings)
                    if (op.key.rfind("mod.", 0) == 0)
                        if (const std::size_t dot = op.key.find('.', 4); dot != std::string::npos)
                            ev.push_back({op.vblank, op.key.substr(4, dot - 4), op.key.substr(dot + 1), op.value});
                ls.play(std::move(ev));
            } else if (!replay_pad.empty()) {
                b3native::PadReplay peek;
                if (peek.load(replay_pad, b3native::PadReport{})) ls.play(peek.sets());
            } else {
                std::string spec = mod_set_arg;
                if (spec.empty())
                    if (const char* e = std::getenv("B3NATIVE_MOD_SET")) spec = e;
                std::vector<b3mod::SettingSet> sets;
                std::string why;
                if (!b3mod::parse_set_spec(spec, sets, &why)) { std::fprintf(stderr, "native_play: --mod-set: %s\n", why.c_str()); return 2; }
                for (const b3mod::SettingSet& s : sets)
                    if (ls.find(s.mod, s.key) < 0 || b3mod::value_from_text(ls.rows()[std::size_t(ls.find(s.mod, s.key))], s.value) < 0) {
                        std::fprintf(stderr, "native_play: --mod-set: %s.%s = %s: no such setting or value (of the mods that loaded)\n",
                                     s.mod.c_str(), s.key.c_str(), s.value.c_str());
                        return 2;
                    }
                ls.schedule(std::move(sets));
            }
            for (const b3mod::SettingSet& s : ls.boundary(0))
                std::printf("native_play: mods: setting %s.%s = %s from the start\n", s.mod.c_str(), s.key.c_str(), s.value.c_str());
            mod_sets_start = ls.snapshot(0);
            for (const b3mod::SettingSet& s : mod_sets_start)
                if (rrec) rrec->setting(0, "mod." + s.mod + "." + s.key, s.value);
            if (!ls.rows().empty() && r.mod_rows) r.mod_rows(b3mod::rows_to_text(ls.rows()).c_str());
            publish_online_mod_set(mod_overlay, &ls);   // (online: the gameplay code mods' values in the set)
            if (code_mods->any()) {   // the overlay: queued by the mods, handed to the renderer with each frame
                static b3native::CodeMods* g_code_mods = nullptr;
                g_code_mods = code_mods.get();
                b3gv_native::set_frame_hook([] {
                    g_code_mods->frame();
                    const std::vector<std::uint8_t> rec = g_code_mods->overlay_record();
                    if (!rec.empty()) b3gv_native::set_mod_overlay(rec);
                });
            } else {
                code_mods.reset();
            }
        }
        // gameplay mods (mods_apart.h): a race with a mod that changes gameplay, or with the tuning console's values changed,
        // keeps its records apart (bit 55 of the records word: its own board, no achievements). A replay recorded before
        // the rule plays as it was recorded (its races counted then).
        {
            b3native::ModsApart& ma = b3native::ModsApart::get();
            const std::string* opt = replay_in ? replay_in->option("mods_apart") : nullptr;
            if (replay_in && !(opt && *opt == "1")) {
                std::printf("native_play: mods: a replay recorded before gameplay mods kept their races apart: its races count as they did then\n");
            } else {
                std::vector<std::pair<std::string, std::vector<std::string>>> gameplay;
                for (const b3mod::ActiveMod& m : mod_overlay.mods()) {
                    std::vector<std::string> why = b3mod::gameplay_reasons(m, mods_penv.read_disc, mods_disc_lacks);
                    if (why.empty()) continue;
                    std::string list;
                    for (const std::string& w : why) list += (list.empty() ? "" : " ") + w;
                    std::printf("native_play: mods: %s changes gameplay, so its races keep their own records: %s\n", m.id.c_str(), list.c_str());
                    gameplay.emplace_back(m.id, std::move(why));
                }
                ma.set_mods(std::move(gameplay));
                std::vector<std::pair<std::string, std::vector<std::string>>> online;   // (an online game's: without the disc)
                for (const b3mod::ActiveMod& m : mod_overlay.mods())
                    if (std::vector<std::string> why = b3mod::gameplay_reasons(m, nullptr); !why.empty()) online.emplace_back(m.id, std::move(why));
                ma.set_online_mods(std::move(online));
                if (tuning) {
                    tuning->on_applied = [] { b3native::ModsApart::get().tuning_edit(); };
                    ma.set_tuning_changed([t = tuning.get()] { return t->any_changed(); });
                }
                ma.install();
            }
        }
        // Fixed for the run from here on.
        hooks.seal();
        std::unique_ptr<b3native::ReturnStandIn> return_standin;   // EXPLORATION only (tools/native/explore_standins.h)
        if (!explore_return.empty()) {
            return_standin = std::make_unique<b3native::ReturnStandIn>();
            if (!return_standin->install(*nb, explore_return)) return 2;
        }
        std::printf("native_play: %zu native functions; ELF %s; fallback %s; %s, %s\n", n, elf.c_str(),
                    !B3_NATIVE_FALLBACK ? "compiled out" : strict ? "off" : "on",
                    offscreen ? "offscreen" : "window", pace ? ("paced at " + std::to_string(hz) + " Hz").c_str() : "unpaced");

        // per VBlank: pace, pad, quit
        using clock = std::chrono::steady_clock;
        const auto period = std::chrono::duration_cast<clock::duration>(std::chrono::duration<double>(1.0 / hz));
        const auto start = clock::now();
        const auto ns_of = [](clock::time_point t) {
            return std::int64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(t.time_since_epoch()).count());
        };
        b3native::Pacer pacer;   // play1's pacing rule (fast_load.h)
        b3port::PreciseWait pace_wait;   // audit25: the wait for its time (Windows: a high-resolution timer)
#ifdef _WIN32
        if (pace) std::printf("native_play: pacing on %s\n", pace_wait.timer() ? "a high-resolution waitable timer" : "sleep + yield (B3_PACE_TIMER=0, or no high-resolution timer)");
#endif
        b3native::BehindWatch behind;   // slowcpu: the game behind real time -> the renderer holds to 60 (fast_load.h)
        std::uint64_t behind_times = 0;
        double behind_s = 0.0;
        clock::time_point behind_since{};
        std::uint64_t stall_count = 0;           // stutter: runs of late VBlanks that fell more than 2 VBlanks behind
        double stall_max_ms = 0, stall_run_ms = 0;
        bool stall_run = false;
        std::uint64_t stall_from = 0, stall_len = 0;
        const std::vector<std::pair<std::uint64_t, int>> stall_inject = [] {   // B3NATIVE_STALL (checks only)
            std::vector<std::pair<std::uint64_t, int>> out;
            const char* e = std::getenv("B3NATIVE_STALL");
            for (const char* p = e; p && *p;) {
                char* q = nullptr;
                const unsigned long long at = std::strtoull(p, &q, 10);
                if (!q || *q != ':') break;
                const long ms = std::strtol(q + 1, &q, 10);
                if (ms > 0 && ms <= 5000) out.emplace_back(at, int(ms));
                p = q && *q == ',' ? q + 1 : nullptr;
            }
            std::sort(out.begin(), out.end());
            return out;
        }();
        std::size_t next_stall = 0;
        unsigned long long audio_late_seen = 0;  // stutter: the sound's dry runs logged so far
        b3native::FeedWait feed_wait;            // trafmem
        std::uint64_t feed_waits = 0;            // trafmem: the waits for the shot runner's full hold, and their time
        double feed_wait_ms = 0;
        std::int64_t perf_prev_out = 0, perf_pace_from = 0;   // perf3: the previous hook's end, the pacing wait's start
        pacer.period = std::int64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(period).count());
        pacer.base = ns_of(start);
        const std::vector<KeyEvent> script = parse_keys(keys);
        std::size_t next_key = 0;
        if (!g_now_playing_moment.empty()) b3native::test_events::listener() = &event_listener;   // [menus hook] (NOW_PLAYING_AT on a moment)
        if (const char* ko = std::getenv("B3NATIVE_KEYS_ON"); ko && *ko) {   // (checks only: kept by --strict)
            std::string err;
            if (!g_event_keys.parse(ko, &err)) { std::fprintf(stderr, "native_play: %s\n", err.c_str()); return 2; }
            b3native::test_events::listener() = &event_listener;
        }
        if (const char* so = std::getenv("B3NATIVE_SHOTS_ON"); so && *so) {   // [menus hook] (checks only: kept by --strict)
            std::string t = so;
            for (std::size_t a = 0; a < t.size();) {
                const std::size_t b = std::min(t.find(',', a), t.size());
                const std::string e = t.substr(a, b - a);
                if (const std::size_t c = e.find(':'); c != std::string::npos) {
                    ShotWant w{e.substr(0, c), {}, false};
                    for (std::size_t d = c + 1; d < e.size();) {
                        const std::size_t z = std::min(e.find('/', d), e.size());
                        w.delays.push_back(static_cast<unsigned>(std::strtoul(e.substr(d, z - d).c_str(), nullptr, 10)));
                        d = z + 1;
                    }
                    if (!w.delays.empty()) g_shot_wants.push_back(w);
                }
                a = b + 1;
            }
            b3native::test_events::listener() = &event_listener;
        }
        // fe1: --keys2, the second controller (port 2): connected for the whole run, its report made here from its own
        // key script (src/native/input_keys: the default map), set each VBlank after port 1's
        const std::vector<KeyEvent> script2 = parse_keys(keys2);
        std::size_t next_key2 = 0;
        b3native::input::KeyPad pad2;
        if (!keys2.empty() && !rplay) {
            b3native::platform::sif::set_pad_connected(1, true);
            if (rrec) rrec->connect(0, 1, true);
            std::printf("native_play: a second controller (port 2) with %zu scripted key events\n", script2.size());
        }
        if (net) {   // online1: port 2 is the other player's (or this one's, on the joiner), connected from the start
            b3native::platform::sif::set_pad_connected(1, true);
            if (rrec) rrec->connect(0, 1, true);
            std::printf("native_play: a second controller (port 2): %s (online)\n", net->port == 1 ? "this player" : "the other player");
        }
        if (rplay)   // replay1: the ports plugged in before the boot
            for (const auto& [port, on] : rplay->step(0)) {
                b3native::platform::sif::set_pad_connected(int(port), on);
                if (port == 1 && on) std::printf("native_play: a second controller (port 2) from the replay\n");
            }
        // pad2: else the window's second gamepad is port 2 (b3r_pad_sample(1): src/b3replay/nativepad.h), plugged in /
        // pulled out as it connects and disconnects; not while --keys2, --replay-pad or --replay drives the pads
        const bool window_port2 = keys2.empty() && replay_pad.empty() && !rplay && !net;
        // replay1: the viewer's pause (Start in the window), the checkpoints, the session's driving for the file's notes
        const bool viewer_pause = rplay && !offscreen && keys.empty();
        bool viewer_start_held = true;
        std::uint64_t checks_seen = 0, checks_ok = 0, drive_starts = 0, drive_vblanks = 0;
        const std::uint32_t check_every = replay_in ? std::max<std::uint32_t>(replay_in->check_every, 1) : b3native::replay::kCheckEvery;
        bool port2_plugged = false;
        // online1: B3NATIVE_NET_DESYNC=<VBlank> (tests): the other player's report given to this game with Cross flipped on
        // that VBlank, a deliberate desync for the state check to find
        const std::uint64_t net_desync_at = [] {
            const char* e = std::getenv("B3NATIVE_NET_DESYNC");
            return e && *e ? std::strtoull(e, nullptr, 10) : 0ull;
        }();
        std::string net_end;   // online1: why the session ended (the summary at the end)
        // rumble1 (src/native/pad_actuator.h): the pads' actuator requests acknowledged while PC SETTINGS > RUMBLE is On
        // (the renderer's b3r_rumble_mode; B3NATIVE_RUMBLE=0|1 overrides it; a replay follows its recording's switches).
        // Off (the default) leaves them pending as before.
        const int rumble_forced = [] {
            const char* e = std::getenv("B3NATIVE_RUMBLE");
            return e && *e ? (*e == '0' ? 0 : 1) : -1;
        }();
        bool rumble_on = false, rumble_ever = false;
        const std::vector<MouseEvent> mouse_events = parse_mouse(mouse_script);   // mac5
        const std::vector<TextEvent> text_events = parse_text(text_script);
        std::size_t next_mouse = 0, next_text = 0;
        // batch B 6.2 (checks only; tools/native/moments.h): the run's moments written (B3NATIVE_MOMENTS_OUT), and / or the
        // scripted events tied to a reference timeline's moments (B3NATIVE_MOMENTS_ANCHOR); the shots then come from
        // B3NATIVE_MOMENTS_SHOTS (polls, asked of the renderer as their moment comes: b3r_shot_at, the renderer started
        // with --shots-later). Read only: the game is the same with or without.
        namespace mo = b3native::moments;
        mo::Writer moments_out;
        const bool moments_write = [&] { const char* e = std::getenv("B3NATIVE_MOMENTS_OUT"); return e && *e && moments_out.open(e); }();
        std::unique_ptr<mo::Anchors> anchors;
        std::vector<std::uint64_t> anchored_shots;
        std::size_t next_anchored_shot = 0;
        std::uint32_t moment_page = 0xFFFFFFFFu;
        if (const char* e = std::getenv("B3NATIVE_MOMENTS_ANCHOR"); e && *e) {
            std::ifstream f(e, std::ios::binary);
            std::stringstream text;
            text << f.rdbuf();
            std::vector<mo::Moment> ref;
            std::string why;
            if (!f || !mo::parse(text.str(), ref, &why) || ref.empty()) {
                std::fprintf(stderr, "native_play: B3NATIVE_MOMENTS_ANCHOR %s: %s\n", e, !f ? "not readable" : ref.empty() && why.empty() ? "no moments" : why.c_str());
                return 2;
            }
            anchors = std::make_unique<mo::Anchors>(std::move(ref), [](const std::string& m) { b3host::fatal(m); });
            if (const char* r = std::getenv("B3NATIVE_MOMENTS_REBASE"); r && r[0] == '1') {   // (re-recording a timeline only)
                anchors->set_rebase(true);
                std::printf("native_play: moments: REBASE: a departure from the reference is noted, not failed (re-recording only)\n");
            }
            if (const char* o = std::getenv("B3NATIVE_MOMENTS_OPEN_END"); o && o[0] == '1') {   // (race_check: a Crash test stage)
                anchors->set_open_end(true);
                std::printf("native_play: moments: OPEN END: the run's moments after the reference's last are not followed\n");
            }
            std::printf("native_play: moments: the scripted events tied to %zu moments of %s\n", anchors->size(), e);
        }
        if (const char* e = std::getenv("B3NATIVE_MOMENTS_SHOTS"); e && *e) {
            if (!anchors) { std::fprintf(stderr, "native_play: B3NATIVE_MOMENTS_SHOTS needs B3NATIVE_MOMENTS_ANCHOR\n"); return 2; }
            for (const char* q = e; *q;) {
                char* end = nullptr;
                const unsigned long long p = std::strtoull(q, &end, 10);
                if (end == q) { std::fprintf(stderr, "native_play: B3NATIVE_MOMENTS_SHOTS: not a poll list: %s\n", e); return 2; }
                anchored_shots.push_back(p);
                q = *end == ',' ? end + 1 : end;
            }
            std::sort(anchored_shots.begin(), anchored_shots.end());
            if (!g_shot_at) { std::fprintf(stderr, "native_play: B3NATIVE_MOMENTS_SHOTS: the renderer has no b3r_shot_at\n"); return 2; }
        }
        // an event's time in this run (moments.h; with no anchor: as written); max while its moment has not come
        // --pace-from (tests) with B3NATIVE_MOMENTS_ANCHOR: the pacing's start is a scripted event like the keys -- tied to
        // its moment, so the stretch the script paces still holds the events written in it (unpaced until it resolves)
        auto unpaced_at = [&](std::uint64_t v) -> bool {
            if (!pace_from) return false;
            if (!anchors) return v < pace_from;
            std::uint64_t at = 0;
            return !anchors->resolve(pace_from, mo::Unit::kVblank, at) || v < at;
        };
        auto due = [&](std::uint64_t t, mo::Unit u) -> std::uint64_t {
            if (!anchors) return t;
            std::uint64_t out = 0;
            return anchors->resolve(t, u, out) ? out : std::numeric_limits<std::uint64_t>::max();
        };
        // TEST ONLY (batch B: the replay library's pulled controller): B3NATIVE_TEST_PAD_PLUG="<vblank>:<port 1|2>:<0|1>,..." --
        // at that VBlank the port's controller pulled out (0) or put back (1) through the real path (sif::set_pad_connected,
        // as the window's second gamepad does), recorded in a replay as that hot-plug is (a replay's own plugs drive playback)
        struct TestPlug { std::uint64_t vblank; int port; bool on; };
        std::vector<TestPlug> test_plugs;
        std::size_t next_test_plug = 0;
        if (const char* e = std::getenv("B3NATIVE_TEST_PAD_PLUG"); e && *e) {
            for (const char* q = e; *q;) {
                unsigned long long tv = 0;
                int port = 0, on = 0, used = 0;
                if (std::sscanf(q, "%llu:%d:%d%n", &tv, &port, &on, &used) != 3 || port < 1 || port > 2 || (on != 0 && on != 1)) {
                    std::fprintf(stderr, "native_play: B3NATIVE_TEST_PAD_PLUG: not <vblank>:<port 1|2>:<0|1>,...: %s\n", e);
                    return 2;
                }
                test_plugs.push_back({tv, port - 1, on != 0});
                q += used;
                if (*q == ',') ++q;
            }
            std::stable_sort(test_plugs.begin(), test_plugs.end(), [](const TestPlug& a, const TestPlug& b) { return a.vblank < b.vblank; });
            std::printf("native_play: TEST ONLY: %zu scripted controller plugs (B3NATIVE_TEST_PAD_PLUG)\n", test_plugs.size());
        }
        auto moments_waiting = [&] {   // the scripted events still to come (their reference times)
            std::vector<mo::Anchors::Pending> w;
            for (std::size_t k = next_key; k < script.size(); ++k) w.push_back({script[k].vblank, mo::Unit::kVblank});
            for (std::size_t k = next_key2; k < script2.size(); ++k) w.push_back({script2[k].vblank, mo::Unit::kVblank});
            for (std::size_t k = next_mouse; k < mouse_events.size(); ++k) w.push_back({mouse_events[k].vblank, mo::Unit::kVblank});
            for (std::size_t k = next_text; k < text_events.size(); ++k) w.push_back({text_events[k].vblank, mo::Unit::kVblank});
            for (std::size_t k = next_test_plug; k < test_plugs.size(); ++k) w.push_back({test_plugs[k].vblank, mo::Unit::kVblank});
            for (std::size_t k = next_anchored_shot; k < anchored_shots.size(); ++k) w.push_back({anchored_shots[k], mo::Unit::kPoll});
            return w;
        };
        PadLog pad;
        const std::array<unsigned char, 32> neutral = [] {
            std::array<unsigned char, 32> s{};
            std::memcpy(s.data(), b3native::platform::sif::neutral_pad_sample(), 32);
            return s;
        }();
        pad.last = neutral;
        // mac4: pad recording / replay and the movie skip
        b3native::PadRecorder recorder;
        b3native::PadReplay replay;
        if (!record_pad.empty()) {
            if (recorder.open(record_pad)) {
                std::printf("native_play: recording the pad to %s\n", record_pad.c_str());
                if (const char* rtc = std::getenv("B3NATIVE_RTC")) recorder.note_rtc(rtc);   // mac5
                if (!mod_overlay.empty()) recorder.note_mods(b3mod::hex64(mod_overlay.set_hash()), mod_ids);   // modkit1
                recorder.note_gameplay(b3native::tuning_gameplay_ids(mod_overlay));   // tune4: a preset changes gameplay
                for (const b3mod::SettingSet& s : mod_sets_start) recorder.note_set(b3mod::set_line(s));      // sdk2b
            }
            else std::fprintf(stderr, "native_play: cannot write %s (no pad recording)\n", record_pad.c_str());
        }
        // (the player's live edits dropped while the game's values are the other players' too: online, a two-player session)
        if (tuning) tuning->locked = [&net] { return b3native::platform::online_in_section() || net != nullptr; };
        if (tuning)   // tune4: each edit made in this run into the pad recording and the replay file
            tuning->on_event = [&](const b3tune::Event& ev, const std::string& what) {
                b3native::platform::online_note_tuning_edit();   // (online: a set of its own from now: nobody else has these edits)
                recorder.note_tune(b3tune::event_line(ev, what));
                if (rrec) rrec->event(ev.vblank, "tune", b3tune::event_value(ev));
            };
        if (!replay_pad.empty()) {
            if (!replay.load(replay_pad, neutral)) { std::fprintf(stderr, "native_play: %s\n", replay.error().c_str()); return 2; }
            std::printf("native_play: replaying the pad from %s (%zu changes, recorded to VBlank %llu); the window's keys are ignored\n",
                        replay_pad.c_str(), replay.changes(), static_cast<unsigned long long>(replay.end()));
            if (tuning)   // tune4: the recorded tuning edits, on their VBlanks
                for (const std::string& l : replay.tune_lines()) {
                    b3tune::Event ev;
                    if (b3tune::parse_event_line(l, ev)) tuning->replayed(ev);
                }
            const std::string now = mod_overlay.empty() ? std::string() : b3mod::hex64(mod_overlay.set_hash());
            if (replay.mods() != now)   // modkit1: another mod set may not replay the same
                std::printf("native_play: mods: the recording was made with mod set %s, this run has %s: it may not replay the same\n",
                            replay.mods().empty() ? "none" : replay.mods().c_str(), now.empty() ? "none" : now.c_str());
        }
        bool pad_driving = false;
        b3native::PadContext pad_ctx = b3native::PadContext::kMenus;   // padskip (pad_context.h)
        std::uint64_t accel_seen = 0, accel_vblank = 0;
        bool game_paused = false;   // photo mode: the race's pause menu is up
        std::uint64_t pause_seen = 0, pause_vblank = 0;
        b3native::PageHold page_hold;   // the pad withheld for the PC SETTINGS page, on the VBlank grid (page_hold.h)
        bool page_held = false;
        b3gv_native::set_hold_probe(hold_probe);   // autosave1: the AUTOSAVE page's frames are held (save_screens.h)
        if (!b3gv_native::watch_extra(0x0012FA40u, [](std::uint32_t, const std::uint32_t*) { g_accel_calls.fetch_add(1, std::memory_order_relaxed); }))
            std::printf("native_play: no game view watch: the keys stay in the menu layout\n");
        // the movie skip learns each movie's file at CGtVideoDecoder::Prepare (0x3254F0; the name in $t0)
        if (!b3gv_native::watch_extra(b3native::MovieSkip::kPrepare, [](std::uint32_t, const std::uint32_t* a) {
                if (a[0] == b3native::MovieSkip::kDecoder && g_movie_skip) g_movie_skip->prepared(a[4]);
                std::string n;
                for (std::uint32_t i = 0; i < 64; ++i) {
                    const char c = static_cast<char>(b3host::load<std::uint8_t>(a[4] + i));
                    if (!c) break;
                    n.push_back(c);
                }
                // movielog (issue #17): one line per start, not per Prepare call. The game calls Prepare again until the
                // movie is ready (func_003AB0A0 busy-waits on it, CB3BackgroundComponent::Update once a frame), and while
                // the previous movie's file is still open (its close ends at the next VBlank) that is ~3000 calls in one
                // VBlank: a line and a flush each made it seconds of wall time (late VBlanks, resyncs, the sound dry).
                // The same movie called again within 2 VBlanks is the same start: counted, and summed up once.
                static b3native::MovieLog log;   // (movie_skip.h)
                const std::uint64_t v = b3native::platform::vblank_count();
                std::uint64_t retried = 0;
                if (!log.call(n, v, &retried)) return;
                if (retried)
                    std::printf("native_play: movie %s: %llu Prepare calls before it played (the game waits for its file)\n",
                                log.prev.c_str(), static_cast<unsigned long long>(retried));
                std::printf("native_play: VBlank %llu: movie %s (decoder 0x%08X, flags %u)\n", static_cast<unsigned long long>(v),
                            n.c_str(), a[0], a[5]);
                std::fflush(stdout);
            }))
            std::printf("native_play: no game view watch: movies are not skippable\n");
        b3native::MovieSkip skip;
        skip.enabled = movie_skip_on;
        if (replay_in)   // eusw: a session's replay ends the films its session ended
            if (const std::string* f = replay_in->option("films")) {
                std::size_t at = 0;
                while (at <= f->size()) {
                    const std::size_t e = std::min(f->find(',', at), f->size());
                    if (e > at) session_films.push_back(f->substr(at, e - at));
                    at = e + 1;
                }
            }
        skip.session_skip = session_films;   // eu2p (a session's), eusw (a replay's "films")
        if (net) {   // eu2p: the films the other copy would play at another length (session_movies.h)
            if (!skip.session_skip.empty()) {
                std::string list;
                for (const std::string& n : skip.session_skip) list += (list.empty() ? "" : ", ") + n;
                std::printf("native_play: online: %zu films differ from the other copy's (they end as they start, on both): %s\n",
                            skip.session_skip.size(), list.c_str());
            }
        }
        skip.load8 = [](std::uint32_t a) { return b3host::load<std::uint8_t>(a); };
        skip.store8 = [](std::uint32_t a, std::uint8_t v) { b3host::store<std::uint8_t>(a, v); };
        g_movie_skip = &skip;
        b3native::SkipHintFade hint_fade;   // mac5: the on-screen hint (movie_skip.h)
        bool hint_shown = false;
        // carsel1 (car_select.h, input_keys.h ShoulderSeries): CAR SERIES ON L1 / R1, opt-in. Each port's own translation
        // (port 2: G2's car select in MULTIPLAYER); the live reports only (a replay holds the translated ones)
        b3native::input::ShoulderSeries series1, series2;
        bool series_on = false, series_page = false;
        b3native::RaceTime race_time;   // todrace (race_time.h): DAY / NIGHT per race on the track pages
        b3native::PaintSelect paint_sel;   // paintsel (paint_select.h): the car paint panel, the game's colour choice
        int paint_page_given = -1;          // what the renderer was last told (b3r_paint_page)
        std::vector<std::uint8_t> carousel_last;   // paint3: the slots last published (serial 0), empty: none
        std::uint32_t carousel_serial = 0;
        bool elim_on = false;             // elim1: an Eliminator stage is on (single_eliminator.h racing())
        std::uint64_t records_word = 0;   // raceopts / elim1: the record word last given to the renderer (records.h)
        bool race_page = false, race_published = false;
        std::uint32_t series_shown = 0xFFFFFFFFu;   // the carousel's series / car last logged (while on)
        auto series_apply = [&](b3native::input::ShoulderSeries& t, std::array<unsigned char, 32>& rep, int port, std::uint64_t vb) {
            const bool was[2] = {t.translating(0), t.translating(1)};
            const bool changed = t.apply(rep, series_on, series_page);
            for (int k = 0; k < 2; ++k)
                if (t.translating(k) && !was[k]) {   // a press begun on the page
                    std::printf("native_play: VBlank %llu: car series: port %d %s given to the game as %s\n", static_cast<unsigned long long>(vb),
                                port + 1, k ? "R1" : "L1", k ? "Right" : "Left");
                    std::fflush(stdout);
                }
            return changed;
        };
        // fastload1: FAST LOADING (fast_load.h). The loading screen's spans are logged in every run (VBlanks, wall time).
        b3native::FastLoad fast_load;
        bool prepace_ff = false;   // ownertests: the display / sound as a fast load's (see below; --pace-from only)
        bool load_up = false, fast_setting = false, fast_setting_known = false;
        bool autosave_up = false, span_is_load = false;   // autosave1
        const bool page_log = std::getenv("B3NATIVE_PAGE_LOG") != nullptr;
        std::uint32_t page_logged = 0xFFFFFFFFu;
        std::uint8_t box_logged = 0xFF;
        std::uint64_t autosave_from = 0;
        std::uint64_t load_from = 0, loads = 0, load_vblanks = 0, load_audible_from = 0;
        std::uint64_t headroom_changes = 0, headroom_vblanks = 0;   // extreme5: the frame budget's headroom
        auto load_wall_from = clock::now();
        double load_wall = 0;
        b3native::platform::GtfsStats load_disc_from, load_disc;   // audit34: the drive's work in the loading screens
        std::fflush(stdout);
        std::string end_reason;
        // rt1: the rate in windows of 600 VBlanks (10 s of PS2 time): host wall time per window, so a slow stretch
        // (a race behind real time) shows in the log, with the fallback calls made in it
        auto rate_mark = clock::now();
        const bool run_unfocused = [] { const char* e = std::getenv("B3NATIVE_RUN_UNFOCUSED"); return e && *e && *e != '0'; }();
        std::uint64_t rate_fb = 0;
#if B3_HW_DEV
        // dev builds (make HW_DEV=1; the shipped game walks no DMA chain): the PATH3 check (hw_model_dev.h Path3Check:
        // the hardware layer's PATH3 rules against a VIF code walk of every VIF1 chain, fatal on a violation, its counts
        // at the end) and mac5's B3NATIVE_VIF1_DUMP=<first>-<last>: the words of these VIF1 transfers (by the DMA model's
        // transfer count) as the transfer reads them from guest memory (the Windows VIF1 stream against Linux's)
        {
            static unsigned long long lo = 1, hi = 0;
            if (const char* e = std::getenv("B3NATIVE_VIF1_DUMP")) std::sscanf(e, "%llu-%llu", &lo, &hi);
            b3native::platform::hw_model().on_dma = [](unsigned c, std::uint32_t chcr, std::uint32_t madr, std::uint32_t qwc, std::uint32_t tadr) {
                auto& hw = b3native::platform::hw_model();
                const std::uint32_t regs[4] = {chcr, madr, qwc, tadr};
                auto rd = [](std::uint32_t a) { std::uint32_t v = 0; std::memcpy(&v, b3host::host_pointer_checked(a, 4), 4); return v; };
                g_path3_check.kick(c, regs, hw.mskpath3(), hw.clock ? hw.clock() : 0, rd);
                const std::uint64_t n = hw.dma_count();
                static std::uint64_t vif1_hash = 0;
                if (c == 1 && n >= lo && n <= hi)
                    b3native::hash_dma_words(c, regs, vif1_hash, rd, [n](std::uint32_t a, std::uint32_t w, unsigned) {
                        std::printf("vif1 %llu %08X %08X\n", static_cast<unsigned long long>(n), a, w);
                    });
            };
        }
#endif
        // mac5: B3NATIVE_RAM_HASH=<first>-<last>:<step>: an FNV-1a hash of each MB of guest RAM at those VBlanks (where two
        // hosts' runs of one input first part: the Windows car-select hang)
        // sif-lane: B3NATIVE_RAM_HASH_IGNORE=<hex lo>-<hex hi>,...: those bytes hashed as zero (a library's own .bss that a
        // platform row no longer keeps), so two runs can be compared over everything else
        if (const char* e = std::getenv("B3NATIVE_RAM_HASH")) {
            unsigned long long lo = 0, hi = 0, step = 1;
            std::vector<std::pair<b3host::gaddr, b3host::gaddr>> ignore;
            if (const char* ig = std::getenv("B3NATIVE_RAM_HASH_IGNORE"))
                for (const char* q = ig; *q;) {
                    char* end = nullptr;
                    const unsigned long a = std::strtoul(q, &end, 16);
                    if (end == q || *end != '-') break;
                    const unsigned long b = std::strtoul(end + 1, &end, 16);
                    ignore.emplace_back(static_cast<b3host::gaddr>(a), static_cast<b3host::gaddr>(b));
                    q = *end == ',' ? end + 1 : end;
                }
            if (std::sscanf(e, "%llu-%llu:%llu", &lo, &hi, &step) >= 2 && hi >= lo && step > 0)
                b3native::platform::add_vblank_hook([lo, hi, step, ignore] {
                    const std::uint64_t v = b3native::platform::vblank_count();
                    if (v < lo || v > hi || (v - lo) % step) return;
                    // layer_check: one write per line (other threads print to stdout too; a line built from many
                    // printf calls came out split)
                    char line[64 + 32 * 9];
                    int n = std::snprintf(line, sizeof line, "native_play: VBlank %llu: ram", static_cast<unsigned long long>(v));
                    static std::vector<std::uint8_t> mbuf(0x100000u);
                    for (b3host::gaddr mb = 0; mb < 0x02000000u; mb += 0x100000u) {
                        b3host::copy_from_guest(mbuf.data(), mb, 0x100000u);
                        for (const auto& [ilo, ihi] : ignore)
                            for (b3host::gaddr a = std::max(ilo, mb); a < std::min<b3host::gaddr>(ihi, mb + 0x100000u); ++a) mbuf[a - mb] = 0;
                        std::uint64_t h = 0xCBF29CE484222325ull;
                        for (std::size_t k = 0; k < mbuf.size(); k += 8) {
                            std::uint64_t w;
                            std::memcpy(&w, mbuf.data() + k, 8);
                            h = (h ^ w) * 0x100000001B3ull;
                        }
                        n += std::snprintf(line + n, sizeof line - static_cast<std::size_t>(n), " %08x", static_cast<unsigned>(h ^ (h >> 32)));
                    }
                    std::printf("%s\n", line);
                });
        }
        // perfA (dev): B3_DEBUG_ABI=<vblank>: b3host's ABI call log for that one VBlank
        if (const char* e = std::getenv("B3_DEBUG_ABI"); e && *e) {
            const unsigned long long at = std::strtoull(e, nullptr, 0);
            b3native::platform::add_vblank_hook([at] { b3host::detail::g_debug_abi = b3native::platform::vblank_count() == at; });
        }
#ifdef __linux__
        // perf (checks only: --strict): B3_INSN_COUNT=<from>-<to>: the user-mode instructions the game thread
        // (the one that runs the VBlank hooks) retires from VBlank <from> to <to>, by the CPU's counter (perf_event_open):
        // a function's cost against another build's or setting's, independent of the machine's load. Printed at <to>.
        if (const char* e = std::getenv("B3_INSN_COUNT"); e && *e && strict) {
            unsigned long long from = 0, to = 0;
            if (std::sscanf(e, "%llu-%llu", &from, &to) == 2 && to > from) {
                b3native::platform::add_vblank_hook([from, to] {
                    static int fd = -1;
                    const unsigned long long v = b3native::platform::vblank_count();
                    if (v == from) {
                        perf_event_attr pa{};
                        pa.type = PERF_TYPE_HARDWARE;
                        pa.size = sizeof pa;
                        pa.config = PERF_COUNT_HW_INSTRUCTIONS;
                        pa.disabled = 1;
                        pa.exclude_kernel = 1;
                        pa.exclude_hv = 1;
                        fd = static_cast<int>(syscall(SYS_perf_event_open, &pa, 0, -1, -1, 0));
                        if (fd < 0) std::printf("native_play: B3_INSN_COUNT: no instruction counter (perf_event_open: %s)\n", std::strerror(errno));
                        else ioctl(fd, PERF_EVENT_IOC_RESET, 0), ioctl(fd, PERF_EVENT_IOC_ENABLE, 0);
                    } else if (v == to && fd >= 0) {
                        ioctl(fd, PERF_EVENT_IOC_DISABLE, 0);
                        unsigned long long n = 0;
                        if (read(fd, &n, sizeof n) == static_cast<ssize_t>(sizeof n))
                            std::printf("native_play: insn count: VBlank %llu-%llu: %llu user-mode instructions on the game thread\n", from, to, n);
                        close(fd);
                        fd = -1;
                    }
                });
            }
        }
#endif
        // perfA (dev): B3_WATCH_AT=<vblank>: the write watch (B3_WATCH_WRITE, b3host host.cpp) armed at that VBlank
        if (const char* e = std::getenv("B3_WATCH_AT"); e && *e) {
            const unsigned long long at = std::strtoull(e, nullptr, 0);
            const char* u = std::getenv("B3_WATCH_UNTIL");
            const unsigned long long until = u && *u ? std::strtoull(u, nullptr, 0) : 0;
            b3native::platform::add_vblank_hook([at, until] {
                if (b3native::platform::vblank_count() == at) b3host::detail::watch_arm_now();
                if (until && b3native::platform::vblank_count() == until) b3host::detail::watch_disarm_now();
            });
        }
        // sif-lane: B3NATIVE_RAM_DUMP=<vblank>[,<vblank>...]:<file prefix>: guest RAM (32 MiB) written to <prefix>_<vblank>.bin at
        // those VBlanks (two runs compared word by word where B3NATIVE_RAM_HASH says they part)
        if (const char* e = std::getenv("B3NATIVE_RAM_DUMP")) {
            const std::string spec(e);
            const std::size_t colon = spec.find(':');
            if (colon != std::string::npos) {
                std::vector<unsigned long long> at;
                for (std::size_t q = 0; q < colon;) {
                    const std::size_t comma = std::min(spec.find(',', q), colon);
                    at.push_back(std::strtoull(spec.substr(q, comma - q).c_str(), nullptr, 10));
                    q = comma + 1;
                }
                const std::string prefix = spec.substr(colon + 1);
                b3native::platform::add_vblank_hook([at, prefix] {
                    const unsigned long long v = b3native::platform::vblank_count();
                    if (std::find(at.begin(), at.end(), v) == at.end()) return;
                    std::vector<std::uint8_t> ram(0x02000000u);
                    b3host::copy_from_guest(ram.data(), 0, 0x02000000u);
                    const std::string path = prefix + "_" + std::to_string(v) + ".bin";
                    if (std::FILE* f = std::fopen(path.c_str(), "wb")) {
                        std::fwrite(ram.data(), 1, ram.size(), f);
                        std::fclose(f);
                    }
                });
            }
        }
        // mac5: B3NATIVE_HW_LOG=<first>-<last>: the DMA model's state (HwModel::debug_state) at each of these VBlanks
        // (the Windows race-start stall: the VIF1 parser's payload count against Linux's)
        if (const char* e = std::getenv("B3NATIVE_HW_LOG")) {
            unsigned long long lo = 0, hi = 0;
            if (std::sscanf(e, "%llu-%llu", &lo, &hi) == 2 && hi >= lo)
                b3native::platform::add_vblank_hook([lo, hi] {
                    const std::uint64_t v = b3native::platform::vblank_count();
                    if (v < lo || v > hi) return;
                    std::printf("native_play: VBlank %llu: ", static_cast<unsigned long long>(v));
                    b3native::platform::hw_model().debug_state(stdout);
                });
        }
        // mac5: B3NATIVE_PEEK=<hex>[,<hex>...]: these guest words logged (once, then on every change) at each VBlank --
        // a game state machine followed without a debugger (the post-race loading page's picture loader, 0x1EA4070)
        std::vector<std::pair<b3host::gaddr, std::uint32_t>> peeks;
        if (const char* e = std::getenv("B3NATIVE_PEEK")) {
            for (const char* q = e; *q;) {
                char* end = nullptr;
                const unsigned long a = std::strtoul(q, &end, 16);
                if (end == q) break;
                peeks.emplace_back(static_cast<b3host::gaddr>(a & ~3ul), 0xFFFFFFFFu);
                q = *end == ',' ? end + 1 : end;
            }
        }
        // lane-noise: B3NATIVE_GDB_WATCH=<vblank>:<hex>[,<hex>...]: at that VBlank, b3np_gdb_watch (above) for each guest
        // word -- under tools/native/ram_watch.sh every later write that changes the word is logged with its host
        // backtrace (which native function put a value into guest RAM)
        if (const char* e = std::getenv("B3NATIVE_GDB_WATCH")) {
            unsigned long long at = 0;
            std::vector<b3host::gaddr> ws;
            const char* c = std::strchr(e, ':');
            if (c) {
                at = std::strtoull(e, nullptr, 10);
                for (const char* q = c + 1; *q;) {
                    char* end = nullptr;
                    const unsigned long a = std::strtoul(q, &end, 16);
                    if (end == q) break;
                    ws.push_back(static_cast<b3host::gaddr>(a));
                    q = *end == ',' ? end + 1 : end;
                }
                b3native::platform::add_vblank_hook([at, ws] {
                    if (b3native::platform::vblank_count() != at) return;
                    for (b3host::gaddr a : ws) b3np_gdb_watch(b3host::host_pointer(a, 4), a);
                });
            }
        }
        if (!peeks.empty())
            b3native::platform::add_vblank_hook([&peeks] {
                const std::uint64_t v = b3native::platform::vblank_count();
                for (auto& [a, last] : peeks) {
                    const std::uint32_t w = b3host::load<std::uint32_t>(a);
                    if (w == last && v > 1) continue;
                    std::printf("native_play: VBlank %llu: peek %08X = %08X\n", static_cast<unsigned long long>(v), a, w);
                    last = w;
                }
            });
        b3native::platform::add_vblank_hook([&] {
            const std::uint64_t v = b3native::platform::vblank_count();
            if (rrec)   // M2: the custom songs' ends and positions of the VBlank before (their own VBlank's, so in order)
                for (const b3native::CustomSoundtrack::Event& e : b3native::CustomSoundtrack::take_events()) rrec->event(e.vblank, e.key, e.value);
            if (!g_test_stop.kind.empty() && v == g_test_stop.at) {   // robust: the stop paths' checks (B3NATIVE_TEST_STOP)
                if (g_test_stop.kind == "throw") throw std::runtime_error("test (B3NATIVE_TEST_STOP=throw): an error out of the game's code");
                if (g_test_stop.kind == "hang") {
                    std::printf("native_play: TEST: VBlank %llu: the window closed, the game's thread stops responding\n", static_cast<unsigned long long>(v));
                    std::fflush(stdout);
                    r.close(5000);
                    for (;;) std::this_thread::sleep_for(std::chrono::seconds(1));
                }
            }
            // perf3: the game's time between two hooks (emulation: EE, VU, the game's code) and the pacing wait
            const bool perf = r.perf_add && r.perf_on && r.perf_on();
            if (perf && perf_prev_out) r.perf_add(0, std::uint64_t(ns_of(clock::now()) - perf_prev_out));
            // replay1: the replay ends where its recording did (whose last VBlank's hook ran in full); the checkpoints; the
            // live settings for this VBlank
            if (rplay && v > replay_in->vblanks) { end_reason = "the replay ended"; throw PlayEnd(end_reason); }
            if ((rrec || rplay) && v % check_every == 0) {
                // ghvariant: a recording's "ram_hash" 2 (every new one) leaves the program variants' places out; older ones not
                static const bool masked = !rplay || b3port::ram_hash_form(replay_in ? replay_in->option("ram_hash") : nullptr) == 1;
                const std::uint64_t hash = replay_ram_hash(masked);
                if (rrec) rrec->check(v, hash);
                else if (const auto want = rplay->check(v)) {
                    ++checks_seen;
                    if (*want == hash) ++checks_ok;
                    else if (!replay_parted) {
                        replay_parted = v;
                        std::printf("native_play: VBlank %llu: replay: parted from the recording here (RAM %016llx, recorded %016llx)\n",
                                    static_cast<unsigned long long>(v), static_cast<unsigned long long>(hash), static_cast<unsigned long long>(*want));
                        std::fflush(stdout);
                    }
                }
            }
            if (rrec) sample_live(v);
            else if (rplay) apply_live(v);
            // audioq: SOUND OUTPUT (the sound only: the player's choice, a replay's too; the mixer takes it at its next VBlank)
            if (r.sound_output) b3native::platform::set_sound_output(r.sound_output());   // soundc C6a: 2 Enhanced
            if (party) {   // party1: PARTY MODES' buttons for this VBlank (live: the window's; a replay: the recording's)
                bool moon = false;
                int crash = 0, ai = 0;
                if (rplay) {
                    moon = g_live.party_moon;
                    crash = g_live.party_crash;
                    ai = g_live.party_ai;
                    g_live.party_crash = g_live.party_ai = 0;
                } else if (r.party_keys) {
                    const int k = r.party_keys();
                    moon = (k & 1) != 0;
                    crash = k >> 8 & 0xFF;
                    ai = k >> 16 & 0xFF;
                }
                if (game_options) game_options->refresh();
                const unsigned w = game_options ? game_options->latched() : 0u;
                if (rrec) {   // MOON JUMP held: a setting (each change); each press: an event of its VBlank
                    if (moon != party_moon_recorded) {
                        rrec->setting(v, "party_moon", moon ? "1" : "0");
                        party_moon_recorded = moon;
                    }
                    if (crash || ai) rrec->event(v, "party_press", "c" + std::to_string(crash) + " a" + std::to_string(ai));
                }
                if (replay_view && replay_view->showing()) moon = false, crash = ai = 0;   // replayview: none while a replay plays
                party->set_input(w, moon, crash, ai);
                if (replay_view && (moon || crash || ai)) replay_view->spoil("PARTY MODES' buttons were used (not in the game's recording)");   // replayview
            }
            if (traffic_cars) {   // party1: TUK-TUKS (PARTY MODES' word bit 6): every race car of a SINGLE EVENT race the
                                  // tuk-tuk, trafficseries' traffic vehicle as a race car (set for RequestOnePlayerGameMode,
                                  // which reads it; the race keeps its records apart as a traffic vehicle's)
                const bool tuk = ((g_live.on ? g_live.game_options : game_options_wanted()) & b3native::kPartyTuk) != 0;
                if (tuk != tuk_set) {
                    tuk_set = tuk;
                    const int k = tuk ? b3native::traffic_index(b3native::gtid_compress("COMPCAR18")) : -1;
                    traffic_cars->set_race_cars(k, k);
                    std::printf("native_play: VBlank %llu: party_modes: TUK-TUKS %s\n", static_cast<unsigned long long>(v),
                                tuk ? "on (SINGLE EVENT races: every race car the tuk-tuk, COMPCAR18)" : "off");
                    std::fflush(stdout);
                }
            }
            if (rplay || net) {   // nowplaying1: the track the recording latched on this VBlank (never the system's; online1: none)
                b3nowplaying::Track t;
                if (!g_live.now_playing.empty()) b3nowplaying::decode(g_live.now_playing, t);
                now_playing_source.set(t, v);
            } else {
                const bool on = now_playing_env >= 0 ? now_playing_env != 0 : r.other_music_apps && r.other_music_apps() != 0;
                const b3nowplaying::Track& t = now_playing_source.latch(on, v, v < g_now_playing_from);
                if (rrec && (now_playing_recorded || t.status != b3nowplaying::Status::kNone)) {   // a session without it: no op
                    rrec->setting(v, "now_playing", b3nowplaying::encode(t));
                    now_playing_recorded = true;
                }
                if (r.now_playing && now_playing_source.line_changes() != now_playing_line) {   // the row's "Now:" text
                    now_playing_line = now_playing_source.line_changes();
                    r.now_playing(now_playing_source.line().c_str());
                }
            }
            {   // issue #20: DJ TALKS Never is the game's own AUDIO > DJ option (tools/native/dj_modes.h): the page's request
                // made the game's way (recorded: a replay sets it on the same VBlank), and the option's value shown on the page
                static int dj_shown = -2;
                if (!rplay && !net && r.dj_request) {
                    const int req = r.dj_request();
                    if (req >= 0 && b3native::DjModes::game_dj_on() != (req == 1) && b3native::DjModes::set_game_dj(req == 1)) {
                        if (rrec) rrec->setting(v, "dj_game", req == 1 ? "1" : "0");
                        std::printf("dj_modes: VBlank %llu: the game's DJ option %s (DJ TALKS)\n", static_cast<unsigned long long>(v),
                                    req == 1 ? "on" : "off (Never)");
                        std::fflush(stdout);
                    }
                }
                const int now = b3native::DjModes::ready() ? (b3native::DjModes::game_dj_on() ? 1 : 0) : -1;
                if (r.game_dj && now != dj_shown) {
                    r.game_dj(now);
                    dj_shown = now;
                }
            }
            {   // another music app plays: the game's own music is silent (hold 3 s past short gaps between songs), then back
                static std::uint64_t other_last = 0;
                static bool other_seen = false;
                if (now_playing_source.track().status == b3nowplaying::Status::kPlaying) { other_last = v; other_seen = true; }
                const bool mute = other_seen && v - other_last < 180;
                if (mute != b3native::CustomSoundtrack::game_music_muted())
                    std::printf("native_play: VBlank %llu: game music %s (another music app %s)\n", static_cast<unsigned long long>(v),
                                mute ? "off" : "back", mute ? "plays" : "stopped");
                b3native::CustomSoundtrack::set_game_music_muted(mute);
            }
            if (tuning) tuning->vblank(v);   // tune4: this VBlank's tuning edits (after a replay's entries for it)
            if (code_mods) {   // sdk2b: the code mods' settings change here (recorded), then their on_vblank callbacks
                b3mod::LiveSettings& ls = code_mods->settings();
                // (online or in a two-player session the mods' settings are the other players' too: a change asked
                //  for there is dropped, as the tuning console's edits are)
                if (r.mod_take && !ls.playing() && (b3native::platform::online_in_section() || net != nullptr)) {
                    char buf[256];
                    std::size_t dropped = 0;
                    for (int n; (n = r.mod_take(buf, int(sizeof buf))) > 0;) ++dropped;
                    if (dropped) std::printf("native_play: VBlank %llu: mods: online: %zu setting changes dropped\n", static_cast<unsigned long long>(v), dropped);
                }
                if (r.mod_take && !ls.playing()) {   // PC SETTINGS > MODS: "<mod>.<key>=<value>" per change
                    char buf[256];
                    for (int n; (n = r.mod_take(buf, int(sizeof buf))) > 0;) {
                        const std::string c(buf, std::size_t(std::min(n, int(sizeof buf) - 1)));
                        const std::size_t dot = c.find('.'), eq = c.find('=');
                        // (a mod id with a dot: LiveSettings::find takes the whole name; readfix R14: a change not taken is said)
                        if (dot == std::string::npos || eq == std::string::npos || dot > eq ||
                            !ls.request(c.substr(0, dot), c.substr(dot + 1, eq - dot - 1), c.substr(eq + 1)))
                            std::printf("native_play: VBlank %llu: mods: the change \"%s\" not taken (no such setting, or not one of its values)\n",
                                        static_cast<unsigned long long>(v), c.c_str());
                    }
                }
                bool mod_set_changed = false;
                for (const b3mod::SettingSet& s : ls.boundary(v)) {
                    mod_set_changed = true;
                    std::printf("native_play: VBlank %llu: mods: setting %s.%s = %s\n", static_cast<unsigned long long>(v), s.mod.c_str(),
                                s.key.c_str(), s.value.c_str());
                    if (rrec) rrec->setting(v, "mod." + s.mod + "." + s.key, s.value);
                    recorder.note_set(b3mod::set_line(s));
                    if (r.mod_value) r.mod_value((s.mod + "." + s.key).c_str(), s.value.c_str());
                    if (!offscreen && !mods_pref.empty() && !ls.playing()) {   // the player's choice, kept for the next start
                        std::string why;
                        if (!b3mod::save_values(b3mod::settings_file(mods_pref, s.mod), s.mod, ls.rows(), &why))
                            std::fprintf(stderr, "native_play: mods: %s\n", why.c_str());
                    }
                }
                if (mod_set_changed) publish_online_mod_set(mod_overlay, &ls);   // (online: the set with its values again)
                code_mods->vblank();
            }
            std::array<unsigned char, 32> port1{};   // replay1: what port 2 was given this VBlank (recorded)
            bool port1_set = false;
            b3native::sampler::vblank(v);   // slowcpu (B3_SAMPLE_FROM)
            // streamslow: with the disc's test delay set (B3NATIVE_TEST_SLOW_READ), each VBlank whose wall time from the
            // last one is over 300 ms (the frame a slow read held)
            static const bool slow_test = [] { const char* e = std::getenv("B3NATIVE_TEST_SLOW_READ"); return e && *e; }();
            if (slow_test) {
                static clock::time_point last{};
                static double longest = 0;
                static std::uint64_t at = 0;
                (void)at;
                const auto now = clock::now();
                if (last != clock::time_point{}) {
                    const double ms = std::chrono::duration<double, std::milli>(now - last).count();
                    if (ms > 300) {   // (a load's VBlanks too: compare with a run without the delay)
                        std::printf("native_play: streamslow: VBlank %llu took %.0f ms\n", static_cast<unsigned long long>(v), ms);
                        std::fflush(stdout);
                    }
                    if (ms > longest) longest = ms, at = v;
                }
                last = now;
            }
            // gh37 (HEADLIGHT DAMAGE, src/b3replay/lampdamage.h): the players' race car health (+0x16B4) for the renderer, only
            // while the row is on (b3r_headlight_damage; drawn only: the game is not touched)
            if (g_headlight_damage && g_headlight_damage())
                b3gv_native::set_health(b3host::load<float>(0x0064D3B0u + 0x16B4u), b3host::load<float>(0x0064D3B0u + 0x27D0u + 0x16B4u));
            // takedowncam (TAKEDOWN CAMERA Revenge, src/b3replay/takedowncam.h): each player's takedown camera manager for the
            // renderer, only while the row is on (drawn only: read, never written)
            if (g_takedown_camera && g_takedown_camera()) publish_takedown_managers();
            if (v % 600 == 0) {
                const auto now = clock::now();
                const double s = std::chrono::duration<double>(now - rate_mark).count();
                const std::uint64_t fb = fallback ? fallback->total_calls() : 0;
                std::printf("native_play: VBlank %llu: %.1f VBlanks/s over the last 600 (%.2f s wall; %llu fallback calls)\n",
                            static_cast<unsigned long long>(v), s > 0 ? 600.0 / s : 0.0, s,
                            static_cast<unsigned long long>(fb - rate_fb));
                std::fflush(stdout);
                rate_mark = now;
                rate_fb = fb;
            }
            // mac5 (Mac 2026-11-08): the game holds while its window has lost the focus (a PC game's pause; the
            // intro movies had played unseen behind another window). Window mode only; B3NATIVE_RUN_UNFOCUSED=1 keeps
            // it running. Virtual time stops with it, so the game and its sound pick up where they were. Never while
            // ONLINE (its menus, the waiting room, a race) or in a two-player session: the other players' games go on.
            static const bool online_host_run = [] { const char* e = std::getenv("B3NATIVE_ONLINE_HOST"); return e && *e && *e != '0'; }();
            // (checks, --strict only: B3NATIVE_TEST_UNFOCUSED=<file> -- while the file exists the window counts as having
            //  lost the focus with PAUSE WHEN UNFOCUSED on; an offscreen run has no focus of its own to lose)
            static const std::string test_unfocused = [] { const char* e = std::getenv("B3NATIVE_TEST_UNFOCUSED"); return std::string(e ? e : ""); }();
            const auto unfocused = [&] {
                if (!test_unfocused.empty()) { std::error_code ec; return std::filesystem::exists(test_unfocused, ec); }
                return r.focused && !r.focused();
            };
            static bool told_online = false;   // (once a spell: the focus lost while ONLINE, the game going on)
            const bool away = (r.focused || !test_unfocused.empty()) && pace && !run_unfocused && unfocused();
            if (away && (net || online_host_run || b3native::platform::online_in_section())) {
                if (!told_online) std::printf("native_play: VBlank %llu: the window lost the focus; ONLINE: the game goes on\n", static_cast<unsigned long long>(v));
                told_online = true;
            } else if (!away) told_online = false;
            if (away && !net && !online_host_run && !b3native::platform::online_in_section()) {
                std::printf("native_play: VBlank %llu: the window lost the focus; the game holds\n", static_cast<unsigned long long>(v));
                std::fflush(stdout);
                g_focus_held.store(true);   // (the stall watchdog: a hold, not a stall)
                while (unfocused() && !r.quit_requested() && !b3native::stop_signal::pending()) std::this_thread::sleep_for(std::chrono::milliseconds(20));
                g_focus_held.store(false);
                pacer.hold_ended(ns_of(clock::now()));
                if (pacer.on) b3gv_native::set_vblank_stamp(std::uint64_t(pacer.stamp_ns()));   // stutter: no poll with the old stamp
                rate_mark = clock::now();
                std::printf("native_play: the focus is back; the game goes on\n");
                std::fflush(stdout);
            }
            if (moments_write || anchors) {   // batch B 6.2: a change of the menu's current page is a moment (read only)
                const std::uint32_t pg = b3host::load<std::uint32_t>(b3native::kMenuCurrentPage);
                if (pg != moment_page) {
                    moment_page = pg;
                    const std::string name = mo::page_name(pg);
                    const std::uint64_t poll = b3gv_native::poll_count();
                    if (moments_write) moments_out.add(name, v, poll);
                    if (anchors) anchors->on_moment(name, v, poll, moments_waiting());
                }
                for (std::uint64_t at = 0; next_anchored_shot < anchored_shots.size() &&
                                           (at = due(anchored_shots[next_anchored_shot], mo::Unit::kPoll)) != std::numeric_limits<std::uint64_t>::max();
                     ++next_anchored_shot)
                {
                    g_shot_at(static_cast<unsigned>(at));
                    // (race_check reads this: its verdicts name the written polls -- B1: the card's drift moves the shots)
                    std::printf("native_play: moments: shot %llu taken at poll %llu\n", static_cast<unsigned long long>(anchored_shots[next_anchored_shot]),
                                static_cast<unsigned long long>(at));
                }
            }
            // fastload1: the loading screen (fast_load.h: the page manager's current page, read only) and FAST LOADING
            const bool loading = b3native::loading_page_up(b3host::load<std::uint32_t>(b3native::kMenuCurrentPage));
            if (loading != load_up) {
                const auto now = clock::now();
                if (loading) {
                    load_from = v;
                    load_wall_from = now;
                    load_disc_from = b3native::platform::gtfs_stats();   // audit34
                    load_audible_from = sink.load_audible;
                    b3loadtrace::mark("loading screen up at VBlank %llu (kind %u)", static_cast<unsigned long long>(v),
                                      b3host::load<std::uint32_t>(b3native::kLoadingKind));
                    // (its look: D_01E900B0, fast_load.h kLoadingKind: 0 boot, 2 into a race, 1 / 3 the LOADING strip)
                    std::printf("native_play: VBlank %llu: loading screen up (kind %u)\n", static_cast<unsigned long long>(v),
                                b3host::load<std::uint32_t>(b3native::kLoadingKind));
                } else {
                    const double w = std::chrono::duration<double>(now - load_wall_from).count();
                    b3loadtrace::mark("loading screen gone at VBlank %llu after %.1f ms", static_cast<unsigned long long>(v), w * 1000.0);
                    ++loads;
                    load_vblanks += v - load_from;
                    load_wall += w;
                    {   // audit34: the disc's part of this load (the drive's opens and reads, host wall time)
                        const auto d = b3native::platform::gtfs_stats();
                        const double ms = double(d.read_ns - load_disc_from.read_ns) / 1e6, oms = double(d.open_ns - load_disc_from.open_ns) / 1e6;
                        load_disc.opens += d.opens - load_disc_from.opens;
                        load_disc.reads += d.reads - load_disc_from.reads;
                        load_disc.bytes += d.bytes - load_disc_from.bytes;
                        load_disc.read_ns += d.read_ns - load_disc_from.read_ns;
                        load_disc.open_ns += d.open_ns - load_disc_from.open_ns;
                        std::printf("native_play: VBlank %llu: the load's disc: %llu opens (%.1f ms), %llu reads, %.1f MB (%.1f ms) of %.2f s wall\n",
                                    static_cast<unsigned long long>(v), static_cast<unsigned long long>(d.opens - load_disc_from.opens), oms,
                                    static_cast<unsigned long long>(d.reads - load_disc_from.reads), double(d.bytes - load_disc_from.bytes) / 1048576.0, ms, w);
                    }
                    if (behind.reset()) {   // slowcpu: a new race starts from the first hold again
                        if (r.game_behind) r.game_behind(0);
                        behind_s += std::chrono::duration<double>(now - behind_since).count();
                    }
                    std::printf("native_play: VBlank %llu: loading screen gone after %llu VBlanks (%.2f s at %.2f Hz) in %.2f s wall%s; "
                                "its sound: %llu frames audible\n",
                                static_cast<unsigned long long>(v), static_cast<unsigned long long>(v - load_from),
                                double(v - load_from) / hz, hz, w, fast_load.fast() ? " (fast loading)" : !pace ? " (unpaced run)" : "",
                                static_cast<unsigned long long>(sink.load_audible - load_audible_from));
                }
                std::fflush(stdout);
                load_up = loading;
                sink.loading = loading;
            }
            // extreme5: the frame budget's headroom in a race with Extreme traffic (SINGLE EVENT's TRAFFIC, or TRAFFIC IN
            // WORLD TOUR: RaceOptions::effective_traffic, what the valves are scaled by): the game's work at half rate on the
            // virtual EE clock (platform.h set_work_scale), so a frame holds twice the PS2's work before it slips a VBlank
            // (x5 traffic: up to ~7.7 M guest instructions a frame, the PS2's 4.92 M). The race is effective_traffic's (its
            // stage the current mode, or World Tour's latch: neither in the menus); with it the game loop's state, current
            // and requested (CB3Game +0x2DA90 / +0x2DA8C, 0x0051BAD0 / 0x0051BACC) both 5 -- they are 5 in the front end too,
            // and the requested one turns 6 first when a race is left, as its loading screen comes up -- and no loading
            // screen. Menus, loading and every other race keep the PS2's budget.
            // B3NATIVE_EXTREME_HEADROOM=0: none (the checks' comparison); a replay: as recorded (extreme_headroom, above).
            {
                const bool racing = race_opts && !loading && b3host::load<std::int32_t>(0x0051BAD0u) == 5 &&
                                    b3host::load<std::int32_t>(0x0051BACCu) == 5;
                const bool extreme = extreme_headroom && racing && race_opts->effective_traffic() >= 5;   // (bumper: Bumper to bumper, 6, too)
                // (an online race: the game's network cars updated in the last half second -- its states above are 5 in the
                // front end too; its pause included: the race and the network cars go on under it)
                // onlinelag (live test 3, 2026-12-14: the host's race ran ~46-48 game frames a second: a frame's modelled
                // PS2 work, the network cars' extrapolation on top of the race, passed a VBlank, so its vsync waited for the
                // next one): an online race gets the same headroom, its frames inside a VBlank as offline
                // (headroom, 2026-12-15: held for the whole race -- OnlineRace::racing, from its setup to 10 s without an
                // update -- not on an update in the last 0.5 s: a records gap switched it off mid-race, a heavy frame slipped
                // a VBlank and the frame cap refused the catch-up tick, so that copy's race frames fell behind for good)
                const bool online_race = extreme_headroom && !loading && g_online_race && g_online_race->racing(v);
                const bool heavy = extreme || online_race;
                // bumper: Bumper to bumper x3 (x2 measured enough with the pool full: no slipped frame at x30 / x60; x3 the
                // margin, no host cost -- the modelled clock only)
                const bool bumper = extreme && race_opts->effective_traffic() == 6;
                const unsigned scale = bumper ? 3u : heavy ? 2u : 1u;
                if (scale != b3native::platform::work_scale()) {
                    b3native::platform::set_work_scale(scale);
                    ++headroom_changes;
                    std::printf("native_play: VBlank %llu: frame budget headroom %s\n", static_cast<unsigned long long>(v),
                                bumper ? "x3 (a race with Bumper to bumper traffic)" : heavy ? (extreme ? "x2 (a race with Extreme traffic)" : "x2 (an online race)") : "off");
                    std::fflush(stdout);
                }
                headroom_vblanks += heavy;
                // bumper: the host's watch on the physics manager's unchecked limits in a Bumper to bumper race (measured
                // far below them: bodies 785 / 1224, the x sweep's open intervals 72 / 256 at x60), every 60 VBlanks, said
                // once a race when one passes 90 % (tools/native/traffic_peaks.h has the layout)
                static bool bumper_warned = false;
                if (!bumper) bumper_warned = false;
                else if (v % 60 == 0 && !bumper_warned) {
                    using TP = b3native::TrafficPeaks;
                    const int bodies = b3host::load<std::int32_t>(TP::kManager + TP::kBodies);
                    const int ends = std::min(b3host::load<std::int32_t>(TP::kManager + TP::kEnds), 2448);
                    int open = 0, peak = 0;
                    for (int i = 0; i < ends; ++i) {
                        open += b3host::load<std::uint8_t>(TP::kManager + TP::kEndArray + 8u * std::uint32_t(i) + 6u) ? 1 : -1;
                        peak = std::max(peak, open);
                    }
                    if (bodies > 1100 || peak > 230) {
                        bumper_warned = true;
                        std::printf("native_play: VBlank %llu: WARNING Bumper to bumper near the physics limits: %d of 1224 bodies, "
                                    "%d of 256 open in the sweep\n", static_cast<unsigned long long>(v), bodies, peak);
                        std::fflush(stdout);
                    }
                }
            }
            // online M3: an online copy keeps real time through its loading screens (FAST LOADING off): the game's network
            // clock and its race start count frames against the other players' (docs/online-plan.md 2.4, 2.5)
            // (online on demand: only while the player is in the ONLINE section; --online-host / --online-join: the whole run)
            static const bool online_run = [] { const char* e = std::getenv("B3NATIVE_ONLINE_HOST"); return e && *e && *e != '0'; }();
            const bool online_play = online_run || b3native::platform::online_in_section();
            b3gv_native::set_online_play(online_play);   // onlinelag (the renderer's clock: HFD1 bit 1)
            b3gv_native::set_shared_values(online_play || net != nullptr);   // (the F9 overlay closed: HFD1 bit 2)
            if (online_play) b3native::platform::online_start_watch();   // (the race start: when it came, how early)
            {   // [menus hook] checks only (B3NATIVE_MENUS_SHADOW=1): the band's and RESULTS' race-side reads and their specs, as
                // their frames make them (every 15 VBlanks), in any race -- the behaviour digest with it on and off: the
                // display code leaves the game's state alone (review: no guest call, nothing that charges the clock)
                static const bool shadow = [] { const char* e = std::getenv("B3NATIVE_MENUS_SHADOW"); return e && *e == '1'; }();
                static unsigned long long shadow_n = 0, shadow_bytes = 0, shadow_st = 0, shadow_rows = 0;
                if (shadow && v % 15 == 0) {
                    namespace os = b3native::online_screens;
                    b3native::platform::OnlinePrerace pr;
                    b3native::platform::OnlineStandings st;
                    const bool a = b3native::platform::online_prerace(&pr), started = b3native::platform::online_start_reached();
                    os::BandView bv;
                    for (const auto& q : pr.players) bv.players.push_back({q.name, "", q.loaded, q.me});
                    bv.start_in_s = started ? 0.0f : pr.start_in_s;
                    shadow_bytes += os::band_spec(bv, "").size();
                    if (b3native::platform::online_standings(&st)) {
                        os::ResultsView rv;
                        for (const auto& q : st.players) {
                            os::ResultRow r;
                            r.name = q.name; r.place = q.place; r.finished = q.finished; r.me = q.me; r.left = q.left; r.host = q.host;
                            r.time_s = q.time_s; r.lap = q.lap; r.km = q.into_m < 0 ? -1.0f : q.into_m / 1000.0f;
                            rv.rows.push_back(r);
                        }
                        static const os::RoomState rs;
                        ++shadow_st;
                        shadow_rows += rv.rows.size();
                        shadow_bytes += os::results_a_spec(rv, rs, "").size();
                    }
                    if (++shadow_n % 100 == 1)
                        std::printf("[menus] shadow: VBlank %llu: the reads and specs %llu times (prerace %d; standings %llu times, %llu rows; %llu spec bytes)\n",
                                    static_cast<unsigned long long>(v), shadow_n, a ? 1 : 0, shadow_st, shadow_rows, shadow_bytes);
                }
            }
            {   // online waiting room (2026-12-13): on a keyboard Enter starts the race (the host), Esc opens OPTIONS
                static int room_mode = 0;
                const bool room = online_play && (b3host::load<std::uint32_t>(b3native::kMenuCurrentPage) & 0x01FFFFFFu) == 0x01E98490u;
                // mode 7: the title screen with nothing over it (Enter and Space are its Start)
                const bool title_up = (b3host::load<std::uint32_t>(b3native::kMenuCurrentPage) & 0x01FFFFFFu) == b3native::kTitlePage &&
                                      !b3native::message_box_up(b3host::load<std::uint8_t>(b3native::kMessageShown));
                // [menus hook] mode 2: the host -- its Space ours (the question, or the room's own START GAME: menus_room_space);
                // mode 5: our RESULTS over the race's results pages (Esc and a pad's Triangle: Leave; T: the chat)
                const int mode = room ? (b3native::online::joining() ? 1 : 2)
                                      : online_play && g_online_ui && g_online_ui->menus_results_page() ? 5
                                      : online_play && g_online_ui && (g_online_ui->menus_band_page() || g_online_ui->rematch_wait_page()) ? 6
                                      : title_up ? 7 : 0;   // [menus hook] (f) the band: Esc Leave (and the rematch's longer search)
                if (mode != room_mode && r.room_keys) {
                    static const bool trace = std::getenv("B3_PROMPT_TRACE") != nullptr;   // (with the renderer's "prompts: keyboard caps")
                    if (trace) std::printf("native_play: VBlank %llu: the screen's own keys: mode %d (was %d)\n", static_cast<unsigned long long>(v), mode, room_mode);
                    room_mode = mode;
                    r.room_keys(mode);
                }
                // (the counts taken every VBlank: one counted under a mode now gone is dropped, never acted on later)
                const int esc_n = r.results_esc ? r.results_esc() : 0, t_n = r.results_t ? r.results_t() : 0, sp_n = r.room_space ? r.room_space() : 0;
                if (mode == 5 && esc_n > 0 && g_online_ui) g_online_ui->menus_results_leave();   // [menus hook]
                if (mode == 6 && esc_n > 0 && g_online_ui) g_online_ui->menus_band_leave();      // [menus hook] (f)
                if (mode == 5 && t_n > 0 && g_online_ui) g_online_ui->menus_results_chat();      // [menus hook]
                if (mode == 2 && sp_n > 0 && g_online_ui) g_online_ui->menus_room_space();       // [menus hook]
                const int rt_n = r.room_t ? r.room_t() : 0, pc_n = r.results_pad_chat ? r.results_pad_chat() : 0;
                if ((mode == 1 || mode == 2) && rt_n > 0 && g_online_ui) g_online_ui->menus_room_chat();   // [menus hook] (d)
                const int re_n = r.room_esc ? r.room_esc() : 0;   // roominput: Esc, the ROOM's Leave (dropped unless the ROOM takes its keys)
                if ((mode == 1 || mode == 2) && re_n > 0 && g_online_ui && g_online_ui->room_takes_pad()) g_online_ui->room_pad(b3native::OnlineUi::kRoomTriangle);
                if (mode == 5 && pc_n > 0 && g_online_ui) g_online_ui->menus_chat_keypad("RESULTS");      // [menus hook] (d)
            }
            // online quick win (2026-12-15): the load back from an online race (the race over, its start long past) goes
            // as FAST LOADING says, as the post-race autosave and transit already go unpaced; a race's own load stays real
            // time (the start is agreed on the network clock, against the other copies'). Latched at the load's start: a
            // load begun after this copy drove and before any front-end page since.
            static bool after_race_load = false, load_was = false;
            if (loading && !load_was) after_race_load = online_play && g_online_drove_since_menu;
            load_was = loading;
            const bool fast_wanted = (!online_play || (loading && after_race_load)) &&
                                     (fast_loading_arg >= 0 ? fast_loading_arg != 0 : r.fast_loading && r.fast_loading() != 0);
            if (!fast_setting_known || fast_wanted != fast_setting) {
                fast_setting_known = true;
                fast_setting = fast_wanted;
                std::printf("native_play: VBlank %llu: fast loading %s%s\n", static_cast<unsigned long long>(v), fast_wanted ? "on" : "off",
                            online_play ? " (online play: real time)" : fast_wanted && !pace ? " (no effect: the run is unpaced)" : "");
                std::fflush(stdout);
            }
            // (this VBlank's mix: the platform's RW Audio hook ran before this one)
            const bool quiet = sink.take_last_peak() < b3native::kQuietPeak;
            sink.log_vblank(v);
            // autosave1 (save_screens.h): the AUTOSAVE page is up and SAVE SCREENS is Hide: the display holds the page before
            // it (hold_probe) and a paced run goes through it as through a fast load (whatever FAST LOADING says)
            const bool hide_wanted = save_screens_arg >= 0 ? save_screens_arg != 0 : r.hide_save_screens && r.hide_save_screens() != 0;
            g_hide_save_screens = hide_wanted;
            const bool autosave = hide_wanted && b3native::autosave_page_up(b3host::load<std::uint32_t>(b3native::kMenuCurrentPage)) &&
                                  !b3native::message_box_up(b3host::load<std::uint8_t>(b3native::kMessageShown));   // saveflow
            if (const char* at = b3native::scene_pool::arrival(b3host::load<std::uint32_t>(b3native::kMenuCurrentPage) & 0x01FFFFFFu, v);   // poolfix
                at && g_check_run && (b3host::load<std::uint32_t>(b3native::kMenuCurrentPage) & 0x01FFFFFFu) == b3native::scene_pool::kRoomPage)
                b3native::CarPictureGuard::note_list(at, v);   // (K: the pictures' list on arriving at the ROOM, in checks)
            if (page_log) {   // B3NATIVE_PAGE_LOG=1: each change of the menu's current page (autosave1: which page is which)
                const std::uint32_t cur = b3host::load<std::uint32_t>(b3native::kMenuCurrentPage);
                const std::uint8_t box = b3host::load<std::uint8_t>(b3native::kMessageShown);   // saveflow: and the card box's
                if (cur != page_logged || box != box_logged) {
                    page_logged = cur;
                    box_logged = box;
                    std::printf("native_play: VBlank %llu: menu page %08X, card message box %s\n", static_cast<unsigned long long>(v), cur,
                                b3native::message_box_up(box) ? "up" : "down");
                    std::fflush(stdout);
                }
            }
            if (autosave != autosave_up) {
                autosave_up = autosave;
                if (autosave) autosave_from = v;
                std::printf("native_play: VBlank %llu: AUTOSAVE page %s%s\n", static_cast<unsigned long long>(v), autosave ? "up (hidden)" : "gone after ",
                            autosave ? "" : (std::to_string(v - autosave_from) + " VBlanks").c_str());
                std::fflush(stdout);
            }
            // instant hub (online_ui.h holding()): a transit on this copy alone goes as an autosave does, at once (its
            // sound muted from the first VBlank: no quiet tail waited for)
            const bool online_hold = g_online_ui && g_online_ui->fast();   // (a local transit's VBlanks unpaced; holding(): the display only)
            const b3native::FastLoad::Step fl =
                fast_load.step(pace && !unpaced_at(v) && (loading ? fast_wanted : autosave || online_hold), loading || autosave || online_hold,
                               quiet || online_hold);
            if (fl.began) span_is_load = loading;
            // trafmem: an offscreen shot runner whose hold is full (a shot still pending far behind this unpaced game: the
            // feed keeps every race tick from the shot's warm-up on, ~0.3 MB each with TRAFFIC Extreme) holds the game
            // here until the shot is taken (b3r_feed_full; wall time only, as the scene wait below: the same VBlanks with
            // the same state). As long as the hold moves (the renderer taking its shots); 120 s without it (a renderer
            // that stopped drawing): then on, and the feed's byte bound drops the oldest.
            // (review: a wait that ran out is not started again for that hold: FeedWait)
            // tuning_check (B3TUNE_OVERLAY_SCRIPT, offscreen): the game held (wall time only) until the renderer has run the
            // overlay script's action of the poll pushed, so each runs on its own poll however far behind the renderer
            // is (a load's frames are few); 10 s at most each
            static const bool tune_script = std::getenv("B3TUNE_OVERLAY_SCRIPT") != nullptr;
            if (tune_script && r.tune_script_wait) {
                const auto t0 = clock::now();
                while (r.tune_script_wait() && !r.quit_requested() && clock::now() - t0 < std::chrono::seconds(10))
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            if (r.feed_full && feed_wait.should_wait(r.feed_full() != 0, r.feed_hold ? r.feed_hold() : 0)) {
                const auto t0 = clock::now();
                auto moved = t0;
                unsigned hold = r.feed_hold ? r.feed_hold() : 0;
                const auto limit = std::chrono::nanoseconds(b3native::FeedWait::kLimitNs);
                while (r.feed_full() && !r.quit_requested() && !b3native::stop_signal::pending() && clock::now() - moved < limit) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(2));
                    if (const unsigned h = r.feed_hold ? r.feed_hold() : hold; h != hold) { hold = h; moved = clock::now(); }
                }
                if (r.feed_full() && clock::now() - moved >= limit) {
                    feed_wait.ran_out(hold);
                    std::fprintf(stderr, "native_play: VBlank %llu: the renderer's shot hold has not moved for %lld s: the game goes on (the feed drops its oldest ticks)\n",
                                 static_cast<unsigned long long>(v), static_cast<long long>(b3native::FeedWait::kLimitNs / 1000000000));
                }
                const double ms = std::chrono::duration<double, std::milli>(clock::now() - t0).count();
                ++feed_waits;
                feed_wait_ms += ms;
                if (feed_waits <= 5)
                    std::printf("native_play: VBlank %llu: %.0f ms waiting for the renderer's shot (its feed held the ticks it needs)%s\n",
                                static_cast<unsigned long long>(v), ms, feed_waits == 5 ? " (the next ones only counted)" : "");
            }
            // loadlag1 (fast_load.h scene_hold_ms): the load is over but the renderer may still be building the race's
            // scene (its route came ~0.2-0.4 s before this VBlank, the build takes longer): the game waits here, before
            // its first race VBlank, so that the race is not heard under the loading screen. Wall time only (as the
            // pacer's own sleep): the same VBlanks with the same state; the load's sound is muted until this VBlank.
            if (fl.ended && !loading && span_is_load && r.scene_wait) {
                const double spent = std::chrono::duration<double>(clock::now() - load_wall_from).count();
                const int cap = b3native::scene_hold_ms(double(v - load_from) / hz, spent);
                b3loadtrace::mark("scene wait begins (cap %d ms)", cap);
                const int waited = r.scene_wait(cap);
                b3loadtrace::mark("scene wait ends after %d ms", waited);
                // scenewait: past the cap only while the renderer was still building the route or loading the race's
                // vehicles (src/b3replay/fastforward.h scene_wait_more: up to 10 s)
                std::printf("native_play: VBlank %llu: fast loading: %d ms waiting for the renderer's race scene (at most %d ms%s)\n",
                            static_cast<unsigned long long>(v), waited, cap,
                            waited > cap + 50 ? "; waited on: its route or the vehicles were still being prepared" : "");
                std::fflush(stdout);
            }
            // ownertests (tools/release/owner_tests): with --pace-from, the unpaced stretch before it (a scripted front end,
            // several times real time) is shown and heard as a fast load is: the newest frame, the sound muted (and not
            // counted as dry), the ticks unstamped; the paced race after it starts as after any fast load. Without
            // --pace-from the block below is the one that runs, as before
            if (pace_from) {
                const bool want = fl.fast || (pace && unpaced_at(v));
                if (want != prepace_ff) {
                    prepace_ff = want;
                    b3gv_native::set_unstamped(want);
                    if (r.fast_forward) r.fast_forward(want ? 1 : 0);
                    sink.set_muted(want);
                    b3native::CustomSoundtrack::set_held(want);   // gh30: the custom song waits while muted
                    if (r.audio_quiet) r.audio_quiet(want ? 1 : 0);
                    g_audio_quiet_state = want;
                }
            } else if (fl.began || fl.ended) {
                b3gv_native::set_unstamped(fl.fast);   // the load's ticks carry no latch stamp
                if (r.fast_forward) r.fast_forward(fl.fast ? 1 : 0);   // the display: the newest frame
                sink.set_muted(fl.fast);          // its sound muted (a 1-VBlank fade each way)
                b3native::CustomSoundtrack::set_held(fl.fast);   // gh30: the custom song waits while muted
                // loadaudio: the output's dry run from here to the span's end (the scene wait above included) is this
                // silence, not the game late (the device's count; the sound is the same)
                if (r.audio_quiet) r.audio_quiet(fl.fast ? 1 : 0);
                g_audio_quiet_state = fl.fast;
            }
            // play1's pacing (fast_load.h Pacer): this VBlank waits for its wall-clock time; fastload1: not while loading,
            // and the first VBlank after a load re-anchors (no catch-up). --pace-from: unpaced before N.
            // onlinelag (live test 2026-12-13): in online play, each VBlank's work on the game thread (from the end of the
            // last pacer wait to this one) and the port's online service within it, p50 / p99 / max every 600 VBlanks
            {
                static std::vector<double> work_ms, service_ms;
                static std::uint64_t polls_at = 0, per_vblank[4] = {}, tpf_seen[4] = {}, elapsed_calls = 0, net_flag = 0;
                static double backlog_max = -1e30, backlog_sum = 0;
                static std::uint64_t backlog_n = 0;
                std::int64_t& woke_ns = g_vb_woke_ns;
                const std::int64_t t = ns_of(clock::now());
                const double svc = double(b3native::platform::online_service_ns_take()) * 1e-6;
                const std::uint64_t polls = b3gv_native::poll_count(), this_vb = polls - polls_at;
                polls_at = polls;
                {   // framecount (B3_LOG_FRAMECOUNT=1, a check's log): muFrameCount through the game's half-rate stretches
                    static const bool fc_log = [] { const char* e = std::getenv("B3_LOG_FRAMECOUNT"); return e && *e == '1'; }();
                    if (fc_log) {
                        static int last_tpf = -1, last_crash = -1;
                        static std::uint16_t last_count = 0;
                        const int tpf = b3host::load<std::int32_t>(0x0051BAC4u), crash = b3host::load<std::uint8_t>(0x0064D3B0u + 0x18EAu);
                        const std::uint16_t count = b3host::load<std::uint16_t>(0x004E2A14u);
                        if (tpf != last_tpf || crash != last_crash || v % 60 == 0)
                            std::printf("FRAMECOUNT v%llu count %u (+%u since the last line) tpf %d crash %d half %u frames this VBlank %llu\n",
                                        static_cast<unsigned long long>(v), unsigned(count), unsigned(static_cast<std::uint16_t>(count - last_count)), tpf,
                                        crash, unsigned(b3host::load<std::uint8_t>(0x0051BAA6u)), static_cast<unsigned long long>(this_vb));
                        if (tpf != last_tpf || crash != last_crash || v % 60 == 0) last_count = count;
                        last_tpf = tpf;
                        last_crash = crash;
                    }
                }
                if (online_play && pace && woke_ns && !fl.fast) {
                    work_ms.push_back(double(t - woke_ns) * 1e-6);
                    service_ms.push_back(svc);
                    ++per_vblank[std::min<std::uint64_t>(this_vb, 3)];   // (game frames this VBlank: 0, 1, 2, 3+)
                    const std::int32_t tpf = b3host::load<std::int32_t>(0x0051BAC4u);   // (CB3Game +0x2DA84: ticks per frame)
                    ++tpf_seen[std::clamp(tpf, 0, 3)];
                    // the game's frame-rate manager [C CB3Game +0x2DA10 = 0x0051BA50, func_00376570: +0x10 time summed (COP0),
                    // +0x18 slack, +0x20 period, +0x2C ticks summed, +0x30 the net catch-up's extra tick (func_0023E3E0)]
                    const std::int64_t f10 = b3host::load<std::int64_t>(0x0051BA60u), f20 = b3host::load<std::int64_t>(0x0051BA70u);
                    const std::int32_t f2c = b3host::load<std::int32_t>(0x0051BA7Cu);
                    if (f20 > 0) {
                        const double bl = double(f10 - f20 * std::int64_t(f2c)) / double(f20);   // (in frame periods)
                        backlog_max = std::max(backlog_max, bl);
                        backlog_sum += bl;
                        ++backlog_n;
                    }
                    net_flag += b3host::load<std::int32_t>(0x0051BA80u) > 0;
                }
                elapsed_calls += b3native::platform::online_elapsed_calls_take();
                // rcar (netcode plan step 2): each race car's jump from smooth motion a tick (the second difference of its
                // position, cm): the pose the game shows (CB3RaceCar +0x30) and its physics body's (+0x2430 -> +0x204 ->
                // +0x30); the remote cars' snaps show here, the local car is the reference. Race cars 0x0064D3B0, 0x27D0
                // each, their count 0x0064D37C; a car's vtable tells the local car from a network one.
                static constexpr int kRc = 6;
                static double rc_prev[kRc][2][3][3] = {};   // [car][shown, sim][t-1, t-2][xyz] (t-1 at [0])
                static int rc_have[kRc] = {};
                static std::vector<float> rc_jump[kRc][2];
                static std::uint32_t rc_vt[kRc] = {};
                if (g_contact_diag && this_vb >= 1) g_contact_diag->tick();   // carcontact
                if (online_play && this_vb >= 1) {
                    // (the local player's race car first, then the remote cars as their updates name them)
                    std::vector<b3host::gaddr> list{0x0064D3B0u};
                    if (g_online_race) for (b3host::gaddr rc : g_online_race->remote_cars()) if (list.size() < std::size_t(kRc)) list.push_back(rc);
                    for (int c = 0; c < int(list.size()); ++c) {
                        const b3host::gaddr car = list[std::size_t(c)];
                        rc_vt[c] = car;
                        for (int k = 0; k < 1; ++k) {
                            const b3host::gaddr at = car + 0x30u;
                            const double p[3] = {b3host::load<float>(at), b3host::load<float>(at + 4), b3host::load<float>(at + 8)};
                            if (rc_have[c] >= 2) {
                                double d2 = 0;
                                for (int i = 0; i < 3; ++i) { const double a = p[i] - 2 * rc_prev[c][k][0][i] + rc_prev[c][k][1][i]; d2 += a * a; }
                                if (rc_jump[c][k].size() < 4096) rc_jump[c][k].push_back(float(std::sqrt(d2) * 100.0));
                            }
                            for (int i = 0; i < 3; ++i) { rc_prev[c][k][1][i] = rc_prev[c][k][0][i]; rc_prev[c][k][0][i] = p[i]; }
                        }
                        if (rc_have[c] < 2) ++rc_have[c];
                        if (c > 0) {   // remotecar (step 5): the same car as the renderer draws it (include/b3live/remote_smooth.h), tick by tick
                            static b3live::RemoteSmooth rs;
                            static b3live::Pose34 prev_pose[kRc];
                            static double drawn[kRc][2][3] = {};
                            static int drawn_have[kRc] = {};
                            b3live::Pose34 m;
                            for (int i = 0; i < 4; ++i)
                                for (int j = 0; j < 3; ++j) m.r[i][j] = b3host::load<float>(car + 0x10u * std::uint32_t(i) + 4u * std::uint32_t(j));
                            // (each sample a tick: its own count, not the VBlank's -- a VBlank without a game frame is not
                            // sampled, and a skipped index would start the car again; the kink at the tick before taken:
                            // that tick drawn now; extrapcap: the record's crash flag)
                            static std::uint64_t rs_tick[kRc] = {};
                            rs.tick(car, ++rs_tick[c], m, b3host::load<std::uint8_t>(car + 0x1A14u) ? 1 : 0,
                                    b3host::load<std::uint8_t>(car + 0x1A90u) ? 1 : 0);   // (remotediag: the game simulates it)
                            g_rs_counts = rs.counts();
                            b3live::Pose34 sh = prev_pose[c];
                            b3live::Pose34 out;
                            const bool shown_now = rs.shown(car, 0.0, out);
                            if (g_contact_diag && g_contact_diag->watching(car)) {   // carcontact: the other car as the game has it and as drawn
                                double dp[4][3];
                                for (int i = 0; i < 4; ++i)
                                    for (int j = 0; j < 3; ++j) dp[i][j] = double(out.r[i][j]);
                                g_contact_diag->watch_log(car, dp, shown_now);
                            }
                            if (shown_now) {
                                sh = out;
                                // remotediag: our drawn up vector against the game's (the "front wheelie" if ours)
                                double dot = 0, la = 0, lb = 0;
                                const b3live::Pose34& g = prev_pose[c];   // (shown(.., 0) is the tick before: the game's pose then)
                                for (int i = 0; i < 3; ++i) { dot += out.r[1][i] * g.r[1][i]; la += out.r[1][i] * out.r[1][i]; lb += g.r[1][i] * g.r[1][i]; }
                                if (la > 1e-9 && lb > 1e-9) {
                                    const double deg = std::acos(std::clamp(dot / std::sqrt(la * lb), -1.0, 1.0)) * 57.29578;
                                    if (g_drawn_orient.size() < 8192) g_drawn_orient.push_back(float(deg));
                                    if (deg > g_drawn_orient_worst) { g_drawn_orient_worst = deg; g_drawn_orient_worst_vb = v; }
                                }
                            }
                            {   // remotediag: a pass-through -- our car within 3 m of the remote car's simulated position, no slam
                                static bool in = false;
                                static std::uint64_t from = 0;
                                static double closest = 1e9, drawn_off = 0;
                                static int phys = 0, crash = 0, ghost = -1, hidden = -1, since_rec = -1;
                                double d2 = 0, o2 = 0;
                                for (int i = 0; i < 3; ++i) {
                                    const double d = double(b3host::load<float>(car + 0x30u + 4u * std::uint32_t(i))) - double(b3host::load<float>(0x0064D3B0u + 0x30u + 4u * std::uint32_t(i)));
                                    d2 += d * d;
                                    const double o = sh.r[3][i] - prev_pose[c].r[3][i];   // (both the tick before)
                                    o2 += o * o;
                                }
                                const double dist = std::sqrt(d2);
                                if (b3host::load<std::uint8_t>(car + 0x1A90u) && g_near_off_cm.size() < 8192)   // (remotediag: simulated)
                                    g_near_off_cm.push_back(float(std::sqrt(o2) * 100.0));
                                if (dist < 3.0) {
                                    if (!in) { in = true; from = v; closest = 1e9; }
                                    if (dist < closest) {
                                        closest = dist;
                                        drawn_off = std::sqrt(o2);
                                        phys = b3host::load<std::uint8_t>(car + 0x1A90u);
                                        crash = b3host::load<std::uint8_t>(car + 0x1A14u);
                                        // WeWantToDoPhysics' other conditions: the network player object (car +0x1A88): +0x4EFC
                                        // the no-records ghost, +0x4EF4 the last record's frame; its physics (+0x6E0) +0x1554 hidden
                                        const b3host::gaddr pl = b3host::load<std::uint32_t>(car + 0x1A88u) & 0x01FFFFFFu;
                                        ghost = pl ? int(b3host::load<std::uint8_t>(pl + 0x4EFCu)) : -1;
                                        const b3host::gaddr ph = pl ? b3host::load<std::uint32_t>(pl + 0x6E0u) & 0x01FFFFFFu : 0;
                                        hidden = ph ? int(b3host::load<std::uint8_t>(ph + 0x1554u)) : -1;
                                        if (pl) {
                                            std::uint16_t now = b3host::load<std::uint16_t>(0x004E2A14u);
                                            if (now == 0xFFFF) now = 0;
                                            since_rec = int(static_cast<std::uint16_t>(now - b3host::load<std::uint16_t>(pl + 0x4EF4u)));
                                        }
                                    }
                                } else if (in) {
                                    in = false;
                                    const std::uint64_t slam = g_online_race ? g_online_race->last_slam_vblank() : 0;
                                    if (!(slam + 5 >= from && slam <= v + 5))
                                        std::fprintf(stderr, "[online-race] pass-through: VBlank %llu-%llu, our car %.1f m from the remote car's simulated position, no slam; "
                                                     "its physics %s, its record %s, our drawn car %.2f m from the game's; no-records ghost %d, hidden %d, "
                                                     "frames since its last record %d\n", static_cast<unsigned long long>(from),
                                                     static_cast<unsigned long long>(v), closest, phys ? "on" : "OFF", crash ? "crashing" : "not crashing", drawn_off,
                                                     ghost, hidden, since_rec);
                                }
                            }
                            if (drawn_have[c] >= 2) {
                                double d2 = 0;
                                for (int i = 0; i < 3; ++i) { const double a = sh.r[3][i] - 2 * drawn[c][0][i] + drawn[c][1][i]; d2 += a * a; }
                                if (rc_jump[c][1].size() < 4096) rc_jump[c][1].push_back(float(std::sqrt(d2) * 100.0));
                                if (b3host::load<std::uint8_t>(car + 0x1A90u) && g_near_jump_cm.size() < 8192)   // (remotediag: simulated)
                                    g_near_jump_cm.push_back(float(std::sqrt(d2) * 100.0));
                            }
                            for (int i = 0; i < 3; ++i) { drawn[c][1][i] = drawn[c][0][i]; drawn[c][0][i] = sh.r[3][i]; }
                            if (drawn_have[c] < 2) ++drawn_have[c];
                            prev_pose[c] = m;
                        }
                    }
                }
                if (online_play && work_ms.size() >= 600) {
                    std::string t;
                    for (int c = 0; c < kRc; ++c) {
                        if (rc_jump[c][0].empty()) continue;
                        char b[200];
                        const auto q = [](std::vector<float> x, double f) { std::sort(x.begin(), x.end()); return x[std::min(x.size() - 1, std::size_t(double(x.size()) * f))]; };
                        std::snprintf(b, sizeof b, " %s %08X %.1f/%.1f/%.1f", c == 0 ? "own" : "remote", rc_vt[c], q(rc_jump[c][0], 0.5), q(rc_jump[c][0], 0.95),
                                      double(*std::max_element(rc_jump[c][0].begin(), rc_jump[c][0].end())));
                        t += b;
                        if (c > 0 && !rc_jump[c][1].empty()) {   // remotecar (step 5): as drawn
                            std::snprintf(b, sizeof b, " (drawn %.1f/%.1f/%.1f)", q(rc_jump[c][1], 0.5), q(rc_jump[c][1], 0.95),
                                          double(*std::max_element(rc_jump[c][1].begin(), rc_jump[c][1].end())));
                            t += b;
                        }
                        t += ";";
                        rc_jump[c][0].clear();
                        rc_jump[c][1].clear();
                    }
                    if (g_online_race) {   // remotecar (step 2): per received update, the correction the game blends in, its age, the gap
                        b3native::OnlineRace::UpdateStats u = g_online_race->take_update_stats();
                        if (!u.correction_cm.empty()) {
                            const auto q3 = [](std::vector<float> x) {
                                std::sort(x.begin(), x.end());
                                char s[64];
                                std::snprintf(s, sizeof s, "%.1f/%.1f/%.1f", x[x.size() / 2], x[std::min(x.size() - 1, x.size() * 95 / 100)], x.back());
                                return std::string(s);
                            };
                            const std::size_t over = std::size_t(std::count_if(u.age_frames.begin(), u.age_frames.end(), [](float f) { return f > 8.0f; }));
                            char b[320];
                            std::snprintf(b, sizeof b, " updates %zu: correction cm p50/p95/max %s; age frames %s (%zu past the game's 8-frame extrapolation); "
                                          "gap VBlanks %s", u.correction_cm.size(), q3(u.correction_cm).c_str(), q3(u.age_frames).c_str(), over,
                                          u.gap_vb.empty() ? "-" : q3(u.gap_vb).c_str());
                            t += b;
                            // extrapcap: against the sender's own position at the same frame; the cap's catch-up
                            std::snprintf(b, sizeof b, "; vs the sender's truth cm p50/p95/max near %s (%zu), far %s (%zu); caught up past 8: %llu frames (cap %d, %llu records past it); "
                                          "record events +0x17 / takedown / bonus %llu/%llu/%llu",
                                          u.truth_near_cm.empty() ? "-" : q3(u.truth_near_cm).c_str(), u.truth_near_cm.size(),
                                          u.truth_cm.empty() ? "-" : q3(u.truth_cm).c_str(), u.truth_cm.size(),
                                          static_cast<unsigned long long>(u.caught_up), b3native::OnlineRace::extrap_cap(),
                                          static_cast<unsigned long long>(u.past_cap), static_cast<unsigned long long>(u.events[0]),
                                          static_cast<unsigned long long>(u.events[1]), static_cast<unsigned long long>(u.events[2]));
                            t += b;
                            std::snprintf(b, sizeof b, "; near split cm p50/p95/max straight %s (%zu), bend %s (%zu), contact %s (%zu)",
                                          u.truth_straight_cm.empty() ? "-" : q3(u.truth_straight_cm).c_str(), u.truth_straight_cm.size(),
                                          u.truth_bend_cm.empty() ? "-" : q3(u.truth_bend_cm).c_str(), u.truth_bend_cm.size(),
                                          u.truth_contact_cm.empty() ? "-" : q3(u.truth_contact_cm).c_str(), u.truth_contact_cm.size());
                            t += b;
                            {   // remotediag: the orientation errors (the up vectors' angle): the game's against the record's, ours against the game's
                                char o[320];
                                std::snprintf(o, sizeof o, "; up-vector deg p50/p95/max: game vs record %s (physics on %s), drawn vs game %s (worst %.1f at VBlank %llu)",
                                              u.orient_deg.empty() ? "-" : q3(u.orient_deg).c_str(), u.orient_on_deg.empty() ? "-" : q3(u.orient_on_deg).c_str(),
                                              g_drawn_orient.empty() ? "-" : q3(g_drawn_orient).c_str(), g_drawn_orient_worst,
                                              static_cast<unsigned long long>(g_drawn_orient_worst_vb));
                                t += o;
                                std::snprintf(o, sizeof o, "; simulated (physics on): drawn vs game cm p50/p95/max %s, drawn jump a tick cm %s",
                                              g_near_off_cm.empty() ? "-" : q3(g_near_off_cm).c_str(), g_near_jump_cm.empty() ? "-" : q3(g_near_jump_cm).c_str());
                                t += o;
                                g_near_off_cm.clear();
                                g_near_jump_cm.clear();
                                g_drawn_orient.clear();
                                g_drawn_orient_worst = 0;
                            }
                            std::snprintf(b, sizeof b, "; drawn: %llu stall glides (largest %.1f m), %llu respawn cuts so far",   // extrapcap
                                          static_cast<unsigned long long>(g_rs_counts.glides), g_rs_counts.glide_max_m,
                                          static_cast<unsigned long long>(g_rs_counts.cuts));
                            t += b;
                        }
                    }
                    {   // remotecar (step 4): the game's datagrams a second each way (count, bytes) over this window
                        std::uint64_t rn = 0, rb = 0, sn = 0, sb = 0;
                        b3native::platform::online_udp_take(false, &rn, &rb);
                        b3native::platform::online_udp_take(true, &sn, &sb);
                        const double secs = double(work_ms.size()) / 59.94;
                        char b[200];
                        std::snprintf(b, sizeof b, "; game datagrams a second sent %.1f (%.0f B/s), received %.1f (%.0f B/s)", double(sn) / secs,
                                      double(sb) / secs, double(rn) / secs, double(rb) / secs);
                        if (!t.empty()) t += b;
                    }
                    if (!t.empty()) std::printf("native_play: VBlank %llu: online: race cars' jump from smooth motion a tick, cm p50/p95/max:%s\n",
                                                static_cast<unsigned long long>(v), t.c_str());
                }
                if (work_ms.size() >= 600) {
                    const auto pct = [](std::vector<double> x, double q) { std::sort(x.begin(), x.end()); return x[std::min(x.size() - 1, std::size_t(double(x.size()) * q))]; };
                    std::printf("native_play: VBlank %llu: online: the game thread's work a VBlank ms p50/p99/max %.2f/%.2f/%.2f, of it the online "
                                "service %.2f/%.2f/%.2f; game frames a VBlank 0/1/2/3+: %llu/%llu/%llu/%llu; ticks per frame 0/1/2/3+: %llu/%llu/%llu/%llu\n",
                                static_cast<unsigned long long>(v), pct(work_ms, 0.5), pct(work_ms, 0.99),
                                *std::max_element(work_ms.begin(), work_ms.end()), pct(service_ms, 0.5), pct(service_ms, 0.99),
                                *std::max_element(service_ms.begin(), service_ms.end()),
                                static_cast<unsigned long long>(per_vblank[0]), static_cast<unsigned long long>(per_vblank[1]),
                                static_cast<unsigned long long>(per_vblank[2]), static_cast<unsigned long long>(per_vblank[3]),
                                static_cast<unsigned long long>(tpf_seen[0]), static_cast<unsigned long long>(tpf_seen[1]),
                                static_cast<unsigned long long>(tpf_seen[2]), static_cast<unsigned long long>(tpf_seen[3]));
                    std::printf("native_play: VBlank %llu: online: the game's frame clock: backlog (periods) mean %.2f max %.2f; net catch-up flag seen %llu; "
                                "RpcElapsed calls %llu; link round trip ms (smoothed/lowest) %s\n", static_cast<unsigned long long>(v),
                                backlog_n ? backlog_sum / double(backlog_n) : 0.0, backlog_n ? backlog_max : 0.0, static_cast<unsigned long long>(net_flag),
                                static_cast<unsigned long long>(elapsed_calls), b3native::platform::online_ping_text().c_str());
                    backlog_max = -1e30; backlog_sum = 0; backlog_n = 0; net_flag = 0; elapsed_calls = 0;
                    for (auto& c : per_vblank) c = 0;
                    for (auto& c : tpf_seen) c = 0;
                    std::fflush(stdout);
                    work_ms.clear();
                    service_ms.clear();
                }
                woke_ns = 0;   // (set after this VBlank's wait, below)
            }
            if (pace) {
                if (perf) perf_pace_from = ns_of(clock::now());
                const std::int64_t due_ns = pacer.vblank(ns_of(clock::now()), unpaced_at(v), pace_from && pacer.paced == 0, fl);
                if (due_ns != b3native::Pacer::kNow) {
                    b3native::sampler::idle(true);   // slowcpu: the wait is not the game's work
                    struct IdleEnd { ~IdleEnd() { b3native::sampler::idle(false); } } idle_end;
                    const auto due = clock::time_point(std::chrono::duration_cast<clock::duration>(std::chrono::nanoseconds(due_ns)));
                    // mac5 (Windows 2026-11-09: the car shook back and forth in a race): Windows' sleeps end on its
                    // timer ticks, so the VBlanks came in bursts and the renderer's prediction from their times overshot
                    // and pulled back; then sleep to ~2 ms before and yield to the exact time. audit25 (architecture audit
                    // §2.5): a high-resolution waitable timer to 0.5 ms before, the yield only that (b3port/precise_wait.h:
                    // the old wait's sleep_until woke up to ~9 ms late at its p99 on a test PC and spun ~2 ms a VBlank)
                    pace_wait.until(due);
                }
                g_vb_woke_ns = ns_of(clock::now());   // onlinelag: this VBlank's work starts here
                // slowcpu: behind real time (a slow CPU's race) -> the renderer draws no faster than the game meanwhile
                if (!fl.fast && !unpaced_at(v) && behind.step(v, pacer.behind, pacer.resyncs)) {
                    if (r.game_behind) r.game_behind(behind.behind ? 1 : 0);
                    if (behind.behind) {
                        behind_since = clock::now();
                        if (++behind_times <= 5)
                            std::printf("native_play: VBlank %llu: the game is behind real time (%.0f ms late): the renderer holds to 60 "
                                        "frames a second until it keeps up for %s%s\n",
                                        static_cast<unsigned long long>(v), double(pacer.behind) * 1e-6,
                                        behind.hold() == b3native::BehindWatch::kForever ? "the rest of the race"
                                        : behind.hold() == 180 ? "3 s" : behind.hold() == 600 ? "10 s" : "30 s",
                                        behind_times == 5 ? " (not logged again)" : "");
                    } else {
                        behind_s += std::chrono::duration<double>(clock::now() - behind_since).count();
                        if (behind_times <= 5)
                            std::printf("native_play: VBlank %llu: the game keeps up again: the renderer's frame limit as set\n",
                                        static_cast<unsigned long long>(v));
                    }
                    std::fflush(stdout);
                }
            }
            // stutter (checks only): $B3NATIVE_STALL=<VBlank>:<ms>[,...]: the game thread stops that long at that VBlank,
            // after its pacing wait (a hitch: the display clock's margin must not keep it)
            while (next_stall < stall_inject.size() && stall_inject[next_stall].first <= v) {
                if (stall_inject[next_stall].first == v) {
                    std::printf("native_play: VBlank %llu: B3NATIVE_STALL: the game thread stops %d ms\n", static_cast<unsigned long long>(v),
                                stall_inject[next_stall].second);
                    std::this_thread::sleep_for(std::chrono::milliseconds(stall_inject[next_stall].second));
                }
                ++next_stall;
            }
            // stalldrop (online_race.h frames_dropped): a resync's or a hold's dropped time, in frames, to the race's network base
            if (pacer.dropped_stall_ns > 0 || pacer.dropped_hold_ns > 0) {
                const auto frames = [&](std::int64_t ns) { return int((ns + pacer.period / 2) / pacer.period); };
                if (g_online_race) {
                    if (pacer.dropped_stall_ns > 0) g_online_race->frames_dropped(frames(pacer.dropped_stall_ns), "a stall", v);
                    if (pacer.dropped_hold_ns > 0) g_online_race->frames_dropped(frames(pacer.dropped_hold_ns), "a hold", v);
                }
                pacer.dropped_stall_ns = pacer.dropped_hold_ns = 0;
            }
            // unlockall: UNLOCK EVERYTHING as the settings (or a replay's header) have it, each 30 VBlanks
            if (v % 30 == 0)
                g_unlock_all.set_wanted(replay_unlock_all >= 0 ? replay_unlock_all == 1 : r.unlock_everything && r.unlock_everything() != 0);
            // chooserivals: the profile's unlocked cars (CB3Profile::IsCarUnlocked 0x13A660 reads D_0051BFA0[the car's index in
            // the hard-coded vehicle list D_004CCF80, func_003EB060]: one byte a car, 67) to the RIVAL rows, when they change;
            // none while no profile is loaded (D_0051BF9C)
            if (r.rival_unlocked && v % 60 == 0) {
                static std::array<std::uint8_t, 67> last{};
                static bool sent = false;
                std::array<std::uint8_t, 67> now{};
                const bool profile = (b3host::load<std::uint32_t>(0x0051BF9Cu) & 0x01FFFFFFu) != 0;
                // TEST ONLY (B3NATIVE_TEST_LOCK_CARS=<index>,...: the chooserivals check without a card of a new profile):
                // those cars' bytes in the profile's unlock table cleared, as a profile that has not unlocked them has them --
                // so the game's own IsCarUnlocked (the pick) and the rows' list both see them locked
                static const std::vector<int> test_locked = [] {
                    std::vector<int> v;
                    if (const char* e = std::getenv("B3NATIVE_TEST_LOCK_CARS"))
                        for (const char* q = e; *q;) { char* end = nullptr; const long x = std::strtol(q, &end, 10); if (end == q) break; if (x >= 0 && x < 67) v.push_back(int(x)); q = *end ? end + 1 : end; }
                    return v;
                }();
                if (profile) for (const int i : test_locked) b3host::store<std::uint8_t>(0x0051BFA0u + std::uint32_t(i), 0);
                if (profile)
                    for (int i = 0; i < 67; ++i) now[std::size_t(i)] = b3host::load<std::uint8_t>(0x0051BFA0u + std::uint32_t(i)) ? 1 : 0;
                if (profile && (!sent || now != last)) {
                    r.rival_unlocked(now.data(), 67);
                    std::string un;
                    int count = 0;
                    for (int i = 0; i < 67; ++i) if (now[std::size_t(i)]) { ++count; un += (un.empty() ? "" : " ") + std::to_string(i); }
                    std::printf("native_play: VBlank %llu: the RIVAL rows' cars: %d of 67 unlocked (%s)\n", static_cast<unsigned long long>(v), count, un.c_str());
                    last = now;
                    sent = true;
                }
            }
            // stutter: the polls' latch stamps: this VBlank's place on the schedule (0 unpaced: the poll's own time),
            // marked when it started late
            b3gv_native::set_vblank_stamp(pace && pacer.on ? std::uint64_t(pacer.stamp_ns()) : 0, pace && pacer.on && pacer.late());
            // stutter: a stall (the game thread more than 2 VBlanks behind the schedule: the game, its sound and the
            // display all wait): one line for each run of late VBlanks, when it has caught up (at most 20; the rest
            // counted), and each time the sound ran dry, with the VBlank (the run log lines up the two)
            if (pace && pacer.on) {
                const double behind_ms = double(pacer.behind) * 1e-6;
                if (!stall_run && behind_ms > 2.0 * double(pacer.period) * 1e-6) { stall_run = true; stall_from = v; stall_len = 0; stall_run_ms = 0; }
                if (stall_run && pacer.late()) {
                    ++stall_len;
                    stall_run_ms = std::max(stall_run_ms, behind_ms);
                } else if (stall_run) {
                    stall_run = false;
                    ++stall_count;
                    stall_max_ms = std::max(stall_max_ms, stall_run_ms);
                    if (stall_count <= 20)
                        std::printf("native_play: VBlank %llu: a stall: the game thread fell %.1f ms behind its schedule, %s after %llu VBlanks%s\n",
                                    static_cast<unsigned long long>(stall_from), stall_run_ms, stall_run_ms > 250.0 ? "re-anchored" : "caught up",
                                    static_cast<unsigned long long>(stall_len), stall_count == 20 ? " (the next ones only counted)" : "");
                }
            }
            if (r.audio_late) {
                const unsigned long long u = r.audio_late();
                if (u > audio_late_seen) {
                    if (audio_late_seen < 20)
                        // (loadaudio: the game late only; a fast load's silence is not counted, b3r_audio_quiet)
                        std::printf("native_play: VBlank %llu: the sound ran dry (#%llu: the game's sound late; the device played silence until the queue refilled)\n",
                                    static_cast<unsigned long long>(v), u);
                    audio_late_seen = u;
                }
            }
            if (perf) {
                const std::int64_t t = ns_of(clock::now());
                if (pace) r.perf_add(1, std::uint64_t(t - perf_pace_from));
                perf_prev_out = t;
            }
            while (next_key < script.size() && due(script[next_key].vblank, mo::Unit::kVblank) <= v) {
                if (script[next_key].down) b3loadtrace::mark("key %d down at VBlank %llu", script[next_key].scancode, static_cast<unsigned long long>(v));
                r.pad_key(script[next_key].scancode, script[next_key].down);
                ++next_key;
            }
            {   // (checks, --strict: B3NATIVE_ARENA_CHECK=1 -- every VBlank, every byte of the mod arena outside the port's
                //  regions and the mods' allocations must still read zero: the game never writes there [2026-12-17:
                //  card words' 0xC5800 proven free]; the first byte found written said once, the summary at the end)
                static const bool arena_check = std::getenv("B3NATIVE_ARENA_CHECK") != nullptr;
                static std::vector<std::pair<b3host::gaddr, b3host::gaddr>> gaps;
                static bool said = false;
                if (arena_check && gaps.empty()) {
                    std::vector<std::pair<b3host::gaddr, b3host::gaddr>> used;
                    for (const auto& r : b3native::GuestArena::kPort) used.push_back({r.address, r.address + r.size});
                    for (const auto& r : b3native::GuestArena::kPortTop) used.push_back({r.address, r.address + r.size});
                    for (const auto& a : b3native::guest_arena().allocations()) used.push_back({a.address, a.address + a.size});
                    std::sort(used.begin(), used.end());
                    b3host::gaddr at = b3native::GuestArena::kBase;
                    for (const auto& u : used) { if (u.first > at) gaps.push_back({at, u.first}); at = std::max(at, u.second); }
                    if (at < b3native::GuestArena::kEnd) gaps.push_back({at, b3native::GuestArena::kEnd});
                    std::uint32_t n = 0;
                    for (const auto& g : gaps) n += g.second - g.first;
                    std::printf("native_play: arena check: %zu free gaps, %u bytes, watched every VBlank\n", gaps.size(), n);
                }
                if (arena_check && !said)
                    for (const auto& g : gaps)
                        for (b3host::gaddr x = g.first; x < g.second && !said; x += 4)
                            if (b3host::load<std::uint32_t>(x) != 0) {
                                said = true;
                                std::printf("native_play: VBlank %llu: arena check: FAIL the free arena written at %08X (%08X)\n", static_cast<unsigned long long>(v), x, b3host::load<std::uint32_t>(x));
                            }
                if (arena_check && !said && v % 6000 == 0)
                    std::printf("native_play: VBlank %llu: arena check: the free arena still zero\n", static_cast<unsigned long long>(v));
            }
            g_event_now = v;
            g_event_keys.frame(v, [&](int key, bool down) {   // (checks: B3NATIVE_KEYS_ON's presses, due)
                if (key < 0) {   // (a typed character: the keyboard's text path, as --text types it)
                    const char t[2] = {static_cast<char>(-key), 0};
                    if (down && r.pad_text) r.pad_text(t);
                    return;
                }
                r.pad_key(key, down);
            });
            {   // online: the ONLINE pages' frame (the player's own input seen)
                if (g_online_ui) g_online_ui->frame(g_pad_input);
                if (g_online_box_guard && g_online_ui) g_online_box_guard->vblank();   // repl-box: the guard's watch
                b3native::platform::online_vblank();   // (racestart: the link and the lobby served in a race and a load too)
                {   // racestart (checks only: --strict): B3NATIVE_TEST_STALL=<VBlank>,<ms>: the game thread stops that long once, at
                    // that VBlank (a copy slower to load its race than the other, as a slower computer is)
                    static const std::pair<std::uint64_t, unsigned> stall = [] {
                        std::pair<std::uint64_t, unsigned> s{0, 0};
                        if (const char* e = std::getenv("B3NATIVE_TEST_STALL"); e && *e) {
                            s.first = std::strtoull(e, nullptr, 10);
                            if (const char* c = std::strchr(e, ',')) s.second = static_cast<unsigned>(std::strtoul(c + 1, nullptr, 10));
                        }
                        return s;
                    }();
                    if (stall.second && v == stall.first) {
                        std::printf("native_play: VBlank %llu: stalled %u ms (B3NATIVE_TEST_STALL)\n", static_cast<unsigned long long>(v), stall.second);
                        std::fflush(stdout);
                        std::this_thread::sleep_for(std::chrono::milliseconds(stall.second));
                    }
                }
            }
            for (; next_key2 < script2.size() && due(script2[next_key2].vblank, mo::Unit::kVblank) <= v; ++next_key2)   // fe1
                if (script2[next_key2].scancode > 0 && script2[next_key2].scancode < 512)
                    pad2.key(static_cast<std::uint16_t>(script2[next_key2].scancode), script2[next_key2].down != 0);
            for (; next_mouse < mouse_events.size() && due(mouse_events[next_mouse].vblank, mo::Unit::kVblank) <= v; ++next_mouse) {   // mac5
                const MouseEvent& m = mouse_events[next_mouse];
                if (r.pad_mouse) r.pad_mouse(m.kind, m.x, m.y, m.n);
                std::printf("native_play: VBlank %llu: scripted mouse %s %.3f %.3f %d\n", static_cast<unsigned long long>(v),
                            m.kind == 0 ? "move" : m.kind == 1 ? "down" : m.kind == 2 ? "up" : "wheel", double(m.x), double(m.y), m.n);
            }
            for (; next_text < text_events.size() && due(text_events[next_text].vblank, mo::Unit::kVblank) <= v; ++next_text) {
                if (r.pad_text) r.pad_text(text_events[next_text].text.c_str());
                std::printf("native_play: VBlank %llu: scripted text (%zu characters)\n", static_cast<unsigned long long>(v), text_events[next_text].text.size());
            }
            // mac4: the key map's context: driving while the game reads the player's accelerator, i.e. calls
            // CB3ControllerMapping::GetAccelerator (0x12FA40 [C]: only from CB3PlayerCarPhysics::GetDrivingControls
            // 0x1BD020 and GetCrashingDrivingControls -- not in menus, not while paused), within the last 4 VBlanks
            // (the crash ticks run at 30 Hz). (CB3Game::IsSimulationPaused's bytes were tried first: set from VBlank 84
            // on, the front end included.)
            {
                const std::uint64_t calls = g_accel_calls.load(std::memory_order_relaxed);
                if (calls != accel_seen) { accel_seen = calls; accel_vblank = v; }
                // padskip (pad_context.h): not in the game's replays (they re-run the player's car through the same calls) nor
                // while a film plays: the menus' bindings there (the orbit camera still taken in a replay)
                const b3native::PadContext ctx = b3native::pad_context(accel_seen != 0 && v - accel_vblank < b3native::kAccelRecentVBlanks,
                                                                       b3host::load<std::uint8_t>(b3native::kReplayPlayback) != 0,
                                                                       skip.film_playing());
                const bool driving = ctx == b3native::PadContext::kDriving;
                if (pad_driving) ++drive_vblanks;
                if (driving && !pad_driving) ++drive_starts;   // replay1: the file's notes
                if (ctx != pad_ctx) {
                    pad_ctx = ctx;
                    pad_driving = driving;
                    if (r.pad_context) r.pad_context(int(ctx));
                    std::printf("native_play: VBlank %llu: keys: %s\n", static_cast<unsigned long long>(v), b3native::pad_context_name(ctx));
                    std::fflush(stdout);
                }
            }
            {   // carsel1: the row (live, from the window's page) and the car pages (the game's current page; read only)
                const bool on = r.series_shoulders && r.series_shoulders() != 0;
                const bool up = b3native::series_page_up(b3host::load<std::uint32_t>(b3native::kMenuCurrentPage));
                if (on != series_on) {
                    std::printf("native_play: VBlank %llu: car series on L1 / R1 %s\n", static_cast<unsigned long long>(v), on ? "on" : "off");
                    std::fflush(stdout);
                }
                if (on && up != series_page) {
                    std::printf("native_play: VBlank %llu: car series: %s page %s\n", static_cast<unsigned long long>(v),
                                (b3host::load<std::uint32_t>(b3native::kMenuCurrentPage) & 0x01FFFFFFu) == b3native::kGaragePage ? "garage" : "car select",
                                up ? "up" : "gone");
                    std::fflush(stdout);
                }
                series_on = on;
                series_page = up;
                if (on && up) {   // the carousel's series and car, when they change (the log's proof of a series change)
                    const std::uint32_t now = b3host::load<std::uint32_t>(b3native::kCarouselSeries) << 16 |
                                              (b3host::load<std::uint32_t>(b3native::kCarouselCar) & 0xFFFFu);
                    if (now != series_shown) {
                        series_shown = now;
                        std::printf("native_play: VBlank %llu: car series: series %u car %u\n", static_cast<unsigned long long>(v), now >> 16, now & 0xFFFFu);
                        std::fflush(stdout);
                    }
                } else {
                    series_shown = 0xFFFFFFFFu;
                }
            }
            if (r.effects_volume) {   // weather (§38): the game's EFFECTS volume [C func_0028B380: D_004F5074 x 0.01 to the
                // effects' mix; func_003F2970 / 003F2FE0: the AUDIO page's row 0, 0..100 in steps of 5], read only, to the
                // rain's sound (b3render NativeAudio: the rain in the same mix as the game's sound effects)
                static int effects_sent = -1;
                const int ev = int(b3host::load<std::uint8_t>(0x004F5074u));
                if (ev != effects_sent) {
                    effects_sent = ev;
                    r.effects_volume(std::min(ev, 100));
                }
            }
            {   // todrace (race_time.h): DAY / NIGHT per race on the track pages. Live: the window's presses there; a
                // replay: the recorded choice ("race_time", from the first VBlank it was not Default). The renderer gets
                // the race's value and the label (nothing published before the page or a choice first shows)
                const std::uint32_t page = b3host::load<std::uint32_t>(b3native::kMenuCurrentPage);
                const std::uint32_t state = b3host::load<std::uint32_t>(b3native::kPageState);
                // raceopts: SELECT OPTIONS' TIME OF DAY / WEATHER rows (race_options.h) replace the label and its presses;
                // the main menu puts the page's choices back to the defaults (no choice reaches World Tour or MULTIPLAYER)
                const bool time_row = race_opts && (g_live.on ? g_live.race_time_row || g_live.race_weather_row
                                                              : race_time_row_wanted() || race_weather_row_wanted());
                if (race_opts && (page & 0x01FFFFFFu) == b3native::kRaceTimeMainMenu) race_opts->reset();
                const bool label_way = kRaceTimeThisRelease && !time_row;
                const bool on_page = label_way && b3native::race_time_page(page);   // (1.3.0: held back with night)
                if (on_page != race_page) {
                    race_page = on_page;
                    if (r.race_time_page) r.race_time_page(on_page ? 1 : 0);
                }
                int presses = label_way && r.race_time_presses ? r.race_time_presses() : 0;
                const int choice_before = race_time.choice();
                if (rplay) {
                    presses = 0;
                    race_time.set_choice(g_live.race_time);
                } else if (time_row) {
                    race_time.set_choice(race_opts->choice().time);
                }
                {   // extras: EXPERIMENTAL NIGHT / RAIN IN WORLD TOUR -- a World Tour event's conditions as its loading screen
                    // comes up (the race takes the choice there): Always, or Random. Drawn only. A replay plays the recorded
                    // choice ("race_time", set above), so nothing here runs then.
                    // - A World Tour event: CB3MenuChoices +4 (the top menu, set when it is chosen: 0 World Tour, 1 Single
                    //   Event, 2 Multiplayer) is World Tour's AND the one-player stage record (RequestOnePlayerGameMode
                    //   0x30C2C0 fills it before the load) is World Tour's (+0x1B8 0x0051B928): a stale record alone (a later
                    //   two-player or online load) is not one. The game's current mode is still the front end's then.
                    // - Random: one roll per event, from the load's VBlank; a restart (a load with no front end page since
                    //   the last one) keeps it, a new event (the globe between) rolls again.
                    // - Any other load: a choice left from a World Tour event goes back to Default (the setting's), so it
                    //   never reaches a Crash event, a two-player race or online; SINGLE EVENT keeps its page's choice.
                    static bool wt_loading = false, fe_since_load = true, have_roll = false, roll_night = false, roll_rain = false;
                    const bool loading_now = b3native::loading_page_up(page);
                    if (!loading_now && (b3host::load<std::uint32_t>(0x0051BA88u) & 0x01FFFFFFu) == 0x0051A6A8u)   // CB3FrontEnd
                        fe_since_load = true;
                    if ((page & 0x01FFFFFFu) == b3native::kRaceTimeMainMenu || (page & 0x01FFFFFFu) == 0x01E97E1Cu)   // main menu, title
                        WorldTourRequest::asked = false;
                    if (!rplay && loading_now && !wt_loading) {
                        const std::int32_t top = b3host::load<std::int32_t>(0x01E900B0u + 4u);
                        // the load's kind (fast_load.h kLoadingKind): 2 into a race; 1 after one (to the menus, or a RESTART
                        // into the same event); 3 between a Crash event's parts. A World Tour event's value is set on each of
                        // its loads (a restart's too; the front end draws by day whatever it is); any other load, of any
                        // kind, that is not SINGLE EVENT's with its row resets a left choice
                        const std::uint32_t kind = b3host::load<std::uint32_t>(b3native::kLoadingKind);
                        const bool world_tour = WorldTourRequest::asked && kind >= 1 && kind <= 3 && top == 0 &&
                                                b3host::load<std::uint32_t>(0x0051AD00u + 0x1B8u) == 0x0051B928u;
                        const std::uint32_t w = extras_now();
                        const int nw = w & b3settings::kExtraNight ? b3settings::extras_world_tour_night(w) : 0;
                        const int rw = w & b3settings::kExtraRain ? b3settings::extras_world_tour_rain(w) : 0;
                        if (world_tour && (nw || rw)) {
                            const bool again = !fe_since_load && have_roll;
                            if (!again) {
                                const std::uint32_t h = std::uint32_t(v) * 2654435761u;
                                roll_night = h >> 31;
                                roll_rain = h >> 30 & 1u;
                                have_roll = true;
                            }
                            const bool night = nw == 1 || (nw == 2 && roll_night);
                            const bool rain = rw == 1 || (rw == 2 && roll_rain);
                            race_time.set_choice(night && rain ? b3native::kRaceTimeNightRain : night ? b3native::kRaceTimeNight
                                                 : rain ? b3native::kRaceTimeRain : b3native::kRaceTimeDay);
                            std::printf("native_play: VBlank %llu: time of day: a World Tour event %s (NIGHT %s, RAIN %s%s)\n",
                                        static_cast<unsigned long long>(v), b3native::race_time_name(race_time.choice()),
                                        nw == 1 ? "Always" : nw == 2 ? "Random" : "Off", rw == 1 ? "Always" : rw == 2 ? "Random" : "Off",
                                        again && (nw == 2 || rw == 2) ? "; a restart: the same roll" : "");
                        } else if (!(time_row && top == 1) && race_time.choice() != b3native::kRaceTimeDefault) {   // (any kind: online,
                            // two-player, the attract demo never inherit it)
                            race_time.set_choice(b3native::kRaceTimeDefault);
                            std::printf("native_play: VBlank %llu: time of day: a load that is not a World Tour event: Default\n",
                                        static_cast<unsigned long long>(v));
                        }
                        fe_since_load = false;
                    }
                    wt_loading = loading_now;
                }
                const b3native::RaceTime::Step st = race_time.step(page, state, b3native::loading_page_up(page), presses);
                if (st.choice_changed || race_time.choice() != choice_before) {   // (a replay's: set before the step)
                    std::printf("native_play: VBlank %llu: time of day: %s (%s)\n", static_cast<unsigned long long>(v),
                                b3native::race_time_name(race_time.choice()),
                                (page & 0x01FFFFFFu) == b3native::kRaceTimeMainMenu ? "the main menu: back to the setting" :
                                rplay ? "the replay's" :
                                time_row ? ((page & 0x01FFFFFFu) == b3native::kSelectOptionsPage ? "SELECT OPTIONS' row" : "reset with SELECT OPTIONS")
                                         : "a press on the track page");
                    std::fflush(stdout);
                    if (rrec && (race_time_recorded || race_time.choice() != b3native::kRaceTimeDefault)) {
                        rrec->setting(v, "race_time", std::to_string(race_time.choice()));
                        race_time_recorded = true;
                    }
                    if (!rplay) g_live.race_time = race_time.choice();
                }
                if (race_opts && race_opts->take_changed()) {   // raceopts: the page's choice (the log; the replay's entry)
                    const b3native::RaceChoice& c = race_opts->choice();
                    std::printf("native_play: VBlank %llu: race options: %s (traffic %s, laps %d, road rage rivals %d)\n",
                                static_cast<unsigned long long>(v), c.code().c_str(), b3native::race_traffic_name(c.traffic),
                                int(c.laps), c.rivals ? int(c.rivals) : b3native::kRoadRageRivals);
                    std::fflush(stdout);
                }
                if (race_opts) {   // raceopts: the race on now and its options (the renderer keeps its records apart)
                    const bool active = race_opts->race_active();
                    if (active != race_opts_active) {   // the Single Event stage's AI cars [C RequestOnePlayerGameMode +0xA4]
                        race_opts_active = active;
                        if (active)
                            std::printf("native_play: VBlank %llu: race options: a SINGLE EVENT stage (mode %d, %d AI cars, options %s)\n",
                                        static_cast<unsigned long long>(v), race_opts->mode(), b3host::load<std::int32_t>(0x0051ADA4u),
                                        race_opts->choice().code().c_str());
                    }
                    const std::uint64_t w = race_opts->race_record_word();
                    if (w != race_opts_word) {
                        race_opts_word = w;
                        std::printf("native_play: VBlank %llu: race options: %s\n", static_cast<unsigned long long>(v),
                                    w ? ("the race takes " + race_opts->choice().code() +
                                         (b3native::extras_count() ? ": counted (EXTRAS COUNT FOR PROGRESS)" : ": records kept apart")).c_str()
                                      : "the game's own race");
                        std::fflush(stdout);   // (the word goes to the renderer below, with the Eliminator's bit)
                    }
                }
                if (traffic_check) {   // trafficcheck: the race's option (latched at its start) and the log (its records bits: below)
                    traffic_check->refresh();
                    b3gv_native::set_traffic_check(traffic_check->latched() ? traffic_check->mode() : 0u);   // tcfix: the hazard lights
                    const auto& tc = traffic_check->counts();   // (each event stamped with its VBlank: the shots' times)
                    const std::uint64_t ev[6] = {tc.checks, tc.trick_shots + tc.skill_shots + tc.extreme_shots, tc.takedowns, tc.own_touches, tc.chains, tc.signs};
                    static std::uint64_t ev_seen[6] = {};
                    static const char* const kEv[6] = {"check", "shot", "takedown credited", "own wreck touched", "chain over", "sign"};
                    for (int i = 0; i < 6; ++i)
                        if (ev[i] != ev_seen[i]) {
                            ev_seen[i] = ev[i];
                            std::printf("native_play: VBlank %llu: traffic_check: %s (%llu in this run)\n", static_cast<unsigned long long>(v),
                                        kEv[i], static_cast<unsigned long long>(ev[i]));
                            std::fflush(stdout);
                        }
                    if (traffic_check->mode() != traffic_check_shown) {
                        traffic_check_shown = traffic_check->mode();
                        std::printf("native_play: VBlank %llu: traffic_check: %s%s\n", static_cast<unsigned long long>(v),
                                    traffic_check_shown ? "TRAFFIC CHECKING in this race: " : "off",
                                    traffic_check_shown ? (std::string(b3native::traffic_check_name(traffic_check_shown)) +
                                                           (traffic_check->world_tour() ? " (World Tour: its records and progress count)"
                                                            : b3native::extras_count() ? " (counted: EXTRAS COUNT FOR PROGRESS)" : " (records kept apart)")).c_str() : "");
                        std::fflush(stdout);
                    }
                }
                if (st.race_changed) {
                    std::printf("native_play: VBlank %llu: time of day: the race takes %s\n", static_cast<unsigned long long>(v),
                                b3native::race_time_name(race_time.race()));
                    std::fflush(stdout);
                }
                // B3_RACE_TIME_LABEL=0 (the golden record's pin, tools/golden/baseline.sh): no label (the choice still works)
                static const bool label_on = [] { const char* e = std::getenv("B3_RACE_TIME_LABEL"); return !(e && e[0] == '0' && !e[1]); }();
                const std::uint8_t opacity = label_on && label_way ? race_time.opacity() : 0;   // (raceopts: none without the label's way)
                // (1.3.0: held back with night: nothing published at all, so no label on the track pages; raceopts: the
                // TIME OF DAY row's tests (B3_RACE_TIME_ROW=1) publish the race's value, never a label)
                if ((kRaceTimeThisRelease || time_row) && (race_published || race_time.race() != b3native::kRaceTimeDefault || opacity != 0 ||
                                                           race_time.choice() != b3native::kRaceTimeDefault)) {
                    race_published = true;
                    b3gv_native::set_race_time(std::uint8_t(race_time.race()), std::uint8_t(race_time.choice()), opacity);
                }
            }
            if (road_rage_parts) road_rage_parts->refresh();   // rrparts1: its records latch ends with the stage
            // extrascount: EXTRAS COUNT FOR PROGRESS for the keep-apart hooks (records_guard.h; a replay: its EXTRAS word's;
            // B3NATIVE_EXTRAS_COUNT=0/1 in live tests), latched when a race's stage is first seen (the one- or two-player
            // stage record current, 0x0051BA88) and held to the next one: the race's records update, its "this race
            // counts" and the records word's bit 63 take one value; a change on the pause menu applies from the next race
            {
                static bool ec_stage = false;
                const std::uint32_t cur = b3host::load<std::uint32_t>(0x0051BA88u) & 0x01FFFFFFu;
                const bool stage = cur == 0x0051AD00u || cur == 0x0051AEC0u;
                if (stage && !ec_stage) {
                    b3native::extras_count_flag() = extra_on(b3settings::kExtraCount, "B3NATIVE_EXTRAS_COUNT");
                    // achl10n: PARTY MODES PROGRESS, latched with it (records_rules.h; B3NATIVE_PARTY_COUNT=0/1 in live tests)
                    const bool party_count = extra_on(b3settings::kExtraPartyCount, "B3NATIVE_PARTY_COUNT");
                    if (party_count != b3native::party_modes_count_flag()) {
                        std::printf("native_play: VBlank %llu: PARTY MODES PROGRESS %s\n", static_cast<unsigned long long>(v),
                                    party_count ? "on: a race with PARTY MODES counts for the profile and the achievements" : "off");
                        std::fflush(stdout);
                    }
                    b3native::party_modes_count_flag() = party_count;
                    if (b3native::extras_count()) {
                        std::printf("native_play: VBlank %llu: EXTRAS COUNT FOR PROGRESS on for this race\n", static_cast<unsigned long long>(v));
                        std::fflush(stdout);
                    }
                }
                ec_stage = stage;
            }
            if (extra_cars) {   // customvanilla (include/b3live/extra_vehicles.h): the race's extra cars by their vehicle data
                // (the race cars' GtID +0x1960, their CB3VehicleData +0x40, as the capture reads them), published when they
                // change and only once an extra car raced (a run without one never writes the record)
                static std::vector<b3live::ExtraVehicle> xv_last;
                static unsigned xv_serial = 0;
                std::vector<b3live::ExtraVehicle> xv_now;
                // (betafe: in the front end -- the race count 0 -- the car on show: the one the HUD capture's last FECAR
                // event took, SELECT CAR's, the showroom's, YOUR GARAGE's; never the other slots, whose old cars may be
                // an earlier race's extra cars (review))
                const std::uint32_t count = b3host::load<std::uint32_t>(0x00522660u + 0x12AD1Cu);
                const std::uint32_t ncars = count == 0 ? 1u : std::min<std::uint32_t>(count, b3gv::kMaxRaceCars);
                for (std::uint32_t i = 0; i < ncars; ++i) {
                    const std::uint32_t car = (count == 0 ? b3gv::last_fe_car() : b3host::load<std::uint32_t>(b3gv::race_car_slot(i))) & 0x01FFFFFFu;
                    if (car < 0x00100000u) continue;
                    const int k = b3native::extra_index(extra_cars->cars(), b3host::load<std::uint64_t>(car + 0x1960u));
                    // (review: the address masked to main RAM; the capture compares it masked too)
                    if (k >= 0) xv_now.push_back({b3host::load<std::uint32_t>(car + 0x40u) & 0x01FFFFFFu, extra_cars->cars()[std::size_t(k)].gtid_name()});
                }
                if (xv_now != xv_last) {
                    xv_last = xv_now;
                    b3gv_native::set_extra_vehicles(b3live::extra_vehicles_record(xv_now, ++xv_serial));
                    std::printf("native_play: VBlank %llu: extra cars drawn from their own files: %zu", static_cast<unsigned long long>(v), xv_now.size());
                    for (const b3live::ExtraVehicle& e : xv_now) std::printf(" %s (vehicle data %08X)", e.name.c_str(), e.data);
                    std::printf("\n");
                    std::fflush(stdout);
                }
            }
            {   // wttraffic: TRAFFIC IN WORLD TOUR / its CHECK for the World Tour race on now, latched at its first sight
                // (the stage by guest loads each VBlank; the event's test -- IsCrashMode, a given car -- once, at its first
                // sight, and only with a row set: at the game's values no guest call)
                static bool wt_in = false;
                const bool now = wt_tour_stage();
                if (now && !wt_in) {
                    const unsigned w = g_live.on ? g_live.wt_traffic : wt_traffic_wanted();
                    g_wt_race_traffic = w != 2u && wt_traffic_race() ? w : 2u;
                    if (g_wt_race_traffic != 2u) {
                        static const char* const kT[] = {"Off", "Light", "Normal", "Busy", "Heavy", "Extreme", "Bumper to bumper"};
                        static const char* const kC[] = {"off", "Revenge", "Extreme", "off"};
                        std::printf("native_play: VBlank %llu: World Tour: this event's traffic %s, traffic check %s (EXTRAS > WORLD TOUR)\n",
                                    static_cast<unsigned long long>(v), kT[std::min(w & 0xFFu, 6u)], kC[w >> 8 & 3u]);
                        std::fflush(stdout);
                    }
                }
                if (!now) g_wt_race_traffic = 2u;
                wt_in = now;
            }
            if (game_options) {   // gameopts: the race's options (latched at its start), the log and the renderer's word
                game_options->refresh();
                game_options->test_wreck_ahead(v);   // wreckcontact: $B3_WRECK_CONTACT_TEST (a test aid)
                if (traffic_boom && traffic_boom->counts().blasts + traffic_boom->counts().tiers != traffic_boom_seen) {   // trafficboom
                    traffic_boom_seen = traffic_boom->counts().blasts + traffic_boom->counts().tiers;
                    std::printf("native_play: VBlank %llu: traffic_explosions: %llu blasts, %llu Crashbreaker tiers so far\n",
                                static_cast<unsigned long long>(v), static_cast<unsigned long long>(traffic_boom->counts().blasts),
                                static_cast<unsigned long long>(traffic_boom->counts().tiers));
                }
                if (nemesis)   // nemesis: the race's nemesis to the renderer; nemesisagg: NEMESIS AGGRESSION (the latched bit)
                    nemesis->tick(v, game_options && (game_options->latched() & b3native::kGameOptNemesisAgg) != 0);
                if (game_options->counts().fired != game_options_fired) {
                    game_options_fired = game_options->counts().fired;
                    std::printf("native_play: VBlank %llu: game_options: a Crashbreaker went off (%llu in this run)\n",
                                static_cast<unsigned long long>(v), static_cast<unsigned long long>(game_options_fired));
                    std::fflush(stdout);
                }
                const unsigned now = game_options->latched() | game_options->record_bits() << 16;
                if (now != game_options_shown) {
                    game_options_shown = now;
                    std::printf("native_play: VBlank %llu: game_options: %s%s\n", static_cast<unsigned long long>(v),
                                b3native::game_options_name(game_options->latched()).c_str(),
                                !game_options->record_bits() ? "" : b3native::extras_count() ? " (counted: EXTRAS COUNT FOR PROGRESS)" : " (records kept apart)");
                    std::fflush(stdout);
                    b3gv_native::set_game_options(game_options->latched());   // (the mirror; records: the word below)
                }
            }
            {   // titlefast: when the title takes input and when its PRESS START prompt shows (the log; read only, either way)
                const bool on_title = (b3host::load<std::uint32_t>(b3native::kMenuCurrentPage) & 0x01FFFFFFu) == b3native::kTitlePage;
                if (!on_title) title_seen = 0;
                else {
                    const bool input = b3host::load<std::uint32_t>(0x01E90424u) == 5u;
                    const std::uint32_t prompt = b3host::load<std::uint32_t>(b3native::kTitleComponent + 0x1Cu) & 0x01FFFFFFu;
                    const float alpha = prompt ? b3host::load<float>(prompt + 0x10u + 0xCu) : 0.0f;
                    if (input && title_seen == 0) {
                        title_seen = 1;
                        title_input_vblank = v;
                        std::printf("native_play: VBlank %llu: the title takes input\n", static_cast<unsigned long long>(v));
                    }
                    if (input && title_seen == 1 && alpha > 0.0f) {
                        title_seen = 2;
                        std::printf("native_play: VBlank %llu: the title's PRESS START prompt shows (%llu VBlanks after it takes input)\n",
                                    static_cast<unsigned long long>(v), static_cast<unsigned long long>(v - title_input_vblank));
                    }
                    std::fflush(stdout);
                }
            }
            if (extra_cars) {   // customseries: the vehicle list's entries once the game has it; SELECT CAR on CUSTOM (the log)
                extra_cars->tick();
                // carpacks (review): a race's extra cars by their bytes -- recorded with the replay; on playback the
                // same files or the replay is reported as parted from its recording
                if (extra_cars->race_serial() != extra_race_serial) {
                    extra_race_serial = extra_cars->race_serial();
                    const std::string& now_cars = extra_cars->race_entry();
                    if (rrec && !now_cars.empty()) rrec->event(v, "extra_race", now_cars);
                    // (a recording with no extra_race event -- one from before carpacks -- is not compared; the event is read by
                    // apply_live in this same hook, before this test, so a race's own event is in hand here)
                    if (rplay && !now_cars.empty() && !replay_extra_race.empty() && now_cars != replay_extra_race) {
                        std::printf("native_play: replay: VBlank %llu: the race's extra car files are not the ones it was recorded with "
                                    "(%s; recorded: %s)\n", static_cast<unsigned long long>(v), now_cars.c_str(),
                                    replay_extra_race.empty() ? "none" : replay_extra_race.c_str());
                        if (!replay_parted) replay_parted = v;
                    }
                }
                const bool up = (b3host::load<std::uint32_t>(b3native::kMenuCurrentPage) & 0x01FFFFFFu) == b3native::kCarSelectPage;
                const std::uint32_t now = up ? b3host::load<std::uint32_t>(b3native::kCarouselSeries) << 16 |
                                                   (b3host::load<std::uint32_t>(b3native::kCarouselCar) & 0xFFFFu)
                                             : 0xFFFFFFFFu;
                if (now != extra_shown) {
                    std::string cs_page, cs_source;
                    bool cs_listed = false;
                    if (up && extra_cars->classes_shows(int(now >> 16), int(now & 0xFFFFu), &cs_page, &cs_source, &cs_listed)) {
                        if (cs_listed) {   // custcars: CUSTOM CARS IN THEIR SERIES (the series' layout)
                            std::printf("native_play: VBlank %llu: extra_cars: SELECT CAR shows CUSTOM car in %s (series %u), car %u (%s)\n",
                                        static_cast<unsigned long long>(v), cs_page.c_str(), now >> 16, now & 0xFFFFu, cs_source.c_str());
                            std::fflush(stdout);
                        }
                    } else if (up && b3native::extra_series(int(now >> 16))) {
                        const std::vector<int> cars = b3native::extra_series_cars(extra_cars->cars(), int(now >> 16));
                        const std::uint32_t row = now & 0xFFFFu;
                        const int code = int(now >> 16);   // carpacks: CUSTOM, CUSTOM 2, ..., BETA
                        const std::string page = std::string(b3native::extra_series_kind(code) == b3native::kCustomSeries ? "CUSTOM" : "BETA") +
                                                 (b3native::extra_series_page(code) ? " " + std::to_string(b3native::extra_series_page(code) + 1) : "");
                        std::printf("native_play: VBlank %llu: extra_cars: SELECT CAR shows %s, car %u (%s)\n", static_cast<unsigned long long>(v),
                                    page.c_str(), row,
                                    row < cars.size() ? extra_cars->cars()[std::size_t(cars[row])].source.c_str() : "?");
                        std::fflush(stdout);
                    }
                    if (!extra_cars->preparing()) extra_shown = now;   // (custcars: its rows built once the Prepare is done)
                }
            }
            if (traffic_cars) {   // trafficseries: SELECT CAR on a traffic series (the log's proof), read only
                const bool up = (b3host::load<std::uint32_t>(b3native::kMenuCurrentPage) & 0x01FFFFFFu) == b3native::kCarSelectPage;
                const std::uint32_t now = up ? b3host::load<std::uint32_t>(b3native::kCarouselSeries) << 16 |
                                                   (b3host::load<std::uint32_t>(b3native::kCarouselCar) & 0xFFFFu)
                                             : 0xFFFFFFFFu;
                if (now != traffic_shown) {
                    if (up && b3native::traffic_class(int(now >> 16))) {
                        const std::vector<int> cars = b3native::traffic_series_cars(int(now >> 16));
                        const std::uint32_t row = now & 0xFFFFu;
                        std::printf("native_play: VBlank %llu: traffic_cars: SELECT CAR shows %s, car %u (%s)\n", static_cast<unsigned long long>(v),
                                    (now >> 16) == std::uint32_t(b3native::kTrafficClass) ? "TRAFFIC" : "TRAFFIC SPECIAL", row,
                                    row < cars.size() ? b3native::traffic_table()[std::size_t(cars[row])].name().c_str() : "?");
                        std::fflush(stdout);
                    }
                    traffic_shown = now;
                }
            }
            if (heavy_race) {   // heavyseries: SELECT CAR on the HEAVYWEIGHTS series (the log's proof), read only
                const bool up = (b3host::load<std::uint32_t>(b3native::kMenuCurrentPage) & 0x01FFFFFFu) == b3native::kCarSelectPage;
                const std::uint32_t now = up ? b3host::load<std::uint32_t>(b3native::kCarouselSeries) << 16 |
                                                   (b3host::load<std::uint32_t>(b3native::kCarouselCar) & 0xFFFFu)
                                             : 0xFFFFFFFFu;
                if (now != heavy_shown) {
                    if (up && now >> 16 == std::uint32_t(b3native::kHeavyClass))
                        std::printf("native_play: VBlank %llu: heavy_series: SELECT CAR shows HEAVYWEIGHTS, car %u\n", static_cast<unsigned long long>(v), now & 0xFFFFu);
                    heavy_shown = now;
                }
            }
            {   // paintsel (paint_select.h): SELECT CAR's player for the panel's button, the game's colour choice, the prompt
                const std::uint32_t page = b3host::load<std::uint32_t>(b3native::kMenuCurrentPage);
                const std::uint32_t state = b3host::load<std::uint32_t>(b3native::kPageState);
                const bool sel = (page & 0x01FFFFFFu) == b3native::kCarSelectPage;
                const int player = sel ? int(static_cast<std::int8_t>(b3host::load<std::uint8_t>(b3native::kCarSelectPlayer))) : 0;
                const std::uint32_t series = sel ? b3host::load<std::uint32_t>(b3native::kCarouselSeries) : 0;
                const std::uint32_t row = sel ? b3host::load<std::uint32_t>(b3native::kCarouselCar) : 0;
                const int colour = sel ? int(static_cast<std::int8_t>(b3host::load<std::uint8_t>(b3native::carousel_colour_addr(row)))) : 0;
                const b3native::PaintSelect::Step st = paint_sel.step(page, state, player, series, row, colour);
                const bool live = replay_pad.empty() && !rplay;   // a replay: no panel, the settings untouched
                const int give = live ? st.page : -1;
                if (give != paint_page_given) {
                    paint_page_given = give;
                    if (r.paint_page) r.paint_page(give);
                    std::printf("native_play: VBlank %llu: SELECT CAR %s\n", static_cast<unsigned long long>(v),
                                give >= 0 ? (give == 1 ? "takes input (player 2's): the car paint panel's button on" : "takes input (player 1's): the car paint panel's button on")
                                          : "gone (the car paint panel's button off)");
                    std::fflush(stdout);
                }
                if (st.colour_player >= 0) {
                    std::printf("native_play: VBlank %llu: SELECT CAR: the game's colour %d -> %d (player %d, series %u car %u)%s\n",
                                static_cast<unsigned long long>(v), st.colour_from, st.colour_to, st.colour_player + 1, series, row,
                                live && r.paint_game ? ": that player's paint back to Game" : " (replay: settings untouched)");
                    std::fflush(stdout);
                    if (live && r.paint_game) r.paint_game(st.colour_player);
                }
                if (st.prompt_changed && r.paint_page) b3gv_native::set_paint_prompt(paint_sel.opacity(), paint_sel.player());
                if (b3native::carousel_resolver()) {   // paint3 (carousel_models.h): the slots a resolver names, when they change
                    const std::vector<b3native::CarouselSlot> slots =
                        b3native::series_page_up(page)
                            ? b3native::carousel_slots([](std::uint32_t a) { return b3host::load<std::uint32_t>(a); },
                                                       [](std::uint32_t a) { return b3host::load<std::uint8_t>(a); }, b3native::carousel_resolver())
                            : std::vector<b3native::CarouselSlot>{};
                    const std::vector<std::uint8_t> rec = b3native::carousel_record(slots, 0);
                    if (rec != carousel_last && !(carousel_last.empty() && slots.empty())) {
                        carousel_last = rec;
                        b3gv_native::set_carousel_models(b3native::carousel_record(slots, ++carousel_serial));
                    }
                }
                // the panel's button: opened or closed at this VBlank (the pad withheld from here, as for PC SETTINGS: until
                // the panel has closed and the pad is released), so the game's side is on the VBlank grid
                const int presses = live && r.paint_presses ? r.paint_presses() : 0;
                for (int k = 0; k < presses && give >= 0 && r.paint_toggle; ++k) {
                    const int t = r.paint_toggle(give);
                    if (t == 1) page_hold.opened();
                    std::printf("native_play: VBlank %llu: car paint panel %s\n", static_cast<unsigned long long>(v),
                                t == 1 ? "opened (the pad withheld from the game)" : t == 0 ? "asked to close" : "not opened (another page is open)");
                    std::fflush(stdout);
                }
            }
            {   // raceopts / elim1 / heavyseries / gameopts: the renderer's record word, one for the race (records.h): raceopts'
                // options, with bit 14 for a Single Event Eliminator (the game sees a race; its ghosts and best times kept
                // apart), bit 13 for a heavyweight race, bits 11 / 12 for MIRROR MODE / the Crashbreaker
                if (replay_view) {   // replayview checks only: $B3_REPLAY_TEST_AT a replay asked for at that VBlank (any time),
                    // $B3_REPLAY_TEST_LEAVE_AT left; $B3_REPLAY_TEST_HASH_AT=<v>,<v>... the profile's and the records' hashes
                    // logged there ($B3_REPLAY_TEST_DUMP=<path>: the profile's 0x2000 bytes to <path>.<v>)
                    static const auto at = [](const char* n) { const char* e = std::getenv(n); return e ? std::atol(e) : -1L; };
                    static const long rq_at = at("B3_REPLAY_TEST_AT"), lv_at = at("B3_REPLAY_TEST_LEAVE_AT");
                    static const std::vector<long> hs_at = [] {
                        std::vector<long> r;
                        if (const char* e = std::getenv("B3_REPLAY_TEST_HASH_AT"))
                            for (const char* q = e; *q;) { r.push_back(std::atol(q)); while (*q && *q != ',') ++q; if (*q) ++q; }
                        return r;
                    }();
                    if (long(v) == rq_at) replay_view->request(true);
                    // $B3_REPLAY_TEST_AUTO=1: REPLAY (as pressed) 300 VBlanks after it is first offered, once
                    static const bool auto_on = [] { const char* e = std::getenv("B3_REPLAY_TEST_AUTO"); return e && *e && *e != '0'; }();
                    static long auto_at = -1;
                    if (auto_on && auto_at == -1 && replay_view->available()) auto_at = long(v) + 300;
                    if (auto_on && long(v) == auto_at) {
                        auto_at = -2;
                        std::printf("replay_view: check: VBlank %llu: REPLAY asked for by the test (%s)\n", static_cast<unsigned long long>(v),
                                    replay_view->request() ? "taken" : "not taken");
                        std::fflush(stdout);
                    }
                    if (long(v) == lv_at) replay_view->leave();
                    if (std::find(hs_at.begin(), hs_at.end(), long(v)) != hs_at.end()) {
                        const auto fnv = [](b3host::gaddr a, std::uint32_t n) {
                            std::uint64_t h = 1469598103934665603ull;
                            for (std::uint32_t i = 0; i < n; ++i) h = (h ^ b3host::load<std::uint8_t>(a + i)) * 1099511628211ull;
                            return h;
                        };
                        const b3host::gaddr prof = b3host::load<std::uint32_t>(0x0051BF9Cu) & 0x01FFFFFFu;   // CB3Profile (0x49C bytes)
                        if (const char* d = std::getenv("B3_REPLAY_TEST_DUMP"))
                            if (std::FILE* f = std::fopen((std::string(d) + "." + std::to_string(v)).c_str(), "wb")) {
                                for (std::uint32_t i = 0; i < 0x2000u; ++i) std::fputc(b3host::load<std::uint8_t>(prof + i), f);
                                std::fclose(f);
                            }
                        if (const char* d = std::getenv("B3_REPLAY_TEST_DUMP"))   // (and the records, 0xF000 bytes)
                            if (std::FILE* f = std::fopen((std::string(d) + ".rec." + std::to_string(v)).c_str(), "wb")) {
                                for (std::uint32_t i = 0; i < 0xF000u; ++i) std::fputc(b3host::load<std::uint8_t>(0x01EA7810u + i), f);
                                std::fclose(f);
                            }
                        std::printf("replay_view: check: VBlank %llu: the profile %016llX, the records %016llX, the takedown tally %016llX\n",
                                    static_cast<unsigned long long>(v), static_cast<unsigned long long>(fnv(prof, 0x49Cu)),
                                    static_cast<unsigned long long>(fnv(0x01EA7810u, 0xF000u)), static_cast<unsigned long long>(fnv(0x0051C610u, 0x50u)));
                        std::fflush(stdout);
                    }
                }
                std::uint64_t w = race_opts ? race_opts->race_record_word() : 0;
                {   // unlockall: a stage (one- or two-player: Single Event, World Tour, Crash) seen with UNLOCK EVERYTHING on
                    const std::uint32_t cur = b3host::load<std::uint32_t>(0x0051BA88u) & 0x01FFFFFFu;
                    g_unlock_all.race_seen(cur == 0x0051AD00u || cur == 0x0051AEC0u);
                }
                const bool el = single_eliminator && b3native::SingleEliminator::racing();
                if (el != elim_on) {
                    elim_on = el;
                    if (el) single_eliminator->take_profile();
                    else std::printf("native_play: VBlank %llu: single_eliminator: the profile after the Eliminator: %d bytes changed\n",
                                     static_cast<unsigned long long>(v), single_eliminator->profile_changes());
                    std::printf("native_play: VBlank %llu: single_eliminator: %s\n", static_cast<unsigned long long>(v),
                                el ? (b3native::extras_count() ? "an ELIMINATOR stage: counted (EXTRAS COUNT FOR PROGRESS)" : "an ELIMINATOR stage: its records kept apart")
                                   : "not an Eliminator stage");
                    std::fflush(stdout);
                }
                if (el) w = b3native::EliminatorRows::record_word(w);
                if (const int extra = more_rivals ? more_rivals->extra() : 0)   // MORE RIVALS: the rivals in bits 6-8
                    w = b3native::more_rivals_record_word(w, 5 + extra);
                // heavyseries: a heavyweight race, bit 13 (heavy_series.h heavy_record_word; one folder with the others)
                const bool hv = heavy_race && b3native::HeavyRace::racing();
                if (hv != heavy_racing) {
                    heavy_racing = hv;
                    std::printf("native_play: VBlank %llu: heavy_series: %s (car %016llx, mode %d, %d AI cars)\n", static_cast<unsigned long long>(v),
                                hv ? (b3native::extras_count() ? "a heavyweight race: counted (EXTRAS COUNT FOR PROGRESS)" : "a heavyweight race: records kept apart")
                                   : "no heavyweight race",
                                static_cast<unsigned long long>(b3host::load<std::uint64_t>(0x01E900B0u + 0x80u)),
                                b3host::load<std::int32_t>(0x01E900B8u), b3host::load<std::int32_t>(0x0051ADA4u));
                    std::fflush(stdout);
                }
                if (hv) w = b3native::heavy_record_word(w);
                // trafficseries: a traffic vehicle as the player's car, bit 28 (traffic_series.h traffic_record_word)
                const bool tv = traffic_cars && b3native::TrafficCars::racing();
                if (tv != traffic_racing) {
                    traffic_racing = tv;
                    std::printf("native_play: VBlank %llu: traffic_cars: %s (car %016llx)\n", static_cast<unsigned long long>(v),
                                tv ? "a traffic vehicle's race: records kept apart" : "no traffic vehicle's race",
                                static_cast<unsigned long long>(b3host::load<std::uint64_t>(0x01E900B0u + 0x80u)));
                    std::fflush(stdout);
                }
                if (tv) w = b3native::traffic_record_word(w);
                // customseries: an extra car as the player's car, bit 29 (extra_series.h extra_record_word)
                const bool xv = extra_cars && b3native::ExtraCars::racing();
                if (xv != extra_racing) {
                    extra_racing = xv;
                    std::printf("native_play: VBlank %llu: extra_cars: %s (car %016llx)\n", static_cast<unsigned long long>(v),
                                xv ? "an extra car's race: records kept apart" : "no extra car's race",
                                static_cast<unsigned long long>(b3host::load<std::uint64_t>(0x01E900B0u + 0x80u)));
                    std::fflush(stdout);
                }
                if (xv) w = b3native::extra_record_word(w);
                // customrivals: a race with an extra car as a rival, bit 44 (extra_series.h custom_rivals_record_word)
                if (extra_cars && b3native::ExtraCars::rivals_racing()) w = b3native::custom_rivals_record_word(w);
                // mixedtraffic: TRAFFIC IN MIXED put a traffic vehicle among the rivals, bit 47 (race_choice.h; Mixed's race word on)
                if (race_opts && race_opts->mixed_traffic_racing() && (w & 0x8000u)) w |= b3native::kMixedTrafficRecordBit;
                // gameopts: MIRROR MODE (bit 11) / the Crashbreaker outside Crash mode (bit 12) (game_option_rules.h)
                if (game_options) w = b3native::game_options_record_word(w, game_options->record_bits());
                if (game_mods) w = b3native::GameMods::record_word(w, game_mods->race_deformation());   // options3: DEFORMATION (bits 32-34)
                // rrparts1: a Road Rage whose loose parts all came off: bit 25 (records.h, "-loose-parts"; one folder with the others)
                if (b3native::RoadRageParts::racing()) w = b3native::RoadRageParts::record_word(w);
                if (traffic_check && !traffic_check->world_tour()) w = b3native::traffic_check_record_word(w, traffic_check->mode());
                // extrascount: bit 63 (records.h: the usual folders) -- not for an extra car's or a traffic vehicle's race, whose
                // game records stay apart (records_guard.h) and so do its ghosts and best times (their car is not the game's)
                w = g_unlock_all.record_word(w);   // unlockall: bit 46 (records.h "-unlock-everything"), never counted as the game's own
                // gameplay mods: bit 55 (records.h "-gameplay-mods"), never counted as the game's own (mods_apart.h)
                b3native::ModsApart::get().refresh();
                w = b3native::ModsApart::get().record_word(w);
                if (b3native::extras_count() && !xv && !tv && !g_unlock_all.race_on() && !b3native::ModsApart::get().racing())
                    w |= b3native::kRecordsCounted;   // trafficcheck: bits 26-27 (wttraffic: World Tour's count)
                g_records_word = w;   // records2: the board's name (records_router.h set_boards)
                if (w != records_word) {
                    records_word = w;
                    std::printf("native_play: VBlank %llu: records word %04llX (%s)\n", static_cast<unsigned long long>(v), static_cast<unsigned long long>(w),
                                w & b3native::kRecordsCounted ? "counted as the game's own: EXTRAS COUNT FOR PROGRESS"
                                : w ? b3replay::records::options_folder(w).c_str() : "the game's own race");
                    std::fflush(stdout);
                    b3gv_native::set_race_options(w);
                }
                if (single_eliminator && single_eliminator->timer_seconds() >= 0) {   // elim1: the countdown, in the HUD's colours
                    std::uint32_t col[8];
                    b3native::SingleEliminator::hud_colours(col);
                    b3gv_native::set_elim_timer(single_eliminator->timer_seconds(), col);
                } else {
                    b3gv_native::set_elim_timer(-1);
                }
            }
            if (replay_view) {   // replayview (replay_view.h): REPLAY on a results page / in the replay; the state for the renderer
                int presses = 0;
                if (rplay) {
                    presses = g_live.replay_presses;
                    g_live.replay_presses = 0;
                } else if (r.replay_presses) {
                    presses = r.replay_presses();
                }
                if (presses > 0) {
                    const char* did = replay_view->showing() ? (replay_view->leave(), "leave")
                                      : replay_view->request()  ? "replay"
                                                                : nullptr;
                    if (did) {
                        if (rrec) rrec->event(v, "replay", did);
                        std::printf("native_play: VBlank %llu: REPLAY: %s\n", static_cast<unsigned long long>(v), did);
                        std::fflush(stdout);
                    }
                }
                b3gv_native::set_replay_state(replay_view->showing() ? 2 : replay_view->available() ? 1 : 0);
                if (r.set_replay_showing) r.set_replay_showing(replay_view->showing() ? 1 : 0);   // replaycams: the viewer's bindings withheld
            }
            if (achievements) achievements->tick();   // records5: a race's watch, the popup
            // twoplayer: after a two-player session that did not start or ended, the reason said once the game's first menu
            // page takes input (the achievement toast's box: TWO-PLAYER MODES and the line, 10 s, faded in and out)
            {
                static std::string tp_note = [] { const char* e = std::getenv("B3NATIVE_TWO_PLAYER_NOTE"); return e && *e ? std::string(e) : std::string(); }();
                static int tp_note_left = -1;
                if (tp_note.rfind("go:", 0) == 0) tp_note.clear();   // (left to go online: nothing went wrong, nothing said)
                if (!tp_note.empty()) {
                    if (tp_note_left < 0 && b3host::load<std::uint32_t>(0x01E90424u) == 5 && (b3host::load<std::uint32_t>(0x01E90430u) & 0x01FFFFFFu) != 0) {
                        tp_note_left = 600;
                        b3io::setenv("B3NATIVE_TWO_PLAYER_NOTE", "");   // (said once: a later restart does not say it again)
                        std::printf("native_play: VBlank %llu: two-player: the reason said: %s\n", static_cast<unsigned long long>(v), tp_note.c_str());
                        std::fflush(stdout);
                    }
                    if (tp_note_left > 0) {
                        const std::string lang = b3native::platform::disc::language_text();
                        namespace ot = b3native::online_texts;
                        const std::string code = tp_note.substr(tp_note.find(':') + 1);
                        const ot::T why = code == "noanswer" ? ot::kTwoPlayerNoAnswer : code == "differs" ? ot::kTwoPlayerDiffers
                                        : code == "language" ? ot::kTwoPlayerLanguage
                                        : code == "left" ? ot::kTwoPlayerLeft : code == "desync" ? ot::kTwoPlayerDesync : ot::kTwoPlayerLost;
                        const int age = 600 - tp_note_left;
                        const int a = std::min({255, age * 255 / 30, tp_note_left * 255 / 30});
                        b3gv_native::set_achievement(std::uint8_t(std::max(a, 0)), b3native::online_screens::upper(ot::online_text(ot::kTwoPlayerTitle, lang)) + "|" +
                                                     ot::online_text_f(tp_note.rfind("end:", 0) == 0 ? ot::kTwoPlayerEnded : ot::kTwoPlayerFailed, lang,
                                                                       ot::online_text(why, lang)));
                        if (--tp_note_left == 0) { b3gv_native::set_achievement(0, std::string()); tp_note.clear(); }
                    }
                }
            }
            {   // oldbugs (MIRROR MODE): in a mirrored race the game's sound swapped left / right at the output, as the picture
                // is (its music too); out of a race as the game's. The mixer makes the change at the output's next silence
                // (a race's loading screen), never under a playing sound. Nothing while no race is mirrored (the golden)
                const std::uint32_t race_cars = b3host::load<std::uint32_t>(0x00522660u + 0x12AD1Cu);
                const bool mirror = game_options && (game_options->latched() & b3native::kGameOptMirror) && race_cars >= 1 && race_cars <= 8;
                static bool told_mirror = false;
                if (mirror != told_mirror) {
                    told_mirror = mirror;
                    b3native::platform::set_mirror_audio(mirror);
                    std::printf("native_play: VBlank %llu: MIRROR MODE: the sound %s (at the output's next silence)\n",
                                static_cast<unsigned long long>(b3native::platform::vblank_count()), mirror ? "swapped left / right" : "as the game's");
                    std::fflush(stdout);
                }
                static int told_applied = -1;
                std::uint64_t at = 0;
                if (const int now = b3native::platform::mirror_audio_applied(&at); now != told_applied && now >= 0) {
                    told_applied = now;
                    std::printf("native_play: VBlank %llu: MIRROR MODE: the swap %s at the output (sample %llu, a silence)\n",
                                static_cast<unsigned long long>(b3native::platform::vblank_count()), now ? "made" : "undone",
                                static_cast<unsigned long long>(at));
                    std::fflush(stdout);
                }
            }
            // boostmusic (BOOST MUSIC; src/audio/boost_music.h, platform set_music_boost): while the player boosts in a race
            // that runs (view 0's race car, gWorld +0x12AD50 = 0x0064D3B0 [include/b3tune/tune.h]: its CB3Burn +0x118C +0x52 set
            // and its race clock +0x10CC moving: not paused, not on a menu; a replay is
            // the race it replays), the music's filter up. The music's SPU2 voices: the radio's stream (0x01E7A888 +0xC0, a
            // CGtSoundStream) -> its RwaStream (+0x1CC) -> the container's first sub-stream position
            // (_rwaStreamContainerGetStreamPos 0x2A63C0, while it plays: state 5) = the wave renderer's state + 0x64 -> its
            // feeds (+0x98, count +0x9C, 0x130 each) -> each feed's RwaSPU2Voice (+0x60; its state +0x30, voiceNum +0x2E:
            // bit 0 the core, the rest the voice). Nothing while the row is off (the golden).
            {
                static bool was_on = false;
                static std::uint64_t voices = 0;
                static float last_clock = 0;
                static std::uint64_t told_voices = ~0ull;
                const bool on = r.boost_music && r.boost_music();
                if (!on) {
                    if (was_on) b3native::platform::set_music_boost(0, 0.0f);
                    was_on = false;
                } else {
                    was_on = true;
                    // B3_BOOST_MUSIC_TEST=1 (checks only: honoured with --strict): "boosting" held in a race that runs
                    static const bool test = strict && [] { const char* e = std::getenv("B3_BOOST_MUSIC_TEST"); return e && *e == '1'; }();
                    float target = 0;
                    const std::uint32_t ncars = b3host::load<std::uint32_t>(0x00522660u + 0x12AD1Cu);
                    const std::uint32_t car = ncars >= 1 && ncars <= 8 ? 0x00522660u + 0x12AD50u : 0u;   // (view 0's race car, in gWorld)
                    if (car >= 0x00100000u && car < 0x02000000u) {
                        const float clock = b3host::load<float>(car + 0x10CCu);
                        static std::uint64_t moved = 0;   // (the last VBlank it moved: a VBlank without a game update keeps it)
                        const std::uint64_t now = b3native::platform::vblank_count();
                        if (clock != last_clock) moved = now;
                        last_clock = clock;
                        const bool runs = now - moved < 10;
                        const bool boosting = b3host::load<std::uint8_t>(car + 0x118Cu + 0x52u) != 0;
                        target = runs && (boosting || test) ? 1.0f : 0.0f;
                    }
                    {   // the music's voices, every VBlank, with plain loads: the container's first sub-stream (as
                        // _rwaStreamContainerGetStreamPos walks it, while it plays: state 5) is the wave renderer node
                        // (link - 0x44, func_002A6320's), its state at +0x20
                        std::uint64_t mask = 0;
                        std::uint32_t st = 0;
                        auto ram = [](std::uint32_t a) { return a >= 0x00100000u && a < 0x02000000u; };
                        const std::uint32_t stream = b3host::load<std::uint32_t>(0x01E7A888u + 0xC0u);
                        const std::uint32_t rwa = ram(stream) ? b3host::load<std::uint32_t>(stream + 0x1CCu) : 0u;
                        if (ram(rwa) && b3host::load<std::uint32_t>(rwa + 0x104u + 8u) == 5u) {
                            const std::uint32_t cs = rwa + 0x104u, n = b3host::load<std::uint32_t>(rwa + 0x16Cu + 4u);
                            std::uint32_t link = 0;
                            if (n >= 1 && n <= 8) {
                                if (n >> 1) link = b3host::load<std::uint32_t>(cs + 0x20u);
                                else {
                                    link = b3host::load<std::uint32_t>(cs + 0x24u);
                                    for (std::uint32_t k = n - 1; k != 0 && ram(link); --k) link = b3host::load<std::uint32_t>(link + 4u);
                                }
                            }
                            const std::uint32_t node = ram(link) ? link - 0x44u : 0u;
                            st = ram(node) ? b3host::load<std::uint32_t>(node + 0x20u) : 0u;
                            const std::uint32_t feeds = ram(st) ? b3host::load<std::uint32_t>(st + 0x98u) : 0u, count = ram(st) ? b3host::load<std::uint32_t>(st + 0x9Cu) : 0u;
                            if (ram(feeds) && count >= 1 && count <= 8 && b3host::load<std::uint32_t>(st + 0xA0u) != 0)
                                for (std::uint32_t i = 0; i < count; ++i) {
                                    const std::uint8_t vn = b3host::load<std::uint8_t>(feeds + i * 0x130u + 0x60u + 0x30u + 0x2Eu);
                                    if (vn < 48) mask |= 1ull << (24u * (vn & 1u) + (vn >> 1));
                                }
                            else st = 0;
                        }
                        // a song change (another renderer) or other voices: the lift held at 0 for kHold VBlanks (it fades
                        // out over its release), so it never lifts voices that have just been given to something else
                        constexpr int kHold = 30;
                        static std::uint32_t last_st = 0;
                        static int hold = 0;
                        if (st != last_st || mask != voices) hold = kHold;
                        last_st = st;
                        voices = mask;
                        if (hold > 0) { --hold; target = 0; }
                        if (voices != told_voices) {
                            told_voices = voices;
                            std::printf("boost music: the music's SPU2 voices %012llx\n", static_cast<unsigned long long>(voices));
                            std::fflush(stdout);
                        }
                    }
                    static float told_target = 0;
                    static int told_changes = 0;
                    if (target != told_target && told_changes < 8) {   // (the log: the first changes)
                        ++told_changes;
                        std::printf("boost music: VBlank %llu: %s\n", static_cast<unsigned long long>(b3native::platform::vblank_count()),
                                    target > 0 ? "boosting: the music up" : "not boosting");
                        std::fflush(stdout);
                    }
                    told_target = target;
                    b3native::platform::set_music_boost(voices, target);
                }
            }
            static std::string last_trackroom_route;   // trackroom (below): the log's
            // trackroom (TRACK SHOWROOM, drawn only): a Single Event's track (CB3MenuChoices +0xE8, SELECT OPTIONS' Continue
            // copies it there, func_003C9340) as its route, "US_C2_V2" -> "US/C2_V2" (its GtID's text: CB3TrackList::
            // CreateTrackPathFromID 0x251AE0 builds the folder from the same three parts); plain loads. perfprefetch: with
            // TRACK SHOWROOM off the same route goes out marked prefetch-only (the renderer decodes the race's route ahead,
            // in a window; no room, nothing drawn). B3_ROUTE_PREFETCH=0: nothing while off, as before
            static const bool prefetch_off = [] { const char* e = std::getenv("B3_ROUTE_PREFETCH"); return e && e[0] == '0'; }();
            const bool showroom_on = r.track_showroom && r.track_showroom();
            if (showroom_on || !prefetch_off) {
                std::string route;
                // (Single Event's game type 1 and World Tour's 0: an event's track is there too once it is chosen; the
                // MULTIPLAYER games and the online game keep the garage)
                if (const std::int32_t gt = b3host::load<std::int32_t>(b3native::race_options_detail::kMenuChoices + 4u); gt == 1 || gt == 0) {
                    const std::string t = b3native::gtid_text(b3host::load<std::uint64_t>(b3native::race_options_detail::kMenuChoices + 0xE8u));
                    const auto up = [](char c) { return c >= 'A' && c <= 'Z'; };
                    const auto dig = [](char c) { return c >= '0' && c <= '9'; };
                    if (t.size() == 8 && up(t[0]) && up(t[1]) && t[2] == '_' && up(t[3]) && dig(t[4]) && t[5] == '_' && t[6] == 'V' && dig(t[7]))
                        route = t.substr(0, 2) + "/" + t.substr(3);
                }
                // (a test aid: $B3_TRACKROOM_TEST_ROUTE=<area>/<route>, e.g. EU/C1_V1: that route shown instead of the chosen
                // one, so a scripted run shows any track; the game's choice is left alone)
                static const char* test_route = std::getenv("B3_TRACKROOM_TEST_ROUTE");
                if (test_route && *test_route && !route.empty()) route = test_route;
                // the race's stage in the route's GAMEDATA.BGD: the GtID of the name at 0x0049BA40 (the one the LAPS row's
                // default reads the file by, GtIDCompress 0x21AEF0), compressed here from plain loads
                static std::uint64_t stage = 0;
                if (!stage && !route.empty()) {
                    std::string name;
                    for (b3host::gaddr a = 0x0049BA40u; a < 0x0049BA40u + 12u; ++a) {
                        const char c = char(b3host::load<std::uint8_t>(a));
                        if (!c) break;
                        name += c;
                    }
                    stage = b3native::gtid_compress(name);
                    if (showroom_on) std::printf("trackroom: TRACK SHOWROOM's stage \"%s\"\n", name.c_str());
                }
                if (route != last_trackroom_route && showroom_on) {
                    last_trackroom_route = route;
                    std::printf("trackroom: SELECT CAR's track %s\n", route.empty() ? "(none: the garage)" : route.c_str());
                    std::fflush(stdout);
                }
                // seamless: with it, whether the game's loading screen is up (the renderer's seamless race start)
                const bool seam_loading = b3native::loading_page_up(b3host::load<std::uint32_t>(b3native::kMenuCurrentPage));
                // prefetch2 (R6 plan step 2): MULTIPLAYER (game type 2) keeps the garage, but its race's route is known in
                // the menus too -- a race's track in +0xE8 once chosen (RequestTwoPlayerGameMode 0x30BFF0 takes it from
                // there); a party game's first crash stage in +0xF0 (RequestCrashPartyGameMode 0x30BE20 sets +0xE8 from it
                // only at the load), its GtID's text ending in the route ("1G020BEUC3V1": EU/C3_V1). Published for the
                // renderer's prefetch only (nothing drawn): its decode moves into the menus, as Single Event's. Read only.
                std::string mp_route;
                if (route.empty() && b3host::load<std::int32_t>(b3native::race_options_detail::kMenuChoices + 4u) == 2) {
                    const auto up = [](char c) { return c >= 'A' && c <= 'Z'; };
                    const auto dig = [](char c) { return c >= '0' && c <= '9'; };
                    const std::string t = b3native::gtid_text(b3host::load<std::uint64_t>(b3native::race_options_detail::kMenuChoices + 0xE8u));
                    if (t.size() == 8 && up(t[0]) && up(t[1]) && t[2] == '_' && up(t[3]) && dig(t[4]) && t[5] == '_' && t[6] == 'V' && dig(t[7])) {
                        mp_route = t.substr(0, 2) + "/" + t.substr(3);
                    } else {
                        const std::string f = b3native::gtid_text(b3host::load<std::uint64_t>(b3native::race_options_detail::kMenuChoices + 0xF0u));
                        if (f.size() >= 6) {
                            const std::string e = f.substr(f.size() - 6);   // <area><C|M|P><n>V<n>
                            if (up(e[0]) && up(e[1]) && up(e[2]) && dig(e[3]) && e[4] == 'V' && dig(e[5]))
                                mp_route = e.substr(0, 2) + "/" + e.substr(2, 2) + "_" + e.substr(4, 2);
                        }
                    }
                }
                if (!mp_route.empty() && !prefetch_off) b3gv_native::set_track_showroom(mp_route, 0, seam_loading, true);
                else b3gv_native::set_track_showroom(route, route.empty() ? 0 : stage, seam_loading, !showroom_on);
            } else {
                b3gv_native::set_track_showroom(std::string(), 0);
            }
            if (records_view) {   // records3 (records_view.h): RECORDS BOARD presses on the RECORDS page, its label
                int presses = 0;
                if (rplay) {
                    presses = g_live.records_presses;
                    g_live.records_presses = 0;
                } else if (r.records_presses) {
                    presses = r.records_presses();
                }
                for (int k = 0; k < presses; ++k)
                    if (records_view->press() && rrec) rrec->event(v, "records_board", records_view->shown().empty() ? "card" : records_view->shown());
                records_view->tick([](std::uint8_t opacity, const std::string& title, int boards) {
                    b3gv_native::set_records_board(opacity, title, boards);
                });
            }
            if (gearbox) {   // gearbox (gearbox.h): SHIFT UP / SHIFT DOWN on the VBlank grid, the gear for the HUD
                int up = 0, down = 0;
                if (rplay) {
                    up = g_live.shift_up, down = g_live.shift_down;
                    g_live.shift_up = g_live.shift_down = 0;
                } else if (r.shift_presses) {
                    up = r.shift_presses(1), down = r.shift_presses(0);
                }
                if ((up || down) && gearbox->manual()) {
                    if (rrec) rrec->event(v, "shift", "u" + std::to_string(up) + " d" + std::to_string(down));   // (each press: an event)
                    std::printf("native_play: VBlank %llu: gearbox: %d shift up, %d shift down (gear %d)\n",
                                static_cast<unsigned long long>(v), up, down, gearbox->gear());
                    std::fflush(stdout);
                    gearbox->press(up, down);
                }
                gearbox->end_vblank();
                const int g = gearbox->gear();
                static int gear_logged = -3, flag_logged = -2;
                if (g != gear_logged || gearbox->flag_now() != flag_logged) {
                    gear_logged = g;
                    flag_logged = gearbox->flag_now();
                    if (g >= -1 || flag_logged >= 0)
                        std::printf("native_play: VBlank %llu: gearbox: gear %d, manual flag %d\n", static_cast<unsigned long long>(v), g,
                                    flag_logged);
                }
                std::uint32_t col[8] = {};
                if (g >= -1) b3native::SingleEliminator::hud_colours(col);
                b3gv_native::set_gear(g, col);
            }
            if (!keys2.empty() && !rplay) {   // fe1: port 2's report for this VBlank (the same context as port 1's keys)
                pad2.set_driving(pad_driving);
                pad2.step(static_cast<float>(1.0 / hz));
                auto s2 = pad2.sample();
                series_apply(series2, s2, 1, v);   // carsel1
                b3native::platform::sif::set_pad_sample(1, s2.data());
                std::memcpy(port1.data(), s2.data(), 32);
                port1_set = true;
            }
            // photo mode (src/b3replay/photomode.h): the race's pause menu is up while its page's Update runs (each
            // frame it shows), within the last 8 VBlanks; the renderer allows photo mode only then. Read only.
            if (pc_menu && r.set_paused) {
                const std::uint64_t calls = pc_menu->pause_updates();
                if (calls != pause_seen) { pause_seen = calls; pause_vblank = v; }
                const bool paused = pause_seen != 0 && v - pause_vblank < 8;
                if (paused != game_paused) {
                    game_paused = paused;
                    r.set_paused(paused ? 1 : 0);
                    std::printf("native_play: VBlank %llu: pause menu %s\n", static_cast<unsigned long long>(v), paused ? "up" : "gone");
                    std::fflush(stdout);
                }
            }
            std::array<unsigned char, 32> s{};
            bool have = r.pad_sample(0, s.data(), static_cast<float>(1.0 / hz)) != 0;   // (also steps the key ramp)
            if (!replay_pad.empty()) { s = replay.at(v); have = true; }
            {   // rumble1: the acknowledging mode for the VBlanks from here, then the motors to the window's pads
                const bool want = !replay_pad.empty() ? replay.rumble_at(v)
                                  : rplay              ? replay_rumble
                                  : net                ? net_rumble   // online1: the host's, for the whole session
                                  : rumble_forced >= 0 ? rumble_forced == 1
                                                       : (r.rumble_mode && r.rumble_mode() != 0);
                if (rrec) rrec->setting(v, "rumble", want ? "1" : "0");   // replay1: the game sees the answers (kept on change)
                if (want != rumble_on) {
                    rumble_on = want;
                    rumble_ever = rumble_ever || want;
                    b3native::platform::sif::set_actuator_ack(want);
                    recorder.note_rumble(v, want);
                    std::printf("native_play: VBlank %llu: rumble %s\n", static_cast<unsigned long long>(v),
                                want ? "on (the pads' actuator requests acknowledged)" : "off (actuator requests left pending)");
                    std::fflush(stdout);
                }
                if (rumble_on && r.rumble)
                    for (int port = 0; port < 2; ++port) {
                        unsigned char small = 0, large = 0;
                        b3native::platform::sif::pad_motors(port, small, large);
                        if (!net) r.rumble(port, small, large);
                        else if (port == net->port) r.rumble(0, small, large);   // online1: this player's port to this window's pad
                    }
            }
            if (rplay) {   // replay1: the recorded ops of this VBlank; the window's pad only pauses (Start, an edge)
                if (viewer_pause) {
                    const bool start = have && !(s[0] & 0x08);   // Start: report byte 0 bit 3, active low (b3live pad_press)
                    if (start && !viewer_start_held) {
                        g_replay_paused.store(true);
                        std::printf("native_play: VBlank %llu: replay paused (Start again to go on)\n", static_cast<unsigned long long>(v));
                        std::fflush(stdout);
                        bool held = true;
                        while (!r.quit_requested() && !b3native::stop_signal::pending()) {
                            std::this_thread::sleep_for(std::chrono::milliseconds(20));
                            std::array<unsigned char, 32> w{};
                            const bool down = r.pad_sample(0, w.data(), 0.02f) != 0 && !(w[0] & 0x08);
                            if (down && !held) break;
                            held = down;
                        }
                        pacer.hold_ended(ns_of(clock::now()));   // the paused time does not count (as a focus hold)
                        // stutter: this VBlank's stamp was set before the pause: its poll comes after it
                        if (pace && pacer.on) b3gv_native::set_vblank_stamp(std::uint64_t(pacer.stamp_ns()));
                        rate_mark = clock::now();
                        g_replay_paused.store(false);
                        std::printf("native_play: replay goes on\n");
                        std::fflush(stdout);
                    }
                    viewer_start_held = start;
                }
                for (const auto& [port, on] : rplay->step(v)) {
                    b3native::platform::sif::set_pad_connected(int(port), on);
                    std::printf("native_play: VBlank %llu: port %u: a controller %s (replay)\n", static_cast<unsigned long long>(v), port + 1,
                                on ? "plugged in" : "pulled out");
                }
                if (rplay->present(1)) b3native::platform::sif::set_pad_sample(1, rplay->report(1).data());
                have = rplay->present(0);
                std::memcpy(s.data(), (have ? rplay->report(0) : neutral_report).data(), 32);
            }
            if (pc_menu && pc_menu->take_photo_request()) {   // photorow1: Confirm on the pause menu's PHOTO MODE row
                const bool entered = replay_pad.empty() && !rplay && r.photo_enter && r.photo_enter() != 0;
                std::printf("native_play: VBlank %llu: PHOTO MODE row %s\n", static_cast<unsigned long long>(v),
                            entered ? "confirmed: photo mode on" : "confirmed (photo mode did not start here)");
                std::fflush(stdout);
            }
            if (g_panel_opened) {   // online3: a popup opened at this VBlank (online_ui.h open_popup): the pad withheld
                g_panel_opened = false;
                page_hold.opened();
            }
            if (b3native::host_panel::opened_now()) page_hold.opened();   // (a host panel opened at this VBlank: the pad withheld, host_panel.h)
            if (pc_menu && pc_menu->take_open_request()) {
                // a replay feeds what the game saw (neutral while the page was open): the page itself is not reopened
                const bool opened = replay_pad.empty() && !rplay && r.settings_open && r.settings_open() != 0;
                if (opened) page_hold.opened();
                std::printf("native_play: VBlank %llu: SETTINGS %s\n", static_cast<unsigned long long>(v),
                            opened ? "opened" : replay_pad.empty() && !rplay ? "(this renderer has no page)" : "(replay: not opened)");
                std::fflush(stdout);
            }
            // withheld from the VBlank of the request until the page has closed and the pad is released (page_hold.h)
            const bool page_open = replay_pad.empty() && !rplay &&
                                   page_hold.step(r.settings_active && r.settings_active() != 0, have ? s.data() : nullptr);
            if (page_open != page_held) {
                page_held = page_open;
                std::printf("native_play: VBlank %llu: pad %s\n", static_cast<unsigned long long>(v),
                            page_open ? "withheld from the game (PC SETTINGS / photo mode)" : "back to the game");
                std::fflush(stdout);
            }
            if (page_open || online_holding()) { s = neutral; have = true; }   // (instant hub: no press reaches the hidden pages)
            for (; !rplay && next_test_plug < test_plugs.size() && due(test_plugs[next_test_plug].vblank, mo::Unit::kVblank) <= v; ++next_test_plug) {
                const TestPlug& tp = test_plugs[next_test_plug];   // (TEST ONLY: B3NATIVE_TEST_PAD_PLUG, above)
                b3native::platform::sif::set_pad_connected(tp.port, tp.on);
                if (!tp.on) b3native::platform::sif::set_pad_sample(tp.port, neutral.data());
                if (rrec) rrec->connect(v, static_cast<std::uint8_t>(tp.port), tp.on);
                std::printf("native_play: VBlank %llu: port %d: a controller %s (TEST ONLY: B3NATIVE_TEST_PAD_PLUG)\n",
                            static_cast<unsigned long long>(v), tp.port + 1, tp.on ? "put back" : "pulled out");
                std::fflush(stdout);
            }
            if (window_port2) {   // pad2: port 2 from the window's second gamepad (neutral while the page / photo mode hold input)
                std::array<unsigned char, 32> s2{};
                const bool p2 = r.pad_sample(1, s2.data(), static_cast<float>(1.0 / hz)) != 0;
                if (p2 != port2_plugged) {
                    port2_plugged = p2;
                    b3native::platform::sif::set_pad_connected(1, p2);
                    if (rrec) rrec->connect(v, 1, p2);
                    if (!p2) {
                        b3native::platform::sif::set_pad_sample(1, neutral.data());
                        port1 = neutral;
                        port1_set = true;
                    }
                    std::printf("native_play: VBlank %llu: port 2: a gamepad %s\n", static_cast<unsigned long long>(v),
                                p2 ? "plugged in (player 2)" : "pulled out");
                    std::fflush(stdout);
                }
                if (p2 && !page_open) series_apply(series2, s2, 1, v);   // carsel1
                if (p2) {
                    b3native::platform::sif::set_pad_sample(1, page_open ? neutral.data() : s2.data());
                    port1 = page_open ? neutral : s2;
                    port1_set = true;
                }
            }
            // carsel1: L1 / R1 on the car pages as Left / Right (the row on; a replay already holds them)
            if (have && replay_pad.empty() && !rplay && !page_open) series_apply(series1, s, 0, v);
            // gamemods1: START AT main menu presses Start on the title for the player (boot_boost.h; a replay holds it)
            if (have && replay_pad.empty() && !rplay && boot_boost.press_start()) s[0] = std::uint8_t(s[0] & ~0x08u);
            if (rplay) {   // extras: the recording's donor stores, on their VBlanks
                for (const auto& [at, donor] : g_live.demotes) b3host::store<std::uint64_t>(at, donor);
                g_live.demotes.clear();
            }
            if (!rplay && (extra_off.custom || extra_off.beta)) {   // extras: a remembered extra car of an off kind: its donor
                constexpr std::uint64_t kP8 = 6553600000000ull;   // 40^8: a GtID's class is its first four base-40 digits
                static const std::uint64_t kXcus = b3native::gtid_compress("XCUS") / kP8, kXbet = b3native::gtid_compress("XBET") / kP8;
                auto slot = [&](b3host::gaddr at) {
                    const std::uint64_t id = b3host::load<std::uint64_t>(at), cls = id / kP8;
                    if (!((cls == kXcus && extra_off.custom) || (cls == kXbet && extra_off.beta))) return;
                    std::uint64_t donor = b3native::gtid_compress("COMPCAR1");   // (a GtID: no slash)
                    for (const b3native::ExtraCar& c : extra_off.cars) if (c.id() == id) donor = c.donor_id();
                    b3host::store<std::uint64_t>(at, donor);
                    if (rrec) {   // the recording's event: playback stores the same on the same VBlank
                        char ev[48];
                        std::snprintf(ev, sizeof ev, "%08X:%016llX", unsigned(at), static_cast<unsigned long long>(donor));
                        rrec->event(v, "extra_demote", ev);
                    }
                    if (extra_off.demoted++ == 0)
                        std::printf("native_play: VBlank %llu: extras: a remembered %s car (%016llX, the class's digits %llu) with its "
                                    "series off races as its donor %016llX\n", static_cast<unsigned long long>(v), cls == kXcus ? "CUSTOM" : "BETA",
                                    static_cast<unsigned long long>(id), static_cast<unsigned long long>(cls), static_cast<unsigned long long>(donor));
                };
                slot(0x01E94EF8u);   // SELECT CAR's chosen car (extra_cars.h kSelectCarChosen)
                for (unsigned i = 0; i < 8; ++i) slot(0x01E900B0u + 0x80u + 8u * i);   // CB3MenuChoices' cars
            }
            // gamemods1: Select / L2 + R2 + Square on YOUR GARAGE opens the car viewer; a request is an event of the recording,
            // and playback opens it on the recording's requests only (car_viewer.h)
            if (rplay) {
                car_viewer.step(g_live.car_viewer_request);
                g_live.car_viewer_request = false;
            } else if (!extra_on(b3settings::kExtraCarViewer, "B3NATIVE_CAR_VIEWER")) {   // extras: CAR VIEWER off: never opened
                car_viewer.step(false);
            } else if (car_viewer.pad(have ? s.data() : nullptr) && rrec) {
                rrec->event(v, "car_viewer", "1");
            }
            b3native::platform::online_set_racing(pad_driving);
            if (pad_driving) g_online_drove_since_menu = true;
            else if (!loading && (b3host::load<std::uint32_t>(b3native::kMenuCurrentPage) & 0x01FFFFFFu) == 0x01E98490u) g_online_drove_since_menu = false;   // (the room: a new race's load comes next)
            if (pad_driving && g_online_ui) g_online_ui->note_race();   // (the post-race transit only after an online race)   // (online: friends see IN A GAME; no invite popup queued meanwhile)
            // mac5: the mouse's presses in the menus (none while driving; a replay already holds them), the menus record
            if (menu_mouse) {
                if (rplay) menu_mouse->feed_text(rplay->text(v));   // replay1
                if (const auto* rec = menu_mouse->vblank(v, pad_driving, page_open, have && replay_pad.empty() && !rplay ? s.data() : nullptr))
                    b3gv_native::set_menu_record(*rec);
                if (rrec) rrec->text(v, menu_mouse->taken());
            }
            {   // roominput (phase B): the online ROOM takes its own buttons -- Cross, Circle, Triangle, R1, Square (the pad's,
                // the keys bound to them, the mouse's clicks on its key strip) -- off the report the game gets: each press goes to
                // online_ui (room_pad), the hidden room page never sees it. Edges (active low, byte 1); a button already held
                // when the ROOM came up does not count (the press that left car select)
                static std::uint8_t room_prev = 0xFF;
                const std::uint8_t b1 = have ? s[1] : std::uint8_t(0xFF);
                static std::uint8_t room_prev0 = 0xFF;
                const std::uint8_t b0 = have ? s[0] : std::uint8_t(0xFF);
                // (heldkey: as the ROOM takes the pad -- it opens, or a popup of ours over it closes -- a button already down
                //  counts as held, not pressed: let go first. Without it a frame with no report (the pad with our popup) left
                //  room_prev released, and the Cross still down from the popup's or car select's press opened a player's card)
                static bool room_was = false;
                const bool room_takes = have && g_online_ui && online_play && g_online_ui->room_takes_pad();
                if (room_takes && !room_was) {
                    room_prev = b1;
                    room_prev0 = b0;
                }
                room_was = room_takes;
                if (room_takes) {
                    const std::uint8_t down = static_cast<std::uint8_t>(~b1 & room_prev), down0 = static_cast<std::uint8_t>(~b0 & room_prev0);
                    static const struct { std::uint8_t bit; b3native::OnlineUi::RoomPad k; } kRoomButtons[] = {
                        {0x40, b3native::OnlineUi::kRoomCross}, {0x20, b3native::OnlineUi::kRoomCircle}, {0x10, b3native::OnlineUi::kRoomTriangle},
                        {0x08, b3native::OnlineUi::kRoomR1}, {0x80, b3native::OnlineUi::kRoomSquare}};
                    static const struct { std::uint8_t bit; b3native::OnlineUi::RoomPad k; } kRoomButtons0[] = {
                        {0x10, b3native::OnlineUi::kRoomUp}, {0x40, b3native::OnlineUi::kRoomDown}, {0x08, b3native::OnlineUi::kRoomStart}};
                    bool acted = false;   // (one a VBlank: the first may open a popup, which takes the rest)
                    for (const auto& rb : kRoomButtons)
                        if (!acted && (down & rb.bit)) { g_online_ui->room_pad(rb.k); acted = true; }
                    for (const auto& rb : kRoomButtons0)
                        if (!acted && (down0 & rb.bit)) { g_online_ui->room_pad(rb.k); acted = true; }
                    std::memcpy(s.data(), neutral.data(), 32);   // (the page gets nothing: no press, no d-pad, no stick)
                }
                room_prev = b1;
                room_prev0 = b0;
            }
            if (net) {   // twoplayer review (checks): B3NATIVE_TWO_PLAYER_TEST_STALL=<VBlank>:<ms>[:<count>] -- this copy's game thread
                         // stopped there (tidy160: and on each of the <count> VBlanks after it, 1 when left out: the slow peer)
                static const std::tuple<std::uint64_t, int, int> stall = [] {
                    const char* e = std::getenv("B3NATIVE_TWO_PLAYER_TEST_STALL");
                    const char* c = e ? std::strchr(e, ':') : nullptr;
                    const char* c2 = c ? std::strchr(c + 1, ':') : nullptr;
                    return c ? std::tuple<std::uint64_t, int, int>{std::strtoull(e, nullptr, 10), std::atoi(c + 1), c2 ? std::max(1, std::atoi(c2 + 1)) : 1}
                             : std::tuple<std::uint64_t, int, int>{0, 0, 0};
                }();
                if (std::get<1>(stall) > 0 && v >= std::get<0>(stall) && v < std::get<0>(stall) + std::uint64_t(std::get<2>(stall))) {
                    std::printf("native_play: online: VBlank %llu: a stall of %d ms (check)\n", static_cast<unsigned long long>(v), std::get<1>(stall));
                    std::fflush(stdout);
                    std::this_thread::sleep_for(std::chrono::milliseconds(std::get<1>(stall)));
                }
            }
            if (net && two_player_menu.leave_agreed()) {   // twoplayer: both games said Yes to leaving, on the same VBlank: ended here
                net_end = "left to go online";
                std::printf("native_play: online: VBlank %llu: the session ended: both games agreed to leave it (main menu ONLINE)\n",
                            static_cast<unsigned long long>(v));
                std::fflush(stdout);
                end_reason = "online: " + net_end;
                throw PlayEnd(end_reason);
            }
            if (net) {   // online1 (docs/online.md): this player's report out for VBlank v + delay, then v with both players'
                b3net::Peer& peer = *net->peer;
                b3net::Record mine;
                mine.absent = !have;
                if (have) std::memcpy(mine.report.data(), s.data(), 32);
                if (net->port == 1 && mine.absent) {   // port 2 is a controller connected from the start (as --keys2's)
                    mine.absent = false;
                    std::memcpy(mine.report.data(), neutral.data(), 32);
                }
                const std::uint32_t f = static_cast<std::uint32_t>(v);
                const bool check = v % peer.config().check_every == 0;
                peer.submit(f, mine, check ? std::optional<std::uint64_t>(net_cross_release ? b3native::net::behaviour_state_hash()
                                                                                              : b3native::net::state_hash())
                                           : std::nullopt);
                const bool ready = peer.await(f);
                g_stall_panel.done();   // (tidy160: the wait's panel, if one opened)
                {   // tidy160: the other player's game running slowly (slow_notice.h) -- the toast's box on the copy that
                    // waits, faded in and out; drawn only, the session goes on (slowfix: the session's own state, g_slow_notice)
                    b3native::SlowNotice& slow = g_slow_notice;
                    const bool load = b3native::loading_page_up(b3host::load<std::uint32_t>(b3native::kMenuCurrentPage));
                    const double now_ms = std::chrono::duration<double, std::milli>(clock::now().time_since_epoch()).count();
                    const bool was = slow.on();
                    const bool on = slow.frame(now_ms, slow.waited_from_total(peer.stats().stall_ms), load);
                    if (on != was) {
                        std::printf("native_play: online: VBlank %llu: the other player's game %s\n", static_cast<unsigned long long>(v),
                                    on ? "is running slowly: the notice shown" : "keeps up again: the notice gone");
                        std::fflush(stdout);
                    }
                    if (on || slow.shown()) {
                        const int shown = slow.fade();
                        const std::string lang = b3native::platform::disc::language_text();
                        namespace ot = b3native::online_texts;
                        b3gv_native::set_achievement(std::uint8_t(shown), shown == 0 ? std::string()
                            : b3native::online_screens::upper(ot::online_text(ot::kTwoPlayerTitle, lang)) + "|" +
                              b3native::pc_menu_detail::port_text("THE OTHER PLAYER'S GAME IS RUNNING SLOWLY", lang));
                    }
                }
                if (const auto d = peer.desync()) {
                    std::printf("native_play: online: VBlank %llu: DESYNC: the game state at VBlank %llu differs from the other player's "
                                "(ours %016llx, theirs %016llx; the last equal check: VBlank %llu)\n",
                                static_cast<unsigned long long>(v), static_cast<unsigned long long>(*d),
                                static_cast<unsigned long long>(peer.ours_at_desync()), static_cast<unsigned long long>(peer.theirs_at_desync()),
                                static_cast<unsigned long long>(peer.stats().last_equal));
                    std::fflush(stdout);
                    net_end = "desync at VBlank " + std::to_string(*d);
                    end_reason = "online: the two games differ (" + net_end + ")";
                    throw PlayEnd(end_reason);
                }
                // (the other player gone: this side runs on while its inputs last, so both reach the same end)
                if (!ready || peer.state() == b3net::Peer::State::kError) {
                    net_end = peer.state() == b3net::Peer::State::kLeft ? "the other player left (" + peer.reason() + ")" : peer.reason();
                    std::printf("native_play: online: VBlank %llu: the session ended: %s\n", static_cast<unsigned long long>(v), net_end.c_str());
                    std::fflush(stdout);
                    end_reason = "online: " + net_end;
                    throw PlayEnd(end_reason);
                }
                b3net::Record p1 = peer.input(f, 0), p2 = peer.input(f, 1);
                peer.consumed(f);
                if (net_desync_at && v == net_desync_at) {   // tests: the other player's Cross flipped, this side only
                    b3net::Record& other = net->port == 0 ? p2 : p1;
                    if (other.absent) { other.absent = false; std::memcpy(other.report.data(), neutral.data(), 32); }
                    other.report[1] ^= 0x40;
                    std::printf("native_play: online: VBlank %llu: B3NATIVE_NET_DESYNC: the other player's Cross flipped on this side\n",
                                static_cast<unsigned long long>(v));
                }
                have = !p1.absent;
                if (have) std::memcpy(s.data(), p1.report.data(), 32);
                if (!p2.absent) {
                    b3native::platform::sif::set_pad_sample(1, p2.report.data());
                    std::memcpy(port1.data(), p2.report.data(), 32);
                    port1_set = true;
                }
            }
            if (rrec) {   // replay1: what both ports were given this VBlank
                rrec->sample(v, 0, have ? s.data() : nullptr);
                rrec->sample(v, 1, port1_set ? port1.data() : nullptr);
                // media1: at each checkpoint the recording so far to the file (this VBlank's ops all taken: it plays to here)
                if (rstream && v > 0 && v % check_every == 0) rstream->checkpoint(rrec->replay(), v);   // (encoded on the writer's thread)
            }
            if (skip.session_apply()) {   // eu2p (session_movies.h): a film the other copy has another file of
                std::printf("native_play: VBlank %llu: online: a film the other copy plays at another length ended as it started (%s)\n",
                            static_cast<unsigned long long>(v), "session_movies.h");
                std::fflush(stdout);
            }
            // gamemods1: START AT (boot_boost.h): the intro's films end as they start, through the skip's own Abort
            if (skip.skippable() && boot_boost.skip_films() && skip.abort_now()) {   // (the setting read at the first film)
                std::printf("native_play: VBlank %llu: START AT: the intro film ended (CGtVideoDecoder::Abort)\n", static_cast<unsigned long long>(v));
                std::fflush(stdout);
            }
            if (have) {
                recorder.put(v, s);
                if (skip.apply(s.data())) {
                    std::printf("native_play: VBlank %llu: movie skipped (CGtVideoDecoder::Abort on 0x%08X)\n",
                                static_cast<unsigned long long>(v), b3native::MovieSkip::kDecoder);
                    std::fflush(stdout);
                }
                // mac5: the skip hint's opacity for the renderer (drawn only; the report is not changed)
                const std::uint8_t hint = hint_fade.step(skip.skippable(), s.data());
                b3gv_native::set_skip_hint(hint);
                if ((hint != 0) != hint_shown) {
                    hint_shown = hint != 0;
                    std::printf("native_play: VBlank %llu: skip hint %s\n", static_cast<unsigned long long>(v), hint_shown ? "shown" : "hidden");
                    std::fflush(stdout);
                }
                if (replay_view) replay_view->note_pad(s.data());   // replayview: a choice on a results page (REPLAY waits)
                b3native::platform::sif::set_pad_sample(0, s.data());
                ++pad.set;
                g_pad_input = s != neutral;
                if (s != neutral) {
                    if (!pad.non_neutral++) { pad.first_non_neutral = v; pad.first_bytes = s; }
                }
                if (s != pad.last) ++pad.changes;
                pad.last = s;
            }
            // twoplayer: TWO-PLAYER MODES' go (online_ui.h): this run ends as APPLY AND RESTART's, the game starts again in the session
            if (!g_restart.load() && b3native::g_two_player_restart) {
                g_restart.store(true);
                g_restart_boot_to = b3native::g_two_player_boot_to;
                std::printf("native_play: VBlank %llu: TWO-PLAYER MODES: the game ends and starts again in the session\n", static_cast<unsigned long long>(v));
                std::fflush(stdout);
            }
            // nextstart: PC SETTINGS' APPLY AND RESTART (relaunch.h): this run ends as QUIT GAME's, then the game starts again
            if (!g_restart.load() && r.restart_requested && r.restart_requested() != 0) {
                g_restart.store(true);
                g_restart_boot_to = r.boot_to ? r.boot_to() : 0;
                std::printf("native_play: VBlank %llu: APPLY AND RESTART: the game ends and starts again\n", static_cast<unsigned long long>(v));
                std::fflush(stdout);
            }
            if (const char* quit = b3native::stop_signal::pending() ? b3native::stop_signal::name(b3native::stop_signal::pending())
                                   : r.quit_requested() ? "the window was closed" : pc_menu && pc_menu->quit_requested() ? "QUIT GAME"
                                   : g_restart.load() ? "RESTART" : nullptr) {
                // fsrobust: a save the game is writing (it spans many VBlanks) finishes and settles first, up to 5 s:
                // the card is not cut in the middle of a save
                b3native::save::ProfileCard* card = b3native::platform::sif::save_profile_card();
                if (card && card->writing() && (!quit_hold_from || v < quit_hold_from + 300)) {
                    if (!quit_hold_from) {
                        quit_hold_from = v;
                        std::printf("native_play: VBlank %llu: %s while the game is saving: the save finishes first\n", static_cast<unsigned long long>(v), quit);
                        std::fflush(stdout);
                    }
                } else {
                    end_reason = quit;
                    throw PlayEnd(end_reason);
                }
            }
            if (quit_after > 0 && std::chrono::duration<double>(clock::now() - start).count() >= quit_after) {
                end_reason = "--quit-after";
                throw PlayEnd(end_reason);
            }
        });

        // crt0 as host code (native_boot's order): _InitSys, FlushCache(0), main(argc 0, argv[0] NULL), exit
        std::string outcome;
        bool clean = false;
        // nofallback1: the stop path (above, at stop_text): what the log, the window and the message box say
        auto stop_missing = [&](b3host::gaddr a) {
            const b3host::FunctionInfo* fi = b3host::function_at(a);
            const std::string name = fi ? std::string(fi->name) : b3host::describe_function(a);
            const std::string fn = hex32(a) + " " + name;
            std::printf("native_play: STOPPED: the game called %s, which has no native code in this build (%s). The game "
                        "stops here; this is a bug in the port. A bug report (F10 in the game window, or \"Make a bug report\" "
                        "in the launcher) holds this log\n",
                        (hex32(a) + " " + b3host::describe_function(a)).c_str(),
                        B3_NATIVE_FALLBACK ? "--strict: no fallback" : "and no fallback to the original PS2 code");
            std::fflush(stdout);
            // (langfix: the box short, in the player's LANGUAGE; the function is in the log, written above)
            const std::string error = "no native code in this build for " + fn;   // (the error as the log says it: English)
            const std::string lang = box_language(true);
            stop_title = b3native::start_word(b3native::StartWord::kTitleStopped, lang);
            stop_text = stop_box_text(lang, error, {});
            if (!run_state_path.empty()) {   // the state the renderer wrote at the start (running), kept as a crash leaves it
                stop_state = b3settings::load_run_state(b3mod::path_utf8(run_state_path));
                stop_state.running = true;
                stop_state_path = run_state_path;
            }
            if (r.game_stopped) r.game_stopped(fn.c_str());   // the window: held with the message until it is closed
        };
        // robust: the game ended on an error (an exception out of the game's code): the log says so, a message box after
        // the window, and the run marked as not ended cleanly (safe mode after two such runs: the next start without mods)
        auto stop_error = [&](const std::string& what) {
            std::printf("native_play: the game stopped on an error: %s\n", what.c_str());
            std::fflush(stdout);
            const std::string lang = box_language(true);
            stop_title = b3native::start_word(b3native::StartWord::kTitleStopped, lang);
            stop_text = stop_box_text(lang, what, mod_ids.empty() ? std::string() : b3native::start_word_f(b3native::StartWord::kStopModsNote, lang, {mod_ids}));
            if (!run_state_path.empty()) {
                stop_state = run_start_state;
                stop_state_path = run_state_path;
            }
        };
        auto run = [&](const char* what, b3host::gaddr fn, b3host::CallArgs a) {
            a.sp = nb->stack_pointer();
            b3host::CallResult res;
            try {
                nb->run(fn, a, res);
                outcome = std::string(what) + ": returned (v0 " + hex32(res.v0.w[0]) + ")";
                return true;
            } catch (const PlayEnd& e) {
                outcome = std::string(what) + ": ended (" + e.what() + ")";
                clean = true;
            } catch (const b3native::platform::VBlankLimit& e) {
                outcome = std::string(what) + ": ended (" + e.what() + ")";
                clean = true;
                if (std::getenv("B3NATIVE_HEAP_REPORT")) {   // jpdisc: the malloc heap's room (sbrk's heap_ptr.39, newlib's
                    // max_sbrked_mem, from the heap's start: the US program's end, or past the Japanese disc's fonts)
                    const std::uint32_t ptr = b3host::load<std::uint32_t>(0x00484154u);
                    const std::uint64_t peak = b3host::load<std::uint64_t>(0x00487B18u);
                    std::printf("native_play: heap: sbrk at %08X, the most ever sbrk'd %llu bytes, %d bytes left before EndOfHeap 01FFFD60\n",
                                ptr, static_cast<unsigned long long>(peak), int(0x01FFFD60u - ptr));
                }
            } catch (const b3native::platform::NativeExit& e) {
                outcome = std::string(what) + ": program ended (" + e.what() + ")";
                clean = true;
            } catch (const b3host::MissingNative& e) {
                outcome = std::string(what) + ": MISSING " + e.what();
                stop_missing(e.address);
            } catch (const std::exception& e) {
                outcome = std::string(what) + ": ERROR " + e.what();
                stop_error(e.what());
            }
            return false;
        };
        const bool booted = run("_InitSys", 0x00115108u, args_of({})) && run("FlushCache(0)", 0x0010C0A0u, args_of({0}));
        if (booted) {
            const std::uint32_t argc_word = b3host::load<std::uint32_t>(0x01D9CE80u);
            if (run("main", 0x0012EB30u, args_of({argc_word, 0x01D9CE84u}))) clean = run("exit", 0x001213B8u, args_of({0})) || clean;
        }
        game_exiting = true;   // robust: from here a slow end (a save on a slow disk) is no hang
        if (g_test_stop.kind == "slowquit") {   // (the checks: the window gone, the game still on its way out)
            std::printf("native_play: TEST: the window closed; the way out takes %llu ms more\n", static_cast<unsigned long long>(g_test_stop.at));
            std::fflush(stdout);
            r.close(5000);
            std::this_thread::sleep_for(std::chrono::milliseconds(g_test_stop.at));
        }
        b3native::platform::drain_sound_at_exit();   // soundc: a mixing thread's last VBlank of frames to the sink
        // save1: a save the game made in its last second (a replay's throwaway card: nothing written, kept or told)
        save_exit_text = b3native::platform::sif::save_card_flush(replay_in.has_value());
        if (code_mods && clean) code_mods->shutdown();   // sdk2b: on_shutdown (a normal end only)
        if (net) {   // online1: the other player may still need this side's last frames; then goodbye and the summary
            if (g_slow_notice.shown()) {   // slowfix: the "running slowly" notice down, whatever ended the session (the other
                // left, a desync, an error, both left, the window closed): never left over on the next screen
                b3gv_native::set_achievement(0, std::string());
                std::printf("native_play: online: the session ended with the \"running slowly\" notice up: taken down\n");
            }
            g_slow_notice.start();
            b3net::Peer& peer = *net->peer;
            peer.finish(end_reason.empty() ? outcome : end_reason, 5000);
            if (net->sim)   // (a simulated late network still holds datagrams)
                for (int k = 0; k < 200 && net->sim->in_flight() > 0; ++k) net->sim->wait(5);
            const b3net::Stats& st = peer.stats();
            std::printf("native_play: online: %llu VBlanks in lockstep as player %d, input delay %u; %llu stalls (%.0f ms in all, the longest "
                        "%.1f ms); %llu datagrams sent (%llu repeats), %llu received (%llu bad, %llu records seen again); %llu state checks "
                        "compared, %s\n",
                        static_cast<unsigned long long>(b3native::platform::vblank_count()), net->port + 1, peer.config().delay,
                        static_cast<unsigned long long>(st.stalls), st.stall_ms, st.max_stall_ms, static_cast<unsigned long long>(st.sent),
                        static_cast<unsigned long long>(st.resent), static_cast<unsigned long long>(st.received),
                        static_cast<unsigned long long>(st.bad), static_cast<unsigned long long>(st.duplicates + st.old),
                        static_cast<unsigned long long>(st.checks),
                        peer.desync() ? ("DESYNC at VBlank " + std::to_string(*peer.desync()) + " (the last equal: VBlank " +
                                         std::to_string(st.last_equal) + ")").c_str()
                                      : ("all equal (the last: VBlank " + std::to_string(st.last_equal) + ")").c_str());
            if (net->sim)
                std::printf("native_play: online: simulated network %s: %llu of %llu datagrams dropped, %llu sent twice\n", net_opt.sim.c_str(),
                            static_cast<unsigned long long>(net->sim->dropped()), static_cast<unsigned long long>(net->sim->sent()),
                            static_cast<unsigned long long>(net->sim->duplicated()));
            if (!net_end.empty()) std::printf("native_play: online: the session ended: %s\n", net_end.c_str());
            // twoplayer: the session ended (the other player left, the link lost, the games parted): a normal start
            // again, on the player's own save, the reason said there (the window closed or QUIT GAME here: just the end)
            if (tp_args.on() && !net_end.empty() && !(r.quit_requested && r.quit_requested() != 0) && !(pc_menu && pc_menu->quit_requested())) {
                b3native::twoplayer::session_env::restore();   // (the player's own saves, both views, online as it was)
                b3native::twoplayer::session_env::drop_root();
                const char* nr = std::getenv("B3NATIVE_TWO_PLAYER_NO_RELAUNCH");
                if (!(nr && *nr == '1')) {
                    const char* bt = std::getenv("B3NATIVE_BOOT_TO");
                    // (left to go online: player 1's ONLINE -- this copy's to the ONLINE page, the other's "the other player left")
                    b3io::setenv("B3NATIVE_TWO_PLAYER_NOTE", net_end == "left to go online" ? (net->port == 0 ? "go:online" : "end:left")
                                                             : net_end.rfind("desync", 0) == 0 ? "end:desync"
                                                             : net_end.rfind("the other player left", 0) == 0 ? "end:left" : "end:lost");
                    g_restart.store(true);
                    g_restart_boot_to = bt && *bt ? std::atoi(bt) : 1;
                    b3native::g_two_player_restart = false;
                }
            }
            std::fflush(stdout);
        }
        const double secs = std::chrono::duration<double>(clock::now() - start).count();
        const std::uint64_t vbl = b3native::platform::vblank_count();
        if (rstream) {   // media1: the last checkpoint's write done before the whole file goes over it
            rstream->stop();
            if (const std::string e = rstream->error(); !e.empty()) std::fprintf(stderr, "native_play: replay: a checkpoint's file: %s\n", e.c_str());
        }
        if (rrec) {   // replay1: the session's replay file
            b3native::replay::Replay& out = rrec->replay();
            out.vblanks = vbl;
            out.info.emplace_back("end", end_reason.empty() ? outcome : end_reason);
            out.info.emplace_back("length", b3native::replay::format_length(vbl));
            out.info.emplace_back("driving", std::to_string(drive_starts) + " stretches, " + b3native::replay::format_length(drive_vblanks));
            std::string why;
            if (b3native::replay::write_file(replay_out, out, &why)) {
                std::error_code ec;
                std::printf("native_play: replay: %zu pad ops, %zu typed, %zu settings, %zu checkpoints to VBlank %llu (%s) written to %s (%llu bytes)\n",
                            out.pads.size(), out.text.size(), out.settings.size(), out.checks.size(), static_cast<unsigned long long>(vbl),
                            b3native::replay::format_length(vbl).c_str(), replay_out.string().c_str(),
                            static_cast<unsigned long long>(std::filesystem::file_size(replay_out, ec)));
                if (replay_auto)
                    if (const int gone = b3native::replay::rotate(replay_out.parent_path()); gone > 0)
                        std::printf("native_play: replay: %d older recordings removed (the newest %d kept)\n", gone, b3native::replay::kKeepRecorded);
            } else {
                std::fprintf(stderr, "native_play: replay: not written: %s\n", why.c_str());
            }
        }
        if (rplay)
            std::printf("native_play: replay: %llu of %llu checkpoints matched; %s\n", static_cast<unsigned long long>(checks_ok),
                        static_cast<unsigned long long>(checks_seen),
                        replay_parted ? ("it parted from the recording at VBlank " + std::to_string(replay_parted) + " (" +
                                         b3native::replay::format_length(replay_parted) + ")").c_str()
                                      : "it played as recorded");
        if (recorder.is_open()) {
            std::printf("native_play: pad recording: %llu changes to VBlank %llu (%s)\n",
                        static_cast<unsigned long long>(recorder.changes()), static_cast<unsigned long long>(vbl), record_pad.c_str());
            recorder.close(vbl);
        }
        if (traffic_check && (traffic_check->counts().checks || traffic_check->counts().records_skipped || traffic_check->counts().chains ||
                              traffic_check->counts().player_traffic_crashes || traffic_check->counts().player_wreck_crashes)) {
            const auto& tc = traffic_check->counts();   // trafficcheck
            std::printf("native_play: traffic_check: %llu checks (%llu of them wrecks, %llu shunts), %llu wrecks of checked cars' chains, %llu trick shots, %llu skill shots, %llu extreme shots, %llu takedowns "
                        "credited, %llu own-wreck touches spared; %llu chains, %llu signs; %llu wrecks cleared, %llu no crash's cleared, %llu hits not "
                        "checked (wreck slots full); records calls emptied %llu, profile counts refused %llu; player crashes on "
                        "traffic %llu, on wrecks %llu\n",
                        static_cast<unsigned long long>(tc.checks), static_cast<unsigned long long>(tc.wreck_checks),
                        static_cast<unsigned long long>(tc.shunt_checks), static_cast<unsigned long long>(tc.chain_owned),
                        static_cast<unsigned long long>(tc.trick_shots),
                        static_cast<unsigned long long>(tc.skill_shots), static_cast<unsigned long long>(tc.extreme_shots),
                        static_cast<unsigned long long>(tc.takedowns), static_cast<unsigned long long>(tc.own_touches),
                        static_cast<unsigned long long>(tc.chains), static_cast<unsigned long long>(tc.signs),
                        static_cast<unsigned long long>(tc.wrecks_cleared), static_cast<unsigned long long>(tc.orphans_cleared),
                        static_cast<unsigned long long>(tc.not_checked_pool),
                        static_cast<unsigned long long>(tc.records_skipped), static_cast<unsigned long long>(tc.profile_skipped),
                        static_cast<unsigned long long>(tc.player_traffic_crashes), static_cast<unsigned long long>(tc.player_wreck_crashes));
        }
        if (game_options && (game_options->counts().steering || game_options->counts().armed || game_options->counts().records_skipped ||
                             game_options->counts().profile_skipped)) {   // gameopts
            const auto& gc = game_options->counts();
            std::printf("native_play: game_options: steering negated %llu times; Crashbreaker armed %llu, fired %llu; records calls "
                        "emptied %llu, profile counts refused %llu\n", static_cast<unsigned long long>(gc.steering),
                        static_cast<unsigned long long>(gc.armed), static_cast<unsigned long long>(gc.fired),
                        static_cast<unsigned long long>(gc.records_skipped), static_cast<unsigned long long>(gc.profile_skipped));
        }
        if (traffic_boom && (traffic_boom->counts().heavier || traffic_boom->counts().blasts || traffic_boom->counts().tiers)) {   // trafficboom
            const auto& tc = traffic_boom->counts();
            std::printf("native_play: traffic_explosions: %llu wrecks made heavier; %llu blasts (%llu big) of %llu queued, %llu capped; "
                        "%llu race cars caught, %llu takedowns; %llu Crashbreaker tiers\n", static_cast<unsigned long long>(tc.heavier),
                        static_cast<unsigned long long>(tc.blasts), static_cast<unsigned long long>(tc.big), static_cast<unsigned long long>(tc.queued),
                        static_cast<unsigned long long>(tc.capped), static_cast<unsigned long long>(tc.rivals_caught),
                        static_cast<unsigned long long>(tc.takedowns), static_cast<unsigned long long>(tc.tiers));
        }
        if (ai_options) ai_options->log_counts("the run");   // aiopts (B3_AI_OPTIONS_LOG=1)
        if (wreck_slots && wreck_slots->released())   // wreckguard
            std::printf("native_play: wreck_slots: %llu wrecks released with the 64 crashed-traffic slots (nearly) all in use\n",
                        static_cast<unsigned long long>(wreck_slots->released()));
        if (party) {   // party1
            const auto& pc = party->counts();
            if (pc.gravity_swaps || pc.wheels_kept || pc.moon_frames || pc.crashes || pc.ai_toggles || pc.kamikaze_calls || pc.traffic_induced)
                std::printf("native_play: party_modes: AI gravity swaps %llu, AI wheel contacts kept %llu, flips spared %llu, flips blown %llu, "
                            "moon jump frames %llu, crashes on demand %llu, AI driver toggles %llu, kamikaze traffic "
                            "calls %llu; traffic crashes induced %llu (by KAMIKAZE TRAFFIC %llu)\n", static_cast<unsigned long long>(pc.gravity_swaps), static_cast<unsigned long long>(pc.wheels_kept),
                            static_cast<unsigned long long>(pc.flips_spared), static_cast<unsigned long long>(pc.flips_blown),
                            static_cast<unsigned long long>(pc.moon_frames),
                            static_cast<unsigned long long>(pc.crashes), static_cast<unsigned long long>(pc.ai_toggles),
                            static_cast<unsigned long long>(pc.kamikaze_calls), static_cast<unsigned long long>(pc.traffic_induced),
                            static_cast<unsigned long long>(pc.kamikaze_induced));
        }
        std::printf("native_play: movie skip %s: %llu movies skipped; %llu movies started, %llu of them menu backgrounds (TRACKS, not skippable)\n",
                    movie_skip_on ? "on" : "off (--no-movie-skip)", static_cast<unsigned long long>(skip.skips()),
                    static_cast<unsigned long long>(skip.prepares()), static_cast<unsigned long long>(skip.exempt_prepares()));
        std::printf("native_play: %s\n", outcome.c_str());
        std::printf("native_play: %llu VBlanks in %.2f s wall (%.2f per s; %s%llu resyncs when behind)\n",
                    static_cast<unsigned long long>(vbl), secs, secs > 0 ? vbl / secs : 0.0, pace ? "" : "unpaced, ",
                    static_cast<unsigned long long>(pacer.resyncs));
        if (behind_times) {   // slowcpu
            if (behind.behind) behind_s += std::chrono::duration<double>(clock::now() - behind_since).count();
            std::printf("native_play: the game fell behind real time %llu times, %.1f s in all (the renderer held to 60 meanwhile)\n",
                        static_cast<unsigned long long>(behind_times), behind_s);
        }
        if (pace)   // stutter
            std::printf("native_play: stalls: %llu times the game thread fell more than 2 VBlanks behind its schedule (the most %.1f ms); the sound ran dry %llu times (the game late; fast loads' silence not counted)\n",
                        static_cast<unsigned long long>(stall_count), stall_max_ms, audio_late_seen);
        if (feed_waits)   // trafmem
            std::printf("native_play: %llu waits for the renderer's shots (its feed full), %.1f s in all\n", static_cast<unsigned long long>(feed_waits),
                        feed_wait_ms / 1000.0);
        std::printf("native_play: idle skip %s: %llu busy-wait passes jumped to the next event\n", idle_skip ? "on" : "off (--no-idle-skip)",
                    static_cast<unsigned long long>(idle_skips));
        std::printf("native_play: pad: %llu reports set, %llu not neutral, %llu changes",
                    static_cast<unsigned long long>(pad.set), static_cast<unsigned long long>(pad.non_neutral),
                    static_cast<unsigned long long>(pad.changes));
        if (pad.non_neutral) {
            std::printf("; first at VBlank %llu:", static_cast<unsigned long long>(pad.first_non_neutral));
            for (int i = 0; i < 18; ++i) std::printf(" %02X", pad.first_bytes[i]);
        }
        std::printf("\n");
        std::printf("native_play: sound: %llu frames mixed (%.2f s of 48 kHz), %llu audible, peak %d%s\n", static_cast<unsigned long long>(sink.frames),
                    sink.frames / 48000.0, static_cast<unsigned long long>(sink.audible), sink.peak,
                    sink.fn ? "" : "; not played (--no-audio or an older b3render)");
        if (tuning) {   // tune4: the summary; the console stays for the process (the renderer, draining the feed after
                        // the game has ended, may still read it)
            tuning->summary();
            (void)tuning.release();
        }
        if (rumble_ever) {   // rumble1
            std::uint64_t busy = 0;
            const std::uint64_t acked = b3native::platform::sif::actuator_requests(&busy);
            std::printf("native_play: rumble: %llu actuator requests acknowledged, %llu found the channel busy\n",
                        static_cast<unsigned long long>(acked), static_cast<unsigned long long>(busy));
        }
        if (headroom_changes)   // extreme5
            std::printf("native_play: frame budget headroom (Extreme traffic): %llu changes, %llu VBlanks at x2\n",
                        static_cast<unsigned long long>(headroom_changes), static_cast<unsigned long long>(headroom_vblanks));
        if (anchors)   // batch B 6.2: events whose moment never came fail the run; how many moments drifted
            std::printf("native_play: %s\n", anchors->finish(moments_waiting()).c_str());
        // fastload1: the loading screens of the run (tools/native/fast_load.h)
        std::printf("native_play: loading screens: %llu ended, %llu VBlanks (%.2f s at %.2f Hz) in %.2f s wall; fast loading %s: "
                    "%llu spans, %llu VBlanks unpaced, %llu frames of their sound muted; the loading screens' sound: %llu of %llu frames "
                    "audible, peak %d\n",
                    static_cast<unsigned long long>(loads), static_cast<unsigned long long>(load_vblanks), double(load_vblanks) / hz, hz,
                    load_wall, fast_setting ? (pace ? "on" : "on (unpaced run)") : "off", static_cast<unsigned long long>(fast_load.spans()),
                    static_cast<unsigned long long>(fast_load.vblanks()), static_cast<unsigned long long>(sink.gate.dropped()),
                    static_cast<unsigned long long>(sink.load_audible), static_cast<unsigned long long>(sink.load_frames), sink.load_peak);
        {   // audit34: the disc's part of the loading screens, and of the whole run
            const auto d = b3native::platform::gtfs_stats();
            std::printf("native_play: disc: loading screens %llu opens (%.1f ms), %llu reads, %.1f MB (%.1f ms); the whole run %llu opens (%.1f ms), "
                        "%llu reads, %.1f MB (%.1f ms); preloaded %llu files (%.1f MB), %llu reads from them, %llu waited (%.1f ms)\n",
                        static_cast<unsigned long long>(load_disc.opens), double(load_disc.open_ns) / 1e6, static_cast<unsigned long long>(load_disc.reads),
                        double(load_disc.bytes) / 1048576.0, double(load_disc.read_ns) / 1e6, static_cast<unsigned long long>(d.opens),
                        double(d.open_ns) / 1e6, static_cast<unsigned long long>(d.reads), double(d.bytes) / 1048576.0, double(d.read_ns) / 1e6,
                        static_cast<unsigned long long>(d.preloaded), double(d.preload_bytes) / 1048576.0, static_cast<unsigned long long>(d.copies),
                        static_cast<unsigned long long>(d.waits), double(d.wait_ns) / 1e6);
        }
        b3native::platform::vu0_summary(stdout, "native_play: ");   // vu0n: generated vs interpreted (race_check reads it)
        b3native::platform::vu0_time_report(stdout, "native_play: ");   // perf 3.7 (dev): B3_VU0_TIME=1
        FuncTimers::report();                                          // perf 3.7 (dev): B3_TIME_FUNCS
#if B3_HW_DEV
        g_path3_check.report(stdout, "native_play: ");   // dev builds: the PATH3 rules held over the run
#endif
        if (movie_standin) movie_standin->report(stdout);
        if (retail_for) retail_for->report(stdout);
        if (diff_check) diff_check->report(stdout);
        if (poison_check) poison_check->report(stdout);
        if (menu_mouse)
            std::printf("native_play: menu mouse: %llu presses, %llu characters typed\n", static_cast<unsigned long long>(menu_mouse->presses()),
                        static_cast<unsigned long long>(menu_mouse->typed()));
        if (return_standin) return_standin->report(stdout);
        if (fallback) fallback->report(stdout);   // every function that ran retail, its calls and first chain: the to-do list
        else if (!B3_NATIVE_FALLBACK) std::printf("fallback: none (compiled out)\n");   // nofallback1: race_check reads it
        b3gv_native::set_frame_hook(nullptr);   // sdk2b: the code mods' frame callbacks end with the game
        b3gv_native::finish();   // the capture closes the renderer if it opened it (at a poll): the feed drains;
        return clean ? 0 : 1;    // else close_feed does (no poll yet; a no-op when closed already)
    };
    // sweep: `ended` set when the game thread has finished (the watchdog below then stops: the renderer may still drain
    // its feed for long after the game's last VBlank, and a stall dump then reached the torn-down backend)
    std::atomic<bool> game_ended{false};
    struct Ctx { decltype(play_game)* fn; int* rc; std::atomic<bool>* ended; } ctx{&play_game, &game_rc, &game_ended};
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, std::size_t{16} << 20);
#ifdef __APPLE__
    // mac5 (Mac 2026-11-08: races at 38-55 VBlanks/s, the sound choppy with every hitch): a secondary thread
    // gets the default QoS class, which macOS may run on the efficiency cores; the game thread is the program's
    // real-time work, so it gets the main thread's class (user-interactive: the performance cores)
    pthread_attr_set_qos_class_np(&attr, QOS_CLASS_USER_INTERACTIVE, 0);
#endif
    pthread_t worker;
    if (pthread_create(&worker, &attr, [](void* p) -> void* {
            auto* c = static_cast<Ctx*>(p);
            try { *c->rc = (*c->fn)(); } catch (const std::exception& e) { std::fprintf(stderr, "native_play: %s\n", e.what()); *c->rc = 1; }
            c->ended->store(true);
            return nullptr;
        }, &ctx) != 0) { std::fprintf(stderr, "native_play: cannot start the game thread\n"); return 2; }
    pthread_attr_destroy(&attr);
    // mac5: the stall watchdog (tools/native/stall_dump.h): the VBlank count still for 15 s while the window has the
    // focus (the focus hold stops it on purpose) -> every thread's stack, once (B3NATIVE_STALL_S=<s>, 0: off)
    std::atomic<bool> watch_stop{false};
    const double stall_s = [] { const char* e = std::getenv("B3NATIVE_STALL_S"); return e ? std::atof(e) : 15.0; }();
    std::thread watchdog([&] {
        std::uint64_t last = 0;
        auto since = std::chrono::steady_clock::now();
        bool dumped = false;
        while (!watch_stop.load() && !game_ended.load() && stall_s > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            const std::uint64_t v = b3native::platform::vblank_count();
            // (held: the focus hold really taken -- an unfocused window ONLINE or in a session plays on, and a stall there is one)
            const bool held = g_focus_held.load() || g_replay_paused.load();
            const bool page = r.settings_active && r.settings_active() != 0;
            if (v != last || held || page || v == 0) { last = v; since = std::chrono::steady_clock::now(); continue; }
            if (game_ended.load()) break;   // (the game's last VBlank: no stall, the renderer draining)
            if (!dumped && std::chrono::duration<double>(std::chrono::steady_clock::now() - since).count() >= stall_s) {
                dumped = true;
                char why[96];
                std::snprintf(why, sizeof why, "the game stopped at VBlank %llu for %.0f s", static_cast<unsigned long long>(v), stall_s);
                b3native::stall_dump(why);
                b3native::platform::hw_model().debug_state(stdout);   // the DMA state the game may be waiting on
                std::fflush(stdout);
            }
        }
    });
    const int render_rc = r.run_main();   // returns when the window is closed and the feed has ended
    // robust: the game thread still running long after the renderer ended (the window closed on a game that does not
    // respond: the renderer gives up 15 s after the close) would hold this process for ever, unseen. It is told, the
    // run marked as not ended cleanly, and the process ends.
    // review: a slow end is no hang. Not responding: no VBlank for 20 s while still in the game (a game holding the quit
    // for a save being written runs VBlanks), 120 s on its way out (a save to a slow or vanished disk), or 180 s in all
    {
        using sc = std::chrono::steady_clock;
        const sc::time_point t0 = sc::now();
        sc::time_point moved = t0, exiting_from{};
        std::uint64_t last_v = b3native::platform::vblank_count();
        while (!game_ended.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            const sc::time_point now = sc::now();
            if (const std::uint64_t v = b3native::platform::vblank_count(); v != last_v) last_v = v, moved = now;
            if (game_exiting.load() && exiting_from == sc::time_point{}) exiting_from = now;
            const bool hung = exiting_from != sc::time_point{} ? now - exiting_from > std::chrono::seconds(120) : now - moved > std::chrono::seconds(20);
            if (hung || now - t0 > std::chrono::seconds(180)) break;
        }
    }
    if (!game_ended.load()) {
        std::printf("native_play: NOT RESPONDING: the game did not end after the renderer ended (%s)\n",
                    game_exiting.load() ? "its way out took more than 120 s" : "no VBlank for 20 s");
        // review: what atexit would have done, each bounded (the game's thread may hold anything): the router's ports
        // asked off (3 s at most), a pending save written or given its rescue copy (10 s at most: a save folder on a
        // network share that went away). A save never lost without the player being told.
        b3native::platform::online_mapping_stop_bounded(3000);
        std::string save_note;
        {
            struct Flush {
                std::atomic<bool> done{false};
                std::string text;
            };
            auto fl = std::make_shared<Flush>();
            const bool throwaway = replay_in.has_value();
            try {
                std::thread([fl, throwaway] {
                    fl->text = b3native::platform::sif::save_card_flush(throwaway);
                    fl->done = true;
                }).detach();
                for (int k = 0; k < 1000 && !fl->done; ++k) std::this_thread::sleep_for(std::chrono::milliseconds(10));
                if (!fl->done) save_note = b3native::start_word(b3native::StartWord::kSaveNoAnswer, box_language(true));
                else if (!fl->text.empty()) save_note = save_exit_words(box_language(true));   // (langfix: the English text in the log)
            } catch (const std::system_error&) {
                save_note = b3native::start_word(b3native::StartWord::kSaveMaybe, box_language(true));
            }
            if (fl->done && !fl->text.empty()) std::printf("native_play: NOT RESPONDING: %s\n", fl->text.c_str());
            else if (!save_note.empty()) std::printf("native_play: NOT RESPONDING: %s\n", save_note.c_str());
        }
        if (!run_state_path.empty()) {
            const bool ok = b3settings::save_run_state(b3mod::path_utf8(run_state_path), run_start_state);
            std::printf("native_play: run state %s: %s\n", b3mod::path_utf8(run_state_path).c_str(), ok ? "this run marked as not ended cleanly" : "NOT written");
        }
        std::fflush(stdout);
        if (!offscreen) {
            using SW = b3native::StartWord;
            const std::string lang = box_language(true);
            tell_user(b3native::start_word(SW::kTitleStopped, lang),
                      b3native::start_word(SW::kNotResponding, lang) +
                          (mod_ids.empty() ? std::string() : "\n\n" + b3native::start_word_f(SW::kHangModsNote, lang, {mod_ids})) +
                          (save_note.empty() ? std::string() : "\n\n" + save_note) +
                          (b3native::runlog::logging() ? "\n\n" + b3native::start_word_f(SW::kRunLog, lang, {b3native::runlog::state().path}) : std::string()),
                      exe_dir);
        }
        std::fflush(nullptr);
        std::_Exit(3);
    }
    pthread_join(worker, nullptr);
    watch_stop.store(true);
    watchdog.join();
    std::printf("native_play: renderer ended (rc %d), game rc %d\n", render_rc, game_rc);
    if (test_run_state && stop_state_path.empty()) {   // robust (the checks): the clean end, as the window's renderer writes it
        b3settings::save_run_state(b3mod::path_utf8(run_state_path), b3settings::clean_end());
        std::printf("native_play: TEST: run state: this run ended cleanly\n");
    }
    if (!stop_state_path.empty()) {   // nofallback1: after the renderer's clean end -- this run did not end cleanly
        const bool ok = b3settings::save_run_state(b3mod::path_utf8(stop_state_path), stop_state);
        std::printf("native_play: run state %s: %s (the next start counts it as a crash; %d before it in a row)\n",
                    b3mod::path_utf8(stop_state_path).c_str(), ok ? "this run marked as not ended cleanly" : "NOT written",
                    stop_state.unclean);
    }
    if (!stop_text.empty() && !offscreen) tell_user(stop_title.empty() ? b3native::start_word(b3native::StartWord::kTitleStopped, box_language(true)) : stop_title, stop_text, exe_dir);
    if (!save_exit_text.empty()) {   // fsrobust
        std::fprintf(stderr, "native_play: %s\n", save_exit_text.c_str());
        if (!offscreen && !replay_in) {   // langfix (review): what became of the save, in the player's words
            const std::string lang = box_language(true);
            tell_user(b3native::start_word(b3native::StartWord::kTitleSaveNotWritten, lang), save_exit_words(lang) + log_details(lang), exe_dir);
        }
    }
    replay_card_guard.remove();   // replay1: the throwaway card (media1: every earlier return removes it too)
    if (replay_parted && !offscreen)
        tell_word(b3native::StartWord::kTitleReplayParted, b3native::StartWord::kReplayParted, exe_dir, {b3native::replay::format_length(replay_parted)});
    // twoplayer (review): a session's process ending any way -- QUIT GAME, the window closed, APPLY AND RESTART inside it,
    // the session's end -- leaves the player's own environment (a restart starts from it) and no session folder (safe twice)
    if (tp_args.on()) {
        b3native::twoplayer::session_env::restore();
        b3native::twoplayer::session_env::drop_root();
    }
    if (g_restart.load()) {   // nextstart (relaunch.h): everything above closed and written; the game started again
        std::vector<std::string> args;
        for (int k = 1; k < argc; ++k) args.push_back(argv[k]);
        std::printf("native_play: restart: this run ends here (the run log closed, the streams back to their own)\n");
        std::fflush(stdout);
        // what the normal end's atexit does, first (execv never returns there): the run log's streams back to their
        // originals -- left on its pipe, the new process's first output would meet a pipe with no reader (SIGPIPE)
        b3native::runlog::finish();
        // twoplayer: a session's own arguments never carried on (the session's go adds the new one's; its end: none)
        std::vector<std::string> again = b3native::twoplayer::without_session_args(b3native::relaunch_args(args));
        if (b3native::g_two_player_restart) {
            again.insert(again.end(), b3native::g_two_player_args.begin(), b3native::g_two_player_args.end());
            // (a test's scripted keys are the first run's, as relaunch_args' --keys: the session's own come from B3NATIVE_TWO_PLAYER_KEYS_ON)
            const char* sk = std::getenv("B3NATIVE_TWO_PLAYER_KEYS_ON");
            if (sk && *sk) env_set("B3NATIVE_KEYS_ON", sk); else env_unset("B3NATIVE_KEYS_ON");
            const char* sv = std::getenv("B3NATIVE_TWO_PLAYER_MAX_VBLANKS");   // (checks: the session's own length)
            if (sv && *sv) env_set("B3NATIVE_MAX_VBLANKS", sv);
            const char* ss = std::getenv("B3NATIVE_TWO_PLAYER_SHOTS_ON");
            if (ss && *ss) env_set("B3NATIVE_SHOTS_ON", ss); else env_unset("B3NATIVE_SHOTS_ON");
        }
        if (!b3native::relaunch(argv[0], again, g_restart_boot_to)) {
            std::fprintf(stderr, "native_play: restart: the game could not be started again: start it from the launcher\n");
            if (!offscreen) tell_word(b3native::StartWord::kTitleRestart, b3native::StartWord::kRestart, exe_dir);
        }
    }
    return game_rc;
}
