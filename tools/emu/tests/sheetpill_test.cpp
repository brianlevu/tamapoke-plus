// v13: the creature sheet's two buttons wear the shared pill's shape.
//
// RAISE THIS ONE / TO PARTY and RELEASE were 10 px-corner boxes with a 1 px
// rim beside BACK's round-ended, 2 px-rimmed pill. On the party sheet and the
// box sheet, in all six languages:
//   - each button's ends are round (radius h/2): 4 px in from a corner along
//     the diagonal is not the fill, and the middle of each end is
//   - its rim is two pixels of ink at the middle of each side, like BACK's
//   - every label's glyph box sits >= 3 px inside the pill's inner edge (a
//     label that reaches into the round ends would touch the rim)
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "party.h"
#include "i18n.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <cmath>
uint32_t g_seed = 7; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0; volatile bool g_touchDown = false;
void FakeESP::restart() { exit(0); }
int FakeSerial::available() { return 0; }
String FakeSerial::readStringUntil(char) { return String(""); }
void setup(); void render();
void uiSheetBtnRect(bool left, int *x, int *y, int *w, int *h);
const char *langCode(int i);
extern Pet pet;
extern Arduino_Canvas *gfx;
extern bool partyOpen, boxOpen;
extern uint8_t partyDetail, boxDetail;

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }
struct Txt { int size, x, y; std::string s; };
static const char *LOG = "sheetpill_test.tlog";
static std::vector<Txt> shot() {
  remove(LOG); render();
  std::vector<Txt> out; FILE *f = fopen(LOG, "r"); if (!f) return out;
  char line[512];
  while (fgets(line, sizeof line, f)) {
    Txt t; unsigned col; char buf[400] = {0}; int sx;
    if (sscanf(line, "%d\t%d\t%d\t%u\tw%d\t%399[^\n]", &t.size, &t.x, &t.y, &col, &sx, buf) == 6) continue;
    if (sscanf(line, "%d\t%d\t%d\t%u\t%399[^\n]", &t.size, &t.x, &t.y, &col, buf) == 5) { t.s = buf; out.push_back(t); }
  }
  fclose(f); return out;
}
static PartyMon mon(int16_t dex, uint16_t lvl, const char *nick) {
  PartyMon m; m.dex = dex; m.level = lvl; m.ivAtk = m.ivDef = m.ivSpe = m.ivHp = 20;
  snprintf(m.nick, sizeof(m.nick), "%s", nick); return m;
}
// how far (x,y) lies inside a rounded rect of radius r (negative: outside)
static float inside(float x, float y, int rx, int ry, int rw, int rh, int r) {
  float cx = std::fmin(std::fmax(x, (float)(rx + r)), (float)(rx + rw - r));
  float cy = std::fmin(std::fmax(y, (float)(ry + r)), (float)(ry + rh - r));
  float d = std::sqrt((x - cx) * (x - cx) + (y - cy) * (y - cy));
  float edge = std::fmin(std::fmin(x - rx, rx + rw - x), std::fmin(y - ry, ry + rh - y));
  return (x == cx && y == cy) ? edge : r - d;
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setenv("TP_TEXTLOG", LOG, 1);
  setup();
  for (int i = 0; i < 4; i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);
  if (pet.isEgg() || pet.speciesId == DEX_ELLO) pet.dbgHatchAs(6, false);
  while (pet.hasLearnOffer()) pet.declineLearn();
  for (int i = 0; i < PARTY_SLOTS; i++) party.releaseAt(i);
  for (int i = 0; i < BOX_SLOTS; i++) party.boxReleaseAt(i);
  party.slots[0] = mon(25, 30, "PIKA");
  party.box[0] = mon(130, 40, "GYARA");
  party.save();
  const uint16_t INK = 0x2946;
  int shapes = 0, shapesOk = 0, labels = 0, labelsOk = 0; float worst = 99;
  for (int lg = 0; lg < LANG_COUNT; lg++) {
    setLang((Lang)lg);
    for (int sheet = 0; sheet < 2; sheet++) {
      partyOpen = true; boxOpen = sheet == 1;
      partyDetail = sheet == 0 ? 1 : 0; boxDetail = sheet == 1 ? 1 : 0;
      auto V = shot();
      const uint16_t *fb = gfx->buffer();
      for (int left = 0; left < 2; left++) {
        int x, y, w, h; uiSheetBtnRect(left == 1, &x, &y, &w, &h);
        int r = h / 2, my = y + h / 2;
        uint16_t fill = fb[my * 466 + x + w / 2 - 40 + 0];   // well inside, left of any label
        // fill: the colour most common on the button's middle row
        { int best = 0; for (int xx = x + 4; xx < x + w - 4; xx++) { int n = 0; uint16_t c = fb[my * 466 + xx];
            for (int k = x + 4; k < x + w - 4; k++) if (fb[my * 466 + k] == c) n++; if (n > best) { best = n; fill = c; } } }
        bool corners = true;
        // 3 px in from the side and 10 px from the top or bottom is outside a
        // radius-24 end (25 px from its centre) but on the fill or rim of any
        // box whose corners are 10 px or tighter
        const int cxs[2] = { x + 3, x + w - 4 }, cys[2] = { y + 10, y + h - 11 };
        for (int a = 0; a < 2; a++) for (int b = 0; b < 2; b++) {
          uint16_t c = fb[cys[b] * 466 + cxs[a]];
          if (c == fill || c == INK) corners = false;
        }
        bool ends = fb[my * 466 + x + 5] == fill && fb[my * 466 + x + w - 6] == fill;
        // the rim: walking in from the page, the first two pixels that are not
        // the page are ink (a radius-h/2 round rect has no straight side, so
        // its rim at the middle row can sit a pixel in from x)
        auto rimAt = [&](int x0, int y0, int dx, int dy) {
          uint16_t page = fb[y0 * 466 + x0];
          int px = x0, py = y0;
          for (int k = 0; k < 8 && fb[py * 466 + px] == page; k++) { px += dx; py += dy; }
          return fb[py * 466 + px] == INK && fb[(py + dy) * 466 + px + dx] == INK;
        };
        bool rim = rimAt(x - 3, my, 1, 0) && rimAt(x + w + 2, my, -1, 0) &&
                   rimAt(x + w / 2, y - 3, 0, 1) && rimAt(x + w / 2, y + h + 2, 0, -1);
        shapes++;
        if (corners && ends && rim) shapesOk++;
        else printf("        %s %s %s: corners %d ends %d rim %d\n", langCode(lg), sheet ? "box" : "party", left ? "left" : "right", corners, ends, rim);
        for (auto &t : V) {
          if (t.y < y || t.y > y + h || t.x < x || t.x > x + w) continue;
          int gw = (int)t.s.size() * 6 * t.size - t.size, gh = 7 * t.size;
          float m = 99;
          const float px[4] = { (float)t.x, (float)(t.x + gw), (float)t.x, (float)(t.x + gw) };
          const float py[4] = { (float)t.y, (float)t.y, (float)(t.y + gh), (float)(t.y + gh) };
          for (int k = 0; k < 4; k++) m = std::fmin(m, inside(px[k], py[k], x + 2, y + 2, w - 4, h - 4, r - 2));
          labels++;
          if (m >= 3) labelsOk++;
          else printf("        %s %s: \"%s\" %.1f px inside the rim\n", langCode(lg), sheet ? "box" : "party", t.s.c_str(), m);
          if (m < worst) worst = m;
        }
      }
    }
  }
  setLang(LANG_EN);
  char msg[200];
  snprintf(msg, sizeof msg, "%d of %d sheet buttons: round ends (r h/2), a 2 px ink rim", shapesOk, shapes);
  ck(shapes == 24 && shapesOk == shapes, msg);
  snprintf(msg, sizeof msg, "%d of %d labels sit >= 3 px inside the pill's rim (worst %.1f)", labelsOk, labels, worst);
  ck(labels >= 24 && labelsOk == labels, msg);
  printf(fails ? "sheetpill_test: %d FAILED\n" : "sheetpill_test: all passed\n", fails);
  return fails ? 1 : 0;
}
