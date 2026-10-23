#include "Gateway_Handle.h"

#include "ESP32.h"
#include "Debug.h"
#include "FRAM_config.h"
#include "LED_controller.h"
#include "Voltage_controller.h"
#include "Temperature_controller.h"
#include "Water_controller.h"
#include "Interface.h"

#include "main.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <stdint.h>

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

static void ReplyHelp(void)
{
    Reply("INFO,Lethe serial protocol v1\r\n");
    Reply("INFO,LED SET <ch 0..5> <pct 0..100>\r\n");
    Reply("INFO,LED SCHEDULE <ch> <en> <target> <riseStartMin> <riseDurMin> <fallStartMin> <fallDurMin>\r\n");
    Reply("INFO,WATER SET <0=sprinklers|1=waterfall|2=mist> <0|1>\r\n");
    Reply("INFO,WATER PWM <pct>; WATER SCHEDULE <actuator> <event 0..2> <en> <startMin> <durationMin>\r\n");
    Reply("INFO,FAN SET <0=PCB|1=LAMP1|2=LAMP2|3=TERRARIUM> <pct>\r\n");
    Reply("INFO,TEMP SET <lamp1x10> <lamp2x10> <pcbx10> <terrariumx10>\r\n");
    Reply("INFO,RAIL SET <0..7> <0|1>; RAIL REENABLE <0..7>\r\n");
    Reply("INFO,CONNECTOR SET <0..9> <0|1>; CONFIG SAVE; STATUS; PING; ESTOP\r\n");
}

static void HandleLED(const char *command)
{
    unsigned int ch, pct, en, target, rs, rd, fs, fd;
    FlashConfigData_t *cfg = Flash_Config_GetData();

    if (sscanf(command, "LED SET %u %u", &ch, &pct) == 2)
    {
        if ((ch >= LED_CHANNEL_COUNT) || (pct > 100U))
        {
            ReplyError("LED_RANGE");
            return;
        }
        LED_Set((LED_Channel_t)ch, (uint8_t)pct);
        if (cfg != NULL)
        {
            cfg->led.channel[ch].enabled = 1U;
            cfg->led.channel[ch].target_percent = (uint8_t)pct;
        }
        Reply("ACK,LED_SET\r\n");
        Debug_Printf("[Gateway] LED channel %u set to %u%%\r\n", ch, pct);
        return;
    }

    if (sscanf(command, "LED SCHEDULE %u %u %u %u %u %u %u",
               &ch, &en, &target, &rs, &rd, &fs, &fd) == 7)
    {
        if ((ch >= LETHE_LED_CHANNELS) || (en > 1U) || (target > 100U) ||
            (rs >= 1440U) || (fs >= 1440U) || (rd > 1440U) || (fd > 1440U))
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
        Reply("ACK,LED_SCHEDULE_STAGED_USE_CONFIG_SAVE\r\n");
        Debug_Printf("[Gateway] LED schedule %u updated in RAM\r\n", ch);
        return;
    }
    ReplyError("LED_FORMAT");
}

static void HandleWater(const char *command)
{
    unsigned int actuator, enabled, pct, event, start, duration;
    FlashConfigData_t *cfg = Flash_Config_GetData();
    FlashConfig_WaterSchedule_t *schedule = NULL;

    if (sscanf(command, "WATER SET %u %u", &actuator, &enabled) == 2)
    {
        if ((actuator > 2U) || (enabled > 1U))
        {
            ReplyError("WATER_RANGE");
            return;
        }

        if (actuator == 0U)
        {
            if (enabled) Water_Controller_Sprinklers_On();
            else Water_Controller_Sprinklers_Off();
        }
        else if (actuator == 1U)
        {
            if (enabled) Water_Controller_Waterfall_On();
            else Water_Controller_Waterfall_Off();
        }
        else
        {
            if (enabled) Water_Controller_Mist_On();
            else Water_Controller_Mist_Off();
        }
        Reply("ACK,WATER_SET\r\n");
        Debug_Printf("[Gateway] water actuator %u -> %u\r\n", actuator, enabled);
        return;
    }

    if (sscanf(command, "WATER PWM %u", &pct) == 1)
    {
        if (pct > 100U)
        {
            ReplyError("WATER_PWM_RANGE");
            return;
        }
        Water_Controller_Sprinklers_SetPWM((uint8_t)pct);
        Reply("ACK,WATER_PWM\r\n");
        return;
    }

    if (sscanf(command, "WATER SCHEDULE %u %u %u %u %u",
               &actuator, &event, &enabled, &start, &duration) == 5)
    {
        if ((actuator > 2U) || (event >= LETHE_MAX_WATER_EVENTS) ||
            (enabled > 1U) || (start >= 1440U) || (duration > 1440U))
        {
            ReplyError("WATER_SCHEDULE_RANGE");
            return;
        }
        if (cfg == NULL)
        {
            ReplyError("CONFIG_UNAVAILABLE");
            return;
        }
        if (actuator == 0U) schedule = &cfg->water.sprinklers;
        else if (actuator == 1U) schedule = &cfg->water.waterfall;
        else schedule = &cfg->water.mist;

        schedule->event[event].enabled = (uint8_t)enabled;
        schedule->event[event].start_minute = (uint16_t)start;
        schedule->event[event].duration_minutes = (uint16_t)duration;
        Reply("ACK,WATER_SCHEDULE_STAGED_USE_CONFIG_SAVE\r\n");
        return;
    }

    ReplyError("WATER_FORMAT");
}

