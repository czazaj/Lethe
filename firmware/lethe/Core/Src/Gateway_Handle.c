/*
 * Gateway_Handle.c
 *
 * STM32 <-> ESP32 text protocol (one command per line, CR/LF terminated).
 *
 * STATUS reply (30 mandatory values, 2 optional values):
 *
 *   STATUS,<uptime_ms>,
 *          <led0..led5>,                 6 values, 0..100 %
 *          <rail0..rail7>,               8 values, millivolts
 *          <temp0..temp3>,               4 values, degC x 10
 *                                        (Lamp 1, Lamp 2, PCB, Ambient)
 *          <fan0..fan3>,                 4 values, 0..100 %
 *          <sprinklers>,<waterfall>,<mist>,            0/1 running
 *          <sprinkler_water>,<mist_water>,             0/1 available
 *          <starting>,<fault>,                         0/1
 *          <debug_mode>,                 0/1  (LETHE_DEBUG_MODE, main.c)
 *          <demo_state>                  0..6 (Demo_State_t)
 *
 * <debug_mode> is the 31st value and <demo_state> the 32nd. <debug_mode> is
 * always exactly 0 or 1 and is read from LETHE_DEBUG_MODE on every request.
 * <demo_state>: 0 idle, 1..5 demo running (LEDs, water, servos, fans, final
 * wait), 6 the last demo completed.
 *
 * Debug-mode-only commands: FAN SET, FAN AUTO, RAIL SET, RAIL REENABLE and
 * CONNECTOR SET are refused with ERR,DEBUG_MODE_REQUIRED unless
 * LETHE_DEBUG_MODE is non-zero. LED, WATER and TEMP commands, schedules,
 * CONFIG SAVE, RTC SET, SCHED RESUME, DEMO START and ESTOP are always
 * accepted.
 *
 * Demo: "DEMO START" replies ACK,DEMO_STARTED, ERR,DEMO_RUNNING or
 * ERR,DEMO_NOT_READY. Direct LED SET / WATER SET / WATER PWM / FAN commands
 * are refused with ERR,DEMO_RUNNING while the demo runs; ESTOP aborts it.
 *
 * Additional lines (not part of STATUS):
 *   CLIMATE,...  follows every STATUS reply (terrarium temperature, humidity)
 *   LEDCFG / WATERCFG / TEMPCFG / CFGINFO  are the reply to CONFIG GET
 */

#include "Gateway_Handle.h"

#include "esp32.h"
#include "Debug.h"
#include "FRAM_config.h"
#include "LED_controller.h"
#include "Voltage_controller.h"
#include "Temperature_controller.h"
#include "Water_controller.h"
#include "Interface.h"
#include "RTC.h"
#include "Scheduler.h"
#include "Demo.h"

#include "main.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <stdint.h>

/*
 * 1 = refuse RAIL SET / CONNECTOR SET commands that would switch OFF the
 * supply of the controller itself (24V_A, 3V3 and 5V rails, 3V3_B connector
 * = FRAM, 5V_A connector = ESP32). Cutting those from the PC would also cut
 * the communication link. Set to 0 to allow it.
 */
#define GATEWAY_PROTECT_CONTROLLER_SUPPLY   1

/* Number of LED channels reported by CONFIG GET (white, red, green, blue). */
#define GATEWAY_CFG_LED_CHANNELS    4U

/* 1 = a schedule/target was changed in RAM and not yet saved to the FRAM. */
static uint8_t config_dirty = 0U;

/* Worst case STATUS line is about 160 characters; 256 leaves ample margin. */
#define GATEWAY_STATUS_LINE_SIZE    256U

/*
 * Temperature target limits (degC x 10). The upper limit must match
 * Flash_Config_IsValid() in FRAM_config.c: a target above it would be
 * accepted into RAM but then make CONFIG SAVE fail (and make the stored
 * configuration invalid on the next boot).
 */
#define GATEWAY_TEMP_TARGET_MIN_X10   (-400)
#define GATEWAY_TEMP_TARGET_MAX_X10   (1000)

/* ========================================================================= */
/* RESPONSE HELPERS                                                          */
/* ========================================================================= */

static void Reply(const char *s)
{
    ESP32_SendText(s);
}

static void ReplyError(const char *reason)
{
    char line[96];

    (void)snprintf(line, sizeof(line), "ERR,%s\r\n", reason);

    Reply(line);

    Debug_Printf("[Gateway] rejected command: %s\r\n", reason);
}

static int HasOnlyTrailingWhitespace(const char *command, int consumed)
{
    if ((command == NULL) || (consumed < 0))
    {
        return 0;
    }

    while (command[consumed] != '\0')
    {
        if (!isspace((unsigned char)command[consumed]))
        {
            return 0;
        }

        consumed++;
    }

    return 1;
}

/*
 * Commands that drive low-level hardware directly are only accepted while
 * the firmware was built with LETHE_DEBUG_MODE != 0 (see main.c).
 */
static int RequireDebugMode(void)
{
    if (LETHE_DEBUG_MODE == 0U)
    {
        ReplyError("DEBUG_MODE_REQUIRED");
        return 0;
    }

    return 1;
}

/*
 * Direct actuator commands would fight the demo for the outputs, so they are
 * refused while it runs. Schedules and configuration are still accepted.
 */
