/**
 * @file solvable.h
 * @brief Winnable game numbers: the lists in PROGDIR:Solvable/ and the
 *        option "Solvable games only".
 *
 * A list holds the game numbers from 1 up that the solver found
 * winnable (tools/mksolvable.c, file format there), for rules with one
 * fingerprint (rules_fingerprint()). Numbers are given out in a fixed
 * order that visits every number of the list once before one comes
 * again; where the order stands is kept per list in
 * ENV:/ENVARC:Solitude.solvable, so the numbers do not repeat for a
 * long time (a list of 2000 numbers lasts 2000 games).
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef SOLVABLE_H
#define SOLVABLE_H

#include <exec/types.h>

#include "rules.h"

/**
 * @brief Find the list for a game and its options.
 *
 * Reads PROGDIR:Solvable/\<game\>.solvable when the game or the
 * fingerprint differs from the last call.
 *
 * @param game Name of the rule file without ".rules".
 * @param r The rules with the choices taken.
 * @return Number of winnable numbers in the list, 0 if there is none.
 */
ULONG solvable_select(CONST_STRPTR game, const struct Rules *r);

/**
 * @brief The next winnable game number of the list chosen last.
 *
 * Advances the order and saves where it stands.
 *
 * @return The number, or 0 without a list.
 */
ULONG solvable_next(void);

/**
 * @brief Free the list.
 */
void solvable_free(void);

#endif
