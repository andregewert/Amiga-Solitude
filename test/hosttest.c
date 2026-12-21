/**
 * @file hosttest.c
 * @brief Host test of rules.c, game.c and layout.c (ASan/UBSan).
 *
 * Reads the rule files given on the command line, checks the deal of
 * each variant, a few hand-made situations, and plays many random games:
 * after every move the cards must still be the same set, and undoing all
 * moves must give back the deal. Prints "ok"/"FAIL" lines; exits with 1
 * on a failure.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rules.h"
#include "game.h"
#include "layout.h"
#include "solver.h"
#include "scores.h"

/** Failures so far. */
static int failures;

/** Report a check. */
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL %s: %s (line %d)\n", name, what, __LINE__); failures++; } } while (0)

/**
 * @brief High scores: order, full list, text form and broken lines.
 */
static void test_scores(void)
{
    const char *name = "scores";
    static struct ScoreList l, m;
    struct Score s;
    char text[4096], line[SCORELINELEN], last[SCORENAMELEN];
    int i;

    memset(&l, 0, sizeof(l));
    memset(&s, 0, sizeof(s));
    for (i = 0; i < 12; i++) {      /* 0, 10 ... 110 points: the best ten stay */
        s.score = 10 * i;
        s.secs = 100;
        s.moves = 50;
        strcpy(s.name, "A, B=C");
        CHECK(scores_insert(&l, &s, 1) == 0, "best goes first");
    }
    CHECK(l.n == MAXSCORES && l.e[0].score == 110 && l.e[9].score == 20, "ten best");
    s.score = 20;
    CHECK(scores_place(&l, &s, 1) == -1, "equal to the last: no place");
    s.secs = 99;
    CHECK(scores_place(&l, &s, 1) == 9, "faster: last place");
    s.score = -5;
    CHECK(scores_place(&l, &s, 1) == -1, "too few points");
    CHECK(scores_place(&l, &s, 0) == 0, "without points the time counts");
    s.secs = 100;
    s.moves = 49;
    CHECK(scores_place(&l, &s, 0) == 0, "then the moves");

    l.e[9].score = -20;
    l.e[9].number = 999999;
    l.e[9].day = 17800;
    strcpy(text, "; head\n@name=Andr\xe9\nGame:1=1,2\nGame:1=1,2,3,\nGame:1=x\nGame:11=1,2,3,4,5,other\n");
    for (i = 0; i < l.n; i++) {
        scores_line(line, "Game:1", &l.e[i]);
        strcat(text, line);
    }
    scores_parse(text, "Game:1", 1, &m);
    CHECK(m.n == l.n && !memcmp(m.e, l.e, sizeof(l.e)), "read back what was written");
    scores_parse(text, "Game:11", 1, &m);
    CHECK(m.n == 1 && m.e[0].day == 5 && !strcmp(m.e[0].name, "other"), "other key");
    scores_parse(text, "Game", 1, &m);
    CHECK(m.n == 0, "unknown key");
    scores_lastname(text, last);
    CHECK(!strcmp(last, "Andr\xe9"), "last name");
    scores_parse("Game:1=1,2,3,4,5,a name that is much too long for the list", "Game:1", 1, &m);
    CHECK(m.n == 1 && strlen(m.e[0].name) == SCORENAMELEN - 1, "long name cut, no newline at the end");
    scores_parse("", "Game:1", 1, &m);
    scores_lastname("", last);
    CHECK(m.n == 0 && !last[0], "empty file");
    printf("ok   %s\n", name);
}

/**
 * @brief Read a whole file.
 * @param path The file.
 * @param[out] len Its length.
 * @return The contents (malloc) or NULL.
 */
static char *load(const char *path, long *len)
{
    FILE *f = fopen(path, "rb");
    char *buf;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *len = ftell(f);
    fseek(f, 0, SEEK_SET);
    buf = malloc(*len + 1);
    if (fread(buf, 1, *len, f) != (size_t)*len) *len = 0;
    fclose(f);
    return buf;
}

/**
 * @brief Count the cards of a game by identity.
 * @param g The game.
 * @param[out] hist Number of each card 1-52.
 * @return Number of cards.
 */
static int census(const struct Game *g, int hist[53])
{
    int i, k, n = 0;
    memset(hist, 0, 53 * sizeof(int));
    for (i = 0; i < g->r->npiles; i++)
        for (k = 0; k < g->p[i].n; k++) {
            hist[CARD_ID(g->p[i].c[k])]++;
            n++;
        }
    return n;
}

/**
 * @brief Do two games have the same cards on the same piles?
 * @param a One game.
 * @param b The other.
 * @return Non-zero if so.
 */
static int same_piles(const struct Game *a, const struct Game *b)
{
    int i;
    for (i = 0; i < a->r->npiles; i++)
        if (a->p[i].n != b->p[i].n || memcmp(a->p[i].c, b->p[i].c, a->p[i].n)) return 0;
    return 1;
}

/**
 * @brief Every variant: each card of the decks is dealt exactly once
 *        (Gaps: without the removed rank), face down only below others.
 * @param name Name of the variant.
 * @param r The variant.
 */
static void test_deal(const char *name, const struct Rules *r)
{
    struct Game g;
    int hist[53], i, k, want = 52 * r->decks;
    game_init(&g);
    game_deal(&g, r, 99);
    if (r->engine == ENG_GAPS && r->remove) want -= 4 * r->decks;
    CHECK(census(&g, hist) == want, "number of cards dealt");
    for (i = 1; i <= 52; i++) {
        /* suits in play: spades (3), hearts (2), clubs, diamonds */
        int s = CARD_SUIT(i), in = s == 3 || (s == 2 && r->suits >= 2) || r->suits == 4;
        if (!(r->engine == ENG_GAPS && CARD_RANK(i) == r->remove))
            CHECK(hist[i] == (in ? r->decks * 4 / r->suits : 0), "each card once per deck and suit");
    }

    for (i = 0; i < r->npiles; i++)
        if (r->piles[i].type == PT_TABLEAU && g.p[i].n)
            for (k = 0; k < g.p[i].n; k++)
                if (!(g.p[i].c[k] & CARD_UP)) CHECK(k < g.p[i].n - 1, "no face-down top card");
    {
        /* a game number gives always the same deal, another one another */
        static struct Game g2;
        game_init(&g2);
        game_deal(&g2, r, 99);
        CHECK(same_piles(&g, &g2), "same number, same deal");
        game_deal(&g2, r, 100);
        CHECK(!same_piles(&g, &g2), "other number, other deal");
        game_free(&g2);
    }
    printf("ok   %s: deal of %d cards\n", name, want);
    game_free(&g);

}

/**
 * @brief Count the piles of a type and their cards.
 * @param g The game.
 * @param type The pile type.
 * @param[out] cards Cards on them.
 * @return Number of piles.
 */
static int piles_of(const struct Game *g, int type, int *cards)
{
    int i, n = 0;
    *cards = 0;
    for (i = 0; i < g->r->npiles; i++)
        if (g->r->piles[i].type == type) n++, *cards += g->p[i].n;
    return n;
}

/**
 * @brief Make one random legal action: a move, else a click on the stock.
 * @param g The game.
 * @return Non-zero if something changed.
 */
static int random_action(struct Game *g)
{
    int tries, np = g->r->npiles;
    for (tries = 0; tries < 400; tries++) {
        int src = rand() % np, dst = rand() % np, n = g->p[src].n, idx;
        if (!n) continue;
        idx = rand() % n;
        if (game_can_drop(g, src, idx, dst)) return game_move(g, src, idx, dst);
    }
    for (tries = 0; tries < np; tries++) {
        int p = rand() % np;
        if (game_click(g, p, g->p[p].n - 1)) return 1;
    }
    return 0;
}

