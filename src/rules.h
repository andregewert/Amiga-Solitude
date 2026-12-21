/**
 * @file rules.h
 * @brief Description of a solitaire variant, read from a rule file.
 *
 * A rule file (Rules/\<name\>.rules) is a small INI-style text: a [Game]
 * section chooses the engine and its parameters, every further section
 * describes one pile or a group of piles (the section name is the pile
 * type). Positions are given in grid units: one unit is a card plus the
 * gap, halves are allowed ("3.5,0"). See the rule files and README for
 * the keys. This module is plain ANSI C (host tests).
 *
 * [Option] sections offer the player choices (menu "Options"): each
 * Choice line starts a choice, the Set lines after it ("Set =
 * Stock.Redeals = 2") are applied to every section of that type (or to
 * [Game]) when the choice is taken, after the section's own keys and
 * before Count, Rows and Columns expand it. The first choice is the
 * default.
 *
 * A [Score] section turns on points: one value per move from one pile
 * type to another ("Waste>Tableau = 5", "*" for any type, later lines
 * win) and per event (Start, Flip, Redeal, Undo, Win), see ScoreRule.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef RULES_H
#define RULES_H

/** Most piles a variant may have (a Gaps grid alone needs 52). */
#define MAXPILES 64

/** Most cards in play (two decks). */
#define MAXCARDS 104

/** Most options of a variant. */
#define MAXOPTIONS 6

/** Most choices of an option (a menu item has at most 31 sub-items). */
#define MAXCHOICES 8

/** Most Set lines of all options of a variant together. */
#define MAXSETS 32

/** Unlimited redeals. */
#define REDEALS_UNLIMITED (-1)

/** The engines: the move logic a variant is built on. */
enum Engine {
    ENG_TABLEAU,        /**< build on piles, cards end on foundations (Klondike) */
    ENG_PAIRS,          /**< remove pairs of playable cards with a fixed sum (Pyramid) */
    ENG_GAPS            /**< move cards into gaps of a grid (Gaps, Montana) */
};

/** Pile types (also the section names of a rule file). */
enum PileType {
    PT_STOCK,           /**< face-down cards, a click deals to the waste */
    PT_WASTE,           /**< cards dealt from the stock */
    PT_FOUNDATION,      /**< target piles (Pairs: the discard pile) */
    PT_TABLEAU,         /**< the playing piles */
    PT_CELL,            /**< free cells, usually one card */
    PT_PYRAMID,         /**< one place of a pyramid (section [Pyramid]) */
    PT_GAP              /**< one place of a grid (section [Grid]) */
};

/** Number of pile types. */
#define NPILETYPES 7

/** How the cards of a pile are spread. */
enum Fan {
    FAN_NONE,           /**< stacked, only the top card shows */
    FAN_DOWN,           /**< each card a bit lower */
    FAN_RIGHT           /**< each card a bit to the right */
};

/** Rank sequence a pile is built in. */
enum Build {
    BUILD_NONE,         /**< nothing may be put on it */
    BUILD_DOWN,         /**< one rank lower */
    BUILD_UP,           /**< one rank higher */
    BUILD_UPDOWN,       /**< one rank higher or lower */
    BUILD_ANY           /**< any rank */
};

/** Suit condition for building. */
enum SuitRule {
    SUIT_ANY,           /**< any suit */
    SUIT_SAME,          /**< the same suit */
    SUIT_ALTERNATE,     /**< the other colour (red on black) */
    SUIT_DIFFERENT      /**< any other suit */
};

/** Which cards may be taken from a pile. */
enum MoveRule {
    MOVE_NONE,          /**< none */
    MOVE_TOP,           /**< only the top card */
    MOVE_SEQUENCE,      /**< a face-up sequence built by the pile's own rules */
    MOVE_ANY,           /**< any face-up card with all cards on it */
    MOVE_LIMITED        /**< a sequence as MOVE_SEQUENCE, as long as the free cells and
                             empty piles could take it card by card (FreeCell) */
};

/** Base rank of an empty pile: any card. */
#define BASE_ANY 0

/** Base rank of an empty pile: no card. */
#define BASE_NONE (-1)

/** Base rank of an empty pile: the rank of the first card dealt to a
 *  foundation (Canfield), struct Game's base. */
#define BASE_FIRST (-2)

/** Where a stock deals to. */
enum DealTo {
    DEALTO_AUTO,        /**< the waste, or the tableau if there is no waste */
    DEALTO_FOUNDATION   /**< the first foundation (Golf) */
};

/** One pile as the rule file describes it (after expanding Count/Rows). */
struct PileRule {
    unsigned char type;     /**< #PileType */
    unsigned char fan;      /**< #Fan */
    unsigned char build;    /**< #Build */
    unsigned char suit;     /**< #SuitRule */
    signed char movesuit;   /**< #SuitRule a moved sequence keeps (MoveSuit), -1: as suit */
    unsigned char move;     /**< #MoveRule */
    unsigned char autoflip; /**< turn a face-down top card up after a move */
    signed char base;       /**< rank an empty pile takes, #BASE_ANY, #BASE_NONE, #BASE_FIRST */
    unsigned char wrap;     /**< building goes on from king to ace and back (Wrap) */
    unsigned char max;      /**< most cards (0: no limit) */
    unsigned char show;     /**< FAN_RIGHT: number of top cards spread (0: all) */
    unsigned char stack;    /**< one visible card edge per this many cards (0: flat) */
    unsigned char deal_down;/**< face-down cards dealt to it */
    unsigned char deal_up;  /**< face-up cards dealt to it */
    unsigned char deal_rest;/**< gets the cards left after dealing */
    unsigned char draw;     /**< stock: cards per click */
    signed char redeals;    /**< stock: times the waste may go back, #REDEALS_UNLIMITED */
    unsigned char dealempty;/**< stock without waste: deal to the tableau although a pile is empty */
    unsigned char dealto;   /**< stock: #DealTo */
    unsigned char start;    /**< rank taken from the deck onto this pile before dealing (Start, 0: none) */
    unsigned char bottom;   /**< rank moved to the bottom of the pile after dealing (Bottom, 0: none) */
    unsigned char runs;     /**< foundation: takes only complete runs king to ace in one suit,
                                 moved there automatically (Spider) */
    short x2;               /**< position, half grid units */
    short y2;               /**< position, half grid units */
    signed char row;        /**< pyramid/grid: row (-1 otherwise) */
    signed char col;        /**< pyramid/grid: column in its row */
    signed char cover[2];   /**< pyramid: the piles lying on this one (-1: none) */
};

