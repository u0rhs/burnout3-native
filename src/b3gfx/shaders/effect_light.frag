#version 450
// Add light to the resolved scene before reflections and bloom. No hardware ray queries.
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;
layout(set = 2, binding = 0) uniform sampler2D colour;
layout(set = 2, binding = 1) uniform sampler2D depth;
layout(set = 3, binding = 0, std140) uniform Rays {
    mat4 inv;
    vec4 eye;
    vec4 lamp[2];
    vec4 axis[2];
    vec4 meta;
    vec4 tri[192];
    vec4 box[32];
    vec4 tint;
    vec4 centre;
    vec4 sparks[8];
    vec4 side;
};
vec3 world(vec2 uv, float z) {
    vec4 q = inv * vec4(uv.x * 2. - 1., 1. - uv.y * 2., z, 1.);
    return q.xyz / q.w;
}
bool blocked(vec3 o, vec3 d, float end) {
    // Double-sided Moller-Trumbore. Positions and distances are world metres.
    for (int k = 0; k < int(meta.x) * 3; k += 3) {
        vec3 e = tri[k + 1].xyz, f = tri[k + 2].xyz, p = cross(d, f);
        float det = dot(e, p);
        if (abs(det) < 1.e-7) continue;
        vec3 s = o - tri[k].xyz;
        float u = dot(s, p) / det;
        if (u < 0. || u > 1.) continue;
        vec3 q = cross(s, e);
        float v = dot(d, q) / det;
        if (v < 0. || u + v > 1.) continue;
        float t = dot(f, q) / det;
        if (t > .035 && t < end) return true;
    }
    for (int k = 0; k < int(meta.y) * 4; k += 4) {
        vec3 rel = o - box[k].xyz;
        mat3 basis = mat3(box[k + 1].xyz, box[k + 2].xyz, box[k + 3].xyz);
        vec3 extent = vec3(box[k + 1].w, box[k + 2].w, box[k + 3].w);
        vec3 start = rel * basis, dir = d * basis;
        vec3 r = mix(vec3(-1.), vec3(1.), greaterThanEqual(dir, vec3(0.))) / max(abs(dir), vec3(.000001));
        vec3 x = (-extent - start) * r, y = (extent - start) * r;
        vec3 lo = min(x, y), hi = max(x, y);
        float tmin = max(max(lo.x, lo.y), lo.z), tmax = min(min(hi.x, hi.y), hi.z);
        if (tmin > .035 && tmin < min(tmax, end)) return true;
    }
    return false;
}
vec3 offsetPos(ivec2 ip, ivec2 dp, float z, vec2 stepUV, ivec2 mx, vec2 uv) {
    float a = texelFetch(depth, clamp(ip + dp, ivec2(0), mx), 0).r;
    float b = texelFetch(depth, clamp(ip - dp, ivec2(0), mx), 0).r;
    return abs(a - z) < abs(b - z) ? world(uv + stepUV, a) : world(uv - stepUV, b);
}

