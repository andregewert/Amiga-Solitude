/**
 * @file layout.h
 * @brief Pixel positions of piles and cards (plain ANSI C).
 *
 * Turns the grid positions of a variant into pixels for a card size and
 * a window size. The cards are never scaled: a bigger window gets wider
 * gaps (up to half a card, then the table is centred) and longer fans;
 * a fan that does not fit is pushed together.
 *
 * A pile with the key Stack shows its height: every Stack cards the
 * card lying on them is drawn a little to the right (and down), at most
 * #STACK_EDGES times. The gaps are at least as wide as the largest
 * offset, so a stack never touches its neighbour.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef LAYOUT_H
#define LAYOUT_H

#include "game.h"

/** Most visible card edges of a stacked pile. */
#define STACK_EDGES 3

/** Rectangle, x1/y1 inclusive. */
struct Rect {
    short x0;   /**< left */
    short y0;   /**< top */
    short x1;   /**< right */
    short y1;   /**< bottom */
};

/** The layout of one variant for one card size and table size. */
struct Layout {
    const struct Rules *r;          /**< the variant (not owned) */
    short cw;                       /**< card width */
    short ch;                       /**< card height */
    short mingap;                   /**< smallest horizontal gap */
    short gapx;                     /**< horizontal gap in use */
    short gapy;                     /**< vertical gap */
    short ox;                       /**< left edge of the table (centring) */
    short upoff;                    /**< fan step of face-up cards */
    short downoff;                  /**< fan step of face-down cards */
    short rightoff;                 /**< step of a fan to the right */
    short stackx;                   /**< horizontal offset per card edge of a stack */
    short stacky;                   /**< vertical offset per card edge of a stack */
    short width;                    /**< table width */
    short height;                   /**< table height */
    short x[MAXPILES];              /**< pile positions */
    short y[MAXPILES];              /**< pile positions */
    short up[MAXPILES];             /**< fan step of face-up cards per pile (pushed together) */
    short down[MAXPILES];           /**< fan step of face-down cards per pile */
};

/**
 * @brief Set up a layout for a variant and a card size.
 *
 * The fan steps follow from the card height: face-up cards show the
 * corner index (at least 10 pixels).
 *
 * @param l The layout.
 * @param r The variant.
 * @param cw Card width.
 * @param ch Card height.
 */
void layout_init(struct Layout *l, const struct Rules *r, int cw, int ch);

/**
 * @brief Smallest, preferred and largest table size.
 * @param l The layout (after layout_init()).
 * @param[out] minw Smallest width.
 * @param[out] minh Smallest height.
 * @param[out] prefw Preferred width (fans at full length).
 * @param[out] prefh Preferred height.
 * @param[out] maxw Largest useful width.
 */
void layout_sizes(const struct Layout *l, int *minw, int *minh, int *prefw, int *prefh, int *maxw);

/**
 * @brief Place the piles for a table size and the current game.
 *
 * Call again after every move: the fan steps depend on the pile lengths.
 *
 * @param l The layout.
 * @param g The game.
 * @param width Table width.
 * @param height Table height.
 */
void layout_arrange(struct Layout *l, const struct Game *g, int width, int height);

/**
 * @brief Position of a card.
 * @param l The layout.
 * @param g The game.
 * @param pile The pile.
 * @param index The card (0 is the bottom one); -1 or 0 give the pile's place.
 * @param[out] x Left edge.
 * @param[out] y Top edge.
 */
void layout_card_pos(const struct Layout *l, const struct Game *g, int pile, int index, int *x, int *y);

/**
 * @brief Area of a pile with all its cards.
 * @param l The layout.
 * @param g The game.
 * @param pile The pile.
 * @param[out] rc The area.
 */
void layout_pile_rect(const struct Layout *l, const struct Game *g, int pile, struct Rect *rc);

/**
 * @brief Card or empty pile under a point.
 *
 * Piles drawn later lie on top and are tested first.
 *
 * @param l The layout.
 * @param g The game.
 * @param x Point.
 * @param y Point.
 * @param[out] pile The pile.
 * @param[out] index The card, -1 for the place of an empty pile.
 * @return Non-zero if something was hit.
 */
int layout_hit(const struct Layout *l, const struct Game *g, int x, int y, int *pile, int *index);

/**
 * @brief The pile a dragged card is dropped on.
 *
 * The pile whose top card (or empty place) overlaps the dragged card
 * most and accepts the cards; -1 if none.
 *
 * @param l The layout.
 * @param g The game.
 * @param src The pile the cards come from.
 * @param index The lowest dragged card.
 * @param x Position of the dragged card.
 * @param y Position of the dragged card.
 * @return The pile or -1.
 */
int layout_drop_target(const struct Layout *l, const struct Game *g, int src, int index, int x, int y);

#endif
