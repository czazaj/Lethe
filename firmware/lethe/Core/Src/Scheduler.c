#include "Scheduler.h"

#include "FRAM_config.h"
#include "LED_controller.h"
#include "Water_controller.h"
#include "Temperature_controller.h"
#include "RTC.h"
#include "Debug.h"
#include "Demo.h"

#include <stddef.h>
#include <stdint.h>

#define SECONDS_PER_DAY     86400UL
#define MINUTES_PER_DAY     1440U

/* ========================================================================= */
/* State                                                                     */
/* ========================================================================= */

typedef enum
{
    LED_SEG_DISABLED = 0,   /* channel disabled: 0 %                        */
    LED_SEG_CONSTANT,       /* enabled, no daily schedule: hold target       */
    LED_SEG_RISING,
    LED_SEG_ON,
    LED_SEG_FALLING,
    LED_SEG_OFF
} LedSegment_t;

static volatile uint8_t scheduler_hold = 0U;
static volatile uint8_t scheduler_resync = 1U;
static uint8_t time_valid_reported = 0U;

/* LEDs */
static uint8_t led_known[LETHE_LED_CHANNELS];
static LedSegment_t led_segment[LETHE_LED_CHANNELS];
static FlashConfig_LED_Channel_t led_cfg_copy[LETHE_LED_CHANNELS];

/* Water: 0 = sprinklers, 1 = waterfall, 2 = mist */
static uint8_t water_known[LETHE_WATER_CHANNELS];
static uint8_t water_desired[LETHE_WATER_CHANNELS];
static uint8_t water_retry[LETHE_WATER_CHANNELS];
static FlashConfig_WaterSchedule_t water_cfg_copy[LETHE_WATER_CHANNELS];

/* ========================================================================= */
/* Time helpers                                                              */
/* ========================================================================= */

/*
 * 1 if now (minute of day) is inside [start, start + duration), where the
 * window may cross midnight. duration 0 = never, >= 1440 = always.
 */
static uint8_t InWindow(uint16_t now_min, uint16_t start_min, uint16_t duration_min)
{
    uint16_t elapsed;

    if (duration_min == 0U)
    {
        return 0U;
    }

    if (duration_min >= MINUTES_PER_DAY)
    {
        return 1U;
    }

    elapsed = (uint16_t)((now_min + MINUTES_PER_DAY - (start_min % MINUTES_PER_DAY))
                         % MINUTES_PER_DAY);

    return (elapsed < duration_min) ? 1U : 0U;
}

/* ========================================================================= */
/* LED                                                                       */
/* ========================================================================= */

static uint8_t LedIsScheduled(const FlashConfig_LED_Channel_t *c)
{
    return (c->rise_start_minute != c->fall_start_minute) ? 1U : 0U;
}

static uint8_t LedSameConfig(const FlashConfig_LED_Channel_t *a,
                             const FlashConfig_LED_Channel_t *b)
{
    return ((a->enabled == b->enabled) &&
            (a->target_percent == b->target_percent) &&
            (a->rise_start_minute == b->rise_start_minute) &&
            (a->rise_duration_minutes == b->rise_duration_minutes) &&
            (a->fall_start_minute == b->fall_start_minute) &&
            (a->fall_duration_minutes == b->fall_duration_minutes)) ? 1U : 0U;
}

/*
 * Where is this channel in its daily cycle at now_s (seconds after midnight)?
 *
 *   rise_start ........ fall_start ........ (next) rise_start
 *   |-- rising --|--- on ---|-- falling --|------- off -------|
 *
 * Returns the segment, the intensity the channel should have right now and,
 * during a ramp, the seconds left until the ramp ends.
 */
