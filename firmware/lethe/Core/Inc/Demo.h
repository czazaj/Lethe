#ifndef DEMO_H
#define DEMO_H

#include <stdint.h>

/*
 * Lethe demonstration mode.
 *
 * A self-contained, non-blocking state machine that shows the main functions
 * of the system. It is started with the command "DEMO START" and runs
 * entirely on the STM32; the PC application and the ESP32 only start it and
 * display its state.
 *
 *   1  LEDS        white, red, green, blue each fade 0 -> 100 % -> 0 %,
 *                  one after the other (10 s per fade), then the colours are
 *                  set to 50 / 15 / 15 / 15 %
 *   2  WATER       waterfall, sprinklers, mist: 10 s each, one at a time
 *   3  SERVOS      both servos to 180 degrees, 3 s between movements
 *   4  FANS        both lamp fans ramp 0 -> 100 % over 5 s, then switch off
 *   5  FINAL_WAIT  10 s with everything held, then normal operation resumes
 *
 * Control ownership: while the demo runs the scheduler is paused (LEDs and
 * water), and the automatic control no longer moves the servos or the lamp
 * fans. Everything is released again when the demo ends or is aborted.
 *
 * Nothing is written to the FRAM; the saved configuration is never touched.
 *
 * Integration (this module can be removed again):
 *   - Demo_Init()   once, from the task that calls Demo_Update()
 *   - Demo_Update() every 10 ms (LED task)
 *   - Demo_Start()  from the "DEMO START" command
 *   - Demo_Abort()  from ESTOP
 *   - Demo_IsRunning() in Scheduler_Update(), Demo_GetState() in STATUS
 */

typedef enum
{
    DEMO_STATE_IDLE = 0,        /* no demo has been run since boot / abort   */
    DEMO_STATE_LEDS = 1,
    DEMO_STATE_WATER = 2,
    DEMO_STATE_SERVOS = 3,
    DEMO_STATE_FANS = 4,
    DEMO_STATE_FINAL_WAIT = 5,
    DEMO_STATE_COMPLETED = 6    /* the last demo ended normally              */

} Demo_State_t;

typedef enum
{
    DEMO_START_OK = 0,
    DEMO_START_BUSY,            /* a demo is already running                 */
    DEMO_START_NOT_READY        /* the system is still initializing          */

} Demo_StartResult_t;

void Demo_Init(void);

/* Request a demo. Never blocks; a second request while running is refused. */
Demo_StartResult_t Demo_Start(void);

/* Advance the state machine. Call every ~10 ms. Never blocks. */
void Demo_Update(void);

/* Stop immediately and release every output (used by ESTOP). */
void Demo_Abort(void);

/* 1 while the demo owns the outputs (states LEDS..FINAL_WAIT). */
uint8_t Demo_IsRunning(void);

Demo_State_t Demo_GetState(void);

#endif /* DEMO_H */
