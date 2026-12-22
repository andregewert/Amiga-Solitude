/**
 * @file view.c
 * @brief The game window: drawing the table and handling the mouse.
 *
 * The table is drawn into an off-screen bitmap ("scene", a friend of the
 * window's bitmap) and blitted to the simple refresh window, so nothing
 * flickers and refreshing is a single blit. While cards are dragged,
 * "scene" holds the table without them and "work" what is shown: each
 * pointer move copies the area of the old and new position from scene
 * to work, draws the dragged cards into work and blits that area to the
 * window. The pile the cards would land on gets a frame; when it changes,
 * everything is drawn again. Both bitmaps carry a layer, which clips all drawing to them;
 * each layer needs a Layer_Info of its own (see alloc_buffers()).
 *
 * Only what changed is drawn again: view_redraw() compares every pile
 * with what was drawn of it last time (struct DrawnPile: its cards, the
 * cards left out while dragging or flying, its position and fan steps)
 * and the frames of selection and target. The areas of the piles that
 * differ, old and new, are merged into a few disjoint rectangles; scene
 * gets a clip region of them, the table is filled and every pile that
 * touches them is drawn (the layer clips the rest), and only these
 * rectangles are blitted to work and to the window. A move usually
 * touches two piles, so on graphics boards behind a slow bus (Zorro II,
 * PCMCIA) far fewer blits cross it. Everything is drawn after new
 * buffers, a new card set, table picture, pens, back or rules, and after the win animation, which draws into work.
 * Cards under a fan going down are drawn only as far as they show
 * (cardset_draw_top()).
 *
 * The table is the table pen or a picture (v->backdrop, tiled from the
 * top left corner of the buffer, see fill_table()). Cards leave out their
 * transparent corners and markers draw only their opaque pixels, so
 * both show the table below them, whatever it is.
 *
 * Mouse: a press on a card that may be taken starts a drag after the
 * pointer moved a few pixels; otherwise the release is a click. A click
 * first completes a selection (click, click), then is passed to
 * game_click() (stock, Gaps), and else selects the card. A double click
 * goes to game_dblclick() (to the foundation, remove a king).
 *
 * Moves that are not dragged fly: view_begin_change() keeps a copy of
 * the piles and the layout, view_end_change() compares them with the
 * new state, draws "scene" without the cards that arrived somewhere
 * (hide[]) and moves those cards over it frame by frame in "work".
 *
 * The win animation (view_celebrate()) draws straight into "work" and
 * leaves "scene" alone, so the trail is gone with the next redraw. It
 * waits for the display (WaitTOF()) after each step of a card and reads
 * the window's messages itself while it runs.
 *

 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <exec/types.h>
#include <intuition/intuition.h>
#include <graphics/gfx.h>
#include <graphics/layers.h>
#include <graphics/clip.h>
#include <graphics/regions.h>
#include <intuition/screens.h>

#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/layers.h>

#include <string.h>

#include "solitude.h"
#include "view.h"
#include "sound.h"

/** Pixels the pointer must move before a press becomes a drag. */
#define DRAG_START 3

/**
 * @brief Largest difference of a pen from the colour asked for in any of
 *        red, green and blue (0-255 each) that view_obtain_colour()
 *        accepts for the nearest pen.
 *
 * Per channel, not summed: a dark grey 333333 for the green 006A2A is
 * only 115 off in sum, but 55 in green, and looks wrong.
 */
#define MAXCOLOURDIFF 48

/**
 * @brief Expand 8 bits of colour to the 32 bits ObtainBestPen() wants.

 * @param c The colour, 0-255.
 * @return The 32-bit value.
 */
static ULONG c32(ULONG c)
{
    c &= 0xff;
    return c << 24 | c << 16 | c << 8 | c;
}

LONG view_obtain_colour(struct Screen *scr, ULONG rgb, BOOL *own)
{
    struct ColorMap *cm = scr->ViewPort.ColorMap;
    /* the exact colour if a free pen is left, else the nearest one: with
     * PRECISION_IMAGE alone, a colour close to one already on the screen
     * gets that pen instead of a new one                                */
    LONG pen = ObtainBestPen(cm, c32(rgb >> 16), c32(rgb >> 8), c32(rgb),
                             OBP_Precision, PRECISION_EXACT, OBP_FailIfBad, TRUE, TAG_END);
    if (pen == -1) {
        pen = ObtainBestPen(cm, c32(rgb >> 16), c32(rgb >> 8), c32(rgb),
                            OBP_Precision, PRECISION_IMAGE, TAG_END);
        /* the nearest colour may be far off on a screen with few colours
         * (black for a green table): then rather pen 0, the grey of the
         * Workbench                                                      */
        if (pen != -1) {
            ULONG c[3];
            LONG d = 0, i;
            GetRGB32(cm, pen, 1, c);
            for (i = 0; i < 3; i++) {
                LONG diff = (LONG)(c[i] >> 24) - (LONG)((rgb >> (16 - 8 * i)) & 0xff);
                if (diff < 0) diff = -diff;
                if (diff > d) d = diff;
            }

            if (d > MAXCOLOURDIFF) {
                ReleasePen(cm, pen);
                pen = -1;
            }
        }
    }
    *own = pen != -1;
    return *own ? pen : 0;
}

void view_pens(struct GameView *v, struct Screen *scr, ULONG table, ULONG select)
{
    v->scr = scr;
    v->tablepen = view_obtain_colour(scr, table, &v->own_table);
    v->selpen = view_obtain_colour(scr, select, &v->own_sel);
    if (!v->own_sel) v->selpen = 2;
}

void view_release_pens(struct GameView *v)
{
    struct ColorMap *cm;
    if (!v->scr) return;
    cm = v->scr->ViewPort.ColorMap;
    if (v->own_table) ReleasePen(cm, v->tablepen);
    if (v->own_sel) ReleasePen(cm, v->selpen);
    v->own_table = v->own_sel = FALSE;
}

/**
 * @brief Width of the left and right window borders together.
 * @param v The view (window or screen set).
 * @return The width.
 */
static WORD border_w(const struct GameView *v)
{
    if (v->win) return v->win->BorderLeft + v->win->BorderRight;
    return v->scr->WBorLeft + v->scr->WBorRight + 14;    /* right border with the size gadget at most */
}

/**
 * @brief Height of the top and bottom window borders together.
 * @param v The view (window or screen set).
 * @return The height (estimated before the window is open).
 */
static WORD border_h(const struct GameView *v)
{
    if (v->win) return v->win->BorderTop + v->win->BorderBottom;
    return v->scr->WBorTop + v->scr->Font->ta_YSize + 1 + 11;   /* title bar, size gadget */
}

/**
 * @brief Height of the status bar: the screen font, two lines on top
 *        and a pixel of space above and below the text.
 * @param scr The screen.
 * @return The height.
 */
static WORD status_height(const struct Screen *scr)
{
    return scr->RastPort.Font->tf_YSize + 5;
}

/**
 * @brief Compute the size limits of a game with a card set.
 * @param v The view.
 * @param g The game.
 * @param cs The card set.
 * @param[out] prefw Preferred table width.
 * @param[out] prefh Preferred table height.
 */
static void compute_limits(struct GameView *v, const struct Game *g, const struct CardSet *cs,
                           int *prefw, int *prefh)
{
    int minw, minh, maxw;
    layout_init(&v->lay, g->r, cs->cw, cs->ch);
    layout_sizes(&v->lay, &minw, &minh, prefw, prefh, &maxw);
    v->status_h = status_height(v->scr);
    *prefh += v->status_h;
    v->minw = minw;
    v->minh = minh + v->status_h;
    v->maxw = maxw;
}

BOOL view_fits(struct GameView *v, const struct Game *g, const struct CardSet *cs)
{
    struct Layout l;
    int minw, minh, prefw, prefh, maxw;
    layout_init(&l, g->r, cs->cw, cs->ch);
    layout_sizes(&l, &minw, &minh, &prefw, &prefh, &maxw);
    minh += status_height(v->scr);
    return minw + border_w(v) <= v->scr->Width && minh + border_h(v) <= v->scr->Height - v->scr->BarHeight - 1;
}

/**
 * @brief Pass the size limits to Intuition.
 * @param v The view (window open).
 */
static void apply_limits(struct GameView *v)
{
    WORD bw = border_w(v), bh = border_h(v);
    WORD maxw = v->maxw + bw;
    if (maxw > v->scr->Width) maxw = v->scr->Width;
    if (maxw < v->minw + bw) maxw = v->minw + bw;
    WindowLimits(v->win, v->minw + bw, v->minh + bh, maxw, v->scr->Height);
}

/**
 * @brief Free the off-screen buffers and their layers.
 * @param v The view.
 */
