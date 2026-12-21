/**
 * @file solver.c
 * @brief Portable solver: best-first search over the positions of a game
 *        (see solver.h).
 *
 * A position is kept as its piles, one record of fixed size: the number
 * of cards of each pile, the cards, the redeals and the random state
 * (Gaps reshuffles). Piles with the same rules whose place does not
 * matter (tableau, cells, foundations) are sorted in the record, so
 * positions that differ only in which of them holds what are one.
 *
 * The moves of a position: a card safe on a foundation
 * (game_safe_move()) or a face-down card to turn up is the only move;
 * else every move game_can_drop() allows, a click on the stock, but no
 * card back from a foundation, no whole pile to an empty pile alike and
 * only the first of several empty piles alike. Where only runs of one suit
 * move (Spider, Simple Simon), such a run is never split, and a run lying
 * on a card it fits is not moved to a card of another suit: both only
 * shuffle cards around and made the search several times bigger (Spider
 * with two suits: 14 of 20 deals won instead of about 3). Each new position is
 * rated (rate()) and the best one is expanded next.
 */
#include <stdlib.h>
#include <string.h>

#include "solver.h"

#define MAXMV 256               /**< most moves tried per position */
#define M32 0xffffffffUL        /**< hashes are 32 bits, also where long is 64 */

/** A move of the search. */
struct Mv {
    unsigned char click;    /**< non-zero: click on src */
    unsigned char src;      /**< pile taken from or clicked */
    unsigned char index;    /**< lowest card moved */
    unsigned char dst;      /**< target pile */
};

/** An entry of the queue of positions to expand. */
struct Entry {
    long rate;              /**< rating, higher first */
    long rec;               /**< the position, index of its record */
};

/** State of one search. */
struct Search {
    struct Game *g;             /**< the game */
    int order[MAXPILES];        /**< piles in record order, grouped */
    int group[MAXPILES];        /**< group of each place in order (-1: not sorted) */
    int top[MAXPILES];          /**< place in order is a foundation: only its top card is key */
    int npiles;                 /**< piles of the game */
    int key;                    /**< bytes of a record that tell positions apart */
    int redeals;                /**< the redeals count (limited), else a position is
                                     the same after another round of the stock */
    int size;                   /**< bytes of a record */
    unsigned char *recs;        /**< the records */
    long nrecs;                 /**< records used */
    long maxrecs;               /**< room for records */
    long *table;                /**< hash table: record index + 1, 0 for empty */
    unsigned long mask;         /**< entries of the table - 1 */
    struct Entry *heap;         /**< queue (binary heap), best on top */
    long nheap;                 /**< entries in the heap */
    long seq;                   /**< count of entries pushed, for ties */
};

/**
 * @brief Do two piles play alike (same rules, place not important)?
 * @param r The variant.
 * @param i A pile.
 * @param j Another pile.
 * @return Non-zero if so.
 */
static int alike(const struct Rules *r, int i, int j)
{
    const struct PileRule *a = &r->piles[i], *b = &r->piles[j];
    if (a->type != PT_TABLEAU && a->type != PT_CELL && a->type != PT_FOUNDATION) return 0;
    return a->type == b->type && a->build == b->build && a->suit == b->suit && a->movesuit == b->movesuit &&
           a->move == b->move && a->autoflip == b->autoflip && a->base == b->base && a->wrap == b->wrap &&
           a->max == b->max && a->runs == b->runs;
}

/**
 * @brief Compare the contents of two piles (number of cards first).
 * @param a A pile.
 * @param b Another pile.
 * @return <0, 0 or >0.
 */
static int pilecmp(const struct Pile *a, const struct Pile *b)
{
    if (a->n != b->n) return a->n - b->n;
    return memcmp(a->c, b->c, a->n);
}

/**
 * @brief Write the current position into a record, alike piles sorted.
 *
 * The record holds the position twice: first its key, which tells
 * positions apart (a foundation only by its number of cards and its top
 * card: the order below does not matter for the play, Golf), then all
 * of it, to set the game to it again (decode()).
 *
 * @param s The search.
 * @param rec The record.
 */
