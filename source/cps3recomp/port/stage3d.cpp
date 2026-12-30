// SPDX-License-Identifier: GPL-3.0-only
#include "stage3d.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>

namespace port {

namespace {
#include "stage3d_shaders.inc"

    constexpr int kWidth = 512, kHeight = 256; // (widescreen's 512 x 224)
    // The picture's line the fighters' feet are on with the camera down (measured: games/sfiii3/src/model.cpp, 224 - 23)
    constexpr float kFeet = 201;

    SDL_GPUShader *Shader(SDL_GPUDevice *device, SDL_GPUShaderStage stage, const unsigned char *spirv, size_t size, const char *msl, int samplers, int uniforms) {
        SDL_GPUShaderCreateInfo info = {};
        const bool metal = SDL_GetGPUShaderFormats(device) & SDL_GPU_SHADERFORMAT_MSL;
        info.format = metal ? SDL_GPU_SHADERFORMAT_MSL : SDL_GPU_SHADERFORMAT_SPIRV;
        info.code = metal ? reinterpret_cast<const Uint8 *>(msl) : spirv;
        info.code_size = metal ? strlen(msl) : size;
        info.entrypoint = metal ? "main0" : "main";
        info.stage = stage;
        info.num_samplers = static_cast<Uint32>(samplers);
        info.num_uniform_buffers = static_cast<Uint32>(uniforms);
        return SDL_CreateGPUShader(device, &info);
    }

    // (matrices: columns, as the shaders have them)
    void Times(const float a[16], const float b[16], float out[16]) {
        float made[16];
        for (int c = 0; c < 4; c++) {
            for (int r = 0; r < 4; r++) {
                made[c * 4 + r] = a[r] * b[c * 4] + a[4 + r] * b[c * 4 + 1] + a[8 + r] * b[c * 4 + 2] + a[12 + r] * b[c * 4 + 3];
            }
        }
        std::copy(made, made + 16, out);
    }
} // namespace

// Where it is then: between two keys on the smooth curve that has their speeds
float Scene3dFile::Mover::At(float seconds) const {
    if (!count) {
        return 0;
    }
    float t = seconds + phase;
    if (period > 0) {
        t -= std::floor(t / period) * period;
    }
    if (t <= key[0][0] || count == 1) {
        return key[0][1];
    }
    for (uint32_t i = 1; i < count; i++) {
        if (t < key[i][0]) {
            const float *a = key[i - 1], *b = key[i], wide = b[0] - a[0], u = (t - a[0]) / wide, v = 1 - u;
            return v * v * (1 + 2 * u) * a[1] + u * u * (3 - 2 * u) * b[1] + u * v * v * wide * a[2] - u * u * v * wide * b[2];
        }
    }
    return key[count - 1][1];
}

// What moves it, `along` further on, `at` from Mover::At
void Scene3dFile::Move(const Mover &m, float at, float along, float out[16]) const {
    const float *a = m.axis, *p = m.point;
    float made[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    if (m.type == Mover::kSlide) {
        for (int i = 0; i < 3; i++) {
            made[12 + i] = a[i] * (at + along);
        }
    } else if (m.type == Mover::kTurn) {
        const float c = std::cos(at), s = std::sin(at);
        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 3; j++) {
                made[j * 4 + i] = (i == j ? c : 0) + (1 - c) * a[i] * a[j];
            }
        }
        made[4] -= s * a[2], made[8] += s * a[1], made[1] += s * a[2], made[9] -= s * a[0], made[2] -= s * a[1], made[6] += s * a[0];
        for (int i = 0; i < 3; i++) {
            made[12 + i] = p[i] - made[i] * p[0] - made[4 + i] * p[1] - made[8 + i] * p[2];
        }
    }
    std::copy(made, made + 16, out);
}

