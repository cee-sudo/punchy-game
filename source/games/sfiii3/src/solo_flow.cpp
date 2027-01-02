// SPDX-License-Identifier: GPL-3.0-only
// solo: how the menus (port/solo_menu.h) start and end play: an arcade run straight at character select, the run's end back to
// the menus. Only the controls are worked, as a player would (Start on the title screen); the game plays itself as it is.
#include "game.h"
#include "lift.h"
#include "program.h"
#include "sfiii3.h"
#include "state.h"
#include "system.h"

#include "session.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <random>

#include "../../../cps3recomp/runtime/solo_tour.h"

namespace cps3recomp {
void TourBegin(int fight); // (solo_tour.cpp)
void TourEnd();
void RegisterTour();

bool SelectCanBe(); // (solo_screens.cpp)
bool ChoosingRival(); // (solo_screens.cpp)
void StateLoaded(); // (recomp.cpp)
const char *FighterName(int player); // battle.cpp
void SoloMix(Machine &m, std::vector<int16_t> &out); // solo_mix.cpp
double SoloSongGain(int song);
void RegisterSoloMix(Game &game);
void RegisterSoloTrials(Game &game);
void RegisterSparring(Game &game); // solo_sparring.cpp
void StartSparring(Machine &m);
void StopSparring();
bool SparringOn();
bool SparringOver();
const char *WatchWords();
bool LastFight(std::string &against, int &won, int &lost);

namespace {
constexpr uint32_t kPlaying = 0x02015432; // byte: 1 from Start on the title to the end of the game over, 0 on the title (measured 2026-12-25)
constexpr int kTitleReady = 260;          // frames from a reset until the title takes Start (measured: it shows from frame 245)
constexpr int kGiveUp = 3000;

// The main menu's music: the game's own sound driver, called as its vertical blank does and mixed, with no game going on
// around it. The board is started afresh whenever play begins, so nothing of this reaches a fight
constexpr uint32_t kSoundFrame = 0x0613A408; // the driver's frame (sound_driver.cpp)
constexpr uint32_t kSoundData = 0x02079C6C;  // long: its data, 0 until it is set up (music.cpp)
constexpr int kSoundReady = 60;              // frames run after that before a song is asked for
constexpr int kMenuSongs[] = {10, 30, 26, 22, 20}; // (music.cpp's list: New York, Dudley, Elena, Makoto, Ibuki)
struct {
    int ready = 0;
    int song = -1; // asked for now (0: none)
    double filter[2][2] = {};
} g_music;
void MenuMusic(Machine &m, std::vector<int16_t> &out) {
    constexpr int kSongs = static_cast<int>(std::size(kMenuSongs));
    static const int today = [] { // (one for as long as the program runs, and never the last time's again)
        std::mt19937 dice{std::random_device{}()};
        const int last = FeatureValue("solo_last_song"), next = last ? 1 + (last - 1 + 1 + static_cast<int>(dice() % (kSongs - 1))) % kSongs : 1 + static_cast<int>(dice() % kSongs);
        SetFeatureValue("solo_last_song", next);
        return next;
    }();
    const int asked = std::clamp(FeatureValue("solo_song"), 0, kSongs), song = kMenuSongs[(asked ? asked : today) - 1]; // (Advanced, SOUND)
    if (g_music.ready < kSoundReady) { // (the board's start, unseen and unheard)
        const bool drawing = m.drawing;
        m.drawing = false;
        m.players[0] = m.players[1] = 0;
        for (int i = 0; i < 4 && g_music.ready < kSoundReady; i++) {
            m.RunFrame();
            g_music.ready += Ram32(kSoundData) != 0;
        }
        m.drawing = drawing;
        m.audio.clear();
        return;
    }
    Guest g(m.board.Cpu());
    // (the checks: songs or effects FROM to TO, each FRAMES long, one after another to a file of 16-bit samples, stereo, at
    // the chip's rate, SOLO_SOUNDS=FILE,FROM,TO,FRAMES)
    if (static const char *asked = getenv("SOLO_SOUNDS"); asked) {
        char path[400];
        int from = 0, to = 0, frames = 0;
        if (sscanf(asked, "%399[^,],%d,%d,%d", path, &from, &to, &frames) == 4) {
            if (FILE *f = fopen(path, "wb")) {
                m.ram()[0x79C5B] = 1; // (stereo, as in play: board.cpp sets it later than this)
                for (int n = from; n <= to; n++) {
                    g.Call(sfiii3::program::kSoundStopAll.address);
                    g.R(4) = static_cast<uint32_t>(n);
                    g.R(5) = 0;
                    g.Call(sfiii3::program::kSongAskedFor.address);
                    std::vector<int16_t> heard;
                    for (int i = 0; i < frames; i++) {
                        g.Call(kSoundFrame);
                        m.board.nativeSound.EndFrame(m.board.Samples(), m.board.SamplesSize(), {}, false);
                        m.board.nativeSound.Output(heard, 1.0f);
                    }
                    heard.resize(static_cast<size_t>(frames) * 626 * 2); // (each as long as the next: about 626 samples a frame)
                    fwrite(heard.data(), 2, heard.size(), f);
                }
                fclose(f);
            }
        }
        exit(0);
    }
    if (song != g_music.song) {
        g_music.song = song;
        g.Call(sfiii3::program::kSoundStopAll.address);
        if (song) {
            g.R(4) = static_cast<uint32_t>(song);
            g.R(5) = 0;
            g.Call(sfiii3::program::kSongAskedFor.address);
        }
    }
    g.Call(kSoundFrame);
    m.board.nativeSound.EndFrame(m.board.Samples(), m.board.SamplesSize(), {}, false);
    std::vector<int16_t> made;
    m.board.nativeSound.Output(made, 1.0f);
    // Behind the menu: quieter, and only its sharpest highs taken off (a low-pass filter, 12 dB an octave from kCutoff, each side by itself)
    constexpr double kCutoff = 5000, kLoud = 0.85, kPi = 3.14159265358979;
    static const double w = std::tan(kPi * kCutoff / native::Mixer::kRate), n = 1 / (1 + std::sqrt(2.0) * w + w * w);
    static const double b0 = w * w * n, a1 = 2 * (w * w - 1) * n, a2 = (1 - std::sqrt(2.0) * w + w * w) * n;
    const double loud = kLoud * SoloSongGain(song);
    for (size_t i = 0; i < made.size(); i++) {
        auto &z = g_music.filter[i & 1];
        const double in = made[i] * loud, heard = b0 * in + z[0];
        z[0] = 2 * b0 * in - a1 * heard + z[1];
        z[1] = b0 * in - a2 * heard;
        out.push_back(static_cast<int16_t>(std::clamp(heard, -32767.0, 32767.0)));
    }
}

constexpr uint32_t kFrom = 0x02078CEC, kTo = 0x02079C94; // the sound driver's data (sound_driver.cpp)
// Something done to the board with its sound left as it was: the driver's records and the chip's voices
void KeepSound(Machine &m, const std::function<void()> &what) {
    uint8_t *const ram = m.board.mainRam + (kFrom - 0x02000000);
    const std::vector<uint8_t> driver(ram, ram + (kTo - kFrom));
    const auto voices = m.board.voices;
    const auto keys = m.board.keyOn;
    const native::Mixer mixer = m.board.nativeSound;
    what();
    std::copy(driver.begin(), driver.end(), m.board.mainRam + (kFrom - 0x02000000));
    m.board.voices = voices;
    m.board.keyOn = keys;
    m.board.nativeSound = mixer;
}

// The fight's music while it is paused: the driver's frame run on the board as it stands, the sound of it taken, and the board
// then put back as it was (the state run-ahead keeps in memory, whole) but for the sound's own: the driver's records and the
// chip's voices. So the music goes on through the pause and out of it, and the fight is where it was, to the last bit
void PauseMusic(Machine &m, std::vector<int16_t> &out) {
    if (Ram32(kSoundData) == 0) {
        return;
    }
    static std::vector<uint8_t> state;
    state.clear();
    {
        Archive ar(state, true);
        ar.inMemory = true;
        m.Serialize(ar);
    }
    Guest(m.board.Cpu()).Call(kSoundFrame);
    m.board.nativeSound.EndFrame(m.board.Samples(), m.board.SamplesSize(), m.board.silenced, true);
    SoloMix(m, out);
    uint8_t *const ram = m.board.mainRam + (kFrom - 0x02000000);
    const std::vector<uint8_t> driver(ram, ram + (kTo - kFrom));
    const auto voices = m.board.voices;
    const auto keys = m.board.keyOn;
    const native::Mixer mixer = m.board.nativeSound;
    static const bool checking = getenv("SOLO_PAUSE_CHECK") != nullptr;
    const std::vector<uint8_t> after = checking ? std::vector<uint8_t>(m.board.mainRam, m.board.mainRam + 0x80000) : std::vector<uint8_t>{};
    {
        Archive ar(state, false);
        ar.inMemory = true;
        m.Serialize(ar);
        StateLoaded();
    }
    if (checking) { // (what of the memory the driver's frame changed outside its own data)
        for (uint32_t i = 0; i < after.size(); i++) {
            if (after[i] != m.board.mainRam[i] && (i < kFrom - 0x02000000 || i >= kTo - 0x02000000)) {
                fprintf(stderr, "pause: %08X\n", 0x02000000 + i);
            }
        }
    }
    std::copy(driver.begin(), driver.end(), m.board.mainRam + (kFrom - 0x02000000));
    m.board.voices = voices;
    m.board.keyOn = keys;
    m.board.nativeSound = mixer;
    for (int v = 0; v < 16; v++) { // (as at a frame's end: Machine::RunFrame)
        m.board.voices[v].position = mixer.Position(v);
        m.board.voices[v].fraction = mixer.Fraction(v);
    }
}

// The one-player game's step (bonus.cpp has the rest of them): 7 while it asks whether to continue (measured 2026-12-25)
constexpr uint32_t kGameStep = 0x02015438;
constexpr int kAsksContinue = 7;

struct {
    bool on = false;   // on its way to character select, unseen
    int frames = 0, wait = 0, after = 0;
    bool run = false;  // an arcade run started from the menus is on
    int ended = 0;     // frames since the game last said it is played
    int asked = 0;     // frames the game has asked whether to continue
    bool goOn = false; // ... and the player has said yes
} g_go;

// The stage picked in the menus for sparring and practice (the menu's "stage" feature's number: training.cpp; 0: the game's own choice)
int g_stage = 0;
void TakeStage() {
    static std::mt19937 dice{std::random_device{}()};
    constexpr int kCount = static_cast<int>(std::size(kSoloStages));
    const int at = std::clamp(FeatureValue("solo_stage"), 0, kCount - 1);
    g_stage = kSoloStages[at].stage ? kSoloStages[at].stage : kSoloStages[dice() % (kCount - 1)].stage; // (the last: any of the others)
}

void StartArcade(Machine &m) {
    g_stage = 0;
    TourEnd();
    StopSparring();
    EndSessionFeatures();
    m.Reset();
    StateLoaded();
    g_go = {};
    g_music = {};
    g_go.on = true;
    // (Start a different moment each time, as a hand would: the game's dice go on every frame, so the opponents vary)
    static std::mt19937 dice{std::random_device{}()};
    g_go.wait = kTitleReady + static_cast<int>(dice() % 97);
    SetFastForward(true);
}
void StartTraining(Machine &m) {
    TourEnd();
    TakeStage();
    StopSparring();
    g_go = {};
    g_music = {};
    SetFeature("dummy_record", false); // (the game closed in the middle of one)
    session::StartSession(m);
}
void StartSpar(Machine &m) {
    TourEnd();
    TakeStage();
    g_go = {};
    g_music = {};
    EndSessionFeatures();
    StartSparring(m);
}
void StartTour(Machine &m) { // (World Tour: its fight g_solo.tourFight, solo_tour.cpp)
    const int fight = std::clamp(g_solo.tourFight, 0, kTourFights - 1);
    g_solo.touring = true;
    g_stage = kTour[fight].stage;
    g_go = {};
    g_music = {};
    EndSessionFeatures();
    StartSparring(m);
    TourBegin(fight);
}
void Stop(Machine &m) {
    TourEnd();
    g_stage = 0;
    StopSparring();
    g_go = {};
    g_music = {};
    EndSessionFeatures();
    m.Reset();
    StateLoaded();
    SetFastForward(false);
}
} // namespace

int SoloStageNow() {
    return g_stage;
}

// Whether the board's start-up is being gone through for the menus, or play is on: the port's own skip of it stays out of it
bool SoloGoing() {
    return g_go.on || g_go.run;
}

// World Tour's talks. In the match's state 1, step 3 (0x020154A9), the two make their entrances, and each that is done adds one to 0x02028194; at two (0x0609965E,
// read in the game's own program 2026-12-31) the game goes to step 4 and calls "ROUND 1" in the same frame. The count is begun two lower: both make their entrance,
// then stand and breathe, and nothing is called. As the last box is closed it is given its two, and all goes on as it would have
void HoldForTalk() {
    if (RunningAhead()) { // (frames that are taken back)
        return;
    }
    constexpr uint32_t kStep = 0x020154A9, kDone = 0x02028194; // (a byte; a word)
    static const int check = [] { const char *t = getenv("SOLO_TALK"); return t ? atoi(t) : 0; }(); // (the checks: every first round held for so many frames)
    static bool lower = false;
    static int held = 0;
    if (Ram8(sfiii3::kMatchState) != 1 || Ram8(kStep) != 3) {
        if (Ram8(sfiii3::kMatchState) == 0 && check) {
            g_solo.talking = true;
        }
        g_solo.talkNow = lower = false, held = 0;
        return;
    }
    const auto done = [&](int count) { SetRam8(kDone, static_cast<uint8_t>(count >> 8)), SetRam8(kDone + 1, static_cast<uint8_t>(count)); };
    const int count = static_cast<int16_t>(Ram16(kDone));
    if (g_solo.talking && !lower) {
        lower = true;
        done(count - 2);
        return;
    }
    g_solo.talkNow = lower && count >= 0;
    if (g_solo.talkNow && check && ++held > check) {
        g_solo.talking = false;
    }
    if (lower && !g_solo.talking) { // (the last box is closed, or the talk was not to be after all)
        lower = g_solo.talkNow = false;
        done(count + 2);
    }
}

void SoloFlowBeforeFrame(Machine &m) {
    HoldForTalk();
    if (static const char *begin = getenv("SOLO_START"); begin && m.frame > 5) { // (the checks: a, t or s: arcade, practice or sparring begun as the menus begin them)
        const char what = *begin;
        begin = nullptr;
        what == 'a' ? StartArcade(m) : what == 't' ? StartTraining(m) : StartSpar(m);
        return;
    }
    if (g_go.on) {
        g_go.frames++;
        const bool joined = Ram8(sfiii3::kSelectState[0]) >= 1;
        m.players[0] = m.players[1] = 0;
        if (joined && FastForward() && g_go.after++ < 40) { // (the board's own way in, out of black through a grid: unseen, character select comes in by itself)
            g_go.run = true;
        } else if (joined || g_go.frames > kGiveUp) {
            g_go.on = false;
            g_go.run = joined;
            SetFastForward(false);
        } else if (g_go.frames >= g_go.wait) {
            m.players[0] = (g_go.frames - g_go.wait) % 16 < 6 ? kStart : 0;
        }
        return;
    }
    static const bool checked = getenv("SOLO_ARCADE_ON") != nullptr; // (the checks: a run come to by a saved state)
    static int count = 0;
    g_go.run |= checked && count < 20 && ++count == 20;
    if (g_go.run) {
        // The continue screen: ours asks in its place, with no clock (the game stands still behind it), and Start is pressed for a yes
        g_go.asked = Ram16(kGameStep) == kAsksContinue ? g_go.asked + 1 : 0;
        if (g_go.asked == 0) {
            g_go.goOn = false;
        } else {
            m.players[0] = g_go.goOn && g_go.asked % 16 < 6 ? kStart : 0;
        }
        if (const int state = Ram8(sfiii3::kSelectState[0]); state >= 2 && state <= 4 && SelectCanBe()) {
            m.players[0] = session::OwnTaps(m.players[0], m.frame);
        }
        // The run over (no more continues, or won): not the arcade's own show, but the menus again
        g_go.ended = Ram8(kPlaying) ? 0 : g_go.ended + 1;
        if (g_go.ended > 30) {
            g_go.run = false;
            AskMenu();
        }
    }
}

void RegisterSolo(Game &game) {
    game.features.push_back({"solo_volume", "Sound", "Volume", "How loud the game is.", 0,
                             {"100%", "90%", "80%", "70%", "60%", "50%", "40%", "30%", "20%", "10%", "Off"}});
    game.features.push_back({"solo_music_level", "Sound", "Music volume", "How loud the music is, in the menus and in fights.", 0, // (runtime/solo_volume.h)
                             {"80%", "70%", "60%", "50%", "40%", "30%", "20%", "10%", "Off", "100%", "90%"}});
    // (not under its old name, solo_scanlines: that is still saved as on in many settings, and it is off until asked for: the user, 2026-12-28)
    game.features.push_back({"solo_lines", "Display", "Scanlines", "Thin dark lines across the picture, the same as Fightcade's.", 0, {"Off", "On", "Light", "Strong"}});
    // Options' ADVANCED (port/solo_menu.cpp has the rows): each one's choice 0 is the game as it is without it
    const auto add = [&game](const char *name, const char *title, const char *help, std::vector<const char *> choices) { game.features.push_back({name, "Solo", title, help, 0, std::move(choices)}); };
    add("solo_fps", "Frames per second", "How many pictures a second are shown, in the corner.", {"Off", "On"});
    add("solo_dim", "Stage brightness", "The stage behind the fighters darker, so that they stand out.", {"Full", "A little darker", "Dark", "Black"});
    add("solo_tint", "Look", "The whole picture's colours.", {"Normal", "Vivid", "Soft", "Black and white", "Old photo", "Green screen", "Amber screen"});
    const std::vector<const char *> steps = {"0", "+1", "+2", "+3", "+4", "+5", "-5", "-4", "-3", "-2", "-1"};
    add("solo_bright", "Brightness", "How bright the picture is.", steps);
    add("solo_contrast", "Contrast", "How far light and dark are apart.", steps);
    add("solo_vivid", "Colour", "How strong the colours are.", steps);
    add("solo_warm", "Warmth", "Bluer or more orange.", steps);
    add("solo_blind", "Colour-blind help", "Colours moved so that they can be told apart.", {"Off", "Green", "Red", "Blue"});
    add("solo_bars", "Life bars", "Where the life bars are in a wide picture.", {"At the edges", "In the middle", "Hidden"});
    add("solo_shown", "Show readouts in", "Where the fight screen's readouts are shown.", {"Practice only", "Every fight"});
    const std::vector<const char *> tenths = {"100%", "90%", "80%", "70%", "60%", "50%", "40%", "30%", "20%", "10%", "Off"};
    add("solo_effects", "Fight sounds", "How loud hits, shouts and the announcer are.", tenths);
    add("solo_menu_sounds", "Menu sounds", "How loud the menus' buttons are.", tenths);
    add("solo_song", "Menu music", "The song in the menus.", {"A different one each time", "New York", "Dudley", "Elena", "Makoto", "Ibuki"});
    add("solo_mono", "Speakers", "Two sides, or the same on both.", {"Stereo", "Mono"});
    add("solo_away", "When you switch away", "What the game does behind another window.", {"Goes on", "Silent", "Pauses"});
    add("solo_speed", "Practice speed", "How fast practice goes.", {"100%", "90%", "80%", "70%", "60%", "50%", "25%"});
    add("solo_tempo", "Fight speed", "How fast fights go.", {"Normal", "(not used)", "(not used)", "A little faster", "Fast", "Very fast"});
    game.features.push_back({"solo_wide", "Display", "Fights' shape", "Fights 4:3 as on the arcade's, or as wide as the screen.", 0, {"4:3", "Wide"}});
    game.features.push_back({"solo_last_song", "Sound", "Last menu song", "The main menu's song last time, so that it is another.", 0,
                             {"None", "New York", "Dudley", "Elena", "Makoto", "Ibuki"}});
    std::vector<const char *> stages;
    for (const SoloStage &one : kSoloStages) {
        stages.push_back(one.name);
    }
    game.features.push_back({"solo_stage", "Stage", "Stage", "Where sparring and practice are.", 0, stages});
    for (const auto &[name, words] : {std::pair{"solo_last_me", "Last fighter"}, std::pair{"solo_last_them", "Last opponent"}}) { // (by their place in kSoloGrid)
        game.features.push_back({name, "Game", words, "Where character select begins.", 0,
                                 {"None", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16", "17", "18", "19", "20", "21", "22", "23", "24"}});
    }
    static std::array<std::string, 21> colours; // (each fighter's colour last time, solo_screens.cpp: SteerSelect)
    for (int who = 0; who < static_cast<int>(colours.size()); who++) {
        colours[static_cast<size_t>(who)] = "solo_color_" + std::to_string(who);
        game.features.push_back({colours[static_cast<size_t>(who)].c_str(), "Game", "Last color", "The fighter's color last time.", 0, {"1", "2", "3", "4", "5", "6", "7"}});
    }
    RegisterSoloMix(game);
    RegisterSoloTrials(game);
    RegisterSparring(game);
    g_solo.sparring = StartSpar;
    g_solo.tour = StartTour;
    RegisterTour();
    g_solo.sparringOn = SparringOn;
    g_solo.recordBegin = session::RecordBegin;
    g_solo.recordEnd = session::RecordEnd;
    g_solo.recorded = session::Recorded;
    g_solo.recordClear = session::RecordClear;
    g_solo.keepRecordings = session::KeepingRecordings;
    g_solo.sparringOver = SparringOver;
    g_solo.sparringWords = WatchWords;
    g_solo.lastFight = LastFight;
    g_solo.continueAsked = [] { return g_go.run && !g_go.goOn && g_go.asked >= 12; };
    g_solo.goOn = [] { g_go.goOn = true; };
    g_solo.title = "Third Strike: Solo Edition";
    g_solo.arcade = StartArcade;
    g_solo.training = StartTraining;
    g_solo.stop = Stop;
    g_solo.menuMusic = MenuMusic;
    g_solo.pauseMusic = PauseMusic;
    g_solo.character = [] { return FighterName(0); };
    g_solo.keepSound = KeepSound;
    g_solo.choosing = [] { // (the select states: sf3/facts.h, selectState)
        if (!g_solo.playing() || g_go.on || session::Booting() || !SelectCanBe()) {
            return 0;
        }
        const int mine = Ram8(sfiii3::kSelectState[0]), theirs = Ram8(sfiii3::kSelectState[1]);
        const auto part = [](int state) { return state == 2 ? 1 : state == 3 || state == 4 ? 2 : 0; };
        return mine != 5 ? part(mine) : session::InSession() && part(theirs) ? 2 + part(theirs) : ChoosingRival() ? 5 : 0;
    };
    g_solo.roundsWon = [] { return Ram8(sfiii3::kRoundsWon[0]) + Ram8(sfiii3::kRoundsWon[1]); };
    g_solo.matchState = [] { return static_cast<int>(Ram8(sfiii3::kMatchState)); };
    g_solo.playing = [] { return g_go.run || session::InSession() || SparringOn(); };
}

} // namespace cps3recomp
