#include "LED_controller.h"

#include "cmsis_os2.h"


extern TIM_HandleTypeDef htim3;
extern TIM_HandleTypeDef htim4;


/* ============================================================
 * LED -> PWM TIMER MAPPING
 * ============================================================ */

#define LED_WHITE_TIMER       (&htim3)
#define LED_WHITE_CHANNEL     TIM_CHANNEL_2

#define LED_RED_TIMER         (&htim3)
#define LED_RED_CHANNEL       TIM_CHANNEL_1

#define LED_GREEN_TIMER       (&htim4)
#define LED_GREEN_CHANNEL     TIM_CHANNEL_4

#define LED_BLUE_TIMER        (&htim4)
#define LED_BLUE_CHANNEL      TIM_CHANNEL_3

#define LED_CHANNEL5_TIMER    (&htim4)
#define LED_CHANNEL5_CHANNEL  TIM_CHANNEL_2

#define LED_CHANNEL6_TIMER    (&htim4)
#define LED_CHANNEL6_CHANNEL  TIM_CHANNEL_1


/* ============================================================
 * Internal helper
 * ============================================================ */

static void LED_GetTimerChannel(LED_Channel_t channel,
                                TIM_HandleTypeDef **htim,
                                uint32_t *timer_channel)
{
    switch (channel)
    {
        case LED_WHITE:
            *htim = LED_WHITE_TIMER;
            *timer_channel = LED_WHITE_CHANNEL;
            break;

        case LED_RED:
            *htim = LED_RED_TIMER;
            *timer_channel = LED_RED_CHANNEL;
            break;

        case LED_GREEN:
            *htim = LED_GREEN_TIMER;
            *timer_channel = LED_GREEN_CHANNEL;
            break;

        case LED_BLUE:
            *htim = LED_BLUE_TIMER;
            *timer_channel = LED_BLUE_CHANNEL;
            break;

        case LED_CHANNEL_5:
            *htim = LED_CHANNEL5_TIMER;
            *timer_channel = LED_CHANNEL5_CHANNEL;
            break;

        case LED_CHANNEL_6:
            *htim = LED_CHANNEL6_TIMER;
            *timer_channel = LED_CHANNEL6_CHANNEL;
            break;

        default:
            *htim = NULL;
            *timer_channel = 0;
            break;
    }
}


/* ============================================================
 * LED_Init
 * ============================================================ */

void LED_Init(void)
{
    TIM_HandleTypeDef *htim;
    uint32_t channel;

    for (uint8_t i = 0; i < LED_CHANNEL_COUNT; i++)
    {
        LED_GetTimerChannel(
            (LED_Channel_t)i,
            &htim,
            &channel
        );

        if (htim != NULL)
        {
            HAL_TIM_PWM_Start(htim, channel);

            /*
             * Start with LED OFF.
             */
            __HAL_TIM_SET_COMPARE(htim, channel, 0);
        }
    }
}


/* ============================================================
 * LED_Set
 * ============================================================ */

void LED_Set(LED_Channel_t channel,
             uint8_t intensity,
             uint32_t on_time,
             uint32_t off_time)
{
    TIM_HandleTypeDef *htim;
    uint32_t timer_channel;
    uint32_t arr;
    uint32_t compare;


    if (intensity > 100U)
    {
        intensity = 100U;
    }


    /*
     * Currently unused.
     * Reserved for future scheduling functionality.
     */
    (void)on_time;
    (void)off_time;


    LED_GetTimerChannel(
        channel,
        &htim,
        &timer_channel
    );


    if (htim == NULL)
    {
        return;
    }


    arr = __HAL_TIM_GET_AUTORELOAD(htim);


    if (intensity == 100U)
    {
        compare = arr;
    }
    else
    {
        compare = ((uint32_t)intensity * arr) / 100U;
    }


    __HAL_TIM_SET_COMPARE(
        htim,
        timer_channel,
        compare
    );
}


/* ============================================================
 * LED_Off
 * ============================================================ */

void LED_Off(LED_Channel_t channel)
{
    LED_Set(channel, 0, 0, 0);
}


/* ============================================================
 * LED_Rise
 * ============================================================ */

void LED_Rise(LED_Channel_t channel,
              uint32_t duration_ms)
{
    uint32_t step_delay;


    /*
     * 0% -> 100%
     */

    step_delay = duration_ms / 100U;

    if (step_delay == 0U)
    {
        step_delay = 1U;
    }


    for (uint8_t intensity = 0;
         intensity <= 100U;
         intensity++)
    {
        LED_Set(
            channel,
            intensity,
            0,
            0
        );

        /*
         * FreeRTOS delay.
         *
         * This blocks only the current task.
         */
        osDelay(step_delay);
    }
}


/* ============================================================
 * LED_Fall
 * ============================================================ */

void LED_Fall(LED_Channel_t channel,
              uint32_t duration_ms)
{
    uint32_t step_delay;


    /*
     * 100% -> 0%
     */

    step_delay = duration_ms / 100U;

    if (step_delay == 0U)
    {
        step_delay = 1U;
    }


    for (int intensity = 100;
         intensity >= 0;
         intensity--)
    {
        LED_Set(
            channel,
            (uint8_t)intensity,
            0,
            0
        );

        /*
         * FreeRTOS delay.
         *
         * This blocks only the current task.
         */
        osDelay(step_delay);
    }


    LED_Off(channel);
}


/* ============================================================
 * LED_GetIntensity
 * ============================================================ */

uint8_t LED_GetIntensity(LED_Channel_t channel)
{
    TIM_HandleTypeDef *htim;
    uint32_t timer_channel;
    uint32_t arr;
    uint32_t compare;


    LED_GetTimerChannel(
        channel,
        &htim,
        &timer_channel
    );


    if (htim == NULL)
    {
        return 0;
    }


    arr = __HAL_TIM_GET_AUTORELOAD(htim);

    compare = __HAL_TIM_GET_COMPARE(
        htim,
        timer_channel
    );


    if (arr == 0U)
    {
        return 0;
    }


    if (compare >= arr)
    {
        return 100U;
    }


    return (uint8_t)(
        ((uint32_t)compare * 100U) / arr
    );
}


/* ============================================================
 * LED_IsOn
 * ============================================================ */

uint8_t LED_IsOn(LED_Channel_t channel)
{
    return LED_GetIntensity(channel) > 0U;
}
