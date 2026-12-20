/**
 * @file backdrop.c
 * @brief Loading and tiling the picture of the table.
 *
 * The picture is remapped by picture.datatype in V43 mode, like a card
 * set (see cardset.c), so it fits planar and RTG screens. On a screen
 * with few free pens the datatype maps it to the nearest colours.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <exec/types.h>
#include <datatypes/datatypes.h>
#include <datatypes/pictureclass.h>
#include <graphics/gfx.h>

#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/datatypes.h>

#include <string.h>

#include "backdrop.h"

/** Size the tile is widened to, about (a multiple of the picture). */
#define TILE 256

BOOL backdrop_load(struct Backdrop *b, CONST_STRPTR path, struct Screen *scr)
{
    struct BitMapHeader *bmhd = NULL;
    struct BitMap *bm = NULL, *big;
    struct BitMap *friend = scr->RastPort.BitMap;
    WORD w, h, nx, ny, x, y;

    memset(b, 0, sizeof(*b));
    b->dto = NewDTObject((APTR)path,
                         DTA_GroupID, GID_PICTURE,
                         PDTA_Remap, TRUE,
                         PDTA_Screen, (ULONG)scr,
                         PDTA_DestMode, PMODE_V43,
                         PDTA_UseFriendBitMap, TRUE,
                         OBP_Precision, PRECISION_IMAGE,
                         TAG_END);
    if (!b->dto) return FALSE;
    if (!DoDTMethod(b->dto, NULL, NULL, DTM_PROCLAYOUT, 0, TRUE)) goto fail;
    GetDTAttrs(b->dto, PDTA_BitMapHeader, (ULONG)&bmhd, PDTA_DestBitMap, (ULONG)&bm, TAG_END);
    if (!bm) GetDTAttrs(b->dto, PDTA_BitMap, (ULONG)&bm, TAG_END);
    if (!bm || !bmhd || bmhd->bmh_Width < 1 || bmhd->bmh_Height < 1) goto fail;
    w = bmhd->bmh_Width;
    h = bmhd->bmh_Height;
    b->bm = bm;
    b->w = w;
    b->h = h;

    /* repeat a small picture into a bigger tile */
    nx = w < TILE ? TILE / w : 1;
    ny = h < TILE ? TILE / h : 1;
    if (nx * ny > 1 &&
        (big = AllocBitMap(nx * w, ny * h, GetBitMapAttr(friend, BMA_DEPTH), BMF_MINPLANES, friend))) {
        for (y = 0; y < ny; y++)
            for (x = 0; x < nx; x++) BltBitMap(bm, 0, 0, big, x * w, y * h, w, h, 0xc0, 0xff, NULL);
        WaitBlit();
        b->bm = big;
        b->own = TRUE;
        b->w = nx * w;
        b->h = ny * h;
    }
    return TRUE;

fail:
    backdrop_free(b);
    return FALSE;
}

void backdrop_free(struct Backdrop *b)
{
    if (b->own && b->bm) {
        WaitBlit();
        FreeBitMap(b->bm);
    }
    if (b->dto) DisposeDTObject(b->dto);
    memset(b, 0, sizeof(*b));
}

void backdrop_fill(const struct Backdrop *b, struct RastPort *rp, LONG x0, LONG y0, LONG x1, LONG y1)
{
    LONG x, y, sx, sy, w, h;

    for (y = y0; y <= y1; y += h) {
        sy = y % b->h;
        h = b->h - sy;
        if (h > y1 - y + 1) h = y1 - y + 1;
        for (x = x0; x <= x1; x += w) {
            sx = x % b->w;
            w = b->w - sx;
            if (w > x1 - x + 1) w = x1 - x + 1;
            BltBitMapRastPort(b->bm, sx, sy, rp, x, y, w, h, 0xc0);
        }
    }
}