static void encode(const struct Search *s, unsigned char *rec)
{
    const struct Game *g = s->g;
    const struct Pile *p[MAXPILES];
    unsigned char *c = rec + s->npiles, *full = rec + s->key, *f = full + s->npiles;
    int i, k;

    for (i = 0; i < s->npiles; i++) p[i] = &g->p[s->order[i]];
    /* insertion sort within each group */
    for (i = 1; i < s->npiles; i++)
        if (s->group[i] >= 0) {
            const struct Pile *t = p[i];
            for (k = i; k > 0 && s->group[k - 1] == s->group[i] && pilecmp(p[k - 1], t) > 0; k--) p[k] = p[k - 1];
            p[k] = t;
        }
    memset(rec, 0, s->key);
    for (i = 0; i < s->npiles; i++) {
        int n = p[i]->n;
        rec[i] = full[i] = (unsigned char)n;
        memcpy(f, p[i]->c, n);
        f += n;
        if (s->top[i] && n) *c++ = p[i]->c[n - 1];
        else {
            memcpy(c, p[i]->c, n);
            c += n;
        }
    }
    for (k = 0; k < 2; k++) {
        c = (k ? full : rec) + s->key - 6;
        c[0] = (unsigned char)(s->redeals ? g->redeals >> 8 : 0);
        c[1] = (unsigned char)(s->redeals ? g->redeals : 0);
        c[2] = (unsigned char)(g->rng >> 24);
        c[3] = (unsigned char)(g->rng >> 16);
        c[4] = (unsigned char)(g->rng >> 8);
        c[5] = (unsigned char)g->rng;
    }
}

/**
 * @brief Set the game to the position of a record.
 * @param s The search.
 * @param rec The record.
 */
static void decode(struct Search *s, const unsigned char *rec)
{
    struct Game *g = s->g;
    const unsigned char *c;
    int i;
    rec += s->key;
    c = rec + s->npiles;
    for (i = 0; i < s->npiles; i++) {
        struct Pile *p = &g->p[s->order[i]];
        p->n = rec[i];
        memcpy(p->c, c, p->n);
        c += p->n;
    }
    c = rec + s->key - 6;
    g->redeals = (short)(c[0] << 8 | c[1]);   /* 0 when not counted: unlimited anyway */
    g->rng = (unsigned long)c[2] << 24 | (unsigned long)c[3] << 16 | (unsigned long)c[4] << 8 | c[5];
    g->nundo = 0;
}

/**
 * @brief Hash of a record's key bytes (FNV-1a).
 * @param rec The record.
 * @param n Bytes.
 * @return The hash.
 */
static unsigned long hash(const unsigned char *rec, int n)
{
    unsigned long h = 2166136261UL;
    int i;
    for (i = 0; i < n; i++) h = ((h ^ rec[i]) * 16777619UL) & M32;
    return h ^ (h >> 15);
}

/**
 * @brief Keep the position of the record after the last one, if it is new.
 * @param s The search (the new record is written at index nrecs).
 * @return 1 if new (kept), 0 if seen before.
 */
static int keep(struct Search *s)
{
    unsigned char *rec = s->recs + s->nrecs * s->size;
    unsigned long i;
    for (i = hash(rec, s->key) & s->mask; s->table[i]; i = (i + 1) & s->mask)
        if (!memcmp(s->recs + (s->table[i] - 1) * s->size, rec, s->key)) return 0;
    s->table[i] = ++s->nrecs;
    return 1;
}

/**
 * @brief Add a position to the queue.
 * @param s The search.
 * @param rec Index of its record.
 * @param rate Its rating.
 */
static void push(struct Search *s, long rec, long rate)
{
    long i = s->nheap++;
    /* ties: the position found first */
    rate = rate * 4096 - (s->seq++ & 4095);
    while (i > 0 && s->heap[(i - 1) / 2].rate < rate) {
        s->heap[i] = s->heap[(i - 1) / 2];
        i = (i - 1) / 2;
    }
    s->heap[i].rate = rate;
    s->heap[i].rec = rec;
}

/**
 * @brief Take the best position from the queue.
 * @param s The search (not empty).
 * @return Index of its record.
 */
static long pop(struct Search *s)
{
    long best = s->heap[0].rec, i = 0, n = --s->nheap;
    struct Entry last = s->heap[n];
    for (;;) {
        long c = 2 * i + 1;
        if (c >= n) break;
        if (c + 1 < n && s->heap[c + 1].rate > s->heap[c].rate) c++;
        if (s->heap[c].rate <= last.rate) break;
        s->heap[i] = s->heap[c];
        i = c;
    }
    if (n) s->heap[i] = last;
    return best;
}

