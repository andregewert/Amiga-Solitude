/**
 * @file game.c
 * @brief Dealing, moves, undo and the three engines (plain ANSI C).
 *
 * Tableau: cards are built on piles by the rules of the target pile and
 * end on the foundations. Pairs: two playable cards whose ranks give the
 * sum go to the discard pile (the first foundation); a pyramid place is
 * playable when both places lying on it are empty. Gaps: a card goes into
 * a gap if it follows the card left of the gap in the same suit; the
 * first column takes the rank "First"; the stock reshuffles. With
 * "AutoFill" a single click on a gap or card makes the move, otherwise
 * the view's click-click (select the card, then the gap) does.
 *
 * Spider-like variants: "Suits" takes the cards of the missing suits from
 * the ones in play, "MoveSuit" lets a pile build on any suit but move
 * only runs of one suit, a stock without waste deals one card to every
 * tableau pile, and a foundation with "Runs" takes complete runs king to
 * ace of one suit only, collected after every move and deal within the
 * same undo step (collect_runs()).
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <stdlib.h>
#include <string.h>

#include "game.h"

/** Most undo steps kept; older ones are dropped. */
#define MAXUNDO 500

/**
 * @brief Next random number (xorshift32).
 * @param g The game.
 * @param n Upper limit.
 * @return A number from 0 to n-1.
 */
static unsigned long rnd(struct Game *g, unsigned long n)
{
    unsigned long x = g->rng;
    x ^= (x << 13) & 0xffffffffUL;
    x ^= x >> 17;
    x ^= (x << 5) & 0xffffffffUL;
    g->rng = x;
    return x % n;
}

/**
 * @brief Shuffle cards (Fisher-Yates).
 * @param g The game (random numbers).
 * @param c The cards.
 * @param n Their number.
 */
static void shuffle(struct Game *g, unsigned char *c, int n)
{
    int i;
    for (i = n - 1; i > 0; i--) {
        int j = (int)rnd(g, (unsigned long)i + 1);
        unsigned char t = c[i];
        c[i] = c[j];
        c[j] = t;
    }
}

/**
 * @brief Index of the first pile of a type.
 * @param g The game.
 * @param type The #PileType.
 * @return The pile or -1.
 */
static int first_of(const struct Game *g, int type)
{
    int i;
    for (i = 0; i < g->r->npiles; i++)
        if (g->r->piles[i].type == type) return i;
    return -1;
}

/**
 * @brief Top card of a pile.
 * @param g The game.
 * @param pile The pile.
 * @return The card or 0.
 */
static unsigned char top(const struct Game *g, int pile)
{
    const struct Pile *p = &g->p[pile];
    return p->n ? p->c[p->n - 1] : 0;
}

void game_init(struct Game *g)
{
    memset(g, 0, sizeof(*g));
}

void game_free(struct Game *g)
{
    free(g->undo);
    g->undo = NULL;
    g->nundo = g->maxundo = 0;
    free(g->redo);
    g->redo = NULL;
    g->nredo = g->maxredo = 0;
}

/*****************************************************************************/
/* points                                                                    */

/**
 * @brief Add points, keeping the lowest score of the rules.
 * @param g The game.
 * @param n The points (may be negative).
 */
static void add_score(struct Game *g, long n)
{
    const struct ScoreRule *sc = &g->r->score;
    g->score += n;
    if (sc->hasmin && g->score < sc->min) g->score = sc->min;
}

/*****************************************************************************/
/* undo                                                                      */

/**
 * @brief Push the current state onto a history (undo or redo).
 *
 * A full history drops its oldest step; if memory runs out, the step is
 * not kept.
 *
 * @param g The game.
 * @param[in,out] h The history (malloc, may be NULL).
 * @param[in,out] n Its used entries.
 * @param[in,out] max Its allocated entries.
 * @return The new step, or NULL.
 */
static struct Snapshot *push(struct Game *g, struct Snapshot **h, int *n, int *max)
{
    struct Snapshot *s;
    int i, k = 0;

    if (*n == *max) {
        if (*max >= MAXUNDO) {
            memmove(*h, *h + 1, (*n - 1) * sizeof(**h));
            (*n)--;
        } else {
            int m = *max ? *max * 2 : 32;
            struct Snapshot *u;
            if (m > MAXUNDO) m = MAXUNDO;
            if (!(u = realloc(*h, m * sizeof(*u)))) return NULL;
            *h = u;
            *max = m;
        }
    }
    s = &(*h)[(*n)++];
    for (i = 0; i < g->r->npiles; i++) {
        s->len[i] = (unsigned char)g->p[i].n;
        memcpy(s->cards + k, g->p[i].c, g->p[i].n);
        k += g->p[i].n;
    }
    s->redeals = g->redeals;
    s->moves = g->moves;
    s->score = g->score;
    s->rng = g->rng;
    return s;
}

/**
 * @brief Make a saved state the current one.
 * @param g The game.
 * @param s The step.
 */
static void restore(struct Game *g, const struct Snapshot *s)
{
    int i, k = 0;
    for (i = 0; i < g->r->npiles; i++) {
        g->p[i].n = s->len[i];
        memcpy(g->p[i].c, s->cards + k, s->len[i]);
        k += s->len[i];
    }
    g->redeals = s->redeals;
    g->moves = s->moves;
    g->score = s->score;
    g->rng = s->rng;
}

