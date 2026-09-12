#include "Menu.h"

#include "LED_Controller.h"
#include "Voltage_Controller.h"
#include "Temperature_Controller.h"

#include <string.h>

static Menu_Screen_t menu_screen;

static uint8_t menu_main_selection;
static uint8_t menu_pcb_scroll;

static uint8_t menu_pwm_selected;
static uint8_t menu_pwm_values[MENU_PWM_CHANNEL_COUNT];
static uint8_t menu_pwm_edit_value;

static void Menu_UpdatePCBStatus(void);
static void Menu_UpdatePWMStatus(void);

static uint8_t Menu_GetPWMValue(uint8_t channel);
static void Menu_SetPWMValue(uint8_t channel, uint8_t value);

void Menu_Init(void)
{
    menu_screen = MENU_SCREEN_MAIN;

    menu_main_selection = MENU_MAIN_PCB_STATUS;

    menu_pcb_scroll = 0U;

    menu_pwm_selected = MENU_PWM_WHITE;

    menu_pwm_values[MENU_PWM_WHITE] = LED_GetIntensity(LED_WHITE);
    menu_pwm_values[MENU_PWM_RED]   = LED_GetIntensity(LED_RED);
    menu_pwm_values[MENU_PWM_GREEN] = LED_GetIntensity(LED_GREEN);
    menu_pwm_values[MENU_PWM_BLUE]  = LED_GetIntensity(LED_BLUE);

    menu_pwm_edit_value = menu_pwm_values[MENU_PWM_WHITE];
}

void Menu_Update(void)
{
    Menu_UpdatePCBStatus();
    Menu_UpdatePWMStatus();
}

static void Menu_UpdatePCBStatus(void)
{
    /*
     * The actual values are read when Menu_GetView() is called.
     * Nothing needs to be done here.
     */
}

static void Menu_UpdatePWMStatus(void)
{
    menu_pwm_values[MENU_PWM_WHITE] =
        LED_GetIntensity(LED_WHITE);

    menu_pwm_values[MENU_PWM_RED] =
        LED_GetIntensity(LED_RED);

    menu_pwm_values[MENU_PWM_GREEN] =
        LED_GetIntensity(LED_GREEN);

    menu_pwm_values[MENU_PWM_BLUE] =
        LED_GetIntensity(LED_BLUE);
}

void Menu_HandleButton(Menu_Button_t button)
{
    if (button == MENU_BUTTON_NONE)
    {
        return;
    }

    switch (menu_screen)
    {
        case MENU_SCREEN_MAIN:

            if (button == MENU_BUTTON_UP)
            {
                if (menu_main_selection == 0U)
                {
                    menu_main_selection =
                        MENU_MAIN_ITEM_COUNT - 1U;
                }
                else
                {
                    menu_main_selection--;
                }
            }
            else if (button == MENU_BUTTON_DOWN)
            {
                menu_main_selection++;

                if (menu_main_selection >= MENU_MAIN_ITEM_COUNT)
                {
                    menu_main_selection = 0U;
                }
            }
            else if (button == MENU_BUTTON_CONFIRM)
            {
                switch (menu_main_selection)
                {
                    case MENU_MAIN_PCB_STATUS:
                        menu_pcb_scroll = 0U;
                        menu_screen = MENU_SCREEN_PCB_STATUS;
                        break;

                    case MENU_MAIN_PWM:
                        menu_pwm_selected = MENU_PWM_WHITE;
                        menu_screen = MENU_SCREEN_PWM_STATUS;
                        break;

                    case MENU_MAIN_SETTINGS:
                        menu_screen = MENU_SCREEN_SETTINGS;
                        break;

                    default:
                        break;
                }
            }

            break;


        case MENU_SCREEN_PCB_STATUS:

            if (button == MENU_BUTTON_UP)
            {
                if (menu_pcb_scroll > 0U)
                {
                    menu_pcb_scroll--;
                }
            }
            else if (button == MENU_BUTTON_DOWN)
            {
                if (menu_pcb_scroll <
                    (MENU_PCB_STATUS_ITEM_COUNT -
                     MENU_PCB_STATUS_VISIBLE_ITEMS))
                {
                    menu_pcb_scroll++;
                }
            }
            else if (button == MENU_BUTTON_BACK)
            {
                menu_screen = MENU_SCREEN_MAIN;
            }

            break;


        case MENU_SCREEN_PWM_STATUS:

            if (button == MENU_BUTTON_UP)
            {
                if (menu_pwm_selected == 0U)
                {
                    menu_pwm_selected =
                        MENU_PWM_CHANNEL_COUNT - 1U;
                }
                else
                {
                    menu_pwm_selected--;
                }
            }
            else if (button == MENU_BUTTON_DOWN)
            {
                menu_pwm_selected++;

                if (menu_pwm_selected >= MENU_PWM_CHANNEL_COUNT)
                {
                    menu_pwm_selected = 0U;
                }
            }
            else if (button == MENU_BUTTON_CONFIRM)
            {
                menu_pwm_edit_value =
                    menu_pwm_values[menu_pwm_selected];

                menu_screen = MENU_SCREEN_PWM_EDIT;
            }
            else if (button == MENU_BUTTON_BACK)
            {
                menu_screen = MENU_SCREEN_MAIN;
            }

            break;


        case MENU_SCREEN_PWM_EDIT:

            if (button == MENU_BUTTON_UP)
            {
                if (menu_pwm_edit_value < 100U)
                {
                    menu_pwm_edit_value++;
                }
            }
            else if (button == MENU_BUTTON_DOWN)
            {
                if (menu_pwm_edit_value > 0U)
                {
                    menu_pwm_edit_value--;
                }
            }
            else if (button == MENU_BUTTON_RIGHT)
            {
                if (menu_pwm_edit_value <= 90U)
                {
                    menu_pwm_edit_value += 10U;
                }
                else
                {
                    menu_pwm_edit_value = 100U;
                }
            }
            else if (button == MENU_BUTTON_LEFT)
            {
                if (menu_pwm_edit_value >= 10U)
                {
                    menu_pwm_edit_value -= 10U;
                }
                else
                {
                    menu_pwm_edit_value = 0U;
                }
            }
            else if (button == MENU_BUTTON_CONFIRM)
            {
                Menu_SetPWMValue(
                    menu_pwm_selected,
                    menu_pwm_edit_value);

                menu_screen = MENU_SCREEN_PWM_STATUS;
            }
            else if (button == MENU_BUTTON_BACK)
            {
                menu_screen = MENU_SCREEN_PWM_STATUS;
            }

            break;


        case MENU_SCREEN_SETTINGS:

            if (button == MENU_BUTTON_BACK)
            {
                menu_screen = MENU_SCREEN_MAIN;
            }

            break;


        default:
            menu_screen = MENU_SCREEN_MAIN;
            break;
    }
}

