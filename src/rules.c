/**
 * @file rules.c
 * @brief Parser of the rule files (plain ANSI C).
 *
 * Lines are "[Section]", "Key = Value" or comments (';' or '#'). Keys and
 * values are not case sensitive. A pile section is stored when the next
 * section starts; Count, Rows and Columns expand it into several piles.
 *
 * Two passes: the first reads only the [Option] sections and checks
 * every Set line on a section with defaults, the second reads the rest
 * and applies the Set lines of the choices taken to each section just
 * before it is stored.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <string.h>

#include "rules.h"

/** A pile section while it is read, before it is expanded. */
struct Section {
    struct PileRule p;      /**< the settings of every pile of the section */
    int count;              /**< Count: number of piles */
    int dx2;                /**< Step: distance between them, half units */
    int dy2;                /**< Step, vertical */
    int rows;               /**< Pyramid/Grid: rows */
    int cols;               /**< Grid: columns */
    int down_inc;           /**< Deal: face-down cards more per pile */
    int up_inc;             /**< Deal: face-up cards more per pile */
    int deal_max;           /**< DealMax: most cards dealt to one pile, 0 for no limit */
};

/** Section names, in the order of #PileType, ended by NULL; "Game", "Score" and "Option" are handled apart. */
static const char *const type_names[] = {
    "Stock", "Waste", "Foundation", "Tableau", "Cell", "Pyramid", "Grid", NULL
};

/**
 * @brief Compare two strings without regard to case (ASCII).
 * @param a First string.
 * @param b Second string.
 * @return Non-zero if equal.
 */
static int same(const char *a, const char *b)
{
    while (*a && *b) {
        char x = *a++, y = *b++;
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y) return 0;
    }
    return *a == *b;
}

/**
 * @brief Index of a word in a list (case insensitive).
 * @param v The word.
 * @param list The words, ended by NULL.
 * @return Its index or -1.
 */
static int lookup(const char *v, const char *const *list)
{
    int i;
    for (i = 0; list[i]; i++)
        if (same(v, list[i])) return i;
    return -1;
}

/**
 * @brief Read a decimal number; one decimal ".5" is allowed and doubles it.
 *
 * @param s Where to start; advanced past the number and blanks.
 * @param[out] v The value, doubled ("1.5" gives 3), or as is if half is 0.
 * @param half Non-zero to return half units.
 * @return Non-zero if a number was there.
 */
static int number(const char **s, int *v, int half)
{
    const char *p = *s;
    int n = 0, neg = 0, any = 0;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '-') neg = 1, p++;
    while (*p >= '0' && *p <= '9') n = n * 10 + (*p++ - '0'), any = 1;
    if (half) {
        n *= 2;
        if (*p == '.') {
            p++;
            if (*p == '5') n++, any = 1;
            else if (*p != '0') return 0;
            p++;
        }
    }
    while (*p == ' ' || *p == '\t') p++;
    *v = neg ? -n : n;
    *s = p;
    return any;
}

/**
 * @brief Read a pair "x,y".
 * @param v The text.
 * @param[out] x First value.
 * @param[out] y Second value.
 * @param half Non-zero for half units.
 * @return Non-zero if valid.
 */
static int pair(const char *v, int *x, int *y, int half)
{
    if (!number(&v, x, half) || *v++ != ',' || !number(&v, y, half)) return 0;
    return *v == 0;
}

/**
 * @brief A rank: A, 2 ... 10, J, Q, K.
 * @param v The text.
 * @return 1-13, or 0 if it is none.
 */
static int rank(const char *v)
{
    static const char *const names[] = { "A", "J", "Q", "K", "Ace", "Jack", "Queen", "King", NULL };
    static const int values[] = { 1, 11, 12, 13, 1, 11, 12, 13 };
    int i = lookup(v, names), n;
    if (i >= 0) return values[i];
    if (number(&v, &n, 0) && *v == 0 && n >= 1 && n <= 13) return n;
    return 0;
}

/**
 * @brief Read "yes"/"no".
 * @param v The text.
 * @param[out] b 1 or 0.
 * @return Non-zero if valid.
 */
