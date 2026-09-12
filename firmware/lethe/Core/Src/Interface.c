#include "Interface.h"

#include "Menu.h"
#include "SH1106.h"
#include "Voltage_Controller.h"

#include "cmsis_os2.h"

#include "u8g2.h"

#include <stdio.h>
#include <string.h>

extern TIM_HandleTypeDef htim1;

#define INTERFACE_BUTTON_COOLDOWN_MS    150U

static uint32_t interface_last_button_time = 0U;

static Menu_View_t interface_view;

static Menu_Button_t Interface_ReadButton(void);

static void Interface_UpdateButtons(void);
static void Interface_UpdateRGB(void);
static void Interface_DisplayUpdate(void);

static void Interface_DisplayMain(void);
static void Interface_DisplayPCBStatus(void);
static void Interface_DisplayPWMStatus(void);
static void Interface_DisplayPWMEdit(void);
static void Interface_DisplaySettings(void);

static void Interface_DrawVoltage(
    uint8_t y,
    const char *name,
    uint16_t voltage,
    uint8_t healthy);

static void Interface_DrawPWMLine(
    uint8_t y,
    const char *name,
    uint8_t value,
    uint8_t selected);

void Interface_Init(void)
{
    /*
     * Start RGB PWM channels.
     *
     * CH1 = Blue
     * CH2 = Green
     * CH3 = Red
     */
    HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1);
    HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_2);
    HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_3);

    /*
     * RGB initially off.
     */
    __HAL_TIM_SET_COMPARE(
        &htim1,
        TIM_CHANNEL_1,
        0U);

    __HAL_TIM_SET_COMPARE(
        &htim1,
        TIM_CHANNEL_2,
        0U);

    __HAL_TIM_SET_COMPARE(
        &htim1,
        TIM_CHANNEL_3,
        0U);

    SH1106_Init();

    Menu_Init();

    interface_last_button_time = 0U;
}

void Interface_Update(void)
{
    Interface_UpdateButtons();

    Menu_Update();

    Interface_UpdateRGB();

    Interface_DisplayUpdate();
}

static void Interface_UpdateButtons(void)
{
    Menu_Button_t button;

    button = Interface_ReadButton();

    if (button != MENU_BUTTON_NONE)
    {
        Menu_HandleButton(button);
    }
}

static Menu_Button_t Interface_ReadButton(void)
{
    uint32_t now;

    now = osKernelGetTickCount();

    if ((now - interface_last_button_time) <
        INTERFACE_BUTTON_COOLDOWN_MS)
    {
        return MENU_BUTTON_NONE;
    }

    /*
     * Buttons are active LOW.
     */

    if (HAL_GPIO_ReadPin(
            GPIOE,
            GPIO_PIN_11) == GPIO_PIN_RESET)
    {
        interface_last_button_time = now;
        return MENU_BUTTON_UP;
    }

    if (HAL_GPIO_ReadPin(
            GPIOE,
            GPIO_PIN_12) == GPIO_PIN_RESET)
    {
        interface_last_button_time = now;
        return MENU_BUTTON_RIGHT;
    }

    if (HAL_GPIO_ReadPin(
            GPIOE,
            GPIO_PIN_13) == GPIO_PIN_RESET)
    {
        interface_last_button_time = now;
        return MENU_BUTTON_DOWN;
    }

    if (HAL_GPIO_ReadPin(
            GPIOE,
            GPIO_PIN_10) == GPIO_PIN_RESET)
    {
        interface_last_button_time = now;
        return MENU_BUTTON_LEFT;
    }

    if (HAL_GPIO_ReadPin(
            GPIOE,
            GPIO_PIN_8) == GPIO_PIN_RESET)
    {
        interface_last_button_time = now;
        return MENU_BUTTON_BACK;
    }

    if (HAL_GPIO_ReadPin(
            GPIOE,
            GPIO_PIN_9) == GPIO_PIN_RESET)
    {
        interface_last_button_time = now;
        return MENU_BUTTON_CONFIRM;
    }

    return MENU_BUTTON_NONE;
}