static int RejectIfDemoRunning(void)
{
    if (Demo_IsRunning() != 0U)
    {
        ReplyError("DEMO_RUNNING");
        return 1;
    }

    return 0;
}

static void HandleDemo(const char *command)
{
    if (strcmp(command, "DEMO START") != 0)
    {
        ReplyError("DEMO_FORMAT");
        return;
    }

    switch (Demo_Start())
    {
        case DEMO_START_OK:
            Reply("ACK,DEMO_STARTED\r\n");
            break;

        case DEMO_START_BUSY:
            ReplyError("DEMO_RUNNING");
            break;

        default:
            ReplyError("DEMO_NOT_READY");
            break;
    }
}

/* ========================================================================= */
/* GENERAL PARSING                                                           */
/* ========================================================================= */

static int ParseUnsigned(const char *s, unsigned int *v)
{
    char *end = NULL;
    unsigned long n;

    if ((s == NULL) || (*s == '\0') || (*s == '-'))
    {
        return 0;
    }

    n = strtoul(s, &end, 10);

    if ((end == s) || (*end != '\0') || (n > 0xFFFFFFFFUL))
    {
        return 0;
    }

    *v = (unsigned int)n;

    return 1;
}

/* ========================================================================= */
/* HELP                                                                      */
/* ========================================================================= */

static void ReplyHelp(void)
{
    Reply("INFO,Lethe serial protocol v1\r\n");

    Reply("INFO,LED SET <ch 0..5> <pct 0..100>\r\n");
    Reply("INFO,LED SCHEDULE <ch> <en> <target> <riseStartMin> <riseDurMin> <fallStartMin> <fallDurMin>\r\n");

    Reply("INFO,WATER SET <0=sprinklers|1=waterfall|2=mist> <0|1>\r\n");
    Reply("INFO,WATER PWM <pct>; WATER SCHEDULE <actuator> <event 0..2> <en> <startMin> <durationMin>\r\n");

    Reply("INFO,FAN SET <0=PCB|1=LAMP1|2=LAMP2|3=TERRARIUM> <pct>; FAN AUTO <fan> (debug mode only)\r\n");

    Reply("INFO,TEMP SET <lamp1x10> <lamp2x10> <pcbx10> (fan start temperatures)\r\n");
    Reply("INFO,TEMP SCHEDULE <dayStartMin> <nightStartMin> <dayTargetx10> <nightTargetx10>\r\n");

    Reply("INFO,RAIL SET <0..7> <0|1>; RAIL REENABLE <0..7>\r\n");

    Reply("INFO,CONNECTOR SET <0..6> <0|1>\r\n");

    Reply("INFO,RTC SET <year> <month> <day> <hour> <minute> <second>\r\n");

    Reply("INFO,LED RESET <ch>; WATER RESET <actuator> (factory schedule, RAM until CONFIG SAVE)\r\n");
    Reply("INFO,CLIMATE 7th value: NTC fault mask (1=LAMP1 2=LAMP2 4=PCB 8=AMBIENT)\r\n");

    Reply("INFO,CONFIG SAVE; CONFIG GET; STATUS; PING; ESTOP; SCHED RESUME; DEMO START\r\n");

    Reply("INFO,STATUS -> 30 values, plus a 31st value DEBUG_MODE (0|1)\r\n");
}

/* ========================================================================= */
/* LED COMMANDS                                                              */
/* ========================================================================= */

/* Factory configuration; regenerated in RAM if the FRAM copy is unusable. */
static const FlashConfigData_t *FactoryConfig(void)
{
    static FlashConfigData_t fallback;
    const FlashConfigData_t *def = Flash_Config_GetDefaultData();

    if ((def != NULL) && (Flash_Config_IsValid(def) != 0U))
    {
        return def;
    }

    Flash_Config_SetDefaults(&fallback);

    return &fallback;
}


