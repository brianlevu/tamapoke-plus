// The USB link watchdog (v12f). Board B's serial died for good four times on
// 2026-12-14 while the game ran on, and only a PMU power cycle -- a disconnect
// -- brought it back. The watchdog fakes that disconnect from firmware (D+
// pull-up off for 200 ms) when the link looks dead.
//
// Part 1 drives the decision logic (usblink.cpp) with explicit times and
// samples. Part 2 runs the real sketch: the console command, the wake path, the
// HEALTH line and the battery gate, through loop() and the emulator's stand-in
// for the controller (host_impl.cpp).
//
// What must never happen, and is pinned here: a heal on battery (drain), a heal
// while a host is using the port (it would cut the session), a console WAKE
// healing, or an endless re-plug loop on a wall charger or a sleeping Mac.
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
extern bool screenOff;
extern UsbLink gUsbLink;
extern bool g_emuUsb, g_emuUsbFrozen, g_emuUsbTok;
extern uint8_t g_emuUsbWr, g_emuUsbRd;
extern int g_emuUsbPullOff, g_emuUsbPullOffFull, g_emuUsbPullOn;

static int bad=0;
static void ck(bool ok,const char*w){printf("%s  %s\n",ok?"PASS":"FAIL",w); if(!ok)bad++;}

