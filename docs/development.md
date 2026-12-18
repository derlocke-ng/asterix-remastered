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

## Android preview

On Linux x86-64, use JDK 21, CMake, Ninja, Git, Python 3 and the Android SDK.
Set ANDROID_HOME to the SDK root. Install platform 36, Build Tools 36.0.0 and
NDK 28.2.13676358. Run `android/build.sh dist/asterix-preview.apk`. The script
compiles SDL 3.4.18 and the engine for ARM64 and x86-64 and builds the matching
Java activity. It signs the APK with a development key and checks the signature
and 16 KiB alignment. Local builds reuse ~/.android/asterix-debug.jks. Keep
signing keys outside the repository. GitHub builds use a temporary key per run.

## Local game tests

Keep game files outside the checkout. Supply a PC file to enable the campaign,
practice, audio, save and launcher integration checks. The optional ROM enables independent cartridge checks and, when PC data is
available, paired cartridge campaign and save checks. Add
`-DASTERIX_LOOPBACK_TESTS=ON` to test direct co-op on UDP loopback port 29296.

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
./build/asterix --menu --frames 1 --shot title.bmp "/path/to/PC.iso"
```

The PC loader supports flat ISO-9660 data images with 2048-byte sectors, the
reissue's InstallShield data1.cab, installed game directories and stored or
deflated ZIP entries. Extract nested ISOs first. The tested European OBELIX
cartridge has a 1.5 MiB payload with CRC32 `83af6152`. A 512-byte copier header
is optional. To enable paired mode, supply the PC companion with `--pc-data` or `AO_PC_DATA`.

ROM-only play uses a custom menu, HUD and cartridge sprite decoder with the
shared PC-derived simulation. All 44 stages have startup checks with both heroes.
The PC route recording diverged on the Crossing when played with ROM data alone.

## Cartridge audio

The `rom_audio` test runs without PC support files. It checks music on five screens
and all stage selections, renders two minutes of Village through different buffer
sizes, checks separate volume controls and exercises 19 sound events.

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
- `ui/text.bin` contains the Montserrat font atlas embedded by CMake. See [OFL.txt](../ui/OFL.txt).

## Releases

Update [VERSION](../VERSION) with a new version such as `0.1.1` or `0.2.0-rc.1`.
Run the local game tests before pushing to main. The workflow builds on Ubuntu,
tests the Linux AppImage, and launches the Windows ZIP's executable on Windows.
Pull requests only build and test. On main, a version without a tag publishes
`v<VERSION>` at the tested commit. For a prerelease, push a branch named `preview/v<VERSION>` with a suffixed
version such as `preview/v0.2.0-dev.2`. The workflow requires a matching branch and
version. It builds and signs the APK on a separate runner, checks the packages
and publishes the tested commit as a prerelease. Existing tags
are skipped. A manual run on main can retry a failed build.

For a local package build on Linux, first build a static-SDL Release as above.
Install Python 3, curl, binutils, squashfs-tools and Zig 0.13.0. Then run
`tools/build-release.sh`. Set `ZIG` to the compiler path if necessary.
The script verifies downloaded dependencies, cross-compiles with Zig and the
official SDL MinGW package, and writes fixed-name and versioned downloads
with SHA-256 checksums in `dist/`. If an upstream file changes, verify the
new archive and test it before updating the checksum.
