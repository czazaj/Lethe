#include "User_interface.h"

#include "u8g2.h"
#include "Voltage_controller.h"
#include "ADC.h"
#include "LED_controller.h"
#include "Temperature_controller.h"
#include "Flash_Config.h"

#include <stdio.h>
#include <string.h>

extern TIM_HandleTypeDef htim1;

/* SH1106 object is created in SH1106.c */
extern u8g2_t sh1106;

/* ============================================================

* BUTTON DEFINITIONS
* ============================================================ */

#define UI_BUTTON_UP_PORT        GPIOE
#define UI_BUTTON_UP_PIN         GPIO_PIN_11

#define UI_BUTTON_RIGHT_PORT     GPIOE
#define UI_BUTTON_RIGHT_PIN      GPIO_PIN_12

#define UI_BUTTON_DOWN_PORT      GPIOE
#define UI_BUTTON_DOWN_PIN       GPIO_PIN_13

#define UI_BUTTON_LEFT_PORT      GPIOE
#define UI_BUTTON_LEFT_PIN       GPIO_PIN_10

#define UI_BUTTON_BACK_PORT      GPIOE
#define UI_BUTTON_BACK_PIN       GPIO_PIN_8

#define UI_BUTTON_CONFIRM_PORT   GPIOE
#define UI_BUTTON_CONFIRM_PIN    GPIO_PIN_9

/* ============================================================

* TIMING
* ============================================================ */

#define UI_UPDATE_PERIOD_MS       10U
#define UI_DISPLAY_UPDATE_MS      100U

/*

* Minimum time between accepted button presses.
*
* This prevents a button being accepted repeatedly because of
* mechanical bouncing or because the button is held down.
  */
  #define UI_BUTTON_COOLDOWN_MS     150U

/* ============================================================

* ADC / VOLTAGE CONVERSION
* ============================================================ */

#define UI_ADC_VREF_MV              3320U
#define UI_ADC_MAX_VALUE            4095U

#define UI_3V3_NOMINAL_MV           3300U
#define UI_3V3_ADC_NOMINAL_MV       1650U

#define UI_5V_NOMINAL_MV             5000U
#define UI_5V_ADC_NOMINAL_MV         2520U

#define UI_24V_NOMINAL_MV           24000U
#define UI_24V_ADC_NOMINAL_MV        2182U

#define UI_12V_TOP_RESISTOR_K         100U
#define UI_12V_BOTTOM_RESISTOR_K       15U

/* ============================================================

* PCB STATUS MENU
*
* 0 - 3V3
* 1 - 5V
* 2 - 24V
* 3 - 24V_B
* 4 - 24V_C
* 5 - 24V_D
* 6 - PCB temperature
*
* Four entries are displayed at once.
* ============================================================ */

#define UI_PCB_STATUS_ITEM_COUNT     7U
#define UI_PCB_STATUS_VISIBLE_ITEMS  4U

/* ============================================================

* PWM MENU
* ============================================================ */

#define UI_PWM_CHANNEL_COUNT         4U

typedef enum
{
UI_PWM_WHITE = 0,
UI_PWM_RED,
UI_PWM_GREEN,
UI_PWM_BLUE

} UI_PWM_Channel_t;

/* ============================================================

* UI SCREENS
* ============================================================ */

typedef enum
{
UI_SCREEN_MAIN_MENU = 0,
UI_SCREEN_PCB_STATUS,
UI_SCREEN_PWM_STATUS,
UI_SCREEN_PWM_EDIT,
UI_SCREEN_SETTINGS

} UI_Screen_t;

/* ============================================================

* BUTTONS
* ============================================================ */

typedef enum
{
UI_BUTTON_NONE = 0,
UI_BUTTON_UP,
UI_BUTTON_RIGHT,
UI_BUTTON_DOWN,
UI_BUTTON_LEFT,
UI_BUTTON_BACK,
UI_BUTTON_CONFIRM

} UI_Button_t;

