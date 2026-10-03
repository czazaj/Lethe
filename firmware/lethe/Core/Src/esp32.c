#include "esp32.h"
#include "stm32f4xx_hal.h"
#include <string.h>

/* ========================================================================= */
/* Private definitions                                                       */
/* ========================================================================= */

#define ESP32_STATUS_INTERVAL_MS       1000U
#define ESP32_PING_INTERVAL_MS         1000U
#define ESP32_CONNECTION_TIMEOUT_MS    3000U

/* ========================================================================= */
/* UART handle                                                               */
/* ========================================================================= */

extern UART_HandleTypeDef huart4;

/* ========================================================================= */
/* Runtime state                                                             */
/* ========================================================================= */

static FlashConfigData_t *esp32_config = NULL;

static ESP32_LiveData_t esp32_live_data;

static uint8_t uart_rx_byte;

static uint8_t rx_buffer[ESP32_RX_BUFFER_SIZE];

static volatile uint16_t rx_write_index = 0U;
static volatile uint16_t rx_read_index = 0U;

static uint16_t tx_sequence = 0U;

static uint32_t last_status_tick = 0U;
static uint32_t last_ping_tick = 0U;
static uint32_t last_rx_tick = 0U;

static uint8_t wifi_connected = 0U;

/* ========================================================================= */
/* CRC16                                                                     */
/* ========================================================================= */

static uint16_t ESP32_CRC16(
    const uint8_t *data,
    uint16_t length
)
{
    uint16_t crc = 0xFFFFU;

    for (uint16_t i = 0U; i < length; i++)
    {
        crc ^= (uint16_t)data[i] << 8U;

        for (uint8_t bit = 0U; bit < 8U; bit++)
        {
            if ((crc & 0x8000U) != 0U)
            {
                crc = (uint16_t)((crc << 1U) ^ 0x1021U);
            }
            else
            {
                crc <<= 1U;
            }
        }
    }

    return crc;
}

/* ========================================================================= */
/* RX ring buffer                                                             */
/* ========================================================================= */

static void ESP32_RX_PushByte(uint8_t byte)
{
    uint16_t next_index;

    next_index =
        (uint16_t)((rx_write_index + 1U) % ESP32_RX_BUFFER_SIZE);

    if (next_index == rx_read_index)
    {
        return;
    }

    rx_buffer[rx_write_index] = byte;

    rx_write_index = next_index;
}

static uint8_t ESP32_RX_Available(void)
{
    return
        (rx_read_index != rx_write_index) ? 1U : 0U;
}

static uint8_t ESP32_RX_GetByte(uint8_t *byte)
{
    if (byte == NULL)
    {
        return 0U;
    }

    if (!ESP32_RX_Available())
    {
        return 0U;
    }

    *byte = rx_buffer[rx_read_index];

    rx_read_index =
        (uint16_t)((rx_read_index + 1U) %
                   ESP32_RX_BUFFER_SIZE);

    return 1U;
}

/* ========================================================================= */
/* UART receive                                                               */
/* ========================================================================= */

static void ESP32_StartReceive(void)
{
    (void)HAL_UART_Receive_IT(
        &huart4,
        &uart_rx_byte,
        1U
    );
}

/* ========================================================================= */
/* Frame transmission                                                        */
/* ========================================================================= */

static HAL_StatusTypeDef ESP32_SendFrame(
    ESP32_MessageType_t type,
    const uint8_t *payload,
    uint16_t payload_length
)
{
    uint8_t frame[
        2U +
        1U +
        1U +
        2U +
        2U +
        ESP32_MAX_PAYLOAD_SIZE +
        2U
    ];

    uint16_t index = 0U;
    uint16_t crc;
    uint16_t sequence;

    if (payload_length > ESP32_MAX_PAYLOAD_SIZE)
    {
        return HAL_ERROR;
    }

    if ((payload_length > 0U) && (payload == NULL))
    {
        return HAL_ERROR;
    }

    sequence = tx_sequence++;

    frame[index++] = ESP32_FRAME_SOF1;
    frame[index++] = ESP32_FRAME_SOF2;

    frame[index++] = ESP32_PROTOCOL_VERSION;
    frame[index++] = (uint8_t)type;

    frame[index++] =
        (uint8_t)(payload_length & 0xFFU);

    frame[index++] =
        (uint8_t)(payload_length >> 8U);

    frame[index++] =
        (uint8_t)(sequence & 0xFFU);

    frame[index++] =
        (uint8_t)(sequence >> 8U);

    if (payload_length > 0U)
    {
        memcpy(
            &frame[index],
            payload,
            payload_length
        );

        index += payload_length;
    }

    crc = ESP32_CRC16(
        &frame[2],
        (uint16_t)(index - 2U)
    );

    frame[index++] =
        (uint8_t)(crc & 0xFFU);

    frame[index++] =
        (uint8_t)(crc >> 8U);

    return HAL_UART_Transmit(
        &huart4,
        frame,
        index,
        100U
    );
}

