// v13p: the design review's 8 fixes (Brian picked "Top 3 plus small ones",
// 2026-12-15).
//
//   1 side tabs are ARROWS only; every tabbed screen's bar says where you are,
//     its word and the page ("BOX 1/3"); a screen with one page shows no tabs
//     and no n/N
//
// Geometry and words come from the sketch's own helpers (CLAUDE.md trap 3).
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "party.h"
#include "dex.h"
#include "i18n.h"
#include "battle.h"
#include "inventory.h"
#include "items.h"
#include "life.h"
#include "sdmon.h"
#include "types.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <functional>
#include <map>
#include <algorithm>
#include <set>
uint32_t g_seed = 13; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0; volatile bool g_touchDown = false;
void FakeESP::restart() { exit(0); }
int FakeSerial::available() { return 0; }
String FakeSerial::readStringUntil(char) { return String(""); }

void setup(); void render(); void loop();
void emuFreezeClock(bool on); void emuClockStep(uint32_t ms);
void uiTileGo(int i);
void onTap(int16_t x, int16_t y);
void screenPowerWhy(bool off, const char *why);
void rtcSetEpoch(uint32_t e);
bool celebrating();
uint8_t uiCurrentScreen(); int uiTileIndex();
bool uiPageTabsShown();
void uiNavTabRect(int dir, int *x, int *y, int *w, int *h);
void uiNavTabDrawnRect(int dir, int *x, int *y, int *w, int *h);
bool uiTabPos(int *pos, int *n); const char *uiTabPageText(); const char *uiTabBarName(const char *word);
void startTrainerBattle(uint8_t idx, bool hard);
bool startWildBattle(uint8_t region, bool hard); uint8_t currentExploreRegion();
int btlBagCellItem(int cell); uint8_t btlBagPages(); bool btlBagLive(int k); uint8_t btlBagUsable();
uint8_t martPages();
int uiNavStripTop(); int homeSceneShown();
bool lifeVisitStart(); void lifeVisitorClear(); void lifeVisitorLeave(); void uiCareLabelPlateRect(int i, int *x, int *y, int *w, int *h);
int lifeVisitorLift(); void lifeVisitorInkDrawn(int *x, int *y, int *w, int *h);
bool lifeVictoryUp(); void lifeVictoryRect(int *x, int *y, int *w, int *h); void lifeVictoryCentre(int *cx, int *cy); int lifeVictoryRingR(); int uiHomeTrayTop();
void lifeOnBattleEnd(bool won, int8_t trainer, uint8_t region, bool link); bool lifeVisitorOn(); uint16_t uiBadgeHaloDeep();
void uiCareLabelRect(int i, const char *label, int *x, int *y, int *w, int *h);
void uiStreakBox(unsigned streak, int *x, int *y, int *w, int *h); void uiBatteryBox(int *x, int *y, int *w, int *h);
int uiPlateRowInset(int w, int h, int yy); void uiBatteryPlateRect(int *x, int *y, int *w, int *h);
int uiHeaderTitleFit(int len, int *shown, int *x, int *y);
void uiMenuMarkRect(int *x, int *y, int *w, int *h);
void btlCellRect(int i, int *x, int *y, int *w, int *h);
void uiPickDotCenter(int x, int y, int k, int *cx, int *cy, int *r); int16_t uiPickCellDex(int i);
struct PetBox { int16_t x, y, w, h; }; extern PetBox gPetBox;
extern const char *const SCREEN_NAME[];
extern Pet pet; extern Inventory bag; extern PmdMon pmd;
extern Arduino_Canvas *gfx;
extern LifeDay gLifeDay;
extern bool battleOpen, gymOpen, gymPick, btlWild, gDevPower, screenOff;
extern bool playerOpen, partyOpen, boxOpen, galleryOpen, galleryPick, martOpen, exploreOpen, pickOpen, lanWantHost, pickHard;
extern uint8_t btlMenu, btlMsgCount, btlBagPage, playerPage, boxPage, galleryPage, martPage, pickPage, pickTrainer, gymRegion, rpickPage, galleryRegion;
extern uint8_t galleryDetail;
extern uint16_t squadMask;
extern uint32_t lastInteract;
extern int g_emuBatPct;

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }
static const char *LOG = "v13p_test.tlog";
struct Txt { int size, x, y; std::string s; unsigned col; };
static std::vector<Txt> V;
static void frame() {
  remove(LOG); render(); V.clear();
  if (FILE *f = fopen(LOG, "r")) {
    char line[512];
    while (fgets(line, sizeof line, f)) {
      Txt t; char buf[400] = {0}; int sx;
      int k = sscanf(line, "%d\t%d\t%d\t%u\tw%d\t%399[^\n]", &t.size, &t.x, &t.y, &t.col, &sx, buf);
      if (k >= 6) { t.s = buf; t.size = -t.size; V.push_back(t); continue; }   // squeezed: size negated
      if (sscanf(line, "%d\t%d\t%d\t%u\t%399[^\n]", &t.size, &t.x, &t.y, &t.col, buf) == 5) { t.s = buf; V.push_back(t); }
    }
    fclose(f);
  }
}
static bool scr(const char *n) { return !strcmp(SCREEN_NAME[uiCurrentScreen()], n); }
static uint16_t px(int x, int y) { return gfx->buffer()[y * 466 + x]; }
static const uint32_t DAY = 1764979200u;
static void setClockAt(uint32_t e) { rtcSetEpoch(e); pet.setClock(e); }
static void wait(int ms) { emuClockStep((uint32_t)ms); }
static void step(int ms) { emuClockStep((uint32_t)ms); loop(); render(); }
static void careUp() { pet.fullness = pet.joy = pet.energy = pet.hygiene = 85; pet.poops = 0; pet.careMistakes = 0; }
static void awakeDay(uint32_t epoch) {
  if (pet.sleeping) pet.toggleLight();
  pet.sleepAuto = SLEEP_NONE;
  careUp();
  setClockAt(epoch);
  if (screenOff) screenPowerWhy(false, "touch");
  lastInteract = millis();
  for (int i = 0; i < 30; i++) step(200);
}
static void hatch(int dex) {
  pet.dbgHatchAs(dex, false);
  for (int i = 0; i < 3; i++) { loop(); while (pet.hasLearnOffer()) pet.declineLearn(); }
  for (int i = 0; i < 40 && celebrating(); i++) { wait(250); loop(); }
}
static float lum565(uint16_t c) {
  auto ch = [](float v) { return v <= 0.03928f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f); };
  float r = ((c >> 11) & 31) / 31.0f, g = ((c >> 5) & 63) / 63.0f, b = (c & 31) / 31.0f;
  return 0.2126f * ch(r) + 0.7152f * ch(g) + 0.0722f * ch(b);
}
static float contrast(uint16_t a, uint16_t b) {
  float la = lum565(a), lb = lum565(b); if (la < lb) { float t = la; la = lb; lb = t; }
  return (la + 0.05f) / (lb + 0.05f);
}
static void closeAll() {
  playerOpen = partyOpen = boxOpen = galleryOpen = galleryPick = martOpen = exploreOpen = pickOpen = false;
  gymOpen = gymPick = false; battleOpen = false; btlMenu = 0;
}

