/**
 * @file view.h
 * @brief The game window: drawing the table and handling the mouse.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef VIEW_H
#define VIEW_H

#include <exec/types.h>
#include <intuition/intuition.h>

#include "cardset.h"
#include "backdrop.h"
#include "layout.h"

/** What was drawn of a pile at the last update, to find the piles that changed. */
struct DrawnPile {
    short n;                        /**< cards drawn (without dragged or flying ones) */
    short total;                    /**< cards in the pile (a fan to the right shows the top ones) */
    short cell;                     /**< marker of the empty place, -1: cards or nothing */
    short x;                        /**< position of the pile */
    short y;                        /**< position of the pile */
    short up;                       /**< fan step of face-up cards */
    short down;                     /**< fan step of face-down cards */
    struct Rect rc;                 /**< area covered (end inclusive) */
    unsigned char c[MAXCARDS];      /**< the cards drawn */
};

/** The window, its buffers and the state of the mouse. */
struct GameView {
    struct Window *win;             /**< the window */
    struct Screen *scr;             /**< its screen */
    struct Game *g;                 /**< the game shown (not owned) */
    struct CardSet *cs;             /**< the card set (not owned) */
    const struct Backdrop *backdrop;/**< picture of the table, NULL: the table pen (not owned; set before view_open(), which keeps it) */
    struct Layout lay;              /**< positions for the current size */
    struct BitMap *scene;           /**< the table without dragged cards */
    struct BitMap *work;            /**< what the window shows */
    struct Layer_Info *sli;         /**< layer info of scene (its layer clips the drawing) */
    struct Layer_Info *wli;         /**< layer info of work; one per bitmap, see view.c */
    struct Layer *slayer;           /**< layer on scene */
    struct Layer *wlayer;           /**< layer on work */
    WORD bw;                        /**< buffer width */
    WORD bh;                        /**< buffer height */
    LONG tablepen;                  /**< pen of the table */
    LONG selpen;                    /**< pen of the selection frame */
    BOOL own_table;                 /**< tablepen was obtained (release it) */
    BOOL own_sel;                   /**< selpen was obtained (release it) */
    BOOL limits_pending;            /**< set the size limits at the next IDCMP_NEWSIZE */
    WORD minw;                      /**< smallest table size */
    WORD minh;                      /**< smallest table size */
    WORD maxw;                      /**< largest table width */
    WORD sel_pile;                  /**< selected pile (click, click), -1: none */
    WORD sel_index;                 /**< selected card */
    BOOL pressed;                   /**< select button down on a card */
    BOOL dragging;                  /**< cards are being dragged */
    WORD press_pile;                /**< pile under the pointer at the press */
    WORD press_index;               /**< card under the pointer at the press, -1: none */
    WORD press_x;                   /**< pointer at the press */
    WORD press_y;                   /**< pointer at the press */
    WORD drag_x;                    /**< position of the dragged cards */
    WORD drag_y;                    /**< position of the dragged cards */
    WORD drag_dx;                   /**< pointer offset in the dragged cards */
    WORD drag_dy;                   /**< pointer offset in the dragged cards */
    WORD drag_w;                    /**< size of the dragged cards */
    WORD drag_h;                    /**< size of the dragged cards */
    WORD drop_target;               /**< pile the dragged cards would land on, -1: none */
    WORD hint_target;               /**< pile marked by view_hint(), -1: none */
    WORD status_h;                  /**< height of the status bar at the bottom */
    struct DrawInfo *dri;           /**< pens and font of the screen (status bar) */
    struct Region *clip;            /**< the table without the status bar (clip of work) */
    char status_left[64];           /**< text at the left of the status bar */
    char status_right[96];          /**< text at the right of the status bar */
    ULONG click_secs;               /**< time of the last click (double click) */
    ULONG click_micros;             /**< time of the last click */
    WORD click_pile;                /**< pile of the last click */
    WORD click_index;               /**< card of the last click */
    BOOL animate;                   /**< animate moves (set by the caller before view_open(), which keeps it) */
    WORD back;                      /**< card back wanted (0 is the first; set before view_open(), which keeps it); the first if the set has fewer */
    BOOL changing;                  /**< view_begin_change() has saved the state before a change */
    BOOL hiding;                    /**< draw_scene() leaves out the cards in flight */
    short hide[MAXPILES];           /**< while hiding: cards drawn of each pile */
    BOOL drawn_valid;               /**< drawn[] and the fields below describe scene; FALSE: draw everything */
    struct DrawnPile drawn[MAXPILES]; /**< the piles as drawn into scene */
    struct Rect drawn_sel;          /**< selection frame drawn, x1 < x0: none */
    struct Rect drawn_target;       /**< target frame drawn, x1 < x0: none */
    const struct CardSet *drawn_cs; /**< card set drawn with */
    struct BitMap *drawn_bm;        /**< its bitmap (a reloaded set has a new one) */
    const struct Rules *drawn_rules;/**< rules drawn */
    struct BitMap *drawn_scene;     /**< buffer drawn into */
    LONG drawn_table;               /**< table pen drawn with */
    const struct Backdrop *drawn_backdrop; /**< table picture drawn with */
    struct BitMap *drawn_backdrop_bm; /**< its bitmap (a reloaded picture has a new one) */
    LONG drawn_selpen;              /**< selection pen drawn with */
    WORD drawn_back;                /**< card back drawn */
    struct Rect overlay;            /**< area where work differs from scene (dragged cards), x1 < x0: none */
};

