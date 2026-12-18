# Development

The port implements the game in C11 with SDL3. It reconstructs logic from the PC
executables, including player state machines, entity handlers and level transitions.
The loader reads tables from the player's copy of the game. It never executes that code.
Address comments in the simulation refer to the Windows executable.

## Build

Use a C11 compiler, CMake 3.21 or newer, Ninja, zlib development files and SDL's
platform dependencies. The [build workflow](../.github/workflows/release.yml) lists
the Ubuntu packages. CMake downloads a checksum-pinned SDL 3.4.18 and builds it
statically. Add `-DASTERIX_SYSTEM_SDL=ON` to use an installed SDL3 package.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
./build/asterix
```

The default checks exercise scaling, the SDL launcher, resizing, filter cycling,
remapped pause, a virtual controller and input handling without game files.

## Android builds

On Linux x86-64, use JDK 21, CMake, Ninja, Git, Python 3 and the Android SDK.
Set ANDROID_HOME to the SDK root. Install platform 36, Build Tools 36.0.0 and
NDK 28.2.13676358. Run `android/build.sh dist/asterix-local.apk`. The script
compiles SDL 3.4.18 and the engine for ARM64 and x86-64 and builds the matching
Java activity. It signs the APK with a development key and checks the signature
and 16 KiB alignment. Local builds reuse ~/.android/asterix-debug.jks. Keep
signing keys outside the repository. Local debug builds use a different certificate
from GitHub releases. Use a separate device or emulator for development.
Set `AO_UNSIGNED=1` for the aligned, unsigned APK used by CI.

## Local game tests

Keep game files outside the checkout. Supply a PC file to enable the campaign,
practice, audio, save and launcher integration checks. The optional ROM enables independent cartridge checks and, when PC data is
available, paired cartridge campaign and save checks. Add
`-DASTERIX_LOOPBACK_TESTS=ON` to test direct co-op, private invites and public
matching with Python 3 on loopback UDP ports 29296 and 29297. Public tests
drop the first pairing response and compare both players' state for 600 frames.
With both media paths, the crossplay tests compare PC and paired installations
against standalone SNES. They compare collision maps, spawns, linked actors,
timers and up to 900 frames per stage with each lead character. The optional
UDP tests also pair a PC host with a SNES guest and reverse roles for a
private invite. See [online play](online.md) for hosting.
The client uses the unmodified monocypher.c and monocypher.h from
[Monocypher 4.0.3](https://monocypher.org/download/), under CC0-1.0.
The Python relay uses the standard library.

```sh
cmake -S . -B build -DASTERIX_TEST_DATA="/path/to/PC.iso" \
  -DASTERIX_TEST_ROM="/path/to/Asterix & Obelix.sfc"
