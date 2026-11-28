/**
 * @file stats.c
 * @brief Statistics of the games played (see stats.h).
 *
 * The file is text, one line per entry:
 * "key=played,won,streak,beststreak,besttime,bestscore,scored". It is
 * written to ENV: and ENVARC: after every game that counts, so nothing
 * is lost when the program is not left through its menu. Lines that do
 * not parse are dropped.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>

#include <proto/exec.h>
#include <proto/dos.h>

#include <string.h>

#include "solitude.h"
#include "stats.h"

/** File name below ENV: and ENVARC:. */
#define STATFILE "Solitude.stats"

/** Number of values after the key. */
#define NVALUES 7

static struct StatEntry entries[MAXSTATS];  /**< the entries */
static int nentries;                        /**< entries used */

/**
 * @brief Parse one line "key=v1,v2,..." into a new entry.
 * @param line The line, terminated.
 */
static void parse_line(char *line)
{
    struct StatEntry *e;
    char *eq = strchr(line, '=');
    LONG v[NVALUES];
    int i, n;

    if (!eq || eq == line || eq - line >= STATKEYLEN || nentries >= MAXSTATS) return;
    line[eq - line] = 0;
    for (i = 0, eq++; i < NVALUES; i++) {
        if ((n = StrToLong((STRPTR)eq, &v[i])) <= 0) return;
        eq += n;
        if (i < NVALUES - 1 && *eq++ != ',') return;
    }
    e = &entries[nentries++];
    strcpy(e->key, line);
    e->played = v[0];
    e->won = v[1];
    e->streak = v[2];
    e->beststreak = v[3];
    e->besttime = v[4];
    e->bestscore = v[5];
    e->scored = v[6] != 0;
}

/**
 * @brief Read a statistics file.
 * @param name The file.
 * @return TRUE if it was there.
 */
static BOOL load_file(CONST_STRPTR name)
{
    enum { BUFSIZE = MAXSTATS * (STATKEYLEN + NVALUES * 12) };
    char *buf, *p, *line;
    LONG len;
    BPTR fh;

    if (!(fh = Open((STRPTR)name, MODE_OLDFILE))) return FALSE;
    if ((buf = AllocVec(BUFSIZE + 1, MEMF_ANY))) {
        len = Read(fh, buf, BUFSIZE);
        if (len < 0) len = 0;
        buf[len] = 0;
        for (p = line = buf; ; p++)
            if (*p == '\n' || !*p) {
                BOOL end = !*p;
                *p = 0;
                if (*line && *line != ';') parse_line(line);
                if (end) break;
                line = p + 1;
            }
        FreeVec(buf);
    }
    Close(fh);
    return TRUE;
}

void stats_load(void)
{
    nentries = 0;
    if (!load_file((CONST_STRPTR)"ENV:" STATFILE)) load_file((CONST_STRPTR)"ENVARC:" STATFILE);
}

/**
 * @brief Write the statistics to one file.
 * @param name The file.
 * @return TRUE on success.
 */
static BOOL save_file(CONST_STRPTR name)
{
    static const char head[] = "; Solitude statistics: game:options=played,won,streak,"
                               "beststreak,besttime,bestscore,scored\n";
    char line[STATKEYLEN + NVALUES * 12 + 2];
    BOOL ok;
    BPTR fh;
    int i;

    if (!(fh = Open((STRPTR)name, MODE_NEWFILE))) return FALSE;
    ok = Write(fh, (APTR)head, sizeof(head) - 1) == sizeof(head) - 1;
    for (i = 0; i < nentries && ok; i++) {
        const struct StatEntry *e = &entries[i];
        LONG args[NVALUES + 1];
        args[0] = (LONG)e->key;
        args[1] = e->played;
        args[2] = e->won;
        args[3] = e->streak;
        args[4] = e->beststreak;
        args[5] = e->besttime;
        args[6] = e->bestscore;
        args[7] = e->scored;
        str_format(line, sizeof(line), "%s=%ld,%ld,%ld,%ld,%ld,%ld,%ld\n", args);
        ok = Write(fh, line, strlen(line)) == (LONG)strlen(line);
    }
    Close(fh);
    return ok;
}

BOOL stats_save(void)
{
    save_file((CONST_STRPTR)"ENV:" STATFILE);
    return save_file((CONST_STRPTR)"ENVARC:" STATFILE);
}

struct StatEntry *stats_get(const char *key, BOOL create)
{
    struct StatEntry *e;
    int i;
    for (i = 0; i < nentries; i++)
        if (!strcmp(entries[i].key, key)) return &entries[i];
    if (!create || nentries >= MAXSTATS || strlen(key) >= STATKEYLEN) return NULL;
    e = &entries[nentries++];
    memset(e, 0, sizeof(*e));
    strcpy(e->key, key);
    return e;
}

void stats_record(const char *key, BOOL won, ULONG secs, BOOL scored, LONG score)
{
    struct StatEntry *e = stats_get(key, TRUE);
    if (!e) return;
    e->played++;
    if (won) {
        e->won++;
        if (++e->streak > e->beststreak) e->beststreak = e->streak;
        if (!e->besttime || secs < e->besttime) e->besttime = secs ? secs : 1;
        if (scored && (!e->scored || score > e->bestscore)) {
            e->bestscore = score;
            e->scored = TRUE;
        }
    } else
        e->streak = 0;
    stats_save();
}

void stats_reset(const char *key)
{
    struct StatEntry *e = stats_get(key, FALSE);
    if (!e) return;
    *e = entries[--nentries];
    stats_save();
}
