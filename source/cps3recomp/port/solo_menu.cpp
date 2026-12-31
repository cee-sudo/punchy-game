// SPDX-License-Identifier: GPL-3.0-only
// solo: the menus (solo_menu.h), and character select, drawn the same plain way
#include "solo_menu.h"
#include "solo_signs.h"

#include "../recomp-common/menu.h"
#include "../runtime/game.h"
#include "../runtime/solo_look.h"
#include "../runtime/solo_volume.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <map>

#include "solo_help.inc"
#include "solo_moves.inc"

namespace port {
namespace {
#include "solo_letters.inc"

using cps3recomp::FeatureSetting;
using cps3recomp::g_solo;
using cps3recomp::SetFeatureValue;

// (colours: red in the low byte)
constexpr uint32_t kWhite = 0xFFFFFFFF, kGrey = 0xFF757A7C, kInk = 0xFF141212, kPunch = 0xFF020FC4, kKick = 0xFFB06B2F;

// ---- Drawing ----
struct Paper {
    uint32_t *px;
    int w, h;

    void Blend(int x, int y, uint32_t colour) const {
        if (x >= 0 && y >= 0 && x < w && y < h) {
            px[static_cast<size_t>(y) * w + x] = 0xFF000000u | colour;
        }
    }
    void Fill(int x0, int y0, int x1, int y1, uint32_t colour) const {
        for (int y = std::max(y0, 0); y < std::min(y1, h); y++) {
            for (int x = std::max(x0, 0); x < std::min(x1, w); x++) {
                Blend(x, y, colour);
            }
        }
    }
};
// (kCodec: bold, for titles, rows and names; kHud: thin, for what explains. Capitals only, all of 6 or 5 lines: assets/solo/fonts.py)
template <size_t N> const Letter *Find(const Letter (&font)[N], char c) {
    c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    for (const Letter &l : font) {
        if (l.c == c) {
            return &l;
        }
    }
    return nullptr;
}
template <size_t N> int Width(const Letter (&font)[N], const std::string &text) {
    int width = 0;
    for (const char c : text) {
        const Letter *l = Find(font, c);
        width += l ? l->width : 0;
    }
    return width;
}
template <size_t N> void Write(const Letter (&font)[N], const Paper &p, int x, int y, const std::string &text, uint32_t colour) {
    for (const char c : text) {
        const Letter *l = Find(font, c);
        for (int ly = 0; l && ly < 8; ly++) {
            for (int lx = 0; l->lines[ly][lx]; lx++) {
                if (l->lines[ly][lx] == '#') {
                    p.Blend(x + lx, y + ly, colour);
                }
            }
        }
        x += l ? l->width : 0;
    }
}
int SmallWidth(const std::string &text) {
    return Width(kHud, text);
}
void Small(const Paper &p, int x, int y, const std::string &text, uint32_t colour) {
    Write(kHud, p, x, y + 1, text, colour);
}
void Arrow(const Paper &p, int x, int y, int dx, int dy, uint32_t colour) {
    ArrowPixels(dx, dy, [&](int px, int py, bool shadow) { if (!shadow) { p.Blend(x + px, y + py, colour); } });
}
// A button: a filled round with its letter, as the game's own move lists show punches and kicks
int Button(const Paper &p, int x, int y, char letter, int count) {
    const uint32_t colour = letter == 'P' ? kPunch : kKick;
    for (int i = 0; i < count; i++, x += 13) {
        static constexpr int kIn[11] = {3, 2, 1, 0, 0, 0, 0, 0, 1, 2, 3};
        for (int row = 0; row < 11; row++) {
            p.Fill(x + kIn[row], y - 1 + row, x + 11 - kIn[row], y + row, colour);
        }
        Small(p, x + 3, y + 1, std::string(1, letter), kWhite);
    }
    return x;
}
// A move's input ("QCF x2 + P"), drawn as arrows and buttons for someone facing right; words where there is no sign for it
int Input(const Paper &p, int x, int y, const std::string &input) {
    using Way = std::vector<std::pair<int, int>>;
    static const std::map<std::string, Way> kWays = {
        {"QCF", {{0, 1}, {1, 1}, {1, 0}}},
        {"QCB", {{0, 1}, {-1, 1}, {-1, 0}}},
        {"DP", {{1, 0}, {0, 1}, {1, 1}}},
        {"HCF", {{-1, 0}, {-1, 1}, {0, 1}, {1, 1}, {1, 0}}},
        {"HCB", {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}}},
        {"B", {{-1, 0}}}, {"F", {{1, 0}}}, {"D", {{0, 1}}}, {"U", {{0, -1}}},
    };
    std::vector<std::string> words;
    for (size_t at = 0; at < input.size();) {
        const size_t end = std::min(input.find(' ', at), input.size());
        if (end > at) { // (what is in brackets is said as the rest is)
            const size_t from = at + (input[at] == '('), to = end - (input[end - 1] == ')');
            words.push_back(input.substr(from, to - from));
        }
        at = end + 1;
    }
        const auto say = [&](const std::string &text, uint32_t colour) {
        Small(p, x, y + 1, text, colour);
        x += SmallWidth(text) + 5;
    };
    for (size_t i = 0; i < words.size(); i++) {
        std::string word = words[i];
        if (word == "charge") {
            say("hold", kGrey);
            continue;
        }
        const bool then = word.size() > 1 && word.back() == ',';
        if (then) {
            word.pop_back();
        }
        if (const auto way = kWays.find(word); way != kWays.end()) {
            const int times = i + 1 < words.size() && words[i + 1] == "x2" ? 2 : 1;
            for (int n = 0; n < times; n++) {
                for (const auto &[dx, dy] : way->second) {
                    Arrow(p, x, y, dx, dy, kInk);
                    x += 11;
                }
                x += 3;
            }
            i += times - 1;
            if (then) {
                say("then", kGrey);
            }
        } else if (word == "P" || word == "K" || word == "PPP" || word == "KKK") {
            x = Button(p, x, y, word[0], static_cast<int>(word.size())) + 3;
        } else if (word == "360" || word == "720") {
            say(word == "360" ? "full circle" : "two full circles", kInk);
        } else if (word != "+") {
            say(word, kGrey);
        }
    }
    return x; // (where it ends)
}


// ---- The fighters ----
const SoloCharacter *Fighter(const std::string &key) { // (Shin Akuma, "shin", has Akuma's moves)
    for (const SoloCharacter &c : kSoloCharacters) {
        if (c.key == (key == "shin" ? "gouki" : key)) {
            return &c;
        }
    }
    return nullptr;
}
std::string NameOf(const std::string &key) {
    const SoloCharacter *c = Fighter(key);
    return key == "shin" ? "Shin Akuma" : c ? c->name : "";
}
const SoloHelp *Help(const std::string &key) {
    for (const SoloHelp &help : kSoloHelp) {
        if (help.key == (key == "shin" ? "gouki" : key)) {
            return &help;
        }
    }
    return nullptr;
}
int FindCharacter() { // (the one played now, for the move list)
    std::string me, them;
    int won = 0, lost = 0;
    if (g_solo.result) {
        g_solo.result(me, them, won, lost);
    }
    const SoloCharacter *c = Fighter(me);
    return c ? static_cast<int>(c - kSoloCharacters) : 0;
}
const char *TitleOf(SoloMenu::Page page) { // (solo_ui_data.inc's kTitles)
    using Page = SoloMenu::Page;
    switch (page) {
    case Page::Options: return "OPTIONS";
    case Page::Partner: return "PARTNER";
    case Page::Recording: return "RECORDING";
    case Page::Answers: return "ANSWERS";
    case Page::Levels: return "SUPER";
    case Page::Screen: return "FIGHT SCREEN";
    case Page::Moves: return "MOVES";
    case Page::Again: return "OVER";
    case Page::Continue: return "AGAIN";
    case Page::Confirm: return "SURE";
    case Page::Buttons: return "BUTTONS";
    case Page::Directions: return "DIRECTIONS";
    case Page::Advanced: return "ADVANCED";
    case Page::Picture: return "PICTURE";
    case Page::Colour: return "COLOR";
    case Page::FightScreen: return "FIGHT SCREEN";
    case Page::Sound: return "SOUND";
    case Page::Tools: return "PRACTICE TOOLS";
    case Page::Machine: return "ARCADE MACHINE";
    case Page::Fun: return "FOR FUN";
    default: return "PAUSED";
    }
}
// Options' ADVANCED: what each of its pages sets. A preset is all of these at once, those it does not name as they are without them (0)
constexpr size_t kMostOnPage = 12;
using Names = std::array<const char *, kMostOnPage>;
constexpr Names kPages[] = {
    {"solo_wide", "display_shape", "solo_lines", "display_scaling", "side_art", "display_bezel", "side_art_blur", "solo_dim", "solo_fps"},
    {"solo_tint", "solo_bright", "solo_contrast", "solo_vivid", "solo_warm", "solo_blind"},
    {"solo_bars", "solo_shown", "input_display", "damage_readout", "hit_boxes", "stun_readout", "parry_readout", "frame_meter"},
    {"fight_music", "solo_song", "solo_effects", "solo_menu_sounds", "solo_mono", "solo_away"},
    {"solo_speed", "rewind", "practice_point", "dummy_parry", "dummy_stun_mash", "dummy_level", "frame_data", "red_parry_drill", "hit_confirm_drill"},
    {"board_difficulty", "board_damage", "board_timer", "board_rounds_cpu", "board_rounds_vs", "board_bonus", "board_continue"},
    {"full_gauge", "full_gauge_2", "no_damage", "no_damage_2", "no_stun", "no_stun_2", "one_hit", "infinite_time", "solo_tempo"}};
using Mix = std::map<std::string, int>; // (a setting not in it: 0)
struct Preset {
    const char *name, *help;
    std::initializer_list<std::pair<const char *, int>> sets;
};
// Only these two, first thing in Options (the user, 2026-12-30: "everything run 4:3 by default", "like the presets OG and ENHANCED"): OG is the game as nobody has touched it (every setting 0: 4:3, the board's
// settings, music and place of the life bars; scanlines are the player's to add), ENHANCED is where the game is going, and grows with it. Neither changes a fight
const Preset kPresets[] = {
    {"OG", "The original, as close as it gets. 4:3, like the arcade screen.", {}},
    {"ENHANCED", "Everything fills a wide screen. Fights play the same.", {{"solo_wide", 1}}},
};
template <typename F> void EachSetting(F what) {
    for (const Names &page : kPages) {
        for (const char *name : page) {
            if (name) {
                what(name);
            }
        }
    }
}
Mix MixNow() {
    Mix mix;
    EachSetting([&](const char *name) {
        if (const int v = FeatureSetting(name)) {
            mix[name] = v;
        }
    });
    return mix;
}
void SetMix(const Mix &mix) {
    EachSetting([&](const char *name) {
        const auto it = mix.find(name);
        const int v = it == mix.end() ? 0 : it->second;
        if (FeatureSetting(name) != v) {
            SetFeatureValue(name, v);
        }
    });
}
Mix PresetMix(int which) {
    Mix mix;
    for (const auto &[name, v] : kPresets[which].sets) {
        mix[name] = v;
    }
    return mix;
}
int PresetOf(const Mix &mix) { // (their number: the player's own)
    int at = 0;
    while (at < static_cast<int>(std::size(kPresets)) && PresetMix(at) != mix) {
        at++;
    }
    return at;
}
// The player's own mix, kept while they try the presets, and for the next time: a line each, in a file beside the portraits
std::filesystem::path OwnPath() {
    return g_solo.portraits.empty() ? std::filesystem::path() : std::filesystem::u8path(g_solo.portraits).parent_path() / "own_settings.txt";
}
Mix &Own() {
    static Mix own = [] {
        Mix kept;
        if (const auto path = OwnPath(); !path.empty()) {
            std::ifstream in(path);
            std::string name;
            for (int v = 0; in >> name >> v;) {
                EachSetting([&](const char *known) {
                    if (name == known) {
                        kept[name] = v;
                    }
                });
            }
        }
        return kept;
    }();
    return own;
}
const Mix &OwnMix() {
    return Own();
}
void KeepOwn(const Mix &mix) {
    Own() = mix;
    if (const auto path = OwnPath(); !path.empty()) {
        std::ofstream out(path);
        for (const auto &[name, v] : mix) {
            out << name << ' ' << v << '\n';
        }
    }
}
} // namespace

