// v13r: every food reads as its own thing, without words.
//
// Brian (2026-12-16): "it wasn't clear it is food, and all the food looks
// similar". The cause: the red, blue and green foods were ONE 16 px map in
// three colours -- the same round berry, pixel for pixel -- and two of the
// four colours (#7cc4ea, #f08aa4) were under 2.5:1 on the white tile. Colour
// alone did not tell them apart, so this asks for BOTH:
//   - silhouette: any two foods' drawn shapes differ by >= 216 px (24 map
//     cells at 3x), at the best of every alignment within +-6 px
//   - hue: their dominant colours sit >= 30 degrees apart
// and each food's dominant colour is >= 3:1 against its own tile.
//
// Measured on the RENDERED frame with the food choice open (the care row's
// four tiles holding the foods), not on the maps: a test of the maps would
// only prove the transcription (CLAUDE.md, trap 3). The FEED tile itself
// (food choice closed) is held to the same contrast floor, and its shape
// must differ from the other three care tiles', so FEED is not "the other
// round blue thing" next to BATH.
//
// v13u: the FEED tile follows the care row's own style (Brian, 2026-12-16,
// on the v13r bowl: "look so much different to other icon"). Measured on the
// rendered frame, the set rules LIGHT, BATH and TRAIN all meet, and FEED must:
//   - ONE object: its largest 8-connected piece holds >= 85% of the glyph
//     (LIGHT 97%, BATH 93%, TRAIN 100%; the bowl was 47%)
//   - the same outline: >= 85% of its outer edge is the outline ink the other
//     three tiles use (LIGHT 89%, its two stars are bare; BATH, TRAIN 100%)
//   - few colours: <= 4 distinct colours besides the tile's white (the set
//     uses 2-3; the bowl used 11)
//   - one hue: >= 80% of its coloured (non-ink) pixels sit within 30 degrees
//     of its dominant hue (the set is 100%; the bowl 46%)
//   - the set's size: its long side spans 45..67% of the tile, the set's range
// Asleep, every care tile is drawn in ONE colour (drawMapTint), so only the
// silhouette is left. The berry must still be a berry there: one object with
// its shine cut out (an enclosed hole of >= 9 px), and still differ from the
// BATH bubbles by >= 216 px. (v13r-b2 asked the bowl for >= 4 pieces; one
// object cannot, so the shine hole is what keeps it from a plain disc.)
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <vector>
#include <map>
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
extern uint32_t feedMenuUntil;
struct Btn { int16_t cx, cy; const char *const *icon; };
extern Btn buttons[4];

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }

static const int HALF = 36, T = 2 * HALF, INSET = 3, SHIFT = 6;
static const int MIN_XOR_PX = 216;     // 24 cells of the 16 px map at 3x
static const float MIN_HUE = 30.f, MIN_CONTRAST = 3.f;

struct Glyph { std::vector<uint8_t> m; uint16_t dom = 0, tile = 0; int n = 0; };

static void rgb(uint16_t c, float *r, float *g, float *b) {
  *r = ((c >> 11) & 31) / 31.f; *g = ((c >> 5) & 63) / 63.f; *b = (c & 31) / 31.f;
}
static float lum(uint16_t c) {
  float v[3]; rgb(c, &v[0], &v[1], &v[2]);
  for (float &x : v) x = x <= 0.04045f ? x / 12.92f : powf((x + 0.055f) / 1.055f, 2.4f);
  return 0.2126f * v[0] + 0.7152f * v[1] + 0.0722f * v[2];
}
static float contrast(uint16_t a, uint16_t b) {
  float x = lum(a), y = lum(b); if (x < y) std::swap(x, y);
  return (x + 0.05f) / (y + 0.05f);
}
static float hue(uint16_t c) {
  float r, g, b; rgb(c, &r, &g, &b);
  float mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b)), d = mx - mn;
  if (d < 1e-6f) return 0;
  float h = mx == r ? fmodf((g - b) / d, 6.f) : mx == g ? (b - r) / d + 2 : (r - g) / d + 4;
  h *= 60; return h < 0 ? h + 360 : h;
}
static float hueGap(uint16_t a, uint16_t b) { float d = fabsf(hue(a) - hue(b)); return std::min(d, 360 - d); }