static void free_buffers(struct GameView *v)
{
    if (v->wlayer) InstallClipRegion(v->wlayer, NULL);
    if (v->clip) DisposeRegion(v->clip);
    v->clip = NULL;
    if (v->slayer) DeleteLayer(0, v->slayer);
    if (v->wlayer) DeleteLayer(0, v->wlayer);
    v->slayer = v->wlayer = NULL;
    if (v->scene) FreeBitMap(v->scene);
    if (v->work) FreeBitMap(v->work);
    v->scene = v->work = NULL;
    v->bw = v->bh = 0;
    v->drawn_valid = FALSE;         /* new buffers may get the same address */
}

/**
 * @brief Allocate the buffers for the window's inner size.
 * @param v The view.
 * @return TRUE on success.
 */
static BOOL alloc_buffers(struct GameView *v)
{
    struct BitMap *friend = v->win->RPort->BitMap;
    ULONG depth = GetBitMapAttr(friend, BMA_DEPTH);
    WORD w = v->win->Width - border_w(v), h = v->win->Height - border_h(v);

    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (v->scene && w == v->bw && h == v->bh) return TRUE;
    free_buffers(v);
    /* one Layer_Info per bitmap: layers of one Layer_Info share a display,
     * so the layer on work would hide the one on scene completely, and a
     * LAYERSIMPLE layer drops all drawing in its hidden parts            */
    if (!v->sli && !(v->sli = NewLayerInfo())) return FALSE;
    if (!v->wli && !(v->wli = NewLayerInfo())) return FALSE;
    if (!(v->scene = AllocBitMap(w, h, depth, BMF_MINPLANES, friend)) ||
        !(v->work = AllocBitMap(w, h, depth, BMF_MINPLANES, friend)) ||
        !(v->slayer = CreateUpfrontLayer(v->sli, v->scene, 0, 0, w - 1, h - 1, LAYERSIMPLE, NULL)) ||
        !(v->wlayer = CreateUpfrontLayer(v->wli, v->work, 0, 0, w - 1, h - 1, LAYERSIMPLE, NULL))) {
        free_buffers(v);
        return FALSE;
    }
    v->bw = w;
    v->bh = h;
    /* dragged cards are drawn into work: keep them off the status bar */
    if ((v->clip = NewRegion())) {
        struct Rectangle rc;
        rc.MinX = 0;
        rc.MinY = 0;
        rc.MaxX = w - 1;
        rc.MaxY = h - v->status_h - 1 > 0 ? h - v->status_h - 1 : 0;
        OrRectRegion(v->clip, &rc);
        InstallClipRegion(v->wlayer, v->clip);
    }
    return TRUE;
}

/**
 * @brief Fill a rectangle with the table: the picture, else the pen.
 * @param v The view.
 * @param rp Target.
 * @param x0 Left edge.
 * @param y0 Top edge.
 * @param x1 Right edge, inclusive.
 * @param y1 Bottom edge, inclusive.
 */
static void fill_table(struct GameView *v, struct RastPort *rp, LONG x0, LONG y0, LONG x1, LONG y1)
{
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 < x0 || y1 < y0) return;
    if (v->backdrop) backdrop_fill(v->backdrop, rp, x0, y0, x1, y1);
    else {
        SetAPen(rp, v->tablepen);
        RectFill(rp, x0, y0, x1, y1);
    }
}

/**
 * @brief Draw a card face up or down.
 * @param v The view.
 * @param rp Target.
 * @param card The card.
 * @param x Position.
 * @param y Position.
 */
static void draw_card(struct GameView *v, struct RastPort *rp, unsigned char card, int x, int y)
{
    if (card & CARD_UP) cardset_draw(v->cs, rp, CARD_RANK(card) - 1, CARD_SUIT(card), x, y);
    else cardset_draw(v->cs, rp, CS_BACKCOL(v->back < v->cs->nbacks ? v->back : 0), 4, x, y);
}

/**
 * @brief Draw a pile (without the cards being dragged from it).
 * @param v The view.
 * @param rp Target.
 * @param i The pile.
 */
static void draw_pile(struct GameView *v, struct RastPort *rp, int i)
{
    const struct PileRule *pr = &v->g->r->piles[i];
    const struct Pile *p = &v->g->p[i];
    int n = p->n, start = 0, k, x, y;

    if (v->dragging && i == v->press_pile) n = v->press_index;
    if (v->hiding && v->hide[i] < n) n = v->hide[i];
    if (!n) {
        int cell = CS_SLOT;
        if (pr->type == PT_PYRAMID) return;
        if (pr->type == PT_STOCK) cell = game_redeals_left(v->g) ? CS_REDEAL : CS_NOREDEAL;
        else if (pr->type == PT_FOUNDATION && pr->base == 1) cell = CS_FOUNDATION;
        cardset_draw_cell(v->cs, rp, cell, 4, v->lay.x[i], v->lay.y[i]);
        return;
    }
    if (pr->fan == FAN_NONE) start = n - 1;
    else if (pr->fan == FAN_RIGHT) {
        int first = pr->show && p->n > pr->show ? p->n - pr->show : 0;
        start = first < n ? first : n - 1;
    }
    /* a stack: below the cards drawn, the last card of each lower edge */
    if (pr->stack && pr->fan != FAN_DOWN) {
        int e;
        for (e = 1; e <= STACK_EDGES && e * pr->stack <= start; e++) {
            layout_card_pos(&v->lay, v->g, i, e * pr->stack - 1, &x, &y);
            draw_card(v, rp, p->c[e * pr->stack - 1], x, y);
        }
    }
    for (k = start; k < n; k++) {
        layout_card_pos(&v->lay, v->g, i, k, &x, &y);
        if (pr->fan == FAN_DOWN && k < n - 1) {
            /* covered by the next card: only its top shows */
            int nx, ny;
            unsigned char c = p->c[k];
            layout_card_pos(&v->lay, v->g, i, k + 1, &nx, &ny);
            if (c & CARD_UP) cardset_draw_top(v->cs, rp, CARD_RANK(c) - 1, CARD_SUIT(c), x, y, ny - y);
            else cardset_draw_top(v->cs, rp, CS_BACKCOL(v->back < v->cs->nbacks ? v->back : 0), 4, x, y, ny - y);
        } else
            draw_card(v, rp, p->c[k], x, y);
    }
}

/**
 * @brief Draw the dragged cards.
 * @param v The view.
 * @param rp Target.
 * @param x Position of the lowest dragged card.
 * @param y Position of the lowest dragged card.
 */
static void draw_dragged(struct GameView *v, struct RastPort *rp, int x, int y)
{
    const struct Pile *p = &v->g->p[v->press_pile];
    int k, x0, y0, cx, cy;
    layout_card_pos(&v->lay, v->g, v->press_pile, v->press_index, &x0, &y0);
    for (k = v->press_index; k < p->n; k++) {
        layout_card_pos(&v->lay, v->g, v->press_pile, k, &cx, &cy);
        draw_card(v, rp, p->c[k], x + cx - x0, y + cy - y0);
    }
}

/**
 * @brief Draw a frame two pixels wide in the selection pen.
 * @param v The view.
 * @param rp Target.
 * @param x0 Left edge.
 * @param y0 Top edge.
 * @param x1 Right edge.
 * @param y1 Bottom edge.
 */
static void draw_frame(struct GameView *v, struct RastPort *rp, int x0, int y0, int x1, int y1)
{
    int i;
    SetAPen(rp, v->selpen);
    for (i = 0; i < 2; i++) {
        Move(rp, x0 + i, y0 + i);
        Draw(rp, x1 - i, y0 + i);
        Draw(rp, x1 - i, y1 - i);
        Draw(rp, x0 + i, y1 - i);
        Draw(rp, x0 + i, y0 + i);
    }
}

/**
 * @brief Frame around the selected cards.
 * @param v The view.
 * @param rp Target.
 */
static void draw_selection(struct GameView *v, struct RastPort *rp)
{
    int x0, y0, x1, y1;
    if (v->sel_pile < 0 || v->sel_index >= v->g->p[v->sel_pile].n) return;
    layout_card_pos(&v->lay, v->g, v->sel_pile, v->sel_index, &x0, &y0);
    layout_card_pos(&v->lay, v->g, v->sel_pile, v->g->p[v->sel_pile].n - 1, &x1, &y1);
    draw_frame(v, rp, x0, y0, x1 + v->cs->cw - 1, y1 + v->cs->ch - 1);
}

/**
 * @brief Frame around the top card (or the empty place) of the pile the
 *        dragged cards would be dropped on, or of the pile of a hint.
 * @param v The view.
 * @param rp Target.
 */
static void draw_target(struct GameView *v, struct RastPort *rp)
{
    int x, y, t = v->dragging ? v->drop_target : v->hint_target;
    if (t < 0) return;
    layout_card_pos(&v->lay, v->g, t, v->g->p[t].n - 1, &x, &y);
    draw_frame(v, rp, x, y, x + v->cs->cw - 1, y + v->cs->ch - 1);
}

/**
 * @brief Draw the status bar at the bottom of the scene buffer.
 * @param v The view.
 */
