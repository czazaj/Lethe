#ifndef LED_CONTROLLER_H
#define LED_CONTROLLER_H

#include "main.h"
#include <stdint.h>

/* ============================================================
 * LED CHANNELS
 * ============================================================ */

typedef enum
{
    LED_WHITE = 0,
    LED_RED,
    LED_GREEN,
    LED_BLUE,
    LED_CHANNEL_5,
    LED_CHANNEL_6,

    LED_CHANNEL_COUNT

} LED_Channel_t;


/* ============================================================
 * INITIALIZATION
 * ============================================================ */

/*
 * Initialize all LED PWM channels.
 *
 * All channels are started and initially set to 0%.
 */
void LED_Init(void);


/* ============================================================
 * DIRECT LED CONTROL
 * ============================================================ */

/*
 * Set LED intensity.
 *
 * intensity:
 *     0   = OFF
 *     100 = maximum intensity
 *
 * Scheduling is NOT handled here.
 * The higher-level scheduler/configuration layer decides
 * when this function is called.
 */
void LED_Set(
    LED_Channel_t channel,
    uint8_t intensity);


/*
 * Turn LED channel completely OFF.
 */
void LED_Off(
    LED_Channel_t channel);


/* ============================================================
 * SMOOTH TRANSITIONS
 * ============================================================ */

/*
 * Start a smooth transition from the current intensity
 * to 100%.
 *
 * duration_ms:
 *     Duration of the transition.
 *
 * The function is NON-BLOCKING.
 *
 * LED_Update() must be called periodically for the transition
 * to progress.
 */
void LED_Rise(
    LED_Channel_t channel,
    uint32_t duration_ms);


/*
 * Start a smooth transition from the current intensity
 * to 0%.
 *
 * The function is NON-BLOCKING.
 *
 * LED_Update() must be called periodically.
 */
void LED_Fall(
    LED_Channel_t channel,
    uint32_t duration_ms);


/*
 * Update active LED transitions.
 *
 * Call periodically from the LED task.
 *
 * Recommended period:
 *     approximately 10 ms
 */
void LED_Update(void);


/*
 * Return 1 if a transition is currently active.
 */
uint8_t LED_IsTransitionActive(
    LED_Channel_t channel);


/* ============================================================
 * CURRENT STATE
 * ============================================================ */

/*
 * Return current LED intensity.
 *
 * Range:
 *     0...100 %
 */
uint8_t LED_GetIntensity(
    LED_Channel_t channel);


/*
 * Return 1 if LED intensity is greater than 0%.
 */
uint8_t LED_IsOn(
    LED_Channel_t channel);


/*
 * Copy all current LED intensities into the supplied array.
 *
 * The array must contain LED_CHANNEL_COUNT elements.
 */
void LED_GetAllIntensities(
    uint8_t *intensities);

#endif /* LED_CONTROLLER_H */
