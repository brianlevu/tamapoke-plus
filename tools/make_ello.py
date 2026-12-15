#!/usr/bin/env python3
"""Builds the ELLO line's sprites: ELLO (#1026), ELLOW (#1027), ELLOMEGA (#1028).

Writes tools/sdcard/mons/p1026.bin .. p1028.bin and their shinies ps1026.bin ..
ps1028.bin. These are not Pokemon and have no SpriteCollab entry, so
pack_pmd.py cannot fetch them; this writes the same TPK2 file pack_pmd.py
writes (see its header for the format and the action ids) from art generated
here, so the sprites rebuild from a fresh checkout with no network:

    python3 tools/make_ello.py                         # the six .bin files
    python3 tools/make_ello.py --sheet /tmp/sheet.png  # 4x contact sheet, every frame
    python3 tools/make_ello.py --line /tmp/line.png    # the three stages side by side

The art is pixel art drawn from shapes in this file, after the owner's
reference art of the character: a round orange bear, wider at the bottom, two
small round ears, a red-orange tuft, thick dark-red brows over big white eyes
with dark pupils glancing down and to the side, a small pink nose and a small
mouth, short red-orange feet. ELLOMEGA, the final form, holds the reference's
blue phone. One face, scaled, on all three stages.

SIZE. The firmware draws a sprite at an integer scale of 170 / (Idle frame
height), so every stage shares ONE 48x42 canvas -- the scale stays 4x -- and a
bigger stage is a bigger drawing on it: about 23, 29 and 35 px tall, against
PMD's own 18-28 px bodies on 32-64 px canvases. Changing the canvas height per
stage would change the scale and undo the growth on screen.

MOTION. Every action is a whole-sprite move of ONE drawing plus small face
edits (eyes, brows, mouth) and a foot lifting, never a body cut into parts, so
there is nothing to tear or ghost. Pixels are hard palette indices with a 1 px
outline outside the silhouette, so there is no fringe for any background to
show through; write() asserts that for every frame.

Requires Pillow only for --sheet and --line.
"""
import math
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'sdcard', 'mons')

# Palette keys:
#   O outline   Y fur   y lower fur / ear   s fur shade   R tuft / ear inside
#   r foot shade   W eye white   P pupil / mouth   B brow   N nose
#   D phone body   L phone rim   C phone camera
COLORS = {
    'normal': {
        'O': (52, 24, 16),
        'Y': (248, 192, 78),
        'y': (241, 158, 72),
        's': (222, 118, 62),
        'R': (236, 100, 64),
        'r': (196, 68, 44),
        'W': (255, 255, 255),
        'P': (62, 22, 12),
        'B': (128, 28, 16),
        'N': (246, 146, 128),
        'D': (32, 58, 120),
        'L': (110, 160, 232),
        'C': (92, 84, 240),
        'K': (252, 214, 140),
    },
    # Shiny: pale rose fur. The face (eyes, brows, outline) and the phone stay,
    # so it reads as the same creature.
    'shiny': {
        'O': (52, 24, 16),
        'Y': (250, 198, 216),
        'y': (238, 162, 196),
        's': (214, 120, 164),
        'R': (198, 86, 152),
        'r': (156, 56, 118),
        'W': (255, 255, 255),
        'P': (62, 22, 12),
        'B': (128, 28, 16),
        'N': (250, 120, 150),
        'D': (32, 58, 120),
        'L': (110, 160, 232),
        'C': (92, 84, 240),
        'K': (253, 226, 236),
    },
}

# ELLOMEGA's palette is deeper -- a richer orange, darker red-brown accents --
# while staying the same family; its shiny deepens the same rose.
DEEP = {
    'normal': dict(COLORS['normal'], Y=(244, 168, 58), y=(226, 128, 48), s=(186, 82, 38),
                   R=(214, 66, 40), r=(140, 40, 26), B=(104, 20, 12), K=(252, 206, 126)),
    'shiny': dict(COLORS['shiny'], Y=(246, 184, 208), y=(230, 142, 184), s=(196, 96, 148),
                  R=(184, 64, 138), r=(130, 40, 100), B=(104, 20, 12), K=(253, 224, 236)),
}


def palette(num, pname):
    return (DEEP if num == 1028 else COLORS)[pname]
ORDER = 'OYysRrWPBNDLCK'

CANVAS_W, CANVAS_H = 48, 42
GROUND = 42             # one past the lowest canvas row the feet stand on

# Per stage: body w/h, ear radius, tuft w/h, foot w/h, eye w/h, pupil w/h,
# brow w/h, eye gap, nose w/h, mouth w, phone, face (eye top, fraction of
# the body height down from its top).
STAGES = {
    1026: dict(name='ELLO', bw=21, bh=19, ear=3.0, tuft=(5, 3), foot=(6, 3),
               eye=(4, 5), pupil=(2, 3), brow=(4, 2), gap=3, nose=(2, 1),
               mouth=2, phone=False, face=0.27),
    1027: dict(name='ELLOW'),        # built from parts: see _ellow()
    1028: dict(name='ELLOMEGA'),     # built from parts: see _ellomega()
}


# The near paw, a small rounded mitt; the red column is the finger creases.
MITT_S = ['.YY.',
          'YYYs',
          'yYYs',
          '.yy.']
MITT_M = ['.YYY.',
          'YYYYs',
          'YYYYs',
          'yYYYs',
          '.yyy.']
# holding the phone, the creases read red against the blue
MITT_L = ['.YYY.',
          'YYYYR',
          'YYYYR',
          'yYYYR',
          '.yyy.']


