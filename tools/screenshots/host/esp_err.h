#pragma once
#include "Arduino.h"
inline const char *esp_err_to_name(esp_err_t e) { return e == 0 ? "ESP_OK" : "ESP_FAIL"; }
