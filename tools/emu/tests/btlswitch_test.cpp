// v13c: the battle's switch screen reaches the whole squad. It drew and
// answered only cells 0-3 (`i < 4` in renderBattle and in battleTap) while a
// squad holds six, so the 5th and 6th could not be sent in mid-fight. This
// drives the real screen with a squad of six:
//   - all six cells are drawn (their name inside their own rect), wholly on
//     the glass (battle rects within r 221), and the hit areas tile: every
//     cell answers over its whole drawn rect, none overlap, and the bottom
//     row's band stops short of the strip's hit area (y >= 406)
//   - a tap on slot 5 and on slot 6 (index 4 and 5) switches that creature
//     in, by the finger path (battleTap), not by calling btlSwitchTo
//   - the one already out and a fainted one stay inert
// Every rectangle comes from the sketch (btlSwitchCellRect, btlSwitchIndexAt);
// the test keeps no copy of the layout.
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "party.h"
#include "battle.h"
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
extern Pet pet;
extern Party party;
extern Arduino_Canvas *gfx;
extern bool battleOpen;
extern uint8_t btlMenu, btlMsgCount, btlSquadN, btlSquadAt;
extern Combatant btlYou, btlSquad[];
void startTrainerBattle(uint8_t idx, bool hard);
void battleTap(int16_t x, int16_t y);
void btlSwitchCellRect(int i, int *x, int *y, int *w, int *h);
int btlSwitchIndexAt(int16_t x, int16_t y);

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }

struct Txt { int size, x, y; unsigned col; std::string s; };
static const char *LOG = "btlswitch_test.tlog";
static std::vector<Txt> shot() {
  remove(LOG);
  render();
  std::vector<Txt> out;
  FILE *f = fopen(LOG, "r");
  if (!f) return out;
  char line[512];
  while (fgets(line, sizeof line, f)) {
    Txt t; char buf[400] = {0}; int sx;
    if (sscanf(line, "%d\t%d\t%d\t%u\tw%d\t%399[^\n]", &t.size, &t.x, &t.y, &t.col, &sx, buf) == 6) { t.s = buf; out.push_back(t); continue; }
    if (sscanf(line, "%d\t%d\t%d\t%u\t%399[^\n]", &t.size, &t.x, &t.y, &t.col, buf) == 5) { t.s = buf; out.push_back(t); }
  }
  fclose(f);
  return out;
}

