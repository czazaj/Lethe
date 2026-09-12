#include "Water_controller.h"


/* ============================================================
 * External peripherals
 * ============================================================ */

extern TIM_HandleTypeDef htim3;


/* ============================================================
 * GPIO configuration
 * ============================================================ */

/*
 * Sprinkler pump enable
 */
#define SPRINKLER_EN_PORT          GPIOB
#define SPRINKLER_EN_PIN           GPIO_PIN_1

/*
 * Waterfall pump enable
 */
#define WATERFALL_EN_PORT          GPIOD
#define WATERFALL_EN_PIN           GPIO_PIN_0

/*
 * Mist maker enable
 */
#define MIST_EN_PORT               GPIOB
#define MIST_EN_PIN               GPIO_PIN_2

/*
 * Water sensors
 *
 * Sensor output:
 *      HIGH = water available
 *      LOW  = water low
 */
#define SPRINKLER_SENSOR_PORT      GPIOE
#define SPRINKLER_SENSOR_PIN       GPIO_PIN_0

#define MIST_SENSOR_PORT           GPIOE
#define MIST_SENSOR_PIN            GPIO_PIN_1


/* ============================================================
 * Timer configuration
 * ============================================================ */

/*
 * TIM3 CH4 is used for sprinkler PWM.
 */
#define SPRINKLER_PWM_CHANNEL      TIM_CHANNEL_4


/* ============================================================
 * Internal state
 * ============================================================ */

static Water_Level_t sprinkler_water_level = WATER_LEVEL_LOW;
static Water_Level_t mist_water_level      = WATER_LEVEL_LOW;


/*
 * Safety permissions.
 *
 * These are determined automatically from the sensors.
 */
static uint8_t sprinklers_allowed = 0;
static uint8_t mist_allowed       = 0;


/*
 * Current actuator states.
 */
static uint8_t sprinklers_running = 0;
static uint8_t waterfall_running  = 0;
static uint8_t mist_running       = 0;


/*
 * Requested sprinkler PWM.
 *
 * This value is kept even when the sprinkler is OFF.
 *
 * Example:
 *
 *     SetPWM(50)
 *     Off()
 *     On()
 *
 * The sprinkler will start again at 50%.
 */
static uint8_t sprinkler_pwm_percent = 100;


/* ============================================================
 * Private functions
 * ============================================================ */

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


/* ============================================================
 * Initialization
 * ============================================================ */

void Water_Controller_Init(void)
{
    /*
     * Make sure all water-related outputs are OFF
     * during initialization.
     */
    HAL_GPIO_WritePin(
            SPRINKLER_EN_PORT,
            SPRINKLER_EN_PIN,
            GPIO_PIN_RESET);

    HAL_GPIO_WritePin(
            WATERFALL_EN_PORT,
            WATERFALL_EN_PIN,
            GPIO_PIN_RESET);

    HAL_GPIO_WritePin(
            MIST_EN_PORT,
            MIST_EN_PIN,
            GPIO_PIN_RESET);


    /*
     * Start sprinkler PWM.
     */
    HAL_TIM_PWM_Start(
            &htim3,
            SPRINKLER_PWM_CHANNEL);


    /*
     * Set default requested sprinkler PWM to 0%.
     */
    Water_Controller_Sprinklers_SetPWM(0);


    /*
     * Read water sensors immediately.
     */
    Water_Controller_UpdateSensors();
}


/* ============================================================
 * Periodic update
 * ============================================================ */

void Water_Controller_Update(void)
{
    /*
     * Read current reservoir levels.
     */
    Water_Controller_UpdateSensors();


    /*
     * Safety handling is performed inside
     * Water_Controller_UpdateSensors().
     *
     * No scheduling is performed here.
     */
}


/* ============================================================
 * Water sensors
 * ============================================================ */

void Water_Controller_UpdateSensors(void)
{
    /*
     * Read sprinkler reservoir.
     */
    sprinkler_water_level =
            Water_Controller_ReadSprinklerSensor();


    /*
     * Read mist reservoir.
     */
    mist_water_level =
            Water_Controller_ReadMistSensor();


    /* --------------------------------------------------------
     * Update sprinkler permission
     * -------------------------------------------------------- */

    if (sprinkler_water_level == WATER_LEVEL_OK)
    {
        sprinklers_allowed = 1;
    }
    else
    {
        sprinklers_allowed = 0;

        /*
         * Safety shutdown.
         *
         * If the sprinkler reservoir becomes empty while
         * the pump is running, immediately turn it OFF.
         */
        if (sprinklers_running)
        {
            Water_Controller_Sprinklers_Off();
        }
    }


    /* --------------------------------------------------------
     * Update mist permission
     * -------------------------------------------------------- */

    if (mist_water_level == WATER_LEVEL_OK)
    {
        mist_allowed = 1;
    }
    else
    {
        mist_allowed = 0;

        /*
         * Safety shutdown.
         */
        if (mist_running)
        {
            Water_Controller_Mist_Off();
        }
    }
}


