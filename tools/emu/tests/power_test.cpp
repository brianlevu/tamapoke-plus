// The battery round: the charger's settings as HEALTH reports them, and the
// power states the firmware moves between (awake, dimmed, screen off).
//
// The PMU itself is not here -- rtcbat.cpp talks I2C to a chip the emulator
// does not have -- so what is pinned is everything AROUND it: the register-code
// tables HEALTH reads through, and the lines a hardware verifier will grep.
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "rtcbat.h"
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
extern int g_emuPmuSts[3];
extern Pet pet;
extern Arduino_Canvas *gfx;
extern Arduino_CO5300 *panel;
extern bool screenOff;
extern uint8_t dimStage;
void screenPower(bool off);
void autoOffTick(uint32_t now); void updateBrightness(uint32_t now);
extern uint8_t gBrightness;
uint8_t dimStageFor(uint32_t idle);
extern Arduino_DataBus *bus;
extern uint32_t lastInteract, autoOffHeldAt;
extern bool trainOpen, battleOpen;
uint8_t uiCurrentScreen();
void startBattle(int16_t dex, uint8_t lvl);
void uiButtonAt(int i, int *cx, int *cy, int *half);
int uiSafeHalfWidth(int y);
int uiSafeHalfWidthFor(int y0, int y1);
void uiBatteryBox(int *x, int *y, int *w, int *h); void uiBatteryBoltRect(int *x, int *y, int *w, int *h);
void uiSaveWarnBox(int *x, int *y, int *w, int *h);
void drawBattery();
extern int g_emuBatPct; extern bool g_emuBatCharging;
extern const char *const SCREEN_NAME[];
// by name, not by the enum's number: a screen added to the enum moves those
static std::string scr() { return SCREEN_NAME[uiCurrentScreen()]; }

// handleTouch() polls at 50 Hz off the real clock, so a press has to span
// real time -- the same press/release touch_test drives.
static void pump(int n) { for (int i = 0; i < n; i++) { usleep(30000); loop(); } }
static void click(int x, int y) {
  g_touchX = x; g_touchY = y; g_touchDown = true; emuFireInterrupt(); pump(5);
  g_touchDown = false; emuFireInterrupt(); pump(3);
}
// The last two controller commands, as one number: 0x1129 is SLPOUT, DISPON.
static unsigned lastTwoCmds() {
  size_t n = bus->cmds.size();
  return n < 2 ? 0 : ((unsigned)bus->cmds[n - 2] << 8) | bus->cmds[n - 1];
}

// Runs the real loop() for `ms` of wall time and reports whether a frame was
// flushed in that window.
static bool framesDuring(uint32_t ms) {
  gfx->frameReady = false;
  uint32_t t0 = millis();
  while (millis() - t0 < ms) loop();
  return gfx->frameReady;
}

static int bad=0;
static void ck(bool ok,const char*w){printf("%s  %s\n",ok?"PASS":"FAIL",w); if(!ok)bad++;}

