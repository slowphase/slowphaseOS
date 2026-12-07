#include "fw_trial.h"

#include "core/ram_profile.h"
#include <SD.h>
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

extern "C" bool verifyRollbackLater() { return true; }

namespace {
constexpr const char *TEST_MARKER = "/slowphase/firmware/test-rollback";
constexpr uint32_t TRIAL_LIMIT_MS = 60000, MIN_UPTIME_MS = 20000;
constexpr size_t MIN_FREE = 20000, MIN_BLOCK = 8000;

volatile bool pending = false, menuShown = false, failTest = false;
esp_timer_handle_t limitTimer = nullptr;

void limitReached(void *) { esp_restart(); } // never validated: the bootloader rolls back

void trialTask(void *) {
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(500));
        if (!menuShown || esp_timer_get_time() / 1000 < MIN_UPTIME_MS) continue;
        if (failTest) { RAM_LOG("trial: rollback test"); continue; } // wait for the limit timer
        if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL) < MIN_FREE ||
            heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) < MIN_BLOCK)
            continue; // may recover; the limit timer decides
        if (esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) {
            esp_timer_stop(limitTimer);
            pending = false;
            RAM_LOG("trial: valid");
            vTaskDelete(nullptr);
        }
    }
}
} // namespace

void slowphaseTrialBegin() {
    esp_ota_img_states_t st;
    const esp_partition_t *run = esp_ota_get_running_partition();
    if (!run || esp_ota_get_state_partition(run, &st) != ESP_OK || st != ESP_OTA_IMG_PENDING_VERIFY) return;
    pending = true;
    RAM_LOG("trial: started");
    // SD is mounted by now (begin_storage runs first). Read the test marker once, here, so the
    // check task never touches the SD bus. Removed first, so the test can only fail one boot.
    if (SD.exists(TEST_MARKER)) {
        SD.remove(TEST_MARKER);
        failTest = true;
    }
    const esp_timer_create_args_t args = {.callback = limitReached, .arg = nullptr, .dispatch_method = ESP_TIMER_TASK,
                                          .name = "trial", .skip_unhandled_events = false};
    if (esp_timer_create(&args, &limitTimer) == ESP_OK) esp_timer_start_once(limitTimer, (uint64_t)TRIAL_LIMIT_MS * 1000);
    xTaskCreate(trialTask, "trial", 3072, nullptr, 1, nullptr);
}

void slowphaseTrialMenuShown() { menuShown = true; }
bool slowphaseTrialPending() { return pending; }

bool slowphaseTrialArmTest() {
    File f = SD.open(TEST_MARKER, FILE_WRITE);
    if (!f) return false;
    f.print("fail the next first-boot check once\n");
    f.close();
    return SD.exists(TEST_MARKER);
}
