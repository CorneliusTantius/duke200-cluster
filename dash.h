#pragma once
#include <stdint.h>

// Everything on the cluster that does not come from the ECU.
struct Dash {
  int fuel = -1;         // %, -1 = not wired
  int batteryMv = -1;    // -1 = not wired
  bool oil = false, left = false, right = false, highBeam = false;
  uint32_t odometerM = 0, tripM = 0;  // metres
};

// Call once at start-up. startKm is used only until a distance has been saved.
// False: flash storage is not working, so distances will not survive power-off.
bool loadDistance(Dash &d, uint32_t startKm);
// Call on every loop(): adds the distance ridden since the last call and saves it every 100 m.
void trackDistance(Dash &d);
void resetTrip(Dash &d);
