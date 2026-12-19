// v13b: the nav mock, built through; v13e: nav B, the real UI (the flag is
// gone). One rule: DOTS mean you can swipe, BACK means you are inside
// something:
//   - every ring screen (home, ME, PARTY, WILD, SHOP, the GYMS and DEX
//     choosers) has no side tabs and no BACK pill, and shows its own name
//     (size 2, y 414) over the dots (y 440), the active dot at its index
//   - a sub-screen (a region's dex grid, a gym ladder) has BACK, no name, no
//     dots, and a sideways swipe there stays put
//   - a swipe slides: 60 ms in, the frame is part new, part old, and the
//     active dot is between its two spots; 400 ms in, the frame is exactly
//     the settled screen; no floating name pill is drawn over the content
//   - the first-boot peek: home's right edge shows the next page's cream for
//     about a second, then it is gone and the hint is spent
//   - v13e: no side tab is drawn anywhere on the ring (their labels sat at
//     y 238 beside the glass's edge), and the strip is a full-width ink band
//     from y 406 on the glass
// v13c (the v13b gate's mock findings):
//   - the name and dots sit on a dark plate on the glass: name >= 4.5:1,
//     dots >= 3:1 on every ring screen (PARTY measured 1.30:1, WILD 2.94:1)
//   - mid-swipe, no black glass between the pages beyond their own (17%)
//   - a ring screen names itself once: no title over the content but on
//     home (the pet's name) and ME (the rename button)
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "party.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
uint32_t g_seed = 7; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0; volatile bool g_touchDown = false;
void FakeESP::restart() { exit(0); }
int FakeSerial::available() { return 0; }
String FakeSerial::readStringUntil(char) { return String(""); }
void setup(); void render(); void loop();
void emuFreezeClock(bool on); void emuClockStep(uint32_t ms);
void onSwipe(int dir); void uiTileGo(int i); int uiTileIndex();
bool uiNavBackShown(); const char *uiTileTabName(int i); const char *uiNavStripName(int t); bool uiTileDotsShown();
extern Pet pet; extern Party party; extern Arduino_Canvas *gfx;
extern bool cardOpen, boxOpen, bagOpen, trainOpen, avatarPickOpen;
extern uint8_t boxPage;
extern bool gNavPeekDue, galleryOpen, galleryPick, galleryDirty, gymOpen, gymPick;

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }
struct Txt { int size, x, y; unsigned col = 0; std::string s; };
static const char *LOG = "navalt_test.tlog";
static std::vector<Txt> V;
static std::vector<uint16_t> frame() {
  remove(LOG); render(); V.clear();
  if (FILE *f = fopen(LOG, "r")) {
    char line[512];
    while (fgets(line, sizeof line, f)) {
      Txt t; unsigned col; char buf[400] = {0}; int sx;
      if (sscanf(line, "%d\t%d\t%d\t%u\tw%d\t%399[^\n]", &t.size, &t.x, &t.y, &col, &sx, buf) == 6) continue;
      if (sscanf(line, "%d\t%d\t%d\t%u\t%399[^\n]", &t.size, &t.x, &t.y, &col, buf) == 5) { t.s = buf; t.col = col; V.push_back(t); }
    }
    fclose(f);
  }
  const uint16_t *fb = gfx->buffer();
  return std::vector<uint16_t>(fb, fb + 466 * 466);
}
static bool textAt(const char *s, int size, int y) { for (auto &t : V) if (t.s == s && t.size == size && t.y == y) return true; return false; }
static const int TILES = 7, PITCH = 22, DOT_Y = 440, NAME_Y = 414;
static int dotX(float i) { return 233 - (TILES - 1) * PITCH / 2 + (int)(i * PITCH + 0.5f); }
// the active dot: the widest run of one non-track colour on the dot row
static int activeDot(const std::vector<uint16_t> &f) {
  int best = -1, bestLen = 0;
  for (int x = 150; x < 316;) {
    uint16_t c = f[DOT_Y * 466 + x]; int s = x;
    while (x < 316 && f[DOT_Y * 466 + x] == c) x++;
    if (c == 0x2946) continue;   // v13c: the plate (UI_INK) between the dots
    if (x - s >= 12 && x - s <= 20 && x - s > bestLen) { bestLen = x - s; best = (s + x - 1) / 2; }
  }
  return best;
}

