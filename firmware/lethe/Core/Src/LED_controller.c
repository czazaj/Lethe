
#include "LED_controller.h"
#include "FRAM_config.h"
#include "Debug.h"
#include "main.h"

#include <stddef.h>
#include <stdint.h>

/* ========================================================================= */
/* External timers                                                           */
/* ========================================================================= */

extern TIM_HandleTypeDef htim3;
extern TIM_HandleTypeDef htim4;

/* ========================================================================= */
/* LED hardware mapping                                                      */
/* ========================================================================= */

#define LED_WHITE_TIMER       (&htim3)
#define LED_WHITE_CHANNEL     TIM_CHANNEL_2

#define LED_RED_TIMER         (&htim3)
#define LED_RED_CHANNEL       TIM_CHANNEL_1

#define LED_GREEN_TIMER       (&htim4)
#define LED_GREEN_CHANNEL     TIM_CHANNEL_4

#define LED_BLUE_TIMER        (&htim4)
#define LED_BLUE_CHANNEL      TIM_CHANNEL_3

#define LED_CH5_TIMER         (&htim4)
#define LED_CH5_CHANNEL       TIM_CHANNEL_2

#define LED_CH6_TIMER         (&htim4)
#define LED_CH6_CHANNEL       TIM_CHANNEL_1

typedef struct
{
    TIM_HandleTypeDef *timer;
    uint32_t channel;
} LED_Hardware_t;

typedef struct
{
    uint8_t active;
    uint8_t start_percent;
    uint8_t target_percent;
    uint32_t start_time;
    uint32_t duration_ms;
} LED_Transition_t;

static const LED_Hardware_t led_hardware[LED_CHANNEL_COUNT] =
{
    { LED_WHITE_TIMER, LED_WHITE_CHANNEL },
    { LED_RED_TIMER,   LED_RED_CHANNEL   },
    { LED_GREEN_TIMER, LED_GREEN_CHANNEL },
    { LED_BLUE_TIMER,  LED_BLUE_CHANNEL  },
    { LED_CH5_TIMER,   LED_CH5_CHANNEL   },
    { LED_CH6_TIMER,   LED_CH6_CHANNEL   }
};

static const char * const led_names[LED_CHANNEL_COUNT] =
{
    "White", "Red", "Green", "Blue", "Ch5", "Ch6"
};

static uint8_t led_intensity[LED_CHANNEL_COUNT];
static LED_Transition_t led_transition[LED_CHANNEL_COUNT];

/* ========================================================================= */
/* Private helpers                                                           */
/* ========================================================================= */

static uint32_t LED_PercentToCompare(
    LED_Channel_t channel,
    uint8_t percent)
{
    uint32_t arr;

    if (channel >= LED_CHANNEL_COUNT)
    {
        return 0U;
    }

    if (percent > 100U)
    {
        percent = 100U;
    }

    arr = __HAL_TIM_GET_AUTORELOAD(led_hardware[channel].timer);

    if (percent == 100U)
    {
        return arr;
    }

    return ((uint32_t)percent * arr + 50U) / 100U;
}

static void LED_ApplyIntensity(
    LED_Channel_t channel,
    uint8_t percent)
{
    if (channel >= LED_CHANNEL_COUNT)
    {
        return;
    }

    if (percent > 100U)
    {
        percent = 100U;
    }

    __HAL_TIM_SET_COMPARE(
        led_hardware[channel].timer,
        led_hardware[channel].channel,
        LED_PercentToCompare(channel, percent));

    led_intensity[channel] = percent;
}

static void LED_StartTransition(
    LED_Channel_t channel,
    uint8_t target_percent,
    uint32_t duration_ms)
{
    if (channel >= LED_CHANNEL_COUNT)
    {
        return;
    }

    if (target_percent > 100U)
    {
        target_percent = 100U;
    }

    if (duration_ms == 0U)
    {
        led_transition[channel].active = 0U;
        LED_ApplyIntensity(channel, target_percent);
        return;
    }

    led_transition[channel].active = 1U;
    led_transition[channel].start_percent = led_intensity[channel];
    led_transition[channel].target_percent = target_percent;
    led_transition[channel].start_time = HAL_GetTick();
    led_transition[channel].duration_ms = duration_ms;
}

/* ========================================================================= */
/* Initialization                                                            */
/* ========================================================================= */

/*
 * FRAM must already have been initialized and loaded before this function.
 *
 * Saved enabled channels restore their target brightness.
 * Disabled channels are started at 0%.
 */
void LED_Init(void)
{
    FlashConfigData_t *config = Flash_Config_GetData();
    uint8_t i;

    Debug_Printf("[LED] Initialization started\r\n");

    for (i = 0U; i < LED_CHANNEL_COUNT; i++)
    {
        HAL_StatusTypeDef pwm_status;

        pwm_status = HAL_TIM_PWM_Start(
            led_hardware[i].timer,
            led_hardware[i].channel);

        led_intensity[i] = 0U;
        led_transition[i].active = 0U;
        led_transition[i].start_percent = 0U;
        led_transition[i].target_percent = 0U;
        led_transition[i].start_time = 0U;
        led_transition[i].duration_ms = 0U;

        __HAL_TIM_SET_COMPARE(
            led_hardware[i].timer,
            led_hardware[i].channel,
            0U);

        if (pwm_status != HAL_OK)
        {
            Debug_Printf(
                "[LED] ERROR: PWM start failed for %s\r\n",
                led_names[i]);
            continue;
        }

        if (config != NULL)
        {
            uint8_t enabled =
                config->led.channel[i].enabled;

            uint8_t target =
                config->led.channel[i].target_percent;

            if (target > 100U)
            {
                Debug_Printf(
                    "[LED] WARNING: %s target %u%% is invalid; clamping to 100%%\r\n",
                    led_names[i],
                    (unsigned int)target);

                target = 100U;
            }

            if (enabled != 0U)
            {
                LED_ApplyIntensity((LED_Channel_t)i, target);
            }
            else
            {
                LED_ApplyIntensity((LED_Channel_t)i, 0U);
            }

            Debug_Printf(
                "[LED] %s restored: enabled=%u, target=%u%%, applied=%u%%\r\n",
                led_names[i],
                (unsigned int)(enabled != 0U),
                (unsigned int)target,
                (unsigned int)led_intensity[i]);
        }
        else
        {
            LED_ApplyIntensity((LED_Channel_t)i, 0U);

            Debug_Printf(
                "[LED] WARNING: FRAM configuration pointer is NULL; %s set to 0%%\r\n",
                led_names[i]);
        }
    }

    Debug_Printf("[LED] Initialization complete\r\n");
}