static void HandleFan(const char *command)
{
    unsigned int fan, pct;
    FlashConfigData_t *cfg = Flash_Config_GetData();
    if (sscanf(command, "FAN SET %u %u", &fan, &pct) != 2)
    {
        ReplyError("FAN_FORMAT");
        return;
    }
    if ((fan >= FAN_COUNT) || (pct > 100U))
    {
        ReplyError("FAN_RANGE");
        return;
    }

    Temperature_Controller_SetFanPWM((Fan_Channel_t)fan, (uint8_t)pct);
    if (cfg != NULL)
    {
        if (fan == FAN_PCB) cfg->fan.pcb_percent = (uint8_t)pct;
        else if (fan == FAN_LAMP1) cfg->fan.lamp1_percent = (uint8_t)pct;
        else if (fan == FAN_LAMP2) cfg->fan.lamp2_percent = (uint8_t)pct;
        else cfg->fan.terrarium_percent = (uint8_t)pct;
    }
    Reply("ACK,FAN_SET\r\n");
}

static void HandleTemperature(const char *command)
{
    int l1, l2, pcb, terr;
    FlashConfigData_t *cfg = Flash_Config_GetData();
    if (sscanf(command, "TEMP SET %d %d %d %d", &l1, &l2, &pcb, &terr) != 4)
    {
        ReplyError("TEMP_FORMAT");
        return;
    }
    if ((l1 < -400) || (l1 > 1250) || (l2 < -400) || (l2 > 1250) ||
        (pcb < -400) || (pcb > 1250) || (terr < -400) || (terr > 1250))
    {
        ReplyError("TEMP_RANGE_X10");
        return;
    }
    if (cfg == NULL)
    {
        ReplyError("CONFIG_UNAVAILABLE");
        return;
    }
    cfg->temperature.lamp1_target_c10 = (int16_t)l1;
    cfg->temperature.lamp2_target_c10 = (int16_t)l2;
    cfg->temperature.pcb_target_c10 = (int16_t)pcb;
    cfg->temperature.terrarium_target_c10 = (int16_t)terr;
    Reply("ACK,TEMP_TARGETS_STAGED_USE_CONFIG_SAVE\r\n");
}

static void HandleRail(const char *command)
{
    unsigned int rail, enabled;
    if (sscanf(command, "RAIL SET %u %u", &rail, &enabled) == 2)
    {
        if ((rail >= VOLTAGE_RAIL_COUNT) || (enabled > 1U))
        {
            ReplyError("RAIL_RANGE");
            return;
        }
        if (Voltage_Controller_SetRail((Voltage_Rail_t)rail, (uint8_t)enabled) != HAL_OK)
        {
            ReplyError("RAIL_OPERATION_FAILED");
            return;
        }
        Reply("ACK,RAIL_SET\r\n");
        return;
    }

    if (sscanf(command, "RAIL REENABLE %u", &rail) == 1)
    {
        if (rail >= VOLTAGE_RAIL_COUNT)
        {
            ReplyError("RAIL_RANGE");
            return;
        }
        if (Voltage_Controller_ReEnableRail((Voltage_Rail_t)rail) != HAL_OK)
        {
            ReplyError("RAIL_REENABLE_FAILED");
            return;
        }
        Reply("ACK,RAIL_REENABLED\r\n");
        return;
    }
    ReplyError("RAIL_FORMAT");
}

