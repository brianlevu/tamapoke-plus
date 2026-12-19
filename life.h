#pragma once
// v13l "more life": the rules behind the small things the creature does on its
// own -- visitors, emote bubbles, the favourite-berry ask, gifts, dreams,
// anniversaries, its temperament, the battery yawn and the evolution shimmer.
//
// Everything here is a PURE function of its arguments (every roll is passed
// in), the same contract wild.h keeps, so life_test can pin each cap at its
// boundary instead of hoping a run happened to cross it. The sketch owns the
// drawing, the timing and the NVS; it asks these functions every question
// that has a rule in it, so a rule lives in ONE place (CLAUDE.md trap 1).
//
// Nothing here touches the save. The day counters live in their own NVS
// namespace (LIFE_NVS_NS) under their own keys, so EXPORT, IMPORT and the
// post-flash byte-diff never see them, and an old save loads unchanged.
#include <stdint.h>

#define LIFE_NVS_NS "tplife"       // NOT "tamapoke": outside the save blob
#define LIFE_KEY_DAY "day"         // LifeDay, the per-day caps
#define LIFE_KEY_ANNIV "anniv"     // LifeAnniv, the anniversaries already shown
#define LIFE_VER 1

// ---- visitors ----
#define LIFE_VISIT_FROM_H 8          // 08:00 ..
#define LIFE_VISIT_TO_H 19           // .. 18:59
#define LIFE_VISITS_PER_DAY 3
#define LIFE_VISIT_GAP_S (90UL * 60) // at least 90 min apart
#define LIFE_IDLE_MS 8000UL          // eligible 8 s after the last tap
#define LIFE_AFTER_WAKE_MS 12000UL   // and 12 s after the wake greeting (the dim comes at 30 s idle)
#define LIFE_CHECK_MS 4000UL         // one roll per 4 s of eligibility
#define LIFE_VISIT_ODDS 6            // 1 in 6
#define LIFE_VISIT_SURE_H 15         // no visit yet by 15:00: the next one is certain
#define LIFE_VISIT_MAX_MS (10UL * 60 * 1000)
#define LIFE_VISIT_RIGHT 320         // the visitor's right edge never passes x 320
#define LIFE_VISIT_HIT 80            // its tap area, 80 x 80
#define LIFE_VISIT_HIT_R 200         // clipped to r 200 of the centre
#define LIFE_VISIT_PET_X 184         // where the pet steps to, facing it
#define LIFE_VISIT_LEAVE_MS 1200UL   // the walk off
#define LIFE_BOUNCE_EVERY_MS 5000UL  // "tap me": 2 hops 300 ms apart every 5 s +- 1 s
#define LIFE_BOUNCE_JIT_MS 1000UL
#define LIFE_BOUNCE_GAP_MS 300UL

// ---- hops: PMD HOP rises 126 px at 6x; on home it is played in place ----
#define LIFE_PET_HOP_MAX 12          // px of lift, the pet
#define LIFE_VISITOR_HOP_MAX 8       // and the visitor
#define LIFE_HOP_UP_MS 140UL         // ease-out up
#define LIFE_HOP_DOWN_MS 180UL       // ease-in down
#define LIFE_HOP_MS (LIFE_HOP_UP_MS + LIFE_HOP_DOWN_MS)

// ---- emote bubbles ----
#define LIFE_EMOTE_POP_MS 100UL      // the 2-frame grow
#define LIFE_EMOTE_HOLD_MS 1400UL    // then it holds, then it is gone (no fade)
#define LIFE_EMOTE_MS (LIFE_EMOTE_POP_MS + LIFE_EMOTE_HOLD_MS)
#define LIFE_UNPROMPTED_GAP_MS (10UL * 60 * 1000)   // per 10 min of SCREEN-ON time
#define LIFE_BERRY_ASKS_PER_DAY 3
#define LIFE_BERRY_ASK_FOOD 60       // it only asks when it could eat
#define LIFE_ASK_ODDS 8
#define LIFE_SHY_TAPS 5              // >= 5 taps ..
#define LIFE_SHY_WINDOW_MS 1500UL    // .. inside 1.5 s
#define LIFE_SHY_STEP_MS 300UL
#define LIFE_SHY_STEP_PX 18
#define LIFE_LOOK_MS 1000UL          // looking toward a tap
#define LIFE_NAP_MIN_MS 4000UL       // a lazy nap: 4..6 s
#define LIFE_NAP_MAX_MS 6000UL

