#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
extern uint32_t now;
inline uint32_t millis() { return now; }
struct FakeSerial {
  template <class... A> void printf(const char *f, A... a) { ::printf(f, a...); }
  void println() { puts(""); }
};
inline FakeSerial Serial;