cmake --build build
ctest --test-dir build --output-on-failure
```

Campaign inputs in `tests/routes.h` drive both heroes from the title through the credits
on Medium with DOS movement at 320×200. The tests also exercise passwords, bonus rooms,
power-ups and missed hurdles. The saves test reloads each selectable stage and compares
the state after replaying seven frames. These tests cover specific routes and settings.

## Running from a terminal

```sh
./build/asterix --version
./build/asterix --launcher "/path/to/PC.zip"
./build/asterix --pc-data "/path/to/PC.iso" "/path/to/Obelix.sfc"
./build/asterix --list
./build/asterix --level GAMES --character asterix "/path/to/PC.iso"
./build/asterix --behavior dos --filter sprites "/path/to/PC.iso"
./build/asterix --menu --frames 125 --shot opening.bmp "/path/to/PC.iso"
```

The PC loader supports flat ISO-9660 data images with 2048-byte sectors, the
reissue's InstallShield data1.cab, installed game directories and stored or
deflated ZIP entries. Extract nested ISOs first. The tested European OBELIX
cartridge has a 1.5 MiB payload with CRC32 `83af6152`. A 512-byte copier header
is optional. To enable paired mode, supply the PC companion with `--pc-data` or `AO_PC_DATA`.

The `rom_only_campaign` test starts at the legal screen, chooses a flag and drives
both heroes through the credits on Medium with DOS movement at 320×200. It also
checks all 16 bonus rooms, the ten-star route, potion, hurdles, bank and prison.
The separate `rom_only` test starts all 44 stages with both heroes using SNES
behavior. Full campaign coverage with that movement profile is still pending.

### Comparing the PAL cartridge with Snes9x

The optional Linux reference tool runs separately from the port. Supply a built
Snes9x libretro directory containing `libretro.h` and `snes9x_libretro.so`, plus
a native build directory containing `libaocore.a`. Run in a private scratch folder
because this writes PPM captures. The dash selects cartridge-only data.

```sh
/path/to/tests/snes/run.sh /path/to/build /path/to/snes9x/libretro "/path/to/game.sfc" -
```

The check compares the opening HUD pixels, jump heights, braking distance,
crate hits at 46 approach positions and five countdown intervals for each hero.
The PAL timer drops one displayed unit per 200 frames, about four seconds.
DOS movement retains the PC clock. DOS differences are diagnostic.
The extra captures show the potion and scoring sequence for visual inspection.

To sample every stage with both heroes, run the same command with
`SNES_SWEEP=1` in the environment. The reference tool restores the character
selection screen, sets the European starting stage in Snes9x WRAM at `0x1183`
and confirms the selection. It checks the active stage at `0x1097` after 300
frames. The stadium opens on the sprint. The underground room can return to
the garden during the sample.

The sweep runs 1,251 PAL frames per selection and saves four PPM files per
hero and stage for manual comparison. All 352 files together use about 58 MiB.
Keep them outside the repository. This tests stage entry. It does not play
each stage to the exit or automatically compare images or audio.

`src/romintro.c` decodes the European release’s tile maps, palettes and text.
The 60 Hz native screen clock drives the reconstructed forest chase and score
counters. `game_level_ended` remains responsible for awarding points and lives.
The launcher, practice menu, credits and some story layouts remain custom.

The sprite directory at `0x9511` uses 16-byte entries. The first pointer
locates the frame commands. A nonzero second pointer supplies a separate tile
pool, shared by several sets of Roman poses. The original updates the coin
tile in VRAM every eight PAL frames from five consecutive 32-byte tiles at
`0x1795c3`. The native renderer derives this phase from level time so that
rewind and newly spawned coins agree. The `rom_only` test checks all five
faces and renders soldiers facing both ways through the gameplay draw list.

`src/romsprites.c` maps each native object frame to a cartridge pose. Use
`AT` for layouts that need an offset from the native draw point. A missing
pose or a cropped opaque pixel fails the bank check. The tests inspect 763
frames from 93 banks, including deliberate blank frames, and exercise the
javelin handoff from the carried spear to the moving projectile.

The PAL effect numbers in `src/romaudio.c` come from the cartridge sound
driver. Sprint, hurdles and javelin select song 3 in the stadium bank.
Animal calls use a fixed interval within the original range to avoid
changing the gameplay random sequence. The native mixer approximates the
hardware envelopes and the timing of individual effects.

## PC opening and music

The opening reads the six story pointers at `0x4343c3` and the flag positions
from the game tables. The language follows a solo run into level titles, chapter
messages, passwords and saves. `src/pcintro.c` draws the forest sequence from
the screen clock. Its cues approximate the original handoffs between actors.
The extra captions in `src/hud.c` leave the stage clock and input logic untouched.

`src/music.c` reads HMI sequences from the EPF and falls back to Standard MIDI.
HMI stores deltas in little-endian seven-bit groups and supplies ticks per second.
For the DOS scores, the game processes two score ticks per timer interrupt.
The player uses nine mono FM voices. Standard MIDI uses its tempo map and
up to 18 stereo voices. The two paths use MELODIC.BNK and DRUM.BNK with
the [Opal core](../third_party/opal) under the [MIT license](../third_party/opal/LICENSE.txt).
The audio test checks truncation, buffer boundaries, voice output and the
loop times of the opening and Village. See the [DOSBox measurements](dosbox-comparison.md).

With `--menu --frames N`, each frame advances the opening by one 60 Hz tick.
The first logo fades in from black. The 256 px AppImage and desktop window
icon in `ui/asterix.png` uses the paths from the [Android helmet](../android/res/drawable/helmet.xml)
on the same sky blue background. The desktop file and SDL application ID
both use `io.github.derlockeng.asterix`.

## Cartridge audio

The `rom_audio` test runs without PC support files. It checks music on five screens
and all stage selections, renders two minutes of Village through different buffer
sizes, checks separate volume controls and exercises 20 sound events.
The PAL sound driver receives cue `0x3a` when moving between flags, `0x0e` on
language confirmation and `0x3b` on the title menu. The bark comes from
instrument 30. The test checks its duration separately from the chimes.

`src/romaudio.c` reads the European cartridge’s RNC2 transfer blocks at file
offsets `0x10cb10` and `0x70000`. It uses the instrument table, the common BRR
bank and the extra sample pointers at `0x18215`. Each 90-byte level record
selects a score. The eight music parts and two effect voices advance on
separate clocks, with linear interpolation and approximate envelopes and echo.
Neither the console nor its audio CPU is emulated. Some effect assignments and
sports cues still need comparison. Keep ROM files and audio dumps private.

## Code map

- `src/touch.c` handles multitouch. `peer.c` exchanges inputs and checks simulation state.
- `src/assets.c`, `disc.c` and `cartridge.c` load original data. `level.c` and `entity.c` decode it.
- `world.c` advances the simulation. See `player.c`, `entsim.c`, `game.c`, `olympics.c` and `rugby.c` for rules.
- `render.c`, `view.c`, `screens.c` and `scale.c` draw the playfield, menus and filters.
- `frontend.c`, `launcher.c` and `main.c` share one SDL window. `audio.c` and `music.c` play PC effects and synthesized music.
- `practice.c` and `save.c` handle rewind and local save states. The SDL preference directory
  for AsterixRemastered/Launcher holds settings and slots. Rewind keeps same-room snapshots
  in memory. Disk saves omit runtime pointers and reload the room before restoring state.
  Increment the save format when changing serialized field meanings or order. Treat these
  as local files with build and data compatibility constraints.
- `ui/text.bin` contains Bangers and DM Sans masks, embedded by CMake. See [OFL.txt](../ui/OFL.txt).
  To regenerate them, run `python3 tools/launcher_font.py /path/to/main/docs/site`
  with a Pillow build that supports WOFF2 and variable fonts.

## Releases

Increase [VERSION](../VERSION) to the next stable version, for example `0.2.1`.
Run the local game tests before pushing to main. Pull requests build and test
without signing. The workflow tests the AppImage on Linux and the packaged
executable on Windows. The Android job builds an unsigned APK with both ABIs.
After these checks, the release job signs the APK and publishes all three
downloads at the tested commit. A manual run on main can retry a failed build.
An existing latest tag skips publication. Older versions and prerelease suffixes fail.

### Android signing

The GitHub environment `android-release` allows only the `main` branch.
Two environment secrets are available to the signing step. `ANDROID_KEYSTORE_BASE64`
holds a Base64-encoded PKCS12 keystore with alias `asterix-release`.
`ANDROID_KEYSTORE_PASSWORD` unlocks the store and key. Keep an independent
secure backup of both. If secrets are lost, restore them from that backup.
Generating a replacement key would break updates to existing installations.

The signing script checks [the public certificate fingerprint](../android/release-cert.sha256),
package ID `io.github.derlockeng.asterix`, APK signature, version and alignment.
It fails if the key is missing or different. [The version code](../android/version-code.sh)
is `major × 10000000 + minor × 100000 + patch`. For example, versions 0.2.0
and 0.2.1 use 200000 and 200001. Minor must be below 100 and patch below 100000.

For a local package build on Linux, first build a static-SDL Release as above.
Install Python 3, curl, binutils, squashfs-tools, zsync and Zig 0.13.0. Then run
`tools/build-release.sh`. Set `ZIG` to the compiler path if necessary.
The script verifies downloaded dependencies, cross-compiles with Zig and the
official SDL MinGW package, and writes fixed-name and versioned downloads
with SHA-256 checksums in `dist/`. Both AppImage names share the same
embedded GitHub update source. Publish the single versioned AppImage.zsync
next to its matching AppImage so Gear Lever can select the file and compare
its SHA-1 digest. If an upstream file changes, verify the
new archive and test it before updating the checksum.
