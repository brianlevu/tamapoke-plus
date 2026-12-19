// What the panel actually PRINTS, read back from the emulator's text log.
//
// The design review (ello-design) found text drawn at size 1 (7 px on a 1.43"
// panel) on screens where the player has to read it to decide, and things
// drawn over each other: the EVOLVE button over the creature's head, the egg's
// region pill on top of the axis label, ELLOMEGA's crest through the foe's HP
// plate, the evolving creature's NEW name announced before the reveal. Every
// one passed the existing suite, because nothing looked at where text lands.
//
// The emulator's gfx stub logs every print() as size/x/y/colour/text when
// TP_TEXTLOG names a file (written on flush). This test renders the screens
// through the REAL render(), parses that log, and checks:
//   - nothing a player reads is size 1, the version string included
//   - no two printed strings overlap, and none falls off the round glass
//   - the moved pieces stay out of each other's way (EVOLVE, egg pill,
//     celebration band, battle sprite vs. the foe's plate)
//   - during an evolution the title keeps the OLD name until the reveal
// Geometry comes from the sketch's own accessors, never restated here.
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "party.h"
#include "battle.h"
#include "dex.h"
#include "i18n.h"
#include "types.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <unistd.h>
#include <string>
#include <vector>
#include <algorithm>
uint32_t g_seed=7; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX=0,g_touchY=0; volatile bool g_touchDown=false;
void FakeESP::restart(){exit(0);}
int FakeSerial::available(){return 0;}
String FakeSerial::readStringUntil(char){return String("");}

void setup(); void render();
void emuFreezeClock(bool on); void emuClockStep(uint32_t ms);
extern uint8_t gBtlHideSprite;
extern uint32_t btlLungeUntil[2], btlHitUntil[2], btlFaintUntil[2], btlEnterUntil[2];
extern uint16_t btlHpShown[2];
extern Combatant btlYou, btlFoe;
extern uint8_t btlMenu;
extern Pet pet;
extern bool battleOpen;
extern uint8_t btlMenu;
extern uint8_t choiceKind;
void startBattle(int16_t dex, uint8_t lvl);
void onTap(int16_t x, int16_t y);
void uiConfirmRects(int *b1x, int *b2x, int *y, int *w, int *h);
void uiEggPillRect(int *x, int *y, int *w, int *h, bool hitArea);
void uiEvolveButtonRect(int *x, int *y, int *w, int *h);
void uiEvolvePillRect(int *x, int *y, int *w, int *h); int uiEvolveHitBottom(); int uiPetTopMin();
void uiCelebrationBand(int *top, int *bot);
int uiPetGround();
int uiTileDotY();
void uiButtonAt(int i, int *cx, int *cy, int *half);
int uiCareButtonAt(int x, int y);
int uiSafeHalfWidth(int y);
int btlYouSpriteTop(int *foePlateBottom);
void btlMenuCellRect(int i, int *x, int *y, int *w, int *h);
void btlMsgBoxRect(int *x, int *y, int *w, int *h);
void btlPlateRect(uint8_t who, int *x, int *y, int *w, int *h);
extern Arduino_Canvas *gfx;
extern Party party;
extern bool partyOpen, boxOpen, pickOpen;
extern uint8_t boxPage, boxSwapFrom, pickTrainer, pickPage;
extern bool pickHard;
void pickDefault(uint8_t cap);
void partySlotPos(int i, int *cx, int *cy);
void drawSceneT(uint8_t biome, uint32_t now, bool night, int titleLen);
extern bool clockOpen;
void openClock();
void uiSpeakerRect(int *x, int *y, int *w, int *h);
void uiSettingsRect(int id, int *x, int *y, int *w, int *h);
uint8_t uiSpeakerLevel();
uint8_t uiSpeakerLevelVolume(uint8_t i);
void audioSetVolume(uint8_t v); uint8_t audioVolume();
void audioSetEnabled(bool on); bool audioEnabled();
float contrast565(uint16_t a, uint16_t b);
void uiCareLabelRect(int i, const char *label, int *x, int *y, int *w, int *h);
void uiNavTabRect(int dir, int *x, int *y, int *w, int *h);
void uiNavTabDrawnRect(int dir, int *x, int *y, int *w, int *h);
int uiHeaderTitleFit(int len, int *shown, int *x, int *y);
void uiMenuMarkRect(int *x, int *y, int *w, int *h);
void uiKbKeyRect(int i, int *x, int *y, int *w, int *h);
int uiKbKeyAt(int x, int y);
void openKeyboardFor(uint8_t target);
extern bool kbOpen;

static int bad=0;
static void ck(bool ok,const char*w){printf("%s  %s\n",ok?"PASS":"FAIL",w); if(!ok)bad++;}

// size is the glyph HEIGHT scale and sx the width scale; they differ only where
// a narrow face is used (setTextSize(1, 2)). The log carries sx as a sixth
// column when it differs; older logs have five.
// A name the firmware prints a letter at a time (slotName's tighter steps)
// comes back from the log as one Txt with px, its measured ink width.
struct Txt { int size, x, y; unsigned col; std::string s; int sx = 0; int px = 0;
  int wx() const { return sx ? sx : size; }
  int w() const { return px ? px + wx() : (int)s.size()*6*wx(); }
  int ink() const { return px ? px : s.empty() ? 0 : (int)s.size()*6*wx() - wx(); }   // last glyph column has ink
  int h() const { return 8*size; } };
static const char *LOG = "layout_test.tlog";

static std::vector<Txt> shot() {
  remove(LOG);
  render();
  std::vector<Txt> out;
  FILE *f = fopen(LOG, "r");
  if (!f) return out;
  char line[512];
  while (fgets(line, sizeof line, f)) {
    Txt t; char buf[400] = {0};
    int sx = 0;
    if (sscanf(line, "%d\t%d\t%d\t%u\tw%d\t%399[^\n]", &t.size, &t.x, &t.y, &t.col, &sx, buf) == 6) { t.sx = sx; t.s = buf; out.push_back(t); }
    else if (sscanf(line, "%d\t%d\t%d\t%u\t%399[^\n]", &t.size, &t.x, &t.y, &t.col, buf) == 5) { t.s = buf; out.push_back(t); }
  }
  fclose(f);
  // Join letter-at-a-time prints back into the word: same row, size, width
  // and colour, each glyph starting within 2 px of the last one's ink. A
  // glyph repeated 1 px to the right is the second strike of a bold letter.
  std::vector<Txt> joined;
  int lastX = 0;
  for (auto &t : out) {
    if (t.s.size() == 1 && !joined.empty()) {
      Txt &r = joined.back();
      int gw = 5 * t.wx();
      int rEdge = r.x + r.ink();
      if (r.y == t.y && r.size == t.size && r.sx == t.sx && r.col == t.col &&
          t.x > r.x && t.x - rEdge <= 2 && (r.px || r.s.size() == 1)) {
        if (!(t.x == lastX + 1 && t.s[0] == r.s.back())) r.s += t.s;
        if (!r.px) r.px = 5 * r.wx();
        if (t.x + gw - r.x > r.px) r.px = t.x + gw - r.x;
        lastX = t.x;
        continue;
      }
    }
    joined.push_back(t);
    lastX = t.x;
  }
  return joined;
}

