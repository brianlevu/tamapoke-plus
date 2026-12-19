// Putting the device down must not cost you the creature -- and a night is a
// night, whether or not anybody turns the light off.
//
// A player left the board running overnight with the pet awake and came back to
// a Dratini that had run away: the LIVE awake tick is the only drain path with
// no floor. v12 closed that with "screen off AND 00:00-06:00 puts it to sleep".
//
// v13h (the owner, on the real board: "it doesn't make sense on how Pokemon
// live") replaced that with the creature's own bedtime:
//   - from BEDTIME_HOUR (20:00) it goes to bed by itself, screen on or off; with
//     the screen on it gets one sleepy tick first, and waits for an action
//   - asleep from bedtime to WAKE_HOUR (07:00), and while it waits for you after
//     that, food, joy and hygiene do not drop, no poop, no care mistakes --
//     live AND offline, through ONE predicate (Pet::nightRest)
//   - opening the screen at night shows it asleep; the first look after 07:00
//     wakes it with a good morning and MORNING_HUNGER less food
//   - the day is unchanged: a screen off at noon does not sleep it
//
// The intent of the old test stands: a creature never reaches zero overnight or
// by mid-morning.
#include "Arduino.h"
#include "Preferences.h"
#include "pet.h"
#include "party.h"
#include <cstdio>
uint32_t g_seed=23; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX=0,g_touchY=0; volatile bool g_touchDown=false; bool wasPressed=false;
uint32_t millis(){return 0;} void FakeESP::restart(){exit(0);}
int FakeSerial::available(){return 0;} String FakeSerial::readStringUntil(char){return String("");}
void sfxPlay(uint8_t){}
static int bad=0;
static void ck(bool ok,const char*w){printf("%s  %s\n",ok?"PASS":"FAIL",w); if(!ok)bad++;}

// an epoch whose hour is exactly h, on a day a real clock could read
// (2025-12-06, the day the home_* shots use; before 2024 is an unset clock)
static uint32_t atHour(int h){ return 1764979200u + (uint32_t)h * 3600 + 90; }

// Every case starts awake and unowned. The suite shares one NVS store, so a Pet
// built after another one slept would LOAD that sleep -- which is correct
// behaviour and a wrong starting point for the next test.
static void fresh(Pet &p, int hour){
  p.begin();
  p.dbgHatchAs(147,false);
  p.sleeping = false;
  p.sleepAuto = SLEEP_NONE;
  p.clockUnset = false;
  p.bedtimeHold = false;
  p.screenIsOff = false;
  p.poops = 0;
  p.fullness = p.joy = p.energy = p.hygiene = 100;
  p.lastSeenEpoch = atHour(hour);
}

// run n minutes of live ticks from `from`, moving the clock with them
static void liveFrom(Pet &p, uint32_t from, int n){
  for (int i = 0; i < n; i++) {
    p.lastSeenEpoch = from + (uint32_t)i * 60;
    p.dbgTick();
  }
}
static void liveMinutes(Pet &p, int startHour, int n){ liveFrom(p, atHour(startHour), n); }

