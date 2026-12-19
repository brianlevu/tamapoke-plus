// ELLO, dex #1026: the creature every NEW game starts with.
//
// Four things are pinned here, from a fresh harness rather than appended to a
// long one, because each is easy to break without any other test noticing:
//
//   1. A brand-new save comes up with ELLO hatched on the main screen -- not
//      the region picker -- registered, saved, and with a real moveset.
//   2. ELLO never comes out of an egg or the wild. It is outside every
//      region's range AND its rarity is R_UNIQUE, which no roll asks for.
//   3. The eggs after it are ordinary ones, from KANTO.
//   4. An existing save is untouched: the golden save, written by the real
//      firmware before ELLO existed, loads as the creature it was and does not
//      gain an ELLO.
//
// Plus its Pokedex entry: KANTO's page lists it after MEW, and the grid, the
// tap and both tallies ask the same function for that.
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "party.h"
#include "save.h"
#include "wild.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <map>
uint32_t g_seed=31; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX=0,g_touchY=0; volatile bool g_touchDown=false;
int FakeSerial::available(){return 0;} String FakeSerial::readStringUntil(char){return String("");}
void FakeESP::restart(){exit(0);}

void setup(); void render();
uint8_t uiCurrentScreen();
extern const char *const SCREEN_NAME[];
uint16_t regionDexSize(uint8_t r);
int16_t regionDexAt(uint8_t r, uint16_t i);
uint16_t regionDexRegistered(uint8_t r);
extern Pet pet;
extern uint8_t choiceKind;
void onTap(int16_t x, int16_t y);
void uiConfirmRects(int *b1x, int *b2x, int *y, int *w, int *h);

// The player's way to evolve: the red EVOLVE button on the main screen, then a
// row of the evolve / keep-form dialog. The button's rect is asked of the
// sketch: it moved (y 172 -> 410 -> 360 -> above the creature's head, v13g)
// and a hard-coded centre here would have tapped the creature instead.
void uiEvolveButtonRect(int *x, int *y, int *w, int *h);
// v13g: the pill is not live while an evolution plays or a celebration holds
// its band (uiEvolvePillUp), so let the game clock run past both first.
bool celebrating(); void emuFreezeClock(bool on); void emuClockStep(uint32_t ms); bool emuClockFrozen();
static bool tapEvolveButton() {
  bool was = emuClockFrozen();
  emuFreezeClock(true);
  while (pet.evolving() || celebrating()) emuClockStep(250);
  emuFreezeClock(was);
  choiceKind = 0;
  int bx, by, bw, bh;
  uiEvolveButtonRect(&bx, &by, &bw, &bh);
  onTap((int16_t)(bx + bw / 2), (int16_t)(by + bh / 2));
  return choiceKind == 1;
}
static void tapChoice(bool evolveRow) {
  int x1, x2, by, bw, bh;
  uiConfirmRects(&x1, &x2, &by, &bw, &bh);
  onTap((int16_t)((evolveRow ? x1 : x2) + bw / 2), (int16_t)(by + bh / 2));
}
static void setLevel(Pet &p, int lvl) { p.ageMinutes = (uint32_t)(lvl - 1) * MINUTES_PER_LEVEL; }

static int bad=0;
static void ck(bool ok,const char*w){printf("%s  %s\n",ok?"PASS":"FAIL",w); if(!ok)bad++;}

// A save blob's fields by key (save.cpp's layout: header, then key/kind/len/value).
static std::map<std::string, std::vector<uint8_t>> fieldsOf(const std::vector<uint8_t> &b) {
  std::map<std::string, std::vector<uint8_t>> out;
  size_t at = SAVE_HDR;
  while (b.size() >= 2 && at + 4 <= b.size() - 2) {
    uint8_t kl = b[at];
    std::string key((const char *)&b[at + 1], kl);
    size_t v = at + 1 + kl;
    uint16_t vl = (uint16_t)b[v + 1] | ((uint16_t)b[v + 2] << 8);
    out[key] = std::vector<uint8_t>(b.begin() + v, b.begin() + v + 3 + vl);
    at = v + 3 + vl;
  }
  return out;
}

