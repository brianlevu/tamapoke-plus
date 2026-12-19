// v13f: the nav cleanups the v13e visual gate asked for -- medals (the count in
// the strip, no top title), the evolve-ready home (v13g: the pill above the
// creature's head, the care row whole, the strip kept), the box (no rim arc: its tabs are the pager), the stale capture names,
// the gym chooser's count and the egg's name in the strip. Every check asks the
// firmware's own geometry and text log; none restates a layout.
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "party.h"
#include "i18n.h"
#include "badges.h"
#include "species.h"
#include "trainers.h"
#include "inventory.h"
#include "items.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>
uint32_t g_seed = 7; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0; volatile bool g_touchDown = false;
void FakeESP::restart() { exit(0); }
int FakeSerial::available() { return 0; }
String FakeSerial::readStringUntil(char) { return String(""); }
void setup(); void render(); void loop();
const char *uiTabBarName(const char *word);   // v13p
void emuFreezeClock(bool on); void emuClockStep(uint32_t ms);
void onTap(int16_t x, int16_t y); void onSwipe(int dir);
void uiTileGo(int i); uint8_t uiRimPages(); void onRim(int dir);
void uiNavTabRect(int dir, int *x, int *y, int *w, int *h); int uiTapFinger(); int uiTapMin(); extern const char *gTapBy; bool inPetZone(int16_t x, int16_t y); void partySlotPos(int i, int *cx, int *cy);
extern uint8_t boxPage;
int infoRowY(int i);
extern Pet pet; extern Party party; extern Arduino_Canvas *gfx; extern bool gLifeHopDrawn;
extern bool cardOpen, trainOpen, partyOpen, boxOpen;
extern uint8_t boxSwapFrom;
extern bool gymOpen, gymPick; extern uint8_t gymRegion, gymPage;   // v13k
extern uint8_t cardPage;

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }
static const char *LOG = "v13f_test.tlog";
struct Txt { int size, x, y; std::string s; unsigned col = 0; };
static std::vector<Txt> V, VA;   // VA: every glyph run, narrow faces too
static void frame() {
  remove(LOG); render(); V.clear(); VA.clear();
  if (FILE *f = fopen(LOG, "r")) {
    char line[512];
    while (fgets(line, sizeof line, f)) {
      Txt t; unsigned col; char buf[400] = {0}; int sx;
      int k = sscanf(line, "%d\t%d\t%d\t%u\tw%d\t%399[^\n]", &t.size, &t.x, &t.y, &col, &sx, buf);
      if (k == 6) { t.s = buf; t.col = col; VA.push_back(t); continue; }
      if (k == 5) continue;   // a narrow-face space: the tab ate the whole text
      if (sscanf(line, "%d\t%d\t%d\t%u\t%399[^\n]", &t.size, &t.x, &t.y, &col, buf) == 5) { t.s = buf; t.col = col; V.push_back(t); VA.push_back(t); }
    }
    fclose(f);
  }
}
// The text printed inside a box, left to right with its spaces dropped: whole
// strings as they are, and a word printed a glyph at a time (printFit's
// narrow steps strike each glyph twice, 1 px apart) with the second strike
// dropped.
static std::string textIn(int x0, int y0, int x1, int y1) {
  std::vector<std::pair<int, std::string>> v;
  for (auto &t : VA) if (t.x >= x0 && t.x <= x1 && t.y >= y0 && t.y <= y1) v.push_back({ t.x, t.s });
  std::sort(v.begin(), v.end());
  std::string w; int last = -100; std::string lastS;
  for (auto &p : v) { if (!(p.first - last == 1 && p.second == lastS)) w += p.second; last = p.first; lastS = p.second; }
  std::string o; for (char c : w) if (c != ' ') o += c;
  return o;
}
static const Txt *textAtRow(int y) { for (auto &t : V) if (t.y == y - 7 && t.size == 2) return &t; return nullptr; }
static uint16_t px(int x, int y) { return gfx->buffer()[y * 466 + x]; }
static double lum565(uint16_t c) {
  double v[3] = { ((c >> 11) & 31) / 31.0, ((c >> 5) & 63) / 63.0, (c & 31) / 31.0 };
  for (double &x : v) x = x <= 0.03928 ? x / 12.92 : pow((x + 0.055) / 1.055, 2.4);
  return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2];
}
static double contrast(uint16_t a, uint16_t b) {
  double la = lum565(a), lb = lum565(b); if (la < lb) { double t = la; la = lb; lb = t; }
  return (la + 0.05) / (lb + 0.05);
}
static uint16_t rgb(int r, int g, int b) { return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)); }
static int countIn(int x0, int y0, int x1, int y1, uint16_t c) {
  int n = 0;
  for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) if (px(x, y) == c) n++;
  return n;
}

