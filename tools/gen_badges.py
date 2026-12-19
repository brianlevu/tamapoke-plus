#!/usr/bin/env python3
"""Gym badges: SteGriff/pokemon-badges regional SVGs -> badges.h

    brew install librsvg
    python3 tools/gen_badges.py            # fetches all three regions
    python3 tools/gen_badges.py Kanto.svg  # or renders one local file

Renders the sheet with rsvg-convert, isolates the eight badges from its lower
(larger) row, downscales each to 32x32 with alpha and packs them 8bpp with a
per-badge palette; index 0xFF is transparent.

Badge order matches the gym order in trainers.h: Boulder, Cascade, Thunder,
Rainbow, Soul, Marsh, Volcano, Earth -- Brock through Giovanni.

Source art: Stephen Griffiths 2011, CC BY 3.0, traced from Bulbapedia.
The attribution in CREDITS.md must ship with anything built from this.

Style (v13k, NAVSYS 7b A, Brian 2026-12-15 "real badges, stronger"): every
badge goes through vivid() after the downscale -- cropped to its drawn box and
fitted to 30 px of the 32, its colours snapped back to its own palette (no new
mid-tones), saturation x1.35 (greys stay grey), midtones darkened (v ** 1.25),
stray specks dropped, and a 1 px ink outline like the creature sprites. The
faded look came from soft edges and a part-filled box, not from the art.

    python3 tools/gen_badges.py --restyle OLD_badges.h
        re-runs only the style over an UNSTYLED badges.h (the pre-v13k file,
        e.g. `git show ba648a7:badges.h`), with no network and no rsvg. It
        refuses a header that is already styled, so the style never stacks.
"""
import os
import struct
import subprocess
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', 'badges.h')
SIZE = 32          # emitted size
RENDER_W = 2400    # render wide so the downscale has detail to average

# One row per gym region, in the same order as TRAINER_SETS in trainers.h.
# Upstream also ships Sinnoh and Unova, so a fourth region is one line here.
SVG_BASE = 'https://raw.githubusercontent.com/SteGriff/pokemon-badges/master/svg/%s.svg'
# Derived, not restated. Badges exist for the regions that have a gym ladder,
# which is GYM_REGIONS in trainers.h -- read from there so this cannot drift the
# way pack_bundle.py, pack_pmd.py and index.html all silently did when Sinnoh
# landed. The upstream sheets are named for the region, so the names match.
def _gym_regions():
    import os as _os, re as _re
    th = open(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)),
                            '..', 'trainers.h')).read()
    names = _re.findall(r'\{\s*TRAINERS_\w+,\s*"(\w+)"\s*\}', th)
    return [n.capitalize() for n in names]

REGIONS = _gym_regions()

NAMES = ['BOULDER', 'CASCADE', 'THUNDER', 'RAINBOW',
         'SOUL', 'MARSH', 'VOLCANO', 'EARTH']


