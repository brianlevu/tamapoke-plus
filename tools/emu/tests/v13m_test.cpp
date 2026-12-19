// v13m: where v13j (greeting, EVOLVE pill, night rule), v13k (side tabs,
// results) and v13l (more life) meet, plus the merge's polish list. Each
// lane's own suite proves its feature alone; these prove they do not step on
// each other, and pin each polish fix.
//
//   1 the greeting keeps the child's name when the head is really clear of the
//     two-line pill: the poses it PLAYS while greeting, with 2 px of air
//   2 the streak badge leaves a clear row above the title plate
//   3 (moved to v13n_test 3)
//   4 the battle bag in a gym fight: usable items first, balls last
//   5 the side tabs never show on home, whatever life is doing there
//   6 the shimmer never flashes on an evolve-ready creature, even while a
//     greeting hides the EVOLVE pill
//   7 the greeting and the emote bubbles: one at a time
//   8 a real gym win through the results (R5): the results screen stays
//     clean, and home has the victory day (reaction, badge, glint)
//   9 the night rule and the morning: back in bed at night, then the dream,
//     then the good morning, and the night rule does not fire in the morning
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
int uiPlateRowInset(int w, int h, int yy); void uiBatteryPlateRect(int *x, int *y, int *w, int *h);
int uiHeaderTitleFit(int len, int *shown, int *x, int *y);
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
static const char *LOG = "v13m_test.tlog";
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
static const uint32_t DAY = 1764979200u;   // the home_* shots' day (00:00)
static void setClockAt(uint32_t e) { rtcSetEpoch(e); pet.setClock(e); }
static void wait(int ms) { emuClockStep((uint32_t)ms); }
static void step(int ms) { emuClockStep((uint32_t)ms); loop(); render(); }
// a kid watching: the screen is not left to dim (a visitor leaves on a dim)
static void watch(int ms) { if (screenOff) screenPowerWhy(false, "touch"); lastInteract = millis(); step(ms); }
static void careUp() { pet.fullness = pet.joy = pet.energy = pet.hygiene = 85; pet.poops = 0; pet.careMistakes = 0; }
static void awakeDay(uint32_t epoch) {
  if (pet.sleeping) pet.toggleLight();
  pet.sleepAuto = SLEEP_NONE;
  careUp();
  setClockAt(epoch);
  if (screenOff) screenPowerWhy(false, "touch");
  lastInteract = millis();
  for (int i = 0; i < 30; i++) step(200);   // any toast and hop run out
}
static void hatch(int dex, int lvlMinutes = -1) {
  pet.dbgHatchAs(dex, false);
  if (lvlMinutes >= 0) pet.ageMinutes = (uint32_t)lvlMinutes;
  for (int i = 0; i < 3; i++) { loop(); while (pet.hasLearnOffer()) pet.declineLearn(); }
  for (int i = 0; i < 40 && celebrating(); i++) { wait(250); loop(); }
}
static void tapRect(int x, int y, int w, int h) { onTap((int16_t)(x + w / 2), (int16_t)(y + h / 2)); }

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setenv("TP_TEXTLOG", LOG, 1);
  setup();
  for (int i = 0; i < 4; i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);
  emuFreezeClock(true);
  strcpy(pet.trainerName, "DENIS");
  char m[300];
  uiTileGo(2);

  printf("== 1: the greeting keeps the name when the head is clear (the poses it plays, 2 px of air)\n");
  {
    // (a) the rule, against the real frames: every frame drawn while the
    // greeting is up (the hop, then the planner) stays >= 2 rows under the pill
    struct { int dex; const char *who; } C[] = { { 25, "PIKACHU" }, { 143, "SNORLAX" }, { 2, "IVYSAUR" }, { 3, "VENUSAUR" },
                                                  { 8, "WARTORTLE" }, { 130, "GYARADOS" }, { 6, "CHARIZARD" }, { 7, "SQUIRTLE" },
                                                  { 1, "BULBASAUR" }, { 4, "CHARMANDER" } };
    int bad = 0, named2 = 0;
    std::string keeps;
    for (auto &c : C) {
      hatch(c.dex);
      awakeDay(DAY + 14 * 3600);
      strcpy(pet.trainerName, "DENIS");
      for (int i = 0; i < 4; i++) step(100);
      uiGreetHop();
      uiGreetSay(GR_BEST);
      int sp, w, h; int n = uiSayLayout(gSayText, &sp, &w, &h);
      bool named = strstr(gSayText, "DENIS") != nullptr;
      int lo = 999;
      for (int f = 0; f < 30 && uiSaying(); f++) { step(97); if (gPetBox.w > 0 && gPetBox.y < lo) lo = gPetBox.y; }
      int air = lo - (84 + h);
      snprintf(m, sizeof m, "%s: \"%s\" (%d line%s, ends y %d), greet top %d (all-pose top %d), drawn top %d: %d px of air%s",
               c.who, gSayText, n, n == 1 ? "" : "s", 84 + h - 1, uiGreetTopRow(), uiPetTopRow(), lo, air, named ? "" : " -- plain line");
      bool ok = lo == 999 || air >= 2;
      ck(ok, m);
      if (!ok) bad++;
      if (named && n == 2) { named2++; keeps += c.who; keeps += " "; }
    }
    snprintf(m, sizeof m, "the two-line named greeting is kept for: %s(%d of 10; PIKACHU must be one)", keeps.c_str(), named2);
    ck(keeps.find("PIKACHU") != std::string::npos && bad == 0, m);

    // (b) a hop while the greeting is up stays under the pill (the planner's
    // energetic hop, or a tap's reaction)
    // GYARADOS stands 3 px under the pill: its hop is what the hold is for
    for (int dex : { 25, 130, 4, 1 }) {
      hatch(dex);
      awakeDay(DAY + 14 * 3600);
      strcpy(pet.trainerName, "DENIS");
      for (int i = 0; i < 4; i++) step(100);
      uiGreetSay(GR_BEST);
      int sp, w, h; int nl = uiSayLayout(gSayText, &sp, &w, &h);
      static const uint8_t hop[] = { PMD_HOP };
      lifeReact(hop, 1, 2, PMD_IDLE);
      int lo = 999;
      for (int f = 0; f < 25 && uiSaying(); f++) { step(97); if (gPetBox.w > 0 && gPetBox.y < lo) lo = gPetBox.y; }
      snprintf(m, sizeof m, "%s hops while it greets (%d line%s to y %d): its top %d keeps >= 2 px of air",
               DEX_TBL[dex].name, nl, nl == 1 ? "" : "s", 84 + h - 1, lo);
      ck(lo != 999 && lo - (84 + h) >= 2, m);
    }

    // (c) census, Kanto: how many keep the name on two lines now vs the old
    // tallest-of-nine rule (informational, and it must not get worse)
    int oldKeep = 0, newKeep = 0, n = 0;
    for (int d = 1; d <= 151; d++) {
      pet.dbgHatchAs(d, false);
      while (pet.hasLearnOffer()) pet.declineLearn();
      careUp();
      loop(); render();
      if (!pmd.loaded) continue;
      n++;
      if (uiPetTopRow() - (84 + 46) >= 0) oldKeep++;
      if (uiGreetTopRow() - (84 + 46) >= 2) newKeep++;
    }
    snprintf(m, sizeof m, "Kanto (%d species): a two-line greeting keeps the name for %d now (old rule, 0 px of air: %d)", n, newKeep, oldKeep);
    ck(n > 100 && newKeep >= oldKeep, m);
  }

  printf("== 2: the streak badge has clear rows above the title plate (v13p: 4)\n");
  {
    int bad = 0, worstR2 = 0, lowest = 0;
    for (int pc : { 5, 87, 100 }) {
      g_emuBatPct = pc;
      int bx, by, bw, bh; uiBatteryPlateRect(&bx, &by, &bw, &bh);   // v13p: drawn spans
      for (unsigned st : { 1u, 9u, 12u, 99u, 365u }) {
        int x, y, w, h; uiStreakBox(st, &x, &y, &w, &h);
        for (int cx : { x, x + w - 1 }) for (int cy : { y, y + h - 1 }) {
          int r2 = (cx - 233) * (cx - 233) + (cy - 233) * (cy - 233);
          if (r2 > worstR2) worstR2 = r2;
          if (r2 > 229 * 229) bad++;
        }
        for (int row = y; row < y + h; row++) if (row >= by && row < by + bh) {
          int bl = bx + uiPlateRowInset(bw, bh, row - by), br = bx + bw - uiPlateRowInset(bw, bh, row - by);
          int sl = x + uiPlateRowInset(w, h, row - y), sr = x + w - uiPlateRowInset(w, h, row - y);
          if (sl < br + 4 && sr > bl - 4) bad++;
        }
        if (y + h - 1 > lowest) lowest = y + h - 1;
      }
    }
    g_emuBatPct = 87;
    int tn, tx, ty; uiHeaderTitleFit(5, &tn, &tx, &ty); const int titleTop = ty - 4;
    snprintf(m, sizeof m, "streak plate's lowest row %d, title plate from %d: %d clear row(s) (>= 4, v13p); battery (4 px) and glass clashes %d, furthest r %.1f",
             lowest, titleTop, titleTop - lowest - 1, bad, sqrt((double)worstR2));
    ck(titleTop - lowest - 1 >= 4 && bad == 0, m);
    // and on the frame: the plate's own pixels stop at its last row (the
    // column through its middle changes colour there and not after)
    hatch(25); awakeDay(DAY + 14 * 3600);
    pet.streak = 12;
    render();
    int x, y, w, h; uiStreakBox(12, &x, &y, &w, &h);
    const uint16_t *f = gfx->buffer();
    int cx = x + 19;   // between the flame and the digits: the plate alone
    uint16_t plate = f[(y + h / 2) * 466 + cx];
    bool inside = f[(y + h - 1) * 466 + cx] == plate, after = f[(y + h) * 466 + cx] != plate;
    snprintf(m, sizeof m, "on the frame: plate %04X at row %d, row %d is %04X (not the plate)", plate, y + h - 1, y + h, f[(y + h) * 466 + cx]);
    ck(inside && after, m);
  }

  // == 3 moved to v13n_test 3 (v13n): a victory day sends no visitor, so the
  // badge never stands between the pet and a visitor (it covered VENUSAUR
  // by 38 px here, and the row fits the lane for about 1 pair in 17)

  printf("== 4: the battle bag in a gym fight: usable items only (v13p: no balls)\n");
  {
    bag.clear();
    bag.add(IT_POKEBALL, 3); bag.add(IT_GREATBALL, 2); bag.add(IT_ULTRABALL, 1);
    bag.add(IT_POTION, 2); bag.add(IT_SUPERPOTION, 1); bag.add(IT_FULLHEAL, 1);
    hatch(6); awakeDay(DAY + 14 * 3600);
    startTrainerBattle(1, false); gymOpen = false; gymPick = false;
    btlMsgCount = 0; btlMenu = 3; btlBagPage = 0;
    int seenBall = 0, liveAfterBall = 0, total = 0;
    std::string order;
    for (uint8_t p = 0; p < btlBagPages(); p++) {
      btlBagPage = p;
      for (int c = 0; c < 4; c++) {
        int k = btlBagCellItem(c);
        if (k < 0) continue;
        total++;
        bool live = btlBagLive(k);
        if (!live) seenBall = 1; else if (seenBall) liveAfterBall++;
        order += live ? "U" : "b";
      }
    }
    btlBagPage = 0;
    bool page1 = true;   // every usable item is on page 1 (there are 3)
    for (int c = 0; c < 3; c++) { int k = btlBagCellItem(c); if (k < 0 || !btlBagLive(k)) page1 = false; }
    // v13p: the balls are left off the sheet entirely in a gym fight
    snprintf(m, sizeof m, "gym fight, 3 potions/heals and 3 balls: the sheet shows %s (U usable, b ball): the 3 usable on page 1, no ball (v13p)", order.c_str());
    ck(total == 3 && liveAfterBall == 0 && page1 && order == "UUU" && btlBagPages() == 1, m);
    // a wild fight: every ball is live, nothing is moved for being a ball
    battleOpen = false;
    bool st = startWildBattle(currentExploreRegion(), false);
    btlMsgCount = 0; btlMenu = 3; btlBagPage = 0;
    int live = 0;
    for (uint8_t p = 0; p < btlBagPages(); p++) { btlBagPage = p; for (int c = 0; c < 4; c++) { int k = btlBagCellItem(c); if (k >= 0 && btlBagLive(k)) live++; } }
    btlBagPage = 0;
    int first = btlBagCellItem(0);
    snprintf(m, sizeof m, "wild fight: all 6 live (%d), the bag's own order (first item %d is POKE BALL %d)", live, first, (int)IT_POKEBALL);
    ck(st && live == 6 && first == IT_POKEBALL, m);
    battleOpen = false; btlWild = false; btlMenu = 0;
    bag.clear();
  }

  printf("== 5: the side tabs never show on home\n");
  {
    hatch(25); awakeDay(DAY + 3 * 86400 + 10 * 3600);
    gLifeDay.flags |= LF_FIRST_VISIT;
    lifeVisitStart();   // v13n: in first; a victory day sends none
    lifeOnBattleEnd(true, 1, 0, false);
    int shown = 0, hits = 0, labels = 0, frames = 0;
    for (int i = 0; i < 40; i++) {
      if (i == 10) lifeEmote(1);
      if (i == 20) { uiGreetSay(GR_HI); }
      step(150);
      frame();
      frames++;
      if (uiPageTabsShown()) shown++;
      for (int dir = -1; dir <= 1; dir += 2) {
        int x, y, w, h; uiNavTabRect(dir, &x, &y, &w, &h);
        if (uiPagerTabAt((int16_t)(x + w / 2), (int16_t)(y + h / 2))) hits++;
      }
      for (auto &t : V) { unsigned a, b; char tail; if (sscanf(t.s.c_str(), "%u/%u%c", &a, &b, &tail) == 2) labels++; }
    }
    snprintf(m, sizeof m, "home with a visitor, an emote, a greeting and a victory day, %d frames: tabs shown %d, tab hits %d, page labels %d",
             frames, shown, hits, labels);
    ck(scr("main") && shown == 0 && hits == 0 && labels == 0, m);
  }

  printf("== 6: the shimmer never flashes on an evolve-ready creature\n");
  {
    // CHARMANDER evolves at 16. At level 20 the EVOLVE pill is up.
    hatch(4, 19 * 60);
    awakeDay(DAY + 4 * 86400 + 10 * 3600);
    pet.ageMinutes = 19 * 60;
    for (int i = 0; i < 5; i++) step(200);
    bool ready = pet.wantEvolveButton();
    uint32_t s0 = gLifeSeen[LB_SHIMMER_];
    int allowedWhileGreeting = 0;
    for (int k = 0; k < 6; k++) {
      uiGreetSay(GR_HI);   // the pill steps aside while it talks
      for (int i = 0; i < 25; i++) { watch(200); if (uiSaying() && !uiEvolvePillUp() && lifeShimmerAllowed()) allowedWhileGreeting++; }
      for (int i = 0; i < 50; i++) watch(200);
    }
    gShimOn = true; gShimAt = millis();   // and one started by hand is put out
    step(100);
    snprintf(m, sizeof m, "evolve-ready (%d), 90 s with 6 greetings hiding the pill: shimmer allowed %d times, drawn %u times",
             ready, allowedWhileGreeting, (unsigned)(gLifeSeen[LB_SHIMMER_] - s0));
    ck(ready && allowedWhileGreeting == 0 && gLifeSeen[LB_SHIMMER_] == s0, m);
    // control: three levels short of the gate, it does shimmer
    hatch(4, 12 * 60);
    awakeDay(DAY + 4 * 86400 + 11 * 3600);
    pet.ageMinutes = 12 * 60;
    uint32_t s1 = gLifeSeen[LB_SHIMMER_];
    for (int i = 0; i < 400 && gLifeSeen[LB_SHIMMER_] == s1; i++) { watch(200); }
    snprintf(m, sizeof m, "control: level %u, not ready (%d): the shimmer shows within 80 s (%u frames)",
             (unsigned)pet.level(), pet.wantEvolveButton(), (unsigned)(gLifeSeen[LB_SHIMMER_] - s1));
    ck(!pet.wantEvolveButton() && gLifeSeen[LB_SHIMMER_] > s1, m);
  }

  printf("== 7: the greeting and the emote bubbles, one at a time\n");
  {
    hatch(25); awakeDay(DAY + 5 * 86400 + 14 * 3600);
    uint32_t e0 = gLifeSeen[LB_EMOTE_];
    uiGreetSay(GR_HI);
    lifeEmote(1);   // a bubble asked for while it greets (a tap's heart, a level up)
    int both = 0, greetFrames = 0;
    for (int i = 0; i < 20 && uiGreeting(); i++) { uint32_t b = gLifeSeen[LB_EMOTE_]; step(100); greetFrames++; if (gLifeSeen[LB_EMOTE_] != b && uiGreeting()) both++; }
    snprintf(m, sizeof m, "greeting up %d frames with a bubble asked for: frames with both %d", greetFrames, both);
    ck(greetFrames > 5 && both == 0 && gLifeSeen[LB_EMOTE_] == e0, m);
    // the anniversary pairs its line with a heart on purpose (v13l): not a greeting
    void lifeAnnivFire(uint16_t day);
    lifeAnnivFire(7);
    uint32_t e1 = gLifeSeen[LB_EMOTE_];
    for (int i = 0; i < 5; i++) step(100);
    snprintf(m, sizeof m, "the anniversary's line keeps its heart (not a greeting): %u bubble frames", (unsigned)(gLifeSeen[LB_EMOTE_] - e1));
    ck(!uiGreeting() && gLifeSeen[LB_EMOTE_] > e1, m);
  }

  printf("== 8: a gym win through the results (R5), then home on a victory day\n");
  {
    hatch(6, 59 * 60); awakeDay(DAY + 6 * 86400 + 10 * 3600);
    gLifeDay.flags |= LF_FIRST_VISIT;
    gLifeDay.wonDay = 0;
    void lifeVisitorClear(); lifeVisitorClear();
    uiTileGo(5);
    startTrainerBattle(1, false); gymOpen = true; gymPick = false;
    int i = 0;
    for (; i < 300 && battleOpen && !btlWinUntil; i++) {
      if (btlMsgCount) { wait(450); battleTap(233, 300); continue; }
      btlFoe.hp = 1; btlYou.hp = btlYou.maxHp;
      int x, y, w, h;
      if (btlMenu == 0) { btlMenuCellRect(0, &x, &y, &w, &h); battleTap((int16_t)(x + w / 2), (int16_t)(y + h / 2)); }
      else if (btlMenu == 1) { btlCellRect(0, &x, &y, &w, &h); battleTap((int16_t)(x + w / 2), (int16_t)(y + h / 2)); }
      else btlMenu = 0;
      wait(450);
    }
    uint32_t v0 = gLifeSeen[LB_VICTORY_], vis0 = gLifeSeen[LB_VISIT_];
    frame();
    bool res = scr("win") && btlWinUntil;
    snprintf(m, sizeof m, "won through the real fight (%d steps): the results screen, a victory day set (wonDay %u, badge %u)",
             i, (unsigned)gLifeDay.wonDay, (unsigned)gLifeDay.wonBadge);
    ck(res && gLifeDay.wonDay && gLifeDay.wonBadge == 1, m);
    for (int k = 0; k < 10; k++) { wait(200); render(); }
    snprintf(m, sizeof m, "the results screen shows no home life (victory frames %u, visitor frames %u)",
             (unsigned)(gLifeSeen[LB_VICTORY_] - v0), (unsigned)(gLifeSeen[LB_VISIT_] - vis0));
    ck(gLifeSeen[LB_VICTORY_] == v0 && gLifeSeen[LB_VISIT_] == vis0, m);
    int ox, oy, ow, oh; resOkRect(&ox, &oy, &ow, &oh);
    battleTap((int16_t)(ox + ow / 2), (int16_t)(oy + oh / 2));
    ck(!battleOpen && scr("gym"), "OK goes back to the ladder (k's results flow)");
    gymOpen = false;
    while (pet.hasLearnOffer()) pet.declineLearn();
    uiTileGo(2);
    uint32_t emo = gLifeSeen[LB_EMOTE_];
    // (a level can come up on the way: its learn offer is declined, so the
    // screen under test stays home)
    for (int k = 0; k < 30; k++) { watch(200); while (pet.hasLearnOffer()) pet.declineLearn(); }
    printf("    (home: screen %s, mood %d, asleep %d, victory today %d, up %d, offer %d, energy %u)\n",
           SCREEN_NAME[uiCurrentScreen()], (int)pet.mood(), pet.sleeping, []{ bool lifeVictoryToday(); return lifeVictoryToday(); }(), lifeVictoryUp(),
           pet.hasLearnOffer(), (unsigned)pet.energy);
    snprintf(m, sizeof m, "home: the victory reaction (bubble frames %u) and the badge with its glint (victory frames %u)",
             (unsigned)(gLifeSeen[LB_EMOTE_] - emo), (unsigned)(gLifeSeen[LB_VICTORY_] - v0));
    ck(scr("main") && gLifeSeen[LB_EMOTE_] > emo && gLifeSeen[LB_VICTORY_] > v0, m);
  }

  printf("== 9: the night rule, then the dream, then the good morning\n");
  {
    hatch(25);
    awakeDay(DAY + 9 * 86400 + 19 * 3600);
    gDevPower = true;
    if (screenOff) screenPowerWhy(false, "touch");
    auto touch = [](int x, int y) {
      g_touchX = x; g_touchY = y; g_touchDown = true; emuFireInterrupt();
      for (int i = 0; i < 3; i++) { emuClockStep(30); loop(); }
      g_touchDown = false; emuFireInterrupt();
      for (int i = 0; i < 3; i++) { emuClockStep(30); loop(); }
    };
    auto run = [](uint32_t ms) { for (uint32_t t = 0; t < ms; t += 10000) { emuClockStep(10000); loop(); } };
    if (!pet.sleeping) pet.toggleLight();
    pet.sleepAuto = SLEEP_AUTO;
    setClockAt(DAY + 9 * 86400 + 23 * 3600);
    run(20000);
    int lx, ly; uiSleepButton(&lx, &ly);
    touch(lx, ly);   // woken at 23:00 ..
    bool up = !pet.sleeping;
    gDreamBerry = true; gDreamBerryCol = 0;   // .. and given its favourite berry
    bool dreamtAtNight = false;
    uint32_t slept = 0;
    for (uint32_t t = 0; t < 12 * 60000 && !slept; t += 10000) { run(10000); if (lifeDreaming()) dreamtAtNight = true; if (pet.sleeping) slept = (t + 10000) / 1000; }
    snprintf(m, sizeof m, "woken at 23:00, then nobody: back in bed after %u s (600..610), no dream at night", (unsigned)slept);
    ck(up && slept >= 600 && slept <= 610 && !dreamtAtNight, m);
    // the morning: the screen goes off for the night, on again at 07:30
    gDevPower = false;
    screenPowerWhy(true, "pwr");
    for (int h = 0; h < 8; h++) { setClockAt(DAY + 10 * 86400 + h * 3600); emuClockStep(3600 * 1000UL); pet.dbgTick(); }
    setClockAt(DAY + 10 * 86400 + 7 * 3600 + 30 * 60);
    pet.dbgTick();
    screenPowerWhy(false, "touch");
    lastInteract = millis();
    bool dream = false, dreamThenMorning = false, sayDuringDream = false, nightBed = false;
    for (int i = 0; i < 60; i++) {
      step(100);
      if (lifeDreaming()) { dream = true; if (uiSaying()) sayDuringDream = true; }
      else if (dream && uiSaying()) dreamThenMorning = true;
    }
    std::string said = gSayText;
    // and the rest of the morning with no touch: the night rule is a night rule
    for (int i = 0; i < 80; i++) { run(10000); if (pet.sleeping) nightBed = true; }
    snprintf(m, sizeof m, "07:30: the dream first (%d), no line over it (%d), then the morning (%d, \"%s\"); 13 min idle after, still up (%d)",
             dream, sayDuringDream, dreamThenMorning, said.c_str(), !nightBed);
    ck(dream && !sayDuringDream && dreamThenMorning && !nightBed, m);
  }

  printf("\n%s (%d failure%s)\n", fails ? "FAILED" : "all good", fails, fails == 1 ? "" : "s");
  return fails ? 1 : 0;
}
