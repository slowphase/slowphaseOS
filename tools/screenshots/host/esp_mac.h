#pragma once
#include "Arduino.h"
typedef enum { ESP_MAC_WIFI_STA, ESP_MAC_WIFI_SOFTAP, ESP_MAC_BT, ESP_MAC_ETH, ESP_MAC_BASE, ESP_MAC_EFUSE_FACTORY } esp_mac_type_t;
inline esp_err_t esp_read_mac(uint8_t *m, esp_mac_type_t) { const uint8_t d[6] = {0x02,0x00,0x5E,0x10,0x00,0x01}; memcpy(m, d, 6); return 0; }
inline esp_err_t esp_efuse_mac_get_default(uint8_t *m) { return esp_read_mac(m, ESP_MAC_WIFI_STA); }