static int yesno(const char *v, int *b)
{
    static const char *const names[] = { "no", "yes", "off", "on", "false", "true", "0", "1", NULL };
    int i = lookup(v, names);
    if (i < 0) return 0;
    *b = i & 1;
    return 1;
}

/**
 * @brief Read the deal of a pile: "rest" or a list like "0+1 down, 1 up".
 * @param v The text.
 * @param s The section.
 * @return Non-zero if valid.
 */
static int deal(const char *v, struct Section *s)
{
    if (same(v, "rest")) {
        s->p.deal_rest = 1;
        return 1;
    }
    if (same(v, "up")) {
        s->p.deal_up = 1;
        return 1;
    }
    if (same(v, "down")) {
        s->p.deal_down = 1;
        return 1;
    }
    while (*v) {
        int n, inc = 0;
        char word[8];
        int k = 0;
        if (!number(&v, &n, 0)) return 0;
        if (*v == '+') {
            v++;
            if (!number(&v, &inc, 0)) return 0;
        }
        while (*v && *v != ',' && *v != ' ' && k < 7) word[k++] = *v++;
        word[k] = 0;
        while (*v == ' ') v++;
        if (same(word, "down")) s->p.deal_down = n, s->down_inc = inc;
        else if (same(word, "up")) s->p.deal_up = n, s->up_inc = inc;
        else return 0;
        if (*v == ',') v++;
        else if (*v) return 0;
    }
    return 1;
}

/**
 * @brief Default settings of a pile type.
 * @param s The section to set.
 * @param type Its #PileType.
 */
static void section_default(struct Section *s, int type)
{
    memset(s, 0, sizeof(*s));
    s->p.type = type;
    s->p.row = s->p.col = -1;
    s->p.cover[0] = s->p.cover[1] = -1;
    s->p.movesuit = -1;
    s->count = 1;
    s->dx2 = 2;
    s->rows = s->cols = 1;
    switch (type) {
    case PT_STOCK:
        s->p.base = BASE_NONE;
        s->p.draw = 1;
        s->p.redeals = REDEALS_UNLIMITED;
        s->p.dealempty = 1;
        break;
    case PT_WASTE:
        s->p.base = BASE_NONE;
        s->p.move = MOVE_TOP;
        break;
    case PT_FOUNDATION:
        s->p.build = BUILD_UP;
        s->p.suit = SUIT_SAME;
        s->p.base = 1;
        s->p.move = MOVE_TOP;
        break;
    case PT_TABLEAU:
        s->p.fan = FAN_DOWN;
        s->p.build = BUILD_DOWN;
        s->p.suit = SUIT_ALTERNATE;
        s->p.move = MOVE_SEQUENCE;
        s->p.autoflip = 1;
        break;
    case PT_CELL:
        s->p.max = 1;
        s->p.move = MOVE_TOP;
        break;
    case PT_PYRAMID:
        s->rows = 7;
        s->p.deal_up = 1;
        s->p.max = 1;
        s->p.base = BASE_NONE;
        s->p.move = MOVE_TOP;
        break;
    case PT_GAP:
        s->rows = 4;
        s->cols = 13;
        s->p.deal_up = 1;
        s->p.max = 1;
        s->p.move = MOVE_TOP;
        break;
    }
}

/**
 * @brief Store a finished pile section as one or more piles.
 * @param r The variant.
 * @param s The section.
 * @return Non-zero if there was room.
 */