/**
 * @brief Random games, every second one with automatic moves to the
 *        foundations: card set kept, undo back to the deal.
 * @param name Name of the variant.
 * @param r The variant.
 */
static void random_games(const char *name, const struct Rules *r)
{
    struct Game g, start;
    int h0[53], h[53], game, step, moves, won = 0;
    game_init(&g);
    for (game = 0; game < 200; game++) {
        int n0;
        game_deal(&g, r, 1000 + game);
        start = g;
        n0 = census(&g, h0);
        moves = 0;
        for (step = 0; step < 300 && !game_won(&g); step++) {
            if (!random_action(&g)) break;
            moves++;
            if (game % 2)                   /* every second game with automatic moves */
                while (game_autoplay(&g)) ;
            if (r->engine == ENG_GAPS || r->engine == ENG_TABLEAU) {
                CHECK(census(&g, h) == n0 && !memcmp(h, h0, sizeof(h)), "cards lost or doubled");
            }
        }
        if (game_won(&g)) {
            /* a won game is over: no more moves, not even undo */
            struct Hint h;
            won++;
            CHECK(!game_undo(&g) && game_hint(&g, &h) == HINT_NONE && !random_action(&g), "moves after the win");
            continue;
        }
        {
            /* back to the deal and all the way forward again */
            struct Game end = g;            /* shares the histories: only compared */
            int undone = 0;
            while (game_undo(&g)) moves--, undone++;
            CHECK(moves == 0 || g.nundo == 0, "undo steps");
            CHECK(same_piles(&g, &start) && g.moves == 0 && g.redeals == 0, "undo does not restore the deal");
            CHECK(g.nredo == undone || undone > 500, "a redo step for every undo");
            while (game_redo(&g)) undone--;
            CHECK(undone == 0 && same_piles(&g, &end) && g.moves == end.moves && g.redeals == end.redeals,
                  "redo does not restore the end");
            while (game_undo(&g)) ;
        }
    }
    printf("ok   %s: 200 random games (%d won)\n", name, won);
    game_free(&g);
}

/**
 * @brief Games played by the hints alone: every hint can be carried out,
 *        and the games end (won or no hint left) in reasonable time.
 * @param name Name of the variant.
 * @param r The variant.
 */
static void hint_games(const char *name, const struct Rules *r)
{
    struct Game g;
    struct Hint h;
    int game, step, won = 0, stuck = 0;
    game_init(&g);
    for (game = 0; game < 100; game++) {
        game_deal(&g, r, 5000 + game);
        for (step = 0; step < 5000 && !game_won(&g); step++) {
            int kind = game_hint(&g, &h);
            if (kind == HINT_NONE) break;
            if (kind == HINT_MOVE) {
                CHECK(game_can_drop(&g, h.src, h.index, h.dst), "hint is a legal move");
                CHECK(game_move(&g, h.src, h.index, h.dst), "hint move");
            } else
                CHECK(game_click(&g, h.src, g.p[h.src].n - 1), "hint click changes the game");
        }
        CHECK(step < 5000, "hints end");
        if (game_won(&g)) won++;
        else stuck++;
        CHECK(game_won(&g) || game_hint(&g, &h) == HINT_NONE, "no hint when stuck");
    }
    printf("ok   %s: 100 games by hints (%d won, %d stuck)\n", name, won, stuck);
    game_free(&g);
}

/**
 * @brief Positions with and without useful moves.
 * @param text The rule file (Klondike or Gaps).
 * @param len Its length.
 * @param engine Its engine.
 */
static void test_hints(const char *text, long len, int engine)
{
    static struct Rules r;
    struct Game g;
    struct Hint h;
    unsigned char choice[MAXOPTIONS] = { 0 };
    const char *name = engine == ENG_GAPS ? "Gaps: hints" : "Klondike: hints";
    int errline, i, k;

    if (engine == ENG_GAPS) choice[1] = 2;  /* reshuffles: never */
    CHECK(rules_parse(text, len, &r, &errline, NULL, choice), "parse");
    game_init(&g);
    game_deal(&g, &r, 7);
    for (i = 0; i < r.npiles; i++) g.p[i].n = 0;
    if (engine == ENG_GAPS) {
        /* each row: ten cards, the king, a gap: nothing fits */
        int n = 0, row;
        unsigned char c[44];
        for (k = 0; k < 4; k++)
            for (i = 2; i <= 12; i++) c[n++] = CARD_MAKE(k, i) | CARD_UP;
        n = 0;
        for (row = 0; row < 4; row++) {
            for (i = 0; i < 11; i++) {
                g.p[row * 13 + i].c[0] = c[n++];
                g.p[row * 13 + i].n = 1;
            }
            g.p[row * 13 + 11].c[0] = CARD_MAKE(row, 13) | CARD_UP;
            g.p[row * 13 + 11].n = 1;
        }
        /* the twos of the first two rows swapped: else the game is won */
        g.p[0].c[0] = CARD_MAKE(1, 2) | CARD_UP;
        g.p[13].c[0] = CARD_MAKE(0, 2) | CARD_UP;
        CHECK(!game_won(&g), "not won");
        CHECK(game_hint(&g, &h) == HINT_NONE, "gaps behind kings, no reshuffle");
        choice[1] = 0;
        rules_parse(text, len, &r, &errline, NULL, choice);
        CHECK(game_hint(&g, &h) == HINT_CLICK && r.piles[h.src].type == PT_STOCK, "reshuffle left");
        /* a gap after the jack of clubs (row 0, column 9 is the jack) */
        g.p[12].c[0] = g.p[10].c[0];     /* the queen moves on, column 10 is a gap */
        g.p[12].n = 1;
        g.p[10].n = 0;
        CHECK(game_hint(&g, &h) == HINT_MOVE && h.dst == 10 && h.src == 12, "queen into the gap");
    } else {
        /* tableau 0: black seven, red six on it; tableau 1: another black seven */
        int t0 = 6, t1 = 7;
        g.p[t0].c[0] = CARD_MAKE(3, 7) | CARD_UP;
        g.p[t0].c[1] = CARD_MAKE(2, 6) | CARD_UP;
        g.p[t0].n = 2;
        g.p[t1].c[0] = CARD_MAKE(0, 7) | CARD_UP;
        g.p[t1].n = 1;
        CHECK(game_can_drop(&g, t0, 1, t1), "the six may move");
        CHECK(game_hint(&g, &h) == HINT_NONE, "six between sevens is pointless");
        g.p[t0].c[0] = CARD_MAKE(3, 7);    /* now it lies on a face-down card */
        CHECK(game_hint(&g, &h) == HINT_MOVE && h.src == t0 && h.index == 1 && h.dst == t1, "uncovering move");
        g.p[t0].c[0] = CARD_MAKE(3, 7) | CARD_UP;
        g.p[1].c[0] = CARD_MAKE(1, 1) | CARD_UP;   /* an ace on the waste */
        g.p[1].n = 1;
        CHECK(game_hint(&g, &h) == HINT_MOVE && h.src == 1 && r.piles[h.dst].type == PT_FOUNDATION, "ace first");
        g.p[1].n = 0;
        g.p[0].c[0] = CARD_MAKE(1, 1);             /* the ace in the stock */
        g.p[0].c[1] = CARD_MAKE(1, 9);
        g.p[0].n = 2;
        CHECK(game_hint(&g, &h) == HINT_CLICK && h.src == 0, "dealing brings the ace");
        g.p[0].c[0] = CARD_MAKE(1, 9);
        CHECK(game_hint(&g, &h) == HINT_NONE, "stock without use");
    }
    printf("ok   %s\n", name);
    game_free(&g);
}

