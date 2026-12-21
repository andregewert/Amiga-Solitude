/**
 * @file main.c
 * @brief Solitude: start, menus, choosing games and card sets, event loop.
 *
 * The games are the rule files in PROGDIR:Rules (menu "Game"), the card
 * sets the pictures in PROGDIR:Cards (menu "Cards"). Without the tool
 * type CARDS the set is chosen by the screen (default_cards()): LoRes
 * for pixels of half height (640x256), Classic from 1024x768 (or the
 * next smaller set if the game does not fit), HiRes otherwise; on
 * screens with 8 colours or fewer LoRes4 or HiRes4 first. The
 * table pictures are the files in PROGDIR:Backdrops (submenu "Table
 * picture" of "Project"); without the tool type BACKDROP the table has
 * its colour.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosasl.h>
#include <intuition/intuition.h>
#include <libraries/gadtools.h>
#include <graphics/displayinfo.h>
#include <workbench/startup.h>
#include <workbench/workbench.h>

#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/gadtools.h>
#include <proto/icon.h>
#include <proto/wb.h>
#include <proto/datatypes.h>
#include <proto/utility.h>
#include <proto/asl.h>
#include <libraries/asl.h>

#include <string.h>

#include "solitude.h"
#include "settings.h"
#include "rules.h"
#include "game.h"
#include "cardset.h"
#include "backdrop.h"
#include "view.h"
#include "colorwin.h"
#include "numberwin.h"
#include "stats.h"
#include "scorefile.h"
#include "scorewin.h"
#include "solvable.h"
#include "help.h"
#include "sound.h"

/** Stack of the program (the Workbench may give only 4 KB). */
unsigned long __stack = 32768;

/** Workbench start message (libnix), NULL from the Shell. */
extern struct WBStartup *_WBenchMsg;

/** @name Libraries opened here (initialised: no auto-open) */
/** @{ */
struct Library *DataTypesBase = NULL;   /**< datatypes.library */
struct Library *GadToolsBase = NULL;    /**< gadtools.library (menus) */
struct Library *IconBase = NULL;        /**< icon.library (tool types) */
struct Library *AslBase = NULL;         /**< asl.library (file requester), optional */
struct Library *WorkbenchBase = NULL;   /**< workbench.library (AppIcon), opened by iconify() */
/** @} */

/** Most games and card sets in the menus. */
#define MAXENTRIES 32

/** A file offered in a menu. */
struct Entry {
    char name[NAMELEN];     /**< file name without extension (tool types GAME, CARDS) */
    char file[NAMELEN];     /**< file name */
    char title[NAMELEN];    /**< shown in the menu: a game's name, else as name */
};

/** Raw key code of the Help key (key down). */
#define RAWKEY_HELP 0x5F

/** Menu commands (user data of the menu items). */
enum {
    CMD_NEW = 1, CMD_RESTART, CMD_UNDO, CMD_SAVE, CMD_ABOUT, CMD_QUIT,
    CMD_TABLECOLOUR, CMD_LOADCARDS, CMD_HINT, CMD_SELCOLOUR, CMD_AUTOPLAY, CMD_STATS, CMD_ANIMATION,
    CMD_NUMBER, CMD_REDO, CMD_ANIMMOVES, CMD_HELP, CMD_ICONIFY, CMD_SOUND, CMD_LOADBACKDROP, CMD_SOLVABLE,
    CMD_SCORES,
    CMD_GAME = 0x100,       /**< + index of the game */
    CMD_CARDS = 0x200,      /**< + index of the card set */
    CMD_OPTION = 0x300,     /**< + 16 * option + choice */
    CMD_BACK = 0x400,       /**< + index of the card back */
    CMD_BACKDROP = 0x500    /**< 0: no table picture, 1 + index of the picture */
};

/** Numbers of the menus. */
enum { MENU_PROJECT, MENU_GAME, MENU_OPTIONS, MENU_CARDS };

/** @name Program state */
/** @{ */
/** Version string for the Version command and installers. */
static const char verstag[] __attribute__((used)) = "$VER: " APPNAME " " VERSION_TEXT;

static struct Settings set;                 /**< the settings */
static char iconname[NAMELEN + 16];         /**< program icon, "PROGDIR:<name>" */
static struct Entry games[MAXENTRIES];      /**< the rule files */
static int ngames;                          /**< their number */
static struct Entry sets[MAXENTRIES];       /**< the card sets */
static int nsets;                           /**< their number */
static int curgame = -1;                    /**< index of the game played */
static int curset = -1;                     /**< index of the card set in use */
static struct Rules rules;                  /**< rules of the game played */
static struct Game game;                    /**< the game */
static struct CardSet cards;                /**< the card set */
static struct GameView view;                    /**< the window */
static struct Screen *screen;               /**< the public screen */
static APTR visual;                         /**< gadtools visual info */
static struct Menu *menu;                   /**< the menu strip */
static BOOL menu_rebuilt;                   /**< set by rebuild_menu(): old items are gone */
static char status[96];                     /**< right text of the status bar */
static char cardpath[PATHLEN];              /**< file of the card set in use */
static struct Entry backdrops[MAXENTRIES];  /**< the table pictures in PROGDIR:Backdrops */
static int nbackdrops;                      /**< their number */
static int curbackdrop = -1;                /**< index of the table picture in use, -1: none or another file */
static struct Backdrop backdrop;            /**< the table picture, if one is used */
static char backdroppath[PATHLEN];          /**< its file, empty: none */

/*
 * The play clock runs from the first move until the game is won. It is
 * advanced by IDCMP_INTUITICKS, which only the active window gets, and a
 * gap of more than a second between two ticks counts as a pause: so the
 * clock stands still while the window is inactive, a requester or the
 * colour window is open or a menu is shown, with no further bookkeeping.
 */
static ULONG clock_secs;                    /**< time played, seconds */
static ULONG clock_micros;                  /**< and microseconds */
static ULONG clock_last_s;                  /**< time of the last tick, seconds */
static ULONG clock_last_us;                 /**< and microseconds */
static BOOL clock_running;                  /**< the clock runs */
static BOOL game_counted;                   /**< the current game is in the statistics */
static BOOL nomoves;                        /**< no useful move left (game_hint()), set by game_changed() */
static BOOL iconify_wanted;                 /**< iconify gadget or menu: run() calls iconify() */
/** @} */

/**
 * @brief Show a requester with one OK button.
 * @param id MSG_... of the text (%s and %ld from args).
 * @param a1 First argument.
 * @param a2 Second argument.
 */
static void message(LONG id, ULONG a1, ULONG a2)
{
    struct EasyStruct es = { sizeof(struct EasyStruct), 0, (UBYTE *)APPNAME, NULL, NULL };
    es.es_TextFormat = (UBYTE *)S(id);
    es.es_GadgetFormat = (UBYTE *)S(MSG_OK);
    EasyRequest(view.win, &es, NULL, a1, a2);
}

/**
 * @brief Sort entries by title (insertion sort, few entries).
 * @param e The entries.
 * @param n Their number.
 */
static void sort_entries(struct Entry *e, int n)
{
    int i, j;
    for (i = 1; i < n; i++) {
        struct Entry t = e[i];
        for (j = i; j > 0 && Stricmp((STRPTR)e[j - 1].title, (STRPTR)t.title) > 0; j--) e[j] = e[j - 1];
        e[j] = t;
    }
}

/**
 * @brief Collect the files of a pattern.
 * @param pattern Pattern with path, e.g. "PROGDIR:Rules/#?.rules".
 * @param[out] e The entries.
 * @return Their number.
 */
