// SPDX-License-Identifier: GPL-3.0-only
// solo: the menus (solo_menu.h), and character select, drawn the same plain way
#include "solo_menu.h"
#include "solo_signs.h"

#include "../recomp-common/menu.h"
#include "../runtime/game.h"
#include "../runtime/solo_look.h"
#include "../runtime/solo_tour.h"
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
int Input(const Paper &p, int x, int y, const std::string &input, bool dark = false) {
    const uint32_t inked = dark ? 0xFFE0EAEE : kInk, greyed = dark ? 0xFFA0A9AC : kGrey;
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
            say("hold", greyed);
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
                    Arrow(p, x, y, dx, dy, inked);
                    x += 11;
                }
                x += 3;
            }
            i += times - 1;
            if (then) {
                say("then", greyed);
            }
        } else if (word == "P" || word == "K" || word == "PPP" || word == "KKK") {
            x = Button(p, x, y, word[0], static_cast<int>(word.size())) + 3;
        } else if (word == "360" || word == "720") {
            say(word == "360" ? "full circle" : "two full circles", inked);
        } else if (word != "+") {
            say(word, greyed);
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

void SoloMenu::OpenGlobe() {
    Open(Page::Main);
    m_stack.front().row = 0;
    m_show.Begin(std::clamp(g_solo.tourFight, 0, cps3recomp::kTourFights - 1));
    Go(Page::Tour);
    m_blip = Blip::None;
    Show();
}
void SoloMenu::Open(Page page) {
    m_tourAt = m_tourMoved = m_tourFired = 0, m_tourHeard = 0;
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
        m_stack.front().row = next != FeatureSetting("solo_trial") ? 1 : 0;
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

// Pages side by side, all their names at the top: practice's pause menu, and Options (nothing nested, the user, 2026-12-30)
struct Group {
    const char *name;
    SoloMenu::Page page;
};
constexpr Group kPractising[] = {{"MAIN", SoloMenu::Page::Practising}, {"PARTNER", SoloMenu::Page::Partner}, {"REPLY", SoloMenu::Page::Answers}, {"RECORD", SoloMenu::Page::Recording},
                                 {"HEALTH", SoloMenu::Page::Levels}, {"SHOW", SoloMenu::Page::Screen}};
constexpr Group kOptions[] = {{"SCREEN", SoloMenu::Page::Picture}, {"COLOR", SoloMenu::Page::Colour}, {"SOUND", SoloMenu::Page::Sound}, {"BUTTONS", SoloMenu::Page::Buttons},
                              {"ARCADE", SoloMenu::Page::Machine}, {"FUN", SoloMenu::Page::Fun}};
constexpr int kGroups = 6; // (each)
const Group *GroupsOf(SoloMenu::Page page) {
    const bool practising = page == SoloMenu::Page::Pause && cps3recomp::TheGame().inTraining && cps3recomp::TheGame().inTraining() && !(g_solo.trialOn && g_solo.trialOn());
    return page == SoloMenu::Page::Options ? kOptions : practising ? kPractising : nullptr;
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
        // (those of the two fighters chosen; in the menu each of the two can be changed: the first of theirs still to be cleared, of the same kind if there is one)
        const auto same = [now](const cps3recomp::SoloTrial &q) { return !strcmp(q.me, now.me) && !strcmp(q.against, now.against); };
        if (kinds) {
            std::vector<std::string> mine, theirs;
            for (int n = 0; at(n, one); n++) {
                if (std::find(mine.begin(), mine.end(), one.me) == mine.end()) {
                    mine.push_back(one.me);
                }
                if (!strcmp(one.me, now.me) && std::find(theirs.begin(), theirs.end(), one.against) == theirs.end()) {
                    theirs.push_back(one.against);
                }
            }
            const auto fighters = [&](const char *label, const char *help, const std::vector<std::string> &all, bool me) {
                Row who;
                who.label = label, who.value = NameOf(me ? now.me : now.against), who.help = help;
                who.change = [at, now, all, me](int by) {
                    const int many = static_cast<int>(all.size()), i = static_cast<int>(std::find(all.begin(), all.end(), me ? now.me : now.against) - all.begin());
                    const std::string to = all[static_cast<size_t>((i + by + many) % many)];
                    cps3recomp::SoloTrial q;
                    int best = -1, score = -1;
                    for (int n = 0; at(n, q); n++) {
                        if (to != (me ? q.me : q.against)) {
                            continue;
                        }
                        const int fits = 4 * !strcmp(me ? q.against : q.me, me ? now.against : now.me) + 2 * (q.kind == now.kind) + !q.cleared;
                        if (fits > score) {
                            score = fits, best = n;
                        }
                    }
                    SetFeatureValue("solo_trial", std::max(best, 0));
                };
                rows.push_back(who);
            };
            fighters("YOU", "The fighter you play.", mine, true);
            fighters("AGAINST", "Who you fight. The drills are what people really do with this fighter.", theirs, false);
            static constexpr const char *kKinds[][2] = {{"COMBOS", "Once the first hit lands, they can't block the rest."}, {"PARRIES", "Tap toward an attack just before it hits. It does nothing to you, and you can hit back."},
                                                        {"HIT CONFIRMS", "See whether you hit before you use your super."}, {"ANTI-AIRS", "Hit them out of the air when they jump at you."},
                                                        {"PUNISHES", "Block a slow move, then hit them before they can move again."}};
            int all = 0, done = 0;
            for (int n = 0; at(n, one); n++) {
                all += same(one) && one.kind == now.kind, done += same(one) && one.kind == now.kind && one.cleared;
            }
            Row r;
            r.label = "LEARN", r.value = kKinds[now.kind][0], r.help = kKinds[now.kind][1] + (" Cleared: " + std::to_string(done) + " of " + std::to_string(all) + ".");
            r.change = [at, now, same](int by) { // (the first of that kind still to be cleared)
                cps3recomp::SoloTrial q;
                int first = -1, open = -1;
                for (int kind = (now.kind + by + 5) % 5; first < 0; kind = (kind + by + 5) % 5) { // (one there is)
                    for (int n = 0; at(n, q); n++) {
                        first = first < 0 && same(q) && q.kind == kind ? n : first, open = open < 0 && same(q) && q.kind == kind && !q.cleared ? n : open;
                    }
                }
                SetFeatureValue("solo_trial", open >= 0 ? open : std::max(first, 0));
            };
            rows.push_back(r);
        }
        Row r;
        r.label = "DRILL", r.value = now.name, r.help = (now.cleared ? "Cleared. " : "") + std::string(now.help);
        r.change = [at, now, which, kinds, same](int by) {
            cps3recomp::SoloTrial q;
            int all = 0;
            for (; at(all, q); all++) {
            }
            int n = which;
            do {
                n = (n + by + all) % all;
            } while (at(n, q) && n != which && (!same(q) || (kinds && q.kind != now.kind)));
            SetFeatureValue("solo_trial", n);
        };
        rows.push_back(r);
    };
    const bool trial = g_solo.trialOn && g_solo.trialOn();
    const bool training = cps3recomp::TheGame().inTraining && cps3recomp::TheGame().inTraining();
    const bool sparring = g_solo.sparringOn && g_solo.sparringOn();
    if (const Group *groups = GroupsOf(page)) { // (first the names at the top, then the rows of the one shown)
        int &group = page == Page::Options ? m_optionGroup : m_group;
        Row names;
        names.label = groups[group].name, names.help = "Left and right: another page. Down: into this one.";
        names.change = [&group](int by) { group = (group + by + kGroups) % kGroups; };
        rows.push_back(names);
        for (Row &row : Rows(groups[group].page)) {
            rows.push_back(std::move(row));
        }
        return rows;
    }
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
        go("DRILLS", "Pick one thing to learn. Everything is set up for it.", Page::Trials);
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
    case Page::Options: break; // (its pages side by side: kOptions)
    case Page::Picture: {
        const Mix mix = MixNow();
        const int which = PresetOf(mix), count = static_cast<int>(std::size(kPresets));
        Row one;
        one.label = "PRESET", one.value = which < count ? kPresets[which].name : "YOUR OWN", one.help = which < count ? kPresets[which].help : "Your own mix. It is kept when you try a preset.";
        one.change = [at = which, count, mix](int by) {
            if (at == count) {
                KeepOwn(mix);
            }
            const Mix own = OwnMix();
            const int many = count + (own.empty() ? 0 : 1), next = ((at == count && own.empty() ? 0 : at) + by + many) % many;
            SetMix(next < count ? PresetMix(next) : own);
        };
        rows.push_back(one);
        Row r;
        const bool wide = FeatureSetting("solo_wide") == 1, fills = FeatureSetting("display_shape") == 2;
        const int at = fills ? 2 : wide ? 1 : 0;
        r.label = "SHAPE", r.value = std::array{"4:3", "WIDE", "STRETCHED"}[static_cast<size_t>(at)];
        r.help = std::array{"4:3, like the arcade screen.", "Everything fills a wide screen.", "Pulled to every edge of your screen, whatever its shape."}[static_cast<size_t>(at)];
        r.change = [at](int by) {
            const int next = (at + by + 3) % 3;
            SetFeatureValue("solo_wide", next >= 1), SetFeatureValue("display_shape", next == 2 ? 2 : 0);
        };
        rows.push_back(r);
        act("FULL SCREEN", "Fill the whole monitor, or play in a window.", Do::FullScreen);
        rows.back().value = fullScreen ? "ON" : "OFF";
        if (wide) {
            pick("LIFE BARS", "At the edges of the wide picture, closer together, or not shown.", "solo_bars", {{"AT THE EDGES", 0}, {"IN THE MIDDLE", 1}, {"HIDDEN", 2}});
        } else { // (what is beside a picture narrower than the screen: the blurred game, or a pattern)
            static constexpr const char *kBeside[] = {"BLACK", "BLURRED GAME", "WHITE", "DUSK", "CARBON", "NEON GRID", "METAL"};
            constexpr int kSides = static_cast<int>(std::size(kBeside));
            const int side = FeatureSetting("side_art") == 3 ? 1 : FeatureSetting("display_bezel") >= 2 && FeatureSetting("display_bezel") <= 6 ? FeatureSetting("display_bezel") : 0;
            Row s;
            s.label = "SIDES", s.value = kBeside[side], s.help = "What fills the empty sides of your screen.";
            s.change = [side](int by) {
                const int next = (side + by + kSides) % kSides;
                SetFeatureValue("side_art", next == 1 ? 3 : 0), SetFeatureValue("display_bezel", next >= 2 ? next : 0);
            };
            rows.push_back(s);
            if (side == 1) {
                pick("BLUR", "How soft the blurred sides are.", "side_art_blur", {{"LIGHT", 1}, {"MEDIUM", 0}, {"HEAVY", 2}});
            }
            if (FeatureSetting("solo_bars") == 2) { // (hidden: never without a way back)
                pick("LIFE BARS", "Hidden now.", "solo_bars", {{"SHOWN", 0}, {"HIDDEN", 2}});
            }
        }
        pick("SCANLINES", "Thin dark lines, like an old arcade screen.", "solo_lines", {{"OFF", 0}, {"LIGHT", 2}, {"NORMAL", 1}, {"STRONG", 3}});
        pick("PIXELS", "Sharp, all exactly the same size (a smaller picture), or soft.", "display_scaling", {{"SHARP", 0}, {"SAME SIZE", 1}, {"SMOOTH", 2}});
        pick("FIGHT INFO", "What you turned on in practice under SHOW: seen only there, or in every fight.", "solo_shown", {{"IN PRACTICE", 0}, {"EVERY FIGHT", 1}});
        onOff("SHOW FPS", "A number in the corner. About 60 is full speed.", "solo_fps");
        break;
    }
    case Page::Colour:
        pick("LOOK", "Changes the colors of the whole picture.", "solo_tint", {{"NORMAL", 0}, {"VIVID", 1}, {"SOFT", 2}, {"NO COLOR", 3}, {"OLD PHOTO", 4}, {"GREEN SCREEN", 5}, {"AMBER SCREEN", 6}});
        level("BRIGHTNESS", "How bright the picture is.", "solo_bright");
        level("CONTRAST", "How far apart light and dark are.", "solo_contrast");
        level("COLOR", "How strong the colors are.", "solo_vivid");
        level("WARMTH", "Left is bluer, right is more orange. Orange is easier on the eyes at night.", "solo_warm");
        pick("STAGE", "A darker stage makes the fighters stand out.", "solo_dim", {{"NORMAL", 0}, {"DARKER", 1}, {"DARK", 2}, {"BLACK", 3}});
        pick("COLOR BLIND", "Moves the colors apart if you mix some of them up.", "solo_blind", {{"OFF", 0}, {"GREEN", 1}, {"RED", 2}, {"BLUE", 3}});
        break;
    case Page::Sound: {
        volume("VOLUME", "How loud the whole game is.", FeatureSetting("solo_volume"), [](int down) { SetFeatureValue("solo_volume", down); });
        volume("MUSIC", "How loud the music is, in the menus and in fights.", cps3recomp::MusicDown(), cps3recomp::SetMusicDown);
        loud("HITS AND VOICES", "How loud hits, shouts and the announcer are.", "solo_effects");
        loud("MENU SOUNDS", "How loud the buttons in the menus are.", "solo_menu_sounds");
        pick("FIGHT MUSIC", "The song in fights: the stage's own, or always the same one.", "fight_music",
             {{"ORIGINAL", 0}, {"ALEX AND KEN", 1}, {"NECRO, TWELVE", 2}, {"HUGO", 3}, {"CHUN-LI", 4}, {"RYU", 5}, {"IBUKI", 6}, {"MAKOTO", 7}, {"AKUMA", 8}, {"ELENA", 9},
              {"ORO AND SEAN", 10}, {"DUDLEY", 11}, {"YUN AND YANG", 12}, {"REMY", 13}, {"URIEN", 14}, {"GILL", 15}, {"Q", 16}});
        pick("MENU MUSIC", "The song in the menus.", "solo_song", {{"RANDOM", 0}, {"NEW YORK", 1}, {"DUDLEY", 2}, {"ELENA", 3}, {"MAKOTO", 4}, {"IBUKI", 5}});
        pick("WORLD TOUR", FeatureSetting("solo_stage_audio") == 1 ? "No music in World Tour: only the sounds of the place itself." : "Music in World Tour, with the place's big sounds, like the trains.",
             "solo_stage_audio", {{"MUSIC", 0}, {"PLACE ONLY", 1}});
        pick("SPEAKERS", "Mono plays the same on both sides: for one speaker, or one ear.", "solo_mono", {{"STEREO", 0}, {"MONO", 1}});
        pick("OTHER WINDOW", "What the game does when you go to another window.", "solo_away", {{"KEEPS GOING", 0}, {"GOES SILENT", 1}, {"PAUSES", 2}});
        break;
    }
    case Page::Machine: {
        pick("DIFFICULTY", "How hard arcade opponents are. From the next run.", "board_difficulty",
             {{"ORIGINAL", 0}, {"1 (EASIEST)", 1}, {"2", 2}, {"3", 3}, {"4", 4}, {"5", 5}, {"6", 6}, {"7", 7}, {"8 (HARDEST)", 8}});
        pick("DAMAGE", "How much every hit takes. From the next run.", "board_damage", {{"ORIGINAL", 0}, {"1 (LEAST)", 1}, {"2", 2}, {"3", 3}, {"4 (MOST)", 4}});
        pick("CLOCK", "How fast the round's clock runs. From the next run.", "board_timer", {{"ORIGINAL", 0}, {"1 (SLOWEST)", 1}, {"2", 2}, {"3", 3}, {"4 (FASTEST)", 4}});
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
        pick("FIGHT SPEED", "How fast fights go. Your timing will not be the same as in the arcade.", "solo_tempo",
             {{"NORMAL", 0}, {"FASTER", 3}, {"FAST", 4}, {"VERY FAST", 5}});
        onOff("ONE HIT WINS", "Any hit ends the round, for both of you.", "one_hit");
        onOff("NO CLOCK", "The clock stands still.", "infinite_time");
        onOff("RIVAL FULL SUPER", "Harder: your opponent can use super arts all the time.", "full_gauge_2");
        onOff("RIVAL NOT DIZZY", "Harder: your opponent never gets dizzy.", "no_stun_2");
        break;
    }
    case Page::Buttons: {
        static constexpr const char *kAttacks[] = {"LIGHT PUNCH", "MEDIUM PUNCH", "HEAVY PUNCH", "LIGHT KICK", "MEDIUM KICK", "HEAVY KICK", "UP", "DOWN", "LEFT", "RIGHT"};
        for (int i = 0; i < 10; i++) {
            act(kAttacks[i], m_asking == i ? "Now press the one you want for it. Start (or Esc on a keyboard) leaves it as it was." : "Choose it, then press the key or button you want for it.", Do::None);
            rows.back().asks = i, rows.back().value = m_asking == i ? "PRESS IT" : buttonName ? buttonName(i) : "";
        }
        break;
    }
    case Page::Pause:
        if (trial) {
            act("SHOW ME", "Watch it done once. Then it is your turn.", Do::TrialShow);
            trials(false);
            rows.back().act = Do::Trial;
        }
        if (!trial) { // (not in practice nor a drill: the user, 2026-12-31; Tab or Back opens it anywhere)
            go("MOVE LIST", "Your fighter's special moves and how to do them.", Page::Moves);
        }
        if (trial) {
            pick("SPEED", "Slow it down to learn it, then speed it up again.", "solo_speed", {{"NORMAL", 0}, {"90%", 1}, {"80%", 2}, {"70%", 3}, {"60%", 4}, {"HALF", 5}, {"QUARTER", 6}});
            go("OPTIONS", "Sound, buttons and screen.", Page::Options);
            act("MAIN MENU", "Stop playing and go back to the main menu.", Do::Title);
            break;
        }
        act("RESTART MATCH", "This match again, from round 1.", Do::Restart);
        if (g_solo.tourOn && g_solo.tourOn()) {
            act("BACK TO THE MAP", "Leave this fight and choose where to go.", Do::Globe, true);
            go("OPTIONS", "Sound, buttons and screen.", Page::Options);
            act("MAIN MENU", "Stop playing and go back to the main menu.", Do::Title, true);
            break;
        }
        act("CHANGE FIGHTERS", sparring ? "Choose two fighters again." : "Start a new arcade run with another fighter.", Do::Select, true);
        go("OPTIONS", "Sound, buttons and screen.", Page::Options);
        act("MAIN MENU", "Stop playing and go back to the main menu.", Do::Title, true);
        break;
    case Page::Practising: // (practice's own: the session itself)
        pick("RESET", "Press a button to put you both back. Left and right choose where.", "restart_at",
             {{"MIDDLE", 0}, {"LEFT CORNER", 2}, {"RIGHT CORNER", 3}, {"SIDES SWAPPED", 1}});
        rows.back().act = Do::StartOver;
        pick("SPEED", "Slow it down to learn something, then speed it up again.", "solo_speed", {{"NORMAL", 0}, {"90%", 1}, {"80%", 2}, {"70%", 3}, {"60%", 4}, {"HALF", 5}, {"QUARTER", 6}});
        onOff("REWIND", "Hold R, or the left trigger, to go back in time.", "rewind");
        onOff("SAVE A SPOT", "Save: ] or hold the left shoulder. Go back to it: Backspace or tap it.", "practice_point");
        act("CHANGE FIGHTERS", "Choose two fighters again.", Do::Select);
        go("OPTIONS", "Sound, buttons and screen.", Page::Options);
        act("MAIN MENU", "Stop playing and go back to the main menu.", Do::Title);
        break;
    case Page::Partner: {
        // (what the partner does: one feature each, only one on at a time)
        static constexpr std::pair<const char *, const char *> kDoes[] = {{"STAND", ""}, {"CROUCH", "dummy_crouch"}, {"JUMP", "dummy_jump"}, {"HIGH JUMP", "dummy_super_jump"}, {"FIGHT", "dummy_computer"}};
        int at = 0;
        for (int i = 1; i < static_cast<int>(std::size(kDoes)); i++) {
            at = FeatureSetting(kDoes[i].second) ? i : at;
        }
        Row r;
        const bool plays = FeatureSetting("dummy_replay") || FeatureSetting("dummy_replay_any");
        r.label = "ACTION", r.value = plays ? "RECORDING" : kDoes[at].first, r.help = "What your partner does.";
        r.change = [at](int by) {
            SetFeatureValue("dummy_replay", 0), SetFeatureValue("dummy_replay_any", 0), SetFeatureValue("dummy_stand", 0); // (stand: what it does by itself; it had its own choice before)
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
        if (at == static_cast<int>(std::size(kDoes)) - 1 && !plays) {
            pick("LEVEL", "How well it fights. 8 is the best.", "dummy_level", {{"RISES", 0}, {"1", 1}, {"2", 2}, {"3", 3}, {"4", 4}, {"5", 5}, {"6", 6}, {"7", 7}, {"8", 8}});
        }
        pick("BLOCK", "Whether it blocks your attacks.", "dummy_guard", {{"NEVER", 0}, {"ALWAYS", 1}, {"AFTER A HIT", 2}, {"SOMETIMES", 3}});
        pick("PARRY", "Whether it parries your attacks.", "dummy_parry", {{"NEVER", 0}, {"SOMETIMES", 6}, {"ALWAYS", 1}});
        { // (never, after so many blocked, or after one, half the time: two features)
            const int on = FeatureSetting("dummy_guard_action"), hits = std::clamp(FeatureSetting("dummy_red_after"), 0, 7), now = on == 0 ? 0 : on == 2 ? 9 : 1 + hits;
            Row red;
            red.label = "RED PARRY", red.help = "It blocks some hits of your combo, then parries the next one.";
            red.value = now == 0 ? "NEVER" : now == 9 ? "SOMETIMES" : now == 1 ? "AFTER 1 BLOCK" : "AFTER " + std::to_string(now) + " BLOCKS";
            red.change = [now](int by) {
                const int next = (now + by + 10) % 10;
                SetFeatureValue("dummy_guard_action", next == 0 ? 0 : next == 9 ? 2 : 1), SetFeatureValue("dummy_red_after", next >= 1 && next <= 8 ? next - 1 : 0);
            };
            rows.push_back(red);
        }
        pick("GET UP", "How fast it gets up after a knockdown.", "dummy_getup", {{"SLOW", 0}, {"FAST", 1}, {"SOMETIMES FAST", 2}});
        pick("ESCAPE THROWS", "Whether it breaks out of your throws.", "dummy_tech", {{"NEVER", 0}, {"SOMETIMES", 6}, {"ALWAYS", 1}});
        pick("WHEN DIZZY", "Whether it fights to get out of being dizzy.", "dummy_stun_mash", {{"WAITS", 0}, {"SHAKES IT OFF", 1}});
        const int drill = FeatureSetting("red_parry_drill") ? 1 : FeatureSetting("hit_confirm_drill") ? 2 : 0;
        Row d;
        d.label = "COUNT TRIES", d.value = std::array{"OFF", "RED PARRY", "HIT CONFIRM"}[static_cast<size_t>(drill)];
        d.help = std::array{"Counts your tries at one skill.", "Block a hit, then parry the next one. It counts your tries.", "Your partner blocks at random. Go on with the combo only if you hit."}[static_cast<size_t>(drill)];
        d.change = [drill](int by) {
            const int next = (drill + by + 3) % 3;
            SetFeatureValue("red_parry_drill", next == 1), SetFeatureValue("hit_confirm_drill", next == 2);
        };
        rows.push_back(d);
        break;
    }
    case Page::Answers: {
        pick("HIT BACK", "Whether your partner attacks right after blocking you or being hit.", "dummy_reversal",
             {{"NEVER", 0}, {"AFTER BLOCKING", 1}, {"AFTER A HIT", 2}, {"AFTER BOTH", 3}});
        std::vector<std::pair<std::string, int>> can = {{"RECORDING", 0}};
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
        r.label = "MOVE", r.value = can[at].first, r.help = at ? "It comes out as soon as your partner can move. A super needs a super bar." : "What you recorded in the slot you chose.";
        r.change = [can, at](int by) { SetFeatureValue("dummy_answer", can[(at + can.size() + static_cast<size_t>(by + 1) - 1) % can.size()].second); };
        rows.push_back(r);
        pick("STRENGTH", "How strong a special move is. EX uses some of the super bar.", "dummy_answer_strength", {{"HEAVY", 0}, {"MEDIUM", 2}, {"LIGHT", 1}, {"EX", 3}});
        pick("DELAY", "How long it waits first. 60 frames are one second.", "dummy_answer_wait", {{"NONE", 0}, {"5 FRAMES", 1}, {"10 FRAMES", 2}, {"20 FRAMES", 3}, {"RANDOM", 4}});
        pick("HOW OFTEN", "Sometimes means half the time, so you have to watch for it.", "dummy_reversal_random", {{"ALWAYS", 0}, {"SOMETIMES", 1}});
        break;
    }
    case Page::Screen: { // (practice's own: what a fight has too is on Options' page)
        onOff("YOUR BUTTONS", "Every direction and button you press, and for how long (60 is one second).", "input_display");
        onOff("DAMAGE", "How much each combo took.", "damage_readout");
        onOff("BLOCK INFO", "How your partner blocked, and how soon it lands from a jump (60 is one second).", "hit_details");
        Row r;
        const int at = (FeatureSetting("hit_boxes") ? 1 : 0) + (FeatureSetting("reach_line") ? 2 : 0);
        r.label = "HIT BOXES", r.value = std::array{"OFF", "ON", "REACH", "BOTH"}[static_cast<size_t>(at)];
        r.help = std::array{"Red hits, blue can be hit. Reach shows how far your attack goes.", "Red hits, blue can be hit.", "How far your attack goes, and how much it missed by.", "The boxes, and how far your attack goes."}[static_cast<size_t>(at)];
        r.change = [at](int by) {
            const int next = (at + by + 4) % 4;
            SetFeatureValue("hit_boxes", next & 1), SetFeatureValue("reach_line", next >> 1);
        };
        rows.push_back(r);
        { // (two features)
            const int now = FeatureSetting("bar_numbers") ? 2 : FeatureSetting("stun_readout") ? 1 : 0;
            Row n;
            n.label = "BAR NUMBERS", n.value = std::array{"OFF", "STUN", "ALL"}[static_cast<size_t>(now)];
            n.help = "Health, super and stun as numbers. A full stun bar makes a fighter dizzy.";
            n.change = [now](int by) {
                const int next = (now + by + 3) % 3;
                SetFeatureValue("stun_readout", next > 0), SetFeatureValue("bar_numbers", next == 2);
            };
            rows.push_back(n);
        }
        onOff("CHARGE TIMER", "For moves where you hold back or down first. Green means ready.", "charge_readout");
        onOff("PARRY TIMING", "Whether your parry was too early or too late.", "parry_readout");
        onOff("MOVE TIMELINE", "A bar that shows each part of a move: starting, hitting, recovering.", "frame_meter");
        onOff("MOVE SPEED", "How fast each move is, and who can act first after it.", "frame_data");
        break;
    }
    case Page::Levels: {
        onOff("REFILL HEALTH", "Health fills up again after each combo.", "health_refill");
        pick("YOUR HEALTH", "How much health you have.", "practice_life", {{"FULL", 0}, {"HALF", 1}, {"A QUARTER", 2}});
        pick("THEIR HEALTH", "How much health your partner has.", "practice_life_2", {{"FULL", 0}, {"HALF", 1}, {"A QUARTER", 2}});
        const auto bars = [&](const char *label, const char *help, const char *feature) {
            pick(label, help, feature, {{"NORMAL", 0}, {"EMPTY", 1}, {"ONE BAR", 2}, {"TWO BARS", 3}, {"ALWAYS FULL", 4}});
            if (FeatureSetting("gauge_refill")) { // (from before each had its own)
                rows.back().value = "ALWAYS FULL";
                rows.back().change = [](int by) {
                    SetFeatureValue("gauge_refill", 0);
                    SetFeatureValue("practice_bars", by > 0 ? 0 : 3), SetFeatureValue("practice_bars_2", by > 0 ? 0 : 3);
                };
            }
        };
        bars("YOUR SUPER", "How much of your super bar you have.", "practice_bars");
        bars("THEIR SUPER", "How much of the super bar your partner has.", "practice_bars_2");
        onOff("ENDLESS SUPER", "Supers that run on a timer, like Yun's Genei Jin, never run out.", "practice_art_time");
        pick("THEIR STUN", "A dizzy fighter can not move for a moment.", "practice_stun", {{"NORMAL", 0}, {"NEVER DIZZY", 1}, {"NEXT HIT", 2}});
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
        act(some ? "RECORD AGAIN" : "RECORD", "You play your partner for up to 20 seconds. Starts after 3 seconds. Pause to stop.", Do::Record);
        Row which;
        which.label = "SLOT", which.value = length(slot), which.help = "You can keep eight recordings.";
        which.change = [slot](int by) { SetFeatureValue("dummy_slot", (slot + by + 8) % 8); };
        rows.push_back(which);
        Row r;
        const int plays = FeatureSetting("dummy_replay_any") ? (FeatureSetting("dummy_replay_order") ? 3 : 2) : FeatureSetting("dummy_replay") ? 1 : 0;
        r.label = "PLAY", r.value = std::array{"OFF", "THIS SLOT", "RANDOM SLOT", "ALL IN ORDER"}[static_cast<size_t>(plays)];
        r.help = std::array{"Your partner does not play a recording.", "Your partner does what you recorded, again and again.", "Each time one of your recordings, so you do not know what is coming.", "All your recordings, one after the other."}[static_cast<size_t>(plays)];
        r.change = [plays](int by) {
            const int next = (plays + by + 4) % 4;
            SetFeatureValue("dummy_replay", next == 1), SetFeatureValue("dummy_replay_any", next >= 2), SetFeatureValue("dummy_replay_order", next == 3);
        };
        rows.push_back(r);
        pick("SKIP THE WAIT", "Leaves out the time before your first button press.", "dummy_replay_start", {{"ON", 0}, {"OFF", 1}});
        pick("PAUSE BETWEEN", "How long before it plays again.", "dummy_replay_wait", {{"1 SECOND", 0}, {"NONE", 1}, {"3 SECONDS", 2}, {"RANDOM", 3}});
        pick("HOW OFTEN", "How often this slot comes up when PLAY is on RANDOM SLOT.", "dummy_often_" + std::to_string(slot + 1), {{"NORMAL", 0}, {"MORE", 1}, {"MOST", 2}, {"NEVER", 3}});
        act("ERASE SLOT", some ? "Empties the slot you chose." : "The slot you chose is empty.", Do::ClearSlot);
        break;
    }
    case Page::Again:
        act("REMATCH", "The same two fighters again.", Do::Restart);
        act("CHARACTER SELECT", "Choose two fighters again.", Do::Select);
        opponent();
        act("MAIN MENU", "Stop playing and go back to the main menu.", Do::Title);
        break;
    case Page::Toured: {
        const std::string who = NameOf(cps3recomp::kTour[g_solo.tourFight].key), next = NameOf(cps3recomp::kTour[NextFight()].key);
        if (const int goals = g_solo.tourGoals()) {
            act("NEXT FIGHT", ("Go on to " + next + ".").c_str(), Do::Tour);
            act(goals == 7 ? "FIGHT AGAIN" : "TRY FOR PERFECT", goals == 7 ? ("Fight " + who + " once more.").c_str() : "All three goals in one fight.", Do::Restart);
        } else {
            act("TRY AGAIN", ("Fight " + who + " again.").c_str(), Do::Restart);
        }
        act("BACK TO THE MAP", "Choose where to go.", Do::Globe);
        break;
    }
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
    values |= GroupsOf(page) != nullptr, roomy |= GroupsOf(page) != nullptr; // (all pages alike)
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

// ---- World Tour, a fight over ----
int SoloMenu::NextFight() const { // (the next one not won yet, round to the first; all won: the next)
    for (int i = 1; i < cps3recomp::kTourFights; i++) {
        if (const int one = (g_solo.tourFight + i) % cps3recomp::kTourFights; !g_solo.tourBest(one)) {
            return one;
        }
    }
    return (g_solo.tourFight + 1) % cps3recomp::kTourFights;
}
ui::Toured SoloMenu::Tour() const {
    ui::Toured o;
    o.goals = g_solo.tourGoals(), o.won = o.goals != 0;
    // (once the next fight is chosen the run is its own: the page stays the one that was)
    static ui::Toured last;
    if (m_tourFired && !last.key.empty()) {
        o = last;
    } else {
        o.key = cps3recomp::kTour[g_solo.tourFight].key;
        if (const char *words = g_solo.sparringWords && !o.won ? g_solo.sparringWords() : nullptr) {
            o.words = words;
        }
        for (const Row &row : Rows(Page::Toured)) {
            o.rows.push_back({row.label, row.help});
        }
        last = o;
    }
    const auto since = [&](uint64_t t) { return t ? static_cast<double>(m_ticks - t) : 99.0; };
    o.at = m_stack.front().row, o.t = m_tourAt ? static_cast<double>(m_ticks - m_tourAt) : 0, o.moved = since(m_tourMoved), o.fired = since(m_tourFired);
    o.on = m_later != Do::Globe && m_pending != Do::Globe;
    return o;
}
void SoloMenu::StepTour() {
    Clock();
    if (!m_tourAt) {
        m_tourAt = m_ticks;
    }
    const ui::Toured o = Tour();
    m_dirty = m_dirty || o.t < o.Ready() + 60 || o.moved < 10 || o.fired < 99;
    if (o.won) { // (a dot for each goal, and the stamp)
        const int count = cps3recomp::TourCount(o.goals);
        while (m_tourHeard <= count && o.t >= (m_tourHeard < count ? ui::Toured::kFirst + ui::Toured::kEach * m_tourHeard : o.Hits())) {
            m_show.Say(m_tourHeard < count ? ui::Sound::Dot : ui::Sound::Land);
            m_tourHeard++;
        }
    }
    if (m_later != Do::None && m_ticks >= m_laterAt) {
        m_pending = std::exchange(m_later, Do::None);
    }
}
void SoloMenu::PressTour(unsigned buttons) {
    const ui::Toured o = Tour();
    if (m_later != Do::None || o.t < o.Ready() + 8 || o.moved < 6) { // (nothing faster than it moves)
        return;
    }
    m_dirty = true;
    Place &place = m_stack.front();
    const std::vector<Row> rows = Rows(Page::Toured);
    const int n = static_cast<int>(rows.size());
    if (buttons & (recomp::kMenuUp | recomp::kMenuDown)) {
        place.row = (place.row + (buttons & recomp::kMenuUp ? -1 : 1) + n) % n;
        m_tourMoved = m_ticks;
        m_show.Say(ui::Sound::Move);
        return;
    }
    if (!(buttons & recomp::kMenuConfirm)) {
        return;
    }
    const Do what = rows[static_cast<size_t>(place.row)].act;
    if (what == Do::Tour) {
        g_solo.tourFight = NextFight();
    }
    m_tourFired = m_ticks;
    m_show.Say(ui::Sound::Start);
    Later(what, ui::Toured::kGoes);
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
    if (IsOpen() && m_stack.front().page == Page::Toured) {
        StepTour();
    } else if (IsOpen() && !OnTitle()) {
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
        default: m_show.Go(To::Quit); break;
        }
        m_shown = place.page;
    }
    std::vector<ui::Line> lines;
    for (const Row &row : rows) {
        lines.push_back({row.label, row.help, row.value, static_cast<bool>(row.change), row.level, row.letters, row.at, row.stage});
    }
    std::vector<std::string> names;
    for (int i = 0; GroupsOf(place.page) && i < kGroups; i++) {
        names.push_back(GroupsOf(place.page)[i].name);
    }
    m_show.Groups(std::move(names), m_optionGroup);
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
        if (buttons & recomp::kMenuConfirm) { // (the fight there)
            g_solo.tourFight = m_show.Fight();
            m_show.Leave();
            Later(Do::Tour, ui::Show::kLeaves);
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
        } else if (GroupsOf(place.page) && place.row == 0 && (buttons & recomp::kMenuConfirm)) { // (a button on the names: into this page)
            place.row = 1;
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
    if (m_stack.front().page == Page::Toured) {
        PressTour(buttons);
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
    if (GroupsOf(m_stack.back().page) && place.row == 0 && (buttons & recomp::kMenuConfirm)) { // (a button on the names: into this page)
        place.row = 1, m_blip = Blip::Move;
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
    if (m_stack.front().page == Page::Toured) {
        ui::DrawToured(Tour(), pixels, width, height);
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
        o.input = [dark = o.full](uint32_t *px, int x, int at, const std::string &input) { Input(Paper{px, ui::kWide, ui::kHigh}, x, at + 1, input, dark); };
        o.help = "P is any punch, K any kick. Facing left? Swap left and right.\nLeft and right on the stick show another fighter.";
    } else {
        for (const Row &row : Rows(place.page)) {
            o.rows.push_back({row.label, row.help, row.value, static_cast<bool>(row.change), row.level, row.letters, row.at, row.stage});
        }
        if (GroupsOf(m_stack.back().page)) { // (the first row is drawn at the top, all the groups in it)
            for (int i = 0; i < kGroups; i++) {
                o.groups.push_back(GroupsOf(place.page)[i].name);
            }
            o.group = place.page == Page::Options ? m_optionGroup : m_group;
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
