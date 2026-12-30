<div align="center">

<picture><source media="(prefers-color-scheme: light)" srcset="pictures/logo-light.png"><img src="pictures/logo.png" width="620" alt="Third Strike: Solo Edition"></picture>

### The arcade original, untouched. Everything else is up to you.

`Single-player` &nbsp; `Free` &nbsp; `Windows 10 and 11` &nbsp; `Controller ready`

<p><img src="pictures/clip.webp" width="760" alt="The game in motion: four fights"></p>

Version 0.5.4<br>
<br>
[How to install](#download) &nbsp;·&nbsp; [YouTube](https://www.youtube.com/@3SDEV)

</div>

<br>

### Arcade mode is the arcade game

Same opponents, same difficulty, same pace. Every move, every hit and all the timing are the original's. It's only presented in a different way: new menus, a new character select and a widescreen picture. Want it like the cabinet? You can have 4:3 with scanlines instead, in Options.

### And if you want more

| | |
|---|---|
| **Sparring** | Full matches against new opponents, built from Fightcade replays of real players, from beginner to top rank. Still being worked on, and never in arcade mode. |
| **Practice** | See hit boxes, how fast each move is, and whether your parry was early or late. Slow it down, rewind, try again. |
| **World Tour** | A journey around the world, inspired by the one in *Street Fighter Alpha 3*, with stages rebuilt in 3D. In progress: one stop so far, New York. |
| **Settings** | Picture, colors, sound, color-blind help, what's shown in a fight, and more. Anything that changes how a fight plays is off until you turn it on. |

### Good to know

- **Is it an easier version?** No. The fights are the same, and arcade mode is as hard as it always was.
- **Does it replace playing online?** No. It's just another way to engage with the game.
- **Is it made with AI?** The code is written with Claude, an AI, and directed by one person. It stands on years of work by this community, all of it [credited below](#credits).

### How it's made

**The fights are checked, not promised.** Every time the game's code changes, the same matches are played in Solo Edition and in the unchanged arcade game (both running in SF3comp), 5,000 frames each, and both fighters are compared frame by frame. If anything differs, it doesn't go out. That's how new menus and widescreen can go in without changing how it plays.

**The opponents come from replays.** So far that's recorded matches of about 100 Fightcade players, ranked D to S. Their habits are counted: how often they jump, throw, parry and block, how far apart they stand, how they move the stick. Each bot level is built from players of that level, then counted by the same tool and compared with them. Most of the recordings are from lower and middle ranks today. More high-ranked replays are the next step.

**They don't replace playing people.** They're there for when you want to play alone. Computer opponents usually teach you habits that only work on computer opponents. These are meant to act enough like people that you pick up fewer of those.

<details>
<summary><b>How the data is kept clean</b></summary>
<br>

- Only real matches between two people count. Test recordings are left out.
- The replays are picked by hand and played back in Fightcade's own replay viewer. Nothing is scraped from its site.
- Original recordings are never edited. Every number is worked out again from them, so a fixed mistake is fixed everywhere.
- Recordings with missing frames count for less, or not at all. So do players whose rank clearly doesn't fit how they play.
- A player's games in a set count as one sample, not many, so a long set doesn't tip the numbers. The same person in two different sets isn't always recognized.
- Small samples aren't trusted. Early findings from 10 players changed at 20, so we wait for at least 15 per rank. A and S rank aren't there yet.
- Wrong guesses are written down as wrong, not quietly dropped.
- No names are kept in the results or in the game, and the recordings aren't shared.

</details>

**Every update is played by a person first.** The checks catch what can be measured. Whether it feels right can't be.

<br>

<a name="download"></a>
<h2><picture><source media="(prefers-color-scheme: light)" srcset="pictures/title-1-light.png"><img src="pictures/title-1.png" height="28" alt="Download"></picture></h2>

1. **[Download Launcher.zip](https://github.com/cee-sudo/punchy-game/releases/latest/download/Launcher.zip)** and unzip it anywhere.
2. Open **Third Strike.exe**.
3. Choose your own copy of the game (not included): *Street Fighter III 3rd Strike: Fight for the Future* (**Japan 990512, NO CD**), as `sfiii3nr1.zip`. If you play on Fightcade, it's found by itself.
4. Press **Play**.

Windows may say it doesn't know the program. That's because it's new and not signed. When there's a new version, the launcher says so. Press **Update**, and both the launcher and the game are updated. To know that, it asks GitHub when it opens, and it sends nothing about you.

<br>

<a name="credits"></a>
<h2><picture><source media="(prefers-color-scheme: light)" srcset="pictures/title-5-light.png"><img src="pictures/title-5.png" height="28" alt="Credits"></picture></h2>

<details>
<summary><b>Everyone whose work is in this</b></summary>
<br>

- **[SF3comp](https://github.com/tmcleroy/sf3comp) by Tommy McLeroy (tmcleroy)**: the native port this is a modified version of.
- **Solo Edition** by cee-sudo, with code written with Claude.
- **[MAME](https://www.mamedev.org/)'s CPS-3 driver** by David Haywood, Andreas Naive, Tomasz Slanina and ElSemi: how the arcade board works.
- **Coin-Op Collection (atrac17)** and **[jtcores](https://github.com/jotego/jtcores) (jotego)**: the board's exact timing.
- **[3rd_training_lua](https://github.com/Grouflon/3rd_training_lua) by Grouflon**: where the game keeps things in memory.
- **[3s-decomp](https://github.com/crowded-street/3s-decomp) by crowded-street** and **[sfIII3-cps3-decomp](https://github.com/gibletto/sfIII3-cps3-decomp) by gibletto**: names for the game's routines.
- **[SuperCombo wiki](https://wiki.supercombo.gg/)** and its writers: advice on fighters and super arts.
- The libraries inside, by Igor Pavlov, Sean Barrett, David Reid, Lieff, Panayiotis Lipiridis and others: all in the [third-party notices](source/THIRD_PARTY_NOTICES.md).
- **Capcom**, who made Street Fighter III.

</details>

<br>

<h2><picture><source media="(prefers-color-scheme: light)" srcset="pictures/title-6-light.png"><img src="pictures/title-6.png" height="28" alt="Legal"></picture></h2>

<details>
<summary><b>An unofficial fan project, not connected to Capcom and not monetized in any way</b></summary>
<br>

**This is an unofficial fan project.** It is not made, approved or supported by Capcom, and has no connection to them. It's free and not monetized in any way.

**The game is not included.** There is no game file, and no game code, art, music or sound, in the source or in the program it builds. It only runs with your own copy of the game, which it reads and never changes. Please don't ask for game files or links to them here.

**What belongs to Capcom.** *Street Fighter*, *Street Fighter III: 3rd Strike*, the characters, the art and the music belong to Capcom Co., Ltd. The names are used only to say which game this works with. The pictures on this page show the game running from a player's own copy, and what they show of it is Capcom's too.

**What is ours to share.** The code is free software under the [GNU GPL v3](LICENSE), like SF3comp's: you may use, change and share it under the same terms. It comes with no warranty. Code by others keeps its own license, listed in the [third-party notices](source/THIRD_PARTY_NOTICES.md).

**Do you hold rights to something here?** Please open an issue on this page and say what it is. It will be looked at promptly, and removed if it shouldn't be here.

</details>
