#ifndef ESP32_H
#define ESP32_H

#include "stm32f4xx_hal.h"
#include <stdint.h>

#define ESP32_RX_BUFFER_SIZE 192U

HAL_StatusTypeDef ESP32_Init(UART_HandleTypeDef *huart);
void ESP32_Update(void);
void ESP32_SendText(const char *text);
void ESP32_UART_ErrorCallback(UART_HandleTypeDef *huart);
void ESP32_UART_RxCpltCallback(UART_HandleTypeDef *huart);

#endif