/* ========================================================================= */
/* Periodic update                                                           */
/* ========================================================================= */

void LED_Update(void)
{
    uint8_t i;
    uint32_t now = HAL_GetTick();

    for (i = 0U; i < LED_CHANNEL_COUNT; i++)
    {
        uint32_t elapsed;
        int32_t difference;
        int32_t value;

        if (led_transition[i].active == 0U)
        {
            continue;
        }

        elapsed = now - led_transition[i].start_time;

        if (elapsed >= led_transition[i].duration_ms)
        {
            LED_ApplyIntensity(
                (LED_Channel_t)i,
                led_transition[i].target_percent);

            led_transition[i].active = 0U;

            Debug_Printf(
                "[LED] %s transition complete: %u%%\r\n",
                led_names[i],
                (unsigned int)led_intensity[i]);

            continue;
        }

        difference =
            (int32_t)led_transition[i].target_percent -
            (int32_t)led_transition[i].start_percent;

        value =
            (int32_t)led_transition[i].start_percent +
            (difference * (int32_t)elapsed) /
            (int32_t)led_transition[i].duration_ms;

        if (value < 0)
        {
            value = 0;
        }
        else if (value > 100)
        {
            value = 100;
        }

        LED_ApplyIntensity((LED_Channel_t)i, (uint8_t)value);
    }
}

/* ========================================================================= */
/* Direct LED control                                                        */
/* ========================================================================= */

void LED_Set(LED_Channel_t channel, uint8_t intensity)
{
    if (channel >= LED_CHANNEL_COUNT)
    {
        Debug_Printf("[LED] ERROR: invalid channel %u\r\n",
                     (unsigned int)channel);
        return;
    }

    if (intensity > 100U)
    {
        intensity = 100U;
    }

    led_transition[channel].active = 0U;
    LED_ApplyIntensity(channel, intensity);

    Debug_Printf(
        "[LED] %s set to %u%%\r\n",
        led_names[channel],
        (unsigned int)intensity);
}

void LED_Off(LED_Channel_t channel)
{
    LED_Set(channel, 0U);
}

/* ========================================================================= */
/* Non-blocking rise                                                         */
/* ========================================================================= */

void LED_Rise(
    LED_Channel_t channel,
    uint8_t target_percent,
    uint32_t duration_ms)
{
    if (channel >= LED_CHANNEL_COUNT)
    {
        return;
    }

    if (target_percent < led_intensity[channel])
    {
        target_percent = led_intensity[channel];
    }

    Debug_Printf(
        "[LED] %s rising toward %u%% over %lu ms\r\n",
        led_names[channel],
        (unsigned int)target_percent,
        (unsigned long)duration_ms);

    LED_StartTransition(channel, target_percent, duration_ms);
}

/* ========================================================================= */
/* Non-blocking fall                                                         */
/* ========================================================================= */

void LED_Fall(
    LED_Channel_t channel,
    uint8_t target_percent,
    uint32_t duration_ms)
{
    if (channel >= LED_CHANNEL_COUNT)
    {
        return;
    }

    if (target_percent > led_intensity[channel])
    {
        target_percent = led_intensity[channel];
    }

    Debug_Printf(
        "[LED] %s falling toward %u%% over %lu ms\r\n",
        led_names[channel],
        (unsigned int)target_percent,
        (unsigned long)duration_ms);

    LED_StartTransition(channel, target_percent, duration_ms);
}

/* ========================================================================= */
/* Get intensity                                                             */
/* ========================================================================= */

uint8_t LED_GetIntensity(LED_Channel_t channel)
{
    if (channel >= LED_CHANNEL_COUNT)
    {
        return 0U;
    }

    return led_intensity[channel];
}

/* ========================================================================= */
/* Is LED on                                                                 */
/* ========================================================================= */

uint8_t LED_IsOn(LED_Channel_t channel)
{
    if (channel >= LED_CHANNEL_COUNT)
    {
        return 0U;
    }

    return (led_intensity[channel] > 0U) ? 1U : 0U;
}

/* ========================================================================= */
/* Is transition active                                                      */
/* ========================================================================= */

uint8_t LED_IsTransitionActive(LED_Channel_t channel)
{
    if (channel >= LED_CHANNEL_COUNT)
    {
        return 0U;
    }

    return led_transition[channel].active;
}

/* ========================================================================= */
/* Get all intensities                                                       */
/* ========================================================================= */

void LED_GetAllIntensities(uint8_t *intensities)
{
    uint8_t i;

    if (intensities == NULL)
    {
        return;
    }

    for (i = 0U; i < LED_CHANNEL_COUNT; i++)
    {
        intensities[i] = led_intensity[i];
    }
}
