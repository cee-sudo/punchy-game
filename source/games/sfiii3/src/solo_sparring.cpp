// SPDX-License-Identifier: GPL-3.0-only
// solo: Sparring, a match against an opponent that plays like a person. It works player 2's stick and buttons and nothing else:
// the match is the game's own two-player one, with the game's rules, and nothing of the fight's memory is written. It is held
// to what a person can do:
//   - it sees the other fighter late (a reaction's time, a little different each time), and only its own fighter at once
//   - a move is made as a hand makes it: each direction held a few frames, now and then wrong
//   - it thinks as a player does: where it stands, whose turn it is, what its moves reach and which are safe (measured), what
//     the other has just missed or been hit by; and it remembers what the other does (gets up pressing buttons, sits and
//     guards, jumps in...) and goes by that
//   - there is one skill, that of strong players (rank A and S), and no easier one (the user, 2026-12-31): what it presses, how it
//     holds the stick and how often it jumps and throws are from their recorded matches (fightcademodding, docs/knowledge/PLAYERS.md)
#include "game.h"
#include "session.h"
#include "sfiii3.h"
#include "system.h"

#include "../../../cps3recomp/port/solo_moves.inc"

#include <algorithm>
#include <iterator>
#include <functional>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

namespace cps3recomp {
bool TourOn(); // (solo_tour.cpp)
void StateLoaded();
bool SparringOn();
void WatchNewMatch(); // (solo_watch.cpp: what hits the player)
void WatchFrame(uint16_t pad, uint16_t theirs);
void WatchPause();
void WatchMatchOver(int won, int lost, bool finished);

namespace {
// What it knows of the moves (solo_bot.inc: measured): the normal attacks, and the special moves and super arts of the move list
struct Normal {
    uint16_t button;
    int crouch, place;                        // (place: 1 close only, 2 from further only)
    int startup, onHit, onBlock, reach;       // frames, frames, frames, from the fighters' middles
    int guard;                                // 0 any, 1 crouching, 2 standing
    int cancels, supers;                      // can be gone on from with a special move; ... with which super arts (bits)
};
struct Skill {
    int move, super, strength;                // its place in the move list; whether a super art; light, medium, hard
    int contact, reach, damage, onHit, onBlock, total, flies; // (flies: a projectile)
};
struct Knows {
    const char *key;
    const Normal *normals;
    size_t normalCount;
    const Skill *skills;
    size_t skillCount;
};
#include "solo_bot.inc"
#include "solo_hands.inc"
#include "solo_taste.inc"

// How good it is: as strong players are. Quick rises, throws got out of and parries are from the replays (PLAYERS.md); the others are set to stay human
struct Habits {
    double quickRise, tech, parry; // of 100
    double eyes, ready;            // frames to see something come; ... that it was waiting for
    double guard, string;          // of 100: guards when it may be hit; stays guarding through a string
    double antiAir, punish;        // of 100 seen: answers a jump; makes use of a mistake
    double combo, confirm, slips;  // of 100: goes on from a hit; stops when it was guarded; a motion comes out wrong
    double wits;                   // 0-1: how much it goes by what the other has been doing
    double judge;                  // pixels: how wrong it is about the distance
    double calm;                   // 0-1: waits for a reason to press a button
    double grabs;                  // times as many throws (D: 1)
    double after;                  // of 100: hits back after its own parry (the replays': PLAYERS.md)
    double wake;                   // of 100: goes at one who is getting up (the replays': D 67, C 69, B 73, A 89 within 65 frames)
};
constexpr Habits kSkill = {62, 14, 30, 20, 15, 66, 82, 64, 94, 94, 88, 2, 0.97, 4, 0.80, 6.0, 58, 92};
constexpr const char *kKeys[] = {"gill", "alex", "ryu", "yun", "dudley", "necro", "hugo", "ibuki", "elena", "oro", "yang", "ken", "sean", "urien", "gouki", "gouki", "chunli", "makoto", "q", "twelve", "remy"};
// From lying on the floor to being free again, the usual way and the quick one (frames, in kKeys' order; measured 2026-12-26 over 24 matches of
// bots; 74 and 48 where there were too few). Some fighters lie a little longer or shorter on their front: whoever plays them learns the rhythm
constexpr int kRise[][2] = {{74, 48}, {66, 48}, {76, 49}, {74, 48}, {74, 48}, {58, 48}, {74, 48}, {59, 41}, {63, 49}, {68, 49}, {56, 40}, {74, 47}, {76, 49}, {75, 50}, {75, 48}, {75, 48}, {74, 48}, {74, 48}, {61, 48}, {58, 48}, {66, 46}};
constexpr uint16_t kLP = kPunch1, kMP = kPunch2, kHP = kPunch3, kLK = kKick1, kMK = kKick2, kHK = kKick3;
constexpr uint16_t kAnyButton = kLP | kMP | kHP | kLK | kMK | kHK;
constexpr uint32_t kCharacterOf = 0x3C0;
constexpr int kDizzy = 25;

struct Step { // held so many frames: the stick as a keypad number (6 towards the other), the buttons
    int dir = 5;
    uint16_t buttons = 0;
    int frames = 1;
    int only = 0; // (a combo's next part: 1 only if what went before touched, 2 only if it was not guarded, for one who looks)
    int wait = 0; // (... and how long it may take to touch: the stick is held there meanwhile)
};
struct Seen { // what there is to see of the other fighter
    int x = 0, y = 0, doing = 0, which = 0;
    bool attacking = false, down = false; // (down: knocked off its feet, or lying)
    bool live = false, crouch = false;    // (its attack can hit now)
    int began = 0;                        // frames since its attack began
    uint16_t button = 0;                  // ... and with which button (what its pose tells who knows the game)
    int shot = -1;                        // how far its nearest projectile is (-1: none)
};

int Word16(uint32_t at) {
    return static_cast<int16_t>(Ram16(at));
}

// Something the other does now and then, as it has come to know it: of so many times, how often. Newer ones count more
struct Habit {
    double often, seen = 4;
    explicit Habit(double first) : often(first) {}
    void Saw(bool did) {
        seen = std::min(seen + 1, 12.0);
        often += ((did ? 1.0 : 0.0) - often) / seen;
    }
};
struct Reads { // of the other, over the whole match
    Habit wakeGuard{0.55}, wakeButton{0.3}, wakeJump{0.12}; // getting up with me near
    Habit guards{0.5}, buttons{0.35}, jumpsOut{0.12};       // under my attack: sits still, presses, leaves
    Habit throwsMe{0.15};                                   // close: throws
    Habit jumpsIn{0.2}, shoots{0.1}, swings{0.3};           // from afar: jumps at me, fireballs, buttons that touch nothing
    Habit crouches{0.75};                                   // guards crouching
    Habit parries{0.03};
};

class Fighter {
public:
    explicit Fighter(int side) : m_me(side) {}
    void Meet(uint32_t seed) { // someone new to play against
        m_dice.seed(seed);
        // Its way of playing, to be seen within a round: one thing it likes more than others do
        static constexpr struct {
            const char *name;
            double share, bold, jumpy, grabs, keeps;
        } kStyles[] = {
            {"a bit of everything", 30, 0.55, 0.8, 0.50, 0.2},
            {"rushes in", 18, 1.00, 0.6, 0.35, 0.0},
            {"waits", 16, 0.08, 0.35, 0.30, 0.4},
            {"jumps", 14, 0.60, 2.4, 0.30, 0.1},
            {"grabs", 12, 0.80, 0.4, 2.50, 0.0},
            {"keeps away", 10, 0.10, 0.4, 0.15, 2.0},
        };
        // (each fighter's own: how the 3rd Strike community describes them being played, not measured. In kKeys' order)
        static constexpr int kOwn[] = {0, 4, 0, 1, 1, 5, 4, 3, 2, 3, 1, 1, 1, 0, 5, 5, 2, 1, 2, 3, 5};
        static_assert(std::size(kOwn) == std::size(kKeys));
        static const char *asked = std::getenv("SOLO_SPAR_STYLE"); // (the checks: this one)
        const int most = static_cast<int>(std::size(kStyles)) - 1, choice = TourOn() ? 0 : FeatureValue("solo_style"); // (0: its own; then kStyles; then any)
        const auto *style = &kStyles[0];
        if (asked) {
            style = &kStyles[std::clamp(std::atoi(asked), 0, most)];
        } else if (choice == 0) {
            const int who = Ram8(sfiii3::kChosen[m_me]);
            style = &kStyles[who < static_cast<int>(std::size(kOwn)) ? kOwn[who] : 0];
        } else if (choice <= most + 1) {
            style = &kStyles[choice - 1];
        } else {
            double left = Roll(100);
            for (const auto &s : kStyles) {
                if ((left -= s.share) < 0) {
                    style = &s;
                    break;
                }
            }
        }
        m_bold = std::clamp(Bell(style->bold, 0.08), 0.08, 1.0); // (goes at the other, or waits for it)
        m_jumpy = std::max(0.05, style->jumpy * std::exp(Bell(0, 0.2)));
        m_grabs = std::max(0.1, kSkill.grabs * style->grabs * std::exp(Bell(0, 0.2)));
        m_keeps = std::max(0.0, Bell(style->keeps, 0.08));
        // (who high-level players were recorded with plays as they do: solo_taste.inc; a way of playing asked for still goes before it)
        m_taste = nullptr;
        static const bool plain = std::getenv("SOLO_SPAR_PLAIN") != nullptr; // (the checks: as it was without)
        for (const Taste &t : kTastes) {
            if (const int who = Ram8(sfiii3::kChosen[m_me]); !plain && who < static_cast<int>(std::size(kKeys)) && !strcmp(t.key, kKeys[who])) {
                m_taste = &t;
            }
        }
        if (m_taste && !asked && choice == 0) {
            m_bold = std::clamp(Bell(1.0 - (m_taste->distance - 83) * 0.012, 0.08), 0.2, 1.0);
            m_jumpy = std::max(0.05, m_taste->jumps * kJumpy * std::exp(Bell(0, 0.2)));
            m_grabs = std::max(0.1, kSkill.grabs * m_taste->throws * kGrabby * std::exp(Bell(0, 0.2)));
        }
        m_reads = {};
        Round();
    }
    void Round() {
        m_steps.clear();
        m_age = 0;
        m_next = 14 + Roll(24);
        m_hurt = m_down = m_thrown = m_wasAir = m_guarding = false;
        m_jumpSeen = m_swingSeen = m_shotSeen = false;
        m_guard = m_rise = 0;
        m_watch = Watch::None;
        m_mine = nullptr;
        m_test = Test::None;
    }
    uint16_t Frame(uint16_t othersPad) {
        const uint32_t me = sfiii3::kPlayer[m_me], other = sfiii3::kPlayer[1 - m_me];
        Look(other, me, othersPad);
        m_age++;
        const Seen &now = At(static_cast<int>(kSkill.eyes)); // (what it knows of the other)
        const Seen &where = At(7);                         // (where the other is: followed with the eyes, so sooner)
        m_x = Word16(me + sfiii3::kX);
        m_right = Word16(other + sfiii3::kX) > m_x;
        const int far = std::abs(where.x - m_x);
        const int left = Word16(sfiii3::kCameraLeft[0]) - 164 + 24, right = Word16(sfiii3::kCameraRight[0]) + 164 - 24; // (the walls: battle.cpp's Back)
        m_back = m_right ? m_x - left : right - m_x, m_theirBack = m_right ? right - where.x : where.x - left;
        const int y = Word16(me + sfiii3::kY);
        const int doing = Ram16(me + sfiii3::kDoing), which = Ram16(me + sfiii3::kWhich);
        const uint8_t guarding = Ram8(me + sfiii3::kBlocking); // (1-4 while guarding: its "doing" is then 1 as well, reactions 4-6; hits are 12 and up: measured)
        const bool guards = (guarding > 0 && guarding < 5) || (doing == 1 && which < 8), hurt = doing == 1 && !guards, thrown = Ram8(me + sfiii3::kThrown) != 0;
        Learn(far, thrown, y);

        // Dazed: the stick and buttons shaken, as fast as a hand does
        if (hurt && which == kDizzy) {
            return m_age / 3 % 2 ? Pad({m_age / 6 % 2 ? 4 : 6, static_cast<uint16_t>(kLP | kLK), 1}) : 0;
        }
        // Caught in a throw: got out of or not (more often by one who has been thrown before)
        if (thrown && !m_thrown) {
            m_steps.clear();
            if (Of100(kSkill.tech * (0.7 + kSkill.wits * m_reads.throwsMe.often * 2))) {
                m_steps = {{5, static_cast<uint16_t>(kLP | kLK), 3}};
            }
        }
        m_thrown = thrown;
        // Its own parry: what it was for (everything stands still some 16 frames then: long enough to have it ready)
        const bool parried = Ram16(me + sfiii3::kHurtStop) == 0xFFF1;
        if (parried && !m_didParry && y <= 0) {
            m_steps.clear();
            m_guard = 0;
            if (Of100(kSkill.after) && Take(far, 16)) {
                m_steps.insert(m_steps.begin(), Step{5, 0, 15});
                Tell("PARRIED", far, y);
            }
        }
        m_didParry = parried;
        if (hurt && !m_hurt) {
            Tell("hit", far, y);
            m_steps.clear();
            m_mine = nullptr;
            m_guard = Of100(kSkill.string) ? 200 : 0; // (held until it is over: below)
            m_mash = !m_guard && Of100(30);
        }
        if (hurt && y > 0) {
            m_wasAir = true;
        }
        if (hurt && m_wasAir && y <= 0 && !m_down) { // (on the floor: up at once, or not)
            m_down = true;
            m_rise = Of100(kSkill.quickRise) ? 14 : 0;
            m_wake = true;
            m_guard = 0;
        }
        if (m_rise > 0) {
            m_rise--;
            return Pad({m_rise / 2 % 2 ? 5 : 2, 0, 1});
        }
        if (!hurt && m_hurt) { // (free again)
            m_guard = m_guard > 0 ? 6 + Roll(12) : 0;
            if (m_down) {
                m_down = m_wasAir = false;
                GetUp(far);
            }
        }
        m_wasAir &= hurt;
        m_hurt = hurt;
        if (hurt) {
            return m_guard > 0 || m_down ? Pad({m_idle == 4 ? 4 : 1, 0, 1}) : m_mash && m_age / 4 % 2 ? Pad({2, kLK, 1}) : 0;
        }
        // Guarding: it knows what it is guarding, and what it can do about it once free
        if (guards) {
            if (!m_guarding) {
                Tell("guarded", far, y);
                m_high = Of100(12);
                m_steps.clear();
                m_guard = Of100(kSkill.string) ? 200 : 4 + Roll(8);
            }
            m_guarding = true;
            const Seen &seen = At(8);
            m_met = seen.doing == 4 ? seen : m_met;
        } else if (m_guarding) {
            m_guarding = false;
            m_guard = 0;
            AfterGuard(far);
        }
        if (y <= 0 && !guards && doing == 0) {
            See(now, far);
            Stop(far);
        }
        if (m_guard > 0) {
            m_guard--;
            return Pad({m_standing || now.y > 20 || (guards && m_high) ? 4 : 1, 0, 1});
        }
        if (!m_steps.empty()) {
            return Play(me);
        }
        if (y > 0 || doing != 0) { // (its own move is still going on: it sees what came of it, and has a next one ready)
            if (doing == 4 && Ram8(me + sfiii3::kCancelHit) != 0) {
                m_touched = m_age;
                m_wasHit = Ram16(other + sfiii3::kDoing) == 1 && Ram16(other + sfiii3::kWhich) >= 8;
            }
            m_next = m_age - m_touched < 40 ? 1 + Roll(static_cast<int>(12 - 9 * kSkill.wits)) : 3 + Roll(8);
            m_piece = nullptr; // (a new one from where it then stands)
            return y > 0 ? 0 : Pad({During(), 0, 1});
        }
        if (--m_next > 0) {
            return Pad({Idle(far), 0, 1});
        }
        Decide(far);
        return m_guard > 0 ? Pad({m_standing ? 4 : 1, 0, 1}) : m_steps.empty() ? 0 : Play(me);
    }

private:
    enum class Watch { None, Jump, Swing }; // what it is waiting for (seen sooner)
    enum class Test { None, Wake, Pressure };
    using Choices = std::vector<std::pair<double, std::function<void()>>>;

