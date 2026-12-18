## Android, standalone SNES play and co-op

This release brings Android, two-player modes and standalone European cartridge support to the regular Windows and Linux releases. Use your own PC or SNES game files.

**Android updates** — v0.2.0 is the first APK signed with the permanent release certificate. Install future official APKs over this one to keep saves, settings and imports.

**Coming from a dev preview?** Uninstall the preview once before installing this release. Android removes its local saves and imported copies, so keep your original game files.

Download **Asterix-Obelix-Android.apk** for Android 8 or later on ARM64 or x86-64. Open **Browse files**, choose your cartridge, PC ISO, ZIP or OBELIX.EPF and tap **Launch game**. Touch controls and physical gamepads are supported.

## DOS music, opening timing and Linux icon

- Both opening themes, the title and the Village were compared with the DOS game in DOSBox. The score now plays on nine mono FM voices with corrected pitch, vibrato, tremolo, volume and loop timing. Windows MIDI remains available as a fallback.
- The logos fade in and out, the map text scrolls at the DOS speed and the forest chase leads into the animated title. The original pauses between songs are back. Press **Enter** or **A** to skip a scene.
- The AppImage and game window now use the winged helmet from Android. If your application menu still shows the old disc, refresh the entry in your AppImage manager.

## PC opening, music and act numbers

Start a **solo PC game** to see the copyright screen, Infogrames logo, six language flags, scrolling map and animated chase. Move with the arrows or D-pad. Press **Enter** or **A** to confirm or skip a scene. A save resumes in the selected language.

- The music player reads DOS HMI scores from the EPF and uses the AdLib instrument banks with an OPL3 synthesizer. It falls back to Windows MIDI scores when needed.
- All 44 playable PC starts show the act number. The Village is Act 0, The Crossing is Act 1 and bonus rooms show their parent act. Short captions let you move immediately where the original had no card.
- Both heroes reached the credits on the automated Medium routes with DOS controls. The chase timing and FM instrument response are approximations.

## Cartridge play

Choose a European *Asterix & Obelix* cartridge or single-ROM ZIP and start a solo game. Choose a flag with Up or Down. Confirm with Enter or A to select a language or skip a scene. **Language** at the title lets you revisit the opening.

- The cartridge supplies the original HUD graphics, opening map, scrolling text, chapter messages and score tiles. Obelix enters the tally from the left and Asterix from the right.
- The hero animations, crate punches, forest and mountain collisions, Crossing, catapults and stadium results have been corrected. The SNES countdown now follows the PAL clock.
- The launcher uses the website’s lettering. Android gets an adaptive winged-helmet icon.
- Both heroes reached the credits in automated solo runs using the cartridge alone, PC files alone and paired files. These runs used Medium, DOS behavior and the original 320×200 playfield.

SNES behavior was tested at all 44 stage starts. Separate Snes9x comparisons covered the Village HUD, movement, crate hits, timer, opening and tally. A full SNES-behavior run remains unverified. The chase, menus, some animations and sound effects still differ from the console.

## What to try

- **Local co-op** — Select a game, then tap **1P / Solo** to change modes. Use two gamepads or give the second player a gamepad while the first uses touch or keyboard.
- **Direct co-op** — Use matching files on a trusted private network. Choose **Host** on one device and **Join** on the other. Enter the host's local IPv4 address on both. UDP 29296, no authentication or encryption. Network play is experimental.
- **Cartridge only** — Try the European Asterix & Obelix SFC, SMC or single-ROM ZIP without PC files. Try the four languages and watch the time bonus, coins and stars tally at the end of the Village.
- **PC campaign** — The tested setup uses Medium, DOS behavior and the original playfield. Both heroes reached the credits on the tested PC routes.

For Windows, extract the ZIP and open **asterix.exe**. For Linux, make the AppImage executable and launch it. Versioned downloads match their shorter counterparts. No retail game files are included.

## PC gameplay

| Asterix on the Nile | Obelix crossing the Channel |
| :---: | :---: |
| ![Asterix jumps beside a boat](https://raw.githubusercontent.com/derlocke-ng/asterix-remastered/v0.2.0/docs/screenshots/asterix-nile.png) | ![Obelix rides a wave](https://raw.githubusercontent.com/derlocke-ng/asterix-remastered/v0.2.0/docs/screenshots/obelix-crossing.png) |

PC captures from v0.1.0 with Sharp at 2×. [Compare all four filters on the same frame](https://github.com/derlocke-ng/asterix-remastered/tree/v0.2.0#graphics-filters).
