#include "audio.h"
#include "soundseq.h"
#include "driver/i2s_std.h"
#include "pin_config.h"
#include <Arduino.h>
#include <Wire.h>
#include <ESP_I2S.h>
#include <Preferences.h>
#include "nvsinfo.h"   // logKeyFailure(): the vol/snd settings writes were silent

// ---------------------------------------------------------------------------
// Audio del TamaPoke: códec ES8311 (DAC -> amplificador PA -> altavoz) por I2S.
// Init del ES8311 portado del driver oficial de Espressif (esp-bsp), fijado a
// MCLK=4.096MHz (256*fs), 16kHz, 16-bit, esclavo I2S. Los efectos son tonos
// cuadrados (estilo Game Boy) sintetizados en una tarea aparte para no
// bloquear el loop de juego.
// ---------------------------------------------------------------------------

#define ES8311_ADDR 0x18
#define SAMPLE_RATE 16000

static I2SClass i2s;
static bool gReady = false;
static bool gOn = true;
static QueueHandle_t gQ = nullptr;

// ---- I2C del códec ----
static bool esW(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(ES8311_ADDR);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}
static uint8_t esR(uint8_t reg) {
  Wire.beginTransmission(ES8311_ADDR);
  Wire.write(reg);
  Wire.endTransmission(false);
  Wire.requestFrom(ES8311_ADDR, 1);
  return Wire.available() ? Wire.read() : 0;
}

// Secuencia de init VERIFICADA EN ESTA PLACA (proyecto PlaneRadar2.0, misma
// Waveshare 1.75). Clave: reloj DERIVADO DEL BCLK (reg01=0xBF, sin MCLK externo)
// y referencia interna que alimenta el DAC (reg44=0x58); sin esos dos el codec
// respondia por I2C pero no salia audio. 16kHz, 16-bit, esclavo I2S.
static bool es8311Init() {
  Wire.beginTransmission(ES8311_ADDR);
  if (Wire.endTransmission() != 0) return false;

  // open()
  esW(0x0D, 0xFA); esW(0x44, 0x08); esW(0x44, 0x08);  // power up + quirk de 1a escritura
  esW(0x01, 0x30); esW(0x02, 0x00); esW(0x03, 0x10); esW(0x16, 0x24);
  esW(0x04, 0x10); esW(0x05, 0x00); esW(0x0B, 0x00); esW(0x0C, 0x00);
  esW(0x10, 0x1F); esW(0x11, 0x7F);
  esW(0x00, 0x80); esW(0x00, 0x80);                   // reset clock, esclavo
  esW(0x01, 0xBF);                                    // clk src = BCLK (sin MCLK externo)
  { uint8_t r = esR(0x06); r &= ~0x20; esW(0x06, r); }  // SCLK no invertido
  esW(0x13, 0x10); esW(0x1B, 0x0A); esW(0x1C, 0x6A);
  esW(0x44, 0x58);                                    // referencia interna -> alimenta el DAC

  // config_sample(): BCLK*8 = DIG_MCLK
  esW(0x02, 0x18); esW(0x05, 0x00); esW(0x03, 0x10); esW(0x04, 0x20);
  { uint8_t r = esR(0x07); r &= 0xC0; esW(0x07, r); }
  esW(0x08, 0xFF);
  { uint8_t r = esR(0x06); r &= 0xE0; r |= 0x03; esW(0x06, r); }  // bclk_div=4

  // formato I2S 16-bit
  esW(0x09, 0x0C); esW(0x0A, 0x0C);

  // start() DAC esclavo
  esW(0x00, 0x80); esW(0x01, 0xBF); esW(0x09, 0x0C); esW(0x0A, 0x0C);
  esW(0x17, 0xBF); esW(0x0E, 0x02); esW(0x12, 0x00); esW(0x14, 0x1A);
  esW(0x0D, 0x01); esW(0x15, 0x40); esW(0x37, 0x08); esW(0x45, 0x00);

  // volumen + unmute
  esW(0x32, 0xBF);                                    // volumen DAC ~0 dB
  { uint8_t r = esR(0x31); r &= 0x9F; esW(0x31, r); }  // unmute
  return true;
}

// ---- playback ----
// What plays when lives in SoundSeq (soundseq.cpp, no Arduino dependency, so
// the emulator and the tests render exactly this). This file only moves its
// samples to the codec and runs the amplifier.