// The glyph inside tile i: every pixel of its inner area (clear of the tile's
// 1 px rim and rounded corners) that is not the tile's own fill. Its dominant
// colour is the commonest one that is neither the fill nor the outline ink.
static Glyph glyphAt(int i) {
  const uint16_t *fb = gfx->buffer();
  Glyph G; G.m.assign(T * T, 0);
  int x0 = buttons[i].cx - HALF, y0 = buttons[i].cy - HALF;
  G.tile = fb[(y0 + INSET) * 466 + buttons[i].cx];
  std::map<uint16_t, int> hist;
  for (int iy = INSET; iy < T - INSET; iy++) for (int ix = INSET; ix < T - INSET; ix++) {
    const int R = 16;
    int cxr = ix < R ? R : (ix > T - 1 - R ? T - 1 - R : ix), cyr = iy < R ? R : (iy > T - 1 - R ? T - 1 - R : iy);
    if ((ix - cxr) * (ix - cxr) + (iy - cyr) * (iy - cyr) > (R - INSET) * (R - INSET)) continue;
    uint16_t c = fb[(y0 + iy) * 466 + x0 + ix];
    if (c == G.tile) continue;
    G.m[iy * T + ix] = 1; G.n++;
    if (lum(c) > 0.06f && c != 0xFFFF) hist[c]++;
  }
  int best = 0;
  for (auto &kv : hist) if (kv.second > best) { best = kv.second; G.dom = kv.first; }
  return G;
}

// The fewest pixels two shapes disagree on, over every offset within +-SHIFT:
// a shape merely drawn 1-2 map cells off-centre is still the same shape.
static int shapeGap(const Glyph &a, const Glyph &b) {
  int best = 1 << 30;
  for (int dy = -SHIFT; dy <= SHIFT; dy++) for (int dx = -SHIFT; dx <= SHIFT; dx++) {
    int n = 0;
    for (int y = 0; y < T; y++) for (int x = 0; x < T; x++) {
      int X = x + dx, Y = y + dy;
      uint8_t va = a.m[y * T + x], vb = (X >= 0 && X < T && Y >= 0 && Y < T) ? b.m[Y * T + X] : 0;
      n += va != vb;
    }
    best = std::min(best, n);
  }
  return best;
}

// The largest 8-connected piece of a glyph, in pixels.
static int biggestPiece(const Glyph &g) {
  std::vector<uint8_t> seen(T * T, 0); std::vector<int> st; int best = 0;
  for (int i = 0; i < T * T; i++) {
    if (!g.m[i] || seen[i]) continue;
    int area = 0; st.assign(1, i); seen[i] = 1;
    while (!st.empty()) {
      int k = st.back(); st.pop_back(); area++;
      int x = k % T, y = k / T;
      for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
        int X = x + dx, Y = y + dy;
        if (X < 0 || X >= T || Y < 0 || Y >= T) continue;
        int q = Y * T + X;
        if (g.m[q] && !seen[q]) { seen[q] = 1; st.push_back(q); }
      }
    }
    best = std::max(best, area);
  }
  return best;
}

// The outline ink of a glyph: the commonest colour on its OUTER edge (glyph
// pixels 4-touching the tile fill that is connected to the tile's border).
// Returns the share of the outer edge in that colour; *ink gets the colour.
static float outerInk(int i, const Glyph &g, uint16_t *ink) {
  const uint16_t *fb = gfx->buffer();
  int x0 = buttons[i].cx - HALF, y0 = buttons[i].cy - HALF;
  std::vector<uint8_t> out(T * T, 0); std::vector<int> st;
  for (int k = 0; k < T; k++) for (int q : { k, (T - 1) * T + k, k * T, k * T + T - 1 })
    if (!g.m[q] && !out[q]) { out[q] = 1; st.push_back(q); }
  while (!st.empty()) {
    int k = st.back(); st.pop_back(); int x = k % T, y = k / T;
    const int N[4][2] = { {1,0},{-1,0},{0,1},{0,-1} };
    for (auto &d : N) { int X = x + d[0], Y = y + d[1]; if (X < 0 || X >= T || Y < 0 || Y >= T) continue;
      int q = Y * T + X; if (!g.m[q] && !out[q]) { out[q] = 1; st.push_back(q); } }
  }
  std::map<uint16_t, int> h; int n = 0;
  for (int y = 0; y < T; y++) for (int x = 0; x < T; x++) {
    if (!g.m[y * T + x]) continue;
    bool edge = false;
    const int N[4][2] = { {1,0},{-1,0},{0,1},{0,-1} };
    for (auto &d : N) { int X = x + d[0], Y = y + d[1];
      if (X >= 0 && X < T && Y >= 0 && Y < T && out[Y * T + X]) edge = true; }
    if (!edge) continue;
    h[fb[(y0 + y) * 466 + x0 + x]]++; n++;
  }
  int best = 0; *ink = 0;
  for (auto &kv : h) if (kv.second > best) { best = kv.second; *ink = kv.first; }
  return n ? best / (float)n : 0;
}

