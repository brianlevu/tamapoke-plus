// EXPORT and IMPORT as a player would actually use them: the hex really goes
// out through the console and really comes back in through it. save_test covers
// the blob; this covers the glue around it, which is where a paste breaks.
//
// The point of the format is that EXPORT prints the exact commands that restore
// it, so this test does literally nothing clever -- it feeds the output back in
// line for line.
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "party.h"
#include "save.h"
#include "audio.h"
#include <cstdio>
#include <string>
#include <vector>
#include <unistd.h>
uint32_t g_seed=3; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX=0,g_touchY=0; volatile bool g_touchDown=false;

// scripted console input
static std::vector<std::string> gIn;
static size_t gAt = 0;
int FakeSerial::available(){ return gAt < gIn.size() ? 1 : 0; }
String FakeSerial::readStringUntil(char){
  if (gAt >= gIn.size()) return String("");
  return String(gIn[gAt++].c_str());
}
static bool gRestarted = false;
// Like the board: esp_restart() runs the shutdown handlers first (the sketch's
// flushBeforePowerLoss). Not exit(): the test continues.
void FakeESP::restart(){ emuRunShutdownHandlers(); gRestarted = true; }

void setup(); void render(); void handleSerial();
extern Pet pet;

static int bad=0;
static void ck(bool ok,const char*w){printf("%s  %s\n",ok?"PASS":"FAIL",w); if(!ok)bad++;}

// Runs the queued lines through the console with stdout captured, and returns
// everything it printed.
static std::string runConsole(const std::vector<std::string> &lines){
  gIn = lines; gAt = 0;
  char path[] = "/tmp/tamapoke_console_XXXXXX";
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
  std::string out;
  char b[4096]; ssize_t n;
  while ((n = read(fd, b, sizeof(b))) > 0) out.append(b, (size_t)n);
  close(fd);
  remove(path);
  return out;
}

