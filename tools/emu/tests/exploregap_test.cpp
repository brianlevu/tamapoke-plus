// v13k (NAVSYS 2 = B): the region's starters on top, the region itself in
// the Pokedex chooser's cell between the R1 side tabs, and two battle-menu
// cells under it (this file pinned v13e's card and arrow discs before). Green
// EASY and red HARD, each of which STARTS the fight. No difficulty toggle,
// no GO. (This file was the v13 GO-to-BACK gap test; GO is gone.) On the
// rendered frame and the real tap handler:
//   - the region cell, both side tabs and both cells are where the design put them,
//     with the cells in the battle menu's own colours and size (182 x 76)
//   - the words are EASY / HARD at their cells, the region name in the card,
//     and no GO / EXPLORE / toggle text anywhere
//   - HARD shows three stars and EASY one (star-yellow pixels)
//   - tapping EASY starts an easy fight, HARD a hard one; nothing between the
//     cells and the strip answers; every cell corner is on the glass
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>
uint32_t g_seed = 0xE7A0; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0; volatile bool g_touchDown = false;
void FakeESP::restart() { exit(0); }
int FakeSerial::available() { return 0; }
String FakeSerial::readStringUntil(char) { return String(""); }
void setup(); void render(); void loop(); void onTap(int16_t x, int16_t y);
extern Pet pet;
extern Arduino_Canvas *gfx;
extern bool exploreOpen, battleOpen;
extern uint8_t exploreRegion;

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }
static const char *LOG = "exploregap_test.tlog";

void wildCellRect(int i, int *x, int *y, int *w, int *h);
void uiNavTabRect(int dir, int *x, int *y, int *w, int *h);
extern bool exploreHard;
static uint16_t px(int x, int y) { return gfx->buffer()[y * 466 + x]; }
static bool textAt(const char *w, int x0, int y0, int x1, int y1) {
  FILE *f = fopen(LOG, "r"); bool hit = false;
  if (!f) return false;
  char line[512];
  while (fgets(line, sizeof line, f)) { int sz, x, y; unsigned c; char buf[400];
    if (sscanf(line, "%d\t%d\t%d\t%u\t%399[^\n]", &sz, &x, &y, &c, buf) == 5 && !strcmp(buf, w) && x >= x0 && x <= x1 && y >= y0 && y <= y1) hit = true; }
  fclose(f);
  return hit;
}

