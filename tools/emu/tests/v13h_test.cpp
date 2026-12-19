// v13h: the bedtime and the wake greeting, through the SKETCH -- the screen,
// the touch path, the toast band and what is printed on the glass. The rules
// themselves are in sleep_test (Pet only); this proves the callers ask them.
//
//   1 bedtime with the screen on: the beat draws "Zz", then it is asleep
//   2 opening the screen at 02:00: still asleep, no greeting, no toast
//   3 the good morning: the first look after 07:00, the name in it, ONE toast
//   4 the greeting: after a 3-minute off, not after 60 s (just the hop)
//   5 the name: substituted; "TRAINER" falls back to a line with no name
//   6 hungry picks the hungry line
//   7 no line twice in a row across 50 seeded wakes
//   8 not off the home screen, not for an egg
//   9 every line, every language, with a 10-letter name: fits the band on the
//     glass in at most two lines
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "party.h"
#include "i18n.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>
uint32_t g_seed = 11; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0; volatile bool g_touchDown = false;
void FakeESP::restart() { exit(0); }
int FakeSerial::available() { return 0; }
String FakeSerial::readStringUntil(char) { return String(""); }
void setup(); void render(); void loop();
void emuFreezeClock(bool on); void emuClockStep(uint32_t ms); void emuFireInterrupt();
void uiTileGo(int i);
void screenPowerWhy(bool off, const char *why);
bool uiSaying(); bool uiGreetHopping();
int uiSayLayout(const char *t, int *split, int *pillW, int *pillH);
int uiSafeHalfWidthFor(int y0, int y1);
void rtcSetEpoch(uint32_t e);
extern Pet pet; extern Arduino_Canvas *gfx;
extern char gSayText[48];
extern uint32_t lastInteract;
extern bool partyOpen, gameOpen;
void startGame();
extern GreetMemo gGreet;

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }
static const char *LOG = "v13h_test.tlog";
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
static int printedCount(const char *s) { int n = 0; for (auto &t : V) if (t.s == s) n++; return n; }

