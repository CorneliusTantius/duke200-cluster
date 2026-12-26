// From the project folder: g++ -std=c++17 -Wall -Wextra -I. -Itest/fake test/test.cpp duke200.cpp dash.cpp -o /tmp/duketest && /tmp/duketest
#undef NDEBUG
#include <assert.h>
#include <initializer_list>
#include <queue>
#include <Arduino.h>
#include <Preferences.h>
#include <driver/twai.h>
#include "dash.h"
#include "duke200.h"

uint32_t now = 1;
static std::queue<twai_message_t> rx;
static bool ecuOn = true;
static int sent, flowControls;

static void reply(std::initializer_list<int> bytes) {
  twai_message_t m = {};
  m.identifier = 0x7E8;
  m.data_length_code = 8;
  int i = 0;
  for (int b : bytes) m.data[i++] = b;
  rx.push(m);
}

int twai_transmit(const twai_message_t *m, int) {
  const uint8_t *d = m->data;
  assert(m->identifier == 0x7E0 && m->data_length_code == 8);
  sent++;
  if (!ecuOn) return ESP_OK;
  if (d[0] == 0x30) { flowControls++; reply({0x21, 0, 0, 0, 0}); }
  else if (d[1] == 0x21) reply({0x10, 10, 0x61, 0x21, 0x19, 0x00, 0, 0});  // 1600 rpm, multi-frame
  else if (d[1] == 0x22) reply({4, 0x62, 0xF0, 0x10, 3});
  else if (d[2] == 0x0D) reply({3, 0x41, 0x0D, 60});
  else if (d[2] == 0x05) reply({3, 0x41, 0x05, 130});
  else if (d[1] == 0x03) reply({0x10, 8, 0x43, 3, 0x01, 0x18, 0xC1, 0x0F});  // 3 codes, multi-frame
  else if (d[2] == 0x01) reply({6, 0x41, 0x01, 0x82, 0, 0, 0});  // lamp on, 2 codes
  else reply({3, 0x7F, 0x01, 0x12});  // throttle not supported
  return ESP_OK;
}

int twai_receive(twai_message_t *m, int) {
  if (rx.empty()) return ESP_FAIL;
  *m = rx.front();
  rx.pop();
  return ESP_OK;
}

int main() {
  int v;
  uint8_t cut[] = {4, 0x61, 0x21}, badGear[8] = {4, 0x62, 0xF0, 0x10, 0xFF}, cold[8] = {3, 0x41, 5, 30}, lampOnly[8] = {6, 0x41, 1, 0x80};
  assert(decodeReply(lampOnly, 8, v) == FAULTS && v == 1);
  assert(decodeReply(cut, 3, v) == NO_SIGNAL);
  assert(decodeReply(badGear, 8, v) == NO_SIGNAL);
  assert(decodeReply(cold, 8, v) == COOLANT && v == -10);

  uint8_t noCodes[8] = {2, 0x43, 0}, oneCode[8] = {4, 0x43, 1, 0x01, 0x18, 0xAA, 0xAA};
  assert(decodeReply(noCodes, 8, v) == CODES && v == 0);
  assert(decodeReply(oneCode, 8, v) == CODES && v == 0x01180000);

  dukeBegin(5, 4, false);
  assert(!dukeGet(RPM, v));
  for (int i = 0; i < 200; i++, now++) dukePoll();
  assert(dukeGet(RPM, v) && v == 1600);
  assert(dukeGet(SPEED, v) && v == 60);
  assert(dukeGet(GEAR, v) && v == 3);
  assert(dukeGet(COOLANT, v) && v == 90);
  assert(!dukeGet(THROTTLE, v));
  assert(dukeGet(FAULTS, v) && v == 2);
  char code[6];
  assert(dukeGet(CODES, v));
  codeText(uint32_t(v) >> 16, code);
  assert(!strcmp(code, "P0118"));
  codeText(v & 0xFFFF, code);
  assert(!strcmp(code, "U010F"));

  Dash dash;
  trackDistance(dash);
  for (int i = 0; i < 60000; i++, now++) { dukePoll(); trackDistance(dash); }  // 60 km/h for a minute
  assert(dash.tripM >= 999 && dash.tripM <= 1001 && dash.odometerM == dash.tripM);
  assert(flowControls > 0);

  assert(fakeFlash.empty());  // nothing is written before loadDistance

  auto rideMinute = [&] { for (int i = 0; i < 60000; i++, now++) { dukePoll(); trackDistance(dash); } };
  assert(loadDistance(dash, 24318) && dash.odometerM == 24318000 && dash.tripM == 0);  // first start
  rideMinute();
  assert(fakeFlashWrites >= 18 && fakeFlashWrites <= 20);  // two values every 100 m
  uint32_t odometer = dash.odometerM;
  dash = Dash();  // power cut
  assert(loadDistance(dash, 24318));
  assert(dash.odometerM <= odometer && odometer - dash.odometerM <= 100);
  assert(dash.tripM == dash.odometerM - 24318000);
  resetTrip(dash);
  odometer = dash.odometerM;
  dash = Dash();
  assert(loadDistance(dash, 0) && dash.tripM == 0 && dash.odometerM == odometer);

  fakeFlashBroken = true;  // still counts, but never overwrites what it could not read
  fakeFlashWrites = 0;
  assert(!loadDistance(dash, 5) && dash.odometerM == 5000);
  rideMinute();
  assert(dash.odometerM >= 5999 && fakeFlashWrites == 0 && fakeFlash["odo"] == odometer);

  ecuOn = false;  // ignition off: values go stale, polling keeps retrying slowly
  sent = 0;
  for (int i = 0; i < 2000; i++, now++) dukePoll();
  assert(!dukeGet(RPM, v));
  assert(sent > 10 && sent < 30);

  uint32_t before = dash.tripM;
  trackDistance(dash);
  assert(dash.tripM == before);  // no signal: no invented distance

  ecuOn = true;
  for (int i = 0; i < 300; i++, now++) dukePoll();
  assert(dukeGet(RPM, v));

  dukeBegin(5, 4, true);  // listen only must never transmit
  sent = 0;
  reply({1, 2, 3});
  for (int i = 0; i < 500; i++, now++) dukePoll();
  assert(sent == 0);
  puts("ok");
}
