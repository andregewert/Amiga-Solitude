/**
 * @file settings.c
 * @brief Settings in the tool types of the program icon.
 *
 * Writing keeps every tool type that is not one of ours in its place
 * (also the IM1=/IM2= lines of NewIcons) and puts our keys in front.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <workbench/workbench.h>
#include <workbench/icon.h>

#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/icon.h>

#include <string.h>

#include "settings.h"
#include "solitaire.h"

/** Our keys, also used to recognise our tool types when writing. */
static const char *const keys[] = { "GAME", "CARDS", "PUBSCREEN", "TABLECOLOR", "LEFT", "TOP",
                                     "WIDTH", "HEIGHT", NULL };

void settings_default(struct Settings *s)
{
    memset(s, 0, sizeof(*s));
    strcpy(s->game, "Klondike");
    s->table = DEFAULT_TABLE;
    s->left = s->top = -1;
}

/**
 * @brief Copy a string with a size limit.
 * @param dst Target.
 * @param size Its size.
 * @param src Source.
 */
static void copy_str(char *dst, ULONG size, CONST_STRPTR src)
{
    strncpy(dst, (const char *)src, size - 1);
    dst[size - 1] = 0;
}

/**
 * @brief Parse a colour: "RRGGBB" or "RGB" (12 bits, as in the Amiga
 *        palette), each optionally after "#", "$" or "0x"; blanks around
 *        it are allowed.
 * @param v The text.
 * @param[out] rgb The colour, 0xRRGGBB.
 * @return TRUE if valid.
 */
static BOOL parse_colour(CONST_STRPTR v, ULONG *rgb)
{
    ULONG c = 0;
    int n = 0;
    while (*v == ' ') v++;
    if (*v == '#' || *v == '$') v++;
    else if (v[0] == '0' && (v[1] | 0x20) == 'x') v += 2;
    for (; *v && *v != ' '; v++, n++) {
        char d = *v | 0x20;
        if (n == 6) return FALSE;
        if (*v >= '0' && *v <= '9') c = c << 4 | (*v - '0');
        else if (d >= 'a' && d <= 'f') c = c << 4 | (d - 'a' + 10);
        else return FALSE;
    }
    while (*v == ' ') v++;
    if (*v) return FALSE;
    if (n == 3) c = (c & 0xf00) * 0x1100 | (c & 0x0f0) * 0x110 | (c & 0x00f) * 0x11;
    else if (n != 6) return FALSE;
    *rgb = c;
    return TRUE;
}

BOOL settings_load(struct Settings *s, CONST_STRPTR icon)
{
    struct DiskObject *dob;
    CONST_STRPTR *tt;
    STRPTR v;
    LONG n;

    if (!IconBase || !(dob = GetDiskObject((STRPTR)icon))) return FALSE;
    tt = (CONST_STRPTR *)dob->do_ToolTypes;
    if (tt) {
        if ((v = FindToolType(tt, (STRPTR)"GAME"))) copy_str(s->game, sizeof(s->game), v);
        if ((v = FindToolType(tt, (STRPTR)"CARDS"))) copy_str(s->cards, sizeof(s->cards), v);
        if ((v = FindToolType(tt, (STRPTR)"PUBSCREEN"))) copy_str(s->pubscreen, sizeof(s->pubscreen), v);
        if ((v = FindToolType(tt, (STRPTR)"TABLECOLOR"))) parse_colour(v, &s->table);
        if ((v = FindToolType(tt, (STRPTR)"LEFT")) && StrToLong(v, &n) > 0 && n >= 0) s->left = n;
        if ((v = FindToolType(tt, (STRPTR)"TOP")) && StrToLong(v, &n) > 0 && n >= 0) s->top = n;
        if ((v = FindToolType(tt, (STRPTR)"WIDTH")) && StrToLong(v, &n) > 0 && n > 0 && n < 0x7fff) s->width = n;
        if ((v = FindToolType(tt, (STRPTR)"HEIGHT")) && StrToLong(v, &n) > 0 && n > 0 && n < 0x7fff) s->height = n;
    }
    FreeDiskObject(dob);
    return TRUE;
}