/** Win conditions. */
enum WinRule {
    WIN_FOUNDATIONS,    /**< all cards on the foundations */
    WIN_PYRAMID,        /**< the pyramid is cleared */
    WIN_ALL,            /**< all cards are discarded */
    WIN_GAPS,           /**< every grid row is built from First up in one suit */
    WIN_TABLEAU         /**< the tableau piles are empty (Golf) */
};

/** The points of a variant (section [Score]). */
struct ScoreRule {
    unsigned char on;       /**< points are counted and shown (Enabled) */
    unsigned char hasmin;   /**< the score never falls below min */
    short min;              /**< Min: lowest score ("none": no limit) */
    short start;            /**< Start: score after the deal */
    short flip;             /**< Flip: a face-down card turned up */
    short redeal;           /**< Redeal: the waste turned over, or a reshuffle */
    short undo;             /**< Undo: a move taken back */
    short win;              /**< Win: the game is won */
    short move[NPILETYPES][NPILETYPES]; /**< "From>To": a move from one pile type to another (Pairs: per card) */
};

/** An option of a variant, as the menu shows it. */
struct OptionRule {
    char name[32];                  /**< display name */
    unsigned char nchoices;         /**< number of choices (at least 1) */
    unsigned char choice;           /**< the choice taken */
    char choices[MAXCHOICES][32];   /**< display names of the choices */
};

/** A complete variant. */
struct Rules {
    char name[32];          /**< display name */
    unsigned char engine;   /**< #Engine */
    unsigned char win;      /**< #WinRule */
    unsigned char decks;    /**< 1 or 2 */
    unsigned char suits;    /**< suits in the decks: 4, 2 (spades, hearts) or 1 (spades) */

    unsigned char sum;      /**< Pairs: rank sum of a pair */
    unsigned char remove;   /**< Gaps: rank removed after the deal (0: none) */
    unsigned char first;    /**< Gaps: rank for the first column */
    unsigned char gridcols; /**< Gaps: columns of the grid */
    unsigned char gridrows; /**< Gaps: rows of the grid */
    unsigned char autofill; /**< Gaps: a click on a gap or card moves the fitting card */
    struct ScoreRule score; /**< points */
    unsigned char noptions; /**< used entries of options */
    struct OptionRule options[MAXOPTIONS]; /**< the options, in file order */
    short npiles;           /**< used entries of piles */
    struct PileRule piles[MAXPILES]; /**< the piles in drawing order */
};

/**
 * @brief Parse a rule file.
 *
 * @param text The file contents (need not be terminated).
 * @param len Its length in bytes.
 * @param[out] r The variant.
 * @param[out] errline Line of the first error (0 if none).
 * @param lang Language of the user as locale.library names it
 *        ("deutsch"), or NULL: "Name.\<lang\>" (also of options and
 *        choices) then takes the place of "Name".
 * @param choice The choice taken for each option (0 is the first), or
 *        NULL for the defaults; values out of range give the default.
 * @return Non-zero on success.
 */
int rules_parse(const char *text, long len, struct Rules *r, int *errline, const char *lang,
                const unsigned char *choice);

/**
 * @brief Read the choices of a game from a list "Name:1,2;Name:3".
 *
 * The numbers count from 1 (the form of the tool types OPTIONS.\<game\>); the
 * names are compared without regard to case.
 *
 * @param list The list.
 * @param game The name of the game.
 * @param[out] choice MAXOPTIONS choices counted from 0; 0 where the list
 *        has none.
 */
void rules_choices_get(const char *list, const char *game, unsigned char *choice);

/**
 * @brief Put the choices of a variant into a list "Name:1,2;Name:3".
 *
 * Replaces the entry of the game; with only default choices the entry
 * is removed.
 *
 * @param[in,out] list The list (terminated).
 * @param size Size of list (at most 1024 is used).
 * @param game The name of the game.
 * @param r The variant with its choices.
 * @return Non-zero if it fitted (else the list is unchanged).
 */
int rules_choices_put(char *list, int size, const char *game, const struct Rules *r);

/**
 * @brief Fingerprint of the rules that decide the deals and the moves.
 *
 * The lists of winnable game numbers (Solvable/, tools/mksolvable.c)
 * hold for rules with the same fingerprint: options and rule changes
 * that only affect the display or the points (Fan, Show, Stack,
 * positions, [Score], AutoFill) keep it.
 *
 * @param r The variant.
 * @return The fingerprint (32 bits).
 */
unsigned long rules_fingerprint(const struct Rules *r);

/**
 * @brief Width and height of a variant's grid in half units.
 *
 * Covers the position of every pile plus one card; fans are not
 * included (see layout.c).
 *
 * @param r The variant.
 * @param[out] w2 Width in half grid units.
 * @param[out] h2 Height in half grid units.
 */
void rules_extent(const struct Rules *r, int *w2, int *h2);

#endif
