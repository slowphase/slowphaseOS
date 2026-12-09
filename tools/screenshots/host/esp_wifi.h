#pragma once
#include "Arduino.h"
#include "WiFiType.h"
inline esp_err_t esp_wifi_set_promiscuous(bool) { return 0; }
inline esp_err_t esp_wifi_set_channel(uint8_t, int) { return 0; }
inline esp_err_t esp_wifi_get_mode(wifi_mode_t *m) { *m = WIFI_MODE_NULL; return 0; }
typedef enum { WIFI_COUNTRY_POLICY_AUTO, WIFI_COUNTRY_POLICY_MANUAL } wifi_country_policy_t;
inline esp_err_t esp_wifi_set_max_tx_power(int8_t) { return 0; }
inline esp_err_t esp_wifi_set_country(const void *) { return 0; }
inline esp_err_t esp_wifi_stop() { return 0; }
inline esp_err_t esp_wifi_deinit() { return 0; }
typedef struct esp_netif_obj esp_netif_t;
inline esp_netif_t *esp_netif_get_handle_from_ifkey(const char *) { return nullptr; }
typedef struct { uint8_t mac[6]; int8_t rssi; } wifi_sta_info_t;
