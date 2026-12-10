// nightlights1 (src/b3replay/night_lights.h): night mode's lights from a track's geometry, shared by the renderer (View)
// and the night lights editor (b3view --lights): the region of a route, the fixture table's modes, a lamp found on a post
#include "test.h"
#include "night_lights.h"
#include "lights_file.h"
#include "far_bins.h"

#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <vector>

namespace {

using namespace b3night;

TEST(route_region_of_a_route_folder) {
    CHECK(route_region("/game/TRACKS/US/C2_V2") == "US");
    CHECK(route_region("TRACKS\\EU\\M1_V1\\") == "EU");
    CHECK(route_region("C2_V2").empty());
}

TEST(fixture_modes_by_name) {
    const std::vector<std::string> list = {"lamp", "panel*", "board+", "facade%", "shop^", "neon!", "warn*!", "chevron~"};
    CHECK(night_fixture_mode(list, "lamp") == 1);
    CHECK(night_fixture_mode(list, "panel") == 2);
    CHECK(night_fixture_mode(list, "board") == 3);
    CHECK(night_fixture_mode(list, "facade") == 4);
    CHECK(night_fixture_mode(list, "shop") == 5);
    CHECK(night_fixture_mode(list, "neon") == 6);
    CHECK(night_fixture_mode(list, "warn12") == 6);   // an LED family: every texture with the prefix
    CHECK(night_fixture_mode(list, "chevron") == 7);
    CHECK(night_fixture_mode(list, "boards") == 0);
    CHECK(night_fixture_mode(list, "pane") == 0);
}

TEST(road_boards_at_night) {
    // arrowglow (ROAD ARROWS AT NIGHT): STATIC +0x28's draws are the road-closure boards; Glow turns their neon / LED tag
    // into the board mode (emissive.frag 10) and keeps another (a lights file's), As by day untags them; $B3_ROAD_ARROWS
    CHECK(road_board_part("backdrop+28 0") && road_board_part("backdrop+28 1"));
    CHECK(!road_board_part("backdrop 0") && !road_board_part("unit 3") && !road_board_part("prop"));
    b3gfx::DrawItem it;
    it.night_emissive = 6;
    road_board_tag(it, true);
    CHECK(it.night_emissive == kRoadBoardMode);
    road_board_tag(it, true);
    CHECK(it.night_emissive == kRoadBoardMode);   // (again: unchanged)
    it.night_emissive = 2;
    road_board_tag(it, true);
    CHECK(it.night_emissive == 2);
    it.night_emissive = 0;
    road_board_tag(it, true);
    CHECK(it.night_emissive == 0);
    it.night_emissive = 6;
    road_board_tag(it, false);
    CHECK(it.night_emissive == 0);
    CHECK(road_arrows_env("day", 1) == 0 && road_arrows_env("0", 1) == 0 && road_arrows_env("glow", 0) == 1 && road_arrows_env("1", 0) == 1);
    CHECK(road_arrows_env(nullptr, 1) == 1 && road_arrows_env("", 0) == 0 && road_arrows_env("x", 0) == 0);
    // the tables list both boards as neon / LED in every region (so Glow lights them by default)
    for (const char* region : {"AS", "EU", "US"}) {
        CHECK(night_fixture_mode(night_fixture_names(region), "Arrows") == 6);
        CHECK(night_fixture_mode(night_fixture_names(region), "Barrier") == 6);
    }
}

TEST(window_light_colour) {
    // windowtint (WINDOW LIGHT COLOUR): the setting from $B3_WINDOW_LIGHT, as the frame's override, and the tint a draw
    // takes under it -- the files' own without one; the override over mixed / warm / neutral / cool and over an RGB tint
    // that is a preset's; a custom RGB tint kept
    CHECK(window_light_env("warm", 0) == 1 && window_light_env("neutral", 0) == 2 && window_light_env("cool", 0) == 3);
    CHECK(window_light_env("mixed", 0) == 4 && window_light_env("set", 2) == 0 && window_light_env("3", 0) == 3);
    CHECK(window_light_env(nullptr, 2) == 2 && window_light_env("", 1) == 1 && window_light_env("purple", 4) == 4);
    CHECK(window_light_tint(0) == -1 && window_light_tint(1) == 1 && window_light_tint(2) == 2 && window_light_tint(3) == 3);
    CHECK(window_light_tint(4) == 0);
    const std::uint8_t none[3] = {64, 64, 64}, custom[3] = {20, 60, 30};
    const std::uint8_t warm_grid[3] = {64, 50, 31}, cool_rect[3] = {50, 58, 64};   // (1, 0.78, 0.48) and (0.78, 0.9, 1) x 64
    for (int t = 0; t <= 4; ++t) CHECK(b3gfx::window_tint(-1, t, custom) == t);   // (as set: each draw's own)
    for (int o = 0; o <= 3; ++o) {
        for (int t = 0; t <= 3; ++t) CHECK(b3gfx::window_tint(o, t, none) == o);
        CHECK(b3gfx::window_tint(o, 4, custom) == 4);      // (a custom colour kept)
        CHECK(b3gfx::window_tint(o, 4, warm_grid) == o);   // (a preset's colour given as RGB: overridden)
        CHECK(b3gfx::window_tint(o, 4, cool_rect) == o);
    }
}

TEST(street_scale_by_height) {
    CHECK(std::fabs(street_scale(12.0f, 12.0f) - 1.0f) < 1e-6f);
    CHECK(street_scale(2.0f, 12.0f) == 0.75f && street_scale(60.0f, 12.0f) == 2.0f);
}

// A straight EU "pole" post 10 m high (a listed kPost texture, sodium): one lamp, 0.3 m under its top, its foot the
// post's lowest point
TEST(a_lamp_on_a_straight_post) {
    b3asset::Model m;
    b3asset::Texture t;
    t.name = "pole";
    m.textures.push_back(t);
    const float q[4][3] = {{0, 0, 0}, {0.2f, 0, 0}, {0.2f, 10, 0}, {0, 10, 0}};
    for (const auto& p : q) {
        b3asset::Vertex v{};
        for (int k = 0; k < 3; ++k) v.pos[k] = p[k];
        m.vertices.push_back(v);
    }
    m.indices = {0, 1, 2, 0, 2, 3};
    b3asset::DrawRange d;
    d.texture = 0;
    d.index_count = 6;
    m.draws.push_back(d);
    std::vector<NightStreet> lamps;
    build_lamps(m, "EU", "test", false, lamps);
    CHECK(lamps.size() == 1u);
    if (lamps.size() == 1) {
        CHECK(std::fabs(lamps[0].pos[1] - 9.7f) < 1e-4f);
        CHECK(std::fabs(lamps[0].height - 9.7f) < 1e-4f);
        CHECK(!lamps[0].arm && lamps[0].colour[1] < 0.7f);   // sodium
    }
    build_lamps(m, "AS", "test", false, lamps);   // not an Asia lamp texture
    CHECK(lamps.empty());
}

// nightlights2: the lights file (lights_file.h)
TEST(lights_file_reads_every_kind) {
    const std::string text =
        "# b3lights 1\n"
        "add lamp pos=1,2,3 height=7.5 colour=sodium gain=0.8 dir=0,-2,0 cone=40,70   # a comment\n"
        "add flood pos=10,2,30 aim=0,3,4 size=6\n"
        "add glow pos=5,9,7 colour=0.2,0.6,1 half=1.2\n"
        "add strip a=0,6,0 b=0,6,40 face=0,-1,0 colour=tunnel range=8 only=V2\n"
        "add rect c=3,4,5 u=1,0,0 v=0,1,0 face=0,0,1 range=6\n"
        "change lamp @123.4,8.2,-560.1 colour=white gain=0.7\n"
        "remove flood @98,7.9,-501.3\n"
        "texture KS_shop3 = shopfront\n"
        "texture bk_warnsign* = neon\n";
    b3night::LightsFile f;
    CHECK(b3night::parse_lights(text, f));
    CHECK(f.errors.empty());
    CHECK(f.lines.size() == 9u);
    if (f.lines.size() != 9u) return;
    const b3night::LightLine& lamp = f.lines[0];
    CHECK(lamp.op == b3night::LightLine::kAdd && lamp.kind == b3night::LightLine::kLamp);
    CHECK(lamp.pos[2] == 3.0f && lamp.height == 7.5f && lamp.colour[1] == 0.62f && lamp.gain == 0.8f);
    CHECK(lamp.dir[1] == -1.0f);   // normalised
    CHECK(lamp.cone[0] == 40.0f && lamp.cone[1] == 70.0f);
    CHECK(std::fabs(f.lines[1].dir[1] - 0.6f) < 1e-6f && std::fabs(f.lines[1].dir[2] - 0.8f) < 1e-6f);
    CHECK(f.lines[3].kind == b3night::LightLine::kStrip && f.lines[3].only == "V2" && f.lines[3].b[2] == 40.0f);
    CHECK(f.lines[4].kind == b3night::LightLine::kRect && f.lines[4].pos[0] == 3.0f && f.lines[4].v[1] == 1.0f);
    CHECK(f.lines[5].op == b3night::LightLine::kChange && f.lines[5].at[2] == -560.1f && f.lines[5].colour_name == "white");
    CHECK(f.lines[6].op == b3night::LightLine::kRemove && f.lines[6].kind == b3night::LightLine::kFlood);
    CHECK(f.lines[7].op == b3night::LightLine::kTexture && f.lines[7].texture == "KS_shop3" && f.lines[7].fixture == "shopfront");
    CHECK(f.lines[8].texture == "bk_warnsign*");
    // written and read again: the same lines
    b3night::LightsFile g;
    CHECK(b3night::parse_lights(b3night::write_lights(f), g));
    CHECK(g.errors.empty() && g.lines.size() == f.lines.size());
    CHECK(b3night::write_lights(g) == b3night::write_lights(f));
}

// the editor's labels: free text, quoted with spaces, read back the same; a '#' after it is a comment
TEST(lights_file_labels) {
    b3night::LightsFile f;
    CHECK(b3night::parse_lights("add lamp pos=1,2,3 label=\"street lamp\" gain=0.5   # the corner\n"
                                "add rect c=0,0,0 u=1,0,0 v=0,1,0 label=billboard only=V1\n"
                                "add glow pos=1,1,1 label=\"never closed\n", f));
    CHECK(f.lines.size() == 2u && f.errors.size() == 1u);
    if (f.lines.size() == 2u) {
        CHECK(f.lines[0].label == "street lamp" && f.lines[0].gain == 0.5f);
        CHECK(f.lines[1].label == "billboard" && f.lines[1].only == "V1");
        b3night::LightsFile g;
        CHECK(b3night::parse_lights(b3night::write_lights(f), g) && g.lines.size() == 2u);
        if (g.lines.size() == 2u) CHECK(g.lines[0].label == "street lamp" && g.lines[1].label == "billboard");
    }
}

TEST(lights_file_reports_bad_lines) {
    b3night::LightsFile f;
    b3night::parse_lights("add lamp height=3\nadd lamp pos=1,2\nchange lamp colour=white\nadd tube pos=0,0,0\n"
                          "remove strip @1,2,3\ntexture X = glowing\ntexture X* = board\nadd lamp pos=1,2,3 cone=50,40\n"
                          "add flood pos=1,2,3\nadd lamp pos=1,2,3\n", f);
    CHECK(f.lines.size() == 1u);   // only the last
    CHECK(f.errors.size() == 9u);
    CHECK(!f.errors.empty() && f.errors[0].compare(0, 7, "line 1:") == 0);
}

TEST(lights_file_place_and_version) {
    CHECK(b3night::place_file("/g/TRACKS/US/C2_V2") == "US/C2.lights");
    CHECK(b3night::place_file("TRACKS\\EU\\M1_V1\\") == "EU/M1.lights");
    CHECK(b3night::place_file("/g/TRACKS/US/C5_V1") == "US/C5.lights");
    CHECK(b3night::route_version("/g/TRACKS/US/C2_V2") == "V2");
    CHECK(b3night::route_version("/g/TRACKS/US/C2").empty());
    CHECK(b3night::fixture_suffix("windows") == '%' && b3night::fixture_suffix("bright") == 0 && b3night::fixture_suffix("x") == -1);
}

// nightlights2: a file over the found lights: changes and removals matched within 1 m, stale lines reported, adds, a
// version's own lines, the texture lines over the fixture table
TEST(lights_file_applied) {
    std::vector<NightStreet> lamps(2);
    lamps[0] = NightStreet{{0, 8, 0}, {1, 0.62f, 0.3f}, 8};
    lamps[1] = NightStreet{{30, 8, 0}, {1, 0.62f, 0.3f}, 8};
    std::vector<NightBoard> boards(1);
    boards[0].pos[0] = 100; boards[0].pos[1] = 1; boards[0].pos[2] = 0; boards[0].size = 5;
    std::vector<NightGlow> glows;
    std::vector<NightStrip> strips;
    std::vector<NightRect> rects;
    LightsFile f;
    CHECK(parse_lights("change lamp @0.4,8,0.3 colour=white gain=0.5\n"
                       "remove lamp @30.5,8.2,0\n"
                       "remove lamp @60,8,0\n"                       // nothing there: stale
                       "change flood @100,1,0 aim=0,1,0 cone=5,12\n"
                       "add lamp pos=10,6,0 height=6 only=V2\n"       // the other version's
                       "add lamp pos=12,6,0\n"
                       "add glow pos=1,2,3 colour=0,0,1\n"
                       "add strip a=0,5,0 b=0,5,20 colour=tunnel\n"
                       "add rect c=0,3,0 u=2,0,0 v=0,1,0\n"
                       "texture facadeA = windows\ntexture lampB = none\ntexture newsign = neon\n", f));
    CHECK(f.errors.empty());
    LightsApplied r;
    apply_lights(f, "V1", lamps, boards, glows, strips, rects, &r);
    CHECK(r.changed == 2 && r.removed == 1 && r.added == 4 && r.stale.size() == 1u);
    CHECK(lamps.size() == 2u);   // one removed, one added (the V2 one left out)
    if (lamps.size() == 2u) {
        CHECK(lamps[0].gain == 0.5f && lamps[0].colour[1] == 0.86f && lamps[0].pos[0] == 0.0f);   // changed, not moved
        CHECK(lamps[1].manual && lamps[1].pos[0] == 12.0f && lamps[1].height == 6.0f);
    }
    CHECK(boards[0].axis[1] == 1.0f && boards[0].cone[1] == 12.0f);
    CHECK(glows.size() == 1u && strips.size() == 1u && rects.size() == 1u);
    if (rects.size() == 1u) CHECK(rects[0].face[2] == -1.0f || rects[0].face[2] == 1.0f);   // u x v
    std::vector<std::string> fixtures = {"facadeA^", "lampB", "other*"};
    CHECK(apply_fixture_lines(f, "V1", fixtures) == 3);
    CHECK((fixtures == std::vector<std::string>{"other*", "facadeA%", "newsign!"}));
    // a change can't match the file's own lights; with no file nothing changes
    std::vector<NightStreet> before = lamps;
    apply_lights(LightsFile{}, "V1", lamps, boards, glows, strips, rects, &r);
    CHECK(lamps.size() == before.size() && r.added == 0 && r.stale.empty());
}

// Fable's review (a mod's file is not trusted): every value finite as a float and bounded; caps on lines and errors
TEST(lights_file_bounds_and_caps) {
    LightsFile f;
    parse_lights("add lamp pos=1e300,0,0\nadd lamp pos=1,2,3 gain=99\nadd lamp pos=nan,0,0\nadd lamp pos=1,2,3 only=X1\n"
                 "add lamp pos=1,2,3 only=V12345\nadd rect c=0,0,0 u=500,0,0 v=0,1,0\nadd lamp pos=1,2,3 colour=40,1,1\n"
                 "add lamp pos=1,2,3 height=1e9\ntexture X = windows only=1\nadd lamp pos=1,2,3 only=V2\n", f);
    CHECK(f.lines.size() == 1u && f.errors.size() == 9u);
    std::string many = "# b3lights 1\n";
    for (int k = 0; k < kMaxLinesPerKind + 10; ++k) many += "add glow pos=" + std::to_string(k) + ",1,1\n";
    for (int k = 0; k < 40; ++k) many += "add tube pos=0,0,0\n";
    LightsFile g;
    parse_lights(many, g);
    CHECK(int(g.lines.size()) == kMaxLinesPerKind);
    CHECK(int(g.errors.size()) == kMaxErrors + 2);   // the cap's line, 24 bad lines, "and 16 more"
    CHECK(!g.errors.empty() && g.errors.back().find("16 more") != std::string::npos);
}

// a file's change / remove lines match the lights where they were before it, each light by one line at most
TEST(lights_file_matches_before_the_file) {
    std::vector<NightStreet> lamps(2);
    lamps[0] = NightStreet{{0, 8, 0}, {1, 1, 1}, 8};
    lamps[1] = NightStreet{{30, 8, 0}, {1, 1, 1}, 8};
    std::vector<NightBoard> boards;
    std::vector<NightGlow> glows;
    std::vector<NightStrip> strips;
    std::vector<NightRect> rects;
    LightsFile f;
    CHECK(parse_lights("change lamp @0,8,0 pos=30,8,0\n"     // moved onto the other lamp's place...
                       "remove lamp @30,8,0\n"               // ...which this still names (the second lamp), not the moved one
                       "change lamp @0,8,0 gain=2\n", f));   // a second line for the first lamp: stale
    LightsApplied r;
    apply_lights(f, "V1", lamps, boards, glows, strips, rects, &r);
    CHECK(r.changed == 1 && r.removed == 1 && r.stale.size() == 1u);
    CHECK(lamps.size() == 1u && lamps[0].pos[0] == 30.0f && lamps[0].gain == 1.0f);
}

// layered: a later file (the player's) changes and removes lights an earlier one (the port's) added
TEST(lights_files_layered) {
    std::vector<NightStreet> lamps(1);
    lamps[0] = NightStreet{{0, 8, 0}, {1, 1, 1}, 8};
    std::vector<NightBoard> boards;
    std::vector<NightGlow> glows;
    std::vector<NightStrip> strips;
    std::vector<NightRect> rects;
    LightsFile shipped, user;
    CHECK(parse_lights("add lamp pos=50,6,0\nadd glow pos=5,5,5\n", shipped));
    CHECK(parse_lights("change lamp @50,6,0 gain=0.5\nremove glow @5,5,5\nremove lamp @0,8,0\n", user));
    LightsApplied r1, r2;
    apply_lights(shipped, "V1", lamps, boards, glows, strips, rects, &r1);
    apply_lights(user, "V1", lamps, boards, glows, strips, rects, &r2);
    CHECK(r1.added == 2 && r2.changed == 1 && r2.removed == 2 && r2.stale.empty());
    CHECK(lamps.size() == 1u && lamps[0].pos[0] == 50.0f && lamps[0].gain == 0.5f && glows.empty());
}

// Fable's leftovers: the stale report capped, labels cut at 64, a ceiling per kind after each layer
TEST(lights_file_report_and_ceiling_caps) {
    std::string text = "# b3lights 1\nadd lamp pos=1,2,3 label=\"" + std::string(100, 'x') + "\"\n";
    for (int k = 0; k < 40; ++k) text += "remove glow @" + std::to_string(1000 + k * 10) + ",0,0\n";
    LightsFile f;
    CHECK(parse_lights(text, f));
    CHECK(!f.lines.empty() && f.lines[0].label.size() == kMaxLabel);
    std::vector<NightStreet> lamps;
    std::vector<NightBoard> boards;
    std::vector<NightGlow> glows;
    std::vector<NightStrip> strips;
    std::vector<NightRect> rects;
    LightsApplied r;
    apply_lights(f, "V1", lamps, boards, glows, strips, rects, &r);
    CHECK(int(r.stale.size()) == kMaxErrors + 1 && r.stale.back().find("16 more") != std::string::npos);
    // layers of kMaxLinesPerKind lamps each and one more: the lists stop at the ceiling
    std::string big = "# b3lights 1\n";
    for (int k = 0; k < kMaxLinesPerKind; ++k) big += "add lamp pos=" + std::to_string(k) + ",5,0\n";
    LightsFile a, b;
    CHECK(parse_lights(big, a) && parse_lights(big, b));
    lamps.assign(1, NightStreet{{0, 8, 0}, {1, 1, 1}, 8});
    apply_lights(a, "V1", lamps, boards, glows, strips, rects, &r);
    CHECK(r.notes.empty() && lamps.size() == std::size_t(kMaxLinesPerKind) + 1);
    apply_lights(b, "V1", lamps, boards, glows, strips, rects, &r);
    CHECK(lamps.size() == std::size_t(2 * kMaxLinesPerKind) + 1 && r.notes.empty());   // (two full files fit)
    apply_lights(a, "V1", lamps, boards, glows, strips, rects, &r);   // (a third: the ceiling)
    CHECK(lamps.size() == kMaxLightsPerKind && r.notes.size() == 1u);
}

// nightlights4 (windows): the texture line's look, the cells lines as a table the shader probes, a draw's tags
TEST(windows_looks_cells_and_tags) {
    LightsFile f, g;
    CHECK(parse_lights("texture facA = windows lit=0.3 tint=cool level=1.5 seed=7 grid=6,8\n"
                       "texture facB = windows tint=0.5,0.6,0.7\n"
                       "cells facA block=-134,5,63 face=S at=7,40 size=3,2 bits=a401\n", f));   // a4 = 10 10 01 00: cells 0,1,2,2; 01: 1,0
    CHECK(f.errors.empty() && f.lines.size() == 3u);
    if (f.lines.size() == 3u) {
        const LightLine& c = f.lines[2];
        CHECK(c.cell_face == 2 && c.cell_block[0] == -134 && c.cells.size() == 6u);
        if (c.cells.size() == 6u) CHECK(c.cells[0] == 0 && c.cells[1] == 1 && c.cells[2] == 2 && c.cells[3] == 2 && c.cells[4] == 1 && c.cells[5] == 0);
    }
    CHECK(parse_lights(write_lights(f), g) && write_lights(g) == write_lights(f));
    WindowLooks looks;
    apply_window_looks(f, "V1", looks);
    CHECK(looks.size() == 2u && looks["facA"].lit == 0.3f && looks["facA"].tint == 3 && looks["facA"].grid[1] == 8 && looks["facB"].tint == 4);
    WindowTable t;
    build_window_table({&f}, "V1", t);
    CHECK(t.ids.size() == 1u && t.slots == 256 && t.dropped == 0);
    // the shader's probe, here: a cell set lit, one set dark, one not set
    const auto state = [&](int cx, int cy) {
        const std::uint32_t key = window_key(t.ids["facA"], -134, 5, 63, 2, cx, cy);
        for (int p = 0; p < 16; ++p) {
            const std::size_t s2 = std::size_t((key + std::uint32_t(p)) & std::uint32_t(t.slots - 1));
            const std::uint32_t k = std::uint32_t(t.keys[s2 * 4]) | std::uint32_t(t.keys[s2 * 4 + 1]) << 8 | std::uint32_t(t.keys[s2 * 4 + 2]) << 16 |
                                    std::uint32_t(t.keys[s2 * 4 + 3]) << 24;
            if (!k) return 0;
            if (k == key) return int(t.vals[s2 * 4]);
        }
        return 0;
    };
    CHECK(state(7, 40) == 0 && state(8, 40) == 1 && state(9, 40) == 2 && state(7, 41) == 2 && state(8, 41) == 1 && state(9, 41) == 0);
    CHECK(window_key(1, -1, 0, 2, 3, -5, 7) != window_key(1, -1, 0, 2, 1, -5, 7));   // (the facing counts)
    b3gfx::DrawItem it;
    it.night_emissive = 0;   // (a facade left dark for its own grid: the file's grid lights it)
    window_tag(it, 4, "facA", looks, t);
    CHECK(it.night_emissive == 4 && it.night_cols == 6 && it.night_rows == 8 && it.night_lit == 77 && it.night_tint == 3 && it.night_win == 1);
    b3gfx::DrawItem other;
    window_tag(other, 1, "facA", looks, t);   // (not a windows draw: untouched)
    CHECK(other.night_win == 0 && other.night_lit == 0);
}

// nightlights6: the windows drawn by hand: rects= on a texture line, the table's 16-bit pairs, the tag (a texture with
// rectangles lit as windows whatever it was taken for)
TEST(window_rects) {
    LightsFile f, g;
    CHECK(parse_lights("texture facR = windows rects=0.1,0.2,0.3,0.4;0.5,0,1,0.25\n", f));
    CHECK(f.errors.empty() && f.lines.size() == 1u && f.lines[0].win_rects.size() == 2u && (f.lines[0].has & LightLine::kWinRects));
    CHECK(parse_lights(write_lights(f), g) && write_lights(g) == write_lights(f));
    LightsFile bad;
    parse_lights("texture facX = windows rects=0.3,0.2,0.1,0.4\ntexture facY = windows rects=0,0,1.5,1\n", bad);
    CHECK(bad.errors.size() == 2u);   // (u1 before u0; out of the square)
    WindowLooks looks;
    apply_window_looks(f, "V1", looks);
    CHECK(looks["facR"].rects.size() == 2u);
    WindowTable t;
    build_window_table({&f}, "V1", t);
    add_window_rects(looks, t);
    // (the block: the header (the grid, 32), the windows' and the signs' grids (two texels a cell), the 2 rectangles' 4)
    constexpr int G = 32, rects0 = 1 + 4 * G * G;
    CHECK(t.rect_count == rects0 + 4 && t.rect_at["facR"] == std::make_pair(0, 2) && t.rects.size() % (std::size_t(t.rect_width) * 4) == 0);
    const auto u16 = [&](int k) { return int(t.rects[std::size_t(2 * k)]) << 8 | int(t.rects[std::size_t(2 * k + 1)]); };
    CHECK(u16(0) == G);
    // 0.1, 0.4, 0.5, 1, 0.25 of 65535 (u0's low 2 bits the shape, u1's low bit a sign: all 0 here)
    const int r0 = 2 * rects0;
    CHECK(u16(r0) == 6552 && u16(r0 + 3) == 26214 && u16(r0 + 4) == 32768 && u16(r0 + 6) == 65534 && u16(r0 + 7) == 16384);
    // a cell's four pane numbers (+ 1): cell (6, 9) is in the first rectangle only, (20, 2) the second, (0, 31) none
    const auto cell = [&](int x, int y, int j) { return u16(2 * (1 + 2 * (y * G + x)) + j); };
    CHECK(cell(6, 9, 0) == 1 && cell(6, 9, 1) == 0 && cell(20, 2, 0) == 2 && cell(0, 31, 0) == 0);
    b3gfx::DrawItem it;
    window_tag(it, 0, "facR", looks, t);   // (taken for a plain texture: its rectangles make it a windows one)
    CHECK(it.night_emissive == 4 && it.night_rect_first == 0 && it.night_rect_count == 2);
}

// nightlights6: signs (self-lit rectangles) after a texture's windows in the table, with their level; a texture of
// signs only lights nothing else (mode 9); a windows texture with signs only keeps its grid
TEST(sign_rects) {
    LightsFile f, g;
    CHECK(parse_lights("texture facS = windows rects=0.1,0.1,0.2,0.2 signs=0.5,0.5,0.9,0.7 sign_level=2.5\n"
                       "texture board = none signs=0,0,1,0.5\n"
                       "texture gridS = windows signs=0,0,0.5,0.5\n", f));
    CHECK(f.errors.empty() && f.lines.size() == 3u && f.lines[0].win_signs.size() == 1u && (f.lines[0].has & LightLine::kSignLevel));
    CHECK(parse_lights(write_lights(f), g) && write_lights(g) == write_lights(f));
    WindowLooks looks;
    apply_window_looks(f, "V1", looks);
    WindowTable t;
    build_window_table({&f}, "V1", t);
    add_window_rects(looks, t);
    CHECK(t.rect_at["facS"].second == 1 && t.sign_count["facS"] == 1);   // (the table in the names' order)
    CHECK(t.rect_at["board"].second == 0 && t.sign_count["board"] == 1 && t.rect_count > 2 * 64);
    b3gfx::DrawItem a, b, c;
    window_tag(a, 0, "facS", looks, t);
    CHECK(a.night_emissive == 4 && a.night_rect_count == 1 && a.night_sign_count == 1 && a.night_sign_level == 80);
    window_tag(b, 0, "board", looks, t);
    CHECK(b.night_emissive == 9 && b.night_rect_count == 0 && b.night_sign_count == 1);
    c.night_emissive = 4;   // (the caller's: the texture's kind)
    window_tag(c, 4, "gridS", looks, t);
    CHECK(c.night_emissive == 4 && c.night_rect_count == 0 && c.night_sign_count == 1);
}

// nightlights6: a texture's opacity at night (night_alpha=opaque | x): in the file and on its draws
TEST(night_alpha) {
    LightsFile f, g;
    CHECK(parse_lights("texture flagA = none night_alpha=opaque\ntexture flagB = none night_alpha=2\ntexture flagC = none night_alpha=20\n", f));
    CHECK(f.lines.size() == 2u && f.errors.size() == 1u);   // (20: out of range)
    CHECK(parse_lights(write_lights(f), g) && write_lights(g) == write_lights(f));
    WindowLooks looks;
    apply_window_looks(f, "V1", looks);
    WindowTable t;
    build_window_table({&f}, "V1", t);
    add_window_rects(looks, t);
    b3gfx::DrawItem a, b, c;
    window_tag(a, 0, "flagA", looks, t);
    window_tag(b, 0, "flagB", looks, t);
    window_tag(c, 0, "other", looks, t);
    CHECK(a.night_alpha == 255 && b.night_alpha == 64 && c.night_alpha == 0);
}

// nightlights6: a helper's file merged into the owner's -- theirs alone added, the same kept once, a light within 1 m
// or a texture set differently both ways a conflict (mine until picked)
TEST(merge_lights_files) {
    LightsFile mine, theirs;
    parse_lights("add lamp pos=10,5,10 colour=sodium\n"
                 "change lamp @100,8,100 gain=0.5\n"
                 "texture facA = windows lit=0.5\n"
                 "texture facB = windows lit=0.3\n", mine);
    parse_lights("add lamp pos=10.4,5,10 colour=white\n"        // (the same lamp, another colour: a conflict)
                 "add flood pos=50,5,50 aim=0,0,1\n"            // (theirs alone)
                 "remove lamp @100.5,8,100\n"                    // (the same found lamp: a conflict)
                 "texture facA = windows lit=0.5\n"              // (the same)
                 "texture facB = windows lit=0.9\n"              // (a conflict)
                 "texture facC = shopfront\n", theirs);          // (theirs alone)
    LightsMerge m = merge_lights(mine, theirs);
    CHECK(m.added == 2 && m.same == 1 && m.conflicts.size() == 3u && m.merged.lines.size() == 6u);
    if (m.conflicts.size() == 3u) {
        CHECK(m.merged.lines[m.conflicts[0].line].colour_name == "sodium");   // (mine until picked)
        merge_pick(m, 0, true);
        CHECK(m.merged.lines[m.conflicts[0].line].colour_name == "white" && m.conflicts[0].theirs_taken);
        merge_pick(m, 1, true);
        CHECK(m.merged.lines[m.conflicts[1].line].op == LightLine::kRemove);
        merge_pick(m, 0, false);
        CHECK(m.merged.lines[m.conflicts[0].line].colour_name == "sodium");
        CHECK(m.conflicts[2].what.find("facB") != std::string::npos);
    }
    CHECK(line_text(mine.lines[0]).rfind("add lamp", 0) == 0);
}

// nightlights6 (Fable's review): a file at every limit written and read back the same; one past a limit the reader
// rejects (so the editor's save, which checks its file reads back whole, refuses it)
TEST(limits_round_trip) {
    LightsFile f;
    for (int t = 0; t < kMaxTextureLines; ++t) {
        LightLine l;
        l.op = LightLine::kTexture;
        l.texture = "tex" + std::to_string(t);
        l.fixture = t % 3 == 0 ? "windows" : t % 3 == 1 ? "default" : "none";
        if (t == 0) {   // (one texture at the rectangles' limits, every kind, shapes, uneven sizes: no runs)
            for (int k = 0; k < kMaxWinRects; ++k) {
                const float u = float(k % 32) / 32.0f, v = float(k / 32) / 32.0f, w = 0.01f + 0.0001f * float(k % 7);
                l.win_rects.push_back({u, v, u + w, v + 0.02f});
                l.win_rect_shapes.push_back(std::uint8_t(k % 3));
                l.win_signs.push_back({u, v, u + 0.02f, v + w});
                l.not_windows.push_back({u, v, u + w, v + w});
            }
            l.has |= LightLine::kWinRects | LightLine::kWinSigns | LightLine::kNotWindows;
        }
        f.lines.push_back(l);
    }
    for (int k = 0; k < kMaxLinesPerKind; ++k) {
        LightLine l;
        l.op = LightLine::kAdd;
        l.pos[0] = float(k) - 2000.0f;
        l.pos[2] = kMaxCoord - 1.0f;
        l.has = LightLine::kPos;
        f.lines.push_back(l);
    }
    const std::string w = write_lights(f);
    LightsFile g;
    CHECK(parse_lights(w, g) && g.errors.empty() && g.lines.size() == f.lines.size() && g.kept.empty());
    CHECK(write_lights(g) == w);
    if (!g.lines.empty()) CHECK(g.lines[0].win_rects.size() == std::size_t(kMaxWinRects) && g.lines[0].not_windows.size() == std::size_t(kMaxWinRects));
    LightsFile over = f, back;   // (one past: the reader leaves the line out, keeping it as written)
    over.lines[0].win_rects.push_back({0.5f, 0.5f, 0.6f, 0.6f});
    parse_lights(write_lights(over), back);
    CHECK(!back.errors.empty() && back.lines.size() + 1 == over.lines.size() && back.kept.size() == 1u);
}

// nightlights6 (Fable's review): the rectangles' table has a ceiling -- a file of large runs on many textures cannot
// grow it past kMaxWinTableTexels; the textures past it stay on the grid
TEST(window_table_ceiling) {
    WindowLooks looks;
    for (int k = 0; k < 1100; ++k) {   // (each: 1024 rectangles over the whole square, every one in all 64 cells: 64 a cell)
        WindowLook& l = looks["tex" + std::to_string(1000 + k)];
        l.has = LightLine::kWinRects;
        l.rects.assign(std::size_t(kMaxWinRects), {0.0f, 0.0f, 1.0f, 1.0f});
    }
    WindowTable t;
    add_window_rects(looks, t);
    CHECK(t.rect_count <= kMaxWinTableTexels && t.rect_dropped > 0 && t.rect_at.size() + std::size_t(t.rect_dropped) == looks.size());
    CHECK(t.rects.size() <= std::size_t(kMaxWinTableTexels + t.rect_width) * 4);
    b3gfx::DrawItem it;
    it.night_emissive = 4;
    window_tag(it, 4, "tex2099", looks, t);   // (the last, past the ceiling: the grid)
    CHECK(it.night_rect_count == 0);
}

// the owner's pick (the mask bake): a texture's pane grid finds, at every point, the same pane a search of all its
// rectangles finds (inside it; the nearest centre in texels where two overlap) -- read back from the table's bytes as
// emissive.frag reads them. Random panes, some overlapping, some tiny; then a crowded texture (every pane over the whole
// square): the largest grid, its crowded cells counted
TEST(window_grid_matches_search) {
    WindowLooks looks;
    WindowLook& l = looks["panes"];
    l.has = LightLine::kWinRects | LightLine::kWinSigns;
    std::uint32_t seed = 12345;
    const auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return float(seed >> 8) / float(1u << 24); };
    for (int k = 0; k < 300; ++k) {
        const float w = 0.005f + 0.08f * rnd() * rnd(), h = 0.005f + 0.08f * rnd() * rnd(), x = rnd() * (1 - w), y = rnd() * (1 - h);
        (k < 240 ? l.rects : l.signs).push_back({x, y, x + w, y + h});
    }
    WindowTable t;
    add_window_rects(looks, t);
    CHECK(t.rect_at.count("panes") == 1u && t.crowded_cells == 0);
    const int first = t.rect_at["panes"].first, nwin = int(l.rects.size()), n = nwin + int(l.signs.size());
    const auto pair = [&](int k) {
        const std::size_t a = std::size_t(k) * 4;
        return std::array<int, 2>{t.rects[a] << 8 | t.rects[a + 1], t.rects[a + 2] << 8 | t.rects[a + 3]};
    };
    const int g = pair(first)[0];
    CHECK(g >= 32 && g <= kMaxGrid);
    const auto rect = [&](int i) {
        const auto p0 = pair(first + 1 + 4 * g * g + 2 * i), p1 = pair(first + 1 + 4 * g * g + 2 * i + 1);
        return std::array<float, 4>{float(p0[0] & ~3) / 65535.0f, float(p0[1]) / 65535.0f, float(p1[0] & ~1) / 65535.0f, float(p1[1]) / 65535.0f};
    };
    const float ts = 256.0f;
    const auto pick = [&](float u, float v, int lo, int hi, const std::vector<int>& cand) {
        int best = -1;
        float bd = 0;
        for (int i : cand) {
            if (i < lo || i >= hi) continue;
            const auto r = rect(i);
            if (u < r[0] || u >= r[2] || v < r[1] || v >= r[3]) continue;
            const float d = std::hypot((u - 0.5f * (r[0] + r[2])) * ts, (v - 0.5f * (r[1] + r[3])) * ts);
            if (best < 0 || d < bd) { best = i; bd = d; }
        }
        return best;
    };
    std::vector<int> all_panes(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) all_panes[std::size_t(i)] = i;
    int differ = 0, hits = 0;
    for (int s2 = 0; s2 < 200000; ++s2) {
        const float u = rnd(), v = rnd();
        const int cx = std::clamp(int(u * float(g)), 0, g - 1), cy = std::clamp(int(v * float(g)), 0, g - 1);
        for (int side = 0; side < 2; ++side) {
            const int at = first + 1 + side * 2 * g * g + 2 * (cy * g + cx);
            const auto i0 = pair(at), i1 = pair(at + 1);
            std::vector<int> cand;
            for (int id : {i0[0], i0[1], i1[0], i1[1]}) if (id > 0) cand.push_back(id - 1);
            const int lo = side ? nwin : 0, hi = side ? n : nwin;
            const int a = pick(u, v, lo, hi, all_panes), b = pick(u, v, lo, hi, cand);
            differ += a != b;
            hits += a >= 0;
        }
    }
    CHECK(differ == 0 && hits > 1000);
    // crowded: 1024 windows and 1024 signs over the whole square
    WindowLooks crowd;
    WindowLook& c = crowd["crowded"];
    c.has = LightLine::kWinRects | LightLine::kWinSigns;
    c.rects.assign(std::size_t(kMaxWinRects), {0.0f, 0.0f, 1.0f, 1.0f});
    c.signs.assign(std::size_t(kMaxWinRects), {0.0f, 0.0f, 1.0f, 1.0f});
    WindowTable t2;
    add_window_rects(crowd, t2);
    const std::size_t a0 = std::size_t(t2.rect_at["crowded"].first) * 4;
    CHECK((t2.rects[a0] << 8 | t2.rects[a0 + 1]) == kMaxGrid && t2.crowded_cells == 2 * kMaxGrid * kMaxGrid);
}

