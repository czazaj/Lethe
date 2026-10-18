#ifndef DEBUG_H
#define DEBUG_H

#include <stdint.h>

extern uint8_t LETHE_DEBUG_MODE;

void Debug_Init(void);
void Debug_Printf(const char *format, ...);

#endif
