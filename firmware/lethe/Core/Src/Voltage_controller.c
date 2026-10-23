#include "Voltage_controller.h"
#include "ADC.h"
#include "Debug.h"

#include <stddef.h>
#include <stdint.h>

/* ========================================================================= */
/* Configuration                                                             */
/* ========================================================================= */

#define ADC_REFERENCE_MV             3300U
#define ADC_MAX_VALUE                4095U

#define VOLTAGE_STARTUP_DELAY_MS     4000U
#define VOLTAGE_FAULT_DELAY_MS       500U

/* ========================================================================= */
/* ADC-side voltage limits                                                   */
/* ========================================================================= */

#define MONITOR_3V3_LOW_MV           1450U
#define MONITOR_3V3_HIGH_MV          1800U

#define MONITOR_5V_LOW_MV            2100U
#define MONITOR_5V_HIGH_MV           2800U

#define MONITOR_24V_LOW_MV           1818U
#define MONITOR_24V_HIGH_MV          2545U

#define MONITOR_12V_LOW_MV           1304U
#define MONITOR_12V_HIGH_MV          1826U

/* ========================================================================= */
/* Divider configuration                                                     */
/* ========================================================================= */

typedef enum
{
    VOLTAGE_DIVIDER_3V3_5V = 0,
    VOLTAGE_DIVIDER_24V,
    VOLTAGE_DIVIDER_12V

} Voltage_DividerType;

/* ========================================================================= */
/* Internal state                                                            */
/* ========================================================================= */

static uint16_t measured_adc[VOLTAGE_RAIL_COUNT];
static uint16_t measured_voltage[VOLTAGE_RAIL_COUNT];

static uint32_t fault_start_time[VOLTAGE_RAIL_COUNT];
static uint8_t fault_timer_active[VOLTAGE_RAIL_COUNT];

static uint8_t rail_fault[VOLTAGE_RAIL_COUNT];

static uint32_t startup_time;
static uint8_t startup_active;

/* ========================================================================= */
/* GPIO mapping                                                              */
/* ========================================================================= */

typedef struct
{
    GPIO_TypeDef *port;
    uint16_t pin;

} Voltage_GPIO_t;

/*
 * Main power rail outputs.
 *
 * 3V3     -> PC12
 * 5V      -> PC11
 * 24V_A   -> PB12
 * 24V_B   -> PB13
 * 24V_C   -> PB14
 * 24V_D   -> PB15
 * 24V_E   -> PD8  (disabled)
 * 12V_F   -> PD9  (disabled)
 */

static const Voltage_GPIO_t rail_outputs[VOLTAGE_RAIL_COUNT] =
{
    { GPIOC, GPIO_PIN_12 },   /* 3V3 */
    { GPIOC, GPIO_PIN_11 },   /* 5V */
    { GPIOB, GPIO_PIN_12 },   /* 24V_A */
    { GPIOB, GPIO_PIN_13 },   /* 24V_B */
    { GPIOB, GPIO_PIN_14 },   /* 24V_C */
    { GPIOB, GPIO_PIN_15 },   /* 24V_D */
    { GPIOD, GPIO_PIN_8  },   /* 24V_E */
    { GPIOD, GPIO_PIN_9  }    /* 12V_F */
};

/*
 * Peripheral connector outputs.
 *
 * 3V3_CON_A -> PD1
 * 3V3_CON_B -> PD2
 * 5V_CON_A  -> PD3
 * 5V_CON_B  -> PD4
 * 24V_CON_A -> PA12
 * 24V_CON_B -> PB6
 * 230V_CON  -> PC10 (must remain disabled)
 */

static const Voltage_GPIO_t connector_outputs[VOLTAGE_CONNECTOR_COUNT] =
{
    { GPIOD, GPIO_PIN_1  },   /* 3V3_CON_A */
    { GPIOD, GPIO_PIN_2  },   /* 3V3_CON_B */
    { GPIOD, GPIO_PIN_3  },   /* 5V_CON_A */
    { GPIOD, GPIO_PIN_4  },   /* 5V_CON_B */
    { GPIOA, GPIO_PIN_12 },   /* 24V_CON_A */
    { GPIOB, GPIO_PIN_6  },   /* 24V_CON_B */
    { GPIOC, GPIO_PIN_10 }    /* 230V_CON */
};