void SoloMenu::Open(Page page) {
    m_stack = {{page}};
    m_pending = Do::None;
    m_direct = false;
    m_dirty = true;
    m_moves = FindCharacter();
    m_result.clear();
    m_later = m_ahead = Do::None;
    m_next = 0;
    m_asking = -1;
    m_over = {};
    if (page == Page::Pause && FeatureSetting("dummy_record") && g_solo.recordEnd) { // (pausing ends a recording, and it plays from then on)
        g_solo.recordEnd();
        if (g_solo.recorded(FeatureSetting("dummy_slot"))) {
            SetFeatureValue("dummy_replay", 1);
        }
        m_stack.push_back({Page::Recording, 2});
    }
    if (page == Page::Pause && g_solo.trialOn && g_solo.trialOn()) { // (the one being done, or, that cleared, the next one, ready to be chosen)
        const int next = g_solo.trialNext();
        m_stack.front().row = next != FeatureSetting("solo_trial") ? 2 : 0;
        SetFeatureValue("solo_trial", next);
    }
    if (page == Page::Main) {
        m_stack.front().row = 2; // (it begins on Training: the user, 2026-12-28)
        m_show.Open();
        m_shown = Page::Main;
        Show();
    }
    if ((page == Page::Again || page == Page::Continue) && g_solo.result) {
        std::string me, them;
        int won = 0, lost = 0;
        g_solo.result(me, them, won, lost);
        if (won != lost && !them.empty()) {
            m_result = (won > lost ? "You beat " + NameOf(them) : NameOf(them) + " beat you") + " " + std::to_string(std::max(won, lost)) + "-" + std::to_string(std::min(won, lost)) + ".";
        }
    }
}