static int section_store(struct Rules *r, struct Section *s)
{
    int i, j, first = r->npiles;
    struct PileRule *p;

    if (s->p.type == PT_PYRAMID) {
        if (r->npiles + s->rows * (s->rows + 1) / 2 > MAXPILES) return 0;
        /* row i has i+1 places, centred under the apex at x2/y2;
         * place (i,j) lies on (i+1,j) and (i+1,j+1)                */
        for (i = 0; i < s->rows; i++)
            for (j = 0; j <= i; j++) {
                p = &r->piles[r->npiles++];
                *p = s->p;
                p->x2 = s->p.x2 + 2 * j - i;
                p->y2 = s->p.y2 + i;
                p->row = i;
                p->col = j;
                if (i + 1 < s->rows) {
                    int below = first + (i + 1) * (i + 2) / 2 + j;
                    p->cover[0] = below;
                    p->cover[1] = below + 1;
                }
            }
        return 1;
    }
    if (s->p.type == PT_GAP) {
        if (r->npiles + s->rows * s->cols > MAXPILES || r->gridcols) return 0;
        r->gridcols = s->cols;
        r->gridrows = s->rows;
        for (i = 0; i < s->rows; i++)
            for (j = 0; j < s->cols; j++) {
                p = &r->piles[r->npiles++];
                *p = s->p;
                p->x2 = s->p.x2 + 2 * j;
                p->y2 = s->p.y2 + 2 * i;
                p->row = i;
                p->col = j;
            }
        return 1;
    }
    if (r->npiles + s->count > MAXPILES) return 0;
    for (i = 0; i < s->count; i++) {
        p = &r->piles[r->npiles++];
        *p = s->p;
        p->x2 = s->p.x2 + i * s->dx2;
        p->y2 = s->p.y2 + i * s->dy2;
        p->deal_down = s->p.deal_down + i * s->down_inc;
        p->deal_up = s->p.deal_up + i * s->up_inc;
        /* DealMax: face-up cards are left out first (Raglan: 1 ... 7, 7, 7) */
        if (s->deal_max && p->deal_down + p->deal_up > s->deal_max) {
            if (p->deal_down > s->deal_max) p->deal_down = s->deal_max;
            p->deal_up = s->deal_max - p->deal_down;
        }
    }
    return 1;
}

/**
 * @brief Apply one key of the [Game] section.
 * @param r The variant.
 * @param key The key.
 * @param v Its value.
 * @return Non-zero if valid.
 */
static int game_key(struct Rules *r, const char *key, const char *v)
{
    static const char *const engines[] = { "Tableau", "Pairs", "Gaps", NULL };
    static const char *const wins[] = { "Foundations", "Pyramid", "All", "Gaps", "Tableau", NULL };
    int n;

    if (same(key, "Name")) {
        strncpy(r->name, v, sizeof(r->name) - 1);
        r->name[sizeof(r->name) - 1] = 0;
    } else if (same(key, "Engine")) {
        if ((n = lookup(v, engines)) < 0) return 0;
        r->engine = n;
        r->win = n == ENG_PAIRS ? WIN_PYRAMID : n == ENG_GAPS ? WIN_GAPS : WIN_FOUNDATIONS;
    } else if (same(key, "Win")) {
        if ((n = lookup(v, wins)) < 0) return 0;
        r->win = n;
    } else if (same(key, "Decks")) {
        if (!number(&v, &n, 0) || *v || n < 1 || n > 2) return 0;
        r->decks = n;
    } else if (same(key, "Suits")) {
        if (!number(&v, &n, 0) || *v || (n != 1 && n != 2 && n != 4)) return 0;
        r->suits = n;
    } else if (same(key, "Sum")) {
        if (!number(&v, &n, 0) || *v || n < 2 || n > 26) return 0;
        r->sum = n;
    } else if (same(key, "Remove")) {
        if (same(v, "none")) r->remove = 0;
        else if (!(r->remove = rank(v))) return 0;
    } else if (same(key, "First")) {
        if (!(r->first = rank(v))) return 0;
    } else if (same(key, "AutoFill")) {
        if (!yesno(v, &n)) return 0;
        r->autofill = n;
    } else
        return 0;
    return 1;
}

/**
 * @brief Apply one key of a pile section.
 * @param s The section.
 * @param key The key.
 * @param v Its value.
 * @return Non-zero if valid.
 */