int main(){
  // --- THE DAY: putting it down does NOT pause the game
  {
    Pet p; fresh(p, 13);
    p.setScreenOff(true);
    ck(!p.sleeping, "screen off in the afternoon does not put it to sleep");
    liveMinutes(p, 13, 120);
    printf("      two hours face-down at 13:00: food=%u joy=%u hyg=%u\n",
           p.fullness, p.joy, p.hygiene);
    ck(!p.sleeping && p.fullness == 0, "it still gets hungry with the screen off during the day");
  }

  // --- BEDTIME with the screen ON: one sleepy beat, then bed
  {
    Pet p; fresh(p, 20);
    liveMinutes(p, 20, 1);
    ck(!p.sleeping && p.drowsy(), "20:00, screen on: first a sleepy beat (awake, Zz)");
    liveFrom(p, atHour(20) + 60, 1);
    ck(p.sleeping && !p.drowsy(), "and asleep one tick later -- within the beat");
  }

  // --- BEDTIME waits for an action in progress
  {
    Pet p; fresh(p, 20);
    p.bedtimeHold = true;                 // a minigame or a battle is running
    liveMinutes(p, 20, 10);
    ck(!p.sleeping && !p.drowsy(), "mid-game at 20:00: no beat, no bed, the game finishes");
    p.bedtimeHold = false;
    liveFrom(p, atHour(20) + 600, 2);
    ck(p.sleeping, "and it goes to bed right after");
  }

  // --- BEDTIME with the screen OFF: at once
  {
    Pet p; fresh(p, 19);
    p.setScreenOff(true);
    ck(!p.sleeping, "19:00, screen off: still the evening, still awake");
    liveMinutes(p, 19, 61);              // through 20:00
    ck(p.sleeping, "and in bed by itself once 20:00 arrives");
  }

  // --- OPENING THE SCREEN AT NIGHT shows it asleep
  {
    Pet p; fresh(p, 2);
    p.setScreenOff(true);
    ck(p.sleeping, "asleep at 02:00");
    p.setScreenOff(false);
    ck(p.sleeping, "screen opened at 02:00: still asleep");
    ck(!p.lookedAt() && p.sleeping, "and a touch at 02:00 does not wake it either");
  }

  // --- THE ONE THAT MATTERS: the whole night and the lie-in cost nothing
  {
    Pet p; fresh(p, 20);
    p.fullness = 70; p.joy = 60; p.energy = 40; p.hygiene = 50;
    p.setScreenOff(true);
    liveMinutes(p, 20, 13 * 60);         // 20:00 -> 09:00, nobody looks
    printf("      at 09:00 unattended: food=%u joy=%u ene=%u hyg=%u poops=%u mist=%u\n",
           p.fullness, p.joy, p.energy, p.hygiene, p.poops, p.careMistakes);
    ck(p.sleeping && p.waitingForMorning(), "09:00, nobody up yet: still asleep, waiting for you");
    ck(p.fullness == 70 && p.joy == 60 && p.hygiene == 50,
       "a night and a lie-in drain NOTHING");
    ck(p.energy == 100, "and it is rested");
    ck(p.poops == 0 && p.careMistakes == 0, "no poop, no care mistakes");
    ck(!p.canRunawayNow(), "NOWHERE NEAR running away");

    // the first look at 09:00: good morning, a bit hungry
    p.lastSeenEpoch = atHour(9) + 30;
    p.setScreenOff(false);
    ck(!p.sleeping && p.goodMorning, "first look at 09:00: awake, with a good morning");
    ck(p.fullness == 70 - MORNING_HUNGER, "food dropped by exactly MORNING_HUNGER");
    ck(p.joy == 60 && p.hygiene == 50, "and nothing else");
  }

  // --- the morning look is a TOUCH too, when the screen is already on
  {
    Pet p; fresh(p, 6);
    p.setScreenOff(true);
    ck(p.sleeping, "asleep at 06:00");
    p.setScreenOff(false);                // opened at 06:30: still night
    ck(p.sleeping, "screen on at 06:00 is still the night");
    liveMinutes(p, 7, 2);                  // the screen stays on into 07:00
    ck(p.sleeping, "07:00 with the screen on: still asleep until you touch");
    ck(p.lookedAt() && !p.sleeping, "a touch after 07:00 wakes it");
  }

  // --- POWERED OFF 19:00 to 09:00 (the offline catch-up)
  {
    Pet p; fresh(p, 19);
    p.fullness = 100; p.joy = 100; p.energy = 50; p.hygiene = 100;
    p.dbgSetSeen(atHour(19) - 90);         // 19:00:00 sharp
    p.syncClock(atHour(9) - 90 + 86400);   // 09:00:00 the next morning
    printf("      offline 19:00->09:00: food=%u joy=%u ene=%u hyg=%u poops=%u sleeping=%d wait=%d\n",
           p.fullness, p.joy, p.energy, p.hygiene, p.poops, (int)p.sleeping,
           (int)p.waitingForMorning());
    ck(p.sleeping && p.waitingForMorning(), "off overnight: asleep, waiting for you");
    // 19:01..19:59 awake offline (59 minutes: food -2, the rest -1, floor 15),
    // then from 20:00 nothing at all
    ck(p.fullness == 15 && p.joy == 100 - 59 && p.hygiene == 100 - 59,
       "only the awake hour before bedtime drained (as if asleep after 20:00)");
    ck(p.energy == 100, "and energy came back overnight");
    ck(p.poops == 0, "an hour awake is not a poop (240 awake minutes are)");
    uint8_t before = p.fullness;
    p.fullness = 90; before = 90;
    ck(p.lookedAt() && !p.sleeping, "first look at 09:00 wakes it");
    ck(p.fullness == before - MORNING_HUNGER, "food dropped by exactly MORNING_HUNGER");
    ck(p.goodMorning, "with a good morning");
  }

  // --- a good morning never starves it
  {
    Pet p; fresh(p, 22);
    p.setScreenOff(true);
    liveMinutes(p, 22, 60);
    p.fullness = 18;
    liveMinutes(p, 7, 2);
    p.lookedAt();
    ck(p.fullness == MORNING_FOOD_FLOOR, "food 18 at the look: floored at 15, not 0");
  }

  // --- THE LIGHT BUTTON at night: wakes it, and again sends it to bed
  {
    Pet p; fresh(p, 22);
    liveMinutes(p, 22, 2);
    ck(p.sleeping, "asleep at 22:00 (screen on)");
    p.toggleLight();
    ck(!p.sleeping, "the light wakes it at 22:00");
    liveMinutes(p, 22, 30);
    ck(!p.sleeping, "and it stays up while the screen is on");
    p.toggleLight();
    ck(p.sleeping, "tapped again: back to bed");
    liveMinutes(p, 22, 5);
    ck(p.sleeping && p.nightRest(), "and that is the night's sleep");
    p.toggleLight();
    ck(!p.sleeping, "woken again...");
    p.setScreenOff(true);
    ck(p.sleeping, "...and the screen going off sends it back to bed (no awake night)");
  }

  // --- the light sends it to bed EARLY, as before
  {
    Pet p; fresh(p, 18);
    p.toggleLight();
    ck(p.sleeping, "the light puts it to bed by hand at 18:00");
    liveMinutes(p, 18, 30);
    ck(p.sleeping, "it stays there");
    ck(!p.nightRest(), "before bedtime it is an ordinary nap (the old floors)");
    liveMinutes(p, 20, 1);
    ck(p.nightRest(), "and from 20:00 it is the night's sleep");
  }

  // --- a daytime nap by hand: the old sleep floors, not the night's
  {
    Pet p; fresh(p, 13);
    p.toggleLight();
    liveMinutes(p, 13, 60);
    ck(p.sleeping && p.fullness < 100, "a daytime nap still drains slowly");
    p.setScreenOff(false);
    ck(p.sleeping, "the screen does not wake a nap");
    p.toggleLight();
    ck(!p.sleeping, "only the light does");
  }

  // --- total neglect while AWAKE still ends badly: the teeth are still there
  {
    Pet p; fresh(p, 9);
    liveMinutes(p, 9, 170);
    ck(!p.sleeping, "ignored all day, still awake");
    ck(p.canRunawayNow(), "and genuine neglect still makes it ready to leave");
  }

  // --- a clock that was never set never auto-sleeps
  {
    Pet p; fresh(p, 22);
    p.lastSeenEpoch = 0;
    p.setScreenOff(true);
    p.dbgTick(); p.dbgTick();
    ck(!p.sleeping, "no clock, no bedtime");
  }
  {
    // an RTC reading 1970 (lost power, or the emulator) at "22:00"
    Pet p; fresh(p, 22);
    p.lastSeenEpoch = 22u * 3600 + 86400u * 30;
    p.setScreenOff(true);
    liveFrom(p, 22u * 3600 + 86400u * 30, 5);
    ck(!p.sleeping && !p.drowsy(), "a clock reading 1970 never auto-sleeps");
  }
  {
    Pet p; fresh(p, 22);
    p.clockUnset = true;                   // the RTC was only seeded at boot
    p.setScreenOff(true);
    liveMinutes(p, 22, 5);
    p.setScreenOff(false);
    liveMinutes(p, 22, 5);
    ck(!p.sleeping, "a seeded (unset) RTC at 22:00, screen on or off: never auto-sleeps");
    p.setClock(atHour(22));
    liveMinutes(p, 22, 2);
    ck(p.sleeping, "and once somebody sets the clock, bedtime works");
  }
  {
    // the flag survives a reboot (the checkpoint's reserved tail byte)
    Pet p; fresh(p, 12);
    p.clockUnset = true;
    p.saveNow();
    Pet q; q.begin();
    ck(q.clockUnset, "clockUnset survives a reload");
    q.setClock(atHour(12));
    Pet r; r.begin();
    ck(!r.clockUnset, "and setClock clears it for good");
  }

  // --- THE MORNING AFTER a neglected evening: no runaway on waking
  {
    Pet p; fresh(p, 18);
    p.fullness = p.joy = p.energy = p.hygiene = 0;   // a neglected evening
    p.setScreenOff(true);
    liveMinutes(p, 18, 61);
    p.fullness = p.joy = p.energy = p.hygiene = 0;
    ck(p.canRunawayNow(), "armed by an hour of total neglect before bed");
    liveMinutes(p, 20, 12 * 60);                     // through to 08:00
    ck(p.sleeping, "it slept through the night");
    ck(p.energy == 100, "and energy recovered while it slept");
    ck(!p.canRunawayNow(), "asleep it cannot leave");
    p.setScreenOff(false);
    ck(!p.canRunawayNow(),
       "and waking it does NOT hand you a runaway: 100 energy is not neglect");
  }

  // --- but a creature actually at zero on waking is still ready
  {
    Pet p; fresh(p, 12);
    p.fullness = p.joy = p.energy = p.hygiene = 0;
    liveMinutes(p, 12, 60);
    p.fullness = p.joy = p.energy = p.hygiene = 0;
    ck(p.canRunawayNow(), "genuinely empty and awake is still ready to leave");
  }

  // --- an egg is not something you put to sleep
  {
    Pet p; p.begin(); p.newEgg();
    p.clockUnset = false;
    p.lastSeenEpoch = atHour(22);
    p.setScreenOff(true);
    p.dbgTick();
    ck(!p.sleeping, "an egg does not sleep at 22:00");
    uint32_t a = p.ageMinutes;
    p.lastSeenEpoch = atHour(9);
    ck(!p.lookedAt() && !p.goodMorning, "and an egg gets no good morning");
    ck(p.ageMinutes == a, "and the look changed nothing about it");
  }

  printf("%s\n", bad?"FAILURES":"all good");
  return bad?1:0;
}