std::vector<SoloMenu::Row> SoloMenu::Rows(Page page) const {
    std::vector<Row> rows;
    const auto act = [&](const char *label, const char *help, Do what, bool ask = false) {
        Row r;
        r.label = label, r.help = help, r.act = what, r.ask = ask;
        rows.push_back(r);
    };
    const auto go = [&](const char *label, const char *help, Page to) {
        Row r;
        r.label = label, r.help = help, r.goes = true, r.page = to;
        rows.push_back(r);
    };
    // A setting: its choices as shown, and what each is for the feature
    const auto pick = [&](const char *label, const char *help, const std::string &feature, std::vector<std::pair<const char *, int>> choices) {
        const int now = FeatureSetting(feature.c_str());
        size_t at = 0;
        for (size_t i = 0; i < choices.size(); i++) {
            at = choices[i].second == now ? i : at;
        }
        Row r;
        r.label = label, r.help = help, r.value = choices[at].first;
        r.change = [feature, choices, at](int by) {
            const int n = static_cast<int>(choices.size());
            SetFeatureValue(feature.c_str(), choices[static_cast<size_t>((static_cast<int>(at) + by + n) % n)].second);
        };
        rows.push_back(r);
    };
    const auto onOff = [&](const char *label, const char *help, const char *feature) { pick(label, help, feature, {{"OFF", 0}, {"ON", 1}}); };
    const auto stage = [&] {
        std::vector<std::pair<const char *, int>> all;
        for (const auto &one : cps3recomp::kSoloStages) {
            all.push_back({one.name, static_cast<int>(all.size())});
        }
        pick("MAP", "", "solo_stage", all);
        Row &r = rows.back();
        r.stage = std::clamp(FeatureSetting("solo_stage"), 0, static_cast<int>(all.size()) - 1);
        r.value = ui::Show::StageName(r.stage), r.help = ui::Show::StageHelp(r.stage);
    };
    const auto opponent = [&] {
        pick("RANK", "How good your opponent is. D is the easiest, A is the hardest.", "solo_rank", {{"D", 1}, {"C", 2}, {"B", 3}, {"A", 4}});
        rows.back().letters = {"D", "C", "B", "A"};
        rows.back().at = std::clamp(FeatureSetting("solo_rank"), 1, 4) - 1;
        static constexpr const char *kStyles[] = {
            "The way good players use that fighter.", "A bit of everything.", "Comes at you and keeps pressing. Block, then hit back.", "Stays back and punishes your misses. Don't swing at the air.",
            "Jumps at you a lot. Hit them out of the air.", "Walks up and throws you. Don't just stand and block.", "Keeps you far away. Get in step by step.", "A different one each match. Find out which."};
        pick("STYLE", kStyles[std::clamp(FeatureSetting("solo_style"), 0, static_cast<int>(std::size(kStyles)) - 1)], "solo_style",
             {{"THEIR OWN", 0}, {"BALANCED", 1}, {"RUSHES IN", 2}, {"WAITS", 3}, {"JUMPS IN", 4}, {"THROWS", 5}, {"KEEPS AWAY", 6}, {"SURPRISE ME", 7}});
    };
    const auto volume = [&](const char *label, const char *help, int down, std::function<void(int)> set) { // (kept as the tenths taken off; it stops at both ends)
        Row row;
        const int level = 10 - std::clamp(down, 0, 10);
        row.label = label, row.help = help, row.value = std::to_string(level * 10) + "%", row.level = level;
        row.change = [level, set](int by) { set(10 - std::clamp(level + by, 0, 10)); };
        rows.push_back(row);
    };
    const auto loud = [&](const char *label, const char *help, const char *feature) { // (its tenths taken off are its value)
        volume(label, help, FeatureSetting(feature), [feature](int down) { SetFeatureValue(feature, down); });
    };
    const auto level = [&](const char *label, const char *help, const char *feature) { // (ten blocks, five the picture as it is)
        const int now = cps3recomp::LookLevel(feature);
        Row row;
        row.label = label, row.help = help, row.level = now;
        row.value = now == 5 ? "NORMAL" : (now > 5 ? "+" : "-") + std::to_string(std::abs(now - 5));
        row.change = [feature, now](int by) { cps3recomp::SetLookLevel(feature, std::clamp(now + by, 0, 10)); };
        rows.push_back(row);
    };
    const auto trials = [&](bool kinds) { // (which trial: solo_trials.cpp's list, sorted by what is learned)
        const auto at = [](int n, cps3recomp::SoloTrial &one) { return g_solo.trialAt && g_solo.trialAt(n, one); };
        cps3recomp::SoloTrial now, one;
        const int which = FeatureSetting("solo_trial");
        if (!at(which, now)) {
            return;
        }
        if (kinds) {
            static constexpr const char *kKinds[][2] = {{"COMBOS", "Once the first hit lands, they can't block the rest."}, {"PARRIES", "Tap toward an attack just before it hits. It does nothing to you, and you can hit back."},
                                                        {"HIT CONFIRMS", "See whether you hit before you use your super."}, {"ANTI-AIRS", "Hit them out of the air when they jump at you."},
                                                        {"PUNISHES", "Block a slow move, then hit them before they can move again."}};
            int all = 0, done = 0;
            for (int n = 0; at(n, one); n++) {
                all += one.kind == now.kind, done += one.kind == now.kind && one.cleared;
            }
            Row r;
            r.label = "LEARN", r.value = kKinds[now.kind][0], r.help = kKinds[now.kind][1] + (" Cleared: " + std::to_string(done) + " of " + std::to_string(all) + ".");
            r.change = [at, now](int by) { // (the first of that kind still to be cleared)
                const int kind = (now.kind + by + 5) % 5;
                cps3recomp::SoloTrial q;
                int first = -1, open = -1;
                for (int n = 0; at(n, q); n++) {
                    first = first < 0 && q.kind == kind ? n : first, open = open < 0 && q.kind == kind && !q.cleared ? n : open;
                }
                SetFeatureValue("solo_trial", open >= 0 ? open : std::max(first, 0));
            };
            rows.push_back(r);
        }
        Row r;
        r.label = "TRIAL", r.value = now.name, r.help = (now.cleared ? "Cleared. " : "") + std::string(now.help);
        r.change = [at, now, which, kinds](int by) {
            cps3recomp::SoloTrial q;
            int all = 0;
            for (; at(all, q); all++) {
            }
            int n = which;
            do {
                n = (n + by + all) % all;
            } while (at(n, q) && kinds && q.kind != now.kind);
            SetFeatureValue("solo_trial", n);
        };
        rows.push_back(r);
    };
    const bool trial = g_solo.trialOn && g_solo.trialOn();
    const bool training = cps3recomp::TheGame().inTraining && cps3recomp::TheGame().inTraining();
    const bool sparring = g_solo.sparringOn && g_solo.sparringOn();
    switch (page) {
    case Page::Main:
        go("WORLD TOUR", "", Page::Tour);
        act("ARCADE", "", Do::Arcade);
        go("TRAINING", "", Page::Training);
        go("OPTIONS", "", Page::Options);
        break;
    case Page::Tour:
    case Page::Maps: break; // (the globe: PressTitle)
    case Page::Training:
        go("SPARRING", "A full match against an opponent that fights back.", Page::Sparring);
        go("PRACTICE", "No clock and no losing. You pick a partner to practice on.", Page::Practice);
        go("TRIALS", "Pick one thing to learn. Everything is set up for it.", Page::Trials);
        break;
    case Page::Sparring:
        act("START", "Pick your fighter, then the one you fight against.", Do::Sparring);
        opponent();
        stage();
        break;
    case Page::Practice:
        act("START", "Pick your fighter, then your partner.", Do::Training);
        stage();
        break;
    case Page::Trials:
        act("START", "Everything is set up for this one. Pause and pick SHOW ME to see it done.", Do::Trial);
        trials(true);
        break;
    case Page::Options: {
        const Mix mix = MixNow();
        const int at = PresetOf(mix), count = static_cast<int>(std::size(kPresets));
        Row r;
        r.label = "PRESET", r.value = at < count ? kPresets[at].name : "YOUR OWN", r.help = at < count ? kPresets[at].help : "Your own mix from Advanced. It is kept when you try a preset.";
        r.change = [at, count, mix](int by) {
            if (at == count) {
                KeepOwn(mix);
            }
            const Mix own = OwnMix();
            const int many = count + (own.empty() ? 0 : 1), next = ((at == count && own.empty() ? 0 : at) + by + many) % many;
            SetMix(next < count ? PresetMix(next) : own);
        };
        rows.push_back(r);
        volume("VOLUME", "How loud the whole game is.", FeatureSetting("solo_volume"), [](int down) { SetFeatureValue("solo_volume", down); });
        volume("MUSIC VOLUME", "How loud the music is, in the menus and in fights.", cps3recomp::MusicDown(), cps3recomp::SetMusicDown);
        pick("GAMEPLAY SOUND MODE", FeatureSetting("solo_stage_audio") == 1 ? "No music in World Tour: only the sounds of the place itself." : "The original music. In World Tour you also hear the place's big sounds, like the trains.",
             "solo_stage_audio", {{"ORIGINAL MUSIC", 0}, {"SOUNDSCAPES", 1}});
        go("BUTTONS", "Choose the button for each punch and kick.", Page::Buttons);
        go("DIRECTIONS", "Choose the key or button for up, down, left and right.", Page::Directions);
        act("FULL SCREEN", "Fill the whole monitor, or play in a window.", Do::FullScreen);
        rows.back().value = fullScreen ? "ON" : "OFF";
        go("ADVANCED", "More ways to set up the game, one by one or all at once.", Page::Advanced);
        break;
    }
    case Page::Advanced: {
        go("PICTURE", "Screen shape, scanlines, what is beside the picture, a darker stage.", Page::Picture);
        go("COLOR", "Brightness, contrast, black and white, help for color-blind players.", Page::Colour);
        go("FIGHT SCREEN", "Life bars, and what else is shown during a fight.", Page::FightScreen);
        go("SOUND", "The music of fights and menus, and how loud each kind of sound is.", Page::Sound);
        go("PRACTICE TOOLS", "Slower speed, going back in time, a partner that parries.", Page::Tools);
        go("ARCADE MACHINE", "Difficulty, damage, rounds and clock. These change the fight.", Page::Machine);
        go("JUST FOR FUN", "Faster fights, one hit wins, a tougher opponent. These change the fight.", Page::Fun);
        for (size_t i = 0; i < rows.size(); i++) { // (which pages have something set)
            const auto &names = kPages[i];
            rows[i].value = std::any_of(names.begin(), names.end(), [](const char *n) { return n && FeatureSetting(n); }) ? "CHANGED" : "";
        }
        break;
    }
    case Page::Picture: {
        Row r;
        const bool wide = FeatureSetting("solo_wide") == 1, fills = FeatureSetting("display_shape") == 2;
        const int at = fills ? 2 : wide ? 1 : 0;
        r.label = "SCREEN SHAPE", r.value = std::array{"4:3", "WIDE", "STRETCHED"}[static_cast<size_t>(at)];
        r.help = std::array{"4:3, like the arcade screen.", "Everything fills a wide screen.", "Pulled to every edge of your screen, whatever its shape."}[static_cast<size_t>(at)];
        r.change = [at](int by) {
            const int next = (at + by + 3) % 3;
            SetFeatureValue("solo_wide", next >= 1), SetFeatureValue("display_shape", next == 2 ? 2 : 0);
        };
        rows.push_back(r);
        pick("SCANLINES", "Thin dark lines across the picture, like an old arcade screen.", "solo_lines", {{"OFF", 0}, {"LIGHT", 2}, {"NORMAL", 1}, {"STRONG", 3}});
        pick("PIXELS", "Sharp dots, dots all exactly the same size (smaller picture), or soft ones.", "display_scaling", {{"SHARP", 0}, {"SAME SIZE", 1}, {"SMOOTH", 2}});
        // (what is beside a picture narrower than the screen: the blurred game, or a pattern)
        static constexpr const char *kBeside[] = {"BLACK", "BLURRED GAME", "WHITE", "DUSK", "CARBON", "NEON GRID", "METAL"};
        constexpr int kSides = static_cast<int>(std::size(kBeside));
        const int side = FeatureSetting("side_art") == 3 ? 1 : FeatureSetting("display_bezel") >= 2 && FeatureSetting("display_bezel") <= 6 ? FeatureSetting("display_bezel") : 0;
        Row s;
        s.label = "BESIDE 4:3", s.value = kBeside[side], s.help = "What fills the empty sides when fights are 4:3.";
        s.change = [side](int by) {
            const int next = (side + by + kSides) % kSides;
            SetFeatureValue("side_art", next == 1 ? 3 : 0), SetFeatureValue("display_bezel", next >= 2 ? next : 0);
        };
        rows.push_back(s);
        pick("BLUR", "How soft the blurred game beside a 4:3 fight is.", "side_art_blur", {{"LIGHT", 1}, {"MEDIUM", 0}, {"HEAVY", 2}});
        pick("STAGE", "Make the stage darker, so the fighters stand out.", "solo_dim", {{"FULL BRIGHTNESS", 0}, {"A LITTLE DARKER", 1}, {"DARK", 2}, {"BLACK", 3}});
        onOff("FRAMES PER SECOND", "A number in the corner. About 60 is full speed.", "solo_fps");
        break;
    }
    case Page::Colour:
        pick("LOOK", "Change the colors of the whole picture.", "solo_tint", {{"NORMAL", 0}, {"VIVID", 1}, {"SOFT", 2}, {"NO COLOR", 3}, {"OLD PHOTO", 4}, {"GREEN SCREEN", 5}, {"AMBER SCREEN", 6}});
        level("BRIGHTNESS", "How bright the picture is.", "solo_bright");
        level("CONTRAST", "How far apart light and dark are.", "solo_contrast");
        level("COLOR", "How strong the colors are.", "solo_vivid");
        level("WARMTH", "Left is bluer, right is more orange. Orange is easier on the eyes at night.", "solo_warm");
        pick("COLOR-BLIND HELP", "Moves the colors apart if you mix some of them up.", "solo_blind", {{"OFF", 0}, {"GREEN", 1}, {"RED", 2}, {"BLUE", 3}});
        break;
    case Page::FightScreen:
        pick("LIFE BARS", "In a wide picture: at its edges, closer together, or not shown at all.", "solo_bars", {{"AT THE EDGES", 0}, {"IN THE MIDDLE", 1}, {"HIDDEN", 2}});
        pick("SHOW THE REST IN", "Where everything below is shown.", "solo_shown", {{"PRACTICE ONLY", 0}, {"EVERY FIGHT", 1}});
        onOff("BUTTON PRESSES", "Every direction and button you press, and how long you hold it (60 is one second).", "input_display");
        onOff("DAMAGE", "How much each combo took.", "damage_readout");
        onOff("HIT BOXES", "Red hits, blue can be hit.", "hit_boxes");
        onOff("STUN", "How close each fighter is to getting dizzy.", "stun_readout");
        onOff("PARRY TIMING", "Whether your parry was too early or too late.", "parry_readout");
        onOff("MOVE TIMELINE", "A bar that shows each part of a move: starting, hitting, recovering.", "frame_meter");
        break;
    case Page::Sound: {
        pick("FIGHT MUSIC", "The song in fights: the stage's own, or always the same one.", "fight_music",
             {{"ORIGINAL", 0}, {"ALEX AND KEN", 1}, {"NECRO, TWELVE", 2}, {"HUGO", 3}, {"CHUN-LI", 4}, {"RYU", 5}, {"IBUKI", 6}, {"MAKOTO", 7}, {"AKUMA", 8}, {"ELENA", 9},
              {"ORO AND SEAN", 10}, {"DUDLEY", 11}, {"YUN AND YANG", 12}, {"REMY", 13}, {"URIEN", 14}, {"GILL", 15}, {"Q", 16}});
        pick("MENU MUSIC", "The song in the menus.", "solo_song", {{"SURPRISE ME", 0}, {"NEW YORK", 1}, {"DUDLEY", 2}, {"ELENA", 3}, {"MAKOTO", 4}, {"IBUKI", 5}});
        loud("FIGHT SOUNDS", "How loud hits, shouts and the announcer are.", "solo_effects");
        loud("MENU SOUNDS", "How loud the buttons in the menus are.", "solo_menu_sounds");
        pick("SPEAKERS", "Mono plays the same on both sides: for one speaker, or one ear.", "solo_mono", {{"STEREO", 0}, {"MONO", 1}});
        pick("SWITCHING AWAY", "What the game does when you go to another window.", "solo_away", {{"KEEPS GOING", 0}, {"GOES SILENT", 1}, {"PAUSES", 2}});
        break;
    }
    case Page::Tools: {
        pick("SPEED", "Practice slowly first, then speed up. Real fights stay as they are.", "solo_speed", {{"100%", 0}, {"90%", 1}, {"80%", 2}, {"70%", 3}, {"60%", 4}, {"50%", 5}, {"25%", 6}});
        onOff("REWIND", "Hold R, or the left trigger, to run practice backwards.", "rewind");
        onOff("SAVE A SPOT", "Press ] or hold the left shoulder to save. Backspace or a tap goes back to it.", "practice_point");
        pick("PARTNER PARRIES", "How often your partner parries your attacks.", "dummy_parry", {{"NEVER", 0}, {"HALF THE TIME", 6}, {"ALWAYS", 1}});
        onOff("PARTNER SHAKES STUN", "A dizzy partner fights to get out of it sooner.", "dummy_stun_mash");
        pick("PARTNER'S LEVEL", "How well your partner plays when it is set to fight back.", "dummy_level", {{"RISES", 0}, {"1", 1}, {"2", 2}, {"3", 3}, {"4", 4}, {"5", 5}, {"6", 6}, {"7", 7}, {"8", 8}});
        onOff("MOVE NUMBERS", "How fast each move is, and who can act first after it.", "frame_data");
        const int drill = FeatureSetting("red_parry_drill") ? 1 : FeatureSetting("hit_confirm_drill") ? 2 : 0;
        Row r;
        r.label = "DRILL", r.value = std::array{"NONE", "RED PARRY", "HIT CONFIRM"}[static_cast<size_t>(drill)];
        r.help = std::array{"Counts your tries at one skill.", "Block a hit, then parry the next one. It counts your tries.", "Your partner blocks at random. Go on with the combo only if you hit."}[static_cast<size_t>(drill)];
        r.change = [drill](int by) {
            const int next = (drill + by + 3) % 3;
            SetFeatureValue("red_parry_drill", next == 1), SetFeatureValue("hit_confirm_drill", next == 2);
        };
        rows.push_back(r);
        break;
    }
    case Page::Machine: {
        pick("DIFFICULTY", "How hard arcade opponents are. Changes the fight, from the next run.", "board_difficulty",
             {{"ORIGINAL", 0}, {"1 (EASIEST)", 1}, {"2", 2}, {"3", 3}, {"4", 4}, {"5", 5}, {"6", 6}, {"7", 7}, {"8 (HARDEST)", 8}});
        pick("DAMAGE", "How much every hit takes. Changes the fight, from the next run.", "board_damage", {{"ORIGINAL", 0}, {"1 (LEAST)", 1}, {"2", 2}, {"3", 3}, {"4 (MOST)", 4}});
        pick("CLOCK", "How fast the round's clock runs. Changes the fight, from the next run.", "board_timer", {{"ORIGINAL", 0}, {"1 (SLOWEST)", 1}, {"2", 2}, {"3", 3}, {"4 (FASTEST)", 4}});
        pick("ROUNDS", "How many rounds win a fight. From the next run.", "board_rounds_cpu", {{"ORIGINAL", 0}, {"WIN 1", 1}, {"WIN 2", 2}, {"WIN 3", 3}});
        const auto set = rows.back().change;
        rows.back().change = [set](int by) { // (sparring's too)
            set(by);
            SetFeatureValue("board_rounds_vs", FeatureSetting("board_rounds_cpu"));
        };
        pick("BONUS GAMES", "The car and the basketballs between arcade fights. From the next run.", "board_bonus", {{"ON", 0}, {"OFF", 2}});
        pick("CONTINUES", "Whether you can try again after losing in arcade. From the next run.", "board_continue", {{"ON", 0}, {"OFF", 2}});
        break;
    }
    case Page::Fun: {
        // (nothing here, or anywhere, makes a fight easier: the user, 2026-12-30. The board's own switches are the original's)
        onOff("RIVAL'S BAR ALWAYS FULL", "Your opponent can use super arts all the time. Harder. Changes the fight.", "full_gauge_2");
        onOff("RIVAL NEVER DIZZY", "Your opponent can not be stunned. Harder. Changes the fight.", "no_stun_2");
        onOff("ONE HIT WINS", "Any hit ends the round, for both of you. Changes the fight.", "one_hit");
        onOff("NO CLOCK", "The clock stands still. Changes the fight.", "infinite_time");
        pick("FIGHT SPEED", "How fast fights go. Your timing will not be the same as in the arcade.", "solo_tempo",
             {{"NORMAL", 0}, {"A LITTLE FASTER", 3}, {"FAST", 4}, {"VERY FAST", 5}});
        break;
    }
    case Page::Buttons:
    case Page::Directions: {
        static constexpr const char *kAttacks[] = {"LIGHT PUNCH", "MEDIUM PUNCH", "HEAVY PUNCH", "LIGHT KICK", "MEDIUM KICK", "HEAVY KICK", "UP", "DOWN", "LEFT", "RIGHT"};
        const bool ways = page == Page::Directions;
        for (int i = ways ? 6 : 0; i < (ways ? 10 : 6); i++) {
            act(kAttacks[i], m_asking == i ? "Now press the one you want for it. Start (or Esc on a keyboard) leaves it as it was." : "Choose it, then press the key or button you want for it.", Do::None);
            rows.back().asks = i, rows.back().value = m_asking == i ? "PRESS IT" : buttonName ? buttonName(i) : "";
        }
        break;
    }
    case Page::Pause:
        act("RESUME", "Back to the fight.", Do::Close);
        if (trial) {
            act("SHOW ME", "Watch it done once. Then it is your turn.", Do::TrialShow);
            trials(false);
            rows.back().act = Do::Trial;
        }
        go("MOVE LIST", "Your fighter's special moves and how to do them.", Page::Moves);
        if (trial) {
            go("OPTIONS", "Sound, buttons and screen.", Page::Options);
            act("MAIN MENU", "Stop playing and go back to the main menu.", Do::Title);
            break;
        }
        if (training) {
            go("PARTNER AND DISPLAY", "What your partner does, and what is shown on the screen.", Page::Partner);
            go("RECORDING", "Play your partner yourself, then practice against what you did.", Page::Recording);
            pick("START OVER", "Press a button to start over. Left and right choose where.", "restart_at",
                 {{"MIDDLE", 0}, {"LEFT CORNER", 2}, {"RIGHT CORNER", 3}, {"SIDES SWAPPED", 1}});
            rows.back().act = Do::StartOver;
        } else {
            act("RESTART MATCH", "This match again, from round 1.", Do::Restart);
        }
        act("CHARACTER SELECT", training || sparring ? "Choose two fighters again." : "Start a new arcade run with another fighter.", Do::Select, !training);
        go("OPTIONS", "Sound, buttons and screen.", Page::Options);
        act("MAIN MENU", "Stop playing and go back to the main menu.", Do::Title, !training);
        break;
    case Page::Partner: {
        // (what the partner does: one feature each, only one on at a time)
        static constexpr std::pair<const char *, const char *> kDoes[] = {{"NOTHING", ""}, {"STAND", "dummy_stand"}, {"CROUCH", "dummy_crouch"}, {"JUMP", "dummy_jump"}, {"JUMP HIGH", "dummy_super_jump"}, {"FIGHT BACK", "dummy_computer"}};
        int at = 0;
        for (int i = 1; i < static_cast<int>(std::size(kDoes)); i++) {
            at = FeatureSetting(kDoes[i].second) ? i : at;
        }
        Row r;
        const bool plays = FeatureSetting("dummy_replay") || FeatureSetting("dummy_replay_any");
        r.label = "PARTNER", r.value = plays ? "YOUR RECORDING" : kDoes[at].first, r.help = "What your partner does.";
        r.change = [at](int by) {
            SetFeatureValue("dummy_replay", 0), SetFeatureValue("dummy_replay_any", 0);
            const int n = static_cast<int>(std::size(kDoes)), next = (at + by + n) % n;
            for (int i = 1; i < n; i++) {
                if (i != next && FeatureSetting(kDoes[i].second)) {
                    SetFeatureValue(kDoes[i].second, 0);
                }
            }
            if (next) {
                SetFeatureValue(kDoes[next].second, 1);
            }
        };
        rows.push_back(r);
        pick("BLOCKING", "Whether your partner blocks your attacks.", "dummy_guard", {{"NEVER", 0}, {"ALWAYS", 1}, {"AFTER A HIT", 2}, {"SOMETIMES", 3}});
        { // (never, after so many blocked, or after one, half the time: two features)
            const int on = FeatureSetting("dummy_guard_action"), hits = std::clamp(FeatureSetting("dummy_red_after"), 0, 7), now = on == 0 ? 0 : on == 2 ? 9 : 1 + hits;
            Row red;
            red.label = "RED PARRIES", red.help = "Whether your partner blocks, then parries the hit after that.";
            red.value = now == 0 ? "NEVER" : now == 9 ? "SOMETIMES" : now == 1 ? "AFTER 1 BLOCK" : "AFTER " + std::to_string(now) + " BLOCKS";
            red.change = [now](int by) {
                const int next = (now + by + 10) % 10;
                SetFeatureValue("dummy_guard_action", next == 0 ? 0 : next == 9 ? 2 : 1), SetFeatureValue("dummy_red_after", next >= 1 && next <= 8 ? next - 1 : 0);
            };
            rows.push_back(red);
        }
        pick("GETS UP", "How your partner gets up after being knocked down.", "dummy_getup", {{"SLOWLY", 0}, {"QUICKLY", 1}, {"EITHER WAY", 2}});
        pick("THROW ESCAPES", "How often your partner breaks out of your throws.", "dummy_tech", {{"NEVER", 0}, {"HALF THE TIME", 6}, {"ALWAYS", 1}});
        go("ANSWERS", "What your partner does right after blocking or being hit.", Page::Answers);
        go("HEALTH AND SUPER", "How much health and super you both have, and stun.", Page::Levels);
        go("ON THE SCREEN", "Damage, button presses, hit boxes, parry timing and more.", Page::Screen);
        break;
    }
    case Page::Answers: {
        pick("WHEN", "Your partner answers as soon as it can move again. Being thrown or knocked down counts as a hit.", "dummy_reversal",
             {{"NEVER", 0}, {"AFTER BLOCKING", 1}, {"AFTER A HIT", 2}, {"AFTER BOTH", 3}});
        std::vector<std::pair<std::string, int>> can = {{"YOUR RECORDING", 0}};
        for (int n = 1; n <= 22 && g_solo.answerName; n++) { // (this fighter's: solo_answers.cpp)
            if (std::string name = g_solo.answerName(n); !name.empty()) {
                can.emplace_back(std::move(name), n);
            }
        }
        size_t at = 0;
        for (size_t n = 0; n < can.size(); n++) {
            at = can[n].second == FeatureSetting("dummy_answer") ? n : at;
        }
        Row r;
        r.label = "WITH", r.value = can[at].first, r.help = at ? "It comes out as soon as your partner can move. A super needs a super bar." : "What you recorded in the slot you chose.";
        r.change = [can, at](int by) { SetFeatureValue("dummy_answer", can[(at + can.size() + static_cast<size_t>(by + 1) - 1) % can.size()].second); };
        rows.push_back(r);
        pick("STRENGTH", "Which button it uses for a special move. EX needs some of the super bar.", "dummy_answer_strength", {{"HEAVY", 0}, {"MEDIUM", 2}, {"LIGHT", 1}, {"EX", 3}});
        pick("HOW SOON", "At once, or a little later, so you have to wait for it. 60 steps are one second.", "dummy_answer_wait", {{"AT ONCE", 0}, {"5 STEPS LATER", 1}, {"10 STEPS LATER", 2}, {"20 STEPS LATER", 3}, {"IT CHANGES", 4}});
        pick("HOW OFTEN", "Sometimes: half the time, so you have to watch for it.", "dummy_reversal_random", {{"EVERY TIME", 0}, {"SOMETIMES", 1}});
        break;
    }
    case Page::Screen: { // (practice's own: what a fight has too is on Options' page)
        onOff("BUTTON PRESSES", "Every direction and button you press, and how long you hold it (60 is one second).", "input_display");
        onOff("DAMAGE", "How much each combo took.", "damage_readout");
        onOff("HIT DETAILS", "How your partner blocked, and how long until they land when they are in the air (60 is one second).", "hit_details");
        Row r;
        const int at = (FeatureSetting("hit_boxes") ? 1 : 0) + (FeatureSetting("reach_line") ? 2 : 0);
        r.label = "HIT BOXES", r.value = std::array{"OFF", "ON", "REACH ONLY", "BOTH"}[static_cast<size_t>(at)];
        r.help = std::array{"Red hits, blue can be hit. Reach shows how far your attack goes.", "Red hits, blue can be hit.", "How far your attack goes, and how much it missed by.", "The boxes, and how far your attack goes."}[static_cast<size_t>(at)];
        r.change = [at](int by) {
            const int next = (at + by + 4) % 4;
            SetFeatureValue("hit_boxes", next & 1), SetFeatureValue("reach_line", next >> 1);
        };
        rows.push_back(r);
        { // (two features)
            const int now = FeatureSetting("bar_numbers") ? 2 : FeatureSetting("stun_readout") ? 1 : 0;
            Row n;
            n.label = "NUMBERS", n.value = std::array{"OFF", "STUN", "ALL"}[static_cast<size_t>(now)];
            n.help = "Health, super and stun as numbers. A full stun bar makes a fighter dizzy.";
            n.change = [now](int by) {
                const int next = (now + by + 3) % 3;
                SetFeatureValue("stun_readout", next > 0), SetFeatureValue("bar_numbers", next == 2);
            };
            rows.push_back(n);
        }
        onOff("CHARGE", "How long you have held back or down for a charge move. Green is ready. Chun-Li's kick presses too.", "charge_readout");
        onOff("PARRY TIMING", "Whether your parry was too early or too late.", "parry_readout");
        onOff("MOVE TIMELINE", "A bar that shows each part of a move: starting, hitting, recovering.", "frame_meter");
        break;
    }
    case Page::Levels: {
        onOff("HEALTH REFILLS", "Health fills up again after each combo.", "health_refill");
        pick("YOUR HEALTH", "Where your health stays.", "practice_life", {{"FULL", 0}, {"HALF", 1}, {"A QUARTER", 2}});
        pick("PARTNER'S HEALTH", "Where your partner's health stays.", "practice_life_2", {{"FULL", 0}, {"HALF", 1}, {"A QUARTER", 2}});
        const auto bars = [&](const char *label, const char *help, const char *feature) {
            pick(label, help, feature, {{"AS IN A FIGHT", 0}, {"EMPTY", 1}, {"ONE BAR", 2}, {"TWO BARS", 3}, {"ALWAYS FULL", 4}});
            if (FeatureSetting("gauge_refill")) { // (from before each had its own)
                rows.back().value = "ALWAYS FULL";
                rows.back().change = [](int by) {
                    SetFeatureValue("gauge_refill", 0);
                    SetFeatureValue("practice_bars", by > 0 ? 0 : 3), SetFeatureValue("practice_bars_2", by > 0 ? 0 : 3);
                };
            }
        };
        bars("YOUR SUPER", "How much of your super bar you have.", "practice_bars");
        bars("PARTNER'S SUPER", "How much of the super bar your partner has.", "practice_bars_2");
        onOff("SUPER NEVER ENDS", "For supers that last a while, like Yun's Genei Jin.", "practice_art_time");
        pick("PARTNER'S STUN", "A stunned fighter can not move for a moment.", "practice_stun", {{"AS IN A FIGHT", 0}, {"NEVER", 1}, {"THE NEXT HIT", 2}});
        break;
    }
    case Page::Recording: {
        const auto length = [](int slot) {
            const size_t frames = g_solo.recorded ? g_solo.recorded(slot) : 0;
            char text[24];
            snprintf(text, sizeof(text), frames ? "%d: %.1f SEC" : "%d: EMPTY", slot + 1, static_cast<double>(frames) / 60);
            return std::string(text);
        };
        const int slot = std::clamp(FeatureSetting("dummy_slot"), 0, 7);
        const bool some = g_solo.recorded && g_solo.recorded(slot);
        act(some ? "RECORD AGAIN" : "RECORD", "You control your partner. It starts after 3 seconds. Pause when you are done, 20 seconds at most.", Do::Record);
        Row which;
        which.label = "SLOT", which.value = length(slot), which.help = "You can keep eight recordings.";
        which.change = [slot](int by) { SetFeatureValue("dummy_slot", (slot + by + 8) % 8); };
        rows.push_back(which);
        Row r;
        const int plays = FeatureSetting("dummy_replay_any") ? (FeatureSetting("dummy_replay_order") ? 3 : 2) : FeatureSetting("dummy_replay") ? 1 : 0;
        r.label = "PLAY IT", r.value = std::array{"NEVER", "OVER AND OVER", "ANY SLOT", "IN ORDER"}[static_cast<size_t>(plays)];
        r.help = std::array{"Your partner does not play it by itself.", "Your partner does what you recorded, again and again.", "Each time one of your recordings, so you do not know what is coming.", "All your recordings, one after the other."}[static_cast<size_t>(plays)];
        r.change = [plays](int by) {
            const int next = (plays + by + 4) % 4;
            SetFeatureValue("dummy_replay", next == 1), SetFeatureValue("dummy_replay_any", next >= 2), SetFeatureValue("dummy_replay_order", next == 3);
        };
        rows.push_back(r);
        pick("BEGINS", "At your first press, or with the waiting before it too.", "dummy_replay_start", {{"FIRST PRESS", 0}, {"AS RECORDED", 1}});
        pick("WAITS", "How long before it plays again.", "dummy_replay_wait", {{"1 SECOND", 0}, {"NOT AT ALL", 1}, {"3 SECONDS", 2}, {"IT CHANGES", 3}});
        pick("THIS SLOT", "How often this slot comes up when any slot can.", "dummy_often_" + std::to_string(slot + 1), {{"AS THE OTHERS", 0}, {"TWICE AS OFTEN", 1}, {"FOUR TIMES", 2}, {"NEVER", 3}});
        act("CLEAR THIS SLOT", some ? "Empties the slot you chose." : "The slot you chose is empty.", Do::ClearSlot);
        break;
    }
    case Page::Again:
        act("REMATCH", "The same two fighters again.", Do::Restart);
        act("CHARACTER SELECT", "Choose two fighters again.", Do::Select);
        opponent();
        act("MAIN MENU", "Stop playing and go back to the main menu.", Do::Title);
        break;
    case Page::Continue:
        act("CONTINUE", "Fight the same opponent again. You can change your fighter first.", Do::GoOn);
        act("MAIN MENU", "End this run and go back to the main menu.", Do::Title);
        break;
    case Page::Confirm:
        act("NO", "Go back.", Do::None);
        act("YES", m_asked == Do::Quit ? "Close the game." : "This fight ends here.", m_asked);
        break;
    case Page::Moves: break;
    }
    return rows;
}