// Fable's review (3, 5): a file's parsed size bounded -- a few generated / farglow lines, its lines and rectangles as a
// whole; the rest kept as written (an error line each)
TEST(lights_file_caps) {
    std::string a;
    for (int k = 0; k < 1000; ++k) a += "generated off\nfarglow near=0.5\n";
    LightsFile f;
    parse_lights(a, f);
    int gen = 0, far = 0;
    for (const LightLine& l : f.lines) { gen += l.op == LightLine::kGenerated; far += l.op == LightLine::kFarGlow; }
    CHECK(gen == kMaxGlobalLines && far == kMaxGlobalLines && f.kept.size() == 2000u - 2u * std::size_t(kMaxGlobalLines) && !f.errors.empty());
    std::string b;
    for (int k = 0; k < kMaxLinesPerKind; ++k) b += "remove lamp @" + std::to_string(k) + ",0,0\nremove flood @" + std::to_string(k) + ",0,0\n";
    b += "remove glow @1,2,3\n";
    LightsFile g;
    parse_lights(b, g);
    CHECK(g.lines.size() == std::size_t(kMaxLinesPerFile) && g.kept.size() == 1u);
    bool said = false;
    for (const std::string& e : g.errors) said = said || e.find("lines: the rest left out") != std::string::npos;
    CHECK(said);
    std::string rects;   // (1024 whole-square windows a line)
    for (int k = 0; k < 1024; ++k) rects += std::string(k ? ";" : "") + "0,0,1,1";
    std::string c;
    for (int k = 0; k < 200; ++k) c += "texture t" + std::to_string(k) + " = windows rects=" + rects + "\n";
    LightsFile h;
    parse_lights(c, h);
    CHECK(h.lines.size() == std::size_t(kMaxRectEntries / 1024) && h.kept.size() == 200u - std::size_t(kMaxRectEntries / 1024));
}

