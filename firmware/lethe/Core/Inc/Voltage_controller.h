#ifndef VOLTAGE_CONTROLLER_H
#define VOLTAGE_CONTROLLER_H

#include "main.h"

/* Monitored voltage rails */

typedef enum
{
    VOLTAGE_RAIL_3V3 = 0,
    VOLTAGE_RAIL_5V,
    VOLTAGE_RAIL_24V_MAIN,
    VOLTAGE_RAIL_24V_B,
    VOLTAGE_RAIL_24V_C,
    VOLTAGE_RAIL_24V_D,
    VOLTAGE_RAIL_24V_E,
    VOLTAGE_RAIL_12V_F,
    VOLTAGE_RAIL_COUNT

} Voltage_Rail_t;


/* Output connectors */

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


/*
 * Initialize the voltage controller.
 *
 * All outputs are initially switched OFF.
 * Required rails are then enabled.
 * Voltage monitoring begins after the startup delay.
 */
void Voltage_Controller_Init(void);


/*
 * Execute one voltage-monitoring update.
 *
 * This function should be called periodically
 * from the FreeRTOS voltage task.
 */
void Voltage_Controller_Update(void);


/*
 * Enable or disable a voltage rail.
 */
HAL_StatusTypeDef Voltage_Controller_SetRail(
        Voltage_Rail_t rail,
        uint8_t enable);


/*
 * Manually re-enable a rail after a fault.
 *
 * This function is never called automatically.
 */
HAL_StatusTypeDef Voltage_Controller_ReEnableRail(
        Voltage_Rail_t rail);


/*
 * Enable or disable an output connector.
 *
 * 24V_E and 230V can never be enabled.
 */
HAL_StatusTypeDef Voltage_Controller_SetConnector(
        Voltage_Connector_t connector,
        uint8_t enable);


/*
 * Return latest measured monitor voltage in mV.
 */
uint16_t Voltage_Controller_GetVoltage(
        Voltage_Rail_t rail);


/*
 * Return 1 if the rail is healthy.
 */
uint8_t Voltage_Controller_IsHealthy(
        Voltage_Rail_t rail);


/*
 * Return 1 if any rail has faulted.
 */
uint8_t Voltage_Controller_HasFault(void);


/*
 * Return 1 during the startup delay.
 */
uint8_t Voltage_Controller_IsStarting(void);

#endif /* VOLTAGE_CONTROLLER_H */