static void HandleLED(const char *command)
{
    unsigned int ch;
    unsigned int pct;

    unsigned int en;
    unsigned int target;
    unsigned int rs;
    unsigned int rd;
    unsigned int fs;
    unsigned int fd;

    int consumed = 0;

    FlashConfigData_t *cfg = Flash_Config_GetData();

    if ((sscanf(command, "LED SET %u %u %n",
                &ch, &pct, &consumed) == 2) &&
        HasOnlyTrailingWhitespace(command, consumed))
    {
        if ((ch >= LED_CHANNEL_COUNT) || (pct > 100U))
        {
            ReplyError("LED_RANGE");
            return;
        }

        if (RejectIfDemoRunning())
        {
            return;
        }

        /*
         * Immediate override. The stored schedule is not changed: the
         * scheduler takes over again at the next rise/fall of this channel
         * (use LED SCHEDULE to change what is stored).
         */
        LED_Set((LED_Channel_t)ch, (uint8_t)pct);

        Reply("ACK,LED_SET\r\n");

        Debug_Printf("[Gateway] LED channel %u set to %u%%\r\n",
                     ch, pct);

        return;
    }

    consumed = 0;

    if ((sscanf(command,
                "LED SCHEDULE %u %u %u %u %u %u %u %n",
                &ch, &en, &target, &rs, &rd, &fs, &fd,
                &consumed) == 7) &&
        HasOnlyTrailingWhitespace(command, consumed))
    {
        if ((ch >= LETHE_LED_CHANNELS) ||
            (en > 1U) ||
            (target > 100U) ||
            (rs >= 1440U) ||
            (fs >= 1440U) ||
            (rd > 1440U) ||
            (fd > 1440U))
        {
            ReplyError("LED_SCHEDULE_RANGE");
            return;
        }

        if (cfg == NULL)
        {
            ReplyError("CONFIG_UNAVAILABLE");
            return;
        }

        cfg->led.channel[ch].enabled = (uint8_t)en;
        cfg->led.channel[ch].target_percent = (uint8_t)target;

        cfg->led.channel[ch].rise_start_minute = (uint16_t)rs;
        cfg->led.channel[ch].rise_duration_minutes = (uint16_t)rd;

        cfg->led.channel[ch].fall_start_minute = (uint16_t)fs;
        cfg->led.channel[ch].fall_duration_minutes = (uint16_t)fd;

        config_dirty = 1U;
        Reply("ACK,LED_SCHEDULE_STAGED_USE_CONFIG_SAVE\r\n");

        Debug_Printf("[Gateway] LED schedule %u updated in RAM\r\n", ch);

        return;
    }

    consumed = 0;

    if ((sscanf(command, "LED RESET %u %n", &ch, &consumed) == 1) &&
        HasOnlyTrailingWhitespace(command, consumed))
    {
        if (ch >= LETHE_LED_CHANNELS)
        {
            ReplyError("LED_RANGE");
            return;
        }

        if (cfg == NULL)
        {
            ReplyError("CONFIG_UNAVAILABLE");
            return;
        }

        cfg->led.channel[ch] = FactoryConfig()->led.channel[ch];
        Scheduler_ReapplyLed((uint8_t)ch);

        config_dirty = 1U;
        Reply("ACK,LED_RESET_USE_CONFIG_SAVE\r\n");
        return;
    }

    ReplyError("LED_FORMAT");
}

/* ========================================================================= */
/* WATER COMMANDS                                                            */
/* ========================================================================= */

static void HandleWater(const char *command)
{
    unsigned int actuator;
    unsigned int enabled;
    unsigned int pct;
    unsigned int event;
    unsigned int start;
    unsigned int duration;

    int consumed = 0;

    FlashConfigData_t *cfg = Flash_Config_GetData();

    FlashConfig_WaterSchedule_t *schedule = NULL;

    if ((sscanf(command, "WATER SET %u %u %n",
                &actuator, &enabled, &consumed) == 2) &&
        HasOnlyTrailingWhitespace(command, consumed))
    {
        if ((actuator > 2U) || (enabled > 1U))
        {
            ReplyError("WATER_RANGE");
            return;
        }

        if (RejectIfDemoRunning())
        {
            return;
        }

        if (actuator == 0U)
        {
            if (enabled)
            {
                Water_Controller_Sprinklers_On();
            }
            else
            {
                Water_Controller_Sprinklers_Off();
            }
        }
        else if (actuator == 1U)
        {
            if (enabled)
            {
                Water_Controller_Waterfall_On();
            }
            else
            {
                Water_Controller_Waterfall_Off();
            }
        }
        else
        {
            if (enabled)
            {
                Water_Controller_Mist_On();
            }
            else
            {
                Water_Controller_Mist_Off();
            }
        }

        /*
         * Sprinklers and mist silently refuse to start while their
         * reservoir is low. Do not acknowledge a command that had no
         * effect.
         */
        if ((enabled != 0U) &&
            (((actuator == 0U) &&
              (Water_Controller_Sprinklers_IsRunning() == 0U)) ||
             ((actuator == 2U) &&
              (Water_Controller_Mist_IsRunning() == 0U))))
        {
            ReplyError("WATER_RESERVOIR_LOW");
            return;
        }

        Reply("ACK,WATER_SET\r\n");

        Debug_Printf("[Gateway] water actuator %u -> %u\r\n",
                     actuator, enabled);

        return;
    }

    consumed = 0;

    if ((sscanf(command, "WATER PWM %u %n",
                &pct, &consumed) == 1) &&
        HasOnlyTrailingWhitespace(command, consumed))
    {
        if (RejectIfDemoRunning())
        {
            return;
        }

        if (pct > 100U)
        {
            ReplyError("WATER_PWM_RANGE");
            return;
        }

        Water_Controller_Sprinklers_SetPWM((uint8_t)pct);

        Reply("ACK,WATER_PWM\r\n");

        return;
    }

    consumed = 0;

    if ((sscanf(command,
                "WATER SCHEDULE %u %u %u %u %u %n",
                &actuator, &event, &enabled, &start, &duration,
                &consumed) == 5) &&
        HasOnlyTrailingWhitespace(command, consumed))
    {
        if ((actuator > 2U) ||
            (event >= LETHE_MAX_WATER_EVENTS) ||
            (enabled > 1U) ||
            (start >= 1440U) ||
            (duration > 1440U) ||
            /* An enabled event with zero duration makes the stored
               configuration invalid (see Flash_Config_IsValid). */
            ((enabled != 0U) && (duration == 0U)))
        {
            ReplyError("WATER_SCHEDULE_RANGE");
            return;
        }

        if (cfg == NULL)
        {
            ReplyError("CONFIG_UNAVAILABLE");
            return;
        }

        if (actuator == 0U)
        {
            schedule = &cfg->water.sprinklers;
        }
        else if (actuator == 1U)
        {
            schedule = &cfg->water.waterfall;
        }
        else
        {
            schedule = &cfg->water.mist;
        }

        schedule->event[event].enabled = (uint8_t)enabled;
        schedule->event[event].start_minute = (uint16_t)start;
        schedule->event[event].duration_minutes = (uint16_t)duration;

        config_dirty = 1U;
        Reply("ACK,WATER_SCHEDULE_STAGED_USE_CONFIG_SAVE\r\n");

        return;
    }

    consumed = 0;

    if ((sscanf(command, "WATER RESET %u %n", &actuator, &consumed) == 1) &&
        HasOnlyTrailingWhitespace(command, consumed))
    {
        FlashConfigData_t *config = Flash_Config_GetData();

        if (actuator >= LETHE_WATER_CHANNELS)
        {
            ReplyError("WATER_RANGE");
            return;
        }

        if (config == NULL)
        {
            ReplyError("CONFIG_UNAVAILABLE");
            return;
        }

        /* Order matches the protocol: sprinklers, waterfall, mist. */
        if (actuator == 0U)
        {
            config->water.sprinklers = FactoryConfig()->water.sprinklers;
        }
        else if (actuator == 1U)
        {
            config->water.waterfall = FactoryConfig()->water.waterfall;
        }
        else
        {
            config->water.mist = FactoryConfig()->water.mist;
        }

        Scheduler_ReapplyWater((uint8_t)actuator);

        config_dirty = 1U;
        Reply("ACK,WATER_RESET_USE_CONFIG_SAVE\r\n");
        return;
    }

    ReplyError("WATER_FORMAT");
}

