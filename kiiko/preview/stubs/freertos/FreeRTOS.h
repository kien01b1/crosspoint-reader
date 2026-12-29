#pragma once
#include <cstdint>
using TaskHandle_t = void*;
using SemaphoreHandle_t = void*;
using QueueHandle_t = void*;
using StaticQueue_t = int;
using StaticSemaphore_t = int;
using StaticTask_t = int;
using portMUX_TYPE = int;
using UBaseType_t = unsigned;
using TickType_t = uint32_t;
using BaseType_t = int;
#define pdTRUE 1
#define pdFALSE 0
#define portMAX_DELAY 0xffffffffu
#define pdMS_TO_TICKS(x) (x)
#define configASSERT(x) (void)(x)
inline int xSemaphoreTake(SemaphoreHandle_t, TickType_t) { return pdTRUE; }
inline int xSemaphoreGive(SemaphoreHandle_t) { return pdTRUE; }
inline SemaphoreHandle_t xSemaphoreCreateMutex() { return reinterpret_cast<void*>(1); }
