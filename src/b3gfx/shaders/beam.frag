#version 450
#extension GL_GOOGLE_include_directive : require
// b3gfx night headlights as projected spot lights (nightlights, docs/remaster-features.md §17.2; night mode only, a
// remaster feature off by default). One full-screen draw in the resumed scene pass, after the world's grade and before
// the night sky, Z tested LESS against the scene's depth (the sky at the far plane is left to the night sky).
// The position comes from a single-sample depth pre-pass (`depth`, reverse-Z; the DOF's) and the inverse view-projection;
// the normal from the neighbouring depths (the smaller step on each axis, so an edge takes the surface it belongs to).
// Per lamp (up to 8): a hot core inside a wider, dimmer spill (each a smoothstep between its outer and inner cosines), a
// distance falloff 1 / (1 + (d / d0)^2)
// faded out between range.x and range.y, nothing behind the lamp, and a facing term (0.55 at a grazing angle, as the
// road is seen, up to 1 facing the lamp, 0 turned away), so walls and the backs of cars catch the light and faces
// turned away do not. The beams do not add light: the pre-grade colour (`src`, the copy
// night.frag grades) x the lamp's tint is blended over the graded frame with the alpha 1 - prod(1 - a_i), so a dark
// road lights up to at most its daytime colour, overlapping beams never exceed it, and the bloom sees something sane.
// Tunnels: `tun.x` (0.8 x enclosed) brings the pre-grade colour itself back within tun.y m, fading out by tun.z m, so
// inside a tunnel the world keeps most of its daytime look while the exit and beyond stay night.
// SUN SHADOWS (§20) at night: the moon shadow's receiver term is here, not in mesh.frag (whose track draws then take no
// shadow, so `src` is unshadowed): the graded frame's weight is m x (1 - t) x prod(1 - a_i), m = 1 - strength x the
// shadow on ground faces (sun_shadow_amount), so a headlight beam fills a moon shadow instead of restoring a darkened
// colour, and where no beam falls the shadow darkens the graded road.
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;
layout(set = 2, binding = 0) uniform sampler2D src;     // the pre-grade frame (single-sample)
layout(set = 2, binding = 1) uniform sampler2D depth;   // the depth pre-pass (single-sample, reverse-Z)
layout(set = 2, binding = 2) uniform sampler2D sun_shadow_map;   // SUN SHADOWS' map (shaders/sun_shadow.glsl; unused when sun_p.w is 0)
layout(set = 2, binding = 3) uniform sampler2D lamp_shadow_map;  // nightshadow: LAMP SHADOWS' atlas (unused when lsp.x is 0)
layout(set = 3, binding = 0) uniform BeamUniforms {
    mat4 inv;         // the inverse of view_proj
    vec4 eye;         // xyz the camera; w: the lamp count
    vec4 shape;       // the spill: x: cos of its inner half angle, y: of its outer, z: d0 (m), w: its gain
    vec4 core;        // the hot core: x: cos of its inner half angle, y: of its outer, z: its gain
    vec4 range;       // xy: the fade's start and end (m); zw: 1 / the target's size
    vec4 tint;        // rgb the lamps' tint
    vec4 tun;         // x: the grade's share taken back in a tunnel (0.8 x enclosed), y / z: its near / far distance (m);
                      // w (weather, §38): the road's wetness 0..1: each light's mirror glint on the ground it lights
    vec4 lpos[8];     // xyz the lamp; w: its gain (0..1)
    vec4 ldir[8];     // xyz the beam's axis (normalised)
    mat4 sun_vp;      // SUN SHADOWS: world -> the map's clip space
    vec4 sun_p;       // x the map's side, y the height the light drops over the box's depth (m), z the kernel, w the
                      // darkening at full shadow (0: no shadow at night)
    vec4 sshape;      // street lights: x / y the cos of the pool's inner / outer angle from straight down, z d0 (m), w gain
    vec4 srange;      // xy the pool's fade (m from the lamp), z the lamp count
    vec4 spos[32];    // xyz the lamp; w its gain (the fade at the cap, nightfix)
    vec4 scol[32];    // rgb its tint; w the pool's scale (d0 and the fade x this: the lamp's height, nightfix)
    vec4 bshape;      // billboard floodlights (nightfix): x / y cos of the cone's inner / outer half angle, z gain, w count
    vec4 bpos[16];    // xyz the fixture (1 m in front of the board's bottom edge); w the board's height (m)
    vec4 bdir[16];    // xyz the fixture's axis (up and back towards the board); w its gain (the fade at the cap)
    // nightlights2 (the lights file; the block stays within SDL_GPU's 4 KB push): per lamp its pool's axis (xyz;
    // straight down unless the file turns it) and cone (the cos of the inner / outer angle from it: sshape's unless the
    // file sets one; two lamps per vec4, xy / zw); per floodlight its cone (two per vec4) and tint (rgb: the warm white
    // unless the file sets one)
    vec4 sdir[32];
    vec4 scone[16];
    vec4 bcone[8];
    vec4 bcol[16];
};
// nightlights3: the second block (slot 1): per lamp its lens' half extents as vectors (0: a point); the long lights
// (strips, rects): x the count; per light its centre (w range), half-extent vectors u and v (0: a strip), the side it
// lights (face); its tint x gain in the w of u, v and face
layout(set = 3, binding = 1) uniform BeamUniforms2 {
    vec4 slu[32];
    vec4 slv[32];
    vec4 ashape;
    vec4 acen[16];
    vec4 au[16];
    vec4 av[16];
    vec4 aface[16];
    // nightlights5: the far tier: x the count, y the distance from the eye its pixels start at; per lamp as spos / scol
    vec4 fshape;
    vec4 fpos[32];
    vec4 fcol[32];
};
// nightshadow (LAMP SHADOWS, remaster-features §51): the third block, slot 2: per tile of the atlas (3 across, 2 down) its
// view-projection (a downward perspective from the lamp) and (its street lamp, fade, near, far); lsp: x the tile count
// (0: none), y the tile's side (texels), z the kernel (1: 4 x 4 texels, 2: 6 x 6, bilinear at the edges), w the strength;
// slot: per street lamp its tile + 1 (0: none), four per vec4
// headbeam (HEADLIGHT BEAMS Shaped, remaster-features §53), in the same block: per headlight its right axis (w 1: Shaped);
// the pattern hb[0] = (hotspot v, cut-off v, its softness, hotspot sigma h), hb[1] = (hotspot sigma v, spread sigma h,
// spread sigma v, hotspot gain), hb[2] = (spread gain, d0, the stray share above the cut-off, -); degrees from the car's
// level axis
layout(set = 3, binding = 2) uniform LampShadowUniforms {
    mat4 lvp[6];
    vec4 ltile[6];
    vec4 lsp;
    vec4 lslot[8];
    vec4 lrt[8];
    vec4 hb[3];
};
vec2 lamp_cone(int i) { vec4 c = scone[i >> 1]; return (i & 1) == 0 ? c.xy : c.zw; }
vec2 board_cone(int i) { vec4 c = bcone[i >> 1]; return (i & 1) == 0 ? c.xy : c.zw; }
#include "sun_shadow.glsl"

