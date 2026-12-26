# Building Third Strike: Solo Edition

Run these from the folder above this one.

Building takes CMake, Ninja, a C++20 compiler, Python 3, SDL 3 and zlib in [MSYS2](https://www.msys2.org/) (its MinGW 64-bit shell). [More in SF3comp's guide](https://github.com/tmcleroy/sf3comp/blob/main/docs/BUILDING.md).

```sh
cmake -S . -B build/sfiii3 -G Ninja -DGAME=sfiii3
ninja -C build/sfiii3 sfiii3.exe
sh solo_launcher/build.sh
```

Nothing of the game is in this code or in the program it builds. The fights, pictures and sounds all come from your own game file as you play. The fighters' pictures in the menus are made from it too, the first time you press PLAY.