/**
 * @brief A reserve (cells with "Base = None", King Albert): dealt one card
 *        each, its cards play out, but no card goes into an empty cell.
 * @param name Name of the variant.
 * @param r The variant (with a reserve).
 */
static void test_reserve(const char *name, const struct Rules *r)
{
    struct Game g;
    struct Hint h;
    int i, t = -1, c = -1;
    game_init(&g);
    game_deal(&g, r, 11);
    for (i = 0; i < r->npiles; i++) {
        if (r->piles[i].type == PT_CELL) {
            CHECK(g.p[i].n == 1 && (g.p[i].c[0] & CARD_UP), "one card face up in each cell");
            if (c < 0) c = i;
        }
        if (r->piles[i].type == PT_TABLEAU && t < 0) t = i;
    }
    CHECK(game_can_drag(&g, c, 0), "a reserve card can be played");
    g.p[c].n = 0;
    CHECK(!game_can_drop(&g, t, g.p[t].n - 1, c), "no card into the reserve");
    CHECK(!game_cell_move(&g, &h), "no cell move into the reserve");
    printf("ok   %s: reserve\n", name);
    game_free(&g);
}

/**
 * @brief Free cells: a card may go into an empty cell, not into a full one.
 * @param name Name of the variant.
 * @param r The variant (with cells).
 */
static void test_cells(const char *name, const struct Rules *r)
{
    struct Game g;
    struct Hint h;
    int i;
    game_init(&g);
    game_deal(&g, r, 11);
    CHECK(game_cell_move(&g, &h) && game_can_drop(&g, h.src, h.index, h.dst) &&
          r->piles[h.dst].type == PT_CELL, "card into a free cell");
    for (i = 0; i < r->npiles; i++)
        if (r->piles[i].type == PT_CELL) {
            g.p[i].c[0] = CARD_MAKE(0, 13) | CARD_UP;
            g.p[i].n = 1;
        }
    CHECK(!game_cell_move(&g, &h), "no cell move with full cells");
    if (r->piles[r->npiles - 1].move == MOVE_LIMITED) {
        /* tableau 0: nine of spades, eight of hearts, seven of clubs (same suit:
         * all spades); tableau 1: ten of hearts (spades); the other piles a king
         * each, all cells full */
        int t = 0, cell[MAXPILES], nc = 0, same = 0;
        for (i = 0; i < r->npiles; i++) {
            if (r->piles[i].type == PT_CELL) cell[nc++] = i;
            if (r->piles[i].type == PT_TABLEAU) {
                if (!t) t = i;
                if (r->piles[i].suit == SUIT_SAME) same = 1;
                g.p[i].c[0] = CARD_MAKE(1, 13) | CARD_UP;
                g.p[i].n = 1;
            }
            if (r->piles[i].type == PT_FOUNDATION) g.p[i].n = 0;
        }
        g.p[t].c[0] = CARD_MAKE(3, 9) | CARD_UP;
        g.p[t].c[1] = CARD_MAKE(same ? 3 : 2, 8) | CARD_UP;
        g.p[t].c[2] = CARD_MAKE(same ? 3 : 0, 7) | CARD_UP;
        g.p[t].n = 3;
        g.p[t + 1].c[0] = CARD_MAKE(same ? 3 : 2, 10) | CARD_UP;
        CHECK(game_can_drag(&g, t, 2) && !game_can_drag(&g, t, 1), "full cells: one card");
        g.p[cell[0]].n = g.p[cell[1]].n = 0;
        CHECK(game_can_drop(&g, t, 0, t + 1), "two free cells: three cards");
        g.p[cell[1]].n = 1;
        CHECK(!game_can_drop(&g, t, 0, t + 1), "one free cell: not three");
        g.p[cell[0]].n = 1;
        g.p[t + 2].n = 0;                       /* an empty pile, no free cell */
        if (r->piles[t + 2].base == BASE_ANY) {
            CHECK(game_can_drag(&g, t, 1) && !game_can_drag(&g, t, 0), "empty pile: two cards");
            CHECK(!game_can_drop(&g, t, 1, t + 2) && game_can_drop(&g, t, 2, t + 2),
                  "into the empty pile: one card");
            CHECK(game_move(&g, t, 2, t + 2) && g.p[t].n == 2, "move");
        } else
            CHECK(!game_can_drag(&g, t, 1) && !game_can_drop(&g, t, 2, t + 2),
                  "empty pile for kings only: no help, takes no seven");
    }
    printf("ok   %s: free cells\n", name);
    game_free(&g);
}

/**
 * @brief Is a path the rule file of a certain variant?
 * @param path The path.
 * @param variant Its name without ".rules", e.g. "Klondike" (not
 *        "DoubleKlondike").
 * @return Non-zero if so.
 */
static int is_file(const char *path, const char *variant)
{
    const char *base = strrchr(path, '/');
    size_t n = strlen(variant);
    base = base ? base + 1 : path;
    return !strncmp(base, variant, n) && !strcmp(base + n, ".rules");
}

/**
 * @brief Checks of Golf: the stock deals onto the foundation, which is
 *        built up or down, never by auto-move; won with empty columns.
 * @param name Name of the variant.
 * @param r The variant (stock 0, foundation 1, columns 2 to 8).
 */
static void test_golf(const char *name, const struct Rules *r)
{
    struct Game g;
    int i, cards, stock = 0, f = 1, t = 2;
    game_init(&g);
    game_deal(&g, r, 5);
    CHECK(piles_of(&g, PT_TABLEAU, &cards) == 7 && cards == 35 && g.p[f].n == 1 && g.p[stock].n == 16,
          "deal: 35 cards in columns, one on the foundation");
    CHECK(game_redeals_left(&g) == 0, "nothing to turn over");
    CHECK(game_click(&g, stock, g.p[stock].n - 1) && g.p[stock].n == 15 && g.p[f].n == 2 &&
          (g.p[f].c[1] & CARD_UP), "stock onto the foundation");
    CHECK(game_undo(&g) && g.p[stock].n == 16 && g.p[f].n == 1, "undo of the deal");

    for (i = 0; i < r->npiles; i++) g.p[i].n = 0;
    g.p[f].c[0] = CARD_MAKE(1, 7) | CARD_UP;
    g.p[f].n = 1;
    g.p[t].c[0] = CARD_MAKE(3, 6) | CARD_UP;
    g.p[t].c[1] = CARD_MAKE(0, 8) | CARD_UP;
    g.p[t].n = 2;
    g.p[t + 1].c[0] = CARD_MAKE(2, 9) | CARD_UP;
    g.p[t + 1].n = 1;
    g.total = 4;
    CHECK(!game_can_drag(&g, t, 0), "only the top card moves");
    CHECK(game_can_drop(&g, t, 1, f) && !game_can_drop(&g, t + 1, 0, f), "eight on seven, not nine");
    CHECK(!game_can_drop(&g, t, 1, t + 1), "no building on the columns");
    CHECK(!game_autoplay(&g), "no auto-move to the foundation");
    CHECK(game_move(&g, t, 1, f) && game_move(&g, t + 1, 0, f) && game_move(&g, t, 0, f) == 0,
          "eight, nine; then not six on nine");
    g.p[f].c[g.p[f].n++] = CARD_MAKE(1, 7) | CARD_UP;
    CHECK(game_move(&g, t, 0, f) && game_won(&g), "columns empty: won");

    /* no ace on a king, unless the option joins them */
    for (i = 0; i < r->npiles; i++) g.p[i].n = 0;
    g.p[f].c[0] = CARD_MAKE(1, 13) | CARD_UP;
    g.p[f].n = 1;
    g.p[t].c[0] = CARD_MAKE(3, 1) | CARD_UP;
    g.p[t].n = 1;
    g.total = 2;
    CHECK(r->piles[f].wrap ? game_can_drop(&g, t, 0, f) : !game_can_drop(&g, t, 0, f), "ace on king by option");
    printf("ok   %s: Golf\n", name);
    game_free(&g);
}