// LAMP SHADOWS: how much of street lamp i's pool a car (or a prop) takes away at P (0..1 x the strength), ground faces
// only (N turned up, as the sun's receiver). The atlas holds, per texel, the caster nearest the lamp: its perspective
// depth z (0 at the near plane, 1 at the far) + 2 x its gate (0: none, the clear value 1.0); both sides compared in
// metres along the lamp's axis (clip.w), with a bias that grows with the distance; a caster far above the receiver (on
// a bridge) fades out. The tile's outer 15 % fades, so a shadow leaving the tile does not end at a line
float lamp_shadow_texel(float v, float ref, float zn, float zf) {
    float k = floor(v * 0.5);
    float z = v - 2.0 * k;
    float d = zn * zf / (zf - z * (zf - zn));   // the caster's distance along the axis (m)
    float dz = ref - d;
    return (k * (1.0 / 255.0)) * step(0.04 + 0.01 * ref, dz) * (1.0 - smoothstep(4.0, 10.0, dz));
}
float lamp_shadow(int i, vec3 P, vec3 N) {
    if (lsp.x < 0.5) return 0.0;
    vec4 sv = lslot[i >> 2];
    int s = int(((i & 3) == 0 ? sv.x : (i & 3) == 1 ? sv.y : (i & 3) == 2 ? sv.z : sv.w) + 0.5) - 1;
    if (s < 0) return 0.0;
    float up = smoothstep(0.55, 0.8, N.y);
    if (up <= 0.0) return 0.0;
    vec4 c = lvp[s] * vec4(P, 1.0);
    if (!(c.w > 0.05)) return 0.0;
    vec2 q = c.xy / c.w;
    float o = max(abs(q.x), abs(q.y));
    if (o >= 1.0) return 0.0;
    float edge = 1.0 - smoothstep(0.85, 1.0, o);
    float side = lsp.y;
    vec2 base = vec2(float(s % 3), float(s / 3)) * side;
    vec2 t = vec2(q.x * 0.5 + 0.5, 0.5 - q.y * 0.5) * side - 0.5;
    vec2 b = floor(t);
    vec2 f = t - b;
    int r = int(lsp.z + 0.5);
    float sum = 0.0, wsum = 0.0;
    for (int y = -2; y <= 3; ++y) {
        if (y < -r || y > r + 1) continue;
        float wy = y == -r ? 1.0 - f.y : (y == r + 1 ? f.y : 1.0);
        for (int x = -2; x <= 3; ++x) {
            if (x < -r || x > r + 1) continue;
            float wx = x == -r ? 1.0 - f.x : (x == r + 1 ? f.x : 1.0);
            vec2 tp = clamp(b + vec2(float(x), float(y)), vec2(0.0), vec2(side - 1.0));
            float v = texelFetch(lamp_shadow_map, ivec2(base + tp), 0).r;
            sum += wx * wy * lamp_shadow_texel(v, c.w, ltile[s].z, ltile[s].w);
            wsum += wx * wy;
        }
    }
    return lsp.w * ltile[s].y * edge * up * sum / max(wsum, 1e-4);
}

