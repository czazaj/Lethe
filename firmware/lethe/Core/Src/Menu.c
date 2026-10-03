#include "Menu.h"

#include <string.h>

/* ========================================================================= */
/* Disabled local UI                                                         */
/* ========================================================================= */

/*
 * The local display, buttons and encoder are currently not used.
 *
 * The Menu module is retained only as a compatibility layer so that
 * existing calls to Menu_Init(), Menu_Update(), Menu_HandleButton()
 * and Menu_GetView() do not break the rest of the firmware.
 */

/* ========================================================================= */
/* Initialization                                                            */
/* ========================================================================= */

void Menu_Init(void)
{
    /*
     * Local UI disabled.
     */
}

/* ========================================================================= */
/* Update                                                                    */
/* ========================================================================= */

void Menu_Update(void)
{
    /*
     * Local UI disabled.
     */
}

/* ========================================================================= */
/* Button handling                                                           */
/* ========================================================================= */

void Menu_HandleButton(Menu_Button_t button)
{
    (void)button;

    /*
     * Local UI disabled.
     */
}

/* ========================================================================= */
/* View                                                                       */
/* ========================================================================= */

void Menu_GetView(Menu_View_t *view)
{
    if (view == NULL)
    {
        return;
    }

    memset(
        view,
        0,
        sizeof(Menu_View_t)
    );

    view->screen = MENU_SCREEN_MAIN;
}
