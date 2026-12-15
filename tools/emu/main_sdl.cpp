// TamaPoke desktop emulator: runs the real sketch, draws the real framebuffer,
// and feeds mouse clicks in as touch events. Serial commands come from stdin.
#include <SDL.h>   // sdl2-config puts the SDL2 dir on the include path
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "items.h"
#include "party.h"
#include "battle.h"
#include <chrono>
#include <string>
#include <deque>
#ifdef _WIN32
// MinGW targets native Windows: no sys/select.h, and select()/read() do not
// work on a console handle the POSIX way even if they existed. execv() is
// _execv() here instead (process.h), which is close enough for "close and
// relaunch" -- it does not need to replace the process image exactly.
#include <process.h>
#include <iostream>
#include <mutex>
#include <thread>
#define execv _execv
#else
#include <unistd.h>
#include <sys/select.h>
#endif

// --- Arduino runtime globals ---
uint32_t g_seed = 0xC0FFEE;
FakeSerial Serial;
FakeESP ESP;
FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0;
volatile bool g_touchDown = false;

// millis() lives in clock.cpp so the headless tests share it
void FakeESP::restart() { Serial.println("emu: ESP.restart() -> exiting"); exit(0); }

// --- stdin-backed serial ---
static std::deque<std::string> g_lines;
static std::string g_partial;
#ifdef _WIN32
// select() on fd 0 is a socket-only operation in Winsock, and there is no
// console equivalent that is both non-blocking and line-buffered. A
// background thread blocking on std::getline sidesteps that entirely, and
// works the same whether stdin is a real console or a redirected file/pipe.
static std::deque<std::string> g_stdinQueue;
static std::mutex g_stdinMutex;
static void stdinReaderThread() {
  std::string line;
  while (std::getline(std::cin, line)) {
    std::lock_guard<std::mutex> lock(g_stdinMutex);
    g_stdinQueue.push_back(line);
  }
}
static void pumpStdin() {
  std::lock_guard<std::mutex> lock(g_stdinMutex);
  while (!g_stdinQueue.empty()) {
    g_lines.push_back(g_stdinQueue.front());
    g_stdinQueue.pop_front();
  }
}
#else
static void pumpStdin() {
  fd_set fds;
  FD_ZERO(&fds);
  FD_SET(0, &fds);
  struct timeval tv = { 0, 0 };
  while (select(1, &fds, nullptr, nullptr, &tv) > 0) {
    char buf[512];
    ssize_t n = read(0, buf, sizeof(buf));
    if (n <= 0) break;
    for (ssize_t i = 0; i < n; i++) {
      if (buf[i] == '\n') { g_lines.push_back(g_partial); g_partial.clear(); }
      else g_partial += buf[i];
    }
    FD_ZERO(&fds); FD_SET(0, &fds); tv = { 0, 0 };
  }
}
#endif
// --- simulating a crash ---
//
// The board keeps its breadcrumb in RTC memory, which survives a panic but not
// a power cycle. A process has no such thing, so the emulator parks the crumb
// in a file beside the save and re-execs itself: the window closes and reopens
// reporting the crash, which is exactly what a player sees.
//
// PANIC is handled HERE and never reaches the firmware, because a serial
// command that fakes a crash has no business existing on real hardware.
static std::string g_crashFile;
void emuSetResetReason(int r);
extern uint32_t gCrumbMagic, gCrumbScreen, gCrumbHeap;
static char **g_argv = nullptr;

static void crashArmAndReexec(int reason) {
  FILE *f = fopen(g_crashFile.c_str(), "wb");
  if (f) {
    fprintf(f, "%d %u %u %u\n", reason, gCrumbMagic, gCrumbScreen, gCrumbHeap);
    fclose(f);
  }
  printf("\nemu: simulating a %s -- restarting the way the board would\n\n",
         reason == ESP_RST_PANIC ? "PANIC" : "TASK WATCHDOG");
  fflush(stdout);
  execv("/proc/self/exe", g_argv);      // linux
  execv(g_argv[0], g_argv);             // macos and anything else
  perror("emu: could not re-exec");
  exit(1);
}

// Reads back what the "crash" left behind, so the firmware's bootReport() sees
// exactly the state a real panic would have left in RTC memory.
static void crashRestore() {
  FILE *f = fopen(g_crashFile.c_str(), "rb");
  if (!f) return;
  unsigned magic = 0, screen = 0, heap = 0; int reason = 0;
  if (fscanf(f, "%d %u %u %u", &reason, &magic, &screen, &heap) == 4) {
    emuSetResetReason(reason);
    gCrumbMagic = magic; gCrumbScreen = screen; gCrumbHeap = heap;
  }
  fclose(f);
  remove(g_crashFile.c_str());
}

int FakeSerial::available() {
  // intercept the emulator-only commands before the firmware ever sees them
  while (!g_lines.empty()) {
    const std::string &l = g_lines.front();
    if (l == "PANIC") { g_lines.pop_front(); crashArmAndReexec(ESP_RST_PANIC); }
    else if (l == "WDT") { g_lines.pop_front(); crashArmAndReexec(ESP_RST_TASK_WDT); }
    else break;
  }
  return g_lines.empty() ? 0 : 1;
}
String FakeSerial::readStringUntil(char) {
  if (g_lines.empty()) return String("");
  String s(g_lines.front());
  g_lines.pop_front();
  return s;
}