// Fable's review (4): a change or remove of a found light in a file that turns the generated lights off -- stale, not done
TEST(generated_off_stale_change) {
    LightsFile f;
    CHECK(parse_lights("generated lamps off\nchange lamp @0,8,0 gain=2\nremove lamp @10,8,0\n", f) && f.errors.empty());
    std::vector<NightStreet> lamps = {NightStreet{{0, 8, 0}, {1, 1, 1}, 8}, NightStreet{{10, 8, 0}, {1, 1, 1}, 8}};
    std::vector<NightBoard> boards;
    std::vector<NightGlow> glows;
    std::vector<NightStrip> strips;
    std::vector<NightRect> rects;
    LightsApplied r;
    apply_lights(f, "V1", lamps, boards, glows, strips, rects, &r);
    CHECK(lamps.empty() && r.changed == 0 && r.removed == 0 && r.generated_off == 2 && r.stale.size() == 2u);
    CHECK(!r.stale.empty() && r.stale[0].find("generated lights are off") != std::string::npos);
}

// nightlights6 (the owner's): `generated off` removes the found lights of those kinds, not a file's own; round trip
TEST(generated_off) {
    LightsFile f, g, h;
    CHECK(parse_lights("generated off\nadd lamp pos=1,2,3\n", f) && f.errors.empty() && f.lines.size() == 2u);
    CHECK(f.lines[0].op == LightLine::kGenerated && f.lines[0].gen_off == LightLine::kGenAll);
    CHECK(parse_lights(write_lights(f), g) && write_lights(g) == write_lights(f));
    CHECK(parse_lights("generated lamps,halos off only=V1\n", h) && h.errors.empty() && h.lines[0].gen_off == (LightLine::kGenLamps | LightLine::kGenHalos));
    CHECK(write_lights(h).find("generated lamps,halos off only=V1") != std::string::npos);
    LightsFile bad;
    parse_lights("generated on\ngenerated trees off\n", bad);
    CHECK(bad.errors.size() == 2u);
    std::vector<NightStreet> lamps(3, NightStreet{{0, 8, 0}, {1, 1, 1}, 8});
    lamps[2].manual = true;   // (an earlier file's: kept)
    std::vector<NightBoard> boards(2);
    std::vector<NightGlow> glows(4);
    std::vector<NightStrip> strips;
    std::vector<NightRect> rects;
    LightsApplied r;
    apply_lights(h, "V2", lamps, boards, glows, strips, rects, &r);   // (V1 only: nothing on V2)
    CHECK(lamps.size() == 3u && glows.size() == 4u && r.generated_off == 0);
    apply_lights(f, "V1", lamps, boards, glows, strips, rects, &r);
    CHECK(lamps.size() == 2u && boards.empty() && glows.empty() && r.generated_off == 8 && r.added == 1);
    CHECK(lamps[0].manual && lamps[1].manual);   // (the earlier file's and this file's own)
}

