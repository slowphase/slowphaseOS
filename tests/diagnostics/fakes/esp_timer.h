#pragma once
#include "fake_env.h"
typedef void (*esp_timer_cb_t)(void *);
typedef enum { ESP_TIMER_TASK } esp_timer_dispatch_t;
struct esp_timer_create_args_t {
    esp_timer_cb_t callback; void *arg; esp_timer_dispatch_t dispatch_method; const char *name;
    bool skip_unhandled_events;
};
struct FakeTimer { esp_timer_cb_t cb = nullptr; void *arg = nullptr; uint64_t period = 0; };
using esp_timer_handle_t = FakeTimer *;
inline FakeTimer testTimer;
inline int esp_timer_create(const esp_timer_create_args_t *a, esp_timer_handle_t *h) {
    testTimer.cb = a->callback; testTimer.arg = a->arg; *h = &testTimer; return ESP_OK;
}
inline int esp_timer_start_periodic(esp_timer_handle_t h, uint64_t us) { h->period = us; return ESP_OK; }
inline void testFireTimer() { assert(testTimer.cb); testTimer.cb(testTimer.arg); }
