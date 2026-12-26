#include "dash.h"
#include "duke200.h"

const int CAN_TX = 5, CAN_RX = 4;
const bool SNIFF = true;  // first run on the bike: listen only. Set to false once frames show up.
const uint32_t START_KM = 0;  // set to the stock odometer before the first ride; ignored once a distance is saved

Dash dash;

void setup() {
  Serial.begin(921600);
  if (!dukeBegin(CAN_TX, CAN_RX, SNIFF)) Serial.println("CAN start failed");
  if (!loadDistance(dash, START_KM)) Serial.println("Flash storage failed: distance will not be saved");
}

void show(const char *name, Signal s) {
  int v;
  if (dukeGet(s, v)) Serial.printf("%s %d  ", name, v);
  else Serial.printf("%s --  ", name);
}

void loop() {
  dukePoll();
  if (!SNIFF) trackDistance(dash);
  static uint32_t last;
  if (SNIFF || millis() - last < 100) return;
  last = millis();
  // Replace this with your display drawing.
  show("rpm", RPM); show("km/h", SPEED); show("gear", GEAR); show("coolant", COOLANT); show("throttle", THROTTLE);
  show("faults", FAULTS);
  int codes;
  char first[6], second[6];
  if (dukeGet(CODES, codes) && codes) {
    codeText(uint32_t(codes) >> 16, first);
    codeText(codes & 0xFFFF, second);
    Serial.printf("codes %s %s  ", first, codes & 0xFFFF ? second : "");
  }
  Serial.printf("odo %lu m  trip %lu m\n", (unsigned long)dash.odometerM, (unsigned long)dash.tripM);
}