static int scan(CONST_STRPTR pattern, struct Entry *e)
{
    struct AnchorPath *ap;
    int n = 0;
    LONG err;

    if (!(ap = AllocVec(sizeof(struct AnchorPath), MEMF_CLEAR))) return 0;
    for (err = MatchFirst((STRPTR)pattern, ap); !err && n < MAXENTRIES; err = MatchNext(ap)) {
        char *dot;
        if (ap->ap_Info.fib_DirEntryType > 0) continue;
        strncpy(e[n].file, (char *)ap->ap_Info.fib_FileName, NAMELEN - 1);
        e[n].file[NAMELEN - 1] = 0;
        strcpy(e[n].name, e[n].file);
        if ((dot = strrchr(e[n].name, '.'))) *dot = 0;
        strcpy(e[n].title, e[n].name);
        n++;
    }
    MatchEnd(ap);
    FreeVec(ap);
    return n;
}

/**
 * @brief Index of an entry by name.
 * @param e The entries.
 * @param n Their number.
 * @param name The name.
 * @return The index or -1.
 */
static int find_entry(const struct Entry *e, int n, const char *name)
{
    int i;
    for (i = 0; i < n; i++)
        if (!Stricmp((STRPTR)e[i].name, (STRPTR)name)) return i;
    return -1;
}

/**
 * @brief Read and parse a rule file.
 * @param index The game.
 * @param[out] r The rules.
 * @param quiet No requester on errors.
 * @param choice The choices of its options, or NULL for those of the
 *        settings (tool types OPTIONS.\<game\>).
 * @return TRUE on success; FALSE after a requester (unless quiet).
 */
static BOOL load_rules(int index, struct Rules *r, BOOL quiet, const unsigned char *choice)
{
    unsigned char saved[MAXOPTIONS];
    char path[NAMELEN + 24];
    BPTR fh;
    LONG len;
    char *buf;
    int errline;
    BOOL ok = FALSE;

    strcpy(path, "PROGDIR:Rules/");
    strcat(path, games[index].file);
    if (!(fh = Open((STRPTR)path, MODE_OLDFILE))) {
        if (!quiet) message(MSG_ERR_RULES, (ULONG)games[index].name, 0);
        return FALSE;
    }
    Seek(fh, 0, OFFSET_END);
    len = Seek(fh, 0, OFFSET_BEGINNING);
    if (len >= 0 && (buf = AllocVec(len + 1, MEMF_ANY))) {
        if (Read(fh, buf, len) == len) {
            if (!choice) {
                rules_choices_get(set.options, games[index].name, saved);
                choice = saved;
            }
            if (rules_parse(buf, len, r, &errline, locale_language(), choice)) ok = TRUE;
            else if (!quiet) message(MSG_ERR_RULESLINE, errline, (ULONG)games[index].name);
        } else if (!quiet)
            message(MSG_ERR_RULES, (ULONG)games[index].name, 0);
        FreeVec(buf);
    }
    Close(fh);
    return ok;
}

/**
 * @brief Path of a card set in PROGDIR:Cards.
 * @param index The card set.
 * @param[out] path The path (PATHLEN bytes).
 */
static void cards_path(int index, char *path)
{
    strcpy(path, "PROGDIR:Cards/");
    AddPart((STRPTR)path, (STRPTR)sets[index].file, PATHLEN);
}

/* builds the menu again, see below */
static void rebuild_menu(void);

/**
 * @brief Load a card set file.
 * @param path The file.
 * @param[out] cs The card set.
 * @return TRUE on success; FALSE after a requester.
 */
static BOOL load_cards(const char *path, struct CardSet *cs)
{
    if (cardset_load(cs, (CONST_STRPTR)path, screen)) return TRUE;
    message(MSG_ERR_CARDS, (ULONG)FilePart((STRPTR)path), 0);
    return FALSE;
}

/**
 * @brief The card sets to try when none is set, best first.
 *
 * Pixels of half height: LoRes, then HiRes. Otherwise Classic and Large
 * from 1024 x 768 (start() takes the next one when the game does not fit
 * with Classic), then HiRes. On screens with 8 colours or fewer the
 * four-colour sets come first (LoRes4 or HiRes4, in the Workbench
 * colours), Classic and Large are left out. Missing sets are left out;
 * if none is there, the first set of the menu.
 *
 * @param[out] idx Indices of the card sets (room for 4).
 * @return Their number, at least 1.
 */
static int default_cards(int *idx)
{
    static const char *const lores[] = { "LoRes", "HiRes", NULL };
    static const char *const other[] = { "Classic", "Large", "HiRes", NULL };
    static const char *const lores4[] = { "LoRes4", "LoRes", "HiRes4", "HiRes", NULL };
    static const char *const other4[] = { "HiRes4", "HiRes", NULL };
    const char *const *names = other;
    struct DisplayInfo di;
    ULONG mode = GetVPModeID(&screen->ViewPort);
    BOOL half, few = GetBitMapAttr(screen->RastPort.BitMap, BMA_DEPTH) <= 3;
    int k, i, n = 0;

    half = mode != (ULONG)INVALID_ID && GetDisplayInfoData(NULL, (UBYTE *)&di, sizeof(di), DTAG_DISP, mode) &&
           di.Resolution.x && di.Resolution.y > di.Resolution.x * 3 / 2;
    if (few) names = half ? lores4 : other4;
    else if (half) names = lores;
    for (k = 0; names[k]; k++) {
        if (names == other && k < 2 && (screen->Width < 1024 || screen->Height < 768)) continue;
        if ((i = find_entry(sets, nsets, names[k])) >= 0) idx[n++] = i;
    }
    if (!n) idx[n++] = 0;
    return n;
}

/** Highest game number; the number of a deal is its seed. */
#define MAXNUMBER 999999UL

/**
 * @brief Game number for a new deal.
 *
 * With "Solvable games only" the next number of the list of winnable
 * numbers for the current game and options (solvable_next()), if there
 * is one; else a random number from the clock.
 *
 * @return The number, 1 to #MAXNUMBER.
 */
static ULONG new_seed(void)
{
    ULONG secs, micros, n;
    if (set.solvable && solvable_select((CONST_STRPTR)games[curgame].name, &rules) && (n = solvable_next()))
        return n;
    CurrentTime(&secs, &micros);
    return (secs ^ (micros << 12) ^ (micros >> 4)) % MAXNUMBER + 1;
}

/**
 * @brief Stop the clock and set it to zero (a new deal).
 */
static void clock_reset(void)
{
    clock_secs = clock_micros = 0;
    clock_running = FALSE;
}

/**
 * @brief Advance the running clock to now.
 *
 * Gaps of more than a second since the last call are not counted (see
 * the comment at clock_secs).
 *
 * @return TRUE if the whole seconds changed.
 */
static BOOL clock_update(void)
{
    ULONG s, us, old = clock_secs;
    if (!clock_running) return FALSE;
    CurrentTime(&s, &us);
    if (s > clock_last_s + 1 || s < clock_last_s ||
        (s == clock_last_s + 1 && us >= clock_last_us) || (s == clock_last_s && us < clock_last_us)) {
        /* a pause, or the system time was set */
    } else {
        clock_micros += s > clock_last_s ? us + 1000000 - clock_last_us : us - clock_last_us;
        if (clock_micros >= 1000000) {
            clock_micros -= 1000000;
            clock_secs++;
        }
    }
    clock_last_s = s;
    clock_last_us = us;
    return clock_secs != old;
}

/**
 * @brief Start the clock, if it does not run yet.
 */
static void clock_start(void)
{
    if (clock_running) return;
    CurrentTime(&clock_last_s, &clock_last_us);
    clock_running = TRUE;
}

/**
 * @brief Write a time as m:ss, or h:mm:ss from an hour on.
 * @param t The time, seconds.
 * @param[out] out The text, at least 12 bytes.
 */
static void time_text(ULONG t, char *out)
{
    ULONG part[3];
    int i, n = 0;
    part[0] = t / 3600;
    part[1] = t / 60 % 60;
    part[2] = t % 60;
    for (i = part[0] ? 0 : 1; i < 3; i++) {
        ULONG v = part[i];
        if (n) out[n++] = ':';
        if (n || v >= 10) {
            if (v >= 100) v %= 100;  /* more than 99 hours: never mind */
            out[n++] = '0' + v / 10;
        }
        out[n++] = '0' + v % 10;
    }
    out[n] = 0;
}

