#include "seamstart.h"     // seamless
#include "takedowncam.h"   // takedowncam: the world grid only with TAKEDOWN CAMERA Revenge
#include "pcpage.h"   // (the redesign: the game's page content withheld under a full-frame screen)
#include "b3port/spawn.h"   // spawnsafe
#include "b3live/loadtrace.h"   // loadcache: $B3_LOAD_TRACE
#include "b3port/usable_threads.h"   // loadcache: the vehicles' decode workers
#if defined(_WIN32)
#undef near   // (windows.h's legacy macros: b3asset/enviro.h and this file have members and locals of those names)
#undef far
#endif
#include "view.h"
#include "trail_blend.h"   // issue #23: the skid marks with the interpolated cars
#include "chase_box.h"
#include "night_lights.h"
#include "rivalpaint.h"   // gh35: RIVAL PAINT   // nightlights1: the night lights, shared with the editor (b3view --lights)
#include "nativeaudio.h"   // weather: the rain's sound
#include "photomode.h"     // rainpause: the rain off under the pause menu and in photo mode
#include "carmatch.h"   // taxihead: match_car
#include "thumb_release.h"   // paint3
#include "b3port/user_dir.h"   // customseries: the cars folders
#include "../../tools/native/extra_series.h"   // customseries: the folders read as the game reads them
#include "../../tools/native/traffic_check_rules.h"   // tcfix: the hazard lights' rule
#include "carlook.h"
#include "ghost.h"   // ghost1
#include "taillights.h"   // taillights

#include <fstream>
#include <functional>

#include "globe.h"
#include "splitlayout.h"   // splitlayout1
#include "b3asset/postfx.h"

#include <algorithm>
#if defined(__GLIBC__)
#include <malloc.h>   // roommem: malloc_trim
#endif
#include <array>
#include <chrono>
#include <map>
#include <cctype>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <thread>
#include <condition_variable>
#include <mutex>
#include <SDL3/SDL.h>   // loadcache: the decode workers' priority
#include <set>
#include <tuple>
#include <array>

#include "mat_lerp.h"
#include "glyphdraw.h"   // incar2: the mirror's frame
#include "b3asset/car.h"
#include "b3asset/enviro.h"
#include "b3asset/png.h"
#include "b3asset/discfs.h"
#include "b3asset/gs_memory.h"   // rivalpaints: each offered paint decoded once
#include "b3asset/raster.h"
#include <memory>
#include "b3asset/export.h"
#include "b3asset/hdpack.h"
#include "b3report/sysinfo.h"   // hdcache: the process's memory around the HD prepare (the preload line)
#include "b3asset/track.h"

namespace fs = std::filesystem;

namespace b3replay {

// night (1.3.0): the players' own headlights a bit brighter than the other cars' (an arcade racer, not a sim)
constexpr float kPlayerBeamGain = 1.5f;

namespace {

// ---- asset matching -------------------------------------------------------------------------------------------------

// The route whose STATIC.DAT has the captured file size (+0x04) and unit count (+0x54). Variants of one area can share
// both (EU/C4_V1 and C4_V2: the same size and 51 units), so the candidates are scored by the recorded camera: the
// median distance from the camera to its current unit's centre (the mean of the four points at the unit's high block
// +0x10, as b3asset's track reader takes them), over the segment's ticks. The closest wins; directory order (which
// differs between file systems) never decides.
float route_score(const fs::path& route, const std::vector<std::uint8_t>& st, const std::vector<const Tick*>& samples) {
    std::vector<std::uint8_t> sm;
    if (!b3asset::read_file((route / "STREAMED.DAT").string(), sm)) return 1e30f;
    auto u32 = [](const std::vector<std::uint8_t>& d, std::size_t o) {
        std::uint32_t v = 0;
        if (o + 4 <= d.size()) std::memcpy(&v, d.data() + o, 4);
        return v;
    };
    auto f32 = [&](std::size_t o) { float v = 0; if (o + 4 <= sm.size()) std::memcpy(&v, sm.data() + o, 4); return v; };
    std::int16_t nunits = 0;
    std::memcpy(&nunits, st.data() + 0x54, 2);
    const std::size_t utab = u32(st, 0x58);
    std::vector<float> d;
    for (const Tick* tp : samples) {
        const auto& t = *tp;
        if (!t.cam.valid || t.current_unit < 0 || t.current_unit >= nunits) continue;
        const std::size_t hi = u32(st, utab + 16 * std::size_t(t.current_unit));
        if (hi + 0x50 > sm.size()) continue;
        float c[3] = {};
        for (int q = 0; q < 4; ++q)
            for (int k = 0; k < 3; ++k) c[k] += f32(hi + 0x10 + 16 * std::size_t(q) + 4 * std::size_t(k)) / 4;
        const float dx = t.cam.m.r[3][0] - c[0], dz = t.cam.m.r[3][2] - c[2];
        d.push_back(std::sqrt(dx * dx + dz * dz));
    }
    if (d.empty()) return 1e30f;
    std::nth_element(d.begin(), d.begin() + std::ptrdiff_t(d.size() / 2), d.end());
    return d[d.size() / 2];
}

}  // namespace

std::string find_route(const std::string& game, std::uint32_t size, int units, const std::vector<const Tick*>& samples) {
    std::vector<fs::path> found;
    std::vector<std::uint8_t> st_found;
    std::string best;
    float best_score = 0;
    // iso1: the disc folder or the disc image (b3asset/discfs.h)
    for (const auto& area : b3asset::disc::list_dir(fs::path(game) / "TRACKS")) {
        if (!area.dir) continue;
        for (const auto& route : b3asset::disc::list_dir(area.path)) {
            const fs::path st = route.path / "STATIC.DAT";
            if (b3asset::disc::file_size(st) != static_cast<std::int64_t>(size)) continue;
            std::vector<std::uint8_t> d;
            if (!b3asset::read_file(st.string(), d) || d.size() < 0x60) continue;
            std::int16_t n = 0;
            std::memcpy(&n, d.data() + 0x54, 2);
            if (n != units) continue;
            const float score = route_score(route.path, d, samples);
            if (best.empty() || score < best_score || (score == best_score && route.path.string() < best)) {
                best = route.path.string();
                best_score = score;
            }
        }
    }
    return best;
}

// Car files whose header bytes 0x00..0x4C (version, size, counts, floats: nothing FixUp relocates) equal the captured
// vehicle data's.
std::vector<CarFile> scan_cars(const std::string& game) {
    std::vector<CarFile> out;
    for (const auto& cls : b3asset::disc::list_dir(fs::path(game) / "PVEH")) {   // iso1: folder or image
        if (!cls.dir) continue;
        for (const auto& f : b3asset::disc::list_dir(cls.path)) {
            std::string e = f.path.extension().string();
            for (char& c : e) c = char(std::toupper(static_cast<unsigned char>(c)));
            if (e != ".BGV" && e != ".BTV") continue;
            CarFile cf{f.path.string(), {}};
            cf.modded = b3asset::disc::from_overlay(f.path);   // rivalpaints
            if (b3asset::read_file(cf.path, cf.bytes) && cf.bytes.size() > 0xE00) out.push_back(std::move(cf));
        }
    }
    // customseries (tools/native/extra_cars.h): the player's car mods and the imported prototype cars raced as extra
    // cars, from their folders, as the game's side reads them (extra_series.h extra_scan_all)
    for (const b3native::ExtraCar& c : extra_cars_now().cars) {   // (header-only until drawn: CarFile::full)
        CarFile cf{c.model, {}, true, true};
        std::ifstream f(b3io::u8path(cf.path), std::ios::binary);
        cf.bytes.resize(0x100);
        if (f.read(reinterpret_cast<char*>(cf.bytes.data()), 0x100)) out.push_back(std::move(cf));
    }
    return out;
}
std::vector<std::uint8_t>& CarFile::full() {
    if (partial) {
        partial = false;
        std::vector<std::uint8_t> b;
        if (b3asset::read_file(path, b) && b.size() > 0xE00) bytes = std::move(b);
        else {   // (review: empty, so every user skips it -- never the header taken for the whole file)
            bytes.clear();
            std::fprintf(stderr, "car files: %s cannot be read now: not drawn\n", path.c_str());
        }
    }
    return bytes;
}
// customseries: the two extra cars folders (B3_CUSTOM_CARS / B3_BETA_CARS, else <user data>/cars/custom and cars/beta)
b3native::ExtraScan extra_cars_now() {
    fs::path custom, beta;
    const fs::path u = b3io::user_dir();
    if (const char* e = std::getenv("B3_CUSTOM_CARS"); e && *e) custom = b3io::u8path(e);
    else if (!u.empty()) custom = u / "cars" / "custom";
    if (const char* e = std::getenv("B3_BETA_CARS"); e && *e) beta = b3io::u8path(e);
    else if (!u.empty()) beta = u / "cars" / "beta";
    return b3native::extra_scan_all(custom, beta);
}
int match_car(const std::vector<CarFile>& cars, const ModelHead& head, int* candidates) {
    // taxihead (carmatch.h): the files whose bytes 0x00..0x4C are the header's, then of those the ones whose later words
    // are too (relocated by one load offset); none of those: the first of the former (as before)
    int found = -1, n = 0, first = -1;
    for (std::size_t i = 0; i < cars.size(); ++i) {
        if (cars[i].bytes.size() < head.size() || std::memcmp(cars[i].bytes.data(), head.data(), 0x4C) != 0) continue;
        if (first < 0) first = int(i);
        if (!head_tail_fits(cars[i].bytes.data(), cars[i].bytes.size(), head.data(), head.size())) continue;
        if (found < 0) found = int(i);
        ++n;
    }
    if (found < 0 && first >= 0) {   // (a header no file's relocated words fit: the old rule, said once per header)
        found = first;
        n = 1;
        std::fprintf(stderr, "car files: a vehicle header whose relocated words fit none of the files sharing its first 0x4C bytes: "
                             "drawn as %s (the first of them)\n", cars[std::size_t(first)].path.c_str());
    }
    if (candidates) *candidates = n;
    return found;
}

// ---- interpolation --------------------------------------------------------------------------------------------------

Mat34 lerp(const Mat34& a, const Mat34& b, float t) { return mat_lerp(a, b, t); }   // (mat_lerp.h)

Vehicle lerp(const Vehicle& a, const Vehicle& b, float t) {
    Vehicle o = a;
    o.main = lerp(a.main, b.main, t);
    o.body = lerp(a.body, b.body, t);
    for (int w = 0; w < a.nwheel && w < b.nwheel; ++w) o.wheel[w] = lerp(a.wheel[w], b.wheel[w], t);
    for (int k = 0; k < a.nbit && k < b.nbit; ++k) o.bit[k] = lerp(a.bit[k], b.bit[k], t);
    // payloads1: released pieces (world matrices) as the wheels, when both ticks hold the same pieces; on board they are
    // in the vehicle's space and follow the interpolated main matrix
    if (a.pay_released && b.pay_released && a.npay == b.npay && std::equal(a.pay_list, a.pay_list + a.npay, b.pay_list))
        for (int k = 0; k < a.npay; ++k) o.pay[k] = lerp(a.pay[k], b.pay[k], t);
    // traffic wheel angles: the shorter way round (spin is an angle the game advances by speed / radius per tick)
    auto angle = [t](float x, float y) {
        float d = std::remainder(y - x, 6.2831853f);
        return x + d * t;
    };
    o.spin = angle(a.spin, b.spin);
    o.steer = a.steer + (b.steer - a.steer) * t;
    o.speed = a.speed + (b.speed - a.speed) * t;
    // zone matrices: element-wise (they are deformations, not rotations); not extrapolated past the newest tick (perf1: a
    // crash's crumple would overshoot and spring back)
    auto mix = [t](const Mat34& x, const Mat34& y) {
        Mat34 m;
        const float tz = std::min(t, 1.0f);
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 3; ++j) m.r[i][j] = x.r[i][j] + (y.r[i][j] - x.r[i][j]) * tz;
        return m;
    };
    if (a.zones_valid && b.zones_valid) {
        for (int z = 0; z < 8; ++z) o.zone[z] = mix(a.zone[z], b.zone[z]);
        for (int k = 0; k < a.nbit && k < b.nbit; ++k)
            for (int z = 0; z < 2; ++z) o.bit_zone[k][z] = mix(a.bit_zone[k][z], b.bit_zone[k][z]);
    }
    // shadow inputs (fx1): the frame with the car, the ground normal and distance linearly
    o.shadow.ess = lerp(a.shadow.ess, b.shadow.ess, t);
    for (int k = 0; k < 3; ++k) o.shadow.normal[k] = a.shadow.normal[k] + (b.shadow.normal[k] - a.shadow.normal[k]) * t;
    o.shadow.dist = a.shadow.dist + (b.shadow.dist - a.shadow.dist) * t;
    return o;
}

namespace {

// The tick where the camera value of tick i first appeared: i itself if it changed against i - 1.

// The camera `get` picks of tick i at frac: between the tick where its current value appeared (k0) and the next change
// (k1); 2-tick frames move it every second tick. A value held longer than `reach` ticks either way is shown as is.
template <class Get>
Camera interp_camera(const Timeline& tl, std::size_t i, double frac, std::size_t reach, Get get, bool live = false) {
    const std::size_t first = tl.first(), last = tl.last();
    const auto changed = [&](std::size_t k) {
        if (k <= first) return true;
        const Camera& c = get(tl.at(k));
        const Camera& p = get(tl.at(k - 1));
        return std::memcmp(&c.m, &p.m, sizeof c.m) != 0 || c.half_h != p.half_h;
    };
    Camera out = get(tl.at(i));
    std::size_t k0 = i;
    while (k0 > first && i - k0 < reach && !changed(k0)) --k0;
    std::size_t k1 = i + 1;
    while (k1 <= last && k1 - i <= reach && !changed(k1)) ++k1;
    // perf1 (§33): live, the next key may not have arrived yet (2-tick frames change the camera every second tick, and the
    // low-latency display runs at the newest tick): the motion goes on from the last two keys at their spacing, for at
    // most one key interval, instead of the camera standing still for a tick and then catching up at twice the speed
    // mac5 (Windows 2026-11-10: a FOV blip as the pause menu opens): the game's frame cadence at the newest tick;
    // once the newest tick is `cadence` or more past the key with the camera still unchanged, the game has drawn a frame
    // with the same camera (a stop: the pause, a hold), so the next key is not just late and the motion is not continued
    // (it used to go on for up to a key interval past the stop, ~0.65-1.3 m at race speed, then snap back)
    const std::size_t cadence = std::size_t(std::clamp(tl.at(last).ticks_per_frame, 1, 4));
    if (live && changed(k0) && k1 > last && k0 > first && last - k0 < cadence) {
        std::size_t kp = k0 - 1;
        while (kp > first && k0 - kp < reach && !changed(kp)) --kp;
        if (changed(kp) && k0 - kp <= 2) {
            const Camera& c0 = get(tl.at(kp));
            const Camera& c1 = get(tl.at(k0));
            const double span = double(k0 - kp);
            const float u = float(1.0 + std::min((double(i - k0) + frac) / span, 1.0));
            float d2 = 0, dot = 0;
            for (int j = 0; j < 3; ++j) { d2 += (c1.m.r[3][j] - c0.m.r[3][j]) * (c1.m.r[3][j] - c0.m.r[3][j]); dot += c0.m.r[2][j] * c1.m.r[2][j]; }
            if (d2 < 25.0f * 25.0f && dot > 0.5f && u > 1.0f) {
                out = c1;
                out.m = lerp(c0.m, c1.m, u);
                out.half_w = c0.half_w + (c1.half_w - c0.half_w) * u;
                out.half_h = c0.half_h + (c1.half_h - c0.half_h) * u;
            }
            return out;
        }
    }
    if (changed(k0) && k1 <= last && k1 - i <= reach) {
        // (i - k0) + frac is the original's x - k0 (x = i + frac exactly), so u rounds the same
        const float u = float((double(i - k0) + frac) / double(k1 - k0));
        const Camera& c0 = get(tl.at(k0));
        const Camera& c1 = get(tl.at(k1));
        // a cut (another shot: > 25 m or > 60 degrees between the keys) is not interpolated
        float d2 = 0, dot = 0;
        for (int j = 0; j < 3; ++j) { d2 += (c1.m.r[3][j] - c0.m.r[3][j]) * (c1.m.r[3][j] - c0.m.r[3][j]); dot += c0.m.r[2][j] * c1.m.r[2][j]; }
        out = c0;
        if (d2 < 25.0f * 25.0f && dot > 0.5f) {
            out.m = lerp(c0.m, c1.m, std::clamp(u, 0.0f, 2.0f));   // lat1: u > 1 only past the newest tick (frac > 1)
            out.half_w = c0.half_w + (c1.half_w - c0.half_w) * u;   // zooms (the crash camera's fov changes)
            out.half_h = c0.half_h + (c1.half_h - c0.half_h) * u;
        }
    } else if (live && !changed(k0) && k1 <= last && changed(k1) && k1 - i <= cadence) {
        // mac5 (a report: resuming from the pause menu looked clunky): the first key after a hold longer than `reach` (the
        // pause) was shown at once, a whole frame's motion at race speed in one step; now the held pose blends into it
        // over the one frame interval before it, as between any two keys (cuts excepted)
        const Camera& c0 = get(tl.at(k1 - cadence < first ? first : k1 - cadence));
        const Camera& c1 = get(tl.at(k1));
        const float u = float(std::clamp((double(i) + frac - double(k1 - cadence)) / double(cadence), 0.0, 1.0));
        float d2 = 0, dot = 0;
        for (int j = 0; j < 3; ++j) { d2 += (c1.m.r[3][j] - c0.m.r[3][j]) * (c1.m.r[3][j] - c0.m.r[3][j]); dot += c0.m.r[2][j] * c1.m.r[2][j]; }
        if (d2 < 25.0f * 25.0f && dot > 0.5f) {
            out = c0;
            out.m = lerp(c0.m, c1.m, u);
            out.half_w = c0.half_w + (c1.half_w - c0.half_w) * u;
            out.half_h = c0.half_h + (c1.half_h - c0.half_h) * u;
        }
    }
    return out;
}

}  // namespace

// taillights: vehicle v's brake level at tick i + alpha, from its brake bit in ticks i - 4 .. i + 1 (a tick without it:
// its bit at i)
static float brake_level_at(const Timeline& tl, std::size_t i, const Vehicle& v, float alpha) {
    const bool own = (v.lit & kLightBrake) != 0;
    bool bits[kBrakeTicks + 1];
    for (int k = 0; k <= kBrakeTicks; ++k) {
        const long j = long(i) - (kBrakeTicks - 1) + k;
        bits[k] = own;
        if (j < long(tl.first()) || j > long(tl.last()) || std::size_t(j) == i) continue;
        for (const Vehicle& u : tl.at(std::size_t(j)).vehicles)
            if (u.id == v.id && u.data == v.data) { bits[k] = (u.lit & kLightBrake) != 0; break; }
    }
    return brake_level(bits, alpha);
}

void View::frame_lights(const Timeline& tl, std::size_t i, double frac, Frame& f) const {
    if (!(night_on(f) || rain_on(f)) || tail_level() < 0.0f) return;   // a dry day: the game's lights, nothing to do
    i = std::clamp(i, tl.first(), tl.last());
    const float alpha = float(std::clamp(frac, 0.0, 1.0));
    for (Vehicle& v : f.vehicles) v.brake = brake_level_at(tl, i, v, alpha);
}

Frame frame_at(const Timeline& tl, std::size_t i, double frac, bool interpolate, std::size_t reach, bool live, bool motion_only) {
    const std::size_t first = tl.first(), last = tl.last();
    i = std::clamp(i, first, last);
    Frame f;
    f.tick = i;
    f.alpha = interpolate && i < last ? float(frac) : 0.0f;
    const auto& a = tl.at(i);
    const auto& b = tl.at(std::min(i + 1, last));
    std::memcpy(f.slot_unit, a.slot_unit, sizeof f.slot_unit);
    std::memcpy(f.slot_kind, a.slot_kind, sizeof f.slot_kind);
    std::memcpy(f.vis, a.vis, sizeof f.vis);
    std::memcpy(f.backdrops, a.backdrops, sizeof f.backdrops);
    std::memcpy(f.env_unit, a.env_unit, sizeof f.env_unit);   // reflect-tunnel
    f.env_car = a.env_car;
    f.env_track = a.env_track;
    f.props_off = a.props_off;
    f.current_unit = a.current_unit;
    f.water_on = a.water_on;
    f.hidden = a.hidden;
    f.crash = a.crash;
    f.fx.valid = a.effects_valid;
    f.fx.shadows_on = a.shadows_on;
    f.fx.effects_on = a.effects_on;
    f.fx.shadow_k = a.shadow_k;
    f.fx.now = a.now + (b.now - a.now) * f.alpha;   // the fades at the displayed time
    if (!motion_only) {   // allocs (P3): not for the extrapolation's motion frame
        f.fx.trails = a.trails;
        if (f.alpha > 0 && i < last) blend_trails(f.fx.trails, b.trails, f.alpha, true);   // issue #23: the marks' ends with the cars
        f.hud = a.hud;
        f.carousel = a.carousel;   // paint3
    }
    f.fe_car = a.fe_car;   // menu1
    f.fe_viewer = a.fe_viewer;   // gamemods1 (the car viewer)
    f.fe_track = a.fe_track;     // trackroom
    f.fe_track_stage = a.fe_track_stage;
    f.fe_loading = a.fe_loading;   // seamless
    // todrace; roomnight: the track showroom on SELECT CAR shows the race to come, whose choice `race` takes only when its
    // loading screen comes up (until then `race` is the last race's)
    f.race_time = a.fe_track.empty() || a.fe_car == 0 ? a.race_time.race : a.race_time.choice;
    f.mirror = (a.race_time.game_options & 1u) != 0;   // gameopts (MIRROR MODE)
    f.health_valid = a.health.valid;   // gh37
    f.health[0] = a.health.health[0];
    f.health[1] = a.health.health[1];
    f.race_options = a.race_time.options;   // tallcam
    f.traffic_check = a.race_time.traffic_check;   // tcfix
    f.nemesis_slot = a.race_time.nemesis_slot;     // nemesis
    f.chosen_paints = a.race_time.chosen_paints;   // wtcolours
    f.nemesis_banner = a.race_time.nemesis_banner;
    f.fe_player = a.fe_player;   // padpaint
    f.route_size = a.route_size;   // fe2: the front end's showroom
    f.route_units = a.route_units;
    f.sun = a.sun;
    f.blur = a.blur;
    f.post = a.post;
    f.sun_now = a.now;
    if (a.lap.valid) {   // ghost1: the lap's time at the displayed instant (a tick whose lap differs from the one before
                         // starts that lap: time 0; the game's timer there still holds the finished lap's)
        const std::size_t j = std::min(i + 1, last);
        auto lap_t = [&](std::size_t k) { return k > first && tl.at(k - 1).lap.index != tl.at(k).lap.index ? 0.0f : tl.at(k).lap.time; };
        const float ta = lap_t(i), tb = lap_t(j);
        f.time_attack = a.lap.time_attack;
        f.lap_index = a.lap.index;
        f.lap_time = b.lap.valid && b.lap.index == a.lap.index && tb >= ta ? ta + (tb - ta) * f.alpha : ta;
    }
    std::memcpy(f.fx.trail_vu, a.trail_vu, sizeof f.fx.trail_vu);
    std::memcpy(f.fx.trail_cam, a.trail_cam, sizeof f.fx.trail_cam);
    std::memcpy(f.fx.trail_alpha, a.trail_alpha, sizeof f.fx.trail_alpha);
    std::memcpy(f.fx.trail_name, a.trail_name, sizeof f.fx.trail_name);
    f.anim_valid = a.anim_valid;
    if (!motion_only) f.anim = a.anim;   // allocs (P3)
    {   // the clock the captured state was made with: the poll comes before CB3World::Update in the tick, so tick i holds
        // Update(now of tick i - 1) [C anim1 capture, §15]
        const auto& p = tl.at(i > first ? i - 1 : i);
        f.anim_now = p.now + (a.now - p.now) * f.alpha;
    }
    if (f.alpha > 0 && a.anim_valid && b.anim_valid && b.anim.size() == a.anim.size())
        for (std::size_t k = 0; k < f.anim.size(); ++k) {
            // a continuous scroll (period 0: t = now x speed every tick) blended to the displayed time; not across a
            // clock reset (a race restart) or a frame change
            AnimMaterial& p = f.anim[k];
            const AnimMaterial& q = b.anim[k];
            if (p.material == q.material && p.period == 0.0f && q.period == 0.0f && std::fabs(q.t - p.t) < 1.0f)
                p.t += (q.t - p.t) * f.alpha;
        }
    if (!motion_only) {   // allocs (P3)
        f.fx.coronas = a.coronas;
        f.fx.contact = a.contact;   // fx2 (below)
    }
    // fx2: scrapes, sparks, popcorn (the tick's state, drawn as the tick's render drew them)
    f.fx.spark_cam914[0] = a.trail_cam[5][0];   // camera record 0 +0x170, +0x174, +0x178, +0x168
    f.fx.spark_cam914[1] = a.trail_cam[5][1];
    f.fx.spark_cam914[2] = a.trail_cam[5][2];
    f.fx.spark_cam914[3] = a.trail_cam[4][2];
    // camera: between the tick where its current value appeared (k0) and the next change (k1); 2-tick frames move it
    // every second tick. A value held longer than `reach` ticks either way is shown as is.
    f.cam = a.cam;
    f.tick_cam = a.cam;   // fx2: the tick's own game camera (the popcorn program's set-up)
    if (interpolate) f.cam = interp_camera(tl, i, frac, reach, [](const Tick& t) -> const Camera& { return t.cam; }, live);
    // gsoff1 (§29): player 2's view of a split-screen tick, interpolated the same way
    f.split = a.split && a.view2.valid;
    if (f.split) {
        f.cam2 = a.view2.cam;
        f.tick_cam2 = a.view2.cam;
        f.view2 = a.view2;   // split1
        if (interpolate) f.cam2 = interp_camera(tl, i, frac, reach, [](const Tick& t) -> const Camera& { return t.view2.cam; }, live);
    }
    const std::vector<float>& since = traffic_since_tick(tl, i);   // traffic-popin
    f.vehicles.reserve(a.vehicles.size());   // allocs (P3)
    f.props.reserve(a.props.size());
    for (const auto& v : a.vehicles) {
        const Vehicle* w = nullptr;
        if (f.alpha > 0)
            for (const auto& u : b.vehicles) if (u.id == v.id && u.data == v.data) { w = &u; break; }
        f.vehicles.push_back(w ? lerp(v, *w, f.alpha) : v);
        if (f.vehicles.size() <= since.size()) f.vehicles.back().since = since[f.vehicles.size() - 1];
    }
    if (f.split) {   // split2 (§29.6): player 2's view fades its traffic against its own radius
        const std::vector<float>& since2 = traffic_since_tick(tl, i, 1);
        for (std::size_t k = 0; k < f.vehicles.size() && k < since2.size(); ++k) f.vehicles[k].since2 = since2[k];
    }
    traffic_vanishing(tl, i, f.fx.now, f.vehicles);   // traffic-popin: removed traffic fading out
    for (const auto& p : a.props) {   // dynamic props: matched by placement
        Prop q = p;
        if (f.alpha > 0)
            for (const auto& u : b.props) if (u.placement == p.placement) { q.m = lerp(p.m, u.m, f.alpha); break; }
        f.props.push_back(q);
    }
    return f;
}

// ---- the route's scenes and the draw list ---------------------------------------------------------------------------

void View::clear(b3gfx::Device& dev) {
    {   // paint3: the thumbnails' pictures on their way finished first (their models' resources go now)
        std::vector<std::uint8_t> drop;
        for (auto& [k, sl] : hud_thumb_textures) if (sl.job.on()) car_picture_take(dev, sl.job, true, drop);
        for (auto& [f, fit] : thumb_fit) if (fit.job.on()) car_picture_take(dev, fit.job, true, drop);
        for (PictureJob& j : thumb_orphans) car_picture_take(dev, j, true, drop);
        thumb_orphans.clear();
        thumb_only_models.clear();
    }
    rays_job.reset();   // orbitcam2: its worker reads the scene cleared below
    seam_ground_job.reset();   // seamless (the same)
    world_rays_job.reset();   // takedowncam (the same)
    world_rays_start = nullptr;
    day_fittings_reset();   // TUNNEL LIGHTS: the same
    dev.clear_resources();
    car_models.clear();
    for (auto& [file, pm] : paint_maps) pm.tex = b3gfx::kNone;   // carpaint: their textures went with clear_resources (padpaint: the maps stay)
    // nightlights6 (a reported crash, a second night race): the windows' tables went with clear_resources too -- kept,
    // their ids would name the next route's textures, and the table's rebuild released one of those (a null sampler)
    for (b3gfx::TextureId& t : night_win_tex) t = b3gfx::kNone;
    car_globals = b3view::CarGlobals{};
    b3port::settle(sight_job);   // finishfollow: the sight grid's worker reads hi.model
    sight_job = {};
    sight_grid = NightCover{};
    hi = b3view::Scene{};
    lo = b3view::Scene{};
    sky = b3view::Scene{};
    hi_unit.clear(); hi_inst.clear(); lo_unit.clear(); backdrop.clear(); barrier.clear(); always.clear(); prop_items.clear(); item_prop.clear();
    effects.clear();
    coronas.clear();
    view2_state.effects.clear();   // split screen: player 2's (swap_view2) went with clear_resources too
    view2_state.coronas.clear();
    hud_textures.clear();
    hud_textures_filtered.clear();   // accessibility
    hud_thumb_textures.clear();      // paint2
    hud_thumb_free.clear();
    prompt_tex_filtered = b3gfx::kNone;
    prompt_tex_filter = 0;
    prompt_tex = b3gfx::kNone;   // mac5: released with the device's resources; the atlas is uploaded again
    prompt_atlas = PromptAtlas{};
    // mac5 (Mac 2026-11-08: the mirrored edges gone later in a session): the side fill's blurred textures were
    // kept across clear_resources, so their ids named released textures after the first track load
    fill_movie.clear();
    fill_still.clear();
    fill_still_filtered.clear();
track_boxes.clear();
    merge_ib = b3gfx::kNone;   // mergefar: (gone with clear_resources)
    merge_clusters.clear();
    merge_flag.clear();
    merge_rev = ~std::uint64_t(0);
    lo_boxes.clear();   // reflect-tunnel
    hi_local_boxes.clear();   // reflect2: with the scene (a new route of the same item count must not keep them)
    for (EnvKeep& k : env_keep) k = EnvKeep{};   // reflect2: the kept maps went with clear_resources
    movie_tex.clear();
    movie_up.clear();
    movie_placeholder = b3gfx::kNone;
    hud_vb = hud_ib = b3gfx::kNone;
    host_ui_tex.clear();
    host_img_tex = b3gfx::kNone;
    host_img_name.clear();
    for (HostUiBuild& b : host_build) b = HostUiBuild{};
    hud_built.reset();
    hud_items.clear();
    frontend_globals = false;
    room = Showroom{};
    room_job_tried = false;   // selcar: made ahead again on the next front-end frames
    track_room = Showroom{};   // trackroom: its sky and route went with clear_resources too
    track_hd_model.reset();   // hdswap (its textures went with them)
    track_hd_tex.clear();
    track_ready.reset();   // roommem: a finished route waiting for the garage's fade
    drop_room_jobs();
    track_room_for.clear();
    if (!track_job.valid()) track_job_route.clear();   // (a finished job's route made again when next asked)
    route.clear();
    route_size = 0;
    route_units = 0;
    crash_scene = b3view::CrashScene{};
    sun = b3view::Sun{};   // its corona texture went with clear_resources: a route without ENVIRO.DAT draws no stale sun
    fallback_stage = -1;
#if defined(__GLIBC__)
    // roommem: what the workers freed (the room's and the cars' decodes, made in their own malloc arenas) back to the
    // system at each load; glibc keeps it otherwise (measured: +170 MB resident through a race after the track showroom
    // with an HD pack). A few ms, at a load
    {
        const auto t0 = std::chrono::steady_clock::now();
        const int got = malloc_trim(0);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (ms > 20.0 || std::getenv("B3_TRIM_LOG")) std::fprintf(stderr, "view: memory handed back at the load (malloc_trim: %s, %.1f ms)\n", got ? "some" : "none", ms);
    }
#endif
}

int stage_by_id(const std::vector<b3asset::GameStage>& stages, std::uint64_t id) {
    for (const auto& s : stages) if (s.id == id) return s.index;
    return -1;
}

int start_stage(const std::vector<b3asset::GameStage>& stages, const Tick& first, int* fits) {
    std::vector<const Vehicle*> cars;
    for (const auto& v : first.vehicles) if (v.kind == VehicleKind::kRaceCar) cars.push_back(&v);
    int found = -1, n = 0;
    for (const auto& s : stages) {
        if (cars.empty() || s.starts.size() < cars.size()) continue;
        std::vector<bool> used(s.starts.size(), false);
        bool all = true;
        for (const Vehicle* c : cars) {
            bool hit = false;
            for (std::size_t k = 0; k < s.starts.size() && !hit; ++k) {
                float d2 = 0;
                for (int j = 0; j < 3; ++j) d2 += (c->main.r[3][j] - s.starts[k][std::size_t(j)]) * (c->main.r[3][j] - s.starts[k][std::size_t(j)]);
                if (!used[k] && d2 < 1.0f) { used[k] = true; hit = true; }
            }
            all = all && hit;
        }
        if (all) { found = s.index; ++n; }
    }
    if (fits) *fits = n;
    return n == 1 ? found : -1;
}

void quat_right(const float q[4], float out[3]) {
    const float x = q[0] * 1.4142135f, y = q[1] * 1.4142135f, z = q[2] * 1.4142135f, w = q[3] * 1.4142135f;
    out[0] = 1.0f - y * y - z * z;
    out[1] = x * y + w * z;
    out[2] = x * z - w * y;
}

// loadcache ($B3_LOAD_TRACE): a decoded route's size in memory, its parts (MB): the files kept (STATIC, STREAMED,
// GLOBAL.TXD, GAMEDATA.BGD), the two models' geometry, their textures (RGBA8 or HD blocks, and the HD originals)
static void prep_size(const TrackPrep& p, double mb[4]) {
    const auto model = [&](const b3asset::Model& m) {
        mb[1] += double(m.vertices.size() * sizeof(b3asset::Vertex) + m.indices.size() * 4 + m.draws.size() * sizeof(b3asset::DrawRange) +
                        m.transforms.size() * 64) / 1048576.0;
        for (const auto& t : m.textures) {
            for (const auto& l : t.levels) mb[2] += double(l.rgba.size() + (l.blocks ? l.blocks->size() : 0)) / 1048576.0;
            for (const auto& l : t.original) mb[3] += double(l.rgba.size()) / 1048576.0;
        }
    };
    mb[0] = double(p.st.size() + p.sm.size() + p.global_txd.size() + p.bgd.size()) / 1048576.0;
    model(p.mh);
    model(p.ml);
}

// loadlag1: the CPU half of load_track (the files read, both models decoded). No device and no View state: any thread.
TrackPrep View::prepare_track(const std::string& route_dir, const std::string& game) {
    TrackPrep p;
    p.route = route_dir;
    const auto t0 = std::chrono::steady_clock::now();
    b3loadtrace::mark("decode %s: begins", route_dir.c_str());
    double tr = b3loadtrace::now_ms();   // loadcache: the steps' times ($B3_LOAD_TRACE)
    const auto step = [&tr, &route_dir](const char* what) {
        if (!b3loadtrace::on()) return;
        const double t = b3loadtrace::now_ms();
        b3loadtrace::mark("decode %s: %s %.1f ms", route_dir.c_str(), what, t - tr);
        tr = t;
    };
    b3asset::hd_prefetch({route_dir + "/STATIC.DAT"});   // --hd-pack: the route's replacements read in parallel first
    step("hd_prefetch");
    b3asset::read_file(route_dir + "/STATIC.DAT", p.st);
    b3asset::read_file(route_dir + "/STREAMED.DAT", p.sm);
    step("read STATIC+STREAMED");
    b3asset::GsMemory gs;
    b3asset::TrackOptions to;
    to.extra_backdrops = true;   // STATIC +0x28: the barriers func_0021C010 draws after the game data (crash2)
    to.lines = true;             // lines1: the type-3 line meshes (wires, cables), high and LOD units
    p.ok = b3asset::read_track({p.st.data(), p.st.size()}, {p.sm.data(), p.sm.size()}, to, gs, p.mh, &p.why);
    step("decode high");
    if (p.ok) {
        to.lod = true;
        to.backdrops = to.instances = to.props = false;
        b3asset::GsMemory gs2;
        p.ok = b3asset::read_track({p.st.data(), p.st.size()}, {p.sm.data(), p.sm.size()}, to, gs2, p.ml, &p.why);
        step("decode lod");
    }
    if (p.ok) {   // the files load_prepared uploads from (GLOBAL.TXD once: the blur mask, the car slots, the crash objects)
        p.enviro_ok = b3view::read_route_enviro(route_dir, p.enviro);
        step("enviro");
        p.global_ok = b3asset::read_file(game + "/DATA/GLOBAL.TXD", p.global_txd);
        step("read GLOBAL.TXD");
        if (p.global_ok) {
            b3asset::GsMemory gm;
            p.blur_ok = b3asset::find_txd_raster(b3asset::Bytes{p.global_txd.data(), p.global_txd.size()}, "radialblurmask", gm, p.blur_mask) &&
                        !p.blur_mask.levels.empty();
            p.car_slots_n = b3view::decode_car_globals(p.global_txd, p.car_slots, &p.car_why);
        } else {
            p.car_why = "cannot read " + game + "/DATA/GLOBAL.TXD";
        }
        step("decode GLOBAL.TXD");
        p.bgd_ok = b3asset::read_file(route_dir + "/GAMEDATA.BGD", p.bgd);
        if (p.enviro_ok && !p.enviro.sun_corona.levels.empty() && b3asset::route_has_sun(route_dir)) p.flare = b3view::Sun::read_flare(game);
        step("BGD+flare");
    }
    p.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (b3loadtrace::on()) {
        double mb[4] = {};
        prep_size(p, mb);
        b3loadtrace::mark("decode %s: done in %.1f ms; decoded size: files %.1f MB, geometry %.1f MB, textures %.1f MB, HD originals %.1f MB "
                          "(%zu + %zu vertices, %zu + %zu textures)", route_dir.c_str(), p.ms, mb[0], mb[1], mb[2], mb[3], p.mh.vertices.size(),
                          p.ml.vertices.size(), p.mh.textures.size(), p.ml.textures.size());
    }
    return p;
}

bool View::load_track(b3gfx::Device& dev, const std::string& route_dir, std::string* why) {
    return load_prepared(dev, prepare_track(route_dir, game), why);
}

// SUN SHADOWS (remaster-features §20): the route's open-road light, the level a sunlit receiver's vertex light has (the
// track is prelit, its shadows baked into the vertex colours): the area-weighted 85th percentile of the vertex light
// (luminance, GS bytes / 128) of the up-facing opaque track triangles (|n.y| > 0.85; world-space draws, not the
// instanced props). Below it a receiver is in a baked shadow; 0.75 when the route has none to measure.
static float road_light_level(const b3view::Scene& sc) {
    const auto& m = sc.model;
    constexpr int kBins = 512;
    constexpr float kTop = 2.0f;
    std::vector<double> hist(kBins, 0.0);
    double total = 0.0;
    auto luma = [](std::uint32_t c) {
        return (0.299f * float(c & 0xFF) + 0.587f * float((c >> 8) & 0xFF) + 0.114f * float((c >> 16) & 0xFF)) / 128.0f;
    };
    for (std::size_t k = 0; k < m.draws.size() && k + sc.item_base < sc.items.size(); ++k) {
        const b3asset::DrawRange& d = m.draws[k];
        const b3gfx::DrawItem& it = sc.items[k + sc.item_base];
        if (d.transform >= 0 || it.shading != b3gfx::Shading::kTrack || it.blend == b3gfx::Blend::kAlpha || it.post_fog ||
            it.track_type == 2 || it.track_type == 3)
            continue;
        for (std::uint32_t i = d.first_index; i + 2 < d.first_index + d.index_count && i + 2 < m.indices.size(); i += 3) {
            const std::uint32_t a = m.indices[i], b = m.indices[i + 1], c = m.indices[i + 2];
            if (a >= m.vertices.size() || b >= m.vertices.size() || c >= m.vertices.size()) continue;
            const float* p0 = m.vertices[a].pos;
            const float* p1 = m.vertices[b].pos;
            const float* p2 = m.vertices[c].pos;
            const float u[3] = {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]}, v[3] = {p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]};
            const float n[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
            const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            if (!(len > 1e-6f) || std::fabs(n[1]) < 0.85f * len) continue;
            const float l = (luma(m.vertices[a].rgba) + luma(m.vertices[b].rgba) + luma(m.vertices[c].rgba)) / 3.0f;
            hist[std::size_t(std::clamp(int(l / kTop * kBins), 0, kBins - 1))] += 0.5 * len;
            total += 0.5 * len;
        }
    }
    if (!(total > 0.0)) return 0.75f;
    double acc = 0.0;
    for (int b = 0; b < kBins; ++b) {
        acc += hist[std::size_t(b)];
        if (acc >= 0.85 * total) return std::clamp((float(b) + 0.5f) * kTop / kBins, 0.25f, 1.5f);
    }
    return 0.75f;
}

bool View::load_prepared(b3gfx::Device& dev, TrackPrep&& p, std::string* why) {
    rays_job.reset();   // orbitcam2: (a build of the route before reads `hi`, replaced below)
    seam_ground_job.reset();
    world_rays_job.reset();   // takedowncam (the same)
    world_rays_start = nullptr;
    // perf4: the route's textures and buffers go up in one batch (Device::upload_batch), submitted as it fills and at the end
    struct Batch { b3gfx::Device& d; Batch(b3gfx::Device& x) : d(x) { d.upload_batch(true); } ~Batch() { d.upload_batch(false); } } batch(dev);
    route = p.route;
    const std::vector<std::uint8_t>& st = p.st;
    const std::vector<std::uint8_t>& sm = p.sm;
    if (st.size() >= 0x60) { route_size = std::uint32_t(st.size()); std::int16_t n = 0; std::memcpy(&n, st.data() + 0x54, 2); route_units = n; }
    if (!p.ok) {
        if (why) *why = p.why;
        return false;
    }
    b3port::settle(sight_job);   // finishfollow: the sight grid's worker reads hi.model
    sight_job = {};
    sight_grid = NightCover{};
    double tg = b3loadtrace::now_ms();   // loadcache: the GPU half's steps ($B3_LOAD_TRACE)
    const auto gstep = [&tg, this](const char* what) {
        if (!b3loadtrace::on()) return;
        const double t = b3loadtrace::now_ms();
        b3loadtrace::mark("gpu %s: %s %.1f ms", route.c_str(), what, t - tg);
        tg = t;
    };
    gstep("begin");
    if (!b3view::build_scene(dev, std::move(p.mh), true, hi, why)) return false;
    gstep("build_scene high");
    if (!b3view::build_scene(dev, std::move(p.ml), true, lo, why, &hi)) return false;
    gstep("build_scene lod");
    b3asset::hd_trim();
    road_light = road_light_level(hi);   // SUN SHADOWS: the open road's vertex light on this route
    std::fprintf(stderr, "%s: open road vertex light %.3f (sun shadows' reference)\n", route.c_str(), double(road_light));
    auto index = [this](const b3view::Scene& sc, std::map<int, std::vector<int>>* units, std::map<int, std::vector<int>>* inst,
                    std::map<int, std::vector<int>>* bd, std::vector<int>* always) {
        for (std::size_t i = 0; i < sc.model.draws.size(); ++i) {
            const std::string& p = sc.model.draws[i].part;
            int k = 0;
            if (std::sscanf(p.c_str(), "unit %d", &k) == 1) {
                if (p.find("instance") != std::string::npos) { if (inst) (*inst)[k].push_back(int(i)); }
                else if (units) (*units)[k].push_back(int(i));
            } else if (std::sscanf(p.c_str(), "backdrop+28 %d", &k) == 1) { if (bd) barrier[k].push_back(int(i)); }
            else if (std::sscanf(p.c_str(), "backdrop %d", &k) == 1) { if (bd) (*bd)[k].push_back(int(i)); }
            else if (always && p == "prop") always->push_back(int(i));
        }
    };
    // render3's game model: track_item shading is in hi/lo (build_scene with prelit); the sky and the frame
    // parameters come from the route's ENVIRO.DAT, kept in their own scene so the unit indices above stay valid
    sky = b3view::Scene{};
    sky.prelit = true;
    sky.enviro = std::move(p.enviro);
    if (!(p.enviro_ok && b3view::add_enviro(dev, sky))) std::fprintf(stderr, "%s: no ENVIRO.DAT (no sky / fog)\n", route.c_str());
    blur_mask = b3gfx::kNone;
    {   // water1: the radial blur's mask (CB3RadialBlur::Prepare 0x2FAD90 finds "radialblurmask" among the global textures)
        if (p.blur_ok) {   // (read and decoded in prepare_track)
            std::vector<b3gfx::TextureLevel> lv;
            for (const auto& l : p.blur_mask.levels) lv.push_back({l.w, l.h, l.rgba.data()});
            blur_mask = dev.create_texture(lv);
        } else {
            std::fprintf(stderr, "radial blur: no radialblurmask in %s/DATA/GLOBAL.TXD (no boost blur)\n", game.c_str());
        }
    }
    if (!sky.has_enviro) {}
    else if (std::string sw; !sun.load(dev, sky.enviro, route, p.flare, &sw) || !sw.empty())
        std::fprintf(stderr, "%s: %s\n", route.c_str(), sw.empty() ? "no sun corona (Prepare skips this route)" : sw.c_str());
    gstep("light level, sky, blur mask, sun");
    index(hi, &hi_unit, &hi_inst, &backdrop, &always);
    for (const auto& [g, items] : barrier) for (int k : items) hi.items[std::size_t(k)].post_fog = true;   // drawn after the fog
    std::map<int, int> tr_prop;
    for (const auto& [tr, idx] : hi.model.prop_transforms) tr_prop[tr] = int(idx);
    for (std::size_t i = 0; i < hi.model.draws.size(); ++i)
        if (const auto it = tr_prop.find(hi.model.draws[i].transform); it != tr_prop.end()) {
            prop_items[it->second].push_back(int(i));
            item_prop[int(i)] = it->second;
        }
    // propshadow1 (PROP SHADOWS): the props and the units' instances (lamp posts, signs, gantries, barriers) cast a sun
    // shadow while the row is on (b3gfx's caster pass reads the mark only then)
    const auto mark = [&](int k) {   // (and its bounding radius round the origin, scaled by the model matrix's largest axis)
        if (k < 0 || std::size_t(k) >= hi.items.size()) return;
        b3gfx::DrawItem& it = hi.items[std::size_t(k)];
        it.sun_caster = true;
        const std::size_t d = std::size_t(k) - hi.item_base;
        if (std::size_t(k) < hi.item_base || d >= hi.model.draws.size()) return;
        const auto& r = hi.model.draws[d];
        float r2 = 0;
        for (std::uint32_t i = r.first_index; i < r.first_index + r.index_count && i < hi.model.indices.size(); ++i) {
            const std::uint32_t vi = hi.model.indices[i];
            if (vi >= hi.model.vertices.size()) continue;
            const float* p = hi.model.vertices[vi].pos;
            r2 = std::max(r2, p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
        }
        const float* M = it.model;
        float s2 = 0;
        for (int c = 0; c < 3; ++c) s2 = std::max(s2, M[4 * c] * M[4 * c] + M[4 * c + 1] * M[4 * c + 1] + M[4 * c + 2] * M[4 * c + 2]);
        it.sun_radius = std::sqrt(r2 * s2);
    };
    for (const auto& [k, placement] : item_prop) { (void)placement; mark(k); }
    for (const auto& [u, ks] : hi_inst) { (void)u; for (int k : ks) mark(k); }
    index(lo, &lo_unit, nullptr, nullptr, nullptr);
    // the units' water choice (high block +0x6E / +0x6F / +0x70) and the water objects' items (b3view::WaterTable)
    water.build(hi, st, sm);
    car_globals = b3view::CarGlobals{};
    std::string w;
    b3view::upload_car_globals(dev, p.car_slots, p.car_slots_n, car_globals);
    if (!p.global_ok || p.car_slots_n < 4) {
        w = p.car_why;
        std::fprintf(stderr, "cars: %s (slots 1-4 untextured)\n", w.c_str());
    }
    gstep("index, water, car globals");
    if (sky.has_enviro) b3view::set_car_environment(dev, sky.enviro, car_globals);
    if (!p.bgd_ok) { crash_scene = b3view::CrashScene{}; w.clear(); }   // (load_crash_scene: no GAMEDATA.BGD)
    else if (!b3view::load_crash_scene(dev, p.bgd, p.global_txd, crash_scene, &w) && !w.empty()) std::fprintf(stderr, "%s\n", w.c_str());
    gstep("car environment, crash scene");
    if (!effects.load(dev, game, &w)) std::fprintf(stderr, "effects: %s (none drawn)\n", w.c_str());
    else {
        effects.preload(dev);   // perf4: the effect and corona textures used before (this run, or saved by an earlier one)
        view2_state.effects.load_shared(dev, effects);   // split screen: player 2's view (its shadows, effect textures, coronas)
    }
    gstep("effects");
    night_fixtures_load();
    if (night_at_load() || night_env_set()) dev.prepare_scene_depth();   // nightdepth: a night race: its pipelines now
    gstep("night fixtures, scene depth");
    {   // orbitcam2 (trackrays.h): the walls the orbit camera stops at, on a worker. The items' placements and kinds are
        // copied here; the worker reads only the model's vertices and indices, which stay as they are until clear()
        struct Src { float M[16]; std::uint32_t first, count; };
        std::vector<Src> src;
        for (const auto* m : {&hi_unit, &hi_inst})
            for (const auto& [u, v] : *m) {
                if (skip_units.count(u)) continue;
                for (int k : v) {
                    if (k < 0 || std::size_t(k) >= hi.items.size() || std::size_t(k) < hi.item_base) continue;
                    const b3gfx::DrawItem& it = hi.items[std::size_t(k)];
                    const std::size_t d = std::size_t(k) - hi.item_base;
                    if (it.blend != b3gfx::Blend::kOpaque || d >= hi.model.draws.size()) continue;   // see-through: not a wall
                    Src e;
                    std::memcpy(e.M, it.model, sizeof e.M);   // the placement (column-major; identity for the units' meshes)
                    e.first = hi.model.draws[d].first_index;
                    e.count = hi.model.draws[d].index_count;
                    src.push_back(e);
                }
            }
        const b3asset::Model* model = &hi.model;
        world_rays_start = [model, src] {   // takedowncam: the world grid (every opaque triangle), as below
            std::vector<TrackRays::Tri> out;
            for (const Src& e : src)
                for (std::uint32_t i = e.first; i + 2 < e.first + e.count && i + 2 < model->indices.size(); i += 3) {
                    TrackRays::Tri t;
                    bool ok = true;
                    for (int c = 0; c < 3 && ok; ++c) {
                        const std::uint32_t vi = model->indices[i + std::uint32_t(c)];
                        if (vi >= model->vertices.size()) { ok = false; break; }
                        const float* q = model->vertices[vi].pos;
                        for (int a = 0; a < 3; ++a) t.v[3 * c + a] = e.M[a] * q[0] + e.M[4 + a] * q[1] + e.M[8 + a] * q[2] + e.M[12 + a];
                    }
                    if (ok && TrackRays::solid(t.v)) out.push_back(t);
                }
            return out;
        };
        if (TakedownCam::instance().level() == 1) world_rays();   // (the build starts now, on its worker)
        rays_job.start([model, src = std::move(src)] {
            std::vector<TrackRays::Tri> out;
            for (const Src& e : src)
                for (std::uint32_t i = e.first; i + 2 < e.first + e.count && i + 2 < model->indices.size(); i += 3) {
                    TrackRays::Tri t;
                    bool ok = true;
                    for (int c = 0; c < 3 && ok; ++c) {
                        const std::uint32_t vi = model->indices[i + std::uint32_t(c)];
                        if (vi >= model->vertices.size()) { ok = false; break; }
                        const float* q = model->vertices[vi].pos;
                        for (int a = 0; a < 3; ++a) t.v[3 * c + a] = e.M[a] * q[0] + e.M[4 + a] * q[1] + e.M[8 + a] * q[2] + e.M[12 + a];
                    }
                    if (ok && TrackRays::keep(t.v)) out.push_back(t);
                }
            return out;
        });
    }
    gstep("rays");
    return true;
}

void View::car_frame(b3gfx::FrameParams& fp) const {
    std::memcpy(fp.sun_colour, car_globals.sun_colour, sizeof fp.sun_colour);
    fp.car_look = carlook::current();   // reflect2: the enhanced look, live-tunable (carlookpanel.h)
}

// surface (docs/remaster-features.md §18; off by default): GRAPHICS > SURFACE DETAIL (relief 3, sheen 0.35) and AMBIENT
// OCCLUSION (0.8 at 1.2 m), or by environment, which then wins over both rows: B3_SURFACE=1 turns relief, sheen and
// ambient occlusion on at those strengths, B3_SURFACE=0 all off; B3_SURFACE_RELIEF / _SHEEN / _AO / _AO_RADIUS / _FADE /
// _SKY / _GRAZING set one each (0 = that piece off), B3_SURFACE_DEBUG=1 the false-colour view. Unset and the rows off:
// every field 0, nothing runs.
static bool surface_env_set() {
    for (const char* n : {"B3_SURFACE", "B3_SURFACE_RELIEF", "B3_SURFACE_SHEEN", "B3_SURFACE_AO", "B3_SURFACE_DEBUG"})
        if (const char* e = std::getenv(n); e && *e) return true;
    return false;
}
static b3gfx::FrameParams::Surface surface_from_env() {
    b3gfx::FrameParams::Surface s;
    auto num = [](const char* n, float& v) { if (const char* e = std::getenv(n); e && *e) v = float(std::atof(e)); };
    if (const char* e = std::getenv("B3_SURFACE"); e && *e && *e != '0') { s.relief = 3.0f; s.sheen = 0.35f; s.ao = 0.8f; }
    num("B3_SURFACE_RELIEF", s.relief);
    num("B3_SURFACE_SHEEN", s.sheen);
    num("B3_SURFACE_AO", s.ao);
    num("B3_SURFACE_AO_RADIUS", s.ao_radius);
    num("B3_SURFACE_FADE", s.fade);
    num("B3_SURFACE_SKY", s.sky);
    num("B3_SURFACE_GRAZING", s.grazing);
    if (const char* e = std::getenv("B3_SURFACE_DEBUG"); e && *e && *e != '0') s.debug = true;
    return s;
}


// gh37 (lampdamage.h): player `player`'s headlights by its race car's health, with HEADLIGHT DAMAGE on (whole otherwise).
// $B3_LAMP_HEALTH=<0..1> (checks only): that health for both players whatever the game's (pictures of each stage)
LampGains View::player_lamps(const Frame& f, int player) const {
    static const float forced = [] { const char* e = std::getenv("B3_LAMP_HEALTH"); return e && *e ? float(std::atof(e)) : -1.0f; }();
    if (player < 0 || player > 1) return {};
    if (forced >= 0.0f) return lamp_damage(forced, f.fx.now, player);
    if (!headlight_damage || !f.health_valid) return {};
    const float h = f.health[player];
    const int stage = !(h < kLampFlicker) ? 0 : h >= kLampOneOut ? 1 : h >= kLampBothOut ? 2 : 3;
    if (stage != lamp_stage_logged[player]) {   // (each change once: the log shows the lamps follow the health)
        lamp_stage_logged[player] = stage;
        static const char* const kStage[4] = {"whole", "flickering", "one out", "both out"};
        std::printf("[lampdamage] player %d's headlights: %s (health %.3f)\n", player + 1, kStage[stage], double(h));
        std::fflush(stdout);
    }
    return lamp_damage(h, f.fx.now, player);
}

// nightlights (remaster-features §17.2): a lamp per car at its nose (the shadow box's front, `spot[7]` m above the
// ground the car stands on, along the car's own axes, so a car in the air keeps its beam), the beam along the car's
// forward axis dipped `spot[6]` degrees; the players' cars first, then the others by distance to the camera, within
// 150 m and only when the beam's hull (the lamp and the square around the far end of the cone) is not wholly outside
// one plane of the view's frustum. More than night.lights: the rest keep their coronas only.
// nightdist (§35.11): within b3night::kBeamFar (250 m) instead, the others faded by distance and at the cap
// (b3night::beam_fade: a car's beam no longer pops on at 150 m or when it takes a slot)
constexpr float kLampSideOffset = 0.45f;   // gh37: half the distance between a car's headlights (m), about

void View::night_lamps(const Frame& f, b3gfx::FrameParams& fp) const {
    b3gfx::FrameParams::Night& n = fp.night;
    n.lamps = 0;
    n.spot = night.lights > 0;
    for (int k = 0; k < 3; ++k) n.lamp_colour[k] = night.lamp[k];
    const float d2r = 3.14159265f / 180.0f;
    n.spot_shape[0] = std::cos(std::clamp(night.spot[0], 1.0f, 80.0f) * d2r);
    n.spot_shape[1] = std::cos(std::clamp(night.spot[1], night.spot[0] + 0.5f, 85.0f) * d2r);
    n.spot_shape[2] = std::max(night.spot[2], 1.0f);
    n.spot_shape[3] = std::max(night.spot[3], 0.0f);
    n.spot_range[0] = std::max(night.spot[4], 1.0f);
    n.spot_range[1] = std::max(night.spot[5], n.spot_range[0] + 1.0f);
    n.spot_core[0] = std::cos(std::clamp(night.spot[8], 0.5f, 60.0f) * d2r);
    n.spot_core[1] = std::cos(std::clamp(night.spot[9], night.spot[8] + 0.5f, 70.0f) * d2r);
    n.spot_core[2] = std::max(night.spot[10], 0.0f);
    // headbeam (HEADLIGHT BEAMS Shaped): the low beam's pattern; its own falloff and fade (a fan reaching ~40-80 m ahead,
    // ~1 s at 150 mph), so spot_range takes the fade for the beam's culling (the classic cone's values otherwise)
    const bool shaped = headlight_beams == 1;
    n.beam_style = shaped ? 1 : 0;
    if (shaped) {
        std::memcpy(n.beam_shape, night.beam, sizeof n.beam_shape);
        n.beam_shape[9] = std::max(n.beam_shape[9], 1.0f);
        n.spot_range[0] = std::max(n.beam_shape[10], 1.0f);
        n.spot_range[1] = std::max(n.beam_shape[11], n.spot_range[0] + 1.0f);
    }
    if (!n.spot) return;
    struct Cand { float pos[3], dir[3], right[3], gain, key, de; bool player; };
    std::vector<Cand> cand;
    const float* eye = f.cam.m.r[3];
    const float dip = shaped ? 0.0f : night.spot[6] * d2r, height = night.spot[7];   // (Shaped: the pattern's angles are from the level axis)
    const float reach = n.spot_range[1], wide = reach * std::tan((shaped ? 60.0f : std::clamp(night.spot[1], 1.0f, 85.0f)) * d2r);
    const float* vp = fp.view_proj;
    auto clip = [&](const float p[3], float c[4]) {
        for (int r = 0; r < 4; ++r) c[r] = vp[r] * p[0] + vp[4 + r] * p[1] + vp[8 + r] * p[2] + vp[12 + r];
    };
    for (std::size_t i = 0; i < f.vehicles.size(); ++i) {
        const Vehicle& v = f.vehicles[i];
        if (v.kind == VehicleKind::kCrashed) continue;
        if (v.kind == VehicleKind::kTraffic && !(v.shadow.cast || v.corona.submit)) continue;
        const float gain = v.kind == VehicleKind::kTraffic ? traffic_fade(v, f.fx.now, eye) : 1.0f;
        if (!(gain > 0.01f)) continue;
        const Vehicle::Shadow& s = v.shadow;
        const float* rt = s.ess.r[0];
        const float* up = s.ess.r[1];
        const float* at = s.ess.r[2];
        const float front = s.sup[2] > 0.5f ? s.sup[2] : 2.0f;
        const float lift = height - (s.radius > 0.05f ? s.radius : 0.33f);   // the origin sits about a wheel radius up
        Cand c{};
        float dl = 0;
        for (int k = 0; k < 3; ++k) {
            c.pos[k] = s.ess.r[3][k] + at[k] * front + up[k] * lift;
            c.dir[k] = at[k] * std::cos(dip) - up[k] * std::sin(dip);
            c.right[k] = rt[k];
            dl += c.dir[k] * c.dir[k];
        }
        if (!(dl > 1e-6f)) continue;
        dl = std::sqrt(dl);
        for (float& x : c.dir) x /= dl;
        const float de = std::sqrt((c.pos[0] - eye[0]) * (c.pos[0] - eye[0]) + (c.pos[1] - eye[1]) * (c.pos[1] - eye[1]) +
                                   (c.pos[2] - eye[2]) * (c.pos[2] - eye[2]));
        if (!(de < b3night::kBeamFar)) continue;
        // the hull: the lamp and the four corners of the square around the cone's far end
        float pts[5][3];
        for (int k = 0; k < 3; ++k) pts[0][k] = c.pos[k];
        for (int q = 0; q < 4; ++q) {
            const float sx = (q & 1) ? 1.0f : -1.0f, sy = (q & 2) ? 1.0f : -1.0f;
            for (int k = 0; k < 3; ++k) pts[1 + q][k] = c.pos[k] + c.dir[k] * reach + (rt[k] * sx + up[k] * sy) * wide;
        }
        int out_mask = 0x3F;
        for (const auto& p : pts) {
            float cl[4];
            clip(p, cl);
            int m = 0;
            if (cl[0] < -cl[3]) m |= 1;
            if (cl[0] > cl[3]) m |= 2;
            if (cl[1] < -cl[3]) m |= 4;
            if (cl[1] > cl[3]) m |= 8;
            if (cl[2] > cl[3]) m |= 16;   // reverse-Z: nearer than the near plane
            if (cl[3] <= 0) m |= 32;      // behind the eye
            out_mask &= m;
        }
        if (out_mask) continue;
        c.gain = gain * (v.player >= 0 ? kPlayerBeamGain : 1.0f);   // the players' own cars a little brighter (an arcade racer)
        if (v.player == 0 || v.player == 1) {   // gh37: HEADLIGHT DAMAGE: the beam as bright as its lamps, from the side still lit
            const LampGains lg = player_lamps(f, v.player);
            if (!(lg.both() > 0.01f)) continue;
            c.gain *= lg.both();
            for (int k = 0; k < 3; ++k) c.pos[k] += rt[k] * lg.side() * kLampSideOffset;
        }
        c.key = (v.player >= 0 ? 0.0f : 1000.0f) + de;
        c.de = de;
        c.player = v.player >= 0;
        cand.push_back(c);
    }
    std::sort(cand.begin(), cand.end(), [](const Cand& a, const Cand& b) { return a.key < b.key; });
    const int cap = std::min({night.lights, int(b3gfx::FrameParams::Night::kMaxLamps), int(cand.size())});
    const float cut = int(cand.size()) > cap ? cand[std::size_t(cap)].de : 1e9f;   // (the first car left out; the players sort first)
    for (int k = 0; k < cap; ++k) {
        b3gfx::FrameParams::Night::Lamp& l = n.lamp[k];
        std::memcpy(l.pos, cand[std::size_t(k)].pos, sizeof l.pos);
        std::memcpy(l.dir, cand[std::size_t(k)].dir, sizeof l.dir);
        std::memcpy(l.right, cand[std::size_t(k)].right, sizeof l.right);
        l.gain = cand[std::size_t(k)].gain * (cand[std::size_t(k)].player ? 1.0f : b3night::beam_fade(cand[std::size_t(k)].de, cut));
    }
    n.lamps = cap;
}

using b3night::route_region;
using b3night::night_fixture_names;
using b3night::night_led_family;
using b3night::night_tunnel_fitting;


// The lamps: the triangles of a listed texture (instanced ones through their placement; kHead: those in its UV rect),
// grouped by 1.5 m cells over x / z (neighbouring cells joined); the lamp per group (above), its foot (the lowest
// listed point within 9 m); groups whose lamps lie within 1.5 m of each other merge (a head and its post in two
// textures: the higher kept; 3.5 m before nightfix, which merged the arm tips of posts facing each other over a street)
void View::night_street_load() const {
    night_streets_loaded = true;
    night_board_load();
    night_glow_load();
    // nightlights2: the place's lights file over what was found
    lights_file_load();
    // nightlights6 (the region rule): the files' lamp heads -- the port's scan leaves those textures alone, and each head
    // piece gets the file's own lamp (before the files' lines: they may change or remove one)
    {
        std::vector<const b3night::LightsFile*> layers;
        for (const b3night::LightsFile& f : lights_files) layers.push_back(&f);
        const b3night::LampHeads heads = b3night::lamp_heads(layers, b3night::route_version(route));
        if (heads.lines.empty()) night_lamps_build(false, night_streets);
        else {
            const std::vector<b3night::NightLampName> names = b3night::names_without_heads(route_region(route), heads);
            b3night::build_lamps(hi.model, route_region(route), route, false, night_streets, &names);
            std::vector<NightStreet> head_lamps;
            std::map<std::string, int> per;
            std::set<std::array<int, 3>> head_cells, painted_cells;   // lampsign: where the heads' squares may glow (painttube: the painted ones apart)
            b3night::build_head_lamps(hi.model, route_region(route), route, heads, head_lamps, &per, &head_cells, &painted_cells);
            for (const auto& [tex, n] : per) std::fprintf(stderr, "[b3night] lamp heads %s: %d lamps\n", tex.c_str(), n);
            b3night::add_head_cells(painted_cells, night_win_table, b3night::kHeadPaintedState);   // (a fixture's cell over a painted one)
            b3night::add_head_cells(head_cells, night_win_table);
            std::fprintf(stderr, "[b3night] lamp heads: %zu cells lit, %zu painted (%d slots)\n", head_cells.size(), painted_cells.size(), night_win_table.slots);
            night_win_dirty = true;
            night_streets.insert(night_streets.end(), head_lamps.begin(), head_lamps.end());
        }
    }
    bool texture_lines = false;
    for (std::size_t k = 0; k < lights_files.size(); ++k) {   // (layered: each file over the lights as the ones before left them)
        const b3night::LightsFile& f = lights_files[k];
        const std::string& path = lights_paths[k];
        b3night::LightsApplied r;
        b3night::apply_lights(f, b3night::route_version(route), night_streets, night_boards, night_glows, night_strips, night_rects, &r);
        const std::size_t tex = std::size_t(std::count_if(f.lines.begin(), f.lines.end(), [](const b3night::LightLine& l) {
            return l.op == b3night::LightLine::kTexture || l.op == b3night::LightLine::kCells;
        }));
        texture_lines = texture_lines || tex > 0;
        std::fprintf(stderr, "[b3night] lights file %s: %d added, %d changed, %d removed, %zu texture lines%s\n", path.c_str(), r.added, r.changed,
                     r.removed, tex, r.generated_off ? (", " + std::to_string(r.generated_off) + " generated lights off").c_str() : "");
        for (const std::string& st : r.stale) std::fprintf(stderr, "[b3night] lights file %s: %s (stale: left out)\n", path.c_str(), st.c_str());
        for (const std::string& nt : r.notes) std::fprintf(stderr, "[b3night] lights file %s: %s\n", path.c_str(), nt.c_str());
    }
    if (!lights_files.empty()) {   // nightlights5: the files' own lights take the unit whose centre is nearest
        b3night::NightLightSet set;
        set.lamps = std::move(night_streets); set.boards = std::move(night_boards); set.glows = std::move(night_glows);
        set.strips = std::move(night_strips); set.rects = std::move(night_rects);
        std::vector<std::array<float, 3>> centres(hi.model.waypoints.begin(), hi.model.waypoints.end());
        b3night::assign_units(centres, set);
        night_streets = std::move(set.lamps); night_boards = std::move(set.boards); night_glows = std::move(set.glows);
        night_strips = std::move(set.strips); night_rects = std::move(set.rects);
    }
    if (texture_lines && !fixtures_from_file) const_cast<View*>(this)->night_retag();   // (night after the load: the tags without the files' lines)
}

// The lamps of the region's table into `night_streets_out` (fittings_only: the tunnel and underpass fittings, tint 2:
// TUNNEL LIGHTS by day, §35.4)
void View::night_lamps_build(bool fittings_only, std::vector<NightStreet>& night_streets_out) const {
    b3night::build_lamps(hi.model, route_region(route), route, fittings_only, night_streets_out);
}

// Per frame: the nearest lamps within 120 m whose pool (a sphere of the fade's reach under the lamp) is not wholly
// outside the view, at most `cap`. No lamp pops in or out at the cap: each lamp's gain fades to 0 between 80 % and all
// of the distance of the first lamp left out (or of the 120 m limit), continuous as the camera moves, and (review) by
// rank over the last 8 slots, so when a nearer lamp turns into the view the one pushed out of the cap is already at 0. The pool's size scales with the lamp's height
// (night_street_scale: height / 12 m, 0.75..2): a tall lamp lights a wider pool, about as bright under it.
void View::night_street_frame(const Frame& f, b3gfx::FrameParams& fp) const {
    b3gfx::FrameParams::Night& n = fp.night;
    n.streets = 0;
    n.areas = 0;
    n.far_streets = 0;
    b3night::street_params(night, n);
    const int cap = b3night::street_cap(night, f.split);
    if (cap <= 0 || !n.spot) return;
    if (!night_streets_loaded) night_street_load();
    if (night_streets.empty() && night_strips.empty() && night_rects.empty()) return;
    // nightlights2: the lights file's long lights first, each taking two of the lamps' slots (none: the lamps' cap as before)
    n.areas = b3night::select_areas(night_strips, night_rects, f.cam.m.r[3], fp.view_proj, cap / 2, n.area);
    float cut = 0;
    int seen = 0;
    n.streets = b3night::select_lamps(night_streets, f.cam.m.r[3], fp.view_proj, n.street_range[1], night.street_shape[6], cap - 2 * n.areas, n.street,
                                      &cut, &seen);
    pool_cut = cut;   // (nightlights5: the far tier starts where the pools fade out)
    // nightdist (§35.11): the far tier out to 700 m, up to 12 x the pools' cap (HIGH / ULTRA 384, MEDIUM 96; half each
    // in split screen), each lamp's pool with its glow (the unit gate), drawn in screen batches (b3gfx far_bins.h)
    static const b3night::FarReach far_reach = b3night::far_reach_env();
    n.far_reach = n.street_range[1];
    n.far_budget = far_reach.budget;
    n.far_streets = b3night::select_far_lamps(night_streets, f.cam.m.r[3], fp.view_proj, n.street_range[1], night.street_shape[6], cut,
                                              night_far.pools, std::min(12 * cap, int(b3gfx::FrameParams::Night::kMaxFarStreet)), n.far_street,
                                              &n.far_from, far_reach, unit_gate ? &unit_alpha : nullptr);
    // (diagnostics: $B3_NIGHT_CAPLOG=1, every 60th frame: how far the pools reach -- the cap's cut, or 120 m; 3 every
    // frame drawn, and each lamp drawn by its position with its tier -- the beam pass ("main") or the far tier -- its
    // distance, gain and place on the screen (-1..1, y up; 9: behind): a lamp in both tiers is in their cross-fade, its
    // gains summing to its own (test_night_lights: each lamp drawn once))
    static const bool caplog = [] { const char* e = std::getenv("B3_NIGHT_CAPLOG"); return e && *e && *e != '0'; }();
    static const bool lamplog = [] { const char* e = std::getenv("B3_NIGHT_CAPLOG"); return e && *e == '3'; }();
    static int capn = 0;
    if (lamplog) {
        const float* eye = f.cam.m.r[3];
        const float* vp = fp.view_proj;
        const auto dist = [&](const float* p) {
            return std::sqrt((p[0] - eye[0]) * (p[0] - eye[0]) + (p[1] - eye[1]) * (p[1] - eye[1]) + (p[2] - eye[2]) * (p[2] - eye[2]));
        };
        const auto ndc = [&](const float* p, int k) {
            const float c = vp[k] * p[0] + vp[4 + k] * p[1] + vp[8 + k] * p[2] + vp[12 + k];
            const float w = vp[3] * p[0] + vp[7] * p[1] + vp[11] * p[2] + vp[15];
            return w > 1e-3f ? c / w : 9.0f;
        };
        for (int i = 0; i < n.streets; ++i)
            std::fprintf(stderr, "[b3night] lamp %.1f,%.1f,%.1f main d %.1f gain %.3f at %.2f,%.2f\n", double(n.street[i].pos[0]),
                         double(n.street[i].pos[1]), double(n.street[i].pos[2]), double(dist(n.street[i].pos)), double(n.street[i].gain),
                         double(ndc(n.street[i].pos, 0)), double(ndc(n.street[i].pos, 1)));
        for (int i = 0; i < n.far_streets; ++i)
            std::fprintf(stderr, "[b3night] lamp %.1f,%.1f,%.1f far d %.1f gain %.3f at %.2f,%.2f\n", double(n.far_street[i].pos[0]),
                         double(n.far_street[i].pos[1]), double(n.far_street[i].pos[2]), double(dist(n.far_street[i].pos)),
                         double(n.far_street[i].gain), double(ndc(n.far_street[i].pos, 0)), double(ndc(n.far_street[i].pos, 1)));
    }
    if (caplog && (lamplog || capn++ % 60 == 0))
        std::fprintf(stderr, "[b3night] caplog %s: %d lamps lit of %d in reach and view, the pools fade out by %.0f m, %d long lights, %d far lamps (from %.0f m)\n",
                     route.c_str(), n.streets, seen, double(cut), n.areas, n.far_streets, double(n.far_from));
}


// nightshadow (LAMP SHADOWS, remaster-features §51): which of this frame's street lamps cast shadows, and each one's tile.
// A lamp is a candidate when the followed car or another car is within its pool's reach (street_range[1] x its scale);
// the followed car's lamps come first (nearest first), then the others by the nearest car. The set changes by fading:
// a lamp leaving it fades out over kLampShadowFade s and keeps its tile until then; a new one fades in when a tile is
// free. An isolated frame (an offscreen shot, after a cut) takes the set as it is, at full strength. Each tile looks
// down the lamp's pool axis from the lamp with a perspective wide enough for the pool (half angle atan(reach / height),
// 30-68 degrees), depth 0.3 m to height + 15 m
void View::night_lamp_shadow_frame(const Frame& f, b3gfx::FrameParams& fp) const {
    b3gfx::FrameParams::Night& n = fp.night;
    n.lamp_shadows = 0;
    const int level = lamp_shadows;
    if (level <= 0 || !n.spot || n.streets <= 0) { lamp_shadow_active.clear(); return; }
    const int cap = level >= 2 ? 6 : 3;
    n.lamp_shadow_side = level >= 2 ? 512 : 256;
    n.lamp_shadow_kernel = level >= 2 ? 2 : 1;
    n.lamp_shadow_props = lamp_shadow_props;
    // the followed car (the env map's), else the race car nearest a point ahead of the camera
    const Vehicle* car = nullptr;
    if (f.env_car != 0)
        for (const Vehicle& v : f.vehicles) if (v.kind == VehicleKind::kRaceCar && v.id == f.env_car) car = &v;
    if (!car) {
        float best = 1e30f;
        const float* e = f.cam.m.r[3];
        const float* a = f.cam.m.r[2];
        for (const Vehicle& v : f.vehicles) {
            if (v.kind != VehicleKind::kRaceCar) continue;
            float d2 = 0;
            for (int k = 0; k < 3; ++k) d2 += (v.main.r[3][k] - e[k] - 6.0f * a[k]) * (v.main.r[3][k] - e[k] - 6.0f * a[k]);
            if (d2 < best) { best = d2; car = &v; }
        }
    }
    // the candidates' scores (lower first): the followed car's lamps by its distance, then the others by the nearest car + 1000
    struct Cand { int i; float score; };
    std::vector<Cand> cand;
    for (int i = 0; i < n.streets; ++i) {
        const auto& s = n.street[i];
        if (!(s.gain > 0.05f)) continue;
        const float reach = n.street_range[1] * std::clamp(s.scale, 0.25f, 4.0f);
        float best = 1e30f;
        bool own = false;
        for (const Vehicle& v : f.vehicles) {
            if (v.kind == VehicleKind::kCrashed && &v != car) continue;
            const float dx = v.main.r[3][0] - s.pos[0], dz = v.main.r[3][2] - s.pos[2];
            const float d = std::sqrt(dx * dx + dz * dz);
            if (d > reach || v.main.r[3][1] > s.pos[1] - 0.5f) continue;
            if (&v == car) { own = true; best = std::min(best, d); }
            else if (!own) best = std::min(best, d + 1000.0f);
        }
        if (lamp_shadow_props && best > 1e29f) best = 2000.0f + std::sqrt((s.pos[0] - f.cam.m.r[3][0]) * (s.pos[0] - f.cam.m.r[3][0]) +
                                                                          (s.pos[2] - f.cam.m.r[3][2]) * (s.pos[2] - f.cam.m.r[3][2]));
        if (best < 1e29f) cand.push_back({i, best});
    }
    std::sort(cand.begin(), cand.end(), [](const Cand& a, const Cand& b) { return a.score < b.score; });
    if (int(cand.size()) > cap) cand.resize(std::size_t(cap));
    const auto same = [](const float* a, const float* b) {
        return std::fabs(a[0] - b[0]) < 0.5f && std::fabs(a[1] - b[1]) < 0.5f && std::fabs(a[2] - b[2]) < 0.5f;
    };
    // the fade's clock: the frame's time; an isolated frame (none within 0.25 s before) takes the set at once
    const double t = (double(f.tick) + double(f.alpha)) / 29.97;
    const double dt = t - lamp_shadow_t;
    const bool fresh = lamp_shadow_t < 0.0 || dt < 0.0 || dt > 0.25;
    lamp_shadow_t = t;
    if (fresh) {
        lamp_shadow_active.clear();
        for (const Cand& c : cand) {
            LampShadowActive a;
            std::memcpy(a.pos, n.street[c.i].pos, sizeof a.pos);
            a.fade = 1.0f;
            lamp_shadow_active.push_back(a);
        }
    } else {
        const float step = float(dt) / kLampShadowFade;
        for (LampShadowActive& a : lamp_shadow_active) {
            bool want = false;
            for (const Cand& c : cand) want = want || same(a.pos, n.street[c.i].pos);
            a.fade = std::clamp(a.fade + (want ? step : -step), 0.0f, 1.0f);
        }
        lamp_shadow_active.erase(std::remove_if(lamp_shadow_active.begin(), lamp_shadow_active.end(),
                                                [](const LampShadowActive& a) { return a.fade <= 0.0f; }),
                                 lamp_shadow_active.end());
        for (const Cand& c : cand) {
            bool have = false;
            for (const LampShadowActive& a : lamp_shadow_active) have = have || same(a.pos, n.street[c.i].pos);
            if (have || int(lamp_shadow_active.size()) >= cap) continue;
            LampShadowActive a;
            std::memcpy(a.pos, n.street[c.i].pos, sizeof a.pos);
            a.fade = step;
            lamp_shadow_active.push_back(a);
        }
    }
    // the tiles: each active lamp still among this frame's street lamps (one gone from them leaves the set)
    std::vector<LampShadowActive> kept;
    for (const LampShadowActive& a : lamp_shadow_active) {
        int i = -1;
        for (int k = 0; k < n.streets && i < 0; ++k) if (same(a.pos, n.street[k].pos)) i = k;
        if (i < 0) continue;
        kept.push_back(a);
        if (n.lamp_shadows >= b3gfx::FrameParams::Night::kMaxLampShadow) continue;
        const auto& s = n.street[i];
        b3gfx::FrameParams::Night::LampShadow& ls = n.lamp_shadow[n.lamp_shadows++];
        ls.street = i;
        ls.fade = a.fade;
        std::memcpy(ls.pos, s.pos, sizeof ls.pos);
        const float scale = std::clamp(s.scale, 0.25f, 4.0f);
        const float h = 12.0f * scale;   // (nightfix: the pool's scale is the lamp's height over a 12 m reference)
        ls.radius = n.street_range[1] * scale;
        const float half = std::clamp(std::atan2(ls.radius, h), 0.52f, 1.19f);   // 30-68 degrees
        const float zn = 0.3f, zf = h + 15.0f;
        ls.range[0] = zn;
        ls.range[1] = zf;
        float Z[3] = {s.dir[0], s.dir[1], s.dir[2]};
        const float zl = std::sqrt(Z[0] * Z[0] + Z[1] * Z[1] + Z[2] * Z[2]);
        if (!(zl > 1e-4f)) { Z[0] = 0; Z[1] = -1; Z[2] = 0; }
        else for (float& c : Z) c /= zl;
        const float U0[3] = {std::fabs(Z[2]) > 0.9f ? 1.0f : 0.0f, 0.0f, std::fabs(Z[2]) > 0.9f ? 0.0f : 1.0f};
        float X[3] = {U0[1] * Z[2] - U0[2] * Z[1], U0[2] * Z[0] - U0[0] * Z[2], U0[0] * Z[1] - U0[1] * Z[0]};
        const float xl = std::sqrt(X[0] * X[0] + X[1] * X[1] + X[2] * X[2]);
        for (float& c : X) c /= xl;
        const float Y[3] = {Z[1] * X[2] - Z[2] * X[1], Z[2] * X[0] - Z[0] * X[2], Z[0] * X[1] - Z[1] * X[0]};
        const float sc = 1.0f / std::tan(half), kz = zf / (zf - zn);
        const float* E = s.pos;
        const float ex = X[0] * E[0] + X[1] * E[1] + X[2] * E[2], ey = Y[0] * E[0] + Y[1] * E[1] + Y[2] * E[2],
                    ez = Z[0] * E[0] + Z[1] * E[1] + Z[2] * E[2];
        float* m = ls.view_proj;   // column-major: m[col * 4 + row]
        for (int c = 0; c < 3; ++c) {
            m[c * 4 + 0] = sc * X[c];
            m[c * 4 + 1] = sc * Y[c];
            m[c * 4 + 2] = kz * Z[c];
            m[c * 4 + 3] = Z[c];
        }
        m[12] = -sc * ex;
        m[13] = -sc * ey;
        m[14] = -kz * ez - kz * zn;
        m[15] = -ez;
    }
    lamp_shadow_active.swap(kept);
}

// lamphaze (LAMP HAZE, remaster-features §54): the air's glow round the street lamps: High the spot pass's lamps (up to 32)
// at half size, Low the nearest 8 at a quarter; the density the rain's 1 (no rain falls inside a tunnel: towards the dry
// night's there, by the tunnel's signal) or the dry night's 0.15; the gain and the per-pixel cap from the environment
// while tuned ($B3_LAMP_HAZE_SHAPE = rain density, dry density, gain, cap)
void View::night_haze_frame(const Frame& f, b3gfx::FrameParams& fp) const {
    b3gfx::FrameParams::Night& n = fp.night;
    n.haze_lamps = 0;
    if (lamp_haze <= 0 || !n.spot || n.streets <= 0) return;
    static const std::array<float, 4> shape = [] {
        std::array<float, 4> v = {1.0f, 0.15f, 1.5f, 0.3f};
        const char* s = std::getenv("B3_LAMP_HAZE_SHAPE");
        for (int k = 0; s && *s && k < 4; ++k) {
            char* end = nullptr;
            const float x = std::strtof(s, &end);
            if (end == s) break;
            v[std::size_t(k)] = x;
            s = *end == ',' ? end + 1 : end;
        }
        return v;
    }();
    const bool high = lamp_haze >= 2;
    n.haze_lamps = high ? 32 : 8;
    n.haze_div = high ? 2 : 4;
    const float enclosed = std::clamp(n.enclosed, 0.0f, 1.0f);
    n.haze_density = rain_on(f) ? shape[0] + (shape[1] - shape[0]) * enclosed : shape[1];
    n.haze_gain = shape[2];
    n.haze_cap = shape[3];
}

void View::night_board_load() const { b3night::build_boards(hi.model, night_fixture_list(false), route, night_boards); }

void View::night_glow_load() const { b3night::build_glows(hi.model, night_fixture_list(false), route, night_glows); }

// Per frame: the nearest 16 fixtures within 300 m on the camera's side of their board whose reach (1.5 x the board's
// height) is not wholly outside the view; faded at the cap as the street lamps are (distance and the last 4 ranks)
void View::night_board_frame(const Frame& f, b3gfx::FrameParams& fp) const {
    b3gfx::FrameParams::Night& n = fp.night;
    n.boards = 0;
    if (!n.spot || night.lights < 4) return;
    static const bool off = [] { const char* e = std::getenv("B3_NIGHT_BOARDS"); return e && *e == '0'; }();   // (diagnostics: none)
    if (off) return;
    if (!night_streets_loaded) night_street_load();   // (the boards load with the lamps)
    if (night_boards.empty()) return;
    const int cap = f.split ? 8 : int(b3gfx::FrameParams::Night::kMaxBoard);   // (split screen: half per view)
    n.boards = b3night::select_boards(night_boards, f.cam.m.r[3], fp.view_proj, cap, n.board_lamp);
}

// nightfix: a corona at every lamp found (not only the pools' 32) in front of the camera within 300 m: a square of
// `night.lamp_corona[1]` m half-size around the head (a head is ~1.5 m), at least `lamp_corona[2]` of the view's half
// width so a far lamp stays a few pixels, pulled 1 m towards the eye for the Z test (the head's own geometry); its
// colour the lamp's tint x `lamp_corona[0]` (GS units, 0x80 = 1), full to 80 m, 35 % at 300 m. The billboards'
// floodlights (night_boards) take the same, smaller. Drawn as the game's corona array 0 (additive, night_glow: after
// the grade, into the bloom).
// nightlights5: the far glow for this frame: the files' values, the pools' cut and shape
const b3night::FarGlow& View::far_glow_now() const {
    night_far.cut = pool_cut > 0.0f ? pool_cut : 120.0f;
    night_far.pool_shape = night.street_shape[5];
    night_far.ref_height = night.street_shape[6];
    return night_far;
}

void View::night_lamp_coronas(const Camera& cam, std::vector<CoronaQuad>& quads, bool day) const {
    if (!day && !night_streets_loaded) night_street_load();
    if (day && day_fittings_job.valid()) day_fittings = day_fittings_job.get();   // (built at the load: waits only if not done)
    // (nightlights5: at night each light's glow while the game draws its unit, faded in; out to kGlowFar)
    b3night::lamp_coronas(cam, night.lamp_corona, day ? &day_fittings : nullptr, night_streets, night_glows, night_boards, quads, &night_strips,
                          &night_rects, day || !unit_gate ? nullptr : &unit_alpha, day ? 300.0f : kGlowFar, day ? nullptr : &far_glow_now());
}



static std::uint64_t night_cell_key(int x, int z) { return std::uint64_t(std::uint32_t(x)) << 32 | std::uint32_t(z); }

namespace { float occl_hit(const std::vector<float>& tri, const float a[3], const float b[3]); }   // (orbitguard's, below)
// weather (§38): a point under a roof (the cover grid's triangles above it, within 40 m), cached per 2 m column and
// 2 m of height (the rain's streaks ask thousands of times a frame; the cache is the route's)
bool View::rain_sheltered(const float p[3]) const {
    if (room_occl_) {   // roomnight: the track showroom's own triangles
        const int rx = int(std::floor(p[0] * 0.5f)), rz = int(std::floor(p[2] * 0.5f)), ry = int(std::floor(p[1] * 0.5f));
        const std::uint64_t rk = (std::uint64_t(std::uint32_t(rx) & 0x1FFFFFu) << 43) | (std::uint64_t(std::uint32_t(rz) & 0x1FFFFFu) << 22) |
                                 std::uint64_t(std::uint32_t(ry) & 0x3FFFFFu);
        if (bool had = false; room_roof.find(rk, had)) return had;
        const float from[3] = {2.0f * float(rx) + 1.0f, 2.0f * float(ry) + 1.5f, 2.0f * float(rz) + 1.0f}, to[3] = {from[0], from[1] + 40.0f, from[2]};
        const bool roof = occl_hit(*room_occl_, from, to) < 1.0f;
        room_roof.put(rk, roof);
        return roof;
    }
    NightCover& g = night_cover_grid;
    if (!g.built) night_cover_build();
    if (g.tri.empty()) return false;
    const int cx = int(std::floor(p[0] * 0.5f)), cz = int(std::floor(p[2] * 0.5f)), cy = int(std::floor(p[1] * 0.5f));
    const std::uint64_t key = (std::uint64_t(std::uint32_t(cx) & 0x1FFFFFu) << 43) | (std::uint64_t(std::uint32_t(cz) & 0x1FFFFFu) << 22) |
                              std::uint64_t(std::uint32_t(cy) & 0x3FFFFFu);
    if (bool had = false; rain_roof.find(key, had)) return had;
    const float o[3] = {2.0f * float(cx) + 1.0f, 2.0f * float(cy) + 1.0f, 2.0f * float(cz) + 1.0f};
    constexpr float kCell = 8.0f;
    bool hit = false;
    const std::uint64_t ck = night_cell_key(int(std::floor(o[0] / kCell)), int(std::floor(o[2] / kCell)));
    const auto it = std::lower_bound(g.keys.begin(), g.keys.end(), ck);
    if (it != g.keys.end() && *it == ck) {
        const std::size_t c = std::size_t(it - g.keys.begin());
        for (std::uint32_t qi = g.first[c]; qi < g.first[c + 1] && !hit; ++qi) {   // a vertical ray up: the triangle over (x, z)
            const float* v = &g.tri[std::size_t(g.ids[qi]) * 9];
            const float d1x = v[3] - v[0], d1z = v[5] - v[2], d2x = v[6] - v[0], d2z = v[8] - v[2];
            const float det = d1x * d2z - d2x * d1z;
            if (std::fabs(det) < 1e-6f) continue;   // (a wall: seen edge-on from above)
            const float px = o[0] - v[0], pz = o[2] - v[2];
            const float a = (px * d2z - d2x * pz) / det, b = (d1x * pz - px * d1z) / det;
            if (a < 0.0f || b < 0.0f || a + b > 1.0f) continue;
            const float y = v[1] + a * (v[4] - v[1]) + b * (v[7] - v[1]);
            hit = y > o[1] + 0.5f && y < o[1] + 40.0f;
        }
    }
    rain_roof.put(key, hit);
    return hit;
}

// weather (§38): the ground below `p` (the highest upward-facing triangle of the cover grid within 30 m under it), cached
// per 2 m column and 2 m of height; false: none
bool View::rain_ground(const float p[3], float& y) const {
    NightCover& g = night_cover_grid;
    if (!g.built) night_cover_build();
    if (g.tri.empty()) return false;
    const int cx = int(std::floor(p[0] * 0.5f)), cz = int(std::floor(p[2] * 0.5f)), cy = int(std::floor(p[1] * 0.5f));
    const std::uint64_t key = (std::uint64_t(std::uint32_t(cx) & 0x1FFFFFu) << 43) | (std::uint64_t(std::uint32_t(cz) & 0x1FFFFFu) << 22) |
                              std::uint64_t(std::uint32_t(cy) & 0x3FFFFFu);
    if (float had = 0; rain_floor.find(key, had)) {
        y = had;
        return y > -1e29f;
    }
    const float o[3] = {p[0], 2.0f * float(cy) + 2.0f, p[2]};   // (the cell's top: the same answer for the whole cell)
    constexpr float kCell = 8.0f;
    float best = -1e30f;
    const std::uint64_t ck = night_cell_key(int(std::floor(o[0] / kCell)), int(std::floor(o[2] / kCell)));
    const auto it = std::lower_bound(g.keys.begin(), g.keys.end(), ck);
    if (it != g.keys.end() && *it == ck) {
        const std::size_t c = std::size_t(it - g.keys.begin());
        for (std::uint32_t qi = g.first[c]; qi < g.first[c + 1]; ++qi) {
            const float* v = &g.tri[std::size_t(g.ids[qi]) * 9];
            const float d1x = v[3] - v[0], d1z = v[5] - v[2], d2x = v[6] - v[0], d2z = v[8] - v[2];
            const float det = d1x * d2z - d2x * d1z;
            if (std::fabs(det) < 1e-6f) continue;
            const float px = o[0] - v[0], pz = o[2] - v[2];
            const float a = (px * d2z - d2x * pz) / det, b = (d1x * pz - px * d1z) / det;
            if (a < 0.0f || b < 0.0f || a + b > 1.0f) continue;
            const float ty = v[1] + a * (v[4] - v[1]) + b * (v[7] - v[1]);
            if (ty < o[1] - 0.05f && ty > o[1] - 32.0f) best = std::max(best, ty);
        }
    }
    rain_floor.put(key, best);
    y = best;
    return best > -1e29f;
}

void View::night_cover_build() const {
    const auto t0 = std::chrono::steady_clock::now();
    night_cover_grid = build_grid(hi.model, false);
    const NightCover& g = night_cover_grid;
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    const double mb = double(g.tri.size() * 4 + g.keys.size() * 8 + g.first.size() * 4 + g.ids.size() * 4) / 1048576.0;
    std::fprintf(stderr, "[b3night] cover grid %s: %zu triangles, %zu cells, %.1f ms, %.1f MB\n", route.c_str(), g.tri.size() / 9,
                 g.keys.size(), ms, mb);
}

// The route's triangles in 8 m x / z cells: the units' opaque and cut-out surfaces (the cover grid: night, rain), with
// `instances` the instances' too, placed, translucent ones included (finishfollow: the line of sight)
View::NightCover View::build_grid(const b3asset::Model& m, bool instances) {
    NightCover g;
    g.built = true;
    constexpr float kCell = 8.0f;
    std::vector<std::pair<std::uint64_t, std::uint32_t>> pairs;
    for (const b3asset::DrawRange& d : m.draws) {
        int u = 0;
        const bool inst = d.transform >= 0 || d.part.find("instance") != std::string::npos;
        // (the instances' translucent ones too: tree crowns and hedges are drawn blended; the units' -- glass, fences -- not)
        if ((d.blend == b3asset::DrawRange::kBlend && !(inst && instances)) || std::sscanf(d.part.c_str(), "unit %d", &u) != 1 ||
            (inst && !instances))
            continue;
        const float* T = d.transform >= 0 && std::size_t(d.transform) < m.transforms.size() ? m.transforms[std::size_t(d.transform)].data() : nullptr;
        if (d.transform >= 0 && !T) continue;
        for (std::uint32_t i = d.first_index; i + 2 < d.first_index + d.index_count && i + 2 < m.indices.size(); i += 3) {
            float w[3][3];
            for (int c = 0; c < 3; ++c) {
                const float* p = m.vertices[m.indices[i + std::uint32_t(c)]].pos;
                for (int k = 0; k < 3; ++k) w[c][k] = T ? T[k] * p[0] + T[4 + k] * p[1] + T[8 + k] * p[2] + T[12 + k] : p[k];
            }
            float lo[2] = {1e30f, 1e30f}, hi2[2] = {-1e30f, -1e30f};
            for (int c = 0; c < 3; ++c) {
                lo[0] = std::min(lo[0], w[c][0]); hi2[0] = std::max(hi2[0], w[c][0]);
                lo[1] = std::min(lo[1], w[c][2]); hi2[1] = std::max(hi2[1], w[c][2]);
            }
            const int x0 = int(std::floor(lo[0] / kCell)), x1 = int(std::floor(hi2[0] / kCell));
            const int z0 = int(std::floor(lo[1] / kCell)), z1 = int(std::floor(hi2[1] / kCell));
            if ((x1 - x0) > 64 || (z1 - z0) > 64) continue;   // (a degenerate or huge triangle: not a ceiling)
            const std::uint32_t t = std::uint32_t(g.tri.size() / 9);
            for (int c = 0; c < 3; ++c)
                for (int k = 0; k < 3; ++k) g.tri.push_back(w[c][k]);
            for (int x = x0; x <= x1; ++x)
                for (int z = z0; z <= z1; ++z) pairs.emplace_back(night_cell_key(x, z), t);
        }
    }
    std::sort(pairs.begin(), pairs.end());
    g.ids.reserve(pairs.size());
    for (std::size_t k = 0; k < pairs.size(); ++k) {
        if (k == 0 || pairs[k].first != pairs[k - 1].first) {
            g.keys.push_back(pairs[k].first);
            g.first.push_back(std::uint32_t(g.ids.size()));
        }
        g.ids.push_back(pairs[k].second);
    }
    g.first.push_back(std::uint32_t(g.ids.size()));
    return g;
}

bool View::sight_blocked(const float a[3], const float b[3]) const {
    NightCover& g = sight_grid;
    constexpr float kCell = 8.0f;
    if (!g.built) {   // built on a worker (no hitch at the finish); until it is ready, nothing blocks
        if (!sight_job.valid()) {
            const b3asset::Model* m = &hi.model;
            const std::string r = route;
            sight_job = b3port::async_or_deferred([m, r] {   // (spawnsafe: refused, built here when first asked)
                const auto t0 = std::chrono::steady_clock::now();
                NightCover c = build_grid(*m, true);
                std::fprintf(stderr, "[finishcam] sight grid %s: %zu triangles, %zu cells, %.1f ms\n", r.c_str(), c.tri.size() / 9, c.keys.size(),
                             std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
                return c;
            });
        }
        if (!b3port::future_done(sight_job)) return false;
        g = sight_job.get();
        g.built = true;   // (an empty grid too: one job per route; reset at the next load)
    }
    if (g.tri.empty()) return false;
    const float d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    const float flat = std::sqrt(d[0] * d[0] + d[2] * d[2]);
    const int steps = std::max(1, int(std::ceil(flat / (kCell * 0.5f))));
    std::uint64_t last = ~0ull;
    for (int i = 0; i <= steps; ++i) {   // the cells under the segment (half-cell steps)
        const float f = float(i) / float(steps);
        const std::uint64_t key = night_cell_key(int(std::floor((a[0] + d[0] * f) / kCell)), int(std::floor((a[2] + d[2] * f) / kCell)));
        if (key == last) continue;
        last = key;
        const auto it = std::lower_bound(g.keys.begin(), g.keys.end(), key);
        if (it == g.keys.end() || *it != key) continue;
        const std::size_t c = std::size_t(it - g.keys.begin());
        for (std::uint32_t k = g.first[c]; k < g.first[c + 1]; ++k) {   // Moller-Trumbore, the hit within the segment
            const float* t = &g.tri[std::size_t(g.ids[k]) * 9];
            const float e1[3] = {t[3] - t[0], t[4] - t[1], t[5] - t[2]}, e2[3] = {t[6] - t[0], t[7] - t[1], t[8] - t[2]};
            const float p[3] = {d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0]};
            const float det = e1[0] * p[0] + e1[1] * p[1] + e1[2] * p[2];
            if (std::fabs(det) < 1e-8f) continue;
            const float inv = 1.0f / det;
            const float s[3] = {a[0] - t[0], a[1] - t[1], a[2] - t[2]};
            const float u = (s[0] * p[0] + s[1] * p[1] + s[2] * p[2]) * inv;
            if (u < 0.0f || u > 1.0f) continue;
            const float q[3] = {s[1] * e1[2] - s[2] * e1[1], s[2] * e1[0] - s[0] * e1[2], s[0] * e1[1] - s[1] * e1[0]};
            const float v = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) * inv;
            if (v < 0.0f || u + v > 1.0f) continue;
            const float tt = (e2[0] * q[0] + e2[1] * q[1] + e2[2] * q[2]) * inv;
            if (tt > 0.0f && tt < 1.0f) return true;
        }
    }
    return false;
}

float View::night_cover(const float pos[3], float* wide) const {
    if (room_occl_) {   // roomnight: the track showroom stands on an open road (no tunnel signal from another route's grid)
        if (wide) *wide = 0.0f;
        return 0.0f;
    }
    NightCover& g = night_cover_grid;
    constexpr float kCell = 8.0f, kRange = 40.0f;
    static const float kWide = [] { const char* e = std::getenv("B3_NIGHT_WIDE"); return e && *e ? float(std::atof(e)) : 14.0f; }();
    if (wide) *wide = 0.0f;
    if (!g.built) night_cover_build();
    if (g.tri.empty()) return 0.0f;
    const float o[3] = {pos[0], pos[1] + 1.5f, pos[2]};   // above the car's roof
    const float s35 = 0.5736f, c35 = 0.8192f;
    const float s60 = 0.8660f, c60 = 0.5f;
    int hits = 0, rays = 0, whits = 0;
    // rays 0-8: up and eight at 35 degrees off the vertical (the roof); 9-16 (nightfix, with `wide`): eight at 60 degrees,
    // which pass an open-sided overpass's edges (a deck 10-20 m wide over a street) where a tunnel's walls and roof stop them
    for (int r = 0; r < (wide ? 17 : 9); ++r) {
        // (the ring only matters where the roof rays say covered: enclosed needs a cover above 0.6, so below it skip it)
        if (r == 9 && float(hits) / 9.0f <= 0.6f) break;
        float d[3] = {0, 1, 0};
        if (r > 8) {
            const float a = float(r - 9) * 0.7853982f + 0.3926991f;
            d[0] = s60 * std::cos(a); d[1] = c60; d[2] = s60 * std::sin(a);
        } else if (r > 0) {
            const float a = float(r - 1) * 0.7853982f;
            d[0] = s35 * std::cos(a); d[1] = c35; d[2] = s35 * std::sin(a);
        }
        bool hit = false;
        float tmin = 1e30f;   // the 60-degree rays: the nearest hit (a hit counts within kWide m)
        std::pair<int, int> last{1 << 30, 0};
        for (float t = 0; t <= (r > 8 ? kWide + kCell : kRange) && !hit; t += kCell * 0.5f) {
            const std::pair<int, int> key{int(std::floor((o[0] + d[0] * t) / kCell)), int(std::floor((o[2] + d[2] * t) / kCell))};
            if (key == last) continue;
            last = key;
            const std::uint64_t ck = night_cell_key(key.first, key.second);
            const auto it = std::lower_bound(g.keys.begin(), g.keys.end(), ck);
            if (it == g.keys.end() || *it != ck) continue;
            const std::size_t c = std::size_t(it - g.keys.begin());
            for (std::uint32_t qi = g.first[c]; qi < g.first[c + 1]; ++qi) {   // Moller-Trumbore, both faces
                const std::uint32_t ti = g.ids[qi];
                const float* v = &g.tri[std::size_t(ti) * 9];
                const float e1[3] = {v[3] - v[0], v[4] - v[1], v[5] - v[2]}, e2[3] = {v[6] - v[0], v[7] - v[1], v[8] - v[2]};
                const float p[3] = {d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0]};
                const float det = e1[0] * p[0] + e1[1] * p[1] + e1[2] * p[2];
                if (std::fabs(det) < 1e-8f) continue;
                const float inv = 1.0f / det;
                const float tv[3] = {o[0] - v[0], o[1] - v[1], o[2] - v[2]};
                const float uu = (tv[0] * p[0] + tv[1] * p[1] + tv[2] * p[2]) * inv;
                if (uu < 0.0f || uu > 1.0f) continue;
                const float q[3] = {tv[1] * e1[2] - tv[2] * e1[1], tv[2] * e1[0] - tv[0] * e1[2], tv[0] * e1[1] - tv[1] * e1[0]};
                const float vv = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) * inv;
                if (vv < 0.0f || uu + vv > 1.0f) continue;
                const float th = (e2[0] * q[0] + e2[1] * q[1] + e2[2] * q[2]) * inv;
                if (r > 8) { if (th > 0.05f) tmin = std::min(tmin, th); }
                else if (th > 0.05f && th < kRange) { hit = true; break; }
            }
            if (r > 8 && tmin < kWide) hit = true;
        }
        if (r > 8) whits += hit ? 1 : 0;
        else {
            hits += hit ? 1 : 0;
            ++rays;
        }
    }
    if (wide) *wide = float(whits) / 8.0f;
    return float(hits) / float(rays);
}

std::array<std::uint8_t, 3> View::night_window_grid(const b3asset::Texture& tx) { return b3night::night_window_grid(tx); }

void View::day_fittings_reset() {
    b3port::settle(day_fittings_job);
    day_fittings_job = {};
    day_fittings.clear();
    day_route = false;
}

// A draw's night fixture tag from the fixture list: night_emissive, and for windows / shop fronts the texture's mean light
// and its grid of windows (nightlights2: a helper, for the lights file's texture lines when night comes on mid-race)
std::uint8_t View::night_tag(b3gfx::DrawItem& it, const b3asset::Texture& tx, const std::string& name, const std::vector<std::string>& list) {
    const std::uint8_t mode = b3night::fixture_tag(it, tx, name, list);   // nightlights3: shared with the editor
    b3night::window_tag(it, mode, name, night_win_looks, night_win_table);   // nightlights4: the files' windows
    if (mode == 4 || mode == 5) {
        static const bool flog = [] { const char* e = std::getenv("B3_NIGHT_FIXLOG"); return e && *e && *e != '0'; }();
        if (flog && night_texlogged.insert(name).second)   // (diagnostics: each window / shop-front texture once)
            std::fprintf(stderr, "[b3night] fixlog %s mode %d mean %d grid %d x %d%s\n", name.c_str(), int(mode), int(it.night_mean), int(it.night_cols),
                         int(it.night_rows), it.night_emissive ? "" : " (left dark)");
    }
    return mode;
}

// nightlights2: the night fixture tags again with the lights file's texture lines (night turned on after the load)
void View::night_retag() {
    const std::vector<std::string> list = night_fixture_list();
    for (b3view::Scene* sc : {&hi, &lo}) {
        const std::size_t base = sc->item_base;
        for (std::size_t i = 0; i < sc->model.draws.size() && i + base < sc->items.size(); ++i) {
            const int t = sc->model.draws[i].texture;
            if (t < 0 || std::size_t(t) >= sc->model.textures.size()) continue;
            night_tag(sc->items[i + base], sc->model.textures[std::size_t(t)], sc->model.textures[std::size_t(t)].name, list);
        }
    }
    fixtures_from_file = true;
    ++items_rev;   // mergefar: the tags changed
    night_dump("retag");   // lightsbake: B3_NIGHT_DUMP
}

// lightsbake (the proof that the built-in lights resolve as the editor's files do): B3_NIGHT_DUMP=<file> -- at each night
// tagging of a route, every texture's night tags as its draws carry them (the mode, grid, lit share, level, seed, tint, its
// windows' and signs' places in the table, the night opacity), the window table's hash, and the layers read, appended
void View::night_dump(const char* when) {
    static const char* const path = std::getenv("B3_NIGHT_DUMP");
    if (!path || !*path) return;
    std::FILE* f = std::fopen(path, "a");
    if (!f) return;
    std::uint64_t h = 1469598103934665603ull;   // FNV-1a over the window table
    for (const std::vector<std::uint8_t>* v : {&night_win_table.keys, &night_win_table.vals, &night_win_table.rects})
        for (const std::uint8_t b : *v) h = (h ^ b) * 1099511628211ull;
    std::fprintf(f, "route %s (%s): window table %016llx, %d slots, %d rect texels, %zu looks\n", route.c_str(), when,
                 static_cast<unsigned long long>(h), night_win_table.slots, night_win_table.rect_count, night_win_looks.size());
    for (const std::string& p : lights_paths) std::fprintf(f, "  layer %s\n", p.c_str());
    std::map<std::string, std::string> tex;
    for (b3view::Scene* sc : {&hi, &lo}) {
        const std::size_t base = sc->item_base;
        for (std::size_t i = 0; i < sc->model.draws.size() && i + base < sc->items.size(); ++i) {
            const int t = sc->model.draws[i].texture;
            if (t < 0 || std::size_t(t) >= sc->model.textures.size()) continue;
            const std::string& name = sc->model.textures[std::size_t(t)].name;
            if (tex.count(name)) continue;
            const b3gfx::DrawItem& it = sc->items[i + base];
            char b[256];
            std::snprintf(b, sizeof b, "mode %d mean %d grid %dx%d lit %d level %d seed %d tint %d rgb %d,%d,%d win %d rects %u+%d signs %d/%d alpha %d",
                          int(it.night_emissive), int(it.night_mean), int(it.night_cols), int(it.night_rows), int(it.night_lit), int(it.night_level),
                          int(it.night_seed), int(it.night_tint), int(it.night_tint_rgb[0]), int(it.night_tint_rgb[1]), int(it.night_tint_rgb[2]),
                          int(it.night_win), it.night_rect_first, int(it.night_rect_count), int(it.night_sign_count), int(it.night_sign_level),
                          int(it.night_alpha));
            tex[name] = b;
        }
    }
    for (const auto& [n, v] : tex) std::fprintf(f, "  %s: %s\n", n.c_str(), v.c_str());
    std::fclose(f);
}

// nightlights2: the place's lights files (layered: the port's, the mods', the player's), read once per route (with the
// night lights: never by day)
void View::lights_file_load() const {
    if (lights_read) return;
    lights_read = true;
    lights_files.clear();
    lights_paths.clear();
    {   // lightshare: the region's other places' texture lines, the lowest layer
        std::vector<std::string> from;
        b3night::LightsFile sh = b3night::shared_texture_lines(route, {}, &from);
        for (const std::string& f : from) std::fprintf(stderr, "[b3night] shared textures from %s\n", f.c_str());
        if (!sh.lines.empty()) {
            lights_files.push_back(std::move(sh));
            lights_paths.push_back(b3night::kSharedLayerPath);
        }
    }
    for (const std::string& path : b3night::find_lights_files(route)) {
        std::string text, why;
        b3night::LightsFile f;
        if (!b3night::read_text(path, text, &why)) {
            std::fprintf(stderr, "[b3night] lights file %s: %s\n", path.c_str(), why.c_str());
            continue;
        }
        if (!b3night::parse_lights(text, f)) {
            std::fprintf(stderr, "[b3night] lights file %s: not a lights file\n", path.c_str());
            continue;
        }
        for (const std::string& e : f.errors) std::fprintf(stderr, "[b3night] lights file %s: %s\n", path.c_str(), e.c_str());
        if (f.version > b3night::kLightsVersion)
            std::fprintf(stderr, "[b3night] lights file %s: made for a newer port (b3lights %d): read as far as understood\n", path.c_str(), f.version);
        lights_files.push_back(std::move(f));
        lights_paths.push_back(path);
    }
    // nightlights5: the distant lamps' look (the last farglow line of the layers)
    night_far = b3night::FarGlow{};
    for (const b3night::LightsFile& f : lights_files) b3night::apply_far_glow(f, b3night::route_version(route), night_far);
    // nightlights4: the windows' looks (the last layer's per key) and the cells by hand, as the emissive pass' table
    night_win_looks.clear();
    std::vector<const b3night::LightsFile*> ptrs;
    for (const b3night::LightsFile& f : lights_files) {
        b3night::apply_window_looks(f, b3night::route_version(route), night_win_looks);
        ptrs.push_back(&f);
    }
    {   // autowin (2026-12-14): a windows facade with no rectangles in the files takes the panes found in its SD texture,
        // when clear (night_lights.h add_auto_windows); else dark (B3_NIGHT_AUTOWIN 1: its grid as before)
        std::vector<const b3asset::Texture*> tex;
        for (const b3view::Scene* sc : {&hi, &lo})
            for (const b3asset::Texture& t : sc->model.textures) tex.push_back(&t);
        static const int mode = b3night::autowin_mode(std::getenv("B3_NIGHT_AUTOWIN"));
        if (mode > 0)
            if (const int n = b3night::add_auto_windows(tex, night_fixture_list(false), night_win_looks, mode == 2))
                std::fprintf(stderr, "[b3night] windows found in %d facade textures (autowin)\n", n);
    }
    b3night::build_window_table(ptrs, b3night::route_version(route), night_win_table);
    b3night::tint_lamp_heads(b3night::route_region(route), night_win_looks);   // headtint
    b3night::add_window_rects(night_win_looks, night_win_table);   // nightlights6
    if (night_win_table.dropped)
        std::fprintf(stderr, "[b3night] lights files: %d windows set by hand left out (the table is full)\n", night_win_table.dropped);
    night_win_dirty = true;
}

// the region's fixture table with the lights file's texture lines (B3_NIGHT_FIXTURES: that list instead)
std::vector<std::string> View::night_fixture_list(bool diagnostics) const {
    std::vector<std::string> list = night_fixture_names(route_region(route));
    if (const char* e = std::getenv("B3_NIGHT_FIXTURES"); diagnostics && e && *e) {   // (finding the names: this list instead, any region)
        list.clear();
        for (const char* p = e; *p;) {
            const char* c = std::strchr(p, ',');
            list.emplace_back(p, c ? std::size_t(c - p) : std::strlen(p));
            if (!c) break;
            p = c + 1;
        }
        return list;
    }
    lights_file_load();
    for (const b3night::LightsFile& f : lights_files) b3night::apply_fixture_lines(f, b3night::route_version(route), list);   // (layered)
    return list;
}

void View::night_fixtures_load() {
    night_cover_grid = NightCover{};
    b3port::settle(sight_job);   // finishfollow: (it reads the route's model)
    sight_job = {};
    sight_grid = NightCover{};
    // at the load, not on the first night frame (else built when night is turned on); todrace: the race's own choice too
    rain_roof.clear();
    rain_floor.clear();
    rain_dry_built = false;
    if (night_at_load() || rain_at_load()) night_cover_build();   // (weather: the rain's roofs too)
    if (rain_at_load()) rain_dry_build();
    // street lights: the lamps (3-17 ms) when the race is at night or $B3_NIGHT is set; else on the first night frame
    // (night turned on mid-race), so a day race's load pays nothing
    night_streets.clear();
    night_boards.clear();
    night_glows.clear();
    night_streets_loaded = false;
    lights_read = false;          // nightlights2: the place's lights file, read again with the night lights
    fixtures_from_file = night_at_load() || night_env_set();   // (the tags below take the file's lines then)
    night_strips.clear();
    night_rects.clear();
    day_fittings_reset();   // TUNNEL LIGHTS (§35.4): built on a worker below, when the route has fittings
    glow_masks.clear();     // xboxglow
    if (night_at_load() || night_env_set()) night_street_load();
    night_texinfo.clear();
    night_texlogged.clear();
    // nightlights2: with the lights file's texture lines when the race is at night (else, if it has any, night_retag on
    // the first night frame: a day race reads no file)
    std::vector<std::string> list;
    if (night_at_load() || night_env_set()) {
        list = night_fixture_list();
        fixtures_from_file = true;
    } else {
        list = night_fixture_names(route_region(route));
        if (const char* e = std::getenv("B3_NIGHT_FIXTURES"); e && *e) list = night_fixture_list();
    }
    for (b3view::Scene* sc : {&hi, &lo}) {
        const std::size_t base = sc->item_base;
        for (std::size_t i = 0; i < sc->model.draws.size() && i + base < sc->items.size(); ++i) {
            const int t = sc->model.draws[i].texture;
            if (t < 0 || std::size_t(t) >= sc->model.textures.size()) continue;
            const std::string& name = sc->model.textures[std::size_t(t)].name;
            // a name ending in '*': the whole texture glows (a backlit panel); in '+': a billboard lit by its floodlights
            // (nightfix: the whole board, warm); else its bright texels only
            b3gfx::DrawItem& it = sc->items[i + base];
            const std::uint8_t mode = night_tag(it, sc->model.textures[std::size_t(t)], name, list);
            // TUNNEL LIGHTS (§35.4; drawn only when on): 1 a tunnel's fitting, 2 another lamp (xboxglow: its glow mask only;
            // no day glow since Xbox all lamps was withdrawn)
            it.day_glow = night_tunnel_fitting(route_region(route), name) ? 1 : xbox_lamp(name) ? 2 : 0;
            if (it.day_glow || mode == 1) {   // xboxglow (§35.5): the glow mask, once per texture
                const b3gfx::TextureId tid = std::size_t(t) < sc->textures.size() ? sc->textures[std::size_t(t)] : b3gfx::kNone;
                auto gm = glow_masks.find(tid);
                if (gm == glow_masks.end() || tid == b3gfx::kNone)
                    gm = glow_masks.insert_or_assign(tid, glow_mask_of(sc->model.textures[std::size_t(t)])).first;
                it.glow_mask = gm->second;
            }
            if (it.day_glow == 1) day_route = true;
        }
    }
    night_dump("load");   // lightsbake: B3_NIGHT_DUMP
    if (day_route)   // TUNNEL LIGHTS (§35.4): the fittings' places for the day halos, on a worker (reads hi.model only)
        day_fittings_job = b3port::async_or_deferred([this] {   // (spawnsafe: refused, built when first needed)
            std::vector<NightStreet> v;
            night_lamps_build(true, v);
            return v;
        });
    // (diagnostics: $B3_NIGHT_LAMPSCAN=1 counts the lamps a street-light pass would find: the triangles of every lamp-like
    // texture name, their centres clustered within 2 m, per texture)
    if (const char* ls = std::getenv("B3_NIGHT_LAMPSCAN"); ls && *ls && *ls != '0') {
        const b3asset::Model& m = hi.model;
        std::map<std::string, std::vector<std::array<float, 3>>> pts;
        for (const b3asset::DrawRange& d : m.draws) {
            if (d.texture < 0 || std::size_t(d.texture) >= m.textures.size()) continue;
            std::string name = m.textures[std::size_t(d.texture)].name, low = name;
            for (char& c : low) c = char(std::tolower(static_cast<unsigned char>(c)));
            if (low.find("lamp") == std::string::npos && low.find("light") == std::string::npos && low.find("lght") == std::string::npos &&
                low.find("lpst") == std::string::npos && low.find("lite") == std::string::npos && low.find("lantern") == std::string::npos)
                continue;
            const float* T = d.transform >= 0 && std::size_t(d.transform) < m.transforms.size() ? m.transforms[std::size_t(d.transform)].data() : nullptr;
            for (std::uint32_t i = d.first_index; i + 2 < d.first_index + d.index_count && i + 2 < m.indices.size(); i += 3) {
                float c[3] = {0, 0, 0};
                for (int v = 0; v < 3; ++v)
                    for (int k = 0; k < 3; ++k) c[k] += m.vertices[m.indices[i + std::uint32_t(v)]].pos[k] / 3.0f;
                std::array<float, 3> w{c[0], c[1], c[2]};
                if (T) for (int k = 0; k < 3; ++k) w[std::size_t(k)] = T[k] * c[0] + T[4 + k] * c[1] + T[8 + k] * c[2] + T[12 + k];
                pts[name].push_back(w);
            }
        }
        for (const auto& [name, v] : pts) {
            std::vector<std::array<float, 3>> cl;
            for (const auto& p : v) {
                bool found = false;
                for (const auto& c : cl)
                    if ((p[0] - c[0]) * (p[0] - c[0]) + (p[1] - c[1]) * (p[1] - c[1]) + (p[2] - c[2]) * (p[2] - c[2]) < 4.0f) { found = true; break; }
                if (!found) cl.push_back(p);
            }
            std::fprintf(stderr, "[b3night] lampscan %s tex %s triangles %zu lamps %zu\n", route_region(route).c_str(), name.c_str(), v.size(), cl.size());
        }
    }
    const char* e = std::getenv("B3_NIGHT_TEXLOG");
    if (!(e && *e && *e != '0')) return;
    for (const b3view::Scene* sc : {&hi, &lo})
        for (std::size_t t = 0; t < sc->model.textures.size() && t < sc->textures.size(); ++t) {
            const b3asset::Texture& tx = sc->model.textures[t];
            const std::vector<b3asset::Image>& lv = !tx.original.empty() ? tx.original : tx.levels;
            NightTex ni;
            ni.name = tx.name;
            if (!lv.empty() && !lv[0].rgba.empty()) {
                const std::vector<std::uint8_t>& px = lv[0].rgba;
                double lum = 0, sat = 0, bright = 0;
                const std::size_t n = px.size() / 4;
                for (std::size_t k = 0; k < n; ++k) {
                    const float r = px[4 * k] / 255.0f, g = px[4 * k + 1] / 255.0f, b = px[4 * k + 2] / 255.0f;
                    const float l = 0.299f * r + 0.587f * g + 0.114f * b;
                    const float mx = std::max({r, g, b}), mn = std::min({r, g, b});
                    const float st = mx > 1e-3f ? (mx - mn) / mx : 0.0f;
                    lum += l;
                    sat += st;
                    if (l > 0.6f && st < 0.3f) bright += 1;
                }
                if (n) { ni.lum = float(lum / double(n)); ni.sat = float(sat / double(n)); ni.bright = float(bright / double(n)); }
            }
            night_texinfo[sc->textures[t]] = ni;
        }
}

void View::night_texlog(const std::vector<b3gfx::DrawItem>& out, std::size_t first) const {
    static const bool all = [] { const char* e = std::getenv("B3_NIGHT_TEXLOG"); return e && *e == '2'; }();   // 2: every texture drawn
    if (!all && night_tunnel.enclosed <= 0.5f) return;
    for (std::size_t i = first; i < out.size(); ++i) {
        const auto it = night_texinfo.find(out[i].texture);
        if (it == night_texinfo.end() || !night_texlogged.insert(it->second.name).second) continue;
        std::fprintf(stderr, "[b3night] texlog %s tex %s lum %.3f sat %.3f bright %.3f enclosed %.2f\n", route_region(route).c_str(),
                     it->second.name.c_str(), double(it->second.lum), double(it->second.sat), double(it->second.bright), double(night_tunnel.enclosed));
    }
}

// nightlights (§17.2): the tunnel signal. The view's car (the players' car nearest the camera, within 80 m, with its 9
// SH coefficients) and its sky_open (carscene.cpp: the upward share of its irradiance, ~1 open, ~0.2 in a tunnel);
// enclosed = the rays' cover (night_cover: the logs showed sky_open alone also low under a shop's arcade on an open
// street) x the 60-degree ring's (nightfix: an open-sided deck is not a tunnel), cast while sky_open < 0.6, smoothed
// exponentially over tau seconds of the world clock (a jump or
// the first frame takes it at once). $B3_NIGHT_SKYLOG=1 logs it each frame (the numbers were set from such logs).
void View::night_tunnel_frame(const Frame& f, b3gfx::FrameParams& fp) const {
    b3gfx::FrameParams::Night& n = fp.night;
    n.tunnel[0] = std::clamp(night.tunnel[3], 0.0f, 1.0f);
    n.tunnel[1] = std::max(night.tunnel[4], 0.0f);
    n.tunnel[2] = std::max(night.tunnel[5], n.tunnel[1] + 1.0f);
    const float* eye = f.cam.m.r[3];
    const Vehicle* car = nullptr;
    float best = 80.0f * 80.0f;
    for (const Vehicle& v : f.vehicles) {
        if (v.player < 0 || v.sh_count < 9 || v.kind != VehicleKind::kRaceCar) continue;
        float d = 0;
        for (int k = 0; k < 3; ++k) d += (v.main.r[3][k] - eye[k]) * (v.main.r[3][k] - eye[k]);
        if (d < best) { best = d; car = &v; }
    }
    const float sky_open = car && car->sh[0] > 1e-3f ? std::clamp((car->sh[1] / car->sh[0] - 0.15f) / 0.35f, 0.0f, 1.0f) : 1.0f;
    const float lo = night.tunnel[0], hi = std::max(night.tunnel[1], night.tunnel[0] + 1e-3f);
    const float u = std::clamp((sky_open - lo) / (hi - lo), 0.0f, 1.0f);
    // the second signal (the logs: the car's sky_open alone also drops to 0.05 under a shop's arcade on an open street,
    // EU/P1_V2): the share of the rays from the car that hit the track's geometry, at least 7 of 9 for a tunnel.
    // nightfix: sky_open only gates the rays (below 0.6); the value is the geometry's: the roof rays x the 60-degree ring
    // (hits within 14 m, at least 7 of 8 for a tunnel). The logs (AS/C2_V1): in HK's tunnel sky_open jumps 0..0.37 from
    // frame to frame (the tunnel's light pulsed 0.47..0.85 with it) while cover and the ring stay at 1; under the
    // open-sided lattice deck before it the roof rays flicker 0.22..0.67 and the ring holds 0.38..0.62: night, steadily.
    float wide = 0.0f;
    const auto rt0 = std::chrono::steady_clock::now();
    const float cover = car && sky_open < 0.6f ? night_cover(car->main.r[3], &wide) : 0.0f;
    const double rays_us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - rt0).count();
    const float cu = std::clamp((cover - 0.6f) / 0.3f, 0.0f, 1.0f);
    const float wu = std::clamp((wide - 0.75f) / 0.2f, 0.0f, 1.0f);
    const float target = cu * cu * (3.0f - 2.0f * cu) * wu * wu * (3.0f - 2.0f * wu);
    (void)u;
    NightTunnel& t = night_tunnel;
    const float dt = f.fx.now - t.now;
    if (!t.valid || dt < 0.0f || dt > 1.0f) t.enclosed = target;
    else if (dt > 0.0f) t.enclosed += (target - t.enclosed) * (1.0f - std::exp(-dt / std::max(night.tunnel[2], 0.01f)));
    t.now = f.fx.now;
    t.valid = true;
    n.enclosed = n.tunnel[0] > 0 ? t.enclosed : 0.0f;
    static const bool log = [] { const char* e = std::getenv("B3_NIGHT_SKYLOG"); return e && *e && *e != '0'; }();
    if (log)
        std::fprintf(stderr, "[b3night] skylog tick %u now %.3f car %s pos %.1f %.1f %.1f sky_open %.3f enclosed %.3f lamps %d cover %.2f wide %.2f rays_us %.1f\n",
                     unsigned(f.tick), double(f.fx.now), car ? (car->player == 0 ? "p1" : "p2") : "-", car ? double(car->main.r[3][0]) : 0.0,
                     car ? double(car->main.r[3][1]) : 0.0, car ? double(car->main.r[3][2]) : 0.0, double(sky_open), double(n.enclosed), n.lamps, double(cover), double(wide), rays_us);
}

// SUN SHADOWS (remaster-features §20): the box's half side and depth (m), how far ahead of the car its centre sits (m),
// the lowest light used (degrees: under 5 nothing is cast; below 12 the light is raised to 12, so the shadows stay a
// few metres long at sunset) and the darkening at full shadow by a bright key light
constexpr float kSunBoxHalf = 30.0f, kSunBoxDepth = 80.0f, kSunBoxAhead = 10.0f, kSunMinElev = 5.0f, kSunLowElev = 12.0f;
constexpr float kSunShadowDark = 0.62f;   // the colour x 0.38 at full shadow: about as dark as the track's baked shadows

// the share of sky a vehicle sees (b3view's car scene: CarParams::sky_open), from its SH or, for traffic and wrecks
// (L00 only), the nearest race car's
static float vehicle_sky_open(const Vehicle& v, const std::vector<Vehicle>& all) {
    const Vehicle* s = &v;
    if (v.sh_count < 9) {
        float best = 1e30f;
        s = nullptr;
        for (const auto& u : all) {
            if (u.sh_count < 9 || !(u.sh[0] > 0)) continue;
            float d2 = 0;
            for (int k = 0; k < 3; ++k) d2 += (u.main.r[3][k] - v.main.r[3][k]) * (u.main.r[3][k] - v.main.r[3][k]);
            if (d2 < best) { best = d2; s = &u; }
        }
        if (!s) return 1.0f;
    }
    return s->sh[0] > 1e-3f ? std::clamp((s->sh[1] / s->sh[0] - 0.15f) / 0.35f, 0.0f, 1.0f) : 1.0f;
}

bool View::sun_shadow_box(const Frame& f, const float to_light[3], b3gfx::FrameParams::SunShadow& out) const {
    if (!sun_shadows || !f.cam.valid) return false;
    float L[3] = {to_light[0], to_light[1], to_light[2]};
    const float ll = std::sqrt(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]);
    if (!(ll > 1e-6f)) return false;
    for (float& c : L) c /= ll;
    const float deg = 3.14159265f / 180.0f;
    if (std::asin(std::clamp(L[1], -1.0f, 1.0f)) < kSunMinElev * deg) return false;
    if (std::asin(std::clamp(L[1], -1.0f, 1.0f)) < kSunLowElev * deg) {   // the bearing kept, raised to 12 degrees
        const float h = std::sqrt(L[0] * L[0] + L[2] * L[2]);
        L[0] = std::cos(kSunLowElev * deg) * L[0] / h;
        L[2] = std::cos(kSunLowElev * deg) * L[2] / h;
        L[1] = std::sin(kSunLowElev * deg);
    }
    // the view's car: the env map's (the game follows it), else the race car nearest to a point just ahead of the camera
    const Vehicle* car = nullptr;
    if (f.env_car != 0)
        for (const Vehicle& v : f.vehicles) if (v.kind == VehicleKind::kRaceCar && v.id == f.env_car) car = &v;
    if (!car) {
        float best = 1e30f;
        const float* e = f.cam.m.r[3];
        const float* a = f.cam.m.r[2];
        for (const Vehicle& v : f.vehicles) {
            if (v.kind != VehicleKind::kRaceCar) continue;
            float d2 = 0;
            for (int k = 0; k < 3; ++k) d2 += (v.main.r[3][k] - e[k] - 6.0f * a[k]) * (v.main.r[3][k] - e[k] - 6.0f * a[k]);
            if (d2 < best) { best = d2; car = &v; }
        }
        if (!car || best > 40.0f * 40.0f) return false;
    }
    // the centre a little ahead: along the camera's view (a free camera, photo mode: the car's own heading, so turning the
    // camera does not move the shadows)
    const float* fw = free_view ? car->main.r[2] : f.cam.m.r[2];
    const float fl = std::sqrt(fw[0] * fw[0] + fw[2] * fw[2]);
    float c[3] = {car->main.r[3][0], car->main.r[3][1], car->main.r[3][2]};
    if (fl > 1e-4f) { c[0] += kSunBoxAhead * fw[0] / fl; c[2] += kSunBoxAhead * fw[2] / fl; }
    // the light's frame: R, U across the map, L towards the light
    const bool high = std::fabs(L[1]) > 0.99f;   // (the sun overhead: +Z as the reference instead of +Y)
    const float ref[3] = {0.0f, high ? 0.0f : 1.0f, high ? 1.0f : 0.0f};
    float R[3] = {ref[1] * L[2] - ref[2] * L[1], ref[2] * L[0] - ref[0] * L[2], ref[0] * L[1] - ref[1] * L[0]};
    const float rl = std::sqrt(R[0] * R[0] + R[1] * R[1] + R[2] * R[2]);
    for (float& x : R) x /= rl;
    const float U[3] = {L[1] * R[2] - L[2] * R[1], L[2] * R[0] - L[0] * R[2], L[0] * R[1] - L[1] * R[0]};
    // the centre snapped to whole texels across the map, so the shadows' edges do not crawl as the box moves
    const int side = std::clamp(sun_shadow_size, 256, 4096);
    const float texel = 2.0f * kSunBoxHalf / float(side);
    const float cx = std::floor((R[0] * c[0] + R[1] * c[1] + R[2] * c[2]) / texel + 0.5f) * texel;
    const float cy = std::floor((U[0] * c[0] + U[1] * c[1] + U[2] * c[2]) / texel + 0.5f) * texel;
    const float cz = L[0] * c[0] + L[1] * c[1] + L[2] * c[2];
    const float h = kSunBoxHalf, zr = 0.5f * kSunBoxDepth;
    float* m = out.view_proj;   // column-major: x = (p.R - cx) / h, y = (p.U - cy) / h, z = (cz + zr - p.L) / (2 zr)
    for (int k = 0; k < 16; ++k) m[k] = 0.0f;
    for (int k = 0; k < 3; ++k) {
        m[4 * k + 0] = R[k] / h;
        m[4 * k + 1] = U[k] / h;
        m[4 * k + 2] = -L[k] / (2.0f * zr);
    }
    m[12] = -cx / h;
    m[13] = -cy / h;
    m[14] = (cz + zr) / (2.0f * zr);
    m[15] = 1.0f;
    static const bool trace = std::getenv("B3_SUN_SHADOW_TRACE") != nullptr;   // diagnostics: the view car's sky share by tick
    static std::size_t trace_tick = ~std::size_t(0);
    if (trace && f.tick != trace_tick) {
        trace_tick = f.tick;
        std::printf("[b3sun] tick %zu car %08x at (%.1f %.1f %.1f) sky_open %.2f light (%.2f %.2f %.2f)\n", f.tick, unsigned(car->id),
                    car->main.r[3][0], car->main.r[3][1], car->main.r[3][2], vehicle_sky_open(*car, f.vehicles), L[0], L[1], L[2]);
    }
    out.on = true;
    out.props = prop_shadows;   // propshadow1
    out.depth = kSunBoxDepth;
    out.rise = L[1];
    out.size = side;
    out.filter = sun_shadow_filter;
    return true;
}

// weather (§38): by day in the rain the sky dome and the backdrops (whose pictures carry the painted sky and its clouds)
// pulled towards the overcast's grey before the grade desaturates them (they write depth, so the grade takes them as world)
void View::rain_sky_tint(const Frame& f, b3gfx::DrawItem& it) const {
    if (!rain_on(f) || night_on(f)) return;
    it.overcast = weather_look.sky_grey;
}

// weather (§38): each opaque track draw's share under a roof (DrawItem::dry), from up to 24 of its triangles' centres
// (rain_sheltered: the cover grid, cached), once per route: its road stays that much dry in the rain
void View::rain_dry_build() {
    rain_dry_built = true;
    const auto t0 = std::chrono::steady_clock::now();
    std::size_t n = 0;
    for (b3view::Scene* sc : {&hi, &lo}) {
        const b3asset::Model& m = sc->model;
        for (std::size_t i = 0; i < m.draws.size() && i + sc->item_base < sc->items.size(); ++i) {
            const b3asset::DrawRange& d = m.draws[i];
            if (d.blend == b3asset::DrawRange::kBlend || d.index_count < 3) continue;
            const float* T = d.transform >= 0 && std::size_t(d.transform) < m.transforms.size() ? m.transforms[std::size_t(d.transform)].data() : nullptr;
            const std::uint32_t tris = d.index_count / 3, step = std::max<std::uint32_t>(1, tris / 24);
            int under = 0, seen = 0;
            for (std::uint32_t k = 0; k < tris && seen < 24; k += step) {
                const std::uint32_t i0 = d.first_index + 3 * k;
                if (i0 + 2 >= m.indices.size()) break;
                if (m.indices[i0] >= m.vertices.size() || m.indices[i0 + 1] >= m.vertices.size() || m.indices[i0 + 2] >= m.vertices.size())
                    continue;   // (as the other track readers: an index past the vertices)
                float c[3] = {0, 0, 0};
                for (int v = 0; v < 3; ++v) {
                    const float* p = m.vertices[m.indices[i0 + std::uint32_t(v)]].pos;
                    for (int a = 0; a < 3; ++a) c[a] += (T ? T[a] * p[0] + T[4 + a] * p[1] + T[8 + a] * p[2] + T[12 + a] : p[a]) / 3.0f;
                }
                c[1] += 0.6f;   // (above the surface itself)
                under += rain_sheltered(c) ? 1 : 0;
                ++seen;
            }
            sc->items[i + sc->item_base].dry = seen ? float(under) / float(seen) : 0.0f;
            ++items_rev;   // mergefar
            if (under) ++n;
        }
    }
    std::fprintf(stderr, "[b3rain] dry draws %s: %zu under a roof, %.1f ms\n", route.c_str(), n,
                 std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
}

// roadrefl: how far a light lies outside the picture for the screen-space reflections (0: well inside, 1: above its
// top or behind the camera; the light's height in the view against the view window's, faded in over the top 10 %)
float View::road_refl_offscreen(const Camera& cam, const float p[3]) {
    const float* e = cam.m.r[3];
    const float d[3] = {p[0] - e[0], p[1] - e[1], p[2] - e[2]};
    const float z = d[0] * cam.m.r[2][0] + d[1] * cam.m.r[2][1] + d[2] * cam.m.r[2][2];
    if (z < 0.5f || cam.half_h <= 0) return 1.0f;
    const float y = (d[0] * cam.m.r[1][0] + d[1] * cam.m.r[1][1] + d[2] * cam.m.r[1][2]) / (z * cam.half_h);
    const float t = std::clamp((y - 0.85f) / 0.2f, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// roadrefl: ROAD REFLECTIONS (FrameParams::RoadRefl): the level, the rain's ripples' clock; the strengths from the
// environment while it is tuned ($B3_ROAD_REFL_DRY, _WET; $B3_ROAD_REFL_DEBUG=1 the mask / hits in false colour)
void View::road_refl_frame(const Frame& f, b3gfx::FrameParams& fp) const {
    fp.road_refl = b3gfx::FrameParams::RoadRefl{};
    if (road_refl <= 0) return;
    static const float dry = [] { const char* e = std::getenv("B3_ROAD_REFL_DRY"); return e && *e ? float(std::atof(e)) : b3gfx::FrameParams::RoadRefl{}.dry; }();
    static const float wet = [] { const char* e = std::getenv("B3_ROAD_REFL_WET"); return e && *e ? float(std::atof(e)) : b3gfx::FrameParams::RoadRefl{}.wet; }();
    static const int debug = [] { const char* e = std::getenv("B3_ROAD_REFL_DEBUG"); return e && *e ? std::clamp(std::atoi(e), 0, 2) : 0; }();
    fp.road_refl.level = road_refl;
    fp.road_refl.dry = dry;
    static const float dmax = [] { const char* e = std::getenv("B3_ROAD_REFL_DRY_MAX"); return e && *e ? float(std::atof(e)) : b3gfx::FrameParams::RoadRefl{}.dry_max; }();
    fp.road_refl.dry_max = dmax;
    fp.road_refl.wet = wet;
    fp.road_refl.time = float(std::fmod((double(f.tick) + double(f.alpha)) / 29.97, 3600.0));
    fp.road_refl.debug = debug;
    static const float bd = [] { const char* e = std::getenv("B3_ROAD_REFL_BOOST"); return e && *e ? float(std::atof(e)) : -1.0f; }();
    static const float bn = [] { const char* e = std::getenv("B3_ROAD_REFL_BOOST_NIGHT"); return e && *e ? float(std::atof(e)) : -1.0f; }();
    if (bd >= 0) fp.road_refl.boost_day = bd;
    if (bn >= 0) fp.road_refl.boost_night = bn;
}

// weather (§38): the followed race car's speed along its heading (m/s; its wheels, VehicleParams +0x4E8 x ~0.33 m) and
// that heading: the nearest race car with its parts captured within 15 m of the camera; 0 none
float View::follow_speed(const Frame& f, float dir[3]) const {
    const float* eye = f.cam.m.r[3];
    float best = 15.0f * 15.0f, speed = 0.0f;
    for (int k = 0; k < 3; ++k) dir[k] = 0.0f;
    for (const Vehicle& v : f.vehicles) {
        if (!v.parts || v.kind != VehicleKind::kRaceCar) continue;
        float d2 = 0, ws = 0;
        for (int k = 0; k < 3; ++k) d2 += (v.main.r[3][k] - eye[k]) * (v.main.r[3][k] - eye[k]);
        if (d2 >= best) continue;
        best = d2;
        for (int j = 0; j < std::min(v.nwheel, 6); ++j) ws = std::max(ws, std::fabs(v.wheel_speed[j]) * 0.33f);
        speed = ws;
        for (int k = 0; k < 3; ++k) dir[k] = v.main.r[2][k];
    }
    return speed;
}

// weather (§38): the lens drops (rain.h lens_drops) on the race's own views, not a free camera (photo mode); fewer and
// none inside a tunnel (`enclosed`)
void View::lens_drops_frame(const Frame& f, b3gfx::FrameParams& fp, float enclosed, float aspect_in) const {
    fp.drops = b3gfx::FrameParams::Drops{};
    if (free_view || !lens_drops_on) return;
    float dir[3];
    const float speed = follow_speed(f, dir);
    const float aspect = aspect_in > 0.1f ? aspect_in : 4.0f / 3.0f;
    fp.drops.aspect = aspect;
    const double t = (double(f.tick) + double(f.alpha)) / 29.97;
    fp.drops.count = lens_drops(t, 1.0f - std::clamp(enclosed, 0.0f, 1.0f), speed, aspect, fp.drops.drop, b3gfx::FrameParams::Drops::kMax,
                                rain_amount(rain_strength_now()).drops);
}

// weather (§38, rain_audio.h): the rain's sound follows the race on screen: on while it rains and the race's clock runs
// (the in-game pause stops it: VBlanks and pushes go on), the followed car's speed, the tunnel's share (rain_frame's
// signal); the volume: RAIN VOLUME (View::rain_volume, 0..2; $B3_RAIN_VOLUME 0-200 wins) x the game's EFFECTS volume
// (NativeAudio, from native_play)
float View::rain_audio_volume() const {   // rainfe: RAIN VOLUME as the sound takes it ($B3_RAIN_VOLUME 0-200 wins)
    static const float env = [] { const char* e = std::getenv("B3_RAIN_VOLUME"); return e && *e ? std::clamp(float(std::atof(e)) / 100.0f, 0.0f, 2.0f) : -1.0f; }();
    return env >= 0.0f ? env : std::clamp(rain_volume, 0.0f, 2.0f);
}

void View::rain_audio_frame(const Frame& f, const b3gfx::FrameParams& fp) const {
    const float volume = rain_audio_volume() * (rain_on(f) ? rain_amount(rain_strength_now()).sound : 1.0f);   // rainwet: RAIN STRENGTH
    const auto wall = std::chrono::steady_clock::now();
    if (f.fx.now != rain_clock_now) {
        rain_clock_now = f.fx.now;
        rain_clock_wall = wall;
    }
    const bool running = std::chrono::duration<double>(wall - rain_clock_wall).count() < 0.3;
    float dir[3];
    const float speed = rain_on(f) ? follow_speed(f, dir) : 0.0f;
    // the tunnel's share, or under a bridge / overpass (the camera's cover) most of it: the bed muffled, no drips
    const float enclosed = std::clamp(std::max(fp.night.enclosed, 0.7f * (rain_on(f) ? rain_cover.v : 0.0f)), 0.0f, 1.0f);
    const PhotoMode& pm = PhotoMode::instance();   // rainpause: the pause menu (native_play's, b3r_set_paused), photo mode
    const bool on = RainAudio::sounding(rain_on(f), running, pm.game_paused(), pm.active());
    NativeAudio::instance().set_rain(on, speed, enclosed, volume);
    static const bool log = [] { const char* e = std::getenv("B3_RAIN_AUDIO_LOG"); return e && *e && *e != '0'; }();
    const float state[3] = {on ? 1.0f : 0.0f, rain_cover.v, enclosed};
    if (log && (state[0] != rain_log_last[0] || std::fabs(state[1] - rain_log_last[1]) > 0.1f || std::fabs(state[2] - rain_log_last[2]) > 0.1f ||
                (state[1] == 0.0f) != (rain_log_last[1] == 0.0f))) {
        std::memcpy(rain_log_last, state, sizeof state);
        std::fprintf(stderr, "[b3rain] audio tick %zu: %s, cover %.2f, tunnel %.2f, enclosed %.2f (bed %.0f %%, drips %.0f %%), speed %.0f m/s\n", f.tick,
                     on ? "on" : "off", double(rain_cover.v), double(fp.night.enclosed), double(enclosed), on ? 100.0 * (1.0 - 0.45 * double(enclosed)) : 0.0,
                     on ? 100.0 * (1.0 - double(enclosed)) : 0.0, double(speed));
    }
}

// weather (§38): the camera's cover: five vertical rays (the camera and 3 m round it, 0.5 m above) against the cover grid
// (rain_sheltered, cached per 2 m cell), smoothed: ~0.3 s to cover, ~0.5 s back out
float View::rain_cover_frame(const Frame& f) const {
    const float* eye = f.cam.m.r[3];
    static const float off[5][2] = {{0, 0}, {3, 0}, {-3, 0}, {0, 3}, {0, -3}};
    int hits = 0;
    for (const auto& o : off) {
        const float p[3] = {eye[0] + o[0], eye[1] + 0.5f, eye[2] + o[1]};
        hits += rain_sheltered(p) ? 1 : 0;
    }
    const float target = std::clamp((float(hits) / 5.0f - 0.3f) / 0.5f, 0.0f, 1.0f);
    RainCover& c = rain_cover;
    const float dt = f.fx.now - c.now;
    if (!c.valid || dt < 0.0f || dt > 1.0f) c.v = target;
    else if (dt > 0.0f) c.v += (target - c.v) * (1.0f - std::exp(-dt / (target > c.v ? 0.3f : 0.5f)));
    c.now = f.fx.now;
    c.valid = true;
    return c.v;
}

// rainwet: RAIN STRENGTH as drawn ($B3_RAIN_STRENGTH 0-2 wins)
int View::rain_strength_now() const {
    static const int env = [] { const char* e = std::getenv("B3_RAIN_STRENGTH"); return e && *e ? std::clamp(std::atoi(e), 0, 2) : -1; }();
    return env >= 0 ? env : std::clamp(rain_strength, 0, 2);
}
// rainwet: the beads' share, by the time under cover (`covered` 0..1: the tunnel's or a roof's): down over ~20 s, back
// within ~3 s (a long gap or a cut: at once)
float View::rain_beads_frame(const Frame& f, float covered) const {
    const float target = 1.0f - 0.85f * std::clamp(covered, 0.0f, 1.0f);
    RainCover& c = rain_beads;
    const float dt = f.fx.now - c.now;
    if (!c.valid || dt < 0.0f || dt > 1.0f) c.v = target;
    else if (dt > 0.0f) c.v += (target - c.v) * (1.0f - std::exp(-dt / (target > c.v ? 1.0f : 8.0f)));
    c.now = f.fx.now;
    c.valid = true;
    return c.v;
}

void View::rain_frame(const Frame& f, float aspect, b3gfx::FrameParams& fp) const {
    if (!rain_on(f)) return;
    const WeatherLook& w = weather_look;
    b3gfx::FrameParams::Night& n = fp.night;
    if (!night_on(f)) {   // by day: the tunnel signal (night_tunnel_frame: the night has it already), for the fades below
        b3gfx::FrameParams::Night day{};
        std::swap(day, n);
        night_tunnel_frame(f, fp);
        day.enclosed = n.enclosed;
        std::memcpy(day.tunnel, n.tunnel, sizeof day.tunnel);
        std::swap(day, n);
    }
    // inside a tunnel the rain's fog and (by day) its grade fade out: the tunnel is lit, its air dry
    const float enc = std::clamp(n.enclosed, 0.0f, 1.0f);
    const float cover = rain_cover_frame(f);   // (the lens drops and the sound: any roof, a bridge's too)
    const float fog_orig[3] = {fp.fog_colour[0], fp.fog_colour[1], fp.fog_colour[2]};
    if (fp.fog_colour[3] > 0) {   // the fog nearer and thicker (the game's curve: z = shift + scale / w, so scale / k)
        fp.fog[0] /= 1.0f + (std::max(w.fog_near, 1.0f) - 1.0f) * (1.0f - enc);
        fp.fog[2] = fp.fog[2] + (std::max(fp.fog[2], w.fog_max) - fp.fog[2]) * (1.0f - enc);
    }
    // the wet road: the full-screen specular mirrors the sky's colour (ROAD SHINE off: none), no sun sheen
    fp.surface.wet = w.wet * rain_amount(rain_strength_now()).wet;   // rainwet: RAIN STRENGTH (Light less)
    fp.surface.beads = rain_beads_frame(f, std::max(enc, cover));   // rainwet: the cars' beads dry under a long roof
    fp.surface.time = float(std::fmod((double(f.tick) + double(f.alpha)) / 29.97, 1000.0));
    const bool shine = fp.specular[0] > 0 || fp.specular[1] > 0 || fp.specular[2] > 0;
    for (int k = 0; k < 3; ++k) fp.specular[k] = shine ? (night_on(f) ? w.night_reflect[k] : w.reflect[k]) : 0.0f;
    if (night_on(f)) {   // night rain: the night's grade, the moon and the stars behind the clouds
        n.stars = 0;
        n.cloud = 0;
        n.halo = 0;
        for (int k = 0; k < 3; ++k) {
            n.moon_colour[k] = 0;
            n.moon_light[k] *= w.night_moonlight;
            fp.key_light.colour[k] *= w.night_moonlight;
            n.zenith[k] = w.night_sky[k];
            n.horizon[k] = w.night_horizon[k];
            n.sky[k] *= 0.5f;
        }
        fp.sun_colour[3] = 0;
        if (fp.fog_colour[3] > 0)
            for (int k = 0; k < 3; ++k)
                fp.fog_colour[k] = std::pow(n.horizon[k] / n.pivot, 1.0f / std::max(n.gamma, 0.1f)) * n.pivot / std::max(n.world[k], 1e-3f);
        lens_drops_frame(f, fp, std::max(enc, cover), aspect);
        return;
    }
    const b3gfx::FrameParams::Night tun = n;   // (the tunnel signal, kept)
    n = b3gfx::FrameParams::Night{};   // by day: the night grade's pass with the overcast's values, none of its lights
    n.enclosed = tun.enclosed;   // (the grade fades out over the whole world inside a tunnel: no spot pass by day)
    std::memcpy(n.tunnel, tun.tunnel, sizeof n.tunnel);
    n.on = true;
    n.lit = false;
    std::memcpy(n.world, w.world, sizeof n.world);
    n.sat = w.sat;
    std::memcpy(n.sky, w.sky, sizeof n.sky);
    std::memcpy(n.zenith, w.zenith, sizeof n.zenith);
    std::memcpy(n.horizon, w.horizon, sizeof n.horizon);
    std::memcpy(n.car, w.car, sizeof n.car);
    n.flat = w.flat;
    n.lamps = 0;
    n.streets = 0;
    fp.surface.sheen = 0;   // (SURFACE DETAIL's sun sheen: no sun)
    lens_drops_frame(f, fp, std::max(enc, cover), aspect);
    for (int k = 0; k < 3; ++k) {
        fp.key_light.colour[k] = 0;   // no sun: no shadows from it, no glint
        if (fp.fog_colour[3] > 0) fp.fog_colour[k] = w.horizon[k] / std::max(w.world[k], 1e-3f) * (1.0f - enc) + fog_orig[k] * enc;
    }
    fp.sun_colour[3] = 0;   // the cars' env map: no sun blob
}

void View::post_frame(const Frame& f, float display_aspect, b3gfx::FrameParams& fp) const {
    // TUNNEL LIGHTS (§35.4): the fittings glow by day (xboxglow §35.5: Xbox, its own gain)
    fp.day_glow = tunnel_lights && day_route && !night_on(f) ? (tunnel_lights >= 2 ? xbox_glow_gain() : 1.0f) : 0.0f;
    fp.day_glow_mode = std::clamp(tunnel_lights, 1, 2);           // xboxglow (§35.5): Glow, Xbox
    fp.mirror_x = f.mirror;   // gameopts (MIRROR MODE): b3gfx shows the view's 3D picture reversed
    static const bool surface_env = surface_env_set();
    static const b3gfx::FrameParams::Surface surface = surface_from_env();
    fp.surface = surface;
    if (!surface_env) {   // the settings rows (the environment's prototype values win when set)
        fp.surface = b3gfx::FrameParams::Surface{};
        if (surface_detail) { fp.surface.relief = 3.0f; fp.surface.sheen = 0.35f; }
        if (ambient_occlusion) fp.surface.ao = 0.8f;
    }
    blur_frame(f, fp);
    bloom_frame(f, fp);
    // the key light (FrameParams::KeyLight): the ENVIRO sun by day
    std::memcpy(fp.key_light.dir, fp.to_sun, sizeof fp.key_light.dir);
    for (int k = 0; k < 3; ++k) fp.key_light.colour[k] = fp.sun_colour[3] > 0 ? std::min(fp.sun_colour[k], 1.0f) : 0.5f;
    fp.key_light.night = false;
    fp.night = b3gfx::FrameParams::Night{};   // night mode (remaster-features §17): the race's frames only (not the front end's)
    if (night_on(f)) {
        b3night::night_grade(night, fp);   // nightlights3: shared with the editor (b3view --lights)
        fp.night.win_tint = b3night::window_light_tint(window_light);   // WINDOW LIGHT COLOUR (windowtint)
        if (night_win_tex[0] != b3gfx::kNone) {   // nightlights4: the windows set by hand
            fp.night.win_keys = night_win_tex[0];
            fp.night.win_vals = night_win_tex[1];
            fp.night.win_slots = night_win_table.slots;
            fp.night.win_width = night_win_table.width;
        }
        if (night_win_tex[2] != b3gfx::kNone) {   // nightlights6
            fp.night.win_rects = night_win_tex[2];
            fp.night.win_rect_width = night_win_table.rect_width;
        }
        night_lamps(f, fp);
        night_street_frame(f, fp);
        night_lamp_shadow_frame(f, fp);   // nightshadow: LAMP SHADOWS (after the street lamps: their indices)
        night_board_frame(f, fp);   // nightfix: the billboards' floodlights
        night_tunnel_frame(f, fp);
        night_haze_frame(f, fp);   // lamphaze: LAMP HAZE (after the tunnel's signal: none of the rain's inside one)
    }
    rain_frame(f, display_aspect, fp);   // weather (§38): the rain's grade, by day and at night
    rain_audio_frame(f, fp);             // and its sound's state (NativeAudio)
    road_refl_frame(f, fp);              // roadrefl: ROAD REFLECTIONS (after the rain: its wetness)
    // SUN SHADOWS (§19): the box around the view's car towards the key light, darker under a brighter light (an overcast
    // route a faint shadow); none without the light (night with the moon off)
    fp.sun_shadow = b3gfx::FrameParams::SunShadow{};
    if (sun_shadows && sky.has_enviro && !rain_on(f)) {   // (weather: no sun in the rain)
        const float* kc = fp.key_light.colour;
        const float k = std::max(kc[0], std::max(kc[1], kc[2]));
        static const float dark = [] { const char* e = std::getenv("B3_SUN_SHADOW_STRENGTH"); return e && *e ? float(std::atof(e)) : kSunShadowDark; }();
        b3gfx::FrameParams::SunShadow s;
        if (k > 0.0f && dark > 0.0f && sun_shadow_box(f, fp.key_light.dir, s)) {
            s.strength = std::clamp(dark * std::clamp(k * 1.25f, 0.35f, 1.0f), 0.0f, 1.0f);
            static const float lit = [] { const char* e = std::getenv("B3_SUN_SHADOW_LIT"); return e && *e ? float(std::atof(e)) : 0.0f; }();
            s.lit = lit > 0.0f ? lit : road_light;   // the route's open road (B3_SUN_SHADOW_LIT: a fixed level instead)
            fp.sun_shadow = s;
        }
    }
    if (std::getenv("B3_FRAME_UNITS")) fp.present_scale = 1.0f;   // diagnostics: the output shows the GS frame's bytes, not the display
    fp.output_phase = int(f.tick & 3);   // ps2out: the game's DIMX matrix moves on with each present, one per tick
    // texlod: CB3TrackRenderer::PrepareRenderStatesForRenderingTrack 0x26B8E0's +0xC8 = log(viewport +0x6C / 90) / ln 2, the
    // open viewport's horizontal FOV in degrees (45 behind the start line, 90 racing): the tick's game camera, before
    // the FOV row widens it (2 atan(half_w))
    if (f.tick_cam.valid && f.tick_cam.half_w > 0.0f)
        fp.lod_bias = std::log2(2.0f * std::atan(f.tick_cam.half_w) * (180.0f / 3.14159265f) / 90.0f);
    fp.sun_sprites.clear();
    if (!show_sun || !sky.has_enviro || night_on(f) || rain_on(f)) return;   // night mode, rain: no sun corona or lens flare
    // SetupCamera's mrAspectRatio = record +0x200 x +0x20C x sizeY / sizeX; graphics manager +0 scales the radius
    const SunCam& c = f.sun;
    const float aspect = c.valid && c.size[0] > 0 ? c.f200 * c.f20C * c.size[1] / c.size[0] : 0.0f;
    sun.frame(fp, display_aspect, c.valid ? c.gm0 : 0, aspect, f.sun_now);
    fp.sun_occlusion = sun_occlusion;
    if (std::getenv("B3_SUN_TRACE") && c.valid) {   // SetupCamera's own projection through the captured record vs ours
        const float* d = sky.enviro.to_sun;
        const float l = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        float p[3], q[3];
        for (int k = 0; k < 3; ++k) p[k] = c.pos[k] + 50.0f * d[k] / l;
        for (int k = 0; k < 3; ++k) q[k] = c.m[0][k] * p[0] + c.m[1][k] * p[1] + c.m[2][k] * p[2] + c.m[3][k];
        const auto& s0 = fp.sun_sprites.empty() ? b3gfx::FrameParams::SunSprite{} : fp.sun_sprites[0];
        std::fprintf(stderr, "sun trace: game px (%.1f, %.1f) z %.2f; ours NDC centre (%.3f, %.3f) -> px (%.1f, %.1f); record pos (%.1f %.1f %.1f) eye (%.1f %.1f %.1f)\n",
                     q[0] / q[2] * c.size[0], q[1] / q[2] * c.size[1], q[2], 0.5f * (s0.rect[0] + s0.rect[2]), 0.5f * (s0.rect[1] + s0.rect[3]),
                     (0.25f * (s0.rect[0] + s0.rect[2]) + 0.5f) * 640.0f, (0.5f - 0.25f * (s0.rect[1] + s0.rect[3])) * 448.0f,
                     c.pos[0], c.pos[1], c.pos[2], fp.eye[0], fp.eye[1], fp.eye[2]);
    }
}

void View::blur_frame(const Frame& f, b3gfx::FrameParams& fp) const {
    fp.blur = b3gfx::FrameParams::RadialBlur{};
    fp.dblur = b3gfx::FrameParams::DirectionalBlur{};
    fp.post_game = post_game;
    const RadialBlurIn& b = f.blur;
    const PostIn& p = f.post;
    if (!show_blur) return;
    // CB3World::Render (post1, §25): CB3DirectionalBlur::Render when UpdateCamera 0x4256C0 returns 1 (and not split-screen
    // Crash), which draws while D_00665F2A is set and its amount >= 1/255 (gp D_004E1010) [C Render's test, L draft];
    // else CB3RadialBlur::Render unless the view's car has crashed (+0x18EA). Captures before post1 lack UpdateCamera's
    // inputs: a directional amount >= 1/255 still means it returned 1; the radial blur is then left out (not decidable).
    const bool dir = p.valid && p.dir_on && p.dir_amount >= 0.003921568859f && (p.choice < 0 || p.choice == 1);
    if (dir) {
        // diagnostics (gsoff1, the strength against GS frames): B3_BLUR_AMOUNT_SCALE scales the amount, B3_BLUR_ZOOM_SCALE
        // the streak length (1 - zoom)
        static const float as = std::getenv("B3_BLUR_AMOUNT_SCALE") ? float(std::atof(std::getenv("B3_BLUR_AMOUNT_SCALE"))) : 1.0f;
        static const float zs = std::getenv("B3_BLUR_ZOOM_SCALE") ? float(std::atof(std::getenv("B3_BLUR_ZOOM_SCALE"))) : 1.0f;
        for (int k = 0; k < 2; ++k) {
            fp.dblur.centre[k] = p.dir_centre[k];
            fp.dblur.zoom[k] = zs == 1.0f ? p.dir_zoom[k] : 1.0f - (1.0f - p.dir_zoom[k]) * zs;
        }
        fp.dblur.amount = std::min(p.dir_amount * as, 1.0f);   // GS FIX = int(128 x amount + 0.5)
        return;
    }
    const bool radial = p.choice == 2 || (p.choice < 0 && radial_undecided);
    if (!radial || !b.valid || !b.on || b.crashed || !(b.amount > 0) || blur_mask == b3gfx::kNone) return;
    // diagnostics (gsoff1): B3_RADIAL_AMOUNT_SCALE / B3_RADIAL_ZOOM_SCALE scale the amount and the zoom's (1 - uv_scale)
    static const float ras = std::getenv("B3_RADIAL_AMOUNT_SCALE") ? float(std::atof(std::getenv("B3_RADIAL_AMOUNT_SCALE"))) : 1.0f;
    static const float rzs = std::getenv("B3_RADIAL_ZOOM_SCALE") ? float(std::atof(std::getenv("B3_RADIAL_ZOOM_SCALE"))) : 1.0f;
    for (int k = 0; k < 2; ++k) {
        fp.blur.centre[k] = b.centre[k];
        fp.blur.radius[k] = b.radius[k];
        fp.blur.uv_scale[k] = rzs == 1.0f ? b.uv_scale[k] : 1.0f - (1.0f - b.uv_scale[k]) * rzs;
    }
    fp.blur.colour = b.colour;
    fp.blur.amount = std::min(b.amount * radial_scale * ras, 1.0f);   // GS alpha = int(0.5 + 128 x amount); radial_scale: §25.8
    fp.blur.flip = b.flip;
    fp.blur.mask = blur_mask;
}

void View::bloom_frame(const Frame& f, b3gfx::FrameParams& fp) const {
    fp.bloom = b3gfx::FrameParams::Bloom{};
    const PostIn& p = f.post;
    // CB3Bloom::Render 0x2659C0 returns while D_00665F28 is clear [C matched]
    if (!show_bloom || !p.valid || !p.bloom_on) { bloom_last = -1; return; }
    const b3asset::BloomGains g = b3asset::bloom_gains(p.bloom_threshold);
    fp.bloom.on = true;
    fp.bloom.soft = bloom_level == 1;
    fp.bloom.c = float(g.c) / 255.0f;
    if (const char* e = std::getenv("B3_BLOOM_C")) fp.bloom.c = float(std::atof(e));   // diagnostics: another threshold
    fp.bloom.k1 = float(g.k1) / 128.0f;
    fp.bloom.k2 = float(g.k2) / 128.0f;
    fp.bloom.k3 = float(g.k3) / 128.0f;
    fp.bloom.intensity = float(b3asset::bloom_intensity_rgb(p.bloom_intensity)) / 128.0f;
    fp.bloom.keep = float(b3asset::bloom_feedback_fix(p.bloom_feedback)) / 128.0f;
    fp.bloom.mode = p.bloom_reset ? 1 : p.bloom_freeze ? 2 : 0;   // Blend: p7 (reset) before p6 (freeze) [C matched]
    // renders since the last drawn frame: one per tick reached (game quality), the displayed time in ticks (PC); a jump
    // backwards or of more than 8 ticks starts the kept picture again
    const double now = double(f.tick) + (post_game ? 0.0 : double(f.alpha));
    if (free_view) {   // perf1 (§33.7): a free camera's bloom is its own frame's steady state, not a picture kept from the
        fp.bloom.mode = 0;   // game camera's frames (frozen while paused: ghost glows in the free view): 60 renders of this
        fp.bloom.renders = 60.0f;   // frame's bright part, the old picture x keep^60 (< 0.7 % at the game's keep <= 0.92)
        fp.bloom.restart = false;
        bloom_last = -1;     // back on the game camera: started again
        return;
    }
    const double d = now - bloom_last;
    fp.bloom.restart = bloom_last < 0 || d < 0 || d > 8;
    fp.bloom.renders = fp.bloom.restart ? 1.0f : float(d);
    bloom_last = now;
    if (std::getenv("B3_POST_TRACE"))
        std::fprintf(stderr, "post trace: tick %zu bloom c %.4f k %.3f %.3f %.3f intensity %.3f keep %.3f mode %d renders %.2f restart %d;"
                     " directional %.3f centre (%.3f, %.3f) zoom %.5f; radial %.3f; choice %d\n", f.tick, double(fp.bloom.c), double(fp.bloom.k1),
                     double(fp.bloom.k2), double(fp.bloom.k3), double(fp.bloom.intensity), double(fp.bloom.keep), fp.bloom.mode,
                     double(fp.bloom.renders), int(fp.bloom.restart), double(fp.dblur.amount), double(fp.dblur.centre[0]),
                     double(fp.dblur.centre[1]), double(fp.dblur.zoom[0]), double(fp.blur.amount), p.choice);
    if (std::getenv("B3_POST_TRACE"))
        std::fprintf(stderr, "post trace: captured directional on %d amount %.4f centre (%.3f, %.3f) zoom %.5f time %.3f; radial amount %.3f crashed %d\n",
                     int(p.dir_on), double(p.dir_amount), double(p.dir_centre[0]), double(p.dir_centre[1]), double(p.dir_zoom[0]),
                     double(p.dir_time), double(f.blur.amount), int(f.blur.crashed));
}

// customvanilla: a vehicle's model file -- an extra car's own (Vehicle::extra, by its name as SELECT CAR finds it:
// thumb_file), else the file its header matches (car_file). A car mod or prototype that kept its donor's header matched
// the disc's file first, and the race drew the donor
int View::vehicle_file(const Vehicle& v, const std::vector<ModelHead>& heads) {
    if (!v.extra.empty())
        if (const int f = thumb_file(v.extra); f >= 0) return f;
    return car_file(heads[std::size_t(v.model)]);
}
int View::car_file(const ModelHead& head) {
    const auto it = head_file.find(head);
    if (it != head_file.end()) return it->second;
    return head_file[head] = match_car(cars, head, nullptr);
}

// thumbasync: whether car_model would find the model loaded (no load)
bool View::car_model_ready(int file, int paint, int lod) {
    auto& cf = cars[std::size_t(file)];
    if (cf.full().empty()) return true;   // (car_model answers null at once)
    const auto it = car_models.find({file, paint, b3view::car_lod_block(cf.full(), lod)});
    return it != car_models.end() && it->second;
}
// thumbasync: the model's decode on a worker (begun on the first call); true once it is uploaded (car_model then finds it):
// the window's thumbnails no longer decode a car on the frame that asks for its picture
bool View::car_model_async(b3gfx::Device& dev, int file, int paint, int lod) {
    auto& cf = cars[std::size_t(file)];
    const int block = b3view::car_lod_block(cf.full(), lod);
    const std::tuple<int, int, int> key{file, paint, block};
    auto job = car_decode_jobs.find(key);
    if (job == car_decode_jobs.end()) {
        car_decode_jobs.emplace(key, b3port::async_or_deferred([bytes = cf.bytes, paint, block] {   // (a copy: the job owns it; tidy160: deferred if refused)
            return b3view::decode_car_model(bytes, paint, block);
        }));
        return false;
    }
    if (!b3port::future_done(job->second)) return false;
    b3view::DecodedCar d = job->second.get();
    car_decode_jobs.erase(job);
    auto& slot = car_models[key];
    if (slot) return true;   // (loaded meanwhile)
    if (!thumb_model_) thumb_only_models.erase(key);
    else thumb_only_models.insert(key);
    slot = std::make_unique<b3view::CarModel>();
    std::string why;
    if (!b3view::finish_car_model(dev, cf.bytes, std::move(d), *slot, &why)) std::fprintf(stderr, "car %s: %s\n", cf.path.c_str(), why.c_str());
    return true;
}

b3view::CarModel* View::car_model(b3gfx::Device& dev, int file, int paint, int lod) {
    auto& cf = cars[std::size_t(file)];
    if (cf.full().empty()) return nullptr;   // (an extra car's file that cannot be read now)
    const int block = b3view::car_lod_block(cf.full(), lod);
    auto& slot = car_models[{file, paint, block}];
    if (!thumb_model_) thumb_only_models.erase({file, paint, block});   // paint3: the scene's (kept)
    else if (!slot) thumb_only_models.insert({file, paint, block});     // paint3: a thumbnail's only (thumb_models_release)
    if (slot) return slot->scene.items.empty() ? nullptr : slot.get();
    slot = std::make_unique<b3view::CarModel>();
    std::string why;
    const auto t0 = std::chrono::steady_clock::now();
    if (!b3view::load_car_model(dev, cf.bytes, paint, block, *slot, &why)) {
        std::fprintf(stderr, "car %s: %s\n", cf.path.c_str(), why.c_str());
        return nullptr;
    }
    if (thumb_model_ && std::getenv("B3_THUMB_LOG"))   // paint3 diagnostics
        std::fprintf(stderr, "car thumbnails: model %s palette %d loaded (%.1f ms)\n", cf.path.c_str(), paint,
                     std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    return slot.get();
}

// gh35 (rivalpaint.h): an AI or network race car's scheme with RIVAL PAINT Schemes (null: the game's paint); the
// players' FINISH has no say (each scheme its own)
// rivalpercar: RIVAL PAINT Per car's schemes for this frame's race cars (rivalpaint.h rival_car_scheme): the rivals (AI and
// network cars: not a local player's) in slot order, each its model's scheme or the next free one
static int rival_paint_env() {
    static const int env = [] { const char* e = std::getenv("B3_RIVAL_PAINT"); return e && *e >= '0' && *e <= '2' && !e[1] ? *e - '0' : -1; }();
    return env;
}
bool View::eight_on() const {   // eightcol
    static const int env = [] { const char* e = std::getenv("B3_EIGHT_COLOURS"); return e && (*e == '0' || *e == '1') ? *e - '0' : -1; }();
    return env >= 0 ? env == 1 : eight_colours != 0;
}

void View::assign_rival_cars(const std::vector<Vehicle>& vehicles, const std::vector<ModelHead>& heads) {
    {   // eightcol: the race's seed -- its AI race cars (slot, car file, the paint the game gave each): a new pick of extra
        // paints every race, the same in its replay. Kept for the race: each slot as first seen (a car not drawn this frame,
        // CB3RaceCar's +0x18E8 clear, keeps its place); a slot with another car or paint, or another route, is a new race
        if (race_seed_route_ != route) { race_cars_.clear(); race_seed_route_ = route; }
        // (this frame's slots first: a slot with another car clears the race's set once, then the frame's whole set goes in
        // -- not a map entry read after the clear, nor the slots checked before it dropped)
        std::vector<std::pair<int, std::uint64_t>> now;
        bool other = false, added = false;
        for (const Vehicle& v : vehicles) {
            const int slot = rival_slot(v.id);
            if (v.kind != VehicleKind::kRaceCar || v.player >= 0 || slot < 2) continue;
            const int file = v.model >= 0 && std::size_t(v.model) < heads.size() ? car_file(heads[std::size_t(v.model)]) : -1;
            const std::uint64_t car = std::uint64_t(std::uint32_t(file)) << 16 | std::uint16_t(v.paint);
            now.emplace_back(slot, car);
            const auto it = race_cars_.find(slot);
            if (it == race_cars_.end()) added = true;
            else if (it->second != car) other = true;
        }
        if (other) race_cars_.clear();
        for (const auto& [slot, car] : now) race_cars_.emplace(slot, car);
        const bool changed = other || added;
        if (changed) {
            std::uint64_t h = 0xCBF29CE484222325ull;
            for (const auto& [slot, car] : race_cars_)
                for (const std::uint64_t x : {std::uint64_t(slot), car}) for (int i = 0; i < 8; ++i) { h ^= (x >> (8 * i)) & 0xFF; h *= 0x100000001B3ull; }
            race_seed_ = h;
        }
    }
    rival_percar.clear();
    if ((rival_paint_env() >= 0 ? rival_paint_env() : rival_paint) != 2) return;
    std::vector<std::pair<int, const Vehicle*>> rivals;   // (slot or a high number by address, the car)
    for (const Vehicle& v : vehicles)
        if (v.kind == VehicleKind::kRaceCar && v.player < 0) {
            const int slot = rival_slot(v.id);
            rivals.push_back({slot >= 0 ? slot : 100 + int((v.id >> 4) & 0xFFFF), &v});
        }
    std::sort(rivals.begin(), rivals.end(), [](const auto& l, const auto& r) { return l.first < r.first || (l.first == r.first && l.second->id < r.second->id); });
    std::array<bool, kRivalSchemes.size()> taken{};
    for (const auto& [slot, v] : rivals) {
        std::string key = v->extra;   // an extra car: its own name
        if (key.empty() && v->model >= 0 && std::size_t(v->model) < heads.size()) {
            const int file = car_file(heads[std::size_t(v->model)]);
            if (file >= 0 && std::size_t(file) < cars.size()) key = rival_car_key(cars[std::size_t(file)].path);
        }
        if (key.empty()) key = "slot " + std::to_string(slot);
        rival_percar[v->id] = rival_car_scheme(key, taken);
        if (rival_logged.insert(std::uint64_t(v->id) << 8 | 0xFFu).second)
            std::printf("[rivalpaint] per car: race car %08X (slot %d) is %s: %s\n", unsigned(v->id), rival_slot(v->id), key.c_str(),
                        kRivalSchemes[rival_percar[v->id]].name);
    }
}

const CarPaint* View::rival_car_paint(const Vehicle& v) const {
    const int env = rival_paint_env();
    if (!(env >= 0 ? env : rival_paint)) return nullptr;
    static const std::array<CarPaint, kRivalSchemes.size()> paints = [] {
        std::array<CarPaint, kRivalSchemes.size()> a{};
        for (std::size_t k = 0; k < a.size(); ++k) {
            const RivalScheme& s = kRivalSchemes[k];
            CarPaint& p = a[k];
            p.custom = true;
            p.rgb = s.body;
            p.decal_custom = true;
            p.decal_rgb = s.decals;
            p.wheel_custom = s.wheels >= 0;
            if (s.wheels >= 0) p.wheel_rgb = std::uint32_t(s.wheels);
            p.finish = s.finish;
        }
        return a;
    }();
    static const int forced = [] {   // checks only: $B3_RIVAL_SCHEME=<0..15> every rival in that scheme (pictures of each)
        const char* e = std::getenv("B3_RIVAL_SCHEME");
        return e && *e ? std::clamp(std::atoi(e), 0, int(kRivalSchemes.size()) - 1) : -1;
    }();
    const auto pc = rival_percar.find(v.id);   // rivalpercar: Per car (assign_rival_cars)
    const std::size_t k = forced >= 0 ? std::size_t(forced) : pc != rival_percar.end() ? pc->second : rival_scheme(route, v.id);
    if (rival_logged.insert(std::uint64_t(v.id) << 8 | k).second)   // (once per car and scheme: a new track, a new line)
        std::printf("[rivalpaint] race car %08X (slot %d): %s\n", unsigned(v.id), rival_slot(v.id), kRivalSchemes[k].name);
    return &paints[k];
}

View::DrawPaint View::draw_paint(b3gfx::Device& dev, int file, const Vehicle& v) {
    DrawPaint d;
    // carpaint: a local player's own paint. A custom colour is drawn over the reference paint's texture (the brightest: the
    // most shading levels; an HD pack's replacement of it too); decals off with the game's paint keeps the game's texture
    // and fills the livery with that paint's colour
    const int who = v.kind != VehicleKind::kRaceCar ? -1 : v.player >= 0 ? v.player
                  : paint_frontend && v.id == paint_fe_car ? paint_fe_player : -1;   // padpaint: each car its own player's
    d.own = who >= 0 && who < 2 && car_paint[who].on() ? &car_paint[who] : nullptr;
    // eightcol: a player's paint 7 or 8 (or any the shown cycle reached) from SELECT CAR's Square, drawn only; never over
    // the game's own 7 / 8 (an online team race's team colour)
    int eight_paint = -1;
    if (who >= 0 && who < 2 && eight_on() && file >= 0 && v.paint < 6) {
        if (paint_frontend && v.id == paint_fe_car) eight_track(who, file, int(v.paint));
        const EightPick& e = eight_pick_[who];
        if (e.file == file && e.shown >= 0 && e.shown != int(v.paint) && e.game == int(v.paint)) eight_paint = e.shown;
    }
    // nemesis: the race's nemesis in its signature livery (metallic black, red decals and wheels; not Chrome: a mirror shows the world, not the black), over any RIVAL PAINT
    static const CarPaint nemesis_paint = [] {
        CarPaint p;
        p.custom = true;
        p.rgb = 0x0C0C0E;
        p.decal_custom = true;
        p.decal_rgb = 0xD0141E;
        p.wheel_custom = true;
        p.wheel_rgb = 0xD0141E;
        p.finish = 1;
        return p;
    }();
    if (!d.own && who < 0 && v.kind == VehicleKind::kRaceCar && v.player < 0 && nemesis_slot >= 0 && rival_slot(v.id) == nemesis_slot)
        d.own = &nemesis_paint;
    if (!d.own && who < 0 && v.kind == VehicleKind::kRaceCar && v.player < 0) d.own = rival_car_paint(v);   // gh35
    d.pm = d.own ? paint_map(dev, file) : nullptr;
    d.paint = d.pm && d.own->custom ? d.pm->map.ref : eight_paint >= 0 ? std::uint8_t(eight_paint) : v.paint;
    // rivalpaints (RIVAL EXTRA PAINTS; owner 2026-12-14: All cars by default): the game picks a rival's paint from the first
    // 3 (func_0030B9D0: Random() % 3), while SELECT CAR offers the player the first min(count, 6) (0x42BC90: + 1 modulo
    // that; retail cars have 8 paints, 10 of them 1). A rival AI car is drawn in any of the paints SELECT CAR offers, the
    // distinct ones (on most retail cars paints 4-6 are copies of 1-3; 7-8 are never offered): the game's paint's place
    // in them + an offset from the file, the car's slot and the route, so two rivals in the same car still differ and
    // every paint comes round. A car whose offered paints are only its first 3 (or copies of them) keeps the game's
    // exactly; a local player's car and a network player's (its player chose its paint: Vehicle::network) are never
    // touched -- the AI cars' slots only. Modded cars: only a mod's file or a CUSTOM / BETA car's. Drawn only
    static const int extra_env = [] {
        const char* e = std::getenv("B3_RIVAL_EXTRA_PAINTS");
        if (!e) return -1;
        return !std::strcmp(e, "all") ? 0 : !std::strcmp(e, "modded") ? 1 : !std::strcmp(e, "off") ? 2 : -1;
    }();
    const int extra = extra_env >= 0 ? extra_env : rival_extra_paints;
    const int rs = rival_slot(v.id);   // (wtcolours: a paint the port chose is kept: RIVAL n PAINT, RIVAL COLOURS IN WORLD TOUR)
    // (not SELECT CAR's or YOUR GARAGE's car: the menus have it in the first AI car's place, `who` its player)
    if (!d.own && who < 0 && !paint_frontend && v.kind == VehicleKind::kRaceCar && v.player < 0 && !v.network && rs >= 2 && !(rs < 16 && (chosen_paints >> rs & 1u)) &&   // (the AI cars)
        file >= 0 && std::size_t(file) < cars.size() && (extra == 0 || (extra == 1 && cars[std::size_t(file)].modded))) {
        const std::vector<int>& set = car_paints(file);
        const int game = int(v.paint);
        if (!set.empty() && set.back() >= 3 && game >= 0 && game < 3) {
            std::uint64_t h = 0xCBF29CE484222325ull;
            auto mix = [&h](std::uint64_t x) { for (int i = 0; i < 8; ++i) { h ^= (x >> (8 * i)) & 0xFF; h *= 0x100000001B3ull; } };
            mix(std::uint64_t(file));
            mix(v.id);
            for (char ch : rival_route_name(route)) mix(std::uint8_t(ch));   // (the route's name, not the install path)
            if (eight_on()) mix(race_seed_);   // eightcol: a new pick every race
            // the game's paint's place among the distinct ones (a copy counts as its first)
            std::size_t at = 0;
            const auto& dup = car_paint_first_.at(file * 2 + (eight_on() ? 1 : 0));
            const int rep = game < int(dup.size()) ? dup[std::size_t(game)] : game;
            for (std::size_t i = 0; i < set.size(); ++i) if (set[i] == rep) at = i;
            d.paint = set[(at + std::size_t(h % set.size())) % set.size()];
            if (eight_on() && rival_logged.insert((std::uint64_t(v.id) << 8 | 0xFEu) ^ (race_seed_ << 40)).second) {   // eightcol
                std::string list;
                for (const int p : set) list += (list.empty() ? "" : " ") + std::to_string(p + 1);
                std::printf("[eightcol] race car %08X (slot %d): paint %d (the game's %d; the car's distinct paints %s)\n", unsigned(v.id),
                            rival_slot(v.id), int(d.paint) + 1, game + 1, list.c_str());
            }
        }
    }
    return d;
}

// rivalpaints: a car file's distinct paints of those SELECT CAR offers (the first min(count, 6); the raster at +0x60,
// count at +0xA0), in order, each the first of its copies (the PS2 decode's level 0 compared, no HD pack); for each paint
// its first copy in car_paint_first_. A count of 3 or less, or a file that does not decode: 0..count-1 as they are
int View::car_paint_count(int file) {   // eightcol
    if (file < 0 || std::size_t(file) >= cars.size()) return 1;
    const std::vector<std::uint8_t>& b = cars[std::size_t(file)].full();
    if (b.size() < 0x64) return 1;
    const std::uint32_t tex = std::uint32_t(b[0x60]) | std::uint32_t(b[0x61]) << 8 | std::uint32_t(b[0x62]) << 16 | std::uint32_t(b[0x63]) << 24;
    return tex && std::size_t(tex) + 0xA1 <= b.size() && b[tex + 0xA0] ? int(b[tex + 0xA0]) : 1;
}

// eightcol: the car on SELECT CAR's paint as the game steps it (View::EightPick)
void View::eight_track(int who, int file, int game) {
    EightPick& e = eight_pick_[who];
    const int count = car_paint_count(file), n6 = std::max(1, std::min(count, 6)), n8 = std::max(1, std::min(count, 8));
    const int was = e.shown;
    const std::string car = file >= 0 && std::size_t(file) < cars.size() ? rival_car_key(cars[std::size_t(file)].path) : std::string();
    bool stepped = false;
    if (file != e.file || e.game < 0) {
        // (review: a paint through 8 kept for this car in this game paint, from the settings: restored)
        const int saved = car.empty() ? -1 : b3settings::eight_paint_get(eight_paints, who, car);
        e = EightPick{file, game, saved >= 0 && saved < n8 ? saved : game};
    } else if (game != e.game) {
        stepped = true;
        // (only Square changes it on the page: +1 modulo n6 a press; the front end draws some frames only, so a change of k
        // is k presses)
        const int k = ((game - e.game) % n6 + n6) % n6;
        e.shown = e.shown >= 0 && k > 0 && game < n6 ? (e.shown + k) % n8 : game;
        e.game = game;
    }
    if (e.shown != was)
        std::printf("[eightcol] player %d: SELECT CAR's paint %d shown (the game's %d)\n", who + 1, e.shown + 1, game + 1);
    if (stepped && !car.empty()) PcPage::instance().eight_pick(who, car, game, e.shown);   // (review: kept per car)
}

std::vector<int> const& View::car_paints(int file) {
    const bool eight = eight_on();   // eightcol: the first 8 (paints 9 and 10 are placeholders: never)
    const int key = file * 2 + (eight ? 1 : 0);
    if (const auto it = car_paint_sets_.find(key); it != car_paint_sets_.end()) return it->second;
    std::vector<int>& set = car_paint_sets_[key];
    std::vector<int>& first = car_paint_first_[key];
    const std::vector<std::uint8_t>& b = cars[std::size_t(file)].full();
    int n = 0;
    std::uint32_t tex = 0;
    if (b.size() >= 0x64) {
        tex = std::uint32_t(b[0x60]) | std::uint32_t(b[0x61]) << 8 | std::uint32_t(b[0x62]) << 16 | std::uint32_t(b[0x63]) << 24;
        if (tex && std::size_t(tex) + 0xA1 <= b.size()) n = std::min<int>(b[tex + 0xA0] ? b[tex + 0xA0] : 1, eight ? 8 : 6);
    }
    for (int p = 0; p < n; ++p) first.push_back(p);
    if (n > 3) {
        const auto t0 = std::chrono::steady_clock::now();
        auto gs = std::make_unique<b3asset::GsMemory>();
        std::vector<std::uint64_t> sig;
        for (int p = 0; p < n; ++p) {
            b3asset::DecodedRaster r;
            std::uint64_t h = 0;
            if (b3asset::decode_raster_ps2(b3asset::Bytes{b.data(), b.size()}, tex, *gs, r, p) && !r.levels.empty()) {
                h = 0xCBF29CE484222325ull;
                for (const std::uint8_t c : r.levels[0].rgba) { h ^= c; h *= 0x100000001B3ull; }
            } else h = 0x9E3779B97F4A7C15ull * std::uint64_t(p + 1);   // (not decoded: taken as its own)
            sig.push_back(h);
            for (int q = 0; q < p; ++q) if (sig[std::size_t(q)] == h) { first[std::size_t(p)] = first[std::size_t(q)]; break; }
        }
        std::fprintf(stderr, "rivalpaints: %s: paints offered %d, distinct %s (%.1f ms)\n", cars[std::size_t(file)].path.c_str(), n,
                     [&] { std::string t; for (int p = 0; p < n; ++p) if (first[std::size_t(p)] == p) t += char('1' + p); return t; }().c_str(),
                     std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    }
    for (int p = 0; p < n; ++p) if (first[std::size_t(p)] == p) set.push_back(p);
    return set;
}

int View::preload_vehicles(b3gfx::Device& dev, const std::vector<Vehicle>& vehicles, const std::vector<ModelHead>& heads,
                           double budget_ms, const std::function<bool()>& go, std::string& stop) {
    const auto t0 = std::chrono::steady_clock::now();
    assign_rival_cars(vehicles, heads);   // rivalpercar
    const auto spent = [&] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); };
    const std::size_t before = car_models.size();
    stop.clear();
    // hdcache: with an HD pack, every vehicle file the race loaded (the race cars and the route's whole traffic set) has its
    // replacements converted first, all its paints, on threads (HdTextures::prefetch_data; what the disk cache holds is
    // skipped): a traffic vehicle's first draw mid-race then finds its textures ready (it converted them there: 25-40 ms)
    hd_prefetched = 0;
    hd_prefetch_cut = false;
    static const bool prepare_off = [] { const char* e = std::getenv("B3_HD_PREPARE"); return e && e[0] == '0' && !e[1]; }();
    if (b3asset::hd_textures() && !prepare_off) {   // ($B3_HD_PREPARE=0: none, each at its first draw as before)
        std::vector<int> files;
        for (const ModelHead& h : heads) {
            const int f = car_file(h);
            if (f >= 0 && std::find(files.begin(), files.end(), f) == files.end()) files.push_back(f);
        }
        std::vector<std::pair<std::string, b3asset::Bytes>> data;
        for (const int f : files) {
            auto& bytes = cars[std::size_t(f)].full();
            if (!bytes.empty()) data.emplace_back(cars[std::size_t(f)].path, b3asset::Bytes{bytes.data(), bytes.size()});
        }
        if (go()) {   // (review) within the wait and its budget: what it does not reach converts at its first draw, cached
            const auto th = std::chrono::steady_clock::now();
            hd_prefetch_mem[0] = b3port::process_memory();
            bool cut = false;
            b3asset::hd_prefetch_data(data, go, std::max(1.0, budget_ms - spent()), &cut);
            hd_prefetch_mem[1] = b3port::process_memory();
            hd_prefetched = int(data.size());
            hd_prefetch_cut = cut;
            hd_prefetch_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - th).count();
        }
    }
    // the race cars first (the player's and the rivals': on screen from the first frame), then the rest (traffic)
    // loadcache: the models not loaded yet are listed in that order, decoded on worker threads (b3view::decode_car_model:
    // no device, any thread) and finished here in the same order (finish_car_model: the GPU half), each as its decode is
    // done -- the same models as car_model makes, one at a time before (~4 ms a model on the RTX, 44 vehicles: 0.4 s).
    // $B3_PRELOAD_THREADS=1: one at a time on this thread, as before.
    struct Job { int file, paint, block; };
    std::vector<Job> jobs;
    for (const bool race_cars : {true, false})
        for (const Vehicle& v : vehicles) {
            if ((v.kind == VehicleKind::kRaceCar) != race_cars) continue;
            if (v.model < 0 || std::size_t(v.model) >= heads.size()) continue;
            const int file = vehicle_file(v, heads);
            if (file < 0) continue;
            const int paint = draw_paint(dev, file, v).paint;
            auto& cf = cars[std::size_t(file)];
            if (cf.full().empty()) continue;   // (car_model answers null at once)
            for (int lod = 0; lod <= 4; ++lod) {   // hdcache: 3 and 4 too (the far blocks: a car first seen far off draws them)
                const int block = b3view::car_lod_block(cf.full(), lod);
                const auto it = car_models.find({file, paint, block});
                if (it != car_models.end() && it->second) continue;
                if (std::none_of(jobs.begin(), jobs.end(), [&](const Job& j) { return j.file == file && j.paint == paint && j.block == block; }))
                    jobs.push_back({file, paint, block});
            }
        }
    // (review review) C1: a worker starts job i only while i < finished + kAhead (the decodes waiting for this thread stay a
    // few models, not forty: an HD pack's PNG replacements are tens of MB each); C2: the workers at a low priority, below
    // the game, its sound and a link's thread (as the route's worker); the uploads' batch closed and opened again every
    // kBatchMB of decoded data (one staging buffer's worth in flight, not all of them).
    // $B3_PRELOAD_THREADS=1: no workers, this thread decodes in order. $B3_LOADCACHE=0: one at a time, no batch (as before).
    constexpr std::size_t kAhead = 8;
    constexpr double kBatchMB = 32.0;
    static const int threads_env = [] { const char* e = std::getenv("B3_PRELOAD_THREADS"); return e ? std::atoi(e) : 0; }();
    const int nthreads = loadcache_on() ? std::clamp(threads_env > 0 ? threads_env - 1 : b3port::usable_threads() - 2, 0, std::min<int>(8, int(jobs.size()))) : 0;
    std::vector<std::promise<b3view::DecodedCar>> done(jobs.size());
    std::vector<std::future<b3view::DecodedCar>> got;
    for (auto& d : done) got.push_back(d.get_future());
    std::atomic<std::size_t> next{0};
    std::mutex ahead_m;
    std::condition_variable ahead_cv;
    std::size_t finished = 0;   // (under ahead_m) jobs this thread has taken
    bool cancel = false;        // (under ahead_m)
    const auto decode = [&](std::size_t i) {
        const Job& j = jobs[i];
        try {
            done[i].set_value(b3view::decode_car_model(cars[std::size_t(j.file)].bytes, j.paint, j.block));
        } catch (...) {   // (bad_alloc: that model not made, as a failed decode)
            b3view::DecodedCar f;
            f.why = "decode failed (out of memory)";
            done[i].set_value(std::move(f));
        }
    };
    const auto work = [&] {
        SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
        for (std::size_t i; (i = next.fetch_add(1)) < jobs.size();) {
            bool stopped;
            {
                std::unique_lock<std::mutex> lk(ahead_m);
                ahead_cv.wait(lk, [&] { return cancel || i < finished + kAhead; });
                stopped = cancel;
            }
            if (stopped) done[i].set_value(b3view::DecodedCar{});
            else decode(i);
        }
    };
    std::vector<std::thread> pool;
    for (int k = 0; k < nthreads; ++k) if (!b3port::try_thread(pool, work)) break;
    struct Join {
        std::vector<std::thread>& p; std::mutex& m; std::condition_variable& cv; bool& c;
        ~Join() { { std::lock_guard<std::mutex> lk(m); c = true; } cv.notify_all(); for (auto& t : p) t.join(); }
    } join{pool, ahead_m, ahead_cv, cancel};
    // loadcache: the models' textures and buffers go up in batches, as a route's (load_prepared; perf4: window Vulkan only)
    struct Batch {
        b3gfx::Device& d; bool on;
        Batch(b3gfx::Device& x, bool o) : d(x), on(o) { if (on) d.upload_batch(true); }
        ~Batch() { if (on) d.upload_batch(false); }
        void cycle() { if (on) { d.upload_batch(false); d.upload_batch(true); } }
    } batch(dev, loadcache_on());
    double finish_ms = 0, batch_mb = 0;
    const double decode_from = spent();
    for (std::size_t i = 0; i < jobs.size(); ++i) {
        if (!go()) { stop = "the wait ended"; break; }
        if (spent() > budget_ms) { stop = "the time budget"; break; }
        const Job& j = jobs[i];
        if (pool.empty()) {   // (no workers: this thread decodes, in order)
            const std::size_t k = next.fetch_add(1);
            if (k < jobs.size()) decode(k);
        }
        b3view::DecodedCar d = got[i].get();
        {
            std::lock_guard<std::mutex> lk(ahead_m);
            finished = i + 1;
        }
        ahead_cv.notify_all();
        const double f0 = spent();
        const std::tuple<int, int, int> key{j.file, j.paint, j.block};
        auto& slot = car_models[key];
        if (slot) continue;
        if (!thumb_model_) thumb_only_models.erase(key);
        else thumb_only_models.insert(key);
        double mb = double(d.model.vertices.size() * sizeof(b3asset::Vertex) + d.model.indices.size() * 4) / 1048576.0;
        for (const auto& t : d.model.textures)
            for (const auto& l : t.levels) mb += double(l.rgba.size() + (l.blocks ? l.blocks->size() : 0)) / 1048576.0;
        slot = std::make_unique<b3view::CarModel>();
        std::string why;
        if (!b3view::finish_car_model(dev, cars[std::size_t(j.file)].bytes, std::move(d), *slot, &why))
            std::fprintf(stderr, "car %s: %s\n", cars[std::size_t(j.file)].path.c_str(), why.c_str());
        if ((batch_mb += mb) >= kBatchMB) { batch.cycle(); batch_mb = 0; }
        finish_ms += spent() - f0;
    }
    if (pool.empty())   // (a stop: the decodes not reached answered, nothing waits on them)
        for (std::size_t k; (k = next.fetch_add(1)) < jobs.size();) done[k].set_value(b3view::DecodedCar{});
    b3loadtrace::mark("vehicles: %zu models on %zu workers in %.1f ms, of which %.1f ms finishing (GPU half) on this thread", jobs.size(), pool.size(),
                      spent() - decode_from, finish_ms);
    return int(car_models.size() - before);
}

CarPaint car_paint_env(int p, CarPaint base) {
    if (const char* e = std::getenv(p == 0 ? "B3_PAINT" : "B3_PAINT_P2")) {
        std::uint32_t rgb = 0;
        if (!std::strcmp(e, "game")) base.custom = false;
        else if (b3asset::parse_rgb(e, rgb)) { base.custom = true; base.rgb = rgb; }
    }
    if (const char* e = std::getenv("B3_PAINT_SECOND")) {
        std::uint32_t rgb = 0;
        if (b3asset::parse_rgb(e, rgb)) { base.second = true; base.rgb2 = rgb; }
    }
    if (const char* e = std::getenv("B3_DECALS")) {
        if (!std::strcmp(e, "0")) base.decals = false;
        else if (!std::strcmp(e, "1")) base.decals = true;
    }
    if (const char* e = std::getenv("B3_PAINT_FINISH")) {   // padpaint
        if (!std::strcmp(e, "gloss")) base.finish = 0;
        else if (!std::strcmp(e, "metallic")) base.finish = 1;
        else if (!std::strcmp(e, "pearl")) base.finish = 2;
        else if (!std::strcmp(e, "chrome")) base.finish = 3;   // options3
    }
    return base;
}

const View::PaintMap* View::paint_map(b3gfx::Device& dev, int file) {
    if (file < 0 || std::size_t(file) >= cars.size()) return nullptr;
    auto it = paint_maps.find(file);
    if (it == paint_maps.end()) {   // the first need: the map made (padpaint: on a worker in the window)
        PaintMap& pm = paint_maps[file];
        pm.pending = true;
        auto make = [&pm, bytes = cars[std::size_t(file)].full()]() {
            std::string why;
            const auto t0 = std::chrono::steady_clock::now();
            const bool ok = b3asset::car_paint_map(b3asset::Bytes{bytes.data(), bytes.size()}, pm.map, &why);
            pm.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            return std::pair<bool, std::string>(ok, why);
        };
        pm.job = async_paint ? b3port::async_or_deferred(std::move(make))   // (spawnsafe)
                             : std::async(std::launch::deferred, std::move(make));
        it = paint_maps.find(file);
    }
    PaintMap& pm = it->second;
    if (pm.pending) {
        if (async_paint && !b3port::future_done(pm.job)) return nullptr;   // the game's paint meanwhile
        const auto [ok, why] = pm.job.get();
        pm.pending = false;
        pm.ok = ok;
        if (!ok) std::fprintf(stderr, "car paint: %s: %s (drawn as the game's)\n", cars[std::size_t(file)].path.c_str(), why.c_str());
        else
            std::fprintf(stderr, "car paint: %s: %d paints, reference %d, %d decal islands, %d parts kept (%.0f ms%s)\n",
                         cars[std::size_t(file)].path.c_str(), pm.map.palettes, pm.map.ref, pm.map.decal_islands, pm.map.parts_kept, pm.ms,
                         async_paint ? ", on a worker" : "");
    }
    if (!pm.ok) return nullptr;
    if (pm.tex == b3gfx::kNone) pm.tex = b3view::upload_texture(dev, {pm.map.mask});
    return &pm;
}

namespace {
b3view::RowMat row(const Mat34& m) { b3view::RowMat o; std::memcpy(o.r, m.r, sizeof o.r); return o; }
}  // namespace

std::vector<b3asset::TrackAnimState> View::anim_states(const Frame& f, bool* captured) const {
    const auto& anims = hi.model.track_anims;
    std::vector<b3asset::TrackAnimState> out(anims.size());
    bool all = f.anim_valid && f.anim.size() == anims.size();
    for (std::size_t k = 0; k < anims.size(); ++k) {
        if (all && f.anim[k].material == anims[k].material) {
            const AnimMaterial& a = f.anim[k];
            out[k] = b3asset::TrackAnimState{a.cur, a.p12, a.p13, a.period, a.t};
        } else {
            all = false;
            out[k] = b3asset::track_anim_at(anims[k], f.anim_now);
        }
    }
    if (captured) *captured = all;
    return out;
}

// mac5: each high-detail unit's items (hi_unit, then its instances hi_inst) with the world-space box of their
// vertices (the model's draw ranges: items k map to model.draws[k - item_base])
void View::build_track_boxes() {
    track_boxes.clear();
    std::map<int, std::vector<int>> by_unit;
    for (const auto& [u, ks] : hi_unit) if (!skip_units.count(u)) by_unit[u].insert(by_unit[u].end(), ks.begin(), ks.end());
    for (const auto& [u, ks] : hi_inst) if (!skip_units.count(u)) by_unit[u].insert(by_unit[u].end(), ks.begin(), ks.end());
    for (auto& [u, ks] : by_unit) {
        UnitBox b{{1e30f, 1e30f, 1e30f}, {-1e30f, -1e30f, -1e30f}, ks, {}};
        bool any = false;
        for (int k : ks) {
            const std::size_t d = std::size_t(k) - hi.item_base;
            if (std::size_t(k) < hi.item_base || d >= hi.model.draws.size()) { any = false; break; }   // no range: never cull
            const auto& r = hi.model.draws[d];
            float lo[3] = {1e30f, 1e30f, 1e30f}, hi3[3] = {-1e30f, -1e30f, -1e30f};
            bool got = false;
            for (std::uint32_t i = r.first_index; i < r.first_index + r.index_count && i < hi.model.indices.size(); ++i) {
                const std::uint32_t vi = hi.model.indices[i];
                if (vi >= hi.model.vertices.size()) continue;
                const float* p = hi.model.vertices[vi].pos;
                for (int a = 0; a < 3; ++a) { lo[a] = std::min(lo[a], p[a]); hi3[a] = std::max(hi3[a], p[a]); }
                got = true;
            }
            if (!got) { b.boxes.push_back({-1e30f, -1e30f, -1e30f, 1e30f, 1e30f, 1e30f}); continue; }   // (drawcull: never culled)
            if (hi.items[std::size_t(k)].shading == b3gfx::Shading::kTrack && hi.items[std::size_t(k)].track_type == 3)
                b.boxes.push_back({-1e30f, -1e30f, -1e30f, 1e30f, 1e30f, 1e30f});   // (drawcull: a line mesh's far ends are in its normals: never culled)
            else b.boxes.push_back({});   // (set below)
            const float* M = hi.items[std::size_t(k)].model;   // the item's placement (column-major; identity for the track)
            std::array<float, 6> ib = {1e30f, 1e30f, 1e30f, -1e30f, -1e30f, -1e30f};   // drawcull: this item's own world box
            for (int c = 0; c < 8; ++c) {
                const float x = (c & 1) ? hi3[0] : lo[0], y = (c & 2) ? hi3[1] : lo[1], z = (c & 4) ? hi3[2] : lo[2];
                const float w[3] = {M[0] * x + M[4] * y + M[8] * z + M[12], M[1] * x + M[5] * y + M[9] * z + M[13],
                                    M[2] * x + M[6] * y + M[10] * z + M[14]};
                for (int a = 0; a < 3; ++a) {
                    b.lo[a] = std::min(b.lo[a], w[a]); b.hi[a] = std::max(b.hi[a], w[a]);
                    ib[std::size_t(a)] = std::min(ib[std::size_t(a)], w[a]); ib[std::size_t(3 + a)] = std::max(ib[std::size_t(3 + a)], w[a]);
                }
            }
            if (b.boxes.back()[0] <= b.boxes.back()[3] && b.boxes.back()[0] < -1e29f) {}   // (a line: kept whole)
            else b.boxes.back() = ib;
            any = true;
        }
        if (!any) { for (int a = 0; a < 3; ++a) { b.lo[a] = -1e30f; b.hi[a] = 1e30f; } }
        if (b.boxes.size() != b.items.size()) b.boxes.assign(b.items.size(), {-1e30f, -1e30f, -1e30f, 1e30f, 1e30f, 1e30f});   // (an early break: none culled)
        track_boxes.push_back(std::move(b));
    }
}

// mergefar (3.2): the clusters and their merged groups (View::merge_clusters, view.h)
void View::build_merge(b3gfx::Device& dev) {
    merge_rev = items_rev;
    merge_clusters.clear();
    merge_flag.assign(track_boxes.size(), {});
    if (merge_ib != b3gfx::kNone) dev.release_buffer(merge_ib);
    merge_ib = b3gfx::kNone;
    static const std::size_t per = [] { const char* e = std::getenv("B3_MERGE_UNITS"); return e && std::atoi(e) > 0 ? std::size_t(std::atoi(e)) : std::size_t(8); }();
    std::set<int> anim(hi.anim_items.begin(), hi.anim_items.end());
    const auto identity = [](const float* m) {
        for (int i = 0; i < 16; ++i) if (m[i] != ((i % 5) == 0 ? 1.0f : 0.0f)) return false;
        return true;
    };
    std::vector<std::uint32_t> idx;
    std::size_t left[7] = {};   // the draws not merged: not a track draw, a line, alpha-tested, blended, placed (an instance), animated, no range
    for (std::size_t c0 = 0; c0 < track_boxes.size(); c0 += per) {
        MergeCluster cl{{1e30f, 1e30f, 1e30f}, {-1e30f, -1e30f, -1e30f}, {}, {}};
        std::vector<std::pair<b3gfx::DrawItem, std::vector<std::size_t>>> groups;   // a state -> its items (in list order), by first item
        for (std::size_t u = c0; u < std::min(c0 + per, track_boxes.size()); ++u) {
            const UnitBox& b = track_boxes[u];
            cl.units.push_back(u);
            for (int a = 0; a < 3; ++a) { cl.lo[a] = std::min(cl.lo[a], b.lo[a]); cl.hi[a] = std::max(cl.hi[a], b.hi[a]); }
            merge_flag[u].assign(b.items.size(), 0);
            for (std::size_t i = 0; i < b.items.size(); ++i) {
                const std::size_t k = std::size_t(b.items[i]);
                const b3gfx::DrawItem& it = hi.items[k];
                const std::array<float, 6>& ib = b.boxes[i];
                const int why = it.shading != b3gfx::Shading::kTrack || it.overlay || it.effect || it.post_fog || it.car_ ? 0
                              : it.track_type == 3 ? 1 : it.blend != b3gfx::Blend::kOpaque ? (it.blend == b3gfx::Blend::kAlphaTest ? 2 : 3)
                              : !identity(it.model) ? 4 : anim.count(int(k)) ? 5 : (!it.index_count || ib[0] < -1e29f) ? 6 : -1;
                if (why >= 0) { ++left[why]; continue; }
                b3gfx::DrawItem key = it;   // (its state: every field but the range and the box)
                key.first_index = key.index_count = 0;
                for (float& v : key.bounds) v = 0.0f;
                auto g = std::find_if(groups.begin(), groups.end(), [&](const auto& e) { return e.first == key; });
                if (g == groups.end()) g = groups.insert(groups.end(), {key, {}});
                g->second.push_back(k);
                merge_flag[u][i] = 1;
            }
        }
        for (const auto& [key, ks] : groups) {
            MergeGroup mg;
            mg.rep = ks.front();
            mg.first = std::uint32_t(idx.size());
            for (int a = 0; a < 3; ++a) { mg.lo[a] = 1e30f; mg.hi[a] = -1e30f; }
            for (const std::size_t k : ks) {
                const b3gfx::DrawItem& it = hi.items[k];
                const std::size_t e = std::min<std::size_t>(std::size_t(it.first_index) + it.index_count, hi.model.indices.size());
                idx.insert(idx.end(), hi.model.indices.begin() + std::ptrdiff_t(it.first_index), hi.model.indices.begin() + std::ptrdiff_t(e));
                for (int a = 0; a < 3; ++a) { mg.lo[a] = std::min(mg.lo[a], it.bounds[a]); mg.hi[a] = std::max(mg.hi[a], it.bounds[3 + a]); }
            }
            mg.count = std::uint32_t(idx.size()) - mg.first;
            cl.groups.push_back(mg);
        }
        merge_clusters.push_back(std::move(cl));
    }
    if (!idx.empty()) merge_ib = dev.create_index_buffer(idx.data(), idx.size());
    if (merge_ib == b3gfx::kNone) merge_clusters.clear();   // (no buffer: every unit as before)
    std::size_t gs = 0, ms = 0;
    for (const MergeCluster& c : merge_clusters) gs += c.groups.size();
    for (const auto& f : merge_flag) for (const char x : f) ms += std::size_t(x);
    std::fprintf(stderr, "[b3live] mergefar: %zu clusters of %zu units, %zu draws merged into %zu (%zu indices); not merged: %zu other, %zu lines, "
                 "%zu alpha-tested, %zu blended, %zu placed, %zu animated, %zu no range\n", merge_clusters.size(), per, ms, gs, idx.size(), left[0], left[1],
                 left[2], left[3], left[4], left[5], left[6]);
}

namespace { bool file_shadow(const std::vector<std::uint8_t>& b, Vehicle::Shadow& s); }   // below (fe2)

// reflect-tunnel: see view.h. kNone (the sky alone) when off, when CAR REFLECTIONS is Off, without the car or the
// capture's inputs, or when the game's switch D_00665F20 is clear.
std::uint32_t View::env_world_map(b3gfx::Device& dev, const Frame& f, const std::vector<ModelHead>& heads,
                                  const b3view::CarGlobals* globals) {
    if (!car_env_world || car_reflect == 0 || f.env_track == 0 || f.env_car == 0 || !sky.has_enviro) return b3gfx::kNone;
    const Vehicle* car = nullptr;
    for (const auto& v : f.vehicles) if (v.kind == VehicleKind::kRaceCar && v.id == f.env_car) car = &v;
    if (!car || car->model < 0 || std::size_t(car->model) >= heads.size()) return b3gfx::kNone;
    // reflect2: REFLECTION UPDATE every second frame: per view (its car), every other call returns the map drawn the call
    // before (env_slot is not stepped, so the next map goes to the other slot and the kept one stays as it is)
    EnvKeep* keep = nullptr;
    if (env_every_second) {
        for (EnvKeep& k : env_keep) if (!keep && k.car == f.env_car && k.calls) keep = &k;   // this view's
        for (EnvKeep& k : env_keep) if (!keep && !k.calls) keep = &k;                         // else a free one
        if (!keep) keep = &env_keep[0];
        if (keep->car != f.env_car || !keep->calls) *keep = EnvKeep{f.env_car};
        if (keep->calls++ % 2 == 1 && keep->map != b3gfx::kNone) return keep->map;
    }
    // BuildCustomCameraData's lEnvMapCentre: the car's matrix applied to the middle of its box (+0xE80 / +0xE90)
    Vehicle::Shadow box;
    const int file = vehicle_file(*car, heads);
    if (file < 0 || !file_shadow(cars[std::size_t(file)].full(), box)) return b3gfx::kNone;
    b3gfx::EnvPass ep;
    float mid[3];
    for (int k = 0; k < 3; ++k) mid[k] = 0.5f * (box.sup[k] + box.inf[k]);
    for (int k = 0; k < 3; ++k) ep.centre[k] = mid[0] * car->main.r[0][k] + mid[1] * car->main.r[1][k] + mid[2] * car->main.r[2][k] + car->main.r[3][k];
    const float up[3] = {0, 1, 0};
    b3view::frame_params(sky, ep.centre, up, false, false, ep.fp);
    ep.fp.present_scale = 1.0f;
    ep.zfar = env_far;   // reflect2: REFLECTION DISTANCE (100: the game's)
    ep.face = env_face;  // reflect2 D: REFLECTION RESOLUTION (128: the game's)
    // (diagnostics: B3_ENV_FACE_CYCLE=<n> switches 128 / 256 every n maps, as toggling the row live does: render_env's
    // targets are made again at the new size each time)
    if (static const int cyc = [] { const char* e = std::getenv("B3_ENV_FACE_CYCLE"); return e ? std::atoi(e) : 0; }(); cyc > 0) {
        static unsigned calls = 0;
        ep.face = (calls++ / unsigned(cyc)) % 2 ? 256 : 128;
    }
    if (lo_boxes.size() != lo.items.size()) {
        lo_boxes.assign(lo.items.size(), {1, 1, 1, 0, 0, 0});
        for (std::size_t k = 0; k < lo.items.size(); ++k) {
            const std::size_t d = k - lo.item_base;
            if (k < lo.item_base || d >= lo.model.draws.size()) continue;
            const auto& r = lo.model.draws[d];
            float a[3] = {1e30f, 1e30f, 1e30f}, b[3] = {-1e30f, -1e30f, -1e30f};
            bool got = false;
            for (std::uint32_t i = r.first_index; i < r.first_index + r.index_count && i < lo.model.indices.size(); ++i) {
                const std::uint32_t vi = lo.model.indices[i];
                if (vi >= lo.model.vertices.size()) continue;
                const float* p = lo.model.vertices[vi].pos;
                for (int c = 0; c < 3; ++c) { a[c] = std::min(a[c], p[c]); b[c] = std::max(b[c], p[c]); }
                got = true;
            }
            if (!got) continue;
            const float* M = lo.items[k].model;
            std::array<float, 6> w = {1e30f, 1e30f, 1e30f, -1e30f, -1e30f, -1e30f};
            for (int c = 0; c < 8; ++c) {
                const float x = (c & 1) ? b[0] : a[0], y = (c & 2) ? b[1] : a[1], z = (c & 4) ? b[2] : a[2];
                const float q[3] = {M[0] * x + M[4] * y + M[8] * z + M[12], M[1] * x + M[5] * y + M[9] * z + M[13], M[2] * x + M[6] * y + M[10] * z + M[14]};
                for (int i = 0; i < 3; ++i) { w[std::size_t(i)] = std::min(w[std::size_t(i)], q[i]); w[std::size_t(3 + i)] = std::max(w[std::size_t(3 + i)], q[i]); }
            }
            lo_boxes[k] = w;
        }
    }
    const float kw = float(ep.face) / float(ep.face - 2);   // render_env's widened faces
    // the faces a world box (lo xyz, hi xyz; lo > hi: no box, every face) reaches within `reach` of the centre; 0: none
    const auto face_mask = [&](const std::array<float, 6>& w, float reach) -> std::uint8_t {
        if (!(w[0] <= w[3])) return 0x3F;
        float d2 = 0;   // the box's distance from the centre against the env cameras' far plane
        for (int i = 0; i < 3; ++i) {
            const float e = std::max({w[std::size_t(i)] - ep.centre[i], 0.0f, ep.centre[i] - w[std::size_t(3 + i)]});
            d2 += e * e;
        }
        if (d2 > reach * reach) return 0;
        std::uint8_t mask = 0;
        for (int fc = 0; fc < 6; ++fc) {
            float F[3], R[3], U[3];
            b3gfx::env_face(fc, F, R, U);
            int out[5] = {0, 0, 0, 0, 0};
            for (int c = 0; c < 8; ++c) {
                const float p[3] = {((c & 1) ? w[3] : w[0]) - ep.centre[0], ((c & 2) ? w[4] : w[1]) - ep.centre[1], ((c & 4) ? w[5] : w[2]) - ep.centre[2]};
                const float x = R[0] * p[0] + R[1] * p[1] + R[2] * p[2], y = U[0] * p[0] + U[1] * p[1] + U[2] * p[2];
                const float z = (F[0] * p[0] + F[1] * p[1] + F[2] * p[2]) * kw;
                out[0] += x < -z; out[1] += x > z; out[2] += y < -z; out[3] += y > z; out[4] += z <= 0.0f;
            }
            bool cull = false;
            for (int q = 0; q < 5; ++q) cull = cull || out[q] == 8;
            if (!cull) mask |= std::uint8_t(1U << fc);
        }
        return mask;
    };
    std::set<int> done;
    for (int j = 0; j < 17; ++j) {
        const int u = f.env_unit[j];
        // env cameras 1..3: bits 2..7 (reflect2: further than the game's 100 m, every streamed slot, culled by distance)
        if (u < 0 || (env_far <= 100.0f && ((f.vis[j] >> 2) & 0x3F) == 0) || !done.insert(u).second) continue;
        const auto it = lo_unit.find(u);
        if (it == lo_unit.end()) continue;
        for (int k : it->second) {
            if (k < 0 || std::size_t(k) >= lo.items.size()) continue;
            const std::uint8_t mask = face_mask(lo_boxes[std::size_t(k)], ep.zfar);
            if (!mask) continue;
            ep.items.push_back(lo.items[std::size_t(k)]);
            ep.faces.push_back(mask);
        }
    }
    std::size_t prop_seen = 0, prop_boxed = 0, prop_in = 0;   // (B3_ENV_TRACE)
    const std::size_t track_items = ep.items.size();
    if (env_props && f.props_off != 1) {   // reflect2: REFLECTION DETAIL Track and props
        const float reach = std::min(ep.zfar, kEnvPropReach);
        const auto prop_box = [&](int k, const float* M) {   // the hi item's mesh box under the model matrix M (column major)
            std::array<float, 6> w = {1, 1, 1, 0, 0, 0};
            if (k < 0 || std::size_t(k) >= hi_local_boxes.size()) return w;
            auto& b = hi_local_boxes[std::size_t(k)];
            if (b[0] == 2.0f && b[3] == 0.0f) {   // its mesh's box in its own space, once
                b = {1, 1, 1, 0, 0, 0};
                const std::size_t d = std::size_t(k) - hi.item_base;
                if (std::size_t(k) >= hi.item_base && d < hi.model.draws.size()) {
                    const auto& r = hi.model.draws[d];
                    std::array<float, 6> m = {1e30f, 1e30f, 1e30f, -1e30f, -1e30f, -1e30f};
                    for (std::uint32_t i = r.first_index; i < r.first_index + r.index_count && i < hi.model.indices.size(); ++i) {
                        const std::uint32_t vi = hi.model.indices[i];
                        if (vi >= hi.model.vertices.size()) continue;
                        const float* p = hi.model.vertices[vi].pos;
                        for (int c = 0; c < 3; ++c) { m[std::size_t(c)] = std::min(m[std::size_t(c)], p[c]); m[std::size_t(3 + c)] = std::max(m[std::size_t(3 + c)], p[c]); }
                    }
                    if (m[0] <= m[3]) b = m;
                }
            }
            if (!(b[0] <= b[3])) return w;
            w = {1e30f, 1e30f, 1e30f, -1e30f, -1e30f, -1e30f};
            for (int c = 0; c < 8; ++c) {
                const float x = (c & 1) ? b[3] : b[0], y = (c & 2) ? b[4] : b[1], z = (c & 4) ? b[5] : b[2];
                const float q[3] = {M[0] * x + M[4] * y + M[8] * z + M[12], M[1] * x + M[5] * y + M[9] * z + M[13], M[2] * x + M[6] * y + M[10] * z + M[14]};
                for (int i = 0; i < 3; ++i) { w[std::size_t(i)] = std::min(w[std::size_t(i)], q[i]); w[std::size_t(3 + i)] = std::max(w[std::size_t(3 + i)], q[i]); }
            }
            return w;
        };
        if (hi_local_boxes.size() != hi.items.size()) hi_local_boxes.assign(hi.items.size(), {2, 2, 2, 0, 0, 0});   // 2 > 0: not yet
        const auto add = [&](const b3gfx::DrawItem& d, int k) {
            ++prop_seen;
            const auto w = prop_box(k, d.model);
            if (!(w[0] <= w[3])) return;   // (a prop without a box is left out: never every face)
            ++prop_boxed;
            if (const std::uint8_t mask = face_mask(w, reach)) { ep.items.push_back(d); ep.faces.push_back(mask); ++prop_in; }
        };
        for (int k : always) {   // the static props draw_list draws (not the hidden / dynamised ones)
            const auto ip = item_prop.find(k);
            if (ip == item_prop.end() || std::binary_search(f.hidden.begin(), f.hidden.end(), std::uint16_t(ip->second))) continue;
            if (std::size_t(k) < hi.items.size()) add(hi.items[std::size_t(k)], k);
        }
        for (const auto& p : f.props) {   // the dynamic list, at the placements' live matrices
            const auto it = prop_items.find(p.placement);
            if (it == prop_items.end()) continue;
            for (int k : it->second) {
                if (k < 0 || std::size_t(k) >= hi.items.size()) continue;
                b3gfx::DrawItem d = hi.items[std::size_t(k)];
                to_colmajor(p.m, d.model);
                add(d, k);
            }
        }
        // the streamed units' instances (lamp posts, signs, gantries, barriers: each unit's +0x3E list, hi_inst), as
        // draw_list draws them for the streamed slots; the game itself pushes only the ones flagged +0x3E & 2 into its
        // env cameras [L draft 0x21C780], so this is more than the PS2 shows
        std::set<int> inst_done;
        for (int j = 0; j < 17; ++j) {
            const int u = f.slot_unit[j];
            if (u < 0 || !inst_done.insert(u).second || skip_units.count(u)) continue;
            if (const auto it = hi_inst.find(u); it != hi_inst.end())
                for (int k : it->second)
                    if (k >= 0 && std::size_t(k) < hi.items.size()) add(hi.items[std::size_t(k)], k);
        }
    }
    std::size_t car_in = 0;   // (B3_ENV_TRACE)
    if (env_cars && globals) {   // reflect2 C: the other vehicles near the centre, coarse, without their own reflections
        std::vector<Vehicle> near;
        for (const Vehicle& v : f.vehicles) {
            if (v.id == f.env_car) continue;   // (the car the map is round: its own body is not in its reflection)
            float d2 = 0;
            for (int k = 0; k < 3; ++k) d2 += (v.main.r[3][k] - ep.centre[k]) * (v.main.r[3][k] - ep.centre[k]);
            if (d2 < kEnvCarReach * kEnvCarReach) near.push_back(v);
        }
        if (!near.empty()) {
            b3view::CarGlobals g = *globals;
            g.env_world = b3gfx::kNone;
            std::vector<b3gfx::DrawItem> cars_out;
            const int lod_was = car_lod;
            car_lod = 1;
            vehicle_draws(dev, f.cam, near, f.vehicles, heads, false, ep.centre, g, cars_out, false,
                          night_on(f) || rain_on(f) ? tail_level() : -1.0f);
            car_lod = lod_was;
            for (b3gfx::DrawItem& d : cars_out) {
                if (d.shading != b3gfx::Shading::kCar) continue;
                b3gfx::CarParams& c = d.car_mut();
                c.env_mode = 0;   // no env pass on a car in a reflection (and nothing samples the map being drawn)
                c.env_world = b3gfx::kNone;
                c.env_texture = b3gfx::kNone;
                c.reflect = 0.0f;
                const float* M = d.model;   // a car part's box: 3 m round its origin (no mesh boxes for car parts)
                const std::array<float, 6> w = {M[12] - 3.0f, M[13] - 3.0f, M[14] - 3.0f, M[12] + 3.0f, M[13] + 3.0f, M[14] + 3.0f};
                if (const std::uint8_t mask = face_mask(w, ep.zfar)) { ep.items.push_back(d); ep.faces.push_back(mask); ++car_in; }
            }
        }
    }
    // reflect2 G: at night (with the props in the map) the fixtures glow in it: the gain makes up for the car's night env
    // scale and the grade's world multiplier, which the car pixel takes after the map
    if (env_props && night_on(f)) {
        const float wl = 0.2126f * night.world[0] + 0.7152f * night.world[1] + 0.0722f * night.world[2];
        const float k = night.car[1] * wl;
        ep.night_glow = k > 1e-3f ? std::clamp(1.0f / k, 1.0f, 8.0f) : 1.0f;
    }
    if (std::getenv("B3_ENV_TRACE"))   // diagnostics: what the env map holds this frame
        std::fprintf(stderr, "env: tick %zu car %08x centre %.1f %.1f %.1f items %zu (track %zu; props %zu of %zu boxed, %zu seen; car draws %zu; far %.0f; night glow %.2f)\n",
                     f.tick, unsigned(f.env_car), ep.centre[0], ep.centre[1], ep.centre[2], ep.items.size(), track_items, prop_in, prop_boxed,
                     prop_seen, car_in, double(ep.zfar), double(ep.night_glow));
    if (ep.items.empty()) { if (keep) keep->map = b3gfx::kNone; return b3gfx::kNone; }   // nothing within reach: the sky alone
    const int slot = env_slot;
    env_slot ^= 1;
    const std::uint32_t map = dev.render_env(slot, ep);
    if (keep) keep->map = map;
    return map;
}

// popin (diagnostics, B3_POPIN_PROBE=1): what appears late. Per game tick, the static items of the track scene (the
// high and LOD scenes' items, keyed by buffer, range and placement) that are in this tick's list and were not in the
// last tick's, with their box well inside the picture (the game camera at its own 4:3 field; 5 % margin) and at least
// kMinPx pixels of a 640 x 448 frame: one line each with the kind (unit, instance, backdrop, prop, barrier, lod unit,
// other), distance and size. Vehicles: their first draw and each LOD switch, with the distance and on-screen size.
bool View::popin_probe_on() {
    static const bool on = [] { const char* e = std::getenv("B3_POPIN_PROBE"); return e && *e == '1'; }();
    return on;
}
namespace {
struct ItemKey {
    std::uint32_t vb, ib, first, count;
    std::int32_t x, y, z;   // the placement's translation in cm
    bool operator<(const ItemKey& o) const {
        return std::tie(vb, ib, first, count, x, y, z) < std::tie(o.vb, o.ib, o.first, o.count, o.x, o.y, o.z);
    }
};
ItemKey item_key(const b3gfx::DrawItem& d) {
    return {d.vertices, d.indices, d.first_index, d.index_count, std::int32_t(std::lround(d.model[12] * 100.0f)),
            std::int32_t(std::lround(d.model[13] * 100.0f)), std::int32_t(std::lround(d.model[14] * 100.0f))};
}
struct ProbeItem { const char* kind; int k; bool lo; };
struct ProbeState {
    std::map<ItemKey, ProbeItem> lookup;
    std::map<ItemKey, std::array<float, 6>> boxes;   // world lo / hi
    std::set<ItemKey> last;
    std::size_t last_tick = std::size_t(-1);
    std::map<std::uint32_t, int> vlod;               // vehicle id -> LOD last tick
    std::map<std::uint32_t, std::size_t> vseen;      // vehicle id -> last tick drawn
    float cam_fwd[3] = {0, 0, 0}, cam_pos[3] = {0, 0, 0}, cam_half_h = 0;
};
ProbeState& probe() { static ProbeState s; return s; }
// the box's screen rectangle (NDC) and whether it is wholly in front of the camera
bool probe_rect(const Camera& cam, const float lo[3], const float hi[3], float r[4], float& dist) {
    float m[16];
    game_view_proj(cam, cam.half_h > 0 ? cam.half_w / cam.half_h : 4.0f / 3.0f, m);
    r[0] = r[1] = 1e30f; r[2] = r[3] = -1e30f;
    for (int c = 0; c < 8; ++c) {
        const float x = (c & 1) ? hi[0] : lo[0], y = (c & 2) ? hi[1] : lo[1], z = (c & 4) ? hi[2] : lo[2];
        const float cx = m[0] * x + m[4] * y + m[8] * z + m[12], cy = m[1] * x + m[5] * y + m[9] * z + m[13];
        const float cw = m[3] * x + m[7] * y + m[11] * z + m[15];
        if (cw <= 0.05f) return false;
        r[0] = std::min(r[0], cx / cw); r[1] = std::min(r[1], cy / cw); r[2] = std::max(r[2], cx / cw); r[3] = std::max(r[3], cy / cw);
    }
    float d2 = 0;
    for (int a = 0; a < 3; ++a) { const float c = 0.5f * (lo[a] + hi[a]) - cam.m.r[3][a]; d2 += c * c; }
    dist = std::sqrt(d2);
    return true;
}
}  // namespace
void View::popin_probe(const Frame& f, const std::vector<b3gfx::DrawItem>& out) {
    ProbeState& P = probe();
    if (P.lookup.empty()) {
        auto add = [&](const b3view::Scene& sc, bool lo, const std::map<int, std::vector<int>>& m, const char* kind) {
            for (const auto& [u, ks] : m) for (int k : ks) P.lookup.emplace(item_key(sc.items[std::size_t(k)]), ProbeItem{kind, k, lo});
        };
        add(hi, false, hi_unit, "unit");
        add(hi, false, hi_inst, "instance");
        add(hi, false, backdrop, "backdrop");
        add(hi, false, barrier, "barrier");
        add(lo, true, lo_unit, "lod unit");
        for (int k : always) P.lookup.emplace(item_key(hi.items[std::size_t(k)]), ProbeItem{"prop", k, false});
    }
    if (f.tick == P.last_tick) return;   // (the same tick drawn again: shots, interpolation)
    bool consecutive = P.last_tick != std::size_t(-1) && f.tick == P.last_tick + 1;
    // a camera cut (turned more than ~8 degrees, moved more than 5 m or zoomed more than 2 % in a tick) shows a new view:
    // not a pop
    {
        float dot = 0, d2 = 0;
        for (int a = 0; a < 3; ++a) { dot += f.cam.m.r[2][a] * P.cam_fwd[a]; d2 += (f.cam.m.r[3][a] - P.cam_pos[a]) * (f.cam.m.r[3][a] - P.cam_pos[a]); }
        const bool cut = dot < 0.99f || d2 > 25.0f || std::fabs(f.cam.half_h - P.cam_half_h) > 0.02f * f.cam.half_h;
        if (consecutive && cut) std::fprintf(stderr, "popin probe: tick %zu camera cut (turn %.1f deg, %.1f m, half_h %.3f -> %.3f)\n", f.tick,
                                             double(std::acos(std::clamp(dot, -1.0f, 1.0f)) * 57.29578f), double(std::sqrt(d2)), double(P.cam_half_h), double(f.cam.half_h));
        consecutive = consecutive && !cut;
        for (int a = 0; a < 3; ++a) { P.cam_fwd[a] = f.cam.m.r[2][a]; P.cam_pos[a] = f.cam.m.r[3][a]; }
        P.cam_half_h = f.cam.half_h;
    }
    std::set<ItemKey> now;
    for (const auto& d : out) {
        if (d.shading != b3gfx::Shading::kTrack) continue;
        const ItemKey key = item_key(d);
        now.insert(key);
        if (!consecutive || P.last.count(key)) continue;
        auto bit = P.boxes.find(key);
        if (bit == P.boxes.end()) {
            std::array<float, 6> b = {1e30f, 1e30f, 1e30f, -1e30f, -1e30f, -1e30f};
            const auto it = P.lookup.find(key);
            const b3view::Scene* sc = it == P.lookup.end() ? nullptr : it->second.lo ? &lo : &hi;
            const std::size_t k = it == P.lookup.end() ? 0 : std::size_t(it->second.k);
            if (sc && k >= sc->item_base && k - sc->item_base < sc->model.draws.size()) {
                const auto& r = sc->model.draws[k - sc->item_base];
                for (std::uint32_t i = r.first_index; i < r.first_index + r.index_count && i < sc->model.indices.size(); ++i) {
                    const std::uint32_t vi = sc->model.indices[i];
                    if (vi >= sc->model.vertices.size()) continue;
                    const float* q = sc->model.vertices[vi].pos;
                    const float w[3] = {d.model[0] * q[0] + d.model[4] * q[1] + d.model[8] * q[2] + d.model[12],
                                        d.model[1] * q[0] + d.model[5] * q[1] + d.model[9] * q[2] + d.model[13],
                                        d.model[2] * q[0] + d.model[6] * q[1] + d.model[10] * q[2] + d.model[14]};
                    for (int a = 0; a < 3; ++a) { b[std::size_t(a)] = std::min(b[std::size_t(a)], w[a]); b[std::size_t(a) + 3] = std::max(b[std::size_t(a) + 3], w[a]); }
                }
            }
            bit = P.boxes.emplace(key, b).first;
        }
        const auto& b = bit->second;
        if (b[0] > b[3]) continue;   // (no box: unknown item)
        float r[4], dist = 0;
        if (!probe_rect(f.cam, &b[0], &b[3], r, dist)) continue;
        if (r[0] < -0.95f || r[2] > 0.95f || r[1] < -0.95f || r[3] > 0.95f) continue;   // entering at the edge: not a pop
        const float px = (r[2] - r[0]) * 320.0f * (r[3] - r[1]) * 224.0f;
        if (px < 30.0f) continue;
        const auto it = P.lookup.find(key);
        std::fprintf(stderr, "popin probe: tick %zu %s item %d dist %.0f m box %.0f px at (%.0f, %.0f)\n", f.tick,
                     it == P.lookup.end() ? "other" : it->second.kind, it == P.lookup.end() ? -1 : it->second.k, double(dist),
                     double(px), double(160.0f * (r[0] + r[2]) + 320.0f), double(224.0f - 112.0f * (r[1] + r[3])));
    }
    P.last = std::move(now);
    P.last_tick = f.tick;
}
void View::popin_vehicle(const Camera& cam, const Vehicle& v, int lod) {
    ProbeState& P = probe();
    const std::size_t t = frame_tick_;
    float lo[3], hi3[3];
    for (int a = 0; a < 3; ++a) { lo[a] = v.main.r[3][a] - 2.0f; hi3[a] = v.main.r[3][a] + 2.0f; }
    float r[4], dist = 0;
    const bool on = probe_rect(cam, lo, hi3, r, dist) && r[2] > -1.0f && r[0] < 1.0f && r[3] > -1.0f && r[1] < 1.0f;
    const float px = on ? (r[2] - r[0]) * 320.0f : 0.0f;
    const char* kind = v.kind == VehicleKind::kRaceCar ? "race car" : v.kind == VehicleKind::kTraffic ? "traffic" : "crashed";
    const auto s = P.vseen.find(v.id);
    if (s == P.vseen.end() || s->second + 1 < t)
        std::fprintf(stderr, "popin probe: tick %zu %s %08X drawn from dist %.0f m (%s, %.0f px wide) lod %d\n", t, kind,
                     unsigned(v.id), double(dist), on ? "on screen" : "off screen", double(px), lod);
    else if (const auto l = P.vlod.find(v.id); l != P.vlod.end() && l->second != lod && on)
        std::fprintf(stderr, "popin probe: tick %zu %s %08X lod %d -> %d at dist %.0f m (%.0f px wide)\n", t, kind,
                     unsigned(v.id), l->second, lod, double(dist), double(px));
    if (s == P.vseen.end() || s->second != t) P.vlod[v.id] = lod;
    P.vseen[v.id] = t;
}

void View::draw_list(b3gfx::Device& dev, const Frame& f, const std::vector<ModelHead>& heads, bool game_cull,
                     const float eye[3], std::vector<b3gfx::DrawItem>& out) {
    nemesis_slot = f.nemesis_slot;   // nemesis: its car's livery (draw_paint)
    chosen_paints = f.chosen_paints;   // wtcolours
    if (track_job.valid() || track_hd_job.valid()) drop_room_jobs();   // roommem: no room in a race
    if (night_win_dirty) {   // nightlights4: the windows' table (the lights files' cells lines), at the route's night load
        night_win_dirty = false;
        for (b3gfx::TextureId& t : night_win_tex) {
            if (t != b3gfx::kNone) dev.release_texture(t);
            t = b3gfx::kNone;
        }
        const b3night::WindowTable& wt = night_win_table;
        if (wt.slots > 0) {
            const std::uint32_t h = std::uint32_t(wt.slots / wt.width);
            night_win_tex[0] = dev.create_texture({b3gfx::TextureLevel{wt.width, int(h), wt.keys.data()}});
            night_win_tex[1] = dev.create_texture({b3gfx::TextureLevel{wt.width, int(h), wt.vals.data()}});
        }
        if (!wt.rects.empty())   // nightlights6: the window rectangles
            night_win_tex[2] = dev.create_texture({b3gfx::TextureLevel{wt.rect_width, int(wt.rects.size() / (std::size_t(wt.rect_width) * 4)), wt.rects.data()}});
    }
    if (rain_on(f) && !rain_dry_built) rain_dry_build();   // weather: rain chosen after the load (the roofs' dry draws)
    hud_mirror = f.mirror;   // gameopts: the markers hud_list places next follow this frame's mirror
    frame_tick_ = f.tick;    // popin (diagnostics): the tick popin_vehicle logs
    orbit_away[0] = f.orbit_away[0];   // orbitcam1 (the HUD's markers, hud_list)
    orbit_away[1] = f.orbit_away[1];
    marker_takedown[0] = f.cam.takedown;   // takedowncam (the markers in takedown mode)
    marker_takedown[1] = f.cam2.takedown;
    // perf1: per-stage CPU times for b3replay --profile (prof_on)
    auto lap = [this, t = prof_on ? prof_clock() : 0](int k) mutable { if (!prof_on) return; const std::uint64_t n = prof_clock(); prof_ns[std::size_t(k)] += n - t; t = n; };
    if (animate) {   // animated track materials (anim1): frame textures and UV scroll of the route's items for this frame
        const auto st = anim_states(f);
        b3view::animate(hi, st);
        b3view::animate(lo, st);
    }
    {
        // perf1 (§33.7): a free camera gets the cloud layer faded at its open top; B3SKY_SKIP (diagnostics) leaves out sky
        // items by bit (0, 1: the dome, 2: the clouds)
        const char* skip = std::getenv("B3SKY_SKIP");
        const unsigned m = skip ? unsigned(std::strtoul(skip, nullptr, 0)) : 0U;
        for (std::size_t k = 0; k < sky.items.size(); ++k)
            if (!(m >> k & 1U)) {
                out.push_back(free_view && int(k) == sky.cloud_item ? sky.cloud_free : sky.items[k]);
                rain_sky_tint(f, out.back());
            }
    }
    std::set<int> done;
    if (whole_track && !game_cull) {   // mac5: the whole track (high detail), no streaming pop-in in the distance
        if (track_boxes.empty()) build_track_boxes();
        // frustum cull per unit against the game camera, with a wide horizontal field (aspect 4: nothing a window
        // shows is lost); a free camera draws everything (incar2: but the mirror's, a narrow view of its own, culled too)
        float m[16];
        game_view_proj(f.cam, 4.0f, m);
        // (a box wholly outside one side of that view: x < -w, x > w, y < -w, y > w, or behind the eye)
        const auto outside = [&m](const float lo[3], const float hi[3]) {
            int out[5] = {0, 0, 0, 0, 0};
            for (int c = 0; c < 8; ++c) {
                const float x = (c & 1) ? hi[0] : lo[0], y = (c & 2) ? hi[1] : lo[1], z = (c & 4) ? hi[2] : lo[2];
                const float cx = m[0] * x + m[4] * y + m[8] * z + m[12], cy = m[1] * x + m[5] * y + m[9] * z + m[13];
                const float cw = m[3] * x + m[7] * y + m[11] * z + m[15];
                out[0] += cx < -cw; out[1] += cx > cw; out[2] += cy < -cw; out[3] += cy > cw; out[4] += cw <= 0.0f;
            }
            return out[0] == 8 || out[1] == 8 || out[2] == 8 || out[3] == 8 || out[4] == 8;
        };
        // drawcull (night-lights-distance 3.1): in a unit that is drawn, each of its draws tested against the same view
        // (f.cam is the drawn camera: apply_fov has moved it and widened it for FIELD OF VIEW; the wide horizontal field as
        // the units'), so the meshes of a long unit that lie behind or beside the camera are left out. Shots identical
        // (B3_DRAW_CULL_CHECK); B3_DRAW_CULL=0: every draw of a drawn unit, as before
        static const bool per_draw = [] { const char* e = std::getenv("B3_DRAW_CULL"); return !(e && *e == '0'); }();
        const bool test_draws = per_draw && draw_cull_on && (!free_view || mirror_view_);
        cull_marks.clear();
        const float* eye = f.cam.m.r[3];
        const auto dist2 = [eye](const float lo[3], const float hi[3]) {
            float d2 = 0;
            for (int a = 0; a < 3; ++a) {
                const float e = eye[a], d = e < lo[a] ? lo[a] - e : e > hi[a] ? e - hi[a] : 0.0f;
                d2 += d * d;
            }
            return d2;
        };
        // a unit's draws into `dst` (`merged`: its items drawn in their cluster's groups, left out here)
        const auto emit_unit = [&](const UnitBox& b, std::vector<b3gfx::DrawItem>& dst, const std::vector<char>* merged) {
            bool cull = false;
            if (!free_view || mirror_view_) cull = outside(b.lo, b.hi);
            if (mirror_view_ && !cull) cull = dist2(b.lo, b.hi) > kMirrorFar * kMirrorFar;   // incar2: the mirror's track to kMirrorFar
            if (cull) return;
            for (std::size_t i = 0; i < b.items.size(); ++i) {
                if (merged && i < merged->size() && (*merged)[i]) continue;
                const std::array<float, 6>& ib = b.boxes[i];
                if (test_draws && outside(&ib[0], &ib[3])) {
                    ++draws_culled;
                    if (!draw_cull_check || &dst != &out) continue;
                    cull_marks.push_back(out.size());   // (B3_DRAW_CULL_CHECK: drawn all the same, the bench draws both lists)
                }
                dst.push_back(hi.items[std::size_t(b.items[i])]);
            }
        };
        // mergefar (3.2): a cluster beyond merge_far drawn by its groups (each culled by its own box), then its draws
        // not merged; a nearer one unit by unit as before
        static const float merge_far = [] { const char* e = std::getenv("B3_MERGE_FAR"); return e ? float(std::atof(e)) : 150.0f; }();
        const bool merging = merge_far > 0.0f && !mirror_view_;
        if (merging && merge_rev != items_rev) build_merge(dev);
        const auto emit_merged = [&](std::vector<b3gfx::DrawItem>& dst) {
            for (const MergeCluster& c : merge_clusters) {
                if (dist2(c.lo, c.hi) < merge_far * merge_far) {
                    for (const std::size_t u : c.units) emit_unit(track_boxes[u], dst, nullptr);
                    continue;
                }
                if (!free_view && outside(c.lo, c.hi)) continue;
                for (const MergeGroup& g : c.groups) {
                    if (test_draws && outside(g.lo, g.hi)) continue;
                    b3gfx::DrawItem d = hi.items[g.rep];   // (its state as it is now: the night's tags, the rain's)
                    d.indices = merge_ib;
                    d.first_index = g.first;
                    d.index_count = g.count;
                    for (int a = 0; a < 3; ++a) { d.bounds[a] = g.lo[a]; d.bounds[3 + a] = g.hi[a]; }
                    dst.push_back(d);
                }
                for (const std::size_t u : c.units) emit_unit(track_boxes[u], dst, &merge_flag[u]);
            }
        };
        merge_sec0 = out.size();
        if (merging && !merge_clusters.empty() && !merge_check) {
            emit_merged(out);
        } else {
            for (const UnitBox& b : track_boxes) emit_unit(b, out, nullptr);
            if (merging && merge_check) {   // (B3_MERGE_CHECK: the section merged beside it, for the bench)
                merge_alt.clear();
                emit_merged(merge_alt);
            }
        }
        merge_sec1 = out.size();
    }
    for (int j = 0; j < 17 && !(whole_track && !game_cull); ++j) {
        const int u = f.slot_unit[j];
        if (u < 0 || done.count(u) || (game_cull && (f.vis[j] & 3) == 0) || skip_units.count(u)) continue;
        done.insert(u);
        const bool high = f.slot_kind[j] == 0;
        const auto& items = high ? hi_unit : lo_unit;
        const auto& sc = high ? hi : lo;
        if (auto it = items.find(u); it != items.end()) for (int k : it->second) out.push_back(sc.items[std::size_t(k)]);
        if (auto it = hi_inst.find(u); it != hi_inst.end()) for (int k : it->second) out.push_back(hi.items[std::size_t(k)]);
    }
    // nightlights5: each drawn unit's glow share, faded in over kGlowFadeIn s of the world clock from the frame it is
    // first drawn (the lights' glows follow their units: none before a post streams in)
    // (the whole track drawn -- mac5, the live window: every post is there -- no gate)
    unit_gate = !(whole_track && !game_cull);
    if (unit_gate) {
        const float now = f.fx.now;
        for (auto it = unit_since.begin(); it != unit_since.end();) it = done.count(it->first) ? std::next(it) : unit_since.erase(it);
        int top = -1;
        for (int u : done) {
            unit_since.emplace(u, now);
            top = std::max(top, u);
        }
        unit_alpha.assign(std::size_t(top + 1), 0.0f);
        for (const auto& [u, since] : unit_since)
            if (u >= 0) unit_alpha[std::size_t(u)] = std::clamp((now - since) / kGlowFadeIn, now < since ? 1.0f : 0.0f, 1.0f);
    }
    for (int b : f.backdrops)
        if (auto it = backdrop.find(b); b >= 0 && it != backdrop.end() && !skip_backdrops.count(b))
            for (int k : it->second) {
                out.push_back(hi.items[std::size_t(k)]);
                rain_sky_tint(f, out.back());   // (weather: the backdrops carry the painted sky)
            }
    for (int k : always) {
        if (const auto ip = item_prop.find(k); ip != item_prop.end() &&
            (f.props_off == 1 || std::binary_search(f.hidden.begin(), f.hidden.end(), std::uint16_t(ip->second))))
            continue;   // no props in this mode, or dynamised / gone: CB3PropManager::Render skips state 2
        out.push_back(hi.items[std::size_t(k)]);
    }
    // Water (live2 §20): RenderBeforeVehicles draws, when D_00665F1D is set, the STATIC +0x2C object the camera unit's
    // high block +0x6E names (plain static objects) and the +0x30 object +0x6F names through material type 7, whose
    // program 0x47E300 mirrors every vertex about y = the block's +0x70 [C asm 0x0055-0x005C: view matrix y column
    // negated, translation + 2 level y column]: the river's reflections. Before live2 every water object was drawn
    // as is, so the reflection geometry stood unmirrored over the road (race1's bridge exit: it looked like pop-in).
    // water1 (§21): the reflection's type-7 shading (= type 0, no back-face test), as RenderWater does
    // (b3view::WaterTable::append; the same table draws b3view's water).
    if (f.water_on != 0) water.append(hi, f.current_unit, out, skip_water);
    for (const auto& p : f.props) {   // the dynamic list, at the placements' live matrices (props1)
        const auto it = prop_items.find(p.placement);
        if (it == prop_items.end()) continue;
        for (int k : it->second) {
            b3gfx::DrawItem d = hi.items[std::size_t(k)];
            to_colmajor(p.m, d.model);
            out.push_back(std::move(d));   // allocs (P3): moved, not copied
        }
    }
    if (night_on(f) && !night_texinfo.empty()) night_texlog(out, 0);
    if (popin_probe_on()) popin_probe(f, out);   // popin (diagnostics): static items appearing inside the picture
    lap(0);
    // Cars (render5): RenderVehicle's draws per vehicle, at the LOD the game's Draw code picks from its camera
    frame_now = f.fx.now;   // traffic-popin: the clock the traffic fade-in (Vehicle::since) is measured on
    {
        b3view::CarGlobals g = car_globals;
        if (mirror_view_) g = mirror_env_globals_;   // incar2: the mirror's cars with the main view's map of this frame (no second one)
        else {
            g.env_world = env_world_map(dev, f, heads, &g);   // reflect-tunnel: the track in the env map (reflect2: and the cars)
            mirror_env_globals_ = g;
        }
        vehicle_draws(dev, f.cam, f.vehicles, f.vehicles, heads, game_cull, eye, g, out, true,
                      night_on(f) || rain_on(f) ? tail_level() : -1.0f);
    }
    vehicle_fades.resize(f.vehicles.size());   // traffic-popin: the shadows and lights fade with their cars
    for (std::size_t k = 0; k < f.vehicles.size(); ++k) vehicle_fades[k] = traffic_fade(f.vehicles[k], frame_now, f.cam.m.r[3]);
    if (ghost) ghost_draws(dev, f, eye, out);   // ghost1: the Time Attack ghost (none unless GHOST is on and a lap is loaded)
    lap(1);
    // Effects stage (fx1): CB3World::Render draws RenderShadows and RenderPreFogEffects after the cars, the specular
    // and the props; b3gfx draws DrawItem::effect after everything else, in this order
    fx_stats = EffectStats{};
    effects.particles = show_particles;
    // SUN SHADOWS (§19): where a car casts a sun shadow its blob fades to 30%, so the two do not stack to black (the box and
    // the gate as post_frame and b3gfx's caster pass make them: towards the ENVIRO sun, the moon at night)
    const std::vector<float>* blob = &vehicle_fades;
    std::vector<float> blob_fades;
    b3gfx::FrameParams::SunShadow box;
    if (sun_shadows && sky.has_enviro && (!night_on(f) || night.moon) && show_effects) {
        float L[3];
        if (night_on(f)) moon_direction(sky.enviro.to_sun, L);
        else std::memcpy(L, sky.enviro.to_sun, sizeof L);
        if (sun_shadow_box(f, L, box)) {
            blob_fades = vehicle_fades;
            const float* m = box.view_proj;
            for (std::size_t k = 0; k < f.vehicles.size(); ++k) {
                const float* p = f.vehicles[k].main.r[3];
                const float x = m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12], y = m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13];
                const float in = 1.0f - std::clamp((std::max(std::fabs(x), std::fabs(y)) - 0.85f) / 0.1f, 0.0f, 1.0f);
                blob_fades[k] *= 1.0f - 0.7f * in * b3gfx::sun_shadow_gate(vehicle_sky_open(f.vehicles[k], f.vehicles));
            }
            blob = &blob_fades;
        }
    }
    if (show_effects) effects.draw(dev, f.vehicles, f.fx, out, &fx_stats, blob);
    // night mode (remaster-features §17): the headlight pools, drawn after the frame is darkened (b3gfx's post-fog stage);
    // nightlights (§17.2): only on the presets without the projected beams (night.lights 0; else post_frame's lamps)
    if (night_on(f) && night.lights <= 0 && f.fx.valid) {
        std::vector<float> fades = vehicle_fades;   // gh37: HEADLIGHT DAMAGE: the players' pools as bright as their lamps
        for (std::size_t n = 0; n < f.vehicles.size(); ++n)
            if (const int p = f.vehicles[n].player; p == 0 || p == 1) {
                if (fades.size() <= n) fades.resize(n + 1, 1.0f);
                fades[n] *= player_lamps(f, p).both();
            }
        effects.draw_headlights(dev, f.vehicles, night.shape, night.lamp, out, &fades);
    }
    lap(2);
    // then CB3GameData::Draw after the fog pass, then func_0021C010's STATIC +0x28 entry (crash2)
    crash_draws(f, out);
    if (crash_objects && f.crash.barriers == 1)
        if (const auto it = barrier.find(f.crash.barrier_group); it != barrier.end())
            for (int k : it->second) {
                out.push_back(hi.items[std::size_t(k)]);
                if (night_on(f)) b3night::road_board_tag(out.back(), road_arrows != 0);   // ROAD ARROWS AT NIGHT (arrowglow)
            }
    // Coronas (corona1, §16): CB3EffectsManager::RenderPostFogEffects 0x261E00 draws the three corona arrays after the
    // fog pass and CB3GameData::Draw, when D_00665F2C is set [C matched]. The slots are rebuilt for the displayed
    // vehicles and camera (the camera point +0x1F810 = position - 2 x at: within 0.5 mm of the captured value), so
    // they move with the interpolated cars; light states, boost intensity and its flicker are the tick's.
    // Popcorn (fx2, §19.3): first of RenderPostFogEffects 0x261E00's draws (crash only); the set-up from the tick's game
    // camera, the sprites at the displayed time facing the displayed camera
    lap(3);
    if (show_effects) effects.draw_popcorn(dev, f.fx, f.tick_cam, corona_view ? *corona_view : f.cam, out, &fx_stats);
    if (show_effects) effects.draw_particles(dev, f.fx, out, &fx_stats);   // effects3: the particle arrays (smoke, dust, glass, fire ...)
    lap(4);
    corona_stats = CoronaStats{};
    corona_arrays = CoronaArrays{};
    const CoronaInputs& ci = f.fx.coronas;
    if (show_effects && show_coronas && f.fx.effects_on && ci.valid && ci.k) {
        const Camera& cam = corona_view ? *corona_view : f.cam;
        float pos[3], point[3];
        for (int k = 0; k < 3; ++k) { pos[k] = cam.m.r[3][k]; point[k] = pos[k] - 2.0f * cam.m.r[2][k]; }
        // paint2: the players' boost glow colours (CarPaint::flame_custom; -1 the game's)
        const std::int64_t flame[2] = {car_paint[0].flame_custom ? std::int64_t(car_paint[0].flame_rgb) : -1,
                                       car_paint[1].flame_custom ? std::int64_t(car_paint[1].flame_rgb) : -1};
        // tcfix: TRAFFIC CHECK Revenge: the traffic it never checks blinks its hazard lights (indicators, light groups 5 and
        // 6: bits 0x20 / 0x40, both sides at once) at an indicator's rate (kHazardPeriod), each vehicle in its own phase (drawn
        // only: a copy of the frame's)
        const bool hazards = f.traffic_check == b3native::kTcRevenge;
        auto hazard_bits = [&](std::vector<Vehicle>& vs) {
            const float t = (float(f.tick) + f.alpha) / 60.0f;
            int n = 0, lamps = 0, on = 0;
            for (Vehicle& v : vs) {
                // (B3_HAZARD_ALL=1, a test aid: every traffic vehicle's hazard lights, to see them in a shot)
                static const bool all = std::getenv("B3_HAZARD_ALL") != nullptr;
                if (v.kind != VehicleKind::kTraffic || !v.corona.valid ||
                    !(all || b3native::traffic_hazard(f.traffic_check, v.corona.category, v.corona.flags)))
                    continue;
                ++n;
                if (v.corona_tables && (!v.corona_tables->group[5].empty() || !v.corona_tables->group[6].empty())) ++lamps;
                if (b3native::traffic_hazard_on(t, float((v.id >> 4) % 7u) / 7.0f)) { v.corona.lights |= 0x60; v.corona.hazard = true; ++on; }
            }
            static const bool trace = std::getenv("B3_HAZARD_TRACE") != nullptr;   // (diagnostics: per tick)
            static std::size_t traced = std::size_t(-1);
            if (trace && n && f.tick != traced) {
                traced = f.tick;
                std::printf("[b3hazard] tick %zu: %d traffic vehicles Revenge never checks, %d with indicator lamps, %d lit now\n", f.tick, n, lamps, on);
            }
        };
        if (night_on(f) || rain_on(f) || hazards) {   // night mode, rain: the race cars' and traffic's head and tail lights on (drawn only: a copy of the frame's)
            std::vector<Vehicle> lit = f.vehicles;
            if (night_on(f) || rain_on(f))
                for (Vehicle& v : lit)
                    if (v.corona.valid && v.kind != VehicleKind::kCrashed) {
                        v.corona.lights |= 0x0C;
                        v.corona.tail = tail_level();   // taillights: the tail level, rising to the brake light with the brake
                        v.corona.brake = v.brake;
                    }
            if (hazards) hazard_bits(lit);
            bool has[2] = {false, false};   // gh37: HEADLIGHT DAMAGE's glows (a player whose race car is in the frame)
            for (const Vehicle& v : f.vehicles)
                if (v.kind == VehicleKind::kRaceCar && (v.player == 0 || v.player == 1)) has[v.player] = true;
            const LampGains l0 = has[0] ? player_lamps(f, 0) : LampGains{}, l1 = has[1] ? player_lamps(f, 1) : LampGains{};
            const float head[2][2] = {{l0.left, l0.right}, {l1.left, l1.right}};
            build_coronas(ci, lit, point, pos, corona_arrays, &vehicle_fades, flame, head);
        } else {
            build_coronas(ci, f.vehicles, point, pos, corona_arrays, &vehicle_fades, flame);
        }
        b3gfx::TextureId tex[3];
        for (int a = 0; a < 3; ++a) tex[a] = effects.texture(dev, ci.k->texture[a]);
        coronas.draw(dev, cam, corona_arrays, tex, out, &corona_stats, render_aspect);
        // nightfix: the street lamps' heads (and the billboards' floodlights) as coronas, so the lamps read as lit
        std::vector<CoronaQuad>& quads = scratch_lamps;   // (members: no allocation per frame)
        quads.clear();
        if (night_on(f) || (tunnel_lights == 1 && day_route)) {   // (by day: TUNNEL LIGHTS' halos, §35.4; Glow only: the Xbox looks have none)
            night_lamp_coronas(cam, quads, !night_on(f));
            if (!quads.empty()) coronas.draw_quads(dev, quads, tex[0], out);
        }
        // weather (§38, rain.h wet_reflection): every light's streak on the wet road (the coronas of array 0: head, tail
        // and brake lights, signals; the lamps' heads and fittings), on the ground the cover grid finds below it
        // roadrefl: with ROAD REFLECTIONS the screen-space pass mirrors the lights in the picture, so the streaks are kept for
        // the lights it cannot see (above the picture's top, behind the camera), faded in at the edge; at night on a dry
        // road too, weaker (kRoadReflDryStreak)
        const bool rr_streaks = road_refl > 0 && night_on(f);
        if (rain_on(f) || rr_streaks) {
            std::vector<CoronaQuad>& wet = scratch_wet;
            wet.clear();
            const float wet_gain = rain_on(f) ? 1.0f : kRoadReflDryStreak;
            auto reflect = [&](const float* p, const std::uint8_t* rgb, float size, float gain, float far = 250.0f, float len = 40.0f) {
                float gy = 0;
                CoronaQuad q;
                if (road_refl > 0) gain *= wet_gain * road_refl_offscreen(cam, p);
                if (gain <= 0.0f) return;
                if (!rain_ground(p, gy)) return;
                const float on_road[3] = {p[0], gy + 0.6f, p[2]};   // (a covered road stays dry: no streak)
                if (!rain_sheltered(on_road) && wet_reflection(cam, p, gy, rgb, size, gain, q, far, len)) wet.push_back(q);
            };
            for (const CoronaSlot& s : corona_arrays.slot[0]) {
                CoronaQuad cq;
                if (!corona_quad(cam, s, cq, render_aspect)) continue;
                float hs = 0;
                for (int k = 0; k < 3; ++k) hs += (cq.corner[1][k] - cq.corner[0][k]) * (cq.corner[1][k] - cq.corner[0][k]);
                reflect(s.pos, cq.rgb, 0.5f * std::sqrt(hs), night_on(f) ? 0.85f : 0.7f);
            }
            for (const CoronaQuad& lq : quads) {
                float c[3], hs = 0;
                for (int k = 0; k < 3; ++k) {
                    c[k] = 0.25f * (lq.corner[0][k] + lq.corner[1][k] + lq.corner[2][k] + lq.corner[3][k]);
                    hs += (lq.corner[1][k] - lq.corner[0][k]) * (lq.corner[1][k] - lq.corner[0][k]);
                }
                reflect(c, lq.rgb, 0.5f * std::sqrt(hs), kLampStreakGain, kLampStreakFar, kLampStreakLen);   // (rainhaze)
            }
            wet_layer.draw(dev, wet, tex[0], out);
        }
    }
    // weather (§38, rain.h): the falling rain, after the coronas in the same state (the corona texture's soft ends)
    if (rain_on(f) && show_effects && f.fx.effects_on && ci.valid && ci.k) {
        const Camera& cam = corona_view ? *corona_view : f.cam;
        std::vector<CoronaQuad>& quads = scratch_rain;
        float follow[3];   // (an isolated frame: the followed race car's speed along its heading, from its wheels)
        const float fs = follow_speed(f, follow);
        for (float& c : follow) c *= fs;
        const RainAmount amount = rain_amount(rain_strength_now());   // rainwet: RAIN STRENGTH
        RainLook rl = rain_look;
        rl.count = int(float(rl.count) * amount.streaks);
        rain_layer.build(cam, (double(f.tick) + double(f.alpha)) / 29.97, 1.0f, night_on(f), [this](const float* p) { return rain_sheltered(p); },
                         quads, rl, follow);
        rain_layer.draw(dev, quads, effects.texture(dev, ci.k->texture[0]), out);
        // the spray from the wheels (rain.h Spray): the game's tyre smoke texture as mist, graded with the world
        std::vector<CoronaQuad>& mist = scratch_mist;
        SprayLook sl = spray_look;
        sl.alpha *= amount.spray;
        spray_layer.build(f.vehicles, cam, (double(f.tick) + double(f.alpha)) / 29.97, night_on(f), [this](const float* p) { return rain_sheltered(p); },
                          mist, sl);
        spray_layer.draw(dev, mist, effects.texture(dev, "fxsmoke"), out);
    }
    lap(5);
    // Sparks (fx2, §19.2): RenderPostFogEffects 0x261E00 draws the six spark arrays after the coronas
    if (show_effects) effects.draw_sparks(dev, f.fx, out, &fx_stats);
    // The crash explosion's full-screen flash (§19.4): last of the effects drawn before the blue fill and func_00255C90's fades
    if (show_effects) {
        // B3_FLASH_FORCE=<tick> (a proof aid, drawn only): plays the flash as if the crash time had been stamped at that
        // tick (60 ticks a second), whatever the game did: the scripted scenarios never press the Crashbreaker button
        static const long force_tick = std::getenv("B3_FLASH_FORCE") ? std::atol(std::getenv("B3_FLASH_FORCE")) : -1;
        PostIn forced;
        const PostIn* post = &f.post;
        bool crashed = f.blur.crashed;
        if (force_tick >= 0 && long(f.tick) >= force_tick) {
            forced = f.post;
            forced.inputs = forced.has_crash_obj = true;
            forced.flags &= ~0x2000u;
            forced.crash_time = f.fx.now - float(long(f.tick) - force_tick) / 60.0f;
            post = &forced;
            crashed = true;
        }
        fx_stats.explosion_flash = effects.draw_explosion_flash(dev, f.fx, *post, crashed, corona_view ? *corona_view : f.cam, render_aspect,
                                                                 reduce_flashes, out);
        // issue #17: then func_00255C90's fade (the Signature Takedown camera's photo flashes; Crash mode's white flash)
        // (takedowncam: not the Signature Takedown camera's photo flashes, state 2, while Revenge films this view: its own
        // polaroids stand for them, at the same moments -- B3's own shutter sound stays the game's)
        if (!(f.takedown_fx[0].on && f.post.fade_state == 2))
            fx_stats.effects_fade = effects.draw_effects_fade(dev, f.post, corona_view ? *corona_view : f.cam, render_aspect, reduce_flashes, out);
        // takedowncam: TAKEDOWN CAMERA Revenge's wash and flash for this view (none with Original)
        if (const Frame::TakedownFx& td = f.takedown_fx[0]; td.flash > 0.0f || td.wash > 0.0f)
            effects.draw_takedown_fx(dev, td.flash, td.rgb, td.wash, corona_view ? *corona_view : f.cam, render_aspect, reduce_flashes, out);
    }
    lap(6);
}

// reflect1: PC SETTINGS > CAR REFLECTIONS on the draws added since `first`. 1 Original: the game's env pass untouched; 0 Off:
// the pass dropped (no reflection); 2 Enhanced: the pass replaced by car.frag's Fresnel sky / horizon / sun reflection at
// `strength` (0 where the env map is not the track's sky: the showroom's baked one keeps the game's pass).
void View::apply_car_reflections(std::vector<b3gfx::DrawItem>& out, std::size_t first, float strength) const {
    if (car_reflect == 1) return;
    for (std::size_t k = first; k < out.size(); ++k) {
        b3gfx::CarParams& c = out[k].car_mut();
        if (car_reflect == 0) c.env_mode = 0;
        else c.reflect = c.env_texture == b3gfx::kNone ? 0.0f : strength;
    }
}

// carpaint (paint2, paint3): the player's paint on a car's draws since `first` (the atlas's: the paint map's modes; the
// wheels' draws their tint), the game's paint `game_paint` where the body is the game's. Shared by the cars in the scene
// (vehicle_draws) and the car pages' thumbnails (render_car_picture), so both draw the same paint.
void View::paint_car_items(std::vector<b3gfx::DrawItem>& out, std::size_t first, const b3view::CarModel& cm, const PaintMap& pm,
                           const CarPaint& own, int game_paint) const {
    if (cm.scene.textures.empty()) return;
    const b3gfx::TextureId atlas = cm.scene.textures.front();
    float paint[3], paint2[3];
    if (own.custom) b3asset::custom_paint_texel(own.rgb, paint);
    else for (int c = 0; c < 3; ++c) paint[c] = pm.map.main[std::clamp(game_paint, 0, pm.map.palettes - 1)][c];
    if (own.custom && own.second) b3asset::custom_paint_texel(own.rgb2, paint2);
    else std::memcpy(paint2, paint, sizeof paint2);
    float decal[3], wheel[3];   // paint2: the decals' and the wheels' colours
    b3asset::custom_paint_texel(own.decal_rgb, decal);
    b3asset::custom_paint_texel(own.wheel_rgb, wheel);
    for (std::size_t k = first; k < out.size(); ++k) {
        if (out[k].texture != atlas) continue;
        b3gfx::CarParams& c = out[k].car_mut();
        c.paint_mode = (own.custom ? 1 : 0) | (own.decals ? 0 : 2) | (own.finish == 1 ? 4 : own.finish == 2 ? 8 : own.finish == 3 ? 12 : 0) |
                       (own.decals && own.decal_custom ? 16 : 0) | (c.wheel && own.wheel_custom ? 32 : 0);
        std::memcpy(c.paint3, decal, sizeof c.paint3);
        std::memcpy(c.paint4, wheel, sizeof c.paint4);
        std::memcpy(c.paint, paint, sizeof c.paint);
        std::memcpy(c.paint2, paint2, sizeof c.paint2);
        c.paint_ref = pm.map.ref_level;
        c.paint_mask = pm.tex;
    }
}

// paint3: one car file's picture as the game's car-page thumbnails show a car -- a 3/4 front view from above, on nothing --
// in the game's paint `paint` and, with `own`, the player's paint layers (the same paint code as the car on the page). The
// car is drawn twice, on black and on white: the two give each pixel's coverage (alpha) and its colour. `s`, `ox`, `oy`:
// the framing's scale and offset (NDC) over the default one (a camera ~10 m away, the car about the middle).
// B3_THUMB_YAW / B3_THUMB_PITCH (degrees) / B3_THUMB_FOV / B3_THUMB_GAIN: tuning. false: not ready (the paint map is still
// being made: try again) or not drawable.
bool View::render_car_picture(b3gfx::Device& dev, int file, int paint, const CarPaint* own, float s, float ox, float oy, int w, int h,
                              std::vector<std::uint8_t>& rgba) {
    PictureJob job;
    return car_picture_begin(dev, file, paint, own, s, ox, oy, w, h, job) && car_picture_take(dev, job, true, rgba) == 1;
}

// paint3: a car picture begun (Device::picture_begin, twice: on black and on white); false: none (the paint map still on
// its way, no model)
bool View::car_picture_begin(b3gfx::Device& dev, int file, int paint, const CarPaint* own, float s, float ox, float oy, int w, int h,
                             PictureJob& job) {
    job = PictureJob{};
    if (file < 0 || std::size_t(file) >= cars.size() || w <= 0 || h <= 0) return false;
    const auto t_all = std::chrono::steady_clock::now();
    const PaintMap* pm = own && own->on() ? paint_map(dev, file) : nullptr;
    const double ms_pm = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_all).count();
    if (own && own->on() && !pm && paint_maps.count(file) && paint_maps[file].pending) return false;   // the map on its way
    thumb_model_ = true;   // (a model loaded here only: thumb_only_models)
    const int model_paint = pm && own->custom ? pm->map.ref : paint;
    if (!thumb_wait && !car_model_ready(file, model_paint, 3) && !car_model_async(dev, file, model_paint, 3)) {   // thumbasync
        thumb_model_ = false;
        thumb_busy = true;   // (the HUD built again: the decode on its way)
        return false;
    }
    b3view::CarModel* cm = car_model(dev, file, model_paint, 3);   // (the showroom's detail)
    thumb_model_ = false;
    if (!cm) return false;
    if (!frontend_globals) {
        std::string why;
        if (!b3view::load_car_globals(dev, game, car_globals, &why)) std::fprintf(stderr, "cars: %s (slots 1-4 untextured)\n", why.c_str());
        frontend_globals = true;
    }
    const float yaw = thumb_angles[0] * 3.14159265f / 180.0f, pitch = thumb_angles[1] * 3.14159265f / 180.0f,
                fov = thumb_angles[2] * 3.14159265f / 180.0f;
    // the car about the origin, turned by `yaw`; the camera on the far side of +z, raised by `pitch`, looking at the middle
    const float ca = std::cos(yaw), sa = std::sin(yaw);
    b3view::CarPose pose;
    static const float kSh[9] = {0.3893f, 0.3764f, 0.1550f, -0.0201f, -0.0322f, 0.2018f, 0.1293f, -0.0159f, -0.1250f};   // a studio light
    std::memcpy(pose.sh, kSh, sizeof pose.sh);
    pose.main.r[0][0] = ca; pose.main.r[0][2] = -sa;
    pose.main.r[2][0] = sa; pose.main.r[2][2] = ca;
    pose.body = pose.main;
    const float dist = 10.0f, target[3] = {0.0f, 0.5f, 0.0f};
    const float eye[3] = {target[0], target[1] + std::sin(pitch) * dist, target[2] + std::cos(pitch) * dist};
    float fwd[3] = {target[0] - eye[0], target[1] - eye[1], target[2] - eye[2]};
    const float fl = std::sqrt(fwd[0] * fwd[0] + fwd[1] * fwd[1] + fwd[2] * fwd[2]);
    for (float& v : fwd) v /= fl;
    b3gfx::FrameParams fp;
    b3view::frame_params(sky, eye, fwd, false, false, fp);
    car_frame(fp);
    float vm[16], pr[16], vp[16];
    const float up[3] = {0, 1, 0};
    b3gfx::mat4_look(eye, fwd, up, vm);
    b3gfx::mat4_perspective_reverse_z(fov, float(w) / float(h), 0.05f, pr);
    b3gfx::mat4_mul(pr, vm, vp);
    const float fit[16] = {s, 0, 0, 0, 0, s, 0, 0, 0, 0, 1, 0, ox, oy, 0, 1};   // NDC: x' = s x + ox (column-major)
    b3gfx::mat4_mul(fit, vp, fp.view_proj);
    fp.present_scale = 255.0f / 128.0f;
    std::memcpy(fp.sun_colour, car_globals.sun_colour, sizeof fp.sun_colour);
    std::vector<b3gfx::DrawItem> items;
    b3view::add_car_draws(*cm, car_globals, pose, eye, eye, items);
    if (pm && own) paint_car_items(items, 0, *cm, *pm, *own, paint);
    job.w = w;
    job.h = h;
    job.file = file;
    job.begun_tick = hud_tick;
    const auto tb = std::chrono::steady_clock::now();
    fp.clear[0] = fp.clear[1] = fp.clear[2] = 0.0f;
    job.ids[0] = dev.picture_begin(w, h, fp, items);
    const auto tm = std::chrono::steady_clock::now();
    fp.clear[0] = fp.clear[1] = fp.clear[2] = 1.0f;
    job.ids[1] = job.ids[0] ? dev.picture_begin(w, h, fp, items) : 0;
    if (std::getenv("B3_THUMB_LOG"))   // diagnostics
        std::fprintf(stderr, "car thumbnails: %s begun in %.1f ms (paint map %.1f; pictures %.1f + %.1f ms)\n", cars[std::size_t(file)].path.c_str(),
                     std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_all).count(), ms_pm,
                     std::chrono::duration<double, std::milli>(tm - tb).count(),
                     std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tm).count());
    if (job.ids[0] && job.ids[1]) return true;
    std::vector<std::uint8_t> drop;
    if (job.ids[0]) dev.picture_take(job.ids[0], drop, true);
    job = PictureJob{};
    return false;
}

// paint3: a begun car picture once the GPU has drawn it (wait: waited for): 1 `rgba` the picture (its coverage from the
// two backgrounds), 0 not yet, -1 failed (the job ends)
int View::car_picture_take(b3gfx::Device& dev, PictureJob& job, bool wait, std::vector<std::uint8_t>& rgba) {
    if (!wait && job.on() && thumb_job_expired(job.begun_tick, hud_tick)) {   // its fence never passed (a lost device): given up
        for (int k = 0; k < 2; ++k) if (job.ids[k]) dev.picture_drop(job.ids[k]);
        std::fprintf(stderr, "car thumbnails: %s: a picture not done in %llu ticks, given up\n",
                     job.file >= 0 && std::size_t(job.file) < cars.size() ? cars[std::size_t(job.file)].path.c_str() : "?",
                     static_cast<unsigned long long>(kThumbJobTicks));
        job = PictureJob{};
        return -1;
    }
    // diagnostics: B3_THUMB_LOST=1: the window's pictures never come (as on a lost device)
    static const bool lost = [] { const char* e = std::getenv("B3_THUMB_LOST"); return e && e[0] == '1'; }();
    if (lost && !wait) return job.on() ? 0 : -1;
    for (int k = 0; k < 2; ++k) {
        if (!job.ids[k]) continue;
        const int r = dev.picture_take(job.ids[k], job.px[k], wait);
        if (r == 0) continue;
        job.ids[k] = 0;
        if (r < 0) job.failed = true;
    }
    if (job.on()) return 0;
    const std::size_t n = std::size_t(job.w) * std::size_t(job.h);
    const bool ok = !job.failed && n > 0 && job.px[0].size() >= n * 4 && job.px[1].size() >= n * 4;
    static const float gain = [] { const char* e = std::getenv("B3_THUMB_GAIN"); return float(e && *e ? std::atof(e) : 1.3); }();
    if (ok) picture_from_backgrounds(job.px[0].data(), job.px[1].data(), n, gain, rgba);
    job = PictureJob{};
    return ok ? 1 : -1;
}

// paint3: the models loaded only for thumbnails given back (their GPU buffers and textures) once no thumbnail of their
// car is drawn in this build or has a picture on its way (scrolled off the carousel, another page)
void View::thumb_models_release(b3gfx::Device& dev) {
    std::set<int> busy = thumb_files_used;
    for (const auto& [k, sl] : hud_thumb_textures) if (sl.job.on()) busy.insert(sl.job.file);
    for (const auto& [f, fit] : thumb_fit) if (fit.job.on()) busy.insert(f);
    for (const PictureJob& j : thumb_orphans) busy.insert(j.file);
    for (auto it = thumb_only_models.begin(); it != thumb_only_models.end();) {
        if (busy.count(std::get<0>(*it))) { ++it; continue; }
        const auto m = car_models.find(*it);
        std::size_t shared = 0;
        if (m != car_models.end() && m->second) {
            std::vector<GpuIds> other_ids;   // every other loaded model, the car globals, the showroom
            {
                for (const auto& [key, cm] : car_models)
                    if (cm && key != *it) {
                        other_ids.emplace_back();
                        other_ids.back().add_items(cm->scene.items);
                        other_ids.back().add_textures(cm->scene.textures);
                    }
                other_ids.emplace_back();
                for (const b3view::CarGlobals* g : {&car_globals, &room.globals}) {
                    for (const b3gfx::TextureId t : g->slot) other_ids.back().add_texture(t);
                    other_ids.back().add_texture(g->env_sky);
                }
                for (const b3view::Scene* sc : {&room.hi, &room.sky}) {
                    other_ids.back().add_items(sc->items);
                    other_ids.back().add_textures(sc->textures);
                }
            }
            GpuIds mine;
            mine.add_items(m->second->scene.items);
            mine.add_textures(m->second->scene.textures);
            std::vector<const GpuIds*> others;
            for (const GpuIds& o : other_ids) others.push_back(&o);
            const GpuIds rel = releasable_ids(mine, others, &shared);
            for (const b3gfx::BufferId b : rel.buffers) dev.release_buffer(b);
            for (const b3gfx::TextureId t : rel.textures) dev.release_texture(t);
            if (shared)   // (never expected: a model's ids are its own; kept rather than released under another's draws)
                std::fprintf(stderr, "car thumbnails: model %s palette %d: %zu GPU ids named elsewhere, kept\n",
                             cars[std::size_t(std::get<0>(*it))].path.c_str(), std::get<1>(*it), shared);
        }
        if (std::getenv("B3_THUMB_LOG"))   // paint3 diagnostics
            std::fprintf(stderr, "car thumbnails: model %s palette %d released (%zu shared ids kept)\n", cars[std::size_t(std::get<0>(*it))].path.c_str(),
                         std::get<1>(*it), shared);
        if (m != car_models.end()) car_models.erase(m);
        it = thumb_only_models.erase(it);
    }
}

// paint3: the cars index of a car-page thumbnail's car ("COMPCAR3" -> PVEH/COMP/CAR3.BGV), -1 none
int View::thumb_file(const std::string& name) {
    const auto it = thumb_file_of.find(name);
    if (it != thumb_file_of.end()) return it->second;
    int found = -1;
    if (hud_thumbnail_name(name) && (name.compare(0, 4, "XCUS") == 0 || name.compare(0, 4, "XBET") == 0)) {
        // customseries: an extra car's model, its folder's file (the slots as the game numbers them); added to `cars`
        // when scan_cars did not read it (the folder changed since)
        for (const b3native::ExtraCar& c : extra_cars_now().cars) {
            if (c.gtid_name() != name) continue;
            for (std::size_t k = 0; k < cars.size() && found < 0; ++k)
                if (cars[k].path == c.model) found = int(k);
            if (found < 0) {
                CarFile cf{c.model, {}, false};
                if (b3asset::read_file(cf.path, cf.bytes) && cf.bytes.size() > 0xE00) {
                    cars.push_back(std::move(cf));
                    found = int(cars.size() - 1);
                }
            }
            break;
        }
    } else if (hud_thumbnail_name(name)) {
        for (const char* ext : {".BGV", ".BTV"}) {   // a race car's, else a traffic vehicle's (carousel_models.h)
            const std::string want = "PVEH/" + name.substr(0, 4) + "/CAR" + name.substr(7) + ext;
            for (std::size_t k = 0; k < cars.size() && found < 0; ++k) {
                std::string p = cars[k].path;
                for (char& c : p) c = c == '\\' ? '/' : char(std::toupper(static_cast<unsigned char>(c)));
                if (p.size() >= want.size() && p.compare(p.size() - want.size(), want.size(), want) == 0) found = int(k);
            }
        }
    }
    return thumb_file_of[name] = found;
}

void View::vehicle_draws(b3gfx::Device& dev, const Camera& cam, const std::vector<Vehicle>& vehicles, const std::vector<Vehicle>& lights,
                         const std::vector<ModelHead>& heads, bool game_cull, const float eye[3], const b3view::CarGlobals& globals,
                         std::vector<b3gfx::DrawItem>& out, bool hide_own, float tail) {
    assign_rival_cars(vehicles, heads);   // rivalpercar: RIVAL PAINT Per car's schemes for this frame
    for (const auto& v : vehicles) {
        if (v.model < 0 || std::size_t(v.model) >= heads.size()) continue;
        // CB3TrafficSystem::Draw's choice (game_draws): beyond 275 m always; the camera-dependent tests with V (render6).
        // A traffic vehicle not in the player car's list is never drawn, V or not: the list is game state, not the camera.
        // It drops the cars that are crashing (CB3TrafficVehicle::Update leaves +0x174 bit 2 out of it). In crash events
        // (+0x363B7 set) StartCrashing 0x167D10 does not Remove the hit car: its slot keeps following its lane, invisible,
        // while the physics wreck takes its place; drawn, it was the "duplicate" driving out of its own wreck.
        if (popin_probe_on() && v.cull == Vehicle::kFar && v.kind == VehicleKind::kTraffic && frame_tick_ % 30 == 0) {
            float lo3[3], hi3[3], r[4], dist = 0;
            for (int a = 0; a < 3; ++a) { lo3[a] = v.main.r[3][a] - 2.0f; hi3[a] = v.main.r[3][a] + 2.0f; }
            const bool on = probe_rect(cam, lo3, hi3, r, dist) && r[2] > -1.0f && r[0] < 1.0f && r[3] > -1.0f && r[1] < 1.0f;
            std::fprintf(stderr, "popin probe: tick %zu far traffic %08X dist %.0f m %s\n", frame_tick_, unsigned(v.id), double(dist), on ? "on screen" : "off screen");
        }
        // trafficfar: TRAFFIC DISTANCE Far draws the active traffic past Draw's 275 m up to the reach (not with the game culling)
        bool far_ok = false;
        if (v.cull == Vehicle::kFar && v.kind == VehicleKind::kTraffic && !game_cull && traffic_reach() > kTrafficDrawRadius) {
            float d2 = 0;
            for (int k = 0; k < 3; ++k) d2 += (v.cull_pos[k] - cam.lod_pos[k]) * (v.cull_pos[k] - cam.lod_pos[k]);
            far_ok = d2 <= traffic_reach() * traffic_reach();
        }
        if ((v.cull == Vehicle::kFar && !far_ok) || v.cull == Vehicle::kNotListed || (game_cull && v.cull != Vehicle::kDrawn)) continue;
        // RenderRaceCars 0x199A20: the view's own car is not drawn while IsPlayerVisible is false (the look-back camera,
        // whose eye sits inside the car's body; cam1, §26). Game state, so with or without V.
        const bool incar_own = incar_car_ != 0 && v.id == incar_car_ && v.kind == VehicleKind::kRaceCar && incar_draw_own();   // incar: drawn from inside
        if (hide_own && v.own_hidden && !incar_own) continue;
        int file = vehicle_file(v, heads);
        if (incar_own && incar_sheet_file >= 0 && std::size_t(incar_sheet_file) < cars.size()) file = incar_sheet_file;   // (the sheet)
        if (file < 0) continue;
        const int lod = car_lod >= 0 ? car_lod : game_lod(cam, v);
        if (popin_probe_on()) popin_vehicle(cam, v, lod);   // popin (diagnostics): appearances and LOD switches
        // carpaint: a local player's own paint. A custom colour is drawn over the reference paint's texture (the
        // brightest: the most shading levels; an HD pack's replacement of it too); decals off with the game's paint keeps
        // the game's texture and fills the livery with that paint's colour
        const DrawPaint dp = draw_paint(dev, file, v);
        const CarPaint* own = dp.own;
        const PaintMap* pm = dp.pm;
        b3view::CarModel* cm = car_model(dev, file, dp.paint, lod);
        if (!cm) continue;
        b3view::CarPose p;
        p.main = row(v.main);
        p.body = row(v.body);
        p.parts = v.parts;
        p.nbit = v.nbit;
        p.nwheel = v.nwheel;
        for (int k = 0; k < v.nbit; ++k) { p.bit[k] = row(v.bit[k]); p.bit_state[k] = v.bit_state[k]; }
        for (int k = 0; k < v.nwheel; ++k) { p.wheel[k] = row(v.wheel[k]); p.wheel_speed[k] = v.wheel_speed[k]; }
        p.lit = v.lit;
        if (tail >= 0.0f && v.kind != VehicleKind::kCrashed) { p.tail = tail; p.brake = v.brake; }   // taillights
        p.glass = glass_damage ? v.glass : 0;   // settings1
        // payloads1 (B3_PAYLOADS=0: not drawn, the renderer before payloads1, for comparisons)
        static const bool kPayloads = [] { const char* e = std::getenv("B3_PAYLOADS"); return !(e && e[0] == '0'); }();
        p.npay = kPayloads ? std::min(v.npay, b3view::CarPose::kMaxPayload) : 0;
        for (int k = 0; k < p.npay; ++k) {   // (on board: the item's matrix x the interpolated main matrix)
            p.pay[k] = row(v.pay_released ? v.pay[k] : mul(v.pay[k], v.main));
            p.pay_list[k] = v.pay_list[k];
        }
        if (p.npay > 0 && payload_logged.insert(std::uint64_t(v.id) * 2u + (v.pay_released ? 1u : 0u)).second)
            std::fprintf(stderr, "payloads1: vehicle %08X (%s, %s) drawn with %d payload objects (C%d first)%s\n", unsigned(v.id),
                         cars[std::size_t(file)].path.c_str(), v.kind == VehicleKind::kTraffic ? "traffic" : v.kind == VehicleKind::kCrashed ? "crashed" : "race car",
                         p.npay, int(p.pay_list[0]), v.pay_released ? ", released: body parts" : "");
        if (v.kind == VehicleKind::kTraffic)
            b3view::traffic_parts(*cm, v.spin, v.steer, v.spin_axis, v.steer_axis, v.speed, p);
        if (v.zones_valid && deform) {
            p.deformed = v.deformed;
            for (int z = 0; z < 8; ++z) p.zone[z] = row(v.zone[z]);
            for (int k = 0; k < v.nbit; ++k) {
                p.bit_deformed[k] = v.bit_deformed[k];
                for (int z = 0; z < 2; ++z) p.bit_zone[k][z] = row(v.bit_zone[k][z]);
            }
        }
        b3view::car_shading_scales(v.deformed, v.damage, v.exploded, v.explode_time, p.shininess, p.lighting);
        std::memcpy(p.sh, v.sh, sizeof p.sh);
        if (v.sh_count < 9) {
            // [G] the capture holds only L00 of traffic / crashed vehicles ([0, 0x60) of their EssentialParams):
            // the nearest race car's coefficients scaled to this L00
            const Vehicle* ref = nullptr;
            float best = 1e30f;
            for (const auto& u : lights) {
                if (u.sh_count < 9 || !(u.sh[0] > 0)) continue;
                float d2 = 0;
                for (int k = 0; k < 3; ++k) d2 += (u.main.r[3][k] - v.main.r[3][k]) * (u.main.r[3][k] - v.main.r[3][k]);
                if (d2 < best) { best = d2; ref = &u; }
            }
            if (ref && v.sh_count >= 1)
                for (int k = 0; k < 9; ++k) p.sh[k] = ref->sh[k] * (v.sh[0] / ref->sh[0]);
        }
        // traffic-popin (view.h traffic_fade): traffic fades in where it appears, out where it is removed and towards
        // the 275 m cut, as opacity (car.frag: fade < 0); race cars never (mac5's distance fade hid race cars beyond
        // 275 m, which the game draws). Below 1/256 nothing would show, but the car would still write Z: not drawn.
        const float fade = traffic_fade(v, frame_now, cam.m.r[3]);
        if (!(fade >= 1.0f / 256.0f)) continue;
        const std::size_t first = out.size();
        b3view::add_car_draws(*cm, globals, p, eye, cam.lod_pos, out);
        if (pm) paint_car_items(out, first, *cm, *pm, *own, int(v.paint));   // carpaint: the atlas's draws take the paint map
        apply_car_reflections(out, first, globals.env_frame_units ? 0.0f : v.kind == VehicleKind::kTraffic ? carlook::current().traffic : 1.0f);
        if (fade < 1.0f)
            for (std::size_t k = first; k < out.size(); ++k) out[k].car_mut().fade = -fade;
        if (incar_own) {   // incar: the bonnet camera -- the car as from outside, its body clipped behind the windscreen's
            // base (car.frag's incar mode 3: the glass, the roof and the pillars never in view); its wheels not drawn
            out.erase(std::remove_if(out.begin() + std::ptrdiff_t(first), out.end(), [](const b3gfx::DrawItem& d) { return d.car().part >= 7; }), out.end());
            IncarGeom& g = incar_geom_[incar_key(v.id)];
            if (g.file != file) { g = IncarGeom{}; g.file = file; }   // (readfix: the player's slot is the same address for every car)
            if (!g.tried) {   // (once a car: no windscreen in its model -- a bus, a lorry -- keeps its own box's place, never zeros)
                g.tried = true;
                if (!incar_from_model(cm->scene.model, g)) {
                    Vehicle::Shadow box;
                    const bool ok = file_shadow(cars[std::size_t(file)].full(), box);
                    g = ok ? incar_from_box(box.sup, box.inf) : incar_from_box(v.shadow.sup, v.shadow.inf);
                    g.tried = true;
                    g.file = file;
                }
            }
            if (g.tried && g.profile.empty() && !g.flat_front) {   // (the box's too: its own nose places the eye)
                const b3view::CarModel& car = *cm;
                incar_profile(car.scene.model, g, [&car](const std::string& part, const float* p, float* o) {   // incar2
                    if (part == "L0") { o[0] = p[0]; o[1] = p[1]; o[2] = p[2]; return true; }
                    if (part.size() != 2 || part[0] != 'A' || part[1] < '0' || part[1] > '5') return false;
                    const int k = part[1] - '0';
                    if (k >= car.npanel) return false;
                    const auto& r = car.panel_frame[k].r;
                    for (int i = 0; i < 3; ++i) o[i] = p[0] * r[0][i] + p[1] * r[1][i] + p[2] * r[2][i] + r[3][i];
                    return true;
                });
                incar_flat_front(g);
            }
            // the cut behind the windscreen's base: the body's (part space = the car's) and the panels' (their frames: the cut
            // moved into a panel's own space when its frame is a plain offset; one turned is left as it is)
            for (std::size_t k = first; k < out.size(); ++k) {
                const int part = out[k].car().part;
                float cut = g.base_z - 0.02f;
                if (part >= 1 && part <= 6) {
                    if (part - 1 >= cm->npanel) continue;
                    const auto& r = cm->panel_frame[part - 1].r;
                    const bool plain = std::fabs(r[0][0] - 1.0f) < 1e-3f && std::fabs(r[1][1] - 1.0f) < 1e-3f && std::fabs(r[2][2] - 1.0f) < 1e-3f &&
                                       std::fabs(r[2][0]) < 1e-3f && std::fabs(r[2][1]) < 1e-3f;
                    if (!plain) continue;
                    cut -= r[3][2];
                } else if (part != 0) {
                    continue;
                }
                out[k].car_mut().bonnet_cam = true;
                out[k].car_mut().inside_cut_z = cut;
            }
        }
    }
}

// ghost1 (ghost.h): the best lap's car at the current lap's time. A race car's parts as RenderVehicle draws an intact
// one: the panels at their file frames on the body, the wheels as recorded; SH lighting from the player's car (else
// the nearest race car); the race-car LOD rule from the game's camera.
void View::ghost_draws(b3gfx::Device& dev, const Frame& f, const float eye[3], std::vector<b3gfx::DrawItem>& out) {
    if (!ghost || ghost_file < 0 || std::size_t(ghost_file) >= cars.size() || !f.time_attack || f.lap_index < 0 || !f.cam.valid) return;
    ghost::At at;
    if (!ghost::locate(*ghost, f.lap_time, at)) return;
    const ghost::Sample& s0 = ghost->samples[at.i];
    const ghost::Sample& s1 = ghost->samples[std::min(at.i + 1, ghost->samples.size() - 1)];
    Vehicle g;
    g.kind = VehicleKind::kRaceCar;
    g.main = lerp(s0.main, s1.main, at.u);
    g.body = lerp(s0.body, s1.body, at.u);
    // within a few metres of the camera the ghost fades out (the chase camera never sits inside it)
    const float dx = g.main.r[3][0] - f.cam.m.r[3][0], dy = g.main.r[3][1] - f.cam.m.r[3][1], dz = g.main.r[3][2] - f.cam.m.r[3][2];
    const float fade = ghost::kFade * std::clamp((std::sqrt(dx * dx + dy * dy + dz * dz) - 2.0f) / 4.0f, 0.0f, 1.0f);
    if (!(fade > 0.0f)) return;
    const int lod = car_lod >= 0 ? car_lod : game_lod(f.cam, g);
    b3view::CarModel* cm = car_model(dev, ghost_file, ghost->paint, lod);
    if (!cm) return;
    b3view::CarPose p;
    p.main = row(g.main);
    p.body = row(g.body);
    p.parts = true;
    p.nbit = std::min(cm->npanel, 7);
    for (int k = 0; k < p.nbit; ++k) p.bit[k] = b3view::row_mul(cm->panel_frame[k], p.body);   // the file frame x the body
    p.nwheel = std::min(ghost->nwheel, 6);
    for (int k = 0; k < p.nwheel; ++k) {
        p.wheel[k] = row(lerp(s0.wheel[k], s1.wheel[k], at.u));
        p.wheel_speed[k] = s0.wheel_speed + (s1.wheel_speed - s0.wheel_speed) * at.u;
    }
    b3view::car_shading_scales(false, 0.0f, false, 0.0f, p.shininess, p.lighting);
    const Vehicle* light = nullptr;
    float best = 1e30f;
    for (const auto& v : f.vehicles) {
        if (v.kind != VehicleKind::kRaceCar || v.sh_count < 9) continue;
        if (v.id == kPlayerRaceCar) { light = &v; break; }
        float d2 = 0;
        for (int k = 0; k < 3; ++k) d2 += (v.main.r[3][k] - g.main.r[3][k]) * (v.main.r[3][k] - g.main.r[3][k]);
        if (d2 < best) { best = d2; light = &v; }
    }
    if (light) std::memcpy(p.sh, light->sh, sizeof p.sh);
    static const bool debug = std::getenv("B3GHOST_DEBUG") != nullptr;
    if (debug) {   // B3GHOST_DEBUG=1: where the ghost is drawn against the player's car (the time sync's check)
        const Vehicle* pl = nullptr;
        for (const auto& v : f.vehicles) if (v.id == kPlayerRaceCar && v.kind == VehicleKind::kRaceCar) pl = &v;
        float d2 = 0;
        for (int k = 0; k < 3 && pl; ++k) d2 += (pl->main.r[3][k] - g.main.r[3][k]) * (pl->main.r[3][k] - g.main.r[3][k]);
        std::printf("[b3ghost] drawn at lap time %.3f (tick %zu): ghost (%.2f, %.2f, %.2f), player (%.2f, %.2f, %.2f): %.3f m apart, fade %.2f\n",
                    double(f.lap_time), f.tick, double(g.main.r[3][0]), double(g.main.r[3][1]), double(g.main.r[3][2]),
                    pl ? double(pl->main.r[3][0]) : 0.0, pl ? double(pl->main.r[3][1]) : 0.0, pl ? double(pl->main.r[3][2]) : 0.0,
                    pl ? std::sqrt(double(d2)) : -1.0, double(fade));
    }
    const std::size_t first = out.size();
    b3view::add_car_draws(*cm, car_globals, p, eye, f.cam.lod_pos, out);
    apply_car_reflections(out, first, 1.0f);
    for (std::size_t k = first; k < out.size(); ++k) out[k].car_mut().fade = std::min(out[k].car().fade, fade);
}

// Crash-mode game data (crash2, §12.9): CB3GameData::Draw 0x14E8C0 draws pickups and ramps only with a stage logic
// (D_0051BA88 +0x1B4), each pickup unless taken (+0x8), each ramp unless D_00665EA1 [C asm]
void View::crash_draws(const Frame& f, std::vector<b3gfx::DrawItem>& out) const {
    const CrashState& c = f.crash;
    // perf1 (§33): the start / finish lines and split checkpoints, first in CB3GameData::Draw [C matched 0x14E8C0]
    if (finish_lines && c.valid && c.finish_known)
        for (const auto& l : c.finish) b3view::add_finish_line(crash_scene, l.pos, l.dir, l.half_h, l.half_w, l.texture, l.rgba, out);
    if (!crash_objects) return;
    const auto& stages = crash_scene.stages;
    const int st = c.valid ? stage_by_id(stages, c.stage) : fallback_stage;
    if (st < 0 || std::size_t(st) >= stages.size() || (c.valid && !c.logic)) return;
    if (!c.valid) {   // an older capture: the stage's file content, facing the drawn camera
        b3view::add_crash_stage(crash_scene, st, f.cam.m.r[0], out);
        return;
    }
    // the pickups face player 1's camera manager camera: GtMath's ConvertToMatrix right row of its quaternion
    float right[3];
    quat_right(c.cam_quat, right);
    for (const auto& p : c.pickups) if (!p.taken) b3view::add_crash_pickup(crash_scene, p.pos, p.type, right, out);
    const auto& ramps = crash_scene.ramps[std::size_t(st)];
    if (!c.ramps_off && c.ramps.size() == ramps.size()) out.insert(out.end(), ramps.begin(), ramps.end());
}

// The game camera as a reverse-Z view-projection: eye = pos, forward = at, up = up (right points to screen left in
// the game's frame, so right-handed look-at gives the game's picture unmirrored); vertical field from the view window
// (+0x4C), horizontal from the output aspect (Hor+).
void game_view_proj(const Camera& c, float aspect, float out[16]) {
    float v[16], p[16];
    b3gfx::mat4_look(c.m.r[3], c.m.r[2], c.m.r[1], v);
    b3gfx::mat4_perspective_reverse_z(2.0f * std::atan(c.half_h), aspect, std::max(0.05f, c.znear), p);
    b3gfx::mat4_mul(p, v, out);
}

}  // namespace b3replay

namespace b3replay {

// fe2 (§24): one GLOBE event's B3Im3d batches (globe_batches) as 2D-stage items with depth. The vertices are in the space
// B3Im3d is handed, which a screen matrix (as viewport +0x00: p = TransformPoint(S, v); 2D x = p.x / p.z x width, y =
// p.y / p.z x height, as DrawPositionMarker projects [L]) takes to the 2D space; the 2D space goes into the
// 4:3 box as hud_list's draws (fw, fh, the half output pixel). Depth: kGlobeDepth / p.z, reverse-Z, so the batches order
// among themselves as the GS's Z does [G constant: only the globe's own Z matters, the front end draws no 3D under it].
// Strips: perspective-correct through `model` (camera space -> clip); lines (PRIM AA1 in the game) as quads one 2D pixel
// wide [G], positioned in 2D with their depth per vertex. Back-face culling is left to the depth test (the rectangle
// DrawInvisiblePolys writes at the centre's depth hides the far half) [G: B3Im3d's BFC rule not read].
void View::globe_items(const HudGlobe& g, const std::function<b3gfx::TextureId(std::uint64_t)>& tex, float fw, float fh, int out_w, int out_h,
                       int width, int height, std::vector<b3gfx::Vertex>& vs, std::vector<std::uint32_t>& is,
                       std::vector<b3gfx::DrawItem>& items) const {
    constexpr float kGlobeDepth = 1.0e-3f;
    const float sx = 2.0f * fw / float(width), sy = 2.0f * fh / float(height);
    const float hx = out_w > 0 ? 1.0f / float(out_w) : 0.5f * sx, hy = out_h > 0 ? 1.0f / float(out_h) : 0.5f * sy;
    // The camera-space -> 2D map, as a screen matrix (rows 0..2 the basis, row 3 the translation; x / z, y / z in 0..1).
    // Viewport 0's +0x00 matrix is zero on the front end's pages [C globe1: every GLOBE event], so it is built from the
    // open viewport's view window (+0x48 / +0x4C): B3Im3d gets camera-space points for the globe (DrawInvisiblePolys
    // puts its bands at (+-half_w, half_h, 1), the screen's corners at depth 1 [L]); +x is the screen's left, as the
    // RwCamera frame's right row (§12.1) [L]; +y up.
    float V[4][4] = {};
    bool zero = true;
    for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c) zero = zero && g.view[r][c] == 0.0f;
    if (!zero) std::memcpy(V, g.view, sizeof V);
    else if (g.k[0] > 0 && g.k[1] > 0) {
        V[0][0] = -0.5f / g.k[0];
        V[1][1] = -0.5f / g.k[1];
        V[2][0] = 0.5f;
        V[2][1] = 0.5f;
        V[2][2] = 1.0f;
    } else return;
    // camera space -> clip: rows over (p0, p1, p2, 1)
    const float R[4][4] = {{sx * float(width), 0, -fw + hx, 0}, {0, -sy * float(height), fh - hy, 0}, {0, 0, 0, kGlobeDepth}, {0, 0, 1, 0}};
    float strip_model[16];
    for (int r = 0; r < 4; ++r) {
        for (int i = 0; i < 3; ++i) strip_model[i * 4 + r] = R[r][0] * V[i][0] + R[r][1] * V[i][1] + R[r][2] * V[i][2];
        strip_model[12 + r] = R[r][0] * V[3][0] + R[r][1] * V[3][1] + R[r][2] * V[3][2] + R[r][3];
    }
    const float line_model[16] = {sx, 0, 0, 0, 0, -sy, 0, 0, 0, 0, 1, 0, -fw + hx, fh - hy, 0, 1};
    auto rgba = [](const std::uint8_t c[4]) {
        return std::uint32_t(c[0]) | std::uint32_t(c[1]) << 8 | std::uint32_t(c[2]) << 16 | std::uint32_t(c[3]) << 24;
    };
    std::vector<GlobeBatch> batches = globe_batches(g);
    const std::size_t merged_from = items.size();   // only the globe's own items merge
    // the wide layout (hud_wide, a display choice [G]): the globe is not clipped at the 4:3 box, so DrawInvisiblePolys'
    // top and bottom bands (its first two strips, at the window's edges x = +-half_w) reach the output's edges too
    if (hud_wide && fw < 1.0f && batches.size() >= 2)
        for (int k = 0; k < 2; ++k) for (GlobeVertex& v : batches[std::size_t(k)].v) v.pos[0] /= fw;
    for (const GlobeBatch& b : batches) {
        b3gfx::DrawItem it;
        it.overlay = true;
        it.overlay_ztest = true;
        it.overlay_zwrite = b.zwrite;
        it.shading = b3gfx::Shading::kTrack;
        it.track_type = 0;
        it.gs_alpha = 0x44;                     // B3Im3d's ALPHA_1 (blend by As) [C crash2 §12.9]
        it.textured = b.texture >= 0;
        it.texture = b3gfx::kNone;
        if (b.texture >= 0) {
            it.texture = g.tex_key[b.texture] ? tex(g.tex_key[b.texture]) : b3gfx::kNone;
            if (it.texture == b3gfx::kNone) continue;
            it.repeat_u = it.repeat_v = true;   // CLAMP_1 0 = REPEAT (B3Im3d) [L]; the surface's u runs past 1
        }
        it.first_index = std::uint32_t(is.size());
        if (b.kind == GlobeBatch::kStrip) {
            std::memcpy(it.model, strip_model, sizeof it.model);
            const std::uint32_t base = std::uint32_t(vs.size());
            for (const GlobeVertex& gv : b.v) {
                b3gfx::Vertex v{};
                std::memcpy(v.pos, gv.pos, sizeof v.pos);
                v.uv[0] = gv.uv[0];
                v.uv[1] = gv.uv[1];
                v.rgba = rgba(gv.rgba);
                vs.push_back(v);
            }
            for (std::uint32_t k = 0; k + 2 < std::uint32_t(b.v.size()); ++k) { is.push_back(base + k); is.push_back(base + k + 1); is.push_back(base + k + 2); }
        } else {
            std::memcpy(it.model, line_model, sizeof it.model);
            for (std::size_t k = 0; k + 1 < b.v.size(); k += 2) {
                float X[2], Y[2], D[2];
                bool ok = true;
                for (int e = 0; e < 2; ++e) {
                    const float* w = b.v[k + std::size_t(e)].pos;
                    float p[3];
                    for (int j = 0; j < 3; ++j) p[j] = w[0] * V[0][j] + w[1] * V[1][j] + w[2] * V[2][j] + V[3][j];
                    if (!(p[2] > 1e-6f)) { ok = false; break; }
                    X[e] = float(width) * p[0] / p[2];
                    Y[e] = float(height) * p[1] / p[2];
                    D[e] = kGlobeDepth / p[2];
                }
                if (!ok) continue;
                float nx = Y[0] - Y[1], ny = X[1] - X[0];
                const float l = std::sqrt(nx * nx + ny * ny);
                if (!(l > 0)) continue;
                nx *= 0.5f / l;
                ny *= 0.5f / l;
                const std::uint32_t base = std::uint32_t(vs.size());
                for (int q = 0; q < 4; ++q) {
                    const int e = q >> 1;
                    const float side = (q & 1) ? 1.0f : -1.0f;
                    b3gfx::Vertex v{};
                    v.pos[0] = X[e] + side * nx;
                    v.pos[1] = Y[e] + side * ny;
                    v.pos[2] = D[e];
                    v.rgba = rgba(b.v[k + std::size_t(e)].rgba);
                    vs.push_back(v);
                }
                for (std::uint32_t t : {0u, 1u, 2u, 1u, 3u, 2u}) is.push_back(base + t);
            }
        }
        it.index_count = std::uint32_t(is.size()) - it.first_index;
        if (!it.index_count) continue;
        // consecutive batches of one state share a draw (the meridians, the surface's 65 strips): their indices follow
        // each other, and within one state their order does not change the picture (lines: no Z write, alpha 0x80)
        if (!items.empty() && merged_from <= items.size() - 1) {
            b3gfx::DrawItem& p = items.back();
            if (p.texture == it.texture && p.textured == it.textured && p.overlay_zwrite == it.overlay_zwrite &&
                std::memcmp(p.model, it.model, sizeof it.model) == 0 && p.first_index + p.index_count == it.first_index) {
                p.index_count += it.index_count;
                continue;
            }
        }
        items.push_back(it);
    }
}

// fe3 (§30): how much a texture changes from one texel column to the next over the columns [u0, u1) and rows [v0, v1)
// it samples (normalised): the 99th percentile of the largest channel change. Stretching sideways shows nothing new when
// it is small: a single column (the prompt bar's strip), bg's soft vignette (5-8 levels); pictures, shapes and glyphs are
// far above (43-254; hud.h kFeSmooth). An HD pack replacement (img_w > w) is measured at the raster's own scale
// (columns and rows img_w / w apart) [G: the pack's front-end coverage not checked].
static float hud_texture_roughness(const HudTexture& t, float u0, float u1, float v0, float v1, float* mean_out = nullptr) {
    if (!t.ok || t.img_w <= 0 || t.img_h <= 0 || t.rgba.size() < std::size_t(t.img_w) * std::size_t(t.img_h) * 4) return 1e9f;
    auto col = [&](float u, bool end) { const float x = u * float(t.img_w); return std::clamp(int(end ? std::ceil(x - 0.01f) - 1 : std::floor(x + 0.01f)), 0, t.img_w - 1); };
    auto row = [&](float v, bool end) { const float y = v * float(t.img_h); return std::clamp(int(end ? std::ceil(y - 0.01f) - 1 : std::floor(y + 0.01f)), 0, t.img_h - 1); };
    const int c0 = col(std::min(u0, u1), false), c1 = std::max(c0, col(std::max(u0, u1), true));
    const int r0 = row(std::min(v0, v1), false), r1 = std::max(r0, row(std::max(v0, v1), true));
    const int sx = t.w > 0 && t.img_w > t.w ? std::max(1, t.img_w / t.w) : 1, sy = t.h > 0 && t.img_h > t.h ? std::max(1, t.img_h / t.h) : 1;
    std::uint32_t hist[256] = {};
    std::size_t n = 0;
    double sum = 0.0;
    for (int y = r0; y <= r1; y += sy)
        for (int x = c0 + sx; x <= c1; x += sx) {
            const std::uint8_t* a = t.rgba.data() + 4 * (std::size_t(y) * std::size_t(t.img_w) + std::size_t(x - sx));
            const std::uint8_t* b = a + 4 * std::size_t(sx);
            int m = 0;
            for (int k = 0; k < 4; ++k) m = std::max(m, std::abs(int(b[k]) - int(a[k])));
            ++hist[m];
            sum += m;
            ++n;
        }
    if (mean_out) *mean_out = n ? float(sum / double(n)) : 0.0f;
    if (n == 0) return 0.0f;
    // the 99th percentile of the largest channel change between neighbouring columns
    std::size_t acc = 0;
    for (int m = 0; m < 256; ++m) { acc += hist[m]; if (acc * 100 >= n * 99) return float(m); }
    return 255.0f;
}
// textsize1: CB3StylisedText2dObject::_RenderNormal (the race's stylised message texts, "Get Ready!" ...) [decomp names]
constexpr std::uint32_t kStylisedTextRender = 0x003CFE40U;
// fe3: the side fill's brightness at the backdrop's edge and at the window's edge (x the backdrop's vertex colour)
constexpr float kFillInner = 0.8f, kFillOuter = 0.35f, kFillDepth = 96.0f;

// fe3: a small, soft copy of an image for the side fill: an 8 x 8 box average, then two [1 2 1] passes each way
// hdkey: a HUD texture on the device: its picture (rgba, img_w x img_h), made over by `make` when given (rgba, w, h ->
// the pixels, their ow x oh), and for an HD pack replacement the same of its original (w x h) beside it
// (Device::create_texture_hd: the HD TEXTURES key's other picture)
using HudMake = std::function<std::vector<std::uint8_t>(const std::uint8_t*, int, int, int&, int&)>;
static b3gfx::TextureId hud_upload(b3gfx::Device& dev, const HudTexture& t, const HudMake& make = {}) {
    std::vector<std::uint8_t> keep[2];
    const auto level = [&](const std::uint8_t* px, int w, int h, std::vector<std::uint8_t>& k) {
        if (!make) return b3gfx::TextureLevel{w, h, px};
        int ow = w, oh = h;
        k = make(px, w, h, ow, oh);
        return b3gfx::TextureLevel{ow, oh, k.data()};
    };
    const b3gfx::TextureLevel hd = level(t.rgba.data(), t.img_w, t.img_h, keep[0]);
    std::vector<b3gfx::TextureLevel> original;
    if (!t.original.empty() && t.original.size() == std::size_t(t.w) * std::size_t(t.h) * 4)
        original.push_back(level(t.original.data(), t.w, t.h, keep[1]));
    return dev.create_texture_hd({hd}, original);
}

static std::vector<std::uint8_t> fill_blur(const std::uint8_t* rgba, int w, int h, int& ow, int& oh) {
    ow = std::max(4, w / 8);
    oh = std::max(4, h / 8);
    std::vector<float> a(std::size_t(ow) * std::size_t(oh) * 4, 0.0f), b(a.size());
    for (int y = 0; y < oh; ++y)
        for (int x = 0; x < ow; ++x) {
            const int x0 = x * w / ow, x1 = std::max(x0 + 1, (x + 1) * w / ow), y0 = y * h / oh, y1 = std::max(y0 + 1, (y + 1) * h / oh);
            // perf (2026-11-12): integer sums (exact, as the float sums of these few bytes were), converted once
            std::uint32_t acc[4] = {0, 0, 0, 0};
            for (int yy = y0; yy < y1; ++yy) {
                const std::uint8_t* row = rgba + 4 * (std::size_t(yy) * std::size_t(w) + std::size_t(x0));
                for (int xx = x0; xx < x1; ++xx, row += 4)
                    for (int k = 0; k < 4; ++k) acc[k] += row[k];
            }
            const float n = float((x1 - x0) * (y1 - y0));
            for (int k = 0; k < 4; ++k) a[4 * (std::size_t(y) * std::size_t(ow) + std::size_t(x)) + std::size_t(k)] = float(acc[k]) / n;
        }
    for (int pass = 0; pass < 4; ++pass) {
        const bool horiz = (pass & 1) == 0;
        for (int y = 0; y < oh; ++y)
            for (int x = 0; x < ow; ++x) {
                const int xm = horiz ? std::max(0, x - 1) : x, xp = horiz ? std::min(ow - 1, x + 1) : x;
                const int ym = horiz ? y : std::max(0, y - 1), yp = horiz ? y : std::min(oh - 1, y + 1);
                for (int k = 0; k < 4; ++k)
                    b[4 * (std::size_t(y) * std::size_t(ow) + std::size_t(x)) + std::size_t(k)] =
                        0.25f * a[4 * (std::size_t(ym) * std::size_t(ow) + std::size_t(xm)) + std::size_t(k)] +
                        0.5f * a[4 * (std::size_t(y) * std::size_t(ow) + std::size_t(x)) + std::size_t(k)] +
                        0.25f * a[4 * (std::size_t(yp) * std::size_t(ow) + std::size_t(xp)) + std::size_t(k)];
            }
        std::swap(a, b);
    }
    std::vector<std::uint8_t> out(a.size());
    for (std::size_t i = 0; i < a.size(); ++i) out[i] = std::uint8_t(std::clamp(a[i] + 0.5f, 0.0f, 255.0f));
    return out;
}

// accessibility (a11y.h): what SCREEN FLASHES looks at in one 2D draw (its screen share, how light it draws, its blend)
a11y::FlashDraw View::hud_flash_draw(const HudFrame& hud, const HudDraw& d, const std::map<std::uint64_t, std::shared_ptr<const HudTexture>>& textures,
                                     std::string* name) {
    a11y::FlashDraw fd;
    float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f;
    float vmax = 0, vmin = 0, amax = 0;
    for (const HudVertex& hv : d.tri) {
        x0 = std::min(x0, hv.x); x1 = std::max(x1, hv.x); y0 = std::min(y0, hv.y); y1 = std::max(y1, hv.y);
        const std::uint8_t* vc = d.tfx_decal && d.texture != 0 ? nullptr : hv.rgba;   // DECAL: the texture as it is
        vmax += vc ? float(std::max({vc[0], vc[1], vc[2]})) : 128.0f;
        vmin += vc ? float(std::min({vc[0], vc[1], vc[2]})) : 128.0f;
        amax = std::max(amax, vc ? float(vc[3]) : 128.0f);
    }
    if (!d.tri.empty()) { vmax /= float(d.tri.size()); vmin /= float(d.tri.size()); }
    const float right = float(hud.width), bottom = float(hud.height);
    x0 = std::max({x0, 0.0f, float(d.scissor[0])}); x1 = std::min({x1, right, float(d.scissor[2] + 1)});
    y0 = std::max({y0, 0.0f, float(d.scissor[1])}); y1 = std::min({y1, bottom, float(d.scissor[3] + 1)});
    fd.coverage = x1 > x0 && y1 > y0 && right > 0 && bottom > 0 ? (x1 - x0) * (y1 - y0) / (right * bottom) : 0.0f;
    float tlight = 1.0f;
    if (d.texture != 0) {
        const auto t = textures.find(d.texture);
        if (t != textures.end()) {
            if (name) *name = t->second->name;
            auto lt = hud_texture_light.find(d.texture);
            if (lt == hud_texture_light.end()) {   // its mean colour (the brightest channel), by coverage
                double sum = 0, wsum = 0;
                const std::vector<std::uint8_t>& px = t->second->rgba;
                for (std::size_t k = 0; k + 3 < px.size(); k += 4) {
                    const double w = double(px[k + 3]) / 255.0;
                    sum += w * double(std::max({px[k], px[k + 1], px[k + 2]}));
                    wsum += w;
                }
                lt = hud_texture_light.emplace(d.texture, wsum > 0 ? float(sum / wsum / 128.0) : 0.0f).first;
            }
            tlight = lt->second;
        }
    }
    fd.light = std::min(1.0f, vmax / 128.0f * tlight);   // MODULATE: Cv = Ct Cf >> 7 (untextured: Cf; 0x80 = the 2D's white)
    fd.white = std::min(1.0f, vmin / 128.0f * tlight);
    fd.alpha = amax / 128.0f;
    fd.gs_alpha = d.alpha;
    fd.blend = d.abe;
    fd.textured = d.texture != 0;
    return fd;
}

// paint3: the coverage box of a picture's alpha >= min_a pixels, in NDC (x0, x1, y0, y1); false: none
static bool picture_box(const std::vector<std::uint8_t>& im, int w, int h, int min_a, float b[4]) {
    if (w <= 0 || h <= 0 || im.size() < std::size_t(w) * std::size_t(h) * 4) return false;
    int x0 = w, y0 = h, x1 = -1, y1 = -1;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (im[4 * (std::size_t(y) * std::size_t(w) + std::size_t(x)) + 3] >= min_a) {
                x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
            }
    if (x1 < 0) return false;
    b[0] = -1.0f + 2.0f * float(x0) / float(w); b[1] = -1.0f + 2.0f * float(x1 + 1) / float(w);
    b[2] = 1.0f - 2.0f * float(y1 + 1) / float(h); b[3] = 1.0f - 2.0f * float(y0) / float(h);
    return true;
}

// paint3 diagnostics (B3_THUMB_SEARCH=1, 2: every view logged): the view whose silhouette, fitted as thumb_texture fits
// it, best covers the game picture's (IoU of the alpha >= 64 masks at the picture's size) over a grid of yaw, pitch and
// field of view (B3_THUMB_SEARCH_YAW / _PITCH about which, B3_THUMB_SEARCH_STEP degrees; fov 20, 30, 40). Waits for the
// GPU: for measuring only.
void View::thumb_search(b3gfx::Device& dev, const HudTexture& t, int file) {
    const int tw = t.img_w > 0 ? t.img_w : t.w, th = t.img_h > 0 ? t.img_h : t.h;
    float theirs[4];
    if (!picture_box(t.rgba, tw, th, 64, theirs)) return;
    const float keep[3] = {thumb_angles[0], thumb_angles[1], thumb_angles[2]};
    float best = -1, ba[3] = {0, 0, 0};
    std::vector<std::uint8_t> q, r;
    static const float st = [] { const char* e = std::getenv("B3_THUMB_SEARCH_STEP"); return e ? float(std::atof(e)) : 4.0f; }();
    static const float c0 = [] { const char* e = std::getenv("B3_THUMB_SEARCH_PITCH"); return e ? float(std::atof(e)) : 20.0f; }();
    static const float c1 = [] { const char* e = std::getenv("B3_THUMB_SEARCH_YAW"); return e ? float(std::atof(e)) : -50.0f; }();
    for (float fv = 20; fv <= 40.1f; fv += 10)
        for (float pt = c0 - 3 * st; pt <= c0 + 3 * st + 0.1f; pt += st)
            for (float yw = c1 - 3 * st; yw <= c1 + 3 * st + 0.1f; yw += st) {
                thumb_angles[0] = yw; thumb_angles[1] = pt; thumb_angles[2] = fv;
                float o[4];
                if (!render_car_picture(dev, file, 0, nullptr, 1.0f, 0.0f, 0.0f, tw, th, q) || !picture_box(q, tw, th, 64, o)) continue;
                const float rx = (theirs[1] - theirs[0]) / (o[1] - o[0]), ry = (theirs[3] - theirs[2]) / (o[3] - o[2]);
                const float sc = 0.5f * (rx + ry);
                if (!render_car_picture(dev, file, 0, nullptr, sc, 0.5f * (theirs[0] + theirs[1]) - sc * 0.5f * (o[0] + o[1]),
                                        0.5f * (theirs[2] + theirs[3]) - sc * 0.5f * (o[2] + o[3]), tw, th, r))
                    continue;
                std::size_t in = 0, un = 0;
                for (std::size_t k = 0; k < std::size_t(tw) * std::size_t(th); ++k) {
                    const bool x = r[4 * k + 3] >= 64, y = t.rgba[4 * k + 3] >= 64;
                    in += x && y; un += x || y;
                }
                const float iou = un ? float(in) / float(un) : 0.0f;
                if (iou > best) { best = iou; ba[0] = yw; ba[1] = pt; ba[2] = fv; }
                if (std::getenv("B3_THUMB_SEARCH")[0] == '2')
                    std::fprintf(stderr, "thumb search %s yaw %.0f pitch %.0f fov %.0f iou %.4f\n", t.name.c_str(), double(yw), double(pt), double(fv), double(iou));
            }
    std::fprintf(stderr, "thumb search %s: best yaw %.0f pitch %.0f fov %.0f iou %.4f\n", t.name.c_str(), double(ba[0]), double(ba[1]), double(ba[2]), double(best));
    thumb_angles[0] = keep[0]; thumb_angles[1] = keep[1]; thumb_angles[2] = keep[2];
}

// paint3: a car thumbnail's texture drawn from car `file` (car_picture_begin) in palette `palette` and `own` paint (null:
// its game colours), framed to the game picture `t`, held in slot `key`, refilled when `sig` changes (a stale picture at
// most every kThumbRefreshTicks ticks). The pictures are drawn without waiting for the GPU: a job begun here is taken in
// a later build (the HUD built again while one is on its way: thumb_busy), and at most one is begun a build
// (thumb_budget): until its picture comes, a thumbnail shows the game's. In shots (thumb_wait) every one is drawn and
// waited for at once. kNone while it has no picture of ours.
b3gfx::TextureId View::thumb_texture(b3gfx::Device& dev, const HudTexture& t, int file, int palette, const CarPaint* own, std::uint64_t key,
                                     std::uint64_t sig, std::vector<std::uint64_t>& used) {
    if (file < 0) return b3gfx::kNone;
    struct Timed {   // diagnostics (B3_THUMB_LOG): the time this build spends here
        double& sum;
        std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
        ~Timed() { sum += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); }
    } timed{thumb_build_ms};
    ThumbSlot& slot = hud_thumb_textures[key];
    used.push_back(key);
    thumb_files_used.insert(file);
    if (slot.id == b3gfx::kNone && !hud_thumb_free.empty()) {   // a freed slot's texture, refilled below
        slot.id = hud_thumb_free.back();
        hud_thumb_free.pop_back();
        slot.sig = 0;
    }
    // (the game picture's own size: an HD pack's replacement is img_w x img_h)
    const int tw = t.img_w > 0 ? t.img_w : t.w, th = t.img_h > 0 ? t.img_h : t.h;
    const int pw = 2 * t.w, ph = 2 * t.h;
    ThumbFit& fit = thumb_fit[file];
    if (!fit.done) {   // the framing fitted once per car: our picture's coverage box onto the game's (its alpha), in NDC
        if (fit.job.ids[0] == 0 && fit.job.ids[1] == 0 && (thumb_wait || thumb_budget > 0)) {
            --thumb_budget;
            if (std::getenv("B3_THUMB_SEARCH") && file == thumb_file(t.name)) thumb_search(dev, t, file);
            car_picture_begin(dev, file, 0, nullptr, 1.0f, 0.0f, 0.0f, pw, ph, fit.job);
        }
        std::vector<std::uint8_t> px;
        const int got = fit.job.ids[0] || fit.job.ids[1] ? car_picture_take(dev, fit.job, thumb_wait, px) : 0;
        float ours[4], theirs[4];
        if (got == 1 && picture_box(px, pw, ph, 64, ours) && picture_box(t.rgba, tw, th, 64, theirs)) {
            // (the picture's own car: the mean of the two ratios, the boxes' shapes differ a little with the models'
            // details; another car on its picture (a traffic vehicle on its donor's): the smaller, so a long or tall
            // vehicle stays whole inside the picture)
            const float rx = (theirs[1] - theirs[0]) / (ours[1] - ours[0]), ry = (theirs[3] - theirs[2]) / (ours[3] - ours[2]);
            fit.s = file == thumb_file(t.name) ? 0.5f * (rx + ry) : std::min(rx, ry);
            fit.ox = 0.5f * (theirs[0] + theirs[1]) - fit.s * 0.5f * (ours[0] + ours[1]);
            fit.oy = 0.5f * (theirs[2] + theirs[3]) - fit.s * 0.5f * (ours[2] + ours[3]);
            std::fprintf(stderr, "car thumbnails: %s framed on %s's picture (scale %.3f, offset %.3f %.3f)\n", cars[std::size_t(file)].path.c_str(),
                         t.name.c_str(), double(fit.s), double(fit.ox), double(fit.oy));
        }
        if (got != 0) fit.done = true;   // (failed: drawn unfitted)
        if (!fit.done) {
            thumb_busy = true;
            return slot.sig != 0 ? slot.id : b3gfx::kNone;
        }
    }
    if (slot.sig != sig && slot.failed_sig != sig && !slot.job.on()) {   // a new picture, when due and in the budget
        const bool due = slot.sig == 0 || thumb_wait || hud_tick < slot.drawn_tick || hud_tick - slot.drawn_tick >= kThumbRefreshTicks;
        if (due && (thumb_wait || thumb_budget > 0) && car_picture_begin(dev, file, palette, own, fit.s, fit.ox, fit.oy, pw, ph, slot.job)) {
            --thumb_budget;
            slot.job_sig = sig;
            slot.drawn_tick = hud_tick;
        }
    }
    if (slot.job.ids[0] || slot.job.ids[1]) {   // a picture on its way
        std::vector<std::uint8_t> px;
        const std::uint64_t job_sig = slot.job_sig;
        const int got = car_picture_take(dev, slot.job, thumb_wait, px);
        if (got < 0) slot.failed_sig = job_sig;   // (given up or failed: not begun again for this paint)
        if (got == 1) {
            dev.update_texture(slot.id, pw, ph, px.data());
            slot.sig = slot.job_sig;
            if (const char* dir = std::getenv("B3_THUMB_DIR")) {   // diagnostics: our picture beside the game's
                std::string n = cars[std::size_t(file)].path;
                n = n.substr(n.find_last_of("/\\") == std::string::npos ? 0 : n.find_last_of("/\\") + 1);
                b3asset::write_png_rgba(std::string(dir) + "/" + t.name + "_" + n + "_ours.png", pw, ph, px.data());
                b3asset::write_png_rgba(std::string(dir) + "/" + t.name + "_game.png", tw, th, t.rgba.data());
                std::vector<std::uint8_t> gc;   // and ours in the game's colours, to set beside the game's
                if (render_car_picture(dev, file, palette, nullptr, fit.s, fit.ox, fit.oy, pw, ph, gc))
                    b3asset::write_png_rgba(std::string(dir) + "/" + t.name + "_" + n + "_gamecolours.png", pw, ph, gc.data());
            }
        }
    }
    if (slot.sig != sig && slot.failed_sig != sig) thumb_busy = true;   // (queued, or on its way: the HUD built again)
    return slot.sig != 0 ? slot.id : b3gfx::kNone;
}

// A HUD texture's own upload (hud_list's usual path; the thumbnails' fallback)
b3gfx::TextureId View::game_texture(b3gfx::Device& dev, std::uint64_t key, const std::map<std::uint64_t, std::shared_ptr<const HudTexture>>& textures) {
    auto tt = hud_textures.find(key);
    if (tt == hud_textures.end()) {
        const auto t = textures.find(key);
        tt = hud_textures.emplace(key, t != textures.end() && t->second->ok ? hud_upload(dev, *t->second) : b3gfx::kNone).first;
    }
    return tt->second;
}

// the redesign (online-menu-redesign §8): under a full-frame screen of ours, the game's own framing stays -- its backdrop
// movie, its heading bar, the heading's logo and title, its overlays and bands, the bottom bar -- and its EA TRAX popup (in
// its original place, never covered); the page's content (lists, selection lines, prompt words, tables, boxes) does not.
// By the object's code (pc), as the front end's frames are built [C the objects' draw calls, captured by the HUD feed].
namespace {
// the framing's objects by their code: 0x31B130 the heading bar (CB3HeadingComponent), 0x1D5FB0 image objects (the bands, the
// backdrop's overlays), 0x326960 the page frame's panel, 0x3D7B40 the bottom bar (measured on the ONLINE page, round 2)
constexpr std::uint32_t kFramingPcs[] = {0x0031B130u, 0x001D5FB0u, 0x00326960u, 0x003D7B40u};
// B3_HUD_OBJDUMP=1 (development): each object of the frames drawn, once a second -- its code, address, draws and box
void dump_hud_objects(const HudFrame& f) {
    static auto last = std::chrono::steady_clock::time_point{};
    const auto now = std::chrono::steady_clock::now();
    static const bool every = std::getenv("B3_HUD_OBJDUMP") && std::getenv("B3_HUD_OBJDUMP")[0] == '2';   // (2: every frame drawn)
    if (!every && now - last < std::chrono::seconds(1)) return;
    last = now;
    std::map<int, std::array<float, 5>> per;
    for (const HudDraw& d : f.draws) {
        auto& e = per.emplace(d.object, std::array<float, 5>{0, 1e9f, 1e9f, -1e9f, -1e9f}).first->second;
        e[0] += 1;
        for (const HudVertex& v : d.tri) { e[1] = std::min(e[1], v.x); e[2] = std::min(e[2], v.y); e[3] = std::max(e[3], v.x); e[4] = std::max(e[4], v.y); }
    }
    if (every)   // (each draw's box too)
        for (std::size_t i = 0; i < f.draws.size(); ++i) {
            float b[4] = {1e9f, 1e9f, -1e9f, -1e9f};
            for (const HudVertex& v : f.draws[i].tri) { b[0] = std::min(b[0], v.x); b[1] = std::min(b[1], v.y); b[2] = std::max(b[2], v.x); b[3] = std::max(b[3], v.y); }
            std::fprintf(stderr, "hud objdump: draw %zu object %d tex %016llX: box %.0f,%.0f-%.0f,%.0f\n", i, f.draws[i].object, static_cast<unsigned long long>(f.draws[i].texture), double(b[0]), double(b[1]), double(b[2]), double(b[3]));
        }
    for (const auto& [o, e] : per) {
        const HudObject* ob = o >= 0 && std::size_t(o) < f.objects.size() ? &f.objects[std::size_t(o)] : nullptr;
        std::fprintf(stderr, "hud objdump: object %d pc %08X addr %08X: %d draws, box %.0f,%.0f-%.0f,%.0f\n", o, ob ? ob->pc : 0, ob ? ob->addr : 0,
                     int(e[0]), double(e[1]), double(e[2]), double(e[3]), double(e[4]));
    }
}
bool objdump_on() { static const bool on = [] { const char* e = std::getenv("B3_HUD_OBJDUMP"); return e && (*e == '1' || *e == '2'); }(); return on; }
bool framing_draw(const HudFrame& f, const HudDraw& d, bool own_heading = false) {
    if (d.video >= 0 && std::size_t(d.video) < f.videos.size() && f.videos[std::size_t(d.video)].tiles_w >= 8.0f) return true;   // (the backdrop movie)
    if (d.object < 0 || std::size_t(d.object) >= f.objects.size() || d.tri.empty()) return false;
    const std::uint32_t pc = f.objects[std::size_t(d.object)].pc;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (const HudVertex& v : d.tri) { x0 = std::min(x0, v.x); y0 = std::min(y0, v.y); x1 = std::max(x1, v.x); y1 = std::max(y1, v.y); }
    if (pc == 0x00381030u) return y0 < 80.0f && !own_heading;   // (the heading's text: the logo and the title, not the page's;
                                                                 //  semodern: none under a screen with its own heading)
    if (pc == 0x001D66A0u) return false;   // (the prompt bar's component: its words and the room's table texts withheld --
                                           //  EA TRAX is kept by its texture, the caller's trax_group)
    if (pc == 0x001D5FB0u)   // (images: the bands and panels, not a page's icons; semodern: under our own heading, not the
                             //  logo picture a page left in the heading -- e.g. the main menu's, 0,22 - 320,97 -- full width only)
        return x1 - x0 >= 300.0f && !(own_heading && y1 <= 120.0f && x1 - x0 < 600.0f);
    if (pc == 0x003D7B40u) return y0 >= 350.0f;  // (the bottom bar: its own draws, not a page's above it)
    for (std::uint32_t k : kFramingPcs) if (pc == k) return true;
    return false;
}
}  // namespace

void View::hud_list(b3gfx::Device& dev, const std::shared_ptr<const HudFrame>& hud_in, const std::map<std::uint64_t, std::shared_ptr<const HudTexture>>& textures,
                    float aspect, std::vector<b3gfx::DrawItem>& out, int out_h, int out_w, const HudProjection* proj, bool frontend) {
    hud_trax = HudTrax{};   // [menus hook] (no HUD drawn: no popup)
    if (!show_hud || hud_in == nullptr || hud_in->width <= 0 || hud_in->height <= 0 || !(aspect > 0)) return;
    // hudmods (hudmods.h): the frame with the RPM meter's draws and the boost bar's shake (the same frame with both off)
    const std::shared_ptr<const HudFrame> hud = frontend ? hud_in : hud_mods.apply(hud_in, hud_mod_options);
    // paint2: the car pages' thumbnails in the page's player's paint (the car select's; any other page: player 1's)
    const int thumb_player = !hud->fe_cars.empty() && hud->fe_cars.back().player == 2 ? 1 : 0;
    const CarPaint& thumb_paint = car_paint[thumb_player];
    std::uint64_t thumb_sig = 0;
    if (thumb_paint.on()) {   // paint3: every layer the 3D car shows (the thumbnails are drawn from the cars' models)
        thumb_sig = 0x9E3779B97F4A7C15ull;
        for (const std::uint64_t v : {std::uint64_t(thumb_player), std::uint64_t(thumb_paint.custom), std::uint64_t(thumb_paint.rgb),
                                      std::uint64_t(thumb_paint.second), std::uint64_t(thumb_paint.rgb2), std::uint64_t(thumb_paint.decals),
                                      std::uint64_t(thumb_paint.decal_custom), std::uint64_t(thumb_paint.decal_rgb),
                                      std::uint64_t(thumb_paint.wheel_custom), std::uint64_t(thumb_paint.wheel_rgb), std::uint64_t(thumb_paint.finish)})
            thumb_sig = (thumb_sig ^ v) * 0x100000001B3ull;
    }
    // the redesign (§8): a full-frame screen of ours up -- the game's page content withheld, its framing kept (framing_draw)
    const bool framing_only = PcPage::instance().game_2d_hidden();
    const bool old_page_now = PcPage::instance().old_page();   // (§9 phase A: an old online page current)
    const bool song_hidden = framing_only && PcPage::instance().song_hidden();   // [menus hook] (EA TRAX stalled with no words: not drawn)
    const bool globe_off = PcPage::instance().globe_hidden();   // (stage 2: FIND GAMES over the hub page, its globe not drawn)
    const bool own_heading = framing_only && PcPage::instance().own_heading();   // semodern
    if (objdump_on() && hud_in && !hud_in->draws.empty()) dump_hud_objects(*hud_in);   // (B3_HUD_OBJDUMP: which object draws what)
    if (thumb_busy || hud_built_thumb != thumb_sig || hud_built_carousel != hud_carousel || hud_built != hud || hud_aspect != aspect || hud_built_wide != hud_wide || hud_built_sharp != hud_sharp || hud_built_h != out_h ||
        hud_built_w != out_w || hud_built_frontend != frontend || hud_built_fe_layout != fe_layout || hud_built_movie_fill != movie_fill ||
        hud_built_prompt != prompt_device || !(hud_built_prompt_keys == prompt_keys) || hud_built_filter != hud_colour_filter ||
        hud_built_flashes != reduce_flashes || hud_built_fonts != hud_fonts || hud_built_size != hud_size || hud_built_series != series_glyphs ||
        hud_built_framing_only != framing_only || hud_built_globe_off != globe_off || hud_built_old_page != old_page_now ||
        hud_built_own_heading != own_heading || hud_built_song_hidden != song_hidden) {
        hud_built_own_heading = own_heading;   // semodern
        hud_built_old_page = old_page_now;
        hud_built_song_hidden = song_hidden;
        if (old_page_now && !framing_only) {   // (§9 phase A's guard: never -- pkgcheck FAILs on this line)
            static int said = 0;
            if (said++ < 5) std::fprintf(stderr, "[b3render] online guard: game 2D drawn on an old page\n");
        }
        hud_built_framing_only = framing_only;
        hud_built_globe_off = globe_off;
        std::vector<std::uint64_t> thumb_used;   // paint2: the thumbnails this build draws (the others' slots freed after it)
        hud_built_thumb = thumb_sig;   // paint2
        hud_built_carousel = hud_carousel;   // paint3
        thumb_build_ms = 0;
        thumb_busy = false;                  // paint3: one new thumbnail picture a build (shots: all)
        thumb_budget = 1;
        thumb_wait = !async_paint;
        thumb_files_used.clear();
        for (auto j = thumb_orphans.begin(); j != thumb_orphans.end();) {   // pictures of thumbnails gone, taken when done
            std::vector<std::uint8_t> drop;
            if (car_picture_take(dev, *j, false, drop) != 0) j = thumb_orphans.erase(j);
            else { ++j; thumb_busy = true; }
        }
        hud_items.clear();
        hud_item_marker.clear();
        hud_item_draw.clear();   // splitlayout1
        hud_draw_pieces.assign(hud->draws.size(), {});   // mac5 (menu mouse)
        hud_pieces_frame = hud_in;   // (hudmods: the added draws come after the frame's, so its draws' indexes hold)
        // the 4:3 box: fractions of the output it covers
        const float fw = std::min(1.0f, (4.0f / 3.0f) / aspect), fh = std::min(1.0f, aspect / (4.0f / 3.0f));
        // mac5 (remaster-features §3): the button prompts' atlas for the device in use, at the 2D's pixel scale
        const bool prompts = prompts_substituted(prompt_device, prompt_keys);   // remap1: also the PlayStation with moved buttons
        const bool series = series_glyphs && frontend;   // carsel1: the car series' L1 / R1 glyphs (the PlayStation's too)
        if (prompts || series) {
            const int px_h = std::max(1, int(std::lround(float(out_h > 0 ? out_h : hud->height) * fh)));
            if (prompt_tex == b3gfx::kNone || prompt_atlas.device() != prompt_device || !(prompt_atlas.keys() == prompt_keys) ||
                prompt_atlas.built_for() != px_h) {
                prompt_atlas.build(prompt_device, prompt_keys, px_h);
                dev.update_texture(prompt_tex, prompt_atlas.width(), prompt_atlas.height(), prompt_atlas.rgba().data());
                prompt_tex_filter = 0;   // accessibility: the filtered copy is made again
                if (std::getenv("B3_PROMPT_TRACE")) {
                    std::fprintf(stderr, "prompts: atlas %d x %d for %s at %d lines\n", prompt_atlas.width(), prompt_atlas.height(),
                                 prompt_device_name(prompt_device), px_h);
                }
            }
        }
        // wide layout: the extra half width beyond the box, in 2D units (0: the 4:3 layout)
        const float ext = hud_wide && fw < 1.0f ? (1.0f / fw - 1.0f) * 0.5f * float(hud->width) : 0.0f;
        const float right = float(hud->width);
        // perf1 (§33): the EA TRAX "now playing" panel (texture "EATrax", 2D x 26..426 at the bottom left) goes with the
        // window's left edge in race frames; an overlay over a race made of the front end's panels (the pause menu, the
        // event intro: a heading bar or prompt bar and no HUD component draws) keeps hud2's bands and caps, and its
        // content goes to the side it is on (hud_overlay_shifts)
        const bool lay_fe = frontend;
        auto eatrax = [&](const HudDraw& d) {
            const auto t = d.texture != 0 ? textures.find(d.texture) : textures.end();
            return t != textures.end() && t->second->name == "EATrax";
        };
        // mac5 (Mac 2026-11-08): the panel's song text (glyph draws of the HUD's shared text object, not the EATrax
        // texture) stayed at its 4:3 place in a race. A draw lying wholly inside the EATrax panel's 4:3 box moves with
        // the panel (by object or component would also move the centre messages, TAILGATING, drawn by the same object).
        float trax_box[4] = {1e30f, 1e30f, -1e30f, -1e30f};
        for (const HudDraw& d : hud->draws)
            if (eatrax(d))
                for (const HudVertex& v : d.tri) {
                    trax_box[0] = std::min(trax_box[0], v.x); trax_box[1] = std::min(trax_box[1], v.y);
                    trax_box[2] = std::max(trax_box[2], v.x); trax_box[3] = std::max(trax_box[3], v.y);
                }
        auto trax_group = [&](const HudDraw& d) {
            if (eatrax(d)) return true;
            if (trax_box[0] > trax_box[2] || d.tri.empty()) return false;
            for (const HudVertex& v : d.tri)
                if (v.x < trax_box[0] - 2.0f || v.x > trax_box[2] + 2.0f || v.y < trax_box[1] - 2.0f || v.y > trax_box[3] + 2.0f) return false;
            return true;
        };
        std::vector<float> overlay_shift;
        std::vector<bool> overlay_vertexwise;
        // (issue #25: a race frame's only -- a front-end page under MENU LAYOUT Edges has the same heading and prompt bars
        // and no HUD component, and its body left of x 280 went to the window's edge: Crash Nav's location box without its medal)
        if (!frontend && !frontend_frame_ && ext > 0 && hud_overlay_panels(*hud))
            overlay_shift = hud_overlay_shifts(*hud, right, ext, &overlay_vertexwise);
        // output pixels per 2D pixel (vertical): the fonts' coverage edges are sharpened from 2x up (hud_sharp)
        const float mag = float(out_h) * fh / float(hud->height);
        const float sx = 2.0f * fw / float(hud->width), sy = 2.0f * fh / float(hud->height);
        std::vector<b3gfx::Vertex> vs;
        std::vector<std::uint32_t> is;
        const bool dbg = std::getenv("B3HUD_DEBUG") != nullptr;
        if (dbg && std::getenv("B3HUD_DEBUG_OBJECTS")) {   // each object event: pc, address, space, its draws
            std::vector<int> nd(hud->objects.size(), 0);
            for (const HudDraw& d : hud->draws) if (d.object >= 0 && std::size_t(d.object) < nd.size()) ++nd[std::size_t(d.object)];
            for (std::size_t i = 0; i < hud->objects.size(); ++i) {
                const HudObject& o = hud->objects[i];
                std::fprintf(stderr, "hud object %zu pc %08x addr %08x pos %.1f,%.1f size %.1f,%.1f draws %d\n", i, o.pc, o.addr,
                             double(o.pos[0]), double(o.pos[1]), double(o.size[0]), double(o.size[1]), nd[i]);
                for (const HudDraw& d : hud->draws) {
                    if (d.object != int(i) || d.tri.empty()) continue;
                    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
                    for (const auto& v : d.tri) { x0 = std::min(x0, v.x); x1 = std::max(x1, v.x); y0 = std::min(y0, v.y); y1 = std::max(y1, v.y); }
                    const auto t = textures.find(d.texture);
                    std::fprintf(stderr, "    draw %zu tris tex %s box %.1f,%.1f-%.1f,%.1f rgba %02x%02x%02x%02x alpha %02X abe %d fbp %u aonly %d rgbmask %d tcc %d decal %d\n",
                                 d.tri.size() / 3, t != textures.end() ? t->second->name.c_str() : "-", x0, y0, x1, y1, d.tri[0].rgba[0], d.tri[0].rgba[1],
                                 d.tri[0].rgba[2], d.tri[0].rgba[3], d.alpha, d.abe, d.fbp, d.alpha_only, d.rgb_masked, d.tcc, d.tfx_decal);
                }
            }
        }
        if (dbg)
            for (const HudComponent& c : hud->components)
                std::fprintf(stderr, "hud component %08x frame %08x root %08x align %d player %d hud %d\n", c.addr, c.frame, c.root, c.align, c.player, c.hud);
        // wide layout: each object's anchor, -1 left / +1 right / 0 none: the side its textured edge pieces touch (a
        // triangle exactly at one edge of the 4:3 box; one at both edges stretches and does not vote), if they agree.
        // The object's other draws move with it, so a band laid against one edge stays in one piece (the event intro's
        // top band: big_curve at x 0, its translucent body and lines from x 76..161 to 640 [C roadrage1 3654]).
        // Draws without an object event (captures before hud2) are their own object.
        std::map<int, int> anchor;   // object (or -2 - draw index) -> side
        // issue #25: under MENU LAYOUT Edges (the front end through these rules) a picture made of tiles -- Crash Nav's
        // map, six CGt2dObjectImage tiles SATMAPU1..3 x 2, each its own object -- keeps its 4:3 place whole: its tiles at
        // x 0 / 640 voted left / right and moved out by ext, the middle ones and the route line, icons and box over them
        // stayed (the map in three strips with the grid between). The heading's curve, the prompt bar's caps, the logo
        // and the backdrop still go to the edges.
        const std::vector<bool> mosaic = frontend_frame_ && !lay_fe && ext > 0 ? hud_mosaic_tiles(*hud) : std::vector<bool>{};
        // issue #25: and a CGt2dObjectImage reaching one 4:3 edge whose texture is smooth or repeats (a panel's `bg`, the
        // `grid`, the loading bars) stretches to the window's edge as the panels layout stretches it, instead of moving
        // whole: SELECT EVENT's list panel (bg and grid at x 400..640, over the map's tiles) moved out by ext and showed
        // the map under the list. Its vertices on or past an edge go out; the others stay (hud_frontend_vertex's span).
        std::vector<bool> edge_stretch;
        // fe3 (§30): what a textured draw samples, smooth or not (the panels plan; issue #25: Edges' front-end pictures)
        auto roughness = [&](const HudDraw& d) {
            const auto t = textures.find(d.texture);
            if (t == textures.end()) return 1e9f;
            float u0 = 1e30f, u1 = -1e30f, v0 = 1e30f, v1 = -1e30f;
            for (const HudVertex& hv : d.tri) { u0 = std::min(u0, hv.u); u1 = std::max(u1, hv.u); v0 = std::min(v0, hv.v); v1 = std::max(v1, hv.v); }
            const std::uint64_t key = d.texture * 1000003ULL ^ std::uint64_t(std::lround(u0 * 4096.0f)) * 31ULL ^ std::uint64_t(std::lround(u1 * 4096.0f)) * 131071ULL ^
                                      std::uint64_t(std::lround(v0 * 4096.0f)) * 524287ULL ^ std::uint64_t(std::lround(v1 * 4096.0f)) * 8191ULL;
            auto c = roughness_cache.find(key);
            if (c == roughness_cache.end()) {
                float mean = 0.0f;
                const float rough = hud_texture_roughness(*t->second, u0, u1, v0, v1, &mean);
                if (dbg) std::fprintf(stderr, "fe3 texture %s u %.3f..%.3f v %.3f..%.3f roughness p99 %.0f mean %.2f\n", t->second->name.c_str(), double(u0), double(u1), double(v0), double(v1), double(rough), double(mean));
                c = roughness_cache.emplace(key, rough).first;
            }
            return c->second;
        };
        if (frontend_frame_ && !lay_fe && ext > 0) {
            edge_stretch.assign(hud->draws.size(), false);
            for (std::size_t di = 0; di < hud->draws.size(); ++di) {
                const HudDraw& d = hud->draws[di];
                if (d.texture == 0 || d.video >= 0 || d.tri.empty() || (di < mosaic.size() && mosaic[di])) continue;
                if (hud_in_clip_region(d, right)) continue;
                // issue #25 (1.5.0, edgeline): a selection marker's line laid from one 4:3 edge to its bracket (Driver
                // Details' Signature Takedowns, Postcards, Headlines: "-|" left of the thumbnails) voted its object to that
                // edge, so the bracket left the thumbnails by ext. A draw whose triangles at an edge are all thin
                // horizontal strips (kFeEdgeLine HUD px or less, four times as long) stretches instead: the line reaches
                // the window's edge, the bracket stays
                if (hud_edge_line(d, right)) { edge_stretch[di] = true; continue; }
                if (d.object < 0 || std::size_t(d.object) >= hud->objects.size() || hud->objects[std::size_t(d.object)].pc != kHudImageRender) continue;
                float lo = 1e30f, hi = -1e30f;
                for (const HudVertex& v : d.tri) { lo = std::min(lo, v.x); hi = std::max(hi, v.x); }
                if (!(lo <= 0.5f) && !(hi >= right - 0.5f)) continue;
                const bool repeats = d.wms == 0 || d.wms == 3;
                if (repeats || roughness(d) < kFeSmooth) edge_stretch[di] = true;
            }
        }
        if (ext > 0 && !lay_fe) {
            std::map<int, int> votes;   // bit 0 left, bit 1 right
            for (std::size_t di = 0; di < hud->draws.size(); ++di) {
                const HudDraw& d = hud->draws[di];
                if (d.texture == 0 || d.marker >= 0) continue;   // (§29.9: a marker's label over a car is at no edge)
                // wide1: a draw inside a clip region narrower than the raster does not vote (it does not move with the
                // anchor either, cam1 below): the main menu's ticker shares its object with the d-pad prompt, and a
                // scrolling glyph whose edge lands on x 640 made the d-pad jump to the output's right edge for that
                // frame (33 of 224 frames, menu-menu1 polls 800..1100) [C]
                if (hud_in_clip_region(d, right)) continue;
                if ((di < mosaic.size() && mosaic[di]) || (di < edge_stretch.size() && edge_stretch[di])) continue;   // issue #25
                const int key = d.object >= 0 ? d.object : -2 - int(di);
                for (std::size_t t0 = 0; t0 + 2 < d.tri.size(); t0 += 3) {
                    float lo = d.tri[t0].x, hi = lo;
                    for (std::size_t k = t0 + 1; k < t0 + 3; ++k) { lo = std::min(lo, d.tri[k].x); hi = std::max(hi, d.tri[k].x); }
                    const bool tl = std::fabs(lo) < 0.5f, tr = std::fabs(hi - right) < 0.5f;
                    if (tl != tr) votes[key] |= tl ? 1 : 2;
                }
            }
            for (const auto& [key, b] : votes) anchor[key] = b == 1 ? -1 : b == 2 ? 1 : 0;
        }
        // fe3 (§30): the front end's panel layout, decided per element class for the whole frame
        const bool panels = lay_fe && ext > 0 && fe_layout == 2;
        HudFrontendPlan plan;
        if (panels) {
            auto tv_static = [&](const HudDraw& d) {
                const auto t = textures.find(d.texture);
                return t != textures.end() && t->second->name == "Camchange";   // the game's TV static [C texture name]
            };
            plan = hud_frontend_plan(*hud, right, ext, roughness, tv_static);
        }
        // fe2 (§24): the World Tour globe's B3Im3d batches at their place among the draws
        std::size_t next_globe = 0;
        auto place_globes = [&](std::size_t upto) {
            for (; next_globe < hud->globes.size() && hud->globes[next_globe].draw_index <= upto; ++next_globe) {
                if (!show_globe || PcPage::instance().globe_hidden()) continue;
                auto tex = [&](std::uint64_t key) {
                    auto tt = hud_textures.find(key);
                    if (tt == hud_textures.end()) {
                        const auto t = textures.find(key);
                        b3gfx::TextureId id = b3gfx::kNone;
                        if (t != textures.end() && t->second->ok) id = hud_upload(dev, *t->second);   // hdkey: and its original
                        tt = hud_textures.emplace(key, id).first;
                    }
                    return tt->second;
                };
                globe_items(hud->globes[next_globe], tex, fw, fh, out_w, out_h, hud->width, hud->height, vs, is, hud_items);
                hud_item_marker.resize(hud_items.size(), -1);
            }
        };
        HudDraw prompt_draw;   // mac5: a button draw redrawn from the prompts' atlas (prompt_substitute)
        // accessibility (a11y.h): HUD COLOUR FILTER's matrix (off: nothing below changes a colour) and SCREEN FLASHES Reduced
        const a11y::ColourFilter colour_filter = a11y::colour_filter(hud_colour_filter);
        const bool filter_on = colour_filter != a11y::ColourFilter::kOff;
        const a11y::Matrix3 filter_m = a11y::daltonize_matrix(colour_filter);
        // SCREEN FLASHES Reduced: the TV static's frames 2..5 drawn from its first frame (no 15 Hz flicker; a11y.h)
        std::uint64_t static_first = 0;
        if (reduce_flashes)
            for (const auto& [key, t] : textures)
                if (t && t->name == a11y::kStaticFirstFrame) { static_first = key; break; }
        bool static_logged = false;
        const auto still_static = [&](std::uint64_t key) {
            if (!reduce_flashes || static_first == 0) return key;
            const auto t = textures.find(key);
            if (t == textures.end() || !a11y::static_frame(t->second->name)) return key;
            if (!static_logged && ++static_stills <= 5) std::printf("[a11y] TV static: %s drawn as %s (still)\n", t->second->name.c_str(), a11y::kStaticFirstFrame);
            static_logged = true;
            return static_first;
        };
        if (filter_on && (prompts || series) && prompt_tex != b3gfx::kNone && prompt_tex_filter != hud_colour_filter && !prompt_atlas.rgba().empty()) {
            std::vector<std::uint8_t> px = prompt_atlas.rgba();
            a11y::remap_pixels(filter_m, px.data(), px.size() / 4);
            dev.update_texture(prompt_tex_filtered, prompt_atlas.width(), prompt_atlas.height(), px.data());
            prompt_tex_filter = hud_colour_filter;
        }
        // mac5 (2026-11-10), inline1 (2026-12-19): the game's texts that name a button ("Press START button to continue",
        // "hold the R1 button for Aftertouch", "press R1 to boost", in every language) with those words drawn as the
        // device's button (prompts.h inline_button_swap): the font draw without the words (title_text), then the button
        // from the prompts' atlas as one more item right after it (title_glyph)
        std::map<std::size_t, HudDraw> title_text, title_glyph;
        static const std::size_t inline_min = [] {
            std::size_t n = 1 << 16;
            for (const InlineButtonLine& l : inline_button_lines()) n = std::min<std::size_t>(n, l.letters);
            return n;
        }();
        if (prompts && hud_fonts && prompt_tex != b3gfx::kNone)
            for (std::size_t di = 0; di < hud->draws.size(); ++di) {
                const HudDraw& d = hud->draws[di];
                if (d.texture == 0 || d.video >= 0 || d.tri.size() < 6 * inline_min) continue;   // (the shortest line's letters)
                const auto t = textures.find(d.texture);
                if (t == textures.end() || !t->second) continue;
                for (const HostFont& f : hud_fonts->fonts) {
                    if (f.raster != t->second->raster) continue;
                    std::vector<HudVertex> text, glyph;
                    if (inline_button_swap(d.tri, font_quad_chars(f, *t->second, d.tri), prompt_atlas, text, glyph)) {
                        HudDraw& td = title_text[di];
                        td = d;
                        td.tri = std::move(text);
                        HudDraw& gd = title_glyph[di];
                        gd = d;
                        gd.tri = std::move(glyph);
                        gd.wms = gd.wmt = 1;   // clamp
                        gd.linear = true;
                        gd.tfx_decal = false;
                        gd.tcc = true;
                        if (std::getenv("B3_PROMPT_TRACE"))
                            std::fprintf(stderr, "prompts: draw %zu (%s): a text's button words drawn as %s's button\n", di, t->second->name.c_str(),
                                         prompt_device_name(prompt_device));
                    }
                    break;
                }
            }
        // carsel1 (prompts.h series_glyphs): with CAR SERIES ON L1 / R1 on, the device's L1 / R1 beside the car pages'
        // series arrows: one more item right after each arrow's draw (title_glyph's steps), from the prompts' atlas
        if (series && prompt_tex != b3gfx::kNone) {
            std::vector<std::size_t> at;
            std::vector<const std::vector<HudVertex>*> arrows;
            for (std::size_t di = 0; di < hud->draws.size(); ++di) {
                const HudDraw& d = hud->draws[di];
                if (d.texture == 0 || d.video >= 0 || d.tri.size() < 6 || title_glyph.count(di)) continue;
                const auto t = textures.find(d.texture);
                if (t == textures.end() || !t->second || t->second->name != kSeriesArrowTexture) continue;
                at.push_back(di);
                arrows.push_back(&d.tri);
            }
            std::vector<std::vector<HudVertex>> glyphs;
            if (!arrows.empty() && b3replay::series_glyphs(arrows, prompt_atlas, glyphs)) {
                for (std::size_t k = 0; k < at.size(); ++k) {
                    if (glyphs[k].empty()) continue;
                    HudDraw& gd = title_glyph[at[k]];
                    gd = hud->draws[at[k]];
                    gd.tri = std::move(glyphs[k]);
                    gd.wms = gd.wmt = 1;   // clamp
                    gd.linear = true;
                    gd.tfx_decal = false;
                    gd.tcc = true;
                }
                if (series_glyph_frames++ == 0)
                    std::printf("[prompts] car series: %s's L1 / R1 drawn beside the series arrows\n", prompt_device_name(prompt_device));
            }
        }
        // menu-font (2026-11-10, Windows: DRIVER DETAILS > TROPHIES' scrolling hint cut at the 4:3 edge in mid-bar):
        // the ticker (CB3ScrollingText2dObject) lays out only the words inside its clip region (16..624), so in the panel
        // layout, whose bar runs to the window's edges, it is laid out again over the strip widened by ext each side
        // (hud_ticker_layout: the game's own layout, the text entering at the wide strip's right end) with its clip
        // widened as far: the PS2's 16-unit inset from the bar's ends, at the window's edges. The glyphs go in the
        // object's first draw of the font; its other draws of the font are emptied.
        std::map<std::size_t, HudDraw> ticker_draw;
        static const bool ticker_43 = std::getenv("B3_TICKER_43") != nullptr;   // the game's draw as before (comparisons)
        // 1.3.1 (HudObject::ticker_port, tools/native/pc_menu.h): a ticker whose text is the port's (the main menu's own
        // rows' help, in the LANGUAGE) is laid out so at every size, over the game's strip (ext 0) when not in the panels,
        // its wrap from its own width as the game's Prepare (0x31CB20) computes it: gap + the advances x the font's cell x 28
        if (hud_fonts && !ticker_43)
            for (std::size_t di = 0; di < hud->draws.size(); ++di) {
                const HudDraw& d = hud->draws[di];
                if (d.texture == 0 || d.video >= 0 || d.tri.empty() || d.object < 0 || std::size_t(d.object) >= hud->objects.size()) continue;
                const HudObject& o0 = hud->objects[std::size_t(d.object)];
                if (o0.ticker_font == 0 || (!panels && !o0.ticker_port) || !hud_in_clip_region(d, right)) continue;
                HudObject o_port;
                if (o0.ticker_port) {
                    o_port = o0;
                    for (const HostFont& hf : hud_fonts->fonts)
                        if (hf.raster == o0.ticker_font && !hf.glyphs.empty()) {
                            float adv = 0.0f;
                            for (const char16_t c : o0.ticker_text) adv += hf.find(std::uint16_t(c))->advance;
                            o_port.ticker_extent = o0.ticker_gap + adv * hf.scale_x * 28.0f;
                        }
                }
                const HudObject& o = o0.ticker_port ? o_port : o0;
                const float ext_t = panels ? ext : 0.0f;
                const auto t = textures.find(d.texture);
                if (t == textures.end() || !t->second || t->second->raster != o.ticker_font || t->second->w <= 0 || t->second->h <= 0) continue;
                bool first = true;
                for (const auto& [k, td] : ticker_draw) first = first && td.object != d.object;
                HudDraw& td = ticker_draw[di];
                td = d;
                td.tri.clear();
                if (!first) continue;
                const HostFont* f = nullptr;
                for (const HostFont& hf : hud_fonts->fonts) if (hf.raster == o.ticker_font) f = &hf;
                static const bool check = std::getenv("B3_TICKER_CHECK") != nullptr;
                if (check && f) {   // diagnostics: the layout at ext 0 against the game's own draw(s) of the object
                    std::vector<HudVertex> mine, game;
                    hud_ticker_layout(o, *f, float(t->second->tw) / float(t->second->w), float(t->second->th) / float(t->second->h), 0.0f,
                                      d.tri[0].rgba, d.tri[0].z, mine);
                    game = d.tri;
                    const auto solid = [](std::vector<HudVertex>& v) {   // the triangles with an area (strip joins dropped)
                        std::vector<HudVertex> o2;
                        for (std::size_t k = 0; k + 2 < v.size(); k += 3) {
                            const float ar = (v[k + 1].x - v[k].x) * (v[k + 2].y - v[k].y) - (v[k + 2].x - v[k].x) * (v[k + 1].y - v[k].y);
                            if (std::fabs(ar) > 1e-4f) o2.insert(o2.end(), v.begin() + std::ptrdiff_t(k), v.begin() + std::ptrdiff_t(k + 3));
                        }
                        v.swap(o2);
                    };
                    solid(mine);
                    solid(game);
                    float dx = 0, duv = 0;
                    for (std::size_t k = 0; k < std::min(mine.size(), game.size()); ++k) {
                        dx = std::max({dx, std::fabs(mine[k].x - game[k].x), std::fabs(mine[k].y - game[k].y)});
                        duv = std::max({duv, std::fabs(mine[k].u - game[k].u), std::fabs(mine[k].v - game[k].v)});
                    }
                    std::fprintf(stderr, "ticker check: scroll %.3f: %zu vertices laid out, %zu drawn; max |dxy| %.4f |duv| %.6f\n",
                                 double(o.ticker_scroll), mine.size(), game.size(), double(dx), double(duv));
                }
                if (!f || !hud_ticker_layout(o, *f, float(t->second->tw) / float(t->second->w), float(t->second->th) / float(t->second->h), ext_t,
                                             d.tri[0].rgba, d.tri[0].z, td.tri)) {
                    ticker_draw.erase(di);   // no record: the game's draw as it is
                    continue;
                }
                td.scissor[0] = int(std::lround(float(d.scissor[0]) - ext_t));
                td.scissor[2] = int(std::lround(float(d.scissor[2]) + ext_t));
            }
        // textsize1 (accessibility, HUD SIZE; a11y.h): the race HUD's components scaled about their EHUDAlign anchors. Per
        // draw: its group or -1 (drawn as the game has it). Groups: a listed component (align 0..7 about its anchor; align
        // 8, the race's messages, about its own centre), the EA TRAX panel, and a stylised message text drawn outside the
        // listed components (CB3StylisedText2dObject::_RenderNormal 0x3CFE40: "Get Ready!") per object. Left as they are:
        // the front end and the overlays made of its panels over a race (the pause menu, the event intro: menus stay at
        // 100 %), split-screen frames, the markers over cars, bands across the screen. Per group: its box where its draws
        // land (after the wide layout's shift, inside their scissors), its pivot and the scale it may take (fit_scale:
        // on screen; resolve_overlaps: apart from the others).
        std::vector<int> size_group;
        std::vector<a11y::Part> size_parts;
        const float size_want = a11y::hud_size_scale(hud_size);
        // [menus hook] the EA TRAX panel as laid in this frame (the online screens leave its box free): its draws' box, moved
        // with the window's left edge as the draws are (trax_group / trax_fe: by -ext), scaled below by HUD SIZE
        hud_trax_built = HudTrax{};
        if (trax_box[0] <= trax_box[2]) {
            hud_trax_built = HudTrax{true, trax_box[0] - ext, trax_box[1], trax_box[2] - ext, trax_box[3], false};
            // (its words: a textured run inside the panel from its top (within 20 units) at least two lines tall -- a page's
            //  prompt glyph or one-line word lying lower in its box is not; under RESULTS over a race frame the panel came
            //  without them)
            for (const HudDraw& d : hud->draws) {
                if (eatrax(d) || d.texture == 0 || d.tri.empty() || !trax_group(d)) continue;
                float y0 = 1e30f, y1 = -1e30f;
                for (const HudVertex& v : d.tri) { y0 = std::min(y0, v.y); y1 = std::max(y1, v.y); }
                if (y0 < trax_box[1] + 20.0f && y1 - y0 >= 16.0f) { hud_trax_built.text = true; break; }
            }
        }
        if (size_want > 1.0f && !frontend && !hud->split && !hud_overlay_panels(*hud)) {
            const int nc = int(hud->components.size());
            size_group.assign(hud->draws.size(), -1);
            size_parts.assign(std::size_t(nc) + 1, a11y::Part{});   // the components, then the EA TRAX panel, then the free texts
            std::vector<float> group_shift(size_parts.size(), 0.0f);
            std::map<int, int> text_group;   // object -> group (free stylised texts)
            for (std::size_t di = 0; di < hud->draws.size(); ++di) {
                const HudDraw& d = hud->draws[di];
                if (d.tri.empty() || (d.rgb_masked && !d.alpha_only) || int(d.fbw) * 64 != hud->width) continue;
                if (d.scissor[2] < d.scissor[0] || d.scissor[3] < d.scissor[1] || d.marker >= 0 || d.video >= 0) continue;
                a11y::Box b, inner;   // inner: without the vertices on a 4:3 edge (they stay at the window's edge)
                bool edge = false;
                for (const HudVertex& hv : d.tri) {
                    b.add(hv.x, hv.y);
                    const bool at_edge = std::fabs(hv.x) < 0.5f || std::fabs(hv.x - right) < 0.5f;
                    edge = edge || at_edge;
                    if (!at_edge) inner.add(hv.x, hv.y);
                }
                // (as the draw loop: wholly outside its PS2 scissor, nothing drawn)
                if (b.x1 <= float(d.scissor[0]) || b.x0 >= float(d.scissor[2] + 1) || b.y1 <= float(d.scissor[1]) || b.y0 >= float(d.scissor[3] + 1)) continue;
                // bands and fills across the screen (both 4:3 edges, or most of its width) stay
                if (b.x1 - b.x0 > 0.75f * right || (b.x0 < 0.5f && b.x1 > right - 0.5f)) continue;
                int g = -1;
                float shift = 0.0f;
                if (trax_group(d)) {
                    if (edge || (di < overlay_vertexwise.size() && overlay_vertexwise[di])) continue;
                    g = nc;
                    shift = ext > 0 ? -ext : 0.0f;
                } else {
                    if (di < overlay_shift.size() && overlay_shift[di] != 0.0f) continue;   // the pause menu's panels (menus stay)
                    if (d.object < 0 || std::size_t(d.object) >= hud->objects.size()) continue;
                    const HudObject& ob = hud->objects[std::size_t(d.object)];
                    const int c = ob.component;
                    if ((c < 0 || c >= nc) && ob.pc == kStylisedTextRender && !edge) {   // a free message text: its own group
                        auto [tg, fresh] = text_group.emplace(d.object, int(size_parts.size()));
                        if (fresh) { size_parts.emplace_back(); group_shift.push_back(0.0f); }
                        if (ext > 0) {   // (it moves with no anchor in the wide layout, unless its object has a side)
                            const auto a = anchor.find(d.object);
                            if (a != anchor.end() && a->second != 0 && !hud_in_clip_region(d, right)) continue;
                        }
                        g = tg->second;
                        size_group[di] = g;
                        b.x0 = std::max(b.x0, float(d.scissor[0]));
                        b.x1 = std::min(b.x1, float(d.scissor[2] + 1));
                        b.y0 = std::max(b.y0, float(d.scissor[1]));
                        b.y1 = std::min(b.y1, float(d.scissor[3] + 1));
                        size_parts[std::size_t(g)].box.add(b);
                        continue;
                    }
                    if (c < 0 || c >= nc || hud->components[std::size_t(c)].align < 0 || hud->components[std::size_t(c)].align > 8) continue;
                    // align 8 (absolute): the race's messages (TAKEDOWN, TAILGATING, AFTERTOUCH ...; the markers over cars
                    // are left out above): scaled about their own centre
                    const bool absolute = hud->components[std::size_t(c)].align == 8;
                    if (ext > 0 && !absolute) shift = (2.0f * hud->components[std::size_t(c)].fx - 1.0f) * ext;
                    // the shift the draw loop gives it: its object's side anchor (the wide layout's edge pieces: the POS /
                    // LAP panels' bars) or its component's; a draw that does not move with its component stays
                    float moved = shift;
                    if (ext > 0 && !hud_in_clip_region(d, right)) {
                        const auto a = anchor.find(d.object);
                        if (a != anchor.end() && a->second != 0) moved = float(a->second) * ext;
                    }
                    if (std::fabs(moved - shift) > 0.5f) continue;
                    // an edge piece (a panel's bar laid to the 4:3 edge) only in a side / corner component
                    // (textured: an untextured edge fill stretches in proportion in the wide layout)
                    if (edge && (absolute || hud->components[std::size_t(c)].fx == 0.5f || d.texture == 0)) continue;
                    g = c;
                }
                // its box where it lands, inside its scissor (an edge piece: its inner part, x)
                if (edge && !inner.empty()) { b.x0 = inner.x0; b.x1 = inner.x1; }
                b.x0 = std::max(b.x0, float(d.scissor[0])) + shift;
                b.x1 = std::min(b.x1, float(d.scissor[2] + 1)) + shift;
                b.y0 = std::max(b.y0, float(d.scissor[1]));
                b.y1 = std::min(b.y1, float(d.scissor[3] + 1));
                size_group[di] = g;
                size_parts[std::size_t(g)].box.add(b);
                group_shift[std::size_t(g)] = shift;
            }
            a11y::Box rect;   // the HUD rect (CB3HUD +0x48 / +0x50), else the raster
            if (hud->hud_rect[2] > hud->hud_rect[0] && hud->hud_rect[3] > hud->hud_rect[1]) {
                rect.add(hud->hud_rect[0], hud->hud_rect[1]);
                rect.add(hud->hud_rect[2], hud->hud_rect[3]);
            } else {
                rect.add(0, 0);
                rect.add(right, float(hud->height));
            }
            a11y::Box bounds;   // the visible 2D area: the window (the 4:3 box when the layout is 4:3)
            bounds.add(-ext, 0.0f);
            bounds.add(right + ext, float(hud->height));
            for (std::size_t g = 0; g < size_parts.size(); ++g) {
                a11y::Part& p = size_parts[g];
                if (p.box.empty()) continue;
                if ((g < std::size_t(nc) && hud->components[g].align == 8) || g > std::size_t(nc)) {   // a message: its own centre
                    p.pivot.x = 0.5f * (p.box.x0 + p.box.x1);
                    p.pivot.y = 0.5f * (p.box.y0 + p.box.y1);
                    p.message = true;
                } else if (g < std::size_t(nc)) {   // its anchor in the HUD rect (kept inside the window: the race HUD's
                                                    // bottom anchors lie below the raster, y 458 of 448)
                    const HudComponent& hc = hud->components[g];
                    p.pivot = a11y::anchor_pivot(hc.fx, hc.fy, rect, group_shift[g]);
                    p.pivot.x = std::clamp(p.pivot.x, bounds.x0, bounds.x1);
                    p.pivot.y = std::clamp(p.pivot.y, bounds.y0, bounds.y1);
                    p.message = hc.fx == 0.5f && hc.fy == 0.5f;
                } else {   // the EA TRAX panel: its own bottom-left corner (it sits at the window's left edge); a passing
                           // popup, it gives way to the steady HUD (the speedometer in its row)
                    p.pivot.x = p.box.x0;
                    p.pivot.y = p.box.y1;
                    p.message = true;
                }
                p.scale = a11y::fit_scale(p.box, p.pivot, size_want, bounds);
            }
            a11y::resolve_overlaps(size_parts, 2.0f);
            // [menus hook] the EA TRAX panel's scale as laid (about its bottom-left corner); not drawn in this frame: the scale
            // it would want (the online screens keep its corner free from its first frame)
            if (const a11y::Part& tp = size_parts[std::size_t(nc)]; !tp.box.empty() && hud_trax_built.shown && tp.scale > 1.0f) {
                HudTrax& t = hud_trax_built;   // (scaled about its pivot, as its draws are)
                t.x0 = tp.pivot.x + (t.x0 - tp.pivot.x) * tp.scale; t.x1 = tp.pivot.x + (t.x1 - tp.pivot.x) * tp.scale;
                t.y0 = tp.pivot.y + (t.y0 - tp.pivot.y) * tp.scale; t.y1 = tp.pivot.y + (t.y1 - tp.pivot.y) * tp.scale;
            }
            if (std::getenv("B3_HUD_SIZE_TRACE"))
                for (std::size_t g = 0; g < size_parts.size(); ++g) {
                    const a11y::Part& p = size_parts[g];
                    if (p.box.empty()) continue;
                    const HudComponent* hc = g < std::size_t(nc) ? &hud->components[g] : nullptr;
                    std::fprintf(stderr, "hud size: %s %08x align %d (%.1f, %.1f) box %.1f,%.1f-%.1f,%.1f pivot %.1f,%.1f scale %.3f of %.3f%s\n",
                                 hc ? "component" : g == std::size_t(nc) ? "EA TRAX" : "text", hc ? hc->addr : 0U, hc ? hc->align : -1, hc ? double(hc->fx) : 0.0,
                                 hc ? double(hc->fy) : 0.0, double(p.box.x0), double(p.box.y0), double(p.box.x1), double(p.box.y1),
                                 double(p.pivot.x), double(p.pivot.y), double(p.scale), double(size_want), p.message ? " (message)" : "");
                }
        }
        if (std::getenv("B3_THUMB_SEARCH") || std::getenv("B3_THUMB_ALL")) {
            // diagnostics: every car picture loaded drawn (B3_THUMB_DIR) or searched (thumb_search) once
            // B3_THUMB_SEARCH_MIN pictures are loaded (the search stalls the renderer: at a tour's last shot)
            std::vector<std::uint64_t> unused;
            std::size_t pics = 0;
            for (const auto& [key, tex] : textures) pics += tex && tex->ok && hud_thumbnail_name(tex->name) && thumb_file(tex->name) >= 0;
            const char* mn = std::getenv("B3_THUMB_SEARCH_MIN");
            std::fprintf(stderr, "thumb search: %zu car pictures loaded\n", pics);
            if (!mn || pics >= std::size_t(std::atoi(mn)))
            for (const auto& [key, tex] : textures)
                if (tex && tex->ok && hud_thumbnail_name(tex->name) && thumb_file(tex->name) >= 0 && !thumb_fit[thumb_file(tex->name)].done)
                    thumb_texture(dev, *tex, thumb_file(tex->name), 0, nullptr, key, 1, unused);
        }
        // paint3 (tools/native/carousel_models.h): the carousel slots whose model is not their picture's, each paired with a
        // quad of its picture: the slots of one picture in their order down the carousel with that picture's quads in
        // theirs (by their middles' y)
        std::map<std::pair<std::size_t, std::size_t>, const HostCarouselSlot*> thumb_override;
        std::set<std::size_t> thumb_override_draws;
        std::vector<b3gfx::TextureId> quad_tex;
        if (hud_carousel && !hud_carousel->slots.empty()) {
            std::map<std::uint32_t, std::vector<const HostCarouselSlot*>> by_raster;
            for (const HostCarouselSlot& sl : hud_carousel->slots) by_raster[sl.raster].push_back(&sl);
            for (auto& [raster, slots] : by_raster) {
                std::sort(slots.begin(), slots.end(), [](const HostCarouselSlot* x, const HostCarouselSlot* y) { return x->slot < y->slot; });
                std::vector<std::tuple<float, std::size_t, std::size_t>> quads;   // (middle y, draw, quad)
                for (std::size_t di = 0; di < hud->draws.size(); ++di) {
                    const HudDraw& d = hud->draws[di];
                    const auto t = d.texture ? textures.find(d.texture) : textures.end();
                    if (t == textures.end() || !t->second->ok || t->second->raster != raster || !hud_thumbnail_name(t->second->name) ||
                        d.tri.size() % 6 != 0)
                        continue;
                    for (std::size_t q = 0; q < d.tri.size() / 6; ++q) {
                        float y = 0;
                        for (std::size_t k = 0; k < 6; ++k) y += d.tri[6 * q + k].y;
                        quads.emplace_back(y / 6.0f, di, q);
                    }
                }
                std::sort(quads.begin(), quads.end());
                for (std::size_t k = 0; k < quads.size() && k < slots.size(); ++k) {
                    thumb_override[{std::get<1>(quads[k]), std::get<2>(quads[k])}] = slots[k];
                    thumb_override_draws.insert(std::get<1>(quads[k]));
                }
            }
        }
        // the draws in order, a title glyph's step right after its text's
        std::vector<std::pair<std::size_t, bool>> steps;
        steps.reserve(hud->draws.size() + title_glyph.size());
        for (std::size_t di = 0; di < hud->draws.size(); ++di) {
            steps.emplace_back(di, false);
            if (title_glyph.count(di)) steps.emplace_back(di, true);
        }
        for (const auto& [di, glyph_step] : steps) {
            if (framing_only && (glyph_step ? old_page_now : !framing_draw(*hud, hud->draws[di], own_heading) && !trax_group(hud->draws[di]))) continue;   // (EA TRAX by its texture)
            if (song_hidden && !glyph_step && trax_group(hud->draws[di])) continue;   // [menus hook] (stalled, no words: the panel not drawn)   // (the redesign: the page's content withheld;
                                                                                                           //  §9 phase A: an old page's prompt glyphs too)
            place_globes(di);
            const HudDraw* dp = &hud->draws[di];
            bool prompt_sub = false;
            if (glyph_step) {
                dp = &title_glyph[di];
                prompt_sub = true;   // its UVs point into the prompts' atlas
            } else if (const auto tt = title_text.find(di); tt != title_text.end()) {
                dp = &tt->second;
            } else if (const auto tk = ticker_draw.find(di); tk != ticker_draw.end()) {
                dp = &tk->second;   // menu-font: the ticker laid out over the wide strip
            } else if (prompts && dp->texture != 0 && dp->video < 0) {
                const auto t = textures.find(dp->texture);
                if (t != textures.end() && prompt_texture(t->second->name)) {
                    std::vector<HudVertex> tri;
                    // promptround: the 2D's units in the 4:3 box (an x unit over a y unit: 448 / 480), so a round button stays round
                    // (0 in the split-screen own layout: split_hud then places the 2D with its own scale, where dev's
                    // quads were already round; the review found the 4:3 correction made them 5% too wide there)
                    const float unit_aspect = hud_split_pass_ ? 0.0f : (4.0f / 3.0f) * float(hud->height) / float(hud->width);
                    // glyphs: the window's pixels per 2D y unit (the icons on whole pixels)
                    const float ppu = hud_split_pass_ || hud->height <= 0 ? 0.0f : float(prompt_atlas.built_for()) / float(hud->height);
                    prompt_sub = prompt_substitute(t->second->name, t->second->w, t->second->h, dp->tri, prompt_atlas, tri, unit_aspect, ppu);
                    if (prompt_sub) {
                        prompt_draw = *dp;
                        prompt_draw.tri = std::move(tri);
                        dp = &prompt_draw;
                    } else if (std::getenv("B3_PROMPT_TRACE")) {
                        std::fprintf(stderr, "prompts: draw %zu of %s (%zu triangles) kept: not a known piece\n", di, t->second->name.c_str(), dp->tri.size() / 3);
                    }
                }
            }
            const HudDraw& d = *dp;
            if (dbg) {
                float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
                for (const auto& v : d.tri) { x0 = std::min(x0, v.x); x1 = std::max(x1, v.x); y0 = std::min(y0, v.y); y1 = std::max(y1, v.y); }
                const auto t = textures.find(d.texture);
                std::fprintf(stderr, "hud draw: %zu tris tex %016llx (%s) clamp %d%d lin %d tcc %d alpha %02X abe %d aonly %d rgbmask %d fbp %u fbw %u scissor %d,%d-%d,%d box %.1f,%.1f-%.1f,%.1f rgba %02x%02x%02x%02x uv %.3f,%.3f\n",
                             d.tri.size() / 3, (unsigned long long)d.texture, t != textures.end() ? t->second->name.c_str() : "-", d.wms, d.wmt, d.linear, d.tcc, d.alpha, d.abe, d.alpha_only,
                             d.rgb_masked, d.fbp, d.fbw, d.scissor[0], d.scissor[1], d.scissor[2], d.scissor[3], x0, y0, x1, y1,
                             d.tri.empty() ? 0 : d.tri[0].rgba[0], d.tri.empty() ? 0 : d.tri[0].rgba[1], d.tri.empty() ? 0 : d.tri[0].rgba[2],
                             d.tri.empty() ? 0 : d.tri[0].rgba[3], d.tri.empty() ? 0.0 : double(d.tri[0].u), d.tri.empty() ? 0.0 : double(d.tri[0].v));
                if (std::getenv("B3HUD_DEBUG_V"))
                    for (std::size_t vi = 0; vi < d.tri.size(); ++vi)
                        std::fprintf(stderr, "    v%zu %.2f,%.2f uv %.4f,%.4f rgba %02x%02x%02x%02x\n", vi, double(d.tri[vi].x), double(d.tri[vi].y), double(d.tri[vi].u),
                                     double(d.tri[vi].v), d.tri[vi].rgba[0], d.tri[vi].rgba[1], d.tri[vi].rgba[2], d.tri[vi].rgba[3]);
                if (d.object >= 0 && std::size_t(d.object) < hud->objects.size()) {
                    const HudObject& o = hud->objects[std::size_t(d.object)];
                    const HudComponent* hc = o.component >= 0 ? &hud->components[std::size_t(o.component)] : nullptr;
                    std::fprintf(stderr, "  object %08x callback %08x component %08x align %d (%.2f, %.2f)\n", o.addr, o.pc,
                                 hc ? hc->addr : 0U, hc ? hc->align : -1, hc ? double(hc->fx) : 0.0, hc ? double(hc->fy) : 0.0);
                }
            }
            if (d.tri.empty() || (d.rgb_masked && !d.alpha_only)) continue;
            if (int(d.fbw) * 64 != hud->width) continue;   // Gt2d's passes into small offscreen targets (effects) [L]
            // an empty GS scissor (SetClipRegion 0x217A20 writes x 0..-1, y -1..0 for a region off the raster [C]) draws nothing
            if (d.scissor[2] < d.scissor[0] || d.scissor[3] < d.scissor[1]) continue;
            {   // mac5 (Mac 2026-11-08): a draw wholly outside its PS2 scissor drew nothing there [C GS]; the wide layout's
                // widened scissor showed it -- the pause menu's options parked left of the 4:3 screen before they slide in
                float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f;
                for (const HudVertex& hv : d.tri) {
                    x0 = std::min(x0, hv.x); x1 = std::max(x1, hv.x);
                    y0 = std::min(y0, hv.y); y1 = std::max(y1, hv.y);
                }
                if (x1 <= float(d.scissor[0]) || x0 >= float(d.scissor[2] + 1) || y1 <= float(d.scissor[1]) ||
                    y0 >= float(d.scissor[3] + 1))
                    continue;
            }
            b3gfx::DrawItem it;
            it.overlay = true;
            it.shading = b3gfx::Shading::kTrack;
            it.track_type = 0;
            it.textured = d.texture != 0;
            it.texture = b3gfx::kNone;
            if (d.video >= 0 && std::size_t(d.video) < hud->videos.size()) {
                // menu1 (§22): a movie's tiles: its captured picture (a dynamic texture per guest picture buffer), else
                // the placeholder (no picture in the capture: a file captured without B3PORT_SCENE_MOVIE)
                const HudVideo& hv = hud->videos[std::size_t(d.video)];
                it.textured = true;
                if (hv.picture && show_movies) {
                    b3gfx::TextureId& id = movie_tex.emplace(hv.pic, b3gfx::kNone).first->second;
                    auto& up = movie_up[hv.pic];
                    if (up != hv.picture || id == b3gfx::kNone) { dev.update_texture(id, hv.picture->w, hv.picture->h, hv.picture->rgba.data()); up = hv.picture; }
                    it.texture = id;
                } else {
                    if (movie_placeholder == b3gfx::kNone) {
                        // dark slate with diagonal stripes, every 16th texel: plainly not game art (2 x 2 repeats over a movie)
                        std::vector<std::uint8_t> px(64 * 64 * 4);
                        for (int y = 0; y < 64; ++y)
                            for (int x = 0; x < 64; ++x) {
                                const bool stripe = ((x + y) & 15) < 3;
                                std::uint8_t* q = px.data() + 4 * (y * 64 + x);
                                q[0] = stripe ? 70 : 34; q[1] = stripe ? 76 : 38; q[2] = stripe ? 92 : 50; q[3] = 255;
                            }
                        movie_placeholder = dev.create_texture({b3gfx::TextureLevel{64, 64, px.data()}});
                    }
                    it.texture = movie_placeholder;
                    it.repeat_u = it.repeat_v = true;
                }
                if (it.texture == b3gfx::kNone) continue;
            } else if (prompt_sub) {
                it.texture = filter_on && prompt_tex_filter == hud_colour_filter ? prompt_tex_filtered : prompt_tex;   // mac5: our glyphs (the UVs point into the atlas)
                if (it.texture == b3gfx::kNone) continue;
            } else if (d.texture != 0 && filter_on) {   // accessibility: HUD COLOUR FILTER's copy of the texture
                const std::uint64_t key = still_static(d.texture);
                auto tt = hud_textures_filtered.find({key, hud_colour_filter});
                if (tt == hud_textures_filtered.end()) {
                    const auto t = textures.find(key);
                    b3gfx::TextureId id = b3gfx::kNone;
                    if (t != textures.end() && t->second->ok)
                        id = hud_upload(dev, *t->second, [&](const std::uint8_t* rgba, int w, int h, int&, int&) {   // hdkey: and its original
                            std::vector<std::uint8_t> px(rgba, rgba + std::size_t(w) * std::size_t(h) * 4);
                            a11y::remap_pixels(filter_m, px.data(), px.size() / 4);
                            return px;
                        });
                    tt = hud_textures_filtered.emplace(std::make_pair(key, hud_colour_filter), id).first;
                }
                it.texture = tt->second;
                if (it.texture == b3gfx::kNone) continue;
            } else if (d.texture != 0 && !glyph_step && [&] {   // paint3: a car thumbnail drawn from a car's model
                           const auto t = textures.find(d.texture);
                           if (t == textures.end() || !t->second->ok || !hud_thumbnail_name(t->second->name)) return false;
                           return (thumb_sig != 0 && thumb_file(t->second->name) >= 0) || thumb_override_draws.count(di) != 0;
                       }()) {
                // each quad of the draw (the decoder joins neighbouring thumbnails of one picture): a carousel slot's own
                // model (tools/native/carousel_models.h: a traffic vehicle shown with its donor's picture), else the
                // picture's car in the player's paint, else the game's picture; the draw is split per quad below
                const HudTexture& t = *textures.find(d.texture)->second;
                const std::size_t nq = d.tri.size() % 6 == 0 ? d.tri.size() / 6 : 0;
                quad_tex.assign(std::max<std::size_t>(nq, 1), b3gfx::kNone);
                for (std::size_t q = 0; q < quad_tex.size(); ++q) {
                    const auto ov = thumb_override.find({di, q});
                    b3gfx::TextureId id = b3gfx::kNone;
                    if (ov != thumb_override.end()) {
                        const HostCarouselSlot& sl = *ov->second;
                        const bool painted = sl.paintable && thumb_sig != 0;
                        std::uint64_t key = 0xCBF29CE484222325ull;
                        for (const char c : sl.model) key = (key ^ std::uint8_t(c)) * 0x100000001B3ull;
                        key = ((key ^ std::uint64_t(sl.paint)) * 0x100000001B3ull) & ~1ull;   // (the HUD texture keys are odd)
                        id = thumb_texture(dev, t, thumb_file(sl.model), sl.paint, painted ? &thumb_paint : nullptr, key,
                                           painted ? thumb_sig : 1, thumb_used);
                    } else if (thumb_sig != 0 && thumb_file(t.name) >= 0) {
                        id = thumb_texture(dev, t, thumb_file(t.name), t.palette <= 0 ? 0 : t.palette, &thumb_paint, d.texture, thumb_sig, thumb_used);
                    }
                    quad_tex[q] = id != b3gfx::kNone ? id : game_texture(dev, d.texture, textures);
                }
                it.texture = quad_tex[0];
                if (it.texture == b3gfx::kNone) continue;
                if (nq < 2 || std::all_of(quad_tex.begin(), quad_tex.end(), [&](b3gfx::TextureId x) { return x == quad_tex[0]; })) quad_tex.clear();
            } else if (d.texture != 0) {
                const std::uint64_t key = still_static(d.texture);   // (d.texture unless SCREEN FLASHES Reduced)
                auto tt = hud_textures.find(key);
                if (tt == hud_textures.end()) {
                    const auto t = textures.find(key);
                    b3gfx::TextureId id = b3gfx::kNone;
                    if (t != textures.end() && t->second->ok) {
                        id = hud_upload(dev, *t->second);   // hdkey: and its original
                        if (const char* dir = std::getenv("B3HUD_TEXDIR"))   // debugging: the decoded rasters as PNG
                            b3asset::write_png_rgba(std::string(dir) + "/" + t->second->name + "_" + std::to_string(t->second->palette) + ".png",
                                                    t->second->img_w, t->second->img_h, t->second->rgba.data());
                    }
                    tt = hud_textures.emplace(key, id).first;
                }
                it.texture = tt->second;
                if (it.texture == b3gfx::kNone) continue;   // a raster the capture could not decode: left out (--info counts them)
            }
            it.gs_alpha = d.alpha;
            it.overlay_blend = d.abe;
            it.alpha_only = d.alpha_only;
            it.point_sample = !d.linear;
            if (hud_sharp && mag >= 2.0f && d.linear && d.texture != 0 && !glyph_step) {
                const auto t = textures.find(d.texture);
                const std::string& n = t != textures.end() ? t->second->name : std::string();
                it.sharp_alpha = n.size() >= 4 && n.compare(n.size() - 4, 4, "Font") == 0;   // GlobalFont, HeadFont, SmallFont
                // mac5 (Mac 2026-11-08: the profile keyboard's text looked low resolution): SmallFont's strokes are
                // thinner than a texel in places, and a 0.5 cut broke them up (y, v, w, k at 2560 x 1440)
                static const float env_level = [] { const char* e = std::getenv("B3_SMALLFONT_LEVEL"); return e ? float(std::atof(e)) : -1.0f; }();
                // menu-font (2026-11-10, Windows ~2000 x 1110: the TROPHIES checklist "hard to read", hairline strokes):
                // SmallFont is the menus' thin light font (128 x 128, 1-texel strokes, diagonals split over two texels). The
                // PS2 shows it at 448 lines through bilinear filtering, so each stroke carries a soft half-texel fringe that
                // reads as weight; the cut keeps a stroke 2 (1 - cut) texels wide (a full-coverage one). 0.2: 1.6 texels,
                // and never under kSmallFontMinStrokePx output pixels (the cut lowered further near 2 x, at most to 0.1)
                if (n == "SmallFont")
                    it.sharp_level = env_level > 0.0f ? env_level
                                                      : std::clamp(std::min(small_font_level, 1.0f - kSmallFontMinStrokePx / (2.0f * mag)), 0.1f, 0.5f);
            }
            // CLAMP_1 REPEAT (WMS / WMT 0; REGION_REPEAT 3 taken as repeat): the GS wraps at 2^TW, the GPU at the decoded
            // width, the same for the rasters that use it (BoostBits 64 x 64 [C])
            if (d.video < 0) {
                it.repeat_u = d.texture != 0 && (d.wms == 0 || d.wms == 3);
                it.repeat_v = d.texture != 0 && (d.wmt == 0 || d.wmt == 3);
            }
            // the component's anchor shift (wide layout): its frame's place in the HUD rect, fx 0 / 0.5 / 1
            // §29.9: a marker over a car keeps the car's place: no shift, no side, no edge rule. Its draws carry the last object
            // drawn before them (the arrow has none of its own), e.g. the TAKEDOWNS panel at the left edge
            const bool over_car = d.marker >= 0;
            float shift = 0;
            if (ext > 0 && !over_car && d.object >= 0 && std::size_t(d.object) < hud->objects.size()) {
                const int c = hud->objects[std::size_t(d.object)].component;
                if (c >= 0 && hud->components[std::size_t(c)].align >= 0 && hud->components[std::size_t(c)].align < 8)
                    shift = (2.0f * hud->components[std::size_t(c)].fx - 1.0f) * ext;
            }
            // incar: the SCORE banner below the bonnet view's mirror (hud_score_dy: set by mirror_frame when it is drawn)
            float score_dy = 0;
            if (hud_score_dy > 0 && !over_car && d.object >= 0 && std::size_t(d.object) < hud->objects.size()) {
                const int c = hud->objects[std::size_t(d.object)].component;
                if (c >= 0) {
                    const HudComponent& hc = hud->components[std::size_t(c)];
                    if (hc.addr == kScoreComponentP1 || hc.align == 0 || hc.addr == kPrimaryMessageP1) score_dy = hud_score_dy;
                }
            }
            const bool trax = ext > 0 && !lay_fe && !over_car && (trax_group(d) || (di < overlay_shift.size() && overlay_shift[di] != 0.0f));   // perf1
            if (trax) shift = trax_group(d) ? -ext : overlay_shift[di];
            // mac5 (Mac 2026-11-08): the menus' EA TRAX panel goes to the window's bottom-left corner too, whole
            // (not through the front end's band / panel rules)
            const bool trax_fe = ext > 0 && lay_fe && trax_group(d);
            if (trax_fe) shift = -ext;
            float dlo = 1e30f, dhi = -1e30f;   // the draw's extent (one object's run of one state)
            for (const HudVertex& hv : d.tri) { dlo = std::min(dlo, hv.x); dhi = std::max(dhi, hv.x); }
            // wide1: the front end's rules (hud_frontend_rule): a draw spanning the whole 4:3 width (a band, a panel,
            // the grid) or an untextured fill reaching an edge from inside extends; a movie never stretches
            const HudFrontendRule fe = panels ? plan.rule[di] : lay_fe && ext > 0 ? hud_frontend_rule(d, right) : HudFrontendRule{};
            // in the front end only the draws that extend see past the 4:3 clip: everything else ends at the PS2
            // screen's edge as before (the selection's sweeping ghost text, things parked off screen)
            const bool fe_extends = fe.extends();
            if (fe.tile) it.repeat_u = true;   // mac5: the garage's static tiles over the added width
            float sc0 = float(d.scissor[0]), sc2 = float(d.scissor[2] + 1);
            const bool clip_region = hud_in_clip_region(d, right);
            int side = 0;
            if (ext > 0 && !clip_region && !lay_fe && !over_car) {
                const auto a = anchor.find(d.object >= 0 ? d.object : -2 - int(di));
                if (a != anchor.end() && !trax) side = a->second;
            }
            if (ext > 0 && (!lay_fe || fe_extends || trax_fe)) {   // the full-width scissor widens with the output; a clip region moves with its component
                sc0 = sc0 <= 0.0f ? -ext : sc0 + shift;
                sc2 = sc2 >= right ? right + ext : sc2 + shift;
                // fe3: a draw that moves whole with a side-aligned component (no edge piece, no object anchor) keeps the
                // PS2's clip on its far side, moved with it: what lay past the 4:3 edge was never on screen. The boost
                // bar's background in the takedown camera runs to x 726.6 (roadrage1 8220), and its 640..727 tail showed
                // in mid-window once the bar moved left. Edge pieces and absolute components (the scrolling combo text)
                // keep the widened scissor (hud2).
                bool edge_piece = false;
                for (const HudVertex& hv : d.tri) edge_piece = edge_piece || std::fabs(hv.x) < 0.5f || std::fabs(hv.x - right) < 0.5f;
                if (!lay_fe && !clip_region && side == 0 && !edge_piece) {
                    if (shift < 0.0f && sc2 > right + shift) sc2 = right + shift;
                    if (shift > 0.0f && sc0 < shift) sc0 = shift;
                }
            }
            float sy0 = float(d.scissor[1]), sy1 = float(d.scissor[3] + 1);
            if (score_dy > 0) {   // (incar: a clip of its own moves with it; the window's edges stay)
                if (sy0 > 0.5f) sy0 += score_dy;
                if (sy1 < float(hud->height) - 0.5f) sy1 += score_dy;
            }
            // textsize1 (HUD SIZE): a scaled draw's clip sides inside the window scale with it (a clip region, the far-side
            // clip above); the window's own edges stay
            const a11y::Part* size_part = di < size_group.size() && size_group[di] >= 0 ? &size_parts[std::size_t(size_group[di])] : nullptr;
            if (size_part && size_part->scale == 1.0f) size_part = nullptr;
            if (size_part) {
                const a11y::Pivot& pv = size_part->pivot;
                const float s = size_part->scale;
                if (sc0 > -ext + 0.5f) sc0 = std::max(-ext, a11y::scale_about(sc0, pv.x, s));
                if (sc2 < right + ext - 0.5f) sc2 = std::min(right + ext, a11y::scale_about(sc2, pv.x, s));
                if (sy0 > 0.5f) sy0 = std::max(0.0f, a11y::scale_about(sy0, pv.y, s));
                if (sy1 < float(hud->height) - 0.5f) sy1 = std::min(float(hud->height), a11y::scale_about(sy1, pv.y, s));
            }
            it.scissor[0] = (1.0f - fw) / 2 + fw * sc0 / float(hud->width);
            it.scissor[1] = (1.0f - fh) / 2 + fh * sy0 / float(hud->height);
            it.scissor[2] = (1.0f - fw) / 2 + fw * sc2 / float(hud->width);
            it.scissor[3] = (1.0f - fh) / 2 + fh * sy1 / float(hud->height);
            // column-major: x' = sx x - fw + 1 / out_w, y' = fh - sy y - 1 / out_h (clip space, y up): the GS samples a
            // pixel at its integer corner, a GPU at its centre, so the 2D moves by half an output pixel [L GS
            // rasterisation rules; checked against the GS frame in §17]. hud1-hud2 moved it by half a 2D pixel, the same
            // at 640 x 448 but 2 output pixels at 1800 lines: the 3D showed above the crash letterbox [C hud3, §17.12].
            const float hx = out_w > 0 ? 1.0f / float(out_w) : 0.5f * sx, hy = out_h > 0 ? 1.0f / float(out_h) : 0.5f * sy;
            float m[16] = {sx, 0, 0, 0, 0, -sy, 0, 0, 0, 0, 1, 0, -fw + hx, fh - hy, 0.5f, 1};
            std::memcpy(it.model, m, sizeof m);
            it.first_index = std::uint32_t(is.size());
            // accessibility: SCREEN FLASHES Reduced -- a full-screen bright fill's lift capped (a11y.h flash_cut)
            a11y::FlashCut flash;
            if (reduce_flashes && d.video < 0) {
                const a11y::FlashDraw fd = hud_flash_draw(*hud, d, textures);
                flash = a11y::flash_cut(fd);
                if (flash.factor < 1.0f && ++flash_cuts <= 20)
                    std::printf("[a11y] screen flash capped: a white fill over %.0f%% of the screen, light %.2f, x %.2f%s\n",
                                double(fd.coverage) * 100.0, double(fd.light), double(flash.factor),
                                flash_cuts == 20 ? " (the rest not logged)" : "");
            }
            // cam1: a draw inside a clip region narrower than the raster (Gt2d's SetClipRegion: the car pages' list of
            // thumbnail cars, scissor 32..159) moves with that region (its component's shift, as sc0 / sc2 above), not
            // with its object's edge anchor: race2's car list object also draws the bottom band, whose right curve made
            // it right-anchored, so the thumbnails left their clip region (cut at 640 x 448, gone at 1920 x 1080)
            // (clip_region and side: above, before the scissor)
            for (std::size_t vi = 0; vi < d.tri.size(); ++vi) {
                const HudVertex& hv = d.tri[vi];
                b3gfx::Vertex v{};
                v.pos[0] = hv.x;
                v.uv[0] = hv.u;
                v.uv[1] = hv.v;
                if (trax_fe) {
                    v.pos[0] = hv.x - ext;
                } else if (di < edge_stretch.size() && edge_stretch[di]) {   // issue #25 (above)
                    HudFrontendRule span;
                    span.span = true;
                    hud_frontend_vertex(d, span, vi, right, ext, it.repeat_u || it.repeat_v, v.pos[0], v.uv[0], v.uv[1]);
                } else if (ext > 0 && lay_fe) {
                    hud_frontend_vertex(d, fe, vi, right, ext, it.repeat_u || it.repeat_v, v.pos[0], v.uv[0], v.uv[1]);
                } else if (ext > 0) {
                    // the edge pieces the game lays to the 4:3 box's edge (exactly at x 0 / 640) reach the output's edge:
                    // a textured triangle at one edge moves there whole (the crash band's end curve), one at both
                    // stretches (the band); an untextured draw touching an edge stretches: its vertices on an edge go
                    // to the output's edge, the others move with the object's anchor (the band's line, two gouraud
                    // quads, up to its moved end curve) or, without one, in proportion (the letterbox). The object's
                    // other pieces move with its anchor too; the rest (glyphs that merely cross an edge while scrolling
                    // included) moves with its component's anchor.
                    const std::size_t t0 = vi - vi % 3;
                    float lo = dlo, hi = dhi;
                    if (d.texture != 0) {
                        lo = hi = hv.x;
                        for (std::size_t k = t0; k < t0 + 3 && k < d.tri.size(); ++k) { lo = std::min(lo, d.tri[k].x); hi = std::max(hi, d.tri[k].x); }
                    }
                    const bool tl = std::fabs(lo) < 0.5f, tr = std::fabs(hi - right) < 0.5f;
                    float dx = side != 0 ? float(side) * ext : shift;
                    if (over_car || (di < mosaic.size() && mosaic[di])) {}   // issue #25: a picture's tile keeps its place
                    else if (trax && di < overlay_vertexwise.size() && overlay_vertexwise[di])   // perf1: a moved row's selection bar
                        dx = std::fabs(hv.x) < 0.5f ? -ext : std::fabs(hv.x - right) < 0.5f ? ext : shift;
                    else if (d.texture == 0 && (tl || tr)) {
                        if (std::fabs(hv.x) < 0.5f) dx = -ext;
                        else if (std::fabs(hv.x - right) < 0.5f) dx = ext;
                        else if (side == 0) dx = (2.0f * hv.x / right - 1.0f) * ext;
                    }
                    else if (tl && tr) dx = hv.x < 0.5f * right ? -ext : ext;
                    else if (tl) dx = -ext;
                    else if (tr) dx = ext;
                    v.pos[0] = hv.x + dx;
                }
                v.pos[1] = hv.y + score_dy;
                if (size_part) {   // textsize1 (HUD SIZE): about its component's anchor; a vertex on the 4:3 box's edge
                                   // (a panel's bar laid to it) stays at the window's edge, the bar grows from there
                    if (!(std::fabs(hv.x) < 0.5f || std::fabs(hv.x - right) < 0.5f))
                        v.pos[0] = a11y::scale_about(v.pos[0], size_part->pivot.x, size_part->scale);
                    v.pos[1] = a11y::scale_about(v.pos[1], size_part->pivot.y, size_part->scale);
                }
                if (!glyph_step) {   // mac5 (menu mouse): where the vertex lands, in output fractions (x' / y' below, without the half pixel)
                    const std::size_t per = d.tri.size() % 6 == 0 ? 6 : 3;
                    std::vector<ScreenBox>& pc = hud_draw_pieces[di];
                    if (pc.size() <= vi / per) pc.resize(vi / per + 1);
                    pc[vi / per].add(0.5f * (sx * v.pos[0] + 1.0f - fw), 0.5f * (sy * v.pos[1] + 1.0f - fh));
                }
                // an untextured vertex exactly on the raster's edge goes one 2D pixel past it (the scissor / the window
                // clips it): the GS covers the edge pixel, while a GPU pixel centre on the edge moved by half an output
                // pixel is a fill-rule tie (the crash letterbox's y 0 / 448 [C roadrage1 5730])
                if (d.texture == 0) {
                    if (std::fabs(hv.x) < 0.01f) v.pos[0] -= 1.0f;
                    else if (std::fabs(hv.x - right) < 0.01f) v.pos[0] += 1.0f;
                    if (std::fabs(hv.y) < 0.01f) v.pos[1] -= 1.0f;
                    else if (std::fabs(hv.y - float(hud->height)) < 0.01f) v.pos[1] += 1.0f;
                }
                // TFX DECAL = MODULATE by 0x80 (Cv = Ct, Av = At)
                const std::uint8_t* c = hv.rgba;
                const std::uint8_t k[4] = {0x80, 0x80, 0x80, 0x80};
                if (d.tfx_decal && d.texture != 0) c = k;
                std::uint8_t faded[4];
                if (fe.fade) {   // fe3: the ticker fades out at its clip region's ends instead of ending in a hard cut
                    const float lo = float(d.scissor[0]), hi = float(d.scissor[2] + 1);
                    const float f = std::clamp((hv.x - lo) / kFeTickerFade, 0.0f, 1.0f) * std::clamp((hi - hv.x) / kFeTickerFade, 0.0f, 1.0f);
                    std::memcpy(faded, c, 4);
                    faded[3] = std::uint8_t(std::lround(float(c[3]) * f));
                    c = faded;
                }
                v.rgba = std::uint32_t(c[0]) | std::uint32_t(c[1]) << 8 | std::uint32_t(c[2]) << 16 | std::uint32_t(c[3]) << 24;
                if (flash.factor < 1.0f) {   // accessibility: SCREEN FLASHES Reduced
                    const auto scaled = [&](std::uint32_t sh) { return std::uint32_t(std::lround(float(v.rgba >> sh & 0xFFu) * flash.factor)) << sh; };
                    v.rgba = flash.scale_alpha ? (v.rgba & 0x00FFFFFFu) | scaled(24) : scaled(0) | scaled(8) | scaled(16) | (v.rgba & 0xFF000000u);
                }
                if (filter_on && d.video < 0) v.rgba = a11y::remap_rgba(filter_m, v.rgba);   // accessibility: HUD COLOUR FILTER (not the movies)
                is.push_back(std::uint32_t(vs.size()));
                vs.push_back(v);
            }
            it.index_count = std::uint32_t(is.size()) - it.first_index;
            if (!quad_tex.empty() && it.index_count == 6 * quad_tex.size()) {   // paint3: a quad's own picture each
                for (std::size_t q = 0; q < quad_tex.size(); ++q) {
                    b3gfx::DrawItem qi = it;
                    qi.first_index = it.first_index + std::uint32_t(6 * q);
                    qi.index_count = 6;
                    qi.texture = quad_tex[q];
                    hud_items.push_back(qi);
                    hud_item_marker.push_back(d.marker);
                    hud_item_draw.resize(hud_items.size(), -1);
                    hud_item_draw.back() = int(di);
                }
                quad_tex.clear();
            } else {
            quad_tex.clear();
            hud_items.push_back(it);
            hud_item_marker.push_back(d.marker);
            hud_item_draw.resize(hud_items.size(), -1);   // splitlayout1 (split_hud): the draw it came from
            hud_item_draw.back() = int(di);
            }
            if (panels && movie_fill && int(di) == plan.backdrop) side_fill(dev, *hud, d, plan.box, it, textures, right, ext, vs, is);
            if (panels && movie_fill && int(di) != plan.backdrop)   // mac5: pictures at a 4:3 edge (the Crash Nav map's tiles)
                for (const HudFrontendPlan::EdgeImage& e : plan.edge_images)
                    if (e.draw == int(di)) side_fill(dev, *hud, d, e.box, it, textures, right, ext, vs, is);
        }
        place_globes(hud->draws.size());
        if (!vs.empty()) {
            dev.update_vertex_buffer(hud_vb, vs.data(), vs.size());
            dev.update_index_buffer(hud_ib, is.data(), is.size());
        }
        for (auto& it : hud_items) { it.vertices = hud_vb; it.indices = hud_ib; }
        hud_item_model.resize(hud_items.size());
        hud_item_count.resize(hud_items.size());
        for (std::size_t k = 0; k < hud_items.size(); ++k) {
            std::memcpy(hud_item_model[k].data(), hud_items[k].model, sizeof hud_items[k].model);
            hud_item_count[k] = hud_items[k].index_count;
        }
        // paint2: the thumbnails no longer drawn give their slots back (no growth while browsing cars and colours)
        for (auto ts = hud_thumb_textures.begin(); ts != hud_thumb_textures.end();) {
            if (std::find(thumb_used.begin(), thumb_used.end(), ts->first) != thumb_used.end()) { ++ts; continue; }
            if (ts->second.id != b3gfx::kNone) hud_thumb_free.push_back(ts->second.id);
            if (ts->second.job.on()) thumb_orphans.push_back(std::move(ts->second.job));   // paint3
            ts = hud_thumb_textures.erase(ts);
        }
        for (auto& [f, fit] : thumb_fit)   // paint3: a framing's picture for a car no longer shown: taken when done
            if (fit.job.on() && !thumb_files_used.count(f)) thumb_orphans.push_back(std::move(fit.job)), fit.job = PictureJob{};
        if (!thumb_orphans.empty()) thumb_busy = true;
        thumb_models_release(dev);   // paint3
        if (thumb_busy && std::getenv("B3_THUMB_LOG") && std::getenv("B3_THUMB_LOST"))
            std::fprintf(stderr, "car thumbnails: tick %llu: busy\n", static_cast<unsigned long long>(hud_tick));
        if (thumb_build_ms >= 2.0 && std::getenv("B3_THUMB_LOG"))
            std::fprintf(stderr, "car thumbnails: tick %llu: %.1f ms in this build\n", static_cast<unsigned long long>(hud_tick), thumb_build_ms);
        hud_built = hud;
        hud_aspect = aspect;
        hud_built_wide = hud_wide;
        hud_built_sharp = hud_sharp;
        hud_built_h = out_h;
        hud_built_w = out_w;
        hud_built_frontend = frontend;
        hud_built_fe_layout = fe_layout;
        hud_built_movie_fill = movie_fill;
        hud_built_prompt = prompt_device;
        hud_built_prompt_keys = prompt_keys;
        hud_built_fonts = hud_fonts;
        hud_built_filter = hud_colour_filter;
        hud_built_flashes = reduce_flashes;
        hud_built_size = hud_size;
        hud_built_series = series_glyphs;
    }
    hud_trax = hud_trax_built;   // [menus hook] (this frame's: built now or kept with a cached build)
    if (static const bool tt = [] { const char* e = std::getenv("B3NATIVE_TRAX_TRACE"); return e && *e == '1'; }(); tt) {
        static HudTrax said{};
        if (hud_trax.shown != said.shown || hud_trax.text != said.text) {
            said = hud_trax;
            std::fprintf(stderr, "hud trax: %s, its words %s, box %.1f,%.1f-%.1f,%.1f (frontend %d, framing_only %d)\n", hud_trax.shown ? "shown" : "none",
                         hud_trax.text ? "drawn" : "missing", double(hud_trax.x0), double(hud_trax.y0), double(hud_trax.x1), double(hud_trax.y1), frontend ? 1 : 0, framing_only ? 1 : 0);
        }
    }
    // hud4: the world-anchored markers, placed for this frame (the cached items keep their captured vertices; only
    // their 2D -> clip matrix moves: x' = x0 + r (x - x0) + dx about the marker's projected point x0)
    hud_marker_place.assign(hud->markers.size(), MarkerPlace{});
    if (!hud->markers.empty()) {
        for (std::size_t m = 0; m < hud->markers.size(); ++m) {
            const HudMarker& mk = hud->markers[m];
            MarkerPlace& pl = hud_marker_place[m];
            pl.x = mk.x;
            pl.y = mk.y;
            if (!hud_reproject || proj == nullptr || !mk.valid) {
                // orbitcam1: at the game's place, which its camera gave: shrunk away while the view is turned from it
                const float keep = 1.0f - std::clamp(orbit_away[mk.view == 1 ? 1 : 0], 0.0f, 1.0f);
                if (keep < 1.0f) {
                    pl.r = keep;
                    pl.shown = keep > 0.02f;
                }
                continue;
            }
            float w[3] = {mk.world[0], mk.world[1], mk.world[2]};
            if (mk.vehicle != 0 && proj->vehicles != nullptr)
                for (const Vehicle& v : *proj->vehicles)
                    if (v.id == mk.vehicle) { for (int k = 0; k < 3; ++k) w[k] = v.main.r[3][k] + mk.offset[k]; break; }
            float x, y, z;
            const bool in_view = proj->split   // §29.9: through its own player's view, into that view's half
                ? hud_project_split(mk.view == 1 ? proj->view_proj2 : proj->view_proj, mk.view, aspect, hud->width, hud->height, w, &x, &y, &z)
                : hud_project(proj->view_proj, aspect, hud->width, hud->height, w, &x, &y, &z);
            if (!in_view || !(z > mk.znear)) { pl.shown = false; continue; }
            pl.dx = x - mk.x;
            pl.dy = y - mk.y;
            pl.x = x;
            pl.y = y;
            // the game's size rule (capped at 320) at the new depth, relative to the captured size
            if (mk.size > 0 && mk.z > 0) {
                const float uncapped = mk.size >= 320.0f ? mk.size : mk.size * hud_marker_size_rule(z) / hud_marker_size_rule(mk.z);
                pl.r = std::clamp(std::min(320.0f, uncapped) / mk.size, 0.25f, 4.0f);
                if (mk.size >= 320.0f) pl.r = 1.0f;
            }
        }
    }
    // takedowncam (no marker in takedown mode): the world-anchored markers shrunk away by their view's
    // takedown-camera share -- the game's own takedown camera's (both rows), or TAKEDOWN CAMERA Revenge's (1)
    for (std::size_t m = 0; m < hud_marker_place.size(); ++m) {
        const float td = std::clamp(marker_takedown[hud->markers[m].view == 1 ? 1 : 0], 0.0f, 1.0f);
        if (!(td > 0.0f)) continue;
        MarkerPlace& pl = hud_marker_place[m];
        pl.r *= 1.0f - td;
        pl.shown = pl.shown && 1.0f - td > 0.02f;
    }
    for (std::size_t k = 0; k < hud_items.size() && k < hud_item_marker.size(); ++k) {
        const int m = hud_item_marker[k];
        if (m < 0 || std::size_t(m) >= hud_marker_place.size()) continue;
        const MarkerPlace& pl = hud_marker_place[std::size_t(m)];
        const HudMarker& mk = hud->markers[std::size_t(m)];
        const auto& b = hud_item_model[k];
        b3gfx::DrawItem& it = hud_items[k];
        std::memcpy(it.model, b.data(), sizeof it.model);
        it.index_count = pl.shown ? hud_item_count[k] : 0;
        // column-major M; the vertex (x, y) becomes (r x + tx, r y + ty), tx = (1 - r) x0 + dx
        float dx = pl.dx;
        if (hud_mirror && b[0] != 0.0f) {
            // gameopts (MIRROR MODE): the marker's point at its mirror about the view's middle (clip x -> -x; the 2D -> clip
            // matrix has no shear: b[4] is 0), the marker itself drawn as it is
            const float x0 = mk.x + pl.dx;
            dx = (-x0 - 2.0f * b[12] / b[0]) - mk.x;
        }
        const float tx = (1.0f - pl.r) * mk.x + dx, ty = (1.0f - pl.r) * mk.y + pl.dy;
        for (int i = 0; i < 4; ++i) {
            it.model[12 + i] = b[12 + i] + b[i] * tx + b[4 + i] * ty;
            it.model[i] = b[i] * pl.r;
            it.model[4 + i] = b[4 + i] * pl.r;
        }
    }
    out.insert(out.end(), hud_items.begin(), hud_items.end());
}

// fe3 (§30): the backdrop's side fill: beside the backdrop (a movie, else a full-width picture), out to the window's
// edges, a blurred copy of its own picture's outer band (kFillDepth units) mirrored about its edge, darkened towards the
// window's edge. Drawn right
// after the backdrop, so the game's later draws (the bg strips' fades, the grid) go over it as over the picture.
void View::side_fill(b3gfx::Device& dev, const HudFrame& hud, const HudDraw& d, const float box[4], const b3gfx::DrawItem& base,
                     const std::map<std::uint64_t, std::shared_ptr<const HudTexture>>& textures, float right, float ext,
                     std::vector<b3gfx::Vertex>& vs, std::vector<std::uint32_t>& is) {
    b3gfx::TextureId tex = b3gfx::kNone;
    if (d.video >= 0 && std::size_t(d.video) < hud.videos.size()) {
        const HudVideo& hv = hud.videos[std::size_t(d.video)];
        if (!hv.picture || !show_movies) return;
        auto& slot = fill_movie.emplace(hv.pic, std::make_pair(std::shared_ptr<const HudPicture>(), b3gfx::kNone)).first->second;
        if (slot.first != hv.picture || slot.second == b3gfx::kNone) {
            int bw = 0, bh = 0;
            const std::vector<std::uint8_t> px = fill_blur(hv.picture->rgba.data(), hv.picture->w, hv.picture->h, bw, bh);
            dev.update_texture(slot.second, bw, bh, px.data());
            slot.first = hv.picture;
        }
        tex = slot.second;
    } else if (hud_colour_filter != 0) {   // accessibility: HUD COLOUR FILTER -- the fill of the filtered picture
        auto it = fill_still_filtered.find({d.texture, hud_colour_filter});
        if (it == fill_still_filtered.end()) {
            b3gfx::TextureId id = b3gfx::kNone;
            const auto t = textures.find(d.texture);
            if (t != textures.end() && t->second->ok)
                id = hud_upload(dev, *t->second, [&](const std::uint8_t* rgba, int w, int h, int& bw, int& bh) {   // hdkey: and its original
                    std::vector<std::uint8_t> px = fill_blur(rgba, w, h, bw, bh);
                    a11y::remap_pixels(a11y::daltonize_matrix(a11y::colour_filter(hud_colour_filter)), px.data(), px.size() / 4);
                    return px;
                });
            it = fill_still_filtered.emplace(std::make_pair(d.texture, hud_colour_filter), id).first;
        }
        tex = it->second;
    } else {
        auto it = fill_still.find(d.texture);
        if (it == fill_still.end()) {
            b3gfx::TextureId id = b3gfx::kNone;
            const auto t = textures.find(d.texture);
            if (t != textures.end() && t->second->ok)   // hdkey: and its original
                id = hud_upload(dev, *t->second, [](const std::uint8_t* rgba, int w, int h, int& bw, int& bh) { return fill_blur(rgba, w, h, bw, bh); });
            it = fill_still.emplace(d.texture, id).first;
        }
        tex = it->second;
    }
    if (tex == b3gfx::kNone || d.tri.size() < 3) return;
    // the backdrop's affine map (x, y) -> (u, v), from its first triangle with an area (a movie's tiles share it)
    float m[6] = {0, 0, 0, 0, 0, 0};
    bool ok = false;
    for (std::size_t t0 = 0; t0 + 2 < d.tri.size() && !ok; t0 += 3) {
        const HudVertex &a = d.tri[t0], &b = d.tri[t0 + 1], &c = d.tri[t0 + 2];
        const float det = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
        if (std::fabs(det) < 1e-3f) continue;
        const float ux = ((b.u - a.u) * (c.y - a.y) - (c.u - a.u) * (b.y - a.y)) / det, uy = ((c.u - a.u) * (b.x - a.x) - (b.u - a.u) * (c.x - a.x)) / det;
        const float vx = ((b.v - a.v) * (c.y - a.y) - (c.v - a.v) * (b.y - a.y)) / det, vy = ((c.v - a.v) * (b.x - a.x) - (b.v - a.v) * (c.x - a.x)) / det;
        m[0] = ux; m[1] = uy; m[2] = a.u - ux * a.x - uy * a.y;
        m[3] = vx; m[4] = vy; m[5] = a.v - vx * a.x - vy * a.y;
        ok = true;
    }
    if (!ok) return;
    const HudVertex& c0 = d.tri[0];
    auto colour = [&](float k) {
        const std::uint8_t* c = (d.tfx_decal && d.texture != 0) ? nullptr : c0.rgba;
        const float r = c ? float(c[0]) : 128.0f, g = c ? float(c[1]) : 128.0f, b = c ? float(c[2]) : 128.0f, a = c ? float(c[3]) : 128.0f;
        return std::uint32_t(std::lround(r * k)) | std::uint32_t(std::lround(g * k)) << 8 | std::uint32_t(std::lround(b * k)) << 16 | std::uint32_t(std::lround(a)) << 24;
    };
    const float y0 = box[1], y1 = box[3];
    for (int side = -1; side <= 1; side += 2) {
        const float edge = side < 0 ? box[0] : box[2];
        if (side < 0 ? edge > 0.5f : edge < right - 0.5f) continue;   // only beside an edge it reaches
        const float outer = side < 0 ? -ext - 2.0f : right + ext + 2.0f;
        const float xs[2] = {edge, outer}, ks[2] = {kFillInner, kFillOuter};
        b3gfx::DrawItem it = base;
        it.texture = tex;
        it.repeat_u = it.repeat_v = false;
        it.point_sample = false;
        it.sharp_alpha = false;
        it.scissor[0] = 0.0f;
        it.scissor[2] = 1.0f;
        it.first_index = std::uint32_t(is.size());
        const std::uint32_t v0i = std::uint32_t(vs.size());
        for (int yi = 0; yi < 2; ++yi)
            for (int xi = 0; xi < 2; ++xi) {
                // mirrored about the backdrop's edge, the whole side from its outer kFillDepth units only: an extension of
                // the edge's colours, not a reflection of what is inside (the intro movie's centred logo)
                // mac5: a still picture (the loading screens) mirrors as deep as the side itself, up to half the picture --
                // its outer 96 units stretched over an ultra-wide side read as streaks of static on a Mac
                const float depth = d.video >= 0 ? kFillDepth : std::max(kFillDepth, std::min(std::fabs(outer - edge), 0.5f * (box[2] - box[0])));
                const float k = std::min(1.0f, depth / std::max(1.0f, std::fabs(outer - edge)));
                const float x = xs[xi], y = yi ? y1 : y0, mx = edge - (x - edge) * k;
                b3gfx::Vertex v{};
                v.pos[0] = x;
                v.pos[1] = y;
                v.uv[0] = std::clamp(m[0] * mx + m[1] * y + m[2], 0.0f, 1.0f);
                v.uv[1] = std::clamp(m[3] * mx + m[4] * y + m[5], 0.0f, 1.0f);
                v.rgba = colour(ks[xi]);
                vs.push_back(v);
            }
        for (std::uint32_t k : {0U, 1U, 3U, 0U, 3U, 2U}) is.push_back(v0i + k);
        it.index_count = 6;
        hud_items.push_back(it);
        hud_item_marker.push_back(-1);
    }
}

// wide1: a host UI layer (§27; the PC settings page): its quads in the 640 x 448 picture mapped as hud_list maps the 2D (the 4:3 box,
// half an output pixel), drawn last with GS alpha 0x44 ((Cs - Cd) As + Cd); colours at the game's 2D intensity
// (vertex 64 x c, alpha 128 x a: Cv = Ct Cf >> 7 into the half-intensity frame the present pass doubles)
void View::host_ui_list(b3gfx::Device& dev, const std::shared_ptr<const HostUi>& ui, float aspect, std::vector<b3gfx::DrawItem>& out,
                        int out_h, int out_w, int slot) {
    if (!show_host_ui || ui == nullptr || ui->quads.empty() || !(aspect > 0)) return;
    HostUiBuild& B = host_build[std::clamp(slot, 0, 2)];
    if (B.built != ui || B.aspect != aspect || B.h != out_h || B.w != out_w || B.filter != hud_colour_filter || B.sharp != hud_sharp) {
        B.items.clear();
        B.sharp = hud_sharp;
        const a11y::ColourFilter colour_filter = a11y::colour_filter(hud_colour_filter);   // accessibility (a11y.h)
        const a11y::Matrix3 filter_m = a11y::daltonize_matrix(colour_filter);
        constexpr float W = 640.0f, H = 448.0f;
        const float fw = std::min(1.0f, (4.0f / 3.0f) / aspect), fh = std::min(1.0f, aspect / (4.0f / 3.0f));
        const float sx = 2.0f * fw / W, sy = 2.0f * fh / H;
        const bool sharp_fonts = hud_sharp && float(out_h) * fh / H >= 2.0f;   // (as the HUD's fonts: from 2 x up)
        const float hx = out_w > 0 ? 1.0f / float(out_w) : 0.5f * sx, hy = out_h > 0 ? 1.0f / float(out_h) : 0.5f * sy;
        const float m[16] = {sx, 0, 0, 0, 0, -sy, 0, 0, 0, 0, 1, 0, -fw + hx, fh - hy, 0.5f, 1};
        const auto tex = [&](const std::string& p) {
            auto it = host_ui_tex.find(p);
            if (it == host_ui_tex.end()) {
                b3gfx::TextureId id = b3gfx::kNone;
                if (p.empty()) {
                    const std::uint8_t white[4] = {255, 255, 255, 255};
                    id = dev.create_texture({b3gfx::TextureLevel{1, 1, white}});
                } else if (p.rfind("img:", 0) == 0) {
                    // settingsui: a picture the host made (the page's button glyphs). One texture slot, refilled when the
                    // picture changes (a new device or a rebound key), so a change does not keep the old one until a reset
                    if (p == host_img_name) return host_img_tex;
                    for (const auto& im : ui->images)
                        if (im && "img:" + im->name == p && im->w > 0 && im->h > 0 && im->rgba.size() >= std::size_t(im->w) * std::size_t(im->h) * 4) {
                            dev.update_texture(host_img_tex, im->w, im->h, im->rgba.data());
                            host_img_name = host_img_tex == b3gfx::kNone ? std::string() : p;
                            break;
                        }
                    return p == host_img_name ? host_img_tex : b3gfx::kNone;
                } else if (p.rfind("hudtex:", 0) == 0) {   // mac5: a captured HUD texture by raster (the PC SETTINGS page's fonts);
                                                           // online redesign: ":<palette>" after it picks that CLUT (a car's paint)
                    char* end = nullptr;
                    const std::uint32_t raster = std::uint32_t(std::strtoul(p.c_str() + 7, &end, 16));
                    const bool by_palette = end && *end == ':';
                    const int palette = by_palette ? std::atoi(end + 1) : 0;
                    if (host_ui_hud_textures)
                        for (const auto& [key, t] : *host_ui_hud_textures)
                            if (t && t->ok && t->raster == raster && !t->rgba.empty() && (!by_palette || std::max(t->palette, 0) == palette)) {
                                id = hud_upload(dev, *t);   // hdkey: and its original
                                if (t->name == "SmallFont") host_ui_small_font.insert(p);   // sharptext: its lower cut
                                break;
                            }
                    if (id == b3gfx::kNone) return id;   // not captured yet: try again next build (no cache entry)
                } else {
                    int w = 0, h = 0;
                    std::vector<std::uint8_t> px;
                    if (read_png_rgba(p, w, h, px)) id = dev.create_texture({b3gfx::TextureLevel{w, h, px.data()}});
                    else std::fprintf(stderr, "[b3replay] host UI: cannot read %s\n", p.c_str());
                }
                it = host_ui_tex.emplace(p, id).first;
            }
            return it->second;
        };
        std::vector<b3gfx::Vertex> vs;
        std::vector<std::uint32_t> is;
        // widescreen: the picture units the window shows (a cover quad's edge coordinates move out to them, and it is not clipped to the box)
        const HostUiExtent ext = host_ui_extent(aspect);
        const float wl = ext.left, wr = ext.right, wt = ext.top, wb = ext.bottom;
        const bool boxed = fw < 1.0f || fh < 1.0f;
        bool item_cover = false;
        for (const HostUiQuad& q : ui->quads) {
            const b3gfx::TextureId t = tex(ui->paths[q.path]);
            if (t == b3gfx::kNone) continue;
            const bool cover = boxed && q.cover != 0;
            const bool sharp = sharp_fonts && q.font;
            // sharptext: SmallFont's thin strokes with the HUD's lower cut (hud_list's rule), the others at 0.5
            const float level = sharp && host_ui_small_font.count(ui->paths[q.path])
                                    ? std::clamp(std::min(small_font_level, 1.0f - kSmallFontMinStrokePx / (2.0f * float(out_h) * fh / H)), 0.1f, 0.5f)
                                    : 0.5f;
            if (B.items.empty() || B.items.back().texture != t || item_cover != cover || B.items.back().gs_alpha != q.blend ||
                B.items.back().sharp_alpha != sharp || B.items.back().sharp_level != level) {
                item_cover = cover;
                b3gfx::DrawItem it;
                it.overlay = true;
                it.shading = b3gfx::Shading::kTrack;
                it.track_type = 0;
                it.textured = true;
                it.texture = t;
                it.gs_alpha = q.blend;
                it.sharp_alpha = sharp;
                it.sharp_level = level;
                it.overlay_blend = true;
                it.point_sample = false;
                it.scissor[0] = cover ? 0.0f : (1.0f - fw) / 2;
                it.scissor[1] = cover ? 0.0f : (1.0f - fh) / 2;
                it.scissor[2] = cover ? 1.0f : (1.0f + fw) / 2;
                it.scissor[3] = cover ? 1.0f : (1.0f + fh) / 2;
                std::memcpy(it.model, m, sizeof m);
                it.first_index = std::uint32_t(is.size());
                B.items.push_back(it);
            }
            const auto half = [](std::uint32_t v) { return (v * 64U + 127U) / 255U; };
            const auto gs = [&](std::uint32_t c) {
                std::uint32_t g = half(c & 0xFFU) | half(c >> 8 & 0xFFU) << 8 | half(c >> 16 & 0xFFU) << 16 | ((c >> 24) * 128U + 127U) / 255U << 24;
                if (colour_filter != a11y::ColourFilter::kOff) g = a11y::remap_rgba(filter_m, g);   // HUD COLOUR FILTER
                return g;
            };
            const std::uint32_t rgba = gs(q.rgba), rgba_bottom = q.rgba_bottom ? gs(q.rgba_bottom) : rgba;   // (semodern: a gradient)
            const std::uint32_t base = std::uint32_t(vs.size());
            for (int k = 0; k < 4; ++k) {
                b3gfx::Vertex v{};
                v.pos[0] = q.x[k];
                v.pos[1] = q.y[k];
                if (cover && (q.cover & 1)) v.pos[0] = q.x[k] <= 0.001f ? wl : q.x[k] >= W - 0.001f ? wr : q.x[k];
                if (cover && (q.cover & 2)) v.pos[1] = q.y[k] <= 0.001f ? wt : q.y[k] >= H - 0.001f ? wb : q.y[k];
                v.uv[0] = q.u[k];
                v.uv[1] = q.v[k];
                v.rgba = k >= 2 ? rgba_bottom : rgba;   // (corners TL, TR, BR, BL)
                vs.push_back(v);
            }
            for (std::uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) is.push_back(base + k);
            B.items.back().index_count = std::uint32_t(is.size()) - B.items.back().first_index;
        }
        if (!vs.empty()) {
            dev.update_vertex_buffer(B.vb, vs.data(), vs.size());
            dev.update_index_buffer(B.ib, is.data(), is.size());
        }
        for (auto& it : B.items) { it.vertices = B.vb; it.indices = B.ib; }
        B.built = ui;
        B.aspect = aspect;
        B.h = out_h;
        B.w = out_w;
        B.filter = hud_colour_filter;
    }
    out.insert(out.end(), B.items.begin(), B.items.end());
}

// ---- gsoff1 (§29): the 2-player split screen ----------------------------------------------------------------------

void View::split_frame(b3gfx::Device& dev, const Frame& f, const std::vector<ModelHead>& heads,
                       const std::map<std::uint64_t, std::shared_ptr<const HudTexture>>& hud_textures, bool game_cull, bool fog,
                       bool spec, int out_w, int out_h, float view_aspect, float hud_aspect,
                       std::vector<b3gfx::Device::ViewPass>& views, b3gfx::FrameParams& ofp, std::vector<b3gfx::DrawItem>& overlay) {
    orbit_away[0] = f.orbit_away[0];   // orbitcam1 (markers at the game's places, --hud-markers tick: hud_list)
    orbit_away[1] = f.orbit_away[1];
    marker_takedown[0] = f.cam.takedown;   // takedowncam
    marker_takedown[1] = f.cam2.takedown;
    views.assign(2, b3gfx::Device::ViewPass{});
    const float shown = 2.0f * hud_aspect;   // a half as displayed: the output's width over half its height
    const float saved_aspect = render_aspect;
    // splitlayout1 (splitlayout.h): the game's top / bottom takes the path below as before; another layout places the
    // views itself, projects each at its own shape and moves each player's 2D into its view
    const SplitLayout layout = split_layout_of(split_layout_setting(split_layout));   // (twoplayer: a session's own view wins, every path)
    const bool own_layout = layout != SplitLayout::kGame;
    SplitView sv[2];
    split_views(layout, hud_aspect > 0 ? hud_aspect : 4.0f / 3.0f, sv);
    float view_half_w[2] = {0, 0};
    const int solo = solo_view(layout);   // twoplayer: only this view drawn (the other's rect empty, dropped below)
    for (int k = 0; k < 2; ++k) {
        if (solo >= 0 && k != solo) { std::memset(views[std::size_t(k)].rect, 0, sizeof views[std::size_t(k)].rect); continue; }
        Frame fk = f;
        if (k == 0) {   // split2: a fading-out copy removed within player 2's radius only is not in this view
            for (Vehicle& v : fk.vehicles)
                if (v.gone < 0.0f && v.gone2 >= 0.0f) v.since = fk.fx.now;   // (fade 0: not drawn, nor its shadow or lights)
        }
        if (k == 1) {
            fk.cam = f.cam2;
            fk.tick_cam = f.tick_cam2;
            fk.takedown_fx[0] = f.takedown_fx[1];   // takedowncam: view 2's own Revenge screen effects
            if (!f.view2.track_valid) fk.env_car = 0;   // reflect-tunnel: no player 2 env inputs captured: the sky alone
            // split2 (§29.6): RenderRaceCars(1) hides player 2's own car while its camera manager says so (the look-back
            // camera); RenderShadows(1) and the corona submits are view 2's
            for (Vehicle& v : fk.vehicles) {
                v.own_hidden = v.own_hidden2;
                v.shadow.cast = v.shadow.cast2;
                v.corona.submit = v.corona.submit2;
                v.corona.sort = v.corona.sort2;
                v.listings = v.listings2;
            }
            // view 2's post passes (viewport 2's params, player 2's blur inputs; split2); captures without them: none
            if (f.view2.post.valid) {
                fk.post = f.view2.post;
                fk.blur = f.view2.blur;
            } else {
                fk.post.choice = 0;
            }
            if (f.view2.track_valid) {   // split1 (§29.5): CB3World::Render(1) draws from streamed track 1
                const View2In& t2 = f.view2;
                std::memcpy(fk.slot_unit, t2.slot_unit, sizeof fk.slot_unit);
                std::memcpy(fk.slot_kind, t2.slot_kind, sizeof fk.slot_kind);
                std::memcpy(fk.vis, t2.vis, sizeof fk.vis);
                std::memcpy(fk.backdrops, t2.backdrops, sizeof fk.backdrops);
                std::memcpy(fk.env_unit, t2.env_unit, sizeof fk.env_unit);   // reflect-tunnel: player 2's env map
                fk.env_car = t2.env_car;
                fk.current_unit = t2.current_unit;
                fk.crash.barriers = t2.barriers;
                fk.crash.barrier_group = t2.barrier_group;
                for (Vehicle& v : fk.vehicles) {
                    v.cull = v.cull2;   // and CB3TrafficSystem::Draw(1)'s choice
                    // traffic-popin's fade in / out against player 2's own 275 m radius (split2: since2 / gone2); a
                    // fading-out copy removed within player 1's radius only is not in this view
                    const bool other = v.gone >= 0.0f && v.gone2 < 0.0f;
                    v.since = other ? fk.fx.now : v.since2;
                    v.gone = other ? -1.0f : v.gone2;
                }
            }
            swap_view2();
        }
        b3gfx::Device::ViewPass& vp = views[std::size_t(k)];
        if (own_layout) {   // splitlayout1: the view's rect and its own view window (Hor+ from the layout's vertical)
            std::memcpy(vp.rect, sv[k].rect, sizeof vp.rect);
            fk.cam.half_h = split_view_half_h(layout, fk.cam.half_w, fk.cam.half_h);
            fk.cam.half_w = fk.cam.half_h * sv[k].aspect;
            view_half_w[k] = fk.cam.half_w;
            b3view::frame_params(sky, fk.cam.m.r[3], fk.cam.m.r[2], fog, spec, vp.fp);
            game_view_proj(fk.cam, sv[k].aspect, vp.fp.view_proj);
            car_frame(vp.fp);
            post_frame(fk, sv[k].aspect, vp.fp);
            render_aspect = sv[k].aspect;
            // the game's visibility results are for its own top / bottom frustum, this view's is another: the
            // renderer's own culling (a window's default)
            draw_list(dev, fk, heads, false, vp.fp.eye, vp.items);
            if (k == 1) swap_view2();
            continue;
        }
        vp.rect[0] = 0.0f;
        vp.rect[1] = 0.5f * float(k);
        vp.rect[2] = 1.0f;
        vp.rect[3] = 0.5f * float(k + 1);
        b3view::frame_params(sky, fk.cam.m.r[3], fk.cam.m.r[2], fog, spec, vp.fp);
        game_view_proj(fk.cam, view_aspect > 0 ? view_aspect : fk.cam.half_w / fk.cam.half_h, vp.fp.view_proj);
        car_frame(vp.fp);
        post_frame(fk, view_aspect > 0 ? view_aspect : shown, vp.fp);
        render_aspect = view_aspect;
        draw_list(dev, fk, heads, game_cull, vp.fp.eye, vp.items);
        if (k == 1) swap_view2();
    }
    render_aspect = saved_aspect;
    ofp = views[solo == 1 ? 1 : 0].fp;
    overlay.clear();
    // twoplayer: the other view's pass dropped once the 2D is placed (split_hud reads both rects)
    struct DropOther {
        std::vector<b3gfx::Device::ViewPass>& v;
        int solo;
        ~DropOther() { if (solo >= 0 && v.size() == 2) v.erase(v.begin() + (solo == 0 ? 1 : 0)); }
    } drop_other{views, solo};
    // splitlayout1: the 2D laid out at 4:3 over the whole output, then each draw moved into its view; an overlay of the
    // front end's panels over both views (the pause menu, the event intro: perf1's hud_overlay_panels) is one screen's,
    // laid out over the whole window as the game's layout does
    // (twoplayer: a solo layout keeps this path under the panels too -- only this player's band, the panels whole)
    const bool panels = f.hud && hud_overlay_panels(*f.hud);
    if (own_layout && (!panels || solo >= 0)) {
        hud_split_pass_ = true;
        orbit_away[0] = orbit_away[1] = 0.0f;   // §29.9: split_hud projects the markers through the drawn views: none shrunk here
        hud_carousel = f.carousel; hud_tick = f.tick;   // paint3
        hud_list(dev, f.hud, hud_textures, 4.0f / 3.0f, overlay, out_h, out_w, nullptr);
        hud_split_pass_ = false;
        if (f.hud) split_hud(hud_mods.laid_out(f.hud), f, views, view_half_w, out_w, out_h, overlay, panels);   // hudmods: the draws laid out
        return;
    }
    // the rival markers through their own view's camera of this frame, as one player's (hud4; §29.9): it is not the tick's
    // (interpolated between the game's 2-tick frames, leaning with CAMERA ROLL, turned by the orbit camera). Not under an
    // overlay in another layout: the 2D is then laid out for the top / bottom halves, which the views are not in
    HudProjection hp;
    hp.split = true;
    std::memcpy(hp.view_proj, views[0].fp.view_proj, sizeof hp.view_proj);
    std::memcpy(hp.view_proj2, views[1].fp.view_proj, sizeof hp.view_proj2);
    hp.vehicles = &f.vehicles;
    hud_carousel = f.carousel; hud_tick = f.tick;   // paint3
    hud_list(dev, f.hud, hud_textures, hud_aspect, overlay, out_h, out_w, !own_layout && f.hud && f.hud->split ? &hp : nullptr);
}

// splitlayout1: each item of a split frame's 2D (hud_list at 4:3 over the whole output: x_ndc = sx x - 1 + hx, y_ndc =
// 1 - hy - sy y, sx = 2 / width, sy = 2 / height) moved by its draw's placement (output pixels: x' = a x + b, y' = c y +
// d). The move is applied on the left of the item's own matrix, so whatever hud_list built into it is kept:
// x_clip' = alpha x_clip + beta w_clip, likewise y.
void View::split_hud(const HudFrame& hud, const Frame& f, const std::vector<b3gfx::Device::ViewPass>& views, const float half_w[2],
                     int out_w, int out_h, std::vector<b3gfx::DrawItem>& items, bool panels) const {
    if (out_w <= 0 || out_h <= 0 || hud.width <= 0 || hud.height <= 0 || views.size() < 2) return;
    // twoplayer (panels): the front end's panels' boxes -- the heading and prompt bars and the rounded dialog panels
    // [C CB3HeadingBar / prompt bar / CB3RoundedPanel2dObject::_Render, as hud_overlay_shifts]
    std::vector<std::array<float, 4>> panel_boxes;
    const auto draw_box = [](const HudDraw& d, float b[4]) {
        b[0] = b[1] = 1e30f; b[2] = b[3] = -1e30f;
        for (const HudVertex& hv : d.tri) {
            b[0] = std::min(b[0], hv.x); b[1] = std::min(b[1], hv.y);
            b[2] = std::max(b[2], hv.x); b[3] = std::max(b[3], hv.y);
        }
    };
    const auto panel_draw = [&hud](const HudDraw& d) {
        if (d.object < 0 || std::size_t(d.object) >= hud.objects.size()) return false;
        const std::uint32_t pc = hud.objects[std::size_t(d.object)].pc;
        return pc == 0x0031B130U || pc == 0x003D7B40U || pc == 0x003A2850U;
    };
    if (panels)
        for (const HudDraw& d : hud.draws)
            if (!d.tri.empty() && panel_draw(d)) { float b[4]; draw_box(d, b); panel_boxes.push_back({b[0] - 1, b[1] - 1, b[2] + 1, b[3] + 1}); }
    const float W = float(hud.width), H = float(hud.height), ow = float(out_w), oh = float(out_h);
    SplitView sv[2];
    for (int k = 0; k < 2; ++k) {
        std::memcpy(sv[k].rect, views[std::size_t(k)].rect, sizeof sv[k].rect);
        sv[k].aspect = (sv[k].rect[2] - sv[k].rect[0]) * ow / std::max(1.0f, (sv[k].rect[3] - sv[k].rect[1]) * oh);
    }
    const HudPlace place[2] = {split_hud_place(0, sv[0], out_w, out_h, hud.width, hud.height),
                               split_hud_place(1, sv[1], out_w, out_h, hud.width, hud.height)};
    const HudPlace whole = frame_hud_place(out_w, out_h, hud.width, hud.height);
    const int solo = solo_view(split_layout_of(split_layout_setting(split_layout)));
    const auto apply = [&](b3gfx::DrawItem& it, const HudAffine& m, const float clip[4]) {
        split_hud_model(m, hud.width, hud.height, out_w, out_h, it.model);
        if (!split_hud_scissor(m, hud.width, hud.height, out_w, out_h, clip, it.scissor)) it.index_count = 0;
    };
    const std::size_t n = std::min(items.size(), hud_items.size());
    for (std::size_t k = 0; k < n; ++k) {
        b3gfx::DrawItem& it = items[k];
        const int di = k < hud_item_draw.size() ? hud_item_draw[k] : -1;
        const int mi = k < hud_item_marker.size() ? hud_item_marker[k] : -1;
        if (mi >= 0 && std::size_t(mi) < hud.markers.size()) {   // a rival marker: its point through its own view's camera
            const HudMarker& mk = hud.markers[std::size_t(mi)];
            const int v = mk.view == 1 ? 1 : 0;
            if (solo >= 0 && v != solo) { it.index_count = 0; continue; }   // twoplayer: the other player's
            float w[3] = {mk.world[0], mk.world[1], mk.world[2]};
            if (mk.vehicle != 0)
                for (const Vehicle& veh : f.vehicles)
                    if (veh.id == mk.vehicle) { for (int i = 0; i < 3; ++i) w[i] = veh.main.r[3][i] + mk.offset[i]; break; }
            const float* vp = views[std::size_t(v)].fp.view_proj;
            float c[4];
            for (int i = 0; i < 4; ++i) c[i] = vp[i] * w[0] + vp[4 + i] * w[1] + vp[8 + i] * w[2] + vp[12 + i];
            if (!mk.valid || !(c[3] > std::max(1e-4f, mk.znear)) || !(half_w[v] > 0) || !(mk.k[2] > 0) || !(mk.z > 0)) {
                it.index_count = 0;
                continue;
            }
            const HudPlace& p = place[v];
            const float dw = p.dst[2] - p.dst[0], dh = p.dst[3] - p.dst[1];
            const float cx = hud_mirror ? -c[0] : c[0];   // gameopts (MIRROR MODE): the point mirrored in its view
            const float px = p.dst[0] + 0.5f * (cx / c[3] + 1.0f) * dw, py = p.dst[1] + 0.5f * (1.0f - c[1] / c[3]) * dh;
            // its size: the game's rule at this depth through this view's focal length, in output pixels per 2D unit of
            // the captured marker (the game's focal length: 0.5 sw / half_w = 0.5 sw x +0x50 2D units)
            const float focal = 0.5f * dw / half_w[v], game_focal = 0.5f * float(mk.sw > 0 ? mk.sw : hud.width) * mk.k[2];
            const float sigma = std::clamp(focal * hud_marker_size_rule(c[3]) / (game_focal * hud_marker_size_rule(mk.z)),
                                           0.25f * p.scale, 4.0f * p.scale);
            apply(it, HudAffine{sigma, px - sigma * mk.x, sigma, py - sigma * mk.y}, p.dst);
            continue;
        }
        if (di < 0 || std::size_t(di) >= hud.draws.size() || hud.draws[std::size_t(di)].tri.empty()) {
            apply(it, split_hud_affine(whole, 0.5f, 0.5f, false), whole.dst);
            continue;
        }
        const HudDraw& d = hud.draws[std::size_t(di)];
        float box[4];
        draw_box(d, box);
        if (panels) {   // twoplayer: a panel, or a draw inside one (its words, its rows): as the game lays it out
            bool in_panel = panel_draw(d);
            for (const auto& pb : panel_boxes)
                in_panel = in_panel || (box[0] >= pb[0] && box[1] >= pb[1] && box[2] <= pb[2] && box[3] <= pb[3]);
            if (in_panel) { apply(it, split_hud_affine(whole, 0.5f, 0.5f, false), whole.dst); continue; }
        }
        // its view: the band its box lies in; a draw over both bands (a menu over the race) is the frame's
        const float mid = 0.5f * H;
        const int v = box[1] < mid - 8.0f && box[3] > mid + 8.0f ? -1 : 0.5f * (box[1] + box[3]) >= mid ? 1 : 0;
        if (solo >= 0 && v >= 0 && v != solo) { it.index_count = 0; continue; }   // twoplayer: the other player's HUD
        const HudPlace& p = v < 0 ? whole : place[v];
        float ax = 0.5f, ay = 0.5f;
        split_hud_anchor(p, box, &ax, &ay);
        if (d.object >= 0 && std::size_t(d.object) < hud.objects.size()) {   // a HUD component's: its EHUDAlign point
            const int ci = hud.objects[std::size_t(d.object)].component;
            if (ci >= 0 && std::size_t(ci) < hud.components.size() && hud.components[std::size_t(ci)].align >= 0 &&
                hud.components[std::size_t(ci)].align < 8) {
                ax = hud.components[std::size_t(ci)].fx;
                ay = hud.components[std::size_t(ci)].fy;
            }
        }
        // the edge pieces the game lays against the raster's sides go to the view's sides (both: stretched over it)
        const bool at_l = box[0] <= 0.5f, at_r = box[2] >= W - 0.5f;
        if (at_l != at_r) ax = at_l ? 0.0f : 1.0f;
        apply(it, split_hud_affine(p, ax, ay, at_l && at_r), p.dst);
    }
}

// ---- menu1 (§22): front-end frames ----------------------------------------------------------------------------------

void frontend_params(b3gfx::FrameParams& fp) {
    for (float& v : fp.view_proj) v = 0;
    fp.view_proj[0] = fp.view_proj[5] = fp.view_proj[10] = fp.view_proj[15] = 1;
    fp.clear[0] = fp.clear[1] = fp.clear[2] = 0;
    fp.clear[3] = 1;
    fp.present_scale = 255.0f / 128.0f;
}

namespace {

// fe2: CB3World::RenderFrontEnd's floor reflection [C matched 0x275EF0]: before its first CB3RaceCar::Draw it negates
// the car's up row (+0x10) and position y (+0x30) and sets lighting set A; before the second it negates them back and
// sets set B (the state the capture grabs at the next poll). The parts RenderVehicle places from the car's matrices
// (wheels from main, panels from the body = tilt x main: capture.cpp's composition) move with it: X' = X inv(main) main';
// detached parts (wheel state 3, panel state >= 3: already world) stay. Set A: +0x5C 0.625 and the 8 floats +0x60.
Vehicle floor_reflection(const Vehicle& v) {
    Vehicle r = v;
    Mat34 m = v.main;
    for (int k = 0; k < 3; ++k) m.r[1][k] = -m.r[1][k];
    m.r[3][1] = -m.r[3][1];
    const Mat34 d = mul(inverse_affine(v.main), m);
    r.main = m;
    r.body = mul(v.body, d);
    for (int w = 0; w < v.nwheel && w < 6; ++w) if (v.wheel_state[w] != 3) r.wheel[w] = mul(v.wheel[w], d);
    for (int b = 0; b < v.nbit && b < 7; ++b) if (v.bit_state[b] < 3) r.bit[b] = mul(v.bit[b], d);
    static const float kSetA[9] = {0.625f, -0.4956515133f, -0.1862764955f, -0.3000000119f, 0.2937499881f, 0.1703812927f,
                                   -0.1570656002f, 0.237499997f, 0.131249994f};
    std::memcpy(r.sh, kSetA, sizeof r.sh);
    r.sh_count = 9;
    return r;
}

// The car file's shadow inputs at the offsets RenderFrontEndShadow reads from the vehicle data (+0x0D wheel count,
// +0xE80 / +0xE90 box, +0xBB0 + 0x40 k wheel records) [C 0x303750 asm]: the vehicle data is the file image (match_car
// compares its header bytes; FixUp relocates pointers only) [L].
bool file_shadow(const std::vector<std::uint8_t>& b, Vehicle::Shadow& s) {
    auto f32 = [&](std::size_t o) { float v = 0; if (o + 4 <= b.size()) std::memcpy(&v, b.data() + o, 4); return v; };
    if (b.size() < 0xEA0) return false;
    const int n = std::int8_t(b[0x0D]);
    if (n < 3 || n > 6) return false;
    s.radius = f32(0x18);
    for (int k = 0; k < 3; ++k) { s.sup[k] = f32(0xE80 + 4 * std::size_t(k)); s.inf[k] = f32(0xE90 + 4 * std::size_t(k)); }
    s.front_z = f32(0xBB0 + 0x40 * 1 + 8);
    s.rear_z = f32(0xBB0 + 0x40 * std::size_t(n - 2) + 8);
    return true;
}

}  // namespace

// selcar: the showroom's CPU half (no device: a worker's) -- its route found by the fingerprint, its files read, the
// backdrops decoded, its ENVIRO.DAT read. Started at the first front-end frame (the front end keeps its static track from
// the start, View::frontend_frame), so SELECT CAR's first frame no longer reads the disc (194 ms there with a cold disc
// cache, 33 ms warm, on a test PC)
View::ShowroomPrep View::prepare_showroom(const std::string& game, std::uint32_t size, int units) {
    ShowroomPrep p;
    p.size = size;
    p.units = units;
    p.r = find_route(game, size, units, {});
    if (p.r.empty()) return p;
    std::vector<std::uint8_t> sm;
    b3asset::read_file(p.r + "/STATIC.DAT", p.st);
    b3asset::read_file(p.r + "/STREAMED.DAT", sm);
    if (p.st.size() < 0x60) { p.why = "STATIC.DAT too short"; return p; }
    b3asset::GsMemory gs;
    b3asset::TrackOptions to;
    to.streamed = to.instances = to.props = false;   // RenderFrontEnd draws the backdrops alone (the units are not streamed)
    to.lines = true;   // lines1 (no route has line meshes outside its units today)
    p.ok = b3asset::read_track({p.st.data(), p.st.size()}, {sm.data(), sm.size()}, to, gs, p.m, &p.why);
    p.env_ok = b3view::read_route_enviro(p.r, p.enviro);
    return p;
}

View::Showroom* View::showroom(b3gfx::Device& dev, std::uint32_t size, int units) {
    if (size == 0 || units <= 0) return nullptr;
    if (room.tried && room.size == size && room.units == units) return room.route.empty() ? nullptr : &room;
    // the CPU half: the prefetch's (waited for if it is still going), else made now
    ShowroomPrep p;
    if (room_job.valid() && room_job_size == size && room_job_units == units) {
        p = room_job.get();
    } else {
        if (room_job.valid()) { b3port::settle(room_job); room_job = {}; }   // (another fingerprint's: dropped; tidy160: a deferred one not run)
        p = prepare_showroom(game, size, units);
    }
    room = Showroom{};   // a different static track (never seen: the front end keeps US/C5_V1); the old GPU ids leak until clear()
    room.tried = true;
    room.size = size;
    room.units = units;
    const std::string& r = p.r;
    if (r.empty()) { std::fprintf(stderr, "showroom: no TRACKS/*/*/STATIC.DAT with size %u and %d units\n", size, units); return nullptr; }
    std::string why = p.why;
    if (!p.ok || !b3view::build_scene(dev, std::move(p.m), true, room.hi, &why)) {
        std::fprintf(stderr, "showroom %s: %s\n", r.c_str(), why.c_str());
        return nullptr;
    }
    const std::vector<std::uint8_t>& st = p.st;
    // RenderAllBackdrops' ranges from the static data header [C asm 0x21D2E0]: 0 = [0, s8 +0x14), 1 = [s8 +0x14, s8 +0x15),
    // 2 = [s8 +0x15, s16 +0x1C)
    std::int16_t end2 = 0;
    std::memcpy(&end2, st.data() + 0x1C, 2);
    const int bound[4] = {0, std::int8_t(st[0x14]), std::int8_t(st[0x15]), end2};
    for (std::size_t i = 0; i < room.hi.model.draws.size(); ++i) {
        int k = 0;
        const std::string& pt = room.hi.model.draws[i].part;
        if (pt.rfind("backdrop+", 0) == 0 || std::sscanf(pt.c_str(), "backdrop %d", &k) != 1) continue;
        for (int g = 0; g < 3; ++g) if (k >= bound[g] && k < bound[g + 1]) room.range[g].push_back(int(i));
    }
    room.sky.prelit = true;
    if (p.env_ok) {
        room.sky.enviro = std::move(p.enviro);
        room.sky.has_enviro = true;
    }
    if (!p.env_ok || !b3view::add_enviro(dev, room.sky)) std::fprintf(stderr, "showroom %s: no ENVIRO.DAT (no sky)\n", r.c_str());
    std::string w;
    if (!b3view::load_car_globals(dev, game, room.globals, &w)) std::fprintf(stderr, "cars: %s (slots 1-4 untextured)\n", w.c_str());
    if (!frontend_globals) {   // paint3: the car thumbnails' (render_car_picture) loaded with the room, not at the first thumbnail
        std::string why2;
        if (!b3view::load_car_globals(dev, game, car_globals, &why2)) std::fprintf(stderr, "cars: %s (slots 1-4 untextured)\n", why2.c_str());
        frontend_globals = true;
    }
    if (room.sky.has_enviro) {
        b3view::set_car_environment(dev, room.sky.enviro, room.globals);
        if (std::string sw; !room.sun.load(dev, room.sky.enviro, r, game, &sw) || !sw.empty())
            std::fprintf(stderr, "showroom %s: %s\n", r.c_str(), sw.empty() ? "no sun corona" : sw.c_str());
    }
    if (!room.fx.load(dev, game, &w)) std::fprintf(stderr, "showroom: %s (no shadow)\n", w.c_str());
    room.route = r;
    std::fprintf(stderr, "showroom %s: backdrop ranges [0, %d) [%d, %d) [%d, %d): %zu / %zu / %zu draws\n", r.c_str(), bound[1], bound[1],
                 bound[2], bound[2], bound[3], room.range[0].size(), room.range[1].size(), room.range[2].size());
    return &room;
}

namespace {
// trackpolish: a night race's track showroom: the car's studio key light (its rise over the horizontal towards the camera,
// its colour level, its gain) and its SH light's scale under the night's grade
// (its key warm: the night's grade over the car is blue -- under a white key the wheels and white decals glared blue)
constexpr float kShowroomKeyLight[3] = {1.65f, 1.2f, 0.8f};
constexpr float kShowroomKeyRise = 0.9f, kShowroomKeyGain = 1.0f, kShowroomCarSh = 4.0f;
// orbitguard: the triangles kept round the car (m, horizontal), the camera's gap in front of one (m), the nearest it is
// pulled in to (m from the point it turns about)
constexpr float kOrbitGuardReach = 20.0f, kOrbitGuardGap = 0.4f, kOrbitGuardMin = 1.5f;
// orbitguard: the nearest hit of the segment a -> b on the triangles (9 floats each), as a share of it (1: none)
float occl_hit(const std::vector<float>& tri, const float a[3], const float b[3]) {
    const float d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    float best = 1.0f;
    for (std::size_t i = 0; i + 9 <= tri.size(); i += 9) {   // (Moller-Trumbore, both faces)
        const float* p0 = &tri[i];
        const float e1[3] = {tri[i + 3] - p0[0], tri[i + 4] - p0[1], tri[i + 5] - p0[2]};
        const float e2[3] = {tri[i + 6] - p0[0], tri[i + 7] - p0[1], tri[i + 8] - p0[2]};
        const float pv[3] = {d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0]};
        const float det = e1[0] * pv[0] + e1[1] * pv[1] + e1[2] * pv[2];
        if (std::fabs(det) < 1e-9f) continue;
        const float inv = 1.0f / det;
        const float tv[3] = {a[0] - p0[0], a[1] - p0[1], a[2] - p0[2]};
        const float u = (tv[0] * pv[0] + tv[1] * pv[1] + tv[2] * pv[2]) * inv;
        if (u < 0.0f || u > 1.0f) continue;
        const float qv[3] = {tv[1] * e1[2] - tv[2] * e1[1], tv[2] * e1[0] - tv[0] * e1[2], tv[0] * e1[1] - tv[1] * e1[0]};
        const float v = (d[0] * qv[0] + d[1] * qv[1] + d[2] * qv[2]) * inv;
        if (v < 0.0f || u + v > 1.0f) continue;
        const float t = (e2[0] * qv[0] + e2[1] * qv[1] + e2[2] * qv[2]) * inv;
        if (t > 0.0f && t < best) best = t;
    }
    return best;
}
// trackpolish: CB3StreamedTrack::GetIrradiance from the route's files (above its call). `x`, `y`, `z` the line's start,
// `down` its length; 1 and `sh` the blended map when a polygon is hit, 0 none, -1 the unit's data not found
int track_irradiance(const std::vector<std::uint8_t>& st, const std::vector<std::uint8_t>& sm, int unit, float x, float y, float z, float down,
                     float sh[9]) {
    auto rd32 = [](const std::vector<std::uint8_t>& b, std::size_t o) {
        return o + 4 <= b.size() ? std::uint32_t(b[o]) | std::uint32_t(b[o + 1]) << 8 | std::uint32_t(b[o + 2]) << 16 | std::uint32_t(b[o + 3]) << 24 : 0u;
    };
    auto rd16 = [](const std::vector<std::uint8_t>& b, std::size_t o) { return o + 2 <= b.size() ? std::uint16_t(b[o] | b[o + 1] << 8) : std::uint16_t(0); };
    auto rdf = [&](std::size_t o) { const std::uint32_t v = rd32(sm, o); float f; std::memcpy(&f, &v, 4); return f; };
    std::int16_t nunits = 0;
    if (st.size() < 0x5C) return -1;
    std::memcpy(&nunits, st.data() + 0x54, 2);
    if (unit < 0 || unit >= nunits) return -1;
    const std::size_t lod = rd32(st, rd32(st, 0x58) + 16u * std::size_t(unit) + 4u), lod_size = rd32(st, rd32(st, 0x58) + 16u * std::size_t(unit) + 12u);
    if (lod + 0x98 > sm.size() || lod + lod_size > sm.size()) return -1;
    const std::size_t tree = lod + rd32(sm, lod + 0x90), irr = lod + rd32(sm, lod + 0x94);
    if (tree + 0x30 > sm.size() || irr >= sm.size()) return -1;
    const std::size_t soups = tree + rd32(sm, tree + 0x24);
    const unsigned nsoups = rd16(sm, tree + 0x28);
    const bool soup16 = rd32(sm, tree + 0x2C) != 0;
    float best = -1e30f;
    std::size_t bi[3] = {0, 0, 0};
    float bu = 0, bv = 0;
    for (unsigned k = 0; k < nsoups; ++k) {
        const std::size_t soup = soups + 0x10u * k;
        if (soup + 0x10 > sm.size()) break;
        const std::size_t polys = soup + rd32(sm, soup), verts = soup + rd32(sm, soup + 4);
        unsigned psize, pcount;
        float off[3] = {0, 0, 0};
        if (soup16) {
            for (int c = 0; c < 3; ++c) off[c] = 500.0f * float(std::int8_t(sm[soup + 0xA + std::size_t(c)]));
            psize = sm[soup + 0xD];
            pcount = sm[soup + 0xE];
        } else {
            psize = sm[soup + 0xC];
            pcount = sm[soup + 0xD];
        }
        auto vtx = [&](unsigned i, float v[3]) {
            if (soup16) for (int c = 0; c < 3; ++c) v[c] = float(rd16(sm, verts + 6u * i + 2u * unsigned(c))) * (1000.0f / 65536.0f) + off[c];
            else for (int c = 0; c < 3; ++c) v[c] = rdf(verts + 12u * i + 4u * unsigned(c));
        };
        for (unsigned p = 0; p < pcount && psize >= 14; ++p) {
            const std::size_t poly = polys + std::size_t(psize) * p;
            if (poly + 14 > sm.size()) break;
            const std::uint8_t* ix = &sm[poly];
            for (int tri = 0; tri < (ix[3] != 0xFF ? 2 : 1); ++tri) {
                const int o[3] = {tri == 0 ? 0 : 2, 1, tri == 0 ? 2 : 3};   // (0,1,2), then (2,1,3) for a quad
                float a[3], b[3], c[3];
                vtx(ix[o[0]], a); vtx(ix[o[1]], b); vtx(ix[o[2]], c);
                // the vertical line's point in the triangle's plane: p = a + u (b - a) + v (c - a) in x, z
                const float e1x = b[0] - a[0], e1z = b[2] - a[2], e2x = c[0] - a[0], e2z = c[2] - a[2];
                const float den = e1x * e2z - e2x * e1z;
                if (std::fabs(den) < 1e-9f) continue;
                const float px = x - a[0], pz = z - a[2];
                const float u = (px * e2z - e2x * pz) / den, v = (e1x * pz - px * e1z) / den;
                if (u < 0 || v < 0 || u + v > 1) continue;
                const float hy = a[1] + u * (b[1] - a[1]) + v * (c[1] - a[1]);
                if (hy > y || hy < y - down || hy <= best) continue;   // (the nearest below the start: the highest)
                best = hy;
                for (int q = 0; q < 3; ++q) bi[q] = rd16(sm, poly + 6u + 2u * unsigned(o[q]));
                bu = u;
                bv = v;
            }
        }
    }
    if (best < -1e29f) return 0;
    // CGtIrradianceMapCompressed::Decompress: band 0 x2, band 1 x0.75, band 2 x0.5, all x1.6 / 128
    float m[3][9];
    for (int q = 0; q < 3; ++q) {
        const std::size_t at = irr + 9u * bi[q];
        if (at + 9 > sm.size()) return 0;
        for (int k = 0; k < 9; ++k)
            m[q][k] = 1.6f * (k == 0 ? 2.0f : k < 4 ? 0.75f : 0.5f) * float(std::int8_t(sm[at + std::size_t(k)])) / 128.0f;
    }
    for (int k = 0; k < 9; ++k) sh[k] = m[0][k] + bu * (m[1][k] - m[0][k]) + bv * (m[2][k] - m[0][k]);
    return 1;
}

// trackroom (b): the route's sky and sun as the car's 9 SH terms (order L00, L1-1, L10, L11, L2-2, L2-1, L20, L21, L22;
// b3view::car_sh_matrix), a first cut until the game's GetIrradiance lookup is ported: the upper hemisphere the fog colour
// (the horizon's), the ground below it darker, the sun ENVIRO's sun colour from its direction; integrated numerically. The
// basis takes the world's axes as they are (the game's: a race car's L1-1, the y term, is its largest directional term in
// the open), and the result is scaled to `level` for L00 (the overall light of a car in the open by day; a race car at
// Silver Lake's start has about 0.43)
void track_sky_sh(const b3asset::Enviro& e, float level, float out[9]) {
    for (int k = 0; k < 9; ++k) out[k] = 0;
    const float* fog = e.block[0].fog_colour;
    const float sky = (fog[0] + fog[1] + fog[2]) / 3.0f;
    constexpr int kTheta = 48, kPhi = 96;
    const float dth = 3.14159265f / kTheta, dph = 6.2831853f / kPhi;
    auto add = [&](float x, float y, float z, float L, float w) {
        const float sx = x, sy = y, sz = z;
        const float b[9] = {0.282095f, 0.488603f * sy, 0.488603f * sz, 0.488603f * sx, 1.092548f * sx * sy, 1.092548f * sy * sz,
                            0.315392f * (3 * sz * sz - 1), 1.092548f * sx * sz, 0.546274f * (sx * sx - sy * sy)};
        for (int k = 0; k < 9; ++k) out[k] += b[k] * L * w;
    };
    for (int i = 0; i < kTheta; ++i) {
        const float th = (float(i) + 0.5f) * dth;
        for (int j = 0; j < kPhi; ++j) {
            const float ph = (float(j) + 0.5f) * dph;
            const float x = std::sin(th) * std::cos(ph), y = std::cos(th), z = std::sin(th) * std::sin(ph);
            add(x, y, z, y >= 0 ? sky : sky * 0.15f, std::sin(th) * dth * dph);
        }
    }
    const float sun = (e.sun_colour[0] + e.sun_colour[1] + e.sun_colour[2]) / 3.0f;
    add(e.to_sun[0], e.to_sun[1], e.to_sun[2], sun, 1.2f);   // (a small bright disc: its solid angle times its radiance)
    const float k0 = out[0] > 1e-6f ? level / out[0] : 0.0f;
    for (int k = 0; k < 9; ++k) out[k] *= k0;
}
}  // namespace

// trackroom: the CPU half of a track showroom, on a worker (no device): the route's folder and its ENVIRO.DAT, and for (b)
// the start spot, the decoded units around it and the car's light. The render thread makes the GPU half (track_showroom)
// when it is done, so SELECT CAR's frames never wait for the files.
std::string View::find_route_dir(const std::string& route, const std::string& game) {
    const std::size_t slash = route.find('/');
    if (slash == std::string::npos) return {};
    const auto same = [](std::string a, std::string b) {
        for (char& c : a) c = char(std::toupper(static_cast<unsigned char>(c)));
        for (char& c : b) c = char(std::toupper(static_cast<unsigned char>(c)));
        return a == b;
    };
    std::string dir;
    for (const auto& area : b3asset::disc::list_dir(fs::path(game) / "TRACKS")) {
        if (!area.dir || !same(area.path.filename().string(), route.substr(0, slash))) continue;
        for (const auto& r : b3asset::disc::list_dir(area.path))
            if (r.dir && same(r.path.filename().string(), route.substr(slash + 1))) dir = r.path.string();
    }
    return dir;
}

View::TrackRoomPrep View::prepare_track_room(const std::string& route, std::uint64_t stage, const std::string& game, bool hd) {
    TrackRoomPrep out;
    out.route = route;
    out.stage = stage;
    out.hd = hd;
    std::optional<b3asset::HdNoHookScope> no_hd;   // trackpolish: the plain job's decodes without the HD pack
    if (!hd) no_hd.emplace();
    const auto t0 = std::chrono::steady_clock::now();
    if (route.find('/') == std::string::npos) return out;
    out.dir = find_route_dir(route, game);
    if (out.dir.empty()) { out.log = "track showroom: no TRACKS/" + route; return out; }
    const std::string& dir = out.dir;
    if (!b3view::read_route_enviro(dir, out.enviro)) { out.log = "track showroom " + dir + ": no ENVIRO.DAT (the garage stays)"; return out; }
    out.ok = true;
    track_sky_sh(out.enviro, 0.43f, out.sh);
    char line[512];
    // (b) the car on the road at the race's start spot, the route's units around it. Anything missing keeps (a)
    [&] {
        std::vector<std::uint8_t> st, sm, gd;
        b3asset::read_file(dir + "/STATIC.DAT", st);
        b3asset::read_file(dir + "/STREAMED.DAT", sm);
        b3asset::read_file(dir + "/GAMEDATA.BGD", gd);
        std::vector<b3asset::GameStage> stages;
        std::string why;
        const b3asset::GameStage* g = nullptr;
        if (b3asset::read_game_data({gd.data(), gd.size()}, stages, &why)) {
            for (const b3asset::GameStage& s : stages)
                if (s.id == stage && !s.starts.empty()) g = &s;
            for (const b3asset::GameStage& s : stages)   // (another mode's stage: the route's first with a start)
                if (!g && !s.starts.empty()) g = &s;
        }
        if (!g || st.size() < 0x60) {
            std::snprintf(line, sizeof line, "track showroom %s: no start spot for stage %016llx (%s)", dir.c_str(), static_cast<unsigned long long>(stage),
                          why.empty() ? "not in GAMEDATA.BGD" : why.c_str());
            out.log = line;
            return;
        }
        auto dot = [](const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
        auto rd32 = [](const std::vector<std::uint8_t>& b, std::size_t o) {
            return o + 4 <= b.size() ? std::uint32_t(b[o]) | std::uint32_t(b[o + 1]) << 8 | std::uint32_t(b[o + 2]) << 16 | std::uint32_t(b[o + 3]) << 24 : 0u;
        };
        auto rdf = [&](const std::vector<std::uint8_t>& b, std::size_t o) { const std::uint32_t v = rd32(b, o); float fv; std::memcpy(&fv, &v, 4); return fv; };
        const std::array<float, 3>& pos = g->starts[0];
        // the units' quads (docs/track-format.md §2: the unit table at STATIC +0x58, count +0x54; a high block's +0x10..+0x4F,
        // four corners round the unit): the unit whose quad holds the spot, else the nearest quad centre
        std::int16_t nunits = 0;
        std::memcpy(&nunits, st.data() + 0x54, 2);
        const std::size_t table = rd32(st, 0x58);
        std::vector<std::array<float, 3>> centre(std::size_t(std::max<std::int16_t>(nunits, 0)), std::array<float, 3>{1e30f, 0, 1e30f});
        int cur = -1;
        for (int k = 0; k < nunits; ++k) {
            const std::size_t hb = rd32(st, table + 16u * std::size_t(k));
            if (hb + 0x70 > sm.size()) continue;
            float qx[4], qz[4], qy = rdf(sm, hb + 0x14);
            for (int c = 0; c < 4; ++c) { qx[c] = rdf(sm, hb + 0x10 + 16u * unsigned(c)); qz[c] = rdf(sm, hb + 0x18 + 16u * unsigned(c)); }
            centre[std::size_t(k)] = {0.25f * (qx[0] + qx[1] + qx[2] + qx[3]), qy, 0.25f * (qz[0] + qz[1] + qz[2] + qz[3])};
            bool in = false;
            for (int i = 0, j = 3; i < 4; j = i++)
                if ((qz[i] > pos[2]) != (qz[j] > pos[2]) && pos[0] < (qx[j] - qx[i]) * (pos[2] - qz[i]) / (qz[j] - qz[i]) + qx[i]) in = !in;
            if (in && cur < 0) cur = k;
        }
        const bool by_quad = cur >= 0;
        if (cur < 0) {
            float best = 1e30f;
            for (std::size_t i = 0; i < centre.size(); ++i) {
                const float d[3] = {centre[i][0] - pos[0], 0, centre[i][2] - pos[2]};
                if (dot(d, d) < best) { best = dot(d, d); cur = int(i); }
            }
        }
        if (cur < 0) { out.log = "track showroom " + dir + ": no unit under the start spot"; return; }
        // the spot's frame: its stored axes when they are one (unit, at right angles), else upright along the units' way
        const std::array<float, 9>& ax = g->start_axes[0];
        bool frame = true;
        for (int r = 0; r < 3; ++r) frame = frame && std::fabs(dot(&ax[3 * r], &ax[3 * r]) - 1.0f) < 0.02f;
        frame = frame && std::fabs(dot(&ax[0], &ax[3])) < 0.02f && std::fabs(dot(&ax[0], &ax[6])) < 0.02f && std::fabs(dot(&ax[3], &ax[6])) < 0.02f;
        Mat34& S = out.spot;
        if (frame) {
            for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) S.r[r][c] = ax[3 * r + c];
        } else {
            const std::size_t a = std::size_t(cur) + 1 < centre.size() ? std::size_t(cur) : std::size_t(cur) - 1;
            float fwd[3] = {centre[a + 1][0] - centre[a][0], 0, centre[a + 1][2] - centre[a][2]};
            const float n = std::sqrt(dot(fwd, fwd));
            if (n > 1e-6f) for (float& v : fwd) v /= n;
            else { fwd[0] = 0; fwd[2] = 1; }
            S.r[1][0] = 0; S.r[1][1] = 1; S.r[1][2] = 0;
            for (int k = 0; k < 3; ++k) S.r[2][k] = fwd[k];
            S.r[0][0] = fwd[2]; S.r[0][1] = 0; S.r[0][2] = -fwd[0];   // X = Y x Z
        }
        // the car between the grid's columns (the start spots' spread along the spot's X: spot 0 is the pole, at one side of
        // the road; the garage camera stands about 5 m to the car's side, so at the road's middle it stays on it)
        float lo = 0, hi_x = 0;
        for (const auto& p2 : g->starts) {
            const float d[3] = {p2[0] - pos[0], p2[1] - pos[1], p2[2] - pos[2]};
            lo = std::min(lo, dot(d, S.r[0]));
            hi_x = std::max(hi_x, dot(d, S.r[0]));
        }
        const float mid = 0.5f * (lo + hi_x);
        for (int k = 0; k < 3; ++k) S.r[3][k] = pos[k] + mid * S.r[0][k];
        // what the race draws with the car there: the high units within 4 of it (decoded alone: the window), the backdrops
        // and water its high block lists (+0x64 s8[8] into STATIC +0x24; +0x6E / +0x6F into +0x2C / +0x30), the props
        std::set<std::string> listed;
        {
            const std::size_t hb = rd32(st, table + 16u * std::size_t(cur));
            if (hb + 0x70 <= sm.size()) {
                for (int i = 0; i < 8; ++i)
                    if (const std::int8_t bd = std::int8_t(sm[hb + 0x64 + std::size_t(i)]); bd >= 0) listed.insert("backdrop " + std::to_string(bd));
                if (const std::int8_t wa = std::int8_t(sm[hb + 0x6E]); wa >= 0) listed.insert("water " + std::to_string(wa));
                if (const std::int8_t wb = std::int8_t(sm[hb + 0x6F]); wb >= 0) listed.insert("water+30 " + std::to_string(wb));
            }
        }
        b3asset::GsMemory gs;
        b3asset::TrackOptions to;
        to.first_unit = std::max(0, cur - 4);
        to.unit_count = std::min(9, int(nunits) - to.first_unit);
        if (!b3asset::read_track({st.data(), st.size()}, {sm.data(), sm.size()}, to, gs, out.model, &why)) {
            out.log = "track showroom " + dir + ": " + why;
            return;
        }
        for (std::size_t i = 0; i < out.model.draws.size(); ++i) {
            const std::string& part = out.model.draws[i].part;
            if ((part.rfind("backdrop", 0) == 0 || part.rfind("water", 0) == 0) && !listed.count(part.substr(0, part.find('#')))) continue;
            out.keep.push_back(int(i));
        }
        // the car on the road itself: the road under its four wheels (the highest unit triangle over each, from 3 m below the
        // start spot to 2 m above it: the units' meshes are in world space). The spot's frame leans as the road does at the
        // grid's side, often not as it does in the middle (a cambered road: 5 degrees on US/C2_V2), so the frame is turned to
        // the road's plane there, and the garage car, on its floor at y 0, then rests on its wheels. Where a wheel has no road
        // under it or stands on something else (a kerb, a barrier), the frame stays and only the height is the road's; with
        // no road under the middle either, the spot's own height.
        {
            const auto& m = out.model;
            auto road = [&](float x, float z) {
                float ground = -1e30f;
                for (const b3asset::DrawRange& d : m.draws) {
                    if (d.transform >= 0 || d.part.rfind("unit ", 0) != 0) continue;
                    for (std::uint32_t t = d.first_index; t + 2 < d.first_index + d.index_count; t += 3) {
                        const float* a = m.vertices[m.indices[t]].pos;
                        const float* b = m.vertices[m.indices[t + 1]].pos;
                        const float* c = m.vertices[m.indices[t + 2]].pos;
                        const float den = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2]);
                        if (std::fabs(den) < 1e-9f) continue;
                        const float u = ((b[2] - c[2]) * (x - c[0]) + (c[0] - b[0]) * (z - c[2])) / den;
                        const float v = ((c[2] - a[2]) * (x - c[0]) + (a[0] - c[0]) * (z - c[2])) / den;
                        if (u < 0 || v < 0 || u + v > 1) continue;
                        const float y = u * a[1] + v * b[1] + (1 - u - v) * c[1];
                        if (y > pos[1] - 3.0f && y < pos[1] + 2.0f && y > ground) ground = y;
                    }
                }
                return ground;
            };
            const float centre_y = road(S.r[3][0], S.r[3][2]);
            constexpr float kHalfTrack = 0.8f, kHalfBase = 1.3f;   // (a car's wheels, about)
            constexpr float kMaxTwist = 0.15f, kMinCos = 0.9f;     // (more: a wheel on a kerb; 25 degrees)
            float w[4][3];
            bool on = true;
            for (int i = 0; i < 4; ++i) {
                const float px = i & 1 ? kHalfTrack : -kHalfTrack, pz = i & 2 ? kHalfBase : -kHalfBase;
                for (int k = 0; k < 3; ++k) w[i][k] = S.r[3][k] + px * S.r[0][k] + pz * S.r[2][k];
                w[i][1] = road(w[i][0], w[i][2]);
                on = on && w[i][1] > -1e29f;
            }
            if (on) {
                const float twist = (w[0][1] + w[3][1]) - (w[1][1] + w[2][1]);
                // the wheels' plane: up = (rear right to front left) x (rear left to front right), forward the spot's in it
                float e[3], f[3], up[3], fwd[3], mean = 0;
                for (int k = 0; k < 3; ++k) { e[k] = w[2][k] - w[1][k]; f[k] = w[3][k] - w[0][k]; }
                up[0] = e[1] * f[2] - e[2] * f[1]; up[1] = e[2] * f[0] - e[0] * f[2]; up[2] = e[0] * f[1] - e[1] * f[0];
                const float n = std::sqrt(dot(up, up)) * (up[1] < 0 ? -1.0f : 1.0f);
                for (float& v : up) v /= n;
                for (const auto& q : w) mean += 0.25f * q[1];
                const float lean = dot(up, S.r[1]);
                if (std::fabs(twist) < kMaxTwist && lean > kMinCos) {
                    const float along = dot(S.r[2], up);
                    for (int k = 0; k < 3; ++k) fwd[k] = S.r[2][k] - along * up[k];
                    const float l = std::sqrt(dot(fwd, fwd));
                    for (float& v : fwd) v /= l;
                    out.lean = std::acos(std::min(1.0f, lean)) * 57.29578f;
                    for (int k = 0; k < 3; ++k) { S.r[1][k] = up[k]; S.r[2][k] = fwd[k]; }
                    S.r[0][0] = up[1] * fwd[2] - up[2] * fwd[1];   // X = Y x Z
                    S.r[0][1] = up[2] * fwd[0] - up[0] * fwd[2];
                    S.r[0][2] = up[0] * fwd[1] - up[1] * fwd[0];
                    out.ground = mean - S.r[3][1];
                    S.r[3][1] = mean;
                    out.crown = std::clamp(centre_y - mean, 0.0f, 0.05f);   // (the road's middle over the wheels' plane: the shadow clears it)
                } else {
                    on = false;
                }
            }
            if (!on && centre_y > -1e29f) {
                out.ground = centre_y - S.r[3][1];
                S.r[3][1] = centre_y;
            }
        }
        // trackpolish: the car's light as the race gives it there -- CB3StreamedTrack::GetIrradiance (0x301340; called by
        // ComputeVehicleRenderData 0x3012D0 with the car's unit and position, 20 m down): a line straight down through the
        // unit's collision polygons (its LOD block's CGtCollisionKDTree, +0x90), the nearest hit's triangle, its three vertex
        // irradiance maps (the polygon's u16 indices at +6 into the block's CGtIrradianceMapCompressed array, +0x94: 9 s8 each)
        // blended by the hit's barycentric u, v. Every polygon is tried (the tree's nodes only speed it up)
        {   // orbitguard: the units' triangles within kOrbitGuardReach of the car (its camera circles it: SELECT CAR's own
            // turn and GARAGE CAMERA's; kept on the car's side of them, frontend_frame)
            const float cx = S.r[3][0], cz = S.r[3][2];
            const auto& m = out.model;
            for (const b3asset::DrawRange& d : m.draws) {
                if (d.transform >= 0 || d.part.rfind("unit ", 0) != 0) continue;
                for (std::uint32_t t = d.first_index; t + 2 < d.first_index + d.index_count && t + 2 < m.indices.size(); t += 3) {
                    const float* v[3] = {m.vertices[m.indices[t]].pos, m.vertices[m.indices[t + 1]].pos, m.vertices[m.indices[t + 2]].pos};
                    bool near = false;
                    for (const float* q : v) near = near || (q[0] - cx) * (q[0] - cx) + (q[2] - cz) * (q[2] - cz) < kOrbitGuardReach * kOrbitGuardReach;
                    if (!near) continue;
                    for (const float* q : v) out.occl.insert(out.occl.end(), q, q + 3);
                }
            }
        }
        if (const int got = track_irradiance(st, sm, cur, S.r[3][0], S.r[3][1] + 1.0f, S.r[3][2], 20.0f, out.sh); got > 0) out.game_light = true;
        out.placed = true;
        std::snprintf(line, sizeof line, "track showroom %s: the car at stage %016llx's start spot (%.1f, %.1f, %.1f; %s; on the road %+.3f m, turned %.1f degrees to it), unit "
                      "%d (%s) and 4 either side, %zu backdrop / water objects; %zu of %zu draws; the car's light %s; %zu triangles round it",
                      dir.c_str(), static_cast<unsigned long long>(g->id), double(pos[0]), double(pos[1]), double(pos[2]),
                      frame ? "its stored axes" : "the units' way", double(out.ground), double(out.lean), cur, by_quad ? "its quad" : "the nearest quad", listed.size(),
                      out.keep.size(), out.model.draws.size(), out.game_light ? "the route's own (GetIrradiance)" : "from the sky (no collision polygon under it)",
                      out.occl.size() / 9);
        out.log = line;
    }();
    out.ms = double(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count()) / 1000.0;
    return out;
}

View::Showroom* View::track_showroom(b3gfx::Device& dev, const std::string& route, std::uint64_t stage, const Showroom& garage, float now,
                                     float& dark) {   // trackroom
    dark = 0;
    if (route.empty()) { track_ready.reset(); return nullptr; }
    if (track_room_for == route && track_room_stage == stage && track_room.size == garage.size && track_room.units == garage.units) {
        track_room_jobs(dev);   // trackpolish: the HD textures when their job is done
        return track_room.route.empty() ? nullptr : &track_room;
    }
    // the CPU half on a worker; the garage stays until it is done (one job at a time: another route waits for it)
    if (!track_job.valid() && !track_ready) {
        if (track_job_route == route && track_job_stage == stage && track_job_done) {
            // (done before and failed: stays the garage until the route changes)
        } else {
            track_job_route = route;
            track_job_stage = stage;
            track_job_done = false;
            const bool pack = b3asset::hd_textures() != nullptr;
            track_job = b3port::async_or_deferred([route, stage, g = game, pack] { return prepare_track_room(route, stage, g, !pack); });   // (tidy160)
            if (pack && !track_hd_job.valid())
                track_hd_job = b3port::async_or_deferred([route, stage, g = game] { return prepare_track_room(route, stage, g, true); });
        }
        return nullptr;
    }
    if (!track_ready) {
        // (the HD job's result first when it is done: a second visit's, from the pack's cache, can beat the plain one)
        const bool hd_done = track_hd_job.valid() && track_hd_job.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
        if (!hd_done && !b3port::future_done(track_job)) return nullptr;   // (tidy160: a deferred one runs here)
        TrackRoomPrep p = hd_done ? track_hd_job.get() : track_job.get();
        track_job_done = true;
        if (p.route != route || p.stage != stage) return nullptr;   // (a job for a route left since: the next frame starts this one's)
        if (!p.log.empty()) std::fprintf(stderr, "%s\n", p.log.c_str());
        if (!p.ok) return nullptr;
        track_ready = std::move(p);
        track_dark_from = now;
    }
    // the garage fades to black first (kTrackRoomFadeOut of the game's time), so the GPU half's long frame is a black one
    constexpr float kTrackRoomFadeOut = 0.25f;
    if (now < track_dark_from) track_dark_from = now;
    dark = std::clamp((now - track_dark_from) / kTrackRoomFadeOut, 0.0f, 1.0f);
    if (dark < 1.0f) return nullptr;
    dark = 0;
    TrackRoomPrep p = std::move(*track_ready);
    track_ready.reset();
    if (p.route != route || p.stage != stage) return nullptr;
    // the GPU half (this thread): the sky, the car's environment and sun from the route's ENVIRO.DAT; (b) its units
    const auto t0 = std::chrono::steady_clock::now();
    if (track_room.tried) {   // readfix (N22): the last track's room given back -- its own sky, scene, sun and environment
        // ids, never one the garage, the car globals or a loaded car names (freed once the GPU is done with them)
        GpuIds mine;
        for (const b3view::Scene* sc : {&track_room.hi, &track_room.sky}) {
            mine.add_items(sc->items);
            mine.add_items({sc->cloud_free});   // (the sky's free-camera cloud layer: an item of its own, beside `items`)
            mine.add_textures(sc->textures);
        }
        for (const b3gfx::TextureId t : track_room.globals.slot) mine.add_texture(t);
        mine.add_texture(track_room.globals.env_sky);
        mine.add_texture(track_room.sun.texture);
        mine.add_texture(track_room.env);   // (the car's environment map baked in the room: bake_room_env)
        std::vector<GpuIds> other_ids(1);
        for (const b3view::Scene* sc : std::initializer_list<const b3view::Scene*>{&garage.hi, &garage.sky, &room.hi, &room.sky}) {
            other_ids[0].add_items(sc->items);
            other_ids[0].add_items({sc->cloud_free});
            other_ids[0].add_textures(sc->textures);
        }
        other_ids[0].add_texture(garage.env);
        other_ids[0].add_texture(room.env);
        for (const b3view::CarGlobals* g : std::initializer_list<const b3view::CarGlobals*>{&car_globals, &garage.globals, &room.globals}) {
            for (const b3gfx::TextureId t : g->slot) other_ids[0].add_texture(t);
            other_ids[0].add_texture(g->env_sky);
        }
        other_ids[0].add_texture(garage.sun.texture);
        other_ids[0].add_texture(room.sun.texture);
        for (const auto& [key, cm] : car_models)
            if (cm) {
                other_ids.emplace_back();
                other_ids.back().add_items(cm->scene.items);
                other_ids.back().add_textures(cm->scene.textures);
            }
        std::vector<const GpuIds*> others;
        for (const GpuIds& o : other_ids) others.push_back(&o);
        std::size_t shared = 0;
        const GpuIds rel = releasable_ids(mine, others, &shared);
        for (const b3gfx::BufferId id : rel.buffers) dev.release_buffer(id);
        for (const b3gfx::TextureId id : rel.textures) dev.release_texture(id);
        std::fprintf(stderr, "track showroom %s: the last room given back (%zu buffers, %zu textures; %zu shared, kept); %s\n", track_room.route.c_str(),
                     rel.buffers.size(), rel.textures.size(), shared, dev.resource_stats().c_str());
    }
    track_room = Showroom{};
    track_room_dir = p.dir;    // seamless (LiveScene's prefetch of the race's route)
    track_room_for = route;
    track_room_stage = stage;
    track_room.size = garage.size;
    track_room.units = garage.units;
    track_room.tried = true;
    track_room.sky.prelit = true;
    track_room.sky.enviro = std::move(p.enviro);
    track_room.sky.has_enviro = true;
    auto lap = [t = std::chrono::steady_clock::now()]() mutable {
        const auto n = std::chrono::steady_clock::now();
        const double ms = double(std::chrono::duration_cast<std::chrono::microseconds>(n - t).count()) / 1000.0;
        t = n;
        return ms;
    };
    double part[4] = {};
    if (!b3view::add_enviro(dev, track_room.sky)) {
        std::fprintf(stderr, "track showroom %s: its sky did not build (the garage stays)\n", p.dir.c_str());
        return nullptr;
    }
    part[0] = lap();
    track_room.globals = garage.globals;   // (the garage's car textures, slots 1-4; the environment's colours the route's)
    b3view::set_car_environment(dev, track_room.sky.enviro, track_room.globals);
    if (std::string sw; !track_room.sun.load(dev, track_room.sky.enviro, p.dir, game, &sw) || !sw.empty())
        std::fprintf(stderr, "track showroom %s: %s\n", p.dir.c_str(), sw.empty() ? "no sun corona" : sw.c_str());
    std::memcpy(track_room.sh, p.sh, sizeof track_room.sh);
    part[1] = lap();
    std::string why;
    if (p.placed && b3view::build_scene(dev, std::move(p.model), true, track_room.hi, &why)) {
        for (int k : p.keep) track_room.range[0].push_back(k + int(track_room.hi.item_base));
        track_room.spot = p.spot;
        track_room.crown = p.crown;
        track_room.occl = std::move(p.occl);   // orbitguard
        track_room.placed = true;
    } else {
        if (p.placed) std::fprintf(stderr, "track showroom %s: %s (its sky only)\n", p.dir.c_str(), why.c_str());
        track_room.hi = garage.hi;   // (a): the garage's floor and what lies past its room (shared)
        track_room.range[1] = garage.range[1];
        track_room.range[2] = garage.range[2];
    }
    part[2] = lap();
    track_room.route = p.dir;
    track_room.fade_from = -1.0f;   // (set by the first frame that shows it)
    track_room_hd = p.hd;
    track_hd_model.reset();   // hdswap: an earlier room's swap under way
    track_hd_tex.clear();
    std::fprintf(stderr, "track showroom: this thread's half: sky %.1f ms, the car's environment and sun %.1f ms, the route's scene %.1f ms (%zu textures)\n",
                 part[0], part[1], part[2], track_room.hi.model.textures.size());
    const double gpu_ms = double(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count()) / 1000.0;
    std::fprintf(stderr, "track showroom %s: %s (worker %.0f ms, this thread %.0f ms); the car's light %s: SH", p.dir.c_str(),
                 track_room.placed ? "the car on the route" : "the car page under its sky", p.ms, gpu_ms,
                 p.game_light ? "the route's own" : "from the sky");
    for (float v : track_room.sh) std::fprintf(stderr, " %.3f", double(v));
    std::fprintf(stderr, "; %s\n", dev.resource_stats().c_str());   // (readfix N22: the GPU's count, room to room)
    return &track_room;
}

// tidy160: a job that is only being dropped -- finished: taken and dropped (true); deferred (a refused launch): dropped
// without running it; still running: left alone
namespace {
template <class T>
bool drop_finished(std::future<T>& j) {
    if (!j.valid()) return false;
    const std::future_status st = j.wait_for(std::chrono::seconds(0));
    if (st == std::future_status::deferred) { j = {}; return false; }
    if (st != std::future_status::ready) return false;
    (void)j.get();
    return true;
}
}  // namespace

void View::drop_room_jobs() {
    bool dropped = false;
    if (drop_finished(track_job)) dropped = true;
    if (drop_finished(track_hd_job)) dropped = true;
#if defined(__GLIBC__)
    if (dropped) malloc_trim(0);   // (made in the worker's arena: glibc keeps it otherwise)
#endif
    (void)dropped;
}

// trackpolish: the room's other job once it is done -- the HD one's model swapped in for the plain one's (the same units and
// draws, the pack's textures), or the plain one's dropped when the HD one came first. A job still running is left alone
// (std::async's future would wait for it here)
void View::track_room_jobs(b3gfx::Device& dev) {
    (void)drop_finished(track_job);   // (tidy160: a deferred one is not run just to be dropped)
    if (!track_hd_model && track_hd_job.valid() && b3port::future_done(track_hd_job)) {
        TrackRoomPrep p = track_hd_job.get();
        // (the same draws and textures as the plain model's: only the pixels differ; else not taken)
        const b3asset::Model& was = track_room.hi.model;
        bool same = p.ok && p.placed && track_room.placed && p.route == track_room_for && p.stage == track_room_stage && !track_room_hd &&
                    p.model.draws.size() == was.draws.size() && p.model.textures.size() == was.textures.size() &&
                    track_room.hi.items.size() == was.draws.size();
        for (std::size_t i = 0; same && i < was.textures.size(); ++i) same = p.model.textures[i].name == was.textures[i].name;
        for (std::size_t i = 0; same && i < was.draws.size(); ++i) same = p.model.draws[i].texture == was.draws[i].texture;
        if (!same) {
            if (!track_room_hd && p.ok) std::fprintf(stderr, "track showroom %s: the HD textures not taken (its model differs)\n", p.dir.c_str());
            return;
        }
        track_hd_model = std::move(p.model);
        track_hd_tex.clear();
        track_hd_dir = p.dir;
        track_hd_job_ms = p.ms;
        track_hd_upload_ms = 0;
        track_hd_frames = 0;
    }
    if (!track_hd_model) return;
    // hdswap: the textures a few a frame, within kHdSwapBudgetMs (at least one a frame)
    constexpr double kHdSwapBudgetMs = 4.0;
    const auto t0 = std::chrono::steady_clock::now();
    auto& tx = track_hd_model->textures;
    while (track_hd_tex.size() < tx.size()) {
        auto& t = tx[track_hd_tex.size()];
        track_hd_tex.push_back(b3view::upload_texture(dev, t.levels, t.original));
        std::vector<b3asset::Image>().swap(t.levels);   // (on the GPU now)
        if (double(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count()) / 1000.0 >= kHdSwapBudgetMs) break;
    }
    track_hd_upload_ms += double(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count()) / 1000.0;
    ++track_hd_frames;
    if (track_hd_tex.size() < tx.size()) return;
    // all up: the room's items take them (the plain textures leak until clear(), as a route's own)
    for (std::size_t i = 0; i < track_room.hi.items.size(); ++i) {
        const int k = track_hd_model->draws[i].texture;
        if (k >= 0 && std::size_t(k) < track_hd_tex.size()) track_room.hi.items[i].texture = track_hd_tex[std::size_t(k)];
    }
    track_room.hi.textures = track_hd_tex;
    track_room.env_centre[0] = 1e30f;   // (the env map baked again with them)
    track_room_hd = true;
    std::fprintf(stderr, "track showroom %s: its HD textures in (their worker %.0f ms; %zu textures uploaded over %d frames, %.0f ms in all)\n",
                 track_hd_dir.c_str(), track_hd_job_ms, track_hd_tex.size(), track_hd_frames, track_hd_upload_ms);
    track_hd_model.reset();
    track_hd_tex.clear();
}

void View::bake_room_env(b3gfx::Device& dev, Showroom& sr, const float centre[3]) {
    float dd = 0;
    for (int k = 0; k < 3; ++k) dd = std::max(dd, std::fabs(centre[k] - sr.env_centre[k]));
    if (dd < 0.01f && sr.env != b3gfx::kNone) return;
    std::memcpy(sr.env_centre, centre, sizeof sr.env_centre);
    // what RenderFrontEnd draws into its env-map cameras [C matched 0x275EF0]: RenderSkyToEnvironmentMap (the sky's
    // env components, here the main sky's draws [G]), RenderAllBackdrops ranges 0, 1, 2; no full-screen specular
    std::vector<b3gfx::DrawItem> items(sr.sky.items.begin(), sr.sky.items.end());
    for (int g = 0; g < 3; ++g) for (int k : sr.range[g]) items.push_back(sr.hi.items[std::size_t(k)]);
    constexpr int kFace = 128, kW = 256, kH = 128;
    const float dirs[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    const float ups[6][3] = {{0, 1, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 1}, {0, 1, 0}, {0, 1, 0}};
    float vp[6][16];
    std::vector<std::uint8_t> face[6];
    for (int f = 0; f < 6; ++f) {
        b3gfx::FrameParams fp;
        b3view::frame_params(sr.sky, centre, dirs[f], true, false, fp);
        fp.present_scale = 1.0f;   // read back in frame units, the GS env map's range (the lights up to 255)
        float v[16], p[16];
        b3gfx::mat4_look(centre, dirs[f], ups[f], v);
        // a little wider than 90 degrees so every direction lands inside some face with a texel to spare
        b3gfx::mat4_perspective_reverse_z(2.0f * std::atan(1.02f), 1.0f, 0.05f, p);
        b3gfx::mat4_mul(p, v, vp[f]);
        std::memcpy(fp.view_proj, vp[f], sizeof fp.view_proj);
        if (!dev.draw_offscreen(kFace, kFace, fp, items, face[f])) { std::fprintf(stderr, "showroom env: offscreen draw failed\n"); return; }
    }
    // the dome mapping's inverse (car.frag env_sky): u = azimuth turns, v above the horizon 0.765625 - 0.75 h, below
    // 0.765625 + 0.25 h, h = 2e - e^2, |d.y| / |d.xz| = h / (1 - e^2)
    std::vector<std::uint8_t> img(std::size_t(kW) * kH * 4, 255);
    for (int y = 0; y < kH; ++y) {
        const float v = (float(y) + 0.5f) / float(kH);
        const bool up = v < 0.765625f;
        const float h = std::clamp(up ? (0.765625f - v) / 0.75f : (v - 0.765625f) / 0.25f, 0.0f, 0.999f);
        const float e = 1.0f - std::sqrt(1.0f - h);
        const float t = h / std::max(1.0f - e * e, 1e-4f);
        const float hor = 1.0f / std::sqrt(1.0f + t * t), dy = (up ? t : -t) * hor;
        for (int x = 0; x < kW; ++x) {
            const float az = (float(x) + 0.5f) / float(kW) * 6.2831853f;
            const float d[3] = {std::cos(az) * hor, dy, std::sin(az) * hor};
            for (int f = 0; f < 6; ++f) {
                float c[4];
                for (int i = 0; i < 4; ++i) c[i] = vp[f][i] * (centre[0] + d[0]) + vp[f][4 + i] * (centre[1] + d[1]) + vp[f][8 + i] * (centre[2] + d[2]) + vp[f][12 + i];
                if (!(c[3] > 1e-6f)) continue;
                const float nx = c[0] / c[3], ny = c[1] / c[3];
                if (std::fabs(nx) > 1.0f || std::fabs(ny) > 1.0f) continue;
                const float fx = (nx * 0.5f + 0.5f) * kFace - 0.5f, fy = (0.5f - ny * 0.5f) * kFace - 0.5f;
                const int x0 = std::clamp(int(std::floor(fx)), 0, kFace - 2), y0 = std::clamp(int(std::floor(fy)), 0, kFace - 2);
                const float ax = std::clamp(fx - float(x0), 0.0f, 1.0f), ay = std::clamp(fy - float(y0), 0.0f, 1.0f);
                std::uint8_t* o = img.data() + 4 * (std::size_t(y) * kW + std::size_t(x));
                for (int ch = 0; ch < 3; ++ch) {
                    auto px = [&](int xx, int yy) { return float(face[f][4 * (std::size_t(yy) * kFace + std::size_t(xx)) + std::size_t(ch)]); };
                    const float val = (px(x0, y0) * (1 - ax) + px(x0 + 1, y0) * ax) * (1 - ay) + (px(x0, y0 + 1) * (1 - ax) + px(x0 + 1, y0 + 1) * ax) * ay;
                    o[ch] = std::uint8_t(std::clamp(int(val + 0.5f), 0, 255));
                }
                break;
            }
        }
    }
    dev.update_texture(sr.env, kW, kH, img.data());
    if (const char* dir = std::getenv("B3_ROOM_ENV_PNG")) b3asset::write_png_rgba(dir, kW, kH, img.data());
}

// gamemods1: the CAR VIEWER's backgrounds (D-pad left steps through them; tools/native/car_viewer.h), RGB 0..1, given to
// the frame's clear (b3gfx scales it by the present scale's inverse, so it shows as given)
void car_viewer_background(int index, float clear[4]) {
    static const float kBg[15][3] = {{0, 0, 0},          {0.25f, 0.25f, 0.25f}, {0.5f, 0.5f, 0.5f},   {0.8f, 0.8f, 0.8f},
                                     {1, 1, 1},          {0.05f, 0.1f, 0.3f},   {0.35f, 0.6f, 0.9f},  {0.05f, 0.25f, 0.1f},
                                     {0.2f, 0.7f, 0.3f}, {0.35f, 0.05f, 0.05f}, {0.85f, 0.15f, 0.1f}, {0.4f, 0.15f, 0.55f},
                                     {0.95f, 0.5f, 0.1f}, {0.95f, 0.85f, 0.2f}, {0.1f, 0.5f, 0.5f}};
    const float* c = kBg[index >= 0 && index < 15 ? index : 0];
    for (int k = 0; k < 3; ++k) clear[k] = c[k];
    clear[3] = 1.0f;
}

// seamless (view.h): a camera `e` of the way from `a` to `c`
Camera View::camera_mix(const Camera& a, Camera c, float e) {
    const float k = 1.0f - e;
    auto norm = [](float* v) { const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l > 1e-6f) for (int i = 0; i < 3; ++i) v[i] /= l; };
    float r0[3], r1[3], r2[3];
    for (int i = 0; i < 3; ++i) {
        r0[i] = a.m.r[0][i] * k + c.m.r[0][i] * e;
        r1[i] = a.m.r[1][i] * k + c.m.r[1][i] * e;
        r2[i] = a.m.r[2][i] * k + c.m.r[2][i] * e;
        c.m.r[3][i] = a.m.r[3][i] * k + c.m.r[3][i] * e;
        c.lod_pos[i] = a.lod_pos[i] * k + c.lod_pos[i] * e;
    }
    norm(r2);
    const float d = r0[0] * r2[0] + r0[1] * r2[1] + r0[2] * r2[2];
    for (int i = 0; i < 3; ++i) r0[i] -= d * r2[i];
    norm(r0);
    float u2[3] = {r2[1] * r0[2] - r2[2] * r0[1], r2[2] * r0[0] - r2[0] * r0[2], r2[0] * r0[1] - r2[1] * r0[0]};
    if (u2[0] * r1[0] + u2[1] * r1[1] + u2[2] * r1[2] < 0.0f) for (float& v : u2) v = -v;
    for (int i = 0; i < 3; ++i) { c.m.r[0][i] = r0[i]; c.m.r[1][i] = u2[i]; c.m.r[2][i] = r2[i]; }
    if (a.half_w > 0 && a.half_h > 0) {
        c.half_w = a.half_w * k + c.half_w * e;
        c.half_h = a.half_h * k + c.half_h * e;
    }
    return c;
}

// seamless (view.h): the ground round the start, collected on a worker
void View::start_seam_ground() {
    if (!seam_car_known_ || !world_rays_start) return;   // (the world grid's own triangles)
    seam_ground_job.start([all = world_rays_start, x = seam_car_main_.r[3][0], z = seam_car_main_.r[3][2]] {
        std::vector<TrackRays::Tri> out;
        for (const TrackRays::Tri& t : all()) {
            const float* v = t.v;
            if (std::min({v[0], v[3], v[6]}) < x + kSeamGround && std::max({v[0], v[3], v[6]}) > x - kSeamGround &&
                std::min({v[2], v[5], v[8]}) < z + kSeamGround && std::max({v[2], v[5], v[8]}) > z - kSeamGround && !TrackRays::keep(v)) out.push_back(t);
        }
        return out;
    });
}

void View::frontend_frame(b3gfx::Device& dev, const Frame& f, const std::vector<ModelHead>& heads,
                          const std::map<std::uint64_t, std::shared_ptr<const HudTexture>>& textures, float aspect, int out_w, int out_h,
                          b3gfx::FrameParams& fp, std::vector<b3gfx::DrawItem>& out) {
    orbit_away[0] = orbit_away[1] = 0.0f;   // orbitcam1 (no race view)
    marker_takedown[0] = marker_takedown[1] = 0.0f;   // takedowncam
    // seamless (view.h): the loading screen after the track room's car page: that page again, its camera moving
    if (!seam_drawing_) {
        const double now = seam_clock >= 0 ? seam_clock : (double(f.tick) + double(f.alpha)) / 29.97;
        // (only with the room still there: a route load since, or none ready by Select, gives the loading screen as before)
        const bool room_there = track_room_for == seam_frame_.fe_track && !track_room.route.empty() && track_room.placed;
        seam_hold_ = false;
        if (f.fe_loading && seam_armed_ && f.fe_car == 0 && seam_on_ && !room_there) {
            seam_hold_ = true;   // (the race's route built since: the kept picture stands until the race, Device::set_fade 1)
            frontend_params(fp);  // (its brightness: the picture is kept in the GS frame's units)
            return;
        }
        if (f.fe_loading && seam_armed_ && f.fe_car == 0 && room_there) {
            if (!seam_on_) {
                seam_on_ = true;
                seam_t0_ = now;
                seam_last_ = now;
                seam_wall0_ = seam_clock;
                seam_t_ = 0;
                seam_cam0_ = seam_cam_last_;
                std::fprintf(stderr, "seamless: SELECT CAR's track room kept through the loading screen, the car's view held for the race\n");
            }
            // (in a window a long frame never makes the camera jump; offscreen shots, sparse, on the game's time)
            seam_t_ += seam_clock >= 0 ? std::clamp(now - seam_last_, 0.0, 1.0 / 30.0) : std::max(0.0, now - seam_last_);
            seam_last_ = now;
            Frame g = seam_frame_;
            g.hud.reset();   // (no 2D: SELECT CAR's page and the loading screen's both left out)
            seam_drawing_ = true;
            frontend_frame(dev, g, heads, textures, aspect, out_w, out_h, fp, out);
            seam_drawing_ = false;
            return;
        }
        if (!f.fe_loading) seam_on_ = false;
        if (f.fe_car == 0 && !f.fe_loading) seam_armed_ = false;   // (left the car page: Back)
    }
    // selcar: the showroom made ahead of SELECT CAR -- its CPU half on a worker from the first front-end frame that shows the
    // front end's static track (a few units: a race's route has 36 and more), its GPU half on the first front-end frame
    // without a car once that is done (a menu page's frame, not the car page's)
    // selcar: the showroom made ahead of SELECT CAR -- its CPU half on a worker from the first front-end frame, its GPU half
    // on the first front-end frame without a car once that is done (a menu page's frame, not the car page's). The front end
    // keeps US/C5_V1 as its static track (every capture so far); a menu frame's tick has no fingerprint (the capture reads
    // the track's header with the car's frames), so the prefetch takes C5_V1's from the disc (its STATIC.DAT's size and
    // unit count). The car page still checks it against its tick's: another garage (a mod) is made there as before.
    if (show_room && f.fe_viewer < 0 && !room.tried) {
        if (!room_job.valid() && !room_job_tried) {
            room_job_tried = true;
            std::uint32_t size = 0;
            int units = 0;
            if (f.route_size && f.route_units > 0 && f.route_units <= 8) {
                size = f.route_size;
                units = f.route_units;
            } else {
                for (const auto& area : b3asset::disc::list_dir(fs::path(game) / "TRACKS"))
                    if (area.dir && area.path.filename().string() == "US")
                        for (const auto& r : b3asset::disc::list_dir(area.path))
                            if (r.dir && r.path.filename().string() == "C5_V1") {
                                std::vector<std::uint8_t> st;
                                if (b3asset::read_file((r.path / "STATIC.DAT").string(), st) && st.size() >= 0x60) {
                                    std::int16_t n = 0;
                                    std::memcpy(&n, st.data() + 0x54, 2);
                                    size = std::uint32_t(st.size());
                                    units = n;
                                }
                            }
            }
            if (size && units > 0) {
                room_job_size = size;
                room_job_units = units;
                room_job = b3port::async_or_deferred([g = game, size, units] { return prepare_showroom(g, size, units); });   // (tidy160)
            }
        } else if (room_job.valid() && f.fe_car == 0 && b3port::future_done(room_job)) {
            showroom(dev, room_job_size, room_job_units);
            std::fprintf(stderr, "showroom: made ahead of SELECT CAR (a menu frame)\n");
        }
    }
    frontend_params(fp);
    hud_mirror = false;   // gameopts: the front end is never mirrored
    frame_now = f.fx.now;   // traffic-popin (vehicle_draws' traffic_fade)
    fp.sun_sprites.clear();
    fp.blur = b3gfx::FrameParams::RadialBlur{};
    if (f.fe_car != 0 && f.cam.valid && show_frontend_car) {
        // CB3FrontEnd::Render draws the car (CB3World::RenderFrontEnd) before the menu pages' 2D [C asm 0x132FA4 per a
        // reading of it]: the race car path, the game camera (Hor+ at the output's aspect)
        // gamemods1: the CAR VIEWER's car alone, on the viewer's background (no showroom: the garage's leftovers are not its)
        Showroom* sr = show_room && f.fe_viewer < 0 ? showroom(dev, f.route_size, f.route_units) : nullptr;
        float track_dark = 0;   // trackroom: the garage fading out before the track shows
        if (sr && !f.fe_track.empty())   // trackroom: the chosen track's sky and light, not the garage's room
            if (Showroom* t = track_showroom(dev, f.fe_track, f.fe_track_stage, *sr, f.fx.now, track_dark)) sr = t;
        if (sr && f.fe_track.empty()) {   // (the garage: no route's room)
            track_ready.reset();
            if (track_job.valid() || track_hd_job.valid()) drop_room_jobs();   // roommem
        }
        if (!sr && !frontend_globals) {
            std::string w;
            if (!b3view::load_car_globals(dev, game, car_globals, &w)) std::fprintf(stderr, "cars: %s (slots 1-4 untextured)\n", w.c_str());
            frontend_globals = true;
        }
        const Vehicle* car = nullptr;
        for (const auto& v : f.vehicles) if (v.id == f.fe_car) car = &v;
        paint_fe_car = f.fe_car;   // padpaint: the car on show takes its world slot's player's paint
        paint_fe_player = car && car->player >= 0 ? car->player : f.fe_player == 1 ? 1 : 0;
        if ((car_paint[0].on() || car_paint[1].on()) && paint_fe_logged != f.fe_player * 4 + paint_fe_player) {
            paint_fe_logged = f.fe_player * 4 + paint_fe_player;
            std::fprintf(stderr, "car paint: the front end's car (%s): player %d's paint\n",
                         car && car->player >= 0 ? "a player's car" : f.fe_player >= 0 ? "the car select's player" : "not the car select",
                         paint_fe_player + 1);
        }
        if (!sr) {   // menu1's frame: the car alone on black
            b3view::frame_params(sky, f.cam.m.r[3], f.cam.m.r[2], false, false, fp);
            frontend_params(fp);   // the game's frame model (half-intensity frame, doubled on present); frame_params left it for an unlit scene
            game_view_proj(f.cam, aspect, fp.view_proj);
            car_frame(fp);
            if (f.fe_viewer >= 0) car_viewer_background(f.fe_viewer, fp.clear);   // gamemods1
            if (std::getenv("B3_CARVIEWER_TRACE"))
                std::fprintf(stderr, "car viewer frame: fe_viewer %d clear %.2f %.2f %.2f\n", f.fe_viewer, double(fp.clear[0]), double(fp.clear[1]), double(fp.clear[2]));
            paint_frontend = true;   // carpaint
            vehicle_draws(dev, f.cam, f.vehicles, f.vehicles, heads, false, fp.eye, car_globals, out);
            paint_frontend = false;
        } else {
            // fe2 (§24): RenderFrontEnd's order [C matched 0x275EF0]: the environment's backdrop texture, sky, sun blob and
            // clouds; RenderAllBackdrops range 0; the car's floor reflection, the car; range 1, the full-screen specular,
            // range 2; RenderFrontEndShadow; the sun corona. b3gfx draws its phases (sky, opaque + cars, specular, blended,
            // effects) in list order within each, so range 1's blended draws land after the specular [G: unseen].
            // trackroom (b): the car, its camera and its shadow at the route's start spot (the route stays where it is, so
            // its sky, sun and lighting agree with it); its light from the route's sky
            const bool placed = sr->placed;
            Camera cam = f.cam;
            std::vector<Vehicle> placed_cars;
            if (placed) {
                const Mat34& S = sr->spot;
                cam.m = mul(f.cam.m, S);
                {
                    Mat34 lp;
                    for (int k = 0; k < 3; ++k) lp.r[3][k] = f.cam.lod_pos[k];
                    lp = mul(lp, S);
                    for (int k = 0; k < 3; ++k) cam.lod_pos[k] = lp.r[3][k];
                }
                placed_cars = f.vehicles;
                for (Vehicle& v : placed_cars) {
                    v.main = mul(v.main, S);
                    v.body = mul(v.body, S);
                    for (int k = 0; k < 6; ++k) v.wheel[k] = mul(v.wheel[k], S);
                    for (int k = 0; k < 7; ++k) v.bit[k] = mul(v.bit[k], S);
                    if (v.pay_released) for (int k = 0; k < Vehicle::kMaxPayload; ++k) v.pay[k] = mul(v.pay[k], S);
                    Mat34 cp;
                    for (int k = 0; k < 3; ++k) cp.r[3][k] = v.cull_pos[k];
                    cp = mul(cp, S);
                    for (int k = 0; k < 3; ++k) v.cull_pos[k] = cp.r[3][k];
                    std::memcpy(v.sh, sr->sh, sizeof v.sh);
                    v.sh_count = 9;
                }
                for (const auto& v : placed_cars) if (v.id == f.fe_car) car = &v;
                // orbitguard: the camera kept on the car's side of the route (SELECT CAR's own turn round the car and GARAGE
                // CAMERA's can swing it into a wall or a bank beside the road): the segment from the point over the car it
                // turns about to the eye tested against the route's triangles near it; a hit pulls the eye in, a gap short
                if (!sr->occl.empty()) {
                    const float* c = car ? car->main.r[3] : S.r[3];
                    const float piv[3] = {c[0] + 0.8f * S.r[1][0], c[1] + 0.8f * S.r[1][1], c[2] + 0.8f * S.r[1][2]};
                    float* eye = cam.m.r[3];
                    // (a test aid: $B3_ORBIT_GUARD_TEST=<scale>: the eye that much farther out first, so the route comes
                    // between it and the car)
                    static const float test = [] { const char* e = std::getenv("B3_ORBIT_GUARD_TEST"); return e ? float(std::atof(e)) : 0.0f; }();
                    if (test > 1.0f) for (int a = 0; a < 3; ++a) eye[a] = piv[a] + (eye[a] - piv[a]) * test;
                    const float d[3] = {eye[0] - piv[0], eye[1] - piv[1], eye[2] - piv[2]};
                    const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
                    const float t = len > 1e-3f ? occl_hit(sr->occl, piv, eye) : 1.0f;
                    if (t < 1.0f) {
                        const float k = std::clamp(t - kOrbitGuardGap / len, std::min(1.0f, kOrbitGuardMin / len), 1.0f);
                        for (int a = 0; a < 3; ++a) eye[a] = piv[a] + d[a] * k;
                        if (sr->pulls++ == 0 || std::getenv("B3_ORBIT_GUARD_LOG"))
                            std::fprintf(stderr, "track showroom: the camera pulled in from %.1f m to %.1f m (the route between it and the car)\n",
                                         double(len), double(len * k));
                    }
                }
            }
            if (placed && sr == &track_room) {   // seamless: the camera the page was drawn with; on the loading screen, ours
                if (seam_drawing_ && car) {
                    cam = seam_cam0_;   // (still: the race's opening seconds have the move, seamstart.h)
                    seam_cam_end_ = cam;
                    seam_car_main_ = car->main;
                    seam_car_known_ = true;
                } else if (!seam_drawing_) {
                    seam_frame_ = f;
                    seam_cam_last_ = cam;
                    seam_car_ = f.fe_car;
                    // (armed once the room is fully in: not while the garage fades out or the room fades in)
                    seam_armed_ = track_room.fade_from >= 0 && f.fx.now - track_room.fade_from >= 0.5f;
                }
            }
            const std::vector<Vehicle>& cars_shown = placed ? placed_cars : f.vehicles;
            b3view::CarGlobals globals = sr->globals;
            if (room_env && car && car->model >= 0 && std::size_t(car->model) < heads.size()) {
                // the env map around the car: BuildCustomCameraData(idx)'s centre, the car's box middle (+0xE80 / +0xE90)
                Vehicle::Shadow box;
                if (const int file = vehicle_file(*car, heads); file >= 0 && file_shadow(cars[std::size_t(file)].full(), box)) {
                    float mid[3], c[3];
                    for (int k = 0; k < 3; ++k) mid[k] = 0.5f * (box.sup[k] + box.inf[k]);
                    for (int k = 0; k < 3; ++k) c[k] = mid[0] * car->main.r[0][k] + mid[1] * car->main.r[1][k] + mid[2] * car->main.r[2][k] + car->main.r[3][k];
                    bake_room_env(dev, *sr, c);
                }
                if (sr->env != b3gfx::kNone) {
                    globals.env_sky = sr->env;
                    globals.env_frame_units = true;
                    globals.sun_colour[3] = 0;   // the sun blob is in the baked map where the room lets it show (nowhere here)
                }
            }
            b3view::frame_params(sr->sky, cam.m.r[3], cam.m.r[2], true, true, fp);
            // trackpolish: a night race's track showroom in the race's night look (its grade: the world, the sky; the route's
            // street lamps and windows are the race's own data and stay out)
            const bool room_night = sr == &track_room && night_on(f), room_rain = sr == &track_room && rain_on(f);
            if (room_night) b3night::night_grade(night, fp);
            game_view_proj(cam, aspect, fp.view_proj);
            std::memcpy(fp.sun_colour, globals.sun_colour, sizeof fp.sun_colour);
            // roomnight: a race in the rain: the showroom in the race's rain (its grade, sky, fog and wet road; the falling rain
            // below), from the camera and the car as placed on the route
            Frame wet;
            if (room_rain) {
                wet.tick = f.tick;
                wet.alpha = f.alpha;
                wet.fx.now = f.fx.now;
                wet.race_time = f.race_time;
                wet.cam = cam;
                wet.vehicles = cars_shown;
                if (room_roof_for != track_room.route) {
                    room_roof.clear();
                    room_roof_for = track_room.route;
                }
                room_occl_ = &sr->occl;
                rain_frame(wet, aspect, fp);
                fp.drops = b3gfx::FrameParams::Drops{};   // (no drops on the lens: a page to look at the car on)
            }
            if (room_night) {
                // the car a studio light of its own (the race's street lamps and headlights are not here): the night's
                // key light on the cars (car[2] x moon_light x N.L) from beside the camera and above the car, a soft white;
                // the route keeps the night's grade (its moonlit faces off: the key is the car's alone)
                b3gfx::FrameParams::Night& n = fp.night;
                const float* at = car ? car->main.r[3] : sr->spot.r[3];
                float L[3] = {cam.m.r[3][0] - at[0], 0.0f, cam.m.r[3][2] - at[2]};
                const float h = std::sqrt(L[0] * L[0] + L[2] * L[2]);
                if (h > 1e-3f) { L[0] /= h; L[2] /= h; }
                L[1] = kShowroomKeyRise;
                const float l = std::sqrt(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]);
                for (float& c : L) c /= l;
                std::memcpy(n.moon_dir, L, sizeof L);
                std::memcpy(fp.to_sun, L, sizeof L);
                std::memcpy(n.moon_light, kShowroomKeyLight, sizeof n.moon_light);
                n.car[0] *= kShowroomCarSh;
                n.car[2] = kShowroomKeyGain;
                n.facing = 0;
            }
            for (const b3gfx::DrawItem& it : sr->sky.items) {
                out.push_back(it);
                if (room_rain) rain_sky_tint(f, out.back());
            }
            for (int k : sr->range[0]) out.push_back(sr->hi.items[std::size_t(k)]);
            paint_frontend = true;   // carpaint: the showroom's car (and its floor reflection) is player 1's
            if (room_reflection && car && !placed) {   // (trackroom (b): no garage floor to mirror it)
                const std::vector<Vehicle> mirrored{floor_reflection(*car)};
                vehicle_draws(dev, cam, mirrored, mirrored, heads, false, fp.eye, globals, out);
            }
            vehicle_draws(dev, cam, cars_shown, cars_shown, heads, false, fp.eye, globals, out);
            paint_frontend = false;
            for (int g = 1; g < 3; ++g) for (int k : sr->range[g]) out.push_back(sr->hi.items[std::size_t(k)]);
            if (room_shadow && car && car->model >= 0 && std::size_t(car->model) < heads.size()) {
                Vehicle::Shadow s;
                s.ess = car->main;
                if (const int file = vehicle_file(*car, heads); file >= 0 && file_shadow(cars[std::size_t(file)].full(), s))
                {
                    if (placed) {   // trackroom (b): on the road, under the car (the spot's up; the game's 5 mm lift along it)
                        const Mat34& S = sr->spot;
                        const float up[3] = {S.r[1][0], S.r[1][1], S.r[1][2]};
                        const float lift = 0.005f + sr->crown;   // (clear of the road's middle where it is crowned)
                        const float at[3] = {S.r[3][0] + lift * up[0], S.r[3][1] + lift * up[1], S.r[3][2] + lift * up[2]};
                        room.fx.draw_frontend_shadow(dev, s, out, at, up);
                    } else {
                        room.fx.draw_frontend_shadow(dev, s, out);
                    }
                }
            }
            if (room_rain && show_effects) {   // roomnight: the falling rain round the car (no spray: it stands)
                const RainAmount amount = rain_amount(rain_strength_now());
                RainLook rl = rain_look;
                rl.count = int(float(rl.count) * amount.streaks);
                const float still[3] = {0, 0, 0};
                rain_layer.build(cam, (double(f.tick) + double(f.alpha)) / 29.97, 1.0f, room_night, [this](const float* p) { return rain_sheltered(p); },
                                 scratch_rain, rl, still);
                rain_layer.draw(dev, scratch_rain, room.fx.texture(dev, "coronaglow"), out);
            }
            room_occl_ = nullptr;
            float black = track_dark;   // trackroom: the garage fading out (track_dark), or the route's view fading in
            if (sr == &track_room) {   // (over kTrackRoomFade of the game's time)
                constexpr float kTrackRoomFade = 0.5f;
                if (track_room.fade_from < 0 || f.fx.now < track_room.fade_from) track_room.fade_from = f.fx.now;
                black = 1.0f - std::clamp((f.fx.now - track_room.fade_from) / kTrackRoomFade, 0.0f, 1.0f);
                if (seam_drawing_) black = 0.0f;   // seamless (the kept page: already faded in)
            }
            if (black > 0.0f) {
                const float t = 1.0f - black;
                {
                    auto ui = std::make_shared<HostUi>();
                    ui->serial = std::uint32_t(t * 1000.0f) + 1u;
                    ui->paths.push_back(std::string());
                    HostUiQuad q{};
                    const float xs[4] = {0, 640, 640, 0}, ys[4] = {0, 0, 448, 448};
                    for (int c = 0; c < 4; ++c) { q.x[c] = xs[c]; q.y[c] = ys[c]; q.u[c] = q.v[c] = 0; }
                    q.rgba = std::uint32_t(std::lround((1.0f - t) * 255.0f)) << 24;   // black, (1 - t) opaque
                    q.cover = 3;
                    ui->quads.push_back(q);
                    host_ui_list(dev, ui, aspect, out, out_h, out_w, 2);
                }
            }
            if (show_sun && sr->sky.has_enviro && !room_night && !room_rain) {   // RenderSunCorona (post_frame's sun part, the showroom's sun)
                const SunCam& c = f.sun;
                const float sa = c.valid && c.size[0] > 0 ? c.f200 * c.f20C * c.size[1] / c.size[0] : 0.0f;
                sr->sun.frame(fp, aspect, c.valid ? c.gm0 : 0, sa, f.sun_now);
                fp.sun_occlusion = sun_occlusion;
            }
        }
    }
    hud_carousel = f.carousel; hud_tick = f.tick;   // paint3
    frontend_frame_ = true;   // issue25: a front-end frame (whichever MENU LAYOUT)
    hud_list(dev, f.hud, textures, aspect, out, out_h, out_w, nullptr, fe_layout != 0);
    frontend_frame_ = false;
}

}  // namespace b3replay

namespace b3replay {

// settings1 CAMERA: FIELD OF VIEW / FOV CORRECTION applied to our view of the game's camera (the guest stays retail).
// docs/specs/settings-page.md §4. The view window's tangents scale by fov_scale. With the correction, the eye moves
// along its view direction so that the chased car keeps its size on screen: something at distance d keeps its size when
// the eye moves forward by d (1 - 1 / fov_scale) (backwards for a narrower view). The chased car: the nearest race car
// whose rear (its centre's distance along the view less kRearFraction of its bounding radius) is in front of the eye by
// at least kMinGap, within a chase camera's reach (kChaseReach) and near the view axis -- camfixes (2026-11-22): and
// it is the view's own player car (car_id), so a car passing between the camera and the player's (the finish: the
// rivals flying by) or the car behind in a look-back view never becomes the chased car (the offsets snapped to it, or
// pushed the eye forward into the player's own car). d is its centre's distance along
// the view less kSizeFraction of its radius: with it the race shots at FOV 60 / 120 keep the car's drawn width closest
// to the game's 90 (d to the rear moved too little, d to the centre too far). A forward move stops kClearance short of
// the car's rear. Views with no such car (in the car, on the bumper, trackside replay cameras far from it) do not move.
//
// 1.1 chase camera (chase_distance / chase_height, drawn only): with a chased car, its distance d (as above, after the
// FOV move) becomes d x chase_distance (the eye moved back along the view; a closer view stops kClearance short of the
// car's rear), the eye rises chase_height along the camera's up, and the camera turns about the axis between its old
// and new view directions so that the point it looked at (d ahead) stays at the centre. Without a chased car: unchanged.
// sigcam (1.2): only the game's chase cameras take it (Camera::chase, from its camera manager: capture.cpp chase_share);
// its takedown cameras (a signature takedown's too), crash and other cameras are drawn as the game frames them, and a
// blend between a chase camera and another takes the offset in step with the game's blend.
// camfixes: the chased car of camera `c` among `vehicles` (apply_fov's test): `car_id` (0: any race car, the choice
// before camfixes); its id, `best` its distance along the view less kSizeFraction of its radius, `best_rear` its rear's
// distance (0, best -1: none)
std::uint32_t chase_target(const Camera& c, const std::vector<Vehicle>& vehicles, std::uint32_t car_id, float& best, float& best_rear,
                           std::uint32_t box_reach_id) {
    constexpr float kChaseReach = 20.0f, kMinGap = 0.75f, kRearFraction = 0.85f, kSizeFraction = 0.4f;
    constexpr float kAxisSlope = 0.3f, kAxisMin = 1.5f, kDefaultRadius = 2.5f;
    best = -1.0f;
    best_rear = 0.0f;
    std::uint32_t id = 0;
    const float* eye = c.m.r[3];
    float at[3] = {c.m.r[2][0], c.m.r[2][1], c.m.r[2][2]};
    const float len = std::sqrt(at[0] * at[0] + at[1] * at[1] + at[2] * at[2]);
    if (!(len > 1e-6f)) return 0;
    for (float& a : at) a /= len;
    for (const Vehicle& v : vehicles) {
        if (v.kind != VehicleKind::kRaceCar || v.own_hidden || (car_id != 0 && v.id != car_id)) continue;
        const float rel[3] = {v.main.r[3][0] - eye[0], v.main.r[3][1] - eye[1], v.main.r[3][2] - eye[2]};
        const float along = rel[0] * at[0] + rel[1] * at[1] + rel[2] * at[2];
        if (!(along > 0.0f) || along > kChaseReach) continue;
        const float off[3] = {rel[0] - along * at[0], rel[1] - along * at[1], rel[2] - along * at[2]};
        const float axis = std::sqrt(off[0] * off[0] + off[1] * off[1] + off[2] * off[2]);
        if (axis > std::max(kAxisMin, kAxisSlope * along)) continue;
        const float radius = v.radius > 0.0f ? v.radius : kDefaultRadius;
        // fovtraffic: the rear the view meets is the box's where it has one (a long vehicle's -- a bus, a motorhome --
        // is further back than its bounding radius gives), else kRearFraction of the radius
        float rear = along - kRearFraction * radius;
        float reach = rear;   // tallcam: a borrowed-camera vehicle (box_reach_id) in front enough by its box (a big vehicle's
                              // radius said not); every other car as before (review)
        if (float t = 0.0f; box_entry(v, eye, at, t)) {
            if (box_reach_id != 0 && v.id == box_reach_id) reach = std::max(rear, t);
            rear = std::min(rear, t);
            if (!(box_reach_id != 0 && v.id == box_reach_id)) reach = rear;
        }
        if (reach < kMinGap) continue;
        if (best < 0.0f || along - kSizeFraction * radius < best) {
            best = along - kSizeFraction * radius;
            best_rear = rear;
            id = v.id;
        }
    }
    return id;
}

bool View::borrowed_camera(const Vehicle& v, const std::vector<ModelHead>& heads, std::uint64_t race_word) const {
    constexpr std::uint64_t kHeavyRace = 0x2000u, kTrafficRace = 0x10000000u, kExtraRace = 0x20000000u;   // (the records word)
    if (!(race_word & 0x8000u) || !(race_word & (kHeavyRace | kTrafficRace | kExtraRace))) return false;
    if (v.model < 0 || std::size_t(v.model) >= heads.size()) return false;
    const ModelHead& h = heads[std::size_t(v.model)];
    if (const auto it = borrowed_cam_.find(h); it != borrowed_cam_.end()) return it->second;
    bool b = false;
    if (const int f = match_car(cars, h, nullptr); f >= 0) {
        std::string p = cars[std::size_t(f)].path;
        for (char& ch : p) ch = ch == '\\' ? '/' : char(std::toupper(static_cast<unsigned char>(ch)));
        b = (p.size() > 4 && p.compare(p.size() - 4, 4, ".BTV") == 0) || p.find("/HEVY/") != std::string::npos;
    }
    return borrowed_cam_[h] = b;
}

// incar (B3_INCAR=1; incar.h): in the game's bumper view the camera behind the car's windscreen, the car's own axes
void View::apply_incar(Camera& c, const std::vector<Vehicle>& vehicles, std::uint32_t car_id) const {
    incar_car_ = 0;
    mirror_car_ = 0;   // (REAR-VIEW MIRROR All views: the view's car in a chase or the bumper view -- not the look-back, slot 4,
                       // nor a crash or takedown camera: neither share)
    if (incar_allowed && c.valid && (c.chase > 0.5f || c.bumper > 0.5f))
        for (const Vehicle& v : vehicles)
            if (v.kind == VehicleKind::kRaceCar && (car_id == 0 || v.id == car_id)) {
                mirror_car_ = v.id;
                break;
            }
    if (!incar_env() || !incar_allowed || !c.valid || !incar_view(c)) return;
    for (const Vehicle& v : vehicles) {
        if (v.kind != VehicleKind::kRaceCar || (car_id != 0 && v.id != car_id)) continue;
        const auto it = incar_geom_.find(incar_key(v.id));
        IncarGeom g = it != incar_geom_.end() ? it->second : incar_from_box(v.shadow.sup, v.shadow.inf);
        if (it == incar_geom_.end() && incar_sheet_file >= 0 && std::size_t(incar_sheet_file) < cars.size()) {   // (the sheet's car's box)
            Vehicle::Shadow box;
            if (file_shadow(const_cast<View*>(this)->cars[std::size_t(incar_sheet_file)].full(), box)) g = incar_from_box(box.sup, box.inf);
        }
        const bool wide = render_aspect > kIncarMaxAspect && c.half_h > 0.0f;
        if (wide) {   // (ultrawide: 16:9's horizontal field, incar.h)
            const float k = kIncarMaxAspect / render_aspect;
            c.half_w *= k;
            c.half_h *= k;
        }
        g.eye[1] = incar_lift(g, c.half_h * kIncarZoom, wide ? kBonnetLiftMinWide : kBonnetLiftMin);   // incar2: the bonnet's edge ~80 % down, whatever its shape
        if (!incar_screen_checked_) {   // (once: the screen matrix's form against the game's own, for the log)
            incar_screen_checked_ = true;
            Camera chk = c;
            incar_screen(chk);
            float d = 0;
            for (int i = 0; i < 4; ++i) for (int j = 0; j < 3; ++j) d = std::max(d, std::fabs(chk.screen[i][j] - c.screen[i][j]));
            std::fprintf(stderr, "incar: the screen matrix rebuilt from the game's camera differs from the game's by %.5f at most\n", double(d));
        }
        incar_camera(c, v.main, g);
        if (incar_sheet_file >= 0)
            std::fprintf(stderr, "incar sheet: %s: the eye at (%.2f, %.2f, %.2f) m (%s); the windscreen %.2f..%.2f m up, %.2f..%.2f m forward\n",
                         cars[std::size_t(incar_sheet_file)].path.c_str(), double(g.eye[0]), double(g.eye[1]), double(g.eye[2]),
                         g.from_mesh ? "its windscreen" : "its box", double(g.base_y), double(g.top_y), double(g.base_z), double(g.top_z));
        incar_car_ = v.id;
        incar_main_ = v.main;
        if (incar_logged_mesh_ != int(g.from_mesh)) {
            incar_logged_mesh_ = int(g.from_mesh);
            std::fprintf(stderr, "incar: the bonnet view of car %08X: the eye at (%.2f, %.2f, %.2f) m (%s); the windscreen %.2f..%.2f m up, "
                                 "%.2f..%.2f m forward, %.2f m half wide\n", unsigned(v.id), double(g.eye[0]), double(g.eye[1]), double(g.eye[2]),
                         g.from_mesh ? "its windscreen" : "its box", double(g.base_y), double(g.top_y), double(g.base_z), double(g.top_z), double(g.half_w));
        }
        return;
    }
}

// incar2: the bonnet camera's rear-view mirror (view.h)
bool View::mirror_frame(b3gfx::Device& dev, const Frame& f, const std::vector<ModelHead>& heads, bool fog, bool spec, int out_w, int out_h,
                        std::vector<b3gfx::DrawItem>& overlay, double now_s) {
    hud_score_dy = 0;   // (the SCORE banner where the game has it unless the mirror is drawn)
    // the bonnet view's car, else (All views) the chase / bumper view's: the mirror from its roof, looking back
    const std::uint32_t car = incar_car_ != 0 && incar_mirror_on() ? incar_car_ : incar_car_ == 0 && incar_mirror_all() ? mirror_car_ : 0;
    // (not in Crash mode: no rivals behind, and its combo band runs across the top)
    if (car == 0 || f.split || !mirror_allowed || f.crash.crash_mode == 1 || out_w <= 0 || out_h <= 0) return false;
    const Vehicle* pv = nullptr;
    for (const Vehicle& v : f.vehicles)
        if (v.id == car && v.kind == VehicleKind::kRaceCar) pv = &v;
    if (!pv) return false;
    static const bool cost_log = [] { const char* e = std::getenv("B3_INCAR_COST"); return e && e[0] == '1'; }();
    const auto t0 = std::chrono::steady_clock::now();
    const auto it = incar_geom_.find(incar_key(pv->id));
    const IncarGeom g = it != incar_geom_.end() ? it->second : incar_from_box(pv->shadow.sup, pv->shadow.inf);
    b3gfx::Device::ViewPass& vp = mirror_pass_;
    // a window: at most kMirrorRate pictures a second (the last placed again between; a new size draws at once)
    const bool again = now_s >= 0 && mirror_last_s_ >= 0 && now_s - mirror_last_s_ < 1.0 / double(kMirrorRate) && now_s >= mirror_last_s_ &&
                       mirror_last_size_[0] == out_w && mirror_last_size_[1] == out_h;
    vp = b3gfx::Device::ViewPass{};
    incar_mirror_rect(float(out_w) / float(out_h), vp.rect);
    // the SCORE banner below it (the HUD's 448 lines: its rect's height share of the output, for outputs 4:3 and wider)
    hud_score_dy = std::max(0.0f, vp.rect[3] * 448.0f + kScoreGap - kScoreTop);
    const int x0 = int(std::floor(vp.rect[0] * float(out_w) + 0.5f)), y0 = int(std::floor(vp.rect[1] * float(out_h) + 0.5f));
    const int pw = std::max(1, int(std::floor(vp.rect[2] * float(out_w) + 0.5f)) - x0);
    const int ph = std::max(1, int(std::floor(vp.rect[3] * float(out_h) + 0.5f)) - y0);
    const float aspect = float(pw) / float(ph);
    if (again) vp.reuse = true;
    else {
    if (now_s >= 0) mirror_last_s_ = now_s;
    mirror_last_size_[0] = out_w;
    mirror_last_size_[1] = out_h;
    Frame fk = f;
    incar_mirror_camera(fk.cam, pv->main, g, aspect);
    for (Vehicle& v : fk.vehicles)
        if (v.id == pv->id && v.kind == VehicleKind::kRaceCar) v.own_hidden = true;
    b3view::frame_params(sky, fk.cam.m.r[3], fk.cam.m.r[2], fog, spec, vp.fp);
    game_view_proj(fk.cam, aspect, vp.fp.view_proj);
    car_frame(vp.fp);
    const std::uint32_t own = incar_car_;
    const bool blur = show_blur, fv = free_view;
    const Camera* cv = corona_view;
    const float ra = render_aspect;
    incar_car_ = 0;   // (the own car hidden: not the bonnet view's drawing)
    mirror_view_ = true;
    show_blur = false;
    free_view = true;   // (no lens drops; its own bloom history)
    corona_view = &fk.cam;
    swap_view2();
    post_frame(fk, aspect, vp.fp);
    render_aspect = aspect;
    draw_list(dev, fk, heads, false, vp.fp.eye, vp.items);
    swap_view2();
    mirror_view_ = false;
    render_aspect = ra;
    corona_view = cv;
    free_view = fv;
    show_blur = blur;
    incar_car_ = own;
    // the cheaper pass: none of the post passes, the sun's flare and occlusion, the sun's shadows or the surface relief
    vp.fp.bloom.on = false;
    vp.fp.blur.amount = vp.fp.dblur.amount = 0;
    vp.fp.sun_sprites.clear();
    vp.fp.sun_occlusion = false;
    vp.fp.sun_shadow.on = false;
    vp.fp.surface.relief = vp.fp.surface.sheen = vp.fp.surface.ao = 0;
    vp.fp.drops.count = 0;
    vp.fp.mirror_x = !f.mirror;   // a mirror's picture (MIRROR MODE turns the whole frame round again)
    }
    if (cost_log)   // (diagnostics: the mirror's draw list against the main view's, the CPU time of its set-up)
        std::fprintf(stderr, "incar: the mirror: %zu draws (the main view %zu), set up in %.2f ms\n", vp.items.size(), overlay.size(),
                     std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());

    // the frame: a dark rounded rim (its corners cover the picture's square ones) with a light edge; the mirror floats
    const int b = std::max(2, int(std::lround(0.065f * float(ph))));   // (a thin rim)
    if (mirror_epoch_.changed(dev)) mirror_tex_ = mirror_vb_ = mirror_ib_ = b3gfx::kNone;
    if (mirror_built_[0] != pw || mirror_built_[1] != ph || mirror_built_[2] != y0 || mirror_tex_ == b3gfx::kNone) {
        using namespace glyph;
        const int w = pw + 2 * b, h = ph + 2 * b;   // (the rim alone: no stalk, owner 2026-12-13 "it looks a bit off")
        Canvas c(w, h);
        const float cx = 0.5f * float(w), cy = 0.5f * float(h);
        const float rim[4] = {0.09f, 0.09f, 0.10f, 1.0f};
        const float edge[4] = {0.42f, 0.43f, 0.46f, 0.9f}, shade[4] = {0.0f, 0.0f, 0.0f, 0.7f};
        const float hx = 0.5f * float(pw) + 0.5f * float(b), hy = 0.5f * float(ph) + 0.5f * float(b), r = 2.6f * float(b);
        c.box_outline(cx, cy, hx, hy, r, float(b) + 0.5f, rim);
        c.box_outline(cx, cy, hx + 0.5f * float(b) - 0.75f, hy + 0.5f * float(b) - 0.75f, r + 0.5f * float(b), 1.3f, edge);
        c.box_outline(cx, cy, hx - 0.5f * float(b) + 0.5f, hy - 0.5f * float(b) + 0.5f, r - 0.5f * float(b), 1.0f, shade);
        std::vector<std::uint8_t> px(std::size_t(w) * std::size_t(h) * 4, 0);
        c.store(px.data(), w, 0, 0);
        dev.update_texture(mirror_tex_, w, h, px.data());
        mirror_built_[0] = pw;
        mirror_built_[1] = ph;
        mirror_built_[2] = y0;
        mirror_pic_[0] = w;
        mirror_pic_[1] = h;
        mirror_vb_x_ = -1;   // (the quad again)
    }
    if (mirror_vb_x_ != x0 || mirror_vb_ == b3gfx::kNone) {   // (uploaded when it moves: not every frame)
        mirror_vb_x_ = x0;
        const float px0 = float(x0 - b), px1 = px0 + float(mirror_pic_[0]), py0 = float(y0 - b), py1 = py0 + float(mirror_pic_[1]);
        const float xs[4] = {px0, px1, px1, px0}, ys[4] = {py0, py0, py1, py1}, us[4] = {0, 1, 1, 0}, vs_[4] = {0, 0, 1, 1};
        b3gfx::Vertex vs[4];
        for (int k = 0; k < 4; ++k) {   // (the 2D stage's half-intensity frame: RGB x 64, alpha x 128 = 1)
            vs[k] = b3gfx::Vertex{};
            vs[k].pos[0] = xs[k];
            vs[k].pos[1] = ys[k];
            vs[k].uv[0] = us[k];
            vs[k].uv[1] = vs_[k];
            vs[k].rgba = 64u | 64u << 8 | 64u << 16 | 128u << 24;
        }
        const std::uint32_t is[6] = {0, 1, 2, 0, 2, 3};
        dev.update_vertex_buffer(mirror_vb_, vs, 4);
        dev.update_index_buffer(mirror_ib_, is, 6);
    }
    b3gfx::DrawItem d;
    d.overlay = true;
    d.shading = b3gfx::Shading::kTrack;
    d.track_type = 0;
    d.textured = true;
    d.texture = mirror_tex_;
    d.gs_alpha = 0x44;
    d.overlay_blend = true;
    d.point_sample = true;
    const float m[16] = {2.0f / float(out_w), 0, 0, 0, 0, -2.0f / float(out_h), 0, 0, 0, 0, 1, 0, -1, 1, 0.5f, 1};
    std::memcpy(d.model, m, sizeof m);
    d.vertices = mirror_vb_;
    d.indices = mirror_ib_;
    d.first_index = 0;
    d.index_count = 6;
    overlay.push_back(d);
    return true;
}

void View::apply_fov(Camera& c, const std::vector<Vehicle>& vehicles, std::uint32_t car_id, const std::vector<ModelHead>* heads,
                     std::uint64_t race_word, int view) const {
    if (view == 0) {
        apply_incar(c, vehicles, car_id);   // incar (B3_INCAR=1 only: the bonnet view in the bumper view)
        if (incar_car_ != 0) return;        // (the chase camera's moves below are not the bonnet view's: B3_INCAR=2's chase views)
    }
    bool& tallcam_last = view == 0 ? tallcam_last_ : tallcam_last2_;
    const float share = std::clamp(c.chase, 0.0f, 1.0f);
    if (fov_scale != 1.0f && c.valid) {
        c.half_w *= fov_scale;
        c.half_h *= fov_scale;
    }
    // fovtraffic (1.4.1): a chase camera's eye kept kEyeGap from the driven vehicle's box (along the view, so the point it
    // looks at stays where it was), at any FOV: a vehicle larger than the one whose camera it borrows -- a traffic vehicle's
    // is its donor's (the motorhome's, the Delivery Truck's: the eye 3 cm behind its 12 m box, its rear clipped away) -- is
    // seen from outside. A race car's chase eye is metres behind its box: never moved
    if (c.valid && share > 0.0f) {
        constexpr float kEyeGap = 1.0f;
        float at[3] = {c.m.r[2][0], c.m.r[2][1], c.m.r[2][2]};
        const float len = std::sqrt(at[0] * at[0] + at[1] * at[1] + at[2] * at[2]);
        if (len > 1e-6f) {
            for (float& a : at) a /= len;
            for (const Vehicle& v : vehicles)
                if (v.kind == VehicleKind::kRaceCar && !v.own_hidden && v.id == car_id) {
                    const float back = chase_eye_back(v, c.m.r[3], at, kEyeGap) * share;
                    for (int k = 0; k < 3; ++k) c.m.r[3][k] -= at[k] * back;
                    break;
                }
        }
    }
    // tallcam (1.4.1): a traffic vehicle's or a heavyweight's chase camera (borrowed: its donor's) kept kRoofGap above the
    // vehicle's box top (a race car's own camera sits 0.40 m above its roof), every frame (so through the game's boost and
    // crash-approach moves too), raised as CAMERA HEIGHT raises it (the point looked at kept: below). Race cars: none
    float lift = 0.0f, lift_d = -1.0f;   // (lift_d: the driven vehicle's distance along the view, the point kept)
    bool borrowed = false;
    if (c.valid && share > 0.0f && heads)
        for (const Vehicle& v : vehicles)
            if (v.kind == VehicleKind::kRaceCar && !v.own_hidden && v.id == car_id) {
                constexpr float kRoofGap = 0.40f;
                borrowed = borrowed_camera(v, *heads, race_word);
                if (borrowed) lift = roof_lift(v, c.m.r[3], kRoofGap);
                if (borrowed != tallcam_last) {   // (the log: each change of the driven car's camera, with its first lift)
                    tallcam_last = borrowed;
                    const int f = v.model >= 0 && std::size_t(v.model) < heads->size() ? match_car(cars, (*heads)[std::size_t(v.model)], nullptr) : -1;
                    std::fprintf(stderr, "tallcam: %s: %s (records word %016llX, lift now %.2f m)\n",
                                 f >= 0 ? cars[std::size_t(f)].path.c_str() : "(no file)",
                                 borrowed ? "on a borrowed camera: its chase camera kept 0.40 m above its roof" : "the game's camera",
                                 static_cast<unsigned long long>(race_word), double(lift));
                }
                if (lift > 0.0f) {
                    const float l = std::sqrt(c.m.r[2][0] * c.m.r[2][0] + c.m.r[2][1] * c.m.r[2][1] + c.m.r[2][2] * c.m.r[2][2]);
                    float d = 0.0f;
                    for (int k = 0; k < 3; ++k) d += (v.main.r[3][k] - c.m.r[3][k]) * c.m.r[2][k];
                    lift_d = l > 1e-6f ? d / l : -1.0f;
                    if (!(lift_d > 0.5f)) lift = 0.0f;   // (behind or at the eye: a camera that is not chasing it)
                }
                break;
            }
    const bool chase = (chase_distance != 1.0f || chase_height != 0.0f || lift > 0.0f) && share > 0.0f;
    const bool dolly = fov_scale != 1.0f && fov_correction && fov_scale > 0.0f;
    const bool any_offset = dolly || chase_distance != 1.0f || chase_height != 0.0f || lift > 0.0f;
    if (!any_offset || !c.valid) return;
    constexpr float kClearance = 1.0f;
    float at[3] = {c.m.r[2][0], c.m.r[2][1], c.m.r[2][2]};
    const float len = std::sqrt(at[0] * at[0] + at[1] * at[1] + at[2] * at[2]);
    if (!(len > 1e-6f)) return;
    for (float& a : at) a /= len;
    float up[3] = {c.m.r[1][0], c.m.r[1][1], c.m.r[1][2]};
    const float ul = std::sqrt(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]);
    if (!(ul > 1e-6f)) return;
    for (float& u : up) u /= ul;
    // camfixes2: the weight (chase_clock; the header)
    ChaseEase& e = view == 0 ? chase_ease : chase_ease2;
    const bool easing = chase_clock >= 0.0;
    const double dt = easing && e.t >= 0.0 ? chase_clock - e.t : -1.0;
    // a jump in time (the first frame, a seek, a shot): no easing, the weight as the frame is; a cut: the view turning
    // faster than 30 degrees per poll (a rate: a low frame rate's frames are polls apart, an ordinary turn is no cut)
    const bool jump = e.t < 0.0 || !(dt >= -1.0 && dt <= 30.0);
    const float cosang = std::clamp(at[0] * e.at[0] + at[1] * e.at[1] + at[2] * e.at[2], -1.0f, 1.0f);
    const bool cut = !jump && std::acos(cosang) > 0.5235988f * float(std::max(1.0, dt));
    e.t = easing ? chase_clock : -1.0;
    for (int k = 0; k < 3; ++k) e.at[k] = at[k];
    float best = -1.0f, best_rear = 0.0f;
    static const bool any_car = [] { const char* v = std::getenv("B3_CHASE_ANY_CAR"); return v && *v == '1'; }();   // (checks)
    if (dolly || chase) chase_target(c, vehicles, any_car ? 0u : car_id, best, best_rear, borrowed ? car_id : 0u);
    // tallcam: a big vehicle's high camera looks above its centre, outside chase_target's axis test: the lift still has it,
    // at its distance along the view (no forward dolly: its rear taken at the eye)
    if (best < 0.0f && lift > 0.0f) { best = lift_d; best_rear = 0.0f; }
    const bool on = best >= 0.0f && (dolly || chase);
    if (!easing || jump) e.w = on ? 1.0f : 0.0f;
    else if (cut) e.w = 0.0f;   // a cut: no old offset carried over; a chased car's eases in from here
    else {
        const float step = float(std::max(0.0, dt) / kChaseEase);
        e.w = on ? std::min(1.0f, e.w + step) : std::max(0.0f, e.w - step);
    }
    if (on) {   // the full offsets for the chased car now
        float move = 0.0f;
        if (dolly) {
            move = best * (1.0f - 1.0f / fov_scale);
            if (move > 0.0f) move = std::min(move, std::max(0.0f, best_rear - kClearance));
        }
        float back = 0.0f;
        if (chase) {
            back = (best - move) * (chase_distance - 1.0f) * share;
            if (back < 0.0f) back = std::max(back, -std::max(0.0f, best_rear - move - kClearance));
        }
        e.move = move;
        e.back = back;
        e.up = chase ? (chase_height + lift) * share : 0.0f;   // (tallcam: the roof lift)
        e.d = best;
    }
    const float w = e.w;
    if (!(w > 0.0f)) return;
    const float move = e.move * w, back = e.back * w, rise = e.up * w;
    for (int k = 0; k < 3; ++k) c.m.r[3][k] += at[k] * move;
    if (back == 0.0f && rise == 0.0f) return;
    const float d = e.d - move;    // the chased car's distance now
    float aim[3];                  // the point the camera looks at, d ahead
    for (int k = 0; k < 3; ++k) aim[k] = c.m.r[3][k] + at[k] * d;
    for (int k = 0; k < 3; ++k) c.m.r[3][k] += -at[k] * back + up[k] * rise;
    float to[3] = {aim[0] - c.m.r[3][0], aim[1] - c.m.r[3][1], aim[2] - c.m.r[3][2]};
    const float tl = std::sqrt(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
    if (!(tl > 1e-6f)) return;
    for (float& v : to) v /= tl;
    // the turn from `at` to `to` (Rodrigues), applied to the camera's three axes
    float axis[3] = {at[1] * to[2] - at[2] * to[1], at[2] * to[0] - at[0] * to[2], at[0] * to[1] - at[1] * to[0]};
    const float s = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
    const float cs = at[0] * to[0] + at[1] * to[1] + at[2] * to[2];
    if (!(s > 1e-6f)) return;
    for (float& v : axis) v /= s;
    for (int r = 0; r < 3; ++r) {
        float* v = c.m.r[r];
        const float kv[3] = {axis[1] * v[2] - axis[2] * v[1], axis[2] * v[0] - axis[0] * v[2], axis[0] * v[1] - axis[1] * v[0]};
        const float kd = axis[0] * v[0] + axis[1] * v[1] + axis[2] * v[2];
        for (int k = 0; k < 3; ++k) v[k] = v[k] * cs + kv[k] * s + axis[k] * kd * (1.0f - cs);
    }
}

}  // namespace b3replay
