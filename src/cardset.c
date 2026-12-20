/**
 * @file cardset.c
 * @brief Loading and drawing a card set with picture.datatype.
 *
 * The picture is remapped to the screen by the datatype (V43 mode, so
 * it works on RTG screens of any depth as well). Transparency is done
 * without a mask plane: BltMaskBitMapRastPort() expects the mask in the
 * layout of a planar source bitmap, which an interleaved or chunky RTG
 * bitmap does not have. Instead
 *
 * - a card is blitted in horizontal bands that leave out the
 *   transparent pixels at the ends of its top and bottom rows (the
 *   rounded corners). The bands are measured on the first card.
 * - a marker of row 4 is blitted as the rectangles of its opaque
 *   pixels: runs of one row, merged with the same run of the rows
 *   below. So the table shows through, whatever it is (colour or
 *   picture), and nothing depends on the table pen.
 *
 * Finding the transparent pixels needs the original colours:
 * PDTM_READPIXELARRAY gives them as RGB, independent of the remapping.
 * The same pass counts the card backs: column 0 of row 4 and then the
 * cells from column 5 on whose middle pixel is not transparent.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <datatypes/datatypes.h>
#include <datatypes/datatypesclass.h>
#include <datatypes/pictureclass.h>
#include <graphics/gfx.h>
#include <intuition/intuition.h>

#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/datatypes.h>
#include <clib/alib_protos.h>

#include <string.h>

#include "cardset.h"

/**
 * @brief Add a run of opaque pixels to the rectangles of a marker.
 *
 * Extends the rectangle of the same columns that ends in the row above,
 * else appends one (the array grows by doubling).
 *
 * @param cs The card set.
 * @param m The marker (0 for #CS_SLOT).
 * @param x First column of the run, in the cell.
 * @param y Row, in the cell.
 * @param w Length of the run.
 * @return FALSE if out of memory.
 */
static BOOL add_run(struct CardSet *cs, int m, int x, int y, int w)
{
    struct CsRect *r = cs->rects + cs->first[m];
    int i;

    for (i = cs->count[m] - 1; i >= 0; i--)
        if (r[i].y + r[i].h == y && r[i].x == x && r[i].w == w) {
            r[i].h++;
            return TRUE;
        }
    if (cs->nrects == cs->maxrects) {
        int max = cs->maxrects ? 2 * cs->maxrects : 256;
        struct CsRect *n = AllocVec(max * sizeof(*n), MEMF_ANY);
        if (!n) return FALSE;
        if (cs->rects) {
            memcpy(n, cs->rects, cs->nrects * sizeof(*n));
            FreeVec(cs->rects);
        }
        cs->rects = n;
        cs->maxrects = max;
    }
    r = cs->rects + cs->nrects++;
    r->x = x;
    r->y = y;
    r->w = w;
    r->h = 1;
    cs->count[m]++;
    return TRUE;
}

/**
 * @brief Measure the opaque rectangles of the markers of row 4.
 *
 * One marker after the other, so the rectangles of each are contiguous
 * in cs->rects. On failure no marker has rectangles and
 * cardset_draw_cell() blits whole cells.
 *
 * @param cs The card set.
 * @param row Buffer for a row of the picture (RGB).
 * @param key The transparent colour.
 */
static void measure_markers(struct CardSet *cs, UBYTE *row, const UBYTE *key)
{
    int m, x, y;

    for (m = 0; m < CS_MARKERS; m++) {
        int sx = (CS_SLOT + m) * cs->cw;
        cs->first[m] = cs->nrects;
        cs->count[m] = 0;
        for (y = 0; y < cs->ch; y++) {
            if (!DoMethod(cs->dto, PDTM_READPIXELARRAY, (ULONG)row, PBPAFMT_RGB, cs->cw * 3, sx,
                          4 * cs->ch + y, cs->cw, 1))
                goto fail;
            for (x = 0; x < cs->cw; ) {
                int start;
                if (!memcmp(row + 3 * x, key, 3)) {
                    x++;
                    continue;
                }
                for (start = x; x < cs->cw && memcmp(row + 3 * x, key, 3); x++) ;
                if (!add_run(cs, m, start, y, x - start)) goto fail;
            }
        }
    }
    cs->markers = TRUE;
    return;

fail:
    cs->nrects = 0;
}

/**
 * @brief Measure the corners of the cards and the markers.
 *
 * Reads the picture row by row as RGB. If the datatype cannot do that,
 * the card set is used without transparency.
 *
 * Also measures the markers (measure_markers()).
 *
 * @param cs The card set (dto, bm and the sizes set).
 */
