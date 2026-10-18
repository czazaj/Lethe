#include "Gateway_Handle.h"

#include "Debug.h"
#include "Interface.h"
#include "Temperature_controller.h" /* Use your project's exact filename. */
#include "ESP32.h"

#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <stdint.h>

/*
 * Responses are sent regardless of debug mode.
 * Debug messages, in contrast, are suppressed when LETHE_DEBUG_MODE == 0U.
 */
static void Gateway_SendResponse(const char *message)
{
    ESP32_SendText(message);
}

static int HasOnlyTrailingWhitespace(const char *text, int position)
{
    while (text[position] != '\0')
    {
        if (!isspace((unsigned char)text[position]))
        {
            return 0;
        }

        position++;
    }

    return 1;
}

static void Gateway_HandleRGB(const char *command)
{
    unsigned int red;
    unsigned int green;
    unsigned int blue;
    int consumed = 0;

    if (sscanf(command, "RGB R=%u,G=%u,B=%u%n",
               &red, &green, &blue, &consumed) != 3 ||
        !HasOnlyTrailingWhitespace(command, consumed))
    {
        Gateway_SendResponse("ERR: RGB FORMAT\r\n");
        Debug_Printf("[Gateway] Invalid RGB command\r\n");
        return;
    }

    if ((red > 1999U) || (green > 1999U) || (blue > 1999U))
    {
        Gateway_SendResponse("ERR: RGB RANGE 0..1999\r\n");
        Debug_Printf("[Gateway] RGB command rejected: out of range\r\n");
        return;
    }

    Interface_SetRGB((uint16_t)red,
                     (uint16_t)green,
                     (uint16_t)blue);

    char response[64];

    (void)snprintf(response, sizeof(response),
                   "ACK: RGB R=%u,G=%u,B=%u\r\n",
                   red, green, blue);

    Gateway_SendResponse(response);

    Debug_Printf("[Gateway] RGB command applied\r\n");
}

static void Gateway_HandleFan(const char *command)
{
    unsigned int percent;
    int consumed = 0;
    Fan_Channel_t fan;

    /*
     * Identify the fan by matching the full command prefix.
     * These names match the existing Temperature Controller API.
     */
    if (sscanf(command, "FAN LAMP1=%u%n", &percent, &consumed) == 1 &&
        HasOnlyTrailingWhitespace(command, consumed))
    {
        fan = FAN_LAMP1;
    }
    else if (sscanf(command, "FAN LAMP2=%u%n", &percent, &consumed) == 1 &&
             HasOnlyTrailingWhitespace(command, consumed))
    {
        fan = FAN_LAMP2;
    }
    else if (sscanf(command, "FAN PCB=%u%n", &percent, &consumed) == 1 &&
             HasOnlyTrailingWhitespace(command, consumed))
    {
        fan = FAN_PCB;
    }
    else if (sscanf(command, "FAN TERRARIUM=%u%n", &percent, &consumed) == 1 &&
             HasOnlyTrailingWhitespace(command, consumed))
    {
        fan = FAN_TERRARIUM;
    }
    else
    {
        Gateway_SendResponse("ERR: FAN FORMAT\r\n");
        Debug_Printf("[Gateway] Invalid fan command\r\n");
        return;
    }

    if (percent > 100U)
    {
        Gateway_SendResponse("ERR: FAN RANGE 0..100\r\n");
        Debug_Printf("[Gateway] Fan command rejected: out of range\r\n");
        return;
    }

    Temperature_Controller_SetFanPWM(fan, (uint8_t)percent);

    char response[64];

    (void)snprintf(response, sizeof(response),
                   "ACK: FAN PWM=%u%%\r\n", percent);

    Gateway_SendResponse(response);

    Debug_Printf("[Gateway] Fan command applied: %u%%\r\n", percent);
}

void Gateway_HandleCommand(const char *command)
{
    if ((command == NULL) || (command[0] == '\0'))
    {
        return;
    }

    Debug_Printf("[Gateway] Received command: %s\r\n", command);

    if (strncmp(command, "RGB ", 4U) == 0)
    {
        Gateway_HandleRGB(command);
    }
    else if (strncmp(command, "FAN ", 4U) == 0)
    {
        Gateway_HandleFan(command);
    }
    else
    {
        Gateway_SendResponse("ERR: UNKNOWN COMMAND\r\n");
        Debug_Printf("[Gateway] Unknown command\r\n");
    }
}
