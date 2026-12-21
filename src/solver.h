/**
 * @file solver.h
 * @brief Portable solver: is a deal winnable?
 *
 * Used on the host to find the winnable game numbers that Solitude
 * offers with "Solvable games only" (tools/mksolvable.c); too slow for
 * the Amiga itself (about 100 positions a second on a 68030 at 50 MHz).
 *
 * A best-first search over the moves of game.c: every position is kept
 * (as its piles), the most promising one is expanded next, none is
 * searched twice. It knows the face-down cards, so "winnable" means:
 * winnable for a player who could see them. Plain ANSI C without Amiga
 * headers, like rules.c and game.c.
 */
#ifndef SOLVER_H
#define SOLVER_H

#include "game.h"

/** Results of solve(). */
enum SolveResult {
    SOLVE_WON,      /**< a way to win was found */
    SOLVE_LOST,     /**< every position was searched: no way to win */
    SOLVE_LIMIT,    /**< the limit of positions was reached */
    SOLVE_NOMEM     /**< out of memory */
};

/** Limits and counters of a search. */
struct SolveStats {
    long maxnodes;          /**< in: most positions to keep */
    long nodes;             /**< out: positions kept */
    long expanded;          /**< out: positions whose moves were tried */
    int length;             /**< out: moves of the way found (SOLVE_WON) */
};

/**
 * @brief Search a game for a way to win.
 *
 * Makes and takes back moves with game_move()/game_click() and
 * game_takeback(); the game is back in its starting position afterwards.
 *
 * @param g The game, not won.
 * @param[in,out] st Limits in, counters out.
 * @return A #SolveResult.
 */
int solve(struct Game *g, struct SolveStats *st);

#endif