static const int FILL[5] = { 25, 149, 94, 143, 131 };
// A fresh trainer fight with the pet and five banked: a squad of six.
static void freshSix() {
  for (int i = 0; i < 5; i++) {
    PartyMon m;
    m.dex = FILL[i]; m.level = 40 + i * 5;
    m.ivAtk = m.ivDef = m.ivSpe = m.ivHp = 25;
    party.replaceAt(i, m);
  }
  startTrainerBattle(3, false);
  btlMsgCount = 0;
  btlMenu = 2;
  emuClockStep(4000);
  render();
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setenv("TP_TEXTLOG", LOG, 1);
  setup();
  emuFreezeClock(true);
  for (int i = 0; i < 4; i++) { loop(); emuClockStep(20); }
  pet.ageMinutes = 30 * MINUTES_PER_LEVEL;

  printf("== a squad of six, all on the switch sheet\n");
  freshSix();
  {
    char m[200];
    snprintf(m, sizeof m, "the squad holds six (%u)", btlSquadN);
    ck(battleOpen && btlSquadN == 6, m);
    // every cell drawn: its creature's name printed inside its own rect
    std::vector<Txt> t = shot();
    int drawn = 0; std::string miss;
    for (int i = 0; i < btlSquadN; i++) {
      int x, y, w, h; btlSwitchCellRect(i, &x, &y, &w, &h);
      const char *nm = (i == btlSquadAt) ? btlYou.name : btlSquad[i].name;
      // the names are bold (btlPrintBold): one print per letter, 12 px apart
      bool found = false;
      for (auto &q : t) {
        if (q.s.size() != 1 || q.s[0] != nm[0] || q.x < x || q.y < y || q.y + 7 * q.size > y + h) continue;
        bool all = true;
        for (int k = 1; nm[k] && all; k++) {
          if (nm[k] == ' ') continue;
          bool hit = false;
          for (auto &r : t) if (r.s.size() == 1 && r.s[0] == nm[k] && r.y == q.y && r.x == q.x + 12 * k) hit = true;
          all = hit;
        }
        int right = q.x + 12 * (int)strlen(nm);
        if (all && right <= x + w) found = true;
      }
      if (found) drawn++; else { miss += " "; miss += std::to_string(i + 1); }
    }
    snprintf(m, sizeof m, "%d of %u cells show their creature's name inside the cell%s%s", drawn, btlSquadN,
             miss.empty() ? "" : " -- missing slot", miss.c_str());
    ck(drawn == 6, m);
    // on the glass: the 45-degree point of each rounded corner (r 10) within r 221
    int off = 0;
    for (int i = 0; i < 6; i++) {
      int x, y, w, h; btlSwitchCellRect(i, &x, &y, &w, &h);
      int in = 3;
      int xs[2] = { x + in, x + w - 1 - in }, ys[2] = { y + in, y + h - 1 - in };
      for (int a = 0; a < 2; a++) for (int b = 0; b < 2; b++) {
        float dx = xs[a] + 0.5f - 233, dy = ys[b] + 0.5f - 233;
        if (dx * dx + dy * dy > 221.0f * 221.0f) off++;
      }
    }
    ck(off == 0, "every cell's corners inside r 221");
    // hit areas: each cell answers over its whole drawn rect, no pixel answers
    // for two, and nothing at or below the strip's hit area (y >= 406) answers
    int whole = 0, low = 0, lowest = 0;
    for (int i = 0; i < 6; i++) {
      int x, y, w, h; btlSwitchCellRect(i, &x, &y, &w, &h);
      bool all = true;
      for (int yy = y; yy < y + h; yy++) for (int xx = x; xx < x + w; xx++)
        if (btlSwitchIndexAt((int16_t)xx, (int16_t)yy) != i) all = false;
      if (all) whole++;
    }
    for (int yy = 0; yy < 466; yy++) for (int xx = 0; xx < 466; xx++)
      if (btlSwitchIndexAt((int16_t)xx, (int16_t)yy) >= 0) { if (yy >= 396) low++; if (yy > lowest) lowest = yy; }
    snprintf(m, sizeof m, "%d of 6 cells answer over their whole drawn rect", whole);
    ck(whole == 6, m);
    snprintf(m, sizeof m, "the lowest row's hit band ends at y %d, short of the strip's hit area (406)", lowest);
    ck(low == 0 && lowest < 396, m);
    // drawn cells do not overlap each other
    int ov = 0;
    for (int i = 0; i < 6; i++) for (int j = i + 1; j < 6; j++) {
      int x1, y1, w1, h1, x2, y2, w2, h2;
      btlSwitchCellRect(i, &x1, &y1, &w1, &h1); btlSwitchCellRect(j, &x2, &y2, &w2, &h2);
      if (x1 < x2 + w2 && x2 < x1 + w1 && y1 < y2 + h2 && y2 < y1 + h1) ov++;
    }
    ck(ov == 0, "no two cells overlap");
  }

  printf("== slots 5 and 6 switch in, by a tap\n");
  for (int slot = 4; slot < 6; slot++) {
    freshSix();
    int x, y, w, h; btlSwitchCellRect(slot, &x, &y, &w, &h);
    char want[16]; snprintf(want, sizeof want, "%s", btlSquad[slot].name);
    uint8_t was = btlSquadAt;
    battleTap((int16_t)(x + w / 2), (int16_t)(y + h / 2));
    char m[200];
    snprintf(m, sizeof m, "a tap on slot %d sends in %s (out: slot %u, %s; was slot %u)", slot + 1, want,
             btlSquadAt + 1, btlYou.name, was + 1);
    ck(btlSquadAt == slot && !strcmp(btlYou.name, want) && btlMenu == 0, m);
  }

  printf("== the one already out, and a fainted one, stay inert\n");
  {
    freshSix();
    int x, y, w, h; btlSwitchCellRect(0, &x, &y, &w, &h);
    battleTap((int16_t)(x + w / 2), (int16_t)(y + h / 2));
    ck(btlSquadAt == 0 && btlMenu == 2, "tapping the active creature changes nothing");
    freshSix();
    btlSquad[5].hp = 0;
    btlSwitchCellRect(5, &x, &y, &w, &h);
    battleTap((int16_t)(x + w / 2), (int16_t)(y + h / 2));
    ck(btlSquadAt == 0 && btlMenu == 2, "tapping a fainted slot 6 changes nothing");
  }

  printf("%s\n", fails ? "FAILURES" : "btlswitch_test: all passed");
  return fails ? 1 : 0;
}