int main(){
  setup();
  for (int i=0;i<4;i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);
  if (pet.isEgg() || pet.speciesId == DEX_ELLO) pet.dbgHatchAs(59,false);
  pet.ageMinutes = 61UL*MINUTES_PER_LEVEL;
  pet.ivAtk=29; pet.ivHp=13;
  pet.badges = 0x0055;
  pet.streak = 8;
  for (int i=0;i<3;i++){ PartyMon m; m.dex=100+i; m.level=44+i;
    m.ivAtk=m.ivDef=m.ivSpe=m.ivHp=17; party.replaceAt(i,m); }
  pet.renameTrainer("ASH");        // persists everything above

  std::string out = runConsole({"EXPORT"});
  ck(out.find("# TamaPoke save") != std::string::npos, "EXPORT says what it is");

  // every IMPORT line it printed, in order
  std::vector<std::string> back;
  size_t at = 0;
  while (at < out.size()) {
    size_t nl = out.find('\n', at);
    if (nl == std::string::npos) nl = out.size();
    std::string ln = out.substr(at, nl - at);
    if (ln.rfind("IMPORT", 0) == 0) back.push_back(ln);
    at = nl + 1;
  }
  ck(back.size() > 2, "and prints the save as a block of IMPORT commands");
  ck(back.back() == "IMPORT", "the last of which commits");
  printf("      (%u lines)\n", (unsigned)back.size());

  // --- a host that stops reading mid-block: EXPORT must come back, say so, and
  //     must NOT print the committing IMPORT line (a short capture is visibly short)
  {
    g_serialBudget = 300;
    uint32_t t0 = millis();
    std::string cut = runConsole({"EXPORT"});
    long ms = (long)(millis() - t0);
    g_serialBudget = -1;
    ck(ms < 1500, "EXPORT against a host that stops reading returns (does not hang)");
    ck(cut.find("EXPORT ABORTED") != std::string::npos, "and says it aborted");
    bool committed = cut.size() >= 7 && cut.find("\nIMPORT\n") != std::string::npos;
    ck(!committed, "and prints no committing IMPORT line");
    ck(cut.find("IMPORT ") != std::string::npos, "but the lines before the stall did go out");
    g_serialRoom = 0;
    cut = runConsole({"EXPORT"});
    g_serialRoom = 4096;
    ck(cut.find("EXPORT ABORTED") != std::string::npos, "a host that never reads: aborts at once");
  }

  // --- wipe, then paste the block straight back
  pet.factoryReset();
  Pet gone; gone.begin();
  ck(strcmp(gone.trainerName,"ASH") != 0, "the wipe really took the save");

  gRestarted = false;
  std::string res = runConsole(back);
    ck(res.find("IMPORT MORE") != std::string::npos,
      "each import chunk acknowledges browser flow control");
  ck(res.find("IMPORT OK") != std::string::npos, "pasting the block back is accepted");
  ck(gRestarted, "and it reboots, as a restore has to");
  { extern bool saveInhibited; saveInhibited = false; }   // the "reboot" is over

  Pet p2; Party q2;
  p2.begin(); q2.begin();
  ck(!strcmp(p2.trainerName,"ASH"), "the trainer name came back");
  ck(p2.speciesId==59 && p2.ageMinutes==61UL*MINUTES_PER_LEVEL,
     "so did the creature and its age");
  ck(p2.ivAtk==29 && p2.ivHp==13 && p2.badges==0x0055 && p2.streak==8,
     "and the IVs, badges and streak");
  ck(q2.count()==3 && q2.slots[1].dex==101 && q2.slots[1].level==45,
     "and the party");

  // --- a mistyped paste must not be applied
  {
    std::vector<std::string> mangled = back;
    // corrupt one hex digit in the middle of the block
    std::string &ln = mangled[mangled.size()/2];
    size_t k = ln.size()/2;
    ln[k] = (ln[k] == 'A') ? 'B' : 'A';
    gRestarted = false;
    std::string r2 = runConsole(mangled);
    ck(r2.find("IMPORT REJECTED") != std::string::npos,
       "a single mistyped digit is rejected");
    ck(!gRestarted, "and nothing reboots on a rejection");
    Pet p3; p3.begin();
    ck(!strcmp(p3.trainerName,"ASH"), "the save it was pasted over is untouched");
  }
  {
    // an odd number of digits is a truncated paste, not a valid blob
    gRestarted = false;
    std::string r3 = runConsole({"IMPORT 544B5053AB", "IMPORT 1", "IMPORT"});
    ck(r3.find("IMPORT ODD") != std::string::npos, "a half-copied line is caught");
    ck(!gRestarted, "and does not reboot either");
  }
  {
    // non-hex rubbish
    std::string r4 = runConsole({"IMPORT zzzz", "IMPORT"});
    ck(r4.find("IMPORT BAD") != std::string::npos, "so is a line that is not hex");
  }
  {
    std::string r5 = runConsole({"IMPORT"});
    ck(r5.find("IMPORT EMPTY") != std::string::npos,
       "committing nothing says so rather than wiping the save");
    Pet p4; p4.begin();
    ck(!strcmp(p4.trainerName,"ASH"), "and the save is still there");
  }

  // TR sets the training, and is bounded by the same IV ceiling the game is --
  // a debug command that could exceed trMaxFor() would let a test (or a curious
  // player) build a creature the balance table says cannot exist.
  {
    pet.ivAtk = 31; pet.ivDef = 8; pet.ivSpe = 31;
    pet.trAtk = pet.trDef = pet.trSpe = 0;
    std::string out = runConsole({"TR 100 100 100"});
    ck(pet.trAtk == pet.trMaxAtk(), "TR fills the training to the cap");
    ck(pet.trDef == pet.trMaxDef() && pet.trDef < 100,
       "and a low IV still gets its lower ceiling, not 100");
    ck(out.find("tr=") != std::string::npos, "and it reports what it set");
    runConsole({"TR 0"});
    ck(pet.trAtk == 0 && pet.trDef == 0 && pet.trSpe == 0,
       "one argument sets all three, so TR 0 clears them");
    Pet again; again.begin();
    ck(again.trAtk == 0, "and the change is persisted rather than lost on reload");

    // These used flushSave(), which is `if (pendingSave) save()` -- a no-op
    // unless the GAME had already marked itself dirty, so a console command
    // could set a value, print it back, and write nothing at all. IV never
    // even called that. Reload after each one, from a clean pendingSave.
    pet.flushSave();                       // make sure nothing is pending
    runConsole({"IV 31 31 31 31"});
    { Pet r; r.begin();
      ck(r.ivAtk == 31 && r.ivHp == 31, "IV survives a reload"); }
    pet.flushSave();
    runConsole({"TR 40 40 40"});
    { Pet r; r.begin();
      ck(r.trAtk == 40 && r.trSpe == 40, "TR survives a reload"); }
    pet.flushSave();
    runConsole({"MISS 3"});
    { Pet r; r.begin(); ck(r.careMistakes == 3, "MISS survives a reload"); }
    pet.flushSave();
    runConsole({"LVL 25"});
    { Pet r; r.begin(); ck(r.level() == 25, "LVL survives a reload"); }
    runConsole({"TR -5 999 20"});
    ck(pet.trAtk == 0 && pet.trDef == pet.trMaxDef() && pet.trSpe == 20,
       "nonsense arguments clamp instead of wrapping");
  }

  // --- a refused checkpoint write: the log must say WHICH recovery worked,
  // because that is the evidence a board run is read for.
  {
    auto capture = [](auto fn) {
      char path[] = "/tmp/tamapoke_ckpt_XXXXXX";
      int fd = mkstemp(path); fflush(stdout);
      int saved = dup(fileno(stdout)); dup2(fd, fileno(stdout));
      bool ok = fn();
      fflush(stdout); dup2(saved, fileno(stdout)); close(saved);
      lseek(fd, 0, SEEK_SET); std::string out; char b[4096]; ssize_t n;
      while ((n = read(fd, b, sizeof b)) > 0) out.append(b, (size_t)n);
      close(fd); remove(path);
      return std::make_pair(ok, out);
    };
    nvsRefuseNextWrites(1);
    auto t = capture([] { pet.saveNow(); return pet.saveHealthy(); });
    ck(t.second.find("NOT a stale handle") != std::string::npos,
       "a one-off refusal is retried on the same handle and logged as transient");
    nvsMakeHandlesStale();
    auto st = capture([] { pet.saveNow(); return pet.saveHealthy(); });
    ck(st.second.find("reopen SUCCEEDED (stale handle)") != std::string::npos &&
       st.second.find("NOT a stale") == std::string::npos,
       "a stale handle fails the same-handle retry and recovers on reopen");
    ck(st.second.find("probe=") == std::string::npos,
       "and the raw probes (which write and erase keys) stay out of a recovered write");
    { Pet r; r.begin(); ck(r.speciesId == pet.speciesId, "and the save it wrote reloads"); }
  }

  // --- WIPE when the save handle has gone stale. Seen on a board after 28
  // minutes: WIPE printed DONE and rebooted into the SAME creature, because
  // prefs.clear() was refused and nobody looked at its result.
  {
    extern bool saveInhibited;
    pet.saveNow();
    ck(!nvs().empty(), "(setup) there is a save to wipe");
    saveInhibited = false;
    nvsMakeHandlesStale();
    gRestarted = false;
    std::string out = runConsole({"WIPE"});
    ck(nvs().empty(), "WIPE on a stale handle still empties the save (reopen + retry)");
    ck(gRestarted && out.find("DONE") != std::string::npos, "and only then reports DONE and restarts");

    // and when the save cannot be erased at all, it must SAY so and stay up
    saveInhibited = false;
    pet.saveNow();
    size_t keys = nvs().size();
    ck(keys > 0, "(setup) a fresh save exists again");
    nvsFailWritesAfter(0);
    gRestarted = false;
    out = runConsole({"WIPE"});
    nvsResumeWrites();
    ck(nvs().size() == keys, "a WIPE that cannot erase leaves the save as it was");
    ck(!gRestarted, "and does not restart into the old creature");
    ck(out.find("WIPE FAILED") != std::string::npos && out.find("DONE") == std::string::npos,
       "and says WIPE FAILED instead of DONE");
    ck(!saveInhibited, "and saving stays on, so the live creature is not lost either");
  }

  // --- the default volume: a fresh save, or one after WIPE, starts at 3;
  // a save that already holds "vol" keeps it.
  {
    gRestarted = false;
    runConsole({"WIPE"});
    ck(gRestarted && nvs().empty(), "(setup) WIPE emptied the save");
    audioBegin();
    ck(audioVolume() == 3, "after WIPE the volume starts at 3");
    ck(AUDIO_VOL_DEFAULT == 3, "and 3 is the one default the board uses too");
    Preferences p; p.begin("tamapoke", false);
    p.putUChar("vol", 8);
    audioBegin();
    ck(audioVolume() == 8, "a save that already has a volume keeps it");
    p.putUChar("vol", 200);
    ck(audioVolumeFrom(p) == 3, "and an out-of-range stored volume falls back to 3");
    p.end();
  }

  printf("%s\n", bad?"FAILURES":"all good");
  return bad?1:0;
}
