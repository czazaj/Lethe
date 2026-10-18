
#ifndef ESP32_H
#define ESP32_H

#include "stm32f4xx_hal.h"
#include <stdint.h>

/* UART receive buffer / message handling. */
#define ESP32_RX_BUFFER_SIZE 128U

/* Initialize the gateway communication using the selected STM32 UART. */
HAL_StatusTypeDef ESP32_Init(UART_HandleTypeDef *huart);

/* FreeRTOS task: handles gateway communication and health checks. */
void ESP32_Task(void *argument);
void ESP32_Update(void);
void ESP32_SendText(const char *text);
/* Called from HAL_UART_RxCpltCallback() in main.c. */
void ESP32_UART_RxCpltCallback(UART_HandleTypeDef *huart);
#endif /* ESP32_H */
