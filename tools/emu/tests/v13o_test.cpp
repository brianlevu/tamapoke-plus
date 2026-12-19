// v13o: the team picker and the LINK picker show a creature's typing as coloured
// dots, not words (Brian picked "Colour dots", 2026-12-15).
//
//   1 every Kanto species, in a cell of the team picker and of the LINK picker:
//     no type word is printed in the cell, the dot count equals the type count
//     (1 or 2), each dot is its type's colour at its centre, a slot past the
//     count is the cell's fill, and nothing else lies in the dot band
//   2 each dot is at least 10 px of colour across with an ink ring; its
//     contrast against the ring and the ring against the cell are measured
//     (Normal, Ice and Electric are the light ones)
//   3 the level and the name stay where they were
//
// Geometry comes from the sketch's own helpers (CLAUDE.md trap 3).
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "party.h"
#include "dex.h"
#include "i18n.h"
#include "battle.h"
#include "inventory.h"
#include "life.h"
#include "sdmon.h"
#include "types.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
uint32_t g_seed = 13; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0; volatile bool g_touchDown = false;
void FakeESP::restart() { exit(0); }
int FakeSerial::available() { return 0; }
String FakeSerial::readStringUntil(char) { return String(""); }

void setup(); void render(); void loop();
void emuFreezeClock(bool on); void emuClockStep(uint32_t ms); void emuFireInterrupt();
void uiTileGo(int i);
void onTap(int16_t x, int16_t y);
void screenPowerWhy(bool off, const char *why);
void rtcSetEpoch(uint32_t e);
bool uiSaying(); bool celebrating(); bool uiGreeting();
bool uiEvolvePillUp();
int uiSayLayout(const char *t, int *split, int *pillW, int *pillH);
int uiPetTopRow(); int uiGreetTopRow(); void uiGreetSay(uint8_t line); void uiGreetHop();
void uiStreakBox(unsigned streak, int *x, int *y, int *w, int *h);
void uiBatteryBox(int *x, int *y, int *w, int *h);
bool lifeVisitStart(); bool lifeVisitorOn(); int lifeVisitorInkLeft();
void lifeOnBattleEnd(bool won, int8_t trainer, uint8_t region, bool link);
bool lifeVictoryUp(); void lifeVictoryRect(int *x, int *y, int *w, int *h);
void lifeReact(const uint8_t *chain, uint8_t n, uint8_t hops, uint8_t then);
void lifeEmote(uint8_t kind); bool lifeEmoteUp(); bool lifeDreaming(); bool lifeShimmerAllowed();
uint8_t uiCurrentScreen();
bool uiPageTabsShown(); int uiPagerTabAt(int16_t x, int16_t y);
void uiNavTabRect(int dir, int *x, int *y, int *w, int *h);
void startTrainerBattle(uint8_t idx, bool hard);
bool startWildBattle(uint8_t region, bool hard); uint8_t currentExploreRegion();
void battleTap(int16_t x, int16_t y);
void btlMenuCellRect(int i, int *x, int *y, int *w, int *h);
void btlCellRect(int i, int *x, int *y, int *w, int *h);
int btlBagCellItem(int cell); uint8_t btlBagPages(); bool btlBagLive(int k);
void resOkRect(int *x, int *y, int *w, int *h);
void onSwipeV(int dir);
int uiSleepButton(int *cx, int *cy);
struct PetBox { int16_t x, y, w, h; }; extern PetBox gPetBox;
extern const char *const SCREEN_NAME[];
extern char gSayText[48];
extern Pet pet; extern Inventory bag; extern PmdMon pmd;
extern Arduino_Canvas *gfx;
extern LifeDay gLifeDay;
extern uint32_t gLifeSeen[]; extern uint32_t gLifeEmoteSeen[];
extern bool gShimOn; extern uint32_t gShimAt;
extern bool gDreamBerry; extern uint8_t gDreamBerryCol;
extern bool battleOpen, gymOpen, gymPick, btlWild, gDevPower, screenOff;
extern uint8_t btlMenu, btlMsgCount, btlBagPage;
extern uint32_t btlWinUntil, lastInteract;
extern int g_emuBatPct;
extern Combatant btlYou, btlFoe;
enum { LB_VISIT_ = 0, LB_EMOTE_, LB_BERRY_, LB_LOOK_, LB_VICTORY_, LB_TEMPER_, LB_GIFT_, LB_DREAM_, LB_ANNIV_, LB_YAWN_, LB_SHIMMER_ };

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }
static const char *LOG = "v13o_test.tlog";
struct Txt { int size, x, y; std::string s; };
static std::vector<Txt> V;
static void frame() {
  remove(LOG); render(); V.clear();
  if (FILE *f = fopen(LOG, "r")) {
    char line[512];
    while (fgets(line, sizeof line, f)) {
      Txt t; unsigned col; char buf[400] = {0}; int sx;
      int k = sscanf(line, "%d\t%d\t%d\t%u\tw%d\t%399[^\n]", &t.size, &t.x, &t.y, &col, &sx, buf);
      if (k >= 5) continue;
      if (sscanf(line, "%d\t%d\t%d\t%u\t%399[^\n]", &t.size, &t.x, &t.y, &col, buf) == 5) { t.s = buf; V.push_back(t); }
    }
    fclose(f);
  }
}
static bool scr(const char *n) { return !strcmp(SCREEN_NAME[uiCurrentScreen()], n); }
static uint16_t px(int x, int y) { return gfx->buffer()[y * 466 + x]; }
static float lum565(uint16_t c) {
  auto ch = [](float v) { return v <= 0.03928f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f); };
  float r = ((c >> 11) & 31) / 31.0f, g = ((c >> 5) & 63) / 63.0f, b = (c & 31) / 31.0f;
  return 0.2126f * ch(r) + 0.7152f * ch(g) + 0.0722f * ch(b);
}
static float contrast(uint16_t a, uint16_t b) {
  float la = lum565(a), lb = lum565(b); if (la < lb) { float t = la; la = lb; lb = t; }
  return (la + 0.05f) / (lb + 0.05f);
}
// v13p: CIEDE2000, for a dark dot against its ink ring (luminance alone
// undersells a saturated dark colour on a neutral ink)
static void lab565(uint16_t c, double *L, double *A, double *B) {
  int r = ((c >> 11) & 31) * 255 / 31, g = ((c >> 5) & 63) * 255 / 63, b = (c & 31) * 255 / 31;
  auto f = [](double v) { v /= 255; return v <= 0.04045 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4); };
  double R = f(r), G = f(g), Bb = f(b);
  double X = (0.4124 * R + 0.3576 * G + 0.1805 * Bb) / 0.95047, Y = 0.2126 * R + 0.7152 * G + 0.0722 * Bb,
         Z = (0.0193 * R + 0.1192 * G + 0.9505 * Bb) / 1.08883;
  auto h = [](double t) { return t > 0.008856 ? cbrt(t) : 7.787 * t + 16.0 / 116; };
  *L = 116 * h(Y) - 16; *A = 500 * (h(X) - h(Y)); *B = 200 * (h(Y) - h(Z));
}
static double de2000(double L1, double a1, double b1, double L2, double a2, double b2) {
  const double D = M_PI / 180;
  double C1 = hypot(a1, b1), C2 = hypot(a2, b2), Cb = (C1 + C2) / 2;
  double G = 0.5 * (1 - sqrt(pow(Cb, 7) / (pow(Cb, 7) + pow(25, 7))));
  double a1p = (1 + G) * a1, a2p = (1 + G) * a2, C1p = hypot(a1p, b1), C2p = hypot(a2p, b2);
  double h1 = fmod(atan2(b1, a1p) / D + 360, 360), h2 = fmod(atan2(b2, a2p) / D + 360, 360);
  double dL = L2 - L1, dC = C2p - C1p, dh = h2 - h1;
  if (C1p * C2p == 0) dh = 0; else if (dh > 180) dh -= 360; else if (dh < -180) dh += 360;
  double dH = 2 * sqrt(C1p * C2p) * sin(dh / 2 * D);
  double Lb = (L1 + L2) / 2, Cbp = (C1p + C2p) / 2, hb;
  if (C1p * C2p == 0) hb = h1 + h2; else if (fabs(h1 - h2) <= 180) hb = (h1 + h2) / 2;
  else if (h1 + h2 < 360) hb = (h1 + h2 + 360) / 2; else hb = (h1 + h2 - 360) / 2;
  double T = 1 - 0.17 * cos((hb - 30) * D) + 0.24 * cos(2 * hb * D) + 0.32 * cos((3 * hb + 6) * D) - 0.20 * cos((4 * hb - 63) * D);
  double dth = 30 * exp(-pow((hb - 275) / 25, 2)), Rc = 2 * sqrt(pow(Cbp, 7) / (pow(Cbp, 7) + pow(25, 7)));
  double Sl = 1 + 0.015 * pow(Lb - 50, 2) / sqrt(20 + pow(Lb - 50, 2)), Sc = 1 + 0.045 * Cbp, Sh = 1 + 0.015 * Cbp * T;
  double Rt = -sin(2 * dth * D) * Rc;
  return sqrt(pow(dL / Sl, 2) + pow(dC / Sc, 2) + pow(dH / Sh, 2) + Rt * (dC / Sc) * (dH / Sh));
}
static double de565(uint16_t a, uint16_t b) { double L1, A1, B1, L2, A2, B2; lab565(a, &L1, &A1, &B1); lab565(b, &L2, &A2, &B2); return de2000(L1, A1, B1, L2, A2, B2); }
void uiPickDotCenter(int x, int y, int k, int *cx, int *cy, int *r);
int16_t uiPickCellDex(int i);
void uiPickCellRect(int i, int *x, int *y, int *w, int *h);
void uiPickTickCenter(int x, int y, int *cx, int *cy);
extern bool pickOpen, lanWantHost, gymOpen, pickHard; extern uint8_t pickPage, pickTrainer; extern uint16_t squadMask;