// One DMA frame (the driver's dma_frame_num, 240) per write: 15 ms at 16 kHz.
// The driver holds six of them, 90 ms, and i2s.write() blocks while they are
// full -- which is where this task sleeps, and what keeps IDLE0 fed.
#define AUDIO_BLOCK 240
// The amplifier stays on this long after the last sound. It used to switch off
// 40 ms after the last write while up to 90 ms of that sound was still queued
// in DMA, so a short cue -- the 35 ms tap above all -- was cut off or lost
// entirely depending on where the DMA ring happened to be, and every cue began
// and ended with an amplifier pop.
#define AMP_HOLD_MS 2000
#define I2S_SETTLE_MS 12   // I2S running before the PA comes up (see i2sRun)

static int16_t buf[AUDIO_BLOCK * 2];  // stereo interleaved (L=R)
static int16_t mono[AUDIO_BLOCK];
static SoundSeq gSeq;
static volatile uint8_t gMusic = MUS_NONE;
static volatile uint8_t gVol = AUDIO_VOL_DEFAULT;

// Underruns: the DMA ran out of samples while a sound was playing, so the codec
// played silence in the middle of it -- the stutter. Counted by the driver's
// own queue-overflow event, which fires when every DMA buffer has been sent
// and none refilled. Only counted while streaming: idle, that is normal.
static volatile uint32_t gUnderruns = 0;
static volatile uint32_t gShortWrites = 0;
static volatile bool gStreaming = false;
static bool gUnderrunHooked = false;
static IRAM_ATTR bool onSendOverflow(i2s_chan_handle_t, i2s_event_data_t *, void *) {
  if (gStreaming) gUnderruns++;
  return false;
}

// The I2S channel is stopped whenever the amp is off. It used to run for the
// whole uptime -- DMA, BCLK and MCLK clocking out silence into an idle codec --
// which costs current for nothing on a device that is silent almost always.
// Restarting it is two driver calls, done before the amp comes on, so the
// codec has its clocks back (and 12 + 6 ms to settle) before anything is heard.
//
// The wait before the amp was 2 ms, and the first sound after a silence could
// pop -- most likely the ES8311 still locking onto MCLK when the PA came up
// (INFERRED, not measured on a scope). 12 ms gives it time to settle with the
// speaker still disconnected. The cost is a first tap sound
// 18 ms after the tap instead of 8 -- under a frame, below what a finger
// notices -- and only the FIRST one: within AMP_HOLD_MS the amp stays up and
// every later sound starts at once.
static volatile bool gI2sOn = true;
static void i2sRun(bool on) {
  i2s_chan_handle_t tx = i2s.txChan();
  if (!tx || on == gI2sOn) return;
  if ((on ? i2s_channel_enable(tx) : i2s_channel_disable(tx)) == ESP_OK) gI2sOn = on;
}
bool audioI2sActive() { return gI2sOn; }

static void audioTask(void *) {
  uint8_t id, lastReq = MUS_NONE;
  bool ampOn = false;
  uint32_t quiet = 0;   // samples of silence since the last sound
  const uint32_t HOLD = (uint32_t)SAMPLE_RATE * AMP_HOLD_MS / 1000;

  for (;;) {
    bool on = gOn && gReady;
    // Idle: sleep on the queue. A music request arrives through gMusic, so
    // the wait is bounded.
    if (!ampOn) {
      if (xQueueReceive(gQ, &id, pdMS_TO_TICKS(40)) == pdTRUE && on) gSeq.sfx(id);
    }
    // every request waiting, so a burst of taps is answered by the newest
    while (xQueueReceive(gQ, &id, 0) == pdTRUE) if (on) gSeq.sfx(id);
    uint8_t m = on ? gMusic : MUS_NONE;
    if (m != lastReq) { gSeq.music(m); lastReq = m; }
    if (!on) gSeq.stopAll();
    if (lastReq == MUS_VICTORY && gSeq.music() == MUS_NONE) {
      // the fanfare is a one-shot and has finished
      if (gMusic == MUS_VICTORY) gMusic = MUS_NONE;
      lastReq = MUS_NONE;
    }

    if (!ampOn) {
      if (!gSeq.sounding()) continue;
      i2sRun(true); delay(I2S_SETTLE_MS); // clocks back to the codec first
      digitalWrite(PA, HIGH); delay(6);   // let the amplifier settle
      ampOn = true; quiet = 0; gStreaming = true;
    }

    gSeq.render(mono, AUDIO_BLOCK, gVol);
    for (int i = 0; i < AUDIO_BLOCK; i++) { buf[i * 2] = mono[i]; buf[i * 2 + 1] = mono[i]; }
    size_t w = i2s.write((uint8_t *)buf, sizeof(buf));
    if (w < sizeof(buf)) {
      // The write did not block. Never spin: a loop here at priority above
      // IDLE0 is exactly the task_wdt "CPU 0: audio" seen once on a board.
      gShortWrites++;
      vTaskDelay(pdMS_TO_TICKS(15));
    }

    if (gSeq.sounding()) quiet = 0;
    else if ((quiet += AUDIO_BLOCK) >= HOLD) {
      // Everything rendered so far has been silence for AMP_HOLD_MS, far more
      // than the 90 ms the DMA holds, so nothing audible is cut.
      gStreaming = false;
      digitalWrite(PA, LOW);
      ampOn = false;
      i2sRun(false);                      // and stop clocking out silence
    }
  }
}

