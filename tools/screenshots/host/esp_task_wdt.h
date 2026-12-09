#pragma once
#include "Arduino.h"
inline esp_err_t esp_task_wdt_reset() { return 0; }
inline esp_err_t esp_task_wdt_add(TaskHandle_t) { return 0; }
inline esp_err_t esp_task_wdt_delete(TaskHandle_t) { return 0; }
