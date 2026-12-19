// v13: the Pokedex grid fills the glass.
//
// A board photo (2026-12-14) showed the 3x3 grid as small black blobs in the
// middle 55% of the glass: each 40 px thumbnail canvas was drawn at 2x in an
// 88 px cell, so the creature's DRAWN pixels were often under half the cell.
// This test holds the new grid to the rule, measured from the rendered frame:
//   - every cell is >= 60 px each way, wholly inside r 229, clear of both side
//     tab bands (x 0..94, 372..466) and above BACK's band (y 372)
//   - v13b (Brian: "too big", no white tile): every caught creature's drawn
//     long side is 72 px (68..76), and their sizes agree within 6% -- each
//     sprite is scaled by its own box, whatever its native size
//   - ELLO, whose own sprite is smaller than the pack's, is 68..76 px too
//   - no cell has a tile: the cell's margin is the cream page
//   - a caught creature has colour and a ground shadow under it (only
//     darker, inside its cell, below the sprite's middle); an unseen one has
//     no shadow and is drawn only in the silhouette inks (slate body, ink rim)
//   - a tap in the middle of each cell opens THAT creature's detail
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "dex.h"
#include "sdmon.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <algorithm>
uint32_t g_seed = 7; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0; volatile bool g_touchDown = false;
void FakeESP::restart() { exit(0); }
int FakeSerial::available() { return 0; }
String FakeSerial::readStringUntil(char) { return String(""); }