static void draw_status(struct GameView *v)
{
    struct RastPort *rp = v->slayer->rp;
    UWORD *pens = v->dri ? v->dri->dri_Pens : NULL;
    int y = v->bh - v->status_h, base, room, n, lw = 0;
    struct TextExtent te;

    if (y < 0) return;
    SetFont(rp, v->scr->RastPort.Font);
    SetDrMd(rp, JAM1);
    SetAPen(rp, pens ? pens[BACKGROUNDPEN] : 0);
    RectFill(rp, 0, y, v->bw - 1, v->bh - 1);
    SetAPen(rp, pens ? pens[SHADOWPEN] : 1);
    Move(rp, 0, y);
    Draw(rp, v->bw - 1, y);
    SetAPen(rp, pens ? pens[SHINEPEN] : 2);
    Move(rp, 0, y + 1);
    Draw(rp, v->bw - 1, y + 1);
    SetAPen(rp, pens ? pens[TEXTPEN] : 1);
    base = y + 3 + rp->Font->tf_Baseline;
    room = v->bw - 8;
    /* the right text first: it is short and should stay complete */
    if ((n = strlen(v->status_right))) {
        n = TextFit(rp, (STRPTR)v->status_right, n, &te, NULL, 1, room, 32767);
        lw = te.te_Width;
        Move(rp, v->bw - 4 - lw, base);
        Text(rp, (STRPTR)v->status_right, n);
    }
    room -= lw + (lw ? 12 : 0);
    if ((n = strlen(v->status_left)) && room > 0) {
        n = TextFit(rp, (STRPTR)v->status_left, n, &te, NULL, 1, room, 32767);
        Move(rp, 4, base);
        Text(rp, (STRPTR)v->status_left, n);
    }
}

/** Most rectangles an update collects (old and new area of every pile, frames, overlay). */
#define MAXRECTS (2 * MAXPILES + 8)

/** Rectangles to draw again, disjoint, end inclusive. */
struct RectList {
    int n;                          /**< used */
    struct Rect r[MAXRECTS];        /**< the rectangles */
};

/** An empty rectangle (x1 < x0). */
static const struct Rect no_rect = { 0, 0, -1, -1 };

/**
 * @brief Do two rectangles overlap or touch?
 * @param a One.
 * @param b The other.
 * @return Non-zero if so.
 */
static int rects_meet(const struct Rect *a, const struct Rect *b)
{
    return a->x0 <= b->x1 + 1 && b->x0 <= a->x1 + 1 && a->y0 <= b->y1 + 1 && b->y0 <= a->y1 + 1;
}

/**
 * @brief Add a rectangle, clipped to the buffer; rectangles that meet are
 *        merged into their bounding box, so the list stays disjoint.
 *
 * When the list is full, everything collapses into one bounding box.
 *
 * @param v The view (buffer size).
 * @param l The list.
 * @param rc The rectangle; empty ones are ignored.
 */
static void add_rect(const struct GameView *v, struct RectList *l, const struct Rect *rc)
{
    struct Rect a = *rc;
    int i;

    if (a.x0 < 0) a.x0 = 0;
    if (a.y0 < 0) a.y0 = 0;
    if (a.x1 > v->bw - 1) a.x1 = v->bw - 1;
    if (a.y1 > v->bh - 1) a.y1 = v->bh - 1;
    if (a.x1 < a.x0 || a.y1 < a.y0) return;
    for (i = 0; i < l->n;)
        if (rects_meet(&a, &l->r[i])) {
            if (l->r[i].x0 < a.x0) a.x0 = l->r[i].x0;
            if (l->r[i].y0 < a.y0) a.y0 = l->r[i].y0;
            if (l->r[i].x1 > a.x1) a.x1 = l->r[i].x1;
            if (l->r[i].y1 > a.y1) a.y1 = l->r[i].y1;
            l->r[i] = l->r[--l->n];
            i = 0;                  /* the bigger box may meet others now */
        } else
            i++;
    if (l->n == MAXRECTS) {
        for (i = 0; i < l->n; i++) {
            if (l->r[i].x0 < a.x0) a.x0 = l->r[i].x0;
            if (l->r[i].y0 < a.y0) a.y0 = l->r[i].y0;
            if (l->r[i].x1 > a.x1) a.x1 = l->r[i].x1;
            if (l->r[i].y1 > a.y1) a.y1 = l->r[i].y1;
        }
        l->n = 0;
    }
    l->r[l->n++] = a;
}

/**
 * @brief Note how a pile is drawn now: cards, place marker, area.
 *
 * Follows draw_pile(): dragged cards and cards in flight are left out.
 *
 * @param v The view.
 * @param i The pile.
 * @param[out] d What is drawn.
 */
static void pile_state(struct GameView *v, int i, struct DrawnPile *d)
{
    const struct PileRule *pr = &v->g->r->piles[i];
    const struct Pile *p = &v->g->p[i];
    int n = p->n, x, y;

    if (v->dragging && i == v->press_pile) n = v->press_index;
    if (v->hiding && v->hide[i] < n) n = v->hide[i];
    d->n = n;
    d->total = p->n;
    d->x = v->lay.x[i];
    d->y = v->lay.y[i];
    d->up = v->lay.up[i];
    d->down = v->lay.down[i];
    d->cell = -1;
    if (n) memcpy(d->c, p->c, n);
    else if (pr->type != PT_PYRAMID)
        d->cell = pr->type == PT_STOCK ? (game_redeals_left(v->g) ? CS_REDEAL : CS_NOREDEAL)
                : pr->type == PT_FOUNDATION && pr->base == 1 ? CS_FOUNDATION : CS_SLOT;
    /* the positions of a pile grow in one direction: first and last card */
    d->rc.x0 = d->x;
    d->rc.y0 = d->y;
    d->rc.x1 = d->x + v->cs->cw - 1;
    d->rc.y1 = d->y + v->cs->ch - 1;
    if (n > 1) {
        layout_card_pos(&v->lay, v->g, i, n - 1, &x, &y);
        if (x < d->rc.x0) d->rc.x0 = x;
        if (y < d->rc.y0) d->rc.y0 = y;
        if (x + v->cs->cw - 1 > d->rc.x1) d->rc.x1 = x + v->cs->cw - 1;
        if (y + v->cs->ch - 1 > d->rc.y1) d->rc.y1 = y + v->cs->ch - 1;
    }
}

/**
 * @brief Has a pile changed since it was drawn?
 * @param a As drawn.
 * @param b As it is now.
 * @return Non-zero if it must be drawn again.
 */
static int pile_changed(const struct DrawnPile *a, const struct DrawnPile *b)
{
    return a->n != b->n || a->total != b->total || a->cell != b->cell || a->x != b->x || a->y != b->y ||
           a->up != b->up || a->down != b->down || memcmp(a->c, b->c, b->n);
}

/**
 * @brief The selection frame as draw_selection() draws it.
 * @param v The view.
 * @param[out] rc Its area, empty if there is none.
 */
static void selection_rect(struct GameView *v, struct Rect *rc)
{
    int x0, y0, x1, y1;
    *rc = no_rect;
    if (v->sel_pile < 0 || v->sel_index >= v->g->p[v->sel_pile].n) return;
    layout_card_pos(&v->lay, v->g, v->sel_pile, v->sel_index, &x0, &y0);
    layout_card_pos(&v->lay, v->g, v->sel_pile, v->g->p[v->sel_pile].n - 1, &x1, &y1);
    rc->x0 = x0;
    rc->y0 = y0;
    rc->x1 = x1 + v->cs->cw - 1;
    rc->y1 = y1 + v->cs->ch - 1;
}

/**
 * @brief The target frame as draw_target() draws it.
 * @param v The view.
 * @param[out] rc Its area, empty if there is none.
 */
static void target_rect(struct GameView *v, struct Rect *rc)
{
    int x, y, t = v->dragging ? v->drop_target : v->hint_target;
    *rc = no_rect;
    if (t < 0) return;
    layout_card_pos(&v->lay, v->g, t, v->g->p[t].n - 1, &x, &y);
    rc->x0 = x;
    rc->y0 = y;
    rc->x1 = x + v->cs->cw - 1;
    rc->y1 = y + v->cs->ch - 1;
}

/**
 * @brief Are two rectangles the same (both empty counts as the same)?
 * @param a One.
 * @param b The other.
 * @return Non-zero if so.
 */
static int same_rect(const struct Rect *a, const struct Rect *b)
{
    if (a->x1 < a->x0 && b->x1 < b->x0) return 1;
    return a->x0 == b->x0 && a->y0 == b->y0 && a->x1 == b->x1 && a->y1 == b->y1;
}

/**
 * @brief Draw into scene what changed since the last update.
 *
 * Collects the old and new areas of the piles that changed and of
 * changed frames, fills them with the table and draws the piles and
 * frames over them under a clip region. Draws everything, status bar
 * included, when drawn_valid is FALSE or anything the whole table
 * depends on has changed. Expects layout_arrange() done.
 *
 * @param v The view.
 * @param[out] l The rectangles drawn (in buffer coordinates).
 */
