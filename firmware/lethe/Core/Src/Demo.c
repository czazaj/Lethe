#include "Demo.h"

#include "main.h"
#include "cmsis_os.h"
#include "FreeRTOS.h"
#include "task.h"

#include "Debug.h"
#include "LED_controller.h"
#include "Water_controller.h"
#include "Temperature_controller.h"
#include "Voltage_controller.h"
#include "Scheduler.h"

/* ========================================================================= */
/* Timing and behaviour (all times in milliseconds)                          */
/* ========================================================================= */

#define DEMO_LED_RAMP_MS            10000UL   /* one fade up or down          */
#define DEMO_WATER_ON_MS            10000UL   /* each water actuator          */
#define DEMO_SERVO_INTERVAL_MS      3000UL    /* between servo movements      */
#define DEMO_FAN_RAMP_MS            5000UL    /* lamp fans 0 -> 100 %         */
#define DEMO_FAN_UPDATE_MS          50UL      /* 1 % steps -> smooth ramp     */
#define DEMO_FAN_FULL_HOLD_MS       0UL       /* time at 100 % before OFF     */
#define DEMO_FINAL_WAIT_MS          10000UL
#define DEMO_FAN_REFRESH_MS         1000UL    /* keeps the fan override alive */
#define DEMO_ABORT_WAIT_MS          50UL

/* Final LED values after the fade sequence. */
#define DEMO_FINAL_WHITE_PERCENT    50U
#define DEMO_FINAL_RED_PERCENT      15U
#define DEMO_FINAL_GREEN_PERCENT    15U
#define DEMO_FINAL_BLUE_PERCENT     15U

/*
 * Servo movements. The request is "move both servos to 180 degrees three
 * times, 3 s apart". Commanding 180 degrees again while the servos already
 * are at 180 degrees produces no motion, so by default the servos return to
 * 0 degrees between the movements (180, 0, 180, 0, 180) and finish at
 * 180 degrees. Set DEMO_SERVO_RETURN_TO_ZERO to 0U for the literal
 * "180, 180, 180" behaviour (only the first command moves anything).
 */
#define DEMO_SERVO_MOVES            3U
#define DEMO_SERVO_RETURN_TO_ZERO   1U
#define DEMO_SERVO_TARGET_DEG       180U
#define DEMO_SERVO_HOME_DEG         0U

/*
 * 0: lamp fans and servos stay under automatic control until the step that
 *    uses them (thermal safety while the LEDs are at full brightness).
 * 1: take them over as soon as the demo starts.
 */
#define DEMO_TAKE_THERMAL_OUTPUTS_AT_START   0U

/* ========================================================================= */
/* State                                                                     */
/* ========================================================================= */

static volatile Demo_State_t demo_state = DEMO_STATE_IDLE;
static volatile uint8_t demo_initialized = 0U;
static volatile uint8_t demo_enter_pending = 0U;
static volatile uint8_t demo_abort = 0U;
static volatile uint8_t demo_in_update = 0U;

static uint32_t step_start_tick;
static uint8_t  phase;

static uint8_t  thermal_outputs_owned;
static uint8_t  fan_target[2];   /* lamp 1, lamp 2 */
static uint32_t last_fan_update_tick;
static uint32_t last_fan_refresh_tick;
static uint8_t  fan_ramp_done;
static uint8_t  saved_sprinkler_pwm = 100U;
static uint8_t  sprinkler_pwm_saved;

static const LED_Channel_t demo_leds[4] =
{
    LED_WHITE, LED_RED, LED_GREEN, LED_BLUE
};

static const uint8_t demo_led_final[4] =
{
    DEMO_FINAL_WHITE_PERCENT,
    DEMO_FINAL_RED_PERCENT,
    DEMO_FINAL_GREEN_PERCENT,
    DEMO_FINAL_BLUE_PERCENT
};

/* ========================================================================= */
/* Helpers                                                                   */
/* ========================================================================= */

static uint32_t Demo_Elapsed(uint32_t now, uint32_t since)
{
    return (uint32_t)(now - since);   /* wrap-safe */
}

static void Demo_WaterAllOff(void)
{
    Water_Controller_Sprinklers_Off();
    Water_Controller_Waterfall_Off();
    Water_Controller_Mist_Off();
}

/*
 * Take over the lamp fans and the servos from the automatic control.
 *
 * The fan override keeps the thermal protection of the temperature
 * controller: if a lamp or the PCB gets hot enough that the automatic
 * control demands 70 % or more, the automatic value wins.
 */