/**
 * @brief Save the current state as an undo step before a move; a new
 *        move ends what could be redone.
 * @param g The game.
 */
static void save(struct Game *g)
{
    push(g, &g->undo, &g->nundo, &g->maxundo);
    g->nredo = 0;
}

int game_undo(struct Game *g)
{
    struct Snapshot *r;
    long before;

    if (!g->nundo || game_won(g)) return 0;
    r = push(g, &g->redo, &g->nredo, &g->maxredo);
    restore(g, &g->undo[--g->nundo]);
    before = g->score;
    add_score(g, g->r->score.undo);
    /* the points of the undo stay when the move is redone */
    if (r) r->score += g->score - before;
    return 1;
}

int game_takeback(struct Game *g)
{
    if (!g->nundo) return 0;
    restore(g, &g->undo[--g->nundo]);
    return 1;
}

int game_redo(struct Game *g)
{
    if (!g->nredo || game_won(g)) return 0;
    push(g, &g->undo, &g->nundo, &g->maxundo);
    restore(g, &g->redo[--g->nredo]);
    return 1;
}

int game_can_redo(const struct Game *g)
{
    return g->nredo > 0 && !game_won(g);
}

/*****************************************************************************/
/* dealing                                                                   */

void game_deal(struct Game *g, const struct Rules *r, unsigned long seed)
{
    /* suits taken, in this order, when the variant has fewer than four:
     * spades, hearts, clubs, diamonds (rows of the card set: c d h s) */
    static const unsigned char order[4] = { 3, 2, 0, 1 };
    unsigned char deck[MAXCARDS];
    int n = 0, i, k, s, rk, nsuits = r->suits ? r->suits : 4;

    g->r = r;
    g->seed = seed ? seed : 1;
    g->rng = g->seed;
    g->redeals = g->moves = 0;
    g->score = 0;
    add_score(g, r->score.start);
    g->nundo = g->nredo = 0;
    memset(g->p, 0, sizeof(g->p));

    for (k = 0; k < r->decks; k++)
        for (s = 0; s < 4; s++)
            for (rk = 1; rk <= 13; rk++) deck[n++] = CARD_MAKE(order[s % nsuits], rk);
    /* a few rounds of warming up, small seeds give poor first numbers */
    for (i = 0; i < 8; i++) rnd(g, 2);
    shuffle(g, deck, n);

    /* Start: a card of a rank taken out first (Beleaguered Castle: the aces) */
    for (i = 0; i < r->npiles; i++)
        if (r->piles[i].start)
            for (k = 0; k < n; k++)
                if (CARD_RANK(deck[k]) == r->piles[i].start) {
                    g->p[i].c[g->p[i].n++] = deck[k] | CARD_UP;
                    memmove(deck + k, deck + k + 1, n - k - 1);
                    n--;
                    break;
                }

    k = 0;
    for (i = 0; i < r->npiles; i++) {
        const struct PileRule *pr = &r->piles[i];
        struct Pile *p = &g->p[i];
        for (s = 0; s < pr->deal_down && k < n; s++) p->c[p->n++] = deck[k++];
        for (s = 0; s < pr->deal_up && k < n; s++) p->c[p->n++] = deck[k++] | CARD_UP;
        if (pr->bottom) {
            /* Bottom: cards of a rank to the bottom, the others keep their order
             * (Baker's Dozen: the kings)                                     */
            unsigned char tmp[MAXCARDS];
            int m = 0, pass;
            for (pass = 0; pass < 2; pass++)
                for (s = 0; s < p->n; s++)
                    if ((CARD_RANK(p->c[s]) == pr->bottom) == (pass == 0)) tmp[m++] = p->c[s];
            memcpy(p->c, tmp, m);
        }
    }
    for (i = 0; i < r->npiles && k < n; i++)
        if (r->piles[i].deal_rest) {
            struct Pile *p = &g->p[i];
            int up = r->piles[i].type != PT_STOCK;
            while (k < n) p->c[p->n++] = deck[k++] | (up ? CARD_UP : 0);
        }

    if (r->engine == ENG_GAPS && r->remove)
        for (i = 0; i < r->npiles; i++)
            if (r->piles[i].type == PT_GAP && g->p[i].n && CARD_RANK(g->p[i].c[0]) == r->remove)
                g->p[i].n = 0;

    g->total = 0;
    for (i = 0; i < r->npiles; i++) g->total += g->p[i].n;
    g->base = 1;
    for (i = 0; i < r->npiles; i++)
        if (r->piles[i].type == PT_FOUNDATION && g->p[i].n) {
            g->base = CARD_RANK(g->p[i].c[0]);
            break;
        }
}

/*****************************************************************************/
/* rules of building                                                         */

/**
 * @brief May a card lie on another by a pile's build and suit rules?
 *
 * With Wrap the ranks go round: an ace on a king building up, a king on
 * an ace building down.
 *
 * @param pr The rules of the pile.
 * @param below The card below.
 * @param card The card put on it.
 * @return Non-zero if so.
 */