/* ========================================================================= */
/* ADC conversion                                                            */
/* ========================================================================= */

static uint16_t Voltage_Controller_ADCToMillivolts(
    uint16_t adc_value,
    Voltage_DividerType divider)
{
    uint32_t voltage_mv;

    if (adc_value > ADC_MAX_VALUE)
    {
        adc_value = ADC_MAX_VALUE;
    }

    switch (divider)
    {
        case VOLTAGE_DIVIDER_3V3_5V:

            /*
             * Divider: 1k / 1k
             * VIN = VADC * 2
             */
            voltage_mv =
                ((uint32_t)adc_value *
                 ADC_REFERENCE_MV *
                 2U) /
                ADC_MAX_VALUE;

            break;

        case VOLTAGE_DIVIDER_24V:

            /*
             * Divider: 100k / 10k
             * VIN = VADC * 11
             */
            voltage_mv =
                ((uint32_t)adc_value *
                 ADC_REFERENCE_MV *
                 11U) /
                ADC_MAX_VALUE;

            break;

        case VOLTAGE_DIVIDER_12V:

            /*
             * Divider: 100k / 18k
             * VIN = VADC * 118 / 18
             */
            voltage_mv =
                ((uint32_t)adc_value *
                 ADC_REFERENCE_MV *
                 118U) /
                (ADC_MAX_VALUE * 18U);

            break;

        default:

            voltage_mv = 0U;
            break;
    }

    if (voltage_mv > 65535U)
    {
        voltage_mv = 65535U;
    }

    return (uint16_t)voltage_mv;
}

/* ========================================================================= */
/* Voltage limit checking                                                    */
/* ========================================================================= */

static uint8_t Voltage_Controller_VoltageIsGood(
    Voltage_Rail_t rail,
    uint16_t monitor_voltage_mv)
{
    switch (rail)
    {
        case VOLTAGE_RAIL_3V3:

            return
                (monitor_voltage_mv >= MONITOR_3V3_LOW_MV &&
                 monitor_voltage_mv <= MONITOR_3V3_HIGH_MV);

        case VOLTAGE_RAIL_5V:

            return
                (monitor_voltage_mv >= MONITOR_5V_LOW_MV &&
                 monitor_voltage_mv <= MONITOR_5V_HIGH_MV);

        case VOLTAGE_RAIL_24V_A:
        case VOLTAGE_RAIL_24V_B:
        case VOLTAGE_RAIL_24V_C:
        case VOLTAGE_RAIL_24V_D:
        case VOLTAGE_RAIL_24V_E:

            return
                (monitor_voltage_mv >= MONITOR_24V_LOW_MV &&
                 monitor_voltage_mv <= MONITOR_24V_HIGH_MV);

        case VOLTAGE_RAIL_12V_F:

            return
                (monitor_voltage_mv >= MONITOR_12V_LOW_MV &&
                 monitor_voltage_mv <= MONITOR_12V_HIGH_MV);

        default:

            return 0U;
    }
}

/* ========================================================================= */
/* Output control                                                            */
/* ========================================================================= */