/* ========================================================================= */
/* FAN COMMANDS                                                              */
/* ========================================================================= */

static void HandleFan(const char *command)
{
    unsigned int fan;
    unsigned int pct;

    int consumed = 0;

    if (RejectIfDemoRunning())
    {
        return;
    }

    if ((sscanf(command, "FAN AUTO %u %n", &fan, &consumed) == 1) &&
        HasOnlyTrailingWhitespace(command, consumed))
    {
        if (fan >= FAN_COUNT)
        {
            ReplyError("FAN_RANGE");
            return;
        }

        Temperature_Controller_ClearFanOverride((Fan_Channel_t)fan);

        Reply("ACK,FAN_AUTO\r\n");
        return;
    }

    consumed = 0;

    if ((sscanf(command, "FAN SET %u %u %n",
                &fan, &pct, &consumed) != 2) ||
        !HasOnlyTrailingWhitespace(command, consumed))
    {
        ReplyError("FAN_FORMAT");
        return;
    }

    if ((fan >= FAN_COUNT) || (pct > 100U))
    {
        ReplyError("FAN_RANGE");
        return;
    }

    /*
     * Manual override: the automatic control rewrites the fans every second,
     * so a plain SetFanPWM() would be undone almost immediately. The
     * override lasts 10 minutes (or until FAN AUTO) and thermal protection
     * still wins when the automatic control demands >= 70 %.
     */
    Temperature_Controller_SetFanOverride((Fan_Channel_t)fan, (uint8_t)pct);

    Reply("ACK,FAN_SET\r\n");

    Debug_Printf("[Gateway] Fan %u override %u%%\r\n", fan, pct);
}

/* ========================================================================= */
/* TEMPERATURE COMMANDS                                                      */
/* ========================================================================= */

static int TempInRange(int value)
{
    return ((value >= GATEWAY_TEMP_TARGET_MIN_X10) &&
            (value <= GATEWAY_TEMP_TARGET_MAX_X10)) ? 1 : 0;
}

static void HandleTemperature(const char *command)
{
    int l1;
    int l2;
    int pcb;

    unsigned int day_start;
    unsigned int night_start;
    int day_target;
    int night_target;

    int consumed = 0;

    FlashConfigData_t *cfg = Flash_Config_GetData();

    /* TEMP SET <lamp1x10> <lamp2x10> <pcbx10>: fan start temperatures. */
    if ((sscanf(command, "TEMP SET %d %d %d %n",
                &l1, &l2, &pcb, &consumed) == 3) &&
        HasOnlyTrailingWhitespace(command, consumed))
    {
        if (!TempInRange(l1) || !TempInRange(l2) || !TempInRange(pcb))
        {
            ReplyError("TEMP_RANGE_X10");
            return;
        }

        if (cfg == NULL)
        {
            ReplyError("CONFIG_UNAVAILABLE");
            return;
        }

        /* Used live by the temperature controller; CONFIG SAVE persists. */
        cfg->temperature.lamp1_target_c10 = (int16_t)l1;
        cfg->temperature.lamp2_target_c10 = (int16_t)l2;
        cfg->temperature.pcb_target_c10 = (int16_t)pcb;

        config_dirty = 1U;
        Reply("ACK,TEMP_TARGETS_STAGED_USE_CONFIG_SAVE\r\n");
        return;
    }

    consumed = 0;

    /* TEMP SCHEDULE <dayStartMin> <nightStartMin> <dayx10> <nightx10> */
    if ((sscanf(command, "TEMP SCHEDULE %u %u %d %d %n",
                &day_start, &night_start, &day_target, &night_target,
                &consumed) == 4) &&
        HasOnlyTrailingWhitespace(command, consumed))
    {
        if ((day_start >= 1440U) ||
            (night_start >= 1440U) ||
            (day_start == night_start) ||
            !TempInRange(day_target) ||
            !TempInRange(night_target))
        {
            ReplyError("TEMP_SCHEDULE_RANGE");
            return;
        }

        if (cfg == NULL)
        {
            ReplyError("CONFIG_UNAVAILABLE");
            return;
        }

        cfg->temperature.day_start_minute = (uint16_t)day_start;
        cfg->temperature.night_start_minute = (uint16_t)night_start;
        cfg->temperature.terrarium_day_target_c10 = (int16_t)day_target;
        cfg->temperature.terrarium_night_target_c10 = (int16_t)night_target;

        /* The scheduler applies it within a second. */
        config_dirty = 1U;
        Reply("ACK,TEMP_SCHEDULE_STAGED_USE_CONFIG_SAVE\r\n");
        return;
    }

    ReplyError("TEMP_FORMAT");
}

