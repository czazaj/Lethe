#ifndef TEMPERATURE_CONTROLLER_H
#define TEMPERATURE_CONTROLLER_H

#include "main.h"
#include <stdint.h>

/* ============================================================
 * TEMPERATURE SENSORS
 * ============================================================ */

typedef enum
{
    TEMPERATURE_SENSOR_LAMP1 = 0,
    TEMPERATURE_SENSOR_LAMP2,
    TEMPERATURE_SENSOR_PCB,

    TEMPERATURE_SENSOR_COUNT

} Temperature_Sensor_t;


/* ============================================================
 * FAN CHANNELS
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
 * LIVE TEMPERATURE STATUS
 * ============================================================ */

/*
 * All temperatures are stored as °C * 10.
 *
 * Example:
 *
 *     253 = 25.3 °C
 *     250 = 25.0 °C
 */
typedef struct
{
    int16_t lamp1_temperature_x10;
    int16_t lamp2_temperature_x10;
    int16_t pcb_temperature_x10;

    /*
     * Terrarium temperature will remain 0 until the
     * SHT41A is implemented.
     */
    int16_t terrarium_temperature_x10;

    /*
     * Relative humidity, %RH * 10.
     *
     * 0 until SHT41A is implemented.
     */
    uint16_t terrarium_humidity_x10;

} Temperature_Controller_Status_t;


/* ============================================================
 * INITIALIZATION
 * ============================================================ */

/*
 * Initialize temperature controller.
 *
 * Starts all fan PWM channels and sets them to the
 * default fan speed.
 *
 * SHT41A is NOT initialized yet.
 */
void Temperature_Controller_Init(void);


/* ============================================================
 * PERIODIC UPDATE
 * ============================================================ */

/*
 * Update all temperature measurements.
 *
 * Reads the latest ADC DMA values for:
 *
 *     - Lamp 1 NTC
 *     - Lamp 2 NTC
 *     - PCB NTC
 *
 * SHT41A is currently not used.
 *
 * Call periodically from the temperature task.
 */
void Temperature_Controller_Update(void);


/* ============================================================
 * TEMPERATURE READOUT
 * ============================================================ */

/*
 * Return temperature of selected NTC.
 *
 * Return value:
 *     °C * 10
 */
int16_t Temperature_Controller_GetTemperature(
    Temperature_Sensor_t sensor);


/*
 * Convenience functions.
 */
int16_t Temperature_Controller_GetLamp1Temperature(void);

int16_t Temperature_Controller_GetLamp2Temperature(void);

int16_t Temperature_Controller_GetPCBTemperature(void);

int16_t Temperature_Controller_GetTerrariumTemperature(void);

uint16_t Temperature_Controller_GetTerrariumHumidity(void);


/*
 * Copy the complete live temperature state.
 */
void Temperature_Controller_GetStatus(
    Temperature_Controller_Status_t *status);


/* ============================================================
 * FAN CONTROL
 * ============================================================ */

/*
 * Set fan PWM duty cycle.
 *
 * Range:
 *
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
 * Turn fan OFF.
 */
void Temperature_Controller_FanOff(
    Fan_Channel_t fan);


/*
 * Set all fans to the default PWM.
 */
void Temperature_Controller_SetDefaultFanPWM(void);


/* ============================================================
 * SHT41A
 * ============================================================ */

/*
 * SHT41A support is prepared but currently disabled.
 *
 * Do not communicate with the sensor until its circuitry
 * is ready.
 */
HAL_StatusTypeDef Temperature_Controller_SHT41_Init(void);

HAL_StatusTypeDef Temperature_Controller_SHT41_Read(
    int16_t *temperature_x10,
    uint16_t *humidity_x10);


#endif /* TEMPERATURE_CONTROLLER_H */
