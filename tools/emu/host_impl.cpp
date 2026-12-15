// Host versions of the three hardware modules. The sprite loader is the real
// TPK2/TPTH parser, just reading from a directory instead of the SD card.
#include "Arduino.h"
#include "sdmon.h"
#include "rtcbat.h"
#include "audio.h"
#include "linknow.h"
#include "usbhw.h"
#include <cstdio>
#include <string>

// Baked in by build.sh from the repo location; --sprites <dir> overrides it.
#ifndef SPRITE_DIR
#define SPRITE_DIR "../sdcard/mons"
#endif
static std::string g_spriteDir = SPRITE_DIR;
void emuSetSpriteDir(const char *d) { g_spriteDir = d; }

bool sdReady = true;
bool sdDirty = false;
// The firmware rescans region art when a pack lands over PUT. There is no card
// here and no PUT path, so the flag never sets and the scan is a no-op -- but both
// symbols are referenced from loop(), so they have to exist to link.
bool sdArtDirty = false;
void sdScanRegionArt(bool) {}
SdThumbs thumbs;

static uint8_t *slurp(const std::string &path, uint32_t *size) {
  FILE *f = fopen(path.c_str(), "rb");
  if (!f) return nullptr;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (n <= 0) { fclose(f); return nullptr; }
  uint8_t *b = (uint8_t *)malloc(n);
  if (!b || fread(b, 1, n, f) != (size_t)n) { free(b); fclose(f); return nullptr; }
  fclose(f);
  *size = (uint32_t)n;
  return b;
}

// Two bugs lived in the first four lines of this, and both were INVISIBLE:
//
// 1. The path went into `char p[64]`. g_spriteDir is an ABSOLUTE path baked in at
//    compile time, so on a normal checkout the result is ~69 characters --
//    snprintf truncated it, fopen failed, and every sprite silently did not load.
//    The only symptom was creatures drawn as bare dex numbers, which looks
//    exactly like "no sprites installed". It is a std::string now, the same as
//    SdThumbs::load() below, so there is no length to get wrong.
//
// 2. `dexNum > 999` -- a literal that did not grow with the dex. DEX_COUNT is
//    1025, so the last 26 species could never load however long the buffer was.
//    CLAUDE.md § "uint8_t with a dex of 386" is a list of exactly this, and this
//    is the same mistake wearing a different width.
//
// sprite_test catches both, and could not run at all until unpack_bundle.py
// existed -- so a test written to catch a sprite-truncation bug was skipped on
// every machine while a sprite-truncation bug sat two lines away from it.
bool PmdMon::load(int16_t dexNum, bool shiny) {
  if (!spriteDexInRange(dexNum)) return false;   // shared with sdmon.cpp
  unload();
  char name[24];
  snprintf(name, sizeof(name), "/p%s%03u.bin", shiny ? "s" : "", (unsigned)dexNum);
  uint32_t size = 0;
  blob = slurp(g_spriteDir + name, &size);
  if (!blob && shiny) {
    // No shiny variant packed: fall back to the normal one, as the firmware does.
    snprintf(name, sizeof(name), "/p%03u.bin", (unsigned)dexNum);
    blob = slurp(g_spriteDir + name, &size);
  }
  if (!blob) return false;
  if (size < 7 || memcmp(blob, "TPK2", 4) != 0) { unload(); return false; }

  uint8_t nActs = blob[4];
  memcpy(&palCount, blob + 5, 2);
  if (palCount > 256 || (uint32_t)7 + palCount * 2 > size) { unload(); return false; }
  memcpy(pal, blob + 7, palCount * 2);

  const uint8_t *q = blob + 7 + palCount * 2, *end = blob + size;
  for (uint8_t i = 0; i < nActs && q + 4 <= end; i++) {
    uint8_t id = q[0], w = q[1], h = q[2], nf = q[3];
    q += 4;
    if (id >= PMD_NACTS || nf > 24) { unload(); return false; }
    uint32_t bytes = (uint32_t)nf * 2 + (uint32_t)w * h * nf;
    if (w == 0 || h == 0 || nf == 0 || q + bytes > end) { unload(); return false; }
    PmdAct &a = acts[id];
    a.w = w; a.h = h; a.frames = nf;
    for (uint8_t k = 0; k < nf; k++) { a.ms[k] = q[0] | (q[1] << 8); q += 2; }
    a.data = q;
    q += (uint32_t)w * h * nf;
    uint8_t base = 1;
    for (uint8_t f = 0; f < nf; f++) {
      const uint8_t *fr = a.data + (uint32_t)f * w * h;
      for (int r = h - 1; r >= 0; r--) {
        bool any = false;
        for (int c = 0; c < w && !any; c++) if (fr[r * w + c] != 0xFF) any = true;
        if (any) { if (r + 1 > base) base = r + 1; break; }
      }
    }
    a.base = base;
  }
  dex = dexNum;
  loaded = true;
  return true;
}

