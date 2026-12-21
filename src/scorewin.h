/**
 * @file scorewin.h
 * @brief High scores on screen: the window that asks for the name
 *        (GadTools) and the list, drawn over the table.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef SCOREWIN_H
#define SCOREWIN_H

#include <exec/types.h>

#include "view.h"
#include "scores.h"

/**
 * @brief Ask for the name of a new high score.
 *
 * Opens a window over the game window and blocks the game window while
 * it is open, like numberwin_run().
 *
 * @param v The game window.
 * @param visual GadTools visual info of the screen.
 * @param place The place reached, from 1.
 * @param[in,out] name The name shown first (#SCORENAMELEN); changed only on OK.
 * @return TRUE if a name was entered, FALSE if cancelled.
 */
BOOL scorewin_name(struct GameView *v, APTR visual, LONG place, char *name);

/**
 * @brief Show the high scores over the table until a click or a key.
 *
 * Reads the messages of the game window itself. One it has no use for
 * (a menu, the close gadget) ends it and is left for the event loop.
 *
 * @param v The game window.
 * @param l The list.
 * @param title The game with its options.
 * @param scored The game counts points.
 * @param mark Index of the result to highlight, -1: none.
 * @return FALSE if a message for the event loop ended it.
 */
BOOL scorewin_show(struct GameView *v, const struct ScoreList *l, const char *title, BOOL scored, int mark);

#endif
