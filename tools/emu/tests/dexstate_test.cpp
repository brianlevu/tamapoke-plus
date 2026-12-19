// v13i: the Pokedex's three levels -- SEEN, CAUGHT, RAISED -- like the games.
//
// Driven through the real callers, not the setters: a wild encounter
// (startWildBattle), a catch (a MASTER BALL thrown from the battle bag by a
// tap), a gym leader's send-out (startTrainerBattle), and a creature made the
// live pet (Pet::switchTo). The count on the glass is read off the strip.
//
// The migration is run on tools/fixtures/golden.tpsave, a save the REAL
// firmware wrote before CAUGHT existed (a CHARIZARD raised, a PIKACHU banked
// in the party), then on a box creature with the new keys and the player
// checkpoint taken away -- the shape every board in the field is in today.
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "party.h"
#include "inventory.h"
#include "items.h"
#include "i18n.h"
#include "save.h"
#include "trainers.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

uint32_t g_seed = 0xD3C5;
FakeSerial Serial;
FakeESP ESP;
FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0;
volatile bool g_touchDown = false;
void FakeESP::restart() { exit(0); }
int FakeSerial::available() { return 0; }
String FakeSerial::readStringUntil(char) { return String(""); }

void setup();
bool startWildBattle(uint8_t region, bool hard);
void startTrainerBattle(uint8_t idx, bool hard);
void battleTap(int16_t x, int16_t y);
int btlBagCellItem(int cell);
void btlBagCellRect(int i, int *x, int *y, int *w, int *h);
void btlCellRect(int i, int *x, int *y, int *w, int *h);
const char *uiNavStripName(int t);
uint16_t regionDexRegistered(uint8_t r);
extern Pet pet;
extern Party party;
extern Inventory bag;
extern int16_t wildDex;
extern bool battleOpen, wildCaught, btlOver;
extern uint8_t btlMenu, gymRegion, btlMsgCount;

static int bad = 0;
static void ck(bool ok, const char *what) {
  printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) bad++;
}

// RAISED implies CAUGHT implies SEEN, for every species.
static bool chainHolds(const Pet &p) {
  for (int d = 1; d <= DEX_COUNT; d++) {
    if (p.isRegistered(d) && !p.isCaught(d)) return false;
    if (p.isCaught(d) && !p.isSeen(d)) return false;
  }
  return true;
}

static std::vector<uint8_t> readTpsave(const std::string &path) {
  std::vector<uint8_t> out;
  FILE *f = fopen(path.c_str(), "r");
  if (!f) return out;
  char line[512];
  while (fgets(line, sizeof line, f)) {
    if (strncmp(line, "IMPORT ", 7)) continue;
    for (char *p = line + 7; p[0] && p[1] && p[0] != '\n'; p += 2) {
      unsigned v; sscanf(p, "%2x", &v); out.push_back((uint8_t)v);
    }
  }
  fclose(f);
  return out;
}