/* ========================================================================= */
/* Send status                                                                */
/* ========================================================================= */

HAL_StatusTypeDef ESP32_SendStatus(void)
{
    ESP32_StatusPayload_t payload;

    memset(
        &payload,
        0,
        sizeof(payload)
    );

    if (esp32_config != NULL)
    {
        memcpy(
            &payload.config,
            esp32_config,
            sizeof(FlashConfigData_t)
        );
    }

    memcpy(
        &payload.live,
        &esp32_live_data,
        sizeof(ESP32_LiveData_t)
    );

    payload.wifi_connected = wifi_connected;

    return ESP32_SendFrame(
        ESP32_MSG_STATUS,
        (const uint8_t *)&payload,
        (uint16_t)sizeof(payload)
    );
}

/* ========================================================================= */
/* Send configuration                                                        */
/* ========================================================================= */

HAL_StatusTypeDef ESP32_SendConfig(void)
{
    if (esp32_config == NULL)
    {
        return HAL_ERROR;
    }

    return ESP32_SendFrame(
        ESP32_MSG_CONFIG,
        (const uint8_t *)esp32_config,
        (uint16_t)sizeof(FlashConfigData_t)
    );
}

/* ========================================================================= */
/* Send ping                                                                  */
/* ========================================================================= */

HAL_StatusTypeDef ESP32_SendPing(void)
{
    return ESP32_SendFrame(
        ESP32_MSG_PING,
        NULL,
        0U
    );
}

/* ========================================================================= */
/* Process SET_CONFIG                                                        */
/* ========================================================================= */

static void ESP32_ProcessSetConfig(
    const uint8_t *payload,
    uint16_t length
)
{
    FlashConfigData_t new_config;

    if (esp32_config == NULL)
    {
        return;
    }

    if (payload == NULL)
    {
        return;
    }

    if (length != sizeof(FlashConfigData_t))
    {
        return;
    }

    memcpy(
        &new_config,
        payload,
        sizeof(new_config)
    );

    if (!Flash_Config_IsValid(&new_config))
    {
        return;
    }

    if (Flash_Config_Save(&new_config) != HAL_OK)
    {
        return;
    }

    memcpy(
        esp32_config,
        &new_config,
        sizeof(FlashConfigData_t)
    );
}

/* ========================================================================= */
/* Process SET_LED                                                           */
/* ========================================================================= */

static void ESP32_ProcessSetLED(
    const uint8_t *payload,
    uint16_t length
)
{
    ESP32_SetLED_t command;

    FlashConfigData_t new_config;

    if (esp32_config == NULL)
    {
        return;
    }

    if (payload == NULL)
    {
        return;
    }

    if (length != sizeof(ESP32_SetLED_t))
    {
        return;
    }

    memcpy(
        &command,
        payload,
        sizeof(command)
    );

    if (command.channel >= LETHE_MAX_LED_CHANNELS)
    {
        return;
    }

    if (command.enabled > 1U)
    {
        return;
    }

    if (command.target_percent > 100U)
    {
        return;
    }

    if (command.rise_start_minute >= 1440U)
    {
        return;
    }

    if (command.fall_start_minute >= 1440U)
    {
        return;
    }

    if (command.rise_duration_minutes > 1440U)
    {
        return;
    }

    if (command.fall_duration_minutes > 1440U)
    {
        return;
    }

    memcpy(
        &new_config,
        esp32_config,
        sizeof(new_config)
    );

    new_config.led.channel[command.channel].enabled =
        command.enabled;

    new_config.led.channel[command.channel].target_percent =
        command.target_percent;

    new_config.led.channel[command.channel].rise_start_minute =
        command.rise_start_minute;

    new_config.led.channel[command.channel].rise_duration_minutes =
        command.rise_duration_minutes;

    new_config.led.channel[command.channel].fall_start_minute =
        command.fall_start_minute;

    new_config.led.channel[command.channel].fall_duration_minutes =
        command.fall_duration_minutes;

    if (Flash_Config_Save(&new_config) != HAL_OK)
    {
        return;
    }

    memcpy(
        esp32_config,
        &new_config,
        sizeof(new_config)
    );
}

