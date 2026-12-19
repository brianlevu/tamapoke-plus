// The USB link monitor and its death record (v12g). On 2026-12-14 the USB
// serial died for good on both boards while the game ran on; only a PMU power
// cycle brought it back, and RTC memory does not survive that. So when SOF
// stops for 3 s on USB power, the sketch writes a record to NVS -- in its own
// namespace, "usbdeath" -- and a second one 60 s later saying whether loop()
// was still running. v12f's auto-heal (pull-up off) is gone: it made it worse.
//
// Part 1 drives the pure logic (usblink.cpp) with explicit times and samples.
// Part 2 runs the real sketch through loop() on a frozen, stepped clock, and
// checks the records in the emulator's namespace-aware NVS.
//
// What must never happen, and is pinned here: a record on battery or on a
// charger that never sent SOF, more than one death record a boot, a record
// written when NVS is low, and any write that touches the save's namespace.
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "rtcbat.h"
#include "usblink.h"
#include "TouchDrvCSTXXX.hpp"
#include <cstdio>
#include <string>
#include <vector>
#include <map>
#include <unistd.h>
#include <cstring>
#include <cstdlib>
uint32_t g_seed=3; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX=0,g_touchY=0; volatile bool g_touchDown=false;

static std::vector<std::string> gIn;
static size_t gAt = 0;
int FakeSerial::available(){ return gAt < gIn.size() ? 1 : 0; }
String FakeSerial::readStringUntil(char){
  if (gAt >= gIn.size()) return String("");
  return String(gIn[gAt++].c_str());
}
void FakeESP::restart(){}

void setup(); void render(); void handleSerial(); void loop();
void screenPower(bool off);
void usbLinkSetup();
void emuFreezeClock(bool on); void emuClockStep(uint32_t ms);
extern bool screenOff;
extern UsbLink gUsbLink;
extern bool g_emuUsb, g_emuUsbFrozen, g_emuUsbTok, g_emuNvsLow;
extern uint8_t g_emuUsbWr, g_emuUsbRd;
int nvsNamespaceKeys();

static int bad=0;
static void ck(bool ok,const char*w){printf("%s  %s\n",ok?"PASS":"FAIL",w); if(!ok)bad++;}

