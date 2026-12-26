#ifndef SH1106_H
#define SH1106_H

#include "main.h"
//#include "u8g2.h"

/*
 * Global display object.
 */
extern u8g2_t sh1106;

/*
 * Initialize SH1106 OLED.
 */
HAL_StatusTypeDef SH1106_Init(void);

/*
 * Basic drawing functions.
 */
void SH1106_Clear(void);

void SH1106_SendBuffer(void);

void SH1106_SetFont(const uint8_t *font);

void SH1106_DrawString(uint8_t x,
                       uint8_t y,
                       const char *text);

void SH1106_DrawLine(uint8_t x1,
                     uint8_t y1,
                     uint8_t x2,
                     uint8_t y2);

void SH1106_DrawFrame(uint8_t x,
                      uint8_t y,
                      uint8_t width,
                      uint8_t height);

void SH1106_DrawBox(uint8_t x,
                    uint8_t y,
                    uint8_t width,
                    uint8_t height);

#endif /* SH1106_H */