HAL_StatusTypeDef Voltage_Controller_SetRail(
    Voltage_Rail_t rail,
    uint8_t enable)
{
    GPIO_PinState requested_state;
    GPIO_PinState previous_state;

    if (rail >= VOLTAGE_RAIL_COUNT)
    {
        Debug_Printf(
            "[Voltage] ERROR: invalid rail index %u\r\n",
            (unsigned int)rail
        );

        return HAL_ERROR;
    }

    /*
     * 24V_E is currently disabled.
     */
    if (rail == VOLTAGE_RAIL_24V_E)
    {
        HAL_GPIO_WritePin(
            GPIOD,
            GPIO_PIN_8,
            GPIO_PIN_RESET
        );

        return enable ? HAL_ERROR : HAL_OK;
    }

    /*
     * 12V_F is currently disabled.
     * The physical rail is 12 V, despite the PCB connector naming.
     */
    if (rail == VOLTAGE_RAIL_12V_F)
    {
        HAL_GPIO_WritePin(
            GPIOD,
            GPIO_PIN_9,
            GPIO_PIN_RESET
        );

        return enable ? HAL_ERROR : HAL_OK;
    }

    requested_state = enable ? GPIO_PIN_SET : GPIO_PIN_RESET;

    previous_state = HAL_GPIO_ReadPin(
        rail_outputs[rail].port,
        rail_outputs[rail].pin
    );

    HAL_GPIO_WritePin(
        rail_outputs[rail].port,
        rail_outputs[rail].pin,
        requested_state
    );

    /*
     * Log only actual output changes.
     * This avoids flooding the UART when debug mode keeps rails enabled.
     */
    if (previous_state != requested_state)
    {
        Debug_Printf(
            "[Voltage] Rail %u switched %s\r\n",
            (unsigned int)rail,
            enable ? "ON" : "OFF"
        );
    }

    return HAL_OK;
}
/*
 * Clear a remembered rail fault and explicitly re-enable the rail.
 *
 * The unused 24V_E and 12V_F rails remain disabled.
 * Returns HAL_OK on success, HAL_ERROR otherwise.
 */
HAL_StatusTypeDef Voltage_Controller_ReEnableRail(
    Voltage_Rail_t rail)
{
    if (rail >= VOLTAGE_RAIL_COUNT)
    {
        Debug_Printf(
            "[Voltage] ERROR: invalid rail index %u\r\n",
            (unsigned int)rail
        );

        return HAL_ERROR;
    }

    /*
     * These rails are intentionally disabled in the current design.
     * Do not clear their fault state or attempt to enable them.
     */
    if ((rail == VOLTAGE_RAIL_24V_E) ||
        (rail == VOLTAGE_RAIL_12V_F))
    {
        Debug_Printf(
            "[Voltage] ERROR: rail %u is disabled by configuration\r\n",
            (unsigned int)rail
        );

        return HAL_ERROR;
    }

    /*
     * Explicit recovery request: clear the remembered fault and
     * reset its detection timer before attempting to enable the rail.
     */
    rail_fault[rail] = 0U;
    fault_timer_active[rail] = 0U;
    fault_start_time[rail] = 0U;

    Debug_Printf(
        "[Voltage] Re-enable requested for rail %u\r\n",
        (unsigned int)rail
    );

    return Voltage_Controller_SetRail(rail, 1U);
}
/* ========================================================================= */
/* All outputs off                                                            */
/* ========================================================================= */

void Voltage_Controller_AllOutputsOff(void)
{
    uint8_t i;

    for (i = 0U; i < VOLTAGE_RAIL_COUNT; i++)
    {
        HAL_GPIO_WritePin(
            rail_outputs[i].port,
            rail_outputs[i].pin,
            GPIO_PIN_RESET
        );
    }

    /*
     * 230 V must always remain OFF.
     */
    HAL_GPIO_WritePin(
        GPIOC,
        GPIO_PIN_10,
        GPIO_PIN_RESET
    );

    for (i = 0U; i < VOLTAGE_CONNECTOR_COUNT; i++)
    {
        HAL_GPIO_WritePin(
            connector_outputs[i].port,
            connector_outputs[i].pin,
            GPIO_PIN_RESET
        );
    }

    Debug_Printf("[Voltage] All power outputs switched OFF\r\n");
}

/* ========================================================================= */
/* Connector control                                                         */
/* ========================================================================= */