void PmdMon::unload() {
  if (blob) { free(blob); blob = nullptr; }
  for (auto &a : acts) { a.w = a.h = a.frames = a.base = 0; a.data = nullptr; }
  loaded = false;
}

bool SdThumbs::load() {
  uint32_t size = 0;
  data = slurp(g_spriteDir + "/thumbs.bin", &size);
  if (!data) { Serial.println("emu: no thumbs.bin"); return false; }
  if (memcmp(data, "TPTH", 4) != 0) { free(data); data = nullptr; return false; }
  memcpy(&count, data + 4, 2);
  loaded = true;
  Serial.printf("emu: thumbnails loaded: %u\n", count);
  return true;
}

const uint8_t *SdThumbs::get(int16_t dex) const {
  if (!loaded || dex < 1 || dex > count) return nullptr;
  uint32_t off;
  memcpy(&off, data + 6 + 4 * (dex - 1), 4);
  return data + off;
}

bool SdMon::load(int16_t, bool) { return false; }   // legacy TPK1 path unused
void SdMon::unload() { if (data) { free(data); data = nullptr; } loaded = false; }
bool sdBegin() {
  Serial.printf("emu: sprites from %s\n", g_spriteDir.c_str());
  return true;
}
bool sdSerialCommand(const String &) { return false; }

// --- RTC / battery / PMU ---
static uint32_t g_epoch = 0;
bool rtcBegin() { return true; }
uint32_t rtcEpoch() { return g_epoch + millis() / 1000; }
void rtcSetEpoch(uint32_t e) { g_epoch = e - millis() / 1000; }
bool batBegin() { return true; }
void pmuEnablePanel() {}
// Settable so shots and tests can show any charge (--bat 22, --bat 100c for
// charging, --bat none for no cell). 87 and not charging by default.
int g_emuBatPct = 87;
bool g_emuBatCharging = false;
int batPercent() { return g_emuBatPct; }
bool batCharging() { return g_emuBatCharging; }
// a plugged-in board with a cell at rest, so HEALTH's chg line has real shape
ChargeInfo chargeInfo() {
  ChargeInfo c = {};
  c.state = chgStateName(5);
  c.iccMa = chgCurrentMa(11);  // XPOWERS_AXP2101_CHG_CUR_500MA, what pwrSetup() writes
  c.vbusLimMa = vbusLimitMa(1);
  c.batMv = 4100; c.pct = 87; c.usb = true;
  return c;
}
// USB power, settable so usblink_test can pull the cable (a board on battery).
bool g_emuUsb = true;
bool usbPresent() { return g_emuUsb; }

// The USB-Serial-JTAG controller (usbhw.cpp on a board). By default a host is
// attached and polling: the frame number moves on every sample and the IN
// token latch is always set, so the watchdog never acts unless a test says so.
// g_emuUsbFrozen stops SOF; g_emuUsbTok=false stops the polling; ep1 holds the
// FIFO's write/read addresses. The pull calls are counted, never acted on.
bool g_emuUsbFrozen = false, g_emuUsbTok = true;
uint8_t g_emuUsbWr = 0, g_emuUsbRd = 0;
int g_emuUsbPullOff = 0, g_emuUsbPullOffFull = 0, g_emuUsbPullOn = 0;
static uint16_t g_emuUsbFrame = 0;
void usbHwSample(UsbLinkSample &s, bool vbus) {
  s.vbus = vbus;
  if (!g_emuUsbFrozen) g_emuUsbFrame = (uint16_t)((g_emuUsbFrame + 1) & 0x7FF);
  s.frame = g_emuUsbFrame;
  s.inToken = g_emuUsbTok;
  s.ep1Wr = g_emuUsbWr;
  s.ep1Rd = g_emuUsbRd;
}
uint32_t usbHwErrors() { return 0; }
bool usbHwPlugged() { return !g_emuUsbFrozen; }
void usbHwPullOff(bool full) { if (full) g_emuUsbPullOffFull++; else g_emuUsbPullOff++; }
void usbHwPullOn() { g_emuUsbPullOn++; }
void pwrSetup() {}
// The PMU's three interrupt status registers, for power_test to latch a short
// press or a failed read (-1) into; pwrPoll() decodes them with the firmware's
// own pwrDecodeIrq() and clears them, as the AXP2101 does.
int g_emuPmuSts[3] = { 0, 0, 0 };
static bool emuSawShort = false;
static uint32_t emuIrqErrors = 0;
void pwrPoll() {
  PwrIrq q;
  if (!pwrDecodeIrq(g_emuPmuSts[0], g_emuPmuSts[1], g_emuPmuSts[2], &q)) { emuIrqErrors++; return; }
  if (q.shortPress) emuSawShort = true;
  g_emuPmuSts[0] = g_emuPmuSts[1] = g_emuPmuSts[2] = 0;
}
bool pwrShortPressed() { bool hit = emuSawShort; emuSawShort = false; return hit; }
uint32_t pwrIrqReadErrors() { return emuIrqErrors; }
// There is no PMU here, so neither of these can ever fire. What the firmware
// does when they do is a hardware path -- see the flush in loop() -- and faking
// it from a stub would only prove the stub. powerloss_test drives the same
// flush through Pet directly instead.
bool pwrLongPressed() { return false; }
bool batLowWarning() { return false; }