/* ========================================================================= */
/* Process SET_TEMPERATURE                                                    */
/* ========================================================================= */

static void ESP32_ProcessSetTemperature(
    const uint8_t *payload,
    uint16_t length
)
{
    ESP32_SetTemperature_t command;

    FlashConfigData_t new_config;

    if (esp32_config == NULL)
    {
        return;
    }

    if (payload == NULL)
    {
        return;
    }

    if (length != sizeof(ESP32_SetTemperature_t))
    {
        return;
    }

    memcpy(
        &command,
        payload,
        sizeof(command)
    );

    if (command.sensor > 3U)
    {
        return;
    }

    if ((command.target_c10 < -400) ||
        (command.target_c10 > 1000))
    {
        return;
    }

    memcpy(
        &new_config,
        esp32_config,
        sizeof(new_config)
    );

    switch (command.sensor)
    {
        case 0U:
            new_config.temperature.lamp1_target_c10 =
                command.target_c10;
            break;

        case 1U:
            new_config.temperature.lamp2_target_c10 =
                command.target_c10;
            break;

        case 2U:
            new_config.temperature.pcb_target_c10 =
                command.target_c10;
            break;

        case 3U:
            new_config.temperature.terrarium_target_c10 =
                command.target_c10;
            break;

        default:
            return;
    }

    if (Flash_Config_Save(&new_config) != HAL_OK)
    {
        return;
    }

    memcpy(
        esp32_config,
        &new_config,
        sizeof(new_config)
    );
}

/* ========================================================================= */
/* Process connection status                                                  */
/* ========================================================================= */

static void ESP32_ProcessConnectionStatus(
    const uint8_t *payload,
    uint16_t length
)
{
    ESP32_ConnectionStatusPayload_t status;

    if (payload == NULL)
    {
        return;
    }

    if (length != sizeof(status))
    {
        return;
    }

    memcpy(
        &status,
        payload,
        sizeof(status)
    );

    wifi_connected =
        (status.wifi_connected != 0U) ? 1U : 0U;
}

/* ========================================================================= */
/* Process received frame                                                     */
/* ========================================================================= */

static void ESP32_ProcessFrame(
    uint8_t type,
    const uint8_t *payload,
    uint16_t length
)
{
    switch ((ESP32_MessageType_t)type)
    {
        case ESP32_MSG_SET_CONFIG:

            ESP32_ProcessSetConfig(
                payload,
                length
            );

            break;

        case ESP32_MSG_SET_LED:

            ESP32_ProcessSetLED(
                payload,
                length
            );

            break;

        case ESP32_MSG_SET_TEMPERATURE:

            ESP32_ProcessSetTemperature(
                payload,
                length
            );

            break;

        case ESP32_MSG_CONNECTION_STATUS:

            ESP32_ProcessConnectionStatus(
                payload,
                length
            );

            break;

        case ESP32_MSG_PONG:

            /*
             * A valid PONG confirms that the ESP32
             * received our heartbeat and answered it.
             */

            break;

        case ESP32_MSG_PING:

            /*
             * Also support ESP32 -> STM32 heartbeat.
             */

            (void)ESP32_SendFrame(
                ESP32_MSG_PONG,
                NULL,
                0U
            );

            break;

        default:

            break;
    }
}

/* ========================================================================= */
/* Frame parser                                                               */
/* ========================================================================= */

typedef enum
{
    ESP32_RX_WAIT_SOF1 = 0U,
    ESP32_RX_WAIT_SOF2,
    ESP32_RX_VERSION,
    ESP32_RX_TYPE,
    ESP32_RX_LENGTH_LOW,
    ESP32_RX_LENGTH_HIGH,
    ESP32_RX_SEQUENCE_LOW,
    ESP32_RX_SEQUENCE_HIGH,
    ESP32_RX_PAYLOAD,
    ESP32_RX_CRC_LOW,
    ESP32_RX_CRC_HIGH

} ESP32_RX_State_t;

static ESP32_RX_State_t rx_state =
    ESP32_RX_WAIT_SOF1;

static uint8_t rx_version;
static uint8_t rx_type;

static uint16_t rx_length;
static uint16_t rx_sequence;
static uint16_t rx_payload_index;
static uint16_t rx_received_crc;

static uint8_t rx_payload[
    ESP32_MAX_PAYLOAD_SIZE
];

/* ========================================================================= */
/* Parse one byte                                                             */
/* ========================================================================= */