HAL_StatusTypeDef Voltage_Controller_SetConnector(
    Voltage_Connector_t connector,
    uint8_t enable)
{
    GPIO_PinState requested_state;
    GPIO_PinState previous_state;

    if (connector >= VOLTAGE_CONNECTOR_COUNT)
    {
        Debug_Printf(
            "[Voltage] ERROR: invalid connector index %u\r\n",
            (unsigned int)connector
        );

        return HAL_ERROR;
    }

    /*
     * 230 V is intentionally never enabled.
     */
    if (connector == VOLTAGE_CONNECTOR_230V)
    {
        HAL_GPIO_WritePin(
            GPIOC,
            GPIO_PIN_10,
            GPIO_PIN_RESET
        );

        if (enable != 0U)
        {
            Debug_Printf(
                "[Voltage] SAFETY: 230V connector enable rejected\r\n"
            );

            return HAL_ERROR;
        }

        return HAL_OK;
    }

    requested_state = enable ? GPIO_PIN_SET : GPIO_PIN_RESET;

    previous_state = HAL_GPIO_ReadPin(
        connector_outputs[connector].port,
        connector_outputs[connector].pin
    );

    HAL_GPIO_WritePin(
        connector_outputs[connector].port,
        connector_outputs[connector].pin,
        requested_state
    );

    if (previous_state != requested_state)
    {
        Debug_Printf(
            "[Voltage] Connector %u switched %s\r\n",
            (unsigned int)connector,
            enable ? "ON" : "OFF"
        );
    }

    return HAL_OK;
}

/* ========================================================================= */
/* Initialization                                                            */
/* ========================================================================= */

void Voltage_Controller_Init(void)
{
    uint8_t i;

    Debug_Printf("[Voltage] Initialization started\r\n");

    /*
     * Clear all voltage measurement and fault state.
     */
    for (i = 0U; i < VOLTAGE_RAIL_COUNT; i++)
    {
        measured_adc[i]       = 0U;
        measured_voltage[i]   = 0U;
        fault_start_time[i]   = 0U;
        fault_timer_active[i] = 0U;
        rail_fault[i]         = 0U;
    }

    /*
     * Enable the main 24 V supply first.
     */
    (void)Voltage_Controller_SetRail(
        VOLTAGE_RAIL_24V_A,
        1U
    );

    /*
     * Enable the downstream voltage rails.
     */
    (void)Voltage_Controller_SetRail(
        VOLTAGE_RAIL_3V3,
        1U
    );

    (void)Voltage_Controller_SetRail(
        VOLTAGE_RAIL_5V,
        1U
    );

    (void)Voltage_Controller_SetRail(
        VOLTAGE_RAIL_24V_B,
        1U
    );

    (void)Voltage_Controller_SetRail(
        VOLTAGE_RAIL_24V_C,
        1U
    );

    (void)Voltage_Controller_SetRail(
        VOLTAGE_RAIL_24V_D,
        1U
    );

    /*
     * Keep the unused rails disabled.
     */
    (void)Voltage_Controller_SetRail(
        VOLTAGE_RAIL_24V_E,
        0U
    );

    (void)Voltage_Controller_SetRail(
        VOLTAGE_RAIL_12V_F,
        0U
    );

    /*
     * Peripheral power connectors:
     *
     * 3V3_CON_B -> FRAM supply
     * 5V_CON_A  -> ESP32 supply
     */
    (void)Voltage_Controller_SetConnector(
        VOLTAGE_CONNECTOR_3V3_B,
        1U
    );

    (void)Voltage_Controller_SetConnector(
        VOLTAGE_CONNECTOR_5V_A,
        1U
    );

    /*
     * 230 V connector must always remain disabled.
     */
    (void)Voltage_Controller_SetConnector(
        VOLTAGE_CONNECTOR_230V,
        0U
    );

    /*
     * Start the startup grace period.
     * This allows the power rails to stabilize before fault evaluation.
     */
    startup_time = HAL_GetTick();
    startup_active = 1U;

    Debug_Printf(
        "[Voltage] Initialization complete; startup delay=%u ms, debug mode=%u\r\n",
        (unsigned int)VOLTAGE_STARTUP_DELAY_MS,
        (unsigned int)LETHE_DEBUG_MODE
    );
}

/* ========================================================================= */
/* Periodic update                                                            */
/* ========================================================================= */

