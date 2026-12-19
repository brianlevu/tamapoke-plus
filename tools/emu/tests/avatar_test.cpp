// The five characters: the table, the picker, picking, and what old and new
// saves load as. Drives the real setup()/loop()/handleTouch() and the serial
// console, the way touch_test and power_test do.
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "avatars.h"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include <unistd.h>
uint32_t g_seed=3; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX=0,g_touchY=0; volatile bool g_touchDown=false;

static std::vector<std::string> gIn;
static size_t gAt = 0;
int FakeSerial::available(){ return gAt < gIn.size() ? 1 : 0; }
String FakeSerial::readStringUntil(char){
  if (gAt >= gIn.size()) return String("");
  return String(gIn[gAt++].c_str());
}
void FakeESP::restart(){}

void setup(); void loop(); void handleSerial();
extern Pet pet;
extern bool playerOpen, avatarPickOpen, kbOpen;
extern uint8_t playerPage;
uint8_t uiCurrentScreen();
extern const char *const SCREEN_NAME[];
void uiAvatarCell(int i, int *x, int *y, int *w, int *h);
void uiAvatarTile(int i, int *x, int *y, int *s);
uint16_t uiAvatarTileBg();
int uiAvatarRingPx();
int uiSafeHalfWidthFor(int y0, int y1);
static std::string scr() { return SCREEN_NAME[uiCurrentScreen()]; }
extern Arduino_Canvas *gfx;
static uint16_t fbpx(int x, int y) { return gfx->buffer()[y * 466 + x]; }

static int bad=0;
static void ck(bool ok,const char*w){printf("%s  %s\n",ok?"PASS":"FAIL",w); if(!ok)bad++;}

static void pump(int n) { for (int i = 0; i < n; i++) { usleep(30000); loop(); } }
static void click(int x, int y) {
  g_touchX = x; g_touchY = y; g_touchDown = true; emuFireInterrupt(); pump(5);
  g_touchDown = false; emuFireInterrupt(); pump(3);
}
// How many times the last flushed frame printed exactly `text` (TP_TEXTLOG).
static const char *TL = "avatar_test_text.log";
static int printedTimes(const char *text) {
  FILE *f = fopen(TL, "r");
  if (!f) return -1;
  int n = 0; char line[512];
  while (fgets(line, sizeof line, f)) {
    line[strcspn(line, "\n")] = 0;
    const char *t = strrchr(line, '\t');
    if (t && !strcmp(t + 1, text)) n++;
  }
  fclose(f);
  return n;
}
static void cellCentre(int i, int *x, int *y) {
  int tx, ty, ts; uiAvatarTile(i, &tx, &ty, &ts);
  *x = tx + ts / 2; *y = ty + ts / 2;      // the middle of the tile
}