/* ============================================================
 * Sensor getters
 * ============================================================ */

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


/* ============================================================
 * Sprinklers
 * ============================================================ */

void Water_Controller_Sprinklers_On(void)
{
    /*
     * Safety interlock.
     *
     * Never allow the sprinkler to start when the reservoir
     * is empty.
     */
    if (!sprinklers_allowed)
    {
        return;
    }


    /*
     * Make sure the requested PWM is applied before enabling
     * the pump.
     */
    Water_Controller_Sprinklers_SetPWM(
            sprinkler_pwm_percent);


    /*
     * Enable sprinkler pump.
     */
    HAL_GPIO_WritePin(
            SPRINKLER_EN_PORT,
            SPRINKLER_EN_PIN,
            GPIO_PIN_SET);

    sprinklers_running = 1;
}


void Water_Controller_Sprinklers_Off(void)
{
    /*
     * Disable sprinkler pump.
     */
    HAL_GPIO_WritePin(
            SPRINKLER_EN_PORT,
            SPRINKLER_EN_PIN,
            GPIO_PIN_RESET);


    /*
     * Set PWM output to zero while OFF.
     *
     * The requested PWM percentage is NOT changed.
     */
    __HAL_TIM_SET_COMPARE(
            &htim3,
            SPRINKLER_PWM_CHANNEL,
            0);

    sprinklers_running = 0;
}


void Water_Controller_Sprinklers_SetPWM(uint8_t percent)
{
    uint32_t period;
    uint32_t compare;


    /*
     * Limit value to 0-100%.
     */
    if (percent > 100U)
    {
        percent = 100U;
    }


    /*
     * Remember requested PWM.
     */
    sprinkler_pwm_percent = percent;


    /*
     * Get current timer period.
     */
    period = __HAL_TIM_GET_AUTORELOAD(&htim3);


    /*
     * Calculate compare value.
     *
     * 0%   -> 0
     * 50%  -> approximately half period
     * 100% -> ARR
     */
    if (percent == 100U)
    {
        compare = period;
    }
    else
    {
        compare = ((uint32_t)percent * period) / 100U;
    }


    /*
     * Prevent compare from exceeding ARR.
     */
    if (compare > period)
    {
        compare = period;
    }


    /*
     * Only apply the PWM directly if the sprinkler
     * is currently running.
     *
     * If it is OFF, the requested percentage is simply
     * remembered and restored when On() is called.
     */
    if (sprinklers_running)
    {
        __HAL_TIM_SET_COMPARE(
                &htim3,
                SPRINKLER_PWM_CHANNEL,
                compare);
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


/* ============================================================
 * Waterfall
 * ============================================================ */

void Water_Controller_Waterfall_On(void)
{
    /*
     * No water sensor is associated with the waterfall.
     *
     * Therefore there is no water-level safety check here.
     */
    HAL_GPIO_WritePin(
            WATERFALL_EN_PORT,
            WATERFALL_EN_PIN,
            GPIO_PIN_SET);

    waterfall_running = 1;
}


void Water_Controller_Waterfall_Off(void)
{
    HAL_GPIO_WritePin(
            WATERFALL_EN_PORT,
            WATERFALL_EN_PIN,
            GPIO_PIN_RESET);

    waterfall_running = 0;
}


uint8_t Water_Controller_Waterfall_IsRunning(void)
{
    return waterfall_running;
}


/* ============================================================
 * Mist / fog
 * ============================================================ */

void Water_Controller_Mist_On(void)
{
    /*
     * Safety interlock.
     */
    if (!mist_allowed)
    {
        return;
    }


    HAL_GPIO_WritePin(
            MIST_EN_PORT,
            MIST_EN_PIN,
            GPIO_PIN_SET);

    mist_running = 1;
}


void Water_Controller_Mist_Off(void)
{
    HAL_GPIO_WritePin(
            MIST_EN_PORT,
            MIST_EN_PIN,
            GPIO_PIN_RESET);

    mist_running = 0;
}


uint8_t Water_Controller_Mist_IsRunning(void)
{
    return mist_running;
}


/* ============================================================
 * Status
 * ============================================================ */

void Water_Controller_GetStatus(
        Water_Controller_Status_t *status)
{
    if (status == NULL)
    {
        return;
    }


    status->sprinkler_reservoir = sprinkler_water_level;
    status->mist_reservoir      = mist_water_level;

    status->sprinklers_allowed  = sprinklers_allowed;
    status->mist_allowed        = mist_allowed;

    status->sprinklers_running  = sprinklers_running;
    status->waterfall_running   = waterfall_running;
    status->mist_running        = mist_running;
}