// headshape (the owner's: ATB_TollBooth's round lamp glowed a square): a head's shape as a window's -- ":e" / ":a" in the
// file, kept through the looks into the window table's flags; a plain head stays a rectangle, written as before
TEST(lamp_head_shapes) {
    LightsFile f, plain;
    CHECK(parse_lights("texture lampatlas = default heads=0.1,0.1,0.2,0.2:e;0.3,0.3,0.4,0.4;0.5,0.5,0.6,0.6:a\n", f) && f.errors.empty());
    CHECK(f.lines.size() == 1u && f.lines[0].lamp_heads.size() == 3u);
    CHECK(f.lines[0].lamp_head_shapes == std::vector<std::uint8_t>({kEllipseShape, kRectShape, kArchShape}));
    const std::string w = write_lights(f);
    CHECK(w.find("0.1000,0.1000,0.2000,0.2000:e") != std::string::npos && w.find("0.5000,0.5000,0.6000,0.6000:a") != std::string::npos);
    LightsFile g;
    CHECK(parse_lights(w, g) && write_lights(g) == w && g.lines[0].lamp_head_shapes == f.lines[0].lamp_head_shapes);
    CHECK(parse_lights("texture lampatlas = default heads=0.1,0.1,0.2,0.2;0.3,0.3,0.4,0.4\n", plain) && plain.lines[0].lamp_head_shapes.empty());
    CHECK(write_lights(plain).find(':') == std::string::npos || write_lights(plain).find("0.2000:") == std::string::npos);
    WindowLooks a, b;
    apply_window_looks(f, "V1", a);
    apply_window_looks(plain, "V1", b);
    CHECK(a["lampatlas"].lamp_head_shapes == f.lines[0].lamp_head_shapes && b["lampatlas"].lamp_head_shapes.empty());
    // (the table: the same layout, the ellipse's and the arch's flags in their rectangles; a plain head as before)
    LightsFile e1, r1;
    CHECK(parse_lights("texture lampatlas = default heads=0.1,0.1,0.2,0.2:e\n", e1) && parse_lights("texture lampatlas = default heads=0.1,0.1,0.2,0.2\n", r1));
    WindowLooks le, lr;
    apply_window_looks(e1, "V1", le);
    apply_window_looks(r1, "V1", lr);
    WindowTable te, tr;
    add_window_rects(le, te);
    add_window_rects(lr, tr);
    CHECK(te.rects.size() == tr.rects.size() && te.rects != tr.rects && te.sign_count["lampatlas"] == 1 && tr.sign_count["lampatlas"] == 1);
    std::size_t diff = 0;
    for (std::size_t k = 0; k < te.rects.size(); ++k)
        if (te.rects[k] != tr.rects[k]) { ++diff; CHECK((te.rects[k] ^ tr.rects[k]) == 1); }   // (u0's low bits: the shape, 1)
    CHECK(diff >= 1u);
}

// beamface (the owner's AS floodlight hoods shining up at the signs: the lens and the housing's underside share the
// texels): a beam head aimed up or down marks its rectangle's faces (v0's low bits: 1 up, 2 down); a globe or a manual
// aim none -- the table otherwise the same
TEST(beam_head_faces) {
    const auto table = [](const char* line) {
        LightsFile f;
        CHECK(parse_lights(line, f) && f.errors.empty());
        WindowLooks lk;
        apply_window_looks(f, "V1", lk);
        WindowTable t;
        add_window_rects(lk, t);
        return t.rects;
    };
    const auto globe = table("texture hood = default heads=0.1,0.1,0.2,0.2\n");
    const auto up = table("texture hood = default heads=0.1,0.1,0.2,0.2 light=beam aim=up\n");
    const auto down = table("texture hood = default heads=0.1,0.1,0.2,0.2 light=beam\n");
    const auto manual = table("texture hood = default heads=0.1,0.1,0.2,0.2 light=beam aim=manual\n");
    const auto gup = table("texture hood = default heads=0.1,0.1,0.2,0.2 aim=up\n");
    CHECK(globe.size() == up.size() && up.size() == down.size() && manual == globe && gup == globe);
    std::size_t du = 0, dd = 0;
    for (std::size_t k = 0; k < globe.size() && k < up.size() && k < down.size(); ++k) {
        if (globe[k] != up[k]) { ++du; CHECK((globe[k] ^ up[k]) == 1); }
        if (globe[k] != down[k]) { ++dd; CHECK((globe[k] ^ down[k]) == 2); }
    }
    CHECK(du >= 1u && dd >= 1u);
}