/**
 * @brief Write the time played, see time_text().
 * @param[out] out The text, at least 12 bytes.
 */
static void clock_text(char *out)
{
    time_text(clock_secs, out);
}

/**
 * @brief Key of the current game and its choices in the statistics,
 *        "Klondike:2,1,1,1" (file name of the rules, choices from 1).
 * @param[out] key The key, STATKEYLEN bytes.
 */
static void stat_key(char *key)
{
    int i, n;
    strncpy(key, games[curgame].name, STATKEYLEN - 2 * MAXOPTIONS - 2);
    key[STATKEYLEN - 2 * MAXOPTIONS - 2] = 0;
    n = strlen(key);
    for (i = 0; i < rules.noptions; i++) {
        key[n++] = i ? ',' : ':';
        key[n++] = '1' + rules.options[i].choice;
    }
    key[n] = 0;
}

/**
 * @brief Count the current game as given up if it was played and not
 *        counted yet; call before it is replaced (new deal, other game
 *        or choice, quit), while the rules are still the old ones.
 */
static void finish_game(void)
{
    char key[STATKEYLEN];
    if (game_counted || game.moves == 0 || game_won(&game)) return;
    stat_key(key);
    stats_record(key, FALSE, clock_secs, rules.score.on, game.score);
    game_counted = TRUE;
}

/**
 * @brief Append a part to the right text of the status bar, after four
 *        blanks.
 * @param part The text.
 */
static void status_add(const char *part)
{
    int n = strlen(status);
    if (n + 4 + (int)strlen(part) >= (int)sizeof(status)) return;
    strcpy(status + n, "    ");
    strcpy(status + n + 4, part);
}

/**
 * @brief Show the game, the moves, the redeals left, the points and the time played
 *        in the status bar.
 */
static void update_status(void)
{
    LONG arg;
    char time[12], part[40], title[64];
    LONG args[2];
    int i, limited = 0;
    for (i = 0; i < rules.npiles; i++)
        if (rules.piles[i].type == PT_STOCK && rules.piles[i].redeals != REDEALS_UNLIMITED) limited = 1;
    arg = game.moves;
    str_format(status, sizeof(status), S(MSG_STATUS), &arg);
    if (limited) {
        arg = game_redeals_left(&game);
        str_format(part, sizeof(part), S(MSG_STATUS_REDEALS), &arg);
        status_add(part);
    }
    if (rules.score.on) {
        arg = game.score;
        str_format(part, sizeof(part), S(MSG_STATUS_POINTS), &arg);
        status_add(part);
    }
    clock_text(time);
    arg = (LONG)time;
    str_format(part, sizeof(part), S(MSG_STATUS_TIME), &arg);
    status_add(part);
    if (nomoves) status_add(S(MSG_STATUS_NOMOVES));
    args[0] = (LONG)rules.name;
    args[1] = (LONG)game.seed;
    str_format(title, sizeof(title), S(MSG_STATUS_GAME), args);
    view_status(&view, title, status);
}

/**
 * @brief After any change of the game: look for moves, then the status bar.
 *
 * game_hint() runs here and not in update_status(), which the clock
 * calls every second.
 */
static void game_changed(void)
{
    struct Hint h;
    nomoves = !game_won(&game) && game_hint(&game, &h) == HINT_NONE && !game_cell_move(&game, &h);
    update_status();
}

/**
 * @brief Take back the last move and show it.
 */
static void undo(void)
{
    BOOL ok;
    view_begin_change(&view);
    ok = game_undo(&game);
    if (ok) {
        view_reset(&view);
        game_changed();
    }
    view_end_change(&view, ok);     /* draws the new state */
    if (ok) sound_play(SND_PLACE);
}

/**
 * @brief Show a useful move, or flash the screen if there is none.
 */
static void hint(void)
{
    struct Hint h;
    switch (game_hint(&game, &h)) {
    case HINT_MOVE:
        view_hint(&view, h.src, h.index, h.dst);
        break;
    case HINT_CLICK:
        view_hint(&view, h.src, -1, -1);
        break;
    default:
        if (game_cell_move(&game, &h)) view_hint(&view, h.src, h.index, h.dst);
        else DisplayBeep(screen);
    }
}

/**
 * @brief Set the check mark of a menu item and clear the others.
 * @param menunum Number of the menu.
 * @param count Items in it.
 * @param checked The item to check.
 */
static void check_item(int menunum, int count, int checked)
{
    int i;
    if (!menu) return;
    if (view.win) ClearMenuStrip(view.win);
    for (i = 0; i < count; i++) {
        struct MenuItem *it = ItemAddress(menu, FULLMENUNUM(menunum, i, NOSUB));
        if (!it) continue;
        if (i == checked) it->Flags |= CHECKED;
        else it->Flags &= ~CHECKED;
    }
    if (view.win) ResetMenuStrip(view.win, menu);
}

/** Fill the next entry nm[k] of make_menu(). */
#define ITEM(t, l, key, fl, mx, ud) \
    (nm[k].nm_Type = (t), nm[k].nm_Label = (STRPTR)(l), nm[k].nm_CommKey = (STRPTR)(key), \
     nm[k].nm_Flags = (fl), nm[k].nm_MutualExclude = (mx), nm[k].nm_UserData = (APTR)(ULONG)(ud), k++)

/**
 * @brief Build the menu strip (with the current game and card set checked).
 * @return TRUE on success.
 */
