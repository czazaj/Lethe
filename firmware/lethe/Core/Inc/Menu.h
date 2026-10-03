#ifndef MENU_H
#define MENU_H

#include "main.h"
#include <stdint.h>

/* ========================================================================= */
/* Compatibility UI definitions                                              */
/* ========================================================================= */

typedef enum
{
    MENU_BUTTON_NONE = 0,
    MENU_BUTTON_UP,
    MENU_BUTTON_DOWN,
    MENU_BUTTON_LEFT,
    MENU_BUTTON_RIGHT,
    MENU_BUTTON_BACK,
    MENU_BUTTON_CONFIRM

} Menu_Button_t;

/* ========================================================================= */

typedef enum
{
    MENU_SCREEN_MAIN = 0,
    MENU_SCREEN_PCB_STATUS,
    MENU_SCREEN_PWM_STATUS,
    MENU_SCREEN_PWM_EDIT,
    MENU_SCREEN_SETTINGS

} Menu_Screen_t;

/* ========================================================================= */

typedef enum
{
    MENU_MAIN_PCB_STATUS = 0,
    MENU_MAIN_PWM,
    MENU_MAIN_SETTINGS,
    MENU_MAIN_ITEM_COUNT

} Menu_MainItem_t;

/* ========================================================================= */

typedef enum
{
    MENU_PWM_WHITE = 0,
    MENU_PWM_RED,
    MENU_PWM_GREEN,
    MENU_PWM_BLUE,
    MENU_PWM_CHANNEL_COUNT

} Menu_PWMChannel_t;

/* ========================================================================= */
/* Compatibility view                                                        */
/* ========================================================================= */

#define MENU_PCB_STATUS_ITEM_COUNT       8U
#define MENU_PCB_STATUS_VISIBLE_ITEMS    4U

typedef struct
{
    Menu_Screen_t screen;

    uint8_t main_selection;
    uint8_t pcb_scroll;

    uint16_t voltage_3v3;
    uint16_t voltage_5v;
    uint16_t voltage_24v;
    uint16_t voltage_24v_b;
    uint16_t voltage_24v_c;
    uint16_t voltage_24v_d;
    uint16_t voltage_24v_e;
    uint16_t voltage_12v_f;

    uint8_t health_3v3;
    uint8_t health_5v;
    uint8_t health_24v;
    uint8_t health_24v_b;
    uint8_t health_24v_c;
    uint8_t health_24v_d;
    uint8_t health_24v_e;
    uint8_t health_12v_f;

    int16_t pcb_temperature_x10;

    uint8_t pwm_selected;

    uint8_t pwm_values[
        MENU_PWM_CHANNEL_COUNT
    ];

    uint8_t pwm_edit_value;

} Menu_View_t;

/* ========================================================================= */
/* API                                                                       */
/* ========================================================================= */

void Menu_Init(void);

void Menu_Update(void);

void Menu_HandleButton(
    Menu_Button_t button
);

void Menu_GetView(
    Menu_View_t *view
);

#endif /* MENU_H */
