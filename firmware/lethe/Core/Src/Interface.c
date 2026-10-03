#include "Interface.h"
#include "stm32f4xx_hal.h"
#include "esp32.h"

/* ========================================================================= */
/* RGB configuration                                                         */
/* ========================================================================= */

/*

 * RGB LED:
 *
 * PA8  = Blue  = TIM1_CH1
 * PA9  = Green = TIM1_CH2
 * PA10 = Red   = TIM1_CH3
 *
 * The RGB LED is controlled by the Interface module.
 */

extern TIM_HandleTypeDef htim1;

/* ========================================================================= */
/* Private definitions                                                       */
/* ========================================================================= */

/*

 * If the RGB LED hardware is active-low, change this to 1.
 *
 * With an active-high RGB output:
 *
 * 0%   = OFF
 * 100% = fully ON
 *
 * If your RGB LED is connected through an inverting transistor,
 * the values need to be inverted.
 */
#define INTERFACE_RGB_ACTIVE_LOW    0U

/* ========================================================================= */
/* Private state                                                             */
/* ========================================================================= */

static uint8_t interface_initialized = 0U;

/* ========================================================================= */
/* RGB helper                                                                */
/* ========================================================================= */

static void Interface_RGB_Set(uint8_t red, uint8_t green, uint8_t blue) {
	/*
	 * Input values are percentages:
	 *
	 * 0   = OFF
	 * 100 = FULL
	 */

	if (red > 100U) {
		red = 100U;
	}

	if (green > 100U) {
		green = 100U;
	}

	if (blue > 100U) {
		blue = 100U;
	}

#if INTERFACE_RGB_ACTIVE_LOW


red   = 100U - red;
green = 100U - green;
blue  = 100U - blue;


#endif

	/*
	 * Assumes TIM1 period is 100.
	 *
	 * If your TIM1 ARR is something other than 100,
	 * replace the values below with a conversion to
	 * the actual timer period.
	 */

	__HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_3, red);

	__HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_2, green);

	__HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, blue);

}

/* ========================================================================= */
/* RGB status update                                                         */
/* ========================================================================= */

static void Interface_UpdateConnectionRGB(void) {
	uint8_t uart_connected;
	uint8_t wifi_connected;

	uart_connected = ESP32_IsConnected();
	wifi_connected = ESP32_IsWiFiConnected();

	/*
	 * UART disconnected:
	 *
	 * We do not display stale Wi-Fi information.
	 */
	if (!uart_connected) {
		Interface_RGB_Set(0U, 0U, 0U);

		return;
	}

	/*
	 * UART connected, Wi-Fi disconnected:
	 *
	 * GREEN
	 */
	if (!wifi_connected) {
		Interface_RGB_Set(0U, 100U, 0U);

		return;
	}

	/*
	 * UART connected + Wi-Fi connected:
	 *
	 * GREEN + BLUE = CYAN
	 */
	Interface_RGB_Set(0U, 100U, 100U);

}

/* ========================================================================= */
/* Initialization                                                            */
/* ========================================================================= */

void Interface_Init(void) {
	/*
	 * Start the RGB PWM channels.
	 *
	 * PA8  = TIM1_CH1 = Blue
	 * PA9  = TIM1_CH2 = Green
	 * PA10 = TIM1_CH3 = Red
	 */

	HAL_TIM_PWM_Start(&htim1,
	TIM_CHANNEL_1);

	HAL_TIM_PWM_Start(&htim1,
	TIM_CHANNEL_2);

	HAL_TIM_PWM_Start(&htim1,
	TIM_CHANNEL_3);

	/*
	 * Start with RGB OFF.
	 */
	Interface_RGB_Set(0U, 0U, 0U);

	interface_initialized = 1U;

}

/* ========================================================================= */
/* Update                                                                    */
/* ========================================================================= */

void Interface_Update(void) {
	if (!interface_initialized) {
		return;
	}

	Interface_UpdateConnectionRGB();

}