// WCAG 2 contrast between two RGB565 colours, expanded to 8 bits per channel
// the way the panel shows them.
static double lum565(uint16_t c) {
  double ch[3] = { ((c >> 11) & 31) * 255.0 / 31, ((c >> 5) & 63) * 255.0 / 63, (c & 31) * 255.0 / 31 };
  for (double &v : ch) { v /= 255; v = v <= 0.03928 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4); }
  return 0.2126 * ch[0] + 0.7152 * ch[1] + 0.0722 * ch[2];
}
// CIE76 colour difference in L*a*b* (D65): how different two colours LOOK,
// hue included -- the contrast ratio above sees brightness only, which is how
// BOM's blue passed at 1.07:1 against the slate while reading as the same grey.
static void lab565(uint16_t c, double *L, double *A, double *B) {
  double ch[3] = { ((c >> 11) & 31) * 255.0 / 31, ((c >> 5) & 63) * 255.0 / 63, (c & 31) * 255.0 / 31 };
  for (double &v : ch) { v /= 255; v = v <= 0.04045 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4); }
  double X = (0.4124 * ch[0] + 0.3576 * ch[1] + 0.1805 * ch[2]) / 0.95047;
  double Y = 0.2126 * ch[0] + 0.7152 * ch[1] + 0.0722 * ch[2];
  double Z = (0.0193 * ch[0] + 0.1192 * ch[1] + 0.9505 * ch[2]) / 1.08883;
  auto f = [](double t) { return t > 0.008856 ? cbrt(t) : 7.787 * t + 16.0 / 116; };
  *L = 116 * f(Y) - 16; *A = 500 * (f(X) - f(Y)); *B = 200 * (f(Y) - f(Z));
}
static double deltaE(uint16_t a, uint16_t b) {
  double l1, a1, b1, l2, a2, b2; lab565(a, &l1, &a1, &b1); lab565(b, &l2, &a2, &b2);
  return sqrt((l1 - l2) * (l1 - l2) + (a1 - a2) * (a1 - a2) + (b1 - b2) * (b1 - b2));
}
static double contrast(uint16_t a, uint16_t b) {
  double la = lum565(a), lb = lum565(b);
  if (la < lb) { double t = la; la = lb; lb = t; }
  return (la + 0.05) / (lb + 0.05);
}
static std::string runConsole(const std::vector<std::string> &lines){
  gIn = lines; gAt = 0;
  char path[] = "avatar_test_outXXXXXX";
  int fd = mkstemp(path);
  if (fd < 0) return "";
  fflush(stdout);
  int saved = dup(fileno(stdout));
  dup2(fd, fileno(stdout));
  while (gAt < gIn.size()) handleSerial();
  fflush(stdout);
  dup2(saved, fileno(stdout));
  close(saved);
  lseek(fd, 0, SEEK_SET);
  std::string out; char b[4096]; ssize_t n;
  while ((n = read(fd, b, sizeof(b))) > 0) out.append(b, (size_t)n);
  close(fd); remove(path);
  return out;
}

