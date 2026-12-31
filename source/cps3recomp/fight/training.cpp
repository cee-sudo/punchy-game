// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp); from cps3recomp.
//
// The input display, the combo readout, the dummy and the boxes drawn on the picture (fight.h).
#include "../port/solo_signs.h"
#include "fight.h"

#include "state.h"

#include <string>
#include <algorithm>
#include <cstdio>

namespace cps3recomp::fight {

// --- what the players hold ---

std::string Notation(uint16_t held, bool facingLeft) {
    int column = 1, row = 1;
    bool left = held & kStickLeft, right = held & kStickRight;
    if (facingLeft) {
        std::swap(left, right);
    }
    if (left) {
        column = 0;
    } else if (right) {
        column = 2;
    }
    if (held & kStickDown) {
        row = 0;
    } else if (held & kStickUp) {
        row = 2;
    }
    std::string text(1, static_cast<char>('1' + row * 3 + column));
    static const char *const kNames[] = {"LP", "MP", "HP", "LK", "MK", "HK"};
    for (int b = 0; b < 6; b++) {
        if (held & (1u << (4 + b))) {
            text += ' ';
            text += kNames[b];
        }
    }
    return text;
}

void InputHistory::Push(int player, uint16_t held, bool facingLeft) {
    Held *history = m_held[player];
    held &= kSticks | kButtons;
    if (held == history[0].buttons && history[0].frames) {
        if (history[0].frames < 999) {
            history[0].frames++;
        }
        return;
    }
    for (int i = kLines - 1; i > 0; i--) {
        history[i] = history[i - 1];
    }
    history[0] = {held, 1, facingLeft};
}

void InputHistory::Hud(int player, std::vector<HudLine> &lines, float y, float spacing) const {
    const float x = player == 0 ? 0.03f : 0.97f;
    const int align = player == 0 ? -1 : 1;
    const Held *history = m_held[player];
    int row = 0;
    for (int i = 0; i < kLines && history[i].frames; i++) {
        // (nothing held: no line; the stick left in the middle with a button: the button alone, no 5)
        if ((history[i].buttons & (kSticks | kButtons)) == 0) {
            continue;
        }
        // (solo: the stick as the menus' arrows, port/solo_signs.h, the way it is pushed on the screen; the buttons by name)
        const std::string words = Notation(history[i].buttons, false);
        std::string what;
        if (words[0] != '5') {
            what += static_cast<char>(port::kSignWay + (words[0] - '0'));
        }
        if (words.size() > 1) {
            what += words.substr(words[0] == '5' ? 2 : 1);
        }
        char text[48];
        if (player == 0) {
            snprintf(text, sizeof(text), "%3u  %s", history[i].frames, what.c_str());
        } else {
            snprintf(text, sizeof(text), "%s  %3u", what.c_str(), history[i].frames);
        }
        lines.push_back({x, y + spacing * static_cast<float>(row++), align, text});
    }
}

// --- damage ---

void Combos::Hit(int player, unsigned damage, unsigned comesBack, bool inCombo) {
    Taken &t = m_t[player];
    if (!(t.hits && inCombo)) {
        t.combo = t.comboBack = 0;
        t.hits = 0;
    }
    t.last = static_cast<uint16_t>(damage);
    t.combo = static_cast<uint16_t>(t.combo + damage);
    t.comboBack = static_cast<uint16_t>(t.comboBack + comesBack);
    t.hits++;
    t.best = std::max(t.best, t.combo);
    t.since = 0;
}

void Combos::Frame() {
    for (Taken &t : m_t) {
        if (t.since < (1 << 20)) {
            t.since++;
        }
    }
}

void Combos::Hud(int player, std::vector<HudLine> &lines, float y, bool detail, const std::string &extra, bool showBack) const {
    const Taken &t = m_t[player];
    const float x = player == 0 ? 0.03f : 0.97f;
    const int align = player == 0 ? -1 : 1;
    if (!t.hits || t.since >= kShownFor) {
        if (!extra.empty()) {
            lines.push_back({x, y, align, extra});
        }
        return;
    }
    char text[80];
    if (t.hits > 1) {
        snprintf(text, sizeof(text), "%u hits  %u", t.hits, t.combo);
    } else {
        snprintf(text, sizeof(text), "%u", t.last);
    }
    lines.push_back({x, y, align, text});
    float next = y + 0.06f;
    if (detail) {
        if (t.comboBack || showBack) {
            snprintf(text, sizeof(text), "%u for good, %u back   best %u", t.combo - t.comboBack, t.comboBack, t.best);
        } else {
            snprintf(text, sizeof(text), "best %u", t.best);
        }
        lines.push_back({x, next, align, text});
        next += 0.06f;
    }
    if (!extra.empty()) {
        lines.push_back({x, next, align, extra});
    }
}

// --- the dummy ---

namespace {
    DummyOptions g_options;
}

const std::vector<const char *> kPercentChoices = {"Off", "100%", "90%", "80%", "70%", "60%", "50%", "40%", "30%", "20%", "10%"};

void RegisterDummy(const DummyOptions &options) {
    const size_t first = TheGame().features.size();
    g_options = options;
    Game &game = TheGame();
    game.features.push_back({"dummy_stand", "Dummy", "Stands", "Player 2 stands still, whatever its controls do.", kFeatureExclusive});
    game.features.push_back({"dummy_crouch", "Dummy", "Crouches", "Player 2 crouches.", kFeatureExclusive});
    game.features.push_back({"dummy_jump", "Dummy", "Jumps", "Player 2 jumps on the spot, again and again.", kFeatureExclusive});
    game.features.push_back({"dummy_record", "Dummy", "Record",
                             "Player 1's controls work player 2, and what they do is recorded in the slot chosen (20 seconds at "
                             "most). Switch to Replay when done.",
                             kFeatureExclusive});
    game.features.push_back({"dummy_replay", "Dummy", "Replay", "Player 2 does what was recorded in the slot chosen, over and over.",
                             kFeatureExclusive});
    game.features.push_back({"dummy_replay_any", "Dummy", "Replay any slot",
                             "Player 2 does what was recorded, over and over, each time from a slot picked at random.", kFeatureExclusive});
    game.features.push_back({"dummy_slot", "Dummy", "Recording slot", "Which of three recordings Record makes and Replay plays.", 0,
                             {"1", "2", "3", "4", "5", "6", "7", "8"}});
    game.features.push_back({"dummy_record_start", "Dummy", "Recording starts",
                             "When Record begins to keep what player 1 does: at once, or after counting down one or three "
                             "seconds, in which player 1's controls already work player 2 (to put it where the recording "
                             "should start from).",
                             0, {"At once", "After 1 second", "After 3 seconds"}});
    game.features.push_back({"dummy_replay_start", "Dummy", "Replays start",
                             "Where Replay and the answer with the recording start: at the first thing pressed, without the "
                             "standing about before it (for an answer on the first frame it can act); or as recorded, with "
                             "that wait kept (for an answer that waits, or a timing). The standing about after the last press "
                             "is never kept.",
                             0, {"At the first press", "As recorded"}});
    // solo: as Fightcade's training script has them
    game.features.push_back({"dummy_super_jump", "Dummy", "Super jumps", "Player 2 jumps high on the spot, again and again.", kFeatureExclusive});
    game.features.push_back({"dummy_replay_order", "Dummy", "Slots in order", "Replay any slot: one after the other instead of at random."});
    game.features.push_back({"dummy_replay_wait", "Dummy", "Waits between replays", "", 0, {"A second", "Not at all", "Three seconds", "At random"}});
    game.features.push_back({"dummy_answer_wait", "Dummy", "Waits before its answer", "", 0, {"Not at all", "5 steps", "10 steps", "20 steps", "At random"}});
    game.features.push_back({"dummy_answer_strength", "Dummy", "Its answer's button", "", 0, {"Heavy", "Light", "Medium", "EX"}});
    static const char *const kOften[] = {"dummy_often_1", "dummy_often_2", "dummy_often_3", "dummy_often_4", "dummy_often_5", "dummy_often_6", "dummy_often_7", "dummy_often_8"};
    for (const char *one : kOften) {
        game.features.push_back({one, "Dummy", "How often this slot", "", 0, {"As the others", "Twice as often", "Four times as often", "Never"}});
    }
    game.features.push_back({"dummy_guard", "Dummy", "Guards",
                             "Player 2 guards player 1's attacks, standing or crouching as each needs: always; only for a moment "
                             "after being hit (to see whether a combo really is one); or one attack in two, at random.",
                             0, {"Off", "Always", "After a hit", "At random"}});
    if (!options.guardActions.empty()) {
        std::vector<const char *> names = {"Nothing"};
        for (const auto &action : options.guardActions) {
            names.push_back(action.name);
        }
        names.push_back("At random");
        game.features.push_back({"dummy_guard_action", "Dummy", "While guarding", options.guardActionsWords, 0, names});
    }
    game.features.push_back({"dummy_reversal", "Dummy", "Answers with the recording",
                             "Player 2 plays the recording once as soon as it can act after guarding, after being hit (or knocked "
                             "down, or thrown), or both.",
                             0, {"Off", "After guarding", "After being hit", "After either"}});
    game.features.push_back({"dummy_reversal_random", "Dummy", "Answers now and then",
                             "With an answer chosen: player 2 answers only one time in two, with any slot that has a recording, "
                             "so you cannot learn when or how it will."});
    if (options.answer) {
        game.features.push_back({"dummy_answer", "Dummy", "Answers with", "What player 2 answers with: the recording, or a move done on the first frame it can.", 0,
                                 {"The recording", "A throw", "A low kick", "A jump away", "A back dash", "Move 1", "Move 2", "Move 3", "Move 4", "Move 5", "Move 6", "The super art"}});
    }
    if (options.heldAction) {
        game.features.push_back({"dummy_tech", "Dummy", options.heldActionTitle, options.heldActionWords, 0, kPercentChoices});
    }
    if (!options.getUp.empty()) {
        std::vector<const char *> names = {"Where it fell"};
        for (const auto &action : options.getUp) {
            names.push_back(action.name);
        }
        names.push_back("At random");
        game.features.push_back({"dummy_getup", "Dummy", "Gets up", options.getUpWords, 0, names});
    }
    // (all of them training aids: the dummy is player 2 only in a training session)
    for (size_t n = first; n < TheGame().features.size(); n++) {
        TheGame().features[n].flags |= kFeatureTraining;
    }
}

uint32_t Dummy::Random() {
    m_g.random ^= m_g.random << 13;
    m_g.random ^= m_g.random >> 17;
    m_g.random ^= m_g.random << 5;
    return m_g.random;
}

std::vector<uint16_t> &Dummy::Slot() {
    return m_recordings[std::clamp(FeatureValue("dummy_slot"), 0, kSlots - 1)];
}

// A recording keeps the stick as it would be with the dummy standing on the right, so that it works from either
// side: this turns left and right about when the dummy stands on the left (both ways the same)
uint16_t Dummy::Turned(uint16_t held, bool onRight) const {
    const uint16_t sides = held & (kStickLeft | kStickRight);
    if (!onRight && (sides == kStickLeft || sides == kStickRight)) {
        held ^= kStickLeft | kStickRight;
    }
    return held;
}

void Dummy::Begin() {
    if (m_g.recording) {
        End();
    }
    m_answerAt = -1;
    m_g.reversal = false;  // (it may be playing the one about to go)
    m_g.recording = false; // (BeforeFrame takes it from here: the slot emptied, the count down)
}
void Dummy::End() {
    std::vector<uint16_t> &made = m_recordings[m_g.recordSlot];
    while (!made.empty() && made.back() == 0) {
        made.pop_back();
    }
    m_countdown = 0;
    m_g.recording = false;
}
size_t Dummy::Length(int slot) const {
    return m_recordings[std::clamp(slot, 0, kSlots - 1)].size();
}
Dummy::Recordings Dummy::Made() const {
    Recordings made;
    std::copy(std::begin(m_recordings), std::end(m_recordings), made.begin());
    return made;
}
void Dummy::SetMade(const Recordings &made) {
    for (size_t n = 0; n < made.size(); n++) {
        m_recordings[n] = made[n];
    }
    const std::vector<uint16_t> &now = m_recordings[std::clamp(m_g.replaySlot, 0, kSlots - 1)];
    if (m_g.replayAt >= now.size()) { // (the state was in the middle of a longer one)
        m_g.replayAt = First(now);
        m_g.reversal = false;
    }
}

int Dummy::Pause() {
    const int wait = FeatureValue("dummy_replay_wait");
    return wait == 1 ? 0 : wait == 2 ? 180 : wait == 3 ? 10 + static_cast<int>(Random() % 170u) : kReplayPause;
}

bool Dummy::StartReplay(bool any) {
    const int last = m_g.replaySlot;
    m_g.replaySlot = std::clamp(FeatureValue("dummy_slot"), 0, kSlots - 1);
    if (any) {
        int filled[kSlots * 4], count = 0;
        const bool order = FeatureOn("dummy_replay_order");
        for (int n = 0; n < kSlots; n++) {
            static constexpr int kTimes[] = {1, 2, 4, 0};
            const int often = kTimes[std::clamp(FeatureValue(("dummy_often_" + std::to_string(n + 1)).c_str()), 0, 3)];
            for (int k = 0; k < (order ? std::min(often, 1) : often) && !m_recordings[n].empty(); k++) {
                filled[count++] = n;
            }
        }
        if (count && order) { // (the next one after the last played)
            int next = filled[0];
            for (int k = count - 1; k >= 0; k--) {
                next = filled[k] > last ? filled[k] : next;
            }
            m_g.replaySlot = next;
        } else if (count) {
            m_g.replaySlot = filled[Random() % static_cast<uint32_t>(count)];
        }
    }
    m_g.replayAt = First(m_recordings[m_g.replaySlot]);
    return !m_recordings[m_g.replaySlot].empty();
}

// Where a replay of a recording starts: its first press ("Replays start": at the first press), or its beginning
uint32_t Dummy::First(const std::vector<uint16_t> &recording) const {
    uint32_t first = 0;
    if (FeatureValue("dummy_replay_start") == 0) {
        while (first < recording.size() && recording[first] == 0) {
            first++;
        }
    }
    return first < recording.size() ? first : 0;
}

void Dummy::Afresh() {
    m_g.replayAt = First(m_recordings[m_g.replaySlot]);
    m_g.replayPause = 0;
    m_g.reversal = false;
    m_g.was = Doing::Free;
    m_g.stunFrames = 0;
    m_g.inRange = m_g.guardThis = false;
    m_g.down = false;
}

void Dummy::BeforeFrame(uint16_t &one, uint16_t &two, const DummyView &view) {
    const bool record = FeatureOn("dummy_record");
    const bool replayAny = FeatureOn("dummy_replay_any"), replay = FeatureOn("dummy_replay") || replayAny;
    if (record && !m_g.recording) {
        Slot().clear(); // (switched on: a new recording, after the count down chosen)
        static constexpr int32_t kCounts[] = {0, 60, 180};
        m_countdown = kCounts[std::clamp(FeatureValue("dummy_record_start"), 0, 2)];
    }
    if (!record && m_g.recording) {
        // (switched off: without the standing about after the last press, which is only the time it took to work the
        // menu. The standing about before the first is kept, and left out as it plays if "Replays start" says so.)
        End();
    }
    if (replay && !m_g.replaying) {
        StartReplay(replayAny);
        m_g.replayPause = 0;
    }
    m_g.recording = record;
    m_g.replaying = replay;
    if (record) {
        m_g.recordSlot = std::clamp(FeatureValue("dummy_slot"), 0, kSlots - 1);
    }
    if (!view.fighting) {
        return;
    }
    constexpr uint16_t kHeld = kSticks | kButtons;
    const uint16_t keep = two & ~kHeld;
    if (static const bool told = getenv("SOLO_RECORDS") != nullptr; told) { // (testing: what the partner is doing, as it changes)
        static int last = -1;
        const int now = static_cast<int>(view.doing) + 100 * (m_g.reversal ? 2 : m_g.replaying ? 1 : 0) + 1000 * (record ? 1 : 0) + 10000 * m_g.replaySlot;
        if (now != last) {
            fprintf(stderr, "partner: doing %d%s%s slot %d at %d, slots %zu %zu %zu\n", static_cast<int>(view.doing), record ? " RECORDED" : "",
                    m_g.reversal ? " ANSWERS" : m_g.replaying ? " PLAYS" : "", m_g.replaySlot + 1, m_g.replayAt, m_recordings[0].size(), m_recordings[1].size(), m_recordings[2].size());
            last = now;
        }
    }
    if (record) {
        // Player 1's controls work player 2, and are kept (once the count down is over)
        if (m_countdown > 0) {
            m_countdown--;
        } else if (Slot().size() < kRecordingMost) {
            Slot().push_back(Turned(one & kHeld, view.onRight));
        }
        two = static_cast<uint16_t>(keep | (one & kHeld));
        one &= static_cast<uint16_t>(~kHeld);
        return;
    }
    const uint16_t away = view.onRight ? kStickRight : kStickLeft, towards = view.onRight ? kStickLeft : kStickRight;

    // What the dummy has just come out of
    const Doing doing = view.doing;
    const bool reeling = doing == Doing::HitStun || doing == Doing::GuardStun || doing == Doing::Held;
    m_g.stunFrames = reeling ? m_g.stunFrames + 1 : 0;
    const int reversal = FeatureValue("dummy_reversal"); // 1 after guarding, 2 after being hit, 3 either
    if (doing == Doing::Free && m_g.was != Doing::Free && !m_g.reversal && FeatureValue("dummy_answer") == 0) {
        const bool guarded = m_g.was == Doing::GuardStun;
        const bool hit = m_g.was == Doing::HitStun || m_g.was == Doing::Held;
        const bool sometimes = FeatureOn("dummy_reversal_random");
        if (((guarded && (reversal & 1)) || (hit && (reversal & 2))) && (!sometimes || (Random() & 0x100)) &&
            StartReplay(replayAny || sometimes)) {
            m_g.reversal = true;
        }
    }
    const Doing before = m_g.was;
    m_g.was = doing;

    // What it does left alone
    uint16_t held = two & kHeld; // (nothing chosen: player 2's own controls)
    bool busy = false;           // doing something of a recording's
    if (Answers(held, doing, towards, away)) {
        busy = true;
    } else if (m_g.reversal) {
        const std::vector<uint16_t> &recording = m_recordings[m_g.replaySlot];
        held = Turned(recording[m_g.replayAt], view.onRight);
        busy = true;
        if (++m_g.replayAt >= recording.size()) {
            m_g.reversal = false;
            m_g.replayAt = First(recording);
            m_g.replayPause = Pause();
        }
    } else if (replay) {
        const std::vector<uint16_t> &recording = m_recordings[m_g.replaySlot];
        held = 0;
        if (recording.empty()) {
            StartReplay(replayAny);
        } else if (m_g.replayPause > 0) {
            m_g.replayPause--;
        } else {
            held = Turned(recording[m_g.replayAt], view.onRight);
            busy = true;
            if (++m_g.replayAt >= recording.size()) {
                StartReplay(replayAny);
                m_g.replayPause = Pause();
            }
        }
    } else if (FeatureOn("dummy_crouch")) {
        held = kStickDown;
    } else if (FeatureOn("dummy_super_jump")) { // (down, then up: a tap down just before is what makes it a high one)
        held = m_springs++ % 8 < 3 ? kStickDown : kStickUp;
    } else if (FeatureOn("dummy_jump")) {
        held = kStickUp;
    } else if (FeatureOn("dummy_stand")) {
        held = 0;
    }

    // Guarding: when the game's own test says something is near enough to guard: away from player 1, standing or
    // crouching as the attack needs. (Holding away all the time would walk it into the corner.)
    // (1 always, 2 after the first hit, 3 at random; the hit confirm drill: at random, whatever is chosen)
    const int guard = FeatureOn("hit_confirm_drill") ? 3 : FeatureValue("dummy_guard");
    const bool inRange = guard && !busy && (view.attackInRange || doing == Doing::GuardStun); // (solo: and for as long as it guards: a kick chained out of another reads as
                                                                                              // the first one's recovery, and the guard was let go just before it hit)
    if (inRange && !m_g.inRange) {
        m_g.guardThis = guard == 1 || (guard == 2 && view.sinceHit < kGuardAfterHit) || (guard == 3 && (Random() & 0x100));
    }
    m_g.inRange = inRange;
    if (inRange && (m_g.guardThis || doing == Doing::GuardStun)) {
        held = static_cast<uint16_t>(away | (view.guardStanding ? 0 : kStickDown));
    }
    // While guarding a hit
    if (doing == Doing::GuardStun) {
        const int actions = static_cast<int>(g_options.guardActions.size());
        int action = FeatureValue("dummy_guard_action");
        if (action == actions + 1) {
            // (at random: one of them, or nothing, chosen as each guarding begins)
            if (m_g.stunFrames == 1) {
                m_g.guardPick = static_cast<int32_t>(Random() % static_cast<uint32_t>(actions + 1));
            }
            action = m_g.guardPick;
        }
        if (action >= 1 && action <= actions) {
            const DummyOptions::Action &chosen = g_options.guardActions[action - 1];
            const uint16_t does = chosen.held(m_g.stunFrames, towards, away);
            held = chosen.whileGuarding ? static_cast<uint16_t>(held | does) : does;
        }
    }
    // Held (thrown): the escape tried for the share of throws chosen, decided by the dice as each throw begins
    const int tech = ChoicePercent(FeatureValue("dummy_tech"));
    if (doing == Doing::Held && before != Doing::Held) {
        m_g.techPick = Chance(tech);
    }
    if (doing == Doing::Held && g_options.heldAction && tech && m_g.techPick) {
        held = g_options.heldAction(m_g.stunFrames, towards, away);
    }
    // Knocked down
    const bool down = view.knowsDown ? view.down : (doing == Doing::HitStun && m_g.stunFrames > g_options.downAfter);
    const int ways = static_cast<int>(g_options.getUp.size());
    if (down && !m_g.down) {
        m_g.getUpPick = static_cast<int32_t>(Random() % static_cast<uint32_t>(ways + 1)); // (at random: as it goes down)
    }
    m_g.down = down;
    if (down && !(busy && m_answerAt >= 0)) { // (nor over the answer's motion)
        int getUp = FeatureValue("dummy_getup");
        if (getUp == ways + 1) {
            getUp = m_g.getUpPick;
        }
        if (getUp >= 1 && getUp <= ways) {
            held = g_options.getUp[getUp - 1].held(m_g.stunFrames, towards, away);
        }
    }
    two = static_cast<uint16_t>(keep | held);
}

// solo: the answer by a move's name. Its motion begins while the dummy still reels, so that its button is pressed on the first frame it can move;
// hit again before that, it waits for the new end; an end that is not known yet (the first time a way of getting up is seen): as it is free
bool Dummy::Answers(uint16_t &held, Doing doing, uint16_t towards, uint16_t away) {
    const int in = g_options.recoversIn ? g_options.recoversIn() : -1;
    const int which = FeatureValue("dummy_answer"), after = FeatureValue("dummy_reversal");
    if (!which || !after || !g_options.answer) {
        m_answerAt = -1, m_answers = m_reeled = false;
        return false;
    }
    const bool reeling = doing == Doing::HitStun || doing == Doing::GuardStun || doing == Doing::Held;
    if (reeling) {
        if (!m_reeled) {
            m_answerAt = -1;
            m_answers = !FeatureOn("dummy_reversal_random") || (Random() & 0x100);
            static constexpr int kWaits[] = {0, 5, 10, 20};
            const int wait = FeatureValue("dummy_answer_wait");
            m_answerWait = wait == 4 ? static_cast<int>(Random() % 31u) : kWaits[std::clamp(wait, 0, 3)];
        }
        m_reeled = true;
        if (m_answerAt < 0 || in < 0 || in > static_cast<int>(m_answer.size())) {
            m_answerAt = -1;
        }
    }
    m_reeledAs = reeling ? doing : m_reeledAs;
    const bool wanted = m_answers && (after & (m_reeledAs == Doing::GuardStun ? 1 : 2));
    if (m_answerWait > 0 && wanted && m_reeled) { // (later on purpose: from when it can move)
        m_answerWait -= !reeling && doing == Doing::Free;
        return false;
    }
    if (m_answerAt < 0 && wanted && m_reeled && (reeling ? in >= 0 : doing == Doing::Free)) {
        size_t press = 0;
        std::vector<uint16_t> now = g_options.answer(which, towards, away, press);
        if (!now.empty() && (!reeling || in <= static_cast<int>(press))) {
            m_answer = std::move(now);
            m_answerAt = 0;
        }
    }
    if (!reeling) {
        m_reeled = false;
    }
    if (m_answerAt < 0) {
        return false;
    }
    held = m_answer[static_cast<size_t>(m_answerAt)];
    if (++m_answerAt >= static_cast<int>(m_answer.size())) {
        m_answerAt = -1, m_answers = false;
    }
    return true;
}

void Dummy::Serialize(Archive &ar) {
    ar.Mark(0x44554D59);
    ar.Pod(m_g);
    for (int n = 0; n < (ar.version == 0 || ar.version >= 9 ? kSlots : 3); n++) { // (three before 2026-12-30)
        ar.Vec(m_recordings[n]);
    }
    if (ar.version == 0 || ar.version >= 7) { // (a save state from before has none)
        ar.Pod(m_countdown);
    } else {
        m_countdown = 0;
    }
}

void Dummy::Hud(std::vector<HudLine> &lines, float y) const {
    if (!m_g.recording && !m_g.replaying) {
        return;
    }
    char text[48];
    const std::vector<uint16_t> &recording = m_recordings[m_g.recording ? m_g.recordSlot : m_g.replaySlot];
    if (m_g.recording && m_countdown > 0) {
        snprintf(text, sizeof(text), "REC %d  in %d", m_g.recordSlot + 1, (m_countdown + 59) / 60);
    } else if (m_g.recording) {
        snprintf(text, sizeof(text), "REC %d  %.1f s", m_g.recordSlot + 1, static_cast<double>(recording.size()) / 60.0);
    } else if (recording.empty()) {
        snprintf(text, sizeof(text), "nothing recorded");
    } else {
        snprintf(text, sizeof(text), "PLAY %d  %.1f / %.1f s", m_g.replaySlot + 1, m_g.replayAt / 60.0, static_cast<double>(recording.size()) / 60.0);
    }
    lines.push_back({0.5f, y, 0, text});
}

// --- boxes ---

HudBox ToPicture(const StageBox &box, int cameraX, int cameraY, int floorLine) {
    HudBox shown;
    shown.x = box.x - box.halfWidth - cameraX;
    shown.y = floorLine - (box.y - cameraY) - box.halfHeight;
    shown.width = box.halfWidth * 2;
    shown.height = box.halfHeight * 2;
    switch (box.kind) {
    case BoxKind::Attack: shown.r = 255, shown.g = box.thrown ? 140 : 40, shown.b = 40; break;
    case BoxKind::Push: shown.r = 60, shown.g = 220, shown.b = 90; break;
    case BoxKind::Throw: shown.r = 250, shown.g = 230, shown.b = 60; break;
    case BoxKind::ThrowRange: shown.r = 250, shown.g = 230, shown.b = 60, shown.fill = 0; break;
    default: shown.r = 70, shown.g = 130, shown.b = 255; break;
    }
    return shown;
}

} // namespace cps3recomp::fight
