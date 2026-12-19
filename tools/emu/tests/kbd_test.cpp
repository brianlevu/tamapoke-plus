// The trainer-name keyboard, driven by a finger (v11d).
//
// On v11c a player opened it from the player card and then NOTHING worked:
// letters, <- and OK were all ignored and the keyboard stayed on screen until
// the board was reset. Cause: onTap() tested the player card's branch before
// the keyboard's, and the trainer keyboard is opened FROM the player card,
// which stays open underneath -- every key went to the player card. render()
// tests kbOpen first, so the keyboard kept being drawn; back is refused there.
//
// Every earlier keyboard check called keyboardTap() or opened the PET
// keyboard from the card, whose branch comes after the keyboard's, so none of
// them could see it. This drives the REAL handleTouch() the way a finger does:
// touch-down, a few px of drift, 80-200 ms, touch-up, through the interrupt
// and the 50 Hz poll -- including with the panel dimmed and after an auto-off.
//
// It also holds the keyboard's visible way out (the BACK pill keeps the old name)
// and the TOUCHLOG diagnostics.
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "dex.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <chrono>
uint32_t g_seed = 0xC0FFEE;
FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0;
volatile bool g_touchDown = false;
void FakeESP::restart() { exit(0); }
int FakeSerial::available() { return 0; }
String FakeSerial::readStringUntil(char) { return String(""); }

void setup(); void loop();
extern Pet pet;
extern bool kbOpen, playerOpen, cardOpen, screenOff;
extern uint8_t dimStage, playerPage;
extern char nameBuf[12]; extern uint8_t nameLen;
extern uint32_t lastInteract;
void uiTileGo(int i);
uint8_t uiCurrentScreen();
extern const char *const SCREEN_NAME[];
void uiKbKeyRect(int i, int *x, int *y, int *w, int *h);
void uiKbCancelRect(int *x, int *y, int *w, int *h, bool hitArea);
bool uiTouchLogAt(int k, char *kind, const char **by, uint8_t *scr1);
void touchLogPrint();
int uiKbKeyAt(int x, int y);
bool uiKbCancelAt(int x, int y);
int touchLogLine(int line, char *buf, size_t cap);
void uiTouchLogPut(char kind, int x0, int y0, int x1, int y1, uint32_t dt, uint8_t scr0, uint8_t scr1, int8_t sfx, const char *by);
void uiTouchLogClear();

void render();
void uiNavBlocked();
extern uint32_t gNavHintUntil;
extern Arduino_Canvas *gfx;

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }

