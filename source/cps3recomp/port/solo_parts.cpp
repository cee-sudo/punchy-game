// SPDX-License-Identifier: GPL-3.0-only
//
// solo: what else is made on the player's PC from the player's own game file, once, with the portraits (--make-portraits FILE; beside FILE):
//   solo_stages.bin   the menus' pictures of the stages
//   stage3d.s3d       the 3D stage, from its recipe (stage3d.s3r where the program is: tools/stage3d/recipe.py): our shapes and paint, and
//                     for each dot that is the game's own only where it is in the game's map of that stage
//   and Gill's portrait and face, which character select does not have (solo_screens.cpp, Gill): into FILE with the others
//   solo_made.txt     the last of all: which version made them (parts/made.txt; the launcher asks again when it is another)
// Nothing of the game's art comes with the program.
#include "game.h"
#include "port.h"
#include "stage3d.h"
#include "system.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {
using Bytes = std::vector<uint8_t>;
constexpr int kStages = 21, kMap = 1024;
constexpr size_t kGill = 512 * 288 * 4; // (a picture as the game drew it)
constexpr int kKept = 60; // (frames a stage has been on when its maps are taken)

struct Image {
    int w = 0, h = 0;
    Bytes rgb;
};

// ---- a picture made smaller or larger as the menus' pictures were made (assets/solo/ui/parts.py: Pillow's resize): across, then down
double Sinc(double x) {
    return x == 0 ? 1 : std::sin(x * 3.14159265358979323846) / (x * 3.14159265358979323846);
}
double Lanczos(double x) {
    return std::abs(x) < 3 ? Sinc(x) * Sinc(x / 3) : 0;
}
double Bicubic(double x) {
    x = std::abs(x);
    return x < 1 ? ((1.5 * x - 2.5) * x) * x + 1 : x < 2 ? ((-.5 * x + 2.5) * x - 4) * x + 2 : 0;
}
Image Across(const Image &from, int wide, double (*kind)(double), double reach) {
    Image out = {wide, from.h, Bytes(static_cast<size_t>(wide) * from.h * 3)};
    const double step = static_cast<double>(from.w) / wide, scale = std::max(step, 1.0), support = reach * scale;
    std::vector<double> share;
    for (int x = 0; x < wide; x++) {
        const double middle = (x + .5) * step;
        const int first = std::max(0, static_cast<int>(middle - support + .5)), last = std::min(from.w, static_cast<int>(middle + support + .5));
        double all = 0;
        share.clear();
        for (int i = first; i < last; i++) {
            share.push_back(kind((i + .5 - middle) / scale));
            all += share.back();
        }
        for (int y = 0; y < from.h; y++) {
            for (int c = 0; c < 3; c++) {
                double sum = 0;
                for (int i = first; i < last; i++) {
                    sum += from.rgb[(static_cast<size_t>(y) * from.w + i) * 3 + c] * share[static_cast<size_t>(i - first)];
                }
                out.rgb[(static_cast<size_t>(y) * wide + x) * 3 + c] = static_cast<uint8_t>(std::clamp(std::floor(sum / all + .5), 0.0, 255.0));
            }
        }
    }
    return out;
}
Image Turned(const Image &from) {
    Image out = {from.h, from.w, Bytes(from.rgb.size())};
    for (int y = 0; y < from.h; y++) {
        for (int x = 0; x < from.w; x++) {
            memcpy(&out.rgb[(static_cast<size_t>(x) * from.h + y) * 3], &from.rgb[(static_cast<size_t>(y) * from.w + x) * 3], 3);
        }
    }
    return out;
}
Image Sized(const Image &from, int w, int h, double (*kind)(double), double reach) {
    return Turned(Across(Turned(Across(from, w, kind, reach)), h, kind, reach));
}
Image Cut(const Image &from, int x0, int y0, int x1, int y1) {
    Image out = {x1 - x0, y1 - y0, Bytes(static_cast<size_t>(x1 - x0) * (y1 - y0) * 3)};
    for (int y = y0; y < y1; y++) {
        memcpy(&out.rgb[static_cast<size_t>(y - y0) * out.w * 3], &from.rgb[(static_cast<size_t>(y) * from.w + x0) * 3], static_cast<size_t>(out.w) * 3);
    }
    return out;
}

