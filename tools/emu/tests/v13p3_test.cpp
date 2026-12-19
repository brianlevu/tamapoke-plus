// v13p3: Brian's three picks, 2026-12-15.
//
//   1 "Page only": the dark bar's n/N is always the page showing, never a count
//     (PARTY 3/6 and GYMS 0/56 lose theirs; the GYM button carries the badges)
//   2 "Hide dots on paged screens": while the bar shows a page, the seven ring
//     dots go; a one-page ring screen keeps them
//   3 the fully-evolved medal is TOP ("MEDAL! TOP"), a short word in 6 languages
//
// Words and geometry come from the sketch's own helpers (CLAUDE.md trap 3).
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
static const char *LOG = "v13p3_test.tlog";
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

const char *uiNavParentName(); const char *uiNavStripName(int t); const char *uiTileTabName(int i);
const char *langCode(int i);
bool uiTileDotsShown(); void uiTileDotCenter(int i, int *x, int *y);
const char *gymChoiceCount(); void choiceCellRect(int i, int *x, int *y, int *w, int *h);
extern uint8_t playerPage;
static const int TILES = 7;
static const uint16_t DOT_OFF = 0x8C2E, CREAM = 0xF77C, INK = 0x2946;   // NAV_DOT_OFF (UI_SCROLL_DAY), UI_BG_DAY, UI_INK