static const uint32_t DAY = 1764979200u;   // the home_* shots' day
static void setClockAt(uint32_t e) { rtcSetEpoch(e); pet.setClock(e); }
// The screen off for `ms` (a PWR press), then a touch brings it back.
static void offFor(uint32_t ms) {
  screenPowerWhy(true, "pwr");
  emuClockStep(ms);
  screenPowerWhy(false, "touch");
}
static void fresh(uint32_t epoch) {
  if (pet.sleeping) pet.toggleLight();
  pet.sleepAuto = SLEEP_NONE;
  pet.poops = 0;
  pet.fullness = pet.joy = pet.energy = pet.hygiene = 80;
  setClockAt(epoch);
  emuClockStep(3000);   // let any earlier toast and hop run out
  emuClockStep(3000);
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setenv("TP_TEXTLOG", LOG, 1);
  setup();
  for (int i = 0; i < 4; i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);
  emuFreezeClock(true);
  pet.dbgHatchAs(6, false);
  while (pet.hasLearnOffer()) pet.declineLearn();
  strcpy(pet.trainerName, "DENIS");
  uiTileGo(2);
  char m[240];

  printf("== 1: bedtime with the screen on\n");
  {
    fresh(DAY + 20 * 3600 + 30);
    // a game in progress at 20:00: the sketch's hold keeps bedtime waiting
    startGame();
    emuClockStep(20); loop();
    pet.dbgTick();
    ck(gameOpen && !pet.drowsy() && !pet.sleeping, "mid-game at 20:00: no beat, the game goes on (the sketch's hold)");
    gameOpen = false;
    emuClockStep(20); loop();
    pet.dbgTick();
    while (pet.hasLearnOffer()) pet.declineLearn();
    frame();
    ck(!pet.sleeping && pet.drowsy(), "20:00, screen on: the sleepy beat, still awake");
    ck(printed("Zz") && printed("Zzz..."), "the beat wears the existing sleep marks (Zz, Zzz...)");
    pet.lastSeenEpoch += 60; pet.dbgTick();
    frame();
    ck(pet.sleeping, "one tick later: asleep");
  }

  printf("== 2: opening the screen at 02:00\n");
  {
    pet.lastSeenEpoch = DAY + 86400 + 2 * 3600; rtcSetEpoch(pet.lastSeenEpoch);
    offFor(4 * 60 * 1000);
    frame();
    ck(pet.sleeping, "still asleep after the screen came on at 02:00");
    ck(!uiSaying(), "and nothing is said (no greeting at night)");
  }

  printf("== 3: the good morning\n");
  {
    pet.lastSeenEpoch = DAY + 86400 + 8 * 3600; rtcSetEpoch(pet.lastSeenEpoch);
    pet.dbgTick();
    ck(pet.waitingForMorning(), "08:00, nobody looked yet: waiting");
    uint8_t food = pet.fullness;
    offFor(4 * 60 * 1000);
    ck(!pet.sleeping && pet.fullness == food - MORNING_HUNGER, "the first look wakes it, MORNING_HUNGER less food");
    loop();
    frame();
    ck(printedCount("Good morning, DENIS!") == 1, "one toast: \"Good morning, DENIS!\" (the morning IS the greeting)");
    loop(); frame();
    ck(printedCount("Good morning, DENIS!") == 1 && !pet.goodMorning, "and it is not drawn twice or queued again");
  }

  printf("== 3b: the good morning by touch, the screen already on\n");
  {
    emuClockStep(3000); loop();
    pet.lastSeenEpoch = DAY + 2 * 86400 + 21 * 3600; rtcSetEpoch(pet.lastSeenEpoch);
    pet.dbgTick(); pet.lastSeenEpoch += 60; pet.dbgTick();
    ck(pet.sleeping, "asleep at 21:00");
    pet.lastSeenEpoch = DAY + 3 * 86400 + 7 * 3600 + 600; rtcSetEpoch(pet.lastSeenEpoch);
    lastInteract = millis();
    pet.dbgTick();
    ck(pet.waitingForMorning(), "07:10 with the screen on: waiting for a touch");
    g_touchX = 233; g_touchY = 200; g_touchDown = true;   // a finger on the creature
    emuFireInterrupt();
    for (int i = 0; i < 3; i++) { emuClockStep(30); loop(); }
    g_touchDown = false;
    emuFireInterrupt();
    for (int i = 0; i < 3; i++) { emuClockStep(30); loop(); }
    frame();
    snprintf(m, sizeof m, "the touch wakes it with the good morning (\"%s\")", gSayText);
    ck(!pet.sleeping && uiSaying() && !strcmp(gSayText, "Good morning, DENIS!"), m);
  }

  printf("== 4: the throttle\n");
  {
    fresh(DAY + 13 * 3600);
    gGreet = GreetMemo();
    offFor(60 * 1000);
    frame();
    ck(!uiSaying() && uiGreetHopping(), "off 60 s: just the hop, no words");
    emuClockStep(3000);
    offFor(GREET_AWAY_MS);
    frame();
    snprintf(m, sizeof m, "off 3 min: a greeting is said (\"%s\")", gSayText);
    ck(uiSaying() && printed(gSayText), m);
    ck(strstr(gSayText, "DENIS") != nullptr, "and it has the trainer's name in it");
    // a wake from the DIM goes through the touch path. The panel dims at 30 s
    // and turns off at 120 s, so a dim wake is always a short absence: the hop.
    emuClockStep(3000);
    loop();
    lastInteract = millis();
    emuClockStep(45 * 1000);
    loop();                                   // the dim stage catches up
    g_touchX = 300; g_touchY = 380; g_touchDown = true;   // a press, as the SDL loop drives it
    emuFireInterrupt();
    for (int i = 0; i < 3; i++) { emuClockStep(30); loop(); }
    g_touchDown = false;
    emuFireInterrupt();
    for (int i = 0; i < 3; i++) { emuClockStep(30); loop(); }
    ck(!pet.sleeping && uiGreetHopping() && !uiSaying(), "a touch on the dimmed screen (45 s): the hop, no words");
  }

  printf("== 5: the name, and the placeholder\n");
  {
    char b[64];
    strcpy(pet.trainerName, "DENIS");
    greetFormat(b, sizeof b, GR_HI, pet);
    ck(!strcmp(b, "Hi DENIS!"), "GR_HI with DENIS reads \"Hi DENIS!\"");
    strcpy(pet.trainerName, "TRAINER");
    greetFormat(b, sizeof b, GR_HI, pet);
    snprintf(m, sizeof m, "the default \"TRAINER\" falls back to a line with no name (\"%s\")", b);
    ck(!strcmp(b, "Hi there!"), m);
    pet.trainerName[0] = 0;
    greetFormat(b, sizeof b, GR_MORNING, pet);
    ck(!strcmp(b, "Good morning!"), "an empty name too (\"Good morning!\")");
    fresh(DAY + 13 * 3600);
    strcpy(pet.trainerName, "TRAINER");
    gGreet = GreetMemo();
    offFor(GREET_AWAY_MS);
    frame();
    snprintf(m, sizeof m, "through the sketch: no \"TRAINER\" on the glass (\"%s\")", gSayText);
    ck(uiSaying() && !strstr(gSayText, "TRAINER") && !strchr(gSayText, '%'), m);
    strcpy(pet.trainerName, "DENIS");
  }

  printf("== 6: hungry says so\n");
  {
    fresh(DAY + 13 * 3600);
    gGreet = GreetMemo();
    pet.fullness = 10;
    offFor(GREET_AWAY_MS);
    frame();
    ck(!strcmp(gSayText, "DENIS! I'm hungry!"), "food 10: \"DENIS! I'm hungry!\" wins over the afternoon");
    GreetMemo g;
    ck(greetPick(pet, GREET_AWAY_MS, g, 12345) == GR_HUNGRY, "greetPick: hungry is the first context");
    g.last = GR_HUNGRY;   // said it last time, still hungry: not the same line twice
    uint8_t again = greetPick(pet, GREET_AWAY_MS, g, 12345);
    snprintf(m, sizeof m, "hungry again right after \"hungry\": a different line (%u)", again);
    ck(again != GR_HUNGRY, m);
    pet.fullness = 80;
    pet.poops = 1;
    g = GreetMemo();
    ck(greetPick(pet, GREET_AWAY_MS, g, 12345) == GR_MESSY, "a poop on screen: the messy line");
    pet.poops = 0;
    g = GreetMemo();
    ck(greetPick(pet, GREET_MISSED_MS, g, 12345) == GR_MISSED, "off 2 h: \"Missed you\"");
  }

  printf("== 7: no line twice in a row, 50 seeded wakes\n");
  {
    fresh(DAY + 13 * 3600);
    gGreet = GreetMemo();
    std::string prev;
    int repeats = 0, distinct = 0;
    std::vector<std::string> seen;
    for (int i = 0; i < 50; i++) {
      emuClockStep(3000);
      offFor(GREET_AWAY_MS);
      std::string now = gSayText;
      if (now == prev) repeats++;
      if (std::find(seen.begin(), seen.end(), now) == seen.end()) { seen.push_back(now); distinct++; }
      prev = now;
      pet.fullness = pet.joy = pet.hygiene = 80; pet.poops = 0;
    }
    snprintf(m, sizeof m, "50 wakes: %d immediate repeats (0), %d different lines (>= 5)", repeats, distinct);
    ck(repeats == 0 && distinct >= 5, m);
    // the rare one shows up, rarely
    GreetMemo g; int best = 0;
    for (uint32_t r = 0; r < 2000; r++) { g.last = GR_HI; g.band = GR_AFTERNOON; if (greetPick(pet, GREET_AWAY_MS, g, r * 2654435761u) == GR_BEST) best++; }
    snprintf(m, sizeof m, "the best-friend line: %d of 2000 random picks (about 5%%: 60..140)", best);
    ck(best >= 60 && best <= 140, m);
  }

  printf("== 8: never off the home screen, never an egg\n");
  {
    fresh(DAY + 13 * 3600);
    partyOpen = true;
    offFor(GREET_AWAY_MS);
    ck(!uiSaying() && !uiGreetHopping(), "screen on over the party: no greeting");
    partyOpen = false;
    uiTileGo(2);
    emuClockStep(3000);
    pet.newEgg();
    pet.chooseStarter(4);
    offFor(GREET_AWAY_MS);
    ck(pet.isEgg() && !uiSaying() && !uiGreetHopping(), "an egg: no greeting");
  }

  printf("== 9: every line fits, every language, a 10-letter name\n");
  {
    Pet p;
    strcpy(p.trainerName, "WWWWWWWWWW");
    int worstLines = 0, bad = 0, worstW = 0;
    char b[64], badTxt[80] = "";
    for (int l = 0; l < LANG_COUNT; l++) {
      setLang((Lang)l);
      for (int named = 0; named < 2; named++) {
        strcpy(p.trainerName, named ? "WWWWWWWWWW" : "TRAINER");
        for (int g = 0; g < GR_COUNT; g++) {
          greetFormat(b, sizeof b, g, p);
          int split, w, h;
          int n = uiSayLayout(b, &split, &w, &h);
          int halfAvail = uiSafeHalfWidthFor(84, 84 + h);
          if (n == 0 || n > 2 || w / 2 > halfAvail - 8) { bad++; snprintf(badTxt, sizeof badTxt, "%s", b); }
          if (n > worstLines) worstLines = n;
          if (w > worstW) worstW = w;
          for (const char *c = b; *c; c++) if ((unsigned char)*c < 32 || (unsigned char)*c > 126) { bad++; }
        }
      }
    }
    setLang(LANG_EN);
    snprintf(m, sizeof m, "6 languages x 12 lines x named/plain: %d do not fit (%s); worst %d lines, widest pill %d px",
             bad, badTxt, worstLines, worstW);
    ck(bad == 0, m);
  }

  printf("%s\n", fails ? "FAILURES" : "all good");
  return fails ? 1 : 0;
}
