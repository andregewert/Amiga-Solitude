/**
 * @file scores.h
 * @brief High scores of one game: order and text form (portable).
 *
 * One list per game and choice of options (the key of the statistics,
 * "Klondike:2,1,1,1"). With points the most points lead, then the
 * shorter time, then fewer moves; without points time, then moves.
 *
 * The file (scorefile.h) is text, one line per result:
 * @code
 * @name=name entered last
 * key=score,seconds,moves,number,day,name
 * @endcode
 * number is the game number, day counts from 1.1.1978 (struct
 * DateStamp). The name is the rest of the line, so it may have commas.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef SCORES_H
#define SCORES_H

#define MAXSCORES 10        /**< results in a list */
#define SCORENAMELEN 24     /**< room for a name, with the 0 */
#define SCORELINELEN 192    /**< room for a line of the file, with the 0 */

/** One result. */
struct Score {
    long score;                 /**< points, 0 if the game has none */
    unsigned long secs;         /**< time played, seconds */
    unsigned long moves;        /**< moves made */
    unsigned long number;       /**< game number */
    unsigned long day;          /**< day it was won, from 1.1.1978 */
    char name[SCORENAMELEN];    /**< the player */
};

/** The high scores of a game, best first. */
struct ScoreList {
    int n;                      /**< results used */
    struct Score e[MAXSCORES];  /**< the results */
};

/**
 * @brief The place a result would get; equal ones keep the older first.
 * @param l The list.
 * @param s The result.
 * @param scored The game counts points.
 * @return Index from 0, or -1 if it is not good enough.
 */
int scores_place(const struct ScoreList *l, const struct Score *s, int scored);

/**
 * @brief Insert a result; the last one drops out of a full list.
 * @param l The list.
 * @param s The result.
 * @param scored The game counts points.
 * @return Its index, or -1 if it is not good enough.
 */
int scores_insert(struct ScoreList *l, const struct Score *s, int scored);

/**
 * @brief Does a line of the file belong to a key?
 * @param line The line.
 * @param key The key.
 * @return The text after "key=", or NULL.
 */
const char *scores_match(const char *line, const char *key);

/**
 * @brief Read the results of a key from the text of a file.
 *
 * Lines that do not parse are skipped. The results are sorted again, so
 * an edited file does no harm.
 *
 * @param text The text, terminated.
 * @param key The key.
 * @param scored The game counts points.
 * @param[out] l The list.
 */
void scores_parse(const char *text, const char *key, int scored, struct ScoreList *l);

/**
 * @brief Read the name entered last from the text of a file.
 * @param text The text, terminated.
 * @param[out] name Room for #SCORENAMELEN characters; "" if there is none.
 */
void scores_lastname(const char *text, char *name);

/**
 * @brief Write a result as a line of the file, with the newline.
 * @param[out] line Room for #SCORELINELEN characters.
 * @param key The key (shorter than 80 characters).
 * @param s The result.
 */
void scores_line(char *line, const char *key, const struct Score *s);

#endif
