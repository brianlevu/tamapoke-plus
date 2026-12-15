#include <string>
#include <cstdio>
#include <cstdlib>
// Desktop stand-in for Arduino_GFX. Renders into the same RGB565 framebuffer
// the real Arduino_Canvas uses; flush() just marks the frame ready for SDL.
#pragma once
#include "Arduino.h"
#include <vector>
#include <algorithm>

#define RGB565_BLACK 0x0000
#define RGB565_WHITE 0xFFFF
#define RGB565_RED 0xF800
#define RGB565_GREEN 0x07E0
#define RGB565_BLUE 0x001F

extern const uint8_t GLCD_FONT[];   // classic 5x7, from the real library

// The bus records the controller commands sent through it and tracks the two
// states that decide whether the panel shows anything: asleep (SLPIN/SLPOUT)
// and display on (DISPOFF/DISPON). power_test reads both, and the order.
//
// v12e: it is also the PANEL'S OWN MEMORY (GRAM). The firmware sends the panel
// only the windows that changed (tpFlush in the sketch), so what the glass
// shows is no longer simply the canvas. writeAddrWindow + writeBytes land here
// exactly as the real CO5300 takes them -- big-endian RGB565, row by row inside
// the window -- and the canvas's flush() compares the glass part of this GRAM
// with the canvas after every frame. A window the firmware forgot to send
// shows up as panelBadFrames, with no board in the loop. DISPOFF and SLPIN
// scramble it, so a wake that does not resend everything is caught too (the
// real controller keeps GRAM through a soft off; the emulator is stricter).
class Arduino_DataBus {
public:
  std::vector<uint8_t> cmds;
  bool asleep = false, dispOn = true;
  static const int GW = 466, GH = 466;
  std::vector<uint16_t> gram = std::vector<uint16_t>((size_t)GW * GH, 0xF81F);
  int winX = 0, winY = 0, winW = 0, winH = 0;
  uint32_t winPos = 0;              // pixels written into the current window
  uint64_t pxSent = 0;              // pixels the panel has been sent, ever
  uint32_t windows = 0;             // address windows opened, ever
  uint32_t alignBad = 0;            // windows with an odd x, y, width or height
  uint32_t overrun = 0;             // pixels sent past the end of a window
  uint32_t panelBadFrames = 0;      // flushes after which the glass != the canvas
  int badX = -1, badY = -1;         // the first stale pixel of the last bad frame
  void scramble() { std::fill(gram.begin(), gram.end(), (uint16_t)0xF81F); }
  void sendCommand(uint8_t c) {
    cmds.push_back(c);
    if (c == 0x10) { asleep = true; scramble(); }
    else if (c == 0x11) asleep = false;
    else if (c == 0x28) { dispOn = false; scramble(); }
    else if (c == 0x29) dispOn = true;
  }
  void beginWrite() {}
  void endWrite() {}
  void setWindow(int x, int y, int w, int h) {
    if ((x | y | w | h) & 1) alignBad++;
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > GW || y + h > GH) alignBad++;
    winX = x; winY = y; winW = w; winH = h; winPos = 0; windows++;
  }
  void writeBytes(uint8_t *d, uint32_t len) {
    for (uint32_t i = 0; i + 1 < len; i += 2) {
      uint16_t c = (uint16_t)((d[i] << 8) | d[i + 1]);
      if (winW <= 0 || winPos >= (uint32_t)winW * winH) { overrun++; continue; }
      int x = winX + (int)(winPos % winW), y = winY + (int)(winPos / winW);
      winPos++;
      if (x >= 0 && y >= 0 && x < GW && y < GH) gram[(size_t)y * GW + x] = c;
      pxSent++;
    }
  }
  // the glass is r 233 about (233, 233): pixels past it exist in GRAM but are
  // never seen, so the firmware is free not to send them
  bool checkGlass(const uint16_t *fb) {
    for (int y = 0; y < GH; y++)
      for (int x = 0; x < GW; x++) {
        int dx = x - 233, dy = y - 233;
        if (dx * dx + dy * dy > 233 * 233) continue;
        if (gram[(size_t)y * GW + x] != fb[(size_t)y * GW + x]) {
          badX = x; badY = y;
          // said once per process on stderr, so any test that drives frames shows it
          if (panelBadFrames++ == 0) fprintf(stderr, "PANEL STALE: the glass differs from the canvas at %d,%d\n", x, y);
          return false;
        }
      }
    return true;
  }
};
class Arduino_ESP32QSPI : public Arduino_DataBus {
public:
  Arduino_ESP32QSPI(int, int, int, int, int, int, bool = false) {}
};
// displayOn/displayOff send what the real library sends, in ITS order --
// including displayOn()'s DISPON-before-SLPOUT, which is why the firmware
// wakes the panel itself (panelWake()).
class Arduino_CO5300 {
public:
  Arduino_CO5300(Arduino_DataBus *b, int, int, int, int, int, int, int, int) : _bus(b) {}
  void setBrightness(uint8_t b) { brightness = b; }
  void displayOn() { _bus->sendCommand(0x29); _bus->sendCommand(0x11); }
  void displayOff() { _bus->sendCommand(0x28); _bus->sendCommand(0x10); }
  bool lit() const { return _bus->dispOn && !_bus->asleep; }
  // the real Arduino_CO5300: CASET/PASET when the window moved, then RAMWR;
  // what follows on the bus fills that window from its top-left corner
  void startWrite() { _bus->beginWrite(); }
  void endWrite() { _bus->endWrite(); }
  void writeAddrWindow(int16_t x, int16_t y, uint16_t w, uint16_t h) { _bus->setWindow(x, y, w, h); }
  uint8_t brightness = 255;
  Arduino_DataBus *_bus;
};

