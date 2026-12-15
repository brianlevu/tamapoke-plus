#!/usr/bin/env python3
"""Home-screen scenes: tools/home/{morning,day,sunset,night}.png -> home.h

    venv/bin/python3 tools/gen_home.py      # needs Pillow (the project venv has it)

The main screen shows one full-panel picture behind the creature, picked by the
RTC hour: MORNING 06-10, DAY 10-17, SUNSET 17-20, NIGHT 20-06 (and NIGHT while
it sleeps, the same rule the rest of the firmware calls gNight).

Storage: flash, not the SD card, so a board with no card still has its sky.
Each scene keeps only what the panel can show -- rows 0..311 (the care-button
panel covers the rest) -- 8bpp indexed with an RGB565 palette, run-length coded
(PackBits). Art drawn at 2x (every 2x2 block one colour inside the glass, as
the v12 art is: 233 px painted, doubled to 466) is stored at HALF size and
doubled back when it is decoded, a quarter of the bytes. Art with more than 255
colours is median-cut quantised with no dither.

The firmware decodes the current scene ONCE into PSRAM when the hour moves it
to another one and copies rows from there each frame. If PSRAM cannot be had,
or the data does not decode, it draws the old procedural sky instead.

Text contrast is NOT baked into the art. The firmware prints every piece of
free-standing home-screen text with its own 2 px halo in a contrasting colour,
so it reads over any picture; layout_test measures it on all four scenes.

Deterministic: same PNGs in, byte-identical home.h out.
"""
import os

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, 'home')
OUT = os.path.join(HERE, '..', 'home.h')

W = 466
ROWS = 312              # the bottom panel (care buttons) starts at y 312
CX = CY = 233
R_KEEP = 234            # the glass is r 233; one more for the anti-aliased rim
COLOURS = 255           # only if the art has more than that
BUDGET = 600 * 1024     # all four scenes, bytes of flash

# (file, firmware enum name, the ink the firmware draws over it)
SCENES = [
    ('morning', 'HOME_MORNING', 'dark'),
    ('day',     'HOME_DAY',     'dark'),
    ('sunset',  'HOME_SUNSET',  'dark'),
    ('night',   'HOME_NIGHT',   'light'),
]

def rgb565(c):
    r, g, b = c
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def on_glass(x, y):
    return (x - CX) ** 2 + (y - CY) ** 2 <= 232 ** 2


def packbits(data):
    out, i, n = bytearray(), 0, len(data)
    while i < n:
        run = 1
        while i + run < n and run < 129 and data[i + run] == data[i]:
            run += 1
        if run >= 2:
            out += bytes((run + 126, data[i]))
            i += run
            continue
        j = i
        while j < n and j - i < 128:
            if j + 1 < n and data[j + 1] == data[j]:
                break
            j += 1
        out.append(j - i - 1)
        out += data[i:j]
        i = j
    return bytes(out)


def unpackbits(rle, total):
    out, o = bytearray(), 0
    while len(out) < total:
        c = rle[o]; o += 1
        if c < 128:
            out += rle[o:o + c + 1]; o += c + 1
        else:
            out += bytes([rle[o]]) * (c - 126); o += 1
    return bytes(out)


