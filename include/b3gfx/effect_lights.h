// Fragment uniforms for the optional lighting of nearby surfaces. Keep in step with effect_light.frag.
#pragma once

#include <vector>

namespace b3gfx {
inline constexpr float light_gain(int level) {
    return level <= 0 ? 0.f : level == 1 ? .32f : level == 2 ? 1.f : 1.80f;
}
struct LightGroup {
    float lamp[2][4];        // positions and strength, or the bounds of a group
    float axis[2][4];        // exhaust directions
    float meta[4];           // triangle and box counts, wetness, intensity
    float tris[64][3][4];    // vertex, edge 1 and edge 2
    float cars[8][4][4];     // centre and three orientation vectors with half extents
    float tint[4];           // custom RGB, kind (1 blue, 2 red, 3 custom)
    float centre[4];         // vehicle centre and half width
    float sparks[8][4];
    float side[4];           // vehicle lateral vector
};
static_assert(sizeof(LightGroup) == 3840);

struct SparkStreak {
    float head[4], tail[4];
};
struct EffectLights {
    std::vector<SparkStreak> streaks;
    float paint_gain = 0.f;
    std::vector<LightGroup> groups;
};
}  // namespace b3gfx
