#pragma once
#include "decode.h"

// listenOnly: the ESP32 never drives the bus; every received frame is printed to Serial.
bool dukeBegin(int txPin, int rxPin, bool listenOnly);
// Call on every loop(); never blocks on the bus.
void dukePoll();
// False when the ECU has not reported this signal in the last 1.5 s: show "--", not the old value.
bool dukeGet(Signal s, int &value);
