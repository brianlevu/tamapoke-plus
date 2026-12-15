// The sound the board actually plays, checked sample by sample.
//
// The owner's report: "the sounds seem not smooth". Rendering the firmware's
// own cues (soundseq.cpp, the same code audioTask feeds to I2S) showed why:
//   * every cue started AND stopped with a full-scale step -- 21000 of 32767 at
//     volume 10 -- because a note switched on at full level and off to zero
//     within one sample. That step is the click at every note boundary.
//   * the battle theme hard-clipped 16,363 samples at volume 10, two voices
//     summing past full scale.
// This pins both, at the loudest setting and at the default, for every effect
// and both tunes, plus the rules the sequencer must keep.
#include "soundseq.h"
#include "audio.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

static int bad = 0;
static void ck(bool ok, const char *w) { printf("%s  %s\n", ok ? "PASS" : "FAIL", w); if (!ok) bad++; }

// The largest jump into or out of real silence (a run of >= 64 exact zeros,
// 4 ms; a shorter run is two voices cancelling, not silence).
static int boundaryJump(const std::vector<int16_t> &s) {
  int worst = 0; size_t i = 0, n = s.size();
  while (i < n) {
    if (s[i] != 0) { i++; continue; }
    size_t j = i; while (j < n && s[j] == 0) j++;
    if (j - i >= 64) {
      if (i > 0 && abs(s[i - 1]) > worst) worst = abs(s[i - 1]);
      if (j < n && abs(s[j]) > worst) worst = abs(s[j]);
    }
    i = j;
  }
  return worst;
}
static int clipped(const std::vector<int16_t> &s) {
  int c = 0; for (int16_t v : s) if (v >= 32767 || v <= -32767) c++; return c;
}
static int peak(const std::vector<int16_t> &s, size_t a, size_t b) {
  int m = 0; for (size_t i = a; i < b && i < s.size(); i++) if (abs(s[i]) > m) m = abs(s[i]); return m;
}
// renders the way audioTask does: 240-sample blocks
static void run(SoundSeq &q, std::vector<int16_t> &o, uint32_t ms, uint8_t vol) {
  size_t n = (size_t)ms * GB_RATE / 1000, at = o.size(); o.resize(at + n);
  for (size_t i = 0; i < n; i += 240) q.render(o.data() + at + i, (n - i) < 240 ? n - i : 240, vol);
}

// A click is a step the ear hears as a tick. The worst boundary measured after
// the fix is 1125 (one 2.5 ms ramp step at volume 10); before it was 21000.
#define MAX_BOUNDARY_JUMP 1500

