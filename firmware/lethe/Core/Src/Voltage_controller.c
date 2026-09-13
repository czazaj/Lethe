#include "Voltage_controller.h"
#include "ADC.h"

/* ============================================================
 * Configuration
 * ============================================================ */

/*
 * DEBUG MODE
 *
 * 1 = NEVER automatically shut down the intended rails.
 * 0 = normal protection operation.
 *
 * In debug mode:
 *
 *   3V3      -> forced ON
 *   5V       -> forced ON
 *   24V      -> forced ON
 *   24V_B    -> forced ON
 *   24V_C    -> forced ON
 *   24V_D    -> forced ON
 *   24V_E    -> OFF
 *   12V_F    -> OFF
 *   230V     -> OFF
 */
#define VOLTAGE_CONTROLLER_DEBUG_MODE    1U

/*
 * ADC:
 *
 * 12-bit ADC
 * VDDA = 3.3 V
 */
#define ADC_REFERENCE_MV                 3300U
#define ADC_MAX_VALUE                    4095U

/*
 * Startup delay.
 */
#define VOLTAGE_STARTUP_DELAY_MS        4000U

/*
 * Voltage must remain outside the allowed range for this
 * amount of time before a fault is declared.
 */
#define VOLTAGE_FAULT_DELAY_MS          500U


/*
 * ------------------------------------------------------------
 * 3.3 V MONITOR
 * ------------------------------------------------------------
 *
 * These limits are ADC-side voltages.
 *
 * 1k / 1k divider:
 *
 * 3.3 V rail -> approximately 1.65 V ADC
 */
#define MONITOR_3V3_LOW_MV              1450U
#define MONITOR_3V3_HIGH_MV             1800U


/*
 * ------------------------------------------------------------
 * 5 V MONITOR
 * ------------------------------------------------------------
 *
 * These limits are ADC-side voltages.
 *
 * 1k / 1k divider:
 *
 * 5 V rail -> approximately 2.50 V ADC
 */
#define MONITOR_5V_LOW_MV               2100U
#define MONITOR_5V_HIGH_MV              2800U


/*
 * ------------------------------------------------------------
 * 24 V MONITORS
 * ------------------------------------------------------------
 *
 * These limits are ADC-side voltages.
 *
 * 100k / 10k divider:
 *
 * 24 V rail -> approximately 2.18 V ADC
 */
#define MONITOR_24V_LOW_MV              1818U
#define MONITOR_24V_NOMINAL_MV          2182U
#define MONITOR_24V_HIGH_MV             2545U


/*
 * ------------------------------------------------------------
 * 12 V MONITOR
 * ------------------------------------------------------------
 *
 * 100k / 18k divider:
 *
 * VADC = VIN * 18k / (100k + 18k)
 *
 * 12 V -> approximately 1.83 V ADC
 */
#define MONITOR_12V_LOW_MV              1304U
#define MONITOR_12V_NOMINAL_MV          1826U
#define MONITOR_12V_HIGH_MV             1950U


/* ============================================================
 * Controller state
 * ============================================================ */

/*
 * Raw ADC values.
 *
 * These contain the original ADC readings from 0...4095.
 *
 * They are NOT modified by the voltage conversion.
 */
static uint16_t measured_adc[VOLTAGE_RAIL_COUNT];


/*
 * Actual measured rail voltage in millivolts.
 *
 * These values are calculated from measured_adc[] using the
 * appropriate resistor divider.
 *
 * These values are used by the UI/display.
 */
static uint16_t measured_voltage[VOLTAGE_RAIL_COUNT];


/*
 * Fault timing.
 */
static uint32_t fault_start_time[VOLTAGE_RAIL_COUNT];
static uint8_t fault_timer_active[VOLTAGE_RAIL_COUNT];


/*
 * Indicates that a rail has been declared faulty.
 */
static uint8_t rail_fault[VOLTAGE_RAIL_COUNT];


/*
 * Startup handling.
 */
static uint32_t startup_time;
static uint8_t startup_active;


