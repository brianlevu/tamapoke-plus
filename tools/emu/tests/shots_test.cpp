// The --shot names the docs and the visual gate are judged on must show the
// screen they are named for. The "medals" shot was the creature card's
// PROGRESS page (medals moved to the player card long ago), so the gate was
// shown the same page twice under two names. Drives the built emulator.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <fstream>
#include <sstream>
#include <regex>
#include <unistd.h>

static int bad = 0;
static void ck(bool ok, const char *w) { printf("%s  %s\n", ok ? "PASS" : "FAIL", w); if (!ok) bad++; }

struct Shot { std::string line; std::vector<unsigned char> px; };
static Shot shoot(const char *name, const char *args = "--dex 6 --lvl 30") {
  Shot s;
  char save[] = "shots_test_nvsXXXXXX";
  int fd = mkstemp(save); if (fd >= 0) close(fd);
  std::string out = std::string("shots_test_") + name + ".ppm";
  std::string cmd = std::string("SDL_VIDEODRIVER=dummy ") + EMU_BIN + " --save " + save +
                    " --wipe --shot " + name + " " + args + " --out " + out + " 2>/dev/null";
  FILE *p = popen(cmd.c_str(), "r");
  if (p) { char b[512]; while (fgets(b, sizeof b, p)) if (!strncmp(b, "wrote ", 6)) s.line = b; pclose(p); }
  while (!s.line.empty() && s.line.back() == '\n') s.line.pop_back();
  FILE *f = fopen(out.c_str(), "rb");
  if (f) {
    char hdr[32]; int w, h, m;
    if (fscanf(f, "%2s %d %d %d", hdr, &w, &h, &m) == 4) {
      fgetc(f);
      s.px.resize((size_t)w * h * 3);
      if (fread(s.px.data(), 1, s.px.size(), f) != s.px.size()) s.px.clear();
    }
    fclose(f);
  }
  unlink(out.c_str()); unlink(save);
  return s;
}
static bool has(const Shot &s, const char *k) { return s.line.find(k) != std::string::npos; }
static double diff(const Shot &a, const Shot &b) {
  if (a.px.empty() || a.px.size() != b.px.size()) return 0;
  size_t n = 0;
  for (size_t i = 0; i < a.px.size(); i += 3)
    if (a.px[i] != b.px[i] || a.px[i + 1] != b.px[i + 1] || a.px[i + 2] != b.px[i + 2]) n++;
  return (double)n / (a.px.size() / 3);
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  Shot medals = shoot("medals"), medals2 = shoot("medals2"), progress = shoot("progress");
  Shot profile = shoot("profile"), battle = shoot("battle"), moves = shoot("moves");
  char m[200];
  snprintf(m, sizeof m, "the medals shot is the player card (%s)", medals.line.c_str());
  ck(has(medals, "screen=player"), m);
  ck(has(medals2, "screen=player"), "so is medals2");
  ck(has(progress, "screen=card") && has(progress, "card_page=3"), "progress is the creature card's last page");
  ck(has(profile, "card_page=0") && has(battle, "card_page=1") && has(moves, "card_page=2"),
     "profile, battle and moves are card pages 0, 1 and 2");
  double d = diff(medals, progress);
  snprintf(m, sizeof m, "the medals and progress frames are different pictures (%.0f%% of pixels differ)", d * 100);
  ck(d > 0.10, m);

  // firstboot is a NEW save even when the run passes --lvl 30 (the capture
  // script does): it used to show an evolve-ready Lv.30 ELLO. Read the text
  // the frame drew, not its pixels, so the check names what it saw.
  {
    std::string log = "shots_test_fb.txt", save = "shots_test_fb.nvs";
    std::string cmd = std::string("TP_TEXTLOG=") + log + " SDL_VIDEODRIVER=dummy " + EMU_BIN + " --save " + save +
                      " --wipe --shot firstboot --dex 6 --lvl 30 --out shots_test_fb.ppm >/dev/null 2>&1";
    int rc = system(cmd.c_str()); (void)rc;
    std::ifstream in(log); std::string line, title;
    while (std::getline(in, line)) if (line.find(" Lv.") != std::string::npos && title.empty()) title = line.substr(line.rfind('\t') + 1);
    unlink(log.c_str()); unlink(save.c_str()); unlink("shots_test_fb.ppm");
    char m[200];
    snprintf(m, sizeof m, "firstboot under --lvl 30 is a new save: its title reads \"%s\"", title.c_str());
    ck(title.size() > 5 && title.compare(title.size() - 5, 5, " Lv.1") == 0, m);
  }

  // Every --shot name shows its OWN state: two names that produce the same
  // bytes mean one of them was never set up (medals/medals2, dexello/dexline,
  // avatars/avpick and firstboot/x_firstboot5 all were). The names come from
  // main_sdl.cpp itself, so a new shot is covered the day it is added. Pairs
  // that are the same picture ON PURPOSE are listed, with why.
  {
    static const char *ALIAS[][3] = {
      { "firstboot", "x_firstboot5", "nothing appears in a new game's first 5 s; x_firstboot15 differs" },
      { "x_settle", "x_main_later", "the main screen is settled at 4 s and still the same at 9 s" },
    };
    std::string src = EMU_BIN; src = src.substr(0, src.rfind('/')) + "/main_sdl.cpp";
    std::ifstream in(src); std::stringstream ss; ss << in.rdbuf();
    std::string text = ss.str();
    std::regex re("strcmp\\(screen, \"([a-z_0-9]+)\"\\)");
    std::vector<std::string> names; std::set<std::string> seen;
    for (auto it = std::sregex_iterator(text.begin(), text.end(), re); it != std::sregex_iterator(); ++it) {
      std::string n = (*it)[1];
      if (seen.insert(n).second) names.push_back(n);
    }
    std::map<std::string, std::vector<std::string>> byPixels;
    int shotOk = 0;
    for (auto &n : names) {
      bool evo = n == "evochoice" || n == "evolving" || n == "evolved";
      Shot sh = shoot(n.c_str(), evo ? "--dex 4 --lvl 20 --console 'LVL 20'" : "--dex 6 --lvl 30 --bat 22");
      if (sh.px.empty()) continue;
      shotOk++;
      byPixels[std::string(sh.px.begin(), sh.px.end())].push_back(n);
    }
    auto aliased = [&](const std::string &a, const std::string &b) {
      for (auto &al : ALIAS) if ((a == al[0] && b == al[1]) || (a == al[1] && b == al[0])) return true;
      return false;
    };
    int same = 0; std::string list;
    for (auto &kv : byPixels) {
      auto &v = kv.second;
      for (size_t i = 0; i < v.size(); i++) for (size_t j = i + 1; j < v.size(); j++)
        if (!aliased(v[i], v[j])) { same++; list += " " + v[i] + "=" + v[j]; }
    }
    char m[400];
    snprintf(m, sizeof m, "all %d of %zu shot names render, and no two give the same bytes but the %zu listed aliases%s%s",
             shotOk, names.size(), sizeof ALIAS / sizeof ALIAS[0], same ? " --" : "", list.c_str());
    ck(shotOk == (int)names.size() && same == 0 && names.size() > 60, m);
  }
  printf("%s\n", bad ? "FAILURES" : "all good");
  return bad ? 1 : 0;
}
