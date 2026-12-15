// The USB link watchdog (v12f): when the USB serial goes silent for good while
// the game keeps running, re-enumerate it from the firmware side instead of
// needing a PMU power cycle.
//
// Why (2026-12-14, board B, four times on v11d..v12e): serial stopped for good
// while the firmware ran on; the port stayed enumerated, it returned 0 bytes,
// and even esptool's DTR/RTS reset failed. That reset is done by the
// USB-Serial-JTAG HARDWARE, not by HWCDC, so the wedge sits below the Arduino
// serial code -- in the link or the controller. The only thing that cleared it
// was a disconnect (holding PWR 6 s drops the board off the bus). This module
// decides when to fake that disconnect: drop the D+ pull-up for
// USBLINK_OFF_MS, so the host sees an unplug and enumerates the board afresh.
//
// Pure logic, no hardware: the sketch samples the registers (usbHwSample in
// usbhw.cpp on a board, host_impl.cpp in the emulator) and acts on what
// usbLinkTick() returns. Everything is gated on VBUS, so on battery it never
// acts and costs nothing.
#pragma once
#include <stdint.h>

// What the sketch reads off the controller each loop pass.
struct UsbLinkSample {
  bool vbus;          // the PMU sees USB power (usbPresent())
  uint16_t frame;     // SOF frame number (11 bits): it moves every 1 ms while a host talks to us
  bool inToken;       // the host polled our bulk IN endpoint since the last sample (latched in hardware)
  uint8_t ep1Wr, ep1Rd;  // the IN endpoint's FIFO write/read addresses (data waiting when they differ)
};

// Why a heal ran. The order is the order HEALTH prints the counts in.
enum : uint8_t {
  USBLINK_WHY_NOSOF = 0,  // USB power but no SOF for USBLINK_NOSOF_MS: the host stopped talking to us
  USBLINK_WHY_WAKE,       // the screen woke on USB power and no host has polled or written for a minute
  USBLINK_WHY_STALL,      // the host polls, data waits in the FIFO, and none of it moves
  USBLINK_WHY_CMD,        // USBRESET on the console
  USBLINK_WHY_COUNT
};

// What usbLinkTick() asks the sketch to do.
enum : uint8_t {
  USBLINK_NONE = 0,
  USBLINK_PULL_OFF,       // drop the pull-up (light heal)
  USBLINK_PULL_OFF_FULL,  // reset the USB-Serial-JTAG block, then drop the pull-up
  USBLINK_PULL_ON,        // the disconnect has lasted long enough: pull-up back on
};

#define USBLINK_OFF_MS 200UL          // a host sees an unplug after 2.5 us of SE0; hubs debounce ~100 ms
#define USBLINK_NOSOF_MS 3000UL       // SOF arrives every 1 ms from any awake host
#define USBLINK_IDLE_MS 60000UL       // "no host is using the port" for the wake heal
#define USBLINK_STALL_MS 5000UL
#define USBLINK_GAP_MS 500UL          // a longer gap between samples proves nothing about SOF
#define USBLINK_NOSOF_TRIES 3         // per episode: then stop until SOF comes back or VBUS drops

struct UsbLink {
  uint32_t lastSampleMs;
  uint32_t lastSofMs;      // the last time the frame number moved (or the start of the grace)
  uint32_t lastTokMs;      // the last IN token from the host
  uint32_t lastRxMs;       // the last console line from the host
  uint16_t lastFrame;
  bool haveFrame;
  uint8_t lastWr, lastRd;  // the IN FIFO's addresses at the last sample, for HEALTH
  // the no-SOF episode: tries so far, and when the next one may run
  uint8_t nosofTries;
  uint32_t nosofNextMs;
  // the stall window: since when, at which FIFO read address
  uint32_t stallSinceMs;
  uint8_t stallRd;
  // a heal in progress: pull-up off since offAtMs; startAtMs > 0 schedules one
  bool off;
  uint32_t offAtMs;
  uint32_t startAtMs;
  uint8_t pendingWhy;
  bool pendingFull;
  uint32_t lastHealMs;     // rate limit for the wake and stall heals
  bool healedOnce;
  // what has happened, for HEALTH
  uint32_t heals[USBLINK_WHY_COUNT];
  uint8_t lastWhy;         // USBLINK_WHY_COUNT for none yet
  uint32_t lastAtMs;
};

void usbLinkInit(UsbLink &u, uint32_t now);
// One loop pass. Returns the USBLINK_* action the sketch must carry out.
uint8_t usbLinkTick(UsbLink &u, const UsbLinkSample &s, uint32_t now);
// A console line arrived: a host is talking to us, so nothing is wedged.
void usbLinkOnRx(UsbLink &u, uint32_t now);
// The screen came on. Schedules a light heal when on USB power and no host has
// polled our IN endpoint or sent a line for USBLINK_IDLE_MS -- the owner's
// natural "is it alive?" gesture heals a dead link, and nobody is cut off.
void usbLinkOnWake(UsbLink &u, bool vbus, uint32_t now);
// USBRESET: schedule a heal delayAfter ms from now (time for the reply to leave).
void usbLinkRequest(UsbLink &u, uint8_t why, bool full, uint32_t now, uint32_t delayAfter);
const char *usbLinkWhyName(uint8_t why);
