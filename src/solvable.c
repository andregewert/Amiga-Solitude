/**
 * @file solvable.c
 * @brief Winnable game numbers (see solvable.h).
 *
 * The order of a list of n numbers: index i goes to (i + step) mod n,
 * step about 0.618 n and without a common divisor with n, so the order
 * passes every index once and neighbouring numbers are far apart; it
 * starts at a random index. Solitude.solvable is text, one line per
 * list, "fingerprint=next index" (the fingerprint as a signed number).
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <devices/timer.h>

#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>

#include <string.h>

#include "solitude.h"
#include "solvable.h"

/** File name below ENV: and ENVARC:. */
#define STATEFILE "Solitude.solvable"

/** Most lists whose order is kept. */
#define MAXSTATES 128

/**
 * Fewest numbers a list needs to be used. mksolvable gives up on rules
 * the solver is too weak for (Spider with four suits) and still writes
 * the few numbers it found; those would only repeat.
 */
#define MINCOUNT 100

/** Where the order of one list stands. */
struct State {
    LONG fp;                /**< fingerprint of the list */
    ULONG next;             /**< index of the next number */
};

static char curgame[64];            /**< game of the list loaded, "" if none */
static ULONG curfp;                 /**< fingerprint asked for last */
static UBYTE *bits;                 /**< bitmap of the list (AllocVec), or NULL */
static ULONG tested;                /**< numbers 1 ... tested in bits */
static ULONG count;                 /**< winnable numbers in bits */
static struct State states[MAXSTATES];  /**< the orders */
static int nstates = -1;            /**< states used, -1: file not read yet */

/**
 * @brief Read a big-endian 32-bit number.
 * @param p The bytes.
 * @return The number.
 */
static ULONG get32(const UBYTE *p)
{
    return (ULONG)p[0] << 24 | (ULONG)p[1] << 16 | (ULONG)p[2] << 8 | p[3];
}

/**
 * @brief Read a whole file into memory.
 * @param name The file.
 * @param[out] len Its length.
 * @return The contents (AllocVec), or NULL.
 */
static UBYTE *read_file(CONST_STRPTR name, LONG *len)
{
    BPTR fh = Open((STRPTR)name, MODE_OLDFILE);
    UBYTE *buf = NULL;
    if (!fh) return NULL;
    if (Seek(fh, 0, OFFSET_END) >= 0 && (*len = Seek(fh, 0, OFFSET_BEGINNING)) > 0 &&
        (buf = AllocVec(*len + 1, MEMF_ANY))) {
        if (Read(fh, buf, *len) != *len) {
            FreeVec(buf);
            buf = NULL;
        } else
            buf[*len] = 0;
    }
    Close(fh);
    return buf;
}

/**
 * @brief Load the list of a fingerprint from a game's file.
 * @param game The game.
 * @param fp The fingerprint.
 */
static void load_list(CONST_STRPTR game, ULONG fp)
{
    char name[96];
    LONG args[1], len, pos = 8;
    UBYTE *t;
    int i, n;

    args[0] = (LONG)game;
    str_format(name, sizeof(name), "PROGDIR:Solvable/%s.solvable", args);
    if (!(t = read_file((CONST_STRPTR)name, &len))) return;
    if (len >= 8 && !memcmp(t, "SOLV", 4) && t[4] == 1) {
        n = t[5];
        for (i = 0; i < n && pos + 16 <= len; i++) {
            ULONG lfp = get32(t + pos), ltested = get32(t + pos + 4), bytes = (ltested + 7) / 8;
            if (pos + 16 + (LONG)bytes > len) break;
            if (lfp == fp && get32(t + pos + 8) >= MINCOUNT && (bits = AllocVec(bytes, MEMF_ANY))) {
                CopyMem(t + pos + 16, bits, bytes);
                tested = ltested;
                count = get32(t + pos + 8);
                break;
            }
            pos += 16 + bytes;
        }
    }
    FreeVec(t);
}

