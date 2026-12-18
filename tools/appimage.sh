#!/bin/sh
# Build a Linux x86-64 AppImage from a static-SDL build and an external
# type2 runtime. Stage a fixed list of files. No user data or test tools.
set -eu
if [ "$#" -ne 3 ]; then
    echo "usage: $0 BUILD_DIR RUNTIME_X86_64 OUTPUT.AppImage" >&2
    exit 2
fi
ui=$(dirname "$0")/../ui
version=$(cat "$ui/../VERSION")
repo=${GITHUB_REPOSITORY:-derlocke-ng/asterix-remastered}
update="gh-releases-zsync|${repo%/*}|${repo#*/}|latest|Asterix-Obelix-*-x86_64.AppImage.zsync"
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
app=$stage/AppDir
mkdir "$app"
install -m755 "$1/asterix" "$app/asterix"
strip --strip-unneeded "$app/asterix"
install -m644 "$1/SDL-LICENSE.txt" "$app/SDL-LICENSE.txt"
id=io.github.derlockeng.asterix
install -m644 "$ui/asterix.png" "$app/$id.png"
install -Dm644 "$ui/asterix.png" "$app/usr/share/icons/hicolor/256x256/apps/$id.png"
install -m644 "$ui/../third_party/opal/LICENSE.txt" "$app/Opal-LICENSE.txt"
install -m644 "$ui/OFL.txt" "$app/OFL.txt"
ln -s asterix "$app/AppRun"
ln -s "$id.png" "$app/.DirIcon"
cat > "$app/$id.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=Asterix & Obelix Remastered
Icon=$id
StartupWMClass=$id
Exec=asterix %f
Categories=Game;ActionGame;
Terminal=false
X-AppImage-Version=$version
DESKTOP
install -Dm644 "$app/$id.desktop" "$app/usr/share/applications/$id.desktop"
mksquashfs "$app" "$stage/app.squashfs" -noappend -root-owned -comp zstd -no-progress -quiet
# Patch the reserved bytes in place. Rewriting the ELF with objcopy can
# discard the AppImage magic or change the SquashFS offset.
cp "$2" "$stage/runtime"
chmod u+w "$stage/runtime"
python3 - "$stage/runtime" "$update" <<'PYTHON'
import subprocess
import sys

runtime, update = sys.argv[1:]
headers = subprocess.check_output(["readelf", "-SW", runtime], text=True)
offset, size = next(line.split(".upd_info", 1)[1].split()[2:4]
                    for line in headers.splitlines() if ".upd_info " in line)
data = update.encode("ascii") + b"\0"
if len(data) > int(size, 16):
    sys.exit("AppImage update information exceeds the reserved section")
with open(runtime, "r+b") as output:
    output.seek(int(offset, 16))
    output.write(data.ljust(int(size, 16), b"\0"))
PYTHON
cat "$stage/runtime" "$stage/app.squashfs" > "$stage/game.AppImage"
install -m755 "$stage/game.AppImage" "$3"
installed=$(realpath "$3")
test "$("$installed" --appimage-updateinformation)" = "$update"