static void update_scene(struct GameView *v, struct RectList *l)
{
    static struct DrawnPile now;
    struct RastPort *rp = v->slayer->rp;
    struct Region *rg = NULL;
    struct Rect sel, tgt;
    int i, k, np = v->g->r->npiles, th = v->bh - v->status_h;
    BOOL all;

    l->n = 0;
    all = !v->drawn_valid || v->drawn_cs != v->cs || v->drawn_bm != v->cs->bm || v->drawn_rules != v->g->r ||
          v->drawn_scene != v->scene || v->drawn_table != v->tablepen || v->drawn_selpen != v->selpen ||
          v->drawn_back != v->back || v->drawn_backdrop != v->backdrop ||
          (v->backdrop && v->drawn_backdrop_bm != v->backdrop->bm);
    selection_rect(v, &sel);
    target_rect(v, &tgt);
    if (!all) {
        for (i = 0; i < np; i++) {
            pile_state(v, i, &now);
            if (pile_changed(&v->drawn[i], &now)) {
                add_rect(v, l, &v->drawn[i].rc);
                add_rect(v, l, &now.rc);
            }
            v->drawn[i] = now;
        }
        if (!same_rect(&sel, &v->drawn_sel)) {
            add_rect(v, l, &v->drawn_sel);
            add_rect(v, l, &sel);
        }
        if (!same_rect(&tgt, &v->drawn_target)) {
            add_rect(v, l, &v->drawn_target);
            add_rect(v, l, &tgt);
        }
        /* frames that did not change are drawn again where the clip region
         * lets them, the rest of them is still in scene                  */
        if (!l->n) return;
        /* the status bar is not part of a partial update */
        for (k = 0; k < l->n; k++)
            if (l->r[k].y1 > th - 1) l->r[k].y1 = th - 1;
        if ((rg = NewRegion())) {
            for (k = 0; k < l->n; k++) {
                struct Rectangle r;
                if (l->r[k].y1 < l->r[k].y0) continue;
                r.MinX = l->r[k].x0;
                r.MinY = l->r[k].y0;
                r.MaxX = l->r[k].x1;
                r.MaxY = l->r[k].y1;
                OrRectRegion(rg, &r);
            }
            InstallClipRegion(v->slayer, rg);
        } else
            all = TRUE;             /* no region: draw everything */
    }
    if (all) {
        struct Rect whole;
        whole.x0 = 0;
        whole.y0 = 0;
        whole.x1 = v->bw - 1;
        whole.y1 = v->bh - 1;
        l->n = 0;
        add_rect(v, l, &whole);
        for (i = 0; i < np; i++) pile_state(v, i, &v->drawn[i]);
    }
    if (all) fill_table(v, rp, 0, 0, v->bw - 1, th - 1);
    else
        for (k = 0; k < l->n; k++) fill_table(v, rp, l->r[k].x0, l->r[k].y0, l->r[k].x1, l->r[k].y1);
    for (i = 0; i < np; i++) {
        BOOL touch = all;
        for (k = 0; k < l->n && !touch; k++) touch = rects_meet(&v->drawn[i].rc, &l->r[k]);
        if (touch) draw_pile(v, rp, i);
    }
    draw_selection(v, rp);
    draw_target(v, rp);
    if (all) draw_status(v);
    if (rg) {
        InstallClipRegion(v->slayer, NULL);
        DisposeRegion(rg);
    }
    v->drawn_sel = sel;
    v->drawn_target = tgt;
    v->drawn_cs = v->cs;
    v->drawn_bm = v->cs->bm;
    v->drawn_rules = v->g->r;
    v->drawn_scene = v->scene;
    v->drawn_table = v->tablepen;
    v->drawn_backdrop = v->backdrop;
    v->drawn_backdrop_bm = v->backdrop ? v->backdrop->bm : NULL;
    v->drawn_selpen = v->selpen;
    v->drawn_back = v->back;
    v->drawn_valid = TRUE;
}

/**
 * @brief Blit an area of the work buffer to the window.
 * @param v The view.
 * @param x Area, buffer coordinates.
 * @param y Area.
 * @param w Area.
 * @param h Area.
 */
static void show(struct GameView *v, int x, int y, int w, int h)
{
    if (w > 0 && h > 0)
        BltBitMapRastPort(v->work, x, y, v->win->RPort, v->win->BorderLeft + x, v->win->BorderTop + y, w, h, 0xc0);
}

void view_status(struct GameView *v, const char *left, const char *right)
{
    strncpy(v->status_left, left, sizeof(v->status_left) - 1);
    v->status_left[sizeof(v->status_left) - 1] = 0;
    strncpy(v->status_right, right, sizeof(v->status_right) - 1);
    v->status_right[sizeof(v->status_right) - 1] = 0;
    if (!v->win || !v->scene || v->bh <= v->status_h) return;
    draw_status(v);
    BltBitMap(v->scene, 0, v->bh - v->status_h, v->work, 0, v->bh - v->status_h,
              v->bw, v->status_h, 0xc0, 0xff, NULL);
    show(v, 0, v->bh - v->status_h, v->bw, v->status_h);
}

void view_redraw(struct GameView *v)
{
    static struct RectList l;
    int k;

    /* buffers of the window's size, also should a NEWSIZE have been missed */
    if (!v->win || !alloc_buffers(v)) return;
    layout_arrange(&v->lay, v->g, v->bw, v->bh - v->status_h);
    update_scene(v, &l);
    /* where work still shows dragged cards from before */
    add_rect(v, &l, &v->overlay);
    v->overlay = no_rect;
    if (v->dragging) {
        struct Rect d;
        d.x0 = v->drag_x;
        d.y0 = v->drag_y;
        d.x1 = v->drag_x + v->drag_w - 1;
        d.y1 = v->drag_y + v->drag_h - 1;
        add_rect(v, &l, &d);
        v->overlay = d;
    }
    for (k = 0; k < l.n; k++)
        if (l.r[k].y1 >= l.r[k].y0)
            BltBitMap(v->scene, l.r[k].x0, l.r[k].y0, v->work, l.r[k].x0, l.r[k].y0,
                      l.r[k].x1 - l.r[k].x0 + 1, l.r[k].y1 - l.r[k].y0 + 1, 0xc0, 0xff, NULL);
    if (v->dragging) draw_dragged(v, v->wlayer->rp, v->drag_x, v->drag_y);
    for (k = 0; k < l.n; k++)
        show(v, l.r[k].x0, l.r[k].y0, l.r[k].x1 - l.r[k].x0 + 1, l.r[k].y1 - l.r[k].y0 + 1);
}

void view_newsize(struct GameView *v)
{
    if (v->limits_pending) {
        apply_limits(v);
        v->limits_pending = FALSE;
    }
    if (alloc_buffers(v)) view_redraw(v);
}

void view_refresh(struct GameView *v)
{
    BeginRefresh(v->win);
    if (v->work) show(v, 0, 0, v->bw, v->bh);
    EndRefresh(v->win, TRUE);
    /* the window got another size than the buffers: catch up */
    if (v->win->Width - border_w(v) != v->bw || v->win->Height - border_h(v) != v->bh) view_newsize(v);
}

void view_service(struct GameView *v)
{
    struct IntuiMessage *msg;
    while ((msg = (struct IntuiMessage *)GetMsg(v->win->UserPort))) {
        ULONG class = msg->Class;
        ReplyMsg((struct Message *)msg);
        if (class == IDCMP_REFRESHWINDOW) view_refresh(v);
        else if (class == IDCMP_NEWSIZE || class == IDCMP_CHANGEWINDOW) view_newsize(v);
    }
}

void view_hint(struct GameView *v, int src, int index, int dst)

{
    v->sel_pile = dst >= 0 ? src : -1;
    v->sel_index = index;
    v->hint_target = dst >= 0 ? dst : src;
    view_redraw(v);
}

void view_reset(struct GameView *v)
{
    v->sel_pile = -1;
    v->hint_target = -1;
    v->pressed = v->dragging = FALSE;
    v->click_pile = -1;
}

