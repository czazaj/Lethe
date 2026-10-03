#ifndef FRAM_CONFIG_H
#define FRAM_CONFIG_H

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"
#include <stdint.h>
#include "Voltage_controller.h"

/* ========================================================================= */
/* FRAM / SPI configuration                                                  */
/* ========================================================================= */

/*
 * MB85RS64
 *
 * SPI1:
 *
 * PA5 -> SCK
 * PB5 -> MOSI
 * PB4 -> MISO
 *
 * PE2 -> CS
 *
 * FRAM power:
 *
 * PD2 -> EN_3V3_CON_B
 */

/* ========================================================================= */
/* FRAM hardware                                                             */
/* ========================================================================= */

#define FRAM_CS_GPIO_Port          GPIOE
#define FRAM_CS_Pin                GPIO_PIN_2

#define FRAM_POWER_GPIO_Port       GPIOD
#define FRAM_POWER_Pin             GPIO_PIN_2

#define FRAM_SIZE_BYTES            8192U

/* ========================================================================= */
/* FRAM configuration storage                                                */
/* ========================================================================= */

/*
 * Two independent configuration slots.
 *
 * Slot A = 0x0000
 * Slot B = 0x0200
 *
 * 0x200 = 512 bytes per slot.
 */

#define FRAM_CONFIG_SLOT_A         0x0000U
#define FRAM_CONFIG_SLOT_B         0x0200U
#define FRAM_CONFIG_SLOT_SIZE      0x0200U

#define FRAM_CONFIG_MAGIC          0x4C455448UL   /* "LETH" */
#define FRAM_CONFIG_VERSION        2U
#define FRAM_CONFIG_VALID_MARKER   0xA5U

/* ========================================================================= */
/* General constants                                                         */
/* ========================================================================= */

#define LETHE_MAX_LED_CHANNELS     6U
#define LETHE_MAX_WATER_ACTUATORS  3U

/*
 * Voltage_Rail_t and VOLTAGE_RAIL_COUNT are defined in
 * Voltage_controller.h.
 *
 * Do not create another voltage rail enum here.
 */
#define LETHE_RAIL_COUNT           VOLTAGE_RAIL_COUNT

/* ========================================================================= */
/* LED configuration                                                         */
/* ========================================================================= */

/*
 * Time is stored as minutes after midnight.
 *
 * Example:
 *
 * 08:00 = 480
 * 12:00 = 720
 */

typedef struct
{
    /*
     * 1 = channel participates in the schedule
     * 0 = channel disabled
     */
    uint8_t enabled;

    /*
     * Desired maximum brightness.
     *
     * 0-100 %
     */
    uint8_t target_percent;

    /*
     * Time at which the LED starts gradually turning ON.
     *
     * Minutes after midnight.
     */
    uint16_t rise_start_minute;

    /*
     * Time spent going from 0 % to target_percent.
     *
     * Minutes.
     */
    uint16_t rise_duration_minutes;

    /*
     * Time at which the LED starts gradually turning OFF.
     *
     * Minutes after midnight.
     */
    uint16_t fall_start_minute;

    /*
     * Time spent going from target_percent to 0 %.
     *
     * Minutes.
     */
    uint16_t fall_duration_minutes;

} FlashConfig_LED_Channel_t;


/*
 * Complete LED configuration.
 *
 * Channel mapping:
 *
 * 0 = WHITE
 * 1 = RED
 * 2 = GREEN
 * 3 = BLUE
 * 4 = CH5
 * 5 = CH6
 */

typedef struct
{
    FlashConfig_LED_Channel_t
        channel[LETHE_MAX_LED_CHANNELS];

} FlashConfig_LED_t;

/* ========================================================================= */
/* Water controller configuration                                            */
/* ========================================================================= */

typedef struct
{
    uint16_t start_minute;
    uint16_t stop_minute;
    uint8_t enabled;

} FlashConfig_WaterSchedule_t;


/*
 * Water controller:
 *
 * SPRINKLERS
 * WATERFALL
 * MIST
 */

typedef struct
{
    FlashConfig_WaterSchedule_t sprinklers;
    FlashConfig_WaterSchedule_t waterfall;
    FlashConfig_WaterSchedule_t mist;

    /*
     * Sprinkler PWM.
     *
     * 0-100 %
     */
    uint8_t sprinklers_pwm;

    /*
     * Waterfall periodic operation.
     */
    uint16_t waterfall_interval_minutes;
    uint16_t waterfall_run_minutes;

    /*
     * Mist interval/run time.
     */
    uint16_t mist_interval_minutes;
    uint16_t mist_run_minutes;

} FlashConfig_Water_t;