// --- NVS persistence ---
void nvsLoad(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return;
  uint32_t n = 0;
  if (fread(&n, 4, 1, f) != 1) { fclose(f); return; }
  for (uint32_t i = 0; i < n; i++) {
    uint32_t kl = 0, vl = 0;
    if (fread(&kl, 4, 1, f) != 1 || kl > 64) break;
    std::string k(kl, 0);
    if (fread(&k[0], 1, kl, f) != kl) break;
    if (fread(&vl, 4, 1, f) != 1 || vl > 4096) break;
    std::vector<uint8_t> v(vl);
    if (vl && fread(v.data(), 1, vl, f) != vl) break;
    nvs()[k] = v;
  }
  fclose(f);
}
void nvsSave(const char *path) {
  FILE *f = fopen(path, "wb");
  if (!f) return;
  uint32_t n = nvs().size();
  fwrite(&n, 4, 1, f);
  for (auto &kv : nvs()) {
    uint32_t kl = kv.first.size(), vl = kv.second.size();
    fwrite(&kl, 4, 1, f); fwrite(kv.first.data(), 1, kl, f);
    fwrite(&vl, 4, 1, f); if (vl) fwrite(kv.second.data(), 1, vl, f);
  }
  fclose(f);
}

// the sketch
void emuSetSpriteDir(const char *);
void startBattle(int16_t dex, uint8_t lvl);
extern Combatant btlYou, btlFoe;
extern uint32_t btlLungeUntil[2], btlHitUntil[2];
extern uint8_t btlMenu;
void startTrainerBattle(uint8_t idx, bool hard);
uint8_t currentExploreRegion();
bool startWildBattle(uint8_t region, bool hard);
void onTap(int16_t x, int16_t y);   // the first-boot shots tap their way in
extern bool exploreOpen, gymOpen, playerOpen, martOpen;
extern ItemKey martConfirmItem;
extern bool galleryDirty;
extern uint8_t galleryRegion;
#include "sdmon.h"
extern uint8_t galleryPage; extern int16_t galleryDetail; extern PmdMon galleryPmd;
uint16_t regionDexSize(uint8_t r);
extern uint8_t gymRegion;
extern bool gymPick, galleryPick;
int wavMain(const char *path, const char *demo);
extern bool lanOpen;
extern uint8_t btlMyAct;
extern uint8_t btlTrainGain, btlTrainWhich;
extern bool lanWantHost;
extern bool avatarPickOpen;
#define PICK_LAN 0xFF
uint8_t squadCap(uint8_t, bool);
#include "link.h"
extern Link lan;
void startLinkBattle();
extern uint8_t playerPage;
extern bool gymHard, pickOpen;
extern uint8_t partyDetail;
extern bool boxOpen; extern uint8_t boxSwapFrom;
extern bool btlNewBadge; extern uint32_t btlWinUntil;
extern uint8_t pickTrainer, pickPage;
void pickDefault(uint8_t cap);
extern bool pickHard;
void startSpeedGame();
void setup();
void loop();
void render();
extern Arduino_Canvas *gfx;
extern Pet pet;
extern bool cardOpen, galleryOpen, clockOpen, kbOpen, menuOpen, partyOpen, partyPick, trainOpen, movePickOpen;
extern uint8_t cardPage;
extern uint32_t feedMenuUntil; extern bool releaseConfirm, releaseLive, bagOpen; extern uint8_t releaseStep; extern bool clockEdit; void startSpeedGame(); void startBath(); void startGame(); void startSack(); void sackTap();
// The feed tray's rect is asked of the sketch (main_sdl.cpp cannot see its
// macros); a copy typed here would silently aim at the old spot if it moved.
void uiFeedMenuRect(int *x, int *y, int *w, int *h);


#define PANEL 466

// Headless capture, so the layout can be checked without a display. Writes a
// PPM (no image library needed); convert with `sips -s format png`.
static void writePPM(const char *path) {
  const uint16_t *fb = gfx->buffer();
  FILE *f = fopen(path, "wb");
  if (!f) { fprintf(stderr, "cannot write %s\n", path); return; }
  fprintf(f, "P6\n%d %d\n255\n", PANEL, PANEL);
  for (int i = 0; i < PANEL * PANEL; i++) {
    uint16_t c = fb[i];
    int x = i % PANEL, y = i / PANEL, dx = x - 233, dy = y - 233;
    uint8_t r = ((c >> 11) & 31) * 255 / 31;
    uint8_t g = ((c >> 5) & 63) * 255 / 63;
    uint8_t b = (c & 31) * 255 / 31;
    if (dx * dx + dy * dy > 233 * 233) { r /= 4; g /= 4; b /= 4; }  // off-panel
    fputc(r, f); fputc(g, f); fputc(b, f);
  }
  fclose(f);
  // which screen and page the frame is of, so a test can tell a shot that
  // set up the wrong screen (the "medals" shot was the progress card) from one
  // that did not
  { uint8_t uiCurrentScreen(); extern const char *const SCREEN_NAME[]; extern uint8_t playerPage, cardPage;
    printf("wrote %s screen=%s player_page=%u card_page=%u\n", path, SCREEN_NAME[uiCurrentScreen()],
           playerPage, cardPage); }
}

void handleSerial();
void uiConfirmRects(int *b1x, int *b2x, int *y, int *w, int *h);
void uiEvolveButtonRect(int *x, int *y, int *w, int *h);
uint32_t emuTimeScale();
// Runs game time forward by `gameMs` through the real loop(), fast: the
// evolution shots need the animation part-way through and then finished.
static void shotAdvance(uint32_t gameMs) {
  uint32_t was = emuTimeScale();
  emuSetTimeScale(20);
  uint32_t t0 = millis();
  while (millis() - t0 < gameMs) loop();
  emuSetTimeScale(was);
}

// --console "LVL 16;MISS 0": serial-console lines run before the shot, through
// the firmware's own handleSerial(), exactly as if typed on the board.
static const char *gShotConsole = nullptr;