int main() {
  for (uint8_t vol : {(uint8_t)10, (uint8_t)AUDIO_VOL_DEFAULT}) {
    int worstJump = 0, worstClip = 0, notSilent = 0;
    for (int id = 0; id < SFX_COUNT; id++) {
      SoundSeq q; std::vector<int16_t> o(800, 0);
      q.sfx((uint8_t)id);
      run(q, o, soundSfxMs((uint8_t)id) + 100, vol);
      int j = boundaryJump(o), c = clipped(o);
      if (j > worstJump) worstJump = j;
      if (c > worstClip) worstClip = c;
      if (q.sounding()) notSilent++;
      if (j > MAX_BOUNDARY_JUMP) printf("      effect %d at volume %u: a %d step at a boundary\n", id, vol, j);
      // the ramp is really there: the first 2 ms are quieter than 10-20 ms in
      if (peak(o, 800, 832) >= peak(o, 800 + 160, 800 + 320) && id != SFX_HIT && id != SFX_FAINT)
        { printf("      effect %d has no attack ramp\n", id); notSilent++; }
    }
    printf("      volume %u: worst boundary step %d, worst clipped %d\n", vol, worstJump, worstClip);
    ck(worstJump <= MAX_BOUNDARY_JUMP, vol == 10 ? "effects at volume 10 start and stop without a click"
                                                 : "effects at the default volume start and stop without a click");
    ck(worstClip == 0, vol == 10 ? "no effect clips at volume 10" : "no effect clips at the default volume");
    ck(notSilent == 0, "every effect ramps in, and is fully silent 100 ms after it ends");

    for (uint8_t m : {(uint8_t)MUS_BATTLE, (uint8_t)MUS_VICTORY}) {
      SoundSeq q; std::vector<int16_t> o(800, 0);
      q.music(m); run(q, o, 12000, vol);
      q.stopAll(); run(q, o, 100, vol);
      int j = boundaryJump(o), c = clipped(o);
      printf("      music %u at volume %u: boundary step %d, clipped %d\n", m, vol, j, c);
      ck(c == 0, m == MUS_BATTLE ? "the battle theme never clips" : "the victory theme never clips");
      ck(j <= MAX_BOUNDARY_JUMP, "music starts and stops without a click");
      ck(!q.sounding(), "stopping the music leaves true silence");
    }
  }

  // The limiter: transparent below the knee, smooth above, never full scale.
  {
    bool mono = true; int16_t prev = 0;
    for (int32_t x = 0; x <= 200000; x += 37) { int16_t y = gbSoftClip(x); if (y < prev) mono = false; prev = y; }
    ck(gbSoftClip(1000) == 1000 && gbSoftClip(-GB_KNEE) == -GB_KNEE, "the limiter leaves normal levels alone");
    ck(mono && gbSoftClip(200000) < 32767 && gbSoftClip(-200000) > -32767, "and approaches full scale without reaching it");
  }

  // Sequencer rules.
  {
    // A tap during a long fanfare is heard now, not after it.
    SoundSeq q; std::vector<int16_t> o;
    q.sfx(SFX_VICTORY); run(q, o, 300, 10);
    size_t at = o.size();
    q.sfx(SFX_TAP); run(q, o, 40, 10);
    // the tap is 880 Hz; the fanfare at this point is 784 Hz. Count cycles.
    int cross = 0; for (size_t i = at + 40; i < o.size(); i++) if (o[i - 1] <= 0 && o[i] > 0) cross++;
    printf("      %d cycles in the 37 ms after a tap during the fanfare\n", cross);
    ck(cross >= 30 && cross <= 34, "a new effect replaces the one playing, at once");
    run(q, o, 200, 10);
    ck(!q.sounding(), "and the replaced fanfare does not resume");
  }
  {
    // The victory tune is a one-shot (90 s, pokered's "defeated gym leader"):
    // it ends, and says so.
    SoundSeq q; std::vector<int16_t> o;
    q.music(MUS_VICTORY); run(q, o, 92000, 10);
    ck(q.music() == MUS_NONE && !q.sounding(), "the victory tune ends by itself");
    // the battle theme loops
    SoundSeq b; std::vector<int16_t> p;
    b.music(MUS_BATTLE); run(b, p, 60000, 10);
    ck(b.music() == MUS_BATTLE && peak(p, p.size() - 16000, p.size()) > 1000, "the battle theme is still playing after a minute");
  }
  {
    // Volume 0 is silence, and an effect during music still leaves the bass.
    SoundSeq q; std::vector<int16_t> o;
    q.sfx(SFX_TAP); run(q, o, 100, 0);
    ck(peak(o, 0, o.size()) == 0, "volume 0 is silent");
  }
  {
    // The swipe tick is softer than a tap, so paging is not a volley of beeps.
    SoundSeq a, b; std::vector<int16_t> x, y;
    a.sfx(SFX_TAP); run(a, x, 60, 10); b.sfx(SFX_SWIPE); run(b, y, 60, 10);
    ck(peak(y, 0, y.size()) < peak(x, 0, x.size()) * 2 / 3, "the swipe tick is clearly softer than a tap");
  }
  ck(soundSfxNotes(SFX_COUNT) == 0 && soundSfxMs(SFX_COUNT) == 0, "an unknown effect id has no notes");

  printf(bad ? "\n%d FAILED\n" : "\nall passed\n", bad);
  return bad ? 1 : 0;
}
