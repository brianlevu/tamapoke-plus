// v13q: bug fixes and small polish before the next flash (2026-12-15).
//
//   1 Bom's Mew knew no moves (mvs 00000000): the PARTY console specimen was
//     banked empty and a RAISE carried that onto the live pet; the old load
//     repair only looked at a pet with lastLearnLevel 0. Cause fixed (PARTY,
//     switchTo, reviveFrom) and a load repair for the live pet, party and box.
//
// Every check drives the firmware's own paths (the console, focusSwap,
// Pet::begin, Party::begin, saveImport/saveExport), never a copy of a rule
// (CLAUDE.md trap 3). Set TP_BOMSAVE to a backup file (IMPORT lines) to also
// replay a real save; it is not committed (it is a child's save).
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "party.h"
#include "dex.h"
#include "moves.h"
#include "save.h"
#include "i18n.h"
#include "battle.h"
#include "inventory.h"
#include "items.h"
#include "life.h"
#include "sdmon.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <unistd.h>
uint32_t g_seed = 17; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX = 0, g_touchY = 0; volatile bool g_touchDown = false;

static std::vector<std::string> gIn;
static size_t gAt = 0;
int FakeSerial::available() { return gAt < gIn.size() ? 1 : 0; }
String FakeSerial::readStringUntil(char) {
  if (gAt >= gIn.size()) return String("");
  return String(gIn[gAt++].c_str());
}
static bool gRestarted = false;
void FakeESP::restart() { emuRunShutdownHandlers(); gRestarted = true; }

void setup(); void render(); void loop(); void handleSerial();
void emuFreezeClock(bool on); void emuClockStep(uint32_t ms);
void focusSwap(uint8_t slot);
bool celebrating();
extern Pet pet; extern Party party;
extern Arduino_Canvas *gfx;

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }

template <class F> static std::string captured(F fn) {
  char path[] = "/tmp/tamapoke_v13q_XXXXXX";
  int fd = mkstemp(path); fflush(stdout);
  int sv = dup(fileno(stdout)); dup2(fd, fileno(stdout));
  fn();
  fflush(stdout); dup2(sv, fileno(stdout)); close(sv);
  lseek(fd, 0, SEEK_SET); std::string o; char b[4096]; ssize_t n;
  while ((n = read(fd, b, sizeof b)) > 0) o.append(b, (size_t)n);
  close(fd); remove(path);
  return o;
}
static std::string console(const std::vector<std::string> &lines) {
  return captured([&] { gIn = lines; gAt = 0; while (gAt < gIn.size()) handleSerial(); });
}

static std::string hexMoves(const uint8_t *m) { char b[16]; snprintf(b, sizeof b, "%02x%02x%02x%02x", m[0], m[1], m[2], m[3]); return b; }
static int countMoves(const uint8_t *m) { int n = 0; for (int i = 0; i < MOVE_SLOTS; i++) if (m[i]) n++; return n; }
static bool sameMoves(const uint8_t *a, const uint8_t *b) { return !memcmp(a, b, MOVE_SLOTS); }

// The export's TLV records, key -> value bytes.
typedef std::map<std::string, std::vector<uint8_t>> Tlv;
static Tlv parseSave(const std::vector<uint8_t> &b) {
  Tlv d;
  if (b.size() < SAVE_HDR + 2) return d;
  size_t at = SAVE_HDR; unsigned cnt = b[5] | (b[6] << 8);
  for (unsigned i = 0; i < cnt && at < b.size(); i++) {
    unsigned kl = b[at++]; std::string k((const char *)&b[at], kl); at += kl;
    at++;   // kind
    unsigned n = b[at] | (b[at + 1] << 8); at += 2;
    d[k] = std::vector<uint8_t>(b.begin() + at, b.begin() + at + n); at += n;
  }
  return d;
}
static std::vector<uint8_t> exportNow() {
  std::vector<uint8_t> b(SAVE_TRANSFER_MAX);
  size_t n = saveExport(b.data(), b.size());
  b.resize(n);
  return b;
}
static std::vector<uint8_t> readBackup(const char *path) {
  std::vector<uint8_t> b; FILE *f = fopen(path, "r"); if (!f) return b;
  char line[512]; std::string hex;
  while (fgets(line, sizeof line, f)) {
    if (strncmp(line, "IMPORT", 6)) continue;
    for (char *p = line + 6; *p; p++) if (isxdigit((unsigned char)*p)) hex += *p;
  }
  fclose(f);
  for (size_t i = 0; i + 1 < hex.size(); i += 2) b.push_back((uint8_t)strtol(hex.substr(i, 2).c_str(), nullptr, 16));
  return b;
}

