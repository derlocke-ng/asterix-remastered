# Asterix & Obelix Remastered

[![Build, test and release](https://github.com/derlocke-ng/asterix-remastered/actions/workflows/release.yml/badge.svg)](https://github.com/derlocke-ng/asterix-remastered/actions/workflows/release.yml)
[![Latest release](https://img.shields.io/github/v/release/derlocke-ng/asterix-remastered)](https://github.com/derlocke-ng/asterix-remastered/releases/latest)

Play as Asterix or Obelix on Linux, Windows and Android.
This unofficial native port brings local and online co-op, save slots, rewind,
gamepad controls, graphics filters and a resizable window to the PC and European SNES editions.

[Website and setup guide](https://derlocke-ng.github.io/asterix-remastered/#play) · [Making of](https://derlocke-ng.github.io/asterix-remastered/#story)

**You need your own game files.** No original game data or emulator is included.

## Android

[Download the Android APK](https://github.com/derlocke-ng/asterix-remastered/releases/latest/download/Asterix-Obelix-Android.apk)
for Android 8 or later on ARM64 or x86-64. Open **Browse files** and select your game.
Move with the left pad and use the right buttons to run, jump and punch.
Tap the pause icon for the menu. Physical gamepads work too.

**Updating from v0.2.0 or later?** Install the new official APK over your existing
app to keep your saves, settings and imports. Choose **Update** when Android asks.

**Coming from a dev preview?** Those APKs used temporary certificates. Uninstall
the preview once before installing v0.2.0. This clears local saves and imported
copies. Keep your original game files.

## Screenshots

| Asterix on the Nile | Obelix crossing the Channel |
| :---: | :---: |
| ![Asterix jumps beside a boat on the Nile](docs/screenshots/asterix-nile.png) | ![Obelix rides a wave in a storm](docs/screenshots/obelix-crossing.png) |
| **Mountain slide** | **Olympic hurdles** |
| ![Obelix slides down a snowy slope](docs/screenshots/obelix-mountain.png) | ![Asterix clears the first hurdle ahead of the other runners](docs/screenshots/asterix-hurdles.png) |

Captured on PC in v0.1.0 at **2×** with the **Sharp** filter and experimental 16:9 playfield.
[Compare the four graphics filters](#graphics-filters).

## Download and play

| Platform | Download | Start |
| --- | --- | --- |
| Windows x64 | [Windows ZIP](https://github.com/derlocke-ng/asterix-remastered/releases/latest/download/Asterix-Obelix-Windows-x64.zip) | Extract the whole ZIP. Run `asterix.exe` with `SDL3.dll` beside it. |
| Linux x86-64 | [AppImage](https://github.com/derlocke-ng/asterix-remastered/releases/latest/download/Asterix-Obelix-x86_64.AppImage) | Make the file executable in Properties or run `chmod +x Asterix-Obelix-x86_64.AppImage`, then open it. |

**Linux updates with Gear Lever** — Add the v0.2.4 or newer AppImage to Gear Lever once.
Both Linux download names include the same GitHub update source. Gear Lever can then
check for new stable releases. If you have an older build, replace it manually this
time. Only the AppImage is needed. The matching `.zsync` file is for update tools.

1. Browse for or drop a **PC ISO**, ZIP containing `OBELIX.EPF`, or the installed `OBELIX.EPF` onto the launcher. You can also browse with **Ctrl+O**, pass the path on the command line or drop the file onto the Windows executable.
2. Select **Launch game**. In solo play, use the arrows or D-pad to choose a flag. Press Enter or A to confirm or skip a scene. Select **1 Player Start** on PC or **Start Game** on the standalone cartridge. Use Left or Right to pick your hero and Enter or A to confirm.
3. Press **Esc** or **Start** during play to pause. Choose a slot, save, then use **Continue last save** in the launcher to pick up later.

**PC opening and music** — Solo play uses the original logo screens, six language flags,
scrolling map and forest chase. The PC soundtrack uses the DOS HMI scores and AdLib
banks with MIDI fallback. The opening and nine-voice FM music were
[compared with DOSBox](docs/dosbox-comparison.md). Some menu prompts and animation timings are reconstructed.
The Village is Act 0 and The Crossing is Act 1. Bonus rooms and stadium events
show the act they belong to. Resuming a save skips the opening.

**European SNES cartridge** — Open a European *Asterix & Obelix* cartridge
(.sfc, .smc or ZIP) by itself. The separate game called *Asterix* is incompatible.
For a new solo game, select a flag with Up or Down and confirm with Enter or A.
Confirm again to skip a scene. Choose **Language** at the title to replay the opening
in French, English, German or Spanish. **Password** accepts the four-face
codes shown between regions. Use Left and Right to select a face, Up and Down
to change it, then confirm. Use the Debug tab for unrestricted level selection.

The port reads the portraits, health bars, numbers, story text, music and samples
from the cartridge. Obelix walks in from the left during scoring, Asterix from
the right. The forest chase, menus, later story screens and sound mix are
reconstructions. To compare with the PC presentation, add `--pc-data` and your PC file.

## Two players

After selecting a game, choose **Find game** for public co-op or cycle
**1P / Solo** for local play, private invites and LAN games.

- **Public lobbies** — Choose **Open lobby** to host as Obelix or click a
  waiting game to join as Asterix. Anyone with the same app version can
  see and join your lobby, including players on the other edition.
- **Local co-op** — Use two gamepads or combine touch or keyboard with one gamepad.
  With one pad, it controls player two. For a shared keyboard, player two moves
  with I J K L, runs with U, jumps with O and punches with P.
- **Online host and Online join** — Click **Invite** and share the copied code
  privately. Your friend selects **Online join** and pastes it. Both players
  launch with the same app version. The default relay is
  `asterix.kiwi-network.eu`. To [host your own with Docker or Podman](docs/online.md#run-a-relay),
  enter its hostname or IPv4 address before creating the invite.
- **LAN host and LAN join** — On a trusted private network, enter the host's
  local IPv4 address on both devices. Direct UDP 29296 has no authentication
  or encryption. Keep that port private.

PC and European SNES players can play together in public, private and LAN
games. Mixed sessions use shared SNES rules for movement, enemies and
collisions. Each player uses their own graphics, HUD and sound. Game files
stay on each device. See [online play](docs/online.md) for details.

In network games the host plays Obelix and the guest plays Asterix. Esc leaves
the session. The camera and exits follow player one. Crossing, the stadium,
Olympic events and the bull run share one contestant or vehicle. Network games
skip story and tally screens and disable saving, rewind and cheats. Testing
used two instances on one computer. A two-player playthrough remains unverified.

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
The choice also affects incoming damage from Romans and several other enemies.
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
- PC, paired and ROM-only runs each have three local save slots. Use the same game files and a
  compatible build to resume. Switching data sources keeps the other slots intact.
  A saved run restores the behavior setting it used. Save before switching stages.
- F3 starts any of 44 stages, including 16 bonus rooms. Try Half speed or Auto sprint.
  No damage still allows pits and crushing. Cheats last for the current session.
- The best-tested setup is **Medium, DOS behavior, Original playfield**. Automated runs
  reach the credits with both heroes on PC, standalone cartridge and paired data. The 16:9 playfield is experimental and can affect
  spawns. SNES behavior approximates selected movement and event mechanics.

For source builds, command-line options, testing and releases, see the
[development guide](docs/development.md).

> [!NOTE]
> Made with the help of AI (OpenCode, Anthropic's Claude and OpenAI Codex) and tested before each release.
> Mistakes can still happen. Please [report issues](https://github.com/derlocke-ng/asterix-remastered/issues)
> with the version, platform, game edition, settings and steps to reproduce. Keep original game files private.
