/**
 * @file solvebench.c
 * @brief Measure the solver: winnable deals, positions and time per
 *        variant (host, and as a Shell command on the Amiga).
 *
 * Usage: solvebench [-n games] [-l positions] file.rules ...
 * Plays the game numbers 1 to n of each file with its default options.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "rules.h"
#include "game.h"
#include "solver.h"

/**
 * @brief Read a whole file.
 * @param path The file.
 * @param[out] len Its length.
 * @return The text (malloc), or NULL.
 */
static char *load(const char *path, long *len)
{
    FILE *f = fopen(path, "rb");
    char *t;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *len = ftell(f);
    fseek(f, 0, SEEK_SET);
    if ((t = malloc(*len + 1)) && fread(t, 1, *len, f) != (size_t)*len) {
        free(t);
        t = NULL;
    }
    fclose(f);
    return t;
}

/**
 * @brief Run the solver on the deals of each rule file and print a line each.
 * @param argc Number of arguments.
 * @param argv Options and rule files.
 * @return 0, or 1 on a bad file.
 */
int main(int argc, char **argv)
{
    static struct Rules r;
    static struct Game g;      /* about 7 KB: not on the Shell's 4 KB stack */
    long games = 20, limit = 200000;
    int i;

    game_init(&g);
    for (i = 1; i < argc; i++) {
        char *text;
        long len, n, won = 0, lost = 0, lim = 0, nodes = 0, maxn = 0, wnodes = 0;
        int errline, res = 0;
        clock_t t0;
        long ms, rate;

        if (!strcmp(argv[i], "-n") && i + 1 < argc) { games = atol(argv[++i]); continue; }
        if (!strcmp(argv[i], "-l") && i + 1 < argc) { limit = atol(argv[++i]); continue; }
        if (!(text = load(argv[i], &len)) || !rules_parse(text, len, &r, &errline, NULL, NULL)) {
            printf("%s: cannot read\n", argv[i]);
            return 1;
        }
        t0 = clock();
        for (n = 1; n <= games; n++) {
            struct SolveStats st;
            memset(&st, 0, sizeof(st));
            st.maxnodes = limit;
            game_deal(&g, &r, (unsigned long)n);
            res = solve(&g, &st);
            nodes += st.nodes;
            if (st.nodes > maxn) maxn = st.nodes;
            if (res == SOLVE_WON) won++, wnodes += st.nodes;
            else if (res == SOLVE_LOST) lost++;
            else lim++;
        }
        /* no floating point: the Amiga build has no soft-float library */
        ms = (long)(clock() - t0) * 1000L / CLOCKS_PER_SEC;
        rate = ms ? nodes / ms * 1000 + nodes % ms * 1000 / ms : 0;
        printf("%-22s won %3ld  lost %3ld  limit %3ld  nodes avg %7ld (won %6ld) max %7ld  %4ld.%02ld s  %7ld nodes/s\n",
                   r.name, won, lost, lim, nodes / games, won ? wnodes / won : 0, maxn, ms / 1000,
                   ms % 1000 / 10, rate);
        fflush(stdout);
        free(text);
    }
    game_free(&g);
    return 0;
}
