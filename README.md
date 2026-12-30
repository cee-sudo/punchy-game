<div align="center">

<picture><source media="(prefers-color-scheme: light)" srcset="pictures/logo-light.png"><img src="pictures/logo.png" width="620" alt="Third Strike: Solo Edition"></picture>

### Third Strike, but single-player

`Single-player` &nbsp; `Free` &nbsp; `Windows 10 and 11` &nbsp; `Controller ready`

<p><img src="pictures/clip.webp" width="760" alt="The game in motion: four fights"></p>

Version 0.5.4<br>
<br>
[How to install](#download) &nbsp;·&nbsp; [YouTube](https://www.youtube.com/@3SDEV)

</div>

<br>

This is Third Strike with a new front end and some extra stuff to do on your own.

Arcade mode is still the arcade game. I haven't touched the opponents, the difficulty, the damage or the timing. It has new menus and it's in widescreen, but you can switch to 4:3 with scanlines in Options.

Other things in it:

- Sparring, against bots I'm building from Fightcade replays
- A practice mode with hit boxes, move timings, slow motion and rewind
- A World Tour mode inspired by the one in Alpha 3. One stop is done so far, New York, in 3D
- A lot of settings. The ones that change how a fight plays start turned off

It's not a replacement for playing online. It's just another way to engage with the game.

### The bots

They're only in Sparring and World Tour, never in arcade mode. So far I've recorded about 100 players from Fightcade replays, D rank up to S, and each bot level is based on players at that level. Most of them are D, C and B, so I still need a lot more high rank matches.

They're for when you feel like playing alone. Playing the CPU a lot gives you habits that only work on the CPU, and I'm hoping these do less of that. They're still pretty rough.

<details>
<summary>How I handle the replays</summary>
<br>

I pick the replays and play them back in Fightcade's own viewer while a script records what both players do. Nothing gets scraped from the site. I don't keep names, and the recordings stay on my PC.

Test recordings don't count. Neither do ones with too many missing frames, or where someone's rank obviously doesn't match how they play. I also don't trust a number until there are at least 15 players behind it, and A and S rank aren't there yet.

</details>

### How it's made

I decide what goes in and Claude (an AI) writes the code. When the game's code changes, the same matches get run in this version and in the unchanged arcade game, and the fighters have to match on every frame. Then I play it myself before it goes out.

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