static std::string runConsole(const std::vector<std::string> &lines){
  gIn = lines; gAt = 0;
  char path[] = "power_test_outXXXXXX";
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
  setvbuf(stdout, nullptr, _IONBF, 0);
  // the text log is how the battery's printed percentage is read back below
  char tl[] = "power_test_textXXXXXX"; int tfd = mkstemp(tl); if (tfd >= 0) close(tfd);
  setenv("TP_TEXTLOG", tl, 1);
  // ---- the charger's register tables (AXP2101 datasheet / XPowersLib enums)
  ck(chgCurrentMa(11) == 500, "ICC code 11 is 500 mA (the value pwrSetup() writes: 0.45C on the 1100 mAh cell)");
  ck(chgCurrentMa(10) == 400, "ICC code 10 is 400 mA (Waveshare's own value)");
  ck(chgCurrentMa(4) == 100 && chgCurrentMa(8) == 200, "codes 4..8 are 100..200 mA in 25 mA steps");
  ck(chgCurrentMa(9) == 300 && chgCurrentMa(16) == 1000, "codes 9..16 are 300..1000 mA in 100 mA steps");
  ck(chgCurrentMa(0) == 0 && chgCurrentMa(3) == 0 && chgCurrentMa(17) == 0, "and nothing else reads as a current");
  ck(vbusLimitMa(0) == 100 && vbusLimitMa(1) == 500 && vbusLimitMa(5) == 2000 && vbusLimitMa(6) == 0,
     "VBUS limit codes 0..5 are 100/500/.../2000 mA");
  bool st = true;
  for (uint8_t s = 0; s <= 3; s++) if (std::string(chgStateName(s)) != "charging") st = false;
  ck(st, "trickle, precharge, CC and CV all read as charging");
  ck(std::string(chgStateName(4)) == "done" && std::string(chgStateName(5)) == "none",
     "4 is done and 5 (stopped) is none");

  setup();
  for (int i = 0; i < 4; i++) render();

  // ---- HEALTH carries the charger
  std::string h = runConsole({"HEALTH"});
  ck(h.find("chg state=none icc=500mA vbuslim=500mA usb=1 bat=4100mV pct=87 dmv=") != std::string::npos,
     "typed HEALTH prints the chg line: state, charge current, input limit, voltage, gauge and trend");

  // ---- dimming comes in at 30 s and 2 min (was 90 s and 5 min)
  ck(dimStageFor(29999) == 0 && dimStageFor(30001) == 1, "the panel dims after 30 s idle");
  ck(dimStageFor(119999) == 1 && dimStageFor(120001) == 2, "and drops to near-black after 2 min");

  // ---- awake: full clock, frames drawn, panel on
  ck(!screenOff && getCpuFrequencyMhz() == 240 && panel->lit(), "awake: 240 MHz and the panel on");
  ck(framesDuring(250), "awake: frames are drawn");
  std::string a = runConsole({"HEALTH"});
  ck(a.find("pwr cpu=240 scr=on dim=0 bri=") != std::string::npos && a.find(" radio=off i2s=off panel=soft\n") != std::string::npos,
     "HEALTH's pwr line: 240 MHz, screen on, radio off outside a LAN screen, I2S idle");

  // ---- screen off: the panel sleeps, nothing is drawn, the clock drops
  screenPower(true);
  ck(screenOff && !panel->lit() && panel->brightness == 0, "screen off: brightness 0 and the display off");
  ck(!bus->asleep && bus->cmds.back() == 0x28, "the default off is SOFT: DISPOFF, the controller is not put in SLPIN");
  ck(getCpuFrequencyMhz() == 80, "screen off: the CPU drops to 80 MHz");
  ck(!framesDuring(250), "screen off: no frame is drawn");
  std::string o = runConsole({"HEALTH"});
  ck(o.find("pwr cpu=80 scr=off") != std::string::npos, "and HEALTH says so");

  // ---- back on: everything restored, and the same function does it for touch
  screenPower(false);
  ck(!screenOff && panel->lit() && getCpuFrequencyMhz() == 240 && panel->brightness > 0,
     "screen back on: panel awake, 240 MHz, brightness restored");
  ck(framesDuring(250), "and frames are drawn again");

  ck(bus->cmds.back() == 0x29 && panel->lit(), "a soft wake is DISPON");

  // ---- the console's SLEEP / WAKE run the same paths, in either panel mode
  std::string sl = runConsole({"SLEEP"});
  ck(screenOff && sl.find("scr=off reason=cmd ") != std::string::npos && sl.find("panel=soft") != std::string::npos,
     "SLEEP turns the screen off through screenPower and reports it");
  std::string wk = runConsole({"WAKE"});
  ck(!screenOff && panel->lit() && wk.find("pwr cpu=240 scr=on ") != std::string::npos, "WAKE brings it back and reports it");
  runConsole({"PANELOFF DEEP", "SLEEP"});
  ck(screenOff && bus->asleep && bus->cmds.back() == 0x10, "PANELOFF DEEP: SLEEP sends DISPOFF then SLPIN");
  runConsole({"WAKE"});
  // the library's displayOn() is DISPON-then-SLPOUT; the firmware does it itself
  ck(lastTwoCmds() == 0x1129 && panel->lit(), "and WAKE from SLPIN sends SLPOUT then DISPON");
  runConsole({"PANELOFF SOFT"});
  ck(runConsole({"HEALTH"}).find("panel=soft") != std::string::npos, "PANELOFF SOFT puts the default back");

  // ---- the safety net: a finger on the glass wakes it even if INT never fires
  screenPower(true);
  g_touchDown = true; pump(8);             // no emuFireInterrupt(): INT stays silent
  g_touchDown = false; pump(3);
  ck(!screenOff && panel->lit(), "with the screen off, touch is polled: a touch with no INT edge still wakes");
  std::string tl2 = runConsole({"HEALTH"});
  unsigned long irq = 0, irqoff = 0, readsoff = 0, ptsoff = 0;
  size_t tp = tl2.find("touch irq=");
  bool tparsed = tp != std::string::npos &&
      sscanf(tl2.c_str() + tp, "touch irq=%lu irqoff=%lu readsoff=%lu ptsoff=%lu", &irq, &irqoff, &readsoff, &ptsoff) == 4;
  ck(tparsed && readsoff > 0 && ptsoff > 0 && irqoff == 0,
     "HEALTH's touch line counts reads and points while off (and no INT edge)");
  ck(tl2.find(" readmax=") != std::string::npos && tl2.find(" int=1\n") != std::string::npos,
     "and the slowest read and TP_INT's level");

  // ---- auto-off: two minutes untouched on the main screen
  ck(scr() == "main", "auto-off: on the main screen");
  // autoOffHeldAt is back-dated with lastInteract each time, so it is the
  // rule under test that decides, not time an earlier screen held the timer
  lastInteract = millis() - 119000; autoOffHeldAt = millis() - 119000; loop();
  ck(!screenOff, "auto-off: still on at 119 s");
  lastInteract = millis() - 121000; autoOffHeldAt = millis() - 121000; loop();
  ck(screenOff && !panel->lit() && getCpuFrequencyMhz() == 80, "auto-off: off at 120 s on SCR_MAIN (display off, 80 MHz)");
  std::string ao = runConsole({"HEALTH"});
  ck(ao.find("pwr cpu=80 scr=off reason=auto ") != std::string::npos, "HEALTH says scr=off reason=auto");

  // ---- the touch that wakes it does nothing else
  int tbx, tby; uiButtonAt(3, &tbx, &tby, nullptr);    // the training button
  trainOpen = false;
  click(tbx, tby);
  ck(!screenOff && panel->lit(), "a touch wakes the screen from auto-off");
  ck(!trainOpen && scr() == "main", "and the waking tap is swallowed (training did not open)");
  // the same after a PWR press, where the screen was NOT dimmed first
  screenPower(true);
  ck(runConsole({"HEALTH"}).find("scr=off reason=pwr ") != std::string::npos, "HEALTH says reason=pwr after the key");
  click(tbx, tby);
  ck(!screenOff && !trainOpen, "after a PWR press too, the waking tap only wakes");
  click(tbx, tby);
  ck(trainOpen, "control: the same tap on an awake screen does open training");
  trainOpen = false; loop();

  // ---- a serial command counts as activity
  lastInteract = millis() - 121000; autoOffHeldAt = millis() - 121000;
  runConsole({"STATS"});
  loop();
  ck(!screenOff, "a serial command resets the auto-off timer");

  // ---- never in a battle; and the time spent there does not count afterwards
  startBattle(19, 5);
  ck(scr() == "battle", "battle: on the battle screen");
  lastInteract = millis() - 300000; autoOffHeldAt = millis() - 300000; loop();
  ck(!screenOff, "battle: no auto-off after 5 min untouched");
  battleOpen = false; loop();
  ck(scr() == "main" && !screenOff, "back on main after a long battle: the screen stays on");
  autoOffHeldAt = millis() - 121000; loop();
  ck(screenOff, "and goes off once main has been idle for 2 min itself");
  screenPower(false);
  ck(runConsole({"HEALTH"}).find("scr=on ") != std::string::npos, "control: on again");

  // ---- a wake LATER in the same loop pass than loop()'s `now` (the board's order)
  // loop() reads now = millis() at the top; the touch or serial WAKE that turns
  // the screen on stamps lastInteract with a later millis(); updateBrightness and
  // autoOffTick then run with the older `now`. An unsigned now - lastInteract
  // wrapped to ~49 days and blanked the screen again within a second.
  for (int pass = 0; pass < 2; pass++) {
    if (pass) { lastInteract = millis() - 121000; autoOffHeldAt = millis() - 121000; loop(); }
    else screenPower(true);
    ck(screenOff && gBrightness == 0 && runConsole({"HEALTH"}).find(" bri=0 ") != std::string::npos,
       pass ? "auto-off reports bri=0" : "off reports bri=0 at once");
    autoOffHeldAt = pass ? millis() : 0;     // 0 as on a board that never left main
    uint32_t now = millis();                 // loop()'s top
    usleep(3000);
    screenPower(false);                      // the wake, later in the pass
    ck(lastInteract > now, "the wake stamped lastInteract after loop()'s now");
    updateBrightness(now);
    autoOffTick(now);
    ck(!screenOff && dimStage == 0 && gBrightness > 8,
       pass ? "wake in the same pass, autoOffHeldAt = now: stays on, undimmed"
            : "wake in the same pass, autoOffHeldAt = 0: stays on, undimmed");
    for (int i = 0; i < 20; i++) { usleep(2000); loop(); }
    ck(!screenOff && dimStage == 0, "and still on after the next loop passes");
  }

  // ---- why the screen came on: the wake line counts each path
  {
    unsigned long w0[3] = {0, 0, 0}, w1[3] = {0, 0, 0}, e0 = 0, e1 = 0;
    char last[16] = "";
    auto wakeLine = [&](unsigned long *w, unsigned long *err) {
      std::string h = runConsole({"HEALTH"});
      size_t p = h.find("wake last=");
      return p != std::string::npos &&
             sscanf(h.c_str() + p, "wake last=%15s pwr=%lu touch=%lu cmd=%lu pmuerr=%lu",
                    last, &w[0], &w[1], &w[2], err) == 5;
    };
    ck(wakeLine(w0, &e0), "HEALTH has a wake line: last= pwr= touch= cmd= pmuerr=");
    runConsole({"SLEEP", "WAKE"});
    ck(wakeLine(w1, &e1) && !strcmp(last, "cmd") && w1[2] == w0[2] + 1 && w1[0] == w0[0] && w1[1] == w0[1],
       "SLEEP then WAKE: last=cmd, cmd counted once");
    runConsole({"SLEEP"});
    int bx, by; uiButtonAt(3, &bx, &by, nullptr);
    click(bx, by);
    unsigned long w2[3]; wakeLine(w2, &e1);
    ck(!screenOff && !strcmp(last, "touch") && w2[1] == w1[1] + 1, "a touch wake: last=touch, touch counted");
    runConsole({"SLEEP"});
    g_emuPmuSts[1] = 0x08;                     // PKEY_SHORT latched
    for (int i = 0; i < 20 && screenOff; i++) { usleep(30000); loop(); }
    unsigned long w3[3]; wakeLine(w3, &e1);
    ck(!screenOff && !strcmp(last, "pwr") && w3[0] == w2[0] + 1, "a PWR short press wake: last=pwr, pwr counted");

    // ---- a failed PMU read is not a key press (the v10c SLEEP that woke itself)
    // XPowersLib turned a failed read (-1) into 0xFF, every interrupt bit set:
    // a phantom short press toggled the screen back on.
    PwrIrq q;
    ck(!pwrDecodeIrq(-1, 0, 0, &q) && !pwrDecodeIrq(0, -1, 0, &q) && !pwrDecodeIrq(0, 0, -1, &q) &&
       !q.shortPress && !q.longPress && !q.lowBat, "pwrDecodeIrq: any failed read decodes as nothing");
    ck(!pwrDecodeIrq(0xFF, 0xFF, 0xFF, &q) && !q.shortPress, "and so does all-0xFF");
    ck(pwrDecodeIrq(0, 0x08, 0, &q) && q.shortPress && !q.longPress && !q.lowBat &&
       pwrDecodeIrq(0, 0x04, 0, &q) && q.longPress && !q.shortPress &&
       pwrDecodeIrq(0x40, 0, 0, &q) && q.lowBat, "control: the real bits decode (short 0x08, long 0x04 of INTSTS2; low 0xC0 of INTSTS1)");
    unsigned long e2 = e1;
    for (int k = 0; k < 2; k++) {
      runConsole({"SLEEP"});
      for (int i = 0; i < 3; i++) g_emuPmuSts[i] = k ? 0xFF : -1;
      for (int i = 0; i < 12; i++) { usleep(30000); loop(); }   // > 250 ms: pwrPoll ran
      unsigned long w4[3], e3 = 0; wakeLine(w4, &e3);
      ck(screenOff && w4[0] == w3[0] && e3 > e2,
         k ? "PMU status all 0xFF while off: the screen stays off, pmuerr counts it"
           : "PMU reads failing while off: the screen stays off, pmuerr counts it");
      e2 = e3;
      for (int i = 0; i < 3; i++) g_emuPmuSts[i] = 0;
    }
    runConsole({"WAKE"});
  }

  // ---- the touch read's Stream timeout, and slow reads counted
  ck(Wire.streamTimeoutMs <= 20, "setup() bounds Wire's Stream timeout (readBytes on a short read), not left at 1000 ms");
  {
    runConsole({"SLEEP"});
    g_emuTouchStallMs = 600;
    for (int i = 0; i < 30 && g_emuTouchStallMs; i++) { usleep(30000); loop(); }
    std::string h = runConsole({"HEALTH"});
    unsigned long slow = 0, at = 0;
    size_t p = h.find(" slow=");
    bool got = p != std::string::npos && sscanf(h.c_str() + p, " slow=%lu slowat=%lus", &slow, &at) == 2;
    unsigned long nowS = millis() / 1000;
    ck(got && slow == 1 && at <= nowS && at + 2 >= nowS && at > 0,
       "a 600 ms touch read: HEALTH counts slow=1 and slowat= its uptime");
    runConsole({"WAKE"});
  }

  // ---- the battery percentage: readable and inside the round glass
  struct { int pct; bool chg; const char *txt; } cases[] = {
    { 5, false, "5%" }, { 22, false, "22%" }, { 100, false, "100%" }, { 100, true, "100%" /* not printed: v13q */ }, { -1, false, "--" } };
  for (auto &c : cases) {
    g_emuBatPct = c.pct; g_emuBatCharging = c.chg;
    int x, y, w, h; uiBatteryBox(&x, &y, &w, &h);
    int half = uiSafeHalfWidthFor(y, y + h);
    char what[160];
    snprintf(what, sizeof what, "battery %s%s: the icon and text fit the chord (%d..%d within +-%d)",
             c.txt, c.chg ? " charging" : "", x - 233, x + w - 233, half);
    ck(x >= 233 - half && x + w <= 233 + half, what);
    int sx, sy, sw, sh; uiSaveWarnBox(&sx, &sy, &sw, &sh);
    int shalf = uiSafeHalfWidthFor(sy, sy + sh);
    snprintf(what, sizeof what, "battery %s: the save warning fits the chord and sits clear of it", c.txt);
    ck(sx >= 233 - shalf && sx + sw < x, what);
    snprintf(what, sizeof what, "battery %s: clear of the title (ends at y %d, title from 52)", c.txt, y + h);
    ck(y + h < 52, what);
    gfx->tlog.clear();
    drawBattery();
    if (c.chg) {
      // v13q: on the charger no number prints (the gauge reads high there);
      // the bolt stands in the text's place, inside the box and the chord
      int bx, by, bw, bh; uiBatteryBoltRect(&bx, &by, &bw, &bh);
      int bhalf = uiSafeHalfWidthFor(by, by + bh);
      snprintf(what, sizeof what, "battery %s charging: no number prints (tlog \"%.20s\"), the bolt %d..%d ends the box at %d, inside the chord, the group centred",
               c.txt, gfx->tlog.c_str(), bx, bx + bw, x + w);
      ck(gfx->tlog.empty() && bx + bw == x + w && bx >= x && bx >= 233 - bhalf && bx + bw <= 233 + bhalf &&
         abs(2 * x + w - 2 * 233) <= 1, what);
      continue;
    }
    // size \t x \t y \t colour \t text
    int ts = 0, tx = 0, ty = 0; unsigned col = 0; char t[32] = {0};
    bool got = sscanf(gfx->tlog.c_str(), "%d\t%d\t%d\t%u\t%31s", &ts, &tx, &ty, &col, t) == 5;
    snprintf(what, sizeof what, "battery %s: prints \"%s\" at size >= 2 (got \"%s\" size %d)", c.txt, c.txt, t, ts);
    ck(got && std::string(t) == c.txt && ts >= 2, what);
    int tw = (int)strlen(t) * 6 * ts - ts, th = 8 * ts;   // inked: the last glyph's blank column dropped
    int thalf = uiSafeHalfWidthFor(ty, ty + th);
    snprintf(what, sizeof what, "battery %s: the printed text itself lies inside the chord", c.txt);
    ck(got && tx >= 233 - thalf && tx + tw <= 233 + thalf && tx >= x && tx + tw <= x + w, what);
    snprintf(what, sizeof what, "battery %s: the group is centred on its ink (text ink ends at %d, the box at %d)",
             c.txt, tx + tw, x + w);
    ck(got && tx + tw == x + w && abs(2 * x + w - 2 * 233) <= 1, what);
  }
  g_emuBatPct = 87; g_emuBatCharging = false;
  remove(tl);

  printf("%s\n", bad ? "FAILURES" : "all good");
  return bad ? 1 : 0;
}
