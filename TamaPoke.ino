// TamaPoke - tamagotchi pixel art inspirado en la gen 1
// para Waveshare ESP32-S3-Touch-AMOLED-1.75
//
// Librerias (Library Manager o repo de Waveshare):
//   - "GFX Library for Arduino" (moononournation), con soporte CO5300 QSPI
//   - "SensorLib" (Lewis He), driver tactil CST9217
//
// Placa: ESP32S3 Dev Module | Flash 16MB | PSRAM: OPI PSRAM | USB CDC On Boot: Enabled
//
// Los sprites y la tabla de especies se generan con tools/sprites.py (emit).

#include <Arduino.h>
#include <Wire.h>
#include "Arduino_GFX_Library.h"
#include "TouchDrvCSTXXX.hpp"
#include "pin_config.h"
#include "species.h"
#include "dex.h"
#include "types.h"
#include "moves.h"
#include "battle.h"
#include "trainers.h"
#include "link.h"
#include "linknow.h"
#include "backs.h"
#include "home.h"
#include "badges.h"
#include "avatars.h"
#include <stdarg.h>
#include "party.h"
#include "save.h"
#include "pet.h"
#include "items.h"
#include "inventory.h"
#include "wild.h"
#include "sdmon.h"
#include "rtcbat.h"
#include "pedometer.h"
#include "nvsinfo.h"
#include "i18n.h"
#include "audio.h"
#include "usblink.h"
#include "usbhw.h"
#include "life.h"     // v13l: more life (pure rules; the drawing is in the sketch)

// Version del firmware. Subir este numero en cada release (y manifest.json para
// el instalador web). Se muestra en la pantalla de ajustes y por serie al arrancar.
#define FW_VERSION "3.48"

Arduino_DataBus *bus = new Arduino_ESP32QSPI(
  LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1, LCD_SDIO2, LCD_SDIO3);
Arduino_CO5300 *panel = new Arduino_CO5300(
  bus, LCD_RESET, 0 /*rotation*/, LCD_WIDTH, LCD_HEIGHT, 6, 0, 0, 0);

// v12e: the panel is sent only what changed (tpFlush, "the panel gets only
// what changed" below). Every write into the canvas reports the box it can
// touch and what decides its pixels to fbOp(); on the board that is this
// subclass, overriding each of the real library's low-level writers (every
// higher primitive -- text, round rects, circles, lines -- ends in one of
// them); in the emulator the stub canvas calls the same fbOp through
// gfxOpHook. A writer that is NOT hooked would leave stale pixels on the
// glass: the bitmap writers the firmware never uses are hooked as "unknown",
// which always resends their tiles.
void fbOp(int x, int y, int w, int h, uint32_t tag, uint32_t a, uint32_t b, bool cover);
void fbOpUnknown(int x, int y, int w, int h);
void tpFlush();
const char *homeSceneWhere();
#if defined(ARDUINO_ARCH_ESP32)
class TpCanvas : public Arduino_Canvas {
public:
  TpCanvas(int16_t w, int16_t h, Arduino_G *out) : Arduino_Canvas(w, h, out) {}
  void writePixelPreclipped(int16_t x, int16_t y, uint16_t c) override {
    fbOp(x, y, 1, 1, 1, c, 0, false);
    Arduino_Canvas::writePixelPreclipped(x, y, c);
  }
  void writeFastVLine(int16_t x, int16_t y, int16_t h, uint16_t c) override {
    fbOp(x, y, 1, h, 12, c, 0, false);
    Arduino_Canvas::writeFastVLine(x, y, h, c);
  }
  void writeFastHLine(int16_t x, int16_t y, int16_t w, uint16_t c) override {
    fbOp(x, y, w, 1, 13, c, 0, false);
    Arduino_Canvas::writeFastHLine(x, y, w, c);
  }
  // Same pixels as the library's, two per 32-bit store (it stores 16 bits at a
  // time into PSRAM): the 466 x 154 bottom panel and the creature's scaled
  // pixels are the bulk of what a main frame fills.
  void writeFillRectPreclipped(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) override {
    fbOp(x, y, w, h, 3, c, 0, true);
    if (!_framebuffer || _rotation || w <= 0 || h <= 0) { Arduino_Canvas::writeFillRectPreclipped(x, y, w, h, c); return; }
    const uint32_t c2 = (uint32_t)c | ((uint32_t)c << 16);
    uint16_t *row = _framebuffer + (int32_t)y * WIDTH + x;
    for (int j = 0; j < h; j++, row += WIDTH) {
      uint16_t *p = row;
      int n = w;
      if (((uintptr_t)p & 2) != 0) { *p++ = c; n--; }
      uint32_t *q = (uint32_t *)p;
      for (; n >= 2; n -= 2) *q++ = c2;
      if (n) *(uint16_t *)q = c;
    }
  }
  void drawIndexedBitmap(int16_t x, int16_t y, uint8_t *bm, uint16_t *ci, int16_t w, int16_t h, int16_t xs) override {
    fbOpUnknown(x, y, w, h);
    Arduino_Canvas::drawIndexedBitmap(x, y, bm, ci, w, h, xs);
  }
  void drawIndexedBitmap(int16_t x, int16_t y, uint8_t *bm, uint16_t *ci, uint8_t ck, int16_t w, int16_t h, int16_t xs) override {
    fbOpUnknown(x, y, w, h);
    Arduino_Canvas::drawIndexedBitmap(x, y, bm, ci, ck, w, h, xs);
  }
  void draw16bitRGBBitmap(int16_t x, int16_t y, uint16_t *bm, int16_t w, int16_t h) override {
    fbOpUnknown(x, y, w, h);
    Arduino_Canvas::draw16bitRGBBitmap(x, y, bm, w, h);
  }
  void draw16bitRGBBitmapWithTranColor(int16_t x, int16_t y, uint16_t *bm, uint16_t tc, int16_t w, int16_t h) override {
    fbOpUnknown(x, y, w, h);
    Arduino_Canvas::draw16bitRGBBitmapWithTranColor(x, y, bm, tc, w, h);
  }
  void draw16bitBeRGBBitmap(int16_t x, int16_t y, uint16_t *bm, int16_t w, int16_t h) override {
    fbOpUnknown(x, y, w, h);
    Arduino_Canvas::draw16bitBeRGBBitmap(x, y, bm, w, h);
  }
  void flush(bool) override { tpFlush(); }
};
// Framebuffer completo en PSRAM: dibujamos todo y hacemos flush() (sin parpadeo)
Arduino_Canvas *gfx = new TpCanvas(LCD_WIDTH, LCD_HEIGHT, panel);
#else
Arduino_Canvas *gfx = new Arduino_Canvas(LCD_WIDTH, LCD_HEIGHT, panel);
static bool gTpHooked = (gfxOpHook = fbOp, gfxFlushHook = tpFlush, true);
#endif

TouchDrvCST92xx touch;
Pet pet;

// sprite animado de la SD para la especie actual (si existe el archivo)
SdMon mon;          // sprite B/N (respaldo y minijuego si no hay PMD)
PmdMon pmd;         // sprite PMD multi-accion (pantalla principal)
PmdMon evoPmd;      // forma anterior, solo durante el parpadeo de evolucion
int16_t monFor = -2;
bool monShinyFor = false;

// comportamiento del bicho en pantalla
struct {
  uint8_t mode = 0;     // 0 idle, 1 paseo, 2 gesto one-shot
  uint8_t act = PMD_IDLE;
  uint32_t t0 = 0;      // inicio de la animacion en curso
  uint32_t until = 0;   // fin del estado actual
  float x = 233, targetX = 233;
} beh;
#define PET_GROUND 304  // linea de suelo de la mascota
// v12: the creature is the largest thing on the main screen. It is drawn at ONE
// integer scale (crisp pixels, no fractional zoom) chosen per species so its
// tallest home action fills the room between the status line and the ground,
// and its widest stays inside the lane between the side tabs. The visual gate
// measured it at 84x92 px (20% of the panel) -- smaller than a 94 px tab.
#define PET_TOP_MIN 112   // the status line ends at y 106
#define PET_LANE_L 100    // the side tabs end at x 94 and start at x 372
#define PET_LANE_R 366
#define PET_FLOOR 312     // the bottom panel (care buttons) starts here
#define PET_S_MAX 12
#define EGG_S 8           // SPR_EGG's drawn rows 6..28 and columns 8..24
struct PetFit {
  const void *key = nullptr;   // the sprite the numbers were taken from:
  int16_t dex = 0;             // its blob AND its species (a freed blob's address
                               // comes back for the next one loaded)
  uint8_t s = 0;               // scale
  int16_t up = 0, down = 0;    // px above / below the ground line, every action
  int16_t left = 0, right = 0; // px left / right of the anchor x, every action
  uint16_t ok = 0;             // bit a: action a fits at s (else IDLE stands in)
};
// Where the creature was drawn last frame, for the petting zone; w == 0 before
// the first frame.
struct PetBox { int16_t x = 0, y = 0, w = 0, h = 0; };
PetBox gPetBox;    // where the creature was last drawn: inPetZone() and the heart
bool gTemperShown = false;   // v13l: the idle choice on screen is one the temperament changed
static PetBox gPmdInk;   // the inked extent of the last drawPmdAtScale()
// v13l: the last creature frame drawn (drawPmdAtScale, or a hop in place), so
// the evolution shimmer can glow round exactly what is on the glass
struct PmdLastFrame { const uint8_t *fr = nullptr; int w = 0, h = 0, x0 = 0, y0 = 0, s = 0; };
PmdLastFrame gPmdLast;
int gLifeHopMax = 0;          // v13l: the highest a pet's in-place hop lifted its feet (tests)
int gLifeHopGround = 0;       // v13l: frames mid-hop that stood on the ground (tests; must stay 0)
int gLifeHopArt = 0, gLifeHopIdle = 0;   // v13l: hop frames drawn from the HOP art / the lifted idle (tests)
bool gLifeHopDrawn = false;   // v13l: this frame's creature is a lifted hop frame (tests)
int16_t gWildForceDex = 0;   // v13l: the visitor's species, for the one fight it starts
LifeRng gLifeRng;            // v13l: its own generator, so random() draws what it always drew
uint32_t gNapUntil = 0;      // v13l: a lazy creature's short nap
// What surfaced, for the time-warp test and the LIFE console line. Counted
// where it is DRAWN, so a behaviour that decided to happen but never reached
// the glass does not count.
enum : uint8_t {
  LB_VISIT = 0, LB_EMOTE, LB_BERRY, LB_LOOK, LB_VICTORY, LB_TEMPER, LB_GIFT,
  LB_DREAM, LB_ANNIV, LB_YAWN, LB_SHIMMER, LB_COUNT
};
uint32_t gLifeSeen[LB_COUNT] = { 0 };
bool gPetSkip = false;   // tests: render the frame without the creature
// static, and declared here: their signatures name PetFit, which a generated
// prototype at the top of the emulator's build could not see
static const PetFit &petFitFor(const PmdMon &m);
static int petClampX(const PetFit &f, int cx);
PmdMon galleryPmd;  // sprite grande de la vista detalle de la galeria (PMD/TPK2, legal)

// galeria pokedex
bool galleryOpen = false;
bool galleryDirty = false;
// 16 to a page, and the Pokedex is browsed ONE REGION AT A TIME. Three
// generations flat is 25 pages of swiping to reach Hoenn, which is not a
// Pokedex, it is a scroll. A vertical swipe changes region and a horizontal one
// pages within it, so nothing is ever more than ten pages from the front.
// ALL is deliberately not offered here -- it is the thing being replaced.
#define GAL_COLS 3      // 3x3 of 90 px (v11): clear of the side tab and the BACK pill
#define GAL_PER_PAGE (GAL_COLS * GAL_COLS)
#define GAL_REGIONS (REGION_COUNT - 1)          // the real regions, not ALL
// A region's Pokedex page is its own dex range, plus -- on DEX_CUSTOM_REGION's
// page only -- the species after the national dex (ELLO), listed after the
// region's last one. ONE answer for the grid, the tap, the page count and both
// tallies, so a species cannot be drawn on a page it cannot be tapped on.
uint16_t regionDexSize(uint8_t r) {
  uint16_t n = REGIONS[r].hi - REGIONS[r].lo + 1;
  if (r == DEX_CUSTOM_REGION && DEX_CUSTOM_LO <= DEX_COUNT) n += DEX_COUNT - DEX_CUSTOM_LO + 1;
  return n;
}
int16_t regionDexAt(uint8_t r, uint16_t i) {   // 0 when i is past the page
  if (i >= regionDexSize(r)) return 0;
  uint16_t span = REGIONS[r].hi - REGIONS[r].lo + 1;
  return i < span ? (int16_t)(REGIONS[r].lo + i) : (int16_t)(DEX_CUSTOM_LO + (i - span));
}
// v13i: a region's CAUGHT count -- the number its chooser row and its grid's
// title show. (The name is older than the three dex levels.)
uint16_t regionDexRegistered(uint8_t r) {
  uint16_t n = pet.caughtCountIn(REGIONS[r].lo, REGIONS[r].hi);
  if (r == DEX_CUSTOM_REGION && DEX_CUSTOM_LO <= DEX_COUNT)
    n += pet.caughtCountIn(DEX_CUSTOM_LO, DEX_COUNT);
  return n;
}
#define GAL_SPAN (regionDexSize(galleryRegion % GAL_REGIONS))
#define GAL_PAGES ((GAL_SPAN + GAL_PER_PAGE - 1) / GAL_PER_PAGE)
int uiGalleryPerPage() { return GAL_PER_PAGE; }   // for swipe_test, so it never restates it
uint8_t galleryRegion = 0;
// Both the Pokedex and the gym ladder now open on a REGION CHOOSER rather than
// dropping you into whichever region was last viewed. The vertical swipe that
// changes region still works, but it is invisible, so on its own it meant the
// Johto and Hoenn content looked absent.
bool galleryPick = false;
bool gymPick = false;
uint8_t rpickPage = 0;      // the region chooser is paged; shared by all 3 modes
uint8_t galleryPage = 0;    // GAL_PAGES paginas de GAL_PER_PAGE
int16_t galleryDetail = 0;  // dex en vista detalle, 0 = rejilla

bool screenOff = false;       // pulsacion corta del boton PWR
bool cardOpen = false;        // ficha del bicho (deslizar vertical)
bool kbOpen = false;
enum : uint8_t { KB_PET = 0, KB_TRAINER };
uint8_t kbTarget = KB_PET;          // teclado para renombrar al bicho
char nameBuf[12] = "";
uint8_t nameLen = 0;
#define CARD_PAGES 3   // info (profile + progress, D6 v13e), stats, moves --
                       // medals moved to the player card, where the totals live
uint8_t cardPage = 0;         // 0 perfil, 1 stats+medallas
// Menu overlay: opened by tapping the pet's name on the main screen. The
// horizontal swipe is already taken by the Pokedex (it pages through 10 pages
// internally), so a hub on that axis would be ambiguous; the header was inert
// and is the only free surface left.
bool menuOpen = false;
#define MENU_X 73
// Four rows: PARTY and GYMS came out, since a swipe right and a swipe left now
// reach them directly. Sized to the bezel -- the panel is 320 wide, so 160 from
// the centre, and sqrt(233^2 - 160^2) = 169 means it can only span y 64..402.
#define MENU_Y 70
#define MENU_W 320
#define MENU_H 314
#define MENU_ROW_H 44
#define MENU_ROW_GAP 4
// 6 rows: STATS / BAG / POKEDEX / SETTINGS / RETIRE / RELEASE. CLOSE became the
// BACK pill at 6 o'clock (v11), the same pill every other screen has, so the
// panel stops at 384 to leave the pill's hit area (y 372..466) to the pill: the
// last row ends at 370. The round display gives a half-width of 166 at y 70
// against the 160 a row needs, so the corners stay on glass.
#define MENU_ROWS 6
#define MENU_ROW_RELEASE 5   // letting the live pet go: the only way, since v11
#define MENU_ROW_Y(i) (MENU_Y + 16 + (i) * (MENU_ROW_H + MENU_ROW_GAP))

// Party screen. partyPick != 0 means the newcomer needs a slot: the player
// either taps someone to replace or lets it go.
bool partyOpen = false;
bool partyPick = false;
uint8_t partyDetail = 0;   // 0 = the grid, else slot + 1
// The box, reached from the party screen. `boxSwapFrom` is the party slot
// waiting for something to trade with, 0 when nothing is pending.
bool boxOpen = false;
uint8_t boxPage = 0;
uint8_t boxSwapFrom = 0;   // party slot + 1, armed from the party side
uint8_t boxSel = 0;        // box slot + 1, armed from the box side
uint32_t boxShakeAt = 0;   // v13k F3: when a refused deposit started the banner's shake
uint32_t boxDoneUntil = 0; // v13k: the green DONE banner after a swap, until then
// The box gets the same detail sheet the party has. Tapping a box slot used to
// yank the creature into the party immediately, which is a surprising amount to
// happen from one tap -- and left nowhere to put a RELEASE button.
uint8_t boxDetail = 0;        // box slot + 1 whose sheet is open
// The RELEASE confirm, on whichever sheet is up. One flag rather than two,
// because only one sheet can be open at a time and partyDetail/boxDetail
// already say which.
bool releaseConfirm = false;   // a release confirm is up (a sheet's, or the live pet's)
uint8_t releaseStep = 0;       // 1 = "Release X?", 2 = "Really sure?" -- two taps, two places
bool releaseLive = false;      // the confirm is about the LIVE pet (opened from the menu)
#define BOX_PER_PAGE 6
uint32_t partyBannerUntil = 0;   // "<name> joined the party!"
char partyBannerName[14] = "";
// The party and box moved from a 2x3 grid to a RING; see partySlotPos(). A grid
// on a circle spends its corners on glass that is not there -- the old 150x70
// cells put the outer corners of the top and bottom rows within a few pixels of
// the bezel, and 70 px is 6.7 mm, under the finger floor, on a screen whose
// controls have been reported as hard to hit twice already. Six 104 px discs fit
// inside radius 181 with room to spare, and hand the middle of the panel to the
// hub instead of to two more cell corners.
// v11: the ring turned 30 degrees (a slot at 12 and at 6 o'clock, none at 3 or
// 9) and tightened, so no slot reaches under a side tab (x < 94 or > 372) and
// the bottom slot ends above the BACK pill (y 372). Side slots now sit at
// x 233 +- 85, edges 101..365. Every gap -- slot to slot, slot to hub -- is
// 98 - 94 = 4 px.
#define PSLOT_CY 224
#define PSLOT_RING 98
#define PSLOT_R 47         // 94 px across -- UI_TAP_FINGER
// 94 px: the hub is the one control here that had room to reach the finger
// floor outright. The slots' inner edge is 62 px from the ring centre, so it
// can grow to 47 without touching them.
#define PSLOT_HUB_R 47
#define PSLOT_SPR_W 56      // D7: the creature's box in a slot, 2x where it fits
#define PSLOT_SPR_H 40
#define PSLOT_SPR_DY (-16)  // its centre, above the slot's middle (Lv. sits under it)
#define PSLOT_PROMPT_Y 68
#define PSLOT_PROMPT_TOP 32   // a 2-line size-2 prompt in place of the title
// NAVSYS 3 (v13k, Brian 02:45 + 02:55): the party stays the RING; the box is
// "S" -- two soft blue shelves, three creatures standing on each, no cells and
// no outlines (only the R1 tabs are stroked). Shape AND colour differ from the
// party, so a child tells them apart without reading (R2). Each slot answers
// over an 84 x 104 rect on the 3 x 2 grid of sprite centres (the proxy fix:
// with no cells the targets are invisible, so they are generous and shared).
#define BOXS_COL0 146          // column centres 146 / 233 / 320 (87 px pitch, x 100..366 lane)
#define BOXS_PITCH 87
#define BOXS_FOOT0 204         // the line each row stands on
#define BOXS_FOOT1 322
#define BOXS_HIT_W 84
#define BOXS_HIT_H 104         // foot - 80 .. foot + 24: sprite, Lv and the shelf lip
#define BOXS_HIT_UP 80
#define BOXS_SHELF_X 100       // a shelf: x 100..366, foot - 12 .. foot + 32, radius 22
#define BOXS_SHELF_W 267
#define BOXS_SHELF_UP 12
#define BOXS_SHELF_H 45
#define BOXS_SHELF_R 22
#define BOXS_CELL 72           // the sprite's cell (drawThumbCell): long side 64, feet on the foot line
#define BOX_BLUE C565(176, 204, 238)   // the box's colour (proxy: deeper than the mock's 200,220,240)
#define BOX_DOT C565(112, 146, 190)    // an empty slot's dot on the shelf (3.0:1 on it would be a mark; 2:1 is a hint)
// The SWAP / DONE banner over the ring and the shelves: the creature being
// carried, so the mode shows on every step (R2/R4: the job looks different).
#define SWAPB_X 140
#define SWAPB_Y 24
#define SWAPB_W 186
#define SWAPB_H 44
#define DONE_BANNER_MS 1500

bool clockOpen = false;       // SETTINGS (it began as the set-time screen, hence the name)
bool clockEdit = false;       // ...and its time editor, one level deeper
static void drawHeaderTitle(const char *name, uint16_t color);   // with drawHeader()
bool gHeaderMenuGlyph = false; // the pet screen asks drawHeader() for the menu glyph
int clockH = 12, clockM = 0;  // hora en edicion

// escena de bano: espuma sobre el bicho y limpieza al reventar
uint32_t bathUntil = 0;
bool bathPending = false;
struct { int16_t x, y; uint8_t r, ph; } bubbles[14];
uint32_t feedMenuUntil = 0;   // selector de comida abierto hasta este millis

// minijuego "toques": mantener la pokeball en el aire
bool gameOpen = false;
uint32_t gameOverUntil = 0;
// The ball game used to run until you missed three times or walked away, so a
// session had no length and the reward no shape. The bag is 10 s and the
// reaction test 15 s; this sits between them, and whichever comes first --
// the clock or three misses -- ends it.
#define GAME_MS 20000UL
uint32_t gameUntil = 0;
float ballX, ballY, ballVX, ballVY, gamePetX;
uint8_t gameScore, gameMisses;
float hitX, hitY;             // ultimo golpe (anillo de impacto)
uint32_t hitTime = 0;
bool gameNewHi = false;

// saco de entrenamiento (entrena la fuerza)
bool sackOpen = false;
uint32_t sackUntil = 0, sackOverUntil = 0;
uint16_t sackHits = 0;
float sackShake = 0;
uint8_t sackGain = 0;
bool sackNewHi = false;

// training submenu (the 5th icon): routes to the trainer for each stat.
// DEF has no minigame -- it rises on its own from good wellbeing -- so its row
// is informational and does not respond to a tap.
bool trainOpen = false;

// move picker, opened from the MOVES card page. Most learnsets are level 0, so
// a level-up "you learned a move" prompt would almost never fire -- the moveset
// is edited on demand instead.
bool movePickOpen = false;
uint8_t movePickSlot = 0;   // which of the 4 slots is being replaced
uint8_t movePickParty = 0;  // 0 = the live pet, else the party slot + 1
uint8_t movePickPage = 0;
#define MOVE_ROW_Y(i) (96 + (i) * 58)
#define MOVE_PICK_PER_PAGE 5
#define MOVE_PICK_Y(i) (76 + (i) * 58)
// level-up learn prompt: modal, and deliberately without a timeout -- it
// decides what the creature is for the rest of its life, and once banked into
// the party, forever.
#define LEARN_ROW_Y(i) (104 + (i) * 56)
#define LEARN_SKIP_Y 334

// ---------- battle ----------
// The move menu is a 2x2 grid rather than four stacked rows: the round panel
// has to fit both creatures, both HP bars and the menu, and four full-width
// rows do not leave room for the sprites.
bool battleOpen = false;

enum : uint8_t {
  SCR_STARTER = 0, SCR_REGION, SCR_GALLERY, SCR_DEXPICK, SCR_MOVEPICK, SCR_BOX,
  SCR_PARTY, SCR_KEYBOARD, SCR_CARD, SCR_PLAYER, SCR_CLOCK, SCR_GYM, SCR_GYMPICK,
  SCR_EXPLORE, SCR_MART, SCR_LAN, SCR_PICK, SCR_BATTLE, SCR_WIN, SCR_LEARN, SCR_TRAIN, SCR_MENU,
  SCR_BAGSCR, SCR_GAME, SCR_MAIN, SCR_AVPICK, SCR_COUNT
};
extern const char *const SCREEN_NAME[SCR_COUNT];   // const is internal linkage in C++

// Declared HERE, above every use. tools/emu/build.sh generates a proto.h with
// every prototype at the top, so the emulator compiled these happily while
// arduino-cli -- which relies on the IDE's auto-prototyping and does not always
// produce one -- did not. A green emulator build is not proof the firmware
// builds; only arduino-cli is.
void bootReport();
uint8_t uiCurrentScreen();
void autoOffTick(uint32_t now);
void uiAvatarCell(int i, int *x, int *y, int *w, int *h);
int uiAvatarCellAt(int x, int y);
void renderAvatarPick();
void panelWake();
void panelOff();
// The gesture model, defined next to uiCurrentScreen() but used by handleTouch()
// ~1000 lines above it.
int uiTileIndex();
void uiTileGo(int i);
static bool uiNavRing();
extern bool gNavPeekDue;                 // nav B: peek at the next screen once (set at the starter pick)
static bool uiTileCovered();
bool uiNavBackShown();
void uiNavNudge(int dir);
int fitStep(int n, int room); int fitInk(int n, int step); void printFit(const char *s, int x, int y, int step);
int uiDexCountW(); int drawDexCount(int x, int y, uint16_t ink);
void uiNavSlideStart(int from, int dir);
void onRim(int dir);
uint8_t uiRimPages();
uint8_t uiRimPage();
bool uiOnRimBar(int16_t x, int16_t y);
float uiRimAngle(int16_t x, int16_t y);
void uiDrawRimBar();
bool uiPageTabsShown();   // v13k R1: the screens that page with the side tabs
int uiPageTabAt(int16_t x, int16_t y);   // v13k R1: -1 / +1 for a side tab, else 0
int uiPagerTabAt(int16_t x, int16_t y);
uint8_t uiPagerPages();
void uiDrawRimPageTabs();
bool uiTabPos(int *pos, int *n); const char *uiTabPageText(); const char *uiTabBarName(const char *word);   // v13p
void exploreRegionPos(uint8_t region, int *pos, int *n);
int uiGreetTopRow();      // v13m: the head's highest row while it greets
int pmdFrameRise(const PmdAct &a, uint8_t fi);
float lifeVisitStopX();   // where the visitor stops (v13n: no victory-day room any more)
void uiPickTickCenter(int x, int y, int *cx, int *cy);
void uiPickDotCenter(int x, int y, int k, int *cx, int *cy, int *r); int16_t uiPickCellDex(int i);
int uiPlateRowInset(int w, int h, int yy); void uiBatteryPlateRect(int *x, int *y, int *w, int *h);   // v13p
int lifeVictoryRingR(); int uiHomeTrayTop();
void sceneExtendToStrip(int i); int sceneExtSrcRow(int k); int sceneExtAlpha(int k, int n);
void uiPlateTextRect(int x, int y, int n, int sz, int *px, int *py, int *pw, int *ph); void uiCareLabelPlateRect(int i, int *x, int *y, int *w, int *h);
int lifeVisitorLift(); void lifeVisitorInkDrawn(int *x, int *y, int *w, int *h);
int uiHygLabelFade(); int lifeVisitLabelGap();   // v13p2
#define TYPE_DOT_R 7      // v13p: every type dot (moves page, battle cells, picker)
#define TYPE_DOT_RING 2   // its ink ring
bool btlBagSheetUp();     // v13k R1: the battle bag is on the panel (its sheet and tabs)
void uiChrome();
uint8_t learnableList(uint8_t *out, uint8_t max);
uint8_t pickCandidates();
// Declared here because renderMonSheet() and the sheet's tap handlers use both
// ~4000 lines above where they are defined. The emulator generates a proto.h and
// would compile it either way; arduino-cli would not, and that has shipped once.
void uiConfirmRects(int *b1x, int *b2x, int *y, int *w, int *h);
int uiConfirmHit(int x, int y);
void uiScrim();
bool uiConfirmUp();
struct PmdMon;
struct PmdAct;
void drawPmdActMR(PmdMon &m, uint8_t actId, int cx, int groundY, uint32_t t, bool loop, bool sil, uint8_t maxS, int minTop, int rLim);
void drawPmdActS(PmdMon &m, uint8_t actId, int cx, int groundY, uint32_t t, bool loop, bool sil, uint8_t s, int rLim);
uint8_t btlScaleFor(const PmdMon &m, uint8_t actId, uint8_t who);
int pmdIdleTopRow(const PmdMon &m);
uint8_t pmdFrameAt(const PmdAct &a, uint32_t t, bool loop);
void drawThumbR(const uint8_t *b, int x, int y, int s, bool sil, int rLim);
void uiGlassFit(const uint8_t *px, int w, int h, int x0, int y0, int s, int rLim, int *dx, int *dy);
void drawDialog(const char *q, const char *sub1, const char *sub2, uint16_t subCol,
                int xAct, const char *act, int xCancel, const char *cancel, bool destructive);
uint16_t uiDialogFill(bool action, bool destructive);
void uiReleaseRects(uint8_t step, int *yesX, int *noX, int *y, int *w, int *h);
void renderParty();
void renderBox();
// The bag and wild encounters are defined ~3000 lines below render() and the
// touch handler that reach them. arduino-cli does not always auto-prototype,
// and the emulator's generated proto.h would hide that -- see the note above.
void renderBag();
void bagTap(int16_t x, int16_t y);
uint8_t bagPages();
void renderMart();
void martTap(int16_t x, int16_t y);
uint8_t martPages();
bool startWildBattle(uint8_t region, bool hard);
PartyMon wildToPartyMon();
void focusSwap(uint8_t slot);
void drawConfirmPanel(const char *q, const char *sub1, const char *sub2,
                      uint16_t subCol, const char *act, const char *cancel, bool destructive);
const char *const SCREEN_NAME[SCR_COUNT] = {
  "starter", "region", "gallery", "dexpick", "movepick", "box",
  "party", "keyboard", "card", "player", "clock", "gym", "gympick",
  "explore", "mart", "lan", "pick", "battle", "win", "learn", "train", "menu",
  "bag", "minigame", "main", "avpick"
};

// Badge art for a region, or nullptr when that region has none yet.
//
// NEVER `BADGES_ART[region % BADGE_REGIONS]`. The moment GYM_REGIONS outgrew
// BADGE_REGIONS -- which happened when Kalos landed and the upstream badge set
// stops at Unova -- 5 % 5 = 0 silently dressed Kalos in KANTO's badges, on both
// the win screen and the player card. A wrong badge is worse than an honest
// blank: it claims you won something you did not. The callers draw a
// placeholder instead, and static_assert below stops the array being indexed
// out of range whatever the two counts are.
static_assert(BADGE_REGIONS <= GYM_REGIONS,
              "more badge sheets than ladders -- BADGES_ART would be indexed by a region that does not exist");
static const BadgeArt *badgeArtFor(uint8_t region, uint8_t i) {
  if (region >= BADGE_REGIONS || i >= TRAINER_GYMS) return nullptr;
  return &BADGES_ART[region][i];
}

// Does this region have its own badge art? Split out with a primitive return
// type so the tests can ask: the emulator's genproto.py emits every prototype
// ABOVE the includes, where the BadgeArt struct does not exist yet.
bool badgeArtExists(uint8_t region, uint8_t i) { return badgeArtFor(region, i) != nullptr; }

Combatant btlYou, btlFoe;
bool btlOver = false;
bool btlWon = false;
bool btlNewBadge = false;
uint32_t btlWinUntil = 0;   // the win screen is up
// v13k (NAVSYS 6 = A, R5): the win screen is THE result screen -- one template
// for a gym win, a wild win and a catch. Which one it is showing:
#define RES_GYM 0
#define RES_WILD 1
#define RES_CATCH 2
uint8_t btlResKind = RES_GYM;
uint8_t btlBallUsed = 0;    // the ball a catch was made with (an ItemKey)
// A trainer fight is a run of 1v1s: both sides queue their squad and the next
// one steps up when the current one faints. This is the whole difficulty curve
// -- no gating, just attrition, so one strong creature sweeps Brock and dies
// four deep into Lance.
// The ladder is now sequential: a leader opens once the previous one is beaten,
// tracked per difficulty so hard mode is its own run. This replaces the earlier
// "no gating, attrition is the gate" rule -- with both ladders level-capped,
// nothing stopped you opening with Lance and simply losing, which read as a
// dead end rather than a challenge.
// reaction test (trains SPEED)
bool spdOpen = false;
uint32_t spdUntil = 0, spdOverUntil = 0, spdBorn = 0;
int16_t spdX = 0, spdY = 0;
uint16_t spdHits = 0, spdMisses = 0;
uint8_t spdGain = 0;
bool spdNewHi = false;

bool gymOpen = false;
bool gymHard = false;   // which ladder the list is showing

// LAN battle. `lanOpen` is the pairing screen; once both squads are known the
// normal battle screen takes over with btlLink set.
bool lanOpen = false;
Link lan;
// What the shared region chooser is being used FOR. It only changes the
// subtitle and whether there is a way back: at first boot every count would
// read zero, which tells the player nothing, and there is nowhere to go back to.
#define RPICK_FOR_GYMS  0
#define RPICK_FOR_DEX   1
#define RPICK_FOR_START 2
// Three rows is what the round panel fits above the BACK label. The dex now
// lists four regions and will list more, so the chooser PAGES rather than
// growing -- and every paged screen in this sketch has to be driven by
// swipe_test, which is why that test exists at all.
#define RPICK_PER_PAGE  3
extern uint8_t rpickPage;
static void renderRegionPick(uint8_t mode);   // the region chooser, defined below
// Not static: swipe_test drives these so it asks the FIRMWARE for the page
// count instead of recomputing it from its own copy of RPICK_PER_PAGE, which
// would prove the transcription rather than the screen.
uint8_t rpickRegions(uint8_t mode);           // rows this mode lists (gyms: 3)
uint8_t rpickPageCount(uint8_t mode);
uint8_t rpickModeNow();                       // which chooser is up, 0xFF for none
uint8_t rpickModeNow();                       // which chooser is up, or 0xFF
static bool rpickSwipe(int dir);              // true if it handled the gesture
static int regionPickTap(int16_t x, int16_t y, uint8_t mode);
static void drawEggRegion();          // defined with the egg screen helpers
static int eggRegionTap(int16_t x, int16_t y);
static void drawBtlBack();
static void btlLinkPoll();   // defined with the battle code, called from render()
static void btlSwitchTo(uint8_t i);
static void btlResolve(uint8_t yourMove);
// The peer's whole team, kept live. A trainer's replacements are built fresh
// from TRAINERS[] because they only ever arrive once; a linked opponent can
// switch OUT and back IN, so its creatures have to remember how battered they
// are. Host side only -- the guest takes absolute health off the wire.
Combatant btlFoeSquad[TRAINER_TEAM_MAX];
uint8_t btlFoeSquadN = 0;
uint8_t btlMyAct = 0;        // host: our own action, latched until theirs lands
// Which ladder the gym screen and the current fight belong to. The battle keeps
// its own copy so that leaving the gym list mid-fight cannot retarget the badge.
// The BOX button on the party screen. It was 150x32 with a pixel-exact hit
// test, which is a small target on a round panel -- reported as hard to press,
// same complaint as the battle grid. Now bigger AND padded: the drawn size grew
// too, so the button looks like the size it actually is rather than hiding a
// generous hit area behind a small graphic.
// The smallest a button may be. Three separate "hard to hit" reports -- the
// battle grid's bottom row, the party screen's BOX, and the LAN button -- were
// all the same mistake: a control sized to fit its label rather than a finger.
//
// 44 is the number everyone quotes, but it is 44 POINTS. This panel is 466 px
// across 1.75 in = 266 ppi, so a pixel is 0.095 mm and 44 px is 4.2 mm, under
// half a fingertip. It survives as the HARD FLOOR because several laid-out
// screens cannot grow without being redesigned, but nothing new may use it.
#define UI_TAP_MIN 44
// 9 mm -- what watchOS and Wear OS both land on -- in this panel's pixels.
// Every control laid out from here on is held to THIS by hit_test.
#define UI_TAP_FINGER 94
// The visible navigation's geometry (v11): see uiNavTap().
#define NAV_TAB_W UI_TAP_FINGER      // hit area: x 0..94 and 372..466
#define NAV_TAB_H UI_TAP_FINGER      // y 186..280
#define NAV_TAB_Y (CY - NAV_TAB_H / 2)
#define NAV_TAB_DX 30                // the drawn tab, inside the hit area:
#define NAV_TAB_DW 64                //   x 30..94, clear of the pet's care arcs (r 210)
#define NAV_TAB_DY (NAV_TAB_Y + 8)
#define NAV_TAB_DH (NAV_TAB_H - 16)
#define NAV_BACK_W 132               // hit area: x 167..299, y 372..466
#define NAV_BACK_H UI_TAP_FINGER
#define NAV_BACK_X (CX - NAV_BACK_W / 2)
#define NAV_BACK_Y (466 - NAV_BACK_H)
#define NAV_BACK_DW 124              // the drawn pill
#define NAV_BACK_DH 44
#define NAV_BACK_DY 388
#define NAV_HINT_MS 1600
#define NAV_ANIM_FRAME_MS 30         // nav B: the frame period while a slide, nudge or peek runs
// Content that must not sit under a side tab stays inside x 100..366: the
// tabs' hit areas end at 94 and start at 372, and 6 px keeps a gap.
#define NAV_CONTENT_X0 (NAV_TAB_W + 6)
#define NAV_CONTENT_X1 (466 - NAV_TAB_W - 6)
#define NAV_CONTENT_HALF (CX - NAV_CONTENT_X0)
// The region chooser's cell (renderRegionPick, and WILD's region, v13k).
#define RPICK_X NAV_CONTENT_X0                       // between the side tabs (v11)
#define RPICK_W (NAV_CONTENT_X1 - NAV_CONTENT_X0)
#define RPICK_H 62

// The LAN battle button on the gym region chooser.
#define LANBTN_W 190
#define LANBTN_H UI_TAP_MIN
#define LANBTN_X (233 - LANBTN_W / 2)
#define LANBTN_Y 320   // above the BACK pill's hit area (y 372)
// v13k (NAVSYS 4c, Brian 03:30 "show two options, gym or link as default...
// swap to existing element instead of load a new screen"): the gym tile opens
// on TWO big equal buttons, GYM and LINK (R3), and the one you tap grows into
// its page in place (CHOICE_GROW_MS). The LINK page's HOST / JOIN are the same
// two cells at the same place, so the page looks like where you came from.
#define CHOICE_W 180
#define CHOICE_H 75
#define CHOICE_Y 186
#define CHOICE_GAP 10
#define CHOICE_GROW_MS 300

// The BOX button is the hub in the middle of the party ring now (PSLOT_HUB_R),
// so it has no rectangle of its own any more.
// CLOSE sits below BOX with a real gap between them. They used to touch at
// y=372, and BOX's padding then reached to 380 -- so the top of CLOSE was
// inside BOX's hit area and taps there opened the box instead of closing the
// screen. Padding one button into its neighbour just moves the problem along.
#define PARTYCLOSE_Y 376
#define PARTYCLOSE_H UI_TAP_MIN
#define PARTYCLOSE_X 133
#define PARTYCLOSE_W 200

// The confirm dialog is drawn in ONE place (drawDialog) and its buttons are
// named in one (uiConfirmRects / uiConfirmHit). Copies of this geometry in a
// tap handler are exactly how a YES button ends up where the drawing is not.

// The two buttons on the party/box detail sheet. A third full-width row would
// not fit above BACK, and BRING BACK was h=38 -- under UI_TAP_MIN, the shape
// section 4 of CLAUDE.md keeps warning about.
//
// THEY ARE NOT EQUAL HALVES, and that is the whole point. The first version
// centred the pair on 233 with a dead gap between them -- which put the gap at
// the CENTRE OF THE PANEL, the one place a thumb naturally lands, so BRING BACK
// "did not work" and was reported as broken. Worse, every build up to v3.5 drew
// BRING BACK as a FULL-WIDTH button centred exactly there, so muscle memory
// aimed straight at the dead zone.
//
// The primary action now owns the centre. RELEASE is narrower, offset right,
// and still over UI_TAP_MIN -- it is irreversible, so it should be reachable
// but never the thing you hit by aiming at the middle. The gap between them is
// wider than before, not narrower.
#define PDET_BTN_Y 316   // ends at 364, above the BACK pill (y 372; v11)
#define PDET_BTN_H 48
// v13: the buttons are pills now (ends of radius 24), and FR's ELEVER
// CELUI-CI (179 px) had already overrun the 180 px box; both widened to the
// glass's chord at y 364 (x 45..421)
#define PDET_L_X 52
#define PDET_L_W 206
#define PDET_R_X 268       // RELEASE is size 2 now; FREILASSEN is 120 px
#define PDET_R_W 144
static_assert(PDET_L_X < 233 && 233 < PDET_L_X + PDET_L_W,
              "the panel centre must land on the sheet's PRIMARY button, not between the two");
static_assert(PDET_R_X > PDET_L_X + PDET_L_W + 8,
              "the destructive button needs a real dead gap before it");

uint8_t gymRegion = 0;
uint8_t btlRegion = 0;
#define TRAINERS (TRAINER_SETS[gymRegion % GYM_REGIONS].list)
#define BTL_TRAINERS (TRAINER_SETS[btlRegion % GYM_REGIONS].list)
bool btlPetIn = false;       // was the live pet in the squad?
uint8_t btlTrainGain = 0;    // what the win trained, for the win screen
uint8_t btlTrainWhich = 0;
bool btlLink = false;      // this fight is against another device
bool btlLinkHost = false;

// "Waiting for the rival" has no upper bound of its own -- the idle heartbeat
// that keeps the link alive during a slow decision looks identical to a peer
// that will never answer. Rather than guess a timeout on the player's behalf,
// a QUIT button appears once the wait has run a while, and the player judges
// for themself. Both host and guest can be the one purely waiting (see
// lanIsWaiting()), so this is not a host/guest split.
#define LAN_QUIT_AFTER_MS 30000
bool lanQuitConfirm = false;
static bool btlLeaveAskedInWait = false;   // v13g: the confirm came from the link wait
static uint32_t btlChangedAt = 0;          // v13g: the battle tap guard (BTL_TAP_GUARD_MS)
static bool btlChangedSet = false;
static void btlDrawLeaveConfirm();
uint32_t lanWaitSince = 0;   // 0 = not currently waiting on the rival

// True whenever this device has done everything it can for the current turn
// and is purely waiting on the rival's radio -- render() and battleTap() must
// agree on this or a tap that looks swallowed by the wait screen could still
// land on whatever is invisibly underneath it.
static bool lanIsWaiting() {
  return btlLink && !btlOver &&
         (btlLinkHost ? (btlMyAct && !lan.hasPeerAct())
                      : (lan.state == LINK_WAITING));
}
static bool gymUnlocked(uint8_t idx, bool hard) {
  return idx == 0 || pet.hasBadge(gymRegion, idx - 1, hard);
}

// Team select. Candidate 0 is the live pet, 1..PARTY_SLOTS are the banked
// members, so one bitmask covers the whole pool.
bool pickOpen = false;
// The team picker serves the gym ladder and the LAN screen both. PICK_LAN is
// not a trainer index: squadCap() already returns an uncapped six for anything
// past the roster, which is what a LAN battle wants -- two players who know
// each other can bring what they like.
#define PICK_LAN 0xFF
static void lanOffer(bool host);
uint8_t pickTrainer = 0;
bool pickHard = false;
// Which region the picker was opened FOR, snapshotted when it opens -- the same
// arrangement as btlRegion, and for the same reason. gymRegion belongs to the
// chooser and the player can move it; anything the picker decides has to keep
// pointing at the ladder it was opened from. Forgetting to fill in btlRegion is
// what sent Brock's Onix into every region's gym (issue #4), so the two reads
// this alias replaces are the same shape one screen earlier.
uint8_t pickRegion = 0;
#define PICK_TRAINERS (TRAINER_SETS[pickRegion % GYM_REGIONS].list)
bool lanWantHost = true;   // which button opened the picker
uint16_t squadMask = 0xFFFF;   // everything, until the player says otherwise
uint8_t pickPage = 0;
#define PICK_PER_PAGE 6
// v13k R1 (Brian 2026-12-15 "Redesign now"): two columns of 128 px BETWEEN the
// side tabs (x 100..366, NAV_CONTENT_*), so the picker pages with the same
// tabs as the box. They were 150 px from x 78 and the tabs would have covered
// 22 px of the outer cells. Still 6 a page (HGSS's party screen is 2 x 3), so
// a live pet plus a full party stays 2 pages, as before.
#define PICK_GAP 10
#define PICK_CELL_W ((NAV_CONTENT_X1 - NAV_CONTENT_X0 - PICK_GAP) / 2)   // 128
#define PICK_CELL_H 74
#define PICK_X(i) (NAV_CONTENT_X0 + ((i) % 2) * (PICK_CELL_W + PICK_GAP))
#define PICK_Y(i) (86 + ((i) / 2) * (PICK_CELL_H + 6))
// FIGHT, centred above the BACK pill's hit area (y 372+). Its own BACK button
// went: the pill at 6 o'clock is the one way out of every screen (v11). The page
// dots went too -- the rim's scrollbar already says where you are.
#define PICK_GO_Y 326
#define PICK_BTN_W 200
#define PICK_BTN_H UI_TAP_MIN
#define PICK_GO_X (233 - PICK_BTN_W / 2)
bool playerOpen = false;
bool avatarPickOpen = false;   // the character picker, over the player card
// One badge page per gym region, then the medals. Three ladders will not fit on
// one page, and the page you are on IS the region -- no extra control needed,
// and horizontal paging already works everywhere else.
uint8_t playerPage = 0;
#define PLAYER_PAGES (GYM_REGIONS + 1)
uint8_t uiPlayerMedalsPage() { return GYM_REGIONS; }   // the player card's last page
#define playerBadgeRegion (playerPage % GYM_REGIONS)
uint8_t gymPage = 0;
// v13k F1: the ladder opens on the page of the first leader still to beat
// (all beaten: the first page). Needs gymRegion and gymHard set first.
uint8_t gymNextPage();
#define GYM_ROWS 5
#define GYM_ROW_Y(i) (118 + (i) * 50)   // 118: a dead band under the difficulty pill
#define GYM_ROW_H 44
#define GYM_ROW_INSET 18   // how far a row stops short of the glass, so the
                           // arc scrollbar at RIM_BAR_R has its own lane
void gymRowRect(int i, int *x, int *y, int *w, int *h);
// LAN remains attached to the trainer ladder; Explore is a peer destination on
// the tile axis and no longer hides behind GYMS.
int8_t btlTrainer = -1;      // index into TRAINERS, -1 = a one-off fight
bool btlHard = false;
Combatant btlSquad[TRAINER_TEAM_MAX + 1];
uint8_t btlSquadN = 0, btlSquadAt = 0;
uint8_t btlFoeAt = 0;

// ---------------------------------------------------------------------------
// The bag, and wild encounters.
bool exploreOpen = false;
bool exploreHard = false;
uint8_t exploreRegion = 0xFF;
// WILD (v13e, WILD_final): a region card with the region's three starters
// and its name, a round arrow either side, and two battle-menu cells under it
// -- green EASY (one star) and red HARD (three stars). Each cell STARTS the
// fight; there is no difficulty toggle and no GO. The cells are the battle
// menu's own (BTLM_TOP_W x BTLM_H, fill, 28 px icon over a bold word), so a
// child meets the same button in the wild as in a fight.
// v13k (NAVSYS 2 = B, Brian 02:42): the region's three starters on top, the
// region ITSELF between the R1 side tabs in the middle (the Pokedex chooser's
// region cell: name and caught count), EASY/HARD at the bottom. The round
// arrow discs were a second paging control; the side tabs are the one (R1).
#define WILD_STARTER_CY 116                // the starters' centre line
#define WILD_STARTER_PITCH 92
#define WILD_STARTER_W 84                  // each one's cell (drawThumbCell: long side 72)
#define WILD_STARTER_H 80
#define WILD_REGION_Y (CY - RPICK_H / 2)   // the region cell, centred on the tabs
#define WILD_CELL_Y 290
#define WILD_CELL_HIT_Y0 286               // hit areas: y 286..379 (94 tall), above the strip's
#define WILD_CELL_HIT_Y1 379               //   band (380), split at x 233; where the tabs' hit
                                           //   rects reach down (to y 288, x < 100 / > 365) they win
bool bagOpen = false;
uint8_t bagPage = 0;
#define BAG_PER_PAGE 5
#define BAG_ROW_Y(i) (112 + (i) * 58)
#define ITEM_DISC_R 17    // an item picture's disc (drawItemIcon); the bag rows use it too

// ---------------------------------------------------------------------------
// The Poke Mart. Between EXPLORE and GYM on the tile axis: walk to earn,
// spend at the Mart, then prove it at the gym.
bool martOpen = false;
uint8_t martPage = 0;
// The item pending a buy confirmation; ITEM_NONE means no dialog is up. A
// value rather than a bool, like partyDetail/galleryDetail, since the dialog
// needs to remember WHICH row was tapped.
ItemKey martConfirmItem = ITEM_NONE;
#define MART_PER_PAGE 3
// Rows start well below the wallet block -- it is bold/size-4 and, per
// uiSafeHalfWidth(), needs to sit lower on the round panel than a plain title
// to have the chord width to not hang off the glass. See renderMart().
#define MART_ROW_Y(i) (202 + (i) * 54)
#define MART_ROW_H 48
// Inside the side tabs' lanes (x 94..372, v11): a row that reached under a tab
// would have the tab answer the tap meant for the row.
#define MART_ROW_X 100
#define MART_ROW_W 266

// A wild fight is a different fight, not a trainer fight with a flag: a ball
// works, the foe can run, and RUN is a roll rather than a certainty. Every one
// of those is asked through btlWild, so there is no second opinion about what
// kind of battle is on screen.
bool btlWild = false;
// The wild creature's durable state, kept BESIDE the Combatant because a
// Combatant carries no IVs and none of what a stored record needs. Without it a
// capture would have to re-roll the individual it just caught, and the creature
// you fought would not be the creature you kept.
int16_t wildDex = 0;
uint8_t wildLvl = 1;
uint8_t wildIv[4] = { 0, 0, 0, 0 };   // atk, def, spe, hp
bool wildShiny = false;
bool wildCaught = false;
// What a win handed over, for the settlement lines on the win screen.
ItemKey wildDrops[4] = { ITEM_NONE, ITEM_NONE, ITEM_NONE, ITEM_NONE };
uint8_t wildDropN = 0;
uint8_t btlBagPage = 0;
// The battle bag's pages (v13d). btlBagPage was only ever set to 0, so a
// fifth battle item was unreachable -- the switch grid's old `i < 4` again.
// v13k R1 (Brian: "Redesign now"): four items a page, paged by the side tabs
// like every other paged screen; the "1/3 >" pager cell is gone. ONE function
// says what is in a cell, and both the draw and the tap ask it.
#define BTLBAG_NONE (-1)
#define BTLBAG_PER_PAGE 4
// v13p: what the sheet shows -- usable in battle AND live in THIS fight. A
// gym or trainer fight leaves the Poke Balls off entirely; a wild one keeps them.
uint8_t btlBagUsable() {
  uint8_t c = 0, n = bag.distinctCount();
  for (uint8_t i = 0; i < n; i++) if (itemUsableInBattle(bag.keyAt(i)) && btlBagLive(bag.keyAt(i))) c++;
  return c;
}
uint8_t btlBagPages() {
  uint8_t n = btlBagUsable();
  return n <= BTLBAG_PER_PAGE ? 1 : (uint8_t)((n + BTLBAG_PER_PAGE - 1) / BTLBAG_PER_PAGE);
}
// In a trainer or gym fight the Poke Balls cannot be thrown. v13m greyed them
// and sorted them last; v13p leaves them off the sheet. The draw, the tap's
// deny and btlBagUsable() all ask this one.
bool btlBagLive(int k) { return !itemIsBall((ItemKey)k) || btlWild; }   // int: proto.h sits above items.h
int btlBagCellItem(int cell) {
  int want = btlBagPage * BTLBAG_PER_PAGE + cell, seen = 0;
  uint8_t d = bag.distinctCount();
  for (uint8_t i = 0; i < d; i++) {
    ItemKey k = bag.keyAt(i);
    if (!itemUsableInBattle(k) || !btlBagLive(k)) continue;
    if (seen++ == want) return (int)k;
  }
  return BTLBAG_NONE;
}
// The bag is a SHEET over your side (v13k), as the switch screen is: the foe
// stays in view above it, your plate (and its HP numbers, what a potion is
// for) sits on the sheet's top, centred and clear of the tabs, and the items
// are a 2 x 2 grid between the tabs (x 100..366) -- HGSS's battle bag, a grid
// of items paged left and right. Each cell is the item's picture with its
// count under it, and the name beside them.
#define BTLBAG_SHEET_Y 150     // the switch sheet's top: under the foe's floor (y 139)
#define BTLBAG_PLATE_Y 156
#define BTLBAG_GAP 8
#define BTLBAG_CELL_W ((NAV_CONTENT_X1 - NAV_CONTENT_X0 - BTLBAG_GAP) / 2)   // 129
#define BTLBAG_CELL_H 72
#define BTLBAG_Y0 230
#define BTLBAG_X(i) (NAV_CONTENT_X0 + ((i) % 2) * (BTLBAG_CELL_W + BTLBAG_GAP))
#define BTLBAG_Y(i) (BTLBAG_Y0 + ((i) / 2) * (BTLBAG_CELL_H + BTLBAG_GAP))
// v13p2 (gate M5): a card alone in its row (one item, or the third of three)
// sits centred on the sheet, not in the left column beside an empty slot.
static bool btlBagLoneInRow(int i) {
  return (i % 2) == 0 && btlBagCellItem(i) != BTLBAG_NONE && btlBagCellItem(i + 1) == BTLBAG_NONE;
}
void btlBagCellRect(int i, int *x, int *y, int *w, int *h) {
  *x = btlBagLoneInRow(i) ? (NAV_CONTENT_X0 + NAV_CONTENT_X1 - BTLBAG_CELL_W) / 2 : BTLBAG_X(i);
  *y = BTLBAG_Y(i); *w = BTLBAG_CELL_W; *h = BTLBAG_CELL_H;
}
// Which cell a point is on, or -1. The gaps split down the middle and the
// bottom row keeps 6 px under it, as the move grid's do; nothing reaches the
// tabs (x < 100, x >= 366) or the BACK strip (y 406).
int btlBagCellAt(int16_t x, int16_t y) {
  if (x < NAV_CONTENT_X0 || x >= NAV_CONTENT_X1) return -1;
  const int midX = BTLBAG_X(1) - BTLBAG_GAP / 2, midY = BTLBAG_Y(2) - BTLBAG_GAP / 2;
  if (y < BTLBAG_Y0 - BTLBAG_GAP / 2 || y > BTLBAG_Y(2) + BTLBAG_CELL_H - 1 + 6) return -1;
  int row = y < midY ? 0 : 2;
  if (btlBagLoneInRow(row)) {   // v13p2: the centred card answers its own span (and half a gap)
    int cx, cy, cw, ch; btlBagCellRect(row, &cx, &cy, &cw, &ch);
    return (x >= cx - BTLBAG_GAP / 2 && x < cx + cw + BTLBAG_GAP / 2) ? row : -1;
  }
  return row + (x < midX ? 0 : 1);
}

// Animation. Deliberately built on the thumbnails the screen already draws
// rather than on PmdMon: three PmdMon blobs are live already, and the battle
// has to stay graceful on a board with no SD at all (S_NO_SPRITES). Index 0 is
// you, 1 is the foe.
uint32_t btlLungeUntil[2] = { 0, 0 };   // acted: leans toward the opponent
uint32_t btlHitUntil[2] = { 0, 0 };     // was hit: jitters and flashes
uint16_t btlHpShown[2] = { 0, 0 };      // bars ease toward the real value
// Two streamed sprites, so the creatures can actually swing and flinch. They
// cost ~135 KB of PSRAM each on average and are freed when the fight ends. The
// player's side is NOT the global `pmd`: the active creature may be a banked
// party member rather than the live pet.
PmdMon btlPmd[2];
int16_t btlPmdDex[2] = { 0, 0 };
// A faint used to swap the next creature in instantly, inside the same call
// that resolved the turn -- which is why it felt like a jump cut. The swap is
// now deferred: the fainted one drops out of frame, and the replacement slides
// in only once the player dismisses that message.
uint32_t btlFaintUntil[2] = { 0, 0 };
uint32_t btlEnterUntil[2] = { 0, 0 };
int8_t btlSwapWho = -1;        // 0 = your side, 1 = the foe's, -1 = nothing due
#define BTL_FAINT_MS 700
#define BTL_ENTER_MS 420
// battle menu: 0 = FIGHT/POKEMON, 1 = the moves, 2 = the switch list
uint8_t btlMenu = 0;
// v13: one hit reads as a sequence -- the attacker lunges 24 px out and back
// (eased), the target flashes white twice and shakes 4 px from the moment of
// contact (half the lunge), a burst marks the contact point, then the bar
// drains. 300 + 300 ms, then the drain.
#define BTL_LUNGE_MS 300
#define BTL_LUNGE_PX 24
#define BTL_HIT_MS 300
#define BTL_BURST_MS 200
uint32_t btlHitFrom[2] = { 0, 0 };     // when the flinch starts (0: at once)
bool btlFaintPend[2] = { false, false };   // fainted; sinks when its line shows
char btlMsg[6][40];
uint8_t btlMsgCount = 0;   // queued lines; a tap shows the next
// v13: the HP each line is about, taken when it was said, and when the line on
// screen appeared. The bars drain toward the CURRENT line's figures, and only
// once it has been up BTL_DRAIN_DELAY_MS: "X used Y" reads first, then the bar
// moves -- the whole turn's damage used to drain under the first line.
uint16_t btlMsgHp[6][2];
uint32_t btlMsgAt = 0;
// ...and the animation each line plays when it reaches the screen (v13): the
// second attack of a turn used to play under the first one's text, both at
// once. Bits 0-1 the side that lunges + 1, 2-3 the side hit + 1, 4-5 the side
// that faints + 1. btlSayAnim is the tag for the NEXT line said.
uint8_t btlMsgAnim[6];
uint8_t btlSayAnim = 0;
#define BTL_ANIM(lunge, hit, faint) (uint8_t)(((lunge) + 1) | (((hit) + 1) << 2) | (((faint) + 1) << 4))
#define BTL_DRAIN_DELAY_MS 450
#define BTL_CELL_W 160
#define BTL_CELL_H 54
#define BTL_GRID_X 69
#define BTL_GRID_Y 270
#define BTL_GRID_H (BTL_CELL_H * 2 + 8)
#define BTL_CELL_X(i) (BTL_GRID_X + ((i) % 2) * (BTL_CELL_W + 8))
#define BTL_CELL_Y(i) (BTL_GRID_Y + ((i) / 2) * (BTL_CELL_H + 8))

// A cell's HIT area is bigger than the cell that is drawn. On the board the two
// bottom buttons were much harder to hit than the top two: the drawn cells are
// only 44 px tall, there was an 8 px dead gap between the rows, and everything
// below the bottom row was dead too -- so a finger landing low, or a touch panel
// reading a few pixels high, missed entirely. Nothing else is tappable in this
// area while the grid is open, so the slop costs nothing.
//
// The gap between the two rows and the two columns is split down the middle, and
// the bottom row additionally claims the empty space beneath it.
#define BTL_HIT_PAD 4
// The bottom row keeps extra room downward, but not so much that it reaches the
// BACK bar below it -- the mistake made once already with BOX and CLOSE.
#define BTL_HIT_BOTTOM 6
// BACK, under the grid: the move and switch screens had no way out except
// choosing something.
// The gym list's EASY/HARD pill. It was 24 px tall, which is half a fingertip.
// Sits between the title and the first leader row. At 72 with a 44 px height it
// ran to 116 and overlapped the first row, which begins at 110 -- introduced
// when the pill was enlarged to a real tap target.
#define GYMDIF_Y 60
#define GYMDIF_H UI_TAP_MIN
#define BTL_BACK_W 190
#define BTL_BACK_H UI_TAP_MIN
#define BTL_BACK_X (233 - BTL_BACK_W / 2)
#define BTL_BACK_Y 396
#define BTL_HIT_X0(i) (BTL_CELL_X(i) - BTL_HIT_PAD)
// The far edges stop one pixel short so the four boxes TILE: the gap between
// two cells is split down the middle with no pixel left over and none shared.
#define BTL_HIT_X1(i) (BTL_CELL_X(i) + BTL_CELL_W + BTL_HIT_PAD - 1)
#define BTL_HIT_Y0(i) (BTL_CELL_Y(i) - BTL_HIT_PAD)
#define BTL_HIT_Y1(i) (BTL_CELL_Y(i) + BTL_CELL_H - 1 + \
                       ((i) / 2 ? BTL_HIT_BOTTOM : BTL_HIT_PAD))

// Which cell a point falls in, or -1. Exposed (not static) so a test can sweep
// the panel and prove there are no dead pixels between the cells -- the bug that
// made the bottom row hard to press was a gap, not a wrong rectangle.
int btlCellIndexAt(int16_t x, int16_t y);

// Used by BOTH the move grid and the switch grid. They had a copy each of the
// same rectangle test, which is exactly how two halves of one control drift.
static inline bool btlCellHit(int i, int16_t x, int16_t y) {
  return x >= BTL_HIT_X0(i) && x <= BTL_HIT_X1(i) &&
         y >= BTL_HIT_Y0(i) && y <= BTL_HIT_Y1(i);
}
// A cell's drawn rectangle, for tests that read what is drawn in it.
void btlCellRect(int i, int *x, int *y, int *w, int *h) {
  *x = BTL_CELL_X(i); *y = BTL_CELL_Y(i); *w = BTL_CELL_W; *h = BTL_CELL_H;
}
// v13c: the switch screen holds the whole squad. It drew and answered only
// cells 0-3 of the 2x2 grid while a squad holds six, so the 5th and 6th were
// unreachable mid-fight. Now three rows of the same cells (BTL_CELL_W x H,
// 8 px apart, the same 4 px split of each gap and 6 px under the bottom row)
// on a sheet that rises over your side of the field -- FireRed's party
// screen, kept on the glass with the foe still in view above it. The bottom
// row ends at y 366 (outer corners inside r 221) and its hit band at 372,
// clear of BACK's hit area from y 396. Your own side (floor, creature,
// plate) is not drawn under the sheet: the cells carry its name and HP, and a
// creature sliced by the sheet's edge read as a glitch.
#define BTL_SW_SLOTS TRAINER_TEAM_MAX                   // 6
#define BTL_SW_Y0 188
#define BTL_SW_SHEET_Y 150     // the sheet's top edge: under the foe's floor (y 139)
#define BTL_SW_ROWS ((BTL_SW_SLOTS + 1) / 2)
#define BTL_SW_Y(i) (BTL_SW_Y0 + ((i) / 2) * (BTL_CELL_H + 8))
void btlSwitchCellRect(int i, int *x, int *y, int *w, int *h) {
  *x = BTL_CELL_X(i); *y = BTL_SW_Y(i); *w = BTL_CELL_W; *h = BTL_CELL_H;
}
// Which switch cell a point falls in, or -1: render, tap and tests all ask
// this one function. Cells tile their gaps, as the 2x2 grid's do.
int btlSwitchIndexAt(int16_t x, int16_t y) {
  for (int i = 0; i < BTL_SW_SLOTS; i++) {
    bool last = i / 2 == BTL_SW_ROWS - 1;
    if (x >= BTL_HIT_X0(i) && x <= BTL_HIT_X1(i) &&
        y >= BTL_SW_Y(i) - BTL_HIT_PAD &&
        y <= BTL_SW_Y(i) + BTL_CELL_H - 1 + (last ? BTL_HIT_BOTTOM : BTL_HIT_PAD)) return i;
  }
  return -1;
}
// v13: the battle's first menu -- FIGHT, BAG, PARTY, RUN -- gets its own
// bigger geometry (the move, bag and switch grids keep BTL_CELL_*, and their
// BACK pill stays where it is). Two rows following the circle: the top row is
// wide, the bottom row narrows to stay on the glass (every corner inside r 229).
// Each cell is a colour, a 28 px icon and a bold size-2 word, so a child who
// cannot read yet tells FIGHT from RUN by colour and picture. The bottom row
// ends at y 418, its outer corners at r 221 (it reached y 434 before).
#define BTLM_TOP_Y 258
#define BTLM_BOT_Y 342
#define BTLM_H 76
#define BTLM_ICON 28
#define BTLM_TOP_X0 47
#define BTLM_TOP_W 182
#define BTLM_BOT_X0 112
#define BTLM_BOT_W 117
#define BTLM_GAP 8
void btlMenuCellRect(int i, int *x, int *y, int *w, int *h) {
  bool top = i < 2;
  *w = top ? BTLM_TOP_W : BTLM_BOT_W;
  *x = (i % 2) ? 233 + BTLM_GAP / 2 : 233 - BTLM_GAP / 2 - *w;
  *y = top ? BTLM_TOP_Y : BTLM_BOT_Y;
  *h = BTLM_H;
}
// The hit areas tile the whole lower panel: split at x 233 and at y 338 (the
// middle of the gap between the rows), the top row from y 244, the bottom row
// down to the bezel. Each is >= 94 px tall and
// >= 125 px wide where a finger can reach it.
#define BTLM_HIT_Y0 244
#define BTLM_HIT_MID 338
int btlMenuIndexAt(int16_t x, int16_t y) {
  if (y < BTLM_HIT_Y0 || y > 465 || x < 0 || x > 465) return -1;
  return (y < BTLM_HIT_MID ? 0 : 2) + (x < 233 ? 0 : 1);
}
#define TRAIN_X 73
#define TRAIN_Y 96
#define TRAIN_W 320
#define TRAIN_H 290   // +16: the hint under the rows is size 2 and may wrap
#define TRAIN_ROW_H 56
#define TRAIN_ROW_GAP 8
#define TRAIN_ROW_Y(i) (TRAIN_Y + 54 + (i) * (TRAIN_ROW_H + TRAIN_ROW_GAP))

// las 9 especies con sprite propio en flash (respaldo sin SD): dex -> indice
int flashIdxForDex(int16_t dex) {
  static const int8_t IDX[10] = { -1, 3, 4, 5, 0, 1, 2, 6, 7, 8 };
  return (dex >= 1 && dex <= 9) ? IDX[dex] : -1;
}

#define CX 233  // centro de la pantalla redonda
#define CY 233
#define UI_R 233   // the glass is a CIRCLE, and every full-width layout must ask
#define HEADER_NAME_Y 52
#define MENU_TAP_BOTTOM UI_TAP_FINGER   // the menu's tap band: y 0..93
#define CARD_PET_GROUND 230   // the profile card's portrait feet (was 206)
#define CELEB_Y 84      // the celebration pill sits over the status line (y 90)
#define CELEB_H 26
#define HEADER_NAME_H 24
#define PET_CY 202  // centro vertical del sprite

// Half the usable width at row y: the chord of the panel at that height.
//
// A layout that picks ONE width for every row is wrong twice -- it wastes the
// middle, where the full 466 px is available, and it hangs the corners of its
// top and bottom rows off the glass. Both had shipped: the gym ladder drew five
// identical 326 px rows over y 110..374, where the real chord runs 448 down to
// 372. Derive it, never restate it; this is the only place the circle is solved.
int uiSafeHalfWidth(int y) {
  int dy = y - CY;
  if (dy <= -UI_R || dy >= UI_R) return 0;
  return (int)sqrtf((float)(UI_R * UI_R - dy * dy));
}

// The narrower of the two chords a box spanning y0..y1 must fit inside. A
// rounded row is widest at its vertical middle, but its CORNERS are what leave
// the circle, so it has to be sized by its worst edge rather than its centre.
int uiSafeHalfWidthFor(int y0, int y1) {
  int a = uiSafeHalfWidth(y0), b = uiSafeHalfWidth(y1);
  return a < b ? a : b;
}

// An arc segment: Arduino_GFX has no arc primitive, so it is stamped from
// overlapping dots. Angles are degrees clockwise from 12 o'clock.
void uiArc(int cx, int cy, int r, int a0, int a1, int w, uint16_t col) {
  if (a1 < a0) { int t = a0; a0 = a1; a1 = t; }
  int rad = w / 2;
  if (rad < 1) rad = 1;
  int n = (int)(((a1 - a0) * 0.01745f * r) / rad) + 1;   // dots must overlap
  for (int i = 0; i <= n; i++) {
    float ang = ((float)a0 + (float)(a1 - a0) * (float)i / (float)n - 90.0f) * 0.01745329f;
    gfx->fillCircle(cx + (int)(cosf(ang) * r), cy + (int)(sinf(ang) * r), rad, col);
  }
}

// The gesture model. Its tables and handlers live down beside uiCurrentScreen(),
// but handleTouch() and onSwipe() sit ~1000 lines above them.
#define TILE_COUNT 7   // PLAYER . PARTY . [PET] . EXPLORE . MART . GYM . DEX
#define TILE_PET 2
#define TILE_PLAYER 0
#define RIM_STEP 20    // degrees of arc per page
#define RIM_BAR_R 222  // where the arc scrollbar is drawn
// About 3:45 to 5 o'clock. Angles are clockwise from 12. It used to run 2 to 5
// o'clock, which is where the right-hand tile tab sits now (3 o'clock), and the
// bottom is the BACK pill's. The bar IS the handle: a page drag arms only on a
// touch that starts on it (uiOnRimBar), not anywhere past a radius -- a swipe
// that merely started near the edge used to page the Mart instead of leaving it.
#define RIM_BAR_A0 112
#define RIM_BAR_A1 138   // v13e: ends above the nav strip (y 406); it ran to 152, under it
#define RIM_GRAB_R 186   // a touch this far out, on the bar's angles, grabs it
#define RIM_GRAB_SLACK 10   // degrees either side of the bar that still grab it
#define RIM_HOLD_R 160   // a grabbed drag that comes further in than this lets go

// A gym row's rectangle -- as wide as the panel allows AT ITS OWN HEIGHT, so
// the ladder bulges in the middle instead of throwing away 66 px there and
// hanging its top and bottom corners off the glass. The draw path and the tap
// path both ask this; they used to share the literals 70 and 396.
void gymRowRect(int i, int *x, int *y, int *w, int *h) {
  int ry = GYM_ROW_Y(i);
  int half = uiSafeHalfWidthFor(ry, ry + GYM_ROW_H) - GYM_ROW_INSET;
  if (half > NAV_CONTENT_HALF) half = NAV_CONTENT_HALF;   // clear of the side tabs
  if (x) *x = CX - half;
  if (y) *y = ry;
  if (w) *w = half * 2;
  if (h) *h = GYM_ROW_H;
}

static const uint16_t INK_K = 0x18C4;  // spriteColor('k')
uint16_t gPmdSilCol = INK_K;   // a silhouette's colour; the battle's hit flash sets white
uint16_t gPmdAtSilCol = INK_K; // drawPmdAtScale()'s silhouette; the dex card sets slate for unseen (v13i)
int gPmdPostDx = 0;            // added AFTER the glass fit: the battle's shake (+-4)

// botones de icono siguiendo el arco inferior de la pantalla redonda
// (los exteriores van mas altos para no salirse del circulo)
struct Btn {
  int16_t cx, cy;
  const char *const *icon;
};
// Five across the arc: spacing tightened 62 -> 54 so the outer pair stays far
// enough in to keep its old y. Lifting them instead would have run the row into
// the ENE/HYG bars, which end at y=361 -- the buttons are 52 tall, so any centre
// above 387 overlaps them.
// Four, not five. The ball had its own icon here until it became DEFENCE's
// trainer and moved into the training menu -- at which point tapping it just
// opened the same menu the dumbbell does, two icons for one destination.
//
// They sit on the panel's curve: y = 372 - dx^2/1100, the outer pair lifted so
// the row stays on glass. At 80 px and 88 px apart the outermost reaches radius
// 220 of 233 -- the row cannot grow again without losing an icon, because four
// UI_TAP_FINGER targets need 392 px of chord and reach radius 222.
#define BTN_COUNT 4
// Referred to by NAME, never by literal index. Removing the ball icon shifted
// every index by one and drawButtons() still had `i != 2` meaning LIGHT -- which
// silently made the BATH button the one that wakes the pet.
#define BTN_FOOD  0
#define BTN_LIGHT 1
#define BTN_BATH  2
#define BTN_TRAIN 3
Btn buttons[BTN_COUNT] = {
  {  92, 352, SPR_ICON_FOOD },   // comer
  { 186, 370, SPR_ICON_LIGHT },  // luz
  { 280, 370, SPR_ICON_CLEAN },  // bano
  { 374, 352, SPR_ICON_TRAIN },  // entrenar
};
// The GRAPHIC is 72 px and the HIT AREA is 94. They were the same 80 px, which
// looked heavy without actually reaching the finger floor -- the usual answer
// here is a target bigger than the thing it draws, which is what the battle
// grid and the egg pill already do. At a 94 px pitch the four hit discs are
// exactly tangent: no overlap to make a tap ambiguous, no gap to swallow one.
#define BTN_HALF 36
#define BTN_ICON_S 3   // the 16 px icon map's scale inside the tile
#define BTN_HIT 47

// grietas del huevo (pixeles 'k' sobre el sprite)
static const uint8_t CRACK1[][2] = { {15,8},{16,9},{15,10} };
static const uint8_t CRACK2[][2] = { {11,13},{12,14},{11,15},{20,12},{19,13},{20,14} };
// estrellas del modo noche
static const uint16_t STARS[][2] = { {120,140},{330,120},{370,210},{95,230},{280,90},{160,95} };

bool wasPressed = false;
// eleccion de inicial (primera partida): Bulbasaur / Charmander / Squirtle, 3 filas
// The first-boot starter list is the FRONT of each region's starter array in
// dex.h -- not a copy of it. That array is also the pool a region's first egg
// is drawn from (pet.cpp rollInRegion), where Kanto's five deliberately include
// Pikachu and Eevee; the choice screen shows the canonical three and leaves the
// rest to the egg. starter_test pins the first three of every region, so
// reordering that array cannot silently change the first screen anyone sees.
#define STARTER_SHOWN 3
int16_t starterOf(uint8_t region, uint8_t i) {
  const RegionInfo &rg = REGIONS[region % REGION_COUNT];
  if (i >= rg.starterCount) i = 0;
  return rg.starters[i];
}
uint8_t starterCountShown(uint8_t region) {
  uint8_t n = REGIONS[region % REGION_COUNT].starterCount;
  return n < STARTER_SHOWN ? n : STARTER_SHOWN;
}

// First boot runs region -> starter. This is NOT persisted: a reset between the
// two lands back on the region, which is the harmless direction to fail in --
// nothing has been chosen yet, and pet.setRegion() is idempotent.
static bool starterRegionDone = false;
#define STARTER_ROW_Y 110
#define STARTER_ROW_H 70
#define STARTER_ROW_GAP 8
// boton-CTA de evolucion
// v13g: ABOVE the creature's head, in the status line's place (the line stands
// down while it shows, as it does for a celebration). Where it has been:
//   y 172 (v12)  over the creature's head -- the one moment worth watching it
//   y 410 (v13e) on the nav strip, hiding its name and dots
//   y 360 (v13f) above the strip, with the care row shrunk to 52 px tiles:
//                LIGHT and BATH were left 48 px tall, half a fingertip
// Here nothing else moves. The band between the title's plate (ends y 76) and
// the highest any creature is drawn (PET_TOP_MIN, 112) is the pill's: the
// GRAPHIC sits wholly inside it, so it can never cover a creature. The HIT
// area is wider than the graphic and runs down to the top of THIS creature's
// tallest home pose (uiEvolveHitBottom), so a tap on the creature pets it --
// except where that would leave the pill under the 44 px hard floor
// (EVO_HIT_MIN_H): a creature that fills to y 112 (WARTORTLE) gives its top
// 9 rows to EVOLVE while the pill shows, and is petted lower on its body.
// Size 2 type: the title stays the only size-3 line.
#define EVO_PILL_W 150             // the drawn pill
#define EVO_PILL_H 30
#define EVO_PILL_X (CX - EVO_PILL_W / 2)
#define EVO_PILL_Y 81              // 81..110: 4 px under the title plate, 1 over PET_TOP_MIN
#define EVO_HIT_W 220              // the hit area: x 123..342, on the glass (half-chord 173 at y 77)
#define EVO_HIT_X (CX - EVO_HIT_W / 2)
#define EVO_HIT_Y 77               // the row under the title plate: the title still opens the menu
#define EVO_HIT_MIN_H UI_TAP_MIN   // v13g: never shorter than the hard floor, even over a tall creature's head
// boton-CTA de despedida (mas ancho: lleva el nombre + frase)
#define FAR_BTN_W 408
#define FAR_BTN_H 58
#define FAR_BTN_X (CX - FAR_BTN_W / 2)
#define FAR_BTN_Y 176

// The food choice (v13d): the four foods take the care row's own four tiles,
// in place, while it is open. It used to be a floating white tray over the
// pet's belly that hid the HOME label; now nothing covers the pet, and the
// food is where the apple button just was. Drawn and hit through buttons[]
// (uiCareButtonAt), so the tiles and the taps cannot drift apart.
// v13r (option B): the FEED tile is a bowl of berries, and tile 0 of the
// choice is the red berry itself -- the tile you tapped turns into a food.
static const char *const *const FEED_ICONS[BTN_COUNT] = {
  SPR_ICON_BERRY_R, SPR_ICON_BERRY_B, SPR_ICON_BERRY_G, SPR_ICON_CANDY };
// el CST9217 avisa por el pin INT cuando hay datos tactiles; lo usamos para no
// leer el bus I2C mientras el chip esta dormido (esa lectura se colgaba ~1s)
volatile bool gTouchIrq = false;
// Touch evidence for HEALTH, so a board can show without hands whether the
// CST9217 still signals while the screen is off: INT edges (all, and while
// off), reads made while off and how many of them found a finger, and the
// slowest read (a read of an idle CST9217 has been seen to stall).
volatile uint32_t gTouchIrqN = 0, gTouchIrqOffN = 0;
uint32_t gTouchReadsOff = 0, gTouchPtsOff = 0, gTouchReadMaxMs = 0;
// Reads of TOUCH_SLOW_READ_MS or more (screen on or off), and the uptime of the
// last one, so a stall can be matched to what the board was doing then.
#define TOUCH_SLOW_READ_MS 500
uint32_t gTouchSlowReads = 0, gTouchSlowAtS = 0;
extern bool screenOff;
void IRAM_ATTR touchIsr() {
  gTouchIrq = true;
  gTouchIrqN++;
  if (screenOff) gTouchIrqOffN++;
}
// While the screen is off, a touch is looked for by three means, not one:
//  - the INT edge (the only way v9 had; on the owner's board a tap after
//    auto-off did not wake it),
//  - TP_INT's LEVEL, every pass: a line held low by a report nobody read makes
//    no new falling edge, but it is still low,
//  - an I2C poll every TOUCH_OFF_POLL_MS whatever INT does.
// An idle CST9217 has been seen to stall a read for ~1 s (see handleTouch), and
// a stall every 100 ms would starve the pedometer and keep the CPU busy. So a
// read that takes TOUCH_STALL_MS or more backs the poll off to
// TOUCH_OFF_POLL_SLOW_MS; a fast read brings it back. HEALTH's readmax= shows
// which case a board is in.
#define TOUCH_OFF_POLL_MS 100
#define TOUCH_OFF_POLL_SLOW_MS 2000
#define TOUCH_STALL_MS 100
uint32_t lastRender = 0;
// proteccion del AMOLED: atenuado por inactividad
uint32_t lastInteract = 0;
// v13j: the last TOUCH (or a hand bringing the screen back). Unlike lastInteract
// it is not moved by the console or by the creature's own visible events: it is
// what Pet::nightIdleMs measures ("has anyone been here?").
uint32_t gLastTouchMs = 0;
uint8_t dimStage = 0;        // 0 awake, 1 dimmed (DIM1_MS), 2 nearly off (DIM2_MS)
// Idle time before the panel dims, then drops to near-black. They were 90 s and
// 5 min; the panel is the biggest single draw on the board (a cream screen is
// almost every pixel lit on an AMOLED), so they come in to 30 s and 2 min. The
// periodic save still flushes the moment the panel dims.
#define DIM1_MS 30000UL
#define DIM2_MS 120000UL
// Time from t to now, and 0 when t is LATER than now. loop() reads `now` once at
// the top, then a touch, a serial command or a wake in the same pass stamps
// lastInteract with a later millis(). A plain unsigned now - lastInteract then
// wraps to ~4.29e9 ms: the screen read as idle for 49 days and auto-off blanked
// it again within a second of every wake (v9 and v10 on the board). Every idle
// sum below goes through this; the signed difference also survives millis()
// wrapping.
uint32_t msSince(uint32_t now, uint32_t t) {
  int32_t d = (int32_t)(now - t);
  return d < 0 ? 0 : (uint32_t)d;
}
uint8_t dimStageFor(uint32_t idle) { return idle > DIM2_MS ? 2 : idle > DIM1_MS ? 1 : 0; }
uint8_t gBrightness = 0;     // what the panel was last told, for HEALTH
// Idle time before the screen turns itself off, through the same screenPower()
// a PWR short press uses. Only where autoOffAllowed() says so.
#define AUTO_OFF_MS 120000UL
const char *gScreenOffWhy = "pwr";   // "pwr" or "auto", for HEALTH while off
// Why the screen last came ON, and how many times each way, for HEALTH: a
// screen found on that nobody woke says which path did it.
const char *gScreenOnWhy = "boot";
uint32_t gWakesPwr = 0, gWakesTouch = 0, gWakesCmd = 0;
uint32_t autoOffHeldAt = 0;          // the last time a screen held the timer off
// DEVPOWER ON|OFF (v13e): a dev switch that holds every AUTOMATIC power save
// off -- the idle dim (updateBrightness), auto-off (autoOffAllowed) and so the
// screen-off CPU drop and panel sleep that only auto-off reaches unasked -- so
// the USB serial link stays up on a desk. RAM only: never in NVS or the save,
// and setup() clears it, so every boot is OFF and a board in a child's hands
// always sleeps. PWR and the SLEEP command still turn the screen off: those
// are asked for. STATS and HEALTH (powerReport, so the heartbeat too) print it.
bool gDevPower = false;

// The CPU clock in each state. Drawing a 466x466 frame wants the full 240 MHz;
// with the screen off nothing is drawn, and the loop only polls the pedometer
// (every 30 ms), the PWR key and touch -- 80 MHz is plenty, and the lowest
// clock at which the APB, and with it I2C, I2S and USB serial, stay at speed.
#define CPU_MHZ_AWAKE 240
#define CPU_MHZ_SCREEN_OFF 80

// The USB link monitor (v12g; usblink.h has the why). Passive: it reads the
// controller (usbhw.cpp) and never drives the link. When the link dies it
// stores a death record in NVS, in its OWN namespace -- never the save's.
// The functions are below renderReport(), next to powerReport(), because the
// record reads the render and screen state declared further down.
UsbLink gUsbLink;
#define USBDEATH_NS "usbdeath"
UsbDeathRec gUsbDeathPrev[2], gUsbDeathNow[2];  // [0] death, [1] alive
bool gUsbDeathPrevOk[2], gUsbDeathNowOk[2];     // prev: found at boot; now: taken this boot
uint32_t gUsbDeathSkipped = 0;                  // records not stored (NVS low, or refused)

bool swallowGesture = false; // el toque que despierta no acciona nada
uint32_t holdStart = 0;     // pulsacion larga sobre el bicho
uint8_t choiceKind = 0;     // dialogo de decision: 0 ninguno, 1 evolucion, 2 despedida
uint32_t choiceUntil = 0;   // se cierra solo a este millis
int16_t tX0, tY0, tXl, tYl; // gesto en curso (inicio y ultima posicion)
uint32_t tStart = 0;
bool holdFired = false;
// Rim-drag state. Decided at touch-down: a gesture that starts on the arc
// scrollbar (uiOnRimBar) and moves along it is a scroll, and never also
// resolves as a swipe or a tap. One that leaves the rim before it pages is
// released and resolves as an ordinary gesture.
bool rimActive = false;
bool rimMoved = false;
float rimA0 = 0;
int rimSteps = 0;

// NVS has just been replaced -- emptied by WIPE, or overwritten by an IMPORT --
// and we are waiting to restart into it. Nothing may write the in-RAM creature
// back over it in the meantime. Every path that rewrites NVS and then restarts
// must set it (those two are all of them: grep ESP.restart).
bool saveInhibited = false;

// Flush a pending save because power is about to go away: the PWR key on its way
// to the AXP2101's hardware cut, the battery's low warning, or a software
// restart. THE single answer for all three, so the one case where it must NOT
// happen cannot be forgotten by whoever adds the fourth -- see CLAUDE.md § "A
// rule enforced in one path but not in its twin", which is a list of what
// happens when three callers each keep their own copy of a guard.
//
// Deliberately ignores the dim/off gate that the periodic autosave in loop()
// obeys. That gate exists so a ~1 s flash write is never visible mid-animation;
// a visible stutter is a far smaller price than the last few minutes of a
// creature's life.
void flushBeforePowerLoss(const char *why) {
  if (saveInhibited) return;
  if (!pet.savePending()) return;
  Serial.printf("save: flushing (%s)\n", why);
  pet.flushSave();
}

static bool serialWriteBounded(const char *p, int len);   // defined with TOUCHLOG; EXPORT uses it too

// The save's load at boot, in one place so a test runs exactly what setup()
// does. v13i: CAUGHT means "ever in your party or box", so whatever is banked
// now is caught -- the migration for a save from before the three dex levels.
// Here, not in Pet::begin(): the party is not Pet's. v13q: and it is WRITTEN
// at once. It used to ride pendingSave, which flushes only when the panel
// dims, so a board read back over serial (EXPORT) before that -- or switched
// off first -- kept a creature in the box with its Pokedex entry unmarked
// (Bom's BOXADD Charizard, 2026-12-15 23:04). Idempotent: no change, no write.
void bootLoadSave() {
  party.begin();
  bag.begin();
  pet.begin();
  if (pet.dexAbsorbOwned(party)) pet.saveNow();
}

void setup() {
  gDevPower = false;   // DEVPOWER is never carried across a boot (RAM only)
  petSfx = uiSfx;   // the creature's cues join the one-sound-per-gesture rule
  Serial.setRxBufferSize(8192);  // la transferencia a SD llega en bloques de 2 KB
  Serial.begin(115200);
  // CRITICO: sin esto, Serial.print BLOQUEA el juego cuando no hay un
  // monitor serie abierto en el host (el bufer TX del USB CDC se llena
  // y nadie lo vacia) -> con timeout 0 los mensajes se descartan.
  // (v12c) core 3.3.12 HWCDC::write defaults to 100 ms per try and gives up after 20
  // tries (~2 s per call) when the host stops reading; 0 makes every plain
  // print non-blocking (it drops instead). Console blocks that must arrive whole
  // (EXPORT, TOUCHLOG) use serialWriteBounded() and fail loudly instead.
  Serial.setTxTimeoutMs(0);
  Serial.printf("TamaPoke fw v%s\n", FW_VERSION);
  bootReport();   // why the last run ended, and what it was doing
  usbLinkSetup(); // and the USB death record an earlier run left, if any
  loadLang();  // idioma guardado (ES por defecto)
  Wire.begin(IIC_SDA, IIC_SCL);
  // CST9217 (tactil), AXP2101 (PMU) y PCF85063 (RTC) comparten este bus I2C.
  // Red de seguridad para PMU/RTC (SensorLib NO respeta este timeout en el
  // tactil; el cuelgue del tactil dormido se resuelve gateando por INT, ver
  // handleTouch).
  Wire.setTimeOut(50);
  // And the STREAM timeout, a different setting with nearly the same name.
  // SensorLib (touch) and XPowersLib (PMU) both read with requestFrom() then
  // readBytes(). requestFrom() is synchronous: whatever arrived is already in
  // the buffer, so readBytes() only ever waits when a read came back short --
  // and then it spins for Stream's default 1000 ms. That is the 1001 ms touch
  // read HEALTH showed (readmax=1001ms) and a loop frozen for a second. Nothing
  // is coming that late, so 10 ms only bounds the failure.
  Wire.setTimeout(10);

  // CRITICO: encender la alimentacion del panel (BLDO1=OLED VDD 3.3V) ANTES de
  // inicializar el display. Si el PMU se reseteo (drenaje total), este rail
  // queda OFF y la pantalla se ve negra aunque el resto de la placa funcione.
  pmuEnablePanel();

  // QSPI a 80MHz (por defecto 40): el flush del framebuffer es el cuello de
  // botella del fps (~56ms a 40MHz). Si el panel mostrara basura, bajar a 40M.
  if (!gfx->begin(80000000)) Serial.println("gfx->begin() failed");
  panel->setBrightness(180);

  touch.setPins(TP_RESET, TP_INT);
  bool touchOk = false;
  for (int i = 0; i < 3 && !touchOk; i++) {  // a veces falla al primer intento
    touchOk = touch.begin(Wire, 0x5A, IIC_SDA, IIC_SCL);
    if (!touchOk) delay(150);
  }
  if (!touchOk) Serial.println("CST9217 not detected");
  // begin() deja el chip en modo comando (lee la identidad y no sale);
  // hace falta un reset por hardware para que vuelva a reportar toques
  touch.reset();
  touch.setMaxCoordinates(LCD_WIDTH, LCD_HEIGHT);
  touch.setMirrorXY(true, true);  // el panel esta montado girado 180 grados
  // INT activo-bajo: salta cuando hay datos. Gatea las lecturas I2C (ver loop)
  pinMode(TP_INT, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(TP_INT), touchIsr, FALLING);

  bootLoadSave();
  sdBegin();
  thumbs.load();

  // reloj real: aplica el tiempo que estuvo apagado
  rtcBegin();
  batBegin();
  pwrSetup();
  if (!pedoBegin()) Serial.println("pedometer: no QMI8658 -- the Mart earns nothing this session");
  uint32_t e = rtcEpoch();
  if (e == 0) {
    rtcSetEpoch(1767225600UL);  // RTC virgen: semilla (la hora absoluta da igual,
    e = rtcEpoch();             // solo importan las diferencias)
    Serial.println("RTC has no time: seeded, no offline progression this time");
    pet.clockUnset = true;      // v13h: a seeded hour means nothing -- no bedtime
  }                             // until somebody sets the clock (setClock clears it)
  pet.syncClock(e);
  pet.lookedAt();               // switching it on in the morning is the first look

  audioBegin();  // ES8311 + I2S + amplificador (suena un jingle de arranque)

  // After everything has loaded, so the figure reflects a real save rather than
  // an empty one. A full partition is erased WHOLE by the core on the next boot,
  // so this number trending down over a soak test is the only warning there is.
  nvsReport("boot");

  // Covers the SOFTWARE restarts -- ESP.restart() after an IMPORT, and the one
  // the serial console does. It does NOT cover the AXP2101's 4-second hardware
  // power-off, which tells the firmware nothing at all; that is what the
  // long-press flush in loop() is for.
  esp_register_shutdown_handler([]() { flushBeforePowerLoss("shutdown"); });

  lastInteract = millis();
  gLastTouchMs = lastInteract;
}

// carga/descarga el sprite de SD cuando cambia la especie
void ensureMon() {
  if (pet.speciesId == monFor && monShinyFor == pet.shiny && !sdDirty) return;
  sdDirty = false;
  monFor = pet.speciesId;
  monShinyFor = pet.shiny;
  mon.unload();
  pmd.unload();
  beh.x = beh.targetX = 233;
  beh.mode = 0;
  beh.until = 0;
  if (pet.speciesId >= 1 && pet.speciesId <= DEX_COUNT) {
    pmd.load(pet.speciesId, pet.shiny);          // principal: PMD
    if (!pmd.loaded) mon.load(pet.speciesId, pet.shiny);  // respaldo: B/N
  }
}

// One line for both HEALTH paths (the 5-minute heartbeat and the typed
// command), so neither reports less than the other. under= counts the times the
// DMA ran dry in the middle of a sound -- the stutter; it should stay 0 over a
// soak. "n/a" means the driver hook could not be installed on this board.
// The charger and the battery, for HEALTH and the 5-minute heartbeat. The
// AXP2101 has no current gauge, so the drain is read as a voltage TREND: dmv is
// the change since the previous report, which over a soak gives mV per 5 min.
void chargeReport() {
  ChargeInfo c = chargeInfo();
  static uint16_t lastMv = 0;
  int dmv = (lastMv && c.batMv) ? (int)c.batMv - (int)lastMv : 0;
  if (c.batMv) lastMv = c.batMv;
  Serial.printf("chg state=%s icc=%umA vbuslim=%umA usb=%d bat=%umV pct=%d dmv=%d\n",
                c.state, c.iccMa, c.vbusLimMa, c.usb ? 1 : 0, c.batMv, c.pct, dmv);
}

// What a main-screen frame costs on THIS board (v12: the creature grew to ~8x
// and the sky became a full-screen picture). avg/max over the frames since the
// last report, in microseconds, render() alone -- the panel flush runs on its
// own DMA. The frame budget is the 100 ms redraw; HEALTH says how much is used.
struct RenderStat { uint32_t n = 0, sumUs = 0, maxUs = 0, lastUs = 0; };
RenderStat gRenderMain;
// Where a main-screen frame's time goes (v12d): the scene copy, the plates and
// the panel flush, in microseconds summed over the frames counted above. HEALTH
// prints their averages, so the next hardware run says which one is the cost
// instead of this file guessing.
struct PhaseUs { uint32_t scene = 0, plates = 0, flush = 0, px = 0, full = 0; };
PhaseUs gPhFrame, gPhSum;
// Framebuffer traffic this frame, in pixels (2 bytes each), for the code that
// touches the canvas directly rather than through gfx primitives: written by
// the scene copy, the plates and the shadow; read back by the plates and the
// shadow (and by the scene copy when its source is in PSRAM). The emulator adds
// its own count of the primitives; kbd/scene tests assert a ceiling on the sum.
uint32_t gFbDirectWr = 0, gFbDirectRd = 0;
// ---- v12e: the panel gets only what changed ----
//
// v12d measured the main frame at 72 ms on the board, 46 ms of it the panel
// flush -- dead flat, whatever the content, because Arduino_Canvas::flush()
// sends all 466 x 466 pixels every frame (at the 80 MHz QSPI clock the wire
// alone is ~11 ms; the rest is the library byte-swapping 217k pixels out of
// PSRAM, 16 bits at a time, between polled 1024-pixel transfers). A steady
// home frame changes little: the creature's band, a status line, a tick of an
// arc. So:
//
//  - The canvas is cut into 32 x 8 px tiles. Every write into it calls fbOp()
//    with its box and what decides its pixels (op, colour, position). Each
//    tile keeps a hash of the ops that touched it since its last FULL opaque
//    cover (a fillRect, fillScreen or the scene copy over the whole tile):
//    after a cover, a tile's pixels are a function of exactly that op list,
//    so an unchanged hash means unchanged pixels. A tile touched but never
//    covered this frame (it blended over whatever was there) is unknown and
//    always resent; a tile nothing touched is unchanged.
//  - Only the changed tiles go out, merged into address windows, each one cut
//    to the chord of the glass (r 233 + 2 px) over its rows: the corners
//    outside the circle (~21% of the square) are never sent, even on a full
//    flush. The CO5300 takes windows with an even start and an even size;
//    tiles are 32 x 8 and the chord ends are rounded out to even/odd, so
//    every window is.
//  - The pixels are byte-swapped from the PSRAM canvas into an internal DMA
//    stage 32 bits (two pixels) at a time and handed to the bus as raw
//    bytes, the same 0x32/0x3C quad framing the library's writePixels uses.
//  - Everything is sent (inside the glass) on the first frame, whenever the
//    screen changes (uiCurrentScreen()), after the panel is switched off or
//    woken (panelOff/panelWake set gFlushFull), and every FT_REFRESH-th
//    frame regardless -- a backstop against a 32-bit hash collision or a
//    writer that missed its hook, bounded to ~6 s.
//
// The emulator's bus is the panel's GRAM and checks the glass against the
// canvas after every flush (flushpx_test, and every other sketch test).
#define FT_TW 32
#define FT_TH 8
#define FT_COLS ((LCD_WIDTH + FT_TW - 1) / FT_TW)    // 15
#define FT_ROWS ((LCD_HEIGHT + FT_TH - 1) / FT_TH)   // 59
#define FT_GLASS_R 235          // r 233 of glass, and 2 px of margin
#define FT_REFRESH 64           // a full flush at least this often (frames)
#define FT_STAGE_PX (LCD_WIDTH * FT_TH)   // 3,728 px = 7.3 KB of internal DMA RAM
enum : uint8_t { FT_TOUCHED = 1, FT_COVERED = 2, FT_UNKNOWN = 4, FT_SYNCED = 8 };
static uint32_t ftHash[FT_ROWS * FT_COLS], ftSent[FT_ROWS * FT_COLS];
static uint8_t ftFlag[FT_ROWS * FT_COLS];
static int16_t ftChordX0[FT_ROWS], ftChordX1[FT_ROWS];
static uint32_t *ftStage = nullptr;
static bool ftReady = false;
bool gFlushFull = true;        // the next flush sends the whole glass
bool gFlushPartialOff = false; // tests / the FLUSH console command: always full
uint8_t gFlushScr = 255;       // the screen the last flush was of
uint16_t gFlushSince = 0;      // flushes since the last full one
uint32_t gFlushPx = 0;         // pixels the last flush sent
uint16_t gFlushWins = 0;       // address windows the last flush opened
bool gFlushWasFull = false;    // the last flush sent the whole glass
uint32_t gFlushFulls = 0, gFlushCount = 0;

static inline uint32_t ftMix(uint32_t h, uint32_t v) {
  h ^= v; h *= 0x9E3779B1u; h ^= h >> 15; h *= 0x85EBCA77u; return h ^ (h >> 13);
}
void fbOp(int x, int y, int w, int h, uint32_t tag, uint32_t a, uint32_t b, bool cover) {
  uint32_t v = ftMix(ftMix(ftMix(tag * 0x2545F491u, (uint32_t)(uint16_t)x | ((uint32_t)(uint16_t)y << 16)),
                           (uint32_t)(uint16_t)w | ((uint32_t)(uint16_t)h << 16)), a);
  v = ftMix(v, b);
  // a negative size is drawn mirrored; the libraries disagree by one pixel on
  // where, so take both and never call it a cover
  if (w < 0) { x += w; w = 1 - w; cover = false; }
  if (h < 0) { y += h; h = 1 - h; cover = false; }
  int x1 = x + w, y1 = y + h;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  if (x1 > LCD_WIDTH) x1 = LCD_WIDTH;
  if (y1 > LCD_HEIGHT) y1 = LCD_HEIGHT;
  if (x >= x1 || y >= y1) return;
  int c0 = x / FT_TW, c1 = (x1 - 1) / FT_TW, r0 = y / FT_TH, r1 = (y1 - 1) / FT_TH;
  for (int r = r0; r <= r1; r++) {
    int ty0 = r * FT_TH, ty1 = ty0 + FT_TH > LCD_HEIGHT ? LCD_HEIGHT : ty0 + FT_TH;
    bool rowCov = cover && y <= ty0 && y1 >= ty1;
    for (int c = c0; c <= c1; c++) {
      int i = r * FT_COLS + c;
      int tx0 = c * FT_TW, tx1 = tx0 + FT_TW > LCD_WIDTH ? LCD_WIDTH : tx0 + FT_TW;
      if (rowCov && x <= tx0 && x1 >= tx1) {
        ftHash[i] = v;
        ftFlag[i] = (uint8_t)((ftFlag[i] & FT_SYNCED) | FT_TOUCHED | FT_COVERED);
      } else {
        ftHash[i] = ftMix(ftHash[i], v);
        ftFlag[i] |= FT_TOUCHED;
      }
    }
  }
}
// A write whose pixels the tracker cannot vouch for: its tiles go out.
void fbOpUnknown(int x, int y, int w, int h) {
  if (w < 0) { x += w; w = 1 - w; }
  if (h < 0) { y += h; h = 1 - h; }
  int x1 = x + w, y1 = y + h;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  if (x1 > LCD_WIDTH) x1 = LCD_WIDTH;
  if (y1 > LCD_HEIGHT) y1 = LCD_HEIGHT;
  if (x >= x1 || y >= y1) return;
  for (int r = y / FT_TH; r <= (y1 - 1) / FT_TH; r++)
    for (int c = x / FT_TW; c <= (x1 - 1) / FT_TW; c++) ftFlag[r * FT_COLS + c] |= FT_TOUCHED | FT_UNKNOWN;
}
static void ftInit() {
  for (int r = 0; r < FT_ROWS; r++) {
    int y0 = r * FT_TH, y1 = (y0 + FT_TH > LCD_HEIGHT ? LCD_HEIGHT : y0 + FT_TH) - 1;
    // the row of this band nearest the centre has the widest chord
    int dy = (y0 <= 233 && y1 >= 233) ? 0 : (y1 < 233 ? 233 - y1 : y0 - 233);
    float half = sqrtf((float)(FT_GLASS_R * FT_GLASS_R - dy * dy));
    int x0 = (int)floorf(233.0f - half), x1 = (int)ceilf(233.0f + half);
    x0 &= ~1;                    // even start
    x1 |= 1;                     // odd end: an even width
    if (x0 < 0) x0 = 0;
    if (x1 > LCD_WIDTH - 1) x1 = LCD_WIDTH - 1;
    ftChordX0[r] = (int16_t)x0; ftChordX1[r] = (int16_t)x1;
  }
  ftStage = (uint32_t *)heap_caps_malloc(FT_STAGE_PX * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  ftReady = true;
}
// One address window, x/y/w/h all even: the canvas rows byte-swapped into
// the stage (big-endian RGB565, two pixels per 32-bit word) and out.
static void ftSend(const uint16_t *fb, int x, int y, int w, int h) {
  panel->writeAddrWindow(x, y, w, h);
  int per = FT_STAGE_PX / w;
  for (int r = 0; r < h; r += per) {
    int n = h - r < per ? h - r : per;
    uint32_t *d = ftStage;
    for (int k = 0; k < n; k++) {
      const uint32_t *src = (const uint32_t *)(fb + (size_t)(y + r + k) * LCD_WIDTH + x);
      for (int i = 0; i < w / 2; i++) {
        uint32_t v = src[i];
        *d++ = ((v & 0x00FF00FFu) << 8) | ((v >> 8) & 0x00FF00FFu);
      }
    }
    bus->writeBytes((uint8_t *)ftStage, (uint32_t)n * w * 2);
  }
  gFlushPx += (uint32_t)w * h;
  gFlushWins++;
}
void uiNavCompose();
void tpFlush() {
  uiNavCompose();   // nav B: the slide, the nudge and the peek
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb) return;
  if (!ftReady) ftInit();
  uint8_t scr = uiCurrentScreen();
  bool full = gFlushFull || gFlushPartialOff || scr != gFlushScr || ++gFlushSince >= FT_REFRESH || !ftStage;
  gFlushPx = 0; gFlushWins = 0;
  gFlushCount++;
#if defined(ARDUINO_ARCH_ESP32)
  if (!ftStage) {
    // no internal RAM for the stage: the library's own full-frame flush
    gfx->Arduino_Canvas::flush();
    gFlushPx = (uint32_t)LCD_WIDTH * LCD_HEIGHT;
  }
#endif
  panel->startWrite();
  // windows still open from the tile row above, grown while the next row's
  // run of changed tiles has the same left and right edge
  struct Win { int16_t x0, x1, y0, h; };
  Win open[FT_COLS], next[FT_COLS];
  int nOpen = 0;
  for (int r = 0; r < FT_ROWS; r++) {
    bool dirty[FT_COLS];
    for (int c = 0; c < FT_COLS; c++) {
      int i = r * FT_COLS + c;
      uint8_t f = ftFlag[i];
      bool d;
      if (!(f & FT_TOUCHED)) d = false;                      // nothing drew here
      else if ((f & FT_COVERED) && !(f & FT_UNKNOWN)) {
        d = !(f & FT_SYNCED) || ftHash[i] != ftSent[i];
        ftSent[i] = ftHash[i];
        f |= FT_SYNCED;
      } else { d = true; f &= ~FT_SYNCED; }                  // blended over the old frame
      ftFlag[i] = f & FT_SYNCED;                              // next frame starts untouched
      ftHash[i] = 0;
      dirty[c] = d || full;
    }
    int nNext = 0;
    int y0 = r * FT_TH, h = (y0 + FT_TH > LCD_HEIGHT ? LCD_HEIGHT : y0 + FT_TH) - y0;
    for (int c = 0; c < FT_COLS && ftStage;) {
      if (!dirty[c]) { c++; continue; }
      int cs = c;
      while (c < FT_COLS && dirty[c]) c++;
      int x0 = cs * FT_TW, x1 = (c * FT_TW > LCD_WIDTH ? LCD_WIDTH : c * FT_TW) - 1;
      if (x0 < ftChordX0[r]) x0 = ftChordX0[r];
      if (x1 > ftChordX1[r]) x1 = ftChordX1[r];
      if (x0 > x1) continue;
      next[nNext++] = { (int16_t)x0, (int16_t)x1, (int16_t)y0, (int16_t)h };
    }
    // grow the open windows the new runs continue; send the rest
    for (int k = 0; k < nOpen; k++) {
      bool grown = false;
      for (int j = 0; j < nNext; j++)
        if (next[j].h > 0 && next[j].x0 == open[k].x0 && next[j].x1 == open[k].x1) {
          open[k].h += next[j].h; next[j].h = 0; grown = true; break;
        }
      if (!grown) { ftSend(fb, open[k].x0, open[k].y0, open[k].x1 - open[k].x0 + 1, open[k].h); open[k].h = 0; }
    }
    int n = 0;
    for (int k = 0; k < nOpen; k++) if (open[k].h > 0) open[n++] = open[k];
    for (int j = 0; j < nNext; j++) if (next[j].h > 0) open[n++] = next[j];
    nOpen = n;
  }
  for (int k = 0; k < nOpen; k++) ftSend(fb, open[k].x0, open[k].y0, open[k].x1 - open[k].x0 + 1, open[k].h);
  panel->endWrite();
  gFlushScr = scr;
  gFlushWasFull = full;
  if (full) { gFlushFull = false; gFlushSince = 0; gFlushFulls++; }
}

void renderReport() {
  RenderStat &r = gRenderMain;
  Serial.printf("render main n=%lu avg=%luus max=%luus last=%luus scene=%d\n", (unsigned long)r.n,
                (unsigned long)(r.n ? r.sumUs / r.n : 0), (unsigned long)r.maxUs,
                (unsigned long)r.lastUs, homeSceneShown());
  if (r.n)
    Serial.printf("render phases avg: scene=%luus plates=%luus flush=%luus (rest=%luus) px=%lu full=%lu/%lu\n",
                  (unsigned long)(gPhSum.scene / r.n), (unsigned long)(gPhSum.plates / r.n),
                  (unsigned long)(gPhSum.flush / r.n),
                  (unsigned long)((r.sumUs - gPhSum.scene - gPhSum.plates - gPhSum.flush) / r.n),
                  (unsigned long)(gPhSum.px / r.n), (unsigned long)gPhSum.full, (unsigned long)r.n);
  // Internal RAM, for the v12d hang (serial went silent ~45 s after a sweep):
  // DMA-capable free now and its low-water mark, the largest internal block,
  // and where the half-size scene and the flush stage live.
  Serial.printf("mem dma=%u dmamin=%u big=%u scene=%s stage=%s flush=%s\n",
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA),
                (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_DMA),
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                homeSceneWhere(), ftStage ? "int" : "none", gFlushPartialOff ? "full" : "part");
  gPhSum = PhaseUs();
  r.n = 0; r.sumUs = 0; r.maxUs = 0;
}

void audioReport() {
  if (audioUnderrunsCounted())
    Serial.printf("audio vol=%u snd=%s under=%lu short=%lu\n", audioVolume(),
                  audioEnabled() ? "on" : "off", (unsigned long)audioUnderruns(),
                  (unsigned long)audioShortWrites());
  else
    Serial.printf("audio vol=%u snd=%s under=n/a short=%lu\n", audioVolume(),
                  audioEnabled() ? "on" : "off", (unsigned long)audioShortWrites());
}

void loop() {
  uint32_t now = millis();
  // v13h: bedtime waits for an action in progress (the pet adds eating and
  // evolving itself). A dialog counts: it is a question the kid is answering.
  pet.bedtimeHold = gameOpen || sackOpen || spdOpen || battleOpen || bathUntil || choiceKind;
  pet.nightIdleMs = msSince(now, gLastTouchMs);   // v13j: see NIGHT_IDLE_BED_MS
  pet.update(now);
  // the good morning IS the greeting, with the name (v13l: a dream of the day
  // before comes first, 2.5 s still in bed, when there is one)
  if (pet.goodMorning && !lifeDreamBegin()) uiMorning();

  // The link is pumped here rather than from the LAN screen, because it has to
  // keep running through the battle too: linkNowPoll() drains what the radio
  // parked on the WiFi task, and tick() is what resends a lost packet and gives
  // up on a peer that has gone quiet.
  if (lan.live()) {
    linkNowPoll();
    lan.tick(now);
  }

  // avisa con un sonido cuando el bicho pasa a estar listo para evolucionar
  // (incluye el caso de cumplir al despertar). canEvolveNow es false durmiendo.
  static bool wasEvoReady = false;
  bool evoReady = pet.wantEvolveButton();
  if (evoReady && !wasEvoReady) uiSfx(SFX_MEDAL);
  wasEvoReady = evoReady;
  // aviso sombrio cuando el bicho esta a punto de escaparse por abandono
  static bool wasRunReady = false;
  bool runReady = pet.canRunawayNow();
  if (runReady && !wasRunReady) uiDeny();
  wasRunReady = runReady;

  handleTouch();
  lifeTick(now);   // v13l: visitors, gifts, the berry ask, the yawn, anniversaries
  // The link is sampled BEFORE the console runs, so a HEALTH read in this
  // pass reports this pass's clocks rather than the ones from before setup().
  usbLinkPoll();
  handleSerial();
  ensureMon();

  // A sprite pack can arrive long after the card was mounted: the web installer
  // streams it over PUT into the FIRMWARE THAT IS ALREADY RUNNING. gRegionArt was
  // computed once in sdBegin(), so without this the region a player just spent ten
  // minutes downloading stayed greyed out reading NEEDS PACK until they rebooted --
  // indistinguishable, from the player's side, from the download having failed.
  // Quietly, because the host is still parsing this serial stream.
  if (sdArtDirty) {
    sdArtDirty = false;
    sdScanRegionArt(false);
  }

  // A farewell or release just finished: the creature is waiting for a slot.
  // With room it simply joins; with a full party the player is taken straight
  // to the party screen to choose who it replaces, or to let it go.
  if (pet.endedKind != CER_NONE && !partyPick) {
    // party first, then the box; only a full box makes it your choice
    if (party.add(pet.endedMon) || party.boxAdd(pet.endedMon)) {
      snprintf(partyBannerName, sizeof(partyBannerName), "%s",
               pet.endedMon.nick[0] ? pet.endedMon.nick : DEX_TBL[pet.endedMon.dex].name);
      partyBannerUntil = now + 3500;
      pet.clearEnded();
      uiSfx(SFX_MEDAL);
    } else {
      partyPick = true;
      partyOpen = true;
      menuOpen = false;
    }
  }

  // El PMU late sus interrupciones: se leen TODAS de una vez (pwrPoll) y los
  // accesores de abajo consumen lo que vio. Ver rtcbat.cpp: dos sondeos
  // independientes se borrarian los bits el uno al otro.
  static uint32_t lastPwr = 0;
  if (now - lastPwr > 250) {
    lastPwr = now;
    pwrPoll();
    if (pwrShortPressed()) screenPowerWhy(!screenOff, "pwr");
    // The hold is on its way to the AXP2101's own power-off, and the firmware
    // gets no second warning. Flush NOW, ignoring the dim/off gate below: that
    // gate exists so a ~1 s flash write is never visible mid-animation, and a
    // visible stutter is a much smaller price than the last few minutes of a
    // creature's life. Same for the battery's low warning.
    if (pwrLongPressed()) flushBeforePowerLoss("pwr long press");
    if (batLowWarning()) flushBeforePowerLoss("battery low");
  }

  updateBrightness(now);
  autoOffTick(now);

  // vuelca el autoguardado periodico SOLO con la pantalla atenuada/apagada o
  // durmiendo: la escritura a NVS congela ~1s ambos cores (caché de flash off),
  // y aqui no hay animacion que se corte ni dedo esperando respuesta. The panel
  // dims after DIM1_MS (30 s) idle, so this flushes soon after; el uso
  // activo persiste igual por los guardados de cada accion (comer/jugar/...).
  // retryDue() only matters here: a save that just SUCCEEDED clears
  // savePending() regardless, so this can never delay a normal save -- it
  // only throttles retrying a save that is still failing. See its comment in
  // pet.h; without it, this ran on every single loop iteration while dimmed.
  // DEVPOWER holds the dim off, so the flush keeps the moment it would have
  // dimmed (DIM1_MS idle) instead of waiting for a sleep that never comes.
  bool idleFlush = screenOff || dimStage >= 1 || pet.sleeping ||
                   (gDevPower && dimStageFor(msSince(now, lastInteract)) >= 1);
  if (pet.savePending() && pet.retryDue() && idleFlush) {
    pet.flushSave();
  }

  // anota la hora real cada 30 s (se persiste en cada save del juego)
  static uint32_t lastClock = 0;
  if (now - lastClock > 30000) {
    lastClock = now;
    uint32_t e = rtcEpoch();
    if (e) pet.lastSeenEpoch = e;
  }

  // A software magnitude-threshold step detector (see pedometer.cpp -- the
  // chip's own onboard pedometer engine turned out to not work through this
  // library, on this board or apparently anywhere) needs to actually see a
  // footstep's ~50-150ms impact peak, not just sample it once in a while.
  // 30ms keeps that margin without polling every single loop iteration; the
  // CPU is already awake this whole time regardless (loop() never sleeps
  // while the screen is on), so this costs a few extra I2C microseconds per
  // iteration, not a new wake source.
  static uint32_t lastPedo = 0;
  if (now - lastPedo > 30) {
    lastPedo = now;
    uint32_t steps = pedoPollSteps();
    if (steps) pet.addSteps(steps);
  }

  // latido de salud cada 5 min (para el soak test; se descarta si no hay monitor)
  static uint32_t lastHealth = 0;
  if (now - lastHealth > 300000) {
    lastHealth = now;
    Serial.printf("HEALTH up=%lus heap=%u min=%u save=%s\n",
                  (unsigned long)(now / 1000), ESP.getFreeHeap(),
                  ESP.getMinFreeHeap(), pet.saveHealthy() ? "ok" : "BROKEN");
    // NVS headroom rides the same heartbeat as the heap, and for the same
    // reason: the value on its own says little, the trend over a soak says
    // everything. See nvsinfo.cpp for what running out costs.
    nvsReport("health");
    audioReport();
    chargeReport();
    powerReport();
    renderReport();
  }

  // 85 ms en juego/saco: margen seguro para que el redibujado no pise el envio
  // DMA del frame anterior (a 40-65 ms solapaba y causaba flashes negros; con
  // sprites grandes el dibujo tarda mas, asi que se deja colchon)
  //
  // Nothing is drawn with the screen off: the panel is asleep and a frame
  // nobody can see is ~10 full redraws a second of pure cost. Nearly black
  // (dimStage 2, brightness 8) it redraws twice a second -- the creature is
  // still visibly alive, at a fifth of the work.
  uint32_t frameMs = (gameOpen || sackOpen || spdOpen) ? 85 : (dimStage >= 2 ? 500 : 100);
  if (uiNavAnimating() && frameMs > NAV_ANIM_FRAME_MS) frameMs = NAV_ANIM_FRAME_MS;   // nav B: ~5 frames a slide
  if (!screenOff && now - lastRender >= frameMs) {
    lastRender = now;
    uint32_t t0 = micros();
    gPhFrame = PhaseUs();
    render();
    uint32_t dt = micros() - t0;
    if (uiCurrentScreen() == SCR_MAIN) {
      RenderStat &r = gRenderMain;
      gPhSum.scene += gPhFrame.scene; gPhSum.plates += gPhFrame.plates; gPhSum.flush += gPhFrame.flush;
      gPhSum.px += gFlushPx; gPhSum.full += gFlushWasFull ? 1 : 0;
      r.n++; r.sumUs += dt; r.lastUs = dt;
      if (dt > r.maxUs) r.maxUs = dt;
    }
  }

  // Give the core back between passes. loop() used to spin flat out at 240 MHz;
  // a delay lets FreeRTOS run the idle task, which halts the core (WAITI) until
  // the next tick. The pedometer's 30 ms poll above bounds the longest wait, and
  // touch is interrupt-flagged, so 1 ms awake and 20 ms with the screen off cost
  // nothing anyone can feel.
  delay(screenOff ? 20 : (dimStage >= 1 ? 5 : 1));
}

// brillo segun sueno + inactividad (proteccion del AMOLED)
void updateBrightness(uint32_t now) {
  // los eventos visibles despiertan la pantalla solos
  if (pet.evolving() || pet.ceremony || pet.eating() || pet.showHeart()) {
    lastInteract = now;
  }
  uint32_t idle = msSince(now, lastInteract);
  dimStage = gDevPower ? 0 : dimStageFor(idle);   // DEVPOWER ON: no idle dim
  uint8_t target = pet.sleeping ? 25 : (usbPresent() ? 180 : 145);
  if (dimStage == 1) target = pet.sleeping ? 10 : 60;
  else if (dimStage == 2) target = 8;
  if (screenOff) target = 0;
  static uint8_t current = 255;
  if (target != current) {
    current = target;
    panel->setBrightness(target);
  }
  gBrightness = target;
}

// THE one way the screen goes off or comes back, for the PWR key and for a
// touch alike -- two copies of this is § "A rule enforced in one path but not
// in its twin". Off means: brightness 0, the panel's controller asleep
// (DISPOFF + SLPIN, so it stops scanning a black frame), no frames drawn (see
// loop()), and the CPU down to CPU_MHZ_SCREEN_OFF. The pet is told, so it can go
// to bed if it is also night.
//
// screenPower() is the PWR key's and touch's entry; screenPowerWhy() records
// why the screen went off ("pwr" or "auto") for HEALTH. Both are this one body.
void screenPowerWhy(bool off, const char *why) {
  if (off == screenOff) return;
  uint32_t away = msSince(millis(), lastInteract);   // how long nobody touched it
  screenOff = off;
  pet.setScreenOff(off);
  lifeOnScreen(!off);   // v13l: a visitor never survives a screen-off
  if (off) {
    gScreenOffWhy = why;
    updateBrightness(millis());   // screenOff is set, so this is brightness 0
    panelOff();
    setCpuFrequencyMhz(CPU_MHZ_SCREEN_OFF);
  } else {
    gScreenOnWhy = why;
    if (!strcmp(why, "touch")) gWakesTouch++;
    else if (!strcmp(why, "cmd")) gWakesCmd++;
    else gWakesPwr++;
    setCpuFrequencyMhz(CPU_MHZ_AWAKE);
    panelWake();
    lastInteract = millis();
    if (strcmp(why, "cmd")) gLastTouchMs = lastInteract;   // a hand, not the console
    updateBrightness(lastInteract);   // straight back to the awake level
    uiWakeGreet(away);                // v13h: the creature reacts first
  }
}
void screenPower(bool off) { screenPowerWhy(off, "pwr"); }

// How the panel is switched off. SOFT is the default: brightness 0 and DISPOFF,
// the controller stays awake. DEEP adds SLPIN (the controller stops scanning).
//
// v9 shipped DEEP, and on the owner's board a tap after auto-off did not bring
// the screen back while the firmware was alive and still said scr=off. Whether
// the touch stopped signalling or the panel would not come back out of SLPIN
// is NOT known yet -- see the touch counters on HEALTH and the SLEEP/WAKE/
// PANELOFF console commands, which exist to tell the two apart on a board.
// Until a board proves DEEP wakes reliably, the screen goes off SOFT.
// The library's displayOn()/displayOff() are not used: displayOn() sends
// DISPON before SLPOUT, the reverse of the controller's init.
#define PANEL_CMD_SLPIN 0x10
#define PANEL_CMD_SLPOUT 0x11
#define PANEL_CMD_DISPOFF 0x28
#define PANEL_CMD_DISPON 0x29
#define PANEL_SLEEP_WAIT_MS 120   // after SLPIN or SLPOUT, per the CO5300 init
bool gPanelDeep = false;          // PANELOFF DEEP|SOFT on the console
bool gPanelSlept = false;         // the controller was put in SLPIN

void panelOff() {
  gFlushFull = true;    // whatever the panel holds now, the next frame resends all of it
  bus->sendCommand(PANEL_CMD_DISPOFF);
  gPanelSlept = gPanelDeep;
  if (gPanelDeep) {
    delay(PANEL_SLEEP_WAIT_MS);
    bus->sendCommand(PANEL_CMD_SLPIN);
    delay(PANEL_SLEEP_WAIT_MS);
  }
}

// Out of SLPIN it is SLPOUT, 120 ms, then DISPON -- the order the controller's
// own init uses. From a soft off, DISPON alone.
void panelWake() {
  gFlushFull = true;
  if (gPanelSlept) {
    bus->sendCommand(PANEL_CMD_SLPOUT);
    delay(PANEL_SLEEP_WAIT_MS);
    gPanelSlept = false;
  }
  bus->sendCommand(PANEL_CMD_DISPON);
}

// Where the screen may turn itself off. A list of what is ALLOWED, not of what
// is forbidden (CLAUDE.md trap 1): a screen added later stays on until someone
// decides it should not. These are the screens you look at and walk away from.
// Everything else stays on -- a battle, a minigame, the LAN screens, the
// keyboard, the clock setter, the mart, a pick or learn screen -- because the
// player is in the middle of something there.
bool autoOffScreen(uint8_t scr) {
  switch (scr) {
    case SCR_MAIN: case SCR_CARD: case SCR_PLAYER: case SCR_GALLERY:
    case SCR_PARTY: case SCR_BOX: case SCR_MENU: case SCR_BAGSCR: case SCR_AVPICK:
      return true;
    default:
      return false;
  }
}

// A dialog waiting for an answer, on any screen. One function, so a caller
// cannot have its own opinion of what counts.
// The timed ones count only until they expire: render() clears them, but only
// while their own screen is drawn.
bool uiDialogOpen() {
  uint32_t now = millis();
  return (choiceKind && now < choiceUntil) ||
         (feedMenuUntil && now < feedMenuUntil) || releaseConfirm ||
         martConfirmItem != ITEM_NONE || lanQuitConfirm;
}

bool autoOffAllowed() {
  if (gDevPower) return false;   // DEVPOWER ON: the dev's serial link stays up
  return autoOffScreen(uiCurrentScreen()) && !uiDialogOpen() && !linkNowUp();
}

// After AUTO_OFF_MS without a touch (or a serial command), on an allowed
// screen, the screen goes off exactly as a PWR press turns it off. Time spent
// where it is NOT allowed does not count: leaving a long battle or a LAN wait
// starts the two minutes afresh instead of blanking the screen on arrival.
void autoOffTick(uint32_t now) {
  if (screenOff) return;
  if (!autoOffAllowed()) { autoOffHeldAt = now; return; }
  uint32_t idle = msSince(now, lastInteract);
  uint32_t held = msSince(now, autoOffHeldAt);
  if (autoOffHeldAt && held < idle) idle = held;
  if (idle >= AUTO_OFF_MS) screenPowerWhy(true, "auto");
}

// ---- The USB link monitor (see the globals beside gUsbLink) ----

void usbDeathReport();

void usbLinkSetup() {
  usbLinkInit(gUsbLink);
  gUsbDeathPrevOk[0] = gUsbDeathPrevOk[1] = gUsbDeathNowOk[0] = gUsbDeathNowOk[1] = false;
  gUsbDeathSkipped = 0;
  // Read-only: a board that never lost its link has no "usbdeath" namespace,
  // and this does not create one.
  Preferences p;
  if (p.begin(USBDEATH_NS, true)) {
    const char *key[2] = { "d", "a" };
    for (int i = 0; i < 2; i++) {
      size_t n = p.getBytesLength(key[i]);
      gUsbDeathPrevOk[i] = n == sizeof(UsbDeathRec) &&
                           p.getBytes(key[i], &gUsbDeathPrev[i], sizeof(UsbDeathRec)) == n &&
                           usbDeathValid(gUsbDeathPrev[i], n);
    }
    p.end();
  }
  // "a" is removed whenever "d" is written, so a leftover one belongs to an
  // older death; the matching dead_at is the second check.
  if (gUsbDeathPrevOk[1] && (!gUsbDeathPrevOk[0] || gUsbDeathPrev[1].deadAtMs != gUsbDeathPrev[0].deadAtMs))
    gUsbDeathPrevOk[1] = false;
  if (gUsbDeathPrevOk[0]) usbDeathReport();
}

// What the board is doing right now, for the record usbLinkTick() asked for.
static void usbDeathStore(uint8_t kind) {
  const UsbLink &u = gUsbLink;
  uint32_t now = millis();
  UsbDeathRec r;
  memset(&r, 0, sizeof r);
  r.magic = USBDEATH_MAGIC;
  r.version = USBDEATH_VERSION;
  r.kind = kind;
  r.upMs = now;
  r.deadAtMs = u.storedDeathAtMs;
  r.sofAgoMs = usbLinkAgo(now, u.lastSofMs);
  r.tokAgoMs = usbLinkAgo(now, u.lastTokMs);
  r.rxAgoMs = usbLinkAgo(now, u.lastRxMs);
  r.heap = ESP.getFreeHeap();
  r.usbErr = usbHwErrors();
  r.plugFlaps = u.plugFlaps;
  r.renderAvgUs = gRenderMain.n ? gRenderMain.sumUs / gRenderMain.n : 0;
  r.renderMaxUs = gRenderMain.maxUs;
  r.loops = u.loopsSinceDeath;
  r.deaths = u.deaths;
  r.cpuMhz = (uint16_t)getCpuFrequencyMhz();
  r.screen = uiCurrentScreen();
  r.scrOff = screenOff;
  r.dim = dimStage;
  r.flushFull = gFlushPartialOff;
  r.ep1Wr = u.lastWr;
  r.ep1Rd = u.lastRd;
  r.plug = u.lastPlug;
  r.vbus = usbPresent();
  r.sofBack = u.sofBackSinceDeath;
  int i = kind == USBDEATH_DEATH ? 0 : 1;
  gUsbDeathNow[i] = r;
  gUsbDeathNowOk[i] = true;
  // Never the write that fills the partition the save lives in: below the
  // same threshold nvsReport() warns at, the record stays in RAM only.
  bool ok = false;
  if (!nvsLowOnSpace()) {
    Preferences p;
    if (p.begin(USBDEATH_NS, false)) {
      ok = p.putBytes(i ? "a" : "d", &r, sizeof r) == sizeof r;
      if (ok && !i) p.remove("a");   // the old alive record belongs to an older death
      p.end();
    }
  }
  if (!ok) gUsbDeathSkipped++;
  // Lands in the TX buffer; the link is probably dead, and setTxTimeoutMs(0)
  // means this never waits for it.
  Serial.printf("usb: %s record %s\n", i ? "alive" : "death", ok ? "stored" : "NOT stored");
}

// Every loop pass: a few register reads. The NVS write happens at most twice
// a boot, and never on battery or without a host that sent SOF.
void usbLinkPoll() {
  UsbLinkSample s;
  usbHwSample(s, usbPresent());
  uint8_t rec = usbLinkTick(gUsbLink, s, millis());
  if (rec == USBLINK_REC_DEATH) usbDeathStore(USBDEATH_DEATH);
  else if (rec == USBLINK_REC_ALIVE) usbDeathStore(USBDEATH_ALIVE);
}

// The usb line, for HEALTH, the heartbeat, SLEEP and WAKE (it rides powerReport).
// sof/tok/rx: ms since the frame number moved, since the host last polled our
// IN endpoint, and since the last console line. ep1: the IN FIFO's write/read
// addresses. err: latched bus errors. flaps: isPlugged() changes. deaths: SOF
// losses this boot.
void usbReport() {
  uint32_t now = millis();
  const UsbLink &u = gUsbLink;
  Serial.printf("usb vbus=%d plug=%d sof=%lums tok=%lums rx=%lums ep1=%u/%u err=%lu flaps=%lu dead=%d deaths=%lu\n",
                usbPresent() ? 1 : 0, usbHwPlugged() ? 1 : 0,
                (unsigned long)usbLinkAgo(now, u.lastSofMs), (unsigned long)usbLinkAgo(now, u.lastTokMs),
                (unsigned long)usbLinkAgo(now, u.lastRxMs), (unsigned)u.lastWr, (unsigned)u.lastRd,
                (unsigned long)usbHwErrors(), (unsigned long)u.plugFlaps, u.dead ? 1 : 0,
                (unsigned long)u.deaths);
}

// The death records, for boot and HEALTH: "prev" is what NVS held at boot
// (an earlier run's death), "now" what this boot recorded.
void usbDeathReport() {
  char line[320];
  const char *when[2] = { "prev", "now" };
  for (int w = 0; w < 2; w++) {
    const UsbDeathRec *rec = w ? gUsbDeathNow : gUsbDeathPrev;
    const bool *ok = w ? gUsbDeathNowOk : gUsbDeathPrevOk;
    if (!ok[0]) { Serial.printf("usbdeath %s none\n", when[w]); continue; }
    for (int i = 0; i < 2; i++) {
      if (!ok[i]) {
        // prev: loop() never got to the alive record, or power went first
        Serial.printf("usbdeath %s alive none\n", when[w]);
        continue;
      }
      usbDeathFormat(line, sizeof line, rec[i], rec[i].screen < SCR_COUNT ? SCREEN_NAME[rec[i].screen] : "?");
      Serial.printf("usbdeath %s %s\n", when[w], line);
    }
  }
  if (gUsbDeathSkipped) Serial.printf("usbdeath skipped=%lu\n", (unsigned long)gUsbDeathSkipped);
}

// What the board is spending power on, for HEALTH and the heartbeat: the CPU
// clock, the screen and its brightness, the radio, and whether I2S is running.
void powerReport() {
  Serial.printf("pwr cpu=%u scr=%s%s%s dim=%u bri=%u radio=%s i2s=%s panel=%s\n",
                (unsigned)getCpuFrequencyMhz(), screenOff ? "off" : "on",
                screenOff ? " reason=" : "", screenOff ? gScreenOffWhy : "", dimStage,
                gBrightness, linkNowUp() ? "on" : "off", audioI2sActive() ? "on" : "off",
                gPanelDeep ? "deep" : "soft");
  Serial.printf("devpower=%s\n", gDevPower ? "on" : "off");
  // The touch line: INT edges in all and while off, reads made while off, how
  // many found a finger, the slowest read, and TP_INT's level right now (1 is
  // idle; a line stuck at 0 never makes another falling edge).
  // slow= counts reads of TOUCH_SLOW_READ_MS or more; slowat= the uptime of
  // the last one (0 for none).
  Serial.printf("touch irq=%lu irqoff=%lu readsoff=%lu ptsoff=%lu readmax=%lums slow=%lu slowat=%lus int=%d\n",
                (unsigned long)gTouchIrqN, (unsigned long)gTouchIrqOffN,
                (unsigned long)gTouchReadsOff, (unsigned long)gTouchPtsOff,
                (unsigned long)gTouchReadMaxMs, (unsigned long)gTouchSlowReads,
                (unsigned long)gTouchSlowAtS, digitalRead(TP_INT));
  // The wake line: what last turned the screen on (boot, pwr, touch or cmd),
  // the count each way, and PMU interrupt reads that failed and were ignored
  // (see pwrDecodeIrq() in rtcbat.h).
  Serial.printf("wake last=%s pwr=%lu touch=%lu cmd=%lu pmuerr=%lu\n", gScreenOnWhy,
                (unsigned long)gWakesPwr, (unsigned long)gWakesTouch,
                (unsigned long)gWakesCmd, (unsigned long)pwrIrqReadErrors());
  usbReport();
}

// ---------- consola serie (provision de SD + depuracion) ----------

void handleSerial() {
  if (!Serial.available()) return;
  String line = Serial.readStringUntil('\n');
  line.trim();
  if (line.length() == 0) return;
  // Someone is at the console: a command counts as activity, so auto-off
  // never blanks the screen in the middle of a serial session.
  lastInteract = millis();
  usbLinkOnRx(gUsbLink, lastInteract);   // and the link is plainly alive
  if (sdSerialCommand(line)) return;

  if (line == "HATCH") {
    pet.eggTap(); pet.eggTap(); pet.eggTap();
    Serial.println("DONE");
  } else if (line.startsWith("SPEC ")) {
    int n = line.substring(5).toInt();
    if (n >= 1 && n <= DEX_COUNT) {
      pet.prevSpeciesId = pet.speciesId;
      pet.speciesId = n;
      Serial.printf("species #%d %s\n", n, DEX_TBL[n].name);
    }
    Serial.println("DONE");
  } else if (line.startsWith("LVL ")) {
    // level() is 1 + age/rate, so the age for level N is (N-1) rates -- this
    // used to set N and hand back N+1, which is a poor thing for a command
    // named LVL to do when it is what every balance check is anchored on.
    long want = line.substring(4).toInt();
    if (want < 1) want = 1;
    if (want > MAX_LEVEL) want = MAX_LEVEL;
    pet.ageMinutes = (uint32_t)(want - 1) * MINUTES_PER_LEVEL;
    pet.saveNow();
    Serial.printf("lvl=%u\n", pet.level());
  } else if (line.startsWith("MISS ")) {
    // MISS <n>: sets the care mistakes -- "descuidos", the desc= on STATS.
    // Each one pushes every evolution threshold up a level, so a creature that
    // was neglected early evolves late; MISS 0 forgives that. Its sibling
    // commands are IV, TR and LVL.
    long m = line.substring(5).toInt();
    if (m < 0) m = 0;
    if (m > 255) m = 255;
    pet.careMistakes = (uint8_t)m;
    pet.saveNow();
    Serial.printf("desc=%u\n", pet.careMistakes);
  } else if (line.startsWith("TR ")) {
    // TR <atk> <def> <spe>: sets the TRAINING (this game's EVs), for testing a
    // fully-raised creature without playing the minigames for an hour. Each is
    // clamped to trMaxFor(iv), the same IV-bound ceiling the games enforce, so
    // this cannot produce a creature the player could not have raised.
    int v[3] = { 0, 0, 0 };
    int n = sscanf(line.c_str() + 3, "%d %d %d", &v[0], &v[1], &v[2]);
    if (n >= 1) {
      int a = v[0], d = (n >= 2) ? v[1] : v[0], e = (n >= 3) ? v[2] : v[0];
      pet.trAtk = (uint8_t)(a < 0 ? 0 : (a > pet.trMaxAtk() ? pet.trMaxAtk() : a));
      pet.trDef = (uint8_t)(d < 0 ? 0 : (d > pet.trMaxDef() ? pet.trMaxDef() : d));
      pet.trSpe = (uint8_t)(e < 0 ? 0 : (e > pet.trMaxSpe() ? pet.trMaxSpe() : e));
      pet.saveNow();
    }
    Serial.printf("tr=%u/%u/%u topes=%u/%u/%u\n", pet.trAtk, pet.trDef, pet.trSpe,
                  pet.trMaxAtk(), pet.trMaxDef(), pet.trMaxSpe());
  } else if (line.startsWith("STEPS ")) {
    // STEPS <n>: credits n pedometer steps without the QMI8658 -- the only way
    // to test the Mart's wallet/purchase flow in the emulator, which has no
    // IMU, and a quick way to fast-forward it on a board too.
    long n = line.substring(6).toInt();
    if (n < 0) n = 0;
    pet.addSteps((uint32_t)n);
    pet.saveNow();
    Serial.printf("wallet=%lu steps=%lu\n", (unsigned long)pet.wallet,
                  (unsigned long)pet.stepsTotal);
  } else if (line == "ACCEL") {
    // Live magnitude from the software step detector's own last read --
    // diagnostic only, so a real board can show whether the accelerometer
    // is producing sane, moving values at all, independent of whether
    // anything crossed the step threshold.
    Serial.printf("accel magnitude=%.3fg\n", pedoLastMagnitude());
    Serial.println("DONE");
  } else if (line.startsWith("IV ")) {
    // IV <fue> <def> <vel> <vit>: fija los valores individuales (pruebas).
    // Con "IV 31 31 31 31" se ve el techo; con "IV 8 8 8 8" el suelo.
    int v[4] = { 16, 16, 16, 16 };
    int n = sscanf(line.c_str() + 3, "%d %d %d %d", &v[0], &v[1], &v[2], &v[3]);
    if (n >= 1) {
      for (int i = 0; i < 4; i++) v[i] = v[i] < 0 ? 0 : (v[i] > 31 ? 31 : v[i]);
      pet.ivAtk = v[0];
      pet.ivDef = (n >= 2) ? v[1] : v[0];
      pet.ivSpe = (n >= 3) ? v[2] : v[0];
      pet.ivHp = (n >= 4) ? v[3] : v[0];
      if (pet.trAtk > pet.trMaxAtk()) pet.trAtk = pet.trMaxAtk();
      if (pet.trDef > pet.trMaxDef()) pet.trDef = pet.trMaxDef();
      if (pet.trSpe > pet.trMaxSpe()) pet.trSpe = pet.trMaxSpe();
    }
    pet.saveNow();   // IV used to change RAM only and never write
    Serial.printf("iv=%u/%u/%u/%u topes=%u/%u/%u\n", pet.ivAtk, pet.ivDef,
                  pet.ivSpe, pet.ivHp, pet.trMaxAtk(), pet.trMaxDef(), pet.trMaxSpe());
    Serial.println("DONE");
  } else if (line.startsWith("TIME ")) {
    uint32_t e = (uint32_t)line.substring(5).toInt();
    rtcSetEpoch(e);
    pet.setClock(e);
    Serial.printf("rtc=%u\n", rtcEpoch());
    Serial.println("DONE");
  } else if (line.startsWith("RTCSET ")) {  // solo RTC (simular apagados en pruebas)
    rtcSetEpoch((uint32_t)line.substring(7).toInt());
    Serial.printf("rtc=%u\n", rtcEpoch());
    Serial.println("DONE");
  } else if (line == "PETFIT") {
    // the main-screen creature's scale and extent, for the hardware verifier
    if (pmd.loaded) {
      const PetFit &f = petFitFor(pmd);
      Serial.printf("petfit dex=%d s=%u up=%d down=%d left=%d right=%d ok=0x%03X box=%d,%d %dx%d\n",
                    pmd.dex, f.s, f.up, f.down, f.left, f.right, f.ok,
                    gPetBox.x, gPetBox.y, gPetBox.w, gPetBox.h);
    } else {
      Serial.println("petfit none");
    }
    Serial.println("DONE");
  } else if (line == "TIME") {
    Serial.printf("rtc=%u\n", rtcEpoch());
    Serial.println("DONE");
  } else if (line == "GAL") {
    galleryOpen = !galleryOpen;
    galleryDetail = 0;
    galleryDirty = true;
    if (!galleryOpen) galleryPmd.unload();
    Serial.println("DONE");
  } else if (line == "EGGS") {
    // simula 20 tiradas de huevo (no cambia el estado del juego)
    for (int i = 0; i < 20; i++) {
      int16_t d = pet.pickEggSpecies();
      Serial.printf("%d:%s(r%u) ", d, DEX_TBL[d].name, DEX_TBL[d].rarity);
    }
    Serial.println();
    Serial.println("DONE");
  } else if (line == "BAG") {
    for (uint8_t i = 0; i < bag.distinctCount(); i++) {
      ItemKey k = bag.keyAt(i);
      Serial.printf("%u:%s x%u\n", k, itemEntry(k).name, bag.count(k));
    }
    Serial.println("DONE");
  } else if (line.startsWith("GIVE ")) {
    // GIVE <key> [n]: stock the bag, so catching can be exercised without
    // grinding wild wins first.
    int key = 0, n = 1;
    if (sscanf(line.c_str() + 5, "%d %d", &key, &n) >= 1 &&
        itemValid((ItemKey)key)) {
      uint8_t got = bag.add((ItemKey)key, (uint8_t)(n > 0 ? n : 1));
      Serial.printf("%s x%u (+%u)\n", ITEM_TBL[key].name,
                    bag.count((ItemKey)key), got);
    } else {
      Serial.println("bad item");
    }
    Serial.println("DONE");
  } else if (line == "WILD" || line == "WILD HARD") {
    bool hard = (line == "WILD HARD");
    if (startWildBattle(currentExploreRegion(), hard))
      Serial.printf("wild %s Lv.%u%s iv=%u/%u/%u/%u\n", DEX_TBL[wildDex].name,
                    wildLvl, wildShiny ? " *SHINY*" : "",
                    wildIv[0], wildIv[1], wildIv[2], wildIv[3]);
    else
      Serial.println("no encounter (egg, ceremony, or no sprite pack)");
    Serial.println("DONE");
  } else if (line.startsWith("FOCUS ")) {
    // FOCUS <slot>: swap the creature on the main screen with a party slot,
    // which is the console half of the RAISE THIS ONE button.
    int s = -1;
    if (sscanf(line.c_str() + 6, "%d", &s) == 1 && s >= 0 && s < PARTY_SLOTS &&
        !party.slots[s].empty()) {
      focusSwap((uint8_t)s);
      Serial.printf("raising %s Lv.%u\n", DEX_TBL[pet.speciesId].name, pet.level());
    } else {
      Serial.println("empty or out of range");
    }
    Serial.println("DONE");
  } else if (line.startsWith("EGG ")) {
    // EGG <dex> [shiny]: hatch a chosen species right now. The legendary and
    // shiny IV guarantees only apply at hatch time, so this is the only way to
    // exercise them on hardware (SHINY below just toggles the flag afterwards).
    int dex = 0, sh = 0;
    int n = sscanf(line.c_str() + 4, "%d %d", &dex, &sh);
    if (n >= 1 && dex >= 1 && dex <= DEX_COUNT) {
      pet.dbgHatchAs(dex, sh != 0);
      Serial.printf("%s%s iv=%u/%u/%u/%u\n", DEX_TBL[dex].name,
                    pet.shiny ? " *SHINY*" : "", pet.ivAtk, pet.ivDef,
                    pet.ivSpe, pet.ivHp);
    }
    Serial.println("DONE");
  } else if (line.startsWith("BATTLE")) {
    // BATTLE <dex> [level] -- the only way in until the trainer roster exists
    int dex = 0, lvl = 0;
    int n = sscanf(line.c_str() + 6, "%d %d", &dex, &lvl);
    if (n >= 1 && dex >= 1 && dex <= DEX_COUNT) {
      startBattle(dex, lvl > 0 ? (uint8_t)lvl : pet.level());
      Serial.printf("battle vs %s Lv.%u\n", DEX_TBL[dex].name, btlFoe.level);
    } else {
      Serial.println("usage: BATTLE <dex> [level]");
    }
    Serial.println("DONE");
  } else if (line == "SHINY") {  // alterna shiny del actual (pruebas)
    pet.shiny = !pet.shiny;
    Serial.printf("shiny=%d\n", pet.shiny);
    Serial.println("DONE");
  } else if (line.startsWith("NICK ")) {
    pet.rename(line.substring(5).c_str());
    Serial.printf("nick=%s\n", pet.nick);
    Serial.println("DONE");
  } else if (line == "CAREDAY") {  // simula un dia nuevo cuidado (pruebas)
    pet.setClock(pet.lastSeenEpoch + 86400);
    pet.caress();
    Serial.printf("streak=%u bond=%u medals=0x%X\n", pet.streak, pet.bond, pet.medals);
    Serial.println("DONE");
  } else if (line == "BYE") {
    pet.startFarewell();
    Serial.println("DONE");
  } else if (line == "RUN") {
    pet.startRunaway();
    Serial.println("DONE");
  } else if (line.startsWith("VOL ")) {   // the settings volume, 0..10
    long v = line.substring(4).toInt();
    audioSetVolume((uint8_t)(v < 0 ? 0 : v > 10 ? 10 : v));
    Serial.printf("vol=%u\n", (unsigned)audioVolume());
    Serial.println("DONE");
  } else if (line.startsWith("MONEY ")) {   // MONEY <n>: add n to the wallet
    long n = line.substring(6).toInt();
    if (n > 0) pet.addWallet((uint32_t)n);
    Serial.printf("wallet=%lu\n", (unsigned long)pet.wallet);
    Serial.println(n > 0 ? "DONE" : "MONEY FAIL");
  } else if (line == "SND ON" || line == "SND OFF") {   // the settings sound switch
    audioSetEnabled(line == "SND ON");
    Serial.printf("snd=%s\n", audioEnabled() ? "on" : "off");
    Serial.println("DONE");
  } else if (line.startsWith("LANG ")) {   // LANG ES / EN / FR / DE / IT / PT
    String c = line.substring(5);
    int found = -1;
    for (int i = 0; i < LANG_COUNT; i++) if (c == langCode(i)) found = i;
    if (found >= 0) setLang((Lang)found);
    Serial.printf("lang=%s\n", langCode(gLang));
    Serial.println(found >= 0 ? "DONE" : "LANG FAIL");
  } else if (line == "BEEP") {
    uiSfx(SFX_HATCH);  // prueba de audio
    Serial.println("DONE");
  } else if (line == "ABANDON") {
    pet.dbgRunawayReady();  // fuerza el estado "lista para escaparse" (test del boton)
    Serial.println("DONE");
  } else if (line == "EXPORT") {
    // Prints the whole save as a block of IMPORT commands. Pasting that block
    // back is the restore -- there is no separate format to get wrong, and no
    // single 2000-character line for a terminal to mangle.
    static uint8_t buf[SAVE_TRANSFER_MAX];
    size_t n = saveExport(buf, sizeof(buf));
    if (!n) { Serial.println("EXPORT FAIL"); return; }
    // Bounded chunked writes (serialWriteBounded): a host that closes the port
    // or stops reading mid-block must cost 150 ms, not the loop. On the first
    // stall it stops WITHOUT the committing "IMPORT" line, so a short capture
    // is visibly incomplete (backup.sh also checks the declared byte count).
    bool ok;
    char ln[128];
    int m = snprintf(ln, sizeof ln, "# TamaPoke save, %u bytes. Paste this whole block back.\n", (unsigned)n);
    ok = serialWriteBounded(ln, m);
    for (size_t i = 0; ok && i < n; i += 48) {
      m = snprintf(ln, sizeof ln, "IMPORT ");
      for (size_t j = i; j < i + 48 && j < n; j++) m += snprintf(ln + m, sizeof ln - m, "%02X", buf[j]);
      ln[m++] = '\n';
      ok = serialWriteBounded(ln, m);
    }
    if (ok) ok = serialWriteBounded("IMPORT\n", 7);   // the empty one commits
    if (!ok) Serial.println("EXPORT ABORTED: the host stopped reading");
  } else if (line.startsWith("IMPORT")) {
    // IMPORT <hex>   append a chunk
    // IMPORT         commit what has been appended
    static uint8_t in[SAVE_TRANSFER_MAX];
    static size_t inN = 0;
    String hex = line.substring(6);
    hex.trim();
    if (hex.length()) {
      if (hex.length() & 1) { Serial.println("IMPORT ODD"); inN = 0; return; }
      for (size_t i = 0; i + 1 < (size_t)hex.length(); i += 2) {
        if (inN >= sizeof(in)) { Serial.println("IMPORT FULL"); inN = 0; return; }
        auto nyb = [](char c) -> int {
          if (c >= '0' && c <= '9') return c - '0';
          if (c >= 'A' && c <= 'F') return c - 'A' + 10;
          if (c >= 'a' && c <= 'f') return c - 'a' + 10;
          return -1;
        };
        const char *hs = hex.c_str();
        int hi = nyb(hs[i]), lo = nyb(hs[i + 1]);
        if (hi < 0 || lo < 0) { Serial.println("IMPORT BAD"); inN = 0; return; }
        in[inN++] = (uint8_t)((hi << 4) | lo);
      }
      Serial.println("IMPORT MORE");
      return;                        // wait for the next chunk or commit
    }
    if (!inN) { Serial.println("IMPORT EMPTY"); return; }
    bool ok = saveImport(in, inN);
    Serial.println(ok ? "IMPORT OK" : "IMPORT REJECTED");
    inN = 0;
    // v13j: the restart runs the shutdown handler, whose job is to flush a
    // pending save -- which would write the LIVE creature straight back over
    // the one just imported. Same hole and same guard as WIPE below. Found on
    // a board: a restore could never replace the creature that was running.
    if (ok) { saveInhibited = true; Serial.println("DONE"); delay(100); ESP.restart(); }
  } else if (line == "WIPE") {
    // borra NVS y reinicia -> partida nueva (eleccion de inicial). If the save
    // could not be emptied, say so and stay up: restarting would bring the old
    // creature straight back while the console had claimed it was gone.
    if (!pet.factoryReset()) {
      Serial.println("WIPE FAILED: the save could not be erased. Nothing changed. Try WIPE again.");
      return;
    }
    // Set BEFORE the restart, because the restart runs the shutdown handler, and
    // that handler's whole job is to flush a pending save. Without this it would
    // write the creature that was just deleted straight back into the empty NVS.
    saveInhibited = true;
    Serial.println("DONE");
    delay(100);
    ESP.restart();
  } else if (line.startsWith("BOXADD")) {
    // BOXADD <dex> <level>   (v13j, dev) a NEW creature of that species and
    // level, with a hatch's random IVs, its learnset's moves for that level and
    // full care. It goes into the first empty BOX slot, else the party if there
    // is room. The live creature and the rest of the save are left alone; only
    // the box/party blob and the Pokedex CAUGHT bit (as any catch) change.
    String a = line.substring(6);
    a.trim();
    int sp = a.indexOf(' ');
    int d = sp > 0 ? a.substring(0, sp).toInt() : 0;
    int lv = sp > 0 ? a.substring(sp + 1).toInt() : 0;
    if (d < 1 || d > DEX_COUNT || lv < 1 || lv > MAX_LEVEL) {
      Serial.printf("BOXADD BAD: usage BOXADD <dex 1-%d> <level 1-%d>\n", DEX_COUNT, MAX_LEVEL);
      return;
    }
    // Built through Pet like a wild creature (startWildBattle), so the IVs,
    // the stat formula and the learnset-driven moves are the game's own. A
    // Pet that was never begin()-ed cannot save, so this touches no NVS.
    Pet mon;
    mon.dbgHatchAs(d, false);
    mon.ageMinutes = (uint32_t)(lv - 1) * MINUTES_PER_LEVEL;
    mon.relearnFromLevel();
    PartyMon m;
    m.dex = d;
    m.level = lv;
    m.ivAtk = mon.ivAtk; m.ivDef = mon.ivDef; m.ivSpe = mon.ivSpe; m.ivHp = mon.ivHp;
    for (int i = 0; i < MOVE_SLOTS; i++) m.moves[i] = mon.moves[i];
    m.stateVersion = 1;               // real care state, as a caught creature has
    m.ageMinutes = mon.ageMinutes;
    m.lastLearnLevel = lv;            // do not replay move gates it already passed
    m.fullness = m.joy = m.energy = m.hygiene = 100;
    int bi = party.boxFirstFree();
    int pi = bi < 0 ? party.firstFree() : -1;
    if (bi < 0 && pi < 0) { Serial.println("box full"); return; }
    bool ok = bi >= 0 ? party.boxAdd(m) : party.add(m);
    if (!ok) { Serial.println("box full"); return; }
    pet.markCaught(d);                // in your box = caught (v13i)
    pet.saveNow();                    // v13q: written now, not at the next dim (EXPORT reads NVS)
    if (bi >= 0) Serial.printf("added %s Lv.%d box=%d\n", DEX_TBL[d].name, lv, bi + 1);
    else         Serial.printf("added %s Lv.%d party=%d\n", DEX_TBL[d].name, lv, pi + 1);
    Serial.println("DONE");
  } else if (line.startsWith("PARTY")) {
    // PARTY          list the party
    // PARTY <dex>    bank a level-50 specimen (fills slots up for testing)
    // PARTY CLEAR    empty it
    String arg = line.substring(5);
    arg.trim();
    if (arg == "CLEAR") {
      for (int i = 0; i < PARTY_SLOTS; i++) party.releaseAt(i);
    } else if (arg.length()) {
      int d = arg.toInt();
      if (d >= 1 && d <= DEX_COUNT) {
        PartyMon m;
        m.dex = d;
        m.level = 50;
        m.ivAtk = m.ivDef = m.ivSpe = m.ivHp = 20;
        m.trAtk = m.trDef = m.trSpe = 50;
        // v13q: its level's moves, like BOXADD. This command banked creatures
        // that knew NOTHING (moves 00000000), and a RAISE carried that onto the
        // live pet: Bom's Mew (2026-12-14 21:05, PARTY 151).
        defaultMovesFor(m.dex, (uint8_t)m.level, m.moves);
        bool added = party.add(m);
        if (added) { pet.markCaught(m.dex); pet.saveNow(); }   // in your party = caught (v13i); written now (v13q)
        Serial.println(added ? "added" : "party full");
      }
    }
    Serial.printf("party %u/%u:", party.count(), PARTY_SLOTS);
    for (int i = 0; i < PARTY_SLOTS; i++) {
      const PartyMon &m = party.slots[i];
      if (m.empty()) Serial.print(" -");
      else Serial.printf(" %s%s(nv%u)", DEX_TBL[m.dex].name, m.shiny ? "*" : "", m.level);
    }
    Serial.println();
    Serial.println("DONE");
  } else if (line == "REG") {
    // the RAISED list, as it always was; then all three levels' counts (v13i)
    Serial.printf("pokedex %u/%u:", pet.registeredCount(), DEX_COUNT);
    for (int i = 1; i <= DEX_COUNT; i++)
      if (pet.isRegistered(i)) Serial.printf(" %d", i);
    Serial.println();
    Serial.printf("dex seen=%u caught=%u raised=%u of %u\n", (unsigned)pet.seenCount(),
                  (unsigned)pet.caughtCount(), (unsigned)pet.registeredCount(), (unsigned)DEX_COUNT);
    Serial.println("DONE");
  } else if (line.startsWith("AVATAR ")) {
    // pick a character by index, as a tap in the picker would: sprite and name
    long i = line.substring(7).toInt();
    if (i >= 0 && i < AVATAR_COUNT) {
      pet.pickCharacter((uint8_t)i);
      Serial.printf("avatar %ld %s\n", i, AVATARS[i].name);
    } else {
      Serial.printf("avatar: 0..%d\n", AVATAR_COUNT - 1);
    }
    Serial.println("DONE");
  } else if (line == "SLEEP") {
    // The screen-off path the PWR key and auto-off use, for a board with no
    // hands on it. WAKE is the path a touch or the key takes back.
    screenPowerWhy(true, "cmd");
    powerReport();
    Serial.println("DONE");
  } else if (line == "WAKE") {
    screenPowerWhy(false, "cmd");
    powerReport();
    Serial.println("DONE");
  } else if (line == "LIFE") {   // v13l: the day's caps and what has surfaced (read only)
    lifePrint();
    Serial.println("DONE");
  } else if (line == "DEVPOWER ON" || line == "DEVPOWER OFF") {
    gDevPower = line == "DEVPOWER ON";   // RAM only: see gDevPower
    lastInteract = millis();
    Serial.printf("devpower=%s\n", gDevPower ? "on" : "off");
    Serial.println("DONE");
  } else if (line.startsWith("PANELOFF ")) {
    String m = line.substring(9);
    if (m == "DEEP") gPanelDeep = true;
    else if (m == "SOFT") gPanelDeep = false;
    Serial.printf("panel off mode: %s\n", gPanelDeep ? "deep (DISPOFF+SLPIN)" : "soft (DISPOFF)");
    Serial.println("DONE");
  } else if (line.startsWith("FLUSH ")) {
    // v12e: FLUSH FULL sends the whole glass every frame (the old behaviour,
    // minus the corners) -- an A/B switch for the hardware check, and a way
    // out if a board ever shows a stale tile. FLUSH PART is the default.
    String m = line.substring(6);
    if (m == "FULL") gFlushPartialOff = true;
    else if (m == "PART") gFlushPartialOff = false;
    gFlushFull = true;
    Serial.printf("flush: %s\n", gFlushPartialOff ? "full every frame" : "changed tiles only");
    Serial.println("DONE");
  } else if (line == "USBDEATH" || line == "USBDEATH CLEAR") {
    // v12g: the USB death records (usblink.h). CLEAR removes the two keys
    // from the "usbdeath" namespace only -- the save is in "tamapoke" and is
    // never opened here.
    if (line == "USBDEATH CLEAR") {
      Preferences p;
      bool ok = p.begin(USBDEATH_NS, false);
      if (ok) {
        p.remove("d");
        p.remove("a");
        ok = !p.isKey("d") && !p.isKey("a");
        p.end();
      }
      gUsbDeathPrevOk[0] = gUsbDeathPrevOk[1] = false;
      Serial.printf("usbdeath: cleared %s\n", ok ? "ok" : "FAIL");
    }
    usbDeathReport();
    Serial.println("DONE");
  } else if (line == "TOUCHLOG") {
    // the screen, the modal flags and the last 12 touches (v11d)
    touchLogPrint();
    Serial.println("DONE");
  } else if (line == "HEALTH") {
    Serial.printf("up=%lus heap=%u min=%u sd=%d mon=%d\n",
                  (unsigned long)(millis() / 1000), ESP.getFreeHeap(),
                  ESP.getMinFreeHeap(), sdReady, pmd.loaded || mon.loaded);
    // PSRAM is where the sprites and the framebuffer live, so a memory problem
    // shows up here long before it shows up in the heap figure above.
    Serial.printf("psram=%u screen=%s btlspr=%d/%d\n", (unsigned)ESP.getFreePsram(),
                  SCREEN_NAME[uiCurrentScreen() % SCR_COUNT],
                  btlPmd[0].loaded ? 1 : 0, btlPmd[1].loaded ? 1 : 0);
    // The same two lines the periodic heartbeat prints. Typed on a board is when
    // you actually want them, and a console HEALTH that reported LESS than the
    // automatic one is § "A rule enforced in one path but not in its twin".
    Serial.printf("save=%s pending=%d\n", pet.saveHealthy() ? "ok" : "BROKEN",
                  pet.savePending() ? 1 : 0);
    nvsReport("health");
    audioReport();
    chargeReport();
    powerReport();
    usbDeathReport();
    renderReport();
    Serial.println("DONE");
  } else if (line == "STATS") {
    // A stable per-board label, for the web installer's backup history so two
    // devices' saves can be told apart. The efuse MAC is fixed in silicon and
    // needs no storage. It is NOT a secret and NOTHING is authorised by it --
    // which is why the installer keeps its history in the browser rather than
    // on a server keyed by this.
    Serial.printf("board=%012llX\n", ESP.getEfuseMac());
    Serial.printf("devpower=%s\n", gDevPower ? "on" : "off");
    Serial.printf("spec=%d nv=%u com=%u fel=%u ene=%u lim=%u desc=%u sd=%d mon=%d bat=%d usb=%d rtc=%u\n",
                  pet.speciesId, pet.level(), pet.fullness, pet.joy, pet.energy,
                  pet.hygiene, pet.careMistakes, sdReady, mon.loaded,
                  batPercent(), usbPresent(), rtcEpoch());
    Serial.printf("wallet=%lu steps=%lu\n", (unsigned long)pet.wallet, (unsigned long)pet.stepsTotal);
    Serial.printf("trainer=%s avatar=%u(%s)\n", pet.trainerName, (unsigned)pet.avatar,
                  AVATARS[pet.avatar % AVATAR_COUNT].name);
    Serial.printf("peso=%u fue=%u def=%u vel=%u vit=%u baya=%d\n",
                  pet.weight, pet.atkStat(), pet.defStat(), pet.speStat(),
                  pet.vitStat(), pet.berryKnown);
    Serial.printf("iv=%u/%u/%u/%u tr=%u/%u/%u topes=%u/%u/%u\n",
                  pet.ivAtk, pet.ivDef, pet.ivSpe, pet.ivHp,
                  pet.trAtk, pet.trDef, pet.trSpe,
                  pet.trMaxAtk(), pet.trMaxDef(), pet.trMaxSpe());
    Serial.printf("shiny=%d streak=%u/%u bond=%u medals=0x%X(%u) nick=%s\n",
                  pet.shiny, pet.streak, pet.bestStreak, pet.bond, pet.medals,
                  pet.totalMedals, pet.nick);
    Serial.println("DONE");
  }
}

// ---------- entrada tactil ----------

// The petting zone is the creature AS DRAWN (v12: it grew to about 45% of the
// panel and the old fixed 246x215 box no longer matched it), padded 12 px for
// a fingertip and kept inside the lane, under the menu band and over the care
// buttons. Before the first frame it is the old box.
bool inPetZone(int16_t x, int16_t y) {
  if (gPetBox.w <= 0) return x > 110 && x < 356 && y > 95 && y < 310;
  int x0 = gPetBox.x - 12, x1 = gPetBox.x + gPetBox.w + 12;
  int y0 = gPetBox.y - 12, y1 = gPetBox.y + gPetBox.h + 12;
  if (x0 < PET_LANE_L) x0 = PET_LANE_L;
  if (x1 > PET_LANE_R) x1 = PET_LANE_R;
  if (y0 < 95) y0 = 95;
  if (y1 > 310) y1 = 310;
  return x >= x0 && x < x1 && y >= y0 && y < y1;
}

// ---- One sound per gesture --------------------------------------------------
//
// "In fighting some button has sounds some don't." Each handler used to call
// sfxPlay() on its own, 118 times over, so a tap could be silent (the branch
// forgot), or play twice (a tap sound and then the action's own cue). Now every
// gesture runs inside a scope, and the handlers only VOTE:
//
//   uiOk()      the tap did something       -> SFX_TAP   (SFX_SWIPE in a swipe)
//   uiDeny()    it was refused (greyed out) -> SFX_DENY  (silent in a swipe)
//   uiSfx(id)   a richer cue (eat, evolve, a hit) -> that cue, INSTEAD of the tap
//
// and exactly one sound plays when the gesture ends. A gesture that changed the
// screen or the page without anyone voting still gets its tap, so a forgotten
// uiOk() on a navigation cannot be silent. Outside a gesture (timers, the
// battle narration, the console) the three play at once, as sfxPlay did.
//
// The swipe rule, everywhere: a swipe that changes the screen or page plays
// the soft SFX_SWIPE tick. A swipe that was READ but changes nothing -- the
// end of the axis, a fight, a modal -- plays the soft SFX_NOPE, so a child
// learns the gesture was understood and simply goes nowhere here (v11; it used
// to be silent, which read as "the swipe did not register"). A rim step that
// hits the end of its pages stays silent: a drag is many steps, not a gesture.
// A tap that hits nothing is silent too -- a missed tap does nothing at all.
//
// sound_test taps every hit area on every screen and fails if one is silent
// or plays twice.
enum : uint8_t { GEST_NONE = 0, GEST_TAP, GEST_SWIPE, GEST_RIM };
static uint8_t gGest = GEST_NONE;
static int gGestSfx = -1;
static uint32_t gGestSig0 = 0;
static uint8_t *uiRimTarget(uint8_t *pages);
static bool sfxIsUi(int id) { return id == SFX_TAP || id == SFX_DENY || id == SFX_SWIPE; }

void uiSfx(uint8_t id) {
  if (gGest == GEST_NONE) { sfxPlay(id); return; }
  if (gGestSfx >= 0 && !sfxIsUi(gGestSfx)) return;          // a richer cue already won
  if (!sfxIsUi(id)) { gGestSfx = id; return; }               // a richer cue replaces the tap
  if (id == SFX_DENY) {
    if (gGest == GEST_TAP) gGestSfx = SFX_DENY;
    else if (gGest == GEST_SWIPE) gGestSfx = SFX_NOPE;
    return;
  }
  if (gGestSfx < 0) gGestSfx = (gGest == GEST_TAP) ? SFX_TAP : SFX_SWIPE;
}
void uiOk() { uiSfx(SFX_TAP); }
void uiDeny() { uiSfx(SFX_DENY); }

// Where the player is: the screen, and the page of it.
static uint32_t uiGestSig() {
  uint8_t n = 1;
  uint8_t *p = uiRimTarget(&n);
  return ((uint32_t)uiCurrentScreen() << 8) | (p ? *p : 0);
}
// The last touches, for TOUCHLOG on the serial console (v11d). The keyboard
// freeze on the board could not be diagnosed: by the time a serial port was
// attached the state was gone. Each entry is one finished touch: where it went
// down and came up, how long, what the classifier called it, the screen
// before and after, which onTap() branch took it, and the sound it answered
// with (TAP = it did something, DENY/NOPE = refused, '-' = silence).
#define TOUCH_LOG_N 12
struct TouchLogEntry {
  uint32_t ms; int16_t x0, y0, x1, y1; uint16_t dt;
  char kind; uint8_t scr0, scr1; int8_t sfx; const char *by;
};
static TouchLogEntry gTouchLog[TOUCH_LOG_N];
// A running count, never a wrapped uint8_t: the old uint8_t wrapped at 256
// touches, after which (count - n + k) went negative and indexed the ring
// below its start. 32 bits will not wrap in the life of a board.
static uint32_t gTouchLogN = 0;
const char *gTapBy = "-";
static int8_t gLastGestSfx = -1;
void uiTouchLogPut(char kind, int x0, int y0, int x1, int y1, uint32_t dt, uint8_t scr0, uint8_t scr1,
                   int8_t sfx, const char *by) {
  TouchLogEntry &e = gTouchLog[gTouchLogN % TOUCH_LOG_N];
  gTouchLogN++;
  e.ms = millis(); e.x0 = x0; e.y0 = y0; e.x1 = x1; e.y1 = y1;
  e.dt = dt > 65535 ? 65535 : (uint16_t)dt;
  e.kind = kind; e.scr0 = scr0; e.scr1 = scr1; e.sfx = sfx; e.by = by;
}
void uiTouchLogClear() { gTouchLogN = 0; }
static void touchLogAdd(char kind, int x0, int y0, int x1, int y1, uint32_t dt, uint8_t scr0, const char *by) {
  uiTouchLogPut(kind, x0, y0, x1, y1, dt, scr0, uiCurrentScreen(), gLastGestSfx, by);
  gLastGestSfx = -1;
}
// The k-th most recent entry (0 = the last touch), for kbd_test.
bool uiTouchLogAt(int k, char *kind, const char **by, uint8_t *scr1) {
  if (k < 0 || k >= TOUCH_LOG_N || (uint32_t)k >= gTouchLogN) return false;
  const TouchLogEntry &e = gTouchLog[(gTouchLogN - 1 - (uint32_t)k) % TOUCH_LOG_N];
  *kind = e.kind; *by = e.by; *scr1 = e.scr1;
  return true;
}
static const char *touchLogScr(uint8_t s) { return s < SCR_COUNT ? SCREEN_NAME[s] : "?"; }
// One line of TOUCHLOG into a bounded buffer: line -1 is the header, 0..n-1 the
// entries oldest first. Returns the length, or -1 when there is no such line.
// An empty ring has only the header; a ring past TOUCH_LOG_N keeps the newest.
int touchLogLine(int line, char *buf, size_t cap) {
  if (!buf || cap < 2) return -1;
  uint32_t n = gTouchLogN < TOUCH_LOG_N ? gTouchLogN : TOUCH_LOG_N;
  if (line < -1 || (line >= 0 && (uint32_t)line >= n)) return -1;
  int len;
  if (line < 0) {
    len = snprintf(buf, cap, "touchlog screen=%s kb=%d player=%d card=%d swallow=%d dim=%d off=%d pressed=%d n=%lu\n",
                   touchLogScr(uiCurrentScreen()), (int)kbOpen, (int)playerOpen, (int)cardOpen,
                   (int)swallowGesture, (int)dimStage, (int)screenOff, (int)wasPressed, (unsigned long)gTouchLogN);
  } else {
    const TouchLogEntry &e = gTouchLog[(gTouchLogN - n + (uint32_t)line) % TOUCH_LOG_N];
    const char *sfx = e.sfx == SFX_TAP ? "TAP" : e.sfx == SFX_DENY ? "DENY" : e.sfx == SFX_NOPE ? "NOPE"
                    : e.sfx == SFX_SWIPE ? "SWIPE" : e.sfx < 0 ? "-" : "other";
    len = snprintf(buf, cap, "  t=%lu %c %d,%d->%d,%d %ums %s->%s by=%s sfx=%s\n", (unsigned long)e.ms,
                   (e.kind >= 32 && e.kind < 127) ? e.kind : '?', (int)e.x0, (int)e.y0, (int)e.x1, (int)e.y1,
                   (unsigned)e.dt, touchLogScr(e.scr0), touchLogScr(e.scr1), e.by ? e.by : "-", sfx);
  }
  if (len < 0) return -1;
  if ((size_t)len >= cap) len = (int)cap - 1;   // truncated, still terminated
  return len;
}
// Writes a line without ever waiting on a host that is not reading: it gives up
// after 150 ms and drops the rest, so a full USB-CDC buffer cannot freeze the
// board's loop() (the v11d board went silent on TOUCHLOG).
static bool serialWriteBounded(const char *p, int len) {
  uint32_t t0 = millis();
  while (len > 0) {
    int room = Serial.availableForWrite();
    if (room <= 0) {
      if (millis() - t0 > 150) return false;
      delay(1);
      continue;
    }
    int c = len < room ? len : room;
    if (c > 64) c = 64;
    Serial.write((const uint8_t *)p, c);
    p += c; len -= c;
  }
  return true;
}
void touchLogPrint() {
  char buf[200];
  for (int line = -1; line < TOUCH_LOG_N; line++) {
    int len = touchLogLine(line, buf, sizeof buf);
    if (len < 0) break;
    if (!serialWriteBounded(buf, len)) return;
  }
}

static void gestBegin(uint8_t kind) { gGest = kind; gGestSfx = -1; gGestSig0 = uiGestSig(); }
static void gestEnd() {
  if (gGestSfx < 0 && uiGestSig() != gGestSig0)
    gGestSfx = (gGest == GEST_TAP) ? SFX_TAP : SFX_SWIPE;
  if (gGestSfx < 0 && gGest == GEST_SWIPE) gGestSfx = SFX_NOPE;   // read, but went nowhere
  gLastGestSfx = (int8_t)gGestSfx;
  gGest = GEST_NONE;
  if (gGestSfx >= 0) sfxPlay((uint8_t)gGestSfx);
  gGestSfx = -1;
}
// The only ways a finger reaches the UI. handleTouch() calls these, and so
// does sound_test, so the test hears exactly what a finger would.
void uiGestureTap(int16_t x, int16_t y) { gestBegin(GEST_TAP); onTap(x, y); gestEnd(); }
void uiGestureSwipe(int dir) { gestBegin(GEST_SWIPE); onSwipe(dir); gestEnd(); }
void uiGestureSwipeV(int dir) { gestBegin(GEST_SWIPE); onSwipeV(dir); gestEnd(); }
void uiGestureRim(int dir) { gestBegin(GEST_RIM); onRim(dir); gestEnd(); }

// What a finished touch was, from where it started and ended and how long it
// took. By ANGLE, not by a box: the old rule wanted |dx| > 80 with |dy| < 70
// inside 800 ms, so a slow swipe, a diagonal one (dy 90) or a short clear one
// (70 px) did nothing at all -- all three are how children swipe. A swipe now
// needs 50 px along its axis and 1.4x more along it than across it, within
// 1200 ms; a tap is still a touch that barely moved.
#define GESTURE_SWIPE_MIN 50
#define GESTURE_SWIPE_MS 1200
#define GESTURE_TAP_MOVE 40
#define GESTURE_TAP_MS 1500
enum : uint8_t { GESTURE_NONE = 0, GESTURE_TAP, GESTURE_LEFT_RIGHT, GESTURE_UP_DOWN };
uint8_t uiClassifyGesture(int dx, int dy, uint32_t dt) {
  int ax = abs(dx), ay = abs(dy);
  if (dt <= GESTURE_SWIPE_MS) {
    if (ax > GESTURE_SWIPE_MIN && ax * 10 > ay * 14) return GESTURE_LEFT_RIGHT;
    if (ay > GESTURE_SWIPE_MIN && ay * 10 > ax * 14) return GESTURE_UP_DOWN;
  }
  if (dt < GESTURE_TAP_MS && ax < GESTURE_TAP_MOVE && ay < GESTURE_TAP_MOVE) return GESTURE_TAP;
  return GESTURE_NONE;
}

// el toque se resuelve al LEVANTAR el dedo para distinguir tap de deslizar
void handleTouch() {
  static uint32_t lastPoll = 0;
  if (millis() - lastPoll < 20) return;  // 50 Hz le sobra a un dedo
  lastPoll = millis();
  // solo tocamos el bus si el chip aviso por INT o si el dedo sigue abajo (hay
  // que detectar el levantamiento). Leer el CST9217 dormido se colgaba ~1s y
  // congelaba el loop entero; SensorLib no respeta el timeout de Wire.
  static uint32_t lastOffPoll = 0, offPollMs = TOUCH_OFF_POLL_MS;
  bool offPoll = screenOff && millis() - lastOffPoll >= offPollMs;
  bool intLow = screenOff && digitalRead(TP_INT) == LOW;
  if (!gTouchIrq && !wasPressed && !offPoll && !intLow) return;
  gTouchIrq = false;
  int16_t x, y;
  uint32_t r0 = millis();
  bool pressed = touch.getPoint(&x, &y, 1) > 0;
  uint32_t rdt = millis() - r0;
  if (rdt > gTouchReadMaxMs) gTouchReadMaxMs = rdt;
  if (rdt >= TOUCH_SLOW_READ_MS) { gTouchSlowReads++; gTouchSlowAtS = millis() / 1000; }
  if (screenOff) {
    lastOffPoll = millis();
    offPollMs = rdt >= TOUCH_STALL_MS ? TOUCH_OFF_POLL_SLOW_MS : TOUCH_OFF_POLL_MS;
    gTouchReadsOff++;
    if (pressed) gTouchPtsOff++;
  }

  // saco de entrenamiento: cada toque cuenta al instante (aporrear rapido)
  if (sackOpen) {
    if (pressed && !wasPressed) {
      lastInteract = millis();
      gLastTouchMs = lastInteract;
      if (screenOff) {
        screenPowerWhy(false, "touch");   // the touch that wakes the screen only wakes it
      } else {
        gestBegin(GEST_TAP);
        if (uiDoneChipAt(x, y)) leaveSack();   // DONE: leave, keeping what was earned
        else sackTap();
        gestEnd();
      }
    }
    wasPressed = pressed;
    return;
  }

  if (pressed && !wasPressed) {  // empieza el gesto
    tX0 = tXl = x;
    tY0 = tYl = y;
    tStart = millis();
    holdFired = false;
    // A drag that STARTS on the rim is a scroll, not a swipe. Deciding it at
    // touch-down rather than on release is what keeps it unambiguous: the
    // finger never has to be told afterwards what it meant.
    rimActive = uiOnRimBar(x, y) && uiRimPages() > 1;
    rimA0 = uiRimAngle(x, y);
    rimSteps = 0;
    rimMoved = false;
    swallowGesture = (dimStage > 0) || screenOff;  // si estaba a oscuras, solo despierta
    if (screenOff) screenPowerWhy(false, "touch");  // waking the screen wakes it
    else {
      uint32_t away = msSince(millis(), lastInteract);
      // v13h: the first touch after WAKE_HOUR on a creature waiting for you is
      // the good morning, not a tap on whatever is under the finger
      if (pet.sleeping && pet.lookedAt()) swallowGesture = true;
      if (dimStage > 0 || pet.goodMorning) uiWakeGreet(away);   // back from the dim
    }
    lastInteract = millis();
    gLastTouchMs = lastInteract;
  } else if (pressed) {  // sigue apoyado
    tXl = x;
    tYl = y;
    // A drag that leaves the rim's band is not a rim drag after all (a swipe
    // that happened to start on the bar): disarm it before it pages anything.
    if (rimActive && !rimMoved) {
      int rdx = x - CX, rdy = y - CY;
      if (rdx * rdx + rdy * rdy < RIM_HOLD_R * RIM_HOLD_R) rimActive = false;
    }
    if (rimActive && !swallowGesture) {
      float d = uiRimAngle(x, y) - rimA0;
      while (d > 180.0f) d -= 360.0f;
      while (d < -180.0f) d += 360.0f;
      if (d > 6.0f || d < -6.0f) rimMoved = true;
      int want = (int)(d / RIM_STEP);
      while (rimSteps < want) { uiGestureRim(1); rimSteps++; }
      while (rimSteps > want) { uiGestureRim(-1); rimSteps--; }
    }
    // There is no 3-second hold any more. It released the creature you were
    // raising from a gesture with no visible cue, and the hold zone is exactly
    // where a child rests a finger to pet it. Release is reached only from the
    // menu and the party/box sheets, behind two confirmations (v11).
  } else if (wasPressed) {  // levanta el dedo: resolver gesto
    lastInteract = millis();
    gLastTouchMs = lastInteract;
    int dx = tXl - tX0, dy = tYl - tY0;
    uint32_t dt = millis() - tStart;
    uint8_t scr0 = uiCurrentScreen();
    if (rimMoved) {   // it was a scroll
      rimActive = false; wasPressed = pressed;
      touchLogAdd('R', tX0, tY0, tXl, tYl, dt, scr0, "rim");
      return;
    }
    if (swallowGesture) touchLogAdd('W', tX0, tY0, tXl, tYl, dt, scr0, "wake");   // only woke the panel
    else if (!holdFired) {
      switch (uiClassifyGesture(dx, dy, dt)) {
        case GESTURE_LEFT_RIGHT: uiGestureSwipe(dx > 0 ? 1 : -1);
          touchLogAdd(dx > 0 ? '>' : '<', tX0, tY0, tXl, tYl, dt, scr0, "swipe"); break;
        case GESTURE_UP_DOWN:    uiGestureSwipeV(dy > 0 ? 1 : -1);
          touchLogAdd(dy > 0 ? 'v' : '^', tX0, tY0, tXl, tYl, dt, scr0, "swipe"); break;
        case GESTURE_TAP:        uiGestureTap(tX0, tY0);
          touchLogAdd('T', tX0, tY0, tXl, tYl, dt, scr0, gTapBy); break;
        default:                 // too small to be a swipe, too far to be a tap
          touchLogAdd('?', tX0, tY0, tXl, tYl, dt, scr0, "unclassified"); break;
      }
    }
    rimActive = false;
  }
  wasPressed = pressed;
}

// deslizar vertical: DOWN is back, UP is deeper.
//
// One meaning per direction, on every screen. It used to be a per-screen
// grab-bag -- vertical closed some screens, changed region on others, and on
// the main screen down opened the player card while up opened the creature's.
// The player card is a tile now, so down is free to mean the one thing a round
// UI most needs and never had: a back gesture that works everywhere.

void openClock();  // prototipo

void releaseCancel();
void uiNavBlocked();
void onSwipeV(int dir) {
  if (pet.awaitingStarter()) return;  // bloqueado durante la eleccion de inicial
  if (uiGrowBusy()) return;           // v13k: nothing answers while a page grows or shrinks
  // A swipe down on a release confirm is NO; anything else on it is ignored.
  if (releaseConfirm) { if (dir > 0) { releaseCancel(); uiOk(); } return; }
  if (menuOpen) { menuOpen = false; uiOk(); return; }   // any swipe closes the menu
  // v13k (R5): the result screen's strip says BACK, so a swipe down is its OK
  if (btlWinUntil) { if (dir > 0) btlResultDismiss(); return; }
  // Where back is refused, say so (NOPE and a hint) rather than go silent.
  if (battleOpen) { uiNavBlocked(); return; }   // no swiping out of a fight
  if (uiCurrentScreen() == SCR_LEARN) { uiNavBlocked(); return; }   // modal, like its taps
  const bool back = dir > 0;

  // Modals and sheets: down backs out, up has nowhere deeper to go.
  // Back from the team picker goes to where it was opened from -- the ladder or
  // the LAN screen -- exactly as its BACK button used to.
  if (pickOpen) {
    if (back) {
      pickOpen = false;
      if (pickTrainer == PICK_LAN) lanOpen = true; else gymOpen = true;
      uiOk();
    }
    return;
  }
  // v13k (NAVSYS 4c): BACK from the link page shrinks it into its LINK cell on
  // the gym tile's GYM / LINK screen (it used to drop you on home)
  if (lanOpen)      {
    if (back) {
      lanLeave(); lanOpen = false;
      uiGrowStart(1, choiceFill(1), true);
      gymOpen = true; gymPick = true;
      uiOk();
    }
    return;
  }
  if (trainOpen)    { if (back) { trainOpen = false; uiOk(); } return; }
  if (bagOpen)      { if (back) { bagOpen = false; uiOk(); } return; }
  if (movePickOpen) { if (back) { movePickOpen = false; uiOk(); } return; }
  // v13k: BACK out of the box also puts down a creature carried in (the SWAP
  // banner goes): BACK is "never mind", not "hold that thought"
  if (boxOpen)      { if (back) { boxOpen = false; boxSel = 0; boxSwapFrom = 0; uiOk(); } return; }
  // Either minigame exits on a swipe, keeping what was earned. A swipe cannot
  // be confused with a ball hit -- the gesture resolver separates them -- which
  // the header tap no longer could once the ball became hittable up there.
  if (gameOpen) { uiOk(); leaveGame(); return; }
  if (sackOpen) { uiOk(); leaveSack(); return; }
  if (spdOpen)  { uiOk(); leaveSpeed(); return; }
  if (kbOpen) { uiNavBlocked(); return; }
  if (pet.ceremony) return;
  if (clockOpen) {
    if (back) {
      if (clockEdit) clockEdit = false;   // the time editor backs out to SETTINGS
      else clockOpen = false;
      uiOk();
    }
    return;
  }

  if (exploreOpen) { if (back) { uiTileGo(TILE_PET); uiOk(); } return; }
  if (martOpen) {
    if (martConfirmItem) { if (back) { martConfirmItem = ITEM_NONE; uiOk(); } return; }
    if (back) { uiTileGo(TILE_PET); uiOk(); }
    return;
  }

  // The two multi-region tiles are two levels deep: chooser, then ladder/grid.
  // DOWN walks back out of them one step at a time; UP keeps the region
  // shortcut, which is now a convenience rather than the only way in.
  if (gymOpen) {
    if (gymPick) { if (back) { uiTileGo(TILE_PET); uiOk(); } return; }
    // v13k: the ladder shrinks back into its GYM cell
    if (back) { uiGrowStart(0, choiceFill(0), true); gymPick = true; rpickPage = 0; uiOk(); return; }
    // UP no longer switches the region (v11): it changed what you were looking
    // at with no visible cause. The chooser and its arrows already do it.
    return;
  }
  if (galleryOpen) {
    if (galleryDetail) {
      if (back) { galleryDetail = 0; galleryPmd.unload(); galleryDirty = true; uiOk(); }
      return;
    }
    if (galleryPick) { if (back) { uiTileGo(TILE_PET); uiOk(); } return; }
    if (back) {
      galleryPick = true; rpickPage = 0;
      galleryPmd.unload();
      galleryDirty = true;
      uiOk();
    }
    return;   // UP no longer switches the region (v11), as on the gym ladder
  }
  if (playerOpen && avatarPickOpen) { if (back) { avatarPickOpen = false; uiOk(); } return; }
  if (playerOpen) { if (back) { uiTileGo(TILE_PET); uiOk(); } return; }
  if (partyOpen) {
    if (partyDetail) { if (back) { partyDetail = 0; uiOk(); } return; }
    if (back) {
      if (partyPick) { partyPick = false; pet.clearEnded(); }
      uiTileGo(TILE_PET);
      uiOk();
    }
    return;
  }
  if (cardOpen) { if (back) { cardOpen = false; uiOk(); } return; }

  // The pet tile itself. UP is its detail sheet; DOWN is already home.
  if (!back && !pet.isEgg() && !releaseConfirm && !feedMenuUntil) {
    cardOpen = true;
    cardPage = 0;
    uiOk();
  }
}

// party screen: pick a slot (when a newcomer is waiting) or just leave
// A banked creature's sheet: its moves above all, since typing alone does not
// tell you whether that Lapras still has ICE BEAM -- and in hard mode that is
// what decides the fight.
// The detail sheet, shared by the party and the box so the two cannot drift.
// `fromBox` picks which action the LEFT button offers; the right one is always
// RELEASE, which is irreversible and therefore always asks first.
void renderMonSheet(const PartyMon &m, bool fromBox) {
  const DexEntry &d = DEX_TBL[m.dex];
  gfx->fillScreen(RGB565_BLACK);
  gfx->fillCircle(CX, CY, 231, UI_BG_DAY);
  char head[36];
  snprintf(head, sizeof(head), "%s%s Lv.%u", m.shiny ? "*" : "",
           m.nick[0] ? m.nick : d.name, (unsigned)m.level);
  gfx->setTextColor(readableOn(d.accent, UI_BG_DAY, 4.5f));
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(head) * 6, 34);
  gfx->print(head);
  char ty[24];
  if (d.type2 == T_NONE) snprintf(ty, sizeof(ty), "%s", typeName(d.type1));
  else snprintf(ty, sizeof(ty), "%s/%s", typeName(d.type1), typeName(d.type2));
  gfx->setTextColor(UI_INK_SOFT);
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(ty) * 6, 54);
  gfx->print(ty);

  for (int i = 0; i < MOVE_SLOTS; i++)
    drawMoveRow(76 + i * 52, m.moves[i], false, m.dex);

  // Which creature you are RAISING is now a choice you can make at any time.
  // It is a true exchange -- the one on the main screen takes the slot this one
  // vacates -- so unlike the old frozen BRING BACK it needs no free slot and no
  // "only while an egg waits" rule. Both keep their full care state, so nothing
  // is reset by swapping and swapping back.
  //
  // A box creature still goes to the party first: one rule per screen, and the
  // swap is then offered from the party sheet like any other member.
  bool leftOk = fromBox ? (party.firstFree() >= 0)
                        : (pet.ceremony == CER_NONE && !pet.awaitingStarter());
  const char *leftLbl = fromBox ? T(S_BOX_TAKE) : T(S_FOCUS);
  // v13: both buttons take the shared pill's shape (BACK's: ends of radius
  // h/2, a two-pixel ink rim) instead of 10 px-corner boxes, so the sheet's
  // three controls read as one family; fills, places and hit areas unchanged
  const int pr = PDET_BTN_H / 2;
  gfx->fillRoundRect(PDET_L_X, PDET_BTN_Y, PDET_L_W, PDET_BTN_H, pr,
                     leftOk ? UI_BAR_OK : UI_TRACK);
  gfx->drawRoundRect(PDET_L_X, PDET_BTN_Y, PDET_L_W, PDET_BTN_H, pr, UI_INK);
  gfx->drawRoundRect(PDET_L_X + 1, PDET_BTN_Y + 1, PDET_L_W - 2, PDET_BTN_H - 2, pr - 1, UI_INK);
  gfx->setTextColor(leftOk ? UI_INK : UI_DISABLED_TEXT);   // ink on green: 5.9:1 (cream was 2.1)
  gfx->setTextSize(2);
  gfx->setCursor(PDET_L_X + PDET_L_W / 2 - (int)strlen(leftLbl) * 6,
                 PDET_BTN_Y + PDET_BTN_H / 2 - 8);
  gfx->print(leftLbl);

  gfx->fillRoundRect(PDET_R_X, PDET_BTN_Y, PDET_R_W, PDET_BTN_H, pr, UI_TEXT_BAD);
  gfx->drawRoundRect(PDET_R_X, PDET_BTN_Y, PDET_R_W, PDET_BTN_H, pr, UI_INK);
  gfx->drawRoundRect(PDET_R_X + 1, PDET_BTN_Y + 1, PDET_R_W - 2, PDET_BTN_H - 2, pr - 1, UI_INK);
  gfx->setTextColor(UI_WHITE);
  gfx->setTextSize(2);
  gfx->setCursor(PDET_R_X + PDET_R_W / 2 - (int)strlen(T(S_RELEASE_BTN)) * 6,
                 PDET_BTN_Y + PDET_BTN_H / 2 - 8);
  gfx->print(T(S_RELEASE_BTN));

  // The line over the buttons: the stats, or -- when the left button is
  // greyed -- why it is. Both at size 2; the reason wraps onto a second line.
  if (!leftOk) {
    const char *why = fromBox ? T(S_PARTY_FULL) : T(S_FOCUS_NOW);
    gfx->setTextColor(UI_TEXT_WARN);
    printWrapC(why, CX, 292, 2, 380, 2, 18);
  } else {
    char st[40];
    snprintf(st, sizeof(st), "ATK %u  DEF %u  SPD %u  HP %u",
             party.atkOf(m), party.defOf(m), party.speOf(m), party.vitOf(m));
    gfx->setTextColor(UI_INK);
    printWrapC(st, CX, 296, 2, 420, 1, 18);
  }
  gfx->setTextColor(UI_INK_SOFT);
  gfx->setTextSize(2);

  // Asked before it happens, because nothing gets this creature back: it is not
  // a farewell, it does not join anything, and there is no undo.
  uiChrome();
  if (releaseConfirm) drawReleaseDialog(m.nick[0] ? m.nick : d.name);
  gfx->flush();
}

void renderPartyDetail() {
  // An empty slot means the creature was just let go. Fall through to the grid
  // rather than returning: a bare return draws nothing AND never flushes, which
  // leaves the previous frame frozen on the panel -- the exact failure
  // flush_test exists to catch, and invisible to any screenshot.
  if (party.slots[partyDetail - 1].empty()) {
    partyDetail = 0;
    releaseConfirm = false;
    renderParty();
    return;
  }
  renderMonSheet(party.slots[partyDetail - 1], false);
}

void renderBoxDetail() {
  if (party.box[boxDetail - 1].empty()) {
    boxDetail = 0;
    releaseConfirm = false;
    renderBox();
    return;
  }
  renderMonSheet(party.box[boxDetail - 1], true);
}

// The two buttons' hit areas, so a test can prove they do not overlap without
// copying the geometry -- a test that restates the numbers drifts from them.
// Every primary button's height, so a test can hold them all to UI_TAP_MIN
// instead of waiting for somebody to report the next one by hand.
void uiButtonHeights(int *out, int max, int *n) {
  // What a control is worth is what you can HIT, not what it draws: the home
  // icons are a 72 px graphic inside a 94 px disc.
  // v13k: the LAN button and WILD's arrow discs are gone; the GYM / LINK /
  // HOST / JOIN cells (hit = drawn + 6 each way) and the R1 page tabs in.
  const int h[] = { PSLOT_HUB_R * 2, PSLOT_R * 2, NAV_BACK_H, CHOICE_H + 12,
                    BTL_CELL_H + BTL_HIT_PAD * 2,
                    WILD_CELL_HIT_Y1 - WILD_CELL_HIT_Y0 + 1, uiPageTabHitH(), BTN_HIT * 2,
                    BOXS_HIT_H };
  int c = (int)(sizeof(h) / sizeof(h[0]));
  if (c > max) c = max;
  for (int i = 0; i < c; i++) out[i] = h[i];
  if (n) *n = c;
}

// The gym list's difficulty pill against its first leader row. Enlarging the
// pill to a real tap target once pushed it straight over that row -- the third
// overlap of this kind, after BOX/CLOSE and the battle grid against BACK.
// Which home icon is the only one live while the pet sleeps, and where it is.
// Exposed so a test can prove it is the LIGHT: removing an icon once shifted
// every index and quietly made the BATH button the wake-up button.
// Asleep, the LIGHT is the only live icon -- it is what wakes the pet. Both the
// draw path and the tap path ask THIS, so a greyed button can never still be
// tappable and the greying can never point at the wrong icon.
bool uiButtonDisabled(int i) { return pet.sleeping && i != BTN_LIGHT; }

// The care row's ONE geometry: draw, tap and every test ask careTile(), so the
// tiles and the taps cannot drift apart. ONE size (v13g): the v13f row that
// shrank while EVOLVE showed is gone with the pill's move above the creature.
static void careTile(int i, int *cx, int *cy, int *half, int *iconS) {
  if (cx) *cx = buttons[i].cx;
  if (cy) *cy = buttons[i].cy;
  if (half) *half = BTN_HALF;
  if (iconS) *iconS = BTN_ICON_S;
}

// v13g: the EVOLVE pill (see EVO_PILL_Y). It is up when the creature can
// evolve, and steps aside for a celebration's few seconds, which uses the same
// band; draw, tap and the tests ask this, so it is never live while unseen.
// v13j: it steps aside the same way while the creature talks (the v13h wake
// greeting and the good morning, 2.5 s), whose pill takes that band too: no
// greeting is ever drawn over or under it.
bool celebrating();
bool uiSaying();
bool uiEvolvePillUp() {
  return pet.wantEvolveButton() && !pet.isEgg() && !pet.evolving() && !celebrating() && !uiSaying();
}
// The lowest row the pill answers on: the row above the top of this creature's
// tallest home pose (petFitFor's `up`, which every pose it draws at home is
// held to), so no tap that lands on the creature can open EVOLVE. Without the
// sprite pack it is PET_TOP_MIN, the line no creature is drawn above. Capped
// at a fingertip (UI_TAP_FINGER) under EVO_HIT_Y, and never shorter than the
// 44 px hard floor (EVO_HIT_MIN_H): there it overlaps the creature's top rows.
// v13j: the highest row this creature is drawn at on the home screen, in any
// home pose (the hop included): petFitFor's `up`, never above PET_TOP_MIN.
// THE answer for "what is under the creature's head" -- the EVOLVE hit area and
// the greeting pill both ask it.
int uiPetTopRow() {
  int top = pmd.loaded ? PET_GROUND - petFitFor(pmd).up : PET_TOP_MIN;
  return top < PET_TOP_MIN ? PET_TOP_MIN : top;
}
// v13m: the highest row this creature is drawn at WHILE IT GREETS. The greeting
// plays the celebration's hop (POSE) and then whatever the planner gives it in
// its mood: stand, walk, a flourish (NOD, BREATH, POSE) or a short nap when it
// is happy; the HURT pose when it is sad. EAT (it eats only when fed) never
// plays in those 2.5 s, and an energetic HOP is held under the pill
// (lifePetAct). Each frame is placed the way drawPetAct places it (the v13l
// rise clamp included), and a pose that does not fit at home is the IDLE pose
// that stands in for it. Never above PET_TOP_MIN.
#define GREET_AIR_PX 2   // clear rows between the greeting pill and the head
static int petActTopDrawn(PmdMon &m, uint8_t act, int s) {
  const PmdAct &a = m.acts[act];
  if (!a.frames || !a.data) return 9999;
  int base = a.base ? a.base : a.h, best = 9999;
  for (int f = 0; f < a.frames; f++) {
    const uint8_t *fr = a.data + (uint32_t)f * a.w * a.h;
    int top = -1;
    for (int r = 0; r < a.h && top < 0; r++)
      for (int c = 0; c < a.w; c++) if (fr[r * a.w + c] != 0xFF) { top = r; break; }
    if (top < 0) continue;
    int ground = PET_GROUND, rise = pmdFrameRise(a, (uint8_t)f) * s;
    if (rise > LIFE_PET_HOP_MAX) ground += rise - LIFE_PET_HOP_MAX;
    int y = ground - (base - top) * s;
    if (y < best) best = y;
  }
  return best;
}
int uiGreetTopRow() {
  if (!pmd.loaded) return PET_TOP_MIN;
  const PetFit &f = petFitFor(pmd);
  static const uint8_t HAPPY[] = { PMD_POSE, PMD_IDLE, PMD_WALKL, PMD_WALKR, PMD_NOD, PMD_BREATH, PMD_SLEEP };
  static const uint8_t SAD[] = { PMD_POSE, PMD_IDLE, PMD_HURT };
  bool sad = pet.mood() == MOOD_SAD;
  const uint8_t *acts = sad ? SAD : HAPPY;
  int n = sad ? (int)sizeof(SAD) : (int)sizeof(HAPPY), top = 9999;
  for (int i = 0; i < n; i++) {
    uint8_t a = acts[i];
    if (!pmd.has(a)) continue;
    if (!(f.ok & (1 << a))) a = PMD_IDLE;   // drawPetAct's stand-in
    int t = petActTopDrawn(pmd, a, f.s);
    if (t < top) top = t;
  }
  if (top == 9999) return uiPetTopRow();
  return top < PET_TOP_MIN ? PET_TOP_MIN : top;
}
int uiEvolveHitBottom() {
  int b = uiPetTopRow() - 1;
  if (b > EVO_HIT_Y + UI_TAP_FINGER - 1) b = EVO_HIT_Y + UI_TAP_FINGER - 1;
  if (b < EVO_HIT_Y + EVO_HIT_MIN_H - 1) b = EVO_HIT_Y + EVO_HIT_MIN_H - 1;
  return b;
}
// The hit area, [x, x + w) x [y, y + h): what onTap and uiCareButtonAt test.
void uiEvolveButtonRect(int *x, int *y, int *w, int *h) {
  *x = EVO_HIT_X; *y = EVO_HIT_Y; *w = EVO_HIT_W; *h = uiEvolveHitBottom() - EVO_HIT_Y + 1;
}
// The drawn pill, for the tests and the gate.
void uiEvolvePillRect(int *x, int *y, int *w, int *h) {
  *x = EVO_PILL_X; *y = EVO_PILL_Y; *w = EVO_PILL_W; *h = EVO_PILL_H;
}
bool uiEvolveHit(int x, int y) {
  if (!uiEvolvePillUp()) return false;
  int bx, by, bw, bh; uiEvolveButtonRect(&bx, &by, &bw, &bh);
  return x >= bx && x < bx + bw && y >= by && y < by + bh;
}
static_assert(EVO_PILL_Y + EVO_PILL_H <= PET_TOP_MIN - 1, "the EVOLVE pill is drawn above every creature, with 1 px of air");
static_assert(EVO_PILL_Y >= EVO_HIT_Y && EVO_PILL_Y + EVO_PILL_H <= PET_TOP_MIN, "the drawn pill lies inside its smallest hit area");
static_assert(EVO_HIT_MIN_H >= 44, "the EVOLVE hit area is never under the 44 px hard floor");
static_assert(EVO_HIT_Y + EVO_HIT_MIN_H - 1 < PET_GROUND - 40, "and a tall creature keeps most of its body for petting");
static_assert(EVO_PILL_X >= EVO_HIT_X && EVO_PILL_X + EVO_PILL_W <= EVO_HIT_X + EVO_HIT_W, "and inside its width");

int uiSleepButton(int *cx, int *cy) {
  careTile(BTN_LIGHT, cx, cy, nullptr, nullptr);
  return BTN_LIGHT;
}

void uiButtonAt(int i, int *cx, int *cy, int *half) {
  if (i < 0 || i >= BTN_COUNT) return;
  careTile(i, cx, cy, half, nullptr);
}

// The gym difficulty pill's TAP area (WILD lost its pill in v13e: its EASY and
// HARD cells start the fight): the pill plus a little padding, never the
// full width of the panel. A full-width band is what let a tap meant for the
// first gym row (or for nothing) flip the ladder to HARD (v11). There is no
// padding BELOW the gym pill, so a dead band separates it from the first row.
#define DIF_PAD_X 14
#define DIF_PAD_Y 6
static int difPillW(bool hard, int minW) {
  int dw = (int)strlen(T(hard ? S_HARD : S_EASY)) * 12 + 48;
  return dw < minW ? minW : dw;
}
void uiDifHitRect(int *x0, int *y0, int *x1, int *y1) {
  int w = difPillW(gymHard, 120);
  *x0 = CX - w / 2 - DIF_PAD_X;
  *x1 = CX + w / 2 + DIF_PAD_X;
  *y0 = GYMDIF_Y - DIF_PAD_Y;
  *y1 = GYMDIF_Y + GYMDIF_H;
}
static bool difPillHit(int16_t x, int16_t y) {
  int x0, y0, x1, y1;
  uiDifHitRect(&x0, &y0, &x1, &y1);
  return x >= x0 && x <= x1 && y >= y0 && y <= y1;
}

void gymHeaderRects(int *pillTop, int *pillBot, int *rowTop) {
  int x0, y0, x1, y1;
  uiDifHitRect(&x0, &y0, &x1, &y1);
  if (pillTop) *pillTop = y0;
  if (pillBot) *pillBot = y1;
  if (rowTop) *rowTop = GYM_ROW_Y(0);
}

void partyButtonRects(int *boxTop, int *boxBot, int *closeTop, int *closeBot) {
  if (boxTop) *boxTop = PSLOT_CY - PSLOT_HUB_R;
  if (boxBot) *boxBot = PSLOT_CY + PSLOT_HUB_R;
  if (closeTop) *closeTop = PARTYCLOSE_Y;
  if (closeBot) *closeBot = PARTYCLOSE_Y + PARTYCLOSE_H;
}

// Which of the detail sheet's two buttons a tap landed on. One answer for the
// party and the box, off the same PDET_* constants the sheet is DRAWN with, so
// the graphic and the hit area cannot drift apart.
void uiSheetBtnRect(bool left, int *x, int *y, int *w, int *h) {
  *x = left ? PDET_L_X : PDET_R_X; *y = PDET_BTN_Y;
  *w = left ? PDET_L_W : PDET_R_W; *h = PDET_BTN_H;
}
bool monSheetBtn(int16_t x, int16_t y, bool left) {
  if (y < PDET_BTN_Y || y > PDET_BTN_Y + PDET_BTN_H) return false;
  int x0 = left ? PDET_L_X : PDET_R_X;
  int w = left ? PDET_L_W : PDET_R_W;
  return x >= x0 && x <= x0 + w;
}

// YES / NO on the release confirm. Returns true when the tap was consumed. The
// caller swallows everything else while it is up: a modal that leaks a miss
// through to what is drawn underneath is precisely how an irreversible action
// gets triggered by a fumbled tap, which is the shape CLAUDE.md section 4 keeps
// warning about.
bool monSheetConfirmTap(int16_t x, int16_t y, bool fromBox) {
  (void)fromBox;   // which sheet is open says whose creature it is
  return releaseDialogTap(x, y);
}

// The six party/box slots on a RING rather than a 2x3 grid; the geometry is
// declared with the other party layout constants above.
void partySlotPos(int i, int *cx, int *cy) {
  float a = (-90.0f + 60.0f * (float)i) * 0.01745329f;   // clockwise from 12 o'clock
  if (cx) *cx = CX + (int)(cosf(a) * PSLOT_RING);
  if (cy) *cy = PSLOT_CY + (int)(sinf(a) * PSLOT_RING);
}

// Which slot a tap landed in, or -1. The draw path and both tap paths ask this
// one function; the grid they replace had its rectangle written out in three
// places, which is how the party screen's controls drifted apart before.
int partySlotAt(int16_t x, int16_t y) {
  for (int i = 0; i < PARTY_SLOTS; i++) {
    int sx, sy;
    partySlotPos(i, &sx, &sy);
    int dx = x - sx, dy = y - sy;
    if (dx * dx + dy * dy <= PSLOT_R * PSLOT_R) return i;
  }
  return -1;
}

bool partyHubAt(int16_t x, int16_t y) {
  int dx = x - CX, dy = y - PSLOT_CY;
  return dx * dx + dy * dy <= PSLOT_HUB_R * PSLOT_HUB_R;
}

// The box's slot i (0..5 on a page): its sprite centre column and foot line,
// and the rect that answers a tap. Drawing, tapping and box_test all ask these.
void boxSlotFoot(int i, int *cx, int *gy) {
  if (cx) *cx = BOXS_COL0 + (i % 3) * BOXS_PITCH;
  if (gy) *gy = (i / 3) ? BOXS_FOOT1 : BOXS_FOOT0;
}
void boxSlotRect(int i, int *x, int *y, int *w, int *h) {
  int cx, gy; boxSlotFoot(i, &cx, &gy);
  *x = cx - BOXS_HIT_W / 2; *y = gy - BOXS_HIT_UP; *w = BOXS_HIT_W; *h = BOXS_HIT_H;
}
int boxSlotAt(int16_t x, int16_t y) {
  int dx = x - CX, dy = y - CY;
  if (dx * dx + dy * dy > 205 * 205) return -1;   // clipped to r 205 (none of the rects reaches it)
  for (int i = 0; i < BOX_PER_PAGE; i++) {
    int rx, ry, rw, rh; boxSlotRect(i, &rx, &ry, &rw, &rh);
    if (x >= rx && x < rx + rw && y >= ry && y < ry + rh) return i;
  }
  return -1;
}
void uiSwapBannerRect(int *x, int *y, int *w, int *h) { *x = SWAPB_X; *y = SWAPB_Y; *w = SWAPB_W; *h = SWAPB_H; }
// v13k F3: a refused deposit shakes the SWAP banner, +-6 px, 3 swings in
// 120 ms -- the kids' boards run snd=off, so the deny sound alone shows nothing
#define SWAP_SHAKE_MS 120
int uiSwapShakeDx() {
  if (!boxShakeAt) return 0;
  uint32_t t = millis() - boxShakeAt;
  if (t >= SWAP_SHAKE_MS) return 0;
  return (int)lroundf(6.0f * sinf((float)t * 6.2831853f * 3.0f / SWAP_SHAKE_MS));
}
bool uiSwapShaking() { return boxShakeAt && millis() - boxShakeAt < SWAP_SHAKE_MS; }
bool uiDoneBannerUp() { return boxDoneUntil && (int32_t)(millis() - boxDoneUntil) < 0; }

// Exposed so hit_test can hold every control to the finger floor without
// keeping its own copy of the number it is enforcing.
int uiTapFinger() { return UI_TAP_FINGER; }
int uiTapMin() { return UI_TAP_MIN; }

// The home icons' TAP radius, which is larger than the graphic they draw.
int uiButtonHitR() { return BTN_HIT; }

// Which care button a tap at (x, y) belongs to, or -1. While EVOLVE shows,
// its rectangle is cut out of the care discs, so the two hit areas are
// disjoint by definition rather than settled by which check happens to run
// first. (v13g: the pill sits above the creature, far from the row, so this
// never bites today; the rule stays so a future move cannot make it.)
int uiCareButtonAt(int x, int y) {
  if (uiEvolveHit(x, y)) return -1;
  for (int i = 0; i < BTN_COUNT; i++) {
    int tcx, tcy; careTile(i, &tcx, &tcy, nullptr, nullptr);
    int dx = x - tcx, dy = y - tcy;
    if (dx * dx + dy * dy <= BTN_HIT * BTN_HIT) return i;
  }
  return -1;
}

void partyTap(int16_t x, int16_t y) {
  if (boxOpen) { boxTap(x, y); return; }
  // The SHEET IS CHECKED FIRST, and that is not cosmetic ordering. It covers the
  // whole screen, and its RELEASE button (x240..370, y336..384) lands inside the
  // BOX button's hit area (x138..328, y312..372) below -- so with BOX tested
  // first, tapping RELEASE opened the box instead. Nothing behind a full-screen
  // sheet may answer a tap.
  if (partyDetail) {
    // The confirm is modal: while it is up nothing else on the sheet responds,
    // or a miss on YES would fall through to the move rows underneath it.
    if (releaseConfirm) { monSheetConfirmTap(x, y, false); return; }
    if (monSheetBtn(x, y, true)) {           // RAISE THIS ONE
      if (pet.ceremony != CER_NONE || pet.awaitingStarter()) { uiDeny(); return; }
      focusSwap((uint8_t)(partyDetail - 1));
      partyDetail = 0;
      boxSwapFrom = 0;
      partyOpen = false;
      uiSfx(SFX_HATCH);
      return;
    }
    if (monSheetBtn(x, y, false)) {          // RELEASE -- ask first, always
      releaseConfirm = true; releaseStep = 1; releaseLive = false;
      uiOk();
      return;
    }
    for (int i = 0; i < MOVE_SLOTS; i++) {   // tap a move to change it
      int ry = 78 + i * 52;
      if (x < 70 || x > 396 || y < ry || y > ry + 50) continue;
      movePickParty = partyDetail;
      movePickSlot = i;
      movePickPage = 0;
      movePickOpen = true;
      uiOk();
      return;
    }
    return;   // a miss does nothing; BACK closes the sheet (v11)
  }
  if (!partyPick && partyHubAt(x, y)) {
    // v13k (NAVSYS 3 A, swap frame 1): the crate opens the box CARRYING the
    // picked creature (the SWAP banner and ring say which), or just the box
    // when nothing is picked. It used to drop the pick, so the swap needed the
    // creature tapped a second time -- a path nobody could see.
    boxOpen = true;
    boxPage = 0;
    boxDoneUntil = 0;
    uiOk();
    return;
  }
  // LET IT GO, while a newcomer waits (otherwise BACK is the pill)
  if (partyPick && y >= PARTYCLOSE_Y && y <= PARTYCLOSE_Y + PARTYCLOSE_H &&
      x >= PARTYCLOSE_X && x <= PARTYCLOSE_X + PARTYCLOSE_W) {
    partyPick = false;               // declined the swap: the pet is let go
    pet.clearEnded();
    partyOpen = false;
    uiOk();
    return;
  }
  for (int i = 0; i < PARTY_SLOTS; i++) {
    if (partySlotAt(x, y) != i) continue;
    if (boxSel) {                    // a box creature is waiting for a slot
      party.swapPartyBox(i, boxSel - 1);
      boxSel = 0;
      boxDoneUntil = millis() + DONE_BANNER_MS;   // v13k: DONE, as after a box-side trade
      uiSfx(SFX_MEDAL);
      return;
    }
    if (!partyPick) {
      if (boxSwapFrom == i + 1) {    // tapped again: take it to the box
        boxOpen = true;
        boxPage = 0;
        uiOk();
        return;
      }
      if (party.slots[i].empty()) { boxSwapFrom = i + 1; uiOk(); return; }
      partyDetail = i + 1;
      boxSwapFrom = i + 1;           // armed, in case the box is opened next
      uiOk();
      return;
    }
    party.replaceAt(i, pet.endedMon);
    snprintf(partyBannerName, sizeof(partyBannerName), "%s",
             pet.endedMon.nick[0] ? pet.endedMon.nick : DEX_TBL[pet.endedMon.dex].name);
    partyBannerUntil = millis() + 3500;
    pet.clearEnded();
    partyPick = false;
    partyOpen = false;
    uiSfx(SFX_MEDAL);
    return;
  }
}

// deslizar: dir +1 = hacia la derecha
//
// HORIZONTAL IS THE TILE AXIS, and nothing else. Every screen used to keep its
// own opinion in here -- some paged, some closed, and several paged and THEN
// closed off the end, which is one gesture meaning two things and is exactly
// how the same paging bug shipped four times. Paging moved to the rim
// (onRim), which is what frees this axis to mean one thing.
void onSwipe(int dir) {
  // First boot has no axis yet -- nothing but the region chooser exists -- so
  // horizontal still pages it there. The rim is not a gesture anyone has been
  // taught on the first screen they ever see.
  if (pet.awaitingStarter()) { rpickSwipe(dir); return; }
  if (uiGrowBusy()) return;     // v13k: nothing answers while a page grows or shrinks
  if (releaseConfirm) return;   // the confirm is answered with a tap
  if (menuOpen) { menuOpen = false; uiOk(); return; }   // any swipe closes the menu
  if (battleOpen) { uiNavBlocked(); return; }   // no swiping out of a fight
  if (uiCurrentScreen() == SCR_LEARN) { uiNavBlocked(); return; }   // modal, like its taps

  int t = uiTileIndex();
  if (t >= 0) {
    // A sheet drawn on top of a tile closes first; the axis is underneath it.
    if (galleryDetail) { galleryDetail = 0; galleryPmd.unload(); galleryDirty = true; uiOk(); return; }
    if (partyDetail) { partyDetail = 0; uiOk(); return; }
    if (partyPick) { partyPick = false; pet.clearEnded(); }
    if (pet.ceremony || releaseConfirm || martConfirmItem) return;
    // no dots, no swipe: inside, not on the ring. I2: it nudges and BACK pulses
    if (!uiNavRing()) { if (uiNavBackShown()) uiNavRefuseSideways(dir); uiDeny(); return; }
    int n = t - dir;   // the content follows the finger
    // IT BUMPS. This is the whole point of the axis: a horizontal swipe can no
    // longer close anything, so it cannot be confused with paging.
    if (n < 0 || n >= TILE_COUNT) { uiDeny(); return; }
    uiNavSlideStart(t, dir);
    uiTileGo(n);
    uiOk();
    return;
  }

  // Off the axis are modals -- pickers, sheets, minigames. None of them page
  // any more, so here horizontal simply backs out.
  // Every one of these does something, so every one ticks (uiOk() in a swipe
  // is the soft SFX_SWIPE; leaving a minigame plays its own cue instead).
  // I2 (v13e): an inside screen with the BACK strip no longer backs out
  // sideways -- that made one gesture mean "next" on the ring and "leave"
  // here. It nudges the way the finger went, springs back, and BACK pulses
  // under it: the way out is down. The deny sound still plays.
  if (uiNavBackShown()) { uiNavRefuseSideways(dir); uiDeny(); return; }
  if (gameOpen) { uiOk(); leaveGame(); return; }   // swipe out, keeping what you earned
  if (spdOpen) { uiOk(); leaveSpeed(); return; }
  if (kbOpen) { uiNavBlocked(); return; }
  if (clockOpen) return;
  if (cardOpen) { cardOpen = false; uiOk(); return; }
}

void onTap(int16_t x, int16_t y) {
  gTapBy = "main";
  if (uiGrowBusy()) { gTapBy = "grow"; return; }   // v13k: ignored while a page grows or shrinks
  lifeOnTap();   // v13l: any tap ends a nap
  uiBarHintDismiss();   // v13g: the bar hint is a picture; a tap anywhere puts it away and still lands
  if (pet.awaitingStarter()) {  // primera partida: region y luego inicial
    if (!starterRegionDone) {
      int r = regionPickTap(x, y, RPICK_FOR_START);
      if (r >= 0) {
        pet.setRegion((uint8_t)r);   // the region picked here is where eggs come from too
        starterRegionDone = true;
        uiOk();
      }
      return;
    }
    for (int i = 0; i < starterCountShown(pet.region); i++) {
      int ry = STARTER_ROW_Y + i * (STARTER_ROW_H + STARTER_ROW_GAP);
      if (x >= 70 && x <= 396 && y >= ry && y <= ry + STARTER_ROW_H) {
        pet.chooseStarter(starterOf(pet.region, (uint8_t)i));
        gNavPeekDue = true;   // nav B: home's first showing peeks at the next screen
        uiOk();
        break;
      }
    }
    return;
  }
  // A release confirm is modal wherever it is up, and comes before everything --
  // the chrome included, or the BACK pill would sit live under its NO button.
  // The keyboard is modal and answers FIRST (v11d). It used to be tested after
  // the player card's branch, and the trainer-name keyboard is opened FROM the
  // player card, which stays open underneath: every key -- letters, <- and OK
  // -- went to the player card's handler and did nothing, while render(),
  // which tests kbOpen first, kept drawing the keyboard. Back is refused
  // there, so the board was stuck until a reset. Dispatch now follows the
  // screen on the panel: uiCurrentScreen() says SCR_KEYBOARD, so does this.
  if (kbOpen) { gTapBy = "keyboard"; keyboardTap(x, y); return; }
  if (releaseConfirm) { gTapBy = "release"; releaseDialogTap(x, y); return; }
  if (battleOpen) {
    gTapBy = "battleOpen";
    battleTap(x, y);
    return;
  }
  // The visible twins of the gestures: side tabs and the BACK pill.
  if (uiNavTap(x, y)) { gTapBy = "nav"; return; }
  if (exploreOpen) {
    gTapBy = "exploreOpen";
    int8_t regionStep = exploreRegionHit(x, y);
    if (regionStep) {
      exploreStepRegion(regionStep);
      uiOk();
      return;
    }
    int cell = wildCellAt(x, y);   // EASY or HARD: the cell IS the start
    if (cell >= 0) {
      exploreHard = cell == 1;
      if (!startWildBattle(currentExploreRegion(), exploreHard)) { uiDeny(); return; }
      exploreOpen = false;
      uiOk();
    }
    return;
  }
  if (martOpen) {
    gTapBy = "martOpen";
    martTap(x, y);
    return;
  }
  if (bagOpen) {
    gTapBy = "bagOpen";
    bagTap(x, y);
    return;
  }
  if (playerOpen && avatarPickOpen) {
    gTapBy = "playerOpen && avatarPickOpen";
    // a character: its sprite and its name. A miss does nothing (v11).
    int i = uiAvatarCellAt(x, y);
    if (i < 0) return;
    pet.pickCharacter((uint8_t)i);
    avatarPickOpen = false;
    uiOk();
    return;
  }
  if (playerOpen) {
    gTapBy = "playerOpen";
    if (int dir = uiPageTabAt(x, y)) { uiPageBy(dir, true); return; }   // R1: the page tabs (wrap)
    if (playerPage == 0 && y >= 32 && y < 68) {   // the name: rename yourself
      openKeyboardFor(KB_TRAINER);
      uiOk();
      return;
    }
    // the avatar is the only other live target: it opens the character
    // picker. Everything else -- a badge, the stats, the gaps -- does nothing:
    // tapping a badge used to throw you off the card (v11).
    if (playerPage == 0 && x > CX - 40 && x < CX + 40 && y > 70 && y < 146) {
      avatarPickOpen = true;
      uiOk();
      return;
    }
    return;
  }
  if (pickOpen) {
    gTapBy = "pickOpen";
    pickTap(x, y);
    return;
  }
  if (lanOpen) {
    gTapBy = "lanOpen";
    lanTap(x, y);
    return;
  }
  if (gymOpen && gymPick) {
    gTapBy = "gymOpen && gymPick";
    // v13k (NAVSYS 4c): two equal cells; the tapped one grows into its page.
    // GYM opens the ladder on the region last looked at (the tabs move it).
    int c = choiceCellAt(x, y);
    if (c == 0) {
      uiGrowStart(0, choiceFill(0), false);
      gymPage = gymNextPage();   // v13k F1: on the next leader to beat
      gymPick = false;
      uiOk();
      return;
    }
    if (c == 1) {                                    // LINK
      uiGrowStart(1, choiceFill(1), false);
      gymOpen = false; gymPick = false;
      lan.state = LINK_OFF;
      lanOpen = true;
      uiOk();
      return;
    }
    return;   // a miss does nothing; BACK leaves (v11)
  }
  if (gymOpen) {
    gTapBy = "gymOpen";
    if (int dir = uiPageTabAt(x, y)) {   // R1: the region tabs (wrap)
      gymRegion = (uint8_t)((gymRegion + dir + GYM_REGIONS) % GYM_REGIONS);
      gymPage = gymNextPage();
      uiOk();
      return;
    }
    if (difPillHit(x, y)) {   // the difficulty pill, not its whole row
      gymHard = !gymHard;
      gymPage = gymNextPage();   // the other ladder has its own badges
      uiOk();
      return;
    }
    for (int i = 0; i < GYM_ROWS; i++) {
      uint8_t idx = gymPage * GYM_ROWS + i;
      if (idx >= TRAINER_COUNT) break;
      int rx, ry, rw, rh;
      gymRowRect(i, &rx, &ry, &rw, &rh);
      if (x < rx || x > rx + rw || y < ry || y > ry + rh) continue;
      if (!gymUnlocked(idx, gymHard)) { uiDeny(); return; }
      uiOk();
      gymOpen = false;
      pickTrainer = idx;
      pickHard = gymHard;
      pickRegion = gymRegion;     // BEFORE squadCap: it reads pickRegion now
      pickPage = 0;
      pickDefault(squadCap(idx, gymHard));
      pickOpen = true;
      return;
    }
    return;   // a near miss -- a gap, an edge, the title -- does nothing (v11)
  }
  if (pet.hasLearnOffer()) {
    gTapBy = "pet.hasLearnOffer()";
    for (int i = 0; i < MOVE_SLOTS; i++) {
      int ry = LEARN_ROW_Y(i);
      if (x < 70 || x > 396 || y < ry || y > ry + 50) continue;
      uiOk();
      pet.acceptLearn(i);
      return;
    }
    if (x >= 70 && x <= 396 && y >= LEARN_SKIP_Y && y <= LEARN_SKIP_Y + 44) {
      uiOk();
      pet.declineLearn();
    }
    return;   // modal: nothing else on screen responds until it is answered
  }
  if (trainOpen) {
    gTapBy = "trainOpen";
    bool inPanel = (x >= TRAIN_X && x <= TRAIN_X + TRAIN_W &&
                    y >= TRAIN_Y && y <= TRAIN_Y + TRAIN_H);
    if (!inPanel) return;   // a tap outside does nothing; BACK closes it (v11)
    for (int i = 0; i < 3; i++) {   // all three train something now
      int ry = TRAIN_ROW_Y(i);
      if (x < TRAIN_X + 18 || x > TRAIN_X + TRAIN_W - 18) continue;
      if (y < ry || y > ry + TRAIN_ROW_H) continue;
      uiOk();
      trainOpen = false;
      if (i == 0) startSack();
      else if (i == 1) startSpeedGame();
      else startGame();          // the ball game trains DEF
      return;
    }
    return;
  }
  // The menu is modal and has three independent ways out: the CLOSE row, a tap
  // anywhere on the dimmed area outside the panel, and any swipe (see onSwipe).
  // Deliberately no timeout: a menu that vanishes while you read it is worse
  // than one that lingers.
  if (menuOpen) {
    gTapBy = "menuOpen";
    // A tap outside the panel does nothing; BACK (and any swipe) closes it.
    for (int i = 0; i < MENU_ROWS; i++) {
      int ry = MENU_ROW_Y(i);
      if (x < MENU_X + 18 || x > MENU_X + MENU_W - 18) continue;
      if (y < ry || y > ry + MENU_ROW_H) continue;
      if ((i == 4 && !pet.canRetireNow()) || (i == MENU_ROW_RELEASE && !uiCanReleaseLive())) {
        uiDeny();   // greyed: it stays open and says no
        return;
      }
      uiOk();
      menuOpen = false;
      if (i == 0) { cardOpen = true; cardPage = 1; }   // straight to the stats page
      else if (i == 1) { bagOpen = true; bagPage = 0; }
      else if (i == 2) { galleryOpen = true; galleryPick = true; galleryPage = 0; rpickPage = 0; galleryDetail = 0; galleryDirty = true; }
      else if (i == 3) { openClock(); }
      else if (i == 4) {
        if (!pet.canRetireNow()) { uiDeny(); return; }
        choiceKind = 3; choiceUntil = millis() + 12000;
      }
      else if (i == MENU_ROW_RELEASE) {
        if (!uiCanReleaseLive()) { uiDeny(); return; }
        releaseLive = true; releaseConfirm = true; releaseStep = 1;
      }
      return;
    }
    return;
  }
  if (movePickOpen) {
    gTapBy = "movePickOpen";
    uint8_t all[64];
    uint8_t n = learnableList(all, sizeof(all));
    for (uint8_t i = 0; i < MOVE_PICK_PER_PAGE; i++) {
      uint8_t idx = movePickPage * MOVE_PICK_PER_PAGE + i;
      if (idx >= n) break;
      int ry = MOVE_PICK_Y(i);
      if (x < 70 || x > 396 || y < ry || y > ry + 50) continue;
      uiOk();
      // Swapping for a move already in another slot would silently duplicate
      // it, so trade the two slots instead of overwriting.
      uint8_t *tgt = pickTargetMoves();
      for (int s = 0; s < MOVE_SLOTS; s++)
        if (tgt[s] == all[idx] && s != movePickSlot) tgt[s] = tgt[movePickSlot];
      tgt[movePickSlot] = all[idx];
      if (movePickParty) party.save(); else pet.saveNow();
      movePickOpen = false;
      return;
    }
    return;   // a miss does nothing; BACK returns to the moves page (v11)
  }
  if (partyOpen) {
    gTapBy = "partyOpen";
    partyTap(x, y);
    return;
  }
  if (galleryOpen) {
    gTapBy = "galleryOpen";
    if (galleryPick) {
      int r = regionPickTap(x, y, RPICK_FOR_DEX);
      if (r >= 0) {
        galleryRegion = (uint8_t)r;
        galleryPage = 0;
        galleryDetail = 0;
        galleryDirty = true;
        galleryPick = false;
        uiOk();
      }
      return;   // a miss does nothing; BACK leaves (v11)
    }
    galleryTap(x, y);
    return;
  }
  if (clockOpen) {
    gTapBy = "clockOpen";
    clockTap(x, y);
    return;
  }
  if (pet.ceremony) return;  // durante la despedida no hay botones
  if (cardOpen) {
    gTapBy = "cardOpen";
    // A tap does something only on a control: the name (rename) or a move row.
    // The body of the card used to back out (v11).
    if (cardPage == 0 && y < 84) { uiOk(); openKeyboard(); }  // tocar el nombre = renombrar
    else if (cardPage == 2) {
      for (int i = 0; i < MOVE_SLOTS; i++) {   // tap a slot to change it
        int ry = MOVE_ROW_Y(i);
        if (x < 70 || x > 396 || y < ry || y > ry + 50) continue;
        uiOk();
        movePickParty = 0;      // the live pet
        movePickSlot = i;
        movePickPage = 0;
        movePickOpen = true;
        return;
      }
    }
    return;
  }
  if (spdOpen) {
    gTapBy = "spdOpen";
    spdTap(x, y);
    return;
  }
  if (gameOpen) {
    gTapBy = "gameOpen";
    gameTap(x, y);
    return;
  }
  if (choiceKind) {          // dialogo de decision: boton accion (arriba) / mantener (abajo)
    uiOk();   // any tap answers or closes it; evolving plays its own cue instead
    int hit = uiConfirmHit(x, y);
    bool b1 = hit == 1;   // the action, on the left
    bool b2 = hit == 2;   // keep / stay, on the right
    if (choiceKind == 1) {                 // evolucion
      if (b1) { int16_t old = pet.speciesId; pet.evolve(); evoPmd.load(old, pet.shiny); }
      else if (b2) pet.declineEvolve();
    } else if (choiceKind == 3) {          // retirada a peticion
      if (b1) pet.startRetire();
      // b2 is simply "no": nothing to decline, the row is always there
    } else if (choiceKind == 2) {          // despedida
      if (b1) pet.startFarewell();
      else if (b2) pet.declineFarewell();
    }
    choiceKind = 0;
    return;
  }
  if (feedMenuUntil) {       // selector de comida
    uiOk();   // a tap outside the tray closes it; a berry plays EAT instead
    int item = millis() < feedMenuUntil ? uiCareButtonAt(x, y) : -1;
    if (item >= 0) {          // the tile's own food (FEED_ICONS)
      if (item == 3) pet.feedCandy();
      else {
        bool loved = pet.lovesBerry(item) && !pet.sleeping && !pet.isEgg();
        pet.feedBerry(item);
        lifeOnFeed((uint8_t)item, loved);   // v13l: its favourite: a hop and a note after
      }
      uiSfx(SFX_EAT);
    }
    feedMenuUntil = 0;
    return;
  }
  if (pet.isEgg()) {
    gTapBy = "pet.isEgg()";
    // the region pill first, or choosing a region would also crack the egg --
    // and a near miss is swallowed rather than counted, since three taps hatch
    if (eggRegionTap(x, y)) return;
    pet.eggTap();
    uiOk();
    return;
  }
  // boton de evolucion: abre el dialogo evolucionar/mantener
  if (uiEvolveHit(x, y)) {
    choiceKind = 1; choiceUntil = millis() + 12000;
    uiOk();
    return;
  }
  // botones de final (mismo recuadro): escapada directa; despedida abre dialogo.
  //
  // The runaway does NOT ask, deliberately. A pet you have to authorise to
  // leave is not really at stake, and neglect having teeth is the whole premise.
  // What was actually wrong is that a night's sleep could reach this state at
  // all -- fixed where it belongs, in the drain, by having the creature put
  // itself to bed (Pet::tick, autoSleep).
  if (x >= FAR_BTN_X && x <= FAR_BTN_X + FAR_BTN_W &&
      y >= FAR_BTN_Y && y <= FAR_BTN_Y + FAR_BTN_H) {
    if (pet.canRunawayNow()) { uiOk(); pet.startRunaway(); return; }
    if (pet.wantFarewellButton()) { choiceKind = 2; choiceUntil = millis() + 12000; uiOk(); return; }
  }
  {
    int i = uiCareButtonAt(x, y);
    if (i >= 0) {
      if (uiButtonDisabled(i)) { uiDeny(); return; }
      uiOk();
      if (i == BTN_FOOD) feedMenuUntil = millis() + 6000;
      else if (i == BTN_LIGHT) pet.toggleLight();
      else if (i == BTN_BATH) startBath();
      else trainOpen = true;
      return;
    }
  }
  // The name/status band opens the menu, and a hamburger beside the name says
  // so (v11 -- it opened before with nothing on screen to tell you). The band
  // is the top 94 px, UI_TAP_FINGER, and stops where inPetZone starts (y 95).
  if (y < MENU_TAP_BOTTOM) {
    gTapBy = "y < MENU_TAP_BOTTOM";
    menuOpen = true;
    uiOk();
    return;
  }
  // v13l: buttons, then the visitor, then the pet, then the scene. A tap on
  // the visitor is a wild fight and never also pets or turns the head.
  if (lifeVisitorHit(x, y)) {
    gTapBy = "lifeVisitorHit(x, y)";
    if (lifeVisitBattle()) uiOk(); else uiDeny();
    return;
  }
  // tocar al bicho = caricia
  if (inPetZone(x, y)) {
    gTapBy = "inPetZone(x, y)";
    pet.caress();
    if (!pet.sleeping) { uiSfx(SFX_HEART); lifeOnPetTap(); }
  } else if (y < PET_FLOOR) {
    if (lifeOnSceneTap(x, y)) uiOk();   // v13l: it looks toward the tap; nothing is drawn there
  }
}

// ---------- render ----------

bool gNight = false;  // noche real (por hora) o durmiendo: lo fija render()
uint16_t inkColor() { return gNight ? UI_INK_NIGHT : UI_INK; }

// ---------- escena de fondo: bioma del tipo + hora real del RTC ----------

#define C565(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
// The four action colours (v13; also WILD's EASY/HARD cells, v13e): warm red-orange to FIGHT, yellow BAG, green
// PARTY, blue RUN. UI_INK on each is >= 4.5:1 (btlmenu_test measures it).
static const uint16_t BTLM_FILL[4] = {
  C565(0xF2, 0x7A, 0x4A), C565(0xF6, 0xCE, 0x46), C565(0x7C, 0xC8, 0x6E), C565(0x86, 0xB0, 0xE8) };
static void btlPrintBold(int x, int y, int sz, const char *s);
// An unearned badge's edge, and the player card's empty badge rings (v13e):
// #8b8573, 3.21:1 on the cream page (#f2efe1) and 3.68:1 on white -- a
// shape to fill, readable (>= 3:1 for a graphic) but quieter than ink.
#define BADGE_EDGE_GREY UI_SCROLL_DAY
// v13k: the ME card's hard ring. (176,112,0) read brown next to the vivid
// art; the proxy's (205,140,0) is 2.4:1 on the cream page, under the 3:1 a
// graphic needs, so the outer ring is lifted only as far as 3:1 allows:
// (192,118,0), 3.06:1 (v13k_test measures it). The inner ring is the lit gold.
#define BADGE_HALO_DEEP C565(192, 118, 0)
#define BADGE_HALO_LIT C565(255, 200, 40)
uint16_t uiBadgeHaloDeep() { return BADGE_HALO_DEEP; }   // v13k_test measures it on the page
bool badgeEdge(const uint8_t *idx, int r, int c);
#define HORIZON 232  // linea donde el cielo se encuentra con el suelo

uint16_t lerp565(uint16_t a, uint16_t b, int i, int n) {
  if (n <= 0) return a;
  int ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31;
  int br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
  return (uint16_t)((((ar + (br - ar) * i / n) << 11)) |
                    (((ag + (bg - ag) * i / n) << 5)) | (ab + (bb - ab) * i / n));
}

// hora del dia 0-23 (de la hora real cacheada cada 30s; 13 si no hay reloj)
int sceneHour() {
  uint32_t e = pet.lastSeenEpoch;
  return e ? (int)((e / 3600) % 24) : 13;
}

// suelo de cada bioma de dia (de noche se mezcla hacia el azul nocturno)
static const uint16_t BIOME_SOIL[6] = {
  C565(0x7e, 0xc0, 0x7f),  // 0 pradera
  C565(0xdc, 0xca, 0x94),  // 1 playa (arena)
  C565(0x4f, 0x8a, 0x55),  // 2 bosque
  C565(0x8a, 0x55, 0x44),  // 3 volcan
  C565(0xa8, 0x90, 0x6a),  // 4 montana
  C565(0xe6, 0xee, 0xf5),  // 5 nieve
};

void drawClouds(uint32_t now, uint16_t col) {
  for (int k = 0; k < 2; k++) {
    int cx = (int)((now / 50 + k * 250) % 560) - 40;
    int cy = 70 + k * 34;
    gfx->fillCircle(cx, cy, 16, col);
    gfx->fillCircle(cx + 18, cy + 3, 13, col);
    gfx->fillCircle(cx - 15, cy + 4, 12, col);
  }
}

// The sun or moon sits right of the title. It used to keep a flat 30 px of
// clearance at full size, which hid it for any title of 10+ characters --
// "ELLO Lv.16" already lost it. Now it keeps 10 px from the title's last lit
// column and gives up size before it gives up the sky: the largest radius from
// rFull down to 14 whose disc stays on the glass (2 px in) at that height.
// -1 only when even the smallest will not fit (titles of 14+ characters).
int uiHeaderTitleFit(int len, int *shown, int *x, int *y);
int skyDiscX(int titleLen, int rFull, int cy, int *rOut) {
  int n = 0, tx = CX, ty = 0, sz = titleLen ? uiHeaderTitleFit(titleLen, &n, &tx, &ty) : 3;
  int titleInk = CX + (titleLen ? n * 3 * sz - sz : 0);   // the title's last lit column
  for (int r = rFull; r >= 14; r -= 2) {
    int x = titleLen ? titleInk + 10 + r : 360;
    if (x < 360) x = 360;
    float dx = x - CX, dy = cy - CY;
    if (sqrtf(dx * dx + dy * dy) + r <= UI_R - 2) { *rOut = r; return x; }
  }
  return -1;
}

// v13p: WILD and the Mart (the only two callers) carry the painted scene down
// to the strip instead of cutting to the flat ground colour at y 312, which
// drew a hard line through EASY/HARD and the item rows.
extern int8_t gHomeShown;
void drawScene(uint8_t biome, uint32_t now, bool night) {
  drawSceneG(biome, now, night, 0, true);
  if (gHomeShown >= 0) sceneExtendToStrip(gHomeShown);
}

// ---- v12: the home scene, a painted picture per time of day ----
//
// home.h (tools/gen_home.py) holds four scenes, MORNING 06-10, DAY 10-17,
// SUNSET 17-20 and NIGHT 20-06; NIGHT also whenever gNight says so (asleep),
// so the picture and the ink agree. One scene is decoded into PSRAM when the
// hour moves to another, and each frame copies its rows into the canvas. With
// no PSRAM to spare, or data that does not decode, the old drawn sky stays.
int8_t gHomeShown = -1;     // the scene drawn this frame; -1 = the drawn sky
bool gPlates = false;       // this frame's text sits over a sky: give it plates
int8_t gHomeForce = -1;     // tests and shots: this scene whatever the hour
bool gHomeOff = false;      // tests: behave as if no scene could be had
static uint16_t *gHomeBuf = nullptr;     // a scene stored at full size (scale 1): PSRAM
// v12d: scenes stored at half size (all four) stay half size: 233 x 156 px,
// 71 KB, in INTERNAL RAM when it has the room. The frame is made by doubling it
// into the canvas -- 71 KB read from fast RAM, 290 KB written -- instead of
// copying a 290 KB doubled picture out of PSRAM every frame (read 290 KB from
// PSRAM, write 290 KB to PSRAM). Same pixels.
static uint16_t *gHomeSmall = nullptr;
static bool gHomeSmallInternal = false;
static int8_t gHomeBufIdx = -1;
int homeSceneShown() { return gHomeShown; }
const char *homeSceneWhere() { return gHomeSmall ? (gHomeSmallInternal ? "int" : "psram") : (gHomeBuf ? "psram" : "none"); }
int homeSceneFor(int h, bool night) {
  if (night || h < 6 || h >= 20) return HOME_NIGHT;
  if (h < 10) return HOME_MORNING;
  if (h < 17) return HOME_DAY;
  return HOME_SUNSET;
}
// Decodes scene i into gHomeBuf (HOME_W x HOME_ROWS, RGB565). Every read is
// bounds-checked: a short or corrupt table returns false, never runs off.
static bool homeDecode(int i) {
  if (i < 0 || i >= HOME_COUNT) return false;
  const HomeScene &sc = HOME_SCENES[i];
  int s = sc.scale == 2 ? 2 : 1;
  int w = HOME_W / s, rows = HOME_ROWS / s;
  uint32_t o = 0, n = 0, total = (uint32_t)w * rows;
  uint16_t *dst;     // where the decoded (small) picture goes
  if (s == 2) {
    if (!gHomeSmall) {
      size_t bytes = (size_t)total * 2;
      // internal RAM only if a comfortable reserve stays free after it
      if (heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) > bytes + 64 * 1024) {
        gHomeSmall = (uint16_t *)heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        gHomeSmallInternal = gHomeSmall != nullptr;
      }
      if (!gHomeSmall) gHomeSmall = (uint16_t *)ps_malloc(bytes);
    }
    if (!gHomeSmall) return false;
    dst = gHomeSmall;
  } else {
    if (!gHomeBuf) gHomeBuf = (uint16_t *)ps_malloc((size_t)HOME_W * HOME_ROWS * 2);
    if (!gHomeBuf) return false;
    dst = gHomeBuf;
  }
  gHomeBufIdx = -1;
  uint16_t *small = dst;
  while (n < total) {
    if (o >= sc.rleLen) return false;
    uint8_t c = sc.rle[o++];
    if (c < 128) {
      uint32_t k = c + 1u;
      if (o + k > sc.rleLen || n + k > total) return false;
      for (uint32_t j = 0; j < k; j++) {
        uint8_t v = sc.rle[o++];
        if (v >= sc.palCount) return false;
        small[n++] = sc.pal[v];
      }
    } else {
      uint32_t k = c - 126u;
      if (o >= sc.rleLen || n + k > total) return false;
      uint8_t v = sc.rle[o++];
      if (v >= sc.palCount) return false;
      for (uint32_t j = 0; j < k; j++) small[n++] = sc.pal[v];
    }
  }
  gHomeBufIdx = (int8_t)i;
  return true;
}
// Draws the scene for this hour; false (and nothing drawn) means use the sky.
bool drawHomeScene(bool night, bool ground) {
  if (gHomeOff || HOME_COUNT == 0) return false;
  int i = gHomeForce >= 0 ? gHomeForce : homeSceneFor(sceneHour(), night);
  if (gHomeBufIdx != i && !homeDecode(i)) return false;
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb) return false;
  uint32_t t0 = micros();
  // the whole picture, opaque: a cover for every tile it spans (rows 0..311)
  fbOp(0, 0, HOME_W, HOME_ROWS, 20, (uint32_t)i, HOME_SCENES[i].scale, true);
  if (HOME_SCENES[i].scale == 2) {
    // double it into the canvas: one 32-bit store writes two pixels, and the
    // row below is the same row again
    const int w = HOME_W / 2, rows = HOME_ROWS / 2;
    for (int y = 0; y < rows; y++) {
      const uint16_t *src = gHomeSmall + (size_t)y * w;
      uint32_t *d0 = (uint32_t *)(fb + (size_t)(2 * y) * HOME_W);
      uint32_t *d1 = d0 + HOME_W / 2;
      for (int x = 0; x < w; x++) {
        uint32_t v = src[x]; v |= v << 16;
        d0[x] = v; d1[x] = v;
      }
    }
    gFbDirectWr += (uint32_t)HOME_W * HOME_ROWS;
    if (!gHomeSmallInternal) gFbDirectRd += (uint32_t)w * rows;
  } else {
    memcpy(fb, gHomeBuf, (size_t)HOME_W * HOME_ROWS * 2);
    gFbDirectWr += (uint32_t)HOME_W * HOME_ROWS;
    gFbDirectRd += (uint32_t)HOME_W * HOME_ROWS;
  }
  gPhFrame.scene = micros() - t0;
  // the main screen paints the whole bottom panel itself (466 x 154, every
  // frame), so the ground colour under it is a second write of the same pixels
  if (ground) gfx->fillRect(0, HOME_ROWS, HOME_W, 466 - HOME_ROWS, HOME_SCENES[i].ground);
  gHomeShown = (int8_t)i;
  return true;
}

// ---- free-standing text over a picture gets its own plate (v12) ----
//
// The scenes are painted, so no single ink reads over all of them: the art
// lane measured the title at 1.1-2.3:1 and the care labels at 2.0-2.9:1 over
// the light ones. Each piece of text over the scene is printed on a rounded
// plate: the scene blended toward a colour chosen against the text itself
// (light under dark text, dark under light), by the least amount -- 13/16 up
// to opaque -- that still gives 4.5:1 if the pixel underneath were pure black
// or pure white. So it holds over ANY picture, not just these four; scene_test
// measures every text box on all four, and on the drawn sky that stands in for
// them without PSRAM.
static float uiLum565(uint16_t c) {
  float ch[3] = { ((c >> 11) & 31) / 31.0f, ((c >> 5) & 63) / 63.0f, (c & 31) / 31.0f };
  for (float &v : ch) v = v <= 0.03928f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f);
  return 0.2126f * ch[0] + 0.7152f * ch[1] + 0.0722f * ch[2];
}
uint16_t uiPlateColor(uint16_t fg) {
  // the plate that is FARTHER from the text in luminance
  float l = uiLum565(fg);
  float onDay = (uiLum565(UI_BG_DAY) + 0.05f) / (l + 0.05f);
  float onNight = (l + 0.05f) / (uiLum565(UI_BG_NIGHT) + 0.05f);
  return onDay >= onNight ? UI_BG_DAY : UI_BG_NIGHT;
}
#define UI_PLATE_A 13   // of 16: the least the scene is pulled toward the plate
static uint16_t uiBlend16(uint16_t c, uint16_t p, int a) {
  int cr = (c >> 11) & 31, cg = (c >> 5) & 63, cb = c & 31;
  int pr = (p >> 11) & 31, pg = (p >> 5) & 63, pb = p & 31;
  cr = (cr * (16 - a) + pr * a) >> 4;
  cg = (cg * (16 - a) + pg * a) >> 4;
  cb = (cb * (16 - a) + pb * a) >> 4;
  return (uint16_t)((cr << 11) | (cg << 5) | cb);
}
static float uiContrast565(uint16_t a, uint16_t b) {
  float x = uiLum565(a), y = uiLum565(b);
  return x > y ? (x + 0.05f) / (y + 0.05f) : (y + 0.05f) / (x + 0.05f);
}
// How much of the plate colour, of 16, ink fg needs on plate pc: the worst
// background is the one farthest from the plate -- black under a light plate,
// white under a dark one.
int uiPlateAlpha(uint16_t fg, uint16_t pc) {
  uint16_t worst = uiLum565(pc) > 0.18f ? 0x0000 : 0xFFFF;
  for (int a = UI_PLATE_A; a < 16; a++)
    if (uiContrast565(fg, uiBlend16(worst, pc, a)) >= 4.6f) return a;
  return 16;
}
// A plate's rounded corners: how far row yy (0..h-1) of a w x h plate starts
// in from its left edge (and ends in from its right). uiPlate draws with it, so
// a test asks the same numbers the pixels came from (v13p).
int uiPlateRowInset(int w, int h, int yy) {
  int r = h / 2 < 10 ? h / 2 : 10;
  int dy = yy < r ? r - yy : (yy >= h - r ? yy - (h - r - 1) : 0);
  if (!dy) return 0;
  int ex = 0;
  while (ex <= r && (ex * ex + dy * dy) <= r * r) ex++;      // dx values that are INSIDE
  // inside means dx*dx + dy*dy <= r*r, dx = r - xx on the left: keep xx >= r - (ex - 1)
  int x0 = r - (ex - 1); if (x0 < 0) x0 = 0;
  return x0 > w / 2 ? w / 2 : x0;
}
void uiPlate(int x, int y, int w, int h, uint16_t fg) {
  if (!gPlates) return;
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb) return;
  uint32_t t0 = micros();
  // the plate colour and strength depend on the ink alone: a handful of inks
  // is all there ever is, so the float luminance maths runs once per ink
  // instead of once per plate per frame (v12d)
  static uint16_t memoFg[8], memoPc[8]; static uint8_t memoA[8], memoN = 0;
  int mi = -1;
  for (int k = 0; k < memoN; k++) if (memoFg[k] == fg) { mi = k; break; }
  if (mi < 0) {
    uint16_t pc0 = uiPlateColor(fg);
    mi = memoN < 8 ? memoN++ : 7;
    memoFg[mi] = fg; memoPc[mi] = pc0; memoA[mi] = (uint8_t)uiPlateAlpha(fg, pc0);
  }
  const uint16_t pc = memoPc[mi];
  const int A = memoA[mi], B = 16 - A;
  // a blend over what is already there: never a cover
  fbOp(x, y, w, h, 21, fg, 0, false);
  const int prA = ((pc >> 11) & 31) * A, pgA = ((pc >> 5) & 63) * A, pbA = (pc & 31) * A;
  for (int yy = 0; yy < h; yy++) {
    int py = y + yy;
    if (py < 0 || py >= 466) continue;
    // the span of this row inside the rounded corners, without a test per pixel
    int x0 = uiPlateRowInset(w, h, yy), x1 = w - x0;
    int xs = x + x0 < 0 ? -x : x0, xe = x + x1 > 466 ? 466 - x : x1;
    uint16_t *row = fb + (size_t)py * 466 + x;
    for (int xx = xs; xx < xe; xx++) {
      uint16_t c = row[xx];
      int cr = (((c >> 11) & 31) * B + prA) >> 4;
      int cg = (((c >> 5) & 63) * B + pgA) >> 4;
      int cb = ((c & 31) * B + pbA) >> 4;
      row[xx] = (uint16_t)((cr << 11) | (cg << 5) | cb);
    }
    if (xe > xs) { gFbDirectWr += (uint32_t)(xe - xs); gFbDirectRd += (uint32_t)(xe - xs); }
  }
  gPhFrame.plates += micros() - t0;
}
// The plate for text at (x, y) of n characters at size sz: 6 px of air beside
// the inked box (n*6*sz - sz wide, 7*sz tall), 4 above and below.
void uiPlateTextRect(int x, int y, int n, int sz, int *px, int *py, int *pw, int *ph) {
  *px = x - 6; *py = y - 4; *pw = n * 6 * sz - sz + 12; *ph = 7 * sz + 8;
}
void uiPlateText(int x, int y, int n, int sz, uint16_t fg) {
  int px, py, pw, ph; uiPlateTextRect(x, y, n, sz, &px, &py, &pw, &ph);
  uiPlate(px, py, pw, ph, fg);
}

// v12c: a soft contact shadow under a creature: an ellipse of black blended at
// up to 6/16, strongest at the middle and fading to nothing at the edge, so it
// reads as the creature standing on the ground rather than floating over the
// picture. Clipped to the glass (r 229) and to x lo..hi, so it never leaves the
// lane or the screen. Draws nothing if the framebuffer is not reachable.
bool gShadowOff = false;   // tests: the frame without the shadow
void uiGroundShadow(int cx, int gy, int rx, int lo, int hi) {
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb || rx < 8 || gShadowOff) return;
  int ry = rx / 5 < 4 ? 4 : rx / 5;
  fbOp(cx - rx, gy - ry, 2 * rx + 1, 2 * ry + 1, 22, (uint32_t)(uint16_t)lo | ((uint32_t)(uint16_t)hi << 16), 0, false);
  for (int yy = -ry; yy <= ry; yy++) {
    int py = gy + yy;
    if (py < 0 || py >= 466) continue;
    for (int xx = -rx; xx <= rx; xx++) {
      int px = cx + xx;
      if (px < lo || px > hi || px < 0 || px >= 466) continue;
      int dx = px - 233, dy = py - 233;
      if (dx * dx + dy * dy > 229 * 229) continue;
      // 1 at the middle, 0 at the rim (fixed point, 256 = 1)
      int t = 256 - (xx * xx * 256) / (rx * rx) - (yy * yy * 256) / (ry * ry);
      if (t <= 0) continue;
      int a = (6 * t + 128) >> 8;
      if (a <= 0) continue;
      uint16_t &c = fb[py * 466 + px];
      c = uiBlend16(c, 0x0000, a);
      gFbDirectWr++; gFbDirectRd++;
    }
  }
}

// v13: a painted ground platform under a battle combatant -- a flat oval of
// the scene itself, pulled 3/16 toward black, with a lighter lip along its
// far (upper) rim and a darker one along its near (lower) rim, so the creature
// and its contact shadow stand on a floor. A blend over what is there (never a
// cover), clipped to the glass (r 229) and to y <= yMax; reports to fbOp().
bool gPlatformOff = false;   // tests: the frame without the platforms
void uiGroundPlatform(int cx, int gy, int rx, int ry, int yMax) {
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb || rx < 8 || ry < 3 || gPlatformOff) return;
  fbOp(cx - rx, gy - ry, 2 * rx + 1, 2 * ry + 1, 23, (uint32_t)(uint16_t)rx | ((uint32_t)(uint16_t)ry << 16), (uint32_t)yMax, false);
  for (int yy = -ry; yy <= ry; yy++) {
    int py = gy + yy;
    if (py < 0 || py >= 466 || py > yMax) continue;
    for (int xx = -rx; xx <= rx; xx++) {
      int px = cx + xx;
      if (px < 0 || px >= 466) continue;
      int dx = px - 233, dy = py - 233;
      if (dx * dx + dy * dy > 229 * 229) continue;
      int t = (xx * xx * 256) / (rx * rx) + (yy * yy * 256) / (ry * ry);   // 0 centre .. 256 rim
      if (t > 256) continue;
      uint16_t &c = fb[py * 466 + px];
      if (t > 200) c = yy < 0 ? uiBlend16(c, 0xFFFF, 5) : uiBlend16(c, 0x0000, 7);   // the lip
      else c = uiBlend16(c, 0x0000, 3);
      gFbDirectWr++; gFbDirectRd++;
    }
  }
}

void drawSceneT(uint8_t biome, uint32_t now, bool night, int titleLen) { drawSceneG(biome, now, night, titleLen, true); }
void drawSceneG(uint8_t biome, uint32_t now, bool night, int titleLen, bool ground) {
  gHomeShown = -1;
  gPlates = true;    // the drawn sky gets plates too: it failed 4.5:1 on its own
  if (drawHomeScene(night, ground)) return;
  int h = sceneHour();
  uint16_t top, bot;
  if (night)            { top = C565(0x0c, 0x12, 0x24); bot = C565(0x1e, 0x26, 0x46); }
  else if (h < 10)      { top = C565(0xd1, 0x6a, 0x86); bot = C565(0xf3, 0xb8, 0x7c); }  // amanecer (MORNING 06-10)
  else if (h < 17)      { top = C565(0x8f, 0xc8, 0xea); bot = C565(0xdc, 0xee, 0xe6); }  // dia (DAY 10-17)
  else                  { top = C565(0xc7, 0x5a, 0x4a); bot = C565(0xf0, 0xae, 0x64); }  // atardecer

  // cielo en bandas
  for (int y = 0; y < HORIZON; y += 8)
    gfx->fillRect(0, y, 466, 8, lerp565(top, bot, y, HORIZON));

  // sol o luna
  if (night) {
    int r, mx = skyDiscX(titleLen, 24, 78, &r);
    if (mx > 0) {
      gfx->fillCircle(mx, 78, r, C565(0xe8, 0xee, 0xf5));
      // the crescent's bite scales with the disc
      gfx->fillCircle(mx + r * 10 / 24, 78 - r / 4, r * 22 / 24, lerp565(top, bot, 78, HORIZON));
    }
    for (auto &st : STARS) gfx->fillRect(st[0], st[1], 4, 4, UI_WHITE);
  } else if (h < 17) {
    int r, sx = skyDiscX(titleLen, 26, 84, &r);
    if (sx > 0)
      gfx->fillCircle(sx, 84, r, h < 10 ? C565(0xff, 0xd9, 0x8a) : C565(0xff, 0xe7, 0x9f));
    drawClouds(now, C565(0xff, 0xff, 0xff));
  } else {
    gfx->fillCircle(233, HORIZON - 6, 34, C565(0xff, 0xf1, 0xc8));  // sol poniente
  }

  // mar de la playa: una franja de agua sobre la arena
  uint16_t soil = BIOME_SOIL[biome < 6 ? biome : 0];
  if (night) soil = lerp565(soil, C565(0x16, 0x1c, 0x30), 9, 16);
  if (biome == 1) {
    uint16_t sea = night ? C565(0x1c, 0x34, 0x52) : C565(0x4f, 0x96, 0xc4);
    gfx->fillRect(0, HORIZON - 26, 466, 26, sea);
    for (int i = 0; i < 3; i++) {
      int wy = HORIZON - 22 + i * 7;
      uint16_t fc = night ? C565(0x3a, 0x58, 0x78) : C565(0xbf, 0xe6, 0xf5);
      gfx->fillRect(60 + ((now / 60 + i * 30) % 60), wy, 26, 2, fc);
      gfx->fillRect(300 - ((now / 60 + i * 20) % 60), wy, 26, 2, fc);
    }
  }

  // suelo
  gfx->fillRect(0, HORIZON, 466, 466 - HORIZON, soil);
  uint16_t hill = lerp565(soil, night ? C565(0x0c, 0x12, 0x24) : C565(0xff, 0xff, 0xff), 3, 16);
  gfx->fillRoundRect(-60, HORIZON - 14, 586, 60, 30, hill);

  // detalles del bioma
  uint16_t dk = lerp565(soil, C565(0x10, 0x18, 0x20), night ? 11 : 7, 16);
  if (biome == 2) {  // bosque: coniferas en silueta
    for (int tx : { 60, 150, 360, 416 }) {
      gfx->fillTriangle(tx, HORIZON - 46, tx - 16, HORIZON, tx + 16, HORIZON, dk);
      gfx->fillTriangle(tx, HORIZON - 60, tx - 12, HORIZON - 28, tx + 12, HORIZON - 28, dk);
    }
  } else if (biome == 3) {  // volcan: rocas y brasas
    gfx->fillTriangle(70, HORIZON, 40, HORIZON + 30, 100, HORIZON + 30, dk);
    gfx->fillTriangle(400, HORIZON + 4, 372, HORIZON + 30, 430, HORIZON + 30, dk);
    if (!night)
      for (int e = 0; e < 4; e++)
        gfx->fillRect(120 + e * 70, HORIZON + 8 + (e % 2) * 6, 4, 4, C565(0xff, 0x9b, 0x3a));
  } else if (biome == 4) {  // montana: cumbres al fondo
    gfx->fillTriangle(140, HORIZON - 50, 60, HORIZON, 220, HORIZON, dk);
    gfx->fillTriangle(330, HORIZON - 38, 250, HORIZON, 410, HORIZON, dk);
  } else if (biome == 5 && !night) {  // nieve: copos cayendo
    for (int f = 0; f < 10; f++) {
      int fx = (f * 53 + now / 40) % 466;
      int fy = (f * 90 + now / 18) % HORIZON;
      gfx->fillRect(fx, fy, 3, 3, UI_WHITE);
    }
  } else if (biome == 0) {  // pradera: matas de hierba
    for (int gx : { 80, 175, 300, 395 })
      for (int b = -1; b <= 1; b++)
        gfx->fillRect(gx + b * 5, HORIZON + 6, 2, 8 + (b == 0 ? 4 : 0), dk);
  }
}

// primera partida: elige inicial entre Bulbasaur / Charmander / Squirtle
void renderStarterSelect() {
  gfx->fillScreen(RGB565_BLACK);
  gfx->fillCircle(CX, CY, 231, UI_BG_DAY);
  const char *t = T(S_CHOOSE_STARTER);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(t) * 6, 68);
  gfx->print(t);
  for (int i = 0; i < starterCountShown(pet.region); i++) {
    int16_t d = starterOf(pet.region, i);
    const DexEntry &de = DEX_TBL[d];
    int ry = STARTER_ROW_Y + i * (STARTER_ROW_H + STARTER_ROW_GAP);
    gfx->fillRoundRect(70, ry, 326, STARTER_ROW_H, 14, lerp565(de.accent, UI_WHITE, 6, 8));
    gfx->drawRoundRect(70, ry, 326, STARTER_ROW_H, 14, de.accent);
    const uint8_t *th = thumbs.get(d);     // miniatura del inicial (si la SD esta lista)
    if (th) drawThumb(th, 76, ry - 5, 3, false);
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(3);
    gfx->setCursor(178, ry + 24);
    gfx->print(de.name);
  }
  gfx->flush();
}

// ---------- crash breadcrumbs ----------
//
// "It has a mini crash" is not a bug report you can act on, because the board
// never says WHY it restarted. These three live in RTC memory, which survives
// a panic, a watchdog and a software reset -- everything except pulling the
// power -- so the next boot can say what the firmware was doing when it died.
//
// Written every frame. That is one word to RTC RAM per render, which costs
// nothing next to a full-screen redraw, and it means the crumb always names
// the screen that was actually on the panel rather than the last one opened.
#define CRUMB_MAGIC 0x7AABE10C
RTC_NOINIT_ATTR uint32_t gCrumbMagic;
RTC_NOINIT_ATTR uint32_t gCrumbScreen;
RTC_NOINIT_ATTR uint32_t gCrumbHeap;


// Which screen is on the panel RIGHT NOW, in the same order render() tests.
uint8_t uiCurrentScreen() {
  if (pet.awaitingStarter()) return starterRegionDone ? SCR_STARTER : SCR_REGION;
  if (galleryOpen) return galleryPick ? SCR_DEXPICK : SCR_GALLERY;
  if (movePickOpen) return SCR_MOVEPICK;
  if (partyOpen) return boxOpen ? SCR_BOX : SCR_PARTY;
  if (bagOpen) return SCR_BAGSCR;
  if (kbOpen) return SCR_KEYBOARD;
  if (cardOpen) return SCR_CARD;
  if (playerOpen) return avatarPickOpen ? SCR_AVPICK : SCR_PLAYER;
  if (clockOpen) return SCR_CLOCK;
  if (btlWinUntil) return SCR_WIN;
  if (battleOpen) return SCR_BATTLE;
  if (pickOpen) return SCR_PICK;
  if (lanOpen) return SCR_LAN;
  if (exploreOpen) return SCR_EXPLORE;
  if (martOpen) return SCR_MART;
  if (gymOpen) return gymPick ? SCR_GYMPICK : SCR_GYM;
  if (pet.hasLearnOffer()) return SCR_LEARN;
  if (gameOpen || sackOpen || spdOpen) return SCR_GAME;
  if (trainOpen) return SCR_TRAIN;
  if (menuOpen) return SCR_MENU;
  return SCR_MAIN;
}

// ---------------------------------------------------------------------------
// The tile axis and the rim.
//
// Two rules replace the pile of per-screen opinions that used to live in
// onSwipe(), and between them they close the bug this project shipped FOUR
// times -- a paged screen that CLOSED instead of paging:
//
//   HORIZONTAL is the tile axis. Six peer screens with the pet near the middle,
//   and it BUMPS at the ends. It can no longer close anything, so the gesture
//   that means "next page" and the gesture that means "exit" are different
//   gestures, which they never were before.
//
//   THE RIM is paging. A drag that starts on the arc scrollbar pages whatever
//   is in front of you, and CLAMPS at both ends. This is what frees the horizontal
//   axis -- A and C only work as a pair, and this is the joint.
//
// Vertical stays depth: up opens, down goes back.

// A tile's screen, and the chooser it opens on where it has one. Both belong to
// the same tile: the region choosers are not a level of depth, they ARE the gym
// and Pokedex tiles until a region is picked. One table, so uiTileIndex() and
// uiTileGo() cannot end up with different ideas of what is on the axis.
//
// PLAYER . PARTY . [PET] . EXPLORE . MART . GYM . DEX -- yours on the left, the
// world on the right. Exploration is a primary loop, not a gym action, so it
// gets the first world-facing stop and the main screen can name it directly.
// The Mart sits right after it: walk to earn (EXPLORE's own encounters cost
// nothing to reach), spend at the Mart, then prove the gear at the gym.
struct TileDef { uint8_t scr, alt; };
static const TileDef TILE[TILE_COUNT] = {
  { SCR_PLAYER, SCR_PLAYER }, { SCR_PARTY, SCR_PARTY }, { SCR_MAIN, SCR_MAIN },
  { SCR_EXPLORE, SCR_EXPLORE }, { SCR_MART, SCR_MART }, { SCR_GYM, SCR_GYMPICK },
  { SCR_GALLERY, SCR_DEXPICK },
};

int uiTileIndex() {
  uint8_t s = uiCurrentScreen();
  for (int i = 0; i < TILE_COUNT; i++)
    if (TILE[i].scr == s || TILE[i].alt == s) return i;
  return -1;   // not on the axis: a modal, a minigame, a fight
}

// Jump to tile i. Every stop on the axis is a top-level screen, so this closes
// the others rather than stacking on them.
void uiTileGo(int i) {
  if (i < 0) i = 0;
  if (i >= TILE_COUNT) i = TILE_COUNT - 1;
  exploreOpen = gymOpen = partyOpen = galleryOpen = playerOpen = false;
  avatarPickOpen = false;
  boxOpen = false;
  boxDetail = partyDetail = 0;
  boxSwapFrom = 0;          // v13k: a pick shows as the SWAP banner; it does not follow you around
  boxDoneUntil = 0;
  galleryDetail = 0;
  martOpen = false;
  martConfirmItem = ITEM_NONE;
  switch (TILE[i].scr) {
    // The two multi-region screens land on their CHOOSER, never on whichever
    // region was last set. Opening straight into it is how Johto and Hoenn came
    // to be built, reachable, and completely invisible.
    case SCR_GYM: gymOpen = true; gymPick = true; gymPage = 0; rpickPage = 0; break;
    case SCR_EXPLORE: exploreOpen = true; break;
    case SCR_MART: martOpen = true; martPage = 0; break;
    case SCR_PARTY: partyOpen = true; break;
    case SCR_GALLERY:
      galleryOpen = true; galleryPick = true; galleryPage = 0; rpickPage = 0;
      galleryDirty = true;
      break;
    case SCR_PLAYER: playerOpen = true; playerPage = 0; break;
    default: break;   // the pet tile is everything else being shut
  }
  uiOk();
}

// ---------- the rim ----------

// The paged screens as ONE table: which variable holds the page, and how many
// there are. Three separate switches over the same list -- one to draw the
// scrollbar, one to page, one for the test -- is precisely the shape CLAUDE.md
// warns about, so draw, input and test all come through here.
static uint8_t *uiRimTarget(uint8_t *pages) {
  uint8_t n = 1;
  uint8_t *p = nullptr;
  switch (uiCurrentScreen()) {
    case SCR_GYM:     p = &gymPage;     n = (TRAINER_COUNT + GYM_ROWS - 1) / GYM_ROWS; break;
    case SCR_GALLERY: p = &galleryPage; n = (uint8_t)GAL_PAGES; break;
    case SCR_PLAYER:  p = &playerPage;  n = PLAYER_PAGES; break;
    case SCR_BOX:     p = &boxPage;     n = BOX_SLOTS / BOX_PER_PAGE; break;
    case SCR_BAGSCR:  p = &bagPage;     n = bagPages(); break;
    case SCR_MART:    p = &martPage;    n = martPages(); break;
    case SCR_CARD:    p = &cardPage;    n = CARD_PAGES; break;
    case SCR_MOVEPICK: {
      uint8_t all[64];
      uint8_t k = learnableList(all, sizeof(all));
      p = &movePickPage;
      n = k ? (uint8_t)((k + MOVE_PICK_PER_PAGE - 1) / MOVE_PICK_PER_PAGE) : 1;
      break;
    }
    case SCR_PICK: {
      uint8_t k = pickCandidates();
      p = &pickPage;
      n = k ? (uint8_t)((k + PICK_PER_PAGE - 1) / PICK_PER_PAGE) : 1;
      break;
    }
    // v13k: the battle bag, while its sheet is up (the fight's other menus
    // do not page)
    case SCR_BATTLE:
      if (btlBagSheetUp()) { p = &btlBagPage; n = btlBagPages(); }
      break;
    default: break;
  }
  if (pages) *pages = n ? n : 1;
  return p;
}

uint8_t uiRimPages() {
  uint8_t n = 1;
  if (rpickModeNow() != 0xFF) return rpickPageCount(rpickModeNow());
  uiRimTarget(&n);
  return n;
}

uint8_t uiRimPage() {
  if (rpickModeNow() != 0xFF) return rpickPage;
  uint8_t *p = uiRimTarget(nullptr);
  return p ? *p : 0;
}

// The page `dir` steps from here, through uiRimTarget()'s one table: clamped
// for the rim (it can never close a screen), wrapped for the box's page tabs
// (each tab names the page it goes to, so 1/3's left tab says 3/3). -1 when
// nothing pages here.
// v13k (R1 on every paged screen): the page variable the side tabs move --
// the region chooser's rpickPage where one is up, else the rim table's
static uint8_t *uiPagerTarget(uint8_t *pages) {
  uint8_t m = rpickModeNow();
  if (m != 0xFF) { if (pages) *pages = rpickPageCount(m); return &rpickPage; }
  return uiRimTarget(pages);
}
uint8_t uiPagerPages() { uint8_t n = 1; uiPagerTarget(&n); return n; }
int uiPageAfter(int dir, bool wrap) {
  uint8_t n = 1;
  uint8_t *p = uiPagerTarget(&n);
  if (!p || n < 2) return -1;
  int v = (int)(*p) + dir;
  if (wrap) v = (v % n + n) % n;
  else { if (v < 0) v = 0; if (v >= n) v = n - 1; }
  return v;
}
bool uiPageBy(int dir, bool wrap) {
  uint8_t *p = uiPagerTarget(nullptr);
  int v = uiPageAfter(dir, wrap);
  if (!p || v < 0 || v == (int)(*p)) return false;
  *p = (uint8_t)v;
  if (uiCurrentScreen() == SCR_GALLERY) galleryDirty = true;
  uiOk();
  return true;
}
// dir > 0 is clockwise, which is forwards.
void onRim(int dir) {
  // Under a yes/no dialog the bar is not drawn, so it does not page either:
  // turning the Mart's page behind a buy question played a tick for nothing.
  if (uiConfirmUp()) return;
  // v13k (R1, Brian 2026-12-15 "Yes, in this build"): a screen with side tabs
  // pages with them alone -- one paging control, no second hidden one
  if (uiPageTabsShown()) return;
  if (rpickSwipe(-dir)) return;   // the chooser pages itself, and WRAPS
  uiPageBy(dir, false);           // CLAMPS: the rim can never close a screen
}

// The touch is on the arc scrollbar: far enough out and within the bar's
// angles. Only here does a drag page.
bool uiOnRimBar(int16_t x, int16_t y) {
  int dx = x - CX, dy = y - CY;
  if (dx * dx + dy * dy < RIM_GRAB_R * RIM_GRAB_R) return false;
  float a = uiRimAngle(x, y) + 90.0f;      // clockwise from 12
  if (a < 0) a += 360.0f;
  return a >= RIM_BAR_A0 - RIM_GRAB_SLACK && a <= RIM_BAR_A1 + RIM_GRAB_SLACK;
}

float uiRimAngle(int16_t x, int16_t y) {
  return atan2f((float)(y - CY), (float)(x - CX)) * 57.29578f;
}

// ---------- the chrome that makes both of the above visible ----------
#define TILE_DOT_Y 440

static inline uint16_t uiChromeInk() {
  return uiCurrentScreen() == SCR_MAIN ? inkColor() : UI_INK;
}

// NAV B (v13e; the v13b mock made real, Brian's pick). One rule: DOTS mean
// you can swipe, BACK means you are inside something. Both live in ONE dark
// strip at the bottom of the glass (UI_INK, y >= NAV_STRIP_Y):
//   - a RING screen (a stop on the swipe axis: home, ME, PARTY, WILD, MART and
//     the GYMS and DEX choosers) has no side tabs and no BACK pill; its strip
//     shows the screen's name and the dots
//   - an INSIDE screen (anything else with BACK: a region's dex grid, a gym
//     ladder, a card, the bag, settings...) has BACK in that strip, no dots
//   - a swipe between ring screens slides the content (NAV_SLIDE_MS), the
//     active dot glides to its new spot, and the name changes at once
//   - pre-readers: right after the starter is picked (gNavPeekDue, RAM only:
//     the save format does not change), home's next screen peeks in
//     NAV_PEEK_PX for NAV_PEEK_MS with a small hand drawing the swipe
// Cost: one 466 x 466 PSRAM snapshot (424 KB) for the slide, and a
// full-panel resend each frame of a slide or the peek (~5 frames each at
// NAV_ANIM_FRAME_MS).
bool gNavPeekDue = false;
#define NAV_SLIDE_MS 150
#define NAV_PEEK_MS 1000
#define NAV_PEEK_PX 20
#define NAV_PAGE_R 229          // a page's disc, inside its r 231 fill
#define NAV_STRIP_Y 406         // the strip's top edge (option B's band)
#define NAV_NAME_Y 414          // the name, size 2: y 414..427 (home's own name line)
#define NAV_DOT_Y 440           // the dots, under it: the spot BACK's pill (388..432) used to hold
#define NAV_DOT_PITCH 22
#define NAV_DOT_OFF UI_SCROLL_DAY   // the other dots on the strip: 3.9:1 on UI_INK
// The strip's top on this screen: on the egg screen it starts under the
// region pill (y 374..408), which it must not clip.
// The keyboard's rows reach y 388, so its strip starts at 394 (uiKbExitTop).
int uiKbExitTop();
int uiNavStripTop() {
  if (kbOpen) return uiKbExitTop();
  if (uiCurrentScreen() == SCR_MAIN && pet.isEgg()) return uiEggRegionBottom() + 2;
  return NAV_STRIP_Y;
}
// The strip's box: its top edge's chord across the glass, down to the panel's
// bottom row. It is drawn row by row on the glass (r 233), never as a square.
void uiNavStripRect(int *x, int *y, int *w, int *h) {
  int top = uiNavStripTop(), dy = top - CY;
  int half = (int)ceilf(sqrtf((float)(233 * 233 - dy * dy)));
  *x = CX - half; *w = 2 * half;
  *y = top; *h = 466 - top;
}
static void uiNavStripFill() {
  for (int y = uiNavStripTop(); y < 466; y++) {
    // r 231: the screens' own disc (fillCircle(CX, CY, 231)), so the strip
    // never puts ink past the glass edge (layout_test: nothing beyond r 232.5)
    int dy = y - CY, c2 = 231 * 231 - dy * dy;
    if (c2 <= 0) continue;
    int hw = (int)ceilf(sqrtf((float)c2));
    gfx->drawFastHLine(CX - hw, y, 2 * hw, UI_INK);
  }
}
// v13p: rows HOME_ROWS .. the strip's top: the scene's last SCENE_EXT_BAND
// rows mirrored back and forth (no seam where a band repeats), blended toward
// UI_INK more with every row so the last one meets the strip's ink. Opaque, a
// cover for fbOp like the scene copy above it.
#define SCENE_EXT_BAND 20
int sceneExtSrcRow(int k) {          // the scene row that extension row k mirrors
  int m = k % (2 * SCENE_EXT_BAND);
  return HOME_ROWS - 1 - (m < SCENE_EXT_BAND ? m : 2 * SCENE_EXT_BAND - 1 - m);
}
int sceneExtAlpha(int k, int n) {    // of 16, toward UI_INK: 1 on the first row, 16 on the last
  return n <= 1 ? 16 : 1 + (15 * k + (n - 2) / 2) / (n - 1);
}
void sceneExtendToStrip(int i) {
  uint16_t *fb = gfx->getFramebuffer();
  int top = HOME_ROWS, n = uiNavStripTop() - HOME_ROWS;
  if (!fb || n <= 0) return;
  fbOp(0, top, HOME_W, n, 24, (uint32_t)i, (uint32_t)n, true);
  for (int k = 0; k < n; k++) {
    const uint16_t *src = fb + (size_t)sceneExtSrcRow(k) * HOME_W;
    uint16_t *dst = fb + (size_t)(top + k) * HOME_W;
    int a = sceneExtAlpha(k, n);
    for (int x = 0; x < HOME_W; x++) dst[x] = uiBlend16(src[x], UI_INK, a);
  }
  gFbDirectWr += (uint32_t)HOME_W * n;
  gFbDirectRd += (uint32_t)HOME_W * n;
}
// v13c: a ring screen's own title said the same as the name over the dots
// (PARTY / PARTY 0/6, WILD / WILD, SHOP / MART, GYMS, DEX / POKEDEX): the
// strip is the only name. Not on home (its header is the pet's name, not the
// place) and not on ME, whose title is the button that opens the keyboard to
// rename the trainer.
// v13d (D1): the home tray -- the panel under the care row -- is the night
// tray in EVERY scene, so it and the dark strip read as one band; by day it
// was cream and the ink strip sat on it with a seam. The tray is drawn as if
// at night (gNight set around it), so its labels, rims and disabled ink are
// the night set that is already contrast-tested there.
bool uiHomeTrayDark() { return true; }
bool uiNavTitleOff() {
  return uiNavRing() && uiCurrentScreen() != SCR_MAIN && uiCurrentScreen() != SCR_PLAYER;
}
static uint16_t *gNavOld = nullptr;   // the frame before the swipe
static uint32_t gNavSlideAt = 0, gNavPeekAt = 0;   // when each began
static bool gNavSliding = false, gNavPeeking = false;
static int8_t gNavSlideDir = 0, gNavFrom = -1;
static float uiNavSlideP() {
  if (!gNavSliding) return 1.0f;
  uint32_t e = millis() - gNavSlideAt;
  if (e >= NAV_SLIDE_MS) return 1.0f;
  float p = e / (float)NAV_SLIDE_MS;
  return 1.0f - (1.0f - p) * (1.0f - p);    // ease out
}
// I2 (v13e): a sideways swipe on an INSIDE screen nudges the content
// NAV_NUDGE_PX the way the finger went (NAV_NUDGE_OUT_MS), springs it back by
// NAV_NUDGE_MS, and pulses BACK in the strip (inverted) for that time: "not
// this way -- that way". The deny sound still plays. Nothing moves screens.
#define NAV_NUDGE_PX 12
#define NAV_NUDGE_OUT_MS 60
#define NAV_NUDGE_MS 250
static uint32_t gNavNudgeAt = 0;
static int8_t gNavNudgeDir = 0;
static bool gNavNudging = false;
void uiNavNudge(int dir) {
  gNavNudgeAt = millis(); gNavNudging = true;
  gNavNudgeDir = (int8_t)(dir < 0 ? -1 : 1);
  galleryDirty = true;   // the grid only redraws when dirty
}
bool uiNavPulse() { return gNavNudging && (uint32_t)(millis() - gNavNudgeAt) < NAV_NUDGE_MS; }
// The emulator's tap audit reports a nudge like the refused-back hint: as the
// answer to a refused swipe, hidden from "did the screen change".
void uiNavNudgeCancel() { gNavNudging = false; }
// The content's offset now, in px, signed the way the finger went.
int uiNavNudgeOffset() {
  if (!uiNavPulse()) return 0;
  uint32_t e = millis() - gNavNudgeAt;
  float k;
  if (e < NAV_NUDGE_OUT_MS) k = e / (float)NAV_NUDGE_OUT_MS;
  else { float q = 1.0f - (e - NAV_NUDGE_OUT_MS) / (float)(NAV_NUDGE_MS - NAV_NUDGE_OUT_MS); k = q * q; }   // ease back
  return gNavNudgeDir * (int)(NAV_NUDGE_PX * k + 0.5f);
}
// v13g (USE BAR, option B): the first refused sideways swipes on an inside
// screen also SAY where the way out is. The nudge and BACK's pulse (I2) answer
// "not this way"; the board test found that does not say "use the bar". So
// for the first BAR_HINT_MAX refusals after a boot a toast rises above the
// strip -- "SWIPE DOWN OR TAP", uiDrawNavHint's ink toast -- with a hand
// pointing down at BACK, for BAR_HINT_MS, then sinks back into the strip.
// The count is RAM only, never saved: it comes back each boot. It is a
// picture, not a control: it takes no taps (BACK under it still answers), and
// any tap puts it away.
#define BAR_HINT_MAX 3
#define BAR_HINT_MS 1500
#define BAR_HINT_IN_MS 150      // rises out of the strip
#define BAR_HINT_OUT_MS 250     // sinks back into it
#define BAR_HINT_H 32
#define BAR_HINT_GAP 62         // toast bottom to the strip's top: room for the hand
static uint8_t gBarHintCount = 0;
static uint32_t gBarHintAt = 0;
static bool gBarHintOn = false;
// the refused sideways swipe on an inside screen: nudge, pulse, and maybe the hint
void uiNavRefuseSideways(int dir) {
  uiNavNudge(dir);
  if (gBarHintCount < BAR_HINT_MAX) {
    gBarHintCount++;
    gBarHintAt = millis(); gBarHintOn = true;
    galleryDirty = true;
  }
}
bool uiBarHintShowing() {
  if (!gBarHintOn) return false;
  if ((uint32_t)(millis() - gBarHintAt) >= BAR_HINT_MS || !uiNavBackShown()) { gBarHintOn = false; galleryDirty = true; return false; }
  return true;
}
void uiBarHintDismiss() { gBarHintOn = false; }
uint8_t uiBarHintCount() { return gBarHintCount; }
void uiBarHintReset() { gBarHintCount = 0; gBarHintOn = false; }   // tests: a fresh boot
uint32_t uiBarHintMs() { return BAR_HINT_MS; }
uint32_t uiBarHintAge() { return gBarHintOn ? (uint32_t)(millis() - gBarHintAt) : 0; }   // tests: how long it has shown
// Where the toast sits at rest (the strip's top minus the gap), for the tests
void uiBarHintRect(int *x, int *y, int *w, int *h) {
  const char *s = T(S_NAV_USE_BAR);
  *w = (int)strlen(s) * 12 + 28; *h = BAR_HINT_H;
  *x = CX - *w / 2; *y = uiNavStripTop() - BAR_HINT_GAP - BAR_HINT_H;
}
// drawTapHint's hand, upside down: the fingertip at (tx, ty) pointing DOWN,
// the fist above it. Every rect of drawTapHint mirrored about ty.
static void drawTapHintDown(int tx, int ty, bool down) {
  int y = ty - (down ? 0 : 8);
  if (down) {
    gfx->drawCircle(tx, ty, 16, UI_WHITE);
    gfx->drawCircle(tx, ty, 17, UI_WHITE);
    gfx->drawCircle(tx, ty, 18, UI_INK);
  }
  auto rr = [&](int x, int a, int w, int h, int r, uint16_t c) { gfx->fillRoundRect(x, y - a - h, w, h, r, c); };
  rr(tx - 8, -2, 16, 40, 8, UI_INK);
  rr(tx - 10, 22, 46, 40, 12, UI_INK);
  rr(tx - 22, 30, 18, 14, 7, UI_INK);
  rr(tx - 6, 0, 12, 36, 6, UI_WHITE);
  rr(tx - 8, 24, 42, 36, 10, UI_WHITE);
  rr(tx - 20, 32, 14, 10, 5, UI_WHITE);
  for (int k = 0; k < 2; k++) gfx->drawFastVLine(tx + 8 + k * 11, y - 28 - 12, 12, UI_INK);
}

// v13k (NAVSYS 4c): GROW. The tapped cell of a two-way choice grows into the
// page it opens, in its own colour, and the page's content fades in through
// that colour -- the same screen swapping in place, not a new screen sliding
// in. BACK runs it the other way: the page shrinks back into its cell. Rows
// above the strip only (the strip is the new screen's, at once). Taps and
// swipes are ignored while it runs (uiGrowBusy).
static uint32_t gGrowAt = 0;
static bool gGrowing = false, gGrowShrink = false;
static int16_t gGrowCell[4];
static uint16_t gGrowCol = 0;
#define GROW_PAGE_X 52      // the page the cell grows to: the glass's square,
#define GROW_PAGE_Y 30      //   rounded, clipped to the disc
#define GROW_PAGE_W 362
#define GROW_PAGE_H 362
#define GROW_PAGE_R 56
#define GROW_SPLIT 0.6f     // the first 60% grows, the rest fades the colour out
float uiGrowP() {
  if (!gGrowing) return 1.0f;
  uint32_t e = millis() - gGrowAt;
  return e >= CHOICE_GROW_MS ? 1.0f : e / (float)CHOICE_GROW_MS;
}
bool uiGrowBusy() { return gGrowing && uiGrowP() < 1.0f; }
void uiGrowCancel() { gGrowing = false; }   // tests: a fresh state, as uiNavNudgeCancel()
// Before the state change: keep the frame on the glass, and the cell to grow
// out of (or shrink into) with its colour.
void uiGrowStart(int cell, uint16_t col, bool shrink) {
  if (!gNavOld) gNavOld = (uint16_t *)ps_malloc((size_t)466 * 466 * 2);
  uint16_t *fb = gfx->getFramebuffer();
  if (!gNavOld || !fb) return;
  memcpy(gNavOld, fb, (size_t)466 * 466 * 2);
  int x, y, w, h; choiceCellRect(cell, &x, &y, &w, &h);
  gGrowCell[0] = x; gGrowCell[1] = y; gGrowCell[2] = w; gGrowCell[3] = h;
  gGrowCol = col; gGrowShrink = shrink;
  gGrowAt = millis(); gGrowing = true;
  galleryDirty = true;
}
// Is (x, y) inside the rounded rect?
static bool uiInRR(int x, int y, int rx, int ry, int rw, int rh, int r) {
  if (x < rx || y < ry || x >= rx + rw || y >= ry + rh) return false;
  int cx = x < rx + r ? rx + r : x >= rx + rw - r ? rx + rw - r - 1 : x;
  int cy = y < ry + r ? ry + r : y >= ry + rh - r ? ry + rh - r - 1 : y;
  int dx = x - cx, dy = y - cy;
  return dx * dx + dy * dy <= r * r;
}
// The grow at time p (0..1), as the frame to show. The page's content P is the
// new frame growing, the old one shrinking; the base B is what it grows over.
static void uiGrowCompose(uint16_t *fb, float p) {
  static uint16_t row[466];
  float t = gGrowShrink ? 1.0f - p : p;          // shrink = the grow backwards
  int top = uiNavStripTop();
  fbOpUnknown(0, 0, 466, top);
  int rx, ry, rw, rh, rr;
  bool fade = t >= GROW_SPLIT;
  if (!fade) {
    float q = t / GROW_SPLIT; q = 1.0f - (1.0f - q) * (1.0f - q);   // ease out
    rx = gGrowCell[0] + (int)((GROW_PAGE_X - gGrowCell[0]) * q);
    ry = gGrowCell[1] + (int)((GROW_PAGE_Y - gGrowCell[1]) * q);
    rw = gGrowCell[2] + (int)((GROW_PAGE_W - gGrowCell[2]) * q);
    rh = gGrowCell[3] + (int)((GROW_PAGE_H - gGrowCell[3]) * q);
    rr = 16 + (int)((GROW_PAGE_R - 16) * q);
  } else {
    rx = GROW_PAGE_X; ry = GROW_PAGE_Y; rw = GROW_PAGE_W; rh = GROW_PAGE_H; rr = GROW_PAGE_R;
  }
  // the colour's weight over the content while it fades (of 16)
  int a = fade ? (int)(16.0f * (1.0f - (t - GROW_SPLIT) / (1.0f - GROW_SPLIT)) + 0.5f) : 16;
  for (int y = 0; y < top; y++) {
    uint16_t *r = fb + y * 466;
    memcpy(row, r, sizeof row);
    const uint16_t *old = gNavOld + y * 466;
    // the growing page's content and what it grows over
    const uint16_t *P = gGrowShrink ? old : row, *B = gGrowShrink ? row : old;
    int dy = y - CY, c2 = 231 * 231 - dy * dy;
    int hw = c2 > 0 ? (int)sqrtf((float)c2) : -1;
    for (int x = 0; x < 466; x++) {
      if (hw < 0 || x < CX - hw || x > CX + hw) { r[x] = row[x]; continue; }   // off the glass
      bool in = uiInRR(x, y, rx, ry, rw, rh, rr);
      if (!fade) {
        if (!in) { r[x] = B[x]; continue; }
        bool rim = !uiInRR(x, y, rx + 2, ry + 2, rw - 4, rh - 4, rr > 2 ? rr - 2 : 0);
        r[x] = rim ? UI_INK : gGrowCol;
      } else {
        r[x] = in ? uiBlend16(P[x], gGrowCol, a) : P[x];
      }
    }
  }
}

// A nav animation is running: loop() draws at NAV_ANIM_FRAME_MS until it ends.
bool uiNavAnimating() { return (gNavSliding && uiNavSlideP() < 1.0f) || gNavPeeking || gNavNudging || uiBarHintShowing() || uiGrowBusy() || uiSwapShaking(); }
// onSwipe(), just before it changes tile: keep the outgoing frame to slide
void uiNavSlideStart(int from, int dir) {
  if (!gNavOld) gNavOld = (uint16_t *)ps_malloc((size_t)466 * 466 * 2);
  uint16_t *fb = gfx->getFramebuffer();
  if (!gNavOld || !fb) return;
  memcpy(gNavOld, fb, (size_t)466 * 466 * 2);
  gNavSlideAt = millis(); gNavSliding = true;
  gNavSlideDir = (int8_t)dir; gNavFrom = (int8_t)from;
  gNavPeekDue = false; gNavPeeking = false;   // a child who swipes needs no hint
}
static void uiNavHand(int x, int y) {
  // a hand pointing the way to swipe (left), from primitives: a palm, the
  // index finger out to the left, the other fingers folded under it; white
  // with a 2 px ink rim so it reads on any scene. (x, y) is the fingertip.
  gfx->fillRoundRect(x - 2, y - 9, 40, 18, 9, UI_INK);        // index finger
  gfx->fillRoundRect(x + 22, y - 13, 34, 40, 12, UI_INK);     // palm
  gfx->fillRoundRect(x + 14, y + 7, 22, 14, 7, UI_INK);       // folded fingers
  gfx->fillRoundRect(x, y - 7, 36, 14, 7, UI_WHITE);
  gfx->fillRoundRect(x + 24, y - 11, 30, 36, 10, UI_WHITE);
  gfx->fillRoundRect(x + 16, y + 9, 18, 10, 5, UI_WHITE);
}
// Called by tpFlush() before anything reaches the panel: the slide and the
// peek move the finished frame sideways. Each move is reported to fbOp as an
// unknown writer, so every tile it touches is resent.
void uiNavCompose() {
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb) return;
  if (gGrowing) {                    // v13k: the grow / shrink (NAVSYS 4c)
    float gp = uiGrowP();
    if (gp < 1.0f && gNavOld) { uiGrowCompose(fb, gp); return; }
    gGrowing = false;
    fbOpUnknown(0, 0, 466, 466);     // the settled frame, whole
  }
  static uint16_t row[466];
  float p = uiNavSlideP();
  if (gNavSliding && p < 1.0f && gNavOld) {
    int off = (int)((1.0f - p) * 466 + 0.5f), dir = gNavSlideDir;
    fbOpUnknown(0, 0, 466, 466);
    for (int y = 0; y < 466; y++) {
      uint16_t *r = fb + y * 466;
      memcpy(row, r, sizeof row);
      // v13c: one round mask over both pages. Each page is a disc on black,
      // so sliding the two squares side by side showed their black corners
      // between them (17% of the glass mid-swipe, v13b gate). A page's
      // pixel outside its disc reads as the disc's own edge on that row, so
      // the two pages meet edge to edge and the glass never shows black.
      int dy = y - CY, c2 = NAV_PAGE_R * NAV_PAGE_R - dy * dy;
      int hw = c2 > 0 ? (int)sqrtf((float)c2) : 0;
      int xl = CX - hw, xr = CX + hw;
      if (xl < 0) xl = 0;
      if (xr > 465) xr = 465;
      for (int x = 0; x < 466; x++) {
        int sx = x + dir * off;    // the new frame comes in from the side the finger left
        if (sx >= 0 && sx < 466) {
          r[x] = row[sx < xl ? xl : sx > xr ? xr : sx];
        } else {
          int ox = sx - dir * 466;
          r[x] = gNavOld[y * 466 + (ox < xl ? xl : ox > xr ? xr : ox)];
        }
      }
    }
    return;
  }
  if (p >= 1.0f) gNavSliding = false;
  if (gNavNudging) {
    // the rows above the strip move; the strip (and its pulsing BACK) stays.
    // Outside the page disc a row shows the disc's own edge colour, as the
    // slide does, so the glass never shows black at the side it left.
    int off = uiNavNudgeOffset();
    if (!uiNavPulse()) gNavNudging = false;
    galleryDirty = true;     // one more whole frame: the grid at rest
    if (off) {
      int top = uiNavStripTop();
      fbOpUnknown(0, 0, 466, top);
      for (int y = 0; y < top; y++) {
        uint16_t *r = fb + y * 466;
        memcpy(row, r, sizeof row);
        int dy = y - CY, c2 = NAV_PAGE_R * NAV_PAGE_R - dy * dy;
        int hw = c2 > 0 ? (int)sqrtf((float)c2) : 0;
        int xl = CX - hw, xr = CX + hw;
        if (xl < 0) xl = 0;
        if (xr > 465) xr = 465;
        for (int x = 0; x < 466; x++) {
          int sx = x - off;
          r[x] = row[sx < xl ? xl : sx > xr ? xr : sx];
        }
      }
    }
  }
  if (gNavPeekDue && !gNavPeeking && uiCurrentScreen() == SCR_MAIN && !uiTileCovered()) {
    gNavPeekAt = millis(); gNavPeeking = true;
  }
  if (gNavPeeking) {
    uint32_t e = millis() - gNavPeekAt;
    if (e >= NAV_PEEK_MS || uiCurrentScreen() != SCR_MAIN) { gNavPeeking = false; gNavPeekDue = false; return; }
    float q = e / (float)NAV_PEEK_MS;
    int off = (int)(NAV_PEEK_PX * sinf(3.14159f * q) + 0.5f);
    if (off > 0) {
      fbOpUnknown(0, 0, 466, 466);
      for (int y = 0; y < 466; y++) {
        // each row moves left inside the glass, and the next screen's edge
        // (its page, behind a 2 px ink edge) fills the last `off` px before
        // the rim, so the peek is ON the round glass, not past it
        int dy = y - CY, c2 = 231 * 231 - dy * dy;
        if (c2 <= off * off) continue;
        int xr = CX + (int)sqrtf((float)c2);
        if (xr > 466) xr = 466;
        uint16_t *r = fb + y * 466;
        memmove(r, r + off, (xr - off) * 2);
        for (int x = xr - off; x < xr; x++) r[x] = x < xr - off + 2 ? UI_INK : UI_BG_DAY;
      }
    }
    // the hand draws the swipe: right to left, across the glass's right side
    uiNavHand(360 - (int)(80 * q), 230);
  }
}

// The tile axis, drawn on every screen that is on it. Five bound gestures that
// nothing on the panel mentions is precisely how Johto and Hoenn came to be
// built, reachable and completely invisible; an axis nobody can see is that
// same mistake one level up.
static bool uiTileCovered();   // defined with the nav tabs below
bool uiNavBackShown();
// the ring: a stop on the swipe axis, with nothing drawn over it
static bool uiNavRing() {
  if (uiTileIndex() < 0 || uiTileCovered()) return false;
  switch (uiCurrentScreen()) {
    case SCR_MAIN: case SCR_PLAYER: case SCR_PARTY: case SCR_EXPLORE:
    case SCR_MART: case SCR_GYMPICK: case SCR_DEXPICK:
      return true;
    default:
      return false;
  }
}
// The ring strip's name for tile t: the tile's own word, and on a screen with
// side tabs, the page ("ME 1/8").
// v13p3 (Brian, 2026-12-15: "Page only"): the bar's n/N is ALWAYS the page,
// never a count. "PARTY 3/6" and "GYMS 0/56" (v13e-v13p) read like the
// "BOX 1/3" beside them, so a kid took 3/6 for a page. The counts live on the
// screens now: the party's six circles show 3/6 (three filled, three empty)
// and the GYM button carries the badges (renderGymChoice); the Pokedex
// chooser's rows carry each region's count. A screen with one page says its
// word alone (v13p3_test section 1).
// ME's title is already the trainer's name (the rename button), so its strip
// says ME: one name per place (avatar_test counts the name once).
const char *uiNavStripName(int t) {
  if (t == uiTileIndex() && uiTabPos(nullptr, nullptr))
    return uiTabBarName(t == TILE_PLAYER ? T(S_TAB_ME) : t == TILE_COUNT - 1 ? T(S_TAB_DEX) : uiTileTabName(t));
  if (t == TILE_PLAYER) return T(S_TAB_ME);
  if (t == TILE_PET && pet.isEgg()) return T(S_EGG_HDR);   // v13f: the egg's one name
  if (t == TILE_COUNT - 1) return T(S_TAB_DEX);
  return uiTileTabName(t);
}
// v13p3 (Brian: "Hide dots on paged screens"): while the bar shows a page
// number the seven ring dots go -- two n/N-ish things in one strip read as
// one. A one-page ring screen keeps them. The draw and v13p3_test both ask.
bool uiTileDotsShown() {
  int t = uiTileIndex();
  if (t < 0 || !uiNavRing()) return false;
  return !uiTabPos(nullptr, nullptr);
}
// Where ring dot i sits (its centre), for the draw and the tests.
void uiTileDotCenter(int i, int *x, int *y) {
  *x = CX - (TILE_COUNT - 1) * NAV_DOT_PITCH / 2 + i * NAV_DOT_PITCH;
  *y = NAV_DOT_Y;
}
void uiDrawTileDots() {
  int t = uiTileIndex();
  if (t < 0) return;
  // The strip keeps its name and dots on an evolve-ready home (v13f); the
  // EVOLVE pill lives above the creature (v13g).
  if (!uiNavRing()) return;   // inside screens draw BACK in the strip instead
  // On the ink strip, as watchOS keeps its page dots legible over any page:
  // on the cream pages bare track dots measured 1.30:1 (PARTY) and on WILD's
  // scene 2.94:1. The name is cream on ink (12.7:1), the active dot cream.
  uiNavStripFill();
  {
    // v13f: the egg's strip names it too (EGG), where its title used to be. Its
    // strip starts under the region pill (y 410), so the name sits 2 px lower
    const char *here = uiNavStripName(t);
    gfx->setTextColor(UI_BG_DAY);
    gfx->setTextSize(2);
    gfx->setCursor(CX - (int)strlen(here) * 6, pet.isEgg() ? NAV_NAME_Y + 2 : NAV_NAME_Y);
    gfx->print(here);
  }
  if (!uiTileDotsShown()) return;   // v13p3: a paged screen's bar has its page instead
  const int pitch = NAV_DOT_PITCH;
  for (int i = 0; i < TILE_COUNT; i++) {
    int x, y; uiTileDotCenter(i, &x, &y);
    if (i != t) gfx->fillCircle(x, y, 3, NAV_DOT_OFF);
  }
  // the active dot glides from the tile you left to this one
  float p = uiNavSlideP();
  float at = (gNavSliding && gNavFrom >= 0) ? gNavFrom + (t - gNavFrom) * p : (float)t;
  int ax = CX - (TILE_COUNT - 1) * pitch / 2 + (int)(at * pitch + 0.5f);
  gfx->fillRoundRect(ax - 8, NAV_DOT_Y - 3, 16, 7, 3, UI_BG_DAY);
}

// The arc scrollbar, at 2-4 o'clock, replacing the dot rows the paged screens
// used to carry. A straight bar is at its thinnest exactly where a list is
// longest, and dots show position without showing extent. Both this and the
// rim drag read uiRimTarget(), so they cannot disagree about where you are.
// v13f: a screen with visible page TABS shows no scrollbar arc: the tabs are
// the pager (the box, v13e paging A). The rim DRAG stays live there as a
// shortcut through uiRimTarget(); only the drawing goes. Every other paged
// screen keeps its arc -- it has no tabs.
// v13k: ME too (NAVSYS 1 = A, the same tabs).
// v13k R1: the screens that page with the side tabs (and so draw no rim arc
// and take no rim drag). The gym ladder keeps its arc for rows 6-8 (a
// different job: its tabs move the region).
// v13k round 4 (Brian: "Redesign now"): the team picker (and the LINK one)
// and the battle bag were redesigned to fit them, and joined.
bool uiPageTabsShown() {
  switch (uiCurrentScreen()) {
    case SCR_BOX: case SCR_PLAYER: case SCR_GALLERY: case SCR_MART:
    case SCR_DEXPICK: case SCR_REGION: case SCR_PICK: return true;
    case SCR_BATTLE: return btlBagSheetUp();
    default: return false;
  }
}
bool uiRimBarShown() { return !uiPageTabsShown() && uiRimPages() >= 2; }
void uiDrawRimBar() {
  if (!uiRimBarShown()) return;
  uint8_t n = uiRimPages();
  if (n < 2) return;
  uint8_t p = uiRimPage();
  if (p >= n) p = n - 1;
  int span = RIM_BAR_A1 - RIM_BAR_A0;
  int thumb = span / n;
  if (thumb < 9) thumb = 9;
  int a0 = RIM_BAR_A0 + (span - thumb) * (int)p / (int)(n - 1);
  // Every other paged screen (GYM, GALLERY, BOX, BAG, PLAYER) keeps the
  // existing day-only UI_TRACK/uiChromeInk() bar -- untouched here on purpose.
  // The Mart is the one screen whose rim bar sits directly on the night scene
  // rather than assuming day, so it is the one that actually needs the
  // palette's UI_SCROLL_DAY/NIGHT pair -- already contrast-tested in
  // palette_test for exactly this track/thumb pairing, just never wired up.
  uint16_t track = UI_TRACK, thumbInk = uiChromeInk();
  if (uiCurrentScreen() == SCR_MART) {
    track = gNight ? UI_SCROLL_NIGHT : UI_SCROLL_DAY;
    thumbInk = gNight ? UI_INK_NIGHT : UI_INK;
  }
  uiArc(CX, CY, RIM_BAR_R, RIM_BAR_A0, RIM_BAR_A1, 7, track);
  uiArc(CX, CY, RIM_BAR_R, a0, a0 + thumb, 7, thumbInk);
}

// Called by every renderer that is on the axis or pages, immediately before it
// flushes. One call, so a screen either has the chrome or visibly does not.
void uiDrawNav();
void uiChrome() {
  if (uiConfirmUp()) return;   // a dialog owns the screen; nothing is drawn over it
  uiDrawTileDots();
  uiDrawRimBar();
  uiDrawNav();
}

// ---------- visible navigation (v11, nav B since v13e) ----------
//
// v11 gave every gesture a visible TAP TWIN: side tabs at 9 and 3 o'clock for
// the horizontal swipe, and the BACK pill at 6 for the swipe down. Nav B
// (v13e, Brian's pick) dropped the side tabs: the ring screens show their
// place on the dots in the bottom strip and are swiped, and the strip on an
// inside screen IS the BACK twin. It is drawn by uiChrome() and answered by
// uiNavTap() at the very top of onTap(); both ask uiNavBackShown(), and the
// tap calls onSwipeV() itself, so it does exactly what the swipe does.
//
// BACK is the ONLY tap that exits. A tap that misses every control
// does nothing (it used to back out of the player card, the gym ladder, the
// Mart, the pet card and the pickers -- a fumbled badge threw you out).

// The short name each tile goes by (the ring strip's word). Five characters at
// most, as when it sat on a side tab (i18n_test holds that).
static const uint16_t TILE_TAB_NAME[TILE_COUNT] = {
  S_TAB_ME, S_TAB_PARTY, S_TAB_HOME, S_TAB_WILD, S_TAB_SHOP, S_TAB_GYM, S_TAB_DEX,
};
// The player's tile is titled with the trainer's name, so its name is that
// name: the first five letters, or four and a dot when it is longer.
#define NAV_TAB_CHARS 5
const char *uiTileTabName(int i) {
  if (i == TILE_PLAYER) {
    static char nm[NAV_TAB_CHARS + 1];
    size_t n = strlen(pet.trainerName);
    if (n == 0) return T(S_TAB_ME);
    if (n <= NAV_TAB_CHARS) snprintf(nm, sizeof nm, "%s", pet.trainerName);
    else snprintf(nm, sizeof nm, "%.*s.", NAV_TAB_CHARS - 1, pet.trainerName);
    return nm;
  }
  return (i >= 0 && i < TILE_COUNT) ? T((StrId)TILE_TAB_NAME[i]) : "";
}
// The side-tab SHAPE (v11), kept for the box's page tabs (v13e): the drawn
// tab inside its hit rect.
void uiNavTabDrawnRect(int dir, int *x, int *y, int *w, int *h) {
  *x = dir < 0 ? NAV_TAB_DX : 466 - NAV_TAB_DX - NAV_TAB_DW;
  *y = NAV_TAB_DY; *w = NAV_TAB_DW; *h = NAV_TAB_DH;
}

// Something drawn OVER a tile -- a sheet, a dialog, a tray -- owns the screen
// while it is up; the axis is underneath it and its tabs are not live.
static bool uiTileCovered() {
  return partyDetail || partyPick || galleryDetail || martConfirmItem || releaseConfirm ||
         pet.ceremony || choiceKind || feedMenuUntil || menuOpen;
}

// The screens a BACK pill takes you out of. Stated as what is ALLOWED, never as
// a list of exclusions (CLAUDE.md trap 1): a screen added later has no pill until
// somebody decides it should. The pet tile is home; a fight, the keyboard and the
// learn-a-move prompt must be answered; a minigame has its own DONE chip; the
// first-boot choosers have nowhere to go back to.
// A yes/no dialog is up: it is modal, and its buttons (y 318..412) reach into
// the BACK pill's hit rect, so the pill and the rest of the chrome step aside.
bool uiConfirmUp() {
  return martConfirmItem || releaseConfirm || choiceKind || lanQuitConfirm;
}

bool uiNavBackShown() {
  if (pet.awaitingStarter() || uiConfirmUp()) return false;
  if (uiNavRing()) return false;   // a ring screen has its name and dots instead
  if (partyPick && !partyDetail) return false;   // its red LET GO button is the way out
  switch (uiCurrentScreen()) {
    case SCR_PLAYER: case SCR_AVPICK: case SCR_PARTY: case SCR_BOX:
    case SCR_EXPLORE: case SCR_MART: case SCR_GYMPICK: case SCR_GYM:
    case SCR_DEXPICK: case SCR_GALLERY: case SCR_CARD: case SCR_MOVEPICK:
    case SCR_BAGSCR: case SCR_CLOCK: case SCR_PICK: case SCR_LAN:
    case SCR_MENU: case SCR_TRAIN:
    case SCR_WIN:     // v13k (R5): the result's strip, BACK + where it goes
      return true;
    default:
      return false;
  }
}

// The side tab's HIT rect -- since v13e the box's page tabs: 100 x 110 at the
// rim (x 0..99 / 366..465, y 174..283), the size the signed-off mock gave it,
// clear of the slot discs (the ring's left column starts at x 101).
#define PAGE_TAB_W 100
#define PAGE_TAB_H 110
int uiPageTabHitH() { return PAGE_TAB_H; }
void uiNavTabRect(int dir, int *x, int *y, int *w, int *h) {
  *x = dir < 0 ? 0 : 466 - PAGE_TAB_W; *y = CY - PAGE_TAB_H / 2 + 1; *w = PAGE_TAB_W; *h = PAGE_TAB_H;
}
void uiNavBackRect(int *x, int *y, int *w, int *h) {
  *x = NAV_BACK_X; *y = NAV_BACK_Y; *w = NAV_BACK_W; *h = NAV_BACK_H;
}
static bool uiInRect(int16_t px, int16_t py, int x, int y, int w, int h) {
  return px >= x && px < x + w && py >= y && py < y + h;
}
// I2 (v13e): BACK is the whole strip -- every point of it on the glass -- plus
// the old finger column above its middle (x 167..299 from y 372), so the
// target stays >= 94 px tall where the glass leaves the strip only 60.
bool uiNavStripAt(int16_t x, int16_t y) {
  if (y < uiNavStripTop() || y > 465) return false;
  int dx = x - CX, dy = y - CY;
  return dx * dx + dy * dy <= 233 * 233;
}
bool uiNavBackAt(int16_t x, int16_t y) {
  int rx, ry, rw, rh;
  uiNavBackRect(&rx, &ry, &rw, &rh);
  return uiNavBackShown() && (uiInRect(x, y, rx, ry, rw, rh) || uiNavStripAt(x, y));
}

// The tap twin: BACK is a swipe down.
bool uiNavTap(int16_t x, int16_t y) {
  if (uiNavBackAt(x, y)) { onSwipeV(1); return true; }
  return false;
}

// Where back is refused (a fight, the keyboard, the learn prompt) the swipe is
// answered with SFX_NOPE and this hint, not with silence.
uint32_t gNavHintUntil = 0;
// The toast sits at y 404..436, exactly where an exit pill lives, so it is
// never drawn over one: not on the keyboard (its exit is visible there,
// so "finish here first" would be false), not under the battle sub-menus' BACK,
// not over the generic BACK pill if the hint outlives the fight or prompt.
static bool uiNavHintCoversExit() {
  if (kbOpen) return true;
  if (battleOpen && btlMenu != 0) return true;
  if (uiNavBackShown()) return true;
  return false;
}
void uiNavBlocked() {
  if (!uiNavHintCoversExit()) gNavHintUntil = millis() + NAV_HINT_MS;
  uiDeny();
}
bool uiNavHintShowing() { return gNavHintUntil && millis() < gNavHintUntil && !uiNavHintCoversExit(); }
void uiDrawNavHint() {
  if (!uiNavHintShowing()) { if (!(gNavHintUntil && millis() < gNavHintUntil)) gNavHintUntil = 0; return; }
  const char *s = T(S_NAV_BLOCKED);
  int w = (int)strlen(s) * 12 + 28;
  gfx->fillRoundRect(CX - w / 2, 404, w, 32, 16, UI_INK);
  gfx->setTextColor(UI_WHITE);
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(s) * 6, 412);
  gfx->print(s);
}

// v13f: the white BACK pill is gone from the firmware -- the battle's move,
// switch and bag screens were its last callers and now draw the I2 strip
// (drawBtlBack). The minigames' DONE chip below is its own control.

// The minigames' way out. v11 made it a visible DONE chip at 12 o'clock,
// drawn 96 x 28 -- under half of BACK's 124 x 44, so it looked too small to
// tap even though its hit area was finger-sized. v13d (D4): it IS the BACK
// pill now, in BACK's place at 6 o'clock with BACK's hit rect (uiNavBackRect),
// saying DONE. Leaving keeps what was earned, exactly as before. Callers test
// their own target (the ball, the reaction dot) FIRST.
void uiDoneChipRect(int *x, int *y, int *w, int *h) { uiNavBackRect(x, y, w, h); }
bool uiDoneChipAt(int16_t x, int16_t y) {
  int rx, ry, rw, rh;
  uiDoneChipRect(&rx, &ry, &rw, &rh);
  return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}
void uiDrawDoneChip() {
  // the standard pill (uiDrawBackPillAt's plate and 2 px rim), label only
  int x = CX - NAV_BACK_DW / 2, dy = NAV_BACK_DY;
  gfx->fillRoundRect(x, dy, NAV_BACK_DW, NAV_BACK_DH, NAV_BACK_DH / 2, UI_BG_DAY);
  gfx->drawRoundRect(x, dy, NAV_BACK_DW, NAV_BACK_DH, NAV_BACK_DH / 2, UI_INK);
  gfx->drawRoundRect(x + 1, dy + 1, NAV_BACK_DW - 2, NAV_BACK_DH - 2, NAV_BACK_DH / 2 - 1, UI_INK);
  const char *s = T(S_DONE);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(s) * 6, dy + NAV_BACK_DH / 2 - 7);
  gfx->print(s);
}

// The start-of-game picture hint (v13d, D4): for the first GAME_HINT_MS a
// hand taps the target, so a child who cannot read "HIT FAST!" still knows
// what to do. No words. A white hand with an ink rim, its fingertip on
// (tx, ty), pressing every 500 ms with a ring where it presses.
#define GAME_HINT_MS 2000
bool uiGameHintOn(uint32_t until, uint32_t dur) {
  if (!until) return false;
  return (uint32_t)(millis() - (until - dur)) < GAME_HINT_MS;
}
void drawTapHint(int tx, int ty) {
  bool down = (millis() / 500) % 2 == 1;
  int y = ty + (down ? 0 : 8);
  if (down) {
    gfx->drawCircle(tx, ty, 16, UI_WHITE);
    gfx->drawCircle(tx, ty, 17, UI_WHITE);
    gfx->drawCircle(tx, ty, 18, UI_INK);
  }
  // ink first, 2 px proud of every white part, so the rim reads on any arena
  gfx->fillRoundRect(tx - 8, y - 2, 16, 40, 8, UI_INK);         // index finger
  gfx->fillRoundRect(tx - 10, y + 22, 46, 40, 12, UI_INK);      // palm and fist
  gfx->fillRoundRect(tx - 22, y + 30, 18, 14, 7, UI_INK);       // thumb
  gfx->fillRoundRect(tx - 6, y, 12, 36, 6, UI_WHITE);
  gfx->fillRoundRect(tx - 8, y + 24, 42, 36, 10, UI_WHITE);
  gfx->fillRoundRect(tx - 20, y + 32, 14, 10, 5, UI_WHITE);
  for (int k = 0; k < 2; k++)                                     // curled fingers
    gfx->drawFastVLine(tx + 8 + k * 11, y + 28, 12, UI_INK);
}

// I2 (v13e): an inside screen's way out is the ring's own strip, saying
// "v BACK" and, under it in the dimmer track colour, the ring screen you land
// back on. Parent = the ring stop this screen hangs off (one table: the tile
// axis), HOME for what opens from the pet (card, bag, clock, menu, training).
// The ring stop's plain word (ME, not the trainer's name the ME tab carries).
static const char *uiNavTileWord(int t) { return t == TILE_PLAYER ? T(S_TAB_ME) : uiTileTabName(t); }
const char *uiNavParentName() {
  if (kbOpen) return uiNavTileWord(kbTarget == KB_TRAINER ? TILE_PLAYER : TILE_PET);
  switch (uiCurrentScreen()) {
    case SCR_AVPICK: return uiNavTileWord(TILE_PLAYER);
    // box paging A: the strip says which page of the box this is. v13p: every
    // inside screen with side tabs does the same -- its own word and the page
    // (uiTabBarName), where its parent's name was: BOX 1/3, DEX 1/18,
    // GYMS 1/7, TEAM 1/2 (the team and LINK pickers), BAG 1/2. v13p2: the
    // pickers' word is TEAM, never PARTY -- a bar word is never another ring
    // screen's name (v13p2_test section A).
    case SCR_BOX: return uiTabBarName(T(S_BOX_BTN));
    // v13p2 (gate N1): a creature's card over the grid has no pages, so its
    // bar says DEX alone (it said the grid's DEX 17/18). v13p3: uiTabPos says
    // so itself (uiPageTabsShown), so the card needs no case of its own here.
    case SCR_GALLERY: if (uiTabPos(nullptr, nullptr)) return uiTabBarName(T(S_TAB_DEX));
      if (galleryDetail) return T(S_TAB_DEX);
      break;
    case SCR_GYM: if (uiTabPos(nullptr, nullptr)) return uiTabBarName(uiNavTileWord(TILE_COUNT - 2)); break;
    case SCR_PICK: case SCR_LAN:
      if (uiTabPos(nullptr, nullptr)) return uiTabBarName(T(S_PICK_TEAM));
      return uiNavTileWord(TILE_COUNT - 2);
    case SCR_BATTLE:   // v13f: the move, switch and bag screens go back to the battle menu
      if (uiTabPos(nullptr, nullptr)) return uiTabBarName(T(S_BAG));   // v13p: the bag's page
      return T(S_BATTLE);
    case SCR_WIN:    // v13k (R5): where OK goes -- the ladder for a gym win, WILD for a wild one
      if (btlLink) break;
      for (int i = 0; i < TILE_COUNT; i++)
        if (TILE[i].scr == (btlResKind == RES_GYM ? SCR_GYM : SCR_EXPLORE)) return uiNavTileWord(i);
      break;
    default: break;
  }
  int t = uiTileIndex();
  return uiNavTileWord(t >= 0 ? t : TILE_PET);
}
#define NAV_BACK_LINE_Y NAV_NAME_Y      // "v BACK", size 2
#define NAV_PARENT_Y 436                // the parent's name, size 2
// The label's pill: where the pulse draws its inverted plate.
void uiNavBackLabelRect(int *x, int *y, int *w, int *h) {
  int top = uiNavStripTop();
  *w = NAV_BACK_DW; *h = 26; *x = CX - NAV_BACK_DW / 2; *y = top + (NAV_BACK_LINE_Y - NAV_STRIP_Y) - 6;
}
void uiDrawInsideStrip() {
  uiNavStripFill();
  int top = uiNavStripTop(), ly = top + (NAV_BACK_LINE_Y - NAV_STRIP_Y);
  bool pulse = uiNavPulse();
  uint16_t fg = pulse ? UI_INK : UI_BG_DAY;
  if (pulse) {
    int x, y, w, h; uiNavBackLabelRect(&x, &y, &w, &h);
    gfx->fillRoundRect(x, y, w, h, h / 2, UI_BG_DAY);
  }
  const char *s = T(S_NAV_BACK);
  int tw = (int)strlen(s) * 12;
  int cx0 = CX - (tw + 22) / 2, cy0 = ly + 7;
  gfx->fillTriangle(cx0, cy0 - 5, cx0 + 14, cy0 - 5, cx0 + 7, cy0 + 5, fg);
  gfx->setTextColor(fg);
  gfx->setTextSize(2);
  gfx->setCursor(cx0 + 22, ly);
  gfx->print(s);
  const char *pn = uiNavParentName();
  gfx->setTextColor(UI_TRACK);
  gfx->setCursor(CX - (int)strlen(pn) * 6, top + (NAV_PARENT_Y - NAV_STRIP_Y));
  gfx->print(pn);
}
void uiDrawBarHintToast() {
  if (!uiBarHintShowing()) return;
  uint32_t e = millis() - gBarHintAt;
  int bx, by, bw, bh; uiBarHintRect(&bx, &by, &bw, &bh);
  int travel = BAR_HINT_GAP + BAR_HINT_H, dy = 0;
  if (e < BAR_HINT_IN_MS) { float q = 1.0f - e / (float)BAR_HINT_IN_MS; dy = (int)(travel * q * q + 0.5f); }
  else if (e > BAR_HINT_MS - BAR_HINT_OUT_MS) { float q = (e - (BAR_HINT_MS - BAR_HINT_OUT_MS)) / (float)BAR_HINT_OUT_MS; dy = (int)(travel * q * q + 0.5f); }
  // uiDrawNavHint's toast: ink, round ends, white size-2 type. Drawn BEFORE
  // the strip, so while it rises out of / sinks into the bar the bar covers it.
  const char *s = T(S_NAV_USE_BAR);
  gfx->fillRoundRect(bx, by + dy, bw, bh, bh / 2, UI_INK);
  gfx->setTextColor(UI_WHITE);
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(s) * 6, by + dy + (bh - 14) / 2);
  gfx->print(s);
}
// The hand, after the strip, only while the toast is at rest: its fingertip
// on the right end of BACK's label, pressing every 500 ms.
void uiDrawBarHintHand() {
  if (!uiBarHintShowing()) return;
  uint32_t e = millis() - gBarHintAt;
  if (e < BAR_HINT_IN_MS || e > BAR_HINT_MS - BAR_HINT_OUT_MS) return;
  int x, y, w, h; uiNavBackLabelRect(&x, &y, &w, &h);
  drawTapHintDown(x + w - 14, y + h / 2, ((e - BAR_HINT_IN_MS) / 500) % 2 == 1);
}
void uiBarHintHandTip(int *x, int *y) {
  int lx, ly, lw, lh; uiNavBackLabelRect(&lx, &ly, &lw, &lh);
  *x = lx + lw - 14; *y = ly + lh / 2;
}
void uiDrawNav() {
  if (uiNavBackShown()) { uiDrawBarHintToast(); uiDrawInsideStrip(); uiDrawBarHintHand(); }
  uiDrawNavHint();
}

uint8_t currentExploreRegion() {
  if (exploreRegion < REGION_COUNT && regionAvailable(exploreRegion)) return exploreRegion;
  uint8_t base = pet.region % REGION_COUNT;
  exploreRegion = regionAvailable(base) ? base : nextAvailableRegion(base);
  return exploreRegion;
}

// The region tabs: -1 / +1 (the R1 side tabs' hit rects), else 0.
int8_t exploreRegionHit(int16_t x, int16_t y) { return (int8_t)uiPageTabAt(x, y); }
// Where the explore region sits among the PLAYABLE ones (the ones the tabs step
// through, exploreStepRegion's own walk): 0-based position, and how many.
void exploreRegionPos(uint8_t region, int *pos, int *n) {
  int k = 0, at = 0;
  for (uint8_t r = 0; r < REGION_COUNT; r++) {
    if (!regionAvailable(r)) continue;
    if (r == region) at = k;
    k++;
  }
  *pos = at; *n = k ? k : 1;
}
// A battle cell's rectangle (0 EASY, 1 HARD) -- the battle menu's top row
// geometry, at WILD_CELL_Y.
void wildCellRect(int i, int *x, int *y, int *w, int *h) {
  *w = BTLM_TOP_W; *h = BTLM_H; *y = WILD_CELL_Y;
  *x = i ? CX + BTLM_GAP / 2 : CX - BTLM_GAP / 2 - BTLM_TOP_W;
}
// Which cell a tap is on: 0 EASY, 1 HARD, -1 none. The hit areas tile the band
// y 198..305 from the left cell's outer edge to the right one's, split at the
// gap's middle, so each is 186+ x 108 and nothing below the cells answers.
int wildCellAt(int16_t x, int16_t y) {
  if (y < WILD_CELL_HIT_Y0 || y > WILD_CELL_HIT_Y1) return -1;
  if (uiPageTabAt(x, y)) return -1;   // v13k: the tabs' corner answers the tab, never both
  int x0, yy, w, h; wildCellRect(0, &x0, &yy, &w, &h);
  if (x < x0 || x > CX + (CX - x0)) return -1;
  return x < CX ? 0 : 1;
}
// A five-point star, yellow with an ink outline (the HARD cell shows three).
static void wildStar(int cx, int cy, int r) {
  int px[10], py[10];
  for (int k = 0; k < 10; k++) {
    float a = k * 3.14159265f / 5 - 3.14159265f / 2;
    float rr = (k % 2) ? r * 0.45f : (float)r;
    px[k] = cx + (int)lroundf(cosf(a) * rr); py[k] = cy + (int)lroundf(sinf(a) * rr);
  }
  for (int k = 0; k < 10; k++) gfx->fillTriangle(cx, cy, px[k], py[k], px[(k + 1) % 10], py[(k + 1) % 10], C565(0xFF, 0xD8, 0x40));
  for (int k = 0; k < 10; k++) gfx->drawLine(px[k], py[k], px[(k + 1) % 10], py[(k + 1) % 10], UI_INK);
}

void exploreStepRegion(int8_t step) {
  int region = currentExploreRegion();
  for (uint8_t i = 0; i < REGION_COUNT; i++) {
    region += step < 0 ? -1 : 1;
    if (region < 0) region = REGION_COUNT - 1;
    else if (region >= REGION_COUNT) region = 0;
    if (regionAvailable((uint8_t)region)) {
      exploreRegion = (uint8_t)region;
      return;
    }
  }
}

void renderExplore() {
  int h = sceneHour();
  gNight = pet.sleeping || h < 6 || h >= 20;
  drawScene(pet.isEgg() ? 0 : DEX_TBL[pet.speciesId].biome, millis(), gNight);

  // the region's three starters, standing on the scene
  uint8_t rg = currentExploreRegion();
  for (int k = 0; k < STARTER_SHOWN; k++) {
    int16_t d = starterOf(rg, (uint8_t)k);
    const uint8_t *th = (d > 0 && d <= DEX_COUNT) ? thumbs.get(d) : nullptr;
    // the dex grid's cell: long side up to 72 px, feet on a common line, so
    // the three read as creatures standing in the scene and not as icons
    if (th) drawThumbCell(th, CX + (k - 1) * WILD_STARTER_PITCH - WILD_STARTER_W / 2,
                          WILD_STARTER_CY - WILD_STARTER_H / 2, WILD_STARTER_W, WILD_STARTER_H, 0 /* DEXC_COLOUR */);
  }
  // the region between the tabs: the Pokedex chooser's own cell
  {
    char sub[16];
    snprintf(sub, sizeof(sub), "%u/%u", (unsigned)regionDexRegistered(rg), (unsigned)regionDexSize(rg));
    drawRegionCell(WILD_REGION_Y, REGIONS[rg].name, sub, true);
  }
  // R1: the side tabs (v13p: arrows; the strip says WILD n/N)
  uiDrawRimPageTabs();
  // the two battle cells: each one starts the fight
  bool live = !pet.isEgg() && pet.ceremony == CER_NONE;
  for (int i = 0; i < 2; i++) {
    int x, y, w, hh; wildCellRect(i, &x, &y, &w, &hh);
    uint16_t fill = live ? BTLM_FILL[i ? 0 : 2] : UI_TRACK, edge = live ? UI_INK : UI_INK_SOFT;
    gfx->fillRoundRect(x, y, w, hh, 16, fill);
    gfx->drawRoundRect(x, y, w, hh, 16, edge);
    gfx->drawRoundRect(x + 1, y + 1, w - 2, hh - 2, 15, edge);
    const int stack = BTLM_ICON + 8 + 14, top = y + (hh - stack) / 2, icy = top + BTLM_ICON / 2;
    if (i == 0) wildStar(x + w / 2, icy, 13);
    else { wildStar(x + w / 2 - 15, icy + 5, 10); wildStar(x + w / 2 + 15, icy + 5, 10); wildStar(x + w / 2, icy - 6, 10); }
    const char *word = T(i ? S_HARD : S_EASY);
    int tw = (int)strlen(word) * 12 - 1;
    gfx->setTextColor(live ? UI_INK : UI_DISABLED_TEXT);
    btlPrintBold(x + (w - tw) / 2, top + BTLM_ICON + 8, 2, word);
  }
  uiChrome();
  gfx->flush();
}

static void crumbDrop() {
  gCrumbMagic = CRUMB_MAGIC;
  gCrumbScreen = uiCurrentScreen();
  gCrumbHeap = ESP.getFreeHeap();
}

static const char *resetReasonName(int r) {
  switch (r) {
    case ESP_RST_POWERON:  return "power on";
    case ESP_RST_EXT:      return "reset pin";
    case ESP_RST_SW:       return "software (our own restart)";
    case ESP_RST_PANIC:    return "PANIC -- a crash";
    case ESP_RST_INT_WDT:  return "INTERRUPT WATCHDOG";
    case ESP_RST_TASK_WDT: return "TASK WATCHDOG -- something blocked too long";
    case ESP_RST_WDT:      return "watchdog";
    case ESP_RST_BROWNOUT: return "BROWNOUT -- the supply sagged";
    case ESP_RST_DEEPSLEEP: return "deep sleep";
    default: return "unknown";
  }
}

// Printed once at boot. On a clean start it is one line; after a crash it says
// which screen was up and how much heap was left, which is the whole point.
void bootReport() {
  int r = (int)esp_reset_reason();
  bool bad = (r == ESP_RST_PANIC || r == ESP_RST_INT_WDT ||
              r == ESP_RST_TASK_WDT || r == ESP_RST_WDT || r == ESP_RST_BROWNOUT);
  Serial.printf("boot: reset=%s heap=%u psram=%u\n", resetReasonName(r),
                (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getFreePsram());
  if (bad && gCrumbMagic == CRUMB_MAGIC) {
    Serial.printf("CRASH: it died on the '%s' screen with heap=%u\n",
                  gCrumbScreen < SCR_COUNT ? SCREEN_NAME[gCrumbScreen] : "?",
                  (unsigned)gCrumbHeap);
  } else if (bad) {
    Serial.println("CRASH: no breadcrumb (RTC memory was lost too)");
  }
  gCrumbMagic = 0;   // one report per crash, not on every later boot
}

void render() {
  crumbDrop();   // so a crash can name the screen it happened on
  gHomeShown = -1;      // set again by drawSceneT() on the screens that have a sky
  gPlates = false;
  if (pet.awaitingStarter()) {  // primera partida: region y luego inicial
    if (!starterRegionDone) renderRegionPick(RPICK_FOR_START);
    else renderStarterSelect();
    return;
  }
  if (galleryOpen) {
    if (galleryPick) { renderRegionPick(RPICK_FOR_DEX); return; }
    renderGallery();
    return;
  }
  if (movePickOpen) {
    renderMovePick();
    return;
  }
  if (partyOpen) {
    if (boxOpen) {
      if (boxDetail) renderBoxDetail();
      else renderBox();
    } else if (partyDetail) renderPartyDetail();
    else renderParty();
    return;
  }
  if (gameOpen) {
    renderGame();
    return;
  }
  if (bagOpen) {
    renderBag();
    return;
  }
  if (sackOpen) {
    renderSack();
    return;
  }
  if (spdOpen) {
    renderSpeed();
    return;
  }
  if (trainOpen) {
    renderTrain();
    return;
  }
  if (kbOpen) {
    renderKeyboard();
    return;
  }
  if (clockOpen) {
    renderClock();
    return;
  }
  if (battleOpen) {
    btlLinkPoll();
    renderBattle();
    return;
  }
  if (pickOpen) {
    renderPick();
    return;
  }
  if (lanOpen) {
    renderLan();
    return;
  }
  if (exploreOpen) {
    renderExplore();
    return;
  }
  if (martOpen) {
    renderMart();
    return;
  }
  if (gymOpen) {
    if (gymPick) renderGymChoice();   // v13k: GYM / LINK (NAVSYS 4c)
    else renderGyms();
    return;
  }
  if (playerOpen) {
    if (avatarPickOpen) renderAvatarPick();
    else renderPlayer();
    return;
  }
  if (pet.hasLearnOffer()) {
    renderLearn();
    return;
  }
  if (cardOpen) {
    renderCard();
    return;
  }
  int h = sceneHour();
  gNight = pet.sleeping || h < 6 || h >= 20;
  // drawScene cubre los 466x466 completos: sin fillScreen(NEGRO) previo para
  // que un flush DMA solapado nunca capture negro a medias (anti-parpadeo)
  char name[28];
  mainTitle(name, sizeof(name));
  // the egg and creature paths paint the whole bottom panel below; the ceremony
  // path does not, so it keeps the ground colour
  drawSceneG(pet.isEgg() ? 0 : DEX_TBL[pet.speciesId].biome, millis(), gNight, (int)strlen(name), pet.ceremony != 0);

  if (pet.ceremony) {
    const DexEntry &d = DEX_TBL[pet.speciesId];
    const char *msg = (pet.ceremony == CER_FAREWELL) ? T(S_FAREWELL)
                      : (pet.ceremony == CER_RUNAWAY) ? T(S_RUNAWAY)
                                                      : T(S_GOODBYE);
    drawHeader(d.name, d.accent, msg);
    drawCeremony();
    gfx->flush();
    return;
  }

  if (pet.isEgg()) {
    drawHeader("", inkColor(), eggMsg());   // v13f: no "EGG" up here; the strip names it
    // v12: 8x, like the creature it hatches into -- the egg's rows 6..28 stand
    // on the ground line, 184 px tall (it was 5x, about 115 px)
    int s = EGG_S, x = CX - 16 * s, y = PET_GROUND - 29 * s;
    uiGroundShadow(CX, PET_GROUND, 8 * s + 12, PET_LANE_L, PET_LANE_R);
    drawMap(SPR_EGG, SPRITE_H, x, y, s, false);
    gPetBox.x = x + 8 * s; gPetBox.y = y + 6 * s; gPetBox.w = 17 * s; gPetBox.h = 23 * s;
    if (pet.eggCracks() >= 1)
      for (auto &c : CRACK1) gfx->fillRect(x + c[0] * s, y + c[1] * s, s, s, INK_K);
    if (pet.eggCracks() >= 2)
      for (auto &c : CRACK2) gfx->fillRect(x + c[0] * s, y + c[1] * s, s, s, INK_K);
    if (pet.eggRarity() >= R_RARO) {
      const char *rar = (pet.eggRarity() == R_LEGENDARIO) ? T(S_EGG_LEGEND) : T(S_EGG_RARE);
      gfx->setTextColor(pet.eggRarity() == R_LEGENDARIO ? UI_BAR_WARN : 0x4C98);
      gfx->setTextSize(2);
      gfx->setCursor(CX - strlen(rar) * 6, 316);
      gfx->print(rar);
    }
    bool dayNight = gNight;
    gNight = uiHomeTrayDark();     // one dark tray (see uiHomeTrayDark)
    gfx->fillRect(0, 312, 466, 154, gNight ? UI_BG_NIGHT : UI_BG_DAY);
    drawDexCount(CX - uiDexCountW() / 2, 318, inkColor());   // the ball and n/N (M2)

    // Which generation this egg comes from. It lives HERE rather than in the
    // settings screen because this is the only moment it does anything: the
    // species is decided when the egg appears, so choosing the region is
    // something you do to the egg in front of you.
    drawEggRegion();
    gNight = dayNight;
  } else {
    const DexEntry &d = DEX_TBL[pet.speciesId];
    gHeaderMenuGlyph = true;
    // over a painted scene the title is in ink, on its plate: a species
    // accent colour has no contrast guarantee against a plate either
    uint16_t titleInk = (gNight || gPlates) ? inkColor() : d.accent;
    // the status line stands down for a celebration, the creature talking
    // (v13h) and the EVOLVE pill (v13g), which all take its band
    drawHeader(name, titleInk, (celebrating() || uiSaying() || uiEvolvePillUp() || lifeDreaming()) ? "" : statusMsg());
    gHeaderMenuGlyph = false;
    // the creature talking wins the band for its 2.5 s; a medal waits under it
    if (uiSaying()) drawSay(); else drawCelebration();
    drawStreakBadge();
    // v13l: a visitor stands BEHIND the creature -- it is further away, and the
    // largest creatures (a 6x CHARIZARD) cannot step far enough left to clear it
    if (!pet.isEgg() && pet.ceremony == CER_NONE && !pet.evolving()) lifeDrawVisitor(millis());
    drawPet();
    if (pet.evolving()) {
      // The rays are drawn over the whole sky, and struck straight through
      // "Evolving!". Clear a band behind the status line and put the title
      // back on top of them.
      const char *msg = statusMsg();
      int w = (int)strlen(msg) * 12 + 24;
      gfx->fillRoundRect(CX - w / 2, CELEB_Y, w, CELEB_H, CELEB_H / 2, gNight ? UI_BG_NIGHT : UI_BG_DAY);
      gfx->setTextColor(inkColor());
      gfx->setTextSize(2);
      gfx->setCursor(CX - (int)strlen(msg) * 6, 90);
      gfx->print(msg);
      drawHeaderTitle(name, titleInk);
    }
    drawBath();
    drawPoops();
    lifeDrawHome(millis());   // v13l: visitor, gift, confetti, shimmer, the one bubble
    // panel inferior: base limpia para barras y botones sobre el paisaje
    bool dayNight = gNight;
    gNight = uiHomeTrayDark();     // one dark tray (see uiHomeTrayDark)
    gfx->fillRect(0, 312, 466, 154, gNight ? UI_BG_NIGHT : UI_BG_DAY);
    drawBars();
    drawButtons();
    if (pet.wantEvolveButton()) {}                         // (EVOLVE: above the creature, below)
    else if (pet.canRunawayNow()) drawRunawayButton();     // CTA sombrio: escapada (abandono)
    else if (pet.wantFarewellButton()) drawFarewellButton();  // CTA dorado: despedida
    gNight = dayNight;
    // v13g: last, over the sky and anything the creature put there (bath, heart)
    if (uiEvolvePillUp()) drawEvolveButton();               // CTA verde: evolucionar
  }

  if (pet.sleeping || pet.drowsy()) {   // v13h: the sleepy beat wears the same "Zz"
    uiPlateText(320, 130, 2, 3, UI_INK_NIGHT);
    gfx->setTextColor(UI_INK_NIGHT);
    gfx->setTextSize(3);
    gfx->setCursor(320, 130);
    gfx->print("Zz");
  }

  // the food choice draws in the care row itself (drawButtons); it only
  // times out here
  if (feedMenuUntil && millis() > feedMenuUntil) feedMenuUntil = 0;

  // letting the live pet go: opened from the menu's RELEASE row
  if (releaseConfirm && releaseLive) drawReleaseDialog(DEX_TBL[pet.speciesId].name);

  // dialogo de decision (evolucionar/mantener, despedirse/quedaros)
  if (choiceKind) {
    if (millis() > choiceUntil) choiceKind = 0;
    else drawChoiceDialog();
  }

  // "<name> joined the party!" after a farewell or release
  if (partyBannerUntil) {
    if (millis() > partyBannerUntil) {
      partyBannerUntil = 0;
    } else {
      char b[40];
      snprintf(b, sizeof(b), T(S_PARTY_JOINED), partyBannerName);
      gfx->fillRoundRect(53, 176, 360, 74, 16, UI_BAR_OK);
      gfx->drawRoundRect(53, 176, 360, 74, 16, UI_INK);
      gfx->setTextColor(UI_INK);
      gfx->setTextSize(2);
      gfx->setCursor(CX - (int)strlen(b) * 6, 206);
      gfx->print(b);
    }
  }

  uiChrome();
  if (menuOpen) drawMenu();

  uint32_t tf = micros();
  gfx->flush();
  gPhFrame.flush = micros() - tf;
}

// ---------- minijuego: toques con la pokeball ----------

void startGame() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony) return;
  gameOpen = true;
  gameOverUntil = 0;
  gameUntil = millis() + GAME_MS;
  gameScore = 0;
  gameMisses = 0;
  gameNewHi = false;
  hitTime = 0;
  gamePetX = 233;
  respawnBall();
}

void respawnBall() {
  ballX = 150 + random(166);
  ballY = 96;
  float sp = 1.6f + gameScore * 0.05f;  // mas viva segun avanzas
  if (sp > 4.0f) sp = 4.0f;
  ballVX = random(2) ? sp : -sp;
  ballVY = 0;
}

// Leaving a minigame early banks what was actually earned rather than voiding
// it. Quitting used to forfeit everything, which mattered little when the ball
// game trained a stat you could grind back -- but it is now purely about
// happiness, and a pet that just played should be happier for it. The
// gameOver/over guards stop a swipe during the results screen paying twice.
void leaveGame() {
  if (!gameOverUntil) pet.playResult(gameScore);
  gameOpen = false;
}
void leaveSack() {
  if (!sackOverUntil) pet.trainStrength(sackHits);
  sackOpen = false;
}
void leaveSpeed() {
  if (!spdOverUntil) pet.trainSpeed(spdHits);
  spdOpen = false;
}

#define GAME_DONE_GUARD 120   // px from the ball inside which DONE ignores a tap
void gameTap(int16_t x, int16_t y) {
  if (gameOverUntil) return;
  // The ball is checked BEFORE the quit strip. The ball bounces inside a circle
  // of radius 205 about the centre, so it reaches y=28 -- well inside the y<72
  // header. Reaching up to hit a high ball used to abandon the game instead,
  // silently forfeiting the score, the speed training and the record.
  float dx = ballX - x, dy = ballY - y;
  bool onBall = (dx * dx + dy * dy < 74 * 74);
  // DONE sits at 6 o'clock, where a falling ball ends up: a tap that just
  // misses a low ball must not end the game, so near the ball DONE is deaf
  bool nearBall = dx * dx + dy * dy < GAME_DONE_GUARD * GAME_DONE_GUARD;
  if (!onBall && !nearBall && uiDoneChipAt(x, y)) {  // DONE, keeping what was earned
    leaveGame();
    return;
  }
  if (onBall) {  // toque a la bola!
    gameScore++;
    uiSfx(SFX_PLAY);
    // golpe mas suave: impulso moderado que crece poco a poco con la puntuacion
    float lift = 6.6f + (gameScore > 16 ? 3.5f : gameScore * 0.22f);
    ballVY = -lift;
    ballVX += dx * 0.12f;
    if (ballVX > 6.5f) ballVX = 6.5f;
    if (ballVX < -6.5f) ballVX = -6.5f;
    hitX = ballX;
    hitY = ballY;
    hitTime = millis();
  }
}

void stepGame() {
  float grav = 0.40f + gameScore * 0.013f;  // cae un poco mas rapido cada vez
  if (grav > 0.80f) grav = 0.80f;
  ballVY += grav;
  ballX += ballVX;
  ballY += ballVY;
  // rebote en la pared circular
  float dx = ballX - CX, dy = ballY - CY;
  float d = sqrtf(dx * dx + dy * dy);
  if (d > 205) {
    float nx = dx / d, ny = dy / d;
    float dot = ballVX * nx + ballVY * ny;
    if (dot > 0) {
      ballVX = (ballVX - 2 * dot * nx) * 0.85f;
      ballVY = (ballVY - 2 * dot * ny) * 0.85f;
    }
    ballX = CX + nx * 205;
    ballY = CY + ny * 205;
  }
  // the clock, or three misses, whichever lands first
  if (gameUntil && millis() >= gameUntil && !gameOverUntil) {
    gameNewHi = (gameScore > pet.gameHi);
    pet.playResult(gameScore);
    uiSfx(gameNewHi && gameScore > 0 ? SFX_MEDAL : SFX_LEVEL);
    gameOverUntil = millis() + 4000;
    return;
  }
  if (ballY > 384) {  // al suelo
    if (++gameMisses >= 3) {
      gameNewHi = (gameScore > pet.gameHi);
      pet.playResult(gameScore);  // actualiza el record y da felicidad
      uiSfx(gameNewHi && gameScore > 0 ? SFX_MEDAL : SFX_LEVEL);
      gameOverUntil = millis() + 4000;
    } else {
      respawnBall();
    }
  }
  // el bicho la sigue por abajo
  float chase = (ballX - gamePetX) * 0.12f;
  if (chase > 7) chase = 7;
  if (chase < -7) chase = -7;
  gamePetX += chase;
}

// ---------- saco de entrenamiento (entrena la fuerza) ----------

#define SACK_MS 10000UL
void startSack() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony) return;
  sackOpen = true;
  sackUntil = millis() + SACK_MS;
  sackOverUntil = 0;
  sackHits = 0;
  sackShake = 0;
  sackNewHi = false;
}

void sackTap() {
  if (millis() >= sackUntil) return;  // ya termino el tiempo
  sackHits++;
  sackShake = 16;  // sacude el saco
}

void drawGameScene();  // prototipo (definida mas abajo)

void renderSack() {
  uint32_t now = millis();
  drawGameScene();  // fondo del habitat
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  uint16_t ink = night ? UI_INK_NIGHT : UI_INK;

  // pantalla de resultado
  if (sackOverUntil) {
    if (now > sackOverUntil) { sackOpen = false; return; }
    char b[20];
    snprintf(b, sizeof(b), T(S_HITS_FMT), sackHits);
    gfx->setTextColor(ink);
    gfx->setTextSize(4);
    gfx->setCursor(CX - strlen(b) * 12, 150);
    gfx->print(b);
    char g[18];
    snprintf(g, sizeof(g), T(S_STR_GAIN_FMT), sackGain);
    gfx->setTextColor(UI_TEXT_BAD);
    gfx->setTextSize(3);
    gfx->setCursor(CX - strlen(g) * 9, 210);
    gfx->print(g);
    gfx->setTextSize(2);
    if (sackNewHi && sackHits > 0) {
      gfx->setTextColor(UI_TEXT_WARN);
      gfx->setCursor(CX - strlen(T(S_NEW_RECORD)) * 6, 256);
      gfx->print(T(S_NEW_RECORD));
    } else {
      char r[18];
      snprintf(r, sizeof(r), T(S_RECORD_FMT), pet.strHi);
      gfx->setTextColor(ink);
      gfx->setCursor(CX - strlen(r) * 6, 256);
      gfx->print(r);
    }
    gfx->flush();
    return;
  }

  // se acabaron los 10 s: aplicar entrenamiento
  if (now >= sackUntil) {
    sackNewHi = (sackHits > pet.strHi);
    sackGain = pet.trainStrength(sackHits);
    uiSfx(sackNewHi ? SFX_MEDAL : SFX_PLAY);
    sackOverUntil = now + 3500;
    gfx->flush();
    return;
  }

  // aporreo activo
  sackShake *= 0.84f;
  int off = (int)(sackShake * sinf(now * 0.05f));
  int sx = CX + off, top = 86, sy = 150;
  gfx->fillRect(CX - 3, 56, 6, top - 56, ink);          // gancho/cuerda
  gfx->fillRect(sx - 4, top - 30, 8, 34, ink);          // cadena
  gfx->fillRoundRect(sx - 42, top, 84, 150, 26, C565(0xb5, 0x3a, 0x3a));  // saco
  gfx->fillRoundRect(sx - 42, top, 84, 22, 18, C565(0x7e, 0x28, 0x28));   // tapa
  gfx->drawRoundRect(sx - 42, top, 84, 150, 26, ink);
  gfx->fillRect(sx - 42, top + 70, 84, 4, C565(0x7e, 0x28, 0x28));        // costura

  // contador de golpes
  char buf[8];
  snprintf(buf, sizeof(buf), "%u", sackHits);
  gfx->setTextColor(ink);
  gfx->setTextSize(6);
  gfx->setCursor(CX - strlen(buf) * 18, 268);
  gfx->print(buf);

  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(T(S_HIT_FAST)) * 6, 322);
  gfx->print(T(S_HIT_FAST));

  // barra de tiempo
  uint32_t left = sackUntil - now;
  int bw = 280, fw = (int)((uint32_t)bw * left / SACK_MS);
  gfx->fillRoundRect(CX - bw / 2, 350, bw, 16, 5, UI_TRACK);
  if (fw > 2) gfx->fillRoundRect(CX - bw / 2, 350, fw, 16, 5, UI_BAR_OK);

  if (uiGameHintOn(sackUntil, SACK_MS)) drawTapHint(sx + 10, top + 60);
  uiDrawDoneChip();
  gfx->flush();
}

// fondo del minijuego: hatibat del bicho (cielo por hora + suelo del bioma)
void drawGameScene() {
  int hh = sceneHour();
  bool night = hh < 6 || hh >= 20;
  uint16_t top, bot;
  if (night)       { top = C565(0x0c, 0x12, 0x24); bot = C565(0x1e, 0x26, 0x46); }
  else if (hh < 8) { top = C565(0xd1, 0x6a, 0x86); bot = C565(0xf3, 0xb8, 0x7c); }
  else if (hh < 18){ top = C565(0x8f, 0xc8, 0xea); bot = C565(0xdc, 0xee, 0xe6); }
  else             { top = C565(0xc7, 0x5a, 0x4a); bot = C565(0xf0, 0xae, 0x64); }
  int hor = 376;
  for (int y = 0; y < hor; y += 8)
    gfx->fillRect(0, y, 466, 8, lerp565(top, bot, y, hor));
  if (night)
    for (auto &st : STARS) gfx->fillRect(st[0], st[1], 4, 4, UI_WHITE);
  uint8_t bio = pet.isEgg() ? 0 : DEX_TBL[pet.speciesId].biome;
  uint16_t soil = BIOME_SOIL[bio < 6 ? bio : 0];
  if (night) soil = lerp565(soil, C565(0x16, 0x1c, 0x30), 9, 16);
  gfx->fillRect(0, hor, 466, 466 - hor, soil);
}

// the pet's feet: on the soil, clear of the DONE pill's top (NAV_BACK_DY)
#define GAME_PET_GY 384
void renderGame() {
  // sin fillScreen(NEGRO): drawGameScene cubre los 466x466 completos. Si el
  // DMA del flush anterior aun lee el buffer, vera contenido valido (no negro
  // a medio pintar), que era el parpadeo a 25 fps.
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  uint16_t ink = night ? UI_INK_NIGHT : UI_INK;

  if (gameOverUntil) {
    drawGameScene();
    if (millis() > gameOverUntil) {
      gameOpen = false;
      return;
    }
    char buf[22];
    snprintf(buf, sizeof(buf), T(S_SCORE_FMT), gameScore);
    gfx->setTextColor(ink);
    gfx->setTextSize(4);
    gfx->setCursor(CX - strlen(buf) * 12, 160);
    gfx->print(buf);
    gfx->setTextSize(2);
    if (gameNewHi && gameScore > 0) {
      gfx->setTextColor(UI_TEXT_WARN);
      gfx->setCursor(CX - strlen(T(S_NEW_RECORD)) * 6, 214);
      gfx->print(T(S_NEW_RECORD));
    } else {
      char rec[20];
      snprintf(rec, sizeof(rec), T(S_RECORD_FMT), pet.gameHi);
      gfx->setTextColor(ink);
      gfx->setCursor(CX - strlen(rec) * 6, 214);
      gfx->print(rec);
    }
    const char *msg = gameScore >= 10 ? T(S_GREAT_JOY) : T(S_PLUS_JOY);
    gfx->setTextColor(ink);
    gfx->setCursor(CX - strlen(msg) * 6, 250);
    gfx->print(msg);
    gfx->flush();
    return;
  }

  drawGameScene();
  stepGame();

  // marcador, record y vidas
  char buf[8];
  snprintf(buf, sizeof(buf), "%u", gameScore);
  gfx->setTextColor(ink);
  gfx->setTextSize(4);
  gfx->setCursor(CX - strlen(buf) * 12, 46);
  gfx->print(buf);
  char rec[12];
  snprintf(rec, sizeof(rec), T(S_REC_FMT), pet.gameHi);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(rec) * 6, 84);
  gfx->print(rec);
  for (int i = 0; i < 3; i++) {
    if (i < 3 - gameMisses) gfx->fillCircle(205 + i * 28, 110, 6, UI_BAR_BAD);
    else gfx->drawCircle(205 + i * 28, 110, 6, UI_TRACK);
  }
  // The clock, drawn like the bag's and the reaction test's so all three games
  // read the same way. Thin and near the rim: the middle belongs to the ball.
  if (!gameOverUntil) {
    uint32_t now2 = millis();
    uint32_t left = (gameUntil > now2) ? gameUntil - now2 : 0;
    int bw = 200, fw = (int)((uint32_t)bw * left / GAME_MS);
    gfx->fillRoundRect(CX - bw / 2, 126, bw, 10, 4, UI_TRACK);
    if (fw > 2)
      gfx->fillRoundRect(CX - bw / 2, 126, fw, 10, 4,
                         left < 5000 ? UI_BAR_WARN : UI_BAR_OK);
  }

  if (pmd.loaded) {
    uint8_t act = (ballX > gamePetX + 4) ? PMD_WALKR : (ballX < gamePetX - 4) ? PMD_WALKL : PMD_IDLE;
    if (!pmd.has(act)) act = PMD_IDLE;
    drawPmdAct(act, (int)gamePetX, GAME_PET_GY, millis(), true, false, 3);
  } else if (mon.loaded) {
    int s = (mon.h * 2 > 130) ? 1 : 2;
    int w = mon.w * s, h = mon.h * s;
    uint16_t fm = mon.frameMs ? mon.frameMs : 100;
    uint16_t fi = (millis() / fm) % mon.frames;
    const uint8_t *fr = mon.data + (uint32_t)fi * mon.w * mon.h;
    int px = (int)gamePetX - w / 2, py = GAME_PET_GY - h;
    for (int r = 0; r < mon.h; r++)
      for (int c = 0; c < mon.w; c++) {
        uint8_t idx = fr[r * mon.w + c];
        if (idx == 0xFF) continue;
        gfx->fillRect(px + c * s, py + r * s, s, s, mon.pal[idx]);
      }
  }

  // anillo de impacto que se expande y desvanece (feedback suave del golpe)
  uint32_t ht = millis() - hitTime;
  if (hitTime && ht < 260) {
    int rad = 22 + (int)(ht / 6);
    gfx->drawCircle((int)hitX, (int)hitY, rad, C565(0xff, 0xe7, 0x9f));
    gfx->drawCircle((int)hitX, (int)hitY, rad - 2, C565(0xff, 0xd9, 0x8a));
  }

  // la pokeball
  drawMap(SPR_ICON_PLAY, 16, (int)ballX - 24, (int)ballY - 24, 3, false);

  if (uiGameHintOn(gameUntil, GAME_MS)) drawTapHint((int)ballX, (int)ballY);
  uiDrawDoneChip();
  gfx->flush();
}

// ---------- ficha del bicho (deslizar vertical) ----------

// The dex count (v13q round 2, M2): a Poke Ball and "n/N", the way the GYM
// button carries its badge beside n/56. "DEX 2/1028" looked exactly like the
// bar's page label "DEX 1/3"; now n/N after the word DEX only ever means a
// page. One function draws it on the menu button, the ME card and the egg.
#define DEXC_BALL_R 9        // the glyph: 19 px, a size-2 line's height
#define DEXC_GAP 7           // ball to number
void drawBallGlyph(int cx, int cy, int r) {
  for (int dy = -r; dy <= r; dy++) {
    int hw = (int)sqrtf((float)(r * r - dy * dy));
    gfx->drawFastHLine(cx - hw, cy + dy, 2 * hw + 1, dy < 0 ? C565(0xE8, 0x40, 0x38) : UI_WHITE);
  }
  gfx->fillRect(cx - r, cy - 1, 2 * r + 1, 3, UI_INK);
  gfx->drawCircle(cx, cy, r, UI_INK);
  gfx->fillCircle(cx, cy, 3, UI_INK);
  gfx->fillCircle(cx, cy, 1, UI_WHITE);
}
static void dexCountText(char *b, size_t n) {
  snprintf(b, n, T(S_POKEDEX_FMT), (unsigned)pet.caughtCount(), (unsigned)DEX_COUNT);
}
int uiDexCountW() {
  char b[24]; dexCountText(b, sizeof b);
  return 2 * DEXC_BALL_R + 1 + DEXC_GAP + (int)strlen(b) * 12 - 2;
}
// x: the group's left edge; y: the size-2 text's top. Returns the width drawn.
int drawDexCount(int x, int y, uint16_t ink) {
  char b[24]; dexCountText(b, sizeof b);
  drawBallGlyph(x + DEXC_BALL_R, y + 7, DEXC_BALL_R);
  gfx->setTextColor(ink);
  gfx->setTextSize(2);
  gfx->setCursor(x + 2 * DEXC_BALL_R + 1 + DEXC_GAP, y);
  gfx->print(b);
  return uiDexCountW();
}

// One row of the battle card (v13q round 2, after the GBA summary page and
// Pokemon Sleep): the label on the left and the number on the right of one
// line, the bar full width under them. The block is centred on the disc and
// the four rows spread down to y 360 -- with the IV column gone (v13q) the old
// rows sat 46 px left of centre over an empty lower half. One function places
// the rows, so the drawing and v13q_test ask the same answer.
#define CSTAT_W 260          // the block: label .. number, and the bar under them
#define CSTAT_Y0 112         // the first row's text top (the type line ends at 90)
#define CSTAT_PITCH 72
#define CSTAT_BAR_DY 22      // text top to bar top
#define CSTAT_BAR_H 12
void uiCardStatRow(int i, int *x, int *y, int *w, int *h) {
  *w = CSTAT_W; *x = CX - CSTAT_W / 2;
  *y = CSTAT_Y0 + i * CSTAT_PITCH; *h = CSTAT_BAR_DY + CSTAT_BAR_H;
}
void drawCardStat(int row, const char *label, uint16_t val, uint16_t maxBar, uint16_t color) {
  int x, y, w, h; uiCardStatRow(row, &x, &y, &w, &h);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(x, y);
  gfx->print(label);
  char num[8];
  snprintf(num, sizeof(num), "%u", val);
  gfx->setCursor(x + w - ((int)strlen(num) * 12 - 2), y);   // right-aligned on its ink
  gfx->print(num);
  int fw = (int)val * w / maxBar;
  if (fw > w) fw = w;
  const int by = y + CSTAT_BAR_DY, r = CSTAT_BAR_H / 2;
  gfx->fillRoundRect(x, by, w, CSTAT_BAR_H, r, UI_TRACK);
  if (fw > 2 * r) gfx->fillRoundRect(x, by, fw, CSTAT_BAR_H, r, color);
  else if (fw > 0) gfx->fillRoundRect(x, by, 2 * r, CSTAT_BAR_H, r, color);
}

// ---------- ajuste de hora en pantalla (deslizar abajo) ----------
// El usuario pone su hora LOCAL a ojo; el firmware la usa tal cual, asi que
// no hay que gestionar zona horaria. Preserva el dia (no rompe racha/edad).

void openClock() {
  uint32_t e = pet.lastSeenEpoch ? pet.lastSeenEpoch : rtcEpoch();
  clockH = (e / 3600) % 24;
  clockM = (e / 60) % 60;
  clockOpen = true;
  clockEdit = false;
}

void applyClock() {
  uint32_t base = pet.lastSeenEpoch ? pet.lastSeenEpoch : rtcEpoch();
  uint32_t e = (base / 86400) * 86400 + (uint32_t)clockH * 3600 + (uint32_t)clockM * 60;
  rtcSetEpoch(e);
  pet.setClock(e);
  clockEdit = false;   // back to SETTINGS, which shows the new time
}

#define CLK_BTN_Y 186
#define CLK_OK_X 133
#define CLK_OK_Y 284
#define CLK_OK_W 200
#define CLK_OK_H 64
void drawClockBtn(int x, int y, const char *l) {
  gfx->fillRoundRect(x, y, 58, 58, 12, UI_WHITE);
  gfx->drawRoundRect(x, y, 58, 58, 12, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(4);
  gfx->setCursor(x + 17, y + 15);
  gfx->print(l);
}

// SETTINGS, laid out in finger-sized rows (v11). Every control here was 30 px
// tall -- 2.9 mm, under even the 44 px hard floor -- and the clock shared the
// page with them under a "SET TIME" title, so the volume lived on a screen named
// after something else. Now:
//   row 1  [ SOUND ON/OFF ]  [ LANGUAGE > ]
//   row 2  [ - ]  [ speaker + level ]  [ + ]     (the speaker still cycles)
//   row 3  [ TIME 12:00 > ]                       (opens the time editor)
//   BACK at 6 o'clock, like everywhere else.
// Every one of them is UI_TAP_FINGER tall; uiSettingsRect() is how the tests
// find them, so nothing here is restated as a number elsewhere.
enum : uint8_t { SET_SND = 0, SET_LANG, SET_VMINUS, SET_SPK, SET_VPLUS, SET_TIME, SET_COUNT };
#define SET_ROW_H UI_TAP_FINGER
// 98 px apart (was 102) so the version line fits above the BACK pill's hit
// rect (y 372): it sat at y 368..383, inside it
#define SET_ROW1_Y 60
#define SET_ROW2_Y 158
#define SET_ROW3_Y 256
#define SET_VER_Y 353
void uiSettingsRect(int id, int *x, int *y, int *w, int *h) {
  *h = SET_ROW_H;
  switch (id) {
    case SET_SND:    *x = 84;  *y = SET_ROW1_Y; *w = 144; break;
    case SET_LANG:   *x = 238; *y = SET_ROW1_Y; *w = 144; break;
    case SET_VMINUS: *x = 50;  *y = SET_ROW2_Y; *w = 100; break;
    case SET_SPK:    *x = 160; *y = SET_ROW2_Y; *w = 146; break;
    case SET_VPLUS:  *x = 316; *y = SET_ROW2_Y; *w = 100; break;
    default:         *x = 86;  *y = SET_ROW3_Y; *w = 294; break;
  }
}
static int settingsAt(int16_t px, int16_t py) {
  for (int i = 0; i < SET_COUNT; i++) {
    int x, y, w, h;
    uiSettingsRect(i, &x, &y, &w, &h);
    if (px >= x && px < x + w && py >= y && py < y + h) return i;
  }
  return -1;
}
static const char *const LANG_CODES[LANG_COUNT] = { "ES", "EN", "FR", "DE", "IT", "PT" };
// the code shown on the settings pill; the console's LANG command reads it too
const char *langCode(int i) { return LANG_CODES[(unsigned)i % LANG_COUNT]; }

// ---- the speaker icon: one tap cycles OFF / LOW / MID / HIGH ----
// The four steps are volumes 0 / 2 / 4 / 7 on the 0..10 scale the - / + pair
// still sets. A level the pair left between steps shows as the NEAREST step,
// ties going to the quieter one -- so the default 3 reads as LOW -- and any
// non-zero volume is at least LOW: the icon never shows the X while it plays.
#define SPK_W 48     // the icon itself, drawn inside the SET_SPK tile
#define SPK_H 48
#define SPK_X (160 + (146 - SPK_W) / 2)
#define SPK_Y (SET_ROW2_Y + 8)
static const uint8_t SPK_LEVELS[4] = { 0, 2, 4, 7 };

void uiSpeakerRect(int *x, int *y, int *w, int *h) { *x = SPK_X; *y = SPK_Y; *w = SPK_W; *h = SPK_H; }
uint8_t uiSpeakerLevelVolume(uint8_t i) { return SPK_LEVELS[i & 3]; }

// 0 = muted (sound switched off, or volume 0), 1..3 = that many waves.
uint8_t uiSpeakerLevel() {
  uint8_t v = audioVolume();
  if (!audioEnabled() || v == 0) return 0;
  uint8_t best = 1;
  for (uint8_t i = 2; i < 4; i++)
    if (abs((int)v - SPK_LEVELS[i]) < abs((int)v - SPK_LEVELS[best])) best = i;
  return best;
}

// One step on. Going up from muted also turns the sound switch on, since a
// speaker showing waves over a switched-off system would be a lie.
static void speakerTap() {
  uint8_t next = (uint8_t)((uiSpeakerLevel() + 1) & 3);
  audioSetVolume(SPK_LEVELS[next]);
  if (next && !audioEnabled()) audioSetEnabled(true);
  uiOk();   // the tap cue IS the preview: it plays at the level just chosen
}

// A thick dot-traced arc, right-facing, from -39 to +39 degrees (wider and the
// outermost wave crowds the tile's rounded corners).
static void drawWave(int cx, int cy, int r, uint16_t col) {
  for (int a = -39; a <= 39; a += 3) {
    float t = a * 0.0174533f;
    // rounded, not truncated: truncation pulls neighbouring arcs 1 px closer
    // at some angles than at others
    gfx->fillRect(cx + (int)lroundf(r * cosf(t)) - 1, cy + (int)lroundf(r * sinf(t)) - 1, 3, 3, col);
  }
}

// Geometry, all relative to the tile: a 6 px magnet at x 4..9 and a cone
// flaring to x 17 (SPK_CONE_X). The waves are centred on the cone's mouth at
// radii 9 / 17 / 25, so each 3 px wave leaves 3+ px clear on every side,
// the first one used to sit 1-2 px off the cone and read as part of it -- and
// the outermost ends 4 px inside the tile's right edge. The mute X is centred
// at x 32, 7 px clear of the cone. layout_test measures all of it off the
// rendered pixels.
#define SPK_CONE_X 17
#define SPK_WAVE_R0 9
#define SPK_WAVE_STEP 8
#define SPK_MUTE_X 32

static void drawSpeakerIcon() {
  uint8_t lvl = uiSpeakerLevel();
  gfx->fillRoundRect(SPK_X, SPK_Y, SPK_W, SPK_H, 10, UI_WHITE);
  gfx->drawRoundRect(SPK_X, SPK_Y, SPK_W, SPK_H, 10, UI_INK);
  int cy = SPK_Y + SPK_H / 2;
  int bx = SPK_X + 4;
  int mx = SPK_X + SPK_CONE_X;                                       // the cone's mouth
  gfx->fillRect(bx, cy - 5, 6, 11, UI_INK);                          // the magnet
  gfx->fillTriangle(bx + 5, cy - 5, mx, cy - 11, mx, cy + 11, UI_INK);   // the cone
  gfx->fillTriangle(bx + 5, cy - 5, bx + 5, cy + 5, mx, cy + 11, UI_INK);
  if (lvl == 0) {             // muted: an X where the waves would be
    int xx = SPK_X + SPK_MUTE_X, s = 6;
    for (int d = -1; d <= 1; d++) {
      gfx->drawLine(xx - s + d, cy - s, xx + s + d, cy + s, UI_TEXT_BAD);
      gfx->drawLine(xx - s + d, cy + s, xx + s + d, cy - s, UI_TEXT_BAD);
    }
    return;
  }
  for (uint8_t i = 0; i < lvl; i++) drawWave(mx, cy, SPK_WAVE_R0 + i * SPK_WAVE_STEP, UI_INK);
}

static void drawSetBtn(int id, uint16_t fill, const char *label, int size) {
  int x, y, w, h;
  uiSettingsRect(id, &x, &y, &w, &h);
  gfx->fillRoundRect(x, y, w, h, 18, fill);
  gfx->drawRoundRect(x, y, w, h, 18, UI_INK);
  if (!label) return;
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(size);
  gfx->setCursor(x + w / 2 - (int)strlen(label) * 3 * size, y + h / 2 - 4 * size);
  gfx->print(label);
}

// The time editor: one level under SETTINGS. BACK cancels, OK keeps.
static void renderClockEdit() {
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_SET_TIME)) * 9, 44);
  gfx->print(T(S_SET_TIME));
  char t[8];
  snprintf(t, sizeof(t), "%02d:%02d", clockH, clockM);
  gfx->setTextSize(7);
  gfx->setCursor(CX - 105, 96);
  gfx->print(t);
  drawClockBtn(104, CLK_BTN_Y, "-");  // hora -
  drawClockBtn(170, CLK_BTN_Y, "+");  // hora +
  drawClockBtn(252, CLK_BTN_Y, "-");  // min -
  drawClockBtn(318, CLK_BTN_Y, "+");  // min +
  gfx->setTextSize(2);
  gfx->setTextColor(UI_INK_SOFT);
  gfx->setCursor(120, CLK_BTN_Y + 66);
  gfx->print(T(S_HOUR));
  gfx->setCursor(276, CLK_BTN_Y + 66);
  gfx->print(T(S_MIN));
  gfx->fillRoundRect(CLK_OK_X, CLK_OK_Y, CLK_OK_W, CLK_OK_H, 14, UI_BAR_OK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - 18, CLK_OK_Y + CLK_OK_H / 2 - 12);
  gfx->print("OK");
}

void renderClock() {
  gfx->fillScreen(RGB565_BLACK);
  gfx->fillCircle(CX, CY, 231, UI_BG_DAY);
  if (clockEdit) {
    renderClockEdit();
    uiChrome();
    gfx->flush();
    return;
  }
  gfx->setTextColor(UI_INK);
  {
    // EINSTELLUNGEN is 13 characters: 234 px at size 3, wider than the glass
    // is at y 26. The title steps down a size rather than hanging off it.
    const char *ttl = T(S_SETTINGS);
    int sz = (int)strlen(ttl) * 18 <= 2 * uiSafeHalfWidthFor(26, 50) - 16 ? 3 : 2;
    gfx->setTextSize(sz);
    gfx->setCursor(CX - (int)strlen(ttl) * 3 * sz, sz == 3 ? 26 : 34);
    gfx->print(ttl);
  }

  // row 1: the sound switch and the language
  bool snd = audioEnabled();
  drawSetBtn(SET_SND, snd ? UI_BAR_OK : UI_WHITE, snd ? T(S_SND_ON) : T(S_SND_OFF), 2);
  char lp[10];
  snprintf(lp, sizeof(lp), "%s >", LANG_CODES[gLang]);
  drawSetBtn(SET_LANG, UI_WHITE, lp, 3);

  // row 2: the volume. A level, not a toggle: the switch above is the master,
  // this is how loud it is when on, and 0 is silent.
  uint8_t v = audioVolume();
  drawSetBtn(SET_VMINUS, v > 0 ? UI_WHITE : UI_TRACK, "-", 4);
  drawSetBtn(SET_VPLUS, v < 10 ? UI_WHITE : UI_TRACK, "+", 4);
  drawSetBtn(SET_SPK, UI_BG_DAY, nullptr, 2);
  drawSpeakerIcon();
  {
    int x, y, w, h;
    uiSettingsRect(SET_SPK, &x, &y, &w, &h);
    char vl[16];
    snprintf(vl, sizeof(vl), "%s %u", T(S_VOLUME), (unsigned)v);
    int sz = (int)strlen(vl) * 12 <= w - 12 ? 2 : 1;
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(sz);
    gfx->setCursor(x + w / 2 - (int)strlen(vl) * 3 * sz, y + 60);
    gfx->print(vl);
    int bw = w - 36;
    gfx->fillRoundRect(x + 18, y + 80, bw, 6, 3, UI_TRACK);
    if (v) gfx->fillRoundRect(x + 18, y + 80, bw * v / 10, 6, 3, UI_BAR_OK);
  }

  // row 3: the clock, on its own row
  {
    uint32_t e = pet.lastSeenEpoch ? pet.lastSeenEpoch : rtcEpoch();
    char tl[24];
    snprintf(tl, sizeof(tl), T(S_TIME_ROW_FMT), (int)((e / 3600) % 24), (int)((e / 60) % 60));
    char row[30];
    snprintf(row, sizeof(row), "%s >", tl);
    drawSetBtn(SET_TIME, UI_WHITE, row, 3);
  }

  // The firmware version, at size 2 like everything else a player may need to
  // read out (to report a bug, say), under the BACK pill.
  char ver[20];
  snprintf(ver, sizeof(ver), "TamaPoke v%s", FW_VERSION);
  gfx->setTextColor(UI_INK_SOFT);
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(ver) * 6, SET_VER_Y);
  gfx->print(ver);
  uiChrome();
  gfx->flush();
}

void clockTap(int16_t x, int16_t y) {
  if (clockEdit) {
    if (y >= CLK_BTN_Y && y <= CLK_BTN_Y + 58) {  // fila de botones +/-
      if (x >= 104 && x < 162) { clockH = (clockH + 23) % 24; uiOk(); }
      else if (x >= 170 && x < 228) { clockH = (clockH + 1) % 24; uiOk(); }
      else if (x >= 252 && x < 310) { clockM = (clockM + 59) % 60; uiOk(); }
      else if (x >= 318 && x < 376) { clockM = (clockM + 1) % 60; uiOk(); }
      return;
    }
    if (x >= CLK_OK_X && x < CLK_OK_X + CLK_OK_W && y >= CLK_OK_Y && y < CLK_OK_Y + CLK_OK_H) {
      applyClock(); uiOk();
    }
    return;
  }
  switch (settingsAt(x, y)) {
    case SET_SND:
      // The tap is voted either way; switching sound OFF is the one tap that
      // cannot be heard, since the cue reaches the audio task after the switch.
      audioSetEnabled(!audioEnabled());
      uiOk();
      return;
    case SET_LANG:
      setLang((Lang)((gLang + 1) % LANG_COUNT));
      uiOk();
      return;
    case SET_VMINUS:
      // the new level is audible; at the end stop it is refused
      if (audioVolume() > 0) { audioSetVolume(audioVolume() - 1); uiOk(); } else uiDeny();
      return;
    case SET_VPLUS:
      if (audioVolume() < 10) { audioSetVolume(audioVolume() + 1); uiOk(); } else uiDeny();
      return;
    case SET_SPK:
      speakerTap();
      return;
    case SET_TIME: {
      uint32_t e = pet.lastSeenEpoch ? pet.lastSeenEpoch : rtcEpoch();
      clockH = (e / 3600) % 24;
      clockM = (e / 60) % 60;
      clockEdit = true;
      uiOk();
      return;
    }
    default:
      return;   // a miss does nothing
  }
}

// llama + numero de racha arriba a la izquierda
// v13l: its plate sits in the band between the battery's plate (y 7..28) and
// the title's (from y 48), its right edge at x 330 -- the menu handle's mirror.
// It was beside the battery at y 9, over the "%" and out to r 231.
// v13m: 1 px shorter (y 29..46), so a clear row (47) parts it from the title
// plate at y 48; it touched it at 19 px.
// v13p: up 3 rows (y 26..43): 4 clear rows (44..47) above the title plate.
// Its top 3 rows share y 26..28 with the battery's plate, but the two
// plates' ROUNDED corners face each other: a 3-digit streak at 100 % keeps
// >= 5 px between their drawn spans on every shared row (uiPlateRowInset).
#define STREAK_RIGHT 330
#define STREAK_Y 26
#define STREAK_H 18
#define STREAK_TITLE_Y (HEADER_NAME_Y - 4)   // the home title plate's top, 48 (uiPlateText pads 4)
void uiStreakBox(unsigned streak, int *x, int *y, int *w, int *h) {
  char s[8];
  snprintf(s, sizeof(s), "%u", streak);
  *w = 18 + (int)strlen(s) * 12 - 2 + 6;   // 3 px pad, flame, gap, digits, 3 px pad
  *x = STREAK_RIGHT - *w; *y = STREAK_Y; *h = STREAK_H;
}
void drawStreakBadge() {
  if (pet.streak < 1) return;
  int px, py, pw, ph;
  uiStreakBox(pet.streak, &px, &py, &pw, &ph);
  char s[8];
  snprintf(s, sizeof(s), "%u", pet.streak);
  uiPlate(px, py, pw, ph, inkColor());
  int x = px + 3, y = py + 1;   // the 16-row flame centred in the 18-row plate
  gfx->fillTriangle(x + 7, y, x, y + 15, x + 14, y + 15, UI_BAR_BAD);
  gfx->fillTriangle(x + 7, y + 6, x + 3, y + 15, x + 11, y + 15, UI_BAR_WARN);
  gfx->setTextColor(inkColor());
  gfx->setTextSize(2);
  gfx->setCursor(x + 18, py + 2);   // the 14-row glyph, 2 rows of pad each side
  gfx->print(s);
}

// A celebration -- a new medal or a streak milestone -- lives in the header,
// where the status line usually is, and the creature hops with sparkles. It
// used to be a 320x96 orange slab over the creature for four seconds: the one
// moment worth watching it, and it was hidden. Called after drawHeader(), so it
// covers the status line and nothing else.
bool celebrating() { return pet.showMedal() || pet.showMilestone(); }

void drawCelebration() {
  const char *l1 = nullptr, *l2 = nullptr;
  char buf[20];
  if (pet.showMedal()) {
    for (int i = 0; i < MED_COUNT; i++)
      if (pet.newMedal & (1 << i)) { l2 = medalName(i); break; }
    l1 = T(S_MEDAL_BANNER);
  } else if (pet.showMilestone()) {
    snprintf(buf, sizeof(buf), T(S_STREAK_DAYS_FMT), pet.streak);
    l1 = T(S_GREAT);
    l2 = buf;
  }
  if (!l1) return;
  char line[48];
  snprintf(line, sizeof(line), "%s %s", l1, l2 ? l2 : "");
  // too long for the band at size 2: the second half is the news, keep that
  int maxW = 2 * uiSafeHalfWidth(CELEB_Y) - 40;
  if ((int)strlen(line) * 12 > maxW && l2) snprintf(line, sizeof(line), "%s", l2);
  int w = (int)strlen(line) * 12 + 24;
  if (w > maxW + 24) w = maxW + 24;
  gfx->fillRoundRect(CX - w / 2, CELEB_Y, w, CELEB_H, CELEB_H / 2, UI_BAR_WARN);
  gfx->drawRoundRect(CX - w / 2, CELEB_Y, w, CELEB_H, CELEB_H / 2, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(line) * 6, CELEB_Y + (CELEB_H - 16) / 2);
  gfx->print(line);
}

// v13h: one calm line in the celebration band -- the good morning (and, from
// the greeting, a hello). Same pill as a celebration, but in the scene's own
// background and ink: it is the creature talking, not an achievement. Taps go
// through; it only covers the status line.
char gSayText[48] = "";
uint32_t gSayUntil = 0;
#define SAY_MS 2500UL
bool gSayOn = false;   // a separate flag, not a 0 sentinel (v13b clock trap)
bool uiSaying() {
  if (gSayOn && (int32_t)(gSayUntil - millis()) <= 0) gSayOn = false;
  return gSayOn;
}
bool gSayGreet = false;   // v13m: the line up now is a greeting (uiGreetSay)
void uiSay(const char *line) {
  gSayGreet = false;
  pet.goodMorning = false;
  strncpy(gSayText, line, sizeof(gSayText) - 1);
  gSayText[sizeof(gSayText) - 1] = 0;
  gSayUntil = millis() + SAY_MS;
  gSayOn = true;
}
// One line if it fits the band at size 2, else two, broken at a space (a
// 10-letter name and the longest greeting need two in some languages). Returns
// the line count, 0 if even two lines cannot hold it. `split` is the index the
// second line starts at; the first line ends before it (its space dropped).
#define SAY_LINE_GAP 20
int uiSayLayout(const char *t, int *split, int *pillW, int *pillH) {
  int len = (int)strlen(t);
  int h1 = CELEB_H, h2 = CELEB_H + SAY_LINE_GAP;
  int max1 = (2 * uiSafeHalfWidthFor(CELEB_Y, CELEB_Y + h1) - 40) / 12;
  int max2 = (2 * uiSafeHalfWidthFor(CELEB_Y, CELEB_Y + h2) - 40) / 12;
  *split = len;
  if (len <= max1) { *pillW = len * 12 + 24; *pillH = h1; return 1; }
  // the break that keeps the two halves most even, among those that fit
  int best = -1, bestLong = 999;
  for (int i = 1; i < len; i++) {
    if (t[i] != ' ') continue;
    int a = i, b = len - i - 1;
    int lg = a > b ? a : b;
    if (lg <= max2 && lg < bestLong) { best = i; bestLong = lg; }
  }
  if (best < 0) return 0;
  *split = best + 1;
  *pillW = bestLong * 12 + 24;
  *pillH = h2;
  return 2;
}
void drawSay() {
  int split, w, h;
  int lines = uiSayLayout(gSayText, &split, &w, &h);
  if (!lines) return;   // cannot happen with the shipped strings: v13h_test
  uint16_t ink = inkColor();
  gfx->fillRoundRect(CX - w / 2, CELEB_Y, w, h, CELEB_H / 2, gNight ? UI_BG_NIGHT : UI_BG_DAY);
  gfx->drawRoundRect(CX - w / 2, CELEB_Y, w, h, CELEB_H / 2, ink);
  gfx->setTextColor(ink);
  gfx->setTextSize(2);
  char l1[48];
  int n1 = lines == 2 ? split - 1 : split;
  snprintf(l1, sizeof(l1), "%.*s", n1, gSayText);
  gfx->setCursor(CX - n1 * 6, CELEB_Y + (CELEB_H - 16) / 2);
  gfx->print(l1);
  if (lines == 2) {
    const char *l2 = gSayText + split;
    gfx->setCursor(CX - (int)strlen(l2) * 6, CELEB_Y + (CELEB_H - 16) / 2 + SAY_LINE_GAP);
    gfx->print(l2);
  }
}

// The wake greeting (v13h). The creature reacts first -- the celebration's
// own hop (PMD_POSE), no sparkles -- and after an absence of GREET_AWAY_MS or
// more it also says one line. Never asleep (the night stays the night), never
// for an egg, the starter pick, an evolution or a ceremony, and only on the home
// screen. The good morning is the greeting for a creature that slept.
GreetMemo gGreet;
bool gGreetHopOn = false;
uint32_t gGreetHopUntil = 0;
#define GREET_HOP_MS 1500UL
bool uiGreetHopping() {
  if (gGreetHopOn && (int32_t)(gGreetHopUntil - millis()) <= 0) gGreetHopOn = false;
  return gGreetHopOn;
}
void uiGreetHop() { gGreetHopUntil = millis() + GREET_HOP_MS; gGreetHopOn = true; }
// v13j: say a greeting line. A two-line pill reaches y 129, so when the named
// line needs two lines and this creature's head comes up past the pill's
// bottom (WARTORTLE fills to y 112), it says the plain line instead, which
// always fits one (v13h_test 9 and v13j_test). Short creatures keep the name.
// v13m: the check asks uiGreetTopRow() -- the poses this creature really
// plays while the line is up -- not the tallest of all nine home poses (a
// HURT or EAT frame it never shows while greeting cost PIKACHU the name), and
// the pill keeps GREET_AIR_PX clear rows above the head (no 0 px abutment).
// v13n: three steps, not two. Only 34 of 151 Kanto species are short enough
// for the two-line pill, so CHARIZARD said "You're my best friend!" with no
// name. Before the plain line it tries the shorter named line (GF_ONE, "My
// best friend, DENIS!"), which fits one line; a one-line pill always clears
// the head (it ends at CELEB_Y + CELEB_H, GREET_AIR_PX above PET_TOP_MIN).
// The name goes in whole or not at all: a name too long for even the short
// line still gets the plain line.
static_assert(CELEB_Y + CELEB_H + GREET_AIR_PX <= PET_TOP_MIN, "a one-line greeting pill must clear every head");
void uiGreetSay(uint8_t line) {
  char b[64];
  greetFormat(b, sizeof(b), line, pet);
  int split, w, h;
  int n = uiSayLayout(b, &split, &w, &h);
  if (n != 1 && (n == 0 || uiGreetTopRow() - (CELEB_Y + h) < GREET_AIR_PX)) {
    greetFormat(b, sizeof(b), line, pet, GF_ONE);
    if (uiSayLayout(b, &split, &w, &h) != 1) greetFormat(b, sizeof(b), line, pet, GF_PLAIN);
  }
  uiSay(b);
  gSayGreet = true;
}
// v13m: a greeting is on screen. The emote bubbles wait for it (one at a
// time: the bubble beside the head and a two-line pill can meet).
bool uiGreeting() { return gSayGreet && uiSaying(); }
void uiMorning() {
  uiGreetSay(GR_MORNING);
  gGreet.last = GR_MORNING;
  gGreet.band = GR_MORNING;
  uiGreetHop();
}
void uiWakeGreet(uint32_t awayMs) {
  if (pet.goodMorning) { if (!lifeDreamBegin()) uiMorning(); return; }   // v13l: a dream first, when there is one
  if (pet.sleeping || pet.isEgg() || pet.awaitingStarter() || pet.evolving() ||
      pet.ceremony != CER_NONE || uiCurrentScreen() != SCR_MAIN) return;
  uiGreetHop();
  if (awayMs < GREET_AWAY_MS) return;   // a quick re-wake: just the hop
  uiGreetSay(greetPick(pet, awayMs, gGreet, (uint32_t)random(0x7FFFFFFF)));
}

// Four-point sparkles circling the creature while it celebrates.
void drawSparkles(int cx, int groundY, uint32_t now) {
  for (int i = 0; i < 4; i++) {
    float a = now * 0.003f + i * (float)(PI / 2);
    int x = cx + (int)(cosf(a) * 92), y = groundY - 70 + (int)(sinf(a) * 52);
    int r = 3 + (int)((now / 120 + i) % 3);
    uint16_t c = (i & 1) ? UI_WHITE : C565(0xff, 0xe0, 0x70);
    gfx->fillRect(x - r, y - 1, 2 * r + 1, 3, c);
    gfx->fillRect(x - 1, y - r, 3, 2 * r + 1, c);
  }
}

// medallas en la ficha: badge con etiqueta, color si conseguida
void drawMedalBadge(int x, int y, int i) {
  bool got = pet.hasMedal(1 << i);
  gfx->fillRoundRect(x, y, 100, 24, 6, got ? UI_BAR_OK : UI_TRACK);
  if (!got) gfx->drawRoundRect(x, y, 100, 24, 6, UI_TRACK);
  gfx->setTextColor(got ? UI_INK : UI_INK_SOFT);
  gfx->setTextSize(2);
  const char *nm = medalName(i);
  int n = (int)strlen(nm), step = fitStep(n, 92);
  printFit(nm, x + (100 - fitInk(n, step)) / 2, y + 5, step);
}

// The info card's icons (D6 = A, v13e): each row says what it is with a
// picture on an item disc (drawItemIcon's white disc and ink ring), so a child
// who cannot read yet still tells the streak from the bond. One helper each,
// shared with the training sheet's fist / wing / shield.
#define INFO_DISC_R ITEM_DISC_R
void infoDisc(int cx, int cy) {
  gfx->fillCircle(cx, cy, INFO_DISC_R, UI_WHITE);
  gfx->drawCircle(cx, cy, INFO_DISC_R, UI_INK);
}
void iconFlame(int cx, int cy) {       // drawStreakBadge's two triangles
  int x = cx - 8, y = cy - 9;
  gfx->fillTriangle(x + 8, y, x + 1, y + 17, x + 15, y + 17, UI_BAR_BAD);
  gfx->fillTriangle(x + 8, y + 7, x + 4, y + 17, x + 12, y + 17, UI_BAR_WARN);
}
#define INFO_HEART C565(0xd4, 0x52, 0x7e)   // the bond bar's own pink
void iconHeart(int cx, int cy) {
  gfx->fillCircle(cx - 5, cy - 3, 5, INFO_HEART);
  gfx->fillCircle(cx + 5, cy - 3, 5, INFO_HEART);
  gfx->fillTriangle(cx - 10, cy - 1, cx + 10, cy - 1, cx, cy + 10, INFO_HEART);
  gfx->fillRect(cx - 6, cy - 5, 2, 2, UI_WHITE);
}
// The favourite berry in its own colour once it is known; grey until then.
void iconBerry(int cx, int cy) {
  uint16_t c = !pet.berryKnown ? UI_TRACK
               : pet.lovesBerry(0) ? C565(0xE0, 0x40, 0x40)
               : pet.lovesBerry(1) ? C565(0x48, 0x78, 0xD8)
                                   : C565(0x50, 0xB0, 0x58);
  gfx->fillCircle(cx, cy + 2, 9, c);
  gfx->drawCircle(cx, cy + 2, 9, UI_INK);
  gfx->fillTriangle(cx, cy - 6, cx + 9, cy - 13, cx + 3, cy - 4, C565(0x50, 0xB0, 0x58));
  gfx->fillRect(cx - 5, cy - 2, 2, 3, UI_WHITE);
}
void iconClock(int cx, int cy) {
  gfx->fillCircle(cx, cy, 11, C565(0xF8, 0xE8, 0xA0));
  gfx->drawCircle(cx, cy, 11, UI_INK);
  gfx->drawCircle(cx, cy, 10, UI_INK);
  gfx->fillRect(cx - 1, cy - 7, 2, 8, UI_INK);   // minute hand, to 12
  gfx->fillRect(cx, cy - 1, 6, 2, UI_INK);       // hour hand, to 3
}
void iconFist(int cx, int cy) {
  uint16_t c = C565(0xE0, 0x70, 0x40);
  gfx->fillRoundRect(cx - 9, cy - 8, 19, 17, 4, c);
  gfx->drawRoundRect(cx - 9, cy - 8, 19, 17, 4, UI_INK);
  for (int k = 1; k <= 3; k++) gfx->drawFastVLine(cx - 9 + 5 * k, cy - 8, 7, UI_INK);
  gfx->fillRoundRect(cx - 12, cy - 1, 11, 7, 2, c);
  gfx->drawRoundRect(cx - 12, cy - 1, 11, 7, 2, UI_INK);
}
void iconWing(int cx, int cy) {
  uint16_t c = C565(0x60, 0xA8, 0xE8);
  for (int k = 0; k < 4; k++)   // four feathers fanning up and right from the root
    gfx->fillTriangle(cx - 9, cy + 8, cx - 4 + k * 5, cy - 10 + k * 4, cx + 1 + k * 5, cy - 6 + k * 4, c);
  gfx->drawLine(cx - 9, cy + 8, cx + 11, cy + 6, UI_INK);
  gfx->drawLine(cx - 9, cy + 8, cx - 4, cy - 10, UI_INK);
}
void iconShield(int cx, int cy) {
  uint16_t c = C565(0x50, 0xB0, 0x58);
  gfx->fillRect(cx - 9, cy - 10, 19, 10, c);
  gfx->fillTriangle(cx - 9, cy, cx + 9, cy, cx, cy + 11, c);
  gfx->drawLine(cx - 9, cy - 10, cx + 9, cy - 10, UI_INK);
  gfx->drawLine(cx - 9, cy - 10, cx - 9, cy, UI_INK);
  gfx->drawLine(cx + 9, cy - 10, cx + 9, cy, UI_INK);
  gfx->drawLine(cx - 9, cy, cx, cy + 11, UI_INK);
  gfx->drawLine(cx + 9, cy, cx, cy + 11, UI_INK);
  gfx->fillRect(cx - 1, cy - 8, 3, 15, UI_WHITE);
}
// A short bar with an ink rim: the track, then the fill to `frac`.
static void infoBar(int x0, int x1, int cy, float frac, uint16_t col) {
  int w = x1 - x0, h = 12, y = cy - h / 2;
  gfx->fillRoundRect(x0, y, w, h, h / 2, UI_TRACK);
  if (frac > 1) frac = 1;
  int fw = (int)((w - 4) * frac + 0.5f);
  if (fw > 2) gfx->fillRoundRect(x0 + 2, y + 2, fw, h - 4, (h - 4) / 2, col);
  gfx->drawRoundRect(x0, y, w, h, h / 2, UI_INK);
}

// The info card (D6 = A, v13e): profile and progress are ONE page now. The
// creature, then four icon rows: the streak (a flame and this week's 7 day
// dots), the bond (a heart and its bar), the favourite berry, and the time to
// the next level (a clock and its bar). The pencil beside the name renames.
// What left with the merge: the creature's age, the best streak, the care
// slip-ups and the evolution status -- the evolve button on home is where
// "ready" is told, and it was the one line a child acted on.
#define INFO_ROW_Y(i) (178 + (i) * 44)
#define INFO_ICON_X 122
#define INFO_BAR_X0 150
#define INFO_BAR_X1 290
#define INFO_VAL_X 302
#define INFO_GROUND 156
int infoRowY(int i) { return INFO_ROW_Y(i); }
void renderCardProfile() {
  const DexEntry &d = DEX_TBL[pet.speciesId];
  const char *nm = pet.nick[0] ? pet.nick : d.name;
  char head[26];
  snprintf(head, sizeof(head), T(S_NAME_FMT), pet.shiny ? "*" : "", nm, pet.level());
  // auto-encoge: a tamano 3 los nombres largos no caben en la franja estrecha de
  // arriba de la pantalla redonda, asi que se cortaban por el borde
  int hlen = strlen(head);
  int hts = (hlen <= 11) ? 3 : 2;
  gfx->setTextColor(readableOn(d.accent, UI_BG_DAY, 4.5f));
  gfx->setTextSize(hts);
  gfx->setCursor(CX - hlen * (hts == 3 ? 9 : 6), hts == 3 ? 34 : 40);
  gfx->print(head);
  drawPencilChip(CX + hlen * (hts == 3 ? 9 : 6) + 18, hts == 3 ? 44 : 48);
  int top = 66;
  if (pet.nick[0]) {  // especie real bajo el apodo
    gfx->setTextColor(UI_INK_SOFT);
    gfx->setTextSize(2);
    gfx->setCursor(CX - (strlen(d.name) + 2) * 6, 64);
    gfx->printf("(%s)", d.name);
    top = 84;
  }
  // the creature, feet at y 156, scaled down (never up past 4) to clear the name
  if (pmd.loaded) drawPmdActM(pmd, PMD_IDLE, CX, INFO_GROUND, millis(), true, false, 4, top);

  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  char num[12];
  // 1: the streak -- a flame, then this week as 7 day dots (lit up to 7)
  int y = INFO_ROW_Y(0);
  infoDisc(INFO_ICON_X, y); iconFlame(INFO_ICON_X, y);
  for (int k = 0; k < 7; k++) {
    int dx = INFO_BAR_X0 + 8 + k * 19;
    bool lit = k < (int)pet.streak;
    gfx->fillCircle(dx, y, 6, lit ? UI_BAR_WARN : UI_TRACK);
    gfx->drawCircle(dx, y, 6, UI_INK);
  }
  snprintf(num, sizeof num, "%u", (unsigned)pet.streak);
  gfx->setCursor(INFO_VAL_X, y - 7); gfx->print(num);
  // 2: the bond -- a heart and its bar
  y = INFO_ROW_Y(1);
  infoDisc(INFO_ICON_X, y); iconHeart(INFO_ICON_X, y);
  infoBar(INFO_BAR_X0, INFO_BAR_X1, y, pet.bond / 100.0f, INFO_HEART);
  snprintf(num, sizeof num, "%u", (unsigned)pet.bond);
  gfx->setCursor(INFO_VAL_X, y - 7); gfx->print(num);
  // 3: the favourite berry, or ??? until it is found
  y = INFO_ROW_Y(2);
  infoDisc(INFO_ICON_X, y); iconBerry(INFO_ICON_X, y);
  const char *berry = !pet.berryKnown ? "???"
                      : pet.lovesBerry(0) ? T(S_BERRY_RED)
                      : pet.lovesBerry(1) ? T(S_BERRY_BLUE)
                                          : T(S_BERRY_GREEN);
  gfx->setCursor(INFO_BAR_X0, y - 7); gfx->print(berry);
  // 4: the next level -- a clock, the bar of this level's hour, minutes left
  y = INFO_ROW_Y(3);
  infoDisc(INFO_ICON_X, y); iconClock(INFO_ICON_X, y);
  bool maxed = pet.level() >= MAX_LEVEL;
  uint8_t into = pet.ageMinutes % MINUTES_PER_LEVEL;
  infoBar(INFO_BAR_X0, INFO_BAR_X1, y, maxed ? 1.0f : into / (float)MINUTES_PER_LEVEL, UI_BAR_OK);
  if (maxed) snprintf(num, sizeof num, "MAX");
  else snprintf(num, sizeof num, "%um", (unsigned)(MINUTES_PER_LEVEL - into));
  gfx->setCursor(INFO_VAL_X, y - 7); gfx->print(num);
}

// pagina 1: combate (4 barras + boton de entrenar)
void renderCardStats() {
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_BATTLE)) * 9, 44);
  gfx->print(T(S_BATTLE));

  // typing, in the accent colour of the species (English in every language,
  // same as the species names themselves)
  const DexEntry &de = DEX_TBL[pet.speciesId];
  char ty[24];
  if (de.type2 == T_NONE) snprintf(ty, sizeof(ty), "%s", typeName(de.type1));
  else snprintf(ty, sizeof(ty), "%s/%s", typeName(de.type1), typeName(de.type2));
  gfx->setTextColor(readableOn(de.accent, UI_BG_DAY, 4.5f));
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(ty) * 6, 76);
  gfx->print(ty);

  // 360 de tope de barra: a nivel 73 (fin de ciclo) el stat mas alto de toda
  // la dex es la vitalidad de CHANSEY (355). El 260 anterior ya se desbordaba.
  drawCardStat(0, T(S_STAT_ATK), pet.atkStat(), 360, UI_BAR_BAD);
  drawCardStat(1, T(S_STAT_DEF), pet.defStat(), 360, 0x4C98);
  drawCardStat(2, T(S_STAT_SPE), pet.speStat(), 360, UI_BAR_WARN);
  drawCardStat(3, T(S_STAT_VIT), pet.vitStat(), 360, UI_BAR_OK);
  // v13q: no WGT row. Weight is a care number, not a battle one, and its bar
  // sat empty for most creatures; it still moves underneath (snacks, games).

}

// ---------- readable text (design pass, 2026-12) ----------
// Size-1 text is 7 px on a 1.75" panel: unreadable. Size 2 is the floor for
// anything a player reads or decides on, and when a line does not fit at size
// 2 the extra metadata becomes a cue (a colour dot, a bar) rather than text.

// WCAG relative luminance of an RGB565 colour, as the panel shows it.
static float lum565(uint16_t c) {
  float ch[3] = { ((c >> 11) & 31) / 31.0f, ((c >> 5) & 63) / 63.0f, (c & 31) / 31.0f };
  for (float &v : ch) v = v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f);
  return 0.2126f * ch[0] + 0.7152f * ch[1] + 0.0722f * ch[2];
}
float contrast565(uint16_t a, uint16_t b) {
  float x = lum565(a), y = lum565(b);
  if (x < y) { float t = x; x = y; y = t; }
  return (x + 0.05f) / (y + 0.05f);
}
// A species accent as text: kept when it reads against `bg`, ink when it does
// not. NORMAL's tan is 3.1:1 on cream, so a NORMAL title was the faintest text
// on its own card. `need` is 4.5 for size 1-2 text and 3.0 for size 3 and up.
uint16_t readableOn(uint16_t fg, uint16_t bg, float need) {
  return contrast565(fg, bg) + 0.001f >= need ? fg : UI_INK;
}

// Prints `s` centred on cx from row y, wrapping at spaces. Each line is held
// to the glass at its own height (and to maxW), so a long translation wraps
// instead of running off the circle. Returns the number of lines drawn.
int printWrapC(const char *s, int cx, int y, uint8_t sz, int maxW, uint8_t maxLines, int lineH) {
  int lines = 0;
  while (*s && lines < maxLines) {
    while (*s == ' ') s++;
    if (!*s) break;
    int avail = 2 * uiSafeHalfWidth(y + 4 * sz) - 24;
    if (avail > maxW) avail = maxW;
    int cols = avail / (6 * sz);
    if (cols < 1) cols = 1;
    int len = (int)strlen(s), take = len;
    if (take > cols) {
      take = cols;
      int sp = take;
      while (sp > 0 && s[sp] != ' ') sp--;
      if (sp > 0) take = sp;            // break at the last space that fits
    }
    char buf[48];
    if (take > (int)sizeof(buf) - 1) take = sizeof(buf) - 1;
    memcpy(buf, s, take);
    buf[take] = 0;
    gfx->setTextSize(sz);
    gfx->setCursor(cx - (int)strlen(buf) * 3 * sz, y);
    gfx->print(buf);
    s += take;
    y += lineH;
    lines++;
  }
  return lines;
}

// Like printWrapC for at most two lines, but a text that needs two splits at
// the space nearest its middle, so it never leaves one word orphaned on the
// second line ("Grows on its own when / happy").
int printWrapBalanced(const char *s, int cx, int y, uint8_t sz, int maxW, int lineH) {
  int len = (int)strlen(s);
  int avail = 2 * uiSafeHalfWidth(y + lineH + 4 * sz) - 24;
  if (avail > maxW) avail = maxW;
  int cols = avail / (6 * sz);
  if (len <= cols) return printWrapC(s, cx, y, sz, maxW, 1, lineH);
  int best = -1;
  for (int i = 1; i < len - 1; i++)
    if (s[i] == ' ' && i <= cols && len - i - 1 <= cols &&
        (best < 0 || abs(len - 2 * i) < abs(len - 2 * best))) best = i;
  if (best < 0) return printWrapC(s, cx, y, sz, maxW, 2, lineH);
  char a[48], b[48];
  snprintf(a, sizeof(a), "%.*s", best, s);
  snprintf(b, sizeof(b), "%s", s + best + 1);
  gfx->setTextSize(sz);
  gfx->setCursor(cx - (int)strlen(a) * 3 * sz, y);
  gfx->print(a);
  gfx->setCursor(cx - (int)strlen(b) * 3 * sz, y + lineH);
  gfx->print(b);
  return 2;
}

// A move's type as a cue: a dot in the type's own colour inside a 2 px ink
// ring. v13p: one dot everywhere -- the move rows, the battle cells and the
// team picker all draw this one, at TYPE_DOT_R.
void drawTypeDot(int cx, int cy, uint8_t type, int r) {
  gfx->fillCircle(cx, cy, r, UI_INK);
  gfx->fillCircle(cx, cy, r - TYPE_DOT_RING, typeColor(type));
}

// A move's power as three steps instead of "PWR 85": weak (< 60), solid
// (60-89), strong (90+). A status move shows three empty steps -- it does no
// damage. Drawn right-aligned to xRight; returns its width.
int drawPowerBar(int xRight, int y, uint8_t power, bool status) {
  uint8_t steps = status || !power ? 0 : power < 60 ? 1 : power < 90 ? 2 : 3;
  const int w = 12, h = 10, gap = 3, total = 3 * w + 2 * gap;
  for (int i = 0; i < 3; i++) {
    int x = xRight - total + i * (w + gap);
    gfx->fillRect(x, y, w, h, i < steps ? UI_INK : UI_TRACK);
    gfx->drawRect(x, y, w, h, UI_INK);
  }
  return total;
}

// Draws one move as a row: name, its type in the type's own colour, and either
// power or a STATUS marker. Shared by the moves page and the picker so a move
// looks the same wherever you meet it.
void drawMoveRow(int y, uint8_t mv, bool highlight, int16_t dex) {
  (void)dex;   // STAB used to be printed here; it is a damage detail, not a choice
  gfx->fillRoundRect(70, y, 326, 50, 12, highlight ? UI_BAR_WARN : UI_BG_DAY);
  gfx->drawRoundRect(70, y, 326, 50, 12, UI_INK);
  if (!mv) {
    gfx->setTextColor(UI_INK_SOFT);
    gfx->setTextSize(2);
    gfx->setCursor(CX - (int)strlen(T(S_MOVE_EMPTY)) * 6, y + 17);
    gfx->print(T(S_MOVE_EMPTY));
    return;
  }
  const MoveEntry &m = MOVE_TBL[mv];
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(82, y + 7);
  gfx->print(moveName(mv));
  // second line: the type as a dot plus its name, and the power as a bar --
  // all at size 2 or as shapes, where they used to be 7 px text
  drawTypeDot(89, y + 37, m.type, TYPE_DOT_R);
  gfx->setTextColor(UI_INK);
  gfx->setCursor(101, y + 30);
  gfx->print(typeName(m.type));
  drawPowerBar(384, y + 33, m.power, m.cat == MC_STATUS);
}

// card page 4: the four known moves. Tapping a slot opens the picker.
void renderCardMoves() {
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_MOVES)) * 9, 44);
  gfx->print(T(S_MOVES));
  for (int i = 0; i < MOVE_SLOTS; i++) drawMoveRow(MOVE_ROW_Y(i), pet.moves[i], false, pet.speciesId);
  gfx->setTextColor(UI_INK_SOFT);
  printWrapC(T(S_MOVE_TAP), CX, 334, 2, 360, 1, 18);
}

// Every move the species can learn by this level, so a slot can be swapped for
// anything legal -- not just the handful a level-up would have offered.
uint8_t learnableFor(int16_t dex, uint8_t lvl, uint8_t *out, uint8_t max) {
  if (dex < 1 || dex > DEX_COUNT) return 0;
  uint8_t n = learnCount(dex), w = 0;
  for (uint8_t i = 0; i < n && w < max; i++) {
    // moveUnlockLevel(), NOT learnLevel(): a TM is stored as level 0 and would
    // otherwise clear this check at level 1. That is how a level 22 Charmeleon
    // came to be offered FIRE BLAST -- the same class of bug as the level 1
    // Squirtle with SURF, in the one path that fix did not reach.
    if (moveUnlockLevel(dex, i) > lvl) continue;
    uint8_t mv = learnMove(dex, i);
    if (!mv || mv >= MOVE_COUNT) continue;
    bool dup = false;
    for (uint8_t j = 0; j < w; j++)
      if (out[j] == mv) { dup = true; break; }
    if (!dup) out[w++] = mv;
  }
  return w;
}

// The picker targets either the live pet or a banked member. A banked one keeps
// its frozen level, so it can only relearn what it could have known back then.
uint8_t learnableList(uint8_t *out, uint8_t max) {
  if (movePickParty) {
    const PartyMon &m = party.slots[movePickParty - 1];
    return learnableFor(m.dex, (uint8_t)m.level, out, max);
  }
  return pet.isEgg() ? 0 : learnableFor(pet.speciesId, pet.level(), out, max);
}

uint8_t *pickTargetMoves() {
  return movePickParty ? party.slots[movePickParty - 1].moves : pet.moves;
}
int16_t pickTargetDex() {
  return movePickParty ? party.slots[movePickParty - 1].dex : pet.speciesId;
}

#define MOVE_PICK_DOTS_Y 365
int uiMovePickDotsY() { return MOVE_PICK_DOTS_Y; }
void renderMovePick() {
  gfx->fillScreen(RGB565_BLACK);
  gfx->fillCircle(CX, CY, 231, UI_BG_DAY);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(T(S_MOVE_PICK)) * 6, 40);
  gfx->print(T(S_MOVE_PICK));

  uint8_t all[64];
  uint8_t n = learnableList(all, sizeof(all));
  uint8_t pages = n ? (n + MOVE_PICK_PER_PAGE - 1) / MOVE_PICK_PER_PAGE : 1;
  if (movePickPage >= pages) movePickPage = 0;
  for (uint8_t i = 0; i < MOVE_PICK_PER_PAGE; i++) {
    uint8_t idx = movePickPage * MOVE_PICK_PER_PAGE + i;
    if (idx >= n) break;
    // the move already in this slot is highlighted, so replacing like for like
    // is obvious rather than a guess
    drawMoveRow(MOVE_PICK_Y(i), all[idx], all[idx] == pickTargetMoves()[movePickSlot], pickTargetDex());
  }
  for (uint8_t i = 0; i < pages && pages > 1; i++) {
    // y 360..370: above the BACK pill's hit rect (y 372..466)
    if (i == movePickPage) gfx->fillCircle(CX - (pages - 1) * 13 + i * 26, MOVE_PICK_DOTS_Y, 5, UI_INK);
    else gfx->drawCircle(CX - (pages - 1) * 13 + i * 26, MOVE_PICK_DOTS_Y, 4, UI_INK);
  }
  gfx->setTextColor(UI_INK_SOFT);
  gfx->setTextSize(2);
  uiChrome();
  gfx->flush();
}

// ---------- battle ----------

// Draws a battle backdrop scaled 2x. Emitted as runs of identical indices
// rather than a write per pixel: this is flat pixel art with long horizontal
// runs, and 240x112 at 2x would otherwise be 26,880 fillRect calls a frame.
// The round bezel crops the overhang physically, so nothing is clipped here.
static void drawBackRow(const BackScene &b, int r, int y) {
  const int SC = 2;
  int x0 = CX - (b.w * SC) / 2;
  const uint8_t *row = b.idx + (uint32_t)r * b.w;
  int c = 0;
  while (c < b.w) {
    uint8_t v = row[c];
    int run = 1;
    while (c + run < b.w && row[c + run] == v) run++;
    gfx->fillRect(x0 + c * SC, y, run * SC, SC, b.pal[v]);
    c += run;
  }
}
// v13: the picture is 224 px tall and starts at y0 (30), which left a black cap
// with a hard straight edge across the top of the glass (7691 px). The rows
// above y0 are the picture's own top rows MIRRORED upward -- a reflection
// meets the picture with no seam, where a repeated row would read as a band.
#define BTL_BACK_Y0 30
static void drawBack(const BackScene &b, int y0) {
  for (int r = 0; r < b.h; r++) drawBackRow(b, r, y0 + r * 2);
  for (int k = 0; k * 2 < y0 && k < b.h; k++) drawBackRow(b, k, y0 - 2 - k * 2);
}

// Which scene: the FOE's biome, since a battle happens where it lives, and the
// same day/night split the main screen already uses.
static void drawBattleBack() {
  int16_t dex = btlFoe.dex;
  if (dex < 1 || dex > DEX_COUNT) { gfx->fillCircle(CX, CY, 231, UI_BG_DAY); return; }
  uint8_t bi = DEX_TBL[dex].biome;
  if (bi >= BACK_BIOMES) bi = 0;
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  drawBack(BACKS[bi][night ? 1 : 0], BTL_BACK_Y0);
}

// Streams a side's sprite if it is not already the one loaded. Called whenever
// a creature steps in, never per frame.
static void btlSyncSprite(uint8_t who, const Combatant &c) {
  // v13i: every foe that reaches the glass is SEEN -- the wild one, each
  // trainer's send-out and a link rival's. This is the one place all of them
  // pass through, so no foe path can be missed.
  if (who == 1) pet.markSeen(c.dex);
  int16_t key = c.dex * (c.shiny ? -1 : 1);
  if (btlPmdDex[who] == key && btlPmd[who].loaded) return;
  btlPmd[who].unload();
  btlPmdDex[who] = 0;
  if (c.dex < 1 || c.dex > DEX_COUNT) return;
  if (btlPmd[who].load(c.dex, c.shiny)) btlPmdDex[who] = key;   // NOT (uint8_t): Hoenn runs past 255
}

static void btlFreeSprites() {
  for (int i = 0; i < 2; i++) { btlPmd[i].unload(); btlPmdDex[i] = 0; }
}

// Starts a line's animation (BTL_ANIM). Exposed for the shots and the tests.
void btlAnimStart(uint8_t tag) {
  uint32_t now = millis();
  int lunge = (tag & 3) - 1, hit = ((tag >> 2) & 3) - 1, faint = ((tag >> 4) & 3) - 1;
  if (lunge >= 0) btlLungeUntil[lunge] = now + BTL_LUNGE_MS;
  if (hit >= 0) {
    btlHitFrom[hit] = now + (lunge >= 0 ? BTL_LUNGE_MS / 2 : 0);
    btlHitUntil[hit] = btlHitFrom[hit] + BTL_HIT_MS;
  }
  if (faint >= 0 && btlFaintPend[faint]) {
    btlFaintPend[faint] = false;
    btlFaintUntil[faint] = now + BTL_FAINT_MS;
  }
}
// A faint whose line never made the queue (it holds 6) still plays once the
// queue is read out, rather than leaving a fainted creature standing.
static void btlFaintFlush() {
  for (uint8_t w = 0; w < 2; w++) if (btlFaintPend[w]) btlAnimStart(BTL_ANIM(-1, -1, w));
}
// Marks a side fainted: it sinks when its "fainted" line reaches the screen.
static void btlFaintLater(uint8_t who) {
  btlFaintPend[who] = true;
  btlFaintUntil[who] = 0;
}

static void btlSay(const char *fmt, ...) {
  if (btlMsgCount >= 6) return;
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(btlMsg[btlMsgCount], sizeof(btlMsg[0]), fmt, ap);
  va_end(ap);
  btlMsgHp[btlMsgCount][0] = btlYou.hp;
  btlMsgHp[btlMsgCount][1] = btlFoe.hp;
  btlMsgAnim[btlMsgCount] = btlSayAnim;
  btlSayAnim = 0;
  btlMsgCount++;
  if (btlMsgCount == 1) { btlMsgAt = millis(); btlAnimStart(btlMsgAnim[0]); }
}

// Turns a TurnLog into narration. Everything here was already decided by the
// engine -- nothing is recomputed, so the text can never disagree with the maths.
// Picks the cue for an action from the TurnLog, so the sound can never
// disagree with what actually happened.
static void btlSfxFor(const TurnLog &lg) {
  if (lg.targetFainted) { uiSfx(SFX_FAINT); return; }
  if (lg.inflicted) { uiSfx(SFX_STATUS); return; }
  if (lg.damage && lg.effPct > 100) { uiSfx(SFX_SUPER); return; }
  if (lg.damage) {
    uiSfx(lg.move && MOVE_TBL[lg.move].cat == MC_SPEC ? SFX_BEAM : SFX_HIT);
    return;
  }
  if (lg.move && MOVE_TBL[lg.move].cat == MC_STATUS && !lg.missed) uiSfx(SFX_STATUS);
}

static void btlNarrate(const Combatant &actor, const Combatant &target, const TurnLog &lg) {
  if (lg.skipped) return;
  btlSfxFor(lg);
  int aw = &actor == &btlYou ? 0 : 1, tw = &target == &btlYou ? 0 : 1;
  // the first line of this action carries its animation
  if (lg.hurtSelf) btlSayAnim = BTL_ANIM(-1, aw, -1);
  else if (lg.damage && lg.move && aw != tw) btlSayAnim = BTL_ANIM(aw, tw, -1);
  else if (lg.damage) btlSayAnim = BTL_ANIM(-1, tw, -1);   // poison, burn: a flinch
  if (lg.hurtSelf) { btlSay(T(S_BTL_HURTSELF)); return; }
  if (lg.charged) { btlSay(T(S_BTL_USED), actor.name, moveName(lg.move)); return; }
  if (lg.move) btlSay(T(S_BTL_USED), actor.name, moveName(lg.move));
  if (lg.missed) { btlSay(T(S_BTL_MISS), actor.name); return; }
  if (lg.immune) { btlSay(T(S_BTL_IMMUNE)); return; }
  if (lg.crit) btlSay(T(S_BTL_CRIT));
  if (lg.damage && lg.effPct > 100) btlSay(T(S_BTL_SUPER));
  else if (lg.damage && lg.effPct < 100) btlSay(T(S_BTL_WEAK));
  if (lg.inflicted) {
    static const StrId AIL_STR[] = { S_AIL_PARA, S_AIL_PARA, S_AIL_BURN, S_AIL_POISON,
                                     S_AIL_SLEEP, S_AIL_FREEZE, S_AIL_CONFUSE };
    if (lg.inflicted < 7) btlSay(T(S_BTL_STATUS), target.name, T(AIL_STR[lg.inflicted]));
  }
  if (lg.targetFainted) { btlSayAnim = BTL_ANIM(-1, -1, tw); btlSay(T(S_BTL_FAINT), target.name); }
  btlSayAnim = 0;
}

// Builds one opponent through Pet, so it gets the same stat formula and the
// same learnset-driven moveset the player's creatures do.
static void foeFromSpecies(Combatant &c, int16_t dex, uint8_t lvl, uint8_t iv) {
  Pet foe;
  foe.dbgHatchAs(dex, false);
  foe.ivAtk = foe.ivDef = foe.ivSpe = foe.ivHp = iv;
  foe.ageMinutes = (uint32_t)(lvl ? lvl - 1 : 0) * MINUTES_PER_LEVEL;
  foe.relearnFromLevel();
  combatantFromPet(c, foe);
}

// Your side: the live pet first, then the banked party.
//
// Both ladders cap your LEVEL to the leader's best, so a gym is always fought
// on its own terms and grinding is never the answer -- the type chart, the
// movesets and the choices are. Hard additionally caps your team SIZE to the
// leader's, so Brock is two-on-two. The caps are applied while BUILDING the
// combatants, so nothing is ever written back to the stored creature, exactly
// like ailments.
static void buildSquad(uint8_t maxLvl, uint8_t maxCount, uint16_t mask) {
  btlSquadN = 0;
  btlSquadAt = 0;
  btlPetIn = false;
  if (maxCount > TRAINER_TEAM_MAX) maxCount = TRAINER_TEAM_MAX;
  if (!pet.isEgg() && btlSquadN < maxCount && (mask & 1)) {
    Pet tmp = pet;                       // a copy: the real pet is untouched
    if (maxLvl && tmp.level() > maxLvl)
      tmp.ageMinutes = (uint32_t)(maxLvl - 1) * MINUTES_PER_LEVEL;
    combatantFromPet(btlSquad[btlSquadN++], tmp);
    btlPetIn = true;      // the training reward goes to whoever fought for it
  }
  for (int i = 0; i < PARTY_SLOTS && btlSquadN < maxCount; i++) {
    if (party.slots[i].empty() || !(mask & (1 << (i + 1)))) continue;
    PartyMon m = party.slots[i];
    if (maxLvl && m.level > maxLvl) m.level = maxLvl;
    combatantFromParty(btlSquad[btlSquadN++], m);
  }
  if (btlSquadN) btlYou = btlSquad[0];
}

// How many you may bring: the leader's own count in hard mode, six otherwise.
// PICK_TRAINERS, not TRAINERS -- this answers for the fight being set up, so it
// must read the region the picker was opened for.
uint8_t squadCap(uint8_t idx, bool hard) {
  if (idx >= TRAINER_COUNT) return TRAINER_TEAM_MAX;   // PICK_LAN: uncapped six
  return hard ? PICK_TRAINERS[idx].count : TRAINER_TEAM_MAX;
}

// A fight against another device. The squads are already exchanged; the host
// owns resolution and the guest renders what it is sent.
void startLinkBattle() {
  if (!lan.mineN || !lan.theirsN) return;
  // Rebuilt from lan.mine, NOT from squadMask. What we fight with has to be
  // exactly what the peer was told we have -- rebuilding from the party would
  // silently diverge if anything changed between offering and starting.
  btlSquadN = 0;
  btlSquadAt = 0;
  for (uint8_t i = 0; i < lan.mineN && i < TRAINER_TEAM_MAX; i++)
    linkMonTo(btlSquad[btlSquadN++], lan.mine[i]);
  if (!btlSquadN) return;
  btlYou = btlSquad[0];
  btlLink = true;
  btlLinkHost = lan.isHost;
  btlWild = false;
  btlTrainer = -1;
  btlHard = false;
  btlFoeAt = 0;
  btlFoeSquadN = 0;
  for (uint8_t i = 0; i < lan.theirsN && i < TRAINER_TEAM_MAX; i++)
    linkMonTo(btlFoeSquad[btlFoeSquadN++], lan.theirs[i]);
  btlFoe = btlFoeSquad[0];
  btlMyAct = 0;
  btlMsgCount = 0;
  btlOver = false;
  btlWon = false;
  btlMenu = 0;
  btlWinUntil = 0;
  btlChangedSet = false;   // v13g: a new fight is a new screen, nothing to guard yet
  btlSwapWho = -1;
  lanWaitSince = 0;      // a rematch reuses this screen; the old wait is over
  lanQuitConfirm = false; btlLeaveAskedInWait = false;
  btlFaintUntil[0] = btlFaintUntil[1] = 0;
  btlFaintPend[0] = btlFaintPend[1] = false; btlHitFrom[0] = btlHitFrom[1] = 0;
  btlEnterUntil[0] = btlEnterUntil[1] = 0;
  btlHpShown[0] = btlYou.maxHp;
  btlHpShown[1] = btlFoe.maxHp;
  btlSyncSprite(0, btlYou);
  btlSyncSprite(1, btlFoe);
  audioMusic(MUS_BATTLE);
  battleOpen = true;
}

void startTrainerBattle(uint8_t idx, bool hard) {
  if (idx >= TRAINER_COUNT || pet.isEgg() || pet.ceremony != CER_NONE) return;
  uint8_t region = gymRegion % GYM_REGIONS;
  const Trainer &tr = TRAINER_SETS[region].list[idx];
  uint8_t top = 0;
  for (int k = 0; k < tr.count; k++)
    if (tr.team[k].level > top) top = tr.team[k].level;
  // BOTH ladders cap your level to the leader's best. Without it a L73 team
  // walks every trainer at 100% and the type chart never matters. Hard adds the
  // size cap on top, plus a smarter AI and better opposing IVs.
  buildSquad(top, hard ? tr.count : TRAINER_TEAM_MAX, squadMask);
  if (!btlSquadN) return;
  btlTrainer = (int8_t)idx;
  btlRegion = region;
  btlHard = hard;
  btlWild = false;
  btlFoeAt = 0;
  foeFromSpecies(btlFoe, tr.team[0].dex, tr.team[0].level, hard ? HARD_IV : EASY_IV);
  btlMsgCount = 0;
  btlOver = false;
  btlWon = false;
  btlMenu = 0;
  btlWinUntil = 0;
  btlChangedSet = false;   // v13g: a new fight is a new screen, nothing to guard yet
  btlSwapWho = -1;
  btlFaintUntil[0] = btlFaintUntil[1] = 0;
  btlFaintPend[0] = btlFaintPend[1] = false; btlHitFrom[0] = btlHitFrom[1] = 0;
  btlEnterUntil[0] = btlEnterUntil[1] = 0;
  btlHpShown[0] = btlYou.maxHp;
  btlHpShown[1] = btlFoe.maxHp;
  btlSyncSprite(0, btlYou);
  btlSyncSprite(1, btlFoe);
  audioMusic(MUS_BATTLE);
  btlLungeUntil[0] = btlLungeUntil[1] = 0;
  btlHitUntil[0] = btlHitUntil[1] = 0;
  battleOpen = true;
}

void startBattle(int16_t dex, uint8_t lvl) {
  if (pet.isEgg() || pet.ceremony != CER_NONE) return;
  if (dex < 1 || dex > DEX_COUNT) return;
  buildSquad(0, TRAINER_TEAM_MAX, 0xFFFF);
  if (!btlSquadN) return;
  // The opponent is built through Pet so it gets the same stat formula and the
  // same learnset-driven moveset the player's creature does -- no special-cased
  // "enemy" maths that could quietly diverge.
  Pet foe;
  foe.dbgHatchAs(dex, false);
  foe.ivAtk = foe.ivDef = foe.ivSpe = foe.ivHp = 20;
  foe.ageMinutes = (uint32_t)(lvl ? lvl - 1 : 0) * MINUTES_PER_LEVEL;
  foe.relearnFromLevel();
  combatantFromPet(btlFoe, foe);
  btlWild = false;
  btlMsgCount = 0;
  btlOver = false;
  btlWon = false;
  btlMenu = 0;
  btlWinUntil = 0;
  btlChangedSet = false;   // v13g: a new fight is a new screen, nothing to guard yet
  btlSwapWho = -1;
  btlFaintUntil[0] = btlFaintUntil[1] = 0;
  btlFaintPend[0] = btlFaintPend[1] = false; btlHitFrom[0] = btlHitFrom[1] = 0;
  btlEnterUntil[0] = btlEnterUntil[1] = 0;
  btlHpShown[0] = btlYou.maxHp;
  btlHpShown[1] = btlFoe.maxHp;
  btlSyncSprite(0, btlYou);
  btlSyncSprite(1, btlFoe);
  audioMusic(MUS_BATTLE);
  btlLungeUntil[0] = btlLungeUntil[1] = 0;
  btlHitUntil[0] = btlHitUntil[1] = 0;
  battleOpen = true;
}

// The guest's whole turn: copy in what the host resolved and play the same
// animations the host is playing. It runs no battle logic at all -- that is the
// entire point of one side being authoritative (see link.h).
static void btlApplyResult() {
  if (lan.resultN < sizeof(LinkResult)) { lan.resultNew = false; return; }
  LinkResult r;
  memcpy(&r, lan.result, sizeof(r));
  lan.resultNew = false;

  // The wire says "host"/"guest"; here we are always the guest, so their fields
  // are the foe's and ours are ours.
  uint32_t now = millis();
  if (r.guestIdx < btlSquadN && r.guestIdx != btlSquadAt) {
    btlSquad[btlSquadAt] = btlYou;
    btlSquadAt = r.guestIdx;
    btlYou = btlSquad[btlSquadAt];
    btlSyncSprite(0, btlYou);
    btlLungeUntil[0] = btlHitUntil[0] = btlFaintUntil[0] = btlHitFrom[0] = 0; btlFaintPend[0] = false;
    btlEnterUntil[0] = now + BTL_ENTER_MS;
  }
  if (r.hostIdx != btlFoeAt && r.hostIdx < lan.theirsN) {
    btlFoeAt = r.hostIdx;
    linkMonTo(btlFoe, lan.theirs[btlFoeAt]);
    btlHpShown[1] = btlFoe.maxHp;
    btlSyncSprite(1, btlFoe);
    btlLungeUntil[1] = btlHitUntil[1] = btlFaintUntil[1] = btlHitFrom[1] = 0; btlFaintPend[1] = false;
    btlEnterUntil[1] = now + BTL_ENTER_MS;
  }
  btlYou.hp = r.guestHp > btlYou.maxHp ? btlYou.maxHp : r.guestHp;
  btlFoe.hp = r.hostHp > btlFoe.maxHp ? btlFoe.maxHp : r.hostHp;
  btlYou.ailment = r.guestAil;
  btlFoe.ailment = r.hostAil;

  btlMsgCount = 0;
  if (r.hostMove) { if (r.guestDmg) btlSayAnim = BTL_ANIM(1, 0, -1);
                    btlSay(T(S_BTL_USED), btlFoe.name, moveName(r.hostMove)); }
  if (r.guestMove) { if (r.hostDmg) btlSayAnim = BTL_ANIM(0, 1, -1);
                     btlSay(T(S_BTL_USED), btlYou.name, moveName(r.guestMove)); }
  if (r.guestDmg || r.hostDmg) uiSfx(SFX_HIT);
  if (btlYou.fainted()) {
    btlFaintLater(0);
    btlSayAnim = BTL_ANIM(-1, -1, 0);
    btlSay(T(S_BTL_FAINT), btlYou.name);
  }
  if (btlFoe.fainted()) {
    btlFaintLater(1);
    btlSayAnim = BTL_ANIM(-1, -1, 1);
    btlSay(T(S_BTL_FAINT), btlFoe.name);
  }
  btlSayAnim = 0;
}

// Radio packets land on another task, so the guest picks them up here, once a
// frame, rather than rendering from inside an interrupt.
static void btlLinkPoll() {
  if (!btlLink) return;

  // A peer that stopped answering. Ending the fight is the only honest thing to
  // do -- there is no result coming, and pretending otherwise is the hang this
  // whole layer exists to remove.
  if (!lan.live() && !btlOver) {
    btlOver = true;
    btlWon = false;
    audioMusic(MUS_NONE);
    btlMsgCount = 0;
    btlSay("%s", T(S_LAN_GONE));
    return;
  }

  if (btlLinkHost) {
    // Our own action was latched when it was tapped; theirs arrives whenever
    // the radio manages it. Whichever is second sets the turn going.
    if (btlMyAct && lan.hasPeerAct() && !btlOver && !btlMsgCount &&
        btlSwapWho < 0) {
      uint8_t act = btlMyAct;
      btlMyAct = 0;
      if (LINK_ACT_IS_SWITCH(act)) btlSwitchTo(LINK_ACT_SLOT(act));
      else btlResolve(btlYou.moves[LINK_ACT_SLOT(act) % MOVE_SLOTS]);
    }
    return;
  }

  if (lan.resultNew) btlApplyResult();
  if (lan.state == LINK_DONE && !btlOver) {
    btlOver = true;
    btlWon = lan.youWon;
    audioMusic(btlWon ? MUS_VICTORY : MUS_NONE);
    if (btlWon) uiSfx(SFX_VICTORY);
    btlSay("%s", btlWon ? T(S_BTL_WIN) : T(S_BTL_LOSE));
    const uint8_t *rivalMac = linkNowPeerMac();
    if (rivalMac) pet.recordRivalResult(rivalMac, lan.peerName, btlWon);
  }
}

// Packs the outcome for the guest. Only the host ever calls this.
static void btlShipResult(uint8_t yourMove, uint8_t theirMove,
                          uint16_t hp0You, uint16_t hp0Foe) {
  LinkResult r = {};
  r.hostHp = btlYou.hp;   r.guestHp = btlFoe.hp;
  r.hostAil = btlYou.ailment; r.guestAil = btlFoe.ailment;
  r.hostMove = yourMove;  r.guestMove = theirMove;
  r.hostDmg = (hp0You > btlYou.hp) ? hp0You - btlYou.hp : 0;
  r.guestDmg = (hp0Foe > btlFoe.hp) ? hp0Foe - btlFoe.hp : 0;
  r.hostIdx = btlSquadAt; r.guestIdx = btlFoeAt;
  if (btlYou.fainted() || btlFoe.fainted()) r.flags |= 0x04;
  lan.sendResult((const uint8_t *)&r, (uint8_t)sizeof(r));
}

// ---------- wild battle actions ----------

// What beating a wild creature is worth. Each draw EXCLUDES every earlier one,
// so a settlement can never list the same item twice -- which would read as a
// bug rather than as luck, the same reasoning that stops rewardTraining()
// picking a stat with no headroom.
static void wildGrantDrops(bool say = true) {
  wildDropN = 0;
  uint8_t n = wildDropCount(btlHard, (uint8_t)random(100));
  for (uint8_t i = 0; i < n && i < 4; i++) {
    uint32_t total = bag.weightTotal(wildDrops, wildDropN);
    if (!total) break;
    ItemKey k = bag.weightedDrop((uint32_t)random(total), wildDrops, wildDropN);
    if (!k) break;
    bag.add(k);
    wildDrops[wildDropN++] = k;
    if (say) btlSay(T(S_FOUND_ITEM), itemEntry(k).name);   // v13k: the result's chips say it instead
  }
}

// Where a caught creature goes. It reuses the SAME slot-finding path a farewell
// uses -- party, then box, then ask -- rather than growing a second copy of it.
// CLAUDE.md's most repeated bug is a rule enforced in one path but not its
// twin, and "which slot does a creature take" is exactly that shape.
static void wildStoreCaught() {
  PartyMon m = wildToPartyMon();
  // CAUGHT, not RAISED (v13i): it counts in the Pokedex and shows in colour,
  // but the raised star waits for switchTo() to make it the live pet.
  pet.markCaught(m.dex);
  if (party.add(m) || party.boxAdd(m)) return;
  // Both full: hand it to the chooser the endings already own. endedKind is
  // only ever tested against CER_NONE by that flow, so this is the intended
  // handover and not a borrowed meaning. Through setEnded() so it is written to
  // the pet checkpoint as well -- a creature you just caught and have not yet
  // found a slot for must not evaporate on a power cut either.
  pet.setEnded(m, CER_RELEASE);
}

// Throwing a ball. Spends the turn either way: a free capture attempt every
// round would make weakening the target pointless.
static void btlThrowBall(ItemKey k) {
  if (!bag.consume(k)) { uiDeny(); return; }
  btlMenu = 0;
  btlSay(T(S_THREW), itemEntry(k).name);
  uint8_t chance = wildCaptureChance(DEX_TBL[btlFoe.dex].rarity, btlFoe.hp,
                                     btlFoe.maxHp, btlFoe.ailment != AIL_NONE,
                                     itemEntry(k).param);
  if (random(100) < chance) {
    wildCaught = true;
    btlOver = true;
    btlWon = true;
    wildStoreCaught();
    // wildStoreCaught() saves the PARTY (or the pet checkpoint, via
    // setEnded(), only in the both-full fallback) -- but the common case
    // never re-saves the live pet's OWN checkpoint here. That left it
    // several actions stale by the time anything else finally saved it,
    // which is the moment real hardware chose to have a transient NVS write
    // failure -- discovered only then, with a party-screen swap already in
    // flight, instead of here where nothing is at risk either way.
    pet.saveNow();
    audioMusic(MUS_VICTORY);
    uiSfx(SFX_VICTORY);
    // v13k (R5): the catch is the result screen (title CAUGHT!, the creature,
    // the ball it went into), after the throw's own line; the drops are chips
    btlResKind = RES_CATCH;
    btlBallUsed = (uint8_t)k;
    wildGrantDrops(false);
    return;
  }
  uiDeny();
  btlSay("%s", T(S_BROKE_FREE));
  btlResolve(0);   // move 0 = no attack, so only the foe acts
}

// A potion or a full heal, on whichever creature is out. It works on the
// Combatant, so like every ailment it is battle-only and is never written back.
static void btlUseItem(ItemKey k) {
  const ItemEntry &e = itemEntry(k);
  bool useful = (e.category == IC_HEAL) ? btlYou.hp < btlYou.maxHp
              : (e.category == IC_CURE) ? btlYou.ailment != AIL_NONE
              : false;
  if (!useful) { uiDeny(); btlSay("%s", T(S_ITEM_NOUSE)); btlMenu = 0; return; }
  if (!bag.consume(k)) { uiDeny(); return; }
  if (e.category == IC_HEAL) {
    uint32_t hp = (uint32_t)btlYou.hp + (uint16_t)e.param;
    btlYou.hp = hp > btlYou.maxHp ? btlYou.maxHp : (uint16_t)hp;
  } else {
    btlYou.ailment = AIL_NONE;
    btlYou.ailTurns = 0;
    btlYou.confuseTurns = 0;
  }
  btlMenu = 0;
  uiOk();
  btlSay(T(S_ITEM_USED), e.name);
  btlResolve(0);   // using an item costs the turn, as it does in the real games
}

// One exchange: both sides act in speed order, then burn/poison chip.
static void btlResolve(uint8_t yourMove) {
  TurnLog lg;
  // Against another device the opponent's move comes off the wire, never from
  // the AI -- and the host is the only side that runs this at all.
  uint8_t foeMove;
  bool foeSwitched = false;
  uint32_t now = millis();
  if (btlLink) {
    // Off the wire, never from the AI. A switch is carried in the same message
    // as a move, and like our own switch it costs the turn: they change, we act.
    uint8_t act = lan.pendingAct;
    if (LINK_ACT_IS_SWITCH(act)) {
      uint8_t to = LINK_ACT_SLOT(act);
      if (to < btlFoeSquadN && to != btlFoeAt && !btlFoeSquad[to].fainted()) {
        btlFoeSquad[btlFoeAt] = btlFoe;     // remember how battered it was
        btlFoeAt = to;
        btlFoe = btlFoeSquad[to];
        btlHpShown[1] = btlFoe.hp;
        btlSyncSprite(1, btlFoe);
        btlLungeUntil[1] = btlHitUntil[1] = btlFaintUntil[1] = btlHitFrom[1] = 0; btlFaintPend[1] = false;
        btlEnterUntil[1] = now + BTL_ENTER_MS;
        btlSay(T(S_BTL_SENDS), lan.peerName, btlFoe.name);
        foeSwitched = true;
      }
      foeMove = 0;
    } else {
      foeMove = btlFoe.moves[LINK_ACT_SLOT(act) % MOVE_SLOTS];
    }
    lan.pendingAct = 0;
  } else {
    foeMove = aiChooseMove(btlFoe, btlYou, btlHard);
    // A wild creature can leave. It spends its ACTION doing so rather than
    // fleeing and attacking in the same turn, so the fight simply ends -- with
    // no drops, which is what makes weakening it worth doing before it goes.
    if (btlWild && random(100) < wildFoeEscapeChance(btlFoe.hp, btlFoe.maxHp)) {
      btlOver = true;
      btlWon = false;
      audioMusic(MUS_NONE);
      btlSay(T(S_WILD_FLED), btlFoe.name);
      return;
    }
  }
  (void)foeSwitched;

  bool youFirst = battleMovesFirst(btlYou, yourMove, btlFoe, foeMove);
  Combatant *a = youFirst ? &btlYou : &btlFoe;
  Combatant *b = youFirst ? &btlFoe : &btlYou;
  uint8_t ma = youFirst ? yourMove : foeMove;
  uint8_t mb = youFirst ? foeMove : yourMove;

  uint16_t hp0You = btlYou.hp, hp0Foe = btlFoe.hp;
  battleAct(*a, *b, ma, lg);
  btlNarrate(*a, *b, lg);
  if (!b->fainted()) {
    battleAct(*b, *a, mb, lg);
    btlNarrate(*b, *a, lg);
  }
  // the lunges, flinches and faints play line by line (btlMsgAnim), not here
  if (btlLink && btlLinkHost) btlShipResult(yourMove, foeMove, hp0You, hp0Foe);
  if (!btlYou.fainted() && !btlFoe.fainted()) {
    battleEndTurn(btlYou, lg);
    if (lg.damage) btlNarrate(btlYou, btlYou, lg);
    battleEndTurn(btlFoe, lg);
    if (lg.damage) btlNarrate(btlFoe, btlFoe, lg);
  }
  // Someone went down. The replacement is NOT swapped in here -- that made the
  // change instant and read as a jump cut. Flag it, let the sprite drop out of
  // frame, and swap when the player dismisses the message.
  if (btlFoe.fainted() && btlLink && btlFoeAt + 1 < btlFoeSquadN) {
    btlFaintLater(1);
    btlSwapWho = 1;
    return;
  }
  if (btlFoe.fainted() && btlTrainer >= 0 && btlFoeAt + 1 < BTL_TRAINERS[btlTrainer].count) {
    btlFaintLater(1);
    btlSwapWho = 1;
    return;
  }
  if (btlYou.fainted() && btlSquadAt + 1 < btlSquadN) {
    btlFaintLater(0);
    btlSwapWho = 0;
    return;
  }
  if (btlFoe.fainted() || btlYou.fainted()) {
    for (uint8_t w = 0; w < 2; w++) if ((w ? btlFoe : btlYou).fainted()) btlFaintLater(w);
    btlOver = true;
    btlWon = btlFoe.fainted();
    btlNewBadge = false;
    btlTrainGain = 0;
    if (btlWon && btlTrainer >= 0 && !pet.hasBadge(btlRegion, btlTrainer, btlHard)) {
      pet.winBadge(btlRegion, btlTrainer, btlHard);
      btlNewBadge = true;
    }
    // A badge and nothing else made the ladder a one-way checklist. A win now
    // trains the creature that fought for it -- so a leader you can already
    // beat is worth returning to. It goes to the LIVE pet only: banked members
    // are frozen at the level and training they were banked with, and battling
    // already costs the live pet energy, which is what rate-limits the grind
    // without needing a cooldown.
    if (btlWon && btlTrainer >= 0 && btlPetIn) {
      // Later leaders are worth more, and hard mode is worth roughly double.
      uint8_t amt = (btlHard ? 6 + random(5) : 3 + random(3)) + btlTrainer / 3;
      btlTrainGain = pet.rewardTraining(amt, btlTrainWhich);
    }
    // Every ending shares this point before branching into wild/trainer/LAN
    // narration below (all of which `return` after it), so one call here
    // covers all of them rather than needing one per branch -- a badge win
    // already saves via winBadge()/rewardTraining(), but a wild win with no
    // catch, a loss, and a LAN result (the GUEST side especially: only the
    // host's branch below writes a rival record) had nothing else that
    // saved the live pet's own checkpoint here at all. Same reasoning as the
    // wild-catch save above: cheap and safe to do now, while nothing is at
    // risk, rather than leaving it to whatever the player does next.
    pet.saveNow();
    // v13q: only a FIRST-TIME badge makes a badge day (it shows the badge at
    // home and keeps visitors away). A rematch win is a plain victory, like a
    // wild one, so a child who replays Brock every day still gets visitors.
    lifeOnBattleEnd(btlWon, btlNewBadge ? btlTrainer : (int8_t)-1, btlRegion, btlLink);   // v13l: the reaction, and a victory day
    audioMusic(btlWon ? MUS_VICTORY : MUS_NONE);
    if (btlWon) uiSfx(SFX_VICTORY);
    // Tell the peer before anything else: if we stop here without sending, the
    // other device sits on a battle that will never take another turn.
    if (btlLink && btlLinkHost) {
      lan.sendEnd(btlWon);
      const uint8_t *rivalMac = linkNowPeerMac();
      if (rivalMac) pet.recordRivalResult(rivalMac, lan.peerName, btlWon);
    }
    if (btlLink) { btlSay("%s", btlWon ? T(S_BTL_WIN) : T(S_BTL_LOSE)); return; }
    // A wild win reports its drops as narration rather than on the win screen:
    // that screen is the badge ceremony, and it has no badge to show.
    // v13k (R5): ...and since v13k a wild win IS on it -- the result template,
    // with the drops as chips. It comes up when the fight's last line is read.
    if (btlWon && btlWild) { btlResKind = RES_WILD; wildGrantDrops(false); return; }
    if (btlWon && btlTrainer >= 0) { btlResKind = RES_GYM; btlWinUntil = millis() + 60000; return; }
    btlSay("%s", T(S_BTL_LOSE));
  }
}

// Bold: each letter struck twice, a pixel apart, one glyph at a time -- the
// shape layout_test reads back as ONE word (a second strike 1 px right of the
// same letter), where printing the whole word twice reads as two overlapping
// strings. Uses the current text colour.
static void btlPrintBold(int x, int y, int sz, const char *s) {
  gfx->setTextSize(sz);
  int adv = 6 * sz;
  char g[2] = { 0, 0 };
  for (; *s; s++, x += adv) {
    if (*s == ' ') continue;
    g[0] = *s;
    gfx->setCursor(x, y); gfx->print(g);
    gfx->setCursor(x + 1, y); gfx->print(g);
  }
}

// v13: the bar walks green -> yellow -> red at half and a quarter, as the
// games' do.
// v13c: 12 px with an 8 px fill (it was 8 with 4, and both visual gates
// flagged it), and the EMPTY part is dark, as FireRed's is: on the light
// UI_TRACK the yellow fill measured 1.08:1, the red 2.41:1 and the green
// 1.62:1, so the amount left was hard to read at exactly the moments it
// matters. On the ink groove all three keep their hue and read >= 4:1
// (green 6.0, yellow 9.0, red 4.05; btlmenu_test measures the drawn bar).
// Darkening the yellow instead would take it to a brown (#A06A08 for 3:1)
// and still leave the green failing.
#define BTL_HP_H 12
#define BTL_HP_INSET 2                 // fill = BTL_HP_H - 2 * inset = 8 px
#define BTL_HP_GROOVE UI_INK           // the empty part
#define BTL_HP_MID C565(0xF2, 0xC4, 0x2C)
uint16_t btlHpColor(uint16_t shown, uint16_t maxHp) {
  return (shown * 2 > maxHp) ? UI_BAR_OK : (shown * 4 > maxHp) ? BTL_HP_MID : UI_BAR_BAD;
}
static void btlHpBar(int x, int y, int w, const Combatant &c, uint16_t shown) {
  int fw = c.maxHp ? (w - 2 * BTL_HP_INSET) * shown / c.maxHp : 0;
  gfx->fillRoundRect(x, y, w, BTL_HP_H, 4, BTL_HP_GROOVE);
  if (fw > 0) gfx->fillRoundRect(x + BTL_HP_INSET, y + BTL_HP_INSET, fw, BTL_HP_H - 2 * BTL_HP_INSET, 3,
                                 btlHpColor(shown, c.maxHp));
}

// v13: the HP plates, on the house type scale (size 3 is for one hero a
// screen; a battle has none): the name size 2 BOLD, then the bar with the
// level -- or the status while one is active -- size 2 regular, and your own
// HP figures size 2, right-aligned. 6 px inner padding all round.
#define BTL_FOE_PW 168     // narrower: the foe stands to its right, clear of it even mid-attack
#define BTL_YOU_PW 196
#define BTL_PLATE_PAD 6
#define BTL_FOE_PX 86
#define BTL_FOE_PY 62
#define BTL_FOE_PH 46
#define BTL_YOU_PX 230
#define BTL_YOU_PY 178   // last row y 243: out of the FIGHT/BAG hit areas (y >= 244), 10 px over the band (254)
#define BTL_YOU_PH 66
#define BTL_FOE_PLATE_BOT (BTL_FOE_PY + BTL_FOE_PH)   // 108
// Air between a creature and a plate: >= 16 px (the design review measured 4).
#define BTL_SPRITE_GAP 16
// The ground each creature stands on (its feet), and the platform there.
#define BTL_FOE_GX 364
#define BTL_FOE_GY 130   // up with your plate: the foe's lunge (down-left) keeps 16 px over it
#define BTL_YOU_GX 128
#define BTL_YOU_GY 240
#define BTL_FOE_PLAT_RX 60
#define BTL_FOE_PLAT_RY 9
#define BTL_YOU_PLAT_RX 88
#define BTL_YOU_PLAT_RY 11
// The creatures' drawn size (v13): the idle pose scaled to the largest integer
// that fits these boxes, 2..5x. They were 4x of the whole canvas, 60-95 px.
#define BTL_FOE_MAXH 92
#define BTL_FOE_MAXW 96
#define BTL_YOU_MAXH (BTL_YOU_GY - BTL_FOE_PLATE_BOT - BTL_SPRITE_GAP)   // 116
#define BTL_YOU_MAXW 168
// Every battle sprite, in every animation frame (lunge, flinch, faint, the
// next one rising in, both sides), stays within r 229 of the centre: the foe's
// hurt flinch lifted VICTREEBEL from y 30 to y 3, 9% of it off the glass.
#define BTL_SPRITE_R 229
// v13: the foe keeps a margin inside that -- at 229 a tall foe (DODUO on the
// board photo) sat against the top-right bezel. The glass fit nudges it in.
#define BTL_FOE_SPRITE_R 216
uint8_t gBtlHideSprite = 0;   // bit per side; set only by tests to diff the sprite out
// The battle bag is on the panel: the bag menu, with no narration or link
// wait over it (renderBattle's own order). Its sheet, its tabs and your plate's
// place on the sheet all ask this.
bool btlBagSheetUp() {
  return battleOpen && !btlWinUntil && btlMenu == 3 && !btlMsgCount && !lanIsWaiting();
}
void btlPlateRect(uint8_t who, int *x, int *y, int *w, int *h) {
  *x = who ? BTL_FOE_PX : BTL_YOU_PX; *y = who ? BTL_FOE_PY : BTL_YOU_PY;
  *w = who ? BTL_FOE_PW : BTL_YOU_PW; *h = who ? BTL_FOE_PH : BTL_YOU_PH;
  // v13k: on the bag's sheet your plate is centred at its top, between the
  // side tabs (it ran to x 425, under the right one)
  if (!who && btlBagSheetUp()) { *x = CX - BTL_YOU_PW / 2; *y = BTLBAG_PLATE_Y; }
}
// The idle pose's drawn box, in sprite pixels.
static void pmdIdleBox(const PmdMon &m, int *cw, int *ch) {
  const PmdAct &a = m.acts[PMD_IDLE];
  int l = a.w, r = -1;
  for (int y = 0; y < a.h; y++)
    for (int x = 0; x < a.w; x++)
      if (a.data[y * a.w + x] != 0xFF) { if (x < l) l = x; if (x > r) r = x; }
  int base = a.base ? a.base : a.h;
  *cw = r >= l ? r - l + 1 : a.w;
  *ch = base - pmdIdleTopRow(m);
  if (*ch < 1) *ch = a.h;
}
uint8_t btlScaleFor(const PmdMon &m, uint8_t actId, uint8_t who) {
  if (!m.acts[PMD_IDLE].frames) return 2;
  int cw, ch;
  pmdIdleBox(m, &cw, &ch);
  int s = (who ? BTL_FOE_MAXH : BTL_YOU_MAXH) / ch, s2 = (who ? BTL_FOE_MAXW : BTL_YOU_MAXW) / cw;
  if (s2 < s) s = s2;
  if (s > 5) s = 5;
  if (s < 2) s = 2;
  // an attack frame with a big canvas gives up steps, as pmdScaleFor does
  const PmdAct &a = m.acts[actId];
  while (s > 2 && a.h * s > 300) s--;
  return (uint8_t)s;
}
static void btlPlate(const Combatant &c, uint8_t who) {
  int px, py, pw, ph;
  btlPlateRect(who, &px, &py, &pw, &ph);
  gfx->fillRoundRect(px, py, pw, ph, 10, UI_BG_DAY);
  gfx->drawRoundRect(px, py, pw, ph, 10, UI_INK);
  const int inner = pw - 2 * BTL_PLATE_PAD, tx = px + BTL_PLATE_PAD;
  gfx->setTextColor(UI_INK);
  btlPrintBold(tx, py + BTL_PLATE_PAD, 2, c.name);   // 11 letters max: 132 px
  static const StrId AIL_STR[] = { S_AIL_PARA, S_AIL_PARA, S_AIL_BURN, S_AIL_POISON,
                                   S_AIL_SLEEP, S_AIL_FREEZE, S_AIL_CONFUSE };
  char right[16];
  bool ail = c.ailment != AIL_NONE;
  if (ail) snprintf(right, sizeof(right), "%s", T(AIL_STR[c.ailment]));
  else snprintf(right, sizeof(right), "Lv.%u", c.level);
  // A status too long to leave the bar 40 px (ADDORMENTATO, 12 letters, on
  // the foe's 168 px line) keeps the 14 px height at half the width.
  int rsx = (int)strlen(right) * 12 - 2 <= inner - 48 ? 2 : 1;
  int rw = (int)strlen(right) * 6 * rsx - rsx;
  int bw = inner - rw - 8;
  const int row2 = py + BTL_PLATE_PAD + 20;          // text rows 20 px apart
  btlHpBar(tx, row2 + 1, bw, c, btlHpShown[who]);   // 12 px, centred on the size-2 text (ink row2..row2+13)
  gfx->setTextColor(ail ? UI_TEXT_BAD : UI_INK);
  gfx->setTextSize(rsx, 2);
  gfx->setCursor(tx + inner - rw, row2);
  gfx->print(right);
  if (who == 0) {                 // your own numbers, as the games do
    char hp[16];
    snprintf(hp, sizeof(hp), "%u/%u", btlHpShown[who], c.maxHp);
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(2);
    gfx->setCursor(tx + inner - ((int)strlen(hp) * 12 - 2), row2 + 20);
    gfx->print(hp);
  }
}
// The lunge's offset now: 24 px toward the other side and back, eased (a
// half sine), so it leaves and lands softly.
void btlLungeOffset(uint8_t who, uint32_t now, int *ox, int *oy) {
  *ox = *oy = 0;
  if (now >= btlLungeUntil[who]) return;
  uint32_t left = btlLungeUntil[who] - now;
  if (left > BTL_LUNGE_MS) left = BTL_LUNGE_MS;
  float a = sinf(3.14159265f * (float)(BTL_LUNGE_MS - left) / BTL_LUNGE_MS) * BTL_LUNGE_PX;
  // you stand bottom-left and lunge up-right; the foe the other way
  int dx = (int)lroundf(a * 0.89f), dy = (int)lroundf(a * 0.45f);
  *ox = who == 0 ? dx : -dx;
  *oy = who == 0 ? -dy : dy;
}
bool btlHitNow(uint8_t who, uint32_t now) {
  return now < btlHitUntil[who] && now >= btlHitFrom[who];
}
extern uint16_t gPmdSilCol;
// Will a creature actually be drawn on this side? ONE answer for the
// platform, the contact shadow and the sprite: they used to ask different
// questions, and a species with no art (SQUAWKABILLY, 931: an empty thumbnail,
// no PMD file) stood an empty platform and shadow in the scene.
bool btlSpriteDraws(uint8_t who) {
  if (btlPmd[who].has(PMD_IDLE)) return true;
  const uint8_t *th = thumbs.get((who ? btlFoe : btlYou).dex);
  if (!th) return false;
  const int n = th[0] * th[1];
  const uint8_t *d = th + 3 + th[2] * 2;
  for (int i = 0; i < n; i++) if (d[i] != 0xFF) return true;
  return false;
}
// part 0: the floor (platform and contact shadow), which stays put while the
// creature lunges or sinks; part 1: the creature.
static void btlSide(const Combatant &c, uint8_t who, uint8_t part) {
  const int gx = who ? BTL_FOE_GX : BTL_YOU_GX, gy = who ? BTL_FOE_GY : BTL_YOU_GY;
  uint32_t now = millis();
  int ox = 0, oy = 0;
  bool flash = false;
  if (now < btlFaintUntil[who]) {          // sinks out of frame as it faints
    uint32_t left = btlFaintUntil[who] - now;
    oy += (int)((BTL_FAINT_MS - left) * 70 / BTL_FAINT_MS);
  } else if (c.fainted() && !btlFaintPend[who] && btlFaintUntil[who]) {
    return;                                // gone (and replaced, or the fight is over)
  }
  if (now < btlEnterUntil[who]) {          // and the next one rises into place
    uint32_t left = btlEnterUntil[who] - now;
    oy += (int)(left * 70 / BTL_ENTER_MS);
  }
  int lx, ly;
  btlLungeOffset(who, now, &lx, &ly);
  ox += lx; oy += ly;
  int shake = 0;
  if (btlHitNow(who, now)) {
    uint32_t e = now - btlHitFrom[who];
    shake = ((e / 40) % 2) ? 4 : -4;       // shake +-4 px, applied after the glass fit
    flash = e < 60 || (e >= 120 && e < 180);   // white twice
  }
  if (!btlSpriteDraws(who)) return;          // nothing to stand: no floor either
  if (part == 0) {
    if (!(gBtlHideSprite & (1 << who))) {
      if (who) uiGroundPlatform(gx, gy, BTL_FOE_PLAT_RX, BTL_FOE_PLAT_RY, 253);
      else uiGroundPlatform(gx, gy, BTL_YOU_PLAT_RX, BTL_YOU_PLAT_RY, 253);
      uiGroundShadow(gx, gy, who ? 50 : 64, 0, 465);
    }
    return;
  }
  if (gBtlHideSprite & (1 << who)) return;   // tests: the frame without this sprite
  // Real PMD playback when the sprite streamed: attack while lunging, hurt
  // while flinching, idle otherwise. `has()` guards every one, because not
  // every species ships every action -- falling through to idle, and to the
  // flat thumbnail if the sprite is missing entirely (no SD).
  if (btlPmd[who].has(PMD_IDLE)) {
    uint8_t act = PMD_IDLE;
    bool loop = true;
    uint32_t t = now;
    if (btlHitNow(who, now) && btlPmd[who].has(PMD_HURT)) {
      act = PMD_HURT; loop = false; t = now - btlHitFrom[who];
    } else if (now < btlLungeUntil[who] && btlPmd[who].has(PMD_ATTACK)) {
      act = PMD_ATTACK; loop = false; t = now - (btlLungeUntil[who] - BTL_LUNGE_MS);
    }
    uint8_t sc = btlScaleFor(btlPmd[who], act, who);
    int feet = gy + oy;
    if (act == PMD_ATTACK) {
      // The attack keeps the idle pose's size and stands on the same ground:
      // PMD's attack canvases are taller (a smaller scale) and many leap
      // within them -- CHARIZARD's rose ~80 px, over the foe's plate. The
      // lunge above is the movement; the frame's lowest pixel stays on the
      // ground line it would have stood on.
      sc = btlScaleFor(btlPmd[who], PMD_IDLE, who);
      const PmdAct &a = btlPmd[who].acts[act];
      const uint8_t *fr = a.data + (uint32_t)pmdFrameAt(a, t, loop) * a.w * a.h;
      int lb = -1;
      for (int r = a.h - 1; r >= 0 && lb < 0; r--)
        for (int c = 0; c < a.w; c++) if (fr[r * a.w + c] != 0xFF) { lb = r; break; }
      if (lb >= 0) feet += ((a.base ? a.base : a.h) - 1 - lb) * sc;
    }
    // the shake goes on after the fit: the fit pulls a foe near the bezel
    // back in, and ate most of a +-4 px shake (measured -2/+1)
    gPmdSilCol = UI_WHITE; gPmdPostDx = shake;
    drawPmdActS(btlPmd[who], act, gx + ox, feet, t, loop, flash, sc,
                who ? BTL_FOE_SPRITE_R : BTL_SPRITE_R);
    gPmdSilCol = INK_K; gPmdPostDx = 0;
    return;
  }
  const uint8_t *th = thumbs.get(c.dex);
  if (!th) return;
  drawThumbR(th, gx - 44 + ox + shake, gy - 88 + oy, 3, flash, who ? BTL_FOE_SPRITE_R : BTL_SPRITE_R);   // its 88 px cell, feet on the ground
}
// Where a hit lands: on the target, a little toward the attacker.
void btlImpactPoint(uint8_t target, int *x, int *y) {
  if (target) { *x = BTL_FOE_GX - 22; *y = BTL_FOE_GY - 40; }
  else { *x = BTL_YOU_GX + 26; *y = BTL_YOU_GY - 52; }
}
// The burst at the contact point for the first BTL_BURST_MS of a hit: a
// orange star with an ink rim that grows from 10 to 22 px, drawn with the gfx
// primitives (they report to fbOp), ~40 px square, well inside the glass.
static void btlBurst(uint8_t target, uint32_t now) {
  if (!btlHitFrom[target] || !btlHitNow(target, now)) return;
  uint32_t e = now - btlHitFrom[target];
  if (e >= BTL_BURST_MS) return;
  int cx, cy;
  btlImpactPoint(target, &cx, &cy);
  float R = 10.0f + 12.0f * e / BTL_BURST_MS, r = R * 0.45f;
  int px[16], py[16];
  for (int k = 0; k < 16; k++) {
    float a = k * 3.14159265f / 8 + 0.2f;
    float rr = (k % 2) ? r : R;
    px[k] = cx + (int)lroundf(cosf(a) * rr); py[k] = cy + (int)lroundf(sinf(a) * rr);
  }
  for (int k = 0; k < 16; k++) gfx->fillTriangle(cx, cy, px[k], py[k], px[(k + 1) % 16], py[(k + 1) % 16], C565(0xFF, 0xB8, 0x30));
  for (int k = 0; k < 16; k++) gfx->drawLine(px[k], py[k], px[(k + 1) % 16], py[(k + 1) % 16], UI_INK);
}

// Bars drain rather than snap: a hit that removes half your health should be
// visible as it happens, not as a value that was already different.
static void btlEaseBars() {
  uint16_t real[2] = { btlYou.hp, btlFoe.hp };
  if (btlMsgCount) {                      // the line on screen decides (v13)
    if (millis() - btlMsgAt < BTL_DRAIN_DELAY_MS) return;
    real[0] = btlMsgHp[0][0]; real[1] = btlMsgHp[0][1];
  }
  for (int i = 0; i < 2; i++) {
    int diff = (int)real[i] - (int)btlHpShown[i];
    if (!diff) continue;
    int step = diff / 4;
    if (!step) step = diff > 0 ? 1 : -1;
    btlHpShown[i] = (uint16_t)((int)btlHpShown[i] + step);
  }
}

// v13k (NAVSYS 6 = A, R5): ONE result template for every outcome -- the
// link win's layout (renderLan LINK_DONE): a size-3 title at y 54, one size-2
// line at y 96, one picture at y 190, one green OK, and BACK in the strip.
// What the win was worth beyond the picture is a row of reward chips (a white
// pill, 1 px ink rim, a 28 px icon and a size-2 figure), not more lines.
#define RES_TITLE_Y 54
#define RES_LINE_Y 96
#define RES_PIC_Y 190
#define RES_OK_X 120        // the link result's AGAIN button (LAN_AGAIN_*), as OK
#define RES_OK_Y 290
#define RES_OK_W 226
#define RES_OK_H 56
#define RES_CHIP_H 36
#define RES_CHIP_GYM_Y 270
#define RES_CHIP_WILD_Y 262
// A chip's width for its text: icon 28, 8 gap, the text, 12 px each side.
int resChipW(const char *text) { return 12 + 28 + 8 + (int)strlen(text) * 12 + 12; }
static void btlMenuIcon(int i, int cx, int cy, bool off);   // the battle menu's icons, below
// icon: 0 badge (the region's first, small), 1..3 the stat trained (ATK, DEF,
// SPEED), 10+k an item (k an ItemKey).
static void resStatIcon(int which, int cx, int cy) {
  // the TRAINING screen's own pictures (and NAVSYS_6_a_gym's): one stat, one
  // picture everywhere -- the RUN arrow meant "flee", not "speed"
  if (which == 0) iconFist(cx, cy);         // ATK
  else if (which == 2) iconWing(cx, cy);    // SPEED: the blue wing
  else iconShield(cx, cy);                  // DEF
}
void drawResChip(int cx, int cy, int icon, const char *text) {
  int w = resChipW(text), x = cx - w / 2, y = cy - RES_CHIP_H / 2;
  gfx->fillRoundRect(x, y, w, RES_CHIP_H, RES_CHIP_H / 2, UI_WHITE);
  gfx->drawRoundRect(x, y, w, RES_CHIP_H, RES_CHIP_H / 2, UI_INK);
  int icx = x + 12 + 14;
  if (icon == 0) {
    uint8_t reg = btlRegion < BADGE_REGIONS ? btlRegion : 0;
    drawGymBadge(reg, 0, icx, cy, false, UI_WHITE);   // the badge shape, grey: "badges"
  } else if (icon < 10) {
    resStatIcon(icon - 1, icx, cy);
  } else {
    drawItemIcon((uint8_t)(icon - 10), icx, cy);
  }
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(x + 12 + 28 + 8, cy - 7);
  gfx->print(text);
}
// The drops of a wild win or a catch as chips, one per kind of item, centred
// on a row: "x1", "x2"...
static void drawDropChips(int cy) {
  uint8_t kinds[4], counts[4], n = 0;
  for (uint8_t i = 0; i < wildDropN; i++) {
    uint8_t k = wildDrops[i], j = 0;
    while (j < n && kinds[j] != k) j++;
    if (j == n) { if (n == 2) continue; kinds[n] = k; counts[n] = 0; n++; }   // two chips at most
    counts[j]++;
  }
  if (!n) return;
  char t[2][8]; int w[2], total = 0;
  for (uint8_t j = 0; j < n; j++) { snprintf(t[j], sizeof t[j], "x%u", counts[j]); w[j] = resChipW(t[j]); total += w[j]; }
  total += (n - 1) * 12;
  int x = CX - total / 2;
  for (uint8_t j = 0; j < n; j++) { drawResChip(x + w[j] / 2, cy, 10 + kinds[j], t[j]); x += w[j] + 12; }
}
// The creature of a wild result, standing at the picture's place.
static void drawResCreature(int cx) {
  const uint8_t *th = (btlFoe.dex > 0 && btlFoe.dex <= DEX_COUNT) ? thumbs.get(btlFoe.dex) : nullptr;
  // filled to the picture's box like WILD's starters (drawThumbFit caps at 2x,
  // which left a small creature a speck under a 3x badge's place)
  if (th) drawThumbCell(th, cx - 52, RES_PIC_Y - 48, 104, 96, 0 /* DEXC_COLOUR */);
}
void resOkRect(int *x, int *y, int *w, int *h) { *x = RES_OK_X; *y = RES_OK_Y; *w = RES_OK_W; *h = RES_OK_H; }

void renderWin() {
  gfx->fillScreen(RGB565_BLACK);
  gfx->fillCircle(CX, CY, 231, UI_BG_DAY);
  const char *title = T(btlResKind == RES_CATCH ? S_CAUGHT_TITLE : S_BTL_WIN);
  gfx->setTextColor(UI_TEXT_WARN);
  gfx->setTextSize(3);
  gfx->setCursor(CX - (int)strlen(title) * 9, RES_TITLE_Y);
  gfx->print(title);

  char l[40];
  if (btlResKind == RES_GYM) snprintf(l, sizeof(l), T(S_BTL_BEAT), BTL_TRAINERS[btlTrainer].name);
  else if (btlResKind == RES_CATCH) snprintf(l, sizeof(l), T(S_CAUGHT), btlFoe.name);
  else snprintf(l, sizeof(l), T(S_BTL_BEAT), btlFoe.name);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(l) * 6, RES_LINE_Y);
  gfx->print(l);

  if (btlResKind == RES_GYM) {
    // the badge, large, with the hard-mode halo if that is how it was won
    if (btlTrainer < TRAINER_GYMS) {
      int by = RES_PIC_Y;
      if (btlHard) {
        // the 7b hard ring, as on ME's badges: deep gold outside, lit gold inside
        // (one meaning, one colour; the old 0xFEA0/0xFF60 was ~1.1:1 on cream)
        for (int r = 62; r >= 56; r--) gfx->drawCircle(CX, by, r, r >= 59 ? BADGE_HALO_DEEP : BADGE_HALO_LIT);
      }
      const BadgeArt *a = badgeArtFor(btlRegion, btlTrainer);
      if (a) {
        for (int r = 0; r < BADGE_PX; r++)
          for (int c = 0; c < BADGE_PX; c++) {
            uint8_t v = a->idx[r * BADGE_PX + c];
            if (v == 0xFF) continue;
            // 3x, so it reads as a prize rather than a list entry
            gfx->fillRect(CX - BADGE_PX * 3 / 2 + c * 3, by - BADGE_PX * 3 / 2 + r * 3,
                          3, 3, a->pal[v]);
          }
      } else {
        // This region has no badge art. Say so with a plain medal in the leader's
        // type colour rather than borrowing another region's badge.
        const Trainer &tr = TRAINER_SETS[btlRegion % GYM_REGIONS].list[btlTrainer];
        gfx->fillCircle(CX, by, 26, typeColor(tr.type));
        gfx->drawCircle(CX, by, 26, UI_INK);
        char n[4];
        snprintf(n, sizeof(n), "%u", (unsigned)(btlTrainer + 1));
        gfx->setTextSize(3);
        gfx->setTextColor(typeColorIsLight(tr.type) ? UI_INK : UI_WHITE);
        gfx->setCursor(CX - (int)strlen(n) * 9, by - 11);
        gfx->print(n);
      }
    }
    // chips: the region's badges (3/8), and the training the win was worth
    // (+N in the trained stat) or MAX when there was nowhere left to train
    char bc[8];
    snprintf(bc, sizeof bc, "%u/%u", (unsigned)pet.badgeCountIn(btlRegion, btlHard), (unsigned)TRAINER_GYMS);
    bool stat = btlTrainGain || (btlPetIn && btlTrainer >= 0);
    if (stat) {
      char tg[8];
      if (btlTrainGain) snprintf(tg, sizeof tg, "+%u", (unsigned)btlTrainGain);
      else snprintf(tg, sizeof tg, "MAX");
      drawResChip(CX - 64, RES_CHIP_GYM_Y, 0, bc);
      drawResChip(CX + 70, RES_CHIP_GYM_Y, 1 + btlTrainWhich % 3, tg);
    } else {
      drawResChip(CX, RES_CHIP_GYM_Y, 0, bc);
    }
  } else if (btlResKind == RES_CATCH) {
    drawResCreature(CX);
    drawItemIcon(btlBallUsed ? btlBallUsed : (uint8_t)IT_POKEBALL, CX + 84, 222);   // the ball it went into, clear of the creature's box
    drawDropChips(RES_CHIP_WILD_Y);
  } else {
    drawResCreature(CX);
    drawDropChips(RES_CHIP_WILD_Y);
  }

  // one green OK (any tap still leaves, as the win screen always did)
  gfx->fillRoundRect(RES_OK_X, RES_OK_Y, RES_OK_W, RES_OK_H, 12, UI_BAR_OK);
  gfx->drawRoundRect(RES_OK_X, RES_OK_Y, RES_OK_W, RES_OK_H, 12, UI_INK);
  gfx->drawRoundRect(RES_OK_X + 1, RES_OK_Y + 1, RES_OK_W - 2, RES_OK_H - 2, 11, UI_INK);
  gfx->setTextColor(UI_INK);
  btlPrintBold(CX - (int)strlen(T(S_OK_BTN)) * 6, RES_OK_Y + 20, 2, T(S_OK_BTN));
  uiChrome();
  gfx->flush();
}

// A battle cell's main text at size 2: one line when it fits the cell, else
// wrapped at a space (or cut) onto a second line. Returns the lines used.
int btlCellText(int x, int y, const char *s) {
  const int cols = (BTL_CELL_W - 16) / 12;   // 12 characters at size 2
  gfx->setTextSize(2);
  int len = (int)strlen(s);
  if (len <= cols) {
    btlPrintBold(x + 8, y + 7, 2, s);   // v13: the cell's name bold, as the menu's labels
    return 1;
  }
  int cut = cols;
  while (cut > 0 && s[cut] != ' ') cut--;
  if (cut <= 0) cut = cols;
  char a[16], b[16];
  int la = cut < 15 ? cut : 15;
  memcpy(a, s, la); a[la] = 0;
  const char *rest = s + cut;
  while (*rest == ' ') rest++;
  int lb = (int)strlen(rest);
  if (lb > cols) lb = cols;
  memcpy(b, rest, lb); b[lb] = 0;
  btlPrintBold(x + 8, y + 5, 2, a);
  btlPrintBold(x + 8, y + 23, 2, b);
  return 2;
}

// A count or HP figure in the cell's bottom-right corner, size 2.
// A fainted squad member's mark on its switch cell: a red inner rim and a
// red FNT chip in the HP corner, white text (6:1 on UI_TEXT_BAD).
#define BTL_FNT_W 50
#define BTL_FNT_H 22
void btlFaintChipRect(int x, int y, int *cx, int *cy, int *cw, int *ch) {
  *cw = BTL_FNT_W; *ch = BTL_FNT_H;
  *cx = x + BTL_CELL_W - 8 - BTL_FNT_W; *cy = y + BTL_CELL_H - 8 - BTL_FNT_H;
}
void drawBtlFaintMark(int x, int y) {
  gfx->drawRoundRect(x + 2, y + 2, BTL_CELL_W - 4, BTL_CELL_H - 4, 8, UI_TEXT_BAD);
  gfx->drawRoundRect(x + 3, y + 3, BTL_CELL_W - 6, BTL_CELL_H - 6, 7, UI_TEXT_BAD);
  int cx, cy, cw, ch; btlFaintChipRect(x, y, &cx, &cy, &cw, &ch);
  gfx->fillRoundRect(cx, cy, cw, ch, ch / 2, UI_TEXT_BAD);
  gfx->setTextColor(UI_WHITE);
  gfx->setTextSize(2);
  gfx->setCursor(cx + (cw - 35) / 2, cy + (ch - 14) / 2);
  gfx->print("FNT");
}
void btlCellCorner(int x, int y, const char *s) {
  gfx->setTextSize(2);
  gfx->setCursor(x + BTL_CELL_W - 8 - (int)strlen(s) * 12, y + BTL_CELL_H - 19);
  gfx->print(s);
}

// Original icons drawn from primitives (no sprites), 28 px square, centred
// on (cx, cy): an impact burst, a satchel, three friends, a running arrow.
// A child who cannot read yet picks by these and the colour.
// `off`: the cell is disabled (the link bag). The icon still draws -- a
// pre-reader finds BAG by its picture whether or not it works today -- as an
// outline in the disabled ink over the disabled fill, never in colour.
static void btlMenuIcon(int i, int cx, int cy, bool off = false) {
  const uint16_t INK = off ? UI_DISABLED_TEXT : UI_INK;
  auto paint = [off](uint16_t c) -> uint16_t { return off ? UI_TRACK : c; };
  if (i == 0) {                                   // FIGHT: an 8-point burst
    int ox[16], oy[16];
    for (int k = 0; k < 16; k++) {
      float a = k * 3.14159265f / 8 - 3.14159265f / 2;
      float r = (k % 2) ? 6.0f : 14.0f;
      ox[k] = cx + (int)lroundf(cosf(a) * r); oy[k] = cy + (int)lroundf(sinf(a) * r);
    }
    for (int k = 0; k < 16; k++) gfx->fillTriangle(cx, cy, ox[k], oy[k], ox[(k + 1) % 16], oy[(k + 1) % 16], paint(C565(0xFF, 0xE8, 0x70)));
    for (int k = 0; k < 16; k++) gfx->drawLine(ox[k], oy[k], ox[(k + 1) % 16], oy[(k + 1) % 16], INK);
  } else if (i == 1) {                            // BAG: a satchel with a handle
    gfx->fillRoundRect(cx - 8, cy - 14, 16, 12, 5, INK);
    gfx->fillRoundRect(cx - 4, cy - 10, 8, 8, 3, paint(BTLM_FILL[1]));
    gfx->fillRoundRect(cx - 14, cy - 6, 28, 20, 6, paint(C565(0x9A, 0x62, 0x30)));
    gfx->drawRoundRect(cx - 14, cy - 6, 28, 20, 6, INK);
    gfx->fillRect(cx - 14, cy, 28, 3, INK);           // the flap
    gfx->fillRect(cx - 3, cy, 6, 7, paint(C565(0xF8, 0xE0, 0x80)));
    gfx->drawRect(cx - 3, cy, 6, 7, INK);
  } else if (i == 2) {                            // PARTY: three friends
    const int hx[3] = { cx - 9, cx + 9, cx }, hy[3] = { cy - 3, cy - 3, cy - 6 };
    const int hr[3] = { 5, 5, 6 };
    for (int k = 0; k < 3; k++) {
      gfx->fillRoundRect(hx[k] - hr[k] - 2, hy[k] + hr[k] + 1, 2 * hr[k] + 5, 8, 4, paint(UI_WHITE));
      gfx->drawRoundRect(hx[k] - hr[k] - 2, hy[k] + hr[k] + 1, 2 * hr[k] + 5, 8, 4, INK);
      gfx->fillCircle(hx[k], hy[k], hr[k], paint(UI_WHITE));
      gfx->drawCircle(hx[k], hy[k], hr[k], INK);
    }
  } else {                                        // RUN: an arrow with speed lines
    gfx->fillRect(cx - 3, cy - 4, 10, 9, INK);
    gfx->fillTriangle(cx + 5, cy - 11, cx + 5, cy + 11, cx + 15, cy, INK);
    gfx->fillRect(cx - 15, cy - 9, 9, 3, INK);
    gfx->fillRect(cx - 16, cy - 1, 10, 3, INK);
    gfx->fillRect(cx - 15, cy + 7, 9, 3, INK);
  }
}

// The narration box (v13): the shared dialog look -- white paper, an ink
// rule, an 18 px radius, size-2 text -- and a size-2 down-triangle where
// "tap..." was, the same mark the BACK pill uses. Wholly on the glass.
#define BTL_MSG_X 72
#define BTL_MSG_Y 266
#define BTL_MSG_W 322
#define BTL_MSG_H 122
#define BTL_MSG_R 18
void btlMsgBoxRect(int *x, int *y, int *w, int *h) { *x = BTL_MSG_X; *y = BTL_MSG_Y; *w = BTL_MSG_W; *h = BTL_MSG_H; }
static void btlMsgBox() {
  gfx->fillRoundRect(BTL_MSG_X, BTL_MSG_Y, BTL_MSG_W, BTL_MSG_H, BTL_MSG_R, UI_WHITE);
  gfx->drawRoundRect(BTL_MSG_X, BTL_MSG_Y, BTL_MSG_W, BTL_MSG_H, BTL_MSG_R, UI_INK);
}
static void btlTapMark() {
  int y = BTL_MSG_Y + BTL_MSG_H - 22;
  gfx->fillTriangle(CX - 7, y, CX + 7, y, CX, y + 10, UI_INK);
}

void renderBattle() {
  if (btlWinUntil) { renderWin(); return; }
  btlEaseBars();
  gfx->fillScreen(RGB565_BLACK);
  drawBattleBack();
  // the lower band stays flat so the move grid and the HP text keep their
  // contrast against it
  gfx->fillRect(0, 254, 466, 212, UI_BG_DAY);

  // The floors, then the creatures, then the plates -- except a creature
  // mid-lunge, which is drawn over the plates (it used to vanish behind the
  // foe's plate on the way in). Then the burst where the hit lands.
  uint32_t nowB = millis();
  // the switch sheet (v13c) covers your side: it is not drawn at all
  // v13k: and so does the bag's (its plate is drawn on the sheet)
  bool mine = !((btlMenu == 2 || btlMenu == 3) && !btlMsgCount && !lanIsWaiting());
  btlSide(btlFoe, 1, 0);
  if (mine) btlSide(btlYou, 0, 0);
  bool lunging[2] = { nowB < btlLungeUntil[0], nowB < btlLungeUntil[1] };
  if (!lunging[1]) btlSide(btlFoe, 1, 1);   // the foe's sprite top-right, its plate top-left
  if (!lunging[0] && mine) btlSide(btlYou, 0, 1);   // yours bottom-left, your plate bottom-right
  btlPlate(btlFoe, 1);
  if (mine) btlPlate(btlYou, 0);
  if (lunging[1]) btlSide(btlFoe, 1, 1);
  if (lunging[0] && mine) btlSide(btlYou, 0, 1);
  btlBurst(1, nowB);
  btlBurst(0, nowB);

  // Waiting on the other device. Without this the screen is identical to the
  // one where it is your turn, so a tap that has been sent and a tap that was
  // never registered look exactly the same.
  bool lanWait = lanIsWaiting();
  if (lanWait) {
    if (!lanWaitSince) lanWaitSince = millis();
  } else {
    lanWaitSince = 0;
    // the dialog cannot outlive the wait it belongs to (RUN's own ask, v13g,
    // belongs to the menu and stays)
    if (btlLeaveAskedInWait) { lanQuitConfirm = false; btlLeaveAskedInWait = false; }
  }
  if (lanWait && !btlMsgCount) {
    btlMsgBox();
    gfx->setTextColor(UI_INK_SOFT);
    gfx->setTextSize(2);
    const char *w = T(S_LAN_WAITFOE);
    gfx->setCursor(CX - (int)strlen(w) * 6, BTL_GRID_Y + 48);
    gfx->print(w);
    // BTL_BACK_X/Y is unused space at this menu level (drawBtlBack() is only
    // called from the OTHER btlMenu branches below) -- reused here rather than
    // claiming new geometry for a button that only appears sometimes.
    if (millis() - lanWaitSince >= LAN_QUIT_AFTER_MS) {
      gfx->fillRoundRect(BTL_BACK_X, BTL_BACK_Y, BTL_BACK_W, BTL_BACK_H, 11, UI_BAR_WARN);
      gfx->drawRoundRect(BTL_BACK_X, BTL_BACK_Y, BTL_BACK_W, BTL_BACK_H, 11, UI_INK);
      gfx->setTextColor(UI_INK);
      gfx->setTextSize(2);
      const char *qb = T(S_LAN_QUIT);
      gfx->setCursor(CX - (int)strlen(qb) * 6, BTL_BACK_Y + 14);
      gfx->print(qb);
    }
  } else if (btlMsgCount) {            // narration takes over the menu area
    btlMsgBox();
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(2);
    char lines[3][25] = {{0}};
    const char *p = btlMsg[0];
    uint8_t lineCount = 0;
    while (*p && lineCount < 3) {
      while (*p == ' ') p++;
      int take = (int)strlen(p);
      if (take > 24) take = 24;
      if (p[take] && p[take] != ' ') {
        int word = take;
        while (word > 0 && p[word] != ' ') word--;
        if (word > 0) take = word;
      }
      memcpy(lines[lineCount], p, take);
      lines[lineCount][take] = 0;
      p += take;
      lineCount++;
    }
    // up to three lines, centred in the box above the tap mark
    int firstY = BTL_MSG_Y + 16 + (3 - lineCount) * 12;
    for (uint8_t i = 0; i < lineCount; i++) {
      gfx->setCursor(CX - (int)strlen(lines[i]) * 6, firstY + i * 24);
      gfx->print(lines[i]);
    }
    btlTapMark();
  } else if (btlMenu == 0) {
    // Four options on the 2x2 grid: FIGHT and BAG on top, POKEMON and RUN
    // below. FIGHT used to be a full-width row, which left nowhere for the bag;
    // all four now reuse the move grid's cells and so inherit its padded hit
    // areas -- the same padding that fixed POKEMON being hard to press.
    const char *opt[4] = { T(S_FIGHT), T(S_BAG), T(S_BTL_SWITCH), T(S_BTL_RUN) };
    for (int i = 0; i < 4; i++) {
      int x, y, w, h;
      btlMenuCellRect(i, &x, &y, &w, &h);
      // The bag is dead in a link fight: an item the peer was never told about
      // would desync the two devices, and the host is authoritative.
      bool live = !(i == 1 && btlLink);
      gfx->fillRoundRect(x, y, w, h, 16, live ? BTLM_FILL[i] : UI_TRACK);
      gfx->drawRoundRect(x, y, w, h, 16, live ? UI_INK : UI_DISABLED_TEXT);
      gfx->drawRoundRect(x + 1, y + 1, w - 2, h - 2, 15, live ? UI_INK : UI_DISABLED_TEXT);
      // a 28 px icon over the word, 8 px apart, the pair centred in the cell
      const int stack = BTLM_ICON + 8 + 14, top = y + (h - stack) / 2;
      btlMenuIcon(i, x + w / 2, top + BTLM_ICON / 2, !live);
      // the word size 2 bold, the house scale (the same as the move names)
      int n = (int)strlen(opt[i]);
      int tw = n * 12 - 1;
      gfx->setTextColor(live ? UI_INK : UI_DISABLED_TEXT);   // the house disabled ink: #838183 on the track was 2.59:1; this is 4.67:1
      btlPrintBold(x + (w - tw) / 2, top + BTLM_ICON + 8, 2, opt[i]);
    }
  } else if (btlMenu == 3) {
    // v13k: the bag's sheet over your side, your plate on it, then the items
    gfx->fillRect(0, BTLBAG_SHEET_Y, 466, 466 - BTLBAG_SHEET_Y, UI_BG_DAY);
    drawBtlBack();
    btlPlate(btlYou, 0);
    // The battle bag: balls and medicine, never vitamins -- training is
    // permanent and belongs to the care sim.
    uint8_t shown = 0;
    if (btlBagPage >= btlBagPages()) btlBagPage = 0;
    for (int cell = 0; cell < BTLBAG_PER_PAGE; cell++) {
      int item = btlBagCellItem(cell);
      if (item == BTLBAG_NONE) continue;
      int x, y, w, h; btlBagCellRect(cell, &x, &y, &w, &h);
      ItemKey k = (ItemKey)item;
      bool live = btlBagLive(k);   // a ball needs a wild target
      gfx->fillRoundRect(x, y, w, h, 10, live ? UI_BG_DAY : UI_TRACK);
      gfx->drawRoundRect(x, y, w, h, 10, live ? UI_INK : UI_DISABLED_TEXT);
      // the picture top-left, in its own colours either way (no faded art);
      // the count in the bottom-right corner, as on every battle cell
      const int icx = x + 6 + ITEM_DISC_R, icy = y + 6 + ITEM_DISC_R;
      drawItemIcon(k, icx, icy);
      uint16_t ink = live ? UI_INK : UI_DISABLED_TEXT;   // the house disabled ink: 4.67:1 on the track
      gfx->setTextColor(ink);
      char cnt[8];
      snprintf(cnt, sizeof(cnt), "x%u", bag.count(k));
      gfx->setTextSize(2);
      gfx->setCursor(x + w - 8 - ((int)strlen(cnt) * 12 - 2), y + h - 8 - 14);
      gfx->print(cnt);
      // the name beside the picture, a word a line (two at most), bold
      const char *nm = itemEntry(k).name;
      char l1[16], l2[16] = "";
      const char *sp = strchr(nm, ' ');
      if (sp) { snprintf(l1, sizeof l1, "%.*s", (int)(sp - nm), nm); snprintf(l2, sizeof l2, "%s", sp + 1); }
      else snprintf(l1, sizeof l1, "%s", nm);
      const int tx = x + 6 + 2 * ITEM_DISC_R + 6, room = x + w - 6 - tx;
      const int lines = l2[0] ? 2 : 1, ty0 = icy - (lines * 14 + (lines - 1) * 6) / 2;
      for (int li = 0; li < lines; li++) {
        const char *t = li ? l2 : l1;
        int st = fitStep((int)strlen(t), room);
        gfx->setTextColor(ink);
        if (st == 0) btlPrintBold(tx, ty0 + li * 20, 2, t);
        else printFit(t, tx, ty0 + li * 20, st);
      }
      shown++;
    }
    if (!shown) {
      gfx->setTextColor(UI_INK_SOFT);
      gfx->setTextSize(2);
      gfx->setCursor(CX - (int)strlen(T(S_BAG_EMPTY)) * 6, BTLBAG_Y0 + 60);
      gfx->print(T(S_BAG_EMPTY));
    }
    uiDrawRimPageTabs();   // v13k R1: the side tabs page the bag (wrap)
  } else if (btlMenu == 2) {
    // the sheet over your side, then the whole squad on it (v13c: all six)
    gfx->fillRect(0, BTL_SW_SHEET_Y, 466, 466 - BTL_SW_SHEET_Y, UI_BG_DAY);
    drawBtlBack();
    // who to bring on instead; the current one and anything fainted is inert
    for (uint8_t i = 0; i < btlSquadN && i < BTL_SW_SLOTS; i++) {
      int x, y, w, h;
      btlSwitchCellRect(i, &x, &y, &w, &h);
      const Combatant &m = (i == btlSquadAt) ? btlYou : btlSquad[i];
      bool usable = (i != btlSquadAt) && !m.fainted();
      gfx->fillRoundRect(x, y, BTL_CELL_W, BTL_CELL_H, 10, usable ? UI_BG_DAY : UI_TRACK);
      gfx->drawRoundRect(x, y, BTL_CELL_W, BTL_CELL_H, 10, usable ? UI_INK : UI_DISABLED_TEXT);
      gfx->setTextColor(usable ? UI_INK : UI_DISABLED_TEXT);   // #838183 on the track was 2.59:1; the house disabled ink is 4.67:1
      btlCellText(x, y, m.name);
      if (i != btlSquadAt && m.fainted()) {
        // v13d: fainted is not "already out". Both were the same grey cell;
        // a fainted one now wears a red rim and a red FNT chip where its HP
        // was (the games' own word, English everywhere like the type names)
        drawBtlFaintMark(x, y);
        continue;
      }
      char hp[20];
      snprintf(hp, sizeof(hp), "%u/%u", m.hp, m.maxHp);
      btlCellCorner(x, y, hp);
    }
  } else {
    drawBtlBack();
    for (int i = 0; i < MOVE_SLOTS; i++) {
      int x = BTL_CELL_X(i), y = BTL_CELL_Y(i);
      uint8_t mv = btlYou.moves[i];
      gfx->fillRoundRect(x, y, BTL_CELL_W, BTL_CELL_H, 10, mv ? UI_BG_DAY : UI_TRACK);
      gfx->drawRoundRect(x, y, BTL_CELL_W, BTL_CELL_H, 10, UI_INK);
      if (!mv) continue;
      // Size 2 always: a long name wraps onto the second line, and the type
      // then rides as a dot alone. In a fight the type IS the decision, so it
      // is never dropped -- only its text, when there is no room for it.
      gfx->setTextColor(UI_INK);
      const char *mn = moveName(mv);
      int lines = btlCellText(x, y, mn);
      uint8_t ty = MOVE_TBL[mv].type;
      bool st = MOVE_TBL[mv].cat == MC_STATUS;
      // The same three-step power bar as the moves page and the picker. It
      // goes beside a short name, else beside the type, else under line two.
      const int barR = x + BTL_CELL_W - 8;
      if (lines < 2) {
        bool top = 8 + (int)strlen(mn) * 12 + 6 <= BTL_CELL_W - 8 - 42;
        if (top) drawPowerBar(barR, y + 10, MOVE_TBL[mv].power, st);
        drawTypeDot(x + 15, y + 41, ty, TYPE_DOT_R);
        gfx->setTextColor(UI_INK);
        gfx->setTextSize(2);
        gfx->setCursor(x + 27, y + 34);
        const char *tn = typeName(ty);
        char t3[4];
        snprintf(t3, sizeof(t3), "%.3s", tn);
        // beside the bar the type keeps 6 letters, or its first three
        gfx->print(top || strlen(tn) <= 6 ? tn : t3);
  // v13g: leaving a fight asks first -- the link's QUIT after a long wait and
  // RUN in every fight, through one dialog (btlAskLeave / btlLeaveTap)
        if (!top) drawPowerBar(barR, y + 37, MOVE_TBL[mv].power, st);
      } else {
        drawPowerBar(x + 50, y + 41, MOVE_TBL[mv].power, st);
        drawTypeDot(x + BTL_CELL_W - 13, y + BTL_CELL_H - 13, ty, TYPE_DOT_R);
      }
    }
  }
  // v13g: leaving a fight asks first -- the link's QUIT after a long wait and
  // RUN in every fight, through one dialog (btlAskLeave / btlLeaveTap)
  if (lanQuitConfirm) btlDrawLeaveConfirm();
  uiDrawNavHint();   // "Finish here first", when back was refused (v11)
  gfx->flush();
}

// Brings on the flagged replacement and starts its entrance.
// Whether a due swap has a next creature to send, asked of the live indices
// rather than of the moment the swap was flagged: btlResolve() checks this
// before flagging, but the swap lands a tap later, and btlFoeAt / btlSquadAt
// then index fixed arrays (t.team, btlSquad) with no bound of their own.
// v13q r2: a swap with no next creature ends there instead of reading past
// the trainer's team.
bool btlSwapHasNext(int8_t who) {
  if (who == 1 && btlLink) return btlFoeAt < btlFoeSquadN;
  if (who == 1) {
    if (btlTrainer < 0) return false;
    const Trainer &t = BTL_TRAINERS[btlTrainer];
    return btlFoeAt + 1 < t.count && btlFoeAt + 1 < TRAINER_TEAM_MAX;
  }
  if (who == 0) return btlSquadAt + 1 < btlSquadN;
  return false;
}
static void btlDoSwap() {
  uint32_t now = millis();
  if (!btlSwapHasNext(btlSwapWho)) { btlSwapWho = -1; return; }
  if (btlSwapWho == 1 && btlLink) {
    btlFoeSquad[btlFoeAt] = btlFoe;
    // the next one still standing, not simply the next index
    uint8_t nxt = btlFoeAt;
    while (++nxt < btlFoeSquadN && btlFoeSquad[nxt].fainted()) {}
    if (nxt >= btlFoeSquadN) { btlSwapWho = -1; return; }
    btlFoeAt = nxt;
    btlFoe = btlFoeSquad[btlFoeAt];
    btlHpShown[1] = btlFoe.hp;
    btlSyncSprite(1, btlFoe);
    btlLungeUntil[1] = btlHitUntil[1] = btlFaintUntil[1] = btlHitFrom[1] = 0; btlFaintPend[1] = false;
    btlEnterUntil[1] = now + BTL_ENTER_MS;
    btlSay(T(S_BTL_SENDS), lan.peerName, btlFoe.name);
  } else if (btlSwapWho == 1) {
    const Trainer &t = BTL_TRAINERS[btlTrainer];
    btlFoeAt++;
    foeFromSpecies(btlFoe, t.team[btlFoeAt].dex, t.team[btlFoeAt].level,
                   btlHard ? HARD_IV : EASY_IV);
    btlHpShown[1] = btlFoe.maxHp;
    btlSyncSprite(1, btlFoe);
    btlLungeUntil[1] = btlHitUntil[1] = btlFaintUntil[1] = btlHitFrom[1] = 0; btlFaintPend[1] = false;
    btlEnterUntil[1] = now + BTL_ENTER_MS;
    btlSay(T(S_BTL_SENDS), t.name, btlFoe.name);
  } else if (btlSwapWho == 0) {
    btlSquad[btlSquadAt] = btlYou;     // remember how battered it was
    btlSquadAt++;
    btlYou = btlSquad[btlSquadAt];
    btlHpShown[0] = btlYou.hp;
    btlSyncSprite(0, btlYou);
    btlLungeUntil[0] = btlHitUntil[0] = btlFaintUntil[0] = btlHitFrom[0] = 0; btlFaintPend[0] = false;
    btlEnterUntil[0] = now + BTL_ENTER_MS;
    btlSay(T(S_BTL_GO), btlYou.name);
  }
  btlSwapWho = -1;
}

// Switching spends your turn: the opponent still acts. That is what stops it
// being a free look at the matchup every round.
static void btlSwitchTo(uint8_t i) {
  if (i >= btlSquadN || i == btlSquadAt) return;
  btlSquad[btlSquadAt] = btlYou;
  btlSquadAt = i;
  btlYou = btlSquad[i];
  btlHpShown[0] = btlYou.hp;
  btlSyncSprite(0, btlYou);
  btlLungeUntil[0] = btlHitUntil[0] = btlFaintUntil[0] = btlHitFrom[0] = 0; btlFaintPend[0] = false;
  btlEnterUntil[0] = millis() + BTL_ENTER_MS;
  btlMenu = 0;
  btlSay(T(S_BTL_GO), btlYou.name);
  btlResolve(0);          // move 0 = no attack, so only the foe acts
}

int btlCellIndexAt(int16_t x, int16_t y) {
  for (int i = 0; i < 4; i++)
    if (btlCellHit(i, x, y)) return i;
  return -1;
}

// The way out of the move and switch screens. Without it the only exits were
// choosing something or leaving the fight entirely.
// v12d: the shared pill, drawn 14 px lower than on the other screens (y 402..446)
// so the move grid above it (ends y 386) has a 16 px gap and the bottom row's
// hit band (ends y 392) stops short of the pill's hit area (from y 396).
// v13f (the owner's decision after the v13e gate): the battle's sub-screens use
// the same I2 strip as every inside screen -- "v BACK" and the parent's name
// (BATTLE) on the ink band at y 406 -- and the white pill is gone. The strip is
// the hit area too (uiNavStripAt: its whole chord, y 406 down to the glass), NOT
// the finger column BACK has elsewhere: that column (y >= 372) would sit on the
// bottom row of cells, which end at y 386 (hit band 392). Move grid, switch sheet
// and bag all end above y 392, so nothing overlaps the strip.
static void drawBtlBack() {
  uiDrawInsideStrip();
}

// The strip's hit rect and nothing else. Not static, so a test can ask it
// directly: a tap beside the strip on the move list also falls through to
// "off the grid goes back", so btlMenu alone cannot tell the two apart.
bool btlBackHit(int16_t x, int16_t y) {
  return uiNavStripAt(x, y);
}

static bool btlBackTap(int16_t x, int16_t y) {
  if (!btlBackHit(x, y)) return false;
  btlMenu = 0;
  uiOk();
  return true;
}

// Running. A gym leader keeps their badge and the fight simply ends; against
// another device the peer is told, so it does not sit waiting for a move that
// will never come.
//
// A WILD fight is the exception: getting away is a roll, and failing it costs
// the turn. That is what stops a ball being risk-free -- you cannot throw one,
// see it fail and simply leave.
static void btlRun() {
  if (btlWild && !btlOver) {
    btlMenu = 0;
    if (random(100) >= wildEscapeChance(btlYou.level, btlFoe.level)) {
      uiDeny();
      btlSay("%s", T(S_NO_ESCAPE));
      btlResolve(0);   // move 0 = no attack, so only the foe acts
      return;
    }
    // Narrated and left OVER rather than closed here, so the message is
    // actually seen: battleTap() dismisses a finished fight, and closing on the
    // same beat would flash the line for one frame.
    uiOk();
    btlOver = true;
    btlWon = false;
    audioMusic(MUS_NONE);
    btlSay("%s", T(S_GOT_AWAY));
    return;
  }
  uiOk();      // leaving worked: it is a tap like any other, not a refusal
  btlFreeSprites();
  audioMusic(MUS_NONE);
  if (btlLink) { lanLeave(); btlLink = false; lanOpen = true; }
  battleOpen = false;
  btlWild = false;
  btlMenu = 0;
}

// v13g (NAVSYS 5, option A): leaving a fight asks first. RUN used to call
// btlRun() at once, and on a sub-screen the strip's BACK (x 167..299, y
// 372..466) sits under the menu's RUN cell (x >= 233, y 338..465): a double or
// bounced tap on BACK came back up on RUN and ran away. RUN now opens the link
// fight's QUIT dialog -- the same flag, the same panel, the same tap handler --
// so there is one way to leave a fight and one confirm for it. Leaving is red
// (it ends the fight); NO goes back to the menu.
static void btlAskLeave(bool fromWait) {
  uiOk();
  lanQuitConfirm = true;
  btlLeaveAskedInWait = fromWait;
}
bool uiBtlLeaveAsking() { return lanQuitConfirm; }
static void btlDrawLeaveConfirm() {
  // a link fight forfeits; elsewhere it is a run, with RUN's own icon over it
  extern int gDlgPictureH, gDlgPictureY;
  if (btlLink) {
    drawConfirmPanel(T(S_LAN_QUIT_Q), nullptr, nullptr, UI_BAR_BAD, T(S_YES), T(S_NO), true);
    return;
  }
  gDlgPictureH = BTLM_ICON + 12;
  drawConfirmPanel(T(S_RUN_Q), nullptr, nullptr, UI_BAR_BAD, T(S_YES), T(S_NO), true);
  btlMenuIcon(3, CX, gDlgPictureY + BTLM_ICON / 2);
  gDlgPictureH = 0;
}
// The dialog's taps; true when it took the tap (it is modal: a miss is eaten).
static bool btlLeaveTap(int16_t x, int16_t y) {
  if (!lanQuitConfirm) return false;
  int hit = uiConfirmHit(x, y);
  if (hit == 1) {                         // YES -- leave (a wild fight still rolls to escape)
    lanQuitConfirm = false; btlLeaveAskedInWait = false;
    btlRun();
    return true;
  }
  if (hit == 2) {                         // NO -- back to the menu
    lanQuitConfirm = false; btlLeaveAskedInWait = false;
    btlMenu = 0;
    uiOk();
  }
  return true;
}

// v13g: after the battle screen changes (a sub-screen closes, the dialog
// opens or closes) taps are ignored for BTL_TAP_GUARD_MS, so a bounce or a
// double tap cannot land on whatever just appeared under the finger.
#define BTL_TAP_GUARD_MS 250
static void battleTapInner(int16_t x, int16_t y);
void battleTap(int16_t x, int16_t y) {
  if (btlChangedSet && (uint32_t)(millis() - btlChangedAt) < BTL_TAP_GUARD_MS) return;
  uint8_t m0 = btlMenu; bool c0 = lanQuitConfirm, o0 = battleOpen;
  battleTapInner(x, y);
  if (battleOpen && o0 && (btlMenu != m0 || lanQuitConfirm != c0)) { btlChangedAt = millis(); btlChangedSet = true; }
}
uint32_t uiBtlTapGuardMs() { return BTL_TAP_GUARD_MS; }
// The result screen's OK (any tap), BACK and a swipe down: leave the fight.
void btlResultDismiss() {
    uiOk();
    btlWinUntil = 0;
    btlFreeSprites();
    audioMusic(MUS_NONE);
    battleOpen = false;
    // v13k (R5): OK goes back to where the fight began, as the strip says --
    // the ladder (the next leader is one tap away) or WILD (go again). It used
    // to drop you on home.
    if (!btlLink) {
      if (btlWild) exploreOpen = true;
      else if (btlResKind == RES_GYM) { gymOpen = true; gymPick = false; gymRegion = btlRegion; gymPage = gymNextPage(); }
    }
    btlWild = false;
    // lanLeave() tears down the radio (ESP-NOW + WiFi off) and resets
    // lan.state to LINK_OFF. btlRun()'s own exit does this; this one and the
    // one below did not, which left the radio running and lan.state stuck
    // wherever the fight left it every time a link battle was dismissed from
    // here instead -- see lanLeave()'s own comment.
    if (btlLink) { lanLeave(); btlLink = false; lanOpen = true; }
}
static void battleTapInner(int16_t x, int16_t y) {
  if (btlWinUntil) {          // dismiss the win screen and leave the fight
    btlResultDismiss();
    return;
  }
  if (btlMsgCount) {          // one readable event per tap; never skip queued text
    uiOk();
    for (uint8_t i = 1; i < btlMsgCount; i++) {
      memcpy(btlMsg[i - 1], btlMsg[i], sizeof(btlMsg[0]));
      btlMsgHp[i - 1][0] = btlMsgHp[i][0]; btlMsgHp[i - 1][1] = btlMsgHp[i][1];
    }
    for (uint8_t i = 1; i < btlMsgCount; i++) btlMsgAnim[i - 1] = btlMsgAnim[i];
    btlMsgCount--;
    btlMsgAt = millis();
    if (btlMsgCount) btlAnimStart(btlMsgAnim[0]);
    else btlFaintFlush();
    if (btlMsgCount) return;
    // v13k (R5): a wild win or a catch ends on the result screen once its last
    // line has been read, as a gym win does
    if (btlOver && btlWon && btlWild && !btlLink) {
      btlFreeSprites();
      btlWinUntil = millis() + 60000;
      return;
    }
    if (btlOver) {
      btlFreeSprites();
      // A wild win or catch never sets btlWinUntil (that is trainer-only, see
      // below), so it never passes through that dismiss's own audioMusic(MUS_NONE)
      // either -- MUS_VICTORY from the catch/win above was otherwise left running
      // straight into the main screen and whatever came after it.
      audioMusic(MUS_NONE);
      battleOpen = false;
      btlWild = false;
      // Back to the LAN screen rather than all the way out: that is where a
      // rematch is offered, and re-pairing for every fight would be tedious.
      // lanLeave() matters here specifically: this is the path a mid-battle
      // disconnect dismisses through (see btlLinkPoll()'s S_LAN_GONE), and
      // without it the radio was left running -- fully initialised, never
      // torn down -- while lan.state stayed at LINK_LOST instead of
      // LINK_OFF, going straight to a LAN screen that expects neither.
      if (btlLink) { lanLeave(); btlLink = false; lanOpen = true; }
      return;
    }
    if (btlSwapWho >= 0) btlDoSwap();   // the replacement arrives on this beat
    return;
  }
  if (btlLeaveTap(x, y)) return;   // modal: a miss must not fall through
  if (lanIsWaiting()) {
    // Nothing else on this screen may respond while purely waiting on the
    // rival -- the four cells underneath the wait panel are still hit-tested
    // otherwise, invisible but tappable, which is exactly the "modal that
    // leaks a miss through" shape CLAUDE.md section 4 warns about.
    if (millis() - lanWaitSince >= LAN_QUIT_AFTER_MS &&
        x >= BTL_BACK_X && x <= BTL_BACK_X + BTL_BACK_W &&
        y >= BTL_BACK_Y && y <= BTL_BACK_Y + BTL_BACK_H) {
      btlAskLeave(true);
    }
    return;
  }
  if (btlMenu == 0) {
    int mi = btlMenuIndexAt(x, y);
    if (mi == 0) { uiOk(); btlMenu = 1; return; }   // FIGHT
    if (mi == 1) {
      if (btlLink) { uiDeny(); return; }   // see renderBattle
      uiOk(); btlMenu = 3; btlBagPage = 0; return;
    }
    if (mi == 2) { uiOk(); btlMenu = 2; return; }
    if (mi == 3) { btlAskLeave(false); return; }   // v13g: asks first
    return;
  }
  if (btlMenu == 3) {
    if (btlBackTap(x, y)) return;
    if (int dir = uiPagerTabAt(x, y)) { uiPageBy(dir, true); return; }   // v13k R1 tabs (wrap)
    int cell = btlBagCellAt(x, y);
    int item = cell >= 0 ? btlBagCellItem(cell) : BTLBAG_NONE;
    if (item != BTLBAG_NONE) {
      ItemKey k = (ItemKey)item;
      // ONE predicate decides whether a ball may be thrown, and the draw above
      // asks the same one -- a greyed cell that still worked is the exact fault
      // uiButtonDisabled() exists to prevent on the home row.
      if (itemIsBall(k)) {
        if (!btlBagLive(k)) { uiDeny(); return; }
        btlThrowBall(k);
      } else {
        btlUseItem(k);
      }
      return;
    }
    btlMenu = 0;      // anywhere else backs out
    uiOk();
    return;
  }
  if (btlMenu == 2) {
    if (btlBackTap(x, y)) return;
    int hit = btlSwitchIndexAt(x, y);
    for (uint8_t i = 0; i < btlSquadN && i < BTL_SW_SLOTS; i++) {
      if (hit != i) continue;
      const Combatant &m = (i == btlSquadAt) ? btlYou : btlSquad[i];
      if (i == btlSquadAt || m.fainted()) { uiDeny(); return; }
      uiOk();
      if (btlLink && !btlLinkHost) {
        // The guest asks; it never switches on its own. A switch rides the same
        // message as a move, so the host spends the turn on it exactly as it
        // would for us.
        lan.sendAct(LINK_ACT_SWITCH_TO(i));
        btlMenu = 0;
        return;
      }
      if (btlLink) {            // host: latched like a move, see btlLinkPoll
        btlMyAct = LINK_ACT_SWITCH_TO(i);
        btlMenu = 0;
        if (!lan.hasPeerAct()) return;
        btlMyAct = 0;
      }
      btlSwitchTo(i);
      return;
    }
    btlMenu = 0;      // anywhere else backs out
    uiOk();
    return;
  }
  if (btlBackTap(x, y)) return;
  for (int i = 0; i < MOVE_SLOTS; i++) {
    if (!btlYou.moves[i]) continue;
    if (!btlCellHit(i, x, y)) continue;
    uiOk();
    btlMenu = 0;
    if (btlLink && !btlLinkHost) {
      lan.sendAct(LINK_ACT_MOVE(i));   // the guest asks; the host decides
      return;
    }
    if (btlLink) {
      // Latched, not discarded. The host used to throw the tap away when the
      // rival had not chosen yet, so you had to keep jabbing at the move until
      // the timing happened to line up.
      btlMyAct = LINK_ACT_MOVE(i);
      if (!lan.hasPeerAct()) return;   // resolved by btlLinkPoll when it lands
      btlMyAct = 0;
    }
    btlResolve(btlYou.moves[i]);
    return;
  }
  btlMenu = 0;        // a tap off the grid goes back to FIGHT/POKEMON
  uiOk();
}

// ---------- player card (swipe down) ----------
// Everything here is player-wide and outlives the creature: badges, the daily
// streak, the Pokedex and the party. No player sprite yet -- the SD carries
// PMD creature sprites only, so a trainer portrait needs new art.
// Page 1: who you are -- avatar, badges, totals. Tap the avatar to cycle it;
// the four sprites are hand-drawn (see species.h) because SpriteCollab has no
// trainer art and ripped sprites would be unlicensed.
// The pencil chip (v13d): a small white disc, ink rim, a pencil -- "you can
// change this", without words a pre-reader cannot read. Centred on (cx, cy).
#define PENCIL_CHIP_R 12
void drawPencilChip(int cx, int cy) {
  gfx->fillCircle(cx, cy, PENCIL_CHIP_R, UI_WHITE);
  gfx->drawCircle(cx, cy, PENCIL_CHIP_R, UI_INK);
  gfx->drawCircle(cx, cy, PENCIL_CHIP_R - 1, UI_INK);
  for (int k = -2; k <= 2; k++)                       // the body, 45 degrees
    gfx->drawLine(cx - 4 + k / 2, cy + 4 + (k - k / 2), cx + 5 + k / 2, cy - 5 + (k - k / 2), UI_BAR_WARN);
  gfx->drawLine(cx - 6, cy + 6, cx - 3, cy + 3, UI_INK);     // the tip
  gfx->drawLine(cx - 6, cy + 5, cx - 4, cy + 3, UI_INK);
  gfx->fillRect(cx + 4, cy - 7, 3, 3, UI_TEXT_BAD);          // the eraser
}
// The player card's avatar rim: the 48 px sprite at (CX - 24, 70) plus 6 px.
void uiPlayerAvatarRim(int *x, int *y, int *w, int *h) {
  *x = CX - AVATAR_PX * 3 / 2 - 6; *y = 64; *w = AVATAR_PX * 3 + 12; *h = AVATAR_PX * 3 + 12;
}
static void renderPlayerBadges() {
  // the player's name if they have set one, the generic title if not; either
  // way tapping it opens the keyboard
  const char *tn = pet.trainerName[0] ? pet.trainerName : T(S_TRAINER);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - (int)strlen(tn) * 9, 40);
  gfx->print(tn);
  // v13d: the pencil says the name can be changed -- on page 0, where the
  // tap that renames is live
  if (playerPage == 0) drawPencilChip(CX + (int)strlen(tn) * 9 + 18, 50);

  // Pages 1 and 2 are the other regions' ladders: name them, and drop the
  // avatar so the badges have the room. Only page 0 is "you".
  if (playerBadgeRegion != 0) {
    const char *rn = TRAINER_SETS[playerBadgeRegion].region;
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(2);
    gfx->setCursor(CX - (int)strlen(rn) * 6, 120);
    gfx->print(rn);
  } else {
    // 3x, not 4x: the name and the hint under it are size 2 now (they were
    // 7 px) and the badge rows start at y 163
    drawAvatar(pet.avatar, CX - AVATAR_PX * 3 / 2, 70, 3);
    // v13d: a tappable thing looks tappable -- an ink rim and a pencil chip
    // where "tap: change avatar" used to be written for a reader
    {
      int ax, ay, aw, ah; uiPlayerAvatarRim(&ax, &ay, &aw, &ah);
      gfx->drawRoundRect(ax, ay, aw, ah, 10, UI_INK);
      gfx->drawRoundRect(ax + 1, ay + 1, aw - 2, ah - 2, 9, UI_INK);
      drawPencilChip(ax + aw - 2, ay + ah - 2);
    }
    // v13d (D8): no caption under the avatar. It named the CHARACTER
    // (DENIS) under a title naming the TRAINER (DYLAN) -- to a child, two
    // people on one card. One name per card: the title. Character names
    // appear on the picker ("WHO ARE YOU?") only.
  }

  // The real badges, 2x4. Unearned ones draw as a faint outline so the shape
  // of what is missing is still visible.
  for (int i = 0; i < TRAINER_GYMS; i++) {
    int bx = 140 + (i % 4) * 62, by = 188 + (i / 4) * 62;
    bool got = pet.hasBadge(playerBadgeRegion, i, false);
    bool hard = pet.hasBadge(playerBadgeRegion, i, true);
    if (hard) {
      // Beaten on hard: a golden halo. Concentric rings, not a filled disc --
      // a disc sat behind the art and read as a gold coin rather than a glow.
      // v13k (NAVSYS 7b A): a HARD ring, deep gold outside and lit gold
      // inside (2 px each), so it reads as gold on cream -- the old pale
      // yellows were 1.2:1 against the page and read as a smudge.
      gfx->drawCircle(bx, by, 25, BADGE_HALO_DEEP);
      gfx->drawCircle(bx, by, 24, BADGE_HALO_DEEP);
      gfx->drawCircle(bx, by, 23, BADGE_HALO_LIT);
      gfx->drawCircle(bx, by, 22, BADGE_HALO_LIT);
    }
    if (!got) {   // v13e: UI_TRACK here was 1.30:1 on cream -- all but invisible
      gfx->drawCircle(bx, by, 20, BADGE_EDGE_GREY);
      gfx->drawCircle(bx, by, 19, BADGE_EDGE_GREY);
      continue;
    }
    const BadgeArt *a = badgeArtFor(playerBadgeRegion, i);
    if (!a) {                 // no art for this region: a filled disc, won is won
      gfx->fillCircle(bx, by, 14, typeColor(TRAINER_SETS[playerBadgeRegion % GYM_REGIONS].list[i].type));
      gfx->drawCircle(bx, by, 14, UI_INK);
      continue;
    }
    for (int r = 0; r < BADGE_PX; r++)
      for (int c = 0; c < BADGE_PX; c++) {
        uint8_t v = a->idx[r * BADGE_PX + c];
        if (v == 0xFF) continue;
        gfx->fillRect(bx - BADGE_PX / 2 + c, by - BADGE_PX / 2 + r, 1, 1, a->pal[v]);
      }
  }
  char l[32];
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  snprintf(l, sizeof(l), T(S_STREAK_FMT), pet.streak, pet.bestStreak);
  gfx->setCursor(CX - (int)strlen(l) * 6, 286);
  gfx->print(l);
  drawDexCount(CX - uiDexCountW() / 2, 312, UI_INK);   // the ball and n/N (M2)
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  snprintf(l, sizeof(l), T(S_PARTY_FMT), party.count());
  gfx->setCursor(CX - (int)strlen(l) * 6, 338);
  gfx->print(l);
}

// Page 2: the medals. They used to sit on the creature's card; they belong with
// the player, since totalMedals accumulates across every pet you raise.
#define MED_CELL_W 130
#define MED_CELL_H 48
// v13f: the page has no title of its own (the strip says MEDALS n/8, the one
// name), so the four rows sit 22 px higher: centred between the glass top and
// the strip instead of hanging under an empty band.
#define MED_TOP 74
void uiMedalCellRect(int i, int *x, int *y, int *w, int *h) {
  *w = MED_CELL_W; *h = MED_CELL_H;
  *x = NAV_CONTENT_X0 + (i % 2) * (NAV_CONTENT_X1 - NAV_CONTENT_X0 - MED_CELL_W);
  *y = MED_TOP + (i / 2) * 56;
}
#define MED_ICON_DX 26      // the picture's centre from the cell's left edge
#define MED_TEXT_DX 48      // where the label's lane starts
// One medal's picture, about 32 px, centred on (cx, cy). Earned: in colour.
// Not yet: the same shape in UI_INK_SOFT (4.8:1 on the track), so the case
// shows what is still to win. Primitives and the existing 16 px icon maps.
void drawMedalIcon(int i, int cx, int cy, bool col) {
  uint16_t sil = UI_INK_SOFT;
  switch (i) {
    case 0: case 1: case 2: {       // Lv.10 / 25 / 50: a gold star, 1..3 points lit
      uint16_t f = col ? UI_BAR_WARN : sil;
      for (int k = 0; k < 5; k++) {      // each point: its tip and the two inner corners beside it
        float t = (-90 + k * 72) * 0.01745329f, l = t - 0.6283185f, r = t + 0.6283185f;
        gfx->fillTriangle(cx + (int)lroundf(cosf(t) * 17), cy + 1 + (int)lroundf(sinf(t) * 17),
                          cx + (int)lroundf(cosf(l) * 8), cy + 1 + (int)lroundf(sinf(l) * 8),
                          cx + (int)lroundf(cosf(r) * 8), cy + 1 + (int)lroundf(sinf(r) * 8), f);
      }
      gfx->fillCircle(cx, cy + 1, 8, f);
      for (int k = 0; k <= i; k++)  // pips: one, two, three -- the 10 / 25 / 50
        gfx->fillCircle(cx - 4 * i + 8 * k, cy + 1, 2, col ? UI_INK : UI_TRACK);
      break;
    }
    case 3:                         // BERRY: the blue food (SPR_ICON_BERRY_B), 2x
      if (col) drawMap(SPR_ICON_BERRY_B, 16, cx - 16, cy - 16, 2, false);
      else drawMapTint(SPR_ICON_BERRY_B, 16, cx - 16, cy - 16, 2, sil);
      break;
    case 4:                         // 7 STREAK: the streak flame the card uses, larger
      gfx->fillTriangle(cx, cy - 15, cx - 12, cy + 14, cx + 12, cy + 14, col ? UI_BAR_BAD : sil);
      if (col) gfx->fillTriangle(cx, cy - 3, cx - 7, cy + 14, cx + 7, cy + 14, UI_BAR_WARN);
      break;
    case 5: {                       // BOND: a heart
      uint16_t f = col ? UI_CARE_JOY : sil;
      gfx->fillCircle(cx - 7, cy - 5, 8, f);
      gfx->fillCircle(cx + 7, cy - 5, 8, f);
      gfx->fillTriangle(cx - 15, cy - 2, cx + 15, cy - 2, cx, cy + 15, f);
      break;
    }
    case 6: {                       // TOP FORM: a crown
      uint16_t f = col ? UI_BAR_WARN : sil;
      gfx->fillRect(cx - 14, cy + 2, 29, 10, f);
      gfx->fillTriangle(cx - 14, cy + 3, cx - 14, cy - 12, cx - 4, cy + 3, f);
      gfx->fillTriangle(cx - 7, cy + 3, cx, cy - 14, cx + 7, cy + 3, f);
      gfx->fillTriangle(cx + 14, cy + 3, cx + 14, cy - 12, cx + 4, cy + 3, f);
      if (col) { gfx->drawRect(cx - 14, cy + 2, 29, 10, UI_INK); gfx->fillCircle(cx, cy + 7, 2, UI_BAR_BAD); }
      break;
    }
    default:                        // IN SHAPE: the dumbbell, 2x
      if (col) drawMap(SPR_ICON_TRAIN, 16, cx - 16, cy - 16, 2, false);
      else drawMapTint(SPR_ICON_TRAIN, 16, cx - 16, cy - 16, 2, sil);
      break;
  }
}
static void renderPlayerMedals() {
  // v13f: no "MEDALS n/8" title up here (v13p: the ME strip says ME n/8)

  // Two columns inside the lane between the side tabs (x 100..366): the old
  // 180 px cells ran under the PARTY tab.
  //
  // v13d (D5): a badge case, the way FireRed's trainer card shows badges --
  // every medal has a picture, in colour on a green cell once earned and a
  // grey silhouette on the track until then, so a child sees which they have
  // without reading. v13e: the word is the medal's ONE name (medalName, as the
  // banner says it), condensed by printFit where the lane beside the picture
  // is too narrow -- the case had its own short labels, a second name.
  for (int i = 0; i < MED_COUNT; i++) {
    int x, y, w, h; uiMedalCellRect(i, &x, &y, &w, &h);
    bool g = pet.hasMedal(1 << i);
    gfx->fillRoundRect(x, y, w, h, 10, g ? UI_BAR_OK : UI_TRACK);
    gfx->drawRoundRect(x, y, w, h, 10, UI_INK);
    drawMedalIcon(i, x + MED_ICON_DX, y + h / 2, g);
    const char *lb = medalName(i);
    int tx = x + MED_TEXT_DX, room = x + w - 8 - tx;
    int n = (int)strlen(lb), step = fitStep(n, room);
    gfx->setTextColor(UI_INK);
    printFit(lb, tx + (room - fitInk(n, step)) / 2, y + (h - 16) / 2, step);
  }
  // v13q: one total. The page showed "n/8" in the strip and "N earned in
  // all" (a lifetime count across every creature) under the case: two numbers
  // for one picture. The case and its n/8 are what a child can see and check.
  // totalMedals is still kept (and printed on STATS).
}

// ---------- the character picker (tap the avatar on the player card) ----------
// Every character at once, each on a tile with its name under it; the current
// one has a thick ring and a check badge. Tapping one makes it yours: its
// sprite and its name.
// Five fit one page (three over two), so it does not page.
//
// One function places the cells -- the drawing, the tap and avatar_test all ask
// uiAvatarCell() -- so the hit areas cannot drift from what is drawn.
#define AVP_TILE 88          // the tile; the sprite is 4x (64 px) inside it
#define AVP_SCALE 4
#define AVP_PITCH 120        // tile centre to tile centre, and the width of a tap cell
#define AVP_ROW0_Y 96
#define AVP_ROW1_Y 228
#define AVP_NAME_GAP 16      // tile to name: clear of the selection ring (AVP_RING) by 10 px
#define AVP_NAME_H 16        // size-2 text
// The tile is a mid-tone slate (#7A86A0), not the night sky (#081020): on the
// dark tile the sprite outline (0x18C4) was 1.08:1 and AIDAN's black clothing
// 1.3:1, so the boys' bodies vanished. On this one the outline is 4.8:1 and the
// black 4.0:1, the face still 3.1:1 -- no rim needed. avatar_test holds it at
// 3:1 or more for every edge pixel of all five.
#define AVP_TILE_BG 0x7C34
#define AVP_RING 6           // the selection ring, outside the tile
#define AVP_CHECK_R 12       // the check badge on the selected tile's corner
#define AVP_PER_ROW0 3

// Cell i's tap area: the full AVP_PITCH column, so the gaps between tiles
// belong to a tile too (a child's finger lands between them), and the tile
// plus the name under it in height. The tile is centred in it.
void uiAvatarCell(int i, int *x, int *y, int *w, int *h) {
  int row = i < AVP_PER_ROW0 ? 0 : 1;
  int inRow = row ? AVATAR_COUNT - AVP_PER_ROW0 : AVP_PER_ROW0;
  int col = row ? i - AVP_PER_ROW0 : i;
  int cx = CX + (2 * col - (inRow - 1)) * AVP_PITCH / 2;
  *x = cx - AVP_PITCH / 2;
  *y = row ? AVP_ROW1_Y : AVP_ROW0_Y;
  *w = AVP_PITCH;
  *h = AVP_TILE + AVP_NAME_GAP + AVP_NAME_H;
}
// Cell i's drawn tile (square, AVP_TILE), derived from the cell.
void uiAvatarTile(int i, int *x, int *y, int *s) {
  int cx, cy, cw, ch;
  uiAvatarCell(i, &cx, &cy, &cw, &ch);
  *x = cx + (cw - AVP_TILE) / 2;
  *y = cy;
  *s = AVP_TILE;
}
uint16_t uiAvatarTileBg() { return AVP_TILE_BG; }
int uiAvatarRingPx() { return AVP_RING; }

int uiAvatarCellAt(int x, int y) {
  for (int i = 0; i < AVATAR_COUNT; i++) {
    int cx, cy, cw, ch;
    uiAvatarCell(i, &cx, &cy, &cw, &ch);
    if (x >= cx && x < cx + cw && y >= cy && y < cy + ch) return i;
  }
  return -1;
}

void renderAvatarPick() {
  gfx->fillScreen(RGB565_BLACK);
  gfx->fillCircle(CX, CY, 231, UI_BG_DAY);
  const char *title = T(S_WHO_ARE_YOU);
  int ts = ((int)strlen(title) * 18 <= 2 * uiSafeHalfWidth(44) - 24) ? 3 : 2;
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(ts);
  gfx->setCursor(CX - (int)strlen(title) * 3 * ts, 52);
  gfx->print(title);
  uint8_t cur = pet.avatar % AVATAR_COUNT;
  for (int i = 0; i < AVATAR_COUNT; i++) {
    int x, y, ts;
    uiAvatarTile(i, &x, &y, &ts);
    bool sel = i == cur;
    if (sel)         // a thick ring just outside the tile
      for (int k = 1; k <= AVP_RING; k++)
        gfx->drawRoundRect(x - k, y - k, ts + 2 * k, ts + 2 * k, 12 + k, UI_BAR_OK);
    gfx->fillRoundRect(x, y, ts, ts, 12, AVP_TILE_BG);
    int sp = AVATAR_PX * AVP_SCALE;
    drawAvatar((uint8_t)i, x + (ts - sp) / 2, y + (ts - sp) / 2, AVP_SCALE);
    if (sel) {       // and a check badge on its top-right corner
      int bx = x + ts - 6, by = y + 6;
      gfx->fillCircle(bx, by, AVP_CHECK_R + 2, UI_BG_DAY);
      gfx->fillCircle(bx, by, AVP_CHECK_R, UI_BAR_OK);
      for (int t = -1; t <= 1; t++) {        // a 3 px tick
        gfx->drawLine(bx - 6, by + t, bx - 2, by + 4 + t, 0xFFFF);
        gfx->drawLine(bx - 2, by + 4 + t, bx + 6, by - 4 + t, 0xFFFF);
      }
    }
    const char *n = AVATARS[i].name;
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(2);
    gfx->setCursor(x + ts / 2 - (int)strlen(n) * 6, y + ts + AVP_NAME_GAP);
    gfx->print(n);
  }
  gfx->setTextColor(UI_INK_SOFT);
  gfx->setTextSize(2);
  uiChrome();
  gfx->flush();
}

void renderPlayer() {
  gfx->fillScreen(RGB565_BLACK);
  gfx->fillCircle(CX, CY, 231, UI_BG_DAY);
  if (playerPage < GYM_REGIONS) renderPlayerBadges();
  else renderPlayerMedals();
  // NAVSYS 1 = A (v13k): ME pages with the box's side tabs, n/N -- the rim
  // drag (the only way before, and nobody found it) stays as a hidden extra.
  uiDrawRimPageTabs();

  gfx->setTextColor(UI_INK_SOFT);
  gfx->setTextSize(2);
  uiChrome();
  gfx->flush();
}

// ---------- reaction test (trains SPEED) ----------
// The third training verb. The bag is a masher and the ball is a juggler, so
// this one is a reaction: a target appears somewhere on the panel and you tap
// it before it expires. The window shrinks as you go, which is what makes it
// read as speed rather than as endurance.
#define SPD_MS 15000UL       // session length
#define SPD_LIFE0 1100       // first target's window, ms
#define SPD_LIFE_MIN 380
#define SPD_R 46             // target radius

// Does a target at (x, y) -- its whole tap disc, SPD_R + 14 -- reach the
// DONE pill's hit rect? spdSpawn() keeps every target clear of it.
bool spdTargetOnDone(int x, int y) {
  int rx, ry, rw, rh; uiDoneChipRect(&rx, &ry, &rw, &rh);
  int r = SPD_R + 14;
  int nx = x < rx ? rx : x > rx + rw ? rx + rw : x;
  int ny = y < ry ? ry : y > ry + rh ? ry + rh : y;
  return (x - nx) * (x - nx) + (y - ny) * (y - ny) <= r * r;
}
void spdSpawn() {
  // Keep the whole target inside the bezel: pick an angle and a radius that
  // leave SPD_R of margin, rather than a square that clips at the corners.
  // v13d: and clear of the DONE pill at 6 o'clock -- a target on top of it
  // hid the exit, and a tap a little off the target would have left the game
  for (int tries = 0; tries < 32; tries++) {
    int ang = random(360);
    int rad = random(150);
    float a = ang * 3.14159f / 180.0f;
    spdX = CX + (int)(cosf(a) * rad);
    spdY = CY + (int)(sinf(a) * rad);
    if (!spdTargetOnDone(spdX, spdY)) break;
  }
  spdBorn = millis();
}

void startSpeedGame() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony) return;
  spdOpen = true;
  spdUntil = millis() + SPD_MS;
  spdOverUntil = 0;
  spdHits = 0;
  spdMisses = 0;
  spdGain = 0;
  spdNewHi = false;
  spdSpawn();
}

static uint16_t spdLife() {
  int life = SPD_LIFE0 - spdHits * 32;
  return life < SPD_LIFE_MIN ? SPD_LIFE_MIN : life;
}

void spdTap(int16_t x, int16_t y) {
  if (spdOverUntil) return;
  int dx = x - spdX, dy = y - spdY;
  if (dx * dx + dy * dy <= (SPD_R + 14) * (SPD_R + 14)) {
    spdHits++;
    uiOk();
    spdSpawn();
    return;
  }
  if (uiDoneChipAt(x, y)) { uiOk(); leaveSpeed(); }   // DONE, keeping the hits
}

void renderSpeed() {
  uint32_t now = millis();
  drawGameScene();
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  uint16_t ink = night ? UI_INK_NIGHT : UI_INK;

  if (spdOverUntil) {
    if (now > spdOverUntil) { spdOpen = false; return; }
    char b[24];
    snprintf(b, sizeof(b), T(S_SCORE_FMT), spdHits);
    gfx->setTextColor(ink);
    gfx->setTextSize(4);
    gfx->setCursor(CX - strlen(b) * 12, 150);
    gfx->print(b);
    char g[20];
    snprintf(g, sizeof(g), T(S_SPD_GAIN_FMT), spdGain);
    gfx->setTextColor(UI_TEXT_WARN);
    gfx->setTextSize(3);
    gfx->setCursor(CX - strlen(g) * 9, 210);
    gfx->print(g);
    gfx->setTextSize(2);
    if (spdNewHi && spdHits > 0) {
      gfx->setTextColor(UI_TEXT_WARN);
      gfx->setCursor(CX - strlen(T(S_NEW_RECORD)) * 6, 256);
      gfx->print(T(S_NEW_RECORD));
    } else {
      char r[20];
      snprintf(r, sizeof(r), T(S_RECORD_FMT), pet.spdHi);
      gfx->setTextColor(ink);
      gfx->setCursor(CX - strlen(r) * 6, 256);
      gfx->print(r);
    }
    gfx->flush();
    return;
  }

  // session over?
  if (now >= spdUntil) {
    spdNewHi = (spdHits > pet.spdHi);
    spdGain = pet.trainSpeed(spdHits);
    uiSfx(spdNewHi ? SFX_MEDAL : SFX_PLAY);
    spdOverUntil = now + 3500;
    gfx->flush();
    return;
  }
  // target expired?
  if (now - spdBorn > spdLife()) {
    spdMisses++;
    spdSpawn();
  }

  // the target, shrinking as its window runs out so the urgency is visible
  uint32_t age = now - spdBorn;
  int life = spdLife();
  int r = SPD_R - (int)((uint32_t)SPD_R * age / (life ? life : 1) / 2);
  if (r < 8) r = 8;
  gfx->fillCircle(spdX, spdY, r, UI_BAR_BAD);
  gfx->fillCircle(spdX, spdY, r * 2 / 3, UI_WHITE);
  gfx->fillCircle(spdX, spdY, r / 3, UI_BAR_BAD);

  char b[12];
  snprintf(b, sizeof(b), "%u", spdHits);
  gfx->setTextColor(ink);
  gfx->setTextSize(4);
  gfx->setCursor(CX - strlen(b) * 12, 46);
  gfx->print(b);
  // seconds left
  uint32_t left = (spdUntil > now) ? (spdUntil - now + 999) / 1000 : 0;
  snprintf(b, sizeof(b), "%us", (unsigned)left);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(b) * 6, 84);
  gfx->print(b);
  if (uiGameHintOn(spdUntil, SPD_MS)) drawTapHint(spdX, spdY);
  uiDrawDoneChip();
  gfx->flush();
}

// ---------- team select ----------
// Which creatures come to this fight. It exists because hard mode caps your
// team to the leader's size, so the difference between a sweep and a wipe is
// bringing the right type -- and the squad used to be simply whoever sat first
// in the party.

// candidate n: 0 = the live pet, 1..PARTY_SLOTS = banked members
bool pickExists(uint8_t n) {
  if (n == 0) return !pet.isEgg();
  return n <= PARTY_SLOTS && !party.slots[n - 1].empty();
}
uint8_t pickChosen() {
  uint8_t c = 0;
  for (uint8_t n = 0; n <= PARTY_SLOTS; n++)
    if (pickExists(n) && (squadMask & (1 << n))) c++;
  return c;
}
uint8_t pickCandidates() {
  uint8_t c = 0;
  for (uint8_t n = 0; n <= PARTY_SLOTS; n++)
    if (pickExists(n)) c++;
  return c;
}
// Trims the selection to the first `cap` candidates. The default used to be
// "everything", which with a live pet plus six banked is seven against a cap of
// six -- so the screen opened already invalid.
void pickDefault(uint8_t cap) {
  squadMask = 0;
  uint8_t taken = 0;
  for (uint8_t n = 0; n <= PARTY_SLOTS && taken < cap; n++)
    if (pickExists(n)) { squadMask |= (1 << n); taken++; }
}

// The cell (v13k, 128 x 74): the name across the top with the CHOSEN tick at
// its end, as a ticked list row; under it the creature on the left, the level
// and the typing on the right. Nothing is drawn over the creature. A name too
// long for its 102 px narrows (printFit), as the party ring's do.
#define PICK_SPRITE_CX 26   // the creature's centre in the cell, ~44 px
#define PICK_COL_X 52       // the right column: level and type dots (v13o)
#define PICK_TICK_R 7
// v13o: dot k's centre and radius for a cell at (x, y). The dots sit in the
// right column under the level, left-aligned: 15 px across, 18 px apart.
#define PICK_DOT_R TYPE_DOT_R
void uiPickDotCenter(int x, int y, int k, int *cx, int *cy, int *r) {
  *cx = x + PICK_COL_X + PICK_DOT_R + k * (2 * PICK_DOT_R + 4); *cy = y + 57; *r = PICK_DOT_R;
}
// The creature in cell i of the page now showing (-1: no such cell), so a test
// can ask what the cell must show without redoing the paging.
int16_t uiPickCellDex(int i) {
  uint8_t seen = 0, drawn = 0;
  for (uint8_t n = 0; n <= PARTY_SLOTS; n++) {
    if (!pickExists(n)) continue;
    if (seen++ < pickPage * PICK_PER_PAGE) continue;
    if (drawn >= PICK_PER_PAGE) break;
    if (drawn++ == i) return n == 0 ? pet.speciesId : party.slots[n - 1].dex;
  }
  return -1;
}
static void drawPickCell(uint8_t n, int x, int y, uint8_t capLvl) {
  bool on = (squadMask & (1 << n)) != 0;
  int16_t dex; uint16_t lvl; const char *nm; bool shiny;
  if (n == 0) {
    dex = pet.speciesId; lvl = pet.level(); shiny = pet.shiny;
    nm = pet.nick[0] ? pet.nick : DEX_TBL[dex].name;
  } else {
    const PartyMon &m = party.slots[n - 1];
    dex = m.dex; lvl = m.level; shiny = m.shiny;
    nm = m.nick[0] ? m.nick : DEX_TBL[dex].name;
  }
  if (capLvl && lvl > capLvl) lvl = capLvl;   // show the level it will FIGHT at
  gfx->fillRoundRect(x, y, PICK_CELL_W, PICK_CELL_H, 10, on ? UI_BG_DAY : UI_TRACK);
  gfx->drawRoundRect(x, y, PICK_CELL_W, PICK_CELL_H, 10, on ? UI_INK : UI_DISABLED_TEXT);
  uint16_t ink = on ? UI_INK : UI_DISABLED_TEXT;
  gfx->setTextColor(ink);
  char nb[12];
  snprintf(nb, sizeof(nb), "%.11s", nm);
  {
    int tcx, tcy; uiPickTickCenter(x, y, &tcx, &tcy);
    printFit(nb, x + 6, y + 6, fitStep((int)strlen(nb), tcx - PICK_TICK_R - 3 - (x + 6)));
  }
  const uint8_t *th = thumbs.get(dex);
  if (th) drawThumbFit(th, x + PICK_SPRITE_CX, y + 48, 44, 46, !on);
  if (shiny) drawShinyMark(x + 46, y + 30, 4);   // the creature's right shoulder
  // the level, at the house size, in the right column
  char l[16];
  snprintf(l, sizeof(l), "Lv.%u", (unsigned)lvl);
  gfx->setTextColor(ink);
  printFit(l, x + PICK_COL_X, y + 28, fitStep((int)strlen(l), PICK_CELL_W - PICK_COL_X - 6));
  // v13o: its typing is the whole reason you are on this screen: one coloured
  // dot per type under the level, no words (Pokemon Sleep's type chips, HGSS's
  // party icons). Each dot is 15 px with a 2 px ink ring (11 px of colour), so Normal, Ice and
  // Electric still read on the cell's fill.
  const DexEntry &d = DEX_TBL[dex];
  for (int k = 0; k < (d.type2 == T_NONE ? 1 : 2); k++) {
    int dx, dy, dr; uiPickDotCenter(x, y, k, &dx, &dy, &dr);
    drawTypeDot(dx, dy, k ? d.type2 : d.type1, dr);                // the one type dot (v13p)
  }
  if (on) {   // chosen: a green disc with an ink tick, at the name's end
    int cx, cy; uiPickTickCenter(x, y, &cx, &cy);
    gfx->fillCircle(cx, cy, PICK_TICK_R, UI_BAR_OK);
    gfx->drawCircle(cx, cy, PICK_TICK_R, UI_INK);
    for (int k = 0; k < 2; k++) {
      gfx->drawLine(cx - 4, cy - 1 + k, cx - 1, cy + 2 + k, UI_INK);
      gfx->drawLine(cx - 1, cy + 2 + k, cx + 4, cy - 3 + k, UI_INK);
    }
  }
}
// The tick's centre in a cell at (x, y): the name line's right end.
void uiPickTickCenter(int x, int y, int *cx, int *cy) { *cx = x + PICK_CELL_W - 4 - PICK_TICK_R; *cy = y + 13; }
// Cell i's rect on the page (0..PICK_PER_PAGE-1): draw, tap and tests ask this.
void uiPickCellRect(int i, int *x, int *y, int *w, int *h) {
  *x = PICK_X(i); *y = PICK_Y(i); *w = PICK_CELL_W; *h = PICK_CELL_H;
}

void renderPick() {
  gfx->fillScreen(RGB565_BLACK);
  gfx->fillCircle(CX, CY, 231, UI_BG_DAY);
  uint8_t cap = squadCap(pickTrainer, pickHard);
  uint8_t top = 0;          // the level cap shown on each cell; 0 = uncapped
  char head[40];
  if (pickTrainer == PICK_LAN) {
    snprintf(head, sizeof(head), "%s: %s", T(S_LINK_BTN),
             lanWantHost ? T(S_LAN_HOST) : T(S_LAN_JOIN));
  } else {
    const Trainer &t = PICK_TRAINERS[pickTrainer];
    for (int k = 0; k < t.count; k++)
      if (t.team[k].level > top) top = t.team[k].level;
    snprintf(head, sizeof(head), "%s  Lv.%u x%u", t.name, top, t.count);
  }
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(head) * 6, 44);
  gfx->print(head);
  char sub[28];
  snprintf(sub, sizeof(sub), T(S_PICK_FMT), pickChosen(), cap);
  gfx->setTextSize(2);
  gfx->setTextColor(pickChosen() > cap ? UI_TEXT_BAD : UI_INK);
  gfx->setCursor(CX - (int)strlen(sub) * 6, 64);
  gfx->print(sub);

  uint8_t seen = 0, drawn = 0;
  for (uint8_t n = 0; n <= PARTY_SLOTS; n++) {
    if (!pickExists(n)) continue;
    if (seen++ < pickPage * PICK_PER_PAGE) continue;
    if (drawn >= PICK_PER_PAGE) break;
    drawPickCell(n, PICK_X(drawn), PICK_Y(drawn), top);
    drawn++;
  }
  bool ok = pickChosen() > 0 && pickChosen() <= cap;
  gfx->fillRoundRect(PICK_GO_X, PICK_GO_Y, PICK_BTN_W, PICK_BTN_H, 12,
                     ok ? UI_BAR_OK : UI_TRACK);
  gfx->drawRoundRect(PICK_GO_X, PICK_GO_Y, PICK_BTN_W, PICK_BTN_H, 12, UI_INK);
  gfx->setTextColor(ok ? UI_INK : UI_DISABLED_TEXT);
  gfx->setTextSize(2);
  gfx->setCursor(PICK_GO_X + (PICK_BTN_W - (int)strlen(T(S_FIGHT)) * 12) / 2,
                 PICK_GO_Y + 14);
  gfx->print(T(S_FIGHT));
  uiDrawRimPageTabs();   // v13k R1: the side tabs page the picker (no rim arc)
  uiChrome();
  gfx->flush();
}

// v13k: GO's rect, so a test can count the taps to a fight without restating it
void uiPickGoRect(int *x, int *y, int *w, int *h) { *x = PICK_GO_X; *y = PICK_GO_Y; *w = PICK_BTN_W; *h = PICK_BTN_H; }
void pickTap(int16_t x, int16_t y) {
  if (int dir = uiPagerTabAt(x, y)) { uiPageBy(dir, true); return; }   // R1 tabs (wrap)
  if (y >= PICK_GO_Y && y <= PICK_GO_Y + PICK_BTN_H &&
      x >= PICK_GO_X && x <= PICK_GO_X + PICK_BTN_W) {
    uint8_t cap = squadCap(pickTrainer, pickHard);
    if (pickChosen() == 0 || pickChosen() > cap) return;   // GO stays inert
    uiOk();
    pickOpen = false;
    if (pickTrainer == PICK_LAN) {
      // The squad is chosen BEFORE the radio comes up, so what gets offered to
      // the peer is what the player picked -- lanOffer() builds lan.mine from
      // squadMask, and the fight is then rebuilt from lan.mine rather than from
      // the party (see startLinkBattle).
      lanOffer(lanWantHost);
      lanOpen = true;
      return;
    }
    // The fight has to be the one the picker just showed you. startTrainerBattle()
    // snapshots gymRegion into btlRegion, so handing the picker's own region back
    // to the chooser here is what keeps the cap you were shown, the leader you
    // were shown and the ladder the badge lands on all the same region -- without
    // giving the function a second source of truth to disagree with.
    gymRegion = pickRegion;
    startTrainerBattle(pickTrainer, pickHard);
    return;
  }
  uint8_t seen = 0, drawn = 0;
  for (uint8_t n = 0; n <= PARTY_SLOTS; n++) {
    if (!pickExists(n)) continue;
    if (seen++ < pickPage * PICK_PER_PAGE) continue;
    if (drawn >= PICK_PER_PAGE) break;
    int cx0 = PICK_X(drawn), cy0 = PICK_Y(drawn);
    drawn++;
    if (x < cx0 || x >= cx0 + PICK_CELL_W || y < cy0 || y >= cy0 + PICK_CELL_H) continue;
    squadMask ^= (1 << n);
    uiOk();
    return;
  }
}

// ---------- LAN battle ----------
// Pairing on a touch-only screen: one device hosts, the other joins, and the
// protocol does the rest. There is no MAC entry because there is no keyboard
// worth typing one on.
// The end of a link fight (v13d) wears the win screen's layout: the title
// in the win screen's place and colour (renderWin), the rival named under it,
// a prize picture, then AGAIN. It was ink text and a button, the same moment
// told with none of the reward.
#define LAN_AGAIN_X 120
#define LAN_AGAIN_W 226
#define LAN_AGAIN_H 56
#define LAN_AGAIN_Y 290    // under the trophy; clear of BACK's hit rect (y 372)
void uiLanAgainRect(int *x, int *y, int *w, int *h) {
  *x = LAN_AGAIN_X; *y = LAN_AGAIN_Y; *w = LAN_AGAIN_W; *h = LAN_AGAIN_H;
}
// A gold cup from primitives, centred on (cx, cy), about 3x a badge's 32 px.
void drawTrophy(int cx, int cy) {
  const uint16_t GOLD = UI_BAR_WARN, DEEP = UI_TEXT_WARN;
  gfx->fillCircle(cx - 34, cy - 16, 15, UI_INK);                 // handles
  gfx->fillCircle(cx + 34, cy - 16, 15, UI_INK);
  gfx->fillCircle(cx - 34, cy - 16, 12, GOLD);
  gfx->fillCircle(cx + 34, cy - 16, 12, GOLD);
  gfx->fillCircle(cx - 34, cy - 16, 6, UI_BG_DAY);
  gfx->fillCircle(cx + 34, cy - 16, 6, UI_BG_DAY);
  gfx->fillRoundRect(cx - 32, cy - 42, 64, 60, 22, UI_INK);      // bowl
  gfx->fillRoundRect(cx - 29, cy - 39, 58, 54, 20, GOLD);
  gfx->fillRect(cx - 29, cy - 39, 58, 14, GOLD);
  gfx->drawFastHLine(cx - 32, cy - 42, 64, UI_INK);
  gfx->fillRect(cx - 18, cy - 33, 6, 34, UI_WHITE);             // shine
  gfx->fillRect(cx - 8, cy + 16, 16, 16, UI_INK);                // stem
  gfx->fillRect(cx - 5, cy + 16, 10, 14, DEEP);
  gfx->fillRoundRect(cx - 28, cy + 30, 56, 16, 4, UI_INK);       // base
  gfx->fillRoundRect(cx - 25, cy + 33, 50, 10, 3, GOLD);
}

void renderLan() {
  gfx->fillScreen(RGB565_BLACK);
  gfx->fillCircle(CX, CY, 231, UI_BG_DAY);
  if (lan.state == LINK_DONE) {
    gfx->setTextColor(lan.youWon ? UI_TEXT_WARN : UI_INK);
    const char *ttl = T(lan.youWon ? S_BTL_WIN : S_BTL_LOSE);
    gfx->setTextSize(3);
    gfx->setCursor(CX - (int)strlen(ttl) * 9, 54);
    gfx->print(ttl);
    if (lan.peerName[0]) {
      char l[40];
      if (lan.youWon) snprintf(l, sizeof(l), T(S_BTL_BEAT), lan.peerName);
      else snprintf(l, sizeof(l), "%s", lan.peerName);
      gfx->setTextColor(UI_INK);
      gfx->setTextSize(2);
      gfx->setCursor(CX - (int)strlen(l) * 6, 96);
      gfx->print(l);
    }
    if (lan.youWon) drawTrophy(CX, 190);
    // Both squads are still in hand on both devices, so going again costs one
    // packet -- there is nothing to re-exchange.
    gfx->fillRoundRect(LAN_AGAIN_X, LAN_AGAIN_Y, LAN_AGAIN_W, LAN_AGAIN_H, 12, UI_BAR_OK);
    gfx->drawRoundRect(LAN_AGAIN_X, LAN_AGAIN_Y, LAN_AGAIN_W, LAN_AGAIN_H, 12, UI_INK);
    gfx->drawRoundRect(LAN_AGAIN_X + 1, LAN_AGAIN_Y + 1, LAN_AGAIN_W - 2, LAN_AGAIN_H - 2, 11, UI_INK);
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(2);
    gfx->setCursor(CX - strlen(T(S_LAN_REMATCH)) * 6, LAN_AGAIN_Y + 20);
    gfx->print(T(S_LAN_REMATCH));
    uiChrome();
    gfx->flush();
    return;
  }
  // v13k: the page the LINK cell grew into is titled LINK, as the cell was
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(T(S_LINK_BTN)) * 6, 44);
  gfx->print(T(S_LINK_BTN));

  const char *msg = T(S_LAN_PICK);
  switch (lan.state) {
    case LINK_HANDSHAKE:
    case LINK_LISTENING: msg = T(S_LAN_WAIT); break;
    case LINK_SQUADS:    msg = T(S_LAN_WAIT); break;
    case LINK_READY:     msg = T(S_LAN_READY); break;
    case LINK_REFUSED:   msg = T(S_LAN_REFUSED); break;
    case LINK_LOST:      msg = T(S_LAN_GONE); break;
    case LINK_DONE:      msg = lan.youWon ? T(S_BTL_WIN) : T(S_BTL_LOSE); break;
    default: break;
  }
  // Size 2 in ink (it was 7 px at 1.3:1); a win is the headline, size 3.
  bool bad = lan.state == LINK_REFUSED || lan.state == LINK_LOST;
  uint8_t msz = (lan.state == LINK_DONE && lan.youWon) ? 3 : 2;
  gfx->setTextColor(bad ? UI_TEXT_BAD : UI_INK);
  // v13k: no "host or join" line -- the two cells say it. A refusal or a lost
  // link still says what happened, over the same two cells.
  if (lan.state != LINK_OFF) printWrapC(msg, CX, 72, msz, 320, 1, 26);

  if (lan.state == LINK_OFF || lan.state == LINK_REFUSED ||
      lan.state == LINK_LOST) {
    // v13k (proxy fix 1, R3): HOST and JOIN are the GYM / LINK cells' twins --
    // two equal filled buttons at the same place. HOST keeps LINK's blue and
    // its icon (you are the link); JOIN is PARTY's green with a ball.
    drawChoiceCell(0, BTLM_FILL[3], 1, T(S_LAN_HOST));
    drawChoiceCell(1, BTLM_FILL[2], 2, T(S_LAN_JOIN));
  } else if (lan.state == LINK_READY) {
    char l[40];
    if (lan.peerName[0]) {
      gfx->setTextColor(UI_INK);
      gfx->setTextSize(2);
      gfx->setCursor(CX - (int)strlen(lan.peerName) * 6, 130);
      gfx->print(lan.peerName);
    }
    snprintf(l, sizeof(l), T(S_LAN_VS), lan.theirsN);
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(2);
    gfx->setCursor(CX - (int)strlen(l) * 6, 150);
    gfx->print(l);

    // Remembered by the peer's MAC (recordRivalResult()), not by name -- a
    // rival who renames themselves between fights keeps their score.
    {
      const uint8_t *rivalMac = linkNowPeerMac();
      const RivalRecord *riv = rivalMac ? pet.findRival(rivalMac) : nullptr;
      uint16_t wins = riv ? riv->wins : 0, losses = riv ? riv->losses : 0;
      gfx->setTextSize(2);
      snprintf(l, sizeof(l), T(wins == 1 ? S_LAN_DEFEATED_1 : S_LAN_DEFEATED_N), wins);
      gfx->setTextColor(UI_TEXT_OK);
      gfx->setCursor(CX - (int)strlen(l) * 6, 170);
      gfx->print(l);
      snprintf(l, sizeof(l), T(losses == 1 ? S_LAN_LOST_1 : S_LAN_LOST_N), losses);
      gfx->setTextColor(UI_TEXT_BAD);
      gfx->setCursor(CX - (int)strlen(l) * 6, 190);
      gfx->print(l);
    }

    gfx->fillRoundRect(120, 220, 226, 56, 12, UI_BAR_OK);
    gfx->drawRoundRect(120, 220, 226, 56, 12, UI_INK);
    gfx->setTextColor(UI_INK);
    gfx->setCursor(CX - strlen(T(S_FIGHT)) * 6, 240);
    gfx->print(T(S_FIGHT));
  }
  gfx->setTextColor(UI_INK_SOFT);
  gfx->setTextSize(2);
  uiChrome();
  gfx->flush();
}

// Hands our chosen squad to the link, then announces.
// Leaving deliberately: tell the peer so it reports at once instead of sitting
// out the timeout, then free the radio -- it costs real current.
void lanLeave() {
  if (lan.live()) lan.sendBye();
  linkNowEnd();
  lan.state = LINK_OFF;
}

static void lanOffer(bool host) {
  // The squad is built BEFORE the radio is touched. What we advertise has to be
  // exactly what the player just chose in the picker, and that does not depend
  // on whether the radio comes up -- doing it the other way round meant a
  // failed radio skipped the squad entirely and left nothing to inspect.
  lan.begin(host, pet.trainerName);
  buildSquad(0, TRAINER_TEAM_MAX, squadMask);
  for (uint8_t i = 0; i < btlSquadN; i++) {
    LinkMon m;
    linkMonFrom(m, btlSquad[i]);
    lan.addMon(m);
  }
  if (!linkNowBegin(&lan)) {          // no radio: say so rather than hanging
    lan.state = LINK_REFUSED;
    return;
  }
  // BOTH sides announce. Which of them ends up hosting is settled by id inside
  // the hello, so the buttons are only a preference -- two players who both tap
  // HOST still get a working fight instead of two authorities, and two who both
  // tap JOIN still get one instead of mutual silence.
  lan.start();
}

void lanTap(int16_t x, int16_t y) {
  if (lan.state == LINK_OFF || lan.state == LINK_REFUSED ||
      lan.state == LINK_LOST) {
    for (int i = 0; i < 2; i++) {
      if (choiceCellAt(x, y) != i) continue;   // v13k: the two cells
      uiOk();
      lanWantHost = (i == 0);
      lanOpen = false;
      pickTrainer = PICK_LAN;
      pickHard = false;
      pickRegion = gymRegion;   // no ladder in a LAN fight; kept in step anyway
      pickPage = 0;
      pickDefault(squadCap(PICK_LAN, false));
      pickOpen = true;
      return;
    }
  } else if (lan.state == LINK_READY) {
    if (x >= 120 && x <= 346 && y >= 220 && y <= 276) {
      uiOk();
      lanOpen = false;
      startLinkBattle();
      return;
    }
  } else if (lan.state == LINK_DONE) {
    if (x >= LAN_AGAIN_X && x <= LAN_AGAIN_X + LAN_AGAIN_W &&
        y >= LAN_AGAIN_Y && y <= LAN_AGAIN_Y + LAN_AGAIN_H) {
      uiOk();
      lan.sendRematch();      // both sides go back to READY and tap FIGHT
      return;
    }
  }
  // a miss does nothing; BACK leaves (v11)
}

// ---------- gym list ----------
// Where row i's badge sits (its centre), and where the name starts after it.
#define GYM_BADGE_DX 22       // badge centre from the row's left edge (32 px art)
#define GYM_NAME_DX 44       // the badge's right edge (38) + 6
#define GYM_LV_PAD 10        // the level's right margin: SOPHOCLES on the bottom row needs it
void uiGymBadgeCenter(int i, int *cx, int *cy) {
  int rx, ry, rw, rh; gymRowRect(i, &rx, &ry, &rw, &rh);
  *cx = rx + GYM_BADGE_DX; *cy = ry + rh / 2;
}
// The span row i's name and level text occupy, for a test to hold apart.
void uiGymRowText(int i, uint8_t idx, int *nameX1, int *lvX0) {
  int rx, ry, rw, rh; gymRowRect(i, &rx, &ry, &rw, &rh);
  const Trainer &t = TRAINERS[idx];
  uint8_t top = 0;
  for (int k = 0; k < t.count; k++) if (t.team[k].level > top) top = t.team[k].level;
  char lv[16]; snprintf(lv, sizeof(lv), "Lv.%u x%u", top, t.count);
  *nameX1 = rx + GYM_NAME_DX + (int)strlen(t.name) * 12 - 2;
  *lvX0 = rx + rw - GYM_LV_PAD - (int)strlen(lv) * 12;
}

// A leader's badge at 1x, centred on (cx, cy): the art the win screen and the
// player card show, in colour when `colour`, else in grey, faded toward `bg`
// so an unearned badge reads as a slot to fill rather than a prize. Leaders
// past the eight gyms (the Elite 4) and regions with no art get a disc in
// the leader's type colour instead -- never another region's badge.
void drawGymBadge(uint8_t region, uint8_t i, int cx, int cy, bool colour, uint16_t bg) {
  const BadgeArt *a = badgeArtFor(region, i);
  if (!a) {
    uint16_t c = i < TRAINER_COUNT ? typeColor(TRAINER_SETS[region % GYM_REGIONS].list[i].type) : UI_TRACK;
    if (!colour) c = badgeGrey(c, bg);
    gfx->fillCircle(cx, cy, 13, c);
    gfx->drawCircle(cx, cy, 13, colour ? UI_INK : BADGE_EDGE_GREY);
    return;
  }
  for (int r = 0; r < BADGE_PX; r++)
    for (int c = 0; c < BADGE_PX; c++) {
      uint8_t v = a->idx[r * BADGE_PX + c];
      if (v == 0xFF) continue;
      uint16_t px = a->pal[v];
      // v13e: an unbeaten badge keeps a 1 px edge in BADGE_EDGE_GREY. Faded
      // grey alone measured 1.78:1 (KOGA) to 2.62:1 against the cream row, so
      // the shape of what is missing was barely there; the edge is >= 3:1.
      uint16_t out = colour ? px : badgeGrey(px, bg);
      if (!colour && badgeEdge(a->idx, r, c)) out = BADGE_EDGE_GREY;
      gfx->fillRect(cx - BADGE_PX / 2 + c, cy - BADGE_PX / 2 + r, 1, 1, out);
    }
}
// A badge pixel on the art's silhouette edge: any of its 8 neighbours is
// transparent or off the art (8, not 4, so a diagonal step of the outline
// leaves no faded pixel showing through).
bool badgeEdge(const uint8_t *idx, int r, int c) {
  for (int k = 0; k < 9; k++) {
    int rr = r + k / 3 - 1, cc = c + k % 3 - 1;
    if (rr == r && cc == c) continue;
    if (rr < 0 || cc < 0 || rr >= BADGE_PX || cc >= BADGE_PX || idx[rr * BADGE_PX + cc] == 0xFF) return true;
  }
  return false;
}
// A colour's luminance as grey, a third of the way toward the plate.
// (Its edge is BADGE_EDGE_GREY: see drawGymBadge.)
uint16_t badgeGrey(uint16_t c, uint16_t bg) {
  int r = (c >> 11) * 255 / 31, g = ((c >> 5) & 63) * 255 / 63, b = (c & 31) * 255 / 31;
  int l = (r * 30 + g * 59 + b * 11) / 100;
  uint16_t grey = C565(l, l, l);
  return lerp565(grey, bg, 1, 3);
}

// The two equal cells of a path choice (R3): 0 left, 1 right. The gym tile's
// GYM / LINK, and the LINK page's HOST / JOIN, at the same place.
void choiceCellRect(int i, int *x, int *y, int *w, int *h) {
  *w = CHOICE_W; *h = CHOICE_H; *y = CHOICE_Y;
  *x = i ? CX + CHOICE_GAP / 2 : CX - CHOICE_GAP / 2 - CHOICE_W;
}
// Which cell a tap is on, or -1. The hit rect is the drawn cell grown 6 px each
// way (still 4 px apart at the gap, and well inside r 229 at the corners).
int choiceCellAt(int16_t x, int16_t y) {
  for (int i = 0; i < 2; i++) {
    int cx, cy, cw, ch; choiceCellRect(i, &cx, &cy, &cw, &ch);
    // 6 px of slack on the three outer sides; none on the inner side, so the
    // 10 px gap between the two cells answers neither
    if (x >= cx - (i ? 0 : 6) && x < cx + cw + (i ? 6 : 0) && y >= cy - 6 && y < cy + ch + 6) return i;
  }
  return -1;
}
// GYM (the leaders' yellow, BAG's fill) and LINK (RUN's blue): two of the
// battle menu's four action colours, ink on each >= 4.5:1 (btlmenu_test).
uint16_t choiceFill(int which) { return which ? BTLM_FILL[3] : BTLM_FILL[1]; }
// The link icon: two rounded plugs and the cord between them, 28 px wide.
void drawLinkIcon(int cx, int cy) {
  for (int s = -1; s <= 1; s += 2) {
    int bx = cx + s * 8 - 6;
    gfx->fillRoundRect(bx, cy - 9, 12, 18, 4, UI_WHITE);
    gfx->drawRoundRect(bx, cy - 9, 12, 18, 4, UI_INK);
    gfx->drawRoundRect(bx + 1, cy - 8, 10, 16, 3, UI_INK);
  }
  gfx->fillRect(cx - 3, cy - 1, 7, 3, UI_INK);
}
// One cell: fill, 2 px ink rim, a 28 px icon over a bold size-2 word -- the
// battle menu's cell, so a child meets the same button everywhere.
void drawChoiceCell(int i, uint16_t fill, int icon, const char *word) { drawChoiceCellN(i, fill, icon, word, nullptr); }
// v13p3: the GYM button carries the badge count beside its badge ("0/56"), now
// the bar's n/N is only ever a page. The badge and the number sit side by side
// on the icon row, centred together; the word stays under them.
const char *gymChoiceCount() {
  static char b[12];
  snprintf(b, sizeof b, "%u/%u", (unsigned)pet.badgeCount(gymHard), (unsigned)(GYM_REGIONS * TRAINER_GYMS));
  return b;
}
void drawChoiceCellN(int i, uint16_t fill, int icon, const char *word, const char *count) {
  int x, y, w, h; choiceCellRect(i, &x, &y, &w, &h);
  gfx->fillRoundRect(x, y, w, h, 16, fill);
  gfx->drawRoundRect(x, y, w, h, 16, UI_INK);
  gfx->drawRoundRect(x + 1, y + 1, w - 2, h - 2, 15, UI_INK);
  const int stack = BTLM_ICON + 8 + 14, top = y + (h - stack) / 2, icy = top + BTLM_ICON / 2;
  int icx = x + w / 2;
  if (count) {                     // [badge] 0/56: 28 px icon, 8 px gap, the number
    int cw = (int)strlen(count) * 12 - 1, rw = BTLM_ICON + 8 + cw;
    icx = x + (w - rw) / 2 + BTLM_ICON / 2;
    gfx->setTextColor(UI_INK);
    btlPrintBold(icx + BTLM_ICON / 2 + 8, icy - 7, 2, count);
  }
  if (icon == 0) drawGymBadge(0, 0, icx, icy, true, fill);   // the first badge, in colour
  else if (icon == 1) drawLinkIcon(icx, icy);
  else drawItemIcon(IT_POKEBALL, icx, icy);
  int tw = (int)strlen(word) * 12 - 1;
  gfx->setTextColor(UI_INK);
  btlPrintBold(x + (w - tw) / 2, top + BTLM_ICON + 8, 2, word);
}
// The gym tile's own screen (SCR_GYMPICK): GYM and LINK, nothing else. The
// strip says GYMS; the badge count is on the GYM button itself (v13p3: it was
// "GYMS n/56" in the strip, where n/N now only ever means the page).
void renderGymChoice() {
  gfx->fillScreen(RGB565_BLACK);
  gfx->fillCircle(CX, CY, 231, UI_BG_DAY);
  drawChoiceCellN(0, choiceFill(0), 0, T(S_GYM_BTN), gymChoiceCount());
  drawChoiceCell(1, choiceFill(1), 1, T(S_LINK_BTN));
  uiChrome();
  gfx->flush();
}

uint8_t gymNextPage() {
  for (uint8_t i = 0; i < TRAINER_COUNT; i++)
    if (!pet.hasBadge(gymRegion, i, gymHard)) return (uint8_t)(i / GYM_ROWS);
  return 0;
}
void renderGyms() {
  gfx->fillScreen(RGB565_BLACK);
  gfx->fillCircle(CX, CY, 231, UI_BG_DAY);
  // The ladder's own region in the title, since a vertical swipe moves between
  // three of them and "GYMS" alone would not say which you are looking at.
  char title[28];
  snprintf(title, sizeof(title), "%s %s", TRAINER_SETS[gymRegion % GYM_REGIONS].region,
           T(S_GYMS));
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(title) * 6, 42);
  gfx->print(title);
  // The badge count used to sit here, directly behind the difficulty pill. The
  // region chooser already shows it per region, which is where you are choosing
  // from, so it was both redundant and in the way.
  // difficulty pill: hard caps YOUR team to the leader's size and level, so it
  // is a different ladder with its own badges rather than a damage multiplier
  const char *dif = T(gymHard ? S_HARD : S_EASY);
  int dw = difPillW(gymHard, 120);      // the tap area asks the same function
  gfx->fillRoundRect(CX - dw / 2, GYMDIF_Y, dw, GYMDIF_H, 12,
                     gymHard ? UI_TEXT_BAD : UI_TRACK);
  gfx->setTextColor(gymHard ? UI_BG_DAY : UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(dif) * 6, GYMDIF_Y + 14);
  gfx->print(dif);

  for (int i = 0; i < GYM_ROWS; i++) {
    uint8_t idx = gymPage * GYM_ROWS + i;
    if (idx >= TRAINER_COUNT) break;
    const Trainer &t = TRAINERS[idx];
    int rx, y, rw, rh;
    gymRowRect(i, &rx, &y, &rw, &rh);
    bool done = pet.hasBadge(gymRegion, idx, gymHard);
    bool open_ = gymUnlocked(idx, gymHard);
    // v13d (D5): one line, [badge] NAME ...... Lv.43 x4. The badge is the
    // leader's own (the win screen's art), grey until beaten and in colour
    // once it is, and a beaten row is a green cell -- what the ladder is
    // FOR, readable without reading. A locked row is INK_SOFT plus a
    // padlock on its badge's corner; the old tick disc is gone (green says it).
    gfx->fillRoundRect(rx, y, rw, rh, 10, done ? UI_BAR_OK : UI_BG_DAY);
    gfx->drawRoundRect(rx, y, rw, rh, 10, open_ ? UI_INK : UI_INK_SOFT);
    uint16_t ink = open_ ? UI_INK : UI_INK_SOFT;
    int bcx, bcy; uiGymBadgeCenter(i, &bcx, &bcy);
    drawGymBadge(gymRegion, idx, bcx, bcy, done, done ? UI_BAR_OK : UI_BG_DAY);
    int nx = rx + GYM_NAME_DX;
    if (!open_) {
      int lx = bcx + 4, ly = bcy;          // the padlock, on the badge's corner
      gfx->fillRoundRect(lx - 2, ly - 2, 18, 24, 4, UI_BG_DAY);
      gfx->drawRoundRect(lx + 2, ly, 10, 12, 4, ink);
      gfx->drawRoundRect(lx + 3, ly + 1, 8, 10, 3, ink);
      gfx->fillRoundRect(lx, ly + 8, 14, 12, 2, ink);
    }
    gfx->setTextColor(ink);
    gfx->setTextSize(2);
    gfx->setCursor(nx, y + 14);
    gfx->print(t.name);
    // the level of the strongest creature: the honest measure of the wall
    uint8_t top = 0;
    for (int k = 0; k < t.count; k++)
      if (t.team[k].level > top) top = t.team[k].level;
    char lv[16];
    snprintf(lv, sizeof(lv), "Lv.%u x%u", top, t.count);
    int lvx = rx + rw - GYM_LV_PAD - (int)strlen(lv) * 12;
    gfx->setTextColor(ink);
    gfx->setCursor(lvx, y + 14);
    gfx->print(lv);
  }
  // The ladder's own LAN button went in v11: it sat where the BACK pill now
  // is, and the region chooser one level up already has LAN BATTLE.
  // v13k (NAVSYS 4c): the region chooser list is gone -- GYM opens straight
  // on this ladder, and the R1 side tabs step its region (n/7, wrapping).
  // The rows still page on the rim (8 leaders, 5 rows): that arc is a list's
  // scroll, not a second way to change region.
  uiDrawRimPageTabs();   // v13p: arrows; the strip says GYMS n/7
  uiChrome();
  gfx->flush();
}

// The region pill under a waiting egg. Tapping it cycles; Pet::setRegion swaps
// the egg to that region's creature, keeping the rarity it was granted and
// remembering each region's answer so flipping back and forth is not a re-roll.
#define EGGREG_X 133
#define EGGREG_Y 374
#define EGGREG_W 200
#define EGGREG_H 34
// The hit area is BIGGER than the pill, like the BOX button and the battle
// grid, and for the same reason: a 34 px target is under UI_TAP_MIN and a
// finger is not a stylus.
//
// The guard band matters more than the padding. Missing this pill fell through
// to pet.eggTap(), and THREE taps hatch the egg -- so fumbling at the region
// selector hatched the very egg you were trying to re-aim. A near miss now
// does nothing at all, which is the correct answer for a control whose
// neighbour is irreversible.
#define EGGREG_PAD 16
#define EGGREG_GUARD 14
int uiEggRegionBottom() { return EGGREG_Y + EGGREG_H; }   // the nav strip starts under it

static void drawEggRegion() {
  char l[24];
  snprintf(l, sizeof(l), "%s >", pet.regionName());
  gfx->fillRoundRect(EGGREG_X, EGGREG_Y, EGGREG_W, EGGREG_H, 10, UI_WHITE);
  gfx->drawRoundRect(EGGREG_X, EGGREG_Y, EGGREG_W, EGGREG_H, 10, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(EGGREG_X + (EGGREG_W - (int)strlen(l) * 12) / 2, EGGREG_Y + 9);
  gfx->print(l);
  // What the pill is for, at size 2 ABOVE it. Under it, at size 1, it sat on
  // the "< PARTY  EXPLORE >" axis label (both at y ~410); that label is not
  // drawn on the egg screen any more, so the pill, the dots and this line
  // each have a band of their own.
  gfx->setTextColor(gNight ? UI_INK_NIGHT : UI_INK_SOFT);
  printWrapC(T(S_EGG_REGION), CX, EGGREG_Y - 34, 2, 400, 1, 18);
}

// True if the tap was on the region pill, so the egg does not also get cracked.
// The egg's region pill: its graphic, and the area that actually accepts a tap.
// Exposed so a test can prove the second is bigger than the first and that a
// near miss does not reach pet.eggTap().
// Geometry for layout_test, asked of the sketch rather than restated there.
int pmdIdleTopRow(const PmdMon &m);
uint8_t pmdScaleFor(const PmdMon &m, uint8_t actId, int groundY, uint8_t maxS, int minTop);
// Which food tile i is while the choice is open, and the map it draws: the
// care row's own tile i (buttons[]), so a test can tap it without a copy.
const char *const *uiFeedIcon(int i) { return (i >= 0 && i < BTN_COUNT) ? FEED_ICONS[i] : nullptr; }

void uiCelebrationBand(int *top, int *bot) { *top = CELEB_Y; *bot = CELEB_Y + CELEB_H; }
int uiPetGround() { return PET_GROUND; }
int uiPetTopMin() { return PET_TOP_MIN; }
int uiTileDotY() { return TILE_DOT_Y; }
// Where your own battle sprite's top row lands, and the bottom of the foe's
// plate it must stay under. -1 when no sprite is loaded.
int btlYouSpriteTop(int *foePlateBottom) {
  if (foePlateBottom) *foePlateBottom = BTL_FOE_PLATE_BOT;
  if (!btlPmd[0].loaded) return -1;
  const int groundY = BTL_YOU_GY;
  uint8_t s = btlScaleFor(btlPmd[0], PMD_IDLE, 0);
  const PmdAct &idle = btlPmd[0].acts[PMD_IDLE];
  int base = idle.base ? idle.base : idle.h;
  return groundY - (base - pmdIdleTopRow(btlPmd[0])) * s;
}

void uiEggPillRect(int *x, int *y, int *w, int *h, bool hitArea) {
  int pad = hitArea ? EGGREG_PAD : 0;
  if (x) *x = EGGREG_X - pad;
  if (y) *y = EGGREG_Y - pad;
  if (w) *w = EGGREG_W + 2 * pad;
  if (h) *h = EGGREG_H + 2 * pad;
}

// 1 = cycled the region, -1 = a near miss that must NOT reach the egg, 0 = not
// ours at all.
static int eggRegionTap(int16_t x, int16_t y) {
  if (!pet.isEgg()) return 0;
  int inset = EGGREG_PAD, guard = EGGREG_PAD + EGGREG_GUARD;
  bool hit = x >= EGGREG_X - inset && x <= EGGREG_X + EGGREG_W + inset &&
             y >= EGGREG_Y - inset && y <= EGGREG_Y + EGGREG_H + inset;
  if (hit) {
    pet.setRegion(nextAvailableRegion(pet.region));
    uiOk();
    return 1;
  }
  bool near = x >= EGGREG_X - guard && x <= EGGREG_X + EGGREG_W + guard &&
              y >= EGGREG_Y - guard && y <= EGGREG_Y + EGGREG_H + guard;
  if (near) { uiDeny(); return -1; }
  return 0;
}

// The region chooser used by the Pokedex and the gym ladder. Each row carries
// its own progress, so the screen answers "where am I up to" as well as "where
// do I want to go".
// (RPICK_X / RPICK_W / RPICK_H: defined with NAV_CONTENT_*, since WILD's
// region cell uses them too, v13k)
#define RPICK_Y(i) (96 + (i) * 70)
// The page dots sit BETWEEN the last row and the LAN button, not over it.
// They used to be at y=366, which is inside the LAN button (336..380) and on
// top of its label -- invisible until a region chooser had more than one page,
// so it appeared the moment Sinnoh made GYM_REGIONS 4 and went unnoticed
// because swipe_test drives the paging and never looks at the pixels.
#define RPICK_DOTS_Y 308
#define RPICK_DOT_R 5
// Guards, not decoration: both of these are the collision that shipped, and a
// static_assert is the only check that cannot be forgotten when somebody moves
// a button. The dots must clear the LAN button below and the last row above.
static_assert(RPICK_DOTS_Y + RPICK_DOT_R < LANBTN_Y,
              "the region-chooser page dots overlap the LAN button");
static_assert(RPICK_DOTS_Y - RPICK_DOT_R > RPICK_Y(RPICK_PER_PAGE - 1) + RPICK_H,
              "the region-chooser page dots overlap the last region row");

// How many regions this mode lists. Gyms genuinely only exist for three
// (GYM_REGIONS); the Pokedex and the starter screen list every REAL region,
// which is GAL_REGIONS -- REGION_COUNT minus the ALL pseudo-region.
//
// This used to be GYM_REGIONS for ALL THREE MODES, with the names read out of
// TRAINER_SETS -- a trainer table driving the Pokedex chooser. So the moment
// Sinnoh landed it had no row, while the gallery's vertical swipe cycled it
// happily: built, reachable, and looking absent. That is the exact failure the
// chooser was added to prevent.
uint8_t rpickRegions(uint8_t mode) {
  return (mode == RPICK_FOR_GYMS) ? (uint8_t)GYM_REGIONS : (uint8_t)GAL_REGIONS;
}

uint8_t rpickPageCount(uint8_t mode) {
  uint8_t n = rpickRegions(mode);
  uint8_t p = (uint8_t)((n + RPICK_PER_PAGE - 1) / RPICK_PER_PAGE);
  return p ? p : 1;
}

// The chooser WRAPS rather than closing off the end, unlike the other paged
// screens. It is the root of its own screen, and at first boot there is
// nowhere to go back to at all -- exiting would strand the player before they
// have chosen anything.
// Which chooser is on the panel, or 0xFF for none. THE single answer: the
// swipe handler and swipe_test both ask this rather than each deciding.
uint8_t rpickModeNow() {
  switch (uiCurrentScreen()) {
    case SCR_REGION:  return RPICK_FOR_START;
    case SCR_DEXPICK: return RPICK_FOR_DEX;
    // v13k: SCR_GYMPICK is the GYM / LINK choice now, not a region list; the
    // ladder's own R1 tabs choose the gym region
    default: return 0xFF;
  }
}

static bool rpickSwipe(int dir) {
  uint8_t mode = rpickModeNow();
  if (mode == 0xFF) return false;
  uint8_t pages = rpickPageCount(mode);
  int p = (int)rpickPage + (dir > 0 ? -1 : 1);
  if (p < 0) p = pages - 1;
  if (p >= pages) p = 0;
  if (p != (int)rpickPage) uiOk();   // one page: nothing moved, nothing to hear
  rpickPage = (uint8_t)p;
  return true;
}

// One region cell: the name at size 3 and its count at size 2 on the right.
// The Pokedex chooser's row, and since v13k the WILD screen's region (between
// the R1 tabs) -- one function, so the two cannot drift.
void drawRegionCell(int y, const char *nm, const char *sub, bool open) {
  gfx->fillRoundRect(RPICK_X, y, RPICK_W, RPICK_H, 12, open ? UI_WHITE : UI_BG_DAY);
  gfx->drawRoundRect(RPICK_X, y, RPICK_W, RPICK_H, 12, open ? UI_INK : UI_INK_SOFT);
  gfx->setTextColor(open ? UI_INK : UI_INK_SOFT);
  gfx->setTextSize(3);
  gfx->setCursor(RPICK_X + 18, y + 12);
  gfx->print(nm);
  if (sub && sub[0]) {
    gfx->setTextColor(UI_INK_SOFT);
    gfx->setTextSize(2);
    gfx->setCursor(RPICK_X + RPICK_W - 18 - (int)strlen(sub) * 12, y + 22);
    gfx->print(sub);
  }
}

static void renderRegionPick(uint8_t mode) {
  bool forGyms = (mode == RPICK_FOR_GYMS);
  uint8_t nreg = rpickRegions(mode);
  uint8_t pages = rpickPageCount(mode);
  if (rpickPage >= pages) rpickPage = 0;
  uint8_t first = (uint8_t)(rpickPage * RPICK_PER_PAGE);
  gfx->fillScreen(RGB565_BLACK);
  gfx->fillCircle(CX, CY, 231, UI_BG_DAY);
  char ttl[40];
  if (mode == RPICK_FOR_START) snprintf(ttl, sizeof(ttl), "%s", T(S_CHOOSE_REGION));
  else if (forGyms) snprintf(ttl, sizeof(ttl), "%s", T(S_GYMS));
  else snprintf(ttl, sizeof(ttl), "%s", T(S_TAB_DEX));   // M2: the count lives on the button
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(ttl) * 6, 48);
  if (!uiNavTitleOff()) gfx->print(ttl);   // the strip names it once, over the dots

  for (uint8_t row = 0; row < RPICK_PER_PAGE; row++) {
    uint8_t i = (uint8_t)(first + row);
    if (i >= nreg) break;
    int y = RPICK_Y(row);
    // The sprite pack is the gate. A region without it is drawn GREYED with a
    // reason rather than dropped from the list: hiding it would say "this
    // region does not exist" when what we mean is "download its pack".
    bool open = forGyms || regionAvailable(i);
    const char *nm = forGyms ? TRAINER_SETS[i].region : REGIONS[i].name;
    // v13d: first boot carries the same cell as the Pokedex chooser -- the
    // region's count (0/151 on a new save says how big each world is). It
    // still never names the starter: that would give away the next screen.
    char sub[28];
    sub[0] = 0;
    if (!open)
      snprintf(sub, sizeof(sub), "%s", T(S_NEED_PACK));
    else if (mode == RPICK_FOR_GYMS)
      snprintf(sub, sizeof(sub), T(S_BADGES_FMT), pet.badgeCountIn(i, gymHard));
    else   // RPICK_FOR_DEX and RPICK_FOR_START: one cell for both choosers
      snprintf(sub, sizeof(sub), "%u/%u", (unsigned)regionDexRegistered(i),
               (unsigned)regionDexSize(i));
    drawRegionCell(y, nm, sub, open);
  }
  if (forGyms) {
    gfx->fillRoundRect(LANBTN_X, LANBTN_Y, LANBTN_W, LANBTN_H, 11, UI_BG_DAY);
    gfx->drawRoundRect(LANBTN_X, LANBTN_Y, LANBTN_W, LANBTN_H, 11, UI_INK);
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(2);
    gfx->setCursor(CX - strlen(T(S_LAN)) * 6, LANBTN_Y + 14);
    gfx->print(T(S_LAN));
  }
  // v13k R1: the side tabs replace the page dots
  if (pages > 1) uiDrawRimPageTabs();
  if (mode != RPICK_FOR_START) {          // first boot has nowhere to go back to
    gfx->setTextColor(UI_INK_SOFT);
    gfx->setTextSize(2);
  } else if (pages > 1) {
    // v13p: first boot has no BACK, so the page it is on ("1/3") sits where
    // the strip's name goes on every other screen. v13p2 (gate M4): on the
    // same dark strip, cream on ink, not bare ink on the page
    const char *pg = uiTabPageText();
    uiNavStripFill();
    gfx->setTextColor(UI_BG_DAY);
    gfx->setTextSize(2);
    gfx->setCursor(CX - (int)strlen(pg) * 6, NAV_NAME_Y);
    gfx->print(pg);
  }
  uiChrome();
  gfx->flush();
}

// Returns the region tapped, or -1. Takes the mode because the row on screen is
// an offset into the current page, not the region index -- and because a region
// whose sprite pack is missing must not be selectable, which is the whole point
// of the gate. The chooser still SHOWS it, greyed, saying why.
static int regionPickTap(int16_t x, int16_t y, uint8_t mode) {
  // v13k R1: a tab pages (wrapping) and is never a row
  if (int dir = uiPagerTabAt(x, y)) { uiPageBy(dir, true); return -1; }
  if (x < RPICK_X || x > RPICK_X + RPICK_W) return -1;
  uint8_t nreg = rpickRegions(mode);
  for (uint8_t row = 0; row < RPICK_PER_PAGE; row++) {
    uint8_t i = (uint8_t)(rpickPage * RPICK_PER_PAGE + row);
    if (i >= nreg) break;
    if (y >= RPICK_Y(row) && y <= RPICK_Y(row) + RPICK_H) {
      if (mode != RPICK_FOR_GYMS && !regionAvailable(i)) {
        uiDeny();      // locked: say no out loud rather than do nothing
        return -1;
      }
      return i;
    }
  }
  return -1;
}

// ---------- level-up learn prompt ----------
void renderLearn() {
  gfx->fillScreen(RGB565_BLACK);
  gfx->fillCircle(CX, CY, 231, UI_BG_DAY);
  uint8_t mv = pet.learnOffer();
  char head[40];
  const char *nm = pet.nick[0] ? pet.nick : DEX_TBL[pet.speciesId].name;
  snprintf(head, sizeof(head), T(S_LEARN_Q), nm);
  gfx->setTextColor(UI_INK);
  // the question is the decision: size 2, held to the glass at this height
  printWrapC(head, CX, 46, 2, 300, 1, 18);
  const char *move = moveName(mv);
  int moveSize = strlen(move) <= 17 ? 3 : 2;
  gfx->setTextColor(readableOn(DEX_TBL[pet.speciesId].accent, UI_BG_DAY, 4.5f));
  gfx->setTextSize(moveSize);
  gfx->setCursor(CX - (int)strlen(move) * moveSize * 3, moveSize == 3 ? 68 : 74);
  gfx->print(move);

  for (int i = 0; i < MOVE_SLOTS; i++) drawMoveRow(LEARN_ROW_Y(i), pet.moves[i], false, pet.speciesId);

  gfx->fillRoundRect(70, LEARN_SKIP_Y, 326, 44, 12, UI_TRACK);
  gfx->drawRoundRect(70, LEARN_SKIP_Y, 326, 44, 12, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(T(S_LEARN_SKIP)) * 6, LEARN_SKIP_Y + 14);
  gfx->print(T(S_LEARN_SKIP));
  uiDrawNavHint();   // "Finish here first", when back was refused (v11)
  gfx->flush();
}

// pagina 2: medallas con etiqueta descriptiva
void renderCardMedals() {
  int got = 0;
  for (int i = 0; i < MED_COUNT; i++)
    if (pet.hasMedal(1 << i)) got++;
  char head[20];
  snprintf(head, sizeof(head), T(S_MEDALS_FMT), got, MED_COUNT);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(head) * 9, 48);
  gfx->print(head);

  for (int i = 0; i < MED_COUNT; i++) {
    int x = 28 + (i % 2) * 206, y = 104 + (i / 2) * 54;
    bool g = pet.hasMedal(1 << i);
    gfx->fillRoundRect(x, y, 196, 44, 10, g ? UI_BAR_OK : UI_TRACK);
    if (g) {  // marca de conseguida
      gfx->fillCircle(x + 22, y + 22, 11, UI_BG_DAY);
      gfx->setTextColor(UI_TEXT_OK);
      gfx->setTextSize(2);
      gfx->setCursor(x + 16, y + 13);
      gfx->print("v");
    }
    gfx->setTextColor(g ? UI_INK : UI_INK_SOFT);   // cream on green was 2.1:1
    gfx->setTextSize(2);
    gfx->setCursor(x + 44, y + 14);
    gfx->print(medalDesc(i));
  }
}

void renderCard() {
  gfx->fillScreen(RGB565_BLACK);
  gfx->fillCircle(CX, CY, 231, UI_BG_DAY);
  if (cardPage == 0) renderCardProfile();
  else if (cardPage == 1) renderCardStats();
  else renderCardMoves();

  // One page indicator, not two (v11): the rim scrollbar uiChrome() draws is
  // the one every paged screen has, so the row of dots that sat at y 374 --
  // now the BACK pill's band -- went.
  uiChrome();
  gfx->flush();
}

// ---------- menu overlay ----------

// Row labels are built fresh each frame because two of them carry live counts.
static void menuRowLabel(int i, char *out, size_t n) {
  switch (i) {
    case 0: snprintf(out, n, "%s", T(S_STATS)); break;
    case 1: snprintf(out, n, "%s", T(S_BAG)); break;
    case 2: snprintf(out, n, "%s", T(S_TAB_DEX)); break;   // + the ball and n/N (drawMenu)
    case 3: snprintf(out, n, "%s", T(S_SETTINGS)); break;
    case 4: snprintf(out, n, "%s", T(S_RETIRE)); break;
    default: snprintf(out, n, "%s", T(S_RELEASE_BTN)); break;
  }
}

// Where a menu row is, asked of the firmware rather than restated.
//
// touch_test held the literal `104 + 16 + 22` next to a comment claiming it was
// MENU_ROW_Y(0) + 22 -- which it never was. It landed one pixel inside row 0
// and passed for that reason alone, until the panel gained a sixth row and the
// same tap started opening the BAG. A test that keeps its own copy of a layout
// proves the transcription; see CLAUDE.md on rpickPageCount() and
// uiButtonHeights(), which exist for exactly this.
int uiMenuRowCenterY(int i) { return MENU_ROW_Y(i) + MENU_ROW_H / 2; }
// the panel and a row, for tests that measure the drawn style
void uiMenuRects(int i, int *px, int *py, int *pw, int *ph, int *rx, int *ry, int *rw, int *rh) {
  *px = MENU_X; *py = MENU_Y; *pw = MENU_W; *ph = MENU_H;
  *rx = MENU_X + 18; *ry = MENU_ROW_Y(i); *rw = MENU_W - 36; *rh = MENU_ROW_H;
}

void drawMenu() {
  // dim the game behind the panel so the overlay reads as modal, and so it is
  // obvious that tapping the darkened area is a way out
  uiScrim();

  // v13: the overlay look every dialog has -- the plates' cream with a 2 px
  // ink rim, and each row a pill (round ends, 2 px rim) like the dialogs'
  // buttons and BACK; a live row is white on the cream, so it still reads
  // as a button, a dead one the neutral track, RELEASE the destructive red
  gfx->fillRoundRect(MENU_X, MENU_Y, MENU_W, MENU_H, 30, UI_BG_DAY);
  gfx->drawRoundRect(MENU_X, MENU_Y, MENU_W, MENU_H, 30, UI_INK);
  gfx->drawRoundRect(MENU_X + 1, MENU_Y + 1, MENU_W - 2, MENU_H - 2, 29, UI_INK);

  for (int i = 0; i < MENU_ROWS; i++) {
    int y = MENU_ROW_Y(i);
    bool rel = (i == MENU_ROW_RELEASE);
    bool dead = (i == 4 && !pet.canRetireNow()) || (rel && !uiCanReleaseLive());
    const int pr = MENU_ROW_H / 2;
    gfx->fillRoundRect(MENU_X + 18, y, MENU_W - 36, MENU_ROW_H, pr,
                       dead ? UI_TRACK : rel ? UI_TEXT_BAD : UI_WHITE);
    gfx->drawRoundRect(MENU_X + 18, y, MENU_W - 36, MENU_ROW_H, pr, UI_INK);
    gfx->drawRoundRect(MENU_X + 19, y + 1, MENU_W - 38, MENU_ROW_H - 2, pr - 1, UI_INK);
    char lbl[28];
    menuRowLabel(i, lbl, sizeof(lbl));
    gfx->setTextColor(rel && !dead ? UI_WHITE : UI_INK);
    gfx->setTextSize(2);
    if (i == 2) {          // DEX, then the ball and n/N: a count, never a page (M2)
      int ww = (int)strlen(lbl) * 12 - 2, gw = ww + 16 + uiDexCountW(), gx = CX - gw / 2;
      gfx->setCursor(gx, y + MENU_ROW_H / 2 - 8);
      gfx->print(lbl);
      drawDexCount(gx + ww + 16, y + MENU_ROW_H / 2 - 8, UI_INK);
      continue;
    }
    gfx->setCursor(CX - (int)strlen(lbl) * 6, y + MENU_ROW_H / 2 - 8);
    gfx->print(lbl);
  }
  uiDrawInsideStrip();   // the menu is drawn after uiChrome(), so it owns its strip
}

// ---------- who you are raising ----------

// Exchange the creature on the main screen with a stored one.
//
// A TRUE exchange: the live pet takes the slot the newcomer vacates, so this
// needs no free slot and nothing can be lost. Both records carry their full
// care state, so swapping away and back returns the creature exactly as it was
// rather than handing back a blanked copy -- which is the whole reason
// PartyMon grew a care block.
//
// An EGG is the one asymmetric case: it has nothing to bank, so the slot simply
// empties. That is what the old frozen BRING BACK did, and it is the only way
// this can cost you anything.
//
// switchTo() is called BEFORE either party write, and both are skipped if it
// reports its save failed. This used to be the other order -- bank the
// outgoing pet into the slot first, then switchTo() the incoming one -- and
// on real hardware that put the SAME creature in two places at once: the
// party write always landed, and a failed checkpoint write left the pet's
// own on-disk record still showing the OUTGOING pet as live, so a reboot
// before the next successful save reloaded it as live AND banked. Skipping
// both party writes on a failed switchTo() cannot lose the outgoing pet --
// it is still sitting in this pet's own fields in RAM, and the next
// successful save (the existing pendingSave/retryDue() machinery) persists
// whatever is currently live -- it can only cost the last few seconds of its
// care state if a crash lands in the narrow window before that catches up,
// which is the same trade every other save() caller already makes.
// Retried before giving up, rather than accepting the first failure as final
// -- saveHealthy()'s own rule is "a single short write can be a transient,
// three in a row is not coming back on its own", and focusSwap() used to not
// follow that rule at all. Real hardware showed these failures clearing up
// within the same session with nothing else changing, which is exactly the
// transient shape this retries for. Each attempt is a real flash write
// (~1s stall on this chip), so a genuinely broken NVS costs a few seconds of
// visible pause here -- a fair price for not orphaning a creature over it.
#define FOCUS_SWAP_RETRIES 3

void focusSwap(uint8_t slot) {
  if (slot >= PARTY_SLOTS) return;
  PartyMon incoming = party.slots[slot];   // by value: the slot is about to change
  if (incoming.empty()) return;
  bool wasEgg = pet.isEgg();
  PartyMon outgoing = wasEgg ? PartyMon() : pet.toPartyMon();   // read BEFORE switchTo() overwrites it

  bool ok = false;
  for (uint8_t i = 0; i < FOCUS_SWAP_RETRIES && !ok; i++) ok = pet.switchTo(incoming);
  if (!ok) {
    // Roll back to what was live before, rather than leaving `incoming` on
    // screen with `outgoing` orphaned -- neither live nor banked anywhere,
    // recoverable only by a reboot landing on a stale checkpoint before the
    // next autosave overwrites it. This is a real bug that shipped: real
    // hardware left a starter unreachable through any UI path until reboot.
    // If THIS save also fails, RAM and disk already agree on `outgoing` --
    // it was never touched -- so nothing is lost either way, only another
    // entry in the existing pendingSave/retryDue() retry queue.
    Serial.println("focus swap: pet checkpoint failed after retries, rolling back");
    pet.switchTo(outgoing);
    return;
  }
  if (wasEgg) party.releaseAt(slot);
  else party.replaceAt(slot, outgoing);
}

// ---------- the bag ----------

// How many pages the field bag needs. One even when empty, so the screen can
// say so instead of drawing nothing and reading as a crash.
uint8_t bagPages() {
  uint8_t n = bag.distinctCount();
  return n ? (uint8_t)((n + BAG_PER_PAGE - 1) / BAG_PER_PAGE) : 1;
}

int uiBagRowCenterY(int i) { return BAG_ROW_Y(i) + 25; }

// A toast over the bag: what the last item did. Not a dialog -- using a vitamin
// is not a decision, and a confirmation for every tap would make training worse
// than the punching bag it competes with.
static char bagMsg[40] = "";
static uint32_t bagMsgUntil = 0;

static void bagSay(const char *fmt, const char *arg) {
  snprintf(bagMsg, sizeof(bagMsg), fmt, arg);
  bagMsgUntil = millis() + 2200;
}

// Applies a field item to the live pet. Returns false when the item was valid
// but had nothing to do -- a fully trained stat, say -- which the caller reports
// rather than silently consuming the item.
static bool bagUseOnPet(ItemKey k) {
  const ItemEntry &e = itemEntry(k);
  if (e.category != IC_TRAIN) return false;
  // The IV-bound ceiling applies here exactly as it does to the punching bag and
  // to a gym reward. An item that could push past trMaxFor() would make the IV
  // roll decorative, which is the one thing it must not be.
  uint8_t *cur;
  uint8_t cap;
  switch ((uint8_t)e.param) {
    case TRAIN_ATK: cur = &pet.trAtk; cap = pet.trMaxAtk(); break;
    case TRAIN_DEF: cur = &pet.trDef; cap = pet.trMaxDef(); break;
    default:        cur = &pet.trSpe; cap = pet.trMaxSpe(); break;
  }
  if (*cur >= cap) return false;
  uint16_t next = (uint16_t)*cur + e.amount;
  *cur = next > cap ? cap : (uint8_t)next;
  pet.saveNow();
  return true;
}

// Where bag row i's picture sits: the mart's rule (uiMartIconCenter), on the
// bag's own row.
#define BAG_ROW_X 76
void uiBagIconCenter(int row, int *cx, int *cy) {
  *cx = BAG_ROW_X + 6 + ITEM_DISC_R; *cy = BAG_ROW_Y(row) + 25;
}
#define BAG_TEXT_X (BAG_ROW_X + 6 + 2 * ITEM_DISC_R + 6)
void renderBag() {
  gfx->fillScreen(RGB565_BLACK);
  gfx->fillCircle(CX, CY, 231, UI_BG_DAY);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(T(S_BAG)) * 6, 40);
  gfx->print(T(S_BAG));

  uint8_t n = bag.distinctCount();
  uint8_t pages = bagPages();
  if (bagPage >= pages) bagPage = 0;
  if (!n) {
    gfx->setTextColor(UI_INK_SOFT);
    gfx->setCursor(CX - (int)strlen(T(S_BAG_EMPTY)) * 6, CY - 8);
    gfx->print(T(S_BAG_EMPTY));
  }
  for (uint8_t i = 0; i < BAG_PER_PAGE; i++) {
    uint8_t idx = (uint8_t)(bagPage * BAG_PER_PAGE + i);
    if (idx >= n) break;
    ItemKey k = bag.keyAt(idx);
    int y = BAG_ROW_Y(i);
    bool usable = itemUsableInField(k);
    gfx->fillRoundRect(76, y, 314, 50, 10, usable ? UI_WHITE : UI_TRACK);
    gfx->drawRoundRect(76, y, 314, 50, 10, UI_INK);
    // v13d: the mart row's cell -- the item's picture on its disc at the
    // row's left, the name after it -- so a ball reads as a ball unread
    { int icx, icy; uiBagIconCenter(i, &icx, &icy); drawItemIcon(k, icx, icy); }
    gfx->setTextColor(usable ? UI_INK : UI_INK_SOFT);   // still readable: it is your inventory
    gfx->setTextSize(2);
    gfx->setCursor(BAG_TEXT_X, y + 17);
    gfx->print(itemEntry(k).name);
    char cnt[8];
    snprintf(cnt, sizeof(cnt), "x%u", bag.count(k));
    gfx->setCursor(374 - (int)strlen(cnt) * 12, y + 17);
    gfx->print(cnt);
  }
  // A page NUMBER, not a dot row: the catalogue is append-only and a dot per
  // page stopped fitting the round panel once the Pokedex reached 25 of them.
  if (pages > 1) {
    char pg[12];
    snprintf(pg, sizeof(pg), "%u/%u", bagPage + 1, pages);
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(2);
    gfx->setCursor(CX - (int)strlen(pg) * 6, 386);
    gfx->print(pg);
  }
  if (bagMsgUntil && millis() < bagMsgUntil) {
    gfx->fillRoundRect(66, CY - 26, 334, 52, 12, UI_WHITE);
    gfx->drawRoundRect(66, CY - 26, 334, 52, 12, UI_INK);
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(2);
    gfx->setCursor(CX - (int)strlen(bagMsg) * 6, CY - 8);
    gfx->print(bagMsg);
  }
  gfx->setTextColor(UI_INK_SOFT);
  gfx->setTextSize(2);
  uiChrome();
  gfx->flush();
}

void bagTap(int16_t x, int16_t y) {
  uint8_t n = bag.distinctCount();
  for (uint8_t i = 0; i < BAG_PER_PAGE; i++) {
    uint8_t idx = (uint8_t)(bagPage * BAG_PER_PAGE + i);
    if (idx >= n) break;
    int ry = BAG_ROW_Y(i);
    if (x < 76 || x > 390 || y < ry || y > ry + 50) continue;
    ItemKey k = bag.keyAt(idx);
    if (!itemUsableInField(k) || pet.isEgg()) { uiDeny(); return; }
    if (!bagUseOnPet(k)) { uiDeny(); bagSay("%s", T(S_ITEM_NOUSE)); return; }
    bag.consume(k);
    uiOk();
    bagSay(T(S_ITEM_USED), itemEntry(k).name);
    return;
  }
  // anywhere else does nothing; BACK closes the bag (v11)
}

// ---------- the Poke Mart ----------
//
// 1 pedometer step = $1 (Pet::addSteps()), spent here on the real games' own
// Poke Mart prices (see items.h). The catalogue is DERIVED from itemEntry().price
// rather than a second list kept here -- the same reasoning as the bag's
// weighted drop table, so a future item only needs a price to appear.

// v13: every item has a picture, so a child who cannot read the row still
// knows a ball from a potion. Original art from primitives (no sprites): a
// capture ball in four colourways, a spray bottle in three, a cure bottle, and
// three vitamin jars. Drawn on a white item disc of radius ITEM_DISC_R, the
// way an item sits in its slot; every shape goes through gfx (fbOp sees it).
// (ITEM_DISC_R is defined with the bag's geometry, which uses it first.)
static void itemBallHalf(int cx, int cy, int r, uint16_t top, uint16_t bot) {
  for (int dy = -r; dy <= r; dy++) {
    int hw = (int)sqrtf((float)(r * r - dy * dy));
    gfx->drawFastHLine(cx - hw, cy + dy, 2 * hw + 1, dy < 0 ? top : bot);
  }
}
void drawItemIcon(uint8_t k, int cx, int cy) {   // k: an ItemKey
  gfx->fillCircle(cx, cy, ITEM_DISC_R, UI_WHITE);
  gfx->drawCircle(cx, cy, ITEM_DISC_R, UI_INK);
  const ItemEntry &e = itemEntry(k);
  if (e.category == IC_BALL) {
    static const uint16_t TOP[4] = { C565(0xE8, 0x40, 0x38), C565(0x38, 0x70, 0xE0),
                                     C565(0x30, 0x30, 0x38), C565(0x8A, 0x40, 0xC8) };
    int v = k - IT_POKEBALL; if (v < 0 || v > 3) v = 0;
    const int r = 12;
    itemBallHalf(cx, cy, r, TOP[v], UI_WHITE);
    if (v == 1) {                       // two red flashes on the blue
      gfx->fillRect(cx - 9, cy - 8, 4, 5, C565(0xE8, 0x40, 0x38));
      gfx->fillRect(cx + 6, cy - 8, 4, 5, C565(0xE8, 0x40, 0x38));
    } else if (v == 2) {                // yellow bands on the dark top
      gfx->fillRect(cx - 9, cy - 9, 5, 7, C565(0xF8, 0xD0, 0x30));
      gfx->fillRect(cx + 5, cy - 9, 5, 7, C565(0xF8, 0xD0, 0x30));
    } else if (v == 3) {                // pink spots on the purple
      gfx->fillCircle(cx - 6, cy - 7, 2, C565(0xF0, 0x80, 0xC0));
      gfx->fillCircle(cx + 6, cy - 7, 2, C565(0xF0, 0x80, 0xC0));
    }
    gfx->fillRect(cx - r, cy - 1, 2 * r + 1, 3, UI_INK);
    gfx->drawCircle(cx, cy, r, UI_INK);
    gfx->fillCircle(cx, cy, 4, UI_INK);
    gfx->fillCircle(cx, cy, 2, UI_WHITE);
  } else if (e.category == IC_HEAL || e.category == IC_CURE) {
    uint16_t body = e.category == IC_CURE ? C565(0xF2, 0xD0, 0x40)
                  : k == IT_SUPERPOTION ? C565(0xF0, 0x98, 0x30)
                  : k == IT_HYPERPOTION ? C565(0xE0, 0x48, 0x98) : C565(0x9A, 0x5B, 0xD0);
    gfx->fillRect(cx - 5, cy - 14, 10, 4, UI_INK);                      // the trigger cap
    gfx->fillRect(cx - 3, cy - 10, 6, 4, C565(0xC8, 0xC8, 0xD0));     // the neck
    gfx->drawRect(cx - 3, cy - 10, 6, 4, UI_INK);
    gfx->fillRoundRect(cx - 9, cy - 6, 18, 19, 5, body);
    gfx->drawRoundRect(cx - 9, cy - 6, 18, 19, 5, UI_INK);
    if (e.category == IC_CURE) {                                          // a white plus
      gfx->fillRect(cx - 1, cy - 2, 3, 11, UI_WHITE);
      gfx->fillRect(cx - 5, cy + 2, 11, 3, UI_WHITE);
    } else {
      gfx->fillRect(cx - 6, cy - 3, 3, 9, UI_WHITE);                     // the shine
    }
  } else {                                                                // a vitamin jar
    uint16_t jar = k == IT_IRON ? C565(0x60, 0x80, 0xB0)
                 : k == IT_CARBOS ? C565(0x50, 0xB0, 0x58) : C565(0xD8, 0x50, 0x40);
    gfx->fillRoundRect(cx - 10, cy - 7, 20, 20, 4, jar);
    gfx->drawRoundRect(cx - 10, cy - 7, 20, 20, 4, UI_INK);
    gfx->fillRect(cx - 11, cy - 13, 22, 6, C565(0xB8, 0xB8, 0xC0));    // the lid
    gfx->drawRect(cx - 11, cy - 13, 22, 6, UI_INK);
    gfx->fillRect(cx - 10, cy - 1, 20, 7, UI_WHITE);                    // the label
    gfx->drawFastHLine(cx - 10, cy - 1, 20, UI_INK);
    gfx->drawFastHLine(cx - 10, cy + 5, 20, UI_INK);
  }
}
// Where a row's picture sits: a disc at the row's left, the name after it.
void uiMartIconCenter(int row, int *cx, int *cy) {
  *cx = MART_ROW_X + 6 + ITEM_DISC_R; *cy = MART_ROW_Y(row) + MART_ROW_H / 2;
}
#define MART_TEXT_X (MART_ROW_X + 6 + 2 * ITEM_DISC_R + 6)

uint8_t martPages() {
  uint8_t n = martSellableCount();
  return n ? (uint8_t)((n + MART_PER_PAGE - 1) / MART_PER_PAGE) : 1;
}

void renderMart() {
  int h = sceneHour();
  gNight = pet.sleeping || h < 6 || h >= 20;
  drawScene(pet.isEgg() ? 0 : DEX_TBL[pet.speciesId].biome, millis(), gNight);

  if (!uiNavTitleOff()) {   // the strip names it once, over the dots
  gfx->fillRoundRect(78, 28, 310, 54, 14, UI_BG_DAY);
  gfx->drawRoundRect(78, 28, 310, 54, 14, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - (int)strlen(T(S_MART)) * 9, 44);
  gfx->print(T(S_MART));
  }

  // v13: the wallet is size 2, quieter than the MART title above it (it was
  // size 4, the loudest thing on the screen), and the pedometer bookkeeping is
  // one short line, "1 step = $1"; the lifetime step count left this screen
  // (STATS on the console still prints it). Both stand on the painted scene,
  // so each gets a plate, and inkColor() keeps them legible after dark.
  uint16_t ink = inkColor();
  char wl[24];
  snprintf(wl, sizeof(wl), T(S_WALLET_FMT), (unsigned long)pet.wallet);
  gfx->setTextColor(ink);
  gfx->setTextSize(2);
  uiPlateText(CX - (int)strlen(wl) * 6, 120, (int)strlen(wl), 2, ink);
  gfx->setCursor(CX - (int)strlen(wl) * 6, 120);
  gfx->print(wl);
  uiPlateText(CX - (int)strlen(T(S_MART_RATE)) * 6, 150, (int)strlen(T(S_MART_RATE)), 2, ink);
  gfx->setCursor(CX - (int)strlen(T(S_MART_RATE)) * 6, 150);
  gfx->print(T(S_MART_RATE));

  uint8_t n = martSellableCount();
  uint8_t pages = martPages();
  if (martPage >= pages) martPage = 0;
  for (uint8_t i = 0; i < MART_PER_PAGE; i++) {
    uint8_t idx = (uint8_t)(martPage * MART_PER_PAGE + i);
    if (idx >= n) break;
    ItemKey k = martKeyAt(idx);
    uint16_t price = itemEntry(k).price;
    bool afford = pet.wallet >= price;
    int y = MART_ROW_Y(i);
    // Green when affordable, matching Settings' SND ON pill (UI_BAR_OK /
    // UI_BG_DAY); grey/dimmed otherwise, matching the bag's unusable rows.
    gfx->fillRoundRect(MART_ROW_X, y, MART_ROW_W, MART_ROW_H, 10, afford ? UI_BAR_OK : UI_TRACK);
    gfx->drawRoundRect(MART_ROW_X, y, MART_ROW_W, MART_ROW_H, 10, UI_INK);
    { int icx, icy; uiMartIconCenter(i, &icx, &icy); drawItemIcon(k, icx, icy); }
    gfx->setTextColor(afford ? UI_INK : UI_DISABLED_TEXT);
    gfx->setTextSize(2);
    gfx->setCursor(MART_TEXT_X, y + 16);
    gfx->print(itemEntry(k).name);
    char pr[10];
    snprintf(pr, sizeof(pr), "$%u", price);
    gfx->setCursor(MART_ROW_X + MART_ROW_W - 8 - (int)strlen(pr) * 12, y + 16);   // 8: room for HYPER POTION beside its picture
    gfx->print(pr);
  }
  // No "1/4" under the rows: there is no room above the BACK pill's hit rect,
  // and the rim scrollbar already says which page of how many (v11b).
  (void)pages;

  // Asked before it happens -- what the choice costs is on screen before the
  // tap, same rule as the release/retire dialogs.
  if (!martConfirmItem) uiDrawRimPageTabs();   // v13k R1: the side tabs page the Mart
  if (martConfirmItem) {
    char q[40];
    snprintf(q, sizeof(q), T(S_MART_BUY_Q), itemEntry(martConfirmItem).name);
    char cost[24];
    snprintf(cost, sizeof(cost), T(S_MART_PRICE_FMT),
             (unsigned long)itemEntry(martConfirmItem).price);
    // the thing being bought, as its row shows it, over the question: the
    // picture says what the question asks to a child who cannot read it
    extern int gDlgPictureH, gDlgPictureY;   // with drawDialog(), below
    gDlgPictureH = 2 * ITEM_DISC_R + 1 + 10;
    drawConfirmPanel(q, cost, nullptr, UI_INK_SOFT, T(S_YES), T(S_NO), false);
    drawItemIcon(martConfirmItem, CX, gDlgPictureY + ITEM_DISC_R);
    gDlgPictureH = 0;
  }
  uiChrome();
  gfx->flush();
}

void martTap(int16_t x, int16_t y) {
  if (!martConfirmItem) {
    if (int dir = uiPagerTabAt(x, y)) { uiPageBy(dir, true); return; }   // R1 tabs (wrap)
  }
  if (martConfirmItem) {
    int hit = uiConfirmHit(x, y);
    if (hit == 1) {                                  // YES
      if (pet.spendWallet(itemEntry(martConfirmItem).price)) {
        bag.add(martConfirmItem);
        uiOk();
      } else {
        uiDeny();   // the wallet moved between the tap and the confirm
      }
      martConfirmItem = ITEM_NONE;
    } else if (hit == 2) {                           // NO
      martConfirmItem = ITEM_NONE;
      uiOk();
    }
    return;
  }
  uint8_t n = martSellableCount();
  for (uint8_t i = 0; i < MART_PER_PAGE; i++) {
    uint8_t idx = (uint8_t)(martPage * MART_PER_PAGE + i);
    if (idx >= n) break;
    int ry = MART_ROW_Y(i);
    if (x < MART_ROW_X || x > MART_ROW_X + MART_ROW_W || y < ry || y > ry + MART_ROW_H) continue;
    ItemKey k = martKeyAt(idx);
    if (pet.wallet < itemEntry(k).price) { uiDeny(); return; }
    martConfirmItem = k;
    uiOk();
    return;
  }
  // Anywhere else does nothing (v11): the header, the wallet and the gaps used
  // to return to the pet, so reaching for a row and missing threw you out.
  // BACK is the way out.
}

// ---------- wild encounters ----------

// Rolls a whole wild individual and opens the fight.
//
// The species, the level band, the tier and the shiny roll are all decided
// HERE and remembered, because a capture has to hand back the creature that was
// actually fought. Re-rolling any of it at capture time would mean the thing
// you caught was not the thing on screen.
// The best level among the creatures the player can field in a wild fight:
// the live one and every party member. HARD's band sits just above it.
uint8_t wildTeamTop() {
  uint8_t top = pet.isEgg() ? 1 : pet.level();
  for (int i = 0; i < PARTY_SLOTS; i++)
    if (!party.slots[i].empty() && party.slots[i].level > top) top = party.slots[i].level;
  return top;
}

bool startWildBattle(uint8_t region, bool hard) {
  if (pet.isEgg() || pet.ceremony != CER_NONE) return false;
  if (region >= REGION_COUNT || !regionAvailable(region)) return false;
  uint8_t tier = wildTierForRoll((uint8_t)random(100));
  int16_t dex = wildPickSpecies(region, tier, (uint32_t)random(65536) * 31u + random(31));
  // A tier can be empty when only some packs are installed -- Kanto has no
  // R_LEGENDARIO gap, but a future region might. Fall back rather than refusing
  // the encounter, since "nothing happened" reads as a broken button.
  if (!dex) dex = wildPickSpecies(region, R_COMUN, random(65536));
  if (gWildForceDex) dex = gWildForceDex;   // v13l: the visitor you tapped
  if (!dex) return false;

  uint8_t top = wildTeamTop();
  uint8_t lo = wildLevelMin(pet.level(), top, hard);
  uint8_t hi = wildLevelMax(pet.level(), top, hard);
  wildDex = dex;
  wildLvl = (uint8_t)(lo + random(hi - lo + 1));
  for (int i = 0; i < 4; i++) wildIv[i] = (uint8_t)(8 + random(24));
  // Bonus 0: nothing in this build earns one yet, so every wild shiny is the
  // flat 1/4096. The parameter stays because it is where a farewell reward
  // would land, and wild_test already pins the curve it would follow.
  wildShiny = wildShinyForRoll((uint32_t)random(WILD_SHINY_SCALE), 0);
  wildApplyShiny(wildShiny, wildIv[0], wildIv[1], wildIv[2], wildIv[3]);
  wildCaught = false;
  wildDropN = 0;

  buildSquad(0, TRAINER_TEAM_MAX, squadMask);
  if (!btlSquadN) return false;

  // Built through Pet like every other opponent, so it uses the same stat
  // formula and the same learnset-driven moveset the player's creature does.
  Pet foe;
  foe.dbgHatchAs(dex, wildShiny);
  foe.ivAtk = wildIv[0]; foe.ivDef = wildIv[1];
  foe.ivSpe = wildIv[2]; foe.ivHp = wildIv[3];
  foe.ageMinutes = (uint32_t)(wildLvl ? wildLvl - 1 : 0) * MINUTES_PER_LEVEL;
  foe.relearnFromLevel();
  combatantFromPet(btlFoe, foe);
  btlFoe.shiny = wildShiny;

  btlWild = true;
  btlLink = false;
  btlTrainer = -1;
  btlHard = hard;
  btlFoeAt = 0;
  btlFoeSquadN = 0;
  btlMsgCount = 0;
  btlOver = false;
  btlWon = false;
  btlMenu = 0;
  btlBagPage = 0;
  btlWinUntil = 0;
  btlChangedSet = false;   // v13g: a new fight is a new screen, nothing to guard yet
  btlSwapWho = -1;
  btlFaintUntil[0] = btlFaintUntil[1] = 0;
  btlFaintPend[0] = btlFaintPend[1] = false; btlHitFrom[0] = btlHitFrom[1] = 0;
  btlEnterUntil[0] = btlEnterUntil[1] = 0;
  btlHpShown[0] = btlYou.maxHp;
  btlHpShown[1] = btlFoe.maxHp;
  btlSyncSprite(0, btlYou);
  btlSyncSprite(1, btlFoe);
  audioMusic(MUS_BATTLE);
  btlLungeUntil[0] = btlLungeUntil[1] = 0;
  btlHitUntil[0] = btlHitUntil[1] = 0;
  battleOpen = true;
  btlSay(T(S_WILD_MET), DEX_TBL[dex].name);
  return true;
}

// The wild creature as a storable record. It goes through the same PartyMon the
// party and box already hold, so a caught creature is a first-class member the
// moment it lands: it can be swapped in, raised, evolved and battled with.
PartyMon wildToPartyMon() {
  PartyMon m;
  m.dex = wildDex;
  m.level = wildLvl;
  m.ivAtk = wildIv[0]; m.ivDef = wildIv[1];
  m.ivSpe = wildIv[2]; m.ivHp = wildIv[3];
  m.shiny = wildShiny ? 1 : 0;
  for (int i = 0; i < MOVE_SLOTS; i++) m.moves[i] = btlFoe.moves[i];
  // A caught creature has real care state from the start rather than being a
  // v0 record, so switching to it does not reset a creature that was never
  // banked in the first place. Its age IS its level: nothing raised it.
  m.stateVersion = 1;
  m.ageMinutes = (uint32_t)(wildLvl ? wildLvl - 1 : 0) * MINUTES_PER_LEVEL;
  m.lastLearnLevel = wildLvl;   // do not replay gates it already passed
  return m;
}

// ---------- training submenu (5th icon) ----------

// Bars here show progress toward the IV-capped ceiling, not a raw stat: 100%
// means this individual cannot train the stat any higher, which is the whole
// point of trMaxFor() gating training by IV.
static uint8_t trainPct(uint8_t cur, uint8_t cap) {
  return cap ? (uint8_t)((uint16_t)cur * 100 / cap) : 0;
}

void renderTrain() {
  uiScrim();

  gfx->fillRoundRect(TRAIN_X, TRAIN_Y, TRAIN_W, TRAIN_H, 18, UI_WHITE);
  gfx->drawRoundRect(TRAIN_X, TRAIN_Y, TRAIN_W, TRAIN_H, 18, UI_INK);

  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(T(S_TRAIN)) * 6, TRAIN_Y + 20);
  gfx->print(T(S_TRAIN));

  const char *lbl[3] = { T(S_TR_ATK), T(S_TR_SPE), T(S_TR_DEF) };
  uint8_t cur[3] = { pet.trAtk, pet.trSpe, pet.trDef };
  uint8_t cap[3] = { pet.trMaxAtk(), pet.trMaxSpe(), pet.trMaxDef() };

  for (int i = 0; i < 3; i++) {
    int y = TRAIN_ROW_Y(i);
    bool passive = false;      // every row opens a game now, DEF included
    gfx->fillRoundRect(TRAIN_X + 18, y, TRAIN_W - 36, TRAIN_ROW_H, 12,
                       passive ? UI_TRACK : UI_BG_DAY);
    gfx->drawRoundRect(TRAIN_X + 18, y, TRAIN_W - 36, TRAIN_ROW_H, 12, UI_INK);
    // D6 (v13e): each row leads with its picture on an item disc -- a fist,
    // a wing, a shield -- and the word and bar move right of it
    int icx = TRAIN_X + 45, icy = y + TRAIN_ROW_H / 2;
    infoDisc(icx, icy);
    if (i == 0) iconFist(icx, icy); else if (i == 1) iconWing(icx, icy); else iconShield(icx, icy);
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(2);
    gfx->setCursor(TRAIN_X + 71, y + 10);
    gfx->print(lbl[i]);

    uint8_t pct = trainPct(cur[i], cap[i]);
    int bx = TRAIN_X + 71, bw = TRAIN_W - 103, bh = 12, by = y + 34;
    gfx->fillRoundRect(bx, by, bw, bh, 4, UI_TRACK);
    int fw = (bw - 4) * pct / 100;
    if (fw > 0)
      gfx->fillRoundRect(bx + 2, by + 2, fw, bh - 4, 3, pct >= 100 ? UI_BAR_OK : UI_BAR_WARN);
  }

  gfx->setTextColor(UI_INK);
  printWrapBalanced(T(S_TR_DEF_HINT), CX, TRAIN_Y + TRAIN_H - 46, 2, TRAIN_W - 24, 20);
  uiChrome();
  gfx->flush();   // without this the panel never updates and the screen freezes
}

// ---------- the box ----------
// Storage past the six that fight. A creature is moved by picking a party slot
// and then a box slot, which swaps them -- so one gesture covers deposit,
// withdraw and exchange rather than needing three.
// R1 (v13k, NAVSYS): ONE paging control. Every screen that pages -- the box,
// ME's pages, WILD's regions, the gym ladder's regions -- draws these two side
// tabs and answers them through uiPageTabAt(); each names the page it goes to
// ("n/N"). The drawing was the box's own (paging A, v13e), lifted out so the
// four screens cannot drift apart.
// v13p (design review 1): the tab is an ARROW only. Its "n/N" named the page it
// went to, so page 1's left tab said 3/3 and kids read it as where they were.
// Where you are is the bar's job now (uiTabPageText, "BOX 1/3").
void uiDrawPageTab(int dir) {
  int x, y, w, h; uiNavTabDrawnRect(dir, &x, &y, &w, &h);
  gfx->fillRoundRect(x, y, w, h, 12, UI_BG_DAY);
  gfx->drawRoundRect(x, y, w, h, 12, UI_INK);
  gfx->drawRoundRect(x + 1, y + 1, w - 2, h - 2, 11, UI_INK);
  int cx = x + w / 2, ty = y + h / 2;
  if (dir < 0) gfx->fillTriangle(cx - 9, ty, cx + 7, ty - 11, cx + 7, ty + 11, UI_INK);
  else gfx->fillTriangle(cx + 9, ty, cx - 7, ty - 11, cx - 7, ty + 11, UI_INK);
}
// v13p: where the side tabs are, the page they move: ONE answer for every
// tabbed screen -- the box, ME, the Pokedex grid and chooser, the Mart, the
// first-boot region chooser, the team and LINK pickers and the battle bag
// (uiPagerTarget), plus WILD's region and the gym ladder's region, which page
// their own variables. False on a screen without tabs or with one page.
bool uiTabPos(int *pos, int *n) {
  int p = 0, k = 1;
  switch (uiCurrentScreen()) {
    case SCR_EXPLORE: exploreRegionPos(currentExploreRegion(), &p, &k); break;
    case SCR_GYM: p = gymRegion; k = GYM_REGIONS; break;
    default: {
      if (!uiPageTabsShown()) return false;
      // v13p3: a creature's card over the Dex grid draws no tabs, so it has
      // no page either (its bar says DEX alone, v13p3_test section 1)
      if (uiCurrentScreen() == SCR_GALLERY && galleryDetail) return false;
      uint8_t nn = 1; uint8_t *pp = uiPagerTarget(&nn);
      if (!pp) return false;
      p = *pp; k = nn;
      break;
    }
  }
  if (k < 2) return false;
  if (pos) *pos = p;
  if (n) *n = k;
  return true;
}
// "n/N" for the page showing, or "" where there are no tabs: the bar prints
// it after the screen's name.
const char *uiTabPageText() {
  static char t[12];
  int p, n;
  if (!uiTabPos(&p, &n)) { t[0] = 0; return t; }
  snprintf(t, sizeof t, "%d/%d", p + 1, n);
  return t;
}
// The bar's line for a tabbed screen: the word, a space, then n/N (the word
// alone where there are no tabs to page with).
const char *uiTabBarName(const char *word) {
  static char b[28];
  const char *pg = uiTabPageText();
  if (!pg[0]) return word;
  snprintf(b, sizeof b, "%s %s", word, pg);
  return b;
}
// The side tabs of whatever tabbed screen is up: two arrows, or nothing on a
// screen with one page (WILD's regions and the gym ladder's too, v13p).
void uiDrawRimPageTabs() {
  if (!uiTabPos(nullptr, nullptr)) return;   // one page: nothing to page to
  for (int dir = -1; dir <= 1; dir += 2) uiDrawPageTab(dir);
}
// Which page tab a point is on: -1 left, +1 right, 0 neither (their hit rects,
// uiNavTabRect: 100 x 110 at the rim, clear of every lane's content).
// The side tabs of a tabbed screen with pages to turn: -1 / +1, else 0.
int uiPagerTabAt(int16_t x, int16_t y) {
  if (!uiPageTabsShown() || uiPagerPages() < 2) return 0;
  return uiPageTabAt(x, y);
}
int uiPageTabAt(int16_t x, int16_t y) {
  for (int dir = -1; dir <= 1; dir += 2) {
    int rx, ry, rw, rh; uiNavTabRect(dir, &rx, &ry, &rw, &rh);
    if (x >= rx && x < rx + rw && y >= ry && y < ry + rh) return dir;
  }
  return 0;
}

// The banner over the ring and the shelves (v13k, NAVSYS 3 A): SWAP in
// orange carrying the creature that is moving (none when an empty party slot
// is waiting to be filled), or DONE in green with a tick for DONE_BANNER_MS
// after the trade. One shape for the whole swap, so the mode is never a
// sentence a pre-reader has to read.
void drawSwapBanner(const PartyMon *carry, bool done) {
  int x, y, w, h; uiSwapBannerRect(&x, &y, &w, &h);
  x += uiSwapShakeDx();
  gfx->fillRoundRect(x, y, w, h, h / 2, done ? UI_BAR_OK : UI_BAR_WARN);
  gfx->drawRoundRect(x, y, w, h, h / 2, UI_INK);
  const char *t = T(done ? S_DONE : S_SWAP);
  int tw = (int)strlen(t) * 12 - 1, icx = x + 34, tx = x + 60 + (w - 60 - 16 - tw) / 2;
  if (done) {                       // a tick, 3 px, in ink
    for (int k = -1; k <= 1; k++) {
      gfx->drawLine(icx - 9, y + h / 2 + k, icx - 3, y + h / 2 + 6 + k, UI_INK);
      gfx->drawLine(icx - 3, y + h / 2 + 6 + k, icx + 9, y + h / 2 - 7 + k, UI_INK);
    }
  } else if (carry && !carry->empty()) {
    const uint8_t *th = thumbs.get(carry->dex);
    if (th) drawThumbFit(th, icx, y + h / 2, 40, 40, false);
  } else {
    tx = x + (w - tw) / 2;          // nothing carried: the word alone, centred
  }
  gfx->setTextColor(UI_INK);
  btlPrintBold(tx, y + (h - 14) / 2, 2, t);
}

void renderBox() {
  gfx->fillScreen(RGB565_BLACK);
  gfx->fillCircle(CX, CY, 231, UI_BG_DAY);
  // v13k (NAVSYS 3b = S): two soft blue shelves, no title (the strip says
  // BOX n/3), no cell outlines; each creature stands on a ground shadow on its
  // shelf with its level under it, an empty slot is a faint dot.
  for (int row = 0; row < 2; row++) {
    int gy = row ? BOXS_FOOT1 : BOXS_FOOT0;
    gfx->fillRoundRect(BOXS_SHELF_X, gy - BOXS_SHELF_UP, BOXS_SHELF_W, BOXS_SHELF_H, BOXS_SHELF_R, BOX_BLUE);
  }
  for (uint8_t i = 0; i < BOX_PER_PAGE; i++) {
    uint8_t idx = boxPage * BOX_PER_PAGE + i;
    if (idx >= BOX_SLOTS) break;
    const PartyMon &m = party.box[idx];
    int cx, gy; boxSlotFoot(i, &cx, &gy);
    if (m.empty()) { gfx->fillCircle(cx, gy - 23, 7, BOX_DOT); continue; }
    uiGroundShadow(cx, gy, 30, BOXS_SHELF_X, BOXS_SHELF_X + BOXS_SHELF_W - 1);
    const uint8_t *th = thumbs.get(m.dex);
    if (th) drawThumbCell(th, cx - BOXS_CELL / 2, gy + dexgFoot() - BOXS_CELL, BOXS_CELL, BOXS_CELL, 0 /* DEXC_COLOUR */);
    if (m.shiny) drawShinyMark(cx + 30, gy - 56, 5);
    char lv[12];
    snprintf(lv, sizeof(lv), T(S_LVL_FMT), (unsigned)m.level);
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(2);
    gfx->setCursor(cx - (int)strlen(lv) * 6, gy + 10);
    gfx->print(lv);
  }
  // Box paging A (v13e): a page tab each side, the side-tab shape (cream,
  // 2 px ink rim, a triangle over the page it goes to). The rim drag still
  // pages too; both go through uiPageBy().
  uiDrawRimPageTabs();
  // a party slot is waiting: the SWAP banner carries it (v13k, R2)
  if (boxSwapFrom) drawSwapBanner(&party.slots[boxSwapFrom - 1], false);
  uiChrome();
  gfx->flush();
}

void boxTap(int16_t x, int16_t y) {
  // The sheet is checked first and is modal in the same way the party's is.
  if (boxDetail) {
    if (releaseConfirm) { monSheetConfirmTap(x, y, true); return; }
    if (monSheetBtn(x, y, true)) {          // TO PARTY
      int free = party.firstFree();
      if (free < 0) { uiDeny(); return; }
      party.swapPartyBox((uint8_t)free, boxDetail - 1);
      boxDetail = 0;
      boxSel = 0;
      uiSfx(SFX_MEDAL);
      return;
    }
    if (monSheetBtn(x, y, false)) {         // RELEASE -- ask first, always
      releaseConfirm = true; releaseStep = 1; releaseLive = false;
      uiOk();
      return;
    }
    return;   // a miss does nothing; BACK closes the sheet (v11)
  }
  if (int dir = uiPageTabAt(x, y)) { uiPageBy(dir, true); return; }   // the page tabs (wrap)
  for (uint8_t i = 0; i < BOX_PER_PAGE; i++) {
    uint8_t idx = boxPage * BOX_PER_PAGE + i;
    if (idx >= BOX_SLOTS) break;
    if (boxSlotAt(x, y) != (int)i) continue;
    if (boxSwapFrom) {           // a party slot is waiting: complete the trade
      if (party.slots[boxSwapFrom - 1].empty() && party.box[idx].empty()) {
        uiDeny();
        return;
      }
      // Depositing into an empty box slot must leave the party with someone in
      // it (the proxy's rule; swapPartyBox() itself would allow an empty party).
      if (party.box[idx].empty() && party.count() <= 1) { boxShakeAt = millis() | 1; uiDeny(); return; }
      party.swapPartyBox(boxSwapFrom - 1, idx);
      boxSwapFrom = 0;
      boxSel = 0;
      // v13k: the trade is the end of the job -- back to the party, which says
      // DONE for a moment over the creature that arrived (no BACK tap needed)
      boxOpen = false;
      boxDoneUntil = millis() + DONE_BANNER_MS;
      uiSfx(SFX_MEDAL);
      return;
    }
    // Otherwise open its SHEET. It used to go straight to the party, which is a
    // lot to happen from one tap and left nowhere to put RELEASE; the sheet
    // offers TO PARTY explicitly and shows what you are about to move.
    if (party.box[idx].empty()) { uiDeny(); return; }
    if (party.firstFree() < 0) {
      boxSel = idx + 1;          // party is full: go choose who steps out
      boxOpen = false;
      uiOk();
      return;
    }
    boxDetail = idx + 1;
    releaseConfirm = false;
    uiOk();
    return;
  }
  // anywhere else does nothing; BACK closes the box (v11)
}

// ---------- party ----------

// Fitting a label into `room` pixels of ink, 16 px tall, in the widest of
// three steps (step 0, 1, 2):
//   0. size 2 as everywhere else (12 px a letter: up to 7 in a party tile);
//   1. size 2 with the 2 px letter gap cut to 1 (11 px a letter);
//   2. the glyphs at half width, each struck twice 1 px apart so the strokes
//      are 2 px wide like size 2's, on a 7 px pitch.
// Steps 1 and 2 print a letter at a time; Arduino_GFX has no letter spacing.
int fitStep(int n, int room) { return n * 12 - 2 <= room ? 0 : n * 11 - 1 <= room ? 1 : 2; }
int fitInk(int n, int step) { return step == 0 ? n * 12 - 2 : step == 1 ? n * 11 - 1 : n * 7 - 1; }
void printFit(const char *s, int x, int y, int step) {
  int n = (int)strlen(s);
  char c[2] = { 0, 0 };
  gfx->setTextSize(2);
  if (step == 0) { gfx->setCursor(x, y); gfx->print(s); return; }
  if (step == 1) {
    for (int i = 0; i < n; i++) { c[0] = s[i]; gfx->setCursor(x + i * 11, y); gfx->print(c); }
    return;
  }
  gfx->setTextSize(1, 2);
  for (int i = 0; i < n; i++) {
    c[0] = s[i];
    for (int k = 0; k < 2; k++) { gfx->setCursor(x + i * 7 + k, y); gfx->print(c); }
  }
  gfx->setTextSize(2);
}

// The shiny mark: a gold plus with a 1 px ink outline. Gold alone on white
// was 2.14:1; the outline is what carries it.
void drawShinyMark(int x, int y, int arm) {
  gfx->fillRect(x - arm - 1, y - 2, 2 * arm + 3, 5, UI_INK);
  gfx->fillRect(x - 2, y - arm - 1, 5, 2 * arm + 3, UI_INK);
  gfx->fillRect(x - arm, y - 1, 2 * arm + 1, 3, UI_BAR_WARN);
  gfx->fillRect(x - 1, y - arm, 3, 2 * arm + 1, UI_BAR_WARN);
}

// A capture ball in outline only, in the faint scroll grey: "a creature
// goes here". 2 px strokes, radius EMPTY_BALL_R, centred on (cx, cy).
#define EMPTY_BALL_R 22
void drawEmptyBall(int cx, int cy) {
  const uint16_t c = UI_SCROLL_DAY;
  gfx->drawCircle(cx, cy, EMPTY_BALL_R, c);
  gfx->drawCircle(cx, cy, EMPTY_BALL_R - 1, c);
  gfx->fillRect(cx - EMPTY_BALL_R, cy - 1, 2 * EMPTY_BALL_R + 1, 2, c);
  gfx->fillCircle(cx, cy, 7, UI_TRACK);
  gfx->drawCircle(cx, cy, 7, c);
  gfx->drawCircle(cx, cy, 6, c);
}
void drawPartySlot(int i, const PartyMon &m) {
  int cx, cy;
  partySlotPos(i, &cx, &cy);
  gfx->fillCircle(cx, cy, PSLOT_R, m.empty() ? UI_TRACK : UI_WHITE);
  gfx->drawCircle(cx, cy, PSLOT_R, UI_INK);
  gfx->drawCircle(cx, cy, PSLOT_R - 1, UI_INK);
  if (m.empty()) {
    // v13d: an empty slot is a faint ball outline, no word -- "empty" was the
    // one lowercase slot word, and a pre-reader could not read it anyway
    drawEmptyBall(cx, cy);
    return;
  }
  // D7 = A (v13e): the creature at about twice its old size, over its level.
  // The name is not on the ring any more -- the opened card says it -- so a
  // slot is a picture a pre-reader can find, not a word squeezed into 94 px.
  // The box (PSLOT_SPR_W x PSLOT_SPR_H, centred PSLOT_SPR_DY over the slot's
  // middle) keeps every drawn pixel inside the slot's disc (v13e_test).
  const uint8_t *th = thumbs.get(m.dex);
  if (th) drawThumbFit(th, cx, cy + PSLOT_SPR_DY, PSLOT_SPR_W, PSLOT_SPR_H, false);
  if (m.shiny) {   // a gold four-point star, inside the tile beside the creature
    drawShinyMark(cx + 28, cy - 22, 5);   // farthest outline pixel 42 px out
  }
  char lv[12];
  snprintf(lv, sizeof(lv), T(S_LVL_FMT), (unsigned)m.level);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(cx - (int)strlen(lv) * 6, cy + 14);
  gfx->print(lv);
}

// The hub in the middle of the ring. On the party it is the BOX button; in the
// box it is the page. Either way the centre of a round panel is the easiest
// place on it to hit, so the primary action belongs there.
void drawPartyHub(const char *top, const char *bot, bool armed) {
  gfx->fillCircle(CX, PSLOT_CY, PSLOT_HUB_R, armed ? UI_BAR_WARN : UI_BG_DAY);
  gfx->drawCircle(CX, PSLOT_CY, PSLOT_HUB_R, UI_INK);
  gfx->drawCircle(CX, PSLOT_CY, PSLOT_HUB_R - 1, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(top) * 6, PSLOT_CY - 18);
  gfx->print(top);
  gfx->setCursor(CX - (int)strlen(bot) * 6, PSLOT_CY + 4);
  gfx->print(bot);
}

// The party's hub as the box (v13k): the box's blue, a little crate, and how
// full the box is -- so the way in looks like where it goes.
void drawBoxHub() {
  gfx->fillCircle(CX, PSLOT_CY, PSLOT_HUB_R, BOX_BLUE);
  gfx->drawCircle(CX, PSLOT_CY, PSLOT_HUB_R, UI_INK);
  gfx->drawCircle(CX, PSLOT_CY, PSLOT_HUB_R - 1, UI_INK);
  int cx = CX, cy = PSLOT_CY - 12;             // the crate: a lid over a body, a handle slot
  gfx->fillRect(cx - 14, cy - 5, 29, 18, UI_WHITE);
  gfx->drawRect(cx - 14, cy - 5, 29, 18, UI_INK);
  gfx->fillRect(cx - 17, cy - 12, 35, 8, C565(0x58, 0x7C, 0xB8));
  gfx->drawRect(cx - 17, cy - 12, 35, 8, UI_INK);
  gfx->fillRect(cx - 5, cy, 11, 4, UI_INK);
  char bl[24];
  snprintf(bl, sizeof(bl), "%u/%u", party.boxCount(), BOX_SLOTS);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(bl) * 6, PSLOT_CY + 12);
  gfx->print(bl);
}

void renderParty() {
  gfx->fillScreen(RGB565_BLACK);
  gfx->fillCircle(CX, CY, 231, UI_BG_DAY);

  char head[24];
  snprintf(head, sizeof(head), T(S_PARTY_FMT), party.count());
  gfx->setTextColor(UI_INK);
  // a pending choice takes the title's place (see below); otherwise the title
  if (!boxSel && !partyPick && !uiNavTitleOff()) {   // the strip names it once, over the dots
    gfx->setTextSize(3);
    gfx->setCursor(CX - (int)strlen(head) * 9, 42);
    gfx->print(head);
  }

  // the box lives behind the hub in the middle of the ring; it also shows how
  // full it is, so the player knows there is anything in there without opening.
  // v13k (NAVSYS 3 A): the hub IS the box -- its blue and a crate, no word
  if (!partyPick) drawBoxHub();

  // v13k: a pending swap is the banner, never a sentence -- carrying the box
  // creature that waits for a slot (boxSel), or the party one picked to go
  // (boxSwapFrom, also ringed in orange); DONE for a moment after a trade
  if (boxSel) drawSwapBanner(&party.box[boxSel - 1], false);
  else if (boxSwapFrom && !partyPick) drawSwapBanner(&party.slots[boxSwapFrom - 1], false);
  else if (uiDoneBannerUp() && !partyPick) drawSwapBanner(nullptr, true);

  // when a newcomer is waiting, say so instead of the usual hint. The urgency
  // is carried by the red CLOSE button below, not by tinting the sentence:
  // UI_BAR_BAD as small text on cream is 3.2:1.
  if (partyPick) {
    gfx->setTextColor(UI_INK);
    // v13d: "REPLACE WHO?", one line; the long sentence (still the mon
    // sheet's reason) took two over the ring
    printWrapC(T(S_PARTY_REPLACE), CX, PSLOT_PROMPT_TOP, 2, 320, 1, 18);
  }

  for (int i = 0; i < PARTY_SLOTS; i++) drawPartySlot(i, party.slots[i]);
  if (boxSwapFrom && !partyPick && !boxSel) {   // the one ring a pick adds (orange, 3 px)
    int cx, cy; partySlotPos(boxSwapFrom - 1, &cx, &cy);
    for (int k = 2; k <= 4; k++) gfx->drawCircle(cx, cy, PSLOT_R + k, UI_BAR_WARN);
  }

  // Leaving is the BACK pill, as everywhere (v11) -- except when a newcomer is
  // waiting: then leaving LETS IT GO, which is a decision, so it stays a red
  // button that says so rather than a pill that says BACK.
  if (partyPick) {
    const char *ex = T(S_PARTY_LETGO);
    gfx->fillRoundRect(PARTYCLOSE_X, PARTYCLOSE_Y, PARTYCLOSE_W, PARTYCLOSE_H, 12, UI_TEXT_BAD);
    gfx->drawRoundRect(PARTYCLOSE_X, PARTYCLOSE_Y, PARTYCLOSE_W, PARTYCLOSE_H, 12, UI_INK);
    gfx->setTextColor(UI_WHITE);
    gfx->setTextSize(2);
    gfx->setCursor(CX - (int)strlen(ex) * 6, PARTYCLOSE_Y + 14);
    gfx->print(ex);
  }
  uiChrome();
  gfx->flush();
}

// ---------- teclado para renombrar ----------

static const char KB_KEYS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ.-";  // 28 + DEL + OK = 30
// Rows of 6 / 7 / 7 / 6 / 4 keys, each row centred. A square 6x5 grid put
// the bottom row's corners off the glass (Y 23% off, OK 12%) -- the round
// panel is narrowest exactly where the commit key was. The counts follow the
// chord: the middle rows are the widest, the last row holds . - DEL OK.
// uiKbKeyRect() is the one source for drawing, hitting and layout_test.
#define KB_KEY_COUNT 30
#define KB_ROWS 5
static const uint8_t KB_ROW_N[KB_ROWS] = { 6, 7, 7, 6, 4 };
#define KB_Y 134
#define KB_PITCH_X 62
#define KB_PITCH_Y 52
#define KB_KEY_W 56
#define KB_KEY_H 46
void uiKbKeyRect(int i, int *x, int *y, int *w, int *h) {
  int row = 0, first = 0;
  while (row < KB_ROWS - 1 && i >= first + KB_ROW_N[row]) { first += KB_ROW_N[row]; row++; }
  int n = KB_ROW_N[row], col = i - first;
  int span = n * KB_PITCH_X - (KB_PITCH_X - KB_KEY_W);
  *x = CX - span / 2 + col * KB_PITCH_X;
  *y = KB_Y + row * KB_PITCH_Y;
  *w = KB_KEY_W;
  *h = KB_KEY_H;
}
// A key answers over its whole pitch cell, so the 6 px gutters belong to a key.
int uiKbKeyAt(int x, int y) {
  for (int i = 0; i < KB_KEY_COUNT; i++) {
    int kx, ky, kw, kh; uiKbKeyRect(i, &kx, &ky, &kw, &kh);
    int gx = (KB_PITCH_X - KB_KEY_W) / 2, gy = (KB_PITCH_Y - KB_KEY_H) / 2;
    // The last row stops at its drawn bottom (y 388), ceding its 3 px gutter
    // so the exit strip can start at 394 with a 6 px dead band (see KB_EXIT_Y).
    // v13e: the strip runs the full width, so every column cedes it -- the
    // old overlap between this row's cells and BACK's x 167..299 rect is gone.
    int gyb = (ky >= KB_Y + (KB_ROWS - 1) * KB_PITCH_Y) ? 0 : gy;
    if (x >= kx - gx && x < kx + kw + gx && y >= ky - gy && y < ky + kh + gyb) return i;
  }
  return -1;
}

// The keyboard's exit (v11d, restyled v11e): the same "v BACK" pill every other
// screen has. Leaving keeps the name as it was -- back is refused here so a slip
// cannot lose what was typed, and OK saves. It sits under the last row.
// Last key row: drawn keys end at y 388; in the exit's columns (x 167..299) their
// hit cells end there too (elsewhere at 391). The exit answers from y 394 (a
// 6 px dead band, so a slightly-high tap on it cannot delete a letter) down to the
// glass, as wide as the BACK pill's hit area, clipped to r <= 229 so a corner
// never lands off the glass. The glass leaves 69 px at the centre (394..462);
// 94 would need the key rows moved up.
#define KB_EXIT_Y 394
// v13e (I2): the exit is the inside strip from y 394, full width; the hit
// area is the band's box clipped to r 229 (uiKbCancelAt), the drawn rect is
// the "v BACK" label's pill.
int uiKbExitTop() { return KB_EXIT_Y; }
void uiNavBackLabelRect(int *x, int *y, int *w, int *h);
void uiKbCancelRect(int *x, int *y, int *w, int *h, bool hitArea) {
  if (hitArea) { *x = 0; *w = 466; *y = KB_EXIT_Y; *h = 466 - KB_EXIT_Y; }
  else uiNavBackLabelRect(x, y, w, h);
}
bool uiKbCancelAt(int x, int y) {
  int rx, ry, rw, rh; uiKbCancelRect(&rx, &ry, &rw, &rh, true);
  if (x < rx || x >= rx + rw || y < ry || y >= ry + rh) return false;
  int dx = x - CX, dy = y - CY;
  return dx * dx + dy * dy <= 229 * 229;
}

// The keyboard is shared, so it has to be told what it is naming. It used to
// hardcode pet.rename() on commit, which is why a second caller needed this.
void openKeyboardFor(uint8_t target) {
  kbTarget = target;
  kbOpen = true;
  const char *cur = (target == KB_TRAINER) ? pet.trainerName : pet.nick;
  strncpy(nameBuf, cur, sizeof(nameBuf) - 1);
  nameBuf[sizeof(nameBuf) - 1] = 0;
  nameLen = strlen(nameBuf);
}
void openKeyboard() { openKeyboardFor(KB_PET); }

void renderKeyboard() {
  gfx->fillScreen(RGB565_BLACK);
  gfx->fillCircle(CX, CY, 231, UI_BG_DAY);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(T(S_NAME)) * 6, 56);
  gfx->print(T(S_NAME));
  // buffer actual
  gfx->fillRoundRect(83, 84, 300, 40, 8, UI_WHITE);
  gfx->drawRoundRect(83, 84, 300, 40, 8, UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(95, 94);
  gfx->print(nameLen ? nameBuf : "_");

  for (int i = 0; i < KB_KEY_COUNT; i++) {
    int x, y, w, h; uiKbKeyRect(i, &x, &y, &w, &h);
    bool special = (i >= 28);
    // OK is "go", so it is green like every other go (YES, FIGHT, settime's
    // OK); the delete key keeps the warning orange (v13d)
    gfx->fillRoundRect(x, y, w, h, 6, uiKbKeyFill(i));
    gfx->drawRoundRect(x, y, w, h, 6, UI_INK);
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(2);
    if (i < 28) {
      gfx->setCursor(x + w / 2 - 6, y + h / 2 - 8);
      gfx->print(KB_KEYS[i]);
    } else {
      const char *lab = (i == 28) ? "<-" : "OK";
      gfx->setCursor(x + w / 2 - 12, y + h / 2 - 8);
      gfx->print(lab);
    }
  }
  uiDrawInsideStrip();   // v13e: the same strip as every other way out
  uiDrawNavHint();   // "Finish here first", when back was refused (v11)
  gfx->flush();
}

uint16_t uiKbKeyFill(int i) { return i == 29 ? UI_BAR_OK : i == 28 ? UI_BAR_WARN : UI_WHITE; }

void keyboardTap(int16_t x, int16_t y) {
  if (uiKbCancelAt(x, y)) {
    kbOpen = false;    // the name is left exactly as it was
    uiOk();
    return;
  }
  int i = uiKbKeyAt(x, y);
  if (i < 0) return;
  // Every key clicks; a key that can do nothing (delete on an empty name, a
  // letter when the name is full) is refused out loud.
  if (i == 28) {  // borrar
    if (nameLen) { nameBuf[--nameLen] = 0; uiOk(); } else uiDeny();
  } else if (i == 29) {  // OK
    if (kbTarget == KB_TRAINER) pet.renameTrainer(nameBuf);
    else pet.rename(nameBuf);
    kbOpen = false;
    uiOk();
  } else if (nameLen < sizeof(nameBuf) - 1) {
    nameBuf[nameLen++] = KB_KEYS[i];
    nameBuf[nameLen] = 0;
    uiOk();
  } else uiDeny();
}

// ---------- galeria pokedex ----------

#define GAL_CELL 88
#define GAL_X (CX - GAL_CELL * GAL_COLS / 2)   // 101..365
#define GAL_Y 84                               // ..348; the page number under it ends at 366, above the pill

// dibuja una miniatura centrada en su celda; sil=true la pinta en tinta
void drawThumbR(const uint8_t *b, int x, int y, int s, bool sil, int rLim) {
  uint8_t w = b[0], h = b[1], n = b[2];
  const uint8_t *d = b + 3 + n * 2;
  int dx, dy;
  uiGlassFit(d, w, h, x + (GAL_CELL - w * s) / 2, y + (GAL_CELL - h * s) / 2, s, rLim, &dx, &dy);
  drawThumb(b, x + dx, y + dy, s, sil);
}
void drawThumb(const uint8_t *b, int x, int y, int s, bool sil) {
  uint8_t w = b[0], h = b[1], n = b[2];
  const uint8_t *pal = b + 3;
  const uint8_t *d = pal + n * 2;
  int ox = x + (GAL_CELL - w * s) / 2;
  int oy = y + (GAL_CELL - h * s) / 2;
  for (int r = 0; r < h; r++) {
    for (int c = 0; c < w; c++) {
      uint8_t idx = d[r * w + c];
      if (idx == 0xFF) continue;
      uint16_t col = sil ? INK_K : (uint16_t)(pal[idx * 2] | (pal[idx * 2 + 1] << 8));
      gfx->fillRect(ox + c * s, oy + r * s, s, s, col);
    }
  }
}

// A thumbnail scaled to fill a box, centred on (cx, cy) by its DRAWN pixels
// rather than its 40x40 canvas: the same creature at ~2x where it fits, never
// past maxW x maxH, sampled nearest-neighbour so it stays pixel art.
void drawThumbFit(const uint8_t *b, int cx, int cy, int maxW, int maxH, bool sil) {
  uint8_t w = b[0], h = b[1], n = b[2];
  const uint8_t *pal = b + 3;
  const uint8_t *d = pal + n * 2;
  int l = w, t = h, r = -1, bt = -1;
  for (int yy = 0; yy < h; yy++)
    for (int xx = 0; xx < w; xx++)
      if (d[yy * w + xx] != 0xFF) {
        if (xx < l) l = xx; if (xx > r) r = xx; if (yy < t) t = yy; if (yy > bt) bt = yy;
      }
  if (r < 0) return;
  int bw = r - l + 1, bh = bt - t + 1;
  float s = 2.0f;
  if (maxW / (float)bw < s) s = maxW / (float)bw;
  if (maxH / (float)bh < s) s = maxH / (float)bh;
  int dw = (int)(bw * s), dh = (int)(bh * s);
  int ox = cx - dw / 2, oy = cy - dh / 2;
  for (int yy = 0; yy < dh; yy++)
    for (int xx = 0; xx < dw; xx++) {
      uint8_t idx = d[(t + (int)(yy / s)) * w + l + (int)(xx / s)];
      if (idx == 0xFF) continue;
      gfx->fillRect(ox + xx, oy + yy, 1, 1,
                    sil ? INK_K : (uint16_t)(pal[idx * 2] | (pal[idx * 2 + 1] << 8)));
    }
}

// v13: the Pokedex grid. The 3x3 used to draw each 40 px thumbnail canvas at
// 2x in an 88 px cell, so a creature's DRAWN pixels were 20-50 px of it: a board
// photo showed small black blobs in the middle 55% of the glass. Now the cells
// fill the content lane between the side tabs (x 95..371) and each creature is
// scaled by its own drawn box to fill the cell (v13: fractional, per sprite),
// so every creature is the same size whatever its native sprite size.
#define DEXG_CW 92                         // 3 x 92 = 276: x 95..371, clear of both 94 px tab bands
#define DEXG_CH 94                         // 3 x 94 = 282: y 64..346, under the title
#define DEXG_X (CX - DEXG_CW * GAL_COLS / 2)
#define DEXG_Y 64
#define DEXG_PAD 4                         // the sprite's margin inside its cell
// v13b (Brian: "too big ... somewhere between", and no white tile): each
// creature's drawn long side is DEXG_SPR px (it was 60, then 84), standing on
// a line DEXG_FOOT px above the cell's bottom; a caught one stands on a ground
// shadow, straight on the cream page
#define DEXG_SPR 72
#define DEXG_FOOT 12
int dexgFoot() { return DEXG_FOOT; }   // v13k: the box's shelves stand creatures the dex grid's way
#define DEXG_SIL C565(0x5a, 0x60, 0x70)    // an unseen creature: soft slate, not a black blob
// v13i: the four Pokedex states, told apart without reading (FireRed/HGSS's
// seen vs owned, on the v13b grid):
//   unseen  the slate silhouette with an ink rim, nothing else (unchanged)
//   seen    a solid ink shape, a little smaller, its NAME under it
//   caught  colour, standing on a ground shadow (the v13b caught look)
//   raised  caught, plus a gold star top-left of the cell
// Shiny keeps its own mark, top-right. Value steps: slate 0x5a6070 -> ink
// 0x1c1820 -> colour, so unseen and seen differ by darkness before the name.
#define DEXG_NAME_H 22   // the seen name's band at the bottom of a cell (16 px glyphs + gap)
#define DEXG_STAR_R 9    // the raised star, centred DEXG_STAR_R + 3 in from the cell's corner
enum { DEXC_COLOUR = 0, DEXC_UNSEEN = 1, DEXC_SEEN = 2 };
// What one species shows as on the grid and its card (v13i).
enum DexShow : uint8_t { DEXS_UNSEEN, DEXS_SEEN, DEXS_CAUGHT, DEXS_RAISED };
uint8_t dexShowOf(int16_t dex) {   // a DexShow; uint8_t so the generated prototypes need no enum
  if (pet.isRegistered(dex)) return DEXS_RAISED;
  if (pet.isCaught(dex)) return DEXS_CAUGHT;
  if (pet.isSeen(dex)) return DEXS_SEEN;
  return DEXS_UNSEEN;
}
void uiDexCellRect(int i, int *x, int *y, int *w, int *h) {
  *x = DEXG_X + (i % GAL_COLS) * DEXG_CW; *y = DEXG_Y + (i / GAL_COLS) * DEXG_CH;
  *w = DEXG_CW; *h = DEXG_CH;
}
// Every creature at the same size in its cell, whatever its native size (v13,
// Brian's note: ELLO's own sprite is smaller than the pack's, so one integer
// scale drew it small). The drawn box's long side is scaled to DEXG_SPR (never
// past the cell less DEXG_PAD each side) -- a fractional, nearest-neighbour
// scale, in 1/256ths.
// Returns that scale and the drawn box, for tests, so they measure, never
// restate.
int uiThumbCellScale(const uint8_t *b, int w, int h, int *bw, int *bh) {
  uint8_t tw = b[0], th = b[1], n = b[2];
  const uint8_t *d = b + 3 + n * 2;
  int l = tw, t = th, r = -1, bt = -1;
  for (int yy = 0; yy < th; yy++)
    for (int xx = 0; xx < tw; xx++)
      if (d[yy * tw + xx] != 0xFF) {
        if (xx < l) l = xx; if (xx > r) r = xx; if (yy < t) t = yy; if (yy > bt) bt = yy;
      }
  if (r < 0) { if (bw) *bw = 0; if (bh) *bh = 0; return 0; }
  int sw = r - l + 1, sh = bt - t + 1;
  int lim = std::min(DEXG_SPR, std::min(w, h) - 2 * DEXG_PAD);
  int s = lim * 256 / std::max(sw, sh);
  if (bw) *bw = (sw * s + 128) >> 8;
  if (bh) *bh = (sh * s + 128) >> 8;
  return s;
}
// A thumbnail centred across a cell by its drawn pixels, at uiThumbCellScale(),
// its feet on the cell's ground line (DEXG_FOOT above the bottom).
// mode DEXC_UNSEEN: the unseen silhouette -- a soft slate body with an ink rim,
// so the shape still reads instead of a solid blob. DEXC_SEEN (v13i): the
// whole shape in ink, a darker step than unseen. Each output row goes out as
// runs of one colour (gfx->fillRect, so fbOp sees every write).
void drawThumbCell(const uint8_t *b, int x, int y, int w, int h, int mode) {
  const bool sil = mode == DEXC_UNSEEN;
  uint8_t tw = b[0], th = b[1], n = b[2];
  const uint8_t *pal = b + 3;
  const uint8_t *d = pal + n * 2;
  int l = tw, t = th, r = -1, bt = -1;
  for (int yy = 0; yy < th; yy++)
    for (int xx = 0; xx < tw; xx++)
      if (d[yy * tw + xx] != 0xFF) {
        if (xx < l) l = xx; if (xx > r) r = xx; if (yy < t) t = yy; if (yy > bt) bt = yy;
      }
  if (r < 0) return;
  int bw, bh;
  uiThumbCellScale(b, w, h, &bw, &bh);
  if (bw < 1 || bh < 1) return;
  int sw = r - l + 1, sh = bt - t + 1;
  int ox = x + (w - bw) / 2, oy = std::max(y + DEXG_PAD, y + h - DEXG_FOOT - bh);
  auto colAt = [&](int xx, int yy) -> int32_t {
    uint8_t idx = d[yy * tw + xx];
    if (idx == 0xFF) return -1;
    if (mode == DEXC_SEEN) return INK_K;
    if (sil) {
      bool edge = xx == 0 || yy == 0 || xx == tw - 1 || yy == th - 1 ||
                  d[yy * tw + xx - 1] == 0xFF || d[yy * tw + xx + 1] == 0xFF ||
                  d[(yy - 1) * tw + xx] == 0xFF || d[(yy + 1) * tw + xx] == 0xFF;
      return edge ? INK_K : DEXG_SIL;
    }
    return (int32_t)(uint16_t)(pal[idx * 2] | (pal[idx * 2 + 1] << 8));
  };
  for (int dy = 0; dy < bh; dy++) {
    int sy = t + dy * sh / bh;
    int dx = 0;
    while (dx < bw) {
      int32_t c = colAt(l + dx * sw / bw, sy);
      int run = 1;
      while (dx + run < bw && colAt(l + (dx + run) * sw / bw, sy) == c) run++;
      if (c >= 0) gfx->fillRect(ox + dx, oy + dy, run, 1, (uint16_t)c);
      dx += run;
    }
  }
}

// v13: the dex card (Brian's notes). The creature at the HOME screen's size
// (petFitFor(), the same scale function, about 190 px for ELLO), standing on
// a ground shadow, under a size-3 title; below it a short info block from the
// dex table only: type chips, region (plus a ball when caught), and what it
// evolves into. The firmware has no height, weight or catch count, so the card
// shows none of those. v13i: a SEEN card names the creature (title, region,
// number) over an ink silhouette, its types and evolution "???"; an unseen
// one is the slate silhouette and "???"; a raised one adds the gold star.
#define DEXD_TITLE_Y 40
#define DEXD_TITLE_TS 2   // v13j: the card title is size 2 for every name
#define DEXD_GY 258        // the creature's ground: home's 192 px of headroom under the title
#define DEXD_TYPES_Y 276   // the type chips, 24 px tall
#define DEXD_SHADOW_RX 50  // the ground shadow's widest: its last row is y 267, 8 px above the chips
#define DEXD_REGION_Y 314  // the region and the caught ball (a 34 px disc)
#define DEXD_EVO_Y 348     // "Lv.16 > CHARMELEON"
static int dexCardScale(const PmdMon &m) { return petFitFor(m).s; }
int uiDexCardScale() { return galleryPmd.loaded ? dexCardScale(galleryPmd) : 0; }
// the home screen's own scale for m, so a test can hold the card to it
int uiHomeScaleOf(PmdMon &m) { return petFitFor(m).s; }
static uint8_t dexHomeRegion(int16_t dex) {
  uint8_t r = regionOfDex(dex);
  // the species after the national dex (ELLO's line) live on the custom region's pages
  return (r == REGION_ALL && dex >= DEX_CUSTOM_LO) ? DEX_CUSTOM_REGION : r;
}
static void dexTypeChips(const DexEntry &d, int y) {
  uint8_t ts[2] = { d.type1, d.type2 };
  int n = d.type2 == T_NONE ? 1 : 2, w[2], total = 0;
  for (int i = 0; i < n; i++) { w[i] = (int)strlen(typeName(ts[i])) * 12 + 18; total += w[i]; }
  total += (n - 1) * 8;
  int x = CX - total / 2;
  for (int i = 0; i < n; i++) {
    gfx->fillRoundRect(x, y, w[i], 24, 12, typeColor(ts[i]));
    // whichever of ink and white reads better on this fill (WATER's blue was
    // 3.0:1 under the light/dark table's white)
    uint16_t f = typeColor(ts[i]);
    gfx->setTextColor(contrast565(UI_WHITE, f) > contrast565(UI_INK, f) ? UI_WHITE : UI_INK);
    gfx->setTextSize(2);
    gfx->setCursor(x + 9, y + 5);
    gfx->print(typeName(ts[i]));
    x += w[i] + 8;
  }
}
static void dexInfoBlock(int16_t dex, uint8_t st) {
  const DexEntry &d = DEX_TBL[dex];
  const bool reg = st >= DEXS_CAUGHT;
  if (reg) dexTypeChips(d, DEXD_TYPES_Y);
  else if (st == DEXS_SEEN) {    // types unknown: one "???" where the chips go
    gfx->setTextColor(UI_INK_SOFT);
    gfx->setTextSize(2);
    gfx->setCursor(CX - 3 * 6, DEXD_TYPES_Y + 5);
    gfx->print("???");
  }
  // the region, then a capture ball when caught, then the star when raised
  const char *rn = REGIONS[dexHomeRegion(dex) % REGION_COUNT].name;
  const int starW = 2 * DEXG_STAR_R + 8;
  int tw = (int)strlen(rn) * 12 - 2, iw = reg ? 2 * ITEM_DISC_R + 8 : 0;
  if (st == DEXS_RAISED) iw += starW;
  int x = CX - (tw + iw) / 2;
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(x, DEXD_REGION_Y);
  gfx->print(rn);
  if (reg) drawItemIcon(IT_POKEBALL, x + tw + 8 + ITEM_DISC_R, DEXD_REGION_Y + 7);
  if (st == DEXS_RAISED) wildStar(x + tw + 8 + 2 * ITEM_DISC_R + 8 + DEXG_STAR_R, DEXD_REGION_Y + 7, DEXG_STAR_R);
  // what it becomes; a form not yet caught stays a "???", and a creature only
  // seen keeps its whole line hidden
  if (st == DEXS_SEEN && d.evolvesTo) {
    gfx->setTextColor(UI_INK_SOFT);
    gfx->setTextSize(2);
    gfx->setCursor(CX - 5 * 6, DEXD_EVO_Y);
    gfx->print("> ???");
  }
  if (reg && d.evolvesTo) {
    char ev[32];
    const char *to = pet.isCaught(d.evolvesTo) ? DEX_TBL[d.evolvesTo].name : "???";
    if (d.evolveLevel) snprintf(ev, sizeof(ev), "Lv.%u > %s", d.evolveLevel, to);
    else snprintf(ev, sizeof(ev), "> %s", to);
    gfx->setTextColor(UI_INK_SOFT);
    gfx->setCursor(CX - (int)strlen(ev) * 6, DEXD_EVO_Y);
    gfx->print(ev);
  }
}

void renderGallery() {
  if (galleryDetail) {  // vista detalle: se redibuja siempre (animada)
    gfx->fillScreen(RGB565_BLACK);
    gfx->fillCircle(CX, CY, 231, UI_BG_DAY);
    const DexEntry &d = DEX_TBL[galleryDetail];
    const uint8_t st = dexShowOf(galleryDetail);
    bool reg = st >= DEXS_CAUGHT;
    char head[24];
    snprintf(head, sizeof(head), "N.%03d %s%s", galleryDetail,
             pet.isShinyRegistered(galleryDetail) ? "*" : "", st >= DEXS_SEEN ? d.name : "???");
    gfx->setTextColor(reg ? readableOn(d.accent, UI_BG_DAY, 4.5f) : UI_INK);
    int glen = strlen(head);
    // v13j: one size on every card. It used to be 3 for a name that fit and 2
    // for a long one, so the seen and caught cards of one line disagreed
    // (VENUSAUR 2, IVYSAUR 3). The longest title ("N.NNN *" + 12 letters,
    // 228 px) fits only at 2: the chord at y 40 is about 260 px.
    gfx->setTextSize(DEXD_TITLE_TS);
    gfx->setCursor(CX - glen * 3 * DEXD_TITLE_TS, DEXD_TITLE_Y + 4);
    gfx->print(head);
    if (galleryPmd.loaded) {
      // animado y a color si esta registrado; silueta estatica si no (estilo "?")
      int ds = dexCardScale(galleryPmd);
      const PetFit &pf = petFitFor(galleryPmd);
      // standing on the ground, as on the home screen (uiGroundShadow): a
      // caught creature only -- a silhouette is a "?" and casts nothing
      // (rx at most 70: its 14 px half-height ends above the type chips)
      // rx <= 50 keeps the ellipse (ry = rx/5) >= 8 px clear of the type chips
      if (reg) uiGroundShadow(CX, DEXD_GY, std::min(DEXD_SHADOW_RX, (pf.right - pf.left) * 2 / 5), 0, 465);
      // v13i: seen is the ink silhouette; unseen the grid's slate, one step
      // lighter, so the card and its grid cell agree
      if (st == DEXS_UNSEEN) gPmdAtSilCol = DEXG_SIL;
      drawPmdAtScale(galleryPmd, PMD_IDLE, CX, DEXD_GY, reg ? millis() : 0, true, !reg, ds);
      gPmdAtSilCol = INK_K;
    } else {
      const uint8_t *t = thumbs.get(galleryDetail);
      if (t) drawThumb(t, CX - GAL_CELL, 135, 4, !reg);
    }
    dexInfoBlock(galleryDetail, st);
    uiChrome();   // BACK is the pill now (v11), not a "tap: back" line
    gfx->flush();
    return;
  }

  if (!galleryDirty) return;  // la rejilla es estatica
  galleryDirty = false;

  gfx->fillScreen(RGB565_BLACK);
  gfx->fillCircle(CX, CY, 231, UI_BG_DAY);
  // the region's own name and its own tally: "how much of Johto have I seen"
  // is the question you are actually asking here
  char head[32];
  const RegionInfo &grg = REGIONS[galleryRegion % GAL_REGIONS];
  snprintf(head, sizeof(head), "%s %u/%u", grg.name,
           (unsigned)regionDexRegistered(galleryRegion % GAL_REGIONS), (unsigned)GAL_SPAN);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(head) * 9, 36);
  gfx->print(head);

  for (int r = 0; r < GAL_COLS; r++) {
    for (int c = 0; c < GAL_COLS; c++) {
      int16_t dex = regionDexAt(galleryRegion % GAL_REGIONS,
                                galleryPage * GAL_PER_PAGE + r * GAL_COLS + c);
      if (!dex) break;
      int x, y, cw, ch;
      uiDexCellRect(r * GAL_COLS + c, &x, &y, &cw, &ch);
      const uint8_t *t = thumbs.get(dex);
      const uint8_t st = dexShowOf(dex);
      bool reg = st >= DEXS_CAUGHT;
      // v13b: no tile. A caught creature is in colour and stands on a ground
      // shadow; an unseen one is a bare slate silhouette -- two cues, colour
      // and the shadow, not one. v13i adds seen (ink, named) and raised (star):
      // see DEXG_NAME_H.
      if (reg && t) {
        int bw, bh; uiThumbCellScale(t, cw, ch, &bw, &bh);
        uiGroundShadow(x + cw / 2, y + ch - DEXG_FOOT, std::max(14, std::min(34, bw * 2 / 5)), x, x + cw - 1);
      }
      if (st == DEXS_SEEN) {
        // the name band comes out of the cell's bottom; the shape stands above it
        if (t) drawThumbCell(t, x, y, cw, ch - DEXG_NAME_H, DEXC_SEEN);
        const char *nm = DEX_TBL[dex].name;
        int n = (int)strlen(nm), step = fitStep(n, cw - 6);
        gfx->setTextColor(UI_INK);
        printFit(nm, x + (cw - fitInk(n, step)) / 2, y + ch - DEXG_NAME_H + 2, step);
      } else if (t) {
        drawThumbCell(t, x, y, cw, ch, reg ? DEXC_COLOUR : DEXC_UNSEEN);
        if (st == DEXS_RAISED) wildStar(x + DEXG_STAR_R + 3, y + DEXG_STAR_R + 3, DEXG_STAR_R);
        if (pet.isShinyRegistered(dex)) {
          gfx->setTextColor(UI_TEXT_WARN);
          gfx->setTextSize(2);
          gfx->setCursor(x + cw - 20, y + 8);
          gfx->print("*");
        }
      } else {
        char num[6];
        snprintf(num, sizeof(num), "%d", dex);
        gfx->setTextColor(UI_INK_SOFT);
        gfx->setTextSize(2);
        gfx->setCursor(x + cw / 2 - (int)strlen(num) * 6, y + ch / 2 - 8);
        gfx->print(num);
      }
    }
  }
  // v13k R1: the side tabs say where they go (n/N), so the "1/18" under
  // the grid went with the rim arc it captioned
  uiDrawRimPageTabs();
  uiChrome();
  gfx->flush();
}

void galleryTap(int16_t x, int16_t y) {
  // The detail view and the header no longer exit on a tap (v11): BACK does.
  if (galleryDetail) return;
  if (int dir = uiPagerTabAt(x, y)) { uiPageBy(dir, true); return; }   // R1 tabs (wrap)
  int c = (x - DEXG_X) / DEXG_CW, r = (y - DEXG_Y) / DEXG_CH;
  if (x < DEXG_X || y < DEXG_Y || c >= GAL_COLS || r >= GAL_COLS) return;
  int16_t dex = regionDexAt(galleryRegion % GAL_REGIONS,
                            galleryPage * GAL_PER_PAGE + r * GAL_COLS + c);
  if (!dex) return;
  uiOk();
  galleryDetail = dex;
  galleryPmd.load(dex, pet.isShinyRegistered(dex));
}

// The battery: the icon, then its percentage as text ("22%", or "--" with no
// cell), the pair centred under the top of the glass. A bar alone could not be
// read: 22% and 35% are a few pixels apart on a 20 px gauge.
//
// One function says where it all goes -- drawBattery(), drawSaveWarning() and
// layout_test/power_test all ask uiBatteryBox() -- so the warning cannot drift
// onto the text when the text gets wider.
#define BAT_Y 12          // the icon's top
#define BAT_W 24          // the icon's body; the terminal adds 3
#define BAT_H 11
#define BAT_GAP 5         // icon to text
#define BAT_TEXT_SIZE 2   // 12 px per character, 14 px of glyph
#define BAT_TEXT_Y 11     // centres the 14 px glyph on the 11 px icon
#define UI_BOLT 0xFEC9        // #ffd94a, the charging bolt
#define SAVE_WARN_W 13
#define SAVE_WARN_GAP 8

// The percentage as shown: "22%", or "--" when no cell is connected.
void uiBatteryText(int pc, char *out, size_t n) {
  if (pc < 0) snprintf(out, n, "--");
  else snprintf(out, n, "%d%%", pc > 100 ? 100 : pc);
}

// v13q: while it charges, the gauge shows a CHARGING STATE, not a number.
// The AXP2101's fuel gauge reads high on the charger (the cell's voltage
// rises under charge current), so "87%" overstated, and the old 7 px bolt
// inside the 11 px icon was too small to see. Now the icon is an empty
// outline and a big outlined bolt stands where the number was; the number
// comes back when the charger stops ("done", or unplugged). Display only:
// pwrPoll()/refreshPower() and the charger settings are untouched.
#define BAT_BOLT_W 16     // the bolt's 14 px plus a 1 px ink outline each side
#define BAT_BOLT_H 22     // 20 px plus the outline: the plate's full height
bool uiBatteryChargeShown() { return batPercent() >= 0 && batCharging(); }
// the width of what follows the icon: the bolt, or the inked text
static int uiBatteryTailW() {
  if (uiBatteryChargeShown()) return BAT_BOLT_W;
  char t[8];
  uiBatteryText(batPercent(), t, sizeof(t));
  // each glyph cell is 6 columns with a blank last one: the inked width drops it
  return (int)strlen(t) * 6 * BAT_TEXT_SIZE - BAT_TEXT_SIZE;
}
// The bolt's box (outline included), for the draw and the tests.
void uiBatteryBoltRect(int *x, int *y, int *w, int *h) {
  int gx, gy, gw, gh; uiBatteryBox(&gx, &gy, &gw, &gh);
  *x = gx + BAT_W + 3 + BAT_GAP; *y = BAT_TEXT_Y - 4; *w = BAT_BOLT_W; *h = BAT_BOLT_H;
}

// The whole group, icon plus text: left edge, top, width and height.
void uiBatteryBox(int *x, int *y, int *w, int *h) {
  int tw = uiBatteryTailW();
  int total = BAT_W + 3 + BAT_GAP + tw;
  *x = CX - total / 2;
  *y = BAT_TEXT_Y;
  *w = total;
  *h = 8 * BAT_TEXT_SIZE;
}

// The battery's plate: the icon and the text, 6 px of pad (v13p: one answer
// for the draw and the streak's tests).
void uiBatteryPlateRect(int *x, int *y, int *w, int *h) {
  int gx, gy, gw, gh;
  uiBatteryBox(&gx, &gy, &gw, &gh);
  int tx = gx + BAT_W + 3 + BAT_GAP;
  *x = gx - 6; *y = BAT_TEXT_Y - 4; *w = tx + uiBatteryTailW() + 6 - (gx - 6); *h = 7 * BAT_TEXT_SIZE + 8;
}

// The save warning's box, just left of the battery group.
void uiSaveWarnBox(int *x, int *y, int *w, int *h) {
  int bx, by, bw, bh;
  uiBatteryBox(&bx, &by, &bw, &bh);
  *w = SAVE_WARN_W; *h = SAVE_WARN_W;
  *x = bx - SAVE_WARN_GAP - SAVE_WARN_W;
  *y = BAT_Y - 1;
}

// How wide the battery icon's fill is at a PMU level: one answer for the
// charging and the plain icon, and for tests. No cell (pc < 0): no fill.
int uiBatteryFillW(int pc) {
  if (pc <= 0) return 0;
  return (BAT_W - 4) * (pc > 100 ? 100 : pc) / 100;
}
void uiBatteryIconRect(int *x, int *y, int *w, int *h) {   // the outline, without its terminal
  int gx, gy, gw, gh; uiBatteryBox(&gx, &gy, &gw, &gh);
  *x = gx; *y = BAT_Y; *w = BAT_W; *h = BAT_H;
}
void drawBattery() {
  int pc = batPercent();
  bool charging = uiBatteryChargeShown();
  uint16_t col = pc < 0 ? inkColor()            // no cell: outline and "--"
                 : charging ? inkColor()        // v13q: the bolt carries the colour
                 : (pc >= 40) ? inkColor()
                 : (pc >= 15) ? UI_BAR_WARN
                              : UI_BAR_BAD;
  int gx, gy, gw, gh;
  uiBatteryBox(&gx, &gy, &gw, &gh);
  int x = gx, y = BAT_Y, w = BAT_W, h = BAT_H;
  { int px, py, pw, ph; uiBatteryPlateRect(&px, &py, &pw, &ph); uiPlate(px, py, pw, ph, col); }
  gfx->drawRoundRect(x, y, w, h, 2, col);
  gfx->fillRect(x + w, y + 3, 3, 5, col);  // borne
  // The fill is the PMU's own level, charging or not (v13q round 2, G1): an
  // empty outline beside the bolt read as "flat" to a child. No NUMBER while
  // charging still (the gauge reads high there), and no guessed level either.
  int fw = uiBatteryFillW(pc);
  if (fw > 0) gfx->fillRect(x + 2, y + 2, fw, h - 4, col);
  if (charging) {
    // a big yellow bolt, outlined in ink so it reads on any scene or plate
    int bx, by, bw, bh; uiBatteryBoltRect(&bx, &by, &bw, &bh);
    bx += 1; by += 1;                      // the 14 x 20 bolt inside its outline
    for (int dy = -1; dy <= 1; dy++)
      for (int dx = -1; dx <= 1; dx++) {
        if (!dx && !dy) continue;
        gfx->fillTriangle(bx + 11 + dx, by + dy, bx + dx, by + 12 + dy, bx + 9 + dx, by + 12 + dy, inkColor());
        gfx->fillTriangle(bx + 5 + dx, by + 8 + dy, bx + 14 + dx, by + 8 + dy, bx + 3 + dx, by + 20 + dy, inkColor());
      }
    gfx->fillTriangle(bx + 11, by, bx, by + 12, bx + 9, by + 12, UI_BOLT);
    gfx->fillTriangle(bx + 5, by + 8, bx + 14, by + 8, bx + 3, by + 20, UI_BOLT);
    return;
  }
  char t[8];
  uiBatteryText(pc, t, sizeof(t));
  gfx->setTextColor(col);
  gfx->setTextSize(BAT_TEXT_SIZE);
  gfx->setCursor(x + w + 3 + BAT_GAP, BAT_TEXT_Y);
  gfx->print(t);
}

// Drawn beside the battery when Pet::saveHealthy() goes false: NVS would not
// open, or it has refused three writes in a row.
//
// Deliberately not a dialog. The condition persists, so a modal would be
// dismissed once and then forgotten, and it is not actionable in the moment --
// what the player needs is to know before they put in another week, so they can
// EXPORT. The firmware could not say this at all before: the only symptom was a
// line on a serial port no player has attached.
void drawSaveWarning() {
  if (pet.saveHealthy()) return;
  int x, y, w, h;
  uiSaveWarnBox(&x, &y, &w, &h);
  gfx->fillTriangle(x + w / 2, y, x, y + h, x + w, y + h, UI_BAR_BAD);
  gfx->fillRect(x + w / 2, y + 5, 2, 4, RGB565_BLACK);   // the "!"
  gfx->fillRect(x + w / 2, y + 10, 2, 2, RGB565_BLACK);
}

// The main screen's title. While an evolution plays, it keeps the OLD form's
// name until the reveal (the last tenth, the white flash) -- announcing the new
// name over the old silhouette gave the surprise away.
bool evoRevealPending() { return pet.evolving() && evoPmd.loaded && pet.evolveT() < 0.9f; }

void mainTitle(char *out, size_t n) {
  if (pet.isEgg()) { out[0] = 0; return; }   // v13f: no top title; the strip says EGG (uiNavStripName)
  if (pet.ceremony) { snprintf(out, n, "%s", DEX_TBL[pet.speciesId].name); return; }
  int16_t shown = evoRevealPending() ? evoPmd.dex : pet.speciesId;
  const char *base = pet.nick[0] ? pet.nick : DEX_TBL[shown].name;
  snprintf(out, n, T(S_NAME_FMT), pet.shiny ? "*" : "", base, pet.level());
}

// The menu's visible handle: three bars at a FIXED place, up and left of the
// title, inside the menu's tap band (y < MENU_TAP_BOTTOM). It used to ride the
// centred title, which put it off the glass beside a long name (x 66..86).
#define MENU_MARK_X 140
#define MENU_MARK_Y 30
#define MENU_MARK_W 22
#define MENU_MARK_H 18
void uiMenuMarkRect(int *x, int *y, int *w, int *h) {
  *x = MENU_MARK_X; *y = MENU_MARK_Y; *w = MENU_MARK_W; *h = MENU_MARK_H;
}
static void drawMenuGlyph(uint16_t ink) {
  uiPlate(MENU_MARK_X - 5, MENU_MARK_Y - 5, MENU_MARK_W + 10, 2 * 7 + 4 + 10, ink);
  for (int k = 0; k < 3; k++)
    gfx->fillRoundRect(MENU_MARK_X, MENU_MARK_Y + k * 7, MENU_MARK_W, 4, 2, ink);
}

// The header title's size and place, for a title of len characters: size 3
// when its ink box stays 6 px inside the 227 px usable radius, else size 2,
// else as many characters as fit at size 2. One answer for drawHeader(), the
// evolution redraw, the sun/moon placement and layout_test.
#define TITLE_R_MAX 221   // 227 usable, minus a 6 px margin
static bool titleBoxFits(int n, int sz, int y) {
  int w = n * 6 * sz - sz;                 // inked width: the last column is blank
  int x0 = CX - n * 3 * sz;
  for (int yy : { y, y + 8 * sz - 1 }) {
    float dx = x0 - CX, dy = yy - CY;
    if (dx * dx + dy * dy > TITLE_R_MAX * TITLE_R_MAX) return false;
    dx = x0 + w - 1 - CX;
    if (dx * dx + dy * dy > TITLE_R_MAX * TITLE_R_MAX) return false;
  }
  return true;
}
// Returns the size; *shown is how many characters are drawn, *x/*y the cursor.
int uiHeaderTitleFit(int len, int *shown, int *x, int *y) {
  int sz = 3, ty = HEADER_NAME_Y, n = len;
  if (!titleBoxFits(n, 3, ty)) {
    sz = 2; ty = HEADER_NAME_Y + 4;
    while (n > 1 && !titleBoxFits(n, 2, ty)) n--;
  }
  *shown = n;
  *x = CX - n * 3 * sz;
  *y = ty;
  return sz;
}
static void drawHeaderTitle(const char *name, uint16_t color) {
  int n, x, y, sz = uiHeaderTitleFit((int)strlen(name), &n, &x, &y);
  char buf[32];
  snprintf(buf, sizeof buf, "%.*s", n, name);
  uiPlateText(x, y, n, sz, color);
  gfx->setTextColor(color);
  gfx->setTextSize(sz);
  gfx->setCursor(x, y);
  gfx->print(buf);
}
void drawHeader(const char *name, uint16_t nameColor, const char *msg) {
  drawBattery();
  drawSaveWarning();
  if (*name) drawHeaderTitle(name, nameColor);   // v13f: the egg has none -- the strip names it
  if (gHeaderMenuGlyph) drawMenuGlyph(nameColor);
  if (*msg) uiPlateText(CX - (int)strlen(msg) * 6, 90, (int)strlen(msg), 2, inkColor());
  gfx->setTextColor(inkColor());
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(msg) * 6, 90);
  gfx->print(msg);
}

// animacion de la ceremonia (10s): despedida = reverencia con corazones y se
// aleja caminando; escapada = se asusta y sale corriendo. Sustituye al idle.
void drawCeremony() {
  if (!pmd.loaded) { drawPet(); return; }  // respaldo si no hay sprite PMD
  uint32_t now = millis();
  float t = pet.ceremonyT();               // 0..1 a lo largo de los 10s
  bool panic = (pet.ceremony == CER_RUNAWAY);
  int x = CX, y = PET_GROUND;
  uint8_t act = PMD_IDLE;

  if (panic) {
    // final triste: penumbra azulada + lluvia
    for (int i = 0; i < 46; i++) {
      int rx = (i * 47 + now / 3) % 466;
      int ry = (i * 91 + now / 2) % 470;
      gfx->drawLine(rx, ry, rx - 3, ry + 12, C565(0x6a, 0x84, 0xb0));
    }
    bool fade = false;
    if (t < 0.30f) {                       // cabizbajo, temblando
      act = pmd.has(PMD_HURT) ? PMD_HURT : PMD_IDLE;
      x = CX + (int)(4 * sinf(now * 0.04f));
    } else {                               // se aleja despacio y se desvanece
      act = pmd.has(PMD_WALKL) ? PMD_WALKL : PMD_IDLE;
      x = CX - (int)(((t - 0.30f) / 0.70f) * (CX + 120));
      fade = (t > 0.6f) && ((now / 160) % 2 == 0);  // parpadea hacia la silueta
    }
    // fade=silueta: se difumina al irse. Not drawPetAct: it walks OFF the lane.
    drawPmdAtScale(pmd, act, x, y, now, true, fade, petFitFor(pmd).s);
    // lagrima cayendo del bicho
    if (t < 0.55f) {
      int ty = y - 150 + (int)((now / 6) % 40);
      gfx->fillRect(x + 6, ty, 3, 6, C565(0x9a, 0xc4, 0xe8));
    }
    return;
  }

  // despedida epica: halo dorado pulsante + chispas y corazones que ascienden
  int gcy = PET_GROUND - 96;
  for (int k = 0; k < 4; k++) {
    int r = 60 + k * 34 + (int)(10 * sinf(now * 0.02f));
    gfx->drawCircle(CX, gcy, r, C565(0xff, 0xdf, 0x8a));
  }
  for (int i = 0; i < 16; i++) {
    int px = (i * 71 + 28) % 466;
    int py = 410 - (int)((now / 8 + i * 70) % 360);   // suben y reaparecen abajo
    if (py < 30) continue;
    if (i % 4 == 0) drawMap(SPR_HEART, 32, px - 8, py - 8, 1, false);  // corazoncito
    else gfx->fillRect(px, py, 4, 4, (i % 2) ? C565(0xff, 0xe7, 0x9f) : C565(0xff, 0x9a, 0xc0));
  }

  if (t < 0.45f) {                         // reverencia / pose de despedida
    act = pmd.has(PMD_POSE) ? PMD_POSE : (pmd.has(PMD_NOD) ? PMD_NOD : PMD_IDLE);
  } else {                                 // se aleja por la derecha
    act = pmd.has(PMD_WALKR) ? PMD_WALKR : PMD_IDLE;
    x = CX + (int)(((t - 0.45f) / 0.55f) * (CX + 140));
  }
  drawPmdAtScale(pmd, act, x, y, now, true, false, petFitFor(pmd).s);
  if (pet.showHeart())                     // corazon grande siguiendo al bicho
    drawMap(SPR_HEART, 32, x + 50, y - petFitFor(pmd).up - 8, 2, false);
}

// dialogo de decision (2 botones apilados): evolucionar/mantener o despedirse/quedaros
// ---- letting a creature go: ONE dialog, two confirmations ----
//
// Used for the live pet (from the menu) and for a banked one (from its party or
// box sheet), so the two cannot drift. The first question puts YES on the LEFT,
// the second ("Really sure?") puts it on the RIGHT, so a double tap cannot walk
// through both. Both buttons are finger-sized and sit BELOW y 310, clear of the
// pet's petting zone (inPetZone: y 95..310) -- the old dialog's YES sat right on
// the creature, where a child's finger already is.
#define REL_BTN_Y 318
#define REL_BTN_H UI_TAP_FINGER
#define REL_BTN_W 134
#define REL_BTN_LX 92
#define REL_BTN_RX 240
bool uiCanReleaseLive() {
  return !pet.isEgg() && pet.ceremony == CER_NONE && !pet.awaitingStarter();
}
void uiReleaseRects(uint8_t step, int *yesX, int *noX, int *y, int *w, int *h) {
  bool second = step >= 2;
  *yesX = second ? REL_BTN_RX : REL_BTN_LX;
  *noX = second ? REL_BTN_LX : REL_BTN_RX;
  *y = REL_BTN_Y; *w = REL_BTN_W; *h = REL_BTN_H;
}
void drawReleaseDialog(const char *name) {
  uint8_t step = releaseStep >= 2 ? 2 : 1;
  char q[48];
  if (step == 1) snprintf(q, sizeof(q), T(S_RELEASE_FMT), name);
  else snprintf(q, sizeof(q), "%s", T(S_RELEASE_SURE));
  int yx, nx, by, bw, bh;
  uiReleaseRects(step, &yx, &nx, &by, &bw, &bh);
  drawDialog(q, T(S_RELEASE_GONE), nullptr, UI_TEXT_BAD, yx, T(S_YES), nx, T(S_NO), true);
}
static void releaseDismiss() { releaseConfirm = false; releaseStep = 0; releaseLive = false; }
void releaseCancel() { releaseDismiss(); }
// Answers a tap while the dialog is up, and swallows every other one: a modal
// that leaks a miss to what is underneath is how an irreversible action gets
// triggered by a fumbled tap (CLAUDE.md section 4).
bool releaseDialogTap(int16_t x, int16_t y) {
  uint8_t step = releaseStep >= 2 ? 2 : 1;
  int yx, nx, by, bw, bh;
  uiReleaseRects(step, &yx, &nx, &by, &bw, &bh);
  bool yes = x >= yx && x < yx + bw && y >= by && y < by + bh;
  bool no = x >= nx && x < nx + bw && y >= by && y < by + bh;
  if (no) { releaseDismiss(); uiOk(); return true; }
  if (!yes) return true;
  if (step == 1) { releaseStep = 2; uiOk(); return true; }
  // the second YES -- and it does not come back
  if (releaseLive) {
    releaseDismiss();
    pet.release();          // plays its own goodbye
    uiSfx(SFX_BYE);
    return true;
  }
  if (boxOpen && boxDetail) { party.boxReleaseAt(boxDetail - 1); boxDetail = 0; }
  else if (partyDetail) { party.releaseAt(partyDetail - 1); partyDetail = 0; }
  // A half-finished swap named a slot that may now be empty, so disarm both
  // sides rather than leaving one pointing at a creature that is gone.
  boxSwapFrom = 0;
  boxSel = 0;
  releaseDismiss();
  uiSfx(SFX_BYE);
  return true;
}

// Dims what is behind a modal panel: every other row darkened (black at
// night). The menu, training and every yes/no dialog use it, so a modal looks
// modal everywhere, and tapping the dimmed area reads as a way out.
void uiScrim() {
  for (int y = 0; y < 466; y += 2) gfx->drawFastHLine(0, y, 466, gNight ? 0x0000 : 0x2104);
}

// ---- one style for every yes/no question (v11b) ----
// The Mart's buy question stacked YES over NO on an undimmed screen, while
// release and the menu dimmed what was behind. Every confirm now looks like the
// release dialog: a scrim, one panel, and two finger-sized buttons side by side
// below the pet zone, the action on the LEFT. Release's second question swaps
// them on purpose (uiReleaseRects), so a double tap cannot walk through both.
//
// The two buttons' hit areas: the same rectangles the release dialog's first
// question uses, so tests and tap handlers ask here and never restate them.
void uiConfirmRects(int *b1x, int *b2x, int *y, int *w, int *h) {
  uiReleaseRects(1, b1x, b2x, y, w, h);
}
// Which confirm button (1 = action, 2 = keep/no) a tap is on, 0 for neither.
int uiConfirmHit(int x, int y) {
  int b1x, b2x, by, bw, bh;
  uiConfirmRects(&b1x, &b2x, &by, &bw, &bh);
  if (y < by || y >= by + bh) return 0;
  if (x >= b1x && x < b1x + bw) return 1;
  if (x >= b2x && x < b2x + bw) return 2;
  return 0;
}

// lines `t` wraps to at size 2 in `w` px, at most `maxLines`
static int wrapLines2(const char *t, int w, int maxLines) {
  if (!t) return 0;
  int cols = w / 12, n = 0, len = (int)strlen(t), i = 0;
  while (i < len && n < maxLines) {
    while (i < len && t[i] == ' ') i++;
    if (i >= len) break;
    int take = len - i;
    if (take > cols) { take = cols; int sp = take; while (sp > 0 && t[i + sp] != ' ') sp--; if (sp > 0) take = sp; }
    i += take; n++;
  }
  return n;
}

// A dialog button (v13: the design system's pill -- BACK's and the creature
// sheet's shape, round ends and a 2 px ink rim -- not a 1 px-rimmed box with
// size-3 type). The pill is DLG_BTN_DH tall, centred in its UI_TAP_FINGER hit
// rect, which does not change. Its label is size 2 on one line, or wrapped at
// spaces (KEEP FORM, STAY TOGETHER); a single long word (EVOLUCIONAR) is set
// on an 11 px pitch. Always >= 6 px inside the straight part of the pill.
#define DLG_LBL_PAD 6
#define DLG_BTN_DH 60
static void drawDialogButton(int x, int y, int w, int h, const char *label, uint16_t fill, uint16_t ink) {
  int dy = y + (h - DLG_BTN_DH) / 2, r = DLG_BTN_DH / 2;
  gfx->fillRoundRect(x, dy, w, DLG_BTN_DH, r, fill);
  gfx->drawRoundRect(x, dy, w, DLG_BTN_DH, r, UI_INK);
  gfx->drawRoundRect(x + 1, dy + 1, w - 2, DLG_BTN_DH - 2, r - 1, UI_INK);
  gfx->setTextColor(ink);
  int n = (int)strlen(label), room = w - 2 * DLG_LBL_PAD;
  int cx = x + w / 2, cy = y + h / 2;
  gfx->setTextSize(2);
  if (n * 12 - 2 <= room) {
    gfx->setCursor(cx - n * 6, cy - 8);
    gfx->print(label);
    return;
  }
  bool spaced = strchr(label, ' ') != nullptr;
  if (spaced) {
    int lines = wrapLines2(label, room, 3);
    printWrapC(label, cx, cy - (lines * 20 - 4) / 2, 2, room, 3, 20);
    return;
  }
  // one long word: an 11 px pitch (10 px of ink per glyph plus 1)
  int ink11 = n * 11 - 1, gx = cx - ink11 / 2;
  for (int i = 0; i < n; i++) {
    char g[2] = { label[i], 0 };
    gfx->setCursor(gx + i * 11, cy - 8);
    gfx->print(g);
  }
}

#define DLG_X 56
#define DLG_Y 128
#define DLG_W 354
#define DLG_H 296
#define DLG_TEXT_W 300
// A picture over the question (the Mart's item): its height plus the gap
// under it, set by the caller for one drawDialog(); drawDialog centres the
// picture and the words together and says where the picture's top went.
int gDlgPictureH = 0, gDlgPictureY = 0;
// The shared body: scrim, panel, question, what it costs, two buttons.
// ONE colour, ONE meaning (v11c): the action is green, or red when it cannot
// be undone (release, goodbye, retire, leaving a link fight); cancel / keep /
// stay is always the neutral paper, never green or red. The colours are not
// passed in, so a dialog cannot pick its own.
uint16_t uiDialogFill(bool action, bool destructive) {
  return !action ? UI_TRACK : destructive ? UI_TEXT_BAD : UI_BAR_OK;
}
static uint16_t uiDialogInk(bool action, bool destructive) {
  return action && destructive ? UI_WHITE : UI_INK;
}
void drawDialog(const char *q, const char *sub1, const char *sub2, uint16_t subCol,
                int xAct, const char *act, int xCancel, const char *cancel, bool destructive) {
  uiScrim();
  // v13: the paper and rim every plate and pill uses (cream, 2 px of ink),
  // not a white card with a hairline
  gfx->fillRoundRect(DLG_X, DLG_Y, DLG_W, DLG_H, 60, UI_BG_DAY);
  gfx->drawRoundRect(DLG_X, DLG_Y, DLG_W, DLG_H, 60, UI_INK);
  gfx->drawRoundRect(DLG_X + 1, DLG_Y + 1, DLG_W - 2, DLG_H - 2, 59, UI_INK);
  gfx->setTextColor(UI_INK);
  // the words sit in the middle of the space above the buttons, not pinned
  // to its top with an empty band under them
  int bx1, bx2, by, bw, bh;
  uiConfirmRects(&bx1, &bx2, &by, &bw, &bh);
  int qn = wrapLines2(q, DLG_TEXT_W, 2), sn = wrapLines2(sub1, DLG_TEXT_W, 3) + wrapLines2(sub2, DLG_TEXT_W, 3);
  int textH = gDlgPictureH + qn * 20 - 6 + (sn ? 8 + sn * 18 - 4 : 0);
  int top = DLG_Y + 28, bot = by + (bh - DLG_BTN_DH) / 2 - 12;
  int y = top + (bot - top - textH) / 2;
  if (y < top) y = top;
  gDlgPictureY = y;
  y += gDlgPictureH;
  y += printWrapC(q, CX, y, 2, DLG_TEXT_W, 2, 20) * 20 + 8;
  if (sub1 || sub2) {
    // UI_BAR_BAD as text on white is 3.6:1; the text-weight red is not
    gfx->setTextColor(subCol == UI_BAR_BAD ? UI_TEXT_BAD : subCol);
    if (sub1) y += printWrapC(sub1, CX, y, 2, DLG_TEXT_W, 3, 18) * 18;
    if (sub2) printWrapC(sub2, CX, y, 2, DLG_TEXT_W, 3, 18);
  }
  drawDialogButton(xAct, by, bw, bh, act, uiDialogFill(true, destructive), uiDialogInk(true, destructive));
  drawDialogButton(xCancel, by, bw, bh, cancel, uiDialogFill(false, destructive), uiDialogInk(false, destructive));
}

// Every confirm but release's second question: the action (o1) on the left.
void drawConfirmPanel(const char *q, const char *sub1, const char *sub2,
                      uint16_t subCol, const char *act, const char *cancel, bool destructive) {
  int b1x, b2x, by, bw, bh;
  uiConfirmRects(&b1x, &b2x, &by, &bw, &bh);
  drawDialog(q, sub1, sub2, subCol, b1x, act, b2x, cancel, destructive);
}

void drawChoiceDialog() {
  const char *q, *o1, *o2;
  const char *sub1 = nullptr, *sub2 = nullptr;
  bool destructive;
  if (choiceKind == 1) {  // evolucion: a celebration, so green, not red
    q = T(S_EVO_Q); o1 = T(S_EVO_TAP); o2 = T(S_EVO_KEEP);
    destructive = false;
  } else if (choiceKind == 3) {   // retirada a peticion
    q = T(S_RETIRE_Q); o1 = T(S_FAR_GO); o2 = T(S_FAR_STAY);
    destructive = true;
    // The price, spelled out, and only when there is one: retiring a creature
    // that has already earned its farewell costs nothing and must not claim to.
    // An EARLY one now costs TWO things and says both -- the creature is not
    // banked at all, which is the half a player would not otherwise discover
    // until the party screen came up empty.
    if (!pet.retireIsFree()) { sub1 = T(S_RETIRE_COST); sub2 = T(S_RETIRE_GONE); }
  } else {                // despedida
    q = T(S_FAR_Q); o1 = T(S_FAR_GO); o2 = T(S_FAR_STAY);
    destructive = true;
  }
  drawConfirmPanel(q, sub1, sub2, UI_BAR_BAD, o1, o2, destructive);
}

// boton-CTA verde para evolucionar, encima del bicho (v13g)
void drawEvolveButton() {
  uint32_t now = millis();
  // The beat is a ring that breathes inside the pill: the band it sits in
  // (between the title and the creature) has no room for it to grow.
  bool beat = (now / 400) % 2;
  // 150x30 at y 81..110, inside a 220 px wide hit area that runs from the
  // title's plate down to the creature's head (uiEvolveButtonRect).
  int x = EVO_PILL_X, y = EVO_PILL_Y, w = EVO_PILL_W, h = EVO_PILL_H, r = h / 2;
  // Green with a 2 px ink rim: the dialog's EVOLVE pill it opens, in the same
  // dress (red is kept for what cannot be undone, v11c). Up here it sits on the
  // sky, not the tray: the v13f white outline vanished on the day sky, the ink
  // rim holds it there, and the green fill holds it on the night sky.
  gfx->fillRoundRect(x, y, w, h, r, UI_BAR_OK);
  gfx->drawRoundRect(x, y, w, h, r, UI_INK);
  gfx->drawRoundRect(x + 1, y + 1, w - 2, h - 2, r - 1, UI_INK);
  gfx->drawRoundRect(x + 3, y + 3, w - 6, h - 6, r - 3, beat ? UI_WHITE : UI_BAR_OK);
  gfx->setTextColor(UI_INK);
  const char *t = T(S_EVO_TAP);
  int n = (int)strlen(t);
  // Always size 2: the title above is the screen's one size-3 line.
  gfx->setTextSize(2);
  int ty = y + (h - 14) / 2;
  if (n * 12 - 2 > w - 16) {
    // one long word: an 11 px pitch keeps 8 px inside the edge
    int gx = CX - (n * 11 - 1) / 2;
    for (int i = 0; i < n; i++) {
      char g[2] = { t[i], 0 };
      gfx->setCursor(gx + i * 11, ty);
      gfx->print(g);
    }
  } else {
    gfx->setCursor(CX - n * 6, ty);
    gfx->print(t);
  }
}

// boton-CTA dorado de despedida: "<nombre> quiere decirte algo..."
void drawFarewellButton() {
  uint32_t now = millis();
  int p = (int)(4 * sinf(now * 0.005f));
  int x = FAR_BTN_X - p, y = FAR_BTN_Y - p, w = FAR_BTN_W + 2 * p, h = FAR_BTN_H + 2 * p;
  gfx->fillRoundRect(x, y, w, h, 16, UI_BAR_WARN);
  gfx->drawRoundRect(x, y, w, h, 16, UI_INK);
  char buf[52];
  const char *nm = pet.nick[0] ? pet.nick : DEX_TBL[pet.speciesId].name;
  snprintf(buf, sizeof(buf), T(S_FAREWELL_BTN), nm);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(buf) * 6, y + h / 2 - 8);
  gfx->print(buf);
}

// boton-CTA sombrio de escapada por abandono: "<nombre> se siente abandonado..."
// (final triste: azul-gris oscuro, latido lento y apagado)
void drawRunawayButton() {
  uint32_t now = millis();
  int p = (int)(3 * sinf(now * 0.003f));
  int x = FAR_BTN_X - p, y = FAR_BTN_Y - p, w = FAR_BTN_W + 2 * p, h = FAR_BTN_H + 2 * p;
  gfx->fillRoundRect(x, y, w, h, 16, C565(0x3a, 0x44, 0x5a));
  gfx->drawRoundRect(x, y, w, h, 16, C565(0x70, 0x80, 0x98));
  char buf[52];
  const char *nm = pet.nick[0] ? pet.nick : DEX_TBL[pet.speciesId].name;
  snprintf(buf, sizeof(buf), T(S_RUNAWAY_BTN), nm);
  gfx->setTextColor(C565(0xc8, 0xd2, 0xe0));
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(buf) * 6, y + h / 2 - 8);
  gfx->print(buf);
}

// animacion epica de evolucion: halo radial + rayos giratorios + parpadeo del
// sprite acelerando + chispas que salen disparadas + fogonazo final
void drawEvolveFX(uint32_t now) {
  float t = pet.evolveT();          // 0..1
  int cx = CX, cy = PET_GROUND - 96;

  // halo radial que crece y pulsa
  int halo = 36 + (int)(t * 150) + (int)(8 * sinf(now * 0.02f));
  for (int k = 0; k < 4; k++) {
    int r = halo - k * 7;
    if (r > 0) gfx->drawCircle(cx, cy, r, UI_WHITE);
  }
  // rayos giratorios desde el centro del bicho
  float base = now * 0.004f;
  for (int i = 0; i < 12; i++) {
    float a = base + i * (float)(PI / 6);
    int len = 90 + (int)(70 * (0.5f + 0.5f * sinf(now * 0.012f + i)));
    gfx->drawLine(cx, cy, cx + (int)(cosf(a) * len), cy + (int)(sinf(a) * len), UI_WHITE);
  }
  // parpadeo entre la forma ANTERIOR y la NUEVA (siluetas), acelerando; al
  // final (t>0.9) se queda fija en la nueva para el fogonazo de revelado
  int period = 60 + (int)(220 * (1.0f - t));
  bool showOld = t < 0.9f && evoPmd.loaded && ((now / period) % 2) == 0;
  if (showOld) drawPetAct(evoPmd, PMD_IDLE, cx, 0, true, true);
  else drawPetAct(pmd, PMD_IDLE, cx, 0, true, true);
  // chispas que salen disparadas
  for (int i = 0; i < 10; i++) {
    float a = i * (float)(PI / 5) + t * 4.0f;
    int d = (int)((now / 14 + i * 33) % 200);
    int sx = cx + (int)(cosf(a) * d), sy = cy + (int)(sinf(a) * d);
    // none over the title: it ends at HEADER_NAME_Y + 24, and they keep 8 px
    if (sy - 2 < HEADER_NAME_Y + 24 + 8) continue;
    gfx->fillRect(sx - 2, sy - 2, 5, 5, (i & 1) ? C565(0xff, 0xe0, 0x70) : UI_WHITE);
  }
  // fogonazo final antes de revelar la forma nueva
  if (t > 0.9f) gfx->fillCircle(cx, cy, (int)(300 * (t - 0.9f) / 0.1f), UI_WHITE);
}

void drawPet() {
  if (gPetSkip) return;
  if (pmd.loaded) {
    drawPetPMD();
    return;
  }
  if (mon.loaded) {
    drawPetSD();
    return;
  }
  int fi = flashIdxForDex(pet.speciesId);
  if (fi < 0) {
    // sin SD y sin sprite de flash: aviso claro de que faltan sprites
    gfx->setTextColor(inkColor());
    gfx->setTextSize(6);
    gfx->setCursor(CX - 18, PET_CY - 80);
    gfx->print("?");
    gfx->setTextSize(2);
    const char *l1 = T(S_NO_SPRITES);
    gfx->setCursor(CX - (int)strlen(l1) * 6, PET_CY - 4);
    gfx->print(l1);
    const char *l2 = T(S_LOAD_SPRITES);
    gfx->setCursor(CX - (int)strlen(l2) * 6, PET_CY + 20);
    gfx->print(l2);
    return;
  }
  const Species &sp = SPECIES[fi];
  int s = sp.scale;
  int x = CX - 16 * s;
  int y = PET_CY - 16 * s;

  // animacion de evolucion: alterna la silueta de la forma anterior y la nueva
  if (pet.evolving()) {
    bool flash = (millis() / 300) % 2;
    int16_t showDex = (flash && pet.prevSpeciesId >= 0) ? pet.prevSpeciesId : pet.speciesId;
    int sfi = flashIdxForDex(showDex);
    if (sfi >= 0) {
      const Species &show = SPECIES[sfi];
      drawMap(show.sprite, SPRITE_H, CX - 16 * show.scale, PET_CY - 16 * show.scale, show.scale, flash);
    }
    return;
  }

  PetMood m = pet.mood();
  if (m == MOOD_HAPPY && (millis() / 500) % 2) y -= 6;  // saltito

  drawMap(sp.sprite, SPRITE_H, x, y, s, false);

  // expresiones superpuestas usando las anclas de la especie
  bool blink = (millis() % 3500 < 300);
  if (m == MOOD_SLEEPING || blink) {
    overlayEye(sp, x, y, s, sp.eyeColL);
    overlayEye(sp, x, y, s, sp.eyeColR);
  }
  if (m == MOOD_EATING) overlayMouth(sp, x, y, s, true);
  else if (m == MOOD_SAD) overlayMouth(sp, x, y, s, false);

  if (pet.showHeart()) drawMap(SPR_HEART, 32, x + 20 * s, y - 2 * s, 2, false);
}

// ---------- escena de bano ----------

void startBath() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony || bathUntil) return;
  bathUntil = millis() + 3000;
  bathPending = true;
  int cx = (int)beh.x;
  for (auto &b : bubbles) {
    b.x = cx - 70 + random(140);
    b.y = PET_GROUND - random(150);
    b.r = 8 + random(16);
    b.ph = random(64);
  }
}

void drawBath() {
  uint32_t now = millis();
  if (now > bathUntil) {
    bathUntil = 0;
    if (bathPending) {
      bathPending = false;
      pet.clean();
      // pose de alegria al quedar limpio
      if (pmd.has(PMD_POSE)) {
        beh.mode = 2;
        beh.act = PMD_POSE;
        beh.t0 = now;
        beh.until = now + pmdActTotalMs(pmd.acts[PMD_POSE]) * 2;
      }
    }
    return;
  }
  uint32_t left = bathUntil - now;
  if (left > 800) {
    // espuma: pompas meciendose y subiendo poco a poco
    float t = now / 220.0f;
    for (auto &b : bubbles) {
      int bx = b.x + (int)(sinf(t + b.ph) * 6);
      int by = b.y - (int)((3000 - left) / 90);
      gfx->fillCircle(bx, by, b.r, UI_WHITE);
      gfx->drawCircle(bx, by, b.r, 0x7E3D);
      gfx->fillCircle(bx - b.r / 3, by - b.r / 3, b.r / 4, UI_BG_DAY);
    }
  } else {
    // las pompas revientan: destellos
    for (int i = 0; i < 8; i++) {
      auto &b = bubbles[i];
      int sx = b.x + (i % 3) * 6 - 6, sy = b.y - 18;
      uint16_t col = (i % 2) ? UI_BAR_WARN : UI_WHITE;
      gfx->fillRect(sx - 6, sy - 1, 13, 3, col);
      gfx->fillRect(sx - 1, sy - 6, 3, 13, col);
    }
  }
}

// ---------- mascota PMD: comportamiento ----------

uint32_t pmdActTotalMs(const PmdAct &a) {
  uint32_t t = 0;
  for (uint8_t i = 0; i < a.frames; i++) t += a.ms[i];
  return t ? t : 100;
}

uint8_t pmdFrameAt(const PmdAct &a, uint32_t t, bool loop) {
  uint32_t total = pmdActTotalMs(a);
  if (!loop && t >= total) return a.frames - 1;
  t %= total;
  uint8_t i = 0;
  while (t >= a.ms[i]) {
    t -= a.ms[i];
    i = (i + 1) % a.frames;
  }
  return i;
}

// dibuja una accion anclada por la base (centro-x, suelo) y devuelve su escala
// dibuja una accion de un PmdMon concreto (m); drawPmdAct usa el global pmd
// The first row of the idle pose that has any pixel: where the drawing's top
// really is, as opposed to the top of its canvas.
int pmdIdleTopRow(const PmdMon &m) {
  const PmdAct &a = m.acts[PMD_IDLE];
  if (!a.frames) return 0;
  for (int r = 0; r < a.h; r++)
    for (int c = 0; c < a.w; c++)
      if (a.data[r * a.w + c] != 0xFF) return r;
  return 0;
}

// The scale drawPmdActM() will use for `m` with these limits. minTop is the
// highest row the drawing's top may reach (-999 for no limit): a step is given
// up rather than letting a tall form cover what sits above it.
uint8_t pmdScaleFor(const PmdMon &m, uint8_t actId, int groundY, uint8_t maxS, int minTop) {
  const PmdAct &a = m.acts[actId];
  uint8_t sBase = m.acts[PMD_IDLE].h ? 170 / m.acts[PMD_IDLE].h : 5;
  if (sBase < 2) sBase = 2;
  if (sBase > maxS) sBase = maxS;
  uint8_t s = sBase;
  while (s > 2 && a.h * s > 250) s--;  // acciones con frame grande (ataque)
  if (minTop > -999) {
    const PmdAct &idle = m.acts[PMD_IDLE];
    int base = idle.base ? idle.base : idle.h, top = pmdIdleTopRow(m);
    while (s > 2 && groundY - (base - top) * s < minTop) s--;
  }
  return s;
}

// Shifts an indexed bitmap (0xFF transparent), drawn at x0,y0 with cells of
// s px, toward the panel's centre until every opaque cell lies within r rLim
// of it. Each step moves along the line from the farthest corner to the
// centre by the overshoot, so a few steps settle it.
void uiGlassFit(const uint8_t *px, int w, int h, int x0, int y0, int s, int rLim, int *dx, int *dy) {
  *dx = 0; *dy = 0;
  if (rLim <= 0) return;
  for (int step = 0; step < 24; step++) {
    long best = -1; int fx = 0, fy = 0;
    for (int r = 0; r < h; r++)
      for (int c = 0; c < w; c++) {
        if (px[r * w + c] == 0xFF) continue;
        int xa = x0 + *dx + c * s, ya = y0 + *dy + r * s;
        // the corner of this cell farthest from the centre
        int xc = (xa + s / 2 < CX) ? xa : xa + s;
        int yc = (ya + s / 2 < CY) ? ya : ya + s;
        long d = (long)(xc - CX) * (xc - CX) + (long)(yc - CY) * (yc - CY);
        if (d > best) { best = d; fx = xc; fy = yc; }
      }
    if (best < 0) return;
    float R = sqrtf((float)best);
    if (R <= rLim) return;
    float over = R - rLim + 1.0f;
    *dx += (int)lroundf((CX - fx) / R * over);
    *dy += (int)lroundf((CY - fy) / R * over);
    if ((int)lroundf((CX - fx) / R * over) == 0 && (int)lroundf((CY - fy) / R * over) == 0) *dy += (fy < CY) ? 1 : -1;
  }
}

void drawPmdActM(PmdMon &m, uint8_t actId, int cx, int groundY, uint32_t t, bool loop, bool sil, uint8_t maxS, int minTop) {
  drawPmdActMR(m, actId, cx, groundY, t, loop, sil, maxS, minTop, 0);
}

// As drawPmdActM, and with rLim > 0 every opaque pixel is kept within r rLim
// of the panel's centre: an action frame (a hurt flinch, an attack) can reach
// far above the idle pose, and on a round panel that is off the glass.
void drawPmdActMR(PmdMon &m, uint8_t actId, int cx, int groundY, uint32_t t, bool loop, bool sil, uint8_t maxS, int minTop, int rLim) {
  if (!m.acts[actId].frames) return;
  drawPmdActS(m, actId, cx, groundY, t, loop, sil, pmdScaleFor(m, actId, groundY, maxS, minTop), rLim);
}
// The same at a scale the caller chose (the battle sizes its creatures itself).
void drawPmdActS(PmdMon &m, uint8_t actId, int cx, int groundY, uint32_t t, bool loop, bool sil, uint8_t s, int rLim) {
  const PmdAct &a = m.acts[actId];
  if (!a.frames) return;
  uint8_t fi = pmdFrameAt(a, t, loop);
  const uint8_t *fr = a.data + (uint32_t)fi * a.w * a.h;
  // anclar por los pies (a.base), no por el alto del lienzo: asi las acciones
  // con padding distinto (Hurt, Eat...) quedan todas a la misma altura de suelo
  int x0 = cx - a.w * s / 2, y0 = groundY - (a.base ? a.base : a.h) * s;
  { int fdx, fdy; uiGlassFit(fr, a.w, a.h, x0, y0, s, rLim, &fdx, &fdy); x0 += fdx + gPmdPostDx; y0 += fdy; }
  // one fillRect per run of same-coloured pixels rather than per pixel (v12e):
  // the same pixels, a fraction of the calls into the library and the tracker
  for (int r = 0; r < a.h; r++) {
    const uint8_t *row = fr + r * a.w;
    for (int c = 0; c < a.w;) {
      uint8_t idx = row[c];
      if (idx == 0xFF) { c++; continue; }
      uint16_t col = sil ? gPmdSilCol : m.pal[idx];
      int e = c + 1;
      while (e < a.w && row[e] != 0xFF && (sil ? gPmdSilCol : m.pal[row[e]]) == col) e++;
      gfx->fillRect(x0 + c * s, y0 + r * s, (e - c) * s, s, col);
      c = e;
    }
  }
}
void drawPmdAct(uint8_t actId, int cx, int groundY, uint32_t t, bool loop, bool sil, uint8_t maxS) {
  drawPmdActM(pmd, actId, cx, groundY, t, loop, sil, maxS, -999);
}

// elige el siguiente capricho del bicho cuando esta contento
void behNext() {
  uint32_t now = millis();
  beh.t0 = now;
  int r = random(100);
  // v13l: the temperament (lifeTemper, from the IVs) moves this split. The
  // random() calls are still exactly the ones the scheduler always made for
  // this r, in the same order, so every other roll in the game draws the same
  // numbers; a temperament that takes another branch draws what it needs from
  // the feature's own generator. Shy keeps the old split.
  // (Hop out of the plain flair: the PMD hop rises 126 px; Sit: it looks away.
  // The energetic hop is played in place, at most LIFE_PET_HOP_MAX px.)
  bool canWalk = pmd.has(PMD_WALKL) || pmd.has(PMD_WALKR);
  static const uint8_t flair[] = { PMD_POSE, PMD_NOD, PMD_BREATH };
  uint8_t pick[3], n = 0;
  for (uint8_t f : flair)
    if (pmd.has(f)) pick[n++] = f;
  int was = (r < 35 && canWalk) ? 1 : (r < 60 && n) ? 2 : 0;
  long v = was == 1 ? random(176) : was == 2 ? random(n) : random(3000);
  uint8_t temper = lifeTemperNow();
  LifeIdleSplit sp = lifeIdleSplit(temper);
  uint8_t list[6], m = 0;
  for (uint8_t i = 0; i < n; i++) list[m++] = pick[i];
  if (temper == TEMPER_ENERGETIC && pmd.has(PMD_HOP)) list[m++] = PMD_HOP;
  if (temper == TEMPER_PROUD && pmd.has(PMD_POSE)) { list[m++] = PMD_POSE; list[m++] = PMD_POSE; }
  int nb = (r < sp.walk && canWalk) ? 1 : (r < sp.flair && m) ? 2 : (r >= sp.nap && pmd.has(PMD_SLEEP)) ? 3 : 0;
  bool same = nb == was && m == n;
  gTemperShown = !same;
  if (nb == 1) {
    beh.mode = 1;  // paseo
    beh.targetX = 150 + (same ? v : (long)(gLifeRng.next() % 176));
    if (lifeVisitorOn() && beh.targetX > lifeVisitPetX()) beh.targetX = lifeVisitPetX();   // the visitor's side is its
    if (pmd.loaded) beh.targetX = petClampX(petFitFor(pmd), (int)beh.targetX);
    beh.until = now + 15000;
  } else if (nb == 2) {
    beh.mode = 2;   // a gesture
    beh.act = list[same ? v : (long)(gLifeRng.next() % m)];
    beh.until = now + (beh.act == PMD_HOP ? lifeActLen(PMD_HOP, 2) : pmdActTotalMs(pmd.acts[beh.act]));
  } else if (nb == 3) {
    beh.mode = 0;   // lazy: a short nap that any tap ends
    gNapUntil = now + LIFE_NAP_MIN_MS + gLifeRng.next() % (LIFE_NAP_MAX_MS - LIFE_NAP_MIN_MS + 1);
    beh.until = gNapUntil;
  } else {
    beh.mode = 0;  // mirar al frente
    beh.until = now + 2000 + (same ? v : (long)(gLifeRng.next() % 3000));
  }
}

// The actions the main screen can show. Every one of them is measured, so the
// scale never changes between an idle and a walk and none of them can reach
// the title or the tabs.
static const uint8_t PET_HOME_ACTS[] = { PMD_IDLE, PMD_WALKL, PMD_WALKR, PMD_SLEEP, PMD_EAT,
                                         PMD_HURT, PMD_POSE, PMD_NOD, PMD_BREATH };

// The opaque extent of every frame of `a`, in cells: rows above the base line
// (up) and below it (down), and columns either side of the canvas centre, as
// drawPmdActM() places them (x0 = cx - w*s/2). Returns false for an empty act.
static bool pmdActExtent(const PmdAct &a, int s, int *up, int *down, int *left, int *right) {
  if (!a.frames || !a.data) return false;
  int base = a.base ? a.base : a.h;
  bool any = false;
  for (int f = 0; f < a.frames; f++) {
    const uint8_t *fr = a.data + (uint32_t)f * a.w * a.h;
    for (int r = 0; r < a.h; r++)
      for (int c = 0; c < a.w; c++) {
        if (fr[r * a.w + c] == 0xFF) continue;
        int u = (base - r) * s, d = (r + 1 - base) * s;
        int l = c * s - a.w * s / 2, rr = (c + 1) * s - a.w * s / 2;
        if (!any) { *up = u; *down = d; *left = l; *right = rr; any = true; continue; }
        if (u > *up) *up = u;
        if (d > *down) *down = d;
        if (l < *left) *left = l;
        if (rr > *right) *right = rr;
      }
  }
  return any;
}

// The largest integer scale at which every home action of `m` fits: its top
// no higher than PET_TOP_MIN, its feet no lower than PET_FLOOR, its width
// inside the lane. Cached per sprite (two slots: the evolving pair).
static const PetFit &petFitFor(const PmdMon &m) {
  static PetFit slot[2];
  static uint8_t next = 0;
  const void *key = m.acts[PMD_IDLE].data;
  for (auto &f : slot) if (f.key == key && f.dex == m.dex && f.s) return f;
  PetFit &f = slot[next]; next ^= 1;
  f = PetFit(); f.key = key; f.dex = m.dex; f.s = 2;
  // The scale is set by the poses it spends its time in -- standing and
  // sleeping. A flourish (a wide pose, a tall eat) that would not fit at that
  // scale is left out and the idle pose stands in, rather than shrinking the
  // creature for the few seconds a day it plays: GYARADOS came out half size
  // because of one pose.
  for (int s = PET_S_MAX; s >= 2; s--) {
    int up = 0, down = 0, left = 0, right = 0; bool any = false, core = true;
    uint16_t ok = 0;
    for (uint8_t act : PET_HOME_ACTS) {
      int u, d, l, r;
      if (!pmdActExtent(m.acts[act], s, &u, &d, &l, &r)) continue;
      bool fits = PET_GROUND - u >= PET_TOP_MIN && PET_GROUND + d <= PET_FLOOR &&
                  r - l <= PET_LANE_R - PET_LANE_L;
      if (!fits) {
        if (act == PMD_IDLE || act == PMD_SLEEP) core = false;
        continue;
      }
      ok |= 1 << act;
      if (!any) { up = u; down = d; left = l; right = r; any = true; continue; }
      if (u > up) up = u;
      if (d > down) down = d;
      if (l < left) left = l;
      if (r > right) right = r;
    }
    f.s = s; f.up = up; f.down = down; f.left = left; f.right = right; f.ok = ok;
    if (core && any) break;
  }
  return f;
}

// The anchor x the creature may stand at: its whole width inside the lane.
static int petClampX(const PetFit &f, int cx) {
  int lo = PET_LANE_L - f.left, hi = PET_LANE_R - f.right;
  if (lo > hi) return CX;
  return cx < lo ? lo : cx > hi ? hi : cx;
}

// One frame of the main-screen creature: its fixed scale, anchored at the
// ground, recorded for the petting zone.
// An action at exactly scale s, anchored at (cx, groundY) by its feet.
void drawPmdAtScale(PmdMon &m, uint8_t act, int cx, int groundY, uint32_t t, bool loop, bool sil, int s) {
  const PmdAct &a = m.acts[act];
  if (!a.frames) return;
  uint8_t fi = pmdFrameAt(a, t, loop);
  const uint8_t *fr = a.data + (uint32_t)fi * a.w * a.h;
  int x0 = cx - a.w * s / 2, y0 = groundY - (a.base ? a.base : a.h) * s;
  gPmdInk = { 0, 0, 0, 0 };
  gPmdLast.fr = fr; gPmdLast.w = a.w; gPmdLast.h = a.h; gPmdLast.x0 = x0; gPmdLast.y0 = y0; gPmdLast.s = s;
  int bx0 = 9999, by0 = 9999, bx1 = -9999, by1 = -9999;
  for (int r = 0; r < a.h; r++) {
    const uint8_t *row = fr + r * a.w;
    int c = 0;
    while (c < a.w) {
      uint8_t idx = row[c];
      if (idx == 0xFF) { c++; continue; }
      int run = 1;   // a run of one colour is one rect, not one per cell
      while (c + run < a.w && row[c + run] == idx) run++;
      gfx->fillRect(x0 + c * s, y0 + r * s, run * s, s, sil ? gPmdAtSilCol : m.pal[idx]);
      if (x0 + c * s < bx0) bx0 = x0 + c * s;
      if (x0 + (c + run) * s > bx1) bx1 = x0 + (c + run) * s;
      if (y0 + r * s < by0) by0 = y0 + r * s;
      if (y0 + (r + 1) * s > by1) by1 = y0 + (r + 1) * s;
      c += run;
    }
  }
  if (bx1 > bx0) gPmdInk = { (int16_t)bx0, (int16_t)by0, (int16_t)(bx1 - bx0), (int16_t)(by1 - by0) };
}
// How far frame fi's feet sit above the act's lowest feet (its anchor, `base`),
// in art rows.
int pmdFrameRise(const PmdAct &a, uint8_t fi) {
  if (!a.frames || !a.data || fi >= a.frames) return 0;
  const uint8_t *fr = a.data + (uint32_t)fi * a.w * a.h;
  int low = (a.base ? a.base : a.h) - 1;
  for (int r = a.h - 1; r >= 0; r--)
    for (int c = 0; c < a.w; c++) if (fr[r * a.w + c] != 0xFF) return low > r ? low - r : 0;
  return 0;
}
void drawPetAct(PmdMon &m, uint8_t act, int cx, uint32_t t, bool loop, bool sil) {
  const PetFit &f = petFitFor(m);
  if (!(f.ok & (1 << act))) { act = PMD_IDLE; loop = true; }
  if (!m.acts[act].frames) return;
  cx = petClampX(f, cx);
  if (!sil) {   // the ground under it: the same x the creature is drawn at
    int rx = (f.left + f.right) * 3 / 10;
    rx = rx < 28 ? 28 : rx > 70 ? 70 : rx;
    uiGroundShadow(cx, PET_GROUND, rx, PET_LANE_L, PET_LANE_R);
  }
  // v13l: some frames jump inside the art (PIKACHU's idle has its arms-up
  // frame 36 px over its shadow); on home a frame's feet stay within the hop's
  // cap of the ground, measured from the act's lowest feet (its anchor)
  int ground = PET_GROUND;
  int rise = pmdFrameRise(m.acts[act], pmdFrameAt(m.acts[act], t, loop)) * f.s;
  if (rise > LIFE_PET_HOP_MAX) ground += rise - LIFE_PET_HOP_MAX;
  drawPmdAtScale(m, act, cx, ground, t, loop, sil, f.s);
  // the petting box is the frame just drawn, not the union of every frame of
  // every action: that was 246 px wide for a 72 px ONIX standing still
  if (gPmdInk.w > 0) gPetBox = gPmdInk;
}

void drawPetPMD() {
  uint32_t now = millis();
  gLifeHopDrawn = false;

  if (pet.evolving()) {
    drawEvolveFX(now);
    return;
  }
  if (evoPmd.loaded) evoPmd.unload();  // termino la evolucion: libera la forma anterior

  PetMood m = pet.mood();
  uint8_t act;
  bool loop = true;
  // v13l: the morning's dream -- it is still in bed for 2.5 s before it wakes
  if (lifeDreaming() && pmd.has(PMD_SLEEP)) {
    drawPetAct(pmd, PMD_SLEEP, (int)beh.x, now, true, false);
    return;
  }
  if ((celebrating() || uiGreetHopping()) && m != MOOD_SLEEPING && pmd.has(PMD_POSE)) {
    // the celebration: a looping hop with sparkles, in place. The wake
    // greeting (v13h) borrows the hop and leaves the sparkles to news.
    drawPetAct(pmd, PMD_POSE, (int)beh.x, now, true, false);
    if (celebrating()) drawSparkles(petClampX(petFitFor(pmd), (int)beh.x), PET_GROUND, now);
    return;
  }
  if (m == MOOD_SLEEPING && pmd.has(PMD_SLEEP)) {
    act = PMD_SLEEP;
    beh.mode = 0;
  } else if (m == MOOD_EATING && pmd.has(PMD_EAT)) {
    act = PMD_EAT;
    beh.t0 = 0;
  } else if (m == MOOD_SAD && pmd.has(PMD_HURT)) {
    act = PMD_HURT;
  } else {
    // v13l: a reaction, a look toward a tap, a shy step or a nap comes first
    if (lifePetOverride(now)) return;
    // contento: el planificador decide (idle / paseo / gesto)
    if (now > beh.until) behNext();
    if (beh.mode == 1) {
      float d = beh.targetX - beh.x;
      if (fabsf(d) < 4) {
        behNext();
        act = PMD_IDLE;
      } else {
        beh.x += (d > 0 ? 3.0f : -3.0f);
        act = (d > 0) ? PMD_WALKR : PMD_WALKL;
      }
    } else {
      act = (beh.mode == 2) ? beh.act : PMD_IDLE;
      loop = false;
    }
    if (!pmd.has(act)) act = PMD_IDLE;
    if (gTemperShown && beh.mode != 0) gLifeSeen[LB_TEMPER]++;
  }

  // v13l: a hop is played in place (lifePetAct); everything else as before.
  // The heart is the emote bubble now (lifeDrawEmote), drawn over the scene.
  if (act == PMD_HOP) lifePetAct(act, (int)beh.x, now - beh.t0, false);
  else drawPetAct(pmd, act, (int)beh.x, now - beh.t0, loop || act == PMD_IDLE, false);
}

// ===========================================================================
// v13l: more life
//
// Small things the creature does on its own, built only from what the home
// screen already has: the PMD actions, the status band (uiSay) and a Gen 3/4
// emote bubble. Nothing here is explained on screen and nothing new is asked
// of the player. The rules (caps, odds, windows) live in life.h as pure
// functions; this block only draws, times and stores.
//
// Saves are sacred: none of this writes the save. A gift goes through the
// bag's own add(); the day counters and the anniversary marks are in their own
// NVS namespace (LIFE_NVS_NS), which EXPORT, IMPORT and WIPE never see.
// ===========================================================================

LifeDay gLifeDay;
LifeAnniv gLifeAnniv;
bool gLifeLoaded = false;
uint32_t gLifeOnMs = 0;            // screen-on time, the unprompted budget's clock
uint32_t gLifeUnpromptedAt = 0;    // gLifeOnMs at the last berry ask / yawn
bool gLifeUnpromptedAny = false;
uint32_t gLifeWakeAt = 0;          // millis() of the last screen-on (the greeting)
static const char *const LIFE_B_NAME[LB_COUNT] = {
  "visit", "emote", "berry", "look", "victory", "temper", "gift", "dream", "anniv", "yawn", "shimmer" };

// ---- emote bubbles (Gen 3/4 overworld style: white, a 1-art-px dark rim, a tail) ----
enum : uint8_t {
  EMO_NONE = 0, EMO_HEART, EMO_NOTE, EMO_EXCL, EMO_SWEAT, EMO_DOTS, EMO_ZZZ,
  EMO_BERRY, EMO_BATTERY, EMO_BALL, EMO_STAR, EMO_COUNT
};
uint32_t gLifeEmoteSeen[EMO_COUNT] = { 0 };   // frames drawn, per kind
uint8_t gEmote = EMO_NONE;
uint32_t gEmoteAt = 0;
uint8_t gEmoteBerry = 0;           // which berry colour EMO_BERRY shows
static const char *const EMO_BUBBLE[16] = {
  "................", "...kkkkkkkkkk...", "..kwwwwwwwwwwk..", ".kwwwwwwwwwwwwk.",
  ".kwwwwwwwwwwwwk.", ".kwwwwwwwwwwwwk.", ".kwwwwwwwwwwwwk.", ".kwwwwwwwwwwwwk.",
  ".kwwwwwwwwwwwwk.", ".kwwwwwwwwwwwwk.", ".kwwwwwwwwwwwwk.", "..kwwwwwwwwwwk..",
  "...kkwkkkkkkk...", "...kwk..........", "..kwk...........", "..kk............",
};
// 10 x 9 icons, drawn at (3, 2) inside the bubble. Index = EMO_* - 1.
static const char *const EMO_ICON[EMO_COUNT - 1][9] = {
  { "..........", ".rr...rr..", "rRrr.rrrr.", "rRrrrrrrr.", "rrrrrrrrr.", ".rrrrrrr..", "..rrrrr...", "...rrr....", "....r....." },   // heart
  { ".....kkkk.", ".....kkkkk", ".....k...k", ".....k...k", ".....k....", "..kkkk....", ".kkkkk....", ".kkkk.....", ".........." },   // note
  { "....rr....", "....rr....", "....rr....", "....rr....", "....rr....", "..........", "....rr....", "....rr....", ".........." },   // !
  { "....b.....", "...bb.....", "...bbb....", "..bbWbb...", "..bWbbb...", "..bbbbb...", "...bbb....", "..........", ".........." },   // sweat
  { "..........", "..........", "..........", "..........", "kk.kk.kk..", "kk.kk.kk..", "..........", "..........", ".........." },   // ...
  { "....bbbbb.", ".......b..", "......b...", ".....bbbbb", "bbbb......", "..b.......", ".b........", "bbbb......", ".........." },   // Zz
  { ".......gg.", "......gg..", "...kkkg...", "..krrrrk..", ".krWrrrrk.", ".krrrrrrk.", ".krrrrrrk.", "..krrrrk..", "...kkkk..." },   // berry
  { "..........", "..........", "kkkkkkkk..", "krrwwwwkk.", "krrwwwwkk.", "krrwwwwkk.", "kkkkkkkk..", "..........", ".........." },   // low battery
  { "..kkkkkk..", ".krRrrrrk.", "krrrrrrrrk", "kkkkwwkkkk", "kwwkwwkwwk", "kwwwkkwwwk", ".kwwwwwwk.", "..kkkkkk..", ".........." },   // ball
  { "....yy....", "....yy....", "yyyyyyyyyy", ".yyyYyyyy.", "..yyyyyy..", "..yyyyyy..", ".yyy..yyy.", ".yy....yy.", ".........." },   // star
};
static uint16_t lifeEmoCol(char ch, uint8_t berry) {
  switch (ch) {
    case 'k': return C565(24, 24, 32);
    case 'w': return C565(255, 255, 255);
    case 'r': return berry == 1 ? C565(0x48, 0x78, 0xD8) : berry == 2 ? C565(0x50, 0xB0, 0x58) : C565(226, 52, 52);
    case 'R': return C565(255, 150, 150);
    case 'b': return C565(56, 112, 216);
    case 'W': return C565(210, 230, 255);
    case 'g': return C565(80, 176, 88);
    case 'y': return C565(248, 200, 40);
    case 'Y': return C565(255, 240, 150);
  }
  return 0;
}
void lifeEmote(uint8_t kind) {
  if (kind >= EMO_COUNT) return;
  gEmote = kind;                 // one at a time: a new one replaces the old
  gEmoteAt = millis();
}
bool lifeEmoteUp() { return gEmote != EMO_NONE && millis() - gEmoteAt < LIFE_EMOTE_MS; }
// The bubble's box for a given art scale, its tail at the creature's head.
void lifeBubbleRect(int s, int *bx, int *by) {
  int hx = gPetBox.x + gPetBox.w / 2 + gPetBox.w / 4, top = gPetBox.y;
  if (gPetBox.w <= 0) { hx = CX + 30; top = 180; }
  int x = hx - 3 * s, y = top - 2 - 15 * s;
  // over the status pill (it ends at y 110): sit beside the head instead
  if (y < PET_TOP_MIN) { x = gPetBox.x + gPetBox.w - 2 * s; y = top + 4 > PET_TOP_MIN ? top + 4 : PET_TOP_MIN; }
  // on the glass: every corner inside r 205 of the centre
  for (int i = 0; i < 40; i++) {
    bool ok = true;
    for (int k = 0; k < 4; k++) {
      int cx = x + (k & 1) * 16 * s, cy = y + (k >> 1) * 16 * s;
      long dx = cx - CX, dy = cy - CY;
      if (dx * dx + dy * dy > 205L * 205) ok = false;
    }
    if (ok) break;
    x += (x + 8 * s > CX) ? -4 : 4;
    y += (y + 8 * s > CY) ? -4 : 4;
  }
  *bx = x; *by = y;
}
void lifeDrawBubble(uint8_t kind, int s, int x, int y) {
  for (int r = 0; r < 16; r++) {
    const char *row = EMO_BUBBLE[r];
    for (int c = 0; c < 16;) {
      if (row[c] == '.') { c++; continue; }
      int e = c + 1;
      while (e < 16 && row[e] == row[c]) e++;
      gfx->fillRect(x + c * s, y + r * s, (e - c) * s, s, lifeEmoCol(row[c], 0));
      c = e;
    }
  }
  if (kind == EMO_NONE || kind >= EMO_COUNT) return;
  const char *const *ic = EMO_ICON[kind - 1];
  for (int r = 0; r < 9; r++)
    for (int c = 0; c < 10; c++) {
      char ch = ic[r][c];
      if (ch == '.') continue;
      gfx->fillRect(x + (3 + c) * s, y + (2 + r) * s, s, s, lifeEmoCol(ch, kind == EMO_BERRY ? gEmoteBerry : 0));
    }
}
// The one bubble on screen: a dream frame, an emote, or petting's heart.
// Pop: 100 ms at 2x, then 3x; it holds and is gone, never faded.
void lifeDrawEmote(uint32_t now) {
  uint8_t kind = EMO_NONE;
  uint32_t t = 0;
  static bool wasHeart = false;
  static uint32_t heartAt = 0;
  bool heart = pet.showHeart();
  if (heart && !wasHeart) heartAt = now;
  wasHeart = heart;
  if (lifeDreaming()) {
    extern uint32_t gDreamAt; extern uint8_t gDreamIcon;
    t = now - gDreamAt;
    kind = ((t / LIFE_DREAM_FRAME_MS) & 1) ? gDreamIcon : EMO_ZZZ;
    t = LIFE_EMOTE_POP_MS;   // the dream's frames do not pop
    gLifeSeen[LB_DREAM]++;
  } else if (uiGreeting()) {
    return;   // v13m: the creature is greeting; its bubble waits (one at a time)
  } else if (lifeEmoteUp()) {
    kind = gEmote; t = now - gEmoteAt;
  } else if (heart) {
    kind = EMO_HEART; t = now - heartAt;
  }
  if (kind == EMO_NONE) return;
  int s = t < LIFE_EMOTE_POP_MS ? 2 : 3;
  int x, y;
  lifeBubbleRect(s, &x, &y);
  if (s == 2) { int x3, y3; lifeBubbleRect(3, &x3, &y3); x = x3 + 2; y = y3 + 16; }   // grows from its tail
  lifeDrawBubble(kind, s, x, y);
  gLifeEmoteSeen[kind]++;
  gLifeSeen[LB_EMOTE]++;
  if (kind == EMO_BERRY) gLifeSeen[LB_BERRY]++;
  if (kind == EMO_BATTERY) gLifeSeen[LB_YAWN]++;
}

// ---- reactions: a PMD action from a fallback chain, HOP played in place ----
struct LifeReact {
  uint8_t act[2] = { PMD_IDLE, PMD_IDLE };   // step 1, then (optional) step 2
  uint8_t hops[2] = { 0, 0 };
  uint8_t steps = 0;
  uint32_t at = 0, len[2] = { 0, 0 };
};
LifeReact gReact;
uint8_t lifeResolve(const uint8_t *chain, uint8_t n) {
  for (uint8_t i = 0; i < n; i++)
    // HOP is always playable: with no HOP art (the ELLO line) or a HOP frame
    // too tall for the room, lifePetAct lifts the standing pose instead
    if (chain[i] == PMD_IDLE || chain[i] == PMD_HOP || pmd.has(chain[i])) return chain[i];
  return PMD_IDLE;
}
uint32_t lifeActLen(uint8_t act, uint8_t hops) {
  if (act == PMD_HOP) return hops * LIFE_HOP_MS + (hops - 1) * LIFE_BOUNCE_GAP_MS;
  if (act == PMD_IDLE) return 600;
  return pmdActTotalMs(pmd.acts[act]);
}
// chain: the actions in order of preference (the first the species has plays).
// then: a second step after it (PMD_IDLE for none).
void lifeReact(const uint8_t *chain, uint8_t n, uint8_t hops, uint8_t then) {
  if (!pmd.loaded) return;
  gReact = LifeReact();
  gReact.act[0] = lifeResolve(chain, n);
  gReact.hops[0] = hops ? hops : 1;
  gReact.len[0] = lifeActLen(gReact.act[0], gReact.hops[0]);
  gReact.steps = 1;
  if (then != PMD_IDLE && (then == PMD_HOP || pmd.has(then))) {
    gReact.act[1] = then; gReact.hops[1] = 1;
    gReact.len[1] = lifeActLen(then, 1);
    gReact.steps = 2;
  }
  gReact.at = millis();
}
bool lifeReacting() {
  if (!gReact.steps) return false;
  uint32_t t = millis() - gReact.at;
  if (t >= gReact.len[0] + (gReact.steps > 1 ? gReact.len[1] : 0)) { gReact.steps = 0; return false; }
  return true;
}


// One frame of a hop at time t, anchored by ITS OWN feet, lifted at most `cap`
// px (the PMD frames rise 126 px at 6x; on home that hits the title). `act` is
// PMD_HOP (its frames spread over the hop) or PMD_IDLE (the standing pose,
// frame 0, lifted the same way: for a species with no HOP art, or a HOP frame
// too tall for the room). The lift also stops where its top would reach above
// topMin. Returns false when there is nothing that fits.
bool lifeDrawHop(PmdMon &m, uint8_t act, int cx, int groundY, uint32_t t, int cap, int s, int topMin) {
  const PmdAct &a = m.acts[act];
  if (!a.frames || !a.data) return false;
  uint32_t th = t % (LIFE_HOP_MS);
  uint8_t fi = act == PMD_HOP ? (uint8_t)((uint32_t)th * a.frames / LIFE_HOP_MS) : 0;
  if (fi >= a.frames) fi = a.frames - 1;
  const uint8_t *fr = a.data + (uint32_t)fi * a.w * a.h;
  int bottom = -1, top = -1;
  for (int r = a.h - 1; r >= 0 && bottom < 0; r--)
    for (int c = 0; c < a.w; c++) if (fr[r * a.w + c] != 0xFF) { bottom = r; break; }
  for (int r = 0; r < a.h && top < 0; r++)
    for (int c = 0; c < a.w; c++) if (fr[r * a.w + c] != 0xFF) { top = r; break; }
  if (bottom < 0) return false;
  int lift = lifeHopLift(th, cap);
  int y0 = groundY - (bottom + 1) * s - lift;
  if (topMin > -999 && y0 + top * s < topMin) y0 = topMin - top * s;   // never above the line
  if (y0 + (bottom + 1) * s > groundY) y0 = groundY - (bottom + 1) * s;  // nor through the ground
  if (topMin > -999 && y0 + top * s < topMin) return false;   // a pose taller than the room: it stands instead
  int x0 = cx - a.w * s / 2;
  int bx0 = 9999, by0 = 9999, bx1 = -9999, by1 = -9999;
  for (int r = 0; r < a.h; r++) {
    const uint8_t *row = fr + r * a.w;
    for (int c = 0; c < a.w;) {
      uint8_t idx = row[c];
      if (idx == 0xFF) { c++; continue; }
      int run = 1;
      while (c + run < a.w && row[c + run] == idx) run++;
      gfx->fillRect(x0 + c * s, y0 + r * s, run * s, s, m.pal[idx]);
      if (x0 + c * s < bx0) bx0 = x0 + c * s;
      if (x0 + (c + run) * s > bx1) bx1 = x0 + (c + run) * s;
      if (y0 + r * s < by0) by0 = y0 + r * s;
      if (y0 + (r + 1) * s > by1) by1 = y0 + (r + 1) * s;
      c += run;
    }
  }
  gPmdLast.fr = fr; gPmdLast.w = a.w; gPmdLast.h = a.h; gPmdLast.x0 = x0; gPmdLast.y0 = y0; gPmdLast.s = s;
  if (bx1 > bx0) gPmdInk = { (int16_t)bx0, (int16_t)by0, (int16_t)(bx1 - bx0), (int16_t)(by1 - by0) };
  return true;
}
// The pet's HOP (or the act itself when it is not a hop), at its home scale.
void lifePetAct(uint8_t act, int cx, uint32_t t, bool loop) {
  if (act == PMD_HOP) {
    const PetFit &f = petFitFor(pmd);
    cx = petClampX(f, cx);
    int rx = (f.left + f.right) * 3 / 10;
    rx = rx < 28 ? 28 : rx > 70 ? 70 : rx;
    uiGroundShadow(cx, PET_GROUND, rx, PET_LANE_L, PET_LANE_R);
    // between two hops (the gap) it stands on the ground
    uint32_t cyc = LIFE_HOP_MS + LIFE_BOUNCE_GAP_MS;
    // While the EVOLVE pill is up its hit area reaches down to the top of this
    // creature's tallest home pose (petFitFor's `up`), so the hop stays under
    // that line; otherwise only the status line (PET_TOP_MIN) bounds it
    int topMin = uiEvolvePillUp() ? PET_GROUND - f.up : PET_TOP_MIN;
    if (topMin < PET_TOP_MIN) topMin = PET_TOP_MIN;
    // v13m: while a line is up (the greeting), the hop stays GREET_AIR_PX
    // under its pill, as the greeting's own check assumes (uiGreetTopRow)
    if (uiSaying()) {
      int sp, sw, sh;
      if (uiSayLayout(gSayText, &sp, &sw, &sh) && CELEB_Y + sh + GREET_AIR_PX > topMin) topMin = CELEB_Y + sh + GREET_AIR_PX;
    }
    uint32_t th = t % cyc;
    if (th < LIFE_HOP_MS) {
      // the HOP frame, else the standing pose lifted the same way -- never a
      // cut back to the ground mid-hop
      bool art = lifeDrawHop(pmd, PMD_HOP, cx, PET_GROUND, th, LIFE_PET_HOP_MAX, f.s, topMin);
      bool drawn = art || lifeDrawHop(pmd, PMD_IDLE, cx, PET_GROUND, th, LIFE_PET_HOP_MAX, f.s, topMin);
      if (drawn) { if (art) gLifeHopArt++; else gLifeHopIdle++; gLifeHopDrawn = true; }
      int lift = drawn ? PET_GROUND - (gPmdInk.y + gPmdInk.h) : 0;   // how far its feet left the ground
      if (lifeHopLift(th, LIFE_PET_HOP_MAX) >= 3 && lift <= 0) gLifeHopGround++;   // tests
      if (drawn) {
        gPetBox = gPmdInk;
        if (lift > gLifeHopMax) gLifeHopMax = lift;
        return;
      }
    }
    act = PMD_IDLE; loop = true;
  }
  drawPetAct(pmd, act, cx, t, loop, false);
}

// ---- look toward a tap, the shy step, the lazy nap ----
uint32_t gLookUntil = 0;
bool gLookRight = false;
uint32_t gShyTaps[LIFE_SHY_TAPS] = { 0 };
uint8_t gShyAt = 0;
uint32_t gShyUntil = 0;
float gShyFromX = 0;
uint8_t lifeTemperNow() { return lifeTemper(pet.ivAtk, pet.ivDef, pet.ivSpe, pet.ivHp); }

// ---- the visitor: walks in from the right edge, stands, is a wild fight ----
PmdMon gVisPmd;
struct LifeVisitor {
  bool on = false;
  uint8_t phase = 0;        // 0 walking in, 1 here, 2 walking off
  int16_t dex = 0;
  float x = 0, stopX = 0;
  uint32_t t0 = 0, phaseAt = 0, nextBounce = 0;
  bool greeted = false;
  int16_t inkOff = 0;       // its drawn ink's left edge, relative to its x (0: not drawn yet)
  // v13p: every frame of its idle and walks, as drawn: ink columns [inkL, inkR)
  // relative to its x, and the lowest ink row relative to the ground
  int16_t inkL = 0, inkR = 0, inkBot = 0;
  int16_t lift = 0;         // how far it is drawn above the ground this frame
};
LifeVisitor gVis;
PetBox gVisInkDrawn = { 0, 0, 0, 0 };   // the visitor's ink as last drawn (v13p, for tests)
void lifeVisitorInkDrawn(int *x, int *y, int *w, int *h) { *x = gVisInkDrawn.x; *y = gVisInkDrawn.y; *w = gVisInkDrawn.w; *h = gVisInkDrawn.h; }
#define VIS_S 3   // the mockups: a wild one at half the pet's size
#define VIS_IN_MS 2000UL
bool lifeVisitorOn() { return gVis.on; }
// The rightmost x the pet may stand at while a visitor is here: its ink clear
// of the visitor's by 8 px. Before the visitor's first frame, LIFE_VISIT_PET_X.
// v13n: a victory day has no visitor (lifeVisitStart), so the badge never
// stands between them and the pet keeps its v13l spot.
#define VIC_BADGE_R (BADGE_PX / 2)
bool lifeVictoryUp();
int lifeVisitPetX() {
  if (!gVis.inkOff || gPetBox.w <= 0) return LIFE_VISIT_PET_X;
  return (int)gVis.stopX + gVis.inkOff - gPetBox.w / 2 - 8;
}
// The visitor's ink's left edge where it stands or walks, or 0 with none drawn.
int lifeVisitorInkLeft() {
  if (!gVis.on || !gVis.inkOff) return 0;
  return (int)(gVis.phase == 1 ? gVis.stopX : gVis.x) + gVis.inkOff;
}
// v13n: the right edge of the visitor's canvas where it stands (its ink is
// inside it), or 0 with none here. v13n_test holds it clear of the HYG label.
int lifeVisitorCanvasRight() {
  if (!gVis.on || !gVisPmd.loaded) return 0;
  return (int)gVis.stopX + gVisPmd.acts[PMD_IDLE].w * VIS_S / 2;
}
int16_t lifeVisitorDex() { return gVis.on ? gVis.dex : 0; }
void lifeVisitorClear() {
  gVis = LifeVisitor();
  if (gVisPmd.loaded) gVisPmd.unload();
}
void lifeVisitorLeave() {
  if (!gVis.on || gVis.phase == 2) return;
  gVis.phase = 2; gVis.phaseAt = millis();
}
// The visitor's tap area: LIFE_VISIT_HIT square on its middle, inside r 200,
// above the care row and clear of the pet.
bool lifeVisitorHit(int16_t x, int16_t y) {
  if (!gVis.on || gVis.phase != 1) return false;
  int cx = (int)gVis.stopX, cy = PET_GROUND - LIFE_VISIT_HIT / 2;
  if (abs(x - cx) > LIFE_VISIT_HIT / 2 || abs(y - cy) > LIFE_VISIT_HIT / 2) return false;
  long dx = x - CX, dy = y - CY;
  if (dx * dx + dy * dy > (long)LIFE_VISIT_HIT_R * LIFE_VISIT_HIT_R) return false;
  if (y >= 310) return false;
  if (gPetBox.w > 0 && x < gPetBox.x + gPetBox.w + 12 && x >= gPetBox.x - 12 &&
      y >= gPetBox.y - 12 && y < gPetBox.y + gPetBox.h + 12) return false;   // the pet's zone is the pet's
  return true;
}
void lifeVisitorRect(int *x, int *y, int *w, int *h) {
  *x = (int)gVis.stopX - LIFE_VISIT_HIT / 2; *y = PET_GROUND - LIFE_VISIT_HIT; *w = LIFE_VISIT_HIT; *h = LIFE_VISIT_HIT;
}
// v13n: on a victory day the day is the pet's own: no visitor comes. v13m made
// the visitor stop past the badge, but the badge still covered VENUSAUR by
// 38 px, and the row of pet, badge and visitor fits the lane for about 1 pair
// in 17 (a Kanto census over every home pose and the HYG label's plate), so
// there is no placement that works for the wide pets. Checked before the SD
// read, so a refused day costs nothing. v13n F3a: only a day with a BADGE on
// the ground. Any win marks the victory day (a wild fight, a catch, a link
// fight), but only a gym win draws a badge (wonBadge), so a wild catch no
// longer keeps the visitors away all day.
bool lifeVictoryToday();
// v13p: the ink span of every frame of an act drawn at scale s centred on cx 0
// with its feet on ground 0: columns [*l, *r) and the lowest row's bottom.
static void pmdActInkSpan(const PmdAct &a, int s, int *l, int *r, int *bot) {
  if (!a.frames || !a.data) return;
  int c0 = a.w, c1 = -1, r1 = -1;
  for (uint8_t f = 0; f < a.frames; f++) {
    const uint8_t *fr = a.data + (uint32_t)f * a.w * a.h;
    for (int rr = 0; rr < a.h; rr++) for (int c = 0; c < a.w; c++)
      if (fr[rr * a.w + c] != 0xFF) { if (c < c0) c0 = c; if (c > c1) c1 = c; if (rr > r1) r1 = rr; }
  }
  if (c1 < 0) return;
  int x0 = -a.w * s / 2, y0 = -(a.base ? a.base : a.h) * s;
  if (x0 + c0 * s < *l) *l = x0 + c0 * s;
  if (x0 + (c1 + 1) * s > *r) *r = x0 + (c1 + 1) * s;
  if (y0 + (r1 + 1) * s > *bot) *bot = y0 + (r1 + 1) * s;
}
// v13p2 (proxy fix C): the visitor walks in from the right edge ON THE
// GROUND, and the HYG label's plate sits on its way. v13p drew it up to 28 px
// higher near the plate, so it walked on air for a second. Now the label makes
// way instead: it fades out as the visitor's ink comes within VIS_FADE_PX of
// its plate and is gone (not drawn at all) while they overlap, then fades back
// as it walks on. The span is every frame of its idle and walks (inkL/inkR,
// from lifeVisitStart), so no single frame can reach the plate while the label
// still shows.
#define VIS_FADE_PX 24
// Columns of air between the visitor's widest ink and the HYG plate: < 0 when
// they overlap (rows shared too), 999 when no visitor stands on the home screen.
int lifeVisitLabelGap() {
  if (!gVis.on || !gVisPmd.loaded || gVis.inkR <= gVis.inkL) return 999;
  int px, py, pw, ph; uiCareLabelPlateRect(3, &px, &py, &pw, &ph);
  if (PET_GROUND + gVis.inkBot <= py) return 999;   // its feet stay above the plate
  int cx = (int)gVis.x, l = cx + gVis.inkL, r = cx + gVis.inkR;
  return l >= px + pw ? l - (px + pw) : r <= px ? px - r : -1;
}
// The HYG label's strength, 0 (not drawn) .. 16 (as always).
int uiHygLabelFade() {
  int g = lifeVisitLabelGap();
  if (g < 0) return 0;
  if (g >= VIS_FADE_PX) return 16;
  return (g * 16 + VIS_FADE_PX - 1) / VIS_FADE_PX;
}
int lifeVisitorLift() { return gVis.on ? gVis.lift : 0; }
bool lifeVisitStart() {
  // the whole day, not only while the badge shows (eating hides it)
  if (lifeVictoryToday() && gLifeDay.wonBadge != 0xFF) return false;
  int16_t dex = wildPickSpecies(currentExploreRegion(), R_COMUN, gLifeRng.next() % 65536);
  if (!dex || !gVisPmd.load(dex) || !gVisPmd.has(PMD_IDLE)) { if (gVisPmd.loaded) gVisPmd.unload(); return false; }
  const PmdAct &a = gVisPmd.acts[PMD_IDLE];
  gVis = LifeVisitor();
  gVis.on = true; gVis.dex = dex;
  gVis.inkL = 9999; gVis.inkR = -9999; gVis.inkBot = -9999;
  { int l = 9999, r = -9999, b = -9999;
    for (uint8_t k : { (uint8_t)PMD_IDLE, (uint8_t)PMD_WALKL, (uint8_t)PMD_WALKR })
      if (gVisPmd.has(k)) pmdActInkSpan(gVisPmd.acts[k], VIS_S, &l, &r, &b);
    gVis.inkL = (int16_t)l; gVis.inkR = (int16_t)r; gVis.inkBot = (int16_t)(b < 0 ? 0 : b); }
  gVis.stopX = lifeVisitStopX();   // its canvas's right edge at x 320
  gVis.x = 466 + a.w * VIS_S / 2;
  gVis.t0 = gVis.phaseAt = millis();
  gVis.nextBounce = gVis.t0 + VIS_IN_MS + LIFE_BOUNCE_EVERY_MS;
  extern bool gDreamVisit; gDreamVisit = true;
  // the pet steps aside, to the left, to face it
  beh.mode = 1; beh.t0 = millis(); beh.until = millis() + 15000;
  beh.targetX = pmd.loaded ? petClampX(petFitFor(pmd), lifeVisitPetX()) : lifeVisitPetX();
  return true;
}
// Where the visitor stops: its canvas's right edge at LIFE_VISIT_RIGHT.
float lifeVisitStopX() {
  return LIFE_VISIT_RIGHT - gVisPmd.acts[PMD_IDLE].w * VIS_S / 2;
}
void lifeDrawVisitor(uint32_t now) {
  if (!gVis.on || !gVisPmd.loaded) return;
  uint32_t t = now - gVis.phaseAt;
  uint8_t act = PMD_IDLE;
  if (gVis.phase == 0) {
    float u = t >= VIS_IN_MS ? 1.0f : (float)t / VIS_IN_MS;
    float from = 466 + gVisPmd.acts[PMD_IDLE].w * VIS_S / 2;
    gVis.x = from + (gVis.stopX - from) * u;
    act = gVisPmd.has(PMD_WALKL) ? PMD_WALKL : PMD_IDLE;
    if (t >= VIS_IN_MS) { gVis.phase = 1; gVis.phaseAt = now; gVis.x = gVis.stopX; }
  } else if (gVis.phase == 2) {
    float u = t >= LIFE_VISIT_LEAVE_MS ? 1.0f : (float)t / LIFE_VISIT_LEAVE_MS;
    gVis.x = gVis.stopX + (520 - gVis.stopX) * u;
    act = gVisPmd.has(PMD_WALKR) ? PMD_WALKR : PMD_IDLE;
    if (t >= LIFE_VISIT_LEAVE_MS) { lifeVisitorClear(); return; }
  }
  int cx = (int)gVis.x;
  // v13p2: it walks on the ground, with its shadow under it all the way; the
  // HYG label fades for it instead (uiHygLabelFade). lift is what a test reads.
  const int gy = PET_GROUND;
  gVis.lift = (int16_t)(PET_GROUND - gy);
  uiGroundShadow(cx, PET_GROUND, 34, 0, 465);
  // "tap me": two small hops, then a wait of 5 s +- 1 s
  if (gVis.phase == 1 && gVisPmd.has(PMD_HOP) && (int32_t)(now - gVis.nextBounce) >= 0) {
    uint32_t tb = now - gVis.nextBounce, cyc = LIFE_HOP_MS + LIFE_BOUNCE_GAP_MS;
    if (tb < 2 * cyc) {
      if ((tb % cyc) < LIFE_HOP_MS &&
          lifeDrawHop(gVisPmd, PMD_HOP, cx, PET_GROUND, tb % cyc, LIFE_VISITOR_HOP_MAX, VIS_S, -999)) {
        gVisInkDrawn = gPmdInk;
        gLifeSeen[LB_VISIT]++;
        return;
      }
    } else {
      gVis.nextBounce = now + LIFE_BOUNCE_EVERY_MS - LIFE_BOUNCE_JIT_MS + gLifeRng.next() % (2 * LIFE_BOUNCE_JIT_MS + 1);
    }
  }
  drawPmdAtScale(gVisPmd, act, cx, gy, now - gVis.t0, true, false, VIS_S);
  gVisInkDrawn = gPmdInk;
  if (gVis.phase == 1 && gPmdInk.w > 0) gVis.inkOff = (int16_t)(gPmdInk.x - cx);
  gLifeSeen[LB_VISIT]++;
}

// ---- gifts ----
uint32_t gGiftAt = 0;
uint8_t gGiftItem = ITEM_NONE;
bool lifeGiftUp() { return gGiftItem != ITEM_NONE && millis() - gGiftAt < LIFE_HOP_MS + LIFE_EMOTE_HOLD_MS + LIFE_GIFT_ITEM_MS; }
void lifeGiftStart(uint8_t item) {
  uint8_t got = bag.add((ItemKey)item, 1);   // the bag's own path; it never overflows a stack
  if (!got) return;
  gGiftItem = item; gGiftAt = millis();
  static const uint8_t hop[] = { PMD_HOP };
  lifeReact(hop, 1, 1, PMD_IDLE);
}
void lifeDrawGift(uint32_t now) {
  if (!lifeGiftUp()) { if (gGiftItem != ITEM_NONE && millis() - gGiftAt >= LIFE_HOP_MS) gGiftItem = ITEM_NONE; return; }
  uint32_t t = now - gGiftAt;
  static uint32_t exclFor = 0;   // the "!" once, after the hop
  if (t >= LIFE_HOP_MS && exclFor != gGiftAt) { exclFor = gGiftAt; lifeEmote(EMO_EXCL); }
  uint32_t itemAt = LIFE_HOP_MS + LIFE_EMOTE_HOLD_MS;
  if (t < itemAt) return;
  uint32_t ti = t - itemAt;
  static uint32_t saidFor = 0;
  if (saidFor != gGiftAt) {
    saidFor = gGiftAt;
    char b[24];
    snprintf(b, sizeof b, T(S_LIFE_GIFT_FMT), itemEntry((ItemKey)gGiftItem).name);
    uiSay(b);
  }
  int cx = gPetBox.w > 0 ? gPetBox.x + gPetBox.w + 24 : CX + 70;
  if (cx > 330) cx = 330;
  int dy = ti > LIFE_GIFT_ITEM_MS - 500 ? (int)((ti - (LIFE_GIFT_ITEM_MS - 500)) * LIFE_GIFT_SLIDE_PX / 500) : 0;
  drawItemIcon(gGiftItem, cx, PET_GROUND - 18 + dy);
  gLifeSeen[LB_GIFT]++;
}

// ---- anniversaries: the creature's day 7, 30, 100, then every 100 days ----
uint32_t gConfettiAt = 0;
bool gConfettiOn = false;
void lifeAnnivFire(uint16_t day) {
  char b[40];
  const char *nm = pet.trainerName[0] && strcmp(pet.trainerName, "TRAINER") ? pet.trainerName : "";
  // the child's name whole, or not at all: a line that would not fit says
  // "Day 30 together!" instead of "DENI"
  if (!nm[0] || !lifeAnnivText(b, sizeof b, T(S_LIFE_ANNIV_FMT), day, nm))
    lifeAnnivText(b, sizeof b, T(S_LIFE_ANNIVN_FMT), day, "");
  uiSay(b);
  static const uint8_t hop[] = { PMD_HOP };
  lifeReact(hop, 1, 2, PMD_IDLE);
  lifeEmote(EMO_HEART);
  gConfettiAt = millis(); gConfettiOn = true;
}
void lifeDrawConfetti(uint32_t now) {
  if (!gConfettiOn) return;
  uint32_t t = now - gConfettiAt;
  if (t >= 1500) { gConfettiOn = false; return; }
  static const uint16_t col[5] = { C565(0xF2, 0x7A, 0x4A), C565(0xF6, 0xCE, 0x46), C565(0x7C, 0xC8, 0x6E),
                                   C565(0x86, 0xB0, 0xE8), C565(0xE0, 0x60, 0xB0) };
  for (int i = 0; i < 24; i++) {
    int x = 116 + (i * 97) % 234;
    int y = PET_TOP_MIN + ((i * 53) % 60) + (int)(t * (90 + (i % 5) * 12) / 1000);
    if (y > PET_FLOOR - 8) continue;
    int w = (i & 1) ? 6 : 4, h = (i & 1) ? 4 : 6;
    gfx->fillRect(x, y, w, h, col[i % 5]);
  }
  gLifeSeen[LB_ANNIV]++;
}

// ---- dreams: what happened yesterday, shown in the Zz bubble at the first look ----
bool gDreamBerry = false, gDreamBadge = false, gDreamVisit = false;
uint8_t gDreamBerryCol = 0;
uint32_t gDreamAt = 0;
uint8_t gDreamIcon = EMO_ZZZ;
bool gDreamOn = false;
bool lifeDreaming() {
  if (gDreamOn && millis() - gDreamAt >= LIFE_DREAM_MS) gDreamOn = false;
  return gDreamOn;
}
// The good morning is due. With something to dream of, it dreams for 2.5 s
// first, still in bed, and the morning comes after; returns true while it
// does. Nothing to dream of: false, and the morning is not held up at all.
bool lifeDreamBegin() {
  if (lifeDreaming()) return true;
  uint8_t icon = gDreamBadge ? EMO_STAR : gDreamVisit ? EMO_BALL : gDreamBerry ? EMO_BERRY : EMO_NONE;
  gDreamBadge = gDreamVisit = gDreamBerry = false;
  if (icon == EMO_NONE || uiCurrentScreen() != SCR_MAIN) return false;
  gDreamIcon = icon;
  gEmoteBerry = gDreamBerryCol;
  gDreamAt = millis();
  gDreamOn = true;
  return true;
}

// ---- victory day ----
uint32_t gVicPoseAt = 0;
bool lifeVictoryToday() {
  return gLifeDay.wonDay && pet.clockKnown() && gLifeDay.wonDay == (uint16_t)(pet.lastSeenEpoch / 86400) && !pet.sleeping;
}
// The badge (and its glint) as drawn: its centre beside the pet.
bool lifeVictoryUp() { return lifeVictoryToday() && pet.mood() == MOOD_HAPPY && !pet.isEgg(); }
// v13p: the badge sits on the ME card's gold ring -- a cream disc, then a
// lit ring (2 px) and a deep ring (2 px) outside it -- so a won badge reads as
// the same prize on home as on the card. The ring's left edge keeps the old
// 10 px tuck into the creature's box.
#define VIC_RING_R (VIC_BADGE_R + 4)   // 20: deep 20..19, lit 18..17, cream inside
void lifeVictoryCentre(int *cx, int *cy) {
  int x = gPetBox.w > 0 ? gPetBox.x + gPetBox.w + 10 : CX + 60;
  if (x > 336) x = 336;
  if (x < 130) x = 130;
  *cx = x; *cy = PET_GROUND - 14;
}
// The ring's box; the glint (cx + 10, cy - 12, arms up to 5 px) is inside it.
void lifeVictoryRect(int *x, int *y, int *w, int *h) {
  int cx, cy; lifeVictoryCentre(&cx, &cy);
  *x = cx - VIC_RING_R; *y = cy - VIC_RING_R; *w = 2 * VIC_RING_R + 1; *h = 2 * VIC_RING_R + 1;
}
int lifeVictoryRingR() { return VIC_RING_R; }
int uiHomeTrayTop() { return HOME_ROWS; }   // the scene's last row + 1: the care tray's ground below (v13p)
void lifeDrawVictory(uint32_t now) {
  if (!lifeVictoryUp()) return;
  // v13n: a visitor still in when the day became a victory day shares the
  // lane: the badge waits until it has gone
  if (lifeVisitorOn()) return;
  int cx, cy; lifeVictoryCentre(&cx, &cy);
  if (gLifeDay.wonBadge != 0xFF) {
    gfx->fillCircle(cx, cy, VIC_RING_R, UI_BG_DAY);
    gfx->drawCircle(cx, cy, VIC_RING_R, BADGE_HALO_DEEP);       // the ME card's HARD ring,
    gfx->drawCircle(cx, cy, VIC_RING_R - 1, BADGE_HALO_DEEP);   // deep gold outside
    gfx->drawCircle(cx, cy, VIC_RING_R - 2, BADGE_HALO_LIT);    // and lit gold inside
    gfx->drawCircle(cx, cy, VIC_RING_R - 3, BADGE_HALO_LIT);
    drawGymBadge(gLifeDay.wonRegion, gLifeDay.wonBadge, cx, cy, true, UI_BG_DAY);
  }
  // a glint now and then: the celebration's sparkle cross, once
  if ((now % LIFE_GLINT_EVERY_MS) < LIFE_GLINT_MS) {
    int r = 3 + (int)((now % LIFE_GLINT_MS) / 100) % 3;
    int gx = cx + 10, gy = cy - 12;
    gfx->fillRect(gx - r, gy - 1, 2 * r + 1, 3, UI_WHITE);
    gfx->fillRect(gx - 1, gy - r, 3, 2 * r + 1, UI_WHITE);
  }
  gLifeSeen[LB_VICTORY]++;
}

// ---- evolution shimmer: a warm 2 px glow round the silhouette, now and then ----
uint32_t gShimNext = 0, gShimAt = 0;
bool gShimOn = false;
bool lifeShimmerAllowed() {
  if (pet.isEgg() || pet.sleeping || pet.frozen) return false;
  const DexEntry &d = DEX_TBL[pet.speciesId];
  uint16_t gate = (uint16_t)(d.evolveLevel + pet.careMistakes + pet.evoPenalty());
  // v13m: the pill's REASON, not whether it is drawn: a greeting or a medal
  // hides the pill for a moment, and the shimmer flashed in that gap
  return lifeShimmerWindow(d.evolvesTo != 0 && pet.evoTargetShowable(), pet.level(), gate,
                           uiEvolvePillUp() || pet.wantEvolveButton());
}
static void lifeGlowStrip(uint16_t *fb, int x, int y, int w, int h, int a, int *bb) {
  const uint16_t warm = C565(255, 214, 120);
  for (int yy = y; yy < y + h; yy++) {
    if (yy < 0 || yy >= 466) continue;
    for (int xx = x; xx < x + w; xx++) {
      if (xx < 0 || xx >= 466) continue;
      int dx = xx - 233, dy = yy - 233;
      if (dx * dx + dy * dy > 229 * 229) continue;
      uint16_t &c = fb[yy * 466 + xx];
      c = uiBlend16(c, warm, a);
      gFbDirectWr++; gFbDirectRd++;
      if (xx < bb[0]) bb[0] = xx;
      if (yy < bb[1]) bb[1] = yy;
      if (xx > bb[2]) bb[2] = xx;
      if (yy > bb[3]) bb[3] = yy;
    }
  }
}
void lifeDrawShimmer(uint32_t now) {
  if (gShimOn && pet.wantEvolveButton()) gShimOn = false;   // v13m: EVOLVE says it louder, now
  if (!gShimOn || !gPmdLast.fr) return;
  uint32_t t = now - gShimAt;
  if (t >= LIFE_SHIMMER_MS) { gShimOn = false; return; }
  int peak = LIFE_SHIMMER_PEAK * 16 / 256;          // the rim, as uiBlend16's /16
  int a = (int)(t < LIFE_SHIMMER_MS / 2 ? t : LIFE_SHIMMER_MS - t) * 2 * peak / LIFE_SHIMMER_MS;
  if (a < 1) a = 1;
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb) return;
  const PmdLastFrame &L = gPmdLast;
  int bb[4] = { 9999, 9999, -1, -1 };
  auto op = [&](int r, int c) { return r >= 0 && r < L.h && c >= 0 && c < L.w && L.fr[r * L.w + c] != 0xFF; };
  for (int r = 0; r < L.h; r++)
    for (int c = 0; c < L.w; c++) {
      if (!op(r, c)) continue;
      int px = L.x0 + c * L.s, py = L.y0 + r * L.s;
      if (!op(r - 1, c)) lifeGlowStrip(fb, px, py - 2, L.s, 2, a, bb);
      if (!op(r + 1, c)) lifeGlowStrip(fb, px, py + L.s, L.s, 2, a, bb);
      if (!op(r, c - 1)) lifeGlowStrip(fb, px - 2, py, 2, L.s, a, bb);
      if (!op(r, c + 1)) lifeGlowStrip(fb, px + L.s, py, 2, L.s, a, bb);
    }
  // the peak (the middle LIFE_SHIMMER_FLASH_MS): the creature's own pixels go
  // LIFE_SHIMMER_TINT/256 of the way to warm white -- the games' evolution flash,
  // small. The rim alone was 1.02-1.10:1 on the day sky: nobody saw it.
  uint32_t f0 = (LIFE_SHIMMER_MS - LIFE_SHIMMER_FLASH_MS) / 2;
  if (t >= f0 && t < f0 + LIFE_SHIMMER_FLASH_MS) {
    const int wr = 255, wg = 240, wb = 200, k = LIFE_SHIMMER_TINT;
    for (int r = 0; r < L.h; r++)
      for (int c = 0; c < L.w; c++) {
        if (!op(r, c)) continue;
        for (int yy = L.y0 + r * L.s; yy < L.y0 + (r + 1) * L.s; yy++) {
          if (yy < 0 || yy >= 466) continue;
          for (int xx = L.x0 + c * L.s; xx < L.x0 + (c + 1) * L.s; xx++) {
            if (xx < 0 || xx >= 466) continue;
            uint16_t &px = fb[yy * 466 + xx];
            int pr = ((px >> 11) & 31) * 255 / 31, pg = ((px >> 5) & 63) * 255 / 63, pb = (px & 31) * 255 / 31;
            pr += (wr - pr) * k / 256; pg += (wg - pg) * k / 256; pb += (wb - pb) * k / 256;
            px = C565(pr, pg, pb);
            gFbDirectWr++; gFbDirectRd++;
            if (xx < bb[0]) bb[0] = xx;
            if (yy < bb[1]) bb[1] = yy;
            if (xx > bb[2]) bb[2] = xx;
            if (yy > bb[3]) bb[3] = yy;
          }
        }
      }
  }
  if (bb[2] >= bb[0]) fbOpUnknown(bb[0], bb[1], bb[2] - bb[0] + 1, bb[3] - bb[1] + 1);
  // three sparkles round the head at the peak, each kept on the glass
  if (t >= f0 && t < f0 + LIFE_SHIMMER_FLASH_MS) {
    // beside the head, not on it: a yellow cross over a yellow creature vanishes
    const int sp[3][3] = { { gPetBox.w + 10, 8, 5 }, { -10, 24, 4 }, { gPetBox.w / 2, -10, 4 } };
    for (int i = 0; i < 3; i++) {
      int sx = gPetBox.x + sp[i][0], sy = gPetBox.y + sp[i][1], rr = sp[i][2];
      if (sy - rr < PET_TOP_MIN - 14) sy = PET_TOP_MIN - 14 + rr;
      int dx = sx - 233, dy = sy - 233;
      if ((dx * dx + dy * dy) > (229 - rr) * (229 - rr)) continue;
      gfx->fillRect(sx - rr, sy - 1, 2 * rr + 1, 3, C565(0xff, 0xe0, 0x70));
      gfx->fillRect(sx - 1, sy - rr, 3, 2 * rr + 1, C565(0xff, 0xe0, 0x70));
    }
  }
  gLifeSeen[LB_SHIMMER]++;
}

// ---- the pet, when one of these has the say: called from drawPetPMD's happy branch ----
// Returns true when it drew the creature.
bool lifePetOverride(uint32_t now) {
  if (lifeReacting()) {
    uint32_t t = now - gReact.at;
    uint8_t i = t < gReact.len[0] ? 0 : 1;
    if (i == 1) t -= gReact.len[0];
    lifePetAct(gReact.act[i], (int)beh.x, t, gReact.act[i] == PMD_IDLE);
    return true;
  }
  if (gShyUntil && (int32_t)(gShyUntil - now) > 0) {   // shy: one step back
    float u = 1.0f - (float)(gShyUntil - now) / LIFE_SHY_STEP_MS;
    beh.x = gShyFromX - LIFE_SHY_STEP_PX * u;
    beh.targetX = beh.x;
    drawPetAct(pmd, pmd.has(PMD_WALKL) ? PMD_WALKL : PMD_IDLE, (int)beh.x, now, true, false);
    gLifeSeen[LB_TEMPER]++;
    return true;
  }
  gShyUntil = 0;
  if (gLookUntil && (int32_t)(gLookUntil - now) > 0) {   // looking toward a tap: WALK frame 0, held
    uint8_t a = gLookRight ? PMD_WALKR : PMD_WALKL;
    if (!pmd.has(a)) a = PMD_IDLE;
    drawPetAct(pmd, a, (int)beh.x, 0, false, false);
    gLifeSeen[LB_LOOK]++;
    return true;
  }
  gLookUntil = 0;
  if (gNapUntil && (int32_t)(gNapUntil - now) > 0 && pmd.has(PMD_SLEEP)) {   // lazy: a short nap
    drawPetAct(pmd, PMD_SLEEP, (int)beh.x, now, true, false);
    gLifeSeen[LB_TEMPER]++;
    return true;
  }
  gNapUntil = 0;
  return false;
}

// ---- persistence (LIFE_NVS_NS, never the save) ----
void lifeLoad() {
  gLifeLoaded = true;
  Preferences p;
  if (p.begin(LIFE_NVS_NS, true)) {
    LifeDay d;
    if (p.getBytesLength(LIFE_KEY_DAY) == sizeof(LifeDay) && p.getBytes(LIFE_KEY_DAY, &d, sizeof d) == sizeof d && d.ver == LIFE_VER)
      gLifeDay = d;
    LifeAnniv a;
    if (p.getBytesLength(LIFE_KEY_ANNIV) == sizeof(LifeAnniv) && p.getBytes(LIFE_KEY_ANNIV, &a, sizeof a) == sizeof a)
      gLifeAnniv = a;
    p.end();
  }
}
static void lifePut(const char *key, const void *v, size_t n) {
  if (nvsLowOnSpace()) return;   // never the write that fills NVS (see nvsinfo.cpp)
  Preferences p;
  if (!p.begin(LIFE_NVS_NS, false)) return;
  p.putBytes(key, v, n);
  p.end();
}
void lifeSaveDay() { lifePut(LIFE_KEY_DAY, &gLifeDay, sizeof gLifeDay); }
void lifeSaveAnniv() { lifePut(LIFE_KEY_ANNIV, &gLifeAnniv, sizeof gLifeAnniv); }

// ---- events from the rest of the sketch ----
void lifeOnTap() {   // any tap on home
  gNapUntil = 0;
}
void lifeOnPetTap() {
  uint32_t now = millis();
  gShyTaps[gShyAt] = now; gShyAt = (gShyAt + 1) % LIFE_SHY_TAPS;
  uint32_t oldest = gShyTaps[gShyAt];   // the 5th tap back
  bool burst = oldest && now - oldest <= LIFE_SHY_WINDOW_MS;
  if (burst && lifeTemperNow() == TEMPER_SHY && pmd.has(PMD_WALKL)) {
    gShyFromX = beh.x;
    gShyUntil = now + LIFE_SHY_STEP_MS;
    gReact.steps = 0;
    for (auto &t : gShyTaps) t = 0;
    return;   // the heart still shows: caress() already ran
  }
  static const uint8_t pet_[] = { PMD_NOD, PMD_HOP, PMD_IDLE };
  if (!gShyUntil) lifeReact(pet_, 3, 1, PMD_IDLE);
}
// Returns true when it turned: the tap changed the screen, so it makes its sound
// (sound_test: a tap that changes the screen plays exactly one).
bool lifeOnSceneTap(int16_t x, int16_t y) {
  if (pet.isEgg() || pet.sleeping || pet.mood() != MOOD_HAPPY || !pmd.loaded) return false;
  gLookRight = x > (int)beh.x;
  gLookUntil = millis() + LIFE_LOOK_MS;   // a second tap restarts the hold; nothing queues
  return true;
}
void lifeOnFeed(uint8_t color, bool loved) {
  gDreamBerry = true; gDreamBerryCol = color;
  if (loved) { extern bool gFavHopDue; gFavHopDue = true; }
}
bool gFavHopDue = false;
uint8_t gBattleReact = 0;   // 1 won, 2 lost: played when home shows next
void lifeOnBattleEnd(bool won, int8_t trainer, uint8_t region, bool link) {
  gBattleReact = won ? 1 : 2;
  if (!won || !pet.clockKnown()) return;
  const uint16_t today = (uint16_t)(pet.lastSeenEpoch / 86400);
  const uint8_t badge = (trainer >= 0 && trainer < 8 && !link) ? (uint8_t)trainer : 0xFF;
  // a plain win later the same day keeps the day's new badge (v13q)
  if (badge == 0xFF && gLifeDay.wonDay == today && gLifeDay.wonBadge != 0xFF) return;
  gLifeDay.wonDay = today;
  gLifeDay.wonRegion = region;
  gLifeDay.wonBadge = badge;
  if (gLifeDay.wonBadge != 0xFF) gDreamBadge = true;
  lifeSaveDay();
}
void lifeOnScreen(bool on) {
  if (!on) {   // nothing survives a screen-off
    lifeVisitorClear();
    gEmote = EMO_NONE; gReact.steps = 0; gNapUntil = gLookUntil = gShyUntil = 0;
    return;
  }
  gLifeWakeAt = millis();
  if (!pet.sleeping && !pet.isEgg() && pet.mood() == MOOD_SAD) lifeEmote(EMO_SWEAT);   // missed: sweat, never anger
}

// The battery yawn: a slow breath (BREATH, else IDLE) and the low-battery bubble.
void lifeYawn() {
  static const uint8_t c[] = { PMD_BREATH, PMD_IDLE };
  lifeReact(c, 2, 1, PMD_IDLE);
  lifeEmote(EMO_BATTERY);
}
// The berry ask: it stands and thinks of its favourite, in that berry's colour.
void lifeBerryAsk() {
  gEmoteBerry = pet.lovesBerry(0) ? 0 : pet.lovesBerry(1) ? 1 : 2;
  lifeEmote(EMO_BERRY);
}

// Every loop: the clocks, the caps, the rolls. Draws nothing.
void lifeTick(uint32_t now) {
  static uint32_t last = 0, lastCheck = 0;
  static int lastLevel = -1;
  static int16_t lastSpecies = -2;
  if (!gLifeLoaded) { lifeLoad(); gLifeRng.seed(rtcEpoch() ^ 0xA5A5F00Du); gLifeWakeAt = now; }
  uint32_t dt = last ? now - last : 0;
  last = now;
  if (!screenOff && dt < 1000) gLifeOnMs += dt;
  bool clk = pet.clockKnown();
  uint16_t today = clk ? (uint16_t)(pet.lastSeenEpoch / 86400) : 0;
  if (clk && gLifeDay.day != today) { lifeRollover(gLifeDay, today); lifeSaveDay(); }
  if (gLifeDay.wonDay && clk && (gLifeDay.wonDay != today || pet.sleeping)) { gLifeDay.wonDay = 0; lifeSaveDay(); }
  // the level is tracked with the screen off too, so a level gained in the
  // dark is not celebrated as if it happened in front of you
  int lv = pet.isEgg() ? -1 : pet.level();
  if (pet.speciesId != lastSpecies) { lastSpecies = pet.speciesId; lastLevel = lv; }
  bool levelUp = lv == lastLevel + 1;
  lastLevel = lv;
  if (screenOff) return;

  bool home = uiCurrentScreen() == SCR_MAIN && !pet.awaitingStarter();
  bool awake = !pet.isEgg() && !pet.sleeping && pet.ceremony == CER_NONE && !pet.evolving();
  PetMood mood = pet.mood();

  // the visitor leaves when the screen dims, it sleeps, or after 10 minutes
  if (gVis.on && (dimStage >= 1 || pet.sleeping || now - gVis.t0 >= LIFE_VISIT_MAX_MS)) lifeVisitorLeave();
  // the pet keeps to its side: it steps left when it stands in the visitor's way
  if (gVis.on && gVis.phase != 2 && home && awake && !lifeReacting() && beh.mode != 1 && pmd.loaded) {
    int lim = petClampX(petFitFor(pmd), lifeVisitPetX());
    if (beh.x > lim + 3) { beh.mode = 1; beh.targetX = lim; beh.t0 = now; beh.until = now + 15000; }
  }
  if (gVis.on && gVis.phase == 1 && !gVis.greeted && home) {
    gVis.greeted = true;
    gLookRight = true; gLookUntil = now + 1200;   // it faces the newcomer ..
    lifeEmote(EMO_EXCL);                           // .. once, for 1.2 s
  }

  // a level up seen happen (+1, not a jump): HOP and a note; ready to evolve: "!"
  if (levelUp && home && awake) {
    if (pet.wantEvolveButton()) {
      static const uint8_t c[] = { PMD_POSE, PMD_HOP };
      lifeReact(c, 2, 2, PMD_IDLE); lifeEmote(EMO_EXCL);
    } else {
      static const uint8_t c[] = { PMD_HOP };
      lifeReact(c, 1, 2, PMD_IDLE); lifeEmote(EMO_NOTE);
    }
  }

  if (!home || !awake) return;
  // home again after a fight
  if (gBattleReact) {
    if (gBattleReact == 1) {
      static const uint8_t c[] = { PMD_POSE, PMD_HOP };
      lifeReact(c, 2, 2, PMD_IDLE); lifeEmote(EMO_NOTE);
      gVicPoseAt = now;
    } else {
      static const uint8_t c[] = { PMD_HURT };
      lifeReact(c, 1, 1, PMD_IDLE); lifeEmote(EMO_SWEAT);
    }
    gBattleReact = 0;
  }
  // its favourite berry, eaten: a hop and a note
  if (gFavHopDue && !pet.eating()) {
    gFavHopDue = false;
    static const uint8_t c[] = { PMD_HOP };
    lifeReact(c, 1, 1, PMD_IDLE); lifeEmote(EMO_NOTE);
  }
  // victory day: POSE then HOP, at most every 3 minutes
  if (lifeVictoryToday() && mood == MOOD_HAPPY && !lifeReacting() && now - gVicPoseAt >= LIFE_VICTORY_GAP_MS) {
    gVicPoseAt = now;
    static const uint8_t c[] = { PMD_POSE, PMD_HOP };
    lifeReact(c, 2, 1, PMD_HOP);
  }
  // the shimmer's own clock: every 45 s +- 10 s while it is due
  if (lifeShimmerAllowed() && mood == MOOD_HAPPY) {
    if (!gShimNext) gShimNext = now + LIFE_SHIMMER_EVERY_MS - LIFE_SHIMMER_JIT_MS + gLifeRng.next() % (2 * LIFE_SHIMMER_JIT_MS + 1);
    if ((int32_t)(now - gShimNext) >= 0) {
      gShimOn = true; gShimAt = now;
      gShimNext = now + LIFE_SHIMMER_EVERY_MS - LIFE_SHIMMER_JIT_MS + gLifeRng.next() % (2 * LIFE_SHIMMER_JIT_MS + 1);
    }
  } else gShimNext = 0;

  bool busy = uiSaying() || celebrating() || uiGreetHopping() || lifeGiftUp() || lifeDreaming() ||
              feedMenuUntil || choiceKind || bathUntil || partyBannerUntil || releaseConfirm || menuOpen;
  // anniversaries: the first look on or after the day
  if (!busy && mood != MOOD_SAD) {
    uint16_t st = gLifeAnniv.start;
    uint32_t days = lifeDaysWith(gLifeAnniv, today);
    if (st != gLifeAnniv.start) lifeSaveAnniv();
    uint16_t due = clk ? lifeAnnivDue(gLifeAnniv, days) : 0;
    if (due) { gLifeAnniv.day = due; lifeSaveAnniv(); lifeAnnivFire(due); return; }
  }

  if (now - lastCheck < LIFE_CHECK_MS) return;
  lastCheck = now;
  uint32_t sinceTap = msSince(now, lastInteract), sinceWake = now - gLifeWakeAt;
  uint32_t epoch = pet.lastSeenEpoch;
  uint8_t hour = (uint8_t)((epoch / 3600) % 24);
  // a visitor
  if (!gVis.on) {
    LifeVisitCtx c;
    c.home = home; c.screenOn = !screenOff; c.dimmed = dimStage >= 1; c.clockKnown = clk; c.hour = hour;
    c.msSinceTap = sinceTap; c.msSinceWake = sinceWake;
    c.asleep = pet.sleeping; c.egg = pet.isEgg(); c.evolving = pet.evolving(); c.evoReady = pet.wantEvolveButton();
    c.ceremony = pet.ceremony != CER_NONE; c.sad = mood == MOOD_SAD; c.busy = busy || lifeReacting();
    if (lifeVisitEligible(c) && lifeVisitRoll(gLifeDay, epoch, hour, gLifeRng.next()) && lifeVisitStart()) {
      lifeVisitCount(gLifeDay, epoch);
      lifeSaveDay();
      return;
    }
  }
  if (busy || gVis.on || mood != MOOD_HAPPY || dimStage >= 1 || lifeReacting() || !clk) return;
  // a gift: good care, a minute after the hello, once a day
  if (pet.lowestStat() >= LIFE_GIFT_CARE_MIN && sinceWake >= LIFE_GIFT_AFTER_WAKE_MS &&
      lifeGiftRoll(gLifeDay, pet.bond, gLifeRng.next())) {
    int pick = lifeGiftPick(bag.count(IT_POKEBALL), bag.count(IT_POTION), BAG_STACK_MAX);
    gLifeDay.gifts++;            // given or skipped, today's chance is spent
    if (pick >= 0) { gLifeDay.flags |= LF_FIRST_GIFT; lifeGiftStart(pick == 0 ? IT_POKEBALL : IT_POTION); }
    lifeSaveDay();
    return;
  }
  // the unprompted two share one budget: a yawn when the battery is low, else
  // now and then its favourite berry
  if (!lifeUnpromptedOk(gLifeUnpromptedAny, gLifeOnMs, gLifeUnpromptedAt)) return;
  if (lifeYawnOk(batPercent(), batCharging())) {
    lifeYawn();
    gLifeUnpromptedAny = true; gLifeUnpromptedAt = gLifeOnMs;
    return;
  }
  if (lifeBerryAskOk(gLifeDay, pet.berryKnown, pet.fullness) && gLifeRng.next() % LIFE_ASK_ODDS == 0) {
    lifeBerryAsk();
    gLifeDay.berryAsks++;
    lifeSaveDay();
    gLifeUnpromptedAny = true; gLifeUnpromptedAt = gLifeOnMs;
  }
}

// Over the creature, before the tray: the shimmer, the victory badge, the gift,
// the confetti and the one bubble. (The visitor is drawn before the creature.)
void lifeDrawHome(uint32_t now) {
  if (pet.isEgg() || pet.ceremony != CER_NONE || pet.evolving()) return;
  lifeDrawShimmer(now);
  lifeDrawVictory(now);
  lifeDrawGift(now);
  lifeDrawConfetti(now);
  lifeDrawEmote(now);
}

// Where the creature stands, for the tests: the middle of its last drawn box.
int lifePetCX() { return gPetBox.w > 0 ? gPetBox.x + gPetBox.w / 2 : CX; }
int lifePetCY() { return gPetBox.w > 0 ? gPetBox.y + gPetBox.h / 2 : 240; }
int lifePetTop() { return gPetBox.w > 0 ? gPetBox.y : 0; }
int lifePetBottom() { return gPetBox.w > 0 ? gPetBox.y + gPetBox.h : 0; }

// LIFE on the console: the day's caps and what has surfaced since boot.
void lifePrint() {
  Serial.printf("LIFE day=%u visits=%u last=%lu asks=%u gifts=%u flags=%u won=%u/%u/%u anniv=%u temper=%u onms=%lu vis=%d\n",
                gLifeDay.day, gLifeDay.visits, (unsigned long)gLifeDay.lastVisitEpoch, gLifeDay.berryAsks,
                gLifeDay.gifts, gLifeDay.flags, gLifeDay.wonDay, gLifeDay.wonRegion, gLifeDay.wonBadge,
                gLifeAnniv.day, lifeTemperNow(), (unsigned long)gLifeOnMs, (int)lifeVisitorDex());
  Serial.print("LIFE seen");
  for (int i = 0; i < LB_COUNT; i++) Serial.printf(" %s=%lu", LIFE_B_NAME[i], (unsigned long)gLifeSeen[i]);
  Serial.println();
}

// A tap on the visitor: it is a wild fight, through the WILD screen's own
// EASY path (the bag, the catch, a full box) with this species.
bool lifeVisitBattle() {
  int16_t dex = gVis.dex;
  lifeVisitorClear();
  gWildForceDex = dex;
  bool ok = startWildBattle(currentExploreRegion(), false);
  gWildForceDex = 0;
  return ok;
}

// sprite animado desde la SD: zoom entero por pixel, frames a su ritmo
void drawPetSD() {
  int s = mon.scale;
  int w = mon.w * s, h = mon.h * s;
  int x = CX - w / 2;
  int y = PET_CY - h / 2;

  bool sil = false;
  if (pet.evolving()) {
    sil = (millis() / 300) % 2;
  } else if (pet.mood() == MOOD_HAPPY && (millis() / 500) % 2) {
    y -= 6;  // saltito
  }

  uint16_t fm = mon.frameMs ? mon.frameMs : 100;
  uint16_t fi = pet.sleeping ? 0 : (millis() / fm) % mon.frames;
  const uint8_t *fr = mon.data + (uint32_t)fi * mon.w * mon.h;
  for (int r = 0; r < mon.h; r++) {
    const uint8_t *row = fr + r * mon.w;
    for (int c = 0; c < mon.w; c++) {
      uint8_t idx = row[c];
      if (idx == 0xFF) continue;
      gfx->fillRect(x + c * s, y + r * s, s, s, sil ? INK_K : mon.pal[idx]);
    }
  }

  // emotes en vez de expresiones (los sprites importados no tienen anclas)
  if (pet.showHeart()) drawMap(SPR_HEART, 32, x + w - 30, y - 50, 2, false);
}

// ojo cerrado: borra el ojo 3x4 y dibuja el parpado
void overlayEye(const Species &sp, int x, int y, int s, int col) {
  gfx->fillRect(x + col * s, y + sp.eyeRow * s, 3 * s, 4 * s, sp.bodyColor);
  gfx->fillRect(x + col * s, y + (sp.eyeRow + 2) * s, 3 * s, s, INK_K);
}

// borra la sonrisa base y pinta boca abierta (comer) o ceno (triste)
void overlayMouth(const Species &sp, int x, int y, int s, bool open) {
  int mc = sp.mouthCol, mr = sp.mouthRow;
  gfx->fillRect(x + (mc - 3) * s, y + mr * s, 7 * s, 2 * s, sp.bodyColor);
  if (open) {
    gfx->fillRect(x + (mc - 2) * s, y + mr * s, 5 * s, 2 * s, INK_K);
  } else {
    gfx->fillRect(x + (mc - 2) * s, y + mr * s, 5 * s, s, INK_K);
    gfx->fillRect(x + (mc - 3) * s, y + (mr + 1) * s, s, s, INK_K);
    gfx->fillRect(x + (mc + 3) * s, y + (mr + 1) * s, s, s, INK_K);
  }
}

// The poops sat at x 36.., y 244 -- under the left side tab since v11. They go
// in a row at the creature's feet instead, which is where a mess is anyway.
#define POOP_Y 250
void drawPoops() {
  int n = pet.poops > 3 ? 3 : pet.poops;
  for (int i = 0; i < n; i++) {
    int x = (i == 0) ? 110 : (i == 1) ? 292 : 150;
    drawMap(SPR_POOP, 32, x, POOP_Y + (i == 2 ? 10 : 0), 2, false);
  }
}

// The four care stats, on the panel's RIM.
//
// They were 2x2 bars across y 318..361 -- four 100 px tracks laid over the
// widest part of the circle, which is the one place a round panel has room to
// spare, while the home row below them had to make do with 60 px icons. An arc
// lives where no rectangular layout can put anything at all.
//
// Colour still means SEVERITY, exactly as the bars did; the label says which
// stat it is. The gap at 12 o'clock is for the name, and the arcs stop short of
// +-102 degrees so the ends stay clear of the poop row on the left.
#define CARE_R 216        // the track's radius
#define CARE_W 12         // and its thickness
#define CARE_LBL_R 190    // labels hug the track rather than floating mid-field
static const int16_t CARE_ARC[4][2] = {
  { -108, -82 }, { -78, -52 }, { 52, 78 }, { 82, 108 },
};
// One hue each. Four arcs in the same colour are four arcs you have to read the
// labels of; and the severity colours they used to share were 1.64:1 against
// their own groove, so the filled part barely differed from the empty part.
static const uint16_t CARE_COL[4] = {
  UI_CARE_FOOD, UI_CARE_JOY, UI_CARE_ENE, UI_CARE_HYG,
};
#define CARE_LOW 25       // below this the LABEL carries the warning

int uiCareArcTop(int i) {
  if (i < 0 || i >= 4) return -1;
  int top = 466;
  for (int a = CARE_ARC[i][0]; a <= CARE_ARC[i][1]; a++) {
    float rad = ((float)a - 90.0f) * 0.01745329f;
    int y = CY + (int)(sinf(rad) * CARE_R) - CARE_W / 2;
    if (y < top) top = y;
  }
  return top;
}

// A point on the middle of care arc i's track at fraction f (0..1) of its
// length, and the colour the filled part is drawn in: scene_test reads the
// pixel there over every painted scene.
void uiCareArcProbe(int i, float f, int *x, int *y, uint16_t *fill, uint16_t *track) {
  float a = CARE_ARC[i][0] + (CARE_ARC[i][1] - CARE_ARC[i][0]) * f;
  float rad = (a - 90.0f) * 0.01745329f;
  *x = CX + (int)lroundf(cosf(rad) * CARE_R);
  *y = CY + (int)lroundf(sinf(rad) * CARE_R);
  *fill = CARE_COL[i];
  *track = UI_TRACK;
}

int uiHeaderNameBottom() { return HEADER_NAME_Y + HEADER_NAME_H; }

// A care label's text box. JOY and ENE sit at the middle of their arcs. FOOD
// and HYG straddle 9 and 3 o'clock, where the side tabs are, so theirs go
// BELOW the tab: the top 4 px under the tab's hit rect (12 px under the drawn
// tab), on a radius that keeps them off their own arc. layout_test holds every
// label out of both tabs' hit rects with >= 8 px to the drawn tab.
#define CARE_LBL_LOW_R 172
void uiCareLabelRect(int i, const char *label, int *x, int *y, int *w, int *h) {
  int a0 = CARE_ARC[i][0], a1 = CARE_ARC[i][1];
  int cx, cy;
  if (i == 0 || i == 3) {
    cy = NAV_TAB_Y + NAV_TAB_H + 4 + 8;    // centre: top = hit rect bottom + 4
    float dy = (float)(cy - CY);
    int dx = (int)sqrtf((float)(CARE_LBL_LOW_R * CARE_LBL_LOW_R) - dy * dy);
    cx = i == 0 ? CX - dx : CX + dx;
  } else {
    float mid = ((float)(a0 + a1) / 2.0f - 90.0f) * 0.01745329f;
    cx = CX + (int)(cosf(mid) * CARE_LBL_R);
    cy = CY + (int)(sinf(mid) * CARE_LBL_R);
  }
  *w = (int)strlen(label) * 12;
  *h = 16;
  *x = cx - *w / 2;
  *y = cy - 8;
}
// v13p: a care label's plate as drawn (drawCareArc: the label by its index,
// padded by uiPlateText). The visitor's walk routes over the HYG one.
void uiCareLabelPlateRect(int i, int *x, int *y, int *w, int *h) {
  static const StrId L[4] = { S_BAR_FOOD, S_BAR_JOY, S_BAR_ENE, S_BAR_HYG };
  const char *label = T(L[i & 3]);
  int lx, ly, lw, lh; uiCareLabelRect(i & 3, label, &lx, &ly, &lw, &lh);
  uiPlateTextRect(lx, ly, (int)strlen(label), 2, x, y, w, h);
}

// v13p2: draw something at a strength: uiFadeBegin keeps the pixels of a small
// rect, the caller draws over them, and uiFadeEnd(a) mixes a/16 of the new
// drawing with 16-a of what was there. The blend writes the canvas itself, so
// it reports to the tile tracker (fbOp tag 25).
#define FADE_MAX_PX (120 * 32)
static uint16_t gFadeKeep[FADE_MAX_PX];
static int gFadeX, gFadeY, gFadeW, gFadeH;
bool uiFadeBegin(int x, int y, int w, int h) {
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb || w <= 0 || h <= 0 || w * h > FADE_MAX_PX || x < 0 || y < 0 || x + w > 466 || y + h > 466) return false;
  gFadeX = x; gFadeY = y; gFadeW = w; gFadeH = h;
  for (int r = 0; r < h; r++) memcpy(gFadeKeep + r * w, fb + (size_t)(y + r) * 466 + x, (size_t)w * 2);
  return true;
}
void uiFadeEnd(int a) {
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb) return;
  if (a < 0) a = 0; if (a > 16) a = 16;
  const int b = 16 - a;
  fbOp(gFadeX, gFadeY, gFadeW, gFadeH, 25, (uint32_t)a, 0, false);
  for (int r = 0; r < gFadeH; r++) {
    uint16_t *row = fb + (size_t)(gFadeY + r) * 466 + gFadeX; const uint16_t *k = gFadeKeep + r * gFadeW;
    for (int c = 0; c < gFadeW; c++) {
      uint16_t n = row[c], o = k[c];
      if (n == o) continue;
      int cr = (((n >> 11) & 31) * a + ((o >> 11) & 31) * b) >> 4;
      int cg = (((n >> 5) & 63) * a + ((o >> 5) & 63) * b) >> 4;
      int cb = ((n & 31) * a + (o & 31) * b) >> 4;
      row[c] = (uint16_t)((cr << 11) | (cg << 5) | cb);
    }
  }
}

static void drawCareArc(int i, const char *label, uint8_t val) {
  int a0 = CARE_ARC[i][0], a1 = CARE_ARC[i][1];
  uiArc(CX, CY, CARE_R, a0, a1, CARE_W, UI_TRACK);
  if (val) uiArc(CX, CY, CARE_R, a0, a0 + (a1 - a0) * val / 100, CARE_W, CARE_COL[i]);
  int lx, ly, lw, lh;
  uiCareLabelRect(i, label, &lx, &ly, &lw, &lh);
  // v13p2: the HYG label makes way for a visitor walking past (fix C)
  int fade = i == 3 ? uiHygLabelFade() : 16;
  if (fade <= 0) return;
  int px, py, pw, ph; uiPlateTextRect(lx, ly, (int)strlen(label), 2, &px, &py, &pw, &ph);
  bool part = fade < 16 && uiFadeBegin(px, py, pw, ph);
  uiPlateText(lx, ly, (int)strlen(label), 2, val < CARE_LOW ? UI_TEXT_BAD : inkColor());
  gfx->setTextColor(val < CARE_LOW ? UI_TEXT_BAD : inkColor());
  gfx->setTextSize(2);
  gfx->setCursor(lx, ly);
  gfx->print(label);
  if (part) uiFadeEnd(fade);
}

void drawBars() {
  drawCareArc(0, T(S_BAR_FOOD), pet.fullness);
  drawCareArc(1, T(S_BAR_JOY), pet.joy);
  drawCareArc(2, T(S_BAR_ENE), pet.energy);
  drawCareArc(3, T(S_BAR_HYG), pet.hygiene);
}

void drawButtons() {
  for (int i = 0; i < BTN_COUNT; i++) {
    bool off = uiButtonDisabled(i);   // durmiendo solo funciona LUZ
    int tcx, tcy, half, isz; careTile(i, &tcx, &tcy, &half, &isz);
    int bx = tcx - half, by = tcy - half, rad = 16;
    // v13l: asleep, every tile is a flat dark plate with no rim. It used to be
    // an empty outline over the tray, which read as faded boxes every night.
    if (pet.sleeping) gfx->fillRoundRect(bx, by, 2 * half, 2 * half, rad, uiSleepTileFill());
    else {
      gfx->fillRoundRect(bx, by, 2 * half, 2 * half, rad, UI_WHITE);
      gfx->drawRoundRect(bx, by, 2 * half, 2 * half, rad, inkColor());
    }
    // v13: 3x (48 px of map), not 2x: the glyph filled 29-37% of its 72 px
    // tile and read as a small mark in a big box; the anchor is about half
    int ix = tcx - 8 * isz, iy = tcy - 8 * isz;
    // the food choice: the same white tile, holding a food instead (v13d)
    const char *const *icon = (feedMenuUntil && !off) ? FEED_ICONS[i] : buttons[i].icon;
    // v13d: a disabled tile keeps its picture, in the disabled ink. Empty
    // outlines left a pre-reader four identical boxes and no way to tell
    // which one was which -- the rule the battle gate set for the link BAG.
    if (off) drawMapTint(icon, 16, ix, iy, isz, uiDisabledInk());
    else drawMap(icon, 16, ix, iy, isz, false);
  }
}

// The one disabled ink: UI_DISABLED_TEXT on the light plates, and on the
// night tray (the only place a care tile is disabled: asleep) a soft grey,
// dimmed, still a picture a pre-reader can name. v13q: #9ca2bd, 5.1:1 on the
// sleeping tile's plate (the house floor for text and icons is 4.5:1; the
// old #8a90a8 was 4.2:1). v13q_test measures it; the awake ink stays brighter.
#define UI_TILE_SLEEP 0x2989      // #2a3048: the sleeping tile, one step above the tray
#define UI_TILE_SLEEP_INK 0x9D17  // #9ca2bd
uint16_t uiSleepTileFill() { return UI_TILE_SLEEP; }
uint16_t uiDisabledInk() { return gNight ? UI_TILE_SLEEP_INK : UI_DISABLED_TEXT; }

// A map drawn in ONE colour: every non-transparent pixel in `col`, the
// outline included, so a disabled picture is still the same shape.
void drawMapTint(const char *const *map, int n, int x, int y, int s, uint16_t col) {
  for (int r = 0; r < n; r++)
    for (int c = 0; c < n; c++)
      if (map[r][c] != '.') gfx->fillRect(x + c * s, y + r * s, s, s, col);
}

const char *eggMsg() {
  switch (pet.eggCracks()) {
    case 0: return T(S_EGG_TOUCH);
    case 1: return T(S_EGG_MOVES);
    default: return T(S_EGG_ALMOST);
  }
}

const char *statusMsg() {
  if (pet.evolving()) return T(S_EVOLVING);
  if (bathUntil) return "Splish splash!";  // onomatopeya universal
  if (pet.sleeping || pet.drowsy()) return "Zzz...";
  if (pet.eating()) return T(S_EATING);
  if (pet.showHeart()) return T(S_LIKES);
  if (pet.fullness < 25) return T(S_HUNGRY);
  if (pet.hygiene < 25) return T(S_NEEDS_BATH);
  if (pet.energy < 25) return T(S_EXHAUSTED);
  if (pet.joy < 25) return T(S_SAD);
  if (pet.weight > 60) return T(S_CHUBBY);
  if (pet.shiny && pet.ageMinutes < 15) return T(S_IS_SHINY);
  return T(S_HAPPY);
}

// dibuja un mapa de n x n pixeles escalado; silhouette=true lo pinta en tinta
// An 8bpp indexed avatar, same shape as the badge art: 0xFF is transparent.
// No rim: the picker's tile is light enough for every character (see
// AVP_TILE_BG), and on the cream player card a rim only showed as a halo.
void drawAvatar(uint8_t which, int x, int y, int s) {
  const AvatarArt &a = AVATARS[which % AVATAR_COUNT];
  for (int r = 0; r < AVATAR_PX; r++)
    for (int c = 0; c < AVATAR_PX; c++) {
      uint8_t v = a.idx[r * AVATAR_PX + c];
      if (v == 0xFF) continue;
      gfx->fillRect(x + c * s, y + r * s, s, s, a.pal[v]);
    }
}

void drawMap(const char *const *map, int n, int x, int y, int s, bool silhouette) {
  for (int r = 0; r < n; r++) {
    for (int c = 0; c < n; c++) {
      char ch = map[r][c];
      if (ch == '.') continue;
      gfx->fillRect(x + c * s, y + r * s, s, s, silhouette ? INK_K : spriteColor(ch));
    }
  }
}
