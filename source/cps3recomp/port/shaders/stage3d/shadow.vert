#version 450
// SPDX-License-Identifier: GPL-3.0-only
// solo: a fighter's shadow on a 3D stage's floor (port/stage3d.cpp): a square around its round
layout(set = 1, binding = 0) uniform View {
    mat4 view;
    vec4 place; // where its middle is across the stage, its half width in metres, half how deep it is; and whether the floor is not level but a relief's
};
layout(location = 0) out vec2 at;
layout(location = 1) out vec2 there; // (metres: across the stage, and from the line the fighters stand on)
void main() {
    at = vec2((gl_VertexIndex & 1) * 2 - 1, (gl_VertexIndex >> 1) * 2 - 1);
    there = vec2(place.x + at.x * place.y, at.y * (place.w == 0.0 ? place.z : place.y * 0.2));
    if (place.w == 0.0) {
        gl_Position = view * vec4(place.x + at.x * place.y, at.y * place.z, 0.0, 1.0);
        return;
    }
    // (upright where the fighters stand, a fifth as high as wide, over whatever is there: only the floor is)
    gl_Position = view * vec4(place.x + at.x * place.y, 0.0, -at.y * place.y * 0.2, 1.0);
    gl_Position.z = 0.0;
}
