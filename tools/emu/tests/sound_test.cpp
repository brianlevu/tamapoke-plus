// Every tap on every screen makes exactly one sound.
//
// The owner's report: "in fighting some button has sounds some don't", then
// "check the whole app, not just battle". The handlers used to call sfxPlay()
// themselves, so whether a control made a sound depended on whether whoever
// wrote that branch remembered. Now they vote through one gate (uiOk / uiDeny /
// uiSfx in TamaPoke.ino) and the gesture plays one sound when it ends.
//
// This test does not keep a list of buttons -- a test that keeps its own copy
// of a LAYOUT is § "A test that proves the transcription" in CLAUDE.md. It asks
// the emulator to ENUMERATE them: `tamapoke-emu --tapaudit <screen>` sets the
// screen up exactly as `--shot` does, freezes the clock, and taps a 14 px grid
// over the whole glass, plus the four swipes and both rim directions, each in
// a forked copy so every gesture starts from the same state. For each it
// reports how many sounds played and whether the frame changed.
//
// A HIT AREA is the set of grid points whose tap leads to the same new frame.
// The rules, per hit area and per gesture:
//   * a gesture never plays more than one sound;
//   * a tap that changes the screen plays exactly one sound;
//   * a tap that changes nothing is silent, or plays the DENY sound (a greyed
//     control) -- never a plain tap sound for nothing;
//   * a swipe or rim step that changes something plays the soft SWIPE tick;
//   * a swipe that changes nothing plays the soft NOPE (v11: it was read, it
//     just goes nowhere -- silence read as "my swipe did not register"), and
//     a rim step that changes nothing is silent (a drag is many steps).
//
// It prints a per-screen table, and with TP_SOUND_TABLE=<path> writes it as
// TSV for the report.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#ifndef EMU_BIN
#error "EMU_BIN must name the built emulator (run.sh passes it)"
#endif

static int bad = 0;
static void ck(bool ok, const std::string &w) { printf("%s  %s\n", ok ? "PASS" : "FAIL", w.c_str()); if (!ok) bad++; }

// the ids, as audio.h numbers them; the emulator prints numbers
enum { S_TAP = 0, S_DENY = 7, S_SWIPE = 16, S_NOPE = 17 };
static const char *sfxName(int id) {
  static const char *N[] = {"TAP","EAT","PLAY","HEART","HATCH","EVOLVE","MEDAL","DENY","BYE","LEVEL",
                            "HIT","BEAM","STATUS","SUPER","FAINT","VICTORY","SWIPE","NOPE"};
  return (id >= 0 && id <= 17) ? N[id] : "?";
}