// ---------------------------------------------------------------------------
static void item1() {
  printf("== 1: a creature never knows no moves (Bom's Mew)\n");
  char m[400];
  uint8_t want[MOVE_SLOTS];

  // (a) THE cause: PARTY <dex> banked a specimen with moves 00000000
  {
    console({ "PARTY CLEAR" });
    std::string o = console({ "PARTY 151" });
    const PartyMon &mew = party.slots[0];
    defaultMovesFor(151, 50, want);
    snprintf(m, sizeof m, "PARTY 151 banks a Lv.50 MEW that knows its level's moves (%s, want %s; %d moves)",
             hexMoves(mew.moves).c_str(), hexMoves(want).c_str(), countMoves(mew.moves));
    ck(mew.dex == 151 && mew.level == 50 && countMoves(mew.moves) > 0 && sameMoves(mew.moves, want), m);
    console({ "PARTY CLEAR" });
  }

  // (b) the RAISE path: an OLD empty record (as on Bom's board) swapped in
  //     through focusSwap -> switchTo is handed its level's set, not nothing
  {
    console({ "PARTY CLEAR" });
    PartyMon old; old.dex = 151; old.level = 50; old.ivAtk = old.ivDef = old.ivSpe = old.ivHp = 20;
    old.trAtk = old.trDef = old.trSpe = 50;   // stateVersion 0, moves 0: the 2026-12-14 21:05 record
    party.add(old);
    focusSwap(0);
    defaultMovesFor(151, pet.level(), want);
    snprintf(m, sizeof m, "RAISE an empty Lv.50 MEW record: the live pet is MEW Lv.%u knowing %s (want %s), lastLearnLevel %u",
             pet.level(), hexMoves(pet.moves).c_str(), hexMoves(want).c_str(), pet.lastLearnLevel);
    ck(pet.speciesId == 151 && pet.level() == 50 && pet.moveCount() > 0 && sameMoves(pet.moves, want) &&
       pet.lastLearnLevel == 50, m);
    console({ "PARTY CLEAR" });
  }

  // (c) the load repair, live pet: Bom's exact shape -- Lv.61, mvlv 61, mvs 0
  {
    pet.dbgHatchAs(151, false);
    pet.ageMinutes = 60UL * MINUTES_PER_LEVEL;
    for (int i = 0; i < MOVE_SLOTS; i++) pet.moves[i] = 0;
    pet.lastLearnLevel = 61;
    pet.saveNow();
    { Pet raw; raw.begin(); }   // (the repair lives in begin(); this is the probe below)
    Pet c; c.begin();
    defaultMovesFor(151, 61, want);
    snprintf(m, sizeof m, "a saved Lv.61 MEW with mvs 00000000 and mvlv 61 loads knowing %s (want %s), mvlv %u, a save pending %d",
             hexMoves(c.moves).c_str(), hexMoves(want).c_str(), c.lastLearnLevel, (int)c.savePending());
    ck(c.speciesId == 151 && c.level() == 61 && sameMoves(c.moves, want) && countMoves(want) > 0 &&
       c.lastLearnLevel == 61 && c.savePending(), m);
    // idempotent: once written, a second load changes nothing and asks for no save
    c.saveNow();
    std::vector<uint8_t> e1 = exportNow();
    Pet d; d.begin();
    std::vector<uint8_t> e2 = exportNow();
    snprintf(m, sizeof m, "after the repair is saved, the next load knows the same %s and writes nothing (export %s)",
             hexMoves(d.moves).c_str(), e1 == e2 ? "byte-identical" : "CHANGED");
    ck(sameMoves(d.moves, want) && !d.savePending() && e1 == e2, m);
  }

  // (d) the load repair, party and box: only that record's 4 move bytes change
  {
    console({ "PARTY CLEAR" });
    PartyMon keep; keep.dex = 25; keep.level = 30; keep.stateVersion = 1; keep.ageMinutes = 29UL * MINUTES_PER_LEVEL;
    defaultMovesFor(25, 30, keep.moves);
    PartyMon empty; empty.dex = 133; empty.level = 50; empty.ivAtk = empty.ivDef = empty.ivSpe = empty.ivHp = 20;
    empty.trAtk = 61; empty.trDef = empty.trSpe = 50; empty.stateVersion = 1; empty.lastLearnLevel = 50;
    empty.ageMinutes = 2942;   // the 2026-12-14 EEVEE on Bom's board: raised, swapped back out, knowing nothing
    party.slots[1] = keep; party.slots[2] = empty; party.save();
    for (auto &b : party.box) b = PartyMon();
    party.box[0] = keep; party.box[4] = empty; party.box[4].dex = 151; party.boxSave();
    PartyMon slotsBefore[PARTY_SLOTS], boxBefore[BOX_SLOTS];
    memcpy(slotsBefore, party.slots, sizeof slotsBefore); memcpy(boxBefore, party.box, sizeof boxBefore);
    Party q; q.begin();
    uint8_t wE[MOVE_SLOTS], wM[MOVE_SLOTS]; defaultMovesFor(133, 50, wE); defaultMovesFor(151, 50, wM);
    // every byte but the repaired records' moves[] is the same
    PartyMon sx[PARTY_SLOTS], bx[BOX_SLOTS];
    memcpy(sx, q.slots, sizeof sx); memcpy(bx, q.box, sizeof bx);
    memcpy(sx[2].moves, slotsBefore[2].moves, MOVE_SLOTS); memcpy(bx[4].moves, boxBefore[4].moves, MOVE_SLOTS);
    bool rest = !memcmp(sx, slotsBefore, sizeof sx) && !memcmp(bx, boxBefore, sizeof bx);
    snprintf(m, sizeof m, "load: party EEVEE %s (want %s), box MEW %s (want %s), the PIKACHUs untouched %d, every other byte the same %d",
             hexMoves(q.slots[2].moves).c_str(), hexMoves(wE).c_str(), hexMoves(q.box[4].moves).c_str(), hexMoves(wM).c_str(),
             sameMoves(q.slots[1].moves, keep.moves) && sameMoves(q.box[0].moves, keep.moves), (int)rest);
    ck(sameMoves(q.slots[2].moves, wE) && sameMoves(q.box[4].moves, wM) && countMoves(wE) && countMoves(wM) &&
       sameMoves(q.slots[1].moves, keep.moves) && sameMoves(q.box[0].moves, keep.moves) && rest, m);
    // and it is written: a third reader sees the repair without doing it again
    std::vector<uint8_t> e1 = exportNow();
    Party r; r.begin();
    std::vector<uint8_t> e2 = exportNow();
    // the blobs as NVS holds them (a reload would repair again in RAM and hide a missing write)
    PartyMon rawP[PARTY_SLOTS], rawB[BOX_SLOTS];
    { Preferences p; p.begin("tamapoke", true); p.getBytes("party", rawP, sizeof rawP); p.getBytes("box", rawB, sizeof rawB); p.end(); }
    bool stored = sameMoves(rawP[2].moves, wE) && sameMoves(rawB[4].moves, wM);
    snprintf(m, sizeof m, "the repaired party and box are in NVS (%d: party %s, box %s), the next load reads them (%d), and a second load writes nothing (%s)",
             (int)stored, hexMoves(rawP[2].moves).c_str(), hexMoves(rawB[4].moves).c_str(),
             (int)(sameMoves(r.slots[2].moves, wE) && sameMoves(r.box[4].moves, wM)), e1 == e2 ? "identical" : "CHANGED");
    ck(stored && sameMoves(r.slots[2].moves, wE) && sameMoves(r.box[4].moves, wM) && e1 == e2, m);
    party.begin();
    console({ "PARTY CLEAR" });
    for (auto &b : party.box) b = PartyMon();
    party.boxSave();
  }

  // (e) v13s REVERSED this: "a species with nothing at its level stays empty"
  //     was how Denis's PYUKUMUKU (Lv.3) kept mvs 00000000 through the repair.
  //     Every species now gets at least one move (v13s_test pins the floor);
  //     here: no species is empty at Lv.1-5, and such a record IS repaired.
  {
    int dex = 0, lvl = 0;
    for (int d = 1; d <= DEX_COUNT && !dex; d++)
      for (int l = 1; l <= 5 && !dex; l++) { uint8_t t[MOVE_SLOTS]; defaultMovesFor(d, l, t); if (!countMoves(t)) { dex = d; lvl = l; } }
    PartyMon none; none.dex = 771; none.level = 3;
    bool changed = repairEmptyMoves(none);
    snprintf(m, sizeof m, "no species is empty at Lv.1-5 (first empty: dex %d Lv.%d); an empty PYUKUMUKU Lv.3 record is repaired (%d, %s)",
             dex, lvl, (int)changed, hexMoves(none.moves).c_str());
    ck(dex == 0 && changed && countMoves(none.moves) > 0, m);
    // and the census: at the levels a console specimen or a kid's pet has
    int zero50 = 0;
    for (int d = 1; d <= DEX_COUNT; d++) { uint8_t t[MOVE_SLOTS]; defaultMovesFor(d, 50, t); if (!countMoves(t)) zero50++; }
    uint8_t mew[MOVE_SLOTS]; defaultMovesFor(151, 61, mew);
    // (informational: species whose data has no move at Lv.50 at all -- no repair can invent one)
    std::string z; for (int d = 1; d <= DEX_COUNT; d++) { uint8_t t[MOVE_SLOTS]; defaultMovesFor(d, 50, t); if (!countMoves(t)) z += " " + std::to_string(d); }
    printf("     species with no move at Lv.50 in the data (%d):%s\n", zero50, z.c_str());
    snprintf(m, sizeof m, "MEW at Lv.61 learns %s (%d moves): a mythical HAS a learnset, so the empty set was not the data",
             hexMoves(mew).c_str(), countMoves(mew));
    ck(countMoves(mew) == 4, m);
  }

  // (f) a real save, when one is given (TP_BOMSAVE): import, boot, compare
  if (const char *bp = getenv("TP_BOMSAVE")) {
    std::vector<uint8_t> raw = readBackup(bp);
    bool imp = !raw.empty() && saveImport(raw.data(), raw.size());
    Tlv before = parseSave(raw);
    Pet c; c.begin();
    Party q; q.begin();
    // an empty live set gets its level's; a live set that knew something is untouched
    if (countMoves(before["mvs"].data())) memcpy(want, before["mvs"].data(), MOVE_SLOTS);
    else defaultMovesFor(c.speciesId, c.level(), want);
    snprintf(m, sizeof m, "[%s] imports (%d); the live %s Lv.%u had mvs %s and now knows %s (want %s), mvlv %u",
             bp, (int)imp, DEX_TBL[c.speciesId].name, c.level(), hexMoves(before["mvs"].data()).c_str(),
             hexMoves(c.moves).c_str(), hexMoves(want).c_str(), c.lastLearnLevel);
    ck(imp && c.moveCount() > 0 && sameMoves(c.moves, want), m);
    c.saveNow();
    std::vector<uint8_t> e1 = exportNow();
    Tlv after = parseSave(e1);
    std::string diff; std::set<std::string> diffs;
    for (auto &kv : before) if (!after.count(kv.first) || after[kv.first] != kv.second) { diffs.insert(kv.first); diff += " " + kv.first; }
    for (auto &kv : after) if (!before.count(kv.first)) { diffs.insert(kv.first); diff += " +" + kv.first; }
    // the moves inside the pet checkpoint (body offset 39..42) are the repair; the
    // rest of petA/petB is the save's own generation, age, clock and CRC
    // party and box: the ONLY bytes allowed to move are 26..29 (moves[]) of a
    // record that knew nothing, and they must become that record's level set
    auto blobOk = [&](const char *key, const char *label) {
      const std::vector<uint8_t> &a = before[key], &b = after[key];
      if (a.size() != b.size()) { printf("     %s: size %zu -> %zu\n", label, a.size(), b.size()); return false; }
      bool ok = true;
      for (size_t r = 0; r + sizeof(PartyMon) <= a.size(); r += sizeof(PartyMon)) {
        PartyMon pa, pb; memcpy(&pa, &a[r], sizeof pa); memcpy(&pb, &b[r], sizeof pb);
        if (!memcmp(&pa, &pb, sizeof pa)) continue;
        PartyMon pm = pb; memcpy(pm.moves, pa.moves, MOVE_SLOTS);
        uint8_t w[MOVE_SLOTS]; defaultMovesFor(pa.dex, (uint8_t)(pa.level > MAX_LEVEL ? MAX_LEVEL : pa.level), w);
        bool fine = !memcmp(&pm, &pa, sizeof pa) && !countMoves(pa.moves) && sameMoves(pb.moves, w);
        printf("     %s slot %zu %s Lv.%u: moves %s -> %s (bytes %zu..%zu of the blob) %s\n", label, r / sizeof(PartyMon),
               pa.dex > 0 && pa.dex <= DEX_COUNT ? DEX_TBL[pa.dex].name : "?", (unsigned)pa.level,
               hexMoves(pa.moves).c_str(), hexMoves(pb.moves).c_str(), r + 26, r + 29, fine ? "(the repair)" : "NOT ALLOWED");
        if (!fine) ok = false;
      }
      return ok;
    };
    bool pOk = blobOk("party", "party"), bOk = blobOk("box", "box");
    bool partyBoxSame = pOk && bOk && after["bag"] == before["bag"] && after["tnam"] == before["tnam"] && after["avtr"] == before["avtr"];
    printf("     keys that differ after the boot + save:%s\n", diff.c_str());
    snprintf(m, sizeof m, "party and box changed only in the moves of a record that knew none, bag, trainer name and avatar byte-identical (%d); mvs is now %s",
             (int)partyBoxSame, hexMoves(after["mvs"].data()).c_str());
    ck(partyBoxSame && sameMoves(after["mvs"].data(), want), m);
    Pet d; d.begin(); Party r; r.begin();
    std::vector<uint8_t> e2 = exportNow();
    snprintf(m, sizeof m, "a second boot of the repaired save changes nothing (%s)", e1 == e2 ? "export identical" : "CHANGED");
    ck(e1 == e2 && !d.savePending(), m);
    pet.begin(); party.begin();
  } else {
    printf("     (TP_BOMSAVE not set: the real-save replay is skipped)\n");
  }
}