    int Roll(int n) {
        return static_cast<int>(m_dice() % static_cast<unsigned>(std::max(n, 1)));
    }
    bool Of100(double p) {
        return Roll(10000) < p * 100;
    }
    double Bell(double middle, double wide) {
        return std::normal_distribution<double>(middle, wide)(m_dice);
    }
    void Choose(const Choices &all) { // (each as likely as its weight)
        double sum = 0;
        for (const auto &c : all) {
            sum += std::max(c.first, 0.0);
        }
        double at = Roll(1000000) / 1000000.0 * sum;
        for (const auto &c : all) {
            at -= std::max(c.first, 0.0);
            if (at < 0) {
                c.second();
                return;
            }
        }
    }
    // What it has come to know, against what anyone would think: `first` as far as its wits do not reach
    double Read(const Habit &h, double first) const {
        return first + (h.often - first) * kSkill.wits;
    }
    void Tell(const char *what, int far, int y) const {
        if (static const bool told = getenv("SOLO_SPAR_LOG") != nullptr; told) {
            fprintf(stderr, "%d %d %s: far %d y %d plan %s steps %d | wake %.2f/%.2f press %.2f jumps %.2f throws %.2f swings %.2f\n", m_me, m_age, what, far, y, m_plan, static_cast<int>(m_steps.size()),
                    m_reads.wakeGuard.often, m_reads.wakeButton.often, m_reads.buttons.often, m_reads.jumpsIn.often, m_reads.throwsMe.often, m_reads.swings.often);
        }
    }
    void Look(uint32_t other, uint32_t me, uint16_t pad) {
        Seen s;
        s.x = Word16(other + sfiii3::kX), s.y = Word16(other + sfiii3::kY);
        s.doing = Ram16(other + sfiii3::kDoing), s.which = Ram16(other + sfiii3::kWhich);
        s.attacking = Ram8(other + sfiii3::kAttacking) != 0 || s.doing == 4;
        s.live = Ram8(other + sfiii3::kAttackLive) != 0;
        s.down = Ram8(other + 0x20E) == 0x26 || (s.doing == 1 && s.y > 0); // (its pose, 0x26 lying on the floor: computer_entry.cpp)
        const Seen &was = At(0);
        if (s.doing == 4) {
            const bool fresh = was.doing != 4 || was.which != s.which || Ram16(other + sfiii3::kStep) < m_otherStep;
            s.began = fresh ? 0 : was.began + 1;
            s.button = fresh ? static_cast<uint16_t>((pad | m_padWas) & kAnyButton) : was.button;
            s.crouch = fresh ? (pad & kDown) != 0 : was.crouch;
        }
        m_otherStep = Ram16(other + sfiii3::kStep);
        m_padWas = pad;
        // (the other on the floor: for how long, and whether it is getting up the quick way)
        const uint8_t quick = Ram8(other + 0x403);
        if (s.down && s.y <= 0) {
            m_quick |= m_quickWas == 1 && quick == 0;
            if (++m_floor == 1) {
                m_pressing = Of100(kSkill.wake * (0.8 + 0.4 * m_bold)); // (goes at it as it gets up, or lets it: Decide)
            }
        } else {
            m_quick = false, m_floor = 0;
        }
        m_quickWas = quick;
        // (its projectiles: the game's third list of objects; training.cpp's Projectiles)
        int at = Word16(0x02068A96 + 6);
        for (int n = 0; at >= 0 && at < 128 && n < 30; n++) {
            const uint32_t base = 0x02028990 + static_cast<uint32_t>(at) * 0x800;
            if (Ram8(base + 2) == 1 - m_me && Ram32(base + 0x2A0) != 0) {
                const int far = std::abs(Word16(base + sfiii3::kX) - Word16(me + sfiii3::kX));
                s.shot = s.shot < 0 ? far : std::min(s.shot, far);
            }
            at = Word16(base + 0x1C);
        }
        m_seen[static_cast<size_t>(m_head = (m_head + 1) % static_cast<int>(m_seen.size()))] = s;
    }
    const Seen &At(int ago) const {
        const int n = static_cast<int>(m_seen.size());
        return m_seen[static_cast<size_t>((m_head - std::min({ago, n - 1, m_age}) + n) % n)];
    }
    // The other's habits noticed: each time it was put to something, what it did (seen as late as everything)
    void Learn(int far, bool thrown, int y) {
        const Seen &s = At(10), &before = At(11);
        const bool began = s.doing == 4 && s.began == 0;
        if (thrown && !m_thrown) {
            m_reads.throwsMe.Saw(true);
        } else if (m_age % 90 == 0 && far < 80 && s.doing != 1) {
            m_reads.throwsMe.Saw(false);
        }
        if (before.down && !s.down) {
            m_test = far < 130 ? Test::Wake : Test::None, m_testAge = m_age;
        }
        if (m_test != Test::None) {
            const int since = m_age - m_testAge;
            const bool button = began, jump = s.y > 12 && s.doing != 1;
            if (button || jump || since > 32) {
                if (m_test == Test::Wake) {
                    m_reads.wakeButton.Saw(button), m_reads.wakeJump.Saw(jump), m_reads.wakeGuard.Saw(!button && !jump);
                } else {
                    m_reads.buttons.Saw(button), m_reads.jumpsOut.Saw(jump), m_reads.guards.Saw(!button && !jump);
                }
                m_test = Test::None;
            }
        }
        if (s.doing == 1 && s.which < 8 && before.doing != 1) { // (it guarded something of mine)
            m_reads.crouches.Saw(Ram8(sfiii3::kPlayer[1 - m_me] + sfiii3::kBlocking) != 1 && (m_padWas & kDown) != 0);
            if (m_test == Test::None) {
                m_test = Test::Pressure, m_testAge = m_age + 14;
            }
        }
        if (Ram16(sfiii3::kPlayer[1 - m_me] + sfiii3::kHurtStop) == 0xFFF1 && m_age - m_parried > 30) {
            m_parried = m_age;
            m_reads.parries.Saw(true);
        } else if (began && m_age % 5 == 0) {
            m_reads.parries.Saw(false);
        }
        // From further away, about once a second: what it does there
        if (s.y > 12 && before.y <= 12 && s.doing != 1) {
            m_jumped = far > 85;
        }
        m_swung |= began && far > 88 && far < 230 && s.which < 16;
        m_shot |= s.shot >= 0;
        if (far > 90 && ++m_apart >= 70) {
            m_reads.jumpsIn.Saw(m_jumped), m_reads.swings.Saw(m_swung), m_reads.shoots.Saw(m_shot);
            m_apart = 0, m_jumped = m_swung = m_shot = false;
        }
        (void)y;
    }