// --- pedometer (no IMU here; STEPS on the serial console is the test path) ---
bool pedoBegin() { return false; }
uint32_t pedoPollSteps() { return 0; }
float pedoLastMagnitude() { return 0.0f; }

// --- NVS headroom (nvsinfo.cpp on the board) ---
// nvsEntryStats() itself is in nvsinfo_stub.cpp now, not here -- pet.cpp
// calls it directly (see logCkptFailure()), so plain CORE-only test binaries
// that never link the rest of this file need it too. Kept separate rather
// than duplicated so a test linking both does not get two definitions.
bool nvsLowOnSpace() { return false; }
void nvsReport(const char *) {}

// --- audio (silent) ---
// Reads the saved volume by the same rule as the board, so the settings
// screen here starts where a board would.
void audioBegin() {
  Preferences p;
  p.begin("tamapoke", true);
  audioSetVolume(audioVolumeFrom(p));
  p.end();
}
// Every effect the sketch asks for is recorded, so a test can assert that a
// tap produced exactly one sound and which one (tests/sound_test.cpp).
static uint8_t g_sfxLog[256];
static int g_sfxCount = 0;
void sfxPlay(uint8_t id) { if (g_sfxCount < 256) g_sfxLog[g_sfxCount] = id; g_sfxCount++; }
int emuSfxCount() { return g_sfxCount; }
int emuSfxAt(int i) { return (i >= 0 && i < g_sfxCount && i < 256) ? g_sfxLog[i] : -1; }
void emuSfxClear() { g_sfxCount = 0; }
uint32_t audioUnderruns() { return 0; }
uint32_t audioShortWrites() { return 0; }
bool audioUnderrunsCounted() { return false; }
bool audioI2sActive() { return false; }
// no radio here; the protocol itself is exercised by tests/link_test.cpp
struct Link;
// No radio here at all, which is why lossy_test drives Link directly instead
// of going through this.
bool linkNowBegin(Link *) { return false; }
void linkNowEnd() {}
bool linkNowUp() { return false; }
void linkNowPoll() {}
// Only settable from shotMode(), for a "lanready"-style screenshot -- the
// rival record has nothing real to key off without a radio, same reason the
// pairing itself is faked at the point a real one would have finished.
static uint8_t gFakePeerMac[6] = { 0 };
static bool gFakePeerMacSet = false;
void emuSetFakePeerMac(const uint8_t mac[6]) {
  memcpy(gFakePeerMac, mac, 6);
  gFakePeerMacSet = true;
}
const uint8_t *linkNowPeerMac() { return gFakePeerMacSet ? gFakePeerMac : nullptr; }
static LinkNowStats gNoStats;
const LinkNowStats &linkNowStats() { return gNoStats; }
// audio is silent here, but the sketch calls these, so they have to exist
static uint8_t g_emuVol = AUDIO_VOL_DEFAULT, g_emuMusic = 0;
void audioMusic(uint8_t id) { g_emuMusic = id; }
void audioSetVolume(uint8_t v) { g_emuVol = v > 10 ? 10 : v; }
uint8_t audioVolume() { return g_emuVol; }
// remembered, so the settings switch visibly flips here as on the board
static bool g_emuSndOn = true;
void audioSetEnabled(bool on) { g_emuSndOn = on; }
bool audioEnabled() { return g_emuSndOn; }

// Why the last run ended. The tests link this file but not main_sdl.cpp, so the
// state lives here and the GUI sets it after reading a simulated crash.
static int g_resetReason = ESP_RST_POWERON;
esp_reset_reason_t emuResetReason() { return g_resetReason; }
void emuSetResetReason(int r) { g_resetReason = r; }