/**
 * @brief Open the window.
 * @param v The view (cleared first).
 * @param scr The screen.
 * @param g The game.
 * @param cs The card set.
 * @param left Window position, -1: centred.
 * @param top Window position, -1: centred.
 * @param width Table width (inner window width), 0: preferred; kept
 *        within the size limits and the screen.
 * @param height Table height, 0: preferred.
 * @param menu The menu strip or NULL.
 * @return TRUE on success.
 */
BOOL view_open(struct GameView *v, struct Screen *scr, struct Game *g, struct CardSet *cs,
               WORD left, WORD top, WORD width, WORD height, struct Menu *menu);

/**
 * @brief Close the window and free the buffers.
 * @param v The view.
 */
void view_close(struct GameView *v);

/**
 * @brief Obtain the pens of the table and the selection frame before the
 *        window is open (the table pen is also needed to load a card set).
 * @param v The view.
 * @param scr The screen.
 * @param table Colour of the table, 0xRRGGBB.
 * @param select Colour of the selection frame, 0xRRGGBB.
 */
void view_pens(struct GameView *v, struct Screen *scr, ULONG table, ULONG select);

/**
 * @brief Obtain a pen for a colour: exact if a pen is free, else the nearest.
 *
 * A nearest pen too far off the colour (screens with few colours) is
 * not taken: the result is then pen 0, the background grey of the
 * Workbench, as when no pen can be obtained at all.
 *
 * @param scr The screen.
 * @param rgb The colour, 0xRRGGBB.
 * @param[out] own TRUE if the pen was obtained and must be released.
 * @return The pen (0 if none could be obtained or the nearest is too far off).

 */
LONG view_obtain_colour(struct Screen *scr, ULONG rgb, BOOL *own);

/**
 * @brief Release the pens.
 * @param v The view.
 */
void view_release_pens(struct GameView *v);

/**
 * @brief Can the game be shown on the screen with the card set?
 * @param v The view (screen and pens set).
 * @param g The game.
 * @param cs The card set.
 * @return TRUE if the smallest window fits on the screen.
 */
BOOL view_fits(struct GameView *v, const struct Game *g, const struct CardSet *cs);

/**
 * @brief Show another game or card set: new limits, preferred size.
 * @param v The view.
 * @param g The game.
 * @param cs The card set.
 */
void view_set_game(struct GameView *v, struct Game *g, struct CardSet *cs);

/**
 * @brief Bring the window up to date (after a move, a new deal or a
 *        change of selection, colours, card set or back).
 *
 * Buffers that no longer have the window's size are made anew first.
 * Only the piles that changed since the last update are drawn again, and
 * only their area goes to the window (see view.c);
 * after a new size, a new card set, colour or back everything is drawn.
 *
 * @param v The view.
 */
