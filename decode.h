#pragma once
#include <stdint.h>
#include <stdio.h>

enum Signal { RPM, SPEED, GEAR, COOLANT, THROTTLE, FAULTS, CODES, SIGNAL_COUNT, NO_SIGNAL = SIGNAL_COUNT };

// Decodes the first CAN frame of an ECU reply (0x7E8). Units: rpm, km/h, 0 = neutral, deg C, %, number of stored fault codes.
// CODES: the first two fault codes, 16 bits each, for codeText().
// shortcut: later codes are only counted, join the multi-frame reply if all of them must be shown.
inline Signal decodeReply(const uint8_t *d, uint8_t dlc, int &value) {
  uint8_t start, len;
  if (dlc == 8 && d[0] >> 4 == 1) { start = 2; len = 6; }                          // ISO-TP first frame
  else if (dlc > 0 && d[0] >> 4 == 0 && d[0] < dlc) { start = 1; len = d[0]; }     // ISO-TP single frame
  else return NO_SIGNAL;
  const uint8_t *p = d + start;

  // RPM and gear are KTM-specific: the gen 1 ECU does not answer the standard RPM PID (01 0C).
  if (len >= 4 && p[0] == 0x61 && p[1] == 0x21) { value = (p[2] << 8 | p[3]) / 4; return RPM; }
  if (len >= 4 && p[0] == 0x62 && p[1] == 0xF0 && p[2] == 0x10 && p[3] <= 6) { value = p[3]; return GEAR; }
  if (len >= 3 && p[0] == 0x41) {
    if (p[1] == 0x0D) { value = p[2]; return SPEED; }
    if (p[1] == 0x05) { value = p[2] - 40; return COOLANT; }
    if (p[1] == 0x11) { value = p[2] * 100 / 255; return THROTTLE; }
    if (p[1] == 0x01) { value = p[2] & 0x7F; if (!value && p[2]) value = 1; return FAULTS; }  // bit 7: engine lamp
  }
  if (len >= 2 && p[0] == 0x43) {
    uint32_t first = p[1] >= 1 && len >= 4 ? p[2] << 8 | p[3] : 0, second = p[1] >= 2 && len >= 6 ? p[4] << 8 | p[5] : 0;
    value = int(first << 16 | second);
    return CODES;
  }
  return NO_SIGNAL;
}

// 0x0118 -> "P0118"
inline void codeText(uint16_t code, char (&out)[6]) {
  snprintf(out, sizeof out, "%c%d%03X", "PCBU"[code >> 14], code >> 12 & 3, code & 0xFFFu);
}
