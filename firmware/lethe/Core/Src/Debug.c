#include "Debug.h"
#include "main.h"
#include "cmsis_os.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* IMPORTANT: Debug must not share UART4 with the ESP32 command protocol.
   USART2 is assumed to be the ST-Link/VCP debug UART on this board. */
extern UART_HandleTypeDef huart2;

static osMutexId_t debug_uart_mutex = NULL;

void Debug_Init(void)
{
    if (debug_uart_mutex == NULL)
    {
        const osMutexAttr_t attr = { .name = "DebugUartMutex" };
        debug_uart_mutex = osMutexNew(&attr);
    }
}

void Debug_Printf(const char *format, ...)
{
    char message[192];
    va_list args;
    int length;

    if ((LETHE_DEBUG_MODE == 0U) || (format == NULL)) return;

    va_start(args, format);
    length = vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    if (length <= 0) return;
    if ((size_t)length >= sizeof(message)) length = (int)sizeof(message) - 1;

    if ((debug_uart_mutex != NULL) && (osKernelGetState() == osKernelRunning))
    {
        if (osMutexAcquire(debug_uart_mutex, osWaitForever) != osOK) return;
        (void)HAL_UART_Transmit(&huart2, (uint8_t *)message, (uint16_t)length, 500U);
        (void)osMutexRelease(debug_uart_mutex);
    }
    else
    {
        (void)HAL_UART_Transmit(&huart2, (uint8_t *)message, (uint16_t)length, 500U);
    }
}
