// v13p2: the proxy review's corrections to v13p (Brian's "Top 3 plus small
// ones", 2026-12-15).
//
//   A the team and LINK pickers' bar says TEAM n/N, and no inside screen's bar
//     word is the name of a ring screen other than the one it hangs off
//   B POISON a purple, FLYING a lavender, STEEL a step darker: no type pair
//     below min(v13o, 20) CIEDE2000, on every Kanto card and picker page
//   C the visitor walks on the ground; the HYG label fades out while its ink
//     would overlap the label's plate, and back after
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
extern int16_t galleryDetail;
extern uint8_t btlMenu, btlMsgCount, btlBagPage, playerPage, boxPage, galleryPage, martPage, pickPage, pickTrainer, gymRegion, rpickPage, galleryRegion;

extern uint16_t squadMask;
extern uint32_t lastInteract;
extern int g_emuBatPct;

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }
static const char *LOG = "v13p2_test.tlog";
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

static bool barSays(const std::string &want) { for (auto &t : V) if (t.y >= 400 && t.s == want) return true; return false; }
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
static const uint16_t INK = 0x2946;   // UI_INK
// v13o's table (TamaPoke-o types.h, 3f72ff9): the baseline fix B is held against
static const uint16_t V13O_COL[TYPE_COUNT] = { 0xAD4F, 0xF406, 0x6C9E, 0xFE86, 0x7E4A, 0x9EDB, 0xC185, 0xA214, 0xE60D,
  0xAC9E, 0xFAD1, 0xADC4, 0xBD07, 0x72D3, 0x71DF, 0x72C9, 0xBDDA, 0xECD5 };
