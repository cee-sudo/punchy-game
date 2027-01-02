// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp); from cps2recomp.
//
// The window: SDL3 picture, sound and controls around Port::RunFrame().
#include "game_info.h"

#include "bindings.h"
#include "port.h"
#include "solo_sound.h"
#include "../runtime/model_panel.h"
#include "png_write.h"
#include "present.h"
#include "socd.h"
#include "touch.h"
#include "i18n.h"
#include "loading.h"

#include "../runtime/game.h"
#include "../runtime/solo_look.h"
#include "../runtime/solo_volume.h"
#include "../../assets/icon/icon_png.h"
#include "../recomp-common/icon.h"
#include "../recomp-common/arcade_screen.h"
#include "../recomp-common/borderless.h"
#include "../recomp-common/button_panel.h"
#include "../recomp-common/crt_picture.h"
#include "../recomp-common/idle_cursor.h"
#include "../recomp-common/settings.h"
#include "../recomp-common/gamepads.h"
#include "../recomp-common/menu_sdl.h"
#include "../recomp-common/own_shaders.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <fstream>
#include <map>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>

using namespace cps3recomp;

namespace port {

#ifdef __APPLE__
void HandFrontToLauncher(); // (front_macos.mm)
#endif

namespace {

    // What each player's keys and gamepad buttons do: the player's choices (bindings.h; the launcher's
    // Controllers page), or the usual layout. A game started from the collection's launcher has the table every
    // game there shares; one with a launcher of its own, its own table.
    const BoundTable &Table() {
        static const BoundTable &table = MakeBoundTable(GamePlayers(), GameButtons(), InCollection());
        return table;
    }
    Bindings g_bindings = recomp::DefaultBindings(Table().table);
    int Players() {
        return Table().table.players;
    }

    // The menu's Set up buttons (recomp-common's button_panel.h): the game's six buttons (or as many as it names: game.cfg's
    // `buttons`), Start and Coin, and for a keyboard the directions, each by its place in the table
    std::vector<recomp::sdl::ButtonStep> ButtonSetupSteps() {
        const recomp::BindTable &table = Table().table;
        auto at = [&](const char *name) {
            for (int i = 0; i < table.count; i++) {
                if (!strcmp(table.actions[i].name, name)) {
                    return i;
                }
            }
            return -1;
        };
        std::vector<std::string> names, labels;
        const std::string named = GameButtons();
        for (size_t from = 0; !named.empty() && names.size() < kButtons;) {
            const size_t bar = named.find('|', from);
            std::string name = named.substr(from, bar == std::string::npos ? std::string::npos : bar - from);
            name.erase(0, name.find_first_not_of(' '));
            name.erase(name.find_last_not_of(' ') + 1);
            std::string label = name.substr(0, 4);
            for (char &c : label) {
                c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
            }
            names.push_back(name);
            labels.push_back(label);
            if (bar == std::string::npos) {
                break;
            }
            from = bar + 1;
        }
        std::vector<int> buttons;
        const bool ownNames = !names.empty(); // (a game without its own: the six of the table, named here as they are taken)
        for (int b = 0; b < kButtons && (!ownNames || b < static_cast<int>(names.size())); b++) {
            buttons.push_back(at(kBoundActions[kFirstButton + b].name));
            if (!ownNames) {
                names.push_back(kBoundActions[kFirstButton + b].title);
                labels.push_back(std::string(1, static_cast<char>(toupper(kBoundActions[kFirstButton + b].name[0]))) +
                                 static_cast<char>(toupper(kBoundActions[kFirstButton + b].name[1])));
            }
        }
        const int directions[4] = {at("up"), at("down"), at("left"), at("right")};
        return recomp::sdl::SixButtonSteps(names, labels, directions, buttons, at("start"), at("coin"));
    }

    static_assert(kBoundActions[0].bit == kUp && kBoundActions[1].bit == kDown && kBoundActions[2].bit == kLeft &&
                  kBoundActions[3].bit == kRight && kBoundActions[4].bit == kPunch1 && kBoundActions[9].bit == kKick3 &&
                  kBoundActions[10].bit == kStart && kBoundActions[11].bit == kCoin &&
                  kBoundActions[12].bit == (kPunch1 | kPunch2 | kPunch3) && kBoundActions[13].bit == (kKick1 | kKick2 | kKick3) &&
                  kBoundActions[kFirstState].bit == 0 && kBoundActions[kQuitBound].bit == 0 && kQuitBound == kBoundActionCount - 1);

    SocdCleaner socdCleaners[Machine::kMaxPlayers]; // (each player's own: port/socd.h)

    constexpr int kDead = 16000; // how far a stick or a trigger must go to count

    // The Arcade monitor page (issue #15; recomp-common's arcade_sdl.h and arcade_screen.h, as cps2recomp's): full
    // screen in the board's 384 x 224 or a super resolution, at the refresh nearest the board's or made at exactly it
    // with Switchres (Windows), on the chosen screen; the frames paced by the screen's refreshes there unless Keep the
    // board's pace is on. The desktop's mode as it was at the end (Close)
    recomp::sdl::ArcadeScreen &Arcade() {
        static recomp::sdl::ArcadeScreen arcade(ArcadeBoardPicture());
        return arcade;
    }
#ifndef __ANDROID__ // (a phone: its one screen, full)
    // The Arcade monitor page's screen (DisplayScreen): the main display, or the others in the order SDL lists them;
    // the main one where the one chosen is not connected
    SDL_DisplayID ChosenDisplay() {
        return recomp::sdl::ChosenDisplay(DisplayScreen());
    }

    // Full screen as the Display page's "Full screen as" says (BorderlessFullScreen, issue #20): SDL's full screen, or
    // a window with no edges as large as the chosen screen (for what needs a window: NVIDIA RTX HDR, overlays). Where
    // and how large the window was before is kept, to put it back (recomp-common's borderless.h)
    recomp::sdl::BorderlessWindow g_borderless;
    bool IsFullScreen(SDL_Window *window) {
        return g_borderless.IsFullScreen(window);
    }
    // Full screen (`full`) or a window again, either way as chosen now; a full screen of the other way becomes this one
    void GoFullScreen(SDL_Window *window, bool full) {
        if (g_solo.title && full) {
            SDL_SetWindowAspectRatio(window, 0, 0); // (solo: the whole screen, whatever its shape; the window's own is held below)
        }
        g_borderless.Go(window, full, BorderlessFullScreen(), ChosenDisplay(), [](SDL_Window *w, bool entering) {
            if (entering) {
                Arcade().SetFullscreen(w, ArcadeChosen(), true);
            } else if (recomp::sdl::SwitchresActive()) {
                Arcade().SetFullscreen(w, ArcadeChosen(), false); // (a window again: the desktop's own mode back)
            }
        });
    }
#else
    bool IsFullScreen(SDL_Window *window) {
        return SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN;
    }
#endif

    bool KeyBound(SDL_Scancode key) {
        for (int player = 0; player < Players(); player++) {
            for (int action = 0; action < Table().table.count; action++) {
                if (g_bindings.key[player][action] == key) {
                    return true;
                }
            }
        }
        return false;
    }
    bool ButtonBound(SDL_GamepadButton button) {
        return PadInputBound(g_bindings, Table(), {button, -1});
    }

    // The camera's zoom (zoom.h) is the left stick's click held and a shoulder pressed: left for player 1, right for
    // player 2, the right stick's click for both fighters at once; the d-pad (or the stick) moves the camera. While the
    // click is held (and is not the game's), the shoulders and the directions are not the game's. On the keyboard,
    // Left Shift held, Q, E and W, and the arrows.
    bool ZoomHeld(SDL_Gamepad *gp) {
        return Zoom::Possible() && gp && !ButtonBound(SDL_GAMEPAD_BUTTON_LEFT_STICK) && SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_LEFT_STICK);
    }
    bool Shoulder(int button) {
        return button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER;
    }
    bool DPad(int button) {
        return button == SDL_GAMEPAD_BUTTON_DPAD_UP || button == SDL_GAMEPAD_BUTTON_DPAD_DOWN || button == SDL_GAMEPAD_BUTTON_DPAD_LEFT ||
               button == SDL_GAMEPAD_BUTTON_DPAD_RIGHT;
    }
    bool LeftStick(int axis) {
        return recomp::IsStickInput(axis) && recomp::StickInputAxis(axis) <= SDL_GAMEPAD_AXIS_LEFTY;
    }
    bool KeyZoomHeld(const bool *keys) {
        return Zoom::Possible() && keys[SDL_SCANCODE_LSHIFT] && !KeyBound(SDL_SCANCODE_LSHIFT);
    }
    bool KeyZoom(SDL_Scancode key) {
        return key == SDL_SCANCODE_Q || key == SDL_SCANCODE_E || key == SDL_SCANCODE_W || key == SDL_SCANCODE_UP || key == SDL_SCANCODE_DOWN ||
               key == SDL_SCANCODE_LEFT || key == SDL_SCANCODE_RIGHT;
    }

    uint16_t ReadKeyboard(const bool *keys, int player) {
        uint16_t pad = 0;
        const bool zoomHeld = KeyZoomHeld(keys);
        for (int action = 0; action < Table().table.count; action++) {
            const SDL_Scancode key = g_bindings.key[player][action];
            if (zoomHeld && KeyZoom(key)) {
                continue;
            }
            if (key != SDL_SCANCODE_UNKNOWN && keys[key]) {
                pad |= Table().bits[action];
            }
        }
        // (Return starts player 1's game too, unless it has been given something to do)
        if (player == 0 && keys[SDL_SCANCODE_RETURN] && !KeyBound(SDL_SCANCODE_RETURN)) {
            pad |= kStart;
        }
        return pad;
    }

    uint16_t ReadGamepad(SDL_Gamepad *gp, int player) {
        uint16_t pad = 0;
        const bool zoomHeld = ZoomHeld(gp);
        for (int action = 0; action < Table().table.count; action++) {
            const PadInput input = g_bindings.pad[player][action];
            if (zoomHeld && (Shoulder(input.button) || DPad(input.button) || LeftStick(input.axis))) {
                continue;
            }
            if (recomp::PadInputHeld(gp, input)) {
                pad |= Table().bits[action];
            }
        }
        // (the left stick, but for a way of it given to something: recomp-common's bindings.h)
        const recomp::StickHeld stick = zoomHeld ? recomp::StickHeld() : recomp::LeftStickHeld(gp, g_bindings, Table().table, player);
        if (stick.left) pad |= kLeft;
        if (stick.right) pad |= kRight;
        if (stick.up) pad |= kUp;
        if (stick.down) pad |= kDown;
        return pad;
    }

    // A Multi game run's window: where the game before left it (each game is a program of its own, and its window
    // would open where the system puts a new one). The game ending for the next writes it down; the next game reads
    // it, if it was written moments ago (not a run before), and opens its window there, as tall.
    struct Placement {
        int x = 0, y = 0, height = 0;
        bool maximized = false;
    };
    std::filesystem::path PlacementFile() {
        std::error_code error;
        const std::filesystem::path folder = std::filesystem::temp_directory_path(error);
        return error ? std::filesystem::path() : folder / (std::string(port::kCollectionExe) + "-multi-window.txt");
    }
    void KeepPlacement(SDL_Window *window) {
        const std::filesystem::path file = PlacementFile();
        if (file.empty() || IsFullScreen(window)) {
            return;
        }
        Placement at;
        int width = 0;
        SDL_GetWindowPosition(window, &at.x, &at.y);
        SDL_GetWindowSize(window, &width, &at.height);
        at.maximized = SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED;
        std::ofstream(file) << at.x << ' ' << at.y << ' ' << at.height << ' ' << at.maximized << '\n';
    }
    bool TakePlacement(Placement &at) {
        const std::filesystem::path file = PlacementFile();
        std::error_code error;
        if (file.empty() || !std::filesystem::exists(file, error)) {
            return false;
        }
        const auto age = std::filesystem::file_time_type::clock::now() - std::filesystem::last_write_time(file, error);
        bool fresh = !error && age < std::chrono::minutes(1);
        {
            std::ifstream in(file);
            fresh = fresh && (in >> at.x >> at.y >> at.height >> at.maximized) && at.height > 0;
        }
        std::filesystem::remove(file, error);
        return fresh;
    }

} // namespace

// The Display page's Side art, a picture's time while it is on (side_art.h): its pictures loaded (never made here: only
// the launcher's Tools > Make side art makes them, so a game never makes art as it plays; a notice says so while they are
// not made), and chosen as the page says (Follow the fighters: each player's fighter's portrait while they fight; Cover:
// the game's covers, which the launcher downloads; a notice says so where there is none)
void Port::SideArtFrame() {
#ifndef __ANDROID__
    static const SideArtPlan plan = ReadSideArtPlan(SideArtLines());
    // (the Side art picture row's choices, RegisterPortFeatures: 0 the game's order, then Follow the fighters where the
    // game has it, then the pictures by name, and last Cover and Two covers, all there is in a game with no pictures)
    static const std::vector<std::string> names = SideArtNames(plan);
    static const bool follows = TheGame().fighterName && std::any_of(plan.moments.begin(), plan.moments.end(), [](const SideArtMoment &m) { return m.Fighter(); });
    const int choice = FeatureValue("side_art_picture");
    const int covers = static_cast<int>(names.size()) + (plan.moments.empty() ? 0 : follows ? 2 : 1); // (Cover's number)
    const int cover = std::clamp(choice - covers + 1, 0, 2); // (1 Cover, 2 Two covers)
    if (!sideArtTried) {
        sideArtTried = true;
        // (pictures made before, for an older list, are shown until the launcher makes them again)
        if (!cover && !SideArtMade(SideArtFolder(), plan)) {
            shotSaid = "SIDE ART: MAKE IT ON THE LAUNCHER, TOOLS > MAKE SIDE ART";
            shotTicks = kSpeedTicks;
        }
        sideArt.Load(SideArtFolder());
    }
    if (sideArtWatch && ++sideArtWatchPolls % 30 == 0) {
        if (std::string stamp = OwnSideArtStamp(SideArtFolder()); stamp != sideArtOwnStamp) {
            sideArtOwnStamp = std::move(stamp);
            sideArt.Load(SideArtFolder());
        }
    }
    if (!cover) {
        sideArtNoCover = false;
    } else if (!sideArt.HasCover() && !sideArtNoCover) {
        sideArtNoCover = true; // (said once each time it is chosen)
        shotSaid = "NO COVER FOR THIS GAME: SEE THE LAUNCHER, TOOLS > COVERS";
        shotTicks = kSpeedTicks;
    }
    int pick = -1;
    std::string left, right;
    if (follows && choice == 1) {
        const char *one = TheGame().fighterName(0), *two = TheGame().fighterName(1);
        left = one ? one : "";
        right = two ? two : "";
    } else if (const int named = choice - (follows ? 2 : 1); choice > 0 && named >= 0 && named < static_cast<int>(names.size())) {
        for (size_t i = 0; i < plan.moments.size(); i++) {
            if (plan.moments[i].name == names[named]) {
                pick = static_cast<int>(i);
            }
        }
    }
    sideArt.Choose(FeatureValue("side_art") == 2, FeatureValue("side_art_size") == 1, pick, left, right, cover);
#endif
}

// The Pictures page's Export pictures: Side art's pictures copied to exports/pictures beside the saves as "<game>
// <name>.png" (side_art.h, ExportSideArt), where they are made; else a notice to make them on the launcher
void Port::ExportPictures() {
#if defined(GAME_SIDE_ART_LINES) && !defined(__ANDROID__)
    static const SideArtPlan plan = ReadSideArtPlan(GAME_SIDE_ART_LINES);
    if (SideArtMade(SideArtFolder(), plan)) {
        const int n = ExportSideArt(SideArtFolder(), plan, PlayerFolder() + "exports/pictures", GAME_NAME);
        shotSaid = n > 0 ? std::to_string(n) + (n == 1 ? " PICTURE" : " PICTURES") + " EXPORTED TO EXPORTS/PICTURES"
                         : "THE PICTURES COULD NOT BE EXPORTED";
        fprintf(stderr, "pictures: %d exported to %sexports/pictures\n", n, PlayerFolder().c_str());
    } else {
        shotSaid = "MAKE THE PICTURES ON THE LAUNCHER FIRST: TOOLS > MAKE SIDE ART"; // (never made as the game plays)
    }
    shotTicks = kSpeedTicks;
#endif
}

// The sound device's buffer, frames: small, so that little waits there. On Android it is a whole number of
// the device's own blocks (GameActivity.java's RECOMP_AUDIO_BURST, often 192 or 240), at least 10 ms of them:
// 256, the size elsewhere, is no multiple of those, and AAudio given it (with room for only two) ran short
// at a steady beat, a crackle every half second or so (a Retroid Pocket 5, cps2recomp). CPS3RECOMP_AUDIO_FRAMES
// sets it.
static int AudioFrames() {
    if (const char *forced = getenv("CPS3RECOMP_AUDIO_FRAMES"); forced && atoi(forced) > 0) {
        return atoi(forced);
    }
#ifdef __ANDROID__
    const char *burstText = getenv("RECOMP_AUDIO_BURST");
    const char *rateText = getenv("RECOMP_AUDIO_RATE");
    const int burst = burstText ? atoi(burstText) : 0;
    const int rate = rateText && atoi(rateText) > 0 ? atoi(rateText) : 48000;
    if (burst <= 0) {
        return rate / 50; // (not told: 20 ms, SDL's own choice on Android)
    }
    const int least = rate / 100;
    return std::max(1, (least + burst - 1) / burst) * burst;
#else
    return 256;
#endif
}

int RunWindowed(Port &port) {
    const int audioFrames = AudioFrames();
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, std::to_string(audioFrames).c_str());
    if (!port.opt.settingsPath.empty()) {
        g_bindings = LoadBindings(port.opt.settingsPath, Table());
        // solo: only one player, so keys kept for a second with none for the first are the first's (settings of before 2026-12-28)
        const int actions = Table().table.count;
        const auto any = [&](int player) { return std::any_of(g_bindings.key[player], g_bindings.key[player] + actions, [](SDL_Scancode key) { return key != SDL_SCANCODE_UNKNOWN; }); };
        if (g_solo.arcade && Players() > 1 && !any(0) && any(1)) {
            recomp::Ini file(port.opt.settingsPath);
            file.load();
            for (int action = 0; action < actions; action++) {
                std::swap(g_bindings.key[0][action], g_bindings.key[1][action]);
                for (int player = 0; player < 2; player++) {
                    file.set(recomp::BindingSection(false, player), Table().table.actions[action].name, recomp::KeyText(g_bindings.key[player][action]));
                }
            }
            file.save();
        }
    }
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    // (controllers SDL doesn't know, issue #213: gamecontrollerdb.txt beside the program, in the launcher's folder or in
    // the game's own; recomp-common/gamepads.h)
    {
        const char *base = SDL_GetBasePath();
        const std::string mine = port.PlayerFolder();
        recomp::AddGamepadMappings({base ? std::filesystem::u8path(base) : std::filesystem::path(), LauncherFolder(),
                                    mine.empty() ? std::filesystem::path() : std::filesystem::u8path(mine)});
        recomp::MapUnknownJoysticks(); // (and any still unknown: an arcade stick in DirectInput mode)
    }
    // (the window: so many times the board's 224 lines, --scale's or the Display page's)
    const int scale = port.opt.scale > 0 ? port.opt.scale : WindowSize();
    // (the window's name: game.cfg's "title" where a game has one, else its name)
#ifdef GAME_TITLE
    const char *title = GAME_TITLE;
#else
    const char *title = GAME_NAME;
