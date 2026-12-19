// v13j: where v13g (EVOLVE pill, bar hint, RUN confirm), v13h (bedtime,
// greeting, good morning) and v13i (Pokedex SEEN) meet. Each lane's own suite
// proves its feature alone; these prove the features do not step on each other.
//
//   1 no greeting covers the EVOLVE pill: while the creature talks the pill
//     steps aside (not drawn, not live), the same way it does for a medal
//   2 the bedtime hold covers the RUN confirm dialog: 20:00 with RUN asked
//     does not start the sleepy beat, put it to bed, or close the question
//   3 a wild foe met at night still marks SEEN, asleep or up late
//   4 the good morning toast and the use-the-bar hint never share a frame
//   5 no "up all night" (NIGHT_IDLE_BED_MS): with the screen held on (DEVPOWER),
//     a whole night drains nothing; a creature a kid woke at 23:00 is back in
//     bed 10 minutes after the last touch; the day with the screen held on
//     drains as before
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
#include "link.h"
#include "sdmon.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
uint32_t g_seed = 13; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0; volatile bool g_touchDown = false;
void FakeESP::restart() { exit(0); }
// a console you can type into: section 5 sends commands while nobody touches it
static std::vector<std::string> gIn;
int FakeSerial::available() { return gIn.empty() ? 0 : 1; }
String FakeSerial::readStringUntil(char) {
  if (gIn.empty()) return String("");
  std::string l = gIn.front(); gIn.erase(gIn.begin()); return String(l.c_str());
}

void setup(); void render(); void loop();
void emuFreezeClock(bool on); void emuClockStep(uint32_t ms);
void uiTileGo(int i);
void screenPowerWhy(bool off, const char *why);
void rtcSetEpoch(uint32_t e);
bool uiSaying(); bool celebrating(); const char *statusMsg();
bool uiEvolvePillUp(); bool uiEvolveHit(int x, int y);
void uiEvolvePillRect(int *x, int *y, int *w, int *h);
int uiSayLayout(const char *t, int *split, int *pillW, int *pillH);
void uiCelebrationBand(int *top, int *bot);
extern char gSayText[48];
extern Pet pet;
extern Arduino_Canvas *gfx;
extern bool battleOpen, btlWild, cardOpen;
extern uint8_t btlMenu, btlMsgCount;
extern int16_t wildDex;
bool startWildBattle(uint8_t region, bool hard); uint8_t currentExploreRegion();
void startTrainerBattle(uint8_t idx, bool hard);
void battleTap(int16_t x, int16_t y);
void btlMenuCellRect(int i, int *x, int *y, int *w, int *h);
void uiConfirmRects(int *b1x, int *b2x, int *y, int *w, int *h);
bool uiBtlLeaveAsking();
void uiNavRefuseSideways(int dir);
bool uiNavBackShown();
bool uiBarHintShowing(); void uiBarHintReset();
void uiBarHintRect(int *x, int *y, int *w, int *h);
void emuFireInterrupt(); int uiSleepButton(int *cx, int *cy);
extern bool gDevPower, screenOff;
int uiPetTopRow(); void uiGreetSay(uint8_t line);
struct PetBox { int16_t x, y, w, h; }; extern PetBox gPetBox;
extern bool galleryOpen; extern int16_t galleryDetail; extern PmdMon galleryPmd;

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }
static const char *LOG = "v13j_test.tlog";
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
static bool printed(const char *s) { for (auto &t : V) if (t.s == s) return true; return false; }
// any printed line that is a piece (>= 4 letters) of what the creature says:
// a two-line greeting prints as two lines
static bool sayPrinted() {
  if (!gSayText[0]) return false;
  for (auto &t : V) if (t.s.size() >= 4 && strstr(gSayText, t.s.c_str())) return true;
  return false;
}

