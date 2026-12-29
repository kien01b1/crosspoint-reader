#pragma once
#include "FreeRTOS.h"
inline void vTaskDelay(uint32_t) {}
inline TaskHandle_t xTaskGetCurrentTaskHandle() { return nullptr; }