// beamaim (the owner's AS sign floodlights): a beam aimed up aims at the nearest point of a board above it (a large
// face turned to it, within kBoardReach); without one, straight up; a globe aimed up and a beam aimed down as before
TEST(beam_aims_at_the_board) {
    b3asset::Model m;
    b3asset::Texture hood, sign;
    hood.name = "hood";
    sign.name = "sign";
    m.textures = {hood, sign};
    // the hood: a 0.4 m box at 8 m, its UVs in the head's square
    {
        const std::uint32_t b = 0;
        for (int k = 0; k < 8; ++k) {
            b3asset::Vertex v{};
            v.pos[0] = (k & 1) ? 0.2f : -0.2f; v.pos[1] = (k & 2) ? 8.4f : 8.0f; v.pos[2] = (k & 4) ? 0.2f : -0.2f;
            v.uv[0] = 0.3f + ((k & 1) ? 0.01f : 0); v.uv[1] = 0.3f + ((k & 4) ? 0.01f : 0);
            m.vertices.push_back(v);
        }
        const std::uint32_t f[12][3] = {{0, 1, 3}, {0, 3, 2}, {4, 6, 7}, {4, 7, 5}, {0, 4, 5}, {0, 5, 1},
                                        {2, 3, 7}, {2, 7, 6}, {0, 2, 6}, {0, 6, 4}, {1, 5, 7}, {1, 7, 3}};
        for (const auto& tr : f) for (std::uint32_t i : tr) m.indices.push_back(b + i);
    }
    b3asset::DrawRange dh;
    dh.texture = 0;
    dh.index_count = std::uint32_t(m.indices.size());
    // the board: a 6 x 4 m upright quad 1.5 m behind the hood (z), from 9 m up
    const std::uint32_t b = std::uint32_t(m.vertices.size());
    const float c[4][3] = {{-3, 9, 1.5f}, {3, 9, 1.5f}, {3, 13, 1.5f}, {-3, 13, 1.5f}};
    for (const auto& q : c) { b3asset::Vertex v{}; for (int k = 0; k < 3; ++k) v.pos[k] = q[k]; m.vertices.push_back(v); }
    b3asset::DrawRange ds;
    ds.texture = 1;
    ds.first_index = std::uint32_t(m.indices.size());
    for (std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) m.indices.push_back(b + i);
    ds.index_count = 6;
    m.draws = {dh, ds};
    const auto lamp = [&](const char* line) {
        LightsFile f;
        CHECK(parse_lights(line, f) && f.errors.empty());
        std::vector<NightStreet> l;
        build_head_lamps(m, "AS", "TRACKS/AS/X_V1", lamp_heads({&f}, "V1"), l);
        CHECK(l.size() == 1u);
        return l.empty() ? NightStreet{} : l[0];
    };
    const NightStreet up = lamp("texture hood = default heads=0.25,0.25,0.4,0.4 light=beam aim=up\n");
    CHECK(up.dir[2] > 0.3f && up.dir[1] > 0.3f && std::fabs(up.dir[0]) < 0.05f);   // (up and back, at the board)
    const NightStreet globe = lamp("texture hood = default heads=0.25,0.25,0.4,0.4 aim=up\n");
    CHECK(globe.dir[1] > 0.999f);
    const NightStreet down = lamp("texture hood = default heads=0.25,0.25,0.4,0.4 light=beam\n");
    CHECK(down.dir[1] < -0.999f);
    // (no board within reach: straight up)
    for (std::uint32_t i = b; i < b + 4; ++i) m.vertices[i].pos[2] += 20.0f;
    const NightStreet none = lamp("texture hood = default heads=0.25,0.25,0.4,0.4 light=beam aim=up\n");
    CHECK(none.dir[1] > 0.999f);
}

// flathead (the owner's EU/C2 petrol station: round ceiling lamps painted on the canopy's one big face): a head square
// no triangle's middle falls in gets a lamp where its UV centre lies on each face (each repeat), out from the face and
// aimed down from a ceiling, its footprint lit; a square with faces of its own, an add-on square and the port's own
// scan are as before
// paintfit (the owner's AS/C2 HK_Midparking2, a car park ceiling's painted tubes: 2 rects, 0 lamps): a square holding a
// big tiled face's middle by chance still gets its painted lamps on every repeat; a small face whose UVs wrap round a
// fixture still counts as the square's own
TEST(paint_fit_large_face_middle) {
    float sq[4] = {0.2f, 0.2f, 0.3f, 0.3f};
    CHECK(head_face_fits(sq, 0.22f, 0.28f, 0.21f, 0.29f));    // inside
    CHECK(head_face_fits(sq, 0.16f, 0.34f, 0.16f, 0.34f));    // within half its size each way
    CHECK(!head_face_fits(sq, 0.0f, 1.0f, 0.2f, 0.3f));       // a face across the texture
    b3asset::Model m;
    b3asset::Texture t;
    t.name = "parking";
    m.textures = {t};
    // the 10 x 10 m ceiling at 5 m, UV 0..2 (two triangles, their middles at (0.667, 0.333) and (0.333, 0.667) wrapped)
    const float c[4][3] = {{0, 5, 0}, {0, 5, 10}, {10, 5, 10}, {10, 5, 0}};
    const float uv[4][2] = {{0, 0}, {0, 2}, {2, 2}, {2, 0}};
    for (int k = 0; k < 4; ++k) {
        b3asset::Vertex v{};
        for (int q = 0; q < 3; ++q) v.pos[q] = c[k][q];
        v.uv[0] = uv[k][0]; v.uv[1] = uv[k][1];
        m.vertices.push_back(v);
    }
    for (std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) m.indices.push_back(i);
    b3asset::DrawRange d;
    d.texture = 0;
    d.index_count = std::uint32_t(m.indices.size());
    m.draws = {d};
    // two tube squares; the first holds the first triangle's middle (0.667, 0.333)
    LightsFile f;
    CHECK(parse_lights("texture parking = default heads=0.55,0.3,0.75,0.36;0.55,0.7,0.75,0.76\n", f) && f.errors.empty());
    std::vector<NightStreet> lamps;
    std::map<std::string, int> per;
    std::set<std::array<int, 3>> cells;
    build_head_lamps(m, "AS", "TRACKS/AS/X_V1", lamp_heads({&f}, "V1"), lamps, &per, &cells);
    CHECK(per["parking"] == 8);   // (both squares, each of the 4 repeats: before paintfit the first square made none: 4)
    int first = 0;
    for (const NightStreet& l : lamps)
        if (std::fabs(std::fmod(l.pos[2], 5.0f) - 1.65f) < 0.01f) ++first;   // (v 0.33 of a 5 m repeat)
    CHECK(first == 4);
    CHECK(!cells.empty());
    // a small face of the square's own (0.4 m, its UVs wrapped round a post: u 0.6 .. 1.6) far off: the square has faces
    // of its own again, as before paintfit (its painted lamps not made; the second square's are)
    {
        const std::uint32_t b = std::uint32_t(m.vertices.size());
        const float p3[3][3] = {{40, 1, 0}, {40.4f, 1, 0}, {40, 1.4f, 0}};
        const float u3[3][2] = {{0.35f, 0.32f}, {1.35f, 0.32f}, {0.35f, 0.35f}};   // (u 0.35 .. 1.35, its middle 0.683: in the square)
        for (int k = 0; k < 3; ++k) {
            b3asset::Vertex v{};
            for (int q = 0; q < 3; ++q) v.pos[q] = p3[k][q];
            v.uv[0] = u3[k][0]; v.uv[1] = u3[k][1];
            m.vertices.push_back(v);
        }
        for (std::uint32_t i : {0u, 1u, 2u}) m.indices.push_back(b + i);
        m.draws[0].index_count = std::uint32_t(m.indices.size());
    }
    build_head_lamps(m, "AS", "TRACKS/AS/X_V1", lamp_heads({&f}, "V1"), lamps, &per, &cells);
    CHECK(per["parking"] == 4);   // (the small face: the first square's own -- under kHeadPaintFace -- so only the second's)
}

// painttube: tubes painted on a large ceiling: their glow's cells (a state of their own) where the squares show -- the
// strips, every repeat -- not the faces' whole boxes, and none as fixture cells
TEST(painted_tube_cells) {
    b3asset::Model m;
    b3asset::Texture t;
    t.name = "parking";
    m.textures = {t};
    const float c[4][3] = {{0, 5, 0}, {0, 5, 10}, {10, 5, 10}, {10, 5, 0}};
    const float uv[4][2] = {{0, 0}, {0, 2}, {2, 2}, {2, 0}};
    for (int k = 0; k < 4; ++k) {
        b3asset::Vertex v{};
        for (int q = 0; q < 3; ++q) v.pos[q] = c[k][q];
        v.uv[0] = uv[k][0]; v.uv[1] = uv[k][1];
        m.vertices.push_back(v);
    }
    for (std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) m.indices.push_back(i);
    b3asset::DrawRange d;
    d.texture = 0;
    d.index_count = std::uint32_t(m.indices.size());
    m.draws = {d};
    for (const char* line : {"texture parking = default heads=0.55,0.3,0.75,0.36;0.55,0.7,0.75,0.76\n",
                             "texture parking = default heads=0.55,0.3,0.75,0.36;0.55,0.7,0.75,0.76 lamps=painted\n"}) {
        LightsFile f;
        CHECK(parse_lights(line, f) && f.errors.empty());
        std::vector<NightStreet> lamps;
        std::map<std::string, int> per;
        std::set<std::array<int, 3>> cells, painted;
        build_head_lamps(m, "AS", "TRACKS/AS/X_V1", lamp_heads({&f}, "V1"), lamps, &per, &cells, &painted);
        CHECK(per["parking"] == 8);
        CHECK(cells.empty());   // (no face of their own: no fixture cells, no 10 m boxes)
        CHECK(!painted.empty());
        // the strips: z (the ceiling's v, 5 m a repeat) in 1.5..1.8, 3.5..3.8, 6.5..6.8, 8.5..8.8; x (u) 2.75..3.75, 7.75..8.75
        bool inside = true;
        for (const auto& e : painted) {
            const float z0 = float(e[2]) * kPaintCell, x0 = float(e[0]) * kPaintCell;
            bool zin = false, xin = false;
            for (float s0 : {1.5f, 3.5f, 6.5f, 8.5f}) zin = zin || (z0 + kPaintCell > s0 - kPaintCellPad && z0 < s0 + 0.3f + kPaintCellPad);
            for (float s0 : {2.75f, 7.75f}) xin = xin || (x0 + kPaintCell > s0 - kPaintCellPad && x0 < s0 + 1.0f + kPaintCellPad);
            inside = inside && zin && xin && (e[1] == 9 || e[1] == 10);   // (the ceiling at 5 m, kPaintCell 0.5)
        }
        CHECK(inside);
        // the middle of every strip lit (each repeat, both squares)
        for (float z : {1.65f, 3.65f, 6.65f, 8.65f})
            for (float x : {3.25f, 8.25f}) CHECK(painted.count({int(std::floor(x / kPaintCell)), 10, int(std::floor(z / kPaintCell))}) == 1);
        // the table: a state of their own, keyed apart from the fixtures' cells (face 1)
        WindowTable table;
        add_head_cells(painted, table, kHeadPaintedState);
        CHECK(table.dropped == 0);
        // the same cell as a fixture's (face 0) and a painted one (face 1): two keys, each its state
        std::set<std::array<int, 3>> one{*painted.begin()};
        WindowTable both;
        add_head_cells(one, both, kHeadPaintedState);
        add_head_cells(one, both);
        int states[5] = {};
        for (int k = 0; k < both.slots; ++k)
            if (both.vals[std::size_t(k) * 4 + 3]) ++states[std::min<int>(both.vals[std::size_t(k) * 4], 4)];
        CHECK(states[kHeadState] == 1 && states[kHeadPaintedState] == 1);
    }
}