static LedSegment_t LedEvaluate(const FlashConfig_LED_Channel_t *c,
                                uint32_t now_s,
                                uint8_t *value,
                                uint32_t *remaining_s)
{
    uint32_t target = (c->target_percent > 100U) ? 100U : c->target_percent;
    uint32_t rs;
    uint32_t fs;
    uint32_t rd;
    uint32_t fd;
    uint32_t day_len;
    uint32_t since_rise;
    uint32_t since_fall;

    *remaining_s = 0U;

    if (c->enabled == 0U)
    {
        *value = 0U;
        return LED_SEG_DISABLED;
    }

    if (!LedIsScheduled(c))
    {
        *value = (uint8_t)target;
        return LED_SEG_CONSTANT;
    }

    rs = (uint32_t)(c->rise_start_minute % MINUTES_PER_DAY) * 60UL;
    fs = (uint32_t)(c->fall_start_minute % MINUTES_PER_DAY) * 60UL;
    rd = (uint32_t)c->rise_duration_minutes * 60UL;
    fd = (uint32_t)c->fall_duration_minutes * 60UL;

    /* Length of the lit period (rs != fs, so 0 < day_len < 86400). */
    day_len = (fs + SECONDS_PER_DAY - rs) % SECONDS_PER_DAY;
    since_rise = (now_s + SECONDS_PER_DAY - rs) % SECONDS_PER_DAY;

    if (since_rise < day_len)
    {
        if ((rd == 0U) || (since_rise >= rd))
        {
            *value = (uint8_t)target;
            return LED_SEG_ON;
        }

        *value = (uint8_t)((target * since_rise) / rd);
        *remaining_s = rd - since_rise;
        return LED_SEG_RISING;
    }

    since_fall = since_rise - day_len;

    if ((fd != 0U) && (since_fall < fd))
    {
        *value = (uint8_t)(target - ((target * since_fall) / fd));
        *remaining_s = fd - since_fall;
        return LED_SEG_FALLING;
    }

    *value = 0U;
    return LED_SEG_OFF;
}

static void LedApply(uint8_t ch,
                     LedSegment_t seg,
                     uint8_t value,
                     uint32_t remaining_s,
                     uint8_t target)
{
    switch (seg)
    {
        case LED_SEG_RISING:
            /* Jump to the scheduled value for "now", then ramp for the rest. */
            LED_Set((LED_Channel_t)ch, value);
            LED_Rise((LED_Channel_t)ch, target, remaining_s * 1000UL);
            break;

        case LED_SEG_FALLING:
            LED_Set((LED_Channel_t)ch, value);
            LED_Fall((LED_Channel_t)ch, 0U, remaining_s * 1000UL);
            break;

        case LED_SEG_ON:
        case LED_SEG_CONSTANT:
        case LED_SEG_DISABLED:
        case LED_SEG_OFF:
        default:
            LED_Set((LED_Channel_t)ch, value);
            break;
    }
}

static void LedUpdate(const FlashConfigData_t *cfg, uint8_t time_valid, uint32_t now_s)
{
    uint8_t ch;

    for (ch = 0U; ch < LETHE_LED_CHANNELS; ch++)
    {
        const FlashConfig_LED_Channel_t *c = &cfg->led.channel[ch];
        LedSegment_t seg;
        uint8_t value;
        uint32_t remaining;

        /* A scheduled channel needs a valid clock; the others do not. */
        if ((c->enabled != 0U) && LedIsScheduled(c) && (time_valid == 0U))
        {
            continue;
        }

        seg = LedEvaluate(c, now_s, &value, &remaining);

        if ((led_known[ch] == 0U) ||
            (led_segment[ch] != seg) ||
            (LedSameConfig(&led_cfg_copy[ch], c) == 0U))
        {
            led_known[ch] = 1U;
            led_segment[ch] = seg;
            led_cfg_copy[ch] = *c;

            Debug_Printf("[Scheduler] LED %u: segment %u, %u%%\r\n",
                         (unsigned int)ch, (unsigned int)seg, (unsigned int)value);

            LedApply(ch, seg, value, remaining,
                     (c->target_percent > 100U) ? 100U : c->target_percent);
        }
    }
}