// ---------------------------------------------------------------------------
// 2: "STREAK 5, best 0". Cause (a046557, v13d): a best below the current run
// was never repaired on load, and the player-card shot fixture set the streak
// alone. registerCare() keeps best >= streak; both load paths repair it.
// These pin BOTH paths (v13d_test only reached the checkpoint one).
// 1 (g): the revive path (a banked creature brought back while an egg waits)
// asks the same answer as RAISE: an empty record comes back knowing its set.
static void item1g() {
  char m[300];
  Pet c; c.begin();
  PartyMon e; e.dex = 151; e.level = 40; e.ivAtk = e.ivDef = e.ivSpe = e.ivHp = 20; e.trAtk = e.trDef = e.trSpe = 50;
  c.reviveFrom(e);
  uint8_t w[MOVE_SLOTS]; defaultMovesFor(151, 40, w);
  snprintf(m, sizeof m, "revive an empty Lv.40 MEW record: it knows %s (want %s)", hexMoves(c.moves).c_str(), hexMoves(w).c_str());
  ck(countMoves(w) > 0 && sameMoves(c.moves, w), m);
}

static void item2() {
  printf("== 2: the best streak is never below the current streak\n");
  char m[300];
  pet.streak = 5; pet.bestStreak = 0;
  pet.saveNow();
  { Pet c; c.begin();
    snprintf(m, sizeof m, "checkpoint path: saved streak 5 best 0 loads as streak %u best %u", c.streak, c.bestStreak);
    ck(c.streak == 5 && c.bestStreak >= c.streak, m); }
  // the legacy keys alone (a save from before the player checkpoint, or both
  // checkpoints lost): the repair in the legacy read must hold by itself
  { Preferences p; p.begin("tamapoke", false); p.remove("plyA"); p.remove("plyB"); p.end(); }
  { Pet c; c.begin();
    snprintf(m, sizeof m, "legacy path (no plyA/plyB): streak %u best %u", c.streak, c.bestStreak);
    ck(c.streak == 5 && c.bestStreak >= c.streak, m); }
  pet.streak = 0; pet.bestStreak = 0; pet.saveNow();
}