/* ========================================================================= */
/* VOLTAGE RAIL COMMANDS                                                     */
/* ========================================================================= */

static void HandleRail(const char *command)
{
    unsigned int rail;
    unsigned int enabled;

    int consumed = 0;

    if ((sscanf(command, "RAIL SET %u %u %n",
                &rail, &enabled, &consumed) == 2) &&
        HasOnlyTrailingWhitespace(command, consumed))
    {
        if ((rail >= VOLTAGE_RAIL_COUNT) || (enabled > 1U))
        {
            ReplyError("RAIL_RANGE");
            return;
        }

#if GATEWAY_PROTECT_CONTROLLER_SUPPLY
        if ((enabled == 0U) &&
            ((rail == VOLTAGE_RAIL_24V_A) ||
             (rail == VOLTAGE_RAIL_3V3) ||
             (rail == VOLTAGE_RAIL_5V)))
        {
            ReplyError("RAIL_SUPPLIES_CONTROLLER");
            return;
        }
#endif

        if ((enabled == 0U) && (rail == VOLTAGE_RAIL_24V_F))
        {
            ReplyError("RAIL_HARDWIRED");
            return;
        }

        if (Voltage_Controller_SetRail(
                (Voltage_Rail_t)rail,
                (uint8_t)enabled) != HAL_OK)
        {
            ReplyError("RAIL_OPERATION_FAILED");
            return;
        }

        Reply("ACK,RAIL_SET\r\n");

        return;
    }

    consumed = 0;

    if ((sscanf(command, "RAIL REENABLE %u %n",
                &rail, &consumed) == 1) &&
        HasOnlyTrailingWhitespace(command, consumed))
    {
        if (rail >= VOLTAGE_RAIL_COUNT)
        {
            ReplyError("RAIL_RANGE");
            return;
        }

        if (Voltage_Controller_ReEnableRail(
                (Voltage_Rail_t)rail) != HAL_OK)
        {
            ReplyError("RAIL_REENABLE_FAILED");
            return;
        }

        Reply("ACK,RAIL_REENABLED\r\n");

        return;
    }

    ReplyError("RAIL_FORMAT");
}

/* ========================================================================= */
/* CONNECTOR COMMANDS                                                        */
/* ========================================================================= */

static void HandleConnector(const char *command)
{
    unsigned int connector;
    unsigned int enabled;

    int consumed = 0;

    if ((sscanf(command, "CONNECTOR SET %u %u %n",
                &connector, &enabled, &consumed) != 2) ||
        !HasOnlyTrailingWhitespace(command, consumed))
    {
        ReplyError("CONNECTOR_FORMAT");
        return;
    }

    if ((connector >= VOLTAGE_CONNECTOR_COUNT) || (enabled > 1U))
    {
        ReplyError("CONNECTOR_RANGE");
        return;
    }

    if (connector == VOLTAGE_CONNECTOR_230V)
    {
        ReplyError("230V_OUTPUT_PERMANENTLY_DISABLED");
        return;
    }

#if GATEWAY_PROTECT_CONTROLLER_SUPPLY
    if ((enabled == 0U) &&
        ((connector == VOLTAGE_CONNECTOR_3V3_B) ||
         (connector == VOLTAGE_CONNECTOR_5V_A)))
    {
        ReplyError("CONNECTOR_SUPPLIES_CONTROLLER");
        return;
    }
#endif

    if (Voltage_Controller_SetConnector(
            (Voltage_Connector_t)connector,
            (uint8_t)enabled) != HAL_OK)
    {
        ReplyError("CONNECTOR_OPERATION_FAILED");
        return;
    }

    Reply("ACK,CONNECTOR_SET\r\n");
}

/* ========================================================================= */
/* RTC DATE HELPERS                                                          */
/* ========================================================================= */

static uint8_t RTC_IsLeapYear(uint32_t year)
{
    if ((year % 400U) == 0U)
    {
        return 1U;
    }

    if ((year % 100U) == 0U)
    {
        return 0U;
    }

    return ((year % 4U) == 0U) ? 1U : 0U;
}

