/**
 * @file layout.c
 * @brief Pixel positions of piles and cards (plain ANSI C).
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include "layout.h"

/** Most face-up cards a fanned pile is expected to hold (K down to A). */
#define FAN_CARDS 12

void layout_init(struct Layout *l, const struct Rules *r, int cw, int ch)
{
    int i;
    l->r = r;
    l->cw = cw;
    l->ch = ch;
    l->mingap = cw / 10 > 2 ? cw / 10 : 2;
    l->gapx = l->mingap;
    l->gapy = ch / 14 > 2 ? ch / 14 : 2;
    l->ox = 0;
    l->upoff = ch / 4 > 10 ? ch / 4 : 10;
    l->downoff = ch / 12 > 3 ? ch / 12 : 3;
    l->rightoff = cw / 3 > 12 ? cw / 3 : 12;
    l->stackx = cw / 20 > 2 ? cw / 20 : 2;
    /* vertical only with room in the gap (not with half height pixels) */
    l->stacky = l->gapy > STACK_EDGES ? 1 : 0;
    for (i = 0; i < r->npiles; i++)
        if (r->piles[i].stack && l->mingap < STACK_EDGES * l->stackx + 2)
            l->mingap = STACK_EDGES * l->stackx + 2;
    l->gapx = l->mingap;
    l->width = l->height = 0;
    for (i = 0; i < MAXPILES; i++) {
        l->x[i] = l->y[i] = 0;
        l->up[i] = l->upoff;
        l->down[i] = l->downoff;
    }
}

/**
 * @brief Number of card edges below a card of a stacked pile.
 * @param p The pile rules.
 * @param index The card (0 is the bottom one).
 * @return Edges, 0 to #STACK_EDGES.
 */
static int stack_level(const struct PileRule *p, int index)
{
    int e;
    if (!p->stack || index <= 0) return 0;
    e = index / p->stack;
    return e < STACK_EDGES ? e : STACK_EDGES;
}

/**
 * @brief Extra size of a pile beyond one card when its fan is full.
 * @param l The layout.
 * @param p The pile rules.
 * @param full Non-zero for full fan steps, zero for the smallest ones.
 * @param[out] w Extra width.
 * @param[out] h Extra height.
 */
static void fan_extent(const struct Layout *l, const struct PileRule *p, int full, int *w, int *h)
{
    *w = *h = 0;
    if (p->fan == FAN_DOWN) {
        int up = full ? l->upoff : l->upoff / 2, down = full ? l->downoff : 2;
        *h = p->deal_down * down + (FAN_CARDS + (p->deal_up > 1 ? p->deal_up - 1 : 0)) * up;
    } else if (p->fan == FAN_RIGHT)
        *w = (p->show ? p->show - 1 : FAN_CARDS) * l->rightoff;
    if (p->stack) {
        *w += STACK_EDGES * l->stackx;
        *h += STACK_EDGES * l->stacky;
    }
}

/**
 * @brief Table size for a horizontal gap and fan steps.
 * @param l The layout.
 * @param gap Horizontal gap.
 * @param full Full fan steps or the smallest ones.
 * @param[out] w Width.
 * @param[out] h Height.
 */
static void table_size(const struct Layout *l, int gap, int full, int *w, int *h)
{
    int i, fw, fh, x, y, mw = 0, mh = 0;
    for (i = 0; i < l->r->npiles; i++) {
        const struct PileRule *p = &l->r->piles[i];
        fan_extent(l, p, full, &fw, &fh);
        x = p->x2 * (l->cw + gap) / 2 + l->cw + fw;
        y = p->y2 * (l->ch + l->gapy) / 2 + l->ch + fh;
        if (x > mw) mw = x;
        if (y > mh) mh = y;
    }
    *w = mw + 2 * gap;
    *h = mh + 2 * l->gapy;
}

void layout_sizes(const struct Layout *l, int *minw, int *minh, int *prefw, int *prefh, int *maxw)
{
    int w, h;
    table_size(l, l->mingap, 0, minw, minh);
    table_size(l, l->mingap * 2, 1, prefw, prefh);
    table_size(l, l->cw / 2, 1, maxw, &h);
    w = *maxw;
    if (*prefw > w) *prefw = w;
}

