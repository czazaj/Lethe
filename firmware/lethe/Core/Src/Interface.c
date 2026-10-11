#include "Interface.h"
#include "stm32f4xx_hal.h"

/*
 * ============================================================================
 * TIM1
 * ============================================================================
 *
 * PA8  = TIM1_CH1 = Blue
 * PA9  = TIM1_CH2 = Green
 * PA10 = TIM1_CH3 = Red
 *
 * CubeMX:
 *     TIM1 Period = 1999
 *
 * Since the RGB LED is only controlled as ON/OFF, the compare value is:
 *
 *     0    = OFF
 *     1999 = FULL ON
 *
 * No brightness control is used.
 */

extern TIM_HandleTypeDef htim1;

#define INTERFACE_RGB_TIMER_PERIOD    1999U

/*
 * Set to 1 if the RGB hardware is active-low.
 *
 * Current hardware is assumed active-high:
 *
 *     0 = LED OFF
 *     1 = LED ON
 */
#define INTERFACE_RGB_ACTIVE_LOW      0U


/*
 * ============================================================================
 * Private state
 * ============================================================================
 */

static uint8_t interface_initialized = 0U;

static uint8_t rgb_red   = 0U;
static uint8_t rgb_green = 0U;
static uint8_t rgb_blue  = 0U;


/*
 * ============================================================================
 * Set physical RGB LED
 * ============================================================================
 *
 * red, green, blue:
 *
 *     0 = OFF
 *     1 = FULL ON
 *
 * Any value greater than 0 is treated as ON.
 */

static void Interface_RGB_Write(uint8_t red,
                                uint8_t green,
                                uint8_t blue)
{
    uint32_t red_compare;
    uint32_t green_compare;
    uint32_t blue_compare;

    /*
     * Convert logical ON/OFF state to timer compare value.
     */
#if INTERFACE_RGB_ACTIVE_LOW

    red_compare   = red   ? 0U : INTERFACE_RGB_TIMER_PERIOD;
    green_compare = green ? 0U : INTERFACE_RGB_TIMER_PERIOD;
    blue_compare  = blue  ? 0U : INTERFACE_RGB_TIMER_PERIOD;

#else

    red_compare   = red   ? INTERFACE_RGB_TIMER_PERIOD : 0U;
    green_compare = green ? INTERFACE_RGB_TIMER_PERIOD : 0U;
    blue_compare  = blue  ? INTERFACE_RGB_TIMER_PERIOD : 0U;

#endif

    /*
     * TIM1_CH3 = PA10 = RED
     */
    __HAL_TIM_SET_COMPARE(&htim1,
                          TIM_CHANNEL_3,
                          red_compare);

    /*
     * TIM1_CH2 = PA9 = GREEN
     */
    __HAL_TIM_SET_COMPARE(&htim1,
                          TIM_CHANNEL_2,
                          green_compare);

    /*
     * TIM1_CH1 = PA8 = BLUE
     */
    __HAL_TIM_SET_COMPARE(&htim1,
                          TIM_CHANNEL_1,
                          blue_compare);
}


/*
 * ============================================================================
 * Initialization
 * ============================================================================
 */

void Interface_Init(void)
{
    /*
     * Start all three TIM1 PWM channels.
     */
    if (HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1) != HAL_OK)
    {
        return;
    }

    if (HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_2) != HAL_OK)
    {
        return;
    }

    if (HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_3) != HAL_OK)
    {
        return;
    }

    /*
     * Start with RGB completely OFF.
     */
    rgb_red   = 0U;
    rgb_green = 0U;
    rgb_blue  = 0U;

    Interface_RGB_Write(0U, 0U, 0U);

    interface_initialized = 1U;
}


/*
 * ============================================================================
 * Public RGB control
 * ============================================================================
 *
 *     0 = OFF
 *     1 = FULL ON
 *
 * Example:
 *
 *     Interface_SetRGB(1, 0, 0);
 *         -> FULL RED
 *
 *     Interface_SetRGB(0, 1, 0);
 *         -> FULL GREEN
 *
 *     Interface_SetRGB(0, 0, 1);
 *         -> FULL BLUE
 *
 *     Interface_SetRGB(1, 1, 1);
 *         -> FULL WHITE
 *
 *     Interface_SetRGB(0, 0, 0);
 *         -> OFF
 */

void Interface_SetRGB(uint8_t red,
                      uint8_t green,
                      uint8_t blue)
{
    if (!interface_initialized)
    {
        return;
    }

    /*
     * Treat any non-zero value as ON.
     */
    rgb_red   = (red   != 0U) ? 1U : 0U;
    rgb_green = (green != 0U) ? 1U : 0U;
    rgb_blue  = (blue  != 0U) ? 1U : 0U;

    Interface_RGB_Write(rgb_red,
                        rgb_green,
                        rgb_blue);
}


/*
 * ============================================================================
 * Get RGB state
 * ============================================================================
 */

uint8_t Interface_GetRed(void)
{
    return rgb_red;
}

uint8_t Interface_GetGreen(void)
{
    return rgb_green;
}

uint8_t Interface_GetBlue(void)
{
    return rgb_blue;
}


/*
 * ============================================================================
 * Interface Update
 * ============================================================================
 *
 * The local OLED/buttons/encoder UI is currently disabled.
 *
 * RGB is updated immediately by Interface_SetRGB(), therefore nothing needs
 * to be done here.
 */

void Interface_Update(void)
{
    if (!interface_initialized)
    {
        return;
    }

    /*
     * Nothing to do for now.
     *
     * Local UI functionality can be added here later.
     */
}