/**
 * @brief Checks of Start and Bottom: Beleaguered Castle's aces start on
 *        the foundations, Baker's Dozen's kings lie at the bottom.
 * @param name Name of the variant.
 * @param r The variant.
 */
static void test_start_bottom(const char *name, const struct Rules *r)
{
    struct Game g;
    struct Hint h;
    int i, k, cards, seed;
    for (seed = 1; seed <= 20; seed++) {
        game_init(&g);
        game_deal(&g, r, seed);
        for (i = 0; i < r->npiles; i++) {
            const struct PileRule *pr = &r->piles[i];
            if (pr->start)
                CHECK(g.p[i].n == 1 && CARD_RANK(g.p[i].c[0]) == pr->start && (g.p[i].c[0] & CARD_UP),
                      "a card of the start rank on the pile");
            if (pr->bottom)
                for (k = 1; k < g.p[i].n; k++)
                    CHECK(CARD_RANK(g.p[i].c[k]) != pr->bottom || CARD_RANK(g.p[i].c[k - 1]) == pr->bottom,
                          "the bottom rank under the other cards");
        }
        CHECK(piles_of(&g, PT_FOUNDATION, &cards) == 4 && piles_of(&g, PT_TABLEAU, &k) && cards + k == 52,
              "all cards dealt");
        game_free(&g);
    }
    /* dealt face up: a card not built on the one below is worth moving,
     * one that is built on it is not (screenshots 175, 176)             */
    game_init(&g);
    game_deal(&g, r, 1);
    for (i = 0; i < r->npiles; i++) g.p[i].n = 0;
    g.p[4].n = 2;
    g.p[4].c[0] = CARD_MAKE(3, 13) | CARD_UP;
    g.p[4].c[1] = CARD_MAKE(1, 9) | CARD_UP;
    g.p[5].n = 1;
    g.p[5].c[0] = CARD_MAKE(0, 10) | CARD_UP;
    CHECK(game_hint(&g, &h) == HINT_MOVE && h.src == 4 && h.index == 1, "a card off a pile in the way");
    CHECK(game_move(&g, 4, 1, 5) && game_hint(&g, &h) == HINT_NONE, "no hint to move it back");
    game_free(&g);
    printf("ok   %s: start and bottom ranks, hints\n", name);
}

/**
 * @brief Checks of Canfield: the first foundation card gives the base of
 *        all foundations, building goes round from king to ace.
 * @param name Name of the variant.
 * @param r The variant (stock 0, waste 1, foundations 2 to 5, reserve 6,
 *        tableau 7 to 10).
 */
static void test_canfield(const char *name, const struct Rules *r)
{
    struct Game g;
    int i, f = 2, res = 6, t = 7;
    unsigned char base;
    game_init(&g);
    game_deal(&g, r, 9);
    base = CARD_RANK(g.p[f].c[0]);
    CHECK(g.p[f].n == 1 && g.base == base && g.p[res].n == 13 && (g.p[res].c[12] & CARD_UP) &&
          !(g.p[res].c[11] & CARD_UP) && g.p[t].n == 1 && g.p[0].n == 34, "deal");

    for (i = 0; i < r->npiles; i++) g.p[i].n = 0;
    g.base = 12;
    g.p[f].c[0] = CARD_MAKE(1, 12) | CARD_UP;
    g.p[f].c[1] = CARD_MAKE(1, 13) | CARD_UP;
    g.p[f].n = 2;
    g.p[t].c[0] = CARD_MAKE(1, 1) | CARD_UP;
    g.p[t].n = 1;
    g.p[t + 1].c[0] = CARD_MAKE(0, 12) | CARD_UP;
    g.p[t + 1].n = 1;
    g.p[t + 2].c[0] = CARD_MAKE(0, 2) | CARD_UP;
    g.p[t + 2].n = 1;
    g.p[res].c[0] = CARD_MAKE(3, 13) | CARD_UP;
    g.p[res].n = 1;
    g.total = 6;
    CHECK(game_can_drop(&g, t, 0, f), "ace of diamonds on the king: round");
    CHECK(game_can_drop(&g, t + 1, 0, f + 1) && !game_can_drop(&g, t + 2, 0, f + 1),
          "an empty foundation takes the base rank only");
    CHECK(game_can_drop(&g, res, 0, t), "king of spades on the ace of diamonds: round");
    CHECK(!game_can_drop(&g, t + 2, 0, res), "nothing on the reserve");
    CHECK(game_move(&g, t, 0, f) && !game_can_drag(&g, f, 2), "foundations keep their cards");
    printf("ok   %s: Canfield\n", name);
    game_free(&g);
}

/**
 * @brief Checks of Klondike.
 * @param name Name of the variant.
 * @param r The variant.
 */