vec3 world_at(vec2 frag, float z) {
    vec2 uv = frag * range.zw;
    vec4 p = inv * vec4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, z, 1.0);
    return p.xyz / p.w;
}

// (round 3e) each light's strength at P and its direction, computed where needed (no per-light arrays: a pixel's
// registers stay few; the two loops recompute the cheap part)
// headbeam (Shaped): a low beam's pattern in the lamp's frame -- h across (degrees from the car's axis), v up / down from
// its level -- a soft horizontal cut-off (nothing above it), a bright hotspot just below it and a wide, dimmer spread,
// each a Gaussian in h and v; ramped in over the first metres (no hot ring on the bumper)
float shaped_e(int i, vec3 L, float d) {
    vec3 F = ldir[i].xyz;
    vec3 R = lrt[i].xyz;
    vec3 U = cross(F, R);
    if (U.y < 0.0) U = -U;
    float z = dot(L, F);
    if (z <= 0.05) return 0.0;
    const float deg = 57.29578;
    float h = atan(dot(L, R), z) * deg;
    float v = atan(dot(L, U), length(vec2(dot(L, R), z))) * deg;
    float cut = 1.0 - smoothstep(hb[0].y - 0.5 * hb[0].z, hb[0].y + 0.5 * hb[0].z, v);
    float hv = (v - hb[0].x) / max(hb[1].x, 0.1), hh = h / max(hb[0].w, 0.1);
    float sv = (v - hb[0].x) / max(hb[1].z, 0.1), sh = h / max(hb[1].y, 0.1);
    // above the cut-off only the spread's stray share (hb[2].z: a lamp's glass scatters a little up; near objects above the
    // line still catch some light)
    float spread = hb[2].x * exp(-0.5 * (sh * sh + sv * sv));
    float pat = cut * (hb[1].w * exp(-0.5 * (hh * hh + hv * hv)) + spread) + (1.0 - cut) * hb[2].z * hb[2].x * exp(-0.5 * sh * sh);
    float r = d / max(hb[2].y, 1.0);
    return cut * pat * smoothstep(0.5, 3.0, d) / (1.0 + r * r);
}
float beam_e(int i, vec3 P, out vec3 l) {
    vec3 L = P - lpos[i].xyz;
    float d = length(L);
    l = L / max(d, 1e-4);
    if (d < 0.05 || d > range.y) return 0.0;
    if (lrt[i].w > 0.5) return lpos[i].w * shaped_e(i, L, d) * (1.0 - smoothstep(range.x, range.y, d));   // headbeam
    float c = dot(l, ldir[i].xyz);
    if (c <= shape.y) return 0.0;   // outside the cone (and so behind the lamp)
    // a hot core inside a dim spill, so the beam reads as a beam: a bright spot ahead and a visible edge
    float cone = shape.w * smoothstep(shape.y, shape.x, c) + core.z * smoothstep(core.y, core.x, c);
    float r = d / shape.z;
    return lpos[i].w * cone * (1.0 - smoothstep(range.x, range.y, d)) / (1.0 + r * r);
}
// street lights: a pool under each lamp (a downward cone, a distance falloff); nightfix: scaled by the lamp's height
// (scol.w), faded at the cap (spos.w)
float street_e(int i, vec3 P, out vec3 l) {
    vec3 L = P - spos[i].xyz;
    if (slu[i].w > 0.5) {
        // nightwin2 (the owner's ask: a lights file's head lights down in its own shape): a square pool -- across the
        // lens' two sides (u, v) the head's half size plus the cone's spread over the drop, soft between the inner and
        // outer spread -- so it widens with the drop as a round pool does, but square, turned as the head
        float sc = scol[i].w, d = length(L);
        l = L / max(d, 1e-4);
        float t = dot(L, sdir[i].xyz);   // (the drop along the pool's axis)
        if (t < 0.05 || d > srange.y * sc) return 0.0;
        float lu = length(slu[i].xyz), lv = length(slv[i].xyz);
        float a = abs(dot(L, slu[i].xyz)) / max(lu, 1e-4), b = abs(dot(L, slv[i].xyz)) / max(lv, 1e-4);
        // (the spread per metre of drop, inner / outer: a globe 0.35 / 0.8, a beam 0.15 / 0.45 -- a square clear under
        //  each lamp, not one wash between them)
        float ti = slu[i].w > 1.5 ? 0.15 : 0.35, to = slu[i].w > 1.5 ? 0.45 : 0.8;
        float k = (1.0 - smoothstep(lu + t * ti, lu + t * to, a)) * (1.0 - smoothstep(lv + t * ti, lv + t * to, b));
        if (k <= 0.0) return 0.0;
        float r = d / (sshape.z * sc);
        return spos[i].w * sshape.w * k * (1.0 - smoothstep(srange.x * sc, srange.y * sc, d)) / (1.0 + r * r);
    }
    // nightlights3: a lens (a rectangular head) lights from its point nearest P; a point lamp skips this
    float lu = dot(slu[i].xyz, slu[i].xyz), lv = dot(slv[i].xyz, slv[i].xyz);
    if (lu > 0.0) L -= clamp(dot(L, slu[i].xyz) / lu, -1.0, 1.0) * slu[i].xyz;
    if (lv > 0.0) L -= clamp(dot(L, slv[i].xyz) / lv, -1.0, 1.0) * slv[i].xyz;
    float d = length(L);
    l = L / max(d, 1e-4);
    float sc = scol[i].w;
    if (d < 0.05 || d > srange.y * sc) return 0.0;
    float c = dot(l, sdir[i].xyz);   // the cosine from the pool's axis (straight down: -l.y)
    vec2 cn = lamp_cone(i);
    if (c <= cn.y) return 0.0;
    float r = d / (sshape.z * sc);
    return spos[i].w * sshape.w * smoothstep(cn.y, cn.x, c) * (1.0 - smoothstep(srange.x * sc, srange.y * sc, d)) / (1.0 + r * r);
}
// nightlights5: a far-tier lamp's pool (as street_e: straight down, the shared cone, no lens)
float far_e(int i, vec3 P, out vec3 l) {
    vec3 L = P - fpos[i].xyz;
    float d = length(L);
    l = L / max(d, 1e-4);
    float sc = fcol[i].w;
    if (d < 0.05 || d > srange.y * sc) return 0.0;
    float c = -l.y;
    if (c <= sshape.y) return 0.0;
    float r = d / (sshape.z * sc);
    return fpos[i].w * sshape.w * smoothstep(sshape.y, sshape.x, c) * (1.0 - smoothstep(srange.x * sc, srange.y * sc, d)) / (1.0 + r * r);
}
// billboard floodlights (nightfix): a narrow fan from each fixture up the board's face, bright at the bottom edge,
// falling off upwards and between fixtures (round 3d: the falloff over 0.25 x the board's height, 2..6 m)
float board_e(int i, vec3 P, out vec3 l) {
    vec3 L = P - bpos[i].xyz;
    float d = length(L);
    l = L / max(d, 1e-4);
    float sz = bpos[i].w;
    if (d < 0.05 || d > 1.2 * sz) return 0.0;
    float c = dot(l, bdir[i].xyz);
    vec2 cn = board_cone(i);
    if (c <= cn.y) return 0.0;
    float r = d / clamp(0.25 * sz, 2.0, 6.0);
    return bdir[i].w * bshape.z * smoothstep(cn.y, cn.x, c) * (1.0 - smoothstep(0.9 * sz, 1.2 * sz, d)) / (1.0 + r * r);
}
// nightlights2: a long light (a strip, a rect) from its point nearest P (the representative point: P's offset from the
// centre clamped to the half extents along u and v), lighting only the side its face turns to (soft at a grazing
// angle), the pools' falloff over 0.3 x its range and gain, faded out from 0.6 x its range
float area_e(int i, vec3 P, out vec3 l) {
    vec3 D = P - acen[i].xyz;
    vec3 U = au[i].xyz, V = av[i].xyz;
    float uu = dot(U, U), vv = dot(V, V);
    float s = uu > 1e-8 ? clamp(dot(D, U) / uu, -1.0, 1.0) : 0.0;
    float t = vv > 1e-8 ? clamp(dot(D, V) / vv, -1.0, 1.0) : 0.0;
    vec3 L = D - s * U - t * V;
    float d = length(L);
    l = L / max(d, 1e-4);
    float R = acen[i].w;
    if (d < 0.05 || d > R) return 0.0;
    float em = dot(l, aface[i].xyz);
    if (em <= 0.0) return 0.0;
    float r = d / max(0.3 * R, 0.5);
    float g = max(au[i].w, max(av[i].w, aface[i].w));   // its gain (the tint's brightest channel x gain)
    return g * sshape.w * smoothstep(0.0, 0.35, em) * (1.0 - smoothstep(0.6 * R, R, d)) / (1.0 + r * r);
}
vec3 area_tint(int i) {
    vec3 t = vec3(au[i].w, av[i].w, aface[i].w);
    return t / max(max(t.r, max(t.g, t.b)), 1e-4);
}

