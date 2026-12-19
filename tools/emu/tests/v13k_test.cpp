// v13k (NAVSYS, Brian 2026-12-15): one design system for the nav.
//
//   1 R1: ME, the box, WILD and the gym ladder page with the SAME side tabs,
//     each naming the page it goes to (n/N, wrapping); ME and the box hide the
//     rim arc the tabs replace
//   2 WILD (B): the region between the tabs, starters on top, EASY / HARD
//     below the tabs' hit rects
//   3 party / box (S): the shelves' hit rects (84 x 104, on the glass, clear of
//     the tabs), the SWAP banner carried from the party into the box, the trade
//     returning to the party with DONE, and the party never emptied
//   4 gyms (4c): GYM / LINK are two equal 180 x 75 cells; the tapped one grows
//     in place (taps ignored while it runs); 3 taps to a gym fight, the LINK
//     half's HOST / JOIN the same two cells; BACK shrinks home to the choice
//   5 results (R5): gym win, wild win and catch on one template, OK and BACK
//     leave to where the fight began
//   6 badges: the hard ring's deep gold is >= 3:1 on the cream page
//   9 R1 on the team picker, the LINK picker and the battle bag (round 4):
//     they page with the side tabs and wrap, no rim arc or pager cell, and no
//     tab rect covers a cell, your plate or its HP numbers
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
#include "inventory.h"
#include "items.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
uint32_t g_seed = 13; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0; volatile bool g_touchDown = false;
void FakeESP::restart() { exit(0); }
int FakeSerial::available() { return 0; }
String FakeSerial::readStringUntil(char) { return String(""); }

void setup(); void render(); void loop();
void emuFreezeClock(bool on); void emuClockStep(uint32_t ms);
void uiTileGo(int i); int uiTileIndex(); uint8_t uiCurrentScreen();
extern const char *const SCREEN_NAME[];
void onTap(int16_t x, int16_t y); void onSwipeV(int dir);
extern const char *gTapBy;
extern Pet pet; extern Party party; extern Arduino_Canvas *gfx;
static uint16_t px(int x, int y) { return gfx->buffer()[y * 466 + x]; }
extern bool playerOpen, partyOpen, boxOpen, exploreOpen, gymOpen, gymPick, lanOpen, pickOpen, battleOpen;
extern bool btlOver, btlWon, btlWild, btlLink;
extern uint8_t playerPage, boxPage, gymRegion, boxSwapFrom, boxSel, partyDetail, boxDetail;
extern uint8_t btlResKind, btlMsgCount;
extern uint32_t btlWinUntil;
extern int8_t btlTrainer;
void uiNavTabRect(int dir, int *x, int *y, int *w, int *h);
int uiPageTabAt(int16_t x, int16_t y);
bool uiRimBarShown();
bool uiNavBackShown();
const char *uiNavParentName();
int8_t exploreRegionHit(int16_t x, int16_t y);
uint8_t currentExploreRegion();
void wildCellRect(int i, int *x, int *y, int *w, int *h);
int wildCellAt(int16_t x, int16_t y);
void boxSlotRect(int i, int *x, int *y, int *w, int *h);
int boxSlotAt(int16_t x, int16_t y);
void partySlotPos(int i, int *cx, int *cy);
bool partyHubAt(int16_t x, int16_t y);
bool uiDoneBannerUp();
void choiceCellRect(int i, int *x, int *y, int *w, int *h);
int choiceCellAt(int16_t x, int16_t y);
bool uiGrowBusy();
void gymRowRect(int i, int *x, int *y, int *w, int *h);
void uiPickGoRect(int *x, int *y, int *w, int *h);
void battleTap(int16_t x, int16_t y);
void resOkRect(int *x, int *y, int *w, int *h);
uint16_t uiBadgeHaloDeep();
extern bool gymHard, lanWantHost; extern uint8_t gymPage, pickTrainer;
void uiDifHitRect(int *x0, int *y0, int *x1, int *y1);
int uiSwapShakeDx(); void uiSwapBannerRect(int *x, int *y, int *w, int *h); bool uiNavAnimating();
void btlResultDismiss();
extern bool galleryOpen, galleryPick, martOpen; extern uint8_t galleryRegion, galleryPage, martPage, rpickPage; extern int16_t galleryDetail;
void onRim(int dir); uint8_t uiPagerPages(); bool uiPageTabsShown();
bool startWildBattle(uint8_t region, bool hard);
void startTrainerBattle(uint8_t idx, bool hard);
extern char btlMsg[6][40]; extern uint8_t btlMsgCount; extern uint32_t btlMsgAt;
static void sayOne() { strcpy(btlMsg[0], "x"); btlMsgCount = 1; btlMsgAt = millis(); }

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }
static const char *LOG = "v13k_test.tlog";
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
// v13p: the side tabs print nothing (arrows only); the bar names the page.
// Both answers come from the sketch: its drawn tab rects and its "n/N".
const char *uiTabPageText();
void uiNavTabDrawnRect(int dir, int *x, int *y, int *w, int *h);
static int tabText() {
  int n = 0;
  for (int d = -1; d <= 1; d += 2) { int x, y, w, h; uiNavTabDrawnRect(d, &x, &y, &w, &h);
    for (auto &t : V) if (t.x < x + w && t.x + (int)t.s.size() * 6 * t.size > x && t.y < y + h && t.y + 7 * t.size > y) n++; }
  return n;
}
// a line in the bar (y >= 400) that ends in " n/N", n/N the sketch's own
static bool barPage() {
  std::string pg = std::string(" ") + uiTabPageText();
  if (pg.size() < 4) return false;
  for (auto &t : V) if (t.y >= 400 && t.s.size() > pg.size() && t.s.compare(t.s.size() - pg.size(), pg.size(), pg) == 0) return true;
  return false;
}
static bool scr(const char *n) { return !strcmp(SCREEN_NAME[uiCurrentScreen()], n); }
static void wait(int ms) { emuClockStep((uint32_t)ms); }
static void tapRect(int x, int y, int w, int h) { onTap((int16_t)(x + w / 2), (int16_t)(y + h / 2)); }
static void tapTab(int dir) { int x, y, w, h; uiNavTabRect(dir, &x, &y, &w, &h); tapRect(x, y, w, h); }
static bool onGlass(int x, int y, int r = 229) { int dx = x - 233, dy = y - 233; return dx * dx + dy * dy <= r * r; }
static bool overlaps(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh) {
  return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}