// ---- the stages' pictures: all of a stage's maps over each other, the part the fight shows; of some a closer part (parts.py, CUT)
using Maps = std::array<Bytes, 4>; // (1024 x 1024 x 4 each; empty: not shown)
struct Part {
    int stage, x0, y0, x1, y1;
};
constexpr Part kParts[] = {{8, 156, 0, 458, 128}, {2, 92, 0, 442, 148}, {1, 42, 0, 382, 148}, {11, 42, 0, 382, 148},
                           {20, 345, 0, 575, 98}, {17, 250, 0, 575, 138}, {12, 82, 0, 440, 152}, {9, 82, 0, 440, 152}};
Image StageView(int stage, const Maps &maps) {
    Image all = {kMap, 256, Bytes(static_cast<size_t>(kMap) * 256 * 3)};
    for (size_t i = 0; i < static_cast<size_t>(kMap) * 256; i++) {
        uint8_t *to = &all.rgb[i * 3];
        to[0] = 30, to[1] = 0, to[2] = 30;
        for (const Bytes &map : maps) {
            if (const uint8_t *p = map.empty() ? nullptr : &map[(static_cast<size_t>(744) * kMap + i) * 4]; p && p[3]) {
                std::copy(p, p + 3, to);
            }
        }
    }
    Part part = {stage, 44, 0, 402, 152};
    for (const Part &p : kParts) {
        part = p.stage == stage ? p : part;
    }
    return Cut(Sized(all, 616, 154, Bicubic, 2), part.x0, part.y0, part.x1, part.y1);
}
constexpr int kSizes[3][2] = {{232, 98}, {128, 54}, {84, 40}}; // (port/solo_ui.cpp, Views)