/**
 * @brief Is a tool type one of our keys (also disabled as "(KEY=...)")?
 * @param t The tool type.
 * @return TRUE if so.
 */
static BOOL ours(const char *t)
{
    int i;
    if (*t == '(') t++;
    for (i = 0; keys[i]; i++) {
        size_t l = strlen(keys[i]);
        if (!strncmp(t, keys[i], l) && (t[l] == '=' || t[l] == 0 || t[l] == ')')) return TRUE;
    }
    return FALSE;
}

/**
 * @brief Append "KEY=value" to a buffer of entries.
 * @param buf The entry (PATHLEN + 16 bytes).
 * @param key The key.
 * @param value The value.
 */
static void entry(char *buf, const char *key, const char *value)
{
    strcpy(buf, key);
    strcat(buf, "=");
    strncat(buf, value, PATHLEN - 1);
}

BOOL settings_save(const struct Settings *s, CONST_STRPTR icon)
{
    enum { ENTRY = PATHLEN + 16, OWN = 8 };
    struct DiskObject *dob;
    STRPTR *old, *tt;
    char *mine;
    LONG nold = 0, i, k = 0, args[1];
    BOOL ok = FALSE;
    static const char hex[] = "0123456789ABCDEF";
    char colour[7], num[12];

    if (!IconBase) return FALSE;
    if (!(dob = GetDiskObject((STRPTR)icon)) && !(dob = GetDefDiskObject(WBTOOL))) return FALSE;
    old = (STRPTR *)dob->do_ToolTypes;
    if (old) while (old[nold]) nold++;
    if (!(tt = AllocVec((nold + OWN + 1) * sizeof(STRPTR) + OWN * ENTRY, MEMF_CLEAR))) goto out;
    mine = (char *)(tt + nold + OWN + 1);

    entry(mine + k * ENTRY, "GAME", s->game), tt[k] = (STRPTR)(mine + k * ENTRY), k++;
    if (s->cards[0]) entry(mine + k * ENTRY, "CARDS", s->cards), tt[k] = (STRPTR)(mine + k * ENTRY), k++;
    if (s->pubscreen[0]) entry(mine + k * ENTRY, "PUBSCREEN", s->pubscreen), tt[k] = (STRPTR)(mine + k * ENTRY), k++;
    for (i = 0; i < 6; i++) colour[i] = hex[(s->table >> (20 - 4 * i)) & 15];
    colour[6] = 0;
    entry(mine + k * ENTRY, "TABLECOLOR", colour), tt[k] = (STRPTR)(mine + k * ENTRY), k++;
    if (s->left >= 0) {
        args[0] = s->left;
        str_format(num, sizeof(num), "%ld", args);
        entry(mine + k * ENTRY, "LEFT", num), tt[k] = (STRPTR)(mine + k * ENTRY), k++;
    }
    if (s->top >= 0) {
        args[0] = s->top;
        str_format(num, sizeof(num), "%ld", args);
        entry(mine + k * ENTRY, "TOP", num), tt[k] = (STRPTR)(mine + k * ENTRY), k++;
    }
    if (s->width > 0 && s->height > 0) {
        args[0] = s->width;
        str_format(num, sizeof(num), "%ld", args);
        entry(mine + k * ENTRY, "WIDTH", num), tt[k] = (STRPTR)(mine + k * ENTRY), k++;
        args[0] = s->height;
        str_format(num, sizeof(num), "%ld", args);
        entry(mine + k * ENTRY, "HEIGHT", num), tt[k] = (STRPTR)(mine + k * ENTRY), k++;
    }
    for (i = 0; i < nold; i++)
        if (!ours((const char *)old[i])) tt[k++] = old[i];
    tt[k] = NULL;

    dob->do_ToolTypes = (STRPTR *)tt;
    ok = PutDiskObject((STRPTR)icon, dob);
    dob->do_ToolTypes = (STRPTR *)old;
    FreeVec(tt);
out:
    FreeDiskObject(dob);
    return ok;
}