static void test_klondike(const char *name, const struct Rules *r)
{
    struct Game g;
    int i, cards, stock = 0, waste = 1, draw = r->piles[0].draw;
    game_init(&g);
    game_deal(&g, r, 42);
    CHECK(piles_of(&g, PT_TABLEAU, &cards) == 7 && cards == 28, "tableau deal");
    CHECK(g.p[stock].n == 24, "stock");
    for (i = 0; i < r->npiles; i++)
        if (r->piles[i].type == PT_TABLEAU) {
            int k, n = g.p[i].n;
            for (k = 0; k < n; k++) CHECK(((g.p[i].c[k] & CARD_UP) != 0) == (k == n - 1), "face up only on top");
        }
    /* stock through to the end and turn the waste over */
    for (i = 0; g.p[stock].n; i++) CHECK(game_click(&g, stock, -1), "deal from stock");
    CHECK(i == (24 + draw - 1) / draw && g.p[waste].n == 24, "all on the waste");
    CHECK(game_click(&g, stock, -1) && g.p[stock].n == 24 && g.redeals == 1, "redeal");
    CHECK(!(g.p[stock].c[23] & CARD_UP), "redealt cards face down");
    while (game_undo(&g)) ;
    CHECK(g.p[stock].n == 24 && g.p[waste].n == 0, "undo of the stock");

    /* a king to an empty tableau pile, an ace to the foundation */
    game_deal(&g, r, 42);
    g.p[3].n = 0;                                   /* empty first foundation is pile 2 */
    g.p[6].n = 0;                                   /* first tableau pile empty */
    g.p[7].c[g.p[7].n - 1] = CARD_MAKE(0, 13) | CARD_UP;
    CHECK(game_can_drop(&g, 7, g.p[7].n - 1, 6), "king on empty pile");
    g.p[7].c[g.p[7].n - 1] = CARD_MAKE(0, 12) | CARD_UP;
    CHECK(!game_can_drop(&g, 7, g.p[7].n - 1, 6), "queen not on empty pile");
    g.p[7].c[g.p[7].n - 1] = CARD_MAKE(2, 1) | CARD_UP;
    CHECK(game_dblclick(&g, 7, g.p[7].n - 1) && g.p[2].n == 1, "double click: ace to foundation");
    CHECK(g.p[7].c[g.p[7].n - 1] & CARD_UP, "turned up after the move");
    /* red 6 on black 7 */
    g.p[8].n = 1;
    g.p[8].c[0] = CARD_MAKE(3, 7) | CARD_UP;
    g.p[9].c[g.p[9].n - 1] = CARD_MAKE(1, 6) | CARD_UP;
    CHECK(game_can_drop(&g, 9, g.p[9].n - 1, 8), "red six on black seven");
    g.p[9].c[g.p[9].n - 1] = CARD_MAKE(0, 6) | CARD_UP;
    CHECK(!game_can_drop(&g, 9, g.p[9].n - 1, 8), "black six not on black seven");
    /* automatic moves to the foundations: clubs up to 5, the others up to 4 */
    for (i = 0; i < r->npiles; i++) g.p[i].n = 0;
    for (i = 0; i < 4; i++) {
        int k;
        for (k = 1; k <= (i ? 4 : 5); k++) g.p[2 + i].c[k - 1] = CARD_MAKE(i, k) | CARD_UP;
        g.p[2 + i].n = i ? 4 : 5;
    }
    g.p[6].c[0] = CARD_MAKE(2, 5) | CARD_UP;        /* five of hearts: both black fours are up */
    g.p[7].c[0] = CARD_MAKE(0, 6) | CARD_UP;        /* six of clubs: needs both red fives up */
    g.p[8].c[0] = CARD_MAKE(1, 5) | CARD_UP;        /* five of diamonds */
    g.p[9].c[0] = CARD_MAKE(3, 7) | CARD_UP;        /* seven of spades: the red sixes are not up */
    g.p[6].n = g.p[7].n = g.p[8].n = g.p[9].n = 1;
    g.total = 52;
    g.nundo = 0;
    CHECK(game_move(&g, 8, 0, 3), "five of diamonds by hand");
    CHECK(game_autoplay(&g) && g.p[6].n == 0 && g.p[4].n == 5, "auto: safe five of hearts");
    CHECK(game_autoplay(&g) && g.p[7].n == 0, "auto: then the six of clubs");
    CHECK(!game_autoplay(&g) && g.p[9].n == 1, "auto: seven of spades stays");
    CHECK(game_undo(&g) && g.p[6].n == 1 && g.p[7].n == 1 && g.p[8].n == 1 && g.p[4].n == 4,
          "one undo takes back the move and the automatic ones");
    CHECK(game_move(&g, 8, 0, 3), "again by hand (an undo step for the next check)");
    /* everything on the foundations wins */
    for (i = 0; i < r->npiles; i++) g.p[i].n = 0;
    for (i = 0; i < 4; i++) {
        int k;
        for (k = 1; k <= 13; k++) g.p[2 + i].c[k - 1] = CARD_MAKE(i, k) | CARD_UP;
        g.p[2 + i].n = 13;
    }
    g.total = 52;
    CHECK(game_won(&g), "won with all cards on the foundations");
    {
        struct Hint h;
        CHECK(g.nundo > 0 && !game_undo(&g), "no undo after the win");
        CHECK(!game_can_drag(&g, 5, 12) && !game_can_drop(&g, 5, 12, 6) && !game_move(&g, 5, 12, 6),
              "no moves after the win");
        CHECK(!game_click(&g, stock, -1) && !game_dblclick(&g, 5, 12), "no clicks after the win");
        CHECK(game_hint(&g, &h) == HINT_NONE && !game_cell_move(&g, &h), "no hints after the win");
    }
    g.p[5].n--;
    CHECK(!game_won(&g), "not won with a card missing");
    printf("ok   %s: deal and moves\n", name);
    game_free(&g);
}

/**
 * @brief Checks of Spider: deal, moving runs of one suit, dealing to the
 *        tableau, complete runs collected within the move's undo step.
 *
 * Piles of rules/Spider.rules: foundations 0-7, stock 8, tableau 9-18.
 *
 * @param name Name of the variant.
 * @param r The variant.
 */
static void test_spider(const char *name, const struct Rules *r)
{
    struct Game g;
    struct Hint h;
    int i, k, cards, stock = 8, t = 9;
    long score;
    game_init(&g);
    game_deal(&g, r, 7);
    CHECK(piles_of(&g, PT_TABLEAU, &cards) == 10 && cards == 54 && g.p[stock].n == 50, "tableau deal");
    CHECK(g.p[t].n == 6 && g.p[t + 4].n == 5, "six and five cards");

    /* the stock deals one card to every pile, not while one is empty */
    CHECK(game_click(&g, stock, g.p[stock].n - 1) && g.p[stock].n == 40 && g.p[t].n == 7 &&
          (g.p[t + 9].c[5] & CARD_UP), "deal to the tableau");
    g.p[t + 3].n = 0;
    CHECK(!game_click(&g, stock, g.p[stock].n - 1) && game_hint(&g, &h) != HINT_CLICK, "no deal onto an empty pile");
    CHECK(game_undo(&g) && g.p[stock].n == 50 && g.p[t].n == 6, "undo of the deal");

    /* build on any suit, move only runs of one suit */
    for (i = 0; i < r->npiles; i++) g.p[i].n = 0;
    g.p[t].c[0] = CARD_MAKE(3, 9);                  /* face down */
    g.p[t].c[1] = CARD_MAKE(3, 8) | CARD_UP;
    g.p[t].c[2] = CARD_MAKE(2, 7) | CARD_UP;        /* seven of hearts on the eight of spades */
    g.p[t].c[3] = CARD_MAKE(2, 6) | CARD_UP;
    g.p[t].n = 4;
    g.p[t + 1].c[0] = CARD_MAKE(0, 9) | CARD_UP;
    g.p[t + 1].n = 1;
    g.p[t + 2].c[0] = CARD_MAKE(2, 8) | CARD_UP;
    g.p[t + 2].n = 1;
    g.total = 6;
    CHECK(!game_can_drag(&g, t, 1), "a run of two suits does not move");
    CHECK(game_can_drag(&g, t, 2) && game_can_drop(&g, t, 2, t + 2), "a run of one suit moves");
    CHECK(game_can_drop(&g, t + 2, 0, t + 1), "eight of hearts on nine of clubs");

    CHECK(!game_can_drop(&g, t, 3, 0), "no card to a foundation by hand");
    CHECK(game_hint(&g, &h) == HINT_MOVE && h.src == t && h.index == 2 && h.dst == t + 2,
          "hint: the hearts join the eight of hearts");

    /* a complete run goes to a foundation in the same undo step */
    for (i = 0; i < r->npiles; i++) g.p[i].n = 0;
    g.p[t].c[0] = CARD_MAKE(1, 4);                  /* face down */
    for (k = 13; k >= 2; k--) g.p[t].c[g.p[t].n = 14 - k] = CARD_MAKE(3, k) | CARD_UP;
    g.p[t].n = 13;
    g.p[t + 1].c[0] = CARD_MAKE(3, 1) | CARD_UP;
    g.p[t + 1].n = 1;
    g.p[stock].c[0] = CARD_MAKE(0, 5);
    g.p[stock].n = 1;
    g.total = 15;
    g.nundo = 0;
    score = g.score;
    CHECK(game_move(&g, t + 1, 0, t), "the ace completes the run");
    CHECK(g.p[0].n == 13 && CARD_RANK(g.p[0].c[12]) == 13 && g.p[t].n == 1 && (g.p[t].c[0] & CARD_UP),
          "run on the foundation, king on top, card below turned up");
    CHECK(g.score == score - 1 + 100, "points: move and run");
    CHECK(!game_can_drag(&g, 0, 12), "a collected run stays");

    CHECK(!game_won(&g), "not won yet");
    CHECK(game_undo(&g) && g.p[0].n == 0 && g.p[t].n == 13 && g.p[t + 1].n == 1, "one undo takes back both");
    CHECK(g.score == score - 1 && game_can_redo(&g), "points after the undo");
    CHECK(game_redo(&g) && g.p[0].n == 13 && g.p[t].n == 1 && g.score == score - 1 + 100 - 1,
          "redo: the run again, the undo still costs");
    CHECK(!game_can_redo(&g) && game_undo(&g) && game_can_redo(&g), "undo again");
    CHECK(game_move(&g, t + 1, 0, t) && !game_can_redo(&g), "a new move ends the redo");
    printf("ok   %s: deal, runs and stock\n", name);
    game_free(&g);
}