static void Interface_UpdateRGB(void)
{
    uint32_t arr;

    arr = __HAL_TIM_GET_AUTORELOAD(&htim1);

    if (Voltage_Controller_HasFault())
    {
        /*
         * RED
         */
        __HAL_TIM_SET_COMPARE(
            &htim1,
            TIM_CHANNEL_1,
            0U);

        __HAL_TIM_SET_COMPARE(
            &htim1,
            TIM_CHANNEL_2,
            0U);

        __HAL_TIM_SET_COMPARE(
            &htim1,
            TIM_CHANNEL_3,
            arr);
    }
    else if (Voltage_Controller_IsStarting())
    {
        /*
         * BLUE
         */
        __HAL_TIM_SET_COMPARE(
            &htim1,
            TIM_CHANNEL_1,
            arr);

        __HAL_TIM_SET_COMPARE(
            &htim1,
            TIM_CHANNEL_2,
            0U);

        __HAL_TIM_SET_COMPARE(
            &htim1,
            TIM_CHANNEL_3,
            0U);
    }
    else
    {
        /*
         * GREEN
         */
        __HAL_TIM_SET_COMPARE(
            &htim1,
            TIM_CHANNEL_1,
            0U);

        __HAL_TIM_SET_COMPARE(
            &htim1,
            TIM_CHANNEL_2,
            arr);

        __HAL_TIM_SET_COMPARE(
            &htim1,
            TIM_CHANNEL_3,
            0U);
    }
}

static void Interface_DisplayUpdate(void)
{
    Menu_GetView(&interface_view);

    u8g2_ClearBuffer(&sh1106);

    switch (interface_view.screen)
    {
        case MENU_SCREEN_MAIN:
            Interface_DisplayMain();
            break;

        case MENU_SCREEN_PCB_STATUS:
            Interface_DisplayPCBStatus();
            break;

        case MENU_SCREEN_PWM_STATUS:
            Interface_DisplayPWMStatus();
            break;

        case MENU_SCREEN_PWM_EDIT:
            Interface_DisplayPWMEdit();
            break;

        case MENU_SCREEN_SETTINGS:
            Interface_DisplaySettings();
            break;

        default:
            Interface_DisplayMain();
            break;
    }

    /*
     * Send the complete display buffer only once.
     */
    SH1106_SendBuffer();
}

static void Interface_DisplayMain(void)
{
    SH1106_SetFont(u8g2_font_6x10_tf);

    u8g2_DrawStr(
        &sh1106,
        2,
        10,
        "LETHE");

    u8g2_DrawHLine(
        &sh1106,
        0,
        13,
        128);

    if (interface_view.main_selection ==
        MENU_MAIN_PCB_STATUS)
    {
        u8g2_DrawStr(
            &sh1106,
            4,
            27,
            "> PCB STATUS");
    }
    else
    {
        u8g2_DrawStr(
            &sh1106,
            4,
            27,
            "  PCB STATUS");
    }

    if (interface_view.main_selection ==
        MENU_MAIN_PWM)
    {
        u8g2_DrawStr(
            &sh1106,
            4,
            41,
            "> PWM");
    }
    else
    {
        u8g2_DrawStr(
            &sh1106,
            4,
            41,
            "  PWM");
    }

    if (interface_view.main_selection ==
        MENU_MAIN_SETTINGS)
    {
        u8g2_DrawStr(
            &sh1106,
            4,
            55,
            "> SETTINGS");
    }
    else
    {
        u8g2_DrawStr(
            &sh1106,
            4,
            55,
            "  SETTINGS");
    }
}