static BOOL make_menu(void)
{
    static char backname[CS_MAXBACKS][2];
    static struct NewMenu nm[37 + CS_MAXBACKS + 3 * MAXENTRIES + MAXOPTIONS * (1 + MAXCHOICES)];
    int k = 0, i, j;

    ITEM(NM_TITLE, S(MSG_MENU_PROJECT), NULL, 0, 0, 0);
    ITEM(NM_ITEM, S(MSG_MENU_NEW), "N", 0, 0, CMD_NEW);
    ITEM(NM_ITEM, S(MSG_MENU_RESTART), "R", 0, 0, CMD_RESTART);
    ITEM(NM_ITEM, S(MSG_MENU_NUMBER), "G", 0, 0, CMD_NUMBER);
    ITEM(NM_ITEM, S(MSG_MENU_UNDO), "Z", 0, 0, CMD_UNDO);
    ITEM(NM_ITEM, S(MSG_MENU_REDO), "Y", 0, 0, CMD_REDO);
    ITEM(NM_ITEM, S(MSG_MENU_HINT), "H", 0, 0, CMD_HINT);
    ITEM(NM_ITEM, S(MSG_MENU_AUTOPLAY), NULL, CHECKIT | MENUTOGGLE | (set.autoplay ? CHECKED : 0), 0, CMD_AUTOPLAY);
    ITEM(NM_ITEM, S(MSG_MENU_ANIMMOVES), NULL, CHECKIT | MENUTOGGLE | (set.animmoves ? CHECKED : 0), 0, CMD_ANIMMOVES);
    ITEM(NM_ITEM, S(MSG_MENU_ANIMATION), NULL, CHECKIT | MENUTOGGLE | (set.animate ? CHECKED : 0), 0, CMD_ANIMATION);
    ITEM(NM_ITEM, S(MSG_MENU_SOUND), NULL, CHECKIT | MENUTOGGLE | (set.sound ? CHECKED : 0), 0, CMD_SOUND);
    ITEM(NM_ITEM, S(MSG_MENU_STATS), NULL, 0, 0, CMD_STATS);
    ITEM(NM_ITEM, S(MSG_MENU_SCORES), "B", 0, 0, CMD_SCORES);
    ITEM(NM_ITEM, NM_BARLABEL, NULL, 0, 0, 0);
    ITEM(NM_ITEM, S(MSG_MENU_TABLECOLOUR), "T", 0, 0, CMD_TABLECOLOUR);
    ITEM(NM_ITEM, S(MSG_MENU_BACKDROP), NULL, 0, 0, 0);
    ITEM(NM_SUB, S(MSG_MENU_NOBACKDROP), NULL, CHECKIT | (!backdroppath[0] ? CHECKED : 0), ~1UL, CMD_BACKDROP);
    for (i = 0; i < nbackdrops; i++)
        ITEM(NM_SUB, backdrops[i].title, NULL, CHECKIT | (i == curbackdrop ? CHECKED : 0), ~(2UL << i),
             CMD_BACKDROP + 1 + i);
    ITEM(NM_SUB, NM_BARLABEL, NULL, 0, 0, 0);
    ITEM(NM_SUB, S(MSG_MENU_LOADBACKDROP), NULL, 0, 0, CMD_LOADBACKDROP);
    ITEM(NM_ITEM, S(MSG_MENU_SELCOLOUR), NULL, 0, 0, CMD_SELCOLOUR);
    ITEM(NM_ITEM, S(MSG_MENU_SAVESETTINGS), "S", 0, 0, CMD_SAVE);
    ITEM(NM_ITEM, NM_BARLABEL, NULL, 0, 0, 0);
    ITEM(NM_ITEM, S(MSG_MENU_ICONIFY), "I", 0, 0, CMD_ICONIFY);
    ITEM(NM_ITEM, S(MSG_MENU_HELP), NULL, 0, 0, CMD_HELP);
    ITEM(NM_ITEM, S(MSG_MENU_ABOUT), "?", 0, 0, CMD_ABOUT);
    ITEM(NM_ITEM, S(MSG_MENU_QUIT), "Q", 0, 0, CMD_QUIT);
    ITEM(NM_TITLE, S(MSG_MENU_GAME), NULL, 0, 0, 0);
    for (i = 0; i < ngames; i++)
        ITEM(NM_ITEM, games[i].title, NULL, CHECKIT | (i == curgame ? CHECKED : 0), ~(1UL << i), CMD_GAME + i);
    ITEM(NM_TITLE, S(MSG_MENU_OPTIONS), NULL, 0, 0, 0);
    /* ghosted when there is no list of winnable numbers for these rules */
    ITEM(NM_ITEM, S(MSG_MENU_SOLVABLE), NULL,
         CHECKIT | MENUTOGGLE | (set.solvable ? CHECKED : 0) |
             (solvable_select((CONST_STRPTR)games[curgame].name, &rules) ? 0 : NM_ITEMDISABLED),
         0, CMD_SOLVABLE);
    ITEM(NM_ITEM, NM_BARLABEL, NULL, 0, 0, 0);
    if (!rules.noptions) ITEM(NM_ITEM, S(MSG_MENU_NOOPTIONS), NULL, NM_ITEMDISABLED, 0, 0);
    for (i = 0; i < rules.noptions; i++) {
        const struct OptionRule *o = &rules.options[i];
        ITEM(NM_ITEM, o->name, NULL, 0, 0, 0);
        for (j = 0; j < o->nchoices; j++)
            ITEM(NM_SUB, o->choices[j], NULL, CHECKIT | (j == o->choice ? CHECKED : 0), ~(1UL << j),
                 CMD_OPTION + 16 * i + j);
    }
    ITEM(NM_TITLE, S(MSG_MENU_CARDS), NULL, 0, 0, 0);
    for (i = 0; i < nsets; i++)
        ITEM(NM_ITEM, sets[i].title, NULL, CHECKIT | (i == curset ? CHECKED : 0), ~(1UL << i), CMD_CARDS + i);
    ITEM(NM_ITEM, NM_BARLABEL, NULL, 0, 0, 0);
    ITEM(NM_ITEM, S(MSG_MENU_BACK), NULL, 0, 0, 0);
    for (i = 0; i < cards.nbacks; i++) {
        backname[i][0] = '1' + i;
        backname[i][1] = 0;
        ITEM(NM_SUB, backname[i], NULL, CHECKIT | (i == (set.back < cards.nbacks ? set.back : 0) ? CHECKED : 0),
             ~(1UL << i), CMD_BACK + i);
    }
    ITEM(NM_ITEM, S(MSG_MENU_LOADCARDS), "L", 0, 0, CMD_LOADCARDS);
    ITEM(NM_END, NULL, NULL, 0, 0, 0);

    if (!(menu = CreateMenus(nm, GTMN_FrontPen, 0, TAG_END))) return FALSE;
    if (!LayoutMenus(menu, visual, GTMN_NewLookMenus, TRUE, TAG_END)) {
        FreeMenus(menu);
        menu = NULL;
        return FALSE;
    }
    return TRUE;
}

/**
 * @brief Build the menu strip again (other options, or to undo a check
 *        mark Intuition has set) and put it on the window.
 *
 * Sets menu_rebuilt: the items of a pending menu selection are gone.
 */
static void rebuild_menu(void)
{
    struct Menu *old = menu;
    if (view.win && old) ClearMenuStrip(view.win);
    if (make_menu()) {
        if (old) FreeMenus(old);
    } else
        menu = old;
    if (view.win && menu) SetMenuStrip(view.win, menu);
    menu_rebuilt = TRUE;
}

/**
 * @brief Start a new deal of the current game.
 * @param seed The seed (the old one to restart).
 */
static void deal(ULONG seed)
{
    finish_game();
    game_deal(&game, &rules, seed);
    game_counted = FALSE;
    clock_reset();
    view_reset(&view);
    game_changed();
    sound_play(SND_SHUFFLE);
    view_redraw(&view);
}

/**
 * @brief Switch to another game.
 * @param index The game.
 */
static void select_game(int index)
{
    static struct Rules r;
    struct Game test;

    if (index == curgame || !load_rules(index, &r, FALSE, NULL)) {
        check_item(MENU_GAME, ngames, curgame);
        return;
    }
    test.r = &r;
    if (!view_fits(&view, &test, &cards)) {
        message(MSG_ERR_TOOSMALL, (ULONG)r.name, (ULONG)FilePart((STRPTR)cardpath));
        check_item(MENU_GAME, ngames, curgame);
        return;
    }
    finish_game();
    rules = r;
    curgame = index;
    strcpy(set.game, games[index].name);
    game_deal(&game, &rules, new_seed());
    game_counted = FALSE;
    clock_reset();
    view_set_game(&view, &game, &cards);
    game_changed();
    sound_play(SND_SHUFFLE);
    rebuild_menu();
}

/**
 * @brief Take another choice of an option of the current game.
 *
 * Asks first if a game is in progress, reads the rules again with the
 * new choice and deals; the choice goes into the settings.
 *
 * @param opt The option.
 * @param ch The choice.
 */
static void select_option(int opt, int ch)
{
    static struct Rules r;
    unsigned char choice[MAXOPTIONS];
    struct Game test;
    int i;

    if (opt >= rules.noptions || ch >= rules.options[opt].nchoices || ch == rules.options[opt].choice) return;
    if (game.moves > 0 && !game_won(&game)) {
        struct EasyStruct es = { sizeof(struct EasyStruct), 0, (UBYTE *)APPNAME, NULL, NULL };
        es.es_TextFormat = (UBYTE *)S(MSG_OPTION_ASK);
        es.es_GadgetFormat = (UBYTE *)S(MSG_OPTION_GADGETS);
        if (EasyRequest(view.win, &es, NULL) != 1) {
            rebuild_menu();
            return;
        }
    }
    for (i = 0; i < MAXOPTIONS; i++) choice[i] = i < rules.noptions ? rules.options[i].choice : 0;
    choice[opt] = ch;
    if (!load_rules(curgame, &r, FALSE, choice)) {
        rebuild_menu();
        return;
    }
    test.r = &r;
    if (!view_fits(&view, &test, &cards)) {
        message(MSG_ERR_TOOSMALL, (ULONG)r.name, (ULONG)FilePart((STRPTR)cardpath));
        rebuild_menu();
        return;
    }
    finish_game();
    rules = r;
    rules_choices_put(set.options, sizeof(set.options), games[curgame].name, &rules);
    game_deal(&game, &rules, new_seed());
    game_counted = FALSE;
    clock_reset();
    view_set_game(&view, &game, &cards);
    game_changed();
    sound_play(SND_SHUFFLE);
    rebuild_menu();
}

