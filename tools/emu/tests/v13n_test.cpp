// v13n: the proxy review's fixes on top of v13m.
//
//   1 the one-line named greetings (S_GR1_*): in all 6 languages, in their
//     row, and each one fits ONE line with every character's name
//   2 the three-step fallback (two-line named, one-line named, plain): every
//     Kanto species keeps the child's name on the best-friend line, and the
//     one-line pill clears the head on the real frames
//   3 a gym-badge day sends no visitor (a wild catch or a link win does not
//     stop them: F3a), a visitor already in makes the badge wait, and a
//     visitor on any other day stops clear of the HYG label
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
static const char *LOG = "v13n_test.tlog";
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
int lifeVisitorCanvasRight();
void uiCareLabelRect(int i, const char *label, int *x, int *y, int *w, int *h);
void lifeVisitorClear(); void lifeVisitorLeave();
int uiSafeHalfWidthFor(int y0, int y1);

// nobody touching, the screen held on (DEVPOWER): the visit scheduler's own
// conditions (it waits for LIFE_IDLE_MS with no tap), unlike watch()
static void idle(int ms) { gDevPower = true; if (screenOff) screenPowerWhy(false, "touch"); step(ms); }
static const char *KIDS[] = { "DENIS", "BOM", "DAMELI", "LEIA", "AIDAN" };   // the five characters
static const char *LN[] = { "ES", "EN", "FR", "DE", "IT", "PT" };

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setenv("TP_TEXTLOG", LOG, 1);
  setup();
  for (int i = 0; i < 4; i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);
  emuFreezeClock(true);
  strcpy(pet.trainerName, "DENIS");
  char m[400];
  uiTileGo(2);

  printf("== 1: the one-line named greetings, 6 languages\n");
  {
    // the measured one-line pill: how many size-2 characters it holds
    int max1 = 0;
    for (int n = 1; n < 40; n++) {
      std::string t(n, 'W'); int sp, w, h;
      if (uiSayLayout(t.c_str(), &sp, &w, &h) == 1) max1 = n;
    }
    int half = uiSafeHalfWidthFor(84, 84 + 26);
    snprintf(m, sizeof m, "the one-line pill holds %d characters (%d px of text, %d px pill, glass half-width %d at its corners)",
             max1, max1 * 12, max1 * 12 + 24, half);
    ck(max1 >= 22 && (max1 * 12 + 24) / 2 <= half, m);
    // row order: each new string is the one its enum names, in every row, and
    // the string before the block is still the anniversary's no-name line
    static const char *KW_BEST[] = { "amigo", "friend", "ami", "Freund", "cuore", "amigo" };
    static const char *KW_MESSY[] = { "sucio", "messy", "sale", "dreckig", "sporco", "sujo" };
    int bad = 0; std::string badTxt;
    for (int l = 0; l < LANG_COUNT; l++) {
      setLang((Lang)l);
      const char *b = T(S_GR1_BEST), *ms = T(S_GR1_MESSY), *prev = T(S_LIFE_ANNIVN_FMT);
      bool ok = b && ms && prev && strstr(b, KW_BEST[l]) && strstr(ms, KW_MESSY[l]) &&
                strstr(prev, "%u") && !strstr(prev, "%s");
      for (const char *s : { b, ms }) {
        if (!s) { ok = false; continue; }
        const char *p = strstr(s, "%s");
        if (!p || strstr(p + 1, "%") ) ok = false;           // exactly one %s, nothing else
        for (const char *c = s; *c; c++) if ((unsigned char)*c < 32 || (unsigned char)*c > 126) ok = false;
      }
      if (!ok) { bad++; badTxt += LN[l]; badTxt += " "; }
    }
    setLang(LANG_EN);
    snprintf(m, sizeof m, "S_GR1_BEST / S_GR1_MESSY in all 6 rows, in order, ASCII, one %%s each (%d STR_COUNT); bad rows: %s",
             (int)STR_COUNT, badTxt.empty() ? "none" : badTxt.c_str());
    ck(bad == 0 && S_GR1_MESSY == S_GR1_BEST + 1 && S_GR1_MESSY < STR_COUNT, m);   // v13p2 appends S_PICK_TEAM after them
    // every one-line form fits ONE line with each of the five characters' names
    Pet p; int over = 0, worst = 0; std::string ov;
    for (int l = 0; l < LANG_COUNT; l++) {
      setLang((Lang)l);
      for (const char *k : KIDS) {
        strcpy(p.trainerName, k);
        for (int g = 0; g < GR_COUNT; g++) {
          char b[64]; greetFormat(b, sizeof b, g, p, GF_ONE);
          int sp, w, h, n = uiSayLayout(b, &sp, &w, &h);
          if ((int)strlen(b) > worst) worst = (int)strlen(b);
          if (!strstr(b, k)) { over++; ov += std::string(" [") + LN[l] + "] " + b; continue; }
          if (g == GR_BEST || g == GR_MESSY) if (n != 1) { over++; ov += std::string(" [") + LN[l] + "] " + b; }
        }
      }
    }
    setLang(LANG_EN);
    snprintf(m, sizeof m, "6 languages x 5 names: every best-friend and messy one-line form fits one line, with the name (%d over:%s); longest %d chars",
             over, ov.c_str(), worst);
    ck(over == 0, m);
    // the audit: every named line, every language, every character: the name
    // fits in ONE line in its named or its one-line form, so no head can take
    // it away (a one-line pill clears every head: static_assert in the sketch)
    int lost = 0; std::string lostTxt; int longLost = 0;
    for (int l = 0; l < LANG_COUNT; l++) {
      setLang((Lang)l);
      for (int nm = 0; nm < 6; nm++) {
        const char *k = nm < 5 ? KIDS[nm] : "WWWWWWWWWWW";   // and the longest name the keyboard takes (11)
        strcpy(p.trainerName, k);
        for (int g = 0; g < GR_COUNT; g++) {
          char a[64], b[64]; int sp, w, h;
          greetFormat(a, sizeof a, g, p, GF_NAMED); greetFormat(b, sizeof b, g, p, GF_ONE);
          bool one = uiSayLayout(a, &sp, &w, &h) == 1 || uiSayLayout(b, &sp, &w, &h) == 1;
          if (!one) { if (nm < 5) { lost++; lostTxt += std::string(" [") + LN[l] + "] " + a; } else longLost++; }
        }
      }
    }
    setLang(LANG_EN);
    snprintf(m, sizeof m, "6 languages x 12 lines x 5 characters: lines that can lose the name on a tall creature %d%s (an 11-letter name: %d of 72, the plain line, as designed)",
             lost, lostTxt.c_str(), longLost);
    ck(lost == 0, m);
    // no trainer name: the one-line form is the plain line
    strcpy(p.trainerName, "TRAINER");
    char a[64], b[64];
    greetFormat(a, sizeof a, GR_BEST, p, GF_ONE); greetFormat(b, sizeof b, GR_BEST, p, GF_PLAIN);
    snprintf(m, sizeof m, "no name set: the one-line form is the plain line (\"%s\")", a);
    ck(!strcmp(a, b), m);
  }

  printf("== 2: the three steps keep the child's name (Kanto census)\n");
  {
    // (a) CHARIZARD (both kids have one): the one-line named line
    hatch(6); awakeDay(DAY + 14 * 3600);
    strcpy(pet.trainerName, "DENIS");
    uiGreetSay(GR_BEST);
    snprintf(m, sizeof m, "CHARIZARD (dex 6), DENIS, best friend: \"%s\"", gSayText);
    ck(!strcmp(gSayText, "My best friend, DENIS!"), m);
    // a clear head keeps the two-line line: PIKACHU
    hatch(25); awakeDay(DAY + 14 * 3600);
    strcpy(pet.trainerName, "DENIS");
    uiGreetSay(GR_BEST);
    { int sp, w, h; int n = uiSayLayout(gSayText, &sp, &w, &h);
      snprintf(m, sizeof m, "PIKACHU (a clear head) keeps the two-line line first: \"%s\" (%d lines)", gSayText, n);
      ck(!strcmp(gSayText, "You're my best friend, DENIS!") && n == 2, m); }
    // a name too long for the one-line line: the plain line, never half a name
    hatch(6); awakeDay(DAY + 14 * 3600);
    strcpy(pet.trainerName, "WWWWWWWWWWW");
    uiGreetSay(GR_BEST);
    snprintf(m, sizeof m, "CHARIZARD, an 11-letter name: \"%s\" (the plain line)", gSayText);
    ck(!strcmp(gSayText, "You're my best friend!"), m);

    // (b) the census: every Kanto species, the best-friend line, DENIS and BOM
    // in EN, and DENIS in all 6 languages; and the old two-step rule for scale
    int n = 0, keepEN[2] = { 0, 0 }, keepAll = 0, twoStep = 0;
    std::string miss;
    for (int d = 1; d <= 151; d++) {
      pet.dbgHatchAs(d, false);
      while (pet.hasLearnOffer()) pet.declineLearn();
      careUp();
      loop(); render();
      if (!pmd.loaded) continue;
      n++;
      setLang(LANG_EN);
      for (int k = 0; k < 2; k++) {
        const char *nm = k ? "BOM" : "DENIS";
        strcpy(pet.trainerName, nm);
        uiGreetSay(GR_BEST);
        if (strstr(gSayText, nm)) keepEN[k]++; else if (k == 0) miss += std::string(DEX_TBL[d].name) + " ";
      }
      // the old rule, two steps: named if it fits one line or the two-line pill clears the head
      { char b[64]; strcpy(pet.trainerName, "DENIS"); greetFormat(b, sizeof b, GR_BEST, pet);
        int sp, w, h, nl = uiSayLayout(b, &sp, &w, &h);
        if (nl == 1 || (nl == 2 && uiGreetTopRow() - (84 + h) >= 2)) twoStep++; }
      bool all = true;
      for (int l = 0; l < LANG_COUNT; l++) {
        setLang((Lang)l); strcpy(pet.trainerName, "DENIS");
        uiGreetSay(GR_BEST);
        if (!strstr(gSayText, "DENIS")) all = false;
      }
      if (all) keepAll++;
    }
    setLang(LANG_EN);
    strcpy(pet.trainerName, "DENIS");
    snprintf(m, sizeof m, "Kanto %d species, best-friend line: DENIS keeps the name on %d, BOM on %d, DENIS in all 6 languages on %d (two steps, v13m: %d)%s%s",
             n, keepEN[0], keepEN[1], keepAll, twoStep, miss.empty() ? "" : " -- lost: ", miss.c_str());
    ck(n == 151 && keepEN[0] == n && keepEN[1] == n && keepAll == n && twoStep < n, m);

    // (c) the real frames: the one-line pill and the head over the whole line,
    // on the tall creatures (the hop, then the planner)
    for (int dex : { 6, 143, 3, 2, 8 }) {
      hatch(dex); awakeDay(DAY + 14 * 3600);
      strcpy(pet.trainerName, "DENIS");
      int lo = 999;
      for (int r = 0; r < 6; r++) {
        for (int i = 0; i < 37; i++) watch(97);
        uiGreetHop(); uiGreetSay(GR_BEST);
        for (int f = 0; f < 30 && uiSaying(); f++) { step(97); if (gPetBox.w > 0 && gPetBox.y < lo) lo = gPetBox.y; }
      }
      int sp, w, h; int nl = uiSayLayout(gSayText, &sp, &w, &h);
      snprintf(m, sizeof m, "%s: \"%s\" (%d line, to y %d), head drawn as high as y %d over 6 greetings: %d px of air",
               DEX_TBL[dex].name, gSayText, nl, 84 + h - 1, lo, lo - (84 + h));
      ck(strstr(gSayText, "DENIS") && nl == 1 && lo != 999 && lo - (84 + h) >= 2, m);
    }
    // (d) the gate's SNORLAX question: its head does reach the greet-top row
    // in real greeting frames (a breathing frame of IDLE), so the two-line
    // pill (to y 129) would touch it: the rule counts a pose that plays
    hatch(143); awakeDay(DAY + 14 * 3600);
    strcpy(pet.trainerName, "DENIS");
    int top = uiGreetTopRow(), lo = 999, at = 0, frames = 0;
    for (int r = 0; r < 20; r++) {
      for (int i = 0; i < 37; i++) watch(97);
      uiGreetHop(); uiGreetSay(GR_BEST);
      for (int f = 0; f < 30 && uiSaying(); f++) { step(97); if (gPetBox.w > 0) { frames++; if (gPetBox.y < lo) lo = gPetBox.y; if (gPetBox.y == top) at++; } }
    }
    snprintf(m, sizeof m, "SNORLAX: greet-top row %d; real greeting frames reach y %d (%d of %d frames at it): two lines to y 129 would leave %d px",
             top, lo, at, frames, lo - 130);
    ck(lo == top && at > 0 && lo - 130 < 2, m);
  }

  printf("== 3: a victory day has no visitor; any other day it stops clear of HYG\n");
  {
    int hx, hy, hw, hh; uiCareLabelRect(3, T(S_BAR_HYG), &hx, &hy, &hw, &hh);
    int plateL = hx - 6;   // uiPlateText pads the text by 6 px
    for (int dex : { 25, 6, 143, 3, 4 }) {
      lifeVisitorClear();
      hatch(dex);
      awakeDay(DAY + 3 * 86400 + 10 * 3600);
      gLifeDay.flags |= LF_FIRST_VISIT;
      lifeOnBattleEnd(true, 1, 0, false);
      for (int i = 0; i < 10; i++) step(200);
      bool vic = lifeVictoryUp();
      bool came = lifeVisitStart();
      // and the scheduler: a certain visit (no first visit yet), 6 minutes of a kid watching
      gLifeDay.flags &= (uint8_t)~LF_FIRST_VISIT;
      int on = 0;
      for (int i = 0; i < 360 * 5; i++) { idle(200); if (lifeVisitorOn()) on++; }
      careUp();   // happy again after 6 min, so the badge shows
      uint32_t v0 = gLifeSeen[LB_VICTORY_];
      idle(200);
      snprintf(m, sizeof m, "%s: victory %d, a visitor asked in: %s; 6 min with a visit due: visitor frames %d; badge drawn %d",
               DEX_TBL[dex].name, vic, came ? "CAME" : "no", on, (int)(gLifeSeen[LB_VICTORY_] - v0));
      ck(vic && !came && on == 0 && gLifeSeen[LB_VICTORY_] > v0, m);
    }
    // the whole day, not only while the badge shows: eating on a victory
    // day hides the badge (not happy), and still no visitor comes
    {
      lifeVisitorClear();
      hatch(25);
      awakeDay(DAY + 3 * 86400 + 11 * 3600);
      lifeOnBattleEnd(true, 1, 0, false);
      pet.feedBerry(0);
      bool eat = pet.mood() == MOOD_EATING, up = lifeVictoryUp();
      bool came = lifeVisitStart();
      snprintf(m, sizeof m, "victory day while it eats (eating %d, badge up %d): a visitor asked in: %s", eat, up, came ? "CAME" : "no");
      ck(eat && !up && !came, m);
      lifeVisitorClear();
    }
    // F3a: a wild catch (or a link win) marks the victory day too, but draws
    // no badge: the day's due visit still comes. The results path calls
    // lifeOnBattleEnd(btlWon, btlTrainer, btlRegion, btlLink) with
    // btlTrainer -1 for a wild fight (startWildBattle) and btlLink for a link.
    {
      struct { const char *what; int8_t tr; bool link; } W[] = { { "a wild catch", -1, false }, { "a link win", 2, true } };
      int k = 0;
      for (auto &w : W) {
        lifeVisitorClear();
        hatch(25);
        awakeDay(DAY + (5 + k++) * 86400 + 10 * 3600);
        lifeOnBattleEnd(true, w.tr, 0, w.link);
        bool today = []{ bool lifeVictoryToday(); return lifeVictoryToday(); }();
        gLifeDay.flags &= (uint8_t)~LF_FIRST_VISIT;   // a visit is due
        int on = 0;
        for (int i = 0; i < 360 * 5 && !on; i++) { idle(200); if (lifeVisitorOn()) on++; }
        snprintf(m, sizeof m, "%s: a victory day (%d) with no badge (%d): the due visit still comes (%d)",
                 w.what, today, gLifeDay.wonBadge == 0xFF, on);
        ck(today && gLifeDay.wonBadge == 0xFF && on > 0, m);
      }
      lifeVisitorClear();
    }
    // the control: the next day, no win, the same due visit comes (the
    // mechanism, so "no visitor" above is the rule and not a dead scheduler)
    {
      lifeVisitorClear();
      hatch(25);
      awakeDay(DAY + 4 * 86400 + 10 * 3600);
      gLifeDay.flags &= (uint8_t)~LF_FIRST_VISIT;
      int on = 0, maxR = 0;
      for (int i = 0; i < 360 * 5 && !on; i++) { idle(200); if (lifeVisitorOn()) on++; }
      for (int i = 0; i < 20; i++) { watch(200); int r = lifeVisitorCanvasRight(); if (r > maxR) maxR = r; }
      snprintf(m, sizeof m, "control, no victory: the due visit comes (%d), %s; its canvas ends x %d, the HYG plate starts x %d: %d px",
               on, lifeVictoryUp() ? "victory UP?" : "no victory", maxR, plateL, plateL - maxR);
      ck(on > 0 && !lifeVictoryUp() && maxR > 0 && plateL - maxR >= 6, m);
      // a visitor already in when the day turns into a victory day (it was
      // hungry, then fed): the badge waits for it to go, then shows
      uint32_t v0 = gLifeSeen[LB_VICTORY_];
      lifeOnBattleEnd(true, 1, 0, false);
      for (int i = 0; i < 10; i++) watch(200);
      uint32_t during = gLifeSeen[LB_VICTORY_] - v0;
      bool vicUp = lifeVictoryUp(), visOn = lifeVisitorOn();
      lifeVisitorLeave();
      for (int i = 0; i < 40 && lifeVisitorOn(); i++) watch(200);
      uint32_t v1 = gLifeSeen[LB_VICTORY_];
      for (int i = 0; i < 5; i++) watch(200);
      snprintf(m, sizeof m, "victory with a visitor already in (%d, up %d): badge frames %u while it stays, %u after it left",
               visOn, vicUp, (unsigned)during, (unsigned)(gLifeSeen[LB_VICTORY_] - v1));
      ck(visOn && vicUp && during == 0 && gLifeSeen[LB_VICTORY_] > v1, m);
    }
    // and across visitors: 40 visits on ordinary days, every canvas stops 6 px or more short of the plate
    {
      int worst = 999, n = 0;
      for (int k = 0; k < 40; k++) {
        lifeVisitorClear();
        hatch(k % 2 ? 6 : 25);
        awakeDay(DAY + (10 + k) * 86400 + 10 * 3600);
        if (!lifeVisitStart()) continue;
        n++;
        int r = lifeVisitorCanvasRight();
        if (plateL - r < worst) worst = plateL - r;
      }
      lifeVisitorClear();
      snprintf(m, sizeof m, "%d visitors on ordinary days: the closest canvas edge to the HYG plate is %d px (>= 6)", n, worst);
      ck(n > 20 && worst >= 6, m);
    }
  }

  gDevPower = false;
  printf("%s\n", fails ? "FAILURES" : "all good");
  return fails ? 1 : 0;
}