bool Scene3dFile::Load(const std::string &path, std::string &error) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) {
        error = path + ": not there";
        return false;
    }
    const auto read = [&](void *to, size_t size) { return size == 0 || fread(to, size, 1, f) == 1; };
    char name[4];
    uint32_t n[4] = {};
    float head[10];
    constexpr uint32_t kMost = 4000000;
    bool good = read(name, 4) && !memcmp(name, "S3D", 3) && name[3] >= '1' && name[3] <= '3' && read(n, sizeof(n)) && read(head, sizeof(head)) && n[0] && n[1] && n[2] && n[3] &&
                n[0] < kMost && n[1] < kMost && n[2] < 65536 && n[3] < 256;
    const bool live = good && name[3] == '3';
    if (live) { // (how many move, how many lamps, the light where there is none, and where real metres go)
        uint32_t more[2] = {};
        good = read(more, sizeof(more)) && read(&dim, 4) && read(still, sizeof(still)) && more[0] < 256 && more[1] <= kLamps;
        movers.resize(good ? more[0] : 0);
        lamps.resize(good ? more[1] : 0);
        good = good && read(movers.data(), movers.size() * sizeof(Mover)) && read(lamps.data(), lamps.size() * sizeof(Lamp));
        for (const Mover &m : movers) {
            good = good && m.count <= std::size(m.key) && m.type <= Mover::kNumber;
        }
    }
    if (good) {
        relief = name[3] != '1';
        across = head[0], up = head[1], distance = head[2], eye = head[3], closest = head[4], furthest = head[5], middle = head[9];
        std::copy_n(head + 6, 3, sky);
        corners.resize(n[0]);
        indices.resize(n[1]);
        parts.resize(n[2]);
        textures.resize(n[3]);
        if (live) {
            good = read(corners.data(), corners.size() * sizeof(Corner));
        } else { // (24 bytes: the texel times the distance, or for a plain part just the texel)
            struct Old {
                float place[3], uv[2];
                uint8_t colour[4];
            };
            std::vector<Old> old(corners.size());
            good = read(old.data(), old.size() * sizeof(Old));
            for (size_t i = 0; good && i < old.size(); i++) {
                const Old &o = old[i];
                corners[i] = {{o.place[0], o.place[1], o.place[2]}, {o.uv[0], o.uv[1], o.place[1] + distance}, {o.colour[0], o.colour[1], o.colour[2], o.colour[3]}};
            }
        }
        good = good && read(indices.data(), indices.size() * 4);
        for (Part &p : parts) {
            good = good && read(&p, live ? sizeof(Part) : offsetof(Part, mover));
        }
        for (Texture &t : textures) {
            good = good && read(&t.width, live ? 12 : 8) && t.width && t.height && t.width <= 4096 && t.height <= 4096 && t.levels && t.levels <= 8 &&
                   !(t.width & ((1u << (t.levels - 1)) - 1)) && !(t.height & ((1u << (t.levels - 1)) - 1));
            if (good) {
                size_t all = 0;
                for (uint32_t l = 0; l < t.levels; l++) {
                    all += static_cast<size_t>(t.width >> l) * (t.height >> l) * 4;
                }
                t.pixels.resize(all);
                good = read(t.pixels.data(), t.pixels.size());
            }
        }
        for (const uint32_t i : indices) {
            good = good && i < corners.size();
        }
        for (const Part &p : parts) {
            good = good && p.texture < textures.size() && p.first <= indices.size() && p.count <= indices.size() - p.first && p.mover < static_cast<int32_t>(movers.size()) &&
                   p.shine < static_cast<int32_t>(movers.size());
            for (uint32_t i = 0; good && !live && p.kind == kPlain && i < p.count; i++) {
                corners[indices[p.first + i]].uv[2] = 1;
            }
        }
    }
    fclose(f);
    if (!good) {
        error = path + ": not a scene";
    }
    return good;
}

// The lines the game raises all it draws by as it zooms (its global scrolls: 4 for each 64th, 3 columns across; measured 2026-12-30)
static float Raised(const cps3recomp::native::Frame &f) {
    return 4 * (64 - static_cast<float>(f.screen.zoomY));
}

void Scene3dFile::Whole(const cps3recomp::native::Frame &f, float out[16]) const {
    const float width = static_cast<float>(f.width);
    const float values[16] = {across * distance, up * distance, distance, 1, // (how far across and up a metre is at a metre away)
                              width / 2 * static_cast<float>(f.screen.zoomX) / 64 - static_cast<float>(f.sceneQuakeX), kFeet - Raised(f) - eye * up - static_cast<float>(f.sceneQuakeY), Across(f, width / 2), static_cast<float>(f.sceneY) / up,
                              static_cast<float>(f.screen.zoomX) / 64 * width, static_cast<float>(f.screen.zoomY) / 64, static_cast<float>(f.height), cps3recomp::native::Screen::kZoomLines,
                              eye, closest, furthest, 0};
    std::copy(values, values + 16, out);
}