static bool overlaps(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh) {
  return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

// Size floor, no overlaps, on the glass. A label inside a button is still a
// printed string; two strings never legitimately share pixels.
static void screenChecks(const char *name, const std::vector<Txt> &L) {
  char m[200];
  int small = 0, clash = 0, off = 0;
  std::string first;
  for (size_t i = 0; i < L.size(); i++) {
    const Txt &a = L[i];
    std::string trimmed = a.s; while (!trimmed.empty() && trimmed.back() == ' ') trimmed.pop_back();
    if (trimmed.empty()) continue;
    if (a.size < 2) { small++; if (first.empty()) first = "size 1: " + a.s; }
    for (size_t j = i + 1; j < L.size(); j++) {
      const Txt &b = L[j];
      if (b.s.find_first_not_of(' ') == std::string::npos) continue;
      if (a.s == b.s && a.x == b.x && a.y == b.y) continue;   // a redraw of the same string
        if (overlaps(a.x, a.y, (int)trimmed.size()*6*a.wx(), a.h(), b.x, b.y, b.w(), b.h())) {
        clash++; if (first.empty()) first = "overlap: '" + a.s + "' / '" + b.s + "'";
      }
    }
    // every corner of the string's box on the r=233 glass (2 px of tolerance
    // for the glyph cell's blank right column and bottom row)
    int xs[2] = { a.x + 1, a.x + (int)trimmed.size()*6*a.wx() - 2 }, ys[2] = { a.y + 1, a.y + a.h() - 2 };
    for (int xi = 0; xi < 2; xi++) for (int yi = 0; yi < 2; yi++) {
      double dx = xs[xi] - 233, dy = ys[yi] - 233;
      if (sqrt(dx*dx + dy*dy) > 233) { off++; if (first.empty()) first = "off the glass: " + a.s; }
    }
  }
  snprintf(m, sizeof m, "%s: %d strings, none at size 1, none overlapping, all on the glass%s%s",
           name, (int)L.size(), first.empty() ? "" : " -- ", first.c_str());
  ck(!L.empty() && small == 0 && clash == 0 && off == 0, m);
}

static void setLevel(Pet &p, int lvl) { p.ageMinutes = (uint32_t)(lvl - 1) * MINUTES_PER_LEVEL; }

static uint16_t px(int x, int y) { return gfx->buffer()[y * 466 + x]; }
static uint16_t rgb(int r, int g, int b) { return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)); }

// B1, D7 (v13e): a ring slot is the creature at ~2x over its level -- no name
// (the opened card names it). Per slot: the name is printed NOWHERE on the
// ring; "Lv.N" is; the creature's pixels (anything but the slot's white, the
// ink, the page and the shiny star) number > 150, stand >= 30 px tall (the old
// 1x thumbnail was ~20) and all sit 2+ px inside the tile's outline, which is
// found in the frame itself (scanning in from outside along its centre row).
static void slotNameChecks(const char *what, const std::vector<std::string> &names, int shinySlot) {
  auto L = shot();
  int bad = 0, okSlots = 0;
  std::string first;
  for (int i = 0; i < (int)names.size(); i++) {
    int cx, cy;
    partySlotPos(i, &cx, &cy);
    int x = cx + 58;   // outside this tile, inside the gap before any neighbour (ring step 112)
    while (x > cx && px(x, cy) != 0x2946) x--;    // the outline, UI_INK
    while (x > cx && px(x, cy) == 0x2946) x--;
    int rIn = x - cx;              // last non-outline column inside the tile
    bool named = false, lv = false;
    for (auto &t : L) {
      if (t.s == names[i]) named = true;
      double dx = t.x - cx, dy = t.y - cy;
      if (t.s.rfind("Lv.", 0) == 0 && dx*dx + dy*dy < 50*50) lv = true;
    }
    if (named) { bad++; if (first.empty()) first = "'" + names[i] + "' is printed on the ring"; continue; }
    if (!lv) { bad++; if (first.empty()) first = names[i] + " has no Lv. in its slot"; continue; }
    int n = 0, out = 0, top = 999, bot = -1;
    for (int yy = cy - rIn; yy <= cy + rIn; yy++) for (int xx = cx - rIn; xx <= cx + rIn; xx++) {
      uint16_t c = px(xx, yy);
      if (c == 0xFFFF || c == 0x2946 || c == 0xF77C || c == 0xED07) continue;
      double d = sqrt((double)(xx - cx) * (xx - cx) + (double)(yy - cy) * (yy - cy));
      if (d > rIn) continue;
      n++; if (yy < top) top = yy; if (yy > bot) bot = yy;
      if (d > rIn - 2) out++;
    }
    if (n < 150 || bot - top + 1 < 30 || out) {
      bad++; if (first.empty()) { char b[160]; snprintf(b, sizeof b, "%s: %d creature px, %d tall, %d within 2 px of the outline", names[i].c_str(), n, bot - top + 1, out); first = b; }
      continue;
    }
    {   // the shiny star (UI_BAR_WARN) sits inside the tile, 3+ px off the outline
      int star = 0, near = 0;
      for (int yy = cy - 60; yy <= cy + 60; yy++) for (int xx = cx - 60; xx <= cx + 60; xx++) {
        if (px(xx, yy) != 0xED07) continue;
        double d = sqrt((double)(xx - cx) * (xx - cx) + (double)(yy - cy) * (yy - cy));
        if (d <= rIn + 2) { star++; if (d > rIn - 3) near++; }
      }
      if (near) { bad++; if (first.empty()) first = names[i] + "'s shiny star touches the outline"; continue; }
      if (i == shinySlot && !star) { bad++; if (first.empty()) first = "no shiny star drawn on " + names[i]; continue; }
    }
    okSlots++;
  }
  char m[260];
  snprintf(m, sizeof m, "%s: %d/%d slots are a 2x creature over Lv., no name, inside the tile, shiny star inside%s%s", what, okSlots,
           (int)names.size(), first.empty() ? "" : " -- ", first.c_str());
  ck(bad == 0, m);
}

