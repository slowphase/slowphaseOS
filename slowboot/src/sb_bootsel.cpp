#include "sb_bootsel.h"

#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_system.h>

const char *startSlowphase(const sb::FlashFacts &f) {
    if (!f.layout.slowbootLayout) return "not the slowboot layout (prototype): nothing selected";
    if (!f.image.ok) return "the installed slowphaseOS is not valid: nothing selected";
    const esp_partition_t *ota0 = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, nullptr);
    if (!ota0 || ota0->address != f.layout.ota0Addr) return "slowphaseOS slot not found";
    const esp_err_t e = esp_ota_set_boot_partition(ota0);
    if (e != ESP_OK) return "could not select the slowphaseOS slot";
    esp_restart();
    return "restart failed";
}