float Scene3dFile::Across(const cps3recomp::native::Frame &f, float column) const {
    return (static_cast<float>(f.sceneX + f.sceneShift) - middle + column - static_cast<float>(f.width) / 2) / across;
}

void Scene3dFile::View(const cps3recomp::native::Frame &f, float out[16]) const {
    // A point's column and line, unzoomed, `d` = y + distance away from the eye:
    //   column = width / 2 + (x - here) * across * distance / d     line = level + (high - z) * up * distance / d
    // (`here` and `high` the eye's place; `level` the line of its own height). At y = 0 the last factor is 1: a column of the
    // game's is a column there, and the feet's line is the game's
    const float width = static_cast<float>(f.width), height = static_cast<float>(f.height), here = Across(f, width / 2);
    const float high = eye + static_cast<float>(f.sceneY) / up;
    const float level = kFeet - Raised(f) - eye * up, D = distance;
    // The whole picture's zoom (raster.h, Screen): the picture's column p shows the unzoomed p * zx, its line p the unzoomed
    // (p + 19) * zy - 19
    const float zx = static_cast<float>(f.screen.zoomX) / 64, zy = static_cast<float>(f.screen.zoomY) / 64, lines = cps3recomp::native::Screen::kZoomLines;
    // (rows of the matrix: times (x, y, z, 1))
    const float w[4] = {0, 1, 0, D};
    const float quakeX = static_cast<float>(f.sceneQuakeX), quakeY = static_cast<float>(f.sceneQuakeY);
    const float centre = width / 2 * zx; // (the zoom is about the picture's middle)
    float column[4] = {across * D, centre - quakeX, 0, (centre - quakeX) * D - here * across * D};           // (times d)
    float line[4] = {0, level - quakeY, -up * D, (level - quakeY) * D + high * up * D};                             // (times d)
    float row[4][4];
    for (int i = 0; i < 4; i++) {
        row[0][i] = 2 * column[i] / zx / width - w[i];
        row[1][i] = w[i] - 2 * ((line[i] + lines * w[i]) / zy - lines * w[i]) / height;
        row[2][i] = furthest / (furthest - closest) * (w[i] - (i == 3 ? closest : 0));
        row[3][i] = w[i];
    }
    for (int c = 0; c < 4; c++) {
        for (int r = 0; r < 4; r++) {
            out[c * 4 + r] = row[r][c];
        }
    }
}

bool Stage3d::Open(SDL_GPUDevice *device) {
    Close();
    m_device = device;
    SDL_GPUTextureCreateInfo info = {};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE | SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_SIMULTANEOUS_READ_WRITE;
    info.width = kWidth;
    info.height = kHeight;
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    m_picture = SDL_CreateGPUTexture(device, &info);
    return m_picture != nullptr;
}

void Stage3d::Close() {
    if (!m_device) {
        return;
    }
    for (SDL_GPUTexture *t : m_textures) {
        SDL_ReleaseGPUTexture(m_device, t);
    }
    m_textures.clear();
    for (SDL_GPUTexture **t : {&m_picture, &m_edges, &m_depth}) {
        if (*t) {
            SDL_ReleaseGPUTexture(m_device, *t);
        }
        *t = nullptr;
    }
    for (SDL_GPUBuffer **b : {&m_corners, &m_indices}) {
        if (*b) {
            SDL_ReleaseGPUBuffer(m_device, *b);
        }
        *b = nullptr;
    }
    if (m_sampler) {
        SDL_ReleaseGPUSampler(m_device, m_sampler);
    }
    for (SDL_GPUGraphicsPipeline **p : {&m_pipeline, &m_shadow, &m_adds, &m_covers}) {
        if (*p) {
            SDL_ReleaseGPUGraphicsPipeline(m_device, *p);
        }
        *p = nullptr;
    }
    m_sampler = nullptr;
    m_device = nullptr;
    m_tried = m_ready = false;
}