// Every screen in the app, set up the way --shot sets it up. One row per
// distinct place a finger can be: the coordinator's list, screen by screen.
struct Screen { const char *name, *args; };
static const Screen SCREENS[] = {
  {"main",          "x_settle --dex 6 --lvl 30"},
  {"main_ello",     "x_settle --dex 1026"},
  {"evolve_ready",  "x_settle --dex 1026 --console LVL 16;MISS 0;TR 60 60 60"},
  {"evolve_dialog", "evochoice --dex 1026 --console LVL 16;MISS 0;TR 60 60 60"},
  {"feed_tray",     "x_feedmenu --dex 6 --lvl 30"},
  {"egg",           "egg --dex 6 --lvl 30"},
  {"release_confirm","x_release --dex 6 --lvl 30"},
  {"menu",          "menu --dex 6 --lvl 30"},
  {"card_profile",  "profile --dex 6 --lvl 30"},
  {"card_battle",   "battle --dex 6 --lvl 30"},
  {"card_moves",    "moves --dex 6 --lvl 30"},
  {"player_medals", "medals --dex 6 --lvl 30"},
  {"card_progress", "progress --dex 6 --lvl 30"},
  {"movepick",      "movepick --dex 6 --lvl 30"},
  {"learn",         "learn --dex 6 --lvl 30"},
  {"train",         "train --dex 6 --lvl 30"},
  {"bag",           "x_bag --dex 6 --lvl 30"},
  {"settings",      "clock --dex 6 --lvl 30"},
  {"keyboard",      "keyboard --dex 6 --lvl 30"},
  {"pokedex_pick",  "dexpick --dex 6 --lvl 30"},
  {"pokedex",       "gallery --dex 6 --lvl 30"},
  {"pokedex_detail","dexellodetail --dex 6 --lvl 30"},
  {"party",         "party --dex 6 --lvl 30"},
  {"party_full",    "partyfull --dex 6 --lvl 30"},
  {"party_sheet",   "pmon --dex 6 --lvl 30"},
  {"box",           "box --dex 6 --lvl 30"},
  {"player",        "player --dex 6 --lvl 30"},
  {"avatar_pick",   "avpick --dex 6 --lvl 30"},
  {"player_p2",     "player2 --dex 6 --lvl 30"},
  {"explore",       "explore --dex 6 --lvl 30"},
  {"mart",          "mart --dex 6 --lvl 30"},
  {"mart_confirm",  "martconfirm --dex 6 --lvl 30"},
  {"gym_regions",   "gympick --dex 6 --lvl 30"},
  {"gyms",          "gyms --dex 6 --lvl 30"},
  {"gyms_hard",     "gymshard --dex 6 --lvl 30"},
  {"pick_cards",    "pick --dex 6 --lvl 30"},
  {"battle_menu",   "btlmenu --dex 6 --lvl 30"},
  {"battle_moves",  "btlmoves --dex 6 --lvl 30"},
  {"battle_switch", "btlswitch --dex 6 --lvl 30"},
  {"battle_bag",    "btlbag --dex 6 --lvl 30"},
  {"battle_wild",   "wild --dex 6 --lvl 30"},
  {"battle_message","btlmsg --dex 6 --lvl 30"},
  {"battle_won",    "win --dex 6 --lvl 30"},
  {"lan",           "lan --dex 6 --lvl 30"},
  {"lan_pick",      "lanpick --dex 6 --lvl 30"},
  {"lan_ready",     "lanready --dex 6 --lvl 30"},
  {"lan_lost",      "lanlost --dex 6 --lvl 30"},
  {"lan_done",      "landone --dex 6 --lvl 30"},
  {"lan_battle",    "lanbattle --dex 6 --lvl 30"},
  {"region_pick",   "region"},
  {"starter_pick",  "starter"},
  {"game_ball",     "x_game --dex 6 --lvl 30"},
  {"game_speed",    "speed --dex 6 --lvl 30"},
};

struct G { char kind; int x, y, n, s1, s2; bool changed; unsigned long long h; bool hint; };