void view_redraw(struct GameView *v);

/**
 * @brief The window size changed: new buffers, new layout.
 *
 * Also for IDCMP_CHANGEWINDOW, which sets the limits pending after
 * view_set_game() when Intuition kept the size.
 *
 * @param v The view.
 */
void view_newsize(struct GameView *v);

/**
 * @brief Repair damage of the simple refresh window.
 *
 * Calls view_newsize() should the window's size differ from the buffers
 * (a missed IDCMP_NEWSIZE).
 *
 * @param v The view.
 */
void view_refresh(struct GameView *v);

/**
 * @brief Handle the messages of the game window while another window
 *        blocks it: refresh and new size are carried out, the rest is
 *        dropped.
 * @param v The view.
 */
void view_service(struct GameView *v);

/**
 * @brief A mouse button.

 * @param v The view.
 * @param code SELECTDOWN or SELECTUP (others are ignored).
 * @param mx Pointer, window coordinates.
 * @param my Pointer, window coordinates.
 * @param secs Time of the event.
 * @param micros Time of the event.
 * @return TRUE if the game changed.
 */
BOOL view_button(struct GameView *v, UWORD code, WORD mx, WORD my, ULONG secs, ULONG micros);

/**
 * @brief The pointer moved.
 * @param v The view.
 * @param mx Pointer, window coordinates.
 * @param my Pointer, window coordinates.
 */
void view_move(struct GameView *v, WORD mx, WORD my);

/**
 * @brief Set the texts of the status bar and draw it.
 * @param v The view.
 * @param left Text at the left (the game).
 * @param right Text at the right (moves, redeals).
 */
void view_status(struct GameView *v, const char *left, const char *right);

/**
 * @brief Show a hint: select the cards to move and mark the target.
 *
 * The cards are selected as by a click, so a click on the marked pile
 * makes the move. The marks go with the next mouse button.
 *
 * @param v The view.
 * @param src The pile to take from, or to click.
 * @param index The lowest card to move, -1 for a click.
 * @param dst The target pile, -1 for a click on src.
 */
void view_hint(struct GameView *v, int src, int index, int dst);

/**
 * @brief The win animation: the cards leave the table one by one,
 *        leaving a trail, in one of a few styles taken by chance.
 *
 * Styles: bouncing off the piles, a star from the middle, a spiral from
 * the middle, a fountain from the bottom.
 *
 * Runs until the last card is gone or the user presses the select
 * button (that press is used up, and the call returns only once the
 * button is released again, see anim_release()). Refresh, timer and pointer messages
 * are handled on the way; any other message (menu, close, new size)
 * also ends it and stays in the port for the event loop. The cards are
 * drawn into the work buffer only, so view_redraw() afterwards shows
 * the table again.
 *
 * @param v The view (the game is won).
 */
void view_celebrate(struct GameView *v);

/**
 * @brief Remember the state before a change of the game, so that
 *        view_end_change() can animate it.
 *
 * Does nothing unless moves are animated (animate). Cheap enough to call
 * before every click: it copies the piles and the layout.
 *
 * @param v The view.
 */
void view_begin_change(struct GameView *v);

/**
 * @brief Show a change of the game, the cards flying from where they
 *        were to where they are now.
 *
 * Compares the piles with the state saved by view_begin_change(): on each
 * pile the cards above the part both have in common have left or
 * arrived, and each card that arrived is matched with a card that left
 * (the same card; with two decks any copy). All of them fly at once, in
 * a few frames (WaitTOF()), then everything is drawn again. Without a
 * saved state, or when nothing moved, it just redraws.
 *
 * @param v The view.
 * @param changed The game changed; FALSE only forgets the saved state
 *        and draws nothing.
 */
void view_end_change(struct GameView *v, BOOL changed);

/**
 * @brief Forget selection, hint and drag (after undo or a new game).

 * @param v The view.
 */
void view_reset(struct GameView *v);

#endif