// v12e: the sketch's tile tracker (tpFlush) hears about every drawing
// primitive, outermost call only, with the box it can touch and what decides
// its pixels. On the board the same calls come from the TpCanvas subclass's
// overrides of the real library's low-level writers. `cover` = every pixel of
// that box is painted opaquely, from the parameters alone.
inline void (*gfxOpHook)(int x, int y, int w, int h, uint32_t tag, uint32_t a, uint32_t b, bool cover) = nullptr;
inline void (*gfxFlushHook)() = nullptr;
struct GfxOpScope {
  int &d; bool top;
  explicit GfxOpScope(int &depth) : d(depth), top(depth++ == 0) {}
  ~GfxOpScope() { d--; }
};
#define GFX_OP(x, y, w, h, tag, a, b, cover) \
  GfxOpScope _ops(opDepth); \
  if (_ops.top && gfxOpHook) gfxOpHook((x), (y), (w), (h), (tag), (uint32_t)(a), (uint32_t)(b), (cover))

class Arduino_Canvas {
public:
  int16_t _w, _h;
  Arduino_CO5300 *_panel;
  std::vector<uint16_t> fb;
  int16_t cx = 0, cy = 0;
  uint16_t textColor = 0xFFFF;
  uint8_t textSize = 1;    // height scale (and width, unless textSizeX says otherwise)
  uint8_t textSizeX = 1;
  volatile bool frameReady = false;

  Arduino_Canvas(int16_t w, int16_t h, Arduino_CO5300 *p)
      : _w(w), _h(h), _panel(p), fb(w * h, 0) {}

  bool begin(uint32_t = 0) { return true; }
  std::string tlog;
  // TP_TEXTLOG is read once: it is fixed for the life of the process, and
  // print() runs for every string of every frame.
  static const char *textLogPath() { static const char *p = getenv("TP_TEXTLOG"); return p; }
  int opDepth = 0;
  // v12e: the sketch decides what reaches the panel (gfxFlushHook = tpFlush);
  // then the glass is checked against the canvas. With no sketch hooked in,
  // the panel is simply the canvas, as before.
  void flush() {
    if (_panel && _panel->_bus) {
      Arduino_DataBus *b = _panel->_bus;
      if (gfxFlushHook) { gfxFlushHook(); b->checkGlass(fb.data()); }
      else b->gram = fb;
    }
    frameReady = true; const char *e = textLogPath(); if (e) { FILE *f = fopen(e, "w"); if (f) { fputs(tlog.c_str(), f); fclose(f); } } tlog.clear(); }
  const uint16_t *buffer() const { return fb.data(); }
  // the real Arduino_Canvas (GFX Library 1.7) exposes its PSRAM framebuffer
  uint16_t *getFramebuffer() { return fb.data(); }