TEST(flat_lamp_heads) {
    b3asset::Model m;
    b3asset::Texture t;
    t.name = "canopy";
    m.textures = {t};
    // a 10 x 10 m ceiling at 5 m, its texture twice across each way (UV 0..2), wound so its normal points up
    const float c[4][3] = {{0, 5, 0}, {0, 5, 10}, {10, 5, 10}, {10, 5, 0}};
    const float uv[4][2] = {{0, 0}, {0, 2}, {2, 2}, {2, 0}};
    for (int k = 0; k < 4; ++k) {
        b3asset::Vertex v{};
        for (int q = 0; q < 3; ++q) v.pos[q] = c[k][q];
        v.uv[0] = uv[k][0]; v.uv[1] = uv[k][1];
        m.vertices.push_back(v);
    }
    for (std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) m.indices.push_back(i);
    // a lamp with faces of its own elsewhere on the texture: a 0.5 m box-ish quad 20 m away, its UVs in the second square
    {
        const std::uint32_t b = std::uint32_t(m.vertices.size());
        const float q4[4][2] = {{0, 0}, {0.5f, 0}, {0.5f, 0.5f}, {0, 0.5f}};
        for (int k = 0; k < 4; ++k) {
            b3asset::Vertex v{};
            v.pos[0] = 30 + q4[k][0]; v.pos[1] = 6; v.pos[2] = q4[k][1];
            v.uv[0] = 0.81f + q4[k][0] * 0.02f; v.uv[1] = 0.81f + q4[k][1] * 0.02f;
            m.vertices.push_back(v);
        }
        for (std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) m.indices.push_back(b + i);
    }
    b3asset::DrawRange d;
    d.texture = 0;
    d.index_count = std::uint32_t(m.indices.size());
    m.draws = {d};
    LightsFile f;
    CHECK(parse_lights("texture canopy = default heads=0.2,0.2,0.3,0.3:e;0.8,0.8,0.85,0.85\n", f) && f.errors.empty());
    std::vector<NightStreet> lamps;
    std::map<std::string, int> per;
    std::set<std::array<int, 3>> cells;
    build_head_lamps(m, "EU", "TRACKS/EU/X_V1", lamp_heads({&f}, "V1"), lamps, &per, &cells);
    // (four painted: the texture twice each way; the second square has faces of its own -- a flat one, so the lampsign3 rule
    // leaves it no lamp -- and gets no painted ones)
    CHECK(per["canopy"] == 4);
    int painted = 0;
    for (const NightStreet& l : lamps) {
        if (l.pos[0] > 20) continue;
        ++painted;
        // (at u, v = 0.25 / 1.25 of 2 over 10 m: 1.25 m / 6.25 m; 0.1 m under the ceiling, aimed down, its footprint 0.5 m)
        const bool at = (std::fabs(l.pos[0] - 1.25f) < 0.01f || std::fabs(l.pos[0] - 6.25f) < 0.01f) &&
                        (std::fabs(l.pos[2] - 1.25f) < 0.01f || std::fabs(l.pos[2] - 6.25f) < 0.01f);
        CHECK(at && std::fabs(l.pos[1] - (5.0f - kFlatHeadOut)) < 1e-3f && l.dir[1] < -0.99f && l.manual);
        CHECK(std::fabs(l.lens[0] - 0.5f) < 0.01f && std::fabs(l.lens[1] - 0.5f) < 0.01f);
    }
    CHECK(painted == 4 && lamps.size() == 4u);
    const auto cell = [](float x, float y, float z) { return std::array<int, 3>{int(std::floor(x / kHeadCell)), int(std::floor(y / kHeadCell)), int(std::floor(z / kHeadCell))}; };
    CHECK(cells.count(cell(1.25f, 5.0f, 1.25f)) && cells.count(cell(6.25f, 5.0f, 6.25f)) && !cells.count(cell(3.75f, 5.0f, 3.75f)));
    // (an add-on square -- the third -- painted: no lamp; the port's own scan, build_lamps without flat heads: none)
    LightsFile f3;
    CHECK(parse_lights("texture canopy = default heads=0.6,0.6,0.65,0.65;0.8,0.8,0.85,0.85;0.24,0.24,0.26,0.26\n", f3) && f3.errors.empty());
    build_head_lamps(m, "EU", "TRACKS/EU/X_V1", lamp_heads({&f3}, "V1"), lamps, &per);
    CHECK(per["canopy"] == 4);   // (the first square painted: 4; the second its own faces: none; the third an add-on: none)
    for (const NightStreet& l : lamps) CHECK(std::fabs(std::fmod(l.pos[0], 5.0f) - 3.125f) < 0.01f);
    // (painted, the owner's R_tunnel2 / R_tunnel_A: a square with a face of its own gets painted lamps only with
    // lamps=painted -- and then its own face glows but makes no lamp; the key read and written back)
    LightsFile pf, pn;
    CHECK(parse_lights("texture canopy = default heads=0.8,0.8,0.85,0.85\n", pn) && pn.errors.empty() && !pn.lines[0].lamp_painted);
    CHECK(parse_lights("texture canopy = default heads=0.8,0.8,0.85,0.85 lamps=painted\n", pf) && pf.errors.empty() && pf.lines[0].lamp_painted);
    CHECK(write_lights(pf).find("lamps=painted") != std::string::npos && write_lights(pn).find("lamps=") == std::string::npos);
    LightsFile pbad;
    parse_lights("texture canopy = default heads=0.8,0.8,0.85,0.85 lamps=sometimes\n", pbad);
    CHECK(pbad.errors.size() == 1u);
    build_head_lamps(m, "EU", "TRACKS/EU/X_V1", lamp_heads({&pn}, "V1"), lamps, &per);
    CHECK(per["canopy"] == 1);   // (its own face's lamp alone)
    std::set<std::array<int, 3>> pc;
    build_head_lamps(m, "EU", "TRACKS/EU/X_V1", lamp_heads({&pf}, "V1"), lamps, &per, &pc);
    CHECK(per["canopy"] == 4);   // (the four painted on the ceiling; its own face's lamp gone)
    CHECK(pc.count(cell(30.2f, 6.0f, 0.2f)));   // (its own face still glows)
    int painted2 = 0;
    for (const NightStreet& l : lamps) painted2 += std::fabs(l.pos[1] - (5.0f - kFlatHeadOut)) < 1e-3f ? 1 : 0;
    CHECK(painted2 == 4);
    std::vector<NightLampName> names = {NightLampName{"canopy", 1, NightLampName::kHead}};
    const float r[4] = {0.2f, 0.2f, 0.3f, 0.3f};
    std::memcpy(names[0].uv, r, sizeof r);
    std::vector<NightStreet> own;
    build_lamps(m, "EU", "TRACKS/EU/X_V1", false, own, &names);
    CHECK(own.empty());
}

// headfoot (the owner's US/C1 WF_OrnateLamp1: the ring at the post's foot takes the globes' spot of the texture): a piece
// of a post more than kFootDrop below its highest piece neither glows nor places the lamp; pieces at the head's height
// (three globes) and a low piece on its own post stay
TEST(lamp_head_foot) {
    b3asset::Model m;
    b3asset::Texture t;
    t.name = "ornate";
    m.textures = {t};
    const auto box = [&](float x, float y, float z, float s) {   // (a small box, its UVs in the head's square)
        const std::uint32_t b = std::uint32_t(m.vertices.size());
        for (int k = 0; k < 8; ++k) {
            b3asset::Vertex v{};
            v.pos[0] = x + ((k & 1) ? s : 0); v.pos[1] = y + ((k & 2) ? s : 0); v.pos[2] = z + ((k & 4) ? s : 0);
            v.uv[0] = 0.3f + ((k & 1) ? 0.01f : 0); v.uv[1] = 0.3f + ((k & 4) ? 0.01f : 0);
            m.vertices.push_back(v);
        }
        const std::uint32_t f[12][3] = {{0, 1, 3}, {0, 3, 2}, {4, 6, 7}, {4, 7, 5}, {0, 4, 5}, {0, 5, 1},
                                        {2, 3, 7}, {2, 7, 6}, {0, 2, 6}, {0, 6, 4}, {1, 5, 7}, {1, 7, 3}};
        for (const auto& tr : f) for (std::uint32_t i : tr) m.indices.push_back(b + i);
    };
    box(0.0f, 8.0f, 0.0f, 0.4f);    // the post's three globes, 0.5 m apart, apart from each other
    box(0.5f, 8.0f, 0.0f, 0.4f);
    box(-0.5f, 8.0f, 0.0f, 0.4f);
    box(0.0f, 0.2f, 0.0f, 0.4f);    // its foot, under them
    box(30.0f, 0.2f, 0.0f, 0.4f);   // a low lamp on a post of its own
    b3asset::DrawRange d;
    d.texture = 0;
    d.index_count = std::uint32_t(m.indices.size());
    m.draws = {d};
    LightsFile f;
    CHECK(parse_lights("texture ornate = default heads=0.25,0.25,0.4,0.4\n", f) && f.errors.empty());
    std::vector<NightStreet> lamps;
    std::map<std::string, int> per;
    std::set<std::array<int, 3>> cells;
    build_head_lamps(m, "US", "TRACKS/US/X_V1", lamp_heads({&f}, "V1"), lamps, &per, &cells);
    CHECK(per["ornate"] == 2 && lamps.size() == 2u);
    for (const NightStreet& l : lamps) {
        if (l.pos[0] > 20) CHECK(l.pos[1] < 0.2f && l.pos[1] > 0.0f);   // (the low post's own: kept)
        else CHECK(l.pos[1] > 7.5f && l.pos[1] < 8.0f);                // (under the globes, not under the foot)
    }
    const auto cell = [](float x, float y, float z) { return std::array<int, 3>{int(std::floor(x / kHeadCell)), int(std::floor(y / kHeadCell)), int(std::floor(z / kHeadCell))}; };
    CHECK(cells.count(cell(0.2f, 8.2f, 0.2f)) && cells.count(cell(0.7f, 8.2f, 0.2f)) && cells.count(cell(-0.3f, 8.2f, 0.2f)));
    CHECK(!cells.count(cell(0.2f, 0.4f, 0.2f)) && cells.count(cell(30.2f, 0.4f, 0.2f)));
}