    uint16_t Pad(const Step &s) {
        m_lastDir = s.dir;
        const bool towards = s.dir % 3 == 0, back = s.dir % 3 == 1;
        uint16_t out = s.buttons;
        out |= s.dir >= 7 ? kUp : s.dir <= 3 ? kDown : 0;
        out |= towards ? (m_right ? kRight : kLeft) : back ? (m_right ? kLeft : kRight) : 0;
        return out;
    }
    uint16_t Play(uint32_t me) {
        Step &s = m_steps.front();
        if (s.only) { // (it hit or was guarded, or missed: one who looks stops)
            const uint32_t other = sfiii3::kPlayer[1 - m_me];
            const bool touched = Ram8(me + sfiii3::kCancelHit) != 0;
            if (!touched && s.wait > 0 && Ram16(me + sfiii3::kDoing) == 4) {
                s.wait--;
                return Pad({s.dir, 0, 1});
            }
            const bool stood = Ram16(other + sfiii3::kDoing) != 1 || Ram16(other + sfiii3::kWhich) < 8; // (guarded)
            if ((!touched && Of100(70 + kSkill.confirm / 4)) || (s.only == 2 && stood && Of100(kSkill.confirm))) {
                Tell(touched ? "stops, guarded" : "stops, missed", 0, 0);
                m_steps.clear();
                m_next = 1;
                return 0;
            }
            Tell("goes on", 0, 0);
            s.only = 0;
        }
        // (walking up to do something, and the other jumps or comes in reach of its own: sooner, or not at all)
        const uint16_t out = Pad(s);
        if (--s.frames <= 0) {
            m_steps.erase(m_steps.begin());
            if (m_steps.empty()) {
                m_next = 1 + Roll(static_cast<int>(10 - 6 * kSkill.wits));
            }
        }
        return out;
    }
    // ---- Its hand on the stick while nothing is decided: as strong players moved theirs (solo_hands.inc) ----
    enum class Way { Any, Closer, Away, Guarded, Still };
    // One of the pieces from so far away; of a few, the one that goes the wanted way most
    const uint8_t *Piece(int far, Way way) {
        const int *of = kHandsOf[far < 88 ? 0 : far < 165 ? 1 : 2];
        const uint8_t *best = nullptr;
        double most = -1e9;
        for (int n = way == Way::Any ? 3 : 5; n > 0; n--) {
            const uint8_t *piece = kHands + kHandStart[of[0] + Roll(of[1])];
            double sum = 0, all = 0;
            for (const uint8_t *q = piece; *q; q += 2) {
                const int dir = q[0], frames = q[1];
                all += frames;
                sum += frames * (way == Way::Closer ? (dir % 3 == 0) - (dir % 3 == 1) - (dir < 3) * 0.3
                                 : way == Way::Away ? (dir == 4 || dir == 7) * 1.0 - (dir % 3 == 0)
                                 : way == Way::Guarded ? (dir == 1 || dir == 4) * 1.0 - (dir > 6) * 4.0
                                                       : (dir < 3 || dir == 5) * 1.0 - (dir > 6) * 4.0);
            }
            sum = (way == Way::Any ? 0 : sum) + (piece[0] == m_lastDir ? 0.4 * all : 0); // (rather one that goes on from what is held)
            if (all > 0 && sum / all > most) {
                most = sum / all, best = piece;
            }
        }
        return best;
    }
    // Moves so for about so many frames
    void Move(int far, Way way, int frames) {
        for (const uint8_t *q = Piece(far, way); q && *q && frames > 0; q += 2) {
            Hold(q[0], std::min<int>(q[1], frames));
            frames -= q[1];
        }
        if (frames > 0 && way == Way::Closer) {
            Hold(6, frames);
        }
    }
    int Idle(int far) {
        if (!m_piece || !*m_piece) {
            m_piece = Piece(far, Way::Any), m_pieceAt = 0;
            m_wary = Of100(kSkill.guard);
        }
        const int dir = m_piece ? m_piece[0] : 5;
        if (m_piece && ++m_pieceAt >= m_piece[1]) {
            m_piece += 2, m_pieceAt = 0;
        }
        const bool open = dir != 1 && dir != 4;
        return Threatened(far) && open && m_wary ? m_idle : dir > 6 ? 5 : dir; // (jumps are decided on)
    }
    // During its own move: nothing for a moment, then mostly back again, high or low, as people do
    int During() {
        if (--m_duringFor <= 0) {
            const int r = Roll(100);
            m_during = r < 42 ? 5 : r < 72 ? 4 : r < 88 ? 1 : r < 95 ? 6 : 2;
            m_duringFor = 12 + Roll(28);
        }
        return m_during;
    }
    void Hold(int dir, int frames) {
        m_steps.push_back({dir, 0, std::max(frames, 1)});
    }
    void Press(int dir, uint16_t buttons, int frames = 3, int only = 0) {
        m_steps.push_back({dir, buttons, frames, only, only ? 8 : 0});
    }
    void Guard(int frames, bool standing) {
        m_steps.clear();
        m_guard = frames, m_standing = standing;
    }