static void HandleConnector(const char *command)
{
    unsigned int connector, enabled;
    if (sscanf(command, "CONNECTOR SET %u %u", &connector, &enabled) != 2)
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
    if (Voltage_Controller_SetConnector((Voltage_Connector_t)connector,
                                        (uint8_t)enabled) != HAL_OK)
    {
        ReplyError("CONNECTOR_OPERATION_FAILED");
        return;
    }
    Reply("ACK,CONNECTOR_SET\r\n");
}

static void HandleStatus(void)
{
    uint8_t leds[LED_CHANNEL_COUNT] = {0};
    uint16_t volts[VOLTAGE_RAIL_COUNT] = {0};
    Temperature_Controller_Status_t ts = {0};
    Water_Controller_Status_t ws = {0};
    char line[256];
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

    n = snprintf(line, sizeof(line),
        "STATUS,%lu", (unsigned long)uptime);
    for (i = 0; i < LED_CHANNEL_COUNT && n > 0 && (size_t)n < sizeof(line); ++i)
        n += snprintf(line + n, sizeof(line) - (size_t)n, ",%u", leds[i]);
    for (i = 0; i < VOLTAGE_RAIL_COUNT && n > 0 && (size_t)n < sizeof(line); ++i)
        n += snprintf(line + n, sizeof(line) - (size_t)n, ",%u", volts[i]);
    for (i = 0; i < TEMPERATURE_SENSOR_COUNT && n > 0 && (size_t)n < sizeof(line); ++i)
        n += snprintf(line + n, sizeof(line) - (size_t)n, ",%d", ts.temperature_x10[i]);
    for (i = 0; i < FAN_COUNT && n > 0 && (size_t)n < sizeof(line); ++i)
        n += snprintf(line + n, sizeof(line) - (size_t)n, ",%u", ts.fan_pwm[i]);

    if (n > 0 && (size_t)n < sizeof(line))
    {
        n += snprintf(line + n, sizeof(line) - (size_t)n,
            ",%u,%u,%u,%u,%u,%u,%u\r\n",
            ws.sprinklers_running, ws.waterfall_running, ws.mist_running,
            Water_Controller_IsSprinklerWaterAvailable(),
            Water_Controller_IsMistWaterAvailable(),
            Voltage_Controller_IsStarting(),
            Voltage_Controller_HasFault());
    }

    if ((n > 0) && ((size_t)n < sizeof(line)))
    {
        Reply(line);
    }
    else
    {
        ReplyError("STATUS_OVERFLOW");
    }
}

static void HandleEmergencyStop(void)
{
    unsigned int i;
    for (i = 0; i < LED_CHANNEL_COUNT; ++i)
    {
        LED_Off((LED_Channel_t)i);
    }
    Water_Controller_Sprinklers_Off();
    Water_Controller_Waterfall_Off();
    Water_Controller_Mist_Off();
    for (i = 0; i < FAN_COUNT; ++i)
    {
        Temperature_Controller_SetFanPWM((Fan_Channel_t)i, 0U);
    }
    Reply("ACK,ESTOP_ACTUATORS_OFF\r\n");
    Debug_Printf("[Gateway] ESTOP: actuators off; supply rails unchanged\r\n");
}

void Gateway_HandleCommand(const char *command)
{
    if ((command == NULL) || (command[0] == '\0')) return;

    Debug_Printf("[Gateway] RX: %s\r\n", command);

    if (strcmp(command, "HELP") == 0) ReplyHelp();
    else if (strcmp(command, "PING") == 0) Reply("PONG\r\n");
    else if (strcmp(command, "STATUS") == 0) HandleStatus();
    else if (strcmp(command, "CONFIG SAVE") == 0)
    {
        FlashConfigData_t *cfg = Flash_Config_GetData();
        if ((cfg != NULL) && (Flash_Config_Save(cfg) == HAL_OK))
            Reply("ACK,CONFIG_SAVED\r\n");
        else
            ReplyError("CONFIG_SAVE_FAILED");
    }
    else if (strcmp(command, "ESTOP") == 0) HandleEmergencyStop();
    else if (strncmp(command, "LED ", 4U) == 0) HandleLED(command);
    else if (strncmp(command, "WATER ", 6U) == 0) HandleWater(command);
    else if (strncmp(command, "FAN ", 4U) == 0) HandleFan(command);
    else if (strncmp(command, "TEMP ", 5U) == 0) HandleTemperature(command);
    else if (strncmp(command, "RAIL ", 5U) == 0) HandleRail(command);
    else if (strncmp(command, "CONNECTOR ", 10U) == 0) HandleConnector(command);
    else ReplyError("UNKNOWN_COMMAND");
}