/* ========================================================================= */
/* Temperature controller configuration                                      */
/* ========================================================================= */

typedef struct
{
    /*
     * Temperature values are stored in 0.1 °C.
     *
     * 25.0 °C = 250
     * 28.5 °C = 285
     */

    int16_t lamp1_target_c10;
    int16_t lamp2_target_c10;
    int16_t pcb_target_c10;
    int16_t terrarium_target_c10;

} FlashConfig_Temperature_t;

/* ========================================================================= */
/* Voltage fault information                                                 */
/* ========================================================================= */

/*
 * Information about the most recent fault of a rail.
 */

typedef struct
{
    uint8_t  fault_active;
    uint8_t  fault_code;
    uint16_t last_voltage_mv;
    uint32_t fault_count;

} FlashConfig_VoltageFault_t;


/*
 * Persistent voltage information.
 */

typedef struct
{
    /*
     * Last known measured voltage of every monitored rail.
     */

    uint16_t last_voltage_mv[LETHE_RAIL_COUNT];

    /*
     * Fault information for every rail.
     */

    FlashConfig_VoltageFault_t
        fault[LETHE_RAIL_COUNT];

} FlashConfig_Voltage_t;

/* ========================================================================= */
/* System configuration                                                      */
/* ========================================================================= */

typedef struct
{
    uint32_t config_version;

} FlashConfig_System_t;

/* ========================================================================= */
/* Complete Lethe configuration                                              */
/* ========================================================================= */

typedef struct
{
    FlashConfig_System_t       system;
    FlashConfig_LED_t          led;
    FlashConfig_Water_t        water;
    FlashConfig_Temperature_t  temperature;
    FlashConfig_Voltage_t      voltage;

} FlashConfigData_t;

/* ========================================================================= */
/* FRAM slot metadata                                                        */
/* ========================================================================= */

/*
 * The valid marker is intentionally written LAST.
 *
 * CRC calculation does NOT include the valid/reserved bytes.
 *
 * This allows the slot to be written completely first, verified, and only
 * then marked as valid.
 */

typedef struct
{
    uint32_t magic;
    uint32_t version;
    uint32_t sequence;

    FlashConfigData_t data;

    uint8_t valid;
    uint8_t reserved[3];

    uint32_t crc;

} FlashConfigSlot_t;

/* ========================================================================= */
/* Public configuration API                                                  */
/* ========================================================================= */

HAL_StatusTypeDef Flash_Config_Init(void);

HAL_StatusTypeDef Flash_Config_Load(
    FlashConfigData_t *config
);

HAL_StatusTypeDef Flash_Config_Save(
    const FlashConfigData_t *config
);

void Flash_Config_SetDefaults(
    FlashConfigData_t *config
);

uint8_t Flash_Config_IsValid(
    const FlashConfigData_t *config
);

/*
 * Returns the active RAM configuration.
 *
 * This is the configuration used by other modules, for example:
 *
 *     ESP32_Init(Flash_Config_GetData());
 */
FlashConfigData_t *Flash_Config_GetData(void);

/* ========================================================================= */
/* FRAM low-level API                                                       */
/* ========================================================================= */

HAL_StatusTypeDef FRAM_Read(
    uint16_t address,
    uint8_t *data,
    uint16_t length
);

HAL_StatusTypeDef FRAM_Write(
    uint16_t address,
    const uint8_t *data,
    uint16_t length
);

/* ========================================================================= */
/* Voltage / fault API                                                       */
/* ========================================================================= */

/*
 * Voltage_Rail_t is defined by Voltage_controller.h.
 *
 * The FRAM module intentionally uses the same enum so there is only
 * one definition of the voltage rail numbering in the project.
 */

void Flash_Config_UpdateVoltage(
    FlashConfigData_t *config,
    Voltage_Rail_t rail,
    uint16_t voltage_mv
);

void Flash_Config_RecordVoltageFault(
    FlashConfigData_t *config,
    Voltage_Rail_t rail,
    uint8_t fault_code,
    uint16_t voltage_mv
);

void Flash_Config_ClearVoltageFault(
    FlashConfigData_t *config,
    Voltage_Rail_t rail
);

/* ========================================================================= */
/* CRC                                                                      */
/* ========================================================================= */

uint32_t Flash_Config_CRC32(
    const uint8_t *data,
    uint32_t length
);

/* ========================================================================= */
/* Diagnostic                                                               */
/* ========================================================================= */

HAL_StatusTypeDef FRAM_Test(void);

#ifdef __cplusplus
}

#endif

#endif /* FRAM_CONFIG_H */