// ---- victory day ----
#define LIFE_VICTORY_GAP_MS (3UL * 60 * 1000)   // POSE then HOP, at most every 3 min
#define LIFE_GLINT_EVERY_MS 20000UL
#define LIFE_GLINT_MS 400UL

// ---- gifts ----
#define LIFE_GIFTS_PER_DAY 1
#define LIFE_GIFT_AFTER_WAKE_MS 60000UL
#define LIFE_GIFT_CARE_MIN 25        // every care arc out of the red (CARE_LOW)
#define LIFE_GIFT_PCT 12             // per 4 s check, + bond / 10
#define LIFE_GIFT_ITEM_MS 1500UL
#define LIFE_GIFT_SLIDE_PX 20

// ---- dreams ----
#define LIFE_DREAM_MS 2500UL
#define LIFE_DREAM_FRAME_MS 600UL

// ---- battery yawn ----
#define LIFE_BAT_LOW 15

// ---- evolution shimmer ----
#define LIFE_SHIMMER_EVERY_MS 45000UL
#define LIFE_SHIMMER_JIT_MS 10000UL
#define LIFE_SHIMMER_MS 1000UL       // 500 in, 500 out
#define LIFE_SHIMMER_PEAK 256        // the rim, full strength
#define LIFE_SHIMMER_FLASH_MS 300UL  // the middle of it: the creature itself flashes
#define LIFE_SHIMMER_TINT 102        // 40 % of 256 toward warm white (255, 240, 200)
#define LIFE_SHIMMER_LEVELS 6        // the last 6 levels (hours) before the gate

// ---- anniversaries ----
#define LIFE_ANNIV_TEXT_MAX 19

enum : uint8_t {
  LF_FIRST_VISIT = 1 << 0,   // the certain first visit after this build is installed
  LF_FIRST_GIFT = 1 << 1,    // the certain first gift
};

// The per-day caps. 16 bytes, its own key; a new day zeroes the counters.
struct LifeDay {
  uint8_t ver = LIFE_VER;
  uint8_t flags = 0;
  uint16_t day = 0;            // epoch / 86400 the counters belong to
  uint8_t visits = 0;
  uint8_t berryAsks = 0;
  uint8_t gifts = 0;
  uint8_t wonBadge = 0xFF;     // the badge won today (0xFF: a win with no badge)
  uint32_t lastVisitEpoch = 0;
  uint16_t wonDay = 0;         // the day of the last win (0: none)
  uint8_t wonRegion = 0;
  uint8_t pad = 0;
};
static_assert(sizeof(LifeDay) == 16, "LifeDay is stored raw: its size is its format");

struct LifeAnniv {
  uint16_t day = 0;            // the last milestone shown (7, 30, 100, 200 ...)
  uint16_t start = 0;          // the first day (epoch / 86400) this board saw a set clock
  // The PLAYER's days, not the creature's: a creature is level 100 by day 5
  // and retires around day 3, so its own age never reaches day 7.
};

// A new day: the counters start again. The flags and the win day persist.
inline void lifeRollover(LifeDay &d, uint16_t today) {
  if (d.day == today) return;
  d.day = today;
  d.visits = 0;
  d.berryAsks = 0;
  d.gifts = 0;
}

