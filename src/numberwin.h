/**
 * @file numberwin.h
 * @brief The window "Game number": an integer field with OK and Cancel
 *        (GadTools).
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef NUMBERWIN_H
#define NUMBERWIN_H

#include <exec/types.h>

#include "view.h"

/**
 * @brief Let the user enter a game number.
 *
 * Opens a window over the game window and blocks the game window while
 * it is open (its refresh and size messages are still handled). Return
 * in the field or OK takes the number if it lies within 1 and max, else
 * the screen flashes and the window stays open.
 *
 * @param v The game window.
 * @param visual GadTools visual info of the screen.
 * @param[in,out] number The number shown first; changed only on OK.
 * @param max The highest number.
 * @return TRUE if the user chose a number.
 */
BOOL numberwin_run(struct GameView *v, APTR visual, ULONG *number, ULONG max);

#endif
