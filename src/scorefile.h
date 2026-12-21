/**
 * @file scorefile.h
 * @brief The high scores in ENV:/ENVARC:Solitude.scores (text form: scores.h).
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef SCOREFILE_H
#define SCOREFILE_H

#include <exec/types.h>

#include "scores.h"

/**
 * @brief Read the high scores of a game (ENV:, else ENVARC:).
 * @param key The key ("Klondike:2,1,1,1").
 * @param scored The game counts points.
 * @param[out] l The list, empty if there is none.
 * @param[out] name The name entered last (#SCORENAMELEN), or NULL.
 */
void scorefile_load(const char *key, BOOL scored, struct ScoreList *l, char *name);

/**
 * @brief Write the high scores of a game to ENV: and ENVARC:.
 *
 * The lines of the other games are kept as they are. Nothing is written
 * if the old file is there but cannot be read.
 *
 * @param key The key.
 * @param l The list.
 * @param name The name entered last.
 * @return TRUE if ENVARC: was written.
 */
BOOL scorefile_save(const char *key, const struct ScoreList *l, const char *name);

#endif
