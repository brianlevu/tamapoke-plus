// v12: the painted home scenes, and the bigger creature standing in them.
//
// The scenes are AI-painted pictures (tools/gen_home.py -> home.h), so no ink
// colour reads over all of them: the art lane measured the cream title at
// 1.1-2.3:1 and the care labels at 2.0-2.9:1 over the light scenes. The rule
// this test holds: every piece of text on the home screen gets >= 4.5:1
// against the pixels ACTUALLY BEHIND IT, in every scene -- measured from the
// rendered frame, glyph by glyph, not from colour constants.
//
// It also checks:
//   - the scene follows the clock (06-10 MORNING, 10-17 DAY, 17-20 SUNSET,
//     20-06 NIGHT, and NIGHT while asleep), and was really drawn (the frame
//     holds the decoded picture, not the old sky)
//   - with no scene to be had (gHomeOff) the drawn sky comes back
//   - the care arcs are opaque over the picture: filled part and track
//   - the creature is drawn at an integer scale >= 2, clearly the biggest
//     thing on the screen, inside the lane between the tabs and below the
//     title; the box inPetZone() uses matches the pixels it drew
//   - the per-frame render cost is recorded for HEALTH
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "dex.h"
#include "home.h"
#include "sdmon.h"
#include "species.h"
#include "inventory.h"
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
extern int8_t gHomeForce; extern bool gHomeOff;
int homeSceneShown(); int homeSceneFor(int h, bool night);
struct PetBox { int16_t x, y, w, h; };
extern PetBox gPetBox; extern bool gPetSkip;
bool inPetZone(int16_t x, int16_t y);
void uiCareArcProbe(int i, float f, int *x, int *y, uint16_t *fill, uint16_t *track);
void renderReport();
extern bool martOpen, exploreOpen, gShadowOff;
void startTrainerBattle(uint8_t idx, bool hard); extern uint8_t btlMenu; void battleTap(int16_t x, int16_t y); bool btlBackHit(int16_t x, int16_t y);

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }

static float lum(uint16_t c) {
  float ch[3] = { ((c >> 11) & 31) / 31.0f, ((c >> 5) & 63) / 63.0f, (c & 31) / 31.0f };
  for (float &v : ch) v = v <= 0.03928f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f);
  return 0.2126f * ch[0] + 0.7152f * ch[1] + 0.0722f * ch[2];
}
static float contrast(uint16_t a, uint16_t b) {
  float x = lum(a), y = lum(b);
  if (x < y) std::swap(x, y);
  return (x + 0.05f) / (y + 0.05f);
}

struct Txt { int size, x, y; unsigned col; std::string s; };
static const char *LOG = "scene_test.tlog";
static std::vector<Txt> shot() {
  remove(LOG);
  render();
  std::vector<Txt> out;
  FILE *f = fopen(LOG, "r");
  if (!f) return out;
  char line[512];
  while (fgets(line, sizeof line, f)) {
    Txt t; char buf[400] = {0}; int sx;
    if (sscanf(line, "%d\t%d\t%d\t%u\tw%d\t%399[^\n]", &t.size, &t.x, &t.y, &t.col, &sx, buf) == 6) continue;
    if (sscanf(line, "%d\t%d\t%d\t%u\t%399[^\n]", &t.size, &t.x, &t.y, &t.col, buf) == 5) { t.s = buf; out.push_back(t); }
  }
  fclose(f);
  return out;
}

// The worst contrast between a string's ink and any pixel inside its box that
// is not ink -- the background a reader actually sees around each glyph.
static int gWX, gWY; static uint16_t gWC;
static float worstText(const Txt &t, const uint16_t *fb) {
  float worst = 99;
  int w = (int)t.s.size() * 6 * t.size - t.size, h = 8 * t.size;
  for (int y = t.y; y < t.y + h; y++)
    for (int x = t.x; x < t.x + w; x++) {
      if (x < 0 || y < 0 || x >= 466 || y >= 466) continue;
      int dx = x - 233, dy = y - 233;
      if (dx * dx + dy * dy > 230 * 230) continue;    // off the glass
      uint16_t c = fb[y * 466 + x];
      if (c == t.col) continue;
      float k = contrast((uint16_t)t.col, c);
      if (k < worst) { worst = k; gWX = x; gWY = y; gWC = c; }
    }
  return worst;
}