  // pixels the primitives wrote since the counter was last cleared (a test's ceiling on a frame)
  uint64_t pxWritten = 0;
  inline void px(int x, int y, uint16_t c) {
    if (x < 0 || y < 0 || x >= _w || y >= _h) return;
    fb[(size_t)y * _w + x] = c;
    pxWritten++;
  }

  void fillScreen(uint16_t c) { GFX_OP(0, 0, _w, _h, 2, c, 0, true); std::fill(fb.begin(), fb.end(), c); pxWritten += fb.size(); }

  void fillRect(int x, int y, int w, int h, uint16_t c) {
    GFX_OP(x, y, w, h, 3, c, 0, true);
    if (w < 0) { x += w; w = -w; }
    if (h < 0) { y += h; h = -h; }
    for (int j = 0; j < h; j++)
      for (int i = 0; i < w; i++) px(x + i, y + j, c);
  }
  void drawFastHLine(int x, int y, int w, uint16_t c) { fillRect(x, y, w, 1, c); }
  void drawFastVLine(int x, int y, int h, uint16_t c) { fillRect(x, y, 1, h, c); }
  void drawRect(int x, int y, int w, int h, uint16_t c) {
    GFX_OP(x, y, w, h, 4, c, 0, false);
    fillRect(x, y, w, 1, c); fillRect(x, y + h - 1, w, 1, c);
    fillRect(x, y, 1, h, c); fillRect(x + w - 1, y, 1, h, c);
  }

  void fillCircle(int x0, int y0, int r, uint16_t c) {
    GFX_OP(x0 - r, y0 - r, 2 * r + 1, 2 * r + 1, 5, c, r, false);
    if (r < 0) return;
    for (int y = -r; y <= r; y++)
      for (int x = -r; x <= r; x++)
        if (x * x + y * y <= r * r) px(x0 + x, y0 + y, c);
  }
  void drawCircle(int x0, int y0, int r, uint16_t c) {
    GFX_OP(x0 - r, y0 - r, 2 * r + 1, 2 * r + 1, 6, c, r, false);
    if (r <= 0) return;
    int f = 1 - r, ddx = 1, ddy = -2 * r, x = 0, y = r;
    px(x0, y0 + r, c); px(x0, y0 - r, c); px(x0 + r, y0, c); px(x0 - r, y0, c);
    while (x < y) {
      if (f >= 0) { y--; ddy += 2; f += ddy; }
      x++; ddx += 2; f += ddx;
      px(x0 + x, y0 + y, c); px(x0 - x, y0 + y, c);
      px(x0 + x, y0 - y, c); px(x0 - x, y0 - y, c);
      px(x0 + y, y0 + x, c); px(x0 - y, y0 + x, c);
      px(x0 + y, y0 - x, c); px(x0 - y, y0 - x, c);
    }
  }

  // rounded-rect containment, used by both the filled and outlined versions
  static bool inRR(int x, int y, int rx, int ry, int w, int h, int r) {
    if (x < rx || y < ry || x >= rx + w || y >= ry + h) return false;
    int dx = 0, dy = 0;
    if (x < rx + r) dx = rx + r - x; else if (x >= rx + w - r) dx = x - (rx + w - r - 1);
    if (y < ry + r) dy = ry + r - y; else if (y >= ry + h - r) dy = y - (ry + h - r - 1);
    if (dx == 0 || dy == 0) return true;
    return dx * dx + dy * dy <= r * r;
  }
  void fillRoundRect(int x, int y, int w, int h, int r, uint16_t c) {
    GFX_OP(x, y, w, h, 7, c, r, false);
    if (w <= 0 || h <= 0) return;
    r = std::min(r, std::min(w / 2, h / 2));
    for (int j = y; j < y + h; j++)
      for (int i = x; i < x + w; i++)
        if (inRR(i, j, x, y, w, h, r)) px(i, j, c);
  }
  void drawRoundRect(int x, int y, int w, int h, int r, uint16_t c) {
    GFX_OP(x, y, w, h, 8, c, r, false);
    if (w <= 0 || h <= 0) return;
    r = std::min(r, std::min(w / 2, h / 2));
    for (int j = y; j < y + h; j++)
      for (int i = x; i < x + w; i++)
        if (inRR(i, j, x, y, w, h, r) && !inRR(i, j, x + 1, y + 1, w - 2, h - 2, r))
          px(i, j, c);
  }

