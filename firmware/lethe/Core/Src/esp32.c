#include "ESP32.h"
#include "Interface.h"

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

HAL_StatusTypeDef ESP32_Init(void)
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
    /* ------------------------------------------------------------------------
     * Ignore carriage return
     * ---------------------------------------------------------------------- */

    if (byte == '\r')
    {
        return;
    }


    /* ------------------------------------------------------------------------
     * End of command
     * ---------------------------------------------------------------------- */

    if (byte == '\n')
    {
        unsigned int r = 0U;
        unsigned int g = 0U;
        unsigned int b = 0U;

        /*
         * Terminate the received string.
         */
        esp32_rx_buffer[esp32_rx_index] = '\0';


        /*
         * Parse the exact same command format as the old working code:
         *
         *     RGB R=1,G=0,B=1
         */
        int result = sscanf(
            esp32_rx_buffer,
            "RGB R=%u,G=%u,B=%u",
            &r,
            &g,
            &b
        );


        if (result == 3)
        {
            /*
             * Convert to simple ON/OFF.
             *
             *     0 = OFF
             *     non-zero = ON
             */
            uint8_t red =
                (r != 0U) ? 1U : 0U;

            uint8_t green =
                (g != 0U) ? 1U : 0U;

            uint8_t blue =
                (b != 0U) ? 1U : 0U;


            /*
             * Interface handles the actual RGB hardware.
             *
             *     0 = OFF
             *     1 = FULL ON
             */
            Interface_SetRGB(
                red,
                green,
                blue
            );


            /*
             * Send confirmation to ESP32.
             *
             * This is now running from the FreeRTOS task,
             * NOT from interrupt context.
             */
            char ack[64];

            snprintf(
                ack,
                sizeof(ack),
                "ACK: RGB R=%u,G=%u,B=%u\r\n",
                red,
                green,
                blue
            );

            (void)HAL_UART_Transmit(
                &huart4,
                (uint8_t *)ack,
                strlen(ack),
                100U
            );
        }
        else
        {
            /*
             * Invalid command.
             */
            const char error[] =
                "ERR: INVALID RGB COMMAND\r\n";

            (void)HAL_UART_Transmit(
                &huart4,
                (uint8_t *)error,
                sizeof(error) - 1U,
                100U
            );
        }


        /*
         * Clear command buffer and prepare for the next command.
         */
        esp32_rx_index = 0U;

        memset(
            esp32_rx_buffer,
            0,
            sizeof(esp32_rx_buffer)
        );

        return;
    }


    /* ------------------------------------------------------------------------
     * Normal character
     * ---------------------------------------------------------------------- */

    if (esp32_rx_index <
        (ESP32_RX_BUFFER_SIZE - 1U))
    {
        esp32_rx_buffer[
            esp32_rx_index++
        ] = (char)byte;
    }
    else
    {
        /*
         * Buffer overflow.
         *
         * Discard the incomplete command.
         */
        esp32_rx_index = 0U;

        memset(
            esp32_rx_buffer,
            0,
            sizeof(esp32_rx_buffer)
        );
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
