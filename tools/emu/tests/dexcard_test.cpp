// v13: the dex card -- the creature at home size on a shadow, and an info block.
//
// The card drew its creature by the idle canvas at most 6x, so ELLO was about
// 95 px on a mostly empty page (Brian: "is the size consistent with the home
// screen?"). Now, over ELLO and a spread of shapes, registered:
//   - the card uses the home screen's scale function (uiDexCardScale() ==
//     the home's own petFitFor scale, read back through uiHomeScaleOf())
//   - ELLO is >= 170 px tall; nothing is drawn above y 66 (under the title) or
//     off the glass
//   - a ground shadow on the line y 258 (+-20), its last row >= 8 px above
//     the type chips (v13b): >= 300 px change with
//     gShadowOff, only darker; an unseen creature is a silhouette, no shadow
//   - the info block: a chip per type with its typeName at size 2 and >= 4.5:1
//     on its fill, the region's name, and "Lv.N > NAME" (or "???" when that
//     form is not caught) for a species that evolves by level; the title is
//     size 3 (size 2 past 13 characters, which do not fit at y 40) and the
//     only size-3 string, every row is one line, all text sits inside
//     r 229 and above BACK's band (y 372)
//   - with TP_DUMP_DIR set, each card is written there as a PPM
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "sdmon.h"
#include "types.h"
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
void setup(); void render();
void emuFreezeClock(bool on);
int uiDexCardScale(); int uiHomeScaleOf(PmdMon &m);
extern Pet pet;
extern Arduino_Canvas *gfx;
extern bool galleryOpen, galleryDirty, gShadowOff;
extern int16_t galleryDetail;
extern PmdMon galleryPmd;

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }
static const uint16_t BG = 0xF77C;
struct Txt { int size, x, y; unsigned col; std::string s; };
static const char *LOG = "dexcard_test.tlog";
static std::vector<Txt> V;
static std::vector<uint16_t> frame() {
  remove(LOG); render();
  V.clear();
  if (FILE *f = fopen(LOG, "r")) {
    char line[512];
    while (fgets(line, sizeof line, f)) {
      Txt t; char buf[400] = {0}; int sx;
      if (sscanf(line, "%d\t%d\t%d\t%u\tw%d\t%399[^\n]", &t.size, &t.x, &t.y, &t.col, &sx, buf) == 6) continue;
      if (sscanf(line, "%d\t%d\t%d\t%u\t%399[^\n]", &t.size, &t.x, &t.y, &t.col, buf) == 5) { t.s = buf; V.push_back(t); }
    }
    fclose(f);
  }
  const uint16_t *fb = gfx->buffer();
  return std::vector<uint16_t>(fb, fb + 466 * 466);
}
static double lum(uint16_t c) {
  auto ch = [](double v) { v /= 255; return v <= 0.03928 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4); };
  return 0.2126 * ch(((c >> 11) & 31) * 255 / 31) + 0.7152 * ch(((c >> 5) & 63) * 255 / 63) + 0.0722 * ch((c & 31) * 255 / 31);
}
static double contrast(uint16_t a, uint16_t b) { double x = lum(a), y = lum(b); if (x < y) std::swap(x, y); return (x + 0.05) / (y + 0.05); }

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setenv("TP_TEXTLOG", LOG, 1);
  setup();
  for (int i = 0; i < 4; i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);
  emuFreezeClock(true);
  const int DEX[] = { 1026, 6, 25, 95, 130, 143, 149, 12, 94, 4 };
  for (int d : DEX) pet.dbgHatchAs(d, false);
  // v13i: CHARMANDER's next form (5) is CAUGHT but never raised, so its card
  // names CHARMELEON (the name needs caught, not raised); PIKACHU's (26) was
  // never met, so its card says "???"
  pet.dexReg[(5 - 1) >> 3] &= (uint8_t)~(1 << ((5 - 1) & 7));
  pet.markCaught(5);
  ck(pet.isCaught(5) && !pet.isRegistered(5) && !pet.isSeen(26), "(CHARMELEON caught not raised, RAICHU unseen)");
  galleryOpen = true;
  int n = 0, scaleSame = 0, clean = 0, shadowOk = 0, elloH = 0, infoOk = 0, clear8 = 0;
  const int GY = 258;
  for (int d : DEX) {
    galleryDetail = d; galleryDirty = true;
    galleryPmd.load(d, false);
    if (!galleryPmd.loaded) { printf("        dex %d: no sprite pack, skipped\n", d); continue; }
    n++;
    gShadowOff = true;  auto a = frame();
    gShadowOff = false; auto b = frame();
    std::vector<Txt> T = V;
    if (const char *dir = getenv("TP_DUMP_DIR")) {
      char p[512]; snprintf(p, sizeof p, "%s/dexcard_%d.ppm", dir, d);
      if (FILE *o = fopen(p, "wb")) {
        fprintf(o, "P6\n466 466\n255\n");
        for (uint16_t c : b) { fputc(((c >> 11) & 31) * 255 / 31, o); fputc(((c >> 5) & 63) * 255 / 63, o); fputc((c & 31) * 255 / 31, o); }
        fclose(o);
      }
    }
    int sc = uiDexCardScale(), hs = uiHomeScaleOf(galleryPmd);
    if (sc == hs && sc > 0) scaleSame++;
    // the creature: non-page pixels above the ground line + 2, inside r 205
    int x0 = 999, y0 = 999, x1 = -1, y1 = -1;
    for (int y = 62; y <= GY + 2; y++) for (int x = 0; x < 466; x++) {
      int dx = x - 233, dy = y - 233;
      if (dx * dx + dy * dy > 205 * 205 || a[y * 466 + x] == BG) continue;
      x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
    }
    int h = y1 - y0 + 1;
    if (d == 1026) elloH = h;
    if (y0 >= 66) clean++;
    int changed = 0, wrong = 0, gy0 = 999, gy1 = -1;
    for (int i = 0; i < 466 * 466; i++) if (a[i] != b[i]) {
      changed++; int y = i / 466; gy0 = std::min(gy0, y); gy1 = std::max(gy1, y);
      if (lum(b[i]) >= lum(a[i])) wrong++;
    }
    if (changed >= 300 && wrong == 0 && gy0 >= GY - 20 && gy1 <= GY + 20) shadowOk++;
    // the info block
    const DexEntry &e = DEX_TBL[d];
    bool types = true, region = false, evo = !(e.evolvesTo && e.evolveLevel), sizes = true, place = true;
    int size3 = 0;
    for (auto &t : T) {
      if (t.y >= 380) continue;      // BACK's own label, in its own band
      if (t.size >= 3) size3++;
      else if (t.size != 2) sizes = false;
      int gw = (int)t.s.size() * 6 * t.size - t.size, gh = 7 * t.size;
      for (int k = 0; k < 4; k++) {
        int px = t.x + (k & 1) * gw, py = t.y + (k >> 1) * gh;
        if ((px - 233) * (px - 233) + (py - 233) * (py - 233) > 229 * 229 || py >= 372) place = false;
      }
    }
    int chipTop = 999;
    uint8_t ts[2] = { e.type1, e.type2 };
    for (int i = 0; i < 2; i++) {
      if (ts[i] == T_NONE) continue;
      bool found = false;
      for (auto &t : T) if (t.s == typeName(ts[i]) && t.size == 2) {
        uint16_t fill = b[(t.y + 7) * 466 + t.x - 3];   // left of the label, mid-row: the chip
        double cr = contrast((uint16_t)t.col, fill);
        { int ty = t.y + 7, tx = t.x - 3; while (ty > 0 && b[(ty - 1) * 466 + tx] == fill) ty--; chipTop = std::min(chipTop, ty); }
        if (fill == typeColor(ts[i]) && cr >= 4.5) found = true;
        else printf("        dex %d chip %s: fill %04X (type %04X), %.2f:1\n", d, t.s.c_str(), fill, typeColor(ts[i]), cr);
      }
      if (!found) types = false;
    }
    for (auto &t : T) if (t.s == "KANTO" || t.s == "JOHTO" || t.s == "HOENN" || t.s == "SINNOH" || t.s == "UNOVA" ||
                          t.s == "KALOS" || t.s == "ALOLA" || t.s == "GALAR" || t.s == "PALDEA") region = true;
    if (!evo) {
      char want[40];
      snprintf(want, sizeof want, "Lv.%u > %s", e.evolveLevel, pet.isCaught(e.evolvesTo) ? DEX_TBL[e.evolvesTo].name : "???");
      for (auto &t : T) if (t.s == want) evo = true;
      if (!evo) printf("        dex %d: no \"%s\"\n", d, want);
    }
    // the title is size 3 when it fits the chord at y 40 (13 characters), else 2
    bool title = false;
    for (auto &t : T) if (t.y < 66 && t.s.compare(0, 2, "N.") == 0) title = t.size == 2;   // v13j: one size on every card (was 3 up to 13 chars)
    // v13b: the chips' fill (the label's chip, up to its rim) stays >= 8 px
    // below the shadow's last darkened row
    if (chipTop < 999 && gy1 >= 0 && chipTop - gy1 - 1 >= 8) clear8++;
    else printf("        dex %d: shadow ends y %d, chips start y %d (%d px)\n", d, gy1, chipTop, chipTop - gy1 - 1);
    bool ok = types && region && evo && sizes && place && title && size3 <= 1;
    if (ok) infoOk++;
    printf("    dex %4d: scale %d (home %d), %dx%d at y %d..%d; shadow %d px y %d..%d; types %d region %d evo %d sizes %d/%d place %d\n",
           d, sc, hs, x1 - x0 + 1, h, y0, y1, changed, gy0, gy1, types, region, evo, sizes, size3, place);
  }
  char m[200];
  snprintf(m, sizeof m, "%d of %d cards use the home screen's scale for their creature", scaleSame, n);
  ck(n >= 6 && scaleSame == n, m);
  snprintf(m, sizeof m, "ELLO stands %d px tall on its card (>= 170; it was about 95)", elloH);
  ck(elloH >= 170, m);
  snprintf(m, sizeof m, "%d of %d stay under the title (y >= 66)", clean, n);
  ck(clean == n, m);
  snprintf(m, sizeof m, "%d of %d stand on a ground shadow (>= 300 px, only darker, on the line y 258 +-20)", shadowOk, n);
  ck(shadowOk == n, m);
  snprintf(m, sizeof m, "%d of %d: the type chips sit >= 8 px below the shadow's last row", clear8, n);
  ck(clear8 == n, m);
  snprintf(m, sizeof m, "%d of %d info blocks: type chips >= 4.5:1, region, evolution, a size-2 title on every card, size 2 rest, on the glass above BACK", infoOk, n);
  ck(infoOk == n, m);
  // v13i: the card has three looks. UNSEEN is the grid's soft slate shape with
  // no name; SEEN is a black (ink) shape WITH its name; neither shows types.
  {
    const int U = 150;
    const uint16_t SLATE = (uint16_t)(((0x5a >> 3) << 11) | ((0x60 >> 2) << 5) | (0x70 >> 3));
    auto clr = [&](uint8_t *bm) { bm[(U - 1) >> 3] &= (uint8_t)~(1 << ((U - 1) & 7)); };
    clr(pet.dexReg); clr(pet.dexShinyReg); clr(pet.dexCaught); clr(pet.dexSeen);
    galleryDetail = U; galleryDirty = true; galleryPmd.load(U, false);
    if (galleryPmd.loaded) {
      for (int pass = 0; pass < 2; pass++) {
        if (pass == 1) pet.markSeen(U);
        gShadowOff = true;  auto a = frame();
        gShadowOff = false; auto b = frame();
        int changed = 0, ink = 0, slate = 0;
        for (int i = 0; i < 466 * 466; i++) {
          if (a[i] != b[i]) changed++;
          if (i / 466 >= 66 && i / 466 < 262) { if (a[i] == 0x18C4) ink++; if (a[i] == SLATE) slate++; }
        }
        bool noTypes = true, named = false;
        for (auto &t : V) {
          if (t.s == typeName(DEX_TBL[U].type1)) noTypes = false;
          if (t.y < 66 && t.s.find(DEX_TBL[U].name) != std::string::npos) named = true;
        }
        if (pass == 0) {
          snprintf(m, sizeof m, "an unseen creature is a slate silhouette (%d slate, %d ink px), no shadow (%d px), no types, no name", slate, ink, changed);
          ck(slate >= 2000 && ink == 0 && changed == 0 && noTypes && !named, m);
        } else {
          snprintf(m, sizeof m, "a SEEN one is a black silhouette (%d ink, %d slate px) with its name, no shadow (%d px), no types", ink, slate, changed);
          ck(ink >= 2000 && slate == 0 && changed == 0 && noTypes && named, m);
        }
      }
    } else printf("        dex %d: no sprite pack, skipped\n", U);
  }
  printf(fails ? "dexcard_test: %d FAILED\n" : "dexcard_test: all passed\n", fails);
  return fails ? 1 : 0;
}
