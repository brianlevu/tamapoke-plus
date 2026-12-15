// The USB link watchdog. See usblink.h for why it exists.
#include "usblink.h"
#include <string.h>

// Time since t, never negative: a stamp taken later in the same loop pass than
// `now` (handleSerial stamps with a fresh millis()) must read as 0, not as
// 49 days -- the same wrap that once blanked the screen right after a wake.
static uint32_t ago(uint32_t now, uint32_t t) {
  return (int32_t)(now - t) < 0 ? 0 : now - t;
}

void usbLinkInit(UsbLink &u, uint32_t now) {
  memset(&u, 0, sizeof u);
  // Every clock starts now: a board that just booted has had no chance to see
  // a SOF, a token or a line yet, and that proves nothing.
  u.lastSampleMs = now;
  u.lastSofMs = now;
  u.lastTokMs = now;
  u.lastRxMs = now;
  u.lastWhy = USBLINK_WHY_COUNT;
}

void usbLinkOnRx(UsbLink &u, uint32_t now) {
  u.lastRxMs = now;
  u.stallSinceMs = 0;
}

static uint8_t startHeal(UsbLink &u, uint8_t why, bool full, uint32_t now) {
  u.off = true;
  u.offAtMs = now;
  u.startAtMs = 0;
  u.stallSinceMs = 0;
  if (why < USBLINK_WHY_COUNT) u.heals[why]++;
  u.lastWhy = why;
  u.lastAtMs = now;
  u.lastHealMs = now;
  u.healedOnce = true;
  return full ? USBLINK_PULL_OFF_FULL : USBLINK_PULL_OFF;
}

// The wake and stall heals cut off whoever is on the port, so they run at most
// once a minute; the no-SOF heal has its own backoff.
static bool healRateOk(const UsbLink &u, uint32_t now) {
  return !u.healedOnce || ago(now, u.lastHealMs) >= USBLINK_IDLE_MS;
}

uint8_t usbLinkTick(UsbLink &u, const UsbLinkSample &s, uint32_t now) {
  // A heal in progress: hold the disconnect, then hand the line back.
  if (u.off) {
    if (ago(now, u.offAtMs) < USBLINK_OFF_MS) return USBLINK_NONE;
    u.off = false;
    // Enumeration takes a moment, and the frame number restarts: a fresh
    // grace for every clock that watches the host.
    u.lastSampleMs = now;
    u.lastSofMs = now;
    u.haveFrame = false;
    u.stallSinceMs = 0;
    return USBLINK_PULL_ON;
  }

  // A long gap between samples (a blocking SD transfer, an NVS write) says
  // nothing about SOF: the 11-bit frame number can wrap back to the same value.
  // Give it the benefit of the doubt instead of calling the host gone.
  bool gap = ago(now, u.lastSampleMs) > USBLINK_GAP_MS;
  u.lastSampleMs = now;

  if (s.inToken) u.lastTokMs = now;
  u.lastWr = s.ep1Wr;
  u.lastRd = s.ep1Rd;
  if (!u.haveFrame || s.frame != u.lastFrame) {
    if (u.haveFrame) u.nosofTries = 0;   // SOF is back: the episode is over
    u.lastSofMs = now;
  } else if (gap) {
    u.lastSofMs = now;
  }
  u.lastFrame = s.frame;
  u.haveFrame = true;

  // On battery there is no host to lose: nothing runs, nothing is armed.
  if (!s.vbus) {
    u.nosofTries = 0;
    u.lastSofMs = now;
    u.startAtMs = 0;
    u.stallSinceMs = 0;
    return USBLINK_NONE;
  }

  // A heal asked for by USBRESET or a wake.
  if (u.startAtMs && (int32_t)(now - u.startAtMs) >= 0)
    return startHeal(u, u.pendingWhy, u.pendingFull, now);

  // No SOF with USB power: the host stopped talking to us (or this is a wall
  // charger, or a sleeping Mac). Three tries an episode -- 3 s, then 30 s, then
  // 5 min -- then stop until SOF returns or the cable is pulled.
  if (ago(now, u.lastSofMs) >= USBLINK_NOSOF_MS && u.nosofTries < USBLINK_NOSOF_TRIES &&
      (u.nosofTries == 0 || (int32_t)(now - u.nosofNextMs) >= 0)) {
    u.nosofTries++;
    u.nosofNextMs = now + (u.nosofTries == 1 ? 30000UL : 300000UL);
    // The first try only re-plugs; a second means the controller itself may
    // be stuck, so later ones reset the block too.
    return startHeal(u, USBLINK_WHY_NOSOF, u.nosofTries >= 2, now);
  }

  // A stall: the host IS polling our IN endpoint, data IS waiting in its FIFO,
  // and the FIFO's read address has not moved for USBLINK_STALL_MS. A working
  // link cannot look like that; a host that is not reading sends no tokens.
  bool pending = s.ep1Wr != s.ep1Rd;
  bool polling = ago(now, u.lastTokMs) < 1000;
  bool rxQuiet = ago(now, u.lastRxMs) >= USBLINK_STALL_MS;
  if (pending && polling && rxQuiet) {
    if (!u.stallSinceMs || s.ep1Rd != u.stallRd) {
      u.stallSinceMs = now ? now : 1;
      u.stallRd = s.ep1Rd;
    } else if (ago(now, u.stallSinceMs) >= USBLINK_STALL_MS && healRateOk(u, now)) {
      return startHeal(u, USBLINK_WHY_STALL, true, now);
    }
  } else {
    u.stallSinceMs = 0;
  }
  return USBLINK_NONE;
}

void usbLinkOnWake(UsbLink &u, bool vbus, uint32_t now) {
  if (!vbus || u.off || u.startAtMs) return;
  // A host with the port open polls our IN endpoint all the time; one using the
  // console sends lines. Neither for a minute means nobody is on the port, so
  // re-plugging it cuts nobody off -- and a link that died quietly comes back
  // the moment the owner wakes the screen to check on it.
  if (ago(now, u.lastTokMs) < USBLINK_IDLE_MS || ago(now, u.lastRxMs) < USBLINK_IDLE_MS) return;
  if (!healRateOk(u, now)) return;
  u.pendingWhy = USBLINK_WHY_WAKE;
  u.pendingFull = false;
  u.startAtMs = now ? now : 1;
}

void usbLinkRequest(UsbLink &u, uint8_t why, bool full, uint32_t now, uint32_t delayAfter) {
  if (u.off) return;
  u.pendingWhy = why;
  u.pendingFull = full;
  uint32_t at = now + delayAfter;
  u.startAtMs = at ? at : 1;
}

const char *usbLinkWhyName(uint8_t why) {
  switch (why) {
    case USBLINK_WHY_NOSOF: return "nosof";
    case USBLINK_WHY_WAKE: return "wake";
    case USBLINK_WHY_STALL: return "stall";
    case USBLINK_WHY_CMD: return "cmd";
  }
  return "-";
}