BOOL view_open(struct GameView *v, struct Screen *scr, struct Game *g, struct CardSet *cs,
               WORD left, WORD top, WORD width, WORD height, struct Menu *menu)
{
    int prefw, prefh;
    WORD w, h, maxh;
    LONG tablepen = v->tablepen, selpen = v->selpen;
    BOOL ownt = v->own_table, owns = v->own_sel, animate = v->animate;
    const struct Backdrop *backdrop = v->backdrop;
    WORD back = v->back;
    char sl[sizeof(v->status_left)], sr[sizeof(v->status_right)];

    strcpy(sl, v->status_left);
    strcpy(sr, v->status_right);
    memset(v, 0, sizeof(*v));
    strcpy(v->status_left, sl);
    strcpy(v->status_right, sr);
    v->scr = scr;
    v->tablepen = tablepen, v->selpen = selpen, v->own_table = ownt, v->own_sel = owns;
    v->animate = animate, v->back = back;    /* set before: the table is drawn below */
    v->backdrop = backdrop;
    v->g = g;
    v->cs = cs;
    v->overlay = no_rect;
    view_reset(v);
    compute_limits(v, g, cs, &prefw, &prefh);
    w = width > 0 ? width : prefw;
    h = height > 0 ? height : prefh;
    if (w > v->maxw) w = v->maxw;
    maxh = scr->Height - scr->BarHeight - 1 - border_h(v);
    if (w > scr->Width - border_w(v)) w = scr->Width - border_w(v);
    if (h > maxh) h = maxh;
    if (w < v->minw) w = v->minw;
    if (h < v->minh) h = v->minh;
    if (left < 0) left = (scr->Width - w - border_w(v)) / 2;
    if (top < 0) top = scr->BarHeight + 1 + (maxh - h) / 2;
    if (left < 0) left = 0;
    if (top < 0) top = 0;

    v->win = OpenWindowTags(NULL,
                            WA_PubScreen, (ULONG)scr,
                            WA_Left, left,
                            WA_Top, top,
                            WA_InnerWidth, w,
                            WA_InnerHeight, h,
                            WA_Title, (ULONG)APPNAME " " VERSION_NUMBER,
                            WA_ScreenTitle, (ULONG)APPNAME " " VERSION_NUMBER,
                            WA_DragBar, TRUE,
                            WA_DepthGadget, TRUE,
                            WA_CloseGadget, TRUE,
                            WA_IconifyGadget, TRUE,     /* V46: IDCMP_CLOSEWINDOW, code 1 */
                            WA_SizeGadget, TRUE,
                            WA_SizeBBottom, TRUE,
                            WA_SimpleRefresh, TRUE,
                            WA_ReportMouse, TRUE,
                            WA_Activate, TRUE,
                            WA_NewLookMenus, TRUE,
                            WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE |
                                      IDCMP_NEWSIZE | IDCMP_CHANGEWINDOW | IDCMP_REFRESHWINDOW | IDCMP_MENUPICK |
                                      IDCMP_INTUITICKS | IDCMP_RAWKEY,
                            TAG_END);
    if (!v->win) return FALSE;
    v->dri = GetScreenDrawInfo(scr);
    if (menu) SetMenuStrip(v->win, menu);
    apply_limits(v);
    if (!alloc_buffers(v)) {
        view_close(v);
        return FALSE;
    }
    view_redraw(v);
    return TRUE;
}

void view_close(struct GameView *v)
{
    free_buffers(v);
    if (v->sli) DisposeLayerInfo(v->sli);
    if (v->wli) DisposeLayerInfo(v->wli);
    v->sli = v->wli = NULL;
    if (v->dri) FreeScreenDrawInfo(v->scr, v->dri);
    v->dri = NULL;
    if (v->win) {
        ClearMenuStrip(v->win);
        CloseWindow(v->win);
    }
    v->win = NULL;
}

void view_set_game(struct GameView *v, struct Game *g, struct CardSet *cs)
{
    int prefw, prefh;
    WORD w, h, maxh, left, top, ow, oh;

    v->g = g;
    v->cs = cs;
    view_reset(v);
    v->drawn_valid = FALSE;     /* other rules may have fewer piles: draw everything */
    compute_limits(v, g, cs, &prefw, &prefh);
    maxh = v->scr->Height - border_h(v);
    w = prefw;
    h = prefh;
    if (w > v->scr->Width - border_w(v)) w = v->scr->Width - border_w(v);
    if (h > maxh) h = maxh;
    if (w < v->minw) w = v->minw;
    if (h < v->minh) h = v->minh;
    ow = w + border_w(v);
    oh = h + border_h(v);
    if (ow == v->win->Width && oh == v->win->Height) {
        apply_limits(v);
        view_newsize(v);
        return;
    }
    /* keep the window on the screen */
    left = v->win->LeftEdge;
    top = v->win->TopEdge;
    if (left + ow > v->scr->Width) left = v->scr->Width - ow;
    if (top + oh > v->scr->Height) top = v->scr->Height - oh;
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    /* the old limits might not allow the new size; the real ones follow
     * with IDCMP_NEWSIZE, or IDCMP_CHANGEWINDOW should Intuition keep
     * the size (a window as big as the screen)                         */
    WindowLimits(v->win, 40, 30, (UWORD)~0, (UWORD)~0);
    v->limits_pending = TRUE;
    ChangeWindowBox(v->win, left, top, ow, oh);
}

/** What a change of the game is measured against for its sound. */
struct Before {
    int found;          /**< cards on foundations */
    int stock;          /**< cards in stocks */
    short redeals;      /**< redeals (Gaps: reshuffles) used */
};

/**
 * @brief Count the cards of piles of one type.
 * @param g The game.
 * @param type #PileType.
 * @return The number.
 */
static int cards_of(const struct Game *g, int type)
{
    int i, n = 0;
    for (i = 0; i < g->r->npiles; i++)
        if (g->r->piles[i].type == type) n += g->p[i].n;
    return n;
}

/**
 * @brief Note the state before a move of the player.
 * @param g The game.
 * @param[out] b The state.
 */
static void before_change(const struct Game *g, struct Before *b)
{
    b->found = cards_of(g, PT_FOUNDATION);
    b->stock = cards_of(g, PT_STOCK);
    b->redeals = g->redeals;
}

/**
 * @brief The sound of a change: a reshuffle (Gaps), cards on a foundation
 *        (Pairs: removed), one card or several dealt from the stock (or
 *        the waste turned over), else cards put on a pile.
 * @param g The game after the change.
 * @param b The state before.
 * @return #SoundId.
 */
static int change_sound(const struct Game *g, const struct Before *b)
{
    int n;
    if (g->r->engine == ENG_GAPS && g->redeals != b->redeals) return SND_SHUFFLE;
    if (cards_of(g, PT_FOUNDATION) > b->found) return SND_FOUNDATION;
    n = cards_of(g, PT_STOCK);
    if (n == b->stock - 1) return SND_DEAL;
    if (n != b->stock) return SND_DEALMANY;
    return SND_PLACE;
}

/**
 * @brief Play the sound of a change, the stock's and the reshuffle's
 *        before the cards fly, the others when they have landed.
 * @param snd #SoundId from change_sound().
 * @param landed FALSE before view_end_change(), TRUE after it.
 */
static void play_change(int snd, BOOL landed)
{
    BOOL early = snd == SND_DEAL || snd == SND_DEALMANY || snd == SND_SHUFFLE;
    if (early != landed) sound_play(snd);
}

/**
 * @brief Start dragging the pressed cards.
 * @param v The view.
 */
static void start_drag(struct GameView *v)
{
    const struct Pile *p = &v->g->p[v->press_pile];
    int x0, y0, x1, y1;
    layout_card_pos(&v->lay, v->g, v->press_pile, v->press_index, &x0, &y0);
    layout_card_pos(&v->lay, v->g, v->press_pile, p->n - 1, &x1, &y1);
    v->dragging = TRUE;
    v->sel_pile = -1;
    v->drag_x = x0;
    v->drag_y = y0;
    v->drag_dx = v->press_x - x0;
    v->drag_dy = v->press_y - y0;
    v->drag_w = x1 - x0 + v->cs->cw;
    v->drag_h = y1 - y0 + v->cs->ch;
    v->drop_target = -1;
    sound_play(SND_PICK);
    view_redraw(v);
}

/**
 * @brief Move the dragged cards.
 * @param v The view.
 * @param x Pointer, buffer coordinates.
 * @param y Pointer, buffer coordinates.
 */
static void drag_to(struct GameView *v, int x, int y)
{
    int nx, ny, ux0, uy0, ux1, uy1, t;

    /* the pointer stays on the table; the cards may leave it at the
     * right and at the bottom (the layer clips them), but the part from
     * the pointer up stays visible                                     */
    if (x > v->bw - 1) x = v->bw - 1;
    if (y > v->bh - v->status_h - 1) y = v->bh - v->status_h - 1;
    nx = x - v->drag_dx;
    ny = y - v->drag_dy;
    if (nx < 0) nx = 0;
    if (ny < 0) ny = 0;
    if (nx == v->drag_x && ny == v->drag_y) return;
    t = layout_drop_target(&v->lay, v->g, v->press_pile, v->press_index, nx, ny);
    if (t != v->drop_target) {
        /* another target: draw everything with its frame */
        v->drop_target = t;
        v->drag_x = nx;
        v->drag_y = ny;
        view_redraw(v);
        return;
    }
    /* the area of the old and the new position, inside the buffer */
    ux0 = nx < v->drag_x ? nx : v->drag_x;
    uy0 = ny < v->drag_y ? ny : v->drag_y;
    ux1 = (nx > v->drag_x ? nx : v->drag_x) + v->drag_w;
    uy1 = (ny > v->drag_y ? ny : v->drag_y) + v->drag_h;
    if (ux1 > v->bw) ux1 = v->bw;
    if (uy1 > v->bh) uy1 = v->bh;
    v->drag_x = nx;
    v->drag_y = ny;
    BltBitMap(v->scene, ux0, uy0, v->work, ux0, uy0, ux1 - ux0, uy1 - uy0, 0xc0, 0xff, NULL);
    draw_dragged(v, v->wlayer->rp, nx, ny);
    v->overlay.x0 = nx;
    v->overlay.y0 = ny;
    v->overlay.x1 = nx + v->drag_w - 1;
    v->overlay.y1 = ny + v->drag_h - 1;
    show(v, ux0, uy0, ux1 - ux0, uy1 - uy0);
}

