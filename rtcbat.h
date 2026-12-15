#pragma once
#include <Arduino.h>

// RTC PCF85063: hora persistente mientras la placa tenga alimentacion
bool rtcBegin();
uint32_t rtcEpoch();             // segundos unix; 0 si el RTC no es valido
void rtcSetEpoch(uint32_t e);

// PMU AXP2101: estado de la bateria
bool batBegin();
void pmuEnablePanel();           // enciende BLDO1 (OLED VDD 3.3V); llamar antes de gfx->begin()
int batPercent();                // 0-100, -1 si no hay bateria conectada
bool batCharging();
bool usbPresent();

// The charger, configured in pwrSetup() (see rtcbat.cpp for the values and
// where they come from) and reported on HEALTH.
struct ChargeInfo {
  const char *state;   // "charging" / "done" / "none" / "n/a" (no PMU)
  uint16_t iccMa;      // constant-current setting, mA
  uint16_t vbusLimMa;  // USB input current limit, mA
  uint16_t batMv;      // battery voltage, 0 with no battery
  int pct;             // gauge, -1 with no battery
  bool usb;
};
ChargeInfo chargeInfo();

// Register code -> mA, and the charger's 3-bit status -> a word. Pure, so the
// tests pin them without a PMU. Codes follow the AXP2101 datasheet and
// XPowersLib: ICC 0 = 0 mA, 4..8 = 100..200 mA in 25 mA steps, 9..16 =
// 300..1000 mA in 100 mA steps; VBUS limit 0..5 = 100/500/900/1000/1500/2000.
inline uint16_t chgCurrentMa(uint8_t code) {
  if (code >= 4 && code <= 8) return (uint16_t)(100 + (code - 4) * 25);
  if (code >= 9 && code <= 16) return (uint16_t)(300 + (code - 9) * 100);
  return 0;
}
inline uint16_t vbusLimitMa(uint8_t code) {
  static const uint16_t T[6] = { 100, 500, 900, 1000, 1500, 2000 };
  return code < 6 ? T[code] : 0;
}
// status: 0 trickle, 1 precharge, 2 constant current, 3 constant voltage,
// 4 done, 5 stopped (STATUS2 bits 0-2)
inline const char *chgStateName(uint8_t status) {
  if (status <= 3) return "charging";
  if (status == 4) return "done";
  return "none";
}

// boton PWR del AXP2101: pulsacion larga 4s = apagado fisico (RTC sigue vivo);
// la pulsacion corta la captura el firmware (pantalla on/off)
void pwrSetup();
// Reads the PMU's latched interrupts ONCE and remembers them. Call this exactly
// once per loop pass, before the accessors below -- they consume what it saw and
// do no I2C of their own. See the note in rtcbat.cpp for why there can only be
// one poller.
void pwrPoll();
bool pwrShortPressed();  // screen on/off

// The AXP2101's latched interrupt status, INTSTS1..3 (0x48..0x4A), decoded.
// Bits (XPowersParams.hpp, split into the three registers the way XPowersLib's
// is*Irq() do): PKEY_SHORT _BV(11) and PKEY_LONG _BV(10) are 0x08 and 0x04 of
// INTSTS2; WARNING_LEVEL1/2 _BV(6)/_BV(7) are 0xC0 of INTSTS1.
//
// Each argument is a register as read, or -1 for a failed read. XPowersLib's
// own getIrqStatus() stores readRegister()'s -1 into a uint8_t, i.e. 0xFF: one
// failed I2C read reported EVERY interrupt, a short press (screen toggles), a
// long press and a low battery at once. So a failed read -- or all three
// registers reading 0xFF, which no real state produces -- decodes as NOTHING
// and returns false; pwrPoll() counts it (pwrIrqReadErrors) and leaves the
// latched bits for the next good read.
struct PwrIrq { bool shortPress, longPress, lowBat; };
inline bool pwrDecodeIrq(int s1, int s2, int s3, PwrIrq *q) {
  q->shortPress = q->longPress = q->lowBat = false;
  if (s1 < 0 || s2 < 0 || s3 < 0 || s1 > 0xFF || s2 > 0xFF || s3 > 0xFF) return false;
  if (s1 == 0xFF && s2 == 0xFF && s3 == 0xFF) return false;
  q->shortPress = (s2 & 0x08) != 0;
  q->longPress = (s2 & 0x04) != 0;
  q->lowBat = (s1 & 0xC0) != 0;
  return true;
}
uint32_t pwrIrqReadErrors();   // pwrPoll() reads that failed and were ignored
// The hold is on its way to the AXP2101's own power-off. This is the only
// warning the firmware gets that the rails are about to drop, so it is the one
// chance to flush a pending save.
bool pwrLongPressed();
// The gauge has dropped past its low-battery warning level. Same purpose: flush
// before a brownout rather than after it.
bool batLowWarning();
