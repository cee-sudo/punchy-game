#version 450
// SPDX-License-Identifier: GPL-3.0-only
// solo: a 3D stage's pixel (port/stage3d.cpp): a texel of its texture as it is, times its light; a hole where it has one
layout(location = 0) in vec3 uv; // (texels times what uv.z is: divided here, so that a picture lies on a thing as thrown on it)
layout(location = 1) in vec4 colour;
layout(location = 2) in vec4 ground;
layout(set = 2, binding = 0) uniform sampler2D art;
layout(set = 3, binding = 0) uniform How {
    ivec4 how;     // in texels; each line moves by whole pixels; how many sizes its picture has; Scene3dFile::Flag
    vec4 more;     // how bright it is now; the light where no lamp is; how many lamps
    vec4 drift;    // how far its picture has moved over it
    vec4 lamp[16]; // where over the ground, how strong, how wide
};
layout(location = 0) out vec4 pixel;
float lit(vec2 at) {
    float sum = more.y;
    for (int i = 0; i < int(more.z); i++) {
        const vec2 off = (at - lamp[i].xy) / lamp[i].w;
        sum += lamp[i].z / (1.0 + dot(off, off));
    }
    return sum;
}
void main() {
    const vec2 at = uv.xy / uv.z + drift.xy;
    vec4 c;
    if (how.x != 0) {
        int level = 0;
        if (how.z > 1) {
            const vec2 a = dFdx(at), b = dFdy(at);
            // (between how much of the picture a pixel covers, and how far it reaches over it: fine ribs do not shimmer, and what is
            // seen from the side is not washed out)
            level = clamp(int(floor(0.25 * log2(max(abs(a.x * b.y - a.y * b.x), 1e-6)) + 0.25 * log2(max(max(dot(a, a), dot(b, b)), 1e-6)) + 0.5)), 0, how.z - 1);
        }
        ivec2 texel = ivec2(floor(at / float(1 << level)));
        if (how.y != 0) {
            texel.x = int(floor(gl_FragCoord.x) + floor(at.x - gl_FragCoord.x + 0.5));
        }
        const ivec2 size = textureSize(art, level);
        if (drift.xy != vec2(0.0)) {
            texel = ivec2(mod(vec2(texel), vec2(size)));
        }
        c = texelFetch(art, clamp(texel, ivec2(0), size - 1), level) * colour;
        if ((how.w & 32) != 0) { // (Fine: what goes past with fine lines on it, looked at in four places of each pixel so that they do not shimmer)
            const vec2 a = dFdx(at), b = dFdy(at);
            level = clamp(int(floor(0.25 * log2(max(abs(a.x * b.y - a.y * b.x), 1e-6)) + 0.25 * log2(max(max(dot(a, a), dot(b, b)), 1e-6)) + 0.75)), 0, how.z - 1);
            const ivec2 most = textureSize(art, level) - 1;
            c = vec4(0.0);
            for (int i = 0; i < 4; i++) {
                const vec2 off = a * (float(i & 1) * 0.5 - 0.25) + b * (float(i >> 1) * 0.5 - 0.25);
                c += texelFetch(art, clamp(ivec2(floor((at + off) / float(1 << level))), ivec2(0), most), level) * 0.25;
            }
            c *= colour;
        }
    } else {
        c = textureLod(art, at, 0.0) * colour;
    }
    if ((how.w & 24) != 0) { // (air)
        if (c.a <= 0.0) {
            discard;
        }
        pixel = vec4(c.rgb, c.a * more.x);
        return;
    }
    if (c.a < 0.5) {
        discard;
    }
    float light = more.x;
    if ((how.w & 2) != 0) {
        light *= lit(ground.xy) / lit(ground.zw);
    } else if ((how.w & 4) != 0) {
        light *= lit(ground.xy);
    }
    pixel = vec4(c.rgb * light, 1.0);
}
