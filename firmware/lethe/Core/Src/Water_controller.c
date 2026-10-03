#include "Water_controller.h"
#include "main.h"

#include <stddef.h>


/* ========================================================================= */
/* External peripherals                                                      */
/* ========================================================================= */

extern TIM_HandleTypeDef htim3;


/* ========================================================================= */
/* GPIO configuration                                                        */
/* ========================================================================= */

#define SPRINKLER_EN_PORT          GPIOB
#define SPRINKLER_EN_PIN           GPIO_PIN_1

#define WATERFALL_EN_PORT          GPIOD
#define WATERFALL_EN_PIN           GPIO_PIN_0

#define MIST_EN_PORT               GPIOB
#define MIST_EN_PIN                GPIO_PIN_2


/*
 * Sensor behavior:
 *
 * HIGH = water available
 * LOW  = water low
 */

#define SPRINKLER_SENSOR_PORT      GPIOE
#define SPRINKLER_SENSOR_PIN       GPIO_PIN_0

#define MIST_SENSOR_PORT           GPIOE
#define MIST_SENSOR_PIN            GPIO_PIN_1


/* ========================================================================= */
/* Timer configuration                                                       */
/* ========================================================================= */

#define SPRINKLER_PWM_CHANNEL      TIM_CHANNEL_4


/* ========================================================================= */
/* Internal state                                                            */
/* ========================================================================= */

static Water_Level_t sprinkler_water_level = WATER_LEVEL_LOW;
static Water_Level_t mist_water_level      = WATER_LEVEL_LOW;

static uint8_t sprinklers_allowed = 0U;
static uint8_t mist_allowed       = 0U;

static uint8_t sprinklers_running = 0U;
static uint8_t waterfall_running  = 0U;
static uint8_t mist_running       = 0U;

static uint8_t sprinkler_pwm_percent = 100U;


/* ========================================================================= */
/* Private sensor functions                                                  */
/* ========================================================================= */

static Water_Level_t Water_Controller_ReadSprinklerSensor(void)
{
    if (HAL_GPIO_ReadPin(
            SPRINKLER_SENSOR_PORT,
            SPRINKLER_SENSOR_PIN) == GPIO_PIN_RESET)
    {
        return WATER_LEVEL_LOW;
    }

    return WATER_LEVEL_OK;
}


static Water_Level_t Water_Controller_ReadMistSensor(void)
{
    if (HAL_GPIO_ReadPin(
            MIST_SENSOR_PORT,
            MIST_SENSOR_PIN) == GPIO_PIN_RESET)
    {
        return WATER_LEVEL_LOW;
    }

    return WATER_LEVEL_OK;
}


/* ========================================================================= */
/* Initialization                                                            */
/* ========================================================================= */

void Water_Controller_Init(void)
{
    /* Sprinkler OFF */
    HAL_GPIO_WritePin(
        SPRINKLER_EN_PORT,
        SPRINKLER_EN_PIN,
        GPIO_PIN_RESET
    );

    /* Waterfall OFF */
    HAL_GPIO_WritePin(
        WATERFALL_EN_PORT,
        WATERFALL_EN_PIN,
        GPIO_PIN_RESET
    );

    /* Mist OFF */
    HAL_GPIO_WritePin(
        MIST_EN_PORT,
        MIST_EN_PIN,
        GPIO_PIN_RESET
    );

    /*
     * Start sprinkler PWM.
     *
     * The compare value is kept at zero until the sprinkler is actually
     * started.
     */
    HAL_TIM_PWM_Start(
        &htim3,
        SPRINKLER_PWM_CHANNEL
    );

    sprinkler_pwm_percent = 100U;

    __HAL_TIM_SET_COMPARE(
        &htim3,
        SPRINKLER_PWM_CHANNEL,
        0U
    );

    sprinklers_running = 0U;
    waterfall_running = 0U;
    mist_running = 0U;

    Water_Controller_UpdateSensors();
}


/* ========================================================================= */
/* Periodic update                                                           */
/* ========================================================================= */

void Water_Controller_Update(void)
{
    /*
     * This controller does not perform scheduling.
     *
     * Scheduling is handled by the higher-level application/configuration
     * layer.
     *
     * This module only maintains sensor state and safety interlocks.
     */

    Water_Controller_UpdateSensors();
}


/* ========================================================================= */
/* Water sensors                                                             */
/* ========================================================================= */

void Water_Controller_UpdateSensors(void)
{
    sprinkler_water_level =
        Water_Controller_ReadSprinklerSensor();

    mist_water_level =
        Water_Controller_ReadMistSensor();

    /* --------------------------------------------------------------------- */
    /* Sprinkler safety                                                      */
    /* --------------------------------------------------------------------- */

    if (sprinkler_water_level == WATER_LEVEL_OK)
    {
        sprinklers_allowed = 1U;
    }
    else
    {
        sprinklers_allowed = 0U;

        if (sprinklers_running)
        {
            Water_Controller_Sprinklers_Off();
        }
    }

    /* --------------------------------------------------------------------- */
    /* Mist safety                                                           */
    /* --------------------------------------------------------------------- */

    if (mist_water_level == WATER_LEVEL_OK)
    {
        mist_allowed = 1U;
    }
    else
    {
        mist_allowed = 0U;

        if (mist_running)
        {
            Water_Controller_Mist_Off();
        }
    }
}