/* ============================================================
 * GPIO mapping
 * ============================================================ */

typedef struct
{
    GPIO_TypeDef *port;
    uint16_t pin;

} Voltage_GPIO_t;


/*
 * Rail enable outputs.
 */
static const Voltage_GPIO_t rail_outputs[VOLTAGE_RAIL_COUNT] =
{
    { GPIOC, GPIO_PIN_12 },     /* 3V3    -> EN_3V3   */
    { GPIOC, GPIO_PIN_11 },     /* 5V     -> EN_5V    */
    { GPIOB, GPIO_PIN_12 },     /* +24V   -> EN_24V_A */
    { GPIOB, GPIO_PIN_13 },     /* 24V_B  -> EN_24V_B */
    { GPIOB, GPIO_PIN_14 },     /* 24V_C  -> EN_24V_C */
    { GPIOB, GPIO_PIN_15 },     /* 24V_D  -> EN_24V_D */
    { GPIOD, GPIO_PIN_8  },     /* 24V_E  -> EN_24V_E */
    { GPIOD, GPIO_PIN_9  }      /* 12V_F  -> EN_12V_F */
};


/*
 * Connector outputs.
 */
static const Voltage_GPIO_t connector_outputs[VOLTAGE_CONNECTOR_COUNT] =
{
    { GPIOD, GPIO_PIN_1  },     /* 3V3_CON_A */
    { GPIOD, GPIO_PIN_2  },     /* 3V3_CON_B */
    { GPIOD, GPIO_PIN_3  },     /* 5V_CON_A  */
    { GPIOD, GPIO_PIN_4  },     /* 5V_CON_B  */
    { GPIOA, GPIO_PIN_12 },     /* 24V_CON_A */
    { GPIOB, GPIO_PIN_6  },     /* 24V_CON_B */
    { GPIOC, GPIO_PIN_10 }      /* 230V_CON   */
};


/* ============================================================
 * ADC conversion
 * ============================================================ */

typedef enum
{
    VOLTAGE_DIVIDER_3V3_5V,
    VOLTAGE_DIVIDER_24V,
    VOLTAGE_DIVIDER_12V

} Voltage_DividerType;


/*
 * Convert raw ADC value into the actual rail voltage.
 *
 * IMPORTANT:
 *
 * This function does NOT modify the ADC value.
 *
 * It creates a separate calculated value in millivolts.
 */
static uint16_t Voltage_Controller_ADCToMillivolts(
        uint16_t adc_value,
        Voltage_DividerType divider)
{
    uint32_t voltage_mv;

    switch (divider)
    {
        /*
         * 1k / 1k divider
         *
         * VADC = VIN / 2
         *
         * VIN = VADC * 2
         */
        case VOLTAGE_DIVIDER_3V3_5V:

            voltage_mv =
                ((uint32_t)adc_value * ADC_REFERENCE_MV * 2U)
                / ADC_MAX_VALUE;

            break;


        /*
         * 100k / 10k divider
         *
         * VADC = VIN * 10k / 110k
         *
         * VIN = VADC * 11
         */
        case VOLTAGE_DIVIDER_24V:

            voltage_mv =
                ((uint32_t)adc_value * ADC_REFERENCE_MV * 11U)
                / ADC_MAX_VALUE;

            break;


        /*
         * 100k / 18k divider
         *
         * VADC = VIN * 18k / 118k
         *
         * VIN = VADC * 118 / 18
         */
        case VOLTAGE_DIVIDER_12V:

            voltage_mv =
                ((uint32_t)adc_value * ADC_REFERENCE_MV * 118U)
                / (ADC_MAX_VALUE * 18U);

            break;


        default:

            voltage_mv = 0U;

            break;
    }

    return (uint16_t)voltage_mv;
}


/* ============================================================
 * Voltage limits
 * ============================================================ */

