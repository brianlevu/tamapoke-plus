// v13: every yes/no question wears the design system's one dialog style.
//
// Brian on the Mart's buy question: "is it consistent with the design system?
// It looks weird inside." The shared drawDialog() drew a white card with a
// hairline, 1 px-rimmed square-ish buttons with size-3 labels, and the words
// pinned to the top over an empty band. For the Mart's buy question, both
// release questions, the farewell, the retire question and the evolve offer:
//   - the panel is the plates' cream (UI_BG_DAY) with a 2 px ink rim
//   - both buttons are pills (round ends, radius h/2) with a 2 px ink rim,
//     inside their unchanged UI_TAP_FINGER hit rects
//   - every string on the panel is size 2
//   - the words are centred in the space above the buttons (the gaps above
//     and below the block differ by <= 12 px; the buy question's block
//     includes the item's picture over the words)
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "party.h"
#include "items.h"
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
void emuFreezeClock(bool on);
void uiConfirmRects(int *b1x, int *b2x, int *y, int *w, int *h);
extern Pet pet;
extern Arduino_Canvas *gfx;
extern bool martOpen, partyOpen, releaseConfirm;
extern uint8_t choiceKind, partyDetail, releaseStep;
extern uint32_t choiceUntil;
extern ItemKey martConfirmItem;

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }
struct Txt { int size, x, y; std::string s; };
static const char *LOG = "dialogstyle_test.tlog";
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
static void closeAll() {
  martOpen = partyOpen = releaseConfirm = false; martConfirmItem = ITEM_NONE;
  choiceKind = 0; partyDetail = 0; releaseStep = 0;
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
  for (int i = 0; i < PARTY_SLOTS; i++) party.releaseAt(i);
  party.slots[0] = mon(25, 30, "PIKA"); party.save();
  const uint16_t INK = 0x2946, CREAM = 0xF77C;
  const int DLG_Y = 128, DLG_X = 56, DLG_W = 354, DH = 60;
  int b1x, b2x, by, bw, bh; uiConfirmRects(&b1x, &b2x, &by, &bw, &bh);
  int dy = by + (bh - DH) / 2;
  const char *names[6] = { "buy", "release 1", "release 2", "evolve", "farewell", "retire" };
  int panelOk = 0, pillOk = 0, sizeOk = 0, centreOk = 0;
  for (int k = 0; k < 6; k++) {
    // the same screen without the dialog, then with it: the dialog's own
    // strings are the ones the second frame adds
    closeAll();
    if (k == 0) martOpen = true;
    else if (k <= 2) { partyOpen = true; partyDetail = 1; }
    auto under = shot();
    if (k == 0) martConfirmItem = IT_SUPERPOTION;
    else if (k <= 2) { releaseConfirm = true; releaseStep = (uint8_t)k; }
    else { choiceKind = (uint8_t)(k - 2); choiceUntil = millis() + 60000; }
    auto all = shot();
    std::vector<Txt> V;
    for (auto &t : all) {
      bool old = false;
      for (auto &u : under) if (u.x == t.x && u.y == t.y && u.s == t.s && u.size == t.size) old = true;
      if (!old) V.push_back(t);
    }
    const uint16_t *fb = gfx->buffer();
    bool panel = fb[(DLG_Y + 14) * 466 + 233] == CREAM && fb[DLG_Y * 466 + 233] == INK &&
                 fb[(DLG_Y + 1) * 466 + 233] == INK && fb[(DLG_Y + 2) * 466 + 233] == CREAM &&
                 fb[(DLG_Y + 150) * 466 + DLG_X] == INK && fb[(DLG_Y + 150) * 466 + DLG_X + 1] == INK;
    if (panel) panelOk++;
    bool pills = true;
    for (int b = 0; b < 2; b++) {
      int x = b ? b2x : b1x, my = dy + DH / 2;
      uint16_t fill = fb[my * 466 + x + 14];
      // round ends: 3 px in from the side, 10 px from the top or bottom, is
      // outside a radius-30 end but inside any box with corners <= 18 px
      const int px[2] = { x + 3, x + bw - 4 }, py[2] = { dy + 10, dy + DH - 11 };
      for (int a = 0; a < 2; a++) for (int c = 0; c < 2; c++) {
        uint16_t v = fb[py[c] * 466 + px[a]];
        if (v == fill || v == INK) pills = false;
      }
      // a 2 px rim: walking in from the panel, the first two non-cream pixels are ink
      auto rim = [&](int x0, int y0, int ddx, int ddy) {
        int xx = x0, yy = y0;
        for (int i = 0; i < 8 && fb[yy * 466 + xx] == CREAM; i++) { xx += ddx; yy += ddy; }
        return fb[yy * 466 + xx] == INK && fb[(yy + ddy) * 466 + xx + ddx] == INK;
      };
      if (!(rim(x - 3, my, 1, 0) && rim(x + bw + 2, my, -1, 0) && rim(x + bw / 2, dy - 3, 0, 1) && rim(x + bw / 2, dy + DH + 2, 0, -1)))
        pills = false;
    }
    if (pills) pillOk++;
    bool sizes = true; int tTop = 999, tBot = -1;
    for (auto &t : V) {
      if (t.y < DLG_Y || t.y > DLG_Y + 300 || t.x < DLG_X || t.x > DLG_X + DLG_W) continue;
      if (t.size != 2) { sizes = false; printf("        %s: \"%s\" at size %d\n", names[k], t.s.c_str(), t.size); }
      if (t.y < dy - 4) { tTop = std::min(tTop, t.y); tBot = std::max(tBot, t.y + 14); }
    }
    if (sizes) sizeOk++;
    int gapTop = tTop - (DLG_Y + 28), gapBot = (dy - 12) - tBot;
    if (k == 0) {   // the item's picture sits over the words: the block starts at its disc's top
      for (int y = DLG_Y + 20; y < tTop; y++) if (fb[y * 466 + 233] != CREAM) { gapTop = y - (DLG_Y + 28); break; }
    }
    bool centred = tBot > 0 && abs(gapTop - gapBot) <= 12;
    if (centred) centreOk++;
    printf("    %-9s: panel %d, pills %d, sizes %d, text y %d..%d (gaps %d / %d)\n", names[k], panel, pills, sizes, tTop, tBot, gapTop, gapBot);
  }
  char m[160];
  snprintf(m, sizeof m, "%d of 6 dialogs: a cream panel with a 2 px ink rim", panelOk); ck(panelOk == 6, m);
  snprintf(m, sizeof m, "%d of 6 dialogs: both buttons are pills with a 2 px ink rim", pillOk); ck(pillOk == 6, m);
  snprintf(m, sizeof m, "%d of 6 dialogs: every string on the panel is size 2", sizeOk); ck(sizeOk == 6, m);
  snprintf(m, sizeof m, "%d of 6 dialogs: the words are centred above the buttons (+-12 px)", centreOk); ck(centreOk == 6, m);
  printf(fails ? "dialogstyle_test: %d FAILED\n" : "dialogstyle_test: all passed\n", fails);
  return fails ? 1 : 0;
}