void view_move(struct GameView *v, WORD mx, WORD my)
{
    int x = mx - v->win->BorderLeft, y = my - v->win->BorderTop;
    if (!v->pressed) return;
    if (v->dragging) {
        drag_to(v, x, y);
        return;
    }
    if (v->press_index >= 0 &&
        (x - v->press_x > DRAG_START || v->press_x - x > DRAG_START ||
         y - v->press_y > DRAG_START || v->press_y - y > DRAG_START) &&
        game_can_drag(v->g, v->press_pile, v->press_index)) {
        start_drag(v);
        drag_to(v, x, y);
    }
}

BOOL view_button(struct GameView *v, UWORD code, WORD mx, WORD my, ULONG secs, ULONG micros)
{
    int x = mx - v->win->BorderLeft, y = my - v->win->BorderTop, pile, idx, t, snd = -1;
    BOOL changed = FALSE, dbl;
    struct Before before;

    if (code == SELECTDOWN) {
        BOOL hint = v->hint_target >= 0;
        v->hint_target = -1;
        if (!layout_hit(&v->lay, v->g, x, y, &pile, &idx)) {
            if (v->sel_pile >= 0 || hint) {
                v->sel_pile = -1;
                view_redraw(v);
            }
            return FALSE;
        }
        v->pressed = TRUE;
        v->press_pile = pile;
        v->press_index = idx;
        v->press_x = x;
        v->press_y = y;
        return FALSE;
    }
    if (code != SELECTUP || !v->pressed) return FALSE;
    v->pressed = FALSE;

    before_change(v->g, &before);
    if (v->dragging) {
        v->dragging = FALSE;
        t = layout_drop_target(&v->lay, v->g, v->press_pile, v->press_index, v->drag_x, v->drag_y);
        changed = t >= 0 && game_move(v->g, v->press_pile, v->press_index, t);
        v->click_pile = -1;
        view_redraw(v);
        if (changed) sound_play(change_sound(v->g, &before));
        return changed;
    }

    pile = v->press_pile;
    idx = v->press_index;
    dbl = pile == v->click_pile && idx == v->click_index &&
          DoubleClick(v->click_secs, v->click_micros, secs, micros);
    v->click_pile = dbl ? -1 : pile;
    v->click_index = idx;
    v->click_secs = secs;
    v->click_micros = micros;

    view_begin_change(v);
    if (dbl) {
        changed = game_dblclick(v->g, pile, idx);
        v->sel_pile = -1;
    } else if (v->sel_pile >= 0 && v->sel_pile != pile &&
               game_can_drop(v->g, v->sel_pile, v->sel_index, pile)) {
        changed = game_move(v->g, v->sel_pile, v->sel_index, pile);
        v->sel_pile = -1;
    } else if ((changed = game_click(v->g, pile, idx))) {
        v->sel_pile = -1;
    } else if (game_can_drag(v->g, pile, idx) && !(v->sel_pile == pile && v->sel_index == idx)) {
        v->sel_pile = pile;
        v->sel_index = idx;
        sound_play(SND_PICK);
    } else
        v->sel_pile = -1;
    if (changed) play_change(snd = change_sound(v->g, &before), FALSE);
    view_end_change(v, changed);
    if (changed) play_change(snd, TRUE);
    else view_redraw(v);
    return changed;
}

/*****************************************************************************/
/* win animation                                                             */

/** Fraction bits of the positions and speeds of the win animation. */
#define FIX 4

/**
 * @brief Next random number of the win animation (xorshift32).
 * @param state The state, not 0.
 * @param n Upper limit, at least 1.
 * @return A number from 0 to n-1.
 */
static int anim_rnd(ULONG *state, int n)
{
    ULONG x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return (int)(x % (ULONG)n);
}

/**
 * @brief Frames (1/50 s) since a moment taken with CurrentTime().
 *
 * The animations are timed by this, not by counting WaitTOF(): where
 * drawing a frame takes longer than one (a graphics board behind Zorro
 * II), they skip steps and keep their speed.
 *
 * @param s0 Seconds of the moment.
 * @param m0 Microseconds of the moment.
 * @return The frames, at least 0.
 */
static int frames_since(ULONG s0, ULONG m0)
{
    ULONG s, m;
    LONG d;
    CurrentTime(&s, &m);
    d = (LONG)(s - s0) * 50 + ((LONG)m - (LONG)m0) / 20000;
    return d < 0 ? 0 : d > 10000 ? 10000 : (int)d;
}

/**
 * @brief Wait until the select button that stopped the win animation is released.
 *
 * Whatever follows the animation (the name window of the high scores, the
 * won requester) would otherwise open while the button is still held, and
 * Intuition would activate it only on the release, after the window has
 * drawn its contents. Once the name window showed its text line in the
 * title bar; this could not be reproduced on purpose, but waiting for the
 * release takes the timing out of play. Refresh messages are handled on
 * the way; any other message ends the wait and stays in the port, as does
 * a release that takes longer than about three seconds (counted in
 * IDCMP_INTUITICKS, which the active window gets).
 *
 * @param v The view.
 */
static void anim_release(struct GameView *v)
{
    struct MsgPort *port = v->win->UserPort;
    int ticks = 0;

    for (;;) {
        struct IntuiMessage *m;
        while ((m = (struct IntuiMessage *)port->mp_MsgList.lh_Head)->ExecMessage.mn_Node.ln_Succ) {
            ULONG class = m->Class;
            UWORD code = m->Code;
            if (class != IDCMP_INTUITICKS && class != IDCMP_MOUSEMOVE && class != IDCMP_REFRESHWINDOW &&
                class != IDCMP_MOUSEBUTTONS)
                return;     /* for the event loop */
            GetMsg(port);
            ReplyMsg((struct Message *)m);
            if (class == IDCMP_REFRESHWINDOW) view_refresh(v);
            else if (class == IDCMP_MOUSEBUTTONS && code == SELECTUP) return;
            else if (class == IDCMP_INTUITICKS && ++ticks >= 30) return;
        }
        WaitPort(port);
    }
}

/**
 * @brief Handle the messages that came in during the win animation.
 * @param v The view.
 * @return TRUE if the animation is to stop.
 */
static BOOL anim_stop(struct GameView *v)
{
    struct MsgPort *port = v->win->UserPort;
    struct IntuiMessage *m;

    while ((m = (struct IntuiMessage *)port->mp_MsgList.lh_Head)->ExecMessage.mn_Node.ln_Succ) {
        ULONG class = m->Class;
        UWORD code = m->Code;
        if (class != IDCMP_INTUITICKS && class != IDCMP_MOUSEMOVE && class != IDCMP_REFRESHWINDOW &&
            !(class == IDCMP_MOUSEBUTTONS && code == SELECTDOWN))
            return TRUE;    /* for the event loop */
        GetMsg(port);
        ReplyMsg((struct Message *)m);
        if (class == IDCMP_REFRESHWINDOW) view_refresh(v);
        else if (class == IDCMP_MOUSEBUTTONS) {
            anim_release(v);
            return TRUE;
        }
    }
    return FALSE;
}

/**
 * @brief Blit an area of the work buffer to the window, clipped to the table.
 * @param v The view.
 * @param x Area, buffer coordinates (may lie partly outside).
 * @param y Area.
 */
static void anim_show(struct GameView *v, int x, int y)
{
    int w = v->cs->cw, h = v->cs->ch, th = v->bh - v->status_h;
    if (x < 0) w += x, x = 0;
    if (y < 0) h += y, y = 0;
    if (x + w > v->bw) w = v->bw - x;
    if (y + h > th) h = th - y;
    show(v, x, y, w, h);
}

/** The win animations; view_celebrate() takes one by chance. */
enum AnimStyle {
    ANIM_BOUNCE,    /**< the cards jump off their piles and bounce away, a few at once */
    ANIM_STAR,      /**< from the middle outwards in evenly spread directions, faster and faster */
    ANIM_SPIRAL,    /**< from the middle outwards on a spiral */
    ANIM_FOUNTAIN,  /**< shot up from the bottom in arcs, falling back */
    NANIMS          /**< number of styles */
};

/** Most cards in flight at once. */
#define MAXFLY 8

/** A card of the win animation in flight. */
struct Flyer {
    LONG fx;                /**< position, FIX fraction bits */
    LONG fy;                /**< position */
    LONG vx;                /**< speed per frame (ANIM_SPIRAL: unused) */
    LONG vy;                /**< speed per frame (ANIM_SPIRAL: unused) */
    LONG r;                 /**< ANIM_SPIRAL: distance from the middle */
    WORD a;                 /**< ANIM_SPIRAL: angle, 256 to the full circle */
    unsigned char card;     /**< the card, face up */
    BOOL on;                /**< in flight */
};