/* ============================================================

* UI STATE
* ============================================================ */

static UI_Screen_t ui_screen = UI_SCREEN_MAIN_MENU;

static uint8_t ui_main_menu_selection = 0;

static uint8_t ui_pwm_selected = UI_PWM_WHITE;

/*

* IMPORTANT:
*
* This is only the temporary value being edited.
*
* It is NOT written to the PWM hardware until CONFIRM is
* pressed.
  */
  static uint8_t ui_pwm_edit_value = 0;

/*

* First visible item on the PCB STATUS page.
  */
  static uint8_t ui_pcb_status_scroll = 0;

static uint32_t ui_last_update_time = 0;
static uint32_t ui_last_display_update = 0;

/*

* Time at which the last button was accepted.
  */
  static uint32_t ui_last_button_time = 0;

/*

* Configuration loaded from internal Flash.
*
* This structure contains the persistent PWM settings.
  */
  static FlashConfig_t ui_config;

/* ============================================================

* INTERNAL FUNCTION PROTOTYPES
* ============================================================ */

static UI_Button_t UI_ReadButton(void);

static void UI_Display_Update(void);
static void UI_Display_MainMenu(void);
static void UI_Display_PCBStatus(void);
static void UI_Display_PWMStatus(void);
static void UI_Display_PWMEdit(void);
static void UI_Display_Settings(void);

static void UI_Update_RGBStatus(void);

static uint8_t UI_PWM_Get(uint8_t channel);

static void UI_PWM_Set(uint8_t channel,
uint8_t value);

static const char *UI_PWM_GetName(uint8_t channel);

/* Voltage conversion functions */

static uint16_t UI_ADC_RawToMilliVolts(uint16_t adc_raw);
static uint16_t UI_ADC_To_3V3(uint16_t adc_raw);
static uint16_t UI_ADC_To_5V(uint16_t adc_raw);
static uint16_t UI_ADC_To_24V(uint16_t adc_raw);

/* Flash configuration functions */

static void UI_LoadPWMConfig(void);
static void UI_SavePWMConfig(void);

/* ============================================================

* ADC RAW -> MILLIVOLTS
* ============================================================ */

static uint16_t UI_ADC_RawToMilliVolts(uint16_t adc_raw)
{
uint32_t voltage_mV;


if (adc_raw > UI_ADC_MAX_VALUE)
{
    adc_raw = UI_ADC_MAX_VALUE;
}

voltage_mV =
    ((uint32_t)adc_raw * UI_ADC_VREF_MV)
    / UI_ADC_MAX_VALUE;

return (uint16_t)voltage_mV;

}

/* ============================================================

* 3.3 V
*
* The 3V3 monitor now uses a 50/50 voltage divider.
*
* 3.3 V rail -> approximately 1.65 V at ADC.
* ============================================================ */

static uint16_t UI_ADC_To_3V3(uint16_t adc_raw)
{
uint32_t adc_mV;
uint32_t voltage_mV;

adc_mV = UI_ADC_RawToMilliVolts(adc_raw);

voltage_mV =
    (adc_mV * UI_3V3_NOMINAL_MV)
    / UI_3V3_ADC_NOMINAL_MV;

return (uint16_t)voltage_mV;


}

/* ============================================================

* 5 V
* ============================================================ */

static uint16_t UI_ADC_To_5V(uint16_t adc_raw)
{
uint32_t adc_mV;
uint32_t voltage_mV;


adc_mV = UI_ADC_RawToMilliVolts(adc_raw);

voltage_mV =
    (adc_mV * UI_5V_NOMINAL_MV)
    / UI_5V_ADC_NOMINAL_MV;

return (uint16_t)voltage_mV;


}

/* ============================================================

* 24 V
* ============================================================ */