def decode_png(path):
    d = open(path, 'rb').read()
    pos, idat, w, h, bd, ct = 8, b'', 0, 0, 0, 0
    while pos < len(d):
        ln = struct.unpack('>I', d[pos:pos + 4])[0]
        typ = d[pos + 4:pos + 8]
        data = d[pos + 8:pos + 8 + ln]
        if typ == b'IHDR':
            w, h, bd, ct = struct.unpack('>IIBB', data[:10])
        elif typ == b'IDAT':
            idat += data
        pos += 12 + ln
    ch = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ct]
    raw = zlib.decompress(idat)
    rows, prev, i = [], bytearray(w * ch), 0
    for _ in range(h):
        f = raw[i]; i += 1
        line = bytearray(raw[i:i + w * ch]); i += w * ch
        for x in range(len(line)):
            a = line[x - ch] if x >= ch else 0
            b = prev[x]
            c = prev[x - ch] if x >= ch else 0
            if f == 1:   line[x] = (line[x] + a) & 255
            elif f == 2: line[x] = (line[x] + b) & 255
            elif f == 3: line[x] = (line[x] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                line[x] = (line[x] + pr) & 255
        rows.append(bytes(line)); prev = line
    return w, h, ch, rows


def alpha_at(rows, ch, x, y):
    return rows[y][x * ch + 3] if ch == 4 else 255


def find_badges(w, h, ch, rows):
    """Each of the eight columns holds the same badge twice, small above large,
    and the two touch vertically -- so they are found per column and the taller
    copy is kept, rather than by splitting the sheet into rows."""
    cols = [any(alpha_at(rows, ch, x, y) > 24 for y in range(h)) for x in range(w)]
    spans, x = [], 0
    while x < w:
        if cols[x]:
            x0 = x
            while x < w and cols[x]:
                x += 1
            if x - x0 > 8:
                spans.append((x0, x))
        else:
            x += 1
    # Kanto's eight columns are cleanly separated; Johto's and Hoenn's are not,
    # and two neighbours can touch into one wide span. Split anything much wider
    # than the typical column rather than demanding a layout only Kanto has.
    if len(spans) > 8:
        spans.sort(key=lambda sp: sp[1] - sp[0], reverse=True)
        spans = sorted(spans[:8])
    guard = 0
    while len(spans) < 8 and guard < 16:
        guard += 1
        widths = sorted(b - a for a, b in spans)
        med = widths[len(widths) // 2]
        wi = max(range(len(spans)), key=lambda i: spans[i][1] - spans[i][0])
        a, b = spans[wi]
        parts = max(2, int(round((b - a) / float(med))))
        parts = min(parts, 8 - len(spans) + 1)
        step = (b - a) // parts
        spans[wi:wi + 1] = [(a + k * step, a + (k + 1) * step if k < parts - 1 else b)
                            for k in range(parts)]
    if len(spans) != 8:
        raise SystemExit('expected 8 badge columns, found %d' % len(spans))

    boxes = []
    for (x0, x1) in spans:
        occ = [any(alpha_at(rows, ch, x, y) > 24 for x in range(x0, x1))
               for y in range(h)]
        bands, y = [], 0
        while y < h:
            if occ[y]:
                yy = y
                while y < h and occ[y]:
                    y += 1
                bands.append((yy, y))
            else:
                y += 1
        by0, by1 = max(bands, key=lambda b: b[1] - b[0])
        # the two copies touch, so the merged band is split and the lower
        # (larger) half taken when no gap separated them
        if (by1 - by0) > (x1 - x0) * 1.4:
            by0 = by0 + (by1 - by0) // 3
        boxes.append((x0, x1, by0, by1))
    return boxes


def downscale(rows, ch, x0, x1, y0, y1, size):
    """Box filter to size x size, keeping the badge square and centred so the
    proportions survive -- these are not all the same shape."""
    bw, bh = x1 - x0, y1 - y0
    side = max(bw, bh)
    ox = x0 - (side - bw) // 2
    oy = y0 - (side - bh) // 2
    out = []
    for j in range(size):
        row = []
        for i in range(size):
            sx0 = ox + side * i // size
            sx1 = max(sx0 + 1, ox + side * (i + 1) // size)
            sy0 = oy + side * j // size
            sy1 = max(sy0 + 1, oy + side * (j + 1) // size)
            r = g = b = a = n = 0
            for sy in range(sy0, sy1):
                if sy < 0 or sy >= len(rows):
                    continue
                line = rows[sy]
                for sx in range(sx0, sx1):
                    if sx < 0 or sx * ch + ch > len(line):
                        continue
                    al = line[sx * ch + 3] if ch == 4 else 255
                    # premultiply, or the transparent margins wash the edges pale
                    r += line[sx * ch] * al // 255
                    g += line[sx * ch + 1] * al // 255
                    b += line[sx * ch + 2] * al // 255
                    a += al
                    n += 1
            if not n:
                row.append(None); continue
            a //= n
            if a < 110:
                row.append(None)          # transparent
            else:
                row.append((r * 255 // (n * a) if a else 0,
                            g * 255 // (n * a) if a else 0,
                            b * 255 // (n * a) if a else 0))
        out.append(row)
    return out


STYLE_TAG = '// style: v13k vivid (NAVSYS 7b A)'
INK = (0x1C, 0x18, 0x20)      # UI_INK, the sprites' outline colour
FIT = 30                      # the drawn box's long side inside the 32 px cell
SPECK = 8                     # a blob smaller than this is downscale debris


def vivid(px):
    """px: SIZE x SIZE rows of (r, g, b) or None -> the same, restyled."""
    import colorsys
    from PIL import Image
    pts = [(x, y) for y in range(SIZE) for x in range(SIZE) if px[y][x] is not None]
    if not pts:
        return px
    x0 = min(p[0] for p in pts); x1 = max(p[0] for p in pts)
    y0 = min(p[1] for p in pts); y1 = max(p[1] for p in pts)
    pal = sorted({px[y][x] for x, y in pts})
    src = Image.new('RGBA', (x1 - x0 + 1, y1 - y0 + 1), (0, 0, 0, 0))
    for x, y in pts:
        src.putpixel((x - x0, y - y0), px[y][x] + (255,))
    k = FIT / float(max(src.size))
    big = src.resize((max(1, round(src.width * k)), max(1, round(src.height * k))), Image.LANCZOS)
    bw, bh = big.size
    out = [[None] * bw for _ in range(bh)]
    for y in range(bh):
        for x in range(bw):
            r, g, b, a = big.getpixel((x, y))
            if a < 128:
                continue
            c = min(pal, key=lambda q: (q[0] - r) ** 2 + (q[1] - g) ** 2 + (q[2] - b) ** 2)
            h, s_, v = colorsys.rgb_to_hsv(c[0] / 255.0, c[1] / 255.0, c[2] / 255.0)
            if s_ > 0.08:
                s_ = min(1.0, s_ * 1.35)       # grey stays grey (BOULDER)
            v = v ** 1.25                       # darker midtones, the lights kept
            rr, gg, bb = colorsys.hsv_to_rgb(h, s_, v)
            out[y][x] = (int(round(rr * 255)), int(round(gg * 255)), int(round(bb * 255)))
    # specks the downscale leaves (MARSH's dash) go: any 8-connected blob under
    # SPECK px. Not "the largest blob only" -- some badges are two shapes
    # (JOHTO 6 is two stones), and the art is the real badge.
    lab = [[0] * bw for _ in range(bh)]; sizes = []
    for sy in range(bh):
        for sx in range(bw):
            if out[sy][sx] is None or lab[sy][sx]:
                continue
            n = len(sizes) + 1; st = [(sx, sy)]; lab[sy][sx] = n; cnt = 0
            while st:
                x, y = st.pop(); cnt += 1
                for dy in (-1, 0, 1):
                    for dx in (-1, 0, 1):
                        xx, yy = x + dx, y + dy
                        if 0 <= xx < bw and 0 <= yy < bh and out[yy][xx] is not None and not lab[yy][xx]:
                            lab[yy][xx] = n; st.append((xx, yy))
            sizes.append(cnt)
    for y in range(bh):
        for x in range(bw):
            if lab[y][x] and sizes[lab[y][x] - 1] < SPECK:
                out[y][x] = None
    res = [[None] * SIZE for _ in range(SIZE)]
    ox, oy = (SIZE - bw) // 2, (SIZE - bh) // 2
    for y in range(bh):
        for x in range(bw):
            res[oy + y][ox + x] = out[y][x]
    # a 1 px ink ring round the shape (4-connected), inside the 32 px cell
    ring = []
    for y in range(SIZE):
        for x in range(SIZE):
            if res[y][x] is not None:
                continue
            if any(0 <= x + dx < SIZE and 0 <= y + dy < SIZE and res[y + dy][x + dx] is not None
                   for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                ring.append((x, y))
    for x, y in ring:
        res[y][x] = INK
    return res


def parse_header(path):
    """An existing badges.h -> {(REGION, i): SIZE x SIZE rows of (r, g, b) or None}."""
    import re
    src = open(path).read()
    if STYLE_TAG in src:
        raise SystemExit('%s is already styled: restyle the UNSTYLED header '
                         '(git show ba648a7:badges.h)' % path)
    pals = dict((m.group(1), [int(v, 16) for v in m.group(2).split(',') if v.strip()])
                for m in re.finditer(r'BADGE_(\w+?)_PAL\[\d+\] = \{([^}]*)\}', src))
    idxs = dict((m.group(1), [int(v) for v in m.group(2).split(',') if v.strip()])
                for m in re.finditer(r'BADGE_(\w+?)_IDX\[\d+\] = \{([^}]*)\}', src))
    regions = re.findall(r'\{ BADGE_(\w+?)_0_PAL', src.split('BADGES_ART')[1])
    art = {}
    for sym, pal in pals.items():
        reg, i = sym.rsplit('_', 1)
        idx = idxs[sym]; rows = []
        for y in range(SIZE):
            row = []
            for x in range(SIZE):
                v = idx[y * SIZE + x]
                if v == 0xFF:
                    row.append(None); continue
                c = pal[v]; r, g, b = (c >> 11) & 31, (c >> 5) & 63, c & 31
                row.append(((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)))
            rows.append(row)
        art[(reg, int(i))] = rows
    return regions, art


def quantise(px, maxc=16):
    """Down to maxc colours in RGB565, most frequent kept, the rest snapped to
    the nearest survivor. Badge art is flat enough that this is invisible."""
    freq = {}
    for row in px:
        for p in row:
            if p is None:
                continue
            c = ((p[0] >> 3) << 11) | ((p[1] >> 2) << 5) | (p[2] >> 3)
            freq[c] = freq.get(c, 0) + 1
    keep = [c for c, _ in sorted(freq.items(), key=lambda kv: -kv[1])[:maxc]]

    def near(c):
        r, g, b = (c >> 11) & 31, (c >> 5) & 63, c & 31
        best, bd = keep[0], 1 << 30
        for k in keep:
            kr, kg, kb = (k >> 11) & 31, (k >> 5) & 63, k & 31
            d = (r - kr) ** 2 + ((g - kg) // 2) ** 2 + (b - kb) ** 2
            if d < bd:
                bd, best = d, k
        return best

    lut = {c: keep.index(near(c)) for c in freq}
    idx = []
    for row in px:
        for p in row:
            if p is None:
                idx.append(0xFF)
            else:
                c = ((p[0] >> 3) << 11) | ((p[1] >> 2) << 5) | (p[2] >> 3)
                idx.append(lut[c])
    return keep, idx


def find_badges_grid(w, h, ch, rows):
    """Isolate badges by CONNECTED COMPONENT rather than by column.

    find_badges() splits the SteGriff sheets, whose badges sit in tidy columns.
    The Kalos sheet is a 4x2 grid, its two rows overlap vertically, and a faint
    unfinished shape bridges two of the columns -- so no gap-based split works
    on it. Components do: each badge is one blob, the ghost falls below the
    alpha threshold, and this returns exactly 8 on that sheet.

    Sorted row-major, which is the order trainers.h lists the leaders in.
    """
    from collections import deque
    THR = 64
    seen = bytearray(w * h)
    comps = []
    for y0_ in range(h):
        for x0_ in range(w):
            if seen[y0_ * w + x0_] or alpha_at(rows, ch, x0_, y0_) <= THR:
                continue
            q = deque([(x0_, y0_)])
            seen[y0_ * w + x0_] = 1
            x0 = x1 = x0_
            y0 = y1 = y0_
            n = 0
            while q:
                cx, cy = q.popleft()
                n += 1
                if cx < x0: x0 = cx
                if cx > x1: x1 = cx
                if cy < y0: y0 = cy
                if cy > y1: y1 = cy
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    nx, ny = cx + dx, cy + dy
                    if 0 <= nx < w and 0 <= ny < h and not seen[ny * w + nx] \
                            and alpha_at(rows, ch, nx, ny) > THR:
                        seen[ny * w + nx] = 1
                        q.append((nx, ny))
            comps.append((n, x0, x1, y0, y1))
    comps.sort(reverse=True)
    top = comps[:8]
    if len(top) < 8:
        raise SystemExit('only %d badge blobs found, expected 8' % len(top))
    # row-major: which half of the sheet the blob's centre falls in, then x
    top.sort(key=lambda c: (0 if (c[3] + c[4]) // 2 < h // 2 else 1, c[1]))
    return [(x0, x1 + 1, y0, y1 + 1) for _, x0, x1, y0, y1 in top]


def render(svg_path, png):
    if svg_path.lower().endswith('.png'):
        # already a raster sheet: no rsvg step, and its badges are a grid rather
        # than columns, so they are isolated by connected component instead
        w, h, ch, rows = decode_png(svg_path)
        return w, h, ch, rows, find_badges_grid(w, h, ch, rows)
    subprocess.run(['rsvg-convert', '-w', str(RENDER_W), svg_path, '-o', png],
                   check=True)
    w, h, ch, rows = decode_png(png)
    boxes = find_badges(w, h, ch, rows)
    return w, h, ch, rows, boxes


def source_for(region):
    """A local sheet if one is present, else the upstream SVG.

    KALOS is a PNG, not an SVG: SteGriff's set stops at Unova, and the Kalos art
    is MarillTachiquin's raster sheet (see CREDITS.md -- the artist asks to be
    credited, and that credit has to ship with anything built from this).
    """
    local_png = os.path.join(HERE, '%s_badges.png' % region.lower())
    if os.path.exists(local_png):
        return local_png
    local = os.path.join(HERE, '%s.svg' % region)
    if os.path.exists(local):
        return local
    dst = os.path.join(HERE, '_%s.svg' % region.lower())
    r = subprocess.run(['curl', '-fsSL', SVG_BASE % region], capture_output=True)
    if r.returncode != 0:
        raise SystemExit('cannot fetch %s' % (SVG_BASE % region))
    open(dst, 'wb').write(r.stdout)
    return dst


def emit(regions, art_of):
    """regions: region names in TRAINER_SETS order; art_of(region, i) -> styled px."""
    out = ['// GENERADO por tools/gen_badges.py - no editar',
           '//',
           '// Gym badges for every region. Source art: SteGriff/pokemon-badges,',
           '// Stephen Griffiths 2011, CC BY 3.0, traced from Bulbapedia. See',
           '// CREDITS.md -- the attribution has to ship with anything built',
           '// from this.',
           STYLE_TAG,
           '#pragma once', '#include <stdint.h>', '',
           '#define BADGE_PX %d' % SIZE,
           '#define BADGE_REGIONS %d' % len(regions), '']
    for ri, region in enumerate(regions):
        for i in range(8):
            pal, idx = quantise(art_of(region, i))
            sym = '%s_%d' % (region.upper(), i)
            out.append('// %s %s' % (region, NAMES[i] if ri == 0 else i + 1))
            out.append('static const uint16_t BADGE_%s_PAL[%d] = { %s };'
                       % (sym, len(pal), ', '.join('0x%04X' % c for c in pal)))
            out.append('static const uint8_t BADGE_%s_IDX[%d] = {' % (sym, len(idx)))
            for r in range(0, len(idx), 32):
                out.append('  ' + ','.join(str(v) for v in idx[r:r + 32]) + ',')
            out.append('};')
    out.append('')
    out.append('struct BadgeArt { const uint16_t *pal; const uint8_t *idx; };')
    out.append('static const BadgeArt BADGES_ART[BADGE_REGIONS][8] = {')
    for region in regions:
        out.append('  { ' + ' '.join('{ BADGE_%s_%d_PAL, BADGE_%s_%d_IDX },'
                                     % (region.upper(), i, region.upper(), i)
                                     for i in range(8)) + ' },')
    out.append('};')
    open(OUT, 'w').write('\n'.join(out) + '\n')
    print('wrote %s (%d regions x 8 at %dx%d, %s)'
          % (os.path.normpath(OUT), len(regions), SIZE, SIZE, STYLE_TAG[3:]))


def main():
    if len(sys.argv) > 2 and sys.argv[1] == '--restyle':
        regions, art = parse_header(sys.argv[2])
        regions = [r.capitalize() for r in regions]
        emit(regions, lambda region, i: vivid(art[(region.upper(), i)]))
        return
    only = sys.argv[1] if len(sys.argv) > 1 else None
    regions = REGIONS if not only else [os.path.basename(only).split('.')[0]]
    art = {}
    for region in regions:
        svg = only if only else source_for(region)
        png = os.path.join(HERE, '_badge_render.png')
        w, h, ch, rows, boxes = render(svg, png)
        print('%s: sheet %dx%d, %d badges found' % (region, w, h, len(boxes)))
        if len(boxes) < 8:
            raise SystemExit('%s: only %d badges isolated, expected 8' % (region, len(boxes)))
        for i, (x0, x1, y0, y1) in enumerate(boxes[:8]):
            art[(region, i)] = vivid(downscale(rows, ch, x0, x1, y0, y1, SIZE))
        if os.path.exists(png):
            os.remove(png)
    emit(regions, lambda region, i: art[(region, i)])


if __name__ == '__main__':
    main()
