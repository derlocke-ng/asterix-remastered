#!/bin/sh
# Build a Linux x86-64 AppImage from a static-SDL build and an external
# type2 runtime. Stage a fixed list of files. No user data or test tools.
set -eu
if [ "$#" -ne 3 ]; then
    echo "usage: $0 BUILD_DIR RUNTIME_X86_64 OUTPUT.AppImage" >&2
    exit 2
fi
ui=$(dirname "$0")/../ui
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
DESKTOP
install -Dm644 "$app/$id.desktop" "$app/usr/share/applications/$id.desktop"
mksquashfs "$app" "$stage/app.squashfs" -noappend -root-owned -comp zstd -no-progress -quiet
cat "$2" "$stage/app.squashfs" > "$stage/game.AppImage"
install -m755 "$stage/game.AppImage" "$3"