/**
 * @brief Checks of Pyramid.
 * @param name Name of the variant.
 * @param r The variant.
 */
static void test_pyramid(const char *name, const struct Rules *r)
{
    struct Game g;
    int i, cards, playable = 0;
    game_init(&g);
    game_deal(&g, r, 7);
    CHECK(piles_of(&g, PT_PYRAMID, &cards) == 28 && cards == 28, "pyramid deal");
    CHECK(g.p[0].n == 24, "stock");
    for (i = 0; i < r->npiles; i++)
        if (game_playable(&g, i)) playable++;
    CHECK(playable == 7, "bottom row free");
    /* a pair from the bottom row */
    {
        int a = 2 + 21, b = 2 + 22;                 /* row 6: piles 23..29 */
        g.p[a].c[0] = CARD_MAKE(0, 6) | CARD_UP;
        g.p[b].c[0] = CARD_MAKE(1, 7) | CARD_UP;
        CHECK(game_can_drop(&g, a, 0, b) && game_move(&g, a, 0, b), "6 + 7");
        CHECK(g.p[30].n == 2 && game_playable(&g, 2 + 15), "discarded, card above free");
        g.p[b + 1].c[0] = CARD_MAKE(2, 13) | CARD_UP;
        CHECK(game_dblclick(&g, b + 1, 0) && g.p[30].n == 3, "king alone");
    }
    printf("ok   %s: deal and pairs\n", name);
    game_free(&g);
}

/**
 * @brief Checks of Gaps.
 * @param name Name of the variant.
 * @param r The variant.
 */
static void test_gaps(const char *name, const struct Rules *r)
{
    struct Game g;
    int i, cards, gaps = 0, h[53], row;
    game_init(&g);
    game_deal(&g, r, 3);
    CHECK(piles_of(&g, PT_GAP, &cards) == 52 && cards == 48, "grid deal");
    for (i = 0; i < 52; i++) {
        if (!g.p[i].n) gaps++;
        else CHECK(CARD_RANK(g.p[i].c[0]) != 1, "aces removed");
    }
    CHECK(gaps == 4, "four gaps");
    CHECK(!r->score.on || g.score == 1000, "points at the start");
    /* reshuffle twice, then no more */
    CHECK(game_click(&g, 52, -1) && game_click(&g, 52, -1) && !game_click(&g, 52, -1), "two reshuffles");
    CHECK(!r->score.on || g.score == 800, "100 points off per reshuffle");
    CHECK(game_undo(&g) && (!r->score.on || g.score == 890), "undo: reshuffle back, 10 off");
    {
        static struct Game first;
        CHECK(game_click(&g, 52, -1), "reshuffle again");
        first = g;
        CHECK(game_undo(&g) && game_click(&g, 52, -1) && same_piles(&g, &first), "same reshuffle after undo");
    }
    CHECK(census(&g, h) == 48, "cards after reshuffle");
    for (row = 0; row < 4; row++) {
        int k = 0;
        for (i = 0; i < 13; i++) if (!g.p[row * 13 + i].n) k++;
        CHECK(k == 1, "one gap per row");
    }
    /* a click on a gap fetches the fitting card */
    game_deal(&g, r, 3);
    for (i = 0; i < 52; i++) g.p[i].n = 0;
    g.p[0].n = 1, g.p[0].c[0] = CARD_MAKE(1, 5) | CARD_UP;
    g.p[20].n = 1, g.p[20].c[0] = CARD_MAKE(1, 6) | CARD_UP;
    g.p[30].n = 1, g.p[30].c[0] = CARD_MAKE(1, 2) | CARD_UP;
    CHECK(!game_click(&g, 1, -1), "no automatic move without AutoFill");
    CHECK(game_can_drop(&g, 20, 0, 1) && !game_can_drop(&g, 20, 0, 2), "six of diamonds fits only after the five");
    ((struct Rules *)r)->autofill = 1;
    CHECK(game_click(&g, 1, -1) && g.p[1].n == 1 && !g.p[20].n, "gap filled");
    CHECK(!r->score.on || g.score == 999, "one point off per move");
    CHECK(game_click(&g, 30, 0) && g.p[13].n == 1, "two moved to the first column");
    CHECK(!game_click(&g, 13, 0), "a two in the first column stays");
    ((struct Rules *)r)->autofill = 0;
    printf("ok   %s: deal, gaps and reshuffle\n", name);
    game_free(&g);
}

/**
 * @brief Layout: sizes are ordered, cards lie inside the table.
 * @param name Name of the variant.
 * @param r The variant.
 * @param cw Card width.
 * @param ch Card height.
 */
static void test_layout(const char *name, const struct Rules *r, int cw, int ch)
{
    struct Layout l;
    struct Game g;
    int minw, minh, prefw, prefh, maxw, i, pile, idx;
    game_init(&g);
    game_deal(&g, r, 5);
    layout_init(&l, r, cw, ch);
    layout_sizes(&l, &minw, &minh, &prefw, &prefh, &maxw);
    CHECK(minw <= prefw && prefw <= maxw && minh <= prefh, "size order");
    layout_arrange(&l, &g, minw, minh);
    for (i = 0; i < r->npiles; i++) {
        struct Rect rc;
        layout_pile_rect(&l, &g, i, &rc);
        CHECK(rc.x0 >= 0 && rc.y0 >= 0 && rc.x1 < minw && rc.y1 < minh, "pile inside the table");
        if (g.p[i].n) {
            int x, y;
            layout_card_pos(&l, &g, i, g.p[i].n - 1, &x, &y);
            CHECK(layout_hit(&l, &g, x + 1, y + 1, &pile, &idx) && pile == i && idx == g.p[i].n - 1,
                  "hit test of the top card");
        }
    }
    /* a full stack: the right offset, and clear of the places of the other piles */
    for (i = 0; i < r->npiles; i++) {
        const struct PileRule *p = &r->piles[i];
        struct Rect rc;
        int k, x, y, n = STACK_EDGES * p->stack + 1 + (p->show ? p->show : 0);
        if (!p->stack || p->fan == FAN_DOWN) continue;
        for (k = g.p[i].n; k < n; k++) g.p[i].c[k] = 1 | CARD_UP;
        g.p[i].n = n;
        layout_card_pos(&l, &g, i, STACK_EDGES * p->stack, &x, &y);
        CHECK(x == l.x[i] + STACK_EDGES * l.stackx && y == l.y[i] + STACK_EDGES * l.stacky, "stack offset");
        layout_card_pos(&l, &g, i, p->stack - 1, &x, &y);
        CHECK(x == l.x[i] && y == l.y[i], "bottom of the stack");
        layout_pile_rect(&l, &g, i, &rc);
        for (k = 0; k < r->npiles; k++)
            if (k != i)
                CHECK(rc.x1 < l.x[k] || rc.x0 >= l.x[k] + cw || rc.y1 < l.y[k] || rc.y0 >= l.y[k] + ch,
                      "stack clear of the other piles");
    }
    printf("ok   %s: layout %dx%d min %dx%d, preferred %dx%d, max width %d\n",
           name, cw, ch, minw, minh, prefw, prefh, maxw);
}