// v13k (NAVSYS 3b = S): the box is two shelves, not a ring. Each slot: no
// name printed, its Lv. inside its own hit rect, a creature of >= 150 px and
// >= 30 px tall inside that rect, the shiny star inside the shiny one's rect.
void boxSlotRect(int i, int *x, int *y, int *w, int *h);
static void boxShelfChecks(const char *what, const std::vector<std::string> &names, int shinySlot) {
  auto L = shot();
  int bad = 0, okSlots = 0;
  std::string first;
  for (int i = 0; i < (int)names.size(); i++) {
    int x0, y0, w, h; boxSlotRect(i, &x0, &y0, &w, &h);
    bool named = false, lv = false;
    for (auto &t : L) {
      if (t.s == names[i]) named = true;
      if (t.s.rfind("Lv.", 0) == 0 && t.x >= x0 && t.x < x0 + w && t.y >= y0 && t.y < y0 + h) lv = true;
    }
    if (named) { bad++; if (first.empty()) first = "'" + names[i] + "' is printed on the shelf"; continue; }
    if (!lv) { bad++; if (first.empty()) first = names[i] + " has no Lv. in its slot"; continue; }
    int n = 0, top = 999, bot = -1, star = 0;
    for (int yy = y0; yy < y0 + h; yy++) for (int xx = x0; xx < x0 + w; xx++) {
      uint16_t c = px(xx, yy);
      if (c == 0xED07) { star++; continue; }
      // the page, the shelf (176,204,238), white, ink, and the shadow's darkened page/shelf are not the creature
      if (c == 0xFFFF || c == 0x2946 || c == 0xF77C || c == 0xB67D) continue;
      if (yy > y0 + h - 30) continue;   // the shelf lip and the Lv. band
      n++; if (yy < top) top = yy; if (yy > bot) bot = yy;
    }
    if (n < 150 || bot - top + 1 < 30) {
      bad++; if (first.empty()) { char b[160]; snprintf(b, sizeof b, "%s: %d creature px, %d tall", names[i].c_str(), n, bot - top + 1); first = b; }
      continue;
    }
    if (i == shinySlot && !star) { bad++; if (first.empty()) first = "no shiny star drawn on " + names[i]; continue; }
    okSlots++;
  }
  char m[260];
  snprintf(m, sizeof m, "%s: %d/%d slots are a creature over Lv., no name, inside its slot, shiny star inside%s%s", what, okSlots,
           (int)names.size(), first.empty() ? "" : " -- ", first.c_str());
  ck(bad == 0, m);
}

// The speaker tile's drawing, split into 8-connected blobs of ink (anything
// that is neither the tile's white face nor the page behind its corners). The
// outline is the blob that touches the tile's edge. Returns the blob count
// (outline included) and, through minGap, the smallest Chebyshev distance
// between any two blobs: 4 means 3 clear pixels between them.
static int speakerBlobs(int sx, int sy, int sw, int sh, int *minGap, int *maxInkX) {
  std::vector<int> lab(sw * sh, -1);
  auto ink = [&](int x, int y) { uint16_t c = px(sx + x, sy + y); return c != 0xFFFF && c != 0xF77C; };
  int n = 0;
  for (int y = 0; y < sh; y++) for (int x = 0; x < sw; x++) {
    if (!ink(x, y) || lab[y * sw + x] >= 0) continue;
    std::vector<std::pair<int,int>> st{{x, y}}; lab[y * sw + x] = n;
    while (!st.empty()) {
      auto [cx, cy] = st.back(); st.pop_back();
      for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
        int nx = cx + dx, ny = cy + dy;
        if (nx < 0 || ny < 0 || nx >= sw || ny >= sh || lab[ny * sw + nx] >= 0 || !ink(nx, ny)) continue;
        lab[ny * sw + nx] = n; st.push_back({nx, ny});
      }
    }
    n++;
  }
  int edge = lab[(sh / 2) * sw];   // the left edge's midpoint is on the outline
  *minGap = 999; *maxInkX = -1;
  for (int i = 0; i < sw * sh; i++) if (lab[i] >= 0) {
    int ax = i % sw, ay = i / sw;
    if (lab[i] != edge && ax > *maxInkX) *maxInkX = ax;
    for (int j = i + 1; j < sw * sh; j++) if (lab[j] >= 0 && lab[j] != lab[i]) {
      int g = std::max(abs(j % sw - ax), abs(j / sw - ay));
      if (g < *minGap) *minGap = g;
    }
  }
  return n;
}