/**
 * @brief Switch to another card set.
 * @param path The file.
 * @param index Its entry in the menu, -1 for a file outside PROGDIR:Cards.
 */
static void use_cards(const char *path, int index)
{
    struct CardSet cs;

    if (!load_cards(path, &cs)) {
        check_item(MENU_CARDS, nsets, curset);
        return;
    }
    if (!view_fits(&view, &game, &cs)) {
        message(MSG_ERR_TOOSMALL, (ULONG)rules.name, (ULONG)FilePart((STRPTR)path));
        cardset_free(&cs);
        check_item(MENU_CARDS, nsets, curset);
        return;
    }
    cardset_free(&cards);
    cards = cs;
    curset = index;
    strncpy(cardpath, path, PATHLEN - 1);
    strncpy(set.cards, index >= 0 ? sets[index].name : path, PATHLEN - 1);
    view_set_game(&view, &game, &cards);
    rebuild_menu();     /* the backs of the new set */
}

/**
 * @brief Switch to a card set of the menu.
 * @param index The card set.
 */
static void select_cards(int index)
{
    char path[PATHLEN];
    if (index == curset) return;
    cards_path(index, path);
    use_cards(path, index);
}

/**
 * @brief Let the user choose a file (asl.library).
 * @param title MSG_... of the requester's title.
 * @param current The file in use (its drawer is shown first), or "".
 * @param fallback Drawer to show when there is no file in use.
 * @param[out] path The file chosen (PATHLEN bytes).
 * @return TRUE if a file was chosen.
 */
static BOOL ask_file(LONG title, const char *current, const char *fallback, char *path)
{
    struct FileRequester *fr;
    char drawer[PATHLEN];
    BPTR dir;
    BOOL ok = FALSE;

    if (!AslBase) {
        message(MSG_ERR_LIBRARY, (ULONG)"asl.library", 39);
        return FALSE;
    }
    /* start in the drawer of the file, a real path (not PROGDIR:) */
    drawer[0] = 0;
    if ((dir = Lock((STRPTR)(current[0] ? current : fallback), ACCESS_READ))) {
        BPTR parent = current[0] ? ParentDir(dir) : DupLock(dir);
        if (parent) {
            NameFromLock(parent, (STRPTR)drawer, sizeof(drawer));
            UnLock(parent);
        }
        UnLock(dir);
    }
    if (!(fr = AllocAslRequestTags(ASL_FileRequest,
                                   ASLFR_Window, (ULONG)view.win,
                                   ASLFR_SleepWindow, TRUE,
                                   ASLFR_TitleText, (ULONG)S(title),
                                   ASLFR_InitialDrawer, (ULONG)drawer,
                                   ASLFR_InitialFile, (ULONG)FilePart((STRPTR)current),
                                   ASLFR_RejectIcons, TRUE,
                                   TAG_END)))
        return FALSE;
    if (AslRequest(fr, NULL) && fr->fr_File[0]) {
        strncpy(path, (char *)fr->fr_Drawer, PATHLEN - 1);
        path[PATHLEN - 1] = 0;
        AddPart((STRPTR)path, fr->fr_File, PATHLEN);
        ok = TRUE;
    }
    FreeAslRequest(fr);
    return ok;
}

/**
 * @brief Path of a file of a menu.
 * @param drawer Its drawer, e.g. "PROGDIR:Cards/".
 * @param e The entries of the menu.
 * @param index The entry.
 * @param[out] path The path (PATHLEN bytes).
 */
static void entry_path(const char *drawer, const struct Entry *e, int index, char *path)
{
    strcpy(path, drawer);
    AddPart((STRPTR)path, (STRPTR)e[index].file, PATHLEN);
}

/**
 * @brief Find a file among the entries of a menu.
 * @param drawer Their drawer, e.g. "PROGDIR:Cards/".
 * @param e The entries.
 * @param n Their number.
 * @param path The file.
 * @return Index of the entry that is the same file, or -1.
 */
static int same_entry(const char *drawer, const struct Entry *e, int n, const char *path)
{
    int i, index = -1;
    BPTR b;

    if (!(b = Lock((STRPTR)path, ACCESS_READ))) return -1;
    for (i = 0; i < n && index < 0; i++) {
        char p[PATHLEN];
        BPTR a;
        entry_path(drawer, e, i, p);
        if ((a = Lock((STRPTR)p, ACCESS_READ))) {
            if (SameLock(a, b) == LOCK_SAME) index = i;
            UnLock(a);
        }
    }
    UnLock(b);
    return index;
}

/**
 * @brief Let the user choose a card set file (asl.library).
 *
 * A file in PROGDIR:Cards becomes the menu entry, any other is kept by
 * its path (tool type CARDS).
 */
static void choose_cards(void)
{
    char path[PATHLEN];
    int index;

    if (!ask_file(MSG_ASL_CARDS, cardpath, "PROGDIR:Cards", path)) return;
    if ((index = same_entry("PROGDIR:Cards/", sets, nsets, path)) >= 0) cards_path(index, path);
    use_cards(path, index);
}

/**
 * @brief Use a table picture, or none.
 *
 * On failure the old picture stays (after a requester).
 *
 * @param path The file, or "" for none (the table colour).
 * @param index Its entry in the menu, -1 for none or a file outside
 *        PROGDIR:Backdrops.
 * @return TRUE on success.
 */
static BOOL use_backdrop(const char *path, int index)
{
    struct Backdrop b;

    if (path[0] && !backdrop_load(&b, (CONST_STRPTR)path, screen)) {
        message(MSG_ERR_BACKDROP, (ULONG)FilePart((STRPTR)path), 0);
        return FALSE;
    }
    view.backdrop = NULL;
    backdrop_free(&backdrop);
    if (path[0]) {
        backdrop = b;
        view.backdrop = &backdrop;
    }
    curbackdrop = index;
    if (path != backdroppath) strncpy(backdroppath, path, PATHLEN - 1);
    backdroppath[PATHLEN - 1] = 0;
    if (!path[0]) set.backdrop[0] = 0;
    else strncpy(set.backdrop, index >= 0 ? backdrops[index].name : path, PATHLEN - 1);
    return TRUE;
}

/**
 * @brief Switch to a table picture of the menu, or to none.
 * @param index The picture, -1 for none.
 */
static void select_backdrop(int index)
{
    char path[PATHLEN];

    path[0] = 0;
    if (index >= 0) entry_path("PROGDIR:Backdrops/", backdrops, index, path);
    if (!Stricmp((STRPTR)path, (STRPTR)backdroppath)) return;
    use_backdrop(path, index);
    rebuild_menu();         /* the check mark, also back after a failure */
    if (view.win) view_redraw(&view);
}

/**
 * @brief Let the user choose a table picture file (asl.library).
 *
 * A file in PROGDIR:Backdrops becomes the menu entry, any other is kept
 * by its path (tool type BACKDROP).
 */
static void choose_backdrop(void)
{
    char path[PATHLEN];
    int index;

    if (!ask_file(MSG_ASL_BACKDROP, backdroppath, "PROGDIR:Backdrops", path)) return;
    if ((index = same_entry("PROGDIR:Backdrops/", backdrops, nbackdrops, path)) >= 0)
        entry_path("PROGDIR:Backdrops/", backdrops, index, path);
    use_backdrop(path, index);
    rebuild_menu();
    view_redraw(&view);
}

/**
 * @brief Let the user choose the table colour.
 *
 * The card set does not depend on it: corners and markers leave the
 * table as it is.
 */