#endif
    title = g_solo.title ? g_solo.title : title; // solo
    // (the picture's shape: the board's 384 x 224 shown 4:3 unless the Display page says otherwise, and as
    // much wider as the widest picture the game's sources may ask for; 4:3 for a picture that fills it)
    const int columns = TheGame().widestPicture ? std::clamp(TheGame().widestPicture(), +Video::kWidth, +Video::kMaxWidth) : Video::kWidth;
    // (with the Display page's bezels, 16:9 at least: the picture in the middle and the bezels beside it, issue #8)
    auto windowShape = [](int across) {
        const float picture = PictureShape(across, Video::kHeight, DisplayShape(), 4.0f / 3.0f * across / Video::kWidth);
        const bool beside = DisplayBezel() != Bezel::Off || FeatureValue("side_art") != 0; // (the bezels, or Side art: side_art.h)
        return beside && DisplayShape() != Shape::Fill ? std::max(picture, 16.0f / 9.0f) : picture;
    };
    // (in a Multi game run, a window where the game before's was: a full screen one is full screen as asked)
    Placement placed;
    const bool carried = !MultiGame().empty() && TakePlacement(placed) && !port.opt.fullscreen;
    // (solo: a window is a step smaller than the screen it is on, of the usual sizes: the user, 2026-12-28. No setting of it)
    const auto stepDown = [] {
        const SDL_DisplayMode *const screen = SDL_GetDesktopDisplayMode(ChosenDisplay() ? ChosenDisplay() : SDL_GetPrimaryDisplay());
        for (const int height : {2880, 2160, 1440, 1080, 900, 720, 540}) {
            if (screen && height < screen->h && height * 16 / 9 < screen->w) {
                return height;
            }
        }
        return screen ? 448 : 900;
    };
    const int windowHeight = carried ? placed.height : g_solo.title && port.opt.scale <= 0 ? stepDown() : Video::kHeight * scale;
    // The window, as an OpenGL window for a shader (shading.h: nothing else draws to it), `at` a place for it (`width`
    // 0: as wide as the picture's shape makes it)
    auto makeWindow = [&](bool opengl, const Placement *at, int width, int height, bool fullscreen) {
        const SDL_PropertiesID properties = SDL_CreateProperties();
        SDL_SetStringProperty(properties, SDL_PROP_WINDOW_CREATE_TITLE_STRING, title);
        SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, width > 0 ? width : std::lround(height * windowShape(columns)));
        SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, height);
        if (at) {
            SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_X_NUMBER, at->x);
            SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_Y_NUMBER, at->y);
        } else {
#ifndef __ANDROID__
            // (on the Display page's screen)
            const SDL_DisplayID display = ChosenDisplay();
            SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_X_NUMBER, SDL_WINDOWPOS_CENTERED_DISPLAY(display));
            SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_Y_NUMBER, SDL_WINDOWPOS_CENTERED_DISPLAY(display));
#endif
        }
#ifdef __ANDROID__
        fullscreen = true; // (a phone's whole screen, its bars hidden)
        const bool fullscreenNow = true;
#else
        // (an arcade resolution: made a window, given its mode (or the desktop switched to the one Switchres makes), then
        // made full screen; a borderless window: made a window, then made to cover the screen)
        const bool borderless = fullscreen && BorderlessFullScreen();
        const bool fullscreenNow = fullscreen && !ArcadeResolution() && !borderless;
#endif
        SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER,
                              SDL_WINDOW_RESIZABLE | (fullscreenNow ? SDL_WINDOW_FULLSCREEN : 0) | (at && at->maximized ? SDL_WINDOW_MAXIMIZED : 0) |
                                  (opengl ? SDL_WINDOW_OPENGL : 0) | (getenv("CPS3RECOMP_HIDDEN_WINDOW") ? SDL_WINDOW_HIDDEN : 0)); // (hidden: for tests)
        SDL_Window *made = SDL_CreateWindowWithProperties(properties);
        SDL_DestroyProperties(properties);
        recomp::sdl::SetWindowIcon(made, kIconPng, kIconPngSize); // (assets/icon: the task bar's, a Linux desktop's)
#ifndef __ANDROID__
        if (made) {
            Arcade().SetFullscreen(made, ArcadeChosen(), fullscreen && !borderless);
            if (borderless) {
                // (made again, for or without a shader: as large as the screen again, where it was before kept)
                if (g_borderless.On()) {
                    recomp::sdl::BorderlessWindow::Cover(made, ChosenDisplay());
                } else {
                    GoFullScreen(made, true);
                }
            } else if (fullscreen && !fullscreenNow) {
                SDL_SetWindowFullscreen(made, true);
            }
        }
#endif
        // (in front: on macOS a program started by one that is not, as the launcher is behind a Multi game run's
        // last game, opens behind the other windows)
        if (made && !getenv("CPS3RECOMP_HIDDEN_WINDOW")) {
            SDL_RaiseWindow(made);
        }
        return made;
    };
    // The picture goes to the window through SDL's GPU API, or through SDL's renderer where there is no
    // device for that (and the dummy video driver of the tests has none) or when asked: --renderer sdl. With a
    // shader preset chosen (the Display page's Shader, or --shader) it goes through the preset with OpenGL instead,
    // where librashader is beside the game and makes the preset; else as without one.
    Presenter presenter;
    std::string presentError;
    const bool wantGpu = port.opt.renderer != "sdl" && strcmp(SDL_GetCurrentVideoDriver(), "dummy") != 0;
    // (the checks, CPS3RECOMP_WINDOW_OFFSCREEN=1 with SDL's offscreen video driver: no window at all (that driver makes none
    // without OpenGL); the GPU's picture drawn as for one of CPS3RECOMP_WINDOW_SIZE, into a texture that size, read back
    // by CPS3RECOMP_WINDOW_SHOT)
    const bool offscreen = wantGpu && getenv("CPS3RECOMP_WINDOW_OFFSCREEN") != nullptr;
    int checkWidth = 1280, checkHeight = 720;
    if (const char *size = getenv("CPS3RECOMP_WINDOW_SIZE")) {
        sscanf(size, "%dx%d", &checkWidth, &checkHeight);
    }
    const bool canShade = strcmp(SDL_GetCurrentVideoDriver(), "dummy") != 0;
    std::string shaderError;
    std::string preset = canShade ? port.ShaderPreset(&shaderError) : "";
    if (!shaderError.empty()) {
        // (Your own with no preset to draw with: why, in the log and to the player)
        fprintf(stderr, "shader: Your own: %s; the picture is drawn without it\n", shaderError.c_str());
        port.shaderProblem = recomp::i18n::TrFormat("Your own shader: {}", {shaderError});
    }
    int shaderValue = FeatureValue("display_shader");
    std::string shaderOwn = port.ownShader; // (the name Your own's preset was found by)
    if (!preset.empty() && !Shading::Available(shaderError)) {
        fprintf(stderr, "shader: %s; the picture is drawn without it\n", shaderError.c_str());
        preset.clear();
    }
    if (offscreen) {
        preset.clear();
    }
    bool startFull = port.opt.fullscreen || ArcadeResolution(); // (with the CRT output on, always full screen on it)
#if defined(__linux__) && !defined(__ANDROID__)
    // (gamescope, the Steam Deck's and Steam Machine's Game Mode: it scales any window to the screen with bars of its
    // own, so a window shaped like the picture has no room beside it for bezels or Side art; full screen there is the
    // screen's own shape)
    if (const char *desktop = getenv("XDG_CURRENT_DESKTOP"); (desktop && strcmp(desktop, "gamescope") == 0) || getenv("GAMESCOPE_WAYLAND_DISPLAY")) {
        startFull = true;
    }
