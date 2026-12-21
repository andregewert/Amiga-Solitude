/**
 * @file game.h
 * @brief State and move logic of a game (plain ANSI C).
 *
 * The rules of a variant (rules.h) choose one of three engines; this
 * module deals, checks and carries out moves, keeps the undo history and
 * tells when the game is won. It knows nothing about graphics: the view
 * asks it what may be dragged where and calls game_move().
 *
 * A won game is over: game_can_drag(), game_can_drop(), game_move(),
 * game_click(), game_dblclick(), game_autoplay(), game_undo() and game_redo() refuse
 * everything, and
 * game_hint() and game_cell_move() find nothing, until the next deal.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef GAME_H
#define GAME_H

#include "rules.h"

/**
 * @name Cards
 * A card is one byte: 1 + suit * 13 + rank - 1 (1-52), bit 7 set when it
 * lies face up. Suits: 0 clubs, 1 diamonds, 2 hearts, 3 spades (the rows
 * of a card set). 0 is no card.
 * @{
 */
#define CARD_UP          0x80                               /**< face-up flag */
#define CARD_ID(c)       ((c) & 0x3f)                       /**< 1-52 */
#define CARD_SUIT(c)     ((CARD_ID(c) - 1) / 13)            /**< 0-3 */
#define CARD_RANK(c)     ((CARD_ID(c) - 1) % 13 + 1)        /**< 1 (ace) - 13 (king) */
#define CARD_RED(c)      (CARD_SUIT(c) == 1 || CARD_SUIT(c) == 2) /**< diamonds or hearts */
#define CARD_MAKE(s, r)  (1 + (s) * 13 + (r) - 1)           /**< face-down card of suit s, rank r */
/** @} */

/** One pile: its cards from bottom to top. */
struct Pile {
    short n;                        /**< number of cards */
    unsigned char c[MAXCARDS];      /**< the cards, c[n-1] is on top */
};

/** Everything an undo step restores. */
struct Snapshot {
    unsigned char len[MAXPILES];    /**< cards per pile */
    unsigned char cards[MAXCARDS];  /**< the cards of all piles, one after the other */
    short redeals;                  /**< redeals used */
    short moves;                    /**< moves made */
    long score;                     /**< points */
    unsigned long rng;              /**< state of the random numbers: a reshuffle after undo gives the same cards again */
};

/** Kinds of moves game_hint() finds. */
enum HintKind {
    HINT_NONE,      /**< no useful move is left */
    HINT_CLICK,     /**< click the pile src: deal, redeal, reshuffle or turn a card up */
    HINT_MOVE       /**< move the cards from src/index to dst */
};

/** A move found by game_hint(). */
struct Hint {
    short kind;     /**< #HintKind */
    short src;      /**< the pile to take from or to click */
    short index;    /**< the lowest card moved */
    short dst;      /**< the target pile (HINT_MOVE) */
};

/** A game in progress. */
struct Game {
    const struct Rules *r;          /**< the variant (not owned) */
    struct Pile p[MAXPILES];        /**< the piles, as in r->piles */
    unsigned long seed;             /**< seed of this deal */
    unsigned long rng;              /**< state of the random numbers */
    short redeals;                  /**< redeals (Gaps: reshuffles) used */
    short moves;                    /**< moves made */
    long score;                     /**< points (when r->score.on) */
    short total;                    /**< cards in the game after the deal */
    unsigned char base;             /**< rank of the first card dealt to a foundation (1 if none),
                                         taken by piles with #BASE_FIRST (Canfield) */
    struct Snapshot *undo;          /**< undo history (malloc) */
    int nundo;                      /**< used entries */
    int maxundo;                    /**< allocated entries */
    struct Snapshot *redo;          /**< steps taken back that may be redone (malloc) */
    int nredo;                      /**< used entries */
    int maxredo;                    /**< allocated entries */
};

/**
 * @brief Start a game: shuffle with the seed and deal.
 *
 * Clears the undo and redo history. The same seed gives the same deal.
 *
 * @param g The game (its undo history may be set or NULL, from game_init()).
 * @param r The variant; must stay valid while the game uses it.
 * @param seed Random seed (0 is replaced by 1).
 */
void game_deal(struct Game *g, const struct Rules *r, unsigned long seed);

/**
 * @brief Prepare a game structure before the first game_deal().
 * @param g The game.
 */
void game_init(struct Game *g);

/**
 * @brief Free the undo and redo history.
 * @param g The game.
 */
void game_free(struct Game *g);

/**
 * @brief May cards be taken from a pile?
 * @param g The game.
 * @param pile The pile.
 * @param index The lowest card to take (all cards above it come along).
 * @return Non-zero if they may be dragged.
 */
int game_can_drag(const struct Game *g, int pile, int index);

/**
 * @brief May the cards from index up be put on another pile?
 *
 * Pairs: dst is the pile of the partner card, or the discard pile for a
 * single card that is removed alone (a king).
 *
 * @param g The game.
 * @param src The pile the cards come from.
 * @param index The lowest card moved.
 * @param dst The target pile.
 * @return Non-zero if the move is allowed.
 */
int game_can_drop(const struct Game *g, int src, int index, int dst);

/**
 * @brief Carry out a move checked with game_can_drop().
 *
 * Saves an undo step, moves the cards (Pairs: both cards to the discard
 * pile) and turns up uncovered cards where the rules say so. Complete
 * runs go to "Runs" foundations in the same step.
 *
 * @param g The game.
 * @param src The pile the cards come from.
 * @param index The lowest card moved.
 * @param dst The target pile.
 * @return Non-zero if something changed.
 */
