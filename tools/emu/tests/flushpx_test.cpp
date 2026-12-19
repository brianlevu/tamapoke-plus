// v12e: the panel is sent only what changed (tpFlush in the sketch).
//
// The board measured a v12d main frame at 72 ms, 46 ms of it the flush: every
// frame sent all 466 x 466 pixels. Now the canvas is tracked in 32 x 8 tiles
// and only the tiles whose drawing changed go out, cut to the round glass.
// The danger of that is a pixel the panel never gets: a stale creature leg, a
// status line that does not update. The emulator's bus is the panel's GRAM
// (tools/emu/Arduino_GFX_Library.h), so this test can hold the glass against
// the canvas after EVERY flush, on every screen it can put up, while the
// creature walks, the clock moves, the scene changes, dialogs come and go and
// the screen goes off and on.
//
// It holds:
//   - after every flush, every pixel of the glass (r 233) equals the canvas
//   - a steady home frame sends at most CEIL_STEADY_PX pixels (a full frame,
//     inside the glass, is ~172k; v12d sent 217,156 every time)
//   - the creature's animation still reaches the panel (some frames send >0)
//   - the first frame, a screen change, and a wake from screen-off each send
//     the whole glass, and never the corners outside it
//   - a tile blended over the previous frame (no cover) is always resent
//   - every address window has an even x, y, width and height (CO5300) and
//     no window is overrun
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "dex.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <algorithm>
uint32_t g_seed = 7; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0; volatile bool g_touchDown = false;
void FakeESP::restart() { exit(0); }
int FakeSerial::available() { return 0; }
String FakeSerial::readStringUntil(char) { return String(""); }

#ifndef CEIL_STEADY_PX
#define CEIL_STEADY_PX 50000u    // v12e measured worst 33,024, avg ~11.8k; v12d 217,156
#endif
#define GLASS_FULL_MIN 170000u   // pixels inside the glass: a full flush sends at least this
#define SQUARE_PX (466u * 466u)

void setup(); void render(); void loop();
void emuFreezeClock(bool on); void emuClockStep(uint32_t ms);
uint8_t uiCurrentScreen();
void screenPowerWhy(bool off, const char *why);
extern Pet pet;
extern Arduino_Canvas *gfx;
extern Arduino_DataBus *bus;
extern uint32_t gFlushPx, gFlushFulls, gFlushCount;
extern bool gFlushWasFull;
extern uint16_t gFlushWins;
void fbOp(int x, int y, int w, int h, uint32_t tag, uint32_t a, uint32_t b, bool cover);
void fbOpUnknown(int x, int y, int w, int h);
extern bool menuOpen, cardOpen, partyOpen, bagOpen, clockOpen, playerOpen, gymOpen, exploreOpen, trainOpen;
extern uint8_t cardPage;
extern uint32_t feedMenuUntil;
void startBattle(int16_t dex, uint8_t lvl);
extern bool battleOpen, gPlatformOff;
void btlAnimStart(uint8_t tag);

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }
static void setHour(int h) { pet.lastSeenEpoch = 1764979200u + (uint32_t)h * 3600u; }