// ---------------------------------------------------------------------------
// 4: the battery while charging. The fuel gauge reads high on the charger and
// the old bolt was 7 px inside the 11 px icon. Now: no number and no level,
// a big outlined bolt instead; the number returns when charging stops.
extern int g_emuBatPct; extern bool g_emuBatCharging;
void uiBatteryBox(int *x, int *y, int *w, int *h); void uiBatteryPlateRect(int *x, int *y, int *w, int *h);
void uiBatteryBoltRect(int *x, int *y, int *w, int *h); bool uiBatteryChargeShown();
void uiBatteryIconRect(int *x, int *y, int *w, int *h); int uiBatteryFillW(int pc);
extern bool playerOpen, partyOpen, boxOpen, galleryOpen, galleryPick, martOpen, exploreOpen, pickOpen, gymOpen, gymPick, battleOpen, cardOpen, screenOff;
void screenPowerWhy(bool off, const char *why); uint8_t uiCurrentScreen();
static std::vector<uint16_t> topRows(int rows) { render(); return std::vector<uint16_t>(gfx->buffer(), gfx->buffer() + 466 * rows); }
static void item4() {
  printf("== 4: charging shows a state, not an overstated number, and a bolt you can see\n");
  char m[300];
  const int savedPct = g_emuBatPct; const bool savedChg = g_emuBatCharging;
  // from a known state: the pet screen, awake panel, nothing open
  playerOpen = partyOpen = boxOpen = galleryOpen = galleryPick = martOpen = exploreOpen = pickOpen = false;
  gymOpen = gymPick = false; battleOpen = false; cardOpen = false;
  if (screenOff) screenPowerWhy(false, "touch");
  printf("     (pet dex %d Lv.%u, %d learn offers pending, declined here)\n", (int)pet.speciesId, pet.level(), (int)pet.hasLearnOffer());
  while (pet.hasLearnOffer()) pet.declineLearn();
  printf("     screen %d, screenOff %d\n", (int)uiCurrentScreen(), (int)screenOff);
  // r2 G1: on the charger the icon shows the PMU's level as a fill (an empty
  // outline read as "flat"), but still no NUMBER: 20 % and 87 % charging may
  // differ only inside the battery outline, and the fill is proportional
  g_emuBatCharging = true;
  g_emuBatPct = 20; auto c20 = topRows(40);
  g_emuBatPct = 87; auto c87 = topRows(40);
  {
    int ix, iy, iw, ih; uiBatteryIconRect(&ix, &iy, &iw, &ih);
    const int ox = ix + 2, oy = iy + 2, ow = iw - 4, oh = ih - 4;   // the outline's inside
    int diffIn = 0, diffOut = 0;
    for (size_t i = 0; i < c20.size(); i++) if (c20[i] != c87[i]) {
      int xx = (int)(i % 466), yy = (int)(i / 466);
      if (xx >= ox && xx < ox + ow && yy >= oy && yy < oy + oh) diffIn++; else diffOut++;
    }
    // the fill's width on the drawn frame, on the inside's middle row
    auto fillW = [&](const std::vector<uint16_t> &f) {
      const int yy = oy + oh / 2; int n = 0;
      const uint16_t rim = f[yy * 466 + ix];                 // the outline's own colour: the fill's too
      for (int xx = ox; xx < ox + ow; xx++) if (f[yy * 466 + xx] == rim) n++;
      return n;
    };
    int w20 = fillW(c20), w87 = fillW(c87);
    snprintf(m, sizeof m, "charging at 20%% and 87%%: %d px differ inside the outline (want > 0), %d outside it (want 0: no number); fill %d and %d px (want %d and %d)",
             diffIn, diffOut, w20, w87, uiBatteryFillW(20), uiBatteryFillW(87));
    ck(diffIn > 0 && diffOut == 0 && abs(w20 - uiBatteryFillW(20)) <= 1 && abs(w87 - uiBatteryFillW(87)) <= 1 && uiBatteryFillW(87) > 2 * uiBatteryFillW(20), m);
  }
  g_emuBatCharging = false;
  g_emuBatPct = 20; auto n20 = topRows(40);
  g_emuBatPct = 87; auto n87 = topRows(40);
  int diffN = 0; for (size_t i = 0; i < n20.size(); i++) if (n20[i] != n87[i]) diffN++;
  snprintf(m, sizeof m, "off the charger 20%% and 87%% differ in %d px (want > 0)", diffN);
  ck(diffN > 0, m);
  // the bolt: big, yellow, inside its rect, on the plate
  g_emuBatCharging = true; g_emuBatPct = 87; render();
  int bx, by, bw, bh; uiBatteryBoltRect(&bx, &by, &bw, &bh);
  int px, py, pw, ph; uiBatteryPlateRect(&px, &py, &pw, &ph);
  const uint16_t *fb = gfx->buffer();
  int yel = 0, y0 = 999, y1 = -1, outside = 0;
  for (int yy = 0; yy < 60; yy++) for (int xx = 0; xx < 466; xx++) if (fb[yy * 466 + xx] == 0xFEC9) {
    bool in = xx >= bx && xx < bx + bw && yy >= by && yy < by + bh;
    if (!in) { outside++; continue; }
    yel++; if (yy < y0) y0 = yy; if (yy > y1) y1 = yy;
  }
  bool onPlate = bx >= px && bx + bw <= px + pw && by >= py && by + bh <= py + ph;
  snprintf(m, sizeof m, "the bolt: %d yellow px, %d rows tall (old bolt: 10 rows, ~35 px), %d outside its rect, inside the plate %d, charge shown %d",
           yel, y1 - y0 + 1, outside, onPlate, uiBatteryChargeShown());
  ck(yel >= 90 && y1 - y0 + 1 >= 18 && outside == 0 && onPlate && uiBatteryChargeShown(), m);
  // no cell: "--" as before, never a bolt
  g_emuBatPct = -1; render(); fb = gfx->buffer(); int yel2 = 0;
  for (int i = 0; i < 466 * 60; i++) if (fb[i] == 0xFEC9) yel2++;
  snprintf(m, sizeof m, "with no cell reading (--) no bolt is drawn even if the charger flag is set (%d yellow px), charge shown %d", yel2, uiBatteryChargeShown());
  ck(yel2 == 0 && !uiBatteryChargeShown(), m);
  g_emuBatPct = savedPct; g_emuBatCharging = savedChg; render();
}