static void find_transparency(struct CardSet *cs)
{
    UBYTE *row;
    UBYTE key[3];
    LONG x, y;

    memset(cs->left, 0, sizeof(cs->left));
    memset(cs->right, 0, sizeof(cs->right));
    if (!(row = AllocVec(cs->w * 3, MEMF_ANY))) return;

    for (y = 0; y < cs->h; y++) {
        if (!DoMethod(cs->dto, PDTM_READPIXELARRAY, (ULONG)row, PBPAFMT_RGB, cs->w * 3, 0, y, cs->w, 1))
            break;
        if (y == 0) memcpy(key, row, 3);
        /* further card backs: the middle row of row 4 */
        if (y == 4 * cs->ch + cs->ch / 2)
            while (cs->nbacks < CS_MAXBACKS &&
                   memcmp(row + 3 * (CS_BACKCOL(cs->nbacks) * cs->cw + cs->cw / 2), key, 3))
                cs->nbacks++;
        /* corners of the first card */
        if (y < cs->ch && y < CS_MAXHEIGHT) {
            for (x = 0; x < cs->cw && !memcmp(row + 3 * x, key, 3); x++) ;
            cs->left[y] = x < 255 ? x : 255;
            for (x = 0; x < cs->cw && !memcmp(row + 3 * (cs->cw - 1 - x), key, 3); x++) ;
            cs->right[y] = x < 255 ? x : 255;
        }
    }
    if (y == cs->h) measure_markers(cs, row, key);
    FreeVec(row);
}

BOOL cardset_load(struct CardSet *cs, CONST_STRPTR path, struct Screen *scr)
{
    struct BitMapHeader *bmhd = NULL;
    struct BitMap *bm = NULL;

    memset(cs, 0, sizeof(*cs));
    cs->dto = NewDTObject((APTR)path,
                          DTA_GroupID, GID_PICTURE,
                          PDTA_Remap, TRUE,
                          PDTA_Screen, (ULONG)scr,
                          PDTA_DestMode, PMODE_V43,
                          PDTA_UseFriendBitMap, TRUE,
                          OBP_Precision, PRECISION_IMAGE,
                          TAG_END);
    if (!cs->dto) return FALSE;
    if (!DoDTMethod(cs->dto, NULL, NULL, DTM_PROCLAYOUT, 0, TRUE)) goto fail;
    GetDTAttrs(cs->dto, PDTA_BitMapHeader, (ULONG)&bmhd, PDTA_DestBitMap, (ULONG)&bm, TAG_END);
    if (!bm) GetDTAttrs(cs->dto, PDTA_BitMap, (ULONG)&bm, TAG_END);
    if (!bm || !bmhd) goto fail;
    cs->bm = bm;
    cs->w = bmhd->bmh_Width;
    cs->h = bmhd->bmh_Height;
    cs->cw = cs->w / 13;
    cs->ch = cs->h / 5;
    if (cs->cw < 8 || cs->ch < 8) goto fail;
    cs->nbacks = 1;
    find_transparency(cs);
    return TRUE;

fail:
    cardset_free(cs);
    return FALSE;
}

void cardset_free(struct CardSet *cs)
{
    if (cs->dto) DisposeDTObject(cs->dto);
    if (cs->rects) FreeVec(cs->rects);
    cs->dto = NULL;
    cs->bm = NULL;
    cs->rects = NULL;
    cs->nrects = cs->maxrects = 0;
    cs->markers = FALSE;
}

/**
 * @brief Draw the first rows of a card, in bands that leave out its
 *        transparent corners.
 * @param cs The card set.
 * @param rp Target.
 * @param col Column in the picture.
 * @param row Row in the picture.
 * @param x Target position.
 * @param y Target position.
 * @param rows Rows to draw (at most the card height).
 */
static void draw_rows(const struct CardSet *cs, struct RastPort *rp, int col, int row, int x, int y, int rows)
{
    int sx = col * cs->cw, sy = row * cs->ch, r = 0, n = cs->ch < CS_MAXHEIGHT ? cs->ch : CS_MAXHEIGHT;

    if (rows < n) n = rows;

    /* bands of rows with the same transparent ends */
    while (r < n) {
        int l = cs->left[r], rt = cs->right[r], k = r + 1;
        while (k < n && cs->left[k] == l && cs->right[k] == rt) k++;
        if (l + rt < cs->cw)
            BltBitMapRastPort(cs->bm, sx + l, sy + r, rp, x + l, y + r, cs->cw - l - rt, k - r, 0xc0);
        r = k;
    }
}

void cardset_draw(const struct CardSet *cs, struct RastPort *rp, int col, int row, int x, int y)
{
    draw_rows(cs, rp, col, row, x, y, cs->ch);
}

void cardset_draw_top(const struct CardSet *cs, struct RastPort *rp, int col, int row, int x, int y, int visible)
{
    int corner = 0;
    /* the card above lets the rows of its top corners through */
    while (corner < cs->ch && corner < CS_MAXHEIGHT && (cs->left[corner] || cs->right[corner])) corner++;
    draw_rows(cs, rp, col, row, x, y, visible + corner);
}

void cardset_draw_cell(const struct CardSet *cs, struct RastPort *rp, int col, int row, int x, int y)
{
    int sx = col * cs->cw, sy = row * cs->ch, m = col - CS_SLOT, i;

    if (row != 4 || m < 0 || m >= CS_MARKERS || !cs->markers) {
        BltBitMapRastPort(cs->bm, sx, sy, rp, x, y, cs->cw, cs->ch, 0xc0);
        return;
    }
    for (i = 0; i < cs->count[m]; i++) {
        const struct CsRect *r = cs->rects + cs->first[m] + i;
        BltBitMapRastPort(cs->bm, sx + r->x, sy + r->y, rp, x + r->x, y + r->y, r->w, r->h, 0xc0);
    }
}