static int tileOf(const char *name) {
  for (int i = 0; i < 7; i++) { uiTileGo(i); if (scr(name)) return i; }
  return -1;
}
static double lum565(uint16_t c) {
  double v[3] = { ((c >> 11) & 31) / 31.0, ((c >> 5) & 63) / 63.0, (c & 31) / 31.0 };
  for (double &x : v) x = x <= 0.03928 ? x / 12.92 : pow((x + 0.055) / 1.055, 2.4);
  return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2];
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setenv("TP_TEXTLOG", LOG, 1);
  setup();
  for (int i = 0; i < 4; i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);
  emuFreezeClock(true);
  char m[260];
  const int T_ME = tileOf("player"), T_PARTY = tileOf("party"), T_WILD = tileOf("explore"), T_GYM = tileOf("gympick");
  snprintf(m, sizeof m, "the four tiles exist (me %d, party %d, wild %d, gym %d)", T_ME, T_PARTY, T_WILD, T_GYM);
  ck(T_ME >= 0 && T_PARTY >= 0 && T_WILD >= 0 && T_GYM >= 0, m);

  printf("== 1: R1 -- one paging control\n");
  {
    uiTileGo(T_ME); frame();
    ck(scr("player") && playerPage == 0, "ME opens on its first page");
    snprintf(m, sizeof m, "ME: the tabs print nothing (%d), the strip ends in the page %s", tabText(), uiTabPageText());
    ck(tabText() == 0 && !strcmp(uiTabPageText(), "1/8") && barPage(), m);
    ck(!uiRimBarShown(), "ME draws no rim arc (the tabs replace it)");
    tapTab(1); ck(playerPage == 1, "ME: the right tab goes to page 2");
    tapTab(-1); tapTab(-1); ck(playerPage == 7, "ME: the left tab wraps from page 1 to the last");
    tapTab(1); ck(playerPage == 0, "ME: the right tab wraps from the last to page 1");
    // the tab never reaches the trainer name or the avatar
    int x, y, w, h; uiNavTabRect(-1, &x, &y, &w, &h);
    ck(y > 146, "ME: the tabs' hit rects start below the avatar (y > 146)");
  }

  printf("== 2: WILD (B) -- region between the tabs\n");
  {
    uiTileGo(T_WILD); frame();
    uint8_t r0 = currentExploreRegion();
    for (int dir = -1; dir <= 1; dir += 2) {
      int x, y, w, h; uiNavTabRect(dir, &x, &y, &w, &h);
      ck(exploreRegionHit((int16_t)(x + w / 2), (int16_t)(y + h / 2)) == dir, dir < 0 ? "WILD: the left tab is the region step -1" : "WILD: the right tab is the region step +1");
      for (int i = 0; i < 2; i++) {
        int cx, cy, cw, ch; wildCellRect(i, &cx, &cy, &cw, &ch);
        ck(!overlaps(x, y, w, h, cx, cy, cw, ch), "WILD: an EASY/HARD cell is clear of a tab's hit rect");
        int both = 0;
        for (int yy = y; yy < y + h; yy++) for (int xx = x; xx < x + w; xx++) if (wildCellAt((int16_t)xx, (int16_t)yy) >= 0) both++;
        ck(both == 0, "WILD: no point of a tab's hit rect starts a fight");
        ck(onGlass(cx, cy + ch) && onGlass(cx + cw, cy + ch), "WILD: the cells' bottom corners are on the glass");
      }
    }
    tapTab(1);
    ck(scr("explore") && currentExploreRegion() != r0, "WILD: the right tab changes the region and stays on WILD");
    tapTab(-1);
    ck(currentExploreRegion() == r0, "WILD: the left tab steps it back");
    frame();
    snprintf(m, sizeof m, "WILD: the tabs print nothing (%d), the strip says the region page %s", tabText(), uiTabPageText());
    ck(tabText() == 0 && uiTabPageText()[0] && barPage(), m);
  }

  printf("== 3: party / box (S)\n");
  {
    // the shelves' rects: 84 x 104, on the glass, clear of the tabs and of each other
    bool ok = true, clear = true, glass = true;
    for (int i = 0; i < 6; i++) {
      int x, y, w, h; boxSlotRect(i, &x, &y, &w, &h);
      if (w != 84 || h != 104) ok = false;
      if (!onGlass(x, y) || !onGlass(x + w, y) || !onGlass(x, y + h) || !onGlass(x + w, y + h)) glass = false;
      for (int dir = -1; dir <= 1; dir += 2) { int tx, ty, tw, th; uiNavTabRect(dir, &tx, &ty, &tw, &th); if (overlaps(x, y, w, h, tx, ty, tw, th)) clear = false; }
      for (int j = 0; j < i; j++) { int a, b, c, d; boxSlotRect(j, &a, &b, &c, &d); if (overlaps(x, y, w, h, a, b, c, d)) clear = false; }
      if (boxSlotAt((int16_t)(x + w / 2), (int16_t)(y + h / 2)) != i) ok = false;
      if (boxSlotAt((int16_t)x, (int16_t)y) != i || boxSlotAt((int16_t)(x + w - 1), (int16_t)(y + h - 1)) != i) ok = false;
    }
    ck(ok, "box: every slot answers over its whole 84 x 104 rect");
    ck(glass, "box: every slot rect is inside r 229");
    ck(clear, "box: the slot rects touch neither each other nor the tabs");
    // the box pages with the same tabs, and its strip names the page
    uiTileGo(T_PARTY);
    onTap(233, 224);   // the hub
    ck(scr("box") && boxPage == 0, "the hub opens the box on page 1");
    ck(!uiRimBarShown(), "the box draws no rim arc");
    tapTab(-1); ck(boxPage == 2, "box: the left tab wraps to 3/3");
    tapTab(1); ck(boxPage == 0, "box: the right tab wraps back to 1/3");
    onSwipeV(1); ck(scr("party"), "BACK leaves the box");

    // the swap: fill the box's first slot, pick a party creature, carry it in
    if (party.slots[0].empty()) { PartyMon s0; s0.dex = 4; s0.level = 12; s0.ivAtk = s0.ivDef = s0.ivSpe = s0.ivHp = 20; party.replaceAt(0, s0); }
    if (party.slots[1].empty()) { PartyMon s1; s1.dex = 7; s1.level = 10; s1.ivAtk = s1.ivDef = s1.ivSpe = s1.ivHp = 20; party.replaceAt(1, s1); }
    PartyMon pm = party.slots[0];
    ck(!pm.empty(), "the party has a creature in slot 1");
    PartyMon boxed = pm; boxed.dex = 25; boxed.level = 9;
    party.box[0] = boxed;
    int sx, sy; partySlotPos(0, &sx, &sy);
    onTap((int16_t)sx, (int16_t)sy);
    ck(partyDetail == 1 && boxSwapFrom == 1, "tapping a party creature opens its sheet and picks it");
    onSwipeV(1);
    ck(partyDetail == 0 && boxSwapFrom == 1, "closing the sheet keeps the pick");
    frame();
    // the hub keeps the pick: the box opens CARRYING it (the banner says SWAP)
    onTap(233, 224);
    ck(scr("box") && boxSwapFrom == 1, "the hub opens the box still carrying the pick");
    uint16_t dexBefore = party.slots[0].dex;
    int bx, by, bw, bh; boxSlotRect(0, &bx, &by, &bw, &bh);
    tapRect(bx, by, bw, bh);
    ck(party.slots[0].dex == 25 && party.box[0].dex == dexBefore, "tapping a box creature trades the two");
    ck(scr("party") && boxSwapFrom == 0, "the trade ends the job: back on the party, nothing picked");
    ck(uiDoneBannerUp(), "the party says DONE");
    wait(1600);
    ck(!uiDoneBannerUp(), "DONE goes after 1.5 s");
    // never an empty party: with one creature, depositing into an empty box slot is refused
    while (party.count() > 1) {
      for (int i = PARTY_SLOTS - 1; i >= 0; i--) if (!party.slots[i].empty() && party.count() > 1) { party.slots[i] = PartyMon(); }
    }
    for (int i = 0; i < 6; i++) party.box[i] = PartyMon();
    int only = -1; for (int i = 0; i < PARTY_SLOTS; i++) if (!party.slots[i].empty()) only = i;
    boxSwapFrom = (uint8_t)(only + 1); boxOpen = true; partyOpen = true; boxPage = 0;
    tapRect(bx, by, bw, bh);
    ck(party.count() == 1 && party.box[0].empty(), "the last creature cannot be put away into an empty box slot");
    onSwipeV(1);
    ck(scr("party") && boxSwapFrom == 0, "BACK leaves the box and puts the pick down");
    boxSwapFrom = 1;
    uiTileGo(T_ME);
    ck(boxSwapFrom == 0, "leaving the party tile drops the pick");
  }

  printf("== 4: gyms (4c) -- two equal cells that grow in place\n");
  {
    int ax, ay, aw, ah, bx, by, bw, bh;
    choiceCellRect(0, &ax, &ay, &aw, &ah); choiceCellRect(1, &bx, &by, &bw, &bh);
    snprintf(m, sizeof m, "GYM and LINK are equal 180 x 75 cells at y 186..261 (%dx%d @%d, %dx%d @%d)", aw, ah, ay, bw, bh, by);
    ck(aw == 180 && ah == 75 && bw == 180 && bh == 75 && ay == 186 && by == 186, m);
    ck(bx - (ax + aw) == 10 && ax + aw / 2 + bx + bw / 2 == 466, "the cells are 10 px apart, centred on the panel");
    ck(onGlass(ax, ay) && onGlass(ax, ay + ah) && onGlass(bx + bw, by) && onGlass(bx + bw, by + bh), "both cells are inside r 229");
    ck(choiceCellAt(233, 220) < 0, "the gap between them answers neither");
    for (int y = 0; y < 466; y += 2) for (int x = 0; x < 466; x += 2) {
      int c = choiceCellAt((int16_t)x, (int16_t)y);
      if (c >= 0 && !onGlass(x, y)) { ck(false, "a cell's hit rect reaches off the glass"); y = 466; break; }
    }

    // 3 taps to a gym fight: GYM, a leader, GO
    uiTileGo(T_GYM); frame();
    {
      int a0, b0, w0, h0, a1, b1, w1, h1; choiceCellRect(0, &a0, &b0, &w0, &h0); choiceCellRect(1, &a1, &b1, &w1, &h1);
      uint16_t f0 = px(a0 + 12, b0 + h0 / 2), f1 = px(a1 + 12, b1 + h1 / 2);
      char cm[160]; snprintf(cm, sizeof cm, "the gym tile opens on its choice: two filled cells (%04X, %04X), not the page", f0, f1);
      ck(scr("gympick") && f0 != 0xF77C && f1 != 0xF77C && f0 != f1, cm);
    }
    ck(!uiRimBarShown(), "the choice has no rim arc (no region list to scroll)");
    int taps = 0;
    tapRect(ax, ay, aw, ah); taps++;
    ck(scr("gym") && uiGrowBusy(), "GYM: the ladder, growing out of its cell");
    const char *by0 = gTapBy;
    int rx, ry, rw, rh; gymRowRect(0, &rx, &ry, &rw, &rh);
    tapRect(rx, ry, rw, rh);
    ck(scr("gym") && !strcmp(gTapBy, "grow"), "a tap while it grows is ignored");
    (void)by0;
    onSwipeV(1);
    ck(scr("gym"), "a swipe while it grows is ignored");
    wait(320); render();
    ck(!uiGrowBusy(), "the grow ends by 300 ms");
    // the ladder's region tabs
    uint8_t g0 = gymRegion;
    tapTab(1); ck(gymRegion == (uint8_t)(g0 + 1) % 7 && scr("gym"), "the ladder's right tab steps the gym region");
    tapTab(-1); tapTab(-1); ck(gymRegion == (uint8_t)(g0 + 6) % 7, "the left tab wraps");
    tapTab(1);
    frame();
    tapRect(rx, ry, rw, rh); taps++;
    ck(scr("pick"), "a leader row opens the team picker");
    int gx, gy, gw, gh; uiPickGoRect(&gx, &gy, &gw, &gh);
    tapRect(gx, gy, gw, gh); taps++;
    snprintf(m, sizeof m, "a gym fight is %d taps from the gym tile", taps);
    ck(battleOpen && taps == 3, m);
    battleOpen = false; render();

    // BACK from the ladder shrinks into GYM
    uiTileGo(T_GYM);
    tapRect(ax, ay, aw, ah); wait(320); render();
    onSwipeV(1);
    ck(scr("gympick") && uiGrowBusy(), "BACK from the ladder: the choice, the page shrinking into its cell");
    wait(320); render();

    // LINK: 4 taps to a link fight -- LINK, HOST, GO, and READY's FIGHT
    int ltaps = 0;
    tapRect(bx, by, bw, bh); ltaps++;
    ck(scr("lan") && uiGrowBusy(), "LINK: the link page, growing out of its cell");
    wait(320); frame();
    ck(printed("LINK"), "the link page is titled LINK");
    ck(!printed(T(S_LAN_PICK)), "no 'host or join' line");
    tapRect(ax, ay, aw, ah); ltaps++;   // HOST is the left cell
    ck(scr("pick"), "HOST (the left cell) opens the team picker");
    tapRect(gx, gy, gw, gh); ltaps++;
    ck(scr("lan"), "GO goes to the link page to wait for the other device");
    snprintf(m, sizeof m, "%d taps reach the wait; READY's FIGHT makes 4", ltaps);
    ck(ltaps + 1 == 4, m);
    // BACK from the link page shrinks into LINK, on the choice
    onSwipeV(1);
    ck(scr("gympick") && uiGrowBusy(), "BACK from the link page: the choice, shrinking into LINK");
    wait(320); render();
  }

  printf("== 5: results (R5) -- one template\n");
  {
    // gym win
    uiTileGo(T_GYM); onTap(233 - 5 - 90, 223); wait(320);
    startTrainerBattle(0, false);
    gymOpen = false; gymPick = false;   // as the team picker's GO leaves it: the fight owns the screen
    btlResKind = 0; btlWinUntil = 60000; btlTrainer = 0;
    frame();
    ck(scr("win") && printed(T(S_BTL_WIN)), "gym win: the template's title");
    ck(uiNavBackShown(), "the result shows BACK");
    snprintf(m, sizeof m, "gym win: BACK goes to the gyms ('%s')", uiNavParentName());
    ck(strlen(uiNavParentName()) > 0 && strcmp(uiNavParentName(), "HOME") != 0, m);
    int ox, oy, ow, oh; resOkRect(&ox, &oy, &ow, &oh);
    ck(ow >= 200 && oh >= 56 && onGlass(ox, oy + oh) && onGlass(ox + ow, oy + oh), "OK is big and on the glass");
    battleTap((int16_t)(ox + ow / 2), (int16_t)(oy + oh / 2));
    ck(!battleOpen && scr("gym"), "OK goes back to the ladder");

    // wild win: the result comes up when the last line is read
    uiTileGo(T_WILD);
    bool st = startWildBattle(currentExploreRegion(), false); exploreOpen = false;   // as EASY leaves it
    ck(st, "a wild fight starts");
    btlOver = true; btlWon = true; btlResKind = 1;
    sayOne();
    wait(400);
    battleTap(233, 300);
    ck(btlWinUntil != 0 && scr("win"), "wild win: the result, after the fight's last line");
    frame();
    ck(printed(T(S_BTL_WIN)), "wild win: YOU WIN!");
    onSwipeV(1);
    ck(!battleOpen && scr("explore"), "a swipe down leaves to WILD");

    // catch
    st = startWildBattle(currentExploreRegion(), false); exploreOpen = false;   // as EASY leaves it
    btlOver = true; btlWon = true; btlResKind = 2;
    sayOne();
    wait(400);
    battleTap(233, 300);
    frame();
    ck(scr("win") && printed(T(S_CAUGHT_TITLE)), "catch: the result says CAUGHT!");
    { int ox, oy, ow, oh; resOkRect(&ox, &oy, &ow, &oh);
      ck(px(ox + 14, oy + oh / 2) != 0xF77C && px(ox + 14, oy + oh / 2) == px(ox + ow - 14, oy + oh / 2), "catch: the OK button is drawn, filled"); }
    battleTap(10, 233);
    ck(!battleOpen && scr("explore"), "any tap leaves a catch to WILD");
  }

  printf("== 6: the badges' hard ring\n");
  {
    double a = lum565(uiBadgeHaloDeep()), b = lum565(0xF77C);
    double c = (std::max(a, b) + 0.05) / (std::min(a, b) + 0.05);
    snprintf(m, sizeof m, "the deep gold is %.2f:1 on the cream page (>= 3:1 for a graphic)", c);
    ck(c >= 3.0, m);
  }

  printf("== 7: proxy-review fixes F1-F3 and the gate's minors\n");
  {
    // F1: the ladder opens on the next leader to beat. 5 Kanto badges: page 2,
    // whose first row is SABRINA (leader 6); the EASY/HARD flip and a 5th-badge
    // win land on the right page too.
    uint8_t keep = pet.badges, keepH = pet.badgesHard;
    pet.badges = 0; pet.badgesHard = 0;
    for (int i = 0; i < 5; i++) pet.winBadge(0, (uint8_t)i, false);
    uiTileGo(T_GYM); wait(400);
    gymRegion = 0; gymHard = false;
    int a0, b0, w0, h0; choiceCellRect(0, &a0, &b0, &w0, &h0);
    tapRect(a0, b0, w0, h0); wait(320); frame();
    snprintf(m, sizeof m, "5 Kanto badges: GYM opens on page %u with SABRINA on it", gymPage + 1);
    ck(scr("gym") && gymPage == 1 /* 5 / GYM_ROWS */ && printed("SABRINA"), m);
    { int x, y, w, h; uiNavTabRect(1, &x, &y, &w, &h); tapRect(x, y, w, h); }
    ck(gymRegion == 1 && gymPage == 0, "the next region (no badges) opens on its first page");
    { int x, y, w, h; uiNavTabRect(-1, &x, &y, &w, &h); tapRect(x, y, w, h); }
    ck(gymRegion == 0 && gymPage == 1, "and back to Kanto, on SABRINA's page again");
    gymPage = 0;   // the flip, through the pill's own tap
    { int px0, py0, px1, py1; uiDifHitRect(&px0, &py0, &px1, &py1); onTap((int16_t)((px0 + px1) / 2), (int16_t)((py0 + py1) / 2)); }
    ck(gymHard && gymPage == 0, "HARD (no hard badges) opens on its first page");
    { int px0, py0, px1, py1; uiDifHitRect(&px0, &py0, &px1, &py1); onTap((int16_t)((px0 + px1) / 2), (int16_t)((py0 + py1) / 2)); }
    ck(!gymHard && gymPage == 1, "back to EASY: SABRINA's page");
    // a 5th-badge win returns there
    pet.badges = 0;
    for (int i = 0; i < 4; i++) pet.winBadge(0, (uint8_t)i, false);
    gymPage = 0;
    startTrainerBattle(4, false);
    gymOpen = false;
    pet.winBadge(0, 4, false);
    btlResKind = 0; btlWinUntil = 60000;
    { int ox, oy, ow, oh; resOkRect(&ox, &oy, &ow, &oh); battleTap((int16_t)(ox + ow / 2), (int16_t)(oy + oh / 2)); }
    ck(scr("gym") && gymPage == 1, "OK after the 5th badge returns to the ladder at SABRINA's page");
    pet.badges = keep; pet.badgesHard = keepH;

    // F2: the link team picker is titled LINK
    lanOpen = false; gymOpen = false;
    pickTrainer = 0xFF;   /* PICK_LAN */ lanWantHost = true; pickOpen = true; frame();
    std::string want = std::string(T(S_LINK_BTN)) + ": " + T(S_LAN_HOST);
    ck(printed(want.c_str()), "the link team picker says LINK: HOST");
    pickOpen = false;

    // F3: a refused deposit shakes the SWAP banner (the boards run snd=off)
    uiTileGo(T_PARTY); wait(400);
    while (party.count() > 1) for (int i = PARTY_SLOTS - 1; i >= 0; i--) if (!party.slots[i].empty() && party.count() > 1) party.slots[i] = PartyMon();
    for (int i = 0; i < 6; i++) party.box[i] = PartyMon();
    int only = -1; for (int i = 0; i < PARTY_SLOTS; i++) if (!party.slots[i].empty()) only = i;
    boxSwapFrom = (uint8_t)(only + 1); boxOpen = true; partyOpen = true; boxPage = 0;
    ck(uiSwapShakeDx() == 0, "no shake before the refusal");
    int bx, by, bw, bh; boxSlotRect(0, &bx, &by, &bw, &bh);
    tapRect(bx, by, bw, bh);
    wait(10);
    int dx = uiSwapShakeDx();
    snprintf(m, sizeof m, "the refusal shakes the banner (%+d px at 10 ms, |dx| <= 6)", dx);
    ck(dx != 0 && dx >= -6 && dx <= 6 && uiNavAnimating(), m);
    int sx, sy, sw, sh; uiSwapBannerRect(&sx, &sy, &sw, &sh); frame();
    ck(px(sx + dx + 2, sy + sh / 2) != 0xF77C && px(dx > 0 ? sx + 2 : sx + sw - 3, sy + sh / 2) == 0xF77C, "and the drawn banner moved by it");
    wait(120);
    ck(uiSwapShakeDx() == 0, "it is still again by 120 ms");
    boxOpen = false; boxSwapFrom = 0; partyOpen = false;

    // gate minor 1: the hard win's halo is the 7b ring's deep gold, not ~1.1:1 yellow
    startTrainerBattle(2, true); gymOpen = false;
    btlResKind = 0; btlWinUntil = 60000; frame();
    ck(px(233 + 61, 190) == uiBadgeHaloDeep() || px(233 - 61, 190) == uiBadgeHaloDeep(), "the hard win's halo is the deep gold of the badge ring");
    btlResultDismiss();
  }

  printf("== 8: R1 on every paged screen (Brian 2026-12-15: \"Yes, in this build\")\n");
  {
    // each: tabs shown, no arc, the right tab goes to 2/N, the left wraps from
    // 1 to N/N, both labels printed, and a rim drag moves nothing
    auto check = [&](const char *nm, uint8_t *page) {
      frame();
      uint8_t n = uiPagerPages();
      char a[16]; snprintf(a, sizeof a, "%u/%u", *page + 1u, (unsigned)n);
      snprintf(m, sizeof m, "%s: side tabs (%u pages), no rim arc, no tab text (%d), the bar ends in %s", nm, (unsigned)n, tabText(), a);
      ck(uiPageTabsShown() && n >= 2 && !uiRimBarShown() && tabText() == 0 && !strcmp(uiTabPageText(), a) && barPage(), m);
      *page = 0;
      tapTab(1);
      snprintf(m, sizeof m, "%s: the right tab goes to page 2 (page %u)", nm, *page + 1);
      ck(*page == 1, m);
      *page = 0;
      tapTab(-1);
      snprintf(m, sizeof m, "%s: the left tab wraps from page 1 to %u/%u", nm, *page + 1, (unsigned)n);
      ck(*page == n - 1, m);
      *page = 0;
      onRim(1); onRim(1);
      snprintf(m, sizeof m, "%s: a rim drag pages nothing (page %u)", nm, *page + 1);
      ck(*page == 0, m);
    };
    uiTileGo(T_ME); wait(400);
    playerOpen = true; check("ME", &playerPage);
    uiTileGo(T_PARTY); wait(400);
    partyOpen = true; boxOpen = true; boxSwapFrom = 0; check("box", &boxPage); boxOpen = false;
    const int T_DEX = tileOf("dexpick"), T_MART = tileOf("mart");
    uiTileGo(T_DEX); wait(400);
    galleryOpen = true; galleryPick = true; check("Pokedex chooser", &rpickPage);
    galleryPick = false; galleryRegion = 0; galleryDetail = 0; check("Pokedex grid", &galleryPage);
    galleryOpen = false;
    uiTileGo(T_MART); wait(400);
    check("Mart", &martPage);
    // the grid's cells never answer inside a tab
    uiTileGo(T_DEX); wait(400);
    galleryOpen = true; galleryPick = false; galleryPage = 0; galleryDetail = 0; frame();
    int stray = 0;
    for (int d = -1; d <= 1; d += 2) { int x, y, w, h; uiNavTabRect(d, &x, &y, &w, &h);
      for (int yy = y; yy < y + h; yy += 3) for (int xx = x; xx < x + w; xx += 3) {
        galleryDetail = 0; galleryPage = 0; onTap((int16_t)xx, (int16_t)yy); if (galleryDetail) stray++; } }
    ck(stray == 0, "Pokedex grid: no point of a tab opens a creature");
    galleryDetail = 0; galleryOpen = false;
  }

  printf("== 9: R1 on the team picker, the LINK picker and the battle bag (Brian: \"Redesign now\")\n");
  {
    void uiPickCellRect(int i, int *x, int *y, int *w, int *h);
    void btlBagCellRect(int i, int *x, int *y, int *w, int *h); int btlBagCellAt(int16_t x, int16_t y);
    void btlPlateRect(uint8_t who, int *x, int *y, int *w, int *h);
    uint8_t btlBagPages(); uint8_t btlBagUsable(); int btlBagCellItem(int cell); bool btlBagSheetUp();
    extern uint8_t pickPage, btlMenu, btlBagPage; extern uint16_t squadMask; extern bool pickHard;
    extern Combatant btlYou; extern uint16_t btlHpShown[2];
    // the same checks as section 8: tabs, no arc, n/N labels, wrap both ways,
    // the rim moves nothing -- and no "n/m >" pager text anywhere
    auto pages = [&](const char *nm, uint8_t *page) {
      frame();
      uint8_t n = uiPagerPages();
      char a[16]; snprintf(a, sizeof a, "%u/%u", *page + 1u, (unsigned)n);
      int pager = 0; for (auto &t : V) if (t.s.find(" >") != std::string::npos) pager++;
      snprintf(m, sizeof m, "%s: side tabs (%u pages), no rim arc, no tab text (%d), the bar ends in %s, no pager text (%d)", nm, (unsigned)n, tabText(), a, pager);
      ck(uiPageTabsShown() && n >= 2 && !uiRimBarShown() && tabText() == 0 && !strcmp(uiTabPageText(), a) && barPage() && pager == 0, m);
      *page = 0; tapTab(1);
      snprintf(m, sizeof m, "%s: the right tab goes to page 2 (page %u)", nm, *page + 1);
      ck(*page == 1, m);
      *page = (uint8_t)(n - 1); tapTab(1);
      snprintf(m, sizeof m, "%s: the right tab wraps from %u/%u to 1/%u (page %u)", nm, (unsigned)n, (unsigned)n, (unsigned)n, *page + 1);
      ck(*page == 0, m);
      *page = 0; tapTab(-1);
      snprintf(m, sizeof m, "%s: the left tab wraps from page 1 to %u/%u", nm, *page + 1, (unsigned)n);
      ck(*page == n - 1, m);
      *page = 0; onRim(1); onRim(1);
      snprintf(m, sizeof m, "%s: a rim drag pages nothing (page %u)", nm, *page + 1);
      ck(*page == 0, m);
    };
    // a live pet and a full party: 7 candidates, 2 pages of 6
    for (int i = 0; i < PARTY_SLOTS; i++) { PartyMon pm; pm.dex = (int16_t)(9 + i * 20); pm.level = 40;
      pm.ivAtk = pm.ivDef = pm.ivSpe = pm.ivHp = 20; party.replaceAt(i, pm); }
    for (int lan = 0; lan < 2; lan++) {
      const char *nm = lan ? "LINK picker" : "team picker";
      uiTileGo(T_GYM); wait(400);
      gymOpen = false; pickTrainer = lan ? 0xFF /* PICK_LAN */ : 7; pickHard = false; pickPage = 0;
      lanWantHost = true; squadMask = 0x7F; pickOpen = true;
      pages(nm, &pickPage);
      // the tabs' hit rects clear every cell, and the cells stay between them
      int over = 0, out = 0;
      for (int i = 0; i < 6; i++) { int x, y, w, h; uiPickCellRect(i, &x, &y, &w, &h);
        if (x < 100 || x + w > 366) out++;
        for (int d = -1; d <= 1; d += 2) { int tx, ty, tw, th; uiNavTabRect(d, &tx, &ty, &tw, &th);
          if (overlaps(x, y, w, h, tx, ty, tw, th)) over++; } }
      snprintf(m, sizeof m, "%s: no tab rect overlaps a cell (%d), every cell inside x 100..366 (%d out)", nm, over, out);
      ck(over == 0 && out == 0, m);
      // a tap anywhere on a tab pages; it never ticks or unticks a creature
      int stray = 0;
      for (int d = -1; d <= 1; d += 2) { int tx, ty, tw, th; uiNavTabRect(d, &tx, &ty, &tw, &th);
        for (int yy = ty; yy < ty + th; yy += 4) for (int xx = tx; xx < tx + tw; xx += 4) {
          squadMask = 0x7F; pickPage = 0; onTap((int16_t)xx, (int16_t)yy); if (squadMask != 0x7F) stray++; } }
      snprintf(m, sizeof m, "%s: no point of a tab toggles a creature (%d did)", nm, stray);
      ck(stray == 0, m);
      // and every cell still toggles at its middle (the redesign kept them live)
      int live = 0; pickPage = 0; frame();
      for (int i = 0; i < 6; i++) { int x, y, w, h; uiPickCellRect(i, &x, &y, &w, &h);
        uint16_t was = squadMask; tapRect(x, y, w, h); if (squadMask != was) live++; tapRect(x, y, w, h); }
      snprintf(m, sizeof m, "%s: all six cells on page 1 toggle at their middle (%d)", nm, live);
      ck(live == 6, m);
      pickOpen = false; squadMask = 0xFFFF;
    }

    // the battle bag: every battle item (8), 2 pages of 4
    for (int k = 1; k < ITEM_COUNT; k++) if (itemUsableInBattle((ItemKey)k) && !bag.count((ItemKey)k)) bag.add((ItemKey)k, 1);
    // v13p: a wild fight, where the balls are on the sheet too (a gym fight leaves them off)
    uiTileGo(T_WILD); wait(400);
    { uint8_t currentExploreRegion(); startWildBattle(currentExploreRegion(), false); }
    btlMsgCount = 0; btlMenu = 3; btlBagPage = 0;
    ck(btlBagSheetUp() && scr("battle"), "the battle bag is up");
    pages("battle bag", &btlBagPage);
    snprintf(m, sizeof m, "the battle bag holds 4 a page (%u usable items, %u pages)", (unsigned)btlBagUsable(), (unsigned)btlBagPages());
    ck(btlBagPages() == (btlBagUsable() + 3) / 4, m);
    // no tab rect over a cell, your plate or the HP numbers it prints
    btlBagPage = 0; frame();
    int px0, py0, pw0, ph0; btlPlateRect(0, &px0, &py0, &pw0, &ph0);
    char hp[16]; snprintf(hp, sizeof hp, "%u/%u", btlHpShown[0], btlYou.maxHp);
    const Txt *hpt = nullptr; for (auto &t : V) if (t.s == hp) hpt = &t;
    int over = 0, hpOver = 0, plateOver = 0;
    for (int d = -1; d <= 1; d += 2) {
      int tx, ty, tw, th; uiNavTabRect(d, &tx, &ty, &tw, &th);
      for (int i = 0; i < 4; i++) { int x, y, w, h; btlBagCellRect(i, &x, &y, &w, &h); if (overlaps(x, y, w, h, tx, ty, tw, th)) over++; }
      if (overlaps(px0, py0, pw0, ph0, tx, ty, tw, th)) plateOver++;
      if (hpt && overlaps(hpt->x, hpt->y, (int)hpt->s.size() * 6 * hpt->size, 8 * hpt->size, tx, ty, tw, th)) hpOver++;
    }
    snprintf(m, sizeof m, "battle bag: HP numbers %s %s printed; tab rects over cells %d, over your plate %d, over the HP numbers %d", hp, hpt ? "are" : "NOT", over, plateOver, hpOver);
    ck(hpt && over == 0 && plateOver == 0 && hpOver == 0, m);
    // a tap on a tab never uses an item, and the cells' hit areas stop short of the tabs
    int used = 0, hits = 0; uint8_t cnt0 = bag.count(IT_POTION);
    for (int d = -1; d <= 1; d += 2) { int tx, ty, tw, th; uiNavTabRect(d, &tx, &ty, &tw, &th);
      for (int yy = ty; yy < ty + th; yy += 4) for (int xx = tx; xx < tx + tw; xx += 4) {
        if (btlBagCellAt((int16_t)xx, (int16_t)yy) >= 0) hits++;
        btlMenu = 3; btlMsgCount = 0; btlBagPage = 0; battleTap((int16_t)xx, (int16_t)yy);
        if (btlMenu != 3 || btlMsgCount || bag.count(IT_POTION) != cnt0) used++; } }
    btlMsgCount = 0; btlMenu = 3; btlBagPage = 0;
    snprintf(m, sizeof m, "battle bag: no point of a tab is a cell (%d) or leaves the bag / uses an item (%d)", hits, used);
    ck(hits == 0 && used == 0, m);
    // each cell answers at its middle with its own item: POTION is used from its cell
    int pc = -1; uint8_t pp = 0;
    for (uint8_t p = 0; p < btlBagPages() && pc < 0; p++) { btlBagPage = p;
      for (int c = 0; c < 4; c++) if (btlBagCellItem(c) == IT_POTION) { pc = c; pp = p; } }
    btlBagPage = pp; btlYou.hp = 1; btlHpShown[0] = 1;
    if (pc >= 0) { int x, y, w, h; btlBagCellRect(pc, &x, &y, &w, &h); tapRect(x, y, w, h); }
    snprintf(m, sizeof m, "battle bag: the POTION cell (page %u, cell %d) uses a POTION (%u -> %u)", pp + 1, pc, cnt0, bag.count(IT_POTION));
    ck(pc >= 0 && bag.count(IT_POTION) == cnt0 - 1, m);
    // narration is up now: the sheet and its tabs step aside, the plate goes home
    ck(!btlBagSheetUp() && !uiPageTabsShown(), "after the item, the narration hides the bag's sheet and tabs");
    { int x, y, w, h; btlPlateRect(0, &x, &y, &w, &h); ck(x == 230 && y == 178, "and your plate is back on the field (x 230, y 178)"); }
    // and a line said while the bag menu is still set (btlMenu 3) hides it too:
    // narration owns the lower panel, never the sheet
    btlMsgCount = 0; btlMenu = 3; ck(btlBagSheetUp(), "the bag menu with nothing said: the sheet is up");
    sayOne(); frame();
    { int x, y, w, h; btlPlateRect(0, &x, &y, &w, &h);
      ck(!btlBagSheetUp() && !uiPageTabsShown() && x == 230 && y == 178, "with a line said over btlMenu 3: no sheet, no tabs, the plate on the field"); }
    battleOpen = false; btlMenu = 0; btlMsgCount = 0;
  }

  printf(fails ? "v13k_test: %d FAILED\n" : "v13k_test: all passed\n", fails);
  return fails ? 1 : 0;
}
