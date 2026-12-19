// BOXADD <dex> <level> (v13j, dev): a new creature straight into the box, for
// handing a kid a creature without restoring an old save. It runs through the
// real console from a known state, and checks what it must NOT touch as hard as
// what it adds: the live creature and the rest of the save.
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "party.h"
#include "dex.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <unistd.h>
uint32_t g_seed = 11; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0; volatile bool g_touchDown = false;
void FakeESP::restart() { exit(0); }

static std::vector<std::string> gIn;
static size_t gAt = 0;
int FakeSerial::available() { return gAt < gIn.size() ? 1 : 0; }
String FakeSerial::readStringUntil(char) {
  if (gAt >= gIn.size()) return String("");
  return String(gIn[gAt++].c_str());
}
void setup(); void render(); void handleSerial();
extern Pet pet;
extern Party party;

static int bad = 0;
static void ck(bool ok, const char *w) { printf("%s  %s\n", ok ? "PASS" : "FAIL", w); if (!ok) bad++; }

static std::string run(const std::string &l) {
  gIn = { l }; gAt = 0;
  char path[] = "/tmp/tamapoke_boxadd_XXXXXX";
  int fd = mkstemp(path); fflush(stdout);
  int sv = dup(fileno(stdout)); dup2(fd, fileno(stdout));
  while (gAt < gIn.size()) handleSerial();
  fflush(stdout); dup2(sv, fileno(stdout)); close(sv);
  lseek(fd, 0, SEEK_SET); std::string o; char b[2048]; ssize_t n;
  while ((n = read(fd, b, sizeof b)) > 0) o.append(b, (size_t)n);
  close(fd); remove(path);
  return o;
}
static bool has(const std::string &o, const char *s) { return o.find(s) != std::string::npos; }

int main() {
  setup();
  for (int i = 0; i < 4; i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);
  pet.dbgHatchAs(84, false);                     // the live creature: DODUO
  pet.ageMinutes = 20UL * MINUTES_PER_LEVEL;
  pet.renameTrainer("BOM");                      // persists all of it
  for (int i = 0; i < PARTY_SLOTS; i++) party.releaseAt(i);
  for (int i = 0; i < BOX_SLOTS; i++) party.boxReleaseAt(i);
  PartyMon p0; p0.dex = 19; p0.level = 9; party.add(p0);   // something already in the party
  PartyMon b0; b0.dex = 16; b0.level = 7; party.boxAdd(b0); // and in box slot 1

  Pet before; before.begin();
  ck(before.speciesId == 84, "(setup) the live creature is DODUO");

  // --- the real use: BOXADD 6 90 on Bom's board
  std::string o = run("BOXADD 6 90");
  ck(has(o, "added CHARIZARD Lv.90 box=2"), "BOXADD 6 90 says: added CHARIZARD Lv.90 box=2");
  const PartyMon &c = party.box[1];
  ck(c.dex == 6 && c.level == 90, "box slot 2 holds a CHARIZARD at level 90");
  ck(c.ageMinutes == 89UL * MINUTES_PER_LEVEL && c.stateVersion == 1,
     "its age IS its level, with real care state");
  ck(c.fullness == 100 && c.joy == 100 && c.energy == 100 && c.hygiene == 100, "full care stats");
  ck(c.ivAtk >= 8 && c.ivAtk <= 31 && c.ivDef >= 8 && c.ivDef <= 31 &&
     c.ivSpe >= 8 && c.ivSpe <= 31 && c.ivHp >= 8 && c.ivHp <= 31, "IVs in the hatch range 8..31");
  ck(c.moves[0] != 0, "and it knows moves (its learnset at level 90)");
  ck(!c.shiny, "not shiny");
  ck(party.box[0].dex == 16 && party.slots[0].dex == 19 && party.count() == 1,
     "the creature already in the box and the party stay where they were");
  ck(pet.isCaught(6), "CHARIZARD counts as caught, as any catch does");
  {
    Party q; q.begin();
    ck(q.box[1].dex == 6 && q.box[1].level == 90, "and the box is saved (it reloads)");
    Pet r; r.begin();
    ck(r.speciesId == 84 && r.level() == before.level() && !strcmp(r.trainerName, "BOM"),
       "the live DODUO, its level and the trainer name are untouched");
  }

  // a second one gets different IVs (random, not a fixed template)
  bool differ = false;
  for (int k = 0; k < 6 && !differ; k++) {
    run("BOXADD 6 90");
    const PartyMon &a = party.box[1], &b2 = party.box[2 + k];
    differ = a.ivAtk != b2.ivAtk || a.ivDef != b2.ivDef || a.ivSpe != b2.ivSpe || a.ivHp != b2.ivHp;
  }
  ck(differ, "a second BOXADD rolls its own IVs");

  // --- invalid input changes nothing
  uint8_t boxN = party.boxCount(), partyN = party.count();
  const char *badCmds[] = { "BOXADD 0 50", "BOXADD 99999 50", "BOXADD 6", "BOXADD 6 0", "BOXADD 6 101", "BOXADD x y", "BOXADD" };
  bool allBad = true, noneAdded = true;
  for (const char *b : badCmds) {
    std::string r = run(b);
    allBad = allBad && has(r, "BOXADD BAD");
    noneAdded = noneAdded && !has(r, "added");
  }
  ck(allBad && noneAdded, "an invalid dex or level (0, past the dex, missing, 0, 101, not a number) is refused");
  ck(party.boxCount() == boxN && party.count() == partyN, "and adds nothing anywhere");

  // --- box full: into the party, if there is room
  for (int i = 0; i < BOX_SLOTS; i++) if (party.box[i].empty()) { PartyMon f; f.dex = 10; f.level = 3; party.box[i] = f; }
  party.boxSave();
  ck(party.boxCount() == BOX_SLOTS, "(setup) the box is full");
  o = run("BOXADD 25 30");
  ck(has(o, "added PIKACHU Lv.30 party=2") && party.slots[1].dex == 25,
     "box full: it goes to the first free party slot instead");
  // --- both full
  for (int i = 0; i < PARTY_SLOTS; i++) if (party.slots[i].empty()) { PartyMon f; f.dex = 13; f.level = 3; party.replaceAt(i, f); }
  ck(party.isFull(), "(setup) the party is full too");
  o = run("BOXADD 150 70");
  ck(has(o, "box full") && !has(o, "added"), "box and party full: it says box full");
  bool noMew = true;
  for (int i = 0; i < BOX_SLOTS; i++) if (party.box[i].dex == 150) noMew = false;
  for (int i = 0; i < PARTY_SLOTS; i++) if (party.slots[i].dex == 150) noMew = false;
  ck(noMew, "and nothing was overwritten to make room");
  { Pet r; r.begin(); ck(r.speciesId == 84, "the live creature is still DODUO at the end"); }

  printf("%s\n", bad ? "FAILURES" : "all good");
  return bad ? 1 : 0;
}
