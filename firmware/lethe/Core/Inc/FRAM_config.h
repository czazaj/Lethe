#ifndef FRAM_CONFIG_H
#define FRAM_CONFIG_H

#include "main.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FRAM_SIZE_BYTES             8192U

#define FRAM_CS_GPIO_Port           GPIOE
#define FRAM_CS_Pin                 GPIO_PIN_2

#define FRAM_POWER_GPIO_Port        GPIOD
#define FRAM_POWER_Pin              GPIO_PIN_2

#define LETHE_LED_CHANNELS          6U
#define LETHE_WATER_CHANNELS        3U
#define LETHE_RAILS                 8U
#define LETHE_MAX_WATER_EVENTS      3U

#define FRAM_CONFIG_MAGIC           0x4C455448UL
#define FRAM_CONFIG_VERSION         4U

#define FRAM_DEFAULT_CONFIG_ADDRESS 0x0000U
#define FRAM_USER_CONFIG_ADDRESS    0x0200U
#define FRAM_CONFIG_SLOT_SIZE       0x0200U

#define FRAM_MESSAGE_SIZE           48U

typedef enum
{
    LETHE_LED_WHITE = 0,
    LETHE_LED_RED,
    LETHE_LED_GREEN,
    LETHE_LED_BLUE,
    LETHE_LED_EXTRA_1,
    LETHE_LED_EXTRA_2
} FlashConfig_LED_Index_t;

typedef struct
{
    uint8_t enabled;
    uint8_t target_percent;
    uint16_t rise_start_minute;
    uint16_t rise_duration_minutes;
    uint16_t fall_start_minute;
    uint16_t fall_duration_minutes;
} FlashConfig_LED_Channel_t;

typedef struct
{
    FlashConfig_LED_Channel_t channel[LETHE_LED_CHANNELS];
} FlashConfig_LED_t;

typedef struct
{
    uint8_t enabled;
    uint16_t start_minute;
    uint16_t duration_minutes;
} FlashConfig_WaterEvent_t;

typedef struct
{
    FlashConfig_WaterEvent_t event[LETHE_MAX_WATER_EVENTS];
} FlashConfig_WaterSchedule_t;

typedef struct
{
    FlashConfig_WaterSchedule_t sprinklers;
    FlashConfig_WaterSchedule_t waterfall;
    FlashConfig_WaterSchedule_t mist;
} FlashConfig_Water_t;

typedef struct
{
    uint8_t lamp1_percent;
    uint8_t lamp2_percent;
    uint8_t pcb_percent;
    uint8_t terrarium_percent;
} FlashConfig_Fan_t;

typedef struct
{
    int16_t lamp1_target_c10;
    int16_t lamp2_target_c10;
    int16_t pcb_target_c10;
    int16_t terrarium_target_c10;
    uint16_t day_start_minute;
    uint16_t night_start_minute;
    int16_t terrarium_day_target_c10;
    int16_t terrarium_night_target_c10;
} FlashConfig_Temperature_t;

typedef struct
{
    uint8_t fault_active;
    uint8_t fault_code;
    uint16_t last_voltage_mv;
    uint32_t fault_count;
} FlashConfig_VoltageFault_t;

typedef struct
{
    uint16_t last_voltage_mv[LETHE_RAILS];
    FlashConfig_VoltageFault_t fault[LETHE_RAILS];
} FlashConfig_Voltage_t;

typedef struct
{
    uint32_t config_version;
} FlashConfig_System_t;

typedef struct
{
    FlashConfig_System_t system;
    FlashConfig_LED_t led;
    FlashConfig_Water_t water;
    FlashConfig_Fan_t fan;
    FlashConfig_Temperature_t temperature;
    FlashConfig_Voltage_t voltage;
} FlashConfigData_t;

HAL_StatusTypeDef Flash_Config_Init(void);
HAL_StatusTypeDef Flash_Config_Load(FlashConfigData_t *config);
HAL_StatusTypeDef Flash_Config_Save(const FlashConfigData_t *config);

void Flash_Config_SetDefaults(FlashConfigData_t *config);
uint8_t Flash_Config_IsValid(const FlashConfigData_t *config);

FlashConfigData_t *Flash_Config_GetData(void);
const FlashConfigData_t *Flash_Config_GetDefaultData(void);

/* 0 = FRAM unreadable, 1 = saved record loaded, 2 = defaults restored. */
uint8_t Flash_Config_GetLoadSource(void);

const char *Flash_Config_GetStoredMessage(void);
const char *Flash_Config_GetDefaultStoredMessage(void);

HAL_StatusTypeDef Flash_Config_Report(UART_HandleTypeDef *uart);
HAL_StatusTypeDef Flash_Config_TestAndReport(UART_HandleTypeDef *uart);

HAL_StatusTypeDef FRAM_Read(
    uint16_t address,
    uint8_t *data,
    uint16_t length);

HAL_StatusTypeDef FRAM_Write(
    uint16_t address,
    const uint8_t *data,
    uint16_t length);

void Flash_Config_UpdateVoltage(
    FlashConfigData_t *config,
    uint32_t rail,
    uint16_t voltage_mv);

void Flash_Config_RecordVoltageFault(
    FlashConfigData_t *config,
    uint32_t rail,
    uint8_t fault_code,
    uint16_t voltage_mv);

void Flash_Config_ClearVoltageFault(
    FlashConfigData_t *config,
    uint32_t rail);

#ifdef __cplusplus
}
#endif

#endif /* FRAM_CONFIG_H */
