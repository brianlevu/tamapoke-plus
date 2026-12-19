// v13s: every creature knows at least one move (2026-12-16).
//
// v13q's load repair (repairEmptyMoves / the live-pet repair in Pet::begin)
// hands a creature that knows nothing its level's set from defaultMovesFor().
// On Denis's board the live PYUKUMUKU (dex 771, Lv.3, mvlv 3) kept mvs 00000000
// through several boots on v13q: in this table PYUKUMUKU learns only SCREECH
// (a TM, gated to Lv.40) and RECOVER (Lv.37), so its level set was EMPTY and
// the repair wrote nothing. Not the dex range, not the live-pet gate, not the
// key: the answer itself was empty. defaultMovesFor() now has a floor
// (the species' first-unlocking attack, else TACKLE), and hatch() asks it too.
//
// Every check drives the firmware's own paths (defaultMovesFor, Pet::begin,
// Party::begin, hatch, saveImport/saveExport), never a copy of the rule.
//
// Real saves (children's saves: never committed) replay when present:
//   TP_DENISSAVE  default <repo>/../backups/2026-12-16-2100-fwv3.45-denis-postverify.txt
//   TP_BOMSAVE3   default <repo>/../backups/2026-12-16-0701-fwv3.40.txt
// Missing files print SKIPPED; set the env vars to force a path.
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "party.h"
#include "dex.h"
#include "moves.h"
#include "save.h"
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
int FakeSerial::available() { return 0; }
String FakeSerial::readStringUntil(char) { return String(""); }
void FakeESP::restart() { emuRunShutdownHandlers(); }

void setup(); void render(); void loop();
extern Pet pet; extern Party party;

