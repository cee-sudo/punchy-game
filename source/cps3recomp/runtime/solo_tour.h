// SPDX-License-Identifier: GPL-3.0-only
// solo: World Tour, what it is made of (the user's design, 2026-12-31; docs/WORLDTOUR.md of the trainer's repo): Ken against everybody, each where the original has
// them, and what they say to each other. The lines are our own, never the game's. Read by the menus (port/) and by the game's side (games/sfiii3/src/solo_tour.cpp)
#pragma once

#include <iterator>

namespace cps3recomp {

struct TourLine {
    bool me;          // (Ken says it)
    const char *text; // (nullptr: none)
};
struct TourFight {
    const char *key; // (solo_moves.inc's names)
    int number;      // ... and the game's
    int stage;       // (kSoloStages' numbers)
    int art;         // their super art, 0 to 2
    TourLine before[2], won[2], lost;
};
// In the order NEXT FIGHT goes. The strange ones are the later ones ("all the freaks should be bosses", the user)
constexpr TourFight kTour[] = {
    {"alex", 1, 2, 1, {{false, "YOU LOST?"}, {true, "NOT LATELY."}}, {{false, "...LUCKY."}, {true, "STILL NOT LOST."}}, {false, "EXIT'S THAT WAY."}},
    {"dudley", 4, 5, 2, {{false, "DO KEEP YOUR GUARD UP, SIR."}, {true, "DO WATCH THE MUSTACHE."}}, {{false, "SPLENDID PUNCH."}, {true, "YOU TOO, CHAMP."}}, {false, "BETTER LUCK NEXT TIME, SIR."}},
    {"ibuki", 7, 8, 0, {{false, "CAN WE HURRY? I HAVE SCHOOL."}, {true, "THEN DON'T BLINK."}}, {{false, "YOU DIDN'T SEE THAT!"}, {true, "SEE WHAT?"}}, {false, "TOO SLOW!"}},
    {"makoto", 17, 18, 0, {{false, "FIGHT ME!"}, {true, "HELLO TO YOU TOO."}}, {{false, "GOOD FIGHT!"}, {true, "I'M RIGHT HERE. NO NEED TO YELL."}}, {false, "GET UP! WE'RE NOT DONE!"}},
    {"yun", 3, 4, 2, {{false, "TRY TO KEEP UP, OLD MAN."}, {true, "OLD?"}}, {{false, "NOT BAD, OLD MAN."}, {true, "STOP THAT."}}, {false, "NEED A NAP?"}},
    {"chunli", 16, 17, 1, {{false, "DOES ELIZA KNOW YOU'RE HERE?"}, {true, "...DON'T TELL HER."}}, {{false, "GO HOME, KEN."}, {true, "YES, OFFICER."}}, {false, "YOU'RE OUT OF SHAPE."}},
    {"hugo", 6, 7, 0, {{false, "SMALL MAN."}, {true, "EVERYONE'S SMALL TO YOU."}}, {{false, "STRONG SMALL MAN."}, {true, "I'LL TAKE IT."}}, {false, "SMALL MAN SLEEP NOW."}},
    {"q", 18, 5, 1, {{false, "..."}, {true, "TALKATIVE GUY."}}, {{false, "..."}, {true, "GOOD TALK."}}, {false, "..."}},
    {"necro", 5, 6, 2, {{false, "DON'T STARE."}, {true, "HARD NOT TO."}}, {{false, "HA! THAT ONE HURT!"}, {true, "YOU OKAY?"}}, {false, "WHO'S STARING NOW?"}},
    {"urien", 13, 14, 2, {{false, "KNEEL AND BE FORGOTTEN."}, {true, "DO PEOPLE EVER GO FOR THAT?"}}, {{false, "YOU WILL BE FORGOTTEN!"}, {true, "NOT BY YOU."}}, {false, "THERE. YOU KNELT."}},
    {"gouki", 14, 15, 0, {{false, "FIGHT, OR DIE."}, {true, "I'LL FIGHT."}}, {{false, "YOU HELD BACK."}, {true, "THAT'S WHY YOU'RE ALIVE."}}, {false, "WEAK."}},
};
// Left out for now: no replays to play them by yet (the user, 2026-12-31: only the fighters with the new bots).
// One who gets a line in solo_taste.inc goes back up into the list
[[maybe_unused]] constexpr TourFight kTourLater[] = {
    {"sean", 12, 13, 2, {{false, "MASTER KEN! ROUND TWO!"}, {true, "WE NEVER HAD A ROUND ONE."}}, {{false, "AGAIN!"}, {true, "TOMORROW."}}, {false, "DID I JUST WIN?!"}},
    {"elena", 8, 9, 1, {{false, "WANT TO BE FRIENDS?"}, {true, "ASK ME AFTER."}}, {{false, "SO? FRIENDS?"}, {true, "FRIENDS."}}, {false, "THAT WAS FUN! ONE MORE?"}},
    {"remy", 20, 21, 0, {{false, "GO HOME."}, {true, "AFTER THIS."}}, {{false, "...NOW GO HOME."}, {true, "YEAH."}}, {false, "FIGHTERS. ALL THE SAME."}},
    {"yang", 10, 11, 2, {{true, "AREN'T YOU THE OTHER ONE?"}, {false, "HE'S THE OTHER ONE."}}, {{false, "DON'T TELL YUN."}, {true, "TELL HIM WHAT?"}}, {false, "TELL YUN WHO WON."}},
    {"ryu", 2, 3, 0, {{false, "READY?"}, {true, "ALWAYS."}}, {{false, "GOOD FIGHT."}, {true, "SAME TIME NEXT YEAR?"}}, {false, "AGAIN?"}},
    {"oro", 9, 10, 1, {{false, "ONE ARM IS ENOUGH."}, {true, "USE BOTH."}}, {{false, "MAYBE BOTH, NEXT TIME."}, {true, "MAYBE?"}}, {false, "WAKE ME WHEN YOU'RE BETTER."}},
    {"twelve", 19, 20, 0, {{false, "COPY KEN."}, {true, "THERE'S ONLY ONE."}}, {{false, "COPY FAILED."}, {true, "TOLD YOU."}}, {false, "COPY COMPLETE."}},
    {"gill", 0, 1, 0, {{false, "I FORGIVE YOU, KEN."}, {true, "I HAVEN'T DONE ANYTHING YET."}}, {{false, "...I FORGIVE EVEN THIS."}, {true, "SAVE IT."}}, {false, "BE AT PEACE."}},
};
constexpr int kTourFights = static_cast<int>(std::size(kTour));
constexpr int kTourKen = 11, kTourKenArt = 2; // (his third super art: the easiest one to hit with)
// The three goals of a fight, as bits; all in one fight for PERFECT!
constexpr const char *kTourGoals[3] = {"WIN THE FIGHT", "LOSE NO ROUND", "KEEP HALF YOUR HEALTH"};
constexpr int TourCount(int goals) {
    return (goals & 1) + (goals >> 1 & 1) + (goals >> 2 & 1);
}

} // namespace cps3recomp
