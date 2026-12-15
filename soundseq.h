#pragma once
#include <stdint.h>
#include <stddef.h>
#include "gbsynth.h"

// What plays when: the sound effects, the music and how they share the synth.
//
// This used to live inside audioTask, timed by blocking pump(ms) calls, so the
// only place it could be heard was a board. It is now sample-clocked and has no
// Arduino dependency: the board's audio task renders it block by block into
// I2S, and a test renders the very same code into a WAV.
//
// Rules it keeps:
//  * An effect owns pulse voice 0 while it plays; the music's melody steps on in
//    time underneath but stays silent, so the tune is still in step when the
//    effect ends. The bass (voice 1) keeps playing.
//  * A new effect replaces the one playing. A tap must sound NOW; queueing it
//    behind a 1.2 s fanfare is how taps went missing.
//  * Impacts (HIT, FAINT) use the noise voice, everything else a pulse.
class SoundSeq {
 public:
  void sfx(uint8_t id);        // start an effect now (out-of-range ids are ignored)
  void music(uint8_t m);       // MUS_NONE / MUS_BATTLE / MUS_VICTORY
  uint8_t music() const { return want_; }  // MUS_NONE again once a one-shot ends
  void stopAll();              // silence everything (ramped, so no click)
  // Fills `n` mono samples at master volume 0..10.
  void render(int16_t *out, size_t n, uint8_t vol);
  // An effect or music is playing, or a note is still dying away.
  bool sounding() const;

 private:
  void startSfxNote();
  void stepMusic();
  GbSynth syn_;
  int sfx_ = -1;            // the effect playing, -1 for none
  uint8_t sfxIdx_ = 0;      // which of its notes
  uint32_t sfxLeft_ = 0;    // samples left in that note
  volatile uint8_t want_ = 0, playing_ = 0;
  uint16_t mi1_ = 0, mi2_ = 0;
  uint32_t at1_ = 0, at2_ = 0, clock_ = 0;   // music clock, in samples
};

// The effect tables, for tests: how many notes effect `id` has and how long it
// lasts in ms (0 for an unknown id).
uint8_t soundSfxNotes(uint8_t id);
uint32_t soundSfxMs(uint8_t id);