static int pile_key(struct Section *s, const char *key, const char *v)
{
    static const char *const fans[] = { "None", "Down", "Right", NULL };
    static const char *const builds[] = { "None", "Down", "Up", "UpDown", "Any", NULL };
    static const char *const suits[] = { "Any", "Same", "Alternate", "Different", NULL };
    static const char *const moves[] = { "None", "Top", "Sequence", "Any", "Limited", NULL };
    int n, x, y;
    const char *t = v;

    if (same(key, "Position")) {
        if (!pair(v, &x, &y, 1)) return 0;
        s->p.x2 = x;
        s->p.y2 = y;
    } else if (same(key, "Step")) {
        if (!pair(v, &x, &y, 1)) return 0;
        s->dx2 = x;
        s->dy2 = y;
    } else if (same(key, "Count") || same(key, "Rows") || same(key, "Columns")) {
        if (!number(&t, &n, 0) || *t || n < 1 || n > MAXPILES) return 0;
        if (same(key, "Count")) s->count = n;
        else if (same(key, "Rows")) s->rows = n;
        else s->cols = n;
    } else if (same(key, "Fan")) {
        if ((n = lookup(v, fans)) < 0) return 0;
        s->p.fan = n;
    } else if (same(key, "Show")) {
        if (!number(&t, &n, 0) || *t || n < 0 || n > 52) return 0;
        s->p.show = n;
    } else if (same(key, "Stack")) {
        if (!number(&t, &n, 0) || *t || n < 0 || n > 52) return 0;
        s->p.stack = n;
    } else if (same(key, "Build")) {
        if ((n = lookup(v, builds)) < 0) return 0;
        s->p.build = n;
    } else if (same(key, "Suit")) {
        if ((n = lookup(v, suits)) < 0) return 0;
        s->p.suit = n;
    } else if (same(key, "MoveSuit")) {
        if ((n = lookup(v, suits)) < 0) return 0;
        s->p.movesuit = n;
    } else if (same(key, "Move")) {
        if ((n = lookup(v, moves)) < 0) return 0;
        s->p.move = n;
    } else if (same(key, "Base")) {
        if (same(v, "Any")) s->p.base = BASE_ANY;
        else if (same(v, "None")) s->p.base = BASE_NONE;
        else if (same(v, "First")) s->p.base = BASE_FIRST;
        else if (!(s->p.base = rank(v))) return 0;
    } else if (same(key, "Max")) {
        if (!number(&t, &n, 0) || *t || n < 0 || n > 255) return 0;
        s->p.max = n;
    } else if (same(key, "AutoFlip")) {
        if (!yesno(v, &n)) return 0;
        s->p.autoflip = n;
    } else if (same(key, "Draw")) {
        if (!number(&t, &n, 0) || *t || n < 1 || n > 52) return 0;
        s->p.draw = n;
    } else if (same(key, "Redeals")) {
        if (same(v, "unlimited")) s->p.redeals = REDEALS_UNLIMITED;
        else if (!number(&t, &n, 0) || *t || n < 0 || n > 100) return 0;
        else s->p.redeals = n;
    } else if (same(key, "DealToEmpty")) {
        if (!yesno(v, &n)) return 0;
        s->p.dealempty = n;
    } else if (same(key, "Wrap")) {
        if (!yesno(v, &n)) return 0;
        s->p.wrap = n;
    } else if (same(key, "DealTo")) {
        if (same(v, "Auto")) s->p.dealto = DEALTO_AUTO;
        else if (same(v, "Foundation")) s->p.dealto = DEALTO_FOUNDATION;
        else return 0;
    } else if (same(key, "Start") || same(key, "Bottom")) {
        if (same(v, "none")) n = 0;
        else if (!(n = rank(v))) return 0;
        if (same(key, "Start")) s->p.start = n;
        else s->p.bottom = n;
    } else if (same(key, "Runs")) {
        if (!yesno(v, &n)) return 0;
        s->p.runs = n;
    } else if (same(key, "DealMax")) {
        if (!number(&t, &n, 0) || *t || n < 0 || n > 255) return 0;
        s->deal_max = n;
    } else if (same(key, "Deal")) {
        s->p.deal_down = s->p.deal_up = s->p.deal_rest = 0;
        return deal(v, s);
    } else
        return 0;
    return 1;
}

/**
 * @brief A pile type of a score key, or "*" for all.
 * @param s The name.
 * @param len Its length.
 * @return The #PileType, NPILETYPES for "*", or -1.
 */
static int score_type(const char *s, int len)
{
    char name[16];
    if (len <= 0 || len >= (int)sizeof(name)) return -1;
    memcpy(name, s, len);
    name[len] = 0;
    if (!strcmp(name, "*")) return NPILETYPES;
    return lookup(name, type_names);
}

/**
 * @brief Apply one key of the [Score] section.
 * @param r The variant.
 * @param key The key.
 * @param v Its value.
 * @return Non-zero if valid.
 */
