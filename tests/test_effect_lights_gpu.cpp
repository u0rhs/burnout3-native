// Synthetic receiver, no game data. Run with a Vulkan-capable SDL video driver.
#include "b3gfx/b3gfx.h"
#include "b3gfx/effect_lights.h"
#include <SDL3/SDL.h>
#include <cstdio>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
using namespace b3gfx;
static bool checkBoost(int aa) {
    Options o;
    o.driver = "vulkan";
    o.msaa = aa;
    SDL_Window* hidden = nullptr;
    std::string err;
    auto d = create_headless(o, &err, &hidden);
    if (!d) {
        std::fprintf(stderr, "create: %s\n", err.c_str());
        return false;
    }
    Vertex v[4]{};
    for (int k = 0; k < 4; ++k) {
        v[k].pos[0] = (k & 1) ? 1.f : -1.f;
        v[k].pos[1] = (k & 2) ? 1.f : -1.f;
        v[k].pos[2] = .5f;
        v[k].normal[2] = 1.f;
        v[k].rgba = 0xff303030;
    }
    const std::uint32_t ix[6] = {0, 1, 2, 2, 1, 3};
    DrawItem it;
    it.vertices = d->create_vertex_buffer(v, 4);
    it.indices = d->create_index_buffer(ix, 6);
    it.index_count = 6;
    it.textured = false;
    FrameParams fp{};
    for (int i = 0; i < 16; ++i) fp.view_proj[i] = i % 5 == 0 ? 1 : 0;
    fp.eye[2] = 3;
    fp.present_scale = 255.f / 128.f;
    int level = 2;
    auto measure = [&](int test, int jet = 0, int channel = 0) {
        auto scene = std::make_shared<EffectLights>();
        LightGroup g{};
        g.meta[3] = b3gfx::light_gain(level);
        // Screen footprint x in [-1,1]. x=1.35 is beyond the right edge.
        g.lamp[0][0] = test == 2 ? 1.35f : 0.f;
        g.lamp[0][2] = test == 5 ? 5.15f : 1.55f;
        g.lamp[0][3] = test == 7 ? .5f : 1.f;
        g.axis[0][2] = test == 6 ? 1.f : -1.f;
        if (jet) {
            // A vertical wall normal to +Z. Position the car at its side; the
            // exhaust points along X, with a second case turning away.
            g.tint[3] = float(jet);
            if (jet == 3) g.tint[1] = 1.f;
            g.centre[3] = .92f;
            g.centre[2] = 2.f;
            g.side[2] = 1.f;
            if (test == 5) g.lamp[0][2] = 5.25f;
            if (test == 9 || test == 10) g.lamp[0][2] = 2.95f;
            if (test == 10 || test == 11) {
                g.side[0] = 1;
                g.side[2] = 0;
            }
            if (test == 11) g.lamp[0][2] = 1.f;
            if (test == 12) g.lamp[0][3] = 0;
            if (test == 9) {
                g.axis[0][0] = 1.f;
                g.axis[0][2] = 0;
            }
        }
        if (test == 3) {
            // A triangle across the segment but not the camera buffer
            g.meta[0] = 1;
            g.tris[0][0][0] = -3;
            g.tris[0][0][1] = -2;
            g.tris[0][0][2] = 1.05f;
            g.tris[0][1][0] = 6;
            g.tris[0][2][0] = 3;
            g.tris[0][2][1] = 6;
        }
        if (test == 4) {
            g.meta[1] = 1;
            g.cars[0][0][2] = 1.05f;
            for (int j = 0; j < 3; ++j) {
                g.cars[0][j + 1][j] = 1;
                g.cars[0][j + 1][3] = j == 2 ? .12f : 1.5f;
            }
        }
        if (test) {
            scene->groups.push_back(g);
            fp.effect_lights = scene;
        } else
            fp.effect_lights.reset();
        std::vector<std::uint8_t> pixels;
        if (!d->draw_offscreen(256, 256, fp, {it}, pixels) || pixels.size() != 256 * 256 * 4) return -1;
        return int(pixels[4 * (128 * 256 + 128) + channel]);
    };
    auto blue = [&](int t) { return measure(t, 1, 2); };
    int off = blue(0), on = blue(1), external = blue(2), triangle = blue(3), box = blue(4), faraway = blue(5), reversed = blue(6),
        half = blue(7), sidewall = blue(9), pastpool = blue(10), close = blue(11), zero = blue(12);
    int ruby = measure(1, 2, 0), rubyB = measure(1, 2, 2), green = measure(1, 3, 1), greenB = measure(1, 3, 2);
    bool boost = off > 0 && on > half && half > off && external > off && triangle == off && box == off && faraway == off &&
                 reversed == off && sidewall > off && pastpool == off && close > off && zero == off && ruby > rubyB && green > off &&
                 greenB == off;
    std::printf("BOOST_GPU samples=%d baseline=%d light=%d outside=%d triangle=%d car=%d far=%d reversed=%d half=%d sidewall=%d "
                "pastpool=%d close=%d zero=%d red=%d redB=%d green=%d greenB=%d result=%s\n",
                d->msaa(), off, on, external, triangle, box, faraway, reversed, half, sidewall, pastpool, close, zero, ruby, rubyB,
                green, greenB, boost ? "PASS" : "FAIL");
    level = 1;
    const int low = blue(1);
    level = 3;
    const int high = blue(1);
    level = 2;
    const bool ordered = off < low && low < on && on < high && high < 255;
    std::printf("LEVELS samples=%d off=%d low=%d medium=%d high=%d result=%s\n",
                d->msaa(), off, low, on, high, ordered ? "PASS" : "FAIL");
    bool ok = ordered && boost;
    d.reset();
    if (hidden) SDL_DestroyWindow(hidden);
    return ok;
}
static bool check(int aa) {
    Options o;
    o.driver = "vulkan";
    o.msaa = aa;
    SDL_Window* hidden = nullptr;
    std::string err;
    auto d = create_headless(o, &err, &hidden);
    if (!d) {
        std::fprintf(stderr, "create: %s\n", err.c_str());
        return false;
    }
    Vertex v[4]{};
    for (int k = 0; k < 4; ++k) {
        v[k].pos[0] = (k & 1) ? 1.f : -1.f;
        v[k].pos[1] = (k & 2) ? 1.f : -1.f;
        v[k].pos[2] = .5f;
        v[k].normal[2] = 1.f;
        v[k].rgba = 0xff303030;
    }
    const std::uint32_t ix[6] = {0, 1, 2, 2, 1, 3};
    DrawItem it;
    it.vertices = d->create_vertex_buffer(v, 4);
    it.indices = d->create_index_buffer(ix, 6);
    it.index_count = 6;
    it.textured = false;
    FrameParams fp{};
    for (int i = 0; i < 16; ++i) fp.view_proj[i] = i % 5 == 0 ? 1 : 0;
    fp.eye[2] = 3;
    fp.present_scale = 255.f / 128.f;
    int level = 2;
    auto measure = [&](int test, int jet = 0, int channel = 0) {
        auto scene = std::make_shared<EffectLights>();
        LightGroup g{};
        g.meta[3] = b3gfx::light_gain(level);
        // Screen footprint x in [-1,1]. x=1.35 is beyond the right edge.
        g.lamp[0][0] = test == 2 ? 1.35f : 0.f;
        g.lamp[0][2] = test == 5 ? 5.15f : 1.55f;
        g.lamp[0][3] = test == 7 ? .5f : 1.f;
        if (test == 12) g.lamp[0][3] = 0;
        if (jet == 4) {
            g.tint[3] = 4.f;
            // Same world-space source for a dry wall, collision blockers, and a wet horizontal receiver.
            float* s = g.sparks[0];
            std::memcpy(s, g.lamp[0], sizeof(g.lamp[0]));
            g.tint[0] = 1.f;
            if (test == 13) {
                g.tint[0] = 8;
                for (int k = 1; k < 8; ++k) std::memcpy(g.sparks[k], s, 16);
            }
            if (test == 14) s[3] = -.44f;
            if (test == 15) s[2] = .23f;
            if (test == 16) {
                s[2] = .67f;
                s[3] = 1.f;
            }
            if (test >= 17) {
                // Exchange Y and Z in the test projection. The plane is now the road at y=0.5.
                s[0] = s[2] = 0.f;
                s[1] = .645f;
                s[3] = -.2f;
                if (test == 18) g.meta[2] = 1.f;
                if (test == 19) s[1] = 1.20f;
                if (test == 20) {
                    s[1] = 1.55f;
                    s[3] = .4f;
                }
                if (test == 21) {
                    s[1] = 1.55f;
                    s[3] = .4f;
                    g.meta[2] = 1.f;
                }
                for (int l = 0; l < 3; l++) g.lamp[0][l] = s[l];
            }
            g.lamp[0][3] = 3.02f;
        }
        if (test == 3) {
            // A triangle across the segment but not the camera buffer
            g.meta[0] = 1;
            g.tris[0][0][0] = -3;
            g.tris[0][0][1] = -2;
            g.tris[0][0][2] = 1.05f;
            g.tris[0][1][0] = 6;
            g.tris[0][2][0] = 3;
            g.tris[0][2][1] = 6;
        }
        if (test == 4) {
            g.meta[1] = 1;
            g.cars[0][0][2] = 1.05f;
            for (int j = 0; j < 3; ++j) {
                g.cars[0][j + 1][j] = 1;
                g.cars[0][j + 1][3] = j == 2 ? .12f : 1.5f;
            }
        }
        if (test) {
            scene->groups.push_back(g);
            fp.effect_lights = scene;
        } else
            fp.effect_lights.reset();
        std::vector<std::uint8_t> pixels;
        if (!d->draw_offscreen(256, 256, fp, {it}, pixels) || pixels.size() != 256 * 256 * 4) return -1;
        return int(pixels[4 * (128 * 256 + 128) + channel]);
    };
    auto warm = [&](int test) { return measure(test, 4, 0); };
    int ambient = warm(0), glow = warm(1), offaxis = warm(2), tri = warm(3), car = warm(4), far0 = warm(5), weak = warm(7),
        none = warm(12), many = warm(13), roadOnWall = warm(14), back = warm(15), near0 = warm(16), sg = measure(1, 4, 1),
        sb = measure(1, 4, 2), reset = warm(0);
    bool spark = ambient > 0 && glow > weak && weak > ambient && glow > sg && sg > sb && offaxis > ambient && tri == ambient &&
                 car == ambient && far0 == ambient && back == ambient && roadOnWall == ambient && none == ambient &&
                 reset == ambient && many > glow && many < 255 && near0 > glow;
    std::printf("SPARK_GPU samples=%d baseline=%d light=%d green=%d blue=%d outside=%d triangle=%d car=%d far=%d half=%d none=%d "
                "eight=%d roadOnWall=%d behind=%d near=%d reset=%d result=%s\n",
                d->msaa(), ambient, glow, sg, sb, offaxis, tri, car, far0, weak, none, many, roadOnWall, back, near0, reset,
                spark ? "PASS" : "FAIL");
    level = 1;
    const int low = warm(1);
    level = 3;
    const int high = warm(1);
    level = 2;
    const bool ordered = ambient < low && low < glow && glow < high && high < 255;
    std::printf("LEVELS samples=%d off=%d low=%d medium=%d high=%d result=%s\n",
                d->msaa(), ambient, low, glow, high, ordered ? "PASS" : "FAIL");
    for (auto& a : v) {
        a.pos[1] = .5f;
        a.normal[1] = 1;
        a.normal[2] = 0;
    }
    for (int k = 0; k < 4; k++) v[k].pos[2] = (k & 2) ? 1.f : -1.f;
    it.vertices = d->create_vertex_buffer(v, 4);
    fp.view_proj[5] = fp.view_proj[10] = 0;
    fp.view_proj[6] = fp.view_proj[9] = 1;
    fp.eye[2] = 0;
    fp.eye[1] = 3;
    int baseRoad = warm(0), contact = warm(17), wetContact = warm(18), floating = warm(19), dry = warm(20), wet = warm(21);
    bool ground = baseRoad > 0 && contact > baseRoad && wetContact >= contact && floating == baseRoad && dry > baseRoad && wet > dry;
    std::printf("SPARK_ROAD samples=%d baseline=%d contact=%d wetContact=%d floating=%d dry=%d wet=%d result=%s\n", d->msaa(),
                baseRoad, contact, wetContact, floating, dry, wet, ground ? "PASS" : "FAIL");
    bool ok = ordered && spark && ground;
    d.reset();
    if (hidden) SDL_DestroyWindow(hidden);
    return ok;
}
int main() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "%s\n", SDL_GetError());
        return 2;
    }
    bool ok = checkBoost(4);
    ok = checkBoost(1) && ok;
    ok = check(4) && ok;
    ok = check(1) && ok;
    SDL_Quit();
    return ok ? 0 : 1;
}
