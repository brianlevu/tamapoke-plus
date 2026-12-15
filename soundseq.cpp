#include "soundseq.h"
#include "audio.h"
#include "music.h"

// The effect tables are written in Hz; the synth speaks the Game Boy's
// frequency register. Converting here means the cues did not have to be
// rewritten.
struct Note { uint16_t f, ms; };

static const Note N_TAP[]    = {{880, 35}};
static const Note N_EAT[]    = {{660, 45}, {0, 12}, {660, 45}};
static const Note N_PLAY[]   = {{784, 45}, {988, 60}};
static const Note N_HEART[]  = {{1047, 55}, {1319, 90}};
static const Note N_HATCH[]  = {{523, 80}, {659, 80}, {784, 110}, {1047, 170}};
static const Note N_EVOLVE[] = {{523, 80}, {659, 80}, {784, 80}, {1047, 90}, {1319, 230}};
static const Note N_MEDAL[]  = {{784, 70}, {0, 25}, {784, 70}, {0, 25}, {1047, 200}};
static const Note N_DENY[]   = {{300, 110}, {200, 170}};
static const Note N_BYE[]    = {{784, 150}, {659, 150}, {523, 280}};
static const Note N_LEVEL[]  = {{784, 70}, {1047, 130}};
// battle cues, deliberately short: they land between turns, not over them
static const Note N_HIT[]    = { {180, 40}, {120, 50} };
static const Note N_BEAM[]   = { {880, 30}, {1180, 30}, {1560, 60} };
static const Note N_STATUS[] = { {440, 60}, {370, 60}, {330, 90} };
static const Note N_SUPER[]  = { {1200, 40}, {1600, 40}, {2000, 80} };
static const Note N_FAINT[]  = { {520, 90}, {400, 110}, {300, 140}, {200, 200} };
static const Note N_VICTORY[] = { {784, 120}, {784, 120}, {784, 120}, {1047, 320},
                                  {880, 140}, {1047, 420} };
// A soft, short tick for a page change or a swipe along the tile axis: quieter
// and lower than TAP so a finger dragging across pages is not a volley of beeps.
static const Note N_SWIPE[]  = {{660, 22}};
// The swipe that was read but goes nowhere (the end of the axis, a fight, a
// modal): two soft falling notes, quieter than DENY, so it says "understood,
// not here" rather than "error". Level 12, not lower: the attack ramp slews
// GB_SLEW per sample, and a quieter target is reached inside 2 ms, which
// audio_test rightly reads as no ramp at all.
static const Note N_NOPE[]   = {{392, 30}, {294, 45}};

struct SfxDef { const Note *n; uint8_t len; uint8_t vol; };
// `vol` is the note's level on the synth's 0..15 scale.
static const SfxDef SFX[SFX_COUNT] = {
  {N_TAP, 1, 14}, {N_EAT, 3, 14}, {N_PLAY, 2, 14}, {N_HEART, 2, 14}, {N_HATCH, 4, 14},
  {N_EVOLVE, 5, 14}, {N_MEDAL, 5, 14}, {N_DENY, 2, 14}, {N_BYE, 3, 14}, {N_LEVEL, 2, 14},
  {N_HIT, 2, 13}, {N_BEAM, 3, 14}, {N_STATUS, 3, 14}, {N_SUPER, 3, 14}, {N_FAINT, 4, 13},
  {N_VICTORY, 6, 14}, {N_SWIPE, 1, 8}, {N_NOPE, 2, 12},
};

static uint16_t hzToGb(uint16_t hz) {
  if (!hz) return 0;
  int32_t f = 2048 - (int32_t)(131072u / hz);
  return (f < 0 || f > 2047) ? 0 : (uint16_t)f;
}
static uint32_t msToSamples(uint32_t ms) { return (uint32_t)((uint64_t)ms * GB_RATE / 1000); }

uint8_t soundSfxNotes(uint8_t id) { return id < SFX_COUNT ? SFX[id].len : 0; }
uint32_t soundSfxMs(uint8_t id) {
  if (id >= SFX_COUNT) return 0;
  uint32_t t = 0;
  for (uint8_t i = 0; i < SFX[id].len; i++) t += SFX[id].n[i].ms;
  return t;
}

