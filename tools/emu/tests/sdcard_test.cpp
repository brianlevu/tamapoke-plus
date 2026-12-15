// The FIRMWARE's sprite loaders, run for real.
//
// Every other sprite test goes through tools/emu/host_impl.cpp, the emulator's
// own copy of PmdMon::load(). That copy said `dexNum > DEX_COUNT` while
// sdmon.cpp said `dexNum > 999`, so the suite passed while the board refused
// every species from #1000 up: the ELLO starter drew as "?", ELLOMEGA had no
// battle sprite. This test compiles the real sdmon.cpp against a tiny SD_MMC
// stand-in (tests/fwsd/) that serves the sprite directory, so a limit in the
// firmware's own loader is what gets exercised. Both loaders now share
// spriteDexInRange() from sdmon.h; this also pins that helper to DEX_COUNT.
#include "Arduino.h"
#include "Preferences.h"
#include "pet.h"
#include "sdmon.h"
#include "noart.h"
#include <SD_MMC.h>
#include <cstdio>
#include <algorithm>

uint32_t g_seed = 7;
FakeSerial Serial;
FakeESP ESP;
FakeWire Wire;
FakeSDMMC SD_MMC;
volatile int g_touchX = 0, g_touchY = 0;
volatile bool g_touchDown = false;
uint32_t millis() { return 0; }
void FakeESP::restart() { exit(0); }
void sfxPlay(uint8_t) {}
int FakeSerial::available() { return 0; }
String FakeSerial::readStringUntil(char) { return String(""); }
namespace fwsd { std::string root; std::vector<std::string> opened; }

static int bad = 0;
static void ck(bool ok, const char *what) { printf("%s  %s\n", ok ? "PASS" : "FAIL", what); if (!ok) bad++; }

static bool hasArt(int d) {
  for (int i = 0; i < NO_ART_COUNT; i++) if (NO_ART[i] == d) return false;
  return true;
}

int main() {
  fwsd::root = SPRITE_DIR;
  ck(sdBegin(), "the firmware mounts the stand-in card");

  // the shared helper is exactly the dex range, no smaller and no larger
  ck(spriteDexInRange(1) && spriteDexInRange(999) && spriteDexInRange(1000) &&
     spriteDexInRange(DEX_COUNT), "spriteDexInRange accepts 1..DEX_COUNT, 4-digit numbers included");
  ck(!spriteDexInRange(0) && !spriteDexInRange(DEX_COUNT + 1), "spriteDexInRange rejects 0 and DEX_COUNT+1");

  // the reported failure, by name: the ELLO line and stock #1000-#1025
  static PmdMon m;
  const int named[] = { 1000, 1025, 1026, 1027, 1028 };
  for (int d : named) {
    if (!hasArt(d)) continue;
    char w[96];
    bool ok = m.load(d, false) && m.dex == d;
    snprintf(w, sizeof w, "firmware PmdMon::load(%d) opens p%03d.bin and holds it", d, d);
    ck(ok, w);
    ok = m.load(d, true) && m.dex == d;
    snprintf(w, sizeof w, "firmware PmdMon::load(%d, shiny) loads", d);
    ck(ok, w);
  }

  // and every species with art, so the next width trap cannot hide either
  // The path is built at full length and checked: a 32-byte buffer used to
  // cut SPRITE_DIR short, so fopen() looked for a file that could not exist
  // and the result depended on where the repo was checked out.
  int tried = 0, failed = 0, firstFail = 0, missing = 0, firstMissing = 0, cut = 0;
  for (int d = 1; d <= DEX_COUNT; d++) {
    if (!hasArt(d)) continue;
    char p[1024];
    int n = snprintf(p, sizeof p, "%s/p%03d.bin", SPRITE_DIR, d);
    if (n < 0 || n >= (int)sizeof p) { cut++; continue; }
    FILE *f = fopen(p, "rb");
    if (!f) { missing++; if (!firstMissing) firstMissing = d; continue; }
    fclose(f);
    tried++;
    if (!(m.load(d, false) && m.dex == d)) { failed++; if (!firstFail) firstFail = d; }
  }
  ck(cut == 0, "every sprite path fits its buffer (SPRITE_DIR is not truncated)");
  char w[160];
  snprintf(w, sizeof w, "every species with art has its file in SPRITE_DIR (%d missing, first %d)",
           missing, firstMissing);
  ck(missing == 0 && tried > 0, w);
  snprintf(w, sizeof w, "firmware loads all %d sprite files on the card (first failure: %d)", tried, firstFail);
  ck(failed == 0 && tried >= DEX_COUNT - NO_ART_COUNT, w);
  m.unload();

  // the legacy TPK1 loader must at least ASK for a 4-digit file rather than
  // refusing the number before it looks
  fwsd::opened.clear();
  static SdMon legacy;
  legacy.load(1026, false);
  ck(std::find(fwsd::opened.begin(), fwsd::opened.end(), std::string("/mons/1026.bin")) != fwsd::opened.end(),
     "firmware SdMon::load(1026) looks for /mons/1026.bin");
  fwsd::opened.clear();
  legacy.load(DEX_COUNT + 1, false);
  ck(fwsd::opened.empty(), "firmware SdMon::load(DEX_COUNT+1) opens nothing");

  printf("%s\n", bad ? "SOME CHECKS FAILED" : "all sdcard checks passed");
  return bad ? 1 : 0;
}