// ---------------------------------------------------------------------------
// 5: one name per place. A title that names a ring stop uses the ring's word.
static void item5() {
  printf("== 5: one name per place (the ring's word in every title)\n");
  char m[300]; int bad = 0; std::string why;
  const Lang was = gLang;
  for (int l = 0; l < LANG_COUNT; l++) {
    setLang((Lang)l);
    char dex[48]; snprintf(dex, sizeof dex, T(S_POKEDEX_FMT), 12u, 1025u);
    char want[48]; snprintf(want, sizeof want, "12/1025");   // r2 M2: the count follows a ball glyph, no word
    if (strcmp(T(S_MART), T(S_TAB_SHOP))) { bad++; why += std::string(" [") + std::to_string(l) + "] mart '" + T(S_MART) + "' vs ring '" + T(S_TAB_SHOP) + "'"; }
    if (strcmp(dex, want)) { bad++; why += std::string(" [") + std::to_string(l) + "] dex '" + dex + "' vs '" + want + "'"; }
  }
  setLang(was);
  snprintf(m, sizeof m, "6 languages: the mart title is the ring's shop word and the dex count reads 'n/N' (after its ball; %d mismatches)%s", bad, why.c_str());
  ck(bad == 0, m);
}

// ---------------------------------------------------------------------------
// 6: no jargon on the battle card: no "IV n" column and no WGT row.
static const char *TLOG = "v13q_test.tlog";
struct Txt { int size, x, y; std::string s; };
static std::vector<Txt> textFrame() {
  std::vector<Txt> v; remove(TLOG); render();
  if (FILE *f = fopen(TLOG, "r")) {
    char line[512];
    while (fgets(line, sizeof line, f)) {
      Txt t; char buf[400] = {0}; unsigned col; int sx;
      if (sscanf(line, "%d\t%d\t%d\t%u\tw%d\t%399[^\n]", &t.size, &t.x, &t.y, &col, &sx, buf) >= 6) { t.s = buf; v.push_back(t); continue; }
      if (sscanf(line, "%d\t%d\t%d\t%u\t%399[^\n]", &t.size, &t.x, &t.y, &col, buf) == 5) { t.s = buf; v.push_back(t); }
    }
    fclose(f);
  }
  return v;
}
extern uint8_t cardPage;
static void item6() {
  printf("== 6: the battle card speaks a child's words (no IV, no WGT)\n");
  char m[400]; int bad = 0, labels = 0; std::string why;
  const Lang was = gLang;
  for (int l = 0; l < LANG_COUNT; l++) {
    setLang((Lang)l);
    cardOpen = true; cardPage = 1;
    auto v = textFrame();
    char ivp[16]; snprintf(ivp, sizeof ivp, T(S_IV_FMT), 7u); std::string ivPre(ivp, strcspn(ivp, "0123456789"));
    for (auto &t : v) {
      if (t.s == T(S_STAT_WGT)) { bad++; why += " [" + std::to_string(l) + "] '" + t.s + "'"; }
      if (!ivPre.empty() && t.s.compare(0, ivPre.size(), ivPre) == 0 && t.y >= 100) { bad++; why += " [" + std::to_string(l) + "] '" + t.s + "'"; }
      for (StrId id : { S_STAT_ATK, S_STAT_DEF, S_STAT_SPE, S_STAT_VIT }) if (t.s == T(id)) labels++;
    }
  }
  setLang(was); cardOpen = false; cardPage = 0; render();
  snprintf(m, sizeof m, "6 languages: %d IV/WGT texts on the stats card (want 0)%s; the four stat labels still print (%d of 24)", bad, why.c_str(), labels);
  ck(bad == 0 && labels == 24, m);
}

// ---------------------------------------------------------------------------
// r2 M1: the battle card's stat block sits centred on the disc and its four
// rows spread down to about y 360 (the IV column went, which left the old
// block 46 px left of centre over an empty lower half). Asked of the drawn
// frame: the text log for the labels and numbers, the pixels for the bars.
void uiCardStatRow(int i, int *x, int *y, int *w, int *h);
static const int CX = 233, CY = 233;
static void r2m1() {
  printf("== r2 M1: the battle card's stat block is centred and spread\n");
  char m[400]; int bad = 0; std::string why;
  const Lang was = gLang;
  for (int l = 0; l < LANG_COUNT; l++) {
    setLang((Lang)l);
    cardOpen = true; cardPage = 1;
    auto v = textFrame();
    const uint16_t *fb = gfx->buffer();
    StrId ids[4] = { S_STAT_ATK, S_STAT_DEF, S_STAT_SPE, S_STAT_VIT };
    for (int i = 0; i < 4; i++) {
      int x, y, w, h; uiCardStatRow(i, &x, &y, &w, &h);
      // the row's own text: the label at its left edge, the number ending at its right
      int lx = -1, ly = -1, nr = -1;
      for (auto &t : v) {
        if (t.s == T(ids[i]) && t.y >= y - 1 && t.y <= y + 1) { lx = t.x; ly = t.y; }
        if (!t.s.empty() && isdigit((unsigned char)t.s[0]) && t.size == 2 && t.y >= y - 1 && t.y <= y + 1)
          nr = t.x + (int)t.s.size() * 12 - 2;
      }
      // the bar: the drawn track's left and right ends on its middle line
      int by = y + h - 6, bl = -1, br = -1;
      // the one run through the disc's centre line (the chord's arc on the right is not the bar)
      const uint16_t bg = fb[(y - 4) * 466 + CX];          // the card's own cream, between rows
      if (fb[by * 466 + CX] != bg) {
        bl = br = CX;
        while (bl > 0 && fb[by * 466 + bl - 1] != bg) bl--;
        while (br < 465 && fb[by * 466 + br + 1] != bg) br++;
      }
      bool ok = lx >= 0 && nr >= 0 && bl >= 0;
      int textMid2 = lx + nr, barMid2 = bl + br;          // twice the centre
      ok = ok && abs(textMid2 - 2 * CX) <= 4 && abs(barMid2 - 2 * CX) <= 4;
      ok = ok && abs(lx - bl) <= 1 && abs(nr - br) <= 2;   // label over the bar's start, number over its end
      // inside the art disc (r 229) at the bar's far corners
      double rr = hypot(br - CX, by + 6 - CY);
      ok = ok && rr <= 229;
      if (!ok) { bad++; char b[160]; snprintf(b, sizeof b, " [L%d r%d label %d,%d num-end %d bar %d..%d r%.0f]", l, i, lx, ly, nr, bl, br, rr); why += b; }
      if (i == 3 && l == 0) {
        // the block spreads down: the last bar ends near y 360, not at y 238
        int bottom = y + h;
        snprintf(m, sizeof m, "the last row's bar ends at y %d (want 340..372, was 237)", bottom);
        ck(bottom >= 340 && bottom <= 372, m);
      }
    }
  }
  setLang(was); cardOpen = false; cardPage = 0; render();
  snprintf(m, sizeof m, "6 languages x 4 rows: label, bar and number centred on x %d (+-2) and inside r 229: %d bad%s", CX, bad, why.c_str());
  ck(bad == 0, m);
}