// Enclosed holes: tile-fill pixels inside the glyph that the tile's border
// cannot reach (4-connected). Returns the pixel count.
static int holePx(const Glyph &g) {
  std::vector<uint8_t> out(T * T, 0); std::vector<int> st;
  for (int k = 0; k < T; k++) for (int q : { k, (T - 1) * T + k, k * T, k * T + T - 1 })
    if (!g.m[q] && !out[q]) { out[q] = 1; st.push_back(q); }
  while (!st.empty()) {
    int k = st.back(); st.pop_back(); int x = k % T, y = k / T;
    const int N[4][2] = { {1,0},{-1,0},{0,1},{0,-1} };
    for (auto &d : N) { int X = x + d[0], Y = y + d[1]; if (X < 0 || X >= T || Y < 0 || Y >= T) continue;
      int q = Y * T + X; if (!g.m[q] && !out[q]) { out[q] = 1; st.push_back(q); } }
  }
  int n = 0;
  for (int y = INSET + 1; y < T - INSET - 1; y++) for (int x = INSET + 1; x < T - INSET - 1; x++)
    if (!g.m[y * T + x] && !out[y * T + x]) n++;
  return n;
}

// The style numbers the set rules are written in.
struct Style { float main, ink, hue1, span; int colours; uint16_t inkc; };
static int biggestPiece(const Glyph &g);
static Style styleOf(int i) {
  const uint16_t *fb = gfx->buffer();
  Glyph g = glyphAt(i); Style s{};
  int x0 = buttons[i].cx - HALF, y0 = buttons[i].cy - HALF;
  s.main = g.n ? biggestPiece(g) / (float)g.n : 0;
  s.ink = outerInk(i, g, &s.inkc);
  std::map<uint16_t, int> cols; int bx0 = T, by0 = T, bx1 = -1, by1 = -1;
  for (int y = 0; y < T; y++) for (int x = 0; x < T; x++) {
    if (!g.m[y * T + x]) continue;
    uint16_t c = fb[(y0 + y) * 466 + x0 + x];
    if (c != 0xFFFF) cols[c]++;
    bx0 = std::min(bx0, x); bx1 = std::max(bx1, x); by0 = std::min(by0, y); by1 = std::max(by1, y);
  }
  s.colours = (int)cols.size();
  s.span = bx1 < 0 ? 0 : std::max(bx1 - bx0 + 1, by1 - by0 + 1) / (float)T;
  // one hue: the coloured (not ink, not white) pixels near the dominant hue
  int tot = 0, near = 0;
  for (auto &kv : cols) if (kv.first != s.inkc) tot += kv.second;
  for (auto &kv : cols) if (kv.first != s.inkc && hueGap(kv.first, g.dom) <= 30.f) near += kv.second;
  s.hue1 = tot ? near / (float)tot : 1.f;
  return s;
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setup();
  for (int i = 0; i < 4; i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);
  emuFreezeClock(true);
  pet.dbgHatchAs(6, false);
  while (pet.hasLearnOffer()) pet.declineLearn();
  if (pet.sleeping) pet.toggleLight();
  pet.fullness = pet.joy = pet.energy = pet.hygiene = 80;
  pet.lastSeenEpoch = 1764979200u + 13u * 3600u;
  for (int i = 0; i < 3; i++) loop();
  emuClockStep(4000); render();

  // --- the care row: the FEED tile
  Glyph care[4];
  for (int i = 0; i < 4; i++) care[i] = glyphAt(i);
  {
    char m[160];
    float c = contrast(care[0].dom, care[0].tile);
    snprintf(m, sizeof m, "the FEED tile's food is >= 3:1 on its tile (%.2f:1, #%04X)", c, care[0].dom);
    ck(c >= MIN_CONTRAST, m);
    int lo = 1 << 30;
    for (int j = 1; j < 4; j++) lo = std::min(lo, shapeGap(care[0], care[j]));
    snprintf(m, sizeof m, "the FEED tile's shape differs from LIGHT, BATH and TRAIN (>= %d px, fewest %d)", MIN_XOR_PX, lo);
    ck(lo >= MIN_XOR_PX, m);
  }

  // --- v13u: the FEED tile is drawn by the same rules as LIGHT, BATH, TRAIN
  {
    Style st[4];
    const char *nm[4] = { "FEED", "LIGHT", "BATH", "TRAIN" };
    for (int i = 0; i < 4; i++) {
      st[i] = styleOf(i);
      printf("    %-5s one piece %.0f%%, outer edge %.0f%% ink #%04X, %d colours, one hue %.0f%%, span %.0f%%\n",
             nm[i], st[i].main * 100, st[i].ink * 100, st[i].inkc, st[i].colours, st[i].hue1 * 100, st[i].span * 100);
    }
    bool setOk = true;
    for (int i = 1; i < 4; i++)
      setOk = setOk && st[i].main >= 0.85f && st[i].ink >= 0.85f && st[i].inkc == st[1].inkc &&
              st[i].colours <= 4 && st[i].hue1 >= 0.80f && st[i].span >= 0.45f && st[i].span <= 0.67f;
    ck(setOk, "LIGHT, BATH and TRAIN themselves meet the set rules (the rules describe the set)");
    char m[200];
    snprintf(m, sizeof m, "FEED is ONE object: its biggest piece holds >= 85%% of it (%.0f%%)", st[0].main * 100);
    ck(st[0].main >= 0.85f, m);
    snprintf(m, sizeof m, "FEED has the set's outline: >= 85%% of its outer edge in the same ink #%04X (%.0f%% #%04X)",
             st[1].inkc, st[0].ink * 100, st[0].inkc);
    ck(st[0].ink >= 0.85f && st[0].inkc == st[1].inkc, m);
    snprintf(m, sizeof m, "FEED uses <= 4 colours besides white, like the set's 2-3 (%d)", st[0].colours);
    ck(st[0].colours <= 4, m);
    snprintf(m, sizeof m, "FEED is one hue: >= 80%% of its colour within 30 deg of its main hue (%.0f%%)", st[0].hue1 * 100);
    ck(st[0].hue1 >= 0.80f, m);
    snprintf(m, sizeof m, "FEED spans the set's 45..67%% of its tile (%.0f%%)", st[0].span * 100);
    ck(st[0].span >= 0.45f && st[0].span <= 0.67f, m);
  }

  // --- the food choice: the four foods in the care row's tiles
  feedMenuUntil = millis() + 6000;
  render();
  ck(feedMenuUntil != 0, "the food choice is open");
  Glyph f[4];
  for (int i = 0; i < 4; i++) {
    f[i] = glyphAt(i);
    float c = contrast(f[i].dom, f[i].tile);
    printf("    food %d: %d px, dominant #%04X (hue %.0f), %.2f:1 on its tile\n", i, f[i].n, f[i].dom, hue(f[i].dom), c);
    char m[160];
    snprintf(m, sizeof m, "food %d's colour is >= 3:1 on its tile (%.2f:1)", i, c);
    ck(c >= MIN_CONTRAST, m);
  }
  for (int a = 0; a < 4; a++) for (int b = a + 1; b < 4; b++) {
    int s = shapeGap(f[a], f[b]); float h = hueGap(f[a].dom, f[b].dom);
    char m[160];
    snprintf(m, sizeof m, "foods %d and %d differ in silhouette (%d px, need %d) and hue (%.0f deg, need %.0f)", a, b, s, MIN_XOR_PX, h, MIN_HUE);
    ck(s >= MIN_XOR_PX && h >= MIN_HUE, m);
  }
  feedMenuUntil = 0;
  render();

  // --- asleep: one-colour tiles, so the FEED picture is its silhouette alone
  pet.toggleLight();
  for (int i = 0; i < 3; i++) loop();
  render();
  ck(pet.sleeping, "the pet is asleep (the care tiles are the one-colour night plates)");
  {
    Glyph feed = glyphAt(0), bath = glyphAt(2);
    int big = biggestPiece(feed), holes = holePx(feed), gap = shapeGap(feed, bath);
    char m[160];
    snprintf(m, sizeof m, "asleep, the FEED glyph is still one object (%d of %d px in one piece, need 85%%)", big, feed.n);
    ck(feed.n && big >= 0.85f * feed.n, m);
    snprintf(m, sizeof m, "asleep, the FEED berry keeps its shine as a hole (%d px enclosed, need >= 9)", holes);
    ck(holes >= 9, m);
    snprintf(m, sizeof m, "asleep, the FEED glyph still differs from BATH (>= %d px, got %d)", MIN_XOR_PX, gap);
    ck(gap >= MIN_XOR_PX, m);
    ck(feed.n > 0 && feed.tile != 0xFFFF, "asleep, the FEED tile is the night plate and holds a picture");
  }
  printf(fails ? "food_test: %d FAILED\n" : "food_test: all passed\n", fails);
  return fails ? 1 : 0;
}