int main(){
  setvbuf(stdout, nullptr, _IONBF, 0);
  setenv("TP_TEXTLOG", LOG, 1);
  setup();
  for (int i = 0; i < 4; i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);

  // ---- the egg: pill, POKEDEX count and helper each in a band of their own
  {
    pet.newEgg();
    while (!pet.isEgg()) pet.newEgg();
    auto V = shot();
    screenChecks("egg screen", V);
    int px, py, pw, ph;
    uiEggPillRect(&px, &py, &pw, &ph, false);
    int hit = 0;
    for (auto &t : V)
      if (t.y + t.h() <= py || t.y >= py + ph) continue;
      else if (!(t.x >= px && t.x + t.w() <= px + pw)) hit++;   // the pill's own label sits inside it
    ck(hit == 0, "egg: no text outside the pill shares its rows (the axis label used to)");
    for (int i = 0; i < 4 && pet.isEgg(); i++) onTap(233, 200);
  }

  // ---- ELLO at 16 with the EVOLVE offer: the button sits below the creature
  {
    if (pet.isEgg()) pet.dbgHatchAs(DEX_ELLO, false);
    if (pet.speciesId != DEX_ELLO) pet.dbgHatchAs(DEX_ELLO, false);
    while (pet.hasLearnOffer()) pet.declineLearn();
    if (pet.sleeping) pet.toggleLight();
    setLevel(pet, 16);
    pet.fullness = pet.joy = pet.energy = pet.hygiene = 80;
    pet.careMistakes = 0;
    ck(pet.wantEvolveButton(), "ELLO at 16 with stats 80 offers the evolution");
    auto V = shot();
    screenChecks("main screen with EVOLVE", V);
    int bx, by, bw, bh;
    uiEvolveButtonRect(&bx, &by, &bw, &bh);
    {   // v13g: above the creature's head, in the status line's band; it covered
        // the head at y 172 (v12), the strip at 410 (v13e), the care row at 360 (v13f)
      int px0, py0, pw, ph; uiEvolvePillRect(&px0, &py0, &pw, &ph);
      ck(py0 + ph <= uiPetTopMin(), "EVOLVE is drawn above the highest row any creature reaches (PET_TOP_MIN)");
      ck(by + bh - 1 == uiEvolveHitBottom() && by <= py0 && by + bh >= py0 + ph, "its hit area holds the drawing and ends at the creature's tallest pose");
      int high = 466;
      for (int i = 0; i < 4; i++) { int cx, cy, half; uiButtonAt(i, &cx, &cy, &half); if (cy - half < high) high = cy - half; }
      ck(by + bh <= high, "and nowhere near the care row's tiles");
    }
    int clash = 0;
    for (auto &t : V)
      if (t.s.find("EVOLVE") == std::string::npos && overlaps(t.x, t.y, t.w(), t.h(), bx, by, bw, bh)) clash++;
    ck(clash == 0, "and no other text is drawn under it (the axis label steps aside)");
    // The button is a rounded rect (r 16), so its outline's outermost point at
    // each corner is the arc's 45-degree point, 16*(1-1/sqrt2) = 4.7 px in.
    for (int yy : { by + 5, by + bh - 5 })
      for (int xx : { bx + 5, bx + bw - 5 }) {
        double dx = xx - 233, dy = yy - 233;
        if (sqrt(dx*dx + dy*dy) > 233) { ck(false, "an EVOLVE corner is off the glass"); goto evoDone; }
      }
    ck(true, "every EVOLVE corner is on the glass");
  evoDone:
    {
      int hitBtn = -1;
      for (int i = 0; i < 4; i++) {
        int cx, cy, half;
        uiButtonAt(i, &cx, &cy, &half);
        if (overlaps(cx - half, cy - half, 2 * half, 2 * half, bx, by, bw, bh)) hitBtn = i;
      }
      ck(hitBtn < 0, "and it overlaps none of the four care buttons above it");
      // The HIT AREAS, not the drawings: the LIGHT and BATH discs reach y 417,
      // inside EVOLVE's 410-454. No point of the EVOLVE rect may answer as a
      // care button, and each disc must still answer outside it.
      int shared = 0, sx = -1, sy = -1;
      for (int yy = by; yy <= by + bh; yy++)
        for (int xx = bx; xx <= bx + bw; xx++)
          if (uiCareButtonAt(xx, yy) >= 0) { if (!shared) { sx = xx; sy = yy; } shared++; }
      char m[140];
      snprintf(m, sizeof m, "while EVOLVE shows, no point of its hit rect is also a care button's (%d shared, first %d,%d)",
               shared, sx, sy);
      ck(shared == 0, m);
      int whole = 0;
      for (int i = 0; i < 4; i++) { int cx, cy, half; uiButtonAt(i, &cx, &cy, &half);
        if (uiCareButtonAt(cx, cy) == i) whole++; }
      ck(whole == 4, "and every care button still answers at its centre");
    }

    // The evolution itself: the title keeps the OLD name until the reveal.
    choiceKind = 0;
    onTap((int16_t)(bx + bw / 2), (int16_t)(by + bh / 2));
    ck(choiceKind == 1, "tapping EVOLVE where it is now drawn opens the dialog");
    int x1, x2, cby, cbw, cbh;
    uiConfirmRects(&x1, &x2, &cby, &cbw, &cbh);
    onTap((int16_t)(x1 + cbw / 2), (int16_t)(cby + cbh / 2));
    while (pet.hasLearnOffer()) pet.declineLearn();
    ck(pet.evolving() && pet.speciesId == DEX_ELLO + 1, "and EVOLVE starts the animation into ELLOW");
    auto E = shot();
    std::string title;
    for (auto &t : E) if (t.size == 3 && t.y < 80) title = t.s;
    printf("      title while evolving: '%s'\n", title.c_str());
    ck(title.rfind("ELLO ", 0) == 0, "while it evolves the title still says ELLO, not ELLOW");
    screenChecks("main screen while evolving", E);
    int cTop, cBot;
    uiCelebrationBand(&cTop, &cBot);
    // the status line is reprinted on a cleared band over the rays
    int statusOnBand = 0;
    for (auto &t : E) if (t.size == 2 && t.y >= cTop && t.y + t.h() <= cBot) statusOnBand++;
    ck(statusOnBand >= 1, "and its status line is printed on the cleared band, over the rays");
    { uint32_t until = millis() + 8000;   // let the animation finish (real time)
      // polled with a pause: clock.cpp truncates each call's elapsed time to
      // whole microseconds, so a tight spin on millis() never sees time pass
      while (pet.evolving() && millis() < until) usleep(2000); }
    ck(!pet.evolving(), "the evolution animation ends");
    while (pet.hasLearnOffer()) pet.declineLearn();
  }

  // ---- a celebration: in the header band, not over the creature
  {
    setLevel(pet, 25);
    pet.medals &= ~MED_LV25;
    pet.dbgTick();   // a tick runs the medal check
    ck(pet.showMedal(), "reaching level 25 starts a medal celebration");
    while (pet.hasLearnOffer()) pet.declineLearn();   // modal; it would cover the main screen
    auto V = shot();
    screenChecks("main screen celebrating", V);
    int cTop, cBot;
    uiCelebrationBand(&cTop, &cBot);
    int inBand = 0, belowHeader = 0;
    // the medal drawCelebration() names: the first newly gained one
    int mi = 0;
    while (mi < MED_COUNT && !(pet.newMedal & (1 << mi))) mi++;
    for (auto &t : V) {
      if ((mi < MED_COUNT && t.s.find(medalName(mi)) != std::string::npos) ||
          t.s.find(T(S_MEDAL_BANNER)) != std::string::npos) {
        printf("      celebration text '%s' at y %d\n", t.s.c_str(), t.y);
        if (t.y >= cTop && t.y + t.h() <= cBot) inBand++;
        else belowHeader++;
      }
    }
    ck(inBand >= 1 && belowHeader == 0, "the medal is announced inside the header band only");
    ck(cBot < uiPetGround() - 150, "and that band ends well above the creature");
  }

  // ---- battle: ELLOMEGA (the tallest sprite) stays under the foe's HP plate
  {
    pet.dbgHatchAs(DEX_ELLO + 2, false);
    while (pet.hasLearnOffer()) pet.declineLearn();
    setLevel(pet, 40);
    startBattle(71, 29);
    battleOpen = true;
    auto V = shot();
    screenChecks("battle menu, ELLOMEGA vs VICTREEBEL", V);
    int plate = 0;
    int top = btlYouSpriteTop(&plate);
    printf("      your sprite top y %d, foe plate bottom y %d\n", top, plate);
    if (top < 0) ck(true, "(no sprite pack here: sprite clamp not exercised)");
    else ck(top >= plate + 16, "ELLOMEGA's top row is 16 px or more below the foe's plate (it reached y 90, then 4 px off)");
    btlMenu = 1;   // moves
    screenChecks("battle moves", shot());
    btlMenu = 0;
  }

  // ---- v13: the battle's own rects on the glass. The bottom-row cells (PARTY,
  // RUN) reached x 113/353 at y 432, where the glass is ~121 px either side of
  // the centre; the wild message box ran to y 440 at x 68-398. Each rounded
  // rect's corner (its arc's 45-degree point) must be inside r 221: 8 px in
  // from the r 229 glass line, because at r 227 (the old row, x 113 at y 432)
  // the corner reads as cut by the bezel even though it is technically on.
  {
    auto onGlass = [](int x, int y, int w, int h, int rad) {
      int in = (int)ceil(rad * 0.29);
      int xs[2] = { x + in, x + w - 1 - in }, ys[2] = { y + in, y + h - 1 - in };
      double worst = 0;
      for (int a = 0; a < 2; a++) for (int b = 0; b < 2; b++)
        worst = std::max(worst, sqrt((xs[a] + 0.5 - 233) * (xs[a] + 0.5 - 233) + (ys[b] + 0.5 - 233) * (ys[b] + 0.5 - 233)));
      return worst;
    };
    double w = 0; char m[200];
    for (int i = 0; i < 4; i++) { int x, y, cw, ch; btlMenuCellRect(i, &x, &y, &cw, &ch); w = std::max(w, onGlass(x, y, cw, ch, 16)); }
    snprintf(m, sizeof m, "battle menu: all four cells' corners inside r 221 (worst r %.1f)", w);
    ck(w <= 221, m);
    { int x, y, bw, bh; btlMsgBoxRect(&x, &y, &bw, &bh); w = onGlass(x, y, bw, bh, 18);
      snprintf(m, sizeof m, "battle message box %d,%d %dx%d: corners inside r 221 (r %.1f)", x, y, bw, bh, w); ck(w <= 221, m); }
    double pw = 0;
    for (int k = 0; k < 2; k++) { int x, y, bw, bh; btlPlateRect((uint8_t)k, &x, &y, &bw, &bh); pw = std::max(pw, onGlass(x, y, bw, bh, 10)); }
    snprintf(m, sizeof m, "battle HP plates: corners inside r 221 (worst r %.1f)", pw);
    ck(pw <= 221, m);
  }

  // ---- battle sprites stay on the glass in EVERY animation frame: the foe's
  // flinch lifted VICTREEBEL from y 30 to y 3, 9.3% of it past r 233. Each
  // animation (lunge, flinch, faint, rising in) is stepped through in 20 ms
  // steps for both sides; each frame is rendered with and without that side's
  // sprite, and the pixels that differ ARE the sprite: none may be past r 229.
  {
    struct Foe { int16_t dex; const char *name; };
    static const Foe TALL[] = { { 71, "VICTREEBEL" }, { 6, "CHARIZARD" }, { 130, "GYARADOS" } };
    static const char *KIND[4] = { "lunge", "flinch", "faint", "rise" };
    static const uint32_t DUR[4] = { 300 + 40, 300 + 40, 700, 420 };   // BTL_LUNGE_MS, BTL_HIT_MS, FAINT, ENTER
    int worstPx = 0; double worstR = 0; char where[120] = "none";
    int frames = 0, spriteFrames = 0;
    emuFreezeClock(true);
    for (const Foe &f : TALL) {
      startBattle(f.dex, 29);
      battleOpen = true; btlMenu = 0;
      for (int who = 0; who < 2; who++)
        for (int k = 0; k < 4; k++) {
          btlLungeUntil[0] = btlLungeUntil[1] = btlHitUntil[0] = btlHitUntil[1] = 0;
          btlFaintUntil[0] = btlFaintUntil[1] = btlEnterUntil[0] = btlEnterUntil[1] = 0;
          uint32_t until = millis() + DUR[k];
          if (k == 0) btlLungeUntil[who] = until;
          else if (k == 1) btlHitUntil[who] = until;
          else if (k == 2) btlFaintUntil[who] = until;
          else btlEnterUntil[who] = until;
          for (uint32_t t = 0; t < DUR[k]; t += 20) {
            btlHpShown[0] = btlYou.hp; btlHpShown[1] = btlFoe.hp;
            gBtlHideSprite = 0; render();
            std::vector<uint16_t> a(gfx->buffer(), gfx->buffer() + 466 * 466);
            gBtlHideSprite = (uint8_t)(1 << who); render(); gBtlHideSprite = 0;
            const uint16_t *b = gfx->buffer();
            int off = 0, any = 0; double fr = 0;
            for (int y = 0; y < 466; y++)
              for (int x = 0; x < 466; x++) {
                if (a[y * 466 + x] == b[y * 466 + x]) continue;
                any++;
                double r = sqrt((x + 0.5 - 233) * (x + 0.5 - 233) + (y + 0.5 - 233) * (y + 0.5 - 233));
                if (r > 229) { off++; if (r > fr) fr = r; }
              }
            frames++; if (any) spriteFrames++;
            if (off > worstPx) {
              worstPx = off; worstR = fr;
              snprintf(where, sizeof where, "%s, %s side, %s at %u ms", f.name, who ? "foe" : "your", KIND[k], t);
            }
            emuClockStep(20);
          }
        }
    }
    emuFreezeClock(false);
    battleOpen = false;
    char m[260];
    snprintf(m, sizeof m, "battle sprites: no pixel past r 229 in %d frames (%d with the sprite seen; worst %d px, r %.1f: %s)",
             frames, spriteFrames, worstPx, worstR, where);
    ck(worstPx == 0 && spriteFrames > frames / 2, m);
  }

  // ---- B1 / D7: party and box slots: the creature over its level, inside the tile
  {
    battleOpen = false;
    static const int16_t LONG[6] = { 740, 662, 806, 6, 94, 130 };   // CRABOMINABLE, FLETCHINDER, BLACEPHALON, ...
    std::vector<std::string> nm;
    for (int i = 0; i < 6; i++) {
      PartyMon m; m.dex = LONG[i]; m.level = 100; m.shiny = (i == 1);
      m.ivAtk = m.ivDef = m.ivSpe = m.ivHp = 20;
      if (i == 5) snprintf(m.nick, sizeof m.nick, "%s", "ABCDEFGHIJK");   // a full-length nickname
      party.replaceAt(i, m);
      nm.push_back(m.nick[0] ? m.nick : DEX_TBL[m.dex].name);
    }
    partyOpen = true; boxOpen = false;
    slotNameChecks("party ring", nm, 1);
    {   // three long names and three EMPTY slots. v13d: an empty slot is a
        // faint ball outline with no word (its "- empty -" once ran 4 px
        // past the ring; "empty" was the one lowercase slot word)
      std::vector<std::string> half(nm.begin(), nm.begin() + 3);
      PartyMon none;
      for (int i = 3; i < 6; i++) party.replaceAt(i, none);
      slotNameChecks("party ring, half empty", half, 1);
      auto L = shot();
      int worded = 0, ball = 999;
      for (int i = 3; i < 6; i++) {
        int cx, cy; partySlotPos(i, &cx, &cy);
        for (auto &t : L) { double dx = t.x - cx, dy = t.y - cy; if (dx*dx + dy*dy < 50*50) worded++; }
        int n = 0;
        for (int yy = cy - 30; yy <= cy + 30; yy++) for (int xx = cx - 30; xx <= cx + 30; xx++) if (px(xx, yy) == 0x8C2E) n++;
        if (n < ball) ball = n;
      }
      char eb[160];
      snprintf(eb, sizeof eb, "empty party slots: no words in them (%d texts), each a ball outline (fewest %d px of it)", worded, ball);
      ck(worded == 0 && ball > 150, eb);
      for (int i = 3; i < 6; i++) {
        PartyMon m; m.dex = LONG[i]; m.level = 100; m.ivAtk = m.ivDef = m.ivSpe = m.ivHp = 20;
        if (i == 5) snprintf(m.nick, sizeof m.nick, "%s", "ABCDEFGHIJK");
        party.replaceAt(i, m);
      }
    }
    for (int i = 0; i < 6; i++) { party.box[i] = party.slots[5 - i]; }
    std::vector<std::string> bn(nm.rbegin(), nm.rend());
    boxOpen = true; boxPage = 0; boxSwapFrom = 0;
    boxShelfChecks("box shelves", bn, 4);
    boxOpen = false; partyOpen = false;
  }

  // ---- M1: the sun and the moon stay visible beside every title of 13 or fewer
  // These belong to the drawn sky, which since v12 is the fallback when no
  // home scene is shown -- so the scenes are switched off for this check.
  {
    extern bool gHomeOff;
    gHomeOff = true;
    for (int night = 1; night >= 0; night--) {
      pet.dbgSetSeen(night ? 2 * 3600 : 13 * 3600);
      uint16_t disc = night ? rgb(0xe8, 0xee, 0xf5) : rgb(0xff, 0xe7, 0x9f);
      int hidden = 0, crowd = 0, off = 0; std::string first;
      for (int len = 1; len <= 13; len++) {
        drawSceneT(0, 0, night, len);
        int minX = 999, n = 0;
        for (int y = 0; y < 160; y++) for (int x = 0; x < 466; x++)
          if (px(x, y) == disc) {
            n++; if (x < minX) minX = x;
            double dx = x - 233 + 0.5, dy = y - 233 + 0.5;
            if (sqrt(dx*dx + dy*dy) > 232) off++;
          }
        int titleInk = 233 + 9 * len - 3;   // last lit column of a centred size-3 title
        char b[100];
        if (n < 200) { hidden++; if (first.empty()) { snprintf(b, sizeof b, "hidden for a %d-character title", len); first = b; } }
        else if (minX - titleInk < 8) { crowd++; if (first.empty()) { snprintf(b, sizeof b, "%d px from a %d-character title", minX - titleInk, len); first = b; } }
      }
      char m[200];
      snprintf(m, sizeof m, "the %s is drawn, on the glass, 8+ px clear of every title of 1-13 characters%s%s",
               night ? "moon" : "sun", first.empty() ? "" : " -- ", first.c_str());
      ck(hidden == 0 && crowd == 0 && off == 0, m);
    }
    gHomeOff = false;
  }

  // ---- M2: the team-pick cards show the creature at ~40 px, not 20
  {
    static const int16_t PICK[6] = { 9, 25, 143, 94, 131, 3 };
    for (int i = 0; i < 6; i++) { PartyMon m; m.dex = PICK[i]; m.level = 40 + i * 6;
      m.ivAtk = m.ivDef = m.ivSpe = m.ivHp = 25; party.replaceAt(i, m); }
    pickTrainer = 7; pickHard = false; pickPage = 0;
    pickDefault(6); pickOpen = true;
    auto L = shot();
    int cards = 0, small = 0, spill = 0; std::string first;
    void uiPickCellRect(int i, int *x, int *y, int *w, int *h);
    // v13k: every cell on page 0 from the sketch's own rects (a long name is
    // printed a letter at a time, so a name lookup would miss its card)
    for (int i = 0; i < 6; i++) {
      char nm[16]; snprintf(nm, sizeof nm, "cell %d", i);
      int ox, oy, ow, oh; uiPickCellRect(i, &ox, &oy, &ow, &oh);
      cards++;
      const uint16_t bg = 0xF77C;                 // UI_BG_DAY, a chosen card's fill
      int top = 999, bot = -1, l = 999, r = -1;
      for (int y = oy + 24; y < oy + 74; y++) for (int x = ox + 3; x < ox + 50; x++)
        if (px(x, y) != bg && px(x, y) != 0x2946) { if (y < top) top = y; if (y > bot) bot = y; if (x < l) l = x; if (x > r) r = x; }
      int hgt = bot >= top ? bot - top + 1 : 0;
      printf("      %s card: creature %d px tall\n", nm, hgt);
      if (hgt < 32) { small++; if (first.empty()) { char b[80]; snprintf(b, sizeof b, "%s is %d px tall", nm, hgt); first = b; } }
      if (bot >= oy + 72) spill++;
    }
    char m[200];
    snprintf(m, sizeof m, "pick cards: %d found, every creature 32+ px tall and inside its card%s%s",
             cards, first.empty() ? "" : " -- ", first.c_str());
    // the live pet takes the first card, so five of these six share page 0
    ck(cards >= 5 && small == 0 && spill == 0, m);
    // v13o: the typing is coloured dots now (v13o_test pins them); no type
    // word is printed on a card any more
    int typed = 0;
    for (int i = 0; i < 6; i++) {
      const DexEntry &d = DEX_TBL[PICK[i]];
      for (int t = 0; t < 2; t++) {
        uint8_t ty = t ? d.type2 : d.type1; if (ty == T_NONE) continue;
        std::string a = std::string(typeName(ty)).substr(0, 3);
        for (auto &u : L) if (u.s.find(a) != std::string::npos && u.size >= 2 && u.s.rfind("Lv.", 0) != 0 && u.s != d.name) typed++;
      }
    }
    ck(typed == 0, "and no card prints a type word (the typing is dots, v13o)");
    // no text on a card comes within 6 px of its right edge
    int singles = 0, tight = 0; std::string tfirst;
    for (int i = 0; i < 6; i++) {
      const DexEntry &d = DEX_TBL[PICK[i]];
      const Txt *nmT = nullptr;
      for (auto &u : L) if (u.s.rfind(std::string(d.name).substr(0, 8), 0) == 0 && u.size >= 2) nmT = &u;
      if (!nmT) continue;
      // v13k: the card is the sketch's cell holding the name (never a copy of its size)
      int ox = -1, oy = -1, ow = 0, oh = 0;
      for (int c = 0; c < 6; c++) { int x, y, w, h; uiPickCellRect(c, &x, &y, &w, &h);
        if (nmT->x >= x && nmT->x < x + w && nmT->y >= y && nmT->y < y + 20) { ox = x; oy = y; ow = w; oh = h; } }
      if (ox < 0) continue;
      singles++;
      for (auto &u : L)
        if (u.y >= oy && u.y < oy + oh && u.x >= ox && u.x < ox + ow && u.x + u.ink() > ox + ow - 6) {
          tight++; if (tfirst.empty()) tfirst = u.s; }
    }
    char m2[160];
    snprintf(m2, sizeof m2, "%d cards checked, nothing within 6 px of a card's edge%s%s",
             singles, tfirst.empty() ? "" : " -- ", tfirst.c_str());
    ck(singles > 0 && tight == 0, m2);
    pickOpen = false;
  }

  // ---- the clock page's speaker icon
  {
    openClock();
    audioSetEnabled(true);
    audioSetVolume(3);   // the shipped default
    // every language: the cancel hint moved up 10 px and the version grew to
    // size 2, so the longest hint (PT, 23 characters) must still fit the glass
    for (int L = 0; L < LANG_COUNT; L++) {
      setLang((Lang)L);
      auto VL = shot();
      char nm[40]; snprintf(nm, sizeof nm, "clock page, language %d", L);
      screenChecks(nm, VL);
    }
    setLang(LANG_EN);
    auto V = shot();
    screenChecks("clock page", V);
    int sx, sy, sw, sh;
    uiSpeakerRect(&sx, &sy, &sw, &sh);
    ck(sw >= 44 && sh >= 44, "speaker icon is at least UI_TAP_MIN on both sides");
    bool glass = true;
    for (int yy : { sy, sy + sh }) for (int xx : { sx, sx + sw }) {
      double dx = xx - 233, dy = yy - 233;
      if (sqrt(dx*dx + dy*dy) > 229) glass = false;
    }
    ck(glass, "every corner of the speaker icon is on the glass");
    int clash = 0; std::string cfirst;
    for (auto &t : V) if (overlaps(t.x, t.y, t.w(), t.h(), sx, sy, sw, sh)) { clash++; if (cfirst.empty()) cfirst = t.s; }
    char m[160]; snprintf(m, sizeof m, "no text drawn over the speaker icon%s%s", cfirst.empty() ? "" : " -- ", cfirst.c_str());
    ck(clash == 0, m);
    // v11: SETTINGS is three rows of finger-sized controls. The icon lives in
    // its own tile, every control is UI_TAP_FINGER tall, and no two overlap.
    {
      int tx, ty, tw, th;
      uiSettingsRect(3, &tx, &ty, &tw, &th);   // SET_SPK
      ck(sx >= tx && sy >= ty && sx + sw <= tx + tw && sy + sh <= ty + th,
         "the speaker icon sits inside its own tile");
      bool tall = true, apart = true, onGlass = true;
      for (int i = 0; i < 6; i++) {
        int ax, ay, aw, ah; uiSettingsRect(i, &ax, &ay, &aw, &ah);
        if (ah < 94) tall = false;
        for (int yy : { ay, ay + ah }) for (int xx : { ax, ax + aw }) {
          double dx = xx - 233, dy = yy - 233;
          if (sqrt(dx*dx + dy*dy) > 231) onGlass = false;
        }
        for (int j = i + 1; j < 6; j++) {
          int bx2, by2, bw2, bh2; uiSettingsRect(j, &bx2, &by2, &bw2, &bh2);
          if (overlaps(ax, ay, aw, ah, bx2, by2, bw2, bh2)) apart = false;
        }
        if (ay + ah > 372) apart = false;   // the BACK pill's band
      }
      ck(tall, "every settings control is UI_TAP_FINGER (94 px) tall");
      ck(apart, "no two settings controls overlap, and none reaches the BACK pill");
      ck(onGlass, "every settings control's corners are on the glass");
    }
    ck(contrast565(0x2946, 0xFFFF) >= 3.0f && contrast565(0x2946, 0xF77C) >= 3.0f,
       "icon ink reads at 3:1 or better on its white face and on the page");
    bool verOk = false;
    for (auto &t : V) if (t.s.rfind("TamaPoke v", 0) == 0 && t.size >= 2) verOk = true;
    ck(verOk, "the firmware version is printed at size 2");

    // The drawing itself, measured: every wave and the mute X stand clear of
    // the cone, of each other and of the outline. (The first wave sat 1-2 px
    // off the cone in 7d20557, so LOW read as a plain speaker.)
    {
      struct { uint8_t vol; bool on; int blobs; const char *name; } st[] = {
        { 0, true, 3, "OFF (cone + X)" }, { 2, true, 3, "LOW (cone + 1 wave)" },
        { 4, true, 4, "MID (cone + 2 waves)" }, { 7, true, 5, "HIGH (cone + 3 waves)" },
        { 5, false, 3, "SND off at volume 5 (cone + X)" } };
      for (auto &c : st) {
        audioSetEnabled(c.on); audioSetVolume(c.vol);
        render();
        int gap, mx;
        int nb = speakerBlobs(sx, sy, sw, sh, &gap, &mx);
        char mm[200];
        snprintf(mm, sizeof mm, "speaker %s: %d separate shapes (want %d), 3+ px clear between all of them (gap %d), 4+ px inside the right edge (last ink x %d of %d)",
                 c.name, nb, c.blobs, gap - 1, mx, sw);
        ck(nb == c.blobs && gap >= 4 && mx <= sw - 1 - 4, mm);
      }
      audioSetEnabled(true); audioSetVolume(3);
      render();
    }

    ck(uiSpeakerLevel() == 1, "default volume 3 shows as LOW (nearest step, ties go quieter)");
    uint8_t want[5] = { 4, 7, 0, 2, 4 };
    bool cyc = true;
    for (int i = 0; i < 5; i++) {
      onTap(sx + sw / 2, sy + sh / 2);
      if (audioVolume() != want[i]) cyc = false;
      if (uiSpeakerLevel() != (want[i] == 0 ? 0 : want[i] == 2 ? 1 : want[i] == 4 ? 2 : 3)) cyc = false;
      if (!clockOpen) cyc = false;
    }
    ck(cyc, "taps cycle 3 -> MID 4 -> HIGH 7 -> OFF 0 -> LOW 2 -> MID 4, staying on the page");
    // the - / + pair moves the same volume, and the icon follows it
    int px, py, pw, ph; uiSettingsRect(4, &px, &py, &pw, &ph);   // SET_VPLUS
    onTap(px + pw / 2, py + ph / 2);   // VOL +
    ck(audioVolume() == 5 && uiSpeakerLevel() == 2, "VOL + from 4 gives 5, which the icon shows as MID");
    onTap(px + pw / 2, py + ph / 2);
    ck(audioVolume() == 6 && uiSpeakerLevel() == 3, "6 shows as HIGH");
    audioSetVolume(1);
    ck(uiSpeakerLevel() == 1, "volume 1 still shows waves, never the mute X");
    audioSetEnabled(false);
    ck(uiSpeakerLevel() == 0, "sound switched off shows the mute X");
    onTap(sx + sw / 2, sy + sh / 2);
    ck(audioEnabled() && audioVolume() == 2, "and a tap from muted turns sound on at LOW");
    audioSetVolume(3);
    clockOpen = false;
  }

  // ---- the pet title and the menu mark: the longest species name at Lv.100,
  // shiny, in all six languages, keeps both inside r <= 227 with the title
  // 6 px further in (the gate found the mark at x 66..86 and the title at
  // 0.1 px clearance beside "CHARIZARD Lv.30")
  {
    int longest = 1;
    for (int d = 1; d <= DEX_COUNT; d++)
      if (strlen(DEX_TBL[d].name) > strlen(DEX_TBL[longest].name)) longest = d;
    auto r = [](int x, int y) { return sqrt((x - 233.0) * (x - 233.0) + (y - 233.0) * (y - 233.0)); };
    int mx, my, mw, mh; uiMenuMarkRect(&mx, &my, &mw, &mh);
    double mr = 0;
    for (int yy : { my, my + mh - 1 }) for (int xx : { mx, mx + mw - 1 }) mr = fmax(mr, r(xx, yy));
    char m[240];
    snprintf(m, sizeof m, "the menu mark's corners are at r <= 227 (%.1f)", mr);
    ck(mr <= 227, m);
    ck(my + mh <= 94, "and it sits inside the menu's tap band (y < 94)");
    bool ok = true, apart = true; double worst = 0; char shownAt[80] = "";
    for (int l = 0; l < LANG_COUNT; l++) {
      setLang((Lang)l);
      char t[48]; snprintf(t, sizeof t, T(S_NAME_FMT), "*", DEX_TBL[longest].name, 100);
      int n, x, y, sz = uiHeaderTitleFit((int)strlen(t), &n, &x, &y);
      int w = n * 6 * sz - sz, h = 8 * sz;
      for (int yy : { y, y + h - 1 }) for (int xx : { x, x + w - 1 }) worst = fmax(worst, r(xx, yy));
      if (x < mx + mw && mx < x + w && y < my + mh && my < y + h) apart = false;
      if (l == LANG_EN) snprintf(shownAt, sizeof shownAt, "\"%.*s\" at size %d", n, t, sz);
    }
    setLang(LANG_EN);
    ok = worst <= 221;
    snprintf(m, sizeof m, "the longest title (%s, %s) stays 6 px inside r 227 (max %.1f)",
             DEX_TBL[longest].name, shownAt, worst);
    ck(ok, m);
    // and every length up to it: the fit is chosen by length, and a mid-length
    // title is the one that would still be set at size 3
    {
      char t[48]; snprintf(t, sizeof t, T(S_NAME_FMT), "*", DEX_TBL[longest].name, 100);
      double w2 = 0; int at = 0;
      for (int len = 1; len <= (int)strlen(t) + 2; len++) {
        int n, x, y, sz = uiHeaderTitleFit(len, &n, &x, &y);
        int w = n * 6 * sz - sz, h = 8 * sz;
        for (int yy : { y, y + h - 1 }) for (int xx : { x, x + w - 1 })
          if (r(xx, yy) > w2) { w2 = r(xx, yy); at = len; }
        if (x < mx + mw && mx < x + w && y < my + mh && my < y + h) apart = false;
      }
      snprintf(m, sizeof m, "every title length 1..%d stays 6 px inside r 227 (max %.1f at %d characters)",
               (int)strlen(t) + 2, w2, at);
      ck(w2 <= 221, m);
    }
    ck(apart, "and the title never overlaps the menu mark");
  }

  // ---- (retired v13e) the care labels kept out of the home screen's side
  // tabs. Nav B removed those tabs (navalt_test holds every ring screen free
  // of them); the side-tab shape now lives only on the box, as its page tabs,
  // where v13e_test checks them against the slot ring instead.

  // ---- the rename keyboard: every key wholly on the glass (the visual gate
  // measured Y 23% and OK 12% off it when the keys were a square 6x5 grid)
  {
    bool corners = true, hits = true; char why[160] = "";
    for (int i = 0; i < 30; i++) {
      int x, y, w, h; uiKbKeyRect(i, &x, &y, &w, &h);
      for (int cy : { y, y + h - 1 }) for (int cx : { x, x + w - 1 }) {
        double r = sqrt((cx - 233.0) * (cx - 233.0) + (cy - 233.0) * (cy - 233.0));
        if (r > 229 && corners) { corners = false; snprintf(why, sizeof why, " -- key %d corner at r %.1f", i, r); }
      }
      if (w < 44 || h < 44) hits = false;
      if (uiKbKeyAt(x + w / 2, y + h / 2) != i) hits = false;
    }
    char m[220];
    snprintf(m, sizeof m, "keyboard: every key's four corners are at r <= 229%s", why);
    ck(corners, m);
    ck(hits, "keyboard: every key is >= 44 px and its centre taps that key");
    // and on the rendered frame: nothing but black beyond the glass
    openKeyboardFor(0);
    render();
    int off = 0;
    for (int y = 0; y < 466; y++) for (int x = 0; x < 466; x++) {
      double dx = x - 233, dy = y - 233;
      if (dx * dx + dy * dy > 232.5 * 232.5 && gfx->buffer()[y * 466 + x] != 0) off++;
    }
    snprintf(m, sizeof m, "keyboard: rendered, no key ink beyond the glass (%d px)", off);
    ck(off == 0, m);
    kbOpen = false;
  }

  printf("%s\n", bad?"FAILURES":"all good");
  return bad?1:0;
}