static uint16_t UI_ADC_To_24V(uint16_t adc_raw)
{
uint32_t adc_mV;
uint32_t voltage_mV;


adc_mV = UI_ADC_RawToMilliVolts(adc_raw);

voltage_mV =
    (adc_mV * UI_24V_NOMINAL_MV)
    / UI_24V_ADC_NOMINAL_MV;

return (uint16_t)voltage_mV;


}

/* ============================================================

* BUTTON READING
* ============================================================ */

static UI_Button_t UI_ReadButton(void)
{
/*
* Only return one button.
*
* Priority:
* UP -> RIGHT -> DOWN -> LEFT -> BACK -> CONFIRM
*/

if (HAL_GPIO_ReadPin(UI_BUTTON_UP_PORT,
                     UI_BUTTON_UP_PIN) == GPIO_PIN_RESET)
{
    return UI_BUTTON_UP;
}

if (HAL_GPIO_ReadPin(UI_BUTTON_RIGHT_PORT,
                     UI_BUTTON_RIGHT_PIN) == GPIO_PIN_RESET)
{
    return UI_BUTTON_RIGHT;
}

if (HAL_GPIO_ReadPin(UI_BUTTON_DOWN_PORT,
                     UI_BUTTON_DOWN_PIN) == GPIO_PIN_RESET)
{
    return UI_BUTTON_DOWN;
}

if (HAL_GPIO_ReadPin(UI_BUTTON_LEFT_PORT,
                     UI_BUTTON_LEFT_PIN) == GPIO_PIN_RESET)
{
    return UI_BUTTON_LEFT;
}

if (HAL_GPIO_ReadPin(UI_BUTTON_BACK_PORT,
                     UI_BUTTON_BACK_PIN) == GPIO_PIN_RESET)
{
    return UI_BUTTON_BACK;
}

if (HAL_GPIO_ReadPin(UI_BUTTON_CONFIRM_PORT,
                     UI_BUTTON_CONFIRM_PIN) == GPIO_PIN_RESET)
{
    return UI_BUTTON_CONFIRM;
}

return UI_BUTTON_NONE;


}

/* ============================================================

* PWM NAME
* ============================================================ */

static const char *UI_PWM_GetName(uint8_t channel)
{
switch (channel)
{
case UI_PWM_WHITE:
return "WHITE";


    case UI_PWM_RED:
        return "RED";

    case UI_PWM_GREEN:
        return "GREEN";

    case UI_PWM_BLUE:
        return "BLUE";

    default:
        return "UNKNOWN";
}


}

/* ============================================================

* PWM GET
* ============================================================ */

static uint8_t UI_PWM_Get(uint8_t channel)
{
switch (channel)
{
case UI_PWM_WHITE:
return LED_GetIntensity(LED_WHITE);


    case UI_PWM_RED:
        return LED_GetIntensity(LED_RED);

    case UI_PWM_GREEN:
        return LED_GetIntensity(LED_GREEN);

    case UI_PWM_BLUE:
        return LED_GetIntensity(LED_BLUE);

    default:
        return 0;
}


}

/* ============================================================

* PWM SET
* ============================================================ */

static void UI_PWM_Set(uint8_t channel,
uint8_t value)
{
if (value > 100U)
{
value = 100U;
}


switch (channel)
{
    case UI_PWM_WHITE:

        LED_Set(LED_WHITE,
                value,
                0,
                0);

        break;

    case UI_PWM_RED:

        LED_Set(LED_RED,
                value,
                0,
                0);

        break;

    case UI_PWM_GREEN:

        LED_Set(LED_GREEN,
                value,
                0,
                0);

        break;

    case UI_PWM_BLUE:

        LED_Set(LED_BLUE,
                value,
                0,
                0);

        break;

    default:
        break;
}


}

/* ============================================================

* LOAD PWM CONFIGURATION FROM FLASH
* ============================================================ */