  void drawLine(int x0, int y0, int x1, int y1, uint16_t c) {
    GFX_OP(std::min(x0, x1), std::min(y0, y1), abs(x1 - x0) + 1, abs(y1 - y0) + 1, 9, c, (uint32_t)(x0 - x1) * 65599u + (uint32_t)(y0 - y1), false);
    int dx = abs(x1 - x0), dy = -abs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (;;) {
      px(x0, y0, c);
      if (x0 == x1 && y0 == y1) break;
      int e2 = 2 * err;
      if (e2 >= dy) { err += dy; x0 += sx; }
      if (e2 <= dx) { err += dx; y0 += sy; }
    }
  }

  void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) {
    int minx = std::min({ x0, x1, x2 }), maxx = std::max({ x0, x1, x2 });
    int miny = std::min({ y0, y1, y2 }), maxy = std::max({ y0, y1, y2 });
    GFX_OP(minx, miny, maxx - minx + 1, maxy - miny + 1, 10, c, (uint32_t)(x0 * 31 + y0) ^ (uint32_t)(x1 * 37 + y1) * 65599u ^ (uint32_t)(x2 * 41 + y2) * 2654435761u, false);
    auto sign = [](int ax, int ay, int bx, int by, int cx_, int cy_) {
      return (ax - cx_) * (by - cy_) - (bx - cx_) * (ay - cy_);
    };
    for (int y = miny; y <= maxy; y++)
      for (int x = minx; x <= maxx; x++) {
        int d1 = sign(x, y, x0, y0, x1, y1);
        int d2 = sign(x, y, x1, y1, x2, y2);
        int d3 = sign(x, y, x2, y2, x0, y0);
        bool neg = (d1 < 0) || (d2 < 0) || (d3 < 0);
        bool pos = (d1 > 0) || (d2 > 0) || (d3 > 0);
        if (!(neg && pos)) px(x, y, c);
      }
  }

  // --- text: the classic 5x7 glyphs, 6*size advance, same as Adafruit_GFX ---
  void setTextColor(uint16_t c) { textColor = c; }
  void setTextSize(uint8_t s) { textSize = textSizeX = s ? s : 1; }
  // the real library's two-axis form: a narrow face is setTextSize(1, 2)
  void setTextSize(uint8_t sx, uint8_t sy) { textSizeX = sx ? sx : 1; textSize = sy ? sy : 1; }
  void setCursor(int16_t x, int16_t y) { cx = x; cy = y; }

  void drawChar(char ch, int x, int y) {
    GFX_OP(x, y, 6 * textSizeX, 8 * textSize, 11, (uint32_t)(uint8_t)ch | (uint32_t)textSizeX << 8 | (uint32_t)textSize << 16, textColor, false);
    const uint8_t *g = GLCD_FONT + (uint8_t)ch * 5;
    for (int i = 0; i < 5; i++) {
      uint8_t line = g[i];
      for (int j = 0; j < 8; j++, line >>= 1)
        if (line & 1) fillRect(x + i * textSizeX, y + j * textSize, textSizeX, textSize, textColor);
    }
  }
  void print(char ch) {
    if (ch == '\n') { cy += 8 * textSize; cx = 0; return; }
    drawChar(ch, cx, cy);
    cx += 6 * textSizeX;
  }
  void print(const char *s) {
    // size, x, y, colour, [w<width scale> when it differs from size,] text
    if (textLogPath() && *s) { char b[400];
      if (textSizeX != textSize) snprintf(b, sizeof b, "%d\t%d\t%d\t%u\tw%d\t%s\n", (int)textSize, (int)cx, (int)cy, (unsigned)textColor, (int)textSizeX, s);
      else snprintf(b, sizeof b, "%d\t%d\t%d\t%u\t%s\n", (int)textSize, (int)cx, (int)cy, (unsigned)textColor, s);
      tlog += b; }
    while (*s) print(*s++); }
  template <typename... A> void printf(const char *f, A... a) {
    char buf[256];
    snprintf(buf, sizeof(buf), f, a...);
    print(buf);
  }
};