static int fails = 0;
static void ck(bool c, const char *m) { printf("  %s  %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }

static std::string hexMoves(const uint8_t *m) { char b[16]; snprintf(b, sizeof b, "%02x%02x%02x%02x", m[0], m[1], m[2], m[3]); return b; }
static int countMoves(const uint8_t *m) { int n = 0; for (int i = 0; i < MOVE_SLOTS; i++) if (m[i]) n++; return n; }
static bool sameMoves(const uint8_t *a, const uint8_t *b) { return !memcmp(a, b, MOVE_SLOTS); }
static const char *mvName(uint8_t mv) { return mv && mv < MOVE_COUNT ? MOVE_TBL[mv].name : "-"; }

typedef std::map<std::string, std::vector<uint8_t>> Tlv;
static Tlv parseSave(const std::vector<uint8_t> &b) {
  Tlv d;
  if (b.size() < SAVE_HDR + 2) return d;
  size_t at = SAVE_HDR; unsigned cnt = b[5] | (b[6] << 8);
  for (unsigned i = 0; i < cnt && at < b.size(); i++) {
    unsigned kl = b[at++]; std::string k((const char *)&b[at], kl); at += kl;
    at++;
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
static std::vector<uint8_t> readBackup(const std::string &path) {
  std::vector<uint8_t> b; FILE *f = fopen(path.c_str(), "r"); if (!f) return b;
  char line[512]; std::string hex;
  while (fgets(line, sizeof line, f)) {
    if (strncmp(line, "IMPORT", 6)) continue;
    for (char *p = line + 6; *p; p++) if (isxdigit((unsigned char)*p)) hex += *p;
  }
  fclose(f);
  for (size_t i = 0; i + 1 < hex.size(); i += 2) b.push_back((uint8_t)strtol(hex.substr(i, 2).c_str(), nullptr, 16));
  return b;
}
// <repo>/../backups/<name>, from this file's own path (tools/emu/tests/)
static std::string backupPath(const char *env, const char *name) {
  if (const char *e = getenv(env)) return e;
  std::string p = __FILE__;
  for (int i = 0; i < 4; i++) { size_t s = p.rfind('/'); if (s == std::string::npos) return name; p.erase(s); }
  return p + "/../backups/" + name;
}

// ---------------------------------------------------------------------------
// 1: the census. Every species, at every level, has at least one move.
static void census() {
  printf("== 1: census: every species knows >= 1 move at every level\n");
  char m[400];
  int empty1 = 0, emptyAny = 0, floorHits = 0, tackle = 0;
  std::string e1, ft;
  for (int d = 1; d <= DEX_COUNT; d++) {
    uint8_t t[MOVE_SLOTS];
    defaultMovesFor(d, 1, t);
    if (!countMoves(t)) { empty1++; e1 += " " + std::to_string(d); }
    bool own1 = false;   // a level-up move at Lv.1: the normal answer, no floor
    for (uint8_t k = 0; k < learnCount(d); k++) if (learnLevel(d, k) == 1) own1 = true;
    if (!own1) { floorHits++; if (t[0] == MV_TACKLE) { tackle++; ft += " " + std::to_string(d); } }
    for (int l = 1; l <= MAX_LEVEL; l++) { defaultMovesFor(d, l, t); if (!countMoves(t)) { emptyAny++; break; } }
  }
  snprintf(m, sizeof m, "all %d species know >= 1 move at Lv.1 (empty:%s)", DEX_COUNT, empty1 ? e1.c_str() : " none");
  ck(empty1 == 0, m);
  snprintf(m, sizeof m, "and at every level 1..%d (species with an empty level: %d)", MAX_LEVEL, emptyAny);
  ck(emptyAny == 0, m);
  printf("     species with no level-1 move of their own (the floor answers at Lv.1): %d; of those, TACKLE (no attack in the data) %d:%s\n",
         floorHits, tackle, ft.c_str());

  // The floor may fill ONLY an empty answer. Checked once across builds on
  // 2026-12-16 (every species x Lv.1-100, v13q f538650 vs v13s): the 2758 pairs
  // v13q left empty changed, and NONE of the 100,000 others. This hash pins that
  // table (FNV-1a over every set, dex then level). It is a regression lock, not
  // a rule: if moves.h or defaultMovesFor() changes ON PURPOSE, redo the
  // cross-build diff (only intended pairs move) and re-pin; never just re-pin.
  {
    uint32_t h = 0x811c9dc5u;
    for (int d = 1; d <= DEX_COUNT; d++) for (int l = 1; l <= MAX_LEVEL; l++) {
      uint8_t t[MOVE_SLOTS]; defaultMovesFor(d, l, t);
      for (int i = 0; i < MOVE_SLOTS; i++) { h ^= t[i]; h *= 0x01000193u; }
    }
    snprintf(m, sizeof m, "every default set (dex 1-%d x Lv.1-%d) hashes to 0x%08x (pinned 0xebfb814c: v13q's sets + the floor on its empty ones)",
             DEX_COUNT, MAX_LEVEL, h);
    ck(h == 0xebfb814cu, m);
  }

  // the floor's rule, pinned on the species that showed it
  uint8_t t[MOVE_SLOTS];
  defaultMovesFor(771, 3, t);
  snprintf(m, sizeof m, "PYUKUMUKU Lv.3 (learns only SCREECH TM and RECOVER Lv.37: no attack) knows %s = TACKLE only",
           hexMoves(t).c_str());
  ck(t[0] == MV_TACKLE && countMoves(t) == 1, m);
  defaultMovesFor(63, 1, t);
  // ABRA's attacks are all TMs (unlock together): the weakest, never DOUBLE-EDGE
  bool weakest = countMoves(t) == 1 && MOVE_TBL[t[0]].cat != MC_STATUS;
  if (weakest) {
    for (uint8_t i = 0; i < learnCount(63); i++) {
      const MoveEntry &e = MOVE_TBL[learnMove(63, i)];
      if (e.cat != MC_STATUS && e.power && e.power < MOVE_TBL[t[0]].power) weakest = false;
    }
  }
  snprintf(m, sizeof m, "ABRA Lv.1 (attacks are all TMs) opens with its weakest attack %s (power %u), one move",
           mvName(t[0]), (unsigned)MOVE_TBL[t[0]].power);
  ck(weakest, m);
  // a species with a real Lv.1 set is untouched by the floor: CHARMANDER's
  // Lv.1 set is exactly its own level-1 moves (SCRATCH, GROWL ...), not TACKLE
  defaultMovesFor(4, 1, t);
  bool own = countMoves(t) > 0;
  for (int i = 0; i < MOVE_SLOTS; i++) {
    if (!t[i]) continue;
    bool lv1 = false;
    for (uint8_t k = 0; k < learnCount(4); k++) if (learnMove(4, k) == t[i] && learnLevel(4, k) == 1) lv1 = true;
    if (!lv1) own = false;
  }
  snprintf(m, sizeof m, "CHARMANDER Lv.1 keeps its own level-1 set %s (%s %s), not the floor", hexMoves(t).c_str(), mvName(t[0]), mvName(t[1]));
  ck(own && t[0] != MV_TACKLE, m);
  // the floor reaches past the TM gate only when nothing else exists: SQUIRTLE Lv.1 holds no TM
  defaultMovesFor(7, 1, t);
  bool tm = false;
  for (int i = 0; i < MOVE_SLOTS; i++) for (uint8_t k = 0; k < learnCount(7); k++)
    if (t[i] && learnMove(7, k) == t[i] && learnLevel(7, k) == 0) tm = true;
  snprintf(m, sizeof m, "SQUIRTLE Lv.1 still holds no TM (%s)", hexMoves(t).c_str());
  ck(countMoves(t) > 0 && !tm, m);
}

// ---------------------------------------------------------------------------
// 2: Denis's shape, synthetic (always runs): a saved PYUKUMUKU Lv.3, mvlv 3,
//    mvs 00000000. The load repair hands it its set AND writes it to NVS.
static void denisShape() {
  printf("== 2: the live PYUKUMUKU Lv.3 with mvs 00000000 and mvlv 3 (Denis's board)\n");
  char m[400];
  pet.dbgHatchAs(771, false);
  pet.ageMinutes = 2UL * MINUTES_PER_LEVEL + 17;
  for (int i = 0; i < MOVE_SLOTS; i++) pet.moves[i] = 0;
  pet.lastLearnLevel = 3;
  pet.saveNow();
  uint8_t want[MOVE_SLOTS]; defaultMovesFor(771, 3, want);
  Pet c; c.begin();
  snprintf(m, sizeof m, "loads as PYUKUMUKU Lv.%u knowing %s (want %s), mvlv %u, a save pending %d",
           c.level(), hexMoves(c.moves).c_str(), hexMoves(want).c_str(), c.lastLearnLevel, (int)c.savePending());
  ck(c.speciesId == 771 && c.level() == 3 && c.moveCount() > 0 && sameMoves(c.moves, want) &&
     c.lastLearnLevel == 3 && c.savePending(), m);
  c.saveNow();
  // the mvs key as NVS holds it (a reload would repair again in RAM and hide a missing write)
  uint8_t raw[MOVE_SLOTS] = { 0 };
  { Preferences p; p.begin("tamapoke", true); p.getBytes("mvs", raw, sizeof raw); p.end(); }
  std::vector<uint8_t> e1 = exportNow();
  Pet d; d.begin();
  std::vector<uint8_t> e2 = exportNow();
  snprintf(m, sizeof m, "NVS mvs is %s after the save; the next load knows %s and writes nothing (export %s)",
           hexMoves(raw).c_str(), hexMoves(d.moves).c_str(), e1 == e2 ? "identical" : "CHANGED");
  ck(sameMoves(raw, want) && sameMoves(d.moves, want) && !d.savePending() && e1 == e2, m);

  // a party/box record of the same shape
  PartyMon r; r.dex = 771; r.level = 3; r.stateVersion = 1; r.lastLearnLevel = 3;
  bool ch = repairEmptyMoves(r);
  snprintf(m, sizeof m, "an empty PYUKUMUKU Lv.3 party record is repaired (%d) to %s", (int)ch, hexMoves(r.moves).c_str());
  ck(ch && sameMoves(r.moves, want), m);
}

// 3: the cause upstream of the load: a hatch of such a species
static void hatchShape() {
  printf("== 3: a PYUKUMUKU / ABRA hatches knowing a move (not empty until a reboot)\n");
  char m[300];
  const int16_t sp[] = { 771, 63, 132 };
  for (int16_t d : sp) {
    pet.dbgHatchAs(d, false);
    uint8_t want[MOVE_SLOTS]; defaultMovesFor(d, pet.level(), want);
    snprintf(m, sizeof m, "%s hatches at Lv.%u knowing %s (want %s)", DEX_TBL[d].name, pet.level(),
             hexMoves(pet.moves).c_str(), hexMoves(want).c_str());
    ck(pet.speciesId == d && pet.moveCount() > 0 && sameMoves(pet.moves, want), m);
  }
  // a species with a real level-1 set hatches as before (checkLearnGates, not the floor)
  pet.dbgHatchAs(1, false);
  bool own = true;
  for (int i = 0; i < MOVE_SLOTS; i++) {
    if (!pet.moves[i]) continue;
    bool lv1 = false;
    for (uint8_t k = 0; k < learnCount(1); k++) if (learnMove(1, k) == pet.moves[i] && learnLevel(1, k) == 1) lv1 = true;
    if (!lv1) own = false;
  }
  snprintf(m, sizeof m, "BULBASAUR hatches with only its own level-1 moves %s", hexMoves(pet.moves).c_str());
  ck(pet.moveCount() > 0 && own, m);
}

// ---------------------------------------------------------------------------
// 4: a real save: import, boot, save, diff. The only bytes allowed to move are
//    the moves of a creature that knew none (the live mvs + the pet checkpoint,
//    party/box bytes 26..29 of such a record), plus the checkpoint's own
//    generation/clock/CRC.
static void replay(const char *env, const char *file, const char *label, int16_t wantLive) {
  char m[600];
  std::string bp = backupPath(env, file);
  std::vector<uint8_t> raw = readBackup(bp);
  if (raw.empty()) { printf("     SKIPPED %s replay: no backup at %s (set %s)\n", label, bp.c_str(), env); return; }
  printf("== 4: %s's save (%s)\n", label, bp.c_str());
  bool imp = saveImport(raw.data(), raw.size());
  Tlv before = parseSave(raw);
  Pet c; c.begin();
  Party q; q.begin();
  uint8_t want[MOVE_SLOTS];
  if (countMoves(before["mvs"].data())) memcpy(want, before["mvs"].data(), MOVE_SLOTS);
  else defaultMovesFor(c.speciesId, c.level(), want);
  snprintf(m, sizeof m, "[%s] imports (%d); the live %s Lv.%u had mvs %s and now knows %s (want %s), mvlv %u",
           label, (int)imp, c.speciesId > 0 ? DEX_TBL[c.speciesId].name : "?", c.level(),
           hexMoves(before["mvs"].data()).c_str(), hexMoves(c.moves).c_str(), hexMoves(want).c_str(), c.lastLearnLevel);
  ck(imp && (wantLive == 0 || c.speciesId == wantLive) && c.moveCount() > 0 && sameMoves(c.moves, want), m);
  c.saveNow();
  std::vector<uint8_t> e1 = exportNow();
  Tlv after = parseSave(e1);
  std::string diff;
  for (auto &kv : before) if (!after.count(kv.first) || after[kv.first] != kv.second) diff += " " + kv.first;
  for (auto &kv : after) if (!before.count(kv.first)) diff += " +" + kv.first;
  int repaired = 0, empties = 0;
  auto blobOk = [&](const char *key, const char *lab) {
    const std::vector<uint8_t> &a = before[key], &b = after[key];
    if (a.size() != b.size()) { printf("     %s: size %zu -> %zu\n", lab, a.size(), b.size()); return false; }
    bool ok = true;
    for (size_t r = 0; r + sizeof(PartyMon) <= a.size(); r += sizeof(PartyMon)) {
      PartyMon pa, pb; memcpy(&pa, &a[r], sizeof pa); memcpy(&pb, &b[r], sizeof pb);
      if (!pa.empty() && !countMoves(pa.moves)) empties++;
      if (!pb.empty() && !countMoves(pb.moves)) { printf("     %s slot %zu still knows nothing\n", lab, r / sizeof(PartyMon)); ok = false; }
      if (!memcmp(&pa, &pb, sizeof pa)) continue;
      PartyMon pm = pb; memcpy(pm.moves, pa.moves, MOVE_SLOTS);
      uint8_t w[MOVE_SLOTS]; defaultMovesFor(pa.dex, (uint8_t)(pa.level > MAX_LEVEL ? MAX_LEVEL : pa.level), w);
      bool fine = !memcmp(&pm, &pa, sizeof pa) && !countMoves(pa.moves) && sameMoves(pb.moves, w);
      printf("     %s slot %zu %s Lv.%u: moves %s -> %s (bytes %zu..%zu of the blob) %s\n", lab, r / sizeof(PartyMon),
             pa.dex > 0 && pa.dex <= DEX_COUNT ? DEX_TBL[pa.dex].name : "?", (unsigned)pa.level,
             hexMoves(pa.moves).c_str(), hexMoves(pb.moves).c_str(), r + 26, r + 29, fine ? "(the repair)" : "NOT ALLOWED");
      if (fine) repaired++; else ok = false;
    }
    return ok;
  };
  bool pOk = blobOk("party", "party"), bOk = blobOk("box", "box");
  bool rest = pOk && bOk && after["bag"] == before["bag"] && after["tnam"] == before["tnam"] && after["avtr"] == before["avtr"];
  printf("     keys that differ after the boot + save:%s\n", diff.c_str());
  // (informational, for the verifier's save-diff allowance) which bytes of the
  // checkpoints moved; checkpoint B is compared against the newer of A/B before
  for (const char *k : { "petA", "petB", "plyA", "plyB" }) {
    if (!before.count(k) || !after.count(k) || before[k] == after[k]) continue;
    std::string offs; const std::vector<uint8_t> &a = before[k], &b = after[k];
    for (size_t i = 0; i < a.size() && i < b.size(); i++) if (a[i] != b[i]) offs += " " + std::to_string(i);
    printf("     %s bytes that moved (size %zu -> %zu):%s\n", k, a.size(), b.size(), offs.c_str());
  }
  snprintf(m, sizeof m, "[%s] party/box: %d empty record(s), %d repaired, nothing else moved; bag, trainer name, avatar identical (%d); mvs now %s",
           label, empties, repaired, (int)rest, hexMoves(after["mvs"].data()).c_str());
  ck(rest && repaired == empties && sameMoves(after["mvs"].data(), want), m);
  Pet d; d.begin(); Party r; r.begin();
  std::vector<uint8_t> e2 = exportNow();
  snprintf(m, sizeof m, "[%s] a second boot of the repaired save changes nothing (%s)", label, e1 == e2 ? "export identical" : "CHANGED");
  ck(e1 == e2 && !d.savePending(), m);
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setup();
  for (int i = 0; i < 4; i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);
  census();
  denisShape();
  hatchShape();
  replay("TP_DENISSAVE", "2026-12-16-2100-fwv3.45-denis-postverify.txt", "Denis", 771);
  replay("TP_BOMSAVE3", "2026-12-16-0701-fwv3.40.txt", "Bom", 0);
  printf(fails ? "v13s_test: %d FAILED\n" : "v13s_test: all passed\n", fails);
  return fails ? 1 : 0;
}
