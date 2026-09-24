#ifndef ESP32_H
#define ESP32_H

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"
#include "flash_config.h"

#include <stdint.h>

/* ========================================================================= */
/* ESP32 hardware                                                            */
/* ========================================================================= */

/*
 * ESP32-C3-Zero Mini WiFi+
 *
 * UART4:
 * PA11 -> RX
 * PD10 -> TX
 *
 * ESP32 power:
 * EN_5V_CON_A -> PD3
 */

#define ESP32_UART                  huart4

#define ESP32_POWER_GPIO_Port      GPIOD
#define ESP32_POWER_Pin            GPIO_PIN_3


/* ========================================================================= */
/* UART protocol                                                             */
/* ========================================================================= */

/*
 * Frame:
 *
 * +--------+--------+---------+---------+---------+---------+---------+
 * | SOF1   | SOF2   | VERSION | TYPE    | LENGTH  | SEQ     | PAYLOAD |
 * | 0xA5   | 0x5A   | 1 byte  | 1 byte  | 2 bytes | 2 bytes | N bytes |
 * +--------+--------+---------+---------+---------+---------+---------+
 *                                                               |
 *                                                               v
 *                                                          CRC16 2 bytes
 *
 * All multi-byte integers are little-endian because both sides are
 * STM32/ESP32 systems.
 */

#define ESP32_FRAME_SOF1             0xA5U
#define ESP32_FRAME_SOF2             0x5AU

#define ESP32_PROTOCOL_VERSION       1U

#define ESP32_MAX_PAYLOAD_SIZE       512U
#define ESP32_RX_BUFFER_SIZE         1024U


/* ========================================================================= */
/* Message types                                                             */
/* ========================================================================= */

typedef enum
{
    ESP32_MSG_STATUS             = 0x01U,
    ESP32_MSG_CONFIG             = 0x02U,
    ESP32_MSG_SET_CONFIG         = 0x03U,

    ESP32_MSG_SET_LED            = 0x10U,
    ESP32_MSG_SET_WATER          = 0x11U,
    ESP32_MSG_SET_TEMPERATURE    = 0x12U,

    ESP32_MSG_TIME               = 0x20U,

    ESP32_MSG_PING               = 0x30U,
    ESP32_MSG_PONG               = 0x31U,

    ESP32_MSG_ACK                = 0x40U,
    ESP32_MSG_ERROR              = 0x41U

} ESP32_MessageType_t;


/* ========================================================================= */
/* Live data                                                                 */
/* ========================================================================= */

/*
 * This structure contains values which change during normal operation.
 *
 * Controllers update this structure through the ESP32_Set...() functions.
 *
 * Nothing here is written to FRAM automatically.
 */

typedef struct
{
    /* Current LED brightness, 0-100 %. */
    uint8_t led_brightness[LETHE_MAX_LED_CHANNELS];

    /* Current measured rail voltages. */
    uint16_t voltage_mv[LETHE_RAIL_COUNT];

    /*
     * Current temperatures.
     *
     * Stored as 0.1 °C.
     *
     * Example:
     * 250 = 25.0 °C
     */
    int16_t temperature_c10[4];

    /*
     * Current water actuator states.
     *
     * 0 = OFF
     * 1 = ON
     *
     * Index:
     * 0 = sprinklers
     * 1 = waterfall
     * 2 = mist
     */
    uint8_t water_state[LETHE_MAX_WATER_ACTUATORS];

    /*
     * Number of currently active voltage faults.
     */
    uint8_t active_fault_count;

    /*
     * STM32 uptime in seconds.
     */
    uint32_t uptime_seconds;

} ESP32_LiveData_t;


/* ========================================================================= */
/* Status payload                                                             */
/* ========================================================================= */

/*
 * This is what the STM32 sends periodically to the ESP32.
 *
 * It contains:
 *
 * - complete current configuration
 * - current live values
 *
 * The configuration is NOT read from FRAM here.
 * It comes from the RAM copy already used by the rest of the firmware.
 */

typedef struct
{
    FlashConfigData_t config;

    ESP32_LiveData_t live;

} ESP32_StatusPayload_t;


/* ========================================================================= */
/* Incoming command payloads                                                  */
/* ========================================================================= */

/*
 * Change one LED configuration channel.
 *
 * This is intentionally kept separate from the whole configuration packet.
 *
 * The ESP32 will eventually be able to send this directly when the user
 * changes one LED setting.
 */

typedef struct
{
    uint8_t channel;

    uint8_t enabled;

    uint8_t target_brightness;

    uint16_t rise_start_minute;

    uint16_t rise_duration_minutes;

    uint16_t fall_start_minute;

    uint16_t fall_duration_minutes;

} ESP32_SetLED_t;


/*
 * Set a temperature target.
 *
 * sensor:
 *
 * 0 = Lamp1
 * 1 = Lamp2
 * 2 = PCB
 * 3 = Terrarium
 *
 * temperature is 0.1 °C.
 */

typedef struct
{
    uint8_t sensor;

    int16_t target_c10;

} ESP32_SetTemperature_t;


/* ========================================================================= */
/* Public API                                                                */
/* ========================================================================= */

/*
 * Initialize ESP32 communication.
 *
 * Must be called AFTER MX_UART4_Init().
 *
 * This function:
 *
 * - enables ESP32 5 V power
 * - clears communication state
 * - starts UART receive interrupt
 */
HAL_StatusTypeDef ESP32_Init(
    FlashConfigData_t *config
);


/*
 * Main ESP32 communication update.
 *
 * Call this continuously from the main loop.
 *
 * It:
 *
 * - processes received UART data
 * - handles received commands
 * - sends status once per second
 */
void ESP32_Update(void);


/* ========================================================================= */
/* Live data update API                                                      */
/* ========================================================================= */

void ESP32_SetLEDBrightness(
    uint8_t channel,
    uint8_t brightness_percent
);

void ESP32_SetVoltage(
    FlashConfig_VoltageRail_t rail,
    uint16_t voltage_mv
);

void ESP32_SetTemperature(
    uint8_t sensor,
    int16_t temperature_c10
);

void ESP32_SetWaterState(
    uint8_t actuator,
    uint8_t state
);

void ESP32_SetActiveFaultCount(
    uint8_t count
);


/*
 * Recalculate/update uptime.
 *
 * Normally ESP32_Update() does this automatically.
 */
uint32_t ESP32_GetUptimeSeconds(void);


/* ========================================================================= */
/* UART receive callback                                                     */
/* ========================================================================= */

/*
 * Call this from HAL_UART_RxCpltCallback() in main.c.
 *
 * Example:
 *
 * void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
 * {
 *     ESP32_UART_RxCpltCallback(huart);
 * }
 */
void ESP32_UART_RxCpltCallback(
    UART_HandleTypeDef *huart
);


/* ========================================================================= */
/* Manual communication functions                                            */
/* ========================================================================= */

HAL_StatusTypeDef ESP32_SendStatus(void);

HAL_StatusTypeDef ESP32_SendConfig(void);

HAL_StatusTypeDef ESP32_SendPing(void);


#ifdef __cplusplus
}
#endif

#endif /* ESP32_H */