// ---- visitors ----
struct LifeVisitCtx {
  bool home = false;          // the home screen is what is on the glass
  bool screenOn = false;
  bool dimmed = false;
  bool clockKnown = false;    // no clock, no "08:00-19:00"
  uint8_t hour = 0;
  uint32_t msSinceTap = 0;
  uint32_t msSinceWake = 0;
  bool asleep = false, egg = false, evolving = false, evoReady = false;
  bool ceremony = false, sad = false, busy = false;   // busy: a toast, a celebration, a gift
};
inline bool lifeVisitEligible(const LifeVisitCtx &c) {
  return c.home && c.screenOn && !c.dimmed && c.clockKnown &&
         c.hour >= LIFE_VISIT_FROM_H && c.hour < LIFE_VISIT_TO_H &&
         c.msSinceTap >= LIFE_IDLE_MS && c.msSinceWake >= LIFE_AFTER_WAKE_MS &&
         !c.asleep && !c.egg && !c.evolving && !c.evoReady && !c.ceremony && !c.sad && !c.busy;
}
// The caps alone: at most LIFE_VISITS_PER_DAY a day, LIFE_VISIT_GAP_S apart.
inline bool lifeVisitCapsOk(const LifeDay &d, uint32_t epoch) {
  if (d.visits >= LIFE_VISITS_PER_DAY) return false;
  if (d.lastVisitEpoch && epoch - d.lastVisitEpoch < LIFE_VISIT_GAP_S) return false;
  return true;
}
// Whether this eligible check brings a visitor. The caps always hold; inside
// them the first visit after install and the first chance after 15:00 on a
// day with none are certain, every other check is a 1-in-6 roll.
inline bool lifeVisitRoll(const LifeDay &d, uint32_t epoch, uint8_t hour, uint32_t roll) {
  if (!lifeVisitCapsOk(d, epoch)) return false;
  if (!(d.flags & LF_FIRST_VISIT)) return true;
  if (d.visits == 0 && hour >= LIFE_VISIT_SURE_H) return true;
  return roll % LIFE_VISIT_ODDS == 0;
}
inline void lifeVisitCount(LifeDay &d, uint32_t epoch) {
  d.flags |= LF_FIRST_VISIT;
  d.visits++;
  d.lastVisitEpoch = epoch;
}

// ---- unprompted emotes: the berry ask and the battery yawn share one budget ----
inline bool lifeUnpromptedOk(bool any, uint32_t onMs, uint32_t lastOnMs) {
  return !any || onMs - lastOnMs >= LIFE_UNPROMPTED_GAP_MS;
}
inline bool lifeBerryAskOk(const LifeDay &d, bool berryKnown, uint8_t fullness) {
  return berryKnown && fullness < LIFE_BERRY_ASK_FOOD && d.berryAsks < LIFE_BERRY_ASKS_PER_DAY;
}
inline bool lifeYawnOk(int batPct, bool charging) {
  return batPct >= 0 && batPct < LIFE_BAT_LOW && !charging;
}

// ---- gifts ----
// Which gift: a POKE BALL, else a POTION when the balls are at their stack cap,
// else nothing (never overflow a count). `ball`/`potion` are the bag counts and
// `cap` the stack cap; returns 0 ball, 1 potion, -1 none.
inline int lifeGiftPick(uint8_t ball, uint8_t potion, uint8_t cap) {
  if (ball < cap) return 0;
  if (potion < cap) return 1;
  return -1;
}
inline bool lifeGiftRoll(const LifeDay &d, uint8_t bond, uint32_t roll) {
  if (d.gifts >= LIFE_GIFTS_PER_DAY) return false;
  if (!(d.flags & LF_FIRST_GIFT)) return true;   // the first good-care day gives one
  return roll % 100 < (uint32_t)(LIFE_GIFT_PCT + bond / 10);
}

