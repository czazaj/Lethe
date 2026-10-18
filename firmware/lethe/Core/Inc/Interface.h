#ifndef INTERFACE_H
#define INTERFACE_H

#include <stdint.h>

void Interface_Init(void);
void Interface_Update(void);

void Interface_SetRGB(uint16_t red,
                      uint16_t green,
                      uint16_t blue);

uint16_t Interface_GetRed(void);
uint16_t Interface_GetGreen(void);
uint16_t Interface_GetBlue(void);

#endif