struct Frame { uint32_t px; bool full; uint16_t wins; };
static Frame frame(uint32_t stepMs = 100) {
  emuClockStep(stepMs);
  render();
  return { gFlushPx, gFlushWasFull, gFlushWins };
}
static uint32_t bad0() { return bus->panelBadFrames; }
static void glassOk(uint32_t before, const char *what) {
  char m[220];
  if (bus->panelBadFrames == before) snprintf(m, sizeof m, "%s: the glass matched the canvas after every flush", what);
  else snprintf(m, sizeof m, "%s: %u flush(es) left stale pixels on the glass (last at %d,%d)", what,
                (unsigned)(bus->panelBadFrames - before), bus->badX, bus->badY);
  ck(bus->panelBadFrames == before, m);
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setup();
  uint32_t fullsAtBoot = gFlushFulls;
  ck(gFlushCount == 0 || fullsAtBoot >= 1, "the first flush after boot sends the whole glass");
  for (int i = 0; i < 4; i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);
  emuFreezeClock(true);
  pet.dbgHatchAs(6, false);
  while (pet.hasLearnOffer()) pet.declineLearn();
  if (pet.sleeping) pet.toggleLight();
  for (int i = 0; i < 3; i++) loop();
  pet.fullness = pet.joy = pet.energy = pet.hygiene = 80;

  printf("== a full flush covers the glass and skips the corners\n");
  menuOpen = true; Frame fm = frame(); menuOpen = false;
  Frame f0 = frame();
  {
    char m[200];
    snprintf(m, sizeof m, "back on main after the menu: full flush (%u px, %u windows)", f0.px, f0.wins);
    ck(f0.full && f0.px >= GLASS_FULL_MIN, m);
    snprintf(m, sizeof m, "a full flush sends %u px, under the %u of the square (corners skipped)", f0.px, SQUARE_PX);
    ck(f0.px < SQUARE_PX * 82 / 100, m);
    ck(fm.full, "opening the menu was a full flush too");
  }

  printf("== steady home frames, each painted scene\n");
  const int HOURS[4] = { 8, 13, 18, 22 };
  uint32_t worst = 0, nonzero = 0, partial = 0;
  uint64_t sum = 0;
  for (int s = 0; s < 4; s++) {
    uint32_t b = bad0();
    setHour(HOURS[s]);
    Frame sc = frame();                  // the scene changed under the same screen
    uint32_t w = 0, nz = 0, n = 0; uint64_t sm = 0;
    for (int i = 0; i < 200; i++) {
      Frame f = frame();
      if (f.full) continue;              // the FT_REFRESH backstop
      n++; sm += f.px; if (f.px > w) w = f.px; if (f.px) nz++;
    }
    printf("    %02d h: scene change sent %u px; %u partial frames, avg %llu px, worst %u px, %u sent something\n",
           HOURS[s], sc.px, n, (unsigned long long)(n ? sm / n : 0), w, nz);
    glassOk(b, "steady home");
    worst = std::max(worst, w); nonzero += nz; partial += n; sum += sm;
  }
  char m[240];
  snprintf(m, sizeof m, "worst steady home frame sends %u px (ceiling %u; v12d sent %u)", worst, CEIL_STEADY_PX, SQUARE_PX);
  ck(worst <= CEIL_STEADY_PX, m);
  snprintf(m, sizeof m, "the creature's animation reaches the panel (%u of %u partial frames sent pixels)", nonzero, partial);
  ck(nonzero > partial / 4, m);
  ck(partial >= 700, "the FT_REFRESH backstop leaves most frames partial");
  printf("    steady average %llu px/frame\n", (unsigned long long)(partial ? sum / partial : 0));

  printf("== the home screen changing under the same screen id\n");
  {
    uint32_t b = bad0();
    setHour(13);
    for (int i = 0; i < 5; i++) frame();
    pet.fullness = 10; for (int i = 0; i < 5; i++) frame();          // a care arc and maybe the status line
    pet.fullness = 90; for (int i = 0; i < 5; i++) frame();
    feedMenuUntil = millis() + 3000; for (int i = 0; i < 10; i++) frame();   // the food picker opens
    for (int i = 0; i < 40; i++) frame();                                    // ...and times out
    pet.toggleLight(); for (int i = 0; i < 10; i++) frame();          // asleep: night scene, Zz
    pet.toggleLight(); for (int i = 0; i < 10; i++) frame();
    pet.poops = 2; for (int i = 0; i < 10; i++) frame();
    pet.poops = 0; for (int i = 0; i < 10; i++) frame();
    for (int i = 0; i < 100; i++) frame(250);                         // the creature wanders
    glassOk(b, "home changes");
  }

  printf("== screen changes and screen off/on\n");
  {
    uint32_t b = bad0();
    struct { const char *n; bool *flag; } S[] = {
      { "card", &cardOpen }, { "party", &partyOpen }, { "bag", &bagOpen }, { "clock", &clockOpen },
      { "player", &playerOpen }, { "gyms", &gymOpen }, { "explore", &exploreOpen }, { "train", &trainOpen },
      { "menu", &menuOpen } };
    for (auto &e : S) {
      *e.flag = true;
      Frame f = frame();
      snprintf(m, sizeof m, "%s opens with a full flush", e.n);
      ck(f.full && f.px >= GLASS_FULL_MIN, m);
      for (int i = 0; i < 20; i++) frame();
      *e.flag = false;
      Frame g = frame();
      snprintf(m, sizeof m, "back to main from %s: full flush", e.n);
      ck(g.full, m);
    }
    for (uint8_t p = 0; p < 3; p++) { cardOpen = true; cardPage = p; for (int i = 0; i < 5; i++) frame(); }   // v13e: 3 pages
    cardOpen = false; cardPage = 0; frame();

    // off: DISPOFF scrambles the emulated GRAM; the wake must resend all of it
    screenPowerWhy(true, "pwr");
    screenPowerWhy(false, "touch");
    Frame w = frame();
    ck(w.full && w.px >= GLASS_FULL_MIN, "the first frame after a wake sends the whole glass");
    for (int i = 0; i < 20; i++) frame();

    startBattle(25, 10);
    for (int i = 0; i < 60; i++) frame();
    battleOpen = false;
    for (int i = 0; i < 10; i++) frame();
    glassOk(b, "screens, wake, battle");
  }

  printf("== the battle: platforms, and an attack each way\n");
  {
    // v13: the platforms and the hit sequence write the canvas between full
    // flushes. A platform that comes or goes (a faint, a swap) and every
    // frame of a lunge, flash, shake and burst must reach the glass.
    uint32_t b = bad0();
    startBattle(9, 50);
    for (int i = 0; i < 20; i++) frame(50);
    gPlatformOff = true;  for (int i = 0; i < 4; i++) frame(50);
    gPlatformOff = false; for (int i = 0; i < 4; i++) frame(50);
    uint32_t worstAtk = 0, n = 0; uint64_t sm = 0;
    for (int dir = 0; dir < 2; dir++) {
      btlAnimStart((uint8_t)((dir + 1) | ((2 - dir) << 2)));
      for (int i = 0; i < 20; i++) {
        Frame f = frame(37);              // ~one hardware frame
        if (f.full) continue;
        n++; sm += f.px; worstAtk = std::max(worstAtk, f.px);
      }
      for (int i = 0; i < 10; i++) frame(50);
    }
    battleOpen = false;
    for (int i = 0; i < 5; i++) frame();
    glassOk(b, "battle platforms and attacks");
    snprintf(m, sizeof m, "an attack's partial frames send avg %llu, worst %u px (%u frames; the glass is ~%u)",
             (unsigned long long)(n ? sm / n : 0), worstAtk, n, SQUARE_PX * 79 / 100);
    ck(n >= 30 && worstAtk < SQUARE_PX / 2, m);
  }

  printf("== a write that blends over the last frame, with no cover under it\n");
  {
    // Every real screen starts with a cover (fillScreen, the scene copy), so
    // this path is driven by hand: a pixel blended into the canvas between
    // frames, reported as a non-cover op, then a flush with no render. The
    // tracker cannot know what that tile holds, so it must resend it.
    frame(); frame();
    uint32_t b = bad0();
    uint16_t *fb = gfx->getFramebuffer();
    fb[200 * 466 + 100] ^= 0x1234;
    fbOp(100, 200, 1, 1, 99, 1, 0, false);
    gfx->flush();
    ck(gFlushPx > 0 && !gFlushWasFull, "a tile touched but never covered is resent on a partial flush");
    fb[300 * 466 + 300] ^= 0x4321;
    fbOpUnknown(300, 300, 1, 1);
    gfx->flush();
    ck(gFlushPx > 0, "a write the tracker cannot vouch for (fbOpUnknown) is resent");
    frame();
    glassOk(b, "uncovered writes");
  }

  printf("== windows the CO5300 accepts\n");
  snprintf(m, sizeof m, "every address window has an even x, y, width and height and sits on the panel (%u bad of %u)",
           bus->alignBad, bus->windows);
  ck(bus->alignBad == 0, m);
  snprintf(m, sizeof m, "no window was sent more pixels than it holds (%u overrun)", bus->overrun);
  ck(bus->overrun == 0, m);

  printf(fails ? "flushpx_test: %d FAILED\n" : "flushpx_test: all passed\n", fails);
  return fails ? 1 : 0;
}