static void UI_LoadPWMConfig(void)
{
    Flash_Config_Load(&ui_config);

    UI_PWM_Set(UI_PWM_WHITE, ui_config.pwm_white);
    UI_PWM_Set(UI_PWM_RED,   ui_config.pwm_red);
    UI_PWM_Set(UI_PWM_GREEN, ui_config.pwm_green);
    UI_PWM_Set(UI_PWM_BLUE,  ui_config.pwm_blue);
}

/* ============================================================

* SAVE PWM CONFIGURATION TO FLASH
* ============================================================ */

static void UI_SavePWMConfig(void)
{
    ui_config.pwm_white = UI_PWM_Get(UI_PWM_WHITE);
    ui_config.pwm_red   = UI_PWM_Get(UI_PWM_RED);
    ui_config.pwm_green = UI_PWM_Get(UI_PWM_GREEN);
    ui_config.pwm_blue  = UI_PWM_Get(UI_PWM_BLUE);

    (void)Flash_Config_Save(&ui_config);
}

/* ============================================================

* STATUS RGB LED
* ============================================================ */

static void UI_RGB_SetColor(uint8_t red,
uint8_t green,
uint8_t blue)
{
uint32_t period;


period =
    __HAL_TIM_GET_AUTORELOAD(&htim1) + 1U;

__HAL_TIM_SET_COMPARE(&htim1,
                      TIM_CHANNEL_3,
                      ((uint32_t)red * period) / 100U);

__HAL_TIM_SET_COMPARE(&htim1,
                      TIM_CHANNEL_2,
                      ((uint32_t)green * period) / 100U);

__HAL_TIM_SET_COMPARE(&htim1,
                      TIM_CHANNEL_1,
                      ((uint32_t)blue * period) / 100U);


}

/* ============================================================

* STATUS RGB UPDATE
* ============================================================ */

static void UI_Update_RGBStatus(void)
{
if (Voltage_Controller_HasFault())
{
/* RED = fault */
UI_RGB_SetColor(100, 0, 0);
}
else if (Voltage_Controller_IsStarting())
{
/* BLUE = starting */
UI_RGB_SetColor(0, 0, 100);
}
else
{
/* GREEN = healthy */
UI_RGB_SetColor(0, 100, 0);
}
}

/* ============================================================

* DISPLAY: MAIN MENU
* ============================================================ */

static void UI_Display_MainMenu(void)
{
u8g2_ClearBuffer(&sh1106);


u8g2_SetFont(&sh1106,
             u8g2_font_6x12_tf);

u8g2_DrawStr(&sh1106,
             2,
             12,
             "LETHE");

u8g2_DrawStr(&sh1106,
             2,
             28,
             "PCB STATUS");

u8g2_DrawStr(&sh1106,
             2,
             42,
             "PWM");

u8g2_DrawStr(&sh1106,
             2,
             56,
             "SETTINGS");

switch (ui_main_menu_selection)
{
    case 0:

        u8g2_DrawStr(&sh1106,
                     115,
                     28,
                     "<");

        break;

    case 1:

        u8g2_DrawStr(&sh1106,
                     115,
                     42,
                     "<");

        break;

    case 2:

        u8g2_DrawStr(&sh1106,
                     115,
                     56,
                     "<");

        break;

    default:
        break;
}

u8g2_SendBuffer(&sh1106);


}

/* ============================================================

* DISPLAY: PCB STATUS
* ============================================================ */

