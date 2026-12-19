// v13d: the owner's sign-offs (D3 feed row, D4 minigame exit + hint, D5 gym
// and medal pictures, D8 one name per card, D1 nav-mock tray) and the
// consistency fixes that came with them. Every check asks the firmware's own
// geometry functions; none restates a layout.
#include <cmath>
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "party.h"
#include "inventory.h"
#include "items.h"
#include "trainers.h"
#include "battle.h"
#include "species.h"
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <set>
#include <vector>
#include <algorithm>
uint32_t g_seed = 7; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0; volatile bool g_touchDown = false;
void FakeESP::restart() { exit(0); }
int FakeSerial::available() { return 0; }
String FakeSerial::readStringUntil(char) { return String(""); }
void setup(); void render(); void loop();
void emuFreezeClock(bool on); void emuClockStep(uint32_t ms);
void onTap(int16_t x, int16_t y);
extern Pet pet;
extern Party party;
extern Inventory bag;
extern Arduino_Canvas *gfx;
void uiTileGo(int i);
struct Btn { int16_t cx, cy; const char *const *icon; };
struct PetBox { int16_t x, y, w, h; };
extern PetBox gPetBox;
extern Btn buttons[4];
extern uint32_t feedMenuUntil;
extern bool gameOpen, sackOpen, spdOpen, gymOpen, gymPick, playerOpen, bagOpen;
extern uint32_t gameUntil, spdUntil;
extern float ballX, ballY, ballVX, ballVY;
extern int16_t spdX, spdY;
extern uint8_t gymRegion, btlMenu, btlBagPage, playerPage;
extern bool gNight;
void uiButtonAt(int i, int *cx, int *cy, int *half);
uint16_t uiDisabledInk(); uint16_t uiSleepTileFill();
void uiDoneChipRect(int *x, int *y, int *w, int *h);
void uiNavBackRect(int *x, int *y, int *w, int *h);
bool uiDoneChipAt(int16_t x, int16_t y);
void startGame(); void startSpeedGame(); void spdSpawn();
void gameTap(int16_t x, int16_t y); void spdTap(int16_t x, int16_t y);
bool spdTargetOnDone(int x, int y);
bool uiGameHintOn(uint32_t until, uint32_t dur);
void uiGymRowText(int i, uint8_t idx, int *nameX1, int *lvX0);
void gymRowRect(int i, int *x, int *y, int *w, int *h);
void uiGymBadgeCenter(int i, int *cx, int *cy);
void uiMedalCellRect(int i, int *x, int *y, int *w, int *h);
uint8_t uiPlayerMedalsPage();
void uiPlayerAvatarRim(int *x, int *y, int *w, int *h);
uint16_t uiKbKeyFill(int i);
void uiBagIconCenter(int row, int *cx, int *cy);
void uiLanAgainRect(int *x, int *y, int *w, int *h);
void startTrainerBattle(uint8_t idx, bool hard);
void battleTap(int16_t x, int16_t y);
void btlMenuCellRect(int i, int *x, int *y, int *w, int *h);
int btlBagCellItem(int cell);
void btlSwitchCellRect(int i, int *x, int *y, int *w, int *h);
extern Combatant btlSquad[TRAINER_TEAM_MAX + 1];
extern uint8_t btlSquadN, btlSquadAt;
uint8_t btlBagUsable(); uint8_t btlBagPages();
bool uiHomeTrayDark();

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }
static uint16_t px(int x, int y) { return gfx->buffer()[y * 466 + x]; }
static int countIn(int x0, int y0, int x1, int y1, uint16_t c) {
  int n = 0;
  for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) if (px(x, y) == c) n++;
  return n;
}
static void closeAll() {
  gameOpen = sackOpen = spdOpen = gymOpen = gymPick = playerOpen = bagOpen = false;
  feedMenuUntil = 0;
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
  pet.fullness = pet.joy = pet.energy = pet.hygiene = 60;
  for (int i = 0; i < 3; i++) loop();

  // --- disabled care tiles keep their picture, in the disabled ink
  {
    pet.toggleLight();                       // asleep: only LIGHT is live
    render();
    int least = 1 << 30;
    for (int i = 0; i < 4; i++) {
      if (i == 1) continue;                  // LIGHT
      int cx, cy, h; uiButtonAt(i, &cx, &cy, &h);
      int n = countIn(cx - h, cy - h, cx + h, cy + h, uiDisabledInk());
      if (n < least) least = n;
    }
    char m[160];
    snprintf(m, sizeof m, "asleep, each disabled care tile still draws its picture in the disabled ink (fewest %d px)", least);
    ck(least >= 150, m);
    // v13l (proxy flag B): asleep, every tile is a flat dark plate with NO rim,
    // and the dimmed picture still reads on it (>= 3:1, WCAG non-text)
    int rims = 0, plates = 0;
    for (int i = 0; i < 4; i++) {
      int cx, cy, h; uiButtonAt(i, &cx, &cy, &h);
      const uint16_t *fb = gfx->buffer();
      for (int x = cx - h / 2; x <= cx + h / 2; x++) {    // the top and bottom edge rows
        if (fb[(cy - h) * 466 + x] != uiSleepTileFill()) rims++;
        if (fb[(cy + h - 1) * 466 + x] != uiSleepTileFill()) rims++;
      }
      if (fb[(cy - h + 6) * 466 + cx - h + 10] == uiSleepTileFill()) plates++;   // inside a corner
    }
    snprintf(m, sizeof m, "asleep, the four tiles are flat plates (%d of 4) with no rim (%d edge px not the plate)", plates, rims);
    ck(plates == 4 && rims == 0, m);
    auto lum = [](uint16_t c) {
      double v[3] = { ((c >> 11) & 31) / 31.0, ((c >> 5) & 63) / 63.0, (c & 31) / 31.0 };
      for (double &x : v) x = x <= 0.03928 ? x / 12.92 : pow((x + 0.055) / 1.055, 2.4);
      return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2];
    };
    double a = lum(uiDisabledInk()), b = lum(uiSleepTileFill());
    double cr = (fmax(a, b) + 0.05) / (fmin(a, b) + 0.05);
    snprintf(m, sizeof m, "the dimmed picture reads on its plate (%.2f:1, >= 4.5 since v13q) and is dimmer than awake ink", cr);
    ck(cr >= 4.5 && a < lum(0xFFFF), m);
    pet.toggleLight();
    render();
  }

  // --- D3: the foods are the care row; a tile tap feeds and closes it
  {
    int cx, cy; uiButtonAt(0, &cx, &cy, nullptr);
    render();
    std::vector<uint16_t> before(gfx->buffer(), gfx->buffer() + 466 * 466);
    feedMenuUntil = millis() + 6000;
    render();
    // the tiles change; the pet does not (no tray over it any more). The
    // side tabs and the axis name go while the choice is open, as under any
    // modal (uiTileCovered), so the rest of the frame is not compared.
    int changed = 0, onPet = 0;
    int bx, by, bh; uiButtonAt(1, &bx, &by, &bh);
    for (int i = 0; i < 4; i++) { int tx, ty, th; uiButtonAt(i, &tx, &ty, &th);
      for (int y = ty - th; y < ty + th; y++) for (int x = tx - th; x < tx + th; x++)
        if (before[y * 466 + x] != px(x, y)) changed++; }
    // the pet animates frame to frame, so "not covered" is measured as no
    // NEW white over its box (the old floating tray was a white plate there)
    int w0 = 0, w1 = 0;
    for (int y = gPetBox.y; y < gPetBox.y + gPetBox.h; y++) for (int x = gPetBox.x; x < gPetBox.x + gPetBox.w; x++) {
      if (x < 0 || x >= 466 || y < 0 || y >= 466) continue;
      if (before[y * 466 + x] == 0xFFFF) w0++;
      if (px(x, y) == 0xFFFF) w1++;
    }
    onPet = w1 - w0;
    char m[200];
    snprintf(m, sizeof m, "opening the feed choice changes the care tiles (%d px) and lays no plate over the pet (%d -> %d white px in its %dx%d box)", changed, w0, w1, gPetBox.w, gPetBox.h);
    ck(changed > 400 && onPet < 40 && gPetBox.w > 40, m);
    uint8_t f0 = pet.fullness;
    onTap((int16_t)bx, (int16_t)by);         // the blue berry, in tile 1
    ck(feedMenuUntil == 0 && (pet.fullness > f0 || pet.eating()), "tapping tile 1 while the choice is open feeds and closes it");
    closeAll(); render();
  }

  // --- D4: DONE is BACK -- same rect, a cream pill in BACK's place
  {
    int a[4], b[4];
    uiDoneChipRect(&a[0], &a[1], &a[2], &a[3]); uiNavBackRect(&b[0], &b[1], &b[2], &b[3]);
    ck(!memcmp(a, b, sizeof a), "the minigames' DONE hit rect is BACK's hit rect");
    pet.energy = 90;
    startSpeedGame();
    render();
    int run = 0, best = 0;
    for (int y = a[1]; y < 466; y++) { if (px(183, y) == 0xF77C) { run++; if (run > best) best = run; } else run = 0; }
    char m[160];
    snprintf(m, sizeof m, "the speed game draws DONE as a cream plate in BACK's spot (%d px tall at x 183, left of the word)", best);
    ck(best >= 30, m);
    // every target is clear of DONE: 3000 spawns
    int on = 0;
    for (int i = 0; i < 3000; i++) { spdSpawn(); if (spdTargetOnDone(spdX, spdY)) on++; }
    snprintf(m, sizeof m, "3000 reaction targets, none whose tap disc reaches DONE (%d did)", on);
    ck(on == 0, m);
    // and the check itself can say yes
    ck(spdTargetOnDone(a[0] + a[2] / 2, a[1] + 10), "a target placed on DONE is seen as on it");
    // the 2 s picture hint, then not
    spdSpawn();
    int sx = spdX, sy = spdY;
    bool on0 = uiGameHintOn(spdUntil, 15000);
    render();
    std::vector<uint16_t> withHint(gfx->buffer(), gfx->buffer() + 466 * 466);
    spdUntil -= 2100;                        // 2.1 s into the game, same target
    bool on1 = uiGameHintOn(spdUntil, 15000);
    render();
    int diff = 0;
    for (int y = sy - 30; y < sy + 80 && y < 466; y++) for (int x = sx - 40; x < sx + 50; x++)
      if (y >= 0 && x >= 0 && x < 466 && withHint[y * 466 + x] != px(x, y)) diff++;
    snprintf(m, sizeof m, "a picture hint at the target for the first 2 s only (on %d, after %d, %d px differ)", on0, on1, diff);
    ck(on0 && !on1 && diff > 300, m);
    spdTap((int16_t)(a[0] + a[2] / 2), (int16_t)(a[1] + a[3] / 2));
    ck(!spdOpen, "tapping DONE leaves the speed game");
    closeAll();
  }
  {
    int a[4]; uiDoneChipRect(&a[0], &a[1], &a[2], &a[3]);
    pet.energy = 90;
    startGame();
    ballX = 233; ballY = 350; ballVX = ballVY = 0;   // a low ball, just over DONE
    gameTap(233, 440);                       // a miss under it, inside DONE
    ck(gameOpen, "the ball game: a near miss under a low ball does not end the game");
    ballY = 120;
    gameTap(233, 440);
    ck(!gameOpen, "the ball game: DONE still works when the ball is away");
    closeAll();
  }

  // --- D5: the gym rows -- name clear of the level in every region, green when beaten
  {
    int worst = 999; char where[64] = "";
    for (uint8_t r = 0; r < GYM_REGIONS; r++) {
      gymRegion = r;
      for (int idx = 0; idx < TRAINER_COUNT; idx++) {
        int n1, l0; uiGymRowText(idx % 5, (uint8_t)idx, &n1, &l0);
        if (l0 - n1 < worst) { worst = l0 - n1; snprintf(where, sizeof where, "region %d leader %d", r, idx); }
      }
    }
    char m[160];
    snprintf(m, sizeof m, "every gym row's name ends >= 8 px before its level, all regions (closest %d px, %s)", worst, where);
    ck(worst >= 8, m);
    gymRegion = 0;
    pet.badges = 0x03;                       // Brock and Misty beaten, Surge open
    gymOpen = true; gymPick = false;
    render();
    int x, y, w, h; gymRowRect(0, &x, &y, &w, &h);
    int g0 = countIn(x + 4, y + 4, x + w - 4, y + h - 4, 0x5DCD);
    gymRowRect(2, &x, &y, &w, &h);
    int g1 = countIn(x + 4, y + 4, x + w - 4, y + h - 4, 0x5DCD);
    snprintf(m, sizeof m, "a beaten gym row is a green cell (%d px), an unbeaten one is not (%d px)", g0, g1);
    ck(g0 > 2000 && g1 == 0, m);
    // the badge is in colour beaten, grey not
    auto chroma = [&](int i) {
      int cx, cy; uiGymBadgeCenter(i, &cx, &cy); int c = 0;
      for (int yy = cy - 16; yy < cy + 16; yy++) for (int xx = cx - 16; xx < cx + 16; xx++) {
        uint16_t p = px(xx, yy);
        int r = (p >> 11) << 3, g = ((p >> 5) & 63) << 2, b = (p & 31) << 3;
        int mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b));
        if (mx - mn > 40 && p != 0x5DCD) c++;
      }
      return c;
    };
    int c0 = chroma(1), c2 = chroma(2);     // Brock's own badge is grey stone: use Misty's
    snprintf(m, sizeof m, "Misty's badge (beaten) is in colour (%d px), Surge's (not) is grey (%d px)", c0, c2);
    ck(c0 > 0 && c2 == 0, m);
    pet.badges = 0;
    closeAll();
  }

  // --- D5: the medal case -- a coloured picture earned, a grey one not
  {
    pet.medals = 0x01;                       // Lv.10 only
    playerOpen = true; playerPage = uiPlayerMedalsPage();
    render();
    auto coloured = [&](int i) {
      int x, y, w, h; uiMedalCellRect(i, &x, &y, &w, &h); int c = 0;
      for (int yy = y + 4; yy < y + h - 4; yy++) for (int xx = x + 6; xx < x + 46; xx++) {
        uint16_t p = px(xx, yy);
        if (p == 0x5DCD || p == 0xDE97 || p == 0x2946 || p == 0x5AA8) continue;   // cell, track, ink, soft ink
        c++;
      }
      return c;
    };
    int e = coloured(0), n = coloured(1);
    char m[160];
    snprintf(m, sizeof m, "an earned medal's picture is in colour (%d px), an unearned one only in soft ink (%d px)", e, n);
    ck(e > 100 && n == 0, m);
    pet.medals = 0;
    closeAll();
  }

  // --- the player card: a rimmed avatar (the tap target looks tappable)
  {
    playerOpen = true; playerPage = 0;
    render();
    int x, y, w, h; uiPlayerAvatarRim(&x, &y, &w, &h);
    int ink = countIn(x, y + 12, x + 2, y + h - 12, 0x2946);
    char m[120];
    snprintf(m, sizeof m, "the player card's avatar has a 2 px ink rim (%d px on its left edge)", ink);
    ck(ink >= 2 * (h - 24) - 4, m);
    closeAll();
  }

  // --- the keyboard's OK is go-green, delete stays orange
  ck(uiKbKeyFill(29) == 0x5DCD && uiKbKeyFill(28) == 0xED07 && uiKbKeyFill(0) == 0xFFFF,
     "keyboard: OK is green, delete orange, letters white");

  // --- the bag rows carry the item's picture
  {
    bag.add(IT_POKEBALL, 3);
    bagOpen = true;
    render();
    int cx, cy; uiBagIconCenter(0, &cx, &cy);
    int other = 0;
    for (int yy = cy - 12; yy < cy + 12; yy++) for (int xx = cx - 12; xx < cx + 12; xx++)
      if (px(xx, yy) != 0xFFFF && px(xx, yy) != 0xDE97) other++;
    char m[120];
    snprintf(m, sizeof m, "bag row 0 draws its item picture at its icon spot (%d px)", other);
    ck(other > 150, m);
    closeAll();
  }

  // --- the LAN result's AGAIN is clear of BACK
  {
    int a[4], b[4]; uiLanAgainRect(&a[0], &a[1], &a[2], &a[3]); uiNavBackRect(&b[0], &b[1], &b[2], &b[3]);
    ck(a[1] + a[3] <= b[1], "the link result's AGAIN button ends above BACK's hit rect");
  }

  // --- the battle bag pages: every battle item reachable, with 8 of them
  {
    for (ItemKey k = IT_POKEBALL; k <= IT_FULLHEAL; k++) bag.add(k, 1);
    // v13p: a wild fight, where the balls are on the sheet (a gym fight leaves them off)
    { bool startWildBattle(uint8_t region, bool hard); uint8_t currentExploreRegion();
      startWildBattle(currentExploreRegion(), false); }
    for (int i = 0; i < 40; i++) render();
    btlMenu = 3; btlBagPage = 0;
    render();
    int n = btlBagUsable();
    std::set<int> seen;
    // v13k R1: the right side tab turns the page (4 items a page, no pager cell)
    void uiNavTabRect(int dir, int *x, int *y, int *w, int *h);
    int cx, cy, cw, chh; uiNavTabRect(1, &cx, &cy, &cw, &chh);
    for (int p = 0; p < 2 * btlBagPages(); p++) {
      for (int c = 0; c < 4; c++) { int it = btlBagCellItem(c); if (it > 0) seen.insert(it); }
      battleTap((int16_t)(cx + cw / 2), (int16_t)(cy + chh / 2));   // the right tab
      render();
    }
    char m[160];
    snprintf(m, sizeof m, "with %d battle items, paging the battle bag reaches all of them (%zu seen, %d pages)", n, seen.size(), btlBagPages());
    ck(n == 8 && (int)seen.size() == n && btlBagPages() == 2, m);
    ck(btlMenu == 3, "the side tab turns the page and stays in the bag");
  }

  // --- the best streak is never below the current one, after a load
  {
    pet.streak = 7; pet.bestStreak = 2;
    pet.saveNow();
    Pet after; after.begin();
    char m[120];
    snprintf(m, sizeof m, "after a save with best 2 < streak 7, the load reads best %u >= streak %u", after.bestStreak, after.streak);
    ck(after.streak == 7 && after.bestStreak >= after.streak, m);
  }

  // --- the switch sheet: a fainted member has its own look (red FNT), the
  // one already out does not share it
  {
    for (int i = 0; i < 2; i++) {
      PartyMon m; m.dex = i ? 25 : 149; m.level = 40;
      m.ivAtk = m.ivDef = m.ivSpe = m.ivHp = 25;
      party.replaceAt(i, m);
    }
    startTrainerBattle(0, false);
    for (int i = 0; i < 40; i++) render();
    btlSquad[2].hp = 0;                      // the third member has fainted
    btlMenu = 2;
    render();
    auto red = [&](int i) { int x, y, w, h; btlSwitchCellRect(i, &x, &y, &w, &h); return countIn(x, y, x + w, y + h, 0xB983); };
    int fnt = red(2), out = red(btlSquadAt), fit = red(1);
    char m[160];
    snprintf(m, sizeof m, "switch sheet: the fainted member is marked in red (%d px); the one out (%d) and a fit one (%d) are not (squad %u)", fnt, out, fit, btlSquadN);
    ck(btlSquadN >= 3 && btlSquadAt != 2 && fnt > 200 && out == 0 && fit == 0, m);
    btlMenu = 0;
  }

  // --- D1 (made real by nav B in v13e): the home tray is the night tray in
  // every scene, so the tray and the strip read as one dark band. Probed on
  // the drawn frame by day: the tray row between the care tiles and the strip.
  {
    bool n0 = gNight;
    gNight = false;
    bool on = uiHomeTrayDark();
    gNight = n0;
    extern bool battleOpen, cardOpen, menuOpen; battleOpen = cardOpen = menuOpen = false;
    uint32_t ep0 = pet.lastSeenEpoch; bool sl0 = pet.sleeping;
    pet.lastSeenEpoch = 1764979200u + 13u * 3600u; pet.sleeping = false;   // 13 h, awake: a day frame
    uiTileGo(2); render();
    pet.lastSeenEpoch = ep0; pet.sleeping = sl0;
    uint16_t tray = gfx->buffer()[398 * 466 + 233];
    char m[120]; snprintf(m, sizeof m, "the day tray is the dark night tray (%04X at 233,398, want 10C5)", tray);
    ck(on && tray == 0x10C5, m);
  }

  printf(fails ? "v13d_test: %d FAILED\n" : "v13d_test: all passed\n", fails);
  return fails ? 1 : 0;
}