vec3 turboLight(int i, vec3 p, vec3 n, vec3 v, vec3 l, float dd, float nl) {
    float facing = dot(-l, axis[i].xyz);
    float shield = smoothstep(-.24, .0, facing);
    if (shield <= 0.) return vec3(0.);
    float across = abs(dot(p - centre.xyz, side.xyz));
    float wall = (1. - smoothstep(.38, .76, abs(n.y))) * smoothstep(centre.w, centre.w + .30, across) *
                 smoothstep(.20, .75, abs(dot(n, side.xyz)));
    if (wall < .001 && dd >= 1.95 * 1.95) return vec3(0.);
    float close = max(0., 1. - dd / (1.95 * 1.95));
    float farFall = max(0., 1. - dd / (4.65 * 4.65));
    float nearPower = .17 * close * close;
    float wallPower = 1.38 * farFall * farFall * smoothstep(.35, 1.25, dd);
    float energy = lamp[i].w * shield * mix(nearPower, max(nearPower, wallPower), wall) / (dd + .36);
    if (energy * nl < .0005) return vec3(0.);
    vec3 o = p + .045 * n, ray = lamp[i].xyz - o;
    float d = length(ray);
    if (d > .18 && blocked(o, ray / d, d - .085)) return vec3(0.);
    float nh = clamp(dot(n, normalize(l + v)), 0., 1.);
    float response = (nl + .48 * pow(nh, 42.)) * mix(mix(.32, .94, smoothstep(.48, .91, n.y)), .92, wall);
    // Wet pavement widens the highlight. No extra light on the exhaust mesh itself.
    response += meta.z * .52 * pow(nh, 19.) * smoothstep(.7, .95, n.y);
    float radius = smoothstep(0., 1.4, dd);
    vec3 hue = mix(vec3(.34, .52, 1.), vec3(.11, .28, 1.), radius);
    if (tint.w > 2.5)
        hue = tint.rgb;
    else if (tint.w > 1.5)
        hue = mix(vec3(1., .24, .065), vec3(1., .036, .01), radius);
    // A narrow reflection of the flame, stronger on a wet receiver.
    float alignment = clamp(dot(reflect(-v, n), l), 0., 1.);
    response += pow(alignment, mix(20., 56., meta.z)) * (1.1 + 2.6 * meta.z);
    vec3 contribution = hue * energy * response;
    // Bound the added luminance even for custom flame colours.
    float graze = 1. - clamp(dot(n, v), 0., 1.);
    float limit = nl + .48 * pow(nh, 42.) +
                  smoothstep(.72, .955, n.y) * (1.34 * nl + (.80 + 2.6 * graze * graze) * pow(nh, 18.) * (1. + .32 * meta.z));
    const vec3 Y = vec3(.2126, .7152, .0722);
    float fall = mix(max(0., 1. - dd / (4.2 * 4.2)), farFall, wall);
    float reference = .68 * fall * fall * limit * dot(vec3(1., .008, .002), Y) / (dd + .36);
    // Keep the fall-off as the boost ends, even where the colour is capped.
    return contribution * min(1.30, .78 * min(lamp[i].w, 1.) * reference / max(dot(contribution, Y), 1.e-7));
}

vec3 sparkDelta(vec3 p, vec3 n, vec3 v, vec3 c) {
    float air = 0., road = 0., glints = 0.;
    vec3 reflected = reflect(-v, n);
    for (int k = 0; k < int(tint.x); k++) {
        vec4 s = sparks[k];
        vec3 ray = s.xyz - p;
        float dd = dot(ray, ray), power = abs(s.w);
        bool contact = s.w < 0.;
        float radius = contact ? 1.62 : 1.54 + 1.48 * power;
        if (dd >= radius * radius || dd < .00001 || power < .001) continue;
        float nl = max(0., (dot(n, ray) + .045) * inversesqrt(.015 + dd));
        if (nl < .005) continue;
        float fall = 1. - dd / (radius * radius);
        float e = power * fall * fall * nl / (.16 + dd);
        if (contact) e *= smoothstep(.55, .88, n.y) * (1. - smoothstep(.22, .44, abs(ray.y)));
        if (e < .003 && fall < .05) continue;
        vec3 origin = p + .035 * n, path = s.xyz - origin;
        float d = length(path);
        if (d > .115 && blocked(origin, path / d, d - .055)) continue;
        // The narrow glint and the wash share the same visibility result.
        vec3 l = ray * inversesqrt(dd);
        float wet = meta.z * smoothstep(.15, .80, abs(n.y));
        float alignment = clamp(dot(l, reflected), 0., 1.);
        float lobe = pow(alignment, mix(22., 88., wet));
        vec2 along = reflected.xz / max(.001, length(reflected.xz));
        float axial = dot(ray.xz, along);
        float across = dot(ray.xz, vec2(-along.y, along.x));
        float spread = wet * smoothstep(.32, .75, n.y) * smoothstep(.05, .46, axial)
                     * exp2(-across * across / (.018 + .016 * dd) - 5. * abs(reflected.y - l.y));
        if (!contact || e > 0.)
            glints += power * fall * (fall * lobe * mix(.36, 1.62, wet) + 1.62 * spread) / (1. + .32 * dd);
        // A broad glint for wet horizontal receivers. Leave the existing SSR pass untouched.
        vec3 h = normalize(ray * inversesqrt(dd) + v);
        e *= 1. + meta.z * .42 * pow(clamp(dot(n, h), 0., 1.), 18.) * smoothstep(.6, .95, n.y);
        if (contact)
            road += e;
        else
            air += e;
    }
    if (road > 0.) air = mix(air, .055 * (1. - exp2(-3. * air)), smoothstep(0., .045, road));
    float sum = air + .66 * (1. - exp2(-3.43 * road));
    vec3 gain = (.20 + .80 * sqrt(c)) * vec3(1., .47, .11);
    vec3 delta = .65 * gain * (1. - exp2(-1.84 * sum));
    delta += vec3(1., .57, .19) * (.65 * (1. - exp2(-2.35 * glints)));
    // Compress only the top of the response when several glints coincide.
    // Leave room for the original streaks and the native bloom pass.
    vec3 room = 1. - c;
    vec3 added = meta.w * delta * (1. - smoothstep(vec3(.74), vec3(1.), c));
    vec3 peak = max(added - .6 * room, vec3(0.));
    return min(room, added - peak * peak / (.38 * room + peak + 1.e-6));
}