static const char *SCN[] = { "MORNING", "DAY", "SUNSET", "NIGHT" };

// One home screen: every string's worst contrast, plus the arcs.
static void checkScreen(const char *what, int wantScene) {
  emuClockStep(4000);    // past the greeting, settled
  auto V = shot();
  const uint16_t *fb = gfx->buffer();
  char m[200];
  snprintf(m, sizeof m, "%s: the %s scene is the one drawn", what, wantScene >= 0 ? SCN[wantScene] : "(none)");
  ck(homeSceneShown() == wantScene, m);
  int n = 0, bad = 0; float worst = 99; std::string worstS;
  for (auto &t : V) {
    if (t.y >= 312) continue;        // the care panel below is opaque UI, not the scene
    float c = worstText(t, fb);
    n++;
    if (c < worst) { worst = c; worstS = t.s; }
    if (c < 4.5f) { bad++; printf("        %-14s at %d,%d size %d: %.2f:1 (ink %04X, worst pixel %04X at %d,%d)\n", t.s.c_str(), t.x, t.y, t.size, c, t.col, gWC, gWX, gWY); }
  }
  snprintf(m, sizeof m, "%s: %d strings over the scene, worst %.2f:1 (\"%s\"), all >= 4.5:1", what, n, worst, worstS.c_str());
  // v13e: 7 -- the two side-tab labels (PARTY, WILD) over the scene went with nav B
  ck(n >= 7 && bad == 0, m);
  // the arcs: drawn opaque over the picture, filled part and empty track
  int arcsOk = 0;
  for (int i = 0; i < 4; i++) {
    int x, y; uint16_t fill, track;
    uiCareArcProbe(i, 0.10f, &x, &y, &fill, &track);
    bool f1 = fb[y * 466 + x] == fill;
    uiCareArcProbe(i, 0.97f, &x, &y, &fill, &track);
    bool t1 = fb[y * 466 + x] == track;
    if (f1 && t1 && contrast(fill, track) >= 1.5f) arcsOk++;
  }
  snprintf(m, sizeof m, "%s: all 4 care arcs opaque over the scene (fill and track)", what);
  ck(arcsOk == 4, m);
}

