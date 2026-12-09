#pragma once
#include "Arduino.h"
// FreeRTOS stand-ins: tasks never really run; delays advance the simulated clock.
void hostDelay(uint32_t ms);
typedef void (*TaskFunction_t)(void *);
typedef void *SemaphoreHandle_t_; 
void hostCritical(bool enter);
#define portENTER_CRITICAL(x) hostCritical(true)
#define portEXIT_CRITICAL(x) hostCritical(false)
#define portMUX_INITIALIZE(x) (*(x) = 0)
#define portENTER_CRITICAL_ISR(x) ((void)(x))
#define portEXIT_CRITICAL_ISR(x) ((void)(x))
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
#define configSTACK_DEPTH_TYPE uint32_t
#define tskNO_AFFINITY 0x7FFFFFFF
#define configTICK_RATE_HZ 1000
inline void vTaskDelay(TickType_t t) { hostDelay(t); }
// Tasks run only when a scene allows them by name (hostAllowTask); others are not started.
BaseType_t hostTaskCreate(TaskFunction_t fn, const char *name, void *arg, TaskHandle_t *h);
inline BaseType_t xTaskCreate(TaskFunction_t fn, const char *name, uint32_t, void *arg, UBaseType_t, TaskHandle_t *h) { return hostTaskCreate(fn, name, arg, h); }
inline BaseType_t xTaskCreatePinnedToCore(TaskFunction_t, const char *, uint32_t, void *, UBaseType_t, TaskHandle_t *h, BaseType_t) { if (h) *h = nullptr; return pdPASS; }
void hostTaskDelete(TaskHandle_t h);
inline void vTaskDelete(TaskHandle_t h) { hostTaskDelete(h); }
inline void vTaskSuspend(TaskHandle_t) {}
inline void vTaskResume(TaskHandle_t) {}
inline TaskHandle_t xTaskGetCurrentTaskHandle() { return nullptr; }
inline UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t) { return 8192; }
inline TickType_t xTaskGetTickCount() { return millis(); }
inline void taskYIELD() {}
inline QueueHandle_t xQueueCreate(UBaseType_t, UBaseType_t) { return (void *)1; }
inline BaseType_t xQueueSend(QueueHandle_t, const void *, TickType_t) { return pdTRUE; }
inline BaseType_t xQueueSendToBack(QueueHandle_t, const void *, TickType_t) { return pdTRUE; }
inline BaseType_t xQueueReceive(QueueHandle_t, void *, TickType_t) { return pdFALSE; }
inline BaseType_t xQueueReset(QueueHandle_t) { return pdTRUE; }
inline UBaseType_t uxQueueMessagesWaiting(QueueHandle_t) { return 0; }
inline void vQueueDelete(QueueHandle_t) {}
inline SemaphoreHandle_t xSemaphoreCreateMutex() { return (void *)1; }
inline SemaphoreHandle_t xSemaphoreCreateBinary() { return (void *)1; }
inline SemaphoreHandle_t xSemaphoreCreateRecursiveMutexStatic(void *) { return (void *)1; }
inline int xSemaphoreTake(SemaphoreHandle_t, TickType_t) { return pdTRUE; }
inline int xSemaphoreGive(SemaphoreHandle_t) { return pdTRUE; }
inline void vSemaphoreDelete(SemaphoreHandle_t) {}
typedef struct { uint8_t b[96]; } StaticSemaphore_t;
