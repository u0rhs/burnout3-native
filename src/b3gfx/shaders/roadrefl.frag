#version 450
// ROAD REFLECTIONS (roadrefl, FrameParams::RoadRefl; off by default): the road mirrors the finished 3D picture.
//   mode 0  the trace, at a share of the frame's size: for a road pixel (the mask: mesh.frag's ROAD_MASK redraw), the
//           view ray reflected about the road's normal (the face's, rippled in the rain, jittered by the road's
//           roughness on a 4 x 4 ordered pattern the blur cancels) is marched through the world in growing steps, each
//           projected on the frame's depth: the first point behind the surface the depth holds, within the step's
//           thickness, refined by halving, is the hit; its colour is the frame's there. A ray that leaves the picture
//           over the sky takes the sky's colour where it left; over anything else the picture's colour where it left, at
//           a low weight. Out: rgb x w, w (the hit's confidence: the screen's edges and the distance fade it).
//   mode 1  the blur along the screen's vertical (the long streaks a wet street draws under every light), its length
//           by the mirror's sharpness (mask g: a dry road long and soft, a wet one shorter, a puddle sharp); weighted, so
//           the pixels outside the road (w 0) take nothing from it
//   mode 2  the same, along the horizontal (short)
//   mode 3  the composite over the frame (full size, in the scene pass: ONE / ONE on RGB; alpha MAX with 0, which clears
//           the particles' marks before the 2D stage and keeps every other alpha): the mask's
//           reflectivity x the blurred reflection (the weighted mean of the road's rays around the pixel)
//   mode 4  its debug view: red the reflectivity, green the hits' weight; mode 5 the reflection itself on the road
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;
layout(set = 2, binding = 0) uniform sampler2D depth;   // mode 0: the frame's depth (nearest); 1-4: the reflection (linear)
layout(set = 2, binding = 1) uniform sampler2D mask;    // the road mask: r reflectivity, g sharpness, b / a the normal's x / z
layout(set = 2, binding = 2) uniform sampler2D colour;  // mode 0: the frame (linear)
layout(set = 3, binding = 0) uniform RoadReflUniforms {
    mat4 inv;      // the inverse view-projection
    mat4 vp;       // the view-projection
    vec4 a;        // x mode, y steps, z the first step (m), w the time (s)
    vec4 b;        // xy the mask's / frame's texel (uv), zw this pass's source texel (uv)
    vec4 eye;      // xyz the camera, w the wetness (the ripples)
    vec4 sky;      // rgb the fallback sky (frame units), w the blur's length scale (source pixels)
    vec4 lim;      // glarefix: x the most the composite adds per channel (frame units)
    vec4 hl;       // the highlights: x the boost of the reflected light's bright part (the frame is not HDR: a lamp is
                   // clipped near white, so a few per cent of Fresnel would lose it), y / z where it starts / is full (luma,
                   // frame units), w the boosted colour's ceiling (frame units)
};

vec3 world(vec2 uv, float d) {
    vec4 p = inv * vec4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, d, 1.0);
    return p.xyz / p.w;
}

// 4 x 4 ordered values (0..15)/16 (Bayer)
float bayer4(ivec2 p) {
    const float m[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);
    return m[(p.y & 3) * 4 + (p.x & 3)] / 16.0;
}

