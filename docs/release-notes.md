## Sound for the standalone cartridge

Open your European *Asterix & Obelix* cartridge file or its ZIP directly. Listen for the title music, then try a jump with each hero. **Music** and **Sound effects** have separate volume controls. The native player reads the sequences and samples from your own cartridge. It approximates the console’s echo, envelopes and some sound cues.

Local audio tests covered five screens, all 44 stage selections and 19 effect triggers. The Village music and selected cues were compared with Snes9x running separately. PC and paired games still use the PC soundtrack.

## Android playtest

Download **Asterix-Obelix-Android.apk** for Android 8 or later on ARM64 or x86-64. Open the app in landscape, tap **Browse files** and choose your cartridge, PC ISO, ZIP or OBELIX.EPF. Tap **Launch game**. Touch controls and physical gamepads are supported.

**Installed dev.1?** GitHub Actions signs each preview with a new development key. You need to uninstall dev.1 first, which removes imported files and local saves. Keep your original game files. The Android launcher and picker opened in an emulator, but file import and gameplay still need phone testing.

## What to try

- **Local co-op** — Select a game, then tap **1P / Solo** to change modes. Use two gamepads or give the second player a gamepad while the first uses touch or keyboard.
- **Direct co-op** — Use matching files on a trusted private network. Choose **Host** on one device and **Join** on the other. Enter the host's local IPv4 address on both. UDP 29296, no authentication or encryption. Network play is experimental.
- **Cartridge only** — Try the European Asterix & Obelix SFC, SMC or single-ROM ZIP without PC files. This mode uses a custom HUD and menu. Some animations and collisions are approximate. A complete run is unverified.
- **PC campaign** — The tested setup uses Medium, DOS behavior and the original playfield. Both heroes reached the credits on the tested PC routes.

For Windows, extract the ZIP and open **asterix.exe**. For Linux, make the AppImage executable and launch it. Versioned downloads match their shorter counterparts. No retail game files are included.

## PC gameplay

| Asterix on the Nile | Obelix crossing the Channel |
| :---: | :---: |
| ![Asterix jumps beside a boat](https://raw.githubusercontent.com/derlocke-ng/asterix-remastered/v0.2.0-dev.2/docs/screenshots/asterix-nile.png) | ![Obelix rides a wave](https://raw.githubusercontent.com/derlocke-ng/asterix-remastered/v0.2.0-dev.2/docs/screenshots/obelix-crossing.png) |

PC captures from v0.1.0 with Sharp at 2×. [Compare all four filters on the same frame](https://github.com/derlocke-ng/asterix-remastered/tree/v0.2.0-dev.2#graphics-filters).
