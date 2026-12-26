// SPDX-License-Identifier: GPL-3.0-only
// solo: what hits the player, and what they block. It only looks at a Sparring match (nothing of the fight is written) and keeps
// one line a match in solo_fights.jsonl beside the settings, on this PC only; and has one sentence for the page after the match
#include "game.h"
#include "sfiii3.h"
#include "system.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>

namespace cps3recomp {
namespace {
enum Kind { kJumpIn, kLow, kStanding, kSpecial, kFireball, kThrow, kKinds };
constexpr const char *kKind[kKinds] = {"jump", "low", "standing", "special", "fireball", "throw"};
enum Was { kPressing, kInAir, kWrongWay, kGettingUp, kForwards, kOpen, kWases }; // what the player was doing when it began
constexpr const char *kWas[kWases] = {"pressing", "in_air", "wrong_height", "getting_up", "walking_in", "not_blocking"};
constexpr uint16_t kAnyButton = kPunch1 | kPunch2 | kPunch3 | kKick1 | kKick2 | kKick3;

struct Watch {
    bool any = false, hurt = false, guard = false, thrown = false, wasDown = false, swung = false, other = false;
    int frames = 0, life = 160, up = 1000, crouchKick = 0, shotNear = 1000, live = 1000, kind = 0;
    uint16_t pad = 0;
    int hits[kKinds] = {}, blocked[kKinds] = {}, damage[kKinds] = {}, was[kWases] = {}, parries = 0, parried = 1000;
} g;
std::string g_words;

int Word16(uint32_t at) {
    return static_cast<int16_t>(Ram16(at));
}
std::string List(const char *name, const int *n, const char *const *names, int count) {
    std::string s = std::string("\"") + name + "\":{";
    for (int i = 0; i < count; i++) {
        s += (i ? ",\"" : "\"") + std::string(names[i]) + "\":" + std::to_string(n[i]);
    }
    return s + "}";
}
} // namespace

void WatchNewMatch() {
    g = {};
}

// A frame of the fight, before it is played: `pad` player 1's controls, `theirs` player 2's
void WatchFrame(uint16_t pad, uint16_t theirs) {
    const uint32_t me = sfiii3::kPlayer[0], it = sfiii3::kPlayer[1];
    const int doing = Ram16(me + sfiii3::kDoing), which = Ram16(me + sfiii3::kWhich), life = Ram8(me + sfiii3::kLife);
    const int x = Word16(me + sfiii3::kX), y = Word16(me + sfiii3::kY), far = Word16(it + sfiii3::kX) - x;
    const uint8_t guarding = Ram8(me + sfiii3::kBlocking);
    const bool thrown = Ram8(me + sfiii3::kThrown) != 0;
    // (guarding is "doing" 1 as well, with reactions 4-6; hits are 12 and up: measured)
    const bool guard = (guarding > 0 && guarding < 5) || (doing == 1 && which < 8), hurt = doing == 1 && !guard && !thrown;
    const bool down = Ram8(me + 0x20E) == 0x26;
    // What of the other's is about
    const int itsDoing = Ram16(it + sfiii3::kDoing), itsWhich = Ram16(it + sfiii3::kWhich);
    if (itsDoing == 4 && !g.other) {
        g.crouchKick = (theirs & kDown) != 0 && itsWhich < 16 && (theirs & (kKick1 | kKick2 | kKick3)) != 0;
    }
    g.other = itsDoing == 4;
    g.live = Ram8(it + sfiii3::kAttackLive) ? 0 : g.live + 1;
    g.shotNear++;
    int at = Word16(0x02068A96 + 6); // (projectiles: the game's third list of objects; training.cpp)
    for (int n = 0; at >= 0 && at < 128 && n < 30; n++) {
        const uint32_t base = 0x02028990 + static_cast<uint32_t>(at) * 0x800;
        if (Ram8(base + 2) == 1 && Ram32(base + 0x2A0) != 0 && std::abs(Word16(base + sfiii3::kX) - x) < 90) {
            g.shotNear = 0;
        }
        at = Word16(base + 0x1C);
    }
    const auto kind = [&] {
        return thrown ? kThrow : g.shotNear < 4 && g.live > 3 ? kFireball : itsWhich >= 16 && itsDoing == 4 ? kSpecial
             : Word16(it + sfiii3::kY) > 8 ? kJumpIn : g.crouchKick ? kLow : kStanding;
    };
    const bool began = (hurt && !g.hurt) || (thrown && !g.thrown);
    if (g.any && began && !(g.thrown && hurt) && !(g.hurt && thrown)) { // (an opening: what comes after it, until the player is free, belongs to it)
        const uint16_t away = far > 0 ? kLeft : kRight, towards = far > 0 ? kRight : kLeft;
        g.kind = kind();
        g.hits[g.kind]++;
        g.was[g.up < 40 ? kGettingUp : g.swung ? kPressing : y > 8 && !thrown ? kInAir : (pad & away) && !thrown ? kWrongWay : (pad & towards) ? kForwards : kOpen]++;
    } else if (g.any && guard && !g.guard && !g.hurt) {
        g.blocked[kind()]++;
    }
    if (g.any && life < g.life && (hurt || thrown || g.hurt || g.thrown)) {
        g.damage[g.kind] += g.life - life;
    }
    g.parried++;
    if (Ram16(me + sfiii3::kHurtStop) == 0xFFF1) {
        if (g.parried > 30) {
            g.parries++;
        }
        g.parried = 0;
    }
    g.up = down ? 0 : hurt && g.up < 1 ? 0 : g.up + 1;
    g.swung = doing == 4 || doing == 2;
    g.hurt = hurt, g.guard = guard, g.thrown = thrown, g.life = life, g.pad = pad;
    g.any = true;
    g.frames++;
}
// Between rounds
void WatchPause() {
    g.any = g.hurt = g.guard = g.thrown = g.swung = false;
    g.up = 1000;
}

// Where the matches are kept
static std::filesystem::path FightsFile() {
    const std::string &settings = SettingsPath();
    const char *const asked = getenv("SOLO_FIGHTS"); // (the checks: this file)
    return asked ? std::filesystem::path(asked) : (settings.empty() ? std::filesystem::path(".") : std::filesystem::path(settings).parent_path()) / "solo_fights.jsonl";
}
const char *FighterKey(int number); // (solo_screens.cpp)
// The last match played to its end, for the main menu: false if there is none
bool LastFight(std::string &against, int &won, int &lost) {
    std::ifstream in(FightsFile());
    bool any = false;
    for (std::string line; std::getline(in, line);) {
        const auto number = [&](const std::string &name) {
            const size_t at = line.find('"' + name + "\":");
            return at == std::string::npos ? -1 : atoi(line.c_str() + at + name.size() + 3);
        };
        if (number("finished") == 1 && number("won") >= 0 && number("lost") >= 0) {
            against = FighterKey(number("it")), won = number("won"), lost = number("lost");
            any = !against.empty();
        }
    }
    return any;
}

// The match over, or left: kept if there was enough of it
void WatchMatchOver(int rank, int won, int lost, bool finished) {
    if (g.frames < 600) {
        g = {};
        return;
    }
    int all = 0;
    for (const int n : g.hits) {
        all += n;
    }
    const std::filesystem::path file = FightsFile();
    const auto number = [](const char *name, long long n) { return std::string("\"") + name + "\":" + std::to_string(n) + ","; };
    std::ofstream(file, std::ios::app) << "{" + number("v", 1) + number("time", static_cast<long long>(std::time(nullptr))) + number("rank", rank) + number("me", Ram16(sfiii3::kPlayer[0] + 0x3C0))
            + number("it", Ram16(sfiii3::kPlayer[1] + 0x3C0)) + number("won", won) + number("lost", lost) + number("finished", finished) + number("frames", g.frames) + number("parries", g.parries)
            + List("hits", g.hits, kKind, kKinds) + "," + List("blocked", g.blocked, kKind, kKinds) + "," + List("damage", g.damage, kKind, kKinds) + "," + List("was", g.was, kWas, kWases) + "}\n";
    // The one thing to work on: what cost the most life
    static constexpr const char *kSay[kKinds][2] = {
        {"Jumping attacks hurt you most.", "When they jump at you, stand and hold away from them to block."},
        {"Low kicks hurt you most.", "Hold down and away from them to block low."},
        {"Standing attacks hurt you most.", "When they are close, hold away from them to block."},
        {"Special moves hurt you most.", "Block them, then hit back: most leave them open for a moment."},
        {"Fireballs hurt you most.", "Hold away from them to block. You don't have to jump."},
        {"Throws hurt you most.", "Blocking doesn't stop a throw. Press light punch and light kick together to escape."},
    };
    const int most = static_cast<int>(std::max_element(g.damage, g.damage + kKinds) - g.damage);
    g_words.clear();
    if (finished && all >= 4) {
        const bool pressing = g.was[kPressing] * 2 > all && most != kThrow; // (more than half came while its own attack was out: said instead)
        g_words = pressing ? "You were mostly hit while attacking.\nAfter you block or miss, wait a moment before pressing again." : std::string(kSay[most][0]) + "\n" + kSay[most][1];
    }
    g = {};
}
const char *WatchWords() {
    return g_words.c_str();
}

} // namespace cps3recomp