static void shotPrepare(const char *screen, int lvl, int iv, int dex) {
  setup();
  for (int i = 0; i < 4; i++) loop();          // let the sketch settle
  // "firstboot" photographs a brand-new save exactly as it comes up: ELLO,
  // already hatched, with nothing set up by this harness.
  bool firstBoot = !strcmp(screen, "starter") || !strcmp(screen, "starterj") ||
                   !strcmp(screen, "region") || !strcmp(screen, "firstboot") || !strcmp(screen, "x_firstboot5") || !strcmp(screen, "x_firstboot15");
  // The region and starter screens are only reachable from a save an older
  // build left on them now -- a new one starts as ELLO -- so put it there.
  if (firstBoot && strcmp(screen, "firstboot") && strncmp(screen, "x_firstboot", 11)) pet.dbgLegacyFirstBoot();
  if (pet.awaitingStarter() && !firstBoot) pet.chooseStarter(4);
  if (!strcmp(screen, "egg")) {
    // a few species registered, so the lottery is past the starter case and the
    // region pill has something to switch between
    for (int d = 1; d <= 40; d++) pet.dbgHatchAs(d, false);
    pet.newEgg();
  }
  // dbgHatchAs() clears starterPick, so hatching here would skip the very
  // screen the first-boot shots are trying to photograph.
  // A new save is ELLO rather than an egg now; --dex still picks the creature
  // every other shot is taken with.
  if ((pet.isEgg() || pet.speciesId == DEX_ELLO) && !firstBoot && strcmp(screen, "egg"))
    pet.dbgHatchAs(dex, false);
  // A first-boot shot is a NEW save: a --lvl given to the whole run (the
  // capture script passes one) must not age it into an evolve-ready Lv.30.
  if (lvl > 0 && !firstBoot) pet.ageMinutes = (uint32_t)(lvl - 1) * MINUTES_PER_LEVEL;
  if (gShotConsole) {
    std::string all(gShotConsole), cmd;
    for (size_t i = 0; i <= all.size(); i++) {
      if (i == all.size() || all[i] == ';') {
        if (!cmd.empty()) { g_lines.push_back(cmd); handleSerial(); }
        cmd.clear();
      } else cmd += all[i];
    }
  }
  if (iv >= 0) {
    pet.ivAtk = pet.ivDef = pet.ivSpe = pet.ivHp = iv;
    pet.trAtk = pet.trMaxAtk(); pet.trDef = pet.trMaxDef(); pet.trSpe = pet.trMaxSpe();
  }
  // The learn prompt is modal and would cover whatever screen was asked for.
  // It started firing for every shot once dex_moves.py gained the cheap early
  // attacks, because a creature now genuinely has moves waiting.
  while (pet.hasLearnOffer()) pet.declineLearn();
  // "region" is step one of the first boot and "starter" is step two, so the
  // second one gets there the way a player does: by tapping a region.
  if (!strcmp(screen, "starter")) onTap(233, 108 + 30);        // KANTO
  if (!strcmp(screen, "starterj")) onTap(233, 108 + 72 + 30);  // JOHTO
  for (int i = 0; i < 2; i++) loop();          // pick up the sprite for the new species
  cardOpen = galleryOpen = clockOpen = kbOpen = false;
  menuOpen = partyOpen = partyPick = trainOpen = movePickOpen = false;
  if (!strcmp(screen, "battle"))      { cardOpen = true; cardPage = 1; }
  else if (!strcmp(screen, "profile")){ cardOpen = true; cardPage = 0; }
  // medals live on the PLAYER card (its last page), not the creature's card
  else if (!strcmp(screen, "medals")) { uint8_t uiPlayerMedalsPage(); pet.medals = 0x5B; pet.totalMedals = 12;
                                        playerOpen = true; playerPage = uiPlayerMedalsPage(); }
  else if (!strcmp(screen, "progress")){cardOpen = true; cardPage = 3; }   // the last of CARD_PAGES (4 was out of range)
  else if (!strcmp(screen, "gallery")) {
    // The grid is static and guarded by galleryDirty, so setting galleryOpen
    // alone leaves the screenshot black -- the real UI sets both.
    galleryOpen = true;
    galleryDirty = true;
    for (int d = 1; d <= 200; d++) pet.dbgHatchAs(d, false);
  }
  else if (!strcmp(screen, "gallery2")) {   // the second region
    galleryOpen = true;
    galleryDirty = true;
    galleryRegion = 1;
    for (int d = 1; d <= 200; d++) pet.dbgHatchAs(d, false);
  }
  else if (!strcmp(screen, "dexello") || !strcmp(screen, "dexellodetail") ||
           !strcmp(screen, "dexline")) {
    // dexline: the whole line registered the way a player gets it, by evolving
    // -- every evolution the creature qualifies for at its level (--console
    // "LVL 36" takes ELLO all the way), through Pet::evolve() itself.
    // It is ELLO's line whatever --dex the run was given, at Lv.36 so every
    // evolution is due (it used to need --console "LVL 36" and, without it,
    // came out identical to dexello).
    if (!strcmp(screen, "dexline")) {
      pet.dbgHatchAs(DEX_ELLO, false);
      pet.ageMinutes = 35u * MINUTES_PER_LEVEL;
      for (int i = 0; i < 4 && pet.canEvolveNow(); i++) {
        pet.evolve();
        while (pet.hasLearnOffer()) pet.declineLearn();
      }
    }
    // ELLO's Pokedex entry: the last page of DEX_CUSTOM_REGION's grid, where
    // the species after the national dex are listed. A new save has ELLO
    // registered already; the rest of the page is left as a new player sees it.
    galleryOpen = true;
    galleryDirty = true;
    galleryRegion = DEX_CUSTOM_REGION;
    // the page ELLO itself is on (a literal 16 per page here showed page 10 of
    // 18 once v11's grid became 3x3)
    { int uiGalleryPerPage(); int16_t regionDexAt(uint8_t r, uint16_t i);
      uint16_t at = 0;
      for (uint16_t i = 0; i < regionDexSize(DEX_CUSTOM_REGION); i++)
        if (regionDexAt(DEX_CUSTOM_REGION, i) == DEX_ELLO) { at = i; break; }
      galleryPage = (uint8_t)(at / uiGalleryPerPage()); }
    if (!strcmp(screen, "dexellodetail")) {
      galleryDetail = DEX_ELLO;
      galleryPmd.load(DEX_ELLO, pet.isShinyRegistered(DEX_ELLO));
    }
  }
  else if (!strcmp(screen, "evochoice") || !strcmp(screen, "evolving") ||
           !strcmp(screen, "evolved")) {
    // An evolution the way a player does it: the red EVOLVE button on the main
    // screen (shown only when canEvolveNow() says so), then EVOLVE in the
    // evolve / keep-form dialog, then the animation. Pair with --console "LVL n".
    for (int i = 0; i < 4; i++) loop();
    { int bx, by, bw, bh; uiEvolveButtonRect(&bx, &by, &bw, &bh);
      onTap((int16_t)(bx + bw / 2), (int16_t)(by + bh / 2)); }  // the red EVOLVE button
    if (strcmp(screen, "evochoice")) {
      int x1, x2, cy, cw, ch;
      uiConfirmRects(&x1, &x2, &cy, &cw, &ch);
      onTap((int16_t)(x1 + cw / 2), (int16_t)(cy + ch / 2));     // the action: EVOLVE
      // The new form's level-gated moves queue a learn prompt, which is modal
      // and would cover the animation -- the same reason shots decline it above.
      while (pet.hasLearnOffer()) pet.declineLearn();
      shotAdvance(!strcmp(screen, "evolving") ? 3400 : 6500);
    }
  }
  else if (!strcmp(screen, "x_feedmenu")) { feedMenuUntil = millis() + 6000; }
  else if (!strcmp(screen, "x_feeding")) { feedMenuUntil = millis() + 6000; { int fx, fy, fw, fh; uiFeedMenuRect(&fx, &fy, &fw, &fh); onTap(fx + 30, fy + 30); } shotAdvance(500); }
  else if (!strcmp(screen, "x_bath")) { startBath(); shotAdvance(700); }
  else if (!strcmp(screen, "x_bath2")) { startBath(); shotAdvance(2500); }
  else if (!strcmp(screen, "x_sleep")) { pet.toggleLight(); shotAdvance(600); }
  else if (!strcmp(screen, "x_game")) { startGame(); shotAdvance(1500); }
  else if (!strcmp(screen, "x_sack")) { startSack(); for(int i=0;i<6;i++){ sackTap(); loop(); } shotAdvance(300); }
  else if (!strcmp(screen, "x_bag")) { bagOpen = true; }
  else if (!strcmp(screen, "x_release")) { releaseConfirm = true; releaseLive = true; releaseStep = 1; }
  else if (!strcmp(screen, "x_release2")) { releaseConfirm = true; releaseLive = true; releaseStep = 2; }
  else if (!strcmp(screen, "x_caress")) { onTap(233, 200); shotAdvance(300); }
  else if (!strcmp(screen, "x_main_later")) { shotAdvance(9000); }
  else if (!strcmp(screen, "x_settle")) { shotAdvance(4000); }
  // v12: the home screen in each painted scene, chosen the way the firmware
  // chooses it -- by the hour on the clock (08, 13, 18 and 22 h), not forced
  else if (!strncmp(screen, "home_", 5)) {
    static const struct { const char *n; int h; } H[] = {
      { "home_morning", 8 }, { "home_day", 13 }, { "home_sunset", 18 }, { "home_night", 22 } };
    for (auto &e : H) if (!strcmp(screen, e.n)) pet.lastSeenEpoch = 1764979200u + e.h * 3600u;
    shotAdvance(4000);
  }
  // v12: the bigger creature, at its settled idle
  else if (!strncmp(screen, "pet_", 4)) { shotAdvance(4000); }
  else if (!strcmp(screen, "x_poops")) { pet.poops = 3; shotAdvance(4000); }
  else if (!strcmp(screen, "x_settime")) { clockOpen = true; clockEdit = true; }
  else if (!strcmp(screen, "x_speed")) { startSpeedGame(); shotAdvance(1500); }
  else if (!strcmp(screen, "x_firstboot5")) { shotAdvance(5000); }
  else if (!strcmp(screen, "x_firstboot15")) { shotAdvance(15000); }
  else if (!strcmp(screen, "clock"))   clockOpen = true;
  else if (!strcmp(screen, "menu"))    menuOpen = true;
  else if (!strcmp(screen, "train"))   trainOpen = true;
  else if (!strcmp(screen, "moves"))   { cardOpen = true; cardPage = 2; }
  else if (!strcmp(screen, "movepick")) { movePickOpen = true; }
  else if (!strcmp(screen, "battle2")) { startBattle(9, 50); }
  else if (!strcmp(screen, "wild")) { startWildBattle(currentExploreRegion(), false); }
  else if (!strcmp(screen, "btlmenu")) { startTrainerBattle(3, false); }
  else if (!strcmp(screen, "btlswitch")) { startTrainerBattle(3, false); btlMenu = 2; }
  else if (!strcmp(screen, "btlmoves")) { startTrainerBattle(3, false); btlMenu = 1; }
  else if (!strcmp(screen, "btlbag")) { startTrainerBattle(3, false); btlMenu = 3; }
  else if (!strcmp(screen, "btlmsg")) {
    // a move chosen the way a finger chooses it, so the turn's messages queue
    int btlCellIndexAt(int16_t x, int16_t y);
    startTrainerBattle(3, false); btlMenu = 1;
    bool done = false;
    for (int y = 240; y < 430 && !done; y += 4)
      for (int x = 40; x < 430 && !done; x += 4)
        if (btlCellIndexAt((int16_t)x, (int16_t)y) == 0) { onTap((int16_t)x, (int16_t)y); done = true; }
  }
  else if (!strcmp(screen, "keyboard")) { void openKeyboardFor(uint8_t); openKeyboardFor(0); }
  else if (!strcmp(screen, "battleanim")) {
    startBattle(9, 50);
    btlFoe.hp = btlFoe.maxHp / 3;      // bar mid-drain
    btlLungeUntil[0] = millis() + 130; // you mid-lunge
    btlHitUntil[1] = millis() + 300;   // foe flinching
  }
  else if (!strcmp(screen, "explore")) exploreOpen = true;
  else if (!strcmp(screen, "mart")) { pet.wallet = 12345; pet.stepsTotal = 87654; martOpen = true; }
  // the other two yes/no dialogs, for the one-confirm-style check (v11b)
  else if (!strcmp(screen, "farewellq")) { extern uint8_t choiceKind; extern uint32_t choiceUntil;
                                           choiceKind = 2; choiceUntil = millis() + 12000; }
  else if (!strcmp(screen, "retireq"))   { extern uint8_t choiceKind; extern uint32_t choiceUntil;
                                           choiceKind = 3; choiceUntil = millis() + 12000; }
  else if (!strcmp(screen, "martconfirm")) {
    pet.wallet = 12345; pet.stepsTotal = 87654; martOpen = true; martConfirmItem = IT_SUPERPOTION;
  }
  else if (!strcmp(screen, "gyms")) { gymOpen = true; }
  else if (!strcmp(screen, "gympick")) { gymOpen = true; gymPick = true; }
  else if (!strcmp(screen, "dexpick")) {
    for (int d = 1; d <= 200; d++) pet.dbgHatchAs(d, false);
    galleryOpen = true; galleryPick = true;
  }
  else if (!strcmp(screen, "gymsj")) { gymOpen = true; gymRegion = 1; }
  else if (!strcmp(screen, "gymsh")) { gymOpen = true; gymRegion = 2; }
  else if (!strcmp(screen, "lan")) { lanOpen = true; lan.state = LINK_OFF; }
  else if (!strcmp(screen, "lanpick")) {
    static const int f[]={9,25,143,94,131,3};
    for(int i=0;i<6;i++){ PartyMon m; m.dex=f[i]; m.level=40+i*5;
      m.ivAtk=m.ivDef=m.ivSpe=m.ivHp=25; party.replaceAt(i,m); }
    lanWantHost = true;
    pickTrainer = PICK_LAN; pickHard = false; pickPage = 0;
    pickDefault(squadCap(PICK_LAN, false));
    pickOpen = true;
  }
  else if (!strcmp(screen, "lanlost")) { lanOpen = true; lan.begin(true,"D"); lan.state = LINK_LOST; }
  else if (!strcmp(screen, "lanready") || !strcmp(screen, "lanbattle") ||
           !strcmp(screen, "landone") || !strcmp(screen, "lanwait")) {
    // No radio here, so the pairing is faked at the point the radio would have
    // finished it: both squads present, state READY. Everything past this --
    // layout, the battle screen, the guest's restrictions -- is the real code.
    pet.renameTrainer("DYLAN");
    lan.begin(true, "DYLAN");
    snprintf(lan.peerName, sizeof(lan.peerName), "%s", "MISTY");
    static const int mineDex[] = {9, 25, 143}, theirDex[] = {6, 65, 131};
    for (int i = 0; i < 3; i++) {
      Pet t; t.dbgHatchAs(mineDex[i], false);
      t.ivAtk = t.ivDef = t.ivSpe = t.ivHp = 25;
      t.ageMinutes = 49UL * MINUTES_PER_LEVEL; t.relearnFromLevel();
      PartyMon m; m.dex = mineDex[i]; m.level = 50;
      m.ivAtk = m.ivDef = m.ivSpe = m.ivHp = 25;
      for (int k = 0; k < MOVE_SLOTS; k++) m.moves[k] = t.moves[k];
      party.replaceAt(i, m);
      Combatant mc; combatantFromParty(mc, m);
      LinkMon mine; linkMonFrom(mine, mc); lan.addMon(mine);

      Pet u; u.dbgHatchAs(theirDex[i], false);
      u.ivAtk = u.ivDef = u.ivSpe = u.ivHp = 25;
      u.ageMinutes = 49UL * MINUTES_PER_LEVEL; u.relearnFromLevel();
      Combatant c; combatantFromPet(c, u);
      LinkMon lm; linkMonFrom(lm, c);
      lan.theirs[i] = lm;
    }
    lan.theirsN = 3;
    lan.state = LINK_READY;
    // A rival record to show on the READY screen -- fabricated the same way
    // the pairing above is: there is no radio here to key one off for real.
    void emuSetFakePeerMac(const uint8_t mac[6]);
    static const uint8_t mistyMac[6] = { 0xDE, 0xAD, 0xBE, 0xEF, 0x00, 0x01 };
    emuSetFakePeerMac(mistyMac);
    for (int i = 0; i < 4; i++) pet.recordRivalResult(mistyMac, "MISTY", true);
    pet.recordRivalResult(mistyMac, "MISTY", false);
    if (!strcmp(screen, "lanbattle")) { startLinkBattle(); }
    else if (!strcmp(screen, "landone")) { lan.state = LINK_DONE; lan.youWon = true; lanOpen = true; }
    else if (!strcmp(screen, "lanwait")) {
      startLinkBattle();
      btlMyAct = LINK_ACT_MOVE(0);      // tapped, rival has not chosen yet
    }
    else lanOpen = true;
  }
  else if (!strcmp(screen, "box")) {
    static const int f[]={9,25,143,94,131,3};
    for(int i=0;i<6;i++){ PartyMon m; m.dex=f[i]; m.level=40+i*5;
      m.ivAtk=m.ivDef=m.ivSpe=m.ivHp=25; party.replaceAt(i,m); }
    static const int b[]={6,65,68,143,12,131,94,25};
    for(int i=0;i<8;i++){ PartyMon m; m.dex=b[i]; m.level=30+i*4;
      m.ivAtk=m.ivDef=m.ivSpe=m.ivHp=20; m.shiny=(i==3);
      party.box[i]=m; }
    party.boxSave();
    partyOpen=true; boxOpen=true; boxSwapFrom=1;
  }
  else if (!strcmp(screen, "win")) {
    startTrainerBattle(2, true);
    btlNewBadge = true; btlWinUntil = 60000; pet.badgesHard = 0x07;
    btlTrainGain = 8; btlTrainWhich = 2;
  }
  else if (!strcmp(screen, "pmon")) {
    Pet t; t.dbgHatchAs(131,false); t.ivAtk=t.ivDef=t.ivSpe=t.ivHp=27;
    t.ageMinutes=53UL*MINUTES_PER_LEVEL; t.relearnFromLevel();
    PartyMon m; m.dex=131; m.level=54; m.shiny=1;
    m.ivAtk=m.ivDef=m.ivSpe=m.ivHp=27; m.trAtk=m.trDef=m.trSpe=40;
    for(int k=0;k<MOVE_SLOTS;k++) m.moves[k]=t.moves[k];
    snprintf(m.nick,sizeof(m.nick),"NESSIE");
    party.replaceAt(0,m);
    partyOpen = true; partyDetail = 1;
  }
  else if (!strcmp(screen, "pick")) {
    static const int fill[]={9,25,143,94,131,3};
    static const int fill6[]={9,25,143,94,131,3};
    for(int i=0;i<6;i++){ PartyMon m; m.dex=fill6[i]; m.level=40+i*6;
      m.ivAtk=m.ivDef=m.ivSpe=m.ivHp=25; party.replaceAt(i,m); }
    pickTrainer = 7; pickHard = false; pickPage = 0;
    pickDefault(6); pickOpen = true;
  }
  else if (!strcmp(screen, "gymshard")) { gymOpen = true; gymHard = true; pet.badgesHard = 0x03; }
  else if (!strcmp(screen, "speed")) { startSpeedGame(); }
  else if (!strcmp(screen, "avatars") || !strcmp(screen, "avpick")) {
    playerOpen = true;              // the character picker, over the player card
    avatarPickOpen = true;
    // avpick is a new save's picker (DENIS chosen); avatars shows another
    // character chosen, so the two are not the same picture twice
    if (!strcmp(screen, "avatars")) { g_lines.push_back("AVATAR 3"); handleSerial(); }
  }
  // the player card as the save has it -- no rename -- for character shots:
  //   --shot playerme --console "AVATAR 3"
  else if (!strcmp(screen, "playerme")) { pet.badges = 0xBF; pet.streak = 5; playerOpen = true; }
  else if (!strcmp(screen, "player")) { pet.renameTrainer("DYLAN"); pet.badges = 0xBF; pet.badgesHard = 0x0A; pet.streak = 5; playerOpen = true; }
  else if (!strcmp(screen, "player2")) {
    pet.renameTrainer("DYLAN");
    pet.badgesX[0] = 0x3F; pet.badgesHardX[0] = 0x05;   // Johto
    playerOpen = true; playerPage = 1;
  }
  // medals2: every medal earned, against medals' five of eight
  else if (!strcmp(screen, "medals2")) { uint8_t uiPlayerMedalsPage(); pet.medals = 0xFF; pet.totalMedals = 40;
                                         playerOpen = true; playerPage = uiPlayerMedalsPage(); }
  else if (!strcmp(screen, "gymfight")) { startTrainerBattle(0, false); }
  else if (!strcmp(screen, "learn")) {
    // fill the four slots, then cross a gate so the offer has to be answered
    pet.relearnFromLevel();
    pet.lastLearnLevel = 0;
    pet.checkLearnGates();
  }
  else if (!strcmp(screen, "party") || !strcmp(screen, "partyfull")) {
    partyOpen = true;
    static const int fill[] = { 6, 25, 149, 94, 143, 131 };
    static const char *nk[] = { "EMBER", "SPARK", "", "SPOOK", "", "" };
    int n = !strcmp(screen, "partyfull") ? 6 : 3;
    for (int i = 0; i < n; i++) {
      PartyMon m;
      m.dex = fill[i]; m.level = 40 + i * 7; m.shiny = (i == 2);
      m.ivAtk = m.ivDef = m.ivSpe = m.ivHp = 25;
      snprintf(m.nick, sizeof(m.nick), "%s", nk[i]);
      party.replaceAt(i, m);
    }
    if (!strcmp(screen, "partyfull")) partyPick = true;
  }
}