void main() {
    int mode = int(a.x + 0.5);
    if (mode == 0) {
        vec4 m = textureLod(mask, v_uv, 0.0);
        if (m.r <= 0.002) { out_color = vec4(0.0); return; }
        float d = textureLod(depth, v_uv, 0.0).r;
        if (!(d > 0.0)) { out_color = vec4(0.0); return; }
        vec3 P = world(v_uv, d);
        vec3 N = vec3(m.b * 2.0 - 1.0, 0.0, m.a * 2.0 - 1.0);
        N.y = sqrt(max(0.0, 1.0 - dot(N.xz, N.xz)));
        float rough = 1.0 - m.g;
        // the road's roughness: the normal tilted on an ordered pattern (the blur averages it)
        float j = bayer4(ivec2(gl_FragCoord.xy));
        float ang = 6.2831853 * fract(j * 2.618 + 0.25);
        N.xz += vec2(cos(ang), sin(ang)) * (0.03 + 0.05 * rough) * rough * sqrt(fract(j * 7.0 + 0.5));
        // the rain's ripples on the water (world-anchored, moving)
        if (eye.w > 0.0) {
            vec2 q = P.xz * 3.0;
            float t = a.w;
            vec2 g = vec2(sin(q.x * 1.7 + q.y * 0.4 + t * 3.1) + sin(q.x * 3.1 - q.y * 1.3 - t * 2.3),
                          sin(q.y * 1.9 - q.x * 0.6 + t * 2.7) + sin(q.y * 2.9 + q.x * 1.1 + t * 1.9));
            N.xz += g * 0.012 * eye.w;
        }
        N = normalize(N);
        vec3 V = normalize(P - eye.xyz);
        vec3 R = reflect(V, N);
        if (R.y < 0.02) R = normalize(vec3(R.x, 0.02, R.z));
        float dist0 = length(P - eye.xyz);
        int steps = int(a.y + 0.5);
        float s = a.z * (0.5 + j) * max(1.0, dist0 * 0.02);   // (a far pixel starts further out)
        float s_prev = 0.0;
        float grow = steps > 20 ? 1.22 : 1.45;
        vec2 huv = vec2(-1.0);
        float conf = 0.0;
        vec2 last_uv = v_uv;
        bool last_sky = false;
        bool exited = false;
        for (int i = 0; i < 48; ++i) {
            if (i >= steps) break;
            vec3 Q = P + R * s;
            vec4 c = vp * vec4(Q, 1.0);
            if (c.w <= 0.0) { exited = true; break; }
            vec2 uv = vec2(c.x / c.w * 0.5 + 0.5, 0.5 - c.y / c.w * 0.5);
            if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) { exited = true; break; }
            float dz = textureLod(depth, uv, 0.0).r;
            last_uv = uv;
            last_sky = !(dz > 0.0);
            if (!last_sky) {
                vec3 S = world(uv, dz);
                float ds = length(S - eye.xyz), dq = length(Q - eye.xyz);
                float thick = max(0.4, (s - s_prev) * 1.5);
                if (dq > ds && dq - ds < thick) {
                    // refine between the last point in front and this one
                    float lo = s_prev, hi = s;
                    vec2 buv = uv;
                    for (int k = 0; k < 5; ++k) {
                        float mid = 0.5 * (lo + hi);
                        vec3 Qm = P + R * mid;
                        vec4 cm = vp * vec4(Qm, 1.0);
                        vec2 um = vec2(cm.x / cm.w * 0.5 + 0.5, 0.5 - cm.y / cm.w * 0.5);
                        float dm = textureLod(depth, um, 0.0).r;
                        bool behind = dm > 0.0 && length(Qm - eye.xyz) > length(world(um, dm) - eye.xyz);
                        if (behind) { hi = mid; buv = um; } else lo = mid;
                    }
                    huv = buv;
                    conf = 1.0;
                    break;
                }
            }
            s_prev = s;
            s *= grow;
        }
        vec3 col;
        if (conf > 0.0) {
            vec4 hc = textureLod(colour, huv, 0.0);
            col = hc.rgb;
            // sparkrefl: a particle's mark (the frame alpha below 0: sparks, fire; b3gfx kParticleMark x their alpha) --
            // mostly left out (a scrape's shower of sparks mirrored in a wet road read as a glare patch) and not boosted
            float spark = clamp(-hc.a * 0.25, 0.0, 1.0);
            // (held at hl.w: lit signs already near white would otherwise smear the road)
            // glarefix: the boost only where the road reflects little (it is there so a few per cent of Fresnel do not lose
            // the lights); a wet road or a puddle near a mirror takes the light as it is (an oncoming car's headlights x7 on
            // the wet tunnel road made a blinding patch)
            float weak = 1.0 - smoothstep(0.05, 0.35, m.r);
            col = min(col * (1.0 + hl.x * weak * (1.0 - spark) * smoothstep(hl.y, hl.z, dot(col, vec3(0.299, 0.587, 0.114)))), max(col, vec3(hl.w)));
            col *= 1.0 - 0.9 * spark;
            vec2 e = min(huv, 1.0 - huv);
            conf = mix(0.35, 1.0, smoothstep(0.0, 0.06, e.x) * smoothstep(0.0, 0.04, e.y));   // (less sure at the screen's edge)
        } else if (last_sky) {
            col = textureLod(colour, last_uv, 0.0).rgb;   // the sky where the ray left the picture (or ran out)
            conf = 1.0;
        } else {
            // left the picture (or ran out) over something else: what is drawn where it left, weakly (never the fallback
            // sky's colour: at night that is the pale horizon, a ghost on the road under the buildings' reflections)
            col = textureLod(colour, last_uv, 0.0).rgb;
            conf = 0.3;
        }
        out_color = vec4(col * conf, conf);
        return;
    }
    if (mode == 1 || mode == 2) {
        vec4 m = textureLod(mask, v_uv, 0.0);
        float sharp = m.g;
        // the kernel's half length in source pixels: dry long, wet shorter, a puddle nearly none
        // (a puddle keeps a little: thin things alternately hit and missed by neighbouring rays would speckle it)
        float len = mode == 1 ? sky.w * mix(1.0, 0.45, smoothstep(0.0, 0.6, sharp)) * (1.0 - 0.7 * smoothstep(0.7, 1.0, sharp))
                              : sky.w * 0.18 * (1.0 - 0.5 * smoothstep(0.3, 1.0, sharp));
        vec2 dir = mode == 1 ? vec2(0.0, b.w) : vec2(b.z, 0.0);
        vec4 acc = vec4(0.0);
        float wsum = 0.0;
        const int K = 6;
        for (int k = -K; k <= K; ++k) {
            float x = float(k) / float(K);
            float w = exp(-2.5 * x * x);
            acc += w * textureLod(depth, v_uv + dir * (x * len), 0.0);
            wsum += w;
        }
        out_color = acc / wsum;
        return;
    }
    vec4 m = textureLod(mask, v_uv, 0.0);
    vec4 r = textureLod(depth, v_uv, 0.0);
    if (mode == 4) { out_color = vec4(m.r, r.a, 0.0, 0.0); return; }
    if (mode == 5) { out_color = vec4(m.r > 0.0 ? r.rgb / max(r.a, 1e-4) : vec3(0.0), 0.0); return; }
    // the blurred sums are weighted (rgb x w, w; 0 outside the road): their ratio is the weighted mean of the road's rays
    // glarefix: what is added held at lim.x (frame units): a mirrored light is a streak on the road, never a patch brighter
    // than white, and what the bloom reads stays bounded
    out_color = vec4(min(m.r * r.rgb / max(r.a, 1e-4), vec3(lim.x)), 0.0);
}
