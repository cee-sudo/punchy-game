// SPDX-License-Identifier: GPL-3.0-only
// solo: TRIALS: a practice session with one thing to learn, and everything set up for it: the fighters and their super arts, where they stand, what the
// partner does, what counts, and how many times in a row it has to be done. The player's own controls, and the fight, are the game's as ever.
//
// Each trial has the buttons that do it written down (`shown`): SHOW ME plays them, and the checks prove with them that every trial can be done
// (SOLO_TRIAL=NUMBER, SOLO_TRIAL_DEMO=1). How it is begun and steered: as scenario.cpp does its one.
//
// Nothing of this is in a save state. Frames run ahead (run_ahead) are taken back with what they did here.
#include "sfiii3.h"

#include "fight.h"
#include "game.h"
#include "session.h"
#include "system.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <set>
#include <string>
#include <vector>

namespace cps3recomp {
namespace {
// What a move is, as the game's record says it while it hits: the kind of thing it does is 4 (an attack), and which one; under 16 a normal move, told by its
// button and by how it stood
struct Move {
    int which;           // (16 and more: the special moves and super arts, the fighter's own numbers)
    uint16_t button = 0; // a normal move's
    int stance = 5;      // ... 5 standing, 2 crouching, 8 in the air
};
struct Step {
    const char *does; // as the list on the screen has it: 1-9 an arrow, the rest as it is
    Move move;
};
enum Kind { kCombo, kParry, kConfirm, kAntiAir, kPunish, kKinds };
struct Trial {
    const char *id; // (kept with what is cleared: never changed)
    const char *me;
    Kind kind;
    const char *name, *help;
    int art;           // the super art taken, 0-2
    int partner;       // the partner's number
    int partnerArt;
    int apart;         // how far away it stands
    std::vector<Step> steps;
    const char *does;  // what the partner does ("": stands there), and
    const char *other; // what it does instead, half the time ("": always the same)
    const char *shown; // what does the trial: way.buttons.frames, a space between
    int often;         // how many in a row
    const char *miss;  // what to do about it, when it goes wrong
    const char *why = ""; // what it is good for against this one: from what people do in the replays (docs/knowledge/MATCHUPS.md)
};
constexpr int kKen = 11, kChun = 16, kRyu = 2, kYun = 3;
constexpr const char *kKeys[] = {"gill", "alex", "ryu", "yun", "dudley", "necro", "hugo", "ibuki", "elena", "oro", "yang", "ken", "sean", "urien", "gouki", "shin", "chunli", "makoto", "q", "twelve", "remy"}; // (by number)
int NumberOf(const char *key) {
    for (size_t i = 0; i < std::size(kKeys); i++) {
        if (!strcmp(key, kKeys[i])) {
            return static_cast<int>(i);
        }
    }
    return kRyu;
}
constexpr uint16_t LP = kPunch1, MP = kPunch2, HP = kPunch3, LK = kKick1, MK = kKick2, HK = kKick3;
const std::vector<Trial> &All() {
    static const std::vector<Trial> all = {
#include "solo_trials.inc"
    };
    // (the checks, to find a trial's timing: other presses, another distance, other things done by the partner)
    static const std::vector<Trial> tried = [] {
        std::vector<Trial> out = all;
        // (tools/drills/run.py tries one that is not in the list: me|kind|art|partner|its art|apart|steps|does|other|shown|often, a step: words,which,button,stance;)
        if (const char *spec = getenv("SOLO_TRIAL_SPEC")) {
            static std::vector<std::string> parts;
            for (const char *from = spec;; from++) {
                const char *end = strchr(from, '|');
                parts.push_back(end ? std::string(from, end) : std::string(from));
                if (!end) {
                    break;
                }
                from = end;
            }
            parts.resize(11);
            const auto number = [&](size_t i) { return atoi(parts[i].c_str()); };
            static std::vector<std::array<std::string, 4>> words;
            std::array<std::string, 4> word;
            size_t field = 0;
            for (const char c : parts[6]) {
                if (c == ';') {
                    words.push_back(word), word = {}, field = 0;
                } else if (c == ',') {
                    field = std::min<size_t>(field + 1, 3);
                } else {
                    word[field] += c;
                }
            }
            Trial one{"spec", parts[0].c_str(), static_cast<Kind>(number(1)), "SPEC", "", number(2), number(3), number(4), number(5), {}, parts[7].c_str(), parts[8].c_str(), parts[9].c_str(), std::max(number(10), 1), "MISS"};
            for (const auto &w : words) {
                one.steps.push_back({w[0].c_str(), {atoi(w[1].c_str()), static_cast<uint16_t>(atoi(w[2].c_str())), atoi(w[3].c_str())}});
            }
            out.insert(out.begin(), one);
        }
        if (const char *which = getenv("SOLO_TRIAL"); which && atoi(which) < static_cast<int>(out.size())) {
            Trial &one = out[static_cast<size_t>(atoi(which))];
            one.shown = getenv("SOLO_TRIAL_SHOWN") ? getenv("SOLO_TRIAL_SHOWN") : one.shown;
            one.does = getenv("SOLO_TRIAL_DOES") ? getenv("SOLO_TRIAL_DOES") : one.does;
            one.apart = getenv("SOLO_TRIAL_APART") ? atoi(getenv("SOLO_TRIAL_APART")) : one.apart;
        }
        return out;
    }();
    return tried;
}

struct State {
    int trial = -1;      // -1: none is on
    uint32_t starts = 0; // (the session it is: session::Starts)
    uint32_t frames = 0;
    bool begun = false; // a round is on
    int phase = 0;      // 0 to be placed, 1 going, 2 the end shown
    int tick = 0;       // frames of the phase
    int calm = 0;       // frames both have done nothing
    int placed = 0, meAt = 0, itAt = 0; // frames they have been put where it begins, and where they were then
    int wait = 0;       // ... before the partner begins
    bool guards = false, other = false;
    size_t at = 0;      // steps done
    bool chained = false; // the partner has not got free since the last of them
    int since = 0;      // frames since the last of them
    int parries = 0;
    bool blocked = false; // the partner's move has been guarded
    int struckMe = 0, struckIt = 0, parried = 0; // (told since the last frame)
    uint16_t pressed = 0, held = 0;
    int stance = 5;
    uint16_t nextPressed = 0; // (pressed, and no move begun with it yet)
    int nextStance = 5;
    bool good = false;
    std::string word;
    int row = 0, tries = 0;
    bool showing = false; // SHOW ME
    fight::Doing itWas = fight::Doing::Free;
    int came = -1; // the last move begun: its number
    int tap = 0;    // parries: frames since the stick last went to where they are done
    bool taps = false; // ... it is there now
    bool hit = false;  // ... the end came by being hit
} t, g_before;
bool g_ahead = false;
std::set<std::string> g_cleared;
bool g_read = false;

std::filesystem::path File() {
    return g_solo.recordings.empty() ? std::filesystem::path() : std::filesystem::u8path(g_solo.recordings).replace_filename("solo_trials.txt");
}
void ReadCleared() {
    if (g_read || g_solo.recordings.empty()) {
        return;
    }
    g_read = true;
    std::ifstream in(File());
    for (std::string one; in >> one;) {
        g_cleared.insert(one);
    }
}
void Clear(const char *id) {
    ReadCleared();
    if (g_cleared.insert(id).second && !File().empty()) {
        std::ofstream(File(), std::ios::app) << id << "\n";
    }
}

struct Press {
    int way = 5;
    uint16_t buttons = 0;
    int frames = 0;
};
std::vector<Press> Script(const char *text) {
    std::vector<Press> out;
    for (const char *at = text; *at;) {
        Press one;
        one.way = *at++ - '0';
        for (at += *at == '.'; *at && *at != '.'; at += 2) {
            const int strong = *at == 'l' ? 0 : *at == 'm' ? 1 : 2;
            one.buttons |= static_cast<uint16_t>((at[1] == 'p' ? kPunch1 : kKick1) << strong);
        }
        one.frames = atoi(++at);
        for (; *at && *at != ' '; at++) {
        }
        at += *at == ' ';
        out.push_back(one);
    }
    return out;
}
// What a script holds at a frame of it, for someone facing right or left
uint16_t Held(const std::vector<Press> &script, int at, bool right) {
    for (const Press &one : script) {
        if (at < one.frames) {
            const uint16_t side = one.way % 3 == 0 ? (right ? kRight : kLeft) : one.way % 3 == 1 ? (right ? kLeft : kRight) : uint16_t{0};
            return static_cast<uint16_t>(side | (one.way >= 7 ? kUp : one.way <= 3 ? kDown : 0) | one.buttons);
        }
        at -= one.frames;
    }
    return 0;
}
int Long(const std::vector<Press> &script) {
    int all = 0;
    for (const Press &one : script) {
        all += one.frames;
    }
    return all;
}
int Word(uint32_t at) {
    return static_cast<int16_t>(Ram16(at));
}
int Dice(int from, int to) {
    static std::mt19937 dice{std::random_device{}()};
    return from + static_cast<int>(dice() % static_cast<uint32_t>(to - from + 1));
}
bool Told() {
    static const bool told = getenv("SOLO_TRIAL") != nullptr;
    return told;
}

void End(bool good, const std::string &word) {
    if (t.phase != 1) {
        return;
    }
    const Trial &one = All()[static_cast<size_t>(t.trial)];
    const int tick = t.tick;
    t.phase = 2, t.tick = 0, t.good = good, t.word = word;
    if (Told()) {
        fprintf(stderr, "\ntrial %s: %s, %s (step %d, %s, tick %d from %d, they %d me %d)\n", one.id, good ? "GOOD" : "MISS", word.c_str(), static_cast<int>(t.at), t.showing ? "shown" : "played", tick, t.wait, static_cast<int>(session::Now(1)), static_cast<int>(session::Now(0)));
    }
    if (t.showing) { // (seen, not done)
        return;
    }
    t.tries++;
    t.row = good ? t.row + 1 : 0;
    if (t.row >= one.often) {
        Clear(one.id);
    }
}

bool Is(const Move &want, int which) {
    return want.which >= 16 ? which == want.which : which < 16 && want.button == t.pressed && want.stance == t.stance;
}

// The steps, each a hit of the move wanted, the partner not free in between
void Steps(const Trial &one, int which, fight::Doing itNow) {
    if (t.struckIt) {
        const bool guarded = itNow == fight::Doing::GuardStun;
        if (Told()) {
            fprintf(stderr, "\nhit: which %d button %x stance %d guarded %d, tick %d, picture %04x\n", which, t.pressed, t.stance, guarded, t.tick, static_cast<unsigned>(Ram32(sfiii3::kPlayer[0] + sfiii3::kAnimation) & 0xFFFF));
        }
        if (guarded) {
            if (one.kind != kConfirm) {
                End(false, "THEY BLOCKED IT");
            }
            t.blocked = true, t.since = 0;
        } else if (t.at < one.steps.size() && Is(one.steps[t.at].move, which)) {
            t.at++, t.since = 0, t.chained = true;
        } else if (t.at == 0 || !Is(one.steps[t.at - 1].move, which)) { // (more hits of the same move are part of it)
            End(false, t.at == 0 && one.steps[0].move.stance == 8 && t.stance != 8 ? "THE JUMP KICK DID NOT TOUCH" : "THAT WAS ANOTHER MOVE");
        } else {
            t.since = 0;
        }
        if (t.at == one.steps.size()) {
            End(true, "");
        }
        return;
    }
    if (t.at > 0 && t.at < one.steps.size() && itNow == fight::Doing::Free) { // (it got free: too late, or nothing came)
        const bool came = one.steps[t.at].move.which >= 16 ? t.came == one.steps[t.at].move.which : t.came >= 0 && t.came < 16 && t.since > 6;
        End(false, came ? "A LITTLE TOO LATE" : "THE NEXT MOVE DID NOT COME OUT");
    }
}

void Run(const Trial &one, Machine &m) {
    const uint32_t me = sfiii3::kPlayer[0], it = sfiii3::kPlayer[1];
    const fight::Doing meNow = session::Now(0), itNow = session::Now(1);
    static const std::vector<Press> none;
    const std::vector<Press> does = Script(t.other ? one.other : one.does), shown = Script(one.shown);
    const bool right = Word(it + sfiii3::kX) >= Word(me + sfiii3::kX);
    // what player 1 presses, and the move it is in
    const uint16_t now = m.players[0], buttons = 0x3F0, fresh = static_cast<uint16_t>(now & ~t.held & buttons);
    const int doing = Ram16(me + sfiii3::kDoing), which = Ram16(me + sfiii3::kWhich), high = Word(me + sfiii3::kY);
    static int lastWhich = 0, lastDoing = 0, lastCell = 0;
    static uint32_t lastAnimation = 0;
    const int cell = Ram16(me + sfiii3::kAnimationIndex);
    const uint32_t animation = Ram32(me + sfiii3::kAnimation);
    if (doing == 4 && (lastDoing != 4 || which != lastWhich || animation != lastAnimation || cell < lastCell)) {
        t.came = which; // (a move begun: with the last button pressed; what is pressed during it is the next one's)
        t.pressed = t.nextPressed, t.stance = t.nextStance;
        if (Told() && t.phase == 1) {
            fprintf(stderr, "\nbegan: which %d button %x picture %04x tick %d at %d %d high %d, it %d %04x\n", which, t.pressed, static_cast<unsigned>(animation & 0xFFFF), t.tick, Word(me + sfiii3::kX), Word(it + sfiii3::kX), high, Ram16(it + sfiii3::kDoing), static_cast<unsigned>(Ram32(it + sfiii3::kAnimation) & 0xFFFF));
        }
    }
    lastWhich = which, lastDoing = doing, lastAnimation = animation, lastCell = cell;
    switch (t.phase) {
    case 0: { // (both let go and on the floor: put where the trial begins)
        const bool still = Ram16(me + sfiii3::kDoing) == 0 && Ram16(it + sfiii3::kDoing) == 0 && high == 0 && Word(it + sfiii3::kY) == 0;
        t.calm = still ? t.calm + 1 : 0;
        if (t.calm < 12) {
            break;
        }
        const int middle = 512;
        // (the picture's edge holds them back until it has scrolled there: put again until neither moves any more. Without it, a try after a hit began up to 57 px too near, 2026-12-30)
        const int meAt = Word(me + sfiii3::kX), itAt = Word(it + sfiii3::kX);
        SetRam16(me + sfiii3::kX, static_cast<uint16_t>(middle - one.apart / 2)), SetRam16(it + sfiii3::kX, static_cast<uint16_t>(middle + one.apart - one.apart / 2));
        const bool settled = t.placed > 1 && meAt == t.meAt && itAt == t.itAt;
        t.meAt = meAt, t.itAt = itAt;
        if (!settled && ++t.placed < 90) {
            break;
        }
        t.placed = 0;
        t.phase = 1, t.tick = 0, t.at = 0, t.chained = t.blocked = false, t.parries = 0, t.since = 0, t.came = -1, t.calm = 0, t.hit = false;
        t.wait = t.showing ? 40 : one.does[0] ? Dice(50, 130) : 0;
        t.guards = one.kind == kConfirm && (Dice(0, 99) < 50);
        t.other = one.other[0] && Dice(0, 99) < 50;
        t.struckMe = t.struckIt = t.parried = 0;
        break;
    }
    case 1: {
        t.tick++, t.since++;
        if (Told() && t.struckMe) {
            fprintf(stderr, "\nstruck: picture %04x tick %d apart %d high %d, me %d\n", static_cast<unsigned>(Ram32(it + sfiii3::kAnimation) & 0xFFFF), t.tick - t.wait, abs(Word(it + sfiii3::kX) - Word(me + sfiii3::kX)), Word(it + sfiii3::kY), static_cast<int>(meNow));
        }
        const int at = t.tick - t.wait;
        if (one.kind == kCombo || one.kind == kConfirm) {
            Steps(one, which, itNow);
            if (one.kind == kConfirm && t.blocked && t.phase == 1) {
                if (t.came >= 16) {
                    End(false, "THEY BLOCKED: KEEP THE SUPER");
                } else if (t.since > 40) {
                    End(true, "BLOCKED, AND YOU STOPPED");
                }
            }
        } else if (one.kind == kParry) {
            t.parries += t.parried;
            if (t.struckMe) {
                // (a tap counts for ten frames: docs/knowledge/GAME.md)
                End(false, meNow == fight::Doing::GuardStun ? "BLOCKED. LET GO OF BACK" : t.tap >= 10 && t.tap < 45 ? "TOO EARLY" : one.miss);
                t.hit = true;
            } else if (at > Long(does) + 6 && itNow == fight::Doing::Free && Word(it + sfiii3::kY) == 0 && t.since > 8) {
                if (t.parries > 0 && at > Long(does) + 20) {
                    End(true, t.parries > 1 ? std::to_string(t.parries) + " PARRIED" : "");
                } else if (at > Long(does) + 150) {
                    End(false, "IT DID NOT REACH YOU");
                }
            }
            t.since = t.parried ? 0 : t.since;
        } else if (one.kind == kAntiAir && t.other) { // (not the jump: only not to be hit)
            if (t.struckMe && meNow != fight::Doing::GuardStun) {
                End(false, "THAT WAS THE OTHER ONE");
            } else if (t.struckMe || t.parried) {
                End(true, "");
            } else if (at > Long(does) + 110) {
                End(true, "");
            }
        } else if (one.kind == kAntiAir) {
            if (t.struckIt && Word(it + sfiii3::kY) > 0) { // (with the move it is about, not only any)
                const bool it_is = Is(one.steps[0].move, which);
                End(it_is, it_is ? "" : one.steps[0].move.which >= 16 ? "NOW WITH THE UPPERCUT" : "NOW CROUCH AND HP");
            } else if (t.struckMe) {
                End(false, meNow == fight::Doing::GuardStun ? "BLOCKED. HIT IT NEXT TIME" : one.miss);
            } else if (t.struckIt) {
                End(false, "THAT HIT BEFORE THE JUMP");
            } else if (at > Long(does) + 20 && itNow == fight::Doing::Free && Word(it + sfiii3::kY) == 0) {
                End(false, "THEY LANDED. PRESS SOONER");
            }
        } else if (one.kind == kPunish) {
            if (t.struckMe && meNow != fight::Doing::GuardStun) {
                End(false, one.miss);
            }
            t.blocked = t.blocked || t.struckMe;
            if (t.phase == 1 && !t.blocked && t.struckIt) {
                End(false, "BLOCK FIRST, THEN HIT");
            } else if (t.phase == 1 && t.blocked) {
                if (t.at == 0 && itNow == fight::Doing::Free) {
                    End(false, "TOO LATE, THEY RECOVERED");
                } else {
                    Steps(one, which, itNow);
                }
            } else if (t.phase == 1 && at > Long(does) + 90) {
                End(false, "IT DID NOT REACH YOU");
            }
        }
        break;
    }
    default:
        t.tick++;
        if (one.kind == kParry && t.hit && t.tick < 16 && t.tap == 0 && !t.showing) {
            t.word = "TOO LATE", t.hit = false;
        }
        if (t.tick > (t.good ? 50 : 80)) {
            t.showing = t.showing && getenv("SOLO_TRIAL_DEMO"); // (once; the checks again and again)
            t.phase = 0, t.tick = 0;
        }
        break;
    }
    if (fresh) {
        t.nextPressed = fresh, t.nextStance = high > 0 ? 8 : now & kDown ? 2 : 5;
    }
    const bool taps = (now & (kLeft | kRight | kDown | kUp)) == (strchr(one.steps[0].does, '2') == one.steps[0].does ? kDown : right ? kRight : kLeft);
    t.tap = taps && !t.taps ? 0 : std::min(t.tap + 1, 999), t.taps = taps;
    t.held = now;
    t.struckMe = t.struckIt = t.parried = 0, t.itWas = itNow;
    // the partner: its own part, and nothing else
    m.players[1] = t.phase == 1 && one.does[0] ? (t.tick > t.wait ? Held(does, t.tick - t.wait - 1, !right) : uint16_t{0}) : uint16_t{0};
    if (one.kind == kConfirm && t.phase != 0) { // (it crouches whether it guards or not: nothing gives it away)
        m.players[1] = static_cast<uint16_t>(kDown | (t.guards ? (right ? kRight : kLeft) : 0));
    }
    if (t.showing) {
        const int from = one.does[0] ? t.wait : 20;
        m.players[0] = t.phase == 1 && t.other ? (right ? kLeft : kRight) : t.phase == 1 && t.tick > from && !(one.kind == kConfirm && t.blocked) ? Held(shown, t.tick - from - 1, right) : uint16_t{0};
        t.held = m.players[0]; // (its presses are the ones judged)
        static uint16_t was = 0;
        if (const uint16_t down = static_cast<uint16_t>(m.players[0] & ~was & buttons); down) {
            t.nextPressed = down, t.nextStance = high > 0 ? 8 : m.players[0] & kDown ? 2 : 5;
        }
        was = m.players[0];
    }
    // both whole again between tries, and the bar full
    if (t.phase == 0) {
        for (int p = 0; p < 2; p++) {
            const uint32_t who = sfiii3::kPlayer[p];
            if (Ram8(who + sfiii3::kLife) < 160 && Ram16(who + sfiii3::kDoing) == 0) {
                SetRam8(who + sfiii3::kLife, 160);
            }
            const uint8_t most = Ram8(sfiii3::kMaxMeterCount[p]);
            if (most && Ram8(sfiii3::kMeterCount[p]) != most && Ram8(sfiii3::kMeterCountShown[p]) != most) {
                SetRam8(sfiii3::kGauge[p], 0), SetRam8(sfiii3::kMeterCount[p], most), SetRam8(sfiii3::kMeterUpdate[p], 1);
            }
        }
    }
}
} // namespace

bool TrialOn() {
    return t.trial >= 0;
}
// Whether a super art is in the drill on: one of its steps, or what the partner does (its stick goes down, forward, down, forward)
bool TrialSuper() {
    if (t.trial < 0) {
        return false;
    }
    const Trial &one = All()[static_cast<size_t>(t.trial)];
    const auto twice = [](const char *presses) {
        std::string ways;
        for (const char *p = presses; p && *p; p = strchr(p, ' ') ? strchr(p, ' ') + 1 : nullptr) {
            if (*p != '5' && (ways.empty() || ways.back() != *p)) {
                ways += *p;
            }
        }
        return ways.find("236236") != std::string::npos;
    };
    return twice(one.does) || twice(one.other) || std::any_of(one.steps.begin(), one.steps.end(), [](const Step &s) { return strstr(s.does, "236236") != nullptr; });
}

void TrialsBeforeFrame(Machine &m) {
    if (static const char *begin = getenv("SOLO_TRIAL"); begin && m.frame > 20) { // (the checks)
        SetFeatureValue("solo_trial", atoi(begin));
        begin = nullptr;
        g_solo.trial(m);
        t.showing = getenv("SOLO_TRIAL_DEMO") != nullptr;
        return;
    }
    if (RunningAhead() != g_ahead) { // (frames that are taken back)
        g_ahead = !g_ahead;
        g_ahead ? g_before = t : t = g_before;
    }
    if (t.trial < 0) {
        return;
    }
    if (!session::InSession() || session::Starts() != t.starts) {
        t = {}; // (over, or another one started)
        return;
    }
    if (static const bool told = getenv("SOLO_TRIAL_LOG") != nullptr; told && t.frames % 50 == 0) {
        fprintf(stderr, "\nT frames %u begun %d boot %d sel %d %d lock %x %x fighting %d p1 %04x\n", t.frames, t.begun, session::Booting(), Ram8(sfiii3::kSelectState[0]), Ram8(sfiii3::kSelectState[1]), Ram8(sfiii3::kLocked[0]), Ram8(sfiii3::kLocked[1]), TheGame().fighting && TheGame().fighting(), m.players[0]);
    }
    if (!t.begun) {
        SetFastForward(true); // (character select and the way to the fight, unseen)
    }
    if (session::Booting()) {
        return;
    }
    const Trial &one = All()[static_cast<size_t>(t.trial)];
    t.frames++;
    const bool press = t.frames % 16 < 3;
    if (Ram8(sfiii3::kLocked[0]) != 0xFF && Ram8(sfiii3::kLocked[1]) != 0xFF) {
        const uint8_t want[2] = {static_cast<uint8_t>(NumberOf(one.me)), static_cast<uint8_t>(one.partner)}, art[2] = {static_cast<uint8_t>(one.art), static_cast<uint8_t>(one.partnerArt)};
        for (int p = 0; p < 2; p++) {
            const uint8_t state = Ram8(sfiii3::kSelectState[p]);
            m.players[p] = 0;
            if (state == 0) {
                m.players[p] = press ? kStart : 0;
            } else if (state >= 2) {
                SetRam8(sfiii3::kChosen[p], want[p]);
                m.players[p] = state < 5 && press ? kPunch1 : 0;
                if (state == 4 && Ram8(sfiii3::kSelectArt[p]) != art[p]) {
                    m.players[p] = press ? kDown : 0;
                }
            }
        }
        return;
    }
    if (!(TheGame().fighting && TheGame().fighting())) {
        m.players[0] = m.players[1] = t.begun || !press ? 0 : kPunch1;
        return;
    }
    if (!t.begun) {
        t.begun = true;
        SetFastForward(false);
    }
    Run(one, m);
}

// Told by training.cpp's reading of the fight: player p parried something, or was hit or guarded it
void TrialParried(int p) {
    t.parried += t.trial >= 0 && p == 0;
}
void TrialStruck(int p) {
    if (t.trial >= 0) {
        (p ? t.struckIt : t.struckMe)++;
    }
}

namespace {
} // namespace

// What is shown over the fight, in the menus' look (port/solo_ui.cpp, DrawBars): the drill. Nothing in free practice (a note on
// where everything is stood there in 0.5.9: taken out, the user, 2026-12-31)
void TrialsHud(std::vector<HudLine> &lines) {
    SoloBars bars;
    if (t.trial < 0) {
        SetBars(std::move(bars));
        return;
    }
    if (!t.begun) {
        SetBars({});
        return;
    }
    const Trial &one = All()[static_cast<size_t>(t.trial)];
    static int shown = -1; // (the drill the bars came for)
    static uint32_t from = 0;
    if (shown != t.trial || t.frames < from) {
        shown = t.trial, from = t.frames;
    }
    bars.name = one.name;
    for (const Step &step : one.steps) {
        bars.steps.push_back(step.does);
    }
    // lit: what is done, and what comes next; after a miss only what was done. (Two that may come: neither)
    const bool ended = t.phase == 2, either = one.other[0] != 0, counts = one.kind == kCombo || one.kind == kConfirm || one.kind == kPunish;
    bars.at = ended ? t.good ? 99 : static_cast<int>(counts ? t.at : 0) : either ? 0 : static_cast<int>(t.phase == 1 ? t.at : 0) + 1;
    if (ended && either) {
        bars.at = 0;
    }
    const bool cleared = t.row >= one.often;
    bars.row = std::min(t.row, one.often), bars.often = one.often;
    bars.side = t.showing ? "WATCH" : cleared ? "CLEARED" : "";
    if (ended) {
        bars.word = t.word.empty() ? "GOOD" : t.word, bars.good = t.good, bars.told = std::min(t.tick, 12);
    }
    if (cleared && !t.showing) {
        bars.note = "ESC OR START: THE NEXT ONE";
    } else if (!t.showing && t.frames - from < 420 && one.why[0]) { // (first what it is good for, then how to see it done)
        bars.note = one.why;
    } else if (t.row == 0 && t.tries < 4 && !t.showing) {
        bars.note = "ESC OR START, THEN SHOW ME: WATCH IT DONE";
    }
    bars.came = static_cast<int>(std::min<uint32_t>(t.frames - from, 40));
    for (HudLine &line : lines) { // (what else stands at the left edge, under the bars)
        if (line.align < 0 && line.x < 0.1f && line.y > 0.2f && line.y < 0.8f) {
            line.y += std::max(0.f, 0.08f * static_cast<float>(one.steps.size()) - 0.14f); // (three steps reach down to where they stand)
        }
    }
    SetBars(std::move(bars));
}

void RegisterSoloTrials(Game &game) {
    std::vector<const char *> names;
    for (const Trial &one : All()) {
        names.push_back(one.name);
    }
    game.features.push_back({"solo_trial", "Drills", "Drill", "The drill chosen in Training.", 0, names});
}

namespace {
[[maybe_unused]] const bool g_ready = [] {
    g_solo.trial = [](Machine &m) {
        ReadCleared();
        const int which = std::clamp(FeatureSetting("solo_trial"), 0, static_cast<int>(All().size()) - 1);
        if (const Trial &to = All()[static_cast<size_t>(which)]; t.trial >= 0 && t.begun && session::InSession() && session::Starts() == t.starts) {
            const Trial &from = All()[static_cast<size_t>(t.trial)];
            if (!strcmp(from.me, to.me) && from.art == to.art && from.partner == to.partner && from.partnerArt == to.partnerArt) { // (the same two: at once)
                t.trial = which, t.phase = t.tick = t.calm = t.row = t.tries = 0, t.showing = false;
                return;
            }
        }
        t = {};
        g_solo.training(m);
        t.trial = which, t.starts = session::Starts();
    };
    g_solo.trialOn = TrialOn;
    g_solo.trialSuper = TrialSuper;
    g_solo.trialNext = [] {
        if (t.trial < 0 || t.row < All()[static_cast<size_t>(t.trial)].often) {
            return std::max(t.trial, 0);
        }
        const auto &all = All();
        const Trial &now = all[static_cast<size_t>(t.trial)];
        for (size_t k = 1; k < all.size(); k++) { // (the same two fighters', until there is no more)
            const size_t n = (static_cast<size_t>(t.trial) + k) % all.size();
            if (!strcmp(all[n].me, now.me) && all[n].partner == now.partner) {
                return static_cast<int>(n);
            }
        }
        return t.trial;
    };
    g_solo.trialShow = [] { t.showing = true, t.phase = t.phase == 1 ? 0 : t.phase, t.calm = 0; };
    g_solo.trialAt = [](int which, SoloTrial &out) {
        if (which < 0 || which >= static_cast<int>(All().size())) {
            return false;
        }
        ReadCleared();
        const Trial &one = All()[static_cast<size_t>(which)];
        out = {one.me, one.kind, one.name, one.help, one.often, g_cleared.count(one.id) != 0, kKeys[one.partner]};
        return true;
    };
    return true;
}();
} // namespace
} // namespace cps3recomp