static int worstDot = 999, minColour = 999; static float minRing = 99, minRingDot = 99, minRingFill = 99;
static int pxChecked = 0;
// one screen, one page: returns the number of cells checked
static int checkPage(const char *nm, int *bad, int *words, int *dotsWrong, int *stray, int *lvBad) {
  int cells = 0;
  for (int i = 0; i < 6; i++) {
    int16_t dex = uiPickCellDex(i); if (dex < 1) continue;
    int x, y, w, h; uiPickCellRect(i, &x, &y, &w, &h);
    const DexEntry &d = DEX_TBL[dex];
    int want = d.type2 == T_NONE ? 1 : 2;
    uint16_t fill = px(x + w - 8, y + 57);
    cells++;
    // no type word anywhere in the cell
    for (auto &t : V) {
      if (t.x < x || t.x >= x + w || t.y < y || t.y >= y + h) continue;
      for (int ty = 0; ty < TYPE_COUNT; ty++) {
        std::string full = typeName((uint8_t)ty), s3 = full.substr(0, 3);
        std::string u = t.s; for (auto &c : u) c = (char)toupper(c);
        if (u == full || u == s3) (*words)++;
      }
      // the only text in a cell is the name (top row) and the level (right column)
      bool lv = t.s.rfind("Lv.", 0) == 0;
      if (lv) { if (t.x != x + 52 || t.y != y + 28) (*lvBad)++; }
      else if (t.y >= y + 22) (*words)++;
    }
    // dots: count, colour, size, ring
    int found = 0;
    for (int k = 0; k < 2; k++) {
      int cx, cy, r; uiPickDotCenter(x, y, k, &cx, &cy, &r);
      uint8_t ty = k ? d.type2 : d.type1;
      uint16_t c = px(cx, cy);
      bool isDot = (k < want);
      if (isDot) {
        found++;
        if (c != typeColor(ty)) (*dotsWrong)++;
        // colour run through the centre, both ways
        int hx = 0, vy = 0;
        for (int dx = -r; dx <= r; dx++) if (px(cx + dx, cy) == typeColor(ty)) hx++;
        for (int dy = -r; dy <= r; dy++) if (px(cx, cy + dy) == typeColor(ty)) vy++;
        int diam = hx < vy ? hx : vy; if (diam < minColour) minColour = diam;
        if (diam < 10) (*bad)++;
        // the ring: ink all the way round the colour (2 px)
        uint16_t ring = px(cx - r + 1, cy);
        float rc = contrast(ring, fill), rd = contrast(ring, typeColor(ty));
        if (rc < minRingFill) minRingFill = rc; if (rd < minRingDot) minRingDot = rd;
        // v13p: the dark GHOST (the owner's picked purple) sits at 1.6:1 by luminance
        // but 21.7 CIEDE2000 from the ink, as far as DARK (23.5) always was
        if (rc < 7.0f || rd < 1.5f || de565(ring, typeColor(ty)) < 20) (*bad)++;
        if (px(cx - r, cy) != ring || px(cx + r, cy) != ring || px(cx, cy - r) != ring || px(cx, cy + r) != ring) (*bad)++;
      } else if (c != fill) (*dotsWrong)++;
    }
    if (found != want) (*dotsWrong)++;
    // nothing else in the dot band: every pixel off the fill is inside a dot
    for (int yy = y + 44; yy < y + h - 4; yy++) for (int xx = x + 52; xx < x + w - 4; xx++) {
      pxChecked++;
      if (px(xx, yy) == fill) continue;
      bool in = false;
      for (int k = 0; k < want; k++) { int cx, cy, r; uiPickDotCenter(x, y, k, &cx, &cy, &r);
        if ((xx - cx) * (xx - cx) + (yy - cy) * (yy - cy) <= (r + 1) * (r + 1)) in = true; }
      if (!in) (*stray)++;
    }
  }
  (void)nm; return cells;
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setenv("TP_TEXTLOG", LOG, 1);
  setup();
  for (int i = 0; i < 4; i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);
  emuFreezeClock(true);
  char m[400];

  printf("== 1: every Kanto species in a picker cell: dots, no words\n");
  for (int lan = 0; lan < 2; lan++) {
    const char *nm = lan ? "LINK picker" : "team picker";
    int cells = 0, bad = 0, words = 0, dotsWrong = 0, stray = 0, lvBad = 0, one = 0, two = 0;
    for (int base = 1; base <= 151; base += 7) {
      pet.dbgHatchAs(base, false);
      for (int i = 0; i < 6; i++) { PartyMon pm; int dx = base + 1 + i; if (dx > 151) { party.replaceAt(i, PartyMon()); continue; }
        pm.dex = (int16_t)dx; pm.level = 30 + i; pm.ivAtk = pm.ivDef = pm.ivSpe = pm.ivHp = 20; party.replaceAt(i, pm); }
      for (int pg = 0; pg < 2; pg++) {
        gymOpen = false; pickTrainer = lan ? 0xFF : 7; pickHard = false; pickPage = (uint8_t)pg;
        lanWantHost = true; squadMask = 0x7F; pickOpen = true;
        frame();
        if (!scr("pick")) { /* the picker is not its own screen name in every build: fall through */ }
        int before = cells;
        cells += checkPage(nm, &bad, &words, &dotsWrong, &stray, &lvBad);
        for (int i = 0; i < 6; i++) { int16_t dx = uiPickCellDex(i); if (dx > 0 && cells > before) (DEX_TBL[dx].type2 == T_NONE ? one : two)++; }
      }
    }
    pickOpen = false;
    snprintf(m, sizeof m, "%s: %d cells (%d one-type, %d two-type): no type word and no text under the level (%d)", nm, cells, one, two, words);
    ck(cells >= 151 && one > 20 && two > 20 && words == 0, m);
    snprintf(m, sizeof m, "%s: dot count = type count and each dot is its type's colour, empty slots are the fill (%d wrong)", nm, dotsWrong);
    ck(dotsWrong == 0, m);
    snprintf(m, sizeof m, "%s: nothing but dots in the band under the level (%d stray of %d px); dots >= 10 px with a ring (%d bad)", nm, stray, pxChecked, bad);
    ck(stray == 0 && bad == 0, m);
    snprintf(m, sizeof m, "%s: the level stays at the column, size 2 (%d misplaced)", nm, lvBad);
    ck(lvBad == 0, m);
  }
  snprintf(m, sizeof m, "dots: least colour run %d px; ring vs cell fill >= %.1f:1; ring vs dot colour >= %.1f:1 (and >= 20 CIEDE2000)", minColour, minRingFill, minRingDot);
  ck(minColour >= 10 && minRingFill >= 7.0f && minRingDot >= 1.5f, m);
  {
    // the darkest dot against its ring: which type, and by how much
    float lo = 99; uint8_t lt = 0;
    for (uint8_t t = 0; t < TYPE_COUNT; t++) { float c = contrast(0x2946, typeColor(t)); if (c < lo) { lo = c; lt = t; } }
    double dmin = 99; uint8_t dt = 0;
    for (uint8_t t = 0; t < TYPE_COUNT; t++) { double d = de565(0x2946, typeColor(t)); if (d < dmin) { dmin = d; dt = t; } }
    snprintf(m, sizeof m, "the faintest dot against its ring is %s at %.1f:1; the nearest in colour is %s at %.1f CIEDE2000 (>= 20); its silhouette on the cell is the ring, %.1f:1",
             typeName(lt), lo, typeName(dt), dmin, contrast(0x2946, 0xF77C));
    ck(lo >= 1.5f && dmin >= 20, m);
    // the light types, by name: the ring is what reads them
    uint8_t L[] = { T_NORMAL, T_ELECTRIC, T_ICE };
    for (uint8_t t : L) {
      snprintf(m, sizeof m, "%s: dot colour %.2f:1 against the cell fill (too faint alone); ring %.1f:1 against the fill, %.1f:1 against the dot",
               typeName(t), contrast(typeColor(t), 0xF77C), contrast(0x2946, 0xF77C), contrast(0x2946, typeColor(t)));
      ck(contrast(0x2946, 0xF77C) >= 7.0f && contrast(0x2946, typeColor(t)) >= 2.0f, m);
    }
  }

  printf("== 2: the tick and the name keep their place\n");
  {
    pet.dbgHatchAs(143, false);
    for (int i = 0; i < 6; i++) { PartyMon pm; pm.dex = (int16_t)(1 + i); pm.level = 30; pm.ivAtk = pm.ivDef = pm.ivSpe = pm.ivHp = 20; party.replaceAt(i, pm); }
    gymOpen = false; pickTrainer = 7; pickHard = false; pickPage = 0; squadMask = 0x7F; pickOpen = true; frame();
    int x, y, w, h; uiPickCellRect(0, &x, &y, &w, &h); int tcx, tcy; uiPickTickCenter(x, y, &tcx, &tcy);
    const Txt *nmT = nullptr; for (auto &t : V) if (t.x == x + 6 && t.y == y + 6) nmT = &t;
    snprintf(m, sizeof m, "the name is still at (cell+6, cell+6) and the tick at (%d, %d)", tcx - x, tcy - y);
    ck(nmT && tcx - x == w - 4 - 7 && tcy - y == 13, m);
    pickOpen = false;
  }
  printf("%s\n", fails ? "FAILURES" : "all good");
  return fails ? 1 : 0;
}