#endif
    SDL_Window *window = offscreen ? nullptr : makeWindow(!preset.empty(), carried ? &placed : nullptr, 0, windowHeight, startFull);
    // (the checks, CPS3RECOMP_WINDOW_SIZE=WxH: the window that size, as a full screen of that shape would be)
    if (getenv("CPS3RECOMP_WINDOW_SIZE") && window && checkWidth > 0 && checkHeight > 0) {
        SDL_SetWindowSize(window, checkWidth, checkHeight);
        SDL_SyncWindow(window);
    }
    // (opened as the preset says, or as without one when that fails)
    auto openPresenter = [&]() {
        if (!preset.empty()) {
            if (presenter.OpenShaded(window, preset, shaderError)) {
                return true;
            }
            fprintf(stderr, "shader %s: %s; the picture is drawn without it\n", preset.c_str(), shaderError.c_str());
            port.shaderProblem = recomp::i18n::TrFormat("The shader {} didn't load: {}",
                                                        {recomp::shaders::Utf8(recomp::shaders::PathOf(preset).filename()), shaderError});
            preset.clear();
            // (an OpenGL window is drawn to by nothing else: one that is not, where this one is)
            Placement at;
            int width = 0;
            SDL_GetWindowPosition(window, &at.x, &at.y);
            SDL_GetWindowSize(window, &width, &at.height);
            at.maximized = SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED;
            const bool fullscreen = IsFullScreen(window);
            SDL_DestroyWindow(window);
            window = makeWindow(false, &at, width, at.height, fullscreen);
            if (!window) {
                presentError = SDL_GetError();
                return false;
            }
        }
        if (offscreen) {
            return presenter.OpenOffscreen(std::max(checkWidth, 1), std::max(checkHeight, 1), false, presentError);
        }
        return presenter.Open(window, wantGpu, presentError);
    };
    presenter.SetVsync(WaitsForScreen()); // (kept when it is opened again)
    if ((!window && !offscreen) || !openPresenter()) {
        fprintf(stderr, "SDL window: %s\n", window || offscreen ? presentError.c_str() : SDL_GetError());
        return 1;
    }
    if (wantGpu && !presenter.UsesGpu() && !presenter.Shaded()) {
        fprintf(stderr, "no GPU device (%s): the picture goes through SDL's renderer\n", presentError.c_str());
    }
    // (the shader's own settings, for the menu's Shader settings page: set in the shader drawing now)
    port.setShaderParameter = [&presenter](const std::string &name, float value) {
        if (presenter.Shaded()) {
            presenter.Shader()->SetParameter(name, value);
        }
    };
    auto sayPresenter = [&]() {
        port.ShaderLoaded(presenter.Shaded() ? &presenter.Shader()->Parameters() : nullptr, preset);
        if (presenter.Shaded() && (getenv("CPS3RECOMP_SHADER_SHOT") || getenv("CPS3RECOMP_WINDOW_SHOT"))) {
            presenter.Shader()->keepLast = true;
        }
        if (port.opt.stats || ArcadeResolution()) {
            fprintf(stderr, "picture: %s\n", presenter.Shaded()  ? ("OpenGL, shader " + preset).c_str()
                                             : presenter.UsesGpu() ? SDL_GetGPUDeviceDriver(presenter.Device())
                                                                   : SDL_GetRendererName(presenter.Renderer()));
        }
    };
    sayPresenter();
    // The Display page's Shader changed in the menu: another preset in the same window, or the window made again
    // for or without OpenGL, where it is and as large
    auto followShader = [&]() {
        const int value = FeatureValue("display_shader");
        // (or Your own's preset chosen by another name, while Your own is chosen)
        if ((value == shaderValue && (value != port::kYourOwnShaderChoice || port.ownShader == shaderOwn)) || !port.opt.shader.empty() ||
            !canShade) {
            return;
        }
        shaderValue = value;
        shaderOwn = port.ownShader;
        std::string next = port.ShaderPreset(&shaderError);
        if (!shaderError.empty()) {
            fprintf(stderr, "shader: Your own: %s; the picture is drawn without it\n", shaderError.c_str());
            port.shaderProblem = recomp::i18n::TrFormat("Your own shader: {}", {shaderError});
        }
        if (!next.empty() && !Shading::Available(shaderError)) {
            fprintf(stderr, "shader: %s; the picture is drawn without it\n", shaderError.c_str());
            next.clear();
        }
        if (next == preset) {
            return;
        }
        if (!next.empty() && presenter.Shaded()) {
            if (presenter.SetPreset(next, shaderError)) {
                preset = next;
                sayPresenter();
            } else {
                fprintf(stderr, "shader %s: %s; the one before is kept\n", next.c_str(), shaderError.c_str());
                while (!shaderError.empty() && shaderError.back() == '.') {
                    shaderError.pop_back(); // (librashader's ends with one)
                }
                port.shaderProblem = recomp::i18n::TrFormat("The shader {} didn't load: {}. The one before is kept.",
                                                            {recomp::shaders::Utf8(recomp::shaders::PathOf(next).filename()), shaderError});
            }
            return;
        }
        Placement at;
        int width = 0;
        SDL_GetWindowPosition(window, &at.x, &at.y);
        SDL_GetWindowSize(window, &width, &at.height);
        at.maximized = SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED;
        const bool fullscreen = IsFullScreen(window);
        presenter.Close();
        SDL_DestroyWindow(window);
        preset = next;
        window = makeWindow(!preset.empty(), &at, width, at.height, fullscreen);
        if (!window || !openPresenter()) {
            fprintf(stderr, "SDL window: %s\n", window ? presentError.c_str() : SDL_GetError());
            port.quit = true;
            return;
        }
        sayPresenter();
    };

    // Sound: how much is kept waiting to be played (seconds), and how much is too much. The device is asked
    // for small buffers, so that little waits there either. (CPS3RECOMP_AUDIO_LOG: what is waiting, printed
    // once a second, and nothing heard.)
    // (A device taking bigger blocks, Android's, needs more waiting: each frame's sound comes all at once,
    // and a block must find what it takes.)
    const double kAudioWaiting = std::max(0.028, 0.012 + 2.0 * audioFrames / 48000), kAudioMost = std::max(0.11, kAudioWaiting + 0.08);
    const bool audioLog = getenv("CPS3RECOMP_AUDIO_LOG") != nullptr;
    double audioLeast = 1;
    int audioDropped = 0;
    // (--mute starts with no sound; the menu's Sound row switches it on, so the device is opened all the same)
    SDL_AudioStream *audio = nullptr;
    SDL_AudioStream *blips = nullptr; // (solo: the menus' sounds)
    std::vector<int16_t> menuMusic;
    PauseFilter pauseFilter;
    Seam seam;            // solo: (between the menus' sound and the game's)
    bool onTitle = false; // solo: (the main menu was open in the last pass)
    port.menu.muted = port.opt.mute;
    float heardVolume = 1.0f;
    // (for the checks, CPS3RECOMP_AUDIO_SINK=FILE:RATE[:QUANTUM]: no sound device; the stream is taken by the clock as a
    // device at RATE would take it, QUANTUM frames at a time (as PipeWire's quantum), and what it plays written to FILE,
    // 16-bit stereo; a quantum the stream could not fill is counted, and silence written for what was missing.
    // games/sfiii3/checkko.sh hears the knock-out through it at the Steam Machine's 48 kHz and the Mac's 44.1 kHz)
    struct Sink {
        FILE *file = nullptr;
        int rate = 0, quantum = 0;
        uint64_t start = 0, taken = 0, short_ = 0;
        std::vector<int16_t> buffer;
    } sink;
    if (const char *spec = getenv("CPS3RECOMP_AUDIO_SINK")) {
        const std::string s = spec;
        const size_t colon = s.find(':');
        if (colon != std::string::npos) {
            sink.file = fopen(s.substr(0, colon).c_str(), "wb");
            sink.rate = atoi(s.c_str() + colon + 1);
            const size_t second = s.find(':', colon + 1);
            sink.quantum = second == std::string::npos ? 512 : std::max(1, atoi(s.c_str() + second + 1));
        }
        if (!sink.file || sink.rate <= 0) {
            fprintf(stderr, "CPS3RECOMP_AUDIO_SINK: FILE:RATE[:QUANTUM]\n");
            return 1;
        }
    }
    const auto drainSink = [&]() {
        if (!sink.file || !audio) {
            return;
        }
        const uint64_t now = SDL_GetTicksNS();
        if (!sink.start) {
            sink.start = now;
        }
        const uint64_t due = (now - sink.start) * static_cast<uint64_t>(sink.rate) / 1000000000ull / static_cast<uint64_t>(sink.quantum) * static_cast<uint64_t>(sink.quantum);
        sink.buffer.resize(static_cast<size_t>(sink.quantum) * 2);
        for (; sink.taken < due; sink.taken += static_cast<uint64_t>(sink.quantum)) {
            const int want = sink.quantum * 4;
            const int got = std::max(0, SDL_GetAudioStreamData(audio, sink.buffer.data(), want));
            if (got < want) {
                sink.short_++;
                memset(reinterpret_cast<uint8_t *>(sink.buffer.data()) + got, 0, static_cast<size_t>(want - got));
            }
            fwrite(sink.buffer.data(), 1, static_cast<size_t>(want), sink.file);
        }
    };
    {
        const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, static_cast<int>(Machine::kSampleRate + 0.5)};
        if (sink.file) {
            const SDL_AudioSpec to{SDL_AUDIO_S16, 2, sink.rate};
            audio = SDL_CreateAudioStream(&spec, &to);
        } else {
            audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
        }
        if (audio && sink.file) {
            if (audioLog) {
                fprintf(stderr, "audio: a sink of %d Hz, %d frames a quantum\n", sink.rate, sink.quantum);
            }
        } else if (audio) {
            SDL_ResumeAudioStreamDevice(audio);
            if (audioLog) {
                SDL_AudioSpec device{};
                int frames = 0;
                SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(audio), &device, &frames);
                fprintf(stderr, "audio: device %d Hz, %d channels, %d frames a buffer (%s)\n", device.freq, device.channels, frames, SDL_GetCurrentAudioDriver());
            }
        } else {
            fprintf(stderr, "Audio: %s\n", SDL_GetError());
        }
    }

    // The custom soundtrack (soundtrack.h): a stream of its own, at its files' rate, opened when it first plays
    SDL_AudioStream *music = nullptr;
    SDL_AudioSpec musicSpec{SDL_AUDIO_F32, 2, 0};
    std::vector<float> musicMade;
    std::vector<int16_t> heard;
    bool musicSilent = false;

    std::vector<SDL_Gamepad *> gamepads; // (those connected, in the order they came)
    // Each player's gamepad: those the launcher's Controllers page gave a player, then the rest in the order they came
    // (recomp-common bindings.h: [controllers]); given out again when one comes or goes, not every frame
    const recomp::PadChoices padChoices = port.opt.settingsPath.empty() ? recomp::PadChoices{} : recomp::LoadPadChoices(port.opt.settingsPath);
    SDL_Gamepad *playerPads[recomp::kBindMaxPlayers] = {};
    auto playerOf = [&](SDL_JoystickID id) {
        for (int player = 0; player < recomp::kBindMaxPlayers; player++) {
            if (playerPads[player] && SDL_GetGamepadID(playerPads[player]) == id) {
                return player;
            }
        }
        return -1;
    };
    int padsGivenFor = -1; // (the players they were given out for; -1: to do again)
    // The in-game menu: opened and closed by Esc, F1, a gamepad stick's click or its Start and Select
    // together (the game is left from its "Quit game"). While it is open the game stands still and the
    // controls work the menu; buttons held as it closes do not reach the game until let go.
    std::vector<uint32_t> menuBase, menuPicture, shown, overlay;
    uint64_t menuVersion = 0, overlayVersion = 0, menuShotVersion = 0; // (NativeGpu::Overlay's)
    uint32_t menuWidth = 0, menuHeight = 0;
    // (the menu's picture's size where it is drawn on the screen's own pixels: Port::MenuPicture; 0: as usual)
    int menuWantWidth = 0, menuWantHeight = 0;
    bool menuDirty = false;
    // (where the menu's picture is in the window, and its size, as last drawn: for the mouse, recomp-common/menu_sdl.h)
    recomp::sdl::MenuPlace menuPlace;
    uint16_t previousPad = 0, heldAtClose = 0;
    uint16_t scriptedButton = 0; // (solo: ... its p and k)
    bool scriptedStart = false; // (solo: the menu script's s)
    SoloPresses soloPresses, soloStart; // (solo: its menus' presses, and Start's)
    SoloPresses soloBack; // solo: the Back button's, of the move list
    recomp::MenuRepeat menuRepeat; // (the arrows held go on through the rows and the choices)
    int triggerHeld = 0;
    // (the practice point's left shoulder: when it went down, 0 if not waiting; tapped, back to the point; held
    // kPointHold, the point set. And the left trigger once it has made a chord with the shoulder: not rewind until let go)
    constexpr uint64_t kPointHold = 500; // milliseconds
    uint64_t shoulderDownAt = 0;
    bool triggerChorded = false;
    recomp::sdl::MenuChord menuChord; // a gamepad's Start and Select (Back) together: the menu
    // (with a zoom to work, the left stick's click opens the menu when it is let go, unless a shoulder was pressed
    // while it was held: then it was the zoom's. Only when the launcher's Menu button has the left stick's click:
    // recomp-common/menu_buttons.h)
    bool stickWaiting = false;
    uint64_t startPausedAt = 0; // (solo: when Start alone last opened or closed the menu)
    bool away = false;       // solo: another window is in front
    bool chooseBack = false; // solo: Back was pressed at character select (its sound is still to be made)
    auto toggleMenu = [&]() {
        if (port.net) {
            // (online: the game goes on for both players; Esc gives up a wait, and in a match opens the match's own menu
            // over it, or asks whether to leave when there is nothing to choose: Port::OpenOnlineMenu)
            if (port.connecting && !port.net->Arcade()) {
                port.LeaveOnline();
            } else if (port.menu.IsOpen() || port.leaving) {
                port.menu.Close();
                port.leaving = false;
            } else {
                port.OpenOnlineMenu();
            }
            return;
        }
        if (port.menu.solo.IsOpen()) {
            port.menu.solo.Press(recomp::kMenuBack); // solo: Esc and the menu button go back a page
        } else if (port.menu.IsOpen()) {
            port.menu.Close();
        } else if (!port.typing && port.SoloBack()) { // solo: out of character select, a step at a time
            chooseBack = true;
        } else {
            // (the game's picture under the menu: the GPU's, with the menu over it on the GPU, where the last frame was
            // made for it; else the CPU's)
            menuBase.clear();
            if (!port.machine->GpuFrame() || !presenter.CanShowNative()) {
                port.MenuPicture(menuBase, menuWidth, menuHeight, menuWantWidth, menuWantHeight);
            }
            if (g_solo.arcade) { // solo: its own menus: pause while playing, the main menu otherwise
                port.menu.solo.Open(g_solo.playing() || (g_startPauses && g_startPauses()) ? SoloMenu::Page::Pause : SoloMenu::Page::Main);
            } else {
                port.menu.Open(true);
            }
            menuDirty = true;
        }
    };
    // solo: Back (the coin button, which a match has no use for) and Tab: the move list, from the fight or the pause menu
    auto toggleMoves = [&]() {
        if (port.net || port.typing || (!port.menu.IsOpen() && !(g_startPauses && g_startPauses())) || (port.menu.IsOpen() && !port.menu.solo.IsOpen())) {
            return;
        }
        if (!port.menu.IsOpen()) {
            menuBase.clear();
            if (!port.machine->GpuFrame() || !presenter.CanShowNative()) {
                port.MenuPicture(menuBase, menuWidth, menuHeight, menuWantWidth, menuWantHeight);
            }
        }
        port.menu.solo.Moves();
        menuDirty = true;
    };
    // solo: the game opens on the Solo Edition's main menu, once the game has made a picture (its width is known then); not in the
    // checks' runs, which work the game themselves
    bool soloTitle = g_solo.arcade && !port.opt.headless && !port.opt.autoPlay && !port.opt.online && port.opt.stateLoad.empty() &&
                     port.opt.moviePlay.empty() && port.opt.keys.empty() && MultiGame().empty();
    // Online, the chat (Port::typing): T on the keyboard, the right stick's click or the touch screen's Chat button
    // opens a line to type, and the system's text input with it (on a Steam Deck or a phone, its own on-screen
    // keyboard); Enter sends it, Esc (or the click again) puts it away. Meanwhile the keyboard is the chat's, and after
    // it, not the game's until every key is let go (the Enter that sent it is not the game's Start).
    uint64_t readAt = 0; // solo: (when the controls were last read, for SOLO_TIMES)
    uint64_t openedByT = 0; // (when T opened it: its own letter, if the system sends it as text too, is not the line's)
    bool keysAfterChat = false;
    auto chatOpen = [&](bool open) {
        if (open == port.typing || (open && (!port.net || port.connecting || port.leaving || port.menu.IsOpen()))) {
            return;
        }
        port.typing = open;
        port.typed.clear();
        if (open) {
            int w = 0, h = 0;
            SDL_GetWindowSize(window, &w, &h);
            const SDL_Rect area{0, h * 3 / 4, w / 2, h / 12};
            SDL_SetTextInputArea(window, &area, 0);
            SDL_StartTextInput(window);
        } else {
            SDL_StopTextInput(window);
            keysAfterChat = true;
        }
    };
    // Save state, Load state, the slot before and after: F5, F9, F6 and F7, or the player's keys and buttons (the
    // Controllers page's, recomp::StatePresses). Alone: not online. A word on the screen, and what the slot holds
    auto stateKey = [&](unsigned press) {
        if (port.net || port.menu.IsOpen()) {
            return; // (online: no save states)
        }
        auto upper = [](std::string words) { // (the screen's writing has capitals alone)
            for (char &c : words) {
                c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
            }
            return words;
        };
        const int slot = port.menu.Slot();
        std::string error;
        const std::string path = port.StatePath(slot);
        if (press & recomp::kStateSave) {
            const bool saved = port.SaveState(path, error);
            port.menu.ForgetSlots();
            if (!saved) {
                fprintf(stderr, "state %d: %s\n", slot, error.c_str());
            }
            port.shotSaid = saved ? "STATE SAVED  SLOT " + std::to_string(slot) : "STATE NOT SAVED";
        } else if (press & recomp::kStateLoad) {
            const bool loaded = port.LoadState(path, error);
            if (!loaded) {
                fprintf(stderr, "state %d: %s\n", slot, error.c_str());
            }
            port.shotSaid = loaded ? "STATE LOADED  SLOT " + std::to_string(slot) : "NO STATE IN SLOT " + std::to_string(slot);
        } else if (press & (recomp::kStateSlotPrev | recomp::kStateSlotNext)) {
            port.menu.SetSlot(slot + (press & recomp::kStateSlotNext ? 1 : -1));
            port.shotSaid = upper(port.menu.SlotLine(port.menu.Slot()));
        } else {
            return;
        }
        port.shotTicks = Port::kSpeedTicks;
    };
    recomp::StatePresses statePresses; // (their keys and buttons: once as each goes down)
    // A Multi game run (the launcher's Multi game page): N or a gamepad's left shoulder for the next game, F or
    // the left trigger held to fast-forward (each when the player has not given it to the game)
    const bool multi = !MultiGame().empty();
    // (a touch screen's controls: touch.h)
    TouchControls touch;
    // The mouse pointer hidden while it is still (recomp-common's idle_cursor.h), and kept while something takes the mouse
    recomp::sdl::IdleMouse idleMouse;
    const auto controlsHeld = [&]() {
        int keyCount = 0;
        const bool *keys = SDL_GetKeyboardState(&keyCount);
        uint64_t held = 0;
        for (int player = 0; player < Players() && player < Machine::kMaxPlayers; player++) {
            uint16_t one = ReadKeyboard(keys, player);
            if (!g_solo.arcade && player < recomp::kBindMaxPlayers && playerPads[player]) {
                one |= ReadGamepad(playerPads[player], player);
            }
            for (size_t i = 0; g_solo.arcade && player == 0 && i < gamepads.size(); i++) { // (solo: every gamepad is the player's, below)
                one |= ReadGamepad(gamepads[i], 0);
            }
            held |= static_cast<uint64_t>(one) << (16 * player);
        }
        return held;
    };
    uint64_t controlsRead = 0, controlsBefore = 0;
    bool again = false, settles = false;
    uint64_t earlyFrames = 0;
    std::vector<uint32_t> touchPicture;
    // (online in the window look: the menu over the game, which goes on, drawn at the screen's size on the overlay)
    std::vector<uint32_t> onlineMenuPicture, onlineMenuWhite;
    std::string modelPanelKey; // (what the model viewer's panel on the overlay shows)
    int onlineMenuWidth = 0, onlineMenuHeight = 0;
    Uint64 onlineMenuNext = 0;
    bool onlineMenuShown = false;
    int touchKeptWidth = 0, touchKeptHeight = 0; // (the touch controls' picture's size, put back when the menu closes)
    // The open menu answers a finger itself, the touch controls on or off (with them off and no gamepad, it is the only
    // way back to them): a finger put down on it and lifted where it went down does what a click does on the row under
    // it, and slid up or down moves through the rows a row at a time. A finger on one of the touch controls'
    // buttons is still theirs (Menu closes it, the first two choose and go back). What it chose is done in the loop,
    // after the events (menuTaps)
    std::vector<recomp::Menu::Chosen> menuTaps;
    struct MenuFinger {
        SDL_FingerID id = 0;
        bool down = false, slid = false;
        float x0 = 0, y0 = 0, stepY = 0;
    } menuFinger;
    touch.before = [&](const SDL_Event &e, float x, float y) {
        auto tell = [&](recomp::MenuMouse what) {
            if (menuPlace.w > 0 && menuPlace.h > 0) {
                float mx = 0, my = 0;
                menuPlace.ToMenu(x, y, mx, my);
                menuTaps.push_back(port.menu.Shared().Mouse(what, mx, my));
            }
        };
        if (e.type == SDL_EVENT_FINGER_DOWN) {
            if (port.net || !port.menu.IsOpen() || touch.OnButton(x, y)) {
                return false;
            }
            // (not chosen yet: choosing a row can scroll the list, and the lift's click, by where the rows were last
            // drawn, would then land on another row)
            menuFinger = {e.tfinger.fingerID, true, false, x, y, y};
            return true;
        }
        if (!menuFinger.down || e.tfinger.fingerID != menuFinger.id) {
            return false;
        }
        if (e.type == SDL_EVENT_FINGER_MOTION) {
            // (a row's worth of sliding, about a twentieth of the menu's height, is a row)
            const float row = std::max(1.0f, menuPlace.h / 20);
            menuFinger.slid = menuFinger.slid || std::hypot(x - menuFinger.x0, y - menuFinger.y0) > row * 0.5f;
            for (; port.menu.IsOpen() && menuFinger.slid && y - menuFinger.stepY <= -row; menuFinger.stepY -= row) {
                tell(recomp::MenuMouse::WheelDown);
            }
            for (; port.menu.IsOpen() && menuFinger.slid && y - menuFinger.stepY >= row; menuFinger.stepY += row) {
                tell(recomp::MenuMouse::WheelUp);
            }
            return true;
        }
        menuFinger.down = false;
        if (e.type == SDL_EVENT_FINGER_UP && !menuFinger.slid && port.menu.IsOpen()) {
            tell(recomp::MenuMouse::Click);
        }
        return true;
    };
    auto takeMenuTaps = [&]() {
        for (const recomp::Menu::Chosen &chosen : menuTaps) {
            if (!port.menu.IsOpen()) {
                break;
            }
            port.MenuAct(port.menu.Take(chosen));
            menuDirty = true;
            if (!port.menu.IsOpen()) {
                heldAtClose = previousPad;
            }
        }
        menuTaps.clear();
    };
    // (checks: CPS3RECOMP_TOUCH_LOG, the touch controls' read logged each frame it presses something)
    const bool touchLog = getenv("CPS3RECOMP_TOUCH_LOG") != nullptr;
    // (the menu's Zoom row, as last seen: a change there is the camera's, and a zoom's press is the row's)
    int zoomRow = port.zoom.Choice();
    const double kFrameNs = 1e9 / Machine::kFramesPerSecond;
    uint64_t nextFrame = SDL_GetTicksNS();
    bool running = true;
    recomp::QuitPress quitPress; // (Quit to launcher's key or button: the Controllers page's, nothing until chosen)
    // The CRT picture (the menu's command: recomp-common's crt_picture.h): a test grid in place of the game, which
    // doesn't run meanwhile; the player's presses its own
    recomp::sdl::CrtPictureAdjust crtPicture;
    // The menu's Set up buttons (recomp-common's button_panel.h): over the menu, which stays open, every key and gamepad
    // event its until it closes; what it sets goes into the bindings at once and into settings.ini
    recomp::sdl::ButtonSetup buttonSetup;
    const auto drawButtonSetup = [&](uint32_t *pixels, int w, int h) {
        buttonSetup.Draw(pixels, w, h, SDL_GetTicks(), port.menu.Compact());
    };
    // (online, in place of the match's menu while it is open: the game goes on under it)
    port.onlinePanel = [&](uint32_t *pixels, int w, int h) {
        if (!buttonSetup.IsOpen()) {
            return false;
        }
        buttonSetup.Draw(pixels, w, h, SDL_GetTicks(), port.menu.Compact());
        return true;
    };
    struct PanelGone { // (it draws what is this function's own: gone with it)
        Port &port;
        ~PanelGone() { port.onlinePanel = [](uint32_t *, int, int) { return false; }; }
    } panelGone{port};
    auto buttonSetupEvent = [&](const SDL_Event &ev) {
        switch (ev.type) {
        case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP: case SDL_EVENT_TEXT_INPUT:
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN: case SDL_EVENT_GAMEPAD_BUTTON_UP: case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        case SDL_EVENT_MOUSE_MOTION: case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP: case SDL_EVENT_MOUSE_WHEEL:
            break;
        default:
            return false; // (a window's, a gamepad coming or going, quitting: as always)
        }
        const recomp::sdl::ButtonSetup::Result result = buttonSetup.Event(ev, window, &menuPlace);
        menuDirty = true;
        if (result == recomp::sdl::ButtonSetup::Result::Done) {
            const bool gamepad = buttonSetup.Gamepad();
            const auto changed = recomp::sdl::ApplyButtonSetup(g_bindings, Table().table, buttonSetup.Player(), gamepad, buttonSetup.Given());
            if (!changed.empty() && !port.opt.settingsPath.empty()) {
                recomp::Ini file(port.opt.settingsPath);
                file.load();
                for (const auto &[player, action] : changed) {
                    file.set(recomp::BindingSection(gamepad, player), Table().table.actions[action].name,
                             gamepad ? recomp::PadText(g_bindings.pad[player][action]) : recomp::KeyText(g_bindings.key[player][action]));
                }
                file.save();
            }
            port.menu.Note(recomp::i18n::Tr(changed.empty() ? "Your buttons are as they were." : "Your buttons are set."));
        }
        return true;
    };
    // solo: the buttons' page (SoloMenu::Asking): the next button or key pressed is the attack's; one that had it before gets the attack's old one, so
    // that every attack always has one. Start keeps its own. Start, Back or Esc leaves it as it was. The directions likewise (from 6 on; a player asked for
    // it, 2026-12-29), and only when one of them is asked for: a direction pressed for an attack is not taken
    static constexpr const char *kAttacks[] = {"lp", "mp", "hp", "lk", "mk", "hk", "up", "down", "left", "right"};
    bool soloOnPad = false, soloGiven = false; // (what the player last touched; the button just given still held: no press in the menu)
    const auto actionOf = [](const char *name) {
        for (int i = 0; i < Table().table.count; i++) {
            if (!strcmp(Table().table.actions[i].name, name)) {
                return i;
            }
        }
        return 0;
    };
    port.menu.solo.buttonName = [&](int attack) -> std::string {
        const int action = actionOf(kAttacks[attack]);
        std::string name = soloOnPad ? recomp::PadText(g_bindings.pad[0][action]) : recomp::KeyText(g_bindings.key[0][action]);
        static constexpr std::pair<const char *, const char *> kNames[] = {{"leftshoulder", "LB"}, {"rightshoulder", "RB"}, {"lefttrigger", "LT"}, {"righttrigger", "RT"}, {"leftstick", "LEFT STICK"}, {"rightstick", "RIGHT STICK"}, {"dpup", "PAD UP"}, {"dpdown", "PAD DOWN"}, {"dpleft", "PAD LEFT"}, {"dpright", "PAD RIGHT"}, {"none", "-"}};
        for (const auto &[one, ours] : kNames) {
            name = name == one ? ours : name;
        }
        for (char &c : name) {
            c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
        }
        return name;
    };
    auto soloButtonEvent = [&](const SDL_Event &ev) {
        const bool key = ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat, button = ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN,
                   trigger = ev.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && (ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || ev.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) && ev.gaxis.value > 16000;
        if (key || button || trigger) {
            soloOnPad = !key;
        }
        const int attack = port.menu.solo.Asking();
        if (attack < 0 || !(key || button || trigger)) {
            return false;
        }
        const auto over = [&](bool given) {
            port.menu.solo.Asked(given);
            soloGiven = true;
            menuDirty = true;
            return true;
        };
        const int action = actionOf(kAttacks[attack]);
        if (key ? ev.key.scancode == SDL_SCANCODE_ESCAPE : button && (ev.gbutton.button == SDL_GAMEPAD_BUTTON_START || ev.gbutton.button == SDL_GAMEPAD_BUTTON_BACK || ev.gbutton.button == SDL_GAMEPAD_BUTTON_GUIDE)) {
            return over(false);
        }
        recomp::PadInput input;
        input.button = button ? ev.gbutton.button : -1, input.axis = trigger ? ev.gaxis.axis : -1;
        const auto has = [&](int one) { return key ? g_bindings.key[0][one] == ev.key.scancode : g_bindings.pad[0][one].button == input.button && g_bindings.pad[0][one].axis == input.axis; };
        int before = -1;
        for (const char *const other : kAttacks) {
            before = has(actionOf(other)) ? actionOf(other) : before;
        }
        for (const char *const fixed : {"up", "down", "left", "right", "start", "coin"}) {
            if (has(actionOf(fixed)) && (attack < 6 || !strcmp(fixed, "start") || !strcmp(fixed, "coin"))) {
                return true;
            }
        }
        if (key && (ev.key.scancode == SDL_SCANCODE_RETURN || ev.key.scancode == SDL_SCANCODE_SPACE || ev.key.scancode == SDL_SCANCODE_BACKSPACE || (attack < 6 && ev.key.scancode >= SDL_SCANCODE_RIGHT && ev.key.scancode <= SDL_SCANCODE_UP) || (ev.key.scancode >= SDL_SCANCODE_F1 && ev.key.scancode <= SDL_SCANCODE_F12))) {
            return true; // (the menus' own)
        }
        if (key) {
            if (before >= 0) {
                g_bindings.key[0][before] = g_bindings.key[0][action];
            }
            g_bindings.key[0][action] = ev.key.scancode;
        } else {
            if (before >= 0) {
                g_bindings.pad[0][before] = g_bindings.pad[0][action];
            }
            g_bindings.pad[0][action] = input;
        }
        if (!port.opt.settingsPath.empty()) {
            recomp::Ini file(port.opt.settingsPath);
            file.load();
            for (const char *const one : kAttacks) {
                file.set(recomp::BindingSection(!key, 0), one, key ? recomp::KeyText(g_bindings.key[0][actionOf(one)]) : recomp::PadText(g_bindings.pad[0][actionOf(one)]));
            }
            file.save();
        }
        return over(true);
    };
    std::vector<uint32_t> crtGrid;
    auto crtPress = [&](recomp::sdl::CrtAction action) {
        using Result = recomp::sdl::CrtPictureAdjust::Result;
        const Result result = crtPicture.Press(action, SDL_GetTicksNS());
        if (result == Result::Kept) {
            recomp::sdl::SaveCrtGeometry(crtPicture.Now());
            if (crtPicture.Applied() != crtPicture.Now()) {
                Arcade().SetGeometry(crtPicture.Now());
            }
        } else if (result == Result::Cancelled && crtPicture.Applied() != crtPicture.Was()) {
            Arcade().SetGeometry(crtPicture.Was());
        }
        if (result != Result::Open) {
            nextFrame = SDL_GetTicksNS();
            Arcade().Menu(); // (its time not the game's)
        }
    };
    // (an event of the CRT picture's: true where it took it)
    auto crtEvent = [&](const SDL_Event &ev) {
        using recomp::sdl::CrtAction;
        if (ev.type == SDL_EVENT_KEY_DOWN) {
            switch (ev.key.scancode) {
            case SDL_SCANCODE_LEFT: crtPress(CrtAction::Left); break;
            case SDL_SCANCODE_RIGHT: crtPress(CrtAction::Right); break;
            case SDL_SCANCODE_UP: crtPress(CrtAction::Up); break;
            case SDL_SCANCODE_DOWN: crtPress(CrtAction::Down); break;
            case SDL_SCANCODE_Q: crtPress(CrtAction::Narrower); break;
            case SDL_SCANCODE_E: crtPress(CrtAction::Wider); break;
            case SDL_SCANCODE_DELETE: case SDL_SCANCODE_BACKSPACE: crtPress(CrtAction::Reset); break;
            case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: if (!ev.key.repeat) crtPress(CrtAction::Keep); break;
            case SDL_SCANCODE_ESCAPE: if (!ev.key.repeat) crtPress(CrtAction::Cancel); break;
            default: break;
            }
            return true;
        }
        if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
            switch (ev.gbutton.button) {
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT: crtPress(CrtAction::Left); break;
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: crtPress(CrtAction::Right); break;
            case SDL_GAMEPAD_BUTTON_DPAD_UP: crtPress(CrtAction::Up); break;
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN: crtPress(CrtAction::Down); break;
            case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: crtPress(CrtAction::Narrower); break;
            case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: crtPress(CrtAction::Wider); break;
            case SDL_GAMEPAD_BUTTON_WEST: crtPress(CrtAction::Reset); break;
            case SDL_GAMEPAD_BUTTON_SOUTH: crtPress(CrtAction::Keep); break;
            case SDL_GAMEPAD_BUTTON_EAST: case SDL_GAMEPAD_BUTTON_BACK: crtPress(CrtAction::Cancel); break;
            default: break;
            }
            return true;
        }
        return ev.type == SDL_EVENT_KEY_UP || ev.type == SDL_EVENT_GAMEPAD_BUTTON_UP || ev.type == SDL_EVENT_GAMEPAD_AXIS_MOTION ||
               ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_MOUSE_BUTTON_UP || ev.type == SDL_EVENT_TEXT_INPUT;
    };
    // solo: a sound of the menus
    auto playBlip = [&](SoloMenu::Blip blip) {
        if (static const char *to = getenv("SOLO_BLIPS"); to && blip != SoloMenu::Blip::None) { // (filming: the sound itself, to PREFIX<which>.raw)
            const std::vector<int16_t> sound = SoloMenu::Sound(blip, port.machine->board.Samples(), port.machine->board.SamplesSize());
            if (FILE *f = fopen((to + std::to_string(static_cast<int>(blip)) + ".raw").c_str(), "wb")) {
                fwrite(sound.data(), sizeof(int16_t), sound.size(), f);
                fclose(f);
            }
        }
        if (!audio || blip == SoloMenu::Blip::None) {
            return;
        }
        // (its own stream: over the music, and at once)
        if (!blips) {
            const SDL_AudioSpec spec = {SDL_AUDIO_S16, 2, static_cast<int>(Machine::kSampleRate + 0.5)};
            blips = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
            if (blips) {
                SDL_ResumeAudioStreamDevice(blips);
            }
        }
        if (blips) {
            const std::vector<int16_t> sound = SoloMenu::Sound(blip, port.machine->board.Samples(), port.machine->board.SamplesSize());
            SDL_ClearAudioStream(blips);
            SDL_SetAudioStreamGain(blips, port.menu.muted || audioLog ? 0.0f : (10 - FeatureValue("solo_volume")) * (10 - FeatureValue("solo_menu_sounds")) / 100.0f);
            SDL_PutAudioStreamData(blips, sound.data(), static_cast<int>(sound.size() * sizeof(int16_t)));
        }
    };
    // The main menu's own sounds (solo_ui.h): several at once, each on a stream of its own
    std::array<SDL_AudioStream *, 8> menuNoises{};
    SDL_AudioStream *menuTune = nullptr; // (solo: the main menu's music)
    size_t menuNoise = 0;
    uint64_t filmTicks = 0; // (filming: the menus' passes)
    auto playNoiseOf = [&](ui::Noise noise) {
        if (!noise.frames) {
            return;
        }
        SDL_AudioStream *&stream = menuNoises[menuNoise++ % menuNoises.size()];
        if (!stream) {
            const SDL_AudioSpec spec = {SDL_AUDIO_S16, 2, 48000};
            stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
            if (stream) {
                SDL_ResumeAudioStreamDevice(stream);
            }
        }
        if (stream) {
            SDL_ClearAudioStream(stream);
            SDL_SetAudioStreamGain(stream, port.menu.muted || audioLog ? 0.0f : (10 - FeatureValue("solo_volume")) * (10 - FeatureValue("solo_menu_sounds")) / 100.0f);
            SDL_PutAudioStreamData(stream, noise.samples, static_cast<int>(noise.frames * 2 * sizeof(int16_t)));
            SDL_FlushAudioStream(stream);
        }
    };
    auto playNoise = [&](ui::Heard sound) {
        static const bool told = getenv("SOLO_FILM") || getenv("SOLO_BEAT"); // (filming: which, and when; SOLO_BEAT: at which beat of the music)
        if (told) {
            static const char *const kNames[] = {"Move", "Change", "Choose", "Back", "Start", "Turn", "Cog", "Dot", "Slide", "Chain", "Enter", "Land"};
            fprintf(stderr, "sound %s %llu %.2f\n", kNames[static_cast<size_t>(sound.sound)], static_cast<unsigned long long>(filmTicks), g_solo.beat * 4);
        }
        playNoiseOf(audio ? ui::SoundOf(sound) : ui::Noise{});
    };
    while (running && !port.quit && (port.opt.frames == 0 || port.frame < port.opt.frames)) {
        SDL_Event ev;
        if (soloTitle && port.frame >= 2 && !port.menu.IsOpen()) {
            soloTitle = false;
            toggleMenu();
            port.menu.solo.Open(SoloMenu::Page::Main);
        }
        idleMouse.Frame(port.menu.IsOpen() || port.leaving || crtPicture.IsOpen() || buttonSetup.IsOpen());
        // (solo: another window is in front: WHEN YOU SWITCH AWAY)
        away = g_solo.arcade && window && !(SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS);
        if (static bool was = false; away != was) {
            was = away;
            if (away && FeatureValue("solo_away") == 2 && !port.menu.IsOpen() && !port.net && g_solo.matchState && g_solo.matchState() == 2) {
                toggleMenu();
            }
        }
        if (cps3recomp::TakeMenuAsk() && !port.menu.IsOpen() && !port.net) {
            toggleMenu(); // (the game's sources asked for it: a mode over)
        }
        // (the checks, CPS3RECOMP_MENU_SCRIPT=FRAME:KEYS[;FRAME:KEYS...]: from that frame on, the in-game menu worked as a
        // player works it, a key a pass of this loop: m opens or closes it, u d l r up, down, left, right, q e the tab before and after, a confirms, b
        // goes back, cXxY. clicks the mouse at that point of the window, wXxY. turns its wheel down there, and fXxY.,
        // s presses Start, gXxY., hXxY. put a finger down on the touch screen there, move it there and lift it there (the window's
        // pixels; with the menu closed too): games/sfiii3/checkwide.sh, widescreen switched in the menu)
        if (static const char *script = getenv("CPS3RECOMP_MENU_SCRIPT"); script && !port.net) {
            static std::string left = script;
            static size_t at = std::string::npos;
            const uint64_t from = strtoull(left.c_str(), nullptr, 10);
            const size_t colon = left.find(':'), end = std::min(left.find(';'), left.size());
            if (!left.empty() && colon != std::string::npos && port.frame >= from) {
                if (at == std::string::npos) {
                    at = colon + 1;
                }
                if (at < end) {
                    static const std::string kKeys = "udlrabqe"; // (q, e: the tab before and after)
                    const char key = left[at++];
                    if (key == 'f' || key == 'g' || key == 'h') {
                        const size_t stop = std::min(left.find('.', at), end);
                        float x = 0, y = 0;
                        sscanf(left.substr(at, stop - at).c_str(), "%fx%f", &x, &y);
                        at = std::min(stop + 1, end);
                        touch.Scripted(key == 'f' ? SDL_EVENT_FINGER_DOWN : key == 'g' ? SDL_EVENT_FINGER_MOTION : SDL_EVENT_FINGER_UP, x, y);
                    } else if (key == 'c' || key == 'w') {
                        // (cXxY. : the mouse clicked at that point of the window; wXxY. : its wheel turned down there, both
                        // as SDL's events, through the mouse's own way into the menu below)
                        const size_t stop = std::min(left.find('.', at), end);
                        int x = 0, y = 0;
                        sscanf(left.substr(at, stop - at).c_str(), "%dx%d", &x, &y);
                        at = std::min(stop + 1, end);
                        SDL_Event made = {};
                        made.motion.type = SDL_EVENT_MOUSE_MOTION;
                        made.motion.windowID = SDL_GetWindowID(window);
                        made.motion.x = static_cast<float>(x), made.motion.y = static_cast<float>(y);
                        SDL_PushEvent(&made);
                        made = {};
                        if (key == 'c') {
                            made.button.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
                            made.button.windowID = SDL_GetWindowID(window);
                            made.button.button = SDL_BUTTON_LEFT;
                            made.button.down = true;
                            made.button.clicks = 1;
                            made.button.x = static_cast<float>(x), made.button.y = static_cast<float>(y);
                        } else {
                            made.wheel.type = SDL_EVENT_MOUSE_WHEEL;
                            made.wheel.windowID = SDL_GetWindowID(window);
                            made.wheel.y = -1;
                            made.wheel.mouse_x = static_cast<float>(x), made.wheel.mouse_y = static_cast<float>(y);
                        }
                        SDL_PushEvent(&made);
                    } else if (key == 'p' || key == 'k' || key == 'n' || key == 'o') {
                        scriptedButton = key == 'p' ? kPunch1 : key == 'k' ? kKick1 : key == 'o' ? kCoin : kDown; // (solo: player 1's light punch, light kick, coin (Back) or down, for a pass)
                    } else if ((key == 'y' && at < end) || key == 't' || key == 'R') { // (t: Tab, R: Return)
                        // (solo: yK, the keyboard's key K pressed and let go, for the button setup)
                        const std::string name = key == 't' ? "Tab" : key == 'R' ? "Return" : std::string(1, left[at++]);
                        for (const bool down : {true, false}) {
                            SDL_Event made{};
                            made.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
                            made.key.windowID = SDL_GetWindowID(window);
                            made.key.scancode = SDL_GetScancodeFromName(name.c_str());
                            made.key.down = down;
                            SDL_PushEvent(&made);
                        }
                    } else if (key == 's') {
                        scriptedStart = true; // (solo: player 1's Start, for a pass)
                    } else if (key == 'm') {
                        toggleMenu();
                    } else if (port.menu.IsOpen() && kKeys.find(key) != std::string::npos) {
                        port.MenuAct(port.menu.Press(1u << kKeys.find(key)));
                        menuDirty = true;
                    }
                }
                if (at >= end) {
                    left = end < left.size() ? left.substr(end + 1) : "";
                    at = std::string::npos;
                }
            }
        }
        if (port.typing && (!port.net || port.connecting)) {
            chatOpen(false); // (the match over, or waited for again)
        }
        while (SDL_PollEvent(&ev)) {
            idleMouse.Event(ev);
            if (touch.Event(ev)) {
                continue;
            }
            if (crtPicture.IsOpen() && crtEvent(ev)) {
                continue;
            }
            if (buttonSetup.IsOpen() && buttonSetupEvent(ev)) {
                continue;
            }
            if (g_solo.arcade && soloButtonEvent(ev)) {
                continue;
            }
            if (port.typing && ev.type == SDL_EVENT_TEXT_INPUT) {
                if (openedByT && SDL_GetTicks() - openedByT < 250 && (!strcmp(ev.text.text, "t") || !strcmp(ev.text.text, "T"))) {
                    openedByT = 0;
                    continue;
                }
                openedByT = 0;
                for (const char *c = ev.text.text; *c; c++) {
                    if (*c >= 32 && *c < 127 && port.typed.size() < Netplay::kChatMost) {
                        port.typed += *c;
                    }
                }
                continue;
            }
            if (port.typing && ev.type == SDL_EVENT_KEY_DOWN) {
                if (ev.key.scancode == SDL_SCANCODE_RETURN || ev.key.scancode == SDL_SCANCODE_KP_ENTER) {
                    port.Say();
                    chatOpen(false);
                } else if (ev.key.scancode == SDL_SCANCODE_ESCAPE || ev.key.scancode == SDL_SCANCODE_AC_BACK) {
                    chatOpen(false);
                } else if (ev.key.scancode == SDL_SCANCODE_BACKSPACE && !port.typed.empty()) {
                    port.typed.pop_back();
                }
                continue; // (every other key the line's, as text)
            }
            if ((ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) || ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                port.LagPressed(ev.common.timestamp); // (the input lag readout: Port::Lag)
            }
            // Hotkeys (recomp-common/hotkey.h): while the menu asks for one (H or Y on an option's row), the key or button
            // pressed is the answer, any but those that play the game; in the game (not online: the match decides its
            // options), a hotkey steps its option and says what it is now
            if (port.menu.HotkeyListen(ev, [&](recomp::Hotkey hotkey) -> std::string {
                    if (hotkey.key != SDL_SCANCODE_UNKNOWN && KeyBound(hotkey.key)) {
                        return "That key plays the game.";
                    }
                    if (hotkey.button != SDL_GAMEPAD_BUTTON_INVALID && ButtonBound(hotkey.button)) {
                        return "That button plays the game.";
                    }
                    return "";
                })) {
                menuDirty = true;
                continue;
            }
            if (!port.net && !port.menu.IsOpen()) {
                if (std::string said = port.menu.HotkeyPress(ev); !said.empty()) {
                    for (char &c : said) { // (in capitals, as the rest said at the bottom)
                        c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
                    }
                    port.Said(said.c_str());
                    continue;
                }
            }
            switch (ev.type) {
            case SDL_EVENT_QUIT:
                port.KeepPicture(); // (the launcher's tile of the game: its last picture)
                running = false;
                break;
            case SDL_EVENT_KEY_DOWN:
                if (!port.menu.IsOpen() && !ev.key.repeat &&
                    (ev.key.scancode == SDL_SCANCODE_Q || ev.key.scancode == SDL_SCANCODE_E || ev.key.scancode == SDL_SCANCODE_W) &&
                    KeyZoomHeld(SDL_GetKeyboardState(nullptr))) {
                    if (ev.key.scancode == SDL_SCANCODE_W) {
                        port.zoom.Both();
                    } else {
                        port.zoom.Press(ev.key.scancode == SDL_SCANCODE_E ? 1 : 0);
                    }
                } else if (g_solo.arcade && ev.key.scancode == SDL_SCANCODE_TAB && !KeyBound(SDL_SCANCODE_TAB)) {
                    if (!ev.key.repeat && !buttonSetup.IsOpen()) {
                        toggleMoves();
                    }
                } else if (recomp::sdl::MenuKey(ev.key.scancode, !KeyBound(SDL_SCANCODE_TAB))) {
                    // (Esc, F1, a phone's Back, Tab unless the game has it)
                    toggleMenu();
                } else if (ev.key.scancode == SDL_SCANCODE_RETURN && !ev.key.repeat && !(ev.key.mod & SDL_KMOD_ALT) && !KeyBound(ev.key.scancode) && port.StartPauses()) {
                    toggleMenu(); // (solo: as Start on a controller)
                } else if (KeyBound(ev.key.scancode)) {
                    // (a key the player has given to the game does only that)
                } else if (!port.menu.IsOpen() && port.PracticeOn() && (ev.key.scancode == SDL_SCANCODE_BACKSPACE || ev.key.scancode == SDL_SCANCODE_RIGHTBRACKET)) {
                    if (!ev.key.repeat) { // (solo: SAVE A SPOT, in practice)
                        ev.key.scancode == SDL_SCANCODE_BACKSPACE ? port.Key('k', kKeyRestart) : port.Key(']');
                    }
                } else if (g_solo.arcade && ev.key.scancode != SDL_SCANCODE_F11 && ev.key.scancode != SDL_SCANCODE_RETURN && ev.key.scancode != SDL_SCANCODE_F12) {
                    // (solo: no key does anything the menus do not show: a save state, the speed, a reset or the board's test came on by accident)
                } else if (port.net && ev.key.scancode == SDL_SCANCODE_T && !ev.key.repeat) {
                    chatOpen(true);
                    openedByT = port.typing ? SDL_GetTicks() : 0;
                } else if (multi && !port.menu.IsOpen() && ev.key.scancode == SDL_SCANCODE_N && !ev.key.repeat) {
                    port.Key('n');
                } else if (ev.key.scancode == SDL_SCANCODE_F5 || ev.key.scancode == SDL_SCANCODE_F9) {
                    // F5 keeps the game in the slot, F9 goes back to it; F6 / F7: the slot before, the next
                    stateKey(ev.key.scancode == SDL_SCANCODE_F5 ? recomp::kStateSave : recomp::kStateLoad);
                } else if (ev.key.scancode == SDL_SCANCODE_F6 || ev.key.scancode == SDL_SCANCODE_F7) {
                    if (port.net) {
                        port.menu.SetSlot(port.menu.Slot() + (ev.key.scancode == SDL_SCANCODE_F7 ? 1 : -1)); // (as before: the slot, quietly)
                    } else {
                        stateKey(ev.key.scancode == SDL_SCANCODE_F7 ? recomp::kStateSlotNext : recomp::kStateSlotPrev);
                    }
                } else if (!port.menu.IsOpen() && ev.key.scancode == SDL_SCANCODE_P && !ev.key.repeat) {
                    port.Key('p'); // stops the game, and starts it again
                } else if (!port.menu.IsOpen() && ev.key.scancode == SDL_SCANCODE_O) {
                    port.Key('o'); // on by one frame (held: frame after frame)
                } else if (ev.key.scancode == SDL_SCANCODE_MINUS || ev.key.scancode == SDL_SCANCODE_EQUALS) {
                    port.Key(ev.key.scancode == SDL_SCANCODE_MINUS ? '-' : '='); // slower, faster
                } else if (!port.menu.IsOpen() && ev.key.scancode == SDL_SCANCODE_BACKSPACE && !ev.key.repeat) {
                    port.Key('k', kKeyRestart);
                } else if (!port.menu.IsOpen() && ev.key.scancode == SDL_SCANCODE_BACKSLASH && !ev.key.repeat) {
                    port.Key('k', kKeyExtra);
                } else if (!port.menu.IsOpen() && ev.key.scancode == SDL_SCANCODE_RIGHTBRACKET && !ev.key.repeat) {
                    port.Key(']'); // (the practice point set: port.h, Practice)
                } else if (ev.key.scancode == SDL_SCANCODE_F12 && !ev.key.repeat && (ev.key.mod & SDL_KMOD_SHIFT) && !(ev.key.mod & SDL_KMOD_ALT)) {
                    port.SaveScene(); // (the scene export: scene.h)
                } else if (ev.key.scancode == SDL_SCANCODE_F12 && !ev.key.repeat && (ev.key.mod & SDL_KMOD_CTRL)) {
                    port.SceneClip();
                } else if (ev.key.scancode == SDL_SCANCODE_F12 && !ev.key.repeat && (ev.key.mod & SDL_KMOD_ALT) && (ev.key.mod & SDL_KMOD_SHIFT)) {
                    port.SaveReplay(); // (the instant replay: the last seconds played)
                } else if (ev.key.scancode == SDL_SCANCODE_F12 && !ev.key.repeat && (ev.key.mod & SDL_KMOD_ALT)) {
                    port.RecordVideo(); // (the video recording: video_record.h)
                } else if (ev.key.scancode == SDL_SCANCODE_F12 && !ev.key.repeat) {
                    port.Screenshot();
                } else if (!port.menu.IsOpen() && ev.key.scancode == SDL_SCANCODE_F3 && !ev.key.repeat) {
                    port.Key('r'); // Reset game (online: for both players, as F3 in Fightcade)
                } else if (ev.key.scancode == SDL_SCANCODE_F8 && !ev.key.repeat && native::g_scene.own) {
                    native::g_scene.off = !native::g_scene.off; // solo, the 3D stage's test: the game's own stage, and back
                } else if (ev.key.scancode == SDL_SCANCODE_F2) {
                    port.test = !port.test; // the operator's test switch
                } else if (ev.key.scancode == SDL_SCANCODE_F11 ||
                           (ev.key.scancode == SDL_SCANCODE_RETURN && (ev.key.mod & SDL_KMOD_ALT))) {
#ifdef __ANDROID__
                    SDL_SetWindowFullscreen(window, !IsFullScreen(window));
#else
                    GoFullScreen(window, !IsFullScreen(window));
#endif
                }
                break;
            case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
                if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_START && port.StartPauses()) {
                    toggleMenu(); // (solo: Start does nothing in a fight: there it is the pause button)
                } else if (!port.menu.IsOpen() && Shoulder(ev.gbutton.button) && ZoomHeld(SDL_GetGamepadFromID(ev.gbutton.which))) {
                    port.zoom.Press(ev.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER ? 1 : 0);
                    stickWaiting = false;
                } else if (!port.menu.IsOpen() && ev.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_STICK &&
                           !ButtonBound(SDL_GAMEPAD_BUTTON_RIGHT_STICK) && ZoomHeld(SDL_GetGamepadFromID(ev.gbutton.which))) {
                    port.zoom.Both(); // (not the right stick's own pause)
                    stickWaiting = false;
                } else if (ButtonBound(static_cast<SDL_GamepadButton>(ev.gbutton.button))) {
                    // (a button the player has given to the game does only that)
                } else if (g_solo.arcade && !(ev.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER && port.PracticeOn() && !port.menu.IsOpen()) && (Shoulder(ev.gbutton.button) || ev.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_STICK)) {
                    // (solo: as the keys above)
                } else if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_STICK && Zoom::Possible() && !port.menu.IsOpen()) {
                    stickWaiting = true;
                } else if (recomp::sdl::MenuButton(static_cast<SDL_GamepadButton>(ev.gbutton.button))) {
                    toggleMenu(); // (Guide, or the left stick's click: as the launcher's Menu button has them)
                } else if (port.menu.IsOpen()) {
                    break;
                } else if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_STICK) {
                    if (port.net) {
                        chatOpen(!port.typing);
                    } else {
                        port.Key('p');
                    }
                } else if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) {
                    // (the left trigger held: Backslash's kKeyExtra, the practice point's replay; with the practice point
                    // on, tapped: back to it (or the game's Start over), held: the point set; port.h, Practice)
                    SDL_Gamepad *gp = SDL_GetGamepadFromID(ev.gbutton.which);
                    const bool chord = !multi && gp && SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > kDead;
                    if (chord) {
                        triggerChorded = true;
                        port.Key('k', kKeyExtra);
                    } else if (!multi && port.PracticeOn()) {
                        shoulderDownAt = std::max<uint64_t>(1, SDL_GetTicks());
                    } else {
                        port.Key(multi ? 'n' : 'k', kKeyRestart);
                    }
                }
                break;
            case SDL_EVENT_GAMEPAD_BUTTON_UP:
                if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER && shoulderDownAt) {
                    shoulderDownAt = 0;
                    if (!port.menu.IsOpen()) {
                        port.Key('k', kKeyRestart);
                    }
                }
                if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_STICK && stickWaiting) {
                    stickWaiting = false;
                    if (!port.menu.IsOpen() && recomp::sdl::MenuButton(SDL_GAMEPAD_BUTTON_LEFT_STICK)) {
                        toggleMenu();
                    }
                }
                break;
            case SDL_EVENT_MOUSE_MOTION:
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_WHEEL: {
                // (the mouse in the menu: over a row chooses it, a click confirms, the right button goes back, the wheel
                // goes up and down; a touch made into a mouse event is the touch controls', touch.cpp)
                recomp::Menu::Chosen chosen;
                if (port.menu.IsOpen() && !port.menu.solo.IsOpen() && !port.net && recomp::sdl::MouseEvent(ev, window, menuPlace, port.menu.Shared(), chosen)) {
                    port.MenuAct(port.menu.Take(chosen));
                    menuDirty = true;
                    if (!port.menu.IsOpen()) {
                        heldAtClose = previousPad;
                    }
                }
                break;
            }
            case SDL_EVENT_JOYSTICK_ADDED:
            case SDL_EVENT_GAMEPAD_ADDED: {
                // (a joystick SDL has no mapping for is given a generic one: a gamepad from now on, and maybe told of twice)
                const SDL_JoystickID id = ev.type == SDL_EVENT_GAMEPAD_ADDED ? ev.gdevice.which : ev.jdevice.which;
                if ((ev.type == SDL_EVENT_JOYSTICK_ADDED && !recomp::MapUnknownJoystick(id) && !SDL_IsGamepad(id)) || SDL_GetGamepadFromID(id)) {
                    break;
                }
                if (SDL_Gamepad *gp = SDL_OpenGamepad(id)) {
                    gamepads.push_back(gp);
                    padsGivenFor = -1;
                }
                break;
            }
            case SDL_EVENT_GAMEPAD_REMOVED:
                for (auto it = gamepads.begin(); it != gamepads.end(); ++it) {
                    if (SDL_GetGamepadID(*it) == ev.gdevice.which) {
                        SDL_CloseGamepad(*it);
                        gamepads.erase(it);
                        // (given out again before any player's gamepad is read: this one is no longer open)
                        std::fill(std::begin(playerPads), std::end(playerPads), nullptr);
                        padsGivenFor = -1;
                        break;
                    }
                }
                break;
            default: break;
            }
        }

        takeMenuTaps(); // (the menu's taps, taken with the fingers: menuFinger)
        // (the Touch controls and Touch movement features: main.cpp; not on a Mac, where neither is: on, floating)
        touch.Allow(FeatureValue("touch_controls") != 1);
        touch.Floating(FeatureValue("touch_movement") == 0);
        if (touch.TakeMenuPress()) {
            toggleMenu();
        }
        port.PumpHost(); // (a match hosted from the menu, listened for, the menu open or not)
        touch.Chat(port.net != nullptr); // (online, from the start or a match hosted from the menu)
        if (touch.TakeZoomPress()) {
            if (port.net) {
                chatOpen(!port.typing);
            } else {
                port.zoom.Both();
            }
        }
        if (Zoom::Possible()) {
            const int asked = FeatureValue("zoom");
            if (asked != zoomRow) {
                port.zoom.Choose(asked);
            }
            zoomRow = port.zoom.Choice();
            if (asked != zoomRow) {
                SetFeatureForNow("zoom", zoomRow);
                menuDirty = true;
            }
        }
        if (port.opt.moviePlay.empty() && !port.opt.autoPlay) {
            // (the checks, SOLO_PAD=MS:BUTTON,...: a gamepad of its own, that button down for 100 ms so long after the start: a b x y u d l r s)
            if (static const char *const script = getenv("SOLO_PAD"); script) {
                static SDL_Joystick *joystick = nullptr;
                static const SDL_JoystickID id = [] {
                    SDL_VirtualJoystickDesc desc;
                    SDL_INIT_INTERFACE(&desc);
                    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD, desc.vendor_id = getenv("SOLO_BOX") ? 0x045E : 0, desc.product_id = getenv("SOLO_BOX") ? 0x028E : 1, desc.naxes = SDL_GAMEPAD_AXIS_COUNT, desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
                    if (getenv("SOLO_PAD_SECOND")) { // (... another before it, never touched)
                        SDL_AttachVirtualJoystick(&desc);
                    }
                    return SDL_AttachVirtualJoystick(&desc);
                }();
                joystick = joystick ? joystick : SDL_OpenJoystick(id);
                static constexpr std::pair<char, int> kNames[] = {{'a', SDL_GAMEPAD_BUTTON_SOUTH}, {'b', SDL_GAMEPAD_BUTTON_EAST}, {'x', SDL_GAMEPAD_BUTTON_WEST}, {'y', SDL_GAMEPAD_BUTTON_NORTH}, {'u', SDL_GAMEPAD_BUTTON_DPAD_UP},
                                                                  {'d', SDL_GAMEPAD_BUTTON_DPAD_DOWN}, {'l', SDL_GAMEPAD_BUTTON_DPAD_LEFT}, {'r', SDL_GAMEPAD_BUTTON_DPAD_RIGHT}, {'s', SDL_GAMEPAD_BUTTON_START}, {'k', SDL_GAMEPAD_BUTTON_LEFT_SHOULDER}, {'t', -1}}; // (t: the left trigger)
                for (const auto &[name, button] : kNames) {
                    bool down = false;
                    for (const char *at = script; at && *at; at = strchr(at, ',') ? strchr(at, ',') + 1 : nullptr) {
                        char *end = nullptr;
                        const uint64_t when = strtoull(at, &end, 10), now = SDL_GetTicks();
                        down |= *end == ':' && end[1] == name && now >= when && now < when + 100;
                    }
                    button < 0 ? SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, down ? 32767 : -32768) : SDL_SetJoystickVirtualButton(joystick, button, down);
                }
            }
            // The keyboard is every player's (each has the keys chosen for it); each gamepad is the player's the
            // launcher's Controllers page gave it, or, left at Automatic, the next player without one in the order
            // they came; one set to Not used plays nobody
            uint16_t pads[Machine::kMaxPlayers] = {};
            int keyCount = 0;
            readAt = NowNs();
            const bool *keys = SDL_GetKeyboardState(&keyCount);
            if (keysAfterChat) {
                keysAfterChat = std::any_of(keys, keys + keyCount, [](bool down) { return down; });
            }
            if (!(SDL_GetModState() & SDL_KMOD_ALT) && !port.typing && !keysAfterChat) {
                for (int player = 0; player < Players(); player++) {
                    pads[player] |= ReadKeyboard(keys, player);
                }
                port.service = !g_solo.arcade && keys[SDL_SCANCODE_9] && !KeyBound(SDL_SCANCODE_9);
            }
            bool hurry = multi && keys[SDL_SCANCODE_F] && !KeyBound(SDL_SCANCODE_F);
            // (rewind: R held, or a gamepad's left trigger below; port.h, Rewind)
            const bool rewindOn = port.RewindOn() && !multi;
            bool rewinding = rewindOn && !(SDL_GetModState() & SDL_KMOD_ALT) && !port.typing && !keysAfterChat && keys[SDL_SCANCODE_R] &&
                             !KeyBound(SDL_SCANCODE_R);
            if (shoulderDownAt && SDL_GetTicks() - shoulderDownAt >= kPointHold) {
                shoulderDownAt = 0;
                if (!port.menu.IsOpen()) {
                    port.Key(']');
                }
            }
            // (the camera moved by the arrows with Left Shift held, and by each gamepad's d-pad or stick with its click held)
            if (!port.menu.IsOpen()) {
                int across = 0, down = 0;
                if (KeyZoomHeld(keys) && !(SDL_GetModState() & SDL_KMOD_ALT)) {
                    across += keys[SDL_SCANCODE_RIGHT] - keys[SDL_SCANCODE_LEFT];
                    down += keys[SDL_SCANCODE_DOWN] - keys[SDL_SCANCODE_UP];
                }
                for (SDL_Gamepad *gp : gamepads) {
                    if (ZoomHeld(gp)) {
                        const int x = SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_LEFTX), y = SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_LEFTY);
                        const int right = SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || x > kDead;
                        const int left = SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_DPAD_LEFT) || x < -kDead;
                        const int lower = SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_DPAD_DOWN) || y > kDead;
                        const int higher = SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_DPAD_UP) || y < -kDead;
                        across += right - left;
                        down += lower - higher;
                        // (the click was the camera's, not the menu's, once it has been moved with it)
                        if (right || left || lower || higher) {
                            stickWaiting = false;
                        }
                    }
                }
                port.zoom.Pan(std::clamp(across, -1, 1), std::clamp(down, -1, 1));
            }
            const uint16_t touched = touch.Read(port.menu.IsOpen());
            if (touchLog && touched) {
                printf("touch %llu: %04x\n", static_cast<unsigned long long>(port.frame), touched);
            }
            pads[0] |= touched;
            pads[0] |= (scriptedStart ? kStart : 0) | scriptedButton;
            scriptedButton = 0;
            scriptedStart = false;
            bool trigger = false;
            const bool stepOnTrigger = !PadInputBound(g_bindings, Table(), {-1, SDL_GAMEPAD_AXIS_LEFT_TRIGGER});
            if (padsGivenFor != Players()) {
                recomp::AssignPads(padChoices, gamepads.data(), static_cast<int>(gamepads.size()), Players(), playerPads);
                padsGivenFor = Players();
            }
            // solo: one plays, so every gamepad is the player's. (Given out in the order they came, one after another was player 2's: it worked in the
            // menus, which hear both, and did nothing in a fight, where a second pad, a wheel or a pad's own second device had come first)
            const bool everyPad = g_solo.arcade != nullptr;
            const int padCount = everyPad ? static_cast<int>(gamepads.size()) : std::min({Players(), static_cast<int>(recomp::kBindMaxPlayers), static_cast<int>(Machine::kMaxPlayers)});
            for (int from = 0; from < padCount; from++) {
                const int i = everyPad ? 0 : from;
                SDL_Gamepad *const gp = everyPad ? gamepads[static_cast<size_t>(from)] : playerPads[i];
                if (!gp) continue;
                uint16_t read = ReadGamepad(gp, i);
                // solo: outside the fights a gamepad's A chooses and its B goes back, as everywhere (A is a light kick in a fight, and a kick goes back:
                // it did the opposite). What a press means is settled as it goes down, so that one held into a fight does nothing there
                // Not an arcade stick or a box of buttons (the user's Haute42): there any punch chooses and any kick goes back, as they lie. Windows
                // knows them only as an Xbox 360 pad; told by the stick and the triggers, which on them are never anywhere but at rest or at the end
                static std::map<SDL_JoystickID, bool> thumbs;
                bool &analog = thumbs[SDL_GetGamepadID(gp)];
                analog = analog || SDL_GetGamepadVendor(gp) != 0x045E || SDL_GetGamepadProduct(gp) != 0x028E;
                for (int axis = 0; axis < SDL_GAMEPAD_AXIS_COUNT && !analog; axis++) {
                    const int v = std::abs(static_cast<int>(SDL_GetGamepadAxis(gp, static_cast<SDL_GamepadAxis>(axis))));
                    analog = v > 300 && v < 32000;
                }
                if (g_solo.arcade && !buttonSetup.IsOpen() && analog) {
                    struct Pressed {
                        bool was[2] = {}, ours[2] = {};
                    };
                    static std::map<SDL_JoystickID, Pressed> pressed;
                    auto &[was, ours] = pressed[SDL_GetGamepadID(gp)];
                    const bool outside = port.menu.IsOpen() || (g_solo.playing && g_solo.playing() && g_solo.matchState && (g_solo.matchState() == 0 || g_solo.matchState() == 9));
                    for (int b = 0; b < 2; b++) {
                        const SDL_GamepadButton button = b ? SDL_GAMEPAD_BUTTON_EAST : SDL_GAMEPAD_BUTTON_SOUTH;
                        const bool down = SDL_GetGamepadButton(gp, button);
                        ours[b] = down && (was[b] ? ours[b] : outside);
                        was[b] = down;
                        if (ours[b]) {
                            for (int action = 0; action < Table().table.count; action++) {
                                read &= static_cast<uint16_t>(~(g_bindings.pad[i][action].button == button ? Table().bits[action] : 0));
                            }
                            read |= b ? kKick1 : kPunch1;
                        }
                    }
                }
                pads[i] |= read;
                const bool left = stepOnTrigger && SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > kDead;
                trigger = trigger || left;
                hurry = hurry || (multi && left);
                // (while the game runs, the left trigger is its player's Tag: kTag, or with rewind on, rewind; in a Multi
                // game run, fast forward)
                if (left && !port.paused && rewindOn) {
                    rewinding = rewinding || !triggerChorded;
                } else if (left && !port.paused && !multi) {
                    pads[i] |= kTag;
                }
            }
            if (!trigger) {
                triggerChorded = false;
            }
            port.rewindHeld = rewinding && !port.menu.IsOpen();
            // The left trigger goes on by one frame (held: frame after frame, after a moment), once the game
            // has been stopped: it does not stop it, so a touch of it while playing does nothing
            port.hurry = hurry && !port.menu.IsOpen();
            triggerHeld = trigger && port.paused ? triggerHeld + 1 : 0;
            if (!port.menu.IsOpen() && (triggerHeld == 1 || (triggerHeld > 24 && triggerHeld % 4 == 0))) {
                port.Key('o');
            }
            // (opposite directions held together, as the SOCD cleaner says: port/socd.h)
            const auto socd = static_cast<Socd>(std::clamp(FeatureValue("socd"), 0, 3));
            for (int player = 0; player < Machine::kMaxPlayers; player++) {
                pads[player] = socdCleaners[player].Clean(socd, pads[player]);
            }
            uint16_t all = 0;
            for (const uint16_t one : pads) {
                all |= one;
            }
            uint16_t pressed = all & ~previousPad;
            previousPad = all;
            // Start and Select held together open and close the menu, whatever they are bound to (the second
            // of them to go down is not also a press in the menu; neither reaches the game until let go)
            // (the players' gamepads: one that plays nobody does not open it)
            // Quit to launcher, a key or button of the Controllers page's: quits as the menu's Quit game does
            if (quitPress.Step(!port.typing && !buttonSetup.IsOpen() &&
                               recomp::QuitHeld(g_bindings, Table().table, keys, keyCount, playerPads))) {
                port.KeepPicture(); // (the launcher's tile of the game: its last picture)
                port.quit = true;
            }
            // Save state, Load state, the slot before and after, the Controllers page's (nothing until chosen)
            if (const unsigned statePress = statePresses.Step(g_bindings, Table().table, keys, keyCount, playerPads);
                statePress && !port.typing && !buttonSetup.IsOpen()) {
                stateKey(statePress);
            }
            // (solo: a button is being given to an attack, or the one given is still down: a press of nothing else)
            soloGiven = soloGiven && all;
            const bool giving = port.menu.solo.Asking() >= 0 || soloGiven;
            const bool startPressed = g_solo.arcade ? soloStart.Step(all & kStart ? recomp::kMenuConfirm : 0, SDL_GetTicks()) != 0 : (pressed & kStart) != 0;
            // (a kick is back at character select, as in the menus)
            const uint16_t backWith = kCoin | (g_solo.choosing && !port.menu.IsOpen() && g_solo.choosing() ? kKick1 | kKick2 | kKick3 : 0);
            // (Space and Enter are Start too, but in a menu they choose, once: MenuHeld)
            const bool chooseKey = keys[SDL_SCANCODE_SPACE] || keys[SDL_SCANCODE_RETURN] || keys[SDL_SCANCODE_KP_ENTER];
            bool startUsed = false;
            const bool backPressed = g_solo.arcade && soloBack.Step(all & backWith ? recomp::kMenuConfirm : 0, SDL_GetTicks()) != 0;
            if (buttonSetup.IsOpen() || giving) {
                pressed = 0;
                heldAtClose = previousPad; // (what it was set up with is not the game's until let go)
            } else if (g_solo.arcade ? menuChord.Step(gamepads.data(), static_cast<int>(gamepads.size())) : menuChord.Step(playerPads, std::min(Players(), recomp::kBindMaxPlayers))) {
                if (!startPausedAt || SDL_GetTicks() - startPausedAt > 500) { // (solo: Start alone has just done it)
                    toggleMenu();
                }
                pressed = 0;
                heldAtClose = previousPad;
            } else if (startPressed && !(chooseKey && port.menu.solo.IsOpen()) && !port.net && !port.typing && (port.menu.IsOpen() || (g_startPauses && g_startPauses()))) {
                // solo: in a match Start pauses, as on a console, and goes back to it
                startPausedAt = SDL_GetTicks();
                startUsed = true;
                if (port.menu.solo.IsOpen()) {
                    port.menu.solo.Start();
                    menuDirty = true;
                } else {
                    toggleMenu();
                }
                pressed = 0;
                heldAtClose = previousPad;
            }
            // (fighters chosen again in the middle of an arcade run: Back is the pause menu, which asks before the run is over)
            const bool chooses = backPressed && !port.menu.IsOpen() && g_solo.choosing && g_solo.choosing();
            if (backPressed && !giving && !buttonSetup.IsOpen() && !menuChord.held && !port.menu.IsOpen() && !port.typing && port.SoloBack()) {
                chooseBack = true;
                pressed = 0;
                heldAtClose = previousPad;
            } else if (chooses && !giving && !buttonSetup.IsOpen() && !menuChord.held) {
                toggleMenu();
                chooseBack = true;
                pressed = 0;
                heldAtClose = previousPad;
            } else if (backPressed && !giving && !buttonSetup.IsOpen() && !menuChord.held && (port.menu.solo.IsOpen() || (g_startPauses && g_startPauses()))) {
                toggleMoves();
                pressed = 0;
                heldAtClose = previousPad;
            }
            const bool both = menuChord.held;
            // The menu's buttons are the same whatever the game's are set to: the arrows, the d-pad and the
            // left stick (recomp-common/menu_sdl.h, MenuHeld), and the game's own directions; Space, Enter and A
            // choose; Backspace and B go back
            unsigned menuNow = recomp::sdl::MenuHeld(keys, gamepads.data(), static_cast<int>(gamepads.size()));
            unsigned moved = 0; // (solo: an arrow key or a way of the d-pad that the player gave to something else is that in the menus too)
            if (g_solo.arcade) {
                static constexpr struct {
                    const char *name;
                    SDL_Scancode key;
                    SDL_GamepadButton button;
                    unsigned menu;
                } kWays[] = {{"up", SDL_SCANCODE_UP, SDL_GAMEPAD_BUTTON_DPAD_UP, recomp::kMenuUp}, {"down", SDL_SCANCODE_DOWN, SDL_GAMEPAD_BUTTON_DPAD_DOWN, recomp::kMenuDown},
                             {"left", SDL_SCANCODE_LEFT, SDL_GAMEPAD_BUTTON_DPAD_LEFT, recomp::kMenuLeft}, {"right", SDL_SCANCODE_RIGHT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, recomp::kMenuRight}};
                for (const auto &way : kWays) {
                    const int own = actionOf(way.name);
                    bool keyMoved = false, padMoved = false, padHeld = false;
                    for (int i = 0; i < Table().table.count; i++) {
                        keyMoved |= i != own && g_bindings.key[0][i] == way.key;
                        padMoved |= i != own && g_bindings.pad[0][i].button == way.button;
                    }
                    for (SDL_Gamepad *pad : gamepads) {
                        padHeld |= pad && SDL_GetGamepadButton(pad, way.button);
                    }
                    moved |= (keyMoved && keys && keys[way.key]) || (padMoved && padHeld) ? way.menu : 0;
                }
            }
            menuNow &= ~moved;
            menuNow |= (previousPad & kUp) ? recomp::kMenuUp : 0;
            menuNow |= (previousPad & kDown) ? recomp::kMenuDown : 0;
            menuNow |= (previousPad & kLeft) ? recomp::kMenuLeft : 0;
            menuNow |= (previousPad & kRight) ? recomp::kMenuRight : 0;
            // (followed while the menus are closed too: a punch held when one opens is not a press in it)
            const bool soloInput = g_solo.arcade && !port.leaving && (port.menu.solo.IsOpen() || !port.menu.IsOpen());
            if (soloInput) {
                // solo: chosen with the player's own buttons, as set for the fights (an arcade stick's are not where a gamepad's
                // are): any punch chooses, any kick goes back. Of the gamepads themselves only the directions; the keyboard as it was
                constexpr unsigned kWays = recomp::kMenuUp | recomp::kMenuDown | recomp::kMenuLeft | recomp::kMenuRight;
                menuNow = (menuNow & kWays) | (recomp::sdl::MenuHeld(keys, nullptr, 0) & ~kWays);
            }
            menuNow |= touch.Menu();
            // (solo: each punch and kick a bit of its own, above the menu's: a second one tapped while the first is still down counts)
            constexpr unsigned kPunches = kPunch1 | kPunch2 | kPunch3, kKicks = kKick1 | kKick2 | kKick3, kOwn = 16;
            unsigned menuPressed = soloInput ? soloPresses.Step(menuNow | (previousPad & (kPunches | kKicks)) << kOwn, SDL_GetTicks()) : menuRepeat.Step(menuNow);
            menuPressed |= menuPressed & kPunches << kOwn ? recomp::kMenuConfirm : menuPressed & kKicks << kOwn ? recomp::kMenuBack : 0;
            menuPressed &= (1u << kOwn) - 1;
            if (both || startUsed || buttonSetup.IsOpen() || giving || chooseBack) { // (chooseBack: the press that left character select is not one in the menu it opened)
                menuPressed = 0;
            }
            if (port.menu.IsOpen()) {
                if (menuPressed) {
                    port.MenuAct(port.menu.Press(menuPressed));
                    menuDirty = true;
                } else if (pressed) {
                    port.menu.Note(""); // (a press of something else still takes the note away)
                    menuDirty = true;
                }
                if (!port.menu.IsOpen() || port.net) {
                    heldAtClose = previousPad; // (online, the game goes on: this side's player stands still meanwhile)
                }
            } else if (port.leaving) {
                // (online, "Leave the match?": Confirm leaves it, Back stays; this side's player stands still meanwhile)
                if (menuPressed) {
                    port.LeaveQuestion(menuPressed);
                }
                heldAtClose = previousPad;
            }
            heldAtClose &= previousPad;
            for (int player = 0; player < Machine::kMaxPlayers; player++) {
                port.pad[player] = pads[player] & ~heldAtClose;
            }
        }

        // The window takes the picture's shape again when that changes (widescreen, or the Display page's
        // shape), and its size when the Display page's size does: a window only, not full screen or maximized
        {
            static int shownColumns = columns, shownSize = scale;
            static Shape shownShape = DisplayShape();
            static bool shownBezels = DisplayBezel() != Bezel::Off || FeatureValue("side_art") != 0;
            const int now = TheGame().widestPicture ? std::clamp(TheGame().widestPicture(), +Video::kWidth, +Video::kMaxWidth) : columns;
            const int size = port.opt.scale > 0 ? port.opt.scale : WindowSize();
            const bool bezels = DisplayBezel() != Bezel::Off || FeatureValue("side_art") != 0;
            if (now != shownColumns || DisplayShape() != shownShape || size != shownSize || bezels != shownBezels) {
                if (!IsFullScreen(window) && !(SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED)) {
                    int windowWidth = 0, windowHeight = 0;
                    SDL_GetWindowSize(window, &windowWidth, &windowHeight);
                    if (size != shownSize) {
                        windowHeight = Video::kHeight * size;
                    }
                    const int across = static_cast<int>(std::lround(windowHeight * windowShape(now)));
                    if (g_solo.title) { // solo: it grows and shrinks round its middle, so that a wide one is not off the screen
                        int x = 0, y = 0;
                        SDL_GetWindowPosition(window, &x, &y);
                        SDL_SetWindowAspectRatio(window, 0, 0);
                        SDL_SetWindowSize(window, across, windowHeight);
                        SDL_SetWindowPosition(window, x - (across - windowWidth) / 2, y);
                    } else {
                        SDL_SetWindowSize(window, across, windowHeight);
                    }
                }
                if (g_solo.title && now != shownColumns && port.menu.IsOpen() && !port.net) { // solo: seen at once, the game standing still
                    port.DrawAgain();
                    menuBase.clear();
                    menuDirty = true;
                }
                shownColumns = now;
                shownShape = DisplayShape();
                shownSize = size;
                shownBezels = bezels;
            }
            // (solo: a window keeps the picture's shape when its edge is pulled, so there is black beside the picture only in full screen
            // or a window as large as the screen)
            if (g_solo.title && !offscreen) {
                static SDL_Window *held = nullptr;
                static float heldShape = 0;
                const bool free = IsFullScreen(window) || (SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED) || DisplayShape() == Shape::Fill || getenv("CPS3RECOMP_WINDOW_SIZE");
                const float shape = free ? 0 : windowShape(now);
                if (window != held || shape != heldShape) {
                    if (int w = 0, h = 0, x = 0, y = 0; shape > 0 && SDL_GetWindowSize(window, &w, &h) && std::abs(w - std::lround(h * shape)) > 2) {
                        // (back from a full screen in which the shape was changed: as high as it was, round its middle)
                        const int across = static_cast<int>(std::lround(h * shape));
                        SDL_GetWindowPosition(window, &x, &y);
                        SDL_SetWindowSize(window, across, h);
                        SDL_SetWindowPosition(window, x - (across - w) / 2, y);
                    }
                    SDL_SetWindowAspectRatio(window, shape, shape);
                    held = window;
                    heldShape = shape;
                }
            }
        }
        followShader();
        if (port.shaderRowsStale && port.menu.IsOpen()) {
            port.menu.Reconfigure(); // (another shader chosen in the open menu: its Shader settings rows, now it has done with the choice)
        }
        if (!port.shaderProblem.empty()) {
            // (a preset that couldn't be drawn: that it wasn't at the bottom for a while, and why in the menu, now if it is
            // open, else when it next opens; and in the log)
            port.menu.Note(port.shaderProblem);
            port.shotSaid = recomp::i18n::Tr("SHADER NOT LOADED: THE MENU SAYS WHY");
            port.shotTicks = 600;
            port.shaderProblem.clear();
        }