// ---- The pages over a fight: their time ----
bool SoloMenu::Still() { // (something is on its way: nothing is pressed faster than it moves)
    Over &o = m_over;
    const Page page = m_stack.back().page;
    if (o.shown == 0) {
        o.shown = o.pageAt = m_ticks, o.page = page, o.from = -140;
    } else if (page != o.page || m_stack.size() != o.deep) {
        const double k = 1 - std::min(1.0, static_cast<double>(m_ticks - o.pageAt) / 14);
        o.from = o.wide + (o.from - o.wide) * k * k * k;
        o.pageAt = m_ticks, o.page = page, o.movedAt = o.nudgedAt = o.turnedAt = 0;
    }
    o.deep = m_stack.size();
    bool values = false, roomy = false;
    for (const Row &row : Rows(page)) {
        values |= !row.value.empty();
        roomy |= row.label.size() > 16 && !row.value.empty();
    }
    o.wide = page == Page::Again ? 252 : ui::Overlaid::Wide(page == Page::Moves, values, roomy); // (the winner's face stays seen)
    if (m_stack.front().page == Page::Pause) { // (nothing moves there, so nothing is waited for: the user, 2026-12-30, "no animation in the pause menus")
        return false;
    }
    return m_ticks < o.pageAt + 14 || m_ticks < o.movedAt + 6 || m_ticks < o.nudgedAt + 6 || m_ticks < o.turnedAt + 14;
}
void SoloMenu::Go(Page page) {
    m_stack.push_back({page});
    m_blip = Blip::Choose;
    m_dirty = true;
}
void SoloMenu::Back() {
    m_blip = Blip::Back;
    m_dirty = true;
    if (m_stack.size() > 1 && !m_direct) {
        m_stack.pop_back();
    } else if (m_stack.front().page == Page::Main) { // (out of the main menu is out of the game: asked first)
        m_asked = Do::Quit;
        m_stack.push_back({Page::Confirm});
    } else if (m_stack.front().page == Page::Pause) {
        m_pending = Do::Close;
    } else {
        m_blip = Blip::None; // (nowhere to go back to)
    }
}

