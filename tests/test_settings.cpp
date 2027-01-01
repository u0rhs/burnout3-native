// settings1: the PC settings model, ini, HSET record and the page's menu model (include/b3settings).
#include "test.h"
#include <sstream>
#include "b3port/user_dir.h"

#include "b3settings/settings_path.h"
#include "b3settings/i18n.h"
#include "b3settings/line_break.h"
#include "b3settings/title_lines.h"
#include "b3settings/page.h"
#include "b3settings/fill.h"
#include "b3settings/safemode.h"
#include "b3settings/settings.h"
#include "input_bindings.h"   // 1.2.1: the CONTROLS page's shortcut rows (kPort)

#include <algorithm>
#include <array>
#include <cstdlib>
#include <vector>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <map>

using namespace b3settings;

// settingsui: every tab's rows in one list (rows found by label wherever they are; their order: the tabs' order)
Tab all_rows(const Content& c) {
    Tab t{"ALL", {}};
    for (const Tab& x : c.tabs) t.rows.insert(t.rows.end(), x.rows.begin(), x.rows.end());
    return t;
}
// the index of the row (not a section) labelled `label` in `t`, or t.rows.size()
std::size_t row_at(const Tab& t, const std::string& label) {
    for (std::size_t i = 0; i < t.rows.size(); ++i)
        if (t.rows[i].kind != RowKind::kSection && t.rows[i].label == label) return i;
    return t.rows.size();
}

// settingsui: the tab holding a (non-section) row with this label, or none
const Tab* holding(const Content& c, const std::string& label) {
    for (const Tab& t : c.tabs)
        for (const Row& r : t.rows)
            if (r.kind != RowKind::kSection && r.label == label) return &t;
    return nullptr;
}

// renderwarn: an Env with an HD pack given (Env{true} set its first member alone: -Wmissing-field-initializers)
static Env env_hd(bool hd_pack) {
    Env e;
    e.hd_pack = hd_pack;
    return e;
}

TEST(defaults_are_main_and_the_high_preset) {
    const Settings d{};
    // main before settings1: MSAA 4, anisotropy 16, interpolation, wide HUD, every effect, radial 0.5, PC post, game LODs
    CHECK(d.msaa == 4 && d.filter == Filter::kAniso16 && d.interpolation && d.hud_wide && !d.vsync && d.frame_cap == b3settings::kFrameCapAuto);
    // trafficfar (2026-12-10): CAR DETAIL Highest and TRAFFIC DISTANCE Far by default (High, ULTRA)
    CHECK(d.motion_blur && d.bloom && d.post_pc && d.radial_blur == 50 && d.car_detail_highest && d.traffic_distance == 1 && d.damage && d.glass_damage);
    CHECK(d.fov == 0 && d.fps_view == 0 && d.fps_corner == 0 && !d.fullscreen);
    CHECK(d.fe_layout == 2 && d.movie_fill && d.latency == 0 && d.lead == -1 && d.frames_in_flight == -1);   // fe3 / lat1 defaults, auto
    CHECK(d.whole_track && d.pause_unfocused);   // mac5: the whole track drawn; the native game holds unfocused
    CHECK(d.skip_hint);   // mac5: the video skip hint shows
    CHECK(matching_preset(d) == Preset::kHigh);
    CHECK(with_preset(d, Preset::kHigh) == d);
    CHECK(!with_preset(d, Preset::kPs2).whole_track && with_preset(d, Preset::kLow).whole_track);   // PS2 streaming: PS2 only
}

TEST(boost_light_is_opt_in) {
    Settings d{}, edited{};
    CHECK(!d.boost_light);
    int seen = 0;
    for (const Tab& t : build_content(d, env_hd(true)).tabs)
        for (const Row& r : t.rows)
            if (r.id == 50) {
                ++seen;
                CHECK(t.label == "EFFECTS" && r.label == "BOOST LIGHT" && r.value == 0);
                for (const char* level : {"Low", "Medium", "High"})
                    CHECK(r.description.find(level) != std::string::npos);
                for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW", "JA"}) {
                    CHECK(translate_text(r.label, code) != r.label);
                    CHECK(translate_text(r.description, code) != r.description);
                }
                CHECK((r.values == std::vector<std::string>{"Off", "Low", "Medium", "High"}));
                for (std::size_t i = 0; i <= 3; ++i) {
                    CHECK(apply_edit(edited, Edit{r.id, i, 0, false}));
                    CHECK(edited.boost_light == int(i));
                    CHECK(from_ini(to_ini(edited)).boost_light == int(i));
                }
            }
    CHECK(seen == 1 && from_ini(to_ini(edited)).boost_light);
    CHECK(!with_preset(edited, Preset::kPs2).boost_light && !with_preset(edited, Preset::kLow).boost_light);
    edited.battery_saver = false;
    CHECK(on_battery(edited).boost_light);
    edited.battery_saver = true;
    CHECK(!on_battery(edited).boost_light);
    CHECK(apply_edit(edited, Edit{50, 0, 0, false}) && !edited.boost_light);
}

TEST(spark_light_is_opt_in) {
    Settings d{}, edited{};
    CHECK(!d.spark_light);
    int seen = 0;
    for (const Tab& t : build_content(d, env_hd(true)).tabs)
        for (const Row& r : t.rows)
            if (r.id == 51) {
                ++seen;
                CHECK(t.label == "EFFECTS" && r.label == "SPARK LIGHT" && r.value == 0);
                for (const char* level : {"Low", "Medium", "High"})
                    CHECK(r.description.find(level) != std::string::npos);
                for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW", "JA"}) {
                    CHECK(translate_text(r.label, code) != r.label);
                    CHECK(translate_text(r.description, code) != r.description);
                }
                CHECK((r.values == std::vector<std::string>{"Off", "Low", "Medium", "High"}));
                for (std::size_t i = 0; i <= 3; ++i) {
                    CHECK(apply_edit(edited, Edit{r.id, i, 0, false}));
                    CHECK(edited.spark_light == int(i));
                    CHECK(from_ini(to_ini(edited)).spark_light == int(i));
                }
            }
    CHECK(seen == 1 && from_ini(to_ini(edited)).spark_light);
    CHECK(!with_preset(edited, Preset::kPs2).spark_light && !with_preset(edited, Preset::kLow).spark_light);
    edited.battery_saver = false;
    CHECK(on_battery(edited).spark_light);
    edited.battery_saver = true;
    CHECK(!on_battery(edited).spark_light);
    CHECK(apply_edit(edited, Edit{51, 0, 0, false}) && !edited.spark_light);
}

TEST(extra_particles_off_by_default_and_in_the_light_presets) {
    using namespace b3settings;
    const Settings d{};
    CHECK(!d.extra_particles);
    Settings on = d;
    on.extra_particles = true;
    CHECK(!with_preset(on, Preset::kPs2).extra_particles && !with_preset(on, Preset::kLow).extra_particles);
    CHECK(with_preset(on, Preset::kHigh).extra_particles && with_preset(on, Preset::kUltra).extra_particles);   // left as set
    on.battery_saver = true;
    CHECK(!on_battery(on).extra_particles);
}

TEST(trafficfar_car_detail_and_traffic_distance) {
    // trafficfar: CAR DETAIL Highest and TRAFFIC DISTANCE Far on High (the defaults) and ULTRA; the game's on PS2 ORIGINAL,
    // LOW and MEDIUM; in the file; the TRAFFIC DISTANCE row (743) after DRAW DISTANCE, translated; safe mode the game's
    const Settings d{};
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium}) {
        const Settings w = with_preset(d, p);
        CHECK(!w.car_detail_highest && w.traffic_distance == 0 && matching_preset(w) == p);
    }
    for (Preset p : {Preset::kHigh, Preset::kUltra}) {
        const Settings w = with_preset(with_preset(d, Preset::kLow), p);
        CHECK(w.car_detail_highest && w.traffic_distance == 1);
    }
    Settings g = d;
    g.traffic_distance = 0;
    CHECK(from_ini(to_ini(g)).traffic_distance == 0 && from_ini("traffic_distance = 7\n").traffic_distance == 1);
    CHECK(matching_preset(g) == Preset::kCustom);
    int seen = 0;
    for (const Tab& t : build_content(d, env_hd(true)).tabs)
        for (std::size_t k = 0; k < t.rows.size(); ++k)
            if (t.rows[k].id == 743) {
                ++seen;
                const Row& r = t.rows[k];
                CHECK(r.label == "TRAFFIC DISTANCE" && t.label == "GRAPHICS" && r.value == 1 && r.values.size() == 2 && k > 0 &&
                      t.rows[k - 1].label == "DRAW DISTANCE");
                Settings x;
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && x.traffic_distance == 0);
                for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"}) CHECK(translate_text(r.description, code) != r.description);
            }
    CHECK(seen == 1);
}

TEST(car_reflections_default_enhanced_and_original_in_the_ps2_and_low_presets) {
    const Settings d{};
    CHECK(d.car_reflections == 2);   // reflect1: the one remaster feature on by default
    CHECK(with_preset(d, Preset::kPs2).car_reflections == 1 && with_preset(d, Preset::kLow).car_reflections == 1);
    CHECK(with_preset(d, Preset::kPs2).radial_blur == 100 && with_preset(d, Preset::kHigh).radial_blur == 50);   // issue #24
    CHECK(d.hud_filter == 0 && with_preset(d, Preset::kPs2).hud_filter == 1);   // issue #24: HUD FILTER Game in PS2 ORIGINAL
    for (Preset p : {Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra})
        CHECK(with_preset(with_preset(d, Preset::kPs2), p).hud_filter == 0);   // (the others back to Sharp)
    CHECK(from_ini("hud_filter = 1\n").hud_filter == 1 && from_ini("hud_filter = 7\n").hud_filter == 0);
    CHECK(with_preset(d, Preset::kMedium).car_reflections == 2 && with_preset(d, Preset::kUltra).car_reflections == 2);
    CHECK(matching_preset(with_preset(d, Preset::kPs2)) == Preset::kPs2);
    Settings s = d;
    s.car_reflections = 0;
    CHECK(from_ini(to_ini(s)).car_reflections == 0);
    CHECK(from_ini("car_reflections = 1\n").car_reflections == 1);
    CHECK(from_ini("car_reflections = 7\n").car_reflections == 2);   // out of range: the default
    CHECK(matching_preset(s) == Preset::kCustom);
}

TEST(presets_round_trip_and_leave_the_other_rows) {
    Settings s;
    s.fov = 100;
    s.fps_view = 3; s.fps_corner = 3;
    s.frame_cap = 144;
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) {
        const Settings q = with_preset(s, p);
        CHECK(matching_preset(q) == p);
        CHECK(q.fov == 100 && q.fps_view == 3 && q.fps_corner == 3 && q.frame_cap == 144);   // presets touch quality and effects only
    }
    Settings c = with_preset(s, Preset::kUltra);
    c.sparks = kLevelOff;
    CHECK(matching_preset(c) == Preset::kCustom);
    CHECK(with_preset(s, Preset::kPs2).msaa == 1 && with_preset(s, Preset::kPs2).filter == Filter::kBilinear);
}

TEST(ini_round_trip_and_bad_values) {
    Settings s = with_preset(Settings{}, Preset::kMedium);
    s.fov = 105;
    s.radial_blur = 30;
    s.vsync = true;
    s.filter = Filter::kPoint;
    CHECK(from_ini(to_ini(s)) == s);
    std::vector<std::string> w;
    const Settings b = from_ini("msaa = 3\nfov = 200\nbloom = maybe\nnope = 1\nradial_blur = 70\n[x]\n# c\n", &w);
    CHECK(b.msaa == 4 && b.fov == 0 && b.bloom && b.radial_blur == 70);
    CHECK(w.size() == 4);
    CHECK(from_ini("") == Settings{});
}

TEST(hset_record) {
    Settings s;
    s.bloom = false;
    const auto r = hset_encode(s, 7);
    CHECK(r.size() % 16 == 0 && r.size() <= kHsetMax);
    std::uint32_t n = 0;
    const auto serial = hset_serial(r.data(), &n);
    CHECK(serial && *serial == 7);
    CHECK(from_ini(std::string_view(reinterpret_cast<const char*>(r.data() + 16), n)) == s);
    std::uint8_t zero[16] = {};
    CHECK(!hset_serial(zero));
}

TEST(fov_scale) {
    CHECK(fov_tangent_scale(0) == 1.0f && fov_tangent_scale(90) == 1.0f);
    CHECK_NEAR(fov_tangent_scale(120), 1.7320508, 1e-5);
    CHECK(fov_tangent_scale(60) < 1.0f);
}

TEST(every_row_applies) {
    const Content c = build_content(Settings{}, env_hd(true));
    CHECK(c.tabs.size() == 9);   // settingsui: DISPLAY GRAPHICS EFFECTS CAR CONTROLS AUDIO GAME EXTRAS MODS (SAVES with a card)
    int rows = 0;
    for (const Tab& t : c.tabs)
        for (const Row& r : t.rows) {
            if (r.kind == RowKind::kSection || r.disabled) continue;
            if (r.kind == RowKind::kAction) continue;   // mac5: the host's buttons (HD pack folder), not settings values
            if (r.id == kRowLanguage) continue;   // 1.0.1: the host's (language_edit: its values are the imported languages)
            ++rows;
            Settings s;
            const std::size_t n = r.kind == RowKind::kToggle ? 2 : r.kind == RowKind::kSlider ? r.levels : r.values.size();
            CHECK(n >= 2);
            CHECK(r.value < n);
            CHECK(apply_edit(s, Edit{r.id, r.value, 0, false}));
            CHECK(r.id == 1 || s == Settings{});   // the current value changes nothing (the preset row re-applies High)
        }
    CHECK(rows >= 25);
    // no HD row without a pack
    const Content n = build_content(Settings{}, Env{});
    int hd = 0;
    for (const Tab& t : n.tabs) for (const Row& r : t.rows) hd += r.label == "HD TEXTURES";
    CHECK(hd == 0);
}

TEST(controls_section) {
    // remap1: the CONTROLS section (INTERFACE, last) only for a host that remaps; its rows are the host's
    const Content plain = build_content(Settings{}, env_hd(true));
    Env e = env_hd(true);
    e.controls.on = true;
    e.controls.actions = {{"CROSS", "ENTER, Z", "Driving: accelerate."}, {"CIRCLE", "X, H", ""}};
    const Content c = build_content(Settings{}, e);
    CHECK(c.tabs.size() == plain.tabs.size());
    const Tab& t = c.tabs[4];
    CHECK(t.label == "CONTROLS");   // settingsui: BINDINGS after FEEDBACK and DRIVING
    const std::size_t before = plain.tabs[4].rows.size();
    for (std::size_t k = 0; k < before; ++k) CHECK(t.rows[k].id == plain.tabs[4].rows[k].id && t.rows[k].label == plain.tabs[4].rows[k].label);
    // the section, PLAYER, DEVICE, KEYS FOR (the keyboard), the two actions, RESET
    CHECK(t.rows.size() == before + 8);   // (rebind2: and RESET ALL CONTROLS after RESET)
    CHECK(t.rows[before].kind == RowKind::kSection && t.rows[before].label == "BINDINGS");
    CHECK(t.rows[before + 1].id == kRowCtlPlayer && t.rows[before + 2].id == kRowCtlDevice && t.rows[before + 3].id == kRowCtlView);
    CHECK(t.rows[before + 4].id == kActionCtlFirst && t.rows[before + 4].values[0] == "ENTER, Z" && !t.rows[before + 4].disabled);
    CHECK(t.rows[before + 6].id == kActionCtlReset);
    for (std::size_t k = before; k < t.rows.size(); ++k) {
        Settings s;
        CHECK(!apply_edit(s, Edit{t.rows[k].id, t.rows[k].value, 0, t.rows[k].kind == RowKind::kAction}));
    }
    // a controller: CONTROLLER LAYOUT and BUTTONS FOR (padlayout) in KEYS FOR's place; a status row once there is one
    e.controls.device = 1;
    e.controls.status = "PLAYER 1 CROSS: B";
    const Content g = build_content(Settings{}, e);
    CHECK(g.tabs[4].rows.size() == before + 10);
    CHECK(g.tabs[4].rows[before + 3].id == kRowCtlLayout && g.tabs[4].rows[before + 3].values.size() == 5);   // padpaint: Nintendo
    CHECK(g.tabs[4].rows[before + 3].values[3] == "Nintendo" && g.tabs[4].rows[before + 3].values[4] == "Custom");
    CHECK(g.tabs[4].rows[before + 4].id == kRowCtlView && g.tabs[4].rows[before + 4].label == "BUTTONS FOR");
    CHECK(g.tabs[4].rows.back().id == kRowCtlStatus);
    for (std::size_t k = before; k < g.tabs[4].rows.size(); ++k) {   // the host's rows, all of them
        Settings s;
        CHECK(!apply_edit(s, Edit{g.tabs[4].rows[k].id, g.tabs[4].rows[k].value, 0, g.tabs[4].rows[k].kind == RowKind::kAction}));
    }
}

TEST(controls_shortcuts_and_reset) {
    // rebind2: PLAYER's third value is the shortcuts (no KEYS FOR row, no gyro rows even with a controller), RESET ALL
    // CONTROLS follows RESET; SQUARE (Input::reset) on a control row asks the host for that one back (direction 2),
    // and only there
    Env e = env_hd(true);
    e.controls.on = true;
    e.controls.player = 2;
    e.controls.actions = {{"INSTANT RESTART", "F5", ""}, {"FULLSCREEN", "F11", ""}};
    const Content c = build_content(Settings{}, e);
    const Tab* t = nullptr;
    for (const Tab& x : c.tabs) if (x.label == "CONTROLS") t = &x;
    CHECK(t != nullptr);
    if (!t) return;
    bool view = false, reset = false, all = false, player3 = false;
    std::size_t first = 0;
    for (std::size_t i = 0; i < t->rows.size(); ++i) {
        const Row& r = t->rows[i];
        if (r.id == kRowCtlView) view = true;
        if (r.id == kActionCtlReset) reset = true;
        if (r.id == kActionCtlResetAll) all = r.kind == RowKind::kAction && !r.disabled;
        if (r.id == kRowCtlPlayer) player3 = r.values.size() == 3 && r.values[2] == "Shortcuts" && r.value == 2;
        if (r.id == kActionCtlFirst) first = i;
    }
    CHECK(!view && reset && all && player3 && first > 0);
    // SQUARE on the first control row
    Menu m;
    m.open(std::size_t(t - c.tabs.data()));
    m.update(c, Input{});
    for (int guard = 0; guard < 600 && m.focus() != first; ++guard) {   // (the hold repeats walk there)
        Input d;
        d.down = true;
        m.update(c, d);
    }
    Input sq;
    sq.reset = true;
    Frame f = m.update(c, sq);
    CHECK(m.focus() == first);
    bool got = false;
    for (const Edit& ed : f.edits) got = got || (ed.id == kActionCtlFirst && ed.direction == 2 && ed.action);
    CHECK(got);
    // held: no second edit
    f = m.update(c, sq);
    CHECK(f.edits.empty());
}

TEST(saves_tab) {
    // save1 (remaster-features §8): the SAVES tab only with a card; its rows are the host's (apply_edit leaves them)
    for (const auto& t : build_content(Settings{}, env_hd(true)).tabs) CHECK(t.label != "SAVES");
    Env e;
    e.profile = 2;
    e.next_profile = 3;
    e.profile_used = {true, true, false, false, false};
    e.saves_folder = "/saves";
    const Content c = build_content(Settings{}, e);
    CHECK(c.tabs.size() == 10 && c.tabs[8].label == "SAVES" && c.tabs.back().label == "MODS");   // settingsui: SAVES, then MODS
    const Tab& t = c.tabs[8];
    bool file = false, ex = false, im = false, folder = false;
    for (const Row& r : t.rows) {
        Settings s;
        CHECK(!apply_edit(s, Edit{r.id, r.value, 0, r.kind == RowKind::kAction}));   // (SAVE SCREENS: GAME, settingsui)
        if (r.id == kRowSaveFile) file = r.kind == RowKind::kChoice && r.values.size() == 5 && r.value == 2 && r.values[2] == "File 3 (new)" && r.values[1] == "File 2";
        if (r.id == kActionExportSave) ex = r.kind == RowKind::kAction && !r.disabled;
        if (r.id == kActionImportSave) im = r.kind == RowKind::kAction && !r.disabled;
        if (r.id == kActionOpenSaveFolder) folder = r.description == "/saves";
    }
    CHECK(file && ex && im && folder);
    // the last result shows as a row once there is one
    e.save_status = "IMPORT FAILED: no Burnout 3 save";
    bool status = false;
    const Content with_status = build_content(Settings{}, e);
    for (const Row& r : with_status.tabs[8].rows) status = status || (r.label == "LAST RESULT" && r.values[0] == "Failed");
    CHECK(status);
}

TEST(save_screens_row) {
    // autosave1 (tools/native/save_screens.h): SAVE SCREENS is Hide by default, in the file, a live choice on the SAVES tab, and
    // no preset or safe mode touches it
    CHECK(Settings{}.hide_save_screens);
    Settings s;
    s.hide_save_screens = false;
    CHECK(from_ini(to_ini(s)) == s);
    CHECK(to_ini(s).find("hide_save_screens = false") != std::string::npos);
    CHECK(!from_ini("hide_save_screens = off\n").hide_save_screens && from_ini("").hide_save_screens);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) CHECK(!with_preset(s, p).hide_save_screens);
    CHECK(!safe_settings(s).hide_save_screens && safe_settings(Settings{}).hide_save_screens);
    Env e;
    e.profile = 1;
    e.profile_used = {true, false, false, false, false};
    bool found = false;
    for (const auto& t : build_content(Settings{}, e).tabs)
        for (const auto& r : t.rows)
            if (r.label == "SAVE SCREENS") {
                found = t.label == "GAME" && r.kind == RowKind::kChoice && r.values.size() == 2 && r.values[0] == "Hide" && r.value == 0;
                Settings x;
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && !x.hide_save_screens);
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && x.hide_save_screens);
            }
    CHECK(found);
}

TEST(gameplay_rows) {
    // gameopts (tools/native/game_options.h): MIRROR MODE and CRASHBREAKER IN EVERY MODE are off by default, in the file,
    // toggles of their own GAMEPLAY section (41) on the GAME tab (ids 430 / 431), and no preset changes them
    CHECK(!Settings{}.mirror_mode && !Settings{}.crashbreaker_all);
    Settings s;
    s.mirror_mode = true;
    s.crashbreaker_all = true;
    CHECK(from_ini(to_ini(s)) == s);
    CHECK(to_ini(s).find("mirror_mode = true") != std::string::npos);
    CHECK(to_ini(s).find("crashbreaker_all_modes = true") != std::string::npos);
    CHECK(!from_ini("").mirror_mode && !from_ini("").crashbreaker_all);
    CHECK(from_ini("mirror_mode = on\n").mirror_mode && !from_ini("mirror_mode = on\n").crashbreaker_all);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) {
        CHECK(with_preset(s, p).mirror_mode && with_preset(s, p).crashbreaker_all);
        CHECK(!with_preset(Settings{}, p).mirror_mode && !with_preset(Settings{}, p).crashbreaker_all);
    }
    int found = 0;
    for (const auto& t : build_content(Settings{}, env_hd(true)).tabs) {
        bool in_section = false;
        for (const auto& r : t.rows) {
            if (r.kind == RowKind::kSection) in_section = r.label == "GAMEPLAY" && r.id == 0xFFFF0000u + 41;
            if (r.label != "MIRROR MODE" && r.label != "CRASHBREAKER IN EVERY MODE") continue;
            CHECK(t.label == "EXTRAS" && in_section && r.kind == (r.id == 431u ? RowKind::kChoice : RowKind::kToggle) && r.value == 0);
            if (r.id == 431u) CHECK(r.values.size() == 3 && r.values[2] == "Full");   // gamemods1: Off / Traffic only / Full
            CHECK(r.id == (r.label == "MIRROR MODE" ? 430u : 431u));
            Settings x;
            CHECK(apply_edit(x, Edit{r.id, 1, 0, false}));
            CHECK(r.id == 430 ? x.mirror_mode && !x.crashbreaker_all : x.crashbreaker_all && !x.mirror_mode);
            if (r.id == 431u) CHECK(apply_edit(x, Edit{r.id, 2, 0, false}) && x.crashbreaker_all && x.crashbreaker_full);
            CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && x == Settings{});
            ++found;
        }
    }
    CHECK(found == 2);
    // CRASHBREAKER AFTER (432): only with CRASHBREAKER IN EVERY MODE on, under it; 0..3, 1 by default; in every language
    CHECK(Settings{}.crashbreaker_cars == 1);
    Settings on;
    on.crashbreaker_all = true;
    on.crashbreaker_cars = 3;
    CHECK(from_ini(to_ini(on)) == on && to_ini(on).find("crashbreaker_cars = 3") != std::string::npos);
    CHECK(from_ini("crashbreaker_cars = 9\n").crashbreaker_cars == 1);   // (out of range: the default)
    int cars_rows = 0;
    for (const Settings& x : {Settings{}, on})
        for (const auto& t : build_content(x, env_hd(true)).tabs)
            for (std::size_t k = 0; k < t.rows.size(); ++k) {
                const Row& r = t.rows[k];
                if (r.id != 432) continue;
                ++cars_rows;
                CHECK(x.crashbreaker_all && k > 0 && t.rows[k - 1].id == 431 && r.kind == RowKind::kChoice && r.values.size() == 4 &&
                      r.value == 3);
                Settings y = on;
                CHECK(apply_edit(y, Edit{r.id, 0, 0, false}) && y.crashbreaker_cars == 0);
            }
    CHECK(cars_rows == 1);
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"})
        for (const std::string& m : untranslated(build_content(on, env_hd(true)), code))
            if (m.find("CRASHBREAKER AFTER") != std::string::npos || m.find("vehicles your crash") != std::string::npos ||
                m.find("ready as soon") != std::string::npos) {
                std::printf("  %s lacks: %s\n", code, m.c_str());
                CHECK(false);
            }
}

TEST(ai_option_rows) {
    // aiopts (GitHub #26; tools/native/ai_options.h): EXTRAS > GAMEPLAY rows 680-683 after NEMESIS AGGRESSION, the game's by
    // default, in the file; their page order (Off first) mapped to the stored values (0 the game's); every word in every
    // language
    const Settings d;
    CHECK(d.ai_catchup == 0 && d.rival_aggression == 0 && d.rival_fights == 0 && d.traffic_manners == 0);
    Settings on;
    on.ai_catchup = 1;
    on.rival_aggression = 3;
    on.rival_fights = 2;
    on.traffic_manners = 3;
    CHECK(from_ini(to_ini(on)) == on && to_ini(on).find("rival_aggression = 3") != std::string::npos);
    CHECK(from_ini("rival_fights = 3\n").rival_fights == 0 && from_ini("traffic_manners = 9\n").traffic_manners == 0);
    for (const Settings& x : {d, on}) {
        std::vector<int> ids;
        for (const auto& t : build_content(x, env_hd(true)).tabs)
            for (std::size_t k = 0; k < t.rows.size(); ++k) {
                const Row& r = t.rows[k];
                if (r.id < 680 || r.id > 683) continue;
                ids.push_back(r.id);
                CHECK(t.label == "EXTRAS" && r.description.find("keep their results apart") != std::string::npos);
                if (r.id == 680) CHECK(t.rows[k - 1].id == 435 && r.values.size() == 2 && r.value == std::size_t(x.ai_catchup));
                if (r.id == 681) CHECK(r.values.size() == 4 && r.values[2] == "Game's" && r.value == (x.rival_aggression == 3 ? 3u : 2u));
                if (r.id == 682) CHECK(r.values.size() == 3 && r.values[1] == "Game's" && r.value == (x.rival_fights == 2 ? 2u : 1u));
                if (r.id == 683) CHECK(r.values.size() == 4 && r.values[1] == "Game's" && r.value == (x.traffic_manners == 3 ? 3u : 1u));
            }
        CHECK((ids == std::vector<int>{680, 681, 682, 683}));
    }
    Settings y;
    CHECK(apply_edit(y, Edit{680, 1, 0, false}) && y.ai_catchup == 1 && apply_edit(y, Edit{680, 0, 0, false}) && y.ai_catchup == 0);
    CHECK(apply_edit(y, Edit{681, 0, 0, false}) && y.rival_aggression == 1 && apply_edit(y, Edit{681, 1, 0, false}) && y.rival_aggression == 2);
    CHECK(apply_edit(y, Edit{681, 2, 0, false}) && y.rival_aggression == 0 && apply_edit(y, Edit{681, 3, 0, false}) && y.rival_aggression == 3);
    CHECK(apply_edit(y, Edit{682, 0, 0, false}) && y.rival_fights == 1 && apply_edit(y, Edit{682, 1, 0, false}) && y.rival_fights == 0);
    CHECK(apply_edit(y, Edit{682, 2, 0, false}) && y.rival_fights == 2);
    CHECK(apply_edit(y, Edit{683, 0, 0, false}) && y.traffic_manners == 1 && apply_edit(y, Edit{683, 1, 0, false}) && y.traffic_manners == 0);
    CHECK(apply_edit(y, Edit{683, 2, 0, false}) && y.traffic_manners == 2 && apply_edit(y, Edit{683, 3, 0, false}) && y.traffic_manners == 3);
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW", "JA"})   // (kJA: the Japanese menu font's characters only)
        for (const std::string& m : untranslated(build_content(on, env_hd(true)), code))
            if (m.find("CATCH") != std::string::npos || m.find("AGGRESSION") != std::string::npos || m.find("FIGHTS") != std::string::npos ||
                m.find("MANNERS") != std::string::npos || m.find("rival") != std::string::npos || m.find("traffic") != std::string::npos ||
                m.find("Game's") != std::string::npos || m.find("Polite") != std::string::npos || m.find("lane") != std::string::npos) {
                std::printf("  %s lacks: %s\n", code, m.c_str());
                CHECK(false);
            }
}

TEST(traffic_boom_rows) {
    // trafficboom (tools/native/traffic_explosions.h): EXTRAS > GAMEPLAY rows 436-439, off by default, in the file; BLAST
    // CATCHES RIVALS (438) only with TRAFFIC EXPLOSIONS on, under it; every word in every language
    const Settings d;
    CHECK(d.crash_mass == 0 && d.traffic_explosions == 0 && d.explosion_rivals == 0 && !d.crashbreaker_tiers);
    Settings on;
    on.crash_mass = 1;
    on.traffic_explosions = 3;
    on.explosion_rivals = 2;
    on.crashbreaker_tiers = true;
    CHECK(from_ini(to_ini(on)) == on && to_ini(on).find("traffic_explosions = 3") != std::string::npos);
    CHECK(from_ini("traffic_explosions = 9\n").traffic_explosions == 0 && from_ini("explosion_rivals = 5\n").explosion_rivals == 0);
    for (const Settings& x : {d, on}) {
        int seen = 0, rivals = 0;
        for (const auto& t : build_content(x, env_hd(true)).tabs)
            for (std::size_t k = 0; k < t.rows.size(); ++k) {
                const Row& r = t.rows[k];
                if (r.id < 436 || r.id > 439) continue;
                ++seen;
                if (r.id == 438) {
                    ++rivals;
                    CHECK(k > 0 && t.rows[k - 1].id == 437 && r.values.size() == 3 && r.value == 2);
                }
                if (r.id == 437) CHECK(r.values.size() == 4 && r.value == std::size_t(x.traffic_explosions));
                Settings y = x;
                CHECK(apply_edit(y, Edit{r.id, 0, 0, false}));
            }
        CHECK(rivals == (x.traffic_explosions > 0 ? 1 : 0) && seen == 3 + rivals);
    }
    Settings y;
    CHECK(apply_edit(y, Edit{437, 2, 0, false}) && y.traffic_explosions == 2 && apply_edit(y, Edit{438, 1, 0, false}) && y.explosion_rivals == 1);
    CHECK(apply_edit(y, Edit{436, 1, 0, false}) && y.crash_mass == 1 && apply_edit(y, Edit{439, 1, 0, false}) && y.crashbreaker_tiers);
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"})
        for (const std::string& m : untranslated(build_content(on, env_hd(true)), code))
            if (m.find("CRASHING") != std::string::npos || m.find("EXPLOSION") != std::string::npos || m.find("TIERS") != std::string::npos ||
                m.find("RIVALS") != std::string::npos || m.find("blast") != std::string::npos || m.find("wreck") != std::string::npos ||
                m == "Checked cars" || m == "Hard hits" || m == "Both" || m == "As Crashbreaker" || m == "Never" || m.find("heavy") != std::string::npos ||
                m.find("caught") != std::string::npos || m.find("Crash mode") != std::string::npos) {
                std::printf("  %s lacks: %s\n", code, m.c_str());
                CHECK(false);
            }
}

TEST(party_mode_rows) {
    // party1 (tools/native/party_modes.h): GAME > PARTY MODES (section 42, rows 530-535), all off by default, in the file
    const Settings d;
    CHECK(d.party_crazy_ai == 0 && d.party_moon_jump == 0 && !d.party_crash && !d.party_ai_driver && !d.party_kamikaze && !d.party_tuk_tuks);
    Settings s;
    s.party_crazy_ai = 3;
    s.party_moon_jump = 2;
    s.party_crash = s.party_ai_driver = s.party_kamikaze = s.party_tuk_tuks = true;
    CHECK(from_ini(to_ini(s)) == s);
    CHECK(to_ini(s).find("party_crazy_ai = 3") != std::string::npos && to_ini(s).find("party_kamikaze_traffic = true") != std::string::npos &&
          to_ini(s).find("party_tuk_tuks = true") != std::string::npos);
    CHECK(from_ini("") == Settings{});
    const std::uint32_t ids[] = {530, 531, 532, 533, 534, 535};
    int found = 0;
    for (const auto& t : build_content(Settings{}, env_hd(true)).tabs) {
        bool in_section = false;
        for (const auto& r : t.rows) {
            if (r.kind == RowKind::kSection) in_section = r.label == "PARTY MODES" && r.id == 0xFFFF0000u + 42;
            if (std::find(std::begin(ids), std::end(ids), r.id) == std::end(ids)) continue;
            CHECK(t.label == "EXTRAS" && in_section && r.value == 0);   // extras: PARTY MODES on EXTRAS
            Settings x;
            const std::size_t top = r.kind == RowKind::kToggle ? 1 : 3;
            CHECK(apply_edit(x, Edit{r.id, top, 0, false}) && !(x == Settings{}));
            CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && x == Settings{});
            ++found;
        }
    }
    CHECK(found == 6);
}

TEST(dither_row) {
    // perf1 (docs/native-renderer.md §33.8): DITHER is off by default, in the file, on the GRAPHICS tab, and no preset sets it
    CHECK(!Settings{}.dither);
    Settings s;
    s.dither = true;
    CHECK(from_ini(to_ini(s)) == s);
    CHECK(to_ini(s).find("dither = true") != std::string::npos || to_ini(s).find("dither = 1") != std::string::npos);
    CHECK(with_preset(s, Preset::kPs2).dither && with_preset(s, Preset::kUltra).dither);
    CHECK(matching_preset(s) == Preset::kHigh);
    bool found = false;
    for (const auto& t : build_content(Settings{}, env_hd(true)).tabs)
        for (const auto& r : t.rows)
            if (r.label == "DITHER") {
                found = t.label == "GRAPHICS";
                Settings x;
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.dither);
            }
    CHECK(found);
}

TEST(ps2_fidelity_rows) {
    // issue #24 (ps2out / texlod / spheremap): OUTPUT (740, GRAPHICS > IMAGE after DITHER), DISTANT TEXTURES (741, after
    // TEXTURE FILTERING), REFLECTION MAP (742, CAR > CAR LOOK after REFLECTION RESOLUTION): PC by default, PS2 ORIGINAL sets
    // all three to PS2, every other preset back to PC; in the file; translated
    const Settings d{};
    CHECK(!d.ps2_output && !d.ps2_texture_lod && !d.ps2_reflection_map);
    const Settings p = with_preset(d, Preset::kPs2);
    CHECK(p.ps2_output && p.ps2_texture_lod && p.ps2_reflection_map && matching_preset(p) == Preset::kPs2);
    for (Preset q : {Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) {
        const Settings w = with_preset(p, q);
        CHECK(!w.ps2_output && !w.ps2_texture_lod && !w.ps2_reflection_map);
    }
    CHECK(from_ini(to_ini(p)).ps2_output && from_ini(to_ini(p)).ps2_texture_lod && from_ini(to_ini(p)).ps2_reflection_map);
    CHECK(!from_ini(to_ini(d)).ps2_output);
    const struct { const char* label; std::uint32_t id; const char* tab; const char* before; } rows[] = {
        {"OUTPUT", 740, "GRAPHICS", "DITHER"}, {"DISTANT TEXTURES", 741, "GRAPHICS", "TEXTURE FILTERING"},
        {"REFLECTION MAP", 742, "CAR", "REFLECTION RESOLUTION"}};
    for (const auto& want : rows) {
        int seen = 0;
        for (const Tab& t : build_content(Settings{}, env_hd(true)).tabs)
            for (std::size_t k = 0; k < t.rows.size(); ++k) {
                const Row& r = t.rows[k];
                if (r.id != want.id) continue;
                ++seen;
                CHECK(r.label == want.label && t.label == want.tab && r.value == 0 && r.values.size() == 2 && k > 0 &&
                      t.rows[k - 1].label == want.before);
                Settings x;
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}));
                CHECK(x.ps2_output == (want.id == 740) && x.ps2_texture_lod == (want.id == 741) && x.ps2_reflection_map == (want.id == 742));
                for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"})
                    CHECK(translate_text(r.description, code) != r.description);
            }
        CHECK(seen == 1);
    }
}

TEST(bloom_level_row) {
    // bloom2: BLOOM is Off / Soft / Standard (row 260), Soft by default; the PS2 preset is Standard (the game's own glow)
    const Settings d{};
    CHECK(d.bloom && d.bloom_level == 1);
    CHECK(with_preset(d, Preset::kPs2).bloom_level == 2 && with_preset(d, Preset::kHigh).bloom_level == 1);
    CHECK(matching_preset(with_preset(d, Preset::kPs2)) == Preset::kPs2);
    CHECK(from_ini("bloom_level = 2\n").bloom_level == 2 && from_ini("bloom_level = 9\n").bloom_level == 1);
    Settings s = d;
    s.bloom_level = 2;
    CHECK(from_ini(to_ini(s)) == s);
    bool found = false;
    for (const auto& t : build_content(d, env_hd(true)).tabs)
        for (const auto& r : t.rows)
            if (r.label == "BLOOM") {
                found = t.label == "EFFECTS" && r.id == 260 && r.value == 1 && r.values.size() == 3;
                Settings x;
                CHECK(apply_edit(x, Edit{r.id, 2, 0, false}) && x.bloom && x.bloom_level == 2);
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && !x.bloom && x.bloom_level == 2);
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.bloom && x.bloom_level == 1);
                Settings off = d;
                off.bloom = false;
                for (const auto& t2 : build_content(off, env_hd(true)).tabs)
                    for (const auto& r2 : t2.rows)
                        if (r2.id == 260) CHECK(r2.value == 0);
            }
    CHECK(found);
}

TEST(skip_hint_row) {
    // mac5 (remaster-features §2): VIDEO SKIP HINT is on by default, in the file, a live toggle on the INTERFACE tab, and
    // no preset touches it
    CHECK(Settings{}.skip_hint);
    Settings s;
    s.skip_hint = false;
    CHECK(from_ini(to_ini(s)) == s);
    CHECK(to_ini(s).find("skip_hint = false") != std::string::npos);
    CHECK(!from_ini("skip_hint = off\n").skip_hint && from_ini("").skip_hint);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) CHECK(!with_preset(s, p).skip_hint);
    bool found = false;
    for (const auto& t : build_content(Settings{}, env_hd(true)).tabs)
        for (const auto& r : t.rows)
            if (r.label == "VIDEO SKIP HINT") {
                found = t.label == "GAME" && r.kind == RowKind::kToggle && !r.disabled && r.value == 1;
                Settings x;
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && !x.skip_hint);
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.skip_hint);
            }
    CHECK(found);
}

TEST(fast_loading_row) {
    // fastload1 (tools/native/fast_load.h): FAST LOADING is on by default, in the file, a live toggle on the DISPLAY tab
    // (WINDOW section, beside PAUSE WHEN UNFOCUSED), and no preset or safe mode touches it
    CHECK(Settings{}.fast_loading);
    Settings s;
    s.fast_loading = false;
    CHECK(from_ini(to_ini(s)) == s);
    CHECK(to_ini(s).find("fast_loading = false") != std::string::npos);
    CHECK(!from_ini("fast_loading = off\n").fast_loading && from_ini("").fast_loading);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) CHECK(!with_preset(s, p).fast_loading);
    CHECK(!safe_settings(s).fast_loading && safe_settings(Settings{}).fast_loading);
    bool found = false;
    for (const auto& t : build_content(Settings{}, env_hd(true)).tabs)
        for (const auto& r : t.rows)
            if (r.label == "FAST LOADING") {
                found = t.label == "GAME" && r.kind == RowKind::kToggle && !r.disabled && r.value == 1;
                Settings x;
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && !x.fast_loading);
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.fast_loading);
            }
    CHECK(found);
}

TEST(button_prompts_row) {
    // mac5 (remaster-features §3): BUTTON PROMPTS is Auto by default, in the file (0-5), a live choice on GAME > INTERFACE
    // and no preset touches it
    CHECK(Settings{}.button_prompts == 0);
    Settings s;
    s.button_prompts = 2;
    CHECK(from_ini(to_ini(s)) == s);
    CHECK(to_ini(s).find("button_prompts = 2") != std::string::npos);
    CHECK(from_ini("button_prompts = 9\n").button_prompts == 0 && from_ini("button_prompts = 5\n").button_prompts == 5);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) CHECK(with_preset(s, p).button_prompts == 2);
    bool found = false;
    for (const auto& t : build_content(Settings{}, env_hd(true)).tabs)
        for (const auto& r : t.rows)
            if (r.label == "BUTTON PROMPTS") {
                found = t.label == "GAME" && r.kind == RowKind::kChoice && !r.disabled && r.value == 0 && r.values.size() == 7 &&
                        r.values[1] == "PlayStation" && r.values[2] == "PS4 / PS5" && r.values[3] == "Xbox" && r.values[6] == "Keyboard";
                // the page lists PS4 / PS5 beside PlayStation; the ini keeps its values (PS4 / PS5 = 6, Xbox = 2)
                Settings x;
                CHECK(apply_edit(x, Edit{r.id, 3, 0, false}) && x.button_prompts == 2);
                CHECK(apply_edit(x, Edit{r.id, 2, 0, false}) && x.button_prompts == 6);
            }
    CHECK(found);
    Settings m;
    m.button_prompts = 6;
    CHECK(from_ini(to_ini(m)).button_prompts == 6);
    for (const auto& t : build_content(m, env_hd(true)).tabs)
        for (const auto& r : t.rows)
            if (r.label == "BUTTON PROMPTS") CHECK(r.value == 2);
}

TEST(menu_edits_tabs_and_close) {
    Settings s;
    Menu m;
    m.open(1);   // settingsui: GRAPHICS, QUALITY PRESET its first row
    Input idle;
    const Content c0 = build_content(s, Env{});
    CHECK(m.update(c0, idle).edits.empty());
    // the opening press is ignored until released: confirm held at open does nothing
    Input held;
    held.confirm = true;
    CHECK(m.update(c0, held).edits.empty());
    // right on the preset row (focused first): High -> Ultra
    Input right;
    right.right = true;
    Frame f = m.update(c0, right);
    CHECK(f.edits.size() == 1);
    for (const Edit& e : f.edits) apply_edit(s, e);
    CHECK(matching_preset(s) == Preset::kUltra);
    // held: the next step comes after the repeat delay, in the caller's time
    CHECK(m.update(build_content(s, Env{}), right).edits.empty());
    Input r2 = right;
    r2.seconds = 0.4f;
    CHECK(m.update(build_content(s, Env{}), r2).edits.size() == 1);   // Ultra -> Custom
    m.update(build_content(s, Env{}), idle);
    // next tab: EFFECTS, focus on its first selectable row
    Input next;
    next.next_tab = true;
    m.update(build_content(s, Env{}), next);
    CHECK(m.tab() == 2);
    m.update(build_content(s, Env{}), idle);
    Input back;
    back.back = true;
    CHECK(m.update(build_content(s, Env{}), back).close);
}

// online-det follow-up: an offscreen shot sets the animation clock from the shot's poll, so the page it draws must
// not depend on how the host's frames split the time before it (the focused row's pulse)
TEST(menu_set_clock_makes_the_picture_independent_of_frame_timing) {
    const Content c = build_content(Settings{}, Env{});
    Menu a, b;
    a.open(1);
    b.open(1);
    Input in;
    in.seconds = 1.0f;
    a.update(c, in);
    in.seconds = 0.37f;
    b.update(c, in);
    in.seconds = 0.91f;
    b.update(c, in);
    auto same = [](const std::vector<Item>& x, const std::vector<Item>& y) {
        if (x.size() != y.size()) return false;
        for (std::size_t i = 0; i < x.size(); ++i)
            if (x[i].kind != y[i].kind || x[i].flags != y[i].flags || x[i].x != y[i].x || x[i].y != y[i].y ||
                x[i].w != y[i].w || x[i].h != y[i].h || x[i].colour != y[i].colour || x[i].text != y[i].text)
                return false;
        return true;
    };
    CHECK(!same(a.items("f", "a", nullptr), b.items("f", "a", nullptr)));   // the pulse differs at 1.00 s and 1.28 s
    a.set_clock(10400.0f / 60.0f);
    b.set_clock(10400.0f / 60.0f);
    CHECK(same(a.items("f", "a", nullptr), b.items("f", "a", nullptr)));
}

TEST(menu_items_inside_the_picture) {
    Menu m;
    m.open(2);
    Input in;
    in.seconds = 1.0f;
    m.update(build_content(Settings{}, env_hd(true)), in);
    const auto items = m.items("fonts", "art", nullptr);
    CHECK(items.size() > 50);
    CHECK(items.front().kind == ItemKind::kFontDirectory);
    bool title = false;
    for (const Item& i : items) {
        if (i.kind == ItemKind::kFontDirectory) continue;
        CHECK(i.x >= -1 && i.y >= -1 && i.x + i.w <= 641 && i.y + i.h <= 449);
        if (i.kind == ItemKind::kText && i.text == "SETTINGS") title = true;
        if (i.kind == ItemKind::kImage) CHECK(i.text.rfind("art/", 0) == 0);
    }
    CHECK(title);
}

// ---- the menu model's rules (docs/specs/settings-page.md §2), positions found through items()

namespace {

Row mrow(std::uint32_t id, RowKind kind, std::string label, std::size_t n = 0, std::size_t value = 0, bool disabled = false) {
    Row r;
    r.id = id;
    r.kind = kind;
    r.label = std::move(label);
    if (kind == RowKind::kToggle) r.values = {"Off", "On"};
    if (kind == RowKind::kChoice)
        for (std::size_t k = 0; k < n; ++k) r.values.push_back("V" + std::to_string(k));
    if (kind == RowKind::kSlider) {
        r.levels = n;
        r.level_text = std::to_string(value);
    }
    if (kind == RowKind::kAction) r.values = {"Go"};
    r.value = value;
    r.disabled = disabled;
    r.description = r.label + " description";
    return r;
}
// Tab A: a section, a toggle (off), a choice (3 values, at 1), a slider (5 levels, at 2), an action, a disabled choice;
// tab B: 24 rows, a section before every 6th; tab C: one toggle.
Content mcontent() {
    Content c;
    Tab a{"TAB-A", {}};
    a.rows.push_back(mrow(900, RowKind::kSection, "SECTION A"));
    a.rows.push_back(mrow(1, RowKind::kToggle, "TOGGLE"));
    a.rows.push_back(mrow(2, RowKind::kChoice, "CHOICE", 3, 1));
    a.rows.push_back(mrow(3, RowKind::kSlider, "SLIDER", 5, 2));
    a.rows.push_back(mrow(4, RowKind::kAction, "ACTION"));
    a.rows.push_back(mrow(5, RowKind::kChoice, "DISABLED", 3, 1, true));
    c.tabs.push_back(a);
    Tab b{"TAB-B", {}};
    for (std::uint32_t k = 0; k < 24; ++k)
        b.rows.push_back(k % 6 == 0 ? mrow(1000 + k, RowKind::kSection, "HEAD " + std::to_string(k))
                                    : mrow(100 + k, RowKind::kToggle, "ROW " + std::to_string(k)));
    c.tabs.push_back(b);
    Tab t{"TAB-C", {}};
    t.rows.push_back(mrow(50, RowKind::kToggle, "ONLY"));
    c.tabs.push_back(t);
    return c;
}
const Row& focused(const Menu& m, const Content& c) { return c.tabs[m.tab()].rows[m.focus()]; }
Input pressed(bool Input::*b, float seconds = 1.0f / 60.0f) {
    Input in;
    in.*b = true;
    in.seconds = seconds;
    return in;
}
// a fresh menu on mcontent(), past the opening press, focus on `id` of tab `tab`
Menu mopen(const Content& c, std::size_t tab = 0) {
    Menu m;
    m.open(tab);
    m.update(c, Input{});
    return m;
}
const Item* text_item(const std::vector<Item>& items, const std::string& text) {
    for (const Item& i : items)
        if (i.kind == ItemKind::kText && i.text == text) return &i;
    return nullptr;
}
std::vector<std::string> shown_rows(const Menu& m, const Content& c) {
    std::vector<std::string> o;
    const auto items = m.items("", "", nullptr);
    for (const Row& r : c.tabs[m.tab()].rows)
        if (text_item(items, r.label)) o.push_back(r.label);
    return o;
}
// The arrow images on the row whose label is `label` (left, right)
std::pair<const Item*, const Item*> arrows(const std::vector<Item>& items, const std::string& label) {
    const Item* l = text_item(items, label);
    const Item* a = nullptr;
    const Item* b = nullptr;
    for (const Item& i : items)
        if (l && i.kind == ItemKind::kImage && i.y < l->y + l->h && i.y + i.h > l->y) {
            if (i.text.find("left") != std::string::npos) a = &i;
            if (i.text.find("right") != std::string::npos) b = &i;
        }
    return {a, b};
}
Input click_at(float x, float y) {
    Input in;
    in.pointer = std::array<float, 2>{x, y};
    in.pointer_moved = true;
    in.click = in.click_held = true;
    return in;
}

}  // namespace

TEST(menu_pointer) {
    // a click on the centre of the third tab's label (EFFECTS) selects it
    Menu m;
    m.open();
    const Content c = build_content(Settings{}, Env{});
    m.update(c, Input{});
    const auto items = m.items("", "", nullptr);
    const Item* t = text_item(items, "EFFECTS");
    CHECK(t != nullptr);
    if (!t) return;
    m.update(c, click_at(t->x + t->w * 0.5f, t->y + t->h * 0.5f));
    CHECK(m.tab() == 2);
}

TEST(menu_opening_press_and_edges) {
    const Content c = mcontent();
    Menu m;
    m.open();
    Input held = pressed(&Input::confirm);
    held.back = true;
    CHECK(m.update(c, held).edits.empty());   // the press that opened the page: not an edge
    CHECK(!m.update(c, held).close);
    CHECK(focused(m, c).id == 1);              // the first selectable row (the section skipped)
    CHECK(m.update(c, Input{}).edits.empty()); // released
    Frame f = m.update(c, pressed(&Input::confirm));
    CHECK(f.edits.size() == 1 && f.edits[0].id == 1 && f.edits[0].value == 1 && !f.edits[0].action);   // the toggle flips
    CHECK(m.update(c, pressed(&Input::confirm)).edits.empty());   // held: an edge only
    // a direction held as the page opens acts only after its release
    Menu d;
    d.open();
    CHECK(d.update(c, pressed(&Input::down)).edits.empty() && focused(d, c).id == 1);
    d.update(c, Input{});
    d.update(c, pressed(&Input::down));
    CHECK(focused(d, c).id == 2);
    // back closes, and nothing else happens in that poll
    Input bd = pressed(&Input::back);
    bd.down = true;
    d.update(c, Input{});
    Frame b = d.update(c, bd);
    CHECK(b.close && b.edits.empty() && focused(d, c).id == 2);
}

TEST(menu_hold_repeat) {
    const Content c = mcontent();
    Menu m = mopen(c);
    m.update(c, pressed(&Input::down));
    m.update(c, Input{});
    m.update(c, pressed(&Input::down));
    m.update(c, Input{});
    CHECK(focused(m, c).id == 3);   // the slider at 2 of 0..4
    // right: at once, then nothing before 0.35 s held, then one step every 0.07 s (the content stays at 2: the caller
    // applies no edit here, so each step is 2 -> 3)
    CHECK(m.update(c, pressed(&Input::right)).edits.size() == 1);
    CHECK(m.update(c, pressed(&Input::right, 0.30f)).edits.empty());
    CHECK(m.update(c, pressed(&Input::right, 0.04f)).edits.empty());   // 0.34 s held
    Frame f = m.update(c, pressed(&Input::right, 0.02f));             // 0.36
    CHECK(f.edits.size() == 1 && f.edits[0].direction == 1 && f.edits[0].value == 3);
    CHECK(m.update(c, pressed(&Input::right, 0.04f)).edits.empty());   // 0.40 (the next step at 0.42)
    CHECK(m.update(c, pressed(&Input::right, 0.03f)).edits.size() == 1);   // 0.43
    CHECK(m.update(c, pressed(&Input::right, 0.03f)).edits.empty());       // 0.46 (next at 0.49)
    CHECK(m.update(c, pressed(&Input::right, 0.04f)).edits.size() == 1);   // 0.50
    // a long poll is still one step at most
    Menu s = mopen(c);
    for (int k = 0; k < 2; ++k) { s.update(c, pressed(&Input::down)); s.update(c, Input{}); }
    CHECK(s.update(c, pressed(&Input::left)).edits.size() == 1);         // 2 -> 1
    Frame one = s.update(c, pressed(&Input::left, 1.0f));               // a whole second in one poll: one step
    CHECK(one.edits.size() == 1 && one.edits[0].value == 1);
    CHECK(s.update(c, pressed(&Input::left, 1.0f)).edits.size() == 1);
    Content zero = c;                                                    // at 0: nothing at the end (no wrap)
    zero.tabs[0].rows[3].value = 0;
    CHECK(s.update(zero, pressed(&Input::left, 1.0f)).edits.empty());
    // left and right together: neither
    Menu lr = mopen(c);
    Input both = pressed(&Input::left);
    both.right = true;
    for (int k = 0; k < 2; ++k) { lr.update(c, pressed(&Input::down)); lr.update(c, Input{}); }
    CHECK(lr.update(c, both).edits.empty());
    CHECK(lr.update(c, both).edits.empty());
}

// devnav1: PageUp / PageDown move by sections (a long tab: DEVELOPER); up / down held go faster after 1.5 s and 3 s
TEST(menu_sections_and_long_holds) {
    const Content c = mcontent();
    Menu m = mopen(c, 1);   // TAB-B: headings at 0, 6, 12, 18
    CHECK(focused(m, c).id == 101);
    auto tap = [&](bool Input::*b) {
        m.update(c, pressed(b));
        m.update(c, Input{});
        return focused(m, c).id;
    };
    CHECK(tap(&Input::next_section) == 107);
    CHECK(tap(&Input::next_section) == 113);
    CHECK(tap(&Input::down) == 114);
    CHECK(tap(&Input::previous_section) == 113);   // the section's first row
    CHECK(tap(&Input::previous_section) == 107);   // then the one before
    CHECK(tap(&Input::next_section) == 113);
    CHECK(tap(&Input::next_section) == 119);
    CHECK(tap(&Input::next_section) == 123);        // no section after: the last row
    CHECK(tap(&Input::next_section) == 123);
    CHECK(tap(&Input::previous_section) == 119);
    for (int k = 0; k < 4; ++k) tap(&Input::previous_section);
    CHECK(focused(m, c).id == 101);                 // the first row at most
    // a tab without sections: a window of rows
    Content flat;
    Tab t{"FLAT", {}};
    for (std::uint32_t k = 0; k < 40; ++k) t.rows.push_back(mrow(200 + k, RowKind::kToggle, "R" + std::to_string(k)));
    flat.tabs.push_back(t);
    Menu f = mopen(flat);
    f.update(flat, pressed(&Input::next_section));
    CHECK(focused(f, flat).id == 200 + 10);   // the window: 10 rows (menu.cpp kVisible)
    // down held 4 s at 60 polls a second: 1 + (1.5 - 0.35) / 0.07 steps by 1.5 s, then every 0.035 s, then every poll
    Content tall;
    Tab l{"TALL", {}};
    for (std::uint32_t k = 0; k < 1000; ++k) l.rows.push_back(mrow(k + 1, RowKind::kToggle, "R"));
    tall.tabs.push_back(l);
    Menu h = mopen(tall);
    int steps_at_1_5 = 0, steps_at_3 = 0;
    for (int p = 0; p < 240; ++p) {
        h.update(tall, pressed(&Input::down));
        const int at = int(h.focus());
        if (p == 89) steps_at_1_5 = at;
        if (p == 179) steps_at_3 = at;
    }
    const int end = int(h.focus());
    CHECK(steps_at_1_5 >= 16 && steps_at_1_5 <= 18);           // the normal rate first
    CHECK(steps_at_3 - steps_at_1_5 >= 40 && steps_at_3 - steps_at_1_5 <= 46);   // x2
    CHECK(end - steps_at_3 >= 59 && end - steps_at_3 <= 60);   // every poll
    // left / right (values) never speed up
    Menu v = mopen(c);
    for (int k = 0; k < 2; ++k) { v.update(c, pressed(&Input::down)); v.update(c, Input{}); }
    int edits = 0;
    for (int p = 0; p < 240; ++p) edits += int(v.update(c, pressed(&Input::right)).edits.size());
    CHECK(edits >= 52 && edits <= 54);   // 1 + (4 - 0.35) / 0.07
}

TEST(menu_popup) {
    Content c = mcontent();
    Content p = c;
    p.popup = "WORKING...";
    Menu m = mopen(c);
    CHECK(m.update(p, pressed(&Input::confirm)).edits.empty());   // nothing acts while the popup shows
    CHECK(!m.update(p, pressed(&Input::back)).close);
    // the popup is drawn over the page
    CHECK(text_item(m.items("", "", nullptr), "WORKING...") != nullptr);
    // a press held across the popup does not act when it closes
    Input r = pressed(&Input::down);
    m.update(p, r);
    CHECK(m.update(c, r).edits.empty() && focused(m, c).id == 1);
    Input cb = pressed(&Input::confirm);
    m.update(p, cb);
    CHECK(m.update(c, cb).edits.empty());
    m.update(c, Input{});
    CHECK(m.update(c, pressed(&Input::confirm)).edits.size() == 1);   // a new press does
}

TEST(menu_focus_tabs_and_ends) {
    const Content c = mcontent();
    Menu m = mopen(c);
    m.update(c, pressed(&Input::up));   // already the first selectable row: no wrap
    m.update(c, Input{});
    CHECK(focused(m, c).id == 1);
    for (int k = 0; k < 8; ++k) { m.update(c, pressed(&Input::down)); m.update(c, Input{}); }
    CHECK(focused(m, c).id == 5);       // the disabled row is selectable, and the last: no wrap
    // disabled: nothing changes it
    CHECK(m.update(c, pressed(&Input::right)).edits.empty());
    m.update(c, Input{});
    CHECK(m.update(c, pressed(&Input::confirm)).edits.empty());
    m.update(c, Input{});
    // tabs: no wrap at either end; a tab move does nothing else in that poll
    m.update(c, pressed(&Input::previous_tab));
    m.update(c, Input{});
    CHECK(m.tab() == 0);
    Input nt = pressed(&Input::next_tab);
    nt.confirm = true;
    CHECK(m.update(c, nt).edits.empty() && m.tab() == 1);
    CHECK(focused(m, c).id == 101);     // the first selectable row of a tab not visited
    m.update(c, Input{});
    m.update(c, pressed(&Input::down));
    m.update(c, Input{});
    CHECK(focused(m, c).id == 102);
    m.update(c, pressed(&Input::next_tab));
    m.update(c, Input{});
    m.update(c, pressed(&Input::next_tab));   // the last tab: stays
    m.update(c, Input{});
    CHECK(m.tab() == 2);
    // each tab remembers its row while the page is open
    m.update(c, pressed(&Input::previous_tab));
    m.update(c, Input{});
    CHECK(m.tab() == 1 && focused(m, c).id == 102);
    m.update(c, pressed(&Input::previous_tab));
    m.update(c, Input{});
    CHECK(m.tab() == 0 && focused(m, c).id == 5);
    // open forgets
    m.open(1);
    m.update(c, Input{});
    CHECK(m.tab() == 1 && focused(m, c).id == 101);
    // a tab index past the content resets to tab 0
    Menu z;
    z.open(9);
    z.update(c, Input{});
    CHECK(z.tab() == 0);
}

TEST(menu_actions_and_values) {
    const Content c = mcontent();
    Menu m = mopen(c);
    for (int k = 0; k < 3; ++k) { m.update(c, pressed(&Input::down)); m.update(c, Input{}); }
    CHECK(focused(m, c).id == 4);
    Frame f = m.update(c, pressed(&Input::left));
    CHECK(f.edits.size() == 1 && f.edits[0].action && f.edits[0].direction == -1 && f.edits[0].id == 4);
    m.update(c, Input{});
    f = m.update(c, pressed(&Input::confirm));
    CHECK(f.edits.size() == 1 && f.edits[0].action && f.edits[0].direction == 0);
    // the toggle: left at Off does nothing, right turns it on, right again (On) nothing
    Menu t = mopen(c);
    CHECK(t.update(c, pressed(&Input::left)).edits.empty());
    t.update(c, Input{});
    f = t.update(c, pressed(&Input::right));
    CHECK(f.edits.size() == 1 && f.edits[0].value == 1);
    Content on = c;
    on.tabs[0].rows[1].value = 1;
    t.update(on, Input{});
    CHECK(t.update(on, pressed(&Input::right)).edits.empty());
    // the choice: steps within 0..2, no wrap
    Menu ch = mopen(c);
    ch.update(c, pressed(&Input::down));
    ch.update(c, Input{});
    f = ch.update(c, pressed(&Input::right));
    CHECK(f.edits.size() == 1 && f.edits[0].id == 2 && f.edits[0].value == 2);
    Content at2 = c;
    at2.tabs[0].rows[2].value = 2;
    ch.update(at2, Input{});
    CHECK(ch.update(at2, pressed(&Input::right)).edits.empty());
}

TEST(menu_focus_kept_by_row_id) {
    Content c = mcontent();
    Menu m = mopen(c);
    for (int k = 0; k < 2; ++k) { m.update(c, pressed(&Input::down)); m.update(c, Input{}); }
    CHECK(focused(m, c).id == 3);
    Content more = c;   // a row appears above it: the focus stays on the slider
    more.tabs[0].rows.insert(more.tabs[0].rows.begin() + 1, mrow(7, RowKind::kToggle, "NEW"));
    m.update(more, Input{});
    CHECK(m.focus() == 4 && focused(m, more).id == 3);
    Content less = c;   // the focused row disappears: the first selectable row
    less.tabs[0].rows.erase(less.tabs[0].rows.begin() + 3);
    m.update(less, Input{});
    CHECK(focused(m, less).id == 1);
}

TEST(menu_scroll_window) {
    const Content c = mcontent();
    Menu m = mopen(c, 1);
    std::vector<std::string> s = shown_rows(m, c);
    CHECK(!s.empty() && s.front() == "HEAD 0" && s.size() < 24);
    const std::size_t window = s.size();
    const auto has = [](const std::vector<Item>& items, const char* name) {
        for (const Item& i : items)
            if (i.kind == ItemKind::kImage && i.text.find(name) != std::string::npos) return true;
        return false;
    };
    CHECK(has(m.items("", "", nullptr), "arrow-down") && !has(m.items("", "", nullptr), "arrow-up"));
    // down to the last row: the focus always in the window, which ends at the last row
    for (int k = 0; k < 30; ++k) {
        m.update(c, pressed(&Input::down));
        m.update(c, Input{});
        const std::vector<std::string> v = shown_rows(m, c);
        CHECK(std::find(v.begin(), v.end(), focused(m, c).label) != v.end());
    }
    CHECK(focused(m, c).id == 123);
    s = shown_rows(m, c);
    CHECK(s.size() == window && s.back() == "ROW 23");
    CHECK(has(m.items("", "", nullptr), "arrow-up") && !has(m.items("", "", nullptr), "arrow-down"));
    // up to the top: entering a row just below its section header shows the header too
    for (int k = 0; k < 30; ++k) {
        m.update(c, pressed(&Input::up));
        m.update(c, Input{});
        const Row& r = focused(m, c);
        const std::vector<std::string> v = shown_rows(m, c);
        CHECK(std::find(v.begin(), v.end(), r.label) != v.end());
        if (r.id == 113) CHECK(v.front() == "HEAD 12");
    }
    CHECK(focused(m, c).id == 101 && shown_rows(m, c).front() == "HEAD 0");
    // the wheel: down one step scrolls one row, clamped at the end; the focus follows into the window
    Input w;
    w.pointer = std::array<float, 2>{320.0f, 200.0f};
    w.wheel = -1;
    m.update(c, w);
    CHECK(shown_rows(m, c).front() == "ROW 1");
    w.wheel = -100;
    m.update(c, w);
    s = shown_rows(m, c);
    CHECK(s.back() == "ROW 23" && std::find(s.begin(), s.end(), focused(m, c).label) != s.end());
    w.wheel = 100;
    m.update(c, w);
    CHECK(shown_rows(m, c).front() == "HEAD 0");
    // a click on the down arrow scrolls one row
    const auto items = m.items("", "", nullptr);
    for (const Item& i : items)
        if (i.kind == ItemKind::kImage && i.text.find("arrow-down") != std::string::npos) m.update(c, click_at(i.x + i.w * 0.5f, i.y + i.h * 0.5f));
    CHECK(shown_rows(m, c).front() == "ROW 1");
}

TEST(menu_pointer_rows_and_controls) {
    const Content c = mcontent();
    Menu m = mopen(c);
    auto items = m.items("", "", nullptr);
    // hovering a row focuses it; a section row ignores the pointer
    const Item* choice = text_item(items, "CHOICE");
    const Item* section = text_item(items, "SECTION A");
    CHECK(choice && section);
    if (!choice || !section) return;
    Input hover;
    hover.pointer = std::array<float, 2>{choice->x + 4, choice->y + choice->h * 0.5f};
    hover.pointer_moved = true;
    CHECK(m.update(c, hover).edits.empty() && focused(m, c).id == 2);
    hover.pointer = std::array<float, 2>{section->x + 4, section->y + section->h * 0.5f};
    m.update(c, hover);
    CHECK(focused(m, c).id == 2);
    // the choice's arrows step it
    auto [l, r] = arrows(items, "CHOICE");
    CHECK(l && r);
    if (!l || !r) return;
    Frame f = m.update(c, click_at(r->x + r->w * 0.5f, r->y + r->h * 0.5f));
    CHECK(f.edits.size() == 1 && f.edits[0].id == 2 && f.edits[0].value == 2);
    m.update(c, Input{});
    f = m.update(c, click_at(l->x + l->w * 0.5f, l->y + l->h * 0.5f));
    CHECK(f.edits.size() == 1 && f.edits[0].value == 0);
    // the toggle's control flips it (a click on another row focuses that row first)
    const Item* toggle = text_item(items, "TOGGLE");
    CHECK(toggle != nullptr);
    m.update(c, Input{});
    f = m.update(c, click_at(r->x - 4, toggle->y + toggle->h * 0.5f));
    CHECK(focused(m, c).id == 1 && f.edits.size() == 1 && f.edits[0].id == 1 && f.edits[0].value == 1);
    // the disabled row: a click focuses it and changes nothing
    const Item* dis = text_item(items, "DISABLED");
    auto [dl, dr] = arrows(items, "DISABLED");
    CHECK(dis && dr);
    if (dr) {
        m.update(c, Input{});
        f = m.update(c, click_at(dr->x + dr->w * 0.5f, dr->y + dr->h * 0.5f));
        CHECK(f.edits.empty() && focused(m, c).id == 5);
    }
    // the action's button activates it
    const Item* act = text_item(items, "Go");
    CHECK(act != nullptr);
    if (act) {
        m.update(c, Input{});
        f = m.update(c, click_at(act->x + act->w * 0.5f, act->y + act->h * 0.5f));
        CHECK(f.edits.size() == 1 && f.edits[0].id == 4 && f.edits[0].action);
    }
}

TEST(menu_slider_drag) {
    const Content c = mcontent();
    Menu m = mopen(c);
    const auto items = m.items("", "", nullptr);
    auto [l, r] = arrows(items, "SLIDER");
    CHECK(l && r);
    if (!l || !r) return;
    // the bar lies between the arrows: a click at its left end sets level 0 and starts a drag
    const float y = l->y + l->h * 0.5f;
    const float x0 = l->x + l->w + 12, x1 = r->x - 12;
    Frame f = m.update(c, click_at(x0, y));
    CHECK(f.edits.size() == 1 && f.edits[0].id == 3 && f.edits[0].value == 0);
    // held and moved: the nearest level under the pointer, even off the row
    Input drag;
    drag.pointer = std::array<float, 2>{x1 + 40, y + 60};
    drag.pointer_moved = true;
    drag.click_held = true;
    f = m.update(c, drag);
    CHECK(f.edits.size() == 1 && f.edits[0].value == 4 && focused(m, c).id == 3);
    drag.pointer = std::array<float, 2>{x0 + 0.25f * (x1 - x0), y + 60};   // (the content stays at 2)
    f = m.update(c, drag);
    CHECK(f.edits.size() == 1 && f.edits[0].value == 1);
    // released: the drag ends (moving no longer sets it; it hovers instead)
    Input up;
    up.pointer = std::array<float, 2>{x1, y};
    up.pointer_moved = true;
    CHECK(m.update(c, up).edits.empty());
    drag.pointer = std::array<float, 2>{x0, y};
    CHECK(m.update(c, drag).edits.empty());
    // no pointer this poll ends a drag too
    m.update(c, click_at(x1, y));
    Input none;
    none.click_held = true;
    m.update(c, none);
    drag.pointer = std::array<float, 2>{x0, y};
    CHECK(m.update(c, drag).edits.empty());
}

TEST(menu_animation_is_a_function_of_the_polls) {
    // the same polls give the same items, and once settled every item stays in the picture
    const Content c = build_content(Settings{}, env_hd(true));
    Menu a, b;
    a.open(1);
    b.open(1);
    for (int k = 0; k < 20; ++k) {
        Input in;
        in.seconds = 0.013f * float(k % 3 + 1);
        in.next_tab = k == 10;
        a.update(c, in);
        b.update(c, in);
        const auto ia = a.items("", "", nullptr), ib = b.items("", "", nullptr);
        CHECK(ia.size() == ib.size());
        for (std::size_t i = 0; i < std::min(ia.size(), ib.size()); ++i)
            CHECK(ia[i].x == ib[i].x && ia[i].y == ib[i].y && ia[i].colour == ib[i].colour && ia[i].text == ib[i].text);
        for (const Item& i : ia)
            if (i.kind != ItemKind::kFontDirectory) CHECK(i.x >= -1 && i.y >= -1 && i.x + i.w <= 641 && i.y + i.h <= 449);
    }
}

TEST(safe_mode_guard_policy) {
    // hostfix: safe mode asked for turns the guest RAM guards off; the automatic one keeps them on unless the previous
    // run's log shows a guest memory overrun (its crash line, or its own guards-off line for that reason)
    StartDecision asked = start_run(clean_end(), true), autom, none = start_run(clean_end(), false);
    autom.safe = true;
    CHECK(safe_mode_guards_off(asked, false) == "safe mode" && safe_mode_guards_off(asked, true) == "safe mode");
    CHECK(safe_mode_guards_off(autom, false).empty());
    CHECK(safe_mode_guards_off(autom, true) == "safe mode after a guest memory overrun");
    CHECK(safe_mode_guards_off(none, true).empty());
    const std::string a = "build/test_guard_log_a.log", b = "build/test_guard_log_b.log", c = "build/test_guard_log_c.log";
    std::ofstream(a) << "native_play: guest RAM guards: 4096 MB each, scratchpad 64 KB\ncrash: SIGSEGV at 0x0\n";
    std::ofstream(b) << "native_play: started\ncrash: guest memory overrun: host address 0x7f0000000000 is 0x10 bytes past the end of guest RAM\n";
    std::ofstream(c) << "native_play: guest RAM guards: off (safe mode after a guest memory overrun)\ncrash: SIGSEGV at 0x0\n";
    CHECK(!log_shows_guard_overrun(a) && log_shows_guard_overrun(b) && log_shows_guard_overrun(c));
    CHECK(!log_shows_guard_overrun("build/no-such-run.log"));
    std::remove(a.c_str()); std::remove(b.c_str()); std::remove(c.c_str());
}

TEST(safe_mode_after_two_unclean_runs) {
    // mac5 (remaster-features §8): a run that never reached its clean end counts; two in a row start in safe mode
    RunState st;                                   // first start ever
    StartDecision d = start_run(st, false);
    CHECK(d.now.running && d.now.unclean == 0 && !d.safe);
    d = start_run(d.now, false);                   // the run before crashed
    CHECK(d.now.unclean == 1 && !d.safe);
    d = start_run(d.now, false);                   // and the next one too
    CHECK(d.now.unclean == 2 && d.safe && !d.forced);
    d = start_run(clean_end(), false);             // a clean end clears the count
    CHECK(d.now.unclean == 0 && !d.safe);
    d = start_run(clean_end(), true);              // --safe-mode
    CHECK(d.safe && d.forced && d.now.unclean == 0);
    // the file round trip; junk keeps the defaults
    RunState r; r.running = true; r.unclean = 3;
    CHECK(run_state_from_ini(run_state_to_ini(r)) == r);
    CHECK(run_state_from_ini("running = 7\nunclean = x\n") == RunState{});
    const std::string path = "build/test_run_state.ini";
    CHECK(save_run_state(path, r) && load_run_state(path) == r);
    CHECK(save_run_state(path, clean_end()) && load_run_state(path) == RunState{});
    CHECK(load_run_state("build/no-such-run-state.ini") == RunState{});
}

TEST(safe_settings_lower_display_and_quality_only) {
    Settings u{};
    u.fullscreen = true; u.msaa = 8; u.hd_textures = true; u.fov = 100; u.button_prompts = 2; u.fps_view = 2; u.frame_cap = 240;
    const Settings s = safe_settings(u);
    CHECK(s.msaa == 1 && !s.hd_textures && !s.fullscreen && s.vsync && s.frame_cap == 0 && s.filter == Filter::kBilinear);
    CHECK(!s.motion_blur && !s.specular);                                 // the Low preset's effects
    CHECK(s.fov == 100 && s.button_prompts == 2 && s.fps_view == 2);         // camera and interface kept
    CHECK(s.latency == 0 && s.lead == -1 && s.frames_in_flight == -1);    // latency back to auto
}

TEST(hd_pack_folder_in_the_ini) {
    // mac5: the HD pack folder chosen on the page / in the launcher: a path with spaces survives the ini
    Settings s{};
    s.hd_pack_dir = "C:/Users/Some One/PCSX2/textures/SLUS-21050";
    const Settings b = from_ini(to_ini(s));
    CHECK(b.hd_pack_dir == s.hd_pack_dir && b == s);
    CHECK(from_ini(to_ini(Settings{})).hd_pack_dir.empty());
    // the QUALITY tab: choose, and remove only when one is chosen
    auto has = [](const Content& c, std::uint32_t id) {
        for (const Tab& t : c.tabs) for (const Row& r : t.rows) if (r.id == id) return true;
        return false;
    };
    CHECK(has(build_content(Settings{}, Env{}), kActionChooseHdPack) && !has(build_content(Settings{}, Env{}), kActionClearHdPack));
    CHECK(has(build_content(s, Env{}), kActionClearHdPack));
}

TEST(xbox_textures_row_and_ini) {
    // xboximport (1.3.0): XBOX TEXTURES, off by default, in the ini; the row (id 383) only with an import there, and
    // HD TEXTURES with it (the import is switched by it too) even with no folder chosen
    CHECK(!Settings{}.xbox_textures);
    Settings s{};
    s.xbox_textures = true;
    const Settings b = from_ini(to_ini(s));
    CHECK(b.xbox_textures && b == s);
    auto row = [](const Content& c, const char* label) -> const Row* {
        for (const Tab& t : c.tabs) for (const Row& r : t.rows) if (r.label == label) return &r;
        return nullptr;
    };
    CHECK(!row(build_content(Settings{}, Env{}), "XBOX TEXTURES") && !row(build_content(Settings{}, Env{}), "HD TEXTURES"));
    Env env{};
    env.xbox_textures = true;
    const Content c = build_content(Settings{}, env);
    const Row* r = row(c, "XBOX TEXTURES");
    CHECK(r && r->id == 383 && r->value == 0 && row(c, "HD TEXTURES"));
    Settings t{};
    Edit e;
    e.id = 383;
    e.value = 1;
    CHECK(apply_edit(t, e) && t.xbox_textures);
    CHECK(!safe_settings(s).hd_textures);   // safe mode: no pack, the import's neither
}

TEST(music_folder_and_playlist) {
    // the custom soundtrack (remaster-features §6): the folder survives the ini, the mode is 0..2, default EA Trax only
    CHECK(Settings{}.playlist_mode == 0 && Settings{}.music_folder.empty());
    Settings s{};
    s.music_folder = "D:/My Music/Punk = Rock";
    s.playlist_mode = 2;
    const Settings b = from_ini(to_ini(s));
    CHECK(b.music_folder == s.music_folder && b.playlist_mode == 2 && b == s);
    std::vector<std::string> w;
    CHECK(from_ini("playlist_mode = 3\n", &w).playlist_mode == 0 && !w.empty());
    // the MUSIC section (INTERFACE tab) only for a host that plays the folder (native_play; not the launcher), and no
    // seventh tab (the tab bar's width)
    auto tab = [](const Content& c) -> const Tab* {
        for (const Tab& t : c.tabs)
            for (const Row& r : t.rows)
                if (r.id == kActionChooseMusic) return &t;
        return nullptr;
    };
    CHECK(tab(build_content(Settings{}, Env{})) == nullptr);
    {
        Env both;
        both.music = true;
        both.profile = 1;
        CHECK(build_content(Settings{}, both).tabs.size() == 10);
    }
    Env e;
    e.music = true;
    const Content c = build_content(s, e);
    const Tab* t = tab(c);
    CHECK(t != nullptr);
    if (!t) return;
    bool pick = false, clear = false, mode = false;
    for (const Row& r : t->rows) {
        if (r.id == kActionChooseMusic) pick = r.kind == RowKind::kAction && !r.disabled && r.values[0] == "Punk = Rock";
        if (r.id == kActionClearMusic) clear = !r.disabled;
        if (r.label == "PLAYLIST") {
            mode = r.kind == RowKind::kChoice && r.values.size() == 3 && r.value == 2;
            Settings x;
            CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.playlist_mode == 1);
        }
    }
    CHECK(pick && clear && mode);
    const Content plain = build_content(Settings{}, e);   // (tsan1: named -- a temporary's rows through a pointer died before the loop)
    for (const Row& r : tab(plain)->rows) CHECK(r.id != kActionClearMusic);
    // musicvol1: CUSTOM MUSIC VOLUME, 0..200 % in steps of 10 (default 100), right after PLAYLIST, in the ini
    CHECK(Settings{}.custom_music_volume == 100);
    Settings v{};
    v.custom_music_volume = 170;
    CHECK(from_ini(to_ini(v)).custom_music_volume == 170 && from_ini(to_ini(v)) == v);
    w.clear();
    CHECK(from_ini("custom_music_volume = 250\n", &w).custom_music_volume == 100 && !w.empty());
    CHECK(from_ini("custom_music_volume = 0\n").custom_music_volume == 0);
    bool after_playlist = false, vol = false;
    for (const Row& r : t->rows) {
        if (r.label == "CUSTOM MUSIC VOLUME") {
            vol = after_playlist && r.kind == RowKind::kSlider && r.levels == 21 && r.value == 10 && r.level_text == "100%";
            Settings x;
            CHECK(apply_edit(x, Edit{r.id, 20, 0, false}) && x.custom_music_volume == 200);
            CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && x.custom_music_volume == 0);
            CHECK(apply_edit(x, Edit{r.id, 15, 0, false}) && x.custom_music_volume == 150);
        }
        after_playlist = r.label == "PLAYLIST";
    }
    CHECK(vol);
}

TEST(accessibility_rows) {
    // remaster-features "Accessibility": SCREEN FLASHES, HUD COLOUR FILTER and BOOST in the INTERFACE tab's ACCESSIBILITY
    // section (no seventh tab); the defaults are the game's (Full, Off, Hold), in the file, untouched by the presets
    const Settings d{};
    CHECK(d.screen_flashes == 0 && d.hud_colour_filter == 0 && d.boost_mode == 0 && d.hud_size == 0);
    Settings s;
    s.screen_flashes = 1;
    s.hud_colour_filter = 3;
    s.boost_mode = 1;
    s.hud_size = 2;
    CHECK(from_ini(to_ini(s)) == s);
    CHECK(to_ini(s).find("screen_flashes = 1") != std::string::npos && to_ini(s).find("hud_colour_filter = 3") != std::string::npos &&
          to_ini(s).find("boost_mode = 1") != std::string::npos && to_ini(s).find("hud_size = 2") != std::string::npos);
    std::vector<std::string> w;
    const Settings bad = from_ini("screen_flashes = 2\nhud_colour_filter = 4\nboost_mode = -1\nhud_size = 4\n", &w);
    CHECK(bad.screen_flashes == 0 && bad.hud_colour_filter == 0 && bad.boost_mode == 0 && bad.hud_size == 0 && w.size() == 4);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) {
        const Settings q = with_preset(s, p);
        CHECK(q.screen_flashes == 1 && q.hud_colour_filter == 3 && q.boost_mode == 1 && q.hud_size == 2);
    }
    CHECK(matching_preset(s) == Preset::kHigh);
    for (const Env& env : {env_hd(true), Env{}}) {   // (the launcher's Env too: no music, no card)
        const Content c = build_content(Settings{}, env);
        CHECK(c.tabs.size() == 9);
        const Tab* in = nullptr;
        for (const Tab& t : c.tabs) if (t.label == "GAME") in = &t;
        CHECK(in != nullptr);
        if (!in) return;
        std::size_t sec = 0, flashes = 0, colour = 0, size = 0, boost = 0;
        // settingsui: BOOST in CONTROLS > DRIVING; ACCESSIBILITY ends with a pointer row to it
        const Tab* controls = holding(c, "BOOST");
        CHECK(controls && controls->label == "CONTROLS");
        for (std::size_t i = 0; i < in->rows.size(); ++i) {
            const Row& r = in->rows[i];
            if (r.kind == RowKind::kSection && r.label == "ACCESSIBILITY") sec = i;
            Settings x;
            if (r.label == "SCREEN FLASHES") {
                flashes = i;
                CHECK(r.kind == RowKind::kChoice && r.values.size() == 2 && r.value == 0 && !r.disabled);
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.screen_flashes == 1);
            }
            if (r.label == "HUD COLOUR FILTER") {
                colour = i;
                CHECK(r.kind == RowKind::kChoice && r.values.size() == 4 && r.value == 0 && r.values[1] == "Deuteranopia" &&
                      r.values[2] == "Protanopia" && r.values[3] == "Tritanopia");
                for (std::size_t v = 0; v < 4; ++v) CHECK(apply_edit(x, Edit{r.id, v, 0, false}) && x.hud_colour_filter == int(v));
            }
            if (r.label == "HUD SIZE") {   // textsize1: the race HUD only (the row says so), 100 % = the game's
                size = i;
                CHECK(r.kind == RowKind::kChoice && r.values.size() == 4 && r.value == 0 && r.values[0] == "100%" && r.values[3] == "150%");
                for (std::size_t v = 0; v < 4; ++v) CHECK(apply_edit(x, Edit{r.id, v, 0, false}) && x.hud_size == int(v));
                CHECK(r.description.find("Menus keep their size") != std::string::npos);
            }
            if (r.label == "BOOST HOLD OR TOGGLE") {
                boost = i;
                CHECK(r.disabled && r.description.find("CONTROLS > DRIVING > BOOST") != std::string::npos);
            }
        }
        for (std::size_t i = 0; controls && i < controls->rows.size(); ++i) {
            const Row& r = controls->rows[i];
            Settings x;
            if (r.label == "BOOST") {
                CHECK(i > 1 && controls->rows[i - 1].label == "STICK DEAD ZONE" && controls->rows[i - 2].label == "ANALOG TRIGGERS");   // (deadzone: between)
                CHECK(r.kind == RowKind::kChoice && r.values.size() == 2 && r.values[0] == "Hold" && r.values[1] == "Toggle" && r.value == 0);
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.boost_mode == 1);
                CHECK(r.description.find("input") != std::string::npos);   // says it changes the game's input
            }
        }
        CHECK(sec > 0 && flashes == sec + 1 && colour == sec + 2 && size == sec + 3 && boost == sec + 4);
        Settings set;   // shown as set
        set.hud_colour_filter = 2;
        for (const Tab& t : build_content(set, env).tabs)
            for (const Row& r : t.rows)
                if (r.label == "HUD COLOUR FILTER") CHECK(r.value == 2);
    }
}

TEST(ghost_row) {
    // ghost1 (Time Attack ghosts, src/b3replay/ghost.h): GHOST Off / Best lap in the INTERFACE tab's TIME ATTACK section,
    // before ACCESSIBILITY; Off by default (the frames byte-identical), in the file, untouched by the presets
    const Settings d{};
    CHECK(d.ghost == 0);
    Settings s;
    s.ghost = 1;
    CHECK(from_ini(to_ini(s)) == s);
    CHECK(to_ini(s).find("ghost = 1") != std::string::npos && to_ini(d).find("ghost = 0") != std::string::npos);
    std::vector<std::string> w;
    CHECK(from_ini("ghost = 2\n", &w).ghost == 0 && w.size() == 1);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) CHECK(with_preset(s, p).ghost == 1);
    CHECK(matching_preset(s) == Preset::kHigh);
    for (const Env& env : {env_hd(true), Env{}}) {
        const Content c = build_content(Settings{}, env);
        const Tab* in = nullptr;
        for (const Tab& t : c.tabs) if (t.label == "GAME") in = &t;
        CHECK(in != nullptr);
        if (!in) return;
        std::size_t sec = 0, row = 0, access = 0;
        for (std::size_t i = 0; i < in->rows.size(); ++i) {
            const Row& r = in->rows[i];
            if (r.kind == RowKind::kSection && r.label == "MODES") sec = i;   // settingsui: GAME > MODES
            if (r.kind == RowKind::kSection && r.label == "ACCESSIBILITY") access = i;
            if (r.label == "GHOST") {
                row = i;
                CHECK(r.kind == RowKind::kChoice && r.values.size() == 2 && r.values[0] == "Off" && r.values[1] == "Best lap" && r.value == 0 &&
                      !r.disabled);
                Settings x;
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.ghost == 1);
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && x.ghost == 0);
            }
        }
        CHECK(sec > 0 && row == sec + 1 && access > row);
        for (const Tab& t : build_content(s, env).tabs)
            for (const Row& r : t.rows)
                if (r.label == "GHOST") CHECK(r.value == 1);
    }
}

TEST(speedrun_rows) {
    // speedrun1 (src/b3replay/speedrun.h): SPEEDRUN TIMER Off / Event / Event + splits and INSTANT RESTART Off / On in the
    // INTERFACE tab's SPEEDRUN section, after TIME ATTACK and before ACCESSIBILITY; both Off by default, in the file,
    // untouched by the presets
    const Settings d{};
    CHECK(d.speedrun_timer == 0 && d.instant_restart == 0);
    Settings s;
    s.speedrun_timer = 2;
    s.instant_restart = 1;
    CHECK(from_ini(to_ini(s)) == s);
    CHECK(to_ini(s).find("speedrun_timer = 2") != std::string::npos && to_ini(d).find("instant_restart = 0") != std::string::npos);
    std::vector<std::string> w;
    CHECK(from_ini("speedrun_timer = 3\ninstant_restart = 2\n", &w).speedrun_timer == 0 && w.size() == 2);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) {
        CHECK(with_preset(s, p).speedrun_timer == 2);
        CHECK(with_preset(s, p).instant_restart == 1);
    }
    CHECK(matching_preset(s) == Preset::kHigh);
    for (const Env& env : {env_hd(true), Env{}}) {
        const Content c = build_content(Settings{}, env);
        const Tab all = all_rows(c);
        const Tab* in = &all;
        std::size_t ta = 0, sec = 0, timer = 0, restart = 0, access = 0;
        for (std::size_t i = 0; i < in->rows.size(); ++i) {
            const Row& r = in->rows[i];
            if (r.kind == RowKind::kSection && r.label == "DRIVING") ta = i;
            if (r.kind == RowKind::kSection && r.label == "MODES") sec = i;
            if (r.kind == RowKind::kSection && r.label == "ACCESSIBILITY") access = i;
            Settings x;
            if (r.label == "SPEEDRUN TIMER") {
                timer = i;
                CHECK(r.kind == RowKind::kChoice && r.values.size() == 3 && r.values[0] == "Off" && r.values[2] == "Event + splits" && r.value == 0);
                CHECK(apply_edit(x, Edit{r.id, 2, 0, false}) && x.speedrun_timer == 2);
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && x.speedrun_timer == 0);
            }
            if (r.label == "INSTANT RESTART") {
                restart = i;
                CHECK(r.kind == RowKind::kChoice && r.values.size() == 2 && r.values[1] == "On" && r.value == 0);
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.instant_restart == 1);
            }
        }
        // settingsui: SPEEDRUN TIMER in GAME > MODES after GHOST; INSTANT RESTART in CONTROLS > DRIVING after BOOST (deadzone:
        // ANALOG TRIGGERS, STICK DEAD ZONE, BOOST before it)
        CHECK(ta > 0 && restart == ta + 4 && sec > restart && timer == sec + 2 && access > timer);
        CHECK(holding(c, "SPEEDRUN TIMER")->label == "GAME" && holding(c, "INSTANT RESTART")->label == "CONTROLS");
    }
}

TEST(stick_dead_zone_row) {
    // deadzone (1.4.1): STICK DEAD ZONE 0-50 % in steps of 2 (default 24: the port's own zone since 1.0), in CONTROLS >
    // DRIVING after ANALOG TRIGGERS; in the file (stick_dead_zone), untouched by the presets
    const Settings d{};
    CHECK(d.stick_dead_zone == 24 && to_ini(d).find("stick_dead_zone = 24") != std::string::npos);
    Settings s;
    s.stick_dead_zone = 10;
    CHECK(from_ini(to_ini(s)) == s);
    std::vector<std::string> w;
    CHECK(from_ini("stick_dead_zone = 51\n", &w).stick_dead_zone == 24 && w.size() == 1);
    CHECK(from_ini("stick_dead_zone = -1\n").stick_dead_zone == 24 && from_ini("stick_dead_zone = 0\n").stick_dead_zone == 0);
    CHECK(from_ini("stick_dead_zone = 25\n").stick_dead_zone == 24 && from_ini("stick_dead_zone = 49\n").stick_dead_zone == 48);   // (even)
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) CHECK(with_preset(s, p).stick_dead_zone == 10);
    for (const Env& env : {env_hd(true), Env{}}) {
        const Tab* in = nullptr;
        const Content c = build_content(Settings{}, env);
        for (const Tab& t : c.tabs) if (t.label == "CONTROLS") in = &t;
        CHECK(in != nullptr);
        if (!in) return;
        std::size_t pedals = 0, zone = 0;
        for (std::size_t i = 0; i < in->rows.size(); ++i) {
            const Row& r = in->rows[i];
            Settings x;
            if (r.label == "ANALOG TRIGGERS") pedals = i;
            if (r.label == "STICK DEAD ZONE") {
                zone = i;
                CHECK(r.kind == RowKind::kSlider && r.levels == 26 && r.value == 12 && r.level_text == "24%");
                CHECK(r.description.find("Changes the input the game gets; 24% is the original.") != std::string::npos);
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && x.stick_dead_zone == 0);
                CHECK(apply_edit(x, Edit{r.id, 5, 0, false}) && x.stick_dead_zone == 10);
                CHECK(apply_edit(x, Edit{r.id, 25, 0, false}) && x.stick_dead_zone == 50);
                CHECK(apply_edit(x, Edit{r.id, 40, 0, false}) && x.stick_dead_zone == 50);
            }
        }
        CHECK(pedals > 0 && zone == pedals + 1);
        for (const Tab& t : build_content(s, env).tabs)   // shown as set
            for (const Row& r : t.rows)
                if (r.label == "STICK DEAD ZONE") CHECK(r.value == 5 && r.level_text == "10%");
    }
}

TEST(rumble_rows) {
    // rumble1 (src/native/pad_actuator.h): RUMBLE Off / On (default Off: the requests left pending, as before), RUMBLE
    // STRENGTH 10-100 % (default 100) and TRIGGER RUMBLE (default off) in the INTERFACE tab's CONTROLLER section; in the
    // file, untouched by the presets
    const Settings d{};
    CHECK(d.rumble == 0 && d.rumble_strength == 100 && !d.rumble_triggers);
    CHECK(to_ini(d).find("rumble = 0") != std::string::npos && to_ini(d).find("rumble_strength = 100") != std::string::npos &&
          to_ini(d).find("rumble_triggers = false") != std::string::npos);
    Settings s;
    s.rumble = 1;
    s.rumble_strength = 40;
    s.rumble_triggers = true;
    CHECK(from_ini(to_ini(s)) == s);
    CHECK(from_ini("rumble = 1\n").rumble == 1);
    std::vector<std::string> w;
    const Settings bad = from_ini("rumble = 2\nrumble_strength = 5\nrumble_strength = 101\nrumble_triggers = maybe\n", &w);
    CHECK(bad.rumble == 0 && bad.rumble_strength == 100 && !bad.rumble_triggers && w.size() == 4);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) {
        const Settings q = with_preset(s, p);
        CHECK(q.rumble == 1 && q.rumble_strength == 40 && q.rumble_triggers);
    }
    CHECK(matching_preset(s) == Preset::kHigh);
    CHECK(hset_encode(s, 1).size() > 0);   // still fits the HSET record
    for (const Env& env : {env_hd(true), Env{}}) {
        const Content c = build_content(Settings{}, env);
        const Tab* in = nullptr;
        for (const Tab& t : c.tabs) if (t.label == "CONTROLS") in = &t;   // settingsui: CONTROLS > FEEDBACK
        CHECK(in != nullptr);
        if (!in) return;
        std::size_t sec = 0, on = 0, strength = 0, triggers = 0, ghost = 0;
        for (std::size_t i = 0; i < in->rows.size(); ++i) {
            const Row& r = in->rows[i];
            Settings x;
            if (r.kind == RowKind::kSection && r.label == "FEEDBACK") sec = i;
            if (r.kind == RowKind::kSection && r.label == "DRIVING") ghost = i;
            if (r.label == "RUMBLE") {
                on = i;
                CHECK(r.kind == RowKind::kChoice && r.values.size() == 2 && r.values[0] == "Off" && r.values[1] == "On" && r.value == 0 &&
                      !r.disabled);
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.rumble == 1);
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && x.rumble == 0);
            }
            if (r.label == "RUMBLE STRENGTH") {
                strength = i;
                CHECK(r.kind == RowKind::kSlider && r.levels == 10 && r.value == 9 && r.level_text == "100%");
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && x.rumble_strength == 10);
                CHECK(apply_edit(x, Edit{r.id, 4, 0, false}) && x.rumble_strength == 50);
                CHECK(apply_edit(x, Edit{r.id, 20, 0, false}) && x.rumble_strength == 100);
            }
            if (r.label == "TRIGGER RUMBLE") {
                triggers = i;
                CHECK(r.kind == RowKind::kToggle && r.value == 0);
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.rumble_triggers);
            }
        }
        CHECK(sec == 0 && in->rows[0].kind == RowKind::kSection && on == sec + 1 && strength == sec + 2 && triggers == sec + 3 && ghost > triggers);
        for (const Tab& t : build_content(s, env).tabs)   // shown as set
            for (const Row& r : t.rows) {
                if (r.label == "RUMBLE") CHECK(r.value == 1);
                if (r.label == "RUMBLE STRENGTH") CHECK(r.value == 3 && r.level_text == "40%");
                if (r.label == "TRIGGER RUMBLE") CHECK(r.value == 1);
            }
    }
}

TEST(other_music_apps_row) {
    // nowplaying1 (tools/native/now_playing_popup.h): OTHER MUSIC APPS Off / Show now playing (default Off: no reader, no
    // system call) after PLAYLIST in the INTERFACE tab's MUSIC section (only with the host's music: native_play); in the
    // file, untouched by the presets
    const Settings d{};
    CHECK(d.other_music_apps == 0 && to_ini(d).find("other_music_apps = 0") != std::string::npos);
    Settings s;
    s.other_music_apps = 1;
    CHECK(from_ini(to_ini(s)) == s);
    std::vector<std::string> w;
    CHECK(from_ini("other_music_apps = 2\n", &w).other_music_apps == 0 && w.size() == 1);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) CHECK(with_preset(s, p).other_music_apps == 1);
    auto find = [](const Content& c, const std::string& label) -> const Row* {
        for (const Tab& t : c.tabs)
            for (const Row& r : t.rows)
                if (r.label == label) return &r;
        return nullptr;
    };
    Env env;
    CHECK(!find(build_content(s, env), "OTHER MUSIC APPS"));   // no MUSIC section without the host's music
    env.music = true;
    const Content c = build_content(Settings{}, env);
    const Row* r = find(c, "OTHER MUSIC APPS");
    CHECK(r && r->id == 91 && r->kind == RowKind::kChoice && r->value == 0);
    if (!r) return;
    CHECK((r->values == std::vector<std::string>{"Off", "Show now playing"}));
#if defined(__APPLE__)
    CHECK(r->disabled && r->description.find("macOS") != std::string::npos);
#else
    CHECK(!r->disabled && r->description.find("EA TRAX popup") != std::string::npos);
    CHECK(r->description.find("music skip button skips that app's song") != std::string::npos);   // musicskip
    CHECK(r->description.find("Now:") == std::string::npos);   // off: nothing detected is shown
    env.now_playing = "Spotify: Band - Song, playing";
    const Content c2 = build_content(s, env);
    const Row* on = find(c2, "OTHER MUSIC APPS");
    CHECK(on && on->value == 1 && on->description.find("Now: Spotify: Band - Song, playing.") != std::string::npos);
#endif
    Settings x;
    CHECK(apply_edit(x, Edit{r->id, 1, 0, false}) && x.other_music_apps == 1);
    CHECK(apply_edit(x, Edit{r->id, 0, 0, false}) && x.other_music_apps == 0);
    // right after PLAYLIST, its CUSTOM MUSIC VOLUME (musicvol1) and CUSTOM MUSIC LOUDNESS (musicloud)
    const Tab* in = nullptr;
    for (const Tab& t : c.tabs) if (t.label == "AUDIO") in = &t;   // settingsui: AUDIO > MUSIC
    CHECK(in != nullptr);
    if (!in) return;
    for (std::size_t i = 0; i + 3 < in->rows.size(); ++i)
        if (in->rows[i].label == "PLAYLIST")
            CHECK(in->rows[i + 1].label == "CUSTOM MUSIC VOLUME" && in->rows[i + 2].label == "CUSTOM MUSIC LOUDNESS" &&
                  in->rows[i + 3].label == "OTHER MUSIC APPS");
}

TEST(custom_music_loudness_row) {
    // musicloud: CUSTOM MUSIC LOUDNESS Off / Even out, default Even out, ini custom_music_loudness, live
    const Settings d{};
    CHECK(d.custom_music_loudness == 1);
    Env env;
    env.music = true;
    const Content c = build_content(d, env);
    const Row* r = nullptr;
    for (const Tab& t : c.tabs)
        for (const Row& row : t.rows)
            if (row.label == "CUSTOM MUSIC LOUDNESS") r = &row;
    CHECK(r != nullptr);
    if (!r) return;
    CHECK(r->values.size() == 2 && r->values[0] == "Off" && r->values[1] == "Even out" && r->value == 1);
    Settings x;
    CHECK(apply_edit(x, Edit{r->id, 0, 0, false}) && x.custom_music_loudness == 0);
    CHECK(from_ini("custom_music_loudness = 0\n").custom_music_loudness == 0);
    CHECK(to_ini(x).find("custom_music_loudness = 0") != std::string::npos && from_ini(to_ini(x)) == x);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kUltra}) CHECK(with_preset(x, p).custom_music_loudness == 0);
}

TEST(adaptive_trigger_rows) {
    // pad1 (src/native/pad_triggers.h): ADAPTIVE TRIGGERS Off / On (default Off: no effect ever sent) and TRIGGER STRENGTH
    // 10-100 % (default 100) after TRIGGER RUMBLE in the INTERFACE tab's CONTROLLER section; in the file, untouched by
    // the presets
    const Settings d{};
    CHECK(d.adaptive_triggers == 0 && d.adaptive_triggers_strength == 100);
    CHECK(to_ini(d).find("adaptive_triggers = 0") != std::string::npos && to_ini(d).find("adaptive_triggers_strength = 100") != std::string::npos);
    Settings s;
    s.adaptive_triggers = 1;
    s.adaptive_triggers_strength = 30;
    CHECK(from_ini(to_ini(s)) == s);
    std::vector<std::string> w;
    const Settings bad = from_ini("adaptive_triggers = 2\nadaptive_triggers_strength = 5\nadaptive_triggers_strength = 101\n", &w);
    CHECK(bad.adaptive_triggers == 0 && bad.adaptive_triggers_strength == 100 && w.size() == 3);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) {
        const Settings q = with_preset(s, p);
        CHECK(q.adaptive_triggers == 1 && q.adaptive_triggers_strength == 30);
    }
    CHECK(matching_preset(s) == Preset::kHigh);
    CHECK(hset_encode(s, 1).size() > 0);
    for (const Env& env : {env_hd(true), Env{}}) {
        const Tab* in = nullptr;
        const Content c = build_content(Settings{}, env);
        for (const Tab& t : c.tabs) if (t.label == "CONTROLS") in = &t;   // settingsui: CONTROLS > FEEDBACK
        CHECK(in != nullptr);
        if (!in) return;
        std::size_t triggers = 0, on = 0, strength = 0, ghost = 0;
        for (std::size_t i = 0; i < in->rows.size(); ++i) {
            const Row& r = in->rows[i];
            Settings x;
            if (r.label == "TRIGGER RUMBLE") triggers = i;
            if (r.kind == RowKind::kSection && r.label == "DRIVING") ghost = i;
            if (r.label == "ADAPTIVE TRIGGERS") {
                on = i;
                CHECK(r.id == 190 && r.kind == RowKind::kChoice && r.values.size() == 2 && r.value == 0 && !r.disabled);
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.adaptive_triggers == 1);
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && x.adaptive_triggers == 0);
            }
            if (r.label == "TRIGGER STRENGTH") {
                strength = i;
                CHECK(r.id == 191 && r.kind == RowKind::kSlider && r.levels == 10 && r.value == 9 && r.level_text == "100%");
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && x.adaptive_triggers_strength == 10);
                CHECK(apply_edit(x, Edit{r.id, 6, 0, false}) && x.adaptive_triggers_strength == 70);
                CHECK(apply_edit(x, Edit{r.id, 20, 0, false}) && x.adaptive_triggers_strength == 100);
            }
        }
        CHECK(triggers > 0 && on == triggers + 1 && strength == triggers + 2 && ghost > strength);   // (carsel1's row between)
        for (const Tab& t : build_content(s, env).tabs)
            for (const Row& r : t.rows) {
                if (r.label == "ADAPTIVE TRIGGERS") CHECK(r.value == 1);
                if (r.label == "TRIGGER STRENGTH") CHECK(r.value == 2 && r.level_text == "30%");
            }
    }
}

// extras (2026-11-23): PC SETTINGS > EXTRAS -- every row off by default (a fresh install plays as the game shipped), each
// row its own bit of extras_bits, the game's two limits as inverted rows, the extra cars of an older install by folder
// wtextra (1.4.1): EXTRA CARS IN WORLD TOUR, shown under SELECT CAR with CUSTOM CARS or BETA CARS on, off by default;
// its bit (29) in the word only with one of them on; through the file and the page and back
TEST(extras_world_tour_cars_row) {
    for (int k = 0; k < 4; ++k) {
        Settings s;
        s.extra_custom_cars = k & 1;
        s.extra_beta_cars = (k & 2) ? 1 : 0;
        const Row* row = nullptr;
        const Content c = build_content(s, env_hd(true));
        for (const Tab& t : c.tabs)
            for (const Row& r : t.rows)
                if (r.label == "EXTRA CARS IN WORLD TOUR") row = &r;
        CHECK((row != nullptr) == (k != 0));
        CHECK((extras_bits(s) & kExtraWorldTourCars) == 0);   // (off by default)
        s.extra_world_tour_cars = true;
        CHECK(((extras_bits(s) & kExtraWorldTourCars) != 0) == (k != 0));   // (without CUSTOM / BETA: nothing to offer)
        CHECK(from_ini(to_ini(s)) == s);
        if (!row) continue;
        Settings e;
        e.extra_custom_cars = s.extra_custom_cars;
        e.extra_beta_cars = s.extra_beta_cars;
        CHECK(row->value == 0 && apply_edit(e, Edit{row->id, 1, 0, false}) && e.extra_world_tour_cars);
        CHECK(apply_edit(e, Edit{row->id, 0, 0, false}) && !e.extra_world_tour_cars);
    }
    CHECK(from_ini("version = 4\nextra_world_tour_cars = true\n").extra_world_tour_cars);
}

// rivalpaints: RIVAL EXTRA PAINTS (CAR > RIVALS, row 748): All cars (0) by default, Modded cars (1), Off (2); the ini's
// rival_extra_paints; drawn only (not in the EXTRAS word); every language
TEST(rival_extra_paints_row) {
    Settings s;
    CHECK(s.rival_extra_paints == 0);
    const Row* row = nullptr;
    const Content c = build_content(s, env_hd(true));
    for (const Tab& t : c.tabs)
        for (const Row& r : t.rows) if (r.id == 748) row = &r;
    CHECK(row && row->label == "RIVAL EXTRA PAINTS" && row->value == 0 && row->values.size() == 3);
    for (int v = 0; v < 3; ++v) {
        Settings e = s;
        CHECK(apply_edit(e, Edit{748, std::size_t(v), 0, false}) && e.rival_extra_paints == v && extras_bits(e) == extras_bits(s));
        CHECK(from_ini(to_ini(e)).rival_extra_paints == v);
    }
    CHECK(from_ini("").rival_extra_paints == 0);
    const int big = from_ini("rival_extra_paints = 9\n").rival_extra_paints;
    CHECK(big >= 0 && big <= 2);
    for (const char* en : {"RIVAL EXTRA PAINTS", "All cars", "Modded cars", "Off"})
        for (const i18n::Table& t : i18n::kTables) {
            bool found = false;
            for (std::size_t k = 0; k < t.count && !found; ++k) found = std::string(en) == t.entries[k].en;
            CHECK(found);
        }
}

// eightcol (review): eight_paints -- a player's car's shown paint kept per (player, car), set and read
// back, replaced, removed when it equals the game's, the ini round trip
TEST(eight_paints_entries) {
    std::string l = eight_paint_set("", 0, "COUP/CAR3", 1, 7);
    CHECK(l == "0:COUP/CAR3=1:7" && eight_paint_get(l, 0, "COUP/CAR3") == 7);
    CHECK(eight_paint_get(l, 1, "COUP/CAR3") == -1 && eight_paint_get(l, 0, "COMP/CAR1") == -1);
    l = eight_paint_set(l, 1, "COMP/CAR1", 0, 6);
    l = eight_paint_set(l, 0, "COUP/CAR3", 2, 6);   // (replaced)
    CHECK(eight_paint_get(l, 0, "COUP/CAR3") == 6 && eight_paint_get(l, 1, "COMP/CAR1") == 6);
    l = eight_paint_set(l, 1, "COMP/CAR1", 3, 3);   // (the game's own: removed)
    CHECK(eight_paint_get(l, 1, "COMP/CAR1") == -1 && l == "0:COUP/CAR3=2:6");
    Settings s;
    s.eight_paints = l;
    CHECK(from_ini(to_ini(s)).eight_paints == l);
}

// mixedtraffic: TRAFFIC IN MIXED (EXTRAS > SELECT OPTIONS, row 752, after RIVALS' CARS, shown with it on): off by default,
// its own EXTRAS bit (15) only with RIVALS' CARS on, not in "all"; its label and description in every language
TEST(mixed_traffic_row) {
    Settings s;
    CHECK(!s.extra_mixed_traffic && (extras_bits(s) & kExtraMixedTraffic) == 0);
    CHECK((kExtrasAll & kExtraMixedTraffic) == 0 && (kExtrasMask & kExtraMixedTraffic) != 0 && (kExtraRaceRows & kExtraMixedTraffic) == 0);
    auto find = [](const Settings& x) -> const Row* {
        static Content c;
        c = build_content(x, env_hd(true));
        for (const Tab& t : c.tabs)
            for (const Row& r : t.rows) if (r.id == 752) return &r;
        return nullptr;
    };
    s.extra_rivals_cars = false;
    CHECK(!find(s));
    s.extra_rivals_cars = true;
    const Row* row = find(s);
    CHECK(row && row->label == "TRAFFIC IN MIXED" && row->value == 0);
    Settings e = s;
    CHECK(apply_edit(e, Edit{752, 1, 0, false}) && e.extra_mixed_traffic && (extras_bits(e) & kExtraMixedTraffic) != 0);
    CHECK(from_ini(to_ini(e)).extra_mixed_traffic);
    e.extra_rivals_cars = false;
    CHECK((extras_bits(e) & kExtraMixedTraffic) == 0);   // (only with RIVALS' CARS on)
    for (const char* en : {"TRAFFIC IN MIXED",
                           "On: RIVALS' CARS Mixed also draws from the TRAFFIC and TRAFFIC SPECIAL series, so a rival can race in a car, van, bus or big rig from the traffic."})
        for (const i18n::Table& t : i18n::kTables) {
            bool found = false;
            for (std::size_t k = 0; k < t.count && !found; ++k) found = std::string(en) == t.entries[k].en;
            CHECK(found);
        }
}

// eightcol: EIGHT COLOURS (CAR > RIVALS, row 749, after RIVAL EXTRA PAINTS): Off by default; the ini's eight_colours;
// drawn only (not in the EXTRAS word); its label and description in every language
TEST(eight_colours_row) {
    Settings s;
    CHECK(s.eight_colours == 0);
    const Content c = build_content(s, env_hd(true));
    const Row* row = nullptr;
    int at = -1, extra_at = -1, i = 0;
    for (const Tab& t : c.tabs)
        for (const Row& r : t.rows) {
            if (r.id == 749) { row = &r; at = i; }
            if (r.id == 748) extra_at = i;
            ++i;
        }
    CHECK(row && row->label == "EIGHT COLOURS" && row->value == 0 && at == extra_at + 1);
    Settings e = s;
    CHECK(apply_edit(e, Edit{749, 1, 0, false}) && e.eight_colours == 1 && extras_bits(e) == extras_bits(s));
    CHECK(from_ini(to_ini(e)).eight_colours == 1 && from_ini("").eight_colours == 0);
    CHECK(apply_edit(e, Edit{749, 0, 0, false}) && e.eight_colours == 0);
    for (const char* en : {"EIGHT COLOURS",
                           "On: each car's paints 7 and 8, the team liveries the game keeps for online team races, join the choice.",
                           "With RIVAL EXTRA PAINTS, the other racers are drawn in any of their car's eight paints, a new pick every race."})
        for (const i18n::Table& t : i18n::kTables) {
            bool found = false;
            for (std::size_t k = 0; k < t.count && !found; ++k) found = std::string(en) == t.entries[k].en;
            CHECK(found);
        }
}

// wtcolours: RIVAL COLOURS IN WORLD TOUR (EXTRAS > WORLD TOUR, row 750): Game / Chosen / Rainbow, Game by default, not in
// the EXTRAS word; Chosen shows the RIVAL n PAINT rows without RIVALS' CARS; eightcol: those rows 1-8 with EIGHT COLOURS
TEST(world_tour_rival_colours_row) {
    Settings s;
    CHECK(s.world_tour_rival_colours == 0);
    auto find = [](const Settings& x, std::uint32_t id) -> std::optional<Row> {
        for (const Tab& t : build_content(x, env_hd(true)).tabs)
            for (const Row& r : t.rows) if (r.id == id) return r;
        return std::nullopt;
    };
    const auto row = find(s, 750);
    CHECK(row && row->label == "RIVAL COLOURS IN WORLD TOUR" && row->values.size() == 3 && row->value == 0);
    CHECK(!find(s, 770));   // (no paint rows: RIVALS' CARS off, Game)
    for (int v = 0; v < 3; ++v) {
        Settings e = s;
        CHECK(apply_edit(e, Edit{750, std::size_t(v), 0, false}) && e.world_tour_rival_colours == v && extras_bits(e) == extras_bits(s));
        CHECK(from_ini(to_ini(e)).world_tour_rival_colours == v);
    }
    Settings c = s;
    c.world_tour_rival_colours = 1;
    const auto p1 = find(c, 770);
    CHECK(p1 && p1->values.size() == 7 && !find(c, 760));   // Game, 1-6; no car rows
    CHECK(!apply_edit(c, Edit{770, 8, 0, false}) || c.rival1_paint == 5);   // (clamped to 6 without EIGHT COLOURS)
    c.eight_colours = 1;
    const auto p8 = find(c, 770);
    CHECK(p8 && p8->values.size() == 9);
    CHECK(apply_edit(c, Edit{770, 8, 0, false}) && c.rival1_paint == 7 && from_ini(to_ini(c)).rival1_paint == 7);
    c.eight_colours = 0;
    CHECK(find(c, 770)->value == 0);   // a paint 8 kept while EIGHT COLOURS is off shows as Game
}

// chooserivals: PC SETTINGS > CAR's RIVAL 1..5 rows (with RIVALS' CARS on and the car names known): Random and the unlocked
// cars (in game), or every car (the launcher: no unlocks known); an edit names the car's index in the game's list; the paint
// rows; the ini; every language
TEST(chosen_rival_rows) {
    Settings s;
    s.extra_rivals_cars = true;
    Env env = env_hd(true);
    env.car_names = {"Car A", "Car B", "Car C", "Car D"};
    env.car_unlocked = {1, 0, 1, 1};   // (B locked)
    auto find = [&](const Content& c, std::uint32_t id) -> const Row* {
        for (const Tab& t : c.tabs) for (const Row& r : t.rows) if (r.id == id) return &r;
        return nullptr;
    };
    const Content c1 = build_content(s, env);
    const Row* r1 = find(c1, 760);
    CHECK(r1 && r1->label == "RIVAL 1" && r1->values.size() == 4 && r1->values[0] == "Random" && r1->values[2] == "Car C" && r1->value == 0);
    CHECK(rival_edit(s, env, Edit{760, 2, 0, false}) && s.rival1_car == 2);   // (the second listed: C, the game's index 2)
    const Content c2 = build_content(s, env);
    CHECK(find(c2, 760)->value == 2);
    CHECK(rival_edit(s, env, Edit{764, 3, 0, false}) && s.rival5_car == 3 && rival_edit(s, env, Edit{760, 0, 0, false}) && s.rival1_car == -1);
    CHECK(!rival_edit(s, env, Edit{765, 1, 0, false}));
    CHECK(apply_edit(s, Edit{770, 5, 0, false}) && s.rival1_paint == 4 && apply_edit(s, Edit{774, 0, 0, false}) && s.rival5_paint == -1);
    CHECK(from_ini(to_ini(s)).rival5_car == 3 && from_ini(to_ini(s)).rival1_paint == 4 && from_ini("").rival1_car == -1);
    Env launcher = env_hd(true);
    launcher.car_names = env.car_names;   // (no unlocks known: every car)
    const Content c3 = build_content(s, launcher);
    CHECK(find(c3, 760)->values.size() == 5);
    Settings off;   // RIVALS' CARS off, or no names: no rows
    const Content c4 = build_content(off, env), c5 = build_content(s, env_hd(true));
    CHECK(!find(c4, 760) && !find(c5, 760));
    for (const char* en : {"RIVAL {}", "RIVAL {} PAINT", "Random: the game's pick."})
        for (const i18n::Table& t : i18n::kTables) {
            bool found = false;
            for (std::size_t k = 0; k < t.count && !found; ++k) found = std::string(en) == t.entries[k].en;
            CHECK(found);
        }
}

// customrivals: RIVALS USE CUSTOM CARS, shown under SELECT CAR with CUSTOM CARS or BETA CARS on, off by default; its bit
// (13) in the word only with one of them on, not in "all" (older recordings); through the file and the page and back
TEST(extras_custom_rivals_row) {
    for (int k = 0; k < 4; ++k) {
        Settings s;
        s.extra_custom_cars = k & 1;
        s.extra_beta_cars = (k & 2) ? 1 : 0;
        const Row* row = nullptr;
        const Content c = build_content(s, env_hd(true));
        for (const Tab& t : c.tabs)
            for (const Row& r : t.rows)
                if (r.label == "RIVALS USE CUSTOM CARS") row = &r;
        CHECK((row != nullptr) == (k != 0));
        CHECK((extras_bits(s) & kExtraCustomRivals) == 0);   // (off by default)
        s.extra_custom_rivals = true;
        CHECK(((extras_bits(s) & kExtraCustomRivals) != 0) == (k != 0));
        CHECK(from_ini(to_ini(s)) == s);
        if (!row) continue;
        Settings e;
        e.extra_custom_cars = s.extra_custom_cars;
        e.extra_beta_cars = s.extra_beta_cars;
        CHECK(row->value == 0 && apply_edit(e, Edit{row->id, 1, 0, false}) && e.extra_custom_rivals);
        CHECK(apply_edit(e, Edit{row->id, 0, 0, false}) && !e.extra_custom_rivals);
    }
    CHECK(from_ini("version = 5\nextra_custom_rivals = true\n").extra_custom_rivals);
    CHECK((kExtrasAll & kExtraCustomRivals) == 0 && (kExtrasMask & kExtraCustomRivals) != 0 && (kExtraRaceRows & kExtraCustomRivals) == 0);
}

// custcars: CUSTOM CARS IN THEIR SERIES, shown under SELECT CAR with CUSTOM CARS on (not for BETA alone), off by default;
// its bit (14) in the word only with CUSTOM on, not in "all" (older recordings); through the file and the page and back
TEST(extras_custom_in_series_row) {
    for (int k = 0; k < 4; ++k) {
        Settings s;
        s.extra_custom_cars = k & 1;
        s.extra_beta_cars = (k & 2) ? 1 : 0;
        const Row* row = nullptr;
        const Content c = build_content(s, env_hd(true));
        for (const Tab& t : c.tabs)
            for (const Row& r : t.rows)
                if (r.label == "CUSTOM CARS IN THEIR SERIES") row = &r;
        CHECK((row != nullptr) == ((k & 1) != 0));
        CHECK((extras_bits(s) & kExtraCustomInSeries) == 0);   // (off by default)
        s.extra_custom_in_series = true;
        CHECK(((extras_bits(s) & kExtraCustomInSeries) != 0) == ((k & 1) != 0));
        CHECK(from_ini(to_ini(s)) == s);
        if (!row) continue;
        Settings e;
        e.extra_custom_cars = s.extra_custom_cars;
        e.extra_beta_cars = s.extra_beta_cars;
        CHECK(row->value == 0 && apply_edit(e, Edit{row->id, 1, 0, false}) && e.extra_custom_in_series);
        CHECK(apply_edit(e, Edit{row->id, 0, 0, false}) && !e.extra_custom_in_series);
    }
    CHECK(from_ini("version = 5\nextra_custom_in_series = true\n").extra_custom_in_series);
    CHECK((kExtrasAll & kExtraCustomInSeries) == 0 && (kExtrasMask & kExtraCustomInSeries) != 0 && (kExtraRaceRows & kExtraCustomInSeries) == 0);
    CHECK((kExtraCustomInSeries & kExtraCustomRivals) == 0 && (kExtraCustomInSeries & kExtraEliminator) == 0);
}

// wttraffic: EXTRAS > WORLD TOUR: TRAFFIC IN WORLD TOUR (the page's order, Normal the game's) and its TRAFFIC CHECK, always
// shown, kept out of the EXTRAS word (World Tour's records count), clamped, in the ini
TEST(world_tour_traffic_rows) {
    const Settings d{};
    CHECK(d.world_tour_traffic == 2 && d.world_tour_traffic_check == 0);
    const Row* t = nullptr;
    const Row* k = nullptr;
    const Content c = build_content(d, env_hd(true));
    for (const Tab& tab : c.tabs)
        for (const Row& r : tab.rows) {
            if (r.label == "TRAFFIC IN WORLD TOUR") t = &r;
            if (r.label == "TRAFFIC CHECK IN WORLD TOUR") k = &r;
        }
    CHECK(t && k);
    if (!t || !k) return;
    CHECK(t->value == 2 && t->values.size() == 7 && t->values[5] == "Extreme" && t->values[6] == "Bumper to bumper");   // (bumper)
    CHECK(k->value == 0 && k->values.size() == 3 && k->values[1] == "Revenge");
    Settings s;
    CHECK(apply_edit(s, Edit{t->id, 5, 0, false}) && s.world_tour_traffic == 5);
    CHECK(apply_edit(s, Edit{k->id, 2, 0, false}) && s.world_tour_traffic_check == 2);
    CHECK(extras_bits(s) == extras_bits(d));   // (not a records-apart option)
    CHECK(from_ini(to_ini(s)) == s);
    CHECK(apply_edit(s, Edit{t->id, 9, 0, false}) && s.world_tour_traffic == 6);   // (clamped)
    const Settings b = from_ini("version = 4\nworld_tour_traffic = 9\nworld_tour_traffic_check = -1\n");
    CHECK(b.world_tour_traffic >= 0 && b.world_tour_traffic <= 6 && b.world_tour_traffic_check >= 0 && b.world_tour_traffic_check <= 2);
}

// extrascount: EXTRAS COUNT FOR PROGRESS, the EXTRAS tab's first row (PROGRESS), off by default: the word's bit 30, not in
// "all" (a recording from before it kept its races apart), in the ini
TEST(extras_count_row) {
    const Settings d{};
    CHECK(!d.extras_count && (extras_bits(d) & kExtraCount) == 0);
    CHECK((kExtrasAll & kExtraCount) == 0 && (kExtrasMask & kExtraCount) != 0);
    const Content c = build_content(d, env_hd(true));
    const Tab* x = nullptr;
    for (const Tab& t : c.tabs) if (t.label == "EXTRAS") x = &t;
    CHECK(x && x->rows.size() > 2);
    if (!x || x->rows.size() < 2) return;
    CHECK(x->rows[0].kind == RowKind::kSection && x->rows[0].label == "PROGRESS");
    const Row& row = x->rows[1];
    CHECK(row.label == "RECORDS WITH EXTRAS" && row.value == 0 && row.values.size() == 2);   // records3: Own boards / Your records
    Settings s;
    CHECK(apply_edit(s, Edit{row.id, 1, 0, false}) && s.extras_count && (extras_bits(s) & kExtraCount) != 0);
    CHECK((extras_bits(s) ^ extras_bits(d)) == kExtraCount);
    CHECK(from_ini(to_ini(s)) == s);
    CHECK(from_ini("version = 4\nextras_count = true\n").extras_count);
    CHECK(apply_edit(s, Edit{row.id, 0, 0, false}) && !s.extras_count);
}

TEST(extras_tab_rows_and_bits) {
    const Settings d{};
    // (ELIMINATOR on by default: 2026-11-23; the rest off)
    CHECK(extras_bits(d) == kExtraEliminator && d.idle_pause && d.long_event_end && d.extra_custom_cars == 0 && d.extra_beta_cars == 0);
    const Content c = build_content(d, env_hd(true));
    const Tab* x = nullptr;
    for (const Tab& t : c.tabs) if (t.label == "EXTRAS") x = &t;
    CHECK(x != nullptr);
    if (!x) return;
    std::uint32_t all = 0;
    int rows = 0;
    for (const Row& r : x->rows) {
        if (r.kind == RowKind::kSection) continue;
        ++rows;
        // all off by default (NO IDLE PAUSE / NO EVENT TIME LIMIT: Off = the game's; DEFORMATION: the game's 100%)
        // (aiopts: Game's in the middle of RIVAL AGGRESSION's Off / Low / Game's / High, second in RIVAL FIGHTS' and TRAFFIC MANNERS')
        CHECK(r.value == (r.label == "DEFORMATION" || r.label == "TRAFFIC IN WORLD TOUR" || r.label == "RIVAL AGGRESSION" ? 2u
                          : r.label == "ELIMINATOR" || r.label == "ACHIEVEMENT POPUPS" || r.label == "RIVAL FIGHTS" || r.label == "TRAFFIC MANNERS" ? 1u : 0u));   // (records5: popups on)
        Settings s;
        CHECK(apply_edit(s, Edit{r.id, r.value == 1 ? 0u : 1u, 0, false}));
        CHECK(!(s == d));
        const std::uint32_t b = extras_bits(s) ^ extras_bits(d);
        if (r.id >= 700 && r.id <= 720) {   // the new rows: exactly one bit each
            CHECK(b != 0 && (b & (b - 1)) == 0 && (b & all) == 0);
            all |= b;
        }
        CHECK(from_ini(to_ini(s)) == s);
        Settings back = s;
        CHECK(apply_edit(back, Edit{r.id, r.value, 0, false}) && back == d);
    }
    // (the World Tour rows: shown with NIGHT / RAIN; EXTRA CARS IN WORLD TOUR with CUSTOM or BETA: below)
    CHECK(all == (kExtrasMask & ~(kExtraNightWorldTour | kExtraRainWorldTour | kExtraWorldTourCars | kExtraCount | kExtraPartyCount | kExtraCustomRivals |
                                 kExtraCustomInSeries | kExtraMixedTraffic)));   // (extrascount, achl10n: below; customrivals, custcars, mixedtraffic: above)
    {   // achl10n: PARTY MODES PROGRESS (row 728, ini party_modes_count): its own bit, off by default, not in "all"
        Settings s;
        CHECK(!s.party_modes_count && (extras_bits(s) & kExtraPartyCount) == 0);
        CHECK(apply_edit(s, Edit{728, 1, 0, false}) && s.party_modes_count && extras_bits(s) == (extras_bits(Settings{}) | kExtraPartyCount));
        CHECK(from_ini(to_ini(s)).party_modes_count && from_ini("party_modes_count = 1\n").party_modes_count);
        CHECK((kExtrasAll & kExtraPartyCount) == 0 && (kExtrasMask & kExtraPartyCount) != 0);
    }
    {   // unlockall: UNLOCK EVERYTHING (row 780, ini unlock_everything): off by default, not in the EXTRAS word (b3r_unlock_everything)
        Settings s;
        CHECK(!s.unlock_everything);
        CHECK(apply_edit(s, Edit{780, 1, 0, false}) && s.unlock_everything && extras_bits(s) == extras_bits(Settings{}));
        CHECK(from_ini(to_ini(s)).unlock_everything && from_ini("unlock_everything = 1\n").unlock_everything);
    }
    CHECK((kExtrasAll & (kExtraNight | kExtraRain | kExtraNightWorldTour | kExtraRainWorldTour)) == 0);   // "all": not the experimental ones
    CHECK((kExtrasAll & kExtraWorldTourCars) == 0 && (kExtrasMask & kExtraWorldTourCars) != 0);   // (nor wtextra's: older recordings)
    CHECK(rows == 21 + 2 + 5 + 6 + 1 + 2 + 1 + 1 + 1 + 1 + 1 + 3 + 1 + 1 + 1 + 4);   // (+4: aiopts' CATCH-UP, RIVAL AGGRESSION, RIVAL FIGHTS, TRAFFIC MANNERS)   // (+1: wtcolours' RIVAL COLOURS IN WORLD TOUR)   // (+1: unlockall's UNLOCK EVERYTHING)   // (+1: trackroom's TRACK SHOWROOM)   // (+3: trafficboom's CRASHING MASS, TRAFFIC EXPLOSIONS, CRASHBREAKER TIERS)   // (+1: achl10n's PARTY MODES PROGRESS)   // (+1: records5's ACHIEVEMENT POPUPS)   // (+1: extrascount's PROGRESS row)   // (+2: wttraffic's WORLD TOUR rows)   // (+1: wreckcontact's WRECK CONTACT)   // (+1: nemesisagg's NEMESIS AGGRESSION)
    // EXPERIMENTAL NIGHT / RAIN, each combination: MOON (GRAPHICS > LIGHTING) and NIGHT IN WORLD TOUR with NIGHT, RAIN
    // VOLUME (AUDIO) and RAIN IN WORLD TOUR with RAIN; the World Tour values in the word only with their row
    for (int k = 0; k < 4; ++k) {
        Settings s;
        s.extra_night = k & 1;
        s.extra_rain = k & 2;
        s.night_world_tour = 2;
        s.rain_world_tour = 1;
        int moon = 0, rainv = 0, nwt = 0, rwt = 0;
        for (const Tab& tb : build_content(s, env_hd(true)).tabs)
            for (const Row& r : tb.rows) {
                moon += r.label == "MOON"; rainv += r.label == "RAIN VOLUME";
                nwt += r.label == "NIGHT IN WORLD TOUR"; rwt += r.label == "RAIN IN WORLD TOUR";
            }
        CHECK(moon == (s.extra_night ? 1 : 0) && nwt == moon && rainv == (s.extra_rain ? 1 : 0) && rwt == rainv);
        const std::uint32_t w = extras_bits(s);
        CHECK(extras_world_tour_night(w) == (s.extra_night ? 2 : 0) && extras_world_tour_rain(w) == (s.extra_rain ? 1 : 0));
        CHECK(from_ini(to_ini(s)) == s);
    }   // the new rows, the two limits, GAMEPLAY's five, PARTY MODES' six, RACE REPLAY
    for (const Row& r : x->rows) {   // the inverted rows: On is the change; through the file and the page again
        Settings s;
        const bool idle = r.label == "NO IDLE PAUSE", event = r.label == "NO EVENT TIME LIMIT";
        if (!idle && !event) continue;
        CHECK(r.value == 0);   // Off: the game's limit
        CHECK(apply_edit(s, Edit{r.id, 1, 0, false}));
        CHECK(idle ? (!s.idle_pause && s.long_event_end) : (!s.long_event_end && s.idle_pause));
        CHECK(to_ini(s).find(idle ? "idle_pause = false" : "long_event_end = false") != std::string::npos);
        const Settings back = from_ini(to_ini(s));
        CHECK(back == s);
        for (const Tab& t : build_content(back, env_hd(true)).tabs)
            for (const Row& q : t.rows) if (q.id == r.id) CHECK(q.value == 1);   // shown On
        CHECK(apply_edit(s, Edit{r.id, 0, 0, false}) && s.idle_pause && s.long_event_end);   // Off: the game's again
        CHECK(from_ini(idle ? "idle_pause = false\n" : "long_event_end = false\n") == back);   // an older file's Off: On here
    }
    // the SELECT OPTIONS rows' bits are their RaceRow indices (race_choice.h; 2 ROAD RAGE's RIVALS; TIME OF DAY 3 is not an extra)
    CHECK(kExtraTraffic == 1u << 0 && kExtraLaps == 1u << 1 && kExtraTimedElimination == 1u << 4 && kExtraTrafficCheck == 1u << 12);
    CHECK((kExtraRaceRows & 0x8u) == 0 && kExtraRoadRageRivals == 1u << 2 && (kExtrasAll & kExtraRaceRows) == kExtraRaceRows);
}

TEST(extras_older_install_extra_cars) {
    // a version 1 / 2 file: the CUSTOM / BETA series wait for their folders (-1, counted on); a version 3 file as written
    int v = 0;
    Settings s = from_ini("version = 2\nmsaa = 4\n", nullptr, &v);
    CHECK(v == 2 && s.extra_custom_cars == -1 && s.extra_beta_cars == -1);
    CHECK((extras_bits(s) & (kExtraCustomCars | kExtraBetaCars)) == (kExtraCustomCars | kExtraBetaCars));
    CHECK(from_ini("version = 1\n").extra_custom_cars == -1);
    CHECK(from_ini("version = 3\n").extra_custom_cars == -1);   // (slowcpu's version: before EXTRAS too)
    CHECK(from_ini("version = 4\n").extra_custom_cars == 0 && from_ini("\n").extra_beta_cars == 0);
    CHECK(from_ini("version = 4\nextra_custom_cars = 1\n").extra_custom_cars == 1);
    Settings r = s;
    CHECK(resolve_extra_cars(r, true, false) && r.extra_custom_cars == 1 && r.extra_beta_cars == 0);
    CHECK(!resolve_extra_cars(r, false, true) && r.extra_custom_cars == 1 && r.extra_beta_cars == 0);   // once only
    CHECK(to_ini(r).find("extra_custom_cars = 1") != std::string::npos && to_ini(r).find("version = 5") != std::string::npos);
    std::vector<std::string> w;
    CHECK(from_ini("extra_custom_cars = 2\n", &w).extra_custom_cars == 0 && w.size() == 1);
}

// The ini's steps together (version 4): each keyed "version > 0 && version < N" -- a v1 / v2 file gets slowcpu's
// (frame_cap 0 -> Auto) and extras' (CUSTOM / BETA -1), a v3 file extras' alone (its frame_cap 0 the player's Unlimited),
// a v4 file neither, a file without `version` neither
// extrastart (pre4): where the PC settings are read -- the renderer and its getters asked before it has loaded them
// (native_play's setup) by one rule: --settings, else a window run's user pc_settings.ini, never an offscreen run's
TEST(settings_path_rule) {
    using b3settings::settings_path_for;
    CHECK(settings_path_for("given.ini", true, false, false, "/u/") == "given.ini");
    CHECK(settings_path_for("given.ini", false, true, true, "") == "given.ini");
    CHECK(settings_path_for("", true, false, false, "/u/") == "/u/pc_settings.ini");   // the window run
    CHECK(settings_path_for("", true, true, false, "/u/").empty());    // offscreen (tests): never the user's
    CHECK(settings_path_for("", false, false, false, "/u/").empty());  // not the native game's window
    CHECK(settings_path_for("", true, false, true, "/u/").empty());    // $B3_NO_USER_SETTINGS
    CHECK(settings_path_for("", true, false, false, "").empty());      // no user folder
}

TEST(ini_versions_every_step) {
    for (int v : {1, 2}) {
        const Settings s = from_ini("version = " + std::to_string(v) + "\nframe_cap = 0\n");
        CHECK(s.frame_cap == kFrameCapAuto && s.extra_custom_cars == -1 && s.extra_beta_cars == -1);
    }
    const Settings v3 = from_ini("version = 3\nframe_cap = 0\n");
    CHECK(v3.frame_cap == 0 && v3.extra_custom_cars == -1 && v3.extra_beta_cars == -1);
    const Settings v4 = from_ini("version = 4\nframe_cap = 0\n");
    CHECK(v4.frame_cap == 0 && v4.extra_custom_cars == 0 && v4.extra_beta_cars == 0);
    const Settings none = from_ini("frame_cap = 0\n");
    CHECK(none.frame_cap == 0 && none.extra_custom_cars == 0);
}

TEST(ini_version_2_series_shoulders_on) {
    // 2026-11-23: the ini's version 1 -> 2. A version 1 file wrote series_shoulders = 0 only because 0 was the default:
    // read as 1. A version 2 file's 0 is the player's Off; a file without `version` (by hand, a test's) as it says.
    CHECK(kIniVersion == 5 && to_ini(Settings{}).find("\nversion = 5\n") != std::string::npos);
    CHECK(from_ini("version = 1\nseries_shoulders = 0\n").series_shoulders == 1);
    CHECK(from_ini("version = 1\nseries_shoulders = 1\n").series_shoulders == 1);
    CHECK(from_ini("version = 1\n").series_shoulders == 1);
    CHECK(from_ini("version = 2\nseries_shoulders = 0\n").series_shoulders == 0);
    CHECK(from_ini("series_shoulders = 0\n").series_shoulders == 0);
    // an old install's whole file: everything else as written
    Settings old;
    old.series_shoulders = 0;
    old.msaa = 8;
    old.ghost = 1;
    std::string text = to_ini(old);
    text.replace(text.find("version = 5"), 11, "version = 1");
    Settings want = old;
    want.series_shoulders = 1;
    want.extra_custom_cars = want.extra_beta_cars = -1;   // extras: a version 1 / 2 file's extra cars wait for their folders
    std::vector<std::string> w;
    CHECK(from_ini(text, &w) == want && w.empty());
}

TEST(ini_version_5_car_detail_highest_once) {
    // 1.5.2: the ini's version 4 -> 5. An older file's car_detail_highest = false was the old default: read as Highest
    // (once; a version 5 file's false is kept). A player on PS2 ORIGINAL / LOW / MEDIUM keeps the preset (with the game's
    // TRAFFIC DISTANCE); a file without `version` as it says
    for (int v : {1, 2, 3, 4}) {
        const std::string head = "version = " + std::to_string(v) + "\n";
        const Settings s = from_ini(head + "car_detail_highest = false\n");
        CHECK(s.car_detail_highest && s.traffic_distance == 1);
        CHECK(from_ini(head + "car_detail_highest = true\n").car_detail_highest);
    }
    CHECK(!from_ini("version = 5\ncar_detail_highest = false\n").car_detail_highest);
    CHECK(!from_ini("car_detail_highest = false\n").car_detail_highest);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium}) {
        std::string text = to_ini(with_preset(Settings{}, p));
        text.replace(text.find("version = 5"), 11, "version = 4");
        text.erase(text.find("traffic_distance = 0\n"), 21);   // 1.5.1's file: no TRAFFIC DISTANCE
        const Settings s = from_ini(text);
        CHECK(!s.car_detail_highest && s.traffic_distance == 0 && matching_preset(s) == p);
    }
    Settings mine;   // a 1.5.1 player on High with the game's LODs: High now
    mine.car_detail_highest = false;
    std::string text = to_ini(mine);
    text.replace(text.find("version = 5"), 11, "version = 4");
    text.erase(text.find("traffic_distance = 1\n"), 21);
    CHECK(from_ini(text) == Settings{} && matching_preset(from_ini(text)) == Preset::kHigh);
}

TEST(series_shoulders_row) {
    // carsel1 (src/native/input_keys.h ShoulderSeries): CAR SERIES ON L1 / R1 Off / On (default On since 2026-11-23), row
    // 200, in CAR > GARAGE; in the file, untouched by the presets (PS2 ORIGINAL too: input, not graphics)
    const Settings d{};
    CHECK(d.series_shoulders == 1 && to_ini(d).find("series_shoulders = 1") != std::string::npos);
    for (int v : {0, 1}) {   // Off chosen now is kept (the file says version 2)
        Settings s;
        s.series_shoulders = v;
        CHECK(from_ini(to_ini(s)) == s);
        for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) CHECK(with_preset(s, p).series_shoulders == v);
        CHECK(matching_preset(s) == Preset::kHigh);
    }
    std::vector<std::string> w;
    CHECK(from_ini("series_shoulders = 2\n", &w).series_shoulders == 1 && w.size() == 1);
    for (const Env& env : {env_hd(true), Env{}}) {
        const Tab* in = nullptr;
        const Content c = build_content(Settings{}, env);
        for (const Tab& t : c.tabs) if (t.label == "CAR") in = &t;   // settingsui: CAR > GARAGE
        CHECK(in != nullptr);
        if (!in) return;
        std::size_t strength = 0, row = 0, ghost = 0;
        for (std::size_t i = 0; i < in->rows.size(); ++i) {
            const Row& r = in->rows[i];
            Settings x;
            if (r.label == "GARAGE CAMERA") strength = i;
            if (r.kind == RowKind::kSection && r.label == "GARAGE") ghost = i;
            if (r.label == "CAR SERIES ON L1 / R1") {
                row = i;
                CHECK(r.id == 200 && r.kind == RowKind::kChoice && r.values.size() == 2 && r.values[0] == "Off" && r.values[1] == "On" &&
                      r.value == 1 && !r.disabled);
                CHECK(r.description.find("input") != std::string::npos);   // says it changes the game's input
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.series_shoulders == 1);
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && x.series_shoulders == 0);
            }
        }
        // settingsui: CAR > GARAGE: GARAGE CAMERA, then CAR SERIES ON L1 / R1, then (carstats1) CAR STATS, the tab's last row
        CHECK(ghost > 0 && strength == ghost + 1 && row == strength + 1 && row + 2 == in->rows.size());
        Settings off;
        off.series_shoulders = 0;
        for (const Tab& t : build_content(off, env).tabs)
            for (const Row& r : t.rows)
                if (r.label == "CAR SERIES ON L1 / R1") CHECK(r.value == 0);
    }
}

// garagecam1 (src/b3replay/garagecam.h): GARAGE CAMERA, on by default, drawn only; the ini key, the row, the presets keep it
TEST(garage_camera_row) {
    const Settings d;
    Settings o;
    o.garage_camera = false;
    CHECK(d.garage_camera && to_ini(d).find("garage_camera") != std::string::npos && !from_ini(to_ini(o)).garage_camera);
    CHECK(!from_ini("garage_camera = 0\n").garage_camera && from_ini("").garage_camera);
    Settings off;
    off.garage_camera = false;
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) CHECK(!with_preset(off, p).garage_camera);
    for (const Env& env : {env_hd(true), Env{}}) {
        int seen = 0;
        for (const Tab& t : build_content(Settings{}, env).tabs)
            for (const Row& r : t.rows)
                if (r.label == "GARAGE CAMERA") {
                    ++seen;
                    CHECK(t.label == "CAR" && r.id == 290 && r.value == 1 && !r.disabled);
                    CHECK(r.description.find("right stick") != std::string::npos && r.description.find("The game is unchanged.") != std::string::npos);
                    Settings x;
                    CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && !x.garage_camera);
                    CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.garage_camera);
                }
        CHECK(seen == 1);
    }
}

// orbitcam1 (src/b3replay/orbitcam.h): ORBIT CAMERA, on by default, drawn only; DISPLAY > CAMERA after CAMERA HEIGHT,
// row 440; the ini key; the presets keep it
TEST(orbit_camera_row) {
    const Settings d;
    Settings o;
    o.orbit_camera = false;
    CHECK(d.orbit_camera && to_ini(d).find("orbit_camera") != std::string::npos && !from_ini(to_ini(o)).orbit_camera);
    CHECK(!from_ini("orbit_camera = 0\n").orbit_camera && from_ini("").orbit_camera);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) CHECK(!with_preset(o, p).orbit_camera);
    for (const Env& env : {env_hd(true), Env{}}) {
        int seen = 0;
        for (const Tab& t : build_content(Settings{}, env).tabs)
            for (std::size_t k = 0; k < t.rows.size(); ++k) {
                const Row& r = t.rows[k];
                if (r.label != "ORBIT CAMERA") continue;
                ++seen;
                CHECK(r.id == 440 && r.value == 1 && !r.disabled && k > 0 && t.rows[k - 1].label == "CAMERA HEIGHT");
                CHECK(r.description.find("right stick") != std::string::npos && r.description.find("PlayStation") != std::string::npos &&
                      r.description.find("The game is unchanged.") != std::string::npos);
                Settings x;
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && !x.orbit_camera);
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.orbit_camera);
            }
        CHECK(seen == 1);
    }
}

// carstats1 / blinkers1 / rrparts1: CAR STATS (CAR > GARAGE, More by default, 490), TURN SIGNALS (CAR > CAR LOOK, Off, 491), ROAD RAGE PARTS
// (GAME > GAMEPLAY, Game, 492); the ini keys; the presets keep them
TEST(stats_signals_parts_rows) {
    const Settings d;
    CHECK(d.car_stats == 1 && d.turn_signals == 0 && d.road_rage_parts == 0);
    Settings o;
    o.car_stats = 0;
    o.turn_signals = 1;
    o.road_rage_parts = 1;
    const Settings b = from_ini(to_ini(o));
    CHECK(b.car_stats == 0 && b.turn_signals == 1 && b.road_rage_parts == 1);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) {
        const Settings w = with_preset(o, p);
        CHECK(w.car_stats == 0 && w.turn_signals == 1 && w.road_rage_parts == 1);
    }
    const struct { const char* label; std::uint32_t id; int def; const char* before; } rows[] = {
        {"CAR STATS", 490, 1, "CAR SERIES ON L1 / R1"}, {"TURN SIGNALS", 491, 0, "REFLECTION MAP"}, {"ROAD RAGE PARTS", 492, 0, "DEFORMATION"}};
    for (const auto& want : rows)
        for (const Env& env : {env_hd(true), Env{}}) {
            int seen = 0;
            for (const Tab& t : build_content(Settings{}, env).tabs)
                for (std::size_t k = 0; k < t.rows.size(); ++k) {
                    const Row& r = t.rows[k];
                    if (r.label != want.label) continue;
                    ++seen;
                    CHECK(r.id == want.id && r.value == std::size_t(want.def) && k > 0 && t.rows[k - 1].label == want.before);
                    Settings x;
                    CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && apply_edit(x, Edit{r.id, 0, 0, false}));
                }
            CHECK(seen == 1);
        }
    CHECK(from_ini("road_rage_parts = 1\n").road_rage_parts == 1);
}

TEST(reflect2_rows) {
    // reflect2 (docs/car-shading.md §10): REFLECTION DISTANCE / DETAIL / UPDATE (CAR > CAR LOOK after CAR REFLECTIONS,
    // 610-612): the game's map by default and on HIGH (the defaults), MEDIUM, LOW, PS2; ULTRA 200 m with the props
    const Settings d;
    CHECK(d.reflect_distance == 0 && d.reflect_detail == 0 && d.reflect_update == 0);
    Settings o;
    o.reflect_distance = 2;
    o.reflect_detail = 2;
    o.reflect_update = 1;
    const Settings b = from_ini(to_ini(o));
    CHECK(b.reflect_distance == 2 && b.reflect_detail == 2 && b.reflect_update == 1);
    o.reflect_resolution = 1;
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh}) {
        const Settings w = with_preset(o, p);
        CHECK(w.reflect_distance == 0 && w.reflect_detail == 0 && w.reflect_update == 0 && w.reflect_resolution == 0);
    }
    const Settings u = with_preset(Settings{}, Preset::kUltra);
    CHECK(u.reflect_distance == 1 && u.reflect_detail == 2 && u.reflect_update == 0 && u.reflect_resolution == 1);
    CHECK(d.reflect_resolution == 0);
    CHECK(matching_preset(u) == Preset::kUltra && matching_preset(Settings{}) == Preset::kHigh);
    const struct { const char* label; std::uint32_t id; std::size_t values; const char* before; } rows[] = {
        {"REFLECTION DISTANCE", 610, 3, "CAR REFLECTIONS"}, {"REFLECTION DETAIL", 611, 3, "REFLECTION DISTANCE"},
        {"REFLECTION UPDATE", 612, 2, "REFLECTION DETAIL"}, {"REFLECTION RESOLUTION", 614, 2, "REFLECTION UPDATE"}};
    for (const auto& want : rows)
        for (const Env& env : {env_hd(true), Env{}}) {
            int seen = 0;
            for (const Tab& t : build_content(Settings{}, env).tabs)
                for (std::size_t k = 0; k < t.rows.size(); ++k) {
                    const Row& r = t.rows[k];
                    if (r.label != want.label) continue;
                    ++seen;
                    CHECK(r.id == want.id && r.value == 0 && r.values.size() == want.values && k > 0 && t.rows[k - 1].label == want.before);
                    Settings x;
                    CHECK(apply_edit(x, Edit{r.id, want.values - 1, 0, false}));
                }
            CHECK(seen == 1);
        }
    Settings x;
    CHECK(apply_edit(x, Edit{610, 2, 0, false}) && x.reflect_distance == 2);
    CHECK(apply_edit(x, Edit{611, 1, 0, false}) && x.reflect_detail == 1);
    CHECK(apply_edit(x, Edit{611, 2, 0, false}) && x.reflect_detail == 2);
    CHECK(apply_edit(x, Edit{612, 1, 0, false}) && x.reflect_update == 1);
    CHECK(apply_edit(x, Edit{614, 1, 0, false}) && x.reflect_resolution == 1);
    CHECK(from_ini("reflect_distance = 9\n").reflect_distance <= 2);
}

TEST(prop_shadows_row) {
    // propshadow1: PROP SHADOWS (GRAPHICS > LIGHTING after SUN SHADOWS, 613), off by default, saved, no preset touches it
    CHECK(!Settings{}.prop_shadows);
    Settings o;
    o.prop_shadows = true;
    CHECK(from_ini(to_ini(o)).prop_shadows);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) CHECK(with_preset(o, p).prop_shadows);
    for (const Env& env : {env_hd(true), Env{}}) {
        int seen = 0;
        for (const Tab& t : build_content(Settings{}, env).tabs)
            for (std::size_t k = 0; k < t.rows.size(); ++k)
                if (t.rows[k].label == "PROP SHADOWS") {
                    ++seen;
                    CHECK(t.rows[k].id == 613 && t.rows[k].value == 0 && k > 0 && t.rows[k - 1].label == "SUN SHADOWS");
                }
        CHECK(seen == 1);
    }
    Settings x;
    CHECK(apply_edit(x, Edit{613, 1, 0, false}) && x.prop_shadows);
}

TEST(hudmods_rows) {
    // hudmods (remaster-features §29): RPM METER / BOOST BAR SHAKE (DISPLAY > RACE HUD, 450 / 451) and TAKEDOWN STREAK
    // PITCH (AUDIO > RACE SOUNDS, 452): off by default, saved, not touched by the presets
    const Settings d;
    CHECK(!d.rpm_meter && !d.boost_shake && !d.takedown_pitch);
    Settings o;
    o.rpm_meter = o.boost_shake = o.takedown_pitch = true;
    const Settings back = from_ini(to_ini(o));
    CHECK(back.rpm_meter && back.boost_shake && back.takedown_pitch);
    CHECK(to_ini(d).find("rpm_meter = 0") != std::string::npos || to_ini(d).find("rpm_meter = false") != std::string::npos);
    CHECK(from_ini("takedown_pitch = 1\n").takedown_pitch && !from_ini("").takedown_pitch);
    // issue #43: BOOST MESSAGES (DISPLAY > RACE HUD, 454): Shown by default, 0 / 1 saved, not touched by the presets
    CHECK(d.boost_messages == 0 && from_ini("boost_messages = 1\n").boost_messages == 1 && from_ini("boost_messages = 7\n").boost_messages <= 1);
    {
        Settings h;
        h.boost_messages = 1;
        CHECK(from_ini(to_ini(h)).boost_messages == 1);
        for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kUltra}) CHECK(with_preset(h, p).boost_messages == 1);
        Settings x;
        CHECK(apply_edit(x, Edit{454, 1, 0, false}) && x.boost_messages == 1 && apply_edit(x, Edit{454, 0, 0, false}) && x.boost_messages == 0);
        int found = 0;
        for (const Tab& t : build_content(Settings{}, Env{}).tabs)
            for (std::size_t k = 0; k < t.rows.size(); ++k)
                if (t.rows[k].id == 454) {
                    ++found;
                    CHECK(t.label == "DISPLAY" && t.rows[k].label == "BOOST MESSAGES" && t.rows[k - 1].label == "BOOST BAR SHAKE" && t.rows[k].value == 0 &&
                          t.rows[k].description.find("Drawn only.") != std::string::npos);
                }
        CHECK(found == 1);
    }
    {   // POP-UPS (DISPLAY > RACE HUD, 457, after BOOST MESSAGES): Shown by default, 0 / 1 saved, not touched by the presets
        CHECK(d.popups == 0 && from_ini("popups = 1\n").popups == 1 && from_ini("popups = 7\n").popups <= 1);
        Settings h;
        h.popups = 1;
        CHECK(from_ini(to_ini(h)).popups == 1);
        for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kUltra}) CHECK(with_preset(h, p).popups == 1);
        Settings x;
        CHECK(apply_edit(x, Edit{457, 1, 0, false}) && x.popups == 1 && apply_edit(x, Edit{457, 0, 0, false}) && x.popups == 0);
        int found = 0;
        for (const Tab& t : build_content(Settings{}, Env{}).tabs)
            for (std::size_t k = 0; k < t.rows.size(); ++k)
                if (t.rows[k].id == 457) {
                    ++found;
                    CHECK(t.label == "DISPLAY" && t.rows[k].label == "POP-UPS" && t.rows[k - 1].label == "BOOST MESSAGES" && t.rows[k].value == 0 &&
                          t.rows[k].description.find("Drawn only.") != std::string::npos);
                }
        CHECK(found == 1);
    }
    {   // issues #42 / #20: DJ IN SINGLE EVENT (455) and DJ TALKS (456, page.h kRowDjTiming) in AUDIO > DJ
        Settings x;
        CHECK(!x.dj_single_event && x.dj_timing == 0);
        CHECK(apply_edit(x, Edit{455, 1, 0, false}) && x.dj_single_event);
        CHECK(apply_edit(x, Edit{kRowDjTiming, 1, 0, false}) && x.dj_timing == 1);
        CHECK(apply_edit(x, Edit{kRowDjTiming, 2, 0, false}) && x.dj_timing == 1);   // Never: the host's (the game's option)
        const Settings back = from_ini(to_ini(x));
        CHECK(back.dj_single_event && back.dj_timing == 1 && from_ini("dj_timing = 2\n").dj_timing <= 1);
        auto row = [](const Settings& st, const Env& e, std::size_t& n, std::size_t& value, std::string& desc) {
            n = 0;
            for (const Tab& t : build_content(st, e).tabs)
                for (const Row& r : t.rows)
                    if (r.id == kRowDjTiming) { n = r.values.size(); value = r.value; desc = r.description; return true; }
            return false;
        };
        std::size_t n = 0, value = 0;
        std::string desc;
        Env launcher;   // no game: Any time / Between songs only
        CHECK(row(x, launcher, n, value, desc) && n == 2 && value == 1 && desc.find("Sound only.") != std::string::npos);
        Env on;
        on.game_dj = 1;
        CHECK(row(x, on, n, value, desc) && n == 3 && value == 1);
        Env off;
        off.game_dj = 0;
        CHECK(row(x, off, n, value, desc) && n == 3 && value == 2);   // the game's DJ off: Never
    }
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) {
        const Settings w = with_preset(o, p);
        CHECK(w.rpm_meter && w.boost_shake && w.takedown_pitch);
    }
    for (const Env& env : {env_hd(true), Env{}}) {
        int seen = 0;
        for (const Tab& t : build_content(Settings{}, env).tabs)
            for (std::size_t k = 0; k < t.rows.size(); ++k) {
                const Row& r = t.rows[k];
                const bool rpm = r.label == "RPM METER", shake = r.label == "BOOST BAR SHAKE", pitch = r.label == "TAKEDOWN STREAK PITCH";
                if (!rpm && !shake && !pitch) continue;
                ++seen;
                CHECK(r.value == 0 && !r.disabled && k > 0);
                if (rpm) CHECK(r.id == 450 && t.label == "DISPLAY" && t.rows[k - 1].label == "RACE HUD" && r.description.find("Drawn only.") != std::string::npos);
                if (shake) CHECK(r.id == 451 && t.rows[k - 1].label == "RPM METER");
                if (pitch) CHECK(r.id == 452 && t.rows[k - 1].label == "RACE SOUNDS" && r.description.find("Sound only.") != std::string::npos);
                Settings x;
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && (rpm ? x.rpm_meter : shake ? x.boost_shake : x.takedown_pitch));
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && !(rpm ? x.rpm_meter : shake ? x.boost_shake : x.takedown_pitch));
            }
        CHECK(seen == 3);
    }
}

// orbitcam2: ORBIT STYLE (Look / Swing, default Look), row 441 after ORBIT CAMERA, disabled with ORBIT CAMERA Off
TEST(orbit_style_row) {
    const Settings d;
    CHECK(d.orbit_style == 0 && to_ini(d).find("orbit_style") != std::string::npos);
    Settings o;
    o.orbit_style = 1;
    CHECK(from_ini(to_ini(o)).orbit_style == 1 && from_ini("orbit_style = 5\n").orbit_style == 0);
    for (const bool on : {true, false}) {
        Settings s;
        s.orbit_camera = on;
        int seen = 0;
        for (const Tab& t : build_content(s, env_hd(true)).tabs)
            for (std::size_t k = 0; k < t.rows.size(); ++k) {
                const Row& r = t.rows[k];
                if (r.label != "ORBIT STYLE") continue;
                ++seen;
                CHECK(r.id == 441 && r.value == 0 && r.disabled == !on && k > 0 && t.rows[k - 1].label == "ORBIT CAMERA");
                Settings x;
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.orbit_style == 1);
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && x.orbit_style == 0);
            }
        CHECK(seen == 1);
    }
}

// gh36 (issue #36): ORBIT RETURN, Eased by default (as before), drawn only; after ORBIT STYLE, row 442, disabled with ORBIT
// CAMERA Off; the ini key (0..2); the presets keep it
TEST(orbit_return_row) {
    const Settings d;
    CHECK(d.orbit_return == 0 && to_ini(d).find("orbit_return") != std::string::npos);
    Settings o;
    o.orbit_return = 2;
    CHECK(from_ini(to_ini(o)).orbit_return == 2 && from_ini("orbit_return = 7\n").orbit_return == 0);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) CHECK(with_preset(o, p).orbit_return == 2);
    for (const bool on : {true, false}) {
        Settings s;
        s.orbit_camera = on;
        int seen = 0;
        for (const Tab& t : build_content(s, env_hd(true)).tabs)
            for (std::size_t k = 0; k < t.rows.size(); ++k) {
                const Row& r = t.rows[k];
                if (r.label != "ORBIT RETURN") continue;
                ++seen;
                CHECK(r.id == 442 && r.value == 0 && r.disabled == !on && k > 0 && t.rows[k - 1].label == "ORBIT STYLE");
                CHECK(r.description.find("Drawn only.") != std::string::npos);
                Settings x;
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.orbit_return == 1);
                CHECK(apply_edit(x, Edit{r.id, 2, 0, false}) && x.orbit_return == 2);
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && x.orbit_return == 0);
            }
        CHECK(seen == 1);
    }
}

// gh35 (src/b3replay/rivalpaint.h): RIVAL PAINT, Game by default, drawn only; CAR > RIVALS (its own section, after player 2's
// paint), row 296; the ini key; the presets keep it
TEST(rival_paint_row) {
    const Settings d;
    CHECK(d.rival_paint == 0 && to_ini(d).find("rival_paint") != std::string::npos);
    Settings o;
    o.rival_paint = 1;
    CHECK(from_ini(to_ini(o)).rival_paint == 1 && from_ini("rival_paint = 3\n").rival_paint == 0);
    CHECK(from_ini("rival_paint = 2\n").rival_paint == 2);   // rivalpercar: Per car
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) CHECK(with_preset(o, p).rival_paint == 1);
    int seen = 0;
    for (const Tab& t : build_content(Settings{}, env_hd(true)).tabs)
        for (std::size_t k = 0; k < t.rows.size(); ++k) {
            const Row& r = t.rows[k];
            if (r.label != "RIVAL PAINT") continue;
            ++seen;
            CHECK(t.label == "CAR" && r.id == 296 && r.value == 0 && !r.disabled && k > 0 && t.rows[k - 1].label == "RIVALS");
            CHECK(r.description.find("Drawn only.") != std::string::npos);
            Settings x;
            CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.rival_paint == 1);
            CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && x.rival_paint == 0);
        }
    CHECK(seen == 1);
}

// gh37 (src/b3replay/lampdamage.h): HEADLIGHT DAMAGE, Off by default, drawn only; CAR > CAR LOOK after TURN SIGNALS, row
// 297; the ini key; the presets keep it
TEST(headlight_damage_row) {
    const Settings d;
    CHECK(d.headlight_damage == 0 && to_ini(d).find("headlight_damage") != std::string::npos);
    Settings o;
    o.headlight_damage = 1;
    CHECK(from_ini(to_ini(o)).headlight_damage == 1 && from_ini("headlight_damage = 4\n").headlight_damage == 0);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) CHECK(with_preset(o, p).headlight_damage == 1);
    int seen = 0;
    for (const Tab& t : build_content(Settings{}, env_hd(true)).tabs)
        for (std::size_t k = 0; k < t.rows.size(); ++k) {
            const Row& r = t.rows[k];
            if (r.label != "HEADLIGHT DAMAGE") continue;
            ++seen;
            CHECK(t.label == "CAR" && r.id == 297 && r.value == 0 && !r.disabled && k > 0 && t.rows[k - 1].label == "TURN SIGNALS");
            CHECK(r.description.find("Road Rage") != std::string::npos && r.description.find("Drawn only.") != std::string::npos);
            Settings x;
            CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.headlight_damage == 1);
            CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && x.headlight_damage == 0);
        }
    CHECK(seen == 1);
}

// camroll1 (src/b3replay/orbitcam.h ChaseRoll): CAMERA ROLL, Off by default, drawn only; DISPLAY > CAMERA after ORBIT STYLE,
// row 460; the ini key; the presets keep it
TEST(camera_roll_row) {
    const Settings d;
    Settings o;
    o.camera_roll = 2;
    CHECK(d.camera_roll == 0 && to_ini(d).find("camera_roll") != std::string::npos && from_ini(to_ini(o)).camera_roll == 2);
    CHECK(from_ini("camera_roll = 1\n").camera_roll == 1 && from_ini("").camera_roll == 0);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) CHECK(with_preset(o, p).camera_roll == 2);
    for (const Env& env : {env_hd(true), Env{}}) {
        int seen = 0;
        for (const Tab& t : build_content(Settings{}, env).tabs)
            for (std::size_t k = 0; k < t.rows.size(); ++k) {
                const Row& r = t.rows[k];
                if (r.label != "CAMERA ROLL") continue;
                ++seen;
                CHECK(r.id == 460 && r.value == 0 && !r.disabled && k > 0 && t.rows[k - 1].label == "ORBIT RETURN");   // (gh36: after ORBIT RETURN)
                CHECK(r.description.find("corners") != std::string::npos && r.description.find("The game is unchanged.") != std::string::npos);
                Settings x;
                CHECK(apply_edit(x, Edit{r.id, 2, 0, false}) && x.camera_roll == 2);
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && x.camera_roll == 0);
            }
        CHECK(seen == 1);
    }
}

// finishcam1 (src/b3replay/finishcam.h): FINISH CAMERA, Game by default, drawn only; DISPLAY > CAMERA after CAMERA ROLL,
// row 461; the ini key; the presets keep it
TEST(finish_camera_row) {
    const Settings d;
    Settings o;
    o.finish_camera = 1;
    CHECK(d.finish_camera == 0 && to_ini(d).find("finish_camera") != std::string::npos && from_ini(to_ini(o)).finish_camera == 1);
    CHECK(from_ini("").finish_camera == 0);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) CHECK(with_preset(o, p).finish_camera == 1);
    for (const Env& env : {env_hd(true), Env{}}) {
        int seen = 0;
        for (const Tab& t : build_content(Settings{}, env).tabs)
            for (std::size_t k = 0; k < t.rows.size(); ++k) {
                const Row& r = t.rows[k];
                if (r.label != "FINISH CAMERA") continue;
                ++seen;
                CHECK(r.id == 461 && r.value == 0 && !r.disabled && k > 0 && t.rows[k - 1].label == "CAMERA ROLL");
                CHECK(r.description.find("set pieces") != std::string::npos && r.description.find("The game is unchanged.") != std::string::npos);
                Settings x;
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.finish_camera == 1);
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && x.finish_camera == 0);
            }
        CHECK(seen == 1);
    }
}

// audioq: SOUND OUTPUT (Clean / Original, default Clean), AUDIO > OUTPUT, row 93, in the game and in the launcher; the
// ini key; the presets leave it (they are the picture's)
TEST(sound_output_row) {
    const Settings d;
    CHECK(d.sound_output == 0 && to_ini(d).find("sound_output") != std::string::npos);
    Settings o;
    o.sound_output = 1;
    CHECK(from_ini(to_ini(o)).sound_output == 1 && from_ini("sound_output = 7\n").sound_output == 0);
    CHECK(from_ini("sound_output = 2\n").sound_output == 2);   // soundc C6a: Enhanced
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) CHECK(with_preset(o, p).sound_output == 1);
    for (const Env& env : {env_hd(true), Env{}}) {
        int seen = 0;
        for (const Tab& t : build_content(Settings{}, env).tabs)
            for (const Row& r : t.rows) {
                if (r.label != "SOUND OUTPUT") continue;
                ++seen;
                CHECK(t.label == "AUDIO" && r.id == 93 && r.value == 0 && !r.disabled);
                CHECK(r.description.find("The game is unchanged.") != std::string::npos);
                Settings x;
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.sound_output == 1);
                CHECK(apply_edit(x, Edit{r.id, 2, 0, false}) && x.sound_output == 2);   // soundc C6a: Enhanced
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && x.sound_output == 0);
            }
        CHECK(seen == 1);
    }
}

TEST(gyro_controls_rows) {
    // pad1: the CONTROLS section's gyro rows (ids 305-309) with the controller device only, after the action rows and
    // before RESET; the host applies them (apply_edit leaves them)
    Env env = env_hd(true);
    env.controls.on = true;
    env.controls.device = 0;
    env.controls.actions.push_back({"CROSS", "Z", ""});
    env.controls.gyro = false;
    for (const Tab& t : build_content(Settings{}, env).tabs)
        for (const Row& r : t.rows) CHECK(r.label.find("GYRO") == std::string::npos);
    env.controls.device = 1;
    env.controls.gyro = true;
    env.controls.gyro_mode = 2;
    env.controls.gyro_axis = 1;
    env.controls.gyro_sensitivity = 7;   // 200 %
    env.controls.gyro_dead_zone = 4;
    env.controls.gyro_recentre = 3;
    env.controls.gyro_recentre_labels = {"NONE", "TOUCHPAD", "SELECT", "L3", "R3", "MIC", "PADDLE L1", "PADDLE R1"};
    const Tab* in = nullptr;
    const Content c = build_content(Settings{}, env);
    for (const Tab& t : c.tabs) if (t.label == "CONTROLS") in = &t;
    CHECK(in != nullptr);
    if (!in) return;
    std::size_t action = 0, reset = 0, first = 0, n = 0;
    for (std::size_t i = 0; i < in->rows.size(); ++i) {
        const Row& r = in->rows[i];
        if (r.id == kActionCtlFirst) action = i;
        if (r.id == kActionCtlReset) reset = i;
        if (r.id < kRowCtlGyroMode || r.id > kRowCtlGyroRecentre) continue;
        if (!first) first = i;
        ++n;
        CHECK(r.kind == RowKind::kChoice);
        Settings x;
        CHECK(!apply_edit(x, Edit{r.id, 1, 0, false}) && x == Settings{});
        if (r.id == kRowCtlGyroMode) CHECK(r.label == "GYRO STEERING" && r.values.size() == 3 && r.value == 2);
        if (r.id == kRowCtlGyroAxis) CHECK(r.values.size() == 2 && r.value == 1);
        if (r.id == kRowCtlGyroSensitivity) CHECK(r.values.size() == 12 && r.value == 7 && r.values[7] == "200%" && r.values[0] == "25%");
        if (r.id == kRowCtlGyroDeadZone) CHECK(r.values.size() == 11 && r.value == 4);
        if (r.id == kRowCtlGyroRecentre) CHECK(r.values.size() == 8 && r.value == 3 && r.values[3] == "L3");
    }
    // settingsui: the GYRO section after the bindings and their resets (RESET, RESET ALL CONTROLS)
    CHECK(n == 5 && action > 0 && reset > action && first == reset + 3 && in->rows[first - 1].kind == RowKind::kSection &&
          in->rows[first - 1].label == "GYRO" && first + 5 == in->rows.size());
}

TEST(next_start_rows_and_their_question) {
    // nextstart: the rows read only at the game's start are exactly those whose help says so (bar the launcher's own
    // rows, which a restart of the game does not apply, and two actions); VSYNC is live now
    Env env{};
    env.graphics_api = true;
    env.hd_pack = true;
    env.languages = {{"FR", "Français"}};
    Settings s;
    s.hd_pack_dir = "/packs/SLUS-21050";
    const Content c = build_content(s, env);
    std::size_t marked = 0;
    for (const Tab& t : c.tabs)
        for (const Row& r : t.rows) {
            if (r.kind == RowKind::kSection) continue;
            const bool says = r.description.find("next start") != std::string::npos;
            if (next_start_row(r.id)) {
                ++marked;
                CHECK(says);
                if (!says) std::printf("  %s: next_start_row, but its help does not say so\n", r.label.c_str());
            } else if (says && r.label != "OPEN THE LAUNCHER AT START" && r.label != "PORTABLE MODE" && r.label != "REMOVE HD PACK" &&
                       r.label != "IMPORT SAVE" && r.label != "CUSTOM MUSIC LOUDNESS") {
                CHECK(false);
                std::printf("  %s: its help says the next start, but it is not a next_start_row\n", r.label.c_str());
            }
            if (r.label == "VSYNC") CHECK(!next_start_row(r.id) && !says);
            if (r.label == "TRIGGER RUMBLE") CHECK(!next_start_row(r.id) && !says);   // issue #16: at once (1.6.0), Windows too
        }
    CHECK(marked >= 15);
    // a change seen, in the page's order; nothing when nothing changed
    CHECK(next_start_changes(s, env, s, env).empty());
    Settings t = s;
    t.msaa = s.msaa == 4 ? 2 : 4;
    t.boot_to = 2;
    t.fov = s.fov + 5;   // (live: not asked)
    const std::vector<PendingChange> ch = next_start_changes(s, env, t, env);
    CHECK(ch.size() == 2);
    if (ch.size() == 2) {
        CHECK(ch[0].label == "ANTI-ALIASING" && ch[0].before != ch[0].after);
        CHECK(ch[1].label == "START AT" && ch[1].after == "Main menu, profile 1");
    }
    // SAVE FILE AT START: the file the next start uses (Env::next_profile)
    Env e2 = env;
    e2.profile = 1;
    e2.profile_used = {true, true, false};
    Env e3 = e2;
    e3.next_profile = 2;
    const std::vector<PendingChange> sf = next_start_changes(s, e2, s, e3);
    CHECK(sf.size() == 1 && !sf.empty() && sf[0].label == "SAVE FILE AT START");
    // REVERT: the next-start rows back, the live ones as they are
    revert_next_start(t, s);
    CHECK(t.msaa == s.msaa && t.boot_to == s.boot_to && t.fov == s.fov + 5);
    {   // readfix (N14): HD TEXTURES Off with a folder chosen and no pack loaded: the row is there to turn it on again
        Settings h = s;
        h.hd_textures = false;
        h.hd_pack_dir = "C:/packs/SLUS-21050";
        Env none = env;
        none.hd_pack = false;
        none.xbox_textures = false;
        bool row = false;
        for (const Tab& tb : build_content(h, none).tabs) for (const Row& r : tb.rows) row = row || r.id == kRowIdHdTextures;
        CHECK(row);
        h.hd_pack_dir.clear();
        row = false;
        for (const Tab& tb : build_content(h, none).tabs) for (const Row& r : tb.rows) row = row || r.id == kRowIdHdTextures;
        CHECK(!row);   // (no pack, no folder: no row, as before)
    }
    {   // readfix (R28, N13): every next-start setting back after REVERT (nothing left in the box), a live one as set
        Settings u = s;
        u.latency = s.latency + 1; u.lead = s.lead + 1; u.frames_in_flight = s.frames_in_flight == 2 ? 3 : 2;
        u.msaa = s.msaa == 4 ? 2 : 4; u.filter = s.filter == Filter::kBilinear ? Filter::kAniso16 : Filter::kBilinear;
        u.graphics_api = s.graphics_api + 1; u.hd_textures = !s.hd_textures; u.xbox_textures = !s.xbox_textures;
        u.language = s.language.empty() ? "FR" : ""; u.voices = s.voices ? 0 : 1; u.record_replays = s.record_replays ? 0 : 1;
        u.replays = s.replays ? 0 : 1; u.boot_to = s.boot_to == 2 ? 1 : 2; u.developer_mods = s.developer_mods ? 0 : 1;
        u.extra_custom_cars = s.extra_custom_cars == 1 ? 0 : 1; u.extra_beta_cars = s.extra_beta_cars == 1 ? 0 : 1;
        u.rumble_triggers = !s.rumble_triggers;
        CHECK(!next_start_changes(s, env, u, env).empty());
        revert_next_start(u, s);
        const std::vector<PendingChange> left = next_start_changes(s, env, u, env);
        CHECK(left.empty());
        for (const PendingChange& c : left) std::printf("  REVERT left %s: %s > %s\n", c.label.c_str(), c.before.c_str(), c.after.c_str());
        CHECK(u.rumble_triggers == !s.rumble_triggers);   // (not asked about: kept)
    }
    // the question: KEEP first (the default: a stray confirm never restarts), the race's line, no restart in a replay
    const Content q = restart_ask_content(ch, true, true);
    CHECK(q.tabs.size() == 1);
    if (!q.tabs.empty()) {
        const std::vector<Row>& rows = q.tabs[0].rows;
        std::size_t first = rows.size();
        for (std::size_t i = 0; i < rows.size(); ++i) if (rows[i].kind != RowKind::kSection) { first = i; break; }   // (Menu's first focus)
        CHECK(first < rows.size() && rows[first].id == kActionAskKeep);
        bool restart = false, race = false;
        std::size_t lines = 0;
        for (const Row& r : rows) {
            if (r.id == kActionAskRestart) restart = true, race = r.description.find("race in progress") != std::string::npos;
            if (r.kind == RowKind::kSection) ++lines;   // the changes: section rows (never focused)
        }
        CHECK(restart && race && lines == ch.size());
    }
    const Content ask = restart_ask_content(ch, false, false);   // (tsan1: named -- .tabs[0] of a temporary dies before the loop)
    for (const Row& r : ask.tabs[0].rows) CHECK(r.id != kActionAskRestart);
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"}) {   // every word of the box translated
        // (the change lines are the caller's: PcPage builds them from the rows' own translated label and values)
        for (const std::string& m : untranslated(restart_ask_content(ch, true, true), code)) {
            const bool change_line = m.find("  >  ") != std::string::npos;
            CHECK(change_line);
            if (!change_line) std::printf("  %s untranslated: %s\n", code, m.c_str());
        }
    }
    // the pending marker: a row changed since the start, its value marked and its help told
    Content cm = build_content(t, env);
    Settings started = s;
    started.msaa = s.msaa == 4 ? 2 : 4;
    mark_pending(cm, started, env, "");
    bool seen = false;
    for (const Tab& tb : cm.tabs)
        for (const Row& r : tb.rows)
            if (r.label == "ANTI-ALIASING") {
                seen = true;
                CHECK(r.values[r.value].size() > 2 && r.values[r.value].substr(r.values[r.value].size() - 2) == " *");
                CHECK(r.description.rfind("Changed: applies at the next start.", 0) == 0);
            } else if (r.label == "START AT" && !r.values.empty()) {
                CHECK(r.values[r.value].find('*') == std::string::npos);   // (the same as at the start: not marked)
            }
    CHECK(seen);
}

TEST(record_replays_row) {
    // replay1 (replay files, src/native/replay_file.h): RECORD REPLAYS Off / On in the INTERFACE tab's REPLAYS section,
    // after TIME ATTACK; Off by default (nothing recorded), in the file, untouched by the presets
    const Settings d{};
    CHECK(d.record_replays == 0);
    Settings s;
    s.record_replays = 1;
    CHECK(from_ini(to_ini(s)) == s);
    CHECK(to_ini(s).find("record_replays = 1") != std::string::npos && to_ini(d).find("record_replays = 0") != std::string::npos);
    std::vector<std::string> w;
    CHECK(from_ini("record_replays = 2\n", &w).record_replays == 0 && w.size() == 1);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) CHECK(with_preset(s, p).record_replays == 1);
    CHECK(matching_preset(s) == Preset::kHigh);
    for (const Env& env : {env_hd(true), Env{}}) {
        const Content c = build_content(Settings{}, env);
        const Tab* in = nullptr;
        for (const Tab& t : c.tabs) if (t.label == "GAME") in = &t;   // settingsui: GAME > MODES
        CHECK(in != nullptr);
        if (!in) return;
        std::size_t sec = 0, row = 0, ghost = 0;
        for (std::size_t i = 0; i < in->rows.size(); ++i) {
            const Row& r = in->rows[i];
            if (r.kind == RowKind::kSection && r.label == "MODES") sec = i;
            if (r.label == "GHOST") ghost = i;
            if (r.label == "RECORD REPLAYS") {
                row = i;
                CHECK(r.kind == RowKind::kToggle && r.values.size() == 2 && r.values[0] == "Off" && r.values[1] == "On" && r.value == 0 && !r.disabled);
                Settings x;
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.record_replays == 1);
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && x.record_replays == 0);
            }
        }
        CHECK(sec > 0 && ghost == sec + 1 && row == sec + 3);
        for (const Tab& t : build_content(s, env).tabs)
            for (const Row& r : t.rows)
                if (r.label == "RECORD REPLAYS") CHECK(r.value == 1);
    }
}

TEST(traffic_check_row) {
    // trafficcheck (tools/native/traffic_check.h): TRAFFIC CHECK (2 PLAYERS) Off / Revenge / Extreme in GAME > GAMEPLAY (section 41,
    // row 433), after MODES' RECORD REPLAYS; Off by default (the game's crashes), in the file, untouched by the presets
    const Settings d{};
    CHECK(d.traffic_check == 0);
    Settings s;
    s.traffic_check = 2;
    CHECK(from_ini(to_ini(s)) == s);
    CHECK(to_ini(s).find("traffic_check = 2") != std::string::npos && to_ini(d).find("traffic_check = 0") != std::string::npos);
    std::vector<std::string> w;
    CHECK(from_ini("traffic_check = 3\n", &w).traffic_check == 0 && w.size() == 1);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) CHECK(with_preset(s, p).traffic_check == 2);
    for (const Env& env : {env_hd(true), Env{}}) {
        const Content c = build_content(Settings{}, env);
        const Tab* in = nullptr;
        for (const Tab& t : c.tabs) if (t.label == "EXTRAS") in = &t;   // extras: GAMEPLAY and REPLAYS moved there
        CHECK(in != nullptr);
        if (!in) return;
        std::size_t sec = 0, row = 0, replays = 0, race_replay = 0;
        for (std::size_t i = 0; i < in->rows.size(); ++i) {
            const Row& r = in->rows[i];
            if (r.kind == RowKind::kSection && r.label == "GAMEPLAY") sec = i;
            if (r.kind == RowKind::kSection && r.label == "REPLAYS") replays = i;
            if (r.label == "RACE REPLAY") race_replay = i;   // replayview: EXTRAS > REPLAYS
            if (r.label == "TRAFFIC CHECK (2 PLAYERS)") {
                row = i;
                CHECK(r.id == 433 && r.values == (std::vector<std::string>{"Off", "Revenge", "Extreme"}) && r.value == 0 && !r.disabled);
                Settings x;
                for (std::size_t v : {std::size_t(1), std::size_t(2), std::size_t(0)}) CHECK(apply_edit(x, Edit{r.id, v, 0, false}) && x.traffic_check == int(v));
            }
        }
        CHECK(sec > 0 && row == sec + 3 && replays > row && race_replay == replays + 1);
        for (const Tab& t : build_content(s, env).tabs)
            for (const Row& r : t.rows)
                if (r.label == "TRAFFIC CHECK (2 PLAYERS)") CHECK(r.value == 2);
    }
}

TEST(launcher_at_start_setting) {
    // launchskip1: OPEN THE LAUNCHER AT START On / Off (default On: the launcher shows), in the INTERFACE tab right
    // after DATE FORMAT (never on DISPLAY), row 210; ini key launcher_at_start; untouched by the presets; the launcher
    // reads it (src/b3launcher/core.h skip_launcher)
    const Settings d{};
    CHECK(d.launcher_at_start);
    CHECK(to_ini(d).find("launcher_at_start = true") != std::string::npos);
    Settings s;
    s.launcher_at_start = false;
    CHECK(to_ini(s).find("launcher_at_start = false") != std::string::npos);
    CHECK(from_ini(to_ini(s)) == s && !from_ini(to_ini(s)).launcher_at_start);
    CHECK(from_ini("launcher_at_start = false\n").launcher_at_start == false);
    CHECK(from_ini("launcher_at_start = true\n").launcher_at_start == true);
    CHECK(from_ini("").launcher_at_start == true);   // an older file: on
    std::vector<std::string> w;
    CHECK(from_ini("launcher_at_start = maybe\n", &w).launcher_at_start == true && w.size() == 1);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) CHECK(!with_preset(s, p).launcher_at_start);
    CHECK(matching_preset(s) == Preset::kHigh);
    for (const Env& env : {env_hd(true), Env{}}) {
        const Content c = build_content(Settings{}, env);
        int found = 0;
        for (const Tab& t : c.tabs)
            for (std::size_t i = 0; i < t.rows.size(); ++i) {
                const Row& r = t.rows[i];
                if (r.label != "OPEN THE LAUNCHER AT START") continue;
                ++found;
                CHECK(t.label == "GAME" && i > 0 && t.rows[i - 1].label == "PAUSE WHEN UNFOCUSED");   // settingsui: STARTING AND LOADING
                CHECK(r.id == 210 && r.kind == RowKind::kToggle && r.values.size() == 2 && r.values[0] == "Off" && r.values[1] == "On" &&
                      r.value == 1 && !r.disabled);
                Settings x;
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && !x.launcher_at_start);
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.launcher_at_start);
            }
        CHECK(found == 1);
        for (const Tab& t : build_content(s, env).tabs)
            for (const Row& r : t.rows)
                if (r.label == "OPEN THE LAUNCHER AT START") CHECK(r.value == 0);
        // the DISPLAY tab (the golden's page shot) is as before
        CHECK(c.tabs[0].label == "DISPLAY");
        for (const Row& r : c.tabs[0].rows) CHECK(r.id != 210);
    }
}

TEST(speed_units_row) {
    // units1 (tools/native/speed_units.h): SPEED UNITS MPH / KM/H (default MPH: the US game's), in the INTERFACE tab right
    // before DATE FORMAT (DATE FORMAT stays right before OPEN THE LAUNCHER AT START), row 220; ini key speed_units 0-1;
    // untouched by the presets and safe mode
    const Settings d{};
    CHECK(d.speed_units == 0);
    CHECK(to_ini(d).find("speed_units = 0") != std::string::npos);
    Settings s;
    s.speed_units = 1;
    CHECK(to_ini(s).find("speed_units = 1") != std::string::npos);
    CHECK(from_ini(to_ini(s)) == s && from_ini(to_ini(s)).speed_units == 1);
    CHECK(from_ini("").speed_units == 0);   // an older file: MPH
    std::vector<std::string> w;
    CHECK(from_ini("speed_units = 7\n", &w).speed_units == 0 && w.size() == 1);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) CHECK(with_preset(s, p).speed_units == 1);
    CHECK(safe_settings(s).speed_units == 1);
    for (const Env& env : {env_hd(true), Env{}}) {
        const Content c = build_content(Settings{}, env);
        int found = 0;
        for (const Tab& t : c.tabs)
            for (std::size_t i = 0; i < t.rows.size(); ++i) {
                const Row& r = t.rows[i];
                if (r.label != "SPEED UNITS") continue;
                ++found;
                CHECK(t.label == "GAME" && i + 2 < t.rows.size() && t.rows[i + 1].label == "DATE FORMAT" &&
                      t.rows[i + 2].label == "MODES");   // settingsui: LANGUAGE AND UNITS' last two rows
                CHECK(r.id == 220 && r.kind == RowKind::kChoice && r.values.size() == 2 && r.values[0] == "MPH" && r.values[1] == "KM/H" &&
                      r.value == 0 && !r.disabled);
                Settings x;
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.speed_units == 1);
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && x.speed_units == 0);
            }
        CHECK(found == 1);
        for (const Tab& t : build_content(s, env).tabs)
            for (const Row& r : t.rows)
                if (r.label == "SPEED UNITS") CHECK(r.value == 1);
        CHECK(c.tabs[0].label == "DISPLAY");   // the golden's page shot: DISPLAY as before
        for (const Row& r : c.tabs[0].rows) CHECK(r.id != 220);
    }
}

TEST(photo_row_setting) {
    // photorow1 (tools/native/pc_menu.h): PHOTO MODE IN PAUSE MENU On / Off (default On: the pause menu has the row), in the
    // INTERFACE tab after VIDEO SKIP HINT (never on DISPLAY), row 240; ini key photo_row; the presets (the PS2 ORIGINAL one
    // too: it only sets visuals) and safe mode leave it alone
    const Settings d{};
    CHECK(d.photo_row);
    CHECK(to_ini(d).find("photo_row = true") != std::string::npos);
    Settings s;
    s.photo_row = false;
    CHECK(to_ini(s).find("photo_row = false") != std::string::npos);
    CHECK(from_ini(to_ini(s)) == s && !from_ini(to_ini(s)).photo_row);
    CHECK(from_ini("photo_row = false\n").photo_row == false);
    CHECK(from_ini("photo_row = true\n").photo_row == true);
    CHECK(from_ini("").photo_row == true);   // an older file: on
    std::vector<std::string> w;
    CHECK(from_ini("photo_row = maybe\n", &w).photo_row == true && w.size() == 1);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) {
        CHECK(!with_preset(s, p).photo_row);                   // off stays off
        CHECK(with_preset(Settings{}, p).photo_row);           // on stays on
    }
    CHECK(safe_settings(s).photo_row == s.photo_row);
    for (const Env& env : {env_hd(true), Env{}}) {
        const Content c = build_content(Settings{}, env);
        int found = 0;
        for (const Tab& t : c.tabs)
            for (std::size_t i = 0; i < t.rows.size(); ++i) {
                const Row& r = t.rows[i];
                if (r.label != "PHOTO MODE IN PAUSE MENU") continue;
                ++found;
                CHECK(t.label == "GAME" && i > 0 && t.rows[i - 1].label == "VIDEO SKIP HINT");
                CHECK(r.id == 240 && r.kind == RowKind::kToggle && r.values.size() == 2 && r.values[0] == "Off" && r.values[1] == "On" &&
                      r.value == 1 && !r.disabled);
                Settings x;
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && !x.photo_row);
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.photo_row);
            }
        CHECK(found == 1);
        for (const Tab& t : build_content(s, env).tabs)
            for (const Row& r : t.rows)
                if (r.label == "PHOTO MODE IN PAUSE MENU") CHECK(r.value == 0);
        CHECK(c.tabs[0].label == "DISPLAY");
        for (const Row& r : c.tabs[0].rows) CHECK(r.id != 240);
    }
}

TEST(settings_back_row) {
    // settingsback (tools/native/settings_back.h): SETTINGS BACK BUTTON Keep changes / Cancel (default Keep changes), in the
    // INTERFACE tab after PHOTO MODE IN PAUSE MENU, row 241; ini key settings_back_keeps; the presets and safe mode leave it
    const Settings d{};
    CHECK(d.settings_back_keeps);
    CHECK(to_ini(d).find("settings_back_keeps = true") != std::string::npos);
    Settings s;
    s.settings_back_keeps = false;
    CHECK(from_ini(to_ini(s)) == s && !from_ini(to_ini(s)).settings_back_keeps);
    CHECK(from_ini("").settings_back_keeps);   // an older file: Keep changes
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) {
        CHECK(!with_preset(s, p).settings_back_keeps);
        CHECK(with_preset(Settings{}, p).settings_back_keeps);
    }
    CHECK(safe_settings(s).settings_back_keeps == s.settings_back_keeps);
    for (const Env& env : {env_hd(true), Env{}}) {
        int found = 0;
        for (const Tab& t : build_content(Settings{}, env).tabs)
            for (std::size_t i = 0; i < t.rows.size(); ++i) {
                const Row& r = t.rows[i];
                if (r.label != "SETTINGS BACK BUTTON") continue;
                ++found;
                CHECK(t.label == "GAME" && i > 0 && t.rows[i - 1].label == "PHOTO MODE IN PAUSE MENU");
                CHECK(r.id == 241 && r.values.size() == 2 && r.values[0] == "Keep changes" && r.values[1] == "Cancel" &&
                      r.value == 0 && !r.disabled);
                Settings x;
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && !x.settings_back_keeps);
                CHECK(apply_edit(x, Edit{r.id, 0, 0, false}) && x.settings_back_keeps);
            }
        CHECK(found == 1);
        for (const Tab& t : build_content(s, env).tabs)
            for (const Row& r : t.rows)
                if (r.label == "SETTINGS BACK BUTTON") CHECK(r.value == 1);
    }
}

TEST(fps_counter_rows_and_old_ini) {
    // fpsoverlay2: FPS COUNTER (Off / Minimal / Standard / Detailed, ini fps_view 0-3, row 255) and its corner (fps_corner 0-3,
    // row 256), first on INTERFACE; an ini from before the views holds fps_counter = true / false (on = Standard)
    const Settings d{};
    CHECK(d.fps_view == 0 && d.fps_corner == 0);
    CHECK(from_ini("fps_counter = true\n").fps_view == 2 && from_ini("fps_counter = on\n").fps_view == 2 && from_ini("fps_counter = 1\n").fps_view == 2);
    CHECK(from_ini("fps_counter = false\n").fps_view == 0 && from_ini("fps_counter = 0\n").fps_view == 0);
    CHECK(from_ini("fps_view = 3\n").fps_view == 3 && from_ini("fps_view = 1\nfps_corner = 2\n").fps_corner == 2);
    CHECK(from_ini("fps_counter = true\nfps_view = 3\n").fps_view == 3);   // the newer key wins, whatever the order
    CHECK(from_ini("fps_view = 1\nfps_counter = true\n").fps_view == 1);
    std::vector<std::string> w;
    CHECK(from_ini("fps_view = 9\nfps_corner = x\nfps_counter = maybe\n", &w).fps_view == 0 && w.size() == 3);
    Settings s;
    s.fps_view = 3;
    s.fps_corner = 1;
    CHECK(from_ini(to_ini(s)) == s);
    CHECK(to_ini(s).find("fps_counter") == std::string::npos && to_ini(s).find("fps_view = 3") != std::string::npos);
    for (const Env& env : {env_hd(true), Env{}}) {
        int found = 0;
        for (const Tab& t : build_content(s, env).tabs)
            for (std::size_t i = 0; i < t.rows.size(); ++i) {
                const Row& r = t.rows[i];
                if (r.label != "FPS COUNTER") continue;
                ++found;
                CHECK(t.label == "GAME" && i == 5 && r.id == 255 && r.kind == RowKind::kChoice && r.values.size() == 4 && r.value == 3);   // settingsui: INTERFACE's 5th (settingsback: after SETTINGS BACK BUTTON)
                CHECK(r.values[0] == "Off" && r.values[1] == "Minimal" && r.values[2] == "Standard" && r.values[3] == "Detailed");
                CHECK(t.rows[i + 1].id == 256 && t.rows[i + 1].values.size() == 4 && t.rows[i + 1].value == 1);
                Settings x;
                CHECK(apply_edit(x, Edit{255, 2, 0, false}) && x.fps_view == 2);
                CHECK(apply_edit(x, Edit{256, 3, 0, false}) && x.fps_corner == 3);
            }
        CHECK(found == 1);
    }
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra}) CHECK(with_preset(s, p).fps_view == 3);

}
TEST(effect_levels_effects2) {
    // effects2: SPARKS and CRASH DEBRIS are Off / Low / Medium / High (0..3), High the default (the game's whole set);
    // the presets drive them: PS2 ORIGINAL, HIGH, ULTRA High, MEDIUM Medium, LOW Low; ini keys sparks / popcorn
    const Settings d{};
    CHECK(d.sparks == kLevelHigh && d.popcorn == kLevelHigh && !d.battery_saver);
    for (Preset p : {Preset::kPs2, Preset::kHigh, Preset::kUltra}) {
        CHECK(with_preset(d, p).sparks == kLevelHigh && with_preset(d, p).popcorn == kLevelHigh);
        CHECK(matching_preset(with_preset(d, p)) == p);
    }
    CHECK(with_preset(d, Preset::kMedium).sparks == kLevelMedium && with_preset(d, Preset::kMedium).popcorn == kLevelMedium);
    CHECK(with_preset(d, Preset::kLow).sparks == kLevelLow && with_preset(d, Preset::kLow).popcorn == kLevelLow);
    CHECK(matching_preset(with_preset(d, Preset::kLow)) == Preset::kLow && matching_preset(with_preset(d, Preset::kMedium)) == Preset::kMedium);
    CHECK(safe_settings(d).sparks == kLevelLow);
    Settings s = with_preset(d, Preset::kLow);
    s.sparks = kLevelOff;
    CHECK(matching_preset(s) == Preset::kCustom);   // one row changed: Custom
    // the ini round trip at every level, and the files from before the levels (true / false)
    for (int a = 0; a <= 3; ++a)
        for (int b = 0; b <= 3; ++b) {
            Settings x;
            x.sparks = a;
            x.popcorn = b;
            CHECK(from_ini(to_ini(x)) == x);
        }
    CHECK(from_ini("sparks = false\npopcorn = true\n").sparks == kLevelOff && from_ini("sparks = false\npopcorn = true\n").popcorn == kLevelHigh);
    CHECK(from_ini("sparks = on\n").sparks == kLevelHigh && from_ini("sparks = 2\n").sparks == kLevelMedium);
    std::vector<std::string> w;
    CHECK(from_ini("sparks = 4\npopcorn = loud\n", &w).sparks == kLevelHigh && w.size() == 2);   // out of range: the default
    CHECK(std::string(level_name(0)) == "Off" && std::string(level_name(1)) == "Low" && std::string(level_name(2)) == "Medium" &&
          std::string(level_name(3)) == "High");
    CHECK(level_percent(0) == 0 && level_percent(1) == 25 && level_percent(2) == 50 && level_percent(3) == 100);
    // the rows: EFFECTS tab, Off / Low / Medium / High, ids as before, the edit takes the index
    for (const Env& env : {env_hd(true), Env{}}) {
        const Content c = build_content(Settings{}, env);
        int found = 0;
        for (const Tab& t : c.tabs)
            for (const Row& r : t.rows) {
                if (r.label != "SPARKS" && r.label != "CRASH DEBRIS") continue;
                ++found;
                CHECK(t.label == "EFFECTS" && r.kind == RowKind::kChoice && r.values.size() == 4 && r.values[0] == "Off" && r.values[3] == "High" && r.value == 3);
                Settings x;
                for (int v = 0; v <= 3; ++v) {
                    CHECK(apply_edit(x, Edit{r.id, std::size_t(v), 0, false}));
                    CHECK((r.label == "SPARKS" ? x.sparks : x.popcorn) == v);
                }
            }
        CHECK(found == 2);
        for (const Tab& t : build_content(with_preset(Settings{}, Preset::kLow), env).tabs)
            for (const Row& r : t.rows)
                if (r.label == "SPARKS" || r.label == "CRASH DEBRIS") CHECK(r.value == 1);
        for (const Row& r : c.tabs[2].rows) CHECK(r.id != 245);   // settingsui: on DISPLAY > WINDOW, not EFFECTS
    }
}

TEST(battery_saver_effects2) {
    // BATTERY SAVER (DISPLAY > WINDOW, row 245, default off): the host's copy while on battery holds the frame rate to 60 and
    // the particle effects to at most Medium; off, or plugged in (the host does not call it), nothing changes
    Settings s;
    CHECK(!s.battery_saver && to_ini(s).find("battery_saver = false") != std::string::npos);
    CHECK(on_battery(s) == s);                    // off: nothing
    s.battery_saver = true;
    CHECK(from_ini(to_ini(s)) == s && from_ini(to_ini(s)).battery_saver);
    Settings b = on_battery(s);
    CHECK(b.frame_cap == 60 && b.sparks == kLevelMedium && b.popcorn == kLevelMedium);
    s.frame_cap = 30;
    s.sparks = kLevelLow;
    b = on_battery(s);
    CHECK(b.frame_cap == 30 && b.sparks == kLevelLow);   // never raised
    s.frame_cap = 144;
    CHECK(on_battery(s).frame_cap == 60);
    CHECK(with_preset(s, Preset::kUltra).battery_saver);   // the presets leave it
    int found = 0;
    for (const Tab& t : build_content(Settings{}, env_hd(true)).tabs)
        for (const Row& r : t.rows)
            if (r.label == "BATTERY SAVER") {
                ++found;
                CHECK(t.label == "DISPLAY" && r.id == 245 && r.kind == RowKind::kToggle && r.value == 0);   // settingsui: WINDOW
                Settings x;
                CHECK(apply_edit(x, Edit{r.id, 1, 0, false}) && x.battery_saver);
            }
    CHECK(found == 1);
}

TEST(render_scale_effects2) {
    // RENDER SCALE (GRAPHICS tab, row 246, default 100 %): the 3D picture at a share of the window; the presets: LOW 75,
    // the others 100; ini `render_scale` 50..200 (perf4: 125 / 150 / 200 supersampled)
    const Settings d{};
    CHECK(d.render_scale == 100);
    for (Preset p : {Preset::kPs2, Preset::kMedium, Preset::kHigh, Preset::kUltra}) CHECK(with_preset(d, p).render_scale == 100);
    CHECK(with_preset(d, Preset::kLow).render_scale == 75 && matching_preset(with_preset(d, Preset::kLow)) == Preset::kLow);
    CHECK(with_preset(Settings{}, Preset::kHigh) == d);   // the default is still the HIGH preset
    Settings s = d;
    s.render_scale = 67;
    CHECK(from_ini(to_ini(s)) == s && matching_preset(s) == Preset::kCustom);
    CHECK(to_ini(d).find("render_scale = 100") != std::string::npos);
    std::vector<std::string> w;
    CHECK(from_ini("render_scale = 20\n", &w).render_scale == 100 && w.size() == 1);   // out of range: the default
    CHECK(from_ini("render_scale = 85\n").render_scale == 85);
    CHECK(from_ini("render_scale = 200\n").render_scale == 200 && from_ini("render_scale = 150\n").render_scale == 150);   // perf4
    CHECK(from_ini("render_scale = 201\n").render_scale == 100);
    CHECK(from_ini("").render_scale == 100);   // an older file
    CHECK(render_scale_index(100) == 3 && render_scale_index(75) == 5 && render_scale_index(50) == 7 && render_scale_index(60) == 6 &&
          render_scale_index(90) == 4 && render_scale_index(200) == 0 && render_scale_index(150) == 1 && render_scale_index(125) == 2 &&
          render_scale_index(110) == 3);
    int found = 0;
    for (const Env& env : {env_hd(true), Env{}}) {
        const Content c = build_content(Settings{}, env);
        for (const Tab& t : c.tabs)
            for (const Row& r : t.rows)
                if (r.label == "RENDER SCALE") {
                    ++found;
                    CHECK(t.label == "GRAPHICS" && r.id == 246 && r.kind == RowKind::kChoice && r.values.size() == 8 && r.values[0] == "200%" &&
                          r.values[3] == "100%" && r.values[7] == "50%" && r.value == 3);
                    for (std::size_t v = 0; v < r.values.size(); ++v) {
                        Settings x;
                        CHECK(apply_edit(x, Edit{r.id, v, 0, false}) && x.render_scale == kRenderScales[v]);
                    }
                }
        for (const Row& r : c.tabs[0].rows) CHECK(r.id != 246);   // not on DISPLAY
        for (const Tab& t : build_content(with_preset(Settings{}, Preset::kLow), env).tabs)
            for (const Row& r : t.rows)
                if (r.label == "RENDER SCALE") CHECK(r.value == 5);
    }
    CHECK(found == 2);
}

TEST(mods_tab_only_with_code_mod_rows) {   // sdk2b: PC SETTINGS > MODS (the code mods' rows; settingsui: then DEVELOPER MODS)
    {
        const Content plain = build_content(Settings{}, env_hd(true));
        CHECK(plain.tabs.back().label == "MODS" && plain.tabs.back().rows.size() == 2 && plain.tabs.back().rows[1].label == "DEVELOPER MODS");
    }
    Env e = env_hd(true);
    Row sec;
    sec.id = kSectionModBase;
    sec.kind = RowKind::kSection;
    sec.label = "MENU-LABEL-SETTING";
    Row r;
    r.id = kModRowBase;
    r.kind = RowKind::kToggle;
    r.label = "QUICK RACE LABEL";
    r.values = {"Off", "On"};
    e.mod_rows = {sec, r};
    const Content c = build_content(Settings{}, e);
    CHECK(!c.tabs.empty() && c.tabs.back().label == "MODS" && c.tabs.back().rows.size() == 4 && c.tabs.back().rows[1].id == kModRowBase &&
          c.tabs.back().rows[2].label == "DEVELOPER" && c.tabs.back().rows[3].label == "DEVELOPER MODS");
    Settings s;
    CHECK(!apply_edit(s, Edit{kModRowBase, 1, 1, false}));   // the host's row, not a setting
}

TEST(language_row_and_edit) {
    // 1.0.1 LANGUAGE (INTERFACE): English and the imported languages; language_edit maps the value to a code
    Env env = env_hd(true);
    env.languages = {{"FR", "Fran\xC3\xA7" "ais (French)"}, {"IT", "Italiano (Italian)"}};
    Settings s;
    s.language = "IT";
    const Content content = build_content(s, env);   // kept: `row` points into it
    const Row* row = nullptr;
    for (const Tab& t : content.tabs)
        for (const Row& r : t.rows)
            if (r.id == kRowLanguage) row = &r;
    CHECK(row && row->label == "LANGUAGE" && row->values.size() == 3 && row->values[0] == "English" && row->value == 2);
    Settings e;
    CHECK(language_edit(e, env, Edit{kRowLanguage, 1, 0, false}) && e.language == "FR");
    CHECK(language_edit(e, env, Edit{kRowLanguage, 0, 0, false}) && e.language.empty());
    CHECK(language_edit(e, env, Edit{kRowLanguage, 9, 0, false}) && e.language.empty());   // out of range: English
    CHECK(!language_edit(e, env, Edit{kRowSaveScreens, 1, 0, false}));                    // not its row
    // a chosen language that is not imported shows English, and says so
    Settings gone;
    gone.language = "GE";
    for (const Tab& t : build_content(gone, env).tabs)
        for (const Row& r : t.rows)
            if (r.id == kRowLanguage) CHECK(r.value == 0 && r.description.find("not imported") != std::string::npos);
    // the ini keeps it (two letters, upper case), empty for English
    CHECK(from_ini(to_ini(s)).language == "IT");
    CHECK(from_ini("language = it\n").language == "IT");
    CHECK(from_ini("language = Italian\n").language.empty());
}

TEST(language_not_imported_asks) {
    // langask (2026-12-20): LANGUAGE also lists the European languages that are not imported; picking one
    // changes nothing and gives the host the code to ask about (IMPORT LANGUAGES / CANCEL), never a silent fallback
    Env env = env_hd(true);
    env.languages = {{"IT", "Italiano (Italian)"}};
    env.languages_missing = {{"FR", "Fran\xC3\xA7" "ais (French)"}, {"GE", "Deutsch (German)"}};
    Settings s;
    s.language = "IT";
    const Content content = build_content(s, env);
    const Row* row = nullptr;
    for (const Tab& t : content.tabs)
        for (const Row& r : t.rows)
            if (r.id == kRowLanguage) row = &r;
    CHECK(row && row->values.size() == 4 && row->values[1] == "Italiano (Italian)" && row->values[3] == "Deutsch (German)" && row->value == 1);
    std::string ask;
    CHECK(language_edit(s, env, Edit{kRowLanguage, 2, 0, false}, &ask) && ask == "FR" && s.language == "IT");   // asked: kept
    ask.clear();
    CHECK(language_edit(s, env, Edit{kRowLanguage, 3, 0, false}, &ask) && ask == "GE" && s.language == "IT");
    ask.clear();
    CHECK(language_edit(s, env, Edit{kRowLanguage, 0, 0, false}, &ask) && ask.empty() && s.language.empty());   // English: no question
    CHECK(language_edit(s, env, Edit{kRowLanguage, 1, 0, false}, &ask) && ask.empty() && s.language == "IT");
    CHECK(language_edit(s, env, Edit{kRowLanguage, 3, 0, false}) && s.language == "IT");   // (no `ask`: nothing changes)
    // the words: English, and every language's (the name in that language, no English sentence left)
    // eudisc: the disc that has the language named (FR GE IT: SLES-52585; SP DU SW: SLES-52584; UK English: either the US
    // disc or SLES-52584)
    CHECK(language_ask_text("FR", "") ==
          "French needs the European Burnout 3 disc with French, German and Italian (SLES-52585). Import it to play in French.");
    CHECK(language_ask_text("SP", "").find("(SLES-52584)") != std::string::npos);
    CHECK(language_ask_text("EN", "").find("UK English needs the US Burnout 3 disc, or the European one") == 0);
    for (const char* ui : {"FR", "GE", "IT", "SP", "DU", "SW"})
        for (const std::string code : {"EN", "FR", "GE", "IT", "SP", "DU", "SW"}) {
            const std::string t = language_ask_text(code, ui);
            CHECK(t.find("needs the European") == std::string::npos && t.find("Import it") == std::string::npos && t.find("Burnout 3") != std::string::npos);
            const std::vector<std::string> missing = untranslated(language_ask_content(code, ""), ui);
            for (const std::string& m : missing)
                if (m.find("Burnout 3 disc") == std::string::npos) { std::printf("  %s lacks: %s\n", ui, m.c_str()); CHECK(false); }   // (the text: already the UI's)
        }
}

// eudisc: on a European disc LANGUAGE has no "English" first (there is no US text): the disc's languages, the disc's
// default shown for the empty setting; a pick of one sets it; UK English, not on the Fr/De/It disc, is asked about
TEST(language_on_a_european_disc) {
    Env env = env_hd(true);
    env.disc_language = "FR";
    env.languages = {{"FR", "Fran\xC3\xA7" "ais (French)"}, {"GE", "Deutsch (German)"}, {"IT", "Italiano (Italian)"}};
    env.languages_missing = {{"EN", "English (UK)"}, {"SP", "Espa\xC3\xB1" "ol (Spanish)"}};
    Settings s;   // (empty: the disc's default)
    auto row_of = [&]() -> Row {
        const Content content = build_content(s, env);
        for (const Tab& t : content.tabs)
            for (const Row& r : t.rows)
                if (r.id == kRowLanguage) return r;
        return Row{};
    };
    Row row = row_of();
    CHECK(row.values.size() == 5 && row.values[0] == "Fran\xC3\xA7" "ais (French)" && row.value == 0);
    CHECK(std::none_of(row.values.begin(), row.values.end(), [](const std::string& v) { return v == "English"; }));
    std::string ask;
    CHECK(language_edit(s, env, Edit{kRowLanguage, 1, 0, false}, &ask) && ask.empty() && s.language == "GE");
    CHECK(row_of().value == 1);
    CHECK(language_edit(s, env, Edit{kRowLanguage, 3, 0, false}, &ask) && ask == "EN" && s.language == "GE");   // asked: kept
    // the US disc as before: English first
    env.disc_language.clear();
    s.language.clear();
    row = row_of();
    CHECK(row.values.size() == 6 && row.values[0] == "English" && row.value == 0);
}

TEST(hd_folder_set_but_off_is_said) {
    // hdoff (2026-12-20): a pack folder chosen with HD TEXTURES Off did nothing, silently: both rows say so (and only then)
    Env env = env_hd(true);
    Settings s;
    s.hd_pack_dir = "/packs/SLUS-21050";
    s.hd_textures = false;
    const std::string note = "A pack folder is set but HD TEXTURES is Off: turn it on to use the pack.";
    int said = 0;
    for (const Tab& t : build_content(s, env).tabs)
        for (const Row& r : t.rows)
            if ((r.id == kRowIdHdTextures || r.id == kActionChooseHdPack) && r.description.find(note) != std::string::npos) ++said;
    CHECK(said == 2);
    s.hd_textures = true;
    for (const Tab& t : build_content(s, env).tabs)
        for (const Row& r : t.rows) CHECK(r.description.find(note) == std::string::npos);
    Settings none;   // no folder: nothing to say
    none.hd_textures = false;
    for (const Tab& t : build_content(none, env).tabs)
        for (const Row& r : t.rows) CHECK(r.description.find(note) == std::string::npos);
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"}) CHECK(translate_text(note, code) != note);
}

TEST(translations_cover_the_page) {
    // 1.1 (i18n.h): every label, value and description sentence of a full page has its translation in each language
    Env env = env_hd(true);
    env.music = true;
    env.language_import = true;
    env.languages = {{"FR", "Fran\xC3\xA7" "ais (French)"}};
    // 1.3.0: the DJ VOICE import rows in their three states (on the disc, being imported, imported)
    env.dj_voices = {{"FR", "Fran\xC3\xA7" "ais (French)", 285556736, 0, -1}, {"GE", "Deutsch (German)", 352722944, 0, 40},
                     {"IT", "Italiano (Italian)", 0, 330457088, -1}, {"GE", "Deutsch (German)", 135000000, 0, -1, true},
                     {"FR", "Fran\xC3\xA7" "ais (French)", 0, 135000000, -1, true}, {"SP", "Espa\xC3\xB1" "ol (Spanish)", 1, 0, 3, true}};
    env.xbox_textures = true;   // xboximport: XBOX TEXTURES
    env.graphics_api = true;    // d3d12: GRAPHICS API (Windows)
    env.profile = 1;
    env.next_profile = 2;
    env.controls.on = true;
    env.controls.gyro = true;
    env.portable.shown = true;   // portable mode (1.3.0): PORTABLE MODE, disabled with its reason
    env.portable.disabled = "The install folder cannot be written by you: move the game to a folder of your own to use portable mode.";
    Settings s;
    s.hd_pack_dir = "/packs/SLUS-21050";
    s.music_folder = "/music";
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"}) {
        for (std::size_t player = 0; player < 3; ++player)
            for (std::size_t device = 0; device < 2; ++device) {
                env.controls.player = player;
                env.controls.device = device;
                const std::vector<std::string> missing = untranslated(build_content(s, env), code);
                for (const std::string& m : missing)
                    // data, not words: the chosen folders' names and a language's own name stay as they are
                    if (m.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") != std::string::npos &&
                        m.find('/') == std::string::npos && m != "music" && m != "SLUS-21050" && m != env.languages[0].second)
                    {
                        std::printf("  %s lacks: %s\n", code, m.c_str());
                        CHECK(false);
                    }
            }
    }
    CHECK(untranslated(build_content(s, env), "XX").empty());   // no table: English, nothing to check
}

TEST(translations_cover_every_row_state) {
    // i18ncheck (2026-11-22): each row at each of its values (a slider at both ends), the page rebuilt: descriptions and
    // values that change with a row's state (disabled reasons, per-value sentences) are translated too, in the game's
    // page and the launcher's
    Env env = env_hd(true);
    env.music = true;
    env.language_import = true;
    env.xbox_textures = true;
    env.controls.on = true;
    env.portable.shown = true;
    std::size_t states = 0;
    for (const bool launcher : {false, true}) {
        env.launcher = launcher;
        const Settings base;
        for (const Tab& t : build_content(base, env).tabs)
            for (const Row& r : t.rows) {
                if (r.kind == RowKind::kSection || r.kind == RowKind::kAction) continue;
                std::vector<std::size_t> values;
                if (r.kind == RowKind::kSlider) values = {0, r.levels ? r.levels - 1 : 0};
                else for (std::size_t v = 0; v < r.values.size(); ++v) values.push_back(v);
                for (const std::size_t v : values) {
                    Settings s = base;
                    if (!apply_edit(s, Edit{r.id, v, 0, false})) break;
                    const Content c = build_content(s, env);
                    ++states;
                    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"})
                        for (const std::string& m : untranslated(c, code))
                            if (m.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") != std::string::npos) {
                                std::printf("  %s, %s at value %zu: %s lacks: %s\n", t.label.c_str(), r.label.c_str(), v, code, m.c_str());
                                CHECK(false);
                            }
                }
            }
    }
    CHECK(states > 400);   // (every row's values on both pages: about 900)
}

TEST(every_shortcut_row_can_be_rebound) {
    // replaybind: every port action's CONTROLS row (the ids the host gives, src/b3replay/pcpage.cpp port_row_id; the rest
    // positional, from kActionCtlFirst) is one the page lets CONFIRM rebind (is_ctl_action): REPLAY's 622 was not
    namespace in = b3native::input;
    std::uint32_t next = kActionCtlFirst;
    for (int a = 0; a < in::kPortActions; ++a) {
        const in::PortAction pa = in::PortAction(a);
        const std::uint32_t id = pa == in::PortAction::PhotoMotion ? kActionCtlPhotoFirst : pa == in::PortAction::PhotoShutterFaster ? kActionCtlPhotoFirst + 1
                               : pa == in::PortAction::PhotoShutterSlower ? kActionCtlPhotoFirst + 2 : pa == in::PortAction::RaceTime ? kActionCtlRaceTime
                               : pa == in::PortAction::PaintPanel ? kActionCtlPaint
                               : pa == in::PortAction::ShiftUp ? kActionCtlShiftUp : pa == in::PortAction::ShiftDown ? kActionCtlShiftDown
                               : pa == in::PortAction::PartyMoonJump ? kActionCtlPartyFirst : pa == in::PortAction::PartyCrash ? kActionCtlPartyFirst + 1
                               : pa == in::PortAction::PartyAiDriver ? kActionCtlPartyFirst + 2
                               : pa == in::PortAction::Replay ? kActionCtlReplay
                               : in::port_replay(pa) ? kActionCtlReplayFirst + std::uint32_t(int(pa) - int(in::PortAction::ReplayCameraPrev))
                               : pa == in::PortAction::RecordsBoard ? kActionCtlRecordsBoard : next++;   // records3
        if (!is_ctl_action(id)) std::printf("    %s (row %u) cannot be rebound\n", in::port_label(pa), id);
        CHECK(is_ctl_action(id));
    }
    CHECK(is_ctl_action(kActionCtlReplay));
}

TEST(translations_cover_the_shortcuts) {
    // 1.2.1: CONTROLS > Shortcuts (player 2 on the page): every port action's label and use sentence, and the Bound /
    // CONFIRM sentences, in each language. The rows as PcPage::controls_env builds them (src/b3replay/pcpage.cpp); the
    // bound inputs are key and button names and stay as they are.
    namespace in = b3native::input;
    const in::Controls defaults = in::default_controls();
    Env env = env_hd(true);
    env.languages = {{"FR", "Fran\xC3\xA7" "ais (French)"}};
    env.controls.on = true;
    env.controls.player = 2;
    for (std::size_t device = 0; device < 2; ++device) {
        const in::Device dev = device == 0 ? in::Device::Keyboard : in::Device::Gamepad;
        env.controls.device = device;
        env.controls.actions.clear();
        std::vector<std::string> values;
        for (int a = 0; a < in::kPortActions; ++a) {
            const in::PortAction pa = in::PortAction(a);
            if (dev == in::Device::Gamepad && !in::port_has_pad(pa)) continue;
            Env::Controls::Action row;
            // the ids the hosts give (src/b3replay/pcpage.cpp port_row_id): photoblur's block, todrace's 413; the rest positional
            row.id = pa == in::PortAction::PhotoMotion ? kActionCtlPhotoFirst : pa == in::PortAction::PhotoShutterFaster ? kActionCtlPhotoFirst + 1
                   : pa == in::PortAction::PhotoShutterSlower ? kActionCtlPhotoFirst + 2 : pa == in::PortAction::RaceTime ? kActionCtlRaceTime
                   : pa == in::PortAction::PaintPanel ? kActionCtlPaint   // paintsel: 414
                   : pa == in::PortAction::ShiftUp ? kActionCtlShiftUp : pa == in::PortAction::ShiftDown ? kActionCtlShiftDown   // gearbox
                   : pa == in::PortAction::Replay ? kActionCtlReplay   // replayview: 622
                   : in::port_replay(pa) ? kActionCtlReplayFirst + std::uint32_t(int(pa) - int(in::PortAction::ReplayCameraPrev))   // replaycams
                   : pa == in::PortAction::RecordsBoard ? std::uint32_t(kActionCtlRecordsBoard) : 0u;   // records3
            row.label = in::port_label(pa);
            row.value = in::bound_port_text(defaults, pa, dev, in::PadStyle::PlayStation);
            row.description = std::string(in::port_use(pa)) + " Bound: " + row.value + ". CONFIRM: press a new " +
                              (dev == in::Device::Keyboard ? "key" : "button, stick or trigger") + " for it; RIGHT: add one more" +
                              (dev == in::Device::Gamepad ? " (held together with the rest)" : "") +
                              "; LEFT: remove the last; SQUARE: back to the default.";
            values.push_back(row.value);
            env.controls.actions.push_back(std::move(row));
        }
        CHECK(env.controls.actions.size() >= (dev == in::Device::Keyboard ? std::size_t(in::kPortActions) : std::size_t(20)));
        for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"}) {
            const Content c = build_content(Settings{}, env);
            for (const std::string& m : untranslated(c, code))
                // numbers (the other tabs' values) and the bound inputs are not words
                if (m.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") != std::string::npos &&
                    std::find(values.begin(), values.end(), m) == values.end() && m != env.languages[0].second) {
                    std::printf("  %s lacks: %s\n", code, m.c_str());
                    CHECK(false);
                }
            // the labels and use sentences really change (no entry left English by mistake), the inputs do not
            Content t = c;
            translate(t, code);
            std::size_t rows = 0;
            for (std::size_t k = 0; k < t.tabs.size(); ++k)
                for (std::size_t r = 0; r < t.tabs[k].rows.size(); ++r)
                    for (const Env::Controls::Action& a : env.controls.actions)
                        if (c.tabs[k].rows[r].label == a.label && c.tabs[k].rows[r].description == a.description) {
                            ++rows;
                            CHECK(t.tabs[k].rows[r].description.find(a.value) != std::string::npos);
                            CHECK(t.tabs[k].rows[r].description.compare(0, 20, a.description, 0, 20) != 0);
                            // French has its own word for every label (other languages keep a few: SCREENSHOT)
                            if (std::string(code) == "FR") CHECK(t.tabs[k].rows[r].label != a.label);
                        }
            CHECK(rows == env.controls.actions.size());
        }
    }
}

TEST(translations_cover_the_controls_change_notes) {
    // polish122: the CONTROLS change notes (in the game: the LAST CHANGE row, src/b3replay/pcpage.cpp controls_changed; the
    // launcher's Controls page note, src/b3launcher/main.cpp controls_save) are composed from these words, each translated
    // on its own (the key and button names between them stay). Every one is in every language's table.
    namespace in = b3native::input;
    std::vector<std::string> words = {
        // the game's page
        "PLAYER", "KEYBOARD", "CONTROLLER", "DRIVING", "MENUS", "SHORTCUTS", "CONTROLLER LAYOUT", "RESET TO DEFAULTS",
        "ALL CONTROLS RESET TO DEFAULTS", "PRESS RESET ALL CONTROLS AGAIN TO PUT EVERYTHING BACK (ANY OTHER ROW CANCELS)",
        "(this run only)", "(NOT SAVED: {})", "GYRO STEERING", "GYRO AXIS", "GYRO SENSITIVITY", "GYRO DEAD ZONE",
        "GYRO RECENTRE", "Off", "Mix", "Replace", "Tilt", "Turn", "{} DEG",
        // the launcher's
        "{}: saved (the game reads it at its next start).", "Cannot save the controls:", "Player 1", "Player 2", "Shortcuts",
        "controller layout", "gyro steering", "gyro axis", "gyro sensitivity", "gyro dead zone", "gyro recentre button",
        "keyboard reset to the defaults", "controller reset to the defaults", "All controls reset to the defaults",
        "Xbox", "PlayStation", "Custom"};
    for (in::PadStyle f : {in::PadStyle::Generic, in::PadStyle::PlayStation, in::PadStyle::Xbox, in::PadStyle::Nintendo})
        for (bool connected : {false, true}) words.push_back(in::auto_text(f, connected));
    for (int k = 0; k < in::kActions; ++k)
        if (std::strpbrk(in::action_label(in::Ds2(k)), " -")) words.push_back(in::action_label(in::Ds2(k)));   // the button names stay
    for (int k = 0; k < in::kPortActions; ++k) words.push_back(in::port_label(in::PortAction(k)));
    for (const i18n::Table& t : i18n::kTables)
        for (const std::string& w : words) {
            bool found = false;
            for (std::size_t e = 0; e < t.count && !found; ++e) found = w == t.entries[e].en;
            if (!found) std::printf("  %s lacks: %s\n", t.code, w.c_str());
            CHECK(found);
        }
    // the launcher's form: the {} entry's text with {} kept, then filled; the game's: a whole status sentence
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"}) {
        const std::string t = translate_text("{}: saved (the game reads it at its next start).", code);
        CHECK(t.find("{}") != std::string::npos && t.find("saved") == std::string::npos);
        CHECK(translate_text("(NOT SAVED: disk full)", code).find("disk full") != std::string::npos);
        CHECK(translate_text("(NOT SAVED: disk full)", code) != "(NOT SAVED: disk full)");
    }
    CHECK(translate_text("{}: saved (the game reads it at its next start).", "") == "{}: saved (the game reads it at its next start).");
}

// langstatus (1.4.1): a `{}` entry with two `{}`s (the launcher's language status lines), each value carried over in
// its place; the longest entry wins over a shorter one that also matches; one-`{}` entries as before
TEST(translations_fill_entries_with_two_values) {
    using namespace b3settings;
    CHECK(translate_text("Imported: the DJ in Deutsch (German) (in 12.5 s).", "FR") == "Importé : le DJ en Deutsch (German) (en 12.5 s).");
    CHECK(translate_text("Not imported: 300 MB of free space needed, 120 MB free.", "GE") ==
          "Nicht importiert: 300 MB freier Speicher nötig, 120 MB frei.");
    CHECK(translate_text("Imported: Français (French), Deutsch (German). Choose one in LANGUAGE (from the next start).", "SP")
              .rfind("Importados: Français (French), Deutsch (German). ", 0) == 0);
    CHECK(translate_text("Not imported: no disk space.", "IT") == "Non importato: no disk space.");
    // the launcher's status after a disc: every sentence translated (no English sentence left)
    const std::string st = "Imported: Italiano (Italian). Choose one in LANGUAGE (from the next start). The disc also has the DJ's voice in "
                           "Italiano (Italian) (19 MB): import it in the DJ VOICE rows below (optional). And the race training videos in "
                           "Italiano (Italian) (130 MB) (TRAINING VIDEOS rows, optional).";
    for (const std::string& code : translation_codes()) {
        const std::string t = translate_text(st, code);
        CHECK(t.find("The disc also has") == std::string::npos && t.find("And the race") == std::string::npos && t.find("Imported:") == std::string::npos);
        CHECK(t.find("Italiano (Italian) (19 MB)") != std::string::npos && t.find("(130 MB)") != std::string::npos);
    }
    CHECK(translate_format("Imported: {}", "2 cars", "GE") == "Importiert: 2 cars");   // a one-`{}` key looked up by itself
    CHECK(translate_text("Imported: the DJ in X (in 3 s).", "") == "Imported: the DJ in X (in 3 s).");
}

TEST(translations_cover_the_player_rows) {
    // 1.2.1: CONTROLS > Player 1 / Player 2: every game action's label, its "Driving: ..." and "Menus: ..." sentences and
    // the Bound / CONFIRM sentences, in each language, on the keyboard (driving and menus views) and the controller. The
    // rows as PcPage::controls_env builds them (src/b3replay/pcpage.cpp); the launcher's Controls page (src/b3launcher/
    // main.cpp) builds the same descriptions. The bound inputs are key and button names and stay as they are.
    namespace in = b3native::input;
    const in::Controls defaults = in::default_controls();
    Env env = env_hd(true);
    env.languages = {{"FR", "Fran\xC3\xA7" "ais (French)"}};
    env.controls.on = true;
    for (std::size_t player = 0; player < 2; ++player)
        for (std::size_t view = 0; view < 4; ++view) {   // keyboard driving, keyboard menus, controller driving, controller menus
            const in::Device dev = view >= 2 ? in::Device::Gamepad : in::Device::Keyboard;
            const in::KeyCtx ctx = view % 2 == 0 ? in::KeyCtx::Drive : in::KeyCtx::Menu;   // padlayout: the controller's views too
            env.controls.player = player;
            env.controls.device = view >= 2 ? 1 : 0;
            env.controls.view = view % 2;
            env.controls.actions.clear();
            std::vector<std::string> values;
            for (in::Ds2 a : in::action_order()) {
                Env::Controls::Action row;
                row.label = in::action_label(a);
                row.value = in::bound_text(defaults, int(player), dev, a, ctx, in::PadStyle::PlayStation);
                const std::string drive = in::action_use(a, true), menus = in::action_use(a, false);
                std::string use;
                if (!drive.empty()) use += "Driving: " + drive + ". ";
                if (!menus.empty()) use += "Menus: " + menus + ". ";
                row.description = use + "Bound: " + row.value + ". CONFIRM: press a new " +
                                  (dev == in::Device::Keyboard ? "key" : "button, stick or trigger") +
                                  " for it; RIGHT: add one more; LEFT: remove the last; SQUARE: back to the default.";
                values.push_back(row.value);
                env.controls.actions.push_back(std::move(row));
            }
            CHECK(env.controls.actions.size() == std::size_t(in::kActions));
            for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"}) {
                const Content c = build_content(Settings{}, env);
                for (const std::string& m : untranslated(c, code))
                    if (m.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") != std::string::npos &&
                        std::find(values.begin(), values.end(), m) == values.end() && m != env.languages[0].second) {
                        std::printf("  %s lacks: %s\n", code, m.c_str());
                        CHECK(false);
                    }
                // every use sentence really changes (no entry left English by mistake), the bound inputs do not
                Content t = c;
                translate(t, code);
                std::size_t rows = 0;
                for (std::size_t k = 0; k < t.tabs.size(); ++k)
                    for (std::size_t r = 0; r < t.tabs[k].rows.size(); ++r)
                        for (const Env::Controls::Action& a : env.controls.actions)
                            if (c.tabs[k].rows[r].label == a.label && c.tabs[k].rows[r].description == a.description) {
                                ++rows;
                                const std::string& d = t.tabs[k].rows[r].description;
                                CHECK(d.find(a.value) != std::string::npos);
                                CHECK(d.find("Driving:") == std::string::npos && d.find("Menus:") == std::string::npos);
                                CHECK(d.find("Bound:") == std::string::npos);
                            }
                CHECK(rows == env.controls.actions.size());
            }
        }
}

TEST(translations_cover_the_controller_layout) {
    // 1.2.1 padlayout: CONTROLS > a player > Controller: the CONTROLLER LAYOUT row (its label, every value Auto can be
    // worded as for a pad, Xbox, PlayStation, Custom, its description) and BUTTONS FOR (label, values, description), in
    // each language, as PcPage::controls_env builds them; the launcher's Controls page uses the same words ("Layout",
    // "Buttons for")
    namespace in = b3native::input;
    Env env = env_hd(true);
    env.languages = {{"FR", "Fran\xC3\xA7" "ais (French)"}};
    env.controls.on = true;
    env.controls.device = 1;
    std::vector<std::string> autos;
    for (in::PadStyle f : {in::PadStyle::Generic, in::PadStyle::PlayStation, in::PadStyle::Xbox, in::PadStyle::Nintendo})
        for (bool connected : {false, true}) autos.push_back(in::auto_text(f, connected));
    in::PlayerControls p;
    for (in::PadLayout l : {in::PadLayout::Xbox, in::PadLayout::PlayStation, in::PadLayout::Nintendo, in::PadLayout::Custom}) {
        p.layout = l;
        autos.push_back(in::layout_text(p, in::PadStyle::Xbox, true));   // the change notes' names (the fixed values)
    }
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"}) {
        for (const std::string& a : autos) {   // every value really changes or is a name kept as it is
            const std::string t = translate_text(a, code);
            CHECK(!t.empty());
            if (a.rfind("Auto:", 0) == 0 || a == "Custom") {
                if (t == a) std::printf("  %s lacks: %s\n", code, a.c_str());
                CHECK(t != a);
            }
        }
        for (const char* w : {"Buttons for", "CONTROLLER LAYOUT", "BUTTONS FOR"}) CHECK(translate_text(w, code) != w);
        for (std::size_t player = 0; player < 2; ++player)
            for (std::size_t view = 0; view < 2; ++view)
                for (std::size_t layout = 0; layout < 5; ++layout)   // padpaint: Nintendo the fourth
                    for (const std::string& a : autos) {
                        if (a.rfind("Auto:", 0) != 0) continue;
                        env.controls.player = player;
                        env.controls.view = view;
                        env.controls.layout = layout;
                        env.controls.layout_auto = a;
                        const Content c = build_content(Settings{}, env);
                        bool row = false, buttons = false;
                        for (const Tab& tab : c.tabs)
                            for (const Row& r : tab.rows) {
                                if (r.id == kRowCtlLayout) {
                                    row = r.values.size() == 5 && r.values[0] == a && r.value == layout;
                                }
                                if (r.id == kRowCtlView) buttons = r.label == "BUTTONS FOR";
                            }
                        CHECK(row && buttons);
                        for (const std::string& m : untranslated(c, code))
                            if (m.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") != std::string::npos &&
                                m != env.languages[0].second && m != "Xbox" && m != "PlayStation" && m != "Nintendo") {
                                std::printf("  %s lacks: %s\n", code, m.c_str());
                                CHECK(false);
                            }
                    }
    }
    // no layout row on the keyboard nor the shortcuts
    env.controls.device = 0;
    env.controls.player = 0;
    bool any = false;
    for (const Tab& tab : build_content(Settings{}, env).tabs)
        for (const Row& r : tab.rows) any = any || r.id == kRowCtlLayout;
    env.controls.device = 1;
    env.controls.player = 2;
    for (const Tab& tab : build_content(Settings{}, env).tabs)
        for (const Row& r : tab.rows) any = any || r.id == kRowCtlLayout;
    CHECK(!any);
}

TEST(translate_page) {
    Env env = env_hd(true);
    env.languages = {{"FR", "Fran\xC3\xA7" "ais (French)"}, {"IT", "Italiano (Italian)"}};
    Settings s;
    const Content english = build_content(s, env);
    // English (and a language without a table) leaves the page as it is
    Content same = english;
    translate(same, "");
    translate(same, "XX");
    CHECK(same.tabs.size() == english.tabs.size() && same.title == "SETTINGS");
    for (std::size_t k = 0; k < same.tabs.size(); ++k) CHECK(same.tabs[k].label == english.tabs[k].label);
    // French: the same rows (ids, kinds, value counts), other words
    Content fr = english;
    translate(fr, "FR");
    CHECK(fr.title != "SETTINGS" && fr.footer_back != english.footer_back);
    for (std::size_t k = 0; k < fr.tabs.size(); ++k) {
        CHECK(fr.tabs[k].rows.size() == english.tabs[k].rows.size());
        for (std::size_t r = 0; r < fr.tabs[k].rows.size(); ++r) {
            const Row& a = fr.tabs[k].rows[r];
            const Row& b = english.tabs[k].rows[r];
            CHECK(a.id == b.id && a.kind == b.kind && a.value == b.value && a.values.size() == b.values.size());
        }
    }
    // a `{}` entry carries the text it stands for; an unknown sentence stays, the known ones around it change
    const std::string chosen = translate_text("Chosen: /my packs/SLUS-21050 (in use).", "FR");
    CHECK(chosen.find("/my packs/SLUS-21050") != std::string::npos && chosen.find("Chosen") == std::string::npos);
    const std::string mixed = translate_text("Smooths jagged edges. Something new here. Applies at the next start.", "FR");
    CHECK(mixed.find("Something new here.") != std::string::npos && mixed.find("Smooths") == std::string::npos &&
          mixed.find("Applies") == std::string::npos);
    // the page shows the chosen language only when it is imported
    s.language = "IT";
    CHECK(ui_language(s, env) == "IT");
    s.language = "GE";
    CHECK(ui_language(s, env).empty());
    s.language.clear();
    CHECK(ui_language(s, env).empty());
    // jpui: on a disc with a language of its own, that one when none chosen (or the chosen one is not there)
    Env disc = env;
    disc.languages.push_back({"JA", "日本語 (Japanese)"});
    disc.disc_language = "JA";
    CHECK(ui_language(s, disc) == "JA");
    s.language = "GE";
    CHECK(ui_language(s, disc) == "JA");
    s.language = "IT";
    CHECK(ui_language(s, disc) == "IT");
}

TEST(chase_camera_and_upscaling_rows) {
    // 1.1: CAMERA DISTANCE / HEIGHT (CAMERA tab, after FOV CORRECTION) and UPSCALING (GRAPHICS, after RENDER SCALE)
    Settings s;
    CHECK(s.camera_distance == 100 && s.camera_height == 0 && s.upscaling == 1);
    const Content c = build_content(s, env_hd(true));
    const Row* dist = nullptr;
    const Row* height = nullptr;
    const Row* up = nullptr;
    for (const Tab& t : c.tabs)
        for (std::size_t k = 0; k < t.rows.size(); ++k) {
            const Row& r = t.rows[k];
            if (r.label == "CAMERA DISTANCE") {
                dist = &r;
                CHECK(t.label == "DISPLAY" && k > 0 && t.rows[k - 1].label == "FOV CORRECTION");   // settingsui: DISPLAY > CAMERA
            }
            if (r.label == "CAMERA HEIGHT") height = &r;
            if (r.label == "UPSCALING") {
                up = &r;
                CHECK(k > 0 && t.rows[k - 1].label == "RENDER SCALE");
            }
        }
    CHECK(dist && dist->values[dist->value] == "Game" && height && height->values[height->value] == "Game");
    CHECK(up && up->values[up->value] == "Sharp");
    Settings e;
    CHECK(apply_edit(e, Edit{dist->id, 4, 0, false}) && e.camera_distance == 130);
    CHECK(apply_edit(e, Edit{dist->id, 0, 0, false}) && e.camera_distance == 90);
    CHECK(apply_edit(e, Edit{height->id, 4, 0, false}) && e.camera_height == 100);
    CHECK(apply_edit(e, Edit{up->id, 0, 0, false}) && e.upscaling == 0);
    const Settings back = from_ini(to_ini(e));
    CHECK(back.camera_distance == 90 && back.camera_height == 100 && back.upscaling == 0);
    CHECK(from_ini("camera_distance = 125\n").camera_distance == 100);   // not a step: the game's
    CHECK(from_ini("camera_height = 30\n").camera_height == 0);
    CHECK(from_ini("camera_distance = 200\n").camera_distance == 100);   // out of range
}

TEST(car_paint_rows) {
    // carpaint (remaster-features §15): CAR > CAR PAINT, first on the tab; off by default, the colour rows disabled
    // until Custom, the sliders in steps of 15, kept in the ini
    Settings s;
    CHECK(s.car_paint == 0 && s.car_decals && s.paint_red == 195 && s.paint_green == 30 && s.paint_blue == 30);   // padpaint: on the steps
    Content c = build_content(s, env_hd(true));
    const Row *paint = nullptr, *red = nullptr, *blue = nullptr, *decals = nullptr;
    for (const Tab& t : c.tabs)
        for (std::size_t k = 0; k < t.rows.size(); ++k) {
            const Row& r = t.rows[k];
            if (r.label == "CAR PAINT" && r.kind != RowKind::kSection) { paint = &r; CHECK(t.label == "CAR"); }   // settingsui
            if (r.label == "PAINT RED") red = &r;
            if (r.label == "PAINT BLUE") blue = &r;
            if (r.label == "DECALS") decals = &r;
        }
    CHECK(paint && red && blue && decals);
    if (!paint || !red || !blue || !decals) return;
    CHECK(paint->values[paint->value] == "Game" && red->disabled && red->level_text == "195" && red->value == 13);
    CHECK(red->swatch == 0xC31E1E && blue->swatch == 0xC31E1E);   // padpaint: the colour the rows make
    CHECK(decals->value == 1);
    Settings e;
    CHECK(apply_edit(e, Edit{paint->id, 1, 0, false}) && e.car_paint == 1);
    CHECK(apply_edit(e, Edit{blue->id, 17, 0, false}) && e.paint_blue == 255);
    CHECK(apply_edit(e, Edit{red->id, 0, 0, false}) && e.paint_red == 0);
    CHECK(apply_edit(e, Edit{decals->id, 0, 0, false}) && !e.car_decals);
    c = build_content(e, env_hd(true));
    for (const Tab& t : c.tabs) for (const Row& r : t.rows) if (r.label == "PAINT BLUE") CHECK(!r.disabled && r.level_text == "255");
    const Settings back = from_ini(to_ini(e));
    CHECK(back.car_paint == 1 && back.paint_red == 0 && back.paint_blue == 255 && !back.car_decals);
    CHECK(from_ini("paint_green = 100\n").paint_green == 100);   // the ini takes any value; the slider shows the nearest step
    CHECK(from_ini("paint_green = 300\n").paint_green == 30);    // out of range: the default
    CHECK(with_preset(e, Preset::kLow).car_paint == 1);           // the presets leave it
}

// padpaint: every default colour is on the rows' steps (a value the rows can give back after a change); FINISH and
// PLAYER 2 CAR PAINT after DECALS (CAR > CAR PAINT), with their row ids; off by default; kept in the ini
TEST(car_paint_finish_and_player2_rows) {
    Settings s;
    for (int v : {s.paint_red, s.paint_green, s.paint_blue, s.p2_paint_red, s.p2_paint_green, s.p2_paint_blue}) CHECK(v % 15 == 0);
    CHECK(s.paint_finish == 0 && s.p2_car_paint == 0 && s.p2_car_decals);
    const Content c = build_content(s, env_hd(true));
    const Tab* g = nullptr;
    for (const Tab& t : c.tabs) if (t.label == "CAR") g = &t;   // settingsui: CAR > CAR PAINT, then PLAYER 2 CAR PAINT
    CHECK(g != nullptr);
    if (!g) return;
    std::size_t at = 0;
    while (at < g->rows.size() && g->rows[at].label != "FINISH") ++at;
    CHECK(at + 15 < g->rows.size());
    if (at + 15 >= g->rows.size()) return;
    const Row& fin = g->rows[at];
    CHECK(fin.id == 285 && fin.label == "FINISH" && fin.values.size() == 4 && fin.values[2] == "Pearl" && fin.values[3] == "Chrome" && fin.value == 0);
    CHECK(g->rows[at + 1].label == "DECALS");
    // paint2: the decals', wheels' and boost glow's colours after DECALS (Game, ready, Custom; any colour: the panel)
    CHECK(g->rows[at + 2].id == 561 && g->rows[at + 2].label == "DECAL COLOUR" && g->rows[at + 2].value == 0 && g->rows[at + 3].id == 562 &&
          g->rows[at + 4].id == 563 && g->rows[at + 4].label == "BOOST GLOW COLOUR");
    at += 3;
    CHECK(g->rows[at + 2].kind == RowKind::kSection && g->rows[at + 2].label == "PLAYER 2 CAR PAINT");
    const std::uint32_t ids[9] = {286, 293, 287, 288, 289, 291, 565, 566, 567};   // (293: P2 COLOUR, the ready colours)
    for (int k = 0; k < 9; ++k) CHECK(g->rows[at + 3 + std::size_t(k)].id == ids[k]);
    CHECK(g->rows[at + 5].label == "P2 PAINT RED" && g->rows[at + 5].disabled && g->rows[at + 5].swatch == 0x1E5AD2);
    CHECK(g->rows[at + 8].label == "P2 DECALS" && g->rows[at + 8].value == 1 && g->rows[at + 11].label == "P2 BOOST GLOW COLOUR");
    Settings e;
    CHECK(apply_edit(e, Edit{285, 2, 0, false}) && e.paint_finish == 2);
    CHECK(apply_edit(e, Edit{286, 1, 0, false}) && e.p2_car_paint == 1);
    CHECK(apply_edit(e, Edit{287, 17, 0, false}) && e.p2_paint_red == 255);
    CHECK(apply_edit(e, Edit{289, 0, 0, false}) && e.p2_paint_blue == 0);
    CHECK(apply_edit(e, Edit{291, 0, 0, false}) && !e.p2_car_decals);
    const Settings back = from_ini(to_ini(e));
    CHECK(back.paint_finish == 2 && back.p2_car_paint == 1 && back.p2_paint_red == 255 && back.p2_paint_blue == 0 && !back.p2_car_decals);
    CHECK(from_ini("paint_finish = 3\n").paint_finish == 3 && from_ini("paint_finish = 4\n").paint_finish == 0);   // (options3: 3 Chrome)
    // every word of the new rows has its translation
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"})
        for (const std::string& m : untranslated(c, code))
            if (m.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") != std::string::npos && m != "Metallic" &&
                (m.rfind("P2 ", 0) == 0 || m.find("PAINT") != std::string::npos || m.find("FINISH") != std::string::npos ||
                 m.find("aint") != std::string::npos || m.find("Gloss") != std::string::npos || m.find("Pearl") != std::string::npos)) {
                std::printf("  %s lacks: %s\n", code, m.c_str());
                CHECK(false);
            }
}

TEST(night_rows) {
    // night (remaster-features §17 / §18): 1.3.0 holds TIME OF DAY, MOON and AMBIENT OCCLUSION back (night still being
    // finished; AO draws noise lines): only SURFACE DETAIL (372) shows in GRAPHICS > LIGHTING. The ids, the edits and the
    // ini keys stay, so the rows come back unchanged
    Settings s;
    CHECK(s.time_of_day == 0 && s.moon && !s.surface_detail && !s.ambient_occlusion);
    Content c = build_content(s, env_hd(true));
    const Row* surf = nullptr;
    bool held = false;
    for (const Tab& t : c.tabs)
        for (std::size_t k = 0; k < t.rows.size(); ++k) {
            const Row& r = t.rows[k];
            if (r.label == "TIME OF DAY" || r.label == "MOON" || r.label == "AMBIENT OCCLUSION") held = true;
            if (r.label == "SURFACE DETAIL") { surf = &r; CHECK(t.label == "GRAPHICS" && k > 1 && t.rows[k - 1].label == "LIGHTING"); }
        }
    CHECK(!held && surf);
    if (!surf) return;
    CHECK(surf->id == 372 && surf->value == 0);
    Settings e;
    CHECK(apply_edit(e, Edit{370, 1, 0, false}) && e.time_of_day == 1);
    CHECK(apply_edit(e, Edit{371, 0, 0, false}) && !e.moon);
    CHECK(apply_edit(e, Edit{surf->id, 1, 0, false}) && e.surface_detail);
    CHECK(apply_edit(e, Edit{373, 1, 0, false}) && e.ambient_occlusion);
    const Settings back = from_ini(to_ini(e));
    CHECK(back.time_of_day == 1 && !back.moon && back.surface_detail && back.ambient_occlusion);
    CHECK(from_ini("time_of_day = 2\n").time_of_day == 0);   // out of range: the default
    const Settings low = with_preset(e, Preset::kLow);
    CHECK(low.time_of_day == 1 && low.surface_detail && low.ambient_occlusion);   // the presets leave them
}

TEST(tunnel_lights_row) {
    // nightfix (remaster-features §35.4): GRAPHICS > LIGHTING's last row, TUNNEL LIGHTS Game / Glow (id 374, ini
    // `tunnel_lights`), Glow by default; PS2 ORIGINAL sets Game, the other presets leave it; translated in every language
    Settings s;
    CHECK(s.tunnel_lights == 1);
    Content c = build_content(s, env_hd(true));
    const Row* row = nullptr;
    for (const Tab& t : c.tabs)
        for (std::size_t k = 0; k < t.rows.size(); ++k)
            if (t.rows[k].label == "TUNNEL LIGHTS") {
                row = &t.rows[k];
                CHECK(t.label == "GRAPHICS" && k + 1 == t.rows.size() && t.rows[k - 1].label == "PROP SHADOWS");   // (propshadow1 between)
            }
    CHECK(row != nullptr);
    if (!row) return;
    CHECK(row->id == 374 && row->kind == RowKind::kChoice && row->value == 1);
    // xboxglow (§35.5): Game / Glow / Xbox; the withdrawn Xbox all lamps (3) is read from an older ini as Xbox
    CHECK(row->values == std::vector<std::string>({"Game", "Glow", "Xbox"}));
    CHECK(from_ini("tunnel_lights = 3\n").tunnel_lights == 2 && from_ini("tunnel_lights = 2\n").tunnel_lights == 2);
    CHECK(from_ini("tunnel_lights = 4\n").tunnel_lights == 1);   // out of range: the default
    Settings e;
    CHECK(apply_edit(e, Edit{row->id, 3, 0, false}) && e.tunnel_lights == 2);
    CHECK(apply_edit(e, Edit{row->id, 0, 0, false}) && e.tunnel_lights == 0);
    CHECK(from_ini(to_ini(e)).tunnel_lights == 0);
    CHECK(from_ini(to_ini(s)).tunnel_lights == 1);
    CHECK(with_preset(s, Preset::kPs2).tunnel_lights == 0 && with_preset(s, Preset::kHigh).tunnel_lights == 1);
    CHECK(matching_preset(Settings{}) == Preset::kHigh);
}

TEST(road_reflections_row) {
    // roadrefl (remaster-features §50): GRAPHICS > WORLD's ROAD REFLECTIONS Off / Low / High (id 377, ini `road_reflections`
    // 0-2), High by default (2026-12-10), after ROAD SHINE; PS2 ORIGINAL and LOW set Off, the other presets
    // leave it; translated in every language
    Settings s;
    CHECK(s.road_reflections == 2);
    const Content c = build_content(s, env_hd(true));
    const Row* row = nullptr;
    for (const Tab& t : c.tabs)
        for (std::size_t k = 0; k < t.rows.size(); ++k)
            if (t.rows[k].label == "ROAD REFLECTIONS") {
                row = &t.rows[k];
                CHECK(t.label == "GRAPHICS" && k > 0 && t.rows[k - 1].label == "ROAD SHINE");
            }
    CHECK(row != nullptr);
    if (!row) return;
    CHECK(row->id == 377 && row->kind == RowKind::kChoice && row->value == 2);
    CHECK(row->values == std::vector<std::string>({"Off", "Low", "High"}));
    Settings e;
    for (std::size_t v = 0; v < 3; ++v) {
        CHECK(apply_edit(e, Edit{row->id, v, 0, false}) && e.road_reflections == int(v));
        CHECK(from_ini(to_ini(e)).road_reflections == int(v));
    }
    CHECK(from_ini("road_reflections = 3\n").road_reflections == 2);   // out of range: the default
    CHECK(from_ini("").road_reflections == 2);                          // (an ini without the key: the default)
    CHECK(with_preset(e, Preset::kPs2).road_reflections == 0 && with_preset(e, Preset::kLow).road_reflections == 0);
    CHECK(with_preset(e, Preset::kHigh).road_reflections == 2 && with_preset(e, Preset::kUltra).road_reflections == 2);
    CHECK(matching_preset(Settings{}) == Preset::kHigh);
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"})
        for (const std::string& m : untranslated(c, code)) {
            const bool ours = m.find("ROAD REFLECTIONS") != std::string::npos || m.find("mirrors the cars") != std::string::npos ||
                              m.find("long streaks") != std::string::npos || m.find("softer reflection") != std::string::npos;
            if (ours) std::printf("  %s lacks: %s\n", code, m.c_str());
            CHECK(!ours);
        }
}

TEST(lamp_shadows_row) {
    // nightshadow (remaster-features §51): GRAPHICS > LIGHTING's LAMP SHADOWS Off / Low / High (id 378, ini `lamp_shadows` 0-2),
    // Off by default; with EXPERIMENTAL NIGHT only, after PROP SHADOWS; PS2 ORIGINAL and LOW set Off, the other presets
    // leave it; translated in every language
    Settings s;
    CHECK(s.lamp_shadows == 0);
    for (const Tab& t : build_content(s, env_hd(true)).tabs)
        for (const Row& r : t.rows) CHECK(r.label != "LAMP SHADOWS");
    s.extra_night = true;
    const Content c = build_content(s, env_hd(true));
    const Row* row = nullptr;
    for (const Tab& t : c.tabs)
        for (std::size_t k = 0; k < t.rows.size(); ++k)
            if (t.rows[k].label == "LAMP SHADOWS") {
                row = &t.rows[k];
                CHECK(t.label == "GRAPHICS" && k > 0 && t.rows[k - 1].label == "PROP SHADOWS");
            }
    CHECK(row != nullptr);
    if (!row) return;
    CHECK(row->id == 378 && row->kind == RowKind::kChoice && row->value == 0);
    CHECK(row->values == std::vector<std::string>({"Off", "Low", "High"}));
    Settings e;
    for (std::size_t v = 0; v < 3; ++v) {
        CHECK(apply_edit(e, Edit{row->id, v, 0, false}) && e.lamp_shadows == int(v));
        CHECK(from_ini(to_ini(e)).lamp_shadows == int(v));
    }
    CHECK(from_ini("lamp_shadows = 3\n").lamp_shadows == 0);   // out of range: the default
    CHECK(with_preset(e, Preset::kPs2).lamp_shadows == 0 && with_preset(e, Preset::kLow).lamp_shadows == 0);
    CHECK(with_preset(e, Preset::kHigh).lamp_shadows == 2 && with_preset(e, Preset::kUltra).lamp_shadows == 2);
    CHECK(matching_preset(Settings{}) == Preset::kHigh);
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"})
        for (const std::string& m : untranslated(c, code)) {
            const bool ours = m.find("LAMP SHADOWS") != std::string::npos || m.find("street lamps above") != std::string::npos ||
                              m.find("lamp posts and signs") != std::string::npos || m.find("fewer lamps") != std::string::npos;
            if (ours) std::printf("  %s lacks: %s\n", code, m.c_str());
            CHECK(!ours);
        }
}

TEST(headlight_beams_row) {
    // headbeam (remaster-features §53): GRAPHICS > LIGHTING's HEADLIGHT BEAMS Classic / Shaped (id 379, ini `headlight_beams`
    // 0-1), Classic by default; with EXPERIMENTAL NIGHT only, after LAMP SHADOWS; PS2 ORIGINAL and LOW set Classic, the
    // other presets leave it; translated in every language
    Settings s;
    CHECK(s.headlight_beams == 0);
    for (const Tab& t : build_content(s, env_hd(true)).tabs)
        for (const Row& r : t.rows) CHECK(r.label != "HEADLIGHT BEAMS");
    s.extra_night = true;
    const Content c = build_content(s, env_hd(true));
    const Row* row = nullptr;
    for (const Tab& t : c.tabs)
        for (std::size_t k = 0; k < t.rows.size(); ++k)
            if (t.rows[k].label == "HEADLIGHT BEAMS") {
                row = &t.rows[k];
                CHECK(t.label == "GRAPHICS" && k > 0 && t.rows[k - 1].label == "LAMP SHADOWS");
            }
    CHECK(row != nullptr);
    if (!row) return;
    CHECK(row->id == 379 && row->kind == RowKind::kChoice && row->value == 0);
    CHECK(row->values == std::vector<std::string>({"Classic", "Shaped"}));
    Settings e;
    for (std::size_t v = 0; v < 2; ++v) {
        CHECK(apply_edit(e, Edit{row->id, v, 0, false}) && e.headlight_beams == int(v));
        CHECK(from_ini(to_ini(e)).headlight_beams == int(v));
    }
    CHECK(from_ini("headlight_beams = 2\n").headlight_beams == 0);   // out of range: the default
    CHECK(with_preset(e, Preset::kPs2).headlight_beams == 0 && with_preset(e, Preset::kLow).headlight_beams == 0);
    CHECK(with_preset(e, Preset::kHigh).headlight_beams == 1 && with_preset(e, Preset::kUltra).headlight_beams == 1);
    CHECK(matching_preset(Settings{}) == Preset::kHigh);
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"})
        for (const std::string& m : untranslated(c, code)) {
            const bool ours = m.find("HEADLIGHT BEAMS") != std::string::npos || m == "Classic" || m == "Shaped" ||
                              m.find("low beams") != std::string::npos || m.find("round pool") != std::string::npos;
            if (ours) std::printf("  %s lacks: %s\n", code, m.c_str());
            CHECK(!ours);
        }
}

TEST(lamp_haze_row) {
    // lamphaze (remaster-features §54): GRAPHICS > LIGHTING's LAMP HAZE Off / Low / High (id 386, ini `lamp_haze` 0-2), Off by
    // default; with EXPERIMENTAL NIGHT only, after HEADLIGHT BEAMS; PS2 ORIGINAL and LOW set Off, the other presets leave
    // it; translated in every language
    Settings s;
    CHECK(s.lamp_haze == 0);
    for (const Tab& t : build_content(s, env_hd(true)).tabs)
        for (const Row& r : t.rows) CHECK(r.label != "LAMP HAZE");
    s.extra_night = true;
    const Content c = build_content(s, env_hd(true));
    const Row* row = nullptr;
    for (const Tab& t : c.tabs)
        for (std::size_t k = 0; k < t.rows.size(); ++k)
            if (t.rows[k].label == "LAMP HAZE") {
                row = &t.rows[k];
                CHECK(t.label == "GRAPHICS" && k > 0 && t.rows[k - 1].label == "HEADLIGHT BEAMS");
            }
    CHECK(row != nullptr);
    if (!row) return;
    CHECK(row->id == 386 && row->kind == RowKind::kChoice && row->value == 0);
    CHECK(row->values == std::vector<std::string>({"Off", "Low", "High"}));
    Settings e;
    for (std::size_t v = 0; v < 3; ++v) {
        CHECK(apply_edit(e, Edit{row->id, v, 0, false}) && e.lamp_haze == int(v));
        CHECK(from_ini(to_ini(e)).lamp_haze == int(v));
    }
    CHECK(from_ini("lamp_haze = 3\n").lamp_haze == 0);   // out of range: the default
    CHECK(with_preset(e, Preset::kPs2).lamp_haze == 0 && with_preset(e, Preset::kLow).lamp_haze == 0);
    CHECK(with_preset(e, Preset::kHigh).lamp_haze == 2 && with_preset(e, Preset::kUltra).lamp_haze == 2);
    CHECK(matching_preset(Settings{}) == Preset::kHigh);
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"})
        for (const std::string& m : untranslated(c, code)) {
            const bool ours = m.find("LAMP HAZE") != std::string::npos || m.find("air glows") != std::string::npos ||
                              m.find("nearest lamps only") != std::string::npos;
            if (ours) std::printf("  %s lacks: %s\n", code, m.c_str());
            CHECK(!ours);
        }
}

TEST(road_arrows_row) {
    // arrowglow (remaster-features §35.6): GRAPHICS > LIGHTING's ROAD ARROWS AT NIGHT As by day / Glow (id 375, ini
    // `road_arrows`), Glow by default; on the page with EXPERIMENTAL NIGHT only (after MOON); the presets leave it;
    // translated in every language
    Settings s;
    CHECK(s.road_arrows == 1);
    for (const Tab& t : build_content(s, env_hd(true)).tabs)
        for (const Row& r : t.rows) CHECK(r.label != "ROAD ARROWS AT NIGHT");   // (night off: no row)
    s.extra_night = true;
    const Content c = build_content(s, env_hd(true));
    const Row* row = nullptr;
    for (const Tab& t : c.tabs)
        for (std::size_t k = 0; k < t.rows.size(); ++k)
            if (t.rows[k].label == "ROAD ARROWS AT NIGHT") {
                row = &t.rows[k];
                CHECK(t.label == "GRAPHICS" && k > 0 && t.rows[k - 1].label == "MOON");
            }
    CHECK(row != nullptr);
    if (!row) return;
    CHECK(row->id == 375 && row->kind == RowKind::kChoice && row->value == 1);
    CHECK(row->values == std::vector<std::string>({"As by day", "Glow"}));
    Settings e;
    CHECK(apply_edit(e, Edit{row->id, 0, 0, false}) && e.road_arrows == 0);
    CHECK(from_ini(to_ini(e)).road_arrows == 0 && from_ini(to_ini(s)).road_arrows == 1);
    CHECK(apply_edit(e, Edit{row->id, 1, 0, false}) && e.road_arrows == 1);
    CHECK(from_ini("road_arrows = 2\n").road_arrows == 1);   // out of range: the default
    CHECK(with_preset(e, Preset::kPs2).road_arrows == 1 && with_preset(Settings{}, Preset::kLow).road_arrows == 1);
    e.road_arrows = 0;
    CHECK(with_preset(e, Preset::kHigh).road_arrows == 0);
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"})
        for (const std::string& m : untranslated(c, code)) {
            const bool ours = m.find("ROAD ARROWS") != std::string::npos || m == "As by day" || m.find("arrow and cross") != std::string::npos ||
                              m.find("As by day:") != std::string::npos;
            if (ours) std::printf("  %s lacks: %s\n", code, m.c_str());
            CHECK(!ours);
        }
}

TEST(window_light_row) {
    // windowtint (remaster-features §35.10): GRAPHICS > LIGHTING's WINDOW LIGHT COLOUR As set / Warm / Neutral / Cool /
    // Mixed (id 376, ini `window_light` 0-4), As set by default; with EXPERIMENTAL NIGHT only (after ROAD ARROWS AT NIGHT);
    // the presets leave it; translated in every language
    Settings s;
    CHECK(s.window_light == 0);
    for (const Tab& t : build_content(s, env_hd(true)).tabs)
        for (const Row& r : t.rows) CHECK(r.label != "WINDOW LIGHT COLOUR");
    s.extra_night = true;
    const Content c = build_content(s, env_hd(true));
    const Row* row = nullptr;
    for (const Tab& t : c.tabs)
        for (std::size_t k = 0; k < t.rows.size(); ++k)
            if (t.rows[k].label == "WINDOW LIGHT COLOUR") {
                row = &t.rows[k];
                CHECK(t.label == "GRAPHICS" && k > 0 && t.rows[k - 1].label == "ROAD ARROWS AT NIGHT");
            }
    CHECK(row != nullptr);
    if (!row) return;
    CHECK(row->id == 376 && row->kind == RowKind::kChoice && row->value == 0);
    CHECK(row->values == std::vector<std::string>({"As set", "Warm", "Neutral", "Cool", "Mixed"}));
    Settings e;
    for (std::size_t v = 0; v < 5; ++v) {
        CHECK(apply_edit(e, Edit{row->id, v, 0, false}) && e.window_light == int(v));
        CHECK(from_ini(to_ini(e)).window_light == int(v));
    }
    CHECK(from_ini("window_light = 5\n").window_light == 0);   // out of range: the default
    CHECK(with_preset(e, Preset::kPs2).window_light == 4 && with_preset(e, Preset::kHigh).window_light == 4);
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"})
        for (const std::string& m : untranslated(c, code)) {
            const bool ours = m.find("WINDOW LIGHT") != std::string::npos || m == "As set" || m == "Warm" || m == "Neutral" || m == "Cool" ||
                              m.find("lit window") != std::string::npos || m.find("As set:") != std::string::npos ||
                              m.find("each window") != std::string::npos;
            if (ours) std::printf("  %s lacks: %s\n", code, m.c_str());
            CHECK(!ours);
        }
}

TEST(weather_setting_held_back) {
    // weather (remaster-features §38): WEATHER Dry / Rain (id 650, ini `weather`), Dry by default and held back with night
    // mode: no row on the page yet, the edit and the ini work; its words are translated in every language
    Settings s;
    CHECK(s.weather == 0);
    Content c = build_content(s, env_hd(true));
    for (const Tab& t : c.tabs)
        for (const Row& r : t.rows) CHECK(r.id != 650 && r.label != "WEATHER");
    Settings e;
    CHECK(apply_edit(e, Edit{650, 1, 0, false}) && e.weather == 1);
    CHECK(from_ini(to_ini(e)).weather == 1 && from_ini(to_ini(s)).weather == 0);
    CHECK(with_preset(e, Preset::kPs2).weather == 1 && matching_preset(Settings{}) == Preset::kHigh);
    // RAIN VOLUME (row 651, ini rain_volume 0..200, 100 default): held back too; 21 steps of 10 %
    CHECK(s.rain_volume == 100);
    for (const Tab& t : c.tabs)
        for (const Row& r : t.rows) CHECK(r.id != 651);
    CHECK(apply_edit(e, Edit{651, 15, 0, false}) && e.rain_volume == 150 && from_ini(to_ini(e)).rain_volume == 150);
    for (const char* w : {"WEATHER", "Dry", "Rain", "Rain: falling rain, wet roads that mirror the lights, spray from the wheels and a grey sky.",
                          "Dry: the game's own weather.", "RAIN VOLUME", "The rain's sound, on top of the game's own EFFECTS volume."})
        for (const i18n::Table& t : i18n::kTables) {
            bool found = false;
            for (std::size_t k = 0; k < t.count && !found; ++k) found = std::string(w) == t.entries[k].en;
            CHECK(found);
        }
}

TEST(bonnet_camera_rows) {
    // incar (private branch): DISPLAY > CAMERA's BONNET CAMERA (745) and REAR-VIEW MIRROR (746, greyed without it), off by
    // default, ini bonnet_camera / rear_mirror, drawn only (not in the EXTRAS word), translated in every language
    Settings s;
    CHECK(!s.bonnet_camera && s.rear_mirror == 0);
    auto row = [](const Settings& v, std::uint32_t id) -> const Row* {
        static Content c;
        c = build_content(v, Env{true});
        for (const Tab& t : c.tabs)
            for (const Row& r : t.rows) if (r.id == id) return &r;
        return nullptr;
    };
    // (2026-12-14: REAR-VIEW MIRROR Off / Bonnet camera / All views, never greyed)
    CHECK(row(s, 745) && row(s, 746) && !row(s, 746)->disabled);
    Settings e = s;
    CHECK(apply_edit(e, Edit{745, 1, 0, false}) && e.bonnet_camera && apply_edit(e, Edit{746, 2, 0, false}) && e.rear_mirror == 2);
    CHECK(row(e, 746)->value == 2 && extras_bits(e) == extras_bits(s));
    const Settings back = from_ini(to_ini(e));
    CHECK(back.bonnet_camera && back.rear_mirror == 2);
    CHECK(from_ini("rear_mirror = 1\n").rear_mirror == 1 && from_ini("rear_mirror = 7\n").rear_mirror == 0);   // (out of range: refused)
    for (const char* w : {"BONNET CAMERA", "REAR-VIEW MIRROR", "Bonnet camera", "All views"})
        for (const i18n::Table& t : i18n::kTables) {
            bool found = false;
            for (std::size_t k = 0; k < t.count && !found; ++k) found = std::string(w) == t.entries[k].en;
            CHECK(found);
        }
}

TEST(rain_strength_row) {
    // rainwet (1.6.0): EXTRAS > NIGHT AND RAIN's RAIN STRENGTH (729: Light / Normal / Heavy, ini rain_strength, Normal by
    // default), shown with RAIN on only; drawn only (not in the EXTRAS word); translated in every language. WIPERS (730,
    // ini rain_wipers) taken out: no row, an older file's key read and ignored
    Settings s;
    CHECK(s.rain_strength == 1);
    auto has = [](const Settings& v, std::uint32_t id) {
        for (const Tab& t : build_content(v, env_hd(true)).tabs)
            for (const Row& r : t.rows) if (r.id == id) return true;
        return false;
    };
    CHECK(!has(s, 729) && !has(s, 730));
    s.extra_rain = true;
    CHECK(has(s, 729) && !has(s, 730));
    Settings e = s;
    CHECK(apply_edit(e, Edit{729, 2, 0, false}) && e.rain_strength == 2 && !apply_edit(e, Edit{730, 0, 0, false}));
    CHECK(extras_bits(e) == extras_bits(s));
    const Settings back = from_ini(to_ini(e));
    CHECK(back.rain_strength == 2 && to_ini(e).find("rain_wipers") == std::string::npos);
    CHECK(from_ini("rain_strength = 7\n").rain_strength == 1 && from_ini("rain_wipers = 2\nrain_strength = 2\n").rain_strength == 2);
    for (const char* w : {"RAIN STRENGTH", "Light", "Normal", "Heavy"})
        for (const i18n::Table& t : i18n::kTables) {
            bool found = false;
            for (std::size_t k = 0; k < t.count && !found; ++k) found = std::string(w) == t.entries[k].en;
            if (!found) std::printf("  %s lacks: %s\n", t.code, w);
            CHECK(found);
        }
}

TEST(sun_shadow_row) {
    // sunshadow (remaster-features §19): GRAPHICS > LIGHTING's last row but PROP SHADOWS, SUN SHADOWS Off / On (id 390, ini `sun_shadows`), off by
    // default; the PS2 and Low presets turn it off, the others leave it; translated in every language
    Settings s;
    CHECK(!s.sun_shadows);
    Content c = build_content(s, env_hd(true));
    const Row* row = nullptr;
    for (const Tab& t : c.tabs)
        for (std::size_t k = 0; k < t.rows.size(); ++k)
            if (t.rows[k].label == "SUN SHADOWS") {
                row = &t.rows[k];
                // (1.3.0: AO held back; propshadow1: PROP SHADOWS after it, nightfix: TUNNEL LIGHTS last)
                CHECK(t.label == "GRAPHICS" && k + 3 == t.rows.size() && t.rows[k + 1].label == "PROP SHADOWS" && t.rows[k - 1].label == "SURFACE DETAIL");
            }
    CHECK(row != nullptr);
    if (!row) return;
    CHECK(row->id == 390 && row->kind == RowKind::kToggle && row->value == 0);
    Settings e;
    CHECK(apply_edit(e, Edit{row->id, 1, 0, false}) && e.sun_shadows);
    CHECK(from_ini(to_ini(e)).sun_shadows);
    CHECK(!from_ini(to_ini(s)).sun_shadows);
    CHECK(!with_preset(e, Preset::kPs2).sun_shadows && !with_preset(e, Preset::kLow).sun_shadows);
    CHECK(with_preset(e, Preset::kMedium).sun_shadows && with_preset(e, Preset::kHigh).sun_shadows && with_preset(e, Preset::kUltra).sun_shadows);
    CHECK(matching_preset(Settings{}) == Preset::kHigh);   // the defaults are still the High preset
    CHECK(matching_preset(e) == Preset::kHigh);            // (High leaves the row)
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"}) {
        Content t = build_content(e, env_hd(true));
        translate(t, code);
        for (const Tab& tab : t.tabs)
            for (const Row& r : tab.rows)
                if (r.id == 390) CHECK(r.label != "SUN SHADOWS" && r.description.find("cast by the sun") == std::string::npos &&
                                       r.description.find("Sharper") == std::string::npos && r.description.find("bridges") == std::string::npos);
    }
}

TEST(row_ids_unique) {
    // Every row, action and section id on the page is unique, across every configuration of the host's sections (three
    // collisions on 2026-11-19: CAR PAINT / GARAGE CAMERA at 280, night's first rows at 350-351 on the CONTROLS host ids).
    // Within one page no id may appear twice; and no row of the page's own (built without the host sections) may sit on
    // an id page.h reserves for the host's rows and actions.
    std::vector<Content> pages;
    Env base = env_hd(true);
    base.music = true;
    base.portable.shown = true;   // portable mode (1.3.0): PORTABLE MODE (405)
    base.language_import = true;
    base.languages = {{"FR", "Fran\xC3\xA7" "ais (French)"}};
    base.dj_voices = {{"FR", "F", 1, 0, -1}, {"GE", "G", 0, 1, -1}, {"IT", "I", 1, 0, 5}, {"SP", "S", 1, 1, -1},   // 1.3.0
                      {"FR", "F", 1, 0, -1, true}, {"GE", "G", 0, 1, -1, true}, {"IT", "I", 1, 0, 5, true}, {"SP", "S", 1, 1, -1, true}};
    base.profile = 1;
    base.next_profile = 2;
    Settings s;
    s.hd_pack_dir = "/packs/SLUS-21050";
    s.music_folder = "/music";
    s.car_paint = 1;
    s.time_of_day = 1;
    const Content own = build_content(s, base);
    pages.push_back(own);
    for (std::size_t player = 0; player < 3; ++player)
        for (std::size_t device = 0; device < 2; ++device) {
            Env e = base;
            e.controls.on = true;
            e.controls.gyro = true;
            e.controls.player = player;
            e.controls.device = device;
            e.controls.status = "PLAYER 1 CROSS: B";
            e.controls.actions = {{"CROSS", "ENTER, Z", "Driving: accelerate."}, {"CIRCLE", "X, H", ""},
                                  {"PHOTO: MOTION BLUR", "J", "", kActionCtlPhotoFirst}};   // photoblur: the second block
            pages.push_back(build_content(s, e));
        }
    for (const Content& c : pages) {
        std::map<std::uint32_t, std::string> seen;
        for (const Tab& t : c.tabs)
            for (const Row& r : t.rows) {
                const auto [it, fresh] = seen.emplace(r.id, t.label + " > " + r.label);
                if (!fresh) std::printf("  id %u twice: %s and %s > %s\n", r.id, it->second.c_str(), t.label.c_str(), r.label.c_str());
                CHECK(fresh);
            }
    }
    const std::uint32_t reserved[][2] = {{kActionExportSave, kActionTuneOverlay}, {kRowCtlPlayer, kRowCtlLayout},
                                          {kRowLanguage, kActionImportLanguages}, {kActionDjFirst, kActionDjLast},
                                          {kActionTrainingFirst, kActionTrainingLast}};
    for (const Tab& t : own.tabs)
        for (const Row& r : t.rows) {
            if (r.kind == RowKind::kSection || r.id == kRowLanguage || r.id == kActionImportLanguages || (r.id >= kActionExportSave && r.id <= kActionTuneOverlay) ||
                (r.id >= kActionDjFirst && r.id <= kActionDjLast) || (r.id >= kActionTrainingFirst && r.id <= kActionTrainingLast))
                continue;   // (the page builds these host rows itself)
            for (const auto& range : reserved) {
                const bool clash = r.id >= range[0] && r.id <= range[1];
                if (clash) std::printf("  %s > %s (id %u) on a host id (%u..%u)\n", t.label.c_str(), r.label.c_str(), r.id, range[0], range[1]);
                CHECK(!clash);
            }
        }
}

TEST(dj_voice_rows) {
    // 1.3.0 VOICES (INTERFACE, after LANGUAGE): Language by default, English keeps the US DJ; kept in the ini. The
    // launcher's import rows: one per language it lists, by its fixed id, Import / Cancel / Remove by state
    const auto find = [](const Content& c, std::uint32_t id) -> const Row* {
        for (const Tab& t : c.tabs)
            for (const Row& r : t.rows)
                if (r.id == id) return &r;
        return nullptr;
    };
    Settings s;
    CHECK(s.voices == 0);
    {
        const Content none = build_content(s, env_hd(true));   // nothing imported, no language chosen: no row
        CHECK(!find(none, kRowDjVoice));
    }
    Env env = env_hd(true);
    env.languages = {{"GE", "Deutsch (German)"}};
    const Content c = build_content(s, env);
    const Row* r = find(c, kRowDjVoice);
    CHECK(r && r->label == "VOICES" && r->kind == RowKind::kChoice && r->values.size() == 2 && r->values[0] == "Language" &&
          r->values[1] == "English" && r->value == 0);
    CHECK(!find(c, kActionDjFirst + 1));   // the in-game page: no import rows
    Settings x;
    CHECK(apply_edit(x, Edit{kRowDjVoice, 1, 0, false}) && x.voices == 1);
    CHECK(from_ini(to_ini(x)).voices == 1 && from_ini(to_ini(Settings{})).voices == 0);
    CHECK(from_ini("voices = 7\n").voices != 7);
    env.language_import = true;
    env.dj_voices = {{"GE", "Deutsch (German)", 352722944, 0, -1}, {"IT", "Italiano (Italian)", 0, 330457088, -1}, {"SP", "Espa\xC3\xB1" "ol (Spanish)", 349601792, 0, 37}};
    env.dj_status = "Import cancelled: nothing was kept.";
    const Content l = build_content(s, env);
    const Row* ge = find(l, kActionDjFirst + 1);
    const Row* it = find(l, kActionDjFirst + 2);
    const Row* sp = find(l, kActionDjFirst + 3);
    CHECK(!find(l, kActionDjFirst));   // French: neither on the disc nor imported
    CHECK(ge && ge->label == "DJ VOICE: Deutsch (German)" && ge->values[0] == "Import (336 MB)" && !ge->disabled &&
          ge->description.find("Needs 336 MB") != std::string::npos && ge->description.find("nothing was kept") != std::string::npos);
    CHECK(it && it->values[0] == "Remove (315 MB)");
    CHECK(sp && sp->values[0] == "Cancel (37 %)");
    // the race training videos' rows: their own ids after the DJ's
    env.dj_voices.push_back({"GE", "Deutsch (German)", 135668524, 0, -1, true});
    const Content tv = build_content(s, env);
    const Row* tge = find(tv, kActionTrainingFirst + 1);
    CHECK(tge && tge->label == "TRAINING VIDEOS: Deutsch (German)" && tge->values[0] == "Import (129 MB)" &&
          tge->description.find("English pictures") != std::string::npos);
    CHECK(find(tv, kActionDjFirst + 1) && find(tv, kActionDjFirst + 1)->label == "DJ VOICE: Deutsch (German)");
    // translated: the labels' and values' patterns keep the names and numbers
    Content t = l;
    translate(t, "GE");
    const Row* gde = find(t, kActionDjFirst + 1);
    CHECK(gde && gde->label == "DJ-STIMME: Deutsch (German)" && gde->values[0] == "Importieren (336 MB)");
}

TEST(analog_triggers_row) {
    // 1.0.1 ANALOG TRIGGERS (INTERFACE, after CAR SERIES): on by default, a live toggle, kept in the ini
    Settings s;
    CHECK(s.analog_pedals);
    const Content c = build_content(s, env_hd(true));   // kept: `row` points into it
    const Row* row = nullptr;
    for (const Tab& t : c.tabs)
        for (const Row& r : t.rows)
            if (r.label == "ANALOG TRIGGERS") row = &r;
    CHECK(row && row->id == 272 && row->kind == RowKind::kToggle && row->value == 1);
    Settings x;
    CHECK(apply_edit(x, Edit{272, 0, 0, false}) && !x.analog_pedals);
    CHECK(apply_edit(x, Edit{272, 1, 0, false}) && x.analog_pedals);
    x.analog_pedals = false;
    CHECK(!from_ini(to_ini(x)).analog_pedals && from_ini(to_ini(Settings{})).analog_pedals);
}

// padpaint (review): a `{}` entry is looked up by its pattern and the argument put in after, whatever the argument says
TEST(translations_cover_the_save_notices) {
    // saveflow: the save bubble's lines (live.cpp show_save_bubble: save_store.h ProfileCard's texts, one per " - " part)
    // and the launcher's Set aside strings, in each language; the composed ones translate as a whole
    static const char* const kWords[] = {
        "Set aside file {}?", "The game can't play profile-{}.sav.", "Why: {}.",
        "It is renamed in the save folder (kept, not deleted) and the file starts empty: the game makes a new profile at its first save.",
        "Quit the game first if it is running.", "Set aside", "Set aside as {}.", "The game starts this file fresh.",
        "Cannot set it aside: {}", "Can't be played: damaged or unreadable", "Set aside file {} and start fresh...",
        "Renames profile-{}.sav in the save folder (kept, not deleted) so that the game starts this file empty.", "Asks first.",
        "SAVED", "SAVE FAILED", "YOUR LAST SAVE IS KEPT", "RETRYING", "SAVED AGAIN TO PROFILE {}", "NOT SAVED", "CAN'T READ {}",
        "PROGRESS WON'T BE SAVED THIS SESSION", "THE LAUNCHER'S SAVES PAGE CAN SET IT ASIDE", "{} CHANGED OUTSIDE THE GAME",
        "SAVED TO {}", "A SAVE WAS IMPORTED: RESTART THE GAME TO PLAY IT", "SAVE WARNING",
        "ANOTHER GAME ON THIS COMPUTER USES THIS SAVE FOLDER", "PLAY ONE AT A TIME",
        "Progress from {} was saved beside it, because the file changed while the game was running.", "Use it", "Leave it",
        "Makes it this file's save; the current one is kept as a backup (.bak and backups).",
        "Hides this line; the file stays in the save folder.", "Use the progress from {}?", "It replaces profile-{}.sav.",
        "The current one is kept as profile-{}.sav.bak and in backups.", "Now using the progress from {}.", "Cannot use it: {}",
    };
    for (const i18n::Table& t : i18n::kTables)
        for (const char* w : kWords) {
            bool found = false;
            for (std::size_t k = 0; k < t.count && !found; ++k) found = std::strcmp(t.entries[k].en, w) == 0 && t.entries[k].text[0] != 0;
            if (!found) std::printf("  %s lacks: %s\n", t.code, w);
            CHECK(found);
        }
    using b3settings::translate_text;
    CHECK(translate_text("SAVED", "FR") == "SAUVEGARD\xC3\x89");
    CHECK(translate_text("CAN'T READ PROFILE-1.SAV", "GE") == "PROFILE-1.SAV IST NICHT LESBAR");
    CHECK(translate_text("PROFILE-2.SAV CHANGED OUTSIDE THE GAME", "SW") == "PROFILE-2.SAV \xC3\x84NDRADES UTANF\xC3\x96R SPELET");
    CHECK(translate_text("SAVED TO PROFILE-1-UNSAVED-20261120-101500.SAV", "IT") == "SALVATO IN PROFILE-1-UNSAVED-20261120-101500.SAV");
    CHECK(translate_text("SAVED AGAIN TO PROFILE 2", "DU") == "WEER OPGESLAGEN IN PROFIEL 2");
    CHECK(translate_text("Set aside file 3?", "SP") == "\xC2\xBF" "Apartar el archivo 3?");
    const std::string modal = translate_text("The game can't play profile-1.sav. Why: the game's save is damaged (its checksum does not match). "
                                             "Quit the game first if it is running.", "FR");
    CHECK(modal == "Le jeu ne peut pas lire profile-1.sav. Raison : the game's save is damaged (its checksum does not match). "
                   "Quitter d'abord le jeu s'il est lanc\xC3\xA9.");
}

TEST(translate_format_pattern_then_argument) {
    using b3settings::translate_format;
    CHECK(translate_format("(NOT SAVED: {})", "disk full", "FR") == "(NON ENREGISTR\xC3\x89 : disk full)");
    // a reason with sentences, or reading as another entry's text, stays the argument
    CHECK(translate_format("(NOT SAVED: {})", "Off. On", "FR") == "(NON ENREGISTR\xC3\x89 : Off. On)");
    CHECK(translate_format("{} DEG", "5", "GE") == "5 GRAD" && translate_format("{} DEG", "0", "SW") == "0 GRADER");
    CHECK(translate_format("{} DEG", "5", "") == "5 DEG" && translate_format("(NOT SAVED: {})", "x", "") == "(NOT SAVED: x)");
    CHECK(translate_format("{} DEG", "5", "XX") == "5 DEG");   // no table: English
}

// langfix: a phrase is translated whole or left as it is. A `{}` the key joins to a word with a bare space ("{} cars")
// takes a value, never the sentence's own English words ("the cars" gave "the Autos"); one after ": " takes any text.
TEST(translations_whole_or_left) {
    using b3settings::translate_text;
    using b3settings::translate_format;
    CHECK(translate_text("12 cars", "GE") == "12 Autos");
    CHECK(translate_text("the cars", "GE").find("the Autos") == std::string::npos);   // (its own entry, or English whole)
    CHECK(translate_text("(NOT SAVED: disk full)", "FR") == "(NON ENREGISTR\xC3\x89 : disk full)");   // (a reason: a value)
    // several values, in order; a key the table has as sentences: each sentence with its own values
    CHECK(translate_format("{}: {} also drives {}.", std::vector<std::string>{"Player 1", "F5", "photo"}, "GE") == "Player 1: F5 steuert auch photo.");
    CHECK(translate_format("{}: {} also drives {}.", std::vector<std::string>{"A", "B", "C"}, "") == "A: B also drives C.");
    const std::string two = translate_format("Their files are deleted from this PC ({} MB). You can import them again from the disc.",
                                             std::vector<std::string>{"12"}, "GE");
    CHECK(two.find("12 MB") != std::string::npos && two.find("Their files") == std::string::npos);
    // the language check's "translated already": a translation, a part of one, not an English text
    CHECK(b3settings::is_translation("12 Autos", "GE") && b3settings::is_translation("Spieldaten", "GE"));
    CHECK(!b3settings::is_translation("the game program", "GE"));
    // a reason around another reason: both translated
    const std::string why = b3settings::translate_reason("could not download it (too many redirects)", "GE");
    CHECK(why.find("redirects") == std::string::npos && why.find("could not") == std::string::npos);
    CHECK(b3settings::translate_reason("could not download it (disk full)", "GE").find("(disk full)") != std::string::npos);
}

// langfix (review): a text made from a known pattern and values (b3settings::fill) is translated by its pattern, the
// values put in as they are: never read as words, never looked up (only a value fill() made itself, a reason)
TEST(translations_values_as_they_are) {
    using b3settings::fill;
    using b3settings::translate_text;
    using b3settings::translate_reason;
    for (const char* lang : {"GE", "JA"}) {
        const std::string king = translate_text(fill("Moved {} up.", {"Return of the King"}), lang);
        CHECK(king.find("Return of the King") != std::string::npos && king.find("Moved") == std::string::npos);
        const std::string settings = translate_text(fill("Moved {} up.", {"Settings"}), lang);   // (a name the tables have)
        CHECK(settings.find("Settings") != std::string::npos && settings.find("Moved") == std::string::npos);
        const std::string braces = translate_text(fill("Moved {} up.", {"{}"}), lang);
        CHECK(braces.find("{}") != std::string::npos && braces.find("Moved") == std::string::npos);
        const std::string alex = translate_text(fill("Uninstall {}?", {"alex"}), lang);
        CHECK(alex.find("alex") != std::string::npos && alex.find("Uninstall") == std::string::npos);
        const std::string music = translate_text(fill("Found and remembered: {}", {"music"}), lang);
        CHECK(music.find("music") != std::string::npos && music.find("Found") == std::string::npos);
        const std::string x86 = translate_text(fill("cannot write {} (is the disk full?)", {"C:\\Program Files (x86)\\Burnout 3\\x.dat"}), lang);
        CHECK(x86.find("C:\\Program Files (x86)\\Burnout 3\\x.dat") != std::string::npos && x86.find("cannot write") == std::string::npos);
        const std::string jp = translate_text(fill("The folder is not there: {}", {"C:\\\xE3\x82\xB2\xE3\x83\xBC\xE3\x83\xA0\\Burnout 3"}), lang);
        CHECK(jp.find("\xE3\x82\xB2\xE3\x83\xBC\xE3\x83\xA0") != std::string::npos && jp.find("is not there") == std::string::npos);
        // a reason inside a reason: both translated, the address as it is
        const std::string nested = translate_reason(fill("could not download it ({})", {fill("the address leads to {}, which is not GitHub", {"settings.example"})}), lang);
        CHECK(nested.find("settings.example") != std::string::npos && nested.find("could not") == std::string::npos && nested.find("which is not") == std::string::npos);
    }
    CHECK(translate_text(fill("Moved {} up.", {"Return of the King"}), "") == "Moved Return of the King up.");   // English: as made
    // (review) a text "{}" makes is its value again: no endless lookup; and the memory keeps the newest, the oldest go
    const std::string self = fill("{}", {"Moved {} up."});
    CHECK(translate_text(fill("{}", {self}), "GE") == self);
    const std::string first = fill("Moved {} up.", {"memory 0"});
    for (int k = 1; k <= 5000; ++k) fill("Moved {} up.", {"memory " + std::to_string(k)});
    CHECK(!b3settings::filled(first, nullptr) && b3settings::filled(fill("Moved {} up.", {"memory 5000"}), nullptr));
    b3settings::Filled got;
    CHECK(b3settings::filled(fill("Moved {} up.", {"memory 4999"}), &got) && got.values.size() == 1 && got.values[0] == "memory 4999");
}

// ---- settingsui (2026-11-20): the page tidied up ----

// Every row, action and section id on a page is used once (the 280 / 290 / 350 collisions: an edit sent to the wrong
// row): the fullest game page (a card, a controller with its gyro, a status, a pack, music, mods, a host tab) and the
// launcher's
// portable mode (1.3.0): PORTABLE MODE on GAME > STARTING AND LOADING only when the host offers it (never in the launcher's
// copy of the game's tabs: its LAUNCHER tab has the row), its value the request when one is pending, the launcher's and
// the game's words, every reason translated; its edit is the host's (apply_edit leaves it)
TEST(portable_mode_row) {
    const auto find = [](const Content& c) -> const Row* {
        for (const Tab& t : c.tabs)
            for (const Row& r : t.rows)
                if (r.id == kRowPortable) return &r;
        return nullptr;
    };
    Settings s;
    Env e = env_hd(true);
    CHECK(find(build_content(s, e)) == nullptr);   // not shown: no row
    e.portable.shown = true;
    const Content c = build_content(s, e);
    const Row* r = find(c);
    CHECK(r && r->kind == RowKind::kToggle && r->value == 0 && !r->disabled && r->label == "PORTABLE MODE");
    bool on_game_tab = false;
    for (const Tab& t : c.tabs)
        if (t.label == "GAME")
            for (const Row& row : t.rows) on_game_tab = on_game_tab || row.id == kRowPortable;
    CHECK(on_game_tab);
    e.portable.request = 1;   // asked of the launcher: shown on
    const Content asked = build_content(s, e);   // (tsan1: the row read through a pointer: its content kept alive)
    r = find(asked);
    CHECK(r && r->value == 1 && r->description.find("at its next start") != std::string::npos);
    e.portable.on = true;
    e.portable.request = 0;
    const Content on = build_content(s, e);
    r = find(on);
    CHECK(r && r->value == 0);
    e.launcher = true;   // the launcher's settings: its LAUNCHER tab has the row instead
    CHECK(find(build_content(s, e)) == nullptr);
    Env::Portable p;
    p.on = true;
    p.request = 0;
    const Row l = portable_row(p, true);
    CHECK(l.value == 1 && l.description.find("moves your data now") != std::string::npos);
    p.disabled = "The game is running: close it first.";
    CHECK(portable_row(p, true).disabled);
    CHECK(!apply_edit(s, Edit{kRowPortable, 1, 0, false}));
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"})   // the game's notices (save bubble segments)
        for (const char* w : {"THE LAUNCHER IS MOVING YOUR DATA", "QUIT AND START AGAIN WHEN IT IS DONE",
                              "THE PORTABLE DATA FOLDER CAN'T BE WRITTEN", "SAVES AND SETTINGS WON'T BE KEPT",
                              "Your data folder cannot be written (a write-protected drive?): settings and saves will not be kept."})
            CHECK(translate_text(w, code) != w);
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"})
        for (const char* why : {"The install folder cannot be written by you: move the game to a folder of your own to use portable mode.",
                                "The game is running: close it first.",
                                "A data folder was given when the launcher was started (--pref), so this does not apply.",
                                "B3PORT_USER_DIR is set to a data folder of your choice, so this does not apply.",
                                "The launcher's own folder is not known."})
            for (const bool launcher : {false, true}) {
                Env::Portable q;
                q.disabled = why;
                Content one;
                one.tabs.push_back(Tab{"GAME", {portable_row(q, launcher)}});
                const std::vector<std::string> missing = untranslated(one, code);
                for (const std::string& m : missing) std::printf("  %s lacks: %s\n", code, m.c_str());
                CHECK(missing.empty());
            }
}

// portable mode (1.3.0): HD pack and music folders inside the program's folder are written as "<install>/..." and read
// back against it (a USB stick on another drive letter); a folder outside stays absolute
TEST(folders_inside_the_install_kept_relative) {
    namespace fs = std::filesystem;
    const fs::path install = b3io::exe_dir();
    CHECK(!install.empty());
    if (install.empty()) return;
    Settings s;
    s.hd_pack_dir = b3io::u8string(install / "packs" / "SLUS-21050");
    s.music_folder = "/music/mine";
    const fs::path file = fs::path("build") / "test_settings.install_relative.ini";
    CHECK(save_file(file.string(), s));
    std::ifstream f(file);
    std::stringstream text;
    text << f.rdbuf();
    CHECK(text.str().find("hd_pack_dir = <install>/packs/SLUS-21050") != std::string::npos);
    CHECK(text.str().find("music_folder = /music/mine") != std::string::npos);
    Settings back;
    CHECK(load_file(file.string(), back));
    CHECK(back.hd_pack_dir == s.hd_pack_dir && back.music_folder == "/music/mine");
    Settings other = from_ini(text.str());   // the same file beside the program on another drive
    paths_from_install(other, "/run/media/other/B3");
    CHECK(fs::path(other.hd_pack_dir) == fs::path("/run/media/other/B3/packs/SLUS-21050") && other.music_folder == "/music/mine");
    Settings in = s;
    paths_to_install(in, install);
    CHECK(in.hd_pack_dir == "<install>/packs/SLUS-21050" && in.music_folder == "/music/mine");
    std::error_code ec;
    fs::remove(file, ec);
}

TEST(row_ids_unique_full_pages) {
    Env e = env_hd(true);
    e.hd_pack_loaded = true;
    e.music = true;
    e.language_import = true;
    e.languages = {{"FR", "Francais"}};
    e.profile = 1;
    e.profile_used = {true, false, false, false, false};
    e.save_status = "EXPORTED";
    e.controls.on = true;
    e.controls.actions = {{"CROSS", "A", ""}, {"CIRCLE", "B", ""}, {"PHOTO: MOTION BLUR", "J", "", kActionCtlPhotoFirst},
                           {"TIME OF DAY PER RACE", "T", "", kActionCtlRaceTime}};   // photoblur's block (todrace: 413)
    e.controls.status = "PLAYER 1 CROSS: A";
    e.controls.gyro = true;
    e.controls.gyro_recentre_labels = {"NONE", "L3"};
    Row msec, mrow;
    msec.id = kSectionModBase;
    msec.kind = RowKind::kSection;
    msec.label = "A MOD";
    mrow.id = kModRowBase;
    mrow.kind = RowKind::kToggle;
    mrow.label = "A MOD ROW";
    e.mod_rows = {msec, mrow};
    Tab dev{"DEVELOPER", {}};
    Row tune;
    tune.id = kRowTuneFirst;
    tune.label = "A VALUE";
    dev.rows.push_back(tune);
    e.extra_tabs = {dev};
    Settings s;
    s.hd_pack_dir = "/hd";
    s.music_folder = "/music";
    s.car_paint = 1;
    s.p2_car_paint = 1;
    s.time_of_day = 1;
    for (std::size_t device : {0u, 1u})
        for (std::size_t player : {0u, 1u, 2u}) {
            e.controls.device = device;
            e.controls.player = player;
            const std::vector<std::uint32_t> dup = duplicate_ids(build_content(s, e));
            for (std::uint32_t id : dup) std::printf("  duplicate id %u (0x%X)\n", id, id);
            CHECK(dup.empty());
        }
    Env l;   // the launcher's
    l.launcher = true;
    l.hd_pack = true;
    l.language_import = true;
    {
        const std::vector<std::uint32_t> dup = duplicate_ids(build_content(s, l));
        for (std::uint32_t id : dup) std::printf("  launcher: duplicate id %u (0x%X)\n", id, id);
        CHECK(dup.empty());
    }
    // and the check finds one
    Content twice = build_content(s, l);
    twice.tabs[0].rows.push_back(twice.tabs[1].rows[0]);
    CHECK(duplicate_ids(twice).size() == 1);
}

// The tabs and their sections, in order (the game's page with a card; the launcher's: link rows in place of the
// controls, the music folder and the HD pack)
TEST(settingsui_tabs_and_sections) {
    Env e = env_hd(true);
    e.music = true;
    e.profile = 1;
    e.profile_used = {true, false, false, false, false};
    e.controls.on = true;
    e.controls.device = 1;
    e.controls.gyro = true;
    e.controls.actions = {{"CROSS", "A", ""}};
    const Content c = build_content(Settings{}, e);
    std::vector<std::string> tabs;
    for (const Tab& t : c.tabs) tabs.push_back(t.label);
    CHECK((tabs == std::vector<std::string>{"DISPLAY", "GRAPHICS", "EFFECTS", "CAR", "CONTROLS", "AUDIO", "GAME", "EXTRAS", "SAVES", "MODS"}));
    const auto sections = [](const Tab& t) {
        std::vector<std::string> o;
        for (const Row& r : t.rows)
            if (r.kind == RowKind::kSection) o.push_back(r.label);
        return o;
    };
    CHECK((sections(c.tabs[0]) == std::vector<std::string>{"WINDOW", "HDR", "LAYOUT", "RACE HUD", "CAMERA", "SMOOTHNESS"}));   // hudmods: RACE HUD; hdr
    CHECK((sections(c.tabs[1]) == std::vector<std::string>{"IMAGE", "TEXTURES", "WORLD", "LIGHTING"}));
    CHECK(c.tabs[1].rows[0].label == "QUALITY PRESET");   // the first row of the tab it changes
    CHECK((sections(c.tabs[2]) == std::vector<std::string>{"POST", "LIGHTING", "CRASHES"}));
    CHECK((sections(c.tabs[3]) == std::vector<std::string>{"CAR PAINT", "PLAYER 2 CAR PAINT", "RIVALS", "CAR LOOK", "GARAGE"}));
    CHECK((sections(c.tabs[4]) == std::vector<std::string>{"FEEDBACK", "DRIVING", "BINDINGS", "GYRO"}));
    CHECK((sections(c.tabs[5]) == std::vector<std::string>{"OUTPUT", "RACE SOUNDS", "DJ", "MUSIC"}));   // audioq: OUTPUT; hudmods: RACE SOUNDS; issues #42 / #20: DJ
    CHECK(c.tabs[5].rows[0].label == "VOLUMES AND DJ" && c.tabs[5].rows[0].disabled);
    CHECK((sections(c.tabs[6]) == std::vector<std::string>{"INTERFACE", "LANGUAGE AND UNITS", "MODES", "ACCESSIBILITY", "STARTING AND LOADING"}));
    CHECK((sections(c.tabs[7]) == std::vector<std::string>{"PROGRESS", "SINGLE EVENT", "SELECT OPTIONS", "SELECT CAR", "WORLD TOUR", "GAMEPLAY", "PARTY MODES", "NIGHT AND RAIN", "REPLAYS"}));   // extras
    CHECK((sections(c.tabs[9]) == std::vector<std::string>{"DEVELOPER"}));
    // each tab's first row is selectable, or a section heading followed by one
    for (const Tab& t : c.tabs) CHECK(!t.rows.empty() && (t.rows[0].kind != RowKind::kSection || t.rows.size() > 1));
    // the launcher's: no SAVES (its own page), the controls / music / HD pack rows open its pages
    Env l;
    l.launcher = true;
    const Content lc = build_content(Settings{}, l);
    tabs.clear();
    for (const Tab& t : lc.tabs) tabs.push_back(t.label);
    CHECK((tabs == std::vector<std::string>{"DISPLAY", "GRAPHICS", "EFFECTS", "CAR", "CONTROLS", "AUDIO", "GAME", "EXTRAS", "MODS"}));
    int links = 0;
    for (const Tab& t : lc.tabs)
        for (const Row& r : t.rows) {
            if (r.id == kActionOpenControllers) links += t.label == "CONTROLS" && !r.disabled ? 1 : 100;
            if (r.id == kActionOpenMusic) links += t.label == "AUDIO" && !r.disabled ? 1 : 100;
            if (r.id == kActionOpenHdPage) links += t.label == "GRAPHICS" && !r.disabled ? 1 : 100;
            CHECK(r.id != kActionChooseHdPack && r.id != kActionChooseMusic && r.id != kRowCtlPlayer);
            Settings x;
            if (r.kind == RowKind::kAction) CHECK(!apply_edit(x, Edit{r.id, 0, 0, true}));
        }
    CHECK(links == 3);
    // every word of both pages in every language (the new tabs, sections, rows and the prompt bar's words)
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"})
        for (const Content* x : {&c, &lc}) {
            Content y = *x;
            y.prompt_device = Content::PromptDevice::kMouse;
            for (const std::string& m : untranslated(y, code))
                if (m.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") != std::string::npos && m != "A" && m != "MODS" &&
                    m != "Francais") {
                    std::printf("  %s lacks: %s\n", code, m.c_str());
                    CHECK(false);
                }
        }
}

// COLOUR / P2 COLOUR: the ready colours (each on the sliders' steps); Custom listed only while the colour is none of
// them; a choice sets the three values and turns the custom paint on
TEST(paint_preset_rows) {
    Settings s;   // the default paint (195, 30, 30) is no preset
    const Content c = build_content(s, env_hd(true));
    const Tab* car = holding(c, "COLOUR");
    CHECK(car && car->label == "CAR");
    if (!car) return;
    const std::size_t at = row_at(*car, "COLOUR");
    const Row& p = car->rows[at];
    CHECK(p.id == 292 && car->rows[at - 1].label == "CAR PAINT" && car->rows[at + 1].label == "PAINT RED");
    CHECK(p.values.size() == 11 && p.values.back() == "Custom" && p.value == 10 && !p.disabled && p.swatch == 0xC31E1E);
    Settings x = s;
    CHECK(apply_edit(x, Edit{292, 4, 0, false}) && x.car_paint == 1 && x.paint_red == 30 && x.paint_green == 90 && x.paint_blue == 225);
    const Content c2 = build_content(x, env_hd(true));
    const Tab* car2 = holding(c2, "COLOUR");
    const Row& p2 = car2->rows[row_at(*car2, "COLOUR")];
    CHECK(p2.values.size() == 10 && p2.value == 4 && p2.values[4] == "Blue");   // a preset: no Custom value
    CHECK(car2->rows[row_at(*car2, "PAINT BLUE")].level_text == "225" && !car2->rows[row_at(*car2, "PAINT BLUE")].disabled);
    CHECK(apply_edit(x, Edit{292, 10, 0, false}) && x.paint_blue == 225);   // Custom (out of the presets): as it is
    // player 2's
    Settings y;
    CHECK(apply_edit(y, Edit{293, 9, 0, false}) && y.p2_car_paint == 1 && y.p2_paint_red == 15 && y.car_paint == 0);
    // the values survive the ini (they are the RGB keys: no new key)
    CHECK(from_ini(to_ini(y)) == y && to_ini(y).find("preset = ") == std::string::npos);
}

// FRAME RATE LIMIT shows an ini value the page does not offer as itself (90 written by hand was shown as Unlimited)
TEST(frame_cap_value_of_its_own) {
    Settings s;
    s.frame_cap = 90;
    const Content c = build_content(s, env_hd(true));
    const Tab* d = holding(c, "FRAME RATE LIMIT");
    CHECK(d && d->label == "DISPLAY");
    if (!d) return;
    const Row& r = d->rows[row_at(*d, "FRAME RATE LIMIT")];
    CHECK(r.values.size() == 9 && r.values[r.value] == "90" && r.values[0] == "Auto" && r.values[1] == "Unlimited" && r.values[3] == "60" &&
          r.values[5] == "120");   // (slowcpu: Auto first)
    Settings x = s;
    CHECK(apply_edit(x, Edit{r.id, r.value, 0, false}) && x.frame_cap == 90);   // the same value: unchanged
    CHECK(apply_edit(x, Edit{r.id, r.value + 1, 0, false}) && x.frame_cap == 120);
    Settings y;   // the page's own values: as before
    const Content cy = build_content(y, env_hd(true));
    const Tab* dy = holding(cy, "FRAME RATE LIMIT");
    CHECK(dy->rows[row_at(*dy, "FRAME RATE LIMIT")].values.size() == 8);
}

// Left / right on an action row (a binding: remove / add) act once per press, never on the hold repeat
TEST(menu_action_rows_take_one_press_each) {
    Content c;
    Tab t{"T", {}};
    Row a;
    a.id = kActionCtlFirst;
    a.kind = RowKind::kAction;
    a.label = "CROSS";
    a.values = {"A"};
    t.rows.push_back(a);
    Row ch;
    ch.id = 7;
    ch.kind = RowKind::kChoice;
    ch.label = "CHOICE";
    ch.values = {"0", "1", "2", "3", "4", "5"};
    t.rows.push_back(ch);
    c.tabs.push_back(t);
    Menu m;
    m.open();
    m.update(c, Input{});
    Input left;
    left.left = true;
    left.seconds = 0.1f;
    int removes = 0;
    for (int k = 0; k < 40; ++k)   // four seconds held
        for (const Edit& e : m.update(c, left).edits) removes += e.id == kActionCtlFirst && e.direction == -1;
    CHECK(removes == 1);
    m.update(c, Input{});
    for (const Edit& e : m.update(c, left).edits) removes += e.id == kActionCtlFirst && e.direction == -1;
    CHECK(removes == 2);   // a new press: one more
    // a value row still repeats
    Input down;
    down.down = true;
    m.update(c, Input{});
    m.update(c, down);
    m.update(c, Input{});
    Input right;
    right.right = true;
    right.seconds = 0.1f;
    int steps = 0;
    for (int k = 0; k < 10; ++k) steps += int(m.update(c, right).edits.size());
    CHECK(steps >= 4);
}

// After a rebind took an input, that input (still held) does not act on the page until it is let go
TEST(menu_hold_until_released) {
    const Content c = build_content(Settings{}, env_hd(true));
    Menu m;
    m.open(1);
    m.update(c, Input{});
    Input held;
    held.confirm = true;
    held.right = true;
    held.down = true;
    m.hold_until_released();
    const std::size_t focus = m.focus();
    for (int k = 0; k < 30; ++k) CHECK(m.update(c, held).edits.empty());
    CHECK(m.focus() == focus);
    m.update(c, Input{});
    Input right;
    right.right = true;
    CHECK(m.update(c, right).edits.size() == 1);   // released, then pressed: acts
}

// A tab coming or going (SAVES, DEVELOPER) starts the per-tab memory again and keeps the page on the tab it showed
TEST(menu_tab_memory_follows_the_tab_list) {
    Env e = env_hd(true);
    Content a = build_content(Settings{}, e);
    Menu m;
    m.open(6);   // GAME
    m.update(a, Input{});
    CHECK(a.tabs[m.tab()].label == "GAME");
    e.profile = 1;
    e.profile_used = {true, false, false, false, false};
    Tab dev{"DEVELOPER", {}};
    Row r;
    r.id = kRowTuneFirst;
    r.label = "X";
    dev.rows.push_back(r);
    e.extra_tabs = {dev};
    const Content b = build_content(Settings{}, e);
    m.update(b, Input{});
    CHECK(b.tabs[m.tab()].label == "GAME");
    Input next;
    next.next_tab = true;
    m.update(b, next);
    CHECK(b.tabs[m.tab()].label == "EXTRAS");   // extras: after GAME
    m.update(b, Input{});   // (released, then pressed again)
    m.update(b, next);
    CHECK(b.tabs[m.tab()].label == "SAVES");
}

// The prompt bar: glyphs for the controller or keyboard (the binding rows' own words), words for the mouse
TEST(menu_prompt_bar) {
    Env e = env_hd(true);
    e.controls.on = true;
    e.controls.actions = {{"CROSS", "A", ""}};
    Content c = build_content(Settings{}, e);
    Menu m;
    m.open(4);   // CONTROLS
    m.update(c, Input{});
    const auto images = [&](const std::vector<Item>& items) {
        std::vector<std::string> o;
        for (const Item& i : items)
            if (i.kind == ItemKind::kImage && i.text.rfind(kGlyphPrefix, 0) == 0) o.push_back(i.text.substr(std::strlen(kGlyphPrefix)));
        return o;
    };
    std::vector<Item> items = m.items("", "", nullptr);
    std::vector<std::string> g = images(items);
    // RUMBLE (a choice) focused: move, change, the sections (four on this tab), close
    CHECK((g == std::vector<std::string>{"dpad-ud", "dpad-lr", "section-up", "section-down", "triangle"}));
    // promptstyle (2026-12-16): the words as the game's prompt bar writes them (sentence case)
    CHECK(text_item(items, "Change") && text_item(items, "Section") && text_item(items, "Close and save"));
    // a binding row: rebind, add, remove, default
    Input down;
    down.down = true;
    for (int k = 0; k < 40 && c.tabs[4].rows[m.focus()].id != kActionCtlFirst; ++k) {
        m.update(c, down);
        m.update(c, Input{});
    }
    CHECK(c.tabs[4].rows[m.focus()].id == kActionCtlFirst);
    g = images(m.items("", "", nullptr));
    CHECK((g == std::vector<std::string>{"dpad-ud", "cross", "dpad-r", "dpad-l", "square", "triangle"}));
    // the mouse: the mouse drawn, the button that acts lit (promptstyle: no CLICK / RIGHT CLICK words)
    c.prompt_device = Content::PromptDevice::kMouse;
    m.update(c, Input{});
    items = m.items("", "", nullptr);
    CHECK((images(items) == std::vector<std::string>{"mouse-l", "mouse-wheel", "mouse-r"}));
    CHECK(text_item(items, "Choose") && text_item(items, "Scroll") && text_item(items, "Close") && !text_item(items, "CLICK"));
    // German: the words translated, still inside the bar (75 % at the least, or a prompt left out)
    Content de = build_content(Settings{}, e);
    translate(de, "GE");
    m.update(de, Input{});
    items = m.items("", "", nullptr);
    CHECK(text_item(items, "Schliessen und speichern") != nullptr);
    {   // (sentence case keeps an accented capital's letter: French MOVE "DÉPLACER")
        Content fr = build_content(Settings{}, e);
        translate(fr, "FR");
        Menu fm;
        fm.open(4);
        fm.update(fr, Input{});
        CHECK(text_item(fm.items("", "", nullptr), "D\xC3\xA9placer") != nullptr);
    }
    for (const Item& i : items)
        if (i.y >= 400 && i.y < 430 && (i.kind == ItemKind::kText || i.kind == ItemKind::kImage)) CHECK(i.x >= 32 && i.x + i.w <= 608.5f);
    // every language: when the bar is too narrow the least needed prompts go first (the section jump before CHANGE); a
    // binding row keeps REMOVE and DEFAULT, and CLOSE stays
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"}) {
        Content t = build_content(Settings{}, e);
        translate(t, code);
        Menu tm;
        tm.open(4);
        tm.update(t, Input{});
        g = images(tm.items("", "", nullptr));
        const auto has = [&](const char* n) { return std::find(g.begin(), g.end(), n) != g.end(); };
        CHECK(has("triangle") && (has("section-up") ? has("dpad-lr") && has("dpad-ud") : true));
        for (int k = 0; k < 40 && t.tabs[4].rows[tm.focus()].id != kActionCtlFirst; ++k) {
            tm.update(t, down);
            tm.update(t, Input{});
        }
        g = images(tm.items("", "", nullptr));
        if (!(has("dpad-l") && has("square") && has("triangle"))) std::printf("  %s: the binding row's bar lost REMOVE or DEFAULT\n", code);
        CHECK(has("dpad-l") && has("square") && has("triangle"));
        for (const Item& i : tm.items("", "", nullptr))
            if (i.y >= 400 && i.y < 430 && (i.kind == ItemKind::kText || i.kind == ItemKind::kImage)) CHECK(i.x >= 32 && i.x + i.w <= 608.5f);
    }
}

// settingsui: each tab as wide as its label (the measure's) needs: wider labels get wider tabs, the bar is filled, the
// pointer hits the tab drawn there, and the labels keep their full size while they fit
TEST(menu_tabs_sized_to_their_labels) {
    Env e = env_hd(true);
    e.music = true;
    e.profile = 1;
    Content c = build_content(Settings{}, e);
    translate(c, "GE");
    Menu m;
    m.open(0);
    m.update(c, Input{});
    const Measure measure = [](std::string_view s, float h, std::uint8_t) { return float(s.size()) * h * 0.45f; };
    std::vector<const Item*> labels;
    const std::vector<Item> items = m.items("", "", measure);
    for (const Item& i : items)
        if (i.kind == ItemKind::kText && i.y < 80 && i.y > 50)
            for (const Tab& t : c.tabs)
                if (i.text == t.label) labels.push_back(&i);
    CHECK(labels.size() == c.tabs.size());
    if (labels.size() != c.tabs.size()) return;
    float left = 1e9f, right = 0;
    for (std::size_t k = 0; k < labels.size(); ++k) {
        left = std::min(left, labels[k]->x);
        right = std::max(right, labels[k]->x + labels[k]->w);
        if (k) CHECK(labels[k]->x > labels[k - 1]->x);
        CHECK(labels[k]->h >= (24.0f - 9.0f) * 0.75f - 0.01f);   // no label below the shrink floor
    }
    CHECK(left < 100 && right > 540);   // the bar filled (between the L1 / R1 prompts)
    // the longest label's tab is the widest
    std::size_t longest = 0, widest = 0;
    for (std::size_t k = 0; k < labels.size(); ++k) {
        if (c.tabs[k].label.size() > c.tabs[longest].label.size()) longest = k;
        if (labels[k]->w > labels[widest]->w) widest = k;
    }
    CHECK(longest == widest);
    // a click in the middle of the last tab's label picks it
    Input click;
    click.pointer = std::array<float, 2>{labels.back()->x + labels.back()->w * 0.5f, labels.back()->y + labels.back()->h * 0.5f};
    click.pointer_moved = true;
    click.click = true;
    m.update(c, click);
    CHECK(m.tab() == c.tabs.size() - 1);
}

// settingsui: the player's own names are not translated: the HD pack's and the music folder's names on the page
TEST(folder_names_not_translated) {
    Env e = env_hd(true);
    e.music = true;
    Settings s;
    s.hd_pack_dir = "/packs/Paint Pack";   // "Paint {}" is a table pattern
    s.music_folder = "/music/gold";        // "gold" a table word
    Content c = build_content(s, e);
    translate(c, "GE");
    bool hd = false, music = false;
    for (const Tab& t : c.tabs)
        for (const Row& r : t.rows) {
            if (r.id == kActionChooseHdPack) hd = r.values.size() == 1 && r.values[0] == "Paint Pack";
            if (r.id == kActionChooseMusic) music = r.values.size() == 1 && r.values[0] == "gold";
        }
    CHECK(hd && music);
    CHECK(translate_text("gold", "GE") == "Gold" && translate_text("Paint Pack", "GE") != "Paint Pack");   // (what they would have read)
}

// The launcher and the game both write pc_settings.ini: each writes only the keys it changed
TEST(ini_merge_keeps_the_other_programs_changes) {
    Settings base;
    Settings mine = base, disk = base;
    mine.vsync = !base.vsync;          // this program's change
    mine.music_folder = "/mine";
    disk.fov = 100;                    // the other program's
    disk.language = "GE";
    disk.vsync = base.vsync;           // (it did not touch vsync)
    const Settings m = merge_changes(base, mine, disk);
    CHECK(m.vsync == mine.vsync && m.music_folder == "/mine" && m.fov == 100 && m.language == "GE");
    // both changed one key: this program's wins (it writes last)
    disk.vsync = mine.vsync;
    mine.fov = 110;
    CHECK(merge_changes(base, mine, disk).fov == 110);
    CHECK(merge_changes(base, base, disk) == disk);   // nothing changed here: the file as it is
}

// merge_changes covers every field: Settings has as many fields as the ini has keys (a field the ini does not hold
// needs adding to both), and each key, changed by the other program only, is taken from the file, and changed here
// only, kept. A new field outside the key table and not handled in merge_changes fails here.
namespace {
struct AnyField { template <class U> constexpr operator U() const; };   // (unevaluated only)
template <class T, class... A> constexpr std::size_t field_count() {
    if constexpr (requires { T{A{}..., AnyField{}}; }) return field_count<T, A..., AnyField>();
    else return sizeof...(A);
}
}  // namespace

TEST(ini_merge_covers_every_field) {
    const Settings base;
    std::vector<std::string> keys;
    {
        const std::string ini = to_ini(base);
        std::size_t at = 0;
        while (at < ini.size()) {
            std::size_t nl = ini.find('\n', at);
            if (nl == std::string::npos) nl = ini.size();
            const std::string line = ini.substr(at, nl - at);
            at = nl + 1;
            const std::size_t eq = line.find(" = ");
            if (line.empty() || line[0] == '#' || eq == std::string::npos || line.compare(0, eq, "version") == 0) continue;
            keys.push_back(line.substr(0, eq));
        }
    }
    constexpr std::size_t fields = field_count<Settings>();
    if (fields != keys.size()) std::printf("  Settings has %zu fields, the ini %zu keys\n", fields, keys.size());
    CHECK(fields == keys.size());
    const char* const tries[] = {"true", "false", "0", "1", "2", "3", "4", "5", "8", "-1", "50", "60", "90", "100", "110", "120",
                                 "125", "150", "200", "nearest", "bilinear", "trilinear", "anisotropic", "/elsewhere", "GE"};
    for (const std::string& k : keys) {
        Settings disk = base;
        for (const char* v : tries) {
            disk = from_ini(k + " = " + v + "\n");
            if (!(disk == base)) break;
        }
        if (disk == base) { std::printf("  %s: no value tried changes it\n", k.c_str()); CHECK(false); continue; }
        const bool taken = merge_changes(base, base, disk) == disk;   // the other program's change
        const bool kept = merge_changes(base, disk, base) == disk;    // this program's
        if (!taken || !kept) std::printf("  %s: merge_changes %s\n", k.c_str(), taken ? "drops this program's change" : "ignores the file's change");
        CHECK(taken && kept);
    }
}

// paintsel: the car paint panel on SELECT CAR -- the CAR tab's paint rows of one player (its ids, values and edits), the
// ready colours as chips, player 2's labelled as player 1's under its own title; driven by the menu model as the page
TEST(paint_panel_rows_and_edits) {
    // paint2: LAYER, COLOUR (Game, ready, Custom), COLOUR PICKER, the layer's RGB, FINISH, DECALS, FACTORY COLOURS
    Settings s;
    const Content c = paint_panel_content(s, 0);
    CHECK(c.title == "CAR PAINT" && c.tabs.size() == 1);
    if (c.tabs.size() != 1) return;
    const std::vector<Row>& r = c.tabs[0].rows;
    const std::vector<std::uint32_t> want = {594, 560, 595, 570, 571, 572, 285, 284, 596};
    CHECK(r.size() == want.size());
    for (std::size_t k = 0; k < r.size() && k < want.size(); ++k) CHECK(r[k].id == want[k]);
    if (r.size() != want.size()) return;
    CHECK(r[0].label == "LAYER" && r[0].values.size() == 4 && r[0].value == 0 && r[1].label == "COLOUR" && r[2].label == "COLOUR PICKER" &&
          r[3].label == "PAINT RED" && r[6].label == "FINISH" && r[7].label == "DECALS" && r[8].label == "FACTORY COLOURS");
    // COLOUR: Game first (no colour: chip -2), the ten ready colours, Custom (the default red is none of them)
    CHECK(r[1].values.size() == 12 && r[1].values[0] == "Game" && r[1].value == 0 && r[1].chips.size() == 12 && r[1].chips[0] == -2 &&
          r[1].chips[1] == 0xE11E1E && r[1].chips[11] == 0xC31E1E && r[1].swatch == -1);
    CHECK(r[3].disabled && r[2].kind == RowKind::kAction && !r[2].disabled && r[2].values[0] == "#C31E1E" && r[8].kind == RowKind::kAction);
    // another layer's rows: their own ids; player 2's: ids of their own, labels as player 1's
    const Content w = paint_panel_content(s, 0, kLayerWheels);
    CHECK(w.tabs[0].rows[0].value == 2 && w.tabs[0].rows[1].id == 562 && w.tabs[0].rows[3].id == 576 && w.tabs[0].rows[2].values[0] == "#A5A5B4");
    const Content c2 = paint_panel_content(s, 1, kLayerFlame);
    CHECK(c2.title == "PLAYER 2 CAR PAINT" && c2.tabs[0].rows[1].id == 567 && c2.tabs[0].rows[5].id == 593 && c2.tabs[0].rows[7].id == 291 &&
          c2.tabs[0].rows[7].label == "DECALS" && c2.tabs[0].rows[8].id == 597);
    // the layer edits (any player, any layer) and FACTORY COLOURS
    Settings x;
    CHECK(apply_edit(x, Edit{561, 5, 0, false}) && x.decal_paint == 1 && x.decal_red == 30 && x.decal_green == 90 && x.decal_blue == 225);
    CHECK(apply_edit(x, Edit{570 + 3 * 2 + 1, 3, 0, false}) && x.wheel_green == 45 && x.wheel_paint == 0);
    CHECK(apply_edit(x, Edit{562, 12 - 1, 0, false}) && x.wheel_paint == 1);   // Custom: the colour as it is
    CHECK(apply_edit(x, Edit{567, 1, 0, false}) && x.p2_flame_paint == 1 && x.p2_flame_red == 225 && x.flame_paint == 0);
    CHECK(apply_edit(x, Edit{560, 10, 0, false}) && x.car_paint == 1 && x.paint_red == 15);
    CHECK(apply_edit(x, Edit{560, 0, 0, false}) && x.car_paint == 0 && x.paint_red == 15);   // Game: the colour kept for later
    x.car_decals = false;
    CHECK(apply_edit(x, Edit{596, 0, 0, true}) && x.decal_paint == 0 && x.wheel_paint == 0 && x.car_decals && x.p2_flame_paint == 1);
    CHECK(apply_edit(x, Edit{597, 0, 0, true}) && x.p2_flame_paint == 0);
    CHECK(from_ini(to_ini(x)) == x);
    Settings y;
    y.wheel_paint = 1;
    y.p2_decal_blue = 7;
    CHECK(from_ini(to_ini(y)) == y && to_ini(y).find("wheel_paint = 1") != std::string::npos);
    // the menu model drives it (LAYER is the host's: the panel keeps the layer)
    Menu m;
    m.open(0);
    Settings z;
    int layer = 0;
    const auto poll = [&](Input in) {
        in.seconds = 1.0f / 60.0f;
        const Frame f = m.update(paint_panel_content(z, 0, layer), in);
        for (const Edit& e : f.edits) {
            if (e.id == kRowPaintLayer) layer = int(e.value);
            else CHECK(apply_edit(z, e));
        }
        m.update(paint_panel_content(z, 0, layer), Input{});   // released
        return f;
    };
    Input right, left, down, up, back;
    right.right = true;
    left.left = true;
    down.down = true;
    up.up = true;
    back.back = true;
    m.update(c, Input{});
    poll(down);                                                         // COLOUR
    CHECK(poll(right).edits.size() == 1 && z.car_paint == 1 && z.paint_red == 225);   // Red
    poll(down);
    poll(down);                                                         // PAINT RED
    CHECK(poll(left).edits.size() == 1 && z.paint_red == 210);
    poll(up);
    poll(up);                                                           // COLOUR: Custom (210, 30, 30)
    CHECK(poll(left).edits.size() == 1 && z.paint_red == 15 && z.paint_green == 15);   // Black
    poll(up);                                                           // LAYER
    poll(right);
    poll(right);
    CHECK(layer == kLayerWheels);
    poll(down);
    CHECK(poll(right).edits.size() == 1 && z.wheel_paint == 1 && z.wheel_red == 225 && z.car_paint == 1);   // the wheels Red
    CHECK(poll(back).close);
    // drawn as a panel: no backdrop, every item in the box at the left (the slant of a bar's top edge aside)
    m.open(0);
    for (int k = 0; k < 30; ++k) {   // past the opening fade
        Input idle;
        idle.seconds = 1.0f / 60.0f;
        m.update(c, idle);
    }
    const auto in_box = [](const std::vector<Item>& items, bool& title, bool& glyph_tri, bool& chips) {
        for (const Item& i : items) {
            if (i.kind == ItemKind::kFontDirectory) continue;
            CHECK(i.x >= Menu::kPanelX0 - 4 && i.x + i.w <= Menu::kPanelX1 + 4 && i.y >= Menu::kPanelY0 - 1 && i.y + i.h <= 404);
            title = title || (i.kind == ItemKind::kText && i.text == "CAR PAINT");
            glyph_tri = glyph_tri || (i.kind == ItemKind::kImage && i.text == std::string(kGlyphPrefix) + "triangle");
            chips = chips || (i.kind == ItemKind::kRect && i.colour == 0xFF1E1EE1u);   // Red's chip (RGBA, red in the low byte)
        }
    };
    bool title = false, glyphs = false, chips = false;
    in_box(m.panel_items("", "", nullptr), title, glyphs, chips);
    CHECK(title && glyphs && chips);
    // the picker drawn in the description's place, its prompts (L1 HUE ... TRIANGLE CANCEL), still inside the box
    Content cp = paint_panel_content(s, 0, kLayerBody, Content::Picker{true, 120.0f, 0.5f, 0.75f, true});
    m.update(cp, Input{});
    const std::vector<Item> pitems = m.panel_items("", "", nullptr);
    title = glyphs = chips = false;
    in_box(pitems, title, glyphs, chips);
    std::size_t cells = 0;
    bool hue_prompt = false;
    for (const Item& i : pitems) {
        cells += i.kind == ItemKind::kRect && i.w <= 8.0f && i.h <= 6.0f ? 1 : 0;
        hue_prompt = hue_prompt || (i.kind == ItemKind::kImage && i.text == std::string(kGlyphPrefix) + "l1");
    }
    CHECK(glyphs && hue_prompt && cells >= 24 * 12);
    // every word of both panels in the six languages (the hex colour is data)
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"})
        for (int p = 0; p < 2; ++p)
            for (int l = 0; l < kPaintLayers; ++l) {
                Settings v;
                v.car_paint = v.p2_car_paint = 1;
                for (const std::string& miss : untranslated(paint_panel_content(v, p, l), code)) {
                    if (miss.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") == std::string::npos || miss[0] == '#') continue;
                    std::printf("  %s lacks: %s\n", code, miss.c_str());
                    CHECK(false);
                }
            }
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW"})
        for (const char* wd : {"HUE", "SHADE", "CANCEL", "Paint", "CAR PAINT PANEL"})   // (OK, FINE: the same word in some)
            if (translate_text(wd, code) == wd) {
                std::printf("  %s lacks: %s\n", code, wd);
                CHECK(false);
            }
}

TEST(paint_colour_picker) {
    // paint2: HSV both ways, and the picker's model: held directions move saturation / brightness, L1 / R1 the hue, FINE
    // a quarter of the speed, a pointer held on the square or the bar, CROSS keeps, BACK puts the colour before back
    for (const std::array<int, 3>& c : std::vector<std::array<int, 3>>{{255, 0, 0}, {30, 90, 225}, {240, 90, 165}, {15, 15, 15}, {0, 0, 0},
                                                                       {255, 255, 255}, {123, 45, 67}}) {
        float h, s, v;
        rgb_to_hsv(c.data(), h, s, v);
        int o[3];
        hsv_to_rgb(h, s, v, o);
        for (int k = 0; k < 3; ++k) CHECK(std::abs(o[k] - c[std::size_t(k)]) <= 1);
    }
    ColourPicker p;
    const int red[3] = {255, 0, 0};
    p.open(red);
    CHECK(p.on() && p.view().h == 0.0f && p.view().s == 1.0f && p.view().v == 1.0f);
    PickerInput in;
    in.accept = true;   // the press that opened it, still held: not taken
    CHECK(p.step(in) == ColourPicker::Result::kNone && p.on());
    in = PickerInput{};
    in.down = true;
    for (int k = 0; k < 30; ++k) p.step(in);   // half a second down: brightness 1 -> 0.6
    CHECK(std::abs(p.view().v - 0.6f) < 0.02f && p.rgb()[0] > 145 && p.rgb()[0] < 160 && p.rgb()[1] == 0);
    in = PickerInput{};
    in.hue_up = true;
    for (int k = 0; k < 40; ++k) p.step(in);   // 2/3 s of R1: hue 0 -> 120 (green)
    CHECK(std::abs(p.view().h - 120.0f) < 4.0f && p.rgb()[1] > p.rgb()[0] && p.rgb()[1] > p.rgb()[2]);
    in = PickerInput{};
    in.fine = true;
    p.step(in);   // FINE on
    in.fine = false;
    in.left = true;
    for (int k = 0; k < 60; ++k) p.step(in);   // a second of left, fine: saturation 1 -> 0.8
    CHECK(p.view().fine && std::abs(p.view().s - 0.8f) < 0.02f);
    in = PickerInput{};   // the pointer held on the square's middle, then on the bar's bottom quarter (hue 270)
    const float sq[4] = {30, 310, 150, 56}, bar[4] = {188, 310, 14, 56};
    std::copy(std::begin(sq), std::end(sq), in.sq);
    std::copy(std::begin(bar), std::end(bar), in.bar);
    in.pointer = std::array<float, 2>{105.0f, 338.0f};
    in.pointer_held = true;
    CHECK(p.step(in) == ColourPicker::Result::kChanged && std::abs(p.view().s - 0.5f) < 0.01f && std::abs(p.view().v - 0.5f) < 0.01f);
    in.pointer = std::array<float, 2>{195.0f, 352.0f};
    p.step(in);
    CHECK(std::abs(p.view().h - 270.0f) < 1.0f);
    in.pointer_held = false;
    in.accept = true;
    CHECK(p.step(in) == ColourPicker::Result::kAccepted && !p.on());
    p.open(red);   // BACK: the colour before
    in = PickerInput{};
    in.up = in.left = true;
    p.step(in);
    in = PickerInput{};
    in.cancel = true;
    p.step(PickerInput{});
    CHECK(p.step(in) == ColourPicker::Result::kCancelled && p.rgb()[0] == 255 && p.rgb()[1] == 0 && p.rgb()[2] == 0);
}

// uploadbatch: the ini-only key upload_batch (on by default; off = one submit per route upload, a troubleshooting switch)
// slowcpu (issue #15): FRAME RATE LIMIT Auto (the default): unlimited, or 60 on a CPU of 4 logical processors or fewer;
// the row lists Auto first, then Unlimited; the ini keeps -1; BATTERY SAVER holds Auto to 60 as Unlimited
TEST(frame_rate_limit_auto) {
    using b3settings::effective_frame_cap;
    CHECK(Settings{}.frame_cap == b3settings::kFrameCapAuto);
    CHECK(effective_frame_cap(-1, 4) == 60 && effective_frame_cap(-1, 2) == 60 && effective_frame_cap(-1, 8) == 0 && effective_frame_cap(-1, 0) == 0);
    CHECK(effective_frame_cap(0, 4) == 0 && effective_frame_cap(144, 4) == 144 && effective_frame_cap(30, 32) == 30);
    CHECK(from_ini("frame_cap = -1\n").frame_cap == -1 && from_ini("frame_cap = 0\n").frame_cap == 0);
    // the version step (review): an older file's 0 (written because Unlimited was the default) reads as Auto; an explicit
    // limit is kept; a version-3 file's 0 is the player's Unlimited
    CHECK(from_ini("version = 1\nframe_cap = 0\n").frame_cap == -1 && from_ini("version = 2\nframe_cap = 0\n").frame_cap == -1);
    CHECK(from_ini("version = 2\nframe_cap = 144\n").frame_cap == 144 && from_ini("version = 1\nframe_cap = 60\n").frame_cap == 60);
    CHECK(from_ini("version = 3\nframe_cap = 0\n").frame_cap == 0);
    Settings un;
    un.frame_cap = 0;
    CHECK(from_ini(to_ini(un)).frame_cap == 0);   // saved now (version 3): Unlimited stays Unlimited
    CHECK(to_ini(Settings{}).find("frame_cap = -1") != std::string::npos);
    Settings b;
    b.battery_saver = true;
    CHECK(on_battery(b).frame_cap == 60);
    const Content c = build_content(Settings{}, env_hd(true));
    const Row* r = nullptr;
    for (const Tab& t : c.tabs)
        for (const Row& x : t.rows)
            if (x.label == "FRAME RATE LIMIT") r = &x;
    CHECK(r && r->values.size() >= 3 && r->values[0] == "Auto" && r->values[1] == "Unlimited" && r->value == 0);
    Settings e;
    CHECK(r && apply_edit(e, Edit{r->id, 1, 0, false}) && e.frame_cap == 0);
    CHECK(r && apply_edit(e, Edit{r->id, 0, 0, false}) && e.frame_cap == -1);
}

TEST(upload_batch_ini_key) {
    CHECK(Settings{}.upload_batch);
    CHECK(!from_ini("upload_batch = false\n").upload_batch);
    CHECK(!from_ini("upload_batch = 0\n").upload_batch);
    CHECK(from_ini("upload_batch = true\n").upload_batch);
    Settings s;
    s.upload_batch = false;
    CHECK(!from_ini(to_ini(s)).upload_batch);
    CHECK(to_ini(Settings{}).find("upload_batch = true") != std::string::npos);
}

// d3d12: GRAPHICS API (Windows: Env::graphics_api): Auto / Vulkan / D3D12 in GRAPHICS > IMAGE, the ini key graphics_api
TEST(graphics_api_row_and_key) {
    const auto find = [](const Content& c, std::uint32_t id) -> const Row* {
        for (const Tab& t : c.tabs)
            for (const Row& r : t.rows)
                if (r.id == id) return &r;
        return nullptr;
    };
    Settings s;
    CHECK(s.graphics_api == 0);
    Env off = env_hd(true);
    CHECK(!find(build_content(s, off), kRowGraphicsApi));   // not on Linux / macOS
    Env on = env_hd(true);
    on.graphics_api = true;
    const Content c = build_content(s, on);
    const Row* r = find(c, kRowGraphicsApi);
    CHECK(r && r->label == "GRAPHICS API" && r->values.size() == 3 && r->values[2] == "D3D12" && r->value == 0);
    Settings x;
    CHECK(apply_edit(x, Edit{kRowGraphicsApi, 2, 0, false}) && x.graphics_api == 2);
    CHECK(!apply_edit(x, Edit{kRowGraphicsApi, 3, 0, false}) && x.graphics_api == 2);
    CHECK(from_ini(to_ini(x)).graphics_api == 2);
    CHECK(from_ini("graphics_api = 7\n").graphics_api == 0);   // out of range: the default
}

// scenedepth: the ini-only key scene_depth (-1 the renderer's choice per backend, 0 the depth pre-pass, 1 the scene's own)
TEST(scene_depth_ini_key) {
    CHECK(Settings{}.scene_depth == -1);
    CHECK(from_ini("scene_depth = 1\n").scene_depth == 1);
    CHECK(from_ini("scene_depth = 0\n").scene_depth == 0);
    CHECK(from_ini("scene_depth = 7\n").scene_depth == -1);   // out of -1..1: ignored (the default kept)
    CHECK(from_ini("scene_depth = -5\n").scene_depth == -1);
    Settings s;
    s.scene_depth = 1;
    CHECK(from_ini(to_ini(s)).scene_depth == 1);
}

// CREATE GAME's form (1.6.1): with any choice focused nothing is laid over the button and no row runs into it; Enter on a
// choice goes to the button, a second Enter acts; the mouse finds the rows and the button where they are drawn
TEST(create_form_button_always_in_view) {
    for (int rows = 6; rows <= 9; ++rows) {
        Content c;
        c.screen = true;
        c.form = true;
        c.title = "CREATE GAME";
        Content::ScreenCard card;
        card.title = "RANDOM";
        c.cards.push_back(card);
        Tab t{"T", {}};
        for (int i = 0; i < rows; ++i) {
            Row r;
            r.id = std::uint32_t(100 + i);
            r.kind = RowKind::kChoice;
            r.label = "ROW" + std::to_string(i);
            r.values = {"A", "B", "C"};
            r.description = "Easier: a slammed player crashes as easily as in Road Rage. Original: the game's own rule.";
            t.rows.push_back(r);
        }
        Row go;
        go.id = 500;
        go.kind = RowKind::kAction;
        go.label = "GO";
        t.rows.push_back(go);
        c.tabs.push_back(t);
        Menu m;
        m.open();
        m.set_panel_pointer(true);
        m.update(c, Input{});
        auto press = [&](auto set) {
            Input in;
            set(in);
            in.seconds = 0.05f;
            Frame f = m.update(c, in);
            m.update(c, Input{});
            return f;
        };
        for (int f = 0; f < rows; ++f) {
            CHECK(int(m.focus()) == f);
            const std::vector<Item> items = m.panel_items("", "", fallback_measure);
            std::size_t label = items.size();
            for (std::size_t i = 0; i < items.size(); ++i) if (items[i].kind == ItemKind::kText && items[i].text == "GO") label = i;
            CHECK(label < items.size());
            if (label >= items.size()) return;
            const Item& b = items[label];
            for (std::size_t i = label + 1; i < items.size(); ++i) {   // (what is laid after the button's word)
                const Item& o = items[i];
                const bool over = o.w > 0 && o.h > 0 && o.x < b.x + b.w && b.x < o.x + o.w && o.y < b.y + b.h && b.y < o.y + o.h;
                CHECK(!over);
            }
            for (const Item& o : items)   // (the rows' words above the button's)
                if (o.kind == ItemKind::kText && o.text.rfind("ROW", 0) == 0) {
                    CHECK(o.y + o.h <= b.y);
                    if (o.text == "ROW" + std::to_string(f)) {   // the mouse on this row's word: this row
                        Input mi;
                        mi.pointer = std::array<float, 2>{o.x + 2, o.y + o.h / 2};
                        mi.pointer_moved = true;
                        m.update(c, mi);
                        CHECK(int(m.focus()) == f);
                    }
                }
            if (f + 1 < rows) press([](Input& in) { in.down = true; });
        }
        for (int k = 0; k < rows; ++k) press([](Input& in) { in.up = true; });
        CHECK(m.focus() == 0);
        Frame f = press([](Input& in) { in.confirm = true; });
        CHECK(int(m.focus()) == rows && f.edits.empty());
        f = press([](Input& in) { in.confirm = true; });
        CHECK(f.edits.size() == 1 && f.edits[0].id == 500 && f.edits[0].action);
    }
}

// online keypad (2026-12-13): a grid of keys (8 a row, the last row's 3 wider): Right / Down move over the keys, Square
// and Start send kGridDelete / kGridDone, the mouse focuses and types the key under it; a panel's choice row takes a
// click on its arrows
TEST(keypad_grid_keys_and_the_mouse) {
    Content c;
    c.grid_cols = 8;
    Tab t{"T", {}};
    for (int i = 0; i < 35; ++i) {
        Row r;
        r.id = std::uint32_t(100 + i);
        r.kind = RowKind::kAction;
        r.label = std::to_string(i);
        t.rows.push_back(r);
    }
    c.tabs.push_back(t);
    Menu m;
    m.open();
    m.set_panel_pointer(true);
    m.update(c, Input{});
    auto press = [&](auto set) {
        Input in;
        set(in);
        in.seconds = 0.05f;
        Frame f = m.update(c, in);
        m.update(c, Input{});
        return f;
    };
    press([](Input& in) { in.right = true; });
    CHECK(m.focus() == 1);
    press([](Input& in) { in.down = true; });
    CHECK(m.focus() == 9);
    for (int k = 0; k < 3; ++k) press([](Input& in) { in.down = true; });
    CHECK(m.focus() == 32);   // (the last row: 3 keys across the width; key 1 of 8 -> its first)
    Frame f = press([](Input& in) { in.confirm = true; });
    CHECK(f.edits.size() == 1 && f.edits[0].id == 132 && f.edits[0].action);
    f = press([](Input& in) { in.reset = true; });
    CHECK(f.edits.size() == 1 && f.edits[0].id == kGridDelete);
    f = press([](Input& in) { in.start = true; });
    CHECK(f.edits.size() == 1 && f.edits[0].id == kGridDone);
    // the mouse: key 10 (row 1, column 2) clicked: focused and typed
    const float kw = (490.0f - 150.0f - 20.0f - 3.0f * 7.0f) / 8.0f;
    Input mi;
    mi.pointer = std::array<float, 2>{150.0f + 10.0f + 2.0f * (kw + 3.0f) + 4.0f, 84.0f + 66.0f + 25.0f + 5.0f};
    mi.pointer_moved = true;
    mi.click = true;
    f = m.update(c, mi);
    CHECK(m.focus() == 10 && f.edits.size() == 1 && f.edits[0].id == 110);
    // a panel's choice row: a click on its right arrow, the next value
    Content p;
    Tab pt{"T", {}};
    Row ch;
    ch.id = 7;
    ch.kind = RowKind::kChoice;
    ch.label = "MODE";
    ch.values = {"A", "B", "C"};
    pt.rows.push_back(ch);
    p.tabs.push_back(pt);
    Menu pm;
    pm.open();
    pm.set_panel_pointer(true);
    pm.update(p, Input{});
    Input ci;
    ci.pointer = std::array<float, 2>{Menu::kPanelX1 - 12.0f, Menu::kPanelY0 + 32.0f + 5.0f};
    ci.pointer_moved = true;
    ci.click = true;
    f = pm.update(p, ci);
    CHECK(f.edits.size() == 1 && f.edits[0].id == 7 && f.edits[0].value == 1);
}

// sharptext (ui_units.h): the units of an output, and a screen's texts marked sharp only when its Content says so
TEST(ui_units_and_sharp_text) {
    const UiUnits u = ui_units(16.0f / 9.0f, 2560, 1440);   // (wider than 4:3: the box is the height)
    CHECK(std::fabs(u.px_per_unit - 1440.0f / 448.0f) < 1e-4f && u.content_scale == 1.0f);
    CHECK(std::fabs(u.px(448.0f) - 1440.0f) < 1e-2f);
    CHECK(std::fabs(u.snap(10.1f) * u.px_per_unit - std::round(10.1f * u.px_per_unit)) < 1e-3f);
    const UiUnits n = ui_units(1.0f, 1000, 1000);   // (narrower than 4:3: the box is the width, 1000 x 750)
    CHECK(std::fabs(n.px_per_unit - 750.0f / 448.0f) < 1e-3f);
    Settings s;
    for (const UiText mode : {UiText::kGame, UiText::kSharp}) {
        Content c = build_content(s, Env{});
        c.text = mode;
        Menu m;
        m.open(0);
        Input idle;
        idle.seconds = 1.0f;
        m.update(c, idle);
        std::size_t texts = 0, sharp = 0;
        for (const Item& i : m.items("", "", nullptr))
            if (i.kind == ItemKind::kText) {
                ++texts;
                sharp += i.sharp ? 1 : 0;
            }
        CHECK(texts > 10);
        CHECK(sharp == (mode == UiText::kSharp ? texts : 0));
    }
}


// photoblur: a CONTROLS action row with an id of its own (the photo shortcuts' block 410-419) keeps it; the rows without
// one stay positional from kActionCtlFirst, the explicit rows not counted
TEST(controls_action_rows_with_their_own_ids) {
    Env env = env_hd(true);
    env.controls.on = true;
    env.controls.player = 2;
    env.controls.actions = {{"A", "1", "", 0}, {"PHOTO: MOTION BLUR", "J", "", kActionCtlPhotoFirst}, {"B", "2", "", 0},
                            {"PHOTO: SLOWER SHUTTER", "L", "", kActionCtlPhotoFirst + 2}};
    const Content c = build_content(Settings{}, env);
    std::map<std::string, std::uint32_t> id;
    for (const Tab& t : c.tabs)
        for (const Row& r : t.rows) id[r.label] = r.id;
    CHECK(id["A"] == kActionCtlFirst && id["B"] == kActionCtlFirst + 1);
    CHECK(id["PHOTO: MOTION BLUR"] == kActionCtlPhotoFirst && id["PHOTO: SLOWER SHUTTER"] == kActionCtlPhotoFirst + 2);
    CHECK(is_ctl_action(kActionCtlPhotoFirst + 9) && !is_ctl_action(kActionCtlPhotoLast + 1) && !is_ctl_action(kActionCtlResetAll));
}

// jpui: Japanese breaks between its characters (not before 。、ー or a small kana, not after 「); spaces as before
// onlscreens: a card's title in two lines -- broken only between the list's names or around the words beside the list,
// "+N" for the names two lines can't hold, the words before and after the list (\x01 ... \x02) always kept
TEST(card_title_in_two_lines) {
    const auto w = [](const std::string& x) { return float(x.size()); };   // (one unit a byte)
    using b3settings::title_lines;
    CHECK(title_lines("WAITING FOR \x01" "ANN\x02", 20, w) == std::vector<std::string>{"WAITING FOR ANN"});
    CHECK(b3settings::title_plain("WAITING FOR \x01" "ANN\x02") == "WAITING FOR ANN");
    // two lines, a name never split
    const auto two = title_lines("WAITING FOR \x01" "ANN\x03" "MAXIMILIAN\x03" "JO\x02", 22, w);
    CHECK(two.size() == 2 && two[0] == "WAITING FOR ANN" && two[1] == "MAXIMILIAN, JO");
    // too many: the list ends after a whole name, +N the rest
    const auto more = title_lines("WAITING FOR \x01" "ANN\x03" "MAXIMILIAN\x03" "JO\x03" "ALEXANDRINA\x03" "KAI\x03" "SAM\x02", 22, w);
    CHECK(more.size() == 2 && more[0] == "WAITING FOR ANN" && more[1] == "MAXIMILIAN, JO +3");
    for (const auto& l : more) CHECK(w(l) <= 22);
    // the words before on their own line when the first name with them is too wide
    const auto lead = title_lines("WAITING FOR \x01" "MAXIMILIAN123\x03" "ALEXANDRINA456\x03" "JO\x02", 18, w);
    CHECK(lead.size() == 2 && lead[0] == "WAITING FOR" && lead[1] == "MAXIMILIAN123 +2");
    // the words AFTER the list (Japanese: {}を待っています) never dropped
    const auto ja = title_lines("\x01" "WWWWW\x03" "MMMMM\x03" "KKKKK\x03" "JJJJJ\x02 WAITS", 14, w);
    CHECK(ja.size() == 2 && ja.back().find("WAITS") != std::string::npos);
    for (const auto& l : ja) CHECK(w(l) <= 14);
    // names separated by their own mark (\x03, shown ", "): a name holding a comma stays one name
    CHECK(b3settings::title_plain("WAITING FOR \x01" "JO, JR\x03" "ANN\x02") == "WAITING FOR JO, JR, ANN");
    const auto comma = title_lines("WAITING FOR \x01" "JO, JR\x03" "ANN\x03" "KAI\x02", 15, w);
    CHECK(comma.size() == 2 && comma[0] == "WAITING FOR" && comma[1] == "JO, JR, ANN +1");
    // one name with a comma in a marked list: one name, never split at its ", "
    const auto one = title_lines("WAITING FOR \x01" "MAXIMILIAN, JR\x02", 15, w);
    CHECK(one.size() == 2 && one[0] == "WAITING FOR" && one[1] == "MAXIMILIAN, JR");
    // a name alone wider than a line: the plain title as it is (the box cuts it)
    CHECK(title_lines("WAITING FOR \x01" "MAXIMILIANMAXIMILIAN\x02", 10, w).size() == 1);
}

TEST(line_break_japanese) {
    namespace lb = b3settings::line_break;
    CHECK(!lb::has_cjk("ÉCRAN déjà vu") && lb::has_cjk("A ゲーム"));
    std::vector<std::string> p;
    for (const lb::Piece& x : lb::pieces("車を「選択」。ON OFF")) p.push_back(std::string(x.text) + (x.space ? "+" : ""));
    CHECK((p == std::vector<std::string>{"車", "を", "「選", "択」。", "ON", "OFF+"}));
    p.clear();
    for (const lb::Piece& x : lb::pieces("ゲームッ")) p.push_back(std::string(x.text));
    CHECK((p == std::vector<std::string>{"ゲー", "ムッ"}));
    // by count of code points: at most `n` per line
    const auto fits = [](std::size_t n) {
        return [n](const std::string& t) {
            std::size_t k = 0;
            for (const char c : t) k += (static_cast<unsigned char>(c) & 0xC0) != 0x80;
            return k <= n;
        };
    };
    CHECK((lb::wrap("ゲームを選ぶ", fits(2)) == std::vector<std::string>{"ゲー", "ムを", "選ぶ"}));
    CHECK((lb::wrap("ゲームを選ぶ", fits(2), 2) == std::vector<std::string>{"ゲー", "ムを選ぶ"}));
    CHECK((lb::wrap("a b c d", fits(3)) == std::vector<std::string>{"a b", "c d"}));
}

// hdr (GitHub #44): DISPLAY > HDR -- Off by default; in the file; the switch always there (disabled with its reason while
// the display has no HDR and it is Off), its three rows only while it is On; PAPER WHITE / PEAK BRIGHTNESS / HIGHLIGHTS'
// edits; the Auto values in the rows; safe mode turns it off; the presets leave it; translated
TEST(hdr_rows) {
    const Settings d{};
    CHECK(!d.hdr && d.hdr_paper_white == 0 && d.hdr_peak == 0 && d.hdr_highlights == 1);
    auto row = [](const Content& c, std::uint32_t id) -> const Row* {
        for (const Tab& t : c.tabs) for (const Row& r : t.rows) if (r.id == id && r.kind != RowKind::kSection) return &r;
        return nullptr;
    };
    {
        const Content c = build_content(d, Env{});
        const Row* h = row(c, 790);
        CHECK(h && h->label == "HDR" && !h->disabled && !row(c, 791) && !row(c, 792) && !row(c, 793));
        CHECK(c.tabs[0].label == "DISPLAY");
        bool in_display = false;
        for (const Row& r : c.tabs[0].rows) in_display = in_display || r.id == 790;
        CHECK(in_display);
    }
    Env none{};
    none.hdr = 0;
    {
        const Row* h = row(build_content(d, none), 790);
        CHECK(h && h->disabled && h->description.find("Needs an HDR display") != std::string::npos);
    }
    Settings on = d;
    on.hdr = true;
    {
        const Row* h = row(build_content(on, none), 790);
        CHECK(h && !h->disabled);   // On: can still be turned Off
    }
    Env env{};
    env.hdr = 1;
    env.hdr_output = 1;
    env.hdr_auto_paper = 240;
    env.hdr_auto_peak = 1200;
    const Content c = build_content(on, env);
    const Row* h = row(c, 790);
    const Row *pw = row(c, 791), *pk = row(c, 792), *hl = row(c, 793);
    CHECK(h && !h->disabled && h->description.find("In use: HDR (scRGB).") != std::string::npos);
    CHECK(pw && pw->level_text == "Auto (240 nits)" && pk && pk->values[pk->value] == "Auto (1200 nits)" && hl && hl->value == 1);
    Settings x = on;
    CHECK(apply_edit(x, Edit{791, 1, 0, false}) && x.hdr_paper_white == 80);
    CHECK(apply_edit(x, Edit{791, 7, 0, false}) && x.hdr_paper_white == 200);
    CHECK(apply_edit(x, Edit{791, 99, 0, false}) && x.hdr_paper_white == 500);
    CHECK(apply_edit(x, Edit{791, 0, 0, false}) && x.hdr_paper_white == 0);
    CHECK(apply_edit(x, Edit{792, 4, 0, false}) && x.hdr_peak == 1000);
    CHECK(apply_edit(x, Edit{793, 0, 0, false}) && x.hdr_highlights == 0);
    CHECK(apply_edit(x, Edit{790, 0, 0, false}) && !x.hdr);
    x.hdr = true;
    x.hdr_paper_white = 200;
    {
        const Row* p = row(build_content(x, env), 791);
        CHECK(p && p->value == 7 && p->level_text == "200 nits");
        const Row* k = row(build_content(x, env), 792);
        CHECK(k && k->values[k->value] == "1000 nits");
    }
    x.hdr_peak = 1700;   // written by hand: listed as itself
    {
        const Row* k = row(build_content(x, env), 792);
        CHECK(k && k->values[k->value] == "1700 nits");
    }
    const Settings b = from_ini(to_ini(x));
    CHECK(b == x && b.hdr && b.hdr_paper_white == 200 && b.hdr_peak == 1700 && b.hdr_highlights == 0);
    CHECK(from_ini("hdr_paper_white = 900\nhdr_highlights = 5\n").hdr_paper_white <= 500 && from_ini("hdr_highlights = 5\n").hdr_highlights <= 1);
    CHECK(!safe_settings(x).hdr);
    for (Preset p : {Preset::kPs2, Preset::kLow, Preset::kUltra}) CHECK(with_preset(x, p).hdr && with_preset(x, p).hdr_peak == 1700);
    for (const char* code : {"FR", "GE", "IT", "SP", "DU", "SW", "JA"}) {
        for (const Env& e : {env, none}) {
            Settings y = on;
            if (&e == &none) y.hdr = false;
            for (const std::string& m : untranslated(build_content(y, e), code))
                if (m.find("HDR") != std::string::npos || m.find("nits") != std::string::npos || m.find("PAPER") != std::string::npos ||
                    m.find("PEAK") != std::string::npos || m.find("HIGHLIGHTS") != std::string::npos) {
                    std::printf("  %s lacks: %s\n", code, m.c_str());
                    CHECK(false);
                }
        }
    }
}

TEST_MAIN("b3settings (settings1)")
