# Brake The Bricks (C++)

A C++17 brick-breaker game using GLFW + OpenGL 2.1 and the Full HD art pack in `assets` (see its README).

## Build and run

```sh
sudo apt install libglfw3-dev libgl1-mesa-dev   # once
cmake -S . -B build
cmake --build build -j
./build/brake_the_bricks
```

### Windows 10/11

With [MSYS2](https://www.msys2.org), in the **UCRT64** shell:

```sh
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-glfw   # once
cmake -S . -B build -G Ninja
cmake --build build
./build/brake_the_bricks.exe
```

To run it from outside that shell, copy `glfw3.dll`, `libstdc++-6.dll`, `libgcc_s_seh-1.dll` and
`libwinpthread-1.dll` from `C:\msys64\ucrt64\bin` next to the `.exe`.

With Visual Studio 2022 ("Desktop development with C++") and [vcpkg](https://vcpkg.io):

```sh
vcpkg install glfw3:x64-windows   # once
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake
cmake --build build --config Release
build\Release\brake_the_bricks.exe
```

The game opens without a console window; if it cannot start, the error is shown in a message box.

The field is 1920x1080. The window opens at 80% of the screen and keeps the aspect ratio when resized.

## Controls

| Keyboard | Mouse | Gamepad | Action |
| --- | --- | --- | --- |
| Left / Right | Move | Left stick or D-pad | Move the paddle |
| Space | Left click | A | Launch balls, fire lasers |
| Enter | Left click, except to pause | Start | Start / pause (opens the pause menu) / next level |
| Arrows, then Enter | Point and click | Stick or D-pad, then A | Choose in a menu |
| H or F1 | | Y | Help |
| Esc | | Back | Pause menu: resume, restart the level, high scores, watch the last game, settings, quit |
| M | | | Mute / unmute everything |
| F11 | | | Fullscreen |

Use whichever you like at any time: the paddle follows the one used last. The further the stick is tilted, the faster the
paddle goes. Any gamepad GLFW recognises works (button names are those of an Xbox controller); A also carries on from a
pause or a finished level, and B closes the help and goes back in the menus.

The game also pauses when its window loses focus.

Every game is recorded in `replay.txt` next to the save file: the starting state, the random seed and what was
pressed at each game step. The game runs in fixed steps, so this replays it exactly (on the same build of the game).
**Watch last game** in the pause menu plays it back, and after 20 seconds on the title screen the demo plays your last
game if it lasted at least 30 seconds, or else the one in `assets/replays/demo.txt`. Any key, click or button stops a
replay and brings your own game back as it was.

The pause menu has **Settings**: music and sound-effect volumes (0 to 10; Left / Right, a click on the bar, or
Enter to step up) and fullscreen. They are kept in `settings.txt` next to the save file. **Restart level** starts the
level again with the score you had when it began.

The game is saved when you quit or pause. The next time it opens, choose **Continue** to pick it up where you left off or
**New game** to start again from level 1. The best score is kept either way.

Debug keys, only in a debug build (`-DCMAKE_BUILD_TYPE=Debug`, or `--config Debug` with Visual Studio): Q clears the level, W/E shrinks/grows the paddle, R drops a random power-up, 1-9 drop each power-up
in turn.

## Rules

- Ten levels: rectangle, wall, triangle, rhombus, hexagon, hourglass, arrow, cross, bars, fortress. The ball gets
  faster each level. After the tenth comes endless mode: round after round of random layouts (rows of up to 13
  bricks, centred and mirrored), each faster than the last (up to 1400 px/s) and with more tough bricks; the newer
  brick types turn up as the rounds go on. The game ends when the lives run out; endless rounds show as E1, E2 ... in
  the high score table. Every level has the same bricks each time it is played. The levels are files in
  `assets/levels/`; see [its README](assets/levels/README.md) to change them or add your own.
- Sandstone takes one hit, limestone two and granite three, showing cracks along the way. Jade always drops a
  power-up and gold is worth 50 extra points. Obsidian never breaks and is not needed to finish a level.
- Explosive bricks (red-hot, in a bronze frame) break every brick around them, obsidian excepted, and set off any
  explosive brick in reach.
- Key bricks (turquoise, with a keyhole): breaking the last one opens the level's obsidian, which then breaks in one hit
  (it is still not needed to finish the level).
- Healing bricks (rose) take three hits, but mend a crack every 3 seconds they are left alone.
- Moving bricks (blue, with arrows) slide sideways and turn back at the walls and at other bricks. They take two hits.
- 10 points per broken brick, 5 per crack, 10 per caught power-up.
- Combos: bricks broken within 0.6 s of each other multiply the points for broken bricks (gold bonus included): ×2 from
  the 4th brick, ×3 from the 8th, and so on.
- High scores: a game that ends in the top ten asks for your initials (type them, or Up / Down and Left / Right, or
  the D-pad and A), then shows the table with the level reached and the date. The pause menu shows it too. The best
  score is shown under the score. The table is kept in `scores.txt` next to the save file
  (`~/.local/share/brake-the-bricks/` by default, `%APPDATA%\brake-the-bricks\` on Windows); the best score from an
  older version's `best.txt` becomes its first entry.
- Where the ball hits the paddle sets its angle: the ends send it off at up to 60 degrees.

| Power-up | Effect |
| --- | --- |
| Extra life | +1 life |
| Multiball | Every ball splits into 3. Another one can't drop while several balls are in play or a Multiball is already falling |
| Expand / Shrink | Paddle one size wider / narrower (176, 256, 352 px) until a life is lost |
| Laser | 12 s: Space shoots a laser from the middle of the paddle |
| Fireball | 12 s: balls smash through breakable bricks without bouncing |
| Slow | 10 s: balls at 65% speed |
| Sticky | 15 s: the paddle catches balls. Move to line up the shot and press Space. Where the ball landed on the paddle sets its angle, and launching while moving tilts it. A held ball stays until launched |
| Bonus | +500 points |

Running effects are shown top right with a bar for the time left.

## Layout

- `src/main.cpp`: opens the window and runs the main loop
- `src/game/`: the rules and the data they work on, plus what is kept between runs
  - `Game.*`: what keys, clicks and buttons do, the screens around the play, saving, replays and the sounds
  - `GameRules.cpp`: the rules of play (part of `Game`): each step, collisions, bricks, power-ups, scoring, lives
  - `GameState.h`: the data the rules work on, which is what gets saved
  - `PaddleInput.h`: how the player moves the paddle, shared by the game and its replays
  - `Menus.*`: the start, pause and settings menus
  - `ScoreBoard.*`: entering initials and showing the high score table
  - `Level.*`: reads the levels from `assets/levels/*.json` and lays out their bricks
  - `SaveFile.*`: reads and writes the saved game
  - `Replay.*`: recorded games, their recorder and player, for Watch last game and the demo
  - `HighScores.*`, `Settings.*`: `scores.txt` and `settings.txt`
- `src/objects/`: the game objects: `Ball`, `Brick`, `Player` (the paddle) and `PowerUp`
- `src/input/Controls.*`: reads the arrow keys, mouse and gamepads
- `src/view/`: draws the game
  - `View.*`: the field: room, bricks, paddle, balls
  - `Hud.*`: the score panels, messages, menus and help
  - `Visuals.*`: particles, one-off animations, floating labels, screen shake
- `src/graphics/`: drawing in general
  - `Renderer.*`: OpenGL drawing, PNG textures, pixel font, TrueType fonts
  - `Animation.*`: horizontal sprite strips, with the frame data from `assets/atlas.json` passed in by `Art`
  - `Art.*`: loads the images, animations and font
- `src/audio/Audio.*`: loads the `.ogg` sounds and mixes them on the audio thread (silent if there is no sound device)
- `src/core/`: small pieces used everywhere: field size and walls (`GameConstants.h`), `Rect.h` and `Random.*` (a seedable
  generator for the rules, kept apart from the one for particles and sound so replays stay exact)

- `assets/`: the Ancient Temple art pack
- `assets/levels/`: the levels, one JSON file each
- `assets/replays/demo.txt`: the demo shown on the title screen until you have played a game of your own
- `assets/sounds/`: the sound effects and the looping temple ambience (Ogg Vorbis)
- `third_party/miniaudio/`: `miniaudio.h` for audio output
- `assets/fonts/`: Liberation Sans (Arial-compatible), used for all the game's text, and DejaVu Sans (see the `LICENSE-*.txt` files)
- `third_party/nlohmann/`: `json.hpp` (nlohmann/json 3.12.0) for reading the level files
- `third_party/stb/`: `stb_image.h` for PNG loading, `stb_truetype.h` for fonts, `stb_vorbis.c` for Ogg decoding

Headers are included by their path under `src/`, for example `#include "game/Game.h"`.

## Licence

Copyright (C) 2026 peetrovt. Licensed under the GNU GPL v3 or later, see [LICENSE](LICENSE).

`third_party/stb/` (MIT), `third_party/nlohmann/` (MIT), `third_party/miniaudio/` (public domain / MIT-0) and `assets/fonts/` (SIL OFL 1.1 / DejaVu) keep their own licences.
