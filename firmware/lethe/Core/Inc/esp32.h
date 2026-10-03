#ifndef ESP32_H
#define ESP32_H

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"
#include "FRAM_config.h"
#include <stdint.h>

/* ========================================================================= */
/* Protocol configuration                                                    */
/* ========================================================================= */

#define ESP32_FRAME_SOF1             0xAAU
#define ESP32_FRAME_SOF2             0x55U
#define ESP32_PROTOCOL_VERSION       1U

#define ESP32_RX_BUFFER_SIZE         1024U
#define ESP32_MAX_PAYLOAD_SIZE       512U

/* ========================================================================= */
/* Message types                                                             */
/* ========================================================================= */

typedef enum
{
    ESP32_MSG_STATUS = 0x01U,
    ESP32_MSG_CONFIG,
    ESP32_MSG_SET_CONFIG,
    ESP32_MSG_SET_LED,
    ESP32_MSG_SET_TEMPERATURE,
    ESP32_MSG_PING,
    ESP32_MSG_PONG,
    ESP32_MSG_CONNECTION_STATUS

} ESP32_MessageType_t;

/* ========================================================================= */
/* ESP32 live data                                                           */
/* ========================================================================= */

typedef struct
{
    uint8_t  led_brightness[LETHE_MAX_LED_CHANNELS];

    uint16_t voltage_mv[LETHE_RAIL_COUNT];

    int16_t  temperature_c10[4];

    uint8_t  water_state[LETHE_MAX_WATER_ACTUATORS];

    uint8_t  active_fault_count;

    uint32_t uptime_seconds;

} ESP32_LiveData_t;

/* ========================================================================= */
/* SET LED command                                                           */
/* ========================================================================= */

typedef struct
{
    uint8_t  channel;
    uint8_t  enabled;

    uint8_t  target_percent;

    uint16_t rise_start_minute;
    uint16_t rise_duration_minutes;

    uint16_t fall_start_minute;
    uint16_t fall_duration_minutes;

} ESP32_SetLED_t;

/* ========================================================================= */
/* SET TEMPERATURE command                                                    */
/* ========================================================================= */

typedef struct
{
    uint8_t sensor;

    int16_t target_c10;

} ESP32_SetTemperature_t;

/* ========================================================================= */
/* Connection status                                                         */
/* ========================================================================= */

typedef struct
{
    uint8_t wifi_connected;

} ESP32_ConnectionStatusPayload_t;

/* ========================================================================= */
/* Status payload                                                            */
/* ========================================================================= */

typedef struct
{
    FlashConfigData_t config;

    ESP32_LiveData_t live;

    uint8_t wifi_connected;

} ESP32_StatusPayload_t;

/* ========================================================================= */
/* Public initialization / update                                            */
/* ========================================================================= */

HAL_StatusTypeDef ESP32_Init(FlashConfigData_t *config);

void ESP32_Update(void);

/* ========================================================================= */
/* Transmission                                                              */
/* ========================================================================= */

HAL_StatusTypeDef ESP32_SendStatus(void);

HAL_StatusTypeDef ESP32_SendConfig(void);

HAL_StatusTypeDef ESP32_SendPing(void);

/* ========================================================================= */
/* Connection state                                                          */
/* ========================================================================= */

uint8_t ESP32_IsConnected(void);

uint8_t ESP32_IsWiFiConnected(void);

/* ========================================================================= */
/* Live data API                                                             */
/* ========================================================================= */

void ESP32_SetLEDBrightness(
    uint8_t channel,
    uint8_t brightness_percent
);

void ESP32_SetVoltage(
		Voltage_Rail_t rail,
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

uint32_t ESP32_GetUptimeSeconds(void);

/* ========================================================================= */
/* HAL UART callbacks                                                        */
/* ========================================================================= */

void ESP32_UART_RxCpltCallback(
    UART_HandleTypeDef *huart
);

void ESP32_UART_ErrorCallback(
    UART_HandleTypeDef *huart
);

#ifdef __cplusplus
}
#endif

#endif /* ESP32_H */