static int fits(const struct PileRule *pr, unsigned char below, unsigned char card)
{
    int a = CARD_RANK(below), b = CARD_RANK(card);
    int down = b == a - 1 || (pr->wrap && a == 1 && b == 13);
    int up = b == a + 1 || (pr->wrap && a == 13 && b == 1);
    switch (pr->build) {
    case BUILD_DOWN:   if (!down) return 0; break;
    case BUILD_UP:     if (!up) return 0; break;
    case BUILD_UPDOWN: if (!down && !up) return 0; break;
    case BUILD_ANY:    break;
    default:           return 0;
    }
    switch (pr->suit) {
    case SUIT_SAME:      return CARD_SUIT(below) == CARD_SUIT(card);
    case SUIT_ALTERNATE: return CARD_RED(below) != CARD_RED(card);
    case SUIT_DIFFERENT: return CARD_SUIT(below) != CARD_SUIT(card);
    default:             return 1;
    }
}

int game_fits(const struct Rules *r, int pile, unsigned char below, unsigned char card)
{
    return fits(&r->piles[pile], below, card);
}

/**
 * @brief May a card lie on another within a sequence moved as one?
 *
 * As fits(), but with the pile's MoveSuit rule if it has one: Spider
 * builds on any suit but moves only runs of one suit.
 *
 * @param pr The rules of the pile.
 * @param below The card below.
 * @param card The card on it.
 * @return Non-zero if so.
 */
static int move_fits(const struct PileRule *pr, unsigned char below, unsigned char card)
{
    struct PileRule m;
    if (pr->movesuit < 0) return fits(pr, below, card);
    m = *pr;
    m.suit = pr->movesuit;
    return fits(&m, below, card);
}

/**
 * @brief May count cards starting with card go on a pile (Tableau)?
 * @param g The game.
 * @param dst The pile.
 * @param card The lowest card moved.
 * @param count Number of cards moved.
 * @return Non-zero if so.
 */
static int accepts(const struct Game *g, int dst, unsigned char card, int count)
{
    const struct PileRule *pr = &g->r->piles[dst];
    const struct Pile *p = &g->p[dst];

    if (pr->type == PT_STOCK || pr->type == PT_WASTE || pr->runs) return 0;
    if (pr->max && p->n + count > pr->max) return 0;
    if (count > 1 && pr->type == PT_FOUNDATION) return 0;
    if (!p->n) {
        if (pr->base == BASE_NONE) return 0;
        if (pr->base == BASE_FIRST) return CARD_RANK(card) == g->base;
        return pr->base == BASE_ANY || CARD_RANK(card) == pr->base;
    }
    if (!(top(g, dst) & CARD_UP)) return 0;
    return fits(pr, top(g, dst), card);
}

int game_playable(const struct Game *g, int pile)
{
    const struct PileRule *pr = &g->r->piles[pile];
    if (!g->p[pile].n) return 0;
    if (pr->type == PT_WASTE) return 1;
    if (pr->type != PT_PYRAMID) return 0;
    if (pr->cover[0] >= 0 && g->p[pr->cover[0]].n) return 0;
    if (pr->cover[1] >= 0 && g->p[pr->cover[1]].n) return 0;
    return 1;
}

/**
 * @brief Longest sequence that may move at once by the rule Limited.
 *
 * Moving card by card through the free cells and the empty piles allows
 * (free cells + 1) * 2^(empty piles) cards; an empty target pile does
 * not count as a helper, nor does one that takes only a certain rank
 * (Eight Off: kings), since the cards could not wait there.
 *
 * @param g The game.
 * @param src The pile the cards come from (not counted when empty).
 * @param dst The target, -1 for any (the best case).
 * @return The number of cards.
 */
static int limited_max(const struct Game *g, int src, int dst)
{
    int i, cells = 0, empty = 0;
    for (i = 0; i < g->r->npiles; i++) {
        if (g->p[i].n || i == src || i == dst) continue;
        if (g->r->piles[i].type == PT_CELL) cells++;
        else if (g->r->piles[i].type == PT_TABLEAU && g->r->piles[i].base == BASE_ANY) empty++;
    }
    if (empty > 10) empty = 10;
    return (cells + 1) << empty;
}

int game_can_drag(const struct Game *g, int pile, int index)
{
    const struct PileRule *pr = &g->r->piles[pile];
    const struct Pile *p = &g->p[pile];
    int i;

    if (index < 0 || index >= p->n || !(p->c[index] & CARD_UP) || pr->runs || game_won(g)) return 0;
    switch (g->r->engine) {
    case ENG_PAIRS:
        return index == p->n - 1 && game_playable(g, pile);
    case ENG_GAPS:
        return pr->type == PT_GAP;
    }
    switch (pr->move) {
    case MOVE_TOP:
        return index == p->n - 1;
    case MOVE_SEQUENCE:
    case MOVE_LIMITED:
        for (i = index; i < p->n - 1; i++)
            if (!(p->c[i + 1] & CARD_UP) || !move_fits(pr, p->c[i], p->c[i + 1])) return 0;
        return pr->move == MOVE_SEQUENCE || p->n - index <= limited_max(g, pile, -1);
    case MOVE_ANY:
        return 1;
    }
    return 0;
}

