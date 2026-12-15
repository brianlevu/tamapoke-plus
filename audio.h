#pragma once
#include <stdint.h>
#include <Preferences.h>

// Efectos de sonido del juego (cola, no bloqueante). El orden coincide con la
// tabla SFX de audio.cpp.
enum Sfx : uint8_t {
  SFX_TAP = 0,  // tocar / boton
  SFX_EAT,      // comer
  SFX_PLAY,     // punto del minijuego / golpe
  SFX_HEART,    // le gusta / mimo
  SFX_HATCH,    // eclosion
  SFX_EVOLVE,   // evolucion
  SFX_MEDAL,    // medalla / hito
  SFX_DENY,     // accion no permitida
  SFX_BYE,      // despedida
  SFX_LEVEL,    // sube de nivel
  // battle cues: a fight in silence is what made it feel flat
  SFX_HIT,      // a physical move landing
  SFX_BEAM,     // a special move
  SFX_STATUS,   // a status move or an ailment taking hold
  SFX_SUPER,    // super effective
  SFX_FAINT,    // something goes down
  SFX_VICTORY,  // the fight is won
  SFX_SWIPE,    // a soft tick: a swipe or rim drag that changed the page or screen
  SFX_NOPE,     // a soft low "no": a swipe was understood but there is nowhere to go
  SFX_COUNT
};

// Background music, on two pulse voices. An effect takes the melody voice while
// it plays (the tune keeps time underneath and resumes), so an effect always
// cuts through. See soundseq.h.
enum Music : uint8_t { MUS_NONE = 0, MUS_BATTLE, MUS_VICTORY };
void audioMusic(uint8_t id);

// 0..10. Stored, and applied as the square wave's amplitude; 0 is silence
// without disabling the system, which is what a mute expects to do.
void audioSetVolume(uint8_t v);
uint8_t audioVolume();

// The volume a fresh save, or one after WIPE, starts at (the owner lowered it
// from 7 on 2026-12-13). A save that already holds "vol" keeps its own value.
#define AUDIO_VOL_DEFAULT 3
// The saved volume read through an open handle: AUDIO_VOL_DEFAULT when there
// is none, or when what is stored is out of range. The one rule, so the board
// and the emulator cannot start at different volumes.
inline uint8_t audioVolumeFrom(Preferences &p) {
  uint8_t v = p.getUChar("vol", AUDIO_VOL_DEFAULT);
  return v > 10 ? AUDIO_VOL_DEFAULT : v;
}

// Diagnostics for HEALTH: times the DMA ran dry mid-sound (the stutter), and
// writes that returned without blocking. audioUnderrunsCounted() is false when
// the driver hook could not be installed, so 0 would mean nothing.
uint32_t audioUnderruns();
uint32_t audioShortWrites();
bool audioUnderrunsCounted();
// Whether the I2S channel is running. It is stopped while nothing plays (see
// audio.cpp); HEALTH's pwr line reports it.
bool audioI2sActive();

void audioBegin();          // init ES8311 + I2S + amplificador + tarea de audio
void sfxPlay(uint8_t id);   // encola un efecto (no bloquea el loop)
void audioSetEnabled(bool on);
bool audioEnabled();
