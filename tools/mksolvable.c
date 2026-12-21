/**
 * @file mksolvable.c
 * @brief Host tool: find winnable game numbers with the solver and write
 *        them to solvable/<rules>.solvable (make solvable).
 *
 * Usage: mksolvable [-t target] [-l positions] [-j threads] [-m maxnumber]
 *                   [-n tries] [-p permille] file.rules out.solvable
 *
 * Every choice of options of the rule file is parsed; choices that give
 * the same deals and moves (rules_fingerprint(), e.g. scoring options)
 * share a list. For each list the game numbers from 1 up are solved
 * until target winnable ones are found. An existing output file is read
 * first: its lists are kept and continued (a higher target or limit only
 * adds the numbers after them), so a long run can be stopped and resumed.
 *
 * A list stops early when this run has tried @c tries numbers for it, or
 * when at least 1000 numbers are decided and fewer than @c permille of
 * them are winnable (the solver is too weak for these rules; e.g. Spider
 * with four suits). Such a list is written with the numbers found so far.
 * While a list runs, the file is written about once a minute, so an
 * interrupted run loses little.
 *
 * File format (all numbers big-endian):
 * @code
 * "SOLV"  version (1 byte, 1)  lists (1 byte)  0 0
 * per list: fingerprint (4)  tested (4)  winnable (4)  limit (4)
 *           bitmap of the numbers 1 ... tested, (tested + 7) / 8 bytes,
 *           bit 7 of the first byte for number 1
 * @endcode
 *
 * Host only (POSIX threads, stdio); see solver.h for what "winnable"
 * means. The deals must never change (game_deal()), or the lists are
 * wrong.
 */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "rules.h"
#include "game.h"
#include "solver.h"

#define MAXLISTS 64     /**< most lists in a file */

/** One list: the winnable numbers of one fingerprint. */
struct List {
    unsigned long fp;           /**< rules_fingerprint() of its rules */
    long tested;                /**< numbers 1 ... tested are decided */
    long winnable;              /**< of them winnable */
    long limit;                 /**< positions per number used (the last run) */
    unsigned char *bits;        /**< bitmap, room for maxnumber */
    struct Rules rules;         /**< rules of the first choice with this fingerprint */
    char label[96];             /**< the choices, for the output */
};

static struct List lists[MAXLISTS];     /**< the lists of the file */
static int nlists;                      /**< their number */
static long maxnumber = 999999;         /**< highest game number (Solitude's MAXNUMBER) */
static long tries;                      /**< most numbers tried per list and run (0: no limit) */
static long permille = 10;              /**< give up below this rate (after 1000 numbers) */

/** Work shared by the threads of one list. */
struct Work {
    struct List *list;          /**< the list */
    long next;                  /**< next number to solve */
    long target;                /**< winnable numbers wanted */
    long limit;                 /**< positions per number */
    char *done;                 /**< per number: 0 open, 1 decided */
    long nodes;                 /**< positions searched (statistics) */
    long limits;                /**< numbers left at the limit */
    long found;                 /**< winnable numbers beyond the decided run from 1 */
    long last;                  /**< highest number to try in this run */
    int running;                /**< threads still working */
    pthread_mutex_t lock;       /**< guards everything above */
};

/**
 * @brief Read a whole file.
 * @param path The file.
 * @param[out] len Its length.
 * @return The text (malloc), or NULL.
 */
