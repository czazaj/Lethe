#ifndef WATER_CONTROLLER_H
#define WATER_CONTROLLER_H

#include "main.h"
#include <stdint.h>

/* ============================================================
 * Water level
 * ============================================================ */

typedef enum
{
    WATER_LEVEL_OK = 0,
    WATER_LEVEL_LOW

} Water_Level_t;


/* ============================================================
 * Controller status
 * ============================================================ */

typedef struct
{
    /* Reservoir levels */
    Water_Level_t sprinkler_reservoir;
    Water_Level_t mist_reservoir;

    /* Safety permissions */
    uint8_t sprinklers_allowed;
    uint8_t mist_allowed;

    /*
     * Current actuator states
     *
     * 1 = running
     * 0 = off
     */
    uint8_t sprinklers_running;
    uint8_t waterfall_running;
    uint8_t mist_running;

} Water_Controller_Status_t;


/* ============================================================
 * Initialization
 *
 * Call once after GPIO and timer initialization.
 * ============================================================ */

void Water_Controller_Init(void);


/* ============================================================
 * Periodic update
 *
 * Call periodically, e.g. every 500 ms.
 *
 * This function:
 *  - reads both water sensors
 *  - updates reservoir states
 *  - updates safety permissions
 *  - turns off an actuator if its reservoir becomes empty
 *
 * This function DOES NOT perform scheduling.
 * ============================================================ */

void Water_Controller_Update(void);


/* ============================================================
 * Water sensors
 * ============================================================ */

void Water_Controller_UpdateSensors(void);

Water_Level_t Water_Controller_GetSprinklerWaterLevel(void);
Water_Level_t Water_Controller_GetMistWaterLevel(void);

uint8_t Water_Controller_IsSprinklerWaterAvailable(void);
uint8_t Water_Controller_IsMistWaterAvailable(void);


/* ============================================================
 * Sprinklers
 * ============================================================ */

/*
 * Turn sprinkler pump ON.
 *
 * The pump will only turn on if water is available.
 */
void Water_Controller_Sprinklers_On(void);

/*
 * Turn sprinkler pump OFF.
 */
void Water_Controller_Sprinklers_Off(void);

/*
 * Set sprinkler pump PWM duty cycle.
 *
 * Range:
 *      0 - 100 %
 *
 * The selected value is remembered even while the pump
 * is turned OFF.
 */
void Water_Controller_Sprinklers_SetPWM(uint8_t percent);

uint8_t Water_Controller_Sprinklers_GetPWM(void);

uint8_t Water_Controller_Sprinklers_IsRunning(void);


/* ============================================================
 * Waterfall
 * ============================================================ */

/*
 * Waterfall has no water-level sensor.
 *
 * Therefore its operation is independent of the two
 * water sensors.
 */
void Water_Controller_Waterfall_On(void);
void Water_Controller_Waterfall_Off(void);

uint8_t Water_Controller_Waterfall_IsRunning(void);


/* ============================================================
 * Mist / fog
 * ============================================================ */

void Water_Controller_Mist_On(void);
void Water_Controller_Mist_Off(void);

uint8_t Water_Controller_Mist_IsRunning(void);


/* ============================================================
 * Status
 * ============================================================ */

void Water_Controller_GetStatus(
        Water_Controller_Status_t *status);


#endif /* WATER_CONTROLLER_H */
