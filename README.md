# Asterix & Obelix Remastered

[![Build, test and release](https://github.com/derlocke-ng/asterix-remastered/actions/workflows/release.yml/badge.svg)](https://github.com/derlocke-ng/asterix-remastered/actions/workflows/release.yml)
[![Latest release](https://img.shields.io/github/v/release/derlocke-ng/asterix-remastered)](https://github.com/derlocke-ng/asterix-remastered/releases/latest)

Play the original single-player adventure as Asterix or Obelix on Linux and Windows.
This unofficial native port brings save slots, rewind, gamepad controls, graphics filters
and a resizable window to the reverse-engineered PC game.

[Visit the website](https://derlocke-ng.github.io/asterix-remastered/) · [Setup guide](https://derlocke-ng.github.io/asterix-remastered/#play) · [Making of](https://derlocke-ng.github.io/asterix-remastered/#story)

**You need your own game files.** No original game data or emulator is included.

## Screenshots

| Asterix on the Nile | Obelix crossing the Channel |
| :---: | :---: |
| ![Asterix jumps beside a boat on the Nile](docs/screenshots/asterix-nile.png) | ![Obelix rides a wave in a storm](docs/screenshots/obelix-crossing.png) |
| **Mountain slide** | **Olympic hurdles** |
| ![Obelix slides down a snowy slope](docs/screenshots/obelix-mountain.png) | ![Asterix clears the first hurdle ahead of the other runners](docs/screenshots/asterix-hurdles.png) |

Captured on PC in v0.1.0 at **2×** with the **Sharp** filter and experimental 16:9 playfield.
[Compare the four graphics filters](#graphics-filters).

## Download and play

**Testing on a phone?** See the [Android and co-op preview](https://github.com/derlocke-ng/asterix-remastered/tree/v0.2.0-dev.5#android-and-co-op-preview) for the APK and touch controls. The preview also adds the [PC opening, DOS music and act numbers](https://derlocke-ng.github.io/asterix-remastered/#pc-opening) and standalone cartridge play with the original HUD and four languages.

### Stable v0.1.0

| Platform | Download | Start |
| --- | --- | --- |
| Windows x64 | [Windows ZIP](https://github.com/derlocke-ng/asterix-remastered/releases/latest/download/Asterix-Obelix-Windows-x64.zip) | Extract the whole ZIP. Run `asterix.exe` with `SDL3.dll` beside it. |
| Linux x86-64 | [AppImage](https://github.com/derlocke-ng/asterix-remastered/releases/latest/download/Asterix-Obelix-x86_64.AppImage) | Make the file executable in Properties or run `chmod +x Asterix-Obelix-x86_64.AppImage`, then open it. |

1. Drop a **PC ISO**, ZIP containing `OBELIX.EPF`, or the installed `OBELIX.EPF` onto the launcher. You can also browse with **Ctrl+O**, pass the path on the command line or drop the file onto the Windows executable.
2. Select **Launch game**, then **1 Player Start**. Use Left or Right to pick your hero and Enter or A to confirm.
3. Press **Esc** or **Start** during play to pause. Choose a slot, save, then use **Continue last save** in the launcher to pick up later.

**European SNES levels** work with the cartridge alone in the
[development preview](https://github.com/derlocke-ng/asterix-remastered/releases/tag/v0.2.0-dev.5).
Choose a flag and confirm with Enter or A. Both heroes reached the credits on
Medium with DOS behavior and the original playfield.

**Stable v0.1.0** requires both versions. Choose the PC file first, then the
European *Asterix & Obelix* cartridge (.sfc, .smc or ZIP). The port reads level data
from the cartridge and still uses PC sprites, menus, music, animation and gameplay tables.
The separate game called *Asterix* is incompatible.

## Controls

| Action | Keyboard | Gamepad (Xbox labels) |
| --- | --- | --- |
| Move, climb, crouch | Arrows or WASD | D-pad or left stick |
| Run | Shift | X |
| Jump | Space | A |
| Punch | X | B |
| Pause, save, load or leave | Esc | Start |
| Rewind within the room | Hold Backspace | Hold left shoulder |
| Settings and controls | F1 | Pause and switch tabs with the shoulders |
| Level select and cheats | F3 | Back |
| Previous or next stage | Page Up or Page Down | Choose a stage in Debug |
| Cycle filters | F4 | Settings |
| Fullscreen | F11 | Settings |

Hold Punch while standing still and release for a charged hit. In the stadium,
**Running** is the first of three events. Release the menu button, then press
Jump to start. Tap Run repeatedly to build speed. For hurdles, jump before each
barrier. For javelin, hold and release Punch in DOS mode or Jump in SNES mode.

**Controls** lets you rebind actions, including pause. Esc always opens the pause menu
during gameplay. **Behavior** is independent of the game files. Auto follows the
last active device, using DOS movement on keyboard and SNES movement on gamepad.
Select a fixed behavior to keep it while switching devices.

## Graphics filters

Press **F4** during play to cycle through the filters. Each image shows the same frame
at 2×. Open an image at full size to see the edges of the wings and the palm leaves.

| Sharp | Smooth |
| :---: | :---: |
| ![Sharp preserves square pixels](docs/screenshots/asterix-nile.png) | ![Smooth blends adjacent pixels](docs/screenshots/filter-smooth.png) |
| **Scale3x** | **Sprites 3x** |
| ![Scale3x rounds edges across the scene](docs/screenshots/filter-scale3x.png) | ![Sprites 3x processes the characters and leaves the scenery pixelated](docs/screenshots/filter-sprites.png) |

## Display, saves and practice

| Level select and cheats | Pause and save slots |
| :---: | :---: |
| ![Debug menu with stages and five practice options](docs/screenshots/level-select.png) | ![Obelix saved in the village in slot one](docs/screenshots/save-game.png) |

- Resize the same window from the launcher through gameplay, or pick a resolution in Settings.
- PC and paired SNES runs each have three local save slots. Use the same game files and a
  compatible build to resume. Save before selecting another stage.
- F3 starts any of 44 stages, including 16 bonus rooms. Try Half speed or Auto sprint.
  No damage still allows pits and crushing. Cheats last for the current session.
- The best-tested setup is **Medium, DOS behavior, Original playfield**. Automated runs
  reach the credits with both heroes. The 16:9 playfield is experimental and can affect
  spawns. SNES behavior approximates selected movement and event mechanics.
  This release supports one player.

For source builds, command-line options, testing and releases, see the
[development guide](docs/development.md).

> [!NOTE]
> Made with the help of AI (OpenCode, Anthropic's Claude and OpenAI Codex) and tested before each release.
> Mistakes can still happen. Please [report issues](https://github.com/derlocke-ng/asterix-remastered/issues)
> with the version, platform, game edition, settings and steps to reproduce. Keep original game files private.