void SoloMenu::Start() {
    if (IsOpen() && m_stack.front().page == Page::Pause) {
        m_blip = Blip::Back;
        m_pending = Do::Close;
    } else {
        Press(recomp::kMenuConfirm);
    }
}

void SoloMenu::Moves() {
    if (m_pending != Do::None || OnTitle()) {
        return;
    }
    if (!IsOpen()) {
        Open(Page::Pause);
        Go(Page::Moves);
        m_direct = true;
    } else if (m_stack.back().page == Page::Moves) {
        Back();
    } else {
        Go(Page::Moves);
    }
}

// ---- The main menu and its pages (solo_ui.h) ----
void SoloMenu::Clock() {
    static const bool film = getenv("SOLO_FILM") != nullptr; // (filming: a tick each pass, however long it takes)
    static const auto start = std::chrono::steady_clock::now();
    m_ticks = film ? m_ticks + 1 : 1 + static_cast<uint64_t>(std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() * 60);
}
SoloMenu::Do SoloMenu::Step() {
    if (IsOpen() && OnTitle()) {
        Clock();
        m_dirty = m_show.Tick(m_ticks) || m_dirty;
        if (m_next && !m_show.Busy()) {
            PressTitle(m_next);
        }
        if (m_wasFull != fullScreen) {
            m_wasFull = fullScreen;
            Show();
        }
        if (m_later != Do::None && m_ticks >= m_laterAt) {
            m_pending = m_later;
            m_later = Do::None;
        }
    }
    if (IsOpen() && !OnTitle()) {
        if (m_blip != Blip::None) { // (the main menu's own sounds here too: the user, 2026-12-28)
            m_show.Say(m_blip == Blip::Move ? ui::Sound::Move : m_blip == Blip::Back ? ui::Sound::Back : ui::Sound::Choose);
            m_blip = Blip::None;
        }
        Clock();
        Still();
        m_dirty = m_dirty || m_ticks < m_over.pageAt + 44 || m_ticks < m_over.movedAt + 10 || m_ticks < m_over.nudgedAt + 10 || m_ticks < m_over.turnedAt + 30;
        if (m_next && !Still()) {
            Press(std::exchange(m_next, 0));
        }
    }
    const Do what = m_pending;
    m_pending = Do::None;
    return what;
}
void SoloMenu::Asked(bool given) {
    m_asking = -1;
    m_dirty = true;
    if (OnTitle()) {
        m_show.Say(given ? ui::Sound::Change : ui::Sound::Back);
        Show();
    } else {
        m_blip = given ? Blip::Choose : Blip::Back;
    }
}
void SoloMenu::Later(Do what, int ticks) {
    m_later = m_ahead = what;
    m_laterAt = m_ticks + static_cast<uint64_t>(ticks);
}
void SoloMenu::Show() {
    using To = ui::Show::Page;
    const Place &place = m_stack.back();
    const std::vector<Row> rows = Rows(place.page);
    if (place.page != m_shown) {
        const int from = m_stack.size() > 1 ? m_stack[m_stack.size() - 2].row : -1;
        switch (place.page) {
        case Page::Main: m_show.Go(To::Main); break;
        case Page::Tour:
            if (m_shown == Page::Maps) {
                m_show.ShutMaps();
            } else {
                m_show.Go(To::Tour, from);
            }
            break;
        case Page::Maps: m_show.OpenMaps(); break;
        case Page::Training: m_show.Go(To::Training, from); break;
        case Page::Sparring: m_show.Go(To::Sparring, from); break;
        case Page::Practice: m_show.Go(To::Practice, from); break;
        case Page::Trials: m_show.Go(To::Trials, from); break;
        case Page::Options: m_show.Go(To::Options, from); break;
        case Page::Buttons: m_show.Go(To::Buttons, from); break;
        case Page::Directions: m_show.Go(To::Directions, from); break;
        case Page::Advanced: m_show.Go(To::Advanced, from); break;
        case Page::Picture: m_show.Go(To::Picture, from); break;
        case Page::Colour: m_show.Go(To::Colour, from); break;
        case Page::FightScreen: m_show.Go(To::FightScreen, from); break;
        case Page::Sound: m_show.Go(To::Sound, from); break;
        case Page::Tools: m_show.Go(To::Tools, from); break;
        case Page::Machine: m_show.Go(To::Machine, from); break;
        case Page::Fun: m_show.Go(To::Fun, from); break;
        default: m_show.Go(To::Quit); break;
        }
        m_shown = place.page;
    }
    std::vector<ui::Line> lines;
    for (const Row &row : rows) {
        lines.push_back({row.label, row.help, row.value, static_cast<bool>(row.change), row.level, row.letters, row.at, row.stage});
    }
    m_show.Rows(std::move(lines), place.row);
}
void SoloMenu::PressTitle(unsigned buttons) {
    if (m_later != Do::None || m_show.Arriving()) {
        return;
    }
    if (m_show.Busy()) {
        m_next = buttons;
        return;
    }
    m_next = 0;
    Place &place = m_stack.back();
    const int across = buttons & recomp::kMenuLeft ? -1 : buttons & recomp::kMenuRight ? 1 : 0, down = buttons & recomp::kMenuUp ? -1 : buttons & recomp::kMenuDown ? 1 : 0;
    if (buttons & recomp::kMenuBack) {
        Back();
    } else if (place.page == Page::Tour) {
        if (buttons & recomp::kMenuConfirm) {
            Go(Page::Maps);
        } else if (across || down) {
            m_show.Turn(across, across ? 0 : down);
        }
    } else if (place.page == Page::Maps) {
        if (buttons & recomp::kMenuConfirm) { // (a sparring match there, with the opponent as set in Training)
            SetFeatureValue("solo_stage", m_show.Stage());
            cps3recomp::g_solo.touring = true;
            m_show.Leave();
            Later(Do::Sparring, ui::Show::kLeaves);
            m_show.Say(ui::Sound::Start);
        } else if (across || down) {
            m_show.Slide(across ? across : down);
        }
    } else {
        const std::vector<Row> rows = Rows(place.page);
        const int n = static_cast<int>(rows.size());
        const Row &row = rows[static_cast<size_t>(std::clamp(place.row, 0, n - 1))];
        if (down) {
            place.row = (place.row + down + n) % n;
            m_show.Say(ui::Sound::Move);
        } else if (row.change) {
            row.change(across ? across : 1);
            m_show.Nudge(across ? across : 1);
            m_show.Say(ui::Sound::Change);
        } else if (!(buttons & recomp::kMenuConfirm)) {
            return;
        } else if (row.goes) {
            const bool main = place.page == Page::Main;
            Go(row.page);
            if (main) {
                m_blip = Blip::None;
                m_show.Say(ui::Sound::Enter);
            }
        } else if (row.ask) {
            m_asked = row.act;
            Go(Page::Confirm);
        } else if (row.act == Do::Arcade) {
            cps3recomp::g_solo.touring = false;
            m_show.Go(ui::Show::Page::Arcade, place.row);
            Later(Do::Arcade, 60);
            m_show.Say(ui::Sound::Enter);
            return;
        } else if (row.asks >= 0) {
            m_asking = row.asks;
            m_show.Say(ui::Sound::Choose);
        } else if (row.act == Do::FullScreen) {
            m_pending = row.act;
            m_show.Say(ui::Sound::Choose);
        } else if (row.act != Do::None) {
            cps3recomp::g_solo.touring &= row.act != Do::Sparring && row.act != Do::Training && row.act != Do::Trial;
            m_show.Fire();
            Later(row.act, 24);
            m_show.Say(ui::Sound::Start);
        } else {
            Back();
        }
    }
    if (m_blip != Blip::None) { // (Go's and Back's)
        m_show.Say(m_blip == Blip::Back ? ui::Sound::Back : ui::Sound::Choose);
        m_blip = Blip::None;
    }
    Show();
}

