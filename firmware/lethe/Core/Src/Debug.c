#include "Debug.h"

#include "main.h"
#include "cmsis_os.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* UART4 connects the STM32 to the ESP32 gateway. */
extern UART_HandleTypeDef huart4;

/* Protect debug transmissions from concurrent RTOS tasks. */
static osMutexId_t debug_uart_mutex = NULL;

void Debug_Init(void)
{
    if (debug_uart_mutex == NULL)
    {
        const osMutexAttr_t mutex_attributes = {
            .name = "DebugUartMutex"
        };

        debug_uart_mutex = osMutexNew(&mutex_attributes);
    }
}

void Debug_Printf(const char *format, ...)
{
    char message[192];
    va_list args;

    if ((LETHE_DEBUG_MODE == 0U) || (format == NULL))
    {
        return;
    }

    va_start(args, format);
    int length = vsnprintf(message, sizeof(message), format, args);
    va_end(args);

    if (length <= 0)
    {
        return;
    }

    /* Never transmit beyond the buffer. */
    if ((size_t)length >= sizeof(message))
    {
        length = (int)sizeof(message) - 1;
    }

    /*
     * Before the RTOS starts, initialization is single-threaded.
     * After it starts, serialize debug messages from different tasks.
     */
    if ((debug_uart_mutex != NULL) &&
        (osKernelGetState() == osKernelRunning))
    {
        if (osMutexAcquire(debug_uart_mutex, osWaitForever) != osOK)
        {
            return;
        }

        (void)HAL_UART_Transmit(
            &huart4,
            (uint8_t *)message,
            (uint16_t)length,
            500U
        );

        (void)osMutexRelease(debug_uart_mutex);
    }
    else
    {
        (void)HAL_UART_Transmit(
            &huart4,
            (uint8_t *)message,
            (uint16_t)length,
            500U
        );
    }
}