// ---- 1: the side tabs ----
static const uint16_t INK = 0x2946;   // UI_INK
// strings printed inside either drawn tab
static int tabText() {
  int n = 0;
  for (int d = -1; d <= 1; d += 2) { int x, y, w, h; uiNavTabDrawnRect(d, &x, &y, &w, &h);
    for (auto &t : V) { int sz = t.size < 0 ? -t.size : t.size;
      if (t.x < x + w && t.x + (int)t.s.size() * 6 * sz > x && t.y < y + h && t.y + 7 * sz > y) n++; } }
  return n;
}
// the arrow: ink pixels inside the tab's rim (2 px in), and their vertical centre
static int arrowInk(int d, double *cy) {
  int x, y, w, h; uiNavTabDrawnRect(d, &x, &y, &w, &h);
  long n = 0; double sy = 0;
  for (int yy = y + 3; yy < y + h - 3; yy++) for (int xx = x + 3; xx < x + w - 3; xx++)
    if (px(xx, yy) == INK) { n++; sy += yy; }
  if (cy) *cy = n ? sy / n : 0;
  return (int)n;
}
// the words printed on the frame, bold glyph-by-glyph prints joined back up
// (btlPrintBold prints each letter twice, 1 px apart)
static std::vector<std::string> joinedLines(int y0, int y1) {
  std::map<int, std::vector<const Txt *>> rows;
  for (auto &t : V) if (t.y > y0 && t.y < y1) rows[t.y].push_back(&t);
  std::vector<std::string> out;
  for (auto &r : rows) {
    auto v = r.second; std::sort(v.begin(), v.end(), [](const Txt *a, const Txt *b) { return a->x < b->x; });
    std::string line; int lastX = -100, lastEnd = -100;
    for (auto *t : v) {
      int sz = t->size < 0 ? -t->size : t->size;
      if (t->s.size() == 1 && t->x == lastX + 1) continue;          // the bold twin
      if (!line.empty() && t->x > lastEnd + 3) line += ' ';
      line += t->s; lastX = t->x; lastEnd = t->x + (int)t->s.size() * 6 * sz;
    }
    out.push_back(line);
  }
  return out;
}
static bool barSays(const std::string &want) { for (auto &t : V) if (t.y >= 400 && t.s == want) return true; return false; }
static bool barHasSlash() { for (auto &t : V) if (t.y >= 400 && t.s.find('/') != std::string::npos) return true; return false; }


