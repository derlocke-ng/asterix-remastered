#!/usr/bin/env bash
# Package the tested CMake Release build and the same sources for Win64.
set -euo pipefail
cd "$(dirname "$0")/.."
build=${BUILD_DIR:-build}
deps="$build/deps"
dist=${DIST_DIR:-dist}
version=$(<VERSION)
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+(-[a-zA-Z0-9.-]+)?$ ]]
mkdir -p "$deps" "$dist"
"$build/asterix" --version | grep -F "v$version"
if ldd "$build/asterix" | grep -i libSDL; then
    echo "The AppImage needs a static SDL build." >&2
    exit 1
fi

fetch() {
    local file="$deps/$1" hash=$2 url=$3
    if [[ ! -f $file ]]; then
        curl --fail --location --retry 3 --silent --show-error "$url" -o "$file.part"
        mv "$file.part" "$file"
    fi
    printf '%s  %s\n' "$hash" "$file" | sha256sum --check
}

fetch runtime-x86_64 617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46 \
    https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-x86_64
fetch SDL3-mingw.tar.gz 049b9dd711e3fb3f8d84feb998dfec54a75e17cf539c4a80ff4d058d839771cf \
    https://github.com/libsdl-org/SDL/releases/download/release-3.4.18/SDL3-devel-3.4.18-mingw.tar.gz
fetch zlib.tar.gz 9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23 \
    https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz
tar -xzf "$deps/SDL3-mingw.tar.gz" -C "$deps"
tar -xzf "$deps/zlib.tar.gz" -C "$deps"
sdl="$deps/SDL3-3.4.18"
mingw="$sdl/x86_64-w64-mingw32"
z="$deps/zlib-1.3.1"

app=Asterix-Obelix-x86_64.AppImage
win=Asterix-Obelix-Windows-x64.zip
install -m 644 "$sdl/LICENSE.txt" "$build/SDL-LICENSE.txt"
tools/appimage.sh "$build" "$deps/runtime-x86_64" "$dist/$app"
"$dist/$app" --appimage-extract-and-run --version | grep -F "v$version"
shot=$(mktemp --suffix=.bmp)
trap 'rm -f "$shot"' EXIT
SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy "$dist/$app" --appimage-extract-and-run \
    --launcher --frames 1 --shot "$shot"
test -s "$shot"

"${ZIG:-zig}" cc -target x86_64-windows-gnu -O2 -s -std=c11 \
    -I"$mingw/include" -I"$z" -I"$build" -Isrc -Ithird_party src/*.c third_party/opal/opal.c third_party/monocypher/monocypher.c \
    "$z"/{inflate,inffast,inftrees,zutil,adler32,crc32,uncompr}.c \
    "$mingw/lib/libSDL3.dll.a" -lws2_32 -lbcrypt -Wl,--subsystem,windows -o "$build/asterix.exe"
python3 tools/windows_zip.py "$build/asterix.exe" "$sdl" "$z" "$dist/$win"
cd "$dist"
vapp="Asterix-Obelix-$version-x86_64.AppImage"
vwin="Asterix-Obelix-$version-Windows-x64.zip"
cp "$app" "$vapp"
cp "$win" "$vwin"
# Only one zsync asset should match the wildcard in both AppImage copies.
zsyncmake -u "$vapp" -o "$vapp.zsync" "$vapp"
grep -aFx "URL: $vapp" "$vapp.zsync"
grep -aFx "SHA-1: $(sha1sum "$vapp" | cut -d' ' -f1)" "$vapp.zsync"
sha256sum "$app" "$win" "$vapp" "$vwin" "$vapp.zsync" > SHA256SUMS.txt
sha256sum --check SHA256SUMS.txt
