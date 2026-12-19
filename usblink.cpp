// The USB link monitor. See usblink.h for why it exists and why it only records.
#include "usblink.h"
#include <string.h>
#include <stdio.h>

// A stamp taken later in the same loop pass than `now` must read as 0, not as
// 49 days -- the same wrap that once blanked the screen right after a wake.
uint32_t usbLinkAgo(uint32_t now, uint32_t t) {
  return (int32_t)(now - t) < 0 ? 0 : now - t;
}

void usbLinkInit(UsbLink &u) { memset(&u, 0, sizeof u); }

void usbLinkOnRx(UsbLink &u, uint32_t now) { u.lastRxMs = now; }

uint8_t usbLinkTick(UsbLink &u, const UsbLinkSample &s, uint32_t now) {
  // The first sample starts every clock. Stamping them in setup() made the
  // first HEALTH after a boot read sof=1677ms: setup() takes ~1.7 s on a board.
  if (!u.started) {
    u.started = true;
    u.lastSampleMs = u.lastSofMs = u.lastTokMs = now;
    if (!u.lastRxMs) u.lastRxMs = now;
    u.lastPlug = s.plug;
  }
  // A long gap between samples (a blocking SD transfer, an NVS write) says
  // nothing about SOF: the 11-bit frame number can wrap back to the same value.
  bool gap = usbLinkAgo(now, u.lastSampleMs) > USBLINK_GAP_MS;
  u.lastSampleMs = now;

  if (s.inToken) u.lastTokMs = now;
  u.lastWr = s.ep1Wr;
  u.lastRd = s.ep1Rd;
  if (s.plug != u.lastPlug) { u.plugFlaps++; u.lastPlug = s.plug; }
  if (u.deathStored) u.loopsSinceDeath++;

  bool moved = u.haveFrame && s.frame != u.lastFrame;
  if (moved || !u.haveFrame || gap) u.lastSofMs = now;
  if (moved) {
    u.sofSeen = true;
    if (u.dead) u.dead = false;
    if (u.deathStored) u.sofBackSinceDeath = true;
  }
  u.lastFrame = s.frame;
  u.haveFrame = true;

  // On battery, or on a charger that never sent SOF, there is no link to lose.
  // VBUS is the PMU's reading cached for ~2 s, inside USBLINK_DEAD_MS, so
  // pulling the cable reads as "no USB" before it can read as a death.
  if (!s.vbus) {
    u.sofSeen = false;
    u.dead = false;
    u.lastSofMs = now;
  } else if (u.sofSeen && !u.dead && usbLinkAgo(now, u.lastSofMs) >= USBLINK_DEAD_MS) {
    u.dead = true;
    u.deadAtMs = now;
    u.deaths++;
    // Stored once per boot: a dead link needs a power cycle anyway, and a
    // flapping one (a sleeping Mac) must not write NVS over and over.
    if (!u.deathStored) {
      u.deathStored = true;
      u.storedDeathAtMs = now;
      return USBLINK_REC_DEATH;
    }
  }

  if (u.deathStored && !u.aliveStored && usbLinkAgo(now, u.storedDeathAtMs) >= USBLINK_ALIVE_MS) {
    u.aliveStored = true;
    return USBLINK_REC_ALIVE;
  }
  return USBLINK_NONE;
}

bool usbDeathValid(const UsbDeathRec &r, size_t len) {
  return len == sizeof(UsbDeathRec) && r.magic == USBDEATH_MAGIC && r.version == USBDEATH_VERSION &&
         (r.kind == USBDEATH_DEATH || r.kind == USBDEATH_ALIVE);
}

int usbDeathFormat(char *out, size_t n, const UsbDeathRec &r, const char *scrName) {
  int w = snprintf(out, n,
                   "%s up=%lus dead_at=%lus sof=%lums tok=%lums rx=%lums scr=%s off=%u dim=%u cpu=%u "
                   "flush=%s render=%lu/%luus heap=%lu ep1=%u/%u err=%lu flaps=%lu plug=%u vbus=%u deaths=%lu",
                   r.kind == USBDEATH_DEATH ? "death" : "alive", (unsigned long)(r.upMs / 1000),
                   (unsigned long)(r.deadAtMs / 1000), (unsigned long)r.sofAgoMs, (unsigned long)r.tokAgoMs,
                   (unsigned long)r.rxAgoMs, scrName ? scrName : "?", r.scrOff, r.dim, r.cpuMhz,
                   r.flushFull ? "full" : "part", (unsigned long)r.renderAvgUs, (unsigned long)r.renderMaxUs,
                   (unsigned long)r.heap, r.ep1Wr, r.ep1Rd, (unsigned long)r.usbErr, (unsigned long)r.plugFlaps,
                   r.plug, r.vbus, (unsigned long)r.deaths);
  if (w < 0 || (size_t)w >= n || r.kind != USBDEATH_ALIVE) return w;
  return w + snprintf(out + w, n - w, " loops=%lu sofback=%u", (unsigned long)r.loops, r.sofBack);
}
