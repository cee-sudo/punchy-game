// SPDX-License-Identifier: GPL-3.0-only
// solo: Helper mode, what a newcomer is told while picking: how hard each fighter is to start with, which super art to take, and what
// they are like, in plain words. The levels are the trainer's own judgment (roster.lua in the user's fightcademodding repo, with its
// sources), not a list of who is strongest
#pragma once

namespace port {
struct SoloHelp {
    const char *key;
    int level;           // 0 easy, 1 medium, 2 hard
    const char *line;
    int advised[3];      // each super art: 0 not recommended, 1 sometimes, 2 recommended (the community wiki's words where read, else the
                         // guides' pick: fightcademodding docs/knowledge/GAME.md)
    const char *supers[3];
};
constexpr SoloHelp kSoloHelp[] = {
    {"ryu", 0, "Has a fireball for far away and an uppercut for jumpers. Great for learning.", {2, 0, 2},
     {"A big fireball that is easy to land after a hit.", "One huge uppercut. Use it when they miss something big.", "A fireball that can't be blocked, but you must charge it first."}},
    {"ken", 0, "Fast and aggressive, with simple moves that hit hard.", {0, 0, 2},
     {"A chain of uppercuts. You have to be close.", "Knocks jumpers out of the air. Mash kick for more hits.", "A fast rush of kicks. Works after two low light kicks."}},
    {"alex", 0, "Big and strong, with hard hits and powerful throws.", {0, 2, 0},
     {"A giant throw. They can jump away from it.", "A fast rush. Works after his standing medium kick.", "A leaping grab that dazes. They can see it coming."}},
    {"urien", 2, "Big and strong, but his moves and combos take the most practice.", {0, 0, 2},
     {"A simple rush of punches, good after a hit.", "A slow electric ball that controls space.", "A wall that traps them. His best, but it takes practice."}},
    {"sean", 2, "Simple moves, but they leave him open. Hard to win with.", {2, 2, 2},
     {"A fireball. Short bar, so you get to use it often.", "An uppercut that beats attacks when you are under pressure.", "A fast rush that goes a long way."}},
    {"chunli", 0, "Fast walk and long kicks. Wins by staying just out of reach.", {1, 2, 0},
     {"A burst of energy all around her. Close range only.", "A rush of kicks. Works after her low medium kick.", "Rising kicks for hitting jumpers."}},
    {"dudley", 1, "A boxer. Weak from far away, scary up close.", {2, 1, 2},
     {"A chain of uppercuts for up close.", "Fast punches with the most damage. Mash punch.", "One big punch. Good against jumpers and after a hit."}},
    {"elena", 0, "Long legs that hit from far away. Good even without combos.", {2, 2, 2},
     {"Flip kicks for hitting jumpers. Short bar, so you get it often.", "A rush of kicks, good after a hit.", "Gives health back, but you need time and space to do it."}},
    {"gouki", 1, "Like Ryu, but hits harder and has the least health in the game.", {2, 0, 0},
     {"A big fireball, on the ground or in the air.", "A chain of uppercuts for when they miss something.", "A spinning kick, on the ground or in the air."}},
    {"yang", 0, "Fast, with simple attacks that are safe to use. Can't take many hits.", {0, 2, 1},
     {"A rising palm strike. They can still react to it.", "Fast rising kicks, good after a hit.", "Shadows copy your attacks for a while. Needs long combos."}},
    {"necro", 2, "Stretchy arms that hit from far away. Weak up close.", {1, 0, 2},
     {"An electric field around him. Good against jumpers.", "A strong throw. You have to be close.", "A shock that is good after a hit and helps to daze them."}},
    {"remy", 1, "Keeps you away with fireballs. Hold a direction first, then attack.", {2, 2, 0},
     {"Seven fireballs in a row. Safe to use, even if blocked.", "A flying kick. Good against jumpers and after a hit.", "Catches their attack and hits back. You have to guess when."}},
    {"q", 1, "Slow but very tough. Taunting makes him even tougher.", {2, 1, 0},
     {"A simple rush, good after a hit.", "Two very big punches.", "Powers him up for a while: then pick a punch or a grab."}},
    {"hugo", 1, "A giant with the most health. Slow, with massive throws.", {2, 0, 2},
     {"The biggest throw in the game, with a very hard input.", "Only catches someone who is in the air.", "A rush that works after a light punch."}},
    {"makoto", 2, "Enormous damage, but the slowest walk. You have to dash in.", {2, 2, 1},
     {"A fast rush of five punches. Simple and strong.", "Jumps off the wall into a kick. Distance matters.", "Makes her hit much harder, but she can't block."}},
    {"ibuki", 2, "A fast ninja with many tricks and little health.", {2, 0, 1},
     {"A storm of knives, only in the air. Short bar, so you get it often.", "A throw up close, a shot from further away.", "A dashing strike, good after a hit."}},
    {"oro", 2, "Strange moves and a double jump. Takes time to understand.", {0, 2, 2},
     {"Turns punches into grabs for a while.", "A big energy ball. Simple, and you get it often.", "Rocks float around him for long combos. Lots of practice."}},
    {"twelve", 2, "Can fly, with odd moves and low damage. Tricky to win with.", {2, 0, 0},
     {"Spikes that are good after a hit and against jumpers.", "A rush you can only do in the air.", "Turns him into the other fighter for a while."}},
    {"yun", 2, "One of the strongest, but only with long, fast combos.", {0, 0, 2},
     {"One fast, strong palm strike.", "A rush of punches. Short bar, so you get it often.", "Powers him up for huge combos. His best, but it takes practice."}},
};
} // namespace port
