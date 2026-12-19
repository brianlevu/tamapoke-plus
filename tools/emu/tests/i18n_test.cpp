// Checks the positional STRINGS table: a language row with too few entries is
// zero-padded by the compiler with no diagnostic, which silently shifts every
// string after the gap. Also enforces the ASCII-only rule (the bitmap font has
// no glyphs for accents).
#include "Arduino.h"
#include "Preferences.h"
// linked against the same core as every other suite, so it needs the same
// hardware stubs even though it only exercises the string table
uint32_t g_seed = 1;
FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0;
volatile bool g_touchDown = false;
bool wasPressed = false;
uint32_t millis() { return 0; }
void FakeESP::restart() { exit(0); }
int FakeSerial::available() { return 0; }
String FakeSerial::readStringUntil(char) { return String(""); }
void sfxPlay(uint8_t) {}
#include "i18n.h"
#include "moves.h"
#include <cstdio>
#include <cstring>

// STRINGS is file-static, so go through the same accessor the firmware uses.
static const char *LANG[] = { "ES", "EN", "FR", "DE", "IT", "PT" };

int main() {
  int bad = 0;
  for (int l = 0; l < LANG_COUNT; l++)
    for (int s = 0; s < STR_COUNT; s++) {
      setLang((Lang)l);
      const char *v = T((StrId)s);
      if (!v) { printf("NULL  %s index %d\n", LANG[l], s); bad++; continue; }
      for (const unsigned char *p = (const unsigned char *)v; *p; p++)
        if (*p > 0x7F) { printf("NON-ASCII  %s index %d: \"%s\"\n", LANG[l], s, v); bad++; break; }
    }
  for (int l = 0; l < LANG_COUNT; l++) {
    int translated = 0;
    setLang((Lang)l);
    for (int move = 0; move < MOVE_COUNT; move++) {
      const char *value = moveName((uint8_t)move);
      if (!value) { printf("NULL MOVE  %s index %d\n", LANG[l], move); bad++; continue; }
      for (const unsigned char *p = (const unsigned char *)value; *p; p++)
        if (*p > 0x7F) { printf("NON-ASCII MOVE  %s index %d: \"%s\"\n", LANG[l], move, value); bad++; break; }
      if (move && strcmp(value, MOVE_TBL[move].name)) translated++;
      if (strlen(value) > 23) { printf("LONG MOVE  %s index %d: \"%s\"\n", LANG[l], move, value); bad++; }
    }
    if (l == LANG_EN && translated) { printf("EN move names drifted from MOVE_TBL\n"); bad++; }
    if (l != LANG_EN && !translated) { printf("%s move table silently fell back to English\n", LANG[l]); bad++; }
  }
  static const char *EMBER[LANG_COUNT] = {
    "ASCUAS", "EMBER", "FLAMMECHE", "GLUT", "BRACIERE", "BRASA"
  };
  for (int l = 0; l < LANG_COUNT; l++) {
    setLang((Lang)l);
    if (strcmp(moveName(MV_EMBER), EMBER[l])) {
      printf("MOVE ORDER  %s expected %s, got %s\n", LANG[l], EMBER[l], moveName(MV_EMBER));
      bad++;
    }
  }
  // One word per thing (v11c): the battle menu's team button uses the PARTY
  // tab's word; the WILD screen's go button names no other place (it said
  // EXPLORE, which is no tab); titles and sheet titles are ALL CAPS, like the
  // rest (CHOOSE A REGION was followed by "Choose your starter").
  for (int l = 0; l < LANG_COUNT; l++) {
    setLang((Lang)l);
    if (strcmp(T(S_BTL_SWITCH), T(S_TAB_PARTY))) {
      printf("TEAM WORD  %s battle menu \"%s\" vs party tab \"%s\"\n", LANG[l], T(S_BTL_SWITCH), T(S_TAB_PARTY)); bad++;
    }
    static const StrId PLACES[] = { S_TAB_ME, S_TAB_PARTY, S_TAB_HOME, S_TAB_WILD, S_TAB_SHOP, S_TAB_GYM, S_TAB_DEX };
    const char *go = T(S_EXPLORE);
    bool names = strstr(go, "EXPLOR") || strstr(go, "ERKUND") || strstr(go, "ESPLOR");
    for (StrId p : PLACES) if (strstr(go, T(p))) names = true;
    if (names) { printf("GO BUTTON  %s \"%s\" names a place\n", LANG[l], go); bad++; }
    static const StrId TITLES[] = { S_CHOOSE_REGION, S_CHOOSE_STARTER, S_MOVE_PICK, S_PARTY_FULL, S_PARTY_REPLACE, S_BOX_SWAP, S_LEARN_Q, S_BTL_WIN };
    // v13d: the party/box prompts over the ring are ONE line of size 2 in
    // a 320 px box (26 characters), with no name in them to overflow it
    static const StrId ONE_LINE[] = { S_PARTY_REPLACE, S_BOX_SWAP };
    for (StrId t : ONE_LINE)
      if (strlen(T(t)) > 320 / 12 || strchr(T(t), '%')) { printf("ONE LINE  %s \"%s\"\n", LANG[l], T(t)); bad++; }
    for (StrId t : TITLES) {
      const char *v = T(t);
      for (const char *q = v; *q; q++) {
        if (*q == '%') { q++; continue; }        // a %s / %u stays a format
        if (*q >= 'a' && *q <= 'z') { printf("TITLE CASE  %s \"%s\"\n", LANG[l], v); bad++; break; }
      }
    }
  }
  printf("%s: %d languages x %d strings + %d x %d move names\n",
         bad ? "FAIL" : "PASS", LANG_COUNT, STR_COUNT, LANG_COUNT, MOVE_COUNT);
  return bad ? 1 : 0;
}