// --savebroken: every NVS write fails from here on, and three saves are tried,
// so the header shows its save warning (Pet::saveHealthy() goes false).
static bool gShotSaveBroken = false;

static int shotMode(const char *screen, const char *out, int lvl, int iv, int dex) {
  shotPrepare(screen, lvl, iv, dex);
  if (gShotSaveBroken) { nvsFailWritesAfter(0); for (int i = 0; i < 3; i++) pet.saveNow(); }
  render();
  writePPM(out);
  return 0;
}

// --tapaudit <screen>: every gesture on a screen, and the sound each makes.
// The screen is set up exactly as --shot sets it up; the clock is frozen; then
// a 14 px grid of taps over the whole glass, the four swipes and both rim
// directions are each tried in a FORKED copy, so every one starts from the
// same state. One line per gesture:
//   G <T|L|R|U|D|+|-> x y <sounds> <first> <second> <frame changed> <frame hash>
// tests/sound_test.cpp reads this. It is how the test enumerates the hit areas
// without keeping its own copy of anybody's layout.
#ifndef _WIN32
#include <sys/wait.h>
void emuFreezeClock(bool on);
int emuSfxCount(); int emuSfxAt(int i); void emuSfxClear();
void uiGestureTap(int16_t x, int16_t y); void uiGestureSwipe(int dir);
void uiGestureSwipeV(int dir); void uiGestureRim(int dir);
void onSwipe(int dir); void onSwipeV(int dir); void onRim(int dir); bool uiNavHintShowing(); extern uint32_t gNavHintUntil;
static unsigned long long fbHash() {
  const uint16_t *fb = gfx->buffer();
  unsigned long long h = 1469598103934665603ULL;
  for (int i = 0; i < PANEL * PANEL; i++) { h ^= fb[i]; h *= 1099511628211ULL; }
  return h;
}
static int tapAudit(const char *screen, int lvl, int iv, int dex) {
  shotPrepare(screen, lvl, iv, dex);
  for (int i = 0; i < 3; i++) render();
  emuFreezeClock(true);
  // Some screens advance per frame rather than per millisecond (a message
  // typing itself out): render until two frames in a row agree.
  render(); unsigned long long h0 = fbHash(), h1 = 0;
  for (int i = 0; i < 400; i++) { render(); h1 = fbHash(); if (h1 == h0) break; h0 = h1; }
  if (h0 != h1) printf("UNSTABLE\n");
  struct Gs { char k; int x, y; };
  std::vector<Gs> list;
  const int STEP = 14;
  for (int y = 6; y < PANEL; y += STEP)
    for (int x = 6; x < PANEL; x += STEP) {
      int dx = x - 233, dy = y - 233;
      if (dx * dx + dy * dy <= 228 * 228) list.push_back({'T', x, y});
    }
  list.push_back({'L', 0, 0}); list.push_back({'R', 0, 0});
  list.push_back({'U', 0, 0}); list.push_back({'D', 0, 0});
  list.push_back({'+', 0, 0}); list.push_back({'-', 0, 0});
  // The baseline is a copy that makes NO gesture and renders once, exactly as
  // every gesture's copy renders once after it: a screen whose next frame
  // differs on its own (a battle turn stepping on) is then not mistaken for
  // every gesture having done something.
  {
    int fd[2];
    if (pipe(fd) != 0) return 1;
    pid_t pid = fork();
    if (pid == 0) {
      close(fd[0]); render(); unsigned long long h = fbHash();
      if (write(fd[1], &h, sizeof h) < 0) {}
      close(fd[1]); _exit(0);
    }
    close(fd[1]);
    unsigned long long h = 0;
    if (read(fd[0], &h, sizeof h) == (ssize_t)sizeof h) { if (h != h1) printf("BASELINE MOVES\n"); h1 = h; }
    close(fd[0]);
    int st = 0; waitpid(pid, &st, 0);
  }
  fflush(stdout);
  for (const Gs &g : list) {
    int fd[2];
    if (pipe(fd) != 0) return 1;
    pid_t pid = fork();
    if (pid == 0) {
      close(fd[0]);
      emuSfxClear();
      int x = g.x, y = g.y;
      switch (g.k) {
#ifdef AUDIT_RAW
        case 'T': onTap((int16_t)x, (int16_t)y); break;
        case 'L': onSwipe(-1); break;
        case 'R': onSwipe(1); break;
        case 'U': onSwipeV(-1); break;
        case 'D': onSwipeV(1); break;
        case '+': onRim(1); break;
        case '-': onRim(-1); break;
#else
        case 'T': uiGestureTap((int16_t)x, (int16_t)y); break;
        case 'L': uiGestureSwipe(-1); break;
        case 'R': uiGestureSwipe(1); break;
        case 'U': uiGestureSwipeV(-1); break;
        case 'D': uiGestureSwipeV(1); break;
        case '+': uiGestureRim(1); break;
        case '-': uiGestureRim(-1); break;
#endif
      }
      // A refused back (a fight, the keyboard, the learn prompt) shows a
      // transient "Finish here first" hint. Report it separately and hide it
      // from the frame hash, so "did the screen change" still means the screen.
      int hint = uiNavHintShowing() ? 1 : 0;
      gNavHintUntil = 0;
      render();
      unsigned long long h = fbHash();
      char buf[160];
      int n = snprintf(buf, sizeof buf, "G %c %d %d %d %d %d %d %llx %d\n", g.k, g.x, g.y,
                       emuSfxCount(), emuSfxAt(0), emuSfxAt(1), h != h1 ? 1 : 0, h, hint);
      if (write(fd[1], buf, (size_t)n) < 0) {}
      close(fd[1]);
      _exit(0);
    }
    close(fd[1]);
    char buf[160]; ssize_t n = read(fd[0], buf, sizeof buf - 1);
    close(fd[0]);
    int st = 0; waitpid(pid, &st, 0);
    if (n > 0) { buf[n] = 0; fputs(buf, stdout); }
    else printf("G %c %d %d -1 -1 -1 0 0\n", g.k, g.x, g.y);   // the child died
  }
  printf("AUDIT DONE\n");
  return 0;
}
#endif

