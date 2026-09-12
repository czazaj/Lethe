#ifndef TEMPERATURE_CONTROLLER_H
#define TEMPERATURE_CONTROLLER_H

#include "main.h"
#include <stdint.h>


/* ============================================================
 * TEMPERATURE SENSOR DEFINITIONS
 * ============================================================ */

typedef enum
{
    TEMPERATURE_SENSOR_LAMP1 = 0,
    TEMPERATURE_SENSOR_LAMP2,
    TEMPERATURE_SENSOR_PCB,
    TEMPERATURE_SENSOR_COUNT

} Temperature_Sensor_t;


/* ============================================================
 * FAN DEFINITIONS
 * ============================================================ */

typedef enum
{
    FAN_PCB = 0,
    FAN_LAMP1,
    FAN_LAMP2,
    FAN_TERRARIUM,
    FAN_COUNT

} Fan_Channel_t;


/* ============================================================
 * INITIALIZATION
 * ============================================================ */

/*
 * Initialize the temperature controller.
 *
 * This starts all four fan PWM outputs at the default
 * 50% duty cycle.
 *
 * The SHT41A is NOT initialized here yet.
 */
void Temperature_Controller_Init(void);


/* ============================================================
 * UPDATE
 * ============================================================ */

/*
 * Update temperature measurements.
 *
 * The NTC temperatures are calculated from the ADC DMA values.
 *
 * SHT41A is intentionally not used yet.
 *
 * This function is intended to be called periodically from
 * the FreeRTOS temperature task.
 */
void Temperature_Controller_Update(void);


/* ============================================================
 * NTC TEMPERATURE READING
 * ============================================================ */

/*
 * Get temperature of a selected NTC.
 *
 * Return value:
 *     Temperature in degrees Celsius * 10
 *
 * Example:
 *
 *     253 = 25.3 °C
 *     250 = 25.0 °C
 *     187 = 18.7 °C
 *
 * This format avoids using floating point in the rest
 * of the application.
 */
int16_t Temperature_Controller_GetTemperature(
    Temperature_Sensor_t sensor);


/*
 * Convenience functions.
 */
int16_t Temperature_Controller_GetLamp1Temperature(void);

int16_t Temperature_Controller_GetLamp2Temperature(void);

int16_t Temperature_Controller_GetPCBTemperature(void);


/* ============================================================
 * FAN CONTROL
 * ============================================================ */

/*
 * Set fan PWM duty cycle.
 *
 * pwm_percent:
 *     0   = OFF
 *     50  = 50%
 *     100 = 100%
 */
void Temperature_Controller_SetFanPWM(
    Fan_Channel_t fan,
    uint8_t pwm_percent);


/*
 * Get current fan PWM duty cycle.
 */
uint8_t Temperature_Controller_GetFanPWM(
    Fan_Channel_t fan);


/*
 * Turn a fan off.
 */
void Temperature_Controller_FanOff(
    Fan_Channel_t fan);


/*
 * Set all fans to the default 50%.
 */
void Temperature_Controller_SetDefaultFanPWM(void);


/* ============================================================
 * SHT41A
 * ============================================================ */

/*
 * These functions are prepared for later implementation.
 *
 * DO NOT call them yet because the SHT41A circuitry is not
 * currently ready.
 */
HAL_StatusTypeDef Temperature_Controller_SHT41_Init(void);

HAL_StatusTypeDef Temperature_Controller_SHT41_Read(
    int16_t *temperature_x10,
    uint16_t *humidity_x10);


/*
 * Convenience functions for the future SHT41A sensor.
 */
int16_t Temperature_Controller_GetTerrariumTemperature(void);

uint16_t Temperature_Controller_GetTerrariumHumidity(void);


#endif /* TEMPERATURE_CONTROLLER_H */