bool Stage3d::Make(std::string &error) {
    if (!m_scene.Load(cps3recomp::native::g_scene.file, error)) {
        return false;
    }
    SDL_GPUTextureCreateInfo depth = {};
    depth.type = SDL_GPU_TEXTURETYPE_2D;
    depth.format = SDL_GPUTextureSupportsFormat(m_device, SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET)
                       ? SDL_GPU_TEXTUREFORMAT_D32_FLOAT
                       : SDL_GPU_TEXTUREFORMAT_D24_UNORM;
    depth.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    depth.width = kWidth;
    depth.height = kHeight;
    depth.layer_count_or_depth = 1;
    depth.num_levels = 1;
    // (where one shape ends before another, the pixel takes some of both, as in the game's own pictures; what is painted on a
    // shape stays a texel a pixel)
    depth.sample_count = SDL_GPU_SAMPLECOUNT_1;
    for (SDL_GPUSampleCount n : {SDL_GPU_SAMPLECOUNT_8, SDL_GPU_SAMPLECOUNT_4}) {
        if (SDL_GPUTextureSupportsSampleCount(m_device, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, n) && SDL_GPUTextureSupportsSampleCount(m_device, depth.format, n)) {
            depth.sample_count = n;
            break;
        }
    }
    m_depth = SDL_CreateGPUTexture(m_device, &depth);
    if (depth.sample_count != SDL_GPU_SAMPLECOUNT_1) {
        SDL_GPUTextureCreateInfo edges = depth;
        edges.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        edges.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
        m_edges = SDL_CreateGPUTexture(m_device, &edges);
        if (!m_edges) {
            error = "no texture for its edges";
            return false;
        }
    }

    SDL_GPUShader *vertex = Shader(m_device, SDL_GPU_SHADERSTAGE_VERTEX, k_stage3d_vert_spirv, sizeof(k_stage3d_vert_spirv), k_stage3d_vert_msl, 0, 1);
    SDL_GPUShader *fragment = Shader(m_device, SDL_GPU_SHADERSTAGE_FRAGMENT, k_stage3d_frag_spirv, sizeof(k_stage3d_frag_spirv), k_stage3d_frag_msl, 1, 1);
    if (vertex && fragment) {
        SDL_GPUVertexBufferDescription buffer = {0, sizeof(Scene3dFile::Corner), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
        const SDL_GPUVertexAttribute attributes[3] = {{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 0},
                                                      {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 12},
                                                      {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, 24}};
        SDL_GPUColorTargetDescription colour = {};
        colour.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        SDL_GPUGraphicsPipelineCreateInfo info = {};
        info.vertex_shader = vertex;
        info.fragment_shader = fragment;
        info.vertex_input_state = {&buffer, 1, attributes, 3};
        info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        info.rasterizer_state.enable_depth_clip = true;
        info.depth_stencil_state.enable_depth_test = true;
        info.depth_stencil_state.enable_depth_write = true;
        info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
        info.multisample_state.sample_count = depth.sample_count;
        info.target_info.num_color_targets = 1;
        info.target_info.color_target_descriptions = &colour;
        info.target_info.has_depth_stencil_target = true;
        info.target_info.depth_stencil_format = depth.format;
        m_pipeline = SDL_CreateGPUGraphicsPipeline(m_device, &info);
        // (what is in the air: added to what is behind it, or over it by its own cover; behind whatever stands before it)
        info.depth_stencil_state.enable_depth_write = false;
        colour.blend_state.enable_blend = true;
        colour.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        colour.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        colour.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
        colour.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        colour.blend_state.color_blend_op = colour.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        m_adds = SDL_CreateGPUGraphicsPipeline(m_device, &info);
        colour.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        m_covers = SDL_CreateGPUGraphicsPipeline(m_device, &info);
        // (a shadow: the floor's colour times what it leaves of it; just over the floor, under what stands before it)
        SDL_GPUShader *square = Shader(m_device, SDL_GPU_SHADERSTAGE_VERTEX, k_shadow_vert_spirv, sizeof(k_shadow_vert_spirv), k_shadow_vert_msl, 0, 1);
        SDL_GPUShader *round = Shader(m_device, SDL_GPU_SHADERSTAGE_FRAGMENT, k_shadow_frag_spirv, sizeof(k_shadow_frag_spirv), k_shadow_frag_msl, 0, 1);
        if (square && round) {
            info.vertex_shader = square;
            info.fragment_shader = round;
            info.vertex_input_state = {};
            info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP;
            info.depth_stencil_state.enable_depth_write = false;
            info.rasterizer_state.enable_depth_bias = true;
            info.rasterizer_state.depth_bias_constant_factor = -16;
            info.rasterizer_state.depth_bias_slope_factor = -2;
            colour.blend_state.enable_blend = true;
            colour.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
            colour.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_COLOR;
            colour.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
            colour.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            colour.blend_state.color_blend_op = colour.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
            m_shadow = SDL_CreateGPUGraphicsPipeline(m_device, &info);
        }
        for (SDL_GPUShader *s : {square, round}) {
            if (s) {
                SDL_ReleaseGPUShader(m_device, s);
            }
        }
    }
    for (SDL_GPUShader *s : {vertex, fragment}) {
        if (s) {
            SDL_ReleaseGPUShader(m_device, s);
        }
    }
    // (a texel is a hard square, as the fighters' are)
    SDL_GPUSamplerCreateInfo sampler = {};
    sampler.min_filter = SDL_GPU_FILTER_NEAREST;
    sampler.mag_filter = SDL_GPU_FILTER_NEAREST;
    sampler.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    sampler.address_mode_u = sampler.address_mode_v = sampler.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    m_sampler = SDL_CreateGPUSampler(m_device, &sampler);

    const uint32_t cornerBytes = static_cast<uint32_t>(m_scene.corners.size() * sizeof(Scene3dFile::Corner)), indexBytes = static_cast<uint32_t>(m_scene.indices.size() * 4);
    SDL_GPUBufferCreateInfo buffer = {};
    buffer.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    buffer.size = cornerBytes;
    m_corners = SDL_CreateGPUBuffer(m_device, &buffer);
    buffer.usage = SDL_GPU_BUFFERUSAGE_INDEX;
    buffer.size = indexBytes;
    m_indices = SDL_CreateGPUBuffer(m_device, &buffer);
    uint32_t total = cornerBytes + indexBytes;
    for (const Scene3dFile::Texture &t : m_scene.textures) {
        total += static_cast<uint32_t>(t.pixels.size());
    }
    SDL_GPUTransferBufferCreateInfo transfer = {};
    transfer.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    transfer.size = total;
    SDL_GPUTransferBuffer *upload = SDL_CreateGPUTransferBuffer(m_device, &transfer);
    uint8_t *map = upload ? static_cast<uint8_t *>(SDL_MapGPUTransferBuffer(m_device, upload, false)) : nullptr;
    SDL_GPUCommandBuffer *cmd = map ? SDL_AcquireGPUCommandBuffer(m_device) : nullptr;
    if (!m_depth || !m_pipeline || !m_shadow || !m_adds || !m_covers || !m_sampler || !m_corners || !m_indices || !cmd) {
        error = SDL_GetError();
        if (upload) {
            SDL_ReleaseGPUTransferBuffer(m_device, upload);
        }
        return false;
    }
    memcpy(map, m_scene.corners.data(), cornerBytes);
    memcpy(map + cornerBytes, m_scene.indices.data(), indexBytes);
    uint32_t at = cornerBytes + indexBytes;
    for (const Scene3dFile::Texture &t : m_scene.textures) {
        memcpy(map + at, t.pixels.data(), t.pixels.size());
        at += static_cast<uint32_t>(t.pixels.size());
    }
    SDL_UnmapGPUTransferBuffer(m_device, upload);
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
    const SDL_GPUTransferBufferLocation cornersFrom = {upload, 0}, indicesFrom = {upload, cornerBytes};
    const SDL_GPUBufferRegion cornersTo = {m_corners, 0, cornerBytes}, indicesTo = {m_indices, 0, indexBytes};
    SDL_UploadToGPUBuffer(copy, &cornersFrom, &cornersTo, false);
    SDL_UploadToGPUBuffer(copy, &indicesFrom, &indicesTo, false);
    at = cornerBytes + indexBytes;
    bool good = true;
    for (const Scene3dFile::Texture &t : m_scene.textures) {
        SDL_GPUTextureCreateInfo info = {};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = t.width;
        info.height = t.height;
        info.layer_count_or_depth = 1;
        info.num_levels = t.levels;
        SDL_GPUTexture *texture = SDL_CreateGPUTexture(m_device, &info);
        m_textures.push_back(texture);
        if (!texture) {
            good = false;
            break;
        }
        for (uint32_t l = 0; l < t.levels; l++) {
            const SDL_GPUTextureTransferInfo from = {upload, at, t.width >> l, t.height >> l};
            SDL_GPUTextureRegion to = {};
            to.texture = texture;
            to.mip_level = l;
            to.w = t.width >> l;
            to.h = t.height >> l;
            to.d = 1;
            SDL_UploadToGPUTexture(copy, &from, &to, false);
            at += (t.width >> l) * (t.height >> l) * 4;
        }
    }
    SDL_EndGPUCopyPass(copy);
    SDL_SubmitGPUCommandBuffer(cmd);
    SDL_ReleaseGPUTransferBuffer(m_device, upload);
    if (!good) {
        error = SDL_GetError();
    }
    return good;
}

bool Stage3d::Ready(const cps3recomp::native::Frame &f) {
    if (!f.scene || !m_picture) {
        return false;
    }
    if (!m_tried) {
        m_tried = true;
        std::string error;
        m_ready = Make(error);
        if (!m_ready) {
            fprintf(stderr, "3D stage: %s\n", error.c_str());
        }
    }
    return m_ready;
}

bool Stage3d::Draw(SDL_GPUCommandBuffer *cmd, const cps3recomp::native::Frame &f, const uint32_t dark[3]) {
    if (!Ready(f)) {
        return false;
    }
    SDL_GPUColorTargetInfo colour = {};
    colour.texture = m_picture;
    colour.clear_color = {m_scene.sky[0], m_scene.sky[1], m_scene.sky[2], m_scene.relief ? 0.0f : 1.0f};
    colour.load_op = SDL_GPU_LOADOP_CLEAR;
    colour.store_op = SDL_GPU_STOREOP_STORE;
    if (m_edges) {
        colour.texture = m_edges;
        colour.resolve_texture = m_picture;
        colour.store_op = SDL_GPU_STOREOP_RESOLVE;
        colour.cycle = true;
    }
    SDL_GPUDepthStencilTargetInfo depth = {};
    depth.texture = m_depth;
    depth.clear_depth = 1;
    depth.load_op = SDL_GPU_LOADOP_CLEAR;
    depth.store_op = SDL_GPU_STOREOP_DONT_CARE;
    depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    depth.cycle = true;
    struct {
        float view[16], place[4];
    } view = {};
    m_scene.View(f, view.view);
    struct {
        float view[16], whole[16], move[16];
    } plain = {}, whole = {}, real = {};
    std::copy(view.view, view.view + 16, plain.view);
    m_scene.Whole(f, whole.whole);
    Times(view.view, m_scene.still, real.view);
    // What moves, as the game's frames have gone
    const float seconds = static_cast<float>(f.sceneTime) / 60;
    std::vector<float> &moved = m_moved;
    moved.resize(m_scene.movers.size());
    for (size_t i = 0; i < moved.size(); i++) {
        moved[i] = m_scene.movers[i].At(seconds) + m_scene.movers[i].point[3] * f.sceneComes; // (what comes in as a match opens)
    }
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(cmd, &colour, 1, &depth);
    if (!pass) {
        return false;
    }
    const SDL_GPUViewport viewport = {0, 0, static_cast<float>(f.width), static_cast<float>(f.height), 0, 1};
    const SDL_Rect inside = {0, 0, f.width, f.height};
    const bool zoomed = f.screen.zoomX != 64 || f.screen.zoomY != 64;
    SDL_SetGPUViewport(pass, &viewport);
    SDL_SetGPUScissor(pass, &inside);
    SDL_BindGPUGraphicsPipeline(pass, m_pipeline);
    const SDL_GPUBufferBinding corners = {m_corners, 0}, indices = {m_indices, 0};
    SDL_BindGPUVertexBuffers(pass, 0, &corners, 1);
    SDL_BindGPUIndexBuffer(pass, &indices, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    constexpr uint32_t kAir = Scene3dFile::kAdds | Scene3dFile::kCovers;
    const auto draw = [&](const Scene3dFile::Part &p) {
        const float at = p.mover >= 0 ? moved[static_cast<size_t>(p.mover)] : 0, shine = p.shine >= 0 ? moved[static_cast<size_t>(p.shine)] : 1;
        if (at < p.from || at > p.to || ((p.flags & kAir) && shine <= 0)) {
            return;
        }
        const SDL_GPUTextureSamplerBinding art = {m_textures[p.texture], m_sampler};
        SDL_BindGPUFragmentSamplers(pass, 0, &art, 1);
        const bool keeps = p.kind == Scene3dFile::kFacing || p.kind == Scene3dFile::kAside;
        if (p.flags & Scene3dFile::kReal) {
            Scene3dFile::Mover none = {};
            m_scene.Move(p.mover >= 0 ? m_scene.movers[static_cast<size_t>(p.mover)] : none, at, p.along, real.move);
            SDL_PushGPUVertexUniformData(cmd, 0, &real, sizeof(real));
        } else {
            SDL_PushGPUVertexUniformData(cmd, 0, keeps ? &whole : &plain, sizeof(whole));
        }
        struct {
            int32_t how[4];
            float more[4], drift[4];
            Scene3dFile::Lamp lamp[Scene3dFile::kLamps];
        } how = {{p.kind != Scene3dFile::kPlain, p.kind == Scene3dFile::kLevel && !zoomed, static_cast<int32_t>(m_scene.textures[p.texture].levels), static_cast<int32_t>(p.flags)},
                 {shine, m_scene.dim, static_cast<float>(m_scene.lamps.size()), 0},
                 {p.drift[0] * seconds, p.drift[1] * seconds, 0, 0},
                 {}};
        std::copy(m_scene.lamps.begin(), m_scene.lamps.end(), how.lamp);
        SDL_PushGPUFragmentUniformData(cmd, 0, &how, sizeof(how));
        SDL_DrawGPUIndexedPrimitives(pass, p.count, 1, p.first, 0, 0);
    };
    for (const Scene3dFile::Part &p : m_scene.parts) {
        if (!(p.flags & kAir)) {
            draw(p);
        }
    }
    SDL_BindGPUGraphicsPipeline(pass, m_shadow);
    struct {
        float left[4], before[cps3recomp::native::Frame::kSceneShadows][4];
    } round = {{static_cast<float>(dark[0]) / 256, static_cast<float>(dark[1]) / 256, static_cast<float>(dark[2]) / 256, 0}, {}};
    for (int i = 0; i < f.sceneShadows; i++) {
        const float from = m_scene.Across(f, static_cast<float>(f.sceneShadow[i].left)), to = m_scene.Across(f, static_cast<float>(f.sceneShadow[i].right));
        view.place[0] = (from + to) / 2;
        view.place[1] = (to - from) / 2;
        view.place[2] = view.place[1] * 0.2f * m_scene.distance / m_scene.eye; // (as thick as the game's own, from whatever height)
        view.place[3] = m_scene.relief; // (there it is the game's own round, on the picture)
        SDL_PushGPUVertexUniformData(cmd, 0, &view, sizeof(view));
        SDL_PushGPUFragmentUniformData(cmd, 0, &round, sizeof(round));
        const float covered[4] = {view.place[0], std::max(view.place[1], 1e-4f), std::max(m_scene.relief ? view.place[1] * 0.2f : view.place[2], 1e-4f), 0};
        std::copy(covered, covered + 4, round.before[i]);
        round.left[3] = static_cast<float>(i + 1);
        SDL_DrawGPUPrimitives(pass, 4, 1, 0, 0);
    }
    // (and the air over all of that, in the file's order: from far to near)
    for (const Scene3dFile::Part &p : m_scene.parts) {
        if (p.flags & kAir) {
            SDL_BindGPUGraphicsPipeline(pass, p.flags & Scene3dFile::kAdds ? m_adds : m_covers);
            draw(p);
        }
    }
    SDL_EndGPURenderPass(pass);
    return true;
}

} // namespace port
