// v13g: RUN in a battle asks first (NAVSYS 5, option A), and a bounced tap on
// a sub-screen's BACK cannot land on RUN (the battle tap guard). Every check
// asks the firmware's own geometry; none restates a layout.
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "dex.h"
#include "battle.h"
#include "sdmon.h"
#include "link.h"
#include "species.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
uint32_t g_seed = 7; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0; volatile bool g_touchDown = false;
void FakeESP::restart() { exit(0); }
int FakeSerial::available() { return 0; }
String FakeSerial::readStringUntil(char) { return String(""); }

void setup(); void render(); void loop();
void emuFreezeClock(bool on); void emuClockStep(uint32_t ms);
extern Pet pet;
extern Arduino_Canvas *gfx;
extern bool battleOpen, btlLink, btlWild, btlOver;
extern uint8_t btlMenu, btlMsgCount;
bool startWildBattle(uint8_t region, bool hard); uint8_t currentExploreRegion();
void startTrainerBattle(uint8_t idx, bool hard);
void battleTap(int16_t x, int16_t y);
void btlMenuCellRect(int i, int *x, int *y, int *w, int *h);
int btlMenuIndexAt(int16_t x, int16_t y);
bool btlBackHit(int16_t x, int16_t y);
void uiNavStripRect(int *x, int *y, int *w, int *h);
void uiConfirmRects(int *b1x, int *b2x, int *y, int *w, int *h);
uint16_t uiDialogFill(bool action, bool destructive);
bool uiBtlLeaveAsking(); uint32_t uiBtlTapGuardMs();

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }
static void wait(int ms) { emuClockStep((uint32_t)ms); }
static void tapCell(int i) {
  int x, y, w, h; btlMenuCellRect(i, &x, &y, &w, &h);
  battleTap((int16_t)(x + w / 2), (int16_t)(y + h / 2));
}
static void tapConfirm(bool yes) {
  int x1, x2, y, w, h; uiConfirmRects(&x1, &x2, &y, &w, &h);
  battleTap((int16_t)((yes ? x1 : x2) + w / 2), (int16_t)(y + h / 2));
}
static void settleMenu() {   // past the intro lines and the guard, at the menu
  for (int i = 0; i < 20 && btlMsgCount; i++) { wait(400); battleTap(233, 300); }
  wait(400);
}
static uint16_t px(int x, int y) { return gfx->buffer()[y * 466 + x]; }

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setup();
  emuFreezeClock(true);
  if (pet.isEgg()) pet.dbgHatchAs(6, false);
  while (pet.hasLearnOffer()) pet.declineLearn();
  char m[220];

  printf("== 1: RUN asks first, in a trainer fight\n");
  startTrainerBattle(3, false); settleMenu();
  ck(battleOpen && btlMenu == 0 && !btlMsgCount, "the battle menu is up");
  tapCell(3);
  ck(battleOpen && uiBtlLeaveAsking(), "RUN opens the confirm and does not leave");
  render();
  {
    int x1, x2, y, w, h; uiConfirmRects(&x1, &x2, &y, &w, &h);
    ck(px(x1 + w / 2, y + h / 2 - 20) == uiDialogFill(true, true), "its YES is the red of an action that ends something");
    ck(px(x2 + w / 2, y + h / 2 - 20) == uiDialogFill(false, true), "and NO is the neutral paper");
  }
  wait(400);
  battleTap(233, 120);
  ck(battleOpen && uiBtlLeaveAsking(), "a miss outside the buttons is eaten: the dialog is modal");
  wait(400);
  {   // the panel's blank space over the FIGHT cell under it: nothing below answers
    int x1, x2, y, w, h; uiConfirmRects(&x1, &x2, &y, &w, &h);
    int my = y - 30, mx = 150;
    ck(btlMenuIndexAt(mx, my) == 0 && !(my >= y && my < y + h), "(that point is the FIGHT cell's, above the dialog's buttons)");
    battleTap((int16_t)mx, (int16_t)my);
    ck(battleOpen && uiBtlLeaveAsking() && btlMenu == 0, "a tap on the dialog over FIGHT stays in the dialog (FIGHT does not open under it)");
  }
  wait(400);
  tapConfirm(false);
  ck(battleOpen && !uiBtlLeaveAsking() && btlMenu == 0, "NO stays in the fight, back at the menu");
  wait(400);
  tapCell(3); wait(400);
  tapConfirm(true);
  ck(!battleOpen, "YES leaves the trainer fight");

  printf("== 2: RUN asks first in a wild fight; YES tries to get away\n");
  emuFreezeClock(true);
  if (startWildBattle(currentExploreRegion(), false)) {
    settleMenu();
    tapCell(3);
    ck(battleOpen && btlWild && uiBtlLeaveAsking() && !btlMsgCount, "wild: RUN asks, nothing rolled yet");
    wait(400);
    tapConfirm(true);
    ck(!uiBtlLeaveAsking() && btlMsgCount > 0, "wild: YES rolls the escape (it says whether you got away)");
    for (int i = 0; i < 30 && battleOpen; i++) { wait(400); battleTap(233, 300); if (!btlMsgCount && btlMenu == 0 && battleOpen) break; }
  } else ck(false, "a wild fight could start");
  if (battleOpen) { battleOpen = false; btlWild = false; }

  printf("== 3: a bounced tap on a sub-screen's BACK does not land on RUN\n");
  startTrainerBattle(3, false); settleMenu();
  tapCell(0);
  ck(btlMenu == 1, "FIGHT opens the move list (a sub-screen with the strip)");
  wait(400);
  int sx, sy, sw, sh; uiNavStripRect(&sx, &sy, &sw, &sh);
  // a point that is both the strip's BACK on the sub-screen and RUN on the menu
  int bx = -1, by = -1;
  for (int y = sy + sh - 1; y >= sy && bx < 0; y--)
    for (int x = 233; x < sx + sw; x++) if (btlBackHit(x, y) && btlMenuIndexAt(x, y) == 3) { bx = x; by = y; break; }
  snprintf(m, sizeof m, "BACK and RUN share a point (%d,%d): the overlap the guard is for", bx, by);
  ck(bx >= 0, m);
  battleTap(bx, by);
  ck(btlMenu == 0 && !uiBtlLeaveAsking(), "the first tap is BACK: the menu");
  wait(uiBtlTapGuardMs() / 2);
  battleTap(bx, by);
  snprintf(m, sizeof m, "a second tap at the same point %u ms later does not reach RUN", (unsigned)(uiBtlTapGuardMs() / 2));
  ck(battleOpen && btlMenu == 0 && !uiBtlLeaveAsking(), m);
  wait(uiBtlTapGuardMs());
  battleTap(bx, by);
  ck(uiBtlLeaveAsking(), "after the guard the same point is RUN, and asks");
  wait(400); tapConfirm(false);
  ck(battleOpen && !uiBtlLeaveAsking(), "(NO: still fighting)");
  wait(400);
  tapCell(0); wait(400);
  ck(btlMenu == 1, "taps after the guard work as before (FIGHT)");

  printf("\n%s\n", fails ? "FAILED" : "all passed");
  return fails ? 1 : 0;
}
