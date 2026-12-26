#ifndef VOLTAGE_CONTROLLER_H
#define VOLTAGE_CONTROLLER_H

#include "main.h"
#include <stdint.h>

/* ============================================================
 * MONITORED VOLTAGE RAILS
 * ============================================================ */

typedef enum
{
    VOLTAGE_RAIL_3V3 = 0,
    VOLTAGE_RAIL_5V,
    VOLTAGE_RAIL_24V_A,
    VOLTAGE_RAIL_24V_B,
    VOLTAGE_RAIL_24V_C,
    VOLTAGE_RAIL_24V_D,
    VOLTAGE_RAIL_24V_E,
    VOLTAGE_RAIL_24V_F,      /* water pump rail (was 12V_F) */

    VOLTAGE_RAIL_COUNT
} Voltage_Rail_t;


/* ============================================================
 * OUTPUT CONNECTORS
 * ============================================================ */

/*
 * The order of this enum is also the index order of the connector GPIO
 * table in Voltage_controller.c and of the CONNECTOR SET command.
 */

typedef enum
{
    VOLTAGE_CONNECTOR_24V_A = 0,
    VOLTAGE_CONNECTOR_24V_B,

    VOLTAGE_CONNECTOR_3V3_A,
    VOLTAGE_CONNECTOR_3V3_B,

    VOLTAGE_CONNECTOR_5V_A,
    VOLTAGE_CONNECTOR_5V_B,

    VOLTAGE_CONNECTOR_230V,

    VOLTAGE_CONNECTOR_COUNT

} Voltage_Connector_t;


/* ============================================================
 * LIVE RAIL STATUS
 * ============================================================ */

typedef struct
{
    uint16_t raw_adc[VOLTAGE_RAIL_COUNT];
    uint16_t voltage_mv[VOLTAGE_RAIL_COUNT];
    uint8_t  fault[VOLTAGE_RAIL_COUNT];
    uint8_t  healthy[VOLTAGE_RAIL_COUNT];

} Voltage_RailStatus_t;


/* ============================================================
 * INITIALIZATION
 * ============================================================ */

/*
 * Initialize voltage controller.
 *
 * All controlled outputs are first switched OFF.
 *
 * Then the required rails are enabled in the required order.
 *
 * 230 V remains permanently disabled.
 */
void Voltage_Controller_Init(void);


/* ============================================================
 * PERIODIC UPDATE
 * ============================================================ */

/*
 * Execute one voltage monitoring cycle.
 *
 * Reads ADC values, calculates actual rail voltages and
 * performs fault detection.
 *
 * Call periodically from the voltage task.
 */
void Voltage_Controller_Update(void);


/* ============================================================
 * RAIL CONTROL
 * ============================================================ */

/*
 * Enable or disable a monitored voltage rail.
 *
 * Returns:
 *
 *     HAL_OK
 *     HAL_ERROR
 */
HAL_StatusTypeDef Voltage_Controller_SetRail(
    Voltage_Rail_t rail,
    uint8_t enable);


/*
 * Manually clear a rail fault and re-enable the rail.
 *
 * This is intended for an explicit command from the
 * higher-level control layer, for example the ESP32.
 */
HAL_StatusTypeDef Voltage_Controller_ReEnableRail(
    Voltage_Rail_t rail);


/* ============================================================
 * CONNECTOR CONTROL
 * ============================================================ */

/*
 * Enable or disable an output connector.
 *
 * 230 V is permanently disabled.
 */
HAL_StatusTypeDef Voltage_Controller_SetConnector(
    Voltage_Connector_t connector,
    uint8_t enable);


/* ============================================================
 * MEASUREMENTS
 * ============================================================ */

/*
 * Return actual measured rail voltage in millivolts.
 */
uint16_t Voltage_Controller_GetVoltage(
    Voltage_Rail_t rail);


/*
 * Return the raw ADC value used for the rail monitor.
 *
 * Range:
 *     0...4095
 */
uint16_t Voltage_Controller_GetRawADC(
    Voltage_Rail_t rail);


/* ============================================================
 * STATUS
 * ============================================================ */

/*
 * Return 1 if the rail is currently healthy.
 */
uint8_t Voltage_Controller_IsHealthy(
    Voltage_Rail_t rail);


/*
 * Return 1 if the rail has a remembered fault.
 */
uint8_t Voltage_Controller_HasRailFault(
    Voltage_Rail_t rail);


/*
 * Return 1 if any monitored active rail has faulted.
 */
uint8_t Voltage_Controller_HasFault(void);


/*
 * Return 1 while the startup delay is active.
 */
uint8_t Voltage_Controller_IsStarting(void);


/*
 * Return the remembered fault flag of one rail (0 or 1).
 * Voltage_Controller_HasRailFault() is the same function under the
 * name that was originally declared in this header.
 */
uint8_t Voltage_Controller_GetRailFault(
    Voltage_Rail_t rail);

/*
 * Clear the remembered fault of one rail without re-enabling it.
 */
void Voltage_Controller_ClearRailFault(
    Voltage_Rail_t rail);

/*
 * Switch every rail and connector OFF (230 V stays OFF as always).
 */
void Voltage_Controller_AllOutputsOff(void);

/*
 * Copy the complete live status of all rails.
 */
void Voltage_Controller_GetStatus(
    Voltage_RailStatus_t *status
);

/* ============================================================
 * CONSTANTS
 * ============================================================ */

#define VOLTAGE_RAIL_3V3_COUNT      1U
#define VOLTAGE_RAIL_5V_COUNT       1U
#define VOLTAGE_RAIL_24V_COUNT      6U   /* 24V_A .. 24V_F */

#endif /* VOLTAGE_CONTROLLER_H */