void SoloMenu::Press(unsigned buttons) {
    if (!IsOpen() || m_pending != Do::None || !buttons) {
        return;
    }
    if (OnTitle()) {
        m_dirty = true;
        PressTitle(buttons);
        return;
    }
    if (Still() && !(buttons & recomp::kMenuBack)) { // (one press waits for the step before it; none for a page coming in. Back always goes)
        m_next = m_ticks >= m_over.pageAt + 14 ? buttons : 0;
        return;
    }
    m_dirty = true;
    m_next = 0;
    Place &place = m_stack.back();
    const int by = buttons & (recomp::kMenuLeft | recomp::kMenuUp) ? -1 : 1;
    if (buttons & recomp::kMenuBack) {
        Back();
        return;
    }
    if (place.page == Page::Moves) {
        if (buttons & recomp::kMenuConfirm) {
            Back();
            return;
        }
        const int n = static_cast<int>(std::size(kSoloCharacters));
        m_moves = (m_moves + by + n) % n;
        m_over.turnedAt = m_ticks;
        m_blip = Blip::Move;
        return;
    }
    const std::vector<Row> rows = Rows(place.page);
    const int n = static_cast<int>(rows.size());
    if (buttons & (recomp::kMenuUp | recomp::kMenuDown)) {
        place.row = (place.row + by + n) % n;
        m_over.movedAt = m_ticks;
        m_blip = Blip::Move;
        return;
    }
    const Row &row = rows[static_cast<size_t>(std::clamp(place.row, 0, n - 1))];
    if (row.change && !((buttons & recomp::kMenuConfirm) && row.act != Do::None)) { // (START OVER has both: left and right choose where)
        row.change(by);
        m_over.nudgedAt = m_ticks, m_over.way = by;
        m_show.Say(ui::Sound::Change);
    } else if (!(buttons & recomp::kMenuConfirm)) {
        return;
    } else if (row.goes) {
        Go(row.page);
    } else if (row.ask) {
        m_asked = row.act;
        Go(Page::Confirm);
    } else if (row.asks >= 0) {
        m_asking = row.asks;
        m_blip = Blip::Choose;
    } else if (row.act != Do::None) {
        m_pending = row.act;
        m_show.Say(row.act == Do::Close ? ui::Sound::Back : row.act == Do::FullScreen ? ui::Sound::Choose : ui::Sound::Start);
    } else {
        Back();
    }
}

