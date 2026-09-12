#ifndef LED_CONTROLLER_H
#define LED_CONTROLLER_H

#include "main.h"


/*
 * LED channels
 *
 * Add/remove channels here if the hardware changes.
 */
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


/*
 * Set LED intensity.
 *
 * intensity:
 *     0   = OFF
 *     100 = maximum intensity
 *
 * on_time / off_time:
 *     Reserved for future scheduling functionality.
 */
void LED_Set(LED_Channel_t channel,
             uint8_t intensity,
             uint32_t on_time,
             uint32_t off_time);


/*
 * Start PWM on all LED channels.
 */
void LED_Init(void);


/*
 * Smooth transitions.
 *
 * These functions use the FreeRTOS delay function so that
 * the calling task is blocked without blocking the entire
 * MCU.
 */
void LED_Rise(LED_Channel_t channel,
              uint32_t duration_ms);

void LED_Fall(LED_Channel_t channel,
              uint32_t duration_ms);


/*
 * Turn channel off.
 */
void LED_Off(LED_Channel_t channel);


/*
 * Return current PWM intensity, 0-100%.
 */
uint8_t LED_GetIntensity(LED_Channel_t channel);


/*
 * Return 1 if LED intensity is greater than 0.
 */
uint8_t LED_IsOn(LED_Channel_t channel);

#endif /* LED_CONTROLLER_H */
