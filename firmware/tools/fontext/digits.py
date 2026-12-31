#!/usr/bin/env python3
"""Fork: the Clock's and the Timer's big digits, as Adafruit GFX fonts, and the Today app's code letters.

    python3 digits.py InterDisplay-Bold.ttf > ../../sticky-os/src/fonts/ClockDigits.h
    python3 digits.py InterDisplay-Bold.ttf letters > ../../sticky-os/src/fonts/CodeLetters.h

InterDisplay-Bold.ttf is in Inter 4.1's release (extras/ttf). Each size is
named by its digits' height in pixels. Only '-' to ':' are in it: the
digits, the colon, and '-' for a time not known yet. The colon is moved so
its middle is half way up the digits. Rendered in black and white
(FreeType's mono mode, as fontconvert does). Needs Pillow.

GFX keeps a glyph's offset in a signed byte, too small for these, so the
offsets here are from half way up the digits, not from the baseline: draw
with the cursor `height - height / 2` above the baseline. The font's line
height (yAdvance) is the digits' height.
"""
import sys
from PIL import ImageFont

SIZES = [('ClockDigits240', 240), ('ClockDigits200', 200), ('ClockDigits178', 178), ('ClockDigits120', 120), ('ClockDigits72', 72)]
FIRST, LAST = 0x2D, 0x3A
CODE = 'CDFHJKLMNPRTVWXY'  # the letters Today Timer's codes are made of (LETTERS in its screens server)
CODE_SIZES = [('CodeLetters80', 80)]


def font_for(path, height):
    size = height
    for _ in range(4):  # the size whose '0' is `height` pixels tall
        f = ImageFont.truetype(path, size)
        x0, y0, x1, y1 = f.getbbox('0', anchor='ls')
        size = max(1, round(size * height / (y1 - y0)))
    return ImageFont.truetype(path, size), size


def glyph(f, ch, height):
    if ch in './' or (ch.isalpha() and ch not in CODE):  # in the range, never drawn: left empty
        return [], 0, 0, 0, 0, 0
    mask, (ox, oy) = f.getmask2(ch, mode='1', anchor='ls')
    w, h = mask.size
    bits = []
    for y in range(h):
        for x in range(w):
            bits.append(1 if mask.getpixel((x, y)) else 0)
    # trim blank rows and columns
    rows = [r for r in range(h) if any(bits[r * w:(r + 1) * w])]
    cols = [c for c in range(w) if any(bits[r * w + c] for r in range(h))]
    if not rows:
        return [], 0, 0, round(f.getlength(ch)), 0, 0
    r0, r1, c0, c1 = rows[0], rows[-1], cols[0], cols[-1]
    out = [bits[r * w + c] for r in range(r0, r1 + 1) for c in range(c0, c1 + 1)]
    gw, gh = c1 - c0 + 1, r1 - r0 + 1
    xo, yo = ox + c0, oy + r0
    if ch in ':-':  # its middle half way up the digits
        yo = -height // 2 - gh // 2
    yo += height // 2  # from half way up the digits: GFX's offsets are a signed byte
    assert -128 <= yo and yo + gh <= 127 and -128 <= xo <= 127, (ch, yo)
    return out, gw, gh, round(f.getlength(ch)), xo, yo


def main():
    global FIRST, LAST
    path, letters = sys.argv[1], sys.argv[2:] == ['letters']
    if letters:
        FIRST, LAST = ord(CODE[0]), ord(CODE[-1])
        print('// Fork: the letters of the code the Today app shows: Inter Display Bold (Inter 4.1, SIL Open')
        print('// Font Licence 1.1: Inter-OFL.txt), only those the codes use, named by their height in pixels.')
    else:
        print('// Fork: the Clock\'s and the Timer\'s digits: Inter Display Bold (Inter 4.1, SIL Open Font')
        print('// Licence 1.1: Inter-OFL.txt), \'-\' to \':\' only, named by the digits\' height in pixels.')
    print('// Made by firmware/tools/fontext/digits.py. Generated: don\'t edit.')
    print('#pragma once')
    print('#include <Adafruit_GFX.h>')
    for name, height in CODE_SIZES if letters else SIZES:
        f, size = font_for(path, height)
        data, glyphs, bitpos = [], [], 0
        allbits = []
        for code in range(FIRST, LAST + 1):
            bits, w, h, adv, xo, yo = glyph(f, chr(code), height)
            assert w < 256 and h < 256 and adv < 256, (name, chr(code))
            glyphs.append((len(allbits) // 8, w, h, adv, xo, yo))
            allbits += bits
            allbits += [0] * (-len(allbits) % 8)  # each glyph starts on a byte, as fontconvert does
        for i in range(0, len(allbits), 8):
            byte = 0
            for b in allbits[i:i + 8]:
                byte = byte << 1 | b
            data.append(byte)
        print()
        print(f'// {name}: {size} px, the {"letters" if letters else "digits"} {height} px tall')
        print(f'static const uint8_t {name}Bitmaps[] PROGMEM = {{')
        for i in range(0, len(data), 16):
            print('  ' + ', '.join(f'0x{b:02X}' for b in data[i:i + 16]) + ',')
        print('};')
        print(f'static const GFXglyph {name}Glyphs[] PROGMEM = {{')
        for code, g in zip(range(FIRST, LAST + 1), glyphs):
            print(f'  {{{g[0]}, {g[1]}, {g[2]}, {g[3]}, {g[4]}, {g[5]}}},  // \'{chr(code)}\'')
        print('};')
        print(f'static const GFXfont {name} PROGMEM = {{(uint8_t *){name}Bitmaps, (GFXglyph *){name}Glyphs, 0x{FIRST:02X}, 0x{LAST:02X}, {height}}};')


main()
