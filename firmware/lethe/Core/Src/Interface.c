#include "Interface.h"


/* ========================================================================= */
/* Initialization                                                            */
/* ========================================================================= */

void Interface_Init(void)
{
    /*
     * Local UI is currently disabled.
     *
     * Do not initialize:
     * - SH1106
     * - u8g2
     * - buttons
     * - encoder
     * - Menu
     * - RGB status PWM
     *
     * These will be reintroduced when the new UI architecture is ready.
     */
}


/* ========================================================================= */
/* Update                                                                    */
/* ========================================================================= */

void Interface_Update(void)
{
    /*
     * Local UI is currently disabled.
     *
     * This function intentionally does nothing.
     *
     * Keeping the function allows main.c to continue calling
     * Interface_Update() without the rest of the firmware depending
     * on the unfinished local UI.
     */
}