static void Demo_TakeThermalOutputs(void)
{
    if (thermal_outputs_owned != 0U)
    {
        return;
    }

    thermal_outputs_owned = 1U;

    Temperature_Controller_SetServoOverride(1U);

    /* Freeze both fans at their present speed until a step changes them. */
    fan_target[0] = Temperature_Controller_GetFanPWM(FAN_LAMP1);
    fan_target[1] = Temperature_Controller_GetFanPWM(FAN_LAMP2);

    Temperature_Controller_SetFanOverride(FAN_LAMP1, fan_target[0]);
    Temperature_Controller_SetFanOverride(FAN_LAMP2, fan_target[1]);
}

static void Demo_SetLampFans(uint8_t percent)
{
    fan_target[0] = percent;
    fan_target[1] = percent;

    Temperature_Controller_SetFanOverride(FAN_LAMP1, percent);
    Temperature_Controller_SetFanOverride(FAN_LAMP2, percent);
}

/* Keep the (10 minute) fan override from expiring during the demo. */
static void Demo_RefreshFans(uint32_t now)
{
    if (thermal_outputs_owned == 0U)
    {
        return;
    }

    if (Demo_Elapsed(now, last_fan_refresh_tick) >= DEMO_FAN_REFRESH_MS)
    {
        last_fan_refresh_tick = now;

        Temperature_Controller_SetFanOverride(FAN_LAMP1, fan_target[0]);
        Temperature_Controller_SetFanOverride(FAN_LAMP2, fan_target[1]);
    }
}

/*
 * Give everything back to the normal control and finish.
 * final_state is COMPLETED after a normal end and IDLE after an abort.
 */
static void Demo_Release(Demo_State_t final_state)
{
    uint8_t i;

    Demo_WaterAllOff();

    if (sprinkler_pwm_saved != 0U)
    {
        Water_Controller_Sprinklers_SetPWM(saved_sprinkler_pwm);
        sprinkler_pwm_saved = 0U;
    }

    if (thermal_outputs_owned != 0U)
    {
        Temperature_Controller_ClearFanOverride(FAN_LAMP1);
        Temperature_Controller_ClearFanOverride(FAN_LAMP2);
        Temperature_Controller_SetServoOverride(0U);

        thermal_outputs_owned = 0U;
    }

    /*
     * After an emergency stop (schedules held) the outputs must stay off,
     * so the demo's LED values are removed. Otherwise the scheduler
     * re-applies every LED segment and water state on its next tick.
     */
    if (Scheduler_IsHeld() != 0U)
    {
        for (i = 0U; i < 4U; i++)
        {
            LED_Set(demo_leds[i], 0U);
        }
    }

    Scheduler_Resync();

    demo_state = final_state;

    Debug_Printf("[Demo] %s; normal operation resumed\r\n",
                 (final_state == DEMO_STATE_COMPLETED) ? "completed" : "aborted");
}

/* ========================================================================= */
/* Step entry                                                                */
/* ========================================================================= */

static void Demo_EnterLeds(uint32_t now)
{
    uint8_t i;

    demo_state = DEMO_STATE_LEDS;
    phase = 0U;
    step_start_tick = now;

    for (i = 0U; i < 4U; i++)
    {
        LED_Set(demo_leds[i], 0U);
    }

    LED_Rise(demo_leds[0], 100U, (uint32_t)DEMO_LED_RAMP_MS);

    Debug_Printf("[Demo] step 1: LEDs\r\n");
}

static void Demo_EnterWater(uint32_t now)
{
    demo_state = DEMO_STATE_WATER;
    phase = 0U;
    step_start_tick = now;

    Water_Controller_Waterfall_On();

    Debug_Printf("[Demo] step 2: water, waterfall\r\n");
}

static void Demo_ServoMove(uint8_t angle)
{
    /* Both servos are commanded back to back: simultaneous movement. */
    Temperature_Controller_SetServoAngle(TEMPERATURE_SERVO_LAMP1, angle);
    Temperature_Controller_SetServoAngle(TEMPERATURE_SERVO_LAMP2, angle);
}

static uint8_t Demo_ServoAngleForPhase(uint8_t p)
{
#if DEMO_SERVO_RETURN_TO_ZERO
    return ((p % 2U) == 0U) ? DEMO_SERVO_TARGET_DEG : DEMO_SERVO_HOME_DEG;
#else
    (void)p;
    return DEMO_SERVO_TARGET_DEG;
#endif
}

