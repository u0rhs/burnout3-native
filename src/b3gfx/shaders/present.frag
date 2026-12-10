#version 450
// Present [C CB3GraphicsManager::PresentDrawBuffer 0x2270B0 -> CBlit::BuildPacket 0x22B540]: the render buffer is
// drawn into the display buffer as a texture with TFX = MODULATE and vertex colour luBrightness = min(255,
// 256 * brightness), brightness 1.0 by default: every channel is multiplied by 255/128 and clamped.
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;
layout(set = 2, binding = 0) uniform sampler2D scene;
// x: brightness factor, y: dither (perf1), z: the PS2 output (ps2out, 1 on), w: its matrix (0-3); size: the output's
// width and height in pixels
layout(set = 3, binding = 0) uniform PresentUniforms { vec4 scale; vec4 size; };
// ps2out (issue #24, docs/native-renderer.md §11.1): the PS2's display buffer is PSMCT16S (DISPFB2 0x51400) and the blit
// draws into it with DTHE = 1 and DIMX = one of four matrices, the next every present (D_0049B520[lnRotate], lnRotate =
// (lnRotate + 1) % 4): each 8-bit channel plus the matrix's entry for the pixel (x & 3, y & 3), clamped, keeps its top
// 5 bits; the PCRTC shows them as 8-bit with the low 3 bits zero [L: PCSX2's 16-bit expansion, read as a reference].
// The PS2's pixel is the 640 x 448 frame's (the dither's grid scaled to the output, its 4:3 pixel 448 / 480 as wide as
// it is high).
const uvec2 kDimx[4] = uvec2[4](uvec2(0x71603524u, 0x60712435u), uvec2(0x04156273u, 0x15047362u),
                                uvec2(0x53421706u, 0x42530617u), uvec2(0x26374051u, 0x37265140u));
void main() {
    vec3 c = min(texture(scene, v_uv).rgb * scale.x, vec3(1.0));
    if (scale.z > 0.5) {
        // the GS's 8-bit result of the blit: the render buffer's byte x luBrightness >> 7
        const vec3 ct = floor(texture(scene, v_uv).rgb * 255.0 + 0.5);
        const vec3 v8 = min(floor(ct * (scale.x * 128.0) / 128.0), vec3(255.0));
        const float px = floor(gl_FragCoord.x * 480.0 / size.y), py = floor(gl_FragCoord.y * 448.0 / size.y);
        const uvec2 m = kDimx[int(scale.w) & 3];
        const uint row = uint(py) & 3u, col = uint(px) & 3u;
        const uint word = row < 2u ? m.x : m.y;
        uint e = (word >> ((row & 1u) * 16u + col * 4u)) & 7u;
        const float d = e >= 4u ? float(e) - 8.0 : float(e);
        const vec3 q = floor(clamp(v8 + d, 0.0, 255.0) / 8.0);
        out_color = vec4(q * 8.0 / 255.0, 1.0);
        return;
    }
    if (scale.y > 0.0) {
        const float bayer[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);
        ivec2 p = ivec2(gl_FragCoord.xy) & 3;
        c = clamp(c + ((bayer[p.y * 4 + p.x] + 0.5) / 16.0 - 0.5) * scale.y / 255.0, 0.0, 1.0);
    }
    out_color = vec4(c, 1.0);
}
