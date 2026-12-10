#version 450
// LAMP HAZE (lamphaze, FrameParams::Night::haze_*; off by default): the light the air scatters round the street lamps at
// night, strongest in the rain.
//   mode 0  at a share of the frame's size: per pixel the view ray from the camera to the surface the frame's depth holds
//           (the sky: out to `p.y` m); for each lamp, the single scattering towards the eye along that ray in closed form:
//           the integral of 1 / r^2 over the ray, (atan((T - c) / h) - atan(-c / h)) / h, h the ray's nearest distance to
//           the lamp and c where along the ray that is -- weighted by the lamp's downward cone at that nearest point (a
//           soft cone of light under the lamp, a dim halo round it), a forward-scatter phase (Henyey-Greenstein, so
//           looking towards a lamp is brighter than past it), its reach (none beyond 1.1 x the lamp's height: local,
//           never a wash over the map) and its tint. The sum x the density x the gain, softly held at the cap per pixel (a
//           tunnel's many lamps do not fill it with fog). Out: rgb.
//   mode 1  the composite: the result upsampled (bilinear) and added over the frame (ONE / ONE on RGB, alpha kept).
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;
layout(set = 2, binding = 0) uniform sampler2D depth;   // mode 0: the frame's depth (reverse-Z, nearest); 1: the haze
layout(set = 3, binding = 0) uniform HazeUniforms {
    mat4 inv;         // the inverse view-projection
    vec4 eye;         // xyz the camera, w the lamp count
    vec4 p;           // x mode, y the sky's ray length (m), z the phase's g, w the cap
    vec4 k;           // x density x gain, y the cone's cos inner, z its cos outer, w the reference lamp height (m, x lcol.w)
    vec4 lpos[32];    // xyz the lamp, w its gain (the cap's fade)
    vec4 lcol[32];    // rgb its tint, w its pool's scale (its height)
    vec4 ldir[32];    // xyz its pool's axis (down unless the lights file turns it)
};

void main() {
    if (p.x > 0.5) {
        out_color = vec4(textureLod(depth, v_uv, 0.0).rgb, 0.0);
        return;
    }
    float d = textureLod(depth, v_uv, 0.0).r;
    vec4 w = inv * vec4(v_uv.x * 2.0 - 1.0, 1.0 - v_uv.y * 2.0, d > 0.0 ? d : 1e-6, 1.0);
    vec3 P = w.xyz / w.w;
    vec3 E = eye.xyz;
    vec3 D = P - E;
    float T = length(D);
    D /= max(T, 1e-4);
    if (!(d > 0.0)) T = p.y;
    T = min(T, p.y);
    vec3 sum = vec3(0.0);
    int n = int(eye.w + 0.5);
    float g = p.z, g2 = g * g;
    for (int i = 0; i < 32; ++i) {
        if (i >= n) break;
        vec3 L = lpos[i].xyz - E;
        float c = dot(L, D);
        float h2 = dot(L, L) - c * c;
        // (the lit air reaches about the lamp's height round it: the cone down to the road; the pool's own fade, 24 m x
        // its scale, would let every ray pass "near" dozens of lamps -- a wash over the whole picture)
        float reach = 1.1 * k.w * lcol[i].w;
        if (h2 > reach * reach) continue;
        float h = sqrt(max(h2, 0.04));
        float I = (atan((T - c) / h) - atan(-c / h)) / h;
        if (I <= 0.0) continue;
        // the ray's nearest point to the lamp (within the ray), the cone and the phase there
        vec3 Q = D * clamp(c, 0.0, T) - L;   // (from the lamp)
        float q = length(Q);
        vec3 l = Q / max(q, 1e-4);
        float cone = mix(0.08, 1.0, smoothstep(k.z, k.y, dot(l, ldir[i].xyz)));
        float ct = dot(l, -D);
        float ph = (1.0 - g2) / pow(1.0 + g2 - 2.0 * g * ct, 1.5);   // (x 4 pi: 1 is isotropic)
        float near = 1.0 - smoothstep(0.6 * reach, reach, h);
        // the wet air's extinction: the lamp's light fades over its way to the ray (h) and the glow over its way to the
        // eye (c), so a street of lamps glows round each, not as one wash along it
        float ext = exp(-0.18 * h - 0.015 * max(c, 0.0));
        sum += lcol[i].rgb * (lpos[i].w * I * cone * ph * near * ext);
    }
    vec3 s = sum * k.x;
    s = s / (1.0 + s / max(p.w, 1e-3));   // the soft cap (a tunnel's many lamps stay under it)
    out_color = vec4(s, 1.0);
}
