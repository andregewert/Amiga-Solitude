/**
 * @file help.h
 * @brief Help: MultiView shows the AmigaGuide file Solitude.guide next to
 *        the program.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef HELP_H
#define HELP_H

#include <exec/types.h>

/**
 * @brief Show the guide at its main page (English and German).
 *
 * MultiView (3.2) cannot open a guide at a node, so the reader chooses the
 * language and the game there. MultiView runs on its own: it stays open
 * when Solitude quits, and every call opens another one.
 *
 * @param pubscreen Name of the public screen, empty or NULL for the
 *        default one.
 * @return FALSE if the guide is missing or MultiView could not be started.
 */
BOOL help_show(const char *pubscreen);

#endif