/**
 * @brief Does a card fit into a gap of the grid (Gaps)?
 * @param g The game.
 * @param gap The empty grid place.
 * @param card The card.
 * @return Non-zero if so.
 */
static int gap_fits(const struct Game *g, int gap, unsigned char card)
{
    const struct PileRule *pr = &g->r->piles[gap];
    unsigned char left;
    if (pr->type != PT_GAP || g->p[gap].n) return 0;
    if (pr->col == 0) return CARD_RANK(card) == g->r->first;
    if (!(left = top(g, gap - 1))) return 0;
    return CARD_SUIT(left) == CARD_SUIT(card) && CARD_RANK(card) == CARD_RANK(left) + 1;
}

int game_can_drop(const struct Game *g, int src, int index, int dst)
{
    unsigned char card;

    if (src == dst || !game_can_drag(g, src, index)) return 0;
    card = g->p[src].c[index];
    switch (g->r->engine) {
    case ENG_PAIRS:
        if (g->r->piles[dst].type == PT_FOUNDATION) return CARD_RANK(card) == g->r->sum;
        return game_playable(g, dst) && CARD_RANK(card) + CARD_RANK(top(g, dst)) == g->r->sum;
    case ENG_GAPS:
        return gap_fits(g, dst, card);
    }
    if (g->r->piles[src].move == MOVE_LIMITED && g->p[src].n - index > limited_max(g, src, dst)) return 0;
    return accepts(g, dst, card, g->p[src].n - index);
}

/**
 * @brief Move cards from one pile to another, no checks, no undo step;
 *        adds the points of a move between the two pile types.
 * @param g The game.
 * @param src From.
 * @param index The lowest card moved.
 * @param dst To.
 * @param up Turn them face up.
 */
static void transfer(struct Game *g, int src, int index, int dst, int up)
{
    struct Pile *s = &g->p[src], *d = &g->p[dst];
    int i;
    add_score(g, g->r->score.move[g->r->piles[src].type][g->r->piles[dst].type]);
    for (i = index; i < s->n; i++) d->c[d->n++] = s->c[i] | (up ? CARD_UP : 0);
    s->n = index;
}

/**
 * @brief Turn up face-down top cards where the rules say so.
 * @param g The game.
 */
static void autoflip(struct Game *g)
{
    int i;
    for (i = 0; i < g->r->npiles; i++) {
        struct Pile *p = &g->p[i];
        if (g->r->piles[i].autoflip && p->n && !(p->c[p->n - 1] & CARD_UP)) {
            p->c[p->n - 1] |= CARD_UP;
            add_score(g, g->r->score.flip);
        }
    }
}

/**
 * @brief Does a tableau pile end in a complete run, king to ace in one suit?
 * @param g The game.
 * @param pile The pile.
 * @return Non-zero if so.
 */
static int complete_run(const struct Game *g, int pile)
{
    const struct Pile *p = &g->p[pile];
    int k, b = p->n - 13;
    if (b < 0) return 0;
    for (k = 0; k < 13; k++) {
        unsigned char c = p->c[b + k];
        if (!(c & CARD_UP) || CARD_RANK(c) != 13 - k || CARD_SUIT(c) != CARD_SUIT(p->c[b])) return 0;
    }
    return 1;
}

/**
 * @brief Move complete runs from the tableau to empty "Runs" foundations.
 *
 * Each run is one move from tableau to foundation for the points; it is
 * laid down from the ace up, so the king shows. Makes no undo step: the
 * runs go with the move or deal that completed them.
 *
 * @param g The game.
 */
static void collect_runs(struct Game *g)
{
    int i, j, k;
    for (i = 0; i < g->r->npiles; i++) {
        struct Pile *p = &g->p[i];
        if (g->r->piles[i].type != PT_TABLEAU) continue;
        while (complete_run(g, i)) {
            for (j = 0; j < g->r->npiles; j++)
                if (g->r->piles[j].type == PT_FOUNDATION && g->r->piles[j].runs && !g->p[j].n) break;
            if (j == g->r->npiles) return;
            for (k = 0; k < 13; k++) g->p[j].c[k] = p->c[--p->n];
            g->p[j].n = 13;
            add_score(g, g->r->score.move[PT_TABLEAU][PT_FOUNDATION]);
            autoflip(g);
        }
    }
}

int game_move(struct Game *g, int src, int index, int dst)
{
    int discard;

    if (!game_can_drop(g, src, index, dst)) return 0;
    save(g);
    if (g->r->engine == ENG_PAIRS) {
        if ((discard = first_of(g, PT_FOUNDATION)) < 0) discard = dst;
        transfer(g, src, g->p[src].n - 1, discard, 1);
        if (dst != discard) transfer(g, dst, g->p[dst].n - 1, discard, 1);
    } else
        transfer(g, src, index, dst, 0);
    autoflip(g);
    collect_runs(g);
    g->moves++;
    if (game_won(g)) add_score(g, g->r->score.win);
    return 1;
}

/**
 * @brief Are all copies of a card (one per deck) on the foundations?
 * @param g The game.
 * @param id The card, CARD_ID().
 * @return Non-zero if so.
 */