static void Interface_DisplayPCBStatus(void)
{
    uint8_t scroll;
    int16_t temp;
    char buffer[32];

    scroll = interface_view.pcb_scroll;

    SH1106_SetFont(u8g2_font_6x10_tf);

    u8g2_DrawStr(
        &sh1106,
        2,
        9,
        "PCB STATUS");

    u8g2_DrawHLine(
        &sh1106,
        0,
        12,
        128);

    switch (scroll)
    {
        case 0:

            Interface_DrawVoltage(
                22,
                "3V3",
                interface_view.voltage_3v3,
                interface_view.health_3v3);

            Interface_DrawVoltage(
                35,
                "5V",
                interface_view.voltage_5v,
                interface_view.health_5v);

            Interface_DrawVoltage(
                48,
                "+24V",
                interface_view.voltage_24v,
                interface_view.health_24v);

            Interface_DrawVoltage(
                61,
                "24V_B",
                interface_view.voltage_24v_b,
                interface_view.health_24v_b);

            break;


        case 1:

            Interface_DrawVoltage(
                22,
                "5V",
                interface_view.voltage_5v,
                interface_view.health_5v);

            Interface_DrawVoltage(
                35,
                "+24V",
                interface_view.voltage_24v,
                interface_view.health_24v);

            Interface_DrawVoltage(
                48,
                "24V_B",
                interface_view.voltage_24v_b,
                interface_view.health_24v_b);

            Interface_DrawVoltage(
                61,
                "24V_C",
                interface_view.voltage_24v_c,
                interface_view.health_24v_c);

            break;


        case 2:

            Interface_DrawVoltage(
                22,
                "+24V",
                interface_view.voltage_24v,
                interface_view.health_24v);

            Interface_DrawVoltage(
                35,
                "24V_B",
                interface_view.voltage_24v_b,
                interface_view.health_24v_b);

            Interface_DrawVoltage(
                48,
                "24V_C",
                interface_view.voltage_24v_c,
                interface_view.health_24v_c);

            Interface_DrawVoltage(
                61,
                "24V_D",
                interface_view.voltage_24v_d,
                interface_view.health_24v_d);

            break;


        case 3:

            Interface_DrawVoltage(
                22,
                "24V_B",
                interface_view.voltage_24v_b,
                interface_view.health_24v_b);

            Interface_DrawVoltage(
                35,
                "24V_C",
                interface_view.voltage_24v_c,
                interface_view.health_24v_c);

            Interface_DrawVoltage(
                48,
                "24V_D",
                interface_view.voltage_24v_d,
                interface_view.health_24v_d);

            Interface_DrawVoltage(
                61,
                "24V_E",
                interface_view.voltage_24v_e,
                interface_view.health_24v_e);

            break;


        case 4:

            Interface_DrawVoltage(
                22,
                "24V_C",
                interface_view.voltage_24v_c,
                interface_view.health_24v_c);

            Interface_DrawVoltage(
                35,
                "24V_D",
                interface_view.voltage_24v_d,
                interface_view.health_24v_d);

            Interface_DrawVoltage(
                48,
                "24V_E",
                interface_view.voltage_24v_e,
                interface_view.health_24v_e);

            Interface_DrawVoltage(
                61,
                "12V_F",
                interface_view.voltage_12v_f,
                interface_view.health_12v_f);

            break;


        case 5:

            Interface_DrawVoltage(
                22,
                "24V_D",
                interface_view.voltage_24v_d,
                interface_view.health_24v_d);

            Interface_DrawVoltage(
                35,
                "24V_E",
                interface_view.voltage_24v_e,
                interface_view.health_24v_e);

            Interface_DrawVoltage(
                48,
                "12V_F",
                interface_view.voltage_12v_f,
                interface_view.health_12v_f);

            temp = interface_view.pcb_temperature_x10;

            if (temp < 0)
            {
                int16_t absolute_temp = -temp;

                snprintf(
                    buffer,
                    sizeof(buffer),
                    "PCB: -%d.%d C",
                    absolute_temp / 10,
                    absolute_temp % 10);
            }
            else
            {
                snprintf(
                    buffer,
                    sizeof(buffer),
                    "PCB: %d.%d C",
                    temp / 10,
                    temp % 10);
            }

            u8g2_DrawStr(
                &sh1106,
                2,
                61,
                buffer);

            break;


        case 6:

            Interface_DrawVoltage(
                22,
                "24V_E",
                interface_view.voltage_24v_e,
                interface_view.health_24v_e);

            Interface_DrawVoltage(
                35,
                "12V_F",
                interface_view.voltage_12v_f,
                interface_view.health_12v_f);

            temp = interface_view.pcb_temperature_x10;

            if (temp < 0)
            {
                int16_t absolute_temp = -temp;

                snprintf(
                    buffer,
                    sizeof(buffer),
                    "PCB: -%d.%d C",
                    absolute_temp / 10,
                    absolute_temp % 10);
            }
            else
            {
                snprintf(
                    buffer,
                    sizeof(buffer),
                    "PCB: %d.%d C",
                    temp / 10,
                    temp % 10);
            }

            u8g2_DrawStr(
                &sh1106,
                2,
                48,
                buffer);

            u8g2_DrawStr(
                &sh1106,
                2,
                61,
                "BACK = MENU");

            break;

        default:
            break;
    }
}