/* ========================================================================= */
/* Sensor getters                                                            */
/* ========================================================================= */

Water_Level_t Water_Controller_GetSprinklerWaterLevel(void)
{
    return sprinkler_water_level;
}


Water_Level_t Water_Controller_GetMistWaterLevel(void)
{
    return mist_water_level;
}


uint8_t Water_Controller_IsSprinklerWaterAvailable(void)
{
    return sprinklers_allowed;
}


uint8_t Water_Controller_IsMistWaterAvailable(void)
{
    return mist_allowed;
}


/* ========================================================================= */
/* Sprinklers                                                                */
/* ========================================================================= */

void Water_Controller_Sprinklers_On(void)
{
    /*
     * Never allow the sprinkler pump to start with an empty reservoir.
     */
    if (!sprinklers_allowed)
    {
        return;
    }

    /*
     * Apply the requested PWM before enabling the pump.
     */
    Water_Controller_Sprinklers_SetPWM(
        sprinkler_pwm_percent
    );

    HAL_GPIO_WritePin(
        SPRINKLER_EN_PORT,
        SPRINKLER_EN_PIN,
        GPIO_PIN_SET
    );

    sprinklers_running = 1U;
}


void Water_Controller_Sprinklers_Off(void)
{
    HAL_GPIO_WritePin(
        SPRINKLER_EN_PORT,
        SPRINKLER_EN_PIN,
        GPIO_PIN_RESET
    );

    /*
     * The requested PWM remains stored.
     *
     * Only the physical PWM output is forced to zero.
     */
    __HAL_TIM_SET_COMPARE(
        &htim3,
        SPRINKLER_PWM_CHANNEL,
        0U
    );

    sprinklers_running = 0U;
}


void Water_Controller_Sprinklers_SetPWM(uint8_t percent)
{
    uint32_t period;
    uint32_t compare;

    if (percent > 100U)
    {
        percent = 100U;
    }

    sprinkler_pwm_percent = percent;

    period = __HAL_TIM_GET_AUTORELOAD(&htim3);

    if (percent == 100U)
    {
        compare = period;
    }
    else
    {
        compare =
            ((uint32_t)percent * period) / 100U;
    }

    if (compare > period)
    {
        compare = period;
    }

    /*
     * Do not enable PWM output while the pump is OFF.
     *
     * The requested percentage is retained.
     */
    if (sprinklers_running)
    {
        __HAL_TIM_SET_COMPARE(
            &htim3,
            SPRINKLER_PWM_CHANNEL,
            compare
        );
    }
}


uint8_t Water_Controller_Sprinklers_GetPWM(void)
{
    return sprinkler_pwm_percent;
}


uint8_t Water_Controller_Sprinklers_IsRunning(void)
{
    return sprinklers_running;
}


/* ========================================================================= */
/* Waterfall                                                                 */
/* ========================================================================= */

void Water_Controller_Waterfall_On(void)
{
    /*
     * There is intentionally no reservoir safety check here.
     *
     * The waterfall pump has no water-level sensor.
     */

    HAL_GPIO_WritePin(
        WATERFALL_EN_PORT,
        WATERFALL_EN_PIN,
        GPIO_PIN_SET
    );

    waterfall_running = 1U;
}


void Water_Controller_Waterfall_Off(void)
{
    HAL_GPIO_WritePin(
        WATERFALL_EN_PORT,
        WATERFALL_EN_PIN,
        GPIO_PIN_RESET
    );

    waterfall_running = 0U;
}


uint8_t Water_Controller_Waterfall_IsRunning(void)
{
    return waterfall_running;
}


/* ========================================================================= */
/* Mist / fog                                                                */
/* ========================================================================= */

void Water_Controller_Mist_On(void)
{
    /*
     * Never allow mist generation without water.
     */
    if (!mist_allowed)
    {
        return;
    }

    HAL_GPIO_WritePin(
        MIST_EN_PORT,
        MIST_EN_PIN,
        GPIO_PIN_SET
    );

    mist_running = 1U;
}


void Water_Controller_Mist_Off(void)
{
    HAL_GPIO_WritePin(
        MIST_EN_PORT,
        MIST_EN_PIN,
        GPIO_PIN_RESET
    );

    mist_running = 0U;
}


uint8_t Water_Controller_Mist_IsRunning(void)
{
    return mist_running;
}


/* ========================================================================= */
/* Status                                                                    */
/* ========================================================================= */

void Water_Controller_GetStatus(
    Water_Controller_Status_t *status)
{
    if (status == NULL)
    {
        return;
    }

    status->sprinkler_reservoir =
        sprinkler_water_level;

    status->mist_reservoir =
        mist_water_level;

    status->sprinklers_allowed =
        sprinklers_allowed;

    status->mist_allowed =
        mist_allowed;

    status->sprinklers_running =
        sprinklers_running;

    status->waterfall_running =
        waterfall_running;

    status->mist_running =
        mist_running;

    status->sprinkler_pwm_percent =
        sprinkler_pwm_percent;
}