static int all_on_foundations(const struct Game *g, int id)
{
    int i, k, n = 0;
    for (i = 0; i < g->r->npiles; i++)
        if (g->r->piles[i].type == PT_FOUNDATION)
            for (k = 0; k < g->p[i].n; k++)
                if (CARD_ID(g->p[i].c[k]) == id) n++;
    if (CARD_SUIT(id) != 3 && (g->r->suits == 1 || (g->r->suits == 2 && CARD_SUIT(id) != 2)))
        return 1;   /* this suit is not in play */
    return n >= g->r->decks * 4 / (g->r->suits ? g->r->suits : 4);
}

/**
 * @brief May a card go to a foundation without being missed later?
 *
 * It is safe when no card that could still be built on it on another
 * pile is left: every card the build rules of a tableau or other
 * building pile would accept on it lies on the foundations already.
 * This holds for any build rule (alternate colours, same suit, any).
 *
 * @param g The game.
 * @param card The card.
 * @return Non-zero if safe.
 */
static int safe_up(const struct Game *g, unsigned char card)
{
    int i, j, id;
    for (i = 0; i < g->r->npiles; i++) {
        const struct PileRule *pr = &g->r->piles[i];
        if (pr->type == PT_FOUNDATION || pr->type == PT_STOCK || pr->type == PT_WASTE ||
            pr->build == BUILD_NONE || pr->max == 1)
            continue;
        /* a pile with the build rules of one checked before adds nothing */
        for (j = 0; j < i; j++) {
            const struct PileRule *q = &g->r->piles[j];
            if (q->type != PT_FOUNDATION && q->type != PT_STOCK && q->type != PT_WASTE && q->max != 1 &&
                q->build == pr->build && q->suit == pr->suit && q->wrap == pr->wrap)
                break;
        }
        if (j < i) continue;
        for (id = 1; id <= 52; id++)
            if (fits(pr, card | CARD_UP, (unsigned char)(id | CARD_UP)) && !all_on_foundations(g, id))
                return 0;
    }
    return 1;
}

int game_safe_move(const struct Game *g, struct Hint *h)
{
    int i, j, n;
    if (g->r->engine != ENG_TABLEAU || game_won(g)) return 0;
    for (i = 0; i < g->r->npiles; i++) {
        int t = g->r->piles[i].type;
        if ((t != PT_TABLEAU && t != PT_WASTE && t != PT_CELL) || !(n = g->p[i].n) ||
            !game_can_drag(g, i, n - 1) || !safe_up(g, g->p[i].c[n - 1]))
            continue;
        /* only to foundations built up: on Golf's (up or down) the choice is
         * the player's                                                     */
        for (j = 0; j < g->r->npiles; j++)
            if (g->r->piles[j].type == PT_FOUNDATION && g->r->piles[j].build == BUILD_UP &&
                game_can_drop(g, i, n - 1, j)) {
                h->kind = HINT_MOVE;
                h->src = i;
                h->index = n - 1;
                h->dst = j;
                return 1;
            }
    }
    return 0;
}

int game_autoplay(struct Game *g)
{
    struct Hint h;
    if (!game_safe_move(g, &h)) return 0;
    transfer(g, h.src, h.index, h.dst, 0);
    autoflip(g);
    g->moves++;
    if (game_won(g)) add_score(g, g->r->score.win);
    return 1;
}

int game_find_target(const struct Game *g, int src, int index, int foundations_only)
{
    int pass, i;
    for (pass = 0; pass < (foundations_only ? 1 : 2); pass++)
        for (i = 0; i < g->r->npiles; i++) {
            int f = g->r->piles[i].type == PT_FOUNDATION;
            if ((pass == 0) == f && game_can_drop(g, src, index, i)) return i;
        }
    return -1;
}

int game_redeals_left(const struct Game *g)
{
    int s = first_of(g, PT_STOCK);
    if (s < 0) return 0;
    if (g->r->engine != ENG_GAPS && (first_of(g, PT_WASTE) < 0 || g->r->piles[s].dealto != DEALTO_AUTO))
        return 0;
    if (g->r->piles[s].redeals == REDEALS_UNLIMITED) return REDEALS_UNLIMITED;
    return g->r->piles[s].redeals > g->redeals ? g->r->piles[s].redeals - g->redeals : 0;
}

/*****************************************************************************/
/* stock                                                                     */

/**
 * @brief Gaps: keep the sequences at the start of each row, shuffle the
 *        other cards and deal them again with one gap after each sequence.
 * @param g The game.
 */
static void reshuffle(struct Game *g)
{
    unsigned char rest[MAXCARDS];
    int n = 0, row, col, k;
    int base = first_of(g, PT_GAP), cols = g->r->gridcols;
    int keep[MAXPILES];

    for (row = 0; row < g->r->gridrows; row++) {
        int start = base + row * cols;
        for (k = 0; k < cols; k++) {
            unsigned char c = top(g, start + k);
            if (!c) break;
            if (k == 0 ? CARD_RANK(c) != g->r->first
                       : CARD_SUIT(c) != CARD_SUIT(top(g, start)) ||
                         CARD_RANK(c) != g->r->first + k) break;
        }
        keep[row] = k;
        for (col = k; col < cols; col++) {
            struct Pile *p = &g->p[start + col];
            if (p->n) rest[n++] = p->c[0];
            p->n = 0;
        }
    }
    shuffle(g, rest, n);
    k = 0;
    for (row = 0; row < g->r->gridrows; row++)
        for (col = keep[row] + 1; col < cols && k < n; col++) {
            struct Pile *p = &g->p[base + row * cols + col];
            p->c[0] = rest[k++];
            p->n = 1;
        }
}