/* ========================================================================= */
/* Water                                                                     */
/* ========================================================================= */

static const FlashConfig_WaterSchedule_t *WaterSchedule(const FlashConfigData_t *cfg, uint8_t a)
{
    if (a == 0U) return &cfg->water.sprinklers;
    if (a == 1U) return &cfg->water.waterfall;
    return &cfg->water.mist;
}

static uint8_t WaterSameConfig(const FlashConfig_WaterSchedule_t *a,
                               const FlashConfig_WaterSchedule_t *b)
{
    uint8_t e;

    for (e = 0U; e < LETHE_MAX_WATER_EVENTS; e++)
    {
        if ((a->event[e].enabled != b->event[e].enabled) ||
            (a->event[e].start_minute != b->event[e].start_minute) ||
            (a->event[e].duration_minutes != b->event[e].duration_minutes))
        {
            return 0U;
        }
    }

    return 1U;
}

static uint8_t WaterDesired(const FlashConfig_WaterSchedule_t *s, uint16_t now_min)
{
    uint8_t e;

    for (e = 0U; e < LETHE_MAX_WATER_EVENTS; e++)
    {
        if ((s->event[e].enabled != 0U) &&
            InWindow(now_min, s->event[e].start_minute, s->event[e].duration_minutes))
        {
            return 1U;
        }
    }

    return 0U;
}

static void WaterSwitch(uint8_t a, uint8_t on)
{
    if (a == 0U)
    {
        if (on != 0U) Water_Controller_Sprinklers_On(); else Water_Controller_Sprinklers_Off();
    }
    else if (a == 1U)
    {
        if (on != 0U) Water_Controller_Waterfall_On(); else Water_Controller_Waterfall_Off();
    }
    else
    {
        if (on != 0U) Water_Controller_Mist_On(); else Water_Controller_Mist_Off();
    }
}

static uint8_t WaterIsRunning(uint8_t a)
{
    if (a == 0U) return Water_Controller_Sprinklers_IsRunning();
    if (a == 1U) return Water_Controller_Waterfall_IsRunning();
    return Water_Controller_Mist_IsRunning();
}

static uint8_t WaterHasWater(uint8_t a)
{
    if (a == 0U) return Water_Controller_IsSprinklerWaterAvailable();
    if (a == 2U) return Water_Controller_IsMistWaterAvailable();
    return 1U;   /* the waterfall has no level sensor */
}

static void WaterUpdate(const FlashConfigData_t *cfg, uint16_t now_min)
{
    uint8_t a;

    for (a = 0U; a < LETHE_WATER_CHANNELS; a++)
    {
        const FlashConfig_WaterSchedule_t *s = WaterSchedule(cfg, a);
        uint8_t desired = WaterDesired(s, now_min);

        if ((water_known[a] == 0U) ||
            (water_desired[a] != desired) ||
            (WaterSameConfig(&water_cfg_copy[a], s) == 0U))
        {
            /* Loaded, edited, or a window opened/closed: apply the state. */
            water_known[a] = 1U;
            water_desired[a] = desired;
            water_cfg_copy[a] = *s;

            Debug_Printf("[Scheduler] Water %u -> %s\r\n",
                         (unsigned int)a, (desired != 0U) ? "ON" : "OFF");

            WaterSwitch(a, desired);

            /* Sprinklers/mist refuse to start while the reservoir is low. */
            water_retry[a] = ((desired != 0U) && (WaterIsRunning(a) == 0U)) ? 1U : 0U;
        }
        else if ((desired != 0U) && (water_retry[a] != 0U) && (WaterHasWater(a) != 0U))
        {
            /* Reservoir refilled during the window: start now. */
            WaterSwitch(a, 1U);

            if (WaterIsRunning(a) != 0U)
            {
                water_retry[a] = 0U;
            }
        }
    }
}