static uint8_t RTC_GetDaysInMonth(uint32_t year, uint32_t month)
{
    static const uint8_t days_per_month[12] =
    {
        31U, 28U, 31U, 30U,
        31U, 30U, 31U, 31U,
        30U, 31U, 30U, 31U
    };

    if ((month < 1U) || (month > 12U))
    {
        return 0U;
    }

    if ((month == 2U) && RTC_IsLeapYear(year))
    {
        return 29U;
    }

    return days_per_month[month - 1U];
}

/*
 * Returns STM32 HAL weekday values:
 *
 * Monday    = 1
 * Tuesday   = 2
 * Wednesday = 3
 * Thursday  = 4
 * Friday    = 5
 * Saturday  = 6
 * Sunday    = 7
 */
static uint8_t RTC_CalculateWeekday(
    uint32_t year,
    uint32_t month,
    uint32_t day)
{
    static const uint8_t offsets[12] =
    {
        0U, 3U, 2U, 5U, 0U, 3U,
        5U, 1U, 4U, 6U, 2U, 4U
    };

    uint32_t weekday;

    if (month < 3U)
    {
        year--;
    }

    weekday = (year +
               year / 4U -
               year / 100U +
               year / 400U +
               offsets[month - 1U] +
               day) % 7U;

    /* Sakamoto: Sunday = 0; STM32 HAL: Sunday = 7. */
    return (weekday == 0U) ? 7U : (uint8_t)weekday;
}

/* ========================================================================= */
/* RTC SET COMMAND                                                           */
/* ========================================================================= */

static void HandleRTCSet(const char *command)
{
    unsigned int year;
    unsigned int month;
    unsigned int day;

    unsigned int hour;
    unsigned int minute;
    unsigned int second;

    int consumed = 0;

    uint8_t weekday;

    HAL_StatusTypeDef status;

    if ((sscanf(command,
                "RTC SET %u %u %u %u %u %u %n",
                &year,
                &month,
                &day,
                &hour,
                &minute,
                &second,
                &consumed) != 6) ||
        !HasOnlyTrailingWhitespace(command, consumed))
    {
        ReplyError("RTC_FORMAT");
        return;
    }

    /* STM32 RTC HAL uses a two-digit year: 00..99 = 2000..2099. */
    if ((year < 2000U) || (year > 2099U))
    {
        ReplyError("RTC_YEAR_RANGE");
        return;
    }

    if ((month < 1U) || (month > 12U))
    {
        ReplyError("RTC_MONTH_RANGE");
        return;
    }

    if ((day < 1U) || (day > RTC_GetDaysInMonth(year, month)))
    {
        ReplyError("RTC_DAY_RANGE");
        return;
    }

    if (hour > 23U)
    {
        ReplyError("RTC_HOUR_RANGE");
        return;
    }

    if (minute > 59U)
    {
        ReplyError("RTC_MINUTE_RANGE");
        return;
    }

    if (second > 59U)
    {
        ReplyError("RTC_SECOND_RANGE");
        return;
    }

    weekday = RTC_CalculateWeekday(year, month, day);

    /*
     * Set time first, then date.
     * The RTC driver reads both registers in this order as well.
     */

    status = RTC_Lethe_SetTime(
        (uint8_t)hour,
        (uint8_t)minute,
        (uint8_t)second
    );

    if (status != HAL_OK)
    {
        ReplyError("RTC_SET_TIME_FAILED");

        Debug_Printf("[Gateway][RTC] Failed to set time\r\n");

        return;
    }

    status = RTC_Lethe_SetDate(
        weekday,
        (uint8_t)day,
        (uint8_t)month,
        (uint8_t)(year - 2000U)
    );

    if (status != HAL_OK)
    {
        ReplyError("RTC_SET_DATE_FAILED");

        Debug_Printf("[Gateway][RTC] Failed to set date\r\n");

        return;
    }

    Reply("ACK,RTC_SET\r\n");

    Debug_Printf(
        "[Gateway][RTC] Synchronized: %04u-%02u-%02u %02u:%02u:%02u\r\n",
        year,
        month,
        day,
        hour,
        minute,
        second
    );
}

/* ========================================================================= */
/* STATUS COMMAND                                                            */
/* ========================================================================= */