static std::string runConsole(const std::vector<std::string> &lines){
  gIn = lines; gAt = 0;
  char path[] = "usblink_test_outXXXXXX";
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

// ---------------------------------------------------------------- part 1
// A host-side scene: the frame number, the token latch, the FIFO, USB power.
struct Scene {
  bool vbus = true, sof = true, tok = true;
  uint8_t wr = 0, rd = 0;
  uint16_t frame = 0;
  UsbLinkSample next() {
    if (sof) frame = (uint16_t)((frame + 1) & 0x7FF);
    UsbLinkSample s; s.vbus = vbus; s.frame = frame; s.inToken = tok; s.ep1Wr = wr; s.ep1Rd = rd;
    return s;
  }
};
// Runs the logic from t0 to t1 in `step` ms samples. Counts each action kind
// and records the time of the first light/full pull-off.
struct Run { int off = 0, full = 0, on = 0; uint32_t firstOff = 0, lastOff = 0; uint8_t lastWhy = 255; };
static Run drive(UsbLink &u, Scene &sc, uint32_t t0, uint32_t t1, uint32_t step = 20) {
  Run r;
  for (uint32_t t = t0; t <= t1; t += step) {
    uint8_t a = usbLinkTick(u, sc.next(), t);
    if (a == USBLINK_PULL_OFF || a == USBLINK_PULL_OFF_FULL) {
      if (a == USBLINK_PULL_OFF) r.off++; else r.full++;
      if (!r.firstOff) r.firstOff = t;
      r.lastOff = t; r.lastWhy = u.lastWhy;
    }
    if (a == USBLINK_PULL_ON) r.on++;
  }
  return r;
}

static void partLogic() {
  UsbLink u; Scene sc;

  // ---- a healthy host: nothing, ever
  usbLinkInit(u, 1000);
  Run r = drive(u, sc, 1000, 1000 + 3600000, 20);
  ck(r.off + r.full == 0, "healthy host (SOF + polling), an hour: no heal");

  // ---- battery: SOF dead, no tokens, a FIFO stuck -- and still nothing
  usbLinkInit(u, 1000); sc = Scene(); sc.vbus = false; sc.sof = false; sc.tok = false;
  r = drive(u, sc, 1000, 1000 + 3600000, 20);
  usbLinkOnWake(u, false, 1000 + 3600001);
  r.off += drive(u, sc, 1000 + 3600020, 1000 + 3600100, 20).off;
  ck(r.off + r.full == 0, "on battery: no SOF for an hour, a wake -- never a heal (no drain)");

  // ---- no SOF on USB power: 3 s, then 30 s, then 5 min, then stop
  usbLinkInit(u, 0); sc = Scene();
  drive(u, sc, 0, 1000, 20);                       // a live host first
  sc.sof = false; sc.tok = false;                  // then it goes silent at ~1000
  r = drive(u, sc, 1020, 1020 + 2960, 20);
  ck(r.off + r.full == 0, "no SOF for under 3 s: nothing yet");
  r = drive(u, sc, 4000, 4000, 20);
  ck(r.off == 1 && r.full == 0 && r.lastWhy == USBLINK_WHY_NOSOF, "no SOF for 3 s on USB power: one LIGHT heal (pull-up only), why=nosof");
  r = drive(u, sc, 4020, 4180, 20);
  ck(r.on == 0 && r.off + r.full == 0, "the pull-up stays off for under 200 ms");
  r = drive(u, sc, 4200, 4400, 20);
  ck(r.on == 1, "and comes back on at 200 ms");
  r = drive(u, sc, 4400, 4000 + 29000, 20);
  ck(r.off + r.full == 0, "the second try waits for the 30 s backoff");
  r = drive(u, sc, 4000 + 29000, 4000 + 31000, 20);
  ck(r.full == 1 && r.off == 0, "second try at 30 s, and it is FULL (controller reset)");
  r = drive(u, sc, 4000 + 31000, 4000 + 30000 + 299000, 100);
  ck(r.off + r.full == 0, "the third waits 5 min");
  r = drive(u, sc, 4000 + 30000 + 299000, 4000 + 30000 + 302000, 20);
  ck(r.full == 1, "third try at +5 min, FULL");
  r = drive(u, sc, 4000 + 30000 + 302000, 4000 + 30000 + 302000 + 7200000, 200);
  ck(r.off + r.full == 0, "and then never again in that episode (a wall charger is left alone)");
  ck(u.heals[USBLINK_WHY_NOSOF] == 3, "three nosof heals counted");
  // SOF comes back, the episode resets; it goes again: heals again
  uint32_t t = 4000 + 30000 + 302000 + 7200000;
  sc.sof = true; drive(u, sc, t, t + 1000, 20);
  sc.sof = false; r = drive(u, sc, t + 1020, t + 5000, 20);
  ck(r.off == 1, "SOF back then gone again: a new episode heals again");

  // ---- the SD transfer guard: samples 600 ms apart with the frame unchanged
  // (it wraps every 2048 ms) are not proof of a dead host
  usbLinkInit(u, 0); sc = Scene(); sc.sof = false;
  r = drive(u, sc, 0, 60000, 600);
  ck(r.off + r.full == 0, "samples more than 500 ms apart never count as no-SOF");

  // ---- the wake heal
  usbLinkInit(u, 0); sc = Scene(); sc.tok = false;
  drive(u, sc, 0, 61000, 20);                      // SOF alive, nobody polling, no lines
  usbLinkOnWake(u, true, 61000);
  r = drive(u, sc, 61020, 61100, 20);
  ck(r.off == 1 && r.lastWhy == USBLINK_WHY_WAKE, "wake on USB power, no polling or lines for 60 s: one light heal");
  drive(u, sc, 61120, 61500, 20);
  usbLinkOnWake(u, true, 70000);
  r = drive(u, sc, 70020, 70100, 20);
  ck(r.off == 0, "a second wake within a minute does not heal again");
  usbLinkInit(u, 0); sc = Scene(); sc.tok = false;
  drive(u, sc, 0, 61000, 20);
  sc.tok = true; drive(u, sc, 61020, 61040, 20);   // the host polls once
  usbLinkOnWake(u, true, 61060);
  r = drive(u, sc, 61080, 61200, 20);
  ck(r.off == 0, "a host that polled recently is on the port: a wake does not cut it off");
  usbLinkInit(u, 0); sc = Scene(); sc.tok = false;
  drive(u, sc, 0, 61000, 20);
  usbLinkOnRx(u, 60500);
  usbLinkOnWake(u, true, 61000);
  r = drive(u, sc, 61020, 61200, 20);
  ck(r.off == 0, "a console line in the last minute: no wake heal");
  usbLinkInit(u, 0); sc = Scene(); sc.tok = false;
  drive(u, sc, 0, 61000, 20);
  usbLinkOnWake(u, false, 61000);
  r = drive(u, sc, 61020, 61200, 20);
  ck(r.off == 0, "a wake on battery: no heal");

  // ---- the stall heal
  usbLinkInit(u, 0); sc = Scene(); sc.wr = 40; sc.rd = 8;
  drive(u, sc, 0, 5000, 20);                       // past the rx grace
  r = drive(u, sc, 5020, 5020 + 4900, 20);
  ck(r.off + r.full == 0, "polling host, data waiting, FIFO stuck: not yet at 4.9 s");
  r = drive(u, sc, 5020 + 4920, 5020 + 5200, 20);
  ck(r.full == 1 && r.lastWhy == USBLINK_WHY_STALL, "stuck for 5 s: a FULL heal, why=stall");
  usbLinkInit(u, 0); sc = Scene(); sc.wr = 40; sc.rd = 8;
  r = Run();
  for (uint32_t t2 = 0; t2 < 60000; t2 += 20) {
    sc.rd = (uint8_t)((t2 / 100) % 64); sc.wr = (uint8_t)(sc.rd + 5);   // data moving
    uint8_t a = usbLinkTick(u, sc.next(), t2);
    if (a == USBLINK_PULL_OFF || a == USBLINK_PULL_OFF_FULL) r.off++;
  }
  ck(r.off == 0, "data waiting but the read address moves: a busy link, no heal");
  usbLinkInit(u, 0); sc = Scene(); sc.wr = 40; sc.rd = 8; sc.tok = false;
  r = drive(u, sc, 0, 60000, 20);
  ck(r.off + r.full == 0, "data waiting and nobody polling (port closed): no heal");
  usbLinkInit(u, 0); sc = Scene(); sc.wr = 40; sc.rd = 8;
  r = Run();
  for (uint32_t t2 = 0; t2 < 60000; t2 += 20) {
    if (t2 % 2000 == 0) usbLinkOnRx(u, t2);        // a console session typing
    uint8_t a = usbLinkTick(u, sc.next(), t2);
    if (a == USBLINK_PULL_OFF || a == USBLINK_PULL_OFF_FULL) r.off++;
  }
  ck(r.off == 0, "lines arriving from the host: never a stall heal");

  // ---- USBRESET
  usbLinkInit(u, 0); sc = Scene();
  usbLinkRequest(u, USBLINK_WHY_CMD, false, 1000, 300);
  r = drive(u, sc, 1000, 1280, 20);
  ck(r.off == 0, "USBRESET waits 300 ms so its reply can leave");
  r = drive(u, sc, 1300, 1320, 20);
  ck(r.off == 1 && r.lastWhy == USBLINK_WHY_CMD, "then a light heal, why=cmd");
  usbLinkInit(u, 0); sc = Scene();
  usbLinkRequest(u, USBLINK_WHY_CMD, true, 1000, 300);
  r = drive(u, sc, 1000, 1400, 20);
  ck(r.full == 1, "USBRESET FULL resets the controller too");

  // ---- a stamp later than the tick's now (handleSerial reads millis() after loop's top)
  usbLinkInit(u, 0); sc = Scene(); sc.tok = false;
  drive(u, sc, 0, 61000, 20);
  usbLinkOnRx(u, 61010);                           // later than the wake's now below
  usbLinkOnWake(u, true, 61000);
  r = drive(u, sc, 61020, 61200, 20);
  ck(r.off == 0, "a line stamped after the wake's now still counts as recent (no 49-day wrap)");
}

// ---------------------------------------------------------------- part 2
static void pump(int ms) { uint32_t t0 = millis(); while (millis() - t0 < (uint32_t)ms) { usleep(2000); loop(); } }

static void partSketch() {
  setup();
  for (int i = 0; i < 4; i++) render();
  pump(50);

  std::string h = runConsole({"HEALTH"});
  ck(h.find("\nusb vbus=1 plug=1 sof=") != std::string::npos && h.find(" heal=0 nosof=0 wake=0 stall=0 cmd=0 last=-\n") != std::string::npos,
     "HEALTH carries the usb line: vbus, plug, the clocks, no heals");
  ck(h.find(" ep1=0/0 err=0 ") != std::string::npos, "with the IN FIFO addresses and the bus error count");

  // ---- USBRESET through the console, then loop() carries it out
  int off0 = g_emuUsbPullOff, on0 = g_emuUsbPullOn;
  std::string r = runConsole({"USBRESET"});
  ck(r.find("usb: re-enumerating in 300 ms (light)") != std::string::npos && r.find("DONE") != std::string::npos,
     "USBRESET answers before it cuts the line");
  pump(150);
  ck(g_emuUsbPullOff == off0, "and nothing is pulled while the reply leaves (150 ms of loop())");
  pump(250);
  ck(g_emuUsbPullOff == off0 + 1, "the pull-up drops after 300 ms");
  pump(300);
  ck(g_emuUsbPullOn == on0 + 1, "and is handed back after 200 ms");
  h = runConsole({"HEALTH"});
  ck(h.find(" heal=1 nosof=0 wake=0 stall=0 cmd=1 last=cmd@") != std::string::npos, "HEALTH counts the heal: cmd=1, last=cmd@<uptime>");
  int full0 = g_emuUsbPullOffFull;
  runConsole({"USBRESET FULL"});
  pump(700);
  ck(g_emuUsbPullOffFull == full0 + 1, "USBRESET FULL resets the controller block");

  // ---- the wake heal through the real screen path (a PWR key or a touch)
  g_emuUsbTok = false;
  screenPower(true);
  gUsbLink.lastTokMs = millis() - 61000; gUsbLink.lastRxMs = millis() - 61000;
  gUsbLink.lastHealMs = millis() - 61000;
  off0 = g_emuUsbPullOff;
  screenPower(false);
  pump(50);
  ck(!screenOff && g_emuUsbPullOff == off0 + 1, "the screen woken on USB power with nobody on the port: the link is re-plugged");
  pump(300);

  // ---- a console WAKE never heals: its own line proves the link works
  screenPower(true);
  gUsbLink.lastTokMs = millis() - 61000; gUsbLink.lastRxMs = millis() - 61000;
  gUsbLink.lastHealMs = millis() - 61000;
  off0 = g_emuUsbPullOff;
  std::string w = runConsole({"WAKE"});
  pump(50);
  ck(!screenOff && g_emuUsbPullOff == off0, "a console WAKE turns the screen on and does NOT re-plug the link");
  ck(w.find("\nusb vbus=1 ") != std::string::npos, "and its report carries the usb line too");

  // ---- a host that is polling: a touch-wake does not cut it off
  g_emuUsbTok = true; pump(30);
  screenPower(true);
  gUsbLink.lastRxMs = millis() - 61000; gUsbLink.lastHealMs = millis() - 61000;
  off0 = g_emuUsbPullOff;
  screenPower(false);
  pump(50);
  ck(g_emuUsbPullOff == off0, "a wake while a host polls the port: no heal");

  // ---- no SOF on USB power: the watchdog heals by itself
  g_emuUsbFrozen = true;
  pump(30);
  gUsbLink.lastSofMs = millis() - 3500;
  off0 = g_emuUsbPullOff;
  pump(30);
  ck(g_emuUsbPullOff == off0 + 1, "SOF gone for 3 s on USB power: loop() heals on its own");
  pump(300);

  // ---- on battery the same silence costs nothing
  g_emuUsb = false;
  gUsbLink.nosofTries = 0;
  pump(30);
  gUsbLink.lastSofMs = millis() - 600000;
  int all0 = g_emuUsbPullOff + g_emuUsbPullOffFull;
  pump(100);
  screenPower(true);
  gUsbLink.lastTokMs = millis() - 600000; gUsbLink.lastRxMs = millis() - 600000; gUsbLink.lastHealMs = millis() - 600000;
  screenPower(false);
  pump(100);
  ck(g_emuUsbPullOff + g_emuUsbPullOffFull == all0, "on battery: no SOF for 10 min and a wake -- nothing is touched");
  std::string hb = runConsole({"HEALTH"});
  ck(hb.find("\nusb vbus=0 ") != std::string::npos, "HEALTH says vbus=0");
  // the CPU policy is unchanged by any of this (power_test pins 80/240)
  screenPower(true);
  ck(getCpuFrequencyMhz() == 80, "screen off on battery: still 80 MHz");
  screenPower(false);
  g_emuUsb = true; g_emuUsbFrozen = false;
}

int main(){
  setvbuf(stdout, nullptr, _IONBF, 0);
  partLogic();
  partSketch();
  printf("%s (%d failed)\n", bad ? "FAILED" : "all passed", bad);
  return bad ? 1 : 0;
}
