// The emulator's millis(). Its own translation unit so the headless tests link
// the same clock the SDL binary runs -- a copy in the test would let the test
// pass while --fast still broke touch in the real thing.
#include "Arduino.h"
#include <chrono>

extern volatile bool g_touchDown;   // SDL layer: mouse button state
extern bool wasPressed;             // sketch: a gesture is being tracked

static std::chrono::steady_clock::time_point g_tLast = std::chrono::steady_clock::now();
static uint64_t g_virtUs = 0;      // accumulated in us so the scaling cannot drift
static uint32_t g_timeScale = 1;   // >1 makes in-game minutes pass faster

// Stops the clock for the tap audit (sound_test): the frame before and after a
// gesture must differ only because of the gesture, not because an animation
// moved on a frame in between.
static bool g_frozen = false;
static uint32_t g_frozenMs = 0;
uint32_t millis();
void emuFreezeClock(bool on) {
  if (on && !g_frozen) g_frozenMs = millis();
  if (!on && g_frozen) {
    // resume FROM the frozen value, so time stepped while frozen is kept and
    // the clock never runs backwards on the sketch
    g_virtUs = (uint64_t)g_frozenMs * 1000;
    g_tLast = std::chrono::steady_clock::now();
  }
  g_frozen = on;
}
// While frozen, move the clock by exactly ms. nav_test drives gestures this
// way: a "900 ms swipe" is then 900 ms to the gesture reader however long each
// rendered frame takes on a loaded machine.
void emuClockStep(uint32_t ms) { if (g_frozen) g_frozenMs += ms; }
// Freeze the clock AT ms: every --shot pins it before setup() (v13b, and the
// battle lane before it), so a shot is the same bytes every run. A shot that
// read the wall clock moved with the host's speed: evolving, pet_idle,
// x_poops, x_game and the battle idle poses all differed between two runs.
void emuClockPin(uint32_t ms) { g_frozen = true; g_frozenMs = ms; }
bool emuClockFrozen() { return g_frozen; }

void emuSetTimeScale(uint32_t s) { g_timeScale = s ? s : 1; }
uint32_t emuTimeScale() { return g_timeScale; }

// The sketch times gestures off this same clock -- a tap needs dt < 1500 and a
// swipe dt < 800 -- so scaling it wholesale shrinks the window you have to
// click in to 1500/scale real ms. At --fast 60 that is 25 ms, i.e. touch is
// unusable. So the scale is suspended for as long as a gesture is in flight:
// game time runs fast while you are not touching the panel, and real-time the
// moment you are. Accumulating (rather than scaling total elapsed time) keeps
// it monotonic across a change of rate.
uint32_t millis() {
  if (g_frozen) return g_frozenMs;
  auto now = std::chrono::steady_clock::now();
  uint64_t dus = std::chrono::duration_cast<std::chrono::microseconds>(now - g_tLast).count();
  g_tLast = now;
  bool gesturing = g_touchDown || wasPressed;   // press .. release resolved
  g_virtUs += dus * (gesturing ? 1 : g_timeScale);
  return (uint32_t)(g_virtUs / 1000);
}

// Real elapsed microseconds since start, never scaled or frozen: the render-cost
// counter (HEALTH's "render main") measures how long a frame took to DRAW, and
// on the host that is wall-clock time.
uint32_t micros() {
  static const auto t0 = std::chrono::steady_clock::now();
  return (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(
             std::chrono::steady_clock::now() - t0).count();
}
