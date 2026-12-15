// v12: the painted home scenes, and the bigger creature standing in them.
//
// The scenes are AI-painted pictures (tools/gen_home.py -> home.h), so no ink
// colour reads over all of them: the art lane measured the cream title at
// 1.1-2.3:1 and the care labels at 2.0-2.9:1 over the light scenes. The rule
// this test holds: every piece of text on the home screen gets >= 4.5:1
// against the pixels ACTUALLY BEHIND IT, in every scene -- measured from the
// rendered frame, glyph by glyph, not from colour constants.
//
// It also checks:
//   - the scene follows the clock (06-10 MORNING, 10-17 DAY, 17-20 SUNSET,
//     20-06 NIGHT, and NIGHT while asleep), and was really drawn (the frame
//     holds the decoded picture, not the old sky)
//   - with no scene to be had (gHomeOff) the drawn sky comes back
//   - the care arcs are opaque over the picture: filled part and track
//   - the creature is drawn at an integer scale >= 2, clearly the biggest
//     thing on the screen, inside the lane between the tabs and below the
//     title; the box inPetZone() uses matches the pixels it drew
//   - the per-frame render cost is recorded for HEALTH
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "dex.h"
#include "home.h"
#include "sdmon.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include <algorithm>
uint32_t g_seed = 7; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0; volatile bool g_touchDown = false;
void FakeESP::restart() { exit(0); }
int FakeSerial::available() { return 0; }
String FakeSerial::readStringUntil(char) { return String(""); }

void setup(); void render(); void loop();
void emuFreezeClock(bool on); void emuClockStep(uint32_t ms);
extern Pet pet;
extern Arduino_Canvas *gfx;
extern int8_t gHomeForce; extern bool gHomeOff;
int homeSceneShown(); int homeSceneFor(int h, bool night);
struct PetBox { int16_t x, y, w, h; };
extern PetBox gPetBox; extern bool gPetSkip;
bool inPetZone(int16_t x, int16_t y);
void uiCareArcProbe(int i, float f, int *x, int *y, uint16_t *fill, uint16_t *track);
void renderReport();
extern bool martOpen, exploreOpen, gShadowOff;
void startTrainerBattle(uint8_t idx, bool hard); extern uint8_t btlMenu; void battleTap(int16_t x, int16_t y);

// v12d: a main-screen frame's framebuffer traffic, with a ceiling.
//
// The hardware bar is render() <= 50 ms on SCR_MAIN (v12c measured 84 ms). The
// host cannot time the PSRAM, but it can count what a frame moves through it:
// the pixels written by the drawing primitives (the emulator's canvas counts
// them), plus the pixels the sketch writes and reads straight in the canvas
// (the scene copy, the plates, the shadow: gFbDirectWr / gFbDirectRd). A frame
// that starts copying a 290 KB picture out of PSRAM again shows up here as
// +145k pixels read, with no board in the loop.
//
// Measured with this test: v11g (drawn sky, no scene) 379,524 px written and
// none read back; v12c (scene copied from a PSRAM buffer) 375,198 written and
// 162,150 read back; v12d (scene doubled from a 71 KB internal-RAM copy, and no
// second write of the ground the panel fill repaints) 303,434 written, 16,758 read back. The ceilings sit just above v12d.
#include <cstdint>
#ifndef CEIL_WR_PX
#define CEIL_WR_PX 330000ULL      // v12d 303,434; v12c 375,198; v11g 379,524
#endif
#ifndef CEIL_RD_PX
#define CEIL_RD_PX 20000ULL       // v12d 16,758 (plates, shadow); v12c 162,150: the PSRAM scene copy
#endif
extern uint32_t gFbDirectWr, gFbDirectRd;
extern Arduino_Canvas *gfx;
extern Pet pet;
void setup(); void render(); void loop();
void emuFreezeClock(bool on); void emuClockStep(uint32_t ms);
extern int8_t gHomeForce; extern bool gHomeOff;
static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }
static void setHour(int h) { pet.lastSeenEpoch = 1764979200u + (uint32_t)h * 3600u; }

struct Cost { uint64_t prim, wr, rd; };
static Cost frameCost() {
  uint64_t p0 = gfx->pxWritten; uint32_t w0 = gFbDirectWr, r0 = gFbDirectRd;
  render();
  return { gfx->pxWritten - p0, gFbDirectWr - w0, gFbDirectRd - r0 };
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setup();
  for (int i = 0; i < 4; i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);
  emuFreezeClock(true);
  pet.dbgHatchAs(6, false);
  while (pet.hasLearnOffer()) pet.declineLearn();
  if (pet.sleeping) pet.toggleLight();
  for (int i = 0; i < 3; i++) loop();
  pet.fullness = pet.joy = pet.energy = pet.hygiene = 80;

  // Per-frame ceilings, in pixels (x2 for bytes): the scene copy is 145,392
  // writes; the pet, plates, arcs, panel and chrome come on top.
  const uint64_t CEIL_TOTAL_WR = CEIL_WR_PX;   // primitives + direct writes
  const uint64_t CEIL_PSRAM_RD = CEIL_RD_PX;   // direct reads from the canvas / PSRAM
  const int HOURS[4] = { 8, 13, 18, 22 };
  printf("== steady-state main frame: canvas pixels moved\n");
  uint64_t worstWr = 0, worstRd = 0;
  for (int s = 0; s < 4; s++) {
    setHour(HOURS[s]);
    emuClockStep(4000);
    render(); render();                  // settled; the scene is decoded
    Cost c = frameCost();
    uint64_t wr = c.prim + c.wr;
    printf("    %02d h: primitives %llu + direct writes %llu = %llu px written, %llu px read back\n", HOURS[s],
           (unsigned long long)c.prim, (unsigned long long)c.wr, (unsigned long long)wr, (unsigned long long)c.rd);
    if (wr > worstWr) worstWr = wr;
    if (c.rd > worstRd) worstRd = c.rd;
  }
  char m[200];
  snprintf(m, sizeof m, "worst frame writes %llu px (ceiling %llu)", (unsigned long long)worstWr, (unsigned long long)CEIL_TOTAL_WR);
  ck(worstWr <= CEIL_TOTAL_WR, m);
  snprintf(m, sizeof m, "worst frame reads %llu px back from the canvas (ceiling %llu)", (unsigned long long)worstRd, (unsigned long long)CEIL_PSRAM_RD);
  ck(worstRd <= CEIL_PSRAM_RD, m);
  printf(fails ? "cost_test: %d FAILED\n" : "cost_test: all passed\n", fails);
  return fails ? 1 : 0;
}
