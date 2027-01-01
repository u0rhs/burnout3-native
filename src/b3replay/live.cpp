#include "b3port/spawn.h"   // spawnsafe
#include "b3port/usable_threads.h"   // weakcpu
#include "b3live/loadtrace.h"   // loadcache: $B3_LOAD_TRACE
#include "live.h"
#include "b3gfx/hdr_map.h"   // hdr (GitHub #44)
#include "b3gfx/perf.h"   // perf3
#include "b3gfx/frames_auto.h"   // perf4
#include "perfbisect.h"           // fifauto: B3_PERF_BISECT
#include "b3live/remote_smooth.h"   // remotecar (netcode plan step 5)
#include "b3port/trigger_rumble.h"   // issue #16
#include "b3port/app_icon.h"   // the built-in window icon
#include "b3port/user_dir.h"   // portable mode: the user data folder
#include "clock.h"
#include "motion_stats.h"   // stutter: the window run's motion summary
#include "fastforward.h"   // fastload1: FAST LOADING's display rule
#include "trail_blend.h"   // issue #23: the skid marks with the extrapolated cars
#include "game_behind.h"   // slowcpu: the frame limit while the game is behind real time
#include "nativeaudio.h"   // play1
#include "nativepad.h"   // play1
#include "pcpage.h"     // mac5: PC SETTINGS
#include "photomode.h"  // photo mode
#include "gameface.h"   // photolang: Japanese in the game's font
#include "garagecam.h"  // garagecam1: the car pages' view round the car
#include "orbitcam.h"   // orbitcam1: the race chase camera round the car
#include "seamstart.h"  // seamless: the camera of a race begun from the track showroom
#include "finishcam.h"  // finishcam1: the set pieces after the finish
#include "takedowncam.h"  // takedowncam: TAKEDOWN CAMERA Revenge
#include "splitlayout.h"  // takedowncam: the view a held frame belongs to
#include "replaycams.h" // replaycams: the replay viewer's angles
#include "bestfile.h"
#include "ghost.h"      // ghost1: Time Attack ghosts
#include "records.h"    // media1: where ghosts and best times go
#include "speedrun.h"   // speedrun1: the speedrun timer
#include "speedrunpanel.h"
#include "menumouse.h"  // mac5: the mouse in the game's menus
#include "carlook.h"
#include "carlookpanel.h"
#include "tuneconsole.h"   // tune4: the tuning console's F9 overlay
#include "warmcache.h"     // perf4: the warm-up list
#include "racetime.h"      // todrace: the track page's DAY / NIGHT label
#include "paintsel.h"      // paintsel: the PAINT prompt on SELECT CAR
#include "crashhold.h"     // options3: CRASH CAMERA Off (drawn only)
#include "eventstall.h"    // stall2: where a slow event pump spends its time

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <set>
#include <functional>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <filesystem>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <thread>

#include "b3asset/hdpack.h"   // hd_report after a route load
#include "b3asset/png.h"
#include "fpspanel.h"
#include "skiphint.h"
#include "modoverlay.h"   // sdk2b: the code mods' 2D
#include "notice.h"   // mac5
#include "b3report/bug_report.h"   // test builds: F10's bug report
#include "b3report/sysinfo.h"
#include "b3report/version.h"
#include "pcsettings.h"

namespace b3replay {

namespace {
// wfwalls (checks): $B3_SHOT_WHOLE_TRACK=1: the offscreen shots drawn as the window draws (DRAW DISTANCE: the whole track
// with Whole track), not culled to what the game streamed as the golden's are
bool shot_whole_track() {
    static const bool on = [] { const char* e = std::getenv("B3_SHOT_WHOLE_TRACK"); return e && *e == '1'; }();
    return on;
}
}  // namespace

namespace {
// slowcpu (b3settings::effective_frame_cap): FRAME RATE LIMIT with Auto resolved for this PC's logical processors; the
// first time Auto holds to 60, the log says why
int frame_cap_in_effect(int frame_cap) {
    // (evencap, dev only: $B3_AUTO_CAP_THREADS=<n> takes n for the processor's threads, to try Auto's cap on any PC;
    //  weakcpu: the processors this process may use -- an affinity limit counts, b3port/usable_threads.h)
    static const int cpus = b3port::usable_threads();
    const int cap = b3settings::effective_frame_cap(frame_cap, cpus);
    static bool told = false;
    if (frame_cap == b3settings::kFrameCapAuto && cap > 0 && !told) {
        told = true;
        std::printf("[b3settings] FRAME RATE LIMIT Auto: %d (a processor of %d threads: the game's own work keeps the rest of it)\n", cap, cpus);
    }
    return cap;
}
}  // namespace
namespace {
// readfix (R32): FINISH CAMERA's line of sight and TAKEDOWN CAMERA's world test, the same in both runners (the window
// had neither: a set piece's eye stayed behind a wall); the hooks hold the runner's view, so they go before it does
bool takedown_world_hit(const View& v, const revenge::V3& a, const revenge::V3& b, revenge::Hit* h);
struct CamHooks {
    explicit CamHooks(const View& view);
    ~CamHooks();
    CamHooks(const CamHooks&) = delete;
    CamHooks& operator=(const CamHooks&) = delete;
};

// takedowncam: Revenge's world line test against the drawn track (View::world_rays: every opaque triangle), the nearest
// hit with its triangle's normal (facing the segment's start) and the segment's length past it (revengecam.h Hit)
bool takedown_world_hit(const View& v, const revenge::V3& a, const revenge::V3& b, revenge::Hit* h) {
    const TrackRays* w = v.world_rays();
    if (!w || w->empty()) return false;
    const float pa[3] = {a.x, a.y, a.z}, pb[3] = {b.x, b.y, b.z};
    float t = 0;
    std::uint32_t i = 0;
    if (!w->segment(pa, pb, &t, &i)) return false;
    if (h) {
        const float* q = w->tri(i).v;
        const float e1[3] = {q[3] - q[0], q[4] - q[1], q[5] - q[2]}, e2[3] = {q[6] - q[0], q[7] - q[1], q[8] - q[2]};
        float n[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
        const float l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (l > 1e-12f) n[0] /= l, n[1] /= l, n[2] /= l;
        const float d[3] = {pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2]};
        if (n[0] * d[0] + n[1] * d[1] + n[2] * d[2] > 0) n[0] = -n[0], n[1] = -n[1], n[2] = -n[2];   // (towards the start)
        h->t = t;
        h->point = {pa[0] + d[0] * t, pa[1] + d[1] * t, pa[2] + d[2] * t};
        h->normal = {n[0], n[1], n[2]};
        h->penetration = (1.0f - t) * std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    }
    return true;
}
CamHooks::CamHooks(const View& view) {
    FinishCam::instance().set_sight([&v = view](const float a[3], const float b[3]) { return v.sight_blocked(a, b); });   // finishfollow
    TakedownCam::instance().set_world([&v = view](const revenge::V3& a, const revenge::V3& b, revenge::Hit* h) {   // takedowncam
        return takedown_world_hit(v, a, b, h);
    });
}
CamHooks::~CamHooks() {
    FinishCam::instance().set_sight(nullptr);
    TakedownCam::instance().set_world(nullptr);
}
// payloads1 (diagnostics, B3_PAYLOAD_SHOT=<metres>): a camera `dist` from the vehicle with payload objects nearest the
// game's camera, beside and above it, looking at it (rows right = screen left, up, at, pos)
// (B3_PAYLOAD_SHOT_MODEL=<text>: instead the nearest vehicle whose car file's path contains it, e.g. HEVY/CAR25)
bool payload_camera(const Frame& f, float dist, Camera& out, int* variant = nullptr, int* pieces = nullptr,
                    const std::function<bool(const Vehicle&)>& pick = nullptr, float* piece0 = nullptr) {
    if (!(dist > 0)) dist = 14.0f;
    const Vehicle* best = nullptr;
    float bd = 1e30f;
    for (const Vehicle& v : f.vehicles) {
        if (pick ? !pick(v) : v.npay <= 0) continue;
        float d = 0;
        for (int k = 0; k < 3; ++k) d += (v.main.r[3][k] - f.cam.m.r[3][k]) * (v.main.r[3][k] - f.cam.m.r[3][k]);
        if (d < bd) { bd = d; best = &v; }
    }
    if (!best) return false;
    if (variant) *variant = best->pay_variant;
    if (pieces) *pieces = best->npay;
    if (piece0)   // the first 4 pieces' world positions (as View::vehicle_draws places them)
        for (int i = 0; i < 4 && i < best->npay; ++i) {
            const Mat34 w = best->pay_released ? best->pay[i] : mul(best->pay[i], best->main);
            for (int k = 0; k < 3; ++k) piece0[3 * i + k] = w.r[3][k];
        }
    const Mat34& m = best->main;
    float tgt[3], eye[3], at[3], right[3], up[3];
    for (int k = 0; k < 3; ++k) {
        tgt[k] = m.r[3][k] + m.r[1][k] * 1.5f;
        eye[k] = tgt[k] + m.r[0][k] * 0.75f * dist + m.r[2][k] * 0.35f * dist + (k == 1 ? 0.45f * dist : 0.0f);
        at[k] = tgt[k] - eye[k];
    }
    auto norm = [](float* v) { const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l > 0) for (int k = 0; k < 3; ++k) v[k] /= l; };
    norm(at);
    right[0] = at[2], right[1] = 0, right[2] = -at[0];   // (0, 1, 0) x at
    norm(right);
    up[0] = at[1] * right[2] - at[2] * right[1], up[1] = at[2] * right[0] - at[0] * right[2], up[2] = at[0] * right[1] - at[1] * right[0];
    out = f.cam;
    for (int k = 0; k < 3; ++k) out.m.r[0][k] = right[k], out.m.r[1][k] = up[k], out.m.r[2][k] = at[k], out.m.r[3][k] = eye[k];
    return true;
}
}  // namespace

namespace {

// (LiveFeed itself, with its tick window and segment gap: livefeed.cpp)
constexpr std::size_t kRouteTicks = 30;        // race ticks before the route is matched (camera samples)
constexpr std::size_t kRescoreTicks = 600;     // matched once more with 10 s of samples (V1 / V2 share size and units)

// The current segment's kept ticks as a timeline (frames never blend across segments).
struct SegTicks : Timeline {
    const LiveFeed& f;
    std::size_t lo, hi;
    SegTicks(const LiveFeed& feed, std::size_t a, std::size_t b) : f(feed), lo(a), hi(b) {}
    std::size_t first() const override { return lo; }
    std::size_t last() const override { return hi; }
    const Tick& at(std::size_t i) const override { return f.at(i); }
};

struct FeedIndex {   // route_samples' accessor
    const LiveFeed& f;
    const Tick& operator[](std::size_t i) const { return f.at(i); }
};

// The view of the live session: loads the route of each race as it appears (and again if 10 s of samples choose
// another), cars on first sight (View::car_scene).
struct LiveScene {
    const LiveOptions& o;
    LiveFeed feed;
    View view;
    std::uint64_t matched_seg = 0;
    bool rescored = false;
    double load_ms_total = 0;
    int loads = 0;

    ~LiveScene() { OrbitCam::instance().set_rays_source(nullptr); ReplayCams::instance().set_rays_source(nullptr); ReplayCams::instance().set_on_playing(nullptr); }   // orbitcam2 (the source reads `view`)
    explicit LiveScene(const LiveOptions& opt) : o(opt), feed(opt.name) {
        feed.inproc = o.inproc;
        lead_max = o.latency == "low" ? 1.25 * std::clamp(o.lead, 0.0, 1.0) : 0.0;   // lat1 (clock.h step_sched's reach)
        // orbitcam2: the route's walls for the orbit camera (B3_ORBITCAM_NO_COLLIDE=1, checks: none)
        OrbitCam::instance().set_rays_source([this]() -> std::shared_ptr<const TrackRays> {
            static const bool no_walls = [] { const char* e = std::getenv("B3_ORBITCAM_NO_COLLIDE"); return e && *e == '1'; }();
            return no_walls ? nullptr : view.track_rays_shared();
        });
        ReplayCams::instance().set_rays_source([this]() -> std::shared_ptr<const TrackRays> { return view.track_rays_shared(); });   // replaycams
        ReplayCams::instance().set_on_playing([](bool on) { PhotoMode::instance().set_live_ok(on); });
        view.game = o.game;
        PcPage::instance().set_game_dir(o.game);   // chooserivals: the RIVAL rows' car names
        FinishCam::instance().load(o.game);   // finishcam1: the set pieces' offsets from the disc's VDB.XML
        view.car_lod = o.car_lod;
        view.show_effects = o.effects;
        view.show_coronas = o.coronas;
        view.show_particles = o.particles;
        view.show_sun = o.sun;
        view.sun_occlusion = o.sun_test;
        view.show_blur = o.blur;
        view.radial_undecided = o.blur_radial;
        view.show_bloom = o.bloom;
        view.radial_scale = o.radial_scale;
        view.post_game = o.post_game;
        view.show_hud = o.hud;
        view.show_movies = o.movies;
        view.show_room = o.room;
        view.room_reflection = o.reflection;
        view.room_shadow = o.fe_shadow;
        view.show_globe = o.globe;
        view.room_env = o.room_env;
        view.hud_wide = o.hud_wide;
        view.fe_layout = o.fe_layout;
        view.movie_fill = o.movie_fill;
        view.whole_track = o.whole_track;
        view.hud_sharp = o.hud_sharp;
        view.hud_sharp_arg = o.hud_sharp;   // issue #24
        view.hud_reproject = o.hud_reproject;
        view.cars = scan_cars(o.game);
        if (o.settings) apply_view(view, *o.settings);   // settings1
    }

    bool ready() const {
        if (shot_seg)   // an offscreen shot's earlier segment: drawn with the loaded route when it is that segment's
            return !view.route.empty() && view.route_size == shot_seg->route_size && view.route_units == shot_seg->route_units;
        const auto& s = feed.segment();
        return s.active && !view.route.empty() && view.route_size == s.route_size && view.route_units == s.route_units && matched_seg == s.id;
    }
    // An offscreen shot of a tick in an earlier segment than the feed's current one (the renderer reached its poll after
    // the next segment began: a Crash junction's retry): ready() and frame() use that segment while the shot is drawn
    std::optional<LiveFeed::Seg> shot_seg;

    // gsoff1 (§28.6): the race's route from the STATIC.DAT header in guest memory, loaded as soon as the game has it (during
    // its loading screen, 160..290 ticks before the first race tick in race2 / roadrage1 / gsoff1mp2), so the race draws
    // from its first tick. Before, the route waited for 30 race ticks of camera samples and then loaded (~0.7 s) on this
    // thread: the race's first ~1.2 s showed only the 2D on black. Routes with fewer than 16 units are skipped: the front
    // end's own static track US/C5_V1 (4 units; every race route has 36..162) stays out, so front-end frames are unchanged.
    std::string header_route;              // the unique route of the latest header ("" none / ambiguous / not loaded)
    std::uint32_t header_base = 0;
    std::array<std::uint8_t, 0x60> header_seen{};
    bool header_any = false;
    // loadlag1: with `async_routes` (the window; an offscreen bench without shots) the header's route is read and
    // decoded on a worker (View::prepare_track) while this thread goes on drawing, and only its GPU half
    // (View::load_prepared) runs here when it is done. With FAST LOADING the 166 ticks between the header and the race's
    // first tick pass in ~0.4 s instead of 2.8 s, so a load on this thread (~0.5 s) froze the window on the loading
    // screen while the race was already running and audible. Offscreen shots keep the load on this thread (a shot's
    // poll must find the route loaded whatever the timing: the golden's shots).
    bool async_routes = false;
    // introhitch: a route loaded; the window's first frame that draws its scene (its first draw makes the scene's GPU
    // resources: SDL then has memory to move, one allocation per present) stays up until that work is done
    bool settle = false;
    // loadcache: the same work right after the vehicles' preload, while the game is held in the scene wait (the loading
    // screen's picture presented again), so the race's first frame no longer carries it (Vulkan: 18-27 ms on the RTX)
    bool settle_held = false;
    std::future<TrackPrep> prep_job;
    std::string want_route;                // the header's route that is to be loaded ("" none)
    std::uint32_t want_poll = 0;           // the poll whose header named it
    std::uint64_t prep_t0 = 0;
    bool loading_route() const { return prep_job.valid(); }
    // the header's route not built yet: on the worker, or waiting for it (b3r_scene_wait's scene_busy)
    bool route_pending() const { return prep_job.valid() || (!want_route.empty() && want_route != view.route); }
    // While the race's route is still being built, the window keeps the last tick before the race (the loading screen)
    // instead of the race's 2D on black: the index to show at most (-1: no limit).
    long hold_before_race() const {
        const auto& s = feed.segment();
        if (!async_routes || !(route_pending() || view.seam_moving()) || !s.active || feed.empty() || s.first <= feed.first()) return -1;
        return long(s.first) - 1;
    }
    bool finish_route(b3gfx::Device& dev, TrackPrep&& p, std::uint32_t poll, std::uint64_t t0) {
        const std::uint64_t t1 = b3live::now_ns();
        const double prep_ms = p.ms;
        const std::string route = p.route;
        view.clear(dev);
        std::string why;
        view.load_race_time = feed.empty() ? 0 : feed.at(feed.last()).race_time.race;   // todrace: the race's own choice
        if (!view.load_prepared(dev, std::move(p), &why)) {
            std::fprintf(stderr, "[b3live] %s: %s\n", route.c_str(), why.c_str());
            view.clear(dev);
            return false;
        }
        const std::uint64_t t2 = b3live::now_ns();
        const double ms = double(t2 - t0) / 1e6;
        b3loadtrace::mark("route %s ready: %.1f ms since asked, GPU half %.1f ms", route.c_str(), ms, double(t2 - t1) / 1e6);
        load_ms_total += ms;
        ++loads;
        if (async_routes)
            std::printf("[b3live] route %s from the game's STATIC.DAT header at poll %u, loaded in %.0f ms (decode %.0f ms on a worker, "
                        "%.0f ms on this thread)%s\n", route.c_str(), poll, ms, prep_ms, double(t2 - t1) / 1e6, feed.segment().active ? "" : " (before the race)");
        else
            std::printf("[b3live] route %s from the game's STATIC.DAT header at poll %u, loaded in %.0f ms (decode %.0f ms, GPU half %.0f ms)%s\n",
                        route.c_str(), poll, ms, prep_ms, double(t2 - t1) / 1e6, feed.segment().active ? "" : " (before the race)");
        if (std::getenv("B3_ROUTE_MEM")) {   // (seamless, diagnostics: the process's memory once the race's route is built)
            const b3port::ProcessMemory pm = b3port::process_memory();
            std::printf("[b3live] route memory: process %.0f MB, private %.0f MB\n", pm.resident_mb, pm.private_mb);
        }
        std::fflush(stdout);
        settle = true;
        b3asset::hd_report();   // hdgpu: the HD pack's work so far (nothing without a pack)
        if (b3asset::hd_textures()) {   // hdgpu: the replacements on the GPU now (the pairs the HD TEXTURES key switches)
            const b3gfx::Device::HdOriginals o = dev.hd_originals();
            std::fprintf(stderr, "hd pack: on the GPU %zu replacements, %.1f MB (their originals %.1f MB)\n", o.textures,
                         double(o.hd_bytes) / 1048576.0, double(o.bytes) / 1048576.0);
        }
        return true;
    }
    // loadcache: the race's route built as its loading screen starts, not at the STATIC.DAT header. With the chosen track's
    // route decoded ahead (the prefetch done) and the game's loading screen up for that track (the tick's prefetch flags),
    // its GPU half runs at once while the game loads (0.5-0.9 s with FAST LOADING), instead of after the
    // header, which comes 0.05-0.25 s before the load ends: there a slow GPU's half (lavapipe 0.35-0.55 s) was the race's
    // wait. The header then finds the route built (header_route); a header naming another route loads that one as before.
    // The window only (async_routes: the golden's shot runs load at the header, as before). A few polls into the loading
    // screen, so the race's time of day (todrace: native_play latches it at the screen's first VBlank) is in the tick.
    // $B3_EARLY_ROUTE=0: at the header only, as before.
    std::uint32_t early_from = 0;   // the first poll of the loading screen seen (0: none)
    void early_route() {
        static const bool off = [] { const char* e = std::getenv("B3_EARLY_ROUTE"); return e && e[0] == '0'; }();
        if (off || !loadcache_on() || !async_routes || feed.empty()) return;
        const Tick& t = feed.at(feed.last());
        // (the plain prefetch's only: with TRACK SHOWROOM on, the seamless start keeps the track room drawn through the load,
        // and the GPU half's View::clear would take it away sooner)
        if (!t.fe_prefetch_loading || race_tick(t)) { early_from = 0; return; }
        if (!early_from) early_from = t.poll ? t.poll : 1;
        if (t.poll < early_from + 4 || prefetch_route.empty() || prefetch_route == view.route || prep_job.valid() || (!want_route.empty() && want_route != view.route) ||
            !prefetch_job.valid() || !b3port::future_done(prefetch_job) || view.seam_moving())
            return;
        if (t.fe_prefetch.empty() || plain_dir != prefetch_route) return;
        want_route = prefetch_route;
        want_poll = t.poll;
        b3loadtrace::mark("route %s: built at the loading screen's start (poll %u)", want_route.c_str(), t.poll);
        std::printf("[b3live] loadcache: the race's route %s built as its loading screen starts (poll %u)\n", want_route.c_str(), t.poll);
        adopt_prefetch(want_route);
    }
    void preload(b3gfx::Device& dev) {
        early_route();   // loadcache
        // seamless: not while the transition's camera moves (its GPU half's View::clear would take the track room from under
        // it; the race and its vehicles' preload wait for it: route_pending)
        if (prep_job.valid() && b3port::future_done(prep_job) && !view.seam_moving()) {   // loadlag1 (spawnsafe: a deferred one is read here)
            TrackPrep p = prep_job.get();
            if (p.route == want_route && p.route != view.route) {
                route_building().store(true, std::memory_order_release);   // scenewait: the GPU half on this thread
                if (finish_route(dev, std::move(p), want_poll, prep_t0)) header_route = want_route;
                else want_route.clear();   // (not again until the header changes, as before)
            }
            // (tidy160: whichever job it was, it is over -- an adopted prefetch has no guard of its own, so its "building"
            // stayed on when its route was no longer the one wanted)
            route_building().store(false, std::memory_order_release);
        }
        if (!prep_job.valid() && !want_route.empty() && want_route != view.route && want_route != header_route) start_route();   // a newer header's
        if (feed.empty()) return;
        const Tick& t = feed.at(feed.last());
        if (!t.route_head_ok) return;
        if (header_any && t.route_base == header_base && t.route_head == header_seen) return;   // unchanged
        header_any = true;
        header_base = t.route_base;
        header_seen = t.route_head;
        header_route.clear();
        want_route.clear();
        if (t.route_units < 16) return;
        const std::string route = route_by_header(o.game, t);
        if (route.empty()) return;
        if (route != view.route) {
            b3loadtrace::mark("route %s named by the game's header (poll %u)", route.c_str(), t.poll);
            // (an HD pack too, hdgpu: HdTextures takes the worker's decodes and this thread's own, one at a time)
            if (async_routes) {
                want_route = route;
                want_poll = t.poll;
                if (!prep_job.valid() && !adopt_prefetch(route)) start_route();
                return;   // header_route once it is loaded
            }
            const std::uint64_t t0 = b3live::now_ns();
            if (prefetch_job.valid() && prefetch_route == route) {   // seamless: the prefetched decode (the same files, waited for)
                TrackPrep p = prefetch_job.get();
                prefetch_route.clear();
                std::printf("[b3live] seamless: the race's route %s prefetched at SELECT CAR, taken\n", route.c_str());
                if (!finish_route(dev, std::move(p), t.poll, t0)) return;
            } else if (!finish_route(dev, View::prepare_track(route, view.game), t.poll, t0)) return;
        }
        header_route = route;
    }
    void start_route() {
        prep_t0 = b3live::now_ns();
        b3loadtrace::mark("route %s: decode asked at the load (no prefetch)", want_route.c_str());
        route_building().store(true, std::memory_order_release);   // scenewait (fastforward.h): until the worker returns
        prep_job = b3port::async_or_deferred([route = want_route, game = view.game] {   // (spawnsafe: refused, read here)
            SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);   // below the game's thread (as the render thread on Windows)
            struct Done { ~Done() { route_building().store(false, std::memory_order_release); } } done;
            // scenewait checks only: $B3_TEST_ROUTE_DELAY_MS a slow route, $B3_TEST_ROUTE_FAIL=1 one that fails (after the delay)
            static const int delay = [] { const char* e = std::getenv("B3_TEST_ROUTE_DELAY_MS"); return e ? std::atoi(e) : 0; }();
            static const bool fail = [] { const char* e = std::getenv("B3_TEST_ROUTE_FAIL"); return e && e[0] == '1'; }();
            if (delay > 0) std::this_thread::sleep_for(std::chrono::milliseconds(delay));
            if (fail) {
                TrackPrep p;
                p.route = route;
                p.why = "B3_TEST_ROUTE_FAIL";
                return p;
            }
            return View::prepare_track(route, game);
        });
    }

    // seamless (TRACK SHOWROOM on): the race's route decoded from SELECT CAR on. Once the track room of the chosen route
    // is up (its own worker done, so the two do not share the processor), View::prepare_track for its folder runs on a
    // worker at a low priority; when the STATIC.DAT header names that folder, preload takes it (done: only the GPU half
    // is left; still running: it becomes prep_job). A prefetch the race does not want (another route, Back out of the car
    // page, a race of another route) is dropped: its future parked until its worker is done (std::async's future would
    // block in its destructor).
    std::future<TrackPrep> prefetch_job;
    std::string prefetch_route;                         // its folder ("" none)
    std::uint64_t prefetch_t0 = 0, prefetch_idle_since = 0;
    std::vector<std::future<TrackPrep>> prefetch_dropped;
    void drop_prefetch(const char* why) {
        if (prefetch_job.valid()) prefetch_dropped.push_back(std::move(prefetch_job));
        if (!prefetch_route.empty()) std::printf("[b3live] seamless: the prefetch of %s dropped (%s)\n", prefetch_route.c_str(), why);
        prefetch_route.clear();
    }
    bool adopt_prefetch(const std::string& route) {
        if (!prefetch_job.valid() || prefetch_route != route) {
            if (!prefetch_route.empty()) drop_prefetch("the race's route is another");
            return false;
        }
        const bool done = b3port::future_done(prefetch_job);
        b3loadtrace::mark("route %s: prefetch taken (%s)", route.c_str(), done ? "decoded" : "still decoding");
        prep_job = std::move(prefetch_job);
        prep_t0 = b3live::now_ns();
        route_building().store(!done, std::memory_order_release);   // scenewait: until preload builds it
        const b3port::ProcessMemory pm = b3port::process_memory();
        std::printf("[b3live] seamless: the race's route %s prefetched at SELECT CAR, taken (%s, %.0f ms after it began; process %.0f MB, "
                    "private %.0f MB)\n", route.c_str(), done ? "decoded" : "still decoding", double(prep_t0 - prefetch_t0) / 1e6,
                    pm.resident_mb, pm.private_mb);
        prefetch_route.clear();
        return true;
    }
    void prefetch() {
        for (auto it = prefetch_dropped.begin(); it != prefetch_dropped.end();) {   // (the dropped ones read once done)
            // (tidy160: a deferred one -- a refused launch -- never ran: dropped as it is, not decoded to be thrown away)
            const std::future_status st = it->wait_for(std::chrono::seconds(0));
            if (st == std::future_status::deferred) it = prefetch_dropped.erase(it);
            else if (st == std::future_status::ready) { (void)it->get(); it = prefetch_dropped.erase(it); }
            else ++it;
        }
        if (feed.empty()) return;
        const Tick& t = feed.at(feed.last());
        if (t.fe_track.empty() && (!t.fe_prefetch.empty() || plain_prefetch)) return prefetch_plain(t);   // perfprefetch
        const bool room = !t.fe_track.empty() && view.track_room_for == t.fe_track && !view.track_room_dir.empty();
        const std::uint64_t now = b3live::now_ns();
        if (!prefetch_route.empty()) {
            if (room && view.track_room_dir != prefetch_route) { drop_prefetch("another track chosen"); }
            else if (!room && !t.fe_loading && !race_tick(t)) {   // (off the car page and not loading: Back, after 90 polls, 3 s of
                if (!prefetch_idle_since) prefetch_idle_since = std::uint64_t(t.poll) + 1;   // the game's time: the same offscreen)
                if (std::uint64_t(t.poll) + 1 - prefetch_idle_since > 90) drop_prefetch("left the car page");
            } else prefetch_idle_since = 0;
        }
        if (!room || !prefetch_route.empty() || t.fe_loading || view.track_room_dir == view.route) return;
        if (view.track_room_pending()) return;   // (the room's own worker first)
        static const bool off = [] { const char* e = std::getenv("B3_SEAM_PREFETCH"); return e && e[0] == '0'; }();   // (diagnostics)
        if (off) return;
        prefetch_route = view.track_room_dir;
        prefetch_t0 = now;
        prefetch_idle_since = 0;
        const b3port::ProcessMemory pm = b3port::process_memory();
        std::printf("[b3live] seamless: prefetching the race's route %s from SELECT CAR (process %.0f MB, private %.0f MB)\n",
                    prefetch_route.c_str(), pm.resident_mb, pm.private_mb);
        prefetch_job = b3port::async_or_deferred([route = prefetch_route, game = view.game] {
            SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
            static const int delay = [] { const char* e = std::getenv("B3_TEST_ROUTE_DELAY_MS"); return e ? std::atoi(e) : 0; }();
            if (delay > 0) std::this_thread::sleep_for(std::chrono::milliseconds(delay));
            return View::prepare_track(route, game);
        });
    }

    // perfprefetch: TRACK SHOWROOM off -- the chosen track's route (Tick::fe_prefetch, published as soon as a Single Event's
    // or a World Tour event's track is chosen) decoded on a worker before the race's load asks for it; the load then takes
    // it as with the showroom (adopt_prefetch; a shot run's synchronous load waits for it: the same decode). Another track
    // chosen, or none: the prefetch dropped. Nothing during a race or a loading screen.
    bool plain_prefetch = false;   // (a plain prefetch made or running)
    std::string plain_name, plain_dir;   // (the last route name's folder: one disc listing per name)
    void prefetch_plain(const Tick& t) {
        if (t.fe_prefetch != plain_name) {
            plain_name = t.fe_prefetch;
            plain_dir = plain_name.empty() ? std::string() : View::find_route_dir(plain_name, view.game);
        }
        if (!prefetch_route.empty() && prefetch_route != plain_dir)
            drop_prefetch(plain_dir.empty() ? "no track chosen" : "another track chosen");
        plain_prefetch = !prefetch_route.empty();
        if (plain_dir.empty() || !prefetch_route.empty() || t.fe_prefetch_loading || race_tick(t) || plain_dir == view.route) return;
        if (prep_job.valid()) return;   // (a route already building)
        static const bool off = [] { const char* e = std::getenv("B3_SEAM_PREFETCH"); return e && e[0] == '0'; }();   // (diagnostics)
        if (off) return;
        prefetch_route = plain_dir;
        prefetch_t0 = b3live::now_ns();
        prefetch_idle_since = 0;
        plain_prefetch = true;
        const b3port::ProcessMemory pm = b3port::process_memory();
        std::printf("[b3live] prefetch: decoding the chosen track's route %s ahead of the race (process %.0f MB, private %.0f MB)\n",
                    prefetch_route.c_str(), pm.resident_mb, pm.private_mb);
        prefetch_job = b3port::async_or_deferred([route = prefetch_route, game = view.game] {
            SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
            return View::prepare_track(route, game);
        });
    }

    // loadcache: the vehicles' preload waits for the game's ticks to be taken, at most kDrainCapMs from the request
    static constexpr std::uint64_t kDrainCapMs = 300;
    std::uint32_t drain_asked = 0;
    std::uint64_t drain_since = 0;
    bool drained_or_capped(std::uint32_t asked) {
        // (taken by the feed is not enough: the feed's decode thread, or a drain cut by its frame budget, holds records not yet
        // in the ticks, and the latest tick is still the loading screen's -- D3D12, its route's GPU half 0.6 s: no vehicles,
        // the preload skipped)
        if (!loadcache_on() || feed.caught_up()) return true;
        const std::uint64_t now = b3live::now_ns();
        if (drain_asked != asked) { drain_asked = asked; drain_since = now; }
        if (now - drain_since < kDrainCapMs * 1000000ull) return false;
        b3loadtrace::mark("vehicles: the game's ticks not drained after %llu ms: the preload takes the latest", static_cast<unsigned long long>(kDrainCapMs));
        return true;
    }
    std::size_t trace_vehicles = 0;   // loadcache ($B3_LOAD_TRACE): the latest tick's vehicle count, each change marked
    void update(b3gfx::Device& dev) {
        if (b3loadtrace::on() && !feed.empty() && feed.at(feed.last()).vehicles.size() != trace_vehicles) {
            trace_vehicles = feed.at(feed.last()).vehicles.size();
            b3loadtrace::mark("feed: %zu vehicles in the latest tick (poll %u, %zu model heads)", trace_vehicles, feed.at(feed.last()).poll,
                              feed.models().heads.size());
        }
        if (o.route_header) prefetch();   // seamless
        if (o.route_header) preload(dev);
        // loadlag1 (fastforward.h); seamless: and while the transition's camera is on its way (the race held to it)
        scene_busy().store(async_routes && (route_pending() || view.seam_moving()), std::memory_order_relaxed);
        // vpreload (fastforward.h): a scene wait asked for the race's vehicles: loaded here, before the race is shown (the
        // game is held until done or the wait's cap); only when asked (a scene wait: windowed, paced fast loading), so an
        // unpaced shot run (the golden) loads them at their first draw as before
        // (review) only while the wait waits: a request it gave up on (its cap, the quit) is never run with the race on screen;
        // the latest tick's vehicles only (none: a load out of a race, the front end's: nothing to do); B3_PRELOAD=0: off
        // loadcache: and only once the game's ticks are all taken (the queue empty: the game is held, so the latest tick is
        // the race's first, with its traffic; taken earlier, behind a slow frame, it was the loading screen's last, with the
        // race cars alone, and the traffic loaded at the race's first frame: 0.17 s with an HD pack on the RTX), or after
        // kDrainCapMs of waiting for that (a render thread that drains slowly: the latest tick then, as before)
        if (const std::uint32_t asked = vehicles_preload_asked().load(std::memory_order_acquire);
            asked != vehicles_preload_done().load(std::memory_order_acquire) && !route_pending() && drained_or_capped(asked)) {
            static const bool off = [] { const char* e = std::getenv("B3_PRELOAD"); return e && e[0] == '0'; }();
            static const std::vector<Vehicle> none;
            const std::vector<Vehicle>& vs = feed.empty() ? none : feed.at(feed.last()).vehicles;
            if (!off && !vs.empty() && vehicles_preload_open().load(std::memory_order_acquire)) {
                const std::uint64_t t0 = b3live::now_ns();
                b3loadtrace::mark("vehicles: preload begins (%zu)", vs.size());
                std::string stop;
                vehicles_preload_running().store(true, std::memory_order_release);   // scenewait (fastforward.h)
                const int n = view.preload_vehicles(dev, vs, feed.models().heads, 2000.0,
                                                    [] { return vehicles_preload_open().load(std::memory_order_acquire); }, stop);
                vehicles_preload_running().store(false, std::memory_order_release);
                if (loadcache_on() && n > 0) settle_held = true;
                b3loadtrace::mark("vehicles: preload done, %d models, %.1f ms (HD %d files %.1f ms)", n, double(b3live::now_ns() - t0) / 1e6,
                                  view.hd_prefetched, view.hd_prefetch_ms);
                const b3asset::HdDecodedStats hs = b3asset::hd_decoded_stats();
                const b3asset::HdCacheStats cs = b3asset::hd_cache_stats();   // hdcache
                std::printf("[b3live] vehicles preloaded: %d models, %.0f ms (%zu vehicles)%s%s; HD decodes held %.0f of %.0f MB, %llu dropped so far; "
                            "HD prepared for %d vehicle files in %.0f ms%s (process %.0f -> %.0f MB, private %.0f -> %.0f MB); HD cache %llu read, %llu converted so far\n",
                            n, double(b3live::now_ns() - t0) / 1e6, vs.size(), stop.empty() ? "" : "; stopped: ", stop.c_str(),
                            double(hs.bytes) / 1048576.0, double(hs.budget) / 1048576.0, static_cast<unsigned long long>(hs.evicted),
                            view.hd_prefetched, view.hd_prefetch_ms, view.hd_prefetch_cut ? " (stopped: the wait or its budget)" : "",
                            view.hd_prefetch_mem[0].resident_mb, view.hd_prefetch_mem[1].resident_mb, view.hd_prefetch_mem[0].private_mb,
                            view.hd_prefetch_mem[1].private_mb, static_cast<unsigned long long>(cs.hits), static_cast<unsigned long long>(cs.misses));
                std::fflush(stdout);
            }
            std::uint32_t done = vehicles_preload_done().load(std::memory_order_acquire);
            while (done < asked && !vehicles_preload_done().compare_exchange_weak(done, asked, std::memory_order_acq_rel)) {}
        }
        const auto& s = feed.segment();
        if (!s.active || feed.empty()) return;
        // gsoff1: the header's route is this segment's: drawn from its first tick, no sample matching or rescore
        if (matched_seg != s.id && !header_route.empty() && header_route == view.route && view.route_size == s.route_size &&
            view.route_units == s.route_units) {
            matched_seg = s.id;
            rescored = true;
            std::printf("[b3live] segment %llu (from poll %u): route %s from the header\n", static_cast<unsigned long long>(s.id),
                        feed.at(std::max(s.first, feed.first())).poll, view.route.c_str());
            std::fflush(stdout);
            return;
        }
        // (loadlag1: not while the header's route is on its way from the worker)
        const bool first_match = matched_seg != s.id && s.race_ticks >= kRouteTicks && !loading_route();
        const bool rescore = matched_seg == s.id && !rescored && s.race_ticks >= kRescoreTicks;
        if (!first_match && !rescore) return;
        const std::size_t lo = std::max(s.first, feed.first());
        std::vector<const Tick*> samples;
        for (const Tick* t : route_samples(FeedIndex{feed}, lo, feed.last())) if (race_tick(*t)) samples.push_back(t);
        const std::string route = find_route(o.game, s.route_size, s.route_units, samples);
        if (first_match) { matched_seg = s.id; rescored = false; } else rescored = true;
        if (route.empty()) {
            std::fprintf(stderr, "[b3live] no TRACKS/*/*/STATIC.DAT with size %u and %d units under %s\n", s.route_size, s.route_units, o.game.c_str());
            view.clear(dev);
            return;
        }
        if (route == view.route) return;
        const std::uint64_t t0 = b3live::now_ns();
        view.clear(dev);
        std::string why;
        view.load_race_time = feed.empty() ? 0 : feed.at(feed.last()).race_time.race;   // todrace: the race's own choice
        if (!view.load_track(dev, route, &why)) {
            std::fprintf(stderr, "[b3live] %s: %s\n", route.c_str(), why.c_str());
            view.clear(dev);
            return;
        }
        const double ms = double(b3live::now_ns() - t0) / 1e6;
        load_ms_total += ms;
        ++loads;
        std::printf("[b3live] segment %llu (from poll %u): route %s loaded in %.0f ms%s\n", static_cast<unsigned long long>(s.id),
                    feed.at(lo).poll, route.c_str(), ms, rescore ? " (rescored with 10 s of camera samples)" : "");
        std::fflush(stdout);
        settle = true;
    }

    // The frame at absolute tick position x (index + fraction), within the current segment.
    double lead_max = 0;   // lat1: ticks the display may run past the newest tick (extrapolated from the last two)
    // `cap` (perf1's correction blend): the frame as it was computed with the ticks up to index `cap` only
    bool frame(double x, bool interpolate, Frame& f, std::size_t cap = ~std::size_t(0)) const {
        if (!ready()) return false;
        const std::size_t lo = std::max(shot_seg ? shot_seg->first : feed.segment().first, feed.first());
        const std::size_t hi = std::min(shot_seg ? std::min(feed.last(), shot_seg->last_race) : feed.last(), cap);
        if (hi < lo) return false;
        x = std::clamp(x, double(lo), double(hi) + (interpolate && hi > lo ? lead_max : 0.0));
        {   // takedowncam: Revenge's simulation pause -- the world of the pause's first tick held, the live tick's camera and
            // flash over it (takedown_overlay); then the live tick again. Only when the picture is one view and the pause is
            // that view's own takedown (a real split screen, or the other player's takedown in a session's solo view: the
            // camera and the flash only), and not under the replay viewer's own angle
            const std::size_t at = std::min(std::size_t(std::max(0.0, std::floor(x))), hi);
            const Tick& live_tick = feed.at(at);
            const int solo = solo_view(split_layout_of(split_layout_setting(view.split_layout)));
            const int shown = !live_tick.split ? 0 : solo;   // (-1: both views drawn)
            const std::uint32_t fp = shown >= 0 && !live_tick.replay_cam.on ? live_tick.takedown_cam[shown].freeze_poll : 0;
            if (fp != 0)
                for (std::size_t k = at; k >= lo && k + 240 > at; --k) {
                    if (feed.at(k).poll == fp) {
                        if (k != at) {
                            // the world held at tick k; the camera the live tick's (Revenge's camera effects run on
                            // through its pause: the FOV punch) and its flash over it
                            f = frame_at(SegTicks(feed, lo, hi), k, 0.0, false, kCameraKeyReach, true);
                            race_orbit(f, at, 0.0, hi);
                            takedown_overlay(f, live_tick);
                            return true;
                        }
                        break;
                    }
                    if (k == 0) break;
                }
        }
        if (x > double(hi)) {   // lat1: past the newest tick (frac in (1, 1 + lead] from ticks hi - 1 and hi)
            const SegTicks seg(feed, lo, hi);
            // the newest tick's own state (HUD, visibility, effects, which cars and props there are) ...
            f = frame_at(seg, hi, 0.0, true, kCameraKeyReach, true);
            // ... with the motion extrapolated from the last two ticks: cameras, cars matched by id and model, dynamic
            // props by placement, the displayed time (fades, scrolls, the blur's clock: tick + alpha stays continuous)
            const Frame e = frame_at(seg, hi - 1, x - double(hi - 1), true, kCameraKeyReach, true, true);   // allocs (P3): motion only
            view.frame_lights(seg, hi, 0.0, f);   // taillights (the newest tick's lights, as its state above)
            f.tick = e.tick;
            f.alpha = e.alpha;
            f.cam = e.cam;
            if (f.split && e.split) f.cam2 = e.cam2;
            f.fx.now = e.fx.now;
            f.anim_now = e.anim_now;
            if (e.alpha > 1.0f) blend_trails(f.fx.trails, seg.at(hi - 1).trails, e.alpha, false);   // issue #23: with the cars
            for (auto& v : f.vehicles)
                for (const auto& w : e.vehicles)
                    if (w.id == v.id && w.data == v.data) {   // the motion only (lerp's fields); the rest is the newest tick's
                        v.main = w.main;
                        v.body = w.body;
                        for (int k = 0; k < v.nwheel && k < w.nwheel; ++k) v.wheel[k] = w.wheel[k];
                        for (int k = 0; k < v.nbit && k < w.nbit; ++k) v.bit[k] = w.bit[k];
                        v.spin = w.spin;
                        v.steer = w.steer;
                        v.speed = w.speed;
                        if (v.zones_valid && w.zones_valid) {
                            std::memcpy(v.zone, w.zone, sizeof v.zone);
                            std::memcpy(v.bit_zone, w.bit_zone, sizeof v.bit_zone);
                        }
                        v.shadow.ess = w.shadow.ess;
                        std::memcpy(v.shadow.normal, w.shadow.normal, sizeof v.shadow.normal);
                        v.shadow.dist = w.shadow.dist;
                        break;
                    }
            for (auto& q : f.props)
                for (const auto& w : e.props) if (w.placement == q.placement) { q.m = w.m; break; }
            f.time_attack = e.time_attack;   // ghost1: the lap's time at the displayed instant
            f.lap_index = e.lap_index;
            f.lap_time = e.lap_time;
            crash_hold(f, hi, lo);               // options3: CRASH CAMERA Off (before the FOV, as a game camera)
            seam_chase(f, lo, hi, x - double(hi));   // seamless
            view.chase_clock = double(feed.at(hi).poll) + (x - double(hi));   // camfixes2: the offsets' easing clock
            // incar: the bonnet view not in split screen, the port's replay cameras or the finish camera (their own views)
            view.incar_allowed = !f.split && !feed.at(hi).replay_cam.on && !feed.at(hi).finish_cam.on;
            view.apply_fov(f.cam, f.vehicles, kPlayerRaceCar, &feed.models().heads, f.race_options);   // perf1: as interpolated frames (the drawn-only FOV and its dolly; tallcam)
            if (f.split) view.apply_fov(f.cam2, f.vehicles, kPlayer2RaceCar, &feed.models().heads, f.race_options, 1);   // readfix (R37): player 2's view too
            race_orbit(f, hi, 0.0, hi);          // orbitcam1: the newest tick's look
            seam_swing(f, hi, x - double(hi));
            return true;
        }
        const std::size_t i = std::size_t(std::floor(x));
        const SegTicks seg(feed, lo, hi);
        f = frame_at(seg, i, x - double(i), interpolate, kCameraKeyReach, true);
        view.frame_lights(seg, i, f.alpha, f);   // taillights
        crash_hold(f, i, lo);                // options3: CRASH CAMERA Off
        seam_chase(f, lo, i, interpolate ? x - double(i) : 0.0);   // seamless
        view.chase_clock = double(feed.at(i).poll) + (x - double(i));   // camfixes2
        view.incar_allowed = !f.split && !feed.at(i).replay_cam.on && !feed.at(i).finish_cam.on;   // incar (as above)
        view.apply_fov(f.cam, f.vehicles, kPlayerRaceCar, &feed.models().heads, f.race_options);   // settings1 (drawn-only FOV; tallcam: the heads)
        if (f.split) view.apply_fov(f.cam2, f.vehicles, kPlayer2RaceCar, &feed.models().heads, f.race_options, 1);   // readfix (R37): player 2's view too
        race_orbit(f, i, interpolate ? x - double(i) : 0.0, hi);   // orbitcam1
        seam_swing(f, i, interpolate ? x - double(i) : 0.0);
        return true;
    }

    // seamless (seamstart.h): a race begun from the track showroom has one camera move, from SELECT CAR's view of the car to
    // the game's own chase camera, over its opening seconds, in place of the game's intro shots (its slots 17..19, about
    // 4 s with the cars already rolling at 50 mph). seam_chase puts the chase camera where the game would have it (before
    // the FOV, the CAMERA settings and the orbit, which then apply to it as in the race) and hands over to the game's own
    // once that is on it (kFollowJoin ticks; the bumper / bonnet view with the game's own move into it); seam_swing is the
    // way there, and the player's car drawn from the showroom's spot into its lane; seam_time the picture's clock from
    // standstill. Drawn only. A race begun any other way (a restart, the garage) has the game's intro, and so has a Crash
    // event (its intro shows the junction)
    struct SeamStart {
        std::uint64_t seg = 0;         // the race's segment (0: none)
        std::uint32_t next = 0;        // the next poll to look at
        std::uint32_t first = 0;       // its first tick's poll
        bool intro = false;            // the game left its chase view for the intro
        std::uint32_t end = 0;         // the poll the game's own view was whole again (0: not yet)
        bool off = false;              // done, or a crash, a takedown or another view of the port's: the game's camera
        std::vector<std::pair<std::uint32_t, seamstart::Chase>> chase;   // by poll
        float pos[3] = {};             // the car at the last of them
        bool lane = false;
        bool still = false;            // START Standing: the cars wait on the grid, the game's camera behind the car from the start
        Mat34 lane0;                   // the showroom's car in the first tick's car's frame
        bool active = false;           // this frame
        float along = 0, reach = 1.0f; // the swing's way (0..1), the share of the eye's distance the walls leave
        double at = -1;                // the last frame's poll
        float lift = 0;                // the drawn car's height over its plain place, on the ground there
        bool ground_known = false;
    };
    mutable SeamStart seam_;
    mutable bool seam_following = false;   // this frame's camera is (partly) ours: not the game's culling (shots)
    static constexpr std::uint32_t kFollowJoin = 60, kFollowNoIntro = 15, kFollowMax = 900;
    static const Vehicle* player_of(const std::vector<Vehicle>& vehicles) {
        for (const Vehicle& v : vehicles)
            if (v.id == kPlayerRaceCar && v.kind == VehicleKind::kRaceCar) return &v;
        return nullptr;
    }
    void seam_chase(Frame& f, std::size_t lo, std::size_t i, double frac) const {
        seam_following = false;
        SeamStart& s = seam_;
        s.active = false;
        const std::uint64_t seg = shot_seg ? shot_seg->id : feed.segment().id;
        if (view.seam_active() && s.seg != seg) {
            s = SeamStart{};
            s.seg = seg;
            s.first = s.next = feed.at(lo).poll;
            const_cast<View&>(view).start_seam_ground();
        }
        if (s.seg != seg || s.off || f.split || !f.cam.valid || f.crash.crash_mode == 1) return;
        for (std::size_t j = lo; j <= i && !s.end && !s.off; ++j) {
            const Tick& t = feed.at(j);
            if (t.poll < s.next) continue;
            s.next = t.poll + 1;
            const float own = t.cam.chase + t.cam.bumper;
            if (t.cam.crash > 0.0f || t.cam.takedown > 0.0f || t.replay_cam.on || t.finish_cam.on) s.off = true;
            else if (s.still && s.end && own < 0.98f) s.off = true;   // (Continue pressed: the countdown's own shots)
            else if (own < 0.98f) s.intro = true;
            else if (own >= 0.999f && (s.intro || t.poll >= s.first + kFollowNoIntro)) s.end = t.poll;
            if (!s.end && t.poll >= s.first + kFollowMax) s.end = t.poll;
        }
        const Vehicle* car = player_of(f.vehicles);
        if (s.off || !car) return;
        // the chase camera's state by tick, up to the one after the frame's
        ChaseSpec spec = feed.at(i).chase_spec;
        if (!spec.on) spec = ChaseSpec{true, {0.0f, 0.95f, -6.8f}, {0.0f, 0.35f, 2.0f}, {0.06f, 0.1f}, 0.0314f};   // (the game's defaults [L 0x2F8870])
        for (std::size_t j = lo; j <= std::min(i + 1, feed.last()); ++j) {
            const Tick& t = feed.at(j);
            if (!s.chase.empty() && t.poll <= s.chase.back().first) continue;
            const Vehicle* v = player_of(t.vehicles);
            if (!v) continue;
            const float* p = v->main.r[3];
            if (s.chase.empty()) {
                s.chase.emplace_back(t.poll, seamstart::chase_of(v->main));
                // the lane: only from a spot near by (a race on another stage's start has only the camera)
                Mat34 show;
                if (view.seam_car_at(show) && seamstart::right_handed(show) && seamstart::right_handed(v->main)) {
                    s.lane0 = mul(show, inverse_affine(v->main));
                    const float* d = s.lane0.r[3];
                    s.lane = seamstart::dot(d, d) < 15.0f * 15.0f && s.lane0.r[2][2] > 0.9f;
                }
            } else {
                const int n = int(t.poll - s.chase.back().first);
                const float d[3] = {p[0] - s.pos[0], p[1] - s.pos[1], p[2] - s.pos[2]};
                const float speed = std::sqrt(seamstart::dot(d, d)) * 60.0f / float(n);   // (m/s)
                if (s.chase.size() == 1 && speed < 2.0f) {   // (a car that stands cannot drive into its lane: it keeps its place in the picture)
                    s.still = true;
                    s.lane = false;
                }
                s.chase.emplace_back(t.poll, seamstart::chase_step(s.chase.back().second, spec, v->main, speed, n));
            }
            std::memcpy(s.pos, p, sizeof s.pos);
        }
        if (s.chase.empty()) return;
        const double at = double(feed.at(i).poll) + frac;
        seamstart::Chase c = s.chase.back().second;
        for (std::size_t q = s.chase.size(); q-- > 1;)
            if (double(s.chase[q - 1].first) <= at) {
                const auto& [pa, a] = s.chase[q - 1];
                const auto& [pb, b] = s.chase[q];
                const float u = float(std::clamp((at - double(pa)) / double(pb - pa), 0.0, 1.0));
                c = {a.yaw + seamstart::wrap(b.yaw - a.yaw) * u, a.pitch + (b.pitch - a.pitch) * u};
                break;
            }
        // the swing's way; a skipped or missing intro (the game on its own view early) ends it sooner
        const auto way = [&](double poll) { return float(std::clamp((poll - double(s.first) - double(seamstart::kSwingFrom)) / double(seamstart::kSwingTo - seamstart::kSwingFrom), 0.0, 1.0)); };
        s.along = way(at);
        if (!s.still && s.end && s.end + 30 < s.first + std::uint32_t(seamstart::kSwingTo) && at > double(s.end))
            s.along = std::max(s.along, way(s.end) + (1.0f - way(s.end)) * float(std::min(1.0, (at - double(s.end)) / 45.0)));
        float k = 0.0f;   // the game's camera's share
        if (s.end) k = float(std::clamp((at - double(s.end)) / double(kFollowJoin), 0.0, 1.0));
        // a race driven in the bumper / bonnet view: the intro ends on the chase camera all the same, and at GO the game goes
        // from it to that view in 0.5 s [C func_00441D70, event 0x11]: with it, and its own from where it draws the car so
        if (s.end && f.cam.bumper > 0.0f) k = std::max(k, f.cam.bumper);
        if (s.end && car->own_hidden) k = 1.0f;
        if (k >= 1.0f && s.along >= 1.0f) { s.off = true; view.seam_ground_job.reset(); return; }
        const Camera ours = seamstart::chase_camera(f.cam, spec, car->main, c);
        if (s.end && std::getenv("B3_SEAM_LOG")) {   // (how near the game's own camera is as it takes over)
            const float* a = ours.m.r[3];
            const float* b = f.cam.m.r[3];
            const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
            std::printf("[seam] %.2f hand-over %.3f: %.3f m, %.3f degrees apart, window %.4f / %.4f\n", at - double(s.first), double(k), double(std::sqrt(seamstart::dot(d, d))),
                        double(std::acos(std::min(1.0f, seamstart::dot(ours.m.r[2], f.cam.m.r[2]))) * 57.29578f), double(ours.half_w), double(f.cam.half_w));
        }
        f.cam = View::camera_mix(ours, f.cam, seamstart::smooth(k));
        if (!s.end) { f.cam.chase = 1.0f; f.cam.bumper = 0.0f; }
        s.active = true;
        f.orbit_away[0] = std::max(f.orbit_away[0], s.along < 1.0f ? 1.0f : 1.0f - k);   // (the markers the game placed with its own camera)
        f.blur.on = false;        // (the blurs that cover the game's own cuts: there are none here)
        f.post.dir_on = false;
        // a rival the game's camera has not seen yet has no light worked out (all zero: a black car): the player's, beside it
        for (Vehicle& v : f.vehicles) {
            if (&v == car || v.kind != VehicleKind::kRaceCar) continue;
            float most = 0.0f;
            for (const float h : v.sh) most = std::max(most, std::fabs(h));
            if (most > 1e-4f) continue;
            std::memcpy(v.sh, car->sh, sizeof v.sh);
            v.sh_count = car->sh_count;
        }
        s.at = s.at < 0 ? at : s.at;
        seam_following = true;
    }
    void seam_swing(Frame& f, std::size_t i, double frac) const {
        SeamStart& s = seam_;
        if (!s.active || s.along >= 1.0f) return;
        Vehicle* car = const_cast<Vehicle*>(player_of(f.vehicles));
        const Camera& from = view.seam_camera_end();
        Mat34 show;
        if (!car || !view.seam_car_at(show)) return;
        const double at = double(feed.at(i).poll) + frac;
        const float e = seamstart::smooth(s.along);
        const Mat34 real = car->main;
        if (!seamstart::right_handed(real) || !seamstart::right_handed(show) || !seamstart::right_handed(from.m) || !seamstart::right_handed(f.cam.m)) return;
        Mat34 drawn = real;
        float shift = 0.0f;
        if (s.lane) {
            const auto into = [&](double poll) { return seamstart::smooth(float((poll - double(s.first) - double(seamstart::kSwingFrom)) / double(seamstart::kLaneTo - seamstart::kSwingFrom))); };
            const float l = std::max(e, into(at));
            shift = s.lane0.r[3][0] * (1.0f - l);
            Mat34 frame = mul(seamstart::frame_mix(s.lane0, Mat34{}, l), real);   // (the camera's: without the steering)
            // on the ground it is drawn over: the road between the two is not the plane either stands on
            float ground = -1e9f;   // (the highest under it: its shadow's)
            if (const TrackRays* rays = l < 1.0f ? view.seam_ground() : nullptr) {
                const float rest = std::clamp(car->shadow.dist, 0.1f, 1.0f);
                float sum = 0.0f;
                int hits = 0;
                for (int q = 0; q < 5; ++q) {   // under its wheels, about, and its middle
                    const float x = q == 4 ? 0.0f : q & 1 ? 0.75f : -0.75f, z = q == 4 ? 0.0f : q & 2 ? 1.3f : -1.3f;
                    float from_[3], to[3], t = 0.0f;
                    for (int k = 0; k < 3; ++k) from_[k] = to[k] = frame.r[3][k] + x * frame.r[0][k] + z * frame.r[2][k];
                    const float plane = from_[1] - rest;
                    from_[1] = plane + 1.0f;
                    to[1] = plane - 1.0f;
                    if (!rays->segment(from_, to, &t)) continue;
                    const float up = 1.0f - 2.0f * t;   // (over the plane it would stand on)
                    ground = std::max(ground, plane + up);
                    if (q < 4) { sum += up; ++hits; }
                }
                const float want = hits == 4 ? 0.25f * sum * std::min(1.0f, 8.0f * (1.0f - l)) : 0.0f;
                const float dt = float(std::clamp(at - s.at, 0.0, 30.0));
                if (s.ground_known) s.lift += (want - s.lift) * (1.0f - std::pow(0.8f, dt));
                else s.lift = l > 0.02f ? want : 0.0f;
                s.ground_known = true;
            }
            frame.r[3][1] += s.lift;
            // its nose the way it goes: across the lane as it goes along it (a tick of the way each side)
            const float across = -s.lane0.r[3][0] * (into(at + 0.5) - into(at - 0.5));
            const float steer = std::atan2(across, 0.37f);   // (50 mph: 0.37 m a tick)
            Mat34 turn;
            turn.r[0][0] = std::cos(steer); turn.r[0][2] = -std::sin(steer);
            turn.r[2][0] = std::sin(steer); turn.r[2][2] = std::cos(steer);
            drawn = frame;
            const Mat34 move = mul(inverse_affine(real), mul(turn, frame));
            car->main = mul(car->main, move);
            car->body = mul(car->body, move);
            for (int q = 0; q < car->nwheel; ++q) car->wheel[q] = mul(car->wheel[q], move);
            for (int q = 0; q < car->nbit; ++q) car->bit[q] = mul(car->bit[q], move);
            Mat34 cp;
            std::memcpy(cp.r[3], car->cull_pos, 12);
            std::memcpy(car->cull_pos, mul(cp, move).r[3], 12);
            if (car->pay_released) for (Mat34& q : car->pay) q = mul(q, move);
            car->shadow.ess = mul(car->shadow.ess, move);   // (its shadow, lights and skid marks' ground with it)
            float up[3];
            for (int q = 0; q < 3; ++q) up[q] = car->shadow.normal[0] * move.r[0][q] + car->shadow.normal[1] * move.r[1][q] + car->shadow.normal[2] * move.r[2][q];
            std::memcpy(car->shadow.normal, up, sizeof up);
            if (ground > -1e8f) car->shadow.dist = std::clamp(car->shadow.ess.r[3][1] - ground - 0.02f * (1.0f - l), 0.05f, 1.2f);
        }
        const Mat34 a = mul(from.m, inverse_affine(show)), b = mul(f.cam.m, inverse_affine(real));
        // the walls beside the road: the eye in front of them, eased (none for the end's own view)
        if (const TrackRays* rays = view.track_rays_ready()) {
            const Mat34 want = mul(seamstart::swing(a, b, e), drawn);
            float pivot[3], d[3];
            for (int q = 0; q < 3; ++q) { pivot[q] = drawn.r[3][q] + 0.9f * drawn.r[1][q]; d[q] = want.r[3][q] - pivot[q]; }
            const float len = std::sqrt(seamstart::dot(d, d)), left = std::min(1.0f, wall_distance(*rays, pivot, want.r[3], want.r[0]) / std::max(len, 0.1f));
            const float dt = float(std::clamp(at - s.at, 0.0, 30.0));
            s.reach += (left - s.reach) * (1.0f - std::pow(left < s.reach ? 0.75f : 0.96f, dt));
        }
        s.at = at;
        Camera c = f.cam;
        c.m = mul(seamstart::swing(a, b, e, s.reach + (1.0f - s.reach) * e), drawn);
        std::memcpy(c.lod_pos, c.m.r[3], sizeof c.lod_pos);
        c.half_w = from.half_w + (f.cam.half_w - from.half_w) * e;
        c.half_h = from.half_h + (f.cam.half_h - from.half_h) * e;
        f.cam = c;
        // $B3_SEAM_LOG=1 (diagnostics): each frame's eye and view in the car's frame, the car's shift and the walls' share
        if (static const bool log = std::getenv("B3_SEAM_LOG") != nullptr; log) {
            const Mat34 m = mul(c.m, inverse_affine(drawn));
            std::printf("[seam] %.2f way %.4f eye %.3f %.3f %.3f at %.4f %.4f %.4f window %.4f car %.3f %.3f %.3f shift %.3f reach %.3f lift %.3f\n", at - double(s.first), double(e),
                        double(m.r[3][0]), double(m.r[3][1]), double(m.r[3][2]), double(m.r[2][0]), double(m.r[2][1]), double(m.r[2][2]), double(c.half_w),
                        double(car->main.r[3][0]), double(car->main.r[3][1]), double(car->main.r[3][2]), double(shift), double(s.reach), double(s.lift));
        }
    }
    // the picture's clock at a race begun so: `x` (the display clock's place in the feed) from standstill up to the game's
    // speed, the ticks lost made up before GO (seamstart.h). The window's and the bench's frames; a shot names its own tick
    double seam_time(double x) {
        const auto& g = feed.segment();
        if (!g.active || feed.empty()) return x;
        if (view.seam_active() && seam_clock_seg_ != g.id && x >= double(g.first) && feed.at(feed.last()).crash.crash_mode != 1) {
            seam_clock_seg_ = g.id;
            seam_clock_x0_ = x;
        }
        if (seam_clock_seg_ != g.id) return x;
        return x - seamstart::display_lag(x - seam_clock_x0_);
    }
    std::uint64_t seam_clock_seg_ = 0;
    double seam_clock_x0_ = 0;

    // options3 (crashhold.h): CRASH CAMERA Off -- while the game's own crash camera has a share of the view, the chase view
    // of the last tick before it held behind the player's car. Not in split screen. $B3_CRASH_CAMERA=0 / 1 wins over the
    // setting (tests). The tick is looked for back to `lo`, and W3 (playerpath): the view found is kept (hold_ref_) for the
    // rest of that crash, so a crash longer than the ticks the feed keeps (the window: 1200; a Crash-mode crash measured
    // 1040) holds the same view to its end instead of cutting to the game's camera when the tick is let go -- the whole
    // crash, however long (no reach limit). Any frame outside a crash forgets it; the scan stops at the kept
    // tick, so a frame looks back only over the ticks since it.
    static bool crash_camera_on() {
        if (const char* e = std::getenv("B3_CRASH_CAMERA"); e && (e[0] == '0' || e[0] == '1') && !e[1]) return e[0] == '1';
        return PcPage::instance().settings().crash_camera;
    }
    // W3 (playerpath, diagnostics): $B3_CRASH_HOLD_LOG=1 logs each new longest reach back to the held chase view (ticks,
    // and the kept ticks then), and when the kept view stands in for a tick let go
    static bool crash_hold_log() {
        static const bool on = [] { const char* e = std::getenv("B3_CRASH_HOLD_LOG"); return e && e[0] == '1'; }();
        return on;
    }
    struct HoldRef {
        bool valid = false;
        std::uint32_t poll = 0;   // the held tick's
        Camera cam;               // its chase camera
        float car[3] = {};        // the player's car then
    };
    mutable HoldRef hold_ref_;
    mutable std::size_t hold_reach_max_ = 0;
    mutable std::size_t hold_kept_ = 0;
    void crash_hold(Frame& f, std::size_t i, std::size_t lo) const {
        if (f.split || !(f.cam.crash > 0.0f) || crash_camera_on()) {
            hold_ref_.valid = false;   // (out of the crash: the next one finds its own view)
            return;
        }
        const auto car_of = [](const std::vector<Vehicle>& vs) -> const Vehicle* {
            for (const Vehicle& v : vs) if (v.id == kPlayerRaceCar) return &v;
            return nullptr;
        };
        const Vehicle* now = car_of(f.vehicles);
        if (!now) return;
        for (std::size_t j = i + 1; j-- > lo;) {
            const Tick& t = feed.at(j);
            if (hold_ref_.valid && t.poll <= hold_ref_.poll) break;   // (back to the view kept: that one)
            if (!t.cam.valid || t.cam.chase < 0.999f || t.cam.crash > 0.0f) continue;
            const Vehicle* then = car_of(t.vehicles);
            if (!then) return;
            if (crash_hold_log() && i - j > hold_reach_max_ + 30) {
                hold_reach_max_ = i - j;
                std::printf("[b3live] crash hold: poll %u: the chase view %zu ticks back (polls %u..%u kept)\n", feed.at(i).poll,
                            i - j, feed.at(lo).poll, feed.at(i).poll);
            }
            hold_ref_.valid = true;
            hold_ref_.poll = t.poll;
            hold_ref_.cam = t.cam;
            for (int k = 0; k < 3; ++k) hold_ref_.car[k] = then->main.r[3][k];
            f.cam = crash_hold_camera(f.cam, t.cam, then->main.r[3], now->main.r[3], f.cam.crash);
            return;
        }
        if (!hold_ref_.valid || hold_ref_.poll >= feed.at(i).poll) return;   // (none found in this crash: the game's camera)
        if (crash_hold_log() && hold_ref_.poll < feed.at(lo).poll && hold_kept_++ % 600 == 0)
            std::printf("[b3live] crash hold: poll %u: the chase view of poll %u kept (%zu ticks kept, from poll %u)\n", feed.at(i).poll,
                        hold_ref_.poll, i - lo + 1, feed.at(lo).poll);
        f.cam = crash_hold_camera(f.cam, hold_ref_.cam, hold_ref_.car, now->main.r[3], f.cam.crash);
    }

    // orbitcam1 (orbitcam.h): each player's look round their car, between tick i's offsets and the next's (drawn only;
    // none without the player's input)
    // takedowncam: view p's Revenge screen effects from tick t (a held frame takes the live tick's: the flash over the pause)
    static void take_takedown_fx(Frame& f, const Tick& t, int p) {
        const Tick::TakedownCamTick& c = t.takedown_cam[p];
        Frame::TakedownFx& fx = f.takedown_fx[p];
        fx = Frame::TakedownFx{};
        if (!c.on) return;
        fx.on = true;
        fx.flash = c.flash;
        for (int k = 0; k < 3; ++k) fx.rgb[k] = c.flash_rgb[k];
        fx.wash = c.wash;
        // the wash also pulls the bloom's threshold down to Revenge's (the tuning table's), by its share: the game's own
        // bloom pass (CB3Bloom's threshold, the same 0..1 colour level); with the bloom off nothing changes
        if (fx.wash > 0.0f) {
            PostIn& post = p == 0 ? f.post : f.view2.post;
            post.bloom_threshold += (revenge::kTune.wash_bloom_threshold - post.bloom_threshold) * std::clamp(fx.wash, 0.0f, 1.0f);
        }
    }
    static void takedown_overlay(Frame& f, const Tick& live) {
        for (int p = 0; p < 2; ++p) take_takedown_fx(f, live, p);
    }
    void race_orbit(Frame& f, std::size_t i, double frac, std::size_t hi) const {
        const Tick& a = feed.at(i);
        const Tick& b = feed.at(std::min(i + 1, hi));
        for (int p = 0; p < 2; ++p) {
            if (p == 1 && !f.split) break;
            Camera& cam = p == 0 ? f.cam : f.cam2;
            float o[2];
            orbit_lerp(a.race_orbit[p], b.race_orbit[p], float(frac), o);
            // (not under the finish camera's set pieces: they replace view 0, from the game's view window)
            if ((o[0] != 0.0f || o[1] != 0.0f) && !(p == 0 && (a.finish_cam.on || a.replay_cam.on))) {
                // orbitcam2: the walls' eased distance between the ticks' (Tick::race_wall), LOOK's front zoom
                const float wa = a.race_wall[p], wb = b.race_wall[p];
                OrbitDraw draw;
                draw.wall = wa >= 0.0f && wb >= 0.0f ? wa + (wb - wa) * float(frac) : std::max(wa, wb);
                draw.front_zoom = OrbitCam::instance().style() == ChaseOrbit::kLook;
                if (apply_chase_orbit(cam, f.vehicles, p == 0 ? kPlayerRaceCar : kPlayer2RaceCar, o, draw)) f.orbit_away[p] = orbit_marker_away(o);
            }
            // camroll1: the chase camera's lean, between this tick's and the next's (0 with CAMERA ROLL off)
            // (orbitcam2: after the orbit, faded out as the view turns from the game's: orbit_roll_keep)
            const float roll = (a.race_roll[p] + (b.race_roll[p] - a.race_roll[p]) * float(frac)) * orbit_roll_keep(f.orbit_away[p]);
            roll_camera(cam, roll);
            // the markers the game projected with its own camera: shrunk away while the view is rolled (where the renderer
            // re-projects them, they follow the rolled view already)
            if (roll != 0.0f) f.orbit_away[p] = std::max(f.orbit_away[p], roll_marker_away(roll));
            // finishcam1: after the finish, the set pieces' camera (view 0; within a shot between this tick's and the
            // next's, a cut at a new shot); the markers the game projected with its own camera are not drawn then
            if (p == 0 && a.finish_cam.on) {
                const auto& fa = a.finish_cam;
                const auto& fb = b.finish_cam.on && b.finish_cam.shot == fa.shot ? b.finish_cam : fa;
                const float u = float(frac);
                float eye[3], look[3];
                for (int k = 0; k < 3; ++k) {
                    eye[k] = fa.eye[k] + (fb.eye[k] - fa.eye[k]) * u;
                    look[k] = fa.look[k] + (fb.look[k] - fa.look[k]) * u;
                }
                finish_camera(f.cam, eye, look, fa.zoom + (fb.zoom - fa.zoom) * u);
                f.orbit_away[0] = 1.0f;
            }
            // replaycams: while the game's replay plays, the viewer's angle (view 0; between this tick's and the next's
            // within one cut); the markers the game projected with its own camera are not drawn then
            if (p == 0 && a.replay_cam.on) {
                const auto& ra = a.replay_cam;
                const auto& rb = b.replay_cam.on && b.replay_cam.cut == ra.cut ? b.replay_cam : ra;
                const float u = float(frac);
                float eye[3], look[3];
                for (int k = 0; k < 3; ++k) {
                    eye[k] = ra.eye[k] + (rb.eye[k] - ra.eye[k]) * u;
                    look[k] = ra.look[k] + (rb.look[k] - ra.look[k]) * u;
                }
                if (ra.half_w > 0) { f.cam.half_w = ra.half_w; f.cam.half_h = ra.half_h; }   // (the chase camera's view window)
                finish_camera(f.cam, eye, look, ra.zoom + (rb.zoom - ra.zoom) * u);
                f.orbit_away[0] = 1.0f;
            }
            // takedowncam: while the game's takedown camera runs, Revenge's (each view; between this tick's and the next's
            // within one cut; not under the replay viewer's own angle); the markers the game projected are not drawn then
            if (a.takedown_cam[p].on && !(p == 0 && a.replay_cam.on)) {
                const auto& ta = a.takedown_cam[p];
                const auto& tb = b.takedown_cam[p].on && b.takedown_cam[p].cut == ta.cut ? b.takedown_cam[p] : ta;
                takedown_camera(cam, ta, tb, float(frac));
                f.orbit_away[p] = 1.0f;
            }
            take_takedown_fx(f, a, p);   // takedowncam: its flash and wash (none: all 0)
        }
    }

    // menu1 (§22): outside a race on screen (front end, loading screens, a race's first half second before its route is
    // matched): the 2D of the tick at position x of the whole feed (the HUD frame is per tick, not interpolated).
    bool frontend_frame(double x, Frame& f) const {
        if (feed.empty()) return false;
        x = std::clamp(x, double(feed.first()), double(feed.last()));
        const std::size_t i = std::size_t(std::floor(x));
        const Tick& t = feed.at(i);
        if (!t.hud) return false;
        if (t.fe_car) {   // the car pages: the car and its orbiting camera interpolated as in a race (within the car's run)
            std::size_t lo = i, hi = i;
            while (lo > feed.first() && feed.at(lo - 1).fe_car) --lo;
            while (hi < feed.last() && feed.at(hi + 1).fe_car) ++hi;
            f = frame_at(SegTicks(feed, lo, hi), i, x - double(i), true);
            // garagecam1 (garagecam.h): the player's turn of the view round the car, between this tick's and the next's
            float o[2];
            orbit_lerp(t.fe_orbit, (i < hi ? feed.at(i + 1) : t).fe_orbit, float(x - double(i)), o);
            if (o[0] != 0.0f || o[1] != 0.0f)
                for (const Vehicle& v : f.vehicles) {
                    float pivot[3];
                    if (v.id == f.fe_car && orbit_pivot(f.cam, v.main, pivot)) orbit_camera(f.cam, pivot, o[0], o[1]);
                    if (v.id == f.fe_car) break;
                }
            return true;
        }
        f = Frame{};
        f.tick = i;
        f.hud = t.hud;
        f.carousel = t.carousel;   // paint3
        f.fe_track = t.fe_track;   // seamless (the loading screen after the track room)
        f.fe_track_stage = t.fe_track_stage;
        f.fe_loading = t.fe_loading;
        return true;
    }

    // display_aspect (water1): the output's width / height as shown (4/3 for the PS2-shaped 640 x 448 image)
    void params(const Frame& f, float aspect, bool fog, bool spec, b3gfx::FrameParams& fp, float display_aspect = 0) const {
        b3view::frame_params(view.sky, f.cam.m.r[3], f.cam.m.r[2], fog, spec, fp);
        game_view_proj(f.cam, aspect, fp.view_proj);
        view.car_frame(fp);
        view.post_frame(f, display_aspect > 0 ? display_aspect : aspect, fp);
    }

    // ghost1 (ghost.h): Time Attack ghosts. Every tick once, in order, to the recorder (the player's car and the game's
    // lap state, read from the tick); a completed lap better than the file of its track + car replaces it; the best lap
    // of the loaded route (any car whose file the disc has) is the one view.ghost draws. GHOST off: nothing (no files,
    // no draws). B3_GHOST_TEST_LAP=<seconds> (tests): a lap's first seconds count as a lap.
    // media1 (records.h): this run's records -- a replay playing writes none; a gameplay-changing mod set its own folder
    records::Run records_run() const {
        records::Run r;
        r.playback = o.replay_playback;
        if (o.gameplay_set) r.gameplay_set = o.gameplay_set();
        r.race_options = race_options_word;   // raceopts: the race's SELECT OPTIONS (the latest tick's)
        // (tests only: $B3_RECORDS_WORD_TEST=<hex> the records word for the folders, a race with those options -- readfix
        // N17 / N18's Windows check of a long options word)
        static const std::uint64_t test_word = [] { const char* e = std::getenv("B3_RECORDS_WORD_TEST"); return e && *e ? std::strtoull(e, nullptr, 16) : 0ull; }();
        if (test_word) r.race_options = test_word;
        return r;
    }
    std::string ghost_folder() const { return records::folder(o.ghost_dir, records_run()); }
    std::string speedrun_folder() const { return records::folder(o.speedrun_dir, records_run()); }
    // readfix (N17 / N18): the long-named folder an earlier version used for these options ("" none), read beside the
    // short one and its files adopted into it (records.h adopt_old: copied, never moved or written over)
    std::string ghost_old_folder() const { return records::old_folder(o.ghost_dir, records_run()); }
    std::string speedrun_old_folder() const { return records::old_folder(o.speedrun_dir, records_run()); }
    std::string options_word() const { return records::options_folder(records_run().race_options); }
    void adopt_old(const std::string& old_dir, const std::string& new_dir) {
        if (old_dir.empty() || !adopted_.insert(old_dir).second) return;   // (once a session per folder)
        if (const int n = records::adopt_old(old_dir, new_dir, options_word()))
            std::printf("[records] %d file(s) of %s copied into %s (the options' shortened folder; the old one kept)\n", n, old_dir.c_str(), new_dir.c_str());
    }
    std::set<std::string> adopted_;
    // readfix: a best time or ghost that could not be written -- said once in the corner (the window's loop takes it)
    std::atomic<bool> save_fail_note{false};
    bool save_fail_told = false;
    void save_failed() { if (!save_fail_told) { save_fail_told = true; save_fail_note.store(true); } }
    std::uint64_t race_options_word = 0;   // raceopts (records.h): the race's options, from the ticks as they are read
    std::uint64_t ghost_options = 0;       // the options the loaded ghost's folder is for
    ghost::Recorder ghost_rec{[] { const char* e = std::getenv("B3_GHOST_TEST_LAP"); return e ? float(std::atof(e)) : 0.0f; }()};
    ghost::Lap ghost_best;
    std::string ghost_track;       // the route the loaded best lap is for ("" none)
    bool ghost_was_on = false;
    std::size_t ghost_next = 0;    // the next feed index to record
    std::uint64_t ghost_laps = 0, ghost_saved = 0;
    const bool ghost_debug = std::getenv("B3GHOST_DEBUG") != nullptr;
    std::string ghost_debug_last;
    void ghost_load(const std::string& track) {
        view.ghost = nullptr;
        view.ghost_file = -1;
        ghost_track = track;
        ghost_best = ghost::Lap{};
        std::string path;
        if (track.empty()) return;
        adopt_old(ghost_old_folder(), ghost_folder());
        // (readfix: an earlier version's long-named folder too: the better lap of the two)
        if (!ghost::best_for_track(std::vector<std::string>{ghost_folder(), ghost_old_folder()}, track, ghost_best, &path)) return;
        for (std::size_t k = 0; k < view.cars.size(); ++k)
            if (ghost::slug(ghost::last_two(view.cars[k].path), false) == ghost::slug(ghost_best.car, false)) { view.ghost_file = int(k); break; }
        if (view.ghost_file < 0) {
            std::printf("[b3ghost] %s: its car %s is not on this disc: no ghost\n", path.c_str(), ghost_best.car.c_str());
            return;
        }
        view.ghost = &ghost_best;
        std::printf("[b3ghost] ghost for %s: %s, lap %.3f s%s, %zu samples (%s)\n", track.c_str(), ghost_best.car.c_str(), double(ghost_best.time),
                    ghost_best.test ? " (a test lap)" : "", ghost_best.samples.size(), path.c_str());
        std::fflush(stdout);
    }
    void ghost_completed(ghost::Lap& lap) {
        ++ghost_laps;
        lap.track = ghost_track;
        const std::string path = (std::filesystem::path(ghost_folder()) / ghost::file_name(lap.track, lap.car)).string();
        if (!records::writes(o.ghost_dir, records_run())) {   // media1: a replay's lap is not the player's
            std::printf("[b3ghost] lap %llu completed on %s with %s: %.3f s%s: a replay is playing: not saved\n",
                        static_cast<unsigned long long>(ghost_laps), lap.track.c_str(), lap.car.c_str(), double(lap.time), lap.test ? " (a test lap)" : "");
            std::fflush(stdout);
            return;
        }
        // (readfix: the saved lap read first -- one there but not readable now is kept and this lap not saved; one that
        // reads but is no lap is kept beside it as .unread before the new one is saved; bestfile.h)
        ghost::Lap old;
        std::string raw, why_old;
        const bestfile::Old st = bestfile::read(path, raw);
        if (st == bestfile::Old::kHeld) {
            std::printf("[b3ghost] lap %llu completed on %s with %s: %.3f s: %s is there but cannot be read now: kept, this lap not saved\n",
                        static_cast<unsigned long long>(ghost_laps), lap.track.c_str(), lap.car.c_str(), double(lap.time), path.c_str());
            std::fflush(stdout);
            return;
        }
        bool have_old = st == bestfile::Old::kRead && ghost::decode(reinterpret_cast<const std::uint8_t*>(raw.data()), raw.size(), old, &why_old);
        const bool bad_old = st == bestfile::Old::kRead && !have_old;
        if (const std::string od = ghost_old_folder(); !od.empty()) {   // (readfix: an earlier version's lap in the long-named folder)
            std::string r2;
            ghost::Lap l;
            if (bestfile::read((std::filesystem::path(od) / ghost::file_name(lap.track, lap.car)).string(), r2) == bestfile::Old::kRead &&
                ghost::decode(reinterpret_cast<const std::uint8_t*>(r2.data()), r2.size(), l) && (!have_old || ghost::better_lap(l, old))) {
                old = std::move(l);
                have_old = true;
            }
        }
        const bool better = !have_old || ghost::better_lap(lap, old);
        std::printf("[b3ghost] lap %llu completed on %s with %s: %.3f s%s, %zu samples%s\n", static_cast<unsigned long long>(ghost_laps),
                    lap.track.c_str(), lap.car.c_str(), double(lap.time), lap.test ? " (a test lap)" : "", lap.samples.size(),
                    better ? "" : have_old ? " (not better than the saved one)" : "");
        std::string aside;
        if (better && bad_old) {
            if (bestfile::set_aside(path, &aside)) std::printf("[b3ghost] %s did not read (%s): kept as %s\n", path.c_str(), why_old.c_str(), aside.c_str());
            else std::fprintf(stderr, "[b3ghost] %s did not read (%s) and could not be moved aside: kept, this lap not saved\n", path.c_str(), why_old.c_str());
        }
        if (better && (!bad_old || !aside.empty())) {
            std::string why;
            if (ghost::save(path, lap, &why)) {
                ++ghost_saved;
                records::write_word_file(ghost_folder(), options_word());   // (readfix: a shortened folder's word)
                std::printf("[b3ghost] saved to %s\n", path.c_str());
                ghost_load(ghost_track);   // the new best (if it is the track's best) from the next lap on
            } else {
                std::fprintf(stderr, "[b3ghost] %s\n", why.c_str());
                save_failed();   // (readfix: said in the corner too, once)
            }
        }
        std::fflush(stdout);
    }
    // traffic-popin: B3_TRAFFIC_PROBE=1 -- every new race tick through view.h traffic_probe (traffic coming within the
    // 275 m draw radius and leaving it, the fade-in's ticks), whether or not a frame shows it (offscreen runs draw few)
    std::size_t traffic_probed = 0;
    void probe_traffic() {
        static const bool on = std::getenv("B3_TRAFFIC_PROBE") != nullptr;
        if (!on || feed.empty() || !feed.segment().active) return;
        const std::size_t lo = std::max(feed.segment().first, feed.first()), hi = std::min(feed.last(), feed.segment().last_race);
        const SegTicks seg(feed, lo, hi);
        for (std::size_t i = std::max(traffic_probed, lo + 1); i <= hi; ++i) traffic_probe(seg, i);
        traffic_probed = std::max(traffic_probed, hi + 1);
    }

    // after update(): the new ticks to the recorder, the route's best lap loaded when the route changes
    // camfixes (checks: B3_CHASE_TRACE=1): each tick where the chase camera's old choice of the chased car (the nearest
    // race car ahead) is not the player's: the poll, the car taken and its distance, the player's (the moments the
    // drawn-only CAMERA DISTANCE / HEIGHT / FOV offsets jumped to another car)
    std::size_t chase_trace_next = 0;
    void chase_trace() {
        static const int on = [] { const char* e = std::getenv("B3_CHASE_TRACE"); return e && *e ? std::atoi(e) : 0; }();
        if (!on || feed.empty()) return;
        static float prev_d = -1.0f;   // (2: the game camera's distance to the player's car, its jumps logged)
        for (std::size_t i = std::max(chase_trace_next, feed.first()); i <= feed.last(); ++i) {
            const Tick& t = feed.at(i);
            chase_trace_next = i + 1;
            if (!t.cam.valid || !(t.cam.chase > 0.0f) || t.fe_car != 0) continue;
            float b0, r0, b1, r1;
            const std::uint32_t any = chase_target(t.cam, t.vehicles, 0u, b0, r0), own = chase_target(t.cam, t.vehicles, kPlayerRaceCar, b1, r1);
            if (on == 2) {
                const float d = own ? b1 : -1.0f;
                if (d >= 0.0f && prev_d >= 0.0f && std::fabs(d - prev_d) > 0.25f)
                    std::printf("[chase] poll %u: the game camera's distance to the car %.2f -> %.2f m (chase %.2f)\n", t.poll, double(prev_d), double(d),
                                double(t.cam.chase));
                prev_d = d;
            }
            if (any != 0 && any != kPlayerRaceCar)
                std::printf("[chase] poll %u: chase %.2f: the old choice took car %08X at %.1f m (the player's: %s %.1f m)\n", t.poll, double(t.cam.chase), any,
                            double(b0), own ? "ahead at" : "not ahead,", double(own ? b1 : 0.0f));
        }
    }
    void ghosts() {
        const bool on = view.ghost_mode != 0 && !o.ghost_dir.empty();
        if (!on) {
            if (ghost_was_on) { view.ghost = nullptr; view.ghost_file = -1; ghost_track.clear(); ghost_best = ghost::Lap{}; ghost_rec.reset(); }
            ghost_was_on = false;
            ghost_next = feed.empty() ? 0 : feed.last() + 1;
            return;
        }
        const std::string track = ready() ? ghost::last_two(view.route) : std::string();
        if (!feed.empty()) race_options_word = feed.at(feed.last()).race_time.options;   // raceopts (before a load)
        if (!ghost_was_on || (!track.empty() && (track != ghost_track || race_options_word != ghost_options))) {
            ghost_options = race_options_word;   // (another race's options: their own folder's ghost)
            ghost_load(track);
        }
        ghost_was_on = true;
        if (feed.empty()) return;
        for (std::size_t i = std::max(ghost_next, feed.first()); i <= feed.last(); ++i) {
            const Tick& t = feed.at(i);
            race_options_word = t.race_time.options;   // raceopts
            if (ghost_debug) {   // B3GHOST_DEBUG=1: the lap state on change (the mode, the lap, the logic's vtable)
                char b[160];
                std::snprintf(b, sizeof b, "valid %d time attack %d lap %d of %d logic vtable %08X race %d route %s", int(t.lap.valid),
                              int(t.lap.time_attack), t.lap.index, t.lap.laps, t.logic_vtable, int(race_tick(t)), track.c_str());
                if (ghost_debug_last != b || t.poll % 300 == 0) {
                    std::printf("[b3ghost] poll %u: %s (lap time %.3f)\n", t.poll, b, double(t.lap.time));
                    ghost_debug_last = b;
                }
            }
            ghost::TickInput in;
            in.time_attack = !track.empty() && t.lap.valid && t.lap.time_attack && race_tick(t) && t.replay != 2;   // (replayview: not a replay)
            in.index = t.lap.index;
            in.time = t.lap.time;
            for (const Vehicle& v : t.vehicles) {
                if (v.id != kPlayerRaceCar || v.kind != VehicleKind::kRaceCar || v.model < 0 || std::size_t(v.model) >= feed.models().heads.size()) continue;
                const int file = view.car_file(feed.models().heads[std::size_t(v.model)]);
                if (file < 0) break;
                in.have_car = true;
                in.car = ghost::last_two(view.cars[std::size_t(file)].path);
                in.paint = v.paint;
                in.nwheel = v.parts ? std::min(v.nwheel, 6) : 0;
                in.pose.main = v.main;
                in.pose.body = v.body;
                for (int k = 0; k < in.nwheel; ++k) {
                    in.pose.wheel[k] = v.wheel[k];
                    in.pose.wheel_speed = std::max(in.pose.wheel_speed, std::fabs(v.wheel_speed[k]));
                }
                break;
            }
            ghost::Lap done;
            if (ghost_rec.step(in, &done)) ghost_completed(done);
        }
        ghost_next = feed.last() + 1;
    }

    static std::uint32_t b3_f32_bits(float x) { std::uint32_t b; std::memcpy(&b, &x, 4); return b; }   // speedrun1: shot logs

    // speedrun1 (speedrun.h): the speedrun timer. Every tick once, in order, to the tracker (the game's CB3Score timing,
    // read from the tick; the player's car and the route); a finish (or a Time Attack lap) better than the kept best of
    // its event + car replaces it (<speedrun_dir>/..., or this run's memory without a folder). SPEEDRUN TIMER off:
    // nothing runs (no file read or written, nothing drawn).
    speedrun::Tracker sr_tracker;
    bool sr_was_on = false;
    // by file name in its records folder (readfix: the options' folders apart -- a race with TRAFFIC Off has its own
    // best, as its file has): the kept best (time kNone: none), loaded once
    std::map<std::string, speedrun::Best> sr_bests;
    const bool sr_debug = std::getenv("B3_SPEEDRUN_DEBUG") != nullptr;
    std::string sr_debug_last;
    std::string sr_car;   // the player's car as last known in this event (a tick without it keeps it)
    std::string player_car(const Tick& t) {   // the player's race car's file ("COMP/CAR1.BGV"), "" unknown
        for (const Vehicle& v : t.vehicles) {
            if (v.id != kPlayerRaceCar || v.kind != VehicleKind::kRaceCar || v.model < 0 || std::size_t(v.model) >= feed.models().heads.size()) continue;
            const int file = view.car_file(feed.models().heads[std::size_t(v.model)]);
            return file < 0 ? std::string() : ghost::last_two(view.cars[std::size_t(file)].path);
        }
        return {};
    }
    speedrun::Best& sr_best(speedrun::Mode m, const std::string& track, const std::string& car, int laps) {
        const std::string name = speedrun::file_name(m, track, car, laps);
        const std::string path = o.speedrun_dir.empty() ? name : (std::filesystem::path(speedrun_folder()) / name).string();
        auto it = sr_bests.find(path);
        if (it != sr_bests.end()) return it->second;
        speedrun::Best b;
        b.key = speedrun::event_key(m, track, car, laps);
        if (!o.speedrun_dir.empty()) {
            adopt_old(speedrun_old_folder(), speedrun_folder());   // (readfix N17 / N18)
            std::string why, raw;
            speedrun::Best f;
            const bestfile::Old st = bestfile::read(path, raw);
            if (st == bestfile::Old::kRead && speedrun::decode(reinterpret_cast<const std::uint8_t*>(raw.data()), raw.size(), f, &why) && f.key == b.key) {
                b = f;
                std::printf("[speedrun] best of %s: %s, best lap %s (%s)\n", b.key.c_str(), speedrun::time_text(b.time).c_str(),
                            speedrun::time_text(b.best_lap).c_str(), path.c_str());
            } else if (st != bestfile::Old::kNone) {   // (read again before a new best is saved: sr_result)
                std::fprintf(stderr, "[speedrun] %s: %s (not used now)\n", path.c_str(),
                             st == bestfile::Old::kHeld ? "there but not readable now" : why.empty() ? "another event's key" : why.c_str());
            }
        }
        if (const std::string od = speedrun_old_folder(); !od.empty()) {   // (readfix: an earlier version's better marks there)
            std::string raw;
            speedrun::Best f;
            if (bestfile::read((std::filesystem::path(od) / name).string(), raw) == bestfile::Old::kRead &&
                speedrun::decode(reinterpret_cast<const std::uint8_t*>(raw.data()), raw.size(), f) && f.key == b.key)
                speedrun::merge_marks(b, f);
        }
        return sr_bests.emplace(path, b).first->second;
    }
    void sr_result(const speedrun::Result& r) {
        speedrun::Best& b = sr_best(r.mode, r.track, r.car, r.laps);
        bool better = false;
        if (r.kind == speedrun::Mark::kFinish) {
            std::printf("[speedrun] finished %s in %s (%.6f s)\n", b.key.c_str(), speedrun::time_text(r.time).c_str(), double(r.time));
            for (std::size_t k = 0; k < r.splits.size(); ++k)
                std::printf("[speedrun]   lap %zu: %s (%.6f s)\n", k + 1, speedrun::time_text(r.splits[k]).c_str(), double(r.splits[k]));
            if (r.time < b.time) { b.time = r.time; b.splits = r.splits; better = true; }
            for (float s : r.splits) if (s > 0 && s < b.best_lap) { b.best_lap = s; better = true; }
        } else {
            std::printf("[speedrun] lap of %s: %s (%.6f s)\n", b.key.c_str(), speedrun::time_text(r.time).c_str(), double(r.time));
            if (r.time < b.best_lap) { b.best_lap = r.time; better = true; }
        }
        if (!better) return;
        std::printf("[speedrun] a new best for %s\n", b.key.c_str());
        if (o.speedrun_dir.empty()) return;
        if (!records::writes(o.speedrun_dir, records_run())) {   // media1: a replay's time is not the player's
            std::printf("[speedrun] a replay is playing: not saved\n");
            return;
        }
        const std::string path = (std::filesystem::path(speedrun_folder()) / speedrun::file_name(r.mode, r.track, r.car, r.laps)).string();
        std::string why;
        {   // (readfix: the file read again first -- one not readable now is kept and nothing saved; its own better marks are
            // kept in what is saved; one that is no best of this event is kept beside it as .unread; bestfile.h)
            std::string raw, why_old, aside;
            speedrun::Best f;
            const bestfile::Old st = bestfile::read(path, raw);
            if (st == bestfile::Old::kHeld) {
                std::fprintf(stderr, "[speedrun] %s is there but cannot be read now: kept, this best not saved\n", path.c_str());
                return;
            }
            if (st == bestfile::Old::kRead) {
                if (speedrun::decode(reinterpret_cast<const std::uint8_t*>(raw.data()), raw.size(), f, &why_old) && f.key == b.key) {
                    if (f.time < b.time) { b.time = f.time; b.splits = f.splits; }
                    if (f.best_lap < b.best_lap) b.best_lap = f.best_lap;
                } else if (bestfile::set_aside(path, &aside)) {
                    std::printf("[speedrun] %s did not read (%s): kept as %s\n", path.c_str(), why_old.empty() ? "another event's key" : why_old.c_str(), aside.c_str());
                } else {
                    std::fprintf(stderr, "[speedrun] %s did not read and could not be moved aside: kept, this best not saved\n", path.c_str());
                    return;
                }
            }
        }
        if (speedrun::save(path, b, &why)) {
            std::printf("[speedrun] saved to %s\n", path.c_str());
            records::write_word_file(speedrun_folder(), options_word());   // (readfix: a shortened folder's word)
        } else {
            std::fprintf(stderr, "[speedrun] %s\n", why.c_str());
            save_failed();   // (readfix: said in the corner too, once)
        }
    }
    // the tracker sees every tick as the feed keeps it (LiveFeed::on_push: none missed however long a frame or a shot
    // takes); setting 0: no hook, nothing kept
    void speedrun_ticks(int setting) {
        if (setting <= 0) {
            if (sr_was_on) { sr_tracker = speedrun::Tracker{}; sr_bests.clear(); sr_car.clear(); feed.on_push = nullptr; }
            sr_was_on = false;
            return;
        }
        if (!sr_was_on) feed.on_push = [this](const Tick& t) { sr_tick(t); };
        sr_was_on = true;
    }
    void sr_tick(const Tick& t) {
        race_options_word = t.race_time.options;   // raceopts (records.h)
        const std::string track = !view.route.empty() ? ghost::last_two(view.route) : std::string();
        speedrun::TickIn in;
        in.poll = t.poll;
        in.race = !track.empty() && race_tick(t) && t.replay != 2;   // (replayview: the game's replay of a race is no race of the player's)
        in.s = t.score;
        in.track = track;
        in.car = player_car(t);
        if (!in.race) sr_car.clear();
        else if (in.car.empty()) in.car = sr_car;
        else sr_car = in.car;
        const speedrun::Mode m = t.score.valid ? speedrun::mode_of(t.score.logic) : speedrun::Mode::kNone;
        const speedrun::Best* best = in.race && m != speedrun::Mode::kNone && !in.car.empty() ? &sr_best(m, track, in.car, t.score.laps) : nullptr;
        if (sr_debug) {   // B3_SPEEDRUN_DEBUG=1: the game's timing on change (and every 300 polls)
            char b[200];
            std::snprintf(b, sizeof b, "logic %08X race %d state %d finish %d lap %d done %d laps %d", t.score.logic, in.race ? 1 : 0,
                          t.score.state, t.score.finish, t.score.lap, t.score.laps_done, t.score.laps);
            if (sr_debug_last != b || t.poll % 300 == 0) {
                std::printf("[speedrun] poll %u: %s, race time %.6f (%s), lap time %.6f, game timer %.6f\n", t.poll, b, double(t.score.time),
                            speedrun::time_text(t.score.time).c_str(), double(t.score.lap_time), double(t.now));
                sr_debug_last = b;
            }
        }
        speedrun::Result r;
        const std::size_t nm = sr_tracker.marks().size();
        if (sr_tracker.step(in, best, &r)) sr_result(r);
        for (std::size_t k = nm; k < sr_tracker.marks().size(); ++k) {
            const speedrun::Mark& mk = sr_tracker.marks()[k];
            static const char* const kind[] = {"reset", "start", "lap", "finish", "out"};
            std::string what = kind[mk.kind];
            if (mk.kind == speedrun::Mark::kLap) what += " " + std::to_string(mk.lap) + " " + speedrun::time_text(mk.time);
            if (mk.kind == speedrun::Mark::kFinish) what += " " + speedrun::time_text(mk.time);
            std::printf("[speedrun] poll %u: %s (race time %.6f, %s)\n", mk.poll, what.c_str(), double(t.score.time), in.car.c_str());
        }
    }
    // the panel's rows for the tick at feed index i (empty: no timer there)
    std::vector<speedrun::Row> speedrun_rows(int setting, std::size_t i) const {
        if (setting <= 0 || feed.empty() || i < feed.first() || i > feed.last() || !ready()) return {};
        const Tick& t = feed.at(i);
        if (!race_tick(t) || !t.score.valid) return {};
        return speedrun::rows(setting, speedrun::mode_of(t.score.logic), t.score, sr_tracker.marks_at(t.poll));
    }

    // Photo mode (photomode.h): the frame's scene from the free camera `pc` -- the 3D only (no HUD, no pause menu), as
    // b3replay's free camera draws it (a free view: the sky's open cap faded, the bloom of this view, no culling by the
    // game camera, the coronas facing `pc`), the cars at the detail their distance from `pc` asks for, no zoom blur (the
    // game's blur is of its own camera). The game's camera in `f` is left as it is; the view's switches are restored.
    void photo_frame(b3gfx::Device& dev, Frame& f, const Camera& pc, float aspect, bool fog, bool spec, b3gfx::FrameParams& fp,
                     std::vector<b3gfx::DrawItem>& items, float display_aspect = 0) {
        // the player's car drawn whole from the free camera: the game hides it in its bumper and look-back views
        // (IsPlayerVisible: Vehicle::own_hidden), which photo mode can be entered from -- the car then vanished
        for (Vehicle& v : f.vehicles) v.own_hidden = false;
        view.incar_off();   // incar: photo mode's free camera draws the player's car whole (and no mirror)
        b3view::frame_params(view.sky, pc.m.r[3], pc.m.r[2], fog, spec, fp);
        game_view_proj(pc, aspect, fp.view_proj);
        view.car_frame(fp);
        for (int k = 0; k < 3; ++k) f.cam.lod_pos[k] = pc.m.r[3][k];   // the LOD choice (game_lod) from the free camera
        const bool blur = view.show_blur;
        view.show_blur = false;
        view.free_view = true;
        view.corona_view = &pc;
        view.post_frame(f, display_aspect > 0 ? display_aspect : aspect, fp);
        view.render_aspect = aspect;
        view.draw_list(dev, f, feed.models().heads, false, fp.eye, items);
        view.corona_view = nullptr;
        view.free_view = false;
        view.show_blur = blur;
    }
    // photo2 (photo mode's depth of field): the player's car's position in `f` (its focus target; nullptr: not there)
    static const float* player_car(const Frame& f) {
        for (const Vehicle& v : f.vehicles)
            if (v.id == kPlayerRaceCar && v.kind == VehicleKind::kRaceCar) return v.body.r[3];
        return nullptr;
    }
};

// options3 (racetime.h DriverLabels): DRIVER LABELS over the rival cars of a race frame, under the HUD (View::host_ui_list
// slot 1): while the race runs (view 0's score state 2) on the game's chase cameras (not its crash or takedown shots), not in
// split screen. $B3_DRIVER_LABELS=0..3 wins over the setting (tests).
int driver_labels_mode() {
    if (const char* e = std::getenv("B3_DRIVER_LABELS"); e && e[0] >= '0' && e[0] <= '3' && !e[1]) return e[0] - '0';
    return std::clamp(PcPage::instance().settings().driver_labels, 0, 3);
}
// photolang (gameface.h): the game's font (GlobalFont, else the first captured) with its texture's pixels, the face our
// own pictures draw Japanese with (photo mode's words, the notices); made again when the captured fonts or the font's
// texture change; null until both are captured. Render thread only.
// (review: what the copy was made from, beyond the pointers and the fonts' serial -- a new texture at the old address with
// the serial unchanged, after a language change, must not keep the old pixels: its size, its glyph count and a hash of
// its pixels sampled across it)
std::uint64_t face_source_key(const HostFont& font, const HudTexture& tex) {
    std::uint64_t h = 1469598103934665603ull;
    auto eat = [&h](std::uint64_t v) { h = (h ^ v) * 1099511628211ull; };
    eat(std::uint64_t(tex.w) << 32 | std::uint32_t(tex.h));
    eat(std::uint64_t(tex.img_w) << 32 | std::uint32_t(tex.img_h));
    eat(std::uint64_t(tex.tw) << 32 | std::uint32_t(tex.th));
    eat(font.glyphs.size());
    eat(face_pixels_key(tex.rgba, tex.img_w, tex.img_h));
    for (const HostFontGlyph& g : font.glyphs) eat(std::uint64_t(g.code) << 32 | std::uint32_t(std::lround(g.u * 64.0f + g.v * 4096.0f)));
    return h;
}
const GameFace* game_face(const LiveScene& ls) {
    static GameFace face;
    static const HostFonts* fonts_at = nullptr;
    static std::uint32_t serial_at = 0;
    static const HudTexture* tex_at = nullptr;
    static std::uint64_t key_at = 0;
    if (ls.feed.empty()) return face.ok() ? &face : nullptr;
    const std::shared_ptr<const HostFonts>& fonts = ls.feed.at(ls.feed.last()).host_fonts;
    if (!fonts) return face.ok() ? &face : nullptr;
    const HostFont* font = nullptr;
    const HudTexture* tex = nullptr;
    bool global = false;
    for (const HostFont& f : fonts->fonts) {
        if (f.glyphs.empty() || global) continue;
        for (const auto& [id, t] : ls.feed.models().hud.textures)
            if (t && t->ok && t->raster == f.raster && t->w > 0 && t->h > 0 && !t->rgba.empty()) {
                global = t->name == "GlobalFont";
                if (global || !font) { font = &f; tex = t.get(); }
                break;
            }
    }
    if (!font || !tex) return face.ok() ? &face : nullptr;
    const std::uint64_t key = face_source_key(*font, *tex);
    if (fonts.get() == fonts_at && fonts->serial == serial_at && tex == tex_at && key == key_at) return face.ok() ? &face : nullptr;
    fonts_at = fonts.get();
    serial_at = fonts->serial;
    tex_at = tex;
    key_at = key;
    GameFace f;
    f.img_w = tex->img_w > 0 ? tex->img_w : tex->w;
    f.img_h = tex->img_h > 0 ? tex->img_h : tex->h;
    f.rgba = tex->rgba;
    f.scale_x = font->scale_x;
    f.scale_y = font->scale_y;
    const float nu = float(tex->tw) / float(tex->w) * float(f.img_w), nv = float(tex->th) / float(tex->h) * float(f.img_h);
    for (const HostFontGlyph& g : font->glyphs) {   // (u, v as HostUiQuad takes them: x TEX0 size / size, to the pixels)
        GameFace::Glyph o;
        o.code = g.code;
        o.u0 = g.u * nu;
        o.v0 = g.v * nv;
        o.u1 = (g.u + g.w) * nu;
        o.v1 = (g.v + g.h) * nv;
        o.w = g.w;
        o.h = g.h;
        o.ox = g.ox;
        o.oy = g.oy;
        o.advance = g.advance;
        f.glyphs.push_back(o);
        f.line = std::max(f.line, g.oy + g.h);
    }
    f.serial = face.serial + 1;
    face = std::move(f);
    return face.ok() ? &face : nullptr;
}

// nemesis: a text of the port's in the PC SETTINGS language, as the game's font draws it (UTF-16, the BMP)
std::u16string ui_text16(const std::string& english) {
    const std::string s = b3settings::translate_text(english, PcPage::instance().ui_language());
    std::u16string o;
    for (std::size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        unsigned cp = c, n = 0;
        if (c >= 0xF0) { cp = c & 0x07u; n = 3; } else if (c >= 0xE0) { cp = c & 0x0Fu; n = 2; } else if (c >= 0xC0) { cp = c & 0x1Fu; n = 1; }
        ++i;
        for (unsigned k = 0; k < n && i < s.size(); ++k, ++i) cp = cp << 6 | (static_cast<unsigned char>(s[i]) & 0x3Fu);
        o.push_back(cp < 0x10000u ? char16_t(cp) : u'?');
    }
    return o;
}
void driver_labels_list(LiveScene& ls, DriverLabels& dl, b3gfx::Device& dev, const Frame& f, const float view_proj[16], float aspect,
                        std::vector<b3gfx::DrawItem>& items, int h, int w) {
    const int mode = driver_labels_mode();
    const bool nemesis = f.nemesis_slot >= 0;   // nemesis: its label (whatever the setting) and the race start's banner
    if ((mode == kDriverLabelsOff && !nemesis) || f.split || ls.feed.empty()) return;
    const bool racing = f.cam.chase > 0.5f && ls.feed.at(std::min<std::size_t>(f.tick, ls.feed.last())).score.state == 2;
    if (!racing && !f.nemesis_banner) return;
    const std::vector<DriverLabel> labels = racing ? driver_labels_place(f.vehicles, view_proj, aspect, f.nemesis_slot) : std::vector<DriverLabel>{};
    const std::u16string word = ui_text16("NEMESIS"), banner = f.nemesis_banner ? ui_text16("YOUR NEMESIS IS HERE") : std::u16string();
    ls.view.host_ui_hud_textures = &ls.feed.models().hud.textures;
    ls.view.host_ui_list(dev, dl.ui(ls.feed.at(ls.feed.last()).host_fonts, ls.feed.models().hud.textures, labels, mode,
                                    PcPage::instance().settings().speed_units, word, banner),
                         aspect, items, h, w, 1);
}

// todrace (racetime.h): the track page's DAY / NIGHT label for the record `rt`: the device in use, the TIME OF DAY action's
// first key and gamepad input, the PC SETTINGS language; what Default gives is the view's TIME OF DAY ($B3_NIGHT too)
std::shared_ptr<const HostUi> race_time_ui(RaceTimeLabel& label, const LiveScene& ls, PcPage& page, const HostRaceTime& rt) {
    if (ls.feed.empty()) return nullptr;
    const b3native::input::Controls c = NativePad::instance().controls();
    constexpr std::size_t a = std::size_t(b3native::input::PortAction::RaceTime);
    const std::uint16_t key = c.port.keys[a].empty() ? 0 : c.port.keys[a].front();
    const b3native::input::PadInput pad = c.port.pad[a].empty() ? b3native::input::PadInput::None : c.port.pad[a].front();
    return label.ui(ls.feed.at(ls.feed.last()).host_fonts, ls.feed.models().hud.textures, rt.label_choice, rt.label_opacity,
                    ls.view.night.on, ls.view.prompt_device, key, pad, page.ui_language());
}

// records3 (tools/native/records_view.h): the RECORDS page's board label for the record `rb` -- "BOARD: <title>" in the PC
// SETTINGS language (the board's own words as its folder has them), with the RECORDS BOARD action's first key or input
std::shared_ptr<const HostUi> records_board_ui(RaceTimeLabel& label, const LiveScene& ls, PcPage& page, const HostRecordsBoard& rb) {
    if (ls.feed.empty() || !rb.opacity) return nullptr;
    const b3native::input::Controls c = NativePad::instance().controls();
    constexpr std::size_t a = std::size_t(b3native::input::PortAction::RecordsBoard);
    const std::uint16_t key = c.port.keys[a].empty() ? 0 : c.port.keys[a].front();
    const b3native::input::PadInput pad = c.port.pad[a].empty() ? b3native::input::PadInput::None : c.port.pad[a].front();
    const std::string lang = page.ui_language();
    const std::string title = rb.title == "YOUR RECORDS" ? b3settings::translate_text("YOUR RECORDS", lang) : rb.title;
    return label.ui(ls.feed.at(ls.feed.last()).host_fonts, ls.feed.models().hud.textures, 0, rb.opacity, ls.view.night.on,
                    ls.view.prompt_device, key, pad, lang, b3settings::translate_text("BOARD", lang) + ": " + title);
}

// records5 (tools/native/achievements.h): the achievement popup -- "ACHIEVEMENT UNLOCKED: <title>" (the header and, from
// achl10n, the title in the PC SETTINGS language), right-aligned above the prompt bar in the game's font, in gold
constexpr float kAchRight = 603.0f, kAchMid = 352.0f;
constexpr std::uint32_t kAchGold = 0x0040C8F0u;   // RGB 240, 200, 64 (red in the low byte)
std::shared_ptr<const HostUi> achievement_ui(RaceTimeLabel& label, const LiveScene& ls, PcPage& page, const HostAchievement& ac) {
    if (ls.feed.empty() || !ac.opacity) return nullptr;
    const std::string lang = page.ui_language();
    const std::string text = (ac.header.empty() ? std::string() : b3settings::translate_text(ac.header, lang) + ": ") +
                             b3settings::translate_text(ac.title, lang);
    return label.ui(ls.feed.at(ls.feed.last()).host_fonts, ls.feed.models().hud.textures, 0, ac.opacity, ls.view.night.on,
                    ls.view.prompt_device, 0, b3native::input::PadInput::None, lang, text, kAchRight, kAchMid, kAchGold);
}

// records3: the RECORDS page's "Boards" prompt in the page's prompt bar (paintsel.h's prompt with the RECORDS BOARD
// button: Square, the keyboard's key), while the card has a board
std::shared_ptr<const HostUi> boards_prompt_ui(PaintSelPrompt& prompt, const LiveScene& ls, PcPage& page, const HostRecordsBoard& rb) {
    if (ls.feed.empty() || !rb.opacity || rb.boards == 0) return nullptr;
    const b3native::input::Controls c = NativePad::instance().controls();
    constexpr std::size_t a = std::size_t(b3native::input::PortAction::RecordsBoard);
    const std::uint16_t key = c.port.keys[a].empty() ? 0 : c.port.keys[a].front();
    return prompt.ui(ls.feed.at(ls.feed.last()).host_fonts, ls.feed.models().hud.textures, rb.opacity, ls.view.prompt_device,
                     ls.view.prompt_keys, key, page.ui_language(), PadButton::kSquare, "Boards");
}

// paintsel (paintsel.h): the PAINT prompt on SELECT CAR for the record `ps`: the device in use (a pad: its glyph positions,
// the menus' Circle where the player's layout puts it), the CAR PAINT PANEL key, the PC SETTINGS language
std::shared_ptr<const HostUi> paint_sel_ui(PaintSelPrompt& prompt, const LiveScene& ls, PcPage& page, const HostPaintSel& ps) {
    if (ls.feed.empty()) return nullptr;
    const b3native::input::Controls c = NativePad::instance().controls();
    constexpr std::size_t a = std::size_t(b3native::input::PortAction::PaintPanel);
    const std::uint16_t key = c.port.keys[a].empty() ? 0 : c.port.keys[a].front();
    return prompt.ui(ls.feed.at(ls.feed.last()).host_fonts, ls.feed.models().hud.textures, ps.opacity, ls.view.prompt_device,
                     ls.view.prompt_keys, key, page.ui_language());
}

// online3 (tools/native/online_ui.h): FRIENDS' status dots, one before each row's name (the rows indented for them): a
// filled disc in the status colour (green online, amber in a game, red offline) with a dark rim, at the ONLINE page's list
// rows (640 x 448 units: the row centres 135 + 30 per row, measured on the page; the dot's centre at x 96). Drawn only.
std::shared_ptr<const HostUi> friend_dots_ui(const HostFriendDots& d) {
    static HostFriendDots last;
    static std::shared_ptr<HostUi> built;
    static std::uint32_t serial = 0;
    if (built && d.rows == last.rows && std::equal(d.colour, d.colour + 8, last.colour)) return built;
    last = d;
    auto ui = std::make_shared<HostUi>();
    ui->serial = ++serial;
    ui->paths = {""};
    constexpr float kX = 96.0f, kY0 = 135.0f, kDy = 30.0f, kR = 5.0f;
    constexpr std::uint32_t kColour[4] = {0, 0xFF5AD23Cu, 0xFF28B4F0u, 0xFF3C3CDCu};   // RGBA, red in the low byte
    auto disc = [&](float cx, float cy, float r, std::uint32_t rgba) {   // a 16-gon as 8 quads of two fan triangles each
        constexpr int kN = 16;
        for (int k = 0; k < kN; k += 2) {
            HostUiQuad q;
            const float a[3] = {6.2831853f * float(k) / kN, 6.2831853f * float(k + 1) / kN, 6.2831853f * float(k + 2) / kN};
            q.x[0] = cx, q.y[0] = cy;
            for (int j = 0; j < 3; ++j) q.x[j + 1] = cx + r * std::cos(a[j]), q.y[j + 1] = cy + r * std::sin(a[j]);
            for (int j = 0; j < 4; ++j) q.u[j] = q.v[j] = 0.5f;
            q.rgba = rgba;
            q.path = 0;
            ui->quads.push_back(q);
        }
    };
    for (int i = 0; i < d.rows; ++i) {
        if (!d.colour[i]) continue;
        const float y = kY0 + kDy * float(i);
        disc(kX, y, kR + 1.5f, 0xC0000000u);
        disc(kX, y, kR, kColour[d.colour[i] & 3]);
    }
    built = ui;
    return built;
}

// replayview (racetime.h): the REPLAY prompt: the device in use, the REPLAY key, the PC SETTINGS language
std::shared_ptr<const HostUi> replay_prompt_ui(ReplayPrompt& prompt, const LiveScene& ls, PcPage& page, bool shown) {
    if (ls.feed.empty()) return nullptr;
    const b3native::input::Controls c = NativePad::instance().controls();
    constexpr std::size_t a = std::size_t(b3native::input::PortAction::Replay);
    const std::uint16_t key = c.port.keys[a].empty() ? 0 : c.port.keys[a].front();
    // readfix (N20): a pad's glyph from the REPLAY action's pad binding (as the race time's label), not a fixed Square
    const b3native::input::PadInput pin = c.port.pad[a].empty() ? b3native::input::PadInput::None : c.port.pad[a].front();
    PadButton bound = PadButton::kSquare;
    const int pad = race_time_pad_glyph(pin, bound) ? int(bound) : -2;
    return prompt.ui(ls.feed.at(ls.feed.last()).host_fonts, ls.feed.models().hud.textures, shown, ls.view.prompt_device, key,
                     page.ui_language(), pad);
}

// online (2026-12-13): the waiting room's host Start prompt (the FRIENDS dots record's start bit): START (Space on a keyboard)
std::shared_ptr<const HostUi> start_prompt_ui(ReplayPrompt& prompt, const LiveScene& ls, PcPage& page) {
    if (ls.feed.empty()) return nullptr;
    return prompt.ui(ls.feed.at(ls.feed.last()).host_fonts, ls.feed.models().hud.textures, true, ls.view.prompt_device, 44 /* Space: the waiting room's Start on a keyboard (b3r_room_keys) */,
                     page.ui_language());
}

using DisplayClock = DisplayClockT<LiveFeed>;
double pct(std::vector<double> v, double p);   // below

// perf1 (docs/native-renderer.md §33): low mode's correction blend. Past the newest tick the camera and the cars are
// extrapolated from the last two ticks; when the next tick arrives the pose computed with it differs from the
// extrapolated one (the chase camera's bob and the cars' contacts are not linear: one tick's miss is 4 mm median, 24 cm
// p99 in the fri1 recording), and that difference used to show at once as a jump. Now it is kept as a rigid correction per
// object (C = new^-1 x old, row vectors: the shown pose new x C equals the old one at that instant) that decays to the
// identity with time constant `ms`; the camera and each car (all its world matrices, by id) get their own. A cut (a
// correction moving more than 2 m) or a new segment drops them. Off in smooth / newest mode and with ms 0.
struct MotionBlend {
    struct D34 { double r[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 0}}; };   // row vectors, as Mat34, in double
    static D34 d(const Mat34& m) { D34 o; for (int i = 0; i < 4; ++i) for (int j = 0; j < 3; ++j) o.r[i][j] = m.r[i][j]; return o; }
    static D34 mul(const D34& a, const D34& b) {   // apply a, then b
        D34 o;
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 3; ++j)
                o.r[i][j] = a.r[i][0] * b.r[0][j] + a.r[i][1] * b.r[1][j] + a.r[i][2] * b.r[2][j] + (i == 3 ? b.r[3][j] : 0.0);
        return o;
    }
    static D34 inv(const D34& m) {   // affine inverse (3x3 by cofactors, then the translation)
        const auto& r = m.r;
        const double det = r[0][0] * (r[1][1] * r[2][2] - r[1][2] * r[2][1]) - r[0][1] * (r[1][0] * r[2][2] - r[1][2] * r[2][0]) +
                           r[0][2] * (r[1][0] * r[2][1] - r[1][1] * r[2][0]);
        D34 o;
        if (std::fabs(det) < 1e-12) return o;
        o.r[0][0] = (r[1][1] * r[2][2] - r[1][2] * r[2][1]) / det;
        o.r[0][1] = (r[0][2] * r[2][1] - r[0][1] * r[2][2]) / det;
        o.r[0][2] = (r[0][1] * r[1][2] - r[0][2] * r[1][1]) / det;
        o.r[1][0] = (r[1][2] * r[2][0] - r[1][0] * r[2][2]) / det;
        o.r[1][1] = (r[0][0] * r[2][2] - r[0][2] * r[2][0]) / det;
        o.r[1][2] = (r[0][2] * r[1][0] - r[0][0] * r[1][2]) / det;
        o.r[2][0] = (r[1][0] * r[2][1] - r[1][1] * r[2][0]) / det;
        o.r[2][1] = (r[0][1] * r[2][0] - r[0][0] * r[2][1]) / det;
        o.r[2][2] = (r[0][0] * r[1][1] - r[0][1] * r[1][0]) / det;
        for (int j = 0; j < 3; ++j) o.r[3][j] = -(r[3][0] * o.r[0][j] + r[3][1] * o.r[1][j] + r[3][2] * o.r[2][j]);
        return o;
    }
    static void decay(D34& c, double k) {   // c -> I + (c - I) k
        static const double I[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 0}};
        for (int r = 0; r < 4; ++r) for (int j = 0; j < 3; ++j) c.r[r][j] = I[r][j] + (c.r[r][j] - I[r][j]) * k;
    }
    // how far the correction moves the object at `at` (its position): |at C - at| plus its rotation's largest entry
    static double moves(const D34& c, const float at[3]) {
        double m = 0;
        for (int j = 0; j < 3; ++j) {
            const double p = at[0] * c.r[0][j] + at[1] * c.r[1][j] + at[2] * c.r[2][j] + c.r[3][j];
            m = std::max(m, std::fabs(p - at[j]));
            for (int i = 0; i < 3; ++i) m = std::max(m, std::fabs(c.r[i][j] - (i == j ? 1.0 : 0.0)));
        }
        return m;
    }
    static Mat34 apply(const Mat34& m, const D34& c) {
        const D34 o = mul(d(m), c);
        Mat34 r;
        for (int i = 0; i < 4; ++i) for (int j = 0; j < 3; ++j) r.r[i][j] = float(o.r[i][j]);
        return r;
    }
    static float dist(const float a[3], const float b[3]) {
        return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
    }

    double ms = 0;
    std::size_t newest = ~std::size_t(0);
    std::uint64_t seg = ~0ull, last_ns = 0;
    D34 cam;
    bool cam_on = false;
    std::map<std::uint32_t, D34> cars;
    void reset() { cam_on = false; cars.clear(); }
    void apply(const LiveScene& ls, double x, bool interpolate, Frame& f, std::uint64_t now) {
        const std::size_t hi = ls.feed.last();
        const std::uint64_t sid = ls.feed.segment().id;
        if (ms <= 0 || !interpolate || sid != seg) { reset(); seg = sid; newest = hi; last_ns = now; return; }
        const double k = std::exp(-double(now - last_ns) * 1e-6 / ms);
        last_ns = now;
        if (cam_on) { decay(cam, k); cam_on = f.cam.valid && moves(cam, f.cam.m.r[3]) > 1e-5; }
        for (auto it = cars.begin(); it != cars.end();) { decay(it->second, k); it = std::next(it); }
        if (newest < hi && newest >= ls.feed.first()) {   // a new tick: the jump between the pose with the old ticks and with it
            Frame g;
            if (ls.frame(x, interpolate, g, newest)) {
                // shown = new x C must equal the shown old x C_prev now: C = new^-1 x old x C_prev
                if (g.cam.valid && f.cam.valid && dist(g.cam.m.r[3], f.cam.m.r[3]) < 2.0f) {
                    cam = mul(inv(d(f.cam.m)), mul(d(g.cam.m), cam_on ? cam : D34{}));
                    cam_on = true;
                } else {
                    cam_on = false;
                }
                std::map<std::uint32_t, D34> next;
                for (const auto& v : f.vehicles) {
                    if (v.id == 0) continue;
                    for (const auto& w : g.vehicles)
                        if (w.id == v.id && w.data == v.data) {
                            if (dist(w.main.r[3], v.main.r[3]) >= 2.0f) break;
                            const auto prev = cars.find(v.id);
                            next[v.id] = mul(inv(d(v.main)), mul(d(w.main), prev != cars.end() ? prev->second : D34{}));
                            break;
                        }
                }
                cars.swap(next);
            }
        }
        newest = hi;
        if (cam_on) f.cam.m = apply(f.cam.m, cam);
        for (auto& v : f.vehicles) {
            const auto it = cars.find(v.id);
            if (it == cars.end()) continue;
            if (moves(it->second, v.main.r[3]) < 1e-5) continue;
            const D34& c = it->second;
            v.main = apply(v.main, c);
            v.body = apply(v.body, c);
            for (int j = 0; j < v.nwheel; ++j) v.wheel[j] = apply(v.wheel[j], c);
            for (int j = 0; j < v.nbit; ++j) v.bit[j] = apply(v.bit[j], c);
        }
    }
};

// remotecar (netcode plan step 5, §3b; include/b3live/remote_smooth.h): an online race's remote cars (the network car
// slots) drawn with the game's network corrections' kinks eased out. Each tick's pose of a remote car is fed in order, up to
// the tick after the shown moment (the kink at a tick is known once the tick after it is); the shown pose is the game's
// with a decaying offset (critically damped, B3_REMOTE_SMOOTH_MS, default 250; B3_REMOTE_SMOOTH=0: off), the car's body,
// wheels and loose parts moved with it. Drawing only: the game simulates, collides and takes down against its own pose.
// Offline no car is in those slots: nothing changes.
struct RemoteCarDraw {
    b3live::RemoteSmooth smooth{[] { const char* e = std::getenv("B3_REMOTE_SMOOTH_MS"); return (e && *e ? std::atof(e) : 250.0) / 1000.0; }()};
    bool on = [] { const char* e = std::getenv("B3_REMOTE_SMOOTH"); return !(e && e[0] == '0'); }();
    std::size_t fed = ~std::size_t(0);
    std::uint64_t seg = ~0ull;
    static b3live::Pose34 pose(const Mat34& m) {
        b3live::Pose34 p;
        for (int i = 0; i < 4; ++i) for (int j = 0; j < 3; ++j) p.r[i][j] = m.r[i][j];
        return p;
    }
    static Mat34 mat(const b3live::Pose34& p) {
        Mat34 m;
        for (int i = 0; i < 4; ++i) for (int j = 0; j < 3; ++j) m.r[i][j] = float(p.r[i][j]);
        return m;
    }
    void apply(const LiveScene& ls, double x, Frame& f) {
        if (!on || ls.feed.empty()) return;
        const std::uint64_t sid = ls.feed.segment().id;
        if (sid != seg) { smooth.reset(); seg = sid; fed = ~std::size_t(0); }
        const std::size_t lo = std::max(ls.feed.segment().first, ls.feed.first()), hi = ls.feed.last();
        if (hi < lo || x < double(lo)) return;
        const std::size_t upto = std::min(hi, std::size_t(std::floor(x)) + 1);
        std::size_t k = fed == ~std::size_t(0) || fed < lo || fed > hi ? (upto >= lo + 2 ? upto - 2 : lo) : fed + 1;
        for (; k <= upto; ++k) {
            for (const Vehicle& v : ls.feed.at(k).vehicles)
                if (v.kind == VehicleKind::kRaceCar && b3live::is_network_car(v.id)) smooth.tick(v.id, k, pose(v.main), v.net_crash, v.net_sim);   // (extrapcap: the crash flag)
            fed = k;
        }
        if (fed == ~std::size_t(0) || fed < 1) return;
        const double since = std::max(0.0, x - double(fed - 1)) / 60.0;   // (the state: at tick fed - 1)
        for (Vehicle& v : f.vehicles) {
            if (v.kind != VehicleKind::kRaceCar || !b3live::is_network_car(v.id)) continue;
            b3live::Pose34 shown;
            if (!smooth.shown(v.id, since, shown)) continue;
            const b3live::Pose34 t = b3live::pose_mul(b3live::pose_inv(pose(v.main)), shown);   // main x t = shown
            v.main = mat(shown);
            v.body = mat(b3live::pose_mul(pose(v.body), t));
            for (int j = 0; j < v.nwheel; ++j) v.wheel[j] = mat(b3live::pose_mul(pose(v.wheel[j]), t));
            for (int j = 0; j < v.nbit; ++j) v.bit[j] = mat(b3live::pose_mul(pose(v.bit[j]), t));
        }
    }
};

// lat1: the display position of the latency mode.
//   low (default): the schedule clock (DisplayClockT::step_sched; the feed's latch stamps), else step() with `delay`
//   smooth: the arrival clock with `delay` (1.5 ticks: the behaviour before lat1)
//   newest: the newest tick as it arrives, no blend (60 Hz steps)
enum class Latency { kLow, kSmooth, kNewest };
Latency latency_mode(const LiveOptions& o) {
    return o.latency == "smooth" ? Latency::kSmooth : o.latency == "newest" ? Latency::kNewest : Latency::kLow;
}
double display_x(DisplayClock& c, const LiveFeed& f, const LiveOptions& o, double delay, std::uint64_t now) {
    // fastload1 (fastforward.h, clock.h ff_newest): an unpaced load shows its newest tick, and the clock resumes after it
    // without a step back
    if (c.ff_newest(f, fast_forward().load(std::memory_order_relaxed), latency_mode(o) == Latency::kLow)) {
        c.age_ms = (double(now) - double(f.arrival_ns(f.last()))) * 1e-6;
        return c.x;
    }
    switch (latency_mode(o)) {
    case Latency::kSmooth: return c.ff_after(f, c.step(f, delay, now));
    case Latency::kNewest: {
        c.x = double(f.last());
        c.ff_floor = -1;
        c.init = false;
        c.starved = true;
        c.age_ms = c.latch_age_ms(f, c.x, now);
        if (c.age_ms < 0) c.age_ms = (double(now) - double(f.arrival_ns(f.last()))) * 1e-6;
        return c.x;
    }
    case Latency::kLow: break;
    }
    return c.ff_after(f, c.step_sched(f, o.margin_ms, delay, now, o.lead));
}

// lat1: --latency-log <csv>: per drawn frame (race and front end) and per scripted input event, host steady-clock times
// for latency analysis. Kept in memory, written when the loop ends.
//   F,<t_loop>,<t_clock>,<newest poll>,<its arrival>,<shown poll>,<shown frac x1e6>,<next poll>,<t_done>,<latch age us>,
//     <cam xyz>,<view 2 cam xyz>,<player 1 car xyz>,<player 2 car xyz> (split2p: the drawn positions; none: 0)
//   I,<event>,<feed poll>,<t_sent>,<scancode>,<down>
//   T,<poll>,<pushed>,<stamp>,<drained>          every tick received: the hook's hand-over, its latch stamp, the drain
//     ,<ticks per frame>,<cam xyz>,<view 2 cam xyz>,<player 1 car xyz>,<player 2 car xyz> (split2p: the tick's own; none: 0)
// t_loop: the frame's loop start (events, drain); t_clock: the display clock's sample; t_done: offscreen: the read-back
// finished (GPU done); window: the present was submitted.
struct LatencyLog {
    // split2p: + player 2's drawn camera (split frames; else 0) and the two local players' drawn car positions (absent: 0)
    struct Row { std::uint64_t loop, clock, newest_ns, done; std::uint32_t newest, shown, next; std::int32_t frac, age_us; float cam[3], cam2[3], car[2][3]; std::int32_t margin_us = 0; };
    std::vector<Row> rows;
    // split2p: + the tick's ticks per frame (CB3Game +0x2DA84), its cameras (view 2's: split ticks) and the two players' cars
    struct TickRow { std::uint32_t poll; std::uint64_t pushed, stamp, drained; int tpf; float cam[3], cam2[3], car[2][3]; };
    std::vector<TickRow> ticks;
    std::uint64_t seen_total = 0;
    void drained(const LiveFeed& f, std::uint64_t now) {   // after each drain: the ticks it added
        if (!on() || f.empty()) return;
        const std::uint64_t got = f.ticks_total - seen_total;
        seen_total = f.ticks_total;
        const std::size_t n = std::size_t(std::min<std::uint64_t>(got, f.last() - f.first() + 1));
        for (std::size_t i = f.last() + 1 - n; i <= f.last(); ++i) {
            {
                const Tick& t = f.at(i);
                TickRow tr{t.poll, f.arrival_ns(i), f.sched_ns(i), now, t.ticks_per_frame, {}, {}, {}};
                if (t.cam.valid) std::memcpy(tr.cam, t.cam.m.r[3], sizeof tr.cam);
                if (t.split && t.view2.valid) std::memcpy(tr.cam2, t.view2.cam.m.r[3], sizeof tr.cam2);
                for (const Vehicle& v : t.vehicles)
                    if (v.kind == VehicleKind::kRaceCar && (v.player == 0 || v.player == 1)) std::memcpy(tr.car[v.player], v.main.r[3], sizeof tr.car[0]);
                ticks.push_back(tr);
            }
            // one tick of extrapolation against the tick that then came (the prediction error): the camera position
            // and the first race car's, in a race with the camera moving that tick (no cut, no 2-tick hold)
            if (i < f.first() + 2) continue;
            const Tick &a = f.at(i - 2), &b = f.at(i - 1), &c = f.at(i);
            const auto miss = [](const float* pa, const float* pb, const float* pc, float& moved) {
                float e = 0, m = 0;
                for (int j = 0; j < 3; ++j) { const float p = 2 * pb[j] - pa[j]; e += (p - pc[j]) * (p - pc[j]); m += (pc[j] - pb[j]) * (pc[j] - pb[j]); }
                moved = std::sqrt(m);
                return std::sqrt(e);
            };
            float moved = 0;
            if (a.cam.valid && b.cam.valid && c.cam.valid) {
                const float e = miss(a.cam.m.r[3], b.cam.m.r[3], c.cam.m.r[3], moved);
                if (moved > 0.01f && moved < 5.0f && e < 5.0f) cam_err.push_back(e);
            }
            const auto car = [](const Tick& t) -> const Vehicle* { for (const auto& v : t.vehicles) if (v.kind == VehicleKind::kRaceCar) return &v; return nullptr; };
            const Vehicle *va = car(a), *vb = car(b), *vc = car(c);
            if (va && vb && vc && va->id == vb->id && vb->id == vc->id) {
                const float e = miss(va->main.r[3], vb->main.r[3], vc->main.r[3], moved);
                if (moved > 0.01f && moved < 5.0f) car_err.push_back(e);
            }
        }
    }
    std::vector<double> cam_err, car_err;   // m
    std::string path;
    bool on() const { return !path.empty(); }
    void frame(const LiveFeed& f, const Frame& fr, const DisplayClock& c, std::uint64_t loop, std::uint64_t clock, std::uint64_t done) {
        if (!on() || f.empty()) return;
        const std::size_t i = std::min(fr.tick, f.last());
        // an extrapolated frame (alpha > 1) shows tick i + 1 fully plus the extrapolated part
        const bool ex = fr.alpha > 1.0f && i < f.last();
        const std::uint32_t shown = ex ? f.at(i + 1).poll : f.at(i).poll, next = ex ? shown : i < f.last() ? f.at(i + 1).poll : f.at(i).poll;
        Row r{loop, clock, f.arrival_ns(f.last()), done, f.at(f.last()).poll, shown, next,
              std::int32_t(double(ex ? fr.alpha - 1.0f : fr.alpha) * 1e6), std::int32_t(std::clamp(c.latch_age_ms(f, double(i) + double(fr.alpha), done) * 1e3, -1e9, 1e9)),
              {fr.cam.m.r[3][0], fr.cam.m.r[3][1], fr.cam.m.r[3][2]}, {}, {}};   // perf1: the drawn camera (motion per frame)
        r.margin_us = std::int32_t(c.margin_ms * 1e3);   // stutter: the schedule margin in use (last column)
        if (fr.split) std::memcpy(r.cam2, fr.cam2.m.r[3], sizeof r.cam2);   // split2p
        for (const Vehicle& v : fr.vehicles)
            if (v.kind == VehicleKind::kRaceCar && (v.player == 0 || v.player == 1)) std::memcpy(r.car[v.player], v.main.r[3], sizeof r.car[0]);
        rows.push_back(r);
    }
    void write(const LiveOptions& o, const char* present, int fif) const {
        if (!on()) return;
        std::FILE* out = std::fopen(path.c_str(), "w");
        if (!out) { std::fprintf(stderr, "[b3live] cannot write %s\n", path.c_str()); return; }
        std::fprintf(out, "# b3lat-render 1 mode=%s margin_ms=%.2f delay=%.2f present=%s frames_in_flight=%d bench=%dx%d\n", o.latency.c_str(),
                     o.margin_ms, o.delay, present, fif, o.bench_w, o.bench_h);
        for (const Row& r : rows)
            std::fprintf(out, "F,%llu,%llu,%u,%llu,%u,%d,%u,%llu,%d,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%d\n", static_cast<unsigned long long>(r.loop),
                         static_cast<unsigned long long>(r.clock), r.newest, static_cast<unsigned long long>(r.newest_ns), r.shown, r.frac, r.next,
                         static_cast<unsigned long long>(r.done), r.age_us, double(r.cam[0]), double(r.cam[1]), double(r.cam[2]), double(r.cam2[0]),
                         double(r.cam2[1]), double(r.cam2[2]), double(r.car[0][0]), double(r.car[0][1]), double(r.car[0][2]), double(r.car[1][0]),
                         double(r.car[1][1]), double(r.car[1][2]), r.margin_us);
        for (const TickRow& t : ticks)
            std::fprintf(out, "T,%u,%llu,%llu,%llu,%d,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f\n", t.poll,
                         static_cast<unsigned long long>(t.pushed), static_cast<unsigned long long>(t.stamp), static_cast<unsigned long long>(t.drained),
                         t.tpf, double(t.cam[0]), double(t.cam[1]), double(t.cam[2]), double(t.cam2[0]), double(t.cam2[1]), double(t.cam2[2]),
                         double(t.car[0][0]), double(t.car[0][1]), double(t.car[0][2]), double(t.car[1][0]), double(t.car[1][1]), double(t.car[1][2]));
        std::fclose(out);
        std::printf("[b3live] latency log: %zu frames -> %s\n", rows.size(), path.c_str());
        if (!cam_err.empty() && !car_err.empty())
            std::printf("[b3live] one tick extrapolated vs the next tick (m): camera p50/p99/max %.4f/%.4f/%.3f (%zu ticks), player car %.4f/%.4f/%.3f (%zu)\n",
                        pct(cam_err, 50), pct(cam_err, 99), pct(cam_err, 100), cam_err.size(), pct(car_err, 50), pct(car_err, 99), pct(car_err, 100), car_err.size());
        std::fflush(stdout);
    }
};

// gsoff1 (§28.6): per race segment, when the first displayed frame showed the race, and how many displayed frames since the
// segment's first tick arrived showed something else (the 2D alone or nothing).
struct RaceStartLog {
    std::uint64_t seg = ~0ull, t0 = 0, handed = 0;
    std::uint32_t first_poll = 0;
    bool done = true;
    int other = 0;
    void frame(const LiveScene& ls, bool race, std::uint32_t shown_poll) {
        const auto& s = ls.feed.segment();
        if (s.active && s.id != seg) {
            seg = s.id;
            done = false;
            t0 = b3live::now_ns();
            const std::size_t i = std::max(s.first, ls.feed.first());
            first_poll = ls.feed.at(i).poll;
            handed = ls.feed.arrival_ns(i);   // loadlag1: when the game handed the tick over (a busy render thread drains it later)
            other = 0;
        }
        if (done) return;
        if (!race) { ++other; return; }
        const std::uint64_t now = b3live::now_ns();
        b3loadtrace::mark("first race frame (segment %llu, poll %u)", static_cast<unsigned long long>(seg), shown_poll);
        std::printf("[b3live] segment %llu: first race frame shows poll %u (segment from poll %u), %d displayed frames before it without the race, %.0f ms after the segment's first tick"
                    " (%.0f ms after the game handed it over)\n",
                    static_cast<unsigned long long>(seg), shown_poll, first_poll, other, double(now - t0) / 1e6,
                    handed && now > handed ? double(now - handed) / 1e6 : 0.0);
        std::fflush(stdout);
        done = true;
    }
};

const char* state_name(LiveFeed::State s) {
    switch (s) {
    case LiveFeed::State::kNoWriter: return "waiting for the game";
    case LiveFeed::State::kWaitKey: return "waiting for a keyframe";
    case LiveFeed::State::kSynced: return "live";
    case LiveFeed::State::kEnded: return "session ended";
    }
    return "?";
}

double pct(std::vector<double> v, double p) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v[std::min(v.size() - 1, std::size_t(p / 100.0 * double(v.size())))];
}

// photolang: a notice's line in the player's language (b3settings::translate_text; the tables' keys are the English lines),
// upper case: the stroke font draws Latin-1's accented capitals (glyphdraw.h); an apostrophe kept unless asked. A line
// with letters past Latin-1 (Japanese) only when the game's font draws all of it (gameface.h): else the English line --
// never an empty one. `language` "": the English as it is.
std::string notice_upper(const std::string& s, bool keep_apostrophes) {
    std::string out;
    for (const char ch : s) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (c != '\'' || keep_apostrophes) out += c < 0x80 ? char(std::toupper(c)) : ch;
    }
    return out;
}
std::string notice_pick(const std::string& english, const std::string& said, const GameFace* face, bool keep_apostrophes) {
    bool beyond = false;
    for (const char16_t c : face_u16(said)) beyond = beyond || c > 0xFF;
    return notice_upper(beyond && !face_draws(face, said) ? english : said, keep_apostrophes);
}
std::string notice_line(const std::string& english, const std::string& language, const GameFace* face, bool keep_apostrophes = true) {
    return notice_pick(english, language.empty() ? english : b3settings::translate_text(english, language), face, keep_apostrophes);
}
// The same for one pattern with values (`{}` each, filled after the pattern is translated: a value is never read as words)
std::string notice_line(const char* pattern, const std::vector<std::string>& values, const std::string& language, const GameFace* face) {
    const std::string english = b3settings::translate_format(pattern, values, "");
    return notice_pick(english, language.empty() ? english : b3settings::translate_format(pattern, values, language), face, true);
}

// gameplay mods (tools/native/mods_apart.h): the line (racetime.h GameplayModsLine) once per start of the game, from the
// first tick of a race kept apart for them (its records word's bit 55), for kModsLineSeconds
constexpr std::uint64_t kGameplayModsBit = 1ull << 55;
constexpr float kModsLineSeconds = 6.0f;

// saveflow (2026-11-20): a save's status (pcpage.cpp save_alert: save_store.h ProfileCard's texts) as the small bubble
// in the window's top right corner: one row, a part per " - " piece, the first the heading (SAVED, SAVE FAILED, NOT
// SAVED, SAVE WARNING), each in the player's language where the port has it (b3settings/i18n.h; a file name stays as it is). Saved: green,
// two seconds; a warning amber, a save not written red, six; then the one-second fade.
void show_save_bubble(Notice& bubble, const std::string& alert, const std::string& language, const GameFace* face) {
    std::vector<std::string> lines;
    const Notice::Tone tone = Notice::save_bubble_lines(alert, lines);
    if (!language.empty())
        for (std::string& l : lines) l = notice_line(l, language, face, true);
    bubble.show_bubble(std::move(lines), tone, tone == Notice::Tone::kOk ? 2.0f : 6.0f, face);
}

// 1.2 HD TEXTURES key (hdkey, issue #7): the HD pack's replacements or the original textures, at once -- the renderer
// keeps both on the GPU (Device::set_texture_original) and every draw samples the one shown. A switch for this run, to
// compare: the HD TEXTURES setting stays as chosen (it decides whether the pack is read at the start, and so what the
// next start shows). No player's pack loaded: nothing to switch (a mod's textures are part of the mod and stay).
// Returns the notice's lines, in our own text's language.
// texpack: HD TEXTURE MEMORY (GRAPHICS > TEXTURES): whether an HD pack's PNG / BC7 files are encoded to BC1 / BC3 when
// they load (b3asset::set_hd_encode) or kept as RGBA8. Auto: kept on a discrete GPU with 6 GB of its own memory or more
// (the Vulkan device's largest DEVICE_LOCAL heap), encoded otherwise (integrated / unified memory, handhelds, not known);
// Compressed always encodes, Full quality never; $B3_HD_RGBA: never. Only with a device that samples BC. Logged.
void hd_memory_mode(const b3gfx::Device& dev, const b3settings::Settings* s) {
    const int mode = s ? std::clamp(s->hd_texture_memory, 0, 2) : 0;
    const double mb = dev.device_local_mb();
    const int kind = dev.gpu_kind();
    const bool plenty = kind == 2 && mb >= 6144.0;
    const bool rgba_env = std::getenv("B3_HD_RGBA") != nullptr;
    const bool encode = dev.supports_bc() && !rgba_env && (mode == 2 || (mode == 0 && !plenty));
    b3asset::set_hd_encode(encode);
    static const char* const kKind[] = {"not known", "integrated", "discrete", "virtual", "CPU"};
    std::printf("[b3hd] HD TEXTURE MEMORY %s: PNG / BC7 replacements %s (GPU %s, %s of its own memory%s)\n",
                mode == 0 ? "Auto" : mode == 1 ? "Full quality" : "Compressed",
                encode ? "encoded to BC1 / BC3 at load" : "kept as RGBA8 (full quality)", kKind[kind >= 0 && kind <= 4 ? kind : 0],
                mb > 0 ? (std::to_string(int(mb)) + " MB").c_str() : "memory not known",
                !dev.supports_bc() ? "; the device takes no BC" : rgba_env ? "; $B3_HD_RGBA" : "");
    std::fflush(stdout);
}

std::vector<std::string> hd_key(b3gfx::Device& dev, const b3settings::Settings& s, const std::string& language, const std::string& by,
                                const GameFace* face) {
    const auto tr = [&](const char* t) { return notice_line(t, language, face); };
    if (!b3asset::hd_switchable()) {
        const bool off = (!s.hd_pack_dir.empty() || !b3asset::hd_xbox_folder().empty()) && !s.hd_textures;   // (xboximport: or an import)
        std::printf("[b3hd] HD TEXTURES key (%s): no HD texture pack in this run%s\n", by.c_str(),
                    off ? " (a folder is chosen; HD TEXTURES is off in the settings)" : "");
        std::fflush(stdout);
        std::vector<std::string> lines{tr("NO HD TEXTURE PACK")};
        if (off) lines.push_back(tr("TURN ON HD TEXTURES IN SETTINGS AND START AGAIN"));
        return lines;
    }
    dev.set_hd_shown(!dev.hd_shown());
    const b3gfx::Device::HdOriginals o = dev.hd_originals();
    std::printf("[b3hd] HD TEXTURES key (%s): %s; %zu original textures kept beside their replacements, %.2f MB (the replacements: %.2f MB)\n",
                by.c_str(), dev.hd_shown() ? "the HD pack shown" : "the original textures shown", o.textures, double(o.bytes) / (1024.0 * 1024.0),
                double(o.hd_bytes) / (1024.0 * 1024.0));
    std::fflush(stdout);
    return {tr(dev.hd_shown() ? "HD TEXTURES ON" : "HD TEXTURES OFF")};
}

}  // namespace

// perf (2026-11-12): where a window frame's time goes, per kind of frame (race / front end), printed when the window
// closes: the swapchain wait at the loop's top (low / newest latency), the CPU part (events, drain, frame, draw lists),
// the draw call (swapchain acquire, command recording, submit) and the whole loop. Host timing only.
struct WindowStats {
    struct Kind { std::vector<float> wait, cpu, draw, loop, acq, gpu; double secs = 0; };
    Kind k[2];   // 0 race, 1 front end
    static constexpr std::size_t kMax = 4u << 20;
    void add(int kind, std::uint64_t t0, std::uint64_t t1, std::uint64_t t2, std::uint64_t t3) {
        Kind& c = k[kind];
        c.secs += double(t3 - t0) * 1e-9;
        if (c.loop.size() >= kMax) return;
        c.wait.push_back(float(double(t1 - t0) * 1e-6));
        c.cpu.push_back(float(double(t2 - t1) * 1e-6));
        c.draw.push_back(float(double(t3 - t2) * 1e-6));
        c.loop.push_back(float(double(t3 - t0) * 1e-6));
    }
    // fifauto: the frame's swapchain acquire wait (the presentation side) and its GPU work when sampled (< 0: not)
    void add_waits(int kind, double acquire_ms, double gpu_ms) {
        Kind& c = k[kind];
        if (c.acq.size() >= kMax) return;
        c.acq.push_back(float(acquire_ms));
        if (gpu_ms >= 0) c.gpu.push_back(float(gpu_ms));
    }
    static double p(const std::vector<float>& v, double q) {
        std::vector<double> d(v.begin(), v.end());
        return pct(std::move(d), q);
    }
    static void print_decode(const LiveFeed& feed) {   // the records' decode on this thread (drain)
        std::vector<float> by[2];   // other ticks, race ticks
        for (float x : feed.decode_ms) by[x < 0 ? 1 : 0].push_back(std::fabs(x));
        for (int k = 0; k < 2; ++k) {
            const auto& v = by[k];
            if (v.empty()) continue;
            double total = 0;
            for (float x : v) total += x;
            std::printf("[b3live] feed decode (%s ticks): %zu records, %.0f ms in all; ms per record mean %.3f, p50/p95/p99/max %.3f/%.3f/%.3f/%.3f\n",
                        k ? "race" : "other", v.size(), total, total / double(v.size()), p(v, 50), p(v, 95), p(v, 99), p(v, 100));
        }
        if (feed.budget_stops)   // feedbudget (live.h)
            std::printf("[b3live] feed decode: %llu frames ended their decode at the frame's budget with records left (at most %llu left)\n",
                        static_cast<unsigned long long>(feed.budget_stops), static_cast<unsigned long long>(feed.budget_left_max));
        std::fflush(stdout);
    }
    void print() const {
        for (int i = 0; i < 2; ++i) {
            const Kind& c = k[i];
            if (c.loop.empty()) continue;
            std::printf("[b3live] window %s frames: %zu, %.1f fps; ms p50/p95/p99: loop %.2f/%.2f/%.2f, swapchain wait %.2f/%.2f/%.2f,"
                        " CPU (events, drain, frame, lists) %.2f/%.2f/%.2f, draw (acquire, record, submit) %.2f/%.2f/%.2f\n",
                        i ? "front-end" : "race", c.loop.size(), c.secs > 0 ? double(c.loop.size()) / c.secs : 0.0, p(c.loop, 50), p(c.loop, 95),
                        p(c.loop, 99), p(c.wait, 50), p(c.wait, 95), p(c.wait, 99), p(c.cpu, 50), p(c.cpu, 95), p(c.cpu, 99), p(c.draw, 50),
                        p(c.draw, 95), p(c.draw, 99));
            if (!c.acq.empty())   // fifauto: the acquire is the presentation side's wait (a free image / drawable), not GPU work
                std::printf("[b3live] window %s frames: of the draw, the swapchain acquire (a free image / drawable) %.2f/%.2f/%.2f ms;"
                            " GPU work (sampled: submit to fence) %s\n", i ? "front-end" : "race", p(c.acq, 50), p(c.acq, 95), p(c.acq, 99),
                            c.gpu.empty() ? "not sampled (B3_GPU_TIME=<n>: every n-th frame)"
                                          : (std::to_string(c.gpu.size()) + " frames, " + std::to_string(p(c.gpu, 50)).substr(0, 5) + "/" +
                                             std::to_string(p(c.gpu, 95)).substr(0, 5) + "/" + std::to_string(p(c.gpu, 99)).substr(0, 5) + " ms").c_str());
        }
        std::fflush(stdout);
    }
};

// perf4 (warmcache.h): the warm-up list's file: $B3_WARM_CACHE, else (the window) warm_cache.txt beside the settings file
static std::string warm_path(const LiveOptions& o, bool window) {
    if (const auto e = b3io::getenv("B3_WARM_CACHE")) return *e;
    if (!window || o.settings_path.empty()) return {};
    return b3io::u8string(b3io::u8path(o.settings_path).parent_path() / "warm_cache.txt");
}
// startlag: returns the frames in flight the last race ran at (0: none known)
static int warm_start(b3gfx::Device& dev, const std::string& path) {
    warm::Cache c;
    const bool loaded = warm::load(path, c);
    for (int k : warm::kDefaultOverlay) c.overlay.insert(k);   // perfwarm: with or without a file
    dev.warm_overlay_keys(std::vector<int>(c.overlay.begin(), c.overlay.end()));
    if (!loaded) return 0;
    Effects::add_warm_names(c.textures);
    std::printf("[b3live] warm-up list: %zu 2D pipelines, %zu effect textures\n", c.overlay.size(), c.textures.size());
    return c.frames_in_flight;
}
// what this run made (the saved keys it made at the start, and the names it loaded or kept: Effects::preload drops a name
// that no longer loads), not the union with every earlier run's; written when it differs from the file
// startlag: `race_fif` the frames in flight FRAMES IN FLIGHT Auto ran the last race frames at (0: no race in this run: the
// file's stays)
static void warm_end(const b3gfx::Device& dev, const std::string& path, int race_fif = 0) {
    if (path.empty()) return;
    warm::Cache was, c;
    warm::load(path, was);
    for (int k : dev.overlay_keys()) c.overlay.insert(k);
    c.textures = Effects::warm_names();
    c.frames_in_flight = race_fif == 1 || race_fif == 2 ? race_fif : was.frames_in_flight;
    c = warm::from_text(warm::to_text(c));   // (the caps)
    if (c.overlay != was.overlay || c.textures != was.textures || c.frames_in_flight != was.frames_in_flight) warm::save(path, c);
}

// [menus hook] (checks) shots asked by the game side on a named moment (native_play B3NATIVE_SHOTS_ON, b3r_shot_on_moment)
namespace {
std::mutex& moment_shots_mu() { static std::mutex m; return m; }
std::vector<std::uint32_t>& moment_shots() { static std::vector<std::uint32_t> v; return v; }
std::vector<std::uint32_t> take_moment_shots() {
    std::lock_guard<std::mutex> l(moment_shots_mu());
    std::vector<std::uint32_t> v;
    v.swap(moment_shots());
    return v;
}
}  // namespace
void add_moment_shot(std::uint32_t poll) {
    pending_shot_add(poll);   // shothold: held from now, before the loop takes it
    std::lock_guard<std::mutex> l(moment_shots_mu());
    moment_shots().push_back(poll);
}
int run_live_offscreen(const LiveOptions& o) {
    // [menus hook] (checks) the shots: the options' ones, and those asked on a named moment (add_moment_shot: B3NATIVE_SHOTS_ON)
    std::vector<std::pair<std::uint32_t, float>> shots_ = o.shots;
    b3gfx::Options opt;
    opt.msaa = o.msaa;
    opt.dither = o.dither;   // perf1
    if (o.settings) { filter_options(o.settings->filter, opt); scale_options(*o.settings, opt); }   // settings1
    if (o.settings && o.settings->dither) opt.dither = 1.0f;   // perf1: DITHER
    opt.ps2_output = o.settings && o.settings->ps2_output;   // ps2out: OUTPUT PS2
    opt.ps2_texture_lod = o.settings && o.settings->ps2_texture_lod;   // texlod: DISTANT TEXTURES PS2
    opt.ps2_reflection_map = o.settings && o.settings->ps2_reflection_map;   // spheremap: REFLECTION MAP PS2
    opt.driver = o.driver;
    if (opt.driver.empty() && o.settings) opt.driver = graphics_api_driver(*o.settings);   // d3d12 (GRAPHICS API; --driver wins)
    std::string err;
    SDL_Window* hidden = nullptr;   // Metal: b3gfx::create_headless (render5)
    auto dev = b3gfx::create_headless(opt, &err, &hidden);
    if (!dev) { std::fprintf(stderr, "b3gfx: %s\n", err.c_str()); return 1; }
    b3asset::set_hd_compressed(dev->supports_bc());   // hdgpu: HD replacements stay BC on the GPU
    hd_memory_mode(*dev, o.settings ? &*o.settings : nullptr);   // texpack: HD TEXTURE MEMORY
    std::printf("[b3live] offscreen: feed %s, driver %s, %zu shots, bench %dx%d\n", o.name.c_str(), dev->driver_name(), shots_.size(),
                o.bench_w, o.bench_h);
    const std::string warm_file = warm_path(o, false);   // perf4 (offscreen: only with $B3_WARM_CACHE)
    warm_start(*dev, warm_file);
    std::fflush(stdout);
    // paint3 diagnostics: B3_BENCH_ASYNC=1: the car thumbnails' pictures as the window draws them (not waited for);
    // B3_BENCH_DUMP=<dir>:<from poll>:<to poll>: the front end's bench frames in those polls written as PNGs
    std::string bench_dump;
    unsigned bench_dump_from = 0, bench_dump_to = 0, bench_dump_n = 0;
    if (const char* e = std::getenv("B3_BENCH_DUMP"); e && o.bench_w > 0) {
        const std::string v = e;
        const std::size_t a = v.rfind(':'), b = a == std::string::npos || a == 0 ? std::string::npos : v.rfind(':', a - 1);
        if (b != std::string::npos) {
            bench_dump = v.substr(0, b);
            bench_dump_from = unsigned(std::atoi(v.c_str() + b + 1));
            bench_dump_to = unsigned(std::atoi(v.c_str() + a + 1));
        }
    }
    // (a frame in the polls: its regions' mean colours logged (the top background, the big car, the floor), the picture
    // written at a quarter of its size)
    auto bench_frame_dump = [&](unsigned poll, std::uint64_t build_ns, std::uint64_t draw_ns, const std::vector<std::uint8_t>& rgba) {
        const int w = o.bench_w, h = o.bench_h;
        if (poll < bench_dump_from || poll > bench_dump_to || rgba.size() < std::size_t(w) * std::size_t(h) * 4) return;
        const auto mean = [&](float x0, float y0, float x1, float y1, double m[3]) {
            m[0] = m[1] = m[2] = 0;
            std::size_t n = 0;
            for (int y = int(y0 * float(h)); y < int(y1 * float(h)); ++y)
                for (int x = int(x0 * float(w)); x < int(x1 * float(w)); ++x, ++n)
                    for (int c = 0; c < 3; ++c) m[c] += rgba[4 * (std::size_t(y) * std::size_t(w) + std::size_t(x)) + std::size_t(c)];
            for (int c = 0; c < 3; ++c) m[c] /= double(n ? n : 1);
        };
        double bg[3], car[3], fl[3];
        mean(0.35f, 0.05f, 0.95f, 0.2f, bg);
        mean(0.45f, 0.3f, 0.95f, 0.7f, car);
        mean(0.35f, 0.78f, 0.95f, 0.88f, fl);
        std::printf("[b3live] bench frame %u poll %u: build %.2f ms draw %.2f ms; background %.1f %.1f %.1f car %.1f %.1f %.1f floor %.1f %.1f %.1f\n",
                    bench_dump_n, poll, double(build_ns) / 1e6, double(draw_ns) / 1e6, bg[0], bg[1], bg[2], car[0], car[1], car[2], fl[0], fl[1], fl[2]);
        if (bench_dump_n++ % 4 == 0) {
            const int qw = w / 4, qh = h / 4;
            std::vector<std::uint8_t> q(std::size_t(qw) * std::size_t(qh) * 4);
            for (int y = 0; y < qh; ++y)
                for (int x = 0; x < qw; ++x)
                    for (int c = 0; c < 4; ++c) {
                        unsigned sum = 0;
                        for (int dy = 0; dy < 4; ++dy)
                            for (int dx = 0; dx < 4; ++dx) sum += rgba[4 * (std::size_t(4 * y + dy) * std::size_t(w) + std::size_t(4 * x + dx)) + std::size_t(c)];
                        q[4 * (std::size_t(y) * std::size_t(qw) + std::size_t(x)) + std::size_t(c)] = std::uint8_t(sum / 16);
                    }
            char nm[64];
            std::snprintf(nm, sizeof nm, "/bench_%05u_%04u.png", poll, bench_dump_n - 1);
            b3asset::write_png_rgba(bench_dump + nm, qw, qh, q.data());
        }
    };
    if (o.bench_w > 0 && b3perf::init_from_env()) {
        char inf[160];
        std::snprintf(inf, sizeof inf, "offscreen-bench driver=%s msaa=%d", dev->driver_name(), dev->msaa());
        b3perf::set_info(inf);
    }
    LiveScene ls(o);
    if (o.bench_w > 0 && std::getenv("B3_BENCH_ASYNC") && std::getenv("B3_BENCH_ASYNC")[0] == '1') ls.view.async_paint = true;   // paint3
    ls.async_routes = o.bench_w > 0 && shots_.empty() && !o.shots_later;   // loadlag1: the bench without shots draws as the window does
    // playerpath (checks: race_check SCENARIO=playerpath): $B3_SHOT_PLAYER_PATH=1 runs the window's workers offscreen too --
    // a crash's sparks built on a worker (effects async_sparks), a car's paint map made on one (async_paint), the route
    // decoded on one (async_routes) -- as live.cpp's window loop sets them; its shots are then not the golden's pictures
    if (const char* e = std::getenv("B3_SHOT_PLAYER_PATH"); e && e[0] == '1' && !e[1]) {
        ls.view.effects.async_sparks = true;
        ls.view.async_paint = true;
        ls.async_routes = true;
        std::printf("[b3live] offscreen: the window's workers on (B3_SHOT_PLAYER_PATH: sparks, paint maps, routes)\n");
    }
    // (nightfix, test path) the shot runner keeps 60 s of decoded ticks: a shot is taken only once the renderer reaches it,
    // and a split-screen shot (24 bloom warm-ups, both views) takes ~11 s in the software rasteriser at night, during which
    // the game ran past the next shot's poll (SCENARIO=multiplayer's 17000, night); the pictures are the same, kept longer
    if (!shots_.empty() || o.shots_later) ls.feed.keep_ticks = 3600;
    // W3 (checks): $B3_FEED_KEEP_TICKS=<n> keeps n ticks as the window keeps its 1200 (a shot's own ticks still held), so a
    // view that reaches further back than the window keeps shows what the window draws
    if (const char* e = std::getenv("B3_FEED_KEEP_TICKS"); e && std::atoi(e) > 0) ls.feed.keep_ticks = std::size_t(std::atoi(e));
    Capture ref;
    if (!o.verify.empty()) {
        if (!ref.load(o.verify, &err, false)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
        ls.feed.verify = &ref;
        for (std::size_t i = 0; i < ref.ticks.size(); ++i) ls.feed.verify_index[ref.ticks[i].poll] = i;
    }
    std::vector<bool> shot_done(shots_.size(), false);
    std::vector<bool> shot_released(shots_.size(), true);   // shothold: false while an asked shot holds the feed (pending_shot_add)
    int shots_written = 0;
    // tunenav1: the tuning console's favourites (offscreen: beside --settings, or B3TUNE_FAVOURITES, else kept in memory)
    TuneConsole::instance().set_user_dir(o.settings_path.empty() ? std::string() : std::filesystem::path(o.settings_path).parent_path().string());
    carlook::load_user(o.settings_path.empty() ? std::string() : std::filesystem::path(o.settings_path).parent_path().string());   // reflect2
    DisplayClock clock;
    clock.old_rule = o.clock_old;
    MotionBlend blend;   // perf1: low mode's correction blend (set below, once the latency mode is known)
    RemoteCarDraw rcar;  // remotecar (step 5)
    std::vector<double> t_build, t_draw, t_frame;   // ms per bench frame: drain + frame + draw list, GPU draw + read-back, whole
    std::vector<double> fe_build, fe_draw, fe_frame;   // menu1: the same for front-end frames
    std::vector<b3gfx::DrawItem> items;
    std::vector<b3gfx::Device::ViewPass> views;   // gsoff1 (§29): split-screen frames
    b3gfx::FrameParams sfp;
    std::vector<std::uint8_t> rgba;
    const std::uint64_t start = b3live::now_ns();
    std::uint64_t bench_frames = 0, bench_failed = 0;
    // display clock statistics of the bench frames (live2): per tick rate class (races 60, crashes 30)
    struct ClockStats { std::vector<double> lag_ms, speed; std::uint64_t frames = 0, starved = 0, backwards = 0; };
    ClockStats cstat[2];
    MotionStats bstats;   // stutter: the same "race motion" line as the window's (the offscreen proxy)
    double prev_x = -1;
    std::uint64_t prev_ns = 0, prev_seg = ~0ull;
    RaceStartLog race_log;   // gsoff1 (bench frames)
    if (o.native_pad) NativePad::instance().enable();   // play1: headless, the pad takes scripted keys (b3r_pad_key)
    if (o.native_pad) PcPage::instance().controls_start(o.controls_path);   // remap1: the bindings (empty: the defaults)
    LatencyLog lat_log;   // lat1
    lat_log.path = o.latency_log;
    const Latency lat_mode = latency_mode(o);
    blend.ms = lat_mode == Latency::kLow && o.lead > 0 ? o.blend_ms : 0.0;   // perf1
    std::vector<double> sched_age;   // lat1: latch -> read-back done of the bench's race frames (ms)
    PcPage& pc_page = PcPage::instance();   // mac5
    if (o.settings) pc_page.load_settings(*o.settings);
    NativePad::instance().set_boost_toggle(pc_page.settings().boost_mode == 1);   // accessibility: BOOST Toggle (opt-in)
    NativePad::instance().set_instant_restart(pc_page.settings().instant_restart == 1);   // speedrun1 (opt-in, input-injecting)
    NativePad::instance().set_series_shoulders(pc_page.settings().series_shoulders == 1);   // carsel1 (on by default, input-changing)
    GarageCam::instance().set_enabled(pc_page.settings().garage_camera);   // garagecam1 (drawn only)
    OrbitCam::instance().set_enabled(pc_page.settings().orbit_camera);     // orbitcam1 (drawn only)
    OrbitCam::instance().set_style(pc_page.settings().orbit_style);        // orbitcam2
    OrbitCam::instance().set_return(pc_page.settings().orbit_return);      // gh36
    OrbitCam::instance().set_roll(pc_page.settings().camera_roll);          // camroll1
    incar_setting() = pc_page.settings().bonnet_camera;                      // incar (incar.h; $B3_INCAR wins)
    incar_mirror_setting() = pc_page.settings().rear_mirror;
    ls.view.mirror_allowed = !o.replay_playback;   // incar: no mirror in a replay played back
    FinishCam::instance().set_level(pc_page.settings().finish_camera);      // finishcam1
    FinishCam::instance().set_whole_track(ls.view.whole_track);   // finishfollow (1.4.1): DRAW DISTANCE (after apply_view)
    const CamHooks cam_hooks(ls.view);   // finishfollow, takedowncam: the line of sight and the world test (readfix R32: both runners)
    TakedownCam::instance().set_level(pc_page.settings().takedown_camera);   // takedowncam
    ReplayCams::instance().set_stay(pc_page.settings().replay_camera_stay);   // replaycams
    NativePad::instance().set_rumble(pc_page.settings().rumble == 1, pc_page.settings().rumble_strength, pc_page.settings().rumble_triggers);   // rumble1
    NativePad::instance().set_trigger_path(pc_page.settings().rumble_triggers);   // issue #16 (the start's: noted)
    NativePad::instance().set_analog_pedals(pc_page.settings().analog_pedals);   // 1.0.1
    NativePad::instance().set_stick_dead_zone(pc_page.settings().stick_dead_zone);   // deadzone (1.4.1)
    NativePad::instance().set_adaptive_triggers(pc_page.settings().adaptive_triggers == 1, pc_page.settings().adaptive_triggers_strength);   // pad1
    std::uint64_t pc_page_ns = 0;
    SkipHint skip_hint;   // mac5
    RaceTimeLabel race_label;   // todrace
    RaceTimeLabel records_label;   // records3: the RECORDS page's board label
    RaceTimeLabel ach_label;       // records5: the achievement popup
    PaintSelPrompt boards_prompt;  // records3: its "Boards" prompt
    PaintSelPrompt paint_prompt;   // paintsel
    ReplayPrompt replay_prompt;    // replayview
    ReplayPrompt start_prompt{PadButton::kStart, "Start", 352.0f, "startprompt"};   // online: the waiting room's host Start
    ElimCountdown elim_countdown;  // elim1: TIMED ELIMINATION's countdown
    GearIndicator gear_indicator;  // gearbox: the manual gearbox's gear
    DriverLabels driver_labels;    // options3: DRIVER LABELS
    SpeedrunPanel speedrun_panel;   // speedrun1
    // hdkey: a script's HD TEXTURES key switches at the poll it was stamped with (NativePad::take_hd_presses), so a shot
    // of poll N shows the textures, and the key's notice, as the window would at N (the notice's age in game time)
    Notice hd_notice;
    GameplayModsLine mods_line;   // gameplay mods: the once-per-start line, at the shots within its time of the first such tick
    bool mods_line_seen = false;
    std::uint32_t mods_line_poll = 0;
    Notice replay_notice;   // replaycams: the shots' camera / driver line
    std::uint32_t hd_notice_poll = 0;
    float hd_notice_age = 0.0f;
    // photo mode in game time (photomode.h): the free camera follows the game's polls, its keys stamped on the game
    // thread; a shot of poll N shows it at N however far the game has run ahead. The shots are taken in poll order
    // and the camera is never replayed past a shot still to be taken.
    if (o.native_pad) PhotoMode::instance().enable_game_time();
    std::vector<std::size_t> shot_order(shots_.size());
    for (std::size_t k = 0; k < shot_order.size(); ++k) shot_order[k] = k;
    std::stable_sort(shot_order.begin(), shot_order.end(), [&](std::size_t a, std::size_t b) { return shots_[a].first < shots_[b].first; });
    auto photo_game_cam = [&](std::uint32_t p, Camera& cam) {   // the game's camera at poll p (else the newest)
        long i = ls.feed.index_of_poll(p);
        if (i < 0 || std::size_t(i) < ls.feed.segment().first) i = long(ls.feed.last());
        Frame pf;
        if (!ls.frame(double(i), false, pf) || pf.split || !pf.cam.valid) return false;
        cam = pf.cam;
        return true;
    };
    while (true) {
        for (const std::uint32_t mp : take_moment_shots()) {   // [menus hook] a shot asked on a named moment: in poll order with the others
            shots_.push_back({mp, 0.0f});
            shot_done.push_back(false);
            shot_released.push_back(false);
            shot_order.push_back(shots_.size() - 1);
            std::stable_sort(shot_order.begin(), shot_order.end(), [&](std::size_t a, std::size_t b) { return shots_[a].first < shots_[b].first; });
            std::printf("[b3live] a shot asked on a moment: poll %u\n", mp);
        }
        const std::uint64_t f0 = b3live::now_ns();
        { B3PERF_SCOPE(kFeedDrain); ls.feed.drain(); }
        lat_log.drained(ls.feed, b3live::now_ns());   // lat1
        if (ls.feed.state() == LiveFeed::State::kNoWriter && o.wait_writer_s > 0 && double(f0 - start) * 1e-9 > o.wait_writer_s) {
            std::fprintf(stderr, "[b3live] no writer %s after %.0f s\n", o.name.c_str(), o.wait_writer_s);
            b3perf::finish();   // perflog
            return 1;
        }
        { B3PERF_SCOPE(kSceneUpdate); ls.update(*dev); }
        scene_epoch().fetch_add(1, std::memory_order_release);   // loadlag1: a pass with the feed drained (fastforward.h)
        ls.probe_traffic();   // traffic-popin (B3_TRAFFIC_PROBE=1)
        ls.ghosts();   // ghost1
        ls.chase_trace();   // camfixes (B3_CHASE_TRACE=1)
        ls.speedrun_ticks(PcPage::instance().settings().speedrun_timer);   // speedrun1
        // accessibility diagnostics (SCREEN FLASHES, a11y.h): B3_FLASH_TRACE=1 lists every tick's large light 2D draws as
        // they arrive (the shots alone see few ticks), with what Reduced makes of each
        if (static const bool flash_trace = std::getenv("B3_FLASH_TRACE") != nullptr; flash_trace && !ls.feed.empty()) {
            static std::size_t scanned = 0;
            for (std::size_t i = std::max(scanned + 1, ls.feed.first()); i <= ls.feed.last(); ++i) {
                scanned = i;
                const Tick& tk = ls.feed.at(i);
                if (tk.post.valid) {   // the game's own screen passes, on change: the bloom's strength, the crash pulse
                    static float last[5] = {-1, -1, -1, -1, -1};
                    const float now[5] = {tk.post.bloom_on ? 1.0f : 0.0f, tk.post.bloom_threshold, tk.post.bloom_intensity,
                                          tk.post.dir_amount, float(tk.post.branch)};
                    if (std::memcmp(now, last, sizeof now) != 0) {
                        std::memcpy(last, now, sizeof now);
                        std::printf("[a11y-trace] poll %u post: bloom %d threshold %.3f intensity %.3f feedback %.3f, dir blur %.3f, branch %d choice %d\n",
                                    tk.poll, tk.post.bloom_on ? 1 : 0, double(tk.post.bloom_threshold), double(tk.post.bloom_intensity),
                                    double(tk.post.bloom_feedback), double(tk.post.dir_amount), tk.post.branch, tk.post.choice);
                    }
                    if (tk.post.fade_valid && tk.post.fade_state != 0) {   // issue #17: the effects manager's fade, each tick it runs
                        const a11y::ExplosionFlash ff = a11y::effects_fade(tk.post.fade_state, tk.post.fade_time, tk.post.fade_duration, false);
                        std::printf("[a11y-trace] poll %u fade: state %d time %.3f of %.3f -> rgb %u %u %u alpha %u\n", tk.poll, tk.post.fade_state,
                                    double(tk.post.fade_time), double(tk.post.fade_duration), ff.r, ff.g, ff.b, ff.a);
                    }
                }
                if (!tk.hud) continue;
                for (std::size_t di = 0; di < tk.hud->draws.size(); ++di) {
                    const HudDraw& d = tk.hud->draws[di];
                    if (d.tri.empty() || d.video >= 0) continue;
                    std::string name;
                    const a11y::FlashDraw fd = ls.view.hud_flash_draw(*tk.hud, d, ls.feed.models().hud.textures, &name);
                    if (fd.coverage < 0.3f || (fd.light < 0.3f && name.rfind(a11y::kStaticFirstFrame, 0) != 0)) continue;
                    const a11y::FlashCut c = a11y::flash_cut(fd);
                    std::printf("[a11y-trace] poll %u draw %zu: %s cover %.2f light %.2f white %.2f alpha %.2f gs %02X abe %d -> %.3f%s\n", tk.poll, di,
                                name.empty() ? "(fill)" : name.c_str(), double(fd.coverage), double(fd.light), double(fd.white), double(fd.alpha), d.alpha,
                                d.abe ? 1 : 0, double(c.factor), c.scale_alpha ? " (alpha)" : "");
                }
            }
        }
        // mac5 debugging (the pause FOV blip): B3LIVE_CAM_PROBE=<from poll>:<to poll> prints, as each tick arrives, the
        // camera a window would show between the two newest ticks (x = last - 1 + 0 .. 1, interpolated as live)
        if (static const char* probe = std::getenv("B3LIVE_CAM_PROBE"); probe && ls.ready() && !ls.feed.empty()) {
            static std::size_t probed = 0;
            unsigned p0 = 0, p1 = 0;
            const std::size_t li = ls.feed.last();
            if (std::sscanf(probe, "%u:%u", &p0, &p1) == 2 && li != probed && li > ls.feed.segment().first) {
                probed = li;
                const std::uint32_t poll = ls.feed.at(li).poll;
                if (poll >= p0 && poll <= p1)
                    for (int k = 0; k < 4; ++k) {
                        Frame pf;
                        if (!ls.frame(double(li - 1) + 0.25 * k, true, pf)) continue;
                        std::printf("[camprobe] poll %u tpf %d x %.2f cam %.3f %.3f %.3f\n", poll, ls.feed.at(li).ticks_per_frame,
                                    0.25 * k, double(pf.cam.m.r[3][0]), double(pf.cam.m.r[3][1]), double(pf.cam.m.r[3][2]));
                    }
            }
        }
        // night mode (diagnostics, remaster-features §17): B3_NIGHT_MOONSCAN=1 prints, as each race tick arrives, the angle
        // between the game camera's view axis and the moon (View::post_frame's direction) when it is under 35 degrees
        if (static const bool scan = std::getenv("B3_NIGHT_MOONSCAN") != nullptr; scan && ls.ready() && !ls.feed.empty() && ls.view.sky.has_enviro) {
            static std::size_t scanned = 0;
            const std::size_t li = ls.feed.last();
            Frame pf;
            if (li != scanned && ls.frame(double(li), true, pf) && !pf.vehicles.empty()) {
                scanned = li;
                float m[3];
                moon_direction(ls.view.sky.enviro.to_sun, m);
                const float* at = pf.cam.m.r[2];
                const float al = std::sqrt(at[0] * at[0] + at[1] * at[1] + at[2] * at[2]);
                const float c = al > 0 ? (at[0] * m[0] + at[1] * m[1] + at[2] * m[2]) / al : -1.0f;
                const float deg = std::acos(std::clamp(c, -1.0f, 1.0f)) * 57.29578f;
                if (deg < 35.0f) std::printf("[moonscan] poll %u moon %.1f deg off the view axis\n", ls.feed.at(li).poll, double(deg));
            }
        }
        // mac5 (remaster-features §3): the button prompts' device (BUTTON PROMPTS, else the pad's last used; offscreen
        // shots: B3_PROMPT_DEVICE) and the key caps
        ls.view.prompt_device = prompt_resolve(pc_page.settings().button_prompts, NativePad::instance().device());
        ls.view.prompt_keys = NativePad::instance().prompt_keys(ls.view.prompt_device);   // remap1: a pad's moved buttons too
        // (the F9 overlay's lock as the window's loop sets it: an offscreen run's overlay script follows it too)
        TuneConsole::instance().set_locked(!ls.feed.empty() && (ls.feed.at(ls.feed.last()).friend_dots.online || ls.feed.at(ls.feed.last()).friend_dots.shared));
        pc_page.set_prompts(ls.view.prompt_device, ls.view.prompt_keys);
        if (!ls.feed.empty()) ls.view.hud_fonts = ls.feed.at(ls.feed.last()).host_fonts;   // the title's Start glyph
        if (o.native_pad) {   // mac5: the PC SETTINGS page (tests: scripted keys reach it through NativePad as in a window)
            const std::uint64_t t = b3live::now_ns();
            const float dt = pc_page_ns ? float(double(t - pc_page_ns) * 1e-9) : 1.0f / 60.0f;
            pc_page_ns = t;
            const MenuMouse::PagePointer mp = MenuMouse::instance().page_pointer();   // mac5
            const float pa = o.size_set ? float(o.w) / float(o.h) : 4.0f / 3.0f;
            pc_page.set_context(!ls.feed.empty() && race_tick(ls.feed.at(ls.feed.last())), o.replay_playback);   // nextstart
            if (pc_page.frame(NativePad::instance().last(), dt, o.settings_path, &mp, pa)) {
                apply_view(ls.view, pc_page.settings());
                NativeAudio::instance().set_rain_volume(ls.view.rain_audio_volume());   // rainfe: RAIN VOLUME at once
                NativePad::instance().set_boost_toggle(pc_page.settings().boost_mode == 1);
                NativePad::instance().set_instant_restart(pc_page.settings().instant_restart == 1);
                NativePad::instance().set_series_shoulders(pc_page.settings().series_shoulders == 1);
                GarageCam::instance().set_enabled(pc_page.settings().garage_camera);   // garagecam1
                OrbitCam::instance().set_enabled(pc_page.settings().orbit_camera);     // orbitcam1
                OrbitCam::instance().set_style(pc_page.settings().orbit_style);        // orbitcam2
                OrbitCam::instance().set_return(pc_page.settings().orbit_return);      // gh36
                OrbitCam::instance().set_roll(pc_page.settings().camera_roll);          // camroll1
                incar_setting() = pc_page.settings().bonnet_camera;                      // incar (incar.h; $B3_INCAR wins)
                incar_mirror_setting() = pc_page.settings().rear_mirror;
                ls.view.mirror_allowed = !o.replay_playback;   // incar: no mirror in a replay played back
                FinishCam::instance().set_level(pc_page.settings().finish_camera);      // finishcam1
                TakedownCam::instance().set_level(pc_page.settings().takedown_camera);   // takedowncam
                FinishCam::instance().set_whole_track(ls.view.whole_track);   // finishfollow (1.4.1): DRAW DISTANCE (after apply_view)
                ReplayCams::instance().set_stay(pc_page.settings().replay_camera_stay);   // replaycams
                NativePad::instance().set_rumble(pc_page.settings().rumble == 1, pc_page.settings().rumble_strength, pc_page.settings().rumble_triggers);
                NativePad::instance().set_trigger_path(pc_page.settings().rumble_triggers);   // issue #16: a change re-opens the pads
                NativePad::instance().set_analog_pedals(pc_page.settings().analog_pedals);   // 1.0.1
                NativePad::instance().set_stick_dead_zone(pc_page.settings().stick_dead_zone);   // deadzone (1.4.1)
                NativePad::instance().set_adaptive_triggers(pc_page.settings().adaptive_triggers == 1, pc_page.settings().adaptive_triggers_strength);
            }
            // mac5 (menumouse.h): scripted mouse events against the newest tick's 2D, laid out as a shot of it would be
            MenuMouse& mm = MenuMouse::instance();
            if (mm.pending() && !ls.feed.empty()) {
                const std::size_t li = ls.feed.last();
                const Tick& tk = ls.feed.at(li);
                const int mw = o.size_set ? o.w : 640, mh = o.size_set ? o.h : 448;
                std::vector<b3gfx::DrawItem> scratch;
                std::shared_ptr<const HudFrame> laid;
                if (ls.ready() && li >= ls.feed.segment().first) {   // a race tick (the pause menu: the race's 2D layout)
                    if (tk.hud) { ls.view.hud_list(*dev, tk.hud, ls.feed.models().hud.textures, pa, scratch, mh, mw, nullptr); laid = tk.hud; }
                } else {
                    Frame lf;
                    b3gfx::FrameParams lfp;
                    if (ls.frontend_frame(double(li), lf)) {
                        ls.view.frontend_frame(*dev, lf, ls.feed.models().heads, ls.feed.models().hud.textures, pa, mw, mh, lfp, scratch);
                        laid = lf.hud;
                    }
                }
                MenuTargets mt;
                if (laid && ls.view.hud_pieces_frame == laid)
                    mt = menu_targets_of(*laid, ls.view.hud_draw_pieces, tk.menu.get(), ls.feed.models().hud.textures);
                mt.car = laid && tk.fe_car != 0 && GarageCam::instance().enabled();   // garagecam1: a drag turns the view
                if (std::getenv("B3_MENU_MOUSE_TRACE")) {
                    std::printf("[b3mouse] poll %u: %zu rows, %zu prompts, menu %d, text %d\n", tk.poll, mt.rows.size(), mt.prompts.size(),
                                mt.menu ? 1 : 0, mt.text_entry ? 1 : 0);
                    if (tk.menu)
                        for (const b3live::MenuSelect& s : tk.menu->selects)
                            std::printf("[b3mouse]   record select %08X row %u of %u%s, rows %08X %08X ...\n", s.addr, s.index, s.count,
                                        s.idle ? " idle" : "", s.rows[0], s.rows[1]);
                    if (laid && std::getenv("B3_MENU_MOUSE_TRACE")[0] == '2')
                        for (const HudObject& ob : laid->objects) std::printf("[b3mouse]   object %08X pc %08X\n", ob.addr, ob.pc);
                    for (const MenuRowTarget& r : mt.rows)
                        std::printf("[b3mouse]   row %08X/%u %.3f,%.3f-%.3f,%.3f\n", r.select, r.row, double(r.box.x0), double(r.box.y0),
                                    double(r.box.x1), double(r.box.y1));
                    for (const MenuPromptTarget& q : mt.prompts)
                        std::printf("[b3mouse]   prompt %u %.3f,%.3f-%.3f,%.3f\n", q.button, double(q.box.x0), double(q.box.y0), double(q.box.x1),
                                    double(q.box.y1));
                    std::fflush(stdout);
                }
                if (pc_page.drawn() && !ls.feed.empty()) {   // the online ROOM's overlay (offscreen: laid here, no shot draws it now)
                    (void)pc_page.ui(ls.feed.at(ls.feed.last()).host_fonts, ls.feed.models().hud.textures);
                    bool shown = false;
                    std::vector<OverlayKey> ok = pc_page.overlay_keys(&shown);
                    if (shown) mt = overlay_targets(ok);
                }
                mm.frame(mt, pc_page.active(), double(SDL_GetTicks()) / 1000.0);
            }
        }
        // [menus hook] checks only (B3NATIVE_HOST_TEXT_AUDIT=1): the online screens laid out every poll offscreen, so the
        // text-fit audit (PcPage::ui) sees every screen shown -- not only those up at a shot's poll
        if (static const bool host_audit = [] { const char* e = std::getenv("B3NATIVE_HOST_TEXT_AUDIT"); return e && *e == '1'; }();
            host_audit && pc_page.drawn() && !ls.feed.empty())
            (void)pc_page.ui(ls.feed.at(ls.feed.last()).host_fonts, ls.feed.models().hud.textures);
        // tunenav1: B3TUNE_OVERLAY_SCRIPT drives the F9 overlay as keys would, on the game's newest poll (tuning_check.sh)
        if (!ls.feed.empty()) TuneConsole::instance().script_step(ls.feed.at(ls.feed.last()).poll);
        // gameplay mods: the first tick of a race kept apart for them (the line's time starts there, once this start)
        if (!mods_line_seen && !ls.feed.empty() && (ls.feed.at(ls.feed.last()).race_time.options & kGameplayModsBit)) {
            // (from the first kept tick that carries it, not the newest when looked: the same poll however far behind the
            // renderer is, so a recording's shots and its playback's agree)
            std::size_t i = ls.feed.last();
            while (i > ls.feed.first() && (ls.feed.at(i - 1).race_time.options & kGameplayModsBit)) --i;
            mods_line_seen = true;
            mods_line_poll = ls.feed.at(i).poll;
            std::printf("[b3live] gameplay mods: the line shown from poll %u (once this start)\n", mods_line_poll);
        }
        // photo mode (photomode.h; scripted keys reach it through NativePad): a race on screen can be photographed; the
        // free camera replayed in game time to the newest poll, or to the first shot still to be taken
        if (o.native_pad && !ls.feed.empty()) {
            PhotoMode& photo = PhotoMode::instance();
            const std::size_t li = ls.feed.last();
            photo.set_scene(ls.ready() && li >= ls.feed.segment().first && !pc_page.active());
            photo.set_mirror((ls.feed.at(li).race_time.game_options & 1u) != 0);   // gameopts (MIRROR MODE)
            GarageCam::instance().set_blocked(pc_page.active() || photo.active());   // garagecam1: the stick is the page's then
            OrbitCam::instance().set_blocked(pc_page.active() || photo.active());    // orbitcam1
            std::uint32_t to = ls.feed.at(li).poll;
            for (const std::size_t k : shot_order)
                if (!shot_done[k]) { to = std::min(to, shots_[k].first); break; }
            if (to > photo.game_time_poll()) photo.advance_to(to, photo_game_cam);
        }
        const bool ended = ls.feed.state() == LiveFeed::State::kEnded;
        // sparkdet: the feed keeps the race ticks the first pending shot's bloom warm-up will draw (LiveFeed::hold_poll).
        // trafmem: set again before each shot of a pass (a pass takes every shot whose ticks are there: 36 of them in a
        // stress run, ~2 min, while a game held on the full hold saw it stand still); a hold moved on frees its ticks
        // (and a game waiting on it goes on) at once
        static const bool crash_runs_log = [] { const char* e = std::getenv("B3_CRASH_HOLD_LOG"); return e && e[0] == '1'; }();
        static std::size_t crash_scan = 0, crash_run = 0;
        static std::uint32_t crash_from = 0;
        const auto set_hold = [&] {
            // shothold: the asked shots already drawn (the one before this call is complete) leave the pending hold
            for (std::size_t k = 0; k < shots_.size(); ++k)
                if (shot_done[k] && k < shot_released.size() && !shot_released[k]) {
                    shot_released[k] = true;
                    pending_shot_done(shots_[k].first);
                }
            std::uint32_t hold = 0xFFFFFFFFu;
            for (const std::size_t k : shot_order)
                if (!shot_done[k]) {
                    const std::uint32_t back = std::uint32_t(std::max(0, o.bloom_warmup)) + 64u;
                    hold = shots_[k].first > back ? shots_[k].first - back : 0u;
                    break;
                }
            ls.feed.hold_poll.store(hold, std::memory_order_relaxed);
            if (crash_runs_log) {   // W3 (B3_CRASH_HOLD_LOG=1): every run of ticks with the game's crash camera in view, measured
                for (std::size_t k = std::max(crash_scan, ls.feed.first()); !ls.feed.empty() && k <= ls.feed.last(); ++k) {
                    const Tick& t = ls.feed.at(k);
                    const bool on = t.cam.valid && t.cam.crash > 0.0f;
                    if (on && !crash_run) crash_from = t.poll;
                    if (!on && crash_run)
                        std::printf("[b3live] crash camera run: %zu ticks, polls %u..%u\n", crash_run, crash_from, t.poll);
                    crash_run = on ? crash_run + 1 : 0;
                    crash_scan = k + 1;
                }
            }
            ls.feed.trim();
        };
        set_hold();
        // playerpath ($B3_SHOT_PLAYER_PATH=1): the window's save bubble asked as the window asks it, each pass (a long write's
        // SAVING..., a failure), logged as the window logs its notices
        static const bool player_path = [] { const char* e = std::getenv("B3_SHOT_PLAYER_PATH"); return e && e[0] == '1' && !e[1]; }();
        if (player_path)
            if (const std::string alert = pc_page.save_alert(); !alert.empty()) {
                std::printf("[b3live] notice: %s (the window's save bubble)\n", alert.c_str());
                std::fflush(stdout);
            }
        // shots: the tick of the poll once the camera keys after it have arrived (or the session ended)
        for (const std::size_t k : shot_order) {
            if (shot_done[k] || ls.feed.empty()) continue;
            set_hold();   // trafmem: the shots before this one in the pass are drawn: their ticks go
            const auto [poll, alpha] = shots_[k];
            if (!ended && ls.feed.at(ls.feed.last()).poll < poll + std::uint32_t(kCameraKeyReach) + 1) continue;
            shot_done[k] = true;
            if (o.native_pad && poll > PhotoMode::instance().game_time_poll()) PhotoMode::instance().advance_to(poll, photo_game_cam);
            if (o.native_pad)   // hdkey: the script's HD TEXTURES presses up to this poll
                for (const std::uint32_t p : NativePad::instance().take_hd_presses(poll)) {
                    hd_notice.show(hd_key(*dev, pc_page.settings(), pc_page.ui_language(), "script, poll " + std::to_string(p), game_face(ls)), 1.5f, game_face(ls));
                    hd_notice_poll = p;
                    hd_notice_age = 0.0f;
                }
            const long idx = ls.feed.index_of_poll(poll);
            bool spec = o.specular;
            FpsView fps_shot = o.fps_counter ? FpsView::kStandard : FpsView::kOff;   // fpsoverlay2: the view the shot's settings ask for
            FpsCorner fps_shot_corner = FpsCorner::kTopLeft;
            FpsInfo fps_shot_info;   // settings1: the settings in effect at the shot's tick
            if (o.settings) {   // no record at the tick: the settings of the start, as the live window fills them
                fps_shot_info.preset = b3settings::preset_name(b3settings::matching_preset(*o.settings));
                fps_shot_info.msaa = dev->msaa();
                fps_shot_info.target_fps = frame_cap_in_effect(o.settings->frame_cap) > 0 ? float(frame_cap_in_effect(o.settings->frame_cap)) : 60.0f;
            } else {
                fps_shot_info.preset = b3settings::preset_name(b3settings::matching_preset(b3settings::Settings{}));
                fps_shot_info.msaa = dev->msaa();
            }
            if (idx >= 0) if (const auto& hs = ls.feed.at(std::size_t(idx)).host_settings) {
                const b3settings::Settings ps = b3settings::from_ini(hs->text);
                apply_view(ls.view, ps);
                spec = o.specular && ps.specular;
                if (ps.fps_view != 0) fps_shot = fps_view_from_setting(ps.fps_view);
                fps_shot_corner = fps_corner_from_setting(ps.fps_corner);
                fps_shot_info.preset = b3settings::preset_name(b3settings::matching_preset(ps));
                fps_shot_info.msaa = dev->msaa();
                fps_shot_info.target_fps = frame_cap_in_effect(ps.frame_cap) > 0 ? float(frame_cap_in_effect(ps.frame_cap)) : 60.0f;
                std::printf("[b3settings] shot poll %u: record %u, preset %s\n", poll, hs->serial, b3settings::preset_name(b3settings::matching_preset(ps)));
            }
            Frame f;
            const int w = o.size_set ? o.w : 640, h = o.size_set ? o.h : 448;
            b3gfx::FrameParams fp;
            items.clear();
            bool split_shot = false;   // gsoff1 (§29): `views` / `sfp` / `items` (the 2D) for draw_views_offscreen
            bool photo_shot = false;   // photo mode: the scene from its free camera at this poll (game time; no 2D)
            int pay_variant = -1, pay_pieces = 0;   // payloads1 (diagnostics)
            float pay_piece0[12] = {};
            Camera photo_cam;
            HudProjection hp;
            std::size_t hud_lo = 0, hud_hi = 0;   // textsize1: the race HUD's items (B3_HUD_SIZE_SHOTS below)
            bool hud_variants = false;
            // the segment holding the shot's tick (not only the feed's current one: a late shot of an earlier segment of the
            // same route draws as that segment's race tick; a tick outside every race is a front-end shot)
            ls.shot_seg.reset();
            const std::optional<LiveFeed::Seg> shot_in = idx >= 0 ? ls.feed.segment_at(std::size_t(idx)) : std::nullopt;
            if (shot_in && shot_in->id != ls.feed.segment().id) ls.shot_seg = shot_in;
            const bool race = idx >= 0 && shot_in && ls.ready();
            // (segmatch: a race tick's shot that comes out 2D only -- its segment never matched: the renderer was so far behind
            // the game, slow shots in a real-time run, that a whole race segment went by between two of its drains -- said,
            // so the picture is not taken for a fault of the game's)
            if (idx >= 0 && shot_in && !race)
                std::printf("[b3live] shot at poll %u drawn without its race segment (the renderer was behind: segment %llu not matched when the shot came)\n",
                            poll, static_cast<unsigned long long>(shot_in->id));
            dev->set_fade(false, 0.0f);   // seamless (a race shot: none)
            if (!race) {   // menu1: a front-end shot (2D only)
                if (idx < 0 || !ls.frontend_frame(double(idx) + double(alpha), f)) {
                    std::printf("[b3live] shot poll %u: not kept, or no 2D frame (index %ld)\n", poll, idx);
                    continue;
                }
                ls.view.frontend_frame(*dev, f, ls.feed.models().heads, ls.feed.models().hud.textures, o.size_set ? float(w) / float(h) : 4.0f / 3.0f, w, h, fp, items);
                // seamless: the transition's picture kept (its last shown again while the race's route takes the room)
                if (ls.view.seam_holding()) dev->set_fade(false, 1.0f);
                else if (ls.view.seam_active()) dev->set_fade(true, 0.0f);
            } else if (ls.frame(double(idx) + double(alpha), true, f) && f.split) {
                // gsoff1 (§29): a split-screen shot, as b3replay --offscreen draws it (both views' blooms warmed first)
                split_shot = true;
                const float va = o.size_set ? 2.0f * float(w) / float(h) : 0.0f, ha = o.size_set ? float(w) / float(h) : 4.0f / 3.0f;
                if (ls.view.show_bloom && o.bloom_warmup > 0) {
                    ls.view.bloom_last = -1;
                    ls.view.view2_state.bloom_last = -1;
                    std::vector<std::uint8_t> scratch;
                    const std::size_t i = std::size_t(idx), lo = std::max(ls.feed.segment().first, ls.feed.first());
                    // (diagnostics, nightfix: $B3_SPLIT_TIMING=1 prints the warm-up frames' mean build and draw time)
                    static const bool split_timing = [] { const char* e = std::getenv("B3_SPLIT_TIMING"); return e && *e == '1'; }();
                    double build_ms = 0, draw_ms = 0;
                    int frames = 0;
                    for (std::size_t k = i > lo + std::size_t(o.bloom_warmup) ? i - std::size_t(o.bloom_warmup) : lo; k < i; ++k) {
                        Frame wf;
                        if (!ls.frame(double(k), true, wf) || !wf.split || !wf.cam.valid) continue;
                        const auto t0 = std::chrono::steady_clock::now();
                        ls.view.split_frame(*dev, wf, ls.feed.models().heads, ls.feed.models().hud.textures, true, o.fog, spec, w, h, va, ha,
                                            views, sfp, items);
                        const auto t1 = std::chrono::steady_clock::now();
                        dev->draw_views_offscreen(w, h, views, sfp, items, scratch);
                        build_ms += std::chrono::duration<double, std::milli>(t1 - t0).count();
                        draw_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
                        ++frames;
                    }
                    if (split_timing && frames)
                        std::printf("[b3live] split timing poll %u %dx%d: %d warm-up frames, mean ms build %.1f, draw %.1f\n", poll, w, h, frames,
                                    build_ms / frames, draw_ms / frames);
                }
                ls.view.split_frame(*dev, f, ls.feed.models().heads, ls.feed.models().hud.textures, true, o.fog, spec, w, h, va, ha,
                                    views, sfp, items);
            } else if (const char* ps = std::getenv("B3_PAYLOAD_SHOT"); ps && f.cam.valid &&
                       payload_camera(f, float(std::atof(ps)), photo_cam, &pay_variant, &pay_pieces,
                                      [&](const Vehicle& v) -> bool {
                                          static const char* want = std::getenv("B3_PAYLOAD_SHOT_MODEL");
                                          if (!want) return v.npay > 0;
                                          if (v.model < 0 || std::size_t(v.model) >= ls.feed.models().heads.size()) return false;
                                          const int file = ls.view.car_file(ls.feed.models().heads[std::size_t(v.model)]);
                                          return file >= 0 && ls.view.cars[std::size_t(file)].path.find(want) != std::string::npos;
                                      }, pay_piece0)) {
                // payloads1 (diagnostics): the shot from a camera on the nearest vehicle with payload objects
                photo_shot = true;
                ls.photo_frame(*dev, f, photo_cam, o.size_set ? float(w) / float(h) : f.cam.half_w / f.cam.half_h, o.fog, spec, fp, items,
                               o.size_set ? float(w) / float(h) : 4.0f / 3.0f);
                std::printf("[payloads1] shot poll %u (+%.2f): the camera at (%.2f, %.2f, %.2f) on a payload vehicle (variant %d, %d pieces; "
                            "the first at", poll, double(alpha), double(photo_cam.m.r[3][0]), double(photo_cam.m.r[3][1]), double(photo_cam.m.r[3][2]),
                            pay_variant, pay_pieces);
                for (int i = 0; i < 4 && i < pay_pieces; ++i)
                    std::printf(" (%.3f, %.3f, %.3f)", double(pay_piece0[3 * i]), double(pay_piece0[3 * i + 1]), double(pay_piece0[3 * i + 2]));
                std::printf(")\n");
            } else if (o.native_pad && f.cam.valid && PhotoMode::instance().camera_at(poll, f.cam, photo_cam)) {
                photo_shot = true;   // (a free view's bloom is its own frame's: no warm-up)
                ls.photo_frame(*dev, f, photo_cam, o.size_set ? float(w) / float(h) : f.cam.half_w / f.cam.half_h, o.fog, spec, fp, items,
                               o.size_set ? float(w) / float(h) : 4.0f / 3.0f);
                PhotoMode::instance().dof_at(poll, photo_cam, ls.player_car(f), fp.view_proj, fp.dof);   // photo2: off unless turned on
                if (fp.dof.on)
                    std::printf("[b3photo] shot poll %u: depth of field, blur radius %.3f of the height, autofocus at (%.3f, %.3f) x %.2f\n", poll,
                                double(fp.dof.radius), double(fp.dof.point[0]), double(fp.dof.point[1]), double(fp.dof.focus_scale));
                if (PhotoMode::instance().motion_at(poll, photo_cam, f.vehicles, fp.motion) && fp.motion.on) {   // photoblur: off unless turned on
                    std::printf("[b3photo] shot poll %u: motion blur, %d boxes, camera offset (%.3f, %.3f, %.3f) m", poll, fp.motion.boxes,
                                double(fp.motion.cam[0]), double(fp.motion.cam[1]), double(fp.motion.cam[2]));
                    for (int k = 0; k < fp.motion.boxes; ++k)
                        std::printf("%s box %d move (%.3f, %.3f, %.3f) lo (%.2f, %.2f, %.2f) hi (%.2f, %.2f, %.2f)", k ? ";" : ":", k,
                                    double(fp.motion.box[k].move[0]), double(fp.motion.box[k].move[1]), double(fp.motion.box[k].move[2]),
                                    double(fp.motion.box[k].lo[0]), double(fp.motion.box[k].lo[1]), double(fp.motion.box[k].lo[2]),
                                    double(fp.motion.box[k].hi[0]), double(fp.motion.box[k].hi[1]), double(fp.motion.box[k].hi[2]));
                    std::printf("\n");
                }
                std::printf("[b3photo] shot poll %u: the free camera at (%.2f, %.2f, %.2f), field of view %.1f degrees\n", poll,
                            double(photo_cam.m.r[3][0]), double(photo_cam.m.r[3][1]), double(photo_cam.m.r[3][2]),
                            2.0 * std::atan(double(photo_cam.half_h)) * 180.0 / 3.14159265358979);
            } else {
            if (ls.view.show_bloom && o.bloom_warmup > 0) {
                // inproc1: the bloom's kept picture warmed over the ticks before, as b3replay --offscreen does it (post1,
                // --bloom-warmup), so a shot compares like for like with the offline frame
                ls.view.bloom_last = -1;
                std::vector<std::uint8_t> scratch;
                const std::size_t i = std::size_t(idx), lo = std::max(ls.feed.segment().first, ls.feed.first());
                // sparkdet: a warm-up cut short by ticks the feed had already dropped (not by the segment's start) is said
                const std::size_t want = i > std::size_t(o.bloom_warmup) ? i - std::size_t(o.bloom_warmup) : 0;
                if (want < lo && ls.feed.first() > ls.feed.segment().first && ls.feed.first() > want)
                    std::printf("[b3live] shot poll %u: bloom warm-up from tick %zu, not %zu (the feed had dropped the ticks before)\n", poll, lo, want);
                for (std::size_t k = i > lo + std::size_t(o.bloom_warmup) ? i - std::size_t(o.bloom_warmup) : lo; k < i; ++k) {
                    Frame wf;
                    if (!ls.frame(double(k), true, wf) || !wf.cam.valid) continue;
                    b3gfx::FrameParams wp;
                    ls.params(wf, o.size_set ? float(w) / float(h) : wf.cam.half_w / wf.cam.half_h, o.fog, spec, wp,
                              o.size_set ? float(w) / float(h) : 4.0f / 3.0f);
                    std::vector<b3gfx::DrawItem> witems;
                    ls.view.render_aspect = o.size_set ? float(w) / float(h) : 0.0f;
                    ls.view.draw_list(*dev, wf, ls.feed.models().heads, !shot_whole_track() && !ls.feed.at(k).replay_cam.on && !ls.feed.at(k).finish_cam.on && !ls.seam_following, wp.eye, witems);
                    dev->draw_offscreen(w, h, wp, witems, scratch);
                }
            }
            ls.frame(double(idx) + double(alpha), true, f);
            ls.params(f, o.size_set ? float(w) / float(h) : f.cam.half_w / f.cam.half_h, o.fog, spec, fp,
                      o.size_set ? float(w) / float(h) : 4.0f / 3.0f);
            ls.view.render_aspect = o.size_set ? float(w) / float(h) : 0.0f;
            // (shots draw what the game streamed, culled by its camera, as it does: the golden's pictures; replaycams: a view of
            // ours on a car far from the game's camera has the whole track, as the window always draws it; finishfollow: the
            // finish camera's set pieces too; $B3_SHOT_WHOLE_TRACK=1, checks: every shot as the window draws it, DRAW DISTANCE's)
            ls.view.draw_list(*dev, f, ls.feed.models().heads, !shot_whole_track() && !ls.feed.at(idx).replay_cam.on && !ls.feed.at(idx).finish_cam.on && !ls.seam_following, fp.eye, items);
            // nightperf (diagnostics): B3_VIEW_ABPROF=N builds a race shot's lists N times more (as the window does each frame,
            // the whole track) and prints the median of each of draw_list's stages and of the frame's params; the shot
            // itself is the list above
            if (static const int vpn = [] { const char* e = std::getenv("B3_VIEW_ABPROF"); return e ? std::atoi(e) : 0; }(); vpn > 0 && race && !split_shot) {
                static const char* const kStage[8] = {"static", "vehicles", "effects", "game data", "popcorn", "coronas / rain", "sparks", "params"};
                std::vector<double> ms[8];
                std::vector<b3gfx::DrawItem> pitems;
                for (int r = 0; r < vpn; ++r) {
                    b3gfx::FrameParams pfp;
                    const std::uint64_t t0 = b3live::now_ns();
                    ls.params(f, o.size_set ? float(w) / float(h) : f.cam.half_w / f.cam.half_h, o.fog, spec, pfp, o.size_set ? float(w) / float(h) : 4.0f / 3.0f);
                    ms[7].push_back(double(b3live::now_ns() - t0) * 1e-6);
                    pitems.clear();
                    ls.view.prof_on = true;
                    ls.view.prof_ns.fill(0);
                    ls.view.draw_list(*dev, f, ls.feed.models().heads, false, pfp.eye, pitems);
                    ls.view.prof_on = false;
                    for (int k = 0; k < 7; ++k) ms[k].push_back(double(ls.view.prof_ns[std::size_t(k)]) * 1e-6);
                }
                std::string line;
                double total = 0;
                for (int k = 0; k < 8; ++k) {
                    std::sort(ms[k].begin(), ms[k].end());
                    const double m = ms[k][ms[k].size() / 2];
                    total += m;
                    char b[80];
                    std::snprintf(b, sizeof b, "%s%s %.3f", k ? ", " : "", kStage[k], m);
                    line += b;
                }
                std::printf("[b3live] view abprof poll %u x%d%s%s: median ms %s; sum %.3f (%zu items)\n", poll, vpn, ls.view.night_on(f) ? " night" : "",
                            ls.view.rain_on(f) ? " rain" : "", line.c_str(), total, pitems.size());
            }
            if (!PhotoMode::instance().game_paused() && ls.view.mirror_frame(*dev, f, ls.feed.models().heads, o.fog, spec, w, h, items)) dev->set_inset(&ls.view.mirror_pass());   // incar2
            std::memcpy(hp.view_proj, fp.view_proj, sizeof hp.view_proj);
            hp.vehicles = &f.vehicles;
            driver_labels_list(ls, driver_labels, *dev, f, fp.view_proj, o.size_set ? float(w) / float(h) : 4.0f / 3.0f, items, h, w);   // options3
            hud_lo = items.size();
            ls.view.hud_carousel = f.carousel; ls.view.hud_tick = f.tick;   // paint3
            ls.view.hud_list(*dev, f.hud, ls.feed.models().hud.textures, o.size_set ? float(w) / float(h) : 4.0f / 3.0f, items, h, w, &hp);
            hud_hi = items.size();
            hud_variants = true;
            }
            // sdk2b: the code mods' 2D of the shot's tick, after the game's HUD (not over photo mode's free view)
            if (idx >= 0 && !photo_shot)
                if (const auto& mo = ls.feed.at(std::size_t(idx)).mod_overlay) {
                    const std::size_t n = ModOverlay::instance().draw_list(*dev, w, h, *mo, items);
                    std::printf("[b3live] shot poll %u: mod overlay drawn (%zu of %zu items, record %u)\n", poll, n, mo->items.size(), mo->serial);
                }
            if (pc_page.drawn()) {   // mac5: the page as it is now (a shot is taken a few polls after its own); the ROOM's overlay
                pc_page.set_clock(float(poll) / 60.0f);   // the focused row's pulse at the shot's poll, not at host time
                ls.view.host_ui_hud_textures = &ls.feed.models().hud.textures;
                pc_page.set_output(h, o.size_set ? float(w) / float(h) : 4.0f / 3.0f);   // glyphs: the icons at their size on screen
                pc_page.set_view(o.size_set ? float(w) / float(h) : 4.0f / 3.0f, ls.view.hud_wide, ls.view.hud_trax.shown, ls.view.hud_trax.x0, ls.view.hud_trax.y0, ls.view.hud_trax.x1, ls.view.hud_trax.y1, ls.view.hud_trax.text);
                ls.view.host_ui_list(*dev, pc_page.ui(ls.feed.at(ls.feed.last()).host_fonts, ls.feed.models().hud.textures),
                                     o.size_set ? float(w) / float(h) : 4.0f / 3.0f, items, h, w);
                std::printf("[b3live] shot poll %u: %s drawn\n", poll, pc_page.panel_open() ? "car paint panel" : "PC SETTINGS page");   // paintsel
            }
            // records5: the achievement popup of the shot's tick
            if (idx >= 0 && !photo_shot && !pc_page.active() && ls.feed.at(std::size_t(idx)).achievement.opacity) {
                const HostAchievement& ac = ls.feed.at(std::size_t(idx)).achievement;
                ls.view.host_ui_hud_textures = &ls.feed.models().hud.textures;
                ls.view.host_ui_list(*dev, achievement_ui(ach_label, ls, pc_page, ac), o.size_set ? float(w) / float(h) : 4.0f / 3.0f, items, h, w);
                std::printf("[b3live] shot poll %u: achievement popup drawn (%s)\n", poll, ac.title.c_str());
            }
            // records3: the RECORDS page's board label of the shot's tick
            if (idx >= 0 && !photo_shot && !pc_page.active() && ls.feed.at(std::size_t(idx)).records_board.opacity) {
                const HostRecordsBoard& rb = ls.feed.at(std::size_t(idx)).records_board;
                ls.view.host_ui_hud_textures = &ls.feed.models().hud.textures;
                ls.view.host_ui_list(*dev, records_board_ui(records_label, ls, pc_page, rb), o.size_set ? float(w) / float(h) : 4.0f / 3.0f, items, h, w);
                ls.view.host_ui_list(*dev, boards_prompt_ui(boards_prompt, ls, pc_page, rb), o.size_set ? float(w) / float(h) : 4.0f / 3.0f, items, h, w);
                std::printf("[b3live] shot poll %u: records board label drawn (%s)\n", poll, rb.title.c_str());
            }
            // todrace (racetime.h): the track page's DAY / NIGHT label of the shot's tick (its opacity the game's, in game time)
            if (idx >= 0 && !photo_shot && !pc_page.active() && ls.feed.at(std::size_t(idx)).race_time.label_opacity) {
                const HostRaceTime& rt = ls.feed.at(std::size_t(idx)).race_time;
                ls.view.host_ui_hud_textures = &ls.feed.models().hud.textures;
                ls.view.host_ui_list(*dev, race_time_ui(race_label, ls, pc_page, rt), o.size_set ? float(w) / float(h) : 4.0f / 3.0f, items, h, w);
                std::printf("[b3live] shot poll %u: time of day label drawn (%s, opacity %u, %s)\n", poll,
                            race_time_text(rt.label_choice, ls.view.night.on, "").c_str(), unsigned(rt.label_opacity),
                            prompt_device_name(ls.view.prompt_device));
            }
            // replayview (racetime.h): the REPLAY prompt on a results page at the shot's tick
            if (idx >= 0 && !photo_shot && !pc_page.active() && ls.feed.at(std::size_t(idx)).replay == 1) {
                ls.view.host_ui_hud_textures = &ls.feed.models().hud.textures;
                ls.view.host_ui_list(*dev, replay_prompt_ui(replay_prompt, ls, pc_page, true), o.size_set ? float(w) / float(h) : 4.0f / 3.0f, items, h, w);
                std::printf("[b3live] shot poll %u: REPLAY prompt drawn (%s)\n", poll, prompt_device_name(ls.view.prompt_device));
            }
            // online3: FRIENDS' status dots at the shot's tick
            if (idx >= 0 && !photo_shot && !pc_page.active() && ls.feed.at(std::size_t(idx)).friend_dots.rows) {
                ls.view.host_ui_list(*dev, friend_dots_ui(ls.feed.at(std::size_t(idx)).friend_dots), o.size_set ? float(w) / float(h) : 4.0f / 3.0f, items, h, w);
                std::printf("[b3live] shot poll %u: FRIENDS' status dots drawn (%u rows)\n", poll, unsigned(ls.feed.at(std::size_t(idx)).friend_dots.rows));
            }
            if (idx >= 0 && !photo_shot && !pc_page.active() && ls.feed.at(std::size_t(idx)).friend_dots.start) {   // online: the host's Start
                ls.view.host_ui_hud_textures = &ls.feed.models().hud.textures;
                ls.view.host_ui_list(*dev, start_prompt_ui(start_prompt, ls, pc_page), o.size_set ? float(w) / float(h) : 4.0f / 3.0f, items, h, w);
                std::printf("[b3live] shot poll %u: the host's Start prompt drawn\n", poll);
            }
            // paintsel (paintsel.h): the PAINT prompt on SELECT CAR at the shot's tick (its opacity the game's, in game time)
            if (idx >= 0 && !photo_shot && !pc_page.active() && ls.feed.at(std::size_t(idx)).paint_sel.opacity) {
                const HostPaintSel& ps = ls.feed.at(std::size_t(idx)).paint_sel;
                ls.view.host_ui_hud_textures = &ls.feed.models().hud.textures;
                ls.view.host_ui_list(*dev, paint_sel_ui(paint_prompt, ls, pc_page, ps), o.size_set ? float(w) / float(h) : 4.0f / 3.0f, items, h, w);
                std::printf("[b3live] shot poll %u: PAINT prompt drawn (player %u, opacity %u, %s)\n", poll, unsigned(ps.player) + 1,
                            unsigned(ps.opacity), prompt_device_name(ls.view.prompt_device));
            }
            // elim1 (racetime.h): TIMED ELIMINATION's countdown at the shot's tick
            if (idx >= 0 && !photo_shot && !pc_page.active() && ls.feed.at(std::size_t(idx)).elim_timer.seconds >= 0) {
                const int sec = ls.feed.at(std::size_t(idx)).elim_timer.seconds;
                ls.view.host_ui_hud_textures = &ls.feed.models().hud.textures;
                ls.view.host_ui_list(*dev, elim_countdown.ui(ls.feed.at(ls.feed.last()).host_fonts, ls.feed.models().hud.textures,
                                                             ls.feed.at(std::size_t(idx)).elim_timer, pc_page.ui_language()),
                                     o.size_set ? float(w) / float(h) : 4.0f / 3.0f, items, h, w);
                std::printf("[b3live] shot poll %u: elimination countdown drawn (%d s)\n", poll, sec);
            }
            // gearbox (racetime.h): the manual gearbox's gear at the shot's tick
            if (idx >= 0 && !photo_shot && !pc_page.active() && ls.feed.at(std::size_t(idx)).gear.gear >= -1) {
                const HostGear& gt = ls.feed.at(std::size_t(idx)).gear;
                ls.view.host_ui_hud_textures = &ls.feed.models().hud.textures;
                ls.view.host_ui_list(*dev, gear_indicator.ui(ls.feed.at(ls.feed.last()).host_fonts, ls.feed.models().hud.textures, gt,
                                                             pc_page.ui_language()),
                                     o.size_set ? float(w) / float(h) : 4.0f / 3.0f, items, h, w);
                std::printf("[b3live] shot poll %u: gear indicator drawn (%s)\n", poll, gear_text(gt.gear).c_str());
            }
            // mac5: the video skip hint at the shot's tick (its opacity is the game's, in game time)
            if (idx >= 0 && !photo_shot && ls.feed.at(std::size_t(idx)).skip_hint && pc_page.settings().skip_hint) {
                const float op = float(ls.feed.at(std::size_t(idx)).skip_hint) / 255.0f;
                skip_hint.draw_list(*dev, w, h, op, ls.view.prompt_device, items, pc_page.ui_language(), game_face(ls), ls.view.prompt_keys);   // photolang; readfix N19: the bindings
                std::printf("[b3live] shot poll %u: skip hint drawn (opacity %.2f, %s)\n", poll, double(op),
                            prompt_device_name(ls.view.prompt_device));
            }
            // speedrun1: the speedrun timer of the shot's tick (its numbers the game's, the marks up to its poll)
            if (race && !photo_shot && !split_shot && !pc_page.active()) {
                const std::vector<speedrun::Row> rows = ls.speedrun_rows(pc_page.settings().speedrun_timer, std::size_t(idx));
                if (!rows.empty()) {
                    speedrun_panel.draw_list(*dev, w, h, rows, items, pc_page.ui_language(), game_face(ls));   // photolang
                    std::string text;
                    for (const speedrun::Row& r : rows) text += (text.empty() ? "" : " | ") + r.label + " " + r.value;
                    // (the exact values, and the tick before's text: evidence against the game's own HUD lap timer in the shot)
                    const Tick& tk = ls.feed.at(std::size_t(idx));
                    const Tick* pv = std::size_t(idx) > ls.feed.first() ? &ls.feed.at(std::size_t(idx) - 1) : nullptr;
                    std::printf("[b3live] shot poll %u: speedrun timer drawn: %s (race time %.9g, lap time %.9g = %08X; ticks per frame %d; the "
                                "tick before: race %s, lap %.9g = %s)\n", poll, text.c_str(), double(tk.score.time), double(tk.score.lap_time),
                                ls.b3_f32_bits(tk.score.lap_time), tk.ticks_per_frame, pv ? speedrun::time_text(pv->score.time).c_str() : "-",
                                pv ? double(pv->score.lap_time) : 0.0, pv ? speedrun::time_text(pv->score.lap_time).c_str() : "-");
                }
            }
            // online waits: the corner indicator as the window draws it, from this poll's tick
            if (!photo_shot && idx >= 0 && !ls.feed.at(std::size_t(idx)).online_wait.empty()) {
                Notice wb;
                wb.show_bubble({ls.feed.at(std::size_t(idx)).online_wait}, Notice::Tone::kNeutral, 1.0e6f);
                wb.draw_list(*dev, w, h, 0.0f, items);
                std::printf("[b3live] shot poll %u: the online corner indicator drawn (%s)\n", poll, ls.feed.at(std::size_t(idx)).online_wait.c_str());
            }
            // gsoff1: the FPS panel when the setting (or --fps-counter) asks for it (an offscreen shot counts no frames: 0)
            if (!photo_shot && fps_shot != FpsView::kOff) {
                FpsPanel none;
                fps_shot_info.width = w;
                fps_shot_info.height = h;
                none.draw_list(*dev, w, h, b3live::now_ns(), fps_shot, fps_shot_corner, ls.view.hud_size, fps_shot_info, nullptr, race, items);
                std::printf("[b3live] shot poll %u: FPS counter drawn (%s)\n", poll, fps_shot == FpsView::kMinimal ? "minimal" : fps_shot == FpsView::kStandard ? "standard" : "detailed");
            }
            if (std::uint32_t since = 0; !photo_shot) {   // replaycams: the camera / driver line as it was at this poll (3 s from its change)
                if (const std::string l = ReplayCams::instance().label_at(poll, &since); !l.empty() && poll - since < 4u * 60u) {
                    Notice& n = replay_notice;   // (one kept: its texture made again only when the line changes)
                    n.show_bubble({l}, Notice::Tone::kNeutral, 3.0f);
                    n.draw_list(*dev, w, h, float(poll - since) / 60.0f, items);
                    if (n.visible()) std::printf("[b3live] shot poll %u: replay camera line \"%s\" drawn\n", poll, l.c_str());
                }
            }
            if (!photo_shot && mods_line_seen && poll >= mods_line_poll && poll < mods_line_poll + std::uint32_t(kModsLineSeconds * 60.0f)) {
                ls.view.host_ui_hud_textures = &ls.feed.models().hud.textures;   // gameplay mods: the line, within its time
                ls.view.host_ui_list(*dev, ls.feed.empty() ? nullptr : mods_line.ui(ls.feed.at(ls.feed.last()).host_fonts, ls.feed.models().hud.textures, pc_page.ui_language()),
                                     o.size_set ? float(w) / float(h) : 4.0f / 3.0f, items, h, w);
                std::printf("[b3live] shot poll %u: the gameplay mods line drawn\n", poll);
            }
            if (!photo_shot && hd_notice.visible() && poll >= hd_notice_poll) {   // hdkey: the key's notice, aged to this poll
                const float age = float(poll - hd_notice_poll) / 60.0f;
                hd_notice.draw_list(*dev, w, h, std::max(0.0f, age - hd_notice_age), items);
                hd_notice_age = std::max(hd_notice_age, age);
                if (hd_notice.visible()) std::printf("[b3live] shot poll %u: HD TEXTURES notice drawn (%.2f s after the key)\n", poll, double(age));
            }
            char path[512];
            std::snprintf(path, sizeof path, "%s/live_%u_%g.png", o.out_dir.c_str(), poll, double(alpha));
            const bool shot_drawn = split_shot ? dev->draw_views_offscreen(w, h, views, sfp, items, rgba) : dev->draw_offscreen(w, h, fp, items, rgba);
            dev->set_inset(nullptr);   // incar2: the mirror's (if any) for this shot only
            if (!shot_drawn || !b3asset::write_png_rgba(path, w, h, rgba.data())) {
                std::printf("[b3live] shot poll %u: draw or write failed\n", poll);
                continue;
            }
            // incar (a test aid, $B3_INCAR_SHEET=1): this race shot again with each player car of the disc (PVEH's classes'
            // CAR*.BGV) as the player's car, drawn only, without the 2D: the bonnet view per car at the same spot and moment
            // (live_<poll>_sheet<k>_<class>_<file>.png); each drawn twice (the first measures its bonnet)
            if (static const bool sheet = [] { const char* e = std::getenv("B3_INCAR_SHEET"); return e && e[0] == '1'; }(); sheet && race && !split_shot) {
                int nsheet = 0;
                for (std::size_t k = 0; k < ls.view.cars.size(); ++k) {
                    const std::filesystem::path cp(ls.view.cars[k].path);
                    std::string cls = cp.parent_path().filename().string(), name = cp.stem().string(), ext = cp.extension().string();
                    for (char& c : ext) c = char(std::toupper(static_cast<unsigned char>(c)));
                    if (ext != ".BGV" || cp.parent_path().parent_path().filename().string() != "PVEH" || cls == "TSPC") continue;
                    ls.view.incar_sheet_file = int(k);
                    std::vector<b3gfx::DrawItem> sitems;
                    b3gfx::FrameParams sfp2;
                    for (int pass = 0; pass < 2; ++pass) {
                        Frame sf;
                        if (!ls.frame(double(idx) + double(alpha), true, sf)) break;
                        ls.params(sf, o.size_set ? float(w) / float(h) : sf.cam.half_w / sf.cam.half_h, o.fog, spec, sfp2, o.size_set ? float(w) / float(h) : 4.0f / 3.0f);
                        ls.view.render_aspect = o.size_set ? float(w) / float(h) : 0.0f;
                        sitems.clear();
                        ls.view.draw_list(*dev, sf, ls.feed.models().heads, false, sfp2.eye, sitems);
                    }
                    char sp[600];
                    std::snprintf(sp, sizeof sp, "%s/live_%u_sheet%02d_%s_%s.png", o.out_dir.c_str(), poll, nsheet, cls.c_str(), name.c_str());
                    if (dev->draw_offscreen(w, h, sfp2, sitems, rgba)) b3asset::write_png_rgba(sp, w, h, rgba.data());
                    ++nsheet;
                }
                ls.view.incar_sheet_file = -1;
                std::printf("[b3live] shot poll %u: the bonnet view's sheet, %d cars\n", poll, nsheet);
            }
            // surface (diagnostics, docs/remaster-features.md §18): B3_SURFACE_ABTIME=N redraws this shot's frame N times in each
            // of four forms (surface off, relief + sheen, ambient occlusion, all), interleaved so the machine's load drifts
            // equally over them, and prints the median draw + read-back time of each. The picture written above is unchanged.
            if (static const int abn = [] { const char* e = std::getenv("B3_SURFACE_ABTIME"); return e ? std::atoi(e) : 0; }(); abn > 0 && !split_shot) {
                b3gfx::FrameParams::Surface on = fp.surface;
                if (on.relief <= 0) on.relief = 3.0f;
                if (on.sheen <= 0) on.sheen = 0.35f;
                if (on.ao <= 0) on.ao = 0.8f;
                std::vector<double> ms[4];
                std::vector<std::uint8_t> scratch;
                for (int r = 0; r < abn; ++r)
                    for (int k = 0; k < 4; ++k) {
                        b3gfx::FrameParams afp = fp;
                        afp.surface = b3gfx::FrameParams::Surface{};
                        afp.surface.ao_radius = on.ao_radius;
                        if (k == 1 || k == 3) { afp.surface.relief = on.relief; afp.surface.sheen = on.sheen; }
                        if (k == 2 || k == 3) afp.surface.ao = on.ao;
                        const auto t0 = std::chrono::steady_clock::now();
                        dev->draw_offscreen(w, h, afp, items, scratch);
                        ms[k].push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
                    }
                double med[4];
                for (int k = 0; k < 4; ++k) { std::sort(ms[k].begin(), ms[k].end()); med[k] = ms[k][ms[k].size() / 2]; }
                std::printf("[b3live] surface abtime poll %u %dx%d x%d: median ms off %.2f, relief+sheen %.2f (+%.2f), ao %.2f (+%.2f), all %.2f (+%.2f)\n",
                            poll, w, h, abn, med[0], med[1], med[1] - med[0], med[2], med[2] - med[0], med[3], med[3] - med[0]);
            }
            // roadrefl (diagnostics, docs/remaster-features.md §50): B3_ROAD_REFL_ABTIME=N redraws this shot's frame N times with
            // ROAD REFLECTIONS Off, Low and High, interleaved, and prints the median draw + read-back time of each. The picture
            // written above is unchanged
            if (static const int rbn = [] { const char* e = std::getenv("B3_ROAD_REFL_ABTIME"); return e ? std::atoi(e) : 0; }(); rbn > 0 && !split_shot) {
                std::vector<double> ms[3];
                std::vector<std::uint8_t> scratch;
                for (int r = 0; r < rbn; ++r)
                    for (int k = 0; k < 3; ++k) {
                        b3gfx::FrameParams afp = fp;
                        afp.road_refl.level = k;
                        const auto t0 = std::chrono::steady_clock::now();
                        dev->draw_offscreen(w, h, afp, items, scratch);
                        ms[k].push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
                    }
                double med[3];
                for (int k = 0; k < 3; ++k) { std::sort(ms[k].begin(), ms[k].end()); med[k] = ms[k][ms[k].size() / 2]; }
                std::printf("[b3live] roadrefl abtime poll %u %dx%d x%d%s%s: median ms off %.2f, low %.2f (+%.2f), high %.2f (+%.2f)\n", poll, w, h, rbn,
                            fp.night.on ? " night" : "", fp.surface.wet > 0 ? " rain" : "", med[0], med[1], med[1] - med[0], med[2], med[2] - med[0]);
            }
            // lamphaze (diagnostics, docs/remaster-features.md §54): B3_LAMP_HAZE_ABTIME=N redraws a night shot's frame N times
            // with LAMP HAZE off, as Low (8 lamps, a quarter size) and as High (32, half size), interleaved (the shot as run
            // with B3_LAMP_HAZE set: its density); the median draw + read-back time of each
            if (static const int hbn = [] { const char* e = std::getenv("B3_LAMP_HAZE_ABTIME"); return e ? std::atoi(e) : 0; }(); hbn > 0 && fp.night.on && !split_shot) {
                std::vector<double> ms[3];
                std::vector<std::uint8_t> scratch;
                for (int r = 0; r < hbn; ++r)
                    for (int k = 0; k < 3; ++k) {
                        b3gfx::FrameParams afp = fp;
                        afp.night.haze_lamps = k == 0 ? 0 : k == 1 ? 8 : 32;
                        afp.night.haze_div = k == 1 ? 4 : 2;
                        const auto t0 = std::chrono::steady_clock::now();
                        dev->draw_offscreen(w, h, afp, items, scratch);
                        ms[k].push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
                    }
                double med[3];
                for (int k = 0; k < 3; ++k) { std::sort(ms[k].begin(), ms[k].end()); med[k] = ms[k][ms[k].size() / 2]; }
                std::printf("[b3live] haze abtime poll %u %dx%d x%d%s, %d lamps: median ms off %.2f, low %.2f (+%.2f), high %.2f (+%.2f)\n", poll, w, h, hbn,
                            fp.surface.wet > 0 ? " rain" : "", fp.night.streets, med[0], med[1], med[1] - med[0], med[2], med[2] - med[0]);
            }
            // headbeam (diagnostics, docs/remaster-features.md §53): B3_BEAM_ABTIME=N redraws a night shot's frame N times with
            // HEADLIGHT BEAMS Classic and Shaped (as set: run with B3_HEADLIGHT_BEAMS=1), interleaved; the median draw +
            // read-back time of each
            if (static const int bbn = [] { const char* e = std::getenv("B3_BEAM_ABTIME"); return e ? std::atoi(e) : 0; }(); bbn > 0 && fp.night.on && !split_shot) {
                std::vector<double> ms[2];
                std::vector<std::uint8_t> scratch;
                for (int r = 0; r < bbn; ++r)
                    for (int k = 0; k < 2; ++k) {
                        b3gfx::FrameParams afp = fp;
                        afp.night.beam_style = k;
                        const auto t0 = std::chrono::steady_clock::now();
                        dev->draw_offscreen(w, h, afp, items, scratch);
                        ms[k].push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
                    }
                double med[2];
                for (int k = 0; k < 2; ++k) { std::sort(ms[k].begin(), ms[k].end()); med[k] = ms[k][ms[k].size() / 2]; }
                std::printf("[b3live] beam abtime poll %u %dx%d x%d, %d lamps: median ms classic %.2f, shaped %.2f (%+.2f)\n", poll, w, h, bbn,
                            fp.night.lamps, med[0], med[1], med[1] - med[0]);
            }
            // nightshadow (diagnostics, docs/remaster-features.md §51): B3_LAMP_SHADOW_ABTIME=N redraws a night shot's frame N
            // times with LAMP SHADOWS off, as Low (the first 3 tiles, 256 texels, 3 x 3) and as High (the frame's tiles, 512,
            // 5 x 5), interleaved, and prints the median draw + read-back time of each (the shot as run with B3_LAMP_SHADOWS=2)
            if (static const int lbn = [] { const char* e = std::getenv("B3_LAMP_SHADOW_ABTIME"); return e ? std::atoi(e) : 0; }();
                lbn > 0 && fp.night.on && !split_shot) {
                std::vector<double> ms[3];
                std::vector<std::uint8_t> scratch;
                for (int r = 0; r < lbn; ++r)
                    for (int k = 0; k < 3; ++k) {
                        b3gfx::FrameParams afp = fp;
                        if (k == 0) afp.night.lamp_shadows = 0;
                        if (k == 1) {
                            afp.night.lamp_shadows = std::min(afp.night.lamp_shadows, 3);
                            afp.night.lamp_shadow_side = 256;
                            afp.night.lamp_shadow_kernel = 1;
                        }
                        if (k == 2) {
                            afp.night.lamp_shadow_side = 512;
                            afp.night.lamp_shadow_kernel = 2;
                        }
                        const auto t0 = std::chrono::steady_clock::now();
                        dev->draw_offscreen(w, h, afp, items, scratch);
                        ms[k].push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
                    }
                double med[3];
                for (int k = 0; k < 3; ++k) { std::sort(ms[k].begin(), ms[k].end()); med[k] = ms[k][ms[k].size() / 2]; }
                std::printf("[b3live] lampshadow abtime poll %u %dx%d x%d%s, %d tiles: median ms off %.2f, low %.2f (+%.2f), high %.2f (+%.2f)\n", poll, w, h,
                            lbn, fp.surface.wet > 0 ? " rain" : "", fp.night.lamp_shadows, med[0], med[1], med[1] - med[0], med[2], med[2] - med[0]);
            }
            // night mode (diagnostics, docs/remaster-features.md §17): B3_NIGHT_ABTIME=N redraws a night shot's frame N times
            // with the night stage off (the same items: the pools are skipped by day), on without the projected beams and
            // the tunnel fade (nightlights §17.2: Night::spot off, so no depth pre-pass; with the beams on the item list has
            // no pools either), and on as set, interleaved, and prints the median draw + read-back time of each. The
            // picture written above is unchanged. nightdist (§35.11): a fourth form, on as set without the far tier's pools
            // (its cost: the far tier's lamps and the batches they took)
            if (static const int nbn = [] { const char* e = std::getenv("B3_NIGHT_ABTIME"); return e ? std::atoi(e) : 0; }(); nbn > 0 && fp.night.on && !split_shot) {
                std::vector<double> ms[4];
                std::vector<std::uint8_t> scratch;
                for (int r = 0; r < nbn; ++r)
                    for (int k = 0; k < 4; ++k) {
                        b3gfx::FrameParams afp = fp;
                        afp.night.on = k > 0;
                        if (k == 1) { afp.night.spot = false; afp.night.enclosed = 0; }
                        if (k == 3) afp.night.far_streets = 0;
                        const auto t0 = std::chrono::steady_clock::now();
                        dev->draw_offscreen(w, h, afp, items, scratch);
                        ms[k].push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
                    }
                double med[4];
                for (int k = 0; k < 4; ++k) { std::sort(ms[k].begin(), ms[k].end()); med[k] = ms[k][ms[k].size() / 2]; }
                std::printf("[b3live] night abtime poll %u %dx%d x%d: median ms day %.2f, night %.2f (+%.2f, %+.1f%%), night without beams %.2f; "
                            "the beams +%.2f (%d lamps); the far tier +%.2f (%d lamps)\n", poll, w, h, nbn, med[0], med[2], med[2] - med[0],
                            100.0 * (med[2] - med[0]) / std::max(med[0], 1e-6), med[1], med[2] - med[1], fp.night.spot ? fp.night.lamps : 0,
                            med[2] - med[3], fp.night.far_streets);
            }
            // nightperf (diagnostics): B3_NIGHT_ABPARTS=N redraws a night shot's frame N times by day, at night as set, and at
            // night with each of its parts left out (Device::set_night_diag's bits), interleaved; the median draw + read-back
            // time of each and what each part costs (as set minus without it). The picture written above is unchanged
            if (static const int pbn = [] { const char* e = std::getenv("B3_NIGHT_ABPARTS"); return e ? std::atoi(e) : 0; }(); pbn > 0 && fp.night.on && !split_shot) {
                static const int kMask[] = {0, 0, 1, 2, 4, 8, 16, 32, 64, 1 | 2 | 4 | 8 | 16 | 32 | 64};
                static const char* const kName[] = {"day", "night as set", "grades", "beams' draw", "break's store / reload", "fixtures",
                                                    "depth copy", "coronas / additive", "nightcover depth", "all of these"};
                constexpr int kN = int(sizeof kMask / sizeof kMask[0]);
                std::vector<double> ms[kN];
                std::vector<std::uint8_t> scratch;
                for (int r = 0; r < pbn; ++r)
                    for (int k = 0; k < kN; ++k) {
                        b3gfx::FrameParams afp = fp;
                        afp.night.on = k > 0;
                        dev->set_night_diag(kMask[k]);
                        const auto t0 = std::chrono::steady_clock::now();
                        dev->draw_offscreen(w, h, afp, items, scratch);
                        ms[k].push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
                    }
                dev->set_night_diag(0);
                double med[kN];
                for (int k = 0; k < kN; ++k) { std::sort(ms[k].begin(), ms[k].end()); med[k] = ms[k][ms[k].size() / 2]; }
                std::string parts;
                for (int k = 2; k < kN; ++k) {
                    char b[96];
                    std::snprintf(b, sizeof b, "%s%s %+.2f", k > 2 ? ", " : "", kName[k], med[1] - med[k]);
                    parts += b;
                }
                std::printf("[b3live] night abparts poll %u %dx%d x%d%s, %d lamps %d streets: median ms day %.2f, night %.2f (+%.2f); the parts: %s\n", poll, w,
                            h, pbn, fp.surface.wet > 0 ? " rain" : "", fp.night.lamps, fp.night.streets, med[0], med[1], med[1] - med[0], parts.c_str());
            }
            ++shots_written;
            std::printf("[b3live] shot poll %u (+%.2f): tick %ld, %s, route %s, %zu draws, %zu vehicles -> %s\n", poll, double(alpha), idx,
                        race ? (split_shot ? "race, split screen" : photo_shot ? "race (photo mode)" : "race") : "front end", ls.view.route.c_str(),
                        items.size(), f.vehicles.size(), path);
            // night mode (§17; todrace: the track page's choice or TIME OF DAY). racetimefix: the view's night_on, not the frame's
            // night pass -- rain by day runs that pass for its overcast grade (no lights), which is not night
            if (race && ls.view.night_on(f))
                std::printf("[b3live] shot poll %u: drawn at night (%s)\n", poll, f.race_time ? "the race's own choice" : "TIME OF DAY");
            if (race && ls.view.rain_on(f))   // racetimefix: the checks' word that a race shot is in the rain (§38)
                std::printf("[b3live] shot poll %u: drawn in the rain (%s)\n", poll, f.race_time ? "the race's own choice" : "WEATHER");
            // tunenav1: the F9 overlay as a script left it (live_<poll>_<alpha>_tune.png), and B3TUNE_OVERLAY_SHOTS' views of
            // it (live_<poll>_<alpha>_tune<k>.png), each over this shot's picture; after the shot, which stays without it, and
            // each with the bloom's kept picture started again (as the HUD size variants below: a draw carries into the next)
            if (!photo_shot && !pc_page.active()) {
                TuneConsole& tc = TuneConsole::instance();
                auto tune_shot = [&](const std::string& what, const char* suffix) {
                    std::vector<b3gfx::DrawItem> titems = items;
                    tc.draw_list(*dev, w, h, titems);
                    b3gfx::FrameParams tfp = fp;
                    if (tfp.bloom.on) { tfp.bloom.restart = true; tfp.bloom.renders = 1.0f; }
                    char tp[512];
                    std::snprintf(tp, sizeof tp, "%s/live_%u_%g_tune%s.png", o.out_dir.c_str(), poll, double(alpha), suffix);
                    if ((split_shot ? dev->draw_views_offscreen(w, h, views, sfp, titems, rgba) : dev->draw_offscreen(w, h, tfp, titems, rgba)) &&
                        b3asset::write_png_rgba(tp, w, h, rgba.data()))
                        std::printf("[b3live] shot poll %u: tuning overlay %s -> %s\n", poll, what.c_str(), tp);
                };
                if (const char* cl = std::getenv("B3_CARLOOK_PANEL_SHOT")) {   // reflect2: the CAR LOOK panel over this shot (docs/car-look.md)
                    CarLookPanel& cp = CarLookPanel::instance();
                    cp.set_enabled(true);
                    cp.open_now(true);
                    for (int k = 0; k < std::atoi(cl); ++k) cp.move(1);
                    std::vector<b3gfx::DrawItem> citems = items;
                    cp.draw_list(*dev, w, h, citems);
                    b3gfx::FrameParams cfp = fp;
                    if (cfp.bloom.on) { cfp.bloom.restart = true; cfp.bloom.renders = 1.0f; }
                    char cpth[512];
                    std::snprintf(cpth, sizeof cpth, "%s/live_%u_%g_carlook.png", o.out_dir.c_str(), poll, double(alpha));
                    if (dev->draw_offscreen(w, h, cfp, citems, rgba) && b3asset::write_png_rgba(cpth, w, h, rgba.data()))
                        std::printf("[b3live] shot poll %u: CAR LOOK panel -> %s\n", poll, cpth);
                    cp.open_now(false);
                    cp.set_enabled(false);
                }
                if (tc.open()) tune_shot("(as the script left it)", "");
                static const char* tune_shots = std::getenv("B3TUNE_OVERLAY_SHOTS");
                if (tune_shots && *tune_shots && tc.available()) {
                    const std::string list = tune_shots;
                    int k = 0;
                    for (std::size_t at = 0; at <= list.size(); ++k) {
                        const std::size_t comma = list.find(',', at);
                        const std::string st = list.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
                        at = comma == std::string::npos ? list.size() + 1 : comma + 1;
                        if (tc.shot_state(st)) tune_shot(st, std::to_string(k).c_str());
                    }
                    tc.end_shots();
                }
            }
            // textsize1 (diagnostics): B3_HUD_SIZE_SHOTS=<level,...> (1 115 %, 2 130 %, 3 150 %) -- the same race shot again
            // with the HUD at those sizes (live_<poll>_<alpha>_hud<percent>.png; only the HUD's items are built again). The
            // bloom's kept picture is started again for each (it would carry the draw before: the 3D of two variants then
            // differs at its bright spots), so the variants' pictures differ only where the HUD does; level 0 gives the
            // 100 % picture on that footing (hud100) to compare against
            static const char* size_shots = std::getenv("B3_HUD_SIZE_SHOTS");
            if (size_shots && hud_variants && hud_hi <= items.size()) {
                const int keep = ls.view.hud_size;
                b3gfx::FrameParams vfp = fp;
                if (vfp.bloom.on) { vfp.bloom.restart = true; vfp.bloom.renders = 1.0f; }
                for (const char* p = size_shots; *p;) {
                    char* end = nullptr;
                    const long lvl = std::strtol(p, &end, 10);
                    if (end == p) break;
                    p = *end == ',' ? end + 1 : end;
                    if (lvl < 0 || lvl >= a11y::kHudSizeLevels) continue;
                    std::vector<b3gfx::DrawItem> vitems(items.begin(), items.begin() + std::ptrdiff_t(hud_lo));
                    ls.view.hud_size = int(lvl);
                    ls.view.hud_carousel = f.carousel; ls.view.hud_tick = f.tick;   // paint3
                    ls.view.hud_list(*dev, f.hud, ls.feed.models().hud.textures, o.size_set ? float(w) / float(h) : 4.0f / 3.0f, vitems, h, w, &hp);
                    vitems.insert(vitems.end(), items.begin() + std::ptrdiff_t(hud_hi), items.end());
                    std::snprintf(path, sizeof path, "%s/live_%u_%g_hud%d.png", o.out_dir.c_str(), poll, double(alpha), a11y::hud_size_percent(int(lvl)));
                    if (dev->draw_offscreen(w, h, vfp, vitems, rgba) && b3asset::write_png_rgba(path, w, h, rgba.data()))
                        std::printf("[b3live] shot poll %u: HUD SIZE %d%% -> %s\n", poll, a11y::hud_size_percent(int(lvl)), path);
                }
                ls.view.hud_size = keep;
            }
            std::fflush(stdout);
        }
        ls.shot_seg.reset();   // (the shots' own segments only while each is drawn)
        if (ended) break;
        // bench: one display frame as the window draws it (game camera, interpolated), offscreen with read-back
        if (o.bench_w > 0 && !ls.ready() && ls.feed.state() == LiveFeed::State::kSynced && !ls.feed.empty()) {
            // menu1: a front-end frame as the window draws it
            const std::uint64_t cnow = b3live::now_ns();
            double x = display_x(clock, ls.feed, o, o.delay, cnow);
            if (const long hold = ls.hold_before_race(); hold >= 0) x = std::min(x, double(hold));   // loadlag1
            Frame f;
            if (ls.frontend_frame(x, f)) {
                race_log.frame(ls, false, 0);
                b3gfx::FrameParams fp;
                items.clear();
                ls.view.frontend_frame(*dev, f, ls.feed.models().heads, ls.feed.models().hud.textures, float(o.bench_w) / float(o.bench_h), o.bench_w, o.bench_h, fp, items);
                const std::uint64_t f1 = b3live::now_ns();
                if (!dev->draw_offscreen(o.bench_w, o.bench_h, fp, items, rgba)) ++bench_failed;
                const std::uint64_t f2 = b3live::now_ns();
                lat_log.frame(ls.feed, f, clock, f0, cnow, f2);
                if (!bench_dump.empty()) bench_frame_dump(ls.feed.at(std::min(f.tick, ls.feed.last())).poll, f1 - f0, f2 - f1, rgba);   // paint3
                static const double slow_ms = [] { const char* e = std::getenv("B3_BENCH_SLOW"); return e ? std::atof(e) : 0.0; }();
                if (slow_ms > 0 && double(f1 - f0) / 1e6 >= slow_ms)   // paint3 diagnostics: the front end's slow builds
                    std::printf("[b3live] bench slow front-end build: poll %u, %.1f ms\n", ls.feed.at(std::min(f.tick, ls.feed.last())).poll, double(f1 - f0) / 1e6);
                fe_build.push_back(double(f1 - f0) / 1e6);
                fe_draw.push_back(double(f2 - f1) / 1e6);
                fe_frame.push_back(double(f2 - f0) / 1e6);
            } else SDL_Delay(1);
        } else if (o.bench_w > 0 && ls.ready()) {
            const std::uint64_t cnow = b3live::now_ns();
            const double x = display_x(clock, ls.feed, o, o.delay, cnow);
            {
                ClockStats& c = cstat[clock.rate < 45.0 ? 1 : 0];
                ++c.frames;
                c.starved += clock.starved;
                c.lag_ms.push_back(clock.age_ms);
                if (prev_seg == ls.feed.segment().id && prev_ns && cnow > prev_ns) {
                    if (x < prev_x) ++c.backwards;
                    c.speed.push_back((x - prev_x) / (double(cnow - prev_ns) * 1e-9 * clock.rate));
                }
                if (prev_seg == ls.feed.segment().id && !clock.ff_hold && ls.feed.state() != LiveFeed::State::kEnded)   // (motionend)
                    bstats.frame(cnow, x, clock.rate);
                else bstats.reset_run();
                bstats.ticks(ls.feed);
                prev_x = x; prev_ns = cnow; prev_seg = ls.feed.segment().id;
            }
            Frame f;
            b3perf::Scope drawlist_scope(b3perf::kDrawList);   // perf3 (the bench's frames: B3_PERF_LOG)
            {
                b3perf::Scope interp_scope(b3perf::kDlInterp);
                const double xs = ls.seam_time(x);   // seamless
                ls.frame(xs, lat_mode != Latency::kNewest, f);
                blend.apply(ls, xs, lat_mode != Latency::kNewest, f, cnow);   // perf1
                rcar.apply(ls, xs, f);   // remotecar (step 5)
                race_log.frame(ls, true, ls.feed.at(f.tick).poll);
                ls.view.seam_done();   // seamless (as the window)
            }
            b3gfx::FrameParams fp;
            items.clear();
            const float ba = float(o.bench_w) / float(o.bench_h);
            if (f.split) {   // gsoff1 (§29)
                ls.view.split_frame(*dev, f, ls.feed.models().heads, ls.feed.models().hud.textures, false, o.fog, o.specular, o.bench_w, o.bench_h,
                                    2.0f * ba, ba, views, sfp, items);
            } else {
            ls.params(f, ba, o.fog, o.specular, fp);
            ls.view.render_aspect = ba;
            {
                b3perf::Scope world_scope(b3perf::kDlWorld);
                ls.view.draw_list(*dev, f, ls.feed.models().heads, false, fp.eye, items);
                if (!PhotoMode::instance().game_paused() && ls.view.mirror_frame(*dev, f, ls.feed.models().heads, o.fog, o.specular, o.bench_w, o.bench_h, items)) dev->set_inset(&ls.view.mirror_pass());   // incar2
            }
            HudProjection hp;
            std::memcpy(hp.view_proj, fp.view_proj, sizeof hp.view_proj);
            hp.vehicles = &f.vehicles;
            b3perf::Scope hud_scope(b3perf::kDlHud);
            ls.view.hud_carousel = f.carousel; ls.view.hud_tick = f.tick;   // paint3
            ls.view.hud_list(*dev, f.hud, ls.feed.models().hud.textures, ba, items, o.bench_h, o.bench_w, &hp);
            hud_scope.end();
            }
            drawlist_scope.end();
            const std::uint64_t f1 = b3live::now_ns();
            if (!(f.split ? dev->draw_views_offscreen(o.bench_w, o.bench_h, views, sfp, items, rgba) : dev->draw_offscreen(o.bench_w, o.bench_h, fp, items, rgba))) ++bench_failed;
            if (ls.view.merge_check && !f.split && ls.view.merge_sec1 >= ls.view.merge_sec0 && ls.view.merge_sec1 <= items.size()) {
                // mergefar (3.2): B3_MERGE_CHECK=1 -- the frame with its whole-track section merged, against the list as drawn
                // (and that list once more: a frame whose picture moves between two draws is not compared)
                static std::uint64_t mc_frames = 0, mc_differ = 0, mc_moving = 0, mc_saved = 0;
                std::vector<b3gfx::DrawItem> merged(items.begin(), items.begin() + std::ptrdiff_t(ls.view.merge_sec0));
                merged.insert(merged.end(), ls.view.merge_alt.begin(), ls.view.merge_alt.end());
                merged.insert(merged.end(), items.begin() + std::ptrdiff_t(ls.view.merge_sec1), items.end());
                std::vector<std::uint8_t> mpic, again;
                dev->draw_offscreen(o.bench_w, o.bench_h, fp, merged, mpic);
                dev->draw_offscreen(o.bench_w, o.bench_h, fp, items, again);
                ++mc_frames;
                mc_saved += (ls.view.merge_sec1 - ls.view.merge_sec0) - std::min(ls.view.merge_alt.size(), ls.view.merge_sec1 - ls.view.merge_sec0);
                if (again != rgba) ++mc_moving;
                else if (mpic != rgba && ++mc_differ <= 5) {
                    std::size_t n = 0;
                    int dmax = 0;
                    for (std::size_t i = 0; i + 3 < rgba.size() && i + 3 < mpic.size(); i += 4) {
                        int d = 0;
                        for (int c = 0; c < 3; ++c) d = std::max(d, std::abs(int(rgba[i + std::size_t(c)]) - int(mpic[i + std::size_t(c)])));
                        if (d) { ++n; dmax = std::max(dmax, d); }
                    }
                    std::printf("[b3live] merge check: frame %llu (poll %u) differs: %zu pixels, at most %d\n", static_cast<unsigned long long>(mc_frames),
                                ls.feed.at(std::min(f.tick, ls.feed.last())).poll, n, dmax);
                    if (const char* d = std::getenv("B3_MERGE_CHECK_DIR"); d && *d) {
                        const std::string b = std::string(d) + "/merge_" + std::to_string(mc_frames);
                        b3asset::write_png_rgba(b + "_unmerged.png", o.bench_w, o.bench_h, rgba.data());
                        b3asset::write_png_rgba(b + "_merged.png", o.bench_w, o.bench_h, mpic.data());
                    }
                }
                if (mc_frames % 10 == 0)
                    std::printf("[b3live] merge check: %llu frames, %llu differed (%llu moving, not compared); %.0f fewer draws a frame (%zu in the section)\n",
                                static_cast<unsigned long long>(mc_frames), static_cast<unsigned long long>(mc_differ), static_cast<unsigned long long>(mc_moving),
                                double(mc_saved) / double(mc_frames), ls.view.merge_sec1 - ls.view.merge_sec0);
            }
            if (ls.view.draw_cull_check && !f.split) {   // drawcull (3.1): B3_DRAW_CULL_CHECK=1 -- the frame without the culled draws
                static std::uint64_t dc_frames = 0, dc_differ = 0, dc_left = 0;
                std::vector<b3gfx::DrawItem> kept;
                kept.reserve(items.size());
                std::size_t m = 0;
                for (std::size_t i = 0; i < items.size(); ++i) {
                    if (m < ls.view.cull_marks.size() && ls.view.cull_marks[m] == i) { ++m; continue; }
                    kept.push_back(items[i]);
                }
                std::vector<std::uint8_t> culled, again;
                dev->draw_offscreen(o.bench_w, o.bench_h, fp, kept, culled);
                // (and the whole list once more: a frame whose picture moves between two draws of the same list -- the race
                // start's intro blur advances with each draw -- says nothing about the culling: counted apart)
                dev->draw_offscreen(o.bench_w, o.bench_h, fp, items, again);
                static std::uint64_t dc_moving = 0;
                const bool moving = again != rgba;
                if (moving) ++dc_moving;
                ++dc_frames;
                dc_left += ls.view.cull_marks.size();
                if (!moving && culled != rgba && ++dc_differ <= 5) {
                    // (where: the pixels that differ, their box, and both pictures beside the log when B3_DRAW_CULL_CHECK_DIR is set)
                    std::size_t n = 0;
                    int x0 = o.bench_w, y0 = o.bench_h, x1 = -1, y1 = -1, dmax = 0;
                    for (std::size_t i = 0; i + 3 < rgba.size() && i + 3 < culled.size(); i += 4) {
                        int d = 0;
                        for (int c = 0; c < 3; ++c) d = std::max(d, std::abs(int(rgba[i + std::size_t(c)]) - int(culled[i + std::size_t(c)])));
                        if (!d) continue;
                        ++n;
                        dmax = std::max(dmax, d);
                        const int px = int((i / 4) % std::size_t(o.bench_w)), py = int((i / 4) / std::size_t(o.bench_w));
                        x0 = std::min(x0, px); y0 = std::min(y0, py); x1 = std::max(x1, px); y1 = std::max(y1, py);
                    }
                    std::printf("[b3live] draw cull check: frame %llu (poll %u) differs: %zu pixels, at most %d, in (%d,%d)-(%d,%d); %zu draws left out\n",
                                static_cast<unsigned long long>(dc_frames), ls.feed.at(std::min(f.tick, ls.feed.last())).poll, n, dmax, x0, y0, x1, y1,
                                ls.view.cull_marks.size());
                    if (const char* d = std::getenv("B3_DRAW_CULL_CHECK_DIR"); d && *d) {
                        const std::string b = std::string(d) + "/cull_" + std::to_string(dc_frames);
                        b3asset::write_png_rgba(b + "_all.png", o.bench_w, o.bench_h, rgba.data());
                        b3asset::write_png_rgba(b + "_culled.png", o.bench_w, o.bench_h, culled.data());
                    }
                }
                if (dc_frames % 10 == 0)
                    std::printf("[b3live] draw cull check: %llu frames, %llu differed (%llu moving between two draws of the whole list, not compared); "
                                "%.0f draws a frame left out of %zu\n", static_cast<unsigned long long>(dc_frames), static_cast<unsigned long long>(dc_differ),
                                static_cast<unsigned long long>(dc_moving), double(dc_left) / double(dc_frames), items.size());
            }
            dev->set_inset(nullptr);   // incar2
            const std::uint64_t f2 = b3live::now_ns();
            {   // paint3 diagnostics (B3_BENCH_DUMP, B3_BENCH_SLOW), as the front end's above
                const unsigned poll = ls.feed.at(std::min(f.tick, ls.feed.last())).poll;
                static const double slow_ms = [] { const char* e = std::getenv("B3_BENCH_SLOW"); return e ? std::atof(e) : 0.0; }();
                if (slow_ms > 0 && double(f1 - f0) / 1e6 >= slow_ms)
                    std::printf("[b3live] bench slow build: poll %u, %.1f ms\n", poll, double(f1 - f0) / 1e6);
                if (!bench_dump.empty()) bench_frame_dump(poll, f1 - f0, f2 - f1, rgba);
            }
            lat_log.frame(ls.feed, f, clock, f0, cnow, f2);
            if (const double a = clock.latch_age_ms(ls.feed, double(std::min(f.tick, ls.feed.last())) + double(f.alpha), f2); a >= 0) sched_age.push_back(a);
            t_build.push_back(double(f1 - f0) / 1e6);
            t_draw.push_back(double(f2 - f1) / 1e6);
            t_frame.push_back(double(f2 - f0) / 1e6);
            ++bench_frames;
            b3perf::frame_end(o.bench_w, o.bench_h);
        } else {
            SDL_Delay(1);
        }
    }
    b3perf::finish();   // perflog: the timing files written out and closed (the bench's lines are all queued by now)
    const auto& f = ls.feed;
    std::printf("[b3live] feed %s ended: %llu records (%llu keyframes), %llu ticks, %llu resyncs; %d track loads (%.0f ms total); %d of %zu shots\n",
                o.name.c_str(), static_cast<unsigned long long>(f.records), static_cast<unsigned long long>(f.keyframes),
                static_cast<unsigned long long>(f.ticks_total), static_cast<unsigned long long>(f.resyncs), ls.loads, ls.load_ms_total,
                shots_written, shots_.size());
    if (!o.verify.empty())
        std::printf("[b3live] verify against %s: %llu ticks identical, %llu differ, %llu polls not in the file\n", o.verify.c_str(),
                    static_cast<unsigned long long>(f.verified), static_cast<unsigned long long>(f.verify_differ),
                    static_cast<unsigned long long>(f.verify_missing));
    if (!fe_frame.empty()) {
        double total = 0;
        for (double v : fe_frame) total += v;
        std::printf("[b3live] bench %dx%d front end: %zu frames, %.1f fps; ms p50/p95/p99/max: frame %.2f/%.2f/%.2f/%.2f, CPU %.2f/%.2f/%.2f/%.2f,"
                    " GPU draw + read-back %.2f/%.2f/%.2f/%.2f\n", o.bench_w, o.bench_h, fe_frame.size(), 1000.0 * double(fe_frame.size()) / total,
                    pct(fe_frame, 50), pct(fe_frame, 95), pct(fe_frame, 99), pct(fe_frame, 100), pct(fe_build, 50), pct(fe_build, 95),
                    pct(fe_build, 99), pct(fe_build, 100), pct(fe_draw, 50), pct(fe_draw, 95), pct(fe_draw, 99), pct(fe_draw, 100));
    }
    if (bench_frames > 0) {
        double total = 0;
        for (double v : t_frame) total += v;
        std::printf("[b3live] bench %dx%d: %llu frames (%llu failed), %.1f fps while racing; ms p50/p95/p99/max: frame %.2f/%.2f/%.2f/%.2f,"
                    " CPU (drain + frame + draw list) %.2f/%.2f/%.2f/%.2f, GPU draw + read-back %.2f/%.2f/%.2f/%.2f\n",
                    o.bench_w, o.bench_h, static_cast<unsigned long long>(bench_frames), static_cast<unsigned long long>(bench_failed),
                    1000.0 * double(bench_frames) / total, pct(t_frame, 50), pct(t_frame, 95), pct(t_frame, 99), pct(t_frame, 100),
                    pct(t_build, 50), pct(t_build, 95), pct(t_build, 99), pct(t_build, 100), pct(t_draw, 50), pct(t_draw, 95),
                    pct(t_draw, 99), pct(t_draw, 100));
        for (int k = 0; k < 2; ++k) {
            ClockStats& c = cstat[k];
            if (!c.frames) continue;
            std::printf("[b3live] clock %s ticks (%s rule): %llu frames, delay %.1f ticks; age of the shown state ms p1/p50/p99/max %.1f/%.1f/%.1f/%.1f;"
                        " at the newest tick %llu (%.2f %%), steps backwards %llu; speed / tick rate p0.1/p1/p50/p99/p99.9 %.2f/%.2f/%.3f/%.2f/%.2f\n",
                        k ? "30 Hz (crash)" : "60 Hz (race)", o.clock_old ? "db55faa" : "live2 groups", static_cast<unsigned long long>(c.frames), o.delay, pct(c.lag_ms, 1),
                        pct(c.lag_ms, 50), pct(c.lag_ms, 99), pct(c.lag_ms, 100), static_cast<unsigned long long>(c.starved),
                        100.0 * double(c.starved) / double(c.frames), static_cast<unsigned long long>(c.backwards), pct(c.speed, 0.1),
                        pct(c.speed, 1), pct(c.speed, 50), pct(c.speed, 99), pct(c.speed, 99.9));
        }
        if (bstats.frames) std::printf("%s\n", bstats.summary("bench").c_str());   // stutter
        if (!sched_age.empty())   // lat1
            std::printf("[b3live] latency %s: latch -> frame done ms p5/p50/p95/p99 %.1f/%.1f/%.1f/%.1f, schedule margin %.1f ms\n", o.latency.c_str(),
                        pct(sched_age, 5), pct(sched_age, 50), pct(sched_age, 95), pct(sched_age, 99), clock.margin_ms);
    }
    WindowStats::print_decode(ls.feed);   // perf
    lat_log.write(o, "offscreen", 0);
    warm_end(*dev, warm_file);   // perf4
    std::fflush(stdout);
    dev.reset();
    if (hidden) SDL_DestroyWindow(hidden);
    SDL_Quit();
    return shots_written == int(shots_.size()) && f.verify_differ == 0 ? 0 : 1;
}

// Start-up stages of the live window, logged with a watchdog that reports a stage taking over 5 s (first windowed
// test, 2026-11-04: the window stopped responding before its first log line).
struct StageLog {
    std::atomic<const char*> stage{"start"};
    std::atomic<std::uint64_t> since{0};
    std::atomic<bool> done{false};
    std::thread watch;
    StageLog() {
        since = b3live::now_ns();
        try {   // spawnsafe: a diagnostic; refused, the start goes on without it
            if (b3port::spawn_refused()) throw std::system_error(std::make_error_code(std::errc::resource_unavailable_try_again));
            watch = std::thread([this] {
                std::uint64_t reported = 0;
                while (!done) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(250));
                    const std::uint64_t at = since, now = b3live::now_ns();
                    if (!done && now - at > 5000000000ull && now - reported > 5000000000ull) {
                        std::printf("[b3live] watchdog: still in stage '%s' after %.1f s\n", stage.load(), double(now - at) * 1e-9);
                        std::fflush(stdout);
                        reported = now;
                    }
                }
            });
        } catch (const std::system_error&) {
            b3port::spawn_note("the start's stage watchdog");
        }
    }
    ~StageLog() { finish(); }
    void enter(const char* s) {
        std::printf("[b3live] stage: %s\n", s);
        std::fflush(stdout);
        stage = s;
        since = b3live::now_ns();
    }
    void finish() {
        done = true;
        if (watch.joinable()) watch.join();
    }
};

// nofallback1: the game's stop (live.h set_game_stopped)
namespace {
std::mutex g_stop_m;
std::string g_stop_function;
std::atomic<bool> g_stopped{false};
}  // namespace
void set_game_stopped(const std::string& function) {
    std::lock_guard<std::mutex> lk(g_stop_m);
    g_stop_function = function.empty() ? std::string("unknown") : function;
    g_stopped.store(true, std::memory_order_release);
}
std::string game_stopped() {
    if (!g_stopped.load(std::memory_order_acquire)) return {};
    std::lock_guard<std::mutex> lk(g_stop_m);
    return g_stop_function;
}

// effects2: whether the PC runs on battery (BATTERY SAVER). SDL's power state; B3_FORCE_BATTERY=1 / 0 forces it (a test aid:
// the checks run on desktops)
static bool on_battery_power() {
    if (const char* e = std::getenv("B3_FORCE_BATTERY")) return e[0] == '1';
    return SDL_GetPowerInfo(nullptr, nullptr) == SDL_POWERSTATE_ON_BATTERY;
}

int run_live_window(const LiveOptions& o) {
    StageLog sl;
    sl.enter("SDL_Init");
    // The game's window keeps the focus when this one appears (the player plays there; this window only shows).
    // (inproc1: --activate when this is the only window)
    SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, o.activate ? "1" : "0");
    // the game's identity for the desktop (Wayland app-id, X11 class, the Windows / macOS app name)
    if (o.inproc) SDL_SetAppMetadata("Burnout 3 Native", b3port::version(), "b3port.native");
    // issue #16 (b3port/trigger_rumble.h): TRIGGER RUMBLE on Windows: SDL's RawInput controller path, which reaches an Xbox
    // pad's trigger motors (read at the joystick subsystem's start: before SDL_Init; only with the row on)
    if (b3port::apply_trigger_rumble_hints(o.settings && o.settings->rumble_triggers))
        std::printf("[b3pad] TRIGGER RUMBLE: SDL's RawInput controller path (the trigger motors of Xbox pads)\n");
    NativePad::instance().set_trigger_path(o.settings && o.settings->rumble_triggers);   // (the start's: noted; a change re-opens)
    eventstall::ime_off_for_this_thread();   // imeoff (Windows): before this thread's first window
    if (!SDL_Init(SDL_INIT_VIDEO)) { std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return 1; }
    sl.enter("SDL_CreateWindow");
    // test builds: the native game's title carries the build's version (include/b3report/version.h)
    const std::string title_name = o.inproc ? std::string("Burnout 3 (native) ") + b3port::version() : std::string("b3live");
    SDL_Window* win = SDL_CreateWindow((title_name + (o.inproc && o.safe_mode ? " - SAFE MODE" : "")).c_str(), o.w, o.h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY |
                                                             (o.fullscreen ? SDL_WINDOW_FULLSCREEN : 0));
    if (!win) { std::fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError()); return 1; }
    if (o.inproc) {   // the game's window: the built-in B3 icon (taskbar, Dock, Alt-Tab)
        if (SDL_Surface* icon = b3port::app_icon_surface()) {
            SDL_SetWindowIcon(win, icon);
            SDL_DestroySurface(icon);
        }
    }
    sl.enter("GPU device and swapchain");
    b3gfx::Options opt;
    opt.msaa = o.msaa;
    // losslog: the GPU progress markers in the window, on ($B3_GPU_MARKS=0: off). Measured on the RTX 4080 SUPER (a race,
    // 165 fps, two runs each): GPU time p50 4.10 / 4.11 ms with them, 4.04 / 4.06 without; the frame loop unchanged
    opt.loss_marks = [] { const char* e = std::getenv("B3_GPU_MARKS"); return !(e && *e == '0'); }();
    opt.dither = o.dither;   // perf1
    if (o.settings) { filter_options(o.settings->filter, opt); scale_options(*o.settings, opt); }   // settings1
    if (o.settings && o.settings->dither) opt.dither = 1.0f;   // perf1: DITHER
    opt.ps2_output = o.settings && o.settings->ps2_output;   // ps2out: OUTPUT PS2
    opt.ps2_texture_lod = o.settings && o.settings->ps2_texture_lod;   // texlod: DISTANT TEXTURES PS2
    opt.ps2_reflection_map = o.settings && o.settings->ps2_reflection_map;   // spheremap: REFLECTION MAP PS2
    opt.driver = o.driver;
    if (opt.driver.empty() && o.settings) opt.driver = graphics_api_driver(*o.settings);   // d3d12 (GRAPHICS API; --driver wins)
    opt.present = o.vsync ? b3gfx::PresentMode::kVsync : b3gfx::PresentMode::kUncapped;
    const Latency lat_mode = latency_mode(o);
    // lat1: the low-latency modes keep the GPU's frame queue short and wait for the swapchain before sampling the clock.
    // perf4: Auto (frames_in_flight < 0, the default) starts at 1 and adapts (FramesAuto below) when the latency mode is the
    // default too; a chosen Low / Newest keeps 1 (the player asked for the least delay); B3_FIF_AUTO=0 keeps 1.
    const bool fif_auto = lat_mode != Latency::kSmooth && o.frames_in_flight < 0 && o.latency_auto &&
                          !(std::getenv("B3_FIF_AUTO") && std::getenv("B3_FIF_AUTO")[0] == '0');
    if (lat_mode != Latency::kSmooth) opt.frames_in_flight = o.frames_in_flight < 0 ? 1 : o.frames_in_flight;
    // fifauto: Auto's 1 / 2 held by the device (no SDL_SetGPUAllowedFramesInFlight at a change: that one stalls a frame);
    // B3_FIF_SOFT=0 changes SDL's queue as before (comparisons)
    opt.frames_soft = fif_auto && !(std::getenv("B3_FIF_SOFT") && std::getenv("B3_FIF_SOFT")[0] == '0');
    std::string err;
    auto dev = b3gfx::Device::create(win, opt, &err);
    if (!dev) { std::fprintf(stderr, "b3gfx: %s\n", err.c_str()); return 1; }
    b3asset::set_hd_compressed(dev->supports_bc());   // hdgpu: HD replacements stay BC on the GPU
    hd_memory_mode(*dev, o.settings ? &*o.settings : nullptr);   // texpack: HD TEXTURE MEMORY
    std::printf("[b3live] window: feed %s, driver %s, MSAA %dx, present %s, %d frames in flight%s, latency %s\n", o.name.c_str(), dev->driver_name(),
                dev->msaa(), dev->present_mode_name(), dev->frames_in_flight(), fif_auto ? " (auto)" : "", o.latency.c_str());
    // latefence (P1, 2026-12-19, the render-thread profile: 24 % of the window's race frame was this wait, the CPU idle while
    // the GPU finished the last frame): in the Low mode with Auto's frames held by the device, the last frame's GPU wait
    // comes just before the frame is recorded (dev->wait_last_frame below), not at the loop's top: the feed's drain, the
    // interpolation and the draw lists are made while the GPU finishes, and the GPU still holds at most one frame. The
    // swapchain wait stays at the top. B3_LATE_FENCE=0: the wait at the top as before. Window only (offscreen unchanged).
    const bool late_fence = opt.frames_soft && lat_mode == Latency::kLow && !(std::getenv("B3_LATE_FENCE") && std::getenv("B3_LATE_FENCE")[0] == '0');
    dev->set_late_fence(late_fence);
    if (late_fence) std::printf("[b3live] latefence: the last frame's GPU wait just before the next frame's recording (B3_LATE_FENCE=0: at the frame's start)\n");
    b3gfx::FramesAuto fif;   // perf4
    fif.set_current(dev->frames_in_flight());
    // fifauto: FRAMES IN FLIGHT Auto judges the GPU's waits (the fences); the swapchain acquire's wait is the presentation
    // side's (a free image / drawable: macOS's compositor hands CAMetalLayer drawables back at the display's rate), which a
    // second frame in flight does not help. B3_FIF_WAITS=all counts both as before.
    const bool fif_all_waits = std::getenv("B3_FIF_WAITS") && std::string(std::getenv("B3_FIF_WAITS")) == "all";
    // fifauto: B3_PERF_BISECT=<seconds per step> (perfbisect.h); B3_GPU_TIME=<n>: the GPU's work on every n-th frame
    b3replay::PerfBisect bisect(std::getenv("B3_PERF_BISECT") ? std::atof(std::getenv("B3_PERF_BISECT")) : 0.0);
    const int gpu_every = std::getenv("B3_GPU_TIME") ? std::max(0, std::atoi(std::getenv("B3_GPU_TIME"))) : bisect.on() ? 4 : 0;
    dev->set_gpu_timing(gpu_every);
    if (bisect.on())
        std::printf("[perfbisect] on: during the race frames each step turns passes off for its seconds (then the table); GPU work "
                    "sampled on every %d-th frame; MSAA %dx, present %s, %d frames in flight%s\n", gpu_every, dev->msaa(),
                    dev->present_mode_name(), dev->frames_in_flight(), fif_auto ? " (auto)" : "");
    else if (gpu_every) std::printf("[b3live] GPU work timed on every %d-th window frame (B3_GPU_TIME)\n", gpu_every);
    float fif_refresh = -1.0f;   // perf4: the display's refresh rate Auto aims for (< 0: read it)
    const std::string warm_file = warm_path(o, true);   // perf4: the pipelines and effect textures an earlier run used
    const int fif_remembered = warm_start(*dev, warm_file);   // startlag: the frames in flight the last race ran at (0: none)
    int fif_race = 0;                 // startlag: the frames in flight of the last race frame drawn (saved at the end)
    std::uint64_t fif_segment = ~0ull;   // startlag: the race segment whose start Auto judged quickly
    // test builds: the system in the run log (bug reports: the same lines as their system-info.txt)
    const std::string gpu_desc = b3port::gpu_description(static_cast<SDL_GPUDevice*>(dev->sdl_gpu_device()));
    if (o.native_pad) {
        const std::string info = b3port::system_info(gpu_desc, false);
        for (std::size_t a = 0, b; a < info.size(); a = b + 1) {
            b = info.find('\n', a);
            if (b == std::string::npos) b = info.size();
            std::printf("[b3live] system %s\n", info.substr(a, b - a).c_str());
        }
    }
    std::fflush(stdout);
    sl.enter("feed and car scan");
    LiveScene ls(o);
    const CamHooks cam_hooks(ls.view);   // readfix (R32): FINISH CAMERA's line of sight, TAKEDOWN CAMERA's world (as offscreen)
    const bool env_world_set = ls.view.car_env_world;   // fifauto: B3_PERF_BISECT's reflections step puts it back
    ls.async_routes = true;   // loadlag1: the route decoded on a worker, the window drawing meanwhile
    DisplayClock clock;
    clock.old_rule = o.clock_old;
    MotionBlend blend;   // perf1: low mode's correction blend
    RemoteCarDraw rcar;  // remotecar (step 5)
    blend.ms = lat_mode == Latency::kLow && o.lead > 0 ? o.blend_ms : 0.0;
    ls.view.effects.async_sparks = true;   // perf1: a crash's spark build on a worker, not in the frame
    ls.view.async_paint = true;            // padpaint: a car's paint map made on a worker, not in the frame
    bool running = true, interpolate = true, game_cull = false, fog = o.fog, specular = o.specular;
    // settings1: our PC settings (--settings at start, then each HSET record the game publishes when they change)
    double max_fps = o.max_fps;
    bool auto_cap = false;          // evencap: max_fps is FRAME RATE LIMIT Auto's (not the player's own number)
    double limit_was = -1.0;        // evencap: the limit last frame (its changes are logged)
    unsigned limit_changes = 0;
    bool skip_hint_setting = true;
    // fpsoverlay2: the FPS COUNTER's view (the setting, or --fps-counter; the shortcut cycles it for the session) and its corner
    FpsView fps_view = o.fps_counter ? FpsView::kStandard : FpsView::kOff;
    FpsCorner fps_corner = FpsCorner::kTopLeft;
    FpsInfo fps_info;
    {
        const std::size_t paren = gpu_desc.find(" (");
        fps_info.gpu = gpu_desc.substr(0, paren);
        const std::string drv = dev->driver_name() ? dev->driver_name() : "";
        fps_info.backend = drv == "vulkan" ? "VULKAN" : drv == "direct3d12" ? "D3D12" : drv == "metal" ? "METAL" : drv;
        for (char& ch : fps_info.backend) ch = char(std::toupper(static_cast<unsigned char>(ch)));
        for (char& ch : fps_info.gpu) ch = char(std::toupper(static_cast<unsigned char>(ch)));
        if (gpu_desc.empty() || fps_info.gpu == "UNKNOWN GPU") fps_info.gpu.clear();
    }
    int prompts_setting = 0;   // mac5: SETTINGS > BUTTON PROMPTS
    std::uint32_t settings_serial = 0;
    // effects2: BATTERY SAVER (opt-in): while SDL reports the PC on battery the settings in effect are b3settings::on_battery's
    // copy (60 fps, sparks and debris at most Medium); the power state is read every couple of seconds
    b3settings::Settings cur_settings;
    // robust2: FULLSCREEN applies when the setting changes, not on every apply (any other setting's change, a new HSET
    // record): F11 / Alt+Enter's choice stays until the setting itself is changed. The start's value (--fullscreen or
    // the setting) is the first one's.
    int fullscreen_applied = -1;   // the FULLSCREEN setting last applied; -1: none yet
    bool battery_now = false;
    std::uint64_t battery_checked_ns = 0;
    int vsync_setting = -1;   // nextstart: the VSYNC row as last seen (-1: not yet; the start's present mode stands)
    auto apply_settings = [&](const b3settings::Settings& stored) {
        cur_settings = stored;
        battery_now = stored.battery_saver && on_battery_power();
        const b3settings::Settings s = battery_now ? b3settings::on_battery(stored) : stored;
        if (battery_now) std::printf("[b3settings] on battery: BATTERY SAVER holds the frame rate to 60 and the effects to Medium at most\n");
        apply_view(ls.view, s);
        NativeAudio::instance().set_rain_volume(ls.view.rain_audio_volume());   // rainfe: RAIN VOLUME at once
        NativePad::instance().set_hold_unfocused(s.pause_unfocused);   // mac5: native_play's focus hold
        NativePad::instance().set_boost_toggle(s.boost_mode == 1);    // accessibility: BOOST Toggle (opt-in, input-changing)
        NativePad::instance().set_instant_restart(s.instant_restart == 1);   // speedrun1: INSTANT RESTART (opt-in, input-injecting)
        NativePad::instance().set_series_shoulders(s.series_shoulders == 1);   // carsel1: CAR SERIES ON L1 / R1 (on by default, input-changing)
        GarageCam::instance().set_enabled(s.garage_camera);   // garagecam1: GARAGE CAMERA (drawn only)
        OrbitCam::instance().set_enabled(s.orbit_camera);     // orbitcam1: ORBIT CAMERA (drawn only)
        OrbitCam::instance().set_style(s.orbit_style);        // orbitcam2: ORBIT STYLE
        OrbitCam::instance().set_return(s.orbit_return);      // gh36: ORBIT RETURN
        OrbitCam::instance().set_roll(s.camera_roll);          // camroll1: CAMERA ROLL (drawn only)
        incar_setting() = s.bonnet_camera;                     // incar: BONNET CAMERA, REAR-VIEW MIRROR (the window too, not
        incar_mirror_setting() = s.rear_mirror;                // only the offscreen path; $B3_INCAR / $B3_INCAR_MIRROR win)
        ls.view.mirror_allowed = !o.replay_playback;           // (no mirror in a replay played back)
        FinishCam::instance().set_level(s.finish_camera);      // finishcam1: FINISH CAMERA (drawn only)
        TakedownCam::instance().set_level(s.takedown_camera);  // takedowncam: TAKEDOWN CAMERA (drawn only)
        FinishCam::instance().set_whole_track(ls.view.whole_track);   // finishfollow (1.4.1): DRAW DISTANCE (after apply_view)
        ReplayCams::instance().set_stay(s.replay_camera_stay);   // replaycams: REPLAY CAMERA CUTS (drawn only)
        NativePad::instance().set_rumble(s.rumble == 1, s.rumble_strength, s.rumble_triggers);   // rumble1 (opt-in, game-visible)
        NativePad::instance().set_analog_pedals(s.analog_pedals);   // 1.0.1
        NativePad::instance().set_stick_dead_zone(s.stick_dead_zone);   // deadzone (1.4.1)
        NativePad::instance().set_adaptive_triggers(s.adaptive_triggers == 1, s.adaptive_triggers_strength);   // pad1 (presentation only)
        interpolate = s.interpolation;
        specular = o.specular && s.specular;
        max_fps = frame_cap_in_effect(s.frame_cap) > 0 ? double(frame_cap_in_effect(s.frame_cap)) : o.max_fps;   // slowcpu: Auto
        auto_cap = s.frame_cap == b3settings::kFrameCapAuto && frame_cap_in_effect(s.frame_cap) > 0;   // evencap
        fps_view = fps_view_from_setting(s.fps_view);
        if (o.fps_counter && fps_view == FpsView::kOff) fps_view = FpsView::kStandard;
        fps_corner = fps_corner_from_setting(s.fps_corner);
        fps_info.preset = b3settings::preset_name(b3settings::matching_preset(stored));   // what the user chose, not the battery copy
        skip_hint_setting = s.skip_hint;   // mac5
        prompts_setting = s.button_prompts;
        dev->set_dither(o.dither > 0.0f || s.dither ? 1.0f : 0.0f);   // perf1: DITHER
        dev->set_ps2_output(s.ps2_output);   // ps2out: OUTPUT
        {   // hdr (GitHub #44): DISPLAY > HDR ($B3_HDR_CURVE=srgb: sRGB's curve below white, as Windows shows SDR programs)
            b3gfx::Device::HdrSettings h;
            h.on = s.hdr;
            h.paper_white = s.hdr_paper_white;
            h.peak = s.hdr_peak;
            h.enhanced = s.hdr_highlights != 0;
            const char* curve = std::getenv("B3_HDR_CURVE");
            h.srgb_curve = curve && std::strcmp(curve, "srgb") == 0;
            dev->set_hdr(h);
        }
        dev->set_ps2_texture_lod(s.ps2_texture_lod);   // texlod: DISTANT TEXTURES
        dev->set_ps2_reflection_map(s.ps2_reflection_map);   // spheremap: REFLECTION MAP
        // nextstart: VSYNC live (the swapchain's present mode set again when the row changes; the start's own, from
        // the row, --vsync or $B3_VSYNC, stays until then)
        if (vsync_setting < 0) {
            vsync_setting = int(s.vsync);
        } else if (int(s.vsync) != vsync_setting) {
            vsync_setting = int(s.vsync);
            const bool ok = dev->set_present(s.vsync ? b3gfx::PresentMode::kVsync : b3gfx::PresentMode::kUncapped);
            std::printf("[b3settings] VSYNC %s: present mode %s%s\n", s.vsync ? "On" : "Off", dev->present_mode_name(), ok ? "" : " (not changed)");
            std::fflush(stdout);
        }
        dev->set_render_scale(float(std::clamp(s.render_scale, 50, 200)) / 100.0f);   // effects2: RENDER SCALE (perf4: up to 200)
        dev->set_sharp_upscale(s.upscaling != 0);   // 1.1 UPSCALING
        const bool want_full = fullscreen_applied < 0 ? (s.fullscreen || o.fullscreen) : s.fullscreen;
        if (fullscreen_applied < 0 || int(s.fullscreen) != fullscreen_applied) {
            const bool full = (SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN) != 0;
            if (full != want_full) SDL_SetWindowFullscreen(win, want_full);
            fullscreen_applied = int(s.fullscreen);
        }
    };
    if (o.settings) apply_settings(*o.settings);
    // mac5: the PC SETTINGS page (pcpage.h) starts from the settings loaded at start and saves to the same file
    PcPage& pc_page = PcPage::instance();
    // (safe mode: the page on the file's values, the run on safe ones over them -- PcPage::settings)
    if (o.settings) pc_page.load_settings(o.safe_mode && o.settings_file ? *o.settings_file : *o.settings, o.safe_mode && o.settings_file);
    std::uint64_t pc_page_ns = 0;
    // tunenav1: the tuning console's favourites and recently changed values, kept beside the settings
    TuneConsole::instance().set_user_dir(o.settings_path.empty() ? std::string() : std::filesystem::path(o.settings_path).parent_path().string());
    carlook::load_user(o.settings_path.empty() ? std::string() : std::filesystem::path(o.settings_path).parent_path().string());   // reflect2
    int loop_stage = 0;   // the first loop's steps are logged too
    sl.enter("first events");
    double delay = o.delay;
    int w = o.w, h = o.h, frames = 0;
    std::uint64_t title_at = b3live::now_ns(), ended_at = 0;
    std::vector<b3gfx::DrawItem> items;
    std::vector<b3gfx::Device::ViewPass> views;   // gsoff1 (§29): split-screen frames
    b3gfx::FrameParams sfp;
    bool shot_pending = false;   // mac5: F12 -- the next frame also drawn offscreen and saved as a PNG (screenshots/)
    // test builds: F10 (the native game) -- a bug report zip (include/b3report/bug_report.h) on the Desktop (else
    // Documents, else the user data folder), made on a thread; the banner says where
    bool report_pending = false;
    std::future<b3port::BugReportResult> report_job;
    // (a check: $B3_REPORT_AFTER=<s> presses F10 once, that many seconds after the window opened)
    double report_after = [] { const char* e = std::getenv("B3_REPORT_AFTER"); return e && *e ? std::atof(e) : -1.0; }();
    const std::uint64_t report_t0 = b3live::now_ns();
    std::vector<std::thread> shot_writers;
    // F12's results: written by a writer thread, shown here once done (the banner says what happened, not what was meant)
    struct ShotResult { std::string name; std::atomic<int> state{0}; };   // 0 writing, 1 saved, 2 failed
    std::vector<std::shared_ptr<ShotResult>> shot_results;
    std::vector<std::string> shot_names;   // the paths handed out this session (two shots in one second get -2, -3 ...)
    // play1: with --native-pad the window is the native game's pad (nativepad.h): keys and gamepads go to the game,
    // the viewer's keys need Ctrl, and closing the window asks the game to end (native_play), the window going once
    // the feed has ended (or after 15 s).
    NativePad& npad = NativePad::instance();
    if (o.native_pad) npad.enable();
    if (o.native_pad) pc_page.controls_start(o.controls_path);   // remap1: the bindings (controls.ini; none: the defaults)
    if (o.native_audio) NativeAudio::instance().open();   // play1: the native game's sound (this thread: SDL's)
    std::uint64_t close_deadline = 0;
    bool cursor_shown = true;   // mac5: the system cursor (hidden until the mouse moves: menumouse.h)
    // photo mode (photomode.h; native_play only): the mouse in relative mode while it is on; the camera's frame time
    PhotoMode& photo = PhotoMode::instance();
    bool photo_was = false;
    std::uint64_t photo_ns = 0;
    FpsPanel fps_panel;   // gsoff1: the FPS COUNTER setting or --fps-counter
    SkipHint skip_hint;   // mac5: the video skip hint (native_play)
    RaceTimeLabel race_label;   // todrace: the track page's DAY / NIGHT label (native_play)
    RaceTimeLabel records_label;   // records3: the RECORDS page's board label (native_play)
    RaceTimeLabel ach_label;       // records5: the achievement popup (native_play)
    PaintSelPrompt boards_prompt;  // records3: its "Boards" prompt
    PaintSelPrompt paint_prompt;   // paintsel: the PAINT prompt on SELECT CAR (native_play)
    ReplayPrompt replay_prompt;    // replayview: the REPLAY prompt on a results page (native_play)
    ReplayPrompt start_prompt{PadButton::kStart, "Start", 352.0f, "startprompt"};   // online: the waiting room's host Start, between
                                                                                       // the bar's Options and Copy code
    ElimCountdown elim_countdown;  // elim1: TIMED ELIMINATION's countdown (native_play)
    GearIndicator gear_indicator;  // gearbox: the manual gearbox's gear (native_play)
    DriverLabels driver_labels;    // options3: DRIVER LABELS (native_play)
    SpeedrunPanel speedrun_panel;   // speedrun1: the speedrun timer
    Notice notice;        // mac5: safe mode's banner
    GameplayModsLine mods_line;       // gameplay mods: the line, once per start
    std::uint64_t mods_line_until = 0;   // (its end, ns; 0: not shown yet)
    std::uint64_t notice_ns = 0;
    Notice save_bubble;   // saveflow: the save notices (show_save_bubble), apart from the banner
    Notice wait_bubble;   // online waits (2026-12-14): the small corner indicator ("CONNECTING...") while it lasts
    std::uint64_t save_bubble_ns = 0;
    Notice replay_bubble;   // replaycams: the replay viewer's camera and driver
    std::uint64_t replay_bubble_ns = 0;
    std::uint32_t replay_bubble_serial = 0;
    if (o.safe_mode) {
        // (photolang: in the player's language; the game's font is not captured yet at the start: Japanese shows English)
        const std::string lang = pc_page.ui_language();
        std::vector<std::string> lines;
        for (const char* l : o.safe_forced ? std::vector<const char*>{"SAFE MODE", "STARTED WITH LOW SETTINGS AS ASKED", "CHANGE THEM IN SETTINGS AT ANY TIME"}
                                           : std::vector<const char*>{"SAFE MODE", "THE LAST TWO STARTS DID NOT CLOSE CLEANLY",
                                                                      "THIS RUN USES LOW SETTINGS - YOURS ARE KEPT", "CHANGE THEM IN SETTINGS"})
            lines.push_back(notice_line(l, lang, nullptr));
        if (o.mods_safe_off > 0)   // modkit1b: and without mods (native_play)
            lines.push_back(o.mods_safe_off == 1 ? notice_line("YOUR MOD IS OFF FOR THIS RUN", lang, nullptr)
                                                 : notice_line("YOUR {} MODS ARE OFF FOR THIS RUN", {std::to_string(o.mods_safe_off)}, lang, nullptr));
        notice.show(lines, 12.0f);
    }
    if (!o.settings_path.empty()) {   // portable mode (1.3.0): a write-protected stick: said once at the start (saves will fail)
        const b3io::UserDirChoice in_use = b3io::user_dir_choice();
        std::error_code dec;
        if (in_use.kind == b3io::UserDirKind::kPortable && std::filesystem::is_directory(in_use.dir, dec) && !b3io::dir_writable(in_use.dir)) {
            const std::string alert = "SAVE WARNING - THE PORTABLE DATA FOLDER CAN'T BE WRITTEN - SAVES AND SETTINGS WON'T BE KEPT";
            std::printf("[b3live] notice: %s\n", alert.c_str());
            show_save_bubble(save_bubble, alert, pc_page.ui_language(), game_face(ls));
            save_bubble_ns = 0;
        }
    }
    RaceStartLog race_log;
    FpsView fps_logged = FpsView::kOff;
    LatencyLog lat_log;   // lat1
    lat_log.path = o.latency_log;
    double lat_ema = -1;  // lat1: input -> screen estimate for the title and the FPS panel (ms)
    WindowStats wstats;   // perf
    std::array<std::vector<float>, 8> view_prof_ms;   // nightperf: B3_VIEW_PROF (draw_list's stages per race frame)
    MotionStats mstats;   // stutter: how evenly the shown game time moves (the run log's "race motion" line)
    if (b3perf::init_from_env()) {   // perf3: B3_PERF_LOG
        char inf[256];
        std::snprintf(inf, sizeof inf, "driver=%s msaa=%d present=%s frames_in_flight=%d gpu=\"%s\"", dev->driver_name(), dev->msaa(), dev->present_mode_name(),
                      dev->frames_in_flight(), gpu_desc.c_str());
        b3perf::set_info(inf);
    }
    // feedbudget (live.h): the window's decode time a frame; $B3_FEED_BUDGET_MS (0: the whole queue each frame, as before)
    const std::uint64_t feed_budget_ns = [] {
        const char* e = std::getenv("B3_FEED_BUDGET_MS");
        const double ms = e && *e ? std::atof(e) : 4.0;
        return ms > 0 ? std::uint64_t(ms * 1e6) : std::uint64_t(0);
    }();
    if (feed_budget_ns != 4000000ull) std::printf("[b3live] feed decode budget %.1f ms a frame ($B3_FEED_BUDGET_MS; 0: none)\n", double(feed_budget_ns) / 1e6);
    float refresh_hz = -1.0f;        // the window's display's refresh rate (0: unknown; -1: to be read)
    std::uint64_t pace_next_ns = 0;  // the frame cap's next deadline
    // robust2: frames the device did not show (minimised / hidden window, or a device that stopped drawing)
    std::uint64_t no_frame_n = 0, no_frame_since = 0;
    bool no_frame_told = false;
    while (running) {
        const std::uint64_t top_ns = b3live::now_ns();
        // photolang: the notices' language and the game's font, settled here at the frame's top: the stop and graphics-
        // device notices below take these, so nothing is read or made when something is already wrong
        const std::string note_lang = pc_page.ui_language();
        const GameFace* const note_face = game_face(ls);
        if (ls.save_fail_note.exchange(false))   // readfix (N17 / N18): a best time or ghost could not be written (the log says where)
            notice.show({notice_line("BEST TIME NOT SAVED", note_lang, note_face)}, 4.0f, note_face);
        if (lat_mode != Latency::kSmooth && !close_deadline) dev->wait_swapchain();   // lat1: the frame starts when it can be shown
        const std::uint64_t loop_ns = b3live::now_ns();
        if (o.native_audio) NativeAudio::instance().poll(loop_ns);   // robust2: no device yet / lost: tried again
        // stall1: the frame's parts no perf stage covers (the sound device's reopening above, the window's events below):
        // a line when one takes over 100 ms (a rare front-end frame of 244 ms had its time there, B3_PERF_FRAMES)
        const std::uint64_t events_ns = b3live::now_ns();
        if (events_ns - loop_ns > 100000000ull)
            std::printf("[b3live] stall: the sound device's poll took %.0f ms\n", double(events_ns - loop_ns) / 1e6);
        {   // (tests: $B3_WINDOW_CLOSE_AFTER=<s> closes the window that many seconds after it opened, once -- the window's
            // own close request, as a player's X or Alt+F4; a window check's run then ends the way a player's does)
            static const double close_after = [] { const char* v = std::getenv("B3_WINDOW_CLOSE_AFTER"); return v && *v ? std::atof(v) : 0.0; }();
            static const std::uint64_t opened_ns = b3live::now_ns();
            static bool close_sent = false;
            if (close_after > 0.0 && !close_sent && double(b3live::now_ns() - opened_ns) / 1e9 >= close_after) {
                close_sent = true;
                SDL_Event c{};
                c.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
                c.window.windowID = SDL_GetWindowID(win);
                SDL_PushEvent(&c);
                std::printf("[b3live] B3_WINDOW_CLOSE_AFTER: the window's close requested after %.0f s\n", close_after);
                std::fflush(stdout);
            }
        }
        SDL_Event e;
        int events_n = 0;
        eventstall::install();   // stall2 (once)
        eventstall::frame_begin();
        for (;;) {
            eventstall::poll_begin();
            const bool got_event = SDL_PollEvent(&e);
            eventstall::poll_end(got_event, got_event ? e.type : 0);
            if (!got_event) break;
            ++events_n;
            struct Handled { const SDL_Event& e; ~Handled() { eventstall::handled(e.type); } } handled_mark{e};   // stall2 (every path)
            // rebind2: the window's shortcuts, whatever keys they are on (settingsui: not a key that types a name meanwhile)
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && !npad.typing(std::uint16_t(e.key.scancode), e.key.mod)) {
                using b3native::input::PortAction;
                const std::uint64_t pm = npad.port_mask(std::uint16_t(e.key.scancode), e.key.mod);   // (0 during a rebind)
                if (pm >> int(PortAction::Screenshot) & 1) shot_pending = true;   // mac5
                else if ((e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) && (npad.port_mask(std::uint16_t(e.key.scancode), 0) >> int(PortAction::Screenshot) & 1)) {
                    std::printf("[b3live] screenshot key ignored: Ctrl / Cmd is held\n");   // (a report of 'F12 does nothing' shows it)
                    std::fflush(stdout);
                }
                if ((pm >> int(PortAction::BugReport) & 1) && npad.enabled()) report_pending = true;
                if (pm >> int(PortAction::Fullscreen) & 1) SDL_SetWindowFullscreen(win, !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN));
                if (pm >> int(PortAction::FpsView) & 1) fps_view = fps_view_next(fps_view);   // fpsoverlay2 (logged below)
                if (pm >> int(PortAction::HdTextures) & 1) notice.show(hd_key(*dev, pc_page.settings(), pc_page.ui_language(), "key", game_face(ls)), 1.5f, game_face(ls));   // hdkey
            }
            // robust2: the display's refresh rate read again (the frame cap's pacing) when the window moves to another
            // display or a display's mode changes
            if (e.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED || e.type == SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED ||
                e.type == SDL_EVENT_DISPLAY_ADDED || e.type == SDL_EVENT_DISPLAY_REMOVED || e.type == SDL_EVENT_DISPLAY_MOVED)
                refresh_hz = -1.0f;
            if (o.native_audio) NativeAudio::instance().event(&e);   // robust2: a playback device added / removed
            if (e.type == SDL_EVENT_WINDOW_FOCUS_GAINED) SDL_ResetKeyboard();
            if (e.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED || e.type == SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED) fif_refresh = -1.0f;   // perf4   // a modifier left held by an OS shortcut (macOS screenshots) is let go
            if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                if (npad.enabled()) {   // play1: the native game ends; the window follows its feed
                    if (!close_deadline) {
                        npad.request_quit();
                        close_deadline = b3live::now_ns() + 15000000000ull;
                        SDL_HideWindow(win);
                        std::printf("[b3pad] window closed: the native game is asked to end\n");
                        std::fflush(stdout);
                    }
                }
                else running = false;
            }
            else if (npad.enabled() && photo.handle(e)) {}   // photo mode's keys and mouse (before the game's pad)
            else if (npad.enabled() && !pc_page.active() && CarLookPanel::instance().handle(e)) {}   // reflect2: the CAR LOOK panel
            else if (npad.enabled() && !pc_page.active() && TuneConsole::instance().handle(e)) {}   // tune4: F9, the overlay's keys
            else if (npad.enabled() && !pc_page.active() && e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat &&
                     !npad.typing(std::uint16_t(e.key.scancode), e.key.mod) &&
                     (npad.port_mask(std::uint16_t(e.key.scancode), e.key.mod) >> int(b3native::input::PortAction::TuneOverlay) & 1)) {
                // the overlay key with no overlay in this run: say why instead of nothing (the console is installed at the start)
                if (pc_page.settings().developer_mods != 0)
                    notice.show({"THE TUNING OVERLAY STARTS WITH THE GAME", "START THE GAME AGAIN TO USE IT"}, 5.0f);
                else
                    notice.show({"THE TUNING OVERLAY NEEDS DEVELOPER MODS", "SETTINGS / INTERFACE / DEVELOPER - THEN START AGAIN"}, 6.0f);
                std::printf("[b3tune] overlay key: no overlay in this run (DEVELOPER MODS %s at the start)\n",
                            pc_page.settings().developer_mods != 0 ? "turned on since" : "off");
                std::fflush(stdout);
            }
            else if (npad.handle(e)) {}   // play1 (off without --native-pad)
            else if (e.type == SDL_EVENT_KEY_DOWN) {
                const SDL_Keycode k = e.key.key;
                if (k == SDLK_ESCAPE) running = false;
                else if (k == SDLK_RETURN && (e.key.mod & SDL_KMOD_ALT))   // Alt + Enter: always fullscreen (the FULLSCREEN key: above)
                    SDL_SetWindowFullscreen(win, !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN));
                else if (k == SDLK_I) interpolate = !interpolate;
                else if (k == SDLK_V) game_cull = !game_cull;
                else if (k == SDLK_G) fog = !fog;
                else if (k == SDLK_F) ls.view.show_effects = !ls.view.show_effects;
                else if (k == SDLK_L) ls.view.show_coronas = !ls.view.show_coronas;
                else if (k == SDLK_O) ls.view.show_particles = !ls.view.show_particles;
                else if (k == SDLK_X) ls.view.show_sun = !ls.view.show_sun;
                else if (k == SDLK_B) ls.view.sun_occlusion = !ls.view.sun_occlusion;
                else if (k == SDLK_N) ls.view.show_blur = !ls.view.show_blur;
                else if (k == SDLK_T) ls.view.show_bloom = !ls.view.show_bloom;
                else if (k == SDLK_Z) { ls.view.post_game = !ls.view.post_game; ls.view.bloom_last = -1; }
                else if (k == SDLK_H) specular = !specular;
                else if (k == SDLK_U) ls.view.show_hud = !ls.view.show_hud;
                else if (k == SDLK_Y) ls.view.hud_wide = !ls.view.hud_wide;
                else if (k == SDLK_J) ls.view.hud_sharp = !ls.view.hud_sharp;
                else if (k == SDLK_K) ls.view.hud_reproject = !ls.view.hud_reproject;
                else if (k == SDLK_M) ls.view.show_movies = !ls.view.show_movies;   // menu1: movie pictures / placeholder
                else if (k == SDLK_R) ls.view.show_room = !ls.view.show_room;      // fe2: the showroom / the car on black
                else if (k == SDLK_LEFTBRACKET) delay = std::max(1.0, delay - 0.5);   // (latency smooth; low: its fallback)
                else if (k == SDLK_RIGHTBRACKET) delay = std::min(30.0, delay + 0.5);
            }
        }
        if (const std::uint64_t d = b3live::now_ns() - events_ns; d > 100000000ull)   // stall1 (above)
            std::printf("[b3live] stall: the window's events took %.0f ms (%d events)\n", double(d) / 1e6, events_n);
        eventstall::frame_end(100.0);   // stall2: the slow steps (after the stall line)
        npad.poll_gamepads();   // play1 (off without --native-pad)
        if (const std::uint64_t pe = npad.take_port_pad()) {   // rebind2: the shortcuts' gamepad bindings
            using b3native::input::PortAction;
            if (pe >> int(PortAction::Screenshot) & 1) shot_pending = true;
            if (pe >> int(PortAction::BugReport) & 1) report_pending = true;
            if (pe >> int(PortAction::Fullscreen) & 1) SDL_SetWindowFullscreen(win, !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN));
            if (pe >> int(PortAction::HdTextures) & 1) notice.show(hd_key(*dev, pc_page.settings(), pc_page.ui_language(), "gamepad", game_face(ls)), 1.5f, game_face(ls));   // hdkey
        }
        for (const std::uint32_t p : npad.take_hd_presses())   // hdkey: a script's key (native_play --keys)
            notice.show(hd_key(*dev, pc_page.settings(), pc_page.ui_language(), "script, poll " + std::to_string(p), game_face(ls)), 1.5f, game_face(ls));
        // mac5 (remaster-features §3): the prompts follow the device in use (or BUTTON PROMPTS' choice)
        ls.view.prompt_device = prompt_resolve(prompts_setting, npad.device());
        ls.view.prompt_keys = npad.prompt_keys(ls.view.prompt_device);   // the keyboard's caps; remap1: a pad's moved buttons
        pc_page.set_prompts(ls.view.prompt_device, ls.view.prompt_keys);
        {   // hdr (GitHub #44): the window's HDR, for DISPLAY > HDR (its reason, what is in use, the Auto values)
            const b3gfx::Device::HdrState hs = dev->hdr_state();
            const float paper = b3gfx::hdr::paper_nits(0, hs.window_white);   // (Auto's: the rows' "Auto (... nits)")
            pc_page.set_hdr_state(hs.system_on ? 1 : 0, hs.output, int(paper + 0.5f),
                                  int(b3gfx::hdr::peak_nits(0, paper, hs.window_headroom) + 0.5f));
        }
        if (loop_stage == 0) sl.enter("first feed drain");
        {   // feedbudget (live.h): at most feed_budget_ns of decoding a frame (the rest next frame, in order)
            B3PERF_SCOPE(kFeedDrain);
            LiveFeed::Budget fb;
            if (feed_budget_ns) fb.until_ns = b3live::now_ns() + feed_budget_ns;
            ls.feed.drain(fb);
        }
        lat_log.drained(ls.feed, b3live::now_ns());   // lat1
        // the title's Start glyph needs the game's font records (b4e95443 set them only in the offscreen loop above, so
        // a window kept the plain text; seen 2026-11-10)
        if (!ls.feed.empty()) ls.view.hud_fonts = ls.feed.at(ls.feed.last()).host_fonts;
        if (!ls.feed.empty()) {   // settings1: a new HSET record applies at once (the latest tick's: settings are not timed)
            const auto& hs = ls.feed.at(ls.feed.last()).host_settings;
            if (hs && hs->serial != settings_serial) {
                settings_serial = hs->serial;
                std::vector<std::string> warn;
                const b3settings::Settings s = b3settings::from_ini(hs->text, &warn);
                apply_settings(s);
                std::printf("[b3settings] record %u: preset %s, fov %d, msaa %d (now %d)%s\n", hs->serial,
                            b3settings::preset_name(b3settings::matching_preset(s)), s.fov, s.msaa, dev->msaa(), warn.empty() ? "" : " (warnings)");
                std::fflush(stdout);
            }
        }
        if (o.native_pad) {   // mac5: the PC SETTINGS page, on the window's pad (the game sees neutral meanwhile)
            const std::uint64_t t = b3live::now_ns();
            const float dt = pc_page_ns ? float(double(t - pc_page_ns) * 1e-9) : 1.0f / 60.0f;
            pc_page_ns = t;
            const MenuMouse::PagePointer mp = MenuMouse::instance().page_pointer();   // mac5: the pointer on the page
            pc_page.set_context(!ls.feed.empty() && race_tick(ls.feed.at(ls.feed.last())), o.replay_playback);   // nextstart
            if (pc_page.frame(npad.last(), dt, o.settings_path, &mp, float(w) / float(h > 0 ? h : 1))) {
                apply_settings(pc_page.settings());
                npad.set_trigger_path(pc_page.settings().rumble_triggers);   // issue #16: TRIGGER RUMBLE at once (Windows)
            }
            // tune4: F9 while DEVELOPER MODS is on; never while online or in a two-player session (closed if it is up):
            // the game's values are the other players' too
            TuneConsole::instance().set_enabled(pc_page.settings().developer_mods != 0);
            TuneConsole::instance().set_locked(!ls.feed.empty() && (ls.feed.at(ls.feed.last()).friend_dots.online || ls.feed.at(ls.feed.last()).friend_dots.shared));
            if (!pc_page.active()) TuneConsole::instance().pad(npad.last());
            CarLookPanel::instance().set_enabled(pc_page.settings().developer_mods != 0);   // reflect2
            if (!pc_page.active()) CarLookPanel::instance().pad(npad.last());
        }
        if (loop_stage == 0) sl.enter("first scene update");
        { B3PERF_SCOPE(kSceneUpdate); ls.update(*dev); }
        scene_epoch().fetch_add(1, std::memory_order_release);   // loadlag1: a pass with the feed drained (fastforward.h)
        ls.probe_traffic();   // traffic-popin (B3_TRAFFIC_PROBE=1)
        ls.ghosts();   // ghost1
        ls.chase_trace();   // camfixes (B3_CHASE_TRACE=1)
        ls.speedrun_ticks(PcPage::instance().settings().speedrun_timer);   // speedrun1
        if (npad.enabled()) {   // pad1: ADAPTIVE TRIGGERS' view of the game (the newest tick; read only; used only when on)
            b3native::pad::TriggerGame tg[2];
            if (!ls.feed.empty() && !close_deadline && !pc_page.active() && !photo.active()) {
                const Tick& t = ls.feed.at(ls.feed.last());
                const bool race = race_tick(t);
                const auto of = [race](const RadialBlurIn& b, bool view) {
                    b3native::pad::TriggerGame g;
                    g.active = race && view;
                    g.boost = b.valid && b.on ? std::clamp(b.amount, 0.0f, 1.0f) : 0.0f;
                    g.crashed = b.valid && b.crashed;
                    return g;
                };
                tg[0] = of(t.blur, true);
                tg[1] = of(t.view2.blur, t.split);   // player 2: the 2-player split screen's second view
            }
            npad.set_trigger_game(0, tg[0]);
            npad.set_trigger_game(1, tg[1]);
        }
        if (loop_stage == 0) sl.enter("first frame draw");
        const std::uint64_t now = b3live::now_ns();
        b3perf::Scope drawlist_scope(b3perf::kDrawList);   // perf3: to the draw_frame call below
        // gameplay mods (tools/native/mods_apart.h): once per start, from the first race kept apart for them (its loading page)
        if (!mods_line_until && !ls.feed.empty() && (ls.feed.at(ls.feed.last()).race_time.options & kGameplayModsBit)) {
            mods_line_until = now + std::uint64_t(kModsLineSeconds * 1e9f);
            std::printf("[b3live] gameplay mods: the line shown (once this start)\n");
        }
        if (ls.feed.state() == LiveFeed::State::kEnded) {
            // nofallback1: a game that stopped on a missing function keeps its window (the message, F10) until it is closed
            const std::string stopped = npad.enabled() ? game_stopped() : std::string();
            if (!ended_at) {
                ended_at = now;
                // rainfe: the session's end: the sound's silence from here (the window's last 3 s) is on purpose, not the
                // game late (the output queue's count)
                if (o.native_audio) NativeAudio::instance().set_quiet(true);
                if (!stopped.empty()) std::printf("[b3live] the game stopped (%s): the window stays until it is closed\n", stopped.c_str());
            }
            else if ((now - ended_at > 3000000000ull && stopped.empty()) || close_deadline) running = false;   // the session closed: the viewer follows
            if (!stopped.empty() && !close_deadline && !notice.visible() && !report_job.valid()) {
                std::string fn = stopped;
                for (char& ch : fn) ch = char(std::toupper(static_cast<unsigned char>(ch)));
                if (fn.size() > 56) fn = fn.substr(0, 53) + "...";
                // (photolang: the language and font settled at the frame's top)
                notice.show({notice_line("THE GAME STOPPED", note_lang, note_face), notice_line("THIS BUILD HAS NO NATIVE CODE FOR", note_lang, note_face), fn,
                             notice_line("THIS IS A BUG IN THE PORT", note_lang, note_face),
                             notice_line("{}: MAKE A BUG REPORT", {npad.port_key_text(b3native::input::PortAction::BugReport)}, note_lang, note_face),
                             notice_line("THEN CLOSE THE WINDOW", note_lang, note_face)},
                            1.0e6f, note_face);
                notice_ns = 0;
            }
        }
        if (close_deadline && now > close_deadline) {
            std::printf("[b3input] the game has not ended 15 s after the window closed; the window goes\n");
            running = false;
        }
        if (close_deadline) { SDL_Delay(5); continue; }   // hidden: only the feed until the session ends
        b3gfx::FrameParams fp;
        items.clear();
        Frame f;
        bool drawn = false, photo_drawn = false;
        const bool photo_on = npad.enabled() && photo.active();
        if (photo_on != photo_was) {   // photo mode: the mouse looks around (relative mode) while it is on
            SDL_SetWindowRelativeMouseMode(win, photo_on);
            photo_was = photo_on;
        }
        const float photo_dt = photo_ns ? float(double(now - photo_ns) * 1e-9) : 0.0f;
        photo_ns = now;
        if (ls.ready()) {
            // onlinelag: online play (the newest tick's HFD1 bit): the margin may take on up to 3 VBlanks of hand-over lag
            if (!ls.feed.empty()) {
                const double cap = ls.feed.at(ls.feed.last()).friend_dots.online ? 3.0 : 1.0;
                static std::uint64_t margin_said = 0;   // onlinelag: the margin in use, every 10 s while online
                if (cap > 1 && now - margin_said > 10000000000ull) {
                    margin_said = now;
                    std::printf("[b3live] online: display margin %.1f ms, ticks late past it %llu of %llu\n", clock.margin_ms,
                                static_cast<unsigned long long>(clock.late_past_margin), static_cast<unsigned long long>(clock.handed));
                    std::fflush(stdout);
                }
                if (cap != clock.lag_cap) {
                    clock.lag_cap = cap;
                    std::printf("[b3live] display clock: the margin takes on up to %.0f VBlank%s of hand-over lag (%s)\n", cap, cap > 1 ? "s" : "",
                                cap > 1 ? "online play" : "as always");
                    std::fflush(stdout);
                }
            }
            const double x = display_x(clock, ls.feed, o, delay, now);
            {
                b3perf::Scope interp_scope(b3perf::kDlInterp);
                const double xs = ls.seam_time(x);   // seamless
                drawn = ls.frame(xs, interpolate && lat_mode != Latency::kNewest, f);
                if (drawn) blend.apply(ls, xs, interpolate && lat_mode != Latency::kNewest, f, now);   // perf1
                if (drawn) rcar.apply(ls, xs, f);   // remotecar (step 5)
                if (drawn) ls.view.seam_done();   // seamless: the race has taken over (seam_swing; a Crash event's own intro)
            }
            // stutter: the shown game time against the wall clock (race frames; a fast load's frames start it afresh), and
            // each new tick's latch stamp interval. motionend: not once the session has ended (the window shows its last
            // tick for 3 s before it closes: a run that ends in a race, as the test runner's at its VBlank limit, counted
            // those as held frames)
            if (drawn && !clock.ff_hold && ls.feed.state() != LiveFeed::State::kEnded) mstats.frame(now, x, clock.rate);
            else mstats.reset_run();
            if (!ls.feed.empty()) mstats.ticks(ls.feed);
            Camera pcam;
            dev->set_inset(nullptr);   // incar2: the mirror only when this frame sets it up
            if (photo_on && drawn) photo.set_mirror(f.mirror);   // gameopts (MIRROR MODE): its horizontal input reversed
            if (photo_on && drawn && !f.split && f.cam.valid) photo.advance(photo_dt, f.cam);
            if (photo_on && drawn && !f.split && photo.camera(f.cam, pcam)) {   // photo mode: the scene from the free camera
                ls.photo_frame(*dev, f, pcam, float(w) / float(h > 0 ? h : 1), fog, specular, fp, items);
                photo.dof(pcam, ls.player_car(f), fp.view_proj, fp.dof);   // photo2: the depth of field (off unless turned on)
                photo.motion(pcam, f.vehicles, fp.motion);   // photoblur: the motion blur (off unless turned on)
                photo_drawn = true;
            } else if (drawn && f.split) {   // gsoff1 (§29): the 2-player split screen, two views
                const float a = float(w) / float(h > 0 ? h : 1);
                ls.view.split_frame(*dev, f, ls.feed.models().heads, ls.feed.models().hud.textures, game_cull, fog, specular, w, h, 2.0f * a, a,
                                    views, sfp, items);
            } else if (drawn) {
                const std::uint64_t tp0 = b3live::now_ns();
                ls.params(f, float(w) / float(h > 0 ? h : 1), fog, specular, fp);
                const std::uint64_t tp1 = b3live::now_ns();
                ls.view.render_aspect = float(w) / float(h > 0 ? h : 1);
                {
                    b3perf::Scope world_scope(b3perf::kDlWorld);
                    // nightperf (diagnostics): B3_VIEW_PROF=1, draw_list's stages timed on every race frame (View::prof_ns),
                    // their p50 / p99 printed with the window's race frames
                    static const bool vprof = [] { const char* e = std::getenv("B3_VIEW_PROF"); return e && *e == '1'; }();
                    if (vprof) {
                        ls.view.prof_on = true;
                        ls.view.prof_ns.fill(0);
                    }
                    ls.view.draw_list(*dev, f, ls.feed.models().heads, game_cull, fp.eye, items);
                    if (vprof) {
                        ls.view.prof_on = false;
                        for (std::size_t k = 0; k < ls.view.prof_ns.size(); ++k)
                            if (view_prof_ms[k].size() < 200000) view_prof_ms[k].push_back(float(double(ls.view.prof_ns[k]) * 1e-6));
                        if (view_prof_ms[7].size() < 200000) view_prof_ms[7].push_back(float(double(tp1 - tp0) * 1e-6));   // (the frame's params)
                    }
                    if (!PhotoMode::instance().game_paused() && ls.view.mirror_frame(*dev, f, ls.feed.models().heads, fog, specular, w, h, items, double(b3live::now_ns()) / 1e9))   // incar2
                        dev->set_inset(&ls.view.mirror_pass());
                }
                HudProjection hp;
                std::memcpy(hp.view_proj, fp.view_proj, sizeof hp.view_proj);
                hp.vehicles = &f.vehicles;
                b3perf::Scope hud_scope(b3perf::kDlHud);
                driver_labels_list(ls, driver_labels, *dev, f, fp.view_proj, float(w) / float(h > 0 ? h : 1), items, h, w);   // options3
                ls.view.hud_carousel = f.carousel; ls.view.hud_tick = f.tick;   // paint3
                ls.view.hud_list(*dev, f.hud, ls.feed.models().hud.textures, float(w) / float(h > 0 ? h : 1), items, h, w, &hp);
                hud_scope.end();
            }
        }
        if (npad.enabled()) photo.set_scene(drawn && !f.split && f.cam.valid && !pc_page.active());   // photo mode: a race picture
        GarageCam::instance().set_blocked(pc_page.active() || photo.active());   // garagecam1: the stick is the page's / photo mode's then
        OrbitCam::instance().set_blocked(pc_page.active() || photo.active());    // orbitcam1
        bool frontend = false;
        if (!drawn && ls.feed.state() == LiveFeed::State::kSynced && !ls.feed.empty()) {
            // menu1 (§22): front end, loading screens, results after the race view: the 2D of the tick the display
            // clock is at (the same delay as a race)
            double x = display_x(clock, ls.feed, o, delay, now);
            if (const long hold = ls.hold_before_race(); hold >= 0) x = std::min(x, double(hold));   // loadlag1
            frontend = ls.frontend_frame(x, f);
            ls.view.seam_clock = double(now) / 1e9;   // seamless: the transition's camera on wall time
            if (frontend) ls.view.frontend_frame(*dev, f, ls.feed.models().heads, ls.feed.models().hud.textures, float(w) / float(h > 0 ? h : 1), w, h, fp, items);
        }
        {   // seamless: each transition frame's picture kept; the race's first frames after it crossfade from it
            static double seam_fade_s = 0.2;
            static bool seam_was = false;
            static std::uint64_t seam_fade_t0 = 0;
            if (frontend && ls.view.seam_holding()) {   // (the room gone with the race's route: the kept picture, whole)
                dev->set_fade(false, 1.0f);
                seam_was = true;
                seam_fade_t0 = 0;
            } else if (frontend && ls.view.seam_active()) {
                dev->set_fade(true, 0.0f);
                seam_was = true;
                seam_fade_t0 = 0;
            } else if (seam_was && drawn && !f.split) {
                if (!seam_fade_t0) {
                    seam_fade_t0 = now;
                    // (short from the same camera: only the race's cars and traffic come in; longer to a Crash event's intro, another place)
                    seam_fade_s = !ls.seam_following ? 0.5 : ls.seam_.still ? 0.4 : 0.2;   // (standing: the road under the car moves over)
                    const b3port::ProcessMemory pm = b3port::process_memory();
                    std::printf("[b3live] seamless: the race shown %.0f ms after Select, crossfading from the track room's last picture "
                                "(process %.0f MB, private %.0f MB)\n", (double(now) / 1e9 - ls.view.seam_started()) * 1000.0,
                                pm.resident_mb, pm.private_mb);
                    std::fflush(stdout);
                }
                const double k = 1.0 - double(now - seam_fade_t0) / 1e9 / seam_fade_s;
                if (k <= 0.0) { seam_was = false; dev->set_fade(false, 0.0f); }
                else dev->set_fade(false, float(k * k * (3.0 - 2.0 * k)));
            } else if (seam_was && frontend) {   // (another front-end page: Back, or a non-seamless load)
                seam_was = false;
                dev->set_fade(false, 0.0f);
            }
        }
        if (o.native_pad) {   // mac5 (menumouse.h): the mouse against the frame on screen; the cursor; typed text
            MenuMouse& mm = MenuMouse::instance();
            const double now_s = double(SDL_GetTicks()) / 1000.0;
            if (mm.pending()) {
                MenuTargets mt;
                if ((drawn || frontend) && f.hud && ls.view.hud_pieces_frame == f.hud && !ls.feed.empty()) {
                    const auto& rec = ls.feed.at(std::min<std::size_t>(f.tick, ls.feed.last())).menu;
                    mt = menu_targets_of(*f.hud, ls.view.hud_draw_pieces, rec.get(), ls.feed.models().hud.textures);
                    mt.car = frontend && f.fe_car != 0 && GarageCam::instance().enabled();   // garagecam1: a drag turns the view
                }
                {   // the online ROOM's overlay over the game's page: its own key strip takes the mouse, nothing reaches the page
                    bool shown = false;
                    std::vector<OverlayKey> ok = pc_page.overlay_keys(&shown);
                    if (shown) mt = overlay_targets(ok);
                }
                mm.frame(mt, pc_page.active(), now_s);
            }
            const bool cursor = !photo_on && mm.cursor_wanted(now_s);   // (photo mode: none, the mouse looks)
            if (cursor != cursor_shown) {
                if (cursor) SDL_ShowCursor();
                else SDL_HideCursor();
                cursor_shown = cursor;
            }
            npad.sync_text_input(win);
        }
        race_log.frame(ls, drawn, drawn ? ls.feed.at(f.tick).poll : 0u);   // gsoff1
        if (!drawn && !frontend) {   // no feed yet, or no 2D: an empty frame
            b3gfx::mat4_identity(fp.view_proj);
            fp.clear[0] = fp.clear[1] = fp.clear[2] = 0.02f;
        }
        if (fps_view != fps_logged) {
            std::printf("[b3live] FPS counter %s\n", fps_view == FpsView::kOff ? "off" : fps_view == FpsView::kMinimal ? "minimal" : fps_view == FpsView::kStandard ? "standard" : "detailed");
            std::fflush(stdout);
            fps_logged = fps_view;
        }
        const bool fps_on = fps_view != FpsView::kOff;
        if (fps_on) {   // lat1: the latency line; the render size and MSAA; the limit is the graph's target
            fps_info.latency_ms = lat_ema >= 0 ? float(lat_ema) : -1.0f;
            fps_info.width = w;
            fps_info.height = h;
            fps_info.msaa = dev->msaa();
            fps_info.target_fps = max_fps > 0 ? float(max_fps) : 60.0f;
        }
        // sdk2b: the code mods' 2D of the tick on screen, after the game's HUD, under the page (not in photo mode)
        if (!photo_drawn && !ls.feed.empty()) {
            const std::size_t ti = drawn || frontend ? std::min<std::size_t>(f.tick, ls.feed.last()) : ls.feed.last();
            if (const auto& mo = ls.feed.at(ti).mod_overlay) ModOverlay::instance().draw_list(*dev, w, h, *mo, items);
        }
        if (pc_page.drawn() && !ls.feed.empty()) {   // mac5: the page over everything (the 640 x 448 box, as the 2D); the ROOM's overlay
            ls.view.host_ui_hud_textures = &ls.feed.models().hud.textures;
            pc_page.set_output(h, float(w) / float(h > 0 ? h : 1));   // glyphs: the icons at their size on screen
            pc_page.set_view(float(w) / float(h > 0 ? h : 1), ls.view.hud_wide, ls.view.hud_trax.shown, ls.view.hud_trax.x0, ls.view.hud_trax.y0, ls.view.hud_trax.x1, ls.view.hud_trax.y1, ls.view.hud_trax.text);
            ls.view.host_ui_list(*dev, pc_page.ui(ls.feed.at(ls.feed.last()).host_fonts, ls.feed.models().hud.textures),
                                 float(w) / float(h > 0 ? h : 1), items, h, w);
        }
        // todrace (racetime.h): the track page's DAY / NIGHT label of the tick on screen
        if (!pc_page.active() && !photo_drawn && !ls.feed.empty()) {
            const std::size_t ti = drawn || frontend ? std::min<std::size_t>(f.tick, ls.feed.last()) : ls.feed.last();
            if (const HostAchievement& ac = ls.feed.at(ti).achievement; ac.opacity) {   // records5: the achievement popup
                ls.view.host_ui_hud_textures = &ls.feed.models().hud.textures;
                ls.view.host_ui_list(*dev, achievement_ui(ach_label, ls, pc_page, ac), float(w) / float(h > 0 ? h : 1), items, h, w);
            }
            if (const HostRecordsBoard& rb = ls.feed.at(ti).records_board; rb.opacity) {   // records3: the RECORDS page's board
                ls.view.host_ui_hud_textures = &ls.feed.models().hud.textures;
                ls.view.host_ui_list(*dev, records_board_ui(records_label, ls, pc_page, rb), float(w) / float(h > 0 ? h : 1), items, h, w);
                ls.view.host_ui_list(*dev, boards_prompt_ui(boards_prompt, ls, pc_page, rb), float(w) / float(h > 0 ? h : 1), items, h, w);
            }
            if (const HostRaceTime& rt = ls.feed.at(ti).race_time; rt.label_opacity) {
                ls.view.host_ui_hud_textures = &ls.feed.models().hud.textures;
                ls.view.host_ui_list(*dev, race_time_ui(race_label, ls, pc_page, rt), float(w) / float(h > 0 ? h : 1), items, h, w);
            }
        }
        // gameplay mods: the line, in its time (b3live::now_ns: the frame's)
        if (mods_line_until && b3live::now_ns() < mods_line_until && !pc_page.active() && !photo_drawn && !ls.feed.empty()) {
            ls.view.host_ui_hud_textures = &ls.feed.models().hud.textures;
            ls.view.host_ui_list(*dev, mods_line.ui(ls.feed.at(ls.feed.last()).host_fonts, ls.feed.models().hud.textures, pc_page.ui_language()),
                                 float(w) / float(h > 0 ? h : 1), items, h, w);
        }
        // replayview (racetime.h): the REPLAY prompt on a results page of the tick on screen
        if (!pc_page.active() && !photo_drawn && !ls.feed.empty()) {
            const std::size_t ti = drawn || frontend ? std::min<std::size_t>(f.tick, ls.feed.last()) : ls.feed.last();
            if (ls.feed.at(ti).replay == 1) {
                ls.view.host_ui_hud_textures = &ls.feed.models().hud.textures;
                ls.view.host_ui_list(*dev, replay_prompt_ui(replay_prompt, ls, pc_page, true), float(w) / float(h > 0 ? h : 1), items, h, w);
            }
        }
        // online3: FRIENDS' status dots of the tick on screen
        if (!pc_page.active() && !photo_drawn && !ls.feed.empty()) {
            const std::size_t ti = drawn || frontend ? std::min<std::size_t>(f.tick, ls.feed.last()) : ls.feed.last();
            if (ls.feed.at(ti).friend_dots.rows) ls.view.host_ui_list(*dev, friend_dots_ui(ls.feed.at(ti).friend_dots), float(w) / float(h > 0 ? h : 1), items, h, w);
            if (ls.feed.at(ti).friend_dots.start) {   // online: the waiting room's host Start prompt
                ls.view.host_ui_hud_textures = &ls.feed.models().hud.textures;
                ls.view.host_ui_list(*dev, start_prompt_ui(start_prompt, ls, pc_page), float(w) / float(h > 0 ? h : 1), items, h, w);
            }
        }
        // paintsel (paintsel.h): the PAINT prompt on SELECT CAR of the tick on screen
        if (!pc_page.active() && !photo_drawn && !ls.feed.empty()) {
            const std::size_t ti = drawn || frontend ? std::min<std::size_t>(f.tick, ls.feed.last()) : ls.feed.last();
            if (const HostPaintSel& ps = ls.feed.at(ti).paint_sel; ps.opacity) {
                ls.view.host_ui_hud_textures = &ls.feed.models().hud.textures;
                ls.view.host_ui_list(*dev, paint_sel_ui(paint_prompt, ls, pc_page, ps), float(w) / float(h > 0 ? h : 1), items, h, w);
            }
        }
        // elim1 (racetime.h): TIMED ELIMINATION's countdown of the tick on screen
        if (!pc_page.active() && !photo_drawn && !ls.feed.empty()) {
            const std::size_t ti = drawn || frontend ? std::min<std::size_t>(f.tick, ls.feed.last()) : ls.feed.last();
            if (const int sec = ls.feed.at(ti).elim_timer.seconds; sec >= 0) {
                ls.view.host_ui_hud_textures = &ls.feed.models().hud.textures;
                ls.view.host_ui_list(*dev, elim_countdown.ui(ls.feed.at(ls.feed.last()).host_fonts, ls.feed.models().hud.textures,
                                                             ls.feed.at(ti).elim_timer, pc_page.ui_language()),
                                     float(w) / float(h > 0 ? h : 1), items, h, w);
            }
        }
        // gearbox (racetime.h): the manual gearbox's gear of the tick on screen
        if (!pc_page.active() && !photo_drawn && !ls.feed.empty()) {
            const std::size_t ti = drawn || frontend ? std::min<std::size_t>(f.tick, ls.feed.last()) : ls.feed.last();
            if (const HostGear& gt = ls.feed.at(ti).gear; gt.gear >= -1) {
                ls.view.host_ui_hud_textures = &ls.feed.models().hud.textures;
                ls.view.host_ui_list(*dev, gear_indicator.ui(ls.feed.at(ls.feed.last()).host_fonts, ls.feed.models().hud.textures, gt,
                                                             pc_page.ui_language()),
                                     float(w) / float(h > 0 ? h : 1), items, h, w);
            }
        }
        // mac5: the video skip hint of the tick on screen (its opacity from the game), with the device in use
        if (skip_hint_setting && !pc_page.active() && !photo_drawn && !ls.feed.empty()) {
            const std::size_t ti = drawn || frontend ? std::min<std::size_t>(f.tick, ls.feed.last()) : ls.feed.last();
            if (const std::uint8_t op = ls.feed.at(ti).skip_hint) skip_hint.draw_list(*dev, w, h, float(op) / 255.0f, ls.view.prompt_device, items, note_lang, note_face, ls.view.prompt_keys);   // readfix N19: the bindings
        }
        // speedrun1: the speedrun timer of the race tick on screen (not over the page, photo mode or split screen)
        if (drawn && !f.split && !photo_drawn && !pc_page.active() && !ls.feed.empty()) {
            const std::vector<speedrun::Row> rows = ls.speedrun_rows(pc_page.settings().speedrun_timer, std::min<std::size_t>(f.tick, ls.feed.last()));
            speedrun_panel.draw_list(*dev, w, h, rows, items, note_lang, note_face);   // photolang
        }
        auto banners = [&] {
            if (const std::uint32_t rs = ReplayCams::instance().label_serial(); rs != replay_bubble_serial) {   // replaycams
                replay_bubble_serial = rs;
                if (const std::string l = ReplayCams::instance().label(); !l.empty()) replay_bubble.show_bubble({l}, Notice::Tone::kNeutral, 3.0f);
            }
            if (replay_bubble.visible() && !PhotoMode::instance().active()) {
                const float rdt = replay_bubble_ns ? float(double(now - replay_bubble_ns) * 1e-9) : 0.0f;
                replay_bubble_ns = now;
                replay_bubble.draw_list(*dev, w, h, rdt, items);
            } else replay_bubble_ns = 0;
            if (notice.visible()) {   // mac5: safe mode's banner
                const float ndt = notice_ns ? float(double(now - notice_ns) * 1e-9) : 0.0f;
                notice_ns = now;
                notice.draw_list(*dev, w, h, ndt, items);
            }
            if (save_bubble.visible()) {   // saveflow: the save notices' bubble
                const float bdt = save_bubble_ns ? float(double(now - save_bubble_ns) * 1e-9) : 0.0f;
                save_bubble_ns = now;
                save_bubble.draw_list(*dev, w, h, bdt, items);
            } else if (!ls.feed.empty()) {   // online waits: the corner indicator while the newest tick says so (the save's first)
                const std::string& wt = ls.feed.at(ls.feed.last()).online_wait;
                if (wt.empty()) wait_bubble.hide();
                else if (wait_bubble.lines().empty() || wait_bubble.lines()[0] != wt) wait_bubble.show_bubble({wt}, Notice::Tone::kNeutral, 1.0e6f);
                if (wait_bubble.visible()) wait_bubble.draw_list(*dev, w, h, 0.0f, items);
            }
            if (!pc_page.active()) TuneConsole::instance().draw_list(*dev, w, h, items);   // tune4: the F9 overlay
            if (!pc_page.active()) CarLookPanel::instance().draw_list(*dev, w, h, items);   // reflect2
        };
        if (!photo_drawn) banners();   // (photo mode: after the F12 shot below, which takes the scene alone)
        if (!drawn) { B3PERF_SCOPE(kLimiter); SDL_Delay(frontend ? 1 : 5); }
        if (report_after >= 0 && double(b3live::now_ns() - report_t0) * 1e-9 >= report_after) {
            report_after = -1;
            report_pending = true;
        }
        if (report_pending) {   // test builds: F10
            report_pending = false;
            if (!report_job.valid()) {
                b3port::BugReportInput in;
                in.pref = b3io::user_dir();   // portable mode: b3port/user_dir.h
                const char* desk = SDL_GetUserFolder(SDL_FOLDER_DESKTOP);
                const char* docs = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
                in.out_dir = b3port::report_folder({desk ? std::filesystem::path(desk) : std::filesystem::path(),
                                                    docs ? std::filesystem::path(docs) : std::filesystem::path(), in.pref});
                in.system_info = b3port::system_info(gpu_desc, false);
                in.origin = "the game (F10)";
                std::printf("[b3live] F10: a bug report into %s\n", in.out_dir.string().c_str());
                std::fflush(stdout);
                report_job = b3port::async_or_deferred([in] { return b3port::make_bug_report(in); });   // (spawnsafe)
                notice.show({notice_line("MAKING A BUG REPORT", note_lang, note_face)}, 5.0f, note_face);
                notice_ns = 0;
            }
        }
        if (report_job.valid() && b3port::future_done(report_job)) {
            const b3port::BugReportResult r = report_job.get();
            const std::string where = r.zip.parent_path().filename().string();
            std::printf("[b3live] bug report %s %s\n", r.ok ? "saved to" : "NOT written:", r.ok ? r.zip.string().c_str() : r.error.c_str());
            std::fflush(stdout);
            if (r.ok)
                notice.show({notice_line("BUG REPORT SAVED", note_lang, note_face), r.zip.filename().string(), notice_line("IN {}", {where}, note_lang, note_face),
                             notice_line("SEND IT WITH A FEW WORDS ON WHAT HAPPENED", note_lang, note_face)},
                            8.0f, note_face);
            else notice.show({notice_line("BUG REPORT FAILED", note_lang, note_face), r.error}, 8.0f, note_face);   // (the reason: the log's words)
            notice_ns = 0;
        }
        if (const std::string alert = pc_page.save_alert(); !alert.empty()) {   // fsrobust: a save that could not be written
            std::printf("[b3live] notice: %s\n", alert.c_str());
            std::fflush(stdout);
            show_save_bubble(save_bubble, alert, pc_page.ui_language(), game_face(ls));   // saveflow: a small bubble in the corner
            save_bubble_ns = 0;
        }
        // ownertests (tools/release/owner_tests, the unattended window test runner): B3_WINDOW_SHOTS=<poll>,<poll>,... takes
        // F12's shot once the shown tick reaches each poll (scripted keys never reach the window's own keys); unset: nothing
        static const std::vector<std::uint64_t> auto_shots = [] {
            std::vector<std::uint64_t> v;
            if (const char* e = std::getenv("B3_WINDOW_SHOTS"))
                for (const char* q = e; *q;) {
                    char* end = nullptr;
                    const unsigned long long x = std::strtoull(q, &end, 10);
                    if (end == q) break;
                    v.push_back(x);
                    q = *end == ',' ? end + 1 : end;
                }
            std::sort(v.begin(), v.end());
            return v;
        }();
        static std::size_t auto_shot_next = 0;
        // (seamless, a test aid: $B3_WINDOW_SHOTS_FE=1 lets them fire on front-end frames too: the transition from SELECT CAR)
        static const bool fe_shots = [] { const char* e = std::getenv("B3_WINDOW_SHOTS_FE"); return e && e[0] == '1'; }();
        if (auto_shot_next < auto_shots.size() && (drawn || (fe_shots && frontend)) && std::uint64_t(f.tick) >= auto_shots[auto_shot_next]) {
            shot_pending = true;
            while (auto_shot_next < auto_shots.size() && std::uint64_t(f.tick) >= auto_shots[auto_shot_next]) ++auto_shot_next;
            // (racetimefix: with the frame's conditions, so run-all-tests' night / rain runs can expect them)
            std::printf("[b3live] window shot at tick %llu (B3_WINDOW_SHOTS)%s%s\n", static_cast<unsigned long long>(f.tick),
                        ls.view.night_on(f) ? ", drawn at night" : "", ls.view.rain_on(f) ? ", drawn in the rain" : "");
        }
        if (shot_pending && w > 0 && h > 0) {   // mac5: F12, the frame as shown at the window's size, written on a thread
            shot_pending = false;
            std::vector<std::uint8_t> px;
            dev->screenshot_begin();   // the shot's kept bloom from the window's; its targets released after
            const bool ok = drawn && f.split ? dev->draw_views_offscreen(w, h, views, sfp, items, px) : dev->draw_offscreen(w, h, fp, items, px);
            dev->screenshot_end();
            std::string dir;
            if (const std::string pref = b3io::user_dir_slash(); !pref.empty()) dir = pref + "screenshots";   // portable mode
            if (ok && !dir.empty()) {
                std::error_code ec;
                std::filesystem::create_directories(dir, ec);
                const std::time_t t = std::time(nullptr);
                char stamp[32] = "shot";
                if (const std::tm* tm = std::localtime(&t)) std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", tm);
                std::string path = dir + "/Burnout3-" + stamp + ".png";
                const auto taken = [&](const std::string& p) {
                    return std::filesystem::exists(p, ec) || std::find(shot_names.begin(), shot_names.end(), p) != shot_names.end();
                };
                for (int n = 2; taken(path) && n < 1000; ++n) path = dir + "/Burnout3-" + stamp + "-" + std::to_string(n) + ".png";
                shot_names.push_back(path);
                if (shot_names.size() > 64) shot_names.erase(shot_names.begin());   // older ones are on disk by now
                const int sw = w, sh = h;
                auto res = std::make_shared<ShotResult>();
                res->name = std::filesystem::path(path).filename().string();
                shot_results.push_back(res);
                auto write = std::make_shared<std::function<void()>>([path, sw, sh, res, px = std::move(px)] {
                    const bool wrote = b3asset::write_png_rgba(path, sw, sh, px.data());
                    std::printf("[b3live] screenshot %s %s\n", wrote ? "saved to" : "NOT written:", path.c_str());
                    std::fflush(stdout);
                    res->state.store(wrote ? 1 : 2);
                });
                // spawnsafe: the work kept outside the thread object, so a refused thread leaves it whole to write here
                if (!b3port::try_thread(shot_writers, [write] { (*write)(); })) (*write)();
            } else {
                notice.show({notice_line("SCREENSHOT FAILED", note_lang, note_face)}, 1.5f, note_face);
                notice_ns = 0;
            }
        }
        for (auto it = shot_results.begin(); it != shot_results.end();) {   // F12's writes that finished
            const int st = (*it)->state.load();
            if (st == 0) { ++it; continue; }
            notice.show({notice_line(st == 1 ? "SCREENSHOT SAVED" : "SCREENSHOT FAILED", note_lang, note_face), (*it)->name}, 1.5f, note_face);
            notice_ns = 0;
            it = shot_results.erase(it);
        }
        if (photo_drawn) {   // photo mode: the banners and the help box over the picture, never in a screenshot
            banners();
            photo.draw_help(*dev, w, h, photo_dt, ls.view.prompt_device, ls.view.hud_size, items, pc_page.ui_language(), game_face(ls));   // photolang
        }
        if (fps_on) {   // fpsoverlay2: after the F12 shot, which never holds it; clear of a notice, in the top left while photo mode's UI is up
            FpsPanel::Rect nbox, *avoid = nullptr;
            float nb[4];
            if (notice.visible() && notice.box(w, h, nb)) { nbox = {nb[0], nb[1], nb[2], nb[3]}; avoid = &nbox; }
            else if (save_bubble.visible() && save_bubble.box(w, h, nb)) { nbox = {nb[0], nb[1], nb[2], nb[3]}; avoid = &nbox; }   // saveflow
            const bool photo_ui = photo_drawn && photo.ui() != PhotoUi::kHidden;
            fps_panel.draw_list(*dev, w, h, now, fps_view, fps_corner_in_photo(fps_corner, photo_ui), ls.view.hud_size, fps_info, avoid, drawn && !frontend && !photo_drawn && !f.split, items);
        }
        drawlist_scope.end();
        const std::uint64_t cpu_ns = b3live::now_ns();   // perf
        if (bisect.on() && !bisect.done() && drawn && !f.split && !frontend) {   // fifauto: this step's passes off
            const int s = bisect.step();
            const bool all = s == b3replay::PerfBisect::kAllOff;
            if (all || s == b3replay::PerfBisect::kSunShadows) fp.sun_shadow.on = false;
            if (all || s == b3replay::PerfBisect::kSurface) fp.surface.relief = fp.surface.sheen = fp.surface.ao = 0;
            if (all || s == b3replay::PerfBisect::kBloom) fp.bloom.on = false;
            if (all || s == b3replay::PerfBisect::kBoostBlur) fp.blur.amount = fp.dblur.amount = 0;
            if (all || s == b3replay::PerfBisect::kSunCorona) { fp.sun_sprites.clear(); fp.sun_occlusion = false; }
            if (all || s == b3replay::PerfBisect::kPostGame) fp.post_game = true;
        }
        dev->wait_last_frame();   // latefence (P1): the last frame's GPU work done before this one is recorded (no-op when off)
        const bool shown = drawn && f.split ? dev->draw_views(views, sfp, items, &w, &h)   // gsoff1 (§29): `items` holds the 2D
                                            : dev->draw_frame(fp, items, &w, &h);
        dev->set_inset(nullptr);   // incar2
        if (shown && ls.settle_held) {   // loadcache (settle_held): on the held loading screen, not the race's first frame
            ls.settle_held = false;
            const std::uint64_t t0 = b3live::now_ns();
            if (const int n = dev->settle_presents(8); n > 0) {
                ls.settle = false;
                std::printf("[b3live] after the vehicles' preload: %d present%s of the held picture for the GPU's memory work, %.1f ms\n", n,
                            n == 1 ? "" : "s", double(b3live::now_ns() - t0) / 1e6);
                b3loadtrace::mark("settle on the held picture: %d presents, %.1f ms", n, double(b3live::now_ns() - t0) / 1e6);
            }
        }
        if (shown && drawn && ls.settle) {   // introhitch: the GPU memory work done while this first frame stays up
            ls.settle = false;
            const std::uint64_t t0 = b3live::now_ns();
            if (const int n = dev->settle_presents(8); n > 0)
                std::printf("[b3live] the route's first frame: %d present%s of it again for the GPU's memory work, %.1f ms\n", n,
                            n == 1 ? "" : "s", double(b3live::now_ns() - t0) / 1e6);
        }
        if (shown) {
            window_away().store(false, std::memory_order_relaxed);   // scenewait
            if (no_frame_n > 0) std::printf("[b3live] frames shown again (after %llu not shown)\n", static_cast<unsigned long long>(no_frame_n));
            no_frame_n = 0;
            no_frame_told = false;
        } else {
            // robust2: no swapchain texture (a minimised, hidden or covered window) or a failed submit: the loop must not
            // spin flat out (the game itself runs on its own thread). Minimised / hidden / covered: paced at about 60 per
            // second. Otherwise backed off (1, 2, 4 ... 64 ms) and logged. After 10 s of it while the window is in front
            // with the focus (a Wayland window on another workspace gets no frames and no occluded flag: not counted),
            // the player is told once, with the game's own notice (never a modal box that would stop this loop; it shows
            // on the frames that do come).
            const std::uint64_t t = b3live::now_ns();
            ++no_frame_n;
            const SDL_WindowFlags wf = SDL_GetWindowFlags(win);
            const bool away = (wf & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN | SDL_WINDOW_OCCLUDED)) != 0;
            window_away().store(away, std::memory_order_relaxed);   // scenewait (fastforward.h): no extension then
            if (away || !(wf & SDL_WINDOW_INPUT_FOCUS)) no_frame_since = t;   // the 10 s count only in front, focused
            else if (no_frame_n == 1) no_frame_since = t;
            if (away) {
                SDL_Delay(16);
            } else {
                if (no_frame_n == 1 || no_frame_n % 256 == 0) {
                    std::printf("[b3live] no frame shown (%llu in a row): %s\n", static_cast<unsigned long long>(no_frame_n),
                                SDL_GetError()[0] ? SDL_GetError() : "no swapchain image");
                    std::fflush(stdout);
                }
                SDL_Delay(std::uint32_t(1) << std::min<std::uint64_t>(no_frame_n - 1, 6));
                if (!no_frame_told && t - no_frame_since > 10000000000ull) {
                    no_frame_told = true;
                    std::printf("[b3live] the graphics device has shown no frame for 10 s with the window in front: the notice is up\n");
                    std::fflush(stdout);
                    notice.show({notice_line("THE GRAPHICS DEVICE STOPPED SHOWING FRAMES", note_lang, note_face),
                                 notice_line("IF THE PICTURE STAYS BAD, RESTART THE GAME", note_lang, note_face),
                                 notice_line("PROGRESS UP TO THE LAST SAVE IS KEPT", note_lang, note_face)},
                                12.0f, note_face);   // (photolang: the language and font settled at the frame's top)
                    notice_ns = 0;
                }
            }
        }
        const std::uint64_t done_ns = b3live::now_ns();
        if (drawn || frontend) wstats.add(drawn ? 0 : 1, top_ns, loop_ns, cpu_ns, done_ns);
        fps_panel.frame(done_ns);
        if (drawn || frontend) {   // lat1: latch -> submitted frame, plus half a tick of the input's own wait for the latch
            lat_log.frame(ls.feed, f, clock, loop_ns, now, done_ns);
            const double age = clock.latch_age_ms(ls.feed, double(std::min(f.tick, ls.feed.last())) + double(f.alpha), done_ns);
            if (age >= 0 && age < 1000) lat_ema = lat_ema < 0 ? age + 8.3 : lat_ema + 0.02 * (age + 8.3 - lat_ema);
        }
        if (loop_stage == 0) { sl.enter("running"); sl.finish(); loop_stage = 1; }
        ++frames;
        if (cur_settings.battery_saver && now - battery_checked_ns >= 2000000000ull) {   // effects2: the power state changed?
            battery_checked_ns = now;
            const bool on_batt = on_battery_power();
            if (on_batt != battery_now) {   // only the battery-dependent values: the frame cap and the two particle levels
                battery_now = on_batt;
                const b3settings::Settings s = on_batt ? b3settings::on_battery(cur_settings) : cur_settings;
                for (Effects* e : {&ls.view.effects, &ls.view.view2_state.effects}) {   // split2p: player 2's view too
                    e->sparks = s.sparks;
                    e->boost_light = s.boost_light;
                    e->spark_light = s.spark_light;
                    e->popcorn = s.popcorn;
                }
                max_fps = frame_cap_in_effect(s.frame_cap) > 0 ? double(frame_cap_in_effect(s.frame_cap)) : o.max_fps;
                auto_cap = s.frame_cap == b3settings::kFrameCapAuto && frame_cap_in_effect(s.frame_cap) > 0;   // evencap
                fps_info.target_fps = max_fps > 0 ? float(max_fps) : 60.0f;
                if (on_batt) std::printf("[b3settings] on battery: BATTERY SAVER holds the frame rate to 60 and the effects to Medium at most\n");
                else std::printf("[b3settings] on mains power: the settings as chosen\n");
            }
        }
        // slowcpu (game_behind.h): while the game is behind real time, no faster than the game (else the player's limit)
        const bool behind_now = game_behind().load(std::memory_order_relaxed);
        double limit_fps = behind_limit(max_fps, behind_now);
        if (refresh_hz < 0.0f) {   // robust2: read again after a display change (the events above)
            const SDL_DisplayMode* dm = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(win));
            refresh_hz = dm && dm->refresh_rate > 0.0f ? dm->refresh_rate : 0.0f;
            // (evencap, dev only: $B3_REFRESH_HZ=<hz> stands in for the display's rate, to try the limit "as if" on any screen)
            if (const char* e = std::getenv("B3_REFRESH_HZ"); e && *e && std::atof(e) > 0) refresh_hz = float(std::atof(e));
        }
        // evencap (issue #15): a limit of our own choosing -- Auto's, or the hold's 60 -- at a divisor of the refresh, so frames
        // are paced evenly (60 on 144 Hz: 72); the player's own number stays as chosen
        const bool ours = auto_cap || (behind_now && !(max_fps > 0 && max_fps < kBehindFps));
        if (ours) limit_fps = even_cap(limit_fps, double(refresh_hz));
        if (limit_fps != limit_was) {   // (the hold's changes and a display change; logged, the first 40 and then every 100th)
            if (limit_was < 0.0)   // (the first: what the run starts with)
                std::printf("[b3live] frame limit %.1f (%s%s; display %.2f Hz)\n", limit_fps, limit_fps > 0 ? (ours ? "the port's own" : "the player's") : "none",
                            ours ? ", a divisor of the refresh" : "", double(refresh_hz));
            else if (++limit_changes <= 40 || limit_changes % 100 == 0)
                std::printf("[b3live] frame limit %.1f -> %.1f (%s%s; display %.2f Hz)\n", limit_was, limit_fps, behind_now ? "the game is behind" : "the game keeps up",
                            ours ? ", a divisor of the refresh" : "", double(refresh_hz));
            limit_was = limit_fps;
            fps_info.target_fps = limit_fps > 0 ? float(limit_fps) : 60.0f;
        }
        if (limit_fps > 0) {   // --max-fps / FRAME RATE LIMIT
            // 1.1: on a fixed schedule (each frame's deadline one period after the last one's), so the average is the
            // limit exactly; a frame that ran late starts a new schedule instead of rushing to catch up. With vsync at a
            // refresh the limit does not go above, vsync alone paces the frames: a second clock at the same rate beats
            // against the display's and drops a frame now and then (a 60 limit on a 60 Hz screen showed 55-58).
            std::uint64_t& next_ns = pace_next_ns;
            const bool vsync_paces = std::strcmp(dev->present_mode_name(), "vsync") == 0 && refresh_hz > 0.0f && limit_fps >= double(refresh_hz) - 1.0;
            const std::uint64_t period = std::uint64_t(1e9 / limit_fps), t_end = b3live::now_ns();
            if (vsync_paces) next_ns = 0;
            else {
                next_ns = next_ns == 0 || t_end > next_ns + period ? t_end + (t_end - now < period ? period - (t_end - now) : 0) : next_ns + period;
                if (next_ns > t_end) { B3PERF_SCOPE(kLimiter); SDL_DelayPrecise(next_ns - t_end); }
            }
        }
        {   // evencap (dev only): $B3_FRAME_TRACE=<file>: each frame's start-to-start time (ms), the limit and the hold
            static std::FILE* ft = [] { const char* e = std::getenv("B3_FRAME_TRACE"); return e && *e ? std::fopen(e, "w") : nullptr; }();
            static std::uint64_t last_ns = 0;
            if (ft) {
                const std::uint64_t t = b3live::now_ns();
                if (last_ns != 0) std::fprintf(ft, "%.3f %.1f %d %d\n", double(t - last_ns) * 1e-6, limit_fps, int(behind_now), int(drawn));
                last_ns = t;
            }
        }
        b3perf::frame_end(w, h);   // perf3
        {   // perf4: FRAMES IN FLIGHT Auto, from this frame's time and its GPU waits against the target (the cap, else the refresh)
            const double all_wait_ms = double(dev->take_wait_ns()) * 1e-6, acq_ms = double(dev->take_acquire_ns()) * 1e-6;
            const double gpu_ms = dev->take_gpu_ms();
            const double wait_ms = fif_all_waits ? all_wait_ms : std::max(0.0, all_wait_ms - acq_ms);   // fifauto: the GPU's
            if (drawn || frontend) wstats.add_waits(drawn ? 0 : 1, acq_ms, gpu_ms);
            if (bisect.on() && !bisect.done()) {   // fifauto: the step's frame (the race in one view), then the next step's passes
                std::string line;
                if (drawn && !f.split && !frontend) {
                    if (bisect.frame(double(b3live::now_ns() - top_ns) * 1e-6, wait_ms, acq_ms, gpu_ms, line)) {
                        std::printf("[perfbisect] %s\n", line.c_str());
                        if (bisect.done()) {
                            std::printf("[perfbisect] done (%s, MSAA %dx, present %s, %d frames in flight%s):\n", dev->driver_name(), dev->msaa(),
                                        dev->present_mode_name(), dev->frames_in_flight(), fif_auto ? " (auto)" : "");
                            for (const std::string& l : bisect.lines()) std::printf("[perfbisect]   %s\n", l.c_str());
                        }
                        std::fflush(stdout);
                    }
                } else {
                    bisect.pause();
                }
                const int s = bisect.step();   // the reflections' track pass is the view's (applied when the next frame's lists are made)
                ls.view.car_env_world = env_world_set && !(s == b3replay::PerfBisect::kEnvTrack || s == b3replay::PerfBisect::kAllOff);
                dev->set_bloom_lean(s == b3replay::PerfBisect::kBloomLean ? 1 : -1);
            }
            // startlag: a new race starts at the count the last race ran at (this run's, else the warm-up list's: the front end
            // between, light, may have gone back to 1), else it is judged quickly; the count each race frame ran at is kept
            if (fif_auto && drawn && !frontend) {
                const auto& seg = ls.feed.segment();
                if (seg.active && seg.id != fif_segment) {
                    fif_segment = seg.id;
                    const int last = fif_race > 0 ? fif_race : fif_remembered;
                    const std::uint64_t sw0 = b3live::now_ns();   // padstall: the race-start timings (the switch's cost)
                    if (last == 2 && dev->frames_in_flight() == 1 && dev->set_frames_in_flight(2)) {
                        fif.start_at(dev->frames_in_flight());
                        std::printf("[b3live] frames in flight 1 -> 2 for this race (auto: the last race ran at two; one is tried again after a stretch with room)%s\n",
                                    b3live::now_ns() - sw0 > 5000000ull ? (", the switch " + std::to_string((b3live::now_ns() - sw0) / 1000000ull) + " ms").c_str() : "");
                        std::fflush(stdout);
                    } else {
                        fif.race_start();
                    }
                }
                fif_race = dev->frames_in_flight();
            }
            if (fif_auto && (drawn || frontend) && !close_deadline) {
                float& refresh = fif_refresh;   // (read again when the window moves to another display)
                if (refresh < 0.0f) {
                    const SDL_DisplayMode* dm = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(win));
                    refresh = dm && dm->refresh_rate > 0.0f ? dm->refresh_rate : 60.0f;
                }
                const bool vsync = std::strcmp(dev->present_mode_name(), "vsync") == 0;
                const double cap_ms = max_fps > 0 ? 1000.0 / max_fps : 0.0, refresh_ms = 1000.0 / double(refresh);
                const double target_ms = vsync ? std::max(cap_ms, refresh_ms) : cap_ms > 0 ? cap_ms : refresh_ms;
                b3gfx::FramesAuto::Change c;
                if (fif.frame(double(b3live::now_ns() - top_ns) * 1e-6, wait_ms, target_ms, c)) {
                    const int was = dev->frames_in_flight();
                    const std::uint64_t sw0 = b3live::now_ns();   // padstall: the race-start timings (the switch's cost)
                    const bool ok = dev->set_frames_in_flight(c.to);
                    const std::uint64_t sw = b3live::now_ns() - sw0;
                    fif.set_current(dev->frames_in_flight());
                    std::printf("[b3live] frames in flight %d -> %d%s (auto: %.1f fps, target %.1f, GPU waits %.0f%% of the frame: %s)%s\n", was, c.to,
                                ok ? "" : " refused", c.fps, c.target_fps, 100.0 * c.wait_share, c.why,
                                sw > 5000000ull ? (", the switch " + std::to_string(sw / 1000000ull) + " ms").c_str() : "");
                    std::fflush(stdout);
                    dev->take_wait_ns();
                }
            }
        }
        if (now - title_at >= 500000000ull) {
            const double secs = double(now - title_at) * 1e-9;
            const auto& fd = ls.feed;
            const std::string route = ls.view.route.empty() ? "no route" : std::filesystem::path(ls.view.route).filename().string();
            char title[400];
            char lat[96];   // lat1: the latency mode and its input -> screen estimate (latch age at submit + half a tick)
            int n = std::snprintf(lat, sizeof lat, "latency %s", o.latency.c_str());
            if (lat_ema >= 0) n += std::snprintf(lat + n, sizeof lat - std::size_t(n), " ~%.0f ms", lat_ema);
            if (clock.sched_on) std::snprintf(lat + n, sizeof lat - std::size_t(n), " (margin %.1f ms)", clock.margin_ms);
            else if (lat_mode != Latency::kNewest) std::snprintf(lat + n, sizeof lat - std::size_t(n), " (delay %.1f ticks)", delay);
            std::snprintf(title, sizeof title, "%s%s %s - %s%s - poll %u +%.2f - %s - %s - interp %s - %.0f fps (%.2f ms) - %dx%d - %s x%d - resyncs %llu",
                          o.safe_mode ? "SAFE MODE - " : "", title_name.c_str(), o.name.c_str(), state_name(fd.state()), fd.state() == LiveFeed::State::kSynced && !drawn ? (frontend ? " (front end)" : " (no race on screen)") : "",
                          drawn || frontend ? fd.at(f.tick).poll : 0u, drawn ? double(f.alpha) : 0.0, lat, route.c_str(), interpolate ? "on" : "off",
                          frames / secs, 1000.0 * secs / frames, w, h, dev->present_mode_name(), dev->frames_in_flight(), static_cast<unsigned long long>(fd.resyncs));
            SDL_SetWindowTitle(win, title);
            frames = 0;
            title_at = now;
        }
    }
    for (std::thread& t : shot_writers) t.join();   // mac5: the screenshots still being written
    lat_log.write(o, dev->present_mode_name(), dev->frames_in_flight());
    wstats.print();   // perf
    b3perf::finish();   // perflog: the timing files written out and closed (their writer thread joined)
    if (!view_prof_ms[0].empty()) {   // nightperf: B3_VIEW_PROF
        static const char* const kStage[8] = {"static", "vehicles", "effects", "game data", "popcorn", "coronas / rain", "sparks",
                                              "the frame's params (night's lamps)"};
        std::string line;
        for (std::size_t k = 0; k < view_prof_ms.size(); ++k) {
            char b[96];
            std::snprintf(b, sizeof b, "%s%s %.3f/%.3f", k ? ", " : "", kStage[k], WindowStats::p(view_prof_ms[k], 50), WindowStats::p(view_prof_ms[k], 99));
            line += b;
        }
        std::printf("[b3live] window race frames: draw_list's stages, ms p50/p99 (%zu frames, B3_VIEW_PROF): %s\n", view_prof_ms[0].size(), line.c_str());
    }
    if (mstats.frames) { std::printf("%s\n", mstats.summary("window").c_str()); std::fflush(stdout); }   // stutter
    if (clock.handed)   // onlinelag: ticks handed over later than the display's margin (each a hold, then a step back)
        std::printf("[b3live] window ticks: %llu handed over on the schedule clock, %llu later than the margin (%.2f %%), the worst %.1f ms past it; "
                    "hand-over lag ms <4/<8/<17/<33/<50/50+: %llu/%llu/%llu/%llu/%llu/%llu\n",
                    static_cast<unsigned long long>(clock.handed), static_cast<unsigned long long>(clock.late_past_margin),
                    100.0 * double(clock.late_past_margin) / double(clock.handed), clock.late_worst_ms,
                    static_cast<unsigned long long>(clock.lag_hist[0]), static_cast<unsigned long long>(clock.lag_hist[1]),
                    static_cast<unsigned long long>(clock.lag_hist[2]), static_cast<unsigned long long>(clock.lag_hist[3]),
                    static_cast<unsigned long long>(clock.lag_hist[4]), static_cast<unsigned long long>(clock.lag_hist[5]));
    WindowStats::print_decode(ls.feed);
    eventstall::summary();   // stall2
    pc_page.flush_at_exit(o.settings_path);   // readfix: the window closed with PC SETTINGS (or the paint panel) open
    if (o.native_audio) NativeAudio::instance().close();   // play1
    npad.release_pads();   // pad1: the DualSense's triggers free, the gyro sensors off
    warm_end(*dev, warm_file, fif_auto ? fif_race : 0);   // perf4; startlag: the last race's frames in flight
    dev.reset();
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}

}  // namespace b3replay
