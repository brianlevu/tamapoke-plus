// Touch stub: the SDL layer writes the mouse position/state into these globals
// and the sketch reads them through the same API as the real CST9217.
#pragma once
#include "Arduino.h"

extern volatile int g_touchX, g_touchY;
extern volatile bool g_touchDown;
// A test sets this to make the NEXT read stall that long, as a CST9217 read
// has on the board.
inline uint32_t g_emuTouchStallMs = 0;

class TouchDrvCST92xx {
public:
  void setPins(int, int) {}
  bool begin(class FakeWire &, uint8_t, int, int) { return true; }
  void reset() {}
  void setMaxCoordinates(int, int) {}
  void setMirrorXY(bool, bool) {}
  uint8_t getPoint(int16_t *x, int16_t *y, uint8_t) {
    if (g_emuTouchStallMs) {           // delay() is a no-op here, so spin on the clock
      uint32_t t0 = millis();
      while (millis() - t0 < g_emuTouchStallMs) {}
      g_emuTouchStallMs = 0;
    }
    if (!g_touchDown) return 0;
    *x = g_touchX;
    *y = g_touchY;
    return 1;
  }
};