    // ---- What it has ----
    static const Knows *Known(int side) {
        const int number = Ram16(sfiii3::kPlayer[side] + kCharacterOf);
        for (const Knows &k : kKnows) {
            if (number >= 0 && number < static_cast<int>(std::size(kKeys)) && !strcmp(k.key, kKeys[number])) {
                return &k;
            }
        }
        return &kKnows[0];
    }
    const port::SoloCharacter *Me() const {
        for (const auto &c : port::kSoloCharacters) {
            if (!strcmp(c.key, Known(m_me)->key)) {
                return &c;
            }
        }
        return nullptr;
    }
    // ---- What its fighter is played with, by people (solo_taste.inc) ----
    static constexpr double kJumpy = 0.1, kGrabby = 0.3; // (from how often a minute to its own numbers: set with tools/botwatch.py)
    static int Band(int far) {
        return far < 88 ? 0 : far < 165 ? 1 : 2;
    }
    static int Finger(uint16_t button) {
        const std::array all{kLP, kMP, kHP, kLK, kMK, kHK};
        return static_cast<int>(std::find(all.begin(), all.end(), button) - all.begin()) % 6;
    }
    // A button as often as they press it from here, of those that are good for it (nullptr: not known)
    template <typename F>
    const Normal *Favoured(int far, F good) {
        if (!m_taste) {
            return nullptr;
        }
        const Knows *k = Known(m_me);
        const auto &shares = m_taste->ground[Band(far)];
        double all = 0;
        const auto share = [&](const Normal &n) { return n.button & (n.button - 1) || !good(n) ? 0.0 : static_cast<double>(shares[n.crouch != 0][Finger(n.button)]); };
        for (size_t i = 0; i < k->normalCount; i++) {
            all += share(k->normals[i]);
        }
        if (all < 8) { // (what they use here does not serve: as the frame data says)
            return nullptr;
        }
        double left = all * Roll(10000) / 10000.0;
        for (size_t i = 0; i < k->normalCount; i++) {
            if (const double s = share(k->normals[i]); s > 0 && (left -= s) < 0) {
                return &k->normals[i];
            }
        }
        return nullptr;
    }
    double Specials(int far, double swings, double without) const { // (how often a special move, beside so many buttons)
        const double share = m_taste ? m_taste->special[Band(far)] / 100.0 : 0;
        return m_taste ? swings * share / std::max(0.3, 1 - share) : without;
    }
    bool Is(const char *key) const {
        return !strcmp(Known(m_me)->key, key);
    }
    // The best of its normal attacks for something: the highest `worth` (0: not for it)
    template <typename F>
    const Normal *Best(F worth, bool any = false) const {
        const Knows *k = Known(m_me);
        const Normal *best = nullptr;
        double most = 0;
        for (size_t i = 0; i < k->normalCount; i++) {
            double w = worth(k->normals[i]);
            if (m_taste && !any && w > 0) { // (a button that people leave alone is rarely the answer)
                const auto press = [&](int band) { const int f = Finger(k->normals[i].button); return static_cast<int>(m_taste->ground[band][k->normals[i].crouch != 0][f]); };
                w *= k->normals[i].button & (k->normals[i].button - 1) ? 1 : 0.55 + 0.045 * std::min(10, std::max({press(0), press(1), press(2)}));
            }
            if (w > most) {
                most = w, best = &k->normals[i];
            }
        }
        return best;
    }
    // The other's attack, as measured (none: a special move, or not known)
    const Normal *Theirs(const Seen &s, int far) const {
        const Knows *k = Known(1 - m_me);
        if (s.which >= 16) {
            return nullptr;
        }
        for (size_t i = 0; i < k->normalCount; i++) {
            const Normal &n = k->normals[i];
            if (n.button == s.button && (n.crouch != 0) == s.crouch && (n.place == 0 || (n.place == 1) == (far < 72))) {
                return &n;
            }
        }
        return nullptr;
    }
    static int Stun(uint16_t button) { // about how long a normal attack's hit or guard holds (light, medium, hard)
        return button & (kLP | kLK) ? 11 : button & (kMP | kMK) ? 15 : 19;
    }
    int TheirReach() const {
        const Knows *k = Known(1 - m_me);
        int most = 100;
        for (size_t i = 0; i < k->normalCount; i++) {
            most = std::max(most, k->normals[i].reach);
        }
        return std::min(most, 150);
    }
    bool Threatened(int far) const {
        const Seen &s = At(9);
        return far < TheirReach() + 12 && !s.down && s.doing != 1;
    }

    // ---- What it does ----
    // A move of the move list, done from its written input ("QCF + P")
    bool Do(int place, bool super, int strength, bool after = false) {
        const port::SoloCharacter *c = Me();
        if (!c || place < 0) {
            return false;
        }
        const std::string in = (super ? c->supers[place] : c->moves[place]).input ? (super ? c->supers[place] : c->moves[place]).input : "";
        const auto has = [&](const char *what) { return in.find(what) != std::string::npos; };
        if (in.empty() || in.rfind("in air", 0) == 0) {
            return false;
        }
        const bool punch = has("+ P") || has("mash P");
        const uint16_t button = punch ? std::array{kLP, kMP, kHP}[static_cast<size_t>(strength)] : std::array{kLK, kMK, kHK}[static_cast<size_t>(strength)];
        std::vector<int> way;
        if (has("charge B")) {
            Hold(1, 48 + Roll(16));
            way = {6};
        } else if (has("charge D")) {
            Hold(1, 48 + Roll(16));
            way = {9};
        } else if (has("720")) {
            way = {6, 3, 2, 1, 4, 7, 6, 3, 2, 1, 4, 7, 8};
        } else if (has("360")) {
            way = {6, 3, 2, 1, 4, 7, 8};
        } else if (has("QCF x2")) {
            way = {2, 3, 6, 2, 3, 6};
        } else if (has("QCF")) {
            way = {2, 3, 6};
        } else if (has("QCB")) {
            way = {2, 1, 4};
        } else if (has("HCF")) {
            way = {4, 1, 2, 3, 6};
        } else if (has("HCB")) {
            way = {6, 3, 2, 1, 4};
        } else if (has("DP")) {
            way = {6, 2, 3};
        } else if (in.rfind("mash", 0) == 0) {
            for (int n = 0; n < 6; n++) {
                Press(5, button, 3, after && !n ? 1 : 0);
                Hold(5, 3);
            }
            return true;
        } else {
            return false;
        }
        if (way.size() > 2 && Of100(kSkill.slips * (super ? 1.2 : 1.0))) { // (a direction missed)
            way.erase(way.begin() + 1 + Roll(static_cast<int>(way.size()) - 1));
        }
        for (size_t i = 0; i < way.size(); i++) {
            const bool last = i + 1 == way.size();
            m_steps.push_back({way[i], last ? button : uint16_t{0}, last ? 3 : after || way.size() > 5 ? 2 : 2 + Roll(2), after && last ? 2 : 0, after ? 12 : 0});
        }
        if (has("mash")) {
            for (int n = 0; n < 8; n++) {
                Hold(5, 3);
                Press(5, button, 3);
            }
        }
        return true;
    }
    bool Charge(const Skill &s) const {
        const port::SoloCharacter *c = Me();
        const char *in = c ? (s.super ? c->supers[s.move] : c->moves[s.move]).input : nullptr;
        return in && strstr(in, "charge");
    }
    // The special move (or its super art) with the most `worth`
    template <typename F>
    const Skill *BestSkill(F worth) {
        const Knows *k = Known(m_me);
        const Skill *best = nullptr;
        double most = 0;
        for (size_t i = 0; i < k->skillCount; i++) {
            const Skill &s = k->skills[i];
            if (s.move < 0 || (s.super && (Ram8(sfiii3::kMeterCount[m_me]) == 0 || Ram8(sfiii3::kArt[m_me]) != s.move))) {
                continue;
            }
            if (const double w = worth(s) * (0.8 + Roll(400) / 1000.0); w > most) {
                most = w, best = &s;
            }
        }
        return best;
    }
    void Use(const Normal &n, int only = 0) {
        m_mine = &n;
        Tell(n.crouch ? "crouching button" : "button", n.button, n.reach);
        Press(n.crouch ? 2 : 5, n.button, 3, only);
    }
    // What a hit is gone on with
    void GoOn(const Normal &n) {
        const int stun = Stun(n.button) + 3; // (from the moment it touches)
        const int art = Ram8(sfiii3::kArt[m_me]);
        const Skill *s = BestSkill([&](const Skill &s) -> double {
            if (Charge(s) || s.contact > stun || s.onHit < -12) {
                return 0;
            }
            if (s.super) {
                return n.supers >> art & 1 ? s.damage * (0.9 + kSkill.wits * 0.4) : 0;
            }
            return !n.cancels ? 0 : !m_taste || s.move > 3 ? s.damage : s.damage * (0.7 + 0.03 * m_taste->after[s.move][s.strength]);
        });
        if (s) {
            const size_t had = m_steps.size();
            Hold(n.crouch ? 2 : 5, 1);
            if (!Do(s->move, s->super != 0, s->strength, true)) {
                m_steps.resize(had);
            }
        }
    }
    // The most it can get in `frames` frames from `far` (a mistake made use of)
    bool Take(int far, int frames) {
        // (its super art or a special move by itself, where nothing else reaches)
        const Normal *n = Best([&](const Normal &n) -> double {
            const int walk = std::max(0, far - n.reach + 14) / 3;
            if (n.startup + walk > frames || walk > 14 || n.place == 1 + (far - walk * 3 < 72) || (n.button & (n.button - 1))) {
                return 0;
            }
            return Stun(n.button) * 0.7 + (n.cancels ? 18 : 0) + (n.supers >> Ram8(sfiii3::kArt[m_me]) & 1 && Ram8(sfiii3::kMeterCount[m_me]) ? 16 : 0) + (n.onHit >= 50 ? 8 : 0) - walk;
        }, true); // (a mistake made use of: whatever gets the most)
        const Skill *s = BestSkill([&](const Skill &s) -> double {
            return s.contact + 7 <= frames && s.reach >= far && !s.flies && !Charge(s) ? s.damage + (s.super ? (n ? -10 : 10) : 0) : 0;
        });
        if (s && (!n || (n->startup > 6 && !n->cancels && Of100(60)) || (s->super && Of100(30 + 50 * kSkill.wits)))) {
            return Do(s->move, s->super != 0, s->strength);
        }
        if (!n) {
            return false;
        }
        if (far > n->reach - 10) {
            Hold(6, std::max(1, (far - n->reach + 14) / 3));
        }
        Use(*n);
        if (Of100(kSkill.combo)) {
            GoOn(*n);
        }
        return true;
    }
    void Throw(int far) {
        if (far > 66) {
            Hold(6, 2 + (far - 60) / 3);
        }
        Press(Of100(50) ? 6 : 4, static_cast<uint16_t>(kLP | kLK), 4);
        Hold(5, 4);
    }
    void Jump(bool towards, bool attack = true) {
        Hold(towards ? 9 : Of100(60) ? 8 : 7, 5);
        if (attack) {
            int dir = 5, finger = std::array{5, 4, 2, 5}[static_cast<size_t>(Roll(4))], at = 25 + Roll(7);
            if (m_taste) { // (Yun's dive, Necro's drill, Ken's medium kick: each at its own moment)
                for (int n = 0, left = Roll(100); n < 12 && left >= 0; n++) {
                    if ((left -= m_taste->air[n / 6][n % 6]) < 0) {
                        dir = n < 6 ? 5 : 2, finger = n % 6, at = m_taste->airAt[n / 6][n % 6] - 1 + Roll(4);
                    }
                }
            }
            Hold(5, std::max(1, at - 5));
            Press(dir, std::array{kLP, kMP, kHP, kLK, kMK, kHK}[static_cast<size_t>(finger)], 4);
            if (towards) { // (down on it: gone on with, or thrown)
                Hold(5, 8 + Roll(5));
                if (Of100(25 + 40 * kSkill.wits * m_reads.guards.often)) {
                    Throw(60);
                } else if (const Normal *n = Best([](const Normal &n) { return n.crouch && n.startup < 9 ? n.cancels * 10 + Stun(n.button) * 0.5 : 0.0; })) {
                    Use(*n);
                    if (Of100(kSkill.combo)) {
                        GoOn(*n);
                    }
                }
            }
        }
    }
    void Dash() {
        Hold(6, 3), Hold(5, 3), Hold(6, 3), Hold(5, 11);
    }
    // Something against a jump: what its fighter has for it (GAME.md, Anti-air timing: measured for all 19)
    bool AntiAir(int far, int up) {
        const Skill *s = BestSkill([&](const Skill &s) -> double {
            const port::SoloCharacter *c = Me();
            const char *in = c && !s.super ? c->moves[s.move].input : nullptr;
            const bool rises = in && ((!strncmp(in, "DP", 2) && !Is("makoto") && !Is("elena")) || (Is("elena") && !strncmp(in, "DP + K", 6)) || (Is("yun") && !strncmp(in, "DP + K", 6)));
            return rises ? s.damage : 0;
        });
        if (s && Of100(82) && far < 125) {
            return Do(s->move, false, s->strength);
        }
        static constexpr struct { const char *key; int dir; uint16_t button; int from; } kUps[] = { // (from: frames into the jump)
            {"chunli", 5, kMK, 13}, {"alex", 5, kMP, 18}, {"yang", 5, kMK, 11}, {"twelve", 5, kHP, 16}};
        for (const auto &u : kUps) {
            if (Is(u.key)) {
                Hold(5, u.from - up);
                Press(u.dir, u.button);
                return true;
            }
        }
        if (Is("q") || Is("hugo")) {
            return false; // (nothing of theirs worked: guarded)
        }
        Hold(2, std::max(1, 12 - up));
        Press(2, kHP, 4);
        return true;
    }