void main() {
    ivec2 ip = ivec2(gl_FragCoord.xy), sz = textureSize(depth, 0);
    float z = texelFetch(depth, ip, 0).r;
    if (z <= 0.) discard;
    vec2 stepUV = 1. / vec2(sz), uv = gl_FragCoord.xy * stepUV;
    vec3 P = world(uv, z);
    bool spark = tint.w == 4.;
    float reach = spark ? lamp[0].w : 4.65;
    if (distance(P, lamp[0].xyz) > reach && (lamp[1].w == 0. || distance(P, lamp[1].xyz) > reach)) discard;
    if (spark) {
        bool nearLight = false;
        for (int i = 0; i < int(tint.x); i++) {
            float r = sparks[i].w < 0. ? 1.62 : 1.54 + 1.48 * sparks[i].w;
            vec3 delta = P - sparks[i].xyz;
            if (dot(delta, delta) < r * r) {
                nearLight = true;
                break;
            }
        }
        if (!nearLight) discard;
    }
    vec3 dx = offsetPos(ip, ivec2(1, 0), z, vec2(stepUV.x, 0), sz - 1, uv) - P;
    vec3 dy = offsetPos(ip, ivec2(0, 1), z, vec2(0, stepUV.y), sz - 1, uv) - P;
    vec3 N = cross(dy, dx);
    if (dot(N, N) < 1.e-18) discard;
    vec3 V = normalize(eye.xyz - P);
    N = normalize(N);
    if (dot(N, V) < 0.) N = -N;
    if (spark) {
        vec3 src = clamp(texelFetch(colour, ip, 0).rgb * (255. / 128.), 0., 1.);
        out_color = vec4(sparkDelta(P, N, V, src) * (128. / 255.), 0.);
        return;
    }
    vec3 exhaust = vec3(0.);
    for (int i = 0; i < 2; ++i) {
        if (lamp[i].w <= 0.) continue;
        vec3 delta = lamp[i].xyz - P;
        float dd = dot(delta, delta);
        if (dd > reach * reach || dd < .00001) continue;
        vec3 L = delta * inversesqrt(dd);
        float nl = dot(N, L);
        if (nl <= 0.) continue;
        exhaust += turboLight(i, P, N, V, L, dd, nl);
    }
    if (all(lessThanEqual(exhaust, vec3(0.)))) discard;
    // The port's 3D framebuffer stores half-value display RGB. Accumulate only
    // the linear-light change, so the existing bloom, road SSR and HUD stay native.
    vec3 c = clamp(texelFetch(colour, ip, 0).rgb * (255. / 128.), 0., 1.);
    vec3 base = pow(c, vec3(2.2));
    vec3 e = exhaust;
    e *= vec3(.022 + .021 * smoothstep(.0, .08, max(base.r, max(base.g, base.b)))) + .25 * sqrt(base);
    vec3 lit = base + (1. - base) * (1. - exp(-e));
    vec3 added = max(vec3(0.), pow(lit, vec3(1. / 2.2)) - c);
    out_color = vec4(min(1. - c, meta.w * added) * (128. / 255.), 0.);
}