// The word printed in a box, letter by letter (btlPrintBold strikes each
// glyph twice, 1 px apart): the letters left to right, the second strike dropped.
static std::string wordIn(int x0, int y0, int x1, int y1) {
  FILE *f = fopen(LOG, "r"); std::vector<std::pair<int, char>> v;
  if (!f) return "";
  char line[512];
  while (fgets(line, sizeof line, f)) { int sz, x, y; unsigned c; char buf[400];
    if (sscanf(line, "%d\t%d\t%d\t%u\t%399[^\n]", &sz, &x, &y, &c, buf) == 5 && strlen(buf) == 1 && x >= x0 && x <= x1 && y >= y0 && y <= y1) v.push_back({ x, buf[0] }); }
  fclose(f);
  std::sort(v.begin(), v.end());
  std::string w; int last = -100;
  for (auto &p : v) { if (p.first - last > 1) w += p.second; last = p.first; }
  return w;
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setenv("TP_TEXTLOG", LOG, 1);
  setup();
  pet.setRegion(0);
  pet.dbgHatchAs(6, false);
  while (pet.hasLearnOffer()) pet.declineLearn();
  gRegionArt = 0xFFFF;
  exploreOpen = true; exploreRegion = 0;
  remove(LOG);
  render();
  char m[240];
  const uint16_t GREEN = 0x7E4D, RED = 0xF3C9, CREAM = 0xF77C, INK = 0x2946, STAR = 0xFEC8;
  int ex, ey, ew, eh, hx, hy, hw, hh;
  wildCellRect(0, &ex, &ey, &ew, &eh); wildCellRect(1, &hx, &hy, &hw, &hh);
  snprintf(m, sizeof m, "cells %dx%d at y %d and %dx%d, 8 px apart (the battle menu's 182 x 76)", ew, eh, ey, hw, hh);
  ck(ew == 182 && eh == 76 && hw == 182 && hh == 76 && ey == 290 && hx - (ex + ew) == 8, m);
  snprintf(m, sizeof m, "EASY is green (%04X), HARD red-orange (%04X) at their middles", px(ex + 20, ey + eh / 2), px(hx + 20, hy + hh / 2));
  ck(px(ex + 20, ey + eh / 2) == GREEN && px(hx + 20, hy + hh / 2) == RED, m);
  int s1 = 0, s3 = 0;
  for (int y = ey; y < ey + eh; y++) for (int x = 0; x < 466; x++) if (px(x, y) == STAR) (x < 233 ? s1 : s3)++;
  snprintf(m, sizeof m, "stars: EASY %d px, HARD %d px (three of them, > 1.5x)", s1, s3);
  ck(s1 > 50 && s3 * 2 > s1 * 3, m);
  std::string we = wordIn(ex, ey, ex + ew, ey + eh), wh = wordIn(hx, hy, hx + hw, hy + hh);
  snprintf(m, sizeof m, "the cells say \"%s\" and \"%s\" (want EASY, HARD)", we.c_str(), wh.c_str());
  ck(we == "EASY" && wh == "HARD", m);
  ck(textAt("KANTO", 100, 202, 366, 264), "the region name is in the cell between the tabs (y 202..264)");
  ck(!textAt("GO", 0, 0, 466, 466) && !textAt("EXPLORE", 0, 0, 466, 466), "no GO, no EXPLORE button, no toggle");
  {
    int tx, ty, tw, th, ux, uy, uw, uh;
    // the drawn tab sits inside the hit rect; sample its middle and its rim
    uiNavTabRect(-1, &tx, &ty, &tw, &th); uiNavTabRect(1, &ux, &uy, &uw, &uh);
    int ok = 0;
    for (int x = 0; x < 466; x++) { if (px(x, 233) == INK && (x < 100 || x > 366)) ok++; }
    ck(px(62, 260) == CREAM && px(404, 260) == CREAM && ok >= 4, "both side tabs are drawn (cream, ink rim) at the rim");
    ck(px(110, 214) == 0xFFFF && px(100, 233) == INK, "the region cell is the chooser's: white, ink rim, from x 100");
  }
  // the taps
  battleOpen = false; exploreOpen = true; exploreRegion = 0;
  onTap((int16_t)(ex + ew / 2), (int16_t)(ey + eh / 2));
  bool easy = battleOpen && !exploreHard;
  battleOpen = false; exploreOpen = true; exploreRegion = 0;
  onTap((int16_t)(hx + hw / 2), (int16_t)(hy + hh / 2));
  bool hard = battleOpen && exploreHard;
  int stray = 0;
  for (int y = 380; y < 404; y += 6) for (int x = 60; x < 406; x += 12) {
    battleOpen = false; exploreOpen = true; exploreRegion = 0;
    onTap((int16_t)x, (int16_t)y);
    if (battleOpen) stray++;
  }
  battleOpen = false;
  snprintf(m, sizeof m, "EASY starts an easy fight (%d), HARD a hard one (%d); %d taps below the cells start one", easy, hard, stray);
  ck(easy && hard && stray == 0, m);
  int far = 0;
  for (int i = 0; i < 2; i++) { int x, y, w, h; wildCellRect(i, &x, &y, &w, &h);
    for (int cx : { x, x + w - 1 }) for (int cy : { y, y + h - 1 }) { int dx = cx - 233, dy = cy - 233; if (dx * dx + dy * dy > 229 * 229) far++; } }
  ck(far == 0, "every cell corner is on the glass (r <= 229)");
  printf(fails ? "exploregap_test: %d FAILED\n" : "exploregap_test: all passed\n", fails);
  return fails ? 1 : 0;
}
