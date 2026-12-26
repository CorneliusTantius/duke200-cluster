#include "dash.h"
#include <Arduino.h>
#include <Preferences.h>
#include "duke200.h"

static const uint32_t SAVE_EVERY_M = 100;  // most a power cut can lose; the flash outlasts the bike at this rate

static Preferences flash;
static bool canSave;
static uint32_t savedAtM;

static void save(const Dash &d) {
  if (!canSave) return;
  flash.putUInt("odo", d.odometerM);
  flash.putUInt("trip", d.tripM);
  savedAtM = d.odometerM;
}

bool loadDistance(Dash &d, uint32_t startKm) {
  canSave = flash.begin("dash", false);
  d.odometerM = canSave && flash.isKey("odo") ? flash.getUInt("odo", 0) : startKm * 1000;
  d.tripM = canSave && flash.isKey("trip") ? flash.getUInt("trip", 0) : 0;
  savedAtM = d.odometerM;
  return canSave;
}

void trackDistance(Dash &d) {
  static uint32_t last = millis(), remainder;  // remainder: km/h x ms, 3600 of them make a metre
  uint32_t t = millis(), dt = t - last;
  last = t;
  int speed;
  if (!dukeGet(SPEED, speed)) return;
  remainder += speed * dt;
  d.odometerM += remainder / 3600;
  d.tripM += remainder / 3600;
  remainder %= 3600;
  if (d.odometerM - savedAtM >= SAVE_EVERY_M) save(d);
}

void resetTrip(Dash &d) {
  d.tripM = 0;
  save(d);
}