static uint8_t Demo_ServoPhaseCount(void)
{
#if DEMO_SERVO_RETURN_TO_ZERO
    return (uint8_t)(2U * DEMO_SERVO_MOVES - 1U);   /* 180,0,180,0,180 */
#else
    return DEMO_SERVO_MOVES;
#endif
}

static void Demo_EnterServos(uint32_t now)
{
    demo_state = DEMO_STATE_SERVOS;
    phase = 0U;
    step_start_tick = now;

    Demo_TakeThermalOutputs();

    Demo_ServoMove(Demo_ServoAngleForPhase(0U));

    Debug_Printf("[Demo] step 3: servos\r\n");
}

static void Demo_EnterFans(uint32_t now)
{
    demo_state = DEMO_STATE_FANS;
    phase = 0U;
    step_start_tick = now;
    last_fan_update_tick = now;
    fan_ramp_done = 0U;

    Demo_TakeThermalOutputs();

    Demo_SetLampFans(0U);

    Debug_Printf("[Demo] step 4: lamp fans\r\n");
}

static void Demo_EnterFinalWait(uint32_t now)
{
    demo_state = DEMO_STATE_FINAL_WAIT;
    step_start_tick = now;

    Debug_Printf("[Demo] step 5: final wait\r\n");
}

/* ========================================================================= */
/* Step execution                                                            */
/* ========================================================================= */

static void Demo_RunLeds(uint32_t now)
{
    uint8_t i;
    uint8_t channel_index;
    uint8_t rising;

    if (Demo_Elapsed(now, step_start_tick) < (uint32_t)DEMO_LED_RAMP_MS)
    {
        return;
    }

    /* phases 0..3: rise white, red, green, blue; phases 4..7: fall again */
    rising = (phase < 4U) ? 1U : 0U;
    channel_index = (uint8_t)(phase % 4U);

    LED_Set(demo_leds[channel_index], (rising != 0U) ? 100U : 0U);

    phase++;
    step_start_tick = now;

    if (phase < 4U)
    {
        LED_Rise(demo_leds[phase], 100U, (uint32_t)DEMO_LED_RAMP_MS);
    }
    else if (phase < 8U)
    {
        LED_Fall(demo_leds[phase - 4U], 0U, (uint32_t)DEMO_LED_RAMP_MS);
    }
    else
    {
        for (i = 0U; i < 4U; i++)
        {
            LED_Set(demo_leds[i], demo_led_final[i]);
        }

        Debug_Printf("[Demo] LED final values 50/15/15/15 %%\r\n");

        Demo_EnterWater(now);
    }
}

static void Demo_RunWater(uint32_t now)
{
    if (Demo_Elapsed(now, step_start_tick) < (uint32_t)DEMO_WATER_ON_MS)
    {
        return;
    }

    /* Switch the current actuator off, then start the next one. */
    if (phase == 0U)
    {
        Water_Controller_Waterfall_Off();

        phase = 1U;
        step_start_tick = now;

        saved_sprinkler_pwm = Water_Controller_Sprinklers_GetPWM();
        sprinkler_pwm_saved = 1U;
        Water_Controller_Sprinklers_SetPWM(100U);

        Water_Controller_Sprinklers_On();

        if (Water_Controller_Sprinklers_IsRunning() == 0U)
        {
            Debug_Printf("[Demo] sprinklers did not start (reservoir empty?)\r\n");
        }

        Debug_Printf("[Demo] water: sprinklers\r\n");
    }
    else if (phase == 1U)
    {
        Water_Controller_Sprinklers_Off();

        Water_Controller_Sprinklers_SetPWM(saved_sprinkler_pwm);
        sprinkler_pwm_saved = 0U;

        phase = 2U;
        step_start_tick = now;

        Water_Controller_Mist_On();

        if (Water_Controller_Mist_IsRunning() == 0U)
        {
            Debug_Printf("[Demo] mist did not start (reservoir empty?)\r\n");
        }

        Debug_Printf("[Demo] water: mist\r\n");
    }
    else
    {
        Water_Controller_Mist_Off();

        Demo_EnterServos(now);
    }
}

static void Demo_RunServos(uint32_t now)
{
    if (Demo_Elapsed(now, step_start_tick) < (uint32_t)DEMO_SERVO_INTERVAL_MS)
    {
        return;
    }

    phase++;
    step_start_tick = now;

    if (phase < Demo_ServoPhaseCount())
    {
        Demo_ServoMove(Demo_ServoAngleForPhase(phase));
    }
    else
    {
        /* The servos stay at their last commanded angle. */
        Demo_EnterFans(now);
    }
}