static void HandleStatus(void)
{
    uint8_t leds[LED_CHANNEL_COUNT] = {0};

    uint16_t volts[VOLTAGE_RAIL_COUNT] = {0};

    Temperature_Controller_Status_t ts = {0};

    Water_Controller_Status_t ws = {0};

    /*
     * Static: this function only runs from the single ESP32 task, and
     * keeping the buffer off the (small) task stack avoids a stack overflow.
     */
    static char line[GATEWAY_STATUS_LINE_SIZE];

    int n;

    uint32_t uptime = HAL_GetTick();

    unsigned int i;

    LED_GetAllIntensities(leds);

    for (i = 0; i < VOLTAGE_RAIL_COUNT; ++i)
    {
        volts[i] = Voltage_Controller_GetVoltage((Voltage_Rail_t)i);
    }

    Temperature_Controller_GetStatus(&ts);

    Water_Controller_GetStatus(&ws);

    n = snprintf(
        line,
        sizeof(line),
        "STATUS,%lu",
        (unsigned long)uptime
    );

    for (i = 0;
         (i < LED_CHANNEL_COUNT) &&
         (n > 0) &&
         ((size_t)n < sizeof(line));
         ++i)
    {
        n += snprintf(
            line + n,
            sizeof(line) - (size_t)n,
            ",%u",
            leds[i]
        );
    }

    for (i = 0;
         (i < VOLTAGE_RAIL_COUNT) &&
         (n > 0) &&
         ((size_t)n < sizeof(line));
         ++i)
    {
        n += snprintf(
            line + n,
            sizeof(line) - (size_t)n,
            ",%u",
            volts[i]
        );
    }

    for (i = 0;
         (i < TEMPERATURE_SENSOR_COUNT) &&
         (n > 0) &&
         ((size_t)n < sizeof(line));
         ++i)
    {
        n += snprintf(
            line + n,
            sizeof(line) - (size_t)n,
            ",%d",
            ts.temperature_x10[i]
        );
    }

    for (i = 0;
         (i < FAN_COUNT) &&
         (n > 0) &&
         ((size_t)n < sizeof(line));
         ++i)
    {
        n += snprintf(
            line + n,
            sizeof(line) - (size_t)n,
            ",%u",
            ts.fan_pwm[i]
        );
    }

    if ((n > 0) && ((size_t)n < sizeof(line)))
    {
        n += snprintf(
            line + n,
            sizeof(line) - (size_t)n,
            ",%u,%u,%u,%u,%u,%u,%u,%u,%u\r\n",
            (ws.sprinklers_running != 0U) ? 1U : 0U,
            (ws.waterfall_running != 0U) ? 1U : 0U,
            (ws.mist_running != 0U) ? 1U : 0U,
            (Water_Controller_IsSprinklerWaterAvailable() != 0U) ? 1U : 0U,
            (Water_Controller_IsMistWaterAvailable() != 0U) ? 1U : 0U,
            (Voltage_Controller_IsStarting() != 0U) ? 1U : 0U,
            (Voltage_Controller_HasFault() != 0U) ? 1U : 0U,
            /* 31st value: DEBUG_MODE, strictly 0 or 1. */
            (LETHE_DEBUG_MODE != 0U) ? 1U : 0U,
            /* 32nd value: demo state 0..6 */
            (unsigned int)Demo_GetState()
        );
    }

    if ((n > 0) && ((size_t)n < sizeof(line)))
    {
        Reply(line);

        /*
         * Terrarium climate (SHT41) is not part of the STATUS line, so it
         * follows as its own line:
         *   CLIMATE,<terrarium_x10>,<humidity_x10>,<sht41_ok>,<day>,
         *           <target_x10>,<purge>,<ntc_fault_mask>
         */
        n = snprintf(
            line,
            sizeof(line),
            "CLIMATE,%d,%u,%u,%u,%d,%u,%u\r\n",
            (int)ts.terrarium_temperature_x10,
            (unsigned int)ts.terrarium_humidity_x10,
            (ts.sht41_ok != 0U) ? 1U : 0U,
            (ts.day_mode != 0U) ? 1U : 0U,
            (int)Temperature_Controller_GetTerrariumTarget(),
            (ts.humidity_purge_override != 0U) ? 1U : 0U,
            (unsigned int)(ts.sensor_fault_mask & 0x0FU));

        if ((n > 0) && ((size_t)n < sizeof(line)))
        {
            Reply(line);
        }
    }
    else
    {
        ReplyError("STATUS_OVERFLOW");
    }
}

/* ========================================================================= */
/* EMERGENCY STOP                                                            */
/* ========================================================================= */

static void HandleEmergencyStop(void)
{
    unsigned int i;

    /* An emergency stop ends the demo first so it cannot switch outputs on. */
    Demo_Abort();

    for (i = 0; i < LED_CHANNEL_COUNT; ++i)
    {
        LED_Off((LED_Channel_t)i);
    }

    Water_Controller_Sprinklers_Off();

    Water_Controller_Waterfall_Off();

    Water_Controller_Mist_Off();

    /*
     * Fans: override to 0 %. Thermal protection still restarts a fan that
     * is needed to cool an overheating lamp or PCB, and the terrarium fan
     * keeps its minimum speed.
     */
    for (i = 0; i < FAN_COUNT; ++i)
    {
        Temperature_Controller_SetFanOverride((Fan_Channel_t)i, 0U);
    }

    /* Keep the schedules from switching outputs back on until SCHED RESUME. */
    Scheduler_SetHold(1U);

    Reply("ACK,ESTOP_ACTUATORS_OFF\r\n");

    Debug_Printf(
        "[Gateway] ESTOP: actuators off, schedules held; supply rails unchanged\r\n"
    );
}

/* ========================================================================= */
/* MAIN COMMAND DISPATCHER                                                   */
/* ========================================================================= */

/* ========================================================================= */
/* CONFIG GET                                                                */
/* ========================================================================= */

/*
 * Reports the configuration that is currently active in RAM:
 *   LEDCFG,<ch>,<enabled>,<target>,<riseStart>,<riseMin>,<fallStart>,<fallMin>
 *   WATERCFG,<actuator>,<en0>,<start0>,<dur0>,<en1>,<start1>,<dur1>,<en2>,<start2>,<dur2>
 *   TEMPCFG,<dayStart>,<nightStart>,<dayx10>,<nightx10>,<lamp1x10>,<lamp2x10>,<pcbx10>
 *   CFGINFO,<unsaved 0|1>,<boot source 0|1|2>      (always last)
 * Times are minutes after midnight.
 */