static uint8_t Menu_GetPWMValue(uint8_t channel)
{
    if (channel >= MENU_PWM_CHANNEL_COUNT)
    {
        return 0U;
    }

    return menu_pwm_values[channel];
}

static void Menu_SetPWMValue(uint8_t channel, uint8_t value)
{
    if (channel >= MENU_PWM_CHANNEL_COUNT)
    {
        return;
    }

    if (value > 100U)
    {
        value = 100U;
    }

    menu_pwm_values[channel] = value;

    switch (channel)
    {
        case MENU_PWM_WHITE:
            LED_Set(LED_WHITE, value, 0U, 0U);
            break;

        case MENU_PWM_RED:
            LED_Set(LED_RED, value, 0U, 0U);
            break;

        case MENU_PWM_GREEN:
            LED_Set(LED_GREEN, value, 0U, 0U);
            break;

        case MENU_PWM_BLUE:
            LED_Set(LED_BLUE, value, 0U, 0U);
            break;

        default:
            break;
    }
}

void Menu_GetView(Menu_View_t *view)
{
    if (view == NULL)
    {
        return;
    }

    memset(view, 0, sizeof(Menu_View_t));

    view->screen = menu_screen;

    view->main_selection = menu_main_selection;

    view->pcb_scroll = menu_pcb_scroll;

    view->voltage_3v3 =
        Voltage_Controller_GetVoltage(VOLTAGE_RAIL_3V3);

    view->voltage_5v =
        Voltage_Controller_GetVoltage(VOLTAGE_RAIL_5V);

    view->voltage_24v =
        Voltage_Controller_GetVoltage(VOLTAGE_RAIL_24V_MAIN);

    view->voltage_24v_b =
        Voltage_Controller_GetVoltage(VOLTAGE_RAIL_24V_B);

    view->voltage_24v_c =
        Voltage_Controller_GetVoltage(VOLTAGE_RAIL_24V_C);

    view->voltage_24v_d =
        Voltage_Controller_GetVoltage(VOLTAGE_RAIL_24V_D);

    view->voltage_24v_e =
        Voltage_Controller_GetVoltage(VOLTAGE_RAIL_24V_E);

    view->voltage_12v_f =
        Voltage_Controller_GetVoltage(VOLTAGE_RAIL_12V_F);

    view->health_3v3 =
        Voltage_Controller_IsHealthy(VOLTAGE_RAIL_3V3);

    view->health_5v =
        Voltage_Controller_IsHealthy(VOLTAGE_RAIL_5V);

    view->health_24v =
        Voltage_Controller_IsHealthy(VOLTAGE_RAIL_24V_MAIN);

    view->health_24v_b =
        Voltage_Controller_IsHealthy(VOLTAGE_RAIL_24V_B);

    view->health_24v_c =
        Voltage_Controller_IsHealthy(VOLTAGE_RAIL_24V_C);

    view->health_24v_d =
        Voltage_Controller_IsHealthy(VOLTAGE_RAIL_24V_D);

    view->health_24v_e =
        Voltage_Controller_IsHealthy(VOLTAGE_RAIL_24V_E);

    view->health_12v_f =
        Voltage_Controller_IsHealthy(VOLTAGE_RAIL_12V_F);

    view->pcb_temperature_x10 =
        Temperature_Controller_GetPCBTemperature();

    view->pwm_selected =
        menu_pwm_selected;

    for (uint8_t i = 0U;
         i < MENU_PWM_CHANNEL_COUNT;
         i++)
    {
        view->pwm_values[i] =
            Menu_GetPWMValue(i);
    }

    view->pwm_edit_value =
        menu_pwm_edit_value;
}