// nightlights6 (the region rule): a texture's head rect -- each separate piece of geometry in it one lamp, the file's
// own, its glow by light=; the parts outside the rect (an arm, a sign on the same atlas) none
TEST(lamp_heads_region_rule) {
    b3asset::Model m;
    b3asset::Texture t;
    t.name = "postatlas";
    m.textures = {t};
    const auto quad = [&](float x, float y, float z, float u0, float v0) {   // (a 0.5 m square, its UVs a small square)
        const std::uint32_t b = std::uint32_t(m.vertices.size());
        const float c[4][2] = {{0, 0}, {0.5f, 0}, {0.5f, 0.5f}, {0, 0.5f}};
        for (int k = 0; k < 4; ++k) {
            b3asset::Vertex v{};
            v.pos[0] = x + c[k][0]; v.pos[1] = y; v.pos[2] = z + c[k][1];
            v.uv[0] = u0 + c[k][0] * 0.02f; v.uv[1] = v0 + c[k][1] * 0.02f;
            m.vertices.push_back(v);
        }
        for (std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) m.indices.push_back(b + i);
    };
    quad(0, 8, 0, 0.30f, 0.30f);     // head 1 (in the rect)
    quad(20, 8, 0, 0.30f, 0.30f);    // head 2, 20 m away
    quad(40, 6, 0, 0.70f, 0.70f);    // the arm / a sign (outside the rect)
    quad(0, 0, 0, 0.70f, 0.70f);     // the pole's foot under head 1
    b3asset::DrawRange d;
    d.texture = 0;
    d.first_index = 0;
    d.index_count = std::uint32_t(m.indices.size());
    m.draws = {d};
    LightsFile f;
    CHECK(parse_lights("texture postatlas = default heads=0.25,0.25,0.4,0.4 light=beam lampcolour=sodium\n", f) && f.errors.empty());
    CHECK(f.lines.size() == 1u && f.lines[0].lamp_heads.size() == 1u && f.lines[0].lamp_light == 1 && (f.lines[0].has & LightLine::kLampColour));
    LightsFile g;
    CHECK(parse_lights(write_lights(f), g) && write_lights(g) == write_lights(f));
    const LampHeads heads = lamp_heads({&f}, "V1");
    CHECK(heads.lines.size() == 1u);
    std::vector<NightStreet> lamps;
    std::map<std::string, int> per;
    build_head_lamps(m, "US", "TRACKS/US/X_V1", heads, lamps, &per);
    CHECK(lamps.size() == 2u && per["postatlas"] == 2);
    // (nightwin2: no ball; a square pool in the head's footprint, a beam's narrower spread)
    for (const NightStreet& l : lamps) CHECK(l.manual && !l.glow && l.pos[1] < 8.0f && l.colour[1] < 0.8f && l.square == 2 && l.lens[0] > 0.0f && l.lens[1] > 0.0f);
    // (nightwin2: the head's rect glows as a lamp: a sign flagged a lamp in the window table, its draw's tint the colour)
    WindowLooks hl;
    apply_window_looks(f, "V1", hl);
    WindowTable ht;
    add_window_rects(hl, ht);
    CHECK(ht.sign_count["postatlas"] == 1 && ht.rect_at["postatlas"].second == 0 && hl["postatlas"].lamp_rgb[1] < 0.8f);
    // (lampsign: the square glows where the heads' faces are alone -- their cells keyed in the table, a sign sharing the
    // texture elsewhere none; the table's other keys kept)
    std::set<std::array<int, 3>> cells;
    build_head_lamps(m, "US", "TRACKS/US/X_V1", heads, lamps, &per, &cells);
    const auto cell = [](float x, float y, float z) { return std::array<int, 3>{int(std::floor(x / kHeadCell)), int(std::floor(y / kHeadCell)), int(std::floor(z / kHeadCell))}; };
    CHECK(cells.count(cell(0.1f, 8, 0.1f)) && cells.count(cell(20.1f, 8, 0.1f)) && !cells.count(cell(40.1f, 6, 0.1f)) && !cells.count(cell(0.1f, 0, 0.1f)));
    const auto has = [](const WindowTable& t, std::uint32_t key, int v) {
        for (int p = 0; p < 16; ++p) {
            const std::size_t s2 = std::size_t((key + std::uint32_t(p)) & std::uint32_t(t.slots - 1));
            const std::uint8_t* k = &t.keys[s2 * 4];
            const std::uint32_t kk = std::uint32_t(k[0]) | std::uint32_t(k[1]) << 8 | std::uint32_t(k[2]) << 16 | std::uint32_t(k[3]) << 24;
            if (kk == key) return t.vals[s2 * 4] == v;
            if (!kk) return false;
        }
        return false;
    };
    LightsFile cf;
    CHECK(parse_lights("cells winatlas block=1,2,3 face=N at=4,5 size=1,1 bits=02\n", cf));
    WindowTable ct;
    build_window_table({&cf}, "V1", ct);
    const std::uint32_t wk = window_key(1, 1, 2, 3, 0, 4, 5);
    const bool had = ct.slots > 0 && has(ct, wk, 2);
    CHECK(had);
    add_head_cells(cells, ct);
    CHECK(ct.slots >= 256 && has(ct, window_key(kHeadWin, cell(0.1f, 8, 0.1f)[0], cell(0.1f, 8, 0.1f)[1], cell(0.1f, 8, 0.1f)[2], 0, 0, 0), kHeadState)
          && !has(ct, window_key(kHeadWin, cell(40.1f, 6, 0.1f)[0], cell(40.1f, 6, 0.1f)[1], cell(40.1f, 6, 0.1f)[2], 0, 0, 0), kHeadState));
    CHECK(!had || has(ct, wk, 2));
    // (lampsign2: two squares -- the lens 0.30 and a strip 0.60 the arm shares: a head where they touch (x 0); the arm
    // joined to it, the strip alone there, no lamp and no glow; elsewhere the strip alone a lamp as a box, not flat)
    {
        b3asset::Model m2 = m;
        m2.vertices.clear();
        m2.indices.clear();
        const auto q2 = [&](float x, float y, float u0, bool box = false) {   // (box: a side too, so 0.5 m every way)
            for (int side = 0; side < (box ? 2 : 1); ++side) {
                const std::uint32_t b = std::uint32_t(m2.vertices.size());
                const float c[4][2] = {{0, 0}, {0.5f, 0}, {0.5f, 0.5f}, {0, 0.5f}};
                for (int k = 0; k < 4; ++k) {
                    b3asset::Vertex v{};
                    v.pos[0] = x + c[k][0]; v.pos[1] = side ? y + c[k][1] : y; v.pos[2] = side ? 0.0f : c[k][1];
                    v.uv[0] = u0 + c[k][0] * 0.02f; v.uv[1] = u0 + c[k][1] * 0.02f;
                    m2.vertices.push_back(v);
                }
                for (std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) m2.indices.push_back(b + i);
            }
        };
        q2(0, 8, 0.30f);      // the lens
        q2(0.5f, 8, 0.60f);   // the head's side (the strip), touching it
        for (float x = 1.0f; x < 4.2f; x += 0.5f) q2(x, 8, 0.60f);   // the arm (the strip), a chain of faces back from the head
        q2(20, 8, 0.60f);     // the strip alone elsewhere, flat (a banner's rod): not a lamp
        q2(40, 8, 0.60f, true);   // the strip alone, a box (a head of the strip alone): a lamp
        m2.draws[0].index_count = std::uint32_t(m2.indices.size());
        LightsFile f2;
        CHECK(parse_lights("texture postatlas = default heads=0.25,0.25,0.4,0.4;0.55,0.55,0.7,0.7\n", f2) && f2.errors.empty());
        const LampHeads h2 = lamp_heads({&f2}, "V1");
        std::vector<NightStreet> l2;
        std::set<std::array<int, 3>> c2;
        build_head_lamps(m2, "US", "TRACKS/US/X_V1", h2, l2, nullptr, &c2);
        CHECK(l2.size() == 2u && std::min(l2[0].pos[0], l2[1].pos[0]) < 1.5f && std::max(l2[0].pos[0], l2[1].pos[0]) > 39.0f);
        CHECK(c2.count(cell(0.6f, 8, 0.1f)) && !c2.count(cell(3.1f, 8, 0.1f)) && !c2.count(cell(20.1f, 8, 0.1f)) && c2.count(cell(40.1f, 8, 0.1f)));
        // (lampsign5: a third square, small beside the first two (tunnelpanel), is an add-on -- the piece under the head (x
        // -0.5, touching the lens) glows; the same spot on a pole's foot (x 60.5, touching a flat strip the first two
        // drop) neither glows nor makes a lamp)
        q2(-0.5f, 8, 0.80f);
        q2(60, 8, 0.60f);
        q2(60.5f, 8, 0.80f);
        m2.draws[0].index_count = std::uint32_t(m2.indices.size());
        LightsFile f3;
        CHECK(parse_lights("texture postatlas = default heads=0.25,0.25,0.4,0.4;0.55,0.55,0.7,0.7;0.79,0.79,0.84,0.84\n", f3) && f3.errors.empty());
        c2.clear();
        build_head_lamps(m2, "US", "TRACKS/US/X_V1", lamp_heads({&f3}, "V1"), l2, nullptr, &c2);
        CHECK(l2.size() == 2u && c2.count(cell(-0.4f, 8, 0.1f)) && !c2.count(cell(60.6f, 8, 0.1f)) && !c2.count(cell(60.9f, 8, 0.1f)));
        // (tunnelpanel: a third square as large as the first two is a head of its own -- the owner's tunnel panels -- so the
        // pole's foot spot drawn that large is a lamp: one more, and it glows)
        LightsFile f4;
        CHECK(parse_lights("texture postatlas = default heads=0.25,0.25,0.4,0.4;0.55,0.55,0.7,0.7;0.75,0.75,0.9,0.9\n", f4) && f4.errors.empty());
        c2.clear();
        build_head_lamps(m2, "US", "TRACKS/US/X_V1", lamp_heads({&f4}, "V1"), l2, nullptr, &c2);
        CHECK(l2.size() == 3u && c2.count(cell(60.6f, 8, 0.1f)));
        // (squares that never meet -- a billboard's two lamps: each its own lamp, glowing whole)
        m2.vertices.clear();
        m2.indices.clear();
        q2(0, 8, 0.30f, true);
        q2(20, 8, 0.60f, true);
        m2.draws[0].index_count = std::uint32_t(m2.indices.size());
        c2.clear();
        build_head_lamps(m2, "US", "TRACKS/US/X_V1", h2, l2, nullptr, &c2);
        CHECK(l2.size() == 2u && c2.count(cell(0.1f, 8, 0.1f)) && c2.count(cell(20.1f, 8, 0.1f)));
    }
    // (generated off keeps them; heads=none in a later file: the port's own scan again)
    LightsFile off, none;
    parse_lights("generated off\n", off);
    std::vector<NightBoard> boards;
    std::vector<NightGlow> glows;
    std::vector<NightStrip> strips;
    std::vector<NightRect> rects;
    apply_lights(off, "V1", lamps, boards, glows, strips, rects, nullptr);
    CHECK(lamps.size() == 2u);
    parse_lights("texture postatlas = default heads=none\n", none);
    CHECK(lamp_heads({&f, &none}, "V1").lines.empty());
    // aim=up: on top of each piece, aiming up; aim=manual: down (each aimed by its own change line); round trip
    LightsFile up, man;
    CHECK(parse_lights("texture postatlas = default heads=0.25,0.25,0.4,0.4 aim=up\n", up) && up.errors.empty() && up.lines[0].lamp_aim == 1);
    CHECK(write_lights(up).find(" aim=up") != std::string::npos);
    std::vector<NightStreet> ul;
    build_head_lamps(m, "US", "TRACKS/US/X_V1", lamp_heads({&up}, "V1"), ul, nullptr);
    CHECK(ul.size() == 2u && ul[0].dir[1] > 0.99f && ul[0].pos[1] > 8.0f && !ul[0].glow && ul[0].square == 1);
    CHECK(parse_lights("texture postatlas = default heads=0.25,0.25,0.4,0.4 aim=manual\n", man) && man.lines[0].lamp_aim == 2);
    LightsFile bad;
    parse_lights("texture postatlas = default heads=0.25,0.25,0.4,0.4 aim=sideways\n", bad);
    CHECK(!bad.errors.empty());
}

// nightlights6: rectangles beyond 64 a texture (an atlas of buildings), shapes and runs in the file
TEST(many_rects_shapes_runs) {
    LightsFile f, g;
    CHECK(parse_lights("texture atlas = windows rects=0.01,0.02,0.02,0.03*40x25@0.024,0.039;0.5,0.5,0.6,0.7:a;0.7,0.7,0.8,0.8:e\n", f));
    CHECK(f.errors.empty() && f.lines.size() == 1u && f.lines[0].win_rects.size() == 1002u && f.lines[0].win_rect_shapes.size() == 1002u);
    if (f.lines.size() == 1u && f.lines[0].win_rect_shapes.size() == 1002u) {
        CHECK(f.lines[0].win_rect_shapes[1000] == kArchShape && f.lines[0].win_rect_shapes[1001] == kEllipseShape);
        CHECK(std::fabs(f.lines[0].win_rects[999][0] - (0.01f + 39 * 0.024f)) < 1e-4f && std::fabs(f.lines[0].win_rects[999][1] - (0.02f + 24 * 0.039f)) < 1e-4f);
    }
    const std::string w = write_lights(f);
    CHECK(w.size() < 300 && w.find("*40x25@") != std::string::npos);   // (written back as the run it came as)
    CHECK(parse_lights(w, g) && g.lines.size() == 1u && g.lines[0].win_rects.size() == 1002u && write_lights(g) == w);
    LightsFile over;
    parse_lights("texture big = windows rects=0,0,0.001,0.001*40x40@0.01,0.01\n", over);
    CHECK(over.errors.size() == 1u);   // (1600: more than kMaxWinRects)
    // the cells of rectangles past 64 and back
    int cx, cy, rx, ry, i;
    for (int k : {0, 63, 64, 700, 1023})
        for (int rep : {-3, 0, 5}) {
            b3night::rect_cell(rep, -rep, k, cx, cy);
            b3night::cell_rect(cx, cy, rx, ry, i);
            CHECK(rx == rep && ry == -rep && i == k);
        }
    b3night::rect_cell(2, 7, 5, cx, cy);
    CHECK(cx == 2 * 64 + 5 && cy == 7);   // (as before for the first 64)
}

// editorlag: add_head_cells through a sorted vector gives the very table the map gave (the old algorithm here, byte for
// byte): the heads over a table's own keys, heads already there, and a table past its 1 << 20 slots (the drops)
WindowTable heads_by_map(const std::set<std::array<int, 3>>& cells, WindowTable out) {
    std::map<std::uint32_t, std::uint8_t> all;
    for (int s2 = 0; s2 < out.slots; ++s2) {
        const std::uint8_t* k = &out.keys[std::size_t(s2) * 4];
        const std::uint32_t key = std::uint32_t(k[0]) | std::uint32_t(k[1]) << 8 | std::uint32_t(k[2]) << 16 | std::uint32_t(k[3]) << 24;
        if (key) all[key] = out.vals[std::size_t(s2) * 4];
    }
    for (const auto& c : cells) all[window_key(kHeadWin, c[0], c[1], c[2], 0, 0, 0)] = kHeadState;
    const int before = out.dropped;
    int slots = 256;
    while (slots < int(all.size()) * 2 && slots < (1 << 20)) slots *= 2;
    out.slots = slots;
    out.dropped = 0;
    out.keys.assign(std::size_t(slots) * 4, 0);
    out.vals.assign(std::size_t(slots) * 4, 0);
    for (const auto& [key, v] : all) {
        bool put = false;
        for (int p = 0; p < 16 && !put; ++p) {
            const std::size_t s2 = std::size_t((key + std::uint32_t(p)) & std::uint32_t(slots - 1));
            std::uint8_t* k = &out.keys[s2 * 4];
            if (k[0] | k[1] | k[2] | k[3]) continue;
            for (int b = 0; b < 4; ++b) k[b] = std::uint8_t(key >> (8 * b));
            out.vals[s2 * 4] = v;
            out.vals[s2 * 4 + 3] = 255;
            put = true;
        }
        if (!put) ++out.dropped;
    }
    out.dropped += before;
    return out;
}

