#include "Interface.h"
#include "Debug.h"
#include "main.h"

#include "stm32f4xx_hal.h"

extern TIM_HandleTypeDef htim1;

#define INTERFACE_RGB_TIMER_PERIOD  1999U

/*
 * Set to 1U if the RGB LED hardware is active-low.
 * Leave at 0U for active-high hardware.
 */
#define INTERFACE_RGB_ACTIVE_LOW    0U

static uint8_t interface_initialized = 0U;

static uint16_t rgb_red   = 0U;
static uint16_t rgb_green = 0U;
static uint16_t rgb_blue  = 0U;

static void Interface_RGB_Write(uint16_t red,
                                uint16_t green,
                                uint16_t blue)
{
#if INTERFACE_RGB_ACTIVE_LOW
    red   = INTERFACE_RGB_TIMER_PERIOD - red;
    green = INTERFACE_RGB_TIMER_PERIOD - green;
    blue  = INTERFACE_RGB_TIMER_PERIOD - blue;
#endif

    /* PA10 = TIM1_CH3 = Red */
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_3, red);

    /* PA9 = TIM1_CH2 = Green */
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_2, green);

    /* PA8 = TIM1_CH1 = Blue */
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, blue);
}

void Interface_Init(void)
{
    if (HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1) != HAL_OK)
    {
        Debug_Printf("[Interface] ERROR starting TIM1 CH1\r\n");
        return;
    }

    if (HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_2) != HAL_OK)
    {
        Debug_Printf("[Interface] ERROR starting TIM1 CH2\r\n");
        return;
    }

    if (HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_3) != HAL_OK)
    {
        Debug_Printf("[Interface] ERROR starting TIM1 CH3\r\n");
        return;
    }

    rgb_red = 0U;
    rgb_green = 0U;
    rgb_blue = 0U;

    Interface_RGB_Write(0U, 0U, 0U);

    interface_initialized = 1U;

    Debug_Printf("[Interface] RGB PWM initialized; range 0..%u\r\n",
                 (unsigned int)INTERFACE_RGB_TIMER_PERIOD);
}

void Interface_SetRGB(uint16_t red,
                      uint16_t green,
                      uint16_t blue)
{
    if (interface_initialized == 0U)
    {
        Debug_Printf("[Interface] ERROR: RGB set before initialization\r\n");
        return;
    }

    if ((red > INTERFACE_RGB_TIMER_PERIOD) ||
        (green > INTERFACE_RGB_TIMER_PERIOD) ||
        (blue > INTERFACE_RGB_TIMER_PERIOD))
    {
        Debug_Printf("[Interface] ERROR: RGB PWM outside 0..1999\r\n");
        return;
    }

    rgb_red = red;
    rgb_green = green;
    rgb_blue = blue;

    Interface_RGB_Write(red, green, blue);

    Debug_Printf("[Interface] RGB PWM changed: R=%u G=%u B=%u\r\n",
                 (unsigned int)red,
                 (unsigned int)green,
                 (unsigned int)blue);
}

uint16_t Interface_GetRed(void)
{
    return rgb_red;
}

uint16_t Interface_GetGreen(void)
{
    return rgb_green;
}

uint16_t Interface_GetBlue(void)
{
    return rgb_blue;
}

void Interface_Update(void)
{
    /*
     * The local UI is disabled.
     * RGB values are applied immediately by Interface_SetRGB().
     */
}
