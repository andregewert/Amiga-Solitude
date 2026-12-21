/**
 * @file scorefile.c
 * @brief The high scores in ENV:/ENVARC:Solitude.scores (see scorefile.h).
 *
 * Only the list asked for is taken into memory; saving reads the file
 * again and copies the lines of all other games.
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
#include "scorefile.h"

/** File name below ENV: and ENVARC:. */
#define SCOREFILE "Solitude.scores"

/**
 * @brief Read a file as text.
 * @param name The file.
 * @param[out] found The file is there (set also if it cannot be read).
 * @return The text, terminated (FreeVec() it), or NULL.
 */
static char *read_text(CONST_STRPTR name, BOOL *found)
{
    BPTR fh = Open((STRPTR)name, MODE_OLDFILE);
    char *text = NULL;
    LONG len;

    *found = fh != 0;
    if (!fh) return NULL;
    if (Seek(fh, 0, OFFSET_END) >= 0 && (len = Seek(fh, 0, OFFSET_BEGINNING)) >= 0 &&
        (text = AllocVec(len + 1, MEMF_ANY))) {
        if (Read(fh, text, len) == len) text[len] = 0;
        else {
            FreeVec(text);
            text = NULL;
        }
    }
    Close(fh);
    return text;
}

/**
 * @brief Read the high score file from ENV:, else from ENVARC:.
 * @param[out] found A file is there.
 * @return The text (FreeVec() it), or NULL.
 */
static char *read_scores(BOOL *found)
{
    char *text = read_text((CONST_STRPTR)"ENV:" SCOREFILE, found);
    return *found ? text : read_text((CONST_STRPTR)"ENVARC:" SCOREFILE, found);
}

void scorefile_load(const char *key, BOOL scored, struct ScoreList *l, char *name)
{
    BOOL found;
    char *text = read_scores(&found);
    scores_parse(text ? text : "", key, scored, l);
    if (name) scores_lastname(text ? text : "", name);
    if (text) FreeVec(text);
}

/**
 * @brief Write a text.
 * @param fh The file.
 * @param s The text.
 * @param len Its length.
 * @return TRUE on success.
 */
static BOOL put(BPTR fh, const char *s, LONG len)
{
    return Write(fh, (APTR)s, len) == len;
}

/**
 * @brief Write one file: head, the kept lines, the list.
 * @param file The file.
 * @param old The old text ("" if none).
 * @param key The key.
 * @param l The list.
 * @param name The name entered last.
 * @return TRUE on success.
 */
static BOOL save_file(CONST_STRPTR file, const char *old, const char *key, const struct ScoreList *l,
                      const char *name)
{
    static const char head[] = "; Solitude high scores: game:options=points,seconds,moves,number,day,name\n";
    char line[SCORELINELEN];
    BPTR fh = Open((STRPTR)file, MODE_NEWFILE);
    BOOL ok;
    int i;

    if (!fh) return FALSE;
    ok = put(fh, head, sizeof(head) - 1) && put(fh, "@name=", 6) && put(fh, name, strlen(name)) &&
         put(fh, "\n", 1);
    while (ok && *old) {
        const char *end = strchr(old, '\n');
        LONG len = end ? end - old : (LONG)strlen(old);
        if (len && *old != ';' && !scores_match(old, "@name") && !scores_match(old, key))
            ok = put(fh, old, len) && put(fh, "\n", 1);
        old += len + (end ? 1 : 0);
    }
    for (i = 0; i < l->n && ok; i++) {
        scores_line(line, key, &l->e[i]);
        ok = put(fh, line, strlen(line));
    }
    return Close(fh) && ok;
}

BOOL scorefile_save(const char *key, const struct ScoreList *l, const char *name)
{
    BOOL found, ok;
    char *text = read_scores(&found);
    if (found && !text) return FALSE;
    save_file((CONST_STRPTR)"ENV:" SCOREFILE, text ? text : "", key, l, name);
    ok = save_file((CONST_STRPTR)"ENVARC:" SCOREFILE, text ? text : "", key, l, name);
    if (text) FreeVec(text);
    return ok;
}