static void choose_colour(void)
{
    ULONG rgb = set.table;
    LONG pen;
    BOOL own;

    if (!colorwin_run(&view, visual, S(MSG_COLOUR_TITLE), &rgb, DEFAULT_TABLE) || rgb == set.table) return;
    pen = view_obtain_colour(screen, rgb, &own);
    if (view.own_table) ReleasePen(screen->ViewPort.ColorMap, view.tablepen);
    view.tablepen = pen;
    view.own_table = own;
    set.table = rgb;
    view_redraw(&view);
}

/**
 * @brief Let the user choose the colour of the selection frame.
 */
static void choose_select_colour(void)
{
    ULONG rgb = set.select;
    LONG pen;
    BOOL own;

    if (!colorwin_run(&view, visual, S(MSG_SELCOLOUR_TITLE), &rgb, DEFAULT_SELECT) || rgb == set.select)
        return;
    pen = view_obtain_colour(screen, rgb, &own);
    if (view.own_sel) ReleasePen(screen->ViewPort.ColorMap, view.selpen);
    view.selpen = own ? pen : 2;    /* as view_pens(): the white of the Workbench */
    view.own_sel = own;
    set.select = rgb;
    view_redraw(&view);
}

/**
 * @brief Move safe cards to the foundations one by one (setting
 *        AUTOPLAY), each shown for a moment.
 *
 * Called after a move of the player, not after an undo: the cards would
 * go up again at once.
 */
static void autoplay(void)
{
    BOOL moved;
    if (!set.autoplay) return;
    do {
        view_begin_change(&view);
        moved = game_autoplay(&game);
        view_reset(&view);
        view_end_change(&view, moved);
        if (moved) sound_play(SND_FOUNDATION);
        if (moved && !view.animate) Delay(3);
    } while (moved);
}

/**
 * @brief The current game with its choices, "Klondike (One card, ...)".
 * @param[out] title The text.
 * @param size Its room.
 */
static void game_title(char *title, int size)
{
    int i, n;
    strncpy(title, rules.name, size - 1);
    title[size - 1] = 0;
    for (i = 0; i < rules.noptions; i++) {
        const struct OptionRule *o = &rules.options[i];
        n = strlen(title);
        if (n + (int)strlen(o->choices[o->choice]) + 4 >= size) break;
        strcpy(title + n, i ? ", " : " (");
        strcat(title, o->choices[o->choice]);
    }
    if (rules.noptions && (n = strlen(title)) + 2 < size) strcpy(title + n, ")");
}

/**
 * @brief Show the high scores of the current game and choices.
 */
static void show_scores(void)
{
    static struct ScoreList l;
    char key[STATKEYLEN], title[160];
    stat_key(key);
    game_title(title, sizeof(title));
    scorefile_load(key, rules.score.on, &l, NULL);
    scorewin_show(&view, &l, title, rules.score.on, -1);
}

/**
 * @brief Enter the game just won into the high scores, if it is good
 *        enough and the user gives a name, and show them.
 * @return FALSE if the user has gone on to something else meanwhile (a
 *         message for the event loop waits).
 */
static BOOL enter_score(void)
{
    static struct ScoreList l;
    struct Score s;
    struct DateStamp now;
    char key[STATKEYLEN], title[160];
    int place;

    stat_key(key);
    memset(&s, 0, sizeof(s));
    scorefile_load(key, rules.score.on, &l, s.name);
    DateStamp(&now);
    s.score = rules.score.on ? game.score : 0;
    s.secs = clock_secs;
    s.moves = game.moves;
    s.number = game.seed;
    s.day = now.ds_Days;
    if ((place = scores_place(&l, &s, rules.score.on)) < 0) return TRUE;
    if (!scorewin_name(&view, visual, place + 1, s.name)) return TRUE;
    scores_insert(&l, &s, rules.score.on);
    if (!scorefile_save(key, &l, s.name)) DisplayBeep(screen);
    game_title(title, sizeof(title));
    return scorewin_show(&view, &l, title, rules.score.on, place);
}

/**
 * @brief Show the statistics of the current game and choices; the user
 *        may reset them.
 */
static void show_stats(void)
{
    struct EasyStruct es = { sizeof(struct EasyStruct), 0, (UBYTE *)APPNAME, NULL, NULL };
    struct StatEntry *e, none;
    char key[STATKEYLEN], title[160], best[12], points[12];
    LONG arg;

    stat_key(key);
    if (!(e = stats_get(key, FALSE))) {
        memset(&none, 0, sizeof(none));
        e = &none;
    }
    game_title(title, sizeof(title));
    if (e->besttime) time_text(e->besttime, best);
    else strcpy(best, "-");
    if (e->scored) {
        arg = e->bestscore;
        str_format(points, sizeof(points), "%ld", &arg);
    } else
        strcpy(points, "-");
    es.es_TextFormat = (UBYTE *)S(rules.score.on ? MSG_STATS_POINTS : MSG_STATS);
    es.es_GadgetFormat = (UBYTE *)S(MSG_STATS_GADGETS);
    if (EasyRequest(view.win, &es, NULL, (ULONG)title, e->played, e->won,
                    e->played ? e->won * 100 / e->played : 0, e->streak, e->beststreak,
                    (ULONG)best, (ULONG)points) == 0 && e != &none) {
        es.es_TextFormat = (UBYTE *)S(MSG_STATS_RESET);
        es.es_GadgetFormat = (UBYTE *)S(MSG_STATS_RESET_GADGETS);
        if (EasyRequest(view.win, &es, NULL, (ULONG)title) == 1) stats_reset(key);
    }
}

/**
 * @brief After a change of the game: start or stop the clock, status bar,
 *        high scores when won, and the requester when won or when no
 *        useful move is left.
 */
static void after_move(void)
{
    BOOL won, stuck = nomoves, first = FALSE;
    autoplay();
    won = game_won(&game);
    if (won) {
        clock_update();
        clock_running = FALSE;
        if (!game_counted) {
            char key[STATKEYLEN];
            stat_key(key);
            stats_record(key, TRUE, clock_secs, rules.score.on, game.score);
            game_counted = first = TRUE;
        }
    } else if (game.moves > 0)
        clock_start();
    game_changed();
    if (won) {
        struct EasyStruct es = { sizeof(struct EasyStruct), 0, (UBYTE *)APPNAME, NULL, NULL };
        char time[12];
        sound_play(SND_WIN);
        if (set.animate) {
            view_celebrate(&view);
            view_redraw(&view);
        }

        if (first && !enter_score()) return;
        clock_text(time);
        es.es_TextFormat = (UBYTE *)S(rules.score.on ? MSG_WON_POINTS : MSG_WON);
        es.es_GadgetFormat = (UBYTE *)S(MSG_WON_GADGETS);
        if (EasyRequest(view.win, &es, NULL, (ULONG)rules.name, (ULONG)game.moves, (ULONG)time,
                        game.score) == 1)
            deal(new_seed());
    } else if (nomoves && !stuck) {     /* only when it becomes so */
        struct EasyStruct es = { sizeof(struct EasyStruct), 0, (UBYTE *)APPNAME, NULL, NULL };
        es.es_TextFormat = (UBYTE *)S(MSG_LOST);
        es.es_GadgetFormat = (UBYTE *)S(MSG_LOST_GADGETS);
        switch (EasyRequest(view.win, &es, NULL)) {
        case 1:
            deal(new_seed());
            break;
        case 2:
            undo();
            break;
        }
    }
}

/**
 * @brief Carry out a menu command.
 * @param cmd CMD_...
 * @return FALSE to quit.
 */