void SoloMenu::Draw(uint32_t *pixels, int width, int height) const {
    if (!IsOpen()) {
        return;
    }
    if (OnTitle()) {
        m_show.Draw(pixels, width, height);
        return;
    }
    const Place place = m_stack.back();
    const Over &over = m_over;
    const auto since = [&](uint64_t t) { return over.shown == 0 ? 0.0 : t == 0 ? 99.0 : static_cast<double>(m_ticks - t); };
    ui::Overlaid o;
    o.title = TitleOf(place.page), o.at = place.row, o.way = over.way, o.from = over.from, o.wide = over.wide;
    o.full = m_stack.front().page == Page::Pause;
    o.shown = since(over.shown), o.page = since(over.pageAt), o.moved = since(over.movedAt), o.nudged = since(over.nudgedAt), o.turned = since(over.turnedAt);
    if (o.full) {
        o.shown = o.page = o.moved = o.nudged = o.turned = 99;
    }
    if (place.page == Page::Moves) {
        const SoloCharacter &who = kSoloCharacters[m_moves];
        int y = 47;
        const auto add = [&](const std::string &name, const std::string &input, bool head) {
            if (!name.empty()) {
                o.moves.push_back({name, input, y, head});
                y += head ? 13 : 15;
            }
        };
        add("SUPER ARTS: YOU HAVE THE ONE YOU PICKED", "", true);
        for (const SoloMove &move : who.supers) {
            add(move.name ? move.name : "", move.input ? move.input : "", false);
        }
        y += 2;
        add("SPECIAL MOVES: ANY TIME", "", true);
        for (const SoloMove &move : who.moves) {
            add(move.name ? move.name : "", move.input ? move.input : "", false);
        }
        o.fighter = who.key;
        o.input = [](uint32_t *px, int x, int at, const std::string &input) { Input(Paper{px, ui::kWide, ui::kHigh}, x, at + 1, input); };
        o.help = "P is any punch, K any kick. Facing left? Swap left and right.\nLeft and right on the stick show another fighter.";
    } else {
        for (const Row &row : Rows(place.page)) {
            o.rows.push_back({row.label, row.help, row.value, static_cast<bool>(row.change), row.level, row.letters, row.at, row.stage});
        }
        if (m_stack.size() == 1) {
            o.result = m_result;
        }
        if (place.page == Page::Again && g_solo.sparringWords) {
            o.words = g_solo.sparringWords();
        }
        if (place.row < static_cast<int>(o.rows.size())) {
            o.help = o.rows[static_cast<size_t>(place.row)].help;
        }
    }
    ui::DrawOverlaid(o, pixels, width, height);
}

