#version 450
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp); from spelunkomp.
// The live blurred backdrop beside the picture (Side art: Blurred game, port/present.cpp's backdrop): the game's picture
// smaller and smaller, then blurred, then stretched over the window to cover it. One pass of it:
//   map: the part of the source drawn, uv = v_uv * map.xy + map.zw (the cover's crop when it goes into the window)
//   blur: xy the distance between the taps in the source's uv (0, 0: one tap, a plain smaller copy: a linear tap
//         between four texels is their mean), z how bright (the dimming)
layout(set = 2, binding = 0) uniform sampler2D picture;
layout(set = 3, binding = 0) uniform Params {
    vec4 blur;
    vec4 map;
    vec4 look[3]; // (solo: as present.frag's, when blur.w is over 0)
} u;
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_colour;

void main() {
    const vec2 at = v_uv * u.map.xy + u.map.zw;
    vec3 c = texture(picture, at).rgb;
    if (u.blur.x != 0.0 || u.blur.y != 0.0) {
        const float w[5] = float[](0.2270270270, 0.1945945946, 0.1216216216, 0.0540540541, 0.0162162162);
        c *= w[0];
        for (int i = 1; i < 5; i++) {
            const vec2 d = u.blur.xy * float(i);
            c += (texture(picture, at + d).rgb + texture(picture, at - d).rgb) * w[i];
        }
    }
    if (u.blur.w > 0.0) {
        const vec4 was = vec4(c, 1.0);
        c = clamp(vec3(dot(u.look[0], was), dot(u.look[1], was), dot(u.look[2], was)), 0.0, 1.0);
    }
    o_colour = vec4(c * u.blur.z, 1.0);
}