/**
 * @brief Every other choice of every option: it parses, plays and fits.
 * @param text The rule file.
 * @param len Its length.
 * @param def The variant with the default choices.
 */
static void test_choices(const char *text, long len, const struct Rules *def)
{
    static struct Rules r;
    char label[96];
    int o, c, errline, n = 0;
    for (o = 0; o < def->noptions; o++)
        for (c = 1; c < def->options[o].nchoices; c++) {
            unsigned char choice[MAXOPTIONS] = { 0 };
            const char *name = def->name;
            choice[o] = c;
            CHECK(rules_parse(text, len, &r, &errline, NULL, choice) && r.options[o].choice == c, "choice parses");
            strcpy(label, def->name);
            strcat(label, " / ");
            strcat(label, def->options[o].choices[c]);
            random_games(label, &r);
            test_layout(label, &r, 40, 56);
            n++;
        }
    if (n) printf("ok   %s: %d other choices\n", def->name, n);
}

/**
 * @brief King Albert with the choice Raglan: the aces on the foundations,
 *        the piles 1 ... 7, 7, 7 (DealMax), a reserve of six.
 * @param text The rule file of King Albert.
 * @param len Its length.
 */
static void test_raglan(const char *text, long len)
{
    static struct Rules r;
    const char *name = "King Albert / Raglan";
    struct Game g;
    unsigned char choice[MAXOPTIONS] = { 1 };
    int i, t = 0, cells = 0, errline;
    CHECK(rules_parse(text, len, &r, &errline, NULL, choice), "Raglan parses");
    game_init(&g);
    game_deal(&g, &r, 5);
    for (i = 0; i < r.npiles; i++)
        switch (r.piles[i].type) {
        case PT_FOUNDATION:
            CHECK(g.p[i].n == 1 && CARD_RANK(g.p[i].c[0]) == 1, "an ace on each foundation");
            break;
        case PT_TABLEAU:
            t++;
            CHECK(g.p[i].n == (t < 7 ? t : 7), "piles 1 ... 7, 7, 7");
            break;
        case PT_CELL:
            cells++;
            CHECK(g.p[i].n == 1, "a card in each cell");
            break;
        }
    CHECK(t == 9 && cells == 6 && g.total == 52, "nine piles, six cells, all cards");
    printf("ok   %s: deal\n", name);
    game_free(&g);
}

/**
 * @brief The solver wins easy deals and leaves the game as it was.
 * @param name Name of the variant (Eight Off: nearly every deal is won).
 * @param r The variant.
 */
static void test_solver(const char *name, const struct Rules *r)
{
    static struct Pile before[MAXPILES];
    struct Game g;
    struct SolveStats st;
    unsigned long seed;
    int won = 0;
    game_init(&g);
    for (seed = 1; seed <= 3; seed++) {
        game_deal(&g, r, seed);
        memcpy(before, g.p, sizeof(before));
        memset(&st, 0, sizeof(st));
        st.maxnodes = 100000;
        if (solve(&g, &st) == SOLVE_WON) won++;
        CHECK(!memcmp(before, g.p, sizeof(before)) && g.nundo == 0, "game as before");
    }
    CHECK(won == 3, "three deals won");
    printf("ok   %s: solver\n", name);
    game_free(&g);
}

/**
 * @brief Fingerprint of Klondike: the scoring keeps it, the draw does not.
 * @param text The rule file of Klondike.
 * @param len Its length.
 */
static void test_fingerprint(const char *text, long len)
{
    static struct Rules a, b;
    const char *name = "Klondike";
    unsigned char choice[MAXOPTIONS] = { 0 };
    int errline;
    CHECK(rules_parse(text, len, &a, &errline, NULL, choice), "default parses");
    choice[3] = 1;      /* Scoring: Vegas */
    CHECK(rules_parse(text, len, &b, &errline, NULL, choice), "Vegas parses");
    CHECK(rules_fingerprint(&a) == rules_fingerprint(&b), "scoring keeps the fingerprint");
    choice[3] = 0;
    choice[0] = 1;      /* Draw: three cards */
    CHECK(rules_parse(text, len, &b, &errline, NULL, choice), "draw three parses");
    CHECK(rules_fingerprint(&a) != rules_fingerprint(&b), "the draw changes the fingerprint");
    printf("ok   %s: fingerprint\n", name);
}

/**
 * @brief Points of Klondike: standard, Vegas, none and draw three.
 * @param text The rule file of Klondike.
 * @param len Its length.
 */
static void test_score(const char *text, long len)
{
    static struct Rules r;
    struct Game g;
    unsigned char choice[MAXOPTIONS] = { 0 };
    const char *name = "Klondike: points";
    int errline, t = 7;     /* second tableau pile: one card down, one up */

    game_init(&g);
    CHECK(rules_parse(text, len, &r, &errline, NULL, choice) && r.score.on, "standard");
    game_deal(&g, &r, 42);
    CHECK(g.score == 0, "start");
    g.p[t].c[1] = CARD_MAKE(2, 1) | CARD_UP;
    CHECK(game_dblclick(&g, t, 1) && g.score == 15, "to the foundation (10) and flip (5)");
    CHECK(game_undo(&g) && g.score == 0, "undo");
    CHECK(game_dblclick(&g, t, 1) && g.score == 15, "again");
    while (g.p[0].n) game_click(&g, 0, -1);
    CHECK(g.score == 15, "dealing scores nothing");
    CHECK(game_click(&g, 0, -1) && g.score == 0, "redeal -100, not below 0");

    choice[3] = 1;
    CHECK(rules_parse(text, len, &r, &errline, NULL, choice) && r.score.on, "Vegas");
    game_deal(&g, &r, 42);
    CHECK(g.score == -52, "Vegas start");
    g.p[t].c[1] = CARD_MAKE(2, 1) | CARD_UP;
    CHECK(game_dblclick(&g, t, 1) && g.score == -47, "Vegas: 5 per card, no flip points");

    choice[3] = 2;
    CHECK(rules_parse(text, len, &r, &errline, NULL, choice) && !r.score.on, "none");
    choice[3] = 0;
    choice[0] = 1;
    CHECK(rules_parse(text, len, &r, &errline, NULL, choice) && r.score.redeal == -20, "draw three: redeal -20");
    printf("ok   %s\n", name);
    game_free(&g);
}

/**
 * @brief Options: Set lines reach every pile, errors, the list of choices.
 */
