// SPDX-License-Identifier: GPL-3.0-only
// solo: the menus (solo_menu.h), and character select, drawn the same plain way
#include "solo_menu.h"
#include "solo_signs.h"

#include "../recomp-common/menu.h"
#include "../runtime/game.h"
#include "../runtime/solo_volume.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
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
    case Page::Moves: return "MOVES";
    case Page::Again: return "OVER";
    case Page::Continue: return "AGAIN";
    case Page::Confirm: return "SURE";
    case Page::Buttons: return "BUTTONS";
    case Page::Directions: return "DIRECTIONS";
    default: return "PAUSED";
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
        pick("RANK", "How good your opponent is: like real players of that rank. D is the easiest.", "solo_rank", {{"D", 1}, {"C", 2}, {"B", 3}, {"A", 4}});
        rows.back().letters = {"D", "C", "B", "A"};
        rows.back().at = std::clamp(FeatureSetting("solo_rank"), 1, 4) - 1;
        static constexpr const char *kStyles[] = {
            "The way good players use that fighter.", "A bit of everything.", "Comes at you and keeps pressing. Block, then hit back.", "Stays back and punishes your misses. Don't swing at the air.",
            "Jumps at you a lot. Hit them out of the air.", "Walks up and throws you. Don't just stand and block.", "Keeps you far away. Get in step by step.", "A different one each match. Find out which."};
        pick("STYLE", kStyles[std::clamp(FeatureSetting("solo_style"), 0, static_cast<int>(std::size(kStyles)) - 1)], "solo_style",
             {{"THEIR OWN", 0}, {"BALANCED", 1}, {"RUSHES IN", 2}, {"WAITS", 3}, {"JUMPS IN", 4}, {"THROWS", 5}, {"KEEPS AWAY", 6}, {"SURPRISE ME", 7}});
    };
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
        go("SPARRING", "A real match against an opponent that plays like a person.", Page::Sparring);
        go("PRACTICE", "No clock and no losing. You pick a partner to practice on.", Page::Practice);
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
    case Page::Options: {
        const auto volume = [&](const char *label, const char *help, int down, std::function<void(int)> set) { // (kept as the tenths taken off; it stops at both ends)
            Row row;
            const int level = 10 - std::clamp(down, 0, 10);
            row.label = label, row.help = help, row.value = std::to_string(level * 10) + "%", row.level = level;
            row.change = [level, set](int by) { set(10 - std::clamp(level + by, 0, 10)); };
            rows.push_back(row);
        };
        volume("VOLUME", "How loud the whole game is.", FeatureSetting("solo_volume"), [](int down) { SetFeatureValue("solo_volume", down); });
        volume("MUSIC VOLUME", "How loud the music is, in the menus and in fights.", cps3recomp::MusicDown(), cps3recomp::SetMusicDown);
        pick("GAMEPLAY SOUND MODE", FeatureSetting("solo_stage_audio") == 1 ? "No music on a 3D stage: only the sounds of the place itself." : "The original music. On a 3D stage you also hear its big sounds, like the trains.",
             "solo_stage_audio", {{"ORIGINAL MUSIC", 0}, {"SOUNDSCAPES", 1}});
        go("BUTTONS", "Choose the button for each punch and kick.", Page::Buttons);
        go("DIRECTIONS", "Choose the key or button for up, down, left and right.", Page::Directions);
        act("FULL SCREEN", "Fill the whole monitor, or play in a window.", Do::FullScreen);
        rows.back().value = fullScreen ? "ON" : "OFF";
        onOff("SCANLINES", "Thin dark lines across the picture, like an old arcade screen.", "solo_lines");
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
        go("MOVE LIST", "Your fighter's special moves and how to do them.", Page::Moves);
        if (training) {
            go("PARTNER AND DISPLAY", "What your partner does, and what is shown on the screen.", Page::Partner);
            act("START OVER", "Both fighters back to where they began.", Do::StartOver);
        } else {
            act("RESTART MATCH", "This match again, from round 1.", Do::Restart);
        }
        act("CHARACTER SELECT", training || sparring ? "Choose two fighters again." : "Start a new arcade run with another fighter.", Do::Select, !training);
        go("OPTIONS", "Sound, buttons and screen.", Page::Options);
        act("MAIN MENU", "Stop playing and go back to the main menu.", Do::Title, !training);
        break;
    case Page::Partner: {
        // (what the partner does: one feature each, only one on at a time)
        static constexpr std::pair<const char *, const char *> kDoes[] = {{"NOTHING", ""}, {"STAND", "dummy_stand"}, {"CROUCH", "dummy_crouch"}, {"JUMP", "dummy_jump"}, {"FIGHT BACK", "dummy_computer"}};
        int at = 0;
        for (int i = 1; i < static_cast<int>(std::size(kDoes)); i++) {
            at = FeatureSetting(kDoes[i].second) ? i : at;
        }
        Row r;
        r.label = "PARTNER", r.value = kDoes[at].first, r.help = "What your partner does.";
        r.change = [at](int by) {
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
        pick("THROW ESCAPES", "How often your partner breaks out of your throws.", "dummy_tech", {{"NEVER", 0}, {"HALF THE TIME", 6}, {"ALWAYS", 1}});
        onOff("HEALTH REFILLS", "Health fills up again after each combo.", "health_refill");
        onOff("SUPER REFILLS", "The super bar at the bottom fills up again.", "gauge_refill");
        onOff("SHOW DAMAGE", "How much each combo took.", "damage_readout");
        onOff("SHOW BUTTONS", "Every direction and button you press, and how long you hold it (60 is one second).", "input_display");
        onOff("SHOW HIT BOXES", "Red hits, blue can be hit.", "hit_boxes");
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
        case Page::Options: m_show.Go(To::Options, from); break;
        case Page::Buttons: m_show.Go(To::Buttons, from); break;
        case Page::Directions: m_show.Go(To::Directions, from); break;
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
    if (row.change) {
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
    o.shown = since(over.shown), o.page = since(over.pageAt), o.moved = since(over.movedAt), o.nudged = since(over.nudgedAt), o.turned = since(over.turnedAt);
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
