
#include "Water_controller.h"
#include "FRAM_config.h"
#include "Debug.h"
#include "main.h"

#include <stddef.h>
#include <stdint.h>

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

/* HIGH = water available; LOW = water low. */
#define SPRINKLER_SENSOR_PORT      GPIOE
#define SPRINKLER_SENSOR_PIN       GPIO_PIN_0

#define MIST_SENSOR_PORT           GPIOE
#define MIST_SENSOR_PIN            GPIO_PIN_1

#define SPRINKLER_PWM_CHANNEL      TIM_CHANNEL_4

/* ========================================================================= */
/* Internal state                                                            */
/* ========================================================================= */

static Water_Level_t sprinkler_water_level = WATER_LEVEL_LOW;
static Water_Level_t mist_water_level = WATER_LEVEL_LOW;

static uint8_t sprinklers_allowed = 0U;
static uint8_t mist_allowed = 0U;

static uint8_t sprinklers_running = 0U;
static uint8_t waterfall_running = 0U;
static uint8_t mist_running = 0U;

static uint8_t sprinkler_pwm_percent = 100U;

/* ========================================================================= */
/* Private sensor functions                                                  */
/* ========================================================================= */

static Water_Level_t Water_Controller_ReadSprinklerSensor(void)
{
    return (HAL_GPIO_ReadPin(
                SPRINKLER_SENSOR_PORT,
                SPRINKLER_SENSOR_PIN) == GPIO_PIN_RESET)
        ? WATER_LEVEL_LOW
        : WATER_LEVEL_OK;
}

static Water_Level_t Water_Controller_ReadMistSensor(void)
{
    return (HAL_GPIO_ReadPin(
                MIST_SENSOR_PORT,
                MIST_SENSOR_PIN) == GPIO_PIN_RESET)
        ? WATER_LEVEL_LOW
        : WATER_LEVEL_OK;
}

static void Water_Controller_LogSchedule(
    const char *name,
    const FlashConfig_WaterSchedule_t *schedule)
{
    uint8_t i;

    if (schedule == NULL)
    {
        return;
    }

    for (i = 0U; i < LETHE_MAX_WATER_EVENTS; i++)
    {
        const FlashConfig_WaterEvent_t *event = &schedule->event[i];

        Debug_Printf(
            "[Water] %s event %u: enabled=%u, start=%u min, duration=%u min\r\n",
            name,
            (unsigned int)i,
            (unsigned int)(event->enabled != 0U),
            (unsigned int)event->start_minute,
            (unsigned int)event->duration_minutes);
    }
}

/* ========================================================================= */
/* Initialization                                                            */
/* ========================================================================= */