/**
 * @brief Rate a position: higher is closer to a win.
 *
 * Cards on the foundations count most, then face-down cards (against),
 * empty piles and cells, and cards lying on one they are built on;
 * Pairs: cleared piles of the pyramid; Gaps: cards in place.
 *
 * @param g The game.
 * @return The rating.
 */
static long rate(const struct Game *g)
{
    const struct Rules *r = g->r;
    int i, k;
    long v = 0;
    for (i = 0; i < r->npiles; i++) {
        const struct Pile *p = &g->p[i];
        switch (r->piles[i].type) {
        case PT_FOUNDATION:
            if (r->win != WIN_TABLEAU) v += 20 * p->n;
            break;
        case PT_CELL:
            if (!p->n) v += 6;
            break;
        case PT_TABLEAU:
            if (r->win == WIN_TABLEAU) v -= 20 * p->n;   /* Golf: clear the tableau */
            if (!p->n) v += 10;
            for (k = 0; k < p->n; k++) {
                if (!(p->c[k] & CARD_UP)) v -= 5;
                else if (k > 0 && (p->c[k - 1] & CARD_UP) && game_fits(r, i, p->c[k - 1], p->c[k])) {
                    v += 2;
                    /* Spider, Simple Simon: runs of one suit are what goes off */
                    if (r->piles[i].movesuit >= 0 && CARD_SUIT(p->c[k - 1]) == CARD_SUIT(p->c[k])) v += 3;
                }
            }
            break;
        case PT_PYRAMID:
            if (!p->n) v += 20;
            break;
        case PT_GAP:
            /* a card in place: its row is built from the first column up to it */
            if (p->n && r->piles[i].col >= 0) {
                int col = r->piles[i].col, j = i - col, ok = 1, c;
                for (c = 0; c <= col && ok; c++) {
                    const struct Pile *q = &g->p[j + c];
                    ok = q->n && CARD_RANK(q->c[0]) == r->first + c &&
                         CARD_SUIT(q->c[0]) == CARD_SUIT(g->p[j].c[0]);
                }
                if (ok) v += 20;
            }
            break;
        default:
            break;
        }
    }
    return v;
}

/**
 * @brief List the moves of the current position.
 * @param g The game.
 * @param[out] mv Room for #MAXMV moves.
 * @return Their number.
 */
static int moves(const struct Game *g, struct Mv *mv)
{
    const struct Rules *r = g->r;
    struct Hint h;
    int n = 0, i, j, k, empty[MAXPILES], ne, fits;

    if (game_safe_move(g, &h)) {
        mv[0].click = 0;
        mv[0].src = h.src;
        mv[0].index = h.index;
        mv[0].dst = h.dst;
        return 1;
    }
    for (i = 0; i < r->npiles; i++)
        if (r->piles[i].type == PT_TABLEAU && g->p[i].n && !(g->p[i].c[g->p[i].n - 1] & CARD_UP)) {
            mv[0].click = 1;
            mv[0].src = i;
            mv[0].index = g->p[i].n - 1;
            mv[0].dst = 0;
            return 1;
        }
    for (i = 0; i < r->npiles && n < MAXMV; i++) {
        const struct Pile *p = &g->p[i];
        if (r->piles[i].type == PT_FOUNDATION && r->engine == ENG_TABLEAU) continue;
        for (k = p->n - 1; k >= 0 && n < MAXMV; k--) {
            if (!(p->c[k] & CARD_UP) && r->engine == ENG_TABLEAU) break;
            if (!game_can_drag(g, i, k)) continue;
            /* lies on a card it fits on, in a game that moves runs of one suit */
            fits = r->piles[i].type == PT_TABLEAU && r->piles[i].movesuit >= 0 && k > 0 &&
                   (p->c[k - 1] & CARD_UP) && game_fits(r, i, p->c[k - 1], p->c[k]);
            if (fits && CARD_SUIT(p->c[k - 1]) == CARD_SUIT(p->c[k])) continue;
            ne = 0;
            for (j = 0; j < r->npiles && n < MAXMV; j++) {
                if (j == i || !game_can_drop(g, i, k, j)) continue;
                if (!g->p[j].n && r->engine == ENG_TABLEAU) {
                    int e, seen = 0;
                    if (k == 0 && alike(r, i, j)) continue;
                    for (e = 0; e < ne && !seen; e++) seen = alike(r, empty[e], j);
                    if (seen) continue;
                    empty[ne++] = j;
                }
                if (fits && g->p[j].n && CARD_SUIT(g->p[j].c[g->p[j].n - 1]) != CARD_SUIT(p->c[k]))
                    continue;
                mv[n].click = 0;
                mv[n].src = i;
                mv[n].index = k;
                mv[n].dst = j;
                n++;
            }
        }
    }
    for (i = 0; i < r->npiles && n < MAXMV; i++)
        if (r->piles[i].type == PT_STOCK) {
            mv[n].click = 1;
            mv[n].src = i;
            mv[n].index = 0;
            mv[n].dst = 0;
            n++;
        }
    return n;
}