/**
 * @brief Deal the top card of the stock face up onto a pile (no points).
 * @param g The game.
 * @param stock The stock.
 * @param dst The pile.
 */
static void deal_one(struct Game *g, int stock, int dst)
{
    struct Pile *s = &g->p[stock];
    g->p[dst].c[g->p[dst].n++] = s->c[--s->n] | CARD_UP;
}

/**
 * @brief May a stock without waste deal to the tableau now?
 *
 * Needs cards on the stock and, unless the stock's DealToEmpty allows
 * it, a card on every tableau pile (Spider).
 *
 * @param g The game.
 * @param stock The stock pile.
 * @return Non-zero if so.
 */
static int can_deal_tableau(const struct Game *g, int stock)
{
    int i;
    if (!g->p[stock].n) return 0;
    if (!g->r->piles[stock].dealempty)
        for (i = 0; i < g->r->npiles; i++)
            if (g->r->piles[i].type == PT_TABLEAU && !g->p[i].n) return 0;
    return 1;
}

/**
 * @brief Click on the stock: deal, turn the waste over or reshuffle.
 * @param g The game.
 * @param stock The stock pile.
 * @return Non-zero if something changed.
 */
static int stock_click(struct Game *g, int stock)
{
    const struct PileRule *pr = &g->r->piles[stock];
    struct Pile *s = &g->p[stock];
    int waste = first_of(g, PT_WASTE), i, k;

    if (g->r->engine == ENG_GAPS) {
        if (!game_redeals_left(g)) return 0;
        save(g);
        reshuffle(g);
        add_score(g, g->r->score.redeal);
        g->redeals++;
        g->moves++;
        return 1;
    }
    if (pr->dealto == DEALTO_FOUNDATION) {
        int f = first_of(g, PT_FOUNDATION);
        if (!s->n || f < 0) return 0;
        save(g);
        for (k = 0; k < pr->draw && s->n; k++) deal_one(g, stock, f);
        add_score(g, g->r->score.move[PT_STOCK][PT_FOUNDATION]);
        g->moves++;
        if (game_won(g)) add_score(g, g->r->score.win);
        return 1;
    }
    if (s->n && waste >= 0) {
        save(g);
        for (k = 0; k < pr->draw && s->n; k++) deal_one(g, stock, waste);
        g->moves++;
        return 1;
    }
    if (waste < 0) {
        /* no waste: one card to every tableau pile (Spider style); the
         * points of Stock>Tableau count once per deal                  */
        if (!can_deal_tableau(g, stock)) return 0;
        save(g);
        for (i = 0; i < g->r->npiles && s->n; i++)
            if (g->r->piles[i].type == PT_TABLEAU) deal_one(g, stock, i);
        add_score(g, g->r->score.move[PT_STOCK][PT_TABLEAU]);
        collect_runs(g);
        g->moves++;
        if (game_won(g)) add_score(g, g->r->score.win);
        return 1;
    }
    if (waste >= 0 && g->p[waste].n && game_redeals_left(g)) {
        struct Pile *w = &g->p[waste];
        save(g);
        while (w->n) s->c[s->n++] = w->c[--w->n] & ~CARD_UP;
        add_score(g, g->r->score.redeal);
        g->redeals++;
        g->moves++;
        return 1;
    }
    return 0;
}

/*****************************************************************************/
/* clicks                                                                    */

/**
 * @brief Gaps: click on a gap or a card.
 * @param g The game.
 * @param pile The grid place.
 * @return Non-zero if a card moved.
 */
static int gaps_click(struct Game *g, int pile)
{
    int i;
    if (g->p[pile].n) {
        /* the card: into the gap it fits; a first rank prefers a gap of a
         * row it does not already start                                  */
        if (g->r->piles[pile].col == 0 && CARD_RANK(top(g, pile)) == g->r->first) return 0;
        for (i = 0; i < g->r->npiles; i++)
            if (game_can_drop(g, pile, 0, i)) return game_move(g, pile, 0, i);
        return 0;
    }
    /* the gap: fetch the card that fits */
    for (i = 0; i < g->r->npiles; i++)
        if (g->r->piles[i].type == PT_GAP && g->p[i].n &&
            !(g->r->piles[i].col == 0 && CARD_RANK(top(g, i)) == g->r->first) &&
            game_can_drop(g, i, 0, pile))
            return game_move(g, i, 0, pile);
    return 0;
}

int game_click(struct Game *g, int pile, int index)
{
    const struct PileRule *pr = &g->r->piles[pile];
    struct Pile *p = &g->p[pile];

    if (game_won(g)) return 0;
    if (pr->type == PT_STOCK) return stock_click(g, pile);
    if (g->r->engine == ENG_GAPS && pr->type == PT_GAP) return g->r->autofill && gaps_click(g, pile);
    if (pr->type == PT_TABLEAU && index >= 0 && index == p->n - 1 && !(p->c[index] & CARD_UP)) {
        save(g);
        p->c[index] |= CARD_UP;
        add_score(g, g->r->score.flip);
        g->moves++;
        return 1;
    }
    return 0;
}

