#version 450
// SPDX-License-Identifier: GPL-3.0-only
// solo: a 3D stage's corner (port/stage3d.cpp): its place through the fight's camera, its light already in its colour
layout(location = 0) in vec3 place;
layout(location = 1) in vec3 uvIn;
layout(location = 2) in vec4 colourIn;
layout(set = 1, binding = 0) uniform View {
    mat4 view;
    // (Scene3dFile::Whole: with w 1 the camera moves this corner by whole pixels, as many as its distance says, so that what
    // faces the camera is always the same pixels and only moves)
    vec4 metre;   // columns and lines a metre is, a metre away; how far the eye is before the fighters; w
    vec4 middle;  // the column and line the eye looks at; how far across it is; how far up it went
    vec4 picture; // the picture's width under its zoom, its zoom up, its lines, and the line that zoom is about
    vec4 eye;     // its height; the nearest and furthest drawn
    mat4 move;    // (what moves, in real metres: `view` then goes from those)
};
layout(location = 0) out vec3 uv;
layout(location = 1) out vec4 colour;
layout(location = 2) out vec4 ground; // (over the ground, in real metres: where it is, and where it was when its picture was made)
void main() {
    uv = uvIn;
    colour = colourIn;
    ground = vec4(0.0);
    if (move[3][3] != 0.0) {
        const vec4 now = move * vec4(place, 1.0);
        ground = vec4(now.xy, place.xy);
        gl_Position = view * now;
        return;
    }
    if (metre.w == 0.0) {
        gl_Position = view * vec4(place, 1.0);
        return;
    }
    const float away = place.y + metre.z;
    const vec2 one = metre.xy / away;
    const float column = middle.x + place.x * one.x - floor(middle.z * one.x + 0.5);
    const float line = middle.y + (eye.x - place.z) * one.y + floor(middle.w * one.y + 0.5);
    gl_Position = vec4(2.0 * column / picture.x - 1.0, 1.0 - 2.0 * ((line + picture.w) / picture.y - picture.w) / picture.z, 0.0, 1.0) * away;
    gl_Position.z = eye.z / (eye.z - eye.y) * (away - eye.y);
}