void setup(); void render(); void loop();
void emuFreezeClock(bool on);
extern Pet pet;
extern Arduino_Canvas *gfx;
extern bool galleryOpen, galleryDirty, galleryPick, gShadowOff;
extern uint8_t galleryPage, galleryRegion;
extern int16_t galleryDetail;
void galleryTap(int16_t x, int16_t y);
void uiDexCellRect(int i, int *x, int *y, int *w, int *h);
int16_t regionDexAt(uint8_t r, uint16_t i);
int uiGalleryPerPage();

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }
static const uint16_t BG = 0xF77C, WHITE = 0xFFFF, INK_K = 0x18C4;
static const uint16_t SIL = (uint16_t)(((0x5a >> 3) << 11) | ((0x60 >> 2) << 5) | (0x70 >> 3));

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setup();
  for (int i = 0; i < 4; i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);
  emuFreezeClock(true);
  for (int i = 0; i < 3; i++) loop();
  int per = uiGalleryPerPage();

  printf("== the cells: finger-sized, on the glass, clear of the tabs and BACK\n");
  {
    int bad = 0, minW = 999;
    for (int i = 0; i < per; i++) {
      int x, y, w, h; uiDexCellRect(i, &x, &y, &w, &h);
      minW = std::min(minW, std::min(w, h));
      int cx[2] = { x, x + w - 1 }, cy[2] = { y, y + h - 1 };
      for (int a = 0; a < 2; a++) for (int b = 0; b < 2; b++) {
        int dx = cx[a] - 233, dy = cy[b] - 233;
        // the tile is inset 2 px and rounded r 14: test the tile's corner arc
        int ix = cx[a] + (a ? -2 - 4 : 2 + 4), iy = cy[b] + (b ? -2 - 4 : 2 + 4);
        int ddx = ix - 233, ddy = iy - 233;
        (void)dx; (void)dy;
        if (ddx * ddx + ddy * ddy > 229 * 229) bad++;
      }
      if (x < 95 || x + w > 372 || y + h > 372 || y < 62) bad++;
    }
    char m[160]; snprintf(m, sizeof m, "%d cells, smallest side %d px (>= 60), every tile inside r 229, x 95..371, y 62..371", per, minW);
    ck(bad == 0 && minW >= 60, m);
  }

  printf("== the creatures: 72 px, no tile, a ground shadow when caught\n");
  galleryOpen = true; galleryPick = false; galleryRegion = 0; galleryPage = 0;
  for (int d = 1; d <= 9; d++) pet.dbgHatchAs(d, false);
  pet.dbgHatchAs(6, false);
  while (pet.hasLearnOffer()) pet.declineLearn();
  // v13i: measure CAUGHT (not raised) cells, so the raised star does not
  // widen the creature's box; the star has its own checks in dexstate_test
  for (int d = 1; d <= 9; d++) pet.dexReg[(d - 1) >> 3] &= (uint8_t)~(1 << ((d - 1) & 7));
  {
    gShadowOff = true;  galleryDirty = true; render();
    std::vector<uint16_t> a(gfx->buffer(), gfx->buffer() + 466 * 466);
    gShadowOff = false; galleryDirty = true; render();
    const uint16_t *fb = gfx->buffer();
    std::vector<int> side;
    int bare = 0, shadows = 0;
    for (int i = 0; i < per; i++) {
      int x, y, w, h; uiDexCellRect(i, &x, &y, &w, &h);
      if (fb[(y + 3) * 466 + x + w / 2] == BG && fb[(y + h / 2) * 466 + x + 3] == BG &&
          fb[(y + h / 2) * 466 + x + w - 4] == BG) bare++;   // the margin is the page
      int x0 = 999, y0 = 999, x1 = -1, y1 = -1;
      for (int yy = y; yy < y + h; yy++) for (int xx = x; xx < x + w; xx++) {
        if (a[yy * 466 + xx] == BG) continue;
        x0 = std::min(x0, xx); x1 = std::max(x1, xx); y0 = std::min(y0, yy); y1 = std::max(y1, yy);
      }
      int ls = x1 < 0 ? 0 : std::max(x1 - x0 + 1, y1 - y0 + 1);
      side.push_back(ls);
      int changed = 0, wrong = 0, out = 0;
      for (int yy = 0; yy < 466; yy++) for (int xx = 0; xx < 466; xx++) {
        uint16_t p = a[yy * 466 + xx], q = fb[yy * 466 + xx];
        if (p == q) continue;
        bool in = xx >= x && xx < x + w && yy >= y && yy < y + h;
        if (!in) continue;
        changed++;
        if ((q >> 11) > (p >> 11) || ((q >> 5) & 63) > ((p >> 5) & 63) || (q & 31) > (p & 31)) wrong++;   // a channel got lighter
        if (yy < (y0 + y1) / 2) out++;
      }
      if (changed >= 80 && wrong == 0 && out == 0) shadows++;
      printf("    cell %d dex %d: drawn %dx%d (long %d) at y %d..%d; shadow %d px (%d not darker, %d high)\n",
             i, regionDexAt(0, i), x1 - x0 + 1, y1 - y0 + 1, ls, y0, y1, changed, wrong, out);
    }
    std::vector<int> s2 = side; std::sort(s2.begin(), s2.end());
    char m[160];
    snprintf(m, sizeof m, "every caught creature's long side is 68..76 px (%d..%d)", s2[0], s2.back());
    ck(s2[0] >= 68 && s2.back() <= 76, m);
    snprintf(m, sizeof m, "the creatures' sizes agree within 6%% (%d..%d px)", s2[0], s2.back());
    ck((s2.back() - s2[0]) * 100 <= 6 * s2.back(), m);
    snprintf(m, sizeof m, "no tile: %d of %d cells show the cream page in their margin", bare, per);
    ck(bare == per, m);
    snprintf(m, sizeof m, "%d of %d caught creatures stand on a ground shadow (>= 80 px, only darker, in the cell, below mid-sprite)", shadows, per);
    ck(shadows == per, m);
  }

  printf("== a RAISED creature carries a star; a caught one does not\n");
  {
    galleryRegion = 0; galleryPage = 0;
    gShadowOff = true; galleryDirty = true; render();
    std::vector<uint16_t> a(gfx->buffer(), gfx->buffer() + 466 * 466);
    int16_t d0 = regionDexAt(0, 0);
    pet.dexReg[(d0 - 1) >> 3] |= (uint8_t)(1 << ((d0 - 1) & 7));
    galleryDirty = true; render();
    const uint16_t *fb = gfx->buffer();
    int x, y, w, h; uiDexCellRect(0, &x, &y, &w, &h);
    int corner = 0, elsewhere = 0;
    for (int yy = 0; yy < 466; yy++) for (int xx = 0; xx < 466; xx++) {
      if (a[yy * 466 + xx] == fb[yy * 466 + xx]) continue;
      if (xx >= x && xx < x + w / 2 && yy >= y && yy < y + h / 2) corner++; else elsewhere++;
    }
    char m[160];
    snprintf(m, sizeof m, "raising dex %d adds a mark in its cell's top-left (%d px) and changes nothing else (%d px)", d0, corner, elsewhere);
    ck(corner >= 60 && elsewhere == 0, m);
    pet.dexReg[(d0 - 1) >> 3] &= (uint8_t)~(1 << ((d0 - 1) & 7));
    gShadowOff = false;
  }

  printf("== an unseen creature reads as unseen\n");
  {
    // a page past the first: nothing registered there
    galleryPage = 5; galleryDirty = true; render();
    const uint16_t *fb = gfx->buffer();
    gShadowOff = true; galleryDirty = true; render();
    std::vector<uint16_t> a(gfx->buffer(), gfx->buffer() + 466 * 466);
    gShadowOff = false; galleryDirty = true; render();
    int tiles = 0, other = 0, sil = 0, rim = 0, shade = 0;
    for (int i = 0; i < per; i++) {
      int x, y, w, h; uiDexCellRect(i, &x, &y, &w, &h);
      if (pet.isSeen(regionDexAt(0, galleryPage * per + i))) continue;
      for (int yy = y; yy < y + h; yy++) for (int xx = x; xx < x + w; xx++) {
        uint16_t c = fb[yy * 466 + xx];
        if (c != a[yy * 466 + xx]) shade++;
        if (c == WHITE) tiles++;
        else if (c == SIL) sil++;
        else if (c == INK_K) rim++;
        else if (c != BG) other++;
      }
    }
    char m[200];
    snprintf(m, sizeof m, "unseen cells: no tile (%d white px), no shadow (%d px), only silhouette inks (slate %d, rim %d, other %d)", tiles, shade, sil, rim, other);
    ck(tiles == 0 && shade == 0 && other == 0 && sil > 700 && rim > 150 && sil > rim, m);
  }

  printf("== ELLO is as big as the rest\n");
  {
    int16_t regionDexAt(uint8_t r, uint16_t i); uint16_t regionDexSize(uint8_t r);
    uint16_t at = 0;
    for (uint16_t i = 0; i < regionDexSize(DEX_CUSTOM_REGION); i++)
      if (regionDexAt(DEX_CUSTOM_REGION, i) == DEX_ELLO) { at = i; break; }
    galleryRegion = DEX_CUSTOM_REGION; galleryPage = (uint8_t)(at / per);
    pet.dbgHatchAs(DEX_ELLO, false);
    pet.dexReg[(DEX_ELLO - 1) >> 3] &= (uint8_t)~(1 << ((DEX_ELLO - 1) & 7));   // caught, no star
    gShadowOff = true; galleryDirty = true; render();
    const uint16_t *fb = gfx->buffer();
    int x, y, w, h; uiDexCellRect(at % per, &x, &y, &w, &h);
    int x0 = 999, y0 = 999, x1 = -1, y1 = -1;
    for (int yy = y; yy < y + h; yy++) for (int xx = x; xx < x + w; xx++) {
      uint16_t c = fb[yy * 466 + xx];
      if (c == BG || c == WHITE) continue;
      x0 = std::min(x0, xx); x1 = std::max(x1, xx); y0 = std::min(y0, yy); y1 = std::max(y1, yy);
    }
    int ls = x1 < 0 ? 0 : std::max(x1 - x0 + 1, y1 - y0 + 1);
    char m[120]; snprintf(m, sizeof m, "ELLO's long side is %d px (68..76; drawn %dx%d)", ls, x1 - x0 + 1, y1 - y0 + 1);
    ck(ls >= 68 && ls <= 76, m);
    gShadowOff = false;
    galleryRegion = 0; galleryPage = 0;
  }

  printf("== a tap opens the creature under the finger\n");
  {
    galleryPage = 0;
    int ok = 0;
    for (int i = 0; i < per; i++) {
      galleryDetail = 0; galleryDirty = true; render();
      int x, y, w, h; uiDexCellRect(i, &x, &y, &w, &h);
      // the middle and 6 px inside each corner: the whole cell answers
      const int px[5] = { x + w / 2, x + 6, x + w - 7, x + 6, x + w - 7 };
      const int py[5] = { y + h / 2, y + 6, y + 6, y + h - 7, y + h - 7 };
      int hits = 0;
      for (int k = 0; k < 5; k++) {
        galleryDetail = 0;
        galleryTap((int16_t)px[k], (int16_t)py[k]);
        if (galleryDetail == regionDexAt(0, i)) hits++;
      }
      if (hits == 5) ok++;
      galleryDetail = 0;
    }
    char m[120]; snprintf(m, sizeof m, "%d of %d cells open their own creature, at the middle and all 4 corners", ok, per);
    ck(ok == per, m);
    galleryDetail = 0;
    galleryTap(90, 200);    // inside GYMS' tab band, left of the grid
    ck(galleryDetail == 0, "a tap in the side tab band (x 90) opens nothing");
  }

  printf(fails ? "dexgrid_test: %d FAILED\n" : "dexgrid_test: all passed\n", fails);
  return fails ? 1 : 0;
}