static const uint32_t DAY = 1764979200u;   // the home_* shots' day (00:00)
static void setClockAt(uint32_t e) { rtcSetEpoch(e); pet.setClock(e); }
static void offFor(uint32_t ms) {
  screenPowerWhy(true, "pwr");
  emuClockStep(ms);
  screenPowerWhy(false, "touch");
}
static void wait(int ms) { emuClockStep((uint32_t)ms); }
static void tapCell(int i) {
  int x, y, w, h; btlMenuCellRect(i, &x, &y, &w, &h);
  battleTap((int16_t)(x + w / 2), (int16_t)(y + h / 2));
}
static void tapConfirm(bool yes) {
  int x1, x2, y, w, h; uiConfirmRects(&x1, &x2, &y, &w, &h);
  battleTap((int16_t)((yes ? x1 : x2) + w / 2), (int16_t)(y + h / 2));
}
static void settleMenu() {
  for (int i = 0; i < 20 && btlMsgCount; i++) { wait(400); battleTap(233, 300); }
  wait(400);
}
static void awakeDay(uint32_t epoch) {
  if (pet.sleeping) pet.toggleLight();
  pet.sleepAuto = SLEEP_NONE;
  pet.poops = 0;
  pet.fullness = pet.joy = pet.energy = pet.hygiene = 80;
  pet.careMistakes = 0;
  setClockAt(epoch);
  wait(3000); wait(3000);   // any toast and hop run out
}
static void plainPet() {
  pet.dbgHatchAs(6, false);
  while (pet.hasLearnOffer()) pet.declineLearn();
  for (int i = 0; i < 40 && celebrating(); i++) { wait(250); loop(); }
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setenv("TP_TEXTLOG", LOG, 1);
  setup();
  for (int i = 0; i < 4; i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);
  emuFreezeClock(true);
  strcpy(pet.trainerName, "DENIS");
  char m[260];

  printf("== 1: no greeting covers the EVOLVE pill\n");
  {
    uiTileGo(2);
    pet.dbgHatchAs(DEX_ELLO, false);
    while (pet.hasLearnOffer()) pet.declineLearn();
    awakeDay(DAY + 14 * 3600);
    for (int i = 0; i < 4; i++) loop();
    pet.ageMinutes = (uint32_t)15 * MINUTES_PER_LEVEL;
    pet.fullness = pet.joy = pet.energy = pet.hygiene = 80; pet.careMistakes = 0;
    for (int i = 0; i < 40 && celebrating(); i++) { wait(250); loop(); }
    ck(pet.wantEvolveButton() && uiEvolvePillUp(), "ELLO at 16, stats 80, no medal showing: the EVOLVE pill is up");
    wait(100); frame();
    const char *evo = T(S_EVO_TAP);
    ck(printed(evo), "and drawn (its word on the glass)");
    // the two pills share a band: this is what the rule is for
    int px, py, pw, ph; uiEvolvePillRect(&px, &py, &pw, &ph);
    int top, bot; uiCelebrationBand(&top, &bot);
    snprintf(m, sizeof m, "the greeting's band (y %d..%d) and the pill (y %d..%d) overlap", top, bot - 1, py, py + ph - 1);
    ck(top < py + ph && py < bot, m);

    for (int round = 0; round < 2; round++) {
      // a medal the last loop() earned shares the band too: let it finish
      for (int i = 0; i < 4; i++) loop();
      for (int i = 0; i < 40 && celebrating(); i++) { wait(250); loop(); }
      if (round == 0) offFor(4 * 60 * 1000);               // the wake greeting
      else { pet.goodMorning = true; loop(); }             // the good morning toast
      const char *what = round == 0 ? "the wake greeting" : "the good morning";
      snprintf(m, sizeof m, "%s is said (\"%s\") while the creature can evolve", what, gSayText);
      ck(uiSaying() && pet.wantEvolveButton(), m);
      ck(!uiEvolvePillUp() && !uiEvolveHit(px + pw / 2, py + ph / 2),
         "the pill steps aside: not up, and its centre is not live");
      // every frame of the 2.5 s: never both
      int both = 0, sayFrames = 0, pillFrames = 0, pillAfter = 0, statusUnder = 0;
      for (int t = 0; t < 3200; t += 100) {
        wait(100); frame();
        bool s = sayPrinted() && uiSaying(), p = printed(evo);
        if (printed(statusMsg())) statusUnder++;   // the band is taken: by the words, then the pill
        if (s) sayFrames++;
        if (p) pillFrames++;
        if (s && p) both++;
        if (!uiSaying() && p && uiEvolvePillUp()) pillAfter++;
      }
      snprintf(m, sizeof m, "%s: %d frames with the words, %d with the pill, %d with both (0)", what, sayFrames, pillFrames, both);
      ck(both == 0 && sayFrames > 0, m);
      snprintf(m, sizeof m, "%s: the status line (\"%s\") stands down in every frame (%d printed it)", what, statusMsg(), statusUnder);
      ck(statusUnder == 0, m);
      ck(pillAfter > 0 && uiEvolvePillUp() && uiEvolveHit(px + pw / 2, py + ph / 2),
         "when the words are done the pill is back, drawn and live");
    }
  }

  printf("== 2: the bedtime hold covers the RUN confirm dialog\n");
  {
    uiTileGo(2);
    plainPet();
    awakeDay(DAY + 19 * 3600);
    startTrainerBattle(3, false); settleMenu();
    ck(battleOpen && btlMenu == 0 && !btlMsgCount, "a trainer fight at 19:00, at the menu");
    tapCell(3);
    ck(uiBtlLeaveAsking(), "RUN asks first");
    setClockAt(DAY + 20 * 3600 + 30);
    ck(pet.isNightHour(), "the clock says 20:00: bedtime");
    for (int i = 0; i < 3; i++) {
      wait(50); loop();
      pet.lastSeenEpoch += 60; rtcSetEpoch(pet.lastSeenEpoch);
      pet.dbgTick();
      while (pet.hasLearnOffer()) pet.declineLearn();
    }
    wait(50); loop(); frame();
    ck(!pet.drowsy() && !pet.sleeping, "three minutes past bedtime with RUN asked: no sleepy beat, not asleep");
    ck(battleOpen && uiBtlLeaveAsking(), "and the question is still open");
    snprintf(m, sizeof m, "the dialog is on the glass (\"%s\"), no \"Zz\" over it", T(S_RUN_Q));
    ck(printed(T(S_RUN_Q)) && !printed("Zz"), m);
    wait(400); tapConfirm(true);
    ck(!battleOpen, "YES leaves the fight");
    // the control: the same clock, nothing in progress -- bedtime goes ahead
    wait(50); loop();
    pet.lastSeenEpoch += 60; rtcSetEpoch(pet.lastSeenEpoch); pet.dbgTick();
    ck(pet.drowsy() || pet.sleeping, "out of the fight: the sleepy beat starts (the hold was the only thing in the way)");
    pet.lastSeenEpoch += 60; rtcSetEpoch(pet.lastSeenEpoch); pet.dbgTick();
    ck(pet.sleeping, "and a tick later it is asleep");
  }

  printf("== 3: a wild foe met at night still marks SEEN\n");
  {
    const size_t DB = sizeof(pet.dexSeen);
    for (int round = 0; round < 2; round++) {
      // round 0: asleep at 21:00 (the night's sleep); round 1: a kid woke it
      if (round == 0) {
        if (!pet.sleeping) pet.toggleLight();
        pet.sleepAuto = SLEEP_AUTO;
      } else {
        if (pet.sleeping) pet.toggleLight();
      }
      setClockAt(DAY + 86400 * (round + 1) + 21 * 3600);
      snprintf(m, sizeof m, "21:00, %s", round == 0 ? "asleep for the night" : "woken by the light (up late)");
      ck(pet.isNightHour() && pet.sleeping == (round == 0), m);
      int16_t wd = 0;
      for (int tries = 0; tries < 80 && !wd; tries++) {
        std::vector<uint8_t> before(pet.dexSeen, pet.dexSeen + DB);
        battleOpen = false;
        if (!startWildBattle(currentExploreRegion(), false)) continue;
        int16_t d = wildDex;
        if (!(before[(d - 1) >> 3] & (1 << ((d - 1) & 7)))) wd = d;
      }
      snprintf(m, sizeof m, "a species not seen before is met (dex %d)", wd);
      ck(wd > 0 && battleOpen, m);
      ck(wd > 0 && pet.isSeen(wd) && !pet.isCaught(wd), "it is marked SEEN (and only seen)");
      // and it stays: the night's ticks and a save/reload of the player record
      for (int i = 0; i < 3; i++) { pet.lastSeenEpoch += 60; pet.dbgTick(); }
      ck(wd > 0 && pet.isSeen(wd), "three night ticks later it is still seen");
      battleOpen = false; btlWild = false;
    }
  }

  printf("== 4: the good morning and the use-the-bar hint never share a frame\n");
  {
    uiTileGo(2);
    plainPet();
    awakeDay(DAY + 3 * 86400 + 8 * 3600);
    uiBarHintReset();
    const char *hint = T(S_NAV_USE_BAR);
    // an inside screen: the creature's card
    cardOpen = true; wait(50); loop();
    ck(uiNavBackShown(), "the card is an inside screen (the strip with BACK)");
    pet.goodMorning = true; loop();
    uiNavRefuseSideways(1);
    snprintf(m, sizeof m, "both are live at once: the morning toast (\"%s\") and the bar hint", gSayText);
    ck(uiSaying() && uiBarHintShowing(), m);
    int both = 0, hintFrames = 0;
    for (int t = 0; t < 1200; t += 100) {
      wait(100); frame();
      bool h = printed(hint), s = sayPrinted();
      if (h) hintFrames++;
      if (h && s) both++;
    }
    snprintf(m, sizeof m, "on the card: %d frames with the hint, %d with the toast's words too (0)", hintFrames, both);
    ck(hintFrames > 0 && both == 0, m);
    // and where each one sits: the toast's band never reaches the hint
    int bx, by, bw, bh; uiBarHintRect(&bx, &by, &bw, &bh);
    int top, bot; uiCelebrationBand(&top, &bot);
    int split, pw, ph; uiSayLayout(gSayText, &split, &pw, &ph);
    snprintf(m, sizeof m, "the toast (y %d..%d) is clear of the hint (y %d..%d)", top, top + ph - 1, by, by + bh - 1);
    ck(top + ph <= by, m);
    // BACK while both are still live: home shows the toast and drops the hint
    pet.goodMorning = true; loop();
    uiNavRefuseSideways(-1);
    ck(uiBarHintShowing() && uiSaying(), "again: the toast and the hint both live on the card");
    cardOpen = false; wait(50); loop();
    frame();
    ck(!uiNavBackShown() && !uiBarHintShowing(), "home: no strip, so the hint is gone");
    ck(sayPrinted() && !printed(hint), "and the home frame has the toast's words and not the hint's");
  }

  printf("== 5: no \"up all night\": the screen held on, nobody touching\n");
  {
    uiTileGo(2);
    plainPet();
    gDevPower = true;           // the screen never goes off by itself
    if (screenOff) screenPowerWhy(false, "touch");
    // a real finger: down, a few loops, up (the IRQ gate needs the steps)
    auto touch = [](int x, int y) {
      g_touchX = x; g_touchY = y; g_touchDown = true; emuFireInterrupt();
      for (int i = 0; i < 3; i++) { emuClockStep(30); loop(); }
      g_touchDown = false; emuFireInterrupt();
      for (int i = 0; i < 3; i++) { emuClockStep(30); loop(); }
    };
    // run the sketch for `ms` with no touch, 10 s a loop; false if the screen went off
    auto run = [](uint32_t ms) {
      bool on = true;
      for (uint32_t t = 0; t < ms; t += 10000) { emuClockStep(10000); loop(); if (screenOff) on = false; }
      return on;
    };
    auto needs = []() { return (int)pet.fullness + pet.joy + pet.hygiene; };

    // (a) a whole night, 19:55 to 07:05, screen on throughout
    awakeDay(DAY + 5 * 86400 + 19 * 3600 + 55 * 60);
    touch(40, 233);   // a touch at the start (a blank spot on the left), then nobody
    bool on = run(20 * 60 * 1000UL);   // to 20:15: the beat, then bed
    snprintf(m, sizeof m, "20:15 with the screen held on (DEVPOWER): asleep (sleeping=%d)", (int)pet.sleeping);
    ck(on && !screenOff && pet.sleeping, m);
    int n0 = needs(); uint8_t f0 = pet.fullness; int poops0 = pet.poops;
    bool asleepAll = true;
    for (int h = 0; h < 10; h++) { on = run(3600 * 1000UL) && on; if (!pet.sleeping) asleepAll = false; }
    on = run(50 * 60 * 1000UL) && on;   // to 07:05
    snprintf(m, sizeof m, "the whole night to 07:05, screen on: asleep at every hour, FOOD+JOY+HYG %d -> %d, food %u -> %u, poops %d -> %d",
             n0, needs(), f0, pet.fullness, poops0, pet.poops);
    ck(on && asleepAll && pet.sleeping && needs() == n0 && pet.poops == poops0, m);

    // (a2) a fight left open at bedtime: the hold keeps it up, nobody is playing
    awakeDay(DAY + 8 * 86400 + 19 * 3600 + 55 * 60);
    touch(40, 233);
    startTrainerBattle(3, false); settleMenu();
    run(8 * 60 * 1000UL);   // 20:03, the fight still open, no touch since 19:55
    snprintf(m, sizeof m, "20:03 with a fight left open at its menu: the hold keeps it up (battleOpen=%d, sleeping=%d)", (int)battleOpen, (int)pet.sleeping);
    ck(battleOpen && !pet.sleeping, m);
    run(3 * 60 * 1000UL);   // 20:06: 10 min with no touch
    ck(pet.sleeping && !screenOff, "20:06, 10 min with no touch: in bed despite the hold, screen still on");
    wait(400); tapCell(3); wait(400); tapConfirm(true);
    ck(!battleOpen, "(the fight is left with RUN, YES)");

    // (b) the kid wakes it at 23:00 with the light, then leaves it on the desk
    awakeDay(DAY + 6 * 86400 + 19 * 3600);
    if (!pet.sleeping) pet.toggleLight();
    pet.sleepAuto = SLEEP_AUTO;
    setClockAt(DAY + 6 * 86400 + 23 * 3600);
    run(20000);
    ck(pet.sleeping && pet.isNightHour(), "23:00: asleep for the night");
    int lx, ly; uiSleepButton(&lx, &ly);
    touch(lx, ly);   // the light button, with a finger
    ck(!pet.sleeping && pet.sleepAuto == SLEEP_PLAYER, "a tap on the light wakes it (up late, on purpose)");
    // a dev session on the console all the while: commands are not a touch
    for (int i = 0; i < 58; i++) { gIn.push_back("DEVPOWER ON"); run(10000); }   // 9:40 after the touch
    ck(gIn.empty() && !pet.sleeping, "9 min 40 s with no touch (a console command every 10 s): still awake");
    uint32_t slept = 0;
    for (uint32_t t = 0; t < 120000 && !slept; t += 10000) { gIn.push_back("DEVPOWER ON"); run(10000); if (pet.sleeping) slept = 9 * 60 + 40 + (t + 10000) / 1000; }
    snprintf(m, sizeof m, "back in bed %u s after the last touch (600 s, within one 10 s loop), screen still on, the console still busy", (unsigned)slept);
    ck(slept >= 600 && slept <= 610 && !screenOff, m);
    int n1 = needs(); int p1 = pet.poops;
    run(2 * 3600 * 1000UL);
    snprintf(m, sizeof m, "and the next 2 h drain nothing (FOOD+JOY+HYG %d -> %d, poops %d -> %d), asleep", n1, needs(), p1, pet.poops);
    ck(pet.sleeping && needs() == n1 && pet.poops == p1, m);

    // (c) the day, screen held on, nobody touching: drains as it always did
    awakeDay(DAY + 7 * 86400 + 12 * 3600);
    touch(40, 233);
    uint8_t fd = pet.fullness;
    bool awakeAll = true;
    for (int i = 0; i < 6; i++) { run(10 * 60 * 1000UL); if (pet.sleeping) awakeAll = false; }
    snprintf(m, sizeof m, "12:00-13:00, screen held on, no touch: awake all hour, food %u -> %u (the awake drain)", fd, pet.fullness);
    ck(awakeAll && !pet.sleeping && pet.fullness < fd - 20, m);
    gDevPower = false;
  }

  printf("== 6: a two-line greeting never covers the creature's head\n");
  {
    // the fallback has to exist: every plain line fits ONE line, every language
    Pet q; strcpy(q.trainerName, "TRAINER");
    int twoLine = 0; char bt[64], worst[64] = "";
    for (int l = 0; l < LANG_COUNT; l++) {
      setLang((Lang)l);
      for (int g = 0; g < GR_COUNT; g++) {
        greetFormat(bt, sizeof bt, g, q, true);
        int sp, w, h;
        if (uiSayLayout(bt, &sp, &w, &h) != 1) { twoLine++; snprintf(worst, sizeof worst, "%s", bt); }
      }
    }
    setLang(LANG_EN);
    snprintf(m, sizeof m, "6 languages x %d plain lines: %d need two lines (%s)", GR_COUNT, twoLine, worst);
    ck(twoLine == 0, m);

    uiTileGo(2);
    struct { int dex; const char *who; } T2[] = { { 8, "WARTORTLE" }, { 3, "VENUSAUR" }, { 143, "SNORLAX" }, { 2, "IVYSAUR" } };
    const char *names[] = { "DENIS", "ABCDEFGHIJ" };
    int shortSeen = 0, tallSeen = 0;
    for (int ln = 0; ln < 2; ln++) for (int lg = 0; lg < 2; lg++) {
      setLang(lg ? LANG_ES : LANG_EN);
      for (auto &C : T2) {
        pet.dbgHatchAs(C.dex, false);
        while (pet.hasLearnOffer()) pet.declineLearn();
        awakeDay(DAY + 14 * 3600);
        strcpy(pet.trainerName, names[ln]);
        for (int i = 0; i < 4; i++) loop();
        int top = uiPetTopRow();
        uiGreetSay(GR_BEST);
        int sp, w, h; uiSayLayout(gSayText, &sp, &w, &h);
        int bottom = 84 + h - 1;
        bool named = strstr(gSayText, names[ln]) != nullptr;
        // the real frames too: the drawn creature's highest row, over the hop
        int lo = 999;
        for (int f = 0; f < 20 && uiSaying(); f++) { wait(97); loop(); if (gPetBox.w > 0 && gPetBox.y < lo) lo = gPetBox.y; }
        snprintf(m, sizeof m, "%s %s, %s: \"%s\" ends y %d, head at y %d (drawn %d)%s", C.who,
                 lg ? "ES" : "EN", names[ln], gSayText, bottom, top, lo, named ? "" : " -- plain line");
        ck(bottom < top && (lo == 999 || bottom < lo), m);
        if (top <= 84 + 46 - 1) tallSeen++;
      }
    }
    setLang(LANG_EN);
    ck(tallSeen > 0, "and at least one of them is tall enough that a two-line pill WOULD reach its head");
    // a creature whose head is below the two-line pill keeps the trainer's name
    const int SHORTS[] = { 25, 130, 131, 34, 6, 95 };
    for (int d : SHORTS) {
      pet.dbgHatchAs(d, false);
      while (pet.hasLearnOffer()) pet.declineLearn();
      awakeDay(DAY + 14 * 3600);
      strcpy(pet.trainerName, "DENIS");
      for (int i = 0; i < 4; i++) loop();
      if (uiPetTopRow() <= 84 + 46 - 1) continue;
      uiGreetSay(GR_BEST);
      int sp, w, h; int n = uiSayLayout(gSayText, &sp, &w, &h);
      snprintf(m, sizeof m, "%s (head at y %d) keeps the name: \"%s\", %d lines ending y %d", DEX_TBL[d].name,
               uiPetTopRow(), gSayText, n, 84 + h - 1);
      ck(n == 2 && strstr(gSayText, "DENIS") && 84 + h - 1 < uiPetTopRow(), m);
      shortSeen++;
      break;
    }
    ck(shortSeen == 1, "(a creature short enough for the two-line pill was found)");
    strcpy(pet.trainerName, "DENIS");
  }

  printf("== 7: every Pokedex card title is one size\n");
  {
    // short and long names, seen and caught: IVYSAUR (13 chars with "N.002 ")
    // was size 3 and VENUSAUR (14) size 2
    pet.markCaught(2); pet.markSeen(3); pet.markCaught(25); pet.markSeen(12);
    galleryOpen = true;
    int sizes[4], k = 0; const int16_t DX[] = { 2, 3, 25, 12 };
    for (int16_t d : DX) {
      galleryDetail = d; galleryPmd.load(d, false);
      frame();
      char want[24]; snprintf(want, sizeof want, "N.%03d %s", d, DEX_TBL[d].name);
      sizes[k] = -1;
      for (auto &t : V) if (t.s == want) sizes[k] = t.size;
      k++;
    }
    galleryDetail = 0; galleryPmd.unload(); galleryOpen = false;
    snprintf(m, sizeof m, "card titles IVYSAUR %d, VENUSAUR %d, PIKACHU %d, BUTTERFREE %d: all drawn, one size",
             sizes[0], sizes[1], sizes[2], sizes[3]);
    ck(sizes[0] > 0 && sizes[0] == sizes[1] && sizes[1] == sizes[2] && sizes[2] == sizes[3], m);
  }

  printf("\n%s\n", fails ? "FAILED" : "all good");
  return fails ? 1 : 0;
}