// A fresh Pet + Party off the NVS, as a reboot does (setup() runs exactly this:
// party.begin(), pet.begin(), pet.dexAbsorbOwned(party)).
struct Reload { Pet p; Party q; };
static void reload(Reload &r) { r.q.begin(); r.p.begin(); r.p.dexAbsorbOwned(r.q); }

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  const size_t DB = sizeof(pet.dexReg);

  printf("== migration: a save the firmware wrote before CAUGHT existed\n");
  std::string here = __FILE__;
  std::string fx = here.substr(0, here.rfind('/')) + "/../../fixtures/golden.tpsave";
  std::vector<uint8_t> golden = readTpsave(fx);
  ck(golden.size() > 1000 && saveImport(golden.data(), golden.size()), "golden.tpsave imports");
  std::vector<uint8_t> raisedBefore(DB, 0);
  {
    Preferences p; p.begin("tamapoke", true);
    ck(!p.isKey("dexsn") && !p.isKey("dexcg"), "and it has no seen/caught keys (it predates them)");
    p.getBytes("dexreg", raisedBefore.data(), DB);
    p.end();
  }
  setup();
  int raisedN = 0, kept = 0;
  for (int d = 1; d <= DEX_COUNT; d++)
    if (raisedBefore[(d - 1) >> 3] & (1 << ((d - 1) & 7))) { raisedN++; if (pet.isRegistered(d)) kept++; }
  char m[200];
  snprintf(m, sizeof m, "every raised species is still raised (%d of %d)", kept, raisedN);
  ck(raisedN > 0 && kept == raisedN, m);
  int ownedN = 0, ownedOk = 0, ownedNotRaised = 0;
  for (int i = 0; i < PARTY_SLOTS; i++) {
    int16_t d = party.slots[i].dex;
    if (!d) continue;
    ownedN++;
    if (pet.isCaught(d) && pet.isSeen(d)) ownedOk++;
    if (!pet.isRegistered(d)) ownedNotRaised++;
  }
  snprintf(m, sizeof m, "every party species becomes caught and seen (%d of %d)", ownedOk, ownedN);
  ck(ownedN > 0 && ownedOk == ownedN, m);
  ck(ownedNotRaised > 0, "and a banked-but-never-raised one is NOT raised (the fixture's PIKACHU)");
  ck(chainHolds(pet), "raised -> caught -> seen holds for all 1028");
  {
    Reload a; reload(a);
    Reload b; reload(b);
    ck(!memcmp(a.p.dexSeen, pet.dexSeen, DB) && !memcmp(a.p.dexCaught, pet.dexCaught, DB) &&
       !memcmp(a.p.dexReg, pet.dexReg, DB), "a second load gives the same three bitmaps");
    ck(!memcmp(a.p.dexSeen, b.p.dexSeen, DB) && !memcmp(a.p.dexCaught, b.p.dexCaught, DB),
       "and a third (idempotent)");
  }

  printf("== migration: a creature in the BOX, keys and player checkpoint gone\n");
  {
    PartyMon m; m.dex = 133; m.level = 40;   // EEVEE, never raised in this save
    ck(!pet.isCaught(133), "EEVEE is not caught yet");
    party.box[0] = m;
    party.boxSave();
    // and a species RAISED in an old life (only its dexreg bit survives: not
    // the live pet, not banked) -- the shape most of a real Pokedex is in
    const int16_t OLD = 143;   // SNORLAX
    ck(!pet.isSeen(OLD), "SNORLAX is not seen yet");
    uint8_t reg[sizeof(pet.dexReg)]; memcpy(reg, pet.dexReg, sizeof reg);
    reg[(OLD - 1) >> 3] |= (uint8_t)(1 << ((OLD - 1) & 7));
    Preferences p; p.begin("tamapoke", false);
    p.putBytes("dexreg", reg, sizeof reg);
    p.remove("dexsn"); p.remove("dexcg"); p.remove("plyA"); p.remove("plyB");
    p.end();
    Reload r; reload(r);
    ck(r.p.isCaught(133) && r.p.isSeen(133) && !r.p.isRegistered(133),
       "a box species comes back caught and seen, not raised");
    ck(r.p.isRegistered(OLD) && r.p.isCaught(OLD) && r.p.isSeen(OLD),
       "a species raised long ago comes back raised, caught and seen");
    bool shrank = false;
    for (int d = 1; d <= DEX_COUNT; d++)
      if (pet.isCaught(d) && !r.p.isCaught(d)) shrank = true;
    ck(!shrank, "and nothing caught before is lost (the Pokedex never shrinks)");
    party.box[0] = PartyMon();
    party.boxSave();
    pet.markCaught(133);   // what setup() did for it; keep the global in step
  }

  printf("== a wild encounter marks SEEN only\n");
  uint8_t wr = 0;   // the first region whose pack is installed (explore_test does the same)
  while (wr < REGION_COUNT && !regionAvailable(wr)) wr++;
  int16_t wd = 0;
  uint16_t caught0 = pet.caughtCount();
  // roll encounters until one meets a species not seen before it began, then
  // watch THAT encounter set the bit
  for (int tries = 0; tries < 60 && !wd; tries++) {
    std::vector<uint8_t> before(pet.dexSeen, pet.dexSeen + DB);
    battleOpen = false;
    if (!startWildBattle(wr, false)) continue;
    int16_t d = wildDex;
    if (!(before[(d - 1) >> 3] & (1 << ((d - 1) & 7)))) wd = d;
  }
  snprintf(m, sizeof m, "a species never seen before is met in the wild (dex %d)", wd);
  ck(wd > 0 && battleOpen, m);
  ck(wd > 0 && pet.isSeen(wd), "meeting it marks it seen");
  ck(wd > 0 && !pet.isCaught(wd) && !pet.isRegistered(wd), "but neither caught nor raised");
  ck(pet.caughtCount() == caught0, "and the count (caught) does not move on a sighting");

  printf("== a catch marks CAUGHT, not raised\n");
  {
    bag.clear();
    bag.add(IT_MASTERBALL);
    // read "A wild X appeared!" away first, one tap per line, as a player does
    for (int i = 0; i < 8 && btlMsgCount; i++) battleTap(233, 233);
    btlMenu = 3;
    int cell = -1;
    for (int c = 0; c < 4; c++) if (btlBagCellItem(c) == IT_MASTERBALL) cell = c;
    ck(cell >= 0, "the MASTER BALL is in the battle bag");
    int x, y, w, h; btlBagCellRect(cell, &x, &y, &w, &h);   // v13k: the bag's own cells
    battleTap((int16_t)(x + w / 2), (int16_t)(y + h / 2));
    ck(wildCaught, "tapping it catches the creature");
    ck(pet.isCaught(wd) && pet.isSeen(wd), "it is caught (and seen)");
    ck(!pet.isRegistered(wd), "and NOT raised: it is in the party, not the live pet");
    ck(pet.caughtCount() == caught0 + 1, "the count went up by exactly one");
    // v13p3 ("Page only"): the strip never carries a count any more; it says
    // DEX (off its tile) and the CAUGHT count is the chooser rows' region tally
    // below. The DEX tile is the last of the seven on the ring (navalt_test's TILES)
    snprintf(m, sizeof m, "the strip names the Pokedex, no count: '%s'", uiNavStripName(6));
    ck(!strcmp(uiNavStripName(6), T(S_TAB_DEX)), m);
    ck(regionDexRegistered(regionOfDex(wd)) == pet.caughtCountIn(REGIONS[regionOfDex(wd)].lo, REGIONS[regionOfDex(wd)].hi) +
         ((regionOfDex(wd) == DEX_CUSTOM_REGION) ? pet.caughtCountIn(DEX_CUSTOM_LO, DEX_COUNT) : 0),
       "and a region's tally counts caught too");
    battleOpen = false;
  }

  printf("== switchTo marks RAISED\n");
  {
    int slot = -1;
    for (int i = 0; i < PARTY_SLOTS; i++) if (party.slots[i].dex == wd) slot = i;
    ck(slot >= 0, "the caught creature is in the party");
    if (slot >= 0) {
      PartyMon cm = party.slots[slot];
      // take its lower bits away first, so only the setter chain can put
      // them back (no reload runs in between to reconcile them)
      pet.dexCaught[(wd - 1) >> 3] &= (uint8_t)~(1 << ((wd - 1) & 7));
      pet.dexSeen[(wd - 1) >> 3] &= (uint8_t)~(1 << ((wd - 1) & 7));
      ck(pet.switchTo(cm), "switchTo lands");
      ck(pet.isRegistered(wd), "and the species is raised now");
      ck(pet.isCaught(wd) && pet.isSeen(wd), "and so caught and seen at once: raising sets the whole chain");
    }
  }

  printf("== a gym leader's send-out marks SEEN\n");
  {
    gymRegion = 0;
    const Trainer &t = TRAINER_SETS[0].list[0];
    int16_t lead = t.team[0].dex;
    for (int k = 0; k < t.count; k++) {   // start from "never met any of them"
      int16_t d = t.team[k].dex;
      uint8_t msk = (uint8_t)~(1 << ((d - 1) & 7));
      pet.dexSeen[(d - 1) >> 3] &= msk; pet.dexCaught[(d - 1) >> 3] &= msk;
      pet.dexReg[(d - 1) >> 3] &= msk;
    }
    uint16_t c0 = pet.caughtCount();
    battleOpen = false;
    startTrainerBattle(0, false);
    snprintf(m, sizeof m, "%s's lead (dex %d) is seen once the fight opens", t.name, lead);
    ck(battleOpen && pet.isSeen(lead), m);
    ck(!pet.isCaught(lead), "and not caught: a trainer's creature is never yours");
    ck(pet.caughtCount() == c0, "so the count does not move");
    if (t.count > 1) ck(t.team[1].dex == lead || !pet.isSeen(t.team[1].dex),
                        "the second one is not seen before it is sent out");
    battleOpen = false;
  }
  ck(chainHolds(pet), "the chain still holds after all of it");

  printf("== EXPORT / IMPORT carries seen and caught\n");
  {
    pet.saveNow();
    std::vector<uint8_t> s0(pet.dexSeen, pet.dexSeen + DB), c0(pet.dexCaught, pet.dexCaught + DB);
    static uint8_t buf[SAVE_TRANSFER_MAX];
    size_t n = saveExport(buf, sizeof buf);
    ck(n > 0, "the save exports");
    pet.factoryReset();
    ck(saveImport(buf, n), "and imports back");
    Reload r; reload(r);
    ck(!memcmp(r.p.dexSeen, s0.data(), DB) && !memcmp(r.p.dexCaught, c0.data(), DB),
       "seen and caught round-trip byte for byte");
    // and each copy carries them on its own: the v3 player checkpoint without
    // the legacy keys, and the legacy keys without the checkpoint
    Preferences p; p.begin("tamapoke", false);
    p.remove("dexsn"); p.remove("dexcg");
    p.end();
    Reload a; a.q.begin(); a.p.begin();   // no absorb: the record alone
    ck(!memcmp(a.p.dexSeen, s0.data(), DB) && !memcmp(a.p.dexCaught, c0.data(), DB),
       "the player checkpoint alone carries both (its v3 tail)");
    ck(saveImport(buf, n), "(re-imported)");
    p.begin("tamapoke", false); p.remove("plyA"); p.remove("plyB"); p.end();
    Reload b; b.q.begin(); b.p.begin();
    ck(!memcmp(b.p.dexSeen, s0.data(), DB) && !memcmp(b.p.dexCaught, c0.data(), DB),
       "and so do the legacy keys alone (dexsn / dexcg)");
  }

  printf(bad ? "\n%d FAILED\n" : "\nall good\n", bad);
  return bad ? 1 : 0;
}
