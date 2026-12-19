// DEVPOWER ON|OFF (v13e): the dev switch that holds the automatic power saves
// off so the USB serial link stays up on a desk.
//   - ON blocks auto-off at 121 s and the idle dim; OFF puts both back
//     (the control: the mechanism is live on the same frame)
//   - STATS and HEALTH print devpower=on|off
//   - RAM only: the NVS store is the same, key for key and byte for byte,
//     after DEVPOWER ON and OFF; and a boot (setup()) clears it
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include <cstdio>
#include <string>
#include <vector>
#include <unistd.h>
#include <cstring>
#include <cstdlib>
uint32_t g_seed = 3; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0; volatile bool g_touchDown = false;

static std::vector<std::string> gIn;
static size_t gAt = 0;
int FakeSerial::available() { return gAt < gIn.size() ? 1 : 0; }
String FakeSerial::readStringUntil(char) {
  if (gAt >= gIn.size()) return String("");
  return String(gIn[gAt++].c_str());
}
void FakeESP::restart() {}

void setup(); void render(); void handleSerial(); void loop();
extern bool screenOff;
extern uint8_t dimStage, gBrightness;
extern uint32_t lastInteract, autoOffHeldAt;
void screenPower(bool off);
bool autoOffAllowed();

static int bad = 0;
static void ck(bool ok, const char *w) { printf("%s  %s\n", ok ? "PASS" : "FAIL", w); if (!ok) bad++; }

static std::string runConsole(const std::vector<std::string> &lines) {
  gIn = lines; gAt = 0;
  char path[] = "devpower_test_outXXXXXX";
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
  std::string out; char b[4096]; ssize_t n;
  while ((n = read(fd, b, sizeof(b))) > 0) out.append(b, (size_t)n);
  close(fd); remove(path);
  return out;
}
static bool has(const std::string &s, const char *w) { return s.find(w) != std::string::npos; }
// Two minutes and a second untouched, then one pass of the loop.
static void idle121() { lastInteract = millis() - 121000; autoOffHeldAt = millis() - 121000; loop(); }

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setup();
  for (int i = 0; i < 4; i++) render();

  ck(has(runConsole({"STATS"}), "devpower=off\n") && has(runConsole({"HEALTH"}), "devpower=off\n"),
     "a fresh boot: STATS and HEALTH say devpower=off");

  NvsStore before = nvs();
  std::string r = runConsole({"DEVPOWER ON"});
  ck(has(r, "devpower=on\n") && has(r, "DONE"), "DEVPOWER ON answers devpower=on, DONE");
  ck(has(runConsole({"STATS"}), "devpower=on\n") && has(runConsole({"HEALTH"}), "devpower=on\n"),
     "STATS and HEALTH say devpower=on");
  ck(!autoOffAllowed(), "ON: autoOffAllowed() says no on the main screen");
  idle121();
  ck(!screenOff, "ON: still on after 121 s untouched (auto-off held)");
  ck(dimStage == 0 && gBrightness > 60, "ON: no idle dim either (stage 0, full brightness)");
  ck(nvs() == before, "ON wrote nothing: the NVS store is the same, key for key and byte for byte");

  r = runConsole({"DEVPOWER OFF"});
  ck(has(r, "devpower=off\n"), "DEVPOWER OFF answers devpower=off");
  ck(nvs() == before, "OFF wrote nothing either");
  idle121();
  ck(screenOff, "OFF: the same 121 s turns the screen off (the mechanism is live)");
  screenPower(false);
  lastInteract = millis() - 40000; autoOffHeldAt = millis(); loop();
  ck(dimStage == 1, "OFF: 40 s untouched dims again");

  runConsole({"DEVPOWER ON"});
  setup();   // a boot: RAM is the only place the switch ever lived
  ck(has(runConsole({"STATS"}), "devpower=off\n"), "a boot clears it: STATS says devpower=off after setup()");
  idle121();
  ck(screenOff, "and after that boot, auto-off works again");

  printf("%s\n", bad ? "FAILURES" : "all good");
  return bad ? 1 : 0;
}