static void UI_Display_PCBStatus(void)
{
char buffer[32];

uint16_t voltage_3v3;
uint16_t voltage_5v;

uint16_t voltage_24v;
uint16_t voltage_24v_b;
uint16_t voltage_24v_c;
uint16_t voltage_24v_d;

int16_t pcb_temperature;


voltage_3v3 =
    UI_ADC_To_3V3(
        ADC_Controller_GetValue(ADC_CH_3V3));

voltage_5v =
    UI_ADC_To_5V(
        ADC_Controller_GetValue(ADC_CH_5V));

voltage_24v =
    UI_ADC_To_24V(
        ADC_Controller_GetValue(ADC_CH_24V));

voltage_24v_b =
    UI_ADC_To_24V(
        ADC_Controller_GetValue(ADC_CH_24V_B));

voltage_24v_c =
    UI_ADC_To_24V(
        ADC_Controller_GetValue(ADC_CH_24V_C));

voltage_24v_d =
    UI_ADC_To_24V(
        ADC_Controller_GetValue(ADC_CH_24V_D));

pcb_temperature =
    Temperature_Controller_GetPCBTemperature();


u8g2_ClearBuffer(&sh1106);

u8g2_SetFont(&sh1106,
             u8g2_font_6x12_tf);

u8g2_DrawStr(&sh1106,
             2,
             10,
             "PCB STATUS");


for (uint8_t row = 0;
     row < UI_PCB_STATUS_VISIBLE_ITEMS;
     row++)
{
    uint8_t item =
        ui_pcb_status_scroll + row;

    uint8_t y =
        22U + (row * 12U);


    switch (item)
    {
        case 0:

            snprintf(buffer,
                     sizeof(buffer),
                     "3V3: %u mV",
                     voltage_3v3);

            u8g2_DrawStr(&sh1106,
                         2,
                         y,
                         buffer);

            break;


        case 1:

            snprintf(buffer,
                     sizeof(buffer),
                     "5V : %u mV",
                     voltage_5v);

            u8g2_DrawStr(&sh1106,
                         2,
                         y,
                         buffer);

            break;


        case 2:

            snprintf(buffer,
                     sizeof(buffer),
                     "24V: %u mV",
                     voltage_24v);

            u8g2_DrawStr(&sh1106,
                         2,
                         y,
                         buffer);

            break;


        case 3:

            snprintf(buffer,
                     sizeof(buffer),
                     "24V_B: %u mV",
                     voltage_24v_b);

            u8g2_DrawStr(&sh1106,
                         2,
                         y,
                         buffer);

            break;


        case 4:

            snprintf(buffer,
                     sizeof(buffer),
                     "24V_C: %u mV",
                     voltage_24v_c);

            u8g2_DrawStr(&sh1106,
                         2,
                         y,
                         buffer);

            break;


        case 5:

            snprintf(buffer,
                     sizeof(buffer),
                     "24V_D: %u mV",
                     voltage_24v_d);

            u8g2_DrawStr(&sh1106,
                         2,
                         y,
                         buffer);

            break;


        case 6:

            if (pcb_temperature < 0)
            {
                snprintf(buffer,
                         sizeof(buffer),
                         "PCB: -%d.%d C",
                         (-pcb_temperature) / 10,
                         (-pcb_temperature) % 10);
            }
            else
            {
                snprintf(buffer,
                         sizeof(buffer),
                         "PCB: %d.%d C",
                         pcb_temperature / 10,
                         pcb_temperature % 10);
            }

            u8g2_DrawStr(&sh1106,
                         2,
                         y,
                         buffer);

            break;


        default:
            break;
    }
}


/*
 * Scroll indicators.
 */

if (ui_pcb_status_scroll > 0U)
{
    u8g2_DrawStr(&sh1106,
                 122,
                 22,
                 "^");
}

if (ui_pcb_status_scroll <
    (UI_PCB_STATUS_ITEM_COUNT -
     UI_PCB_STATUS_VISIBLE_ITEMS))
{
    u8g2_DrawStr(&sh1106,
                 122,
                 58,
                 "v");
}


u8g2_SendBuffer(&sh1106);

}

/* ============================================================

* DISPLAY: PWM STATUS
* ============================================================ */