ULONG solvable_select(CONST_STRPTR game, const struct Rules *r)
{
    ULONG fp = rules_fingerprint(r);
    if (fp == curfp && !strcmp(curgame, (const char *)game)) return count;
    solvable_free();
    strncpy(curgame, (const char *)game, sizeof(curgame) - 1);
    curfp = fp;
    load_list(game, fp);
    return count;
}

void solvable_free(void)
{
    if (bits) FreeVec(bits);
    bits = NULL;
    tested = count = 0;
    curgame[0] = 0;
    curfp = 0;
}

/**
 * @brief Read the orders from ENV:, else ENVARC:.
 */
static void load_states(void)
{
    static const char *const names[] = { "ENV:" STATEFILE, "ENVARC:" STATEFILE };
    int k;
    nstates = 0;
    for (k = 0; k < 2 && !nstates; k++) {
        LONG len, n;
        UBYTE *t = read_file((CONST_STRPTR)names[k], &len);
        char *p;
        if (!t) continue;
        for (p = (char *)t; *p && nstates < MAXSTATES; ) {
            LONG fp, next;
            if (*p != ';' && (n = StrToLong((STRPTR)p, &fp)) > 0 && p[n] == '=' &&
                StrToLong((STRPTR)p + n + 1, &next) > 0 && next >= 0) {
                states[nstates].fp = fp;
                states[nstates].next = (ULONG)next;
                nstates++;
            }
            while (*p && *p != '\n') p++;
            if (*p) p++;
        }
        FreeVec(t);
    }
}

/**
 * @brief Write the orders to one file.
 * @param name The file.
 */
static void save_states(CONST_STRPTR name)
{
    static const char head[] = "; Solitude: where the order of each list of winnable game numbers stands\n";
    char line[40];
    BPTR fh;
    int i;
    if (!(fh = Open((STRPTR)name, MODE_NEWFILE))) return;
    Write(fh, (APTR)head, sizeof(head) - 1);
    for (i = 0; i < nstates; i++) {
        LONG args[2];
        args[0] = states[i].fp;
        args[1] = (LONG)states[i].next;
        str_format(line, sizeof(line), "%ld=%ld\n", args);
        Write(fh, line, strlen(line));
    }
    Close(fh);
}

/**
 * @brief Greatest common divisor.
 * @param a A number.
 * @param b Another.
 * @return Their greatest common divisor.
 */
static ULONG gcd(ULONG a, ULONG b)
{
    while (b) {
        ULONG t = a % b;
        a = b;
        b = t;
    }
    return a;
}

ULONG solvable_next(void)
{
    struct State *s = NULL;
    ULONG step, idx, i, k;
    int j;

    if (!bits || !count) return 0;
    if (nstates < 0) load_states();
    for (j = 0; j < nstates && !s; j++)
        if (states[j].fp == (LONG)curfp) s = &states[j];
    if (!s) {
        ULONG secs, micros;
        if (nstates == MAXSTATES) {         /* forget the oldest */
            memmove(states, states + 1, (MAXSTATES - 1) * sizeof(*states));
            nstates--;
        }
        s = &states[nstates++];
        s->fp = (LONG)curfp;
        CurrentTime(&secs, &micros);
        s->next = (secs ^ micros) % count;
    }
    idx = s->next % count;
    for (step = count * 618 / 1000 | 1; gcd(step, count) != 1; step++) ;
    s->next = (idx + step) % count;
    save_states((CONST_STRPTR)"ENV:" STATEFILE);
    save_states((CONST_STRPTR)"ENVARC:" STATEFILE);

    /* the idx-th number of the bitmap, counted from 0 */
    for (i = 0, k = 0; i < tested; i++)
        if (bits[i >> 3] & (0x80 >> (i & 7)) && k++ == idx) return i + 1;
    return 0;
}
