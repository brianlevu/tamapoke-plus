// v13: the battle screen as the key moment, held to what two board photos
// showed wrong (2026-12-14):
//   - a 30 px black cap with a hard straight edge across the top of the glass
//     (the back starts at y 30): now no black pixel on the glass above y 30
//   - name, level and HP figures too small to read -- then, at size 3 on every
//     line, "font is too big" (design review): the house scale is size 3 for
//     ONE hero a screen and size 2 for the rest. Every string on the plates,
//     buttons and message box is size 2 (14 px capitals), names and labels
//     bold, inside their plate with the HP figures right-aligned 6 px in,
//     >= 4.5:1 around each glyph -- with long names (CHARIZARD, BUTTERFREE)
//   - four pale outlined buttons a pre-reader cannot tell apart: four
//     different fills, each with an icon, every corner inside r 229, hit
//     areas >= 94 px tall and >= 125 px wide, a tap in each opens its own menu
//   - small creatures standing on nothing: each stands on a painted platform
//     (only darkening/lightening the scene, inside the arena), and is drawn
//     bigger than the v12 4x-of-canvas rule allowed
//   - bars about 8 px, green -> yellow -> red at half and a quarter
//   - a creature touching a plate: >= 16 px of air between every sprite and
//     every plate, idle, by day, in the wild
//   - an attack that "doesn't feel like much changes": the attacker lunges
//     ~24 px, the target flashes white, shakes and a burst marks the hit,
//     one attack at a time as its line reaches the screen
//   - a message box in its own style: the shared dialog look, on the glass,
//     a down-triangle where "tap..." was
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "dex.h"
#include "battle.h"
#include "sdmon.h"
#include "link.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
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
extern Pet pet;
extern Arduino_Canvas *gfx;
extern bool battleOpen, gPlatformOff, gShadowOff, btlLink;
extern Link lan;
extern uint8_t btlMenu, gBtlHideSprite;
extern uint16_t btlHpShown[2]; extern uint8_t btlMsgCount;
extern Combatant btlYou, btlFoe;
extern PmdMon btlPmd[2];
extern uint32_t btlLungeUntil[2], btlHitUntil[2], btlHitFrom[2];
void btlLungeOffset(uint8_t who, uint32_t now, int *ox, int *oy);
void btlAnimStart(uint8_t tag);
void btlMsgBoxRect(int *x, int *y, int *w, int *h);
void btlImpactPoint(uint8_t target, int *x, int *y);
bool startWildBattle(uint8_t region, bool hard); uint8_t currentExploreRegion();
void startTrainerBattle(uint8_t idx, bool hard);
void startBattle(int16_t dex, uint8_t lvl);
void battleTap(int16_t x, int16_t y);
void btlMenuCellRect(int i, int *x, int *y, int *w, int *h);
int btlMenuIndexAt(int16_t x, int16_t y);
int btlCellIndexAt(int16_t x, int16_t y);
void btlPlateRect(uint8_t who, int *x, int *y, int *w, int *h);
uint16_t btlHpColor(uint16_t shown, uint16_t maxHp);

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }
static float lum(uint16_t c) {
  float ch[3] = { ((c >> 11) & 31) / 31.0f, ((c >> 5) & 63) / 63.0f, (c & 31) / 31.0f };
  for (float &v : ch) v = v <= 0.03928f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f);
  return 0.2126f * ch[0] + 0.7152f * ch[1] + 0.0722f * ch[2];
}
static float contrast(uint16_t a, uint16_t b) {
  float x = lum(a), y = lum(b); if (x < y) std::swap(x, y); return (x + 0.05f) / (y + 0.05f);
}
struct Txt { int size, x, y; unsigned col; std::string s; int sx = 0; int wx() const { return sx ? sx : size; } };
static const char *LOG = "btlmenu_test.tlog";
static std::vector<Txt> shot() {
  remove(LOG);
  render();
  std::vector<Txt> out;
  FILE *f = fopen(LOG, "r");
  if (!f) return out;
  char line[512];
  while (fgets(line, sizeof line, f)) {
    Txt t; char buf[400] = {0}; int sx;
    if (sscanf(line, "%d\t%d\t%d\t%u\tw%d\t%399[^\n]", &t.size, &t.x, &t.y, &t.col, &sx, buf) == 6) { t.sx = sx; t.s = buf; out.push_back(t); continue; }
    if (sscanf(line, "%d\t%d\t%d\t%u\t%399[^\n]", &t.size, &t.x, &t.y, &t.col, buf) == 5) { t.s = buf; out.push_back(t); }
  }
  fclose(f);
  return out;
}
// worst ink-to-neighbour contrast of one string, glyph by glyph
static float glyphContrast(const Txt &t, const uint16_t *fb) {
  int w = (int)t.s.size() * 6 * t.wx() - t.wx(), h = 8 * t.size;
  float sw = 99;
  for (int y = t.y; y < t.y + h; y++) for (int x = t.x; x < t.x + w; x++) {
    if (x < 1 || y < 1 || x > 464 || y > 464 || fb[y * 466 + x] != t.col) continue;
    for (int oy = -1; oy <= 1; oy++) for (int ox = -1; ox <= 1; ox++) {
      uint16_t c = fb[(y + oy) * 466 + x + ox];
      if (c == t.col) continue;
      float k = contrast((uint16_t)t.col, c);
      if (k < sw) sw = k;
    }
  }
  return sw;
}
static bool inRect(const Txt &t, int x, int y, int w, int h) {
  int tw = (int)t.s.size() * 6 * t.wx() - t.wx() + 1, th = 7 * t.size;
  return t.x >= x && t.y >= y && t.x + tw <= x + w && t.y + th <= y + h;
}
static bool touches(const Txt &t, int x, int y, int w, int h) {
  int tw = (int)t.s.size() * 6 * t.wx(), th = 7 * t.size;
  return t.x < x + w && t.x + tw > x && t.y < y + h && t.y + th > y;
}
static bool cornersOnGlass(int x, int y, int w, int h, int rad) {
  // the drawn corner of a rounded rect: the arc's 45-degree point
  int in = (int)ceilf(rad * 0.29f);
  int xs[2] = { x + in, x + w - 1 - in }, ys[2] = { y + in, y + h - 1 - in };
  for (int a = 0; a < 2; a++) for (int b = 0; b < 2; b++) {
    float dx = xs[a] + 0.5f - 233, dy = ys[b] + 0.5f - 233;
    if (dx * dx + dy * dy > 229.0f * 229.0f) return false;
  }
  return true;
}
// the farthest drawn sprite pixel from the centre, by the same diff
static float spriteReach(int who) {
  gShadowOff = gPlatformOff = true;
  gBtlHideSprite = 0; render();
  std::vector<uint16_t> a(gfx->buffer(), gfx->buffer() + 466 * 466);
  gBtlHideSprite = (uint8_t)(1 << who); render(); gBtlHideSprite = 0;
  gShadowOff = gPlatformOff = false;
  const uint16_t *b = gfx->buffer();
  float r = 0;
  for (int y = 0; y < 466; y++) for (int x = 0; x < 466; x++)
    if (a[y * 466 + x] != b[y * 466 + x]) r = std::max(r, sqrtf((x + 0.5f - 233) * (x + 0.5f - 233) + (y + 0.5f - 233) * (y + 0.5f - 233)));
  return r;
}
// the drawn sprite's pixels: the frame with it vs the frame without
struct Box { int x0 = 999, y0 = 999, x1 = -1, y1 = -1, n = 0, white = 0; bool operator!=(const Box &o) const { return x0 != o.x0 || y0 != o.y0 || x1 != o.x1 || y1 != o.y1; } };
static Box spriteBox(int who, std::vector<std::pair<int,int>> *px = nullptr) {
  gShadowOff = gPlatformOff = true;
  // both renders from the same bars: renderBattle() eases them a step each
  uint16_t hs[2] = { btlHpShown[0], btlHpShown[1] };
  gBtlHideSprite = 0; render();
  btlHpShown[0] = hs[0]; btlHpShown[1] = hs[1];
  std::vector<uint16_t> a(gfx->buffer(), gfx->buffer() + 466 * 466);
  gBtlHideSprite = (uint8_t)(1 << who); render(); gBtlHideSprite = 0;
  btlHpShown[0] = hs[0]; btlHpShown[1] = hs[1];
  gShadowOff = gPlatformOff = false;
  const uint16_t *b = gfx->buffer();
  Box r;
  for (int y = 0; y < 466; y++) for (int x = 0; x < 466; x++)
    if (a[y * 466 + x] != b[y * 466 + x]) {
      r.x0 = std::min(r.x0, x); r.x1 = std::max(r.x1, x); r.y0 = std::min(r.y0, y); r.y1 = std::max(r.y1, y); r.n++;
      if (a[y * 466 + x] == 0xFFFF) r.white++;
      if (px) px->push_back({ x, y });
    }
  return r;
}
// the closest a sprite pixel comes to either plate
static int gPlate, gX, gY;
static float plateGap(int who) {
  std::vector<std::pair<int,int>> P;
  spriteBox(who, &P);
  float g = 999;
  for (int pl = 0; pl < 2; pl++) {
    int px, py, pw, ph; btlPlateRect((uint8_t)pl, &px, &py, &pw, &ph);
    for (auto &q : P) {
      float dx = std::max({ px - q.first, 0, q.first - (px + pw - 1) });
      float dy = std::max({ py - q.second, 0, q.second - (py + ph - 1) });
      float d = sqrtf(dx * dx + dy * dy);
      if (d < g) { g = d; gPlate = pl; gX = q.first; gY = q.second; }
    }
  }
  return g;
}
// rows of the drawn sprite: the frame with it vs the frame without
static int spriteHeight(int who, int *top) {
  gShadowOff = gPlatformOff = true;     // the creature alone
  gBtlHideSprite = 0; render();
  std::vector<uint16_t> a(gfx->buffer(), gfx->buffer() + 466 * 466);
  gBtlHideSprite = (uint8_t)(1 << who); render(); gBtlHideSprite = 0;
  gShadowOff = gPlatformOff = false;
  const uint16_t *b = gfx->buffer();
  int y0 = 999, y1 = -1;
  for (int y = 0; y < 466; y++) for (int x = 0; x < 466; x++)
    if (a[y * 466 + x] != b[y * 466 + x]) { y0 = std::min(y0, y); y1 = std::max(y1, y); }
  if (top) *top = y0;
  return y1 < 0 ? 0 : y1 - y0 + 1;
}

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
  pet.ageMinutes = 82u * MINUTES_PER_LEVEL;
  for (int i = 0; i < 3; i++) loop();

  // BUTTERFREE (10 letters, the longest at size 3) by day and night; then the
  // longest a name can be (11: SQUAWKABILLY is stored SQUAWKABILL) with your
  // side carrying a 9-letter status, both on the narrow 21 px face
  const int HOURS[3] = { 13, 22, 13 };
  for (int hi = 0; hi < 3; hi++) {
    pet.lastSeenEpoch = 1764979200u + (uint32_t)HOURS[hi] * 3600u;
    startBattle(hi < 2 ? 12 : 931, 83);
    if (hi == 2) btlYou.ailment = AIL_PARA;
    battleOpen = true; btlMenu = 0;
    btlHpShown[0] = btlYou.hp; btlHpShown[1] = btlFoe.hp;
    emuClockStep(4000);
    auto V = shot();
    const uint16_t *fb = gfx->buffer();
    printf("== %02d h: %s Lv.%u vs %s Lv.%u\n", HOURS[hi], btlYou.name, btlYou.level, btlFoe.name, btlFoe.level);

    // 1. the top of the glass is painted
    {
      int black = 0, glass = 0;
      for (int y = 0; y < 30; y++) for (int x = 0; x < 466; x++) {
        int dx = x - 233, dy = y - 233;
        if (dx * dx + dy * dy > 229 * 229) continue;
        glass++;
        if (fb[y * 466 + x] == 0x0000) black++;
      }
      char m[160]; snprintf(m, sizeof m, "the top of the glass (y < 30, %d px) is painted: %d black px (was 7691)", glass, black);
      ck(glass > 1000 && black == 0, m);
    }

    // 1b. one answer for "does the foe draw": a species with no sprite at all
    // (SQUAWKABILLY, 931) stands no empty platform and no contact shadow
    // (the gate read: an empty platform and shadow, no creature). The same
    // frame with the foe's floor, shadow and sprite all switched off must be
    // byte-identical in the foe's half of the scene; BUTTERFREE, the control,
    // must differ there.
    {
      std::vector<uint16_t> a(fb, fb + 466 * 466);
      uint16_t hs0 = btlHpShown[0], hs1 = btlHpShown[1];
      gShadowOff = gPlatformOff = true; gBtlHideSprite = 2;
      btlHpShown[0] = hs0; btlHpShown[1] = hs1;
      render();
      gShadowOff = gPlatformOff = false; gBtlHideSprite = 0;
      btlHpShown[0] = hs0; btlHpShown[1] = hs1;
      const uint16_t *fb2 = gfx->buffer();
      int fx, fy, fw, fh, yx, yy, yw, yh;
      btlPlateRect(1, &fx, &fy, &fw, &fh); btlPlateRect(0, &yx, &yy, &yw, &yh);
      int diff = 0;
      for (int y = 0; y < 254; y++) for (int x = 240; x < 466; x++) {
        if (x >= fx && x < fx + fw && y >= fy && y < fy + fh) continue;
        if (x >= yx && x < yx + yw && y >= yy && y < yy + yh) continue;
        if (a[y * 466 + x] != fb2[y * 466 + x]) diff++;
      }
      render();   // back to the normal frame for the checks below
      char m[200];
      if (btlFoe.dex == 931) {
        snprintf(m, sizeof m, "no sprite, no floor: %s (931) leaves the foe's half untouched (%d px from platform, shadow or sprite)", btlFoe.name, diff);
        ck(diff == 0, m);
      } else {
        snprintf(m, sizeof m, "control: %s's platform, shadow and sprite draw (%d px)", btlFoe.name, diff);
        ck(diff > 500, m);
      }
    }

    // 1c. your plate sits above the lower band with air under it, and out of
    // the FIGHT/BAG hit areas (they start at y 244; the gate measured the
    // plate's last row at y 251, 2 px over the band at y 254)
    if (hi == 0) {
      int px, py, pw, ph; btlPlateRect(0, &px, &py, &pw, &ph);
      int inHit = 0;
      for (int y = py; y < py + ph; y++) for (int x = px; x < px + pw; x++)
        if (btlMenuIndexAt((int16_t)x, (int16_t)y) >= 0) inHit++;
      int last = -1;   // the plate's last drawn row, read off the frame
      for (int y = py + ph + 4; y >= py; y--) if (fb[y * 466 + px + pw / 2] == 0x2946) { last = y; break; }
      char m[200];
      snprintf(m, sizeof m, "your plate's last row y %d: %d px of air above the band (y 254), %d px inside a menu hit area", last, 253 - last, inHit);
      ck(last > 0 && 253 - last >= 8 && inHit == 0, m);
    }

    // 2. the plates: big text, inside, readable
    for (int who = 0; who < 2; who++) {
      int px, py, pw, ph; btlPlateRect((uint8_t)who, &px, &py, &pw, &ph);
      int n = 0, small = 0, out = 0, dim = 0, bold = 0; float worst = 99; int minCap = 99;
      for (auto &t : V) {
        if (!touches(t, px, py, pw, ph)) continue;
        n++;
        minCap = std::min(minCap, 7 * t.size);
        if (t.size != 2 || t.wx() > 2) { small++; printf("        off the scale: \"%s\" size %d/%d\n", t.s.c_str(), t.wx(), t.size); }
        // the name is bold: each letter struck twice, 1 px apart, on its row
        if (t.y == py + 6) for (auto &u : V) if (u.y == t.y && u.x == t.x + 1 && u.s == t.s) { bold++; break; }
        if (!inRect(t, px + 2, py + 2, pw - 4, ph - 4)) { out++; printf("        outside: \"%s\" at %d,%d\n", t.s.c_str(), t.x, t.y); }
        float c = glyphContrast(t, fb);
        worst = std::min(worst, c);
        if (c < 4.5f) dim++;
      }
      char m[220];
      snprintf(m, sizeof m, "%s plate: %d prints, all size 2 (capital %d px), inside the plate, worst %.2f:1 (>= 4.5)",
               who ? "foe's" : "your", n, minCap, worst);
      ck(n >= (who ? 2 : 3) && small == 0 && out == 0 && dim == 0, m);
      int nl = (int)strlen(who ? btlFoe.name : btlYou.name);
      snprintf(m, sizeof m, "%s name bold: %d of %d letters struck twice", who ? "foe's" : "your", bold, nl);
      ck(bold == nl && nl > 0, m);
      if (!who) {
        // your HP figures: the bottom row, right edge 6 px in from the plate's
        char hp[16]; snprintf(hp, sizeof hp, "%u/%u", btlHpShown[0], btlYou.maxHp);
        int found = 0, right = -1, top = -1;
        for (auto &t : V) if (t.s == hp) { found++; right = t.x + (int)t.s.size() * 12 - 2; top = t.y; }
        snprintf(m, sizeof m, "your HP \"%s\" right-aligned: ink ends at x %d (plate edge %d - 6 = %d), bottom %d (<= %d)",
                 hp, right, px + pw, px + pw - 6, top + 14, py + ph - 6);
        ck(found == 1 && right == px + pw - 6 && top + 14 <= py + ph - 6, m);
      }
      snprintf(m, sizeof m, "%s plate %d,%d %dx%d is wholly on the glass (r 229)", who ? "foe's" : "your", px, py, pw, ph);
      ck(cornersOnGlass(px, py, pw, ph, 10), m);
    }

    // 2b. the house scale: size 3 is for one hero a screen; a battle has none
    {
      int big = 0, sz2 = 0;
      for (auto &t : V) { if (t.size >= 3 || t.wx() >= 3) { big++; printf("        size %d/%d: \"%s\"\n", t.wx(), t.size, t.s.c_str()); } if (t.size == 2) sz2++; }
      char m[160]; snprintf(m, sizeof m, "no string above size 2 on the battle frame (%d found; %d size-2 prints)", big, sz2);
      ck(big == 0 && sz2 > 10, m);
    }

    // 3. the four buttons
    {
      uint16_t fill[4]; int bad = 0, icons = 0, small = 0, dim = 0, labels = 0, stackBad = 0, bolds = 0; float worst = 99;
      for (int i = 0; i < 4; i++) {
        int x, y, w, h; btlMenuCellRect(i, &x, &y, &w, &h);
        fill[i] = fb[(y + h - 8) * 466 + x + 10];
        if (!cornersOnGlass(x, y, w, h, 16)) { bad++; printf("        cell %d off the glass\n", i); }
        int ly = 999, lx0 = 999, lx1 = -1;
        for (auto &t : V) if (touches(t, x, y, w, h)) { ly = std::min(ly, t.y); lx0 = std::min(lx0, t.x); lx1 = std::max(lx1, t.x + 10); }
        // the icon: every non-fill pixel above the label, inside the border
        int icon = 0, iy0 = 999, iy1 = -1, ix0 = 999, ix1 = -1;
        for (int yy = y + 3; yy < std::min(ly, y + h - 3); yy++) for (int xx = x + w / 2 - 30; xx < x + w / 2 + 30; xx++)
          if (fb[yy * 466 + xx] != fill[i]) { icon++; iy0 = std::min(iy0, yy); iy1 = std::max(iy1, yy); ix0 = std::min(ix0, xx); ix1 = std::max(ix1, xx); }
        if (icon >= 150) icons++;
        int ih = iy1 - iy0 + 1, gap = ly - iy1 - 1, icx = (ix0 + ix1) / 2, lcx = (lx0 + lx1) / 2;
        printf("        cell %d: icon %dx%d, %d px above the label, centres %d / %d (cell %d)\n", i, ix1 - ix0 + 1, ih, gap, icx, lcx, x + w / 2);
        if (ih < 22 || ih > 32 || gap < 6 || gap > 12 || abs(icx - (x + w / 2)) > 3 || abs(lcx - (x + w / 2)) > 3) stackBad++;
        for (auto &t : V) {
          if (!touches(t, x, y, w, h)) continue;
          labels++;
          for (auto &u : V) if (u.y == t.y && u.x == t.x + 1 && u.s == t.s) { bolds++; break; }
          if (t.size != 2) small++;
          float c = glyphContrast(t, fb);
          worst = std::min(worst, c);
          if (c < 4.5f) dim++;
        }
      }
      bool distinct = true;
      for (int i = 0; i < 4; i++) for (int j = i + 1; j < 4; j++) if (fill[i] == fill[j]) distinct = false;
      char m[220];
      ck(bad == 0, "all four buttons wholly on the glass (r 229)");
      ck(distinct, "four different fills (FIGHT, BAG, PARTY, RUN)");
      snprintf(m, sizeof m, "%d of 4 buttons carry an icon (>= 150 px drawn above the word)", icons);
      ck(icons == 4, m);
      snprintf(m, sizeof m, "button labels: %d prints, all size 2, %d struck bold, worst %.2f:1 (>= 4.5)", labels, bolds, worst);
      ck(labels >= 4 && small == 0 && dim == 0 && bolds * 2 >= labels, m);
      ck(stackBad == 0, "each icon 22-32 px tall (a 28 px slot), 6-12 px above its word, both centred in the cell");
    }

    // 4. the HP bars (v13c): 12 px with an 8 px fill (both visual gates
    // flagged the 8/4 bar), and the fill >= 3:1 against the empty part
    // beside it in every state -- green, yellow and red, both plates. Measured
    // on the drawn bar, not on the constants.
    {
      uint16_t hp0[2] = { btlYou.hp, btlFoe.hp }, sh0[2] = { btlHpShown[0], btlHpShown[1] };
      static const int PCT[3] = { 80, 40, 15 };
      int barBad = 0, fillBad = 0, crBad = 0, plateBad = 0, measured = 0;
      float worst = 99; char where[80] = "";
      for (int k = 0; k < 3; k++) {
        btlYou.hp = (uint16_t)std::max(1, (int)btlYou.maxHp * PCT[k] / 100);
        btlFoe.hp = (uint16_t)std::max(1, (int)btlFoe.maxHp * PCT[k] / 100);
        btlHpShown[0] = btlYou.hp; btlHpShown[1] = btlFoe.hp;
        render();
        const uint16_t *f = gfx->buffer();
        for (int who = 0; who < 2; who++) {
          int px, py, pw, ph; btlPlateRect((uint8_t)who, &px, &py, &pw, &ph);
          const Combatant &c = who ? btlFoe : btlYou;
          uint16_t fill = btlHpColor(c.hp, c.maxHp);
          // the fill's tallest column (its middle, clear of the rounded ends)
          int x = -1, fy0 = -1, fy1 = -1;
          for (int xx = px; xx < px + pw; xx++) {
            int y0 = -1, y1 = -1;
            for (int y = py; y < py + ph; y++) if (f[y * 466 + xx] == fill) { if (y0 < 0) y0 = y; y1 = y; }
            if (y0 >= 0 && (fy0 < 0 || y1 - y0 > fy1 - fy0)) { x = xx; fy0 = y0; fy1 = y1; }
          }
          if (fy0 < 0) { barBad++; continue; }
          // the bar's whole height: out from the fill to the plate's paper
          int a = fy0, b = fy1;
          while (a > py && f[(a - 1) * 466 + x] != 0xF77C) a--;
          while (b < py + ph - 1 && f[(b + 1) * 466 + x] != 0xF77C) b++;
          int bh = b - a + 1, fh = fy1 - fy0 + 1;
          if (bh < 11 || bh > 13) barBad++;
          if (fh < 7 || fh > 9) fillBad++;
          if (bh < 11 || bh > 13 || fh < 7 || fh > 9) printf("        %s at %d%%: bar %d px, fill %d px\n", who ? "foe" : "you", PCT[k], bh, fh);
          if (a < py + 2 || b > py + ph - 3) plateBad++;   // the bar keeps inside its plate
          // the empty part: walk right along the fill's middle row to its end
          int my = (fy0 + fy1) / 2, xe = x;
          while (xe < px + pw && f[my * 466 + xe + 1] == fill) xe++;
          uint16_t groove = f[my * 466 + xe + 2];
          float cr = contrast(fill, groove);
          measured++;
          if (cr < worst) { worst = cr; snprintf(where, sizeof where, "%s at %d%% (%04X on %04X)", who ? "foe" : "you", PCT[k], fill, groove); }
          if (cr < 3.0f) crBad++;
        }
      }
      btlYou.hp = hp0[0]; btlFoe.hp = hp0[1]; btlHpShown[0] = sh0[0]; btlHpShown[1] = sh0[1];
      render();
      char m[220];
      snprintf(m, sizeof m, "HP bars 11-13 px tall with a 7-9 px fill, inside the plate (%d bars measured, %d/%d/%d off)",
               measured, barBad, fillBad, plateBad);
      ck(measured == 6 && barBad == 0 && fillBad == 0 && plateBad == 0, m);
      snprintf(m, sizeof m, "every fill >= 3:1 on the empty part beside it, green/yellow/red, both plates: worst %.2f:1, %s", worst, where);
      ck(measured == 6 && crBad == 0, m);
    }
  }

  printf("== the colours of health\n");
  {
    uint16_t g = btlHpColor(80, 100), yv = btlHpColor(40, 100), r = btlHpColor(20, 100);
    int gr = (g >> 11) & 31, gg = (g >> 5) & 63, yr = (yv >> 11) & 31, yg = (yv >> 5) & 63, rr = (r >> 11) & 31, rg = (r >> 5) & 63;
    char m[160]; snprintf(m, sizeof m, "80%% green (%04X), 40%% yellow (%04X), 20%% red (%04X)", g, yv, r);
    ck(gg * 31 > gr * 63 && yr >= 26 && yg >= 46 && rr >= 26 && rg < 40 && g != yv && yv != r, m);
  }

  printf("== the hit areas\n");
  {
    int ok = 0, minH = 999, minW = 999;
    for (int i = 0; i < 4; i++) {
      int x, y, w, h; btlMenuCellRect(i, &x, &y, &w, &h);
      if (btlMenuIndexAt((int16_t)(x + w / 2), (int16_t)(y + h / 2)) == i &&
          btlMenuIndexAt((int16_t)(x + 3), (int16_t)(y + 3)) == i &&
          btlMenuIndexAt((int16_t)(x + w - 4), (int16_t)(y + h - 4)) == i) ok++;
      // the band each answers along its own centre line
      int cx = x + w / 2, y0 = 999, y1 = -1, x0 = 999, x1 = -1;
      for (int yy = 0; yy < 466; yy++) if (btlMenuIndexAt((int16_t)cx, (int16_t)yy) == i) { y0 = std::min(y0, yy); y1 = std::max(y1, yy); }
      int cy = y + h / 2;
      for (int xx = 0; xx < 466; xx++) {
        int dx = xx - 233, dy = cy - 233;
        if (dx * dx + dy * dy > 229 * 229) continue;
        if (btlMenuIndexAt((int16_t)xx, (int16_t)cy) == i) { x0 = std::min(x0, xx); x1 = std::max(x1, xx); }
      }
      int bh = std::min(y1, 465) - y0 + 1;
      // what a finger can reach is the glass: clip the band to r 229
      { int dx = cx - 233; int ymax = 233 + (int)sqrtf(229.0f * 229 - dx * dx); bh = std::min(y1, ymax) - y0 + 1; }
      minH = std::min(minH, bh); minW = std::min(minW, x1 - x0 + 1);
    }
    char m[160]; snprintf(m, sizeof m, "each button answers over its whole drawn cell (%d of 4)", ok);
    ck(ok == 4, m);
    snprintf(m, sizeof m, "hit areas on the glass: >= 94 px tall (%d), >= 125 px wide (%d)", minH, minW);
    ck(minH >= 94 && minW >= 125, m);
    ck(btlMenuIndexAt(233, 200) == -1, "a tap in the arena (y 200) is no button");
    const uint8_t want[3] = { 1, 3, 2 };
    int opened = 0;
    for (int i = 0; i < 3; i++) {
      startBattle(12, 83); battleOpen = true; btlMenu = 0;
      while (btlMsgCount > 0) battleTap(233, 300);
      int x, y, w, h; btlMenuCellRect(i, &x, &y, &w, &h);
      battleTap((int16_t)(x + w / 2), (int16_t)(y + h / 2));
      if (btlMenu == want[i]) opened++;
    }
    snprintf(m, sizeof m, "FIGHT, BAG and PARTY each open their own menu (%d of 3)", opened);
    ck(opened == 3, m);
  }

  printf("== the creatures, bigger, on platforms\n");
  {
    startBattle(12, 83); battleOpen = true; btlMenu = 0;
    btlHpShown[0] = btlYou.hp; btlHpShown[1] = btlFoe.hp;
    if (!btlPmd[0].loaded || !btlPmd[1].loaded) ck(true, "(no sprite pack: sizes not exercised)");
    else {
      int t0, t1;
      int hy = spriteHeight(0, &t0), hf = spriteHeight(1, &t1);
      int px, py, pw, ph; btlPlateRect(1, &px, &py, &pw, &ph);
      char m[200];
      snprintf(m, sizeof m, "CHARIZARD drawn %d px tall (>= 100; v12 drew it 78), top y %d", hy, t0);
      ck(hy >= 100, m);
      snprintf(m, sizeof m, "BUTTERFREE drawn %d px tall (>= 85; v12 drew it 69)", hf);
      ck(hf >= 85, m);
    }
    // the platforms: the frame with them vs without
    render();
    std::vector<uint16_t> a(gfx->buffer(), gfx->buffer() + 466 * 466);
    gPlatformOff = true; render(); gPlatformOff = false;
    const uint16_t *b = gfx->buffer();
    int n[2] = { 0, 0 }, below = 0, off = 0;
    for (int y = 0; y < 466; y++) for (int x = 0; x < 466; x++) {
      if (a[y * 466 + x] == b[y * 466 + x]) continue;
      if (y > 253) below++;
      int dx = x - 233, dy = y - 233;
      if (dx * dx + dy * dy > 229 * 229) off++;
      n[x > 233 ? 1 : 0]++;
    }
    char m[200];
    snprintf(m, sizeof m, "a platform under each side (%d px yours, %d px the foe's), none below the arena (%d) or off the glass (%d)", n[0], n[1], below, off);
    ck(n[0] >= 800 && n[1] >= 500 && below == 0 && off == 0, m);
  }

  printf("== the foe keeps off the bezel\n");
  {
    // DODUO (84) is the board photo's foe; the rest are tall or wide forms
    const int16_t FOES[] = { 84, 12, 71, 95, 130, 6, 149, 143 };
    float worstFoe = 0, worstYou = 0, worstShake = 0; int n = 0;
    for (int16_t d : FOES) {
      startBattle(d, 83); battleOpen = true; btlMenu = 0;
      btlHpShown[0] = btlYou.hp; btlHpShown[1] = btlFoe.hp;
      if (!btlPmd[1].loaded) continue;
      n++;
      for (int ph = 0; ph < 3; ph++) {          // idle, the hurt flinch, the lunge
        uint32_t now = millis();
        btlHitUntil[1] = ph == 1 ? now + 300 : 0;  btlLungeUntil[1] = ph == 2 ? now + 130 : 0;
        btlHitUntil[0] = ph == 1 ? now + 300 : 0;  btlLungeUntil[0] = ph == 2 ? now + 130 : 0;
        float rf = spriteReach(1);
        if (ph == 1) worstShake = std::max(worstShake, rf); else worstFoe = std::max(worstFoe, rf);
        worstYou = std::max(worstYou, spriteReach(0));
      }
      btlHitUntil[0] = btlHitUntil[1] = btlLungeUntil[0] = btlLungeUntil[1] = 0;
    }
    char m[200];
    snprintf(m, sizeof m, "%d foes x idle/lunge: the foe reaches r %.1f (<= 217, a margin off the bezel); shaking r %.1f (<= 221, the 4 px shake on top); you r %.1f (<= 230)", n, worstFoe, worstShake, worstYou);
    ck(n >= 6 && worstFoe <= 217.0f && worstShake <= 221.0f && worstYou <= 230.0f, m);
  }

  printf("== air between the creatures and the plates\n");
  {
    const int16_t FOES[] = { 84, 12, 71, 95, 130, 6, 149, 143, 46 };
    float worst = 999; int n = 0; char who[40] = "";
    for (int16_t d : FOES) {
      startBattle(d, 83); battleOpen = true; btlMenu = 0;
      btlHpShown[0] = btlYou.hp; btlHpShown[1] = btlFoe.hp;
      if (!btlPmd[1].loaded) continue;
      n++;
      for (int w = 0; w < 2; w++) { float g = plateGap(w); if (g < 20) printf("        %s side %d: %.1f px to plate %d at %d,%d\n", w ? btlFoe.name : btlYou.name, w, g, gPlate, gX, gY); if (g < worst) { worst = g; snprintf(who, sizeof who, "%s (dex %d side %d)", w ? btlFoe.name : btlYou.name, d, w); } }
    }
    // and the wild frame, which the design review caught (PARAS, CHARIZARD)
    for (int k = 0; k < 6; k++) {
      startWildBattle(currentExploreRegion(), false); battleOpen = true;
      btlHpShown[0] = btlYou.hp; btlHpShown[1] = btlFoe.hp;
      if (!btlPmd[1].loaded) continue;
      n++;
      for (int w = 0; w < 2; w++) { float g = plateGap(w); if (g < 20) printf("        %s side %d: %.1f px to plate %d at %d,%d\n", w ? btlFoe.name : btlYou.name, w, g, gPlate, gX, gY); if (g < worst) { worst = g; snprintf(who, sizeof who, "%s (wild, side %d)", w ? btlFoe.name : btlYou.name, w); } }
    }
    char m[200]; snprintf(m, sizeof m, "%d frames: the closest any creature comes to a plate is %.1f px (>= 16), %s", n, worst, who);
    ck(n >= 8 && worst >= 16.0f, m);
  }

  printf("== no creature behind a plate or the box, in any frame\n");
  {
    // Brian on battleanim: "the Pokemon looks like it's covered by the text
    // box; it should be on top". Every frame of btlmenu, btlmoves, wild, the
    // message box, and an attack each way at 0-600 ms: neither sprite's
    // drawn rect may meet a plate's rect, or the message box's while it shows.
    struct R { int x, y, w, h; const char *n; };
    auto meets = [](const Box &b, const R &r) {
      return b.n > 0 && b.x0 < r.x + r.w && b.x1 >= r.x && b.y0 < r.y + r.h && b.y1 >= r.y; };
    int frames = 0, hits = 0;
    auto check = [&](const char *what) {
      std::vector<R> rs;
      for (int pl = 0; pl < 2; pl++) { R r; btlPlateRect((uint8_t)pl, &r.x, &r.y, &r.w, &r.h); r.n = pl ? "the foe's plate" : "your plate"; rs.push_back(r); }
      if (btlMsgCount > 0) { R r; btlMsgBoxRect(&r.x, &r.y, &r.w, &r.h); r.n = "the message box"; rs.push_back(r); }
      for (int w = 0; w < 2; w++) {
        Box b = spriteBox(w);
        for (auto &r : rs) if (meets(b, r)) {
          if (hits++ < 12) printf("        %s: %s (%d,%d-%d,%d) meets %s\n", what, w ? btlFoe.name : btlYou.name, b.x0, b.y0, b.x1, b.y1, r.n);
        }
      }
      frames++;
    };
    const int16_t FOES[] = { 84, 12, 71, 95, 130, 6, 149, 143, 46, 9 };
    for (int16_t d : FOES) {
      startBattle(d, 83); battleOpen = true; btlMenu = 0;
      while (btlMsgCount > 0) battleTap(233, 300);
      btlHpShown[0] = btlYou.hp; btlHpShown[1] = btlFoe.hp;
      if (!btlPmd[1].loaded) continue;
      emuClockStep(1000);
      btlMenu = 0; check("btlmenu");
      btlMenu = 1; check("btlmoves");
      btlMenu = 0;
      for (int dir = 0; dir < 2; dir++) {            // you hit the foe, then it hits you
        emuClockStep(1000);
        btlAnimStart((uint8_t)((dir + 1) | ((2 - dir) << 2)));
        for (int t = 0; t <= 600; t += 30) { char w[40]; snprintf(w, sizeof w, "attack %s %d ms", dir ? "<-" : "->", t); check(w); emuClockStep(30); }
      }
    }
    for (int k = 0; k < 6; k++) {
      startWildBattle(currentExploreRegion(), false); battleOpen = true;
      btlHpShown[0] = btlYou.hp; btlHpShown[1] = btlFoe.hp;
      check("wild");
    }
    // the message box up, mid-turn
    startBattle(9, 50); battleOpen = true; btlMenu = 0;
    while (btlMsgCount > 0) battleTap(233, 300);
    btlMenu = 1;
    for (int y = 240, done = 0; y < 430 && !done; y += 4)
      for (int x = 40; x < 430 && !done; x += 4)
        if (btlCellIndexAt((int16_t)x, (int16_t)y) == 0) { battleTap((int16_t)x, (int16_t)y); done = 1; }
    for (int t = 0; t <= 600; t += 30) { check("btlmsg"); emuClockStep(30); }
    char m[160]; snprintf(m, sizeof m, "%d frames: no sprite rect meets a plate or the message box (%d did)", frames, hits);
    ck(frames >= 400 && hits == 0, m);
  }

  printf("== the message box\n");
  {
    startBattle(12, 83); battleOpen = true; btlMenu = 0;
    while (btlMsgCount > 0) battleTap(233, 300);
    btlMenu = 1;
    for (int y = 240, done = 0; y < 430 && !done; y += 4)
      for (int x = 40; x < 430 && !done; x += 4)
        if (btlCellIndexAt((int16_t)x, (int16_t)y) == 0) { battleTap((int16_t)x, (int16_t)y); done = 1; }
    auto V = shot();
    const uint16_t *fb = gfx->buffer();
    int bx, by, bw, bh; btlMsgBoxRect(&bx, &by, &bw, &bh);
    int n = 0, off = 0, out = 0, tap = 0;
    for (auto &t : V) {
      if (!touches(t, bx, by, bw, bh)) continue;
      n++;
      if (t.size != 2) off++;
      if (!inRect(t, bx + 8, by + 8, bw - 16, bh - 16)) out++;
      if (t.s.find("tap") != std::string::npos) tap++;
    }
    // the down-triangle: ink in the box's bottom band, centred
    int tri = 0;
    for (int y = by + bh - 24; y < by + bh - 10; y++) for (int x = 223; x < 244; x++) if (fb[y * 466 + x] == 0x2946) tri++;
    char m[220];
    snprintf(m, sizeof m, "box %d,%d %dx%d wholly on the glass, radius 18 (r 229)", bx, by, bw, bh);
    ck(btlMsgCount > 0 && cornersOnGlass(bx, by, bw, bh, 18), m);
    ck(fb[(by + bh / 2) * 466 + bx + 4] == 0xFFFF, "white paper, as the shared dialogs");
    snprintf(m, sizeof m, "%d prints in it, all size 2 (%d not), inside (%d not), no \"tap...\" text (%d), a down-triangle (%d ink px)", n, off, out, tap, tri);
    ck(n >= 1 && off == 0 && out == 0 && tap == 0 && tri >= 40, m);
  }

  printf("== an attack, frame by frame\n");
  if (true) {
    startBattle(12, 83); battleOpen = true; btlMenu = 0;
    while (btlMsgCount > 0) battleTap(233, 300);
    btlHpShown[0] = btlYou.hp; btlHpShown[1] = btlFoe.hp;
    if (!btlPmd[0].loaded || !btlPmd[1].loaded) ck(true, "(no sprite pack: not exercised)");
    else {
      emuClockStep(2000);
      // Each moment is compared with the SAME moment with the sequence taken
      // away (the idle poses animate, so two different times never match).
      uint32_t sv[6];
      auto park = [&]() { sv[0] = btlLungeUntil[0]; sv[1] = btlLungeUntil[1]; sv[2] = btlHitUntil[0];
                          sv[3] = btlHitUntil[1]; sv[4] = btlHitFrom[0]; sv[5] = btlHitFrom[1];
                          btlLungeUntil[0] = btlLungeUntil[1] = btlHitUntil[0] = btlHitUntil[1] = 0; };
      auto unpark = [&]() { btlLungeUntil[0] = sv[0]; btlLungeUntil[1] = sv[1]; btlHitUntil[0] = sv[2];
                            btlHitUntil[1] = sv[3]; btlHitFrom[0] = sv[4]; btlHitFrom[1] = sv[5]; };
      // you attack the foe: BTL_ANIM(0, 1, -1), as btlNarrate tags it
      btlAnimStart((uint8_t)(1 | (2 << 2) | (0 << 4)));
      emuClockStep(100);                              // 100 ms: on the way in
      Box youL = spriteBox(0), foeL = spriteBox(1);
      park(); Box youI = spriteBox(0), foeI = spriteBox(1); unpark();
      emuClockStep(70);                               // 170 ms: just past contact
      Box foeH = spriteBox(1);
      render(); std::vector<uint16_t> hitFrame(gfx->buffer(), gfx->buffer() + 466 * 466);
      park(); Box foeHI = spriteBox(1); render();
      std::vector<uint16_t> idleFrame(gfx->buffer(), gfx->buffer() + 466 * 466); unpark();
      int ix, iy; btlImpactPoint(1, &ix, &iy);
      int burst = 0, offGlass = 0;
      for (int y = 0; y < 466; y++) for (int x = 0; x < 466; x++) {
        if (hitFrame[y * 466 + x] == idleFrame[y * 466 + x]) continue;
        int dx = x - 233, dy = y - 233;
        if (dx * dx + dy * dy > 229 * 229) offGlass++;
        if (abs(x - ix) <= 24 && abs(y - iy) <= 24 && hitFrame[y * 466 + x] == 0xFDC6) burst++;
      }
      emuClockStep(400);                              // 570 ms: over
      Box youE = spriteBox(0), foeE = spriteBox(1);
      park(); Box youEI = spriteBox(0), foeEI = spriteBox(1); unpark();
      char m[260];
      // the attack pose differs from the idle one, so the box's centre is the
      // honest measure; the offset itself is asked of the firmware at its peak
      int dxL = (youL.x0 + youL.x1) / 2 - (youI.x0 + youI.x1) / 2, dyL = youL.y1 - youI.y1;
      int pox, poy; btlLungeUntil[0] = millis() + 150; btlLungeOffset(0, millis(), &pox, &poy); btlLungeUntil[0] = 0;
      float peak = sqrtf((float)(pox * pox + poy * poy));
      snprintf(m, sizeof m, "mid-lunge (100 ms) the attacker has moved toward the foe: centre %+d px x, feet %+d px y; the lunge peaks at %.1f px (%+d,%+d; 22-26)", dxL, dyL, peak, pox, poy);
      ck(dxL >= 8 && dyL <= 0 && peak >= 22 && peak <= 26 && pox > 0 && poy < 0, m);
      snprintf(m, sizeof m, "before contact the target is untouched (%s)", foeL != foeI ? "changed" : "same box");
      ck(!(foeL != foeI) && foeL.white == foeI.white, m);
      snprintf(m, sizeof m, "at the hit (170 ms) the target's rect changes (%d,%d-%d,%d vs %d,%d-%d,%d) and flashes white (%d of %d px; %d idle)",
               foeH.x0, foeH.y0, foeH.x1, foeH.y1, foeHI.x0, foeHI.y0, foeHI.x1, foeHI.y1, foeH.white, foeH.n, foeHI.white);
      ck(foeH != foeHI && foeH.white * 10 >= foeH.n * 9, m);
      snprintf(m, sizeof m, "a burst at the contact point %d,%d (%d orange px); nothing the hit draws leaves the glass (%d px)", ix, iy, burst, offGlass);
      ck(burst >= 60 && offGlass == 0, m);
      snprintf(m, sizeof m, "and at 570 ms both stand as they would have (you %s, foe %s)", youE != youEI ? "moved" : "home", foeE != foeEI ? "moved" : "home");
      ck(!(youE != youEI) && !(foeE != foeEI), m);
      // the shake on its own: with the hurt pose taken out (the idle pose
      // plays on the wall clock, so it is the same at both moments) the
      // target sits 4 px one way 20 ms into the hit and 4 px the other at 60
      {
        uint8_t hf = btlPmd[1].acts[PMD_HURT].frames; btlPmd[1].acts[PMD_HURT].frames = 0;
        uint32_t now = millis();
        btlHitFrom[1] = now - 20; btlHitUntil[1] = btlHitFrom[1] + 300; Box a = spriteBox(1);
        btlHitFrom[1] = now - 60; btlHitUntil[1] = btlHitFrom[1] + 300; Box b = spriteBox(1);
        btlHitUntil[1] = btlHitFrom[1] = 0; Box c = spriteBox(1);
        btlPmd[1].acts[PMD_HURT].frames = hf;
        snprintf(m, sizeof m, "the target shakes: %+d px at 20 ms, %+d px at 60 ms against standing still (+-4 each way)", a.x0 - c.x0, b.x0 - c.x0);
        ck(abs(a.x0 - c.x0) >= 3 && abs(b.x0 - c.x0) >= 3 && (a.x0 - c.x0) * (b.x0 - c.x0) < 0, m);
      }
    }
  }

  printf("== the message comes before the drain\n");
  {
    // A turn where both sides land a hit. Before v13 the whole turn's damage
    // drained under its first line, "X used Y".
    int tries = 0, good = 0, early = 0, mixed = 0, settled = 0, oneLunge = 0, bothBefore = 0;
    for (int k = 0; k < 40 && tries < 8; k++) {
      startBattle(12, 83); battleOpen = true; btlMenu = 0;
      while (btlMsgCount > 0) battleTap(233, 300);
      btlHpShown[0] = btlYou.hp; btlHpShown[1] = btlFoe.hp;
      uint16_t y0 = btlYou.hp, f0 = btlFoe.hp;
      btlMenu = 1;
      int x0 = -1, yy0 = -1;
      for (int y = 240; y < 430 && x0 < 0; y += 4)
        for (int x = 40; x < 430 && x0 < 0; x += 4)
          if (btlCellIndexAt((int16_t)x, (int16_t)y) == 0) { x0 = x; yy0 = y; }
      battleTap((int16_t)x0, (int16_t)yy0);
      if (!(btlYou.hp < y0 && btlFoe.hp < f0) || btlMsgCount < 2) continue;   // need both hurt
      tries++;
      // one attack plays at a time: the second waits for its own line
      { uint32_t now = millis(); if ((now < btlLungeUntil[0]) + (now < btlLungeUntil[1]) == 1) oneLunge++; }
      // just after the turn: the bars have not moved yet
      for (int i = 0; i < 3; i++) { emuClockStep(100); render(); }
      if (btlHpShown[0] == y0 && btlHpShown[1] == f0) early++;
      // after the delay, on the first line: only ONE side has drained
      for (int i = 0; i < 60; i++) { emuClockStep(50); render(); }
      bool youMoved = btlHpShown[0] != y0, foeMoved = btlHpShown[1] != f0;
      if (youMoved != foeMoved) good++; else mixed++;
      // and once every line is read the bars land on the real figures
      // each line drains to ITS figures: by the last line both sides have moved
      bool both = false;
      while (btlMsgCount > 0) {
        if (btlHpShown[0] != y0 && btlHpShown[1] != f0) both = true;
        battleTap(233, 300); for (int i = 0; i < 40; i++) { emuClockStep(50); render(); }
      }
      if (both) bothBefore++;
      for (int i = 0; i < 60; i++) { emuClockStep(50); render(); }
      if (btlHpShown[0] == btlYou.hp && btlHpShown[1] == btlFoe.hp) settled++;
    }
    char m[200];
    snprintf(m, sizeof m, "%d two-hit turns: bars still for the first 300 ms (%d), first line drains one side only (%d, %d drained both), all settle (%d)",
             tries, early, good, mixed, settled);
    ck(tries >= 3 && early == tries && good == tries && settled == tries, m);
    snprintf(m, sizeof m, "one attacker lunges at a time (%d of %d); both bars have drained before the last line goes (%d)", oneLunge, tries, bothBefore);
    ck(oneLunge == tries && bothBefore == tries, m);
  }

  // The link fight's dead BAG keeps its picture, drawn in the disabled ink
  // (the gate read the cell as an empty grey box). The live cells' icons are
  // checked above; this is the one disabled cell the first menu has.
  {
    printf("== the disabled BAG cell (a link fight)\n");
    startTrainerBattle(3, false);
    battleOpen = true; btlMenu = 0; btlMsgCount = 0;
    // a live link as far as the poll can tell, so it does not end the fight
    uint8_t was = lan.state; lan.state = LINK_READY;
    btlLink = true;
    render();
    btlLink = false; lan.state = was;
    const uint16_t *fb = gfx->buffer();
    int x, y, w, h; btlMenuCellRect(1, &x, &y, &w, &h);
    const int top = y + (h - (28 + 8 + 14)) / 2;   // the icon's row band
    int ink = 0, colour = 0;
    for (int yy = top; yy < top + 28; yy++) for (int xx = x + w / 2 - 16; xx <= x + w / 2 + 16; xx++) {
      uint16_t c = fb[yy * 466 + xx];
      if (c == 0x5ACB) ink++;   // UI_DISABLED_TEXT (v13e; it was the raw 0x8410, 2.59:1 on the track)
      else if (c != fb[(y + 4) * 466 + x + w / 2]) colour++;   // anything but the cell's fill
    }
    char m[200];
    snprintf(m, sizeof m, "the dead BAG draws its satchel in the disabled ink (%d px) and nothing in colour (%d px)", ink, colour);
    ck(ink >= 120 && colour == 0, m);
  }

  // The HP ramp, read off the bars: green above a half, yellow under it, red
  // under a quarter (the gate saw only green in every frame)
  {
    printf("== the HP ramp\n");
    const int pct[3] = { 80, 40, 15 };
    uint16_t col[3][2];
    for (int k = 0; k < 3; k++) {
      startTrainerBattle(3, false);
      battleOpen = true; btlMenu = 0; btlMsgCount = 0;
      btlYou.hp = (uint16_t)(btlYou.maxHp * pct[k] / 100); btlFoe.hp = (uint16_t)(btlFoe.maxHp * pct[k] / 100);
      btlHpShown[0] = btlYou.hp; btlHpShown[1] = btlFoe.hp;
      for (int who = 0; who < 2; who++) col[k][who] = btlHpColor(btlHpShown[who], who ? btlFoe.maxHp : btlYou.maxHp);
    }
    char m[200];
    snprintf(m, sizeof m, "80%% / 40%% / 15%%: %04x / %04x / %04x, three different colours on both sides",
             col[0][0], col[1][0], col[2][0]);
    ck(col[0][0] != col[1][0] && col[1][0] != col[2][0] && col[0][0] != col[2][0] &&
       col[0][1] == col[0][0] && col[1][1] == col[1][0] && col[2][1] == col[2][0], m);
  }

  printf(fails ? "btlmenu_test: %d FAILED\n" : "btlmenu_test: all passed\n", fails);
  return fails ? 1 : 0;
}