static float lum(uint16_t c) {
  float ch[3] = { ((c >> 11) & 31) / 31.0f, ((c >> 5) & 63) / 63.0f, (c & 31) / 31.0f };
  for (float &v : ch) v = v <= 0.03928f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f);
  return 0.2126f * ch[0] + 0.7152f * ch[1] + 0.0722f * ch[2];
}
static float contrast(uint16_t a, uint16_t b) {
  float x = lum(a), y = lum(b); if (x < y) std::swap(x, y); return (x + 0.05f) / (y + 0.05f);
}
// worst contrast between a colour's pixels in a box and their 8 neighbours
static float worstAround(const std::vector<uint16_t> &f, uint16_t col, int x0, int y0, int x1, int y1, int *n) {
  float w = 99; *n = 0;
  for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
    if (f[y * 466 + x] != col) continue;
    (*n)++;
    for (int oy = -1; oy <= 1; oy++) for (int ox = -1; ox <= 1; ox++) {
      uint16_t c = f[(y + oy) * 466 + x + ox];
      if (c != col) w = std::min(w, contrast(col, c));
    }
  }
  return w;
}
void uiNavStripRect(int *x, int *y, int *w, int *h);
void uiNavBackLabelRect(int *x, int *y, int *w, int *h);
void onTap(int16_t x, int16_t y);
extern bool cardOpen, partyOpen, menuOpen;

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setenv("TP_TEXTLOG", LOG, 1);
  setup();
  for (int i = 0; i < 4; i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);
  emuFreezeClock(true);
  pet.dbgHatchAs(6, false);
  while (pet.hasLearnOffer()) pet.declineLearn();
  for (int i = 0; i < 3; i++) { loop(); emuClockStep(20); }

  // v13e: a side tab's label was a size-2 word at y 238 (NAV_TAB_DY + 44),
  // left of x 100 or right of x 366. Nav B draws none on any ring screen.
  // v13k: ME and WILD page with R1's side tabs, whose labels are a page
  // number "n/N" -- a paging control, not a nav tab naming a tile, so a label
  // with a '/' is not counted (a nav tab's word never has one)
  auto tabLabel = [] { for (auto &t : V) if (t.size == 2 && t.y >= 220 && t.y <= 250 && (t.x < 100 || t.x > 366) && !strchr(t.s.c_str(), '/')) return true; return false; };
  printf("== ring screens: no tabs, no BACK, the name over the dots\n");
  {
    int ok = 0;
    for (int t = 0; t < TILES; t++) {
      uiTileGo(t); emuClockStep(400); frame(); auto f = frame();
      bool tabs = tabLabel(), back = uiNavBackShown();
      bool name = textAt(uiNavStripName(t), 2, NAME_Y);
      int ad = activeDot(f);
      // v13p3 (Brian: "Hide dots on paged screens"): a ring screen whose bar
      // shows a page has no dots; a one-page one has them, active at its index
      bool dot = uiTileDotsShown() ? ad >= 0 && std::abs(ad - dotX((float)t)) <= 1 : ad < 0;
      if (!tabs && !back && name && dot && uiTileIndex() == t) ok++;
      else printf("        tile %d: tabs %d back %d name %d dot at %d (want %d)\n", t, tabs, back, name, ad, dotX((float)t));
    }
    char m[120]; snprintf(m, sizeof m, "%d of %d ring screens: no tabs, no BACK, own name at y %d, active dot at its index", ok, TILES, NAME_Y);
    ck(ok == TILES, m);
  }

  printf("== v13c/v13e: the name and dots on the ink strip, legible on every ring screen\n");
  {
    uiTileGo(1); emuClockStep(400); auto pf = frame();
    int px, py, pw, ph; uiNavStripRect(&px, &py, &pw, &ph);
    // v13e: option B's band, not a plate: every glass pixel from y 406 down is
    // ink on a cream page, and nothing past the glass (r 234) is painted
    int glassIn = 0, glassInk = 0, outInk = 0;
    for (int y = 406; y < 466; y++) for (int x = 0; x < 466; x++) {
      float dx = x + 0.5f - 233, dy = y + 0.5f - 233, r2 = dx * dx + dy * dy;
      bool ink = pf[y * 466 + x] == 0x2946;
      bool chrome = pf[y * 466 + x] == 0xF77C || pf[y * 466 + x] == 0x8C2E;   // the name, the dots
      if (r2 <= 231.0f * 231.0f) { glassIn++; if (ink || chrome) glassInk++; }
      if (r2 > 234.0f * 234.0f && ink) outInk++;
    }
    char m[200];
    snprintf(m, sizeof m, "the strip (y %d..465) is a band: %d of %d glass px are ink or its chrome, %d ink px past the glass",
             py, glassInk, glassIn, outInk);
    ck(py == 406 && glassInk == glassIn && glassIn > 10000 && outInk == 0, m);
    // ...on EVERY ring screen, nothing else reaches into it: the rim
    // scrollbar (ME, MART, DEX) used to run to 152 deg, y 429 (v13e: 138)
    int worst = 0, at = -1;
    for (int t = 0; t < TILES; t++) {
      uiTileGo(t); emuClockStep(400); frame(); auto g = frame();
      int other = 0;
      for (int y = 406; y < 466; y++) for (int x = 0; x < 466; x++) {
        float dx = x + 0.5f - 233, dy = y + 0.5f - 233;
        if (dx * dx + dy * dy > 231.0f * 231.0f) continue;
        uint16_t c = g[y * 466 + x];
        if (c != 0x2946 && c != 0xF77C && c != 0x8C2E) other++;
      }
      if (other > worst) { worst = other; at = t; }
    }
    snprintf(m, sizeof m, "on all %d ring screens the strip holds only ink, the name and the dots (worst %d other px, tile %d)", TILES, worst, at);
    ck(worst == 0, m);
    float wName = 99, wOff = 99, wOn = 99; int ok = 0; std::string bad;
    for (int t = 0; t < TILES; t++) {
      uiTileGo(t); emuClockStep(400); frame(); auto f = frame();
      unsigned nameCol = 0;
      for (auto &tx : V) if (tx.y == NAME_Y && tx.size == 2 && tx.s == uiNavStripName(t)) nameCol = tx.col;
      int nn = 0, no = 0, na = 0;
      float a = nameCol ? worstAround(f, (uint16_t)nameCol, px, NAME_Y, px + pw - 1, NAME_Y + 13, &nn) : 0;
      bool dots = uiTileDotsShown();   // v13p3: none on a paged ring screen
      float b = dots ? worstAround(f, 0x8C2E, px, DOT_Y - 3, px + pw - 1, DOT_Y + 3, &no) : 99;   // UI_SCROLL_DAY
      int ad = activeDot(f); uint16_t ac = ad >= 0 ? f[DOT_Y * 466 + ad] : 0;
      float c = ad >= 0 ? worstAround(f, ac, ad - 8, DOT_Y - 3, ad + 8, DOT_Y + 3, &na) : 99;
      wName = std::min(wName, a); if (dots) { wOff = std::min(wOff, b); wOn = std::min(wOn, c); }
      if (nn > 20 && a >= 4.5f && (dots ? no > 20 && b >= 3.0f && na > 20 && c >= 3.0f : ad < 0)) ok++;
      else { bad += " " + std::to_string(t); printf("        tile %d: name %.2f (%d px) dots %.2f (%d px) active %.2f (%d px)\n", t, a, nn, b, no, c, na); }
    }
    snprintf(m, sizeof m, "%d of %d ring screens: name >= 4.5:1 (worst %.2f), dots >= 3:1 (worst %.2f, active %.2f)%s%s",
             ok, TILES, wName, wOff, wOn, bad.empty() ? "" : " -- not:", bad.c_str());
    ck(ok == TILES, m);
  }

  printf("== v13c: a ring screen names itself once, over the dots\n");
  {
    // no title at the top (y < 100) on a ring screen but home and ME; home's
    // header is the pet, ME's title is the rename button
    int ok = 0, n = 0; std::string bad;
    for (int t = 0; t < TILES; t++) {
      if (t == 0 || t == 2) continue;          // ME, home
      uiTileGo(t); emuClockStep(400); frame();
      n++;
      std::string top;
      for (auto &tx : V) if (tx.y < 100 && tx.size >= 2) top += " '" + tx.s + "'";
      if (top.empty()) ok++;
      else bad += " " + std::string(uiTileTabName(t)) + ":" + top;
    }
    char m[300]; snprintf(m, sizeof m, "%d of %d ring screens have no title over the content%s", ok, n, bad.c_str());
    ck(ok == n && n == 5, m);
    // ...and ME keeps its rename button: the trainer's name over the avatar
    uiTileGo(0); emuClockStep(400); frame();
    bool title = false; for (auto &tx : V) if (tx.y < 100 && tx.size >= 2 && tx.s == pet.trainerName) title = true;
    ck(title, "ME keeps its title, the trainer's name (it is the rename button)");
  }

  printf("== v13e (D2 = B): the strip is the only name, and it carries the count the title had\n");
  {
    PartyMon pm; pm.dex = 25; pm.level = 10;
    party.replaceAt(0, pm); party.replaceAt(1, pm);   // two members: a count that is not 0
    char want[2][40]; std::string got[2];
    // v13p3 ("Page only"): PARTY has one page, so its strip is its word
    // alone; the six circles show the count
    snprintf(want[0], sizeof want[0], "PARTY");
    // v13p: the Pokedex chooser pages with side tabs, so its strip says the
    // page it is on (DEX 1/3), asked of the sketch, where the count was
    const char *uiTabPageText();
    int tiles[2] = { 1, 6 };
    for (int k = 0; k < 2; k++) {
      uiTileGo(tiles[k]); emuClockStep(400); frame();
      if (k == 1) snprintf(want[1], sizeof want[1], "DEX %s", uiTabPageText());
      for (auto &tx : V) if (tx.y == NAME_Y && tx.size == 2) got[k] = tx.s;
    }
    char m[200];
    snprintf(m, sizeof m, "PARTY's strip reads \"%s\" (want \"%s\"), DEX's \"%s\" (want \"%s\")",
             got[0].c_str(), want[0], got[1].c_str(), want[1]);
    ck(got[0] == want[0] && got[1] == want[1] && party.count() == 2, m);
  }

  printf("== sub-screens: BACK, no name, no dots, no sideways swipe\n");
  {
    int ok = 0;
    for (int k = 0; k < 2; k++) {
      uiTileGo(k == 0 ? 6 : 5);
      if (k == 0) { galleryPick = false; galleryDirty = true; } else gymPick = false;
      emuClockStep(400); auto f = frame();
      int t0 = uiTileIndex();
      bool name = false; for (auto &tx : V) if (tx.y == NAME_Y && tx.size == 2 && tx.s == uiNavStripName(t0)) name = true;
      bool dots = activeDot(f) >= 0;
      onSwipe(1); onSwipe(-1);
      bool stayed = uiTileIndex() == t0 && (k == 0 ? (galleryOpen && !galleryPick) : (gymOpen && !gymPick));
      if (uiNavBackShown() && !name && !dots && stayed) ok++;
      else printf("        sub %d: back %d name %d dots %d stayed %d\n", k, uiNavBackShown(), name, dots, stayed);
    }
    ck(ok == 2, "the dex grid and a gym ladder: BACK, no name, no dots, and a swipe stays put");
  }

  printf("== v13e (I2): inside, the strip says BACK and the parent; sideways nudges and pulses\n");
  {
    struct In { const char *name, *parent; void (*open)(); };
    static const In IN[] = {
      { "dex grid", "DEX",   [] { uiTileGo(6); galleryPick = false; galleryDirty = true; } },
      { "gym ladder", "GYMS", [] { uiTileGo(5); gymPick = false; } },
      { "card",     "HOME",  [] { uiTileGo(2); cardOpen = true; } },
      { "box",      "BOX",   [] { uiTileGo(1); boxOpen = true; boxPage = 0; } },   // box paging A: the page, not the parent
      { "bag",      "HOME",  [] { uiTileGo(2); bagOpen = true; } },
      { "training", "HOME",  [] { uiTileGo(2); trainOpen = true; } },
      { "avatars",  "ME",    [] { uiTileGo(0); avatarPickOpen = true; } },
    };
    int ok = 0; char first[200] = "";
    for (auto &in : IN) {
      in.open(); emuClockStep(400); frame();
      // v13p: a screen with side tabs names itself and its page (the sketch's
      // own n/N) where the parent's name goes: BOX 1/3, DEX 1/18, GYMS 1/7
      const char *uiTabPageText();
      std::string want = in.parent;
      if (uiTabPageText()[0]) want += std::string(" ") + uiTabPageText();
      bool back = textAt("BACK", 2, NAME_Y), par = textAt(want.c_str(), 2, 436);
      if (uiNavBackShown() && back && par) ok++;
      else if (!first[0]) snprintf(first, sizeof first, " -- %s: shown %d BACK %d parent %s %d", in.name, uiNavBackShown(), back, want.c_str(), par);
      cardOpen = boxOpen = bagOpen = trainOpen = avatarPickOpen = false;
    }
    char m[260];
    snprintf(m, sizeof m, "%d of 7 inside screens: \"v BACK\" at y 414 and the parent's name at y 436%s", ok, first);
    ck(ok == 7, m);

    // the nudge: on the bag (a still screen), a sideways swipe moves the content 12 px the
    // way the finger went at +60 ms, pulses BACK, and is back at rest by +250
    uiTileGo(2); bagOpen = true; emuClockStep(400); frame(); auto rest = frame();
    int lx, ly, lw, lh; uiNavBackLabelRect(&lx, &ly, &lw, &lh);
    uint16_t pillRest = rest[(ly + lh / 2) * 466 + lx + 8];
    onSwipe(1); emuClockStep(60); auto mid = frame();
    int shifted = 0, rows = 0;
    for (int y = 120; y < 380; y += 4) {
      bool same = true, any = false;
      for (int x = 140; x < 326; x++) { if (mid[y * 466 + x] != rest[y * 466 + x - 12]) same = false; if (rest[y * 466 + x] != rest[y * 466 + x - 12]) any = true; }
      if (any) { rows++; if (same) shifted++; }
    }
    uint16_t pillMid = mid[(ly + lh / 2) * 466 + lx + 8];
    bool still = bagOpen;
    emuClockStep(300); frame(); auto after = frame();
    int diff = 0; for (int i = 0; i < 466 * 466; i++) if (after[i] != rest[i]) diff++;
    snprintf(m, sizeof m, "bag: +60 ms %d of %d textured rows sit 12 px right; BACK's plate %04X -> %04X (cream); still open %d; +360 ms back to rest (%d px differ)",
             shifted, rows, pillRest, pillMid, still, diff);
    ck(rows >= 5 && shifted == rows && pillRest == 0x2946 && pillMid == 0xF77C && still && diff == 0, m);

    // the strip is BACK across its whole width, not just the old pill's column
    onTap(140, 440);
    ck(!bagOpen, "bag: a tap on the strip at x 140 (outside the old x 167..299 rect) goes back");
  }

  printf("== a swipe slides, the dot glides, and no pill covers the content\n");
  {
    uiTileGo(1); emuClockStep(400); frame(); auto party = frame();     // PARTY settled
    uiTileGo(2); emuClockStep(400); frame(); auto home = frame();
    onSwipe(1);                       // the content follows the finger: home -> PARTY
    frame(); emuClockStep(60); auto mid = frame();
    int fromNew = 0, fromOld = 0;
    // the right side shows home's left side, the left side PARTY's right side
    int match = 0, tot = 0;
    for (int y = 150; y < 300; y += 5) {
      int off = -1;
      for (int o = 100; o < 366 && off < 0; o++) {   // find the old frame's offset on this row
        bool same = true;
        // home's x 40..75: inside its disc on these rows (v13c: outside it the
        // slide shows the disc's edge colour, not the page's black)
        for (int x = o + 40; x < o + 76 && same; x++) if (mid[y * 466 + x] != home[y * 466 + x - o]) same = false;
        if (same) off = o;
      }
      tot++; if (off > 0) { match++; fromOld += 466 - off; fromNew += off; }
    }
    char m[160];
    snprintf(m, sizeof m, "60 ms in, %d of %d rows show home sliding out to the right (avg %d px of PARTY, %d px of home)",
             match, tot, match ? fromNew / match : 0, match ? fromOld / match : 0);
    ck(match >= tot * 8 / 10 && fromNew > 0 && fromOld > 0, m);
    // v13c: no black glass between the pages (the v13b gate measured 17%):
    // the slide may show no more black glass than the two pages hold of
    // their own (CHARIZARD's outline on home): the black between the discs
    // is gone
    {
      int black = 0, glass = 0, pagesBlack = 0;
      for (int y = 0; y < 466; y++) for (int x = 0; x < 466; x++) {
        int dx = x - 233, dy = y - 233;
        if (dx * dx + dy * dy > 229 * 229) continue;
        glass++;
        if (mid[y * 466 + x] == 0) black++;
        if (party[y * 466 + x] == 0) pagesBlack++;
        if (home[y * 466 + x] == 0) pagesBlack++;
      }
      char mb[200];
      snprintf(mb, sizeof mb, "60 ms in, %d of %d glass px are black (%.2f%%; the two settled pages hold %d of their own)",
               black, glass, 100.0f * black / glass, pagesBlack);
      ck(black <= pagesBlack, mb);
    }
    emuClockStep(400 - 60); auto done = frame();
    bool same = done == party;
    int diff = 0; for (int i = 0; i < 466 * 466; i++) if (done[i] != party[i]) diff++;
    snprintf(m, sizeof m, "400 ms in, the frame is exactly the settled PARTY screen (%d px differ)", diff);
    ck(same, m);
    bool pill = false; for (auto &t : V) if (t.size == 3 && t.y > 180 && t.y < 280) pill = true;
    ck(!pill, "no floating size-3 name pill over the content");
    // the redraw is whole: a trashed canvas renders back to the same frame
    gfx->fillScreen(0x1234); auto again = frame();
    ck(again == party, "after a slide, a trashed canvas renders back to the same frame (nothing relies on old pixels)");
  }

  printf("== the active dot glides\n");
  {
    // the dot row is drawn into the NEW frame, which the slide moves; so the
    // glide is read straight from the drawing: render with the copy's offset
    // already zero by letting the slide nearly finish (p ~ 0.96 at 120 ms)
    // v13p3: between two one-page ring screens (home -> PARTY): a paged
    // screen like WILD has no dots to glide to
    uiTileGo(2); emuClockStep(400); frame();
    onSwipe(1);                       // home -> PARTY (1)
    emuClockStep(75); frame();        // p = 0.75: dot at 1.25 tiles
    // the new frame is shifted by (1 - p) * 466 = 116 px to the left; undo it
    const uint16_t *fb = gfx->buffer();
    std::vector<uint16_t> f(fb, fb + 466 * 466), un(466 * 466, 0);
    int off = (int)((1.0f - 0.75f) * 466 + 0.5f);
    for (int y = 0; y < 466; y++) for (int x = off; x < 466; x++) un[y * 466 + x] = f[y * 466 + x - off];
    int ad = activeDot(un);
    char m[160]; snprintf(m, sizeof m, "75 ms into home -> PARTY (tile %d), the active dot is at x %d, between PARTY's %d and home's %d",
                          uiTileIndex(), ad, dotX(1), dotX(2));
    ck(uiTileIndex() == 1 && ad > dotX(1) + 1 && ad < dotX(2) - 3, m);
    emuClockStep(400); frame();
  }

  printf("== the first-boot peek\n");
  {
    uiTileGo(2); emuClockStep(400); frame(); auto plain = frame();
    gNavPeekDue = true;
    frame(); emuClockStep(500); auto peek = frame();
    // on rows across the glass, the last px before the rim are cream: the
    // peek is on the round glass, not past it (y 150: the rim is at x 448)
    int cream = 0, ROWS[2] = { 150, 320 };
    auto rimX = [](int y) { int dy = y - 233; return 233 + (int)sqrtf((float)(231 * 231 - dy * dy)); };
    for (int y : ROWS) for (int x = rimX(y) - 8; x < rimX(y); x++) if (peek[y * 466 + x] == 0xF77C) cream++;
    int diff = 0; for (int i = 0; i < 466 * 466; i++) if (peek[i] != plain[i]) diff++;
    char m[160]; snprintf(m, sizeof m, "500 ms in, home has moved (%d px differ) and the next page's cream shows just inside the rim (%d of 16 px)", diff, cream);
    ck(diff > 20000 && cream == 16, m);
    emuClockStep(700); auto after = frame();
    int cream2 = 0;
    for (int y : ROWS) for (int x = rimX(y) - 8; x < rimX(y); x++) if (after[y * 466 + x] == 0xF77C) cream2++;
    int moved = 0; for (int i = 0; i < 466 * 466; i++) if (after[i] != plain[i]) moved++;
    snprintf(m, sizeof m, "after the second, the rim is home's again (%d cream px), the hint is spent (%d), home differs only by its idle animation (%d px)",
             cream2, (int)gNavPeekDue, moved);
    ck(cream2 == 0 && !gNavPeekDue && moved < diff / 4, m);
  }

  printf(fails ? "navalt_test: %d FAILED\n" : "navalt_test: all passed\n", fails);
  return fails ? 1 : 0;
}
