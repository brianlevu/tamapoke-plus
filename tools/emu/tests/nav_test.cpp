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
extern uint8_t gymRegion, galleryRegion, releaseStep;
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
bool uiNavTabShown(int dir);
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
void uiNavTabLabelBox(int dir, const char *name, int *x, int *w, int *pitch);
void uiNavTabDrawnRect(int dir, int *x, int *y, int *w, int *h);
int uiNavTabBorder();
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
  goTile(4); martPage = 1; pump(2);
  path(rimX(118, 210), rimY(118, 210), rimX(150, 210), rimY(150, 210), 400);
  snprintf(msg, sizeof msg, "a drag along the scrollbar arc pages the Mart (page %u)", martPage);
  ck(on("mart") && martPage != 1, msg);
  goTile(4); martPage = 1; pump(2);
  path(rimX(30, 210), rimY(30, 210), rimX(62, 210), rimY(62, 210), 400);
  snprintf(msg, sizeof msg, "...the same drag OFF the arc does not page (page %u, %s)", martPage, scr());
  ck(on("mart") && martPage == 1, msg);
  martPage = 0;

  // ---- the side tabs are the swipes' tap twins ----
  int tx, ty;
  goTile(2); tabCentre(-1, &tx, &ty); tap(tx, ty);
  ck(uiTileIndex() == 1 && on("party"), "the pet's LEFT tab goes to PARTY");
  goTile(2); tabCentre(1, &tx, &ty); tap(tx, ty);
  ck(uiTileIndex() == 3 && on("explore"), "the pet's RIGHT tab goes to EXPLORE");
  goTile(4); tabCentre(-1, &tx, &ty); tap(tx, ty);
  ck(uiTileIndex() == 3, "the Mart's left tab goes to EXPLORE");
  goTile(4); tabCentre(1, &tx, &ty); tap(tx, ty);
  ck(uiTileIndex() == 5, "the Mart's right tab goes to GYMS");
  // drawn and hit from one predicate: no tab at either end of the axis
  goTile(0);
  ck(!uiNavTabShown(-1) && uiNavTabShown(1), "PLAYER shows a right tab and no left one");
  goTile(6);
  ck(uiNavTabShown(-1) && !uiNavTabShown(1), "DEX shows a left tab and no right one");
  goTile(0); tabCentre(-1, &tx, &ty); tap(tx, ty);
  ck(uiTileIndex() == 0 && on("player"), "PLAYER has no left tab: its spot does nothing");
  goTile(6); tabCentre(1, &tx, &ty); tap(tx, ty);
  ck(uiTileIndex() == 6, "DEX has no right tab: its spot does nothing");

  // ---- one name per place: walk TILE[] in all six languages; each tab's word
  // is in the title of the screen it opens (the pet's place name is its HOME
  // label, under the care buttons). A trailing '.' marks a shortened name.
  {
    bool ok = true; char why[200] = "";
    for (int l = 0; l < LANG_COUNT && ok; l++) {
      setLang((Lang)l);
      for (int t = 0; t < 7 && ok; t++) {
        std::string word = uiTileTabName(t);
        if (!word.empty() && word.back() == '.') word.pop_back();
        goTile(t); pump(2);
        bool found = false;
        for (auto &e : printed()) {
          bool titleBand = t == 2 ? e.first >= 400 : e.first < 110;
          if (titleBand && e.second.find(word) != std::string::npos) found = true;
        }
        if (!found) { ok = false; snprintf(why, sizeof why, " -- lang %d tile %d: \"%s\" not in its title", l, t, word.c_str()); }
      }
    }
    setLang(LANG_EN);
    snprintf(msg, sizeof msg, "every tab's word is in its destination's title, in all six languages%s", why);
    ck(ok, msg);
    // and every label keeps >= 3 px inside the drawn tab's 2 px border
    bool pad = true; char pw[160] = "";
    for (int l = 0; l < LANG_COUNT; l++) {
      setLang((Lang)l);
      for (int t = 0; t < 7; t++) for (int dir : { -1, 1 }) {
        int dx, dy, dw, dh; uiNavTabDrawnRect(dir, &dx, &dy, &dw, &dh);
        (void)dy; (void)dh;
        int bd = uiNavTabBorder();
        int lx, lw, pitch; uiNavTabLabelBox(dir, uiTileTabName(t), &lx, &lw, &pitch);
        (void)pitch;
        if (lx - (dx + bd) < 3 || (dx + dw - bd) - (lx + lw) < 3) {
          if (pad) snprintf(pw, sizeof pw, " -- lang %d \"%s\" pads %d/%d", l, uiTileTabName(t),
                            lx - (dx + bd), (dx + dw - bd) - (lx + lw));
          pad = false;
        }
      }
    }
    setLang(LANG_EN);
    snprintf(msg, sizeof msg, "every tab label keeps >= 3 px of padding in all six languages%s", pw);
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
      for (int k = 0; k < 2; k++) {
        screenPowerWhy(false, "test"); lastInteract = millis();
        sp.open(); sp.page(k); lastRender = 0; pump(1); lastRender = 0; pump(1);
        std::vector<uint16_t> &v = k ? b : a;
        v.assign(gfx->buffer(), gfx->buffer() + 466 * 466);
      }
      for (int y = 0; y < 466; y++)
        for (int x = 0; x < 466; x++) {
          if (a[y * 466 + x] == b[y * 466 + x]) continue;
          int dx = x - 233, dy = y - 233;
          bool inBack = x >= bx && x < bx + bw && y >= by && y < by + bh && dx * dx + dy * dy <= 214 * 214;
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
      { "card 3",   [] { clean(); cardOpen = true; cardPage = 3; } },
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
        if (in && strcmp(txt, T(S_NAV_BACK))) {
          if (!bad++) snprintf(first, sizeof first, " -- %s: \"%s\" at %d,%d size %d", sc.name, txt, x, y, sz);
        }
      }
      if (f) fclose(f);
    }
    movePickOpen = false; galleryOpen = false; playerPage = 0; cardPage = 0;
    clean();
    snprintf(msg, sizeof msg, "no text but BACK's own label inside its hit rect, on %d screens with a pill%s", shown, first);
    ck(bad == 0 && shown >= 12, msg);
  }

  // ...and the tile axis dots: on every tile with a BACK pill, fill the hit
  // rect with a sentinel colour, draw the dots, and see that none landed there
  {
    int bx, by, bw, bh; uiNavBackRect(&bx, &by, &bw, &bh);
    int worst = 0, at = -1, tiles = 0;
    for (int t = 0; t < 7; t++) {
      goTile(t);
      if (!uiNavBackShown()) continue;
      tiles++;
      gfx->fillRect(bx, by, bw, bh, 0xF81F);
      uiDrawTileDots();
      int n = 0;
      for (int y = by; y < by + bh && y < 466; y++)
        for (int x = bx; x < bx + bw; x++) if (gfx->buffer()[y * 466 + x] != 0xF81F) n++;
      if (n > worst) { worst = n; at = t; }
    }
    clean();
    snprintf(msg, sizeof msg, "the tile dots draw nothing inside the BACK hit rect on the %d tiles with a pill (worst %d px, tile %d)",
             tiles, worst, at);
    ck(worst == 0 && tiles >= 5, msg);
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
      uint16_t left = fb[(by + 6) * 466 + x1 + bw / 2], right = fb[(by + 6) * 466 + x2 + bw / 2];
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
  ck(on("main"), "the Mart's BACK pill returns to the pet");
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
  tap(120, 430);
  ck(on("gym"), "ladder: a tap low on the glass beside the pill stays");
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
        for (int d = -1; d <= 1; d += 2)
          if (uiNavTabShown(d) && uiTileIndex() >= 0 && q.t == uiTileTabName(uiTileIndex() + d)) hit = true;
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
