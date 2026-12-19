// v13l: more life. The pure rules (life.h) first, then a TIME-WARP through the
// real sketch: 8 days, 3 sessions a day, a kid tapping now and then. Every one
// of the 11 behaviours must reach the glass at least once (gLifeSeen counts
// where each is DRAWN), and every cap must hold the whole way:
//
//   visitors   <= 3 a day, >= 90 min apart, only 08-19h, never saved
//   unprompted (berry ask, yawn) <= 1 per 10 min of screen-on time
//   berry asks <= 3 a day
//   gifts      <= 1 a day, the first certain, skipped at full stacks (no overflow)
//   anniversary shown once, on the player's day 7
//
// A stress day with 12 sessions proves the visitor caps under pressure, and a
// last section taps the visitor: it is the WILD screen's fight, that species.
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "party.h"
#include "i18n.h"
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
void screenPowerWhy(bool off, const char *why);
void onTap(int16_t x, int16_t y);
int uiCareButtonAt(int x, int y);
void rtcSetEpoch(uint32_t e);
bool lifeVisitorOn(); int16_t lifeVisitorDex();
void lifeVisitorRect(int *x, int *y, int *w, int *h);
bool lifeVisitorHit(int16_t x, int16_t y);
void lifeOnBattleEnd(bool won, int8_t trainer, uint8_t region, bool link);
bool lifeGiftUp(); void lifeReact(const uint8_t *chain, uint8_t n, uint8_t hops, uint8_t then);
extern Pet pet; extern Inventory bag;
extern char gSayText[48];
extern uint32_t lastInteract;
extern bool battleOpen;
extern int16_t wildDex;
extern int g_emuBatPct;
extern LifeDay gLifeDay; extern LifeAnniv gLifeAnniv;
extern uint32_t gLifeSeen[]; extern uint32_t gLifeEmoteSeen[];
extern uint8_t gEmote; extern uint32_t gEmoteAt; extern uint32_t gLifeOnMs;
int lifePetCX(); int lifePetCY(); int lifePetTop(); int lifePetBottom();
extern uint8_t dimStage; extern int gLifeHopMax; extern int gLifeHopGround; extern int gLifeHopArt, gLifeHopIdle;
extern PmdMon pmd; extern bool gShimOn; extern uint32_t gShimAt; extern Arduino_Canvas *gfx;
void drawPetAct(PmdMon &m, uint8_t act, int cx, uint32_t t, bool loop, bool sil);
uint32_t pmdActTotalMs(const PmdAct &a);
void uiStreakBox(unsigned streak, int *x, int *y, int *w, int *h);
int uiPlateRowInset(int w, int h, int yy); void uiBatteryPlateRect(int *x, int *y, int *w, int *h);
int uiHeaderTitleFit(int len, int *shown, int *x, int *y);
void uiBatteryBox(int *x, int *y, int *w, int *h);
void uiMenuMarkRect(int *x, int *y, int *w, int *h);
bool uiEvolvePillUp(); bool uiEvolveHit(int x, int y);

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }

static const uint32_t DAY0 = 1764979200u;   // 2025-12-06 00:00 UTC, the home_* shots' day
static void setClockAt(uint32_t e) { rtcSetEpoch(e); pet.setClock(e); }

// ---- what the time-warp watches, every step ----
enum { B_VISIT, B_EMOTE, B_BERRY, B_LOOK, B_VICTORY, B_TEMPER, B_GIFT, B_DREAM, B_ANNIV, B_YAWN, B_SHIMMER, B_N };
static const char *BN[B_N] = { "visitor", "emote", "berry", "look", "victory", "temper", "gift", "dream", "anniversary", "yawn", "shimmer" };
struct Watch {
  bool visOn = false;
  std::vector<uint32_t> visitEpochs;   // when each visitor arrived
  uint8_t lastEmote = 0; uint32_t lastEmoteAt = 0;
  std::vector<uint32_t> unpromptedOnMs;   // screen-on ms at each berry ask / yawn
  int berryAsksToday = 0, worstBerryAsks = 0;
  int giftsToday = 0, worstGifts = 0;
  int annivShown = 0;
  std::string lastSay;
  int badHour = 0;
} W;
static const uint8_t EMO_BERRY_ = 7, EMO_BATTERY_ = 8;   // the sketch's EMO_* order

