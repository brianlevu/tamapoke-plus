// Letting a banked creature go for good, from the party and from the box.
//
// This is an IRREVERSIBLE action reached by a tap on a round panel, which is the
// exact shape CLAUDE.md section 4 warns about, so what is pinned here is not
// "does release work" but the things that make it safe:
//
//   * RELEASE never acts on the first tap -- it arms a confirm, and since v11
//     the confirm asks TWICE, with YES in a different place each time
//   * NO really cancels, and the creature is still there afterwards
//   * the confirm is MODAL: a tap that would otherwise hit a move row underneath
//     it does nothing, rather than falling through to the picker
//   * a released creature is gone from BOTH the party and the box, not quietly
//     pushed from one into the other
//   * any half-finished box swap is disarmed, so nothing is left pointing at a
//     slot whose creature no longer exists
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "party.h"
#include <cstdio>
#include <cstring>
#include <chrono>
#include <thread>
uint32_t g_seed=1234; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX=0,g_touchY=0; volatile bool g_touchDown=false;
void FakeESP::restart(){exit(0);}
int FakeSerial::available(){return 0;}
String FakeSerial::readStringUntil(char){return String("");}
void setup(); void loop(); void render();
void partyTap(int16_t,int16_t); void boxTap(int16_t,int16_t);
uint8_t uiCurrentScreen();
extern const char *const SCREEN_NAME[];
extern uint8_t dimStage;
extern uint8_t releaseStep;
void uiReleaseRects(uint8_t step, int *yesX, int *noX, int *y, int *w, int *h);
void uiSheetBtnRect(bool left, int *x, int *y, int *w, int *h);
int uiMenuRowCenterY(int i);
extern Pet pet;
extern bool partyOpen, boxOpen, movePickOpen, releaseConfirm;
extern uint8_t partyDetail, boxDetail, boxSwapFrom, boxSel;

static int bad=0;
static void ck(bool ok,const char*w){printf("%s  %s\n",ok?"PASS":"FAIL",w); if(!ok)bad++;}

// Geometry taken from the sketch's own constants rather than copied as numbers:
// a test that restates the layout drifts from it and then proves nothing. This
// file used to do exactly that -- PCELL_X/Y were the 2x3 grid's literals, so
// every party tap missed once the slots became a ring.
void partySlotPos(int i, int *cx, int *cy);
static int SLOT_X(int i){ int x, y; partySlotPos(i, &x, &y); return x; }
static int SLOT_Y(int i){ int x, y; partySlotPos(i, &x, &y); return y; }
// v13k: the box is two shelves now, with its own slot rects (boxSlotRect)
void boxSlotRect(int i, int *x, int *y, int *w, int *h);
static int BOX_X(int i){ int x, y, w, h; boxSlotRect(i, &x, &y, &w, &h); return x + w / 2; }
static int BOX_Y(int i){ int x, y, w, h; boxSlotRect(i, &x, &y, &w, &h); return y + h / 2; }
bool monSheetBtn(int16_t,int16_t,bool);
static int sheetX(bool left){ int x,y,w,h; uiSheetBtnRect(left,&x,&y,&w,&h); return x+w/2; }
static int sheetY(){ int x,y,w,h; uiSheetBtnRect(true,&x,&y,&w,&h); return y+h/2; }
#define SHEET_L_X sheetX(true)
#define SHEET_R_X sheetX(false)
#define SHEET_BTN_Y sheetY()
// the confirm's buttons, per step: YES moves between the two
static int confX(uint8_t step, bool yes){ int yx,nx,y,w,h; uiReleaseRects(step,&yx,&nx,&y,&w,&h); return (yes?yx:nx)+w/2; }
static int confY(){ int yx,nx,y,w,h; uiReleaseRects(1,&yx,&nx,&y,&w,&h); return y+h/2; }

// handleTouch() self-gates to 50 Hz off millis(), so real time has to pass
// between polls; a tight spin is swallowed by that gate.
static void pump(int n){ for(int i=0;i<n;i++){ std::this_thread::sleep_for(std::chrono::milliseconds(30)); loop(); } }
static void tap(int x,int y){
  g_touchX=x; g_touchY=y; g_touchDown=true; emuFireInterrupt();
  pump(5);
  g_touchDown=false; emuFireInterrupt(); pump(3);
}
static void hold(int x,int y,int ms){
  g_touchX=x; g_touchY=y; g_touchDown=true; emuFireInterrupt();
  pump(ms/30);
  g_touchDown=false; emuFireInterrupt(); pump(3);
}