static void ESP32_ParseByte(uint8_t byte)
{
    switch (rx_state)
    {
        case ESP32_RX_WAIT_SOF1:

            if (byte == ESP32_FRAME_SOF1)
            {
                rx_state =
                    ESP32_RX_WAIT_SOF2;
            }

            break;

        case ESP32_RX_WAIT_SOF2:

            if (byte == ESP32_FRAME_SOF2)
            {
                rx_state =
                    ESP32_RX_VERSION;
            }
            else if (byte == ESP32_FRAME_SOF1)
            {
                rx_state =
                    ESP32_RX_WAIT_SOF2;
            }
            else
            {
                rx_state =
                    ESP32_RX_WAIT_SOF1;
            }

            break;

        case ESP32_RX_VERSION:

            rx_version = byte;

            if (rx_version != ESP32_PROTOCOL_VERSION)
            {
                rx_state =
                    ESP32_RX_WAIT_SOF1;
            }
            else
            {
                rx_state =
                    ESP32_RX_TYPE;
            }

            break;

        case ESP32_RX_TYPE:

            rx_type = byte;

            rx_state =
                ESP32_RX_LENGTH_LOW;

            break;

        case ESP32_RX_LENGTH_LOW:

            rx_length = byte;

            rx_state =
                ESP32_RX_LENGTH_HIGH;

            break;

        case ESP32_RX_LENGTH_HIGH:

            rx_length |=
                (uint16_t)byte << 8U;

            if (rx_length > ESP32_MAX_PAYLOAD_SIZE)
            {
                rx_state =
                    ESP32_RX_WAIT_SOF1;
            }
            else
            {
                rx_payload_index = 0U;

                rx_state =
                    ESP32_RX_SEQUENCE_LOW;
            }

            break;

        case ESP32_RX_SEQUENCE_LOW:

            rx_sequence = byte;

            rx_state =
                ESP32_RX_SEQUENCE_HIGH;

            break;

        case ESP32_RX_SEQUENCE_HIGH:

            rx_sequence |=
                (uint16_t)byte << 8U;

            if (rx_length == 0U)
            {
                rx_state =
                    ESP32_RX_CRC_LOW;
            }
            else
            {
                rx_state =
                    ESP32_RX_PAYLOAD;
            }

            break;

        case ESP32_RX_PAYLOAD:

            rx_payload[rx_payload_index++] =
                byte;

            if (rx_payload_index >= rx_length)
            {
                rx_state =
                    ESP32_RX_CRC_LOW;
            }

            break;

        case ESP32_RX_CRC_LOW:

            rx_received_crc = byte;

            rx_state =
                ESP32_RX_CRC_HIGH;

            break;

        case ESP32_RX_CRC_HIGH:
        {
            uint16_t calculated_crc;

            uint8_t crc_buffer[
                1U +
                1U +
                2U +
                2U +
                ESP32_MAX_PAYLOAD_SIZE
            ];

            uint16_t index = 0U;

            rx_received_crc |=
                (uint16_t)byte << 8U;

            crc_buffer[index++] =
                rx_version;

            crc_buffer[index++] =
                rx_type;

            crc_buffer[index++] =
                (uint8_t)(rx_length & 0xFFU);

            crc_buffer[index++] =
                (uint8_t)(rx_length >> 8U);

            crc_buffer[index++] =
                (uint8_t)(rx_sequence & 0xFFU);

            crc_buffer[index++] =
                (uint8_t)(rx_sequence >> 8U);

            if (rx_length > 0U)
            {
                memcpy(
                    &crc_buffer[index],
                    rx_payload,
                    rx_length
                );

                index += rx_length;
            }

            calculated_crc =
                ESP32_CRC16(
                    crc_buffer,
                    index
                );

            if (calculated_crc == rx_received_crc)
            {
                /*
                 * Only valid frames count as communication.
                 */

                last_rx_tick =
                    HAL_GetTick();

                ESP32_ProcessFrame(
                    rx_type,
                    rx_payload,
                    rx_length
                );
            }

            rx_state =
                ESP32_RX_WAIT_SOF1;

            break;
        }

        default:

            rx_state =
                ESP32_RX_WAIT_SOF1;

            break;
    }
}

/* ========================================================================= */
/* Initialization                                                             */
/* ========================================================================= */

