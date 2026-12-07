#include "slowboot_entry.h"

#include "keytap.h"
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_system.h>

bool slowbootLayoutPresent() {
    const esp_partition_t *factory = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
    const esp_partition_t *ota0 = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, nullptr);
    const esp_partition_t *ota1 = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_1, nullptr);
    return factory && factory->address == 0x10000 && ota0 && !ota1;
}

const char *restartIntoSlowboot() {
    if (!slowbootLayoutPresent()) return "not the slowboot layout";
    const esp_partition_t *factory = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
    if (esp_ota_set_boot_partition(factory) != ESP_OK) return "could not select slowboot";
    esp_restart();
    return "restart failed";
}

namespace {
bool watching = false;
}

void slowbootKeyWatchStart() {
    if (!slowbootLayoutPresent()) return;
    slowphaseKeyTapSetEnabled(true); // raw key capture; normal key handling continues
    watching = true;
}

bool slowbootKeyRequested() {
    if (!watching) return false;
    bool s = false;
    TapKey k;
    while (slowphaseKeyTapPop(k))
        if (k.value == 's' || k.value == 'S') s = true;
    slowphaseKeyTapSetEnabled(false);
    watching = false;
    return s;
}
