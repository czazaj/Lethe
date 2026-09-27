#ifndef WATER_CONTROLLER_H
#define WATER_CONTROLLER_H

#include "main.h"
#include <stdint.h>

/* ============================================================
 * WATER LEVEL
 * ============================================================ */

typedef enum
{
    WATER_LEVEL_OK = 0,
    WATER_LEVEL_LOW

} Water_Level_t;


/* ============================================================
 * WATER CONTROLLER STATUS
 * ============================================================ */

typedef struct
{
    /* Reservoir levels */
    Water_Level_t sprinkler_reservoir;
    Water_Level_t mist_reservoir;

    /* Safety permissions */
    uint8_t sprinklers_allowed;
    uint8_t mist_allowed;

    /* Current actuator states */
    uint8_t sprinklers_running;
    uint8_t waterfall_running;
    uint8_t mist_running;

    /* Current sprinkler PWM */
    uint8_t sprinklers_pwm;

} Water_Controller_Status_t;


/* ============================================================
 * INITIALIZATION
 * ============================================================ */

/*
 * Initialize water-related GPIO and PWM state.
 *
 * Scheduling is NOT performed here.
 */
void Water_Controller_Init(void);


/* ============================================================
 * PERIODIC UPDATE
 * ============================================================ */

/*
 * Update water sensors and safety state.
 *
 * This function:
 *
 *     - reads sprinkler reservoir sensor
 *     - reads mist reservoir sensor
 *     - updates water availability
 *     - disables an affected actuator if its reservoir
 *       becomes empty
 *
 * This function DOES NOT perform scheduling.
 */
void Water_Controller_Update(void);


/*
 * Update only the water sensors.
 */
void Water_Controller_UpdateSensors(void);


/* ============================================================
 * WATER LEVEL
 * ============================================================ */

Water_Level_t Water_Controller_GetSprinklerWaterLevel(void);

Water_Level_t Water_Controller_GetMistWaterLevel(void);

uint8_t Water_Controller_IsSprinklerWaterAvailable(void);

uint8_t Water_Controller_IsMistWaterAvailable(void);


/* ============================================================
 * SPRINKLER PUMP
 * ============================================================ */

/*
 * Turn sprinkler pump ON.
 *
 * The pump will only start when water is available.
 */
void Water_Controller_Sprinklers_On(void);


/*
 * Turn sprinkler pump OFF.
 */
void Water_Controller_Sprinklers_Off(void);


/*
 * Set sprinkler PWM duty cycle.
 *
 * Range:
 *
 *     0   = OFF
 *     100 = maximum
 *
 * The requested PWM is remembered even when the pump
 * is currently OFF.
 */
void Water_Controller_Sprinklers_SetPWM(
    uint8_t percent);


/*
 * Get requested sprinkler PWM.
 */
uint8_t Water_Controller_Sprinklers_GetPWM(void);


/*
 * Return 1 when sprinkler pump is running.
 */
uint8_t Water_Controller_Sprinklers_IsRunning(void);


/* ============================================================
 * WATERFALL
 * ============================================================ */

/*
 * Waterfall has no water-level sensor.
 *
 * Its operation is therefore independent of the reservoir
 * sensors.
 */
void Water_Controller_Waterfall_On(void);

void Water_Controller_Waterfall_Off(void);

uint8_t Water_Controller_Waterfall_IsRunning(void);


/* ============================================================
 * MIST / FOG
 * ============================================================ */

void Water_Controller_Mist_On(void);

void Water_Controller_Mist_Off(void);

uint8_t Water_Controller_Mist_IsRunning(void);


/* ============================================================
 * COMPLETE STATUS
 * ============================================================ */

/*
 * Copy current live water-controller state.
 *
 * This is intended to be used by the ESP32 communication
 * layer when constructing a status packet.
 */
void Water_Controller_GetStatus(
    Water_Controller_Status_t *status);

#endif /* WATER_CONTROLLER_H */
