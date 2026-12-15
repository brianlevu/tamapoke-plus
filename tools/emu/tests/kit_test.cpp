// What a NEW game starts with, driven through the real emulator and its serial
// console the way a tester would: play a little (spend nothing, add money and
// balls), WIPE, then boot the wiped save and read BAG and STATS back.
//
// The point is the WIPE path end to end. Inventory and Pet each decide "new
// game" for themselves (no "bag" key, no "init" key), and a test of either in
// isolation would pass while the reboot after WIPE handed out something else.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>

static int bad = 0;
static void ck(bool ok, const char *w) { printf("%s  %s\n", ok ? "PASS" : "FAIL", w); if (!ok) bad++; }

// Runs the emulator on `save` with `input` on its serial console; WIPE ends it.
static std::string run(const char *save, bool wipe, const char *input) {
  char tmp[] = "kit_test_inXXXXXX";
  int fd = mkstemp(tmp);
  if (fd < 0) return "";
  if (write(fd, input, strlen(input)) < 0) {}
  close(fd);
  std::string cmd = std::string("SDL_VIDEODRIVER=dummy ") + EMU_BIN + " --save " + save +
                    (wipe ? " --wipe" : "") + " < " + tmp + " 2>/dev/null";
  std::string out;
  FILE *p = popen(cmd.c_str(), "r");
  if (p) { char b[512]; while (fgets(b, sizeof b, p)) out += b; pclose(p); }
  unlink(tmp);
  return out;
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  char save[] = "kit_test_nvsXXXXXX";
  int fd = mkstemp(save);
  if (fd < 0) { printf("FAIL  no temp file\n"); return 1; }
  close(fd);

  // A first boot, then an ordinary session that changes both.
  std::string a = run(save, true, "BAG\nSTATS\nMONEY 1234\nGIVE 1 7\nAVATAR 4\nBAG\nSTATS\nWIPE\n");
  ck(a.find("POKE BALL x50") != std::string::npos, "a fresh board's BAG lists POKE BALL x50");
  ck(a.find("POTION x3") != std::string::npos, "and keeps the 3 POTIONs");
  ck(a.find("wallet=500 ") != std::string::npos, "and STATS shows a wallet of 500");
  ck(a.find("trainer=DENIS avatar=0(DENIS)") != std::string::npos, "a fresh board is DENIS, named DENIS");
  ck(a.find("wallet=1734\n") != std::string::npos, "MONEY 1234 adds to it and prints the new wallet (1734)");
  ck(a.find("POKE BALL x57") != std::string::npos, "GIVE still stacks on top (57)");

  // Boot the save that WIPE left behind.
  std::string b = run(save, false, "BAG\nSTATS\nWIPE\n");
  ck(b.find("POKE BALL x50") != std::string::npos, "after WIPE, BAG has POKE BALL x50 again");
  ck(b.find("POKE BALL x57") == std::string::npos, "not the 57 the wiped game had");
  ck(b.find("wallet=500 ") != std::string::npos, "and the wallet is 500, not the wiped game's 1734");
  ck(a.find("trainer=AIDAN avatar=4(AIDAN)") != std::string::npos, "AVATAR 4 made the wiped game AIDAN");
  ck(b.find("trainer=DENIS avatar=0(DENIS)") != std::string::npos, "after WIPE it is DENIS again, named DENIS");

  std::string c = run(save, false, "MONEY 0\nMONEY 2000000\nWIPE\n");
  ck(c.find("MONEY FAIL") != std::string::npos, "MONEY 0 is refused");
  ck(c.find("wallet=999999\n") != std::string::npos, "and MONEY clamps at the 999,999 cap");

  unlink(save);
  printf("%s\n", bad ? "FAILURES" : "all good");
  return bad ? 1 : 0;
}