uint32_t audioUnderruns() { return gUnderruns; }
uint32_t audioShortWrites() { return gShortWrites; }
bool audioUnderrunsCounted() { return gUnderrunHooked; }

void audioMusic(uint8_t id) { gMusic = (id < 3) ? id : MUS_NONE; }

void audioSetVolume(uint8_t v) {
  gVol = v > 10 ? 10 : v;
  Preferences p;
  p.begin("tamapoke", false);
  if (!p.putUChar("vol", gVol)) logKeyFailure("audio", "vol");
  p.end();
}
uint8_t audioVolume() { return gVol; }

void audioBegin() {
  // I2S primero: arranca el MCLK que necesita el códec para engancharse
  pinMode(PA, OUTPUT);
  digitalWrite(PA, LOW);   // amp apagado; la tarea lo enciende al reproducir

  i2s.setPins(I2S_BCK_IO, I2S_WS_IO, I2S_DO_IO, I2S_DI_IO, I2S_MCK_IO);
  if (!i2s.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT,
                 I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH)) {
    Serial.println("I2S begin failed");
    return;
  }
  if (!es8311Init()) { Serial.println("ES8311 not responding (audio off)"); return; }

  Preferences p;
  p.begin("tamapoke", true);
  gOn = p.getBool("snd", true);
  gVol = audioVolumeFrom(p);
  p.end();

  // Hook the driver's queue-overflow event for the underrun count. It can only
  // be registered on a disabled channel; if any step fails the counter reads
  // "n/a" in HEALTH and audio carries on regardless.
  {
    i2s_chan_handle_t tx = i2s.txChan();
    i2s_event_callbacks_t cb = {};
    cb.on_send_q_ovf = onSendOverflow;
    if (tx && i2s_channel_disable(tx) == ESP_OK) {
      gUnderrunHooked = i2s_channel_register_event_callback(tx, &cb, nullptr) == ESP_OK;
      if (i2s_channel_enable(tx) != ESP_OK) Serial.println("I2S re-enable failed");
    }
  }

  i2sRun(false);   // idle until the first sound
  gReady = true;
  gQ = xQueueCreate(8, sizeof(uint8_t));
  // Priority 5: above the Arduino loop and the idle task, below the WiFi and
  // timer tasks. It sleeps inside i2s.write() for all but the few hundred
  // microseconds a block takes to render, so it cannot starve IDLE0 -- and at
  // priority 1 anything else runnable on core 0 could make it miss the DMA.
  xTaskCreatePinnedToCore(audioTask, "audio", 4096, nullptr, 5, nullptr, 0);
  sfxPlay(SFX_HATCH);  // jingle de arranque (confirma que suena)
}

void sfxPlay(uint8_t id) {
  if (gReady && gOn && gQ) xQueueSend(gQ, &id, 0);  // descarta si la cola esta llena
}

void audioSetEnabled(bool on) {
  gOn = on;
  Preferences p;
  p.begin("tamapoke", false);
  if (!p.putBool("snd", on)) logKeyFailure("audio", "snd");
  p.end();
}
bool audioEnabled() { return gOn; }