static uint8_t Voltage_Controller_VoltageIsGood(
        Voltage_Rail_t rail,
        uint16_t voltage_mv)
{
    switch (rail)
    {
        case VOLTAGE_RAIL_3V3:

            return (
                voltage_mv >= MONITOR_3V3_LOW_MV &&
                voltage_mv <= MONITOR_3V3_HIGH_MV
            );


        case VOLTAGE_RAIL_5V:

            return (
                voltage_mv >= MONITOR_5V_LOW_MV &&
                voltage_mv <= MONITOR_5V_HIGH_MV
            );


        case VOLTAGE_RAIL_24V_A:
        case VOLTAGE_RAIL_24V_B:
        case VOLTAGE_RAIL_24V_C:
        case VOLTAGE_RAIL_24V_D:
        case VOLTAGE_RAIL_24V_E:

            return (
                voltage_mv >= MONITOR_24V_LOW_MV &&
                voltage_mv <= MONITOR_24V_HIGH_MV
            );


        case VOLTAGE_RAIL_12V_F:

            return (
                voltage_mv >= MONITOR_12V_LOW_MV &&
                voltage_mv <= MONITOR_12V_HIGH_MV
            );


        default:

            return 0;
    }
}


/* ============================================================
 * Fault handling
 * ============================================================ */

static void Voltage_Controller_FaultShutdown(
        Voltage_Rail_t rail)
{
#if VOLTAGE_CONTROLLER_DEBUG_MODE

    /*
     * DEBUG MODE:
     *
     * Do NOT turn the rail off.
     *
     * We still remember the fault so the UI/debugging code can
     * know that a fault condition exists.
     */
    rail_fault[rail] = 1;
    fault_timer_active[rail] = 0;

#else

    /*
     * NORMAL MODE:
     *
     * Shut down the faulty rail.
     */
    HAL_GPIO_WritePin(
        rail_outputs[rail].port,
        rail_outputs[rail].pin,
        GPIO_PIN_RESET
    );

    rail_fault[rail] = 1;
    fault_timer_active[rail] = 0;

#endif
}


/* ============================================================
 * Initialization helpers
 * ============================================================ */

static void Voltage_Controller_AllOutputsOff(void)
{
    uint8_t i;


    /*
     * Turn every rail output OFF.
     */
    for (i = 0; i < VOLTAGE_RAIL_COUNT; i++)
    {
        HAL_GPIO_WritePin(
            rail_outputs[i].port,
            rail_outputs[i].pin,
            GPIO_PIN_RESET
        );
    }


    /*
     * Turn every connector OFF.
     */
    for (i = 0; i < VOLTAGE_CONNECTOR_COUNT; i++)
    {
        HAL_GPIO_WritePin(
            connector_outputs[i].port,
            connector_outputs[i].pin,
            GPIO_PIN_RESET
        );
    }


    /*
     * Safety outputs:
     *
     * 24V_E = NEVER ON
     * 230V  = NEVER ON
     */
    HAL_GPIO_WritePin(
        GPIOD,
        GPIO_PIN_8,
        GPIO_PIN_RESET
    );

    HAL_GPIO_WritePin(
        GPIOC,
        GPIO_PIN_10,
        GPIO_PIN_RESET
    );
}


/* ============================================================
 * Public initialization
 * ============================================================ */

