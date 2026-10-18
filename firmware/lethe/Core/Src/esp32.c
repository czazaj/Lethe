#include "ESP32.h"
#include "Gateway_Handle.h"
#include "Debug.h"

#include "stm32f4xx_hal.h"
#include "cmsis_os.h"

#include <string.h>
#include <stdio.h>


/* ============================================================================
 * UART
 * ========================================================================== */

extern UART_HandleTypeDef huart4;


/* ============================================================================
 * Configuration
 * ========================================================================== */

/*
 * ESP32 sends commands in the following format:
 *
 *     RGB R=1,G=0,B=1\r\n
 *
 * The queue contains individual received UART bytes.
 */
#define ESP32_UART_QUEUE_LENGTH    128U


/* ============================================================================
 * UART receive
 * ========================================================================== */

/*
 * One byte is received at a time using UART interrupt mode.
 */
static uint8_t esp32_rx_byte;
static uint8_t esp32_dropping_line = 0U;


/* ============================================================================
 * FreeRTOS queue
 * ========================================================================== */

/*
 * UART interrupt -> queue -> ESP32_Update()
 *
 * The UART interrupt does not perform any parsing.
 */
static osMessageQueueId_t esp32_uart_queue = NULL;


/* ============================================================================
 * RGB command buffer
 * ========================================================================== */

static char esp32_rx_buffer[ESP32_RX_BUFFER_SIZE];

static uint16_t esp32_rx_index = 0U;


/* ============================================================================
 * Start UART reception
 * ========================================================================== */

static void ESP32_StartReceive(void)
{
    /*
     * Receive exactly one byte.
     *
     * HAL_UART_RxCpltCallback() will start the next reception.
     */
    (void)HAL_UART_Receive_IT(
        &huart4,
        &esp32_rx_byte,
        1U
    );
}


/* ============================================================================
 * Initialization
 * ========================================================================== */

HAL_StatusTypeDef ESP32_Init(UART_HandleTypeDef *huart)
{
    /*
     * Reset parser.
     */
    esp32_rx_index = 0U;

    memset(
        esp32_rx_buffer,
        0,
        sizeof(esp32_rx_buffer)
    );


    /* ------------------------------------------------------------------------
     * Create UART queue
     * ---------------------------------------------------------------------- */

    if (esp32_uart_queue == NULL)
    {
        esp32_uart_queue = osMessageQueueNew(
            ESP32_UART_QUEUE_LENGTH,
            sizeof(uint8_t),
            NULL
        );

        if (esp32_uart_queue == NULL)
        {
            return HAL_ERROR;
        }
    }
    else
    {
        /*
         * Clear old data if initialization is called again.
         */
        (void)osMessageQueueReset(esp32_uart_queue);
    }


    /* ------------------------------------------------------------------------
     * Start UART reception
     * ---------------------------------------------------------------------- */

    if (HAL_UART_Receive_IT(
            &huart4,
            &esp32_rx_byte,
            1U
        ) != HAL_OK)
    {
        return HAL_ERROR;
    }


    return HAL_OK;
}


/* ============================================================================
 * UART receive callback
 * ========================================================================== */

/*
 * This function is called from the UART interrupt.
 *
 * KEEP THIS FUNCTION SMALL.
 *
 * It only:
 *
 *     1. Puts the received byte into the FreeRTOS queue.
 *     2. Starts receiving the next byte.
 *
 * It does NOT:
 *
 *     - call sscanf()
 *     - call Interface_SetRGB()
 *     - transmit UART data
 *     - process the command
 */

void ESP32_UART_RxCpltCallback(
    UART_HandleTypeDef *huart
)
{
    /*
     * Make absolutely sure this is UART4.
     */
    if (huart != &huart4)
    {
        return;
    }


    /*
     * Put received byte into the queue.
     *
     * Timeout = 0 because this is interrupt context.
     */
    if (esp32_uart_queue != NULL)
    {
        (void)osMessageQueuePut(
            esp32_uart_queue,
            &esp32_rx_byte,
            0U,
            0U
        );
    }


    /*
     * Immediately start receiving the next byte.
     */
    ESP32_StartReceive();
}


/* ============================================================================
 * Process one received byte
 * ========================================================================== */


static void ESP32_ProcessByte(uint8_t byte)
{
    /* Ignore CR in CRLF line endings. */
    if (byte == '\r')
    {
        return;
    }

    if (byte == '\n')
    {
        if (esp32_dropping_line == 0U)
        {
            esp32_rx_buffer[esp32_rx_index] = '\0';

            if (esp32_rx_index > 0U)
            {
                Gateway_HandleCommand(esp32_rx_buffer);
            }
        }
        else
        {
            ESP32_SendText("ERR: COMMAND TOO LONG\r\n");
            Debug_Printf("[ESP32] Discarded overlong command\r\n");
        }

        esp32_rx_index = 0U;
        esp32_dropping_line = 0U;
        return;
    }

    /* Once overflow occurs, discard until the next newline. */
    if (esp32_dropping_line != 0U)
    {
        return;
    }

    if (esp32_rx_index < (ESP32_RX_BUFFER_SIZE - 1U))
    {
        esp32_rx_buffer[esp32_rx_index++] = (char)byte;
    }
    else
    {
        esp32_rx_index = 0U;
        esp32_dropping_line = 1U;
    }
}


/* ============================================================================
 * Update
 * ========================================================================== */

/*
 * Call this periodically from the ESP32 FreeRTOS task.
 *
 * This function does not block.
 */
void ESP32_Update(void)
{
    uint8_t byte;


    /*
     * UART/queue not initialized.
     */
    if (esp32_uart_queue == NULL)
    {
        return;
    }


    /*
     * Process every byte currently waiting in the queue.
     */
    while (osMessageQueueGet(
               esp32_uart_queue,
               &byte,
               NULL,
               0U
           ) == osOK)
    {
        ESP32_ProcessByte(byte);
    }
}

void ESP32_SendText(const char *text)
{
    if (text == NULL)
    {
        return;
    }

    (void)HAL_UART_Transmit(
        &huart4,
        (uint8_t *)text,
        (uint16_t)strlen(text),
        500U
    );
}