// ---- the 3D stage
struct Reader {
    const Bytes &all;
    size_t at = 0;
    bool good = true;
    template <class T> T One() {
        T v{};
        good = good && at + sizeof(T) <= all.size();
        if (good) {
            memcpy(&v, &all[at], sizeof(T));
            at += sizeof(T);
        }
        return v;
    }
    const uint8_t *Some(size_t n) {
        good = good && n <= all.size() - at;
        const uint8_t *p = good ? all.data() + at : nullptr;
        at += good ? n : 0;
        return p;
    }
};
Bytes Whole(const std::filesystem::path &path) {
    std::ifstream in(path, std::ios::binary);
    return Bytes(std::istreambuf_iterator<char>(in), {});
}
// (whole or not at all: written beside it first)
bool Write(const std::filesystem::path &to, const Bytes &out) {
    const std::filesystem::path part = to.parent_path() / (to.filename().u8string() + u8".part");
    std::ofstream file(part, std::ios::binary);
    file.write(reinterpret_cast<const char *>(out.data()), static_cast<std::streamsize>(out.size()));
    file.close();
    std::error_code failed;
    if (file) {
        std::filesystem::rename(part, to, failed);
    }
    return file && !failed;
}
// A picture at half its size, as live.py's smaller() makes it: each four's colour on the game's 32 steps
Bytes Smaller(const Bytes &a, size_t w, size_t h) {
    Bytes out((w / 2) * (h / 2) * 4);
    for (size_t y = 0; y < h / 2; y++) {
        for (size_t x = 0; x < w / 2; x++) {
            double n = 0, sum[3] = {};
            for (const size_t at : {(y * 2 * w + x * 2), ((y * 2 + 1) * w + x * 2), (y * 2 * w + x * 2 + 1), ((y * 2 + 1) * w + x * 2 + 1)}) {
                const double k = a[at * 4 + 3] / 255.0;
                n += k;
                for (int c = 0; c < 3; c++) {
                    sum[c] += a[at * 4 + static_cast<size_t>(c)] * k;
                }
            }
            uint8_t *to = &out[(y * (w / 2) + x) * 4];
            for (int c = 0; c < 3; c++) {
                to[c] = static_cast<uint8_t>(std::clamp(std::nearbyint(sum[c] / std::max(n, 1e-6) / 8.226), 0.0, 31.0) * 8);
            }
            to[3] = n >= 2 ? 255 : 0;
        }
    }
    return out;
}
int RecipeStage(const Bytes &recipe, int &tilemap) {
    if (recipe.size() < 28 || memcmp(recipe.data(), "S3R1", 4)) {
        return -1;
    }
    int32_t v[2];
    memcpy(v, &recipe[4], 8);
    tilemap = v[1];
    return v[0];
}
// The finished scene: what recipe.py wrote down, with the dots from the map
bool Cook(const Bytes &recipe, const Bytes &map, Bytes &out) {
    Reader r = {recipe, 12};
    const uint32_t head = r.One<uint32_t>(), tail = r.One<uint32_t>(), pictures = r.One<uint32_t>(), mixed = r.One<uint32_t>();
    const uint8_t *headAt = r.Some(head), *tailAt = r.Some(tail);
    if (!r.good || map.size() != static_cast<size_t>(kMap) * kMap * 4 || pictures > 4096) {
        return false;
    }
    struct Picture {
        uint32_t w, h, levels;
        Bytes dots;
    };
    std::vector<Picture> all(pictures);
    for (Picture &p : all) {
        p.w = r.One<uint32_t>(), p.h = r.One<uint32_t>(), p.levels = r.One<uint32_t>();
        const uint32_t copied = r.One<uint32_t>();
        const size_t size = static_cast<size_t>(p.w) * p.h * 4;
        const uint8_t *own = p.w <= 8192 && p.h <= 8192 && p.levels <= 8 ? r.Some(size) : nullptr;
        const uint8_t *where = r.Some(static_cast<size_t>(copied) * 16);
        if (!own || !where) {
            return false;
        }
        p.dots.assign(own, own + size);
        // (each: how much further on in the picture, and in the map than the last one, red's, and green's and blue's than red's)
        uint32_t to = 0, from = 0;
        for (uint32_t i = 0; i < copied; i++) {
            uint32_t v[4];
            for (int k = 0; k < 4; k++) { // (kept a kind after another: it packs better)
                memcpy(&v[k], where + (static_cast<size_t>(k) * copied + i) * 4, 4);
            }
            to += v[0], from += v[1];
            const uint32_t each[3] = {from, from + v[2], from + v[3]};
            for (size_t c = 0; c < 3; c++) {
                if (to >= size / 4 || each[c] >= kMap * kMap) {
                    return false;
                }
                p.dots[to * 4 + c] = map[each[c] * 4 + c];
            }
        }
    }
    for (uint32_t i = 0; i < mixed; i++) {
        uint32_t at[5];
        double by[5];
        for (uint32_t &v : at) {
            v = r.One<uint32_t>();
        }
        for (double &v : by) {
            v = r.One<double>();
        }
        if (!r.good || at[0] >= all.size() || static_cast<size_t>(at[1]) * 4 + 3 >= all[at[0]].dots.size()) {
            return false;
        }
        for (size_t c = 0; c < 3; c++) {
            const double dot = map[(at[2 + c] & (kMap * kMap - 1)) * 4 + c];
            all[at[0]].dots[at[1] * 4 + c] = static_cast<uint8_t>(std::clamp(std::floor(std::clamp(dot * by[0] + by[1 + c], 0.0, 248.0) / 8 + by[4]), 0.0, 31.0) * 8);
        }
    }
    out.assign(headAt, headAt + head);
    const auto put = [&](const void *data, size_t size) { out.insert(out.end(), static_cast<const uint8_t *>(data), static_cast<const uint8_t *>(data) + size); };
    for (Picture &p : all) {
        put(&p.w, 4), put(&p.h, 4), put(&p.levels, 4);
        size_t w = p.w, h = p.h;
        for (uint32_t k = 0; k < p.levels; k++) {
            put(p.dots.data(), p.dots.size());
            if (k + 1 < p.levels) {
                p.dots = Smaller(p.dots, w, h);
                w /= 2, h /= 2;
            }
        }
    }
    put(tailAt, tail);
    return r.good;
}
// The 3D stage as the menus show it: seen by one eye from its middle, drawn by the game's own renderer (tools/stage3d/whole.cpp, for its first
// five seconds), the part of it parts.py takes (REMADE). Without a graphics card that can: false, the original's picture stays
bool Photographed(const std::string &scene, Image &out) {
    constexpr int kX0 = 23, kY0 = 242, kWide = 568, kTall = 240, kLeft = 64 - 256, kTop = 512 - 784;
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        return false;
    }
    SDL_GPUDevice *device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_MSL, false, nullptr);
    if (!device) {
        return false;
    }
    bool good = false;
    const std::string was = cps3recomp::native::g_scene.file;
    cps3recomp::native::g_scene.file = scene;
    {
        port::Stage3d stage;
        cps3recomp::native::Frame f;
        f.width = 512, f.height = 224, f.scene = true;
        f.screen.zoomX = f.screen.zoomY = 64;
        f.sceneX = 512, f.sceneY = 0, f.sceneTime = 300;
        const uint32_t dark[3] = {256, 256, 256};
        const SDL_GPUTransferBufferCreateInfo info = {SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, 512 * 224 * 4, 0};
        SDL_GPUTransferBuffer *back = SDL_CreateGPUTransferBuffer(device, &info);
        out = {kWide, kTall, Bytes(static_cast<size_t>(kWide) * kTall * 3)};
        good = back && stage.Open(device);
        for (int y = 0; good && y < kTall; y += 224) {
            for (int x = 0; good && x < kWide; x += 512) {
                f.sceneQuakeX = kLeft + kX0 + x, f.sceneQuakeY = kTop + kY0 + y;
                SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(device);
                if (!cmd || !stage.Draw(cmd, f, dark)) {
                    good = false;
                    break;
                }
                SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
                SDL_GPUTextureRegion from = {};
                from.texture = stage.Picture(), from.w = 512, from.h = 224, from.d = 1;
                const SDL_GPUTextureTransferInfo to = {back, 0, 512, 224};
                SDL_DownloadFromGPUTexture(copy, &from, &to);
                SDL_EndGPUCopyPass(copy);
                SDL_GPUFence *done = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
                good = done && SDL_WaitForGPUFences(device, true, &done, 1);
                SDL_ReleaseGPUFence(device, done);
                const uint8_t *p = good ? static_cast<const uint8_t *>(SDL_MapGPUTransferBuffer(device, back, false)) : nullptr;
                good = p != nullptr;
                for (int l = 0; good && l < std::min(224, kTall - y); l++) {
                    for (int c = 0; c < std::min(512, kWide - x); c++) {
                        const uint8_t *q = p + (l * 512 + c) * 4;
                        for (int k = 0; k < 3; k++) { // (where there is nothing: black)
                            out.rgb[(static_cast<size_t>(y + l) * kWide + x + c) * 3 + k] = static_cast<uint8_t>(q[k] * q[3] / 255);
                        }
                    }
                }
                if (p) {
                    SDL_UnmapGPUTransferBuffer(device, back);
                }
            }
        }
        if (back) {
            SDL_ReleaseGPUTransferBuffer(device, back);
        }
        stage.Close();
    }
    SDL_DestroyGPUDevice(device);
    cps3recomp::native::g_scene.file = was;
    return good;
}
} // namespace