HAL_StatusTypeDef ESP32_Init(
    FlashConfigData_t *config
)
{
    if (config == NULL)
    {
        return HAL_ERROR;
    }

    esp32_config = config;

    memset(
        &esp32_live_data,
        0,
        sizeof(esp32_live_data)
    );

    rx_write_index = 0U;
    rx_read_index = 0U;

    rx_state =
        ESP32_RX_WAIT_SOF1;

    tx_sequence = 0U;

    wifi_connected = 0U;

    last_rx_tick = 0U;

    /*
     * ESP32 power:
     *
     * EN_5V_CON_A = PD3
     */

    HAL_GPIO_WritePin(
        GPIOD,
        GPIO_PIN_3,
        GPIO_PIN_SET
    );

    last_status_tick =
        HAL_GetTick();

    last_ping_tick =
        HAL_GetTick();

    ESP32_StartReceive();

    return HAL_OK;
}

/* ========================================================================= */
/* Main update                                                                */
/* ========================================================================= */

void ESP32_Update(void)
{
    uint8_t byte;
    uint32_t now;

    while (ESP32_RX_GetByte(&byte))
    {
        ESP32_ParseByte(byte);
    }

    now = HAL_GetTick();

    esp32_live_data.uptime_seconds =
        now / 1000U;

    /*
     * Send heartbeat periodically.
     */

    if ((now - last_ping_tick) >=
        ESP32_PING_INTERVAL_MS)
    {
        last_ping_tick = now;

        (void)ESP32_SendPing();
    }

    /*
     * UART connection timeout.
     */

    if ((last_rx_tick == 0U) ||
        ((now - last_rx_tick) >
         ESP32_CONNECTION_TIMEOUT_MS))
    {
        wifi_connected = 0U;
    }

    /*
     * Periodic status.
     */

    if ((now - last_status_tick) >=
        ESP32_STATUS_INTERVAL_MS)
    {
        last_status_tick = now;

        (void)ESP32_SendStatus();
    }
}

/* ========================================================================= */
/* Connection state API                                                       */
/* ========================================================================= */

uint8_t ESP32_IsConnected(void)
{
    uint32_t now = HAL_GetTick();

    if (last_rx_tick == 0U)
    {
        return 0U;
    }

    if ((now - last_rx_tick) >
        ESP32_CONNECTION_TIMEOUT_MS)
    {
        return 0U;
    }

    return 1U;
}

uint8_t ESP32_IsWiFiConnected(void)
{
    if (!ESP32_IsConnected())
    {
        return 0U;
    }

    return wifi_connected;
}

/* ========================================================================= */
/* Live data API                                                              */
/* ========================================================================= */

void ESP32_SetLEDBrightness(
    uint8_t channel,
    uint8_t brightness_percent
)
{
    if (channel >= LETHE_MAX_LED_CHANNELS)
    {
        return;
    }

    if (brightness_percent > 100U)
    {
        brightness_percent = 100U;
    }

    esp32_live_data.led_brightness[channel] =
        brightness_percent;
}

void ESP32_SetVoltage(
		Voltage_Rail_t rail,
    uint16_t voltage_mv
)
{
    if (rail >= LETHE_RAIL_COUNT)
    {
        return;
    }

    esp32_live_data.voltage_mv[rail] =
        voltage_mv;
}

void ESP32_SetTemperature(
    uint8_t sensor,
    int16_t temperature_c10
)
{
    if (sensor >= 4U)
    {
        return;
    }

    esp32_live_data.temperature_c10[sensor] =
        temperature_c10;
}

void ESP32_SetWaterState(
    uint8_t actuator,
    uint8_t state
)
{
    if (actuator >= LETHE_MAX_WATER_ACTUATORS)
    {
        return;
    }

    esp32_live_data.water_state[actuator] =
        (state != 0U) ? 1U : 0U;
}

void ESP32_SetActiveFaultCount(
    uint8_t count
)
{
    esp32_live_data.active_fault_count =
        count;
}

uint32_t ESP32_GetUptimeSeconds(void)
{
    return HAL_GetTick() / 1000U;
}

/* ========================================================================= */
/* UART callback                                                              */
/* ========================================================================= */

void ESP32_UART_RxCpltCallback(
    UART_HandleTypeDef *huart
)
{
    if (huart == &huart4)
    {
        ESP32_RX_PushByte(
            uart_rx_byte
        );

        ESP32_StartReceive();
    }
}

/* ========================================================================= */
/* UART error callback                                                       */
/* ========================================================================= */

void ESP32_UART_ErrorCallback(
    UART_HandleTypeDef *huart
)
{
    if (huart != &huart4)
    {
        return;
    }

    /*
     * Discard the currently incomplete frame.
     * The next valid frame will start a fresh parser.
     */

    rx_state =
        ESP32_RX_WAIT_SOF1;

    rx_payload_index = 0U;

    (void)HAL_UART_AbortReceive_IT(huart);

    ESP32_StartReceive();
}