// a pair may get closer than in v13o only while it stays clearly apart (>= 20)
static const double NEAR = 20.0;
void uiPickDotCenter(int x, int y, int k, int *cx, int *cy, int *r);
int16_t uiPickCellDex(int i);
void uiPickCellRect(int i, int *x, int *y, int *w, int *h);
// "WORD 1/2" -> "WORD"; "PARTY 3/6" -> "PARTY"
static std::string noPage(const std::string &s) {
  size_t sp = s.rfind(' ');
  if (sp == std::string::npos) return s;
  std::string t = s.substr(sp + 1); bool pg = t.find('/') != std::string::npos;
  for (char c : t) if (c != '/' && (c < '0' || c > '9')) pg = false;
  return pg ? s.substr(0, sp) : s;
}
const char *uiNavParentName(); const char *uiNavStripName(int t); const char *uiTileTabName(int i);
const char *langCode(int i);
static const int TILES = 7;

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setenv("TP_TEXTLOG", LOG, 1);
  setup();
  for (int i = 0; i < 4; i++) render();
  char m[600];
  int T_ME = -1, T_PARTY = -1, T_WILD = -1, T_MART = -1, T_GYM = -1, T_DEX = -1, T_PETTILE = -1;
  printf("== M4: first boot's region chooser shows its page on the dark strip\n");
  {
    pet.dbgLegacyFirstBoot();
    for (int i = 0; i < 3; i++) { loop(); render(); }
    rpickPage = 0; frame();
    const Txt *pg = nullptr; for (auto &t : V) if (t.y >= 400 && t.s == uiTabPageText()) pg = &t;
    int inkAround = 0, probes = 0;
    if (pg) for (int dx : { -8, -4 }) for (int yy = pg->y; yy < pg->y + 14; yy += 3) { probes++; if (px(pg->x + dx, yy) == INK) inkAround++; }
    int rx = pg ? pg->x + (int)pg->s.size() * 12 + 6 : 0;
    if (pg) for (int yy = pg->y; yy < pg->y + 14; yy += 3) { probes++; if (px(rx, yy) == INK) inkAround++; }
    // the strip itself: ink from its top edge across the middle
    int stripInk = 0; for (int x = 150; x < 316; x += 4) if (px(x, uiNavStripTop() + 2) == INK) stripInk++;
    snprintf(m, sizeof m, "region chooser (%s): \"%s\" printed in cream (%s) with ink around it (%d of %d probes), strip ink across y %d (%d of 42)",
             SCREEN_NAME[uiCurrentScreen()], pg ? pg->s.c_str() : "-", pg && pg->col == 0xF77C ? "yes" : "no", inkAround, probes, uiNavStripTop() + 2, stripInk);
    ck(scr("region") && pg && pg->col == 0xF77C && inkAround == probes && stripInk == 42, m);
  }
  pet.chooseStarter(4);
  hatch(6); awakeDay(DAY + 14 * 3600);
  emuFreezeClock(true);
  for (int i = 0; i < 7; i++) { closeAll(); uiTileGo(i); wait(400);
    if (scr("player")) T_ME = i; else if (scr("party")) T_PARTY = i; else if (scr("explore")) T_WILD = i;
    else if (scr("mart")) T_MART = i; else if (scr("gympick")) T_GYM = i; else if (scr("dexpick")) T_DEX = i;
    else if (scr("main")) T_PETTILE = i; }
  closeAll();

  printf("== A: the pickers' bar says TEAM; no bar word is another ring screen's name\n");
  {
    auto fullParty = [] { for (int i = 0; i < PARTY_SLOTS; i++) { PartyMon pm; pm.dex = (int16_t)(9 + i * 20); pm.level = 40;
      pm.ivAtk = pm.ivDef = pm.ivSpe = pm.ivHp = 20; party.replaceAt(i, pm); } };
    fullParty();
    bag.clear();
    for (int k = 1; k < ITEM_COUNT; k++) if (itemUsableInBattle((ItemKey)k) && !itemIsBall((ItemKey)k)) bag.add((ItemKey)k, 2);
    bag.add(IT_POKEBALL, 3);
    struct S { const char *nm; std::function<void()> open; };
    std::vector<S> list = {
      { "team picker", [&] { uiTileGo(T_GYM); wait(400); gymOpen = false; pickTrainer = 7; pickHard = false; pickPage = 0; squadMask = 0x3F; pickOpen = true; } },
      { "team picker p2", [&] { uiTileGo(T_GYM); wait(400); gymOpen = false; pickTrainer = 7; pickHard = false; pickPage = 1; squadMask = 0x3F; pickOpen = true; } },
      { "LINK picker", [&] { uiTileGo(T_GYM); wait(400); gymOpen = false; pickTrainer = 0xFF; lanWantHost = true; pickHard = false; pickPage = 0; squadMask = 0x3F; pickOpen = true; } },
      { "box", [&] { uiTileGo(T_PARTY); wait(400); partyOpen = true; boxOpen = true; boxPage = 0; } },
      { "gym ladder", [&] { uiTileGo(T_GYM); wait(400); gymOpen = true; gymPick = false; gymRegion = 1; } },
      { "dex grid", [&] { uiTileGo(T_DEX); wait(400); galleryOpen = true; galleryPick = false; galleryRegion = 0; galleryPage = 0; galleryDetail = 0; } },
      { "battle bag", [&] { uiTileGo(T_WILD); wait(400); startWildBattle(currentExploreRegion(), false); btlMsgCount = 0; btlMenu = 3; btlBagPage = 0; } },
    };
    int checked = 0, clash = 0, offGlass = 0, notDrawn = 0, teamOk = 0; std::string why, words;
    for (int L = 0; L < LANG_COUNT; L++) {
      setLang((Lang)L);
      // every ring screen's names in this language: the tile word, the ring
      // strip's word (page/count dropped) and ME's plain word
      std::vector<std::vector<std::string>> ring(TILES);
      for (int t = 0; t < TILES; t++) {
        ring[t].push_back(noPage(uiTileTabName(t)));
        ring[t].push_back(noPage(uiNavStripName(t)));
        if (t == T_ME) ring[t].push_back(T(S_TAB_ME));
      }
      for (auto &sc : list) {
        closeAll(); sc.open(); wait(400); frame();
        std::string bar = uiNavParentName(), w = noPage(bar);
        int home = uiTileIndex();
        checked++;
        for (int t = 0; t < TILES; t++) {
          if (t == home) continue;   // its own place's name is where BACK lands
          for (auto &r : ring[t]) if (!r.empty() && r == w) { clash++;
            why += std::string(" [") + langCode(L) + " " + sc.nm + ": \"" + bar + "\" is the " + uiTileTabName(t) + " screen's name]"; }
        }
        // the bar prints it, on the glass (r <= 229)
        const Txt *hit = nullptr; for (auto &t : V) if (t.y >= 400 && t.s == bar) hit = &t;
        if (!hit) { notDrawn++; why += std::string(" [") + langCode(L) + " " + sc.nm + ": \"" + bar + "\" not printed]"; }
        else { int sz = hit->size < 0 ? -hit->size : hit->size; int x1 = hit->x + (int)bar.size() * 6 * sz - sz, y1 = hit->y + 7 * sz;
          double r = 0; for (int xx : { hit->x, x1 }) for (int yy : { hit->y, y1 }) r = std::max(r, hypot(xx - 233.0, yy - 233.0));
          if (r > 229) { offGlass++; why += std::string(" [") + langCode(L) + " " + sc.nm + ": \"" + bar + "\" reaches r " + std::to_string((int)r) + "]"; } }
        if (!strncmp(sc.nm, "team", 4) || !strncmp(sc.nm, "LINK", 4)) {
          char want[40]; snprintf(want, sizeof want, "%s %s", T(S_PICK_TEAM), uiTabPageText());
          if (uiTabPos(nullptr, nullptr) && bar == want) teamOk++;
          else why += std::string(" [") + langCode(L) + " " + sc.nm + ": bar \"" + bar + "\", want \"" + want + "\"]";
          if (!strcmp(sc.nm, "team picker")) { words += std::string(" ") + langCode(L) + "=" + bar; }
        }
      }
      battleOpen = false; btlWild = false; btlMenu = 0; closeAll();
    }
    setLang(LANG_EN);
    snprintf(m, sizeof m, "%d of 18 picker states (team p1/p2, LINK x 6 languages) say the picker word and the page:%s", teamOk, words.c_str());
    ck(teamOk == 18, m);
    std::string big = std::to_string(checked) + " inside-screen bars (7 screens x 6 languages): " + std::to_string(clash) +
      " name another ring screen, " + std::to_string(notDrawn) + " not printed, " + std::to_string(offGlass) + " past r 229" + why;
    ck(checked == 42 && clash == 0 && notDrawn == 0 && offGlass == 0, big.c_str());
    // the English words, pinned: TEAM, and never PARTY
    closeAll(); list[0].open(); wait(400); frame();
    snprintf(m, sizeof m, "English team picker bar \"%s\" (TEAM 1/2, not %s 1/2)", uiNavParentName(), T(S_TAB_PARTY));
    ck(!strcmp(uiNavParentName(), "TEAM 1/2") && barSays("TEAM 1/2"), m);
    // one creature: no tabs, so the bar names where BACK goes (GYMS), as before
    closeAll();
    for (int i = 0; i < PARTY_SLOTS; i++) party.replaceAt(i, PartyMon());
    uiTileGo(T_GYM); wait(400); gymOpen = false; pickTrainer = 7; pickHard = false; pickPage = 0; squadMask = 1; pickOpen = true;
    wait(400); frame();
    snprintf(m, sizeof m, "team picker with 1 creature: no tabs; the bar names where BACK goes (\"%s\", the gym tile's \"%s\")", uiNavParentName(), uiTileTabName(T_GYM));
    ck(!uiTabPos(nullptr, nullptr) && !strcmp(uiNavParentName(), uiTileTabName(T_GYM)), m);
    closeAll(); bag.clear();
  }


  printf("== B: type colours: POISON and FLYING apart from everything, no new near-twins\n");
  {
    double s1 = de2000(50, 2.6772, -79.7751, 50, 0, -82.7485), s27 = de2000(22.7233, 20.0904, -46.6940, 23.0331, 14.9730, -42.5619);
    snprintf(m, sizeof m, "CIEDE2000 on Sharma's pairs: %.4f (2.0425), %.4f (2.0373)", s1, s27);
    ck(fabs(s1 - 2.0425) < 1e-3 && fabs(s27 - 2.0373) < 1e-3, m);
    // every pair of the 18 (any two types can share a picker page): never
    // below min(v13o, 20); the table, closest first
    struct P { int a, b; double o, n; };
    std::vector<P> ps;
    for (int a = 0; a < TYPE_COUNT; a++) for (int b = a + 1; b < TYPE_COUNT; b++)
      ps.push_back({ a, b, de565(V13O_COL[a], V13O_COL[b]), de565(typeColor(a), typeColor(b)) });
    std::sort(ps.begin(), ps.end(), [](const P &x, const P &y) { return x.n < y.n; });
    int worse = 0; std::string why;
    for (auto &p : ps) if (p.n < std::min(p.o, NEAR) - 1e-9) { worse++; char b[96];
      snprintf(b, sizeof b, " [%s/%s %.1f, v13o %.1f]", typeName(p.a), typeName(p.b), p.n, p.o); why += b; }
    printf("    closest pairs now (v13o):");
    for (int i = 0; i < 20; i++) printf("%s %s/%s %.1f (%.1f)", i ? "," : "", typeName(ps[i].a), typeName(ps[i].b), ps[i].n, ps[i].o);
    printf("\n");
    snprintf(m, sizeof m, "all 153 type pairs: %d below min(v13o, %.0f) CIEDE2000%s", worse, NEAR, why.c_str());
    ck(worse == 0, m);
    double gp = de565(typeColor(T_GHOST), typeColor(T_POISON)), pp = de565(typeColor(T_POISON), typeColor(T_PSYCHIC)),
           fs = de565(typeColor(T_FLYING), typeColor(T_STEEL)), wf = de565(typeColor(T_WATER), typeColor(T_FLYING));
    snprintf(m, sizeof m, "GHOST/POISON %.1f (>= 25), POISON/PSYCHIC %.1f (v13p 13.2), FLYING/STEEL %.1f (v13p 13.7, v13o 17.2), WATER/FLYING %.1f (v13o 13.8)", gp, pp, fs, wf);
    ck(gp >= 25 && pp >= 20 && fs >= 17.2 && wf > 13.8, m);
    // the gate's M7: FAIRY's pink sat 16.3 from v13p's POISON and 17.9 from its FLYING
    double pf = de565(typeColor(T_POISON), typeColor(T_FAIRY)), ff = de565(typeColor(T_FLYING), typeColor(T_FAIRY));
    snprintf(m, sizeof m, "POISON/FAIRY %.1f and FLYING/FAIRY %.1f (v13p 16.3 / 17.9; v13o %.1f / %.1f; want >= 20)", pf, ff,
             de565(V13O_COL[T_POISON], V13O_COL[T_FAIRY]), de565(V13O_COL[T_FLYING], V13O_COL[T_FAIRY]));
    ck(pf >= 20 && ff >= 20, m);
    // POISON is a purple again (hue between 290 and 320 degrees), FLYING a lavender
    auto hue = [](uint16_t c) { double r = ((c >> 11) & 31) / 31.0, g = ((c >> 5) & 63) / 63.0, b = (c & 31) / 31.0;
      double mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b)), d = mx - mn, h;
      if (d == 0) return 0.0; if (mx == r) h = fmod((g - b) / d, 6.0); else if (mx == g) h = (b - r) / d + 2; else h = (r - g) / d + 4;
      h *= 60; return h < 0 ? h + 360 : h; };
    snprintf(m, sizeof m, "POISON hue %.0f deg, FLYING hue %.0f deg (purple 290..320, lavender 240..270)", hue(typeColor(T_POISON)), hue(typeColor(T_FLYING)));
    ck(hue(typeColor(T_POISON)) >= 290 && hue(typeColor(T_POISON)) <= 320 && hue(typeColor(T_FLYING)) >= 240 && hue(typeColor(T_FLYING)) <= 270, m);
    // the Dex card's chip text (dexTypeChips takes the better of white and
    // ink) and the badge numeral (typeColorIsLight) read at >= 4.5:1
    for (int t : { T_POISON, T_FLYING, T_STEEL }) {
      uint16_t tx = typeColorIsLight(t) ? INK : 0xFFFF, other = typeColorIsLight(t) ? 0xFFFF : INK;
      float c1 = contrast(typeColor(t), tx), c2 = contrast(typeColor(t), other);
      snprintf(m, sizeof m, "%s chip text %s at %.2f:1 (>= 4.5, the better of the two; other %.2f)", typeName(t), typeColorIsLight(t) ? "ink" : "white", c1, c2);
      ck(c1 >= 4.5f && c1 >= c2, m);
    }

    // on the panel: every Kanto species' picker card (its dots) and every
    // picker page (all the dots on it), read off the frame
    if (pet.awaitingStarter()) pet.chooseStarter(4);
    int cards = 0, cardBad = 0, pages = 0, pageBad = 0; double cardMin = 99, cardMinO = 99, pageMin = 99, pageMinO = 99;
    std::string cw, pw;
    for (int base = 1; base <= 151; base += 7) {
      pet.dbgHatchAs(base, false);
      for (int i = 0; i < 6; i++) { PartyMon pm; int dx = base + 1 + i; if (dx > 151) { party.replaceAt(i, PartyMon()); continue; }
        pm.dex = (int16_t)dx; pm.level = 30 + i; pm.ivAtk = pm.ivDef = pm.ivSpe = pm.ivHp = 20; party.replaceAt(i, pm); }
      for (int pg = 0; pg < 2; pg++) {
        closeAll(); gymOpen = false; pickTrainer = 7; pickHard = false; pickPage = (uint8_t)pg; squadMask = 0x7F; pickOpen = true;
        frame();
        std::vector<std::pair<uint16_t, uint16_t>> dots;   // (colour on the panel, v13o colour of its type)
        for (int i = 0; i < 6; i++) {
          int16_t dex = uiPickCellDex(i); if (dex < 1) continue;
          int x, y, w, h; uiPickCellRect(i, &x, &y, &w, &h);
          const DexEntry &d = DEX_TBL[dex];
          uint16_t got[2] = { 0, 0 }, old[2] = { V13O_COL[d.type1], d.type2 == T_NONE ? (uint16_t)0 : V13O_COL[d.type2] };
          int n = d.type2 == T_NONE ? 1 : 2;
          for (int k = 0; k < n; k++) { int cx, cy, r; uiPickDotCenter(x, y, k, &cx, &cy, &r); got[k] = px(cx, cy); dots.push_back({ got[k], old[k] }); }
          if (n == 2 && dex <= 151) {
            cards++;
            double nw = de565(got[0], got[1]), ol = de565(old[0], old[1]);
            cardMin = std::min(cardMin, nw); cardMinO = std::min(cardMinO, ol);
            if (nw < std::min(ol, NEAR) - 1e-9 || got[0] != typeColor(d.type1) || got[1] != typeColor(d.type2)) { cardBad++; char b[96];
              snprintf(b, sizeof b, " [%s %.1f, v13o %.1f]", d.name, nw, ol); cw += b; }
          }
        }
        // the closest pair of different colours on the page
        double nw = 99, ol = 99;
        for (size_t a = 0; a < dots.size(); a++) for (size_t b = a + 1; b < dots.size(); b++) {
          if (dots[a].first != dots[b].first) nw = std::min(nw, de565(dots[a].first, dots[b].first));
          if (dots[a].second != dots[b].second) ol = std::min(ol, de565(dots[a].second, dots[b].second)); }
        if (nw < 99 || ol < 99) {
          pages++; pageMin = std::min(pageMin, nw); pageMinO = std::min(pageMinO, ol);
          if (nw < std::min(ol, NEAR) - 1e-9) { pageBad++; char b[96]; snprintf(b, sizeof b, " [dex %d.. page %d: %.1f, v13o %.1f]", base, pg + 1, nw, ol); pw += b; }
        }
      }
    }
    closeAll();
    snprintf(m, sizeof m, "%d Kanto two-type cards on the panel: each card's dots never closer than min(v13o, 20) (%d not); closest card %.1f (v13o %.1f)%s",
             cards, cardBad, cardMin, cardMinO, cw.c_str());
    ck(cards >= 60 && cardBad == 0 && cardMin >= cardMinO, m);
    snprintf(m, sizeof m, "%d picker pages: the closest two dots on a page never closer than min(v13o, 20) (%d not); closest page %.1f (v13o %.1f)%s",
             pages, pageBad, pageMin, pageMinO, pw.c_str());
    ck(pages >= 30 && pageBad == 0 && pageMin >= pageMinO, m);
  }


  printf("== C: a visitor walks in and out ON the ground; the HYG label fades for it\n");
  {
    int uiHygLabelFade(); int lifeVisitLabelGap();
    closeAll();
    uiTileGo(T_PETTILE); wait(400);
    hatch(6); awakeDay(DAY + 14 * 3600); gLifeDay.flags |= LF_FIRST_VISIT; gLifeDay.wonDay = 0;
    const std::string HYG = T(S_BAR_HYG);
    int px0, py0, pw0, ph0; uiCareLabelPlateRect(3, &px0, &py0, &pw0, &ph0);
    int visits = 0, walkFrames = 0, lifted = 0, maxLift = 0, overFrames = 0, labelOver = 0, partial = 0, hiddenOk = 0, standFull = 0, standN = 0, back = 0;
    int minFeet = 9999, maxFeet = -9999, standFeetLo = 9999, standFeetHi = -9999, worstStandGap = 999;
    std::string why, why2; int feetUp = 0;
    for (int v = 0; v < 12; v++) {
      careUp(); lifeVisitorClear(); lastInteract = millis();
      if (!lifeVisitStart()) continue;
      visits++;
      bool sawHidden = false, sawBack = false; int vNearHi = -1, vFarHi = -1, vStandLo = 9999; const int VIS_FADE = 24;
      for (int k = 0; k < 140 && lifeVisitorOn(); k++) {
        lastInteract = millis();
        step(50);
        if (k == 60) lifeVisitorLeave();
        int x, y, w, h; lifeVisitorInkDrawn(&x, &y, &w, &h);
        if (w <= 0 || !lifeVisitorOn()) continue;
        frame();   // the text log of this exact frame
        bool walking = !(k >= 45 && k < 60);
        bool printed = false; for (auto &t : V) if (t.s == HYG && t.y > 250 && t.y < 312) printed = true;
        // the frame's own ink against the plate
        bool inter = x < px0 + pw0 && x + w > px0 && y < py0 + ph0 && y + h > py0;
        if (inter) { overFrames++; if (printed) { labelOver++; why += " [label printed over the visitor]"; } }
        if (lifeVisitLabelGap() < 0) { if (!printed && uiHygLabelFade() == 0) hiddenOk++; sawHidden = true; }
        if (uiHygLabelFade() > 0 && uiHygLabelFade() < 16 && printed) partial++;
        if (sawHidden && uiHygLabelFade() == 16 && printed) sawBack = true;
        if (walking) {
          walkFrames++;
          if (lifeVisitorLift() != 0) lifted++;
          if (lifeVisitorLift() > maxLift) maxLift = lifeVisitorLift();
          minFeet = std::min(minFeet, y + h); maxFeet = std::max(maxFeet, y + h); { int g = lifeVisitLabelGap();
            if (g < VIS_FADE) vNearHi = std::max(vNearHi, y + h); else vFarHi = std::max(vFarHi, y + h); }
        } else if (k >= 50) {
          vStandLo = std::min(vStandLo, y + h);
          standN++; standFeetLo = std::min(standFeetLo, y + h); standFeetHi = std::max(standFeetHi, y + h);
          if (uiHygLabelFade() == 16 && printed) standFull++;
          worstStandGap = std::min(worstStandGap, lifeVisitLabelGap());
        }
      }
      if (sawBack) back++;
      // per visitor: its planted foot (the lowest ink of its walk cycle) is as
      // low by the label as away from it. A stride lifts a foot for a frame;
      // lifting the whole creature by the label (v13p) shows here.
      if (vNearHi < 0 || vFarHi < 0) { feetUp++; why2 += " [no near/far frames]"; }
      else if (vNearHi < vFarHi) { feetUp++; why2 += " [" + std::to_string(vFarHi - vNearHi) + " px up by the label]"; }
      lifeVisitorClear();
    }
    snprintf(m, sizeof m, "%d visits, %d walking frames: %d drawn off the ground (lift up to %d px); feet (ink bottom) y %d..%d walking, %d..%d standing; %d visitors higher by the label than away from it%s",
             visits, walkFrames, lifted, maxLift, minFeet, maxFeet, standFeetLo, standFeetHi, feetUp, why2.c_str());
    // walking it never rises above where it stands: its lowest ink row is never
    // higher than the standing creature's highest one
    ck(visits >= 8 && walkFrames > 300 && lifted == 0 && maxLift == 0 && feetUp == 0, m);
    snprintf(m, sizeof m, "%d frames with the visitor's ink over the HYG plate (%d,%d %dx%d): the label printed in %d; hidden (fade 0, not printed) in %d frames of overlap%s",
             overFrames, px0, py0, pw0, ph0, labelOver, hiddenOk, why.c_str());
    ck(overFrames > 20 && labelOver == 0 && hiddenOk >= overFrames, m);
    snprintf(m, sizeof m, "it fades rather than pops (%d frames part-faded and printed); it comes back in full after the visitor passes (%d of %d visits); standing, the label shows in full (%d of %d frames, gap >= %d px)",
             partial, back, visits, standFull, standN, worstStandGap);
    ck(partial >= visits && back == visits && standFull == standN && standN > 0, m);
    lifeVisitorClear();
  }


  printf("== M5/N1/M9: a lone bag card is centred; the Dex card's bar has no page; medal names fit\n");
  {
    void btlBagCellRect(int i, int *x, int *y, int *w, int *h); int btlBagCellAt(int16_t x, int16_t y);
    closeAll();
    int bad = 0; std::string why;
    for (int n : { 1, 2, 3, 4 }) {
      bag.clear();
      const ItemKey meds[4] = { IT_POTION, IT_SUPERPOTION, IT_FULLHEAL, IT_HYPERPOTION };
      for (int i = 0; i < n; i++) bag.add(meds[i], 1);
      bag.add(IT_POKEBALL, 2);   // off the sheet in a gym fight
      uiTileGo(T_GYM); wait(400);
      startTrainerBattle(1, false); gymOpen = false; btlMsgCount = 0; btlMenu = 3; btlBagPage = 0; wait(200); frame();
      for (int c = 0; c < n; c++) {
        int x, y, w, h; btlBagCellRect(c, &x, &y, &w, &h);
        bool lone = (c % 2 == 0) && c == n - 1;
        double mid = x + w / 2.0;
        // drawn where it says: its ink border at the left and right edge, mid-height
        bool drawn = px(x, y + h / 2) == INK && px(x + w - 1, y + h / 2) == INK;
        // a tap anywhere on it is that cell, its middle included
        bool hit = btlBagCellAt((int16_t)(x + 4), (int16_t)(y + h / 2)) == c && btlBagCellAt((int16_t)(x + w - 5), (int16_t)(y + h / 2)) == c &&
                   btlBagCellAt((int16_t)mid, (int16_t)(y + h / 2)) == c;
        bool placed = lone ? fabs(mid - 233) <= 1.0 : fabs(mid - 233) > 30;
        if (!drawn || !hit || !placed) { bad++; char b[160];
          snprintf(b, sizeof b, " [%d items, cell %d at x %d..%d (mid %.1f): drawn %d, taps %d, %s]", n, c, x, x + w, mid, drawn, hit, lone ? "should be centred" : "should be in its column"); why += b; }
        // nothing answers beside a lone card
        if (lone && (btlBagCellAt((int16_t)(x - 20), (int16_t)(y + h / 2)) >= 0 || btlBagCellAt((int16_t)(x + w + 20), (int16_t)(y + h / 2)) >= 0)) { bad++; why += " [a tap beside the lone card hit a cell]"; }
      }
      battleOpen = false; btlMenu = 0; closeAll();
    }
    bag.clear();
    snprintf(m, sizeof m, "gym bag with 1..4 medicines: a card alone in its row is centred on the glass (233), the others in their columns; drawn and tapped where they say (%d bad)%s", bad, why.c_str());
    ck(bad == 0, m);

    uiTileGo(T_DEX); wait(400); galleryOpen = true; galleryPick = false; galleryRegion = 0; galleryPage = 0; galleryDetail = 0; wait(200); frame();
    std::string grid = uiNavParentName();
    galleryDetail = 25; wait(200); frame();
    snprintf(m, sizeof m, "Dex grid bar \"%s\"; a creature's card over it says \"%s\" (no page), printed: %s", grid.c_str(), uiNavParentName(), barSays(T(S_TAB_DEX)) ? "yes" : "no");
    ck(grid.find('/') != std::string::npos && !strcmp(uiNavParentName(), T(S_TAB_DEX)) && barSays(T(S_TAB_DEX)), m);
    galleryDetail = 0; closeAll();

    void uiMedalCellRect(int i, int *x, int *y, int *w, int *h);
    int ok = 0; std::string mw;
    for (int L = 0; L < LANG_COUNT; L++) {
      setLang((Lang)L);
      uiTileGo(T_ME); wait(400); playerOpen = true; playerPage = 7; wait(200); frame();
      for (int i = 0; i < 8; i++) {
        int x, y, w, h; uiMedalCellRect(i, &x, &y, &w, &h);
        const Txt *hit = nullptr; int squeezed = 0;
        for (auto &t : V) if (t.x >= x && t.x < x + w && t.y >= y && t.y < y + h) { if (t.size < 0) squeezed++; if (t.s == medalName(i)) hit = &t; }
        if (hit && hit->size == 2 && squeezed == 0 && strlen(medalName(i)) <= 6) ok++;
        else { char b[80]; snprintf(b, sizeof b, " [%s %d \"%s\"%s]", langCode(L), i, medalName(i), hit ? (hit->size < 0 ? " squeezed" : "") : " not printed"); mw += b; }
      }
      playerOpen = false;
    }
    setLang(LANG_EN); closeAll();
    snprintf(m, sizeof m, "%d of 48 medal names (8 x 6 languages) print in the normal font, <= 6 characters, never squeezed%s", ok, mw.c_str());
    ck(ok == 48, m);
  }

  printf("%s\n", fails ? "FAILURES" : "all good");
  return fails ? 1 : 0;
}