std::vector<int16_t> SoloMenu::Sound(Blip blip, const uint8_t *samples, size_t size) {
    // The game's own two sounds of its character select, read from the player's game as they are asked for: moving on the
    // faces (its sound 97) and choosing one (99), where they are in the sound chip's samples (measured 2026-12-25), here at
    // other pitches and quieter. The pitch: 1280/4096 is as the game plays them
    struct Clip {
        uint32_t start, end;
        double pitch, volume;
    };
    static constexpr uint32_t kMove[2] = {0x20FC8A, 0x211824}, kChoose[2] = {0x211826, 0x212B8C};
    const Clip clip = blip == Blip::Move     ? Clip{kMove[0], kMove[1], 1.19, 0.12}
                      : blip == Blip::Choose ? Clip{kChoose[0], kChoose[1], 1.12, 0.20}
                                             : Clip{kChoose[0], kChoose[1], 0.75, 0.16};
    std::vector<int16_t> out;
    if (blip == Blip::None || !samples || clip.end > size) {
        return out;
    }
    std::vector<double> dry;
    const double step = clip.pitch * 1280 / 4096, length = clip.end - clip.start;
    for (double at = 0; at + 1 < length; at += step) {
        const uint32_t place = clip.start + static_cast<uint32_t>(at);
        const auto one = [&](uint32_t n) { return static_cast<double>(static_cast<int8_t>(samples[n ^ 1])); }; // (each pair's bytes swapped)
        const double between = at - std::floor(at), here = one(place) * (1 - between) + one(std::min(place + 1, clip.end - 1)) * between;
        dry.push_back(here * 256 * clip.volume);
    }
    // A small room around it: soft, duller echoes, not the same ones at the left and the right, gone in a quarter of a second
    struct Echo {
        double at, level; // (seconds)
    };
    static constexpr Echo kRoom[2][4] = {{{0.031, 0.20}, {0.067, 0.15}, {0.113, 0.10}, {0.179, 0.06}}, {{0.041, 0.20}, {0.079, 0.14}, {0.131, 0.09}, {0.197, 0.05}}};
    constexpr double kRate = 42954545.0 / 3 / 384; // (the sound chip's)
    std::vector<double> dull(dry.size()); // (what the walls give back: the highs lost)
    double low = 0;
    for (size_t i = 0; i < dry.size(); i++) {
        dull[i] = low += (dry[i] - low) * 0.30;
    }
    const size_t frames = dry.size() + static_cast<size_t>(0.2 * kRate);
    out.reserve(frames * 2);
    for (size_t i = 0; i < frames; i++) {
        for (const auto &side : kRoom) {
            double sum = i < dry.size() ? dry[i] : 0;
            for (const Echo &echo : side) {
                const size_t late = static_cast<size_t>(echo.at * kRate);
                sum += i >= late && i - late < dull.size() ? dull[i - late] * echo.level : 0;
            }
            out.push_back(static_cast<int16_t>(std::clamp(sum, -32767.0, 32767.0)));
        }
    }
    return out;
}

} // namespace port
