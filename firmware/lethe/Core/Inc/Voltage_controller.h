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
    VOLTAGE_RAIL_12V_F,

    VOLTAGE_RAIL_COUNT

} Voltage_Rail_t;


/* ============================================================
 * OUTPUT CONNECTORS
 * ============================================================ */

typedef enum
{
    VOLTAGE_CONNECTOR_24V_A = 0,
    VOLTAGE_CONNECTOR_24V_B,
    VOLTAGE_CONNECTOR_24V_C,
    VOLTAGE_CONNECTOR_24V_D,
    VOLTAGE_CONNECTOR_24V_E,
    VOLTAGE_CONNECTOR_12V_F,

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
    /*
     * Actual measured rail voltage in millivolts.
     *
     * Example:
     *
     *     3300 = 3.300 V
     *     5000 = 5.000 V
     *     24000 = 24.000 V
     */
    uint16_t voltage_mv;

    /*
     * 1 = rail currently within configured limits
     * 0 = rail outside limits or has a remembered fault
     */
    uint8_t healthy;

    /*
     * 1 = persistent controller fault has been declared.
     */
    uint8_t fault;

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
 * Copy the complete live status of one rail.
 */
void Voltage_Controller_GetRailStatus(
    Voltage_Rail_t rail,
    Voltage_RailStatus_t *status);


/* ============================================================
 * CONSTANTS
 * ============================================================ */

#define VOLTAGE_RAIL_3V3_COUNT      1U
#define VOLTAGE_RAIL_5V_COUNT       1U
#define VOLTAGE_RAIL_24V_COUNT      5U
#define VOLTAGE_RAIL_12V_COUNT      1U

#endif /* VOLTAGE_CONTROLLER_H */
