// SPDX-License-Identifier: GPL-3.0-only
//
// solo: a 3D stage behind the fighters, in place of the game's own (docs/knowledge/STAGES.md in the project's notes).
// Drawn by the graphics card into a picture of the game's own size, which the native video's second pass puts where the
// game drew nothing (shaders/native_resolve.comp). Drawing only: it reads where the fight's camera is and changes nothing.
#pragma once

#include "raster.h"

#include <SDL3/SDL.h>

#include <cstdint>
#include <string>
#include <vector>

namespace port {

// A scene's file (S3D1, made by tools/stage3d/export.py out of Blender; S3D2 the same, before which the game's own objects stay;
// S3D3, tools/stage3d/live.py: that with things that move, lamps and air): metres, x right, y away from the camera, z up. The
// fighters stand on the line y = 0, z = 0, where a metre is `across` columns and `up` lines of the picture
struct Scene3dFile {
    float across = 70.7f, up = 55.0f; // columns and lines a metre is at the fighters
    float distance = 9, eye = 1.6f;   // how far before the fighters the camera is, and how high
    float closest = 1, furthest = 200;
    float sky[3] = {};
    float middle = 0;                 // the place across the game's stage that is the scene's x = 0
    bool relief = false;              // (S3D2, 3: its floor is not level but squeezed together: tools/stage3d/relief.py)
    float still[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; // (S3D3: from real metres, where things move and lamps shine, to the squeezed ones)
    struct Corner {
        float place[3], uv[3]; // (the texel is uv.xy / uv.z)
        uint8_t colour[4];
    };
    // How a part has its texture. kPlain: once over, nothing kept to the picture's pixels. The rest are painted a texel for
    // each pixel of the picture, as the game's own stages, and move by whole pixels, each distance at its own speed.
    // kFacing: walls and all that faces the camera; kLevel: a floor or a ceiling, each line of the picture at its own speed;
    // kAside: what turns away, painted as it is seen from one place. uv is (texel across, texel down) times the distance
    enum Kind : uint32_t { kPlain, kFacing, kLevel, kAside };
    // kReal: its corners are in real metres (as all that moves); kLit: its picture has the light of where it stood, and takes
    // that of where it is; kLamp: a plain picture, lit by the lamps alone; kAdds: light in the air, added to what is behind;
    // kCovers: over what is behind by its picture's own cover (haze, steam); kFine: fine lines that go past, smoothed over each pixel
    enum Flag : uint32_t { kReal = 1, kLit = 2, kLamp = 4, kAdds = 8, kCovers = 16, kFine = 32 };
    struct Part {
        uint32_t first, count, texture, kind;
        int32_t mover = -1; // what moves it (none: -1)
        float along = 0;    // how far ahead of that it is (the cars of a train)
        float from = -1e9f, to = 1e9f; // it is there while its mover is between these
        int32_t shine = -1; // the mover that says how bright it is
        uint32_t flags = 0;
        float drift[2] = {}; // (its picture moves over it: texels a second)
    };
    // What moves: along a line (metres), round one (radians), or only a number (how bright). Its keys go round and round:
    // seconds, how far, and how fast it is going there
    struct Mover {
        enum Type : uint32_t { kSlide, kTurn, kNumber };
        uint32_t type, count;
        float period, phase;
        float point[4], axis[4]; // (point[3]: how much is added to it as a match opens, less and less: Frame::sceneComes)
        float key[32][3];
        float At(float seconds) const;
    };
    struct Lamp {
        float x, y, strong, wide; // over the ground, in real metres; how far its light goes
    };
    static constexpr int kLamps = 16;
    struct Texture {
        uint32_t width, height, levels = 1; // (levels: also at half, a quarter ... the size, for what is seen far off and near by)
        std::vector<uint8_t> pixels;
    };
    std::vector<Corner> corners;
    std::vector<uint32_t> indices;
    std::vector<Part> parts;
    std::vector<Texture> textures;
    std::vector<Mover> movers;
    std::vector<Lamp> lamps;
    float dim = 1; // the light where no lamp is
    bool Load(const std::string &path, std::string &error);
    // From the scene to the picture (columns of a mat4), for a frame of the game's: the line the fighters stand on moves just
    // as the game's own floor does there, whatever the camera's place, height and zoom
    void View(const cps3recomp::native::Frame &f, float out[16]) const;
    // The same for corners that keep to whole pixels: what the vertex shader works it out from (stage3d.vert, View)
    void Whole(const cps3recomp::native::Frame &f, float out[16]) const;
    // What a mover does to what it moves (columns of a mat4, real metres)
    void Move(const Mover &m, float at, float along, float out[16]) const;
    // The place across the scene that a column of the picture is at, where the fighters stand
    float Across(const cps3recomp::native::Frame &f, float column) const;
};

class Stage3d {
public:
    ~Stage3d() {
        Close();
    }
    // The scene as `f` sees it, in Picture() (its top left, the frame's size); false: none (no file, or the card can't)
    // (`dark`: what a shadow leaves of the floor's red, green and blue, in 256ths)
    bool Draw(SDL_GPUCommandBuffer *cmd, const cps3recomp::native::Frame &f, const uint32_t dark[3]);
    // Whether it can (the file read and sent to the card, the first time)
    bool Ready(const cps3recomp::native::Frame &f);
    SDL_GPUTexture *Picture() const {
        return m_picture;
    }
    // (the texture is there from the start, as the pass that reads it always has it)
    bool Open(SDL_GPUDevice *device);
    void Close();

private:
    SDL_GPUDevice *m_device = nullptr;
    SDL_GPUTexture *m_picture = nullptr, *m_edges = nullptr, *m_depth = nullptr; // (m_edges: several samples a pixel, for the edges)
    SDL_GPUGraphicsPipeline *m_pipeline = nullptr, *m_shadow = nullptr, *m_adds = nullptr, *m_covers = nullptr;
    SDL_GPUSampler *m_sampler = nullptr;
    SDL_GPUBuffer *m_corners = nullptr, *m_indices = nullptr;
    std::vector<SDL_GPUTexture *> m_textures;
    std::vector<float> m_moved; // (where each mover is, this frame)
    Scene3dFile m_scene;
    bool m_tried = false, m_ready = false;
    bool Make(std::string &error);
};

} // namespace port
