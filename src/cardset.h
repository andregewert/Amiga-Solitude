/**
 * @file cardset.h
 * @brief A card set: one picture with a grid of 13 x 5 cards, loaded
 *        with picture.datatype and remapped to the screen.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef CARDSET_H
#define CARDSET_H

#include <exec/types.h>
#include <intuition/classusr.h>
#include <intuition/screens.h>
#include <graphics/rastport.h>

/** @name Cells of row 4 of a card set */
/** @{ */
#define CS_BACK        0    /**< card back */
#define CS_SLOT        1    /**< empty pile */
#define CS_FOUNDATION  2    /**< empty foundation */
#define CS_REDEAL      3    /**< empty stock that can be turned over */
#define CS_NOREDEAL    4    /**< empty stock, no redeal left */
/** @} */

/** Longest card height the corner spans are kept for. */
#define CS_MAXHEIGHT 256

/** A loaded card set. */
struct CardSet {
    Object *dto;                    /**< the picture object (keeps the remapped pens) */
    struct BitMap *bm;              /**< its remapped bitmap (owned by dto) */
    WORD w;                         /**< picture width */
    WORD h;                         /**< picture height */
    WORD cw;                        /**< card width */
    WORD ch;                        /**< card height */
    UBYTE left[CS_MAXHEIGHT];       /**< transparent pixels at the left of each card row */
    UBYTE right[CS_MAXHEIGHT];      /**< transparent pixels at the right of each card row */
};

/**
 * @brief Load a card set for a screen.
 *
 * The pixels of the transparent colour (the colour of the top left
 * pixel) are painted with the table pen, so the markers of row 4 look
 * right on the table; the transparent corners of the cards are measured
 * on the first card and left out when a card is drawn.
 *
 * @param cs The card set (cleared first).
 * @param path The picture file.
 * @param scr The screen it is shown on.
 * @param tablepen Pen of the table.
 * @return TRUE on success.
 */
BOOL cardset_load(struct CardSet *cs, CONST_STRPTR path, struct Screen *scr, LONG tablepen);

/**
 * @brief Free a card set (also an empty or failed one).
 * @param cs The card set.
 */
void cardset_free(struct CardSet *cs);

/**
 * @brief Draw a card with its rounded corners.
 * @param cs The card set.
 * @param rp Target.
 * @param col Column in the picture (rank - 1, or a cell of row 4).
 * @param row Row in the picture (suit, or 4).
 * @param x Target position.
 * @param y Target position.
 */
void cardset_draw(const struct CardSet *cs, struct RastPort *rp, int col, int row, int x, int y);

/**
 * @brief Draw a whole cell without leaving out the corners (markers).
 * @param cs The card set.
 * @param rp Target.
 * @param col Column in the picture.
 * @param row Row in the picture.
 * @param x Target position.
 * @param y Target position.
 */
void cardset_draw_cell(const struct CardSet *cs, struct RastPort *rp, int col, int row, int x, int y);

#endif