// ---- 4: type colours (CIEDE2000, Sharma 2005; checked on its published pairs below) ----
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
// the dot centred near (cx, cy) in colour col: its radius and its ink ring, walking right
static void ringAt(int cx, int cy, uint16_t col, int *colPx, int *inkPx) {
  int x = cx; *colPx = *inkPx = 0;
  while (x < 465 && px(x, cy) == col) { (*colPx)++; x++; }
  while (x < 465 && px(x, cy) == INK) { (*inkPx)++; x++; }
}
// the centroid of colour col inside a rect
static bool findDot(int x0, int y0, int w, int h, uint16_t col, int *cx, int *cy) {
  long n = 0, sx = 0, sy = 0;
  for (int y = y0; y < y0 + h; y++) for (int x = x0; x < x0 + w; x++) if (px(x, y) == col) { n++; sx += x; sy += y; }
  if (n < 20) return false;
  *cx = (int)lround((double)sx / n); *cy = (int)lround((double)sy / n); return true;
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setenv("TP_TEXTLOG", LOG, 1);
  setup();
  for (int i = 0; i < 4; i++) render();
  char m[400];
  int T_ME = -1, T_PARTY = -1, T_WILD = -1, T_MART = -1, T_GYM = -1, T_DEX = -1, T_PETTILE = -1;

  printf("== 1: side tabs are arrows; the bar says where you are\n");
  {
    // the first-boot region chooser first (a legacy save sits on it)
    pet.dbgLegacyFirstBoot();
    for (int i = 0; i < 3; i++) { loop(); render(); }
    rpickPage = 0; frame();
    {
      double c0, c1; int a0 = arrowInk(-1, &c0), a1 = arrowInk(1, &c1);
      int x, y, w, h; uiNavTabDrawnRect(-1, &x, &y, &w, &h);
      bool pg = false; for (auto &t : V) if (t.y >= 400 && t.s == uiTabPageText()) pg = true;
      snprintf(m, sizeof m, "first-boot region chooser (%s): arrows (%d, %d ink px, centred at y %.1f / %.1f, tab middle %d), no tab text (%d), the page %s at the bottom",
               SCREEN_NAME[uiCurrentScreen()], a0, a1, c0, c1, y + h / 2, tabText(), uiTabPageText());
      ck(scr("region") && a0 > 100 && a1 > 100 && fabs(c0 - (y + h / 2.0)) < 2.5 && tabText() == 0 && !strcmp(uiTabPageText(), "1/3") && pg, m);
    }
    pet.chooseStarter(4);
    hatch(6); awakeDay(DAY + 14 * 3600);
    emuFreezeClock(true);
    // a full party: the pickers have 7 candidates (2 pages)
    for (int i = 0; i < PARTY_SLOTS; i++) { PartyMon pm; pm.dex = (int16_t)(9 + i * 20); pm.level = 40;
      pm.ivAtk = pm.ivDef = pm.ivSpe = pm.ivHp = 20; party.replaceAt(i, pm); }
    bag.clear();
    for (int k = 1; k < ITEM_COUNT; k++) if (itemUsableInBattle((ItemKey)k) && !itemIsBall((ItemKey)k)) bag.add((ItemKey)k, 2);
    bag.add(IT_POKEBALL, 3);
    for (int i = 0; i < 7; i++) { closeAll(); uiTileGo(i); wait(400);
      if (scr("player")) T_ME = i; else if (scr("party")) T_PARTY = i; else if (scr("explore")) T_WILD = i;
      else if (scr("mart")) T_MART = i; else if (scr("gympick")) T_GYM = i; else if (scr("dexpick")) T_DEX = i;
      else if (scr("main")) T_PETTILE = i; }
    struct S { const char *nm; std::string word; std::function<void()> open; };
    std::vector<S> list = {
      { "box", T(S_BOX_BTN), [&] { uiTileGo(T_PARTY); wait(400); partyOpen = true; boxOpen = true; boxPage = 0; } },
      { "ME", T(S_TAB_ME), [&] { uiTileGo(T_ME); wait(400); playerOpen = true; playerPage = 0; } },
      { "ME medals", T(S_TAB_ME), [&] { uiTileGo(T_ME); wait(400); playerOpen = true; playerPage = 7; } },
      { "gym ladder", "", [&] { uiTileGo(T_GYM); wait(400); gymOpen = true; gymPick = false; gymRegion = 1; } },
      { "dex chooser", T(S_TAB_DEX), [&] { uiTileGo(T_DEX); wait(400); galleryOpen = true; galleryPick = true; rpickPage = 0; } },
      { "dex grid", T(S_TAB_DEX), [&] { uiTileGo(T_DEX); wait(400); galleryOpen = true; galleryPick = false; galleryRegion = 0; galleryPage = 0; galleryDetail = 0; } },
      { "Mart", "", [&] { uiTileGo(T_MART); wait(400); martOpen = true; martPage = 0; } },
      { "WILD", "", [&] { uiTileGo(T_WILD); wait(400); exploreOpen = true; } },
      { "team picker", T(S_PICK_TEAM), [&] { uiTileGo(T_GYM); wait(400); gymOpen = false; pickTrainer = 7; pickHard = false; pickPage = 0; squadMask = 0x3F; pickOpen = true; } },
      { "LINK picker", T(S_PICK_TEAM), [&] { uiTileGo(T_GYM); wait(400); gymOpen = false; pickTrainer = 0xFF; lanWantHost = true; pickHard = false; pickPage = 0; squadMask = 0x3F; pickOpen = true; } },
      { "battle bag", T(S_BAG), [&] { uiTileGo(T_WILD); wait(400); startWildBattle(currentExploreRegion(), false); btlMsgCount = 0; btlMenu = 3; btlBagPage = 0; } },
    };
    int okN = 0;
    for (auto &sc : list) {
      closeAll(); sc.open(); wait(400); frame();
      // the screens whose word is the ring tile's own (the strip names them)
      std::string word = sc.word;
      if (word.empty()) { extern const char *uiTileTabName(int); word = uiTileTabName(uiTileIndex()); }
      int pos = -1, n = 0; bool tabs = uiTabPos(&pos, &n);
      double c0, c1; int a0 = arrowInk(-1, &c0), a1 = arrowInk(1, &c1);
      int x, y, w, h; uiNavTabDrawnRect(-1, &x, &y, &w, &h);
      std::string want = word + " " + uiTabPageText();
      char pg[16]; snprintf(pg, sizeof pg, "%d/%d", pos + 1, n);
      bool ok = tabs && n >= 2 && a0 > 100 && a1 > 100 && fabs(c0 - (y + h / 2.0)) < 2.5 && fabs(c1 - (y + h / 2.0)) < 2.5 &&
                tabText() == 0 && !strcmp(uiTabPageText(), pg) && barSays(want) && !strcmp(uiTabBarName(word.c_str()), want.c_str());
      if (ok) okN++;
      snprintf(m, sizeof m, "%s (%s): arrows %d/%d ink px centred y %.1f/%.1f (tab middle %d), %d strings in the tabs, the bar says \"%s\"",
               sc.nm, SCREEN_NAME[uiCurrentScreen()], a0, a1, c0, c1, y + h / 2, tabText(), want.c_str());
      ck(ok, m);
      // the second page reads 2/N in the bar (the right tab)
      int rx, ry, rw, rh; uiNavTabRect(1, &rx, &ry, &rw, &rh);
      onTap((int16_t)(rx + rw / 2), (int16_t)(ry + rh / 2)); wait(400); frame();
      int p2 = -1; uiTabPos(&p2, nullptr);
      char pg2[16]; snprintf(pg2, sizeof pg2, "%d/%d", (pos + 1) % n + 1, n);
      snprintf(m, sizeof m, "%s: the right tab goes to %s and the bar follows (%s)", sc.nm, pg2, (word + " " + uiTabPageText()).c_str());
      ck(!strcmp(uiTabPageText(), pg2) && barSays(word + " " + pg2) && tabText() == 0, m);
    }
    snprintf(m, sizeof m, "%d of %zu tabbed screens: arrows only, the bar carries the page", okN, list.size());
    ck(okN == (int)list.size(), m);

    // one page: no tabs, no n/N
    closeAll();
    bag.clear(); bag.add(IT_POTION, 2); bag.add(IT_SUPERPOTION, 1);
    uiTileGo(T_WILD); wait(400); startWildBattle(currentExploreRegion(), false); btlMsgCount = 0; btlMenu = 3; btlBagPage = 0;
    wait(400); frame();
    {
      double c; int a = arrowInk(-1, &c) + arrowInk(1, &c);
      snprintf(m, sizeof m, "battle bag with 2 items (%u page): no tabs (%d ink px in the tab rects), no n/N in the bar, uiTabPos false", (unsigned)btlBagPages(), a);
      ck(btlBagPages() == 1 && a == 0 && !barHasSlash() && !uiTabPos(nullptr, nullptr) && !uiTabPageText()[0], m);
    }
    closeAll();
    for (int i = 0; i < PARTY_SLOTS; i++) party.replaceAt(i, PartyMon());
    uiTileGo(T_GYM); wait(400); gymOpen = false; pickTrainer = 7; pickHard = false; pickPage = 0; squadMask = 1; pickOpen = true;
    wait(400); frame();
    {
      double c; int a = arrowInk(-1, &c) + arrowInk(1, &c);
      snprintf(m, sizeof m, "team picker with 1 creature: no tabs (%d ink px), no n/N in the bar", a);
      ck(a == 0 && !barHasSlash() && !uiTabPos(nullptr, nullptr), m);
    }
    closeAll();
  }


  printf("== 4: picker type colours, one dot everywhere\n");
  {
    // the formula first, on Sharma's published pairs (1: 2.0425, 7: 0.0, 17: 27.1492)
    double s1 = de2000(50, 2.6772, -79.7751, 50, 0, -82.7485), s27 = de2000(22.7233, 20.0904, -46.6940, 23.0331, 14.9730, -42.5619);
    double s24 = de2000(60.2574, -34.0099, 36.2677, 60.4626, -34.1751, 39.4387);
    snprintf(m, sizeof m, "CIEDE2000 on Sharma's pairs: %.4f (2.0425), %.4f (2.0373), %.4f (1.2644)", s1, s27, s24);
    ck(fabs(s1 - 2.0425) < 1e-3 && fabs(s27 - 2.0373) < 1e-3 && fabs(s24 - 1.2644) < 1e-3, m);
    double gp = de565(typeColor(T_GHOST), typeColor(T_POISON)), wf = de565(typeColor(T_WATER), typeColor(T_FLYING));
    // v13p2 moved POISON and FLYING again (the proxy's fix B): the bars are
    // GHOST/POISON >= 25 and WATER/FLYING above v13o's 13.8 (v13p2_test B
    // holds every pair against v13o)
    snprintf(m, sizeof m, "GHOST/POISON %.1f (>= 25) and WATER/FLYING %.1f (> 13.8, v13o) apart, CIEDE2000 on the RGB565 the panel shows", gp, wf);
    ck(gp >= 25 && wf > 13.8, m);
    // nothing new collides: the three moved colours keep >= 10 from every type
    double worst = 99; int wa = 0, wb = 0;
    const int moved[3] = { T_GHOST, T_POISON, T_FLYING };
    for (int a : moved) for (int b = 0; b < TYPE_COUNT; b++) if (b != a) {
      double d = de565(typeColor(a), typeColor(b)); if (d < worst) { worst = d; wa = a; wb = b; } }
    snprintf(m, sizeof m, "the three moved colours are >= 10 from every other type (nearest %.1f, %s/%s)", worst, typeName(wa), typeName(wb));
    ck(worst >= 10, m);
    // the label colour on a type chip is the one that reads better, and reads
    for (int a : moved) {
      uint16_t tx = typeColorIsLight(a) ? INK : 0xFFFF, other = typeColorIsLight(a) ? 0xFFFF : INK;
      float c1 = contrast(typeColor(a), tx), c2 = contrast(typeColor(a), other);
      snprintf(m, sizeof m, "%s chip text %s at %.2f:1 (>= 4.5, the better of the two; other %.2f)", typeName(a), typeColorIsLight(a) ? "ink" : "white", c1, c2);
      ck(c1 >= 4.5f && c1 >= c2, m);
    }
    // one dot everywhere: a TYPE_DOT_R disc with a 2 px ink ring on the moves
    // page, in a battle cell and in the picker
    int dotR; { int a, b; uiPickDotCenter(0, 0, 0, &a, &b, &dotR); }   // the sketch's TYPE_DOT_R
    struct D { const char *where; const char *scr; int cx, cy; uint16_t col; bool found; int cp, ip; };
    auto ring = [&](D d) { d.cp = d.ip = 0; if (d.found) ringAt(d.cx, d.cy, d.col, &d.cp, &d.ip); return d; };
    std::vector<D> dots;
    closeAll();
    extern bool cardOpen; extern uint8_t cardPage;
    uiTileGo(T_PETTILE); wait(400); cardOpen = true; cardPage = 2; wait(200); frame();
    { uint8_t mv = pet.moves[0]; int cx = 0, cy = 0; uint16_t c = typeColor(MOVE_TBL[mv].type);
      int ry = -1; for (auto &t : V) if (mv && t.s == moveName(mv)) { ry = t.y; break; }   // the name rides 7 px into the row
      bool f = mv && ry > 0 && findDot(70, ry + 13, 40, 30, c, &cx, &cy); dots.push_back(ring({ "moves page", SCREEN_NAME[uiCurrentScreen()], cx, cy, c, f , 0, 0 })); }
    cardOpen = false;
    startTrainerBattle(3, false); btlMsgCount = 0; btlMenu = 1; wait(200); frame();
    { int x, y, w, h; btlCellRect(0, &x, &y, &w, &h); extern Combatant btlYou;
      uint8_t mv = btlYou.moves[0]; uint16_t c = typeColor(MOVE_TBL[mv].type); int cx = 0, cy = 0;
      bool f = mv && findDot(x + 2, y + 2, w - 4, h - 4, c, &cx, &cy); dots.push_back(ring({ "battle cell", SCREEN_NAME[uiCurrentScreen()], cx, cy, c, f , 0, 0 })); }
    closeAll();
    for (int i = 0; i < PARTY_SLOTS; i++) { PartyMon pm; pm.dex = (int16_t)(i == 0 ? 92 : 16 + i); pm.level = 40; party.replaceAt(i, pm); }
    uiTileGo(T_GYM); wait(400); gymOpen = false; pickTrainer = 7; pickHard = false; pickPage = 0; squadMask = 0x3F; pickOpen = true; wait(200); frame();
    { int cx, cy, r; void uiPickCellRect(int, int *, int *, int *, int *);
      int x, y, w, h; uiPickCellRect(uiPickCellDex(0) == 92 ? 0 : 1, &x, &y, &w, &h);   // GASTLY: GHOST/POISON
      uiPickDotCenter(x, y, 0, &cx, &cy, &r);
      dots.push_back(ring({ "team picker", SCREEN_NAME[uiCurrentScreen()], cx, cy, typeColor(DEX_TBL[uiPickCellDex(uiPickCellDex(0) == 92 ? 0 : 1)].type1), true , 0, 0 })); }
    closeAll();
    for (auto &d : dots) {
      int cp = d.cp, ip = d.ip;
      snprintf(m, sizeof m, "%s [%s]: the dot at (%d,%d) is %d px of colour then a %d px ink ring (%d px centre to edge, want %d+1 with a %d px ring)",
               d.where, d.scr, d.cx, d.cy, cp, ip, cp + ip, dotR, 2);
      ck(d.found && ip == 2 && cp + ip == dotR + 1, m);
    }
  }


  printf("== 5: a gym fight's bag leaves the Poke Balls off; a wild fight keeps them\n");
  {
    closeAll();
    bag.clear();
    bag.add(IT_POKEBALL, 3); bag.add(IT_GREATBALL, 2); bag.add(IT_POTION, 2); bag.add(IT_SUPERPOTION, 1); bag.add(IT_FULLHEAL, 1);
    auto sheet = [&](int *balls, int *items, int *ballWords) {
      *balls = *items = *ballWords = 0;
      for (uint8_t p = 0; p < btlBagPages(); p++) { btlBagPage = p; frame();
        for (int c = 0; c < 4; c++) { int k = btlBagCellItem(c); if (k < 0) continue; (*items)++; if (itemIsBall((ItemKey)k)) (*balls)++; }
        for (auto &l : joinedLines(150, 400)) for (size_t at = l.find("BALL"); at != std::string::npos; at = l.find("BALL", at + 1)) (*ballWords)++; }
      btlBagPage = 0;
    };
    int b, n, w;
    uiTileGo(T_GYM); wait(400);
    startTrainerBattle(1, false); gymOpen = false; btlMsgCount = 0; btlMenu = 3; btlBagPage = 0; wait(200);
    sheet(&b, &n, &w);
    snprintf(m, sizeof m, "gym fight: %d items on the sheet (the 3 medicines), %d balls, %d ball words printed, %u page", n, b, w, (unsigned)btlBagPages());
    ck(btlWild == false && n == 3 && b == 0 && w == 0 && btlBagPages() == 1 && btlBagUsable() == 3, m);
    battleOpen = false; btlMenu = 0;
    uiTileGo(T_WILD); wait(400);
    startWildBattle(currentExploreRegion(), false); btlMsgCount = 0; btlMenu = 3; btlBagPage = 0; wait(200);
    sheet(&b, &n, &w);
    snprintf(m, sizeof m, "wild fight: %d items (all 5), %d balls on the sheet, %d ball words printed", n, b, w);
    ck(btlWild && n == 5 && b == 2 && w == 2 && btlBagUsable() == 5, m);
    battleOpen = false; btlWild = false; btlMenu = 0;
    bag.clear(); closeAll();
  }


  printf("== 8: the FINAL and FIT medals: one short word, the normal font, 6 languages\n");
  {
    void uiMedalCellRect(int i, int *x, int *y, int *w, int *h); const char *langCode(int i);
    closeAll();
    int ok = 0; std::string why;
    for (int L = 0; L < LANG_COUNT; L++) {
      setLang((Lang)L);
      uiTileGo(T_ME); wait(400); playerOpen = true; playerPage = 7; wait(200); frame();
      for (int i = 6; i < 8; i++) {
        int x, y, w, h; uiMedalCellRect(i, &x, &y, &w, &h);
        const Txt *hit = nullptr; int squeezed = 0;
        for (auto &t : V) if (t.x >= x && t.x < x + w && t.y >= y && t.y < y + h) {
          if (t.size < 0) squeezed++; if (t.s == medalName(i)) hit = &t; }
        size_t n = strlen(medalName(i));
        bool good = hit && hit->size == 2 && squeezed == 0 && n <= 6 && !strchr(medalName(i), ' ');
        if (good) ok++;
        else { char b[80]; snprintf(b, sizeof b, " [%s %d: \"%s\"%s]", langCode(L), i, medalName(i), hit ? (hit->size < 0 ? " squeezed" : "") : " not printed"); why += b; }
      }
      playerOpen = false;
    }
    setLang(LANG_EN);
    snprintf(m, sizeof m, "%d of 12 (6 languages x FINAL/FIT) print as one word of <= 6 letters at size 2, never squeezed%s", ok, why.c_str());
    ck(ok == 12, m);
    snprintf(m, sizeof m, "English reads \"%s\" and \"%s\"; the descriptions keep the phrase", medalName(6), medalName(7));
    ck(!strcmp(medalName(6), "TOP") && !strcmp(medalName(7), "FIT"), m);
    // no new string: the table stays where it was (StrId is 8-bit)
    // (v13p2 adds one, S_PICK_TEAM, for the pickers' bar; still none for the medals)
    snprintf(m, sizeof m, "STR_COUNT %d: no new StrId for the medals (%d free of 256)", (int)STR_COUNT, 256 - (int)STR_COUNT - 1);
    ck(STR_COUNT == 253, m);
    closeAll();
  }


  printf("== 6: the day streak pill: 4 rows above the title, 4 px from the battery, on the glass\n");
  {
    closeAll();
    uiTileGo(T_PETTILE); wait(400);
    int tn, tx, ty; uiHeaderTitleFit(5, &tn, &tx, &ty); const int titleTop = ty - 4;
    int worstGap = 999, worstAir = 999, clash = 0; double worstR = 0;
    for (int pc : { -1, 5, 87, 100 }) {
      g_emuBatPct = pc;
      int bx, by, bw, bh; uiBatteryPlateRect(&bx, &by, &bw, &bh);
      int gx, gy, gw, gh; uiBatteryBox(&gx, &gy, &gw, &gh);
      for (unsigned st : { 1u, 9u, 12u, 99u, 365u, 999u }) {
        int x, y, w, h; uiStreakBox(st, &x, &y, &w, &h);
        for (int row = y; row < y + h; row++) {
          int sl = x + uiPlateRowInset(w, h, row - y), sr = x + w - uiPlateRowInset(w, h, row - y);   // [sl, sr)
          for (int xx : { sl, sr - 1 }) { double r = hypot(xx + 0.5 - 233, row + 0.5 - 233); if (r > worstR) worstR = r; }
          if (row >= by && row < by + bh) {
            int bl = bx + uiPlateRowInset(bw, bh, row - by), br = bx + bw - uiPlateRowInset(bw, bh, row - by);
            int gap = sl >= br ? sl - br : bl >= sr ? bl - sr : -1;
            if (gap < worstGap) worstGap = gap;
          }
        }
        // the "%" glyphs (rows gy..gy+13) end above the pill
        if (y <= gy + 13 && x < gx + gw) clash++;
        if (titleTop - (y + h) < worstAir) worstAir = titleTop - (y + h);
      }
    }
    snprintf(m, sizeof m, "streaks 1..999, battery --/5/87/100 %%: >= %d px from the battery's drawn plate (>= 4), %d clear rows above the title plate at %d (>= 4), %d over the %% text, furthest drawn pixel r %.1f (<= 229)",
             worstGap, worstAir, titleTop, clash, worstR);
    ck(worstGap >= 4 && worstAir >= 4 && clash == 0 && worstR <= 229, m);
    // on the frame, 3 digits at 100 %: what the pill adds is exactly its plate, and rows above the title stay clear
    g_emuBatPct = 100;
    pet.streak = 0; render(); std::vector<uint16_t> a(gfx->buffer(), gfx->buffer() + 466 * 466);
    pet.streak = 365; render(); const uint16_t *b = gfx->buffer();
    int x, y, w, h; uiStreakBox(365, &x, &y, &w, &h);
    int out = 0, in = 0, lowRow = 0;
    for (int yy = 0; yy < 120; yy++) for (int xx = 0; xx < 466; xx++) if (a[yy * 466 + xx] != b[yy * 466 + xx]) {
      int ins = yy >= y && yy < y + h && xx >= x + uiPlateRowInset(w, h, yy - y) && xx < x + w - uiPlateRowInset(w, h, yy - y);
      bool box = yy >= y && yy < y + h && xx >= x && xx < x + w;   // the flame's and digits' corners poke 1-2 px past the plate's rounding, inside its box
      if (box) { in += ins; if (yy > lowRow) lowRow = yy; } else out++; }
    snprintf(m, sizeof m, "streak 365 at 100 %%: %d px change inside its drawn plate, %d outside its box; its last row %d, %d clear rows to the title at %d",
             in, out, lowRow, titleTop - lowRow - 1, titleTop);
    ck(in > 300 && out == 0 && titleTop - lowRow - 1 >= 4, m);
    g_emuBatPct = 87; pet.streak = 0;
  }


  printf("== 2: the victory-day badge sits on the ME card's gold ring\n");
  {
    closeAll();
    uiTileGo(T_PETTILE); wait(400);
    gLifeDay.flags |= LF_FIRST_VISIT;
    const uint16_t DEEP = uiBadgeHaloDeep(), CREAM = 0xF77C;
    int ringOk = 0, ringN = 0, geoBad = 0, worstGap = 999, worstTray = 999; double worstR = 0; std::string why;
    for (int dex : { 6, 25, 1, 143, 94, 131, 9, 150 }) {
      hatch(dex); awakeDay(DAY + 14 * 3600); gLifeDay.flags |= LF_FIRST_VISIT;
      lifeOnBattleEnd(true, 1, 0, false); for (int i = 0; i < 20; i++) step(200);
      if (!lifeVictoryUp() || lifeVisitorOn()) { why += " [no badge for " + std::to_string(dex) + "]"; geoBad++; continue; }
      frame();
      int cx, cy; lifeVictoryCentre(&cx, &cy); const int R = lifeVictoryRingR();
      // the ring on the frame, at its four compass points: deep, deep, then two
      // rows of the lit gold (not deep, not the cream), then the cream
      ringN++;
      bool good = true;
      const int dirs[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
      for (auto &d : dirs) {
        uint16_t o0 = px(cx + d[0] * R, cy + d[1] * R), o1 = px(cx + d[0] * (R - 1), cy + d[1] * (R - 1));
        uint16_t l0 = px(cx + d[0] * (R - 2), cy + d[1] * (R - 2)), l1 = px(cx + d[0] * (R - 3), cy + d[1] * (R - 3));
        if (o0 != DEEP || o1 != DEEP || l0 != l1 || l0 == DEEP || l0 == CREAM) good = false;
      }
      if (good) ringOk++;
      // clear of the HYG label's plate (4 px), above the tray, inside the glass
      int lx, ly, lw, lh; uiCareLabelRect(3, T(S_BAR_HYG), &lx, &ly, &lw, &lh);
      int n = (int)strlen(T(S_BAR_HYG)); int plx = lx - 6, ply = ly - 4, plw = n * 12 - 2 + 12, plh = 7 * 2 + 8;   // uiPlateText
      int gapX = plx - (cx + R + 1), gapY = ply - (cy + R + 1);
      int gap = (cy + R < ply || cy - R > ply + plh) ? 999 : gapX;   // only rows they share matter
      if (gapY > 0 && gapY > gap) gap = gapY;
      if (gap < worstGap) worstGap = gap;
      if (uiHomeTrayTop() - (cy + R) - 1 < worstTray) worstTray = uiHomeTrayTop() - (cy + R) - 1;
      for (int k = 0; k < 360; k += 15) { double r = hypot(cx + R * cos(k * M_PI / 180) - 233, cy + R * sin(k * M_PI / 180) - 233); if (r > worstR) worstR = r; }
      // the ring's left edge stays tucked 10 px into the creature's box
      if (gPetBox.w > 0 && cx > 130 && cx < 336 && cx - R != gPetBox.x + gPetBox.w - 10) { geoBad++; why += " [tuck " + std::to_string(dex) + "]"; }
    }
    snprintf(m, sizeof m, "%d of %d victory badges show the gold ring (deep 2 px outside, lit 2 px inside, the ME card's)", ringOk, ringN);
    ck(ringN >= 6 && ringOk == ringN, m);
    snprintf(m, sizeof m, "the ring: >= %d px from the HYG plate (>= 4), %d clear rows above the tray (>= 1), furthest r %.1f (<= 229), tucked 10 px into the creature%s",
             worstGap, worstTray, worstR, why.c_str());
    ck(geoBad == 0 && worstGap >= 4 && worstTray >= 1 && worstR <= 229, m);
    // what the badge adds to the frame stays inside its ring (and the glint)
    int cx, cy; lifeVictoryCentre(&cx, &cy); const int R = lifeVictoryRingR();
    render(); std::vector<uint16_t> with(gfx->buffer(), gfx->buffer() + 466 * 466);
    uint16_t wonWas = gLifeDay.wonDay; gLifeDay.wonDay = 0; render(); gLifeDay.wonDay = wonWas;
    int outside = 0, inside = 0;
    for (int y = 0; y < 466; y++) for (int x = 0; x < 466; x++) if (with[y * 466 + x] != gfx->buffer()[y * 466 + x]) {
      if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= (R + 0.5) * (R + 0.5)) inside++; else outside++; }
    snprintf(m, sizeof m, "the victory day adds %d px inside the ring and %d outside it", inside, outside);
    ck(inside > 600 && outside == 0, m);
    gLifeDay.wonDay = 0; gLifeDay.wonBadge = 0xFF;
  }


  // == 7 moved to v13p2_test section C: the visitor walks on the ground now and the HYG label fades for it


  printf("== 3: WILD and the Mart carry the scene down to the strip, darkening\n");
  {
    auto L = [](uint16_t c) { return lum565(c); };
    int okShots = 0, nShots = 0; std::string why;
    for (int scrn = 0; scrn < 2; scrn++) for (int h : { 8, 13, 18, 22 }) {
      closeAll();
      setClockAt(DAY + h * 3600); if (pet.sleeping) pet.toggleLight(); careUp(); lastInteract = millis();
      uiTileGo(scrn ? T_MART : T_WILD); wait(400);
      if (scrn) { martOpen = true; martPage = 0; } else exploreOpen = true;
      wait(200); frame();
      nShots++;
      const char *nm = scrn ? "Mart" : "WILD";
      const int top = 312, bot = uiNavStripTop();
      // row-to-row change, averaged over the middle of the glass, skipping
      // any pixel a button or card covers (they are the same in both rows)
      auto rowDelta = [&](int y) { double d = 0; int n = 0;
        for (int x = 80; x < 386; x++) { uint16_t a = px(x, y - 1), b = px(x, y); if (a == b) continue; d += fabs(L(a) - L(b)); n++; }
        return n ? d / (306.0) : 0.0; };
      double seam = rowDelta(top), typ = 0; for (int y = top - 20; y < top; y++) typ += rowDelta(y); typ /= 20;
      double worst = 0; for (int y = top + 1; y < bot; y++) { double d = rowDelta(y); if (d > worst) worst = d; }
      // the band below 312 is a picture, not one flat colour
      std::set<uint16_t> cols; for (int y = top; y < bot; y++) for (int x = 40; x < 426; x++) cols.insert(px(x, y));
      // the band mirrors the scene's own last rows (row 312+k shows row 311-k,
      // pulled toward the ink), not one row repeated. The test's own model: on
      // every pixel where "mirrored" and "row 311 again" predict different
      // colours, count which one the frame shows. Cards and words over the band
      // match neither and drop out.
      const int nb = bot - top;
      auto bl = [](uint16_t c, uint16_t p, int a) {
        int cr = (c >> 11) & 31, cg = (c >> 5) & 63, cb = c & 31, pr = (p >> 11) & 31, pg = (p >> 5) & 63, pb = p & 31;
        return (uint16_t)((((cr * (16 - a) + pr * a) >> 4) << 11) | (((cg * (16 - a) + pg * a) >> 4) << 5) | ((cb * (16 - a) + pb * a) >> 4)); };
      int mirHits = 0, flatHits = 0;
      for (int k = 1; k < 20 && k < nb; k++) {
        int a = nb <= 1 ? 16 : 1 + (15 * k + (nb - 2) / 2) / (nb - 1);
        for (int x = 0; x < 466; x++) {
          uint16_t mir = bl(px(x, top - 1 - k), INK, a), flat = bl(px(x, top - 1), INK, a), got = px(x, top + k);
          if (mir == flat) continue;
          if (got == mir) mirHits++; else if (got == flat) flatHits++; } }
      bool mirrorOk = mirHits >= 200 && mirHits >= 4 * flatHits;
      // darker toward the strip: the last row is within a step of the strip's ink
      double l0 = 0, l1 = 0; int n0 = 0;
      for (int x = 80; x < 386; x++) { l0 += L(px(x, top)); l1 += L(px(x, bot - 1)); n0++; }
      l0 /= n0; l1 /= n0;
      double ink = L(INK);
      // every word below 312 reads at >= 4.5:1 on what is behind it
      float worstC = 99; std::string worstT;
      for (auto &t : V) { int sz = t.size < 0 ? -t.size : t.size; if (t.y + 7 * sz < top - 4 || t.y >= bot) continue;
        for (int yy = t.y; yy < t.y + 7 * sz; yy++) for (int xx = t.x; xx < t.x + (int)t.s.size() * 6 * sz - sz; xx++) {
          uint16_t c = px(xx, yy); if (c == (uint16_t)t.col) continue;
          float cr = contrast(c, (uint16_t)t.col); if (cr < worstC) { worstC = cr; worstT = t.s; } } }
      bool ok = scr(scrn ? "mart" : "explore") && homeSceneShown() >= 0 && seam <= 2.5 * typ + 0.002 && cols.size() >= 40 &&
                l1 <= ink + 0.01 && l0 > l1 && worstC >= 4.5f && mirrorOk;
      if (ok) okShots++;
      char b[400];
      snprintf(b, sizeof b, "\n      %s %02dh: seam at %d %.4f vs the scene's own rows %.4f, worst row below %.4f; %zu colours in rows %d..; mirrored rows: %d px as the mirror, %d as row 311 again; lum %.3f -> %.3f (ink %.3f); words below: worst %.2f:1 (\"%s\")%s",
               nm, h, top, seam, typ, worst, cols.size(), top, mirHits, flatHits, l0, l1, ink, worstC, worstT.c_str(), ok ? "" : "  <-- FAIL");
      why += b;
    }
    { std::string big = std::to_string(okShots) + " of " + std::to_string(nShots) + " (WILD and Mart x 4 hours): no line at the scene's last row, a picture to the strip (the scene's rows mirrored), darkening into its ink, words >= 4.5:1" + why;
      ck(okShots == nShots, big.c_str()); }
    closeAll(); setClockAt(DAY + 14 * 3600);
  }

  printf("%s\n", fails ? "FAILURES" : "all good");
  return fails ? 1 : 0;
}