void startTrainerBattle(uint8_t idx, bool hard); extern uint8_t btlMenu; extern bool battleOpen; bool btlBackHit(int16_t x, int16_t y);
void battleTap(int16_t x, int16_t y); int btlCellIndexAt(int16_t x, int16_t y); int btlSwitchIndexAt(int16_t x, int16_t y); void uiNavStripRect(int *x, int *y, int *w, int *h);
extern bool gymHard; extern uint8_t choiceKind; extern uint8_t playerPage; extern bool playerOpen; uint8_t uiPlayerMedalsPage();
void uiMedalCellRect(int i, int *x, int *y, int *w, int *h);
uint8_t uiCurrentScreen();
void uiTileGo(int i); void onRim(int dir); uint8_t uiRimPages(); bool uiRimBarShown();
extern bool partyOpen, boxOpen; extern uint8_t boxPage; extern uint8_t boxSwapFrom;
void uiEvolveButtonRect(int *x, int *y, int *w, int *h);
void uiButtonAt(int i, int *cx, int *cy, int *half);
int uiCareButtonAt(int x, int y);
int uiNavStripTop();
int uiEggRegionBottom();
bool uiEvolvePillUp(); bool uiEvolveHit(int x, int y); int uiEvolveHitBottom();
void uiEvolvePillRect(int *x, int *y, int *w, int *h);
struct PetBox { int16_t x, y, w, h; }; extern PetBox gPetBox; extern bool menuOpen; bool celebrating();
enum : uint8_t { SCR_PLAYER = 9 };   // TamaPoke.ino's enum: the ring screens are asked by position
static const Txt *findStr(const char *s, int y) { for (auto &t : V) if (t.s == s && (y < 0 || t.y == y)) return &t; return nullptr; }
static int textAbove(int y) { int n = 0; for (auto &t : V) if (t.y < y) n++; return n; }

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setenv("TP_TEXTLOG", LOG, 1);
  setup();
  for (int i = 0; i < 4; i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);
  emuFreezeClock(true);
  pet.dbgHatchAs(6, false);
  while (pet.hasLearnOffer()) pet.declineLearn();
  if (pet.sleeping) pet.toggleLight();
  pet.fullness = pet.joy = pet.energy = pet.hygiene = 60;
  char m[240];

  printf("== 1: medals -- no top title, the count lives in the strip\n");
  {
    uiTileGo(0); playerOpen = true; playerPage = uiPlayerMedalsPage();
    pet.medals = 0x07;
    emuClockStep(100); frame();
    ck(uiCurrentScreen() == SCR_PLAYER, "the medals page is a ME ring screen");
    // v13p (design review 1): the strip says ME and the page ("ME 8/8"), where
    // "MEDALS n/8" was: a count where the page number goes read as the page
    std::string meBar = uiTabBarName("ME");
    snprintf(m, sizeof m, "the strip's name line reads %s (ME and the page; no MEDALS n/8)", meBar.c_str());
    ck(meBar.size() > 3 && findStr(meBar.c_str(), 414) != nullptr && !findStr("MEDALS 3/8", -1), m);
    ck(V.end() == std::find_if(V.begin(), V.end(), [&](const Txt &t) { return t.s == meBar && t.y < 400; }),
       "and nothing else prints it up the glass");
    snprintf(m, sizeof m, "%d strings above the first medal cell (none: no title)", textAbove(74));
    ck(textAbove(74) == 0, m);
    pet.medals = 0xFF; frame();
    ck(findStr(meBar.c_str(), 414) != nullptr && !findStr("MEDALS 8/8", -1), "all eight earned: the strip still says the page, not a count");
    playerPage = 0; frame();
    meBar = uiTabBarName("ME");
    snprintf(m, sizeof m, "the other ME pages keep the word ME in the strip (%s)", meBar.c_str());
    ck(meBar.rfind("ME ", 0) == 0 && findStr(meBar.c_str(), 414) != nullptr && !findStr("MEDALS 8/8", -1), m);
    // the cells ride uiMedalCellRect and the first row is clear of the glass edge
    playerPage = uiPlayerMedalsPage(); frame();
    int x, y, w, h; uiMedalCellRect(0, &x, &y, &w, &h);
    double r = sqrt((double)(x - 233) * (x - 233) + (double)(y - 233) * (y - 233));
    snprintf(m, sizeof m, "the first cell's top-left corner sits at r %.0f (<= 221)", r);
    ck(r <= 221, m);
  }


  printf("\n== 2: the evolve-ready home (v13g) -- the pill above the creature's head, the care row whole\n");
  {
    uiTileGo(2); playerOpen = false;
    if (pet.isEgg() || pet.speciesId != DEX_ELLO) pet.dbgHatchAs(DEX_ELLO, false);
    while (pet.hasLearnOffer()) pet.declineLearn();
    if (pet.sleeping) pet.toggleLight();
    for (int i = 0; i < 4; i++) loop();      // stream the sprite in: the hit area follows it
    // not ready: the care row where it always is, the status line printed
    pet.ageMinutes = (uint32_t)14 * MINUTES_PER_LEVEL;
    pet.fullness = pet.joy = pet.energy = pet.hygiene = 80; pet.careMistakes = 0;
    emuClockStep(100); frame();
    ck(!pet.wantEvolveButton() && !uiEvolvePillUp(), "level 14: no pill");
    int tc[4][3];
    for (int i = 0; i < 4; i++) uiButtonAt(i, &tc[i][0], &tc[i][1], &tc[i][2]);
    ck(tc[0][1] == 352 && tc[0][2] == 36, "and the care row at its usual place (food cy 352, tile 72)");
    std::vector<uint16_t> tray0(gfx->buffer() + 312 * 466, gfx->buffer() + uiNavStripTop() * 466);
    // ready
    pet.ageMinutes = (uint32_t)15 * MINUTES_PER_LEVEL;
    pet.fullness = pet.joy = pet.energy = pet.hygiene = 80; pet.careMistakes = 0;
    ck(pet.wantEvolveButton(), "level 16 with stats 80: the evolution is offered");
    printf("    celebrating now: %d\n", (int)celebrating());
    if (celebrating()) {   // the medal the setup just earned shares the pill's band for its few seconds
      frame();
      int ppx, ppy, ppw, pph; uiEvolvePillRect(&ppx, &ppy, &ppw, &pph);
      ck(!uiEvolvePillUp() && !uiEvolveHit(ppx + ppw / 2, ppy + pph / 2) && !findStr("EVOLVE!", -1),
         "while a celebration shows, the pill steps aside: not drawn, not live");
      while (celebrating()) { emuClockStep(250); loop(); }
    }
    ck(uiEvolvePillUp(), "then the pill is up");
    emuClockStep(100); frame();
    // the care row does not move or shrink: geometry, hit discs and pixels
    int same = 0;
    for (int i = 0; i < 4; i++) { int cx, cy, h; uiButtonAt(i, &cx, &cy, &h); if (cx == tc[i][0] && cy == tc[i][1] && h == tc[i][2]) same++; }
    ck(same == 4, "every care tile keeps its place and its 72 px size while EVOLVE shows");
    std::vector<uint16_t> tray1(gfx->buffer() + 312 * 466, gfx->buffer() + uiNavStripTop() * 466);
    int trayDiff = 0;
    for (size_t k = 0; k < tray0.size(); k++) if (tray0[k] != tray1[k]) trayDiff++;
    snprintf(m, sizeof m, "and the tray (y 312..strip) is pixel-identical to the not-ready home (%d px differ)", trayDiff);
    ck(trayDiff == 0, m);
    int tallest = 999;
    for (int i = 0; i < 4; i++) {
      int cx, cy, h; uiButtonAt(i, &cx, &cy, &h);
      int n = 0;
      for (int y = 0; y < 466; y++) if (uiCareButtonAt(cx, y) == i) n++;
      if (n < tallest) tallest = n;
    }
    snprintf(m, sizeof m, "each care tile answers on a %d px tall column through its centre (>= the %d px finger floor)", tallest, uiTapFinger());
    ck(tallest >= uiTapFinger(), m);
    // the pill: drawn in the band between the title and the creature, on the glass
    int bx, by, bw, bh; uiEvolveButtonRect(&bx, &by, &bw, &bh);
    int px0, py0, pw, ph; uiEvolvePillRect(&px0, &py0, &pw, &ph);
    printf("    hit %d,%d %dx%d  drawn %d,%d %dx%d\n", bx, by, bw, bh, px0, py0, pw, ph);
    int offGlass = 0;
    for (int yy : { by, by + bh - 1 }) for (int xx : { bx, bx + bw - 1 }) {
      double dx = xx - 233, dy = yy - 233; if (sqrt(dx * dx + dy * dy) > 221) offGlass++;
    }
    ck(offGlass == 0, "the pill's hit rect lies on the glass (every corner within r 221)");
    snprintf(m, sizeof m, "the hit rect is %dx%d: at least the 44 px hard floor each way for ELLO", bw, bh);
    ck(bw >= 44 && bh >= 44, m);
    ck(px0 >= bx && py0 >= by && px0 + pw <= bx + bw && py0 + ph <= by + bh, "and the drawn pill lies inside it");
    const Txt *title = nullptr; int size3 = 0;
    for (auto &t : V) if (t.size == 3) { size3++; title = &t; }
    ck(size3 == 1 && title && title->y < py0, "the title is the screen's only size-3 line, above the pill");
    snprintf(m, sizeof m, "the pill starts %d px under the title's plate (>= 4), so a tap on the name still opens the menu", title ? py0 - (title->y - 4 + 7 * 3 + 8) : -1);
    ck(title && py0 - (title->y - 4 + 7 * 3 + 8) >= 4 && by >= title->y - 4 + 7 * 3 + 8, m);
    const Txt *word = findStr("EVOLVE!", -1);
    ck(word && word->size == 2 && word->y >= py0 && word->y + 14 <= py0 + ph, "the pill's word is size 2, inside the pill");
    const uint16_t green = px(px0 + 20, py0 + ph / 2);
    ck(green == UI_BAR_OK, "the pill's fill is the green of the dialog it opens");
    ck(px(px0 + pw / 2, py0) == UI_INK, "with the dialog pill's ink rim");
    int statusRow = 0;
    for (auto &t : V) if (t.size == 2 && t.y >= 84 && t.y < 112 && t.s != "EVOLVE!") statusRow++;
    ck(statusRow == 0, "the status line stands down while the pill takes its band");
    // never over the creature: its drawn box, over many frames, stays under the pill and its hit area
    int minTop = 999, overlapTaps = 0;
    for (int f = 0; f < 120; f++) {
      emuClockStep(97); loop(); frame();
      if (gPetBox.w <= 0) continue;
      if (gPetBox.y < minTop) minTop = gPetBox.y;
      for (int y = gPetBox.y; y < gPetBox.y + gPetBox.h; y += 2)
        for (int x = gPetBox.x; x < gPetBox.x + gPetBox.w; x += 2)
          if (uiEvolveHit(x, y)) overlapTaps++;
    }
    snprintf(m, sizeof m, "over 120 frames the creature's highest row is y %d: below the pill (ends %d) and its hit area (ends %d)", minTop, py0 + ph - 1, by + bh - 1);
    ck(minTop < 999 && minTop > py0 + ph - 1 && minTop > by + bh - 1, m);
    snprintf(m, sizeof m, "no point of the creature's drawn box answers as EVOLVE (%d did)", overlapTaps);
    ck(overlapTaps == 0, m);
    // the hit area ends at the creature's tallest pose for every body shape
    struct { int dex; const char *name; } MONS[] = { { 8, "WARTORTLE (fills to y 112)" }, { 25, "PIKACHU" }, { 6, "CHARIZARD" }, { 95, "ONIX" }, { 130, "GYARADOS" } };
    for (auto &M : MONS) {
      pet.dbgHatchAs(M.dex, false);
      while (pet.hasLearnOffer()) pet.declineLearn();
      for (int i = 0; i < 4; i++) loop();
      int lo = 999;
      // v13l: a hop lifts the creature above its tallest home pose only while
      // the EVOLVE pill is down (no hit area to meet); those frames are not poses
      for (int f = 0; f < 80; f++) {
        emuClockStep(97); loop(); frame();
        if (gLifeHopDrawn && !uiEvolvePillUp()) continue;
        if (gPetBox.w > 0 && gPetBox.y < lo) lo = gPetBox.y;
      }
      int hb = uiEvolveHitBottom();
      const int floorB = by + uiTapMin() - 1;   // the 44 px hard floor's last row
      snprintf(m, sizeof m, "%s: hit area y %d..%d (%d tall, >= %d), the creature's highest drawn row %d", M.name, by, hb, hb - by + 1, uiTapMin(), lo);
      // it ends above the creature, unless that would leave it under 44 px:
      // then it is exactly 44 px and overlaps only the creature's top rows
      ck(lo < 999 && hb >= py0 + ph - 1 && hb - by + 1 >= uiTapMin() &&
         (lo - 1 >= floorB ? hb < lo : hb == floorB), m);
    }
    // v13g: WARTORTLE fills to y 112, so its hit area is held at 44 px and
    // overlaps its head; a tap lower on the body still pets it
    {
      pet.dbgHatchAs(8, false);
      while (pet.hasLearnOffer()) pet.declineLearn();
      if (pet.sleeping) pet.toggleLight();
      pet.ageMinutes = (uint32_t)36 * MINUTES_PER_LEVEL;
      pet.fullness = pet.joy = pet.energy = pet.hygiene = 80; pet.careMistakes = 0;
      for (int i = 0; i < 4; i++) loop();
      while (celebrating()) { emuClockStep(250); loop(); }
      emuClockStep(100); loop(); frame();
      ck(uiEvolvePillUp(), "WARTORTLE at 36: the pill is up");
      int wx, wy, ww, wh; uiEvolveButtonRect(&wx, &wy, &ww, &wh);
      snprintf(m, sizeof m, "WARTORTLE's EVOLVE hit area is %dx%d: at least 44 px tall", ww, wh);
      ck(wh >= uiTapMin() && ww >= uiTapMin(), m);
      int hb = wy + wh - 1;
      int lo = 999, bx0 = 0, bw0 = 0, bh0 = 0;
      for (int f = 0; f < 80; f++) { emuClockStep(97); loop(); frame(); if (gPetBox.w > 0 && gPetBox.y < lo) { lo = gPetBox.y; bx0 = gPetBox.x; bw0 = gPetBox.w; bh0 = gPetBox.h; } }
      snprintf(m, sizeof m, "it overlaps the creature's top rows (%d..%d) while the pill shows", lo, hb);
      ck(lo <= hb, m);
      int cxw = bx0 + bw0 / 2; if (cxw < wx + 4) cxw = wx + 4; if (cxw > wx + ww - 5) cxw = wx + ww - 5;
      choiceKind = 0;
      // wait for a pose whose head is inside the 44 px, so the tap lands on the creature
      for (int f = 0; f < 600 && !(gPetBox.w > 0 && gPetBox.y <= hb - 2); f++) { emuClockStep(97); loop(); frame(); }
      int hx = gPetBox.x + gPetBox.w / 2; if (hx < wx + 4) hx = wx + 4; if (hx > wx + ww - 5) hx = wx + ww - 5;
      snprintf(m, sizeof m, "(a pose reaches y %d: the tap at %d,%d is on the creature and in its pet zone)", gPetBox.y, hx, hb);
      ck(gPetBox.y <= hb - 2 && inPetZone((int16_t)hx, (int16_t)hb), m);
      onTap((int16_t)hx, (int16_t)hb);
      ck(choiceKind == 1 && !pet.showHeart(), "a tap on its head inside the 44 px opens EVOLVE, and does not pet");
      choiceKind = 0; menuOpen = false;
      emuClockStep(400); loop(); frame();
      {   // the first row under the hit area that is on the creature as drawn now
        int ty = hb + 1; if (ty < gPetBox.y) ty = gPetBox.y;
        int tx = gPetBox.x + gPetBox.w / 2;
        onTap((int16_t)tx, (int16_t)ty);
        snprintf(m, sizeof m, "just under it, on its body (%d,%d), the tap pets it (a heart), not EVOLVE", tx, ty);
        ck(choiceKind == 0 && !menuOpen && pet.showHeart() && !uiEvolveHit(tx, ty), m);
      }
      choiceKind = 0;
      emuClockStep(400); loop(); frame();
      onTap((int16_t)(bx0 + bw0 / 2), (int16_t)(lo + bh0 / 2));
      ck(choiceKind == 0 && pet.showHeart(), "and the middle of its body pets it");
      choiceKind = 0;
    }
    pet.dbgHatchAs(DEX_ELLO, false);
    while (pet.hasLearnOffer()) pet.declineLearn();
    for (int i = 0; i < 4; i++) loop();
    pet.ageMinutes = (uint32_t)15 * MINUTES_PER_LEVEL;
    pet.fullness = pet.joy = pet.energy = pet.hygiene = 80; pet.careMistakes = 0;
    while (celebrating()) { emuClockStep(250); loop(); }
    emuClockStep(100); frame();
    ck(uiEvolvePillUp(), "ELLO at 16 again: the pill is up");
    uiEvolveButtonRect(&bx, &by, &bw, &bh);
    // the strip keeps its name and every dot
    ck(findStr("HOME", 414) != nullptr, "the strip still names the screen (HOME at its name row)");
    const uint16_t stripc = px(60, 455);
    int dots = 0;
    for (int i = 0; i < 7; i++) if (px(233 - 66 + i * 22, 440) != stripc) dots++;
    snprintf(m, sizeof m, "%d of 7 page dots are drawn on the strip", dots);
    ck(dots == 7, m);
    // taps: the pill answers; the creature pets; the name opens the menu
    choiceKind = 0;
    onTap((int16_t)(px0 + pw / 2), (int16_t)(py0 + ph / 2));
    ck(choiceKind == 1, "tapping the drawn pill opens the evolve dialog");
    choiceKind = 0;
    onTap((int16_t)(bx + 4), (int16_t)(by + bh - 2));
    ck(choiceKind == 1, "and so does a near miss inside its hit area (its lower-left corner)");
    choiceKind = 0;
    emuClockStep(100); loop(); frame();
    {
      int cx = gPetBox.x + gPetBox.w / 2, cy = gPetBox.y + gPetBox.h / 2;
      uint8_t bond0 = pet.bond; (void)bond0;
      onTap((int16_t)cx, (int16_t)cy);
      ck(choiceKind == 0 && pet.showHeart(), "a tap on the creature pets it (a heart), not EVOLVE");
      choiceKind = 0;
      onTap((int16_t)cx, (int16_t)(gPetBox.y + 1));
      ck(choiceKind == 0, "and so does a tap on the top row of its head");
    }
    choiceKind = 0;
    if (title) {
      onTap((int16_t)233, (int16_t)(title->y + 10));
      ck(choiceKind == 0 && menuOpen, "a tap on the name opens the menu, as it always did");
      menuOpen = false;
    }
    // the care tiles answer at their centres while EVOLVE shows
    int whole = 0;
    for (int i = 0; i < 4; i++) { int cx, cy, half; uiButtonAt(i, &cx, &cy, &half); if (uiCareButtonAt(cx, cy) == i) whole++; }
    ck(whole == 4, "every care tile still answers at its centre");
    choiceKind = 0;
    pet.ageMinutes = (uint32_t)14 * MINUTES_PER_LEVEL; frame();
    ck(!uiEvolvePillUp() && !uiEvolveHit(px0 + pw / 2, py0 + ph / 2), "and level 14 again takes the pill and its hit area away");
  }

  printf("\n== 3: the box has no rim arc (its tabs are the pager); the other paged screens keep theirs\n");
  {
    // ink or track on the rim's lane (r 219..225) at 28..46 degrees below 3 o'clock, where the arc sits
    auto arcPx = [&]() {
      int n = 0;
      for (int a = 28; a <= 46; a++) for (int r = 219; r <= 225; r++) {
        int x = 233 + (int)lround(r * cos(a * M_PI / 180)), y = 233 + (int)lround(r * sin(a * M_PI / 180));
        if (px(x, y) != UI_BG_DAY) n++;
      }
      return n;
    };
    // v13k (R1): ME pages with the box's side tabs now, so it loses its arc
    // like the box did; the gym ladder (paged rows, region on its tabs) keeps one
    uiTileGo(0); playerOpen = true; playerPage = 0; emuClockStep(100); frame();
    int me = arcPx();
    snprintf(m, sizeof m, "ME (8 pages, side tabs) has no arc: %d lane pixels", me);
    ck(me == 0 && !uiRimBarShown(), m);
    playerOpen = false;
    gymOpen = true; gymPick = false; gymRegion = 0; gymPage = 0; emuClockStep(100); frame();
    int control = arcPx();
    snprintf(m, sizeof m, "the gym ladder (paged rows) keeps its arc: %d lane pixels", control);
    ck(control > 20 && uiRimBarShown(), m);
    gymOpen = false;
    uiTileGo(1); partyOpen = true; boxOpen = true; boxSwapFrom = 0; boxPage = 0; emuClockStep(100); frame();
    ck(uiRimPages() == 3, "the box still has 3 pages");
    int box = arcPx();
    snprintf(m, sizeof m, "the box's rim lane holds %d arc pixels (none)", box);
    ck(box == 0 && !uiRimBarShown(), m);
    onRim(1);
    // v13k R1 (Brian 2026-12-15): one paging control; the tabs page, the rim does not
    ck(boxPage == 0, "a rim drag no longer pages the box (the tabs do)");
    boxPage = 2; frame();
    ck(arcPx() == 0, "on the last page too");
    boxPage = 0; boxOpen = false; partyOpen = false; playerOpen = false;
  }


  printf("\n== 4: every capture.sh name is a screen the emulator really draws\n");
  {
    // read both files from the source tree (the test runs in a temp dir; ROOT is where the sketch is)
    std::string root = SPRITE_DIR; root = root.substr(0, root.rfind("/tools/sdcard"));
    auto slurp = [](const std::string &f) { std::string o; if (FILE *fp = fopen(f.c_str(), "r")) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, fp)) > 0) o.append(b, n); fclose(fp); } return o; };
    std::string cap = slurp(root + "/tools/capture.sh"), src = slurp(root + "/tools/emu/main_sdl.cpp");
    ck(!cap.empty() && !src.empty(), "capture.sh and main_sdl.cpp are both read");
    size_t a = cap.find("NAMES=\""); size_t b = a == std::string::npos ? a : cap.find('"', a + 7);
    std::string list = a == std::string::npos ? "" : cap.substr(a + 7, b - a - 7);
    int total = 0; std::string bad;
    size_t i = 0;
    while (i < list.size()) {
      while (i < list.size() && list[i] == ' ') i++;
      size_t j = i; while (j < list.size() && list[j] != ' ') j++;
      if (j > i) {
        std::string n = list.substr(i, j - i); total++;
        bool known = src.find("strcmp(screen, \"" + n + "\")") != std::string::npos ||
                     src.find("{ \"" + n + "\",") != std::string::npos;   // the home_* scene table
        if (!known) bad += " " + n;
      }
      i = j;
    }
    snprintf(m, sizeof m, "%d capture names; unknown to the emulator (they would render the home screen):%s", total, bad.empty() ? " none" : bad.c_str());
    ck(total > 80 && bad.empty(), m);
  }


  printf("\n== 5: the gym chooser counts badges (v13p3: on its GYM button; the strip says GYMS)\n");
  {
    // v13p3 (Brian, "Page only"): the bar's n/N is only ever a page, so the
    // count GYMS n/56 carried moved onto the GYM button (gymChoiceCount, drawn
    // there; v13p3_test 1b reads it off the frame)
    const char *gymChoiceCount();
    gymHard = false;
        uiTileGo(5); emuClockStep(100); frame();
    uint8_t before = pet.badgeCount(false);
    std::string want = std::to_string(before) + "/" + std::to_string(GYM_REGIONS * TRAINER_GYMS);
    snprintf(m, sizeof m, "the strip says GYMS alone; the button counts %s (all regions: %d regions x %d badges)", gymChoiceCount(), GYM_REGIONS, TRAINER_GYMS);
    ck(findStr("GYMS", 414) != nullptr && want == gymChoiceCount(), m);
    pet.winBadge(0, 1, false); pet.winBadge(2, 3, false); pet.winBadge(6, 0, false);
    frame();
    want = std::to_string(before + 3) + "/56";
    ck(want == gymChoiceCount() && findStr("GYMS", 414) != nullptr, "three more badges, in three regions (Kanto, Hoenn, Alola): the count follows");
    // v13k: the region chooser whose rows read "BADGES n/8" is gone (GYM / LINK
    // replaced it, NAVSYS 4c); a ladder's own rows show which leaders are beaten
    ck(findStr("BADGES 1/8", -1) == nullptr, "and the old chooser's per-region rows are gone (v13k: GYM / LINK)");
    gymHard = true; pet.winBadge(1, 4, true); frame();
    want = std::to_string(pet.badgeCount(true)) + "/56";
    ck(want == gymChoiceCount() && pet.badgeCount(true) >= 1, "on the HARD ladder the button counts the hard badges, as the rows do");
    gymHard = false;
    int dexN = pet.registeredCount();
    uiTileGo(6); frame();
    // v13p: the Pokedex chooser has side tabs, so its strip says the page
    // ("DEX 1/3"), not the caught count (that count is on the chooser's rows)
    (void)dexN; want = uiTabBarName("DEX");
    snprintf(m, sizeof m, "DEX beside it reads its own page (%s), not a count", want.c_str());
    ck(want.size() > 4 && findStr(want.c_str(), 414) != nullptr, m);
    uiTileGo(2);
  }


  printf("\n== 6: the egg -- no top title, EGG in the strip\n");
  {
    uiTileGo(2); playerOpen = false; boxOpen = false; partyOpen = false;
    pet.newEgg(); while (!pet.isEgg()) pet.newEgg();
    emuClockStep(100); frame();
    ck(pet.isEgg() && uiCurrentScreen() == 24, "the egg home (SCR_MAIN)");
    int top = uiNavStripTop();
    const Txt *e = findStr("EGG", -1);
    snprintf(m, sizeof m, "\"EGG\" is printed once, at y %d (strip top %d)", e ? e->y : -1, top);
    int count = 0; for (auto &t : V) if (t.s == "EGG") count++;
    ck(count == 1 && e && e->y >= top && e->y + 14 <= 440 - 3, m);
    int ttl = 0; for (auto &t : V) if (t.y >= 28 && t.y < 84) ttl++;
    ck(ttl == 0, "no text in the title band (y 28..84; only the battery sits above it)");
    int xs = 0; for (int i = 0; i < 7; i++) if (px(233 - 66 + i * 22, 440) != px(60, 455)) xs++;
    ck(xs == 7, "the strip's seven dots are all there");
    ck(findStr("Tap the egg...", -1) != nullptr || textAbove(110) >= 1, "the status line is still up top");
    // the region pill still sits clear above the strip
    int rb = uiEggRegionBottom(); ck(rb + 2 == top && e && e->y >= rb, "the strip starts under the region pill and the name under that");
    for (int i = 0; i < 4 && pet.isEgg(); i++) onTap(233, 200);
    pet.dbgHatchAs(DEX_ELLO, false); while (pet.hasLearnOffer()) pet.declineLearn();
    emuClockStep(100); frame();
    ck(!findStr("EGG", -1) && findStr("HOME", 414), "hatched: HOME in the strip again, no EGG anywhere");
  }


  printf("\n== 7: the battle sub-screens use the I2 strip; the white BACK pill is gone\n");
  {
    pet.fullness = pet.joy = pet.energy = pet.hygiene = 80;
    startTrainerBattle(3, false);
    const char *nm[3] = { "moves", "switch", "bag" };
    const int menus[3] = { 1, 2, 3 };
    for (int k = 0; k < 3; k++) {
      btlMenu = menus[k]; emuClockStep(4000); frame();
      snprintf(m, sizeof m, "%s: the strip reads BACK (y 414) over BATTLE (y 436)", nm[k]);
      ck(findStr("BACK", 414) != nullptr && findStr("BATTLE", 436) != nullptr, m);
      ck(px(233, 452) == 0x2946, "and the strip's ink is under it");
      int lowest = 0;
      for (int y = 0; y < 466; y++) for (int x = 0; x < 466; x++) {
        int h = menus[k] == 2 ? btlSwitchIndexAt((int16_t)x, (int16_t)y) : btlCellIndexAt((int16_t)x, (int16_t)y);
        if (h >= 0 && y > lowest) lowest = y;
      }
      snprintf(m, sizeof m, "%s: the cells' hit bands end at y %d, above the strip (y %d)", nm[k], lowest, uiNavStripTop());
      ck(lowest < uiNavStripTop(), m);
    }
    ck(!btlBackHit(233, 405) && btlBackHit(233, 406) && btlBackHit(130, 430) && !btlBackHit(233, 396),
       "the strip, from y 406 down its whole chord, is the hit area; the old pill's y 396 is not");
    btlMenu = 2; battleTap(130, 430);
    ck(btlMenu == 0, "a tap on the strip beside the old pill's column leaves the sub-screen");
    // trap 1: no caller of a white pill is left in the firmware
    std::string root = SPRITE_DIR; root = root.substr(0, root.rfind("/tools/sdcard"));
    std::string src; if (FILE *fp = fopen((root + "/TamaPoke.ino").c_str(), "r")) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, fp)) > 0) src.append(b, n); fclose(fp); }
    ck(!src.empty() && src.find("void uiDrawBackPill") == std::string::npos && src.find("uiDrawBackPillAt(BTL") == std::string::npos, "TamaPoke.ino defines no white-pill drawer and drawBtlBack does not call one");
    btlMenu = 0; battleOpen = false;
  }

  printf("\n%s\n", fails ? "FAILED" : "all passed");
  return fails ? 1 : 0;
}
