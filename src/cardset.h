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
#define CS_BACK        0    /**< card back (the first one) */
#define CS_SLOT        1    /**< empty pile */
#define CS_FOUNDATION  2    /**< empty foundation */
#define CS_REDEAL      3    /**< empty stock that can be turned over */
#define CS_NOREDEAL    4    /**< empty stock, no redeal left */
/** @} */

/** Most card backs of a set: column 0 and columns 5 to 12 of row 4. */
#define CS_MAXBACKS 9

/** Column in row 4 of card back b (0 to #CS_MAXBACKS - 1). */
#define CS_BACKCOL(b) ((b) ? 4 + (b) : CS_BACK)

/** Longest card height the corner spans are kept for. */
#define CS_MAXHEIGHT 256

/** Markers of row 4 measured for drawing: #CS_SLOT to #CS_NOREDEAL. */
#define CS_MARKERS 4

/** A rectangle of opaque pixels of a marker, relative to its cell. */
struct CsRect {
    UWORD x;    /**< left column */
    UWORD y;    /**< top row */
    UWORD w;    /**< width */
    UWORD h;    /**< height */
};

/** A loaded card set. */
struct CardSet {
    Object *dto;                    /**< the picture object (keeps the remapped pens) */
    struct BitMap *bm;              /**< its remapped bitmap (owned by dto) */
    WORD w;                         /**< picture width */
    WORD h;                         /**< picture height */
    WORD cw;                        /**< card width */
    WORD ch;                        /**< card height */
    WORD nbacks;                    /**< card backs: 1 + the filled cells of row 4 from column 5 on */
    UBYTE left[CS_MAXHEIGHT];       /**< transparent pixels at the left of each card row */
    UBYTE right[CS_MAXHEIGHT];      /**< transparent pixels at the right of each card row */
    struct CsRect *rects;           /**< opaque rectangles of the markers (AllocVec()), or NULL */
    LONG nrects;                    /**< rectangles in rects */
    LONG maxrects;                  /**< room in rects */
    LONG first[CS_MARKERS];         /**< first rectangle of each marker */
    LONG count[CS_MARKERS];         /**< rectangles of each marker */
    BOOL markers;                   /**< the markers were measured (else whole cells are blitted) */
};

/**
 * @brief Load a card set for a screen.
 *
 * The colour of the top left pixel is transparent. The transparent
 * corners of the cards are measured on the first card and left out when
 * a card is drawn; the markers of row 4 are measured as rectangles of
 * their opaque pixels. Both work on any table, colour or picture.
 *
 * @param cs The card set (cleared first).
 * @param path The picture file.
 * @param scr The screen it is shown on.
 * @return TRUE on success.
 */
BOOL cardset_load(struct CardSet *cs, CONST_STRPTR path, struct Screen *scr);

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
 * @brief Draw the top of a card that lies under another one.
 *
 * Draws the rows that show above a card lying visible rows lower, and
 * those its rounded top corners let through: far fewer blits than a
 * whole card on slow graphics boards.
 *
 * @param cs The card set.
 * @param rp Target.
 * @param col Column in the picture.
 * @param row Row in the picture.
 * @param x Target position.
 * @param y Target position.
 * @param visible Rows up to the card on top (may be more than the card).
 */
void cardset_draw_top(const struct CardSet *cs, struct RastPort *rp, int col, int row, int x, int y, int visible);

/**
 * @brief Draw a marker of row 4 (only its opaque pixels), or a whole
 *        cell of another row.
 * @param cs The card set.
 * @param rp Target.
 * @param col Column in the picture.
 * @param row Row in the picture.
 * @param x Target position.
 * @param y Target position.
 */
void cardset_draw_cell(const struct CardSet *cs, struct RastPort *rp, int col, int row, int x, int y);

#endif