// weather (§38): a light's glint on the wet ground it lights: the mirror direction of its ray off an upward face towards
// the camera, a tight lobe, as much as the light reaches there (e), on the ground only (N.y), x the wetness
vec3 wet_glint(float e, vec3 l, vec3 N, vec3 P) {
    float up = smoothstep(0.7, 0.9, N.y);
    if (up <= 0.0) return vec3(0.0);
    vec3 R = reflect(l, vec3(0.0, 1.0, 0.0));
    float s = pow(max(dot(R, normalize(eye.xyz - P)), 0.0), 28.0);
    return vec3(0.35 * tun.w * up * min(e, 1.5) * s);
}

void main() {
    ivec2 ip = ivec2(gl_FragCoord.xy);
    ivec2 mx = ivec2(textureSize(depth, 0)) - 1;
    float z = texelFetch(depth, clamp(ip, ivec2(0), mx), 0).r;
    if (z <= 0.0) discard;   // the far plane (the sky, the clear)
    vec3 P = world_at(gl_FragCoord.xy, z);
    float dist = length(P - eye.xyz);
    // the tunnel's share
    float t = tun.x * (1.0 - smoothstep(tun.y, tun.z, dist));
    float keep = 1.0;   // prod(1 - a_i)
    int n = int(eye.w + 0.5), ns = int(srange.z + 0.5), nb = int(bshape.w + 0.5), na = int(ashape.x + 0.5);
    int nf = dist > fshape.y ? int(fshape.x + 0.5) : 0;   // nightlights5: the far tier, on far pixels only
    float m = 1.0;   // the moon shadow's factor on the graded frame (SUN SHADOWS at night)
    // first whether any light reaches (cheap); the normal (four more depth taps) and the shading only where one does
    bool any = false;
    vec3 l;
    for (int i = 0; i < n && !any; ++i) any = beam_e(i, P, l) > 1e-4;
    for (int i = 0; i < ns && !any; ++i) any = street_e(i, P, l) > 1e-4;
    for (int i = 0; i < nb && !any; ++i) any = board_e(i, P, l) > 1e-4;
    for (int i = 0; i < na && !any; ++i) any = area_e(i, P, l) > 1e-4;
    for (int i = 0; i < nf && !any; ++i) any = far_e(i, P, l) > 1e-4;
    vec3 tsum = vec3(0.0);   // the lights' tints weighted by their strength
    float esum = 0.0;
    vec3 glint = vec3(0.0);   // weather: the wet ground's mirror of the lamps (added light, frame units)
    bool shadow = sun_p.w > 0.0;
    if (any || shadow) {
        // the normal from the neighbours: per axis the nearer step in depth
        float zl = texelFetch(depth, clamp(ip - ivec2(1, 0), ivec2(0), mx), 0).r;
        float zr = texelFetch(depth, clamp(ip + ivec2(1, 0), ivec2(0), mx), 0).r;
        float zu = texelFetch(depth, clamp(ip - ivec2(0, 1), ivec2(0), mx), 0).r;
        float zd = texelFetch(depth, clamp(ip + ivec2(0, 1), ivec2(0), mx), 0).r;
        vec3 dx = abs(zr - z) < abs(z - zl) ? world_at(gl_FragCoord.xy + vec2(1.0, 0.0), zr) - P : P - world_at(gl_FragCoord.xy - vec2(1.0, 0.0), zl);
        vec3 dy = abs(zd - z) < abs(z - zu) ? world_at(gl_FragCoord.xy + vec2(0.0, 1.0), zd) - P : P - world_at(gl_FragCoord.xy - vec2(0.0, 1.0), zu);
        vec3 N = cross(dy, dx);
        float nl = length(N);
        N = nl > 1e-8 ? N / nl : vec3(0.0, 1.0, 0.0);
        if (dot(N, eye.xyz - P) < 0.0) N = -N;   // towards the eye
        if (shadow) {   // as mesh.frag's receiver: ground faces only (turned up), the open road's darkening
            float up = smoothstep(0.55, 0.8, N.y);
            float sh = up > 0.0 ? up * sun_shadow_amount(sun_shadow_map, (sun_vp * vec4(P, 1.0)).xyz, sun_p) : 0.0;
            m = 1.0 - sun_p.w * sh;
        }
        if (any) {
            for (int i = 0; i < n; ++i) {
                float e = beam_e(i, P, l);
                if (e <= 1e-4) continue;
                // the road takes the beam at a grazing angle (N.L ~ 0.05): it must still light up, so the facing term
                // has a floor of 0.55 for faces the beam grazes, rising to 1 for faces turned to it, and drops to 0 for
                // faces turned away (the backs of walls and cars)
                float ndl = dot(N, -l);
                float facing = smoothstep(-0.25, 0.05, ndl) * (0.55 + 0.45 * max(ndl, 0.0));
                keep *= exp(-e * facing);   // a_i = 1 - exp(-e): never 1, so the graded frame always shows a little
                tsum += e * facing * tint.rgb;
                esum += e * facing;
                if (tun.w > 0.0) glint += wet_glint(e, l, N, P) * tint.rgb;
            }
            for (int i = 0; i < nb; ++i) {
                float e = board_e(i, P, l);
                if (e <= 1e-4) continue;
                float ndl = dot(N, -l);
                // the board's face, not its back (the fan grazes the face: lit nearly fully from a few degrees)
                float facing = smoothstep(-0.02, 0.06, ndl) * (0.75 + 0.25 * max(ndl, 0.0));
                keep *= exp(-e * facing);
                tsum += e * facing * bcol[i].rgb;   // warm, a little above the daytime colour near the fixture (1.3, 1.15, 0.95)
                esum += e * facing;
            }
            for (int i = 0; i < ns; ++i) {
                float e = street_e(i, P, l);
                if (e <= 1e-4) continue;
                e *= 1.0 - lamp_shadow(i, P, N);   // nightshadow: a car (a post) between the lamp and the ground
                if (e <= 1e-4) continue;
                float ndl = dot(N, -l);
                float facing = smoothstep(-0.25, 0.05, ndl) * (0.55 + 0.45 * max(ndl, 0.0));
                keep *= exp(-e * facing);
                tsum += e * facing * scol[i].rgb;
                esum += e * facing;
                if (tun.w > 0.0) glint += wet_glint(e, l, N, P) * scol[i].rgb;
            }
            for (int i = 0; i < nf; ++i) {   // nightlights5: the far tier
                float e = far_e(i, P, l);
                if (e <= 1e-4) continue;
                float ndl = dot(N, -l);
                float facing = smoothstep(-0.25, 0.05, ndl) * (0.55 + 0.45 * max(ndl, 0.0));
                keep *= exp(-e * facing);
                tsum += e * facing * fcol[i].rgb;
                esum += e * facing;
            }
            for (int i = 0; i < na; ++i) {   // nightlights2: the long lights
                float e = area_e(i, P, l);
                if (e <= 1e-4) continue;
                float ndl = dot(N, -l);
                float facing = smoothstep(-0.25, 0.05, ndl) * (0.55 + 0.45 * max(ndl, 0.0));
                keep *= exp(-e * facing);
                tsum += e * facing * area_tint(i);
                esum += e * facing;
                if (tun.w > 0.0) glint += wet_glint(e, l, N, P) * area_tint(i);
            }
        }
    }
    float a = 1.0 - keep;
    float A = 1.0 - m * (1.0 - t) * keep;   // the graded frame's weight is m (1 - t) keep: the tunnel, the beams, the shadow
    if (A <= 1e-4) discard;
    vec3 c = texelFetch(src, ip, 0).rgb;
    // the part of A that is the tunnel's (untinted), the rest the beams' (tinted)
    vec3 lt = esum > 1e-6 ? tsum / esum : tint.rgb;   // the lamps' tint, by their share of the light
    vec3 rgb = c * (t * keep + a * lt) / A + glint / A;
    out_color = vec4(rgb, A);
}