int game_dblclick(struct Game *g, int pile, int index)
{
    const struct PileRule *pr = &g->r->piles[pile];
    int t;

    if (pr->type == PT_STOCK || g->r->engine == ENG_GAPS) return game_click(g, pile, index);
    if (index < 0 || index != g->p[pile].n - 1 || game_won(g)) return 0;
    if (g->r->engine == ENG_PAIRS) {
        if ((t = first_of(g, PT_FOUNDATION)) < 0) return 0;
        return game_move(g, pile, index, t);
    }
    if ((t = game_find_target(g, pile, index, 1)) < 0) return game_click(g, pile, index);
    return game_move(g, pile, index, t);
}

/*****************************************************************************/
/* hints                                                                     */

/**
 * @brief Could a card go on a foundation now?
 * @param g The game.
 * @param card The card.
 * @return Non-zero if so.
 */
static int to_foundation(const struct Game *g, unsigned char card)
{
    int j;
    for (j = 0; j < g->r->npiles; j++)
        if (g->r->piles[j].type == PT_FOUNDATION && accepts(g, j, card, 1)) return 1;
    return 0;
}

/**
 * @brief Does only an empty tableau pile keep the stock from dealing?
 * @param g The game.
 * @return Non-zero if so.
 */
static int deal_blocked(const struct Game *g)
{
    int stock = first_of(g, PT_STOCK);
    return stock >= 0 && first_of(g, PT_WASTE) < 0 && g->r->piles[stock].dealto == DEALTO_AUTO &&
           g->p[stock].n && !can_deal_tableau(g, stock);
}

/**
 * @brief Is a move worth making (see game_hint())?
 *
 * @param g The game.
 * @param src From.
 * @param index The lowest card.
 * @param dst To.
 * @return Non-zero if so.
 */
static int useful(const struct Game *g, int src, int index, int dst)
{
    const struct PileRule *s = &g->r->piles[src], *d = &g->r->piles[dst];
    const struct Pile *p = &g->p[src];
    int blocked;

    switch (g->r->engine) {
    case ENG_PAIRS:
        return 1;
    case ENG_GAPS:
        return !(s->col == 0 && d->col == 0 && CARD_RANK(p->c[index]) == g->r->first);
    }
    if (s->type == PT_FOUNDATION) return 0;
    if (d->type == PT_CELL)
        /* into a cell only to free a card that is useful at once */
        return s->type == PT_TABLEAU && index > 0 &&
               (!(p->c[index - 1] & CARD_UP) || to_foundation(g, p->c[index - 1]));
    if (d->type == PT_FOUNDATION || s->type != PT_TABLEAU) return 1;
    /* an empty pile keeps the stock from dealing (Spider): fill it with a
     * card not built on the one below (so it cannot go back), and do not
     * empty another pile                                                 */
    blocked = deal_blocked(g);
    if (index == 0) return !blocked && g->p[dst].n > 0;     /* empties a pile */
    if (blocked && d->type == PT_TABLEAU && !g->p[dst].n && !fits(s, p->c[index - 1], p->c[index]))
        return 1;
    if (!(p->c[index - 1] & CARD_UP) || to_foundation(g, p->c[index - 1])) return 1;
    /* dealt face up (Beleaguered Castle, Yukon): a card that is not built
     * on the one below leaves a pile that was in the way; it then lies on
     * a card it fits on (or alone) and is never moved back, so the hints
     * cannot go round in circles                                         */
    if (!fits(s, p->c[index - 1], p->c[index])) return 1;
    /* joins a run it is not part of yet (MoveSuit: a card of its suit) */
    return s->movesuit >= 0 && d->type == PT_TABLEAU && g->p[dst].n &&
           !move_fits(s, p->c[index - 1], p->c[index]) && move_fits(d, top(g, dst), p->c[index]);
}

/**
 * @brief The cards that would turn up on the waste by clicking the stock.
 *
 * Plays through the stock on copies, with the cards drawn per click; if
 * a redeal is left, also one pass after turning the waste over (every
 * further pass is the same, as nothing else changes).
 *
 * @param g The game.
 * @param[out] out The cards (2 * MAXCARDS entries).
 * @return Their number.
 */
static int stock_cards(const struct Game *g, unsigned char *out)
{
    unsigned char s[MAXCARDS], w[MAXCARDS];
    int stock = first_of(g, PT_STOCK), waste = first_of(g, PT_WASTE), ns, nw, n = 0, pass, k, draw;

    if (stock < 0 || waste < 0) return 0;
    draw = g->r->piles[stock].draw;
    ns = g->p[stock].n;
    nw = g->p[waste].n;
    memcpy(s, g->p[stock].c, ns);
    memcpy(w, g->p[waste].c, nw);
    for (pass = 0; pass < 2; pass++) {
        while (ns) {
            for (k = 0; k < draw && ns; k++) w[nw++] = s[--ns];
            out[n++] = w[nw - 1];
        }
        if (pass || !nw || !game_redeals_left(g)) break;
        while (nw) s[ns++] = w[--nw];
    }
    return n;
}