static std::vector<uint8_t> readGolden() {
  std::string path = std::string(SPRITE_DIR) + "/../../fixtures/golden.tpsave";
  FILE *f = fopen(path.c_str(), "r");
  std::vector<uint8_t> out;
  if (!f) return out;
  char line[512];
  while (fgets(line, sizeof(line), f)) {
    if (strncmp(line, "IMPORT ", 7)) continue;
    for (const char *p = line + 7; p[0] && p[1] && p[0] != '\n' && p[0] != '\r'; p += 2) {
      unsigned v; sscanf(p, "%2x", &v); out.push_back((uint8_t)v);
    }
  }
  fclose(f);
  return out;
}

int main(){
  // ---------------------------------------------------------------- 1. a new game
  setup();
  render();
  ck(!strcmp(SCREEN_NAME[uiCurrentScreen()], "main"), "a brand-new save opens on the main screen");
  ck(!pet.awaitingStarter(), "with no region or starter pick");
  ck(pet.speciesId == DEX_ELLO && !pet.isEgg(), "and ELLO already hatched as the pet");
  ck(pet.isRegistered(DEX_ELLO) && pet.registeredCount() == 1, "ELLO is the one entry in the Pokedex");
  ck(pet.level() == 1, "at level 1");
  ck(pet.moves[0] != 0, "knowing its level-1 moves");
  ck(!strcmp(pet.trainerName, "DENIS") && pet.avatar == 0, "the trainer is the default character, DENIS, named DENIS");
  ck(pet.region == 0, "and the eggs that follow come from KANTO");

  const DexEntry &e = DEX_TBL[DEX_ELLO];
  ck(!strcmp(e.name, "ELLO"), "it is called ELLO");
  ck(e.type1 == T_NORMAL && e.type2 == T_NONE, "a Normal type");
  ck(e.bHp + e.bAtk + e.bDef + e.bSpe + e.bSpA + e.bSpD == 318, "with a starter's 318 base-stat total");
  ck(e.rarity == R_UNIQUE, "and is R_UNIQUE");
  // the line: ELLO -> ELLOW at 16 -> ELLOMEGA at 36, all Normal, all R_UNIQUE
  const int16_t ellow = e.evolvesTo, ellomega = ellow ? DEX_TBL[ellow].evolvesTo : 0;
  ck(ellow == DEX_ELLO + 1 && e.evolveLevel == 16, "it evolves at level 16 into the next dex number");
  ck(!strcmp(DEX_TBL[ellow].name, "ELLOW") && DEX_TBL[ellow].evolveLevel == 36 &&
     ellomega == DEX_ELLO + 2, "ELLOW, which evolves at 36");
  ck(ellomega == DEX_COUNT && !strcmp(DEX_TBL[ellomega].name, "ELLOMEGA") &&
     DEX_TBL[ellomega].evolvesTo == 0, "into ELLOMEGA, the end of the line and of the table");
  {
    auto bst = [](int16_t d) { const DexEntry &x = DEX_TBL[d];
      return x.bHp + x.bAtk + x.bDef + x.bSpe + x.bSpA + x.bSpD; };
    ck(bst(ellow) == 405 && bst(ellomega) == 530, "base-stat totals 405 and 530");
    bool same = true;
    for (int16_t d : {ellow, ellomega})
      same = same && DEX_TBL[d].type1 == T_NORMAL && DEX_TBL[d].type2 == T_NONE &&
             DEX_TBL[d].rarity == R_UNIQUE;
    ck(same, "both Normal and R_UNIQUE");
  }

  {
    Pet again; again.begin();
    ck(again.speciesId == DEX_ELLO && !again.isEgg(), "ELLO is saved: a reboot brings it back");
    ck(!again.awaitingStarter(), "and the first boot does not run a second time");
  }

  // ---------------------------------------------------------------- 1b. the evolutions
  // Through the game's own rules and its own button -- nothing here calls
  // evolve() directly, and nothing in the firmware knows these are ELLOs.
  {
    const int16_t ellow = DEX_TBL[DEX_ELLO].evolvesTo, ellomega = DEX_TBL[ellow].evolvesTo;
    render();
    setLevel(pet, 15);
    ck(!pet.canEvolveNow() && !tapEvolveButton(), "at level 15 ELLO cannot evolve and shows no button");
    setLevel(pet, 16);
    uint8_t keep = pet.hygiene;
    pet.hygiene = 39;
    ck(!pet.canEvolveNow(), "at 16 it still waits while any stat is under 40");
    pet.hygiene = keep < 40 ? 80 : keep;
    pet.careMistakes = 0;
    ck(pet.canEvolveNow() && pet.wantEvolveButton(), "with every stat at 40+, level 16 offers the evolution");
    ck(tapEvolveButton(), "tapping the red button opens the evolve / keep-form dialog");
    tapChoice(false);
    ck(pet.speciesId == DEX_ELLO && !pet.wantEvolveButton(),
       "KEEP FORM stays ELLO and hides the button");
    setLevel(pet, 17);
    ck(pet.wantEvolveButton(), "which comes back at the next level");
    ck(tapEvolveButton(), "and the button opens the dialog again");
    tapChoice(true);
    ck(pet.speciesId == ellow && pet.isRegistered(ellow), "EVOLVE makes it ELLOW, registered in the Pokedex");
    ck(pet.evolving(), "with the evolution animation running");
    ck(pet.isRegistered(DEX_ELLO), "and ELLO stays registered");
    while (pet.hasLearnOffer()) pet.declineLearn();

    setLevel(pet, 35);
    ck(!pet.canEvolveNow(), "ELLOW does not evolve at 35");
    setLevel(pet, 36);
    pet.joy = 30;
    ck(!pet.canEvolveNow(), "nor at 36 with a stat under 40");
    pet.joy = 80;
    ck(pet.canEvolveNow() && tapEvolveButton(), "at 36 and cared for, the button is back");
    tapChoice(true);
    ck(pet.speciesId == ellomega && pet.isRegistered(ellomega), "and EVOLVE makes it ELLOMEGA");
    while (pet.hasLearnOffer()) pet.declineLearn();
    setLevel(pet, 100);
    ck(!pet.canEvolveNow() && !tapEvolveButton(), "ELLOMEGA never evolves, even at 100");
    ck(regionDexRegistered(DEX_CUSTOM_REGION) >= 3, "and all three count on KANTO's page");
    {
      Pet again; again.begin();
      ck(again.speciesId == ellomega, "the evolution is saved: a reboot keeps ELLOMEGA");
    }
  }

  // ---------------------------------------------------------------- 2. never rolled
  {
    bool everEgg = false;
    for (uint8_t r = 0; r < REGION_COUNT; r++)
      for (uint8_t t = R_COMUN; t <= R_LEGENDARIO; t++)
        for (int i = 0; i < 40; i++)
          if (pet.rollInRegion(r, t) >= DEX_CUSTOM_LO) everEgg = true;
    ck(!everEgg, "no egg roll in any region or tier gives any of the ELLO line");
  }
  {
    bool everWild = false, tierAsked = false;
    for (uint8_t roll = 0; roll < 100; roll++)
      if (wildTierForRoll(roll) == R_UNIQUE) tierAsked = true;
    for (uint8_t r = 0; r < REGION_COUNT; r++)
      for (uint8_t t = R_EVO; t <= R_LEGENDARIO; t++)
        for (uint32_t roll = 0; roll < 1100; roll++)
          if (wildPickSpecies(r, t, roll) >= DEX_CUSTOM_LO) everWild = true;
    ck(!tierAsked, "no wild encounter asks for the R_UNIQUE tier");
    ck(!everWild, "and no wild roll of any tier in any region gives one");
    // the companion: the exclusion is the rarity, so asking for it DOES find it
    int16_t u = wildPickSpecies(REGION_ALL, R_UNIQUE, 0);
    ck(u >= DEX_CUSTOM_LO && u <= DEX_COUNT,
       "(the mechanism: only the ELLO line is R_UNIQUE, and is found when asked for)");
  }

  // ---------------------------------------------------------------- 3. eggs after
  {
    bool allKanto = true, anyStarter = false;
    for (int i = 0; i < 30; i++) {
      pet.newEgg();
      int16_t d = pet.eggPeek();
      if (d < REGIONS[0].lo || d > REGIONS[0].hi) allKanto = false;
      if (pet.awaitingStarter()) anyStarter = true;
    }
    ck(pet.isEgg(), "after ELLO, a new egg is an ordinary egg");
    ck(allKanto, "from KANTO");
    ck(!anyStarter, "and never brings back the starter pick");
  }

  // ---------------------------------------------------------------- Pokedex page
  {
    uint16_t kanto = REGIONS[0].hi - REGIONS[0].lo + 1;
    ck(regionDexSize(DEX_CUSTOM_REGION) == kanto + 3, "KANTO's page holds its 151 plus the ELLO line");
    ck(regionDexAt(DEX_CUSTOM_REGION, kanto) == DEX_ELLO &&
       regionDexAt(DEX_CUSTOM_REGION, kanto + 1) == DEX_ELLO + 1 &&
       regionDexAt(DEX_CUSTOM_REGION, kanto + 2) == DEX_ELLO + 2,
       "ELLO, ELLOW and ELLOMEGA follow MEW in order");
    ck(regionDexAt(DEX_CUSTOM_REGION, kanto - 1) == REGIONS[0].hi, "MEW stays where it was");
    ck(regionDexAt(DEX_CUSTOM_REGION, kanto + 3) == 0, "and nothing past ELLOMEGA");
    ck(regionDexSize(1) == REGIONS[1].hi - REGIONS[1].lo + 1 &&
       regionDexAt(1, 0) == REGIONS[1].lo, "the other regions' pages are unchanged");
    ck(regionDexRegistered(DEX_CUSTOM_REGION) >= 1, "and ELLO counts in KANTO's tally");
  }

  // ---------------------------------------------------------------- 4. an old save
  {
    std::vector<uint8_t> golden = readGolden();
    ck(golden.size() > 100, "the golden save (written by the firmware before ELLO) is readable");
    pet.factoryReset();
    ck(saveImport(golden.data(), golden.size()), "and imports");
    Pet old; old.begin();
    ck(old.speciesId == 6 && !old.isEgg(), "it loads as the CHARIZARD it was, not as ELLO");
    ck(!old.isRegistered(DEX_ELLO), "and its Pokedex does not gain ELLO");
    ck(!old.awaitingStarter(), "nor is it sent back to a first boot");
    // Nothing about it was rewritten by loading it, bar one key the
    // UNMODIFIED game also writes: begin() backfills an empty trainer name
    // with "TRAINER" on any save past its first boot (pet.cpp), and the golden
    // save has never been renamed. Every other field must match byte for byte.
    std::vector<uint8_t> out(SAVE_TRANSFER_MAX);
    size_t n = saveExport(out.data(), out.size());
    out.resize(n);
    auto was = fieldsOf(golden), now = fieldsOf(out);
    int changed = 0;
    for (auto &kv : was) if (kv.first != "tnam" && now[kv.first] != kv.second) changed++;
    int added = 0;
    for (auto &kv : now) if (kv.first != "tnam" && !was.count(kv.first)) added++;
    ck(was.size() > 20 && changed == 0 && added == 0,
       "exporting it straight back gives every field byte-identical");
    ck(!strcmp(old.trainerName, "TRAINER"),
       "(the one exception: the empty trainer name gets the default main already gives it)");
  }

  printf("%s\n", bad?"FAILURES":"all good");
  return bad?1:0;
}
