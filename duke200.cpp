#include "duke200.h"
#include <Arduino.h>
#include <driver/twai.h>

static const uint32_t REPLY_TIMEOUT_MS = 100, STALE_MS = 1500;

// Length byte + request, indexed by Signal. Read-only services only (01, 03, 21, 22).
static const uint8_t REQUESTS[SIGNAL_COUNT][4] = {
  {2, 0x21, 0x21}, {2, 0x01, 0x0D}, {3, 0x22, 0xF0, 0x10}, {2, 0x01, 0x05}, {2, 0x01, 0x11},
  {2, 0x01, 0x01}, {1, 0x03},
};
static const Signal SCHEDULE[] = {RPM, SPEED, RPM, THROTTLE, RPM, GEAR, RPM, SPEED, RPM, COOLANT, RPM, GEAR, RPM, FAULTS, RPM, CODES};

static int values[SIGNAL_COUNT];
static uint32_t updatedAt[SIGNAL_COUNT];
static bool seen[SIGNAL_COUNT];
static bool sniffing, waiting;
static uint32_t sentAt;
static int bytesLeft;  // still to come in a multi-frame reply

static bool send(const uint8_t *bytes, uint8_t n) {
  twai_message_t m = {};
  m.identifier = 0x7E0;
  m.data_length_code = 8;
  memcpy(m.data, bytes, n);
  return twai_transmit(&m, 0) == ESP_OK;
}

bool dukeBegin(int txPin, int rxPin, bool listenOnly) {
  sniffing = listenOnly;
  twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT((gpio_num_t)txPin, (gpio_num_t)rxPin,
                                                        listenOnly ? TWAI_MODE_LISTEN_ONLY : TWAI_MODE_NORMAL);
  g.rx_queue_len = 64;
  twai_timing_config_t t = TWAI_TIMING_CONFIG_500KBITS();
  twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
  if (!listenOnly) {
    f.acceptance_code = 0x7E8u << 21;
    f.acceptance_mask = ~(0x7FFu << 21);
  }
  return twai_driver_install(&g, &t, &f) == ESP_OK && twai_start() == ESP_OK;
}

static void onReply(const twai_message_t &m) {
  if (m.extd || m.rtr || m.identifier != 0x7E8 || m.data_length_code < 1) return;
  const uint8_t *d = m.data;
  uint8_t type = d[0] >> 4;

  if (type == 2) {
    bytesLeft -= 7;
    if (bytesLeft <= 0) waiting = false;
    return;
  }
  int v;
  Signal s = decodeReply(d, m.data_length_code, v);
  if (s != NO_SIGNAL) {
    values[s] = v;
    updatedAt[s] = millis();
    seen[s] = true;
  }
  if (type == 1 && m.data_length_code == 8) {
    bytesLeft = ((d[0] & 0x0F) << 8 | d[1]) - 6;
    const uint8_t flowControl[] = {0x30, 0, 0};
    send(flowControl, 3);
  } else if (!(m.data_length_code >= 4 && d[1] == 0x7F && d[3] == 0x78)) {  // 0x78: ECU is still working on it
    waiting = false;
  }
}

void dukePoll() {
  twai_status_info_t st;
  if (twai_get_status_info(&st) != ESP_OK) return;
  if (st.state == TWAI_STATE_BUS_OFF) { twai_initiate_recovery(); return; }
  if (st.state == TWAI_STATE_STOPPED) { twai_start(); return; }

  twai_message_t m;
  for (int i = 0; i < 64 && twai_receive(&m, 0) == ESP_OK; i++) {
    if (!sniffing) { onReply(m); continue; }
    Serial.printf("%lu %lX", (unsigned long)millis(), (unsigned long)m.identifier);
    for (int b = 0; !m.rtr && b < m.data_length_code && b < 8; b++) Serial.printf(" %02X", m.data[b]);
    Serial.println();
  }
  if (sniffing || (waiting && millis() - sentAt < REPLY_TIMEOUT_MS)) return;

  static uint8_t slot;
  if (st.msgs_to_tx == 0) send(REQUESTS[SCHEDULE[slot]], 4);  // else: nobody on the bus is acknowledging
  slot = (slot + 1) % (sizeof SCHEDULE / sizeof *SCHEDULE);
  waiting = true;
  sentAt = millis();
}

bool dukeGet(Signal s, int &value) {
  value = values[s];
  return seen[s] && millis() - updatedAt[s] < STALE_MS;
}