void layout_arrange(struct Layout *l, const struct Game *g, int width, int height)
{
    int i, w, h, gap = l->mingap;

    l->width = width;
    l->height = height;
    /* widest gap that fits, at most half a card; centre the rest */
    while (gap < l->cw / 2) {
        table_size(l, gap + 1, 0, &w, &h);
        if (w > width) break;
        gap++;
    }
    table_size(l, gap, 0, &w, &h);
    l->gapx = gap;
    l->ox = w < width ? (width - w) / 2 : 0;

    for (i = 0; i < l->r->npiles; i++) {
        const struct PileRule *p = &l->r->piles[i];
        const struct Pile *pl = &g->p[i];
        l->x[i] = l->ox + gap + p->x2 * (l->cw + gap) / 2;
        l->y[i] = l->gapy + p->y2 * (l->ch + l->gapy) / 2;
        l->up[i] = l->upoff;
        l->down[i] = l->downoff;
        if (p->fan == FAN_DOWN && pl->n > 1) {
            int k, nd = 0, nu, avail = height - l->gapy - l->y[i] - l->ch;
            for (k = 0; k < pl->n - 1; k++)
                if (!(pl->c[k] & CARD_UP)) nd++;
            nu = pl->n - 1 - nd;
            if (nd * l->down[i] + nu * l->up[i] > avail) {
                /* push together: face-down cards first, then the others */
                while (l->down[i] > 2 && nd * l->down[i] + nu * l->up[i] > avail) l->down[i]--;
                if (nu && nd * l->down[i] + nu * l->up[i] > avail) {
                    int u = (avail - nd * l->down[i]) / nu;
                    l->up[i] = u < 3 ? 3 : u;
                }
            }
        }
    }
}

void layout_card_pos(const struct Layout *l, const struct Game *g, int pile, int index, int *x, int *y)
{
    const struct PileRule *p = &l->r->piles[pile];
    const struct Pile *pl = &g->p[pile];
    int k, first;

    *x = l->x[pile];
    *y = l->y[pile];
    if (index <= 0) return;
    if (p->fan == FAN_DOWN) {
        for (k = 0; k < index && k < pl->n; k++)
            *y += pl->c[k] & CARD_UP ? l->up[pile] : l->down[pile];
    } else if (p->fan == FAN_RIGHT) {
        first = p->show && pl->n > p->show ? pl->n - p->show : 0;
        k = stack_level(p, index < first ? index : first);
        *x += k * l->stackx;
        *y += k * l->stacky;
        if (index > first) *x += (index - first) * l->rightoff;
    } else {
        k = stack_level(p, index);
        *x += k * l->stackx;
        *y += k * l->stacky;
    }
}

void layout_pile_rect(const struct Layout *l, const struct Game *g, int pile, struct Rect *rc)
{
    int x, y;
    layout_card_pos(l, g, pile, g->p[pile].n - 1, &x, &y);
    rc->x0 = l->x[pile];
    rc->y0 = l->y[pile];
    rc->x1 = x + l->cw - 1;
    rc->y1 = y + l->ch - 1;
}

int layout_hit(const struct Layout *l, const struct Game *g, int x, int y, int *pile, int *index)
{
    int i, k, cx, cy;
    for (i = l->r->npiles - 1; i >= 0; i--) {
        const struct Pile *pl = &g->p[i];
        if (!pl->n) {
            if (x >= l->x[i] && x < l->x[i] + l->cw && y >= l->y[i] && y < l->y[i] + l->ch) {
                *pile = i;
                *index = -1;
                return 1;
            }
            continue;
        }
        for (k = pl->n - 1; k >= 0; k--) {
            layout_card_pos(l, g, i, k, &cx, &cy);
            if (x >= cx && x < cx + l->cw && y >= cy && y < cy + l->ch) {
                *pile = i;
                *index = k;
                return 1;
            }
        }
    }
    return 0;
}

int layout_drop_target(const struct Layout *l, const struct Game *g, int src, int index, int x, int y)
{
    int i, best = -1;
    long bestarea = 0;
    for (i = 0; i < l->r->npiles; i++) {
        int cx, cy, w, h;
        long a;
        if (i == src || !game_can_drop(g, src, index, i)) continue;
        layout_card_pos(l, g, i, g->p[i].n - 1, &cx, &cy);
        w = (x < cx ? x + l->cw - cx : cx + l->cw - x);
        h = (y < cy ? y + l->ch - cy : cy + l->ch - y);
        if (w <= 0 || h <= 0) continue;
        a = (long)w * h;
        if (a > bestarea) {
            bestarea = a;
            best = i;
        }
    }
    return best;
}