static void Demo_RunFans(uint32_t now)
{
    uint32_t elapsed = Demo_Elapsed(now, step_start_tick);

    if (fan_ramp_done == 0U)
    {
        if (elapsed >= (uint32_t)DEMO_FAN_RAMP_MS)
        {
            Demo_SetLampFans(100U);

            fan_ramp_done = 1U;
            step_start_tick = now;   /* time at 100 % */
            return;
        }

        if (Demo_Elapsed(now, last_fan_update_tick) >= DEMO_FAN_UPDATE_MS)
        {
            last_fan_update_tick = now;

            Demo_SetLampFans((uint8_t)((elapsed * 100UL) / DEMO_FAN_RAMP_MS));
        }

        return;
    }

#if DEMO_FAN_FULL_HOLD_MS > 0UL
    if (elapsed < DEMO_FAN_FULL_HOLD_MS)
    {
        return;
    }
#endif

    Demo_SetLampFans(0U);

    Demo_EnterFinalWait(now);
}

static void Demo_RunFinalWait(uint32_t now)
{
    if (Demo_Elapsed(now, step_start_tick) >= DEMO_FINAL_WAIT_MS)
    {
        Demo_Release(DEMO_STATE_COMPLETED);
    }
}

/* ========================================================================= */
/* Public API                                                                */
/* ========================================================================= */

void Demo_Init(void)
{
    demo_state = DEMO_STATE_IDLE;
    demo_enter_pending = 0U;
    demo_abort = 0U;
    thermal_outputs_owned = 0U;
    sprinkler_pwm_saved = 0U;

    demo_initialized = 1U;

    Debug_Printf("[Demo] ready\r\n");
}

uint8_t Demo_IsRunning(void)
{
    Demo_State_t s = demo_state;

    return ((s >= DEMO_STATE_LEDS) && (s <= DEMO_STATE_FINAL_WAIT)) ? 1U : 0U;
}

Demo_State_t Demo_GetState(void)
{
    return demo_state;
}

Demo_StartResult_t Demo_Start(void)
{
    Demo_StartResult_t result;
    uint8_t starting = Voltage_Controller_IsStarting();

    taskENTER_CRITICAL();

    if ((demo_initialized == 0U) || (starting != 0U))
    {
        result = DEMO_START_NOT_READY;
    }
    else if (Demo_IsRunning() != 0U)
    {
        result = DEMO_START_BUSY;
    }
    else
    {
        demo_abort = 0U;
        demo_enter_pending = 1U;
        demo_state = DEMO_STATE_LEDS;   /* running from this moment on */

        result = DEMO_START_OK;
    }

    taskEXIT_CRITICAL();

    return result;
}

void Demo_Update(void)
{
    uint32_t now;

    demo_in_update = 1U;

    if ((demo_abort != 0U) || (Demo_IsRunning() == 0U))
    {
        demo_in_update = 0U;
        return;
    }

    now = HAL_GetTick();

    if (demo_enter_pending != 0U)
    {
        demo_enter_pending = 0U;

        thermal_outputs_owned = 0U;
        fan_ramp_done = 0U;
        last_fan_refresh_tick = now;

        Demo_WaterAllOff();

#if DEMO_TAKE_THERMAL_OUTPUTS_AT_START
        Demo_TakeThermalOutputs();
#endif

        Demo_EnterLeds(now);
    }
    else
    {
        switch (demo_state)
        {
            case DEMO_STATE_LEDS:       Demo_RunLeds(now);       break;
            case DEMO_STATE_WATER:      Demo_RunWater(now);      break;
            case DEMO_STATE_SERVOS:     Demo_RunServos(now);     break;
            case DEMO_STATE_FANS:       Demo_RunFans(now);       break;
            case DEMO_STATE_FINAL_WAIT: Demo_RunFinalWait(now);  break;
            default:                                             break;
        }

        if (Demo_IsRunning() != 0U)
        {
            Demo_RefreshFans(now);
        }
    }

    demo_in_update = 0U;
}

void Demo_Abort(void)
{
    uint32_t start;

    if (Demo_IsRunning() == 0U)
    {
        return;
    }

    demo_abort = 1U;

    /* Let a step that is being executed right now finish (a few ms). */
    start = HAL_GetTick();

    while ((demo_in_update != 0U) &&
           (Demo_Elapsed(HAL_GetTick(), start) < DEMO_ABORT_WAIT_MS))
    {
        osDelay(1U);
    }

    demo_enter_pending = 0U;

    Demo_Release(DEMO_STATE_IDLE);
}
