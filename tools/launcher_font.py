"""Generate ui/text.bin from the website fonts. Run with the path to
docs/site from main and a Pillow build with FreeType WOFF2 support.
The app only needs the baked masks and the two SIL OFL notices.
"""
from pathlib import Path
import sys
import zlib

from PIL import Image, ImageDraw, ImageFont

root = Path(sys.argv[1])
ui = Path(__file__).resolve().parents[1] / 'ui'
atlas = Image.new("L", (1024, 896 + 4 * 160))
draw = ImageDraw.Draw(atlas)
widths = bytearray()


def face(name, size):
    font = ImageFont.truetype(str(root / f'{name}.woff2'), size)
    if name == 'dm-sans':
        font.set_variation_by_axes([600])
    return font


for n, size in enumerate((14, 17, 26, 22)):
    font = face('dm-sans' if n < 2 else 'bangers', size)
    for i in range(224):
        char = chr(32 + i)
        if 127 <= ord(char) < 160:
            char = '?'
        x, y = 32 * (i % 32), 32 * (7 * n + i // 32)
        # Each glyph must stay inside its cell, including accented capitals.
        cell = Image.new("L", (32, 32))
        ImageDraw.Draw(cell).text((2, 24), char, font=font, fill=255, anchor='ls')
        atlas.paste(cell, (x, y))
        widths.append(round(font.getlength(char)) + (n >= 2))

# Four independently tinted layers. Bake the outline and shadow at display
# resolution so that the launcher can rotate the entire wordmark together.
for layer in range(4):
    y = 896 + layer * 160
    for line, size, base, tracking in (('Asterix & Obelix', 89, 77, 1), ('Remastered', 67, 140, 3)):
        letters = [(char, face('bangers', 69 if char == '&' else size)) for char in line]
        width = sum(font.getlength(char) + tracking for char, font in letters)
        x = (600 - width) / 2
        for char, font in letters:
            target = 3 if size == 67 else 2 if char == '&' else 1
            if layer in (0, target):
                for dx, dy in ([(3, 5), (0, 0)] if not layer else [(0, 0)]):
                    draw.text((round(x) + dx, y + base + dy - (5 if char == '&' else 0)),
                              char, font=font, fill=255, anchor='ls', stroke_width=0 if layer else 4)
            x += font.getlength(char) + tracking
        if size == 67 and layer in (0, 3):
            for left in (int(600 - x - 59), int(x + 16)):
                for top in (y + 108, y + 118):
                    pad = 0 if layer else 3
                    draw.rectangle((left - pad, top - pad, left + 43 + pad, top + 4 + pad), fill=255)

(ui / 'text.bin').write_bytes(zlib.compress(widths + atlas.tobytes(), level=9))
notices = []
for font in ('bangers', 'dm-sans'):
    lines = (root / f'{font}-OFL.txt').read_text(encoding='utf-8').splitlines()
    notices.append('\n'.join(line.rstrip() for line in lines).strip())
(ui / 'OFL.txt').write_text('\n\n'.join(notices) + '\n', encoding='utf-8')