static void watchStep() {
  bool on = lifeVisitorOn();
  if (on && !W.visOn) {
    W.visitEpochs.push_back(pet.lastSeenEpoch);
    int h = (int)((pet.lastSeenEpoch / 3600) % 24);
    if (h < LIFE_VISIT_FROM_H || h >= LIFE_VISIT_TO_H) W.badHour++;
  }
  W.visOn = on;
  if (gEmote && (gEmote != W.lastEmote || gEmoteAt != W.lastEmoteAt)) {
    if (gEmote == EMO_BERRY_ || gEmote == EMO_BATTERY_) W.unpromptedOnMs.push_back(gLifeOnMs);
    if (gEmote == EMO_BERRY_) { W.berryAsksToday++; if (W.berryAsksToday > W.worstBerryAsks) W.worstBerryAsks = W.berryAsksToday; }
  }
  W.lastEmote = gEmote; W.lastEmoteAt = gEmoteAt;
  std::string say = gSayText;
  if (say != W.lastSay) {
    if (say.rfind("+1 ", 0) == 0) { W.giftsToday++; if (W.giftsToday > W.worstGifts) W.worstGifts = W.giftsToday; }
    if (say.find("Day ") == 0 && say.find("DENIS") != std::string::npos) W.annivShown++;
    W.lastSay = say;
  }
}
static void step(uint32_t ms) { emuClockStep(ms); loop(); render(); watchStep(); }

// The centre of care button i, found by asking the firmware's own hit test.
static void careCentre(int i, int *cx, int *cy) {
  long sx = 0, sy = 0, n = 0;
  for (int y = 300; y < 466; y += 2)
    for (int x = 0; x < 466; x += 2)
      if (uiCareButtonAt(x, y) == i) { sx += x; sy += y; n++; }
  *cx = n ? (int)(sx / n) : 233; *cy = n ? (int)(sy / n) : 420;
}
static void tapAt(int x, int y) { onTap((int16_t)x, (int16_t)y); lastInteract = millis(); }
static void tapPet() { tapAt(lifePetCX(), lifePetCY()); }