static BOOL command(ULONG cmd)
{
    if (cmd >= CMD_BACKDROP) select_backdrop((int)(cmd - CMD_BACKDROP) - 1);
    else if (cmd >= CMD_BACK) {
        view.back = set.back = cmd - CMD_BACK;
        view_redraw(&view);
    } else if (cmd >= CMD_OPTION) select_option((cmd - CMD_OPTION) / 16, (cmd - CMD_OPTION) % 16);
    else if (cmd >= CMD_CARDS) select_cards(cmd - CMD_CARDS);
    else if (cmd >= CMD_GAME) select_game(cmd - CMD_GAME);
    else switch (cmd) {
    case CMD_NEW:
        deal(new_seed());
        break;
    case CMD_RESTART:
        deal(game.seed);
        break;
    case CMD_NUMBER: {
        ULONG n = game.seed;
        if (numberwin_run(&view, visual, &n, MAXNUMBER)) deal(n);
        break;
    }

    case CMD_UNDO:
        undo();
        break;
    case CMD_REDO: {
        BOOL ok;
        view_begin_change(&view);
        ok = game_redo(&game);
        if (ok) view_reset(&view);
        view_end_change(&view, ok);
        if (ok) sound_play(SND_PLACE);
        if (ok) after_move();
        break;
    }
    case CMD_HINT:
        hint();
        break;
    case CMD_SOLVABLE:      /* from the next new game on */
        set.solvable = !set.solvable;
        break;
    case CMD_AUTOPLAY:
        set.autoplay = !set.autoplay;
        if (set.autoplay) after_move();
        break;
    case CMD_ANIMATION:
        set.animate = !set.animate;
        break;
    case CMD_ANIMMOVES:
        view.animate = set.animmoves = !set.animmoves;
        break;
    case CMD_SOUND:
        set.sound = !set.sound;
        sound_enable(set.sound);
        break;
    case CMD_SCORES:
        show_scores();
        break;
    case CMD_STATS:
        show_stats();
        break;
    case CMD_SELCOLOUR:
        choose_select_colour();
        break;
    case CMD_TABLECOLOUR:
        choose_colour();
        break;
    case CMD_LOADCARDS:
        choose_cards();
        break;
    case CMD_LOADBACKDROP:
        choose_backdrop();
        break;
    case CMD_SAVE:
        set.left = view.win->LeftEdge;
        set.top = view.win->TopEdge;
        set.width = view.bw;
        set.height = view.bh;
        if (!settings_save(&set, (CONST_STRPTR)iconname))
            message(MSG_ERR_SAVE, (ULONG)iconname, 0);
        break;
    case CMD_ICONIFY:
        iconify_wanted = TRUE;      /* run() does it: the window's port goes away */
        break;
    case CMD_HELP:
        if (!help_show(set.pubscreen)) message(MSG_ERR_HELP, 0, 0);
        break;
    case CMD_ABOUT:
        message(MSG_ABOUT, (ULONG)APPNAME, (ULONG)VERSION_TEXT);
        break;
    case CMD_QUIT:
        return FALSE;
    }
    return TRUE;
}

/**
 * @brief Name of the program icon: "PROGDIR:" and the program's name.
 * @param program Name or path of the program.
 */
static void set_iconname(CONST_STRPTR program)
{
    strcpy(iconname, "PROGDIR:");
    AddPart((STRPTR)iconname, FilePart((STRPTR)program), sizeof(iconname));
}

/**
 * @brief Settings from the icon and, from the Shell, the arguments.
 * @return FALSE if the arguments are wrong.
 */
static BOOL read_options(void)
{
    enum { A_GAME, A_CARDS, A_PUBSCREEN, A_COUNT };
    LONG args[A_COUNT] = { 0 };
    char program[NAMELEN + 16];
    struct RDArgs *rda;

    if (_WBenchMsg) {
        set_iconname(_WBenchMsg->sm_ArgList[0].wa_Name);
        settings_load(&set, (CONST_STRPTR)iconname);
        return TRUE;
    }
    if (!GetProgramName((STRPTR)program, sizeof(program))) strcpy(program, APPNAME);
    set_iconname((CONST_STRPTR)program);
    settings_load(&set, (CONST_STRPTR)iconname);
    if (!(rda = ReadArgs((STRPTR)"GAME,CARDS/K,PUBSCREEN/K", args, NULL))) {
        PrintFault(IoErr(), (STRPTR)APPNAME);
        return FALSE;
    }
    if (args[A_GAME]) strncpy(set.game, (char *)args[A_GAME], NAMELEN - 1);
    if (args[A_CARDS]) strncpy(set.cards, (char *)args[A_CARDS], PATHLEN - 1);
    if (args[A_PUBSCREEN]) strncpy(set.pubscreen, (char *)args[A_PUBSCREEN], NAMELEN - 1);
    FreeArgs(rda);
    return TRUE;
}

/**
 * @brief Open a library or tell the user.
 * @param name The library.
 * @param version Lowest version.
 * @return The base or NULL.
 */
static struct Library *open_lib(CONST_STRPTR name, ULONG version)
{
    struct Library *base = OpenLibrary((STRPTR)name, version);
    if (!base) message(MSG_ERR_LIBRARY, (ULONG)name, version);
    return base;
}

/**
 * @brief Choose and load game and card set, open the window.
 * @return TRUE on success (else a requester was shown).
 */
static BOOL start(void)
{
    int i, cand[4], ncand = 0, c = 0;

    if (!(ngames = scan((CONST_STRPTR)"PROGDIR:Rules/#?.rules", games))) {
        message(MSG_ERR_NOGAMES, 0, 0);
        return FALSE;
    }
    /* the names of the games for the menu, in the user's language */
    for (i = 0; i < ngames; i++)
        if (load_rules(i, &rules, TRUE, NULL)) strcpy(games[i].title, rules.name);
    sort_entries(games, ngames);
    nsets = scan((CONST_STRPTR)"PROGDIR:Cards/#?.(iff|ilbm|png|gif)", sets);
    sort_entries(sets, nsets);
    if (!nsets) {
        message(MSG_ERR_CARDS, (ULONG)"PROGDIR:Cards", 0);
        return FALSE;
    }
    view_pens(&view, screen, set.table, set.select);

    /* the table picture: a name in Backdrops/ or a path; none if it fails */
    nbackdrops = scan((CONST_STRPTR)"PROGDIR:Backdrops/~(#?.info)", backdrops);
    if (nbackdrops > 30) nbackdrops = 30;       /* mutual exclusion: 32 bits */
    sort_entries(backdrops, nbackdrops);
    if (set.backdrop[0]) {
        char path[PATHLEN];
        int index = -1;
        if (strchr(set.backdrop, ':') || strchr(set.backdrop, '/')) strncpy(path, set.backdrop, PATHLEN - 1);
        else if ((index = find_entry(backdrops, nbackdrops, set.backdrop)) >= 0)
            entry_path("PROGDIR:Backdrops/", backdrops, index, path);
        else {
            strcpy(path, "PROGDIR:Backdrops/");
            AddPart((STRPTR)path, (STRPTR)set.backdrop, PATHLEN);
        }
        path[PATHLEN - 1] = 0;
        if (!use_backdrop(path, index)) set.backdrop[0] = 0;
    }

    /* the card set: the tool type (a name in Cards/ or a path), else by the screen */
    curset = -1;
    cardpath[0] = 0;
    if (strchr(set.cards, ':') || strchr(set.cards, '/')) {
        strncpy(cardpath, set.cards, PATHLEN - 1);
        if (!cardset_load(&cards, (CONST_STRPTR)cardpath, screen)) cardpath[0] = 0;
    } else if (set.cards[0])
        curset = find_entry(sets, nsets, set.cards);
    if (!cardpath[0]) {
        if (curset < 0) {
            ncand = default_cards(cand);
            curset = cand[0];
        }
        cards_path(curset, cardpath);
        if (!load_cards(cardpath, &cards)) return FALSE;
    }

    /* the game: the tool type, else the first one that fits */
    curgame = find_entry(games, ngames, set.game);
    if (curgame < 0 || !load_rules(curgame, &rules, FALSE, NULL)) {
        for (i = 0; i < ngames; i++)
            if (load_rules(i, &rules, TRUE, NULL)) break;
        if (i == ngames) return FALSE;
        curgame = i;
    }
    game_deal(&game, &rules, new_seed());
    /* a set chosen by the screen may be too big for the game: the next one */
    while (!view_fits(&view, &game, &cards)) {
        if (++c >= ncand) {
            message(MSG_ERR_TOOSMALL, (ULONG)rules.name, (ULONG)FilePart((STRPTR)cardpath));
            return FALSE;
        }
        cardset_free(&cards);
        curset = cand[c];
        cards_path(curset, cardpath);
        if (!load_cards(cardpath, &cards)) return FALSE;
    }
    if (!(visual = GetVisualInfo(screen, TAG_END)) || !make_menu()) return FALSE;
    /* before view_open(), which keeps them: it draws the table */
    view.animate = set.animmoves;
    view.back = set.back;
    if (!view_open(&view, screen, &game, &cards, set.left, set.top, set.width, set.height, menu)) {
        message(MSG_ERR_WINDOW, 0, 0);
        return FALSE;
    }
    game_changed();
    sound_enable(set.sound);
    return TRUE;
}