void SoundSeq::sfx(uint8_t id) {
  if (id >= SFX_COUNT) return;
  // the effect being replaced may have been on the noise voice
  if (sfx_ >= 0) syn_.silence(2);
  sfx_ = id; sfxIdx_ = 0;
  startSfxNote();
}

void SoundSeq::startSfxNote() {
  const SfxDef &d = SFX[sfx_];
  const Note &n = d.n[sfxIdx_];
  sfxLeft_ = msToSamples(n.ms);
  uint16_t f = hzToGb(n.f);
  // percussion for the impact cues, a pulse for everything else
  if (sfx_ == SFX_HIT || sfx_ == SFX_FAINT)
    syn_.noise(d.vol, -1, 2, n.ms, (uint16_t)(4 + sfxIdx_ * 4));
  else if (f)
    syn_.note(0, f, 1, d.vol, -1, 4, n.ms);
  else
    syn_.silence(0);
}

void SoundSeq::music(uint8_t m) { want_ = (m <= MUS_VICTORY) ? m : MUS_NONE; }

void SoundSeq::stopAll() {
  sfx_ = -1; want_ = MUS_NONE; playing_ = MUS_NONE;
  syn_.allOff();
}

bool SoundSeq::sounding() const {
  return sfx_ >= 0 || want_ != MUS_NONE || syn_.sounding();
}

// Starts whichever music channel is due at clock_. Voice 0 belongs to an
// effect while one plays: the melody still advances, it is just not voiced.
void SoundSeq::stepMusic() {
  uint8_t m = want_;
  if (m != playing_) { playing_ = m; mi1_ = mi2_ = 0; at1_ = at2_ = clock_ = 0;
    if (m == MUS_NONE) { if (sfx_ < 0) syn_.silence(0); syn_.silence(1); } }
  if (m == MUS_NONE) return;
  // 0 = the gym leader battle, 3 = the victory fanfare. Winning used to play
  // index 2, which is the WILD BATTLE theme -- so a win sounded like the fight
  // had started again.
  const MusicTrack &t = MUSIC_TBL[(m == MUS_VICTORY) ? 3 : 0];
  if (clock_ >= at1_) {
    if (mi1_ >= t.n1) {                     // loop, or stop a one-shot
      if (m == MUS_VICTORY) { want_ = playing_ = MUS_NONE; syn_.silence(1);
        if (sfx_ < 0) syn_.silence(0); return; }
      mi1_ = 0;
    }
    const MusicNote &n = t.ch1[mi1_++];
    if (sfx_ < 0) {
      if (n.freq) syn_.note(0, n.freq, n.duty, n.vol, n.envDir, n.envPeriod, n.ms);
      else syn_.silence(0);
    }
    at1_ = clock_ + msToSamples(n.ms);
  }
  if (clock_ >= at2_) {
    if (mi2_ >= t.n2) mi2_ = 0;
    const MusicNote &n = t.ch2[mi2_++];
    if (n.freq) syn_.note(1, n.freq, n.duty, n.vol, n.envDir, n.envPeriod, n.ms);
    else syn_.silence(1);
    at2_ = clock_ + msToSamples(n.ms);
  }
}

void SoundSeq::render(int16_t *out, size_t n, uint8_t vol) {
  while (n) {
    stepMusic();
    // render up to the next event: an effect note ending or a music note due
    uint32_t run = (uint32_t)n;
    if (sfx_ >= 0 && sfxLeft_ < run) run = sfxLeft_;
    if (playing_ != MUS_NONE) {
      uint32_t a = at1_ > clock_ ? at1_ - clock_ : 1;
      uint32_t b = at2_ > clock_ ? at2_ - clock_ : 1;
      if (a < run) run = a;
      if (b < run) run = b;
    }
    if (!run) run = 1;
    syn_.render(out, run, vol);
    out += run; n -= run;
    if (playing_ != MUS_NONE) clock_ += run;
    if (sfx_ >= 0) {
      sfxLeft_ -= run;
      if (!sfxLeft_) {
        if (++sfxIdx_ < SFX[sfx_].len) startSfxNote();
        else { sfx_ = -1; }   // the note's release ramp plays out on its own
      }
    }
  }
}
