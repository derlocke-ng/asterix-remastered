#!/usr/bin/env bash
# Build the SDL Java activity and both native libraries from the same SDL revision.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
build=${AO_ANDROID_BUILD:-"$root/build/android"}
sdk=${ANDROID_HOME:?Set ANDROID_HOME}
ndk=${ANDROID_NDK_HOME:-"$sdk/ndk/28.2.13676358"}
platform="$sdk/platforms/${ANDROID_PLATFORM_NAME:-android-36}/android.jar"
tools="$sdk/build-tools/${ANDROID_BUILD_TOOLS:-36.0.0}"
export PATH="$tools:$PATH"
version=$(head -1 "$root/VERSION")
code=$("$root/android/version-code.sh" "$version")
abis=${ANDROID_ABIS:-"arm64-v8a x86_64"}
out=${1:-"$build/asterix-$version.apk"}
mkdir -p "$build" "$(dirname "$out")"
out=$(realpath -m "$out")
work=$(mktemp -d "$build/package.XXXXXX")
trap 'rm -rf "$work"' EXIT
sdl=${SDL_SOURCE:-"$build/SDL"}
if [ ! -e "$sdl/CMakeLists.txt" ]; then
    git clone --depth=1 --branch release-3.4.18 https://github.com/libsdl-org/SDL.git "$sdl"
fi
if [[ -z "${SDL_SOURCE:-}" && "$(git -C "$sdl" rev-parse HEAD)" != "829a65d769d935c4852f8159e964312c0957260a" ]]; then
    echo "Expected the SDL 3.4.18 source revision." >&2
    exit 1
fi
mkdir -p "$work/classes" "$work/assets"
cp "$root/third_party/opal/LICENSE.txt" "$work/assets/Opal-LICENSE.txt"
cp "$root/ui/OFL.txt" "$work/assets/"
cp "$sdl/LICENSE.txt" "$work/assets/SDL-LICENSE.txt"
for abi in $abis; do
    obj="$build/$abi"
    cmake -G Ninja -S "$root" -B "$obj" -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
      -DANDROID_ABI="$abi" -DANDROID_PLATFORM=android-26 -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON \
      -DFETCHCONTENT_SOURCE_DIR_SDL3="$sdl" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
    cmake --build "$obj" --target asterix -j "${JOBS:-4}"
    mkdir -p "$work/lib/$abi"
    cp "$obj/libmain.so" "$obj/_deps/sdl3-build/libSDL3.so" "$work/lib/$abi/"
    "$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip" --strip-unneeded "$work/lib/$abi/"*.so
done
find "$sdl/android-project/app/src/main/java" -name '*.java' -print0 | \
    xargs -0 javac -encoding UTF-8 -source 8 -target 8 -bootclasspath "$platform" -d "$work/classes"
jar cf "$work/classes.jar" -C "$work/classes" .
d8 --min-api 26 --lib "$platform" --output "$work" "$work/classes.jar"
aapt2 compile --dir "$root/android/res" -o "$work/icons.zip"
aapt2 link -I "$platform" --manifest "$root/android/AndroidManifest.xml" -A "$work/assets" \
    --version-name "$version" --version-code "$code" -o "$work/base.apk" "$work/icons.zip"
python3 - "$work" <<'PY'
from pathlib import Path
import sys, zipfile
base=Path(sys.argv[1])
with zipfile.ZipFile(base/'base.apk','a') as z:
    for p in [base/'classes.dex', *sorted(base.glob('lib/*/*.so'))]:
        z.write(p,p.relative_to(base),compress_type=zipfile.ZIP_STORED)
PY
zipalign -P 16 -f 4 "$work/base.apk" "$work/aligned.apk"
if [[ ${AO_UNSIGNED:-0} == 1 ]]; then
    zipalign -c -P 16 4 "$work/aligned.apk"
    install -m 644 "$work/aligned.apk" "$out"
    exit 0
fi
# Local development signing only. Keep the key outside the repository.
key=${AO_DEBUG_KEYSTORE:-"$HOME/.android/asterix-debug.jks"}
if [ ! -e "$key" ]; then
    mkdir -p "$(dirname "$key")"
    keytool -genkeypair -keystore "$key" -storepass android -keypass android -alias androiddebugkey \
        -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Android Debug"
fi
apksigner sign --v4-signing-enabled false --ks "$key" --ks-pass pass:android --out "$out" "$work/aligned.apk"
apksigner verify --verbose --print-certs "$out"
zipalign -c -P 16 4 "$out"
echo "$out"
