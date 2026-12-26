#pragma once
#include <stdint.h>
#include <fstream>
#include <map>
#include <string>
// ESP32 flash storage on a PC: in memory, and also in a file when fakeFlashFile is set.
inline std::map<std::string, uint32_t> fakeFlash;
inline std::string fakeFlashFile;
inline bool fakeFlashBroken;
inline int fakeFlashWrites;

struct Preferences {
  bool begin(const char *, bool) {
    std::ifstream f(fakeFlashFile);
    std::string k;
    uint32_t v;
    while (f >> k >> v) fakeFlash[k] = v;
    return !fakeFlashBroken;
  }
  bool isKey(const char *k) { return fakeFlash.count(k); }
  uint32_t getUInt(const char *k, uint32_t d) { return isKey(k) ? fakeFlash[k] : d; }
  size_t putUInt(const char *k, uint32_t v) {
    fakeFlash[k] = v;
    fakeFlashWrites++;
    if (!fakeFlashFile.empty()) {
      std::ofstream f(fakeFlashFile);
      for (auto &e : fakeFlash) f << e.first << ' ' << e.second << '\n';
    }
    return 4;
  }
};
