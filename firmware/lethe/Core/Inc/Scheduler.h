#ifndef SCHEDULER_H
#define SCHEDULER_H

#include <stdint.h>

void Scheduler_Init(void);
void Scheduler_Update(void);
void Scheduler_SetHold(uint8_t hold);
uint8_t Scheduler_IsHeld(void);
void Scheduler_Resync(void);

/* Re-apply one output on the next update, even if its schedule is unchanged. */
void Scheduler_ReapplyLed(uint8_t channel);
void Scheduler_ReapplyWater(uint8_t actuator);

#endif