namespace port {

// Made by copies of the game of their own, beside the one that takes the portraits, sharing the stages (`which` of `of`; the first makes Gill's pictures too).
// Each leaves what it made beside the portraits' file, *.half, and JoinParts puts it together. (In one after another it took four times as long, and
// what the portraits' run leaves behind it, the training session, stopped the clock of Gill's fight: 2026-12-29)
std::vector<SDL_Process *> g_helpers;
void StartParts(const Options &o) {
    const int many = std::clamp(SDL_GetNumLogicalCPUCores() / 2, 1, 3);
    for (int n = 0; n < many; n++) {
        const std::string share = std::to_string(n) + "/" + std::to_string(many);
        const char *words[] = {o.self.c_str(), "--rom", o.romPath.c_str(), "--make-portraits", o.portraitsOut.c_str(), "--parts", share.c_str(), nullptr};
        if (SDL_Process *run = SDL_CreateProcess(words, false); run) {
            g_helpers.push_back(run);
        } else {
            fprintf(stderr, "parts: %s\n", SDL_GetError());
        }
    }
}

// Every stage is seen once, in a run nobody watches: begun as someone would begin it, kept just before a stage is chosen, and from there on once for each
bool MakeParts(Port &p, const std::string &portraits, int which, int of, std::string &error) {
    const std::filesystem::path folder = std::filesystem::u8path(portraits).parent_path();
    std::error_code ignored;
    std::filesystem::create_directories(folder, ignored);
    const Bytes recipe = Whole("stage3d.s3r");
    int recipeMap = 1;
    const int recipeStage = RecipeStage(recipe, recipeMap);
    const auto on = [&] { return p.machine->board.native.camera.stage; };
    std::vector<uint8_t> chosen;
    p.opt.autoPlay = true, p.opt.autoSeed = p.autoState = 1, p.opt.autoFrom = 0, p.opt.autoPlayers = 1;
    const uint64_t first = p.frame;
    constexpr uint64_t kChoose = 640; // (character select is over by then, and no stage chosen: measured with these made-up controls, 2026-12-29)
    while (p.frame < first + kChoose) {
        p.Tick();
        p.machine->audio.clear();
    }
    p.KeepState(chosen, true);
    const uint64_t since0 = p.frame, controls = p.autoState;
    uint16_t held[cps3recomp::Machine::kMaxPlayers];
    std::copy(std::begin(p.autoPad), std::end(p.autoPad), held);
    const auto again = [&] { // (from there on, the same each time)
        p.PutBackState(chosen, true);
        p.frame = since0, p.autoState = controls;
        std::copy(std::begin(held), std::end(held), p.autoPad);
    };
    // (what the game says of its picture is taken in, as for the graphics card, but none is drawn: nobody sees them)
    const bool gpu = p.machine->gpuPicture;
    p.machine->gpuPicture = true;
    for (int s = which; s < kStages; s += of) {
        again();
        cps3recomp::SetFeatureValue("stage", s + 1);
        int since = 0;
        for (int i = 0; i < 1200 && since < kKept; i++) {
            p.Tick();
            p.machine->audio.clear();
            since += on() == s;
        }
        if (since < kKept) {
            error = "stage " + std::to_string(s) + " did not come";
            return false;
        }
        const Maps maps = p.machine->StageMaps();
        if (const char *keep = getenv("SOLO_KEEP_MAPS"); keep) { // (the checks: against tools/stage3d/study.py's)
            for (size_t t = 0; t < maps.size(); t++) {
                if (!maps[t].empty()) {
                    Write(std::filesystem::u8path(std::string(keep) + "/" + std::to_string(s) + "_" + std::to_string(t) + ".rgba"), maps[t]);
                }
            }
        }
        Image view = StageView(s, maps);
        if (s == recipeStage && recipeMap >= 0 && recipeMap < 4) {
            Bytes scene;
            if (!Cook(recipe, maps[static_cast<size_t>(recipeMap)], scene) || !Write(folder / "stage3d.s3d", scene)) {
                error = "the 3D stage could not be made";
                return false;
            }
            if (Image own; Photographed(PathText(folder / "stage3d.s3d"), own)) {
                view = own;
            }
        }
        Bytes out(8);
        const int32_t size[2] = {view.w, view.h};
        memcpy(out.data(), size, 8);
        out.insert(out.end(), view.rgb.begin(), view.rgb.end());
        if (!Write(folder / ("stage" + std::to_string(s) + ".half"), out)) {
            error = "cannot write the stages' pictures";
            return false;
        }
    }
    cps3recomp::SetFeatureValue("stage", 0);
    p.machine->gpuPicture = gpu;
    if (which == 0) { // Gill: a fight he wins, as the first player
        static Bytes gill;
        cps3recomp::g_solo.portraitDrawn = [](const char *key, const std::vector<uint32_t> &drawn, bool face) {
            if (!strcmp(key, "gill") && drawn.size() == kGill / 4) {
                gill.resize(kGill * 2);
                memcpy(&gill[face ? kGill : 0], drawn.data(), kGill);
            }
        };
        again();
        cps3recomp::g_solo.makingGill = true;
        for (int i = 0; i < 6000 && cps3recomp::g_solo.makingGill; i++) {
            p.Tick();
            p.machine->audio.clear();
            if (cps3recomp::g_solo.gillOnBar && p.machine->PictureWidth() <= 512) {
                cps3recomp::g_solo.gillOnBar = false;
                std::vector<uint32_t> drawn(kGill / 4);
                const size_t wide = static_cast<size_t>(p.machine->PictureWidth());
                for (size_t y = 0; y < 224; y++) {
                    std::copy_n(p.machine->Picture() + y * wide, wide, &drawn[(y + 32) * 512]);
                }
                cps3recomp::g_solo.portraitDrawn("gill", drawn, true);
            }
        }
        const bool came = !cps3recomp::g_solo.makingGill;
        cps3recomp::g_solo.makingGill = false;
        cps3recomp::g_solo.portraitDrawn = nullptr;
        if (!came || !Write(folder / "gill.half", gill)) {
            error = "Gill's picture did not come";
            return false;
        }
    }
    return true;
}

// What the others made, put together; before the portraits are written: Gill's go with them
bool JoinParts(const std::string &portraits, std::string &error) {
    const std::filesystem::path folder = std::filesystem::u8path(portraits).parent_path();
    for (SDL_Process *run : g_helpers) {
        int code = 0;
        if (!SDL_WaitProcess(run, true, &code) || code) {
            error = "one of the copies of the game that make them ended with " + std::to_string(code);
        }
        SDL_DestroyProcess(run);
    }
    std::error_code ignored;
    if (g_helpers.empty()) {
        error = "no copy of the game could be started for them";
    }
    g_helpers.clear();
    if (const Bytes gill = Whole(folder / "gill.half"); gill.size() == kGill * 2 && cps3recomp::g_solo.portraitDrawn) {
        std::vector<uint32_t> drawn(kGill / 4);
        for (const bool face : {false, true}) {
            memcpy(drawn.data(), &gill[face ? kGill : 0], kGill);
            cps3recomp::g_solo.portraitDrawn("gill", drawn, face);
        }
    }
    std::filesystem::remove(folder / "gill.half", ignored);
    Bytes out = {'S', 'S', 'T', 'G', kStages, 0, 0, 0};
    for (int s = 0; s < kStages; s++) {
        const std::filesystem::path half = folder / ("stage" + std::to_string(s) + ".half");
        const Bytes from = Whole(half);
        std::filesystem::remove(half, ignored);
        int32_t size[2] = {};
        memcpy(size, from.data(), from.size() >= 8 ? 8 : 0);
        if (size[0] < 1 || size[1] < 1 || from.size() != 8 + static_cast<size_t>(size[0]) * static_cast<size_t>(size[1]) * 3) {
            error = error.empty() ? "stage " + std::to_string(s) + " is missing" : error;
            continue;
        }
        const Image view = {size[0], size[1], Bytes(from.begin() + 8, from.end())};
        const uint32_t number = static_cast<uint32_t>(s) + 1;
        out.insert(out.end(), reinterpret_cast<const uint8_t *>(&number), reinterpret_cast<const uint8_t *>(&number) + 4);
        for (const auto &one : kSizes) {
            const Image small = Sized(view, one[0], one[1], Lanczos, 3);
            out.insert(out.end(), small.rgb.begin(), small.rgb.end());
        }
    }
    if (error.empty() && !Write(folder / "solo_stages.bin", out)) {
        error = "cannot write the stages' pictures";
    }
    return error.empty();
}

// The last of all: they are there, and this version's
bool PartsMade(const std::string &portraits) {
    const Bytes made = Whole("parts/made.txt");
    return made.empty() || Write(std::filesystem::u8path(portraits).parent_path() / "solo_made.txt", made);
}

} // namespace port
