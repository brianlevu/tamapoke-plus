// v13: the four care buttons' glyphs fill about half of their tiles.
//
// The v12 gate measured the icons at 29-37% of their 70 px tiles; the anchor
// (Tamagotchi Uni, Apple Watch icon scale) is 45-55%. Measured from the
// rendered frame, for each of the four tiles: the glyph's drawn box (every
// pixel inside the tile that is neither the tile's white nor its outline ink)
//   - spans 45..70% of the tile on its long side
//   - keeps >= 4 px clear of the tile's edge
// and the tiles themselves are unchanged in place and size.
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include <cstdio>
#include <cstdlib>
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
struct Btn { int16_t cx, cy; const char *const *icon; };
extern Btn buttons[4];

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setup();
  for (int i = 0; i < 4; i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);
  emuFreezeClock(true);
  pet.dbgHatchAs(6, false);
  while (pet.hasLearnOffer()) pet.declineLearn();
  if (pet.sleeping) pet.toggleLight();
  pet.fullness = pet.joy = pet.energy = pet.hygiene = 80;
  for (int i = 0; i < 3; i++) loop();
  const int HALF = 36;
  const int HOURS[2] = { 13, 22 };
  for (int h : HOURS) {
    pet.lastSeenEpoch = 1764979200u + (uint32_t)h * 3600u;
    emuClockStep(4000); render();
    const uint16_t *fb = gfx->buffer();
    float lo = 99, hi = 0; int clear = 99;
    for (int i = 0; i < 4; i++) {
      int x0 = buttons[i].cx - HALF, y0 = buttons[i].cy - HALF;
      int bx0 = 999, by0 = 999, bx1 = -1, by1 = -1;
      uint16_t edge = fb[y0 * 466 + buttons[i].cx];          // the outline's ink
      for (int y = y0 + 2; y < y0 + 2 * HALF - 2; y++) for (int x = x0 + 2; x < x0 + 2 * HALF - 2; x++) {
        // inside the tile's rounded corners (r 16), clear of the outline
        int ix = x - x0, iy = y - y0, R = 16, cxr = ix < R ? R : (ix > 2 * HALF - 1 - R ? 2 * HALF - 1 - R : ix);
        int cyr = iy < R ? R : (iy > 2 * HALF - 1 - R ? 2 * HALF - 1 - R : iy);
        if ((ix - cxr) * (ix - cxr) + (iy - cyr) * (iy - cyr) > (R - 2) * (R - 2)) continue;
        uint16_t c = fb[y * 466 + x];
        if (c == 0xFFFF || c == edge) continue;
        bx0 = std::min(bx0, x); bx1 = std::max(bx1, x); by0 = std::min(by0, y); by1 = std::max(by1, y);
      }
      float f = bx1 < 0 ? 0 : std::max(bx1 - bx0 + 1, by1 - by0 + 1) / (float)(2 * HALF);
      int c = bx1 < 0 ? 0 : std::min(std::min(bx0 - x0, x0 + 2 * HALF - 1 - bx1), std::min(by0 - y0, y0 + 2 * HALF - 1 - by1));
      printf("    %02d h tile %d at %d,%d: glyph %dx%d = %.0f%% of 72, %d px clear\n", h, i, buttons[i].cx, buttons[i].cy, bx1 - bx0 + 1, by1 - by0 + 1, f * 100, c);
      lo = std::min(lo, f); hi = std::max(hi, f); clear = std::min(clear, c);
    }
    char m[160];
    snprintf(m, sizeof m, "%02d h: every care glyph spans 45..70%% of its tile (%.0f..%.0f%%), >= 4 px clear of the edge (%d)", h, lo * 100, hi * 100, clear);
    ck(lo >= 0.45f && hi <= 0.70f && clear >= 4, m);
  }
  ck(buttons[0].cx == 92 && buttons[0].cy == 352 && buttons[1].cx == 186 && buttons[1].cy == 370 &&
     buttons[2].cx == 280 && buttons[2].cy == 370 && buttons[3].cx == 374 && buttons[3].cy == 352,
     "the four tiles have not moved");
  printf(fails ? "careicon_test: %d FAILED\n" : "careicon_test: all passed\n", fails);
  return fails ? 1 : 0;
}