static void pump(int times) {
  for (int i = 0; i < times; i++) {
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    loop();
  }
}
// A finger: down at (x,y), drifting (dx,dy) while held for ms, then up.
static void finger(int x, int y, int dx, int dy, int ms) {
  g_touchX = x; g_touchY = y; g_touchDown = true;
  emuFireInterrupt();
  int steps = ms / 30 < 2 ? 2 : ms / 30;
  for (int k = 1; k <= steps; k++) {
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    g_touchX = x + dx * k / steps; g_touchY = y + dy * k / steps;
    emuFireInterrupt();
    loop();
  }
  g_touchDown = false;
  emuFireInterrupt();
  pump(3);
}
// a key's centre, with a jitter that differs per press (2..6 px, 80..200 ms)
static int seq = 0;
static void pressKey(int i) {
  int x, y, w, h; uiKbKeyRect(i, &x, &y, &w, &h);
  int j = 2 + (seq % 5), sx = (seq & 1) ? 1 : -1, sy = (seq & 2) ? 1 : -1;
  finger(x + w / 2 + sx * j / 2, y + h / 2 + sy * j / 2, sx * j, -sy * (j / 2), 80 + (seq * 37) % 121);
  seq++;
}
static void openFromPlayerCard() {
  uiTileGo(0);                 // the player tile
  playerPage = 0;
  pump(3);
  finger(233 + 3, 50 - 2, -2, 3, 120);   // the trainer's name, as a finger taps it
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setup();
  pump(4);
  if (pet.awaitingStarter()) pet.chooseStarter(0);
  pump(2);
  char m[160];

  printf("== open from the player card, type, delete, OK\n");
  pet.renameTrainer("ASH");
  openFromPlayerCard();
  ck(kbOpen, "tapping the trainer's name on the player card opens the keyboard");
  snprintf(m, sizeof m, "the panel says KEYBOARD (it says %s)", SCREEN_NAME[uiCurrentScreen()]);
  ck(strcmp(SCREEN_NAME[uiCurrentScreen()], "keyboard") == 0, m);
  ck(playerOpen, "the player card is still open underneath (the state that froze v11c)");
  ck(strcmp(nameBuf, "ASH") == 0, "the buffer starts as the current name");
  pressKey(28); pressKey(28); pressKey(28);              // <- <- <-
  ck(nameLen == 0, "three taps on <- empty the name (v11c ignored them)");
  pressKey(1); pressKey(14); pressKey(1);                // B O B
  snprintf(m, sizeof m, "letters typed by a finger land: '%s'", nameBuf);
  ck(strcmp(nameBuf, "BOB") == 0, m);
  pressKey(29);                                          // OK
  ck(!kbOpen, "OK closes the keyboard");
  ck(strcmp(pet.trainerName, "BOB") == 0, "and saves the new trainer name");
  ck(uiCurrentScreen() != 0 && playerOpen, "back on the player card");

  printf("== BACK pill: a visible way out that keeps the old name\n");
  {
    int x, y, w, h; uiKbCancelRect(&x, &y, &w, &h, false);
    ck(w >= 94, "the exit pill is as wide as every other BACK pill (>= 94 px)");
    int bad = 0;
    for (int cx : { x, x + w - 1 }) for (int cy : { y, y + h - 1 }) {
      int dx = cx - 233, dy = cy - 233;
      if (dx * dx + dy * dy > 227 * 227) bad++;
    }
    ck(bad == 0, "every corner of it is on the glass (r <= 227)");
    int hx, hy, hw, hh; uiKbCancelRect(&hx, &hy, &hw, &hh, true);
    int overlap = 0;
    for (int i = 0; i < 30; i++) {
      int kx, ky, kw, kh; uiKbKeyRect(i, &kx, &ky, &kw, &kh);
      if (kx < hx + hw && hx < kx + kw && ky - 3 < hy + hh && hy < ky + kh + 3) overlap++;
    }
    ck(overlap == 0, "its hit area overlaps no key's hit cell");
    // the hit band: as tall as the glass allows under the last key row
    int rows = 0, offGlass = 0, top = -1;
    for (int cy = 380; cy < 466; cy++) if (uiKbCancelAt(233, cy)) { rows++; if (top < 0) top = cy; }
    for (int cy = 380; cy < 466; cy++) for (int cx = 0; cx < 466; cx++)
      if (uiKbCancelAt(cx, cy) && (cx - 233) * (cx - 233) + (cy - 233) * (cy - 233) > 229 * 229) offGlass++;
    snprintf(m, sizeof m, "the exit's hit band is %d px tall at the centre (was 56, then 66), from y %d", rows, top);
    ck(rows >= 69, m);
    // a dead band between the keys' hit cells and the exit, at every column
    int minGap = 999, both = 0;
    for (int cx = 0; cx < 466; cx++) {
      int lastKey = -1, firstExit = -1;
      for (int cy = 300; cy < 466; cy++) {
        if (uiKbKeyAt(cx, cy) >= 0) lastKey = cy;
        if (firstExit < 0 && uiKbCancelAt(cx, cy)) firstExit = cy;
        if (uiKbKeyAt(cx, cy) >= 0 && uiKbCancelAt(cx, cy)) both++;
      }
      if (lastKey >= 0 && firstExit >= 0 && firstExit - lastKey < minGap) minGap = firstExit - lastKey;
    }
    snprintf(m, sizeof m, "dead band between a key cell and the exit: %d px at the closest column", minGap - 1);
    ck(minGap - 1 >= 6 && both == 0, m);
    ck(offGlass == 0, "no point of the hit band is beyond r 229");
    openFromPlayerCard();
    pressKey(25);                                        // Z
    ck(strcmp(nameBuf, "BOBZ") == 0, "typing again");
    finger(x + w / 2 - 4, y + h / 2 + 3, 3, -2, 140);
    ck(!kbOpen, "a finger on BACK leaves the keyboard");
    ck(strcmp(pet.trainerName, "BOB") == 0, "and the name is unchanged");
  }

  printf("== dimmed: the waking tap only wakes, the next one types\n");
  openFromPlayerCard();
  pressKey(28); pressKey(28); pressKey(28);
  lastInteract = millis() - 40000;   // past DIM1_MS
  pump(3);
  ck(dimStage > 0, "the panel dimmed while the keyboard was open");
  pressKey(0);
  ck(nameLen == 0, "the tap that wakes it does not type");
  pressKey(0);
  ck(nameLen == 1 && nameBuf[0] == 'A', "the next tap types");

  printf("== auto-off with the keyboard open, then woken\n");
  lastInteract = millis() - 200000;  // past AUTO_OFF_MS
  pump(3);
  printf("    screenOff=%d\n", (int)screenOff);
  pressKey(1);                       // wakes (if it was off or dimmed)
  pump(2);
  pressKey(1);
  ck(kbOpen && nameLen == 2 && nameBuf[1] == 'B', "after a wake the keyboard still takes taps");
  pressKey(29);
  ck(!kbOpen && strcmp(pet.trainerName, "AB") == 0, "and OK still saves");

  printf("== swipes on the keyboard are refused, never passed to the card under it\n");
  openFromPlayerCard();
  finger(233, 200, 0, 110, 150);    // down: back
  ck(kbOpen && playerOpen, "a swipe down is refused, and does not close the player card under the keyboard either");
  finger(300, 260, -120, 0, 150);   // horizontal: the tile axis
  ck(kbOpen && playerOpen, "a swipe sideways does not move the tile underneath");
  { int x, y, w, h; uiKbCancelRect(&x, &y, &w, &h, false); finger(x + w / 2, y + h / 2, 2, 2, 100); }
  ck(!kbOpen, "BACK leaves");

  printf("== a swipe on the keyboard does not cover the exit pill\n");
  {
    openFromPlayerCard();
    gNavHintUntil = 0;                // no toast left over from the swipes above
    render();
    static uint16_t before[466 * 466];
    memcpy(before, gfx->buffer(), sizeof before);
    finger(233, 200, 0, 110, 150);    // down: back, refused
    finger(300, 260, -120, 0, 150);   // sideways, refused
    // the emulator's clock runs fast between touches, so the toast the swipe
    // raised has already expired by here: raise it again and draw at once
    uiNavBlocked();
    render();
    int diff = 0;
    for (int y = 380; y < 466; y++) for (int x = 90; x < 376; x++)
      if (gfx->buffer()[y * 466 + x] != before[y * 466 + x]) diff++;
    snprintf(m, sizeof m, "after swipes, the exit's rows (y 380..465) are pixel-identical (%d differ)", diff);
    ck(diff == 0, m);
    // v13e (I2): the exit is the inside strip from y 394 -- ink, the cream
    // "v BACK" and the track-coloured parent name, nothing else -- and no
    // key cell reaches it (the last row cedes its gutter in every column)
    int pd = 0, inkPx = 0;
    for (int y = 394; y < 466; y++) for (int x = 0; x < 466; x++) {
      int dx = x - 233, dy = y - 233; if (dx * dx + dy * dy > 229 * 229) continue;
      uint16_t c = gfx->buffer()[y * 466 + x];
      if (c == 0x2946) inkPx++; else if (c != 0xF77C && c != 0xDE97) pd++;
    }
    int keyIn = 0;
    for (int y = 394; y < 466; y++) for (int x = 0; x < 466; x++) if (uiKbKeyAt(x, y) >= 0) keyIn++;
    snprintf(m, sizeof m, "the keyboard's exit is the inside strip from y 394: %d ink px, %d px of another colour, %d key-cell px in it", inkPx, pd, keyIn);
    ck(pd == 0 && inkPx > 10000 && keyIn == 0, m);
    { int x, y, w, h; uiKbCancelRect(&x, &y, &w, &h, false); finger(x + w / 2, y + h / 2, 2, 2, 100); }
    ck(!kbOpen, "and the exit still leaves");
  }

  printf("== TOUCHLOG\n");
  {
    char kind; const char *by; uint8_t scr1;
    ck(uiTouchLogAt(0, &kind, &by, &scr1) && kind == 'T' && by && strcmp(by, "keyboard") == 0,
       "the last touch is logged as a TAP taken by the keyboard");
    bool sawWake = false;
    for (int k = 0; k < 12; k++) if (uiTouchLogAt(k, &kind, &by, &scr1) && kind == 'W') sawWake = true;
    (void)sawWake;
    touchLogPrint();
  }

  printf("== TOUCHLOG is bounded: empty, full, wrapped, odd ids, and a host that is not reading\n");
  {
    char b[200];
    auto lines = [&] { int n = 0; while (touchLogLine(n - 1, b, sizeof b) >= 0) n++; return n; };
    uiTouchLogClear();
    ck(lines() == 1, "empty ring: the header only");
    ck(touchLogLine(-1, b, sizeof b) > 0 && strstr(b, "touchlog screen=") && b[strlen(b) - 1] == '\n', "the header is a whole line");
    for (int i = 0; i < 5; i++) uiTouchLogPut('T', i, i, i, i, 100, i, i, 0, "x");
    ck(lines() == 1 + 5, "partial ring: header + 5");
    for (int i = 0; i < 30; i++) uiTouchLogPut('T', i, 0, i, 0, 90, i % 26, (i + 1) % 26, -1, "test");
    ck(lines() == 1 + 12, "full ring: header + 12, never more");
    // 259 = 256 + 3: a uint8_t counter has wrapped to 3 here and indexed the ring below its start
    uiTouchLogClear();
    for (int i = 0; i < 259; i++) uiTouchLogPut('T', i % 466, 0, 1, 1, 7, i % 26, i % 26, 0, "w259");
    ck(lines() == 1 + 12, "after 259 touches (past a uint8_t's wrap) the ring prints 12");
    ck(touchLogLine(0, b, sizeof b) > 0 && strstr(b, "by=w259"), "and its oldest line is a real entry, not memory below the ring");
    // wraparound: far past a uint8_t's 256 (the old counter wrapped there)
    for (int i = 0; i < 700; i++) uiTouchLogPut('T', i % 466, 0, 1, 1, 70000, i % 26, 25 - i % 26, (int8_t)(i % 7) - 1, "wrap");
    ck(lines() == 1 + 12, "after 700 touches the ring still prints exactly 12");
    int sane = 0;
    for (int k = 0; k < 12; k++) {
      int n = touchLogLine(k, b, sizeof b);
      if (n > 0 && n < (int)sizeof b && b[n - 1] == '\n' && strstr(b, "by=wrap") && strstr(b, "65535ms")) sane++;
    }
    ck(sane == 12, "every wrapped line is whole, by=wrap, dt clamped");
    // one entry for every screen id, plus unknown ids, a NULL by and a junk kind
    uiTouchLogClear();
    for (int sc = 0; sc < 26; sc++) uiTouchLogPut('T', 1, 2, 3, 4, 5, sc, sc, 0, "scr");
    uiTouchLogPut('T', 1, 2, 3, 4, 5, 200, 255, 99, nullptr);
    uiTouchLogPut('\n', 1, 2, 3, 4, 5, 26, 27, -1, "odd");
    bool ok = true;
    for (int k = 0; k < 12; k++) { int n = touchLogLine(k, b, sizeof b); if (n <= 0 || b[n - 1] != '\n') ok = false; }
    ck(ok, "every screen id, unknown ids, NULL by and a junk kind all format");
    int n = touchLogLine(10, b, sizeof b);
    ck(n > 0 && strstr(b, "?->?") && strstr(b, "by=-") && strstr(b, "sfx=other"), "unknown screen ids print as ?, NULL by as -");
    char tiny[12];
    n = touchLogLine(11, tiny, sizeof tiny);
    ck(n > 0 && n < (int)sizeof tiny && strlen(tiny) == (size_t)n, "a too-small buffer truncates, terminated");
    ck(touchLogLine(12, b, sizeof b) < 0 && touchLogLine(-2, b, sizeof b) < 0, "out-of-range lines are refused");
    // a host that never reads: the handler must come back, and quickly
    g_serialRoom = 0;
    uint32_t t0 = millis();
    touchLogPrint();
    long ms = (long)(millis() - t0);   // the sketch's own clock, which the 150 ms bound is in
    g_serialRoom = 4096;
    snprintf(m, sizeof m, "TOUCHLOG against a full TX buffer returns (%ld ms)", ms);
    ck(ms < 400, m);
    uiTouchLogClear();
  }

  printf(fails ? "kbd_test: %d FAILED\n" : "kbd_test: all passed\n", fails);
  return fails ? 1 : 0;
}