/**
 * @brief Make a move.
 * @param g The game.
 * @param m The move.
 * @return Non-zero if it was made (one undo step).
 */
static int apply(struct Game *g, const struct Mv *m)
{
    if (m->click) return game_click(g, m->src, g->p[m->src].n - 1);
    return game_move(g, m->src, m->index, m->dst);
}

/**
 * @brief Set up the record layout: alike piles grouped next to each other.
 * @param s The search (g set).
 */
static void layout(struct Search *s)
{
    const struct Rules *r = s->g->r;
    int used[MAXPILES], i, j, n = 0, groups = 0;
    memset(used, 0, sizeof(used));
    s->npiles = r->npiles;
    for (i = 0; i < r->npiles; i++) {
        int first = n, members = 0;
        if (used[i]) continue;
        for (j = i; j < r->npiles; j++)
            if (!used[j] && (j == i || alike(r, i, j))) {
                used[j] = 1;
                s->order[n] = j;
                s->group[n] = groups;
                n++;
                members++;
            }
        if (members == 1) s->group[first] = -1;
        else groups++;
    }
    s->redeals = 0;
    for (i = 0; i < r->npiles; i++)
        if (r->piles[i].type == PT_STOCK && r->piles[i].redeals != REDEALS_UNLIMITED) s->redeals = 1;
    s->key = r->npiles + s->g->total + 6;
    for (i = 0; i < n; i++) s->top[i] = r->piles[s->order[i]].type == PT_FOUNDATION;
    s->size = (2 * s->key + 3) & ~3;
}

int solve(struct Game *g, struct SolveStats *st)
{
    struct Mv mv[MAXMV];
    struct Search s;
    struct Pile *start;
    short redeals = g->redeals, moves0 = g->moves;
    long score = g->score;
    unsigned long rng = g->rng;
    int nundo = g->nundo, result = SOLVE_NOMEM, n, i;
    long rec, hsize;

    st->nodes = st->expanded = 0;
    st->length = 0;
    memset(&s, 0, sizeof(s));
    s.g = g;
    layout(&s);
    s.maxrecs = st->maxnodes > 0 ? st->maxnodes : 100000;
    for (hsize = 1024; hsize < 2 * s.maxrecs; hsize *= 2) ;
    s.mask = hsize - 1;
    s.recs = malloc((size_t)(s.maxrecs + 1) * s.size);
    s.table = calloc(hsize, sizeof(*s.table));
    s.heap = malloc((size_t)(s.maxrecs + 1) * sizeof(*s.heap));
    start = malloc(sizeof(g->p));
    if (!s.recs || !s.table || !s.heap || !start) goto done;
    memcpy(start, g->p, sizeof(g->p));

    encode(&s, s.recs);
    keep(&s);
    push(&s, 0, rate(g));
    result = SOLVE_LOST;
    while (s.nheap) {
        rec = pop(&s);
        decode(&s, s.recs + rec * s.size);
        st->expanded++;
        n = moves(g, mv);
        for (i = 0; i < n; i++) {
            if (!apply(g, &mv[i])) continue;
            if (game_won(g)) {
                result = SOLVE_WON;
                break;
            }
            if (s.nrecs >= s.maxrecs) {
                result = SOLVE_LIMIT;
                break;
            }
            encode(&s, s.recs + s.nrecs * s.size);
            if (keep(&s)) push(&s, s.nrecs - 1, rate(g));
            game_takeback(g);
        }
        if (result != SOLVE_LOST) break;
    }
    st->nodes = s.nrecs;

    /* back to the start */
    memcpy(g->p, start, sizeof(g->p));
    g->redeals = redeals;
    g->moves = moves0;
    g->score = score;
    g->rng = rng;
    g->nundo = nundo;
    g->nredo = 0;
done:
    free(s.recs);
    free(s.table);
    free(s.heap);
    free(start);
    return result;
}
