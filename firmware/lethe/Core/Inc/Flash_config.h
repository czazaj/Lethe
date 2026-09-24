#ifndef FLASH_CONFIG_H
#define FLASH_CONFIG_H

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"
#include <stdint.h>


/*
 * ============================================================================
 * FRAM / SPI configuration
 * ============================================================================
 *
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
 *
 */


/* ========================================================================= */
/* FRAM hardware                                                              */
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
 *
 * This gives us plenty of room to expand FlashConfig_t later.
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

#define LETHE_RAIL_COUNT            8U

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
 *
 *
 * Each LED channel has its own daily lighting profile.
 *
 * Example:
 *
 * target_percent  = 25 %
 * rise_start      = 08:00
 * rise_duration   = 30 min
 * fall_start      = 12:00
 * fall_duration   = 30 min
 *
 * Result:
 *
 * 08:00 -> 0 %
 * 08:15 -> ~12 %
 * 08:30 -> 25 %
 *
 * 08:30 -> 12:00 -> 25 %
 *
 * 12:00 -> 0 %
 * 12:15 -> ~12 %
 * 12:30 -> 0 %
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

/*
 * Time is stored as minutes after midnight.
 *
 * Example:
 *
 * 08:30 -> 510
 * 18:00 -> 1080
 */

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
     * Waterfall can be operated periodically.
     *
     * Example:
     *
     * every 60 minutes
     * run for 3 minutes
     */
    uint16_t waterfall_interval_minutes;
    uint16_t waterfall_run_minutes;

    /*
     * Mist interval/run time.
     *
     * These are kept configurable because the exact misting schedule
     * may be changed later.
     */
    uint16_t mist_interval_minutes;
    uint16_t mist_run_minutes;

} FlashConfig_Water_t;


/* ========================================================================= */
/* Temperature controller configuration                                       */
/* ========================================================================= */

/*
 * Temperature values are stored in 0.1 °C.
 *
 * Example:
 *
 * 25.0 °C = 250
 * 28.5 °C = 285
 *
 * This avoids using floating point inside the configuration.
 */

typedef struct
{
    int16_t lamp1_target_c10;
    int16_t lamp2_target_c10;

    int16_t pcb_target_c10;
    int16_t terrarium_target_c10;

} FlashConfig_Temperature_t;


/* ========================================================================= */
/* Voltage fault information                                                 */
/* ========================================================================= */

/*
 * Rail identifiers.
 */

typedef enum
{
    VOLTAGE_RAIL_3V3 = 0,
    VOLTAGE_RAIL_5V,
    VOLTAGE_RAIL_24V_A,
    VOLTAGE_RAIL_24V_B,
    VOLTAGE_RAIL_24V_C,
    VOLTAGE_RAIL_24V_D,
    VOLTAGE_RAIL_24V_E,
	VOLTAGE_RAIL_12V_F

} FlashConfig_VoltageRail_t;


/*
 * Information about the most recent fault of a rail.
 *
 * last_voltage_mv:
 *
 * The last measured voltage before/during the fault.
 *
 * fault_count:
 *
 * Number of times this rail has generated a fault.
 *
 * fault_active:
 *
 * 1 = currently considered faulty
 * 0 = currently healthy
 *
 * fault_code:
 *
 * Allows us to distinguish:
 *
 * 1 = voltage too low
 * 2 = voltage too high
 * 3 = communication/measurement error
 * etc.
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
    /*
     * Configuration format version.
     *
     * Allows us to change the structure in future firmware versions.
     */
    uint32_t config_version;

} FlashConfig_System_t;


/* ========================================================================= */
/* Complete Lethe configuration                                               */
/* ========================================================================= */

/*
 * This is the structure that should be used by:
 *
 * - User Interface
 * - Water Controller
 * - Temperature Controller
 * - LED Controller
 * - Voltage Controller
 * - ESP32 communication
 *
 * Do not access the FRAM directly from these modules.
 */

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

typedef struct
{
    uint32_t magic;
    uint32_t version;

    /*
     * Monotonically increasing configuration number.
     *
     * The highest valid sequence number is the newest configuration.
     */
    uint32_t sequence;

    /*
     * Actual configuration.
     */
    FlashConfigData_t data;

    /*
     * Slot is considered valid only when this equals
     * FRAM_CONFIG_VALID_MARKER.
     */
    uint8_t valid;

    uint8_t reserved[3];

    /*
     * CRC of the entire structure before this field.
     */
    uint32_t crc;

} FlashConfigSlot_t;


/* ========================================================================= */
/* Public API                                                               */
/* ========================================================================= */

/*
 * Initialize:
 *
 * - SPI1
 * - FRAM GPIO
 * - FRAM power
 *
 * Must be called before Flash_Config_Load().
 */
HAL_StatusTypeDef Flash_Config_Init(void);


/*
 * Load newest valid configuration from FRAM.
 *
 * If both slots are invalid:
 *
 * - factory defaults are generated
 * - defaults are written to FRAM
 */
HAL_StatusTypeDef Flash_Config_Load(
    FlashConfigData_t *config
);


/*
 * Save a new configuration.
 *
 * The currently active slot is never overwritten.
 * The other slot is written and verified first.
 */
HAL_StatusTypeDef Flash_Config_Save(
    const FlashConfigData_t *config
);


/*
 * Generate factory defaults.
 */
void Flash_Config_SetDefaults(
    FlashConfigData_t *config
);


/*
 * Validate configuration.
 */
uint8_t Flash_Config_IsValid(
    const FlashConfigData_t *config
);


/* ========================================================================= */
/* FRAM low-level API                                                        */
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
/* Fault API                                                                 */
/* ========================================================================= */

/*
 * Update the persistent voltage measurement.
 *
 * This should NOT automatically save to FRAM on every ADC update.
 */
void Flash_Config_UpdateVoltage(
    FlashConfigData_t *config,
    FlashConfig_VoltageRail_t rail,
    uint16_t voltage_mv
);


/*
 * Record a voltage fault.
 *
 * This updates the RAM configuration.
 *
 * The caller decides when to persist it using Flash_Config_Save().
 */
void Flash_Config_RecordVoltageFault(
    FlashConfigData_t *config,
    FlashConfig_VoltageRail_t rail,
    uint8_t fault_code,
    uint16_t voltage_mv
);


/*
 * Clear currently active fault.
 *
 * Historical information such as fault_count and last_voltage_mv
 * remains intact.
 */
void Flash_Config_ClearVoltageFault(
    FlashConfigData_t *config,
    FlashConfig_VoltageRail_t rail
);


/* ========================================================================= */
/* CRC                                                                       */
/* ========================================================================= */

uint32_t Flash_Config_CRC32(
    const uint8_t *data,
    uint32_t length
);


/* ========================================================================= */
/* Diagnostic                                                                */
/* ========================================================================= */

HAL_StatusTypeDef FRAM_Test(void);


#ifdef __cplusplus
}
#endif

#endif /* FLASH_CONFIG_H */