/* ========================================================================= */
/* Temperature                                                               */
/* ========================================================================= */

static void TemperatureUpdate(const FlashConfigData_t *cfg, uint16_t now_min)
{
    const FlashConfig_Temperature_t *t = &cfg->temperature;
    uint16_t day_length;
    uint8_t is_day;

    /* Day lasts from day_start until night_start (may cross midnight). */
    day_length = (uint16_t)((t->night_start_minute + MINUTES_PER_DAY -
                             t->day_start_minute) % MINUTES_PER_DAY);

    is_day = InWindow(now_min, t->day_start_minute, day_length);

    Temperature_Controller_SetTerrariumSchedule(
        is_day,
        (is_day != 0U) ? t->terrarium_day_target_c10
                       : t->terrarium_night_target_c10);
}

/* ========================================================================= */
/* Public API                                                                */
/* ========================================================================= */

void Scheduler_Init(void)
{
    uint8_t i;

    for (i = 0U; i < LETHE_LED_CHANNELS; i++)
    {
        led_known[i] = 0U;
    }

    for (i = 0U; i < LETHE_WATER_CHANNELS; i++)
    {
        water_known[i] = 0U;
        water_retry[i] = 0U;
    }

    scheduler_hold = 0U;
    scheduler_resync = 0U;
    time_valid_reported = 0U;

    Debug_Printf("[Scheduler] Initialized\r\n");
}

void Scheduler_SetHold(uint8_t hold)
{
    scheduler_hold = (hold != 0U) ? 1U : 0U;

    if (hold == 0U)
    {
        scheduler_resync = 1U;
    }

    Debug_Printf("[Scheduler] Hold %s\r\n", (hold != 0U) ? "ON" : "OFF");
}

uint8_t Scheduler_IsHeld(void)
{
    return scheduler_hold;
}

void Scheduler_Resync(void)
{
    scheduler_resync = 1U;
}

void Scheduler_ReapplyLed(uint8_t channel)
{
    if (channel < LETHE_LED_CHANNELS)
    {
        led_known[channel] = 0U;
    }
}

void Scheduler_ReapplyWater(uint8_t actuator)
{
    if (actuator < LETHE_WATER_CHANNELS)
    {
        water_known[actuator] = 0U;
    }
}

void Scheduler_Update(void)
{
    FlashConfigData_t *cfg = Flash_Config_GetData();
    uint8_t time_valid;
    uint32_t now_s;
    uint16_t now_min;
    uint8_t i;

    if (cfg == NULL)
    {
        return;
    }

    /*
     * The demo owns the LEDs and water outputs while it runs. When it ends
     * it requests a resync, so every schedule is re-applied afterwards.
     */
    if (Demo_IsRunning() != 0U)
    {
        return;
    }

    if (scheduler_resync != 0U)
    {
        scheduler_resync = 0U;

        for (i = 0U; i < LETHE_LED_CHANNELS; i++)
        {
            led_known[i] = 0U;
        }

        for (i = 0U; i < LETHE_WATER_CHANNELS; i++)
        {
            water_known[i] = 0U;
        }
    }

    time_valid = RTC_Lethe_IsTimeValid();

    if (time_valid != time_valid_reported)
    {
        time_valid_reported = time_valid;

        Debug_Printf(time_valid
            ? "[Scheduler] RTC time valid; schedules active\r\n"
            : "[Scheduler] RTC time NOT valid; time-based schedules suspended\r\n");
    }

    now_s = (time_valid != 0U) ? RTC_Lethe_SecondsOfDay() : 0U;
    now_min = (uint16_t)(now_s / 60UL);

    if (scheduler_hold == 0U)
    {
        LedUpdate(cfg, time_valid, now_s);

        if (time_valid != 0U)
        {
            WaterUpdate(cfg, now_min);
        }
    }

    if (time_valid != 0U)
    {
        TemperatureUpdate(cfg, now_min);
    }
}