static void test_options(void)
{
    static const char opt[] =
        "[Game]\nEngine = Tableau\n"
        "[Option]\nName = Draw\nName.deutsch = Ziehen\nChoice = One\nChoice = Three\nChoice.deutsch = Drei\n"
        "Set = Stock.Draw = 3\nSet = Tableau.Base = Any\nSet = Game.Decks = 2\n"
        "[Stock]\nPosition = 0,0\nDeal = rest\n"
        "[Tableau]\nPosition = 0,1\nCount = 3\nDeal = 1 up\nBase = K\n";
    static const char bad1[] = "[Option]\nName = x\nSet = Stock.Draw = 3\nChoice = a\n[Stock]\n";
    static const char bad2[] = "[Option]\nName = x\nChoice = a\nSet = Stock.Colour = red\n[Stock]\n";
    static const char bad3[] = "[Stock]\n[Option]\nName = x\n";
    static struct Rules r;
    unsigned char three[MAXOPTIONS] = { 1 }, got[MAXOPTIONS];
    char list[64];
    const char *name = "options";
    int errline, i;

    CHECK(rules_parse(opt, sizeof(opt) - 1, &r, &errline, "deutsch", NULL), "parse");
    CHECK(r.noptions == 1 && r.options[0].nchoices == 2 && r.options[0].choice == 0 &&
          !strcmp(r.options[0].name, "Ziehen") && !strcmp(r.options[0].choices[1], "Drei") &&
          !strcmp(r.options[0].choices[0], "One"), "names");
    CHECK(r.piles[0].draw == 1 && r.piles[1].base == 13 && r.decks == 1, "default choice");
    CHECK(rules_parse(opt, sizeof(opt) - 1, &r, &errline, NULL, three), "parse choice");
    CHECK(r.piles[0].draw == 3 && r.decks == 2, "Set on stock and game");
    for (i = 1; i <= 3; i++) CHECK(r.piles[i].base == BASE_ANY, "Set on every pile of a Count");
    three[0] = 7;
    CHECK(rules_parse(opt, sizeof(opt) - 1, &r, &errline, NULL, three) && r.options[0].choice == 0, "choice out of range");
    CHECK(!rules_parse(bad1, sizeof(bad1) - 1, &r, &errline, NULL, NULL) && errline == 3, "Set before Choice");
    CHECK(!rules_parse(bad2, sizeof(bad2) - 1, &r, &errline, NULL, NULL) && errline == 4, "unknown key in Set");
    CHECK(!rules_parse(bad3, sizeof(bad3) - 1, &r, &errline, NULL, NULL), "option without choices");
    {
        static const char sc[] = "[Score]\n*>Foundation = 10\nWaste>Foundation = 3\nMin = 0\n[Stock]\n";
        static const char badsc[] = "[Score]\nWaste>Moon = 3\n[Stock]\n";
        CHECK(rules_parse(sc, sizeof(sc) - 1, &r, &errline, NULL, NULL) && r.score.on && r.score.hasmin &&
              r.score.move[PT_TABLEAU][PT_FOUNDATION] == 10 && r.score.move[PT_WASTE][PT_FOUNDATION] == 3 &&
              r.score.move[PT_WASTE][PT_TABLEAU] == 0, "score keys, later lines win");
        CHECK(!rules_parse(badsc, sizeof(badsc) - 1, &r, &errline, NULL, NULL) && errline == 2, "bad score key");
    }

    /* the list of the tool type OPTIONS */
    strcpy(list, "Gaps:2,1;klondike:1,3");
    rules_choices_get(list, "Klondike", got);
    CHECK(got[0] == 0 && got[1] == 2 && got[2] == 0, "get");
    rules_choices_get(list, "Pyramid", got);
    CHECK(got[0] == 0 && got[1] == 0, "get missing");
    rules_parse(opt, sizeof(opt) - 1, &r, &errline, NULL, NULL);
    r.options[0].choice = 1;
    CHECK(rules_choices_put(list, sizeof(list), "Klondike", &r) && !strcmp(list, "Gaps:2,1;Klondike:2"), "put");
    r.options[0].choice = 0;
    CHECK(rules_choices_put(list, sizeof(list), "Gaps", &r) && !strcmp(list, "Klondike:2"), "put default");
    r.options[0].choice = 1;
    strcpy(list, "Klondike:2");
    CHECK(!rules_choices_put(list, 12, "Pyramid", &r) && !strcmp(list, "Klondike:2"), "does not fit");
    printf("ok   options and the list of choices\n");
}

/**
 * @brief Run the tests on the rule files given.
 * @param argc Number of arguments.
 * @param argv The rule files.
 * @return 0 if all tests passed.
 */
int main(int argc, char **argv)
{
    int i, k, errline, klondike;
    static struct Rules r;
    const char *name = "rules";

    test_scores();
    for (i = 1; i < argc; i++) {
        long len = 0;
        char *text = load(argv[i], &len);
        name = argv[i];
        if (!text) {
            printf("FAIL %s: cannot read\n", name);
            failures++;
            continue;
        }
        if (!rules_parse(text, len, &r, &errline, NULL, NULL)) {
            printf("FAIL %s: error in line %d\n", name, errline);
            failures++;
            free(text);
            continue;
        }
        name = r.name;
        printf("ok   %s: %d piles\n", name, r.npiles);
        klondike = is_file(argv[i], "Klondike");
        test_deal(name, &r);
        if (klondike) test_klondike(name, &r);
        else if (is_file(argv[i], "Spider")) test_spider(name, &r);
        else if (is_file(argv[i], "Golf")) test_golf(name, &r);
        else if (is_file(argv[i], "Canfield")) test_canfield(name, &r);
        else if (is_file(argv[i], "BeleagueredCastle") || is_file(argv[i], "BakersDozen"))
            test_start_bottom(name, &r);
        else if (r.engine == ENG_PAIRS) test_pyramid(name, &r);
        else if (r.engine == ENG_GAPS) test_gaps(name, &r);
        for (k = 0; k < r.npiles; k++)
            if (r.piles[k].type == PT_CELL) break;
        if (k < r.npiles && r.piles[k].base == BASE_NONE) test_reserve(name, &r);
        else if (k < r.npiles) test_cells(name, &r);
        random_games(name, &r);
        hint_games(name, &r);
        if (klondike || r.engine == ENG_GAPS) test_hints(text, len, r.engine);
        test_layout(name, &r, 40, 56);
        test_layout(name, &r, 40, 28);
        test_layout(name, &r, 64, 90);
        test_choices(text, len, &r);
        if (is_file(argv[i], "KingAlbert")) test_raglan(text, len);
        if (klondike) test_score(text, len);
        if (is_file(argv[i], "Klondike")) test_fingerprint(text, len);
        if (is_file(argv[i], "EightOff")) test_solver(name, &r);
        free(text);
    }
    /* errors are found */
    {
        static const char bad1[] = "[Game]\nEngine = Chess\n";
        static const char bad2[] = "[Game]\n[Tableau]\nPosition = 1\n";
        static const char bad3[] = "[Tableau]\nFan = sideways\n";
        name = "rule errors";
        CHECK(!rules_parse(bad1, sizeof(bad1) - 1, &r, &errline, NULL, NULL) && errline == 2, "unknown engine");
        CHECK(!rules_parse(bad2, sizeof(bad2) - 1, &r, &errline, NULL, NULL) && errline == 3, "bad position");
        CHECK(!rules_parse(bad3, sizeof(bad3) - 1, &r, &errline, NULL, NULL) && errline == 2, "bad fan");
        CHECK(!rules_parse("[Stock]\n[Moon]\n", 15, &r, &errline, NULL, NULL) && errline == 2, "unknown section");
        printf("ok   rule errors\n");
    }
    /* names in the user's language */
    {
        static const char named[] = "[Game]\nName.deutsch = Pyramide\nName = Pyramid\nName.francais = x\n[Stock]\n";
        name = "names";
        CHECK(rules_parse(named, sizeof(named) - 1, &r, &errline, "Deutsch", NULL) && !strcmp(r.name, "Pyramide"), "German name");
        CHECK(rules_parse(named, sizeof(named) - 1, &r, &errline, "english", NULL) && !strcmp(r.name, "Pyramid"), "English name");
        CHECK(rules_parse(named, sizeof(named) - 1, &r, &errline, NULL, NULL) && !strcmp(r.name, "Pyramid"), "no language");
        printf("ok   names in the user's language\n");
    }
    test_options();
    return failures ? 1 : 0;
}
