// Visible navigation (v11), driven the way a finger drives it.
//
// This began as an independent audit's probe: real touch PATHS through
// handleTouch() -- down, a run of moves 25 ms apart, up -- rather than calls to
// onSwipe()/onTap(), because the bugs it found were all in how a gesture is
// READ, which a direct call skips. At facce09 it recorded: slow, diagonal and
// short swipes that did nothing; a swipe starting near the Mart's edge paging
// the Mart instead of leaving it; a dozen near-miss taps that threw you off the
// screen; a tap above the gym ladder flipping it to HARD; swipe-up switching
// the region under you; and a 3 s hold on the pet offering to release it.
//
// Each of those is an assertion here, from a known screen, and each says where
// it expected to be. Geometry comes from the sketch's own helpers, never from
// numbers copied into this file (CLAUDE.md trap 3).
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "party.h"
#include "i18n.h"
#include "items.h"
#include "species.h"
#include <string>
#include <vector>
#include <chrono>
#include <cstring>
#include <thread>
uint32_t g_seed = 0xC0FFEE; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0; volatile bool g_touchDown = false;
void FakeESP::restart() { exit(0); }
int FakeSerial::available() { return 0; }
String FakeSerial::readStringUntil(char) { return String(""); }
void setup(); void loop();
extern Pet pet;
uint8_t uiCurrentScreen(); int uiTileIndex(); void uiTileGo(int i);
extern const char *const SCREEN_NAME[];
extern bool gymOpen, gymPick, playerOpen, cardOpen, menuOpen, clockOpen, clockEdit, kbOpen,
            galleryOpen, galleryPick, releaseConfirm, gymHard, partyOpen;
extern uint8_t gymRegion, galleryRegion, releaseStep, gymPage;
void gymHeaderRects(int *pillTop, int *pillBot, int *rowTop);
void gymRowRect(int i, int *x, int *y, int *w, int *h);
void uiNavTabRect(int dir, int *x, int *y, int *w, int *h);
void uiNavBackRect(int *x, int *y, int *w, int *h);
bool uiNavHintShowing();
int uiMenuRowCenterY(int i);
void uiReleaseRects(uint8_t step, int *yesX, int *noX, int *y, int *w, int *h);
bool inPetZone(int16_t x, int16_t y);
void openKeyboard();
void openClock(); extern bool avatarPickOpen, bagOpen, boxOpen, partyPick, trainOpen, lanOpen, pickOpen; extern uint8_t pickTrainer;
void uiDoneChipRect(int *x, int *y, int *w, int *h);
void startSpeedGame();
extern bool spdOpen;
extern uint8_t martPage, cardPage;
extern bool movePickOpen; extern uint8_t movePickPage, galleryPage, playerPage;
extern Arduino_Canvas *gfx;
extern uint32_t lastRender, lastInteract;
extern bool screenOff, galleryDirty;
void uiDrawTileDots();
void uiConfirmRects(int *b1x, int *b2x, int *y, int *w, int *h);
uint16_t uiDialogFill(bool action, bool destructive);
extern ItemKey martConfirmItem;
extern uint8_t choiceKind;
extern uint32_t choiceUntil;
extern bool releaseLive, gNight;
bool uiNavBackShown();
void screenPowerWhy(bool off, const char *why);
uint8_t uiPlayerMedalsPage();
const char *uiNavParentName();
void uiNavStripRect(int *x, int *y, int *w, int *h);
bool uiBarHintShowing(); uint8_t uiBarHintCount(); void uiBarHintReset(); uint32_t uiBarHintMs(); uint32_t uiBarHintAge();
void uiBarHintRect(int *x, int *y, int *w, int *h); void uiBarHintHandTip(int *x, int *y);
bool uiNavPulse(); int uiNavStripTop(); void setLang(Lang l);
const char *uiNavStripName(int t);
#include <cmath>
// a point on the glass at radius r, angle a degrees clockwise from 12 o'clock
static int rimX(double a, double r) { return (int)lround(233 + r * sin(a * M_PI / 180)); }
static int rimY(double a, double r) { return (int)lround(233 - r * cos(a * M_PI / 180)); }

static int bad = 0;
static void ck(bool ok, const char *w) { printf("%s  %s\n", ok ? "PASS" : "FAIL", w); if (!ok) bad++; }
void emuFreezeClock(bool on); void emuClockStep(uint32_t ms);
static void pump(int n) {
  for (int i = 0; i < n; i++) { std::this_thread::sleep_for(std::chrono::milliseconds(25)); loop(); }
}
// Gestures run on a FROZEN clock stepped by hand: the reader's windows are
// what is under test, so its idea of a gesture's length must be exactly what
// the check says -- not that plus however long each rendered frame took. (On
// wall-clock time a "900 ms" swipe intermittently ran past 1200 ms.)
static void stepLoop(int ms) { emuClockStep((uint32_t)ms); loop(); }
static void path(int x0, int y0, int x1, int y1, int ms) {
  int steps = ms / 25; if (steps < 2) steps = 2;
  int per = ms / steps;
  emuFreezeClock(true);
  g_touchX = x0; g_touchY = y0; g_touchDown = true; emuFireInterrupt(); stepLoop(1);
  for (int i = 1; i <= steps; i++) {
    g_touchX = x0 + (x1 - x0) * i / steps; g_touchY = y0 + (y1 - y0) * i / steps;
    emuFireInterrupt(); stepLoop(per);
  }
  g_touchDown = false; emuFireInterrupt(); stepLoop(25);
  emuFreezeClock(false);
  pump(3);
}
static void tap(int x, int y) { path(x, y, x, y, 100); }
static void hold(int x, int y, int ms) {
  emuFreezeClock(true);
  g_touchX = x; g_touchY = y; g_touchDown = true; emuFireInterrupt();
  for (int t = 0; t < ms; t += 25) { emuFireInterrupt(); stepLoop(25); }
  g_touchDown = false; emuFireInterrupt(); stepLoop(25);
  emuFreezeClock(false);
  pump(3);
}
static const char *scr() { return SCREEN_NAME[uiCurrentScreen()]; }
static bool on(const char *s) { return !strcmp(scr(), s); }
static void clean() {
  menuOpen = clockOpen = clockEdit = kbOpen = cardOpen = playerOpen = false;
  releaseConfirm = false; releaseStep = 0;
  uiTileGo(2); pump(3);
}
static void goTile(int t) { clean(); uiTileGo(t); pump(3); }
static void tabCentre(int dir, int *x, int *y) {
  int rx, ry, rw, rh; uiNavTabRect(dir, &rx, &ry, &rw, &rh);
  *x = rx + rw / 2; *y = ry + rh / 2;
}
static void backCentre(int *x, int *y) {
  int rx, ry, rw, rh; uiNavBackRect(&rx, &ry, &rw, &rh);
  *x = rx + rw / 2; *y = ry + rh / 2;
}
static void openKantoLadder() { goTile(5); gymPick = false; gymRegion = 0; pump(2); }