    // What it notices, late: the moment it does it answers or not
    void See(const Seen &late, int far) {
        const Seen &ready = At(static_cast<int>(kSkill.ready));
        // A jump at it
        const Seen &j = m_watch == Watch::Jump || m_reads.jumpsIn.often > 0.4 ? ready : late;
        const bool jump = j.y > 12 && j.doing != 1 && far < 190;
        if (jump && !m_jumpSeen) {
            const double keen = kSkill.antiAir + (96 - kSkill.antiAir) * kSkill.wits * std::max(0.0, m_reads.jumpsIn.often - 0.25); // (one who has been jumped at is waiting for the next)
            m_steps.clear();
            m_plan = "jump seen";
            if (Of100(keen) && AntiAir(far, static_cast<int>(&j == &ready ? kSkill.ready : kSkill.eyes))) {
            } else if (Of100(kSkill.parry)) {
                m_steps = {{5, 0, 2 + Roll(8)}, {6, 0, 3}, {5, 0, 12}};
            } else if (Of100(kSkill.guard + 12)) {
                Guard(20 + Roll(12), true);
            } else if (far < 90) {
                Hold(6, 10 + Roll(8)); // (walked under)
            }
        }
        m_jumpSeen = jump;
        // An attack that touched nothing: its end is the time to strike
        const Seen &a = m_watch == Watch::Swing ? ready : late;
        const int ago = static_cast<int>(&a == &ready ? kSkill.ready : kSkill.eyes);
        const bool swing = a.doing == 4 && a.y <= 12 && far < 200;
        if (swing && !m_swingSeen && m_guard <= 0) {
            const Normal *n = Theirs(a, far);
            const int whole = n ? n->startup + 4 + Stun(n->button) - n->onBlock : 48; // (about: what its guard holds and what is left after)
            const int left = whole - a.began - ago;
            const bool mine = m_steps.size() <= 2 && !(m_steps.size() && m_steps[0].buttons);
            if (mine && Of100(kSkill.punish * (m_watch == Watch::Swing ? 1.25 : 0.8)) && far > 60) {
                m_steps.clear();
                m_plan = "miss punished";
                if (!Take(far, left)) {
                    Threatened(far) ? Guard(8 + Roll(10), false) : static_cast<void>(0);
                }
            } else if (Of100(kSkill.guard) && Threatened(far)) {
                Guard(10 + Roll(14), false);
            }
        }
        m_swingSeen = swing;
        // A projectile: guarded, jumped or parried
        const Seen &f = m_reads.shoots.often > 0.35 ? ready : late; // (about 8 pixels a frame)
        const bool shot = f.shot >= 0 && f.shot < 340;
        if (shot && !m_shotSeen) {
            m_steps.clear();
            m_plan = "fireball seen";
            const double jumps = 8 + 80 * kSkill.wits * m_reads.shoots.often;
            const int there = std::max(1, (f.shot - 30) / 8 - static_cast<int>(&f == &ready ? kSkill.ready : kSkill.eyes)); // (frames until it is here)
            const int d = Roll(100);
            if (d < kSkill.parry * 1.3) {
                m_steps = {{5, 0, std::max(1, there - 6 + Roll(7))}, {6, 0, 3}, {5, 0, 10}};
            } else if (d < kSkill.parry * 1.3 + jumps && far > 120) {
                Hold(6, std::max(1, there - 14));
                Jump(true, far < 215);
            } else if (Of100(kSkill.guard + 22)) {
                Guard(there + 14 + Roll(8), Of100(35));
            }
        }
        m_shotSeen = shot;
    }
    // The other walking into reach: struck as it arrives, with something long and quick that is out when it is there
    void Stop(int far) {
        const int speed = std::abs(At(7).x - m_x) - std::abs(At(17).x - m_x); // (over ten frames: below 0 coming closer)
        const Normal *n = Best([&](const Normal &n) -> double {
            return n.startup > 9 || n.place == 1 || (n.button & (n.button - 1)) || n.onBlock < -7 ? 0.0 : n.reach + (n.guard == 1) * 6 + n.cancels * 6 - n.startup;
        });
        const bool comes = n && speed < -14 && At(7).y <= 0 && At(7).doing == 0 && far > n->reach - 12;
        const int there = far + speed * (n ? n->startup + 7 : 0) / 10;
        if (!comes) {
            m_comes = false;
            return;
        }
        if (m_comes || there > n->reach - 6 + static_cast<int>(Bell(0, kSkill.judge / 2)) || (!m_steps.empty() && m_steps[0].buttons)) {
            return;
        }
        m_comes = true; // (once each time it comes)
        if (Of100(12 + 38 * kSkill.wits + 45 * kSkill.wits * m_reads.swings.often)) {
            m_steps.clear();
            m_guard = 0;
            m_plan = "stops it walking in";
            Use(*n);
            if (Of100(kSkill.combo)) {
                GoOn(*n);
            }
        }
    }
    // Free after guarding: what it guarded decides
    void AfterGuard(int far) {
        const Seen &s = m_met;
        const Normal *n = Theirs(s, far);
        const Seen &still = At(4); // (a big move is plainly still going on, or the other is in the air)
        const int frames = n ? -n->onBlock : still.doing == 4 && !still.live ? (still.y > 20 ? 30 : 14) : 0;
        const int late = static_cast<int>(std::max(0.0, Bell(9 - 9 * kSkill.wits, 2)));
        if (static const bool told = getenv("SOLO_SPAR_LOG") != nullptr; told) {
            fprintf(stderr, "AFTER far %d frames %d late %d met %d/%d button %x known %d\n", far, frames, late, s.doing, s.which, s.button, n ? n->onBlock : 99);
        }
        m_steps.clear();
        if (frames >= 4 && Of100(kSkill.punish + 8) && Take(far, frames - late)) {
            Tell("PUNISH", far, frames), m_plan = "guarded, punished";
            if (late) {
                m_steps.insert(m_steps.begin(), Step{1, 0, late});
            }
            return;
        }
        m_plan = "guarded";
        // Its turn or not: a button back, away, or more guarding
        const double more = Read(m_reads.buttons, 0.4);
        Choose({{0.75 + more, [&] { Guard(8 + Roll(14), false); }},
                {n && n->onBlock > 1 ? 0.35 : 1.3, [&] { Strike(far, Of100(60)); }}, // (people press at once: they hit back after one block in five, the bots did after one in fourteen)
                {0.35, [&] { Move(far, Way::Away, 10 + Roll(12)); }},
                {far < 75 ? 0.35 * m_grabs : 0, [&] { Throw(far); }},
                {kSkill.parry / 13, [&] { m_steps = {{Of100(55) ? 6 : 2, 0, 3}, {5, 0, 5}}; m_plan = "parry, in a string"; }},
                {0.08 + 0.12 * m_jumpy, [&] { Jump(false, false); }}});
    }
    void GetUp(int far) {
        m_plan = "getting up";
        m_steps.clear();
        const double wise = kSkill.guard / 100;
        Choose({{2.6 * wise, [&] { Guard(18 + Roll(16), false); }},
                {1.1 * (1 - wise) + 0.12, [&] { Strike(far); }},
                {(0.35 + 0.3 * m_bold) * (1.2 - wise * 0.8), [&] { AntiAir(far, 12); }}, // (the uppercut)
                {far < 80 ? 0.4 * m_grabs : 0, [&] { Throw(far); }},
                {0.15 * m_jumpy, [&] { Jump(Of100(40)); }},
                {kSkill.parry / 45, [&] { m_steps = {{Of100(60) ? 6 : 2, 0, 3}, {5, 0, 8}}; }}});
    }
    // A button that reaches from here, for what the other seems to do
    void Strike(int far, bool quick = false) {
        const int thought = far + static_cast<int>(Bell(0, kSkill.judge));
        const int art = Ram8(sfiii3::kArt[m_me]);
        const Normal *n = Favoured(far, [&](const Normal &n) { return n.reach >= thought && n.place != 1 + (thought < 72) && (!quick || n.startup <= 7); });
        n = n ? n : Best([&](const Normal &n) -> double {
            if (n.reach < thought || n.place == 1 + (thought < 72) || (n.button & (n.button - 1)) || (quick && n.startup > 7)) {
                return 0;
            }
            // (safe, quick, strong, low against one who stands, and something to follow it: with some taste)
            const double safe = std::clamp(n.onBlock, -14, 5) * (0.35 + 0.65 * kSkill.wits), low = n.guard == 1 ? 5 * (1 - Read(m_reads.crouches, 0.6)) : 0;
            return std::max(1.0, 22 + safe - n.startup * 0.8 + Stun(n.button) * 0.5 + low + n.cancels * 5 + ((n.supers >> art & 1) && Ram8(sfiii3::kMeterCount[m_me]) ? 4 : 0)) * (0.55 + Roll(900) / 1000.0 * (1.1 - 0.5 * kSkill.wits)) * (n.reach > thought + 45 ? 0.8 : 1);
        });
        if (!n) {
            Hold(6, 5 + Roll(8));
            return;
        }
        Use(*n);
        const bool light = (n->button & (kLP | kLK)) != 0;
        if (light && far < 85 && Of100(35 + kSkill.combo / 3)) { // (two or three quick ones, one after another)
            for (int times = 1 + Roll(2); times > 0; times--) {
                Hold(n->crouch ? 1 : 5, 6 + Roll(4));
                Use(*n, 1);
            }
        }
        if (Of100(kSkill.combo * (light ? 0.6 : 0.9))) {
            GoOn(*n);
        }
    }
    void Overhead(int far) {
        if (far > 82) {
            Hold(6, (far - 76) / 3);
        }
        Press(5, static_cast<uint16_t>(kMP | kMK), 3);
    }
    // Closer, by small steps where the other could strike: guarding between them
    void StepIn(int far) {
        const bool careful = far < TheirReach() + 25 && Of100(kSkill.guard * 0.7 + 30 * kSkill.wits);
        Hold(6, careful ? 3 + Roll(5) : 6 + Roll(12));
        if (careful) {
            Move(far, Way::Guarded, 5 + Roll(9));
        }
    }
    // Out of reach by a little, so that the other's button misses: then its own turn
    void Bait(int far) {
        m_watch = Watch::Swing;
        const int want = TheirReach() + 14;
        if (far < want) {
            Hold(4, std::min(4 + (want - far) / 3, 20));
        } else {
            Move(far, Way::Any, 8 + Roll(16));
        }
    }

