#ifndef INTERFACE_H
#define INTERFACE_H

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"
#include <stdint.h>

/*
 * ============================================================================
 * Lethe Interface
 * ============================================================================
 *
 * The physical OLED, buttons and encoder are currently disabled.
 *
 * For the current system, the Interface module is responsible for:
 *
 *     - RGB status / indicator LED
 *     - RGB commands received from the desktop application
 *
 * RGB hardware:
 *
 *     PA8  = Blue  = TIM1_CH1
 *     PA9  = Green = TIM1_CH2
 *     PA10 = Red   = TIM1_CH3
 *
 * RGB brightness is specified as 0...100 %.
 *
 * ============================================================================
 */

void Interface_Init(void);
void Interface_Update(void);

/*
 * Set RGB LED brightness.
 *
 * red   = 0...100 %
 * green = 0...100 %
 * blue  = 0...100 %
 */
void Interface_SetRGB(uint8_t red, uint8_t green, uint8_t blue);
void Interface_SetRGB_PWM(uint16_t value);
/*
 * Get currently requested RGB values.
 */
uint8_t Interface_GetRed(void);
uint8_t Interface_GetGreen(void);
uint8_t Interface_GetBlue(void);

#ifdef __cplusplus
}
#endif

#endif /* INTERFACE_H */