// Captures stdout around fn().
template <typename F> static std::string capture(F fn){
  char path[] = "usblink_test_outXXXXXX";
  int fd = mkstemp(path);
  if (fd < 0) return "";
  fflush(stdout);
  int saved = dup(fileno(stdout));
  dup2(fd, fileno(stdout));
  fn();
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
static std::string runConsole(const std::vector<std::string> &lines){
  gIn = lines; gAt = 0;
  return capture([]{ while (gAt < gIn.size()) handleSerial(); });
}
// One console line through loop() itself, so the sampling order is what runs.
static std::string runLoopLine(const std::string &line){
  gIn = {line}; gAt = 0;
  return capture([]{ loop(); });
}
// ---------------------------------------------------------------- part 1
struct Scene {
  bool vbus = true, sof = true, tok = true, plug = true;
  uint8_t wr = 0, rd = 0;
  uint16_t frame = 0;
  UsbLinkSample next() {
    if (sof) frame = (uint16_t)((frame + 1) & 0x7FF);
    UsbLinkSample s; s.vbus = vbus; s.plug = plug; s.frame = frame; s.inToken = tok; s.ep1Wr = wr; s.ep1Rd = rd;
    return s;
  }
};
struct Run { int death = 0, alive = 0; uint32_t firstDeath = 0, firstAlive = 0; };
static Run drive(UsbLink &u, Scene &sc, uint32_t t0, uint32_t t1, uint32_t step = 20) {
  Run r;
  for (uint32_t t = t0; t <= t1; t += step) {
    uint8_t a = usbLinkTick(u, sc.next(), t);
    if (a == USBLINK_REC_DEATH) { if (!r.death) r.firstDeath = t; r.death++; }
    if (a == USBLINK_REC_ALIVE) { if (!r.alive) r.firstAlive = t; r.alive++; }
  }
  return r;
}

static void partLogic() {
  UsbLink u; Scene sc;

  // ---- a healthy host: nothing, ever
  usbLinkInit(u);
  Run r = drive(u, sc, 1000, 1000 + 3600000, 20);
  ck(r.death + r.alive == 0 && u.deaths == 0, "healthy host (SOF every sample), an hour: no record");

  // ---- the first sample starts the clocks (v12f read sof=1677ms after a boot)
  usbLinkInit(u); sc = Scene(); sc.sof = false; sc.tok = false;   // no IN token either
  usbLinkTick(u, sc.next(), 5000);
  ck(u.lastSofMs == 5000 && u.lastTokMs == 5000 && u.lastRxMs == 5000,
     "the first tick stamps sof/tok/rx at ITS time, not at setup()'s");

  // ---- battery: SOF dead for an hour
  usbLinkInit(u); sc = Scene(); drive(u, sc, 0, 1000);
  sc.vbus = false; sc.sof = false; sc.tok = false;
  r = drive(u, sc, 1020, 1000 + 3600000, 20);
  ck(r.death == 0 && u.deaths == 0, "on battery: no SOF for an hour -- no record");

  // ---- a wall charger: USB power, but SOF never moved this boot
  usbLinkInit(u); sc = Scene(); sc.sof = false; sc.tok = false;
  r = drive(u, sc, 0, 3600000, 20);
  ck(r.death == 0 && !u.sofSeen, "on a charger that never sent SOF: no record (there was no link to lose)");

  // ---- the cable is pulled, then a charger is plugged in
  usbLinkInit(u); sc = Scene(); drive(u, sc, 0, 1000);
  sc.vbus = false; sc.sof = false; drive(u, sc, 1020, 5000);
  sc.vbus = true; r = drive(u, sc, 5020, 600000, 20);
  ck(r.death == 0, "cable out (no VBUS), then a charger: the old host does not count -- no record");

  // ---- a live link dies on USB power
  usbLinkInit(u); sc = Scene();
  drive(u, sc, 0, 1000, 20);                     // a live host first; SOF last moves at 1000
  sc.sof = false; sc.tok = false; sc.plug = false; sc.wr = 5; sc.rd = 2;
  r = drive(u, sc, 1020, 3980, 20);
  ck(r.death == 0 && !u.dead, "no SOF for under 3 s: nothing yet");
  r = drive(u, sc, 4000, 4000, 20);
  ck(r.death == 1 && u.dead && u.deaths == 1 && u.deadAtMs == 4000, "no SOF for 3 s on USB power: ONE death record, at 3 s");
  ck(u.lastWr == 5 && u.lastRd == 2 && u.plugFlaps == 1, "with the FIFO addresses and the plug flap it saw");
  r = drive(u, sc, 4020, 63980, 20);
  ck(r.death == 0 && r.alive == 0, "nothing more for the next 60 s");
  r = drive(u, sc, 64000, 64000, 20);
  ck(r.alive == 1, "the alive record at exactly 60 s after the death");
  ck(u.loopsSinceDeath == 3000 && !u.sofBackSinceDeath, "counting the loop passes since the death, SOF still gone");
  // SOF comes back, then dies again: counted, never stored again this boot
  sc.sof = true; drive(u, sc, 64020, 70000, 20);
  ck(!u.dead && u.sofBackSinceDeath, "SOF back: the link reads alive again");
  sc.sof = false;
  r = drive(u, sc, 70020, 70000 + 3600000, 20);
  ck(u.deaths == 2 && r.death == 0 && r.alive == 0, "a second death that boot: counted (deaths=2), NOT stored (rate limit)");

  // ---- a flapping host (a sleeping Mac): a hundred deaths, one record
  usbLinkInit(u); sc = Scene();
  int recs = 0; uint32_t t = 0;
  for (int i = 0; i < 100; i++) {
    sc.sof = true; Run a = drive(u, sc, t, t + 1000, 20); t += 1020;
    sc.sof = false; Run b = drive(u, sc, t, t + 4000, 20); t += 4020;
    recs += a.death + b.death;
  }
  ck(u.deaths == 100 && recs == 1, "100 SOF losses in one boot: one death record");

  // ---- the gap guard: a long pause between samples proves nothing
  usbLinkInit(u); sc = Scene(); drive(u, sc, 0, 1000);
  sc.sof = false;
  r = drive(u, sc, 1600, 1600 + 600000, 600);
  ck(r.death == 0, "samples 600 ms apart with the frame unchanged (it can wrap): no record");

  // ---- a stamp later than now (handleSerial reads millis() after the tick)
  usbLinkInit(u); sc = Scene(); drive(u, sc, 0, 1000);
  usbLinkOnRx(u, 1100);
  ck(usbLinkAgo(1050, u.lastRxMs) == 0, "a stamp after now reads 0 ms, not 49 days");

  // ---- the record format
  UsbDeathRec d; memset(&d, 0, sizeof d);
  d.magic = USBDEATH_MAGIC; d.version = USBDEATH_VERSION; d.kind = USBDEATH_DEATH;
  d.upMs = 113000; d.deadAtMs = 113000; d.sofAgoMs = 3000; d.tokAgoMs = 3020; d.rxAgoMs = 24000;
  d.heap = 251000; d.usbErr = 2; d.plugFlaps = 1; d.renderAvgUs = 41000; d.renderMaxUs = 90000;
  d.deaths = 1; d.cpuMhz = 240; d.scrOff = 0; d.dim = 1; d.flushFull = 1; d.ep1Wr = 5; d.ep1Rd = 2;
  d.plug = 0; d.vbus = 1;
  char line[320];
  usbDeathFormat(line, sizeof line, d, "main");
  ck(strcmp(line, "death up=113s dead_at=113s sof=3000ms tok=3020ms rx=24000ms scr=main off=0 dim=1 cpu=240 "
                  "flush=full render=41000/90000us heap=251000 ep1=5/2 err=2 flaps=1 plug=0 vbus=1 deaths=1") == 0,
     "the death line carries every field");
  UsbDeathRec a = d; a.kind = USBDEATH_ALIVE; a.upMs = 173000; a.loops = 600; a.sofBack = 0;
  usbDeathFormat(line, sizeof line, a, "main");
  ck(strstr(line, "alive up=173s dead_at=113s ") == line && strstr(line, " loops=600 sofback=0") != nullptr,
     "the alive line adds loops= and sofback=");
  ck(usbDeathValid(d, sizeof d), "a record this build wrote is valid");
  ck(!usbDeathValid(d, sizeof d - 1) && !usbDeathValid(d, sizeof d + 4), "a blob of any other length is not");
  UsbDeathRec x = d; x.magic ^= 1; ck(!usbDeathValid(x, sizeof x), "nor one with the wrong magic");
  x = d; x.kind = 7; ck(!usbDeathValid(x, sizeof x), "nor one of an unknown kind");
  x = d; x.version = USBDEATH_VERSION + 1; ck(!usbDeathValid(x, sizeof x), "nor one of another version");
}

// ---------------------------------------------------------------- part 2
// The clock is frozen and stepped, so 60 s of loop() runs in moments.
static void step(uint32_t ms, uint32_t dt = 20) { for (uint32_t t = 0; t < ms; t += dt) { emuClockStep(dt); loop(); } }

typedef std::map<std::string, std::vector<uint8_t>> Snap;
static Snap saveKeys() {   // the "tamapoke" namespace, as a board would hold it
  Snap s;
  for (auto &kv : nvs()) if (nvsKeyInNs(kv.first, NVS_SAVE_NS)) s[kv.first] = kv.second;
  return s;
}
static bool rec(const char *k, UsbDeathRec &r) {
  Preferences p; p.begin("usbdeath", true);
  size_t n = p.getBytesLength(k);
  bool ok = n == sizeof r && p.getBytes(k, &r, sizeof r) == n && usbDeathValid(r, n);
  p.end();
  return ok;
}

static void partSketch() {
  emuFreezeClock(true);
  setup();
  for (int i = 0; i < 4; i++) render();
  // a slow setup(): v12f stamped the clocks at its start, and the first HEALTH
  // read sof=1677ms on a board
  emuClockStep(1700);
  std::string h = runLoopLine("HEALTH");
  ck(h.find("\nusb vbus=1 plug=1 sof=0ms tok=0ms ") != std::string::npos,
     "the first HEALTH after boot reads sof=0ms tok=0ms (sampled before the console runs)");
  ck(h.find(" ep1=0/0 err=0 flaps=0 dead=0 deaths=0\n") != std::string::npos, "with the FIFO, errors, flaps and deaths");
  ck(h.find("\nusbdeath prev none\n") != std::string::npos && h.find("\nusbdeath now none\n") != std::string::npos,
     "and no death records on a clean board");
  ck(runConsole({"USBRESET"}).find("DONE") == std::string::npos, "USBRESET is gone (v12f's heal made it worse)");

  // ---- on battery a silent bus writes nothing
  g_emuUsb = false; g_emuUsbFrozen = true;
  step(10000);
  ck(nvs().count("usbdeath/d") == 0, "on battery: SOF gone 10 s -- no record");
  g_emuUsb = true; g_emuUsbFrozen = false;
  step(500);

  // ---- the link dies on USB power
  Snap before = saveKeys();
  size_t keysBefore = nvsNamespaceKeys();
  g_emuUsbFrozen = true; g_emuUsbTok = false; g_emuUsbWr = 9; g_emuUsbRd = 3;
  step(2900);
  ck(nvs().count("usbdeath/d") == 0, "SOF gone 2.9 s: no record yet");
  std::string w = capture([]{ step(200); });
  UsbDeathRec d, a;
  ck(rec("d", d) && d.kind == USBDEATH_DEATH, "SOF gone 3 s on USB power: a death record in NVS");
  ck(w.find("usb: death record stored") != std::string::npos, "and the console says so (into the TX buffer)");
  ck(d.sofAgoMs >= 3000 && d.sofAgoMs < 3100 && d.vbus == 1 && d.plug == 0 && d.ep1Wr == 9 && d.ep1Rd == 3,
     "it holds the SOF age, VBUS, plug and the FIFO addresses");
  ck(d.cpuMhz == getCpuFrequencyMhz() && d.scrOff == (screenOff ? 1 : 0) && d.heap > 0 && d.deaths == 1,
     "and the CPU clock, screen, heap and death count");
  ck(nvs().count("d") == 0 && nvs().count("a") == 0, "nothing is written under a bare key in the save's namespace");
  ck(saveKeys() == before && (size_t)nvsNamespaceKeys() == keysBefore,
     "the save's namespace is byte-identical across the death write");
  ck(nvs().count("usbdeath/a") == 0, "no alive record yet");

  // ---- 60 s later: is loop() still running?
  step(57000, 50);
  ck(nvs().count("usbdeath/a") == 0, "at +57 s: still no alive record");
  step(3500, 50);
  ck(rec("a", a) && a.kind == USBDEATH_ALIVE && a.deadAtMs == d.deadAtMs && a.loops > 1000 && a.sofBack == 0,
     "at +60 s: the alive record -- same death, loop() still ran (loops>1000), SOF still gone");
  h = runConsole({"HEALTH"});
  ck(h.find("\nusb vbus=1 plug=0 ") != std::string::npos && h.find(" dead=1 deaths=1\n") != std::string::npos,
     "HEALTH: plug=0 dead=1 deaths=1");
  ck(h.find("\nusbdeath now death up=") != std::string::npos && h.find("\nusbdeath now alive up=") != std::string::npos &&
     h.find(" loops=") != std::string::npos, "HEALTH prints this boot's death and alive records");

  // ---- SOF back, then dead again: counted, never written again this boot
  std::vector<uint8_t> d0 = nvs()["usbdeath/d"];
  g_emuUsbFrozen = false; step(1000);
  g_emuUsbFrozen = true; step(65000, 50);
  ck(gUsbLink.deaths == 2 && nvs()["usbdeath/d"] == d0, "a second death the same boot: deaths=2, the stored record untouched");

  // ---- the next boot prints what the last one left
  g_emuUsbFrozen = false;
  std::string b = capture([]{ usbLinkSetup(); });
  ck(b.find("usbdeath prev death up=") != std::string::npos && b.find("usbdeath prev alive up=") != std::string::npos,
     "the next boot prints the previous run's death and alive records");
  ck(b.find("usbdeath now none") != std::string::npos, "and nothing for the new boot yet");
  h = runConsole({"HEALTH"});
  ck(h.find("\nusbdeath prev death up=") != std::string::npos, "HEALTH keeps printing them");

  // ---- an alive record left from an OLDER death is not paired with a new one
  { UsbDeathRec st = a; st.deadAtMs += 5; Preferences p; p.begin("usbdeath", false); p.putBytes("a", &st, sizeof st); p.end(); }
  b = capture([]{ usbLinkSetup(); });
  ck(b.find("usbdeath prev death up=") != std::string::npos && b.find("usbdeath prev alive none") != std::string::npos,
     "an alive record whose dead_at does not match: reported as none (loop() may have died)");

  // ---- WIPE (a factory reset) never reaches the record; the record never reaches the save
  Snap s0 = saveKeys();
  runConsole({"USBDEATH CLEAR"});
  ck(nvs().count("usbdeath/d") == 0 && nvs().count("usbdeath/a") == 0, "USBDEATH CLEAR removes both records");
  ck(saveKeys() == s0, "and leaves every key of the save byte-identical");
  { Preferences p; p.begin("usbdeath", false); p.putBytes("d", &d, sizeof d); p.end(); }
  std::string wp = runConsole({"WIPE"});
  ck(nvsNamespaceKeys() == 0 && nvs().count("usbdeath/d") == 1,
     "WIPE empties the save's namespace and leaves the usbdeath record (own namespace)");

  // ---- a new death clears the alive record an older death left
  { UsbDeathRec st = a; Preferences p; p.begin("usbdeath", false); p.putBytes("a", &st, sizeof st); p.end(); }
  usbLinkSetup();
  g_emuUsbFrozen = false; step(500);
  g_emuUsbFrozen = true; step(3500);
  ck(rec("d", d) && d.kind == USBDEATH_DEATH && nvs().count("usbdeath/a") == 0,
     "a new death record removes the old alive record (it belonged to an older death)");

  // ---- low on NVS: the record stays in RAM
  { Preferences p; p.begin("usbdeath", false); p.remove("d"); p.end(); }
  usbLinkSetup();
  g_emuUsbFrozen = false; step(500);
  g_emuNvsLow = true; g_emuUsbFrozen = true;
  step(3500);
  ck(nvs().count("usbdeath/d") == 0, "NVS low on space: the death record is NOT written");
  h = runConsole({"HEALTH"});
  ck(h.find("\nusbdeath now death up=") != std::string::npos && h.find("\nusbdeath skipped=1\n") != std::string::npos,
     "it is still in HEALTH (RAM), with skipped=1");
  g_emuNvsLow = false; g_emuUsbFrozen = false; g_emuUsbTok = true;
}

int main(){
  setvbuf(stdout, nullptr, _IONBF, 0);
  partLogic();
  partSketch();
  printf("%s (%d failed)\n", bad ? "FAILED" : "all passed", bad);
  return bad ? 1 : 0;
}