// ---------------------------------------------------------------------------
// r2 M2: the dex COUNT is a Poke Ball glyph and "n/N" on the menu button, the
// ME card and the egg -- never "DEX n/N", which is how the bar names a page.
// Asked of the drawn frames: the text log for the words, the pixels for the ball.
extern bool menuOpen, playerOpen; extern uint8_t playerPage;
int uiDexCountW();
// The egg makes the global pet an egg, so main() runs that place last of all.
static void r2m2(int from, int to) {
  printf("== r2 M2: the dex count is a ball and n/N, never the page's 'DEX n/N' (places %d..%d)\n", from, to);
  char m[400];
  const Lang was = gLang;
  const uint16_t RED = (uint16_t)((((0xE8) >> 3) << 11) | (((0x40) >> 2) << 5) | ((0x38) >> 3));
  for (int place = from; place <= to; place++) {
    if (place == 2) { for (int d = 1; d <= 40; d++) pet.dbgHatchAs(d, false); pet.newEgg(); }
    char cnt[24]; snprintf(cnt, sizeof cnt, "%u/%u", (unsigned)pet.caughtCount(), (unsigned)DEX_COUNT);
    int wordy = 0, seen = 0, balls = 0; std::string why;
    for (int l = 0; l < LANG_COUNT; l++) {
      setLang((Lang)l);
      menuOpen = (place == 0); playerOpen = (place == 1); playerPage = 0;
      auto v = textFrame();
      const uint16_t *fb = gfx->buffer();
      char page[48]; snprintf(page, sizeof page, "%s %s", T(S_TAB_DEX), cnt);
      for (auto &t : v) {
        if (t.s == page || t.s.find(std::string(T(S_TAB_DEX)) + " " + cnt) != std::string::npos) { wordy++; why += " [" + std::to_string(l) + "] '" + t.s + "'"; }
        if (t.s == cnt) {
          seen++;
          // the ball sits just left of the number: red top half, on the text's row
          int red = 0;
          for (int yy = t.y - 4; yy < t.y + 8; yy++) for (int xx = t.x - 30; xx < t.x; xx++)
            if (xx >= 0 && yy >= 0 && fb[yy * 466 + xx] == RED) red++;
          if (red >= 40) balls++; else { char b[64]; snprintf(b, sizeof b, " [L%d red %d at %d,%d]", l, red, t.x, t.y); why += b; }
        }
      }
    }
    menuOpen = playerOpen = false;
    setLang(was); render();
    static const char *NAMES[3] = { "the menu button", "the ME card", "the egg" };
    snprintf(m, sizeof m, "%s, 6 languages: the count '%s' prints %d times (want 6), each after a ball %d, and 'DEX n/N' %d times (want 0)%s",
             NAMES[place], cnt, seen, balls, wordy, why.c_str());
    ck(seen == LANG_COUNT && balls == LANG_COUNT && wordy == 0, m);
  }
}

// ---------------------------------------------------------------------------
// 7: a rematch win is not a badge day. Only a first-time badge puts the badge
// on the ground at home (and keeps the visitors away for the day). Driven
// through a real fight: the move tap, btlResolve's ending, lifeOnBattleEnd.
void startTrainerBattle(uint8_t idx, bool hard); void battleTap(int16_t x, int16_t y);
void btlCellRect(int i, int *x, int *y, int *w, int *h);
extern Combatant btlYou, btlFoe; extern bool btlOver, btlWon, btlNewBadge, battleOpen;
extern uint8_t btlMenu, btlMsgCount, btlFoeAt, gymRegion; extern uint32_t btlWinUntil;
extern LifeDay gLifeDay; bool lifeVictoryToday(); void rtcSetEpoch(uint32_t e);
static uint32_t gStepMs = 0;   // what one emuClockStep(2000) moved millis() inside winLeader0
static bool winLeader0() {
  // r2: the clock steps below only move a frozen clock (emuClockStep is a
  // no-op otherwise), so freeze it here; unfrozen, the waits were wall time
  emuFreezeClock(true);
  { uint32_t t0 = millis(); emuClockStep(2000); gStepMs = millis() - t0; }
  startTrainerBattle(0, false);
  if (getenv("Q_DBG")) printf("     dbg: open %d egg %d cer %d squad? menu %u msgs %u\n", battleOpen, pet.isEgg(), (int)pet.ceremony, btlMenu, btlMsgCount);
  if (!battleOpen) return false;
  const Trainer &tr = TRAINER_SETS[gymRegion % GYM_REGIONS].list[0];
  for (int round = 0; round < 12 && !btlOver; round++) {
    // the leader's last creature on 1 HP, ours out of reach
    btlFoeAt = tr.count - 1; btlFoe.hp = 1; btlYou.hp = btlYou.maxHp;
    while (btlMsgCount) { emuClockStep(2000); battleTap(233, 233); }
    emuClockStep(2000);
    btlMenu = 1;
    int x, y, w, h; btlCellRect(0, &x, &y, &w, &h);
    battleTap((int16_t)(x + w / 2), (int16_t)(y + h / 2));
    if (getenv("Q_DBG")) printf("     dbg: round %d over %d won %d foeHp %u youHp %u msgs %u menu %u moves %02x%02x%02x%02x dex %d\n", round, btlOver, btlWon, btlFoe.hp, btlYou.hp, btlMsgCount, btlMenu, btlYou.moves[0], btlYou.moves[1], btlYou.moves[2], btlYou.moves[3], (int)btlYou.dex);
  }
  bool won = btlOver && btlWon;
  for (int k = 0; k < 40 && battleOpen; k++) { emuClockStep(2000); battleTap(233, 233); }
  battleOpen = false; gymOpen = false; btlWinUntil = 0;
  emuFreezeClock(false);
  return won;
}

