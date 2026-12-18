"""Bundle an x64 build linked with the SDL3 DLL and static zlib."""
from pathlib import Path
import argparse
import zipfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("executable", type=Path)
parser.add_argument("sdl", type=Path, help="SDL3 development archive directory with LICENSE.txt")
parser.add_argument("zlib", type=Path, help="zlib source directory with LICENSE")
parser.add_argument("output", type=Path)
args = parser.parse_args()
files = {
    "asterix.exe": args.executable,
    "SDL3.dll": args.sdl / "x86_64-w64-mingw32" / "bin" / "SDL3.dll",
    "SDL-LICENSE.txt": args.sdl / "LICENSE.txt",
    "zlib-LICENSE.txt": args.zlib / "LICENSE",
    "Opal-LICENSE.txt": Path(__file__).resolve().parents[1] / "third_party" / "opal" / "LICENSE.txt",
    "OFL.txt": Path(__file__).resolve().parents[1] / "ui" / "OFL.txt",
}
version = (Path(__file__).resolve().parents[1] / "VERSION").read_text().strip()
guide = f"""Asterix & Obelix Remastered v{version} | Windows x64

Extract this folder first. Keep SDL3.dll beside asterix.exe.
Open asterix.exe and drop your game file in the launcher. You can also
drop the file onto asterix.exe or pass the path on the command line.

Use a PC ISO, OBELIX.EPF, or PC ZIP containing the game archive.
Open your European Asterix & Obelix SNES ROM or ZIP directly to try
cartridge-only play. This experimental mode has no audio and incomplete
gameplay parity. Use --pc-data PC.iso for paired mode. No game data is included.

Click 1P / Solo to switch to local co-op, Host or Join. Local P2 can use
a gamepad or IJKL with U for Run, O for Jump and P for Punch. Two gamepads
also work. Player one leads. Special events share one contestant.
For direct co-op, use matching game data on a trusted private network only.
Both players enter the host's local IPv4 address. Start Host before Join.
UDP 29296, no authentication or encryption. Esc leaves network play.

Arrows or WASD move. Shift runs, Space jumps and X punches.
Hold Punch while standing still and release for a charged hit.
On an Xbox layout use X to run, A to jump and B to punch.

Press Esc or Start to pause and save or load a slot. To resume later,
select the same data in the launcher and choose Continue.
F1 opens settings and controls. Choose Behavior to override Auto,
which uses DOS movement on keyboard and SNES movement on gamepad.
Use DOS and the original playfield for the tested campaign routes.
F3 opens level select and cheats. N and P skip between levels.
Hold Backspace or the left shoulder button to rewind in the current room.
F4 cycles graphics filters. Try Sprites 3x to smooth character edges.
F11 toggles fullscreen. Use the pause menu to return to the launcher.
"""
for file in files.values():
    if not file.is_file():
        parser.error(f"Missing file {file}")
args.output.parent.mkdir(exist_ok=True, parents=True)
with zipfile.ZipFile(args.output, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as bundle:
    for name, file in files.items():
        bundle.write(file, name)
    bundle.writestr("README.txt", guide.replace("\n", "\r\n"))
with zipfile.ZipFile(args.output) as bundle:
    bad = bundle.testzip()
    if bad:
        raise SystemExit(f"Corrupt member {bad}")
    print(args.output, bundle.namelist())
