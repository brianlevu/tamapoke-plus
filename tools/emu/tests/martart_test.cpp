// v13: every Mart row has a picture of its item.
//
// The rows were text only (POKE BALL $200), so a child who cannot read yet
// had nothing to aim at. Each row now carries its item on a white disc at its
// left, drawn from primitives (original art). This test, over every page:
//   - each row's disc is drawn: >= 250 px of the item inside the disc that are
//     neither the disc's white nor the row, and the disc sits inside the row
//   - no two items share a picture (the disc's pixels differ for every pair)
//   - the name starts right of the disc, ends >= 4 px before the price, and
//     both stay inside the row (the longest: HYPER POTION $1200)
//   - with TP_DUMP_DIR set, each page is written there as a PPM
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "items.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <map>
uint32_t g_seed = 7; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0; volatile bool g_touchDown = false;
void FakeESP::restart() { exit(0); }
int FakeSerial::available() { return 0; }
String FakeSerial::readStringUntil(char) { return String(""); }

void setup(); void render(); void loop();
void emuFreezeClock(bool on); void emuClockStep(uint32_t ms);
extern Pet pet;
extern Arduino_Canvas *gfx;
extern bool martOpen;
extern uint8_t martPage;
uint8_t martPages(); uint8_t martSellableCount(); ItemKey martKeyAt(uint8_t i);
void uiMartIconCenter(int row, int *cx, int *cy);

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }
struct Txt { int size, x, y; unsigned col; std::string s; };
static const char *LOG = "martart_test.tlog";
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
static void dump(const char *dir, int page) {
  char p[512]; snprintf(p, sizeof p, "%s/mart_page%d.ppm", dir, page);
  FILE *f = fopen(p, "wb"); if (!f) return;
  fprintf(f, "P6\n466 466\n255\n");
  const uint16_t *fb = gfx->buffer();
  for (int i = 0; i < 466 * 466; i++) {
    uint16_t c = fb[i];
    fputc(((c >> 11) & 31) * 255 / 31, f); fputc(((c >> 5) & 63) * 255 / 63, f); fputc((c & 31) * 255 / 31, f);
  }
  fclose(f);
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
  for (int i = 0; i < 3; i++) loop();
  pet.wallet = 99999; pet.lastSeenEpoch = 1764979200u + 13u * 3600u;
  martOpen = true;
  const char *dumpDir = getenv("TP_DUMP_DIR");
  const int ROW_X = 100, ROW_W = 266, ROW_H = 48;   // MART_ROW_*: the row the disc must sit in
  int n = martSellableCount(), drawn = 0, fit = 0;
  std::map<int, std::vector<uint16_t>> art;
  for (int pg = 0; pg < martPages(); pg++) {
    martPage = (uint8_t)pg;
    emuClockStep(100);
    auto V = shot();
    if (dumpDir) dump(dumpDir, pg);
    const uint16_t *fb = gfx->buffer();
    for (int r = 0; r < 3; r++) {
      int idx = pg * 3 + r;
      if (idx >= n) break;
      ItemKey k = martKeyAt((uint8_t)idx);
      int cx, cy; uiMartIconCenter(r, &cx, &cy);
      int rowY = cy - ROW_H / 2;
      uint16_t rowCol = fb[(rowY + 4) * 466 + ROW_X + ROW_W - 6];
      int ink = 0; std::vector<uint16_t> px;
      for (int y = cy - 17; y <= cy + 17; y++) for (int x = cx - 17; x <= cx + 17; x++) {
        int dx = x - cx, dy = y - cy;
        if (dx * dx + dy * dy > 15 * 15) continue;     // inside the disc's rim
        uint16_t c = fb[y * 466 + x];
        px.push_back(c);
        if (c != 0xFFFF && c != rowCol) ink++;
      }
      art[k] = px;
      bool inRow = cx - 17 >= ROW_X + 2 && cx + 17 <= ROW_X + ROW_W - 2 && cy - 17 >= rowY && cy + 17 <= rowY + ROW_H;
      if (ink >= 250 && inRow) drawn++;
      else printf("        %s: %d px of art, in row %d\n", itemEntry(k).name, ink, (int)inRow);
      // the row's two strings
      const Txt *name = nullptr, *price = nullptr;
      for (auto &t : V) {
        if (t.y < rowY || t.y > rowY + ROW_H) continue;
        if (t.s == itemEntry(k).name) name = &t;
        else if (t.s[0] == '$') price = &t;
      }
      if (name && price) {
        int ne = name->x + (int)name->s.size() * 12 - 2, pe = price->x + (int)price->s.size() * 12 - 2;
        bool ok = name->x >= cx + 17 + 3 && ne + 4 <= price->x && pe <= ROW_X + ROW_W - 4;
        if (ok) fit++;
        else printf("        %s: name %d..%d, price %d..%d, disc ends %d\n", name->s.c_str(), name->x, ne, price->x, pe, cx + 17);
      } else printf("        %s: name or price not found\n", itemEntry(k).name);
    }
  }
  // v13b: the header. The wallet was size 4, louder than the MART title (size
  // 3); now no header string is larger than the title, and between the title
  // and the first row there are at most two lines (the wallet, "1 step = $1").
  {
    martPage = 0; emuClockStep(100);
    auto V = shot();
    int title = 0, maxHdr = 0, lines = 0; bool wallet = false;
    for (auto &t : V) {
      if (t.y < 20 || t.y >= 202) continue;            // above MART_ROW_Y(0)
      if (t.y < 90) { title = t.size > title ? t.size : title; continue; }
      lines++; if (t.size > maxHdr) maxHdr = t.size;
      if (t.s.find("99999") != std::string::npos) wallet = true;
      printf("        header: size %d y %d \"%s\"\n", t.size, t.y, t.s.c_str());
    }
    char hm[160];
    // v13e (nav B, D2): the title went to the strip ("MART"), so no header
    // line may be louder than the strip's size-2 name either
    snprintf(hm, sizeof hm, "the wallet is shown, no title over the content (size %d), and no header line over size 2 (max %d)", title, maxHdr);
    ck(wallet && title == 0 && maxHdr > 0 && maxHdr <= 2, hm);
    snprintf(hm, sizeof hm, "%d header lines between the title and the rows (<= 2)", lines);
    ck(lines >= 1 && lines <= 2, hm);
  }
  char m[200];
  snprintf(m, sizeof m, "%d of %d sellable items carry their picture, on its disc inside the row", drawn, n);
  ck(n >= 6 && drawn == n, m);
  int same = 0;
  for (auto a = art.begin(); a != art.end(); ++a)
    for (auto b = std::next(a); b != art.end(); ++b)
      if (a->second == b->second) { same++; printf("        %s and %s share a picture\n", itemEntry(a->first).name, itemEntry(b->first).name); }
  snprintf(m, sizeof m, "all %d pictures differ from each other (%d pairs alike)", (int)art.size(), same);
  ck(same == 0, m);
  snprintf(m, sizeof m, "%d of %d rows: the name right of the disc, >= 4 px before the price, both inside the row", fit, n);
  ck(fit == n, m);
  printf(fails ? "martart_test: %d FAILED\n" : "martart_test: all passed\n", fails);
  return fails ? 1 : 0;
}