const char *uiTileTabName(int i);
static const char *TEXTLOG = "nav_test_text.log";
// What the last flushed frame printed: (y, text), from the emulator's text log.
static std::vector<std::pair<int, std::string>> printed() {
  std::vector<std::pair<int, std::string>> out;
  FILE *f = fopen(TEXTLOG, "r"); char line[512];
  while (f && fgets(line, sizeof line, f)) {
    // size \t x \t y \t colour \t text (which may hold spaces)
    char *p = line; int field = 0, y = 0;
    while (field < 4 && (p = strchr(p, '\t'))) { p++; field++; if (field == 2) y = atoi(p); }
    if (!p) continue;
    std::string t(p); while (!t.empty() && (t.back() == '\n' || t.back() == '\r')) t.pop_back();
    out.push_back({ y, t });
  }
  if (f) fclose(f);
  return out;
}

int main() {
  setenv("TP_TEXTLOG", TEXTLOG, 1);
  setup(); pump(6);
  char msg[160];
  clean();
  ck(on("main") && uiTileIndex() == 2, "starts on the pet tile");

  // ---- swipes the gesture reader used to drop ----
  goTile(2); path(330, 233, 130, 233, 300);
  ck(uiTileIndex() == 3, "a plain swipe left moves to EXPLORE");
  goTile(2); path(330, 233, 130, 233, 900);
  snprintf(msg, sizeof msg, "a SLOW swipe (900 ms) still moves (tile %d)", uiTileIndex());
  ck(uiTileIndex() == 3, msg);
  goTile(2); path(330, 200, 150, 290, 300);
  snprintf(msg, sizeof msg, "a DIAGONAL swipe (dx 180, dy 90) still moves (tile %d)", uiTileIndex());
  ck(uiTileIndex() == 3, msg);
  goTile(2); path(300, 233, 230, 233, 200);
  snprintf(msg, sizeof msg, "a SHORT but clear swipe (70 px) still moves (tile %d)", uiTileIndex());
  ck(uiTileIndex() == 3, msg);
  goTile(2); path(330, 233, 290, 233, 200);
  ck(uiTileIndex() == 2, "...but a 40 px nudge is not a swipe (the reader has a floor)");
  goTile(2); path(300, 150, 230, 330, 300);
  ck(uiTileIndex() == 2 && !cardOpen, "...and a steep diagonal is neither left nor up");

  // ---- the rim only grabs on its bar ----
  goTile(4);
  ck(on("mart"), "on the Mart");
  path(440, 240, 160, 240, 300);
  snprintf(msg, sizeof msg, "a swipe starting at the Mart's right EDGE leaves for GYMS (%s, tile %d)",
           scr(), uiTileIndex());
  ck(uiTileIndex() == 5, msg);
  // The guard itself: a drag ALONG the rim pages only when it starts on the
  // scrollbar's arc (4-5 o'clock). The same drag at 1-2 o'clock is a diagonal,
  // which the reader ignores -- it used to page from anywhere past radius 186.
  // v13k R1: the Mart pages with its side tabs now and has no arc, so the
  // positive case runs on the gym ladder, which keeps its arc for rows 6-8
  openKantoLadder(); gymPage = 0; pump(2);
  path(rimX(118, 210), rimY(118, 210), rimX(150, 210), rimY(150, 210), 400);
  snprintf(msg, sizeof msg, "a drag along the scrollbar arc pages the gym ladder (page %u)", gymPage);
  ck(gymOpen && !gymPick && gymPage == 1, msg);
  goTile(4); martPage = 1; pump(2);
  path(rimX(118, 210), rimY(118, 210), rimX(150, 210), rimY(150, 210), 400);
  snprintf(msg, sizeof msg, "...and the same drag on the Mart (tabs, no arc) pages nothing (page %u)", martPage);
  ck(on("mart") && martPage == 1, msg);
  goTile(4); martPage = 1; pump(2);
  path(rimX(30, 210), rimY(30, 210), rimX(62, 210), rimY(62, 210), 400);
  snprintf(msg, sizeof msg, "...the same drag OFF the arc does not page (page %u, %s)", martPage, scr());
  ck(on("mart") && martPage == 1, msg);
  martPage = 0;

  // ---- nav B (v13e): no side tabs. Their spots do nothing on any ring
  // screen, the swipe is the way along the ring, and it BUMPS at both ends.
  // (v11's tabs were the swipes' tap twins; Brian picked nav B knowing it
  // drops them -- the dots in the strip are the visible cue now.)
  int tx, ty;
  goTile(2); tabCentre(-1, &tx, &ty); tap(tx, ty);
  ck(uiTileIndex() == 2 && on("main"), "home: a tap where the LEFT tab was stays home");
  goTile(2); tabCentre(1, &tx, &ty); tap(tx, ty);
  ck(uiTileIndex() == 2 && on("main"), "home: a tap where the RIGHT tab was stays home");
  goTile(4); tabCentre(-1, &tx, &ty); tap(tx, ty);
  ck(uiTileIndex() == 4, "the Mart: a tap where its left tab was stays");
  goTile(2); path(130, 233, 330, 233, 300);
  ck(uiTileIndex() == 1 && on("party"), "...while a swipe right from home goes to PARTY (the mechanism is live)");
  goTile(4); path(330, 233, 130, 233, 300);
  ck(uiTileIndex() == 5, "a swipe left from the Mart goes to GYMS");
  goTile(0); path(130, 233, 330, 233, 300);
  ck(uiTileIndex() == 0 && on("player"), "PLAYER is the left end: a swipe right bumps");
  goTile(6); path(330, 233, 130, 233, 300);
  ck(uiTileIndex() == 6, "DEX is the right end: a swipe left bumps");

  // ---- one name per place: walk TILE[] in all six languages; each ring
  // screen's name is printed once, in its strip (y >= the strip's top), and
  // fits that strip's chord with >= 6 px to spare on each side.
  {
    bool ok = true, pad = true; char why[200] = "", pw[160] = "";
    for (int l = 0; l < LANG_COUNT; l++) {
      setLang((Lang)l);
      for (int t = 0; t < 7; t++) {
        goTile(t); pump(2);
        std::string word = uiNavStripName(t);   // v13p: on its tile, so a tabbed screen's page ("ME 1/8") is in it
        int sx, sy, sw, sh; uiNavStripRect(&sx, &sy, &sw, &sh);
        int n = 0;
        for (auto &e : printed()) if (e.first >= sy && e.second == word) n++;
        if (n != 1 && ok) { ok = false; snprintf(why, sizeof why, " -- lang %d tile %d: \"%s\" printed %d times in its strip", l, t, word.c_str(), n); }
        // the name's row is y 414..427: the chord at its bottom row
        int dy = 427 - 233, half = (int)sqrt(233.0 * 233 - dy * dy);
        int w = (int)word.size() * 12 - 2;
        if (w / 2 > half - 6 && pad) { pad = false; snprintf(pw, sizeof pw, " -- lang %d \"%s\" is %d px, the chord %d", l, word.c_str(), w, 2 * half); }
      }
    }
    setLang(LANG_EN);
    snprintf(msg, sizeof msg, "every ring screen's name is printed once in its strip, in all six languages%s", why);
    ck(ok, msg);
    snprintf(msg, sizeof msg, "every strip name fits the glass with >= 6 px each side in all six languages%s", pw);
    ck(pad, msg);
  }

  // ---- no page indicator inside the BACK pill's hit rect: the dots and the
  // "n/m" counters sat in x 167..299, y 372..466. Render each paged screen on
  // two pages and compare that rect: anything that changes with the page is an
  // indicator. Inside r <= 214 only, so the rim scrollbar (r ~225) is left out.
  {
    struct P { const char *name; void (*open)(); void (*page)(int); };
    static const P PAGED[] = {
      { "movepick", [] { clean(); movePickOpen = true; },   [](int p) { movePickPage = (uint8_t)p; } },
      { "mart",     [] { movePickOpen = false; goTile(4); },                       [](int p) { martPage = (uint8_t)p; } },
      { "gallery",  [] { clean(); galleryOpen = true; galleryPick = false; },     [](int p) { galleryPage = (uint8_t)p; galleryDirty = true; } },
      { "player",   [] { galleryOpen = false; goTile(0); },                       [](int p) { playerPage = p ? uiPlayerMedalsPage() : 0; } },
    };
    pet.ageMinutes = 29u * MINUTES_PER_LEVEL;       // Lv.30: more moves than one page holds
    int bx, by, bw, bh; uiNavBackRect(&bx, &by, &bw, &bh);
    for (const P &sp : PAGED) {
      std::vector<uint16_t> a, b;
      int elsewhere = 0, inside = 0, fx = -1, fy = -1;
      std::vector<int> barRows;
      for (int k = 0; k < 2; k++) {
        screenPowerWhy(false, "test"); lastInteract = millis();
        sp.open(); sp.page(k); lastRender = 0; pump(1); lastRender = 0; pump(1);
        std::vector<uint16_t> &v = k ? b : a;
        v.assign(gfx->buffer(), gfx->buffer() + 466 * 466);
        // v13p (design review 1): the bar's own label carries the page
        // ("MART 1/4", "DEX 1/18"), as the brief asks; a tap there is BACK on
        // every page, so its rows are a label, not an indicator under a thumb.
        // Only a strip line holding "n/N" is let off; the dots and anything else are not.
        for (auto &e : printed()) if (e.first >= 400 && e.second.find('/') != std::string::npos) barRows.push_back(e.first);
      }
      for (int y = 0; y < 466; y++)
        for (int x = 0; x < 466; x++) {
          if (a[y * 466 + x] == b[y * 466 + x]) continue;
          int dx = x - 233, dy = y - 233;
          bool inBack = x >= bx && x < bx + bw && y >= by && y < by + bh && dx * dx + dy * dy <= 214 * 214;
          // v13f: ME's medals page names itself (and its count) in the ring strip's
          // name row; ring strips have no BACK, so that row is no indicator under a thumb
          if (inBack && !strcmp(sp.name, "player") && y >= 410 && y < 430) continue;
          { bool bar = false; for (int ry : barRows) if (y >= ry && y < ry + 14) bar = true; if (inBack && bar) continue; }
          if (inBack) { if (!inside++) { fx = x; fy = y; } }
          else elsewhere++;
        }
      snprintf(msg, sizeof msg, "%s: no page indicator inside the BACK hit rect (%d px change there; %d elsewhere, on %s)",
               sp.name, inside, elsewhere, scr());
      if (inside) snprintf(msg + strlen(msg), sizeof msg - strlen(msg), ", first at %d,%d", fx, fy);
      ck(inside == 0 && elsewhere > 0, msg);
    }
    movePickOpen = false; movePickPage = 0; martPage = 0; galleryPage = 0; playerPage = 0; galleryOpen = false;
    clean();
  }
  // ...and no TEXT inside the BACK hit rect on any screen with a pill but the
  // pill's own label: clock's "TamaPoke v3.30" sat at y 368..383 (v11b gate).
  // Read from what was printed, each string's size-s box against the rect.
  {
    struct Sc { const char *name; void (*open)(); };
    static const Sc SCR[] = {
      { "clock",    [] { clean(); clockOpen = true; } },
      { "player",   [] { goTile(0); } },
      { "party",    [] { goTile(1); } },
      { "explore",  [] { goTile(3); } },
      { "mart",     [] { goTile(4); } },
      { "gympick",  [] { goTile(5); } },
      { "dexpick",  [] { goTile(6); } },
      { "medals",   [] { goTile(0); playerPage = uiPlayerMedalsPage(); } },
      { "movepick", [] { clean(); movePickOpen = true; } },
      { "gallery",  [] { clean(); galleryOpen = true; galleryPick = false; galleryDirty = true; } },
      { "card",     [] { clean(); cardOpen = true; cardPage = 0; } },
      { "card 1",   [] { clean(); cardOpen = true; cardPage = 1; } },
      { "card 2",   [] { clean(); cardOpen = true; cardPage = 2; } },
    };
    int bx, by, bw, bh; uiNavBackRect(&bx, &by, &bw, &bh);
    int bad = 0, shown = 0; char first[160] = "";
    for (const Sc &sc : SCR) {
      screenPowerWhy(false, "test"); lastInteract = millis();
      sc.open(); lastRender = 0; pump(1); lastRender = 0; pump(1);
      if (!uiNavBackShown()) continue;
      shown++;
      FILE *f = fopen(TEXTLOG, "r"); char line[512];
      while (f && fgets(line, sizeof line, f)) {
        int sz, x, y; char col[16]; char txt[256] = "";
        if (sscanf(line, "%d\t%d\t%d\t%15[^\t]\t%255[^\n]", &sz, &x, &y, col, txt) < 5) continue;
        int w = (int)strlen(txt) * 6 * sz, h = 8 * sz;
        bool in = x < bx + bw && bx < x + w && y < by + bh && by < y + h;
        // v13e (I2): the strip's second line, the parent's name, is part of BACK
        if (in && strcmp(txt, T(S_NAV_BACK)) && strcmp(txt, uiNavParentName())) {
          if (!bad++) snprintf(first, sizeof first, " -- %s: \"%s\" at %d,%d size %d", sc.name, txt, x, y, sz);
        }
      }
      if (f) fclose(f);
    }
    movePickOpen = false; galleryOpen = false; playerPage = 0; cardPage = 0;
    clean();
    snprintf(msg, sizeof msg, "no text but BACK's own label inside its hit rect, on %d screens with a pill%s", shown, first);
    // v13e: the ring screens (player, party, explore, mart, gympick,
    // dexpick, medals) have no BACK under nav B, so 6 of the 13 show it
    ck(bad == 0 && shown >= 6, msg);   // v13e: 6 -- the card lost its 4th page (D6)
  }

  // ...and the tile axis dots: on every INSIDE screen of a tile (one with
  // BACK: a region's dex grid, a gym ladder, a party sheet), fill the screen
  // with a sentinel colour, draw the dots, and see that none landed anywhere --
  // dots belong to the ring (v13e). The ring itself must draw them.
  {
    int worst = 0, tiles = 0; const char *at = "";
    struct In { const char *name; void (*open)(); };
    static const In INSIDE[] = {
      { "gallery", [] { goTile(6); galleryPick = false; galleryDirty = true; pump(2); } },
      { "gym",     [] { openKantoLadder(); } },
    };
    for (auto &in : INSIDE) {
      in.open();
      if (!uiNavBackShown()) continue;
      tiles++;
      gfx->fillRect(0, 0, 466, 466, 0xF81F);
      uiDrawTileDots();
      int n = 0;
      for (int i = 0; i < 466 * 466; i++) if (gfx->buffer()[i] != 0xF81F) n++;
      if (n > worst) { worst = n; at = in.name; }
    }
    goTile(1); gfx->fillRect(0, 0, 466, 466, 0xF81F); uiDrawTileDots();
    int ring = 0; for (int i = 0; i < 466 * 466; i++) if (gfx->buffer()[i] != 0xF81F) ring++;
    clean();
    snprintf(msg, sizeof msg, "the tile dots draw nothing on the %d inside screens (worst %d px, %s), and %d px on PARTY",
             tiles, worst, at, ring);
    ck(worst == 0 && tiles == 2 && ring > 1000, msg);
  }

  // ---- the colour rule itself: green = do it, red = cannot be undone, and a
  // cancel is neither (green meant "do it" in the Mart but "stay" in farewell,
  // red meant destructive in release but celebratory on EVOLVE)
  {
    uint16_t green = uiDialogFill(true, false), red = uiDialogFill(true, true);
    uint16_t c0 = uiDialogFill(false, false), c1 = uiDialogFill(false, true);
    ck(green != red && c0 == c1 && c0 != green && c0 != red,
       "dialog colours: action green, destructive action red, cancel one neutral colour that is neither");
  }

  // ---- one confirm style: the Mart's buy dialog had no scrim and stacked YES
  // over NO. Each yes/no dialog is rendered and checked on its pixels: the
  // scrim's dark rows above the panel, and two buttons side by side on the
  // shared rects with the panel's white between them (where a stacked button
  // would be).
  {
    // destructive: the action cannot be undone. actRight: release's second
    // question, which swaps the sides on purpose.
    struct D { const char *name; void (*open)(); void (*close)(); bool destructive; bool actRight; };
    static const D DLG[] = {
      { "mart buy",   [] { goTile(4); pet.wallet = 5000; martConfirmItem = IT_SUPERPOTION; }, [] { martConfirmItem = ITEM_NONE; }, false, false },
      { "evolve",     [] { goTile(2); choiceKind = 1; choiceUntil = millis() + 12000; },                   [] { choiceKind = 0; }, false, false },
      { "farewell",   [] { goTile(2); choiceKind = 2; choiceUntil = millis() + 12000; },                   [] { choiceKind = 0; }, true, false },
      { "retire",     [] { goTile(2); choiceKind = 3; choiceUntil = millis() + 12000; },                   [] { choiceKind = 0; }, true, false },
      { "release",    [] { goTile(2); releaseConfirm = true; releaseStep = 1; releaseLive = true; },
                      [] { releaseConfirm = false; releaseStep = 0; releaseLive = false; }, true, false },
      { "release 2",  [] { goTile(2); releaseConfirm = true; releaseStep = 2; releaseLive = true; },
                      [] { releaseConfirm = false; releaseStep = 0; releaseLive = false; }, true, true },
    };
    int x1, x2, by, bw, bh; uiConfirmRects(&x1, &x2, &by, &bw, &bh);
    for (const D &d : DLG) {
      screenPowerWhy(false, "test"); lastInteract = millis();
      d.open(); lastRender = 0; pump(1); lastRender = 0; pump(1);
      const uint16_t *fb = gfx->buffer();
      uint16_t scrim = gNight ? 0x0000 : 0x2104;
      int scrimRows = 0;
      for (int y = 100; y <= 120; y += 2) if (fb[y * 466 + 233] == scrim && fb[y * 466 + 180] == scrim) scrimRows++;
      uint16_t white = fb[(by - 20) * 466 + 233];          // the panel, above the buttons
      // each button's fill: on its middle row, 12 px in from its left end (v13:
      // the buttons are 60 px pills centred in their 94 px hit rects, so the
      // hit rect's top rows are panel now, and the label sits at the centre)
      uint16_t left = fb[(by + bh / 2) * 466 + x1 + 12], right = fb[(by + bh / 2) * 466 + x2 + 12];
      uint16_t gap = fb[(by + bh / 2) * 466 + (x1 + bw + x2) / 2];
      // and nothing drawn over it: the BACK pill (y 388..432) would cross the gap
      uint16_t lowGap = fb[400 * 466 + (x1 + bw + x2) / 2];
      snprintf(msg, sizeof msg, "%s: scrimmed (%d/11 rows), two side-by-side buttons, nothing over it (left %04X right %04X gap %04X low gap %04X panel %04X)",
               d.name, scrimRows, left, right, gap, lowGap, white);
      ck(scrimRows == 11 && left != white && right != white && gap == white && lowGap == white, msg);
      // one colour, one meaning: the action green, or red when it cannot be
      // undone; cancel always the neutral paper. Read off the drawn buttons.
      uint16_t act = d.actRight ? right : left, cancel = d.actRight ? left : right;
      uint16_t wantAct = uiDialogFill(true, d.destructive), wantCancel = uiDialogFill(false, d.destructive);
      snprintf(msg, sizeof msg, "%s: the action is %s (%04X, want %04X) and cancel is neutral (%04X, want %04X)",
               d.name, d.destructive ? "red" : "green", act, wantAct, cancel, wantCancel);
      ck(act == wantAct && cancel == wantCancel, msg);
      // nothing is drawn over a dialog: no BACK pill ink on the button rows
      if (!strcmp(d.name, "mart buy")) {
        // YES reaches into where the BACK pill's hit rect is; that tap buys
        int bx, bby, bbw, bbh; uiNavBackRect(&bx, &bby, &bbw, &bbh);
        int tx = bx + 10, ty = bby + 10;                 // inside both
        bool inYes = tx >= x1 && tx < x1 + bw && ty >= by && ty < by + bh;
        uint32_t before = pet.wallet;
        tap(tx, ty);
        snprintf(msg, sizeof msg, "a tap on YES where BACK's hit rect would be buys (%s, wallet %u -> %u, on %s)",
                 inYes ? "inside YES" : "NOT inside YES", (unsigned)before, (unsigned)pet.wallet, scr());
        ck(inYes && on("mart") && martConfirmItem == ITEM_NONE && pet.wallet < before, msg);
      }
      d.close();
    }
    clean();
  }

  // ---- BACK is a pill, and it is the only tap that exits ----
  int bx, by;
  backCentre(&bx, &by);
  goTile(4); tap(bx, by);
  ck(on("mart"), "the Mart is on the ring: a tap where BACK was stays (nav B)");
  goTile(4); path(233, 150, 233, 330, 300);
  ck(on("main"), "...and a swipe down from the Mart returns to the pet");
  openKantoLadder();
  ck(on("gym"), "on the Kanto ladder");
  tap(bx, by);
  ck(on("gympick"), "the ladder's BACK pill returns to the region chooser");

  // ---- near misses do nothing ----
  openKantoLadder();
  int pt, pb, rt; gymHeaderRects(&pt, &pb, &rt);
  bool hard0 = gymHard;
  tap(233, (pb + rt) / 2);
  snprintf(msg, sizeof msg, "ladder: a tap in the dead band (y %d) neither toggles nor exits", (pb + rt) / 2);
  ck(on("gym") && gymHard == hard0, msg);
  tap(40, 120);
  ck(on("gym") && gymHard == hard0, "ladder: a tap far left of the pill does not toggle it");
  tap(233, (pt + pb) / 2);
  ck(on("gym") && gymHard != hard0, "ladder: ...while a tap ON the pill does (the mechanism is live)");
  gymHard = hard0;
  {
    int rx, ry, rw, rh; gymRowRect(0, &rx, &ry, &rw, &rh);
    tap(233, ry + rh + 3);
    ck(on("gym"), "ladder: a tap in the gap between rows stays");
  }
  tap(120, 396);
  ck(on("gym"), "ladder: a tap low on the glass beside BACK's column, above the strip, stays");
  // I2 (v13e): the whole strip is BACK, not just the old pill's column
  tap(120, 430);
  ck(!on("gym"), "ladder: a tap on the strip far left of the old pill goes back");
  openKantoLadder();
  uint8_t r0 = gymRegion;
  path(233, 330, 233, 150, 300);
  ck(on("gym") && gymRegion == r0, "ladder: swipe UP no longer switches the region");

  goTile(0); tap(140, 215);
  ck(on("player"), "player card: tapping a badge stays");
  goTile(6); tap(233, 350);
  ck(on("dexpick"), "Pokedex chooser: a tap below the list stays");
  goTile(6); galleryPick = false; galleryRegion = 0; pump(2);
  uint8_t g0 = galleryRegion;
  path(233, 330, 233, 150, 300);
  ck(on("gallery") && galleryRegion == g0, "Pokedex grid: swipe UP no longer switches the region");
  goTile(4); tap(233, 60);
  ck(on("mart"), "Mart: tapping the header stays");
  goTile(4); tap(233, 130);
  ck(on("mart"), "Mart: tapping the wallet stays");
  goTile(1); tap(140, 110);
  ck(on("party"), "party: a tap in an empty corner stays");
  goTile(2); path(233, 330, 233, 150, 300);
  ck(on("card"), "swipe up on the pet opens its card");
  tap(233, 300);
  ck(on("card"), "card: tapping the body stays");
  tap(bx, by);
  ck(on("main"), "card: BACK returns to the pet");


  // ---- v13g (USE BAR, option B): the first 3 refused sideways swipes inside
  // point at the bar; the 4th is the plain nudge and pulse again ----
  {
    printf("== v13g: a refused sideways swipe inside says \"use the bar\" (3 per boot)\n");
    uiBarHintReset();
    auto settle = [](int ms) { emuFreezeClock(true); for (int t = 0; t < ms; t += 50) { emuClockStep(50); loop(); } emuFreezeClock(false); };
    // never on a ring screen: a sideways swipe there pages
    goTile(2);
    path(330, 250, 130, 250, 300);
    ck(!uiBarHintShowing() && uiBarHintCount() == 0, "ring: a sideways swipe pages, and no bar hint (count 0)");
    goTile(1);
    path(130, 250, 330, 250, 300);
    path(330, 250, 130, 250, 300);
    ck(!uiBarHintShowing() && uiBarHintCount() == 0, "ring: on PARTY either way, no bar hint either");
    // an inside screen: the pet's card
    goTile(2); path(233, 330, 233, 150, 300);
    ck(on("card") && uiNavBackShown(), "the card is an inside screen with the strip");
    for (int i = 1; i <= 4; i++) {
      settle(1600);
      path(330, 250, 130, 250, 300);
      bool show = uiBarHintShowing();
      char m[200];
      snprintf(m, sizeof m, "refused swipe %d: still on the card, BACK pulses, and the bar hint is %s", i, i <= 3 ? "up" : "NOT up (3 per boot)");
      ck(on("card") && uiNavPulse() && show == (i <= 3), m);
      if (i == 1) {
        // what it draws: the toast's words at size 2, on the glass, over the strip
        auto P = printed();
        int found = 0;
        for (auto &t : P) if (t.second == "SWIPE DOWN OR TAP") found++;
        ck(found == 1, "the toast says SWIPE DOWN OR TAP");
        settle(300);   // at rest: risen, the hand up
        int bx, by, bw, bh; uiBarHintRect(&bx, &by, &bw, &bh);
        ck(by + bh < uiNavStripTop(), "the toast sits above the strip");
        uint16_t fill = gfx->buffer()[(by + bh / 2) * 466 + bx + 8];
        ck(fill == UI_INK, "in uiDrawNavHint's ink (white type on it)");
        int tx, ty; uiBarHintHandTip(&tx, &ty);
        int lx, ly, lw, lh; uiNavBackRect(&lx, &ly, &lw, &lh);
        ck(tx >= lx && tx < lx + lw && ty >= ly && ty < ly + lh, "the hand's fingertip is on BACK's hit area");
        uint16_t hand = gfx->buffer()[(ty - 30) * 466 + tx];
        ck(hand == UI_WHITE, "and the hand is drawn there, pointing down at it");
        // every language's toast fits the glass at size 2
        Lang was = gLang;
        int worst = 0;
        for (int l = 0; l < 6; l++) {
          setLang((Lang)l);
          uiBarHintRect(&bx, &by, &bw, &bh);
          // the round ends' outer points and the straight edge's four ends
          int pts[6][2] = { { bx, by + bh / 2 }, { bx + bw - 1, by + bh / 2 },
                            { bx + bh / 2, by }, { bx + bw - 1 - bh / 2, by },
                            { bx + bh / 2, by + bh - 1 }, { bx + bw - 1 - bh / 2, by + bh - 1 } };
          for (auto &q : pts) {
            int r = (int)ceil(sqrt(pow(q[0] - 233.0, 2) + pow(q[1] - 233.0, 2)));
            if (r > worst) worst = r;
          }
        }
        setLang(was);
        snprintf(m, sizeof m, "in all 6 languages the toast stays within r 221 (worst r %d)", worst);
        ck(worst <= 221, m);
        // v13g: it goes by itself at BAR_HINT_MS (1.5 s), with no tap: still up
        // 50 ms before, gone 50 ms after, and its words leave the frame
        ck(uiBarHintMs() >= 1400 && uiBarHintMs() <= 1600, "the hint is set to show for about 1.5 s");
        emuFreezeClock(true);
        while (uiBarHintShowing() && uiBarHintAge() + 50 < uiBarHintMs()) { emuClockStep(10); loop(); }
        snprintf(m, sizeof m, "at %u ms (50 ms before its time) it is still up, on the card", (unsigned)uiBarHintAge());
        ck(uiBarHintShowing() && uiBarHintAge() + 50 >= uiBarHintMs() && on("card"), m);
        for (int t = 0; t < 100; t += 10) { emuClockStep(10); loop(); }
        ck(!uiBarHintShowing() && on("card"), "50 ms after 1.5 s it has gone by itself, with no tap, still on the card");
        for (int t = 0; t < 150; t += 10) { emuClockStep(10); loop(); }   // the next frame (100 ms at rest)
        int left = 0;
        for (auto &t : printed()) if (t.second == "SWIPE DOWN OR TAP") left++;
        ck(left == 0, "and by the next frame its words have left the screen");
        emuFreezeClock(false);
      }
      if (i == 2) {
        // it takes no taps: BACK under it still goes back
        int x, y; backCentre(&x, &y);
        tap(x, y);
        ck(on("main") && !uiBarHintShowing(), "while it shows, BACK still goes back (and the hint goes with the tap)");
        path(233, 330, 233, 150, 300);
        ck(on("card"), "(back to the card)");
      }
      if (i == 3) {
        tap(233, 250);
        ck(on("card") && !uiBarHintShowing(), "a tap anywhere else puts it away, and stays on the card");
      }
    }
    settle(1600);
    ck(!uiBarHintShowing(), "and it never comes back by itself");
    // the dex gallery's grid is drawn only when dirty: its expiry must still
    // take the toast off the glass, not leave its last frame standing
    uiBarHintReset();
    goTile(6); galleryPick = false; galleryDirty = true; pump(2);
    ck(on("gallery") && uiNavBackShown(), "the dex gallery is an inside screen with the strip");
    path(330, 250, 130, 250, 300);
    ck(on("gallery") && uiBarHintShowing(), "a refused swipe there raises the bar hint");
    emuFreezeClock(true);
    for (int t = 0; t < 400; t += 10) { emuClockStep(10); loop(); }
    {
      int up = 0;
      for (auto &t : printed()) if (t.second == "SWIPE DOWN OR TAP") up++;
      ck(up == 1, "(its words are on the gallery's frame)");
    }
    while (uiBarHintShowing()) { emuClockStep(10); loop(); }
    for (int t = 0; t < 200; t += 10) { emuClockStep(10); loop(); }
    {
      int left = 0;
      for (auto &t : printed()) if (t.second == "SWIPE DOWN OR TAP") left++;
      ck(left == 0 && on("gallery"), "when it expires the gallery redraws: its words leave the screen");
    }
    emuFreezeClock(false);
    clean();
  }

  // ---- where back is refused, it says so ----
  goTile(2); openKeyboard(); pump(2);
  ck(on("keyboard"), "the keyboard is open");
  path(233, 150, 233, 330, 300);
  ck(on("keyboard") && !uiNavHintShowing(), "keyboard: swipe down is refused (it says no by sound), and no toast covers the exit");
  kbOpen = false;

  // ---- minigames: DONE at 12 o'clock ----
  goTile(2); startSpeedGame(); pump(3);
  ck(spdOpen, "the reaction game is running");
  { int dx, dy, dw, dh; uiDoneChipRect(&dx, &dy, &dw, &dh);
    ck(dw >= 94 && dh >= 94, "the DONE chip's hit area is finger-sized");
    tap(dx + dw / 2, dy + dh / 2); }
  ck(!spdOpen, "DONE leaves the game");

  // ---- every screen a tap can reach has a VISIBLE, LABELLED way out (v11d)
  //
  // The trainer-name keyboard had none: back is refused there on purpose, and
  // its only exit was knowing that OK keeps the old name. A child who opened it
  // by accident was stuck. For each screen below: render it, find a printed
  // exit label -- the BACK pill, a side tab naming the next tile, or a named
  // exit (LET GO, SKIP, DONE, RUN) -- tap the middle of that label as
  // a finger would, and require the screen to change.
  printf("\n-- every screen has a labelled way out\n");
  {
    pet.renameTrainer("ASH");
    while (pet.hasLearnOffer()) pet.declineLearn();
    struct Scr { const char *name; void (*open)(); };
    static const Scr SCREENS[] = {
      { "player",    [] { goTile(0); } },
      { "party",     [] { goTile(1); } },
      { "explore",   [] { goTile(3); } },
      { "mart",      [] { goTile(4); } },
      { "gympick",   [] { goTile(5); } },
      { "gym",       [] { openKantoLadder(); } },
      { "dexpick",   [] { goTile(6); } },
      { "gallery",   [] { goTile(6); galleryPick = false; galleryDirty = true; pump(2); } },
      { "card",      [] { clean(); cardOpen = true; cardPage = 0; pump(2); } },
      { "keyboard (trainer, from the player card)",
                     [] { goTile(0); playerPage = 0; pump(2); tap(233, 50); } },
      { "keyboard (pet, from its card)",
                     [] { clean(); cardOpen = true; cardPage = 0; pump(2); tap(233, 50); } },
      { "avpick",    [] { goTile(0); playerPage = 0; avatarPickOpen = true; pump(2); } },
      { "clock",     [] { clean(); openClock(); pump(2); } },
      { "menu",      [] { goTile(2); tap(233, 50); } },
      { "bag",       [] { clean(); bagOpen = true; pump(2); } },
      { "box",       [] { goTile(1); boxOpen = true; pump(2); } },
      { "party full",[] { goTile(1); partyPick = true; pump(2); } },
      { "movepick",  [] { clean(); cardOpen = true; cardPage = 2; movePickOpen = true; pump(2); } },
      { "train",     [] { clean(); trainOpen = true; pump(2); } },
      { "minigame",  [] { clean(); startSpeedGame(); pump(2); } },
      { "lan",       [] { goTile(5); lanOpen = true; pump(2); } },
      { "pick",      [] { openKantoLadder(); pickOpen = true; pickTrainer = 0; pump(2); } },
      { "learn",     [] { clean(); pet.learnQueue[0] = pet.moves[0] ? pet.moves[0] : 1; pet.learnQCount = 1; pump(2); } },
    };
    const char *named[] = { T(S_NAV_BACK), T(S_BACK), T(S_PARTY_LETGO), T(S_LEARN_SKIP), T(S_DONE), T(S_BTL_RUN) };
    auto reset = [] {
      avatarPickOpen = bagOpen = boxOpen = partyPick = trainOpen = lanOpen = pickOpen = false;
      movePickOpen = galleryOpen = galleryPick = spdOpen = false;
      lastInteract = millis(); screenOff = false;   // awake: a waking tap only wakes
      while (pet.hasLearnOffer()) pet.declineLearn();
      clean();
    };
    // where the player is: the screen, plus the in-screen choice a LET GO ends
    auto sig = [] { return std::string(scr()) + (partyPick ? "+choice" : "") + (pet.hasLearnOffer() ? "+offer" : ""); };
    for (auto &sc : SCREENS) {
      reset();
      sc.open();
      pump(2);
      std::string at = scr();
      // v13e, nav B: a ring screen's way out is the swipe its dots show, not
      // a label. It must show the strip's dots and a swipe down must leave.
      if (uiTileIndex() >= 0 && !uiNavBackShown() && !partyPick) {
        int sx, sy, sw, sh; uiNavStripRect(&sx, &sy, &sw, &sh);
        bool strip = false;
        for (auto &e : printed()) if (e.first >= sy && e.second == uiNavStripName(uiTileIndex())) strip = true;
        std::string before = sig();
        path(233, 150, 233, 330, 300); pump(2);
        bool left = sig() != before;
        char m[200];
        snprintf(m, sizeof m, "%-40s (%s): a ring screen: %s, and a swipe down %s", sc.name, at.c_str(),
                 strip ? "its name is in the strip" : "NO STRIP", left ? ("goes to " + sig()).c_str() : "STAYS");
        ck(strip && left, m);
        continue;
      }
      // every printed string with its box, from this frame's log
      struct P { int sz, x, y; std::string t; };
      std::vector<P> ps;
      { FILE *f = fopen(TEXTLOG, "r"); char line[512];
        while (f && fgets(line, sizeof line, f)) {
          P q; unsigned col; char buf[400] = {0};
          int wx = 0;
          if (sscanf(line, "%d\t%d\t%d\t%u\tw%d\t%399[^\n]", &q.sz, &q.x, &q.y, &col, &wx, buf) == 6) { q.t = buf; ps.push_back(q); }
          else if (sscanf(line, "%d\t%d\t%d\t%u\t%399[^\n]", &q.sz, &q.x, &q.y, &col, buf) == 5) { q.t = buf; ps.push_back(q); }
        }
        if (f) fclose(f); }
      std::vector<P> exits;
      for (auto &q : ps) {
        bool hit = false;
        for (auto *n : named) if (q.t == n) hit = true;
        if (hit) exits.push_back(q);
      }
      bool left = false; std::string how = "no exit label printed";
      for (auto &q : exits) {
        reset(); sc.open(); pump(2);
        std::string before = sig();
        tap(q.x + (int)q.t.size() * 3 * q.sz, q.y + 4 * q.sz);
        pump(2);
        if (sig() != before) { left = true; how = "\"" + q.t + "\" -> " + sig(); break; }
        how = "\"" + q.t + "\" printed, but tapping it stays on " + before;
      }
      char m[200];
      snprintf(m, sizeof m, "%-40s (%s): %s", sc.name, at.c_str(), how.c_str());
      ck(left, m);
      if (!strncmp(sc.name, "keyboard", 8))
        ck(!strcmp(pet.trainerName, "ASH"), "  and leaving the keyboard that way kept the trainer's name");
    }
    reset();
    while (pet.hasLearnOffer()) pet.declineLearn();   // TRAIN/minigame may have queued one
    pump(2);
  }

  // ---- no 3-second release, and the release that replaces it ----
  goTile(2);
  int16_t sp0 = pet.speciesId;
  hold(233, 220, 3600);
  ck(!releaseConfirm && pet.speciesId == sp0 && pet.ceremony == CER_NONE,
     "a 3.6 s hold on the pet offers NO release");
  // a level gained while the suite ran can queue a learn offer, which is modal
  while (pet.hasLearnOffer()) pet.declineLearn();
  goTile(2); tap(233, 50);
  ck(on("menu"), "the name band opens the menu");
  tap(233, uiMenuRowCenterY(5));
  ck(releaseConfirm && releaseStep == 1, "menu RELEASE arms step 1 of the confirm");
  int yx1, nx1, yy, yw, yh, yx2, nx2;
  uiReleaseRects(1, &yx1, &nx1, &yy, &yw, &yh);
  uiReleaseRects(2, &yx2, &nx2, &yy, &yw, &yh);
  bool clear = true;
  for (int x = yx1; x < yx1 + yw; x += 4) for (int y = yy; y < yy + yh; y += 4) if (inPetZone(x, y)) clear = false;
  for (int x = yx2; x < yx2 + yw; x += 4) for (int y = yy; y < yy + yh; y += 4) if (inPetZone(x, y)) clear = false;
  ck(clear, "neither YES lies over the petting zone");
  ck(yx1 != yx2, "the two YESes are in different places, so one double tap cannot do both");
  ck(yw >= 94 && yh >= 94, "the confirm buttons are finger-sized");
  tap(233, 200);
  ck(releaseConfirm && releaseStep == 1, "a tap on the pet behind the dialog does nothing");
  tap(yx1 + yw / 2, yy + yh / 2);
  ck(releaseConfirm && releaseStep == 2 && pet.ceremony == CER_NONE, "YES once only asks again");
  tap(yx1 + yw / 2, yy + yh / 2);
  ck(!releaseConfirm && pet.speciesId == sp0 && pet.ceremony == CER_NONE,
     "a second tap where the first YES was is NO -- the pet stays");
  goTile(2); tap(233, 50); tap(233, uiMenuRowCenterY(5));
  tap(yx1 + yw / 2, yy + yh / 2); tap(yx2 + yw / 2, yy + yh / 2);
  ck(!releaseConfirm && pet.ceremony == CER_RELEASE,
     "YES then YES (in its new place) releases (the farewell ceremony starts)");

  printf("\n%s (%d failure%s)\n", bad ? "NAV FAILED" : "nav ok", bad, bad == 1 ? "" : "s");
  return bad ? 1 : 0;
}