static void Interface_DrawVoltage(
    uint8_t y,
    const char *name,
    uint16_t voltage,
    uint8_t healthy)
{
    char buffer[32];

    snprintf(
        buffer,
        sizeof(buffer),
        "%s:%u.%03uV",
        name,
        voltage / 1000U,
        voltage % 1000U);

    u8g2_DrawStr(
        &sh1106,
        2,
        y,
        buffer);

    if (healthy)
    {
        u8g2_DrawStr(
            &sh1106,
            104,
            y,
            "OK");
    }
    else
    {
        u8g2_DrawStr(
            &sh1106,
            100,
            y,
            "ERR");
    }
}

static void Interface_DisplayPWMStatus(void)
{
    SH1106_SetFont(u8g2_font_6x10_tf);

    u8g2_DrawStr(
        &sh1106,
        2,
        9,
        "PWM");

    u8g2_DrawHLine(
        &sh1106,
        0,
        12,
        128);

    Interface_DrawPWMLine(
        24,
        "WHITE",
        interface_view.pwm_values[MENU_PWM_WHITE],
        interface_view.pwm_selected == MENU_PWM_WHITE);

    Interface_DrawPWMLine(
        36,
        "RED",
        interface_view.pwm_values[MENU_PWM_RED],
        interface_view.pwm_selected == MENU_PWM_RED);

    Interface_DrawPWMLine(
        48,
        "GREEN",
        interface_view.pwm_values[MENU_PWM_GREEN],
        interface_view.pwm_selected == MENU_PWM_GREEN);

    Interface_DrawPWMLine(
        60,
        "BLUE",
        interface_view.pwm_values[MENU_PWM_BLUE],
        interface_view.pwm_selected == MENU_PWM_BLUE);
}

static void Interface_DrawPWMLine(
    uint8_t y,
    const char *name,
    uint8_t value,
    uint8_t selected)
{
    char buffer[32];

    snprintf(
        buffer,
        sizeof(buffer),
        "%s:%3u%%",
        name,
        value);

    if (selected)
    {
        u8g2_DrawStr(
            &sh1106,
            2,
            y,
            ">");
    }

    u8g2_DrawStr(
        &sh1106,
        10,
        y,
        buffer);
}

static void Interface_DisplayPWMEdit(void)
{
    char buffer[32];
    const char *name;

    SH1106_SetFont(u8g2_font_6x10_tf);

    switch (interface_view.pwm_selected)
    {
        case MENU_PWM_WHITE:
            name = "WHITE";
            break;

        case MENU_PWM_RED:
            name = "RED";
            break;

        case MENU_PWM_GREEN:
            name = "GREEN";
            break;

        case MENU_PWM_BLUE:
            name = "BLUE";
            break;

        default:
            name = "UNKNOWN";
            break;
    }

    u8g2_DrawStr(
        &sh1106,
        2,
        10,
        "PWM EDIT");

    u8g2_DrawHLine(
        &sh1106,
        0,
        13,
        128);

    snprintf(
        buffer,
        sizeof(buffer),
        "%s",
        name);

    u8g2_DrawStr(
        &sh1106,
        2,
        29,
        buffer);

    snprintf(
        buffer,
        sizeof(buffer),
        "%u%%",
        interface_view.pwm_edit_value);

    u8g2_DrawStr(
        &sh1106,
        48,
        47,
        buffer);

    u8g2_DrawStr(
        &sh1106,
        2,
        61,
        "UP/DN +/-1  L/R +/-10");
}

static void Interface_DisplaySettings(void)
{
    SH1106_SetFont(u8g2_font_6x10_tf);

    u8g2_DrawStr(
        &sh1106,
        2,
        10,
        "SETTINGS");

    u8g2_DrawHLine(
        &sh1106,
        0,
        13,
        128);

    u8g2_DrawStr(
        &sh1106,
        2,
        31,
        "Not implemented");

    u8g2_DrawStr(
        &sh1106,
        2,
        61,
        "BACK = MENU");
}