static PartyMon mon(int16_t dex, uint16_t lvl, const char *nick){
  PartyMon m; m.dex=dex; m.level=lvl; m.ivAtk=m.ivDef=m.ivSpe=m.ivHp=20;
  snprintf(m.nick,sizeof(m.nick),"%s",nick);
  return m;
}
static void clearAll(){
  for(int i=0;i<PARTY_SLOTS;i++) party.releaseAt(i);
  for(int i=0;i<BOX_SLOTS;i++) party.boxReleaseAt(i);
  partyOpen=boxOpen=movePickOpen=releaseConfirm=false;
  partyDetail=boxDetail=boxSwapFrom=boxSel=0;
}

int main(){
  setup();
  for(int i=0;i<4;i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);
  if (pet.isEgg() || pet.speciesId == DEX_ELLO) pet.dbgHatchAs(6,false);
  pet.ageMinutes = 60UL*40;
  while (pet.hasLearnOffer()) pet.declineLearn();

  // ---- the party sheet
  {
    clearAll();
    party.slots[0]=mon(25,30,"PIKA");
    party.save();
    partyOpen=true;
    partyTap(SLOT_X(0), SLOT_Y(0));      // open its sheet
    ck(partyDetail==1, "tapping a party slot opens its sheet");
    ck(!releaseConfirm, "with no confirm up yet");

    partyTap(SHEET_R_X, SHEET_BTN_Y);            // RELEASE
    ck(releaseConfirm, "RELEASE arms a confirm");
    ck(party.count()==1, "and does NOT act on the first tap");

    // modal: y=170 is inside the panel and over move row 1, which would open
    // the picker if the confirm leaked taps through to what is under it
    movePickOpen=false;
    partyTap(233, 170);
    ck(!movePickOpen, "the confirm is modal: a move row underneath it is inert");
    ck(party.count()==1, "and the creature is still there");

    partyTap(confX(1,false), confY());          // NO
    ck(!releaseConfirm, "NO closes the confirm");
    ck(party.count()==1 && party.slots[0].dex==25, "and keeps the creature");

    partyTap(SHEET_R_X, SHEET_BTN_Y);            // RELEASE again
    partyTap(confX(1,true), confY());            // YES
    ck(releaseConfirm && releaseStep==2 && party.count()==1, "YES once only asks again");
    partyTap(confX(1,true), confY());            // the SAME place again
    ck(!releaseConfirm && party.count()==1, "a second tap where YES was is NO, not YES");
    partyTap(SHEET_R_X, SHEET_BTN_Y);
    partyTap(confX(1,true), confY());
    partyTap(confX(2,true), confY());            // YES, in its new place
    ck(party.count()==0, "YES then YES lets it go");
    ck(party.boxCount()==0, "and it does NOT reappear in the box");
    ck(!releaseConfirm && partyDetail==0, "the sheet closes behind it");
  }

  // ---- it survives a reload: this is NVS, not just the array in memory
  {
    Party q; q.begin();
    ck(q.count()==0, "the release is persisted, not only in RAM");
  }

  // ---- the box sheet
  {
    clearAll();
    party.box[0]=mon(133,25,"EEVEE");
    party.boxSave();
    partyOpen=true; boxOpen=true;
    boxTap(BOX_X(0), BOX_Y(0));
    ck(boxDetail==1, "tapping a box slot opens its sheet");
    ck(party.count()==0, "rather than moving the creature on one tap");

    boxTap(SHEET_R_X, SHEET_BTN_Y);              // RELEASE
    ck(releaseConfirm, "RELEASE arms a confirm on the box sheet too");
    boxTap(confX(1,false), confY());
    ck(party.boxCount()==1, "NO keeps it");

    boxTap(SHEET_R_X, SHEET_BTN_Y);
    boxTap(confX(1,true), confY());
    ck(party.boxCount()==1, "one YES does not release from the box either");
    boxTap(confX(2,true), confY());
    ck(party.boxCount()==0, "YES then YES lets a boxed creature go");
    ck(party.count()==0, "and it is not pushed into the party instead");
  }

  // ---- TO PARTY still works, since the sheet replaced a direct tap
  {
    clearAll();
    party.box[0]=mon(143,40,"SNORLAX");
    party.boxSave();
    partyOpen=true; boxOpen=true;
    boxTap(BOX_X(0), BOX_Y(0));
    boxTap(SHEET_L_X, SHEET_BTN_Y);              // TO PARTY
    ck(party.count()==1 && party.slots[0].dex==143, "TO PARTY withdraws it");
    ck(party.boxCount()==0, "and the box slot is freed");
  }

  // ---- a released creature cannot leave a swap armed at an empty slot
  {
    clearAll();
    party.slots[0]=mon(25,30,"PIKA");
    party.save();
    partyOpen=true;
    partyTap(SLOT_X(0), SLOT_Y(0));
    ck(boxSwapFrom==1, "opening a sheet arms the swap side");
    partyTap(SHEET_R_X, SHEET_BTN_Y);
    partyTap(confX(1,true), confY());
    partyTap(confX(2,true), confY());
    ck(boxSwapFrom==0 && boxSel==0,
       "and releasing disarms it, so nothing points at a creature that is gone");
  }

  // ---- BRING BACK, tapped where a thumb actually lands
  //
  // Never covered before: the party section above hatches a creature, so
  // pet.isEgg() is false and BRING BACK correctly denies. With an egg waiting --
  // the state a new board is set up in -- it must work, AND it must work from
  // the panel's centre line, which is where the button used to be drawn
  // full-width and where a thumb goes by default.
  {
    clearAll();
    party.slots[0] = mon(3, 100, "");
    party.save();
    if (!pet.isEgg()) { pet.newEgg(); }
    if (pet.awaitingStarter()) pet.chooseStarter(4);
    partyOpen = true;
    partyTap(SLOT_X(0), SLOT_Y(0));
    ck(partyDetail == 1, "the sheet opens with an egg waiting");
    partyTap(233, SHEET_BTN_Y);                  // dead centre
    ck(pet.speciesId == 3, "BRING BACK works when tapped at the panel centre");
    ck(party.count() == 0, "and the creature leaves the party to become the pet");
  }

  // ---- there is no 3 s hold any more (v11)
  //
  // The hold opened "release the live pet?" over the creature, and a party
  // slot overlapping inPetZone once made it release the creature you were
  // raising (CLAUDE.md trap 1). It is gone: the live pet is released only from
  // the menu, through the same two-step confirm as the sheets.
  //
  // BOTH halves are asserted, from a known screen: a long hold does nothing,
  // AND the menu path still arms the confirm -- otherwise "the hold never
  // releases" would pass with release removed altogether.
  {
    clearAll();
    party.slots[0]=mon(25,30,"PIKA");
    party.save();
    if (pet.isEgg() || pet.speciesId == DEX_ELLO) pet.dbgHatchAs(6,false);
    while (pet.hasLearnOffer()) pet.declineLearn();
    if (pet.sleeping) pet.toggleLight();

    // Wake first: swallowGesture is (dimStage > 0 || screenOff), sampled when
    // the finger goes down, so a dimmed panel eats the hold before anything is
    // consulted. (120,420) is off every control on both screens.
    partyOpen=true;
    tap(120,420);
    ck(dimStage==0, "the panel is awake");
    ck(!strcmp(SCREEN_NAME[uiCurrentScreen()],"party"), "and the party screen is up");
    hold(SLOT_X(0), SLOT_Y(0), 3400);
    ck(!releaseConfirm, "holding a party slot does NOT open a release");

    clearAll();
    tap(120,420);
    ck(!strcmp(SCREEN_NAME[uiCurrentScreen()],"main"), "back on the main screen");
    int16_t sp = pet.speciesId;
    hold(233,200,3400);                     // the creature itself
    ck(!releaseConfirm && pet.speciesId==sp, "holding the creature 3.4 s does NOT open a release");

    tap(233,50);                            // the name band: the menu
    ck(!strcmp(SCREEN_NAME[uiCurrentScreen()],"menu"), "the name band opens the menu");
    tap(233, uiMenuRowCenterY(5));
    ck(releaseConfirm && releaseStep==1, "...whose RELEASE row is now the way to it");
    tap(confX(1,false), confY());
    ck(!releaseConfirm && pet.speciesId==sp, "and NO keeps the pet");
  }

  printf("%s\n", bad?"FAILURES":"all good");
  return bad?1:0;
}