int main(){
  setvbuf(stdout, nullptr, _IONBF, 0);
  setenv("TP_TEXTLOG", TL, 1);

  // ---- the table: five, in the owner's order, two sprites, one rim
  static const char *const WANT[] = { "DENIS", "DAMELI", "BOM", "LEIA", "AIDAN" };
  static const bool GIRL[] = { false, true, false, true, false };
  ck(AVATAR_COUNT == 5, "there are exactly 5 characters");
  bool order = AVATAR_COUNT == 5;
  for (int i = 0; i < AVATAR_COUNT && order; i++)
    if (strcmp(AVATARS[i].name, WANT[i]) || AVATARS[i].girl != GIRL[i]) order = false;
  ck(order, "in order: DENIS (boy), DAMELI (girl), BOM (boy), LEIA (girl), AIDAN (boy)");
  bool twoSprites = true;
  for (int i = 0; i < AVATAR_COUNT; i++)
    if (AVATARS[i].idx != AVATARS[GIRL[i] ? 1 : 0].idx) twoSprites = false;
  ck(twoSprites && AVATARS[0].idx != AVATARS[1].idx, "drawn from one boy sprite and one girl sprite");
  bool colours = true;
  for (int i = 0; i < AVATAR_COUNT; i++)
    for (int j = i + 1; j < AVATAR_COUNT; j++)
      if (AVATARS[i].pal[1] == AVATARS[j].pal[1]) colours = false;
  ck(colours, "each in its own colour");

  // ---- every character stands off the picker tile, with no rim
  // An EDGE pixel is an opaque one with a transparent (or off-sprite) pixel
  // beside it, above or below: what shares a side with the tile. Each must be
  // 3:1 against it, whatever palette index it is. (Diagonal-only neighbours
  // are excluded on purpose: both sprites have clothing and face pixels at
  // the outline's stair-step corners, which meet the tile at a single point
  // while the outline still lies on both their sides.) And the clothing (index 1) must read as
  // itself: 3:1 against the tile, or 3:1 against the outline that bounds it.
  // AIDAN's black can only manage the first, which is the point.
  uint16_t tile = uiAvatarTileBg();
  for (int i = 0; i < AVATAR_COUNT; i++) {
    const AvatarArt &a = AVATARS[i];
    double worst = 99; int edges = 0;
    for (int r = 0; r < AVATAR_PX; r++)
      for (int c = 0; c < AVATAR_PX; c++) {
        uint8_t v = a.idx[r * AVATAR_PX + c];
        if (v == 0xFF) continue;
        bool edge = false;
        static const int DR[4] = { 1, -1, 0, 0 }, DC[4] = { 0, 0, 1, -1 };
        for (int d = 0; d < 4; d++) {
          int rr = r + DR[d], cc = c + DC[d];
          if (rr < 0 || rr >= AVATAR_PX || cc < 0 || cc >= AVATAR_PX ||
              a.idx[rr * AVATAR_PX + cc] == 0xFF) edge = true;
        }
        if (edge) { worst = fmin(worst, contrast(a.pal[v], tile)); edges++; }
      }
    char what[200];
    snprintf(what, sizeof what, "%s: every edge pixel is >= 3:1 against the tile 0x%04X (worst %.2f:1)",
             a.name, tile, worst);
    ck(edges >= 30 && worst >= 3.0, what);
    double ct = contrast(a.pal[1], tile), co = contrast(a.pal[1], a.pal[0]);
    snprintf(what, sizeof what, "%s: the clothing reads (%.2f:1 vs the tile, %.2f:1 vs the outline)",
             a.name, ct, co);
    ck(ct >= 3.0 || co >= 3.0, what);
  }
  ck(contrast(AVATARS[4].pal[1], tile) >= 3.0, "AIDAN's black clothing is >= 3:1 against the tile on its own");
  // and every colour LOOKS different from the tile and from each other
  for (int i = 0; i < AVATAR_COUNT; i++) {
    char what[160];
    double d = deltaE(AVATARS[i].pal[1], tile);
    snprintf(what, sizeof what, "%s: the clothing is dE >= 35 from the tile (%.1f)", AVATARS[i].name, d);
    ck(d >= 35, what);
    for (int j = i + 1; j < AVATAR_COUNT; j++) {
      double e = deltaE(AVATARS[i].pal[1], AVATARS[j].pal[1]);
      snprintf(what, sizeof what, "%s vs %s: dE >= 35 apart (%.1f)", AVATARS[i].name, AVATARS[j].name, e);
      ck(e >= 35, what);
    }
  }
  ck(AVATAR_DEFAULT == 0, "the default character is DENIS");

  // ---- a new game is DENIS
  setup();
  pump(3);
  ck(pet.avatar == 0 && !strcmp(pet.trainerName, "DENIS"), "a new game starts as DENIS, named DENIS");

  // ---- the picker: every cell a finger-sized tap target, apart; every tile
  // and name drawn inside the glass
  bool fit = true, big = true, apart = true, names = true, inTile = true, glass = true;
  for (int i = 0; i < AVATAR_COUNT; i++) {
    int x, y, w, h; uiAvatarCell(i, &x, &y, &w, &h);
    int tx, ty, ts; uiAvatarTile(i, &tx, &ty, &ts);
    int half = uiSafeHalfWidthFor(ty, y + h);
    if (tx < 233 - half || tx + ts > 233 + half) fit = false;
    if (w < 110 || h < 110) big = false;                // about a fingertip, UI_TAP_FINGER-ish
    if (tx < x || tx + ts > x + w || ty < y || ty + ts > y + h) inTile = false;
    if ((int)strlen(AVATARS[i].name) * 12 > ts) names = false;  // size-2 name under its tile
    // the whole hit cell is somewhere a finger can touch: inside the round glass
    for (int cy : { y, y + h }) for (int cx : { x, x + w })
      if ((cx - 233) * (cx - 233) + (cy - 233) * (cy - 233) > 233 * 233) glass = false;
    for (int j = i + 1; j < AVATAR_COUNT; j++) {
      int a, b, c, d; uiAvatarCell(j, &a, &b, &c, &d);
      if (x < a + c && a < x + w && y < b + d && b < y + h) apart = false;
    }
  }
  ck(fit, "every picker tile and name lies inside uiSafeHalfWidthFor() of its rows");
  ck(big, "every tap cell is at least 110 px each way");
  ck(inTile, "and contains its drawn tile");
  ck(glass, "and lies inside the round glass");
  ck(apart, "no two cells overlap");
  ck(names, "every name fits under its tile");

  // ---- picking, by touch
  playerOpen = true; playerPage = 0; avatarPickOpen = false;
  pump(2);
  click(233, 100);                       // the avatar on the player card
  ck(scr() == "avpick", "tapping the avatar on the player card opens the picker");
  {
    // the selection ring must not touch the name under its tile
    pump(3);
    int tx, ty, ts; uiAvatarTile(pet.avatar % AVATAR_COUNT, &tx, &ty, &ts);
    FILE *f = fopen(TL, "r"); int ny = -1; char line[512];
    while (f && fgets(line, sizeof line, f)) {
      int sz, x, y; unsigned col; char t[64];
      if (sscanf(line, "%d\t%d\t%d\t%u\t%63s", &sz, &x, &y, &col, t) == 5 &&
          !strcmp(t, AVATARS[pet.avatar % AVATAR_COUNT].name)) ny = y;
    }
    if (f) fclose(f);
    char what[160];
    snprintf(what, sizeof what, "the selected name (y %d) sits >= 4 px below the ring (ends y %d)",
             ny, ty + ts + uiAvatarRingPx() - 1);
    ck(ny >= ty + ts + uiAvatarRingPx() - 1 + 4, what);
  }
  {
    // MEASURED ON THE RENDERED PIXELS (the visual gate's two findings on v11):
    // the gap between the selection ring and the name under it, and BOM's
    // colours against the tile. Constants in the source said 5 px and dE 45
    // while the panel showed a cramped name and a blue at 1.35:1.
    uint8_t keep = pet.avatar;
    pet.avatar = 2;                       // BOM selected: ring and name both drawn
    pump(3);
    int tx, ty, ts; uiAvatarTile(2, &tx, &ty, &ts);
    uint16_t bg = fbpx(tx - 14, ty + ts / 2);   // page background, between tiles
    auto inkRow = [&](int y) {
      for (int x = tx; x < tx + ts; x++) if (fbpx(x, y) != bg) return true;
      return false;
    };
    int y = ty + ts;
    while (y < ty + ts + 60 && inkRow(y)) y++;    // the ring under the tile
    int ringEnd = y;
    while (y < ty + ts + 60 && !inkRow(y)) y++;   // blank rows
    int gap = y - ringEnd;
    char what[200];
    snprintf(what, sizeof what, "rendered: the ring ends at y %d and the name starts %d px below it (>= 10)",
             ringEnd - 1, gap);
    ck(gap >= 10 && y < ty + ts + 60, what);
    // every colour BOM's sprite is drawn in, against the tile it is drawn on
    // (with someone else selected, so the check badge is not on this tile)
    pet.avatar = 0;
    pump(3);
    uint16_t tile = fbpx(tx + ts / 2, ty + 4);
    std::vector<std::pair<uint16_t, int>> seen;
    for (int yy = ty; yy < ty + ts; yy++)
      for (int xx = tx; xx < tx + ts; xx++) {
        uint16_t c = fbpx(xx, yy);
        if (c == tile) continue;
        bool f = false;
        for (auto &e : seen) if (e.first == c) { e.second++; f = true; }
        if (!f) seen.push_back({ c, 1 });
      }
    double worst = 99; uint16_t wc = 0; int colours = 0;
    for (auto &e : seen) {
      if (e.second < 20) continue;        // anti-aliasing-sized specks are not a colour
      colours++;
      double c = contrast(e.first, tile);
      if (c < worst) { worst = c; wc = e.first; }
    }
    snprintf(what, sizeof what, "rendered: each of BOM's %d colours is >= 3:1 against the tile (worst %.2f, 0x%04X)",
             colours, worst, wc);
    ck(colours >= 3 && worst >= 3.0, what);
    pet.avatar = keep;
    pump(2);
  }
  int px, py; cellCentre(3, &px, &py);
  click(px, py);
  ck(pet.avatar == 3 && !strcmp(pet.trainerName, "LEIA"), "tapping LEIA sets the avatar to LEIA and the name to LEIA");
  ck(scr() == "player", "and goes back to the player card");
  {
    Pet p; p.begin();
    ck(p.avatar == 3 && !strcmp(p.trainerName, "LEIA"), "and both survive a reload");
  }
  pump(4);
  ck(printedTimes("LEIA") == 1, "the player card prints LEIA once, not as name and caption both");
  // anywhere but a cell backs out and changes nothing
  click(233, 100);
  bool reopened = scr() == "avpick";
  click(233, 400);
  ck(reopened && scr() == "player" && pet.avatar == 3, "a tap off the cells backs out of the picker unchanged");
  // swipe down backs out too
  click(233, 100);
  bool wasOpen = scr() == "avpick";
  g_touchX = 233; g_touchY = 150; g_touchDown = true; emuFireInterrupt(); pump(2);
  g_touchY = 300; emuFireInterrupt(); pump(2);
  g_touchDown = false; emuFireInterrupt(); pump(3);
  ck(wasOpen && scr() == "player", "a swipe down backs out of the picker to the player card");

  // ---- the keyboard rename still works after a pick
  click(233, 50);                        // the name at the top of the player card
  ck(kbOpen, "tapping the name still opens the keyboard");
  kbOpen = false;
  pet.renameTrainer("ZED");
  {
    Pet p; p.begin();
    ck(p.avatar == 3 && !strcmp(p.trainerName, "ZED"), "a rename after a pick keeps the character and the new name");
  }
  pump(4);
  // v13d (D8): one name per card. The caption named the character under a
  // title naming the trainer -- two people on one card, to a child
  ck(scr() == "player" && printedTimes("ZED") == 1 && printedTimes("LEIA") == 0,
     "renamed, the card shows the name ZED and no character caption");

  // ---- the console picks the same way
  std::string o = runConsole({"AVATAR 2", "STATS"});
  ck(pet.avatar == 2 && !strcmp(pet.trainerName, "BOM") && o.find("trainer=BOM avatar=2(BOM)") != std::string::npos,
     "AVATAR 2 picks BOM, and STATS says so");

  // ---- an old save: index 7, from the eight-avatar table
  pet.renameTrainer("ZED");
  pet.avatar = 7;
  pet.saveNow();
  {
    Pet p; p.begin();
    ck(p.avatar < AVATAR_COUNT && p.avatar == AVATAR_DEFAULT,
       "a saved avtr of 7 loads as a valid character (DENIS)");
    ck(!strcmp(p.trainerName, "ZED"), "and the save keeps its own trainer name");
  }
  Preferences raw; raw.begin("tamapoke", false); raw.putUChar("avtr", 6); raw.end();
  {
    Pet p; p.begin();
    ck(p.avatar < AVATAR_COUNT, "so does an avtr key of 6 written on its own");
  }

  remove(TL);
  // ---- the misspelling: a save named DAMLIE (v10) loads as DAMELI; nothing else is renamed
  for (const char *nm : { "DAMLIE", "DAMLIEX", "damlie", "ZED" }) {
    pet.renameTrainer(nm);
    pet.saveNow();
    Pet p; p.begin();
    const char *want = strcmp(nm, "DAMLIE") ? nm : "DAMELI";
    char what[120];
    snprintf(what, sizeof what, "a save named %s loads as %s (got %s)", nm, want, p.trainerName);
    ck(!strcmp(p.trainerName, want), what);
    Pet q; q.begin();
    if (!strcmp(nm, "DAMLIE")) ck(!strcmp(q.trainerName, "DAMELI"), "and stays DAMELI on the next load");
  }
  ck(!strcmp(AVATARS[1].name, "DAMELI"), "character 2 is spelt DAMELI");

  printf("%s\n", bad ? "FAILURES" : "all good");
  return bad ? 1 : 0;
}