/**
 * @brief Iconify: close the window, show an AppIcon, reopen on a double click.
 *
 * The window closes and the AppIcon (the program's icon, else the default
 * tool icon, named "Solitude") appears on the Workbench, where the
 * Workbench places it. A double click or Icons > Open brings the window
 * back with the same position, size and game; the clock stood still
 * meanwhile (no IDCMP_INTUITICKS, see clock_update()). Without
 * workbench.library or icon.library the window stays and the screen
 * flashes. Called by run() outside its message loop, since the window's
 * port goes away.
 *
 * @return FALSE if the program is to end (Ctrl-C, or the window could not
 *         be opened again).
 */
static BOOL iconify(void)
{
    struct MsgPort *port;
    struct DiskObject *dobj = NULL;
    struct AppIcon *appicon = NULL;
    struct AppMessage *amsg;
    WORD left = view.win->LeftEdge, top = view.win->TopEdge, width = view.bw, height = view.bh;
    BOOL quit = FALSE, open = FALSE;

    if (!WorkbenchBase) WorkbenchBase = OpenLibrary((STRPTR)"workbench.library", 44);
    if (!WorkbenchBase || !IconBase || !(port = CreateMsgPort())) {
        DisplayBeep(screen);
        return TRUE;
    }
    if (!(dobj = GetDiskObjectNew((STRPTR)iconname))) dobj = GetDefDiskObject(WBTOOL);
    if (dobj) {
        dobj->do_CurrentX = dobj->do_CurrentY = NO_ICON_POSITION;
        appicon = AddAppIcon(0, 0, (STRPTR)APPNAME, port, 0, dobj, WBAPPICONA_SupportsOpen, TRUE, TAG_END);
    }
    if (!appicon) {
        if (dobj) FreeDiskObject(dobj);
        DeleteMsgPort(port);
        DisplayBeep(screen);
        return TRUE;
    }
    view_close(&view);

    while (!open && !quit) {
        ULONG sig = Wait(1UL << port->mp_SigBit | SIGBREAKF_CTRL_C);
        if (sig & SIGBREAKF_CTRL_C) quit = TRUE;
        while ((amsg = (struct AppMessage *)GetMsg(port))) {
            if (amsg->am_Type == AMTYPE_APPICON) open = TRUE;
            ReplyMsg((struct Message *)amsg);
        }
    }

    RemoveAppIcon(appicon);
    while ((amsg = (struct AppMessage *)GetMsg(port))) ReplyMsg((struct Message *)amsg);
    DeleteMsgPort(port);
    FreeDiskObject(dobj);
    if (quit) return FALSE;
    if (!view_open(&view, screen, &game, &cards, left, top, width, height, menu)) {
        message(MSG_ERR_WINDOW, 0, 0);
        return FALSE;
    }
    return TRUE;
}

/**
 * @brief The event loop.
 */
static void run(void)
{
    struct MsgPort *port = view.win->UserPort;
    BOOL done = FALSE;

    while (!done) {
        struct IntuiMessage *msg;
        ULONG sig = Wait(1UL << port->mp_SigBit | SIGBREAKF_CTRL_C);
        if (sig & SIGBREAKF_CTRL_C) break;
        while (!done && !iconify_wanted && (msg = (struct IntuiMessage *)GetMsg(port))) {
            ULONG class = msg->Class, secs = msg->Seconds, micros = msg->Micros;
            UWORD code = msg->Code;
            WORD mx = msg->MouseX, my = msg->MouseY;
            ReplyMsg((struct Message *)msg);
            switch (class) {
            case IDCMP_CLOSEWINDOW:
                if (code == 1) iconify_wanted = TRUE;   /* the iconify gadget (V46) */
                else done = TRUE;
                break;
            case IDCMP_MOUSEMOVE: {
                /* only the last of several moves counts */
                struct IntuiMessage *next = (struct IntuiMessage *)port->mp_MsgList.lh_Head;
                if (next->ExecMessage.mn_Node.ln_Succ && next->Class == IDCMP_MOUSEMOVE) break;
                view_move(&view, mx, my);
                break;
            }
            case IDCMP_MOUSEBUTTONS:
                if (view_button(&view, code, mx, my, secs, micros)) after_move();
                break;
            case IDCMP_NEWSIZE:
            case IDCMP_CHANGEWINDOW:
                view_newsize(&view);
                break;
            case IDCMP_REFRESHWINDOW:
                view_refresh(&view);
                break;
            case IDCMP_INTUITICKS:
                if (clock_update()) update_status();
                break;
            case IDCMP_RAWKEY:
                if (code == RAWKEY_HELP) command(CMD_HELP);
                break;
            case IDCMP_MENUPICK:
                menu_rebuilt = FALSE;
                while (code != MENUNULL && !done) {
                    struct MenuItem *it = ItemAddress(menu, code);
                    if (!it) break;
                    if (!command((ULONG)GTMENUITEM_USERDATA(it))) done = TRUE;
                    if (menu_rebuilt || iconify_wanted) break;   /* it is freed / the window goes */
                    code = it->NextSelect;
                }
                break;
            }
        }
        if (iconify_wanted && !done) {
            iconify_wanted = FALSE;
            if (!iconify()) done = TRUE;
            else port = view.win->UserPort;
        }
    }
}

/**
 * @brief Start: options, libraries, screen, window, event loop.
 * @return RETURN_OK or RETURN_FAIL.
 */
int main(void)
{
    int rc = RETURN_FAIL;

    locale_open();
    settings_default(&set);
    IconBase = OpenLibrary((STRPTR)"icon.library", 44);
    AslBase = OpenLibrary((STRPTR)"asl.library", 39);
    if (!read_options()) goto out;
    if (!(DataTypesBase = open_lib((CONST_STRPTR)"datatypes.library", 44)) ||
        !(GadToolsBase = open_lib((CONST_STRPTR)"gadtools.library", 39)))
        goto out;
    if (!(screen = LockPubScreen(set.pubscreen[0] ? (STRPTR)set.pubscreen : NULL))) {
        message(MSG_ERR_SCREEN, (ULONG)set.pubscreen, 0);
        goto out;
    }
    stats_load();
    if (start()) {
        run();
        finish_game();
        rc = RETURN_OK;
    }

out:
    sound_close();
    solvable_free();
    view_close(&view);
    if (menu) FreeMenus(menu);
    if (visual) FreeVisualInfo(visual);
    cardset_free(&cards);
    backdrop_free(&backdrop);
    view_release_pens(&view);
    game_free(&game);
    if (screen) UnlockPubScreen(NULL, screen);
    if (GadToolsBase) CloseLibrary(GadToolsBase);
    if (DataTypesBase) CloseLibrary(DataTypesBase);
    if (IconBase) CloseLibrary(IconBase);
    if (AslBase) CloseLibrary(AslBase);
    if (WorkbenchBase) CloseLibrary(WorkbenchBase);
    locale_close();
    return rc;
}
