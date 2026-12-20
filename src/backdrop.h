/**
 * @file backdrop.h
 * @brief A picture tiled on the table, loaded with picture.datatype and
 *        remapped to the screen.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef BACKDROP_H
#define BACKDROP_H

#include <exec/types.h>
#include <intuition/classusr.h>
#include <intuition/screens.h>
#include <graphics/rastport.h>

/** A loaded table picture. */
struct Backdrop {
    Object *dto;            /**< the picture object (keeps the remapped pens) */
    struct BitMap *bm;      /**< the tile drawn: wide (own) or the picture's (owned by dto) */
    BOOL own;               /**< bm was allocated here (FreeBitMap()) */
    WORD w;                 /**< width of bm */
    WORD h;                 /**< height of bm */
};

/**
 * @brief Load a picture for the table of a screen.
 *
 * Small pictures are repeated into a tile of about 256 x 256 pixels, so
 * a fill needs fewer blits; without memory for it the picture itself is
 * the tile.
 *
 * @param b The picture (cleared first).
 * @param path The picture file (any picture.datatype format).
 * @param scr The screen it is shown on.
 * @return TRUE on success.
 */
BOOL backdrop_load(struct Backdrop *b, CONST_STRPTR path, struct Screen *scr);

/**
 * @brief Free a table picture (also an empty or failed one).
 * @param b The picture.
 */
void backdrop_free(struct Backdrop *b);

/**
 * @brief Fill a rectangle with the picture, tiled from (0, 0) of the
 *        target, so neighbouring fills fit together.
 * @param b The picture.
 * @param rp Target (its layer clips).
 * @param x0 Left edge (at least 0).
 * @param y0 Top edge (at least 0).
 * @param x1 Right edge, inclusive.
 * @param y1 Bottom edge, inclusive.
 */
void backdrop_fill(const struct Backdrop *b, struct RastPort *rp, LONG x0, LONG y0, LONG x1, LONG y1);

#endif