// the one line the strip prints as the screen's name: every size-2 text on the
// strip except BACK
static std::string barText(int *count) {
  int n = 0; std::string s;
  for (auto &t : V) if (t.y >= uiNavStripTop() && t.y < 466 && (t.size == 2 || t.size == -2) && t.s != T(S_NAV_BACK)) { n++; s = t.s; }
  if (count) *count = n;
  return s;
}
static bool isPage(const std::string &t) {
  size_t sl = t.find('/'); if (sl == std::string::npos || sl == 0 || sl + 1 >= t.size()) return false;
  for (size_t i = 0; i < t.size(); i++) if (i != sl && (t[i] < '0' || t[i] > '9')) return false;
  return true;
}
static bool hasDigit(const std::string &s) { for (char c : s) if (c >= '0' && c <= '9') return true; return false; }
// Section 1's rule. The label is the word alone, or "word n/N" where n/N is the
// page showing and the page count (uiTabPos). Bare n/N only on first boot,
// whose title names the screen.
static bool barRule(const std::string &bar, bool firstBoot, std::string *why) {
  int p = 0, n = 0; bool paged = uiTabPos(&p, &n);
  char pg[16]; snprintf(pg, sizeof pg, "%d/%d", p + 1, n);
  size_t sp = bar.rfind(' ');
  std::string word = sp == std::string::npos ? bar : bar.substr(0, sp), tail = sp == std::string::npos ? "" : bar.substr(sp + 1);
  if (firstBoot && isPage(bar)) { if (paged && bar == pg) return true; *why = "first boot's page is not the page"; return false; }
  if (!tail.empty() && isPage(tail)) {
    if (!paged) { *why = "n/N on a screen with one page (a count)"; return false; }
    if (tail != pg) { *why = std::string("n/N is not the page (want ") + pg + ")"; return false; }
    if (word.empty() || hasDigit(word)) { *why = "no name before the page"; return false; }
    return true;
  }
  if (paged) { *why = std::string("paged screen without its page ") + pg; return false; }
  if (bar.empty() || hasDigit(bar) || bar.find('/') != std::string::npos) { *why = "not a bare name"; return false; }
  return true;
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setenv("TP_TEXTLOG", LOG, 1);
  setup();
  for (int i = 0; i < 4; i++) render();
  char m[900];
  int T_ME = -1, T_PARTY = -1, T_WILD = -1, T_MART = -1, T_GYM = -1, T_DEX = -1, T_PETTILE = -1;
  int checked = 0, bad = 0, paged = 0, single = 0; std::string why;
  auto judge = [&](const char *nm, bool firstBoot) {
    frame(); int cnt = 0; std::string bar = barText(&cnt), w;
    checked++;
    if (uiTabPos(nullptr, nullptr)) paged++; else single++;
    if (cnt != 1) { bad++; why += std::string(" [") + nm + ": " + std::to_string(cnt) + " names on the strip]"; return; }
    if (!barRule(bar, firstBoot, &w)) { bad++; why += std::string(" [") + langCode((int)gLang) + " " + nm + ": \"" + bar + "\" " + w + "]"; }
    // a page is only a page where the side tabs that turn it are drawn: both
    // arrows (the tab's 2 px ink rim at mid-height, and its arrow's tip)
    int drawn = 0;
    for (int dir = -1; dir <= 1; dir += 2) { int x, y, ww, h; uiNavTabDrawnRect(dir, &x, &y, &ww, &h);
      int cx = x + ww / 2, ty = y + h / 2;
      if (px(x, ty) == INK && px(x + ww - 1, ty) == INK && px(cx + (dir < 0 ? -9 : 9) - dir, ty) == INK) drawn++; }
    if ((drawn == 2) != uiTabPos(nullptr, nullptr)) { bad++; why += std::string(" [") + nm + ": tabs drawn " + std::to_string(drawn) + " of 2, but the bar's page says " + (uiTabPos(nullptr, nullptr) ? "paged" : "one page") + "]"; }
  };

  printf("== 1: the bar's n/N is the page, never a count\n");
  {
    pet.dbgLegacyFirstBoot();
    for (int i = 0; i < 3; i++) { loop(); render(); }
    for (int p = 0; p < 3; p++) { rpickPage = (uint8_t)p; judge("first-boot region", true); }
  }
  pet.chooseStarter(4);
  hatch(6); awakeDay(DAY + 14 * 3600);
  emuFreezeClock(true);
  for (int i = 0; i < 7; i++) { closeAll(); uiTileGo(i); wait(400);
    if (scr("player")) T_ME = i; else if (scr("party")) T_PARTY = i; else if (scr("explore")) T_WILD = i;
    else if (scr("mart")) T_MART = i; else if (scr("gympick")) T_GYM = i; else if (scr("dexpick")) T_DEX = i;
    else if (scr("main")) T_PETTILE = i; }
  closeAll();
  auto setParty = [](int n) { for (int i = 0; i < PARTY_SLOTS; i++) { PartyMon pm; if (i < n) { pm.dex = (int16_t)(9 + i * 20); pm.level = 40;
      pm.ivAtk = pm.ivDef = pm.ivSpe = pm.ivHp = 20; } party.replaceAt(i, pm); } };
  {
    for (int L = 0; L < LANG_COUNT; L++) {
      setLang((Lang)L);
      for (int np : { 1, 3, 6 }) {
        setParty(np);
        bag.clear();
        for (int k = 1; k < ITEM_COUNT; k++) if (itemUsableInBattle((ItemKey)k) && !itemIsBall((ItemKey)k)) bag.add((ItemKey)k, 2);
        // the ring: all seven stops, ME on its first and last page, the Mart's pages
        for (int t = 0; t < TILES; t++) { closeAll(); uiTileGo(t); wait(400); judge(uiTileTabName(t), false); }
        closeAll(); uiTileGo(T_ME); wait(400); playerPage = 7; judge("ME p8", false); playerPage = 0;
        closeAll(); uiTileGo(T_MART); wait(400); martPage = (uint8_t)(martPages() - 1); judge("MART last", false); martPage = 0;
        closeAll(); uiTileGo(T_DEX); wait(400); rpickPage = 1; judge("DEX chooser p2", false); rpickPage = 0;
        // inside screens
        struct S { const char *nm; std::function<void()> open; };
        std::vector<S> list = {
          { "team picker", [&] { uiTileGo(T_GYM); wait(400); gymOpen = false; pickTrainer = 7; pickHard = false; pickPage = 0; squadMask = 0x3F; pickOpen = true; } },
          { "LINK picker", [&] { uiTileGo(T_GYM); wait(400); gymOpen = false; pickTrainer = 0xFF; lanWantHost = true; pickHard = false; pickPage = 0; squadMask = 0x3F; pickOpen = true; } },
          { "box p1", [&] { uiTileGo(T_PARTY); wait(400); partyOpen = true; boxOpen = true; boxPage = 0; } },
          { "box p2", [&] { uiTileGo(T_PARTY); wait(400); partyOpen = true; boxOpen = true; boxPage = 1; } },
          { "gym ladder 1", [&] { uiTileGo(T_GYM); wait(400); gymOpen = true; gymPick = false; gymRegion = 0; } },
          { "gym ladder 7", [&] { uiTileGo(T_GYM); wait(400); gymOpen = true; gymPick = false; gymRegion = 6; } },
          { "dex grid", [&] { uiTileGo(T_DEX); wait(400); galleryOpen = true; galleryPick = false; galleryRegion = 0; galleryPage = 0; galleryDetail = 0; } },
          { "dex card", [&] { uiTileGo(T_DEX); wait(400); galleryOpen = true; galleryPick = false; galleryRegion = 0; galleryPage = 0; galleryDetail = 25; } },
          { "battle bag", [&] { uiTileGo(T_WILD); wait(400); startWildBattle(currentExploreRegion(), false); btlMsgCount = 0; btlMenu = 3; btlBagPage = 0; } },
        };
        for (auto &sc : list) { closeAll(); sc.open(); wait(400); judge(sc.nm, false); battleOpen = false; btlWild = false; btlMenu = 0; galleryDetail = 0; }
        closeAll();
      }
    }
    setLang(LANG_EN);
    snprintf(m, sizeof m, "%d bars (first boot, the 7 ring stops and their pages, 9 inside screens; 1, 3 and 6 creatures; 6 languages): %d paged, %d one-page; %d break the rule%s",
             checked, paged, single, bad, why.substr(0, 700).c_str());
    ck(checked > 300 && paged > 100 && single > 50 && bad == 0, m);
    // the two counts that used to be there, pinned in English
    setParty(3); closeAll(); uiTileGo(T_PARTY); wait(400); frame();
    std::string pb = barText(nullptr);
    closeAll(); uiTileGo(T_GYM); wait(400); frame();
    std::string gb = barText(nullptr);
    snprintf(m, sizeof m, "3 creatures: PARTY's bar \"%s\" (was PARTY 3/6); GYMS' bar \"%s\" (was GYMS n/56)", pb.c_str(), gb.c_str());
    ck(pb == T(S_TAB_PARTY) && gb == uiTileTabName(T_GYM), m);
  }

  printf("== 1b: the counts the bar dropped are on the screens\n");
  {
    // the GYM button: [badge] n/56, the number beside the badge, inside the cell
    pet.winBadge(0, 0, false); pet.winBadge(0, 1, false); pet.winBadge(2, 0, false);
    closeAll(); uiTileGo(T_GYM); wait(400); frame();
    int x, y, w, h; choiceCellRect(0, &x, &y, &w, &h);
    std::vector<const Txt *> in; for (auto &t : V) if (t.x >= x && t.x < x + w && t.y >= y && t.y < y + h) in.push_back(&t);
    std::sort(in.begin(), in.end(), [](const Txt *a, const Txt *b) { return a->y != b->y ? a->y < b->y : a->x < b->x; });
    // bold prints each glyph twice, 1 px apart: keep the first of each pair
    std::string row; int lastX = -99, rowY = -1;
    for (auto *t : in) { if (t->s == "G" || t->s == "Y" || t->s == "M") continue; if (rowY < 0) rowY = t->y; if (t->y != rowY) continue; if (t->x == lastX + 1) { lastX = t->x; continue; } row += t->s; lastX = t->x; }
    char want[16]; snprintf(want, sizeof want, "%u/%u", (unsigned)pet.badgeCount(false), 56u);
    snprintf(m, sizeof m, "3 badges won: the GYM button prints \"%s\" on its icon row (y %d), gymChoiceCount \"%s\", want \"%s\"", row.c_str(), rowY, gymChoiceCount(), want);
    ck(row == want && !strcmp(gymChoiceCount(), want) && rowY > y && rowY < y + h / 2, m);
    // and the party's count is its six circles: one drawn per slot, filled or empty
    closeAll();
  }

  printf("== 2: the ring dots hide while the bar shows a page\n");
  {
    int shown = 0, hidden = 0, wrong = 0; std::string why2; std::set<int> tShown, tHidden;
    for (int np : { 1, 3, 6 }) {
      setParty(np);
      for (int t = 0; t < TILES; t++) {
        closeAll(); uiTileGo(t); wait(400); frame();
        bool pg = uiTabPos(nullptr, nullptr), sh = uiTileDotsShown();
        int off = 0, on = 0, ink = 0;
        for (int i = 0; i < TILES; i++) { int dx, dy; uiTileDotCenter(i, &dx, &dy); uint16_t c = px(dx, dy);
          if (c == DOT_OFF) off++; else if (c == CREAM) on++; else if (c == INK) ink++; }
        int dx, dy; uiTileDotCenter(t, &dx, &dy);
        bool ok;
        if (pg) { ok = !sh && ink == TILES; if (ok) { hidden++; tHidden.insert(t); } }
        else { int o2 = 0; for (int i = 0; i < TILES; i++) { int ax, ay; uiTileDotCenter(i, &ax, &ay); if (i != t && px(ax, ay) == DOT_OFF) o2++; }
               ok = sh && o2 == TILES - 1 && px(dx, dy) == CREAM; if (ok) { shown++; tShown.insert(t); } }
        if (!ok) { wrong++; char b[160]; snprintf(b, sizeof b, " [%s, %d creatures: paged %d, shown %d, dot pixels off %d cream %d ink %d]", uiTileTabName(t), np, pg, sh, off, on, ink); why2 += b; }
      }
    }
    std::string hs, ss; for (int t : tHidden) hs += std::string(" ") + uiTileTabName(t); for (int t : tShown) ss += std::string(" ") + uiTileTabName(t);
    snprintf(m, sizeof m, "21 ring frames: dots hidden on %d (paged:%s), drawn on %d (one page:%s); %d wrong%s", hidden, hs.c_str(), shown, ss.c_str(), wrong, why2.c_str());
    ck(wrong == 0 && tHidden.count(T_ME) && tHidden.count(T_DEX) && tShown.count(T_PARTY) && tShown.count(T_PETTILE) && tShown.count(T_GYM), m);
    // an inside screen never draws them (BACK owns the strip)
    closeAll(); uiTileGo(T_PARTY); wait(400); partyOpen = true; boxOpen = true; boxPage = 0; wait(200); frame();
    int o3 = 0; for (int i = 0; i < TILES; i++) { int ax, ay; uiTileDotCenter(i, &ax, &ay); if (px(ax, ay) == DOT_OFF) o3++; }
    snprintf(m, sizeof m, "the box (inside): uiTileDotsShown %d, dot pixels %d", uiTileDotsShown(), o3);
    ck(!uiTileDotsShown() && o3 == 0, m);
    closeAll();
  }

  printf("== 3: the fully-evolved medal is TOP: \"MEDAL! TOP\"\n");
  {
    const char *want[LANG_COUNT] = { "MAXIMO", "TOP", "SOMMET", "SPITZE", "VETTA", "TOPO" };
    int ok = 0; std::string mw;
    for (int L = 0; L < LANG_COUNT; L++) {
      setLang((Lang)L);
      closeAll(); uiTileGo(T_PETTILE); wait(400);
      pet.medals = (uint16_t)(0xFF & ~MED_FINAL);
      pet.dbgTick();
      while (pet.hasLearnOffer()) pet.declineLearn();
      frame();
      // the band's one line, whole: "MEDAL! TOP" (it fits; it would drop to
      // the name alone if it did not), size 2, never squeezed
      std::string line = std::string(T(S_MEDAL_BANNER)) + " " + medalName(6);
      bool banner = false, name = false;
      for (auto &t : V) if (t.s == line) { banner = true; name = t.size == 2; }
      bool good = pet.showMedal() && pet.newMedal == MED_FINAL && !strcmp(medalName(6), want[L]) && strlen(medalName(6)) <= 6 && banner && name;
      if (good) ok++;
      char b[160]; snprintf(b, sizeof b, " %s=%s%s", langCode(L), medalName(6), good ? "" : (std::string(" [banner ") + (banner ? "y" : "n") + " name " + (name ? "y" : "n") + "]").c_str()); mw += b;
      for (int i = 0; i < 30 && pet.showMedal(); i++) { wait(250); loop(); }
    }
    setLang(LANG_EN);
    snprintf(m, sizeof m, "%d of 6 languages celebrate the medal as the banner word and its name:%s", ok, mw.c_str());
    ck(ok == 6, m);
  }

  printf("%s\n", fails ? "FAILURES" : "all good");
  return fails ? 1 : 0;
}