/** sin() of a quarter circle in 64 steps, times 1024. */
static const short quarter_sin[65] = {
    0, 25, 50, 75, 100, 125, 150, 175, 200, 224, 249, 273, 297, 321, 345, 369, 392,
    415, 438, 460, 483, 505, 526, 548, 569, 590, 610, 630, 650, 669, 688, 706, 724,
    742, 759, 775, 792, 807, 822, 837, 851, 865, 878, 891, 903, 915, 926, 936, 946,
    955, 964, 972, 980, 987, 993, 999, 1004, 1009, 1013, 1016, 1019, 1021, 1023, 1024, 1024
};

/**
 * @brief Sine without floating point.
 * @param a The angle, 256 to the full circle (any value).
 * @return sin(a) times 1024.
 */
static LONG isin(int a)
{
    a &= 255;
    if (a < 64) return quarter_sin[a];
    if (a < 128) return quarter_sin[128 - a];
    if (a < 192) return -quarter_sin[a - 128];
    return -quarter_sin[256 - a];
}

/**
 * @brief Cosine without floating point.
 * @param a The angle, 256 to the full circle.
 * @return cos(a) times 1024.
 */
static LONG icos(int a)
{
    return isin(a + 64);
}

/**
 * @brief Integer square root.
 * @param n The number.
 * @return The largest r with r * r <= n.
 */
static ULONG isqrt(ULONG n)
{
    ULONG r = 0, bit = 1UL << 30;
    while (bit > n) bit >>= 2;
    while (bit) {
        if (n >= r + bit) {
            n -= r + bit;
            r = (r >> 1) + bit;
        } else
            r >>= 1;
        bit >>= 2;
    }
    return r;
}

void view_celebrate(struct GameView *v)
{
    struct Flyer fly[MAXFLY];
    struct RastPort *rp;
    const struct Game *g = v->g;
    short left[MAXPILES];
    int np = g->r->npiles, pile = -1, remaining = 0, active = 0, launched = 0, i;
    int cw, ch, th, style, maxfly, every;
    LONG cx, cy, floor, grav, ysn, ysd;
    ULONG rng = g->seed * 2654435761UL | 1, frame = 0, next = 0;
    ULONG s0, m0;

    if (!v->win || !v->work || !v->cs) return;
    v->drawn_valid = FALSE;     /* it draws into work: the next update draws everything */
    rp = v->wlayer->rp;
    cw = v->cs->cw;
    ch = v->cs->ch;
    th = v->bh - v->status_h;
    cx = (LONG)(v->bw - cw) / 2 << FIX;    /* a card in the middle of the table */
    cy = (LONG)(th - ch) / 2 << FIX;
    floor = (LONG)(th - ch) << FIX;
    grav = ((LONG)ch << FIX) / 64 + 1;
    /* vertical scale of circles: 1 for cards of 5:7, 1/2 on LoRes */
    ysn = 5 * ch;
    ysd = 7 * cw;
    for (i = 0; i < np; i++) remaining += left[i] = g->p[i].n;
    for (i = 0; i < MAXFLY; i++) fly[i].on = FALSE;

    style = anim_rnd(&rng, NANIMS);
    switch (style) {
    case ANIM_BOUNCE:   maxfly = 4; every = 10; break;
    case ANIM_STAR:     maxfly = 4; every = 8; break;
    case ANIM_SPIRAL:   maxfly = 6; every = 10; break;
    default:            maxfly = 6; every = 8; break;
    }

    /* steps of the animation by the clock: where a frame takes longer to
     * draw, several steps are computed and only the last one drawn      */
    CurrentTime(&s0, &m0);
    while (remaining || active) {
        int sub, nsub = frames_since(s0, m0) - (int)frame;
        if (nsub < 1) nsub = 1;
        if (nsub > 8) nsub = 8;
        for (sub = 0; sub < nsub && (remaining || active); sub++) {
            BOOL last = sub == nsub - 1;
            /* the next card leaves its pile */
            if (remaining && active < maxfly && frame >= next) {
                struct Flyer *f;
                const struct Pile *p;
                int k, x, y, ux, uy;

                for (f = fly; f->on; f++) ;
                do pile = (pile + 1) % np; while (!left[pile]);
                p = &g->p[pile];
                k = --left[pile];
                remaining--;
                layout_card_pos(&v->lay, g, pile, k, &x, &y);
                /* uncover what lies below it */
                if (k) {
                    layout_card_pos(&v->lay, g, pile, k - 1, &ux, &uy);
                    draw_card(v, rp, p->c[k - 1], ux, uy);
                    anim_show(v, ux, uy);
                } else if (g->r->piles[pile].type != PT_PYRAMID) {
                    int cell = g->r->piles[pile].type == PT_FOUNDATION && g->r->piles[pile].base == 1
                               ? CS_FOUNDATION : CS_SLOT;
                    /* the marker draws only its opaque pixels: the table first */
                    fill_table(v, rp, x, y, x + v->cs->cw - 1, y + v->cs->ch - 1);
                    cardset_draw_cell(v->cs, rp, cell, 4, x, y);
                    anim_show(v, x, y);
                }
                f->on = TRUE;
                f->card = p->c[k] | CARD_UP;
                f->fx = (LONG)x << FIX;
                f->fy = (LONG)y << FIX;
                switch (style) {
                case ANIM_BOUNCE:   /* sideways at its own speed, up a little at first */
                    f->vx = (((LONG)cw << FIX) / 16 + anim_rnd(&rng, ((LONG)cw << FIX) / 8 + 1)) *
                            (anim_rnd(&rng, 2) ? 1 : -1);
                    f->vy = -anim_rnd(&rng, ((LONG)ch << FIX) / 6 + 1);
                    break;
                case ANIM_STAR: {   /* golden angle: the rays spread evenly */
                    int a = launched * 98;
                    LONG s = ((LONG)cw << FIX) / 10;
                    f->fx = cx;
                    f->fy = cy;
                    f->vx = icos(a) * s / 1024;
                    f->vy = isin(a) * s / 1024 * ysn / ysd;
                    break;
                }
                case ANIM_SPIRAL:
                    f->fx = cx;
                    f->fy = cy;
                    f->r = 0;
                    f->a = launched * 98;
                    break;
                default: {          /* fountain: high enough for 60 to 100 % of the table */
                    LONG h = ((LONG)th << FIX) * (6 + anim_rnd(&rng, 5)) / 10;
                    f->fx = cx;
                    f->fy = floor;
                    f->vy = -(LONG)isqrt((ULONG)(2 * grav * h));
                    f->vx = anim_rnd(&rng, ((LONG)cw << FIX) * 2 / 7 + 1) - ((LONG)cw << FIX) / 7;
                    break;
                }
                }
                launched++;
                active++;
                next = frame + every;
            }

            /* every card in flight one step on, drawn over its trail */
            for (i = 0; i < MAXFLY; i++) {
                struct Flyer *f = &fly[i];
                int x, y;
                if (!f->on) continue;
                switch (style) {
                case ANIM_BOUNCE:
                    f->fx += f->vx;
                    f->vy += grav;
                    f->fy += f->vy;
                    if (f->fy > floor) {
                        f->fy = floor;
                        f->vy = -f->vy * 3 / 4;
                    }
                    break;
                case ANIM_STAR:
                    f->fx += f->vx;
                    f->fy += f->vy;
                    f->vx += f->vx / 16;
                    f->vy += f->vy / 16;
                    break;
                case ANIM_SPIRAL:
                    f->r += ((LONG)cw << FIX) / 24 + f->r / 40;
                    f->a += 5;
                    f->fx = cx + icos(f->a) * (f->r >> FIX) / 1024 * (1 << FIX);
                    f->fy = cy + isin(f->a) * (f->r >> FIX) / 1024 * ysn / ysd * (1 << FIX);
                    break;
                default:
                    f->fx += f->vx;
                    f->vy += grav;
                    f->fy += f->vy;
                    break;
                }
                x = f->fx >> FIX;
                y = f->fy >> FIX;
                /* gone at the sides and the bottom; above the table only the
                 * star and the spiral, the others fall back                  */
                if (x <= -cw || x >= v->bw || y >= th ||
                    (y <= -ch && (style == ANIM_STAR || style == ANIM_SPIRAL))) {
                    f->on = FALSE;
                    active--;
                    continue;
                }
                if (!last) continue;    /* skipped step: no trail */
                draw_card(v, rp, f->card, x, y);
                anim_show(v, x, y);
            }
            frame++;
        }
        WaitTOF();
        if (anim_stop(v)) break;
    }
    v->drawn_valid = FALSE;     /* also if a new size drew everything meanwhile */
}

/*****************************************************************************/
/* animated moves                                                            */

