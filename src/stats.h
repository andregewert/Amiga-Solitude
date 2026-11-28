/**
 * @file stats.h
 * @brief Statistics of the games played, kept in ENV:/ENVARC:Solitude.stats.
 *
 * One entry per game and choice of options (key "Klondike:2,1,1,1", the
 * file name of the rules and the choices counted from 1), since the
 * options change how hard a game is and how it scores.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef STATS_H
#define STATS_H

#include <exec/types.h>

/** Longest key: name of the rule file, ':' and the choices. */
#define STATKEYLEN 80

/** Most entries kept; further games are not counted. */
#define MAXSTATS 64

/** The statistics of one game with one choice of options. */
struct StatEntry {
    char key[STATKEYLEN];   /**< "Klondike:2,1,1,1" */
    ULONG played;           /**< games finished: won, or given up after a move */
    ULONG won;              /**< games won */
    ULONG streak;           /**< games won in a row, up to now */
    ULONG beststreak;       /**< longest streak */
    ULONG besttime;         /**< shortest time of a won game, seconds; 0: none yet */
    LONG bestscore;         /**< most points in a won game (valid if scored) */
    BOOL scored;            /**< bestscore is set */
};

/**
 * @brief Read the statistics (ENV:, else ENVARC:); missing file: none.
 */
void stats_load(void);

/**
 * @brief Write the statistics to ENV: and ENVARC:.
 * @return TRUE if ENVARC: was written.
 */
BOOL stats_save(void);

/**
 * @brief The entry of a game.
 * @param key The key ("Klondike:2,1,1,1").
 * @param create Make a new, empty entry if there is none.
 * @return The entry, NULL if there is none (or no room for a new one).
 */
struct StatEntry *stats_get(const char *key, BOOL create);

/**
 * @brief Count a finished game and save the statistics.
 * @param key The key of the game.
 * @param won The game was won.
 * @param secs Time played, seconds.
 * @param scored The game counts points.
 * @param score The points.
 */
void stats_record(const char *key, BOOL won, ULONG secs, BOOL scored, LONG score);

/**
 * @brief Forget the entry of a game and save the statistics.
 * @param key The key of the game.
 */
void stats_reset(const char *key);

#endif