static void setHour(int h) { pet.lastSeenEpoch = 1764979200u + (uint32_t)h * 3600u; }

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
  for (int i = 0; i < 3; i++) loop();          // stream the sprite in, as the board does
  { extern PmdMon pmd; ck(pmd.loaded, "the creature's PMD sprite is loaded (not the fallback map)"); }

  printf("== the scene follows the clock\n");
  {
    int want[24];
    for (int h = 0; h < 24; h++) want[h] = h < 6 ? HOME_NIGHT : h < 10 ? HOME_MORNING : h < 17 ? HOME_DAY : h < 20 ? HOME_SUNSET : HOME_NIGHT;
    int ok = 0;
    for (int h = 0; h < 24; h++) ok += homeSceneFor(h, false) == want[h];
    ck(ok == 24, "homeSceneFor: 06-10 MORNING, 10-17 DAY, 17-20 SUNSET, 20-06 NIGHT, all 24 hours");
    ck(homeSceneFor(13, true) == HOME_NIGHT, "asleep at 13 h it is NIGHT, matching the night ink");
    ck(HOME_COUNT == 4, "home.h carries four scenes");
  }

  printf("== every scene with the UI over it\n");
  // stats high, then the same with every label in its LOW red, so both inks are measured
  const int HOURS[4] = { 8, 13, 18, 22 };
  for (int low = 0; low < 2; low++)
    for (int s = 0; s < 4; s++) {
      setHour(HOURS[s]);
      uint8_t v = low ? 10 : 80;
      pet.fullness = pet.joy = pet.energy = pet.hygiene = v;
      char what[60]; snprintf(what, sizeof what, "%s %02d h%s", SCN[s], HOURS[s], low ? " (stats low)" : "");
      checkScreen(what, s);
      if (!low) {
        // the picture really is in the frame: a sky pixel matches the decoded scene
        const HomeScene &sc = HOME_SCENES[s];
        (void)sc;
        uint16_t a = gfx->buffer()[150 * 466 + 120], b = gfx->buffer()[200 * 466 + 340];
        gHomeOff = true; render();
        uint16_t a2 = gfx->buffer()[150 * 466 + 120], b2 = gfx->buffer()[200 * 466 + 340];
        gHomeOff = false; render();
        char m[120]; snprintf(m, sizeof m, "%s: the frame differs from the drawn sky (the picture is there)", what);
        ck(a != a2 || b != b2, m);
      }
    }
  pet.fullness = pet.joy = pet.energy = pet.hygiene = 80;

  printf("== asleep in the afternoon: the NIGHT scene, Zz on its plate\n");
  setHour(13);
  pet.toggleLight();
  checkScreen("asleep 13 h", HOME_NIGHT);
  pet.toggleLight();

  printf("== no scene to be had: the drawn sky\n");
  gHomeOff = true;
  setHour(13);
  checkScreen("gHomeOff 13 h", -1);
  gHomeOff = false;

  printf("== the bigger creature\n");
  struct { int dex; const char *name; int minH; } MONS[] = {
    { 6, "CHARIZARD", 120 }, { 1026, "ELLO", 120 }, { 130, "GYARADOS (tall)", 120 },
    { 95, "ONIX (tall)", 110 }, { 143, "SNORLAX", 120 }, { 25, "PIKACHU", 100 },
  };
  setHour(13);
  for (auto &M : MONS) {
    if (M.dex > DEX_COUNT) continue;
    pet.dbgHatchAs(M.dex, false);
    while (pet.hasLearnOffer()) pet.declineLearn();
    for (int i = 0; i < 3; i++) loop();          // stream the sprite in
    emuClockStep(4000);
    gShadowOff = true;     // the box test measures the creature, not its shadow (tested below)
    render();
    std::vector<uint16_t> with(gfx->buffer(), gfx->buffer() + 466 * 466);
    PetBox box = gPetBox;
    gPetSkip = true; render(); gPetSkip = false;
    const uint16_t *without = gfx->buffer();
    gShadowOff = false;
    int x0 = 466, y0 = 466, x1 = -1, y1 = -1;
    for (int y = 0; y < 466; y++) for (int x = 0; x < 466; x++)
      if (with[y * 466 + x] != without[y * 466 + x]) {
        x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
      }
    char m[200];
    printf("    %-16s box %d,%d %dx%d  drawn %d..%d x %d..%d\n", M.name, box.x, box.y, box.w, box.h, x0, x1, y0, y1);
    snprintf(m, sizeof m, "%s: drawn pixels lie inside the box inPetZone() uses (+-2)", M.name);
    ck(x1 >= 0 && x0 >= box.x - 2 && x1 <= box.x + box.w + 2 && y0 >= box.y - 2 && y1 <= box.y + box.h + 2, m);
    snprintf(m, sizeof m, "%s: and fill it -- the petting box IS the drawn sprite, not padded", M.name);
    ck(x1 >= 0 && (x1 - x0 + 1) >= box.w - 2 && (y1 - y0 + 1) >= box.h - 2, m);
    snprintf(m, sizeof m, "%s: %d px tall, bigger than the 94 px tabs (>= %d)", M.name, y1 - y0 + 1, M.minH);
    ck(y1 - y0 + 1 >= M.minH, m);
    snprintf(m, sizeof m, "%s: inside the lane x 100..366, under the status line (y >= 112), on the ground (<= 312)", M.name);
    ck(x0 >= 100 && x1 <= 366 && y0 >= 112 && y1 <= 312, m);
    snprintf(m, sizeof m, "%s: a tap on it pets it, a tap 30 px clear of it does not", M.name);
    int cxp = box.x + box.w / 2, cyp = box.y + box.h / 2;
    bool outside = (box.y - 30 < 95) ? true : !inPetZone(cxp, box.y - 30);
    ck(inPetZone(cxp, cyp) && outside, m);
  }

  printf("== the contact shadow under the creature (v12c)\n");
  for (auto &M : MONS) {
    if (M.dex > DEX_COUNT) continue;
    pet.dbgHatchAs(M.dex, false);
    while (pet.hasLearnOffer()) pet.declineLearn();
    for (int i = 0; i < 3; i++) loop();
    emuClockStep(4000);
    gShadowOff = false; render();
    std::vector<uint16_t> on(gfx->buffer(), gfx->buffer() + 466 * 466);
    // the bare scene: no creature, no shadow
    gShadowOff = true; gPetSkip = true; render(); gPetSkip = false; gShadowOff = false;
    const uint16_t *off = gfx->buffer();
    auto blk = [](uint16_t p, int a) {
      int r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31;
      return (uint16_t)((((r * (16 - a)) >> 4) << 11) | (((g * (16 - a)) >> 4) << 5) | ((b * (16 - a)) >> 4));
    };
    // a shadow pixel is the scene pixel blended toward black by 1..6/16; anything
    // else that differs is the creature
    int n = 0, lighter = 0, outLane = 0, offGlass = 0, below = 0;
    for (int y = 0; y < 466; y++) for (int x = 0; x < 466; x++) {
      uint16_t a = on[y * 466 + x], b = off[y * 466 + x];
      if (a == b) continue;
      bool sh = false;
      for (int k = 1; k <= 6; k++) if (a == blk(b, k)) { sh = true; break; }
      if (!sh) continue;
      n++;
      if (lum(a) > lum(b) + 1e-6f) lighter++;
      if (x < 100 || x > 366) outLane++;
      int dx = x - 233, dy = y - 233;
      if (dx * dx + dy * dy > 229 * 229) offGlass++;
      if (y > 312) below++;
    }
    char m[200];
    snprintf(m, sizeof m, "%s: a shadow of %d px, only darkening, inside the lane, the glass and the ground (y <= 312)", M.name, n);
    ck(n >= 150 && lighter == 0 && outLane == 0 && offGlass == 0 && below == 0, m);
  }

  printf("== the egg\n");
  {
    pet.newEgg();
    while (!pet.isEgg()) pet.newEgg();
    emuClockStep(4000);
    render();
    PetBox box = gPetBox;
    printf("    egg box %d,%d %dx%d\n", box.x, box.y, box.w, box.h);
    ck(box.h >= 150 && box.y >= 112 && box.y + box.h <= 312, "the egg is >= 150 px tall, below the status line and on the ground");
    ck(inPetZone(box.x + box.w / 2, box.y + box.h / 2), "a tap on the egg lands in inPetZone()");
  }

  printf("== every drawScene() caller: every text glyph >= 4.5:1 against its 8 neighbours, at all 4 hours\n");
  {
    // MART and EXPLORE both draw the painted scene (renderMart, renderExplore);
    // the home screen and the egg do too. MART printed its wallet, rate and
    // step lines straight on the picture (1.09:1 at sunset, 1.28:1 at morning)
    // and nothing measured it. Here every string any of them prints is checked
    // glyph by glyph: each pixel of its ink against each of its 8 neighbours
    // that is not ink. Disabled (grey 0x8410) rows are dimmed on purpose.
    struct Scr { const char *name; void (*open)(); void (*close)(); bool egg; };
    static const Scr SC[] = {
      { "home",    [] {}, [] {}, false },
      { "egg",     [] {}, [] {}, true },
      { "explore", [] { exploreOpen = true; }, [] { exploreOpen = false; }, false },
      { "mart",    [] { pet.wallet = 12345; pet.stepsTotal = 87654; martOpen = true; }, [] { martOpen = false; }, false },
    };
    for (auto &sc : SC) {
      if (sc.egg) { pet.newEgg(); while (!pet.isEgg()) pet.newEgg(); }
      else { pet.dbgHatchAs(6, false); while (pet.hasLearnOffer()) pet.declineLearn(); for (int i = 0; i < 3; i++) loop(); }
      for (int hi = 0; hi < 4; hi++) {
        setHour(HOURS[hi]);
        sc.open();
        emuClockStep(4000);
        auto V = shot();
        const uint16_t *fb = gfx->buffer();
        int glyphs = 0, bad = 0, strs = 0; float worst = 99; std::string ws;
        for (auto &t : V) {
          if (t.col == 0x8410) continue;
          strs++;
          int w = (int)t.s.size() * 6 * t.size - t.size, h = 8 * t.size;
          float sw = 99;
          for (int y = t.y; y < t.y + h; y++) for (int x = t.x; x < t.x + w; x++) {
            if (x < 1 || y < 1 || x > 464 || y > 464 || fb[y * 466 + x] != t.col) continue;
            int dx0 = x - 233, dy0 = y - 233;
            if (dx0 * dx0 + dy0 * dy0 > 226 * 226) continue;
            glyphs++;
            for (int oy = -1; oy <= 1; oy++) for (int ox = -1; ox <= 1; ox++) {
              if (!ox && !oy) continue;
              uint16_t c = fb[(y + oy) * 466 + x + ox];
              if (c == t.col) continue;
              float k = contrast((uint16_t)t.col, c);
              if (k < sw) sw = k;
            }
          }
          if (sw < worst) { worst = sw; ws = t.s; }
          if (sw < 4.5f) { bad++; printf("        \"%s\" size %d at %d,%d: %.2f:1\n", t.s.c_str(), t.size, t.x, t.y, sw); }
        }
        char m[200];
        snprintf(m, sizeof m, "%s %02d h: %d strings, %d glyph pixels, worst %.2f:1 (\"%s\"), all >= 4.5:1", sc.name, HOURS[hi], strs, glyphs, worst, ws.c_str());
        ck(strs >= 2 && glyphs > 100 && bad == 0, m);
        sc.close();
      }
    }
    pet.dbgHatchAs(6, false);
    while (pet.hasLearnOffer()) pet.declineLearn();
    for (int i = 0; i < 3; i++) loop();
  }

  printf("== render cost (host CPU, not the board: the board reports its own on HEALTH)\n");
  {
    pet.dbgHatchAs(6, false);
    while (pet.hasLearnOffer()) pet.declineLearn();
    for (int i = 0; i < 3; i++) loop();
    unsetenv("TP_TEXTLOG");
    for (int s = 0; s < 5; s++) {
      if (s < 4) setHour(HOURS[s]); else gHomeOff = true;
      uint32_t t0 = micros();
      for (int i = 0; i < 50; i++) { emuClockStep(100); render(); }
      printf("    %-8s %u us a frame\n", s < 4 ? SCN[s] : "sky", (micros() - t0) / 50);
    }
    gHomeOff = false;
    for (int i = 0; i < 12; i++) { emuClockStep(100); loop(); }
    renderReport();
  }

  printf("== the battle move list leaves through the nav strip (v13f: the white pill is gone)\n");
  {
    pet.fullness = pet.joy = pet.energy = pet.hygiene = 80;
    startTrainerBattle(3, false); btlMenu = 1;
    emuClockStep(4000); render();
    const uint16_t *fb = gfx->buffer();
    char m[160];
    snprintf(m, sizeof m, "btlmoves: the strip's ink fills the bottom (px at y 450 = %04X)", fb[450 * 466 + 233]);
    ck(fb[450 * 466 + 233] == 0x2946, m);
    // a tap at y 397 is above the strip: not a BACK hit any more
    ck(!btlBackHit(233, 397) && !btlBackHit(233, 405), "a tap above the strip (y 397, 405) is NOT a BACK hit");
    ck(btlBackHit(233, 406) && btlBackHit(233, 420) && btlBackHit(130, 430) && btlBackHit(300, 440) && !btlBackHit(60, 440),
       "the strip's chord (y 406 down, on the glass) is the hit area");
    btlMenu = 1; battleTap(233, 420);
    ck(btlMenu == 0, "a tap on the strip leaves the move list");
  }

  printf("== disabled chips on the battle bag and switch lists keep readable text (v12f)\n");
  {
    // Cell 0 is disabled in both: on the switch list it is the creature already
    // out; in the bag it is a ball with no wild target. Inside the cell (6 px in,
    // clear of the outline) the old grey 0x8410 must be gone, and the new text
    // colour must be there; and it must read >= 4.5:1 on the dimmed fill.
    // the cell's rect from the sketch (v13c: the switch sheet has its own rows)
    int cx0 = 69, cy0 = 270, cw = 160, ch = 54;   // BTL_CELL_X(0), BTL_CELL_Y(0), BTL_CELL_W, BTL_CELL_H
    auto scan = [&](const char *what) {
      const uint16_t *fb = gfx->buffer();
      int old = 0, now = 0;
      for (int y = cy0 + 6; y < cy0 + ch - 6; y++)
        for (int x = cx0 + 6; x < cx0 + cw - 6; x++) {
          if (fb[y * 466 + x] == 0x8410) old++;
          if (fb[y * 466 + x] == UI_DISABLED_TEXT) now++;
        }
      char m[200];
      snprintf(m, sizeof m, "%s: disabled chip text is UI_DISABLED_TEXT (%d px), none of the old 0x8410 grey (%d px)", what, now, old);
      ck(now > 0 && old == 0, m);
      snprintf(m, sizeof m, "%s: it reads %.2f:1 on the dimmed fill (>= 4.5), against ink's %.2f:1 so it still looks disabled", what,
               (std::max(lum(UI_DISABLED_TEXT), lum(UI_TRACK)) + 0.05f) / (std::min(lum(UI_DISABLED_TEXT), lum(UI_TRACK)) + 0.05f),
               (std::max(lum(UI_INK), lum(UI_TRACK)) + 0.05f) / (std::min(lum(UI_INK), lum(UI_TRACK)) + 0.05f));
      float r = (std::max(lum(UI_DISABLED_TEXT), lum(UI_TRACK)) + 0.05f) / (std::min(lum(UI_DISABLED_TEXT), lum(UI_TRACK)) + 0.05f);
      float ri = (std::max(lum(UI_INK), lum(UI_TRACK)) + 0.05f) / (std::min(lum(UI_INK), lum(UI_TRACK)) + 0.05f);
      ck(r >= 4.5f && r < ri - 2.0f, m);
    };
    startTrainerBattle(3, false); btlMenu = 2;
    emuClockStep(4000); render();
    { void btlSwitchCellRect(int i, int *x, int *y, int *w, int *h); btlSwitchCellRect(0, &cx0, &cy0, &cw, &ch); }
    scan("btlswitch");
    // v13p: a gym fight leaves the Poke Balls off the bag's sheet, so there is
    // no disabled bag chip left to scan (v13k-v13o scanned the greyed ball).
    // The disabled word is still scanned below, on the link fight's BAG.
    bag.add(IT_POKEBALL);
    startTrainerBattle(3, false); btlMenu = 3;
    {
      int btlBagCellItem(int cell); uint8_t btlBagPages();
      extern uint8_t btlBagPage;
      int at = -1;
      for (uint8_t pg = 0; pg < btlBagPages() && at < 0; pg++) {
        btlBagPage = pg;
        for (int c = 0; c < 4; c++) if (btlBagCellItem(c) == IT_POKEBALL) { at = c; break; }
      }
      btlBagPage = 0;
      ck(at < 0, "btlbag: a gym fight's bag has no POKE BALL on it (v13p)");
    }
    // v13c merge: the battle menu's BAG is disabled in a link fight, and its
    // word took ello-fixes' UI_DISABLED_TEXT (the battle lane drew 0x8410).
    // Only the word's rows are scanned: the icon and the cell border are not
    // text (v13e: they use UI_DISABLED_TEXT too; no caller draws 0x8410 now).
    {
      extern bool btlLink, btlLinkHost; extern uint8_t btlMyAct; extern Link lan;
      void btlMenuCellRect(int i, int *x, int *y, int *w, int *h);
      startTrainerBattle(3, false); btlMenu = 0;
      uint8_t was = lan.state;
      btlLink = btlLinkHost = true; btlMyAct = 0; lan.state = LINK_READY;
      emuClockStep(4000); render();
      int x, y, w, h; btlMenuCellRect(1, &x, &y, &w, &h);
      cx0 = x + 14; cy0 = y + 39; cw = w - 28; ch = h - 39;   // the word: rows y+45..y+h-7, clear of the rounded border
      scan("link-fight BAG word");
      btlLink = btlLinkHost = false; lan.state = was;
    }
  }

  printf(fails ? "scene_test: %d FAILED\n" : "scene_test: all passed\n", fails);
  return fails ? 1 : 0;
}
