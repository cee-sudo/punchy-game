<div align="center">

<img src="pictures/logo.png" width="480" alt="Third Strike: Solo Edition">

### The arcade classic, made for playing alone

`Single-player` &nbsp; `Beginner friendly` &nbsp; `Windows 10 and 11` &nbsp; `Controller ready`

<p><img src="pictures/clip.webp" width="760" alt="The game in motion: four fights"></p>

**[Download version 0.3.8](https://github.com/cee-sudo/punchy-game/releases)** (still in development)<br>
[Watch on YouTube](https://www.youtube.com/@3SDEV) &nbsp;·&nbsp; [What you need](#what-you-need) &nbsp;·&nbsp; [Build it yourself](#build-it-yourself)

</div>

<br>

<h2><img src="pictures/title-about.png" height="28" alt="About the game"></h2>

<img src="pictures/menu.webp" align="left" width="56%" alt="The main menu, with Training chosen">

<br>

### Opponents that play like people

There are five levels. **New** plays like a first-timer, then **D**, **C** and **B** get tougher, up to **A**, the hardest. Start at New and move up when you keep winning.

<br clear="all">

<img src="pictures/select.webp" align="right" width="56%" alt="Choosing Necro at character select">

<br>

### Knowledge counts

Every fighter tells you how hard they are and how they win. Every super art tells you if it's a good first choice.

<br clear="all">

<img src="pictures/fight.webp" align="left" width="56%" alt="Makoto kicks Hugo">

<br>

### The real arcade fights

Moves, damage, timing and controls are left alone, so what you learn here carries over. The fights are checked frame by frame against the SF3comp release this is built on.

<br clear="all">

<a name="what-you-need"></a>
<h2><img src="pictures/title-2.png" height="28" alt="What you need"></h2>

- **A PC** with Windows 10 or 11, 64-bit
- **A controller**, an arcade stick or a keyboard
- **Your own copy of the game** (not included), as `sfiii3nr1.zip`: *Street Fighter III 3rd Strike: Fight for the Future* (**Japan 990512, NO CD**)

**To install it:** download the zip, unzip it anywhere, open `Third Strike.exe`, choose your game file and press PLAY. If you play on Fightcade, your game file is found by itself. Windows may say it doesn't know the program, because it is new and not signed.

<br>

<a name="build-it-yourself"></a>
<h2><img src="pictures/title-4.png" height="28" alt="Build it yourself"></h2>

<details>
<summary><b>For people who build programs themselves</b></summary>
<br>

Building takes CMake, Ninja, a C++20 compiler, Python 3, SDL 3 and zlib in [MSYS2](https://www.msys2.org/) (its MinGW 64-bit shell). [More in SF3comp's guide](https://github.com/tmcleroy/sf3comp/blob/main/docs/BUILDING.md).

```sh
cd source
cmake -S . -B build/sfiii3 -G Ninja -DGAME=sfiii3
ninja -C build/sfiii3 sfiii3.exe
sh solo_launcher/build.sh
```

Nothing of the game is in this code or in the program it builds. The fights, pictures and sounds all come from your own game file as you play. The fighters' pictures in the menus are made from it too, the first time you press PLAY.

</details>

<br>

<h2><img src="pictures/title-5.png" height="28" alt="Credits"></h2>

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

<h2><img src="pictures/title-6.png" height="28" alt="Legal"></h2>

**This is an unofficial fan project.** It is not made, approved or supported by Capcom, and has no connection to them. It's free and not monetized in any way.

**The game is not included.** There is no game file, and no game code, art, music or sound, in the source or in the program it builds. It only runs with your own copy of the game, which it reads and never changes. Please don't ask for game files or links to them here.

**What belongs to Capcom.** *Street Fighter*, *Street Fighter III: 3rd Strike*, the characters, the art and the music belong to Capcom Co., Ltd. The names are used only to say which game this works with. The pictures on this page show the game running from a player's own copy, and what they show of it is Capcom's too.

**What is ours to share.** The code is free software under the [GNU GPL v3](LICENSE), like SF3comp's: you may use, change and share it under the same terms. It comes with no warranty. Code by others keeps its own license, listed in the [third-party notices](source/THIRD_PARTY_NOTICES.md).

**Do you hold rights to something here?** Please open an issue on this page and say what it is. It will be looked at promptly, and removed if it shouldn't be here.
