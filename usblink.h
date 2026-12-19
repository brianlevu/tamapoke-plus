// The USB link monitor (v12g): passive. It watches the USB-Serial-JTAG link
// and, when the link dies, writes down what the board was doing -- it never
// touches the link itself.
//
// Why: on 2026-12-14 the USB serial died for good five times (board B on
// v11d..v12e, board A on v12f) while the game ran on, each time 20-45 s after a
// burst of heavy drawing (FLUSH FULL, a perf sweep or SLEEP/WAKE cycles). Even
// esptool's DTR/RTS reset failed, and the USB-Serial-JTAG HARDWARE does that
// reset, so the wedge is below the Arduino serial code. Only a PMU power cycle
// brought it back.
//
// v12f tried to heal it by dropping the D+ pull-up. That made it worse:
// the board left the bus for good, and a heal fired on a live link too
// (macOS can take over 3 s to send SOF again after a re-plug). So v12g only
// RECORDS: when SOF -- which a live host sends every 1 ms -- stops for
// USBLINK_DEAD_MS with USB power present, after SOF had been seen this boot,
// the sketch stores a death record in NVS. It writes a second record
// USBLINK_ALIVE_MS later saying whether loop() was still running. RTC memory
// would not do: the PMU power cycle that recovery needs wipes it.
//
// Pure logic, no hardware: the sketch samples the registers (usbhw.cpp on a
// board, host_impl.cpp in the emulator) and stores what usbLinkTick() asks for.
#pragma once
#include <stdint.h>
#include <stddef.h>

// What the sketch reads off the controller each loop pass.
struct UsbLinkSample {
  bool vbus;          // the PMU sees USB power (usbPresent(), cached ~2 s)
  bool plug;          // HWCDC::isPlugged(): SOF in the last few ms (the IDF monitor)
  uint16_t frame;     // SOF frame number (11 bits): it moves every 1 ms while a host talks to us
  bool inToken;       // the host polled our bulk IN endpoint since the last sample (latched)
  uint8_t ep1Wr, ep1Rd;  // the IN endpoint's FIFO write/read addresses
};

// What usbLinkTick() asks the sketch to do.
enum : uint8_t {
  USBLINK_NONE = 0,
  USBLINK_REC_DEATH,  // store the death record now
  USBLINK_REC_ALIVE,  // USBLINK_ALIVE_MS after it: store "loop() still runs"
};

#define USBLINK_DEAD_MS 3000UL    // no SOF this long, on USB power, after SOF was seen: dead
#define USBLINK_ALIVE_MS 60000UL
#define USBLINK_GAP_MS 500UL      // a longer gap between samples proves nothing about SOF

struct UsbLink {
  bool started;            // the first sample stamps every clock (setup() can take seconds)
  uint32_t lastSampleMs;
  uint32_t lastSofMs;      // the last time the frame number moved (or the start of a grace)
  uint32_t lastTokMs;      // the last IN token from the host
  uint32_t lastRxMs;       // the last console line from the host
  uint16_t lastFrame;
  bool haveFrame;
  bool sofSeen;            // SOF has moved on this power-up: a host was really there
  bool lastPlug;
  uint32_t plugFlaps;      // isPlugged() changes since boot
  uint8_t lastWr, lastRd;
  // deaths this boot
  bool dead;               // SOF is gone right now
  uint32_t deadAtMs;
  uint32_t deaths;         // episodes this boot (only the first is stored)
  bool deathStored, aliveStored;
  uint32_t storedDeathAtMs;
  uint32_t loopsSinceDeath;   // samples taken since the stored death
  bool sofBackSinceDeath;     // the frame number moved again after it
};

void usbLinkInit(UsbLink &u);
// One loop pass. Returns the USBLINK_* record the sketch must store.
uint8_t usbLinkTick(UsbLink &u, const UsbLinkSample &s, uint32_t now);
// A console line arrived.
void usbLinkOnRx(UsbLink &u, uint32_t now);
// Time since t, never negative (a stamp taken later than `now` reads as 0).
uint32_t usbLinkAgo(uint32_t now, uint32_t t);

// ---- The death record (NVS namespace "usbdeath", keys "d" and "a") ----
//
// One fixed 64-byte blob per key: "d" is written when the link died, "a"
// USBLINK_ALIVE_MS later. Each holds what the board was doing at that moment.
// Its own namespace, so it can never share a key with the save ("tamapoke"),
// and EXPORT, IMPORT and WIPE, which only walk or clear "tamapoke", never
// see it. At most one of each per boot (usbLinkTick), and the sketch skips the
// write when NVS is low on space, so it can never be what fills the
// partition the save lives in.
#define USBDEATH_MAGIC 0xD3A7
#define USBDEATH_VERSION 1
enum : uint8_t { USBDEATH_DEATH = 1, USBDEATH_ALIVE = 2 };

struct UsbDeathRec {
  uint16_t magic;
  uint8_t version, kind;     // USBDEATH_DEATH / USBDEATH_ALIVE
  uint32_t upMs;             // uptime when written
  uint32_t deadAtMs;         // uptime the link died (both records)
  uint32_t sofAgoMs, tokAgoMs, rxAgoMs;  // ms since SOF, an IN token, a console line
  uint32_t heap;             // free internal heap
  uint32_t usbErr;           // latched bus errors since boot
  uint32_t plugFlaps;        // isPlugged() changes since boot
  uint32_t renderAvgUs, renderMaxUs;  // main-screen frame time since boot
  uint32_t loops;            // ALIVE: loop passes since the death (0 = loop() stopped)
  uint32_t deaths;           // SOF losses this boot (only the first is stored)
  uint16_t cpuMhz;
  uint8_t screen;            // uiCurrentScreen()
  uint8_t scrOff, dim, flushFull;  // screen off, dim stage, FLUSH FULL on
  uint8_t ep1Wr, ep1Rd;      // the IN FIFO's write/read addresses
  uint8_t plug, vbus;        // isPlugged() and USB power when written
  uint8_t sofBack;           // ALIVE: SOF moved again after the death
};
static_assert(sizeof(UsbDeathRec) == 64, "UsbDeathRec is stored raw in NVS: append, never reorder");

// True if `len` bytes at `r` are a record this build can read.
bool usbDeathValid(const UsbDeathRec &r, size_t len);
// One console line ("usbdeath d up=... "), screen names from `scrName`.
// Returns the length written.
int usbDeathFormat(char *out, size_t n, const UsbDeathRec &r, const char *scrName);
