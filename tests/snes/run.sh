#!/bin/sh
# A separate developer tool. Pass a built Snes9x libretro directory.
# No core or emulator is linked into the native game.
set -eu
if [ "$#" -ne 4 ]; then
    echo "usage: $0 BUILD_DIR SNES9X_LIBRETRO_DIR ROM_OR_ZIP PC_SOURCE_OR_DASH" >&2
    exit 2
fi
root=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
if [ "$4" = "-" ]; then export AO_PC_DATA=""; fi
core=$(CDPATH= cd -- "$2" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
"${CC:-cc}" -std=c11 -O2 -I"$core" -I"$root/src" \
    "$root/tools/snescheck.c" "$1/libaocore.a" "$core/snes9x_libretro.so" \
    -lm -lz -o "$tmp/snescheck"
for hero in obelix asterix; do
    if [ "${SNES_SWEEP:-0}" = 1 ]; then
        # Stop just before confirming the selected hero.
        sed '/^350 -/,$d' "$root/tests/snes/$hero.txt" | sed '$d' > "$tmp/stages"
        echo '@stages' >> "$tmp/stages"
        "$tmp/snescheck" "$3" "$4" "$hero" < "$tmp/stages"
        continue
    fi
    "$tmp/snescheck" "$3" "$4" "$hero" < "$root/tests/snes/$hero.txt"
    # Continue with ordinary, unmodified joypad events for the power-up.
    sed '/^@village/,$d' "$root/tests/snes/$hero.txt" > "$tmp/power"
    cat >> "$tmp/power" <<END
705 rY
20 rYA
30 rY
25 rYA $hero-pickup.ppm
12 rY $hero-magic.ppm
124 rY $hero-automatic.ppm
END
    "$tmp/snescheck" "$3" < "$tmp/power"

    # Take the roof route to the tally. The heroes finish at different
    # times and enter from opposite edges of the screen.
    sed '/^@village/,$d' "$root/tests/snes/$hero.txt" > "$tmp/finish"
    i=0
    while [ "$i" -lt 46 ]; do
        printf '19 rYBA\n15 rYB\n16 rYA\n' >> "$tmp/finish"
        i=$((i + 1))
    done
    if [ "$hero" = obelix ]; then delay=203; else delay=259; fi
    printf '%d rY %s-enter.ppm\n100 rY %s-count.ppm\n230 - %s-finish.ppm\n' \
        "$delay" "$hero" "$hero" "$hero" >> "$tmp/finish"
    "$tmp/snescheck" "$3" < "$tmp/finish"
done