void Voltage_Controller_Update(void)
{
    uint8_t i;
    uint32_t now;

    now = HAL_GetTick();

    /*
     * During startup, allow the voltage rails to stabilize.
     *
     * In debug mode, keep the selected test rails enabled.
     */
    if (startup_active != 0U)
    {
        if ((now - startup_time) < VOLTAGE_STARTUP_DELAY_MS)
        {
            if (LETHE_DEBUG_MODE != 0U)
            {
                (void)Voltage_Controller_SetRail(
                    VOLTAGE_RAIL_24V_A,
                    1U
                );

                (void)Voltage_Controller_SetRail(
                    VOLTAGE_RAIL_3V3,
                    1U
                );

                (void)Voltage_Controller_SetRail(
                    VOLTAGE_RAIL_5V,
                    1U
                );

                (void)Voltage_Controller_SetRail(
                    VOLTAGE_RAIL_24V_B,
                    1U
                );

                (void)Voltage_Controller_SetRail(
                    VOLTAGE_RAIL_24V_C,
                    1U
                );

                (void)Voltage_Controller_SetRail(
                    VOLTAGE_RAIL_24V_D,
                    1U
                );
            }

            return;
        }

        startup_active = 0U;

        Debug_Printf(
            "[Voltage] Startup delay complete; monitoring enabled\r\n"
        );
    }

    /* --------------------------------------------------------------------- */
    /* Read ADC values                                                       */
    /* --------------------------------------------------------------------- */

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

    /* --------------------------------------------------------------------- */
    /* Convert ADC values to rail voltages                                   */
    /* --------------------------------------------------------------------- */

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

    /* --------------------------------------------------------------------- */
    /* Fault detection                                                       */
    /* --------------------------------------------------------------------- */

    for (i = 0U; i < VOLTAGE_RAIL_COUNT; i++)
    {
        uint16_t monitor_voltage_mv;

        /*
         * Fault thresholds are based on the ADC-side voltage.
         */
        monitor_voltage_mv =
            ((uint32_t)measured_adc[i] * ADC_REFERENCE_MV) /
            ADC_MAX_VALUE;

        /*
         * Unused rails are deliberately not faulted.
         */
        if ((i == VOLTAGE_RAIL_24V_E) ||
            (i == VOLTAGE_RAIL_12V_F))
        {
            fault_timer_active[i] = 0U;
            continue;
        }

        /*
         * If voltage is back within limits, cancel the pending fault timer.
         */
        if (Voltage_Controller_VoltageIsGood(
                (Voltage_Rail_t)i,
                monitor_voltage_mv))
        {
            fault_timer_active[i] = 0U;
            continue;
        }

        /*
         * Start timing when an out-of-range voltage is first detected.
         */
        if (fault_timer_active[i] == 0U)
        {
            fault_timer_active[i] = 1U;
            fault_start_time[i] = now;
        }
        else if ((now - fault_start_time[i]) >=
                 VOLTAGE_FAULT_DELAY_MS)
        {
            /*
             * Report a fault only once until the voltage recovers
             * or the fault is cleared.
             */
            if (rail_fault[i] == 0U)
            {
                rail_fault[i] = 1U;

                Debug_Printf(
                    "[Voltage] FAULT: rail %u out of range; ADC=%u, monitor=%u mV\r\n",
                    (unsigned int)i,
                    (unsigned int)measured_adc[i],
                    (unsigned int)monitor_voltage_mv
                );
            }

            /*
             * Normal mode:
             *     Switch off the faulty rail.
             *
             * Debug mode:
             *     Record the fault but keep the test rails enabled.
             */
            if (LETHE_DEBUG_MODE == 0U)
            {
                (void)Voltage_Controller_SetRail(
                    (Voltage_Rail_t)i,
                    0U
                );
            }

            fault_timer_active[i] = 0U;
        }
    }

    /*
     * Debug mode keeps the intended test rails enabled.
     *
     * Faults are still recorded in rail_fault[].
     */
    if (LETHE_DEBUG_MODE != 0U)
    {
        (void)Voltage_Controller_SetRail(
            VOLTAGE_RAIL_24V_A,
            1U
        );

        (void)Voltage_Controller_SetRail(
            VOLTAGE_RAIL_3V3,
            1U
        );

        (void)Voltage_Controller_SetRail(
            VOLTAGE_RAIL_5V,
            1U
        );

        (void)Voltage_Controller_SetRail(
            VOLTAGE_RAIL_24V_B,
            1U
        );

        (void)Voltage_Controller_SetRail(
            VOLTAGE_RAIL_24V_C,
            1U
        );

        (void)Voltage_Controller_SetRail(
            VOLTAGE_RAIL_24V_D,
            1U
        );
    }
}