static int score_key(struct Rules *r, const char *key, const char *v)
{
    struct ScoreRule *sc = &r->score;
    const char *t = v, *gt;
    int n, a, b, i, j;

    if (same(key, "Enabled")) {
        if (!yesno(v, &n)) return 0;
        sc->on = n;
        return 1;
    }
    if (same(key, "Min") && same(v, "none")) {
        sc->hasmin = 0;
        return 1;
    }
    if (!number(&t, &n, 0) || *t || n < -9999 || n > 9999) return 0;
    if (same(key, "Start")) sc->start = n;
    else if (same(key, "Flip")) sc->flip = n;
    else if (same(key, "Redeal")) sc->redeal = n;
    else if (same(key, "Undo")) sc->undo = n;
    else if (same(key, "Win")) sc->win = n;
    else if (same(key, "Min")) sc->min = n, sc->hasmin = 1;
    else if ((gt = strchr(key, '>'))) {
        if ((a = score_type(key, gt - key)) < 0 || (b = score_type(gt + 1, strlen(gt + 1))) < 0) return 0;
        for (i = 0; i < NPILETYPES; i++)
            for (j = 0; j < NPILETYPES; j++)
                if ((a == NPILETYPES || a == i) && (b == NPILETYPES || b == j)) sc->move[i][j] = n;
    } else
        return 0;
    return 1;
}

/**
 * @brief Check the variant after parsing.
 * @param r The variant.
 * @return Non-zero if it can be played.
 */
static int check(struct Rules *r)
{
    int i, found = 0;
    if (!r->npiles) return 0;
    for (i = 0; i < r->npiles; i++)
        if (r->piles[i].type == PT_GAP) found = 1;
    if (r->engine == ENG_GAPS && !found) return 0;
    if (!r->name[0]) strcpy(r->name, "Solitaire");
    return 1;
}

/** A Set line of an option, kept between the two passes. */
struct SetLine {
    signed char opt;        /**< the option */
    signed char choice;     /**< the choice it belongs to */
    signed char type;       /**< #PileType, -1 for [Game], -2 for [Score] */
    int line;               /**< line in the file, for errors */
    char key[24];           /**< the key */
    char value[48];         /**< its value */
};

/**
 * @brief Read the next line, without comments and surrounding blanks.
 * @param text The file.
 * @param len Its length.
 * @param[in,out] pos Where the line starts; set to the next line.
 * @param buf Buffer of 128 bytes.
 * @return The line in buf (empty if there is nothing on it).
 */
static char *read_line(const char *text, long len, long *pos, char *buf)
{
    int k = 0;
    char *e, *key;
    while (*pos < len && text[*pos] != '\n') {
        if (k < 127 && text[*pos] != '\r') buf[k++] = text[*pos];
        (*pos)++;
    }
    (*pos)++;
    buf[k] = 0;
    for (e = buf; *e && *e != ';' && *e != '#'; e++) ;
    *e = 0;
    while (e > buf && (e[-1] == ' ' || e[-1] == '\t')) *--e = 0;
    for (key = buf; *key == ' ' || *key == '\t'; key++) ;
    return key;
}

/**
 * @brief Split "Key = Value" in place.
 * @param key The line; cut after the key.
 * @param[out] v The value.
 * @return Non-zero if there was a "=".
 */
static int split(char *key, char **v)
{
    char *e;
    if (!(*v = strchr(key, '='))) return 0;
    for (e = *v; e > key && (e[-1] == ' ' || e[-1] == '\t'); e--) ;
    *e = 0;
    for ((*v)++; **v == ' ' || **v == '\t'; (*v)++) ;
    return 1;
}

/**
 * @brief Read a section header "[Name]" in place.
 * @param line The line, starting with "[".
 * @return The name, or NULL if the header is malformed.
 */
static char *section_name(char *line)
{
    char *e = strchr(line, ']');
    if (!e || e[1]) return NULL;
    *e = 0;
    return line + 1;
}

/**
 * @brief Copy a display name with the size limit of the name fields.
 * @param dst Target of 32 bytes.
 * @param src Source.
 */
static void copy_name(char *dst, const char *src)
{
    strncpy(dst, src, 31);
    dst[31] = 0;
}