    // Free, and time to do something: what the moment is, and what the other is like, weighed against each other
    void Decide(int far) {
        m_standing = false;
        m_watch = Watch::None;
        m_idle = Of100(50) ? 4 : 1; // (what it guards with, high or low: half and half in the replays)
        const Seen &s = At(6);
        const double guards = Read(m_reads.guards, 0.5), presses = Read(m_reads.buttons, 0.35), out = Read(m_reads.jumpsOut, 0.1);
        const int life = Ram8(sfiii3::kPlayer[m_me] + sfiii3::kLife), theirs = Ram8(sfiii3::kPlayer[1 - m_me] + sfiii3::kLife);
        // The corners: with its back to one it wants out, and going back is no use; with the other in one it stays on it
        const double stuck = m_back < 70 ? 1 : 0, caught = m_theirBack < 90 && !stuck ? kSkill.wits : 0;
        const double push = std::clamp(m_bold + 0.35 * caught + 0.2 * stuck * kSkill.wits + (theirs - life) / 260.0 + (Ram8(sfiii3::kClock) < 0x20 && life < theirs ? 0.3 : 0), 0.1, 1.0); // (behind: goes at it)
        if (Tell("decides", far, 0); s.down) { // The other on the floor: near it, and ready for its getting up
            m_plan = "waiting for it to get up";
            if (far > (m_pressing ? 78 : 88) + Roll(20)) {
                far > 170 && Of100(50) ? Dash() : Hold(6, std::min(4 + (far - 84) / 3, 18));
                return;
            }
            // (people swing at the air here too: two in three attack within 65 frames of the fall, at every rank)
            if (m_floor > 4 && m_floor < 30 && Of100(28)) {
                Press(Of100(50) ? 2 : 5, std::array{kMP, kMK, kLP, kHP}[static_cast<size_t>(Roll(4))]);
                m_plan = "swings while it is down";
                return;
            }
            // Going at it as it gets up: something that is out the moment it is free, or a throw just after (it cannot be thrown for 6 frames)
            if (m_pressing && m_floor > 11) {
                const int who = Ram16(sfiii3::kPlayer[1 - m_me] + kCharacterOf);
                const int left = kRise[who >= 0 && who < static_cast<int>(std::size(kRise)) ? who : 2][m_quick] - m_floor + static_cast<int>(Bell(1, kSkill.judge / 5));
                const Normal *n = Best([&](const Normal &n) -> double {
                    return n.reach < far || n.startup > 14 || n.place == 1 + (far < 72) || (n.button & (n.button - 1)) ? 0 : 20 + n.cancels * 8 + (n.guard == 1) * 6 + std::clamp(n.onBlock, -10, 4) + Roll(10);
                });
                const double sits = Read(m_reads.wakeGuard, 0.5);
                if (Of100(100 * Read(m_reads.wakeButton, 0.3) * kSkill.calm * 0.6)) {
                    m_pressing = false; // (it always presses something: rather guarded, below)
                } else if (far < 80 && Of100(std::min(60.0, 22 * m_grabs * (0.5 + sits)))) {
                    m_pressing = false;
                    Hold(1, std::max(1, left + 6));
                    Throw(far);
                    m_plan = "throws as it gets up";
                    return;
                } else if (n && left > 0) {
                    m_pressing = false;
                    Hold(1, std::max(1, left - n->startup));
                    Use(*n);
                    if (Of100(kSkill.combo)) {
                        GoOn(*n);
                    }
                    m_plan = "hits as it gets up";
                    return;
                }
            }
            if (!At(1).down || !kSkill.wits) {
                return;
            }
            const double sits = Read(m_reads.wakeGuard, 0.5), button = Read(m_reads.wakeButton, 0.3);
            if (Of100(100 * button * kSkill.calm)) { // (it always presses something: guarded, then punished)
                Guard(22 + Roll(10), false);
            } else if (Of100(100 * sits * 0.25)) {
                Hold(1, 6);
            } else {
                Hold(m_idle, 4 + Roll(5));
            }
            return;
        }
        if (s.doing == 1 && s.which >= 8 && far < 130) { // It has just been hit: more, while it lasts
            m_plan = "more";
            Strike(far, true);
            return;
        }
        const bool mine = m_age - m_touched < 45; // (its own attack has just touched: its turn goes on)
        const double grabbed = Read(m_reads.throwsMe, 0.12);
        if (far < 88) {
            m_plan = mine ? "pressing on" : "close";
            Choices all = {
                {(2.5 + 1.3 * presses + 1.6 * grabbed) * (mine ? 1.1 : 0.8) * (0.4 + 1.2 * m_bold), [&] { Strike(far, presses > 0.5); }},
                {m_grabs * (0.35 + 1.4 * guards * guards) * (far < 76 ? 1 : 0.6) * (1 + 0.4 * caught) + 3.5 * std::pow(guards, 5) * kSkill.wits, [&] { Throw(far); m_plan = "throw"; }},
                {0.45 * guards * Read(m_reads.crouches, 0.6) * (mine ? 1.2 : 0.7), [&] { Overhead(far); m_plan = "overhead"; }},
                {((mine ? 0.35 : 0.9) + 1.2 * presses * kSkill.calm) * (0.8 + 1.4 * kSkill.wits) * (1 - 0.9 * std::min(grabbed * 1.6, 1.0)) * (1.6 - 1.2 * m_bold), [&] { Move(far, Way::Guarded, 8 + Roll(16)); m_plan = "guards, close"; }},
                {(0.35 + 0.6 * m_keeps + 0.9 * kSkill.wits * (2 * grabbed + 0.5 * presses)) * (1 - 0.9 * stuck), [&] { Move(far, Way::Away, 10 + Roll(14)); m_watch = Watch::Swing; m_plan = "steps back"; }},
                {0.07 * m_jumpy + 1.5 * grabbed * grabbed + 0.45 * stuck * (0.4 + kSkill.wits), [&] { Jump(stuck > 0, stuck <= 0); m_plan = "jump, close"; }},
                {0.35 * out * 2, [&] { Move(far, Way::Still, 8 + Roll(8)); m_watch = Watch::Jump; m_plan = "waits for the jump out"; }},
                {kSkill.parry / 14, [&] { m_steps = {{Of100(60) ? 6 : 2, 0, 3}, {5, 0, 3}}; m_plan = "parry, guessed"; }},
                {Specials(far, 2.2, 0.30 + 0.35 * (1 - kSkill.wits)), [&] { Safe(far); m_plan = "special, close"; }},
            };
            Choose(all);
        } else if (far < 165) {
            m_plan = "in between";
            const Normal *longest = Best([](const Normal &n) { return n.button & (n.button - 1) || n.place == 1 ? 0.0 : n.reach + std::clamp(n.onBlock, -12, 3) * 2.0; });
            const int reach = longest ? longest->reach : 110;
            const double swings = Read(m_reads.swings, 0.3), jumps = Read(m_reads.jumpsIn, 0.2);
            const bool inReach = far + Bell(0, kSkill.judge) < reach + 4;
            Choices all = {
                {inReach ? 3.2 + 0.4 * push + 0.9 * swings + 1.2 * grabbed : 0.3 + (1 - kSkill.calm) * 1.0, [&] { Strike(inReach ? far : reach - 5); m_plan = "poke"; }},
                {(0.4 + 1.1 * push + 0.5 * guards) / (1 + m_keeps), [&] { StepIn(far); m_plan = "walks in"; }},
                {0.35 + 1.5 * swings * kSkill.wits + 1.2 * std::pow(1 - push, 3) * (1 - 0.7 * stuck), [&] { Bait(far); m_plan = "waits for a miss"; }},
                {(0.25 + 0.5 * (1 - push) + 0.9 * m_keeps) * (1 - 0.9 * stuck), [&] { Move(far, Way::Away, 10 + Roll(20)); m_plan = "walks back"; }},
                {0.3 + 0.7 * kSkill.wits + 0.9 * kSkill.calm * jumps, [&] { Move(far, Way::Guarded, 8 + Roll(14)); m_watch = Watch::Jump; m_plan = "waits, guarding"; }},
                {2.4 * m_jumpy * (1.2 - 0.6 * kSkill.wits) + 0.35 * Read(m_reads.shoots, 0.1), [&] { Jump(Of100(85), Of100(m_taste ? 62 + 20 * kSkill.wits : 62)); m_plan = "jumps in"; }},
                {0.22 * push * (0.5 + guards), [&] { Dash(); Of100(std::min(45 * m_grabs, 80.0) + 35 * guards) ? Throw(60) : Strike(70, true); m_plan = "dash in"; }},
                {Specials(far, 3.0, 0.42 + 0.45 * (1 - kSkill.wits)), [&] { Safe(far); m_plan = "special"; }},
                {0.12 * push, [&] { Overhead(far); m_plan = "overhead from afar"; }},
                {Threatened(far) ? kSkill.parry / 10 : 0, [&] { m_steps = {{Of100(65) ? 6 : 2, 0, 3}, {5, 0, 3}}; m_plan = "parry, guessed"; }},
            };
            Choose(all);
        } else {
            m_plan = "far";
            Choices all = {
                {(0.9 + 1.3 * push) / (1 + 2 * m_keeps), [&] { Move(far, Way::Closer, 12 + Roll(26)); m_plan = "comes closer"; }},
                {0.35 * push, [&] { Dash(); m_plan = "dashes closer"; }},
                {0.6 + 1.8 * m_keeps, [&] { Shoot(far); m_plan = "fireball"; }},
                {0.3 + 0.5 * (1 - push), [&] { Move(far, Way::Any, 14 + Roll(24)); m_watch = Watch::Jump; m_plan = "waits, far"; }},
                {(far < 260 ? 0.75 : 0.25) * (m_taste ? 0.9 : 1.2 - kSkill.wits), [&] { Swing(far); m_plan = "swings from afar"; }},
                {Specials(far, 0.8, 0), [&] { Safe(far); m_plan = "special, far"; }},
                {far < 230 ? 2.1 * m_jumpy + 0.4 * kSkill.wits * Read(m_reads.shoots, 0.1) : 0, [&] { Jump(true, Of100(m_taste ? 62 + 20 * kSkill.wits : 62)); m_plan = "jumps in, far"; }},
            };
            Choose(all);
        }
        if (m_steps.empty() && m_guard <= 0) {
            m_next = 3 + Roll(6);
        }
    }
    // A special move that reaches; the wiser, the safer
    void Safe(int far) {
        if (m_taste) { // (as often as people do each from here; one that comes short now and then, as theirs do)
            const Skill *own = BestSkill([&](const Skill &s) -> double {
                const int share = s.super || s.move > 3 ? 0 : m_taste->skills[Band(far)][s.move][s.strength];
                return share && (s.flies || s.reach >= far - 12 || share >= 10) && /* (ten in a hundred: one to travel with, whatever it reaches from a stand) */ Of100(std::min(100, share * 3)) ? share * (0.3 + Roll(1000) / 1000.0) : 0;
            });
            if (own && Do(own->move, false, own->strength)) {
                return;
            }
            Strike(far);
            return;
        }
        const Skill *s = BestSkill([&](const Skill &s) -> double {
            return s.super || Charge(s) || s.reach < far || s.damage <= 0 ? 0 : std::max(0.0, s.damage + (std::clamp(s.onBlock, -40, 0) + 6) * (0.2 + 1.1 * kSkill.wits));
        });
        s ? static_cast<void>(Do(s->move, false, s->strength)) : Strike(far);
    }
    void Swing(int far) { // (a button that touches nothing: to be seen, to build the bar)
        if (const Normal *n = Favoured(far, [](const Normal &n) { return n.place != 1; })) {
            Press(n->crouch ? 2 : 5, n->button);
        } else {
            Press(Of100(50) ? 2 : 5, std::array{kMP, kMK, kHP, kLK}[static_cast<size_t>(Roll(4))]);
        }
    }
    void Shoot(int far) {
        const Skill *s = BestSkill([&](const Skill &s) -> double { return s.super || !s.flies ? 0 : 10; });
        if (s && At(12).shot < 0 && Of100(70 - 60 * kSkill.wits * m_reads.jumpsIn.often)) {
            Do(s->move, false, s->strength);
        } else if (Of100(60 * m_keeps)) { // (one who keeps away does not walk in for want of a fireball)
            Move(far, far < 220 ? Way::Away : Way::Any, 10 + Roll(16));
        } else {
            Hold(6, 10 + Roll(12));
        }
    }

