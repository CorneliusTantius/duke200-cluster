#pragma once
#include <stdint.h>
// Just enough of ESP-IDF's TWAI API to run the driver on a PC.
enum { ESP_OK, ESP_FAIL };
enum gpio_num_t : int {};
enum { TWAI_MODE_NORMAL, TWAI_MODE_LISTEN_ONLY };
enum { TWAI_STATE_STOPPED, TWAI_STATE_RUNNING, TWAI_STATE_BUS_OFF };
struct twai_message_t { uint32_t extd, rtr, identifier; uint8_t data_length_code, data[8]; };
struct twai_general_config_t { int mode; uint32_t rx_queue_len; };
struct twai_timing_config_t {};
struct twai_filter_config_t { uint32_t acceptance_code, acceptance_mask; bool single_filter; };
struct twai_status_info_t { int state; uint32_t msgs_to_tx; };
#define TWAI_GENERAL_CONFIG_DEFAULT(tx, rx, m) {m, 5}
#define TWAI_TIMING_CONFIG_500KBITS() {}
#define TWAI_FILTER_CONFIG_ACCEPT_ALL() {0, 0xFFFFFFFF, true}
inline int twai_driver_install(void *, void *, void *) { return ESP_OK; }
inline int twai_start() { return ESP_OK; }
inline int twai_initiate_recovery() { return ESP_OK; }
inline int twai_get_status_info(twai_status_info_t *s) { *s = {TWAI_STATE_RUNNING, 0}; return ESP_OK; }
int twai_transmit(const twai_message_t *, int);
int twai_receive(twai_message_t *, int);