// ---------------------------------------------------------------------------
// r2 guard: btlDoSwap() moved btlFoeAt on and indexed t.team with no bound of
// its own. A swap that lands with the foe already on the trainer's last slot
// (or the team array's last) must end, not read past the team. Driven through
// the real tap that delivers a due swap.
extern int8_t btlSwapWho; bool btlSwapHasNext(int8_t who);
static void r2guard() {
  printf("== r2 guard: a swap past the trainer's last creature ends there\n");
  char m[300];
  emuFreezeClock(true);
  if (pet.moveCount() == 0) pet.relearnFromLevel();
  gymRegion = 0;
  startTrainerBattle(0, false);
  if (!battleOpen) { ck(false, "the guard test could not open a gym battle"); emuFreezeClock(false); return; }
  const Trainer &tr = TRAINER_SETS[gymRegion % GYM_REGIONS].list[0];
  const uint8_t slots[2] = { (uint8_t)(tr.count - 1), (uint8_t)(TRAINER_TEAM_MAX - 1) };
  for (uint8_t at : slots) {
    while (btlMsgCount) { emuClockStep(2000); battleTap(233, 233); }
    btlFoeAt = at; btlFoe.hp = 0; btlOver = false;
    btlSwapWho = 1;                 // a swap is due ...
    btlMsgCount = 1;                // ... and lands on the tap that reads the last line
    emuClockStep(2000); battleTap(233, 233);
    snprintf(m, sizeof m, "foe on slot %u of %u (team max %d): after the swap tap btlFoeAt %u (want %u), swap due %d (want -1), has-next %d",
             at, tr.count, TRAINER_TEAM_MAX, btlFoeAt, at, btlSwapWho, btlSwapHasNext(1));
    ck(btlFoeAt == at && btlSwapWho == -1 && !btlSwapHasNext(1), m);
  }
  // and a real next creature still comes in
  while (btlMsgCount) { emuClockStep(2000); battleTap(233, 233); }
  if (tr.count >= 2) {
    btlFoeAt = 0; btlFoe.hp = 0; btlSwapWho = 1; btlMsgCount = 1;
    emuClockStep(2000); battleTap(233, 233);
    snprintf(m, sizeof m, "foe on slot 0 of %u: the swap sends slot 1 (btlFoeAt %u, foe dex %u, want %u)", tr.count, btlFoeAt, (unsigned)btlFoe.dex, (unsigned)tr.team[1].dex);
    ck(btlFoeAt == 1 && btlFoe.dex == tr.team[1].dex, m);
  }
  for (int k = 0; k < 40 && btlMsgCount; k++) { emuClockStep(2000); battleTap(233, 233); }
  battleOpen = false; gymOpen = false; btlWinUntil = 0; btlOver = false; btlSwapWho = -1;
  emuFreezeClock(false);
}
static void item7() {
  printf("== 7: a gym rematch is a plain win: no badge day, visitors still come\n");
  char m[300];
  const uint32_t DAY = 1764979200u + 14 * 3600;    // a known clock, 14:00
  rtcSetEpoch(DAY); pet.setClock(DAY);
  // awake at 14:00 (a victory day reads only while it is awake; a replayed save may be asleep)
  if (pet.sleeping) pet.toggleLight();
  pet.sleepAuto = SLEEP_NONE;
  while (pet.hasLearnOffer()) pet.declineLearn();
  // section 1 left the global pet as its fixture (moves zeroed in RAM; only
  // its reloads were repaired): give it its level's set, as a boot would
  if (pet.moveCount() == 0) pet.relearnFromLevel();
  gymRegion = 0;
  const bool had = pet.hasBadge(0, 0, false);
  // first win: a new badge, a badge day
  gLifeDay.wonDay = 0; gLifeDay.wonBadge = 0xFF;
  if (had) printf("     (BOULDER already held at the start; the first-win half runs after clearing it)\n");
  pet.badges &= (uint16_t)~1u;    // Kanto leader 0 not yet beaten, easy ladder
  bool w1 = winLeader0();
  snprintf(m, sizeof m, "first win over Brock: won %d, new badge %d, badge day shows leader %u (want 0), victory today %d",
           w1, btlNewBadge, gLifeDay.wonBadge, lifeVictoryToday());
  ck(w1 && btlNewBadge && gLifeDay.wonBadge == 0 && lifeVictoryToday(), m);
  snprintf(m, sizeof m, "the fight's clock steps take effect: one 2000 ms step moved millis() %u ms (want 2000)", (unsigned)gStepMs);
  ck(gStepMs == 2000, m);
  // a rematch the same day keeps that day's badge
  bool w2 = winLeader0();
  snprintf(m, sizeof m, "a rematch later the same day: won %d, new badge %d (want 0), the day's badge stays (%u, want 0)", w2, btlNewBadge, gLifeDay.wonBadge);
  ck(w2 && !btlNewBadge && gLifeDay.wonBadge == 0, m);
  // the next day: a rematch is a plain victory, no badge on the ground
  rtcSetEpoch(DAY + 86400); pet.setClock(DAY + 86400);
  if (pet.sleeping) pet.toggleLight();
  pet.sleepAuto = SLEEP_NONE;
  bool w3 = winLeader0();
  snprintf(m, sizeof m, "a rematch the next day: won %d, new badge %d (want 0), badge day %u (want 255: none), victory today %d (want 1)",
           w3, btlNewBadge, gLifeDay.wonBadge, lifeVictoryToday());
  ck(w3 && !btlNewBadge && gLifeDay.wonBadge == 0xFF && lifeVictoryToday(), m);
}

// ---------------------------------------------------------------------------
// 8: the medal page shows ONE total (the case's n/8), not a second lifetime one.
extern uint8_t playerPage;
static void item8() {
  printf("== 8: the medals show one total\n");
  char m[400];
  const uint16_t savedTot = pet.totalMedals;
  pet.totalMedals = 37;                     // a lifetime count unlike any n/8
  playerOpen = true; playerPage = GYM_REGIONS;   // the medals page
  auto v = textFrame();
  // the case itself is the one count (green cells = this creature's medals);
  // the "ME n/8" in the strip is the PAGE, not a medal count
  int names = 0, lifetime = 0; std::string all;
  char tf[40]; snprintf(tf, sizeof tf, T(S_MEDALS_TOTAL_FMT), 37u);
  for (auto &t : v) {
    all += " '" + t.s + "'";
    if (t.s.find("37") != std::string::npos || t.s == tf) lifetime++;
    for (int i = 0; i < MED_COUNT; i++) if (t.s == medalName(i)) names++;
  }
  snprintf(m, sizeof m, "medals page: %d lifetime-total texts (want 0, was \"%s\"), the case's %d medals all named (%d):%s", lifetime, tf, MED_COUNT, names, all.substr(0, 200).c_str());
  ck(lifetime == 0 && names == MED_COUNT, m);
  pet.totalMedals = savedTot; playerOpen = false; playerPage = 0; render();
}

