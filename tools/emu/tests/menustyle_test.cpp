// v13: the MENU sheet wears the overlay look every dialog has.
//
// It was a white card with an 18 px-corner hairline and 12 px-corner rows,
// beside dialogs that are cream with a 2 px ink rim and pill buttons. Now:
//   - the panel is the plates' cream (UI_BG_DAY) with a 2 px ink rim
//   - every row is a pill (round ends, radius h/2) with a 2 px ink rim
//   - a live row is white on the cream; RELEASE is the destructive red
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include <cstdio>
#include <cstdlib>
uint32_t g_seed = 7; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0; volatile bool g_touchDown = false;
void FakeESP::restart() { exit(0); }
int FakeSerial::available() { return 0; }
String FakeSerial::readStringUntil(char) { return String(""); }
void setup(); void render(); void emuFreezeClock(bool on);
void uiMenuRects(int i, int *px, int *py, int *pw, int *ph, int *rx, int *ry, int *rw, int *rh);
extern Pet pet; extern Arduino_Canvas *gfx; extern bool menuOpen;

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
  menuOpen = true;
  render();
  const uint16_t *fb = gfx->buffer();
  const uint16_t INK = 0x2946, CREAM = 0xF77C, WHITE = 0xFFFF, RED = 0xB983;
  int px, py, pw, ph, rx, ry, rw, rh;
  uiMenuRects(0, &px, &py, &pw, &ph, &rx, &ry, &rw, &rh);
  int mx = px + pw / 2;
  bool panel = fb[py * 466 + mx] == INK && fb[(py + 1) * 466 + mx] == INK && fb[(py + 2) * 466 + mx] == CREAM &&
               fb[(py + ph / 2) * 466 + px] == INK && fb[(py + ph / 2) * 466 + px + 1] == INK;
  printf("    panel at %d,%d %dx%d: top %04X %04X %04X\n", px, py, pw, ph, fb[py * 466 + mx], fb[(py + 1) * 466 + mx], fb[(py + 2) * 466 + mx]);
  ck(panel, "the panel is cream with a 2 px ink rim");
  int pills = 0, fills = 0, rows = 6;
  for (int i = 0; i < rows; i++) {
    uiMenuRects(i, &px, &py, &pw, &ph, &rx, &ry, &rw, &rh);
    int my = ry + rh / 2;
    uint16_t fill = fb[my * 466 + rx + 10];
    bool round = true;
    // 3 px in from the side and 8 px from the top/bottom: outside a radius-22
    // end (about 23 px from its centre), inside any box with corners <= 12 px
    const int xs[2] = { rx + 3, rx + rw - 4 }, ys[2] = { ry + 8, ry + rh - 9 };
    for (int a = 0; a < 2; a++) for (int b = 0; b < 2; b++) { uint16_t c = fb[ys[b] * 466 + xs[a]]; if (c == fill || c == INK) round = false; }
    bool rim = fb[ry * 466 + rx + rw / 2] == INK && fb[(ry + 1) * 466 + rx + rw / 2] == INK &&
               fb[(ry + rh - 1) * 466 + rx + rw / 2] == INK && fb[(ry + rh - 2) * 466 + rx + rw / 2] == INK;
    if (round && rim) pills++;
    if (i == 5 ? fill == RED : (fill == WHITE || fill == 0xDE97)) fills++;
    printf("    row %d: fill %04X round %d rim %d\n", i, fill, round, rim);
  }
  char m[120];
  snprintf(m, sizeof m, "%d of %d rows are pills with a 2 px ink rim", pills, rows); ck(pills == rows, m);
  snprintf(m, sizeof m, "%d of %d rows: white (or the dead track) on the cream, RELEASE red", fills, rows); ck(fills == rows, m);
  printf(fails ? "menustyle_test: %d FAILED\n" : "menustyle_test: all passed\n", fails);
  return fails ? 1 : 0;
}