static void HandleConfigGet(void)
{
    FlashConfigData_t *cfg = Flash_Config_GetData();
    char line[128];
    uint8_t i;
    uint8_t e;

    if (cfg == NULL)
    {
        ReplyError("CONFIG_UNAVAILABLE");
        return;
    }

    for (i = 0U; (i < GATEWAY_CFG_LED_CHANNELS) && (i < LETHE_LED_CHANNELS); i++)
    {
        const FlashConfig_LED_Channel_t *c = &cfg->led.channel[i];

        (void)snprintf(line, sizeof(line),
                       "LEDCFG,%u,%u,%u,%u,%u,%u,%u\r\n",
                       (unsigned int)i,
                       (unsigned int)c->enabled,
                       (unsigned int)c->target_percent,
                       (unsigned int)c->rise_start_minute,
                       (unsigned int)c->rise_duration_minutes,
                       (unsigned int)c->fall_start_minute,
                       (unsigned int)c->fall_duration_minutes);
        Reply(line);
    }

    {
        const FlashConfig_WaterSchedule_t *schedules[3];

        schedules[0] = &cfg->water.sprinklers;
        schedules[1] = &cfg->water.waterfall;
        schedules[2] = &cfg->water.mist;

        for (i = 0U; i < 3U; i++)
        {
            int n = snprintf(line, sizeof(line), "WATERCFG,%u", (unsigned int)i);

            for (e = 0U; (e < LETHE_MAX_WATER_EVENTS) && (n > 0) &&
                         ((size_t)n < sizeof(line)); e++)
            {
                n += snprintf(line + n, sizeof(line) - (size_t)n, ",%u,%u,%u",
                              (unsigned int)schedules[i]->event[e].enabled,
                              (unsigned int)schedules[i]->event[e].start_minute,
                              (unsigned int)schedules[i]->event[e].duration_minutes);
            }

            if ((n > 0) && ((size_t)n + 3U < sizeof(line)))
            {
                line[n++] = '\r';
                line[n++] = '\n';
                line[n] = '\0';
                Reply(line);
            }
        }
    }

    (void)snprintf(line, sizeof(line),
                   "TEMPCFG,%u,%u,%d,%d,%d,%d,%d\r\n",
                   (unsigned int)cfg->temperature.day_start_minute,
                   (unsigned int)cfg->temperature.night_start_minute,
                   (int)cfg->temperature.terrarium_day_target_c10,
                   (int)cfg->temperature.terrarium_night_target_c10,
                   (int)cfg->temperature.lamp1_target_c10,
                   (int)cfg->temperature.lamp2_target_c10,
                   (int)cfg->temperature.pcb_target_c10);
    Reply(line);

    (void)snprintf(line, sizeof(line), "CFGINFO,%u,%u\r\n",
                   (unsigned int)config_dirty,
                   (unsigned int)Flash_Config_GetLoadSource());
    Reply(line);
}

void Gateway_HandleCommand(const char *command)
{
    if ((command == NULL) || (command[0] == '\0'))
    {
        return;
    }

    Debug_Printf("[Gateway] RX: %s\r\n", command);

    if (strcmp(command, "HELP") == 0)
    {
        ReplyHelp();
    }
    else if (strcmp(command, "PING") == 0)
    {
        Reply("PONG\r\n");
    }
    else if (strcmp(command, "STATUS") == 0)
    {
        HandleStatus();
    }
    else if (strcmp(command, "CONFIG GET") == 0)
    {
        HandleConfigGet();
    }
    else if (strcmp(command, "CONFIG SAVE") == 0)
    {
        FlashConfigData_t *cfg = Flash_Config_GetData();

        if ((cfg != NULL) && (Flash_Config_Save(cfg) == HAL_OK))
        {
            config_dirty = 0U;
            Reply("ACK,CONFIG_SAVED\r\n");
        }
        else
        {
            ReplyError("CONFIG_SAVE_FAILED");
        }
    }
    else if (strcmp(command, "ESTOP") == 0)
    {
        HandleEmergencyStop();
    }
    else if (strncmp(command, "RTC SET ", 8U) == 0)
    {
        HandleRTCSet(command);
    }
    else if (strncmp(command, "LED ", 4U) == 0)
    {
        HandleLED(command);
    }
    else if (strncmp(command, "WATER ", 6U) == 0)
    {
        HandleWater(command);
    }
    else if (strncmp(command, "DEMO ", 5U) == 0)
    {
        HandleDemo(command);
    }
    else if (strcmp(command, "SCHED RESUME") == 0)
    {
        Scheduler_SetHold(0U);
        Reply("ACK,SCHED_RESUMED\r\n");
    }
    else if (strncmp(command, "FAN ", 4U) == 0)
    {
        if (RequireDebugMode())
        {
            HandleFan(command);
        }
    }
    else if (strncmp(command, "TEMP ", 5U) == 0)
    {
        HandleTemperature(command);
    }
    else if (strncmp(command, "RAIL ", 5U) == 0)
    {
        if (RequireDebugMode())
        {
            HandleRail(command);
        }
    }
    else if (strncmp(command, "CONNECTOR ", 10U) == 0)
    {
        if (RequireDebugMode())
        {
            HandleConnector(command);
        }
    }
    else
    {
        ReplyError("UNKNOWN_COMMAND");
    }
}
