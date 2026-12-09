#pragma once
#include "Arduino.h"
inline void esp_deep_sleep_start() {}
inline esp_err_t esp_light_sleep_start() { return 0; }
inline esp_err_t esp_sleep_enable_ext0_wakeup(gpio_num_t, int) { return 0; }
inline esp_err_t esp_sleep_enable_timer_wakeup(uint64_t) { return 0; }
inline esp_err_t esp_sleep_enable_gpio_wakeup() { return 0; }
typedef enum { ESP_SLEEP_WAKEUP_UNDEFINED } esp_sleep_wakeup_cause_t;
inline esp_sleep_wakeup_cause_t esp_sleep_get_wakeup_cause() { return ESP_SLEEP_WAKEUP_UNDEFINED; }
