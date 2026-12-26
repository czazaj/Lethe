#include "ESP32.h"
#include "Gateway_Handle.h"
#include "Debug.h"
#include "cmsis_os.h"
#include <string.h>

#define ESP32_UART_QUEUE_LENGTH 256U

static UART_HandleTypeDef *esp32_uart = NULL;
static uint8_t esp32_rx_byte;
static osMessageQueueId_t esp32_uart_queue = NULL;
static char esp32_rx_buffer[ESP32_RX_BUFFER_SIZE];
static uint16_t esp32_rx_index;
static uint8_t esp32_dropping_line;

static void ESP32_StartReceive(void)
{
    if (esp32_uart != NULL)
    {
        if (HAL_UART_Receive_IT(esp32_uart, &esp32_rx_byte, 1U) != HAL_OK)
        {
            Debug_Printf("[ESP32] UART receive re-arm failed\r\n");
        }
    }
}

HAL_StatusTypeDef ESP32_Init(UART_HandleTypeDef *huart)
{
    if (huart == NULL)
    {
        return HAL_ERROR;
    }

    esp32_uart = huart;
    esp32_rx_index = 0U;
    esp32_dropping_line = 0U;
    memset(esp32_rx_buffer, 0, sizeof(esp32_rx_buffer));

    if (esp32_uart_queue == NULL)
    {
        esp32_uart_queue = osMessageQueueNew(
            ESP32_UART_QUEUE_LENGTH, sizeof(uint8_t), NULL);
        if (esp32_uart_queue == NULL)
        {
            return HAL_ERROR;
        }
    }
    else
    {
        (void)osMessageQueueReset(esp32_uart_queue);
    }

    if (HAL_UART_Receive_IT(esp32_uart, &esp32_rx_byte, 1U) != HAL_OK)
    {
        return HAL_ERROR;
    }

    Debug_Printf("[ESP32] UART line receiver ready\r\n");
    return HAL_OK;
}

/*
 * A framing, noise or overrun error aborts interrupt reception. Re-arm it, or
 * the link to the ESP32 stays dead until the next reset.
 */
void ESP32_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if ((esp32_uart == NULL) || (huart != esp32_uart))
    {
        return;
    }

    __HAL_UART_CLEAR_OREFLAG(huart); /* also clears FE and NE on STM32F4 */
    esp32_dropping_line = 1U;        /* discard the damaged line */
    (void)HAL_UART_Receive_IT(esp32_uart, &esp32_rx_byte, 1U);
}

/* Called from HAL_UART_RxCpltCallback. Keep interrupt work minimal. */
void ESP32_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if ((esp32_uart == NULL) || (huart != esp32_uart))
    {
        return;
    }

    if (esp32_uart_queue != NULL)
    {
        (void)osMessageQueuePut(esp32_uart_queue, &esp32_rx_byte, 0U, 0U);
    }
    ESP32_StartReceive();
}

void ESP32_SendText(const char *text)
{
    if ((esp32_uart == NULL) || (text == NULL))
    {
        return;
    }

    /* All protocol responses are serialized by the caller's short command path.
       Debug output must use USART2, never this UART. */
    (void)HAL_UART_Transmit(
        esp32_uart, (uint8_t *)text, (uint16_t)strlen(text), 500U);
}

static void ESP32_ProcessByte(uint8_t byte)
{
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
            ESP32_SendText("ERR,LINE_TOO_LONG\r\n");
        }

        esp32_rx_index = 0U;
        esp32_dropping_line = 0U;
        return;
    }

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

void ESP32_Update(void)
{
    uint8_t byte;

    if (esp32_uart_queue == NULL)
    {
        return;
    }

    while (osMessageQueueGet(esp32_uart_queue, &byte, NULL, 0U) == osOK)
    {
        ESP32_ProcessByte(byte);
    }
}
