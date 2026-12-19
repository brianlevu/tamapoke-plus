// v13j: IMPORT onto a RUNNING board with a save pending. Found on Bom's board
// (2026-12-15): IMPORT OK, then ESP.restart() ran the shutdown handler, whose
// flushBeforePowerLoss() wrote the live creature back over the imported one --
// so a restore could never replace the creature that was running, and "EXPORT
// before every flash" had no working restore. A fresh harness on purpose: the
// WIPE checks in console_test leave the save handle in their own state.
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "party.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <unistd.h>
uint32_t g_seed = 5; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0; volatile bool g_touchDown = false;

static std::vector<std::string> gIn;
static size_t gAt = 0;
int FakeSerial::available() { return gAt < gIn.size() ? 1 : 0; }
String FakeSerial::readStringUntil(char) {
  if (gAt >= gIn.size()) return String("");
  return String(gIn[gAt++].c_str());
}
// Like the board: esp_restart() runs the shutdown handlers (the sketch's
// flushBeforePowerLoss) before it resets. Not exit(): the test reads the NVS after.
static bool gRestarted = false;
void FakeESP::restart() { emuRunShutdownHandlers(); gRestarted = true; }

void setup(); void render(); void handleSerial();
extern Pet pet;
extern bool saveInhibited;

static int bad = 0;
static void ck(bool ok, const char *w) { printf("%s  %s\n", ok ? "PASS" : "FAIL", w); if (!ok) bad++; }

template <class F> static std::string captured(F fn) {
  char path[] = "/tmp/tamapoke_impboot_XXXXXX";
  int fd = mkstemp(path); fflush(stdout);
  int sv = dup(fileno(stdout)); dup2(fd, fileno(stdout));
  fn();
  fflush(stdout); dup2(sv, fileno(stdout)); close(sv);
  lseek(fd, 0, SEEK_SET); std::string o; char b[4096]; ssize_t n;
  while ((n = read(fd, b, sizeof b)) > 0) o.append(b, (size_t)n);
  close(fd); remove(path);
  return o;
}
static std::string console(const std::vector<std::string> &lines) {
  return captured([&] { gIn = lines; gAt = 0; while (gAt < gIn.size()) handleSerial(); });
}

int main() {
  setup();
  for (int i = 0; i < 4; i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);

  // the backup: species 7 at level 12, trainer MISTY
  pet.dbgHatchAs(7, false);
  pet.ageMinutes = 11UL * MINUTES_PER_LEVEL;
  pet.renameTrainer("MISTY");                     // persists everything
  { Pet c; c.begin(); ck(c.speciesId == 7 && c.level() == 12, "(setup) species 7 at level 12 is saved"); }
  std::string ex = console({ "EXPORT" });
  std::vector<std::string> blk;
  for (size_t a = 0; a < ex.size();) {
    size_t e = ex.find('\n', a); if (e == std::string::npos) e = ex.size();
    std::string ln = ex.substr(a, e - a);
    if (ln.rfind("IMPORT", 0) == 0) blk.push_back(ln);
    a = e + 1;
  }
  ck(blk.size() > 2 && blk.back() == "IMPORT", "(setup) EXPORT gives a backup block");

  // the board plays on: another creature, saved, then a change not yet flushed
  pet.dbgHatchAs(25, false);
  pet.ageMinutes = 30UL * MINUTES_PER_LEVEL;
  pet.renameTrainer("BOM");
  { Pet c; c.begin(); ck(c.speciesId == 25 && !strcmp(c.trainerName, "BOM"), "(setup) the board now holds species 25"); }
  pet.addSteps(1);
  ck(pet.savePending(), "(setup) the live creature has a save pending, as a board in play does");

  // the mechanism is live in this harness: a plain restart with a save pending
  // DOES flush it, so the IMPORT check below cannot pass vacuously
  gRestarted = false;
  std::string o = captured([] { ESP.restart(); });
  ck(gRestarted && o.find("save: flushing (shutdown)") != std::string::npos && !pet.savePending(),
     "a plain restart with a save pending flushes it (the shutdown handler runs here)");
  saveInhibited = false;
  pet.addSteps(1);
  ck(pet.savePending(), "(setup) and a save is pending again");

  // the restore
  gRestarted = false;
  std::string r = console(blk);
  ck(r.find("IMPORT OK") != std::string::npos && gRestarted, "the backup imports and the board restarts");
  ck(r.find("save: flushing (shutdown)") == std::string::npos,
     "the restart does NOT flush the live creature over the import");
  Pet b; b.begin();
  ck(b.speciesId == 7 && b.level() == 12 && !strcmp(b.trainerName, "MISTY"),
     "after the restart the IMPORTED creature (species 7, level 12, MISTY) is the live one");

  printf("%s\n", bad ? "FAILURES" : "all good");
  return bad ? 1 : 0;
}