def convert(name, ink):
    path = os.path.join(SRC, name + '.png')
    img = Image.open(path).convert('RGB')
    if img.size != (W, W):
        raise SystemExit('%s: expected %dx%d, got %dx%d' % (path, W, W, img.size[0], img.size[1]))
    px = img.load()
    # drawn at 2x? every 2x2 block one colour wherever the glass shows it
    two = all(px[x, y] == px[x & ~1, y & ~1]
              for y in range(ROWS) for x in range(W) if on_glass(x, y))
    sc = 2 if two else 1
    w, rows = W // sc, ROWS // sc
    small = Image.new('RGB', (w, rows))
    sp = small.load()
    for y in range(rows):
        for x in range(w):
            # the block's pixel nearest the centre: a block on the rim keeps the
            # colour that is on the glass, not the black beyond it
            cands = [(abs(2 * (x * sc + dx) - 2 * CX + 1) + abs(2 * (y * sc + dy) - 2 * CY + 1), x * sc + dx, y * sc + dy)
                     for dy in range(sc) for dx in range(sc)]
            _, bx, by = min(cands)
            sp[x, y] = px[bx, by]
    colours = sorted(set(small.getdata()))
    if len(colours) <= 255:
        # exact: the art's own palette, in a fixed order
        lut = {c: i for i, c in enumerate(colours)}
        idx = bytes(lut[c] for c in small.getdata())
        pal565 = [rgb565(c) for c in colours]
    else:
        q = small.quantize(colors=COLOURS, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
        pal_rgb = q.getpalette()
        idx = bytes(q.getdata())
        pal565 = [rgb565(tuple(pal_rgb[3 * i:3 * i + 3])) for i in range(max(idx) + 1)]
    rle = packbits(idx)
    assert unpackbits(rle, w * rows) == idx
    ground = pal565[idx[(rows - 1) * w + w // 2]]
    return pal565, rle, ground, sc

def main():
    out = ['// GENERADO por tools/gen_home.py desde tools/home/*.png - no editar',
           '#pragma once', '#include <stdint.h>', '',
           '// Home-screen scenes: rows 0..HOME_ROWS-1 of a 466 px panel, 8bpp indexed',
           '// (RGB565 palette) and PackBits-coded: a control byte c < 128 is followed by',
           '// c+1 literal indices, c >= 128 by one index repeated c-126 times.', '',
           '#define HOME_W %d' % W, '#define HOME_ROWS %d' % ROWS, '']
    total = 0
    report = []
    grounds = []
    scales = []
    for i, (name, enum, ink) in enumerate(SCENES):
        pal, rle, ground, sc = convert(name, ink)
        grounds.append(ground)
        scales.append(sc)
        total += len(rle) + 2 * len(pal)
        report.append('%-8s %3d colours %6.1f KB  stored at 1/%d' % (name, len(pal), len(rle) / 1024.0, sc))
        out.append('#define %s %d' % (enum, i))
        out.append('static const uint16_t HOME_%d_PAL[%d] = {' % (i, len(pal)))
        for r in range(0, len(pal), 12):
            out.append('  ' + ', '.join('0x%04X' % c for c in pal[r:r + 12]) + ',')
        out.append('};')
        out.append('static const uint8_t HOME_%d_RLE[%d] = {' % (i, len(rle)))
        for r in range(0, len(rle), 32):
            out.append('  ' + ','.join(str(v) for v in rle[r:r + 32]) + ',')
        out.append('};')
        out.append('')
    if total > BUDGET:
        raise SystemExit('home scenes: %d bytes, over the %d byte budget' % (total, BUDGET))
    out.append('struct HomeScene {')
    out.append('  const uint16_t *pal;')
    out.append('  const uint8_t *rle;')
    out.append('  uint32_t rleLen;')
    out.append('  uint16_t palCount;')
    out.append('  uint16_t ground;    // RGB565 under the bottom panel')
    out.append('  uint8_t lightInk;   // 1: the firmware prints light ink over it')
    out.append('  uint8_t scale;      // 1, or 2: stored at half size, doubled on decode')
    out.append('};')
    out.append('#define HOME_COUNT %d' % len(SCENES))
    out.append('static const HomeScene HOME_SCENES[HOME_COUNT] = {')
    for i, (name, enum, ink) in enumerate(SCENES):
        out.append('  { HOME_%d_PAL, HOME_%d_RLE, sizeof(HOME_%d_RLE), sizeof(HOME_%d_PAL) / 2, 0x%04X, %d, %d },  // %s'
               % (i, i, i, i, grounds[i], 1 if ink == 'light' else 0, scales[i], name))
    out.append('};')
    open(OUT, 'w').write('\n'.join(out) + '\n')
    for line in report:
        print(line)
    print('home scenes: %d, %.1f KB of flash -> %s' % (len(SCENES), total / 1024.0, os.path.normpath(OUT)))


if __name__ == '__main__':
    main()