class Art:
    """One stage's drawing plus where its features are, so the action edits
    (blink, ^ ^, angry brows...) know what to touch."""

    def __init__(self, p):
        self.p = p
        bw, bh = p['bw'], p['bh']
        tw, th = p['tuft']
        fw, fh = p['foot']
        self.W = bw + 6                  # room for the phone and the ears
        self.cx = self.W / 2.0
        self.y0 = th - 1                 # body top; the tuft overlaps it by 1
        self.H = self.y0 + bh + fh - 1
        self.g = [['.'] * self.W for _ in range(self.H)]
        self.draw()

    # -- helpers
    def put(self, r, c, ch):
        if 0 <= r < self.H and 0 <= c < self.W:
            self.g[r][c] = ch

    def body_half(self, t):
        """Half-width of the body at t (0 top .. 1 bottom): a rounded top,
        widest low down, a flattened bottom -- the reference's pear shape."""
        c = 0.60
        if t < c:
            u = (c - t) / c
            f = (1 - u ** 2.3) ** (1 / 2.3)
            f *= 0.74 + 0.26 * (1 - u)
        else:
            u = (t - c) / (1 - c)
            f = (1 - u ** 3.2) ** (1 / 3.2)
        return self.p['bw'] / 2.0 * f

    def in_body(self, r, c):
        i = r - self.y0
        if not 0 <= i < self.p['bh']:
            return False
        t = (i + 0.5) / self.p['bh']
        return abs(c + 0.5 - self.cx) <= self.body_half(t)

    def disc(self, rc, cc, rad, ch, only_empty=False):
        for r in range(self.H):
            for c in range(self.W):
                if (r + 0.5 - rc) ** 2 + (c + 0.5 - cc) ** 2 <= rad * rad:
                    if not only_empty or self.g[r][c] == '.':
                        self.put(r, c, ch)

    # -- the drawing
    def draw(self):
        p = self.p
        bw, bh = p['bw'], p['bh']
        cx, y0 = self.cx, self.y0

        # ears, behind the body: orange ring, red-orange inside
        er = p['ear']
        ey = y0 + bh * 0.15
        for side in (-1, 1):
            ex = cx + side * bw * 0.34
            self.disc(ey, ex, er, 'y')
            self.disc(ey - 0.4, ex + side * 0.5, er - 1.4, 'R')

        # the body: fur, lower fur, a rim of shade down the sides
        for r in range(self.H):
            for c in range(self.W):
                if not self.in_body(r, c):
                    continue
                t = (r - y0 + 0.5) / bh
                d = (c + 0.5 - cx) / (bw / 2.0)
                low = t > 0.66 - 0.10 * d * d
                ch = 'y' if low else 'Y'
                edge = not self.in_body(r, c - 2) or not self.in_body(r, c + 2)
                if edge and t > 0.42:
                    ch = 'y' if not low else 's'
                self.g[r][c] = ch

        # the tuft: a red-orange dome on top
        tw, th = p['tuft']
        for i in range(th + 1):
            frac = (i + 0.5) / (th + 1)
            half = tw / 2.0 * math.sqrt(max(0.0, 1 - (1 - frac) ** 2))
            for c in range(self.W):
                if abs(c + 0.5 - cx) <= half:
                    self.put(i, c, 'R')

        # feet: two stubs under the body, darker at the sole
        fw, fh = p['foot']
        fgap = max(2, int(round(bw * 0.18)))
        foot_top = y0 + bh - 1
        self.foot_top = foot_top
        self.feet = []
        for side in (-1, 1):
            if side < 0:
                c0 = int(round(cx - fgap / 2.0)) - fw
            else:
                c0 = int(round(cx + fgap / 2.0))
            cols = list(range(c0, c0 + fw))
            self.feet.append(cols)
            for k in range(fh):
                r = foot_top + k
                for j, c in enumerate(cols):
                    corner = k == fh - 1 and j in (0, fw - 1)
                    if corner:
                        continue
                    self.put(r, c, 'r' if k == fh - 1 else 'R')

        self.draw_face()
        self.draw_arms()

    def draw_face(self):
        p = self.p
        bh = p['bh']
        ew, eh = p['eye']
        gap = p['gap']
        cx = self.cx
        top = self.y0 + int(round(bh * p['face']))
        lc = int(round(cx - gap / 2.0)) - ew
        rc = int(round(cx + gap / 2.0))
        self.eyes = [(top, lc), (top, rc)]
        bwid, bht = p['brow']
        self.brow_top = top - 1 - bht
        nw, nh = p['nose']
        self.nose = (top + eh - 2, int(round(cx - nw / 2.0)))
        self.mouth = (self.nose[0] + nh + 1, int(round(cx - p['mouth'] / 2.0)) + 1)
        self.open_eyes()
        self.normal_brows()
        self.normal_mouth()

    def eye_box(self, k):
        r0, c0 = self.eyes[k]
        ew, eh = self.p['eye']
        return r0, c0, ew, eh

    def clear_eyes(self):
        for k in (0, 1):
            r0, c0, ew, eh = self.eye_box(k)
            for r in range(r0, r0 + eh):
                for c in range(c0, c0 + ew):
                    self.g[r][c] = 'Y'

    def open_eyes(self):
        """Big white eyes, rounded, pupils low and to the right: looking down
        at whatever it holds, as in the reference."""
        self.clear_eyes()
        pw, ph = self.p['pupil']
        for k in (0, 1):
            r0, c0, ew, eh = self.eye_box(k)
            for r in range(eh):
                for c in range(ew):
                    corner = (r in (0, eh - 1)) and (c in (0, ew - 1))
                    if not corner:
                        self.g[r0 + r][c0 + c] = 'W'
            pr0 = r0 + eh - ph - (1 if eh >= 6 else 0)
            pc0 = c0 + ew - pw - (1 if ew >= 5 else 0)
            for r in range(ph):
                for c in range(pw):
                    self.g[pr0 + r][pc0 + c] = 'P'
            if pw >= 3 and ph >= 3:                  # a glint on the bigger forms
                self.g[pr0][pc0] = 'W'

    def closed_eyes(self):
        """A gentle downturned line: asleep or mid-blink."""
        self.clear_eyes()
        for k in (0, 1):
            r0, c0, ew, eh = self.eye_box(k)
            r = r0 + eh - 2
            for c in range(c0, c0 + ew):
                self.g[r][c] = 'P'
            self.g[r - 1][c0] = 'P'
            self.g[r - 1][c0 + ew - 1] = 'P'
            if ew >= 5:
                self.g[r - 1][c0] = 'Y'
                self.g[r][c0] = 'Y'
                self.g[r][c0 + ew - 1] = 'Y'
                self.g[r - 1][c0 + ew - 1] = 'Y'
                self.g[r - 1][c0] = 'P'
                self.g[r - 1][c0 + ew - 1] = 'P'

    def happy_eyes(self):          # ^ ^
        self.clear_eyes()
        for k in (0, 1):
            r0, c0, ew, eh = self.eye_box(k)
            base = r0 + eh // 2 + 1
            half = (ew - 1) / 2.0
            for c in range(ew):
                lift = int(round(half - abs(c - half)))
                self.g[base - lift][c0 + c] = 'P'

    def hurt_eyes(self):           # > <
        self.clear_eyes()
        for k in (0, 1):
            r0, c0, ew, eh = self.eye_box(k)
            mid = r0 + eh // 2
            n = min(ew - 1, eh // 2)
            for j in range(n + 1):
                cc = c0 + j if k == 0 else c0 + ew - 1 - j
                cc = c0 + (ew - 1 - n) // 2 + j if k == 0 else c0 + ew - 1 - (ew - 1 - n) // 2 - j
                self.g[mid - (n - j)][cc] = 'P'
                self.g[mid + (n - j)][cc] = 'P'

    def brow_cols(self, k):
        r0, c0, ew, eh = self.eye_box(k)
        bwid = self.p['brow'][0]
        return c0 + (ew - bwid) // 2, bwid

    def clear_brows(self):
        bht = self.p['brow'][1]
        for k in (0, 1):
            c0, bwid = self.brow_cols(k)
            for r in range(self.brow_top - 1, self.brow_top + bht + 1):
                for c in range(c0 - 1, c0 + bwid + 1):
                    if self.g[r][c] == 'B':
                        self.g[r][c] = 'Y'

    def normal_brows(self):
        """Thick dark-red bars with rounded ends."""
        self.clear_brows()
        bht = self.p['brow'][1]
        for k in (0, 1):
            c0, bwid = self.brow_cols(k)
            for i in range(bht):
                for j in range(bwid):
                    end = j in (0, bwid - 1)
                    if end and bht >= 3 and i in (0, bht - 1):
                        continue
                    self.g[self.brow_top + i][c0 + j] = 'B'

    def angry_brows(self):
        """Inner ends pulled down: the brows slope toward the nose."""
        self.clear_brows()
        bht = self.p['brow'][1]
        for k in (0, 1):
            c0, bwid = self.brow_cols(k)
            for j in range(bwid):
                inner = j if k == 0 else bwid - 1 - j      # 0 = outer end
                drop = (inner * 2) // bwid
                for i in range(bht):
                    self.g[self.brow_top + i + drop][c0 + j] = 'B'

    def normal_mouth(self):
        nr, nc = self.nose
        nw, nh = self.p['nose']
        for i in range(nh):
            for j in range(nw):
                if nh == 2 and i == 1 and j in (0, nw - 1):
                    continue
                self.g[nr + i][nc + j] = 'N'
        mr, mc = self.mouth
        for r in range(mr - 1, mr + 2):
            for c in range(mc - 1, mc + self.p['mouth'] + 1):
                if self.g[r][c] in 'PR':
                    self.g[r][c] = 'Y'
        for j in range(self.p['mouth']):
            self.g[mr][mc + j] = 'P'

    def open_mouth(self):
        mr, mc = self.mouth
        mw = max(2, self.p['mouth'])
        for j in range(mw):
            self.g[mr][mc + j] = 'P'
            self.g[mr + 1][mc + j] = 'R' if 0 < j < mw - 1 or mw == 2 else 'P'

    def draw_arms(self):
        """The near arm curls in across the chest; the far one is a bump on the
        side. ELLOMEGA's near paw holds the phone."""
        p = self.p
        bw, bh = p['bw'], p['bh']
        y0, cx = self.y0, self.cx
        # crease under the near arm: from the left flank in toward the middle
        a0 = (y0 + bh * 0.55, cx - bw * 0.42)
        a1 = (y0 + bh * 0.72, cx + (bw * 0.08 if p['phone'] else -bw * 0.02))
        steps = 40
        for i in range(steps + 1):
            u = i / steps
            r = a0[0] + (a1[0] - a0[0]) * (u ** 0.7)
            c = a0[1] + (a1[1] - a0[1]) * u
            rr, cc = int(r), int(c)
            if self.in_body(rr, cc):
                self.g[rr][cc] = 's'
        # the paw at its end: a mitt resting on the belly, finger creases red
        # down its far side -- the same mitt ELLOMEGA holds its phone with
        pr, pc = int(a1[0]), int(a1[1])
        if p['phone']:
            self.draw_phone(pr, pc)
            return
        mitt = MITT_S if bw < 25 else MITT_M
        for i, row in enumerate(mitt):
            for j, ch in enumerate(row):
                if ch != '.':
                    self.put(pr - 2 + i, pc - 1 + j, ch)
        # far arm: a short crease down the right flank
        for i in range(int(bh * 0.20)):
            r = int(y0 + bh * 0.52) + i
            c = int(cx + bw * 0.36) - (1 if i > bh * 0.12 else 0)
            if self.in_body(r, c):
                self.g[r][c] = 's'

    def draw_phone(self, pr, pc):
        """The reference's blue phone, held upright in the near paw, screen
        toward the creature: dark body, light rim along the top and left, the
        camera dot near the top."""
        bw, bh = self.p['bw'], self.p['bh']
        w, h = 6, 9
        r0 = max(int(self.y0 + bh * 0.58), self.mouth[0] + 2)
        assert r0 > self.mouth[0], 'the phone would cover the mouth'
        c0 = int(self.cx + 1)
        for i in range(h):
            for j in range(w):
                if (i, j) in ((0, 0), (h - 1, w - 1)):
                    continue
                rim = i == 0 or j == 0
                self.put(r0 + i, c0 + j, 'L' if rim else 'D')
        self.put(r0 + 1, c0 + 2, 'C')
        # the paw wraps its lower left: mitt over the phone, finger creases red
        mr, mc = r0 + 4, c0 - 2
        for i, row in enumerate(MITT_L):
            for j, ch in enumerate(row):
                if ch != '.':
                    self.put(mr + i, mc + j, ch)
        self.put(mr + 2, mc + 4, 'r')
        # the crease the arm makes, from the flank into the mitt
        for i in range(int(bh * 0.20)):
            r = int(self.y0 + bh * 0.52) + i
            c = int(self.cx + bw * 0.38) - (1 if i > bh * 0.12 else 0)
            if self.in_body(r, c) and self.g[r][c] in 'Yy':
                self.g[r][c] = 's'

    def copy(self):
        a = Art.__new__(Art)
        a.__dict__.update(self.__dict__)
        a.g = [row[:] for row in self.g]
        return a


# ---------------------------------------------------------------- ELLOW, ELLOMEGA
#
# The evolved forms are not ELLO scaled up: like a starter line they change
# silhouette and attitude. They are built from overlapping PARTS (legs, torso,
# arms, ears, crest, head, a prop), painted back to front; where a part sits in
# front of one already painted, its edge gets a line, which is what separates
# an arm from the chest at this size. The face uses the same language as ELLO
# -- thick dark-red brows over white eyes with dark pupils, a small pink nose,
# a small mouth, round ears high on the sides of the head -- narrowed and
# angled as the creature grows up.

def _ellipse(cy, cx, ry, rx):
    return lambda r, c: ((r + 0.5 - cy) / ry) ** 2 + ((c + 0.5 - cx) / rx) ** 2 <= 1.0


def _capsule(y0, x0, y1, x1, rad):
    def f(r, c):
        py, px = r + 0.5, c + 0.5
        dy, dx = y1 - y0, x1 - x0
        L = dy * dy + dx * dx
        t = 0.0 if L == 0 else max(0.0, min(1.0, ((py - y0) * dy + (px - x0) * dx) / L))
        qy, qx = y0 + t * dy, x0 + t * dx
        return (py - qy) ** 2 + (px - qx) ** 2 <= rad * rad
    return f


def _spike(by, bx, ty, tx, w):
    """A flame tongue: wide at its base (by, bx), a point at its tip."""
    def f(r, c):
        py, px = r + 0.5, c + 0.5
        dy, dx = ty - by, tx - bx
        L = dy * dy + dx * dx
        t = ((py - by) * dy + (px - bx) * dx) / L
        if not -0.15 <= t <= 1.0:
            return False
        qy, qx = by + t * dy, bx + t * dx
        half = w / 2.0 * (1 - max(t, 0.0)) ** 0.9
        return (py - qy) ** 2 + (px - qx) ** 2 <= half * half
    return f


def _rect(r0, c0, r1, c1):
    return lambda r, c: r0 <= r < r1 and c0 <= c < c1


def _union(*fs):
    return lambda r, c: any(f(r, c) for f in fs)


def _flame(*tongues):
    """A crest of flame tongues, each (base y, base x, tip y, tip x, width):
    red-orange, with a lighter core running up each tongue."""
    outer = _union(*[_spike(*t) for t in tongues])
    core = _union(*[_spike(by + 0.4, bx, by + (ty - by) * 0.55, bx + (tx - bx) * 0.55, w * 0.4)
                    for by, bx, ty, tx, w in tongues])
    return outer, (lambda r, c: 'y' if core(r, c) else 'R')


SHADE = {'Y': 'y', 'y': 's', 'K': 'Y', 'R': 'r', 's': 's', 'r': 'r'}


class Built:
    def __init__(self, spec):
        self.spec = spec
        self.W, self.H = spec['size']
        self.g = [['.'] * self.W for _ in range(self.H)]
        for part in spec['parts']:
            self.paint(*part)
        self.feet = spec['feet']
        self.foot_top = spec['foot_top']
        f = spec['face']
        self.eyes = f['eyes']
        self.ew, self.eh = f['eye']
        self.mouth = f['mouth']
        self.open_eyes()
        self.normal_brows()
        self.normal_mouth()
        for (r, c), ch in spec.get('marks', {}).items():
            self.g[r][c] = ch

    def paint(self, shape, fill, edge=None, shade=True):
        """fill: a char, or f(r, c) -> char. edge: the line drawn where this
        part's border lies over a part already painted."""
        mask = set((r, c) for r in range(self.H) for c in range(self.W) if shape(r, c))
        before = [row[:] for row in self.g]
        for r, c in mask:
            self.g[r][c] = fill(r, c) if callable(fill) else fill
        if shade:      # light from the upper left: a shade along the lower right
            for r, c in mask:
                if (r + 1, c) not in mask or (r, c + 1) not in mask:
                    self.g[r][c] = SHADE.get(self.g[r][c], self.g[r][c])
        if edge:
            for r, c in mask:
                for dr, dc in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    n = (r + dr, c + dc)
                    if n not in mask and 0 <= n[0] < self.H and 0 <= n[1] < self.W \
                            and before[n[0]][n[1]] != '.':
                        self.g[r][c] = edge
                        break

    def copy(self):
        a = Built.__new__(Built)
        a.__dict__.update(self.__dict__)
        a.g = [row[:] for row in self.g]
        return a

    # -- the face. Eye boxes are (top, left); brows sit on the row above,
    # angled down toward the nose by `slope` rows over their width.
    def clear_eyes(self):
        for r0, c0 in self.eyes:
            for r in range(r0 - 1, r0 + self.eh + 1):
                for c in range(c0, c0 + self.ew):
                    if self.g[r][c] in 'WP':
                        self.g[r][c] = 'Y'

    def open_eyes(self):
        """Narrow, sharp eyes looking straight ahead: the inner top and outer
        bottom corners cut, so the white is a slanted almond; the pupil runs the
        eye's full height, so it never glances down."""
        self.clear_eyes()
        f = self.spec['face']
        pw, ph = f['pupil']
        for k, (r0, c0) in enumerate(self.eyes):
            inner_top = (0, self.ew - 1) if k == 0 else (0, 0)
            outer_bot = (self.eh - 1, 0) if k == 0 else (self.eh - 1, self.ew - 1)
            for r in range(self.eh):
                for c in range(self.ew):
                    if (r, c) in (inner_top, outer_bot):
                        continue
                    self.g[r0 + r][c0 + c] = 'W'
            pc = c0 + self.ew - pw - 1 if k == 0 else c0 + 1
            pr = r0 + self.eh - ph
            for r in range(ph):
                for c in range(pw):
                    self.g[pr + r][pc + c] = 'P'
            if f.get('glint'):
                self.g[pr][pc + (pw - 1 if k == 0 else 0)] = 'W'

    def closed_eyes(self):
        self.clear_eyes()
        for r0, c0 in self.eyes:
            for c in range(c0, c0 + self.ew):
                self.g[r0 + self.eh - 1][c] = 'P'

    def happy_eyes(self):          # ^ ^
        self.clear_eyes()
        for r0, c0 in self.eyes:
            half = (self.ew - 1) / 2.0
            for c in range(self.ew):
                lift = min(self.eh - 1, int(round(half - abs(c - half))))
                self.g[r0 + self.eh - 1 - lift][c0 + c] = 'P'

    def hurt_eyes(self):           # > <
        self.clear_eyes()
        for k, (r0, c0) in enumerate(self.eyes):
            n = self.eh // 2
            mid = r0 + n
            for j in range(n + 1):
                cc = c0 + 1 + j if k == 0 else c0 + self.ew - 2 - j
                self.g[mid - (n - j)][cc] = 'P'
                self.g[mid + (n - j)][cc] = 'P'

    def brow_pixels(self, extra=0):
        f = self.spec['face']
        bw, bt, base = f['brow'][0], f['brow'][1], f['brow'][2]
        slope = base + extra
        px = []
        for k, (r0, c0) in enumerate(self.eyes):
            cs = range(c0 - 1, c0 - 1 + bw) if k == 0 else range(c0 + self.ew + 1 - bw, c0 + self.ew + 1)
            for j, c in enumerate(cs):
                inner = j if k == 0 else bw - 1 - j        # 0 = the outer end
                drop = int(round(slope * inner / max(1, bw - 1)))
                top = r0 - 1 - bt - base + drop     # the outer end never moves
                for i in range(bt):
                    px.append((top + i, c))
        return px

    def clear_brows(self):
        for r, c in self.brow_pixels(0) + self.brow_pixels(1):
            if self.g[r][c] == 'B':
                self.g[r][c] = 'Y'

    def normal_brows(self):
        self.clear_brows()
        for r, c in self.brow_pixels(0):
            self.g[r][c] = 'B'

    def angry_brows(self):
        self.clear_brows()
        for r, c in self.brow_pixels(1):
            self.g[r][c] = 'B'

    def normal_mouth(self):
        """A small pink nose and a one-sided smirk."""
        f = self.spec['face']
        nr, nc, nw = f['nose']
        for j in range(nw):
            self.g[nr][nc + j] = 'N'
        mr, mc, mw = self.mouth
        for r in range(mr - 1, mr + 2):
            for c in range(mc - 1, mc + mw + 1):
                if self.g[r][c] in 'PR':
                    self.g[r][c] = 'Y'
        for j in range(mw - 1):
            self.g[mr][mc + j] = 'P'
        self.g[mr - 1][mc + mw - 1] = 'P'

    def open_mouth(self):
        mr, mc, mw = self.mouth
        for j in range(mw):
            self.g[mr][mc + j] = 'P'
            self.g[mr + 1][mc + j] = 'R' if 0 < j < mw - 1 else 'P'


def _ellow():
    """The teen: taller and leaner, a head no longer wider than the body,
    arms and legs of its own, a flame crest, one paw on its hip, headphones
    round its neck."""
    W, H = 28, 31
    cx = 13.5
    head = _ellipse(10.8, cx, 6.6, 8.0)
    jaw = lambda r, c: head(r, c) and not (r > 13 and abs(c + 0.5 - cx) > 7.6 - (r - 13) * 0.9)
    torso = _ellipse(20.8, cx, 6.3, 6.2)
    belly = lambda r, c: 'K' if _ellipse(22.0, cx, 3.6, 3.4)(r, c) else ('Y' if r < 21 else 'y')
    parts = [
        # legs and feet, behind everything
        (_capsule(24.5, cx - 3.3, 28.5, cx - 4.0, 2.2), 'y'),
        (_capsule(24.5, cx + 3.3, 28.5, cx + 4.0, 2.2), 'y'),
        (_ellipse(29.6, cx - 4.6, 1.5, 2.9), 'R', 'O'),
        (_ellipse(29.6, cx + 4.6, 1.5, 2.9), 'R', 'O'),
        (torso, belly, 'O'),
        # the near arm hangs; the far one is bent, paw on the hip
        (_capsule(16.8, cx + 5.4, 21.8, cx + 8.6, 1.6), 'Y', 'O'),
        (_ellipse(22.6, cx + 8.6, 1.7, 1.7), 'Y', 'O'),
        (_capsule(16.8, cx - 5.4, 19.5, cx - 9.4, 1.6), 'Y', 'O'),
        (_capsule(19.5, cx - 9.4, 21.6, cx - 6.0, 1.6), 'Y', 'O'),
        # ears, crest, head
        (_ellipse(6.0, cx - 6.4, 2.3, 2.3), lambda r, c: 'R' if _ellipse(6.0, cx - 6.4, 1.2, 1.2)(r, c) else 'y', 'O'),
        (_ellipse(6.0, cx + 6.4, 2.3, 2.3), lambda r, c: 'R' if _ellipse(6.0, cx + 6.4, 1.2, 1.2)(r, c) else 'y', 'O'),
        _flame((5.5, cx - 2.6, 0.4, cx - 4.4, 3.8),
               (5.5, cx, -0.6, cx + 0.8, 4.6),
               (5.5, cx + 2.6, 0.9, cx + 5.6, 3.8)) + ('O', False),
        (jaw, 'Y', 'O'),
        # headphones round the neck, over the chin: band and two cups
        (_capsule(17.4, cx - 4.6, 17.4, cx + 4.6, 0.8), 'D', 'O', False),
        (_ellipse(17.0, cx - 5.4, 2.0, 1.6), lambda r, c: 'L' if r < 17 else 'D', 'O', False),
        (_ellipse(17.0, cx + 5.4, 2.0, 1.6), lambda r, c: 'L' if r < 17 else 'D', 'O', False),
    ]
    face = dict(eyes=[(9, 8), (9, 15)], eye=(4, 3), pupil=(2, 3), brow=(5, 2, 1),
                nose=(12, 13, 2), mouth=(14, 13, 3))
    return dict(size=(W, H), parts=parts, face=face, foot_top=24,
                feet=[list(range(7, 13)), list(range(15, 21))])


def _ellomega():
    """The adult: upright and broad-shouldered, tapering to the waist, a
    shield-shaped chest marking, a big swept-back flame crest, heavy brows over
    sharp eyes, the phone held up in one hand."""
    W, H = 34, 37
    cx = 16.5
    head = _ellipse(11.4, cx, 6.3, 7.6)
    jaw = lambda r, c: head(r, c) and not (r > 13 and abs(c + 0.5 - cx) > 7.4 - (r - 13) * 1.1)

    def torso(r, c):
        d = abs(c + 0.5 - cx)
        if 17.0 <= r + 0.5 <= 30.5:
            t = (r + 0.5 - 17.0) / 13.5
            half = 11.0 - 4.6 * t if t < 0.75 else 7.55 + 0.8 * (t - 0.75) * 4
            if r + 0.5 < 18.6:                         # rounded shoulders
                half -= (18.6 - r - 0.5) * 1.6
            return d <= half
        return False

    def chest(r, c):
        d = abs(c + 0.5 - cx)
        if 18 <= r <= 26 and d <= 5.6 - max(0, r - 21) * 1.05:
            return 'K'
        return 'Y'

    parts = [
        (_capsule(29.0, cx - 4.4, 34.0, cx - 5.4, 3.0), 'y'),
        (_capsule(29.0, cx + 4.4, 34.0, cx + 5.4, 3.0), 'y'),
        (_ellipse(35.3, cx - 6.0, 1.6, 3.7), 'R', 'O'),
        (_ellipse(35.3, cx + 6.0, 1.6, 3.7), 'R', 'O'),
        (torso, chest, 'O'),
        # the near arm down, fist closed
        (_capsule(19.0, cx - 9.6, 26.2, cx - 11.8, 2.4), 'Y', 'O'),
        (_ellipse(27.2, cx - 11.8, 2.3, 2.4), 'Y', 'O'),
        # the far arm up, the phone held in its hand beside the head
        (_capsule(19.0, cx + 9.6, 23.0, cx + 12.6, 2.3), 'Y', 'O'),
        (_capsule(23.0, cx + 12.6, 17.0, cx + 13.6, 2.1), 'Y', 'O'),
        (_rect(9, int(cx + 11), 17, int(cx + 16)), lambda r, c: 'L' if (r == 9 or c == int(cx + 11)) else 'D', 'O', False),
        (_ellipse(16.9, cx + 13.4, 2.0, 2.1), 'Y', 'O'),
        # ears, crest, head
        (_ellipse(6.8, cx - 5.9, 2.4, 2.4), lambda r, c: 'R' if _ellipse(6.8, cx - 5.9, 1.3, 1.3)(r, c) else 'y', 'O'),
        (_ellipse(6.8, cx + 5.9, 2.4, 2.4), lambda r, c: 'R' if _ellipse(6.8, cx + 5.9, 1.3, 1.3)(r, c) else 'y', 'O'),
        # swept back: each tongue leans further right than the one before it
        _flame((6.6, cx - 3.2, 0.2, cx - 1.6, 4.8),
               (6.4, cx + 0.4, -0.4, cx + 4.6, 5.4),
               (6.8, cx + 3.6, 2.4, cx + 9.4, 4.4)) + ('O', False),
        (jaw, 'Y', 'O'),
    ]
    face = dict(eyes=[(10, 11), (10, 18)], eye=(5, 3), pupil=(2, 3), brow=(6, 2, 2),
                nose=(13, 16, 2), mouth=(15, 16, 4), glint=False)
    marks = {(10, int(cx + 13)): 'C'}      # the phone's camera, top right
    return dict(size=(W, H), parts=parts, face=face, foot_top=29, marks=marks,
                feet=[list(range(7, 15)), list(range(18, 26))])


def make_art(num):
    if num == 1027:
        return Built(_ellow())
    if num == 1028:
        return Built(_ellomega())
    return Art(STAGES[num])


# ---------------------------------------------------------------- frames

def outline(g):
    """A 1 px outline OUTSIDE the silhouette, 4-connected so corners stay
    round. Hard-edged: every pixel is a palette colour or transparent."""
    h, w = len(g), len(g[0])
    out = [['.'] * (w + 2) for _ in range(h + 2)]
    for r in range(h):
        for c in range(w):
            out[r + 1][c + 1] = g[r][c]
    res = [row[:] for row in out]
    for r in range(h + 2):
        for c in range(w + 2):
            if out[r][c] != '.':
                continue
            for dr, dc in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                rr, cc = r + dr, c + dc
                if 0 <= rr < h + 2 and 0 <= cc < w + 2 and out[rr][cc] not in '.O':
                    res[r][c] = 'O'
                    break
    return res


def frame(g, dx=0, dy=0):
    """Outline the drawing and stand it on the shared canvas's ground line."""
    o = outline(g)
    h, w = len(o), len(o[0])
    x0 = (CANVAS_W - w) // 2 + dx
    y0 = GROUND - h + dy
    canvas = [['.'] * CANVAS_W for _ in range(CANVAS_H)]
    for r in range(h):
        for c in range(w):
            if o[r][c] != '.':
                y, x = y0 + r, x0 + c
                assert 0 <= y < CANVAS_H and 0 <= x < CANVAS_W, 'frame leaves the canvas'
                canvas[y][x] = o[r][c]
    return canvas


def shift_rows(g, lo, hi, dy):
    """Move rows lo..hi-1 down by dy. Uncovered rows go transparent at the top;
    the rows they land on below take the shifted pixels where they have any
    (the head settles into the body, which is the breath)."""
    w = len(g[0])
    src = [row[:] for row in g]
    for r in range(lo, hi):
        g[r] = ['.'] * w if r - dy < lo else src[r - dy][:]
    for r in range(hi, min(hi + dy, len(g))):
        g[r] = [s if s != '.' else d for s, d in zip(src[r - dy], src[r])]


def lift_foot(a, k):
    """Foot k comes up off the ground: its sole moves up one row."""
    last = a.H - 1
    for c in a.feet[k]:
        if a.g[last][c] != '.':
            a.g[last - 1][c] = a.g[last][c]
            a.g[last][c] = '.'


def mirror(f):
    return [row[::-1] for row in f]


def edit(base, *fns):
    a = base.copy()
    for fn in fns:
        fn(a)
    return a


def bob(a, dy=1):
    """The breath: everything above the feet sinks dy rows onto them, so
    the creature squats a little and the outline never steps."""
    shift_rows(a.g, 0, a.foot_top, dy)
    return a


def actions(num):
    """(id, frames, ms) for every action of one stage, timings in the range
    pack_pmd.py produces from PMD's own."""
    art = make_art(num)
    base = frame(art.g)
    acts = []
    # 0 Idle: rest, a slow breath (the head settles 1 px), rest, a blink.
    # Periods deliberately unequal so it never reads as a metronome.
    breathe = frame(bob(art.copy()).g)
    blink = frame(edit(art, lambda a: a.closed_eyes()).g)
    acts.append((0, [base, breathe, base, blink], [933, 280, 700, 140]))
    # 2 WalkR: the drawing already faces that way; 1 WalkL is its mirror.
    a = edit(art, lambda x: lift_foot(x, 0))
    c = edit(art, lambda x: lift_foot(x, 1))
    wr = [frame(a.g), frame(art.g, dy=-1), frame(c.g), frame(art.g, dy=-1)]
    acts.append((1, [mirror(f) for f in wr], [187, 233, 187, 233]))
    acts.append((2, wr, [187, 233, 187, 233]))
    # 3 Sleep: eyes shut, the head sinks and rises on a long breath.
    shut = edit(art, lambda a: a.closed_eyes())
    acts.append((3, [frame(bob(shut.copy(), 1).g), frame(bob(shut.copy(), 2).g)], [700, 817]))
    # 4 Eat: chomp -- the mouth opens as the head dips.
    chew = frame(bob(edit(art, lambda a: a.open_mouth()), 1).g)
    acts.append((4, [base, chew, base, chew], [140, 187, 140, 187]))
    # 5 Hurt: knocked back, eyes squeezed.
    hurt = edit(art, lambda a: a.hurt_eyes()).g
    acts.append((5, [frame(hurt, dx=-2), frame(hurt, dx=-1)], [70, 187]))
    # 6 Attack: wind up, lunge right, settle -- finite, ends at rest.
    angry = edit(art, lambda a: a.angry_brows()).g
    seq = [(-1, 0), (-2, 0), (1, -1), (3, -1), (4, 0), (3, 0), (2, 0), (1, 0), (0, 0)]
    ms = [93, 93, 70, 70, 93, 70, 70, 70, 93]
    acts.append((6, [frame(angry, dx=x, dy=y) for x, y in seq], ms))
    # 7 Pose: a happy hop with ^ ^ eyes.
    happy = edit(art, lambda a: a.happy_eyes()).g
    acts.append((7, [frame(happy), frame(happy, dy=-2), frame(happy, dy=-3),
                     frame(happy, dy=-1), frame(happy)], [187, 70, 70, 70, 187]))
    return acts


def halo_gate(fr):
    """Every opaque pixel touching transparency must be outline: no fringe
    colour can sit between the creature and whatever ground it is drawn on."""
    bad = 0
    for r in range(CANVAS_H):
        for c in range(CANVAS_W):
            if fr[r][c] in '.O':
                continue
            for dr, dc in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                rr, cc = r + dr, c + dc
                if not (0 <= rr < CANVAS_H and 0 <= cc < CANVAS_W) or fr[rr][cc] == '.':
                    bad += 1
                    break
    return bad


def write(num, path, palette):
    acts = actions(num)
    index = {k: i for i, k in enumerate(ORDER)}
    with open(path, 'wb') as f:
        f.write(b'TPK2')
        f.write(struct.pack('<BH', len(acts), len(ORDER)))
        for k in ORDER:
            r, g, b = palette[k]
            f.write(struct.pack('<H', (r >> 3) << 11 | (g >> 2) << 5 | (b >> 3)))
        for aid, frames, ms in acts:
            assert len(frames) == len(ms) <= 24
            f.write(struct.pack('<4B', aid, CANVAS_W, CANVAS_H, len(frames)))
            f.write(struct.pack('<%dH' % len(ms), *ms))
            for fr in frames:
                assert halo_gate(fr) == 0, 'fur touches transparency in %s act %d' % (path, aid)
                f.write(bytes(0xFF if ch == '.' else index[ch] for row in fr for ch in row))
    print('  -> %s: %d actions, %d colours, %d bytes'
          % (os.path.relpath(path), len(acts), len(ORDER), os.path.getsize(path)))


def tile(fr, pal, ground):
    from PIL import Image
    t = Image.new('RGB', (CANVAS_W, CANVAS_H), ground)
    px = t.load()
    for r, row in enumerate(fr):
        for c, ch in enumerate(row):
            if ch != '.':
                px[c, r] = pal[ch]
    return t


GROUNDS = [(32, 34, 44), (236, 240, 244)]


def sheet(path, scale=4):
    """Every frame of every stage in both palettes, on a dark AND a light
    ground: an outline or matte defect that hides on one shows on the other."""
    from PIL import Image, ImageDraw
    blocks = []
    for num in sorted(STAGES):
        acts = actions(num)
        for pname in ('normal', 'shiny'):
            for gnd in GROUNDS:
                blocks.append((num, pname, gnd, acts))
    cols = max(len(fr) for _b in blocks[:1] for _a, fr, _m in _b[3])
    cw, ch = CANVAS_W * scale + 6, CANVAS_H * scale + 14
    rows = sum(len(b[3]) for b in blocks)
    im = Image.new('RGB', (cols * cw + 90, rows * ch), (90, 90, 90))
    dr = ImageDraw.Draw(im)
    y = 0
    for num, pname, gnd, acts in blocks:
        pal = palette(num, pname)
        for aid, frames, ms in acts:
            dr.text((4, y + 4), '%s\n%s\nact %d' % (STAGES[num]['name'], pname, aid),
                    fill=(255, 255, 255))
            for i, (fr, m) in enumerate(zip(frames, ms)):
                x = 90 + i * cw
                im.paste(tile(fr, pal, gnd).resize((CANVAS_W * scale, CANVAS_H * scale),
                                                   Image.NEAREST), (x, y))
                dr.text((x, y + CANVAS_H * scale + 1), '%d ms' % m, fill=(255, 255, 255))
            y += ch
    im.save(path)
    print('  -> ' + path)


def line(path, scale=6):
    """The three stages' Idle frame side by side at the SAME scale, normal over
    shiny, on both grounds."""
    from PIL import Image, ImageDraw
    nums = sorted(STAGES)
    tw, th = CANVAS_W * scale, CANVAS_H * scale
    im = Image.new('RGB', (len(nums) * tw, 4 * th + 4 * 16), (90, 90, 90))
    dr = ImageDraw.Draw(im)
    y = 0
    for pname in ('normal', 'shiny'):
        for gnd in GROUNDS:
            for i, num in enumerate(nums):
                fr = actions(num)[0][1][0]
                im.paste(tile(fr, palette(num, pname), gnd).resize((tw, th), Image.NEAREST),
                         (i * tw, y))
                dr.text((i * tw + 6, y + th + 2), '#%d %s (%s)' % (num, STAGES[num]['name'], pname),
                        fill=(255, 255, 255))
            y += th + 16
    im.save(path)
    print('  -> ' + path)


def main():
    os.makedirs(OUT, exist_ok=True)
    for num in sorted(STAGES):
        write(num, os.path.join(OUT, 'p%03d.bin' % num), palette(num, 'normal'))
        write(num, os.path.join(OUT, 'ps%03d.bin' % num), palette(num, 'shiny'))
    if '--sheet' in sys.argv:
        sheet(sys.argv[sys.argv.index('--sheet') + 1])
    if '--line' in sys.argv:
        line(sys.argv[sys.argv.index('--line') + 1])


if __name__ == '__main__':
    main()