// ---------------------------------------------------------------------------
// 10: a creature in your party or box is CAUGHT in the Pokedex -- in NVS, not
// only in RAM. BOXADD set the bit and left it to pendingSave, which flushes at
// the next dim, so EXPORT read back a box CHARIZARD with no dex entry (Bom,
// 2026-12-15 23:04). BOXADD and PARTY write at once, and the boot's absorb of
// the party and box (bootLoadSave) writes when it marked anything.
void bootLoadSave();
static bool nvsBit(const char *key, int dex) {
  uint8_t b[(DEX_COUNT + 7) / 8] = { 0 };
  Preferences p; p.begin("tamapoke", true); p.getBytes(key, b, sizeof b); p.end();
  return dex >= 1 && (b[(dex - 1) >> 3] >> ((dex - 1) & 7)) & 1;
}
static void clearDexBit(int dex) {
  uint8_t bit = (uint8_t)(1 << ((dex - 1) & 7));
  pet.dexCaught[(dex - 1) >> 3] &= (uint8_t)~bit; pet.dexSeen[(dex - 1) >> 3] &= (uint8_t)~bit;
  pet.dexReg[(dex - 1) >> 3] &= (uint8_t)~bit;
  pet.saveNow();
}
static void item10() {
  printf("== 10: party and box creatures are caught and seen, in NVS\n");
  char m[400];
  bootLoadSave();
  // (a) BOXADD: the bits reach NVS straight away (no dim, no other save)
  console({ "PARTY CLEAR" });
  for (auto &b : party.box) b = PartyMon(); party.boxSave();
  const int D = 6;
  if (pet.speciesId == D) { printf("     (live pet is dex 6; using its bits anyway)\n"); }
  clearDexBit(D);
  bool pre = nvsBit("dexcg", D) || nvsBit("dexsn", D);
  std::string o = console({ "BOXADD 6 90" });
  bool cg = nvsBit("dexcg", D), sn = nvsBit("dexsn", D);
  snprintf(m, sizeof m, "BOXADD 6 90 (%s): CHARIZARD caught in NVS %d, seen %d (bits clear before: %d), in RAM %d",
           o.find("added CHARIZARD") != std::string::npos ? "added" : "NOT ADDED", cg, sn, !pre, pet.isCaught(D));
  ck(!pre && cg && sn && pet.isCaught(D) && o.find("added CHARIZARD") != std::string::npos, m);
  // PARTY <dex> is the same kind of add
  clearDexBit(147);
  console({ "PARTY 147" });
  snprintf(m, sizeof m, "PARTY 147: DRATINI caught in NVS %d, seen %d", nvsBit("dexcg", 147), nvsBit("dexsn", 147));
  ck(nvsBit("dexcg", 147) && nvsBit("dexsn", 147), m);
  // (b) at boot: a box creature whose bit never reached NVS is marked and WRITTEN
  clearDexBit(D);                       // the board's state: CHARIZARD in the box, no bits
  bool before = nvsBit("dexcg", D);
  bootLoadSave();
  std::vector<uint8_t> e1 = exportNow();
  snprintf(m, sizeof m, "boot with a box CHARIZARD and no dex bit (NVS before %d): caught %d, seen %d in NVS after boot",
           before, nvsBit("dexcg", D), nvsBit("dexsn", D));
  ck(!before && nvsBit("dexcg", D) && nvsBit("dexsn", D), m);
  bootLoadSave();
  std::vector<uint8_t> e2 = exportNow();
  snprintf(m, sizeof m, "a second boot changes nothing (%s)", e1 == e2 ? "export identical" : "CHANGED");
  ck(e1 == e2, m);
  // (c) a real save (TP_BOMSAVE2, Bom's after BOXADD): every party and box species caught and seen
  if (const char *bp = getenv("TP_BOMSAVE2")) {
    std::vector<uint8_t> raw = readBackup(bp);
    bool imp = !raw.empty() && saveImport(raw.data(), raw.size());
    Tlv b0 = parseSave(raw);
    { Pet c; c.begin();   // what the save itself says, before the boot's absorb
      std::string un;
      Party q; q.begin();
      for (auto &s2 : q.slots) if (s2.dex && !c.isCaught(s2.dex)) un += std::string(" ") + DEX_TBL[s2.dex].name;
      for (auto &s2 : q.box) if (s2.dex && !c.isCaught(s2.dex)) un += std::string(" ") + DEX_TBL[s2.dex].name;
      printf("     as loaded (before the absorb): CHARIZARD caught %d seen %d raised %d; owned but not caught:%s\n",
             c.isCaught(6), c.isSeen(6), c.isRegistered(6), un.empty() ? " none" : un.c_str()); }
    bootLoadSave();
    std::vector<uint8_t> x1 = exportNow(); Tlv a0 = parseSave(x1);
    int owned = 0, miss = 0, newly = 0; std::string names;
    std::set<int> dexes;
    for (auto &s2 : party.slots) if (s2.dex) dexes.insert(s2.dex);
    for (auto &s2 : party.box) if (s2.dex) dexes.insert(s2.dex);
    for (int d : dexes) {
      owned++;
      bool wasCg = b0["dexcg"].size() > (size_t)((d - 1) >> 3) && ((b0["dexcg"][(d - 1) >> 3] >> ((d - 1) & 7)) & 1);
      if (!nvsBit("dexcg", d) || !nvsBit("dexsn", d)) miss++;
      if (!wasCg) { newly++; names += std::string(" ") + DEX_TBL[d].name; }
    }
    std::string diff;
    for (auto &kv : b0) if (!a0.count(kv.first) || a0[kv.first] != kv.second) diff += " " + kv.first;
    printf("     keys that differ after the boot:%s\n", diff.c_str());
    // dexsn/dexcg may only GAIN bits
    bool onlyGain = true;
    for (const char *k : { "dexsn", "dexcg" }) {
      auto &x = b0[k], &y = a0[k];
      if (x.size() != y.size()) { onlyGain = false; continue; }
      for (size_t i = 0; i < x.size(); i++) if ((x[i] & y[i]) != x[i]) onlyGain = false;
    }
    bool rest = a0["bag"] == b0["bag"] && a0["tnam"] == b0["tnam"] && a0["avtr"] == b0["avtr"] && a0["box"] == b0["box"] &&
                a0["dexreg"] == b0["dexreg"];
    snprintf(m, sizeof m, "[%s] imports (%d); %d owned species all caught+seen in NVS (%d missing); newly marked:%s; dex bits only gained %d; box, bag, name, avatar, raised bits unchanged %d",
             bp, imp, owned, miss, newly ? names.c_str() : " none", onlyGain, rest);
    ck(imp && miss == 0 && onlyGain && rest, m);
    bootLoadSave();
    std::vector<uint8_t> x2 = exportNow();
    snprintf(m, sizeof m, "a second boot of that save changes nothing (%s)", x1 == x2 ? "export identical" : "CHANGED");
    ck(x1 == x2, m);
  }
}

int main() {
  setenv("TP_TEXTLOG", TLOG, 1);
  setvbuf(stdout, nullptr, _IONBF, 0);
  setup();
  for (int i = 0; i < 4; i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);
  item1();
  item2();
  item4();
  item5();
  item6();
  r2m1();
  r2m2(0, 1);
  item7();
  r2guard();
  item8();
  item1g();
  item10();   // after item1g; it reboots the globals from NVS
  r2m2(2, 2); // the egg: last, it turns the live pet into an egg
  // (item1g runs late: its scratch Pet saves over the global one's checkpoints)
  printf(fails ? "v13q_test: %d FAILED\n" : "v13q_test: all passed\n", fails);
  return fails ? 1 : 0;
}
