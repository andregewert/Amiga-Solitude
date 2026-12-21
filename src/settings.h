/**
 * @file settings.h
 * @brief Settings of Solitude, kept as tool types of the program icon.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef SETTINGS_H
#define SETTINGS_H

#include <exec/types.h>
#include <dos/dos.h>

/** Longest name of a game, card set or screen. */
#define NAMELEN 64

/** Longest path (CARDS may be a file anywhere). */
#define PATHLEN 256

/** Size of the list of game options (all games together). */
#define OPTIONSLEN 1024

/** Default colour of the table. */
#define DEFAULT_TABLE 0x006a2a

/** Default colour of the selection frame (a bright blue). */
#define DEFAULT_SELECT 0x0090ff

/** The settings. */
struct Settings {
    char game[NAMELEN];     /**< GAME: rule file without ".rules" */
    char cards[PATHLEN];    /**< CARDS: card set in Cards/ without extension, or a path; empty: chosen by the screen */
    char pubscreen[NAMELEN];/**< PUBSCREEN: public screen, empty: the default one */
    ULONG table;            /**< TABLECOLOR: colour of the table, 0xRRGGBB */
    ULONG select;           /**< SELECTCOLOR: colour of the selection frame, 0xRRGGBB */
    BOOL autoplay;          /**< AUTOPLAY: move safe cards to the foundations by themselves (YES/NO) */
    BOOL animate;           /**< ANIMATION: cards bounce off the table when a game is won (YES/NO) */
    BOOL animmoves;         /**< ANIMATEMOVES: cards fly to their place when not dragged (YES/NO) */
    BOOL sound;             /**< SOUND: sound effects (YES/NO) */
    BOOL solvable;          /**< SOLVABLE: new games only from the lists of winnable numbers (YES/NO) */
    WORD back;              /**< BACK: card back, 0 is the first (the tool type counts from 1) */
    char backdrop[PATHLEN]; /**< BACKDROP: table picture in Backdrops/ without extension, or a path; empty: the table colour */

    WORD left;              /**< LEFT: window position, -1: centred */
    WORD top;               /**< TOP: window position, -1: centred */
    WORD width;             /**< WIDTH: table width (inner window size), 0: preferred */
    WORD height;            /**< HEIGHT: table height, 0: preferred */
    char options[OPTIONSLEN]; /**< OPTIONS.\<game\>: choices of the games, as list "Name:1,2;Name:3" (see rules_choices_get()) */
};

/**
 * @brief Default settings.
 * @param s The settings.
 */
void settings_default(struct Settings *s);

/**
 * @brief Read the tool types of an icon.
 * @param s The settings; keys not in the icon are left as they are.
 * @param icon The icon name without ".info".
 * @return TRUE if the icon was found.
 */
BOOL settings_load(struct Settings *s, CONST_STRPTR icon);

/**
 * @brief Write the settings into the tool types of an icon.
 *
 * Replaces only the keys of Solitude, other tool types stay.
 *
 * @param s The settings.
 * @param icon The icon name without ".info".
 * @return TRUE on success.
 */
BOOL settings_save(const struct Settings *s, CONST_STRPTR icon);

#endif
