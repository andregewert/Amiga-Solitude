/**
 * @file settings.c
 * @brief Settings in the tool types of the program icon.
 *
 * Writing keeps every tool type that is not one of ours in its place
 * (also the IM1=/IM2= lines of NewIcons) and puts our keys in front.
 *
 * The game options are one tool type per game, "OPTIONS.Klondike=2,1,1",
 * so each stays short and easy to edit in the Information window. In
 * memory they are one list "Klondike:2,1,1;Gaps:2" for rules.c.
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
#include "solitude.h"

/** Our keys, also used to recognise our tool types when writing. */
static const char *const keys[] = { "GAME", "CARDS", "PUBSCREEN", "TABLECOLOR", "SELECTCOLOR",
                                     "AUTOPLAY", "ANIMATION", "ANIMATEMOVES", "SOUND", "SOLVABLE", "BACK", "BACKDROP", "LEFT", "TOP", "WIDTH", "HEIGHT", "OPTIONS", NULL };

void settings_default(struct Settings *s)
{
    memset(s, 0, sizeof(*s));
    strcpy(s->game, "Klondike");
    s->table = DEFAULT_TABLE;
    s->select = DEFAULT_SELECT;
    s->autoplay = TRUE;
    s->animate = TRUE;
    s->animmoves = TRUE;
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

/**
 * @brief Collect the tool types "OPTIONS.\<game\>=\<choices\>" into the list.
 *
 * Entries that do not fit into the list are left out.
 *
 * @param s The settings.
 * @param tt The tool types.
 */
static void options_load(struct Settings *s, CONST_STRPTR *tt)
{
    ULONG n = 0;
    s->options[0] = 0;
    for (; *tt; tt++) {
        const char *t = (const char *)*tt, *eq;
        ULONG l;
        if (strncmp(t, "OPTIONS.", 8) || !(eq = strchr(t + 8, '=')) || eq == t + 8) continue;
        l = strlen(t + 8);
        if (n + l + 2 > sizeof(s->options)) continue;
        if (n) s->options[n++] = ';';
        memcpy(s->options + n, t + 8, l);
        s->options[n + (eq - t - 8)] = ':';
        n += l;
        s->options[n] = 0;
    }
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
        if ((v = FindToolType(tt, (STRPTR)"SELECTCOLOR"))) parse_colour(v, &s->select);
        if ((v = FindToolType(tt, (STRPTR)"AUTOPLAY")))
            s->autoplay = !MatchToolValue(v, (STRPTR)"NO") && !MatchToolValue(v, (STRPTR)"OFF");
        if ((v = FindToolType(tt, (STRPTR)"ANIMATION")))
            s->animate = !MatchToolValue(v, (STRPTR)"NO") && !MatchToolValue(v, (STRPTR)"OFF");
        if ((v = FindToolType(tt, (STRPTR)"ANIMATEMOVES")))
            s->animmoves = !MatchToolValue(v, (STRPTR)"NO") && !MatchToolValue(v, (STRPTR)"OFF");
        if ((v = FindToolType(tt, (STRPTR)"SOUND")))
            s->sound = MatchToolValue(v, (STRPTR)"YES") || MatchToolValue(v, (STRPTR)"ON");
        if ((v = FindToolType(tt, (STRPTR)"SOLVABLE")))
            s->solvable = MatchToolValue(v, (STRPTR)"YES") || MatchToolValue(v, (STRPTR)"ON");
        if ((v = FindToolType(tt, (STRPTR)"BACKDROP"))) copy_str(s->backdrop, sizeof(s->backdrop), v);
        if ((v = FindToolType(tt, (STRPTR)"BACK")) && StrToLong(v, &n) > 0 && n >= 1 && n <= 9) s->back = n - 1;
        if ((v = FindToolType(tt, (STRPTR)"LEFT")) && StrToLong(v, &n) > 0 && n >= 0) s->left = n;
        if ((v = FindToolType(tt, (STRPTR)"TOP")) && StrToLong(v, &n) > 0 && n >= 0) s->top = n;
        if ((v = FindToolType(tt, (STRPTR)"WIDTH")) && StrToLong(v, &n) > 0 && n > 0 && n < 0x7fff) s->width = n;
        if ((v = FindToolType(tt, (STRPTR)"HEIGHT")) && StrToLong(v, &n) > 0 && n > 0 && n < 0x7fff) s->height = n;
        options_load(s, tt);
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
        if (!strncmp(t, keys[i], l) && (t[l] == '=' || t[l] == 0 || t[l] == ')' || t[l] == '.')) return TRUE;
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
    enum { ENTRY = PATHLEN + 16, OWN = 16 };
    struct DiskObject *dob;
    STRPTR *old, *tt;
    char *mine, *opt;
    const char *p;
    LONG nold = 0, i, k = 0, nopt = 0, args[1];
    BOOL ok = FALSE;
    static const char hex[] = "0123456789ABCDEF";
    char colour[7], num[12];

    if (!IconBase) return FALSE;
    if (!(dob = GetDiskObject((STRPTR)icon)) && !(dob = GetDefDiskObject(WBTOOL))) return FALSE;
    old = (STRPTR *)dob->do_ToolTypes;
    if (old) while (old[nold]) nold++;
    for (p = s->options; *p; p++)
        if (*p == ';') nopt++;
    if (s->options[0]) nopt++;
    /* our entries, then one "OPTIONS.<game>=..." per entry of the list */
    if (!(tt = AllocVec((nold + OWN + nopt + 1) * sizeof(STRPTR) + OWN * ENTRY +
                        strlen(s->options) + 9 * nopt + 1, MEMF_CLEAR))) goto out;
    mine = (char *)(tt + nold + OWN + nopt + 1);
    opt = mine + OWN * ENTRY;

    entry(mine + k * ENTRY, "GAME", s->game), tt[k] = (STRPTR)(mine + k * ENTRY), k++;
    if (s->cards[0]) entry(mine + k * ENTRY, "CARDS", s->cards), tt[k] = (STRPTR)(mine + k * ENTRY), k++;
    if (s->pubscreen[0]) entry(mine + k * ENTRY, "PUBSCREEN", s->pubscreen), tt[k] = (STRPTR)(mine + k * ENTRY), k++;
    for (i = 0; i < 6; i++) colour[i] = hex[(s->table >> (20 - 4 * i)) & 15];
    colour[6] = 0;
    entry(mine + k * ENTRY, "TABLECOLOR", colour), tt[k] = (STRPTR)(mine + k * ENTRY), k++;
    for (i = 0; i < 6; i++) colour[i] = hex[(s->select >> (20 - 4 * i)) & 15];
    entry(mine + k * ENTRY, "SELECTCOLOR", colour), tt[k] = (STRPTR)(mine + k * ENTRY), k++;
    entry(mine + k * ENTRY, "AUTOPLAY", s->autoplay ? "YES" : "NO"), tt[k] = (STRPTR)(mine + k * ENTRY), k++;
    entry(mine + k * ENTRY, "ANIMATION", s->animate ? "YES" : "NO"), tt[k] = (STRPTR)(mine + k * ENTRY), k++;
    entry(mine + k * ENTRY, "ANIMATEMOVES", s->animmoves ? "YES" : "NO"), tt[k] = (STRPTR)(mine + k * ENTRY), k++;
    entry(mine + k * ENTRY, "SOUND", s->sound ? "YES" : "NO"), tt[k] = (STRPTR)(mine + k * ENTRY), k++;
    entry(mine + k * ENTRY, "SOLVABLE", s->solvable ? "YES" : "NO"), tt[k] = (STRPTR)(mine + k * ENTRY), k++;
    args[0] = s->back + 1;
    str_format(num, sizeof(num), "%ld", args);
    entry(mine + k * ENTRY, "BACK", num), tt[k] = (STRPTR)(mine + k * ENTRY), k++;
    if (s->backdrop[0]) entry(mine + k * ENTRY, "BACKDROP", s->backdrop), tt[k] = (STRPTR)(mine + k * ENTRY), k++;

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
    for (p = s->options; *p; ) {
        tt[k++] = (STRPTR)opt;
        strcpy(opt, "OPTIONS.");
        opt += 8;
        for (; *p && *p != ';'; p++) *opt++ = *p == ':' ? '=' : *p;
        *opt++ = 0;
        if (*p == ';') p++;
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
