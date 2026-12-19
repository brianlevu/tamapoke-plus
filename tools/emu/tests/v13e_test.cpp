// v13e: the owner's sign-offs after nav B -- D6 (one info card with icon rows,
// and the training sheet's icons), D7 (the party and box rings), box paging,
// the wild screen and the wild level bands. Every check asks the firmware's own
// geometry and text log; none restates a layout.
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "party.h"
#include "i18n.h"
#include "badges.h"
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
void emuFreezeClock(bool on); void emuClockStep(uint32_t ms);
void onTap(int16_t x, int16_t y); void onSwipe(int dir);
void uiTileGo(int i); uint8_t uiRimPages(); void onRim(int dir);
void uiNavTabRect(int dir, int *x, int *y, int *w, int *h); int uiTapFinger(); void partySlotPos(int i, int *cx, int *cy);
extern uint8_t boxPage;
int infoRowY(int i);
extern Pet pet; extern Party party; extern Arduino_Canvas *gfx;
extern bool cardOpen, trainOpen, partyOpen, boxOpen;
extern uint8_t boxSwapFrom;
extern uint8_t cardPage;

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }
static const char *LOG = "v13e_test.tlog";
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

#define TILE_GYM 5   // PLAYER . PARTY . PET . WILD . MART . GYM . DEX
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

  printf("== D6: one info card -- the creature, then four icon rows\n");
  {
    uiTileGo(2); cardOpen = true; cardPage = 0;
    ck(uiRimPages() == 3, "the creature card has 3 pages now (info, stats, moves): progress merged into info");
    pet.streak = 3; pet.bond = 50; pet.berryKnown = false;
    pet.ageMinutes = (pet.level() - 1) * 60u + 25;   // 25 min into this level: 35 to go
    emuClockStep(100); frame();
    const Txt *st = textAtRow(infoRowY(0)), *bo = textAtRow(infoRowY(1)), *be = textAtRow(infoRowY(2)), *nx = textAtRow(infoRowY(3));
    char m[240];
    snprintf(m, sizeof m, "the rows read streak \"%s\", bond \"%s\", berry \"%s\", next level \"%s\" (want 3, 50, ???, 35m)",
             st ? st->s.c_str() : "-", bo ? bo->s.c_str() : "-", be ? be->s.c_str() : "-", nx ? nx->s.c_str() : "-");
    ck(st && st->s == "3" && bo && bo->s == "50" && be && be->s == "???" && nx && nx->s == "35m", m);
    // every row leads with an icon disc: white inside, an ink ring, left of its text
    int discs = 0;
    for (int i = 0; i < 4; i++) {
      int y = infoRowY(i), lx = -1;
      for (auto &t : V) if (t.y == y - 7 && t.size == 2 && (lx < 0 || t.x < lx)) lx = t.x;
      // the disc sits in x 100..145 (INFO_ICON_X 122, r 20): its ink ring and
      // the picture's own colours (anything but ink, white, cream) both there
      int ink = 0, pic = 0;
      for (int yy = y - 22; yy <= y + 22; yy++) for (int x = 98; x <= 146; x++) {
        uint16_t c = px(x, yy);
        if (c == 0x2946) ink++; else if (c != 0xFFFF && c != 0xF77C) pic++;
      }
      if (ink > 60 && pic > 15 && lx > 140) discs++;
    }
    snprintf(m, sizeof m, "%d of 4 rows have an icon disc left of their content", discs);
    ck(discs == 4, m);
    // what left with the merge: only the name and the four values are text
    int body = 0;
    for (auto &t : V) if (t.y > 80 && t.y < 400) body++;
    snprintf(m, sizeof m, "%d strings between the name and the strip (4: no age, best streak, slip-ups or evolution line)", body);
    ck(body == 4, m);
    // the streak dots and the bond bar are live: 3 of 7 dots lit, a pink fill
    int lit = 0, dotsY = infoRowY(0);
    uint16_t warn = px(158, dotsY);
    for (int k = 0; k < 7; k++) if (px(158 + k * 19, dotsY) == warn) lit++;
    int pink = countIn(150, infoRowY(1) - 6, 290, infoRowY(1) + 6, rgb(0xd4, 0x52, 0x7e));
    pet.bond = 0; frame();
    int pink0 = countIn(150, infoRowY(1) - 6, 290, infoRowY(1) + 6, rgb(0xd4, 0x52, 0x7e));
    snprintf(m, sizeof m, "streak 3: the first 3 day dots share one colour (%d); bond 50 fills %d px pink, bond 0 fills %d", lit, pink, pink0);
    ck(lit == 3 && pink > 200 && pink0 == 0, m);
    cardOpen = false;
  }

  printf("== D6: the training sheet's rows lead with a fist, a wing and a shield\n");
  {
    uiTileGo(2); trainOpen = true; emuClockStep(100); frame();
    const char *w[3] = { "STRENGTH", "SPEED", "DEFENCE" };
    uint16_t col[3] = { rgb(0xE0, 0x70, 0x40), rgb(0x60, 0xA8, 0xE8), rgb(0x50, 0xB0, 0x58) };
    int ok = 0; char m[200] = "";
    for (int i = 0; i < 3; i++) {
      const Txt *lb = nullptr; for (auto &t : V) if (t.s == w[i]) lb = &t;
      if (!lb) continue;
      int mine = countIn(60, lb->y - 10, lb->x, lb->y + 40, col[i]);
      int other = countIn(60, lb->y - 10, lb->x, lb->y + 40, col[(i + 1) % 3]) + countIn(60, lb->y - 10, lb->x, lb->y + 40, col[(i + 2) % 3]);
      if (mine > 40 && other == 0) ok++;
      else if (!m[0]) snprintf(m, sizeof m, " -- %s: %d px of its colour, %d of the others", w[i], mine, other);
    }
    char mm[260]; snprintf(mm, sizeof mm, "%d of 3 rows show their own picture left of the word%s", ok, m);
    ck(ok == 3, mm);
    trainOpen = false;
  }

  printf("== HARD wild: 2-8 over the best creature the player can field\n");
  {
    extern uint8_t wildLvl; extern bool battleOpen, exploreOpen;
    bool startWildBattle(uint8_t region, bool hard); uint8_t wildTeamTop();
    PartyMon keep = party.slots[0];
    PartyMon m = keep; if (m.empty()) { m.dex = 25; } m.level = 40; party.replaceAt(0, m);
    uint8_t top = wildTeamTop();
    int lo = 255, hi = 0;
    for (int k = 0; k < 40; k++) {
      battleOpen = false;
      if (startWildBattle(0, true)) { if (wildLvl < lo) lo = wildLvl; if (wildLvl > hi) hi = wildLvl; }
    }
    battleOpen = false; exploreOpen = false;
    party.replaceAt(0, keep);
    char m2[200];
    snprintf(m2, sizeof m2, "live L%u + a L40 in the party: team top %u, 40 hard encounters at L%d..%d (want 42..48)", (unsigned)pet.level(), top, lo, hi);
    ck(pet.level() < 40 && top == 40 && lo >= 42 && hi <= 48 && hi > lo, m2);
  }

  printf("== medals: one name everywhere -- the case prints the banner's name\n");
  {
    extern bool playerOpen; extern uint8_t playerPage; uint8_t uiPlayerMedalsPage();
    void uiMedalCellRect(int i, int *x, int *y, int *w, int *h);
    uiTileGo(0); playerOpen = true; playerPage = uiPlayerMedalsPage();
    int ok = 0; char why[200] = "";
    for (int l = 0; l < LANG_COUNT; l++) {
      setLang((Lang)l); emuClockStep(100); frame();
      for (int i = 0; i < MED_COUNT; i++) {
        int x, y, w, h; uiMedalCellRect(i, &x, &y, &w, &h);
        std::string got = textIn(x, y, x + w, y + h), want;
        for (const char *c = medalName(i); *c; c++) if (*c != ' ') want += *c;
        if (got == want) ok++;
        else if (!why[0]) snprintf(why, sizeof why, " -- lang %d medal %d: the case says \"%s\", the banner \"%s\"", l, i, got.c_str(), medalName(i));
      }
    }
    setLang(LANG_EN);
    char m[300]; snprintf(m, sizeof m, "%d of %d medal cells (6 languages) print the medal's one name%s", ok, 6 * MED_COUNT, why);
    ck(ok == 6 * MED_COUNT, m);
    ck(!strcmp(medalName(0), "Lv.10") && !strcmp(medalName(4), "7 DAYS") && !strcmp(medalName(6), "TOP"),   // v13p3: Brian's TOP
       "English: Lv.10, 7 DAYS, TOP");
    playerOpen = false;
  }

  printf("== unbeaten gym badges: a silhouette edge >= 3:1 on the row\n");
  {
    extern bool gymOpen, gymPick, gymHard; extern uint8_t gymRegion, gymPage;
    void uiGymBadgeCenter(int i, int *cx, int *cy);
    uiTileGo(TILE_GYM); gymPick = false; gymHard = false; gymRegion = 0; gymPage = 0;
    // The silhouette comes from the ART (badges.h: 0xFF is transparent), so
    // this asks what the art's outline looks like on the glass: faded grey
    // can land on the cream exactly, so the frame alone cannot say where the
    // art ends. Outer edge: an opaque pixel with a transparent 8-neighbour.
    const int B = BADGE_PX;
    std::vector<std::vector<char>> outer(5);
    for (int i = 1; i < 5; i++) {
      const BadgeArt *a = &BADGES_ART[0][i];   // Kanto, the region on screen
      std::vector<char> edge(B * B, 0);
      for (int r = 0; r < B && a; r++) for (int c = 0; c < B; c++) {
        if (a->idx[r * B + c] == 0xFF) continue;
        for (int d = 0; d < 9; d++) { int rr = r + d / 3 - 1, cc = c + d % 3 - 1;
          if (rr < 0 || cc < 0 || rr >= B || cc >= B || a->idx[rr * B + cc] == 0xFF) edge[r * B + c] = 1; }
      }
      outer[i] = edge;
    }
    pet.badges = 0x01; emuClockStep(100); frame();   // BROCK beaten, the rest not
    double worst = 99; int worstRow = -1, rows = 0;
    for (int i = 1; i < 5; i++) {
      int cx, cy; uiGymBadgeCenter(i, &cx, &cy);
      int ox = cx - B / 2, oy = cy - B / 2; uint16_t bg = px(cx - 19, cy);
      int n = 0; double lo = 99;
      for (int e = 0; e < B * B; e++) if (outer[i][e]) {
        int x = ox + e % B, y = oy + e / B;
        if (x >= cx + 2 && y >= cy - 2) continue;   // under a locked row's padlock plate
        n++; double q = contrast(px(x, y), bg); if (q < lo) lo = q;
      }
      if (n >= 40) rows++;
      if (lo < worst) { worst = lo; worstRow = i; }
    }
    char m[200]; snprintf(m, sizeof m, "%d of 4 unbeaten badges have an edge; the weakest edge pixel is %.2f:1 (row %d)", rows, worst, worstRow);
    ck(rows == 4 && worst >= 3.0, m);
    pet.badges = 0; gymOpen = false;
  }

  printf("== the player card's empty badge rings are >= 3:1 on cream\n");
  {
    extern bool playerOpen; extern uint8_t playerPage;
    uiTileGo(0); playerOpen = true; playerPage = 0; pet.badges = 0;
    emuClockStep(100); frame();
    // the first empty ring, at (140, 188), r 20 (renderPlayer's 2x4 grid)
    int strong = 0;
    for (int a = 0; a < 360; a += 3) {
      double t = a * 3.14159265 / 180; int x = 140 + (int)lround(cos(t) * 20), y = 188 + (int)lround(sin(t) * 20);
      if (contrast(px(x, y), 0xF77C) >= 3.0) strong++;
    }
    char m[160]; snprintf(m, sizeof m, "%d of 120 points round the empty ring are >= 3:1 on the cream page", strong);
    ck(strong >= 110, m);
    playerOpen = false;
  }

  printf("== disabled words, outlines and icons use the house token (>= 4.5:1 on the track)\n");
  {
    extern bool martOpen; extern uint8_t martPage;
    ck(contrast(0x5ACB, 0xDE97) >= 4.5, "UI_DISABLED_TEXT on UI_TRACK is >= 4.5:1");
    uiTileGo(4); martPage = 0; uint32_t w = pet.wallet; pet.wallet = 0;
    emuClockStep(100); frame();
    int dis = 0, old = 0, oldPx = 0;
    for (auto &t : VA) { if (t.y > 180 && t.y < 420 && t.col == 0x5ACB) dis++; if (t.col == 0x8410) old++; }
    for (int i = 0; i < 466 * 466; i++) if (gfx->buffer()[i] == 0x8410) oldPx++;
    pet.wallet = w;
    char m[200]; snprintf(m, sizeof m, "the Mart with $0: %d disabled texts in the token, %d in the old grey, %d old-grey px", dis, old, oldPx);
    ck(dis >= 4 && old == 0 && oldPx == 0, m);
    martOpen = false;
    // the team picker with nothing chosen: FIGHT and its cells are disabled
    extern bool pickOpen, pickHard; extern uint8_t pickTrainer, pickPage; extern uint16_t squadMask;
    martOpen = false; uiTileGo(TILE_GYM);
    pickTrainer = 7; pickHard = false; pickPage = 0; squadMask = 0; pickOpen = true;
    emuClockStep(100); frame();
    int pdis = 0, pold = 0, ppx = 0;
    for (auto &t : VA) { if (t.col == 0x5ACB) pdis++; if (t.col == 0x8410) pold++; }
    for (int i = 0; i < 466 * 466; i++) if (gfx->buffer()[i] == 0x8410) ppx++;
    snprintf(m, sizeof m, "the team picker with none chosen: %d disabled texts in the token, %d in the old grey, %d old-grey px", pdis, pold, ppx);
    ck(pdis >= 1 && pold == 0 && ppx == 0, m);
    pickOpen = false; squadMask = 0xFFFF;
  }

  printf("== the battle bag pages with the side tabs (v13k R1): no pager cell left\n");
  {
    void startTrainerBattle(uint8_t idx, bool hard); void btlBagCellRect(int i, int *x, int *y, int *w, int *h);
    extern uint8_t btlMenu, btlBagPage; extern bool battleOpen;
    uint8_t n = 0;
    for (int k = 1; k < ITEM_COUNT && n < 9; k++) if (itemUsableInBattle((ItemKey)k)) { if (!bag.count((ItemKey)k)) bag.add((ItemKey)k, 1); n++; }
    uiTileGo(TILE_GYM); startTrainerBattle(3, false); btlMenu = 3; btlBagPage = 0;
    emuClockStep(100); frame();
    int pager = 0;
    // (v13p: the bar's own "BAG n/N" line, y >= 400, is the page now, not a pager cell)
    for (auto &t : VA) if (t.s.find(" >") != std::string::npos || (t.s.find('/') != std::string::npos && t.y > 260 && t.y < 400)) pager++;
    char m[200]; snprintf(m, sizeof m, "no \"n/m >\" pager text on the bag (%d found)", pager);
    ck(pager == 0, m);
    // every cell is an item: four cream or tan cells, each with its picture's
    // white disc (v13m: in a gym the greyed balls are listed last, so the
    // first page is the four usable items, drawn the same way)
    int discs = 0;
    for (int c = 0; c < 4; c++) { int x, y, w, h; btlBagCellRect(c, &x, &y, &w, &h); if (px(x + 6 + 5, y + 6 + 17) == 0xFFFF) discs++; }   // the disc's left side, clear of any item's art
    snprintf(m, sizeof m, "all four cells on page 1 are items with a picture (%d of 4)", discs);
    ck(discs == 4, m);
    battleOpen = false; btlMenu = 0;
  }

  printf("== I2: the menu's way out is the same strip\n");
  {
    extern bool menuOpen;
    uiTileGo(2); cardOpen = false; menuOpen = true;
    emuClockStep(100); frame();
    bool back = false, par = false;
    for (auto &t : V) { if (t.s == "BACK" && t.y == 414) back = true; if (t.s == "HOME" && t.y == 436) par = true; }
    int inkRow = countIn(40, 452, 426, 458, 0x2946);
    char m[160]; snprintf(m, sizeof m, "menu: BACK on the strip (%d), HOME under it (%d), the strip's ink in y 452..457 (%d px)", back, par, inkRow);
    ck(back && par && inkRow > 600, m);
    menuOpen = false;
  }

  printf("== D7: the box's swap prompt is one line on the glass in all six languages\n");
  {
    uiTileGo(1); partyOpen = true; boxOpen = true; boxSwapFrom = 1;
    int ok = 0; char why[200] = "";
    for (int l = 0; l < LANG_COUNT; l++) {
      setLang((Lang)l); emuClockStep(100); frame();
      int y0 = 999, y1 = -1, x0 = 999, x1 = -1;
      for (auto &t : VA) if (t.y < 80) { int r = t.x + (int)t.s.size() * 6 * (t.size == 2 && t.s.size() > 1 ? 2 : 1); if (t.y < y0) y0 = t.y; if (t.y > y1) y1 = t.y; if (t.x < x0) x0 = t.x; if (r > x1) x1 = r; }
      int dy = y0 + 7 - 233, half = (int)sqrt(233.0 * 233 - dy * dy);
      bool one = y0 == y1 && y1 >= 0, fits = x0 >= 233 - half + 6 && x1 <= 233 + half - 6;
      if (one && fits) ok++;
      else if (!why[0]) snprintf(why, sizeof why, " -- lang %d: rows y %d..%d, x %d..%d, chord %d..%d", l, y0, y1, x0, x1, 233 - half, 233 + half);
    }
    setLang(LANG_EN);
    char m[260]; snprintf(m, sizeof m, "%d of 6 languages: the prompt is one row, 6+ px inside the chord%s", ok, why);
    ck(ok == LANG_COUNT, m);
    boxSwapFrom = 0; boxOpen = false; partyOpen = false;
  }

  printf("== box paging A: a finger-sized page tab each side, the strip names the page\n");
  {
    uiTileGo(1); partyOpen = true; boxOpen = true; boxSwapFrom = 0; boxPage = 0;
    emuClockStep(100); frame();
    const int F = uiTapFinger();
    int lx, ly, lw, lh, rx, ry, rw, rh;
    uiNavTabRect(-1, &lx, &ly, &lw, &lh); uiNavTabRect(1, &rx, &ry, &rw, &rh);
    // no slot disc (r 47) reaches into either tab's hit rect
    int clash = 0;
    for (int i = 0; i < 6; i++) {
      int cx, cy; partySlotPos(i, &cx, &cy);
      for (int y = cy - 47; y <= cy + 47; y++) for (int x = cx - 47; x <= cx + 47; x++) {
        if ((x - cx) * (x - cx) + (y - cy) * (y - cy) > 47 * 47) continue;
        if ((x >= lx && x < lx + lw && y >= ly && y < ly + lh) || (x >= rx && x < rx + rw && y >= ry && y < ry + rh)) clash++;
      }
    }
    char m[200];
    snprintf(m, sizeof m, "tabs' hit rects %dx%d and %dx%d (>= %d), %d slot px inside them", lw, lh, rw, rh, F, clash);
    ck(lw >= F && lh >= F && rw >= F && rh >= F && clash == 0, m);
    auto has = [&](const char *s, int y0, int y1) { for (auto &t : V) if (t.s == s && t.y >= y0 && t.y <= y1) return true; return false; };
    // v13p: the tabs are arrows only; the strip's line is the sketch's own
    // word and page (uiTabBarName), asked for here, not typed in
    const char *uiTabPageText(); const char *uiTabBarName(const char *word);
    void uiNavTabDrawnRect(int dir, int *x, int *y, int *w, int *h);
    auto tabText = [&]() { int n = 0; for (int d = -1; d <= 1; d += 2) { int x, y, w, h; uiNavTabDrawnRect(d, &x, &y, &w, &h);
      for (auto &t : V) if (t.x < x + w && t.x + (int)t.s.size() * 12 > x && t.y < y + h && t.y + 14 > y) n++; } return n; };
    auto bar = [&]() { std::string b = uiTabBarName(T(S_BOX_BTN)); return b; };
    snprintf(m, sizeof m, "page 1: the tabs print nothing (%d strings), the page is %s", tabText(), uiTabPageText());
    ck(tabText() == 0 && !strcmp(uiTabPageText(), "1/3"), m);
    ck(has(bar().c_str(), 420, 460), "the strip's second line is the box's word and page (BOX 1/3)");
    int ink = countIn(lx, ly, lx + lw, ly + lh, 0x2946) + 0;
    ck(ink > 200, "the left tab is drawn (ink rim and triangle)");
    onTap(lx + lw / 2, ly + lh / 2); emuClockStep(100); frame();
    bool wrapped = boxPage == 2 && boxOpen && has(bar().c_str(), 420, 460) && !strcmp(uiTabPageText(), "3/3");
    onTap(rx + rw / 2, ry + rh / 2); emuClockStep(100); frame();
    bool back = boxPage == 0 && has(bar().c_str(), 420, 460) && !strcmp(uiTabPageText(), "1/3");
    onTap(rx + rw / 2, ry + rh / 2); emuClockStep(100); frame();
    bool fwd = boxPage == 1 && has(bar().c_str(), 420, 460) && tabText() == 0;
    snprintf(m, sizeof m, "taps page through the one table: left from 1 -> 3 (%d), right -> 1 (%d), right -> 2 with the strip on 2/3 and no tab text (%d)", wrapped, back, fwd);
    ck(wrapped && back && fwd, m);
    {   // I2 on a TILE's inside screen -- onSwipe's tile branch, which the
        // bag (off the axis) and the box never reach: the gym ladder inside a
        // region. A sideways swipe nudges and pulses BACK; the ladder stays.
      extern bool uiNavPulse(); extern void uiNavNudgeCancel(); extern bool gymOpen, gymPick;
      int pg = boxPage;
      uiTileGo(TILE_GYM); gymPick = false;
      emuClockStep(100); frame();
      onSwipe(1); bool pulse = uiNavPulse();
      bool stay = gymOpen && !gymPick;
      uiNavNudgeCancel();
      snprintf(m, sizeof m, "a sideways swipe in a gym ladder nudges and pulses BACK (%d), the ladder stays (%d)", pulse, stay);
      ck(pulse && stay, m);
      uiTileGo(1); partyOpen = true; boxOpen = true; boxPage = (uint8_t)pg;
    }
    // v13k R1 (Brian 2026-12-15): the tabs are the box's one paging control
    uint8_t before = boxPage; onRim(1); onRim(1);
    ck(boxPage == before, "a rim drag no longer pages the box (v13k R1: the tabs do)");
    boxPage = 0; boxOpen = false; partyOpen = false;
  }

  remove(LOG);
  printf(fails ? "v13e_test: %d FAILED\n" : "v13e_test: all passed\n", fails);
  return fails ? 1 : 0;
}