void Water_Controller_Init(void)
{
    FlashConfigData_t *config = Flash_Config_GetData();
    HAL_StatusTypeDef pwm_status;

    Debug_Printf("[Water] Initialization started\r\n");

    /* Always leave pumps OFF during initialization. */
    HAL_GPIO_WritePin(SPRINKLER_EN_PORT, SPRINKLER_EN_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(WATERFALL_EN_PORT, WATERFALL_EN_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(MIST_EN_PORT, MIST_EN_PIN, GPIO_PIN_RESET);

    sprinklers_running = 0U;
    waterfall_running = 0U;
    mist_running = 0U;

    /* Start the sprinkler PWM with its physical output at zero. */
    pwm_status = HAL_TIM_PWM_Start(&htim3, SPRINKLER_PWM_CHANNEL);

    __HAL_TIM_SET_COMPARE(&htim3, SPRINKLER_PWM_CHANNEL, 0U);

    if (pwm_status != HAL_OK)
    {
        Debug_Printf("[Water] ERROR: sprinkler PWM start failed\r\n");
    }
    else
    {
        Debug_Printf("[Water] Sprinkler PWM started; output held at 0\r\n");
    }

    /*
     * The current FRAM schema stores water schedules, not a manual
     * sprinkler PWM setting. The scheduler reads the shared config and
     * decides when an event should activate an output.
     */
    if (config != NULL)
    {
        Debug_Printf("[Water] Saved schedules loaded from shared configuration\r\n");

        Water_Controller_LogSchedule(
            "Sprinklers", &config->water.sprinklers);

        Water_Controller_LogSchedule(
            "Waterfall", &config->water.waterfall);

        Water_Controller_LogSchedule(
            "Mist", &config->water.mist);
    }
    else
    {
        Debug_Printf(
            "[Water] WARNING: FRAM configuration pointer is NULL; schedules unavailable\r\n");
    }

    Water_Controller_UpdateSensors();

    Debug_Printf(
        "[Water] Initialization complete; pumps remain OFF until commanded\r\n");
}

/* ========================================================================= */
/* Periodic update                                                           */
/* ========================================================================= */

void Water_Controller_Update(void)
{
    /* Scheduling is handled by the higher-level application layer. */
    Water_Controller_UpdateSensors();
}

/* ========================================================================= */
/* Water sensors                                                             */
/* ========================================================================= */

void Water_Controller_UpdateSensors(void)
{
    Water_Level_t previous_sprinkler_level = sprinkler_water_level;
    Water_Level_t previous_mist_level = mist_water_level;

    sprinkler_water_level = Water_Controller_ReadSprinklerSensor();
    mist_water_level = Water_Controller_ReadMistSensor();

    sprinklers_allowed =
        (sprinkler_water_level == WATER_LEVEL_OK) ? 1U : 0U;

    mist_allowed =
        (mist_water_level == WATER_LEVEL_OK) ? 1U : 0U;

    if (sprinkler_water_level != previous_sprinkler_level)
    {
        Debug_Printf(
            "[Water] Sprinkler reservoir: %s\r\n",
            (sprinkler_water_level == WATER_LEVEL_OK)
                ? "water available"
                : "LOW");
    }

    if (mist_water_level != previous_mist_level)
    {
        Debug_Printf(
            "[Water] Mist reservoir: %s\r\n",
            (mist_water_level == WATER_LEVEL_OK)
                ? "water available"
                : "LOW");
    }

    /* Stop the affected pump immediately if its reservoir becomes low. */
    if ((sprinklers_allowed == 0U) && (sprinklers_running != 0U))
    {
        Debug_Printf(
            "[Water] SAFETY: stopping sprinklers because reservoir is LOW\r\n");
        Water_Controller_Sprinklers_Off();
    }

    if ((mist_allowed == 0U) && (mist_running != 0U))
    {
        Debug_Printf(
            "[Water] SAFETY: stopping mist because reservoir is LOW\r\n");
        Water_Controller_Mist_Off();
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
    if (sprinklers_allowed == 0U)
    {
        Debug_Printf(
            "[Water] BLOCKED: sprinkler start rejected; reservoir is LOW\r\n");
        return;
    }

    if (sprinklers_running != 0U)
    {
        return;
    }

    Water_Controller_Sprinklers_SetPWM(sprinkler_pwm_percent);

    HAL_GPIO_WritePin(
        SPRINKLER_EN_PORT,
        SPRINKLER_EN_PIN,
        GPIO_PIN_SET);

    sprinklers_running = 1U;

    Debug_Printf(
        "[Water] Sprinklers ON, requested PWM=%u%%\r\n",
        (unsigned int)sprinkler_pwm_percent);
}

void Water_Controller_Sprinklers_Off(void)
{
    HAL_GPIO_WritePin(
        SPRINKLER_EN_PORT,
        SPRINKLER_EN_PIN,
        GPIO_PIN_RESET);

    /* Retain the requested percentage but force physical PWM to zero. */
    __HAL_TIM_SET_COMPARE(&htim3, SPRINKLER_PWM_CHANNEL, 0U);

    if (sprinklers_running != 0U)
    {
        Debug_Printf("[Water] Sprinklers OFF\r\n");
    }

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
        compare = ((uint32_t)percent * period) / 100U;
    }

    if (compare > period)
    {
        compare = period;
    }

    /* Do not energize PWM while the sprinkler pump is OFF. */
    if (sprinklers_running != 0U)
    {
        __HAL_TIM_SET_COMPARE(
            &htim3,
            SPRINKLER_PWM_CHANNEL,
            compare);
    }

    Debug_Printf(
        "[Water] Sprinkler PWM request stored: %u%%\r\n",
        (unsigned int)percent);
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
    if (waterfall_running != 0U)
    {
        return;
    }

    /* No water-level sensor is fitted to the waterfall pump. */
    HAL_GPIO_WritePin(
        WATERFALL_EN_PORT,
        WATERFALL_EN_PIN,
        GPIO_PIN_SET);

    waterfall_running = 1U;

    Debug_Printf("[Water] Waterfall ON\r\n");
}

void Water_Controller_Waterfall_Off(void)
{
    HAL_GPIO_WritePin(
        WATERFALL_EN_PORT,
        WATERFALL_EN_PIN,
        GPIO_PIN_RESET);

    if (waterfall_running != 0U)
    {
        Debug_Printf("[Water] Waterfall OFF\r\n");
    }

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
    if (mist_allowed == 0U)
    {
        Debug_Printf(
            "[Water] BLOCKED: mist start rejected; reservoir is LOW\r\n");
        return;
    }

    if (mist_running != 0U)
    {
        return;
    }

    HAL_GPIO_WritePin(
        MIST_EN_PORT,
        MIST_EN_PIN,
        GPIO_PIN_SET);

    mist_running = 1U;

    Debug_Printf("[Water] Mist ON\r\n");
}

void Water_Controller_Mist_Off(void)
{
    HAL_GPIO_WritePin(
        MIST_EN_PORT,
        MIST_EN_PIN,
        GPIO_PIN_RESET);

    if (mist_running != 0U)
    {
        Debug_Printf("[Water] Mist OFF\r\n");
    }

    mist_running = 0U;
}

uint8_t Water_Controller_Mist_IsRunning(void)
{
    return mist_running;
}

/* ========================================================================= */
/* Status                                                                    */
/* ========================================================================= */

void Water_Controller_GetStatus(Water_Controller_Status_t *status)
{
    if (status == NULL)
    {
        return;
    }

    status->sprinkler_reservoir = sprinkler_water_level;
    status->mist_reservoir = mist_water_level;

    status->sprinklers_allowed = sprinklers_allowed;
    status->mist_allowed = mist_allowed;

    status->sprinklers_running = sprinklers_running;
    status->waterfall_running = waterfall_running;
    status->mist_running = mist_running;

    status->sprinkler_pwm_percent = sprinkler_pwm_percent;
}
