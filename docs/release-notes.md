## Android playtest

Download **Asterix-Obelix-Android.apk** for Android 8 or later on ARM64 or x86-64. Open the app in landscape, tap **Browse files** and select your own PC ISO, ZIP or OBELIX.EPF. Tap **Launch game**. Touch controls and physical gamepads are supported.

GitHub Actions builds and signs this preview with a temporary development key. A later build signed with a different key will require uninstalling this one, which removes imported files and local saves. Keep your original game files. The Android launcher and picker opened in an emulator, but file import and gameplay still need phone testing.

## What to try

- **Local co-op** — Select a game, then tap **1P / Solo** to change modes. Use two gamepads or give the second player a gamepad while the first uses touch or keyboard.
- **Direct co-op** — Use matching files on a trusted private network. Choose **Host** on one device and **Join** on the other. Enter the host's local IPv4 address on both. UDP 29296, no authentication or encryption. Network play is experimental.
- **Cartridge only** — Try the European Asterix & Obelix SFC, SMC or single-ROM ZIP without PC files. This mode uses a custom HUD and menu. Audio is missing, some animations and collisions are approximate, and a complete run is unverified.
- **PC campaign** — The tested setup uses Medium, DOS behavior and the original playfield. Both heroes reached the credits on the tested PC routes.

For Windows, extract the ZIP and open **asterix.exe**. For Linux, make the AppImage executable and launch it. Versioned downloads match their shorter counterparts. No retail game files are included.