// ---- anniversaries: day 7, 30, 100, then every 100 days ----
inline uint16_t lifeAnnivMilestone(uint32_t ageDays) {
  if (ageDays >= 200) return (uint16_t)(ageDays / 100 * 100);
  if (ageDays >= 100) return 100;
  if (ageDays >= 30) return 30;
  if (ageDays >= 7) return 7;
  return 0;
}
// The milestone to show now, or 0. A count below the last one shown means the
// clock went back (or the start was reset): it starts again.
inline uint16_t lifeAnnivDue(LifeAnniv &a, uint32_t ageDays) {
  if (ageDays < a.day) a.day = 0;
  uint16_t m = lifeAnnivMilestone(ageDays);
  return m > a.day ? m : 0;
}
// "Day 7 with DENIS!" when it fits in LIFE_ANNIV_TEXT_MAX characters. A child's
// name is never cut: false when it does not fit (the caller then uses the
// no-name line, "Day 30 together!"). `fmt` holds one %u and at most one %s.
#include <stdio.h>
#include <string.h>
inline bool lifeAnnivText(char *out, int outSz, const char *fmt, uint16_t day, const char *name) {
  snprintf(out, outSz, fmt, (unsigned)day, name);
  return (int)strlen(out) <= LIFE_ANNIV_TEXT_MAX;
}

// ---- temperament, from the IVs the save already holds ----
enum : uint8_t { TEMPER_PROUD = 0, TEMPER_SHY, TEMPER_ENERGETIC, TEMPER_LAZY };
// The highest IV picks it; a tie goes to the first (ATK, DEF, SPE, HP).
inline uint8_t lifeTemper(uint8_t ivAtk, uint8_t ivDef, uint8_t ivSpe, uint8_t ivHp) {
  uint8_t t = TEMPER_PROUD, best = ivAtk;
  if (ivDef > best) { best = ivDef; t = TEMPER_SHY; }
  if (ivSpe > best) { best = ivSpe; t = TEMPER_ENERGETIC; }
  if (ivHp > best) { t = TEMPER_LAZY; }
  return t;
}
// How behNext() splits its one random(100): r < walk strolls, r < flair plays a
// gesture, r >= nap naps (lazy only), the rest stands. The base split (35, 60)
// is what every creature had before v13l.
struct LifeIdleSplit { uint8_t walk, flair, nap; };
inline LifeIdleSplit lifeIdleSplit(uint8_t temper) {
  switch (temper) {
    case TEMPER_ENERGETIC: return { 45, 75, 100 };   // walks and hops more
    case TEMPER_LAZY:      return { 25, 45, 85 };    // stands, and naps
    case TEMPER_PROUD:     return { 30, 65, 100 };   // poses more
    default:               return { 35, 60, 100 };   // shy: the old split
  }
}

// ---- evolution shimmer: the last LIFE_SHIMMER_LEVELS levels before the gate,
// and off while the EVOLVE pill is up (the pill says it louder) ----
inline bool lifeShimmerWindow(bool evolves, uint16_t level, uint16_t gate, bool pillUp) {
  if (!evolves || pillUp) return false;
  return level + LIFE_SHIMMER_LEVELS >= gate;
}

// ---- hops in place: the lift (px) at t ms into one hop of at most `cap` px ----
inline int lifeHopLift(uint32_t t, int cap) {
  if (cap <= 0 || t >= LIFE_HOP_MS) return 0;
  if (t < LIFE_HOP_UP_MS) {                       // ease-out up
    float u = (float)t / LIFE_HOP_UP_MS;
    return (int)(cap * (1.0f - (1.0f - u) * (1.0f - u)) + 0.5f);
  }
  float u = (float)(t - LIFE_HOP_UP_MS) / LIFE_HOP_DOWN_MS;   // ease-in down
  return (int)(cap * (1.0f - u * u) + 0.5f);
}

// A tiny PRNG of the feature's own. The sketch's random() feeds the battle,
// the eggs and the idle scheduler; drawing the visitor rolls from it would
// shift every later roll and change frames that have nothing to do with this.
struct LifeRng {
  uint32_t s = 0x9E3779B9u;
  void seed(uint32_t v) { s = v ? v : 0x9E3779B9u; }
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
};

// The day number shown for `today`: the first day is day 1. Sets the start on
// the first call with a set clock (start == 0).
inline uint32_t lifeDaysWith(LifeAnniv &a, uint16_t today) {
  if (!today) return 0;
  if (!a.start || a.start > today) a.start = today;
  return (uint32_t)(today - a.start) + 1;
}