    const int m_me;
    Reads m_reads{};
    std::mt19937 m_dice;
    std::vector<Step> m_steps;
    std::array<Seen, 48> m_seen{};
    Seen m_met{};
    Watch m_watch = Watch::None;
    Test m_test = Test::None;
    const Normal *m_mine = nullptr;
    const char *m_plan = "";
    const Taste *m_taste = nullptr; // (how people play its fighter)
    const uint8_t *m_piece = nullptr; // (where it is in a piece of a person's movement: Idle)
    int m_pieceAt = 0, m_during = 5, m_duringFor = 0, m_lastDir = 5;
    bool m_wary = false, m_high = false; // (guards a string standing)
    double m_bold = 0.5, m_jumpy = 0.5, m_grabs = 0.5, m_keeps = 0.2;
    int m_head = 0, m_age = 0, m_next = 0, m_idle = 5, m_guard = 0, m_rise = 0, m_x = 0, m_back = 500, m_theirBack = 500, m_floor = 0, m_touched = -1000, m_testAge = 0, m_parried = -1000, m_apart = 0, m_otherStep = 0;
    uint16_t m_padWas = 0;
    uint8_t m_quickWas = 0;
    bool m_right = false, m_hurt = false, m_down = false, m_thrown = false, m_wasAir = false, m_guarding = false, m_wake = false, m_mash = false, m_standing = false, m_wasHit = false;
    bool m_quick = false, m_pressing = false, m_didParry = false, m_comes = false, m_jumpSeen = false, m_swingSeen = false, m_shotSeen = false, m_jumped = false, m_swung = false, m_shot = false;
};

struct {
    bool on = false;      // a match against it is on, or the choice of fighters for one
    bool chosen = false;  // both fighters chosen: a match with the game's own rules from there
    bool met = false, begun = false;
    int state = 0, over = 0, rounds[2] = {};
    uint16_t held[2] = {};
    Fighter who[2] = {Fighter(0), Fighter(1)};
} g_spar;

// (the checks, SOLO_SPAR_TRICK: player 1 does one thing over and over, and nobody dies: does the opponent find out?)
uint16_t Trick(const char *name) {
    static int t = 0;
    const bool right = Word16(sfiii3::kPlayer[1] + sfiii3::kX) > Word16(sfiii3::kPlayer[0] + sfiii3::kX);
    const int far = std::abs(Word16(sfiii3::kPlayer[1] + sfiii3::kX) - Word16(sfiii3::kPlayer[0] + sfiii3::kX));
    const uint16_t to = right ? kRight : kLeft, back = right ? kLeft : kRight;
    for (const uint32_t p : sfiii3::kPlayer) {
        if (Ram8(p + sfiii3::kLife) < 60) {
            SetRam8(p + sfiii3::kLife, 160);
        }
    }
    t++;
    if (!strcmp(name, "jumps")) {
        const int at = t % 56;
        return far > 210 ? to : at < 5 ? kUp | to : at >= 27 && at < 31 ? kKick3 : 0;
    }
    if (!strcmp(name, "sweeps")) {
        return far > 125 ? to : t % 56 < 4 ? kDown | kKick3 : kDown;
    }
    if (!strcmp(name, "throws")) {
        return far > 68 ? to : t % 30 < 4 ? kPunch1 | kKick1 | to : 0;
    }
    if (!strcmp(name, "buttons")) {
        return far > 95 ? to : t % 22 < 4 ? kPunch2 : 0;
    }
    if (!strcmp(name, "fireballs")) {
        const int at = t % 75;
        return at < 3 ? kDown : at < 6 ? kDown | to : at < 9 ? to | kPunch3 : 0;
    }
    return back | kDown; // (guards)
}
void Watched(bool finished) { // (the match over, or left)
    WatchMatchOver(g_spar.rounds[0], g_spar.rounds[1], finished);
}
bool Fighting() {
    return (Ram8(sfiii3::kLocked[0]) == 0xFF || Ram8(sfiii3::kLocked[1]) == 0xFF) && Ram8(sfiii3::kMatchState) == 2;
}

// (the checks, SOLO_REPLAY=FILE: a match two people played, from what they pressed. The file, tools/replay_film.py's:
// both characters and super arts, the stage, then "FRAME PAD PAD" at each change, from the first round's first frame)
bool Replayed(Machine &m) {
    static FILE *const file = getenv("SOLO_REPLAY") ? fopen(getenv("SOLO_REPLAY"), "r") : nullptr;
    if (!file) {
        return false;
    }
    static int who[2], art[2], stage, next = -1, pads[2], held[2], at = -1;
    static const bool read = fscanf(file, "%d %d %d %d %d", &who[0], &art[0], &who[1], &art[1], &stage) == 5 &&
                             fscanf(file, "%d %d %d", &next, &pads[0], &pads[1]) == 3;
    if (!read || session::Booting()) {
        return true;
    }
    if (at < 0 && !Fighting()) {
        const bool press = m.frame % 16 < 3;
        SetRam8(sfiii3::kStage, static_cast<uint8_t>(stage));
        for (int p = 0; p < 2; p++) {
            const uint8_t state = Ram8(sfiii3::kSelectState[p]);
            m.players[p] = press ? state == 0 ? kStart : kPunch1 : 0;
            if (state >= 2 && state < 5) {
                SetRam8(sfiii3::kChosen[p], static_cast<uint8_t>(who[p]));
                if (state == 4 && Ram8(sfiii3::kSelectArt[p]) != art[p]) {
                    m.players[p] = press ? kDown : 0;
                }
            }
        }
        return true;
    }
    if (at < 0) {
        fprintf(stderr, "replay: begins at %d\n", static_cast<int>(m.frame));
    }
    at++;
    while (next >= 0 && at >= next) {
        held[0] = pads[0], held[1] = pads[1];
        if (fscanf(file, "%d %d %d", &next, &pads[0], &pads[1]) != 3) {
            next = -1;
        }
    }
    m.players[0] = static_cast<uint16_t>(held[0]), m.players[1] = static_cast<uint16_t>(held[1]);
    return true;
}
} // namespace

bool SparringOn() {
    return g_spar.on;
}
void StartSparring(Machine &m) {
    g_spar.on = true;
    g_spar.chosen = g_spar.met = false;
    g_spar.over = 0;
    session::StartSession(m); // (as training: player 1's controls choose both; it ends when they have)
}
void StopSparring() {
    Watched(false); // (nothing if the match had ended)
    g_spar.on = false;
}
// The match is over and its winner has been shown
bool SparringOver() {
    return g_spar.on && g_spar.over == 1;
}

void SparringBeforeFrame(Machine &m) {
    if (Replayed(m)) {
        return;
    }
    // (the checks: SOLO_SPAR=4[,4][,SEED] plays player 2, and player 1 with a second 4 (-1: not), in whatever fight is on)
    static const char *const asked = getenv("SOLO_SPAR");
    static int ranks[2] = {-1, -1}, seed = 1;
    static const bool read = [] {
        if (asked) {
            int a = 1, b = -1, s = 1;
            sscanf(asked, "%d,%d,%d", &a, &b, &s);
            ranks[1] = a, ranks[0] = b, seed = s;
        }
        return true;
    }();
    (void)read;
    static bool start = getenv("SOLO_SPAR_START") != nullptr; // (the checks: one begun as the menu begins it)
    if (start && m.frame > 5) {
        start = false;
        if (atoi(getenv("SOLO_SPAR_START")) == 2) { // (... or the fight of a loaded state taken for one)
            g_spar.on = g_spar.chosen = true;
        } else {
            StartSparring(m);
        }
    }
    if (start) {
        return;
    }
    if (!g_spar.on && !asked) {
        return;
    }
    if (RunningAhead()) { // (frames that will be taken back: as it was)
        m.players[1] = g_spar.held[1];
        return;
    }
    if (g_spar.on && !g_spar.chosen) {
        if (!session::Booting() && Ram8(sfiii3::kSelectState[0]) == 5 && Ram8(sfiii3::kSelectState[1]) == 5) {
            g_spar.chosen = true;
            SetFeature("training_mode", false); // (the clock, the knock-outs and the damage are the game's from here)
        }
        return;
    }
    const int state = Ram8(sfiii3::kMatchState);
    if (state == 2) {
        g_spar.begun = false;
    }
    // (state 1 comes before every round: a new match is the one with no round won yet)
    if (state == 1 && !g_spar.begun && Ram8(sfiii3::kRoundsWon[0]) + Ram8(sfiii3::kRoundsWon[1]) == 0) {
        g_spar.begun = true;
        g_spar.met = false; // (a match begins, or the same one again: someone new)
        g_spar.over = 0;
        Watched(false); // (left for a rematch)
        WatchNewMatch();
    }
    if (state == 9 && g_spar.state != 9) {
        Watched(true);
    }
    if (state == 9) {
        constexpr int kShown = 75; // (the winner's screen: long enough to see who it is, our page comes in beside them. The game would go on to another opponent some 240 frames in: measured)
        const bool screen = Ram8(0x020154A9) != 0;
        g_spar.over = screen ? std::max(g_spar.over, 2) + 1 : 0;
        if (g_spar.over > kShown || (g_spar.over > 30 && (m.players[0] & (kPunch1 | kPunch2 | kPunch3 | kKick1 | kKick2 | kKick3)))) {
            g_spar.over = 1;
        }
    }
    if (!g_spar.met) {
        static std::random_device chance;
        for (int p = 0; p < 2; p++) {
            g_spar.who[p].Meet(asked ? static_cast<uint32_t>(seed * 2 + p) : chance());
        }
        g_spar.met = true;
    }
    const bool fighting = Fighting();
    if (static const char *const trick = getenv("SOLO_SPAR_TRICK"); trick && asked && fighting) {
        m.players[0] = Trick(trick);
    }
    const uint16_t pads[2] = {asked && ranks[0] >= 0 ? g_spar.held[0] : m.players[0], g_spar.held[1]};
    for (int p = asked && ranks[0] >= 0 ? 0 : 1; p < 2; p++) {
        if (fighting) {
            m.players[p] = g_spar.held[p] = g_spar.who[p].Frame(pads[1 - p]);
        } else {
            g_spar.who[p].Round();
            g_spar.held[p] = 0;
            if (g_spar.on) {
                m.players[p] = 0;
            } // (the checks: --auto finds its way through the menus)
        }
    }
    // (the checks, SOLO_PADS=FILE: both pads, a line each time they change; for tools/botwatch.py)
    if (static FILE *const pads_ = getenv("SOLO_PADS") ? fopen(getenv("SOLO_PADS"), "w") : nullptr; pads_) {
        static uint16_t was[2] = {0xFFFF, 0xFFFF};
        for (int p = 0; p < 2; p++) {
            if (m.players[p] != was[p]) {
                fprintf(pads_, "%d %d %d\n", static_cast<int>(m.frame), p, was[p] = m.players[p]);
                fflush(pads_);
            }
        }
    }
    static const bool watched = getenv("SOLO_FIGHTS") != nullptr;
    if (g_spar.on || watched) {
        if (fighting) {
            WatchFrame(m.players[0], m.players[1]);
        } else {
            WatchPause();
        }
        g_spar.rounds[0] = Ram8(sfiii3::kRoundsWon[0]), g_spar.rounds[1] = Ram8(sfiii3::kRoundsWon[1]);
    }
    g_spar.state = state;
}

void RegisterSparring(Game &game) {
    game.features.push_back({"solo_style", "Sparring", "Style", "How your sparring partner plays.", 0, {"Their own", "Balanced", "Rushes in", "Waits", "Jumps in", "Throws", "Keeps away", "Surprise me"}});
}

} // namespace cps3recomp