int main(int argc, char **argv) {
  int scale = 2;
  g_argv = argv;
  const char *save = "tamapoke.nvs";
  const char *shot = nullptr, *shotOut = "shot.ppm", *audit = nullptr;
  const char *wav = nullptr, *demo = nullptr;
  int shotLvl = 0, shotIv = -1, shotDex = 6;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--scale") && i + 1 < argc) scale = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--fast") && i + 1 < argc) emuSetTimeScale(atoi(argv[++i]));
    else if (!strcmp(argv[i], "--save") && i + 1 < argc) save = argv[++i];
    else if (!strcmp(argv[i], "--wav") && i + 1 < argc) wav = argv[++i];
    else if (!strcmp(argv[i], "--demo") && i + 1 < argc) demo = argv[++i];
    else if (!strcmp(argv[i], "--shot") && i + 1 < argc) shot = argv[++i];
    else if (!strcmp(argv[i], "--tapaudit") && i + 1 < argc) audit = argv[++i];
    else if (!strcmp(argv[i], "--out") && i + 1 < argc) shotOut = argv[++i];
    else if (!strcmp(argv[i], "--lvl") && i + 1 < argc) shotLvl = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--iv") && i + 1 < argc) shotIv = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--dex") && i + 1 < argc) shotDex = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--console") && i + 1 < argc) gShotConsole = argv[++i];
    else if (!strcmp(argv[i], "--savebroken")) gShotSaveBroken = true;
    else if (!strcmp(argv[i], "--bat") && i + 1 < argc) {
      // --bat 22 | --bat 100c (charging) | --bat none
      extern int g_emuBatPct; extern bool g_emuBatCharging;
      const char *v = argv[++i];
      if (!strcmp(v, "none")) { g_emuBatPct = -1; g_emuBatCharging = false; }
      else { g_emuBatPct = atoi(v); g_emuBatCharging = strchr(v, 'c') != nullptr; }
    }
    else if (!strcmp(argv[i], "--sprites") && i + 1 < argc) emuSetSpriteDir(argv[++i]);
    else if (!strcmp(argv[i], "--wipe")) { remove(save); }
  }
  // Audio preview: no SDL, no board -- just a file you can listen to.
  if (wav) return wavMain(wav, demo);
  if (shot) return shotMode(shot, shotOut, shotLvl, shotIv, shotDex);   // headless: no SDL at all