static void UI_Display_PWMStatus(void)
{
char buffer[32];


u8g2_ClearBuffer(&sh1106);

u8g2_SetFont(&sh1106,
             u8g2_font_6x12_tf);

u8g2_DrawStr(&sh1106,
             2,
             10,
             "LAMP PWM");


snprintf(buffer,
         sizeof(buffer),
         "%c WHITE: %u%%",
         (ui_pwm_selected == UI_PWM_WHITE) ? '>' : ' ',
         UI_PWM_Get(UI_PWM_WHITE));

u8g2_DrawStr(&sh1106,
             2,
             22,
             buffer);


snprintf(buffer,
         sizeof(buffer),
         "%c RED:   %u%%",
         (ui_pwm_selected == UI_PWM_RED) ? '>' : ' ',
         UI_PWM_Get(UI_PWM_RED));

u8g2_DrawStr(&sh1106,
             2,
             34,
             buffer);


snprintf(buffer,
         sizeof(buffer),
         "%c GREEN: %u%%",
         (ui_pwm_selected == UI_PWM_GREEN) ? '>' : ' ',
         UI_PWM_Get(UI_PWM_GREEN));

u8g2_DrawStr(&sh1106,
             2,
             46,
             buffer);


snprintf(buffer,
         sizeof(buffer),
         "%c BLUE:  %u%%",
         (ui_pwm_selected == UI_PWM_BLUE) ? '>' : ' ',
         UI_PWM_Get(UI_PWM_BLUE));

u8g2_DrawStr(&sh1106,
             2,
             58,
             buffer);


u8g2_SendBuffer(&sh1106);

}

/* ============================================================

* DISPLAY: PWM EDIT
* ============================================================ */

static void UI_Display_PWMEdit(void)
{
char buffer[32];


u8g2_ClearBuffer(&sh1106);

u8g2_SetFont(&sh1106,
             u8g2_font_6x12_tf);

u8g2_DrawStr(&sh1106,
             2,
             12,
             UI_PWM_GetName(ui_pwm_selected));


/*
 * ui_pwm_edit_value is ONLY a temporary value.
 *
 * The actual LED PWM hardware is NOT modified here.
 */

snprintf(buffer,
         sizeof(buffer),
         "%u%%",
         ui_pwm_edit_value);


u8g2_SetFont(&sh1106,
             u8g2_font_10x20_tf);

u8g2_DrawStr(&sh1106,
             45,
             36,
             buffer);


u8g2_SetFont(&sh1106,
             u8g2_font_5x8_tf);

u8g2_DrawStr(&sh1106,
             2,
             48,
             "UP/DN: +/-1");

u8g2_DrawStr(&sh1106,
             2,
             57,
             "L/R: +/-10");

u8g2_DrawStr(&sh1106,
             75,
             57,
             "OK=SET");


u8g2_SendBuffer(&sh1106);


}

/* ============================================================

* DISPLAY: SETTINGS
* ============================================================ */

static void UI_Display_Settings(void)
{
u8g2_ClearBuffer(&sh1106);


u8g2_SetFont(&sh1106,
             u8g2_font_6x12_tf);

u8g2_DrawStr(&sh1106,
             2,
             12,
             "SETTINGS");

u8g2_DrawStr(&sh1106,
             2,
             28,
             "No settings");

u8g2_DrawStr(&sh1106,
             2,
             44,
             "available");


u8g2_SendBuffer(&sh1106);


}

/* ============================================================

* DISPLAY UPDATE
* ============================================================ */

static void UI_Display_Update(void)
{
switch (ui_screen)
{
case UI_SCREEN_MAIN_MENU:


        UI_Display_MainMenu();

        break;


    case UI_SCREEN_PCB_STATUS:

        UI_Display_PCBStatus();

        break;


    case UI_SCREEN_PWM_STATUS:

        UI_Display_PWMStatus();

        break;


    case UI_SCREEN_PWM_EDIT:

        UI_Display_PWMEdit();

        break;


    case UI_SCREEN_SETTINGS:

        UI_Display_Settings();

        break;


    default:

        ui_screen = UI_SCREEN_MAIN_MENU;

        UI_Display_MainMenu();

        break;
}


}

