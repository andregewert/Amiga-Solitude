/**
 * @file colorwin.h
 * @brief The colour window (table and selection frame): three sliders and
 *        a preview (GadTools).
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef COLORWIN_H
#define COLORWIN_H

#include <exec/types.h>

#include "view.h"

/**
 * @brief Let the user choose a colour (of the table or the selection frame).
 *
 * Opens a window over the game window and blocks the game window while
 * it is open (its refresh and size messages are still handled).
 *
 * @param v The game window.
 * @param visual GadTools visual info of the screen.
 * @param title The window title.
 * @param[in,out] rgb The colour, 0xRRGGBB; changed only on OK.
 * @param defrgb The colour of the button "Default".
 * @return TRUE if the user chose OK.
 */
BOOL colorwin_run(struct GameView *v, APTR visual, CONST_STRPTR title, ULONG *rgb, ULONG defrgb);

#endif
