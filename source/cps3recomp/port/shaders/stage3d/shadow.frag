#version 450
// SPDX-License-Identifier: GPL-3.0-only
// solo: a fighter's shadow: how much of the floor's colour is left in its round (what the game's own shadow leaves). Where two
// meet they are one shape, no darker, as the game's: each leaves out what one before it has covered
layout(location = 0) in vec2 at;
layout(location = 1) in vec2 there;
layout(set = 3, binding = 0) uniform Dark {
    vec4 left;      // (w: how many came before)
    vec4 before[8]; // (each one's middle across, half its width, half how deep it is)
};
layout(location = 0) out vec4 pixel;
void main() {
    if (dot(at, at) > 1.0) {
        discard;
    }
    for (int i = 0; i < int(left.w) && i < 8; i++) {
        const vec2 in_ = vec2(there.x - before[i].x, there.y) / before[i].yz;
        if (dot(in_, in_) <= 1.0) {
            discard;
        }
    }
    pixel = vec4(left.rgb, 1.0);
}