TEST(head_cells_as_the_map_gave) {
    std::uint32_t r = 12345;
    auto rnd = [&](int n) { r = r * 1664525u + 1013904223u; return int((r >> 8) % std::uint32_t(n)) - n / 2; };
    // a table with cells of its own (build_window_table's), then heads, some of them twice
    LightsFile f;
    CHECK(parse_lights("cells facA block=-134,5,63 face=S at=7,40 size=3,2 bits=a401\ncells winatlas block=1,2,3 face=N at=4,5 size=1,1 bits=02\n", f));
    WindowTable base;
    build_window_table({&f}, "", base);
    CHECK(base.slots > 0 && base.ids.size() == 2);
    for (const std::size_t n : {std::size_t(0), std::size_t(1), std::size_t(500), std::size_t(40000), std::size_t(700000)}) {
        std::set<std::array<int, 3>> cells;
        while (cells.size() < n) cells.insert({rnd(4000), rnd(200), rnd(4000)});
        for (const WindowTable& t0 : {base, WindowTable{}}) {
            WindowTable got = t0;
            add_head_cells(cells, got);
            const WindowTable want = n ? heads_by_map(cells, t0) : t0;
            CHECK(got.slots == want.slots && got.keys == want.keys && got.vals == want.vals && got.dropped == want.dropped);
            if (n == 700000) CHECK(got.dropped > 0 && got.slots == (1 << 20));   // (past the table's room: drops, as before)
        }
    }
    // a head over a key the table has: the head's state (the map's assignment)
    WindowTable t;
    std::set<std::array<int, 3>> one = {{1, 2, 3}};
    add_head_cells(one, t);
    add_head_cells(one, t);
    CHECK(t.slots == 256 && t.dropped == 0 && t.keys == heads_by_map(one, heads_by_map(one, WindowTable{})).keys);
}

// nightdist (§35.11): the far tier's screen batches -- at most 32 lamps a draw, scissors that never overlap, every
// pixel of a lamp's pool rectangle lit by that lamp exactly once and no pixel twice
TEST(far_batches_cover_each_pool_once) {
    using namespace b3gfx::farbins;
    unsigned seed = 7;
    const auto rnd = [&](int n) { seed = seed * 1103515245u + 12345u; return int((seed >> 8) % unsigned(n)); };
    for (int round = 0; round < 6; ++round) {
        const int W = 320, H = 180, n = round == 0 ? 5 : 60 * round;
        std::vector<Rect> rects;
        for (int i = 0; i < n; ++i) {
            // most near a vanishing point (a long street's lamps), some anywhere, a few empty (off the view)
            const bool vp_cluster = rnd(3) != 0;
            const int cx = vp_cluster ? 150 + rnd(20) : rnd(W), cy = vp_cluster ? 80 + rnd(10) : rnd(H);
            const int hw = 1 + rnd(vp_cluster ? 6 : 40), hh = 1 + rnd(vp_cluster ? 3 : 20);
            rects.push_back(i % 17 == 3 ? Rect{} : cut(Rect{cx - hw, cy - hh, cx + hw, cy + hh}, Rect{0, 0, W, H}));
        }
        const std::vector<Batch> b = bin(rects, W, H, 32);
        for (const Batch& x : b) CHECK(!x.ids.empty() && x.ids.size() <= 32u && !empty(x.scissor));
        for (std::size_t i = 0; i < b.size(); ++i)
            for (std::size_t j = i + 1; j < b.size(); ++j)
                if (!(b[i].scissor.x0 == b[j].scissor.x0 && b[i].scissor.y0 == b[j].scissor.y0 && b[i].scissor.x1 == b[j].scissor.x1 &&
                      b[i].scissor.y1 == b[j].scissor.y1))   // (one region cut into several draws: the same scissor, other lamps)
                    CHECK(empty(cut(b[i].scissor, b[j].scissor)));
        int bad = 0;
        for (int y = 0; y < H; y += 3)
            for (int x = 0; x < W; x += 3)
                for (int i = 0; i < n; ++i) {
                    const Rect& r = rects[std::size_t(i)];
                    const bool in = x >= r.x0 && x < r.x1 && y >= r.y0 && y < r.y1;
                    int times = 0;
                    for (const Batch& q : b)
                        if (x >= q.scissor.x0 && x < q.scissor.x1 && y >= q.scissor.y0 && y < q.scissor.y1)
                            times += int(std::count(q.ids.begin(), q.ids.end(), i));
                    bad += in ? times != 1 : times > 1;   // (outside its rectangle a batch may hold it: its pool gives 0 there)
                }
        CHECK(bad == 0);
        if (round == 0) CHECK(b.size() == 1u);   // (few lamps: one draw)
    }
    // a pool around the eye: the whole target; one off to the side: none
    const float vp[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0};   // (x, y over z; w = z)
    const float behind[3] = {0, 0, 5}, aside[3] = {500, 0, 100}, ahead[3] = {0, 0, 200};
    const Rect a = pool_rect(behind, 24, vp, 640, 360), c = pool_rect(aside, 24, vp, 640, 360), d = pool_rect(ahead, 24, vp, 640, 360);
    CHECK(a.x0 == 0 && a.y0 == 0 && a.x1 == 640 && a.y1 == 360);
    // a pool across the eye's plane but off to the side (its part in front lies right of the view): none, not the
    // whole target; one half in front ahead-right: a part of the view only
    const float beside[3] = {60, 0, 0}, half[3] = {30, 0, 10};
    CHECK(empty(pool_rect(beside, 24, vp, 640, 360)));
    const Rect hr = pool_rect(half, 24, vp, 640, 360);
    CHECK(!empty(hr) && hr.x0 > 320 && hr.x1 == 640);
    CHECK(empty(c));
    CHECK(!empty(d) && d.x0 > 200 && d.x1 < 440 && d.y0 >= 0 && d.y1 > 180);
}

// nightdist: the cost bound -- the nearest lamps whose batches shade at most the budget; all of them when they fit
TEST(far_budget_keeps_the_nearest) {
    using namespace b3gfx::farbins;
    const int W = 320, H = 180;
    std::vector<Rect> rects;
    for (int i = 0; i < 100; ++i) rects.push_back(i < 70 ? Rect{0, 0, W, H} : Rect{150, 80, 160, 90});   // (big pools, then small far ones)
    std::vector<Batch> b;
    const double screen = double(W) * double(H);
    const int k = budget_prefix(rects, W, H, 32, 2.0 * screen + 2.0 * kDrawPx, b);
    CHECK(k == 64 && cost(b) <= 2.0 * screen + 2.0 * kDrawPx);   // (two full-screen draws of 32)
    int most = -1;
    for (const Batch& x : b)
        for (int id : x.ids) most = std::max(most, id);
    CHECK(most == k - 1);
    CHECK(budget_prefix(rects, W, H, 32, 64.0 * screen + 64.0 * kDrawPx, b) == 100 && shaded(b) <= 4.0 * screen);
    CHECK(budget_prefix(rects, W, H, 32, 0.5 * screen, b) == 0 && b.empty());
    // a draw count that stays small: lamps spread over the view take a few draws, not one per tiny region
    std::vector<Rect> spread;
    for (int i = 0; i < 300; ++i) spread.push_back(Rect{(i * 37) % 300, (i * 11) % 160, (i * 37) % 300 + 20, (i * 11) % 160 + 20});
    CHECK(bin(spread, W, H, 32).size() <= 40u);
}

// nightdist: the far tier reaches 700 m (fading from 450 m), a lamp's pool follows its unit's glow, and at the cap the
// last lamps are already faded (no pop as the camera moves)
TEST(far_tier_reach_and_fades) {
    const float vp[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0};
    std::vector<NightStreet> lamps;
    for (int i = 0; i < 100; ++i) {
        NightStreet l{};
        l.pos[0] = (i & 1) ? 8.0f : -8.0f;
        l.pos[1] = 10.0f;
        l.pos[2] = 50.0f + 10.0f * float(i);   // 50 .. 1040 m ahead
        l.colour[0] = 1; l.colour[1] = 0.6f; l.colour[2] = 0.3f;
        l.height = 10.0f;
        l.unit = i < 90 ? 0 : 1;
        lamps.push_back(l);
    }
    std::vector<b3gfx::FrameParams::Night::FarStreet> out(384);
    const float eye[3] = {0, 2, 0};
    float from = 0;
    const int k = select_far_lamps(lamps, eye, vp, 24.0f, 12.0f, 120.0f, 1.0f, 384, out.data(), &from);
    float g300 = -1, g690 = -1, gmax_far = 0;
    for (int i = 0; i < k; ++i) {
        const float z = out[std::size_t(i)].pos[2];
        if (std::fabs(z - 300.0f) < 1.0f) g300 = out[std::size_t(i)].gain;
        if (std::fabs(z - 690.0f) < 1.0f) g690 = out[std::size_t(i)].gain;
        if (z > 600.0f) gmax_far = std::max(gmax_far, out[std::size_t(i)].gain);
        CHECK(z >= 96.0f - 1e-3f && z <= 700.0f + 1e-3f);
    }
    CHECK(k > 55 && g300 > 0.6f && g690 >= 0.0f && g690 < 0.05f && gmax_far > 0.1f);
    CHECK(from > 50.0f && from < 120.0f);
    // the unit gate: lamps of a unit not drawn get none, half faded in: half
    std::vector<float> ua = {1.0f, 0.0f};
    FarReach far;
    far.reach = 1100.0f;
    far.fade = 1000.0f;
    const int k2 = select_far_lamps(lamps, eye, vp, 24.0f, 12.0f, 120.0f, 1.0f, 384, out.data(), &from, far, &ua);
    for (int i = 0; i < k2; ++i) CHECK(out[std::size_t(i)].pos[2] < 950.0f);
    // the cap: the last lamp kept is at 0, and a small move changes no lamp's gain by much
    std::vector<b3gfx::FrameParams::Night::FarStreet> o1(16), o2(16);
    const int c1 = select_far_lamps(lamps, eye, vp, 24.0f, 12.0f, 120.0f, 1.0f, 16, o1.data(), &from);
    const float eye2[3] = {0, 2, 1.0f};
    const int c2 = select_far_lamps(lamps, eye2, vp, 24.0f, 12.0f, 120.0f, 1.0f, 16, o2.data(), &from);
    CHECK(c1 == 16 && c2 == 16 && o1[15].gain < 1e-3f);
    std::map<float, float> g1;
    for (int i = 0; i < c1; ++i) g1[o1[std::size_t(i)].pos[2]] = o1[std::size_t(i)].gain;
    float worst = 0;
    for (int i = 0; i < c2; ++i) {
        const auto it = g1.find(o2[std::size_t(i)].pos[2]);
        worst = std::max(worst, std::fabs(o2[std::size_t(i)].gain - (it == g1.end() ? 0.0f : it->second)));
    }
    CHECK(worst < 0.5f);
}

// nightdist: the other cars' beams fade by distance (full to 175 m, none at 250 m) and at the cap (none at the first
// car left out, full by 80 % of its distance): continuous, so no beam pops
TEST(beam_fades_by_distance_and_cap) {
    CHECK(beam_fade(10.0f, 1e9f) == 1.0f && beam_fade(170.0f, 1e9f) == 1.0f);
    CHECK(beam_fade(250.0f, 1e9f) < 1e-6f && beam_fade(212.0f, 1e9f) > 0.3f && beam_fade(212.0f, 1e9f) < 0.7f);
    CHECK(beam_fade(60.0f, 60.0f) < 1e-6f && beam_fade(48.0f, 60.0f) == 1.0f);
    float worst = 0;
    for (float d = 0; d < 260.0f; d += 0.5f) worst = std::max(worst, std::fabs(beam_fade(d + 0.5f, 1e9f) - beam_fade(d, 1e9f)));
    CHECK(worst < 0.02f);
}

}  // namespace

TEST_MAIN("night lights (src/b3replay/night_lights.h)")