void Voltage_Controller_Init(void)
{
    uint8_t i;


    /*
     * Everything OFF first.
     */
    Voltage_Controller_AllOutputsOff();


    /*
     * Clear controller state.
     */
    for (i = 0; i < VOLTAGE_RAIL_COUNT; i++)
    {
        measured_adc[i] = 0;
        measured_voltage[i] = 0;

        fault_start_time[i] = 0;
        fault_timer_active[i] = 0;
        rail_fault[i] = 0;
    }


    /*
     * Enable main 24 V rail first.
     */
    Voltage_Controller_SetRail(
        VOLTAGE_RAIL_24V_A,
        1
    );


    /*
     * Enable downstream rails.
     */
    Voltage_Controller_SetRail(
        VOLTAGE_RAIL_3V3,
        1
    );

    Voltage_Controller_SetRail(
        VOLTAGE_RAIL_5V,
        1
    );

    Voltage_Controller_SetRail(
        VOLTAGE_RAIL_24V_B,
        1
    );

    Voltage_Controller_SetRail(
        VOLTAGE_RAIL_24V_C,
        1
    );

    Voltage_Controller_SetRail(
        VOLTAGE_RAIL_24V_D,
        1
    );


    /*
     * 12V_F is currently unused.
     */
    Voltage_Controller_SetRail(
        VOLTAGE_RAIL_12V_F,
        0
    );


    /*
     * 24V_E is unused.
     */
    Voltage_Controller_SetRail(
        VOLTAGE_RAIL_24V_E,
        0
    );


    /*
     * 230V must remain OFF.
     */
    HAL_GPIO_WritePin(
        GPIOC,
        GPIO_PIN_10,
        GPIO_PIN_RESET
    );


    /*
     * Start capacitor charging period.
     */
    startup_time = HAL_GetTick();
    startup_active = 1;
}


/* ============================================================
 * Rail control
 * ============================================================ */

HAL_StatusTypeDef Voltage_Controller_SetRail(
        Voltage_Rail_t rail,
        uint8_t enable)
{
    if (rail >= VOLTAGE_RAIL_COUNT)
    {
        return HAL_ERROR;
    }


    /*
     * 24V_E is permanently disabled.
     */
    if (rail == VOLTAGE_RAIL_24V_E)
    {
        HAL_GPIO_WritePin(
            GPIOD,
            GPIO_PIN_8,
            GPIO_PIN_RESET
        );

        if (enable)
        {
            return HAL_ERROR;
        }

        return HAL_OK;
    }


    /*
     * 12V_F is currently intentionally disabled.
     */
    if (rail == VOLTAGE_RAIL_12V_F)
    {
        HAL_GPIO_WritePin(
            GPIOD,
            GPIO_PIN_9,
            GPIO_PIN_RESET
        );

        if (enable)
        {
            return HAL_ERROR;
        }

        return HAL_OK;
    }


    if (enable)
    {
        HAL_GPIO_WritePin(
            rail_outputs[rail].port,
            rail_outputs[rail].pin,
            GPIO_PIN_SET
        );
    }
    else
    {
        HAL_GPIO_WritePin(
            rail_outputs[rail].port,
            rail_outputs[rail].pin,
            GPIO_PIN_RESET
        );
    }

    return HAL_OK;
}


/* ============================================================
 * Manual rail recovery
 * ============================================================ */

HAL_StatusTypeDef Voltage_Controller_ReEnableRail(
        Voltage_Rail_t rail)
{
    if (rail >= VOLTAGE_RAIL_COUNT)
    {
        return HAL_ERROR;
    }


    /*
     * 24V_E cannot be recovered.
     */
    if (rail == VOLTAGE_RAIL_24V_E)
    {
        return HAL_ERROR;
    }


    /*
     * 12V_F is currently unused.
     */
    if (rail == VOLTAGE_RAIL_12V_F)
    {
        return HAL_ERROR;
    }


    /*
     * Clear previous fault.
     */
    rail_fault[rail] = 0;
    fault_timer_active[rail] = 0;
    fault_start_time[rail] = 0;


    /*
     * Re-enable rail.
     */
    return Voltage_Controller_SetRail(
        rail,
        1
    );
}


/* ============================================================
 * Connector control
 * ============================================================ */

HAL_StatusTypeDef Voltage_Controller_SetConnector(
        Voltage_Connector_t connector,
        uint8_t enable)
{
    if (connector >= VOLTAGE_CONNECTOR_COUNT)
    {
        return HAL_ERROR;
    }


    /*
     * 230V is permanently disabled.
     */
    if (connector == VOLTAGE_CONNECTOR_230V)
    {
        HAL_GPIO_WritePin(
            GPIOC,
            GPIO_PIN_10,
            GPIO_PIN_RESET
        );

        if (enable)
        {
            return HAL_ERROR;
        }

        return HAL_OK;
    }


    if (enable)
    {
        HAL_GPIO_WritePin(
            connector_outputs[connector].port,
            connector_outputs[connector].pin,
            GPIO_PIN_SET
        );
    }
    else
    {
        HAL_GPIO_WritePin(
            connector_outputs[connector].port,
            connector_outputs[connector].pin,
            GPIO_PIN_RESET
        );
    }

    return HAL_OK;
}