/* ============================================================

* UI INIT
* ============================================================ */

void UI_Init(void)
{
ui_screen = UI_SCREEN_MAIN_MENU;


ui_main_menu_selection = 0;

ui_pwm_selected = UI_PWM_WHITE;

ui_pwm_edit_value = 0;

ui_pcb_status_scroll = 0;

ui_last_update_time = HAL_GetTick();

ui_last_display_update = HAL_GetTick();

ui_last_button_time = HAL_GetTick();


/*
 * Load persistent PWM settings from Flash and apply them
 * to the LED PWM hardware.
 *
 * This must happen after the LED timers/PWM have been
 * initialized.
 */
UI_LoadPWMConfig();


/*
 * PCB is starting -> BLUE.
 */
UI_RGB_SetColor(0, 0, 100);


UI_Display_Update();


}

/* ============================================================

* UI UPDATE
* ============================================================ */

void UI_Update(void)
{
uint32_t now;
UI_Button_t button;


now = HAL_GetTick();


/* ========================================================
 * UI UPDATE RATE
 * ======================================================== */

if ((now - ui_last_update_time) <
    UI_UPDATE_PERIOD_MS)
{
    return;
}

ui_last_update_time = now;


/* ========================================================
 * RGB STATUS
 * ======================================================== */

UI_Update_RGBStatus();


/* ========================================================
 * BUTTON COOLDOWN
 * ======================================================== */

if ((now - ui_last_button_time) <
    UI_BUTTON_COOLDOWN_MS)
{
    button = UI_BUTTON_NONE;
}
else
{
    button = UI_ReadButton();

    if (button != UI_BUTTON_NONE)
    {
        ui_last_button_time = now;
    }
}


/* ========================================================
 * BUTTON PROCESSING
 * ======================================================== */

if (button != UI_BUTTON_NONE)
{
    switch (ui_screen)
    {
        /* =================================================
         * MAIN MENU
         * ================================================= */

        case UI_SCREEN_MAIN_MENU:

            if (button == UI_BUTTON_UP)
            {
                if (ui_main_menu_selection > 0U)
                {
                    ui_main_menu_selection--;
                }
            }

            else if (button == UI_BUTTON_DOWN)
            {
                if (ui_main_menu_selection < 2U)
                {
                    ui_main_menu_selection++;
                }
            }

            else if ((button == UI_BUTTON_RIGHT) ||
                     (button == UI_BUTTON_CONFIRM))
            {
                switch (ui_main_menu_selection)
                {
                    case 0:

                        ui_pcb_status_scroll = 0;

                        ui_screen =
                            UI_SCREEN_PCB_STATUS;

                        break;


                    case 1:

                        ui_screen =
                            UI_SCREEN_PWM_STATUS;

                        break;


                    case 2:

                        ui_screen =
                            UI_SCREEN_SETTINGS;

                        break;


                    default:
                        break;
                }
            }

            break;


        /* =================================================
         * PCB STATUS
         * ================================================= */

        case UI_SCREEN_PCB_STATUS:

            if (button == UI_BUTTON_UP)
            {
                if (ui_pcb_status_scroll > 0U)
                {
                    ui_pcb_status_scroll--;
                }
            }

            else if (button == UI_BUTTON_DOWN)
            {
                if (ui_pcb_status_scroll <
                    (UI_PCB_STATUS_ITEM_COUNT -
                     UI_PCB_STATUS_VISIBLE_ITEMS))
                {
                    ui_pcb_status_scroll++;
                }
            }

            else if ((button == UI_BUTTON_BACK) ||
                     (button == UI_BUTTON_LEFT))
            {
                ui_screen =
                    UI_SCREEN_MAIN_MENU;
            }

            break;


        /* =================================================
         * PWM STATUS
         * ================================================= */

        case UI_SCREEN_PWM_STATUS:

            if (button == UI_BUTTON_UP)
            {
                if (ui_pwm_selected > UI_PWM_WHITE)
                {
                    ui_pwm_selected--;
                }
            }

            else if (button == UI_BUTTON_DOWN)
            {
                if (ui_pwm_selected <
                    (UI_PWM_CHANNEL_COUNT - 1U))
                {
                    ui_pwm_selected++;
                }
            }

            else if ((button == UI_BUTTON_CONFIRM) ||
                     (button == UI_BUTTON_RIGHT))
            {
                /*
                 * Copy the CURRENT hardware PWM value into
                 * the temporary editing variable.
                 *
                 * Nothing is changed in the hardware.
                 */
                ui_pwm_edit_value =
                    UI_PWM_Get(ui_pwm_selected);

                ui_screen =
                    UI_SCREEN_PWM_EDIT;
            }

            else if (button == UI_BUTTON_BACK)
            {
                ui_screen =
                    UI_SCREEN_MAIN_MENU;
            }

            break;


        /* =================================================
         * PWM EDIT
         * ================================================= */

        case UI_SCREEN_PWM_EDIT:

            /*
             * BACK:
             *
             * Throw away the temporary value.
             *
             * The actual PWM hardware remains unchanged.
             */

            if (button == UI_BUTTON_BACK)
            {
                ui_screen =
                    UI_SCREEN_PWM_STATUS;
            }


            /*
             * UP:
             *
             * Only modify the temporary variable.
             */

            else if (button == UI_BUTTON_UP)
            {
                if (ui_pwm_edit_value < 100U)
                {
                    ui_pwm_edit_value++;
                }
            }


            /*
             * DOWN:
             *
             * Only modify the temporary variable.
             */

            else if (button == UI_BUTTON_DOWN)
            {
                if (ui_pwm_edit_value > 0U)
                {
                    ui_pwm_edit_value--;
                }
            }


            /*
             * RIGHT:
             *
             * Only modify the temporary variable.
             */

            else if (button == UI_BUTTON_RIGHT)
            {
                if (ui_pwm_edit_value <= 90U)
                {
                    ui_pwm_edit_value += 10U;
                }
                else
                {
                    ui_pwm_edit_value = 100U;
                }
            }


            /*
             * LEFT:
             *
             * Only modify the temporary variable.
             */

            else if (button == UI_BUTTON_LEFT)
            {
                if (ui_pwm_edit_value >= 10U)
                {
                    ui_pwm_edit_value -= 10U;
                }
                else
                {
                    ui_pwm_edit_value = 0U;
                }
            }


            /*
             * CONFIRM:
             *
             * THIS is the ONLY place where the PWM hardware
             * and Flash configuration are changed.
             */

            else if (button == UI_BUTTON_CONFIRM)
            {
                /*
                 * First apply the new PWM value to hardware.
                 */
                UI_PWM_Set(ui_pwm_selected,
                           ui_pwm_edit_value);


                /*
                 * Then save the complete configuration to
                 * internal Flash.
                 */
                UI_SavePWMConfig();


                /*
                 * Return to the PWM status screen.
                 */
                ui_screen =
                    UI_SCREEN_PWM_STATUS;
            }

            break;


        /* =================================================
         * SETTINGS
         * ================================================= */

        case UI_SCREEN_SETTINGS:

            if (button == UI_BUTTON_BACK)
            {
                ui_screen =
                    UI_SCREEN_MAIN_MENU;
            }

            break;


        /* =================================================
         * DEFAULT
         * ================================================= */

        default:

            ui_screen =
                UI_SCREEN_MAIN_MENU;

            break;
    }
}


/* ========================================================
 * DISPLAY REFRESH
 * ======================================================== */

if ((now - ui_last_display_update) >=
    UI_DISPLAY_UPDATE_MS)
{
    ui_last_display_update = now;

    UI_Display_Update();
}

}