/* ========================================================================= */
/* Voltage getters                                                           */
/* ========================================================================= */

uint16_t Voltage_Controller_GetVoltage(Voltage_Rail_t rail)
{
    if (rail >= VOLTAGE_RAIL_COUNT)
    {
        return 0U;
    }

    return measured_voltage[rail];
}

uint16_t Voltage_Controller_GetRawADC(Voltage_Rail_t rail)
{
    if (rail >= VOLTAGE_RAIL_COUNT)
    {
        return 0U;
    }

    return measured_adc[rail];
}

/* ========================================================================= */
/* Health status                                                             */
/* ========================================================================= */

uint8_t Voltage_Controller_IsHealthy(Voltage_Rail_t rail)
{
    uint16_t monitor_voltage_mv;

    if (rail >= VOLTAGE_RAIL_COUNT)
    {
        return 0U;
    }

    /*
     * Unused rails are not considered healthy simply because they are
     * disabled.
     */
    if ((rail == VOLTAGE_RAIL_24V_E) ||
        (rail == VOLTAGE_RAIL_12V_F))
    {
        return 0U;
    }

    if (rail_fault[rail] != 0U)
    {
        return 0U;
    }

    monitor_voltage_mv =
        ((uint32_t)measured_adc[rail] * ADC_REFERENCE_MV) /
        ADC_MAX_VALUE;

    return Voltage_Controller_VoltageIsGood(
        rail,
        monitor_voltage_mv
    );
}
/*
 * Return 1 if any monitored rail has a remembered fault.
 */
uint8_t Voltage_Controller_HasFault(void)
{
    uint8_t i;

    for (i = 0U; i < VOLTAGE_RAIL_COUNT; i++)
    {
        if (rail_fault[i] != 0U)
        {
            return 1U;
        }
    }

    return 0U;
}
/*
 * Return 1 while the startup stabilization delay is active.
 */
uint8_t Voltage_Controller_IsStarting(void)
{
    return startup_active;
}
/* ========================================================================= */
/* Fault getters and clearing                                                */
/* ========================================================================= */

uint8_t Voltage_Controller_GetRailFault(Voltage_Rail_t rail)
{
    if (rail >= VOLTAGE_RAIL_COUNT)
    {
        return 0U;
    }

    return rail_fault[rail];
}

void Voltage_Controller_ClearRailFault(Voltage_Rail_t rail)
{
    if (rail >= VOLTAGE_RAIL_COUNT)
    {
        return;
    }

    rail_fault[rail] = 0U;
    fault_timer_active[rail] = 0U;
    fault_start_time[rail] = 0U;

    Debug_Printf(
        "[Voltage] Fault cleared for rail %u\r\n",
        (unsigned int)rail
    );
}

/* ========================================================================= */
/* Status                                                                    */
/* ========================================================================= */

void Voltage_Controller_GetStatus(Voltage_RailStatus_t *status)
{
    uint8_t i;

    if (status == NULL)
    {
        return;
    }

    for (i = 0U; i < VOLTAGE_RAIL_COUNT; i++)
    {
        status->raw_adc[i] = measured_adc[i];
        status->voltage_mv[i] = measured_voltage[i];
        status->fault[i] = rail_fault[i];

        status->healthy[i] =
            Voltage_Controller_IsHealthy((Voltage_Rail_t)i);
    }
}
