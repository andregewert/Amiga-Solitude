/**
 * @file scores.c
 * @brief High scores of one game: order and text form (see scores.h).
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <stdlib.h>
#include <string.h>

#include "scores.h"

/**
 * @brief Is a result better than another?
 * @param a One.
 * @param b The other.
 * @param scored The game counts points.
 * @return Non-zero if a is better, 0 also if they are equal.
 */
static int better(const struct Score *a, const struct Score *b, int scored)
{
    if (scored && a->score != b->score) return a->score > b->score;
    if (a->secs != b->secs) return a->secs < b->secs;
    return a->moves < b->moves;
}

int scores_place(const struct ScoreList *l, const struct Score *s, int scored)
{
    int i;
    for (i = 0; i < l->n; i++)
        if (better(s, &l->e[i], scored)) return i;
    return i < MAXSCORES ? i : -1;
}

int scores_insert(struct ScoreList *l, const struct Score *s, int scored)
{
    int i, k = scores_place(l, s, scored);
    if (k < 0) return -1;
    if (l->n < MAXSCORES) l->n++;
    for (i = l->n - 1; i > k; i--) l->e[i] = l->e[i - 1];
    l->e[k] = *s;
    return k;
}

const char *scores_match(const char *line, const char *key)
{
    size_t n = strlen(key);
    return !strncmp(line, key, n) && line[n] == '=' ? line + n + 1 : NULL;
}

/**
 * @brief Copy the rest of a line as a name, cut to its room.
 * @param[out] name Room for #SCORENAMELEN characters.
 * @param p The text, up to the end of the line.
 */
static void copy_name(char *name, const char *p)
{
    int n = 0;
    while (*p && *p != '\n' && *p != '\r' && n < SCORENAMELEN - 1) name[n++] = *p++;
    name[n] = 0;
}

/**
 * @brief The start of the next line.
 * @param p Somewhere in a line.
 * @return The next line, or NULL after the last one.
 */
static const char *next_line(const char *p)
{
    p = strchr(p, '\n');
    return p && p[1] ? p + 1 : NULL;
}

void scores_parse(const char *text, const char *key, int scored, struct ScoreList *l)
{
    const char *line, *p;
    l->n = 0;
    for (line = text; line; line = next_line(line)) {
        struct Score s;
        long v[5];
        int i;
        if (!(p = scores_match(line, key))) continue;
        for (i = 0; i < 5; i++) {
            char *end;
            /* strtol() would skip a newline and read on in the next line */
            if (*p != '-' && (*p < '0' || *p > '9')) break;
            v[i] = strtol(p, &end, 10);
            if (end == p || *end != ',') break;
            p = end + 1;
        }
        if (i < 5) continue;
        memset(&s, 0, sizeof(s));
        s.score = v[0];
        s.secs = v[1];
        s.moves = v[2];
        s.number = v[3];
        s.day = v[4];
        copy_name(s.name, p);
        scores_insert(l, &s, scored);
    }
}

void scores_lastname(const char *text, char *name)
{
    const char *line, *p;
    name[0] = 0;
    for (line = text; line; line = next_line(line))
        if ((p = scores_match(line, "@name"))) {
            copy_name(name, p);
            return;
        }
}

/**
 * @brief Append a number and a comma (no stdio, see the devkit rules).
 * @param p Where to write.
 * @param v The number.
 * @return The end of the text.
 */
static char *put_number(char *p, long v)
{
    char digits[24];
    unsigned long u = v < 0 ? 0UL - (unsigned long)v : (unsigned long)v;
    int n = 0;
    if (v < 0) *p++ = '-';
    do digits[n++] = (char)('0' + u % 10); while (u /= 10);
    while (n) *p++ = digits[--n];
    *p++ = ',';
    return p;
}

void scores_line(char *line, const char *key, const struct Score *s)
{
    char *p = line;
    strcpy(p, key);
    p += strlen(p);
    *p++ = '=';
    p = put_number(p, s->score);
    p = put_number(p, (long)s->secs);
    p = put_number(p, (long)s->moves);
    p = put_number(p, (long)s->number);
    p = put_number(p, (long)s->day);
    strcpy(p, s->name);
    strcat(p, "\n");
}