static char *load(const char *path, long *len)
{
    FILE *f = fopen(path, "rb");
    char *t = NULL;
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
 * @brief Read a big-endian 32-bit number.
 * @param p The bytes.
 * @return The number.
 */
static unsigned long get32(const unsigned char *p)
{
    return (unsigned long)p[0] << 24 | (unsigned long)p[1] << 16 | (unsigned long)p[2] << 8 | p[3];
}

/**
 * @brief Write a big-endian 32-bit number.
 * @param f The file.
 * @param v The number.
 */
static void put32(FILE *f, unsigned long v)
{
    putc((int)(v >> 24 & 255), f);
    putc((int)(v >> 16 & 255), f);
    putc((int)(v >> 8 & 255), f);
    putc((int)(v & 255), f);
}

/**
 * @brief The list of a fingerprint, made if it is new.
 * @param fp The fingerprint.
 * @return The list, or NULL if there are too many.
 */
static struct List *list_of(unsigned long fp)
{
    int i;
    for (i = 0; i < nlists; i++)
        if (lists[i].fp == fp) return &lists[i];
    if (nlists == MAXLISTS) return NULL;
    lists[nlists].fp = fp;
    lists[nlists].bits = calloc((maxnumber + 8) / 8, 1);
    if (!lists[nlists].bits) return NULL;
    return &lists[nlists++];
}

/**
 * @brief Read the lists of an existing output file, if any.
 * @param path The file.
 */
static void read_old(const char *path)
{
    long len, pos = 8;
    unsigned char *t = (unsigned char *)load(path, &len);
    int i, n;
    if (!t) return;
    if (len < 8 || memcmp(t, "SOLV", 4) || t[4] != 1) {
        free(t);
        return;
    }
    n = t[5];
    for (i = 0; i < n && pos + 16 <= len; i++) {
        struct List *l = list_of(get32(t + pos));
        long tested = (long)get32(t + pos + 4), bytes = (tested + 7) / 8;
        if (!l || pos + 16 + bytes > len || tested > maxnumber) break;
        l->tested = tested;
        l->winnable = (long)get32(t + pos + 8);
        l->limit = (long)get32(t + pos + 12);
        memcpy(l->bits, t + pos + 16, bytes);
        if (tested) l->bits[bytes - 1] &= (unsigned char)(0xff00 >> (((tested - 1) & 7) + 1));
        l->label[0] = 0;    /* rules come from the rule file; old lists without them are dropped */
        pos += 16 + bytes;
    }
    free(t);
}

/**
 * @brief Solve numbers until the target is reached (a thread).
 * @param arg The #Work.
 * @return NULL.
 */
static void *worker(void *arg)
{
    struct Work *w = arg;
    struct List *l = w->list;
    struct Game g;
    game_init(&g);
    for (;;) {
        struct SolveStats st;
        long n, k;
        int res;
        pthread_mutex_lock(&w->lock);
        /* no new numbers once enough winnable ones were found (a few of
         * them may still be solved by other threads; those are kept)  */
        if (l->winnable + w->found >= w->target || w->next > w->last ||
            (l->tested >= 1000 && l->winnable * 1000 < l->tested * permille)) {
            w->running--;
            pthread_mutex_unlock(&w->lock);
            break;
        }
        n = w->next++;
        pthread_mutex_unlock(&w->lock);

        memset(&st, 0, sizeof(st));
        st.maxnodes = w->limit;
        game_deal(&g, &l->rules, (unsigned long)n);
        res = solve(&g, &st);

        pthread_mutex_lock(&w->lock);
        w->nodes += st.nodes;
        if (res == SOLVE_LIMIT || res == SOLVE_NOMEM) w->limits++;
        if (res == SOLVE_WON) l->bits[(n - 1) >> 3] |= (unsigned char)(0x80 >> ((n - 1) & 7));
        w->done[n] = 1;
        if (res == SOLVE_WON) w->found++;
        /* count winnable numbers only in the decided run from 1 */
        for (k = l->tested + 1; k <= maxnumber && w->done[k]; k++) {
            l->tested = k;
            if (l->bits[(k - 1) >> 3] & (0x80 >> ((k - 1) & 7))) {
                l->winnable++;
                w->found--;
            }
        }
        pthread_mutex_unlock(&w->lock);
    }
    game_free(&g);
    return NULL;
}

/**
 * @brief Write all lists that have rules (i.e. match the rule file).
 * @param path The file.
 * @return Non-zero on success.
 */
static int write_lists(const char *path)
{
    char tmp[1024];
    FILE *f;
    int i, n = 0;
    for (i = 0; i < nlists; i++)
        if (lists[i].label[0]) n++;
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if (!(f = fopen(tmp, "wb"))) return 0;
    fwrite("SOLV", 1, 4, f);
    putc(1, f);
    putc(n, f);
    putc(0, f);
    putc(0, f);
    for (i = 0; i < nlists; i++) {
        struct List *l = &lists[i];
        if (!l->label[0]) continue;
        put32(f, l->fp);
        put32(f, (unsigned long)l->tested);
        put32(f, (unsigned long)l->winnable);
        put32(f, (unsigned long)l->limit);
        if (l->tested) {
            long bytes = (l->tested + 7) / 8;
            fwrite(l->bits, 1, bytes - 1, f);
            /* numbers beyond tested may be solved already; not yet in the file */
            putc(l->bits[bytes - 1] & (0xff00 >> (((l->tested - 1) & 7) + 1)), f);
        }
    }
    if (fclose(f)) return 0;
    return rename(tmp, path) == 0;
}

/**
 * @brief Make or continue the lists of a rule file.
 * @param argc Number of arguments.
 * @param argv Options, the rule file and the output file.
 * @return 0 on success.
 */
int main(int argc, char **argv)
{
    static struct Rules r;
    long target = 5000, limit = 300000, len;
    int threads = 8, i, k, errline;
    unsigned char choice[MAXOPTIONS];
    const char *in = NULL, *out = NULL;
    char *text;
    long combos, c;

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-t") && i + 1 < argc) target = atol(argv[++i]);
        else if (!strcmp(argv[i], "-l") && i + 1 < argc) limit = atol(argv[++i]);
        else if (!strcmp(argv[i], "-j") && i + 1 < argc) threads = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-m") && i + 1 < argc) maxnumber = atol(argv[++i]);
        else if (!strcmp(argv[i], "-n") && i + 1 < argc) tries = atol(argv[++i]);
        else if (!strcmp(argv[i], "-p") && i + 1 < argc) permille = atol(argv[++i]);
        else if (!in) in = argv[i];
        else out = argv[i];
    }
    if (!in || !out || !(text = load(in, &len)) || !rules_parse(text, len, &r, &errline, NULL, NULL)) {
        fprintf(stderr, "usage: mksolvable [-t target] [-l positions] [-j threads] [-m max] [-n tries] [-p permille] file.rules out\n");
        return 1;
    }
    read_old(out);

    /* every combination of choices */
    combos = 1;
    for (i = 0; i < r.noptions; i++) combos *= r.options[i].nchoices;
    for (c = 0; c < combos; c++) {
        static struct Rules v;
        struct List *l;
        long x = c;
        char *p;
        for (i = 0; i < r.noptions; i++) {
            choice[i] = (unsigned char)(x % r.options[i].nchoices);
            x /= r.options[i].nchoices;
        }
        if (!rules_parse(text, len, &v, &errline, NULL, choice)) continue;
        if (!(l = list_of(rules_fingerprint(&v)))) {
            fprintf(stderr, "%s: too many lists\n", in);
            return 1;
        }
        if (l->label[0]) continue;
        l->rules = v;
        p = l->label;
        p += sprintf(p, "%s", v.name);
        for (k = 0; k < v.noptions; k++)
            if (p - l->label < 80) p += sprintf(p, "%s%s", k ? ", " : " / ", v.options[k].choices[choice[k]]);
    }

    for (i = 0; i < nlists; i++) {
        struct List *l = &lists[i];
        struct Work w;
        pthread_t tid[64];
        time_t t0 = time(NULL);
        long before = l->tested;
        if (!l->label[0] || l->winnable >= target) {
            if (l->label[0])
                printf("%-60s %6ld of %6ld winnable (done)\n", l->label, l->winnable, l->tested);
            continue;
        }
        memset(&w, 0, sizeof(w));
        w.list = l;
        w.next = l->tested + 1;
        w.target = target;
        w.limit = limit;
        l->limit = limit;
        w.last = tries > 0 && l->tested + tries < maxnumber ? l->tested + tries : maxnumber;
        w.running = threads < 64 ? threads : 64;
        w.done = calloc(maxnumber + 2, 1);
        if (!w.done) return 1;
        memset(w.done + 1, 1, l->tested);
        pthread_mutex_init(&w.lock, NULL);
        for (k = 0; k < threads && k < 64; k++) pthread_create(&tid[k], NULL, worker, &w);
        /* save about once a minute while the threads work */
        for (;;) {
            int running, s;
            for (s = 0; s < 60; s++) {
                pthread_mutex_lock(&w.lock);
                running = w.running;
                pthread_mutex_unlock(&w.lock);
                if (!running) break;
                sleep(1);
            }
            if (!running) break;
            pthread_mutex_lock(&w.lock);
            write_lists(out);
            pthread_mutex_unlock(&w.lock);
        }
        for (k = 0; k < threads && k < 64; k++) pthread_join(tid[k], NULL);
        pthread_mutex_destroy(&w.lock);
        free(w.done);
        printf("%-60s %6ld of %6ld winnable (%ld new, %ld at the limit, %ld s%s)\n", l->label, l->winnable,
               l->tested, l->tested - before, w.limits, (long)(time(NULL) - t0),
               l->winnable < target ? ", stopped early" : "");
        fflush(stdout);
        if (!write_lists(out)) {
            fprintf(stderr, "%s: cannot write\n", out);
            return 1;
        }
    }
    if (!write_lists(out)) {
        fprintf(stderr, "%s: cannot write\n", out);
        return 1;
    }
    free(text);
    return 0;
}