int main() {
  const char *tsvPath = getenv("TP_SOUND_TABLE");
  FILE *tsv = tsvPath ? fopen(tsvPath, "w") : nullptr;
  if (tsv) fprintf(tsv, "screen\thit_areas\tsilent_areas\tdouble_areas\ttap_for_nothing\tswipes_changed\tswipes_silent\tswipes_double\tsounds\n");
  int totalAreas = 0, totalSilent = 0, totalDouble = 0, totalNope = 0;
  for (const Screen &sc : SCREENS) {
    char cmd[1024];
    snprintf(cmd, sizeof cmd, "SDL_VIDEODRIVER=dummy '%s' --save sound_test.nvs --wipe --tapaudit %s 2>/dev/null",
             EMU_BIN, sc.args);
    // --console takes one argument with spaces in it: quote what follows it
    std::string c(cmd);
    size_t k = c.find("--console ");
    if (k != std::string::npos) {
      size_t a = k + 10, e = c.find(" 2>/dev/null");
      c = c.substr(0, a) + "'" + c.substr(a, e - a) + "'" + c.substr(e);
    }
    FILE *p = popen(c.c_str(), "r");
    if (!p) { ck(false, std::string(sc.name) + ": could not run the emulator"); continue; }
    std::vector<G> gs;
    char line[256];
    bool stable = true, ok = false;
    while (fgets(line, sizeof line, p)) {
      G g;
      int ch = 0, hint = 0;
      int got = sscanf(line, "G %c %d %d %d %d %d %d %llx %d", &g.kind, &g.x, &g.y, &g.n, &g.s1, &g.s2, &ch, &g.h, &hint);
      if (got >= 8) {
        g.changed = ch != 0; g.hint = got == 9 && hint; gs.push_back(g);
      } else if (!strncmp(line, "UNSTABLE", 8)) stable = false;
      else if (!strncmp(line, "AUDIT DONE", 10)) ok = true;
    }
    pclose(p);
    if (!ok || gs.empty()) { ck(false, std::string(sc.name) + ": the audit did not run"); continue; }
    if (!stable) printf("      %s: the frame is not stable with the clock frozen\n", sc.name);

    // group taps into hit areas by the frame they lead to
    std::map<unsigned long long, std::vector<const G *>> areas;
    int tapForNothing = 0, overDouble = 0;
    for (const G &g : gs) {
      if (g.n > 1) overDouble++;
      if (g.kind != 'T') continue;
      if (g.changed) areas[g.h].push_back(&g);
      else if (g.n == 1 && g.s1 != S_DENY) tapForNothing++;
    }
    int silentAreas = 0, doubleAreas = 0;
    std::set<int> sounds;
    for (auto &a : areas) {
      bool silent = false, dbl = false;
      for (const G *g : a.second) { if (g->n == 0) silent = true; if (g->n > 1) dbl = true; if (g->n) sounds.insert(g->s1); }
      if (silent) { silentAreas++; printf("      %s: SILENT hit area around (%d,%d), %zu points\n", sc.name, a.second[0]->x, a.second[0]->y, a.second.size()); }
      if (dbl) { doubleAreas++; printf("      %s: hit area around (%d,%d) plays %d sounds\n", sc.name, a.second[0]->x, a.second[0]->y, a.second[0]->n); }
    }
    int swChanged = 0, swSilent = 0, swDouble = 0, swWrong = 0, swNope = 0, swHint = 0;
    for (const G &g : gs) {
      if (g.kind == 'T') continue;
      if (g.n > 1) swDouble++;
      // a swipe that did something ticks, or plays the richer cue it started
      // (swiping out of a minigame banks its score: MEDAL)
      bool rim = g.kind == '+' || g.kind == '-';
      // A refused back (v11) answers with NOPE AND the "Finish here first"
      // hint -- and must change nothing else.
      if (g.hint) {
        swHint++;
        if (g.changed || g.n != 1 || g.s1 != S_NOPE) swWrong++;
        else swNope++;
        if (g.n) sounds.insert(g.s1);
        continue;
      }
      if (g.changed) {
        swChanged++;
        if (g.n == 0) swSilent++;
        else if (g.s1 == S_TAP || g.s1 == S_DENY || g.s1 == S_NOPE) swWrong++;
      } else if (rim) { if (g.n) swWrong++; }
      else if (g.n != 1 || g.s1 != S_NOPE) swWrong++;
      else swNope++;
      if (g.n) sounds.insert(g.s1);
    }
    if (tapForNothing) printf("      %s: %d taps play a tap sound but change nothing\n", sc.name, tapForNothing);
    if (swWrong) printf("      %s: %d swipes break the swipe rule\n", sc.name, swWrong);
    std::string snd;
    for (int s : sounds) { if (!snd.empty()) snd += ","; snd += sfxName(s); }
    printf("      %-16s %3zu hit areas, %d silent, %d double; swipes %d changed, %d silent; sounds %s\n",
           sc.name, areas.size(), silentAreas, doubleAreas, swChanged, swSilent, snd.c_str());
    if (tsv) fprintf(tsv, "%s\t%zu\t%d\t%d\t%d\t%d\t%d\t%d\t%s\n", sc.name, areas.size(), silentAreas,
                     doubleAreas, tapForNothing, swChanged, swSilent, swDouble, snd.c_str());
    totalAreas += (int)areas.size(); totalSilent += silentAreas; totalDouble += doubleAreas;
    totalNope += swNope;
    ck(silentAreas == 0 && doubleAreas == 0 && overDouble == 0 && tapForNothing == 0 &&
       swSilent == 0 && swWrong == 0 && swDouble == 0,
       std::string(sc.name) + ": every tap and swipe makes exactly one sound, or none for nothing");
  }
  if (tsv) fclose(tsv);
  printf("      %d hit areas over %zu screens: %d silent, %d double\n",
         totalAreas, sizeof(SCREENS) / sizeof(SCREENS[0]), totalSilent, totalDouble);
  // the audit must have found real controls, or the checks above are vacuous
  ck(totalAreas > 150, "the audit found the app's controls (more than 150 hit areas)");
  // and the NOPE rule engaged: the axis ends alone are blocked swipes
  printf("      %d blocked swipes said NOPE\n", totalNope);
  ck(totalNope > 20, "blocked swipes play NOPE (more than 20 across the app)");
  printf(bad ? "\n%d FAILED\n" : "\nall passed\n", bad);
  return bad ? 1 : 0;
}
