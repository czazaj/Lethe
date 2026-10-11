#ifndef FRAM_CONFIG_H
#define FRAM_CONFIG_H

#include "main.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* MB85RS64: 8192 bytes. SPI1 is initialized by CubeMX in main.c. */
#define FRAM_SIZE_BYTES       8192U
#define FRAM_CS_GPIO_Port     GPIOE
#define FRAM_CS_Pin           GPIO_PIN_2
#define FRAM_POWER_GPIO_Port  GPIOD
#define FRAM_POWER_Pin        GPIO_PIN_2
#define LETHE_LED_CHANNELS    6U
#define LETHE_WATER_CHANNELS  3U
#define LETHE_RAILS            8U
#define FRAM_CONFIG_ADDRESS   0x0000U
#define FRAM_CONFIG_MAGIC     0x4C455448UL /* "LETH" */
#define FRAM_CONFIG_VERSION   2U

/* This diagnostic configuration keeps the important factory-default values. */
typedef struct {
    uint8_t enabled;
    uint8_t target_percent;
    uint16_t rise_start_minute;
    uint16_t rise_duration_minutes;
    uint16_t fall_start_minute;
    uint16_t fall_duration_minutes;
} FlashConfig_LED_Channel_t;

typedef struct {
    FlashConfig_LED_Channel_t channel[LETHE_LED_CHANNELS];
} FlashConfig_LED_t;

typedef struct {
    uint8_t enabled;
    uint16_t start_minute;
    uint16_t stop_minute;
} FlashConfig_WaterSchedule_t;

typedef struct {
    FlashConfig_WaterSchedule_t sprinklers;
    FlashConfig_WaterSchedule_t waterfall;
    FlashConfig_WaterSchedule_t mist;
    uint8_t sprinklers_pwm;
    uint16_t waterfall_interval_minutes;
    uint16_t waterfall_run_minutes;
    uint16_t mist_interval_minutes;
    uint16_t mist_run_minutes;
} FlashConfig_Water_t;

typedef struct {
    int16_t lamp1_target_c10;
    int16_t lamp2_target_c10;
    int16_t pcb_target_c10;
    int16_t terrarium_target_c10;
} FlashConfig_Temperature_t;

typedef struct {
    uint8_t fault_active;
    uint8_t fault_code;
    uint16_t last_voltage_mv;
    uint32_t fault_count;
} FlashConfig_VoltageFault_t;

typedef struct {
    uint16_t last_voltage_mv[LETHE_RAILS];
    FlashConfig_VoltageFault_t fault[LETHE_RAILS];
} FlashConfig_Voltage_t;

typedef struct {
    uint32_t config_version;
} FlashConfig_System_t;

typedef struct {
    FlashConfig_System_t system;
    FlashConfig_LED_t led;
    FlashConfig_Water_t water;
    FlashConfig_Temperature_t temperature;
    FlashConfig_Voltage_t voltage;
} FlashConfigData_t;

/* The stored message is included in the same FRAM record as the config. */
HAL_StatusTypeDef Flash_Config_Init(void);
HAL_StatusTypeDef Flash_Config_Load(FlashConfigData_t *config);
HAL_StatusTypeDef Flash_Config_Save(const FlashConfigData_t *config);
void Flash_Config_SetDefaults(FlashConfigData_t *config);
uint8_t Flash_Config_IsValid(const FlashConfigData_t *config);
FlashConfigData_t *Flash_Config_GetData(void);
const char *Flash_Config_GetStoredMessage(void);

/* Diagnostic helper: load existing data, or write defaults on first boot,
   then read back and print the stored message/config summary through UART4. */
HAL_StatusTypeDef Flash_Config_TestAndReport(UART_HandleTypeDef *uart);

/* Low-level functions retained for simple diagnostics. */
HAL_StatusTypeDef FRAM_Read(uint16_t address, uint8_t *data, uint16_t length);
HAL_StatusTypeDef FRAM_Write(uint16_t address, const uint8_t *data, uint16_t length);

/* These accept the rail index used by Voltage_controller; no duplicate enum is declared here. */
void Flash_Config_UpdateVoltage(FlashConfigData_t *config, uint32_t rail, uint16_t voltage_mv);
void Flash_Config_RecordVoltageFault(FlashConfigData_t *config, uint32_t rail,
                                     uint8_t fault_code, uint16_t voltage_mv);
void Flash_Config_ClearVoltageFault(FlashConfigData_t *config, uint32_t rail);

#ifdef __cplusplus
}
#endif
#endif
