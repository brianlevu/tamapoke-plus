#pragma once
// Test-only stand-in for the ESP32 FS/SD_MMC headers, used by sdcard_test to
// compile the FIRMWARE's own sdmon.cpp. The emulator does not use this: it
// replaces the loaders with host_impl.cpp, and that twin hid a dex limit the
// board had. Paths under "/mons" map onto the sprite directory on disk, and
// every open is recorded so a test can see which file the firmware asked for.
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#define FILE_READ "r"
#define FILE_WRITE "w"

namespace fwsd {
extern std::string root;                 // host directory that "/mons" maps to
extern std::vector<std::string> opened;  // every path passed to open()
inline std::string host(const char *p) {
  std::string s(p);
  if (s.rfind("/mons", 0) == 0) return root + s.substr(5);
  return root + "/__outside_mons__" + s;
}
}

class File {
 public:
  File() {}
  File(FILE *f, std::string n) : fp(f), nm(n) {}
  File(DIR *d, std::string hostDir) : dp(d), dir(hostDir) {}
  explicit operator bool() const { return fp || dp; }
  size_t size() {
    if (!fp) return 0;
    long at = ftell(fp); fseek(fp, 0, SEEK_END); long n = ftell(fp); fseek(fp, at, SEEK_SET);
    return (size_t)n;
  }
  size_t read(uint8_t *b, size_t n) { return fp ? fread(b, 1, n, fp) : 0; }
  size_t write(const uint8_t *b, size_t n) { return fp ? fwrite(b, 1, n, fp) : 0; }
  void close() { if (fp) fclose(fp); if (dp) closedir(dp); fp = nullptr; dp = nullptr; }
  const char *name() const { return nm.c_str(); }
  bool isDirectory() const { return dp != nullptr; }
  File openNextFile() {
    if (!dp) return File();
    while (dirent *e = readdir(dp)) {
      if (e->d_name[0] == '.') continue;
      FILE *f = fopen((dir + "/" + e->d_name).c_str(), "rb");
      if (f) return File(f, e->d_name);
    }
    return File();
  }
 private:
  FILE *fp = nullptr;
  DIR *dp = nullptr;
  std::string nm, dir;
};
