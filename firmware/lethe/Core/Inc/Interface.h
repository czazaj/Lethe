#ifndef INTERFACE_H
#define INTERFACE_H

#include "main.h"

/*
 * Local user interface is currently disabled.
 *
 * The Lethe desktop application communicates through:
 *
 * Desktop application
 *        ↓ WiFi
 *      ESP32
 *        ↓ UART4
 *      STM32
 *
 * The OLED, buttons and encoder will be reintroduced later.
 */

void Interface_Init(void);

void Interface_Update(void);

#endif /* INTERFACE_H */