/** The game before a change (view_begin_change()); only its piles are used. */
static struct Game anim_old;

/** The layout before a change. */
static struct Layout anim_lay;

/** A card flying from one place to another. */
struct Flight {
    short x0;               /**< start, buffer coordinates */
    short y0;               /**< start */
    short x1;               /**< end */
    short y1;               /**< end */
    unsigned char card;     /**< the card as it lies at the end */
    unsigned char src;      /**< pile it comes from */
    unsigned char dst;      /**< pile it goes to */
};

/**
 * @brief Is a pile stacked (no fan), so its cards lie on one another?
 * @param g The game.
 * @param pile The pile.
 * @return Non-zero if so.
 */
static int stacked(const struct Game *g, int pile)
{
    return g->r->piles[pile].fan == FAN_NONE;
}

void view_begin_change(struct GameView *v)
{
    v->changing = FALSE;
    if (!v->animate || !v->win || !v->scene) return;
    anim_old = *v->g;
    anim_lay = v->lay;
    v->changing = TRUE;
}

/**
 * @brief Number of cards at the bottom of two piles that are the same.
 *
 * Only the identity counts, not the side shown: a card turned over in
 * place does not fly.
 *
 * @param a One pile.
 * @param b The other.
 * @return The number.
 */
static int common_cards(const struct Pile *a, const struct Pile *b)
{
    int k = 0;
    while (k < a->n && k < b->n && CARD_ID(a->c[k]) == CARD_ID(b->c[k])) k++;
    return k;
}

/**
 * @brief Grow a rectangle (x0, y0, x1, y1, end exclusive) by a card at x, y.
 * @param[in,out] box The rectangle.
 * @param x The card.
 * @param y The card.
 * @param cw Card width.
 * @param ch Card height.
 */
static void box_add(int *box, int x, int y, int cw, int ch)
{
    if (x < box[0]) box[0] = x;
    if (y < box[1]) box[1] = y;
    if (x + cw > box[2]) box[2] = x + cw;
    if (y + ch > box[3]) box[3] = y + ch;
}

void view_end_change(struct GameView *v, BOOL changed)
{
    static struct Flight fl[MAXCARDS];
    static struct RectList dirty;
    ULONG s0, m0;
    static unsigned char gone[MAXPILES][MAXCARDS];
    const struct Game *g = v->g;
    struct RastPort *rp;
    int np, i, j, k, m, n = 0, far = 0, steps, f, cw, ch, th;
    int prev[4], box[4];

    if (!changed) {
        v->changing = FALSE;
        return;
    }
    if (!v->changing || anim_old.r != g->r) {
        v->changing = FALSE;
        view_redraw(v);
        return;
    }
    v->changing = FALSE;
    np = g->r->npiles;
    cw = v->cs->cw;
    ch = v->cs->ch;
    th = v->bh - v->status_h;
    layout_arrange(&v->lay, g, v->bw, th);

    for (i = 0; i < np; i++) {
        v->hide[i] = common_cards(&anim_old.p[i], &g->p[i]);
        memset(gone[i], 0, sizeof(gone[i]));
    }
    /* match each card that arrived with one that left */
    for (i = 0; i < np; i++)
        for (k = v->hide[i]; k < g->p[i].n; k++) {
            int id = CARD_ID(g->p[i].c[k]), found = 0, x, y;
            for (j = 0; j < np && !found; j++)
                for (m = v->hide[j]; m < anim_old.p[j].n && !found; m++)
                    if (!gone[j][m] && CARD_ID(anim_old.p[j].c[m]) == id) {
                        gone[j][m] = 1;
                        found = 1;
                        fl[n].src = j;
                        /* from one stack to another (a waste turned
                         * over): all fly as one pile, top to top     */
                        layout_card_pos(&anim_lay, &anim_old, j, stacked(g, j) && stacked(g, i) ?
                                        anim_old.p[j].n - 1 : m, &x, &y);
                        fl[n].x0 = x;
                        fl[n].y0 = y;
                    }
            if (!found) continue;   /* it just appears at the end */
            fl[n].dst = i;
            layout_card_pos(&v->lay, g, i, stacked(g, fl[n].src) && stacked(g, i) ? g->p[i].n - 1 : k, &x, &y);
            fl[n].x1 = x;
            fl[n].y1 = y;
            fl[n].card = g->p[i].c[k];
            x = fl[n].x1 - fl[n].x0;
            y = fl[n].y1 - fl[n].y0;
            if (x < 0) x = -x;
            if (y < 0) y = -y;
            if (x > far) far = x;
            if (y > far) far = y;
            n++;
        }
    if (!n || !far) {
        view_redraw(v);
        return;
    }
    /* of cards flying as one pile only the top one is seen: draw only it
     * (it comes last, the flights are in the order of the target pile)  */
    for (k = m = 0; k < n; k++) {
        int l, covered = 0;
        for (l = k + 1; l < n && !covered; l++)
            covered = fl[l].src == fl[k].src && fl[l].dst == fl[k].dst && stacked(g, fl[k].src) &&
                      stacked(g, fl[k].dst);
        if (!covered) fl[m++] = fl[k];
    }
    n = m;

    /* the table as it is now, without the cards in flight; only the piles
     * that changed are drawn, the first frame shows their area         */
    v->hiding = TRUE;
    update_scene(v, &dirty);
    v->hiding = FALSE;
    rp = v->wlayer->rp;
    /* four fifths of the frames of a quarter card each, at least 2 and at
     * most 10 frames (a fifth of a second on PAL)                         */
    steps = (far / (cw / 4 + 1) + 2) * 4 / 5;
    if (steps < 2) steps = 2;
    if (steps > 10) steps = 10;
    /* the first frame: the piles drawn again, each on its own (their
     * bounding box may be most of the table), and the cards at the start */
    if (v->overlay.x1 >= v->overlay.x0) add_rect(v, &dirty, &v->overlay);   /* (none: no drag before) */
    v->overlay = no_rect;
    for (k = 0; k < dirty.n; k++)
        if (dirty.r[k].y1 >= dirty.r[k].y0)
            BltBitMap(v->scene, dirty.r[k].x0, dirty.r[k].y0, v->work, dirty.r[k].x0, dirty.r[k].y0,
                      dirty.r[k].x1 - dirty.r[k].x0 + 1, dirty.r[k].y1 - dirty.r[k].y0 + 1, 0xc0, 0xff, NULL);
    prev[0] = prev[1] = 0x7fff;
    prev[2] = prev[3] = -0x7fff;
    for (k = 0; k < n; k++) {
        draw_card(v, rp, fl[k].card, fl[k].x0, fl[k].y0);
        box_add(prev, fl[k].x0, fl[k].y0, cw, ch);
    }
    for (k = 0; k < dirty.n; k++)
        show(v, dirty.r[k].x0, dirty.r[k].y0, dirty.r[k].x1 - dirty.r[k].x0 + 1, dirty.r[k].y1 - dirty.r[k].y0 + 1);
    show(v, prev[0] > 0 ? prev[0] : 0, prev[1] > 0 ? prev[1] : 0,
         (prev[2] < v->bw ? prev[2] : v->bw) - (prev[0] > 0 ? prev[0] : 0),
         (prev[3] < th ? prev[3] : th) - (prev[1] > 0 ? prev[1] : 0));
    /* then frame by frame, by the clock: a slow frame skips steps */
    CurrentTime(&s0, &m0);
    for (f = 0; f < steps;) {
        int e;
        WaitTOF();
        e = frames_since(s0, m0);
        f = e > f + 1 ? e : f + 1;
        if (f > steps) f = steps;
        box[0] = prev[0];
        box[1] = prev[1];
        box[2] = prev[2];
        box[3] = prev[3];
        prev[0] = prev[1] = 0x7fff;
        prev[2] = prev[3] = -0x7fff;
        for (k = 0; k < n; k++) {
            int x = fl[k].x0 + (fl[k].x1 - fl[k].x0) * f / steps;
            int y = fl[k].y0 + (fl[k].y1 - fl[k].y0) * f / steps;
            box_add(prev, x, y, cw, ch);
        }
        box_add(box, prev[0], prev[1], prev[2] - prev[0], prev[3] - prev[1]);   /* old and new places */
        if (box[0] < 0) box[0] = 0;
        if (box[1] < 0) box[1] = 0;
        if (box[2] > v->bw) box[2] = v->bw;
        if (box[3] > th) box[3] = th;
        if (box[2] <= box[0] || box[3] <= box[1]) continue;
        BltBitMap(v->scene, box[0], box[1], v->work, box[0], box[1], box[2] - box[0], box[3] - box[1],
                  0xc0, 0xff, NULL);
        for (k = 0; k < n; k++)
            draw_card(v, rp, fl[k].card, fl[k].x0 + (fl[k].x1 - fl[k].x0) * f / steps,
                      fl[k].y0 + (fl[k].y1 - fl[k].y0) * f / steps);
        show(v, box[0], box[1], box[2] - box[0], box[3] - box[1]);
    }
    view_redraw(v);
}