#ifndef _WIN32
  if (audit) return tapAudit(audit, shotLvl, shotIv, shotDex);         // sound_test's eyes
#endif
  g_crashFile = std::string(save) + ".crash";
  crashRestore();     // a simulated panic left its breadcrumb here
  nvsLoad(save);

  if (SDL_Init(SDL_INIT_VIDEO) != 0) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
  SDL_Window *win = SDL_CreateWindow("TamaPoke (emulator)", SDL_WINDOWPOS_CENTERED,
                                     SDL_WINDOWPOS_CENTERED, PANEL * scale, PANEL * scale,
                                     SDL_WINDOW_ALLOW_HIGHDPI);
  SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
  SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB888,
                                       SDL_TEXTUREACCESS_STREAMING, PANEL, PANEL);

  printf("TamaPoke emulator — click to touch, drag to swipe, hold 3s to release.\n");
  printf("Type serial commands here (STATS, IV 31 31 31 31, EGG 150 1, LVL 73, WIPE...)\n");
  printf("Time scale x%u (suspended while you touch). Ctrl-C or close the window to quit.\n\n",
         emuTimeScale());

#ifdef _WIN32
  std::thread(stdinReaderThread).detach();
#endif

  setup();

  bool run = true;
  std::vector<uint32_t> px(PANEL * PANEL);
  while (run) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_QUIT) run = false;
      // Every mouse event pulses the touch INT, the way the CST9217 does on the
      // board. The sketch ignores the panel entirely until that fires.
      else if (e.type == SDL_MOUSEBUTTONDOWN) {
        g_touchX = e.button.x / scale; g_touchY = e.button.y / scale; g_touchDown = true;
        emuFireInterrupt();
      } else if (e.type == SDL_MOUSEBUTTONUP) {
        g_touchDown = false;
        emuFireInterrupt();
      } else if (e.type == SDL_MOUSEMOTION && g_touchDown) {
        g_touchX = e.motion.x / scale; g_touchY = e.motion.y / scale;
        emuFireInterrupt();
      } else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE) run = false;
    }
    pumpStdin();
    loop();

    if (gfx && gfx->frameReady) {
      gfx->frameReady = false;
      // v12e: show what the PANEL holds (the windows the firmware sent), not
      // the canvas -- a stale tile is then visible here as it would be on glass
      extern Arduino_DataBus *bus;
      const uint16_t *fb = bus ? bus->gram.data() : gfx->buffer();
      for (int y = 0; y < PANEL; y++)
        for (int x = 0; x < PANEL; x++) {
          uint16_t c = fb[y * PANEL + x];
          uint32_t r = ((c >> 11) & 31) * 255 / 31;
          uint32_t g = ((c >> 5) & 63) * 255 / 63;
          uint32_t b = (c & 31) * 255 / 31;
          // dim what falls outside the round panel: those pixels exist in the
          // framebuffer but are not visible on the real hardware
          int dx = x - 233, dy = y - 233;
          if (dx * dx + dy * dy > 233 * 233) { r /= 4; g /= 4; b /= 4; }
          px[y * PANEL + x] = (r << 16) | (g << 8) | b;
        }
      SDL_UpdateTexture(tex, nullptr, px.data(), PANEL * 4);
      SDL_RenderCopy(ren, tex, nullptr, nullptr);
      SDL_RenderPresent(ren);
    }
    SDL_Delay(5);
  }

  nvsSave(save);
  printf("\nemu: state saved to %s\n", save);
  SDL_DestroyTexture(tex);
  SDL_DestroyRenderer(ren);
  SDL_DestroyWindow(win);
  SDL_Quit();
  return 0;
}