/**
 * @brief Would clicking the stock bring a card into play?
 * @param g The game.
 * @return Non-zero if so.
 */
static int stock_helps(const struct Game *g)
{
    static unsigned char c[2 * MAXCARDS];
    int stock = first_of(g, PT_STOCK), n, i, j;

    if (stock < 0) return 0;
    if (g->r->engine == ENG_GAPS) return game_redeals_left(g) != 0;
    if (g->r->piles[stock].dealto == DEALTO_FOUNDATION) return g->p[stock].n > 0;
    if (first_of(g, PT_WASTE) < 0) return can_deal_tableau(g, stock);
    n = stock_cards(g, c);
    for (i = 0; i < n; i++) {
        if (g->r->engine == ENG_PAIRS) {
            if (CARD_RANK(c[i]) == g->r->sum) return 1;
            for (j = 0; j < g->r->npiles; j++)
                if (g->r->piles[j].type == PT_PYRAMID && game_playable(g, j) &&
                    CARD_RANK(c[i]) + CARD_RANK(top(g, j)) == g->r->sum) return 1;
        } else
            for (j = 0; j < g->r->npiles; j++)
                if ((g->r->piles[j].type == PT_FOUNDATION || g->r->piles[j].type == PT_TABLEAU) &&
                    accepts(g, j, c[i] | CARD_UP, 1)) return 1;
    }
    return 0;
}

int game_cell_move(const struct Game *g, struct Hint *h)
{
    int i, j;
    if (game_won(g)) return 0;
    for (j = 0; j < g->r->npiles; j++) {
        if (g->r->piles[j].type != PT_CELL || g->p[j].n) continue;
        for (i = 0; i < g->r->npiles; i++)
            if (g->r->piles[i].type == PT_TABLEAU && g->p[i].n > 1 &&
                game_can_drop(g, i, g->p[i].n - 1, j)) {
                h->kind = HINT_MOVE;
                h->src = i;
                h->index = g->p[i].n - 1;
                h->dst = j;
                return 1;
            }
    }
    return 0;
}

int game_hint(const struct Game *g, struct Hint *h)
{
    const struct Rules *r = g->r;
    int pass, i, k, j;

    if (game_won(g)) {
        h->kind = HINT_NONE;
        h->src = -1;
        return HINT_NONE;
    }
    /* moves of cards; pass 0: to the foundations (Tableau) */
    for (pass = 0; pass < 2; pass++)
        for (i = 0; i < r->npiles; i++)
            for (k = 0; k < g->p[i].n; k++) {
                if (!game_can_drag(g, i, k)) continue;
                for (j = 0; j < r->npiles; j++) {
                    if ((r->engine == ENG_TABLEAU && (r->piles[j].type == PT_FOUNDATION) != (pass == 0)) ||
                        (r->engine != ENG_TABLEAU && pass == 0))
                        continue;
                    if (game_can_drop(g, i, k, j) && useful(g, i, k, j)) {
                        h->kind = HINT_MOVE;
                        h->src = i;
                        h->index = k;
                        h->dst = j;
                        return HINT_MOVE;
                    }
                }
            }
    h->dst = -1;
    h->index = -1;
    /* a face-down top card to turn up */
    if (r->engine == ENG_TABLEAU)
        for (i = 0; i < r->npiles; i++)
            if (r->piles[i].type == PT_TABLEAU && g->p[i].n && !(top(g, i) & CARD_UP)) {
                h->kind = HINT_CLICK;
                h->src = i;
                return HINT_CLICK;
            }
    if (stock_helps(g)) {
        h->kind = HINT_CLICK;
        h->src = first_of(g, PT_STOCK);
        return HINT_CLICK;
    }
    h->kind = HINT_NONE;
    h->src = -1;
    return HINT_NONE;
}

/*****************************************************************************/
/* end of the game                                                           */

int game_won(const struct Game *g)
{
    const struct Rules *r = g->r;
    int i, n = 0, row, k;

    switch (r->win) {
    case WIN_FOUNDATIONS:
    case WIN_ALL:
        for (i = 0; i < r->npiles; i++)
            if (r->piles[i].type == PT_FOUNDATION) n += g->p[i].n;
        return n == g->total;
    case WIN_PYRAMID:
        for (i = 0; i < r->npiles; i++)
            if (r->piles[i].type == PT_PYRAMID && g->p[i].n) return 0;
        return 1;
    case WIN_TABLEAU:
        for (i = 0; i < r->npiles; i++)
            if (r->piles[i].type == PT_TABLEAU && g->p[i].n) return 0;
        return 1;
    case WIN_GAPS: {
        int base = first_of(g, PT_GAP), len = 14 - r->first;
        if (base < 0) return 0;
        if (len > r->gridcols) len = r->gridcols;
        for (row = 0; row < r->gridrows; row++) {
            int start = base + row * r->gridcols;
            unsigned char c0 = top(g, start);
            for (k = 0; k < len; k++) {
                unsigned char c = top(g, start + k);
                if (!c || CARD_SUIT(c) != CARD_SUIT(c0) || CARD_RANK(c) != r->first + k) return 0;
            }
        }
        return 1;
    }
    }
    return 0;
}