#ifndef __ANDROID__
        // The Arcade monitor page's screen or full screen mode, or the Display page's Full screen as, changed (the menu can
        // put them back to off): the window to that screen, full screen in that mode (ArcadeScreen::Follow's work, with
        // the borderless window too)
        if (window) {
            static recomp::sdl::ArcadeChoices shown = ArcadeChosen();
            static bool shownBorderless = BorderlessFullScreen();
            const recomp::sdl::ArcadeChoices now = ArcadeChosen();
            if (now.screen != shown.screen || now.mode != shown.mode || now.switchres != shown.switchres || now.monitor != shown.monitor ||
                BorderlessFullScreen() != shownBorderless) {
                const bool full = IsFullScreen(window);
                GoFullScreen(window, false);
                if (now.screen != shown.screen) {
                    recomp::sdl::CentreOnScreen(window, now.screen);
                }
                Arcade().SetFullscreen(window, now, false); // (the mode kept for full screen; a mode Switchres made taken back)
                GoFullScreen(window, full);
                SDL_SyncWindow(window);
                shown = now;
                shownBorderless = BorderlessFullScreen();
            }
        }
#endif
        // (synced to the screen, in full screen at an arcade mode (the one the window was given, or the desktop in the mode
        // Switchres made), Keep the board's pace off and not online: VSync on, and each frame paced by the screen's
        // refreshes (ArcadeScreen::Shown) instead of the frame timer below)
        const bool arcadeScreen = Arcade().OnArcade(window);
        const bool syncScreen = Arcade().Paced(window, ArcadeChosen(), port.net != nullptr);
        presenter.SetVsync(WaitsForScreen() || syncScreen); // (the Display page's VSync, as changed in the menu)
        port.gpuPresent = presenter.CanShowNative(); // (the frames made for the GPU from here: Machine::gpuPicture)
        if (port.quit) {
            break;
        }
        // The picture in the window as the Display page says (present.h)
        int width = 0, height = 0;
        presenter.Size(width, height);
        presenter.SetScaling(DisplayScaling());
        {
            // solo: (Advanced, PICTURE and COLOUR)
            static constexpr int kLines[] = {0, 64, 30, 130}; // (off, on: as Fightcade has them, light, strong)
            presenter.SetScanlines(g_solo.arcade ? kLines[std::clamp(FeatureValue("solo_lines"), 0, 3)] : 0);
            float look[12];
            presenter.SetLook(g_solo.arcade && SoloLook(look) ? look : nullptr);
        }
        // (full screen in an arcade resolution: the picture fills the screen's mode, whose shape the monitor gives it; a
        // super resolution's columns stretched over its many, its lines one for one; one of 240 lines, the board's 224 in
        // its middle: ArcadeLines)
        SDL_FRect where = FitPicture(width, height, port.MenuAcross(), Video::kHeight, arcadeScreen ? Shape::Fill : DisplayShape(), DisplayScaling());
        if (arcadeScreen) {
            where = recomp::sdl::ArcadeLines(where, height, Video::kHeight);
        }
        // (the Display page's bezels under the picture: made again when they, the window's size or the picture's place
        // change; none on the arcade monitor, which the picture fills)
        {
            static Bezel madeBezel = Bezel::Off;
            static int madeWidth = 0, madeHeight = 0;
            static SDL_FRect madeWhere = {};
            const Bezel bezel = arcadeScreen || FeatureValue("side_art") == 3 ? Bezel::Off : DisplayBezel();
            // (and Side art's pictures over it, beside the picture: side_art.h; made, chosen and loaded here)
            const bool art = !arcadeScreen && (FeatureValue("side_art") == 1 || FeatureValue("side_art") == 2);
            // (Blurred game: the game's own picture, blurred, in place of the bezels and the pictures: backdrop.h)
            const bool blurred = !arcadeScreen && FeatureValue("side_art") == 3;
            presenter.SetBlurredBackdrop(blurred, FeatureValue("side_art_blur")); // (and how much: Side art blur)
            static bool madeArt = false;
            if (art) {
                port.SideArtFrame();
            } else if (madeArt || port.sideArtTried) {
                port.sideArt.Clear();
                port.sideArtTried = false; // (on again later: looked for again, the player's own pictures too)
            }
            if (bezel != madeBezel || width != madeWidth || height != madeHeight || where.x != madeWhere.x || where.y != madeWhere.y ||
                where.w != madeWhere.w || where.h != madeWhere.h || art != madeArt || (art && port.sideArt.Changed())) {
                std::vector<uint32_t> bezelPixels;
                int bezelWidth = 0, bezelHeight = 0;
                bool made = MakeBezel(bezel, width, height, where, port.BezelFolder(), bezelPixels, bezelWidth, bezelHeight);
                if (art && port.sideArt.Any() && width > 0 && height > 0) {
                    if (!made) {
                        // (black under it, at the size a bezel would have: no larger than a 1080-line screen's)
                        const float by = std::min({1.0f, 1080.0f / height, 4096.0f / width});
                        bezelWidth = std::max(1, static_cast<int>(std::lround(width * by)));
                        bezelHeight = std::max(1, static_cast<int>(std::lround(height * by)));
                        bezelPixels.assign(static_cast<size_t>(bezelWidth) * bezelHeight, 0xFF000000u);
                    }
                    const float by = static_cast<float>(bezelWidth) / width;
                    const int left = static_cast<int>(std::floor(where.x * by)), right = static_cast<int>(std::ceil((where.x + where.w) * by));
                    made = port.sideArt.Paint(bezelPixels, bezelWidth, bezelHeight, left, right) || made;
                }
                if (made) {
                    presenter.SetBackdrop(bezelPixels.data(), bezelWidth, bezelHeight);
                } else {
                    presenter.SetBackdrop(nullptr, 0, 0);
                }
                madeArt = art;
                madeBezel = bezel;
                madeWidth = width;
                madeHeight = height;
                madeWhere = where;
            }
        }
        // (the menu compact where the Arcade monitor page asks for it, or on the arcade monitor itself; drawn again when
        // that changes)
        if (const bool compact = CompactMenuChosen() || arcadeScreen; compact != port.menu.Compact()) {
            port.menu.SetCompact(compact);
            menuBase.clear();
            menuDirty = true;
        }
        // (the picture shown smaller than the menu's usual 672 lines (a small window, an arcade monitor): the menu drawn
        // on the screen's own pixels there, so that its letters are not shrunk; on an arcade monitor, on the board's
        // pixels, which a super resolution stretches as it does the game's; drawn again when that changes)
        {
            const int wantHeight = static_cast<int>(std::lround(where.h));
            int wantWidth = static_cast<int>(std::lround(where.w));
            if (arcadeScreen && wantHeight == Video::kHeight) {
                wantWidth = std::min(wantWidth, port.ShownWidth());
            }
            bool own = wantHeight >= Video::kHeight && wantHeight < 3 * Video::kHeight && wantWidth < NativeGpu::kOverlayWidth - 1;
            int wantHeight2 = wantHeight;
            if (port.menu.solo.IsOpen()) { // solo: its menus are drawn on the game's own pixels
                own = true;
                wantWidth = port.MenuAcross();
                wantHeight2 = Video::kHeight;
            }
            if ((own ? wantWidth : 0) != menuWantWidth || (own ? wantHeight2 : 0) != menuWantHeight) {
                menuWantWidth = own ? wantWidth : 0;
                menuWantHeight = own ? wantHeight2 : 0;
                menuBase.clear(); // (made again at the new size where the CPU's picture is the menu's)
                menuDirty = true;
            }
        }
        touch.Layout(width, height, where);
        int touchWidth = 0, touchHeight = 0;
        if (touch.TakePicture(touchPicture, touchWidth, touchHeight)) {
            touchKeptWidth = touchWidth;
            touchKeptHeight = touchHeight;
            modelPanelKey.clear(); // (drawn with them)
            if (!onlineMenuShown) {
                presenter.SetOverlay(touchPicture.empty() ? nullptr : touchPicture.data(), touchWidth, touchHeight);
            }
        }
        // (online, the game goes on under the menu. In the CRT look the menu is drawn on the game's own picture, at the
        // board's size (Port::Overlays); in the window look over it, at the screen's size, on the overlay: drawn over
        // black and over white, the two telling each pixel's alpha, a few times a second for what it shows that changes)
        // The model viewer's panel, at the screen's size too (drawn again when what it shows changes), with the touch
        // controls where it is not
        const bool modelPanel = !port.menu.IsOpen() && !FastForward() && !port.PanelOnPicture() && cps3recomp::model::ShownPanel().Any();
        if (port.net && port.menu.OnlineOpen() && !port.menu.Compact()) {
            const float scale = std::min(1.0f, 1080.0f / static_cast<float>(std::max(1, height)));
            const int ow = std::max(1, static_cast<int>(width * scale)), oh = std::max(1, static_cast<int>(height * scale));
            const Uint64 now = SDL_GetTicksNS();
            if (ow != onlineMenuWidth || oh != onlineMenuHeight || now >= onlineMenuNext || !onlineMenuShown) {
                onlineMenuWidth = ow;
                onlineMenuHeight = oh;
                onlineMenuNext = now + 50'000'000;
                const size_t count = static_cast<size_t>(ow) * oh;
                onlineMenuPicture.assign(count, 0xFF000000u);
                onlineMenuWhite.assign(count, 0xFFFFFFFFu);
                for (std::vector<uint32_t> *under : {&onlineMenuPicture, &onlineMenuWhite}) {
                    if (!port.onlinePanel(under->data(), ow, oh)) {
                        port.menu.Draw(under->data(), ow, oh);
                    }
                }
                for (size_t i = 0; i < count; i++) {
                    const uint32_t black = onlineMenuPicture[i], white = onlineMenuWhite[i];
                    const unsigned through = ((white >> 8) & 0xFF) - ((black >> 8) & 0xFF); // (how much of what is under shows)
                    onlineMenuPicture[i] = (static_cast<uint32_t>(255 - std::min(255u, through)) << 24) | (black & 0x00FFFFFFu);
                }
                presenter.SetOverlay(onlineMenuPicture.data(), ow, oh);
                onlineMenuShown = true;
            }
            modelPanelKey.clear();
            menuPlace = {0, 0, static_cast<float>(width), static_cast<float>(height), ow, oh}; // (Set up buttons' mouse)
        } else if (modelPanel) {
            const float scale = std::min(1.0f, 1080.0f / static_cast<float>(std::max(1, height)));
            const int ow = std::max(1, static_cast<int>(width * scale)), oh = std::max(1, static_cast<int>(height * scale));
            const std::string key = cps3recomp::model::ShownPanel().Key() + "|" + std::to_string(ow) + "x" + std::to_string(oh) + "|" +
                                    std::to_string(where.x) + "," + std::to_string(where.y) + "," + std::to_string(where.w);
            if (key != modelPanelKey) {
                modelPanelKey = key;
                port.ModelPanelOverlay(onlineMenuPicture, ow, oh, {where.x * scale, where.y * scale, where.w * scale, where.h * scale});
                for (int y = 0; y < oh && !touchPicture.empty(); y++) {
                    const uint32_t *from = &touchPicture[static_cast<size_t>(y * touchKeptHeight / oh) * touchKeptWidth];
                    uint32_t *to = &onlineMenuPicture[static_cast<size_t>(y) * ow];
                    for (int x = 0; x < ow; x++) {
                        to[x] = to[x] >> 24 ? to[x] : from[x * touchKeptWidth / ow];
                    }
                }
                presenter.SetOverlay(onlineMenuPicture.data(), ow, oh);
            }
            onlineMenuShown = true;
        } else {
            if (onlineMenuShown) {
                onlineMenuShown = false;
                modelPanelKey.clear();
                presenter.SetOverlay(touchPicture.empty() ? nullptr : touchPicture.data(), touchKeptWidth, touchKeptHeight);
            }
            if (port.net && port.menu.OnlineOpen()) {
                menuPlace = {where.x, where.y, where.w, where.h, port.ShownWidth(), +Video::kHeight}; // (on the game's picture)
            }
        }

        // Set up buttons asked for in the menu: over it, the menu open beneath (the game stands still; online it goes on)
        if (port.buttonSetupAsked) {
            port.buttonSetupAsked = false;
            if (!port.net && !port.menu.IsOpen()) {
                port.menu.Open(true);
                menuBase.clear();
            }
            if (!port.net || port.menu.OnlineOpen()) {
                // (online: for those playing on this machine, whose controls are its first players')
                const int players = port.net ? 1 : Players();
                buttonSetup.Start(ButtonSetupSteps(), players, playerOf, [&](int player, bool gamepad, int action) {
                    return gamepad ? recomp::sdl::PanelInput{g_bindings.pad[player][action].button, g_bindings.pad[player][action].axis, SDL_SCANCODE_UNKNOWN}
                                   : recomp::sdl::PanelInput{-1, -1, g_bindings.key[player][action]};
                });
            }
        }
        if (buttonSetup.IsOpen() && !(port.net ? port.menu.OnlineOpen() : port.menu.IsOpen())) {
            buttonSetup = recomp::sdl::ButtonSetup(); // (the menu gone from under it: a match begun, say)
        }
        // The CRT picture asked for in the menu: the menu closed, the grid in place of the game (which doesn't run)
        if (port.crtPictureAsked) {
            port.crtPictureAsked = false;
            if (port.menu.IsOpen()) {
                port.menu.Close();
            }
            crtPicture.Start(Arcade().Geometry());
        }
        if (crtPicture.IsOpen()) {
            recomp::sdl::CrtGeometry due;
            if (crtPicture.Due(SDL_GetTicksNS(), due)) {
                Arcade().SetGeometry(due);
            }
            crtGrid.assign(static_cast<size_t>(Video::kWidth) * Video::kHeight, 0);
            crtPicture.Draw(crtGrid.data(), Video::kWidth, Video::kHeight);
            presenter.Show(crtGrid.data(), Video::kWidth, Video::kHeight, where, nullptr, false);
            SDL_Delay(8);
            nextFrame = SDL_GetTicksNS();
            Arcade().Menu();
            continue;
        }
        if (chooseBack) {
            chooseBack = false;
            playNoise({ui::Sound::Back});
        }
        for (; g_solo.said; g_solo.said &= g_solo.said - 1) { // (character select's: the main menu's own)
            playNoise({static_cast<ui::Sound>(std::countr_zero(g_solo.said))});
        }
        for (const cps3recomp::SoloBeep &beep : std::exchange(g_solo.beeps, {})) { // (World Tour's talks)
            const std::vector<int16_t> made = audio ? ui::Made(beep) : std::vector<int16_t>{};
            playNoiseOf({made.data(), made.size() / 2});
        }
        // (filming, SOLO_PAUSE_AT=FRAME,...: the pause menu opened by itself, once for each, for tools/stage3d/menus.py)
        if (static const char *pauseAt = getenv("SOLO_PAUSE_AT"); pauseAt && !port.menu.IsOpen() && port.frame >= strtoull(pauseAt, nullptr, 10)) {
            pauseAt = strchr(pauseAt, ',') ? strchr(pauseAt, ',') + 1 : nullptr;
            toggleMenu();
        }
        // (... SOLO_BACK_AT=FRAME: Back at character select, for tools/stage3d/select.py)
        if (static const char *backAt = getenv("SOLO_BACK_AT"); backAt && port.frame >= strtoull(backAt, nullptr, 10)) {
            backAt = nullptr;
            chooseBack = port.SoloBack();
        }
        // solo: the main menu's music, a loop beside the portraits (assets/solo/ui/music.py), from its beginning each time one comes there from a fight; it goes on
        // through character select and dies away in 0.4 s as the fight begins (the user). The menu's pulse follows what is heard of it
        if (audio && g_solo.arcade && !getenv("SOLO_FILM")) {
            struct Tune {
                std::vector<int16_t> samples, opening; // (opening: its first bar, as the program begins)
                uint32_t frames = 0, beats = 0;
                SDL_AudioStream *stream = nullptr;
                uint64_t given = 0, last = 0;
                double level = 0;
            };
            static Tune tune = [] {
                Tune t;
                std::ifstream in(port::TextPath(g_solo.portraits).parent_path() / "solo_music.bin", std::ios::binary);
                char mark[4] = {};
                if (in.read(mark, 4) && !memcmp(mark, "SMUS", 4) && in.read(reinterpret_cast<char *>(&t.frames), 4) && in.read(reinterpret_cast<char *>(&t.beats), 4) && t.frames > 4800 && t.frames < 48000 * 600 && t.beats) {
                    t.samples.resize(static_cast<size_t>(t.frames) * 2);
                    if (!in.read(reinterpret_cast<char *>(t.samples.data()), static_cast<std::streamsize>(t.samples.size() * 2))) {
                        t.samples.clear();
                    }
                }
                // (its first two and a half beats are the next bar's, whose drums run on there without a hole, the rest its own: loop 1, measured by half beats.) (Only the beat at first, the rest as through a wall, and it opens up until all of it is there with the name's band: the user liked that; never quieter on the way:
                // a near-silence before the band was "it went quiet and it stopped then abruptly started again")
                const size_t bar = t.samples.empty() ? 0 : t.frames * size_t{4} / t.beats;
                // (from 800 Hz with a fifth of the music as it is, 5 dB up at first: from 220 Hz it could barely be heard, 7 to 14 dB weaker on small speakers [measured]; the user, 2026-12-29)
                double low[2][4] = {};
                for (size_t i = 0; i < std::min<size_t>(bar, t.frames); i++) {
                    const double x = static_cast<double>(i) / static_cast<double>(bar), k = 1 - std::exp(-2 * 3.14159265 * 800 * std::pow(13.75, x * x) / 48000), whole = std::clamp((x - .9) * 10, .2, 1.0), louder = std::pow(10, (1 - x) / 4), other = std::clamp((.625 - x) * 180, 0.0, 1.0);
                    for (size_t side = 0; side < 2; side++) {
                        const double dry = t.samples[i * 2 + side] * (1 - other) + (other > 0 ? t.samples[(i + bar) % t.frames * 2 + side] : 0) * other;
                        double v = dry;
                        for (double &one : low[side]) {
                            v = one += (v - one) * k;
                        }
                        t.opening.push_back(static_cast<int16_t>(std::clamp(std::lround((v + (dry - v) * whole) * louder), -32768l, 32767l)));
                    }
                }
                return t;
            }();
            const uint64_t now = SDL_GetTicks();
            static uint64_t begun = 0; // (a run was begun from the menu: up to so long until character select is there)
            const bool onMenu = port.menu.solo.OnTitle();
            if (onMenu) {
                begun = now + 4000;
            }
            const bool select = !onMenu && !(g_solo.tourOn && g_solo.tourOn()) && g_solo.playing && g_solo.playing() && g_solo.selectSilent && g_solo.selectSilent();
            if (select || (!onMenu && g_solo.tourOn && g_solo.tourOn())) { // (World Tour goes to the stage at once)
                begun = 0;
            }
            const bool wanted = !tune.samples.empty() && (onMenu || select || now < begun);
            if (wanted && !tune.stream) {
                const SDL_AudioSpec spec = {SDL_AUDIO_S16, 2, 48000};
                tune.stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
                if (tune.stream) {
                    SDL_ResumeAudioStreamDevice(tune.stream);
                }
                menuTune = tune.stream;
            }
            if (tune.stream && (wanted || tune.level > 0)) {
                if (wanted && tune.level < 1) { // (begun again, also out of its dying away)
                    SDL_ClearAudioStream(tune.stream);
                    tune.given = 0;
                }
                tune.level = wanted ? 1 : std::max(0.0, tune.level - static_cast<double>(now - tune.last) / 400);
                SDL_SetAudioStreamGain(tune.stream, port.menu.muted || audioLog || (away && FeatureValue("solo_away")) ? 0.0f : static_cast<float>((10 - FeatureValue("solo_volume")) / 10.0 * (10 - cps3recomp::MusicDown()) / 10.0 * tune.level * tune.level));
                while (tune.level > 0 && SDL_GetAudioStreamQueued(tune.stream) < 48000 * 4) { // (a second: a run being begun holds the window up for 0.34 s at a time [measured])
                    const bool opens = tune.given < tune.opening.size() / 2;
                    const uint32_t at = static_cast<uint32_t>(tune.given % tune.frames), many = std::min<uint32_t>(2400, (opens ? static_cast<uint32_t>(tune.opening.size() / 2) : tune.frames) - at);
                    if (!SDL_PutAudioStreamData(tune.stream, (opens ? tune.opening : tune.samples).data() + static_cast<size_t>(at) * 2, static_cast<int>(many * 4))) {
                        break;
                    }
                    tune.given += many;
                    if (!opens) { // (only once)
                        tune.opening.clear();
                    }
                }
                if (tune.level <= 0) {
                    SDL_ClearAudioStream(tune.stream);
                }
            }
            tune.last = now;
            // (heard: what was given less what still waits, and the device's own block)
            g_solo.beat = wanted && tune.stream ? std::max(0.0, static_cast<double>(tune.given) - SDL_GetAudioStreamQueued(tune.stream) / 4.0 - audioFrames) / tune.frames * tune.beats / 4 : -1;
            port.menu.solo.Beat(g_solo.beat);
            if (static const bool told = getenv("SOLO_BEAT") != nullptr; told && wanted) { // (the checks: the pulse against the clock)
                fprintf(stderr, "beat %llu %.4f %s\n", static_cast<unsigned long long>(now), g_solo.beat, onMenu ? "menu" : select ? "select" : "between");
            }
        }
        if (port.menu.solo.IsOpen()) { // solo: its menus' time goes on (the fades, the title's blink), and what they ask for is done
            port.menu.solo.fullScreen = IsFullScreen(window);
            // (filming, SOLO_FILM=TICK:u|d|l|r|a|b,...: the menus by a clock of 60 pictures a second, however long each takes, pressed at those ticks)
            static const char *const film = getenv("SOLO_FILM");
            static uint64_t filmed = 0;
            if (film) {
                filmed++;
                filmTicks = filmed;
                for (const char *at = film; at && *at; at = strchr(at, ',') ? strchr(at, ',') + 1 : nullptr) {
                    if (const char *const colon = strchr(at, ':'); colon && strtoull(at, nullptr, 10) == filmed) {
                        const char key = colon[1];
                        port.menu.solo.Press(key == 'u'   ? recomp::kMenuUp
                                             : key == 'd' ? recomp::kMenuDown
                                             : key == 'l' ? recomp::kMenuLeft
                                             : key == 'r' ? recomp::kMenuRight
                                             : key == 'a' ? recomp::kMenuConfirm
                                                          : recomp::kMenuBack);
                    }
                }
                menuDirty = true;
            }
            port.SoloAhead(port.menu.solo.TakeAhead());
            const SoloMenu::Do what = port.menu.solo.Step();
            menuDirty = port.menu.solo.Dirty() || menuDirty;
            const SoloMenu::Blip blip = port.menu.solo.TakeBlip();
            if (what == SoloMenu::Do::FullScreen) {
                GoFullScreen(window, !IsFullScreen(window));
                if (!port.opt.settingsPath.empty() && !getenv("CPS3RECOMP_WINDOW_SHOT")) { // (kept: the launcher starts it so the next time)
                    recomp::Ini settings(port.opt.settingsPath);
                    settings.load();
                    settings.set("solo", "fullscreen", IsFullScreen(window) ? "1" : "0");
                    settings.save();
                }
            } else if (what != SoloMenu::Do::None) {
                if (audio && port.menu.solo.OnTitle()) {
                    SDL_ClearAudioStream(audio);
                }
                port.SoloAct(what);
                heldAtClose = previousPad;
            }
            playBlip(blip);
            for (const ui::Heard sound : port.menu.solo.TakeSounds()) {
                playNoise(sound);
            }
            // The pause menu's: the game's, going on, its highs taken off (solo_sound.h)
            const bool title = port.menu.solo.OnTitle(), paused = !title && port.menu.solo.IsOpen() && g_solo.pauseMusic && !port.SoloBegun();
            if (title) {
                g_solo.between = true; // (from here to character select nothing goes black)
                pauseFilter.Reset();
            }
            static const bool measuring = getenv("SOLO_SOUNDS"); // (the checks: the game's own songs to a file, solo_flow.cpp; it ends the program itself)
            while (measuring && title && g_solo.menuMusic) {
                g_solo.menuMusic(*port.machine, menuMusic);
            }
            if (title && !onTitle && audio) { // (come from play: that rings out)
                menuMusic.clear();
                seam.Cut(menuMusic);
                SDL_PutAudioStreamData(audio, menuMusic.data(), static_cast<int>(menuMusic.size() * sizeof(int16_t)));
            }
            onTitle = title;
            if (audio && paused) {
                const auto waiting = [&] { return SDL_GetAudioStreamQueued(audio) / (4.0 * Machine::kSampleRate); };
                SDL_SetAudioStreamGain(audio, port.menu.muted || audioLog ? 0.0f : (10 - FeatureValue("solo_volume")) / 10.0f);
                SDL_SetAudioStreamFrequencyRatio(audio, 1.0f);
                for (int n = 0; n < 8 && waiting() < 0.06; n++) {
                    menuMusic.clear();
                    g_solo.pauseMusic(*port.machine, menuMusic);
                    pauseFilter.Run(menuMusic.data(), menuMusic.size() / 2, true, Machine::kSampleRate);
                    seam.Run(menuMusic.data(), menuMusic.size() / 2, false, Machine::kSampleRate);
                    SDL_PutAudioStreamData(audio, menuMusic.data(), static_cast<int>(menuMusic.size() * sizeof(int16_t)));
                }
                drainSink();
            }
        }
        if (port.menu.IsOpen() && !port.net) {
            port.RewindCountdownDrop(); // (the menu opened: the countdown after rewind is dropped)
            // (online, the game goes on, the menu drawn on its picture: Port::Shown)
            // (filming, SOLO_FILM_AT=TICK,...: only those ticks' pictures kept, and the program over after the last)
            static const std::vector<uint64_t> filmAt = [] {
                std::vector<uint64_t> all;
                for (const char *at = getenv("SOLO_FILM_AT"); at && *at; at = strchr(at, ',') ? strchr(at, ',') + 1 : nullptr) {
                    all.push_back(strtoull(at, nullptr, 10));
                }
                return all;
            }();
            static uint64_t filmTick = 0;
            filmTick++;
            const bool filmWanted = filmAt.empty() || std::find(filmAt.begin(), filmAt.end(), filmTick) != filmAt.end();
            if (!filmAt.empty() && filmTick > filmAt.back()) {
                port.quit = true;
            }
            // The game's picture as it was, with the menu over it: on the GPU (the menu, and what Shown puts over the
            // picture, an overlay of the menu's picture's size over the frame's picture made as large: NativeGpu::Overlay),
            // or the CPU's picture (not through a shader: the menu is drawn three times the board's size, and is not the
            // game's picture)
            const native::Frame *gpuFrame = port.machine->GpuFrame();
            if (gpuFrame && presenter.CanShowNative()) {
                if (buttonSetup.IsOpen()) {
                    // (drawn each frame: what is held lights up, the button asked for blinks)
                    port.MenuOverlay(menuPicture, menuWidth, menuHeight, menuWantWidth, menuWantHeight,
                                     [&](uint32_t *pixels, int w, int h) { drawButtonSetup(pixels, w, h); });
                    menuVersion++;
                    menuDirty = true; // (the menu again once it closes)
                } else if (menuDirty) {
                    menuDirty = false;
                    port.MenuOverlay(menuPicture, menuWidth, menuHeight, menuWantWidth, menuWantHeight);
                    menuVersion++;
                }
                const NativeGpu::Overlay over = {menuPicture.data(), static_cast<int>(menuWidth), static_cast<int>(menuHeight), false, menuVersion, port.MenuAcross()};
                presenter.ShowNative(*gpuFrame, port.machine->GpuVideo(), port.machine->GpuText(), where, &over);
                menuPlace = {where.x, where.y, where.w, where.h, static_cast<int>(menuWidth), static_cast<int>(menuHeight)};
            } else {
                if (menuBase.empty()) {
                    port.MenuPicture(menuBase, menuWidth, menuHeight, menuWantWidth, menuWantHeight); // (the GPU's frame gone meanwhile, or the size changed)
                    menuDirty = true;
                }
                if (buttonSetup.IsOpen()) {
                    menuPicture = menuBase;
                    drawButtonSetup(menuPicture.data(), static_cast<int>(menuWidth), static_cast<int>(menuHeight));
                    menuVersion++;
                    menuDirty = true;
                } else if (menuDirty) {
                    menuDirty = false;
                    menuPicture = menuBase;
                    port.menu.Draw(menuPicture.data(), static_cast<int>(menuWidth), static_cast<int>(menuHeight));
                    menuVersion++;
                }
                presenter.Show(menuPicture.data(), static_cast<int>(menuWidth), static_cast<int>(menuHeight), where, nullptr, false);
                // (the menu's picture over the window's pixels where the game's is: present.h, the window has no high pixel
                // density, so its pixels are the mouse's points)
                menuPlace = {where.x, where.y, where.w, where.h, static_cast<int>(menuWidth), static_cast<int>(menuHeight)};
            }
            // (the checks, CPS3RECOMP_WINDOW_SHOT: the menu as the window shows it, to PREFIXmenu<frame>.png)
            if (static const char *menuShot = getenv("CPS3RECOMP_WINDOW_SHOT"); menuShot && menuVersion != menuShotVersion && filmWanted) {
                std::vector<uint32_t> pixels;
                int w = 0, h = 0;
                presenter.keepShown = true;
                // (a window drawn through a shader: what it showed last, kept by the shader)
                if (presenter.Shaded() ? presenter.Shader()->ReadBack(pixels, w, h) : presenter.ReadShown(pixels, w, h)) {
                    const std::string spec = menuShot;
                    char path[600];
                    snprintf(path, sizeof(path), "%smenu%06llu.png", spec.substr(0, spec.rfind(':')).c_str(), static_cast<unsigned long long>(port.frame));
                    if (g_solo.arcade) { // solo: every drawing of the menus, in order (the game stands still under them)
                        static int count = 0;
                        snprintf(path, sizeof(path), "%smenu%04d.png", spec.substr(0, spec.rfind(':')).c_str(), count++);
                    }
                    WritePng(path, pixels.data(), static_cast<uint32_t>(w), static_cast<uint32_t>(h));
                    menuShotVersion = menuVersion;
                }
            }
            SDL_Delay(8);
            nextFrame = SDL_GetTicksNS();
            Arcade().Menu(); // (the menu's time is not the game's: the rates measured, and the frame delay's last frame, start again)
            continue;
        }

        // (the game's time to the screen's: under 1 slowed, over 1 faster than the board)
        const auto rate = port.menu.GameRate();
        const double slowed = g_solo.arcade && !port.net && !port.menu.IsOpen() ? SoloSpeed() : 1.0; // (solo: GAME SPEED)
        const double pace = (port.paused ? 1.0 : static_cast<double>(rate.frames) / rate.ticks) * slowed;
        const uint64_t workFrom = NowNs();
        if (static const bool told = getenv("SOLO_TIMES") != nullptr; told) { // (the checks: how long each frame took, the one before's drawing with it)
            static uint64_t last = 0;
            fprintf(stderr, "time %llu %.2f\n", static_cast<unsigned long long>(port.frame), last ? static_cast<double>(workFrom - last) / 1e6 : 0.0);
            last = workFrom;
        }
        const bool redone = again;
        again = false;
        const bool ran = redone ? port.EarlyAgain() : port.Tick();
        if (ran) {
            port.SoloAfterFrame(); // solo
        }
        if (port.rewindResumed) {
            // (the countdown after rewind over: as after the menu, the frame clock and the rates start again, so the game
            // does not race to catch up)
            port.rewindResumed = false;
            nextFrame = SDL_GetTicksNS();
            Arcade().Menu();
        }
        if (redone && ran) {
            controlsRead = EarlyAmendedAll(controlsBefore, controlsRead, controlsHeld());
        } else if (ran) {
            controlsBefore = controlsRead;
            controlsRead = 0;
            for (int p = 0; p < Machine::kMaxPlayers; p++) {
                controlsRead |= static_cast<uint64_t>(port.pad[p]) << (16 * p);
            }
        }
        if (redone && (!ran || settles)) {
            port.EarlySettle();
        }
        const uint64_t workNs = NowNs() - workFrom;
        if (static const bool told = getenv("SOLO_TIMES") != nullptr; told) {
            fprintf(stderr, "work %.2f\n", static_cast<double>(workNs) / 1e6);
        }
        if (ran && !redone) {
            port.AutoAheadFrame(workNs); // (run-ahead's Auto: the frame's work, not the wait for the screen)
        }

        drainSink(); // (the checks' sink: what a device would have taken by now)
        if (audio) {
            const float volume = port.menu.muted || audioLog || (away && FeatureValue("solo_away")) ? 0.0f : (10 - FeatureValue("solo_volume")) / 10.0f; // solo: the Volume row
            if (volume != heardVolume) {
                heardVolume = volume;
                SDL_SetAudioStreamGain(audio, volume);
            }
        }
        std::vector<int16_t> &made = port.machine->audio;
        if (audio && ran && !made.empty()) {
            // The game makes sound at its own pace and the sound device takes it at its own, and the two
            // clocks never quite agree. So the sound is played a touch faster when it is piling up and a
            // touch slower when it is running out (a fraction of a percent, far too little to hear), which
            // keeps a frame or two of it waiting: no gaps, no growing delay.
            // (Slowed, the sound is played slower by as much; faster, faster.)
            double waiting = SDL_GetAudioStreamQueued(audio) / (4.0 * static_cast<int>(Machine::kSampleRate + 0.5)) / pace;
            // (When much more than that is waiting (the game caught up after being held up, say) what waits
            // is thrown away: a click once, rather than sound that stays late for the seconds it would take
            // to play it off.)
            if (waiting > kAudioMost) {
                SDL_ClearAudioStream(audio);
                waiting = 0;
                audioDropped++;
            }
            const double ratio = (1.0 + std::clamp((waiting - kAudioWaiting) * 0.5, -0.02, 0.02)) * pace;
            SDL_SetAudioStreamFrequencyRatio(audio, static_cast<float>(ratio));
            audioLeast = std::min(audioLeast, waiting);
            if (audioLog && port.frame % 60 == 0) {
                fprintf(stderr, "audio: frame %llu, %.0f ms waiting (least %.0f), ratio %.4f, thrown away %d times\n",
                        static_cast<unsigned long long>(port.frame), waiting * 1000, audioLeast * 1000, ratio, audioDropped);
                audioLeast = 1;
            }
            const bool opening = !pauseFilter.Open(); // solo: (just out of the pause menu)
            heard.assign(made.begin(), made.end());
            if (opening) {
                pauseFilter.Run(heard.data(), heard.size() / 2, false, Machine::kSampleRate);
            }
            seam.Run(heard.data(), heard.size() / 2, false, Machine::kSampleRate); // solo
            if (static const bool told = getenv("SOLO_LOUD") != nullptr; told) { // (the checks: how loud the game itself is, each half second)
                static double sum = 0;
                static size_t many = 0;
                for (const int16_t v : heard) {
                    sum += v / 32768.0 * v / 32768.0, many++;
                }
                if (port.frame % 30 == 0) {
                    fprintf(stderr, "loud %llu %.0f\n", static_cast<unsigned long long>(port.frame), 10 * std::log10(sum / static_cast<double>(std::max<size_t>(many, 1)) + 1e-10));
                    sum = 0, many = 0;
                }
            }
            if (g_solo.arcade && FeatureValue("solo_mono")) { // (solo: both sides the same, for one speaker or one ear)
                for (size_t i = 0; i + 1 < heard.size(); i += 2) {
                    heard[i] = heard[i + 1] = static_cast<int16_t>((heard[i] + heard[i + 1]) / 2);
                }
            }
            onTitle = false;
            const std::vector<int16_t> &out = heard;
            SDL_PutAudioStreamData(audio, out.data(), static_cast<int>(out.size() * sizeof(int16_t)));
        }
        // (the video being recorded: the game's sound as heard; the soundtrack's below)
        const bool recording = ran && port.recorder.Recording();
        std::vector<int16_t> recorded;
        if (recording) {
            recorded = made;
        }
        made.clear();
        bool musicFresh = false;
        if (ran && port.soundtrackOn && port.soundtrack.Any()) {
            // (fed as the game's sound is: the game's time's worth each frame, kept a frame or two ahead of the device)
            port.soundtrack.Make(port.machine->soundtrack.state, !FastForward() && !port.hurry, musicMade);
            musicFresh = true;
            if (!musicMade.empty()) {
                const int rate = port.soundtrack.Rate();
                if (!music) {
                    musicSpec.freq = rate;
                    music = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &musicSpec, nullptr, nullptr);
                    if (music) {
                        SDL_ResumeAudioStreamDevice(music);
                    } else {
                        fprintf(stderr, "Audio (soundtrack): %s\n", SDL_GetError());
                    }
                } else if (rate != musicSpec.freq) {
                    musicSpec.freq = rate;
                    SDL_SetAudioStreamFormat(music, &musicSpec, nullptr);
                }
            }
            if (music && !musicMade.empty()) {
                if (musicSilent != (port.menu.muted || audioLog)) {
                    musicSilent = port.menu.muted || audioLog;
                    SDL_SetAudioStreamGain(music, musicSilent ? 0.0f : 1.0f);
                }
                double waiting = SDL_GetAudioStreamQueued(music) / (8.0 * musicSpec.freq) / pace;
                if (waiting > kAudioMost) {
                    SDL_ClearAudioStream(music);
                    waiting = 0;
                }
                const double ratio = (1.0 + std::clamp((waiting - kAudioWaiting) * 0.5, -0.02, 0.02)) * pace;
                SDL_SetAudioStreamFrequencyRatio(music, static_cast<float>(ratio));
                const std::vector<float> &out = musicMade;
                SDL_PutAudioStreamData(music, out.data(), static_cast<int>(out.size() * sizeof(float)));
            }
        }
        if (recording) {
            port.VideoFrame(recorded.data(), recorded.size() / 2, musicFresh ? musicMade.data() : nullptr, musicFresh ? musicMade.size() / 2 : 0,
                            port.soundtrack.Rate());
        }

        Arcade().WorkDone(); // (the frame run: drawing it and showing it are the presenter's, below)
        // The frame drawn by the GPU from the native video interface (Presenter::ShowNative), where the machine made it
        // for the GPU, what Shown puts over it put over it there (an overlay: NativeGpu::Overlay); else the CPU's
        // picture as Shown makes it. Zoomed: the part of the picture the camera looks at, the readout's panels as they
        // are. Either way one command buffer, submitted here
        port.WindowedStep();
        uint64_t handedAt = 0; // (when the picture was made and handed to the presenter, whose waits are not work; 0: no picture of the game)
        // The game run unseen to where something begins: the loading screen in its place (online with the menu open, the
        // picture as before, the menu on it). A replay's jump: the last picture stays up, then loading. (A check's window
        // shot of this frame is of the game)
        const char *shotWanted = getenv("CPS3RECOMP_WINDOW_SHOT");
        const char *shotEvery = shotWanted ? std::strrchr(shotWanted, ':') : nullptr;
        static const char *shotFrom = getenv("SOLO_SHOT_FROM"); // (filming: none before this frame)
        const bool shotNow = shotWanted && (!shotFrom || port.frame >= strtoull(shotFrom, nullptr, 10)) && port.frame % std::max<uint64_t>(1, shotEvery ? strtoull(shotEvery + 1, nullptr, 10) : 60) == 0;
        const int jumping = port.menu.IsOpen() || shotNow ? 0 : port.Jumping();
        if (!FastForward()) {
            g_solo.between = false;
        }
        if (g_solo.between && FastForward() && !port.menu.IsOpen()) {
            const int h = menuWantHeight ? menuWantHeight : 3 * Video::kHeight, w = menuWantWidth ? menuWantWidth : static_cast<int>(std::lround(h * where.w / std::max(1.0f, where.h)));
            static std::vector<uint32_t> picture;
            picture.resize(static_cast<size_t>(w) * h);
            ui::Between(picture.data(), w, h);
            presenter.Show(picture.data(), w, h, where, nullptr, false);
        } else if (jumping == 2 || (FastForward() && !port.menu.IsOpen() && !shotNow)) {
            const int h = menuWantHeight ? menuWantHeight : 3 * Video::kHeight;
            const int w = menuWantWidth ? menuWantWidth : static_cast<int>(std::lround(h * where.w / std::max(1.0f, where.h)));
            static std::vector<uint32_t> loadingPicture;
            loadingPicture.assign(static_cast<size_t>(w) * h, 0xFF000000u);
            if (!g_solo.arcade) // solo: plain black, it is under a second
                DrawLoading(loadingPicture.data(), w, h, port.menu.Compact(), static_cast<int>(SDL_GetTicks() / 66), recomp::i18n::Tr("Loading"));
            presenter.Show(loadingPicture.data(), w, h, where, nullptr, false);
        } else if (jumping != 1) { // (1: nothing presented, the last picture stays)
            const native::Frame *gpuFrame = port.machine->GpuFrame();
            Zoomed zoomed;
            bool shownNative = false;
            if (gpuFrame && presenter.CanShowNative()) {
                const bool isZoomed = port.WindowedOverlay(overlay, zoomed);
                const NativeGpu::Overlay over = {overlay.data(), port.ShownWidth(), Video::kHeight, isZoomed, ++overlayVersion};
                handedAt = NowNs();
                shownNative = presenter.ShowNative(*gpuFrame, port.machine->GpuVideo(), port.machine->GpuText(), where, overlay.empty() ? nullptr : &over,
                                                   isZoomed ? &zoomed : nullptr);
            }
            if (!shownNative) {
                const bool isZoomed = port.WindowedPicture(shown, zoomed);
                handedAt = NowNs();
                presenter.Show(shown.data(), port.ShownWidth(), Video::kHeight, where, isZoomed ? &zoomed : nullptr);
            }
        }
        if (static const bool told = getenv("SOLO_TIMES") != nullptr; told) { // (the checks: from reading the controls to the picture handed over)
            fprintf(stderr, "shown %.2f read %.2f\n", static_cast<double>(NowNs() - workFrom) / 1e6, static_cast<double>(workFrom - readAt) / 1e6);
        }
        port.LagShown(ran, SDL_GetTicksNS());
        const bool atPace = handedAt && ran && !redone && !port.paused && !port.hurry && !FastForward() && !port.opt.unthrottled && port.menu.FullSpeed();
        port.FrameShown(SDL_GetTicksNS(), atPace ? handedAt - workFrom : 0);
        // (the checks, CPS3RECOMP_WINDOW_SHOT=PREFIX:EVERY: every so many frames what the window was shown, read back, to
        // PREFIX<frame>.png: games/sfiii3/checkwide.sh)
        static const char *windowShot = getenv("CPS3RECOMP_WINDOW_SHOT");
        if (windowShot && ran && (!shotFrom || port.frame >= strtoull(shotFrom, nullptr, 10))) {
            const std::string spec = windowShot;
            const size_t colon = spec.rfind(':');
            const uint64_t every = colon == std::string::npos ? 60 : std::max<uint64_t>(1, strtoull(spec.c_str() + colon + 1, nullptr, 10));
            presenter.keepShown = true;
            std::vector<uint32_t> pixels;
            int w = 0, h = 0;
            if (port.frame % every == 0 && presenter.ReadShown(pixels, w, h)) {
                char path[600];
                snprintf(path, sizeof(path), "%s%06llu.png", spec.substr(0, colon).c_str(), static_cast<unsigned long long>(port.frame));
                WritePng(path, pixels.data(), static_cast<uint32_t>(w), static_cast<uint32_t>(h));
            }
        }

        // (the instant replay being made, if it is: a few of its frames in the time this tick has to spare, a little
        // over half of it; unthrottled or fast forward, 4 ms)
        if (port.instant.making) {
            const uint64_t now = SDL_GetTicksNS(), due = nextFrame + static_cast<uint64_t>(kFrameNs);
            const bool paced = !port.opt.unthrottled && !FastForward();
            port.ReplayMake(paced ? (due > now ? (due - now) / 1e6 * 0.6 : 0.0) : 4.0);
        }
        if (syncScreen && !port.opt.unthrottled && !FastForward()) {
            nextFrame = Arcade().Shown(); // (paced by the screen: the picture just shown waited for its refresh; the frame delay)
        } else if (!port.opt.unthrottled && !FastForward()) {
            Arcade().BoardPace(arcadeScreen); // (in an arcade mode, the rate as measured in the log)
            if (!redone) {
                nextFrame += static_cast<uint64_t>(kFrameNs / slowed);
            }
            const uint64_t now = SDL_GetTicksNS();
            if (now > nextFrame && now - nextFrame > 100000000ull) {
                nextFrame = now; // (fell far behind: start counting again)
            } else if (nextFrame > now) {
                if (FeatureOn("early_frame") && !WaitsForScreen() && port.opt.moviePlay.empty() && !port.opt.autoPlay) {
                    const uint64_t earliest = nextFrame - static_cast<uint64_t>(kFrameNs);
                    for (uint64_t at = now; at < nextFrame; at = SDL_GetTicksNS()) {
                        const bool due = at >= earliest;
                        if (due || port.early.pending) {
                            SDL_PumpEvents();
                            const EarlyStep step = EarlyLook(controlsBefore, controlsRead, controlsHeld(), port.early.pending, due, port.EarlyMay());
                            if (step == EarlyStep::Again) {
                                again = true;
                                settles = due;
                                break;
                            }
                            if (due && port.early.pending) {
                                port.EarlySettle();
                            }
                            if (step == EarlyStep::Start) {
                                earlyFrames++;
                                port.early.started = true;
                                break;
                            }
                        }
                        const uint64_t left = nextFrame - at;
                        if (left > 1500000) {
                            SDL_DelayNS(500000);
                        } else {
                            SDL_DelayPrecise(std::min<uint64_t>(left, 250000));
                        }
                    }
                } else {
                    SDL_DelayPrecise(nextFrame - now);
                }
            }
        }
    }
    if (earlyFrames) {
        fprintf(stderr, "early frame: %llu frames started early by a press\n", static_cast<unsigned long long>(earlyFrames));
    }
    // (for the checks: what a shaded window showed last, CPS3RECOMP_SHADER_SHOT=FILE.png)
    if (const char *shot = getenv("CPS3RECOMP_SHADER_SHOT"); shot && presenter.Shaded()) {
        std::vector<uint32_t> pixels;
        int width = 0, height = 0;
        if (presenter.Shader()->ReadBack(pixels, width, height)) {
            WritePng(shot, pixels.data(), static_cast<uint32_t>(width), static_cast<uint32_t>(height));
        }
    }
    for (SDL_Gamepad *gp : gamepads) {
        SDL_CloseGamepad(gp);
    }
    if (sink.file) {
        fclose(sink.file);
        fprintf(stderr, "cps3recomp: audio sink: %llu frames at %d Hz, %llu quanta short\n", static_cast<unsigned long long>(sink.taken), sink.rate,
                static_cast<unsigned long long>(sink.short_));
    }
    if (audio) {
        SDL_DestroyAudioStream(audio);
        SDL_DestroyAudioStream(blips); // (none: nothing)
        SDL_DestroyAudioStream(menuTune);
        for (SDL_AudioStream *const stream : menuNoises) {
            SDL_DestroyAudioStream(stream);
        }
    }
    if (music) {
        SDL_DestroyAudioStream(music);
    }
    // (on to a Multi game run's next game: its window where this one is; on macOS the launcher starts it, and must
    // be in front for it to come forward)
    if (ProgramEnded() == kNextGame && !MultiGame().empty()) {
        KeepPlacement(window);
#ifdef __APPLE__
        HandFrontToLauncher();
#endif
    }
    presenter.Close();
    Arcade().Close(); // (the desktop's mode as it was, where Switchres made one)
    SDL_DestroyWindow(window);
    while (port.instant.making) { // (a replay being made, finished first)
        port.ReplayMake(1000); // (no game to keep at speed any more)
    }
    port.StopVideo(); // (a video being recorded finished: before SDL_Quit, which takes its sound converters with it)
    SDL_Quit();
    return 0;
}

} // namespace port