/* ============================================================
 * Main monitoring function
 * ============================================================ */

void Voltage_Controller_Update(void)
{
    uint8_t i;
    uint32_t now;


    now = HAL_GetTick();


    /*
     * Ignore ADC measurements during startup.
     */
    if (startup_active)
    {
        if ((now - startup_time) < VOLTAGE_STARTUP_DELAY_MS)
        {

#if VOLTAGE_CONTROLLER_DEBUG_MODE

            /*
             * In debug mode keep the intended rails ON while
             * capacitors are charging.
             */
            Voltage_Controller_SetRail(
                VOLTAGE_RAIL_24V_A,
                1
            );

            Voltage_Controller_SetRail(
                VOLTAGE_RAIL_3V3,
                1
            );

            Voltage_Controller_SetRail(
                VOLTAGE_RAIL_5V,
                1
            );

            Voltage_Controller_SetRail(
                VOLTAGE_RAIL_24V_B,
                1
            );

            Voltage_Controller_SetRail(
                VOLTAGE_RAIL_24V_C,
                1
            );

            Voltage_Controller_SetRail(
                VOLTAGE_RAIL_24V_D,
                1
            );

#endif

            return;
        }

        startup_active = 0;
    }


    /*
     * ========================================================
     * Read RAW ADC values
     * ========================================================
     *
     * IMPORTANT:
     *
     * These values remain unchanged.
     *
     * measured_adc[] contains the actual 12-bit ADC readings.
     */
    measured_adc[VOLTAGE_RAIL_3V3] =
        ADC_Controller_GetValue(ADC_CH_3V3);

    measured_adc[VOLTAGE_RAIL_5V] =
        ADC_Controller_GetValue(ADC_CH_5V);

    measured_adc[VOLTAGE_RAIL_24V_A] =
        ADC_Controller_GetValue(ADC_CH_24V_A);

    measured_adc[VOLTAGE_RAIL_24V_B] =
        ADC_Controller_GetValue(ADC_CH_24V_B);

    measured_adc[VOLTAGE_RAIL_24V_C] =
        ADC_Controller_GetValue(ADC_CH_24V_C);

    measured_adc[VOLTAGE_RAIL_24V_D] =
        ADC_Controller_GetValue(ADC_CH_24V_D);

    measured_adc[VOLTAGE_RAIL_24V_E] =
        ADC_Controller_GetValue(ADC_CH_24V_E);

    measured_adc[VOLTAGE_RAIL_12V_F] =
        ADC_Controller_GetValue(ADC_CH_12V_F);


    /*
     * ========================================================
     * Calculate ACTUAL rail voltages in millivolts
     * ========================================================
     *
     * These values are separate from the raw ADC values.
     *
     * measured_voltage[] is used by the UI/display.
     */
    measured_voltage[VOLTAGE_RAIL_3V3] =
        Voltage_Controller_ADCToMillivolts(
            measured_adc[VOLTAGE_RAIL_3V3],
            VOLTAGE_DIVIDER_3V3_5V
        );

    measured_voltage[VOLTAGE_RAIL_5V] =
        Voltage_Controller_ADCToMillivolts(
            measured_adc[VOLTAGE_RAIL_5V],
            VOLTAGE_DIVIDER_3V3_5V
        );

    measured_voltage[VOLTAGE_RAIL_24V_A] =
        Voltage_Controller_ADCToMillivolts(
            measured_adc[VOLTAGE_RAIL_24V_A],
            VOLTAGE_DIVIDER_24V
        );

    measured_voltage[VOLTAGE_RAIL_24V_B] =
        Voltage_Controller_ADCToMillivolts(
            measured_adc[VOLTAGE_RAIL_24V_B],
            VOLTAGE_DIVIDER_24V
        );

    measured_voltage[VOLTAGE_RAIL_24V_C] =
        Voltage_Controller_ADCToMillivolts(
            measured_adc[VOLTAGE_RAIL_24V_C],
            VOLTAGE_DIVIDER_24V
        );

    measured_voltage[VOLTAGE_RAIL_24V_D] =
        Voltage_Controller_ADCToMillivolts(
            measured_adc[VOLTAGE_RAIL_24V_D],
            VOLTAGE_DIVIDER_24V
        );

    measured_voltage[VOLTAGE_RAIL_24V_E] =
        Voltage_Controller_ADCToMillivolts(
            measured_adc[VOLTAGE_RAIL_24V_E],
            VOLTAGE_DIVIDER_24V
        );

    measured_voltage[VOLTAGE_RAIL_12V_F] =
        Voltage_Controller_ADCToMillivolts(
            measured_adc[VOLTAGE_RAIL_12V_F],
            VOLTAGE_DIVIDER_12V
        );


    /*
     * ========================================================
     * Check monitored rails
     * ========================================================
     *
     * IMPORTANT:
     *
     * Protection currently uses the ADC-side voltage limits.
     * Therefore we calculate the ADC-side voltage directly
     * from measured_adc[] for the protection check.
     *
     * The actual rail voltage in measured_voltage[] is only
     * used for display/UI.
     */
    for (i = 0; i < VOLTAGE_RAIL_COUNT; i++)
    {
        uint16_t monitor_voltage_mv;


        /*
         * 24V_E is intentionally unused.
         */
        if (i == VOLTAGE_RAIL_24V_E)
        {
            continue;
        }


        /*
         * 12V_F is currently unused / disabled.
         */
        if (i == VOLTAGE_RAIL_12V_F)
        {
            continue;
        }


        /*
         * Do not repeatedly process an already-faulted rail.
         */
        if (rail_fault[i])
        {
            continue;
        }


        /*
         * Convert the raw ADC value to the voltage that
         * actually appears at the ADC input.
         *
         * This preserves the original protection limits.
         */
        switch ((Voltage_Rail_t)i)
        {
            case VOLTAGE_RAIL_3V3:
            case VOLTAGE_RAIL_5V:

                monitor_voltage_mv =
                    ((uint32_t)measured_adc[i] *
                     ADC_REFERENCE_MV)
                    / ADC_MAX_VALUE;

                break;


            case VOLTAGE_RAIL_24V_A:
            case VOLTAGE_RAIL_24V_B:
            case VOLTAGE_RAIL_24V_C:
            case VOLTAGE_RAIL_24V_D:
            case VOLTAGE_RAIL_24V_E:

                monitor_voltage_mv =
                    ((uint32_t)measured_adc[i] *
                     ADC_REFERENCE_MV)
                    / ADC_MAX_VALUE;

                break;


            case VOLTAGE_RAIL_12V_F:

                monitor_voltage_mv =
                    ((uint32_t)measured_adc[i] *
                     ADC_REFERENCE_MV)
                    / ADC_MAX_VALUE;

                break;


            default:

                monitor_voltage_mv = 0;

                break;
        }


        /*
         * Voltage is healthy.
         */
        if (Voltage_Controller_VoltageIsGood(
                (Voltage_Rail_t)i,
                monitor_voltage_mv))
        {
            fault_timer_active[i] = 0;
            fault_start_time[i] = 0;

            continue;
        }


        /*
         * Voltage is outside the allowed range.
         *
         * Start persistence timer.
         */
        if (!fault_timer_active[i])
        {
            fault_timer_active[i] = 1;
            fault_start_time[i] = now;

            continue;
        }


        /*
         * Fault has persisted long enough.
         */
        if ((now - fault_start_time[i])
                >= VOLTAGE_FAULT_DELAY_MS)
        {
            Voltage_Controller_FaultShutdown(
                (Voltage_Rail_t)i
            );
        }
    }


#if VOLTAGE_CONTROLLER_DEBUG_MODE

    /*
     * ========================================================
     * DEBUG MODE SAFETY OVERRIDE
     * ========================================================
     *
     * These are the rails that are supposed to remain ON while
     * debugging.
     */
    HAL_GPIO_WritePin(
        GPIOC,
        GPIO_PIN_12,
        GPIO_PIN_SET
    );

    HAL_GPIO_WritePin(
        GPIOC,
        GPIO_PIN_11,
        GPIO_PIN_SET
    );

    HAL_GPIO_WritePin(
        GPIOB,
        GPIO_PIN_12,
        GPIO_PIN_SET
    );

    HAL_GPIO_WritePin(
        GPIOB,
        GPIO_PIN_13,
        GPIO_PIN_SET
    );

    HAL_GPIO_WritePin(
        GPIOB,
        GPIO_PIN_14,
        GPIO_PIN_SET
    );

    HAL_GPIO_WritePin(
        GPIOB,
        GPIO_PIN_15,
        GPIO_PIN_SET
    );


    /*
     * These must remain OFF.
     */
    HAL_GPIO_WritePin(
        GPIOD,
        GPIO_PIN_8,
        GPIO_PIN_RESET
    );

    HAL_GPIO_WritePin(
        GPIOD,
        GPIO_PIN_9,
        GPIO_PIN_RESET
    );

    HAL_GPIO_WritePin(
        GPIOC,
        GPIO_PIN_10,
        GPIO_PIN_RESET
    );

#else

    /*
     * Normal mode:
     *
     * Safety outputs remain OFF.
     */
    HAL_GPIO_WritePin(
        GPIOD,
        GPIO_PIN_8,
        GPIO_PIN_RESET
    );

    HAL_GPIO_WritePin(
        GPIOD,
        GPIO_PIN_9,
        GPIO_PIN_RESET
    );

    HAL_GPIO_WritePin(
        GPIOC,
        GPIO_PIN_10,
        GPIO_PIN_RESET
    );

#endif
}