int game_move(struct Game *g, int src, int index, int dst);

/**
 * @brief Single click on a pile without dragging.
 *
 * Stock: deal to the waste or turn the waste over (Gaps: reshuffle);
 * without a waste deal one card to every tableau pile (Spider), unless
 * the stock's DealToEmpty forbids it while a tableau pile is empty.
 * Gaps with AutoFill: a click on a gap fills it with the fitting card, a
 * click on a card moves it into the gap it fits (without AutoFill the
 * view selects the card and a click on a gap moves it there).
 *
 * @param g The game.
 * @param pile The pile clicked.
 * @param index The card clicked, -1 for the empty pile.
 * @return Non-zero if something changed.
 */
int game_click(struct Game *g, int pile, int index);

/**
 * @brief Double click on a card: move it to a foundation (Tableau),
 *        remove a king (Pairs) or as game_click() (Gaps).
 * @param g The game.
 * @param pile The pile.
 * @param index The card, -1 for the empty pile.
 * @return Non-zero if something changed.
 */
int game_dblclick(struct Game *g, int pile, int index);

/**
 * @brief Move one card to a foundation automatically, if that is safe.
 *
 * Tableau only. Takes the top card of a tableau pile, the waste or a
 * free cell when no card that could still be built on it is left off
 * the foundations (so it will never be missed), and only to foundations
 * built up (not Golf's, built up or down). Saves no undo step: the
 * move belongs to the step before it, so one undo takes back the
 * player's move together with the cards that followed it. Call it after
 * a move of the player until it returns 0, not after an undo.
 *
 * @param g The game.
 * @return Non-zero if a card was moved.
 */
int game_autoplay(struct Game *g);

/**
 * @brief May a card lie on another on a pile, by its build rules?
 * @param r The variant.
 * @param pile The pile.
 * @param below The card below.
 * @param card The card on it.
 * @return Non-zero if so.
 */
int game_fits(const struct Rules *r, int pile, unsigned char below, unsigned char card);

/**
 * @brief Take back the last step for the solver.
 *
 * Unlike game_undo() also in a won game, without points for the undo and
 * without a redo step.
 *
 * @param g The game.
 * @return Non-zero if there was a step.
 */
int game_takeback(struct Game *g);

/**
 * @brief Find the move game_autoplay() would make, without making it.
 *
 * A card that is safe on a foundation (see game_autoplay()). The solver
 * makes such a move as the only one of its position.
 *
 * @param g The game.
 * @param[out] h The move (HINT_MOVE), if there is one.
 * @return Non-zero if there is one.
 */
int game_safe_move(const struct Game *g, struct Hint *h);

/**
 * @brief Find a pile the top cards from index up may go to.
 *
 * Used for the automatic moves: foundations first.
 *
 * @param g The game.
 * @param src The pile.
 * @param index The lowest card.
 * @param foundations_only Only consider foundations.
 * @return The pile or -1.
 */
int game_find_target(const struct Game *g, int src, int index, int foundations_only);

/**
 * @brief Is the card in a pyramid place or on the waste free to play?
 * @param g The game.
 * @param pile The pile.
 * @return Non-zero if its top card may be played.
 */
int game_playable(const struct Game *g, int pile);

/**
 * @brief Take back the last move.
 *
 * Restores the score of that time and adds the Undo points of the rules.
 * The state before goes to the redo history.
 *
 * @param g The game.
 * @return Non-zero if there was one.
 */
int game_undo(struct Game *g);

/**
 * @brief Make a move taken back with game_undo() again.
 *
 * Restores the state before that undo, with its moves, but keeps the
 * Undo points: undo and redo together cost what the undo did. Any new
 * move (or click that changes the game) clears the redo history.
 *
 * @param g The game.
 * @return Non-zero if there was one.
 */
int game_redo(struct Game *g);

/**
 * @brief Is there a move to redo?
 * @param g The game.
 * @return Non-zero if game_redo() would do something.
 */
int game_can_redo(const struct Game *g);

/**
 * @brief Find a useful move.
 *
 * Moves that only shift cards without a gain do not count (Tableau: a
 * sequence from a face-up card it is built on to another, a whole pile to an empty
 * one, cards back from a foundation; Gaps: a first rank from one first
 * column to another). Moves of cards come first (Tableau: to a
 * foundation first), then a click on the stock if dealing (or
 * redealing, or reshuffling) can bring a card into play: the cards
 * that would turn up on the waste are checked without changing the
 * game. With HINT_NONE only pointless moves or useless clicks on the
 * stock are left.
 *
 * @param g The game.
 * @param[out] h The move.
 * @return Its kind, #HintKind.
 */
int game_hint(const struct Game *g, struct Hint *h);

/**
 * @brief A card that may go into an empty free cell.
 *
 * game_hint() takes a card into a cell only when that frees a card that
 * can be played at once. Digging deeper is up to the player, so while a
 * cell is free the game is not stuck: the view offers this move as the
 * last hint, and "no more moves" waits until it is gone. Cards from
 * piles of one card are not offered.
 *
 * @param g The game.
 * @param[out] h The move.
 * @return Non-zero if there is one.
 */
int game_cell_move(const struct Game *g, struct Hint *h);

/**
 * @brief Is the game won?
 * @param g The game.
 * @return Non-zero if so.
 */
int game_won(const struct Game *g);

/**
 * @brief Redeals (Gaps: reshuffles) left at the first stock.
 * @param g The game.
 * @return The number, #REDEALS_UNLIMITED, or 0 if there is no stock or
 *         nothing to turn over (no waste: Spider, Golf).
 */
int game_redeals_left(const struct Game *g);

#endif
