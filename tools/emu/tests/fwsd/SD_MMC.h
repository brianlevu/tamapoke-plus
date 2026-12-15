#pragma once
#include <Arduino.h>
#include "FS.h"

struct FakeSDMMC {
  bool setPins(int, int, int) { return true; }
  bool begin(const char *, bool, bool) { return true; }
  uint64_t cardSize() { return 16ULL * 1024 * 1024 * 1024; }
  bool mkdir(const char *) { return true; }
  bool exists(const char *p) { struct stat st; return stat(fwsd::host(p).c_str(), &st) == 0; }
  bool remove(const char *) { return true; }   // never touches the sprite dir
  File open(const char *p, const char *mode = FILE_READ) {
    fwsd::opened.push_back(p);
    std::string h = fwsd::host(p);
    if (mode[0] == 'w') return File();         // the sprite dir is read-only here
    if (DIR *d = opendir(h.c_str())) return File(d, h);
    FILE *f = fopen(h.c_str(), "rb");
    return f ? File(f, p) : File();
  }
  File open(const String &p, const char *mode = FILE_READ) { return open(p.c_str(), mode); }
};
extern FakeSDMMC SD_MMC;