/* ============================================================
 * Get measured voltage
 * ============================================================ */

uint16_t Voltage_Controller_GetVoltage(
        Voltage_Rail_t rail)
{
    if (rail >= VOLTAGE_RAIL_COUNT)
    {
        return 0;
    }

    /*
     * Return ACTUAL rail voltage in millivolts.
     *
     * Example:
     *
     * ADC = approximately 2700
     * ADC-side voltage = approximately 2.18 V
     * Return value = approximately 21800 mV
     */
    return measured_voltage[rail];
}


/* ============================================================
 * Check rail health
 * ============================================================ */

uint8_t Voltage_Controller_IsHealthy(
        Voltage_Rail_t rail)
{
    uint16_t monitor_voltage_mv;


    if (rail >= VOLTAGE_RAIL_COUNT)
    {
        return 0;
    }


    if (rail_fault[rail])
    {
        return 0;
    }


    /*
     * Health checking uses the ADC-side voltage,
     * because the configured limits are ADC-side limits.
     */
    monitor_voltage_mv =
        ((uint32_t)measured_adc[rail] * ADC_REFERENCE_MV)
        / ADC_MAX_VALUE;


    return Voltage_Controller_VoltageIsGood(
        rail,
        monitor_voltage_mv
    );
}


/* ============================================================
 * Check whether any fault exists
 * ============================================================ */

uint8_t Voltage_Controller_HasFault(void)
{
    uint8_t i;


    for (i = 0; i < VOLTAGE_RAIL_COUNT; i++)
    {
        /*
         * Ignore intentionally unused rails.
         */
        if (i == VOLTAGE_RAIL_24V_E ||
            i == VOLTAGE_RAIL_12V_F)
        {
            continue;
        }


        if (rail_fault[i])
        {
            return 1;
        }
    }


    return 0;
}


/* ============================================================
 * Startup status
 * ============================================================ */

uint8_t Voltage_Controller_IsStarting(void)
{
    return startup_active;
}