/**
 * @brief Read a Set line ("Type.Key = Value") and check it on defaults.
 * @param v The value of the Set key.
 * @param[out] set The line, without opt, choice and line.
 * @return Non-zero if valid.
 */
static int parse_set(const char *v, struct SetLine *set)
{
    static struct Rules scratch;
    struct Section s;
    char buf[128], *dot, *val;
    int n;

    strncpy(buf, v, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = 0;
    if (!(dot = strchr(buf, '.')) || !split(dot + 1, &val)) return 0;
    *dot = 0;
    if (strlen(dot + 1) >= sizeof(set->key) || strlen(val) >= sizeof(set->value)) return 0;
    if (same(buf, "Game")) {
        set->type = -1;
        memset(&scratch, 0, sizeof(scratch));
        if (!game_key(&scratch, dot + 1, val)) return 0;
    } else if (same(buf, "Score")) {
        set->type = -2;
        memset(&scratch, 0, sizeof(scratch));
        if (!score_key(&scratch, dot + 1, val)) return 0;
    } else {
        if ((n = lookup(buf, type_names)) < 0) return 0;
        set->type = n;
        section_default(&s, n);
        if (!pile_key(&s, dot + 1, val)) return 0;
    }
    strcpy(set->key, dot + 1);
    strcpy(set->value, val);
    return 1;
}

/**
 * @brief First pass: read the [Option] sections.
 * @param text The file.
 * @param len Its length.
 * @param r The variant (options are filled in).
 * @param lang The user's language or NULL.
 * @param[out] sets The Set lines of all choices.
 * @param[out] nsets Their number.
 * @param[out] errline Line of an error.
 * @return Non-zero on success.
 */
static int read_options(const char *text, long len, struct Rules *r, const char *lang,
                        struct SetLine *sets, int *nsets, int *errline)
{
    struct OptionRule *o = NULL;
    long pos = 0;
    int line = 0, localname = 0;
    char buf[128];

    *nsets = 0;
    while (pos < len) {
        char *key = read_line(text, len, &pos, buf), *v;
        line++;
        if (!*key) continue;
        if (*key == '[') {
            if (o && (!o->name[0] || !o->nchoices)) goto fail;
            o = NULL;
            if (!(key = section_name(key))) goto fail;
            if (!same(key, "Option")) continue;
            if (r->noptions == MAXOPTIONS) goto fail;
            o = &r->options[r->noptions++];
            localname = 0;
            continue;
        }
        if (!o) continue;
        if (!split(key, &v)) goto fail;
        if (same(key, "Name")) {
            if (!localname) copy_name(o->name, v);
        } else if (!strncmp(key, "Name.", 5) && key[5]) {
            if (lang && same(key + 5, lang)) copy_name(o->name, v), localname = 1;
        } else if (same(key, "Choice")) {
            if (o->nchoices == MAXCHOICES) goto fail;
            copy_name(o->choices[o->nchoices++], v);
        } else if (!strncmp(key, "Choice.", 7) && key[7]) {
            if (!o->nchoices) goto fail;
            if (lang && same(key + 7, lang)) copy_name(o->choices[o->nchoices - 1], v);
        } else if (same(key, "Set")) {
            struct SetLine *set = &sets[*nsets];
            if (!o->nchoices || *nsets == MAXSETS || !parse_set(v, set)) goto fail;
            set->opt = r->noptions - 1;
            set->choice = o->nchoices - 1;
            set->line = line;
            (*nsets)++;
        } else
            goto fail;
    }
    if (o && (!o->name[0] || !o->nchoices)) goto fail;
    return 1;
fail:
    *errline = line ? line : 1;
    return 0;
}

/**
 * @brief Apply the Set lines of the choices taken to a pile section.
 * @param r The variant (choices set).
 * @param s The section.
 * @param sets The Set lines.
 * @param nsets Their number.
 * @param[out] errline Line of an error.
 * @return Non-zero on success.
 */
static int apply_sets(const struct Rules *r, struct Section *s, const struct SetLine *sets, int nsets,
                      int *errline)
{
    int i;
    for (i = 0; i < nsets; i++)
        if (sets[i].type == s->p.type && r->options[sets[i].opt].choice == sets[i].choice &&
            !pile_key(s, sets[i].key, sets[i].value)) {
            *errline = sets[i].line;
            return 0;
        }
    return 1;
}

int rules_parse(const char *text, long len, struct Rules *r, int *errline, const char *lang,
                const unsigned char *choice)
{
    static struct SetLine sets[MAXSETS];
    struct Section s;
    int insection = 0, ingame = 0, inscore = 0, line = 0, localname = 0, nsets, i;
    long pos = 0;
    char buf[128];

    memset(r, 0, sizeof(*r));
    r->decks = 1;
    r->suits = 4;
    r->sum = 13;
    r->first = 2;
    r->win = WIN_FOUNDATIONS;
    *errline = 0;

    if (!read_options(text, len, r, lang, sets, &nsets, errline)) return 0;
    for (i = 0; i < r->noptions; i++)
        r->options[i].choice = choice && choice[i] < r->options[i].nchoices ? choice[i] : 0;

    while (pos < len) {
        int n;
        char *key = read_line(text, len, &pos, buf), *v;

        line++;
        if (!*key) continue;
        if (*key == '[') {
            if (!(key = section_name(key))) goto fail;
            if (insection && (!apply_sets(r, &s, sets, nsets, errline) || !section_store(r, &s))) goto fail2;
            insection = ingame = inscore = 0;
            if (same(key, "Game")) {
                ingame = 1;
                continue;
            }
            if (same(key, "Score")) {
                inscore = 1;
                r->score.on = 1;
                continue;
            }
            if (same(key, "Option")) continue;  /* read in the first pass */
            if ((n = lookup(key, type_names)) < 0) goto fail;
            section_default(&s, n);
            insection = 1;
            continue;
        }
        if (!ingame && !insection && !inscore) continue;  /* an option */
        if (!split(key, &v)) goto fail;
        if (inscore) {
            if (!score_key(r, key, v)) goto fail;
            continue;
        }
        if (ingame && !strncmp(key, "Name.", 5) && key[5]) {
            /* name in a language: wins over "Name" if it is the user's */
            if (lang && same(key + 5, lang)) {
                strncpy(r->name, v, sizeof(r->name) - 1);
                localname = 1;
            }
        } else if (ingame && localname && same(key, "Name")) {
            ;
        } else if (ingame) {
            if (!game_key(r, key, v)) goto fail;
        } else if (!pile_key(&s, key, v))
            goto fail;
    }
    if (insection && (!apply_sets(r, &s, sets, nsets, errline) || !section_store(r, &s))) goto fail2;
    /* the [Game] and [Score] keys of the choices last: they win over the file */
    for (i = 0; i < nsets; i++)
        if (sets[i].type < 0 && r->options[sets[i].opt].choice == sets[i].choice &&
            !(sets[i].type == -1 ? game_key(r, sets[i].key, sets[i].value)
                                 : score_key(r, sets[i].key, sets[i].value))) {
            *errline = sets[i].line;
            return 0;
        }
    if (!check(r)) goto fail;
    return 1;

fail:
    *errline = line ? line : 1;
    return 0;
fail2:
    /* apply_sets() set the line of the Set; a full pile list is this line */
    if (!*errline) *errline = line ? line : 1;
    return 0;
}

/**
 * @brief Length of a game's name at the start of a list entry.
 * @param p The entry.
 * @return Characters up to the ":" (or the end of the entry).
 */
static int entry_name_len(const char *p)
{
    int n = 0;
    while (p[n] && p[n] != ':' && p[n] != ';') n++;
    return n;
}

/**
 * @brief Does a list entry belong to a game?
 * @param p The entry.
 * @param game The name.
 * @return Non-zero if so.
 */
static int entry_is(const char *p, const char *game)
{
    char name[64];
    int n = entry_name_len(p);
    if (n >= (int)sizeof(name)) return 0;
    memcpy(name, p, n);
    name[n] = 0;
    return same(name, game);
}

void rules_choices_get(const char *list, const char *game, unsigned char *choice)
{
    const char *p = list;
    int i;
    for (i = 0; i < MAXOPTIONS; i++) choice[i] = 0;
    while (*p) {
        if (entry_is(p, game) && p[entry_name_len(p)] == ':') {
            p += entry_name_len(p) + 1;
            for (i = 0; i < MAXOPTIONS && *p && *p != ';'; i++) {
                int n;
                if (number(&p, &n, 0) && n >= 1 && n <= MAXCHOICES) choice[i] = n - 1;
                while (*p && *p != ',' && *p != ';') p++;
                if (*p == ',') p++;
            }
            return;
        }
        while (*p && *p != ';') p++;
        if (*p == ';') p++;
    }
}

int rules_choices_put(char *list, int size, const char *game, const struct Rules *r)
{
    static char out[1024];
    const char *p = list;
    int n = 0, i, any = 0;

    /* the other entries */
    while (*p) {
        const char *e = p;
        while (*e && *e != ';') e++;
        if (e > p && !entry_is(p, game)) {
            if (n + (e - p) + 2 > (int)sizeof(out)) return 0;
            if (n) out[n++] = ';';
            memcpy(out + n, p, e - p);
            n += e - p;
        }
        p = *e ? e + 1 : e;
    }
    for (i = 0; i < r->noptions; i++)
        if (r->options[i].choice) any = 1;
    if (any) {
        int l = strlen(game);
        if (n + l + 2 + 3 * r->noptions > (int)sizeof(out)) return 0;
        if (n) out[n++] = ';';
        memcpy(out + n, game, l);
        n += l;
        out[n++] = ':';
        for (i = 0; i < r->noptions; i++) {
            if (i) out[n++] = ',';
            out[n++] = '1' + r->options[i].choice;  /* MAXCHOICES < 10 */
        }
    }
    out[n] = 0;
    if (n >= size) return 0;
    strcpy(list, out);
    return 1;
}

void rules_extent(const struct Rules *r, int *w2, int *h2)
{
    int i, w = 0, h = 0;
    for (i = 0; i < r->npiles; i++) {
        if (r->piles[i].x2 + 2 > w) w = r->piles[i].x2 + 2;
        if (r->piles[i].y2 + 2 > h) h = r->piles[i].y2 + 2;
    }
    *w2 = w;
    *h2 = h;
}

/**
 * @brief Add bytes to a 32-bit FNV-1a hash.
 * @param h The hash so far.
 * @param b The bytes.
 * @param n Their number.
 * @return The new hash.
 */
static unsigned long fnv(unsigned long h, const unsigned char *b, int n)
{
    int k;
    for (k = 0; k < n; k++) h = ((h ^ b[k]) * 16777619UL) & 0xffffffffUL;
    return h;
}

unsigned long rules_fingerprint(const struct Rules *r)
{
    unsigned char b[32];
    unsigned long h = 2166136261UL;
    int i, n;

    n = 0;
    b[n++] = r->engine;
    b[n++] = r->win;
    b[n++] = r->decks;
    b[n++] = r->suits;
    b[n++] = r->sum;
    b[n++] = r->remove;
    b[n++] = r->first;
    b[n++] = r->gridcols;
    b[n++] = r->gridrows;
    b[n++] = (unsigned char)r->npiles;
    h = fnv(h, b, n);
    for (i = 0; i < r->npiles; i++) {
        const struct PileRule *p = &r->piles[i];
        n = 0;
        b[n++] = p->type;
        b[n++] = p->build;
        b[n++] = p->suit;
        b[n++] = (unsigned char)p->movesuit;
        b[n++] = p->move;
        b[n++] = p->autoflip;
        b[n++] = (unsigned char)p->base;
        b[n++] = p->wrap;
        b[n++] = p->max;
        b[n++] = p->deal_down;
        b[n++] = p->deal_up;
        b[n++] = p->deal_rest;
        b[n++] = p->draw;
        b[n++] = (unsigned char)p->redeals;
        b[n++] = p->dealempty;
        b[n++] = p->dealto;
        b[n++] = p->start;
        b[n++] = p->bottom;
        b[n++] = p->runs;
        b[n++] = (unsigned char)p->row;
        b[n++] = (unsigned char)p->col;
        b[n++] = (unsigned char)p->cover[0];
        b[n++] = (unsigned char)p->cover[1];
        h = fnv(h, b, n);
    }
    return h;
}