static void careUp(uint8_t food) {
  pet.fullness = food; pet.joy = pet.energy = pet.hygiene = 85; pet.poops = 0;
}
// One session: the screen on for `secs`, a tap every 20 s (so it never dims),
// a scene tap, optionally a favourite berry and a burst of five pets.
struct Sess { bool feedFav = false, burst = false, win = false; uint8_t food = 85; };
static void session(uint32_t epoch, uint32_t secs, const Sess &s) {
  setClockAt(epoch);
  pet.dbgTick();   // a night's sleep turns into the morning's wait
  careUp(pet.fullness < s.food ? pet.fullness : s.food);
  if (!pet.sleeping) careUp(s.food);
  pet.ageMinutes = 32 * 60;   // level 33: inside the shimmer's 6 levels before 36
  screenPowerWhy(false, "touch");
  lastInteract = millis();
  step(50);
  if (!pet.sleeping) careUp(s.food);
  if (s.win) lifeOnBattleEnd(true, 0, 0, false);   // back from a gym win, BOULDER
  int fx = 0, fy = 0;
  if (s.feedFav) careCentre(0, &fx, &fy);
  uint32_t t = 0, nextTap = 20000;
  int k = 0;
  bool fed = false, bursted = false;
  while (t < secs * 1000) {
    step(200); t += 200;
    if (t >= nextTap) {
      nextTap += 20000;
      switch (k++ % 3) {
        case 0: tapPet(); break;
        case 1: tapAt(130, 250); break;   // the scene, left of the creature: it looks
        default: tapAt(233, 150); break;  // the scene above it
      }
    }
    if (s.feedFav && !fed && t >= 30000) {
      fed = true;
      tapAt(fx, fy);   // the food tray
      step(50);
      int fav = pet.lovesBerry(0) ? 0 : pet.lovesBerry(1) ? 1 : 2;
      int bx, by; careCentre(fav, &bx, &by);
      tapAt(bx, by);   // its favourite
    }
    if (s.burst && !bursted && t >= 50000) {
      bursted = true;
      for (int i = 0; i < 5; i++) { tapPet(); step(200); t += 200; }
    }
  }
  screenPowerWhy(true, "pwr");
  step(50);
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  char m[300];

  printf("== 1: the rules (life.h)\n");
  {
    LifeDay d;
    uint32_t e = DAY0 + 9 * 3600;
    ck(lifeVisitRoll(d, e, 9, 1), "the first visit after install is certain (a losing roll still brings it)");
    lifeVisitCount(d, e);
    ck(!lifeVisitRoll(d, e + LIFE_VISIT_GAP_S - 1, 10, 0), "not inside 90 min, even on a winning roll");
    ck(lifeVisitRoll(d, e + LIFE_VISIT_GAP_S, 10, 0) && !lifeVisitRoll(d, e + LIFE_VISIT_GAP_S, 10, 1),
       "after 90 min: the 1-in-6 roll decides");
    lifeVisitCount(d, e + 6000); lifeVisitCount(d, e + 12000);
    ck(!lifeVisitRoll(d, e + 30000, 16, 0), "a fourth visit in a day never comes");
    LifeDay d2; d2.flags = LF_FIRST_VISIT;
    ck(lifeVisitRoll(d2, e, 15, 1) && !lifeVisitRoll(d2, e, 14, 1), "a day with none: the first chance after 15:00 is certain");
    lifeRollover(d, (uint16_t)(e / 86400 + 1));
    ck(d.visits == 0 && (d.flags & LF_FIRST_VISIT), "a new day zeroes the counters and keeps the flags");

    ck(lifeGiftPick(3, 0, 99) == 0 && lifeGiftPick(99, 5, 99) == 1 && lifeGiftPick(99, 99, 99) == -1,
       "gift: a ball, else a potion, else nothing (never past the stack cap)");
    LifeDay g;
    ck(lifeGiftRoll(g, 0, 99), "the first gift is certain");
    g.flags |= LF_FIRST_GIFT; g.gifts = 1;
    ck(!lifeGiftRoll(g, 100, 0), "one a day");

    ck(lifeAnnivMilestone(6) == 0 && lifeAnnivMilestone(7) == 7 && lifeAnnivMilestone(29) == 7 &&
       lifeAnnivMilestone(30) == 30 && lifeAnnivMilestone(100) == 100 && lifeAnnivMilestone(199) == 100 &&
       lifeAnnivMilestone(200) == 200 && lifeAnnivMilestone(345) == 300, "milestones: 7, 30, 100, then every 100");
    LifeAnniv a;
    ck(lifeDaysWith(a, 20000) == 1 && lifeDaysWith(a, 20006) == 7, "the first day with a clock is day 1");
    uint16_t due = lifeAnnivDue(a, 7);
    a.day = due;
    ck(due == 7 && lifeAnnivDue(a, 7) == 0 && lifeAnnivDue(a, 12) == 0 && lifeAnnivDue(a, 30) == 30,
       "each milestone once: day 7 shown, then nothing until day 30");
    char b[40];
    bool fit = lifeAnnivText(b, sizeof b, "Day %u with %s!", 100, "MAXIMILIANA");
    ck(!fit, "a name that does not fit is refused, never cut (MAXIMILIANA on day 100)");
    fit = lifeAnnivText(b, sizeof b, "Giorno %u con %s!", 30, "DENIS");
    ck(!fit, "\"Giorno 30 con DENIS!\" is 20 characters: refused, not \"DENI\"");
    fit = lifeAnnivText(b, sizeof b, "Day %u with %s!", 7, "DENIS");
    ck(fit && !strcmp(b, "Day 7 with DENIS!"), "\"Day 7 with DENIS!\" whole");
    fit = lifeAnnivText(b, sizeof b, "Giorno %u insieme!", 100, "");
    ck(fit, "every no-name line fits at day 100 (\"Giorno 100 insieme!\")");

    ck(lifeTemper(31, 1, 1, 1) == TEMPER_PROUD && lifeTemper(1, 31, 1, 1) == TEMPER_SHY &&
       lifeTemper(1, 1, 31, 1) == TEMPER_ENERGETIC && lifeTemper(1, 1, 1, 31) == TEMPER_LAZY &&
       lifeTemper(20, 20, 20, 20) == TEMPER_PROUD, "temperament: the highest IV, ties to the first");
    LifeIdleSplit sh = lifeIdleSplit(TEMPER_SHY);
    ck(sh.walk == 35 && sh.flair == 60 && sh.nap == 100, "shy keeps the old split exactly (35 / 60, no nap)");
    LifeIdleSplit lz = lifeIdleSplit(TEMPER_LAZY), en = lifeIdleSplit(TEMPER_ENERGETIC);
    ck(lz.walk < 35 && lz.nap < 100 && en.walk > 35, "lazy strolls less and naps; energetic strolls more");

    int worst = 0;
    for (uint32_t t = 0; t < 400; t++) { int l = lifeHopLift(t, LIFE_PET_HOP_MAX); if (l > worst) worst = l; }
    ck(worst == LIFE_PET_HOP_MAX, "the pet's hop lifts exactly to its cap (12 px), never past it");
    worst = 0;
    for (uint32_t t = 0; t < 400; t++) { int l = lifeHopLift(t, LIFE_VISITOR_HOP_MAX); if (l > worst) worst = l; }
    ck(worst == LIFE_VISITOR_HOP_MAX, "the visitor's hop: 8 px");
    ck(lifeHopLift(LIFE_HOP_MS, 12) == 0, "a hop ends on the ground");
    LifeVisitCtx c; c.home = c.screenOn = c.clockKnown = true; c.msSinceTap = 9000; c.msSinceWake = 60000;
    c.hour = 8; bool at8 = lifeVisitEligible(c);
    c.hour = 18; bool at18 = lifeVisitEligible(c);
    c.hour = 7; bool at7 = lifeVisitEligible(c);
    c.hour = 19; bool at19 = lifeVisitEligible(c);
    ck(at8 && at18 && !at7 && !at19, "visitors only 08:00-19:00");
    c.hour = 10; c.msSinceTap = 7000; bool soon = lifeVisitEligible(c);
    c.msSinceTap = 9000; c.dimmed = true; bool dim = lifeVisitEligible(c);
    ck(!soon && !dim, "not within 8 s of a tap, not on a dimmed screen");

    ck(!lifeShimmerWindow(true, 29, 36, false) && lifeShimmerWindow(true, 30, 36, false) &&
       !lifeShimmerWindow(true, 35, 36, true) && !lifeShimmerWindow(false, 35, 36, false),
       "shimmer: the last 6 levels before the gate, off with the EVOLVE pill up, off for a last form");
    ck(lifeYawnOk(14, false) && !lifeYawnOk(15, false) && !lifeYawnOk(5, true) && !lifeYawnOk(-1, false),
       "yawn: under 15 %, not charging, not without a battery");
    ck(lifeUnpromptedOk(false, 5, 0) && !lifeUnpromptedOk(true, 599999, 0) && lifeUnpromptedOk(true, 600000, 0),
       "unprompted: one per 10 min of screen-on time");
    LifeDay bd; bd.berryAsks = 2;
    ck(lifeBerryAskOk(bd, true, 50) && !lifeBerryAskOk(bd, false, 50) && !lifeBerryAskOk(bd, true, 60),
       "berry ask: only a known favourite, only when it is hungry");
    bd.berryAsks = 3;
    ck(!lifeBerryAskOk(bd, true, 10), "at most 3 asks a day");
  }

  setenv("TP_TEXTLOG", "life_test.tlog", 1);
  setup();
  for (int i = 0; i < 4; i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);
  emuFreezeClock(true);
  pet.dbgHatchAs(5, false);   // CHARMELEON: evolves at 36
  while (pet.hasLearnOffer()) pet.declineLearn();
  strcpy(pet.trainerName, "DENIS");
  pet.berryKnown = true;
  pet.careMistakes = 0;
  pet.ivAtk = 10; pet.ivDef = 10; pet.ivSpe = 10; pet.ivHp = 31;   // lazy for the first days
  uiTileGo(2);

  printf("== 2: the time-warp, 8 days x 3 sessions\n");
  {
    const uint32_t hours[3] = { 9 * 3600, 10 * 3600 + 45 * 60, 16 * 3600 };
    std::vector<uint32_t> perDayVisits;
    bool fullStackChecked = false, fullStackOk = true;
    for (int day = 0; day < 8; day++) {
      uint32_t base = DAY0 + day * 86400u;
      W.berryAsksToday = 0; W.giftsToday = 0;
      size_t visitsBefore = W.visitEpochs.size();
      if (day == 4) { pet.ivHp = 10; pet.ivDef = 31; }   // shy from here on
      if (day >= 5) g_emuBatPct = 10;                     // a low battery from day 6 on
      if (day == 6) {                                     // both gift stacks full
        bag.add(IT_POKEBALL, 99); bag.add(IT_POTION, 99);
      }
      for (int s = 0; s < 3; s++) {
        Sess ss;
        ss.feedFav = (s == 1 && day % 2 == 0);
        ss.burst = (day >= 4 && s == 0);
        ss.food = (s == 2) ? 50 : 85;   // the afternoon: hungry enough to ask for its berry
        ss.win = (day == 1 && s == 0);
        uint8_t balls = bag.count(IT_POKEBALL), pots = bag.count(IT_POTION);
        session(base + hours[s], 150, ss);
        if (day == 6) {
          fullStackChecked = true;
          if (bag.count(IT_POKEBALL) != balls || bag.count(IT_POTION) != pots || balls != 99 || pots != 99) fullStackOk = false;
        }
      }
      g_emuBatPct = 87;
      perDayVisits.push_back((uint32_t)(W.visitEpochs.size() - visitsBefore));
      // bedtime: 21:00, the screen off, it goes to bed
      setClockAt(base + 21 * 3600);
      pet.dbgTick(); pet.lastSeenEpoch += 60; pet.dbgTick();
    }
    for (int i = 0; i < B_N; i++) {
      snprintf(m, sizeof m, "%-12s surfaced %lu times", BN[i], (unsigned long)gLifeSeen[i]);
      ck(gLifeSeen[i] > 0, m);
    }
    uint32_t worstDay = 0;
    for (uint32_t v : perDayVisits) if (v > worstDay) worstDay = v;
    snprintf(m, sizeof m, "visitors: %zu in 8 days, at most %u in a day (cap 3)", W.visitEpochs.size(), worstDay);
    ck(worstDay <= LIFE_VISITS_PER_DAY && W.visitEpochs.size() >= 8, m);
    uint32_t closest = 0xFFFFFFFF;
    for (size_t i = 1; i < W.visitEpochs.size(); i++) {
      uint32_t g = W.visitEpochs[i] - W.visitEpochs[i - 1];
      if (g < closest) closest = g;
    }
    snprintf(m, sizeof m, "visitors never closer than 90 min (closest %u min)", closest / 60);
    ck(closest >= LIFE_VISIT_GAP_S, m);
    ck(W.badHour == 0, "no visitor outside 08:00-19:00");
    uint32_t tight = 0xFFFFFFFF;
    for (size_t i = 1; i < W.unpromptedOnMs.size(); i++) {
      uint32_t g = W.unpromptedOnMs[i] - W.unpromptedOnMs[i - 1];
      if (g < tight) tight = g;
    }
    snprintf(m, sizeof m, "unprompted emotes: %zu, never closer than 10 min of screen-on (closest %u s)",
             W.unpromptedOnMs.size(), tight == 0xFFFFFFFF ? 0 : tight / 1000);
    ck(W.unpromptedOnMs.size() >= 2 && tight >= LIFE_UNPROMPTED_GAP_MS, m);
    snprintf(m, sizeof m, "berry asks: at most %d in a day (cap 3)", W.worstBerryAsks);
    ck(W.worstBerryAsks <= LIFE_BERRY_ASKS_PER_DAY, m);
    snprintf(m, sizeof m, "gifts: at most %d in a day (cap 1)", W.worstGifts);
    ck(W.worstGifts <= LIFE_GIFTS_PER_DAY && W.worstGifts == 1, m);
    ck(fullStackChecked && fullStackOk, "both stacks at 99: the gift is skipped, nothing overflows");
    snprintf(m, sizeof m, "the anniversary was shown %d time(s) (once, on day 7)", W.annivShown);
    ck(W.annivShown == 1 && gLifeAnniv.day == 7, m);
  }

  printf("== 3: a stress day, 12 sessions 08:00-19:00\n");
  {
    uint32_t base = DAY0 + 20 * 86400u;
    size_t before = W.visitEpochs.size();
    for (int s = 0; s < 12; s++) {
      Sess ss;
      session(base + 8 * 3600 + s * 55 * 60, 120, ss);
    }
    size_t n = W.visitEpochs.size() - before;
    uint32_t closest = 0xFFFFFFFF;
    for (size_t i = before + 1; i < W.visitEpochs.size(); i++) {
      uint32_t g = W.visitEpochs[i] - W.visitEpochs[i - 1];
      if (g < closest) closest = g;
    }
    snprintf(m, sizeof m, "%zu visitors (cap 3), closest %u min apart (>= 90)", n, closest == 0xFFFFFFFF ? 999 : closest / 60);
    ck(n == LIFE_VISITS_PER_DAY && (n < 2 || closest >= LIFE_VISIT_GAP_S), m);
    ck(gLifeDay.visits == LIFE_VISITS_PER_DAY, "the stored count agrees");
  }

  printf("== 3b: the pet's hop stays in place, under its cap and under the line, and never cuts to the ground\n");
  {
    // PIKACHU has room above it; a 6x CHARIZARD's HOP frames are taller than its
    // standing pose; the ELLO line has no HOP art at all (the idle pose is lifted)
    const int16_t dexes[3] = { 25, 6, 1026 };
    for (int16_t dx : dexes) {
      setClockAt(DAY0 + 22 * 86400u + 11 * 3600);
      pet.dbgHatchAs(dx, false);
      while (pet.hasLearnOffer()) pet.declineLearn();
      pet.ageMinutes = 11 * 60;
      careUp(85); pet.ivAtk = 31; pet.ivDef = pet.ivSpe = pet.ivHp = 5;
      screenPowerWhy(false, "touch"); lastInteract = millis();
      for (int i = 0; i < 30; i++) step(100);
      int top = 999; gLifeHopMax = 0; gLifeHopGround = 0; gLifeHopArt = gLifeHopIdle = 0;
      for (int k = 0; k < 6; k++) {
        static const uint8_t hop[] = { 8 };   // PMD_HOP: what a gift, a level up or its berry plays
        lifeReact(hop, 1, 2, 0);
        for (int i = 0; i < 40; i++) {
          emuClockStep(10); loop(); render();
          if (lifePetTop() && lifePetTop() < top) top = lifePetTop();
        }
      }
      snprintf(m, sizeof m, "dex %d: feet lifted %d px (8..12), no ground frame mid-hop (%d), top at y %d (line 112)",
               dx, gLifeHopMax, gLifeHopGround, top);
      ck(gLifeHopMax >= 8 && gLifeHopMax <= LIFE_PET_HOP_MAX && gLifeHopGround == 0 && top >= 112, m);
      // with the EVOLVE pill down only the status line bounds it: CHARIZARD hops in
      // its own HOP art (not the lifted standing pose); ELLO has none and lifts it
      bool artOk = dx == 1026 ? (gLifeHopArt == 0 && gLifeHopIdle > 0) : (gLifeHopArt > 0 && gLifeHopIdle == 0);
      snprintf(m, sizeof m, "dex %d: %d frames from its HOP art, %d from the lifted standing pose", dx, gLifeHopArt, gLifeHopIdle);
      ck(artOk, m);
      screenPowerWhy(true, "pwr"); step(50);
    }
  }

  printf("== 3b2: with the EVOLVE pill up, a hop never reaches the pill's hit area\n");
  {
    struct { int16_t dex; int lvl; } E[] = { { 1026, 16 }, { 4, 16 }, { 7, 16 }, { 1, 16 }, { 5, 36 }, { 2, 32 } };
    int tested = 0, lifted = 0, overlap = 0;
    for (auto &e : E) {
      setClockAt(DAY0 + 22 * 86400u + 11 * 3600);
      pet.dbgHatchAs(e.dex, false);
      while (pet.hasLearnOffer()) pet.declineLearn();
      if (pet.sleeping) pet.toggleLight();
      pet.ageMinutes = (uint32_t)(e.lvl - 1) * MINUTES_PER_LEVEL;
      pet.fullness = pet.joy = pet.energy = pet.hygiene = 80; pet.careMistakes = 0;
      screenPowerWhy(false, "touch"); lastInteract = millis();
      for (int i = 0; i < 80; i++) { step(100); lastInteract = millis(); }   // past any medal
      while (pet.hasLearnOffer()) pet.declineLearn();
      if (!uiEvolvePillUp()) continue;
      tested++; gLifeHopMax = 0;
      for (int k = 0; k < 4; k++) {
        static const uint8_t hop[] = { 8 };
        lifeReact(hop, 1, 2, 0);
        for (int i = 0; i < 40; i++) {
          emuClockStep(10); loop(); render();
          if (!uiEvolvePillUp()) continue;
          int x = lifePetCX(), top = lifePetTop();
          for (int dx = -40; dx <= 40; dx += 4) if (uiEvolveHit(x + dx, top)) overlap++;
        }
      }
      if (gLifeHopMax > 0) lifted++;
      screenPowerWhy(true, "pwr"); step(50);
    }
    snprintf(m, sizeof m, "%d evolve-ready creatures hopped (%d left the ground): %d top-row points answered as EVOLVE", tested, lifted, overlap);
    ck(tested >= 3 && lifted >= 1 && overlap == 0, m);
    // leave what 3b left (an ELLO at level 12, nothing to evolve): the visitor
    // sections after this one need a home with no EVOLVE pill
    pet.dbgHatchAs(1026, false);
    while (pet.hasLearnOffer()) pet.declineLearn();
    pet.ageMinutes = 11 * 60; careUp(85);
  }

  printf("== 3f: no frame of any home action floats more than the hop's 12 px\n");
  {
    setClockAt(DAY0 + 22 * 86400u + 11 * 3600);
    pet.dbgHatchAs(25, false);   // PIKACHU: its idle's arms-up frame floated 36 px over its shadow
    while (pet.hasLearnOffer()) pet.declineLearn();
    screenPowerWhy(false, "touch"); lastInteract = millis();
    for (int i = 0; i < 10; i++) step(100);
    int worst = 0, worstAct = -1;
    for (uint8_t act = 0; act < 12; act++) {
      if (!pmd.has(act) || act == 1 || act == 2) continue;   // the walks move, they do not jump
      uint32_t tot = pmdActTotalMs(pmd.acts[act]);
      for (uint32_t t = 0; t < tot; t += 10) {
        drawPetAct(pmd, act, 233, t, false, false);
        int air = 304 - lifePetBottom();   // PET_GROUND
        if (air > worst) { worst = air; worstAct = act; }
      }
    }
    snprintf(m, sizeof m, "PIKACHU: the most air under its feet is %d px (act %d), <= 12", worst, worstAct);
    ck(worst <= LIFE_PET_HOP_MAX && worst > 0, m);
    screenPowerWhy(true, "pwr"); step(50);
  }

  printf("== 3g: the shimmer can be seen: the creature itself flashes at the peak\n");
  {
    setClockAt(DAY0 + 22 * 86400u + 11 * 3600);
    pet.dbgHatchAs(25, false);
    while (pet.hasLearnOffer()) pet.declineLearn();
    careUp(85);
    screenPowerWhy(false, "touch"); lastInteract = millis();
    for (int i = 0; i < 10; i++) step(100);
    gShimOn = false; render();
    int bx = lifePetCX() - 60, by = lifePetTop(), bw = 120, bh = lifePetBottom() - lifePetTop();
    std::vector<uint16_t> off(gfx->buffer(), gfx->buffer() + 466 * 466);
    gShimOn = true; gShimAt = millis() - 500; render();
    const uint16_t *on = gfx->buffer();
    long sum = 0, n = 0;
    for (int y = by; y < by + bh; y++)
      for (int x = bx; x < bx + bw; x++) {
        uint16_t a = off[y * 466 + x], c = on[y * 466 + x];
        if (a == c) continue;
        int d = abs((int)((a >> 11) & 31) - (int)((c >> 11) & 31)) * 8 + abs((int)((a >> 5) & 63) - (int)((c >> 5) & 63)) * 4 +
                abs((int)(a & 31) - (int)(c & 31)) * 8;
        sum += d; n++;
      }
    snprintf(m, sizeof m, "at the peak %ld px of the creature change, mean %ld per pixel (RGB sum, >= 60)", n, n ? sum / n : 0);
    ck(n > 2000 && n && sum / n >= 60, m);
    gShimOn = false;
    screenPowerWhy(true, "pwr"); step(50);
  }

  printf("== 3h: the streak badge clears the battery (4 px) and the title (4 rows), on the glass\n");
  {
    int bad = 0, worstR2 = 0;
    for (int pc : { 87, 100, 5 }) {
      g_emuBatPct = pc;
      // v13p: the battery's plate and the streak's as DRAWN (their rounded
      // corners from uiPlateRowInset): >= 4 px apart on every row they share
      int bx, by, bw, bh; uiBatteryPlateRect(&bx, &by, &bw, &bh);
      int mx, my, mw, mh; uiMenuMarkRect(&mx, &my, &mw, &mh);
      int tn, tx, ty; uiHeaderTitleFit(5, &tn, &tx, &ty); const int titleTop = ty - 4;   // uiPlateText's pad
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
          if (sl < br + 4 && sr > bl - 4) bad++;                                 // the battery, 4 px of air
        }
        if (x < mx + mw + 5 && x + w > mx - 5) bad++;                            // the menu handle
        if (y + h - 1 > titleTop - 5) bad++;   // the title plate, 4 clear rows between (v13p)
      }
    }
    g_emuBatPct = 87;
    snprintf(m, sizeof m, "streaks 1..365 with the battery at 5, 87 and 100 %%: %d clash, furthest corner r %.1f (<= 229)", bad, sqrt((double)worstR2));
    ck(bad == 0, m);
  }

  printf("== 3c: a visitor leaves when the screen dims, and never survives a screen-off\n");
  {
    setClockAt(DAY0 + 23 * 86400u + 9 * 3600);
    careUp(85);
    step(50); gLifeDay.flags &= ~LF_FIRST_VISIT;   // make this one certain (the "first ever" rule)
    screenPowerWhy(false, "touch"); lastInteract = millis();
    bool came = false;
    for (int i = 0; i < 300 && !came; i++) { step(200); came = lifeVisitorOn(); }
    for (int i = 0; i < 20; i++) step(200);
    bool stayed = lifeVisitorOn();
    for (int i = 0; i < 200 && dimStage == 0; i++) step(200);
    for (int i = 0; i < 10; i++) step(200);
    snprintf(m, sizeof m, "came, stood, and walked off when the screen dimmed (came %d stayed %d dim %d on %d)", came, stayed, dimStage, lifeVisitorOn());
    ck(came && stayed && dimStage >= 1 && !lifeVisitorOn(), m);
    lastInteract = millis(); step(200);
    // a second one (a new day), then the screen goes off with it there
    setClockAt(DAY0 + 24 * 86400u + 9 * 3600);
    step(50); gLifeDay.flags &= ~LF_FIRST_VISIT;
    came = false;
    for (int i = 0; i < 300 && !came; i++) { step(200); came = lifeVisitorOn(); if (dimStage) lastInteract = millis() - 9000; }
    screenPowerWhy(true, "pwr");
    ck(came && !lifeVisitorOn(), "a screen-off takes it away at once");
  }

  printf("== 3d: a whole happy morning brings one gift, not one per chance\n");
  {
    setClockAt(DAY0 + 25 * 86400u + 8 * 3600);
    careUp(90); pet.bond = 100;
    bag.clear(); bag.add(IT_POKEBALL, 10); bag.add(IT_POTION, 10);
    step(50);
    gLifeDay.flags |= LF_FIRST_GIFT | LF_FIRST_VISIT;   // past the certain first one: rolls only
    screenPowerWhy(false, "touch"); lastInteract = millis();
    int before = bag.count(IT_POKEBALL) + bag.count(IT_POTION);
    for (int i = 0; i < 20 * 60 * 5; i++) {               // 20 min of screen-on, never dim
      step(200);
      if (i % 50 == 0) { careUp(90); lastInteract = millis(); }
    }
    int got = bag.count(IT_POKEBALL) + bag.count(IT_POTION) - before;
    snprintf(m, sizeof m, "20 min awake at %u%%+ a 4 s check: %d gift(s) (cap 1), stored %u", (unsigned)(LIFE_GIFT_PCT + 10), got, gLifeDay.gifts);
    ck(got == 1 && gLifeDay.gifts == 1, m);
    screenPowerWhy(true, "pwr"); step(50);
  }

  printf("== 3e: a tap on the scene turns it toward the tap, and only a tap does\n");
  {
    setClockAt(DAY0 + 26 * 86400u + 20 * 60 + 7 * 3600);   // 07:20: before visiting hours
    careUp(90);
    screenPowerWhy(false, "touch"); lastInteract = millis();
    for (int i = 0; i < 40; i++) step(100);
    ck(!lifeVisitorOn(), "(nobody visiting: nothing else turns it)");
    uint32_t idle0 = gLifeSeen[3 /* look */];
    for (int i = 0; i < 20; i++) step(100);
    uint32_t idle = gLifeSeen[3 /* look */] - idle0;
    int px = lifePetCX();
    int tx = px > 233 ? px - 110 : px + 110;
    uint32_t a = gLifeSeen[3 /* look */];
    tapAt(tx, 200);
    for (int i = 0; i < 5; i++) step(100);
    uint32_t looked = gLifeSeen[3 /* look */] - a;
    snprintf(m, sizeof m, "untouched it does not turn (%u frames); a tap at x %d turns it (%u frames)", idle, tx, looked);
    ck(idle == 0 && looked > 0, m);
    screenPowerWhy(true, "pwr"); step(50);
  }

  printf("== 4: tapping the visitor is the wild fight\n");
  {
    uint32_t base = DAY0 + 21 * 86400u;
    setClockAt(base + 9 * 3600);
    careUp(85);
    step(50); gLifeDay.flags &= ~LF_FIRST_VISIT;   // certain, not a 1-in-6 roll the RNG may not grant
    screenPowerWhy(false, "touch");
    lastInteract = millis();
    bool came = false;
    for (int i = 0; i < 300 && !came; i++) { step(200); came = lifeVisitorOn(); if (i % 60 == 59) lastInteract = millis() - 9000; }
    for (int i = 0; i < 20; i++) step(200);   // it walks in and stands
    ck(came, "a visitor came");
    int x, y, w, h; lifeVisitorRect(&x, &y, &w, &h);
    long dx = x + w - 233, dy = y - 233;
    ck(x + w <= LIFE_VISIT_RIGHT + LIFE_VISIT_HIT / 2 && dx * dx + dy * dy <= 233L * 233, "its tap area is inside the glass, left of x 360");
    int16_t dex = lifeVisitorDex();
    ck(!lifeVisitorHit(lifePetCX(), lifePetCY()), "a tap on the pet is the pet's, not the visitor's");
    int hits = 0, hx = 0, hy = 0;
    for (int yy = y; yy < y + h; yy += 2)
      for (int xx = x; xx < x + w; xx += 2)
        if (lifeVisitorHit(xx, yy)) { hits++; hx += xx; hy += yy; }
    snprintf(m, sizeof m, "its tap area is not all under the pet (%d of %d points answer)", hits, (w / 2) * (h / 2));
    ck(hits >= (w / 2) * (h / 2) / 4, m);
    if (hits) tapAt(hx / hits, hy / hits);
    snprintf(m, sizeof m, "a tap on it opens the fight with that species (visitor %d, fight %d)", dex, wildDex);
    ck(battleOpen && wildDex == dex && dex > 0 && !lifeVisitorOn(), m);
  }

  printf("== 5: nothing of it is in the save\n");
  {
    Preferences p;
    p.begin("tamapoke", true);
    ck(!p.isKey(LIFE_KEY_DAY) && !p.isKey(LIFE_KEY_ANNIV), "the counters live in their own namespace, not the save's");
    p.end();
    Preferences q;
    q.begin(LIFE_NVS_NS, true);
    ck(q.getBytesLength(LIFE_KEY_DAY) == sizeof(LifeDay), "and they are stored there");
    q.end();
  }

  printf(fails ? "\n%d FAILED\n" : "\nall good\n", fails);
  return fails ? 1 : 0;
}
