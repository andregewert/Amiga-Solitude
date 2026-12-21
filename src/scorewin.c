/**
 * @file scorewin.c
 * @brief High scores on screen (see scorewin.h).
 *
 * The list is drawn into the buffer "work" of the view, whose clip
 * region keeps it off the status bar, and its area is noted as
 * v->overlay ("work differs from scene here"). So a refresh of the
 * window brings it back by itself, and the next view_redraw() removes it.
 *
 * It follows the screen font. In a small window columns are left out
 * (game number, date, moves, in this order), then rows.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <exec/types.h>
#include <dos/dos.h>
#include <dos/datetime.h>
#include <intuition/intuition.h>
#include <intuition/gadgetclass.h>
#include <intuition/screens.h>
#include <libraries/gadtools.h>
#include <graphics/text.h>

#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/gadtools.h>

#include <string.h>

#include "solitude.h"
#include "scorewin.h"

/** Gadget IDs of the name window. */
enum { GID_NAME, GID_OK, GID_CANCEL };

/** Columns of the list, from the left. */
enum { COL_PLACE, COL_NAME, COL_POINTS, COL_TIME, COL_MOVES, COL_DATE, COL_NUMBER, NCOLS };

#define CELLLEN 32      /**< room for the text of a cell */
#define PAD 8           /**< space inside the frame, left and right */
#define GAP 12          /**< space between two columns */

/** The list laid out for the current window size. */
struct Panel {
    char cell[MAXSCORES + 1][NCOLS][CELLLEN];   /**< texts; row 0 is the heading */
    WORD width[NCOLS];  /**< width of the columns, 0: left out */
};

/**
 * @brief Width of a text in the screen font.
 * @param scr The screen.
 * @param s The text.
 * @return The width in pixels.
 */
static WORD text_width(struct Screen *scr, const char *s)
{
    return TextLength(&scr->RastPort, (STRPTR)s, strlen(s));
}

/**
 * @brief Create the gadgets of the name window and compute its size.
 * @param[out] glist The gadget list (free it with FreeGadgets()).
 * @param[out] field The string field.
 * @param visual GadTools visual info.
 * @param scr The screen.
 * @param text The line above the field; must stay valid.
 * @param name The name shown.
 * @param[out] w Inner width.
 * @param[out] h Inner height.
 * @return TRUE on success.
 */
static BOOL make_gadgets(struct Gadget **glist, struct Gadget **field, APTR visual, struct Screen *scr,
                         const char *text, const char *name, WORD *w, WORD *h)
{
    struct NewGadget ng;
    struct Gadget *gad;
    WORD fh = scr->RastPort.Font->tf_YSize, m = 8, row = fh + 6;
    WORD ox = scr->WBorLeft, oy = scr->WBorTop + fh + 1;
    WORD labw = text_width(scr, S(MSG_SCORES_NAME)), tw = text_width(scr, text) + 8;
    WORD bw = text_width(scr, S(MSG_OK)), t = text_width(scr, S(MSG_CANCEL));

    if (t > bw) bw = t;
    bw += 24;
    *w = m + labw + 8 + 20 * text_width(scr, "0") + 16 + m;
    if (*w < tw + 2 * m) *w = tw + 2 * m;
    if (*w < 2 * bw + 3 * m) *w = 2 * bw + 3 * m;
    *h = m + fh + m + row + m + row + m;

    if (!(gad = CreateContext(glist))) return FALSE;
    ng.ng_TextAttr = scr->Font;
    ng.ng_VisualInfo = visual;
    ng.ng_UserData = NULL;
    ng.ng_LeftEdge = ox + m;
    ng.ng_TopEdge = oy + m;
    ng.ng_Width = *w - 2 * m;
    ng.ng_Height = fh;
    ng.ng_GadgetText = NULL;
    ng.ng_GadgetID = 0;
    ng.ng_Flags = 0;
    gad = CreateGadget(TEXT_KIND, gad, &ng, GTTX_Text, (ULONG)text, TAG_END);
    ng.ng_LeftEdge = ox + m + labw + 8;
    ng.ng_TopEdge = oy + m + fh + m;
    ng.ng_Width = *w - 2 * m - labw - 8;
    ng.ng_Height = row;
    ng.ng_GadgetText = (STRPTR)S(MSG_SCORES_NAME);
    ng.ng_GadgetID = GID_NAME;
    ng.ng_Flags = PLACETEXT_LEFT;
    gad = *field = CreateGadget(STRING_KIND, gad, &ng, GTST_String, (ULONG)name,
                                GTST_MaxChars, SCORENAMELEN - 1, TAG_END);
    ng.ng_TopEdge = oy + *h - m - row;
    ng.ng_Width = bw;
    ng.ng_Flags = PLACETEXT_IN;
    ng.ng_LeftEdge = ox + m;
    ng.ng_GadgetText = (STRPTR)S(MSG_OK);
    ng.ng_GadgetID = GID_OK;
    gad = CreateGadget(BUTTON_KIND, gad, &ng, TAG_END);
    ng.ng_LeftEdge = ox + *w - m - bw;
    ng.ng_GadgetText = (STRPTR)S(MSG_CANCEL);
    ng.ng_GadgetID = GID_CANCEL;
    gad = CreateGadget(BUTTON_KIND, gad, &ng, TAG_END);
    return gad != NULL;
}

BOOL scorewin_name(struct GameView *v, APTR visual, LONG place, char *name)
{
    struct Screen *scr = v->scr;
    struct Window *win = NULL;
    struct Gadget *glist = NULL, *field = NULL;
    struct Requester req;
    char text[96];
    WORD w, h, left;
    BOOL done = FALSE, ok = FALSE;
    ULONG gamesig = 1UL << v->win->UserPort->mp_SigBit;

    str_format(text, sizeof(text), S(MSG_SCORES_PLACE), &place);
    if (!make_gadgets(&glist, &field, visual, scr, text, name, &w, &h)) goto out;
    left = v->win->LeftEdge + (v->win->Width - w) / 2;
    if (left < 0) left = 0;
    win = OpenWindowTags(NULL,
                         WA_PubScreen, (ULONG)scr,
                         WA_Left, left,
                         WA_Top, v->win->TopEdge + v->win->BorderTop + 16,
                         WA_InnerWidth, w,
                         WA_InnerHeight, h,
                         WA_Title, (ULONG)S(MSG_SCORES_TITLE),
                         WA_Gadgets, (ULONG)glist,
                         WA_DragBar, TRUE,
                         WA_DepthGadget, TRUE,
                         WA_CloseGadget, TRUE,
                         WA_Activate, TRUE,
                         WA_SmartRefresh, TRUE,
                         WA_AutoAdjust, TRUE,
                         WA_IDCMP, STRINGIDCMP | BUTTONIDCMP | IDCMP_CLOSEWINDOW |
                                   IDCMP_VANILLAKEY | IDCMP_REFRESHWINDOW,
                         TAG_END);
    if (!win) goto out;
    GT_RefreshWindow(win, NULL);
    ActivateGadget(field, win, NULL);

    InitRequester(&req);
    Request(&req, v->win);
    SetWindowPointer(v->win, WA_BusyPointer, TRUE, WA_PointerDelay, TRUE, TAG_END);

    while (!done) {
        struct IntuiMessage *msg;
        ULONG sig = Wait(1UL << win->UserPort->mp_SigBit | gamesig);
        if (sig & gamesig) view_service(v);
        while (!done && (msg = GT_GetIMsg(win->UserPort))) {
            ULONG class = msg->Class;
            UWORD code = msg->Code;
            struct Gadget *gad = (struct Gadget *)msg->IAddress;
            GT_ReplyIMsg(msg);
            switch (class) {
            case IDCMP_CLOSEWINDOW:
                done = TRUE;
                break;
            case IDCMP_REFRESHWINDOW:
                GT_BeginRefresh(win);
                GT_EndRefresh(win, TRUE);
                break;
            case IDCMP_VANILLAKEY:
                if (code == 0x1b) done = TRUE;
                else if (code == '\r') ok = TRUE;
                else ActivateGadget(field, win, NULL);
                break;
            case IDCMP_GADGETUP:
                if (gad->GadgetID == GID_CANCEL) done = TRUE;
                else if (gad->GadgetID == GID_OK) ok = TRUE;
                else if (gad->GadgetID == GID_NAME && (code == 0 || code == '\r'))
                    ok = TRUE;      /* Return in the field, not Tab or a click elsewhere */
                break;
            }
            if (ok && !done) {
                STRPTR s = NULL;
                GT_GetGadgetAttrs(field, win, NULL, GTST_String, (ULONG)&s, TAG_END);
                while (s && *s == ' ') s++;
                if (s && *s) {
                    strncpy(name, (char *)s, SCORENAMELEN - 1);
                    name[SCORENAMELEN - 1] = 0;
                    done = TRUE;
                } else {
                    ok = FALSE;
                    DisplayBeep(scr);
                    ActivateGadget(field, win, NULL);
                }
            }
        }
    }
    EndRequest(&req, v->win);
    SetWindowPointer(v->win, TAG_END);

out:
    if (win) CloseWindow(win);
    FreeGadgets(glist);
    return ok;
}

/**
 * @brief A number as text.
 * @param[out] out Room for #CELLLEN characters.
 * @param n The number.
 */
static void number_text(char *out, LONG n)
{
    str_format(out, CELLLEN, "%ld", &n);
}

/**
 * @brief Fill the cells and choose the columns that fit.
 * @param p The panel.
 * @param v The view.
 * @param l The list.
 * @param scored The game counts points.
 * @param room Width for all columns with their gaps.
 * @return The width used.
 */
static WORD fill_cells(struct Panel *p, struct GameView *v, const struct ScoreList *l, BOOL scored, WORD room)
{
    static const UBYTE drop[] = { COL_NUMBER, COL_DATE, COL_MOVES };
    static const LONG heads[NCOLS] = { 0, MSG_SCORES_NAME, MSG_SCORES_POINTS, MSG_SCORES_TIME,
                                       MSG_SCORES_MOVES, MSG_SCORES_DATE, MSG_SCORES_NUMBER };
    int i, c, d;
    WORD total;

    memset(p, 0, sizeof(*p));
    for (c = COL_NAME; c < NCOLS; c++) strncpy(p->cell[0][c], S(heads[c]), CELLLEN - 1);
    for (i = 0; i < l->n; i++) {
        const struct Score *s = &l->e[i];
        char (*cell)[CELLLEN] = p->cell[i + 1];
        struct DateTime dt;
        LONG a[3];

        a[0] = i + 1;
        str_format(cell[COL_PLACE], CELLLEN, "%ld.", a);
        strcpy(cell[COL_NAME], s->name);
        number_text(cell[COL_POINTS], s->score);
        a[0] = s->secs / 60;
        a[1] = s->secs % 60 / 10;
        a[2] = s->secs % 10;
        str_format(cell[COL_TIME], CELLLEN, "%ld:%ld%ld", a);
        number_text(cell[COL_MOVES], s->moves);
        memset(&dt, 0, sizeof(dt));
        dt.dat_Stamp.ds_Days = s->day;
        dt.dat_Format = FORMAT_DEF;     /* as the user's locale has it */
        dt.dat_StrDate = (STRPTR)cell[COL_DATE];
        if (!DateToStr(&dt)) cell[COL_DATE][0] = 0;
        number_text(cell[COL_NUMBER], s->number);
    }
    total = -GAP;
    for (c = 0; c < NCOLS; c++) {
        if (c == COL_POINTS && !scored) continue;
        for (i = 0; i <= l->n; i++) {
            WORD tw = text_width(v->scr, p->cell[i][c]);
            if (tw > p->width[c]) p->width[c] = tw;
        }
        if (p->width[c]) total += p->width[c] + GAP;
    }
    for (d = 0; d < (int)sizeof(drop) && total > room; d++) {
        if (p->width[drop[d]]) total -= p->width[drop[d]] + GAP;
        p->width[drop[d]] = 0;
    }
    if (total > room) {     /* cut the names */
        WORD cut = total - room;
        if (cut > p->width[COL_NAME] - 8) cut = p->width[COL_NAME] - 8;
        if (cut > 0) {
            p->width[COL_NAME] -= cut;
            total -= cut;
        }
    }
    return total;
}

/**
 * @brief Draw a text, cut to a width.
 * @param rp Target.
 * @param s The text.
 * @param x Left edge of its room.
 * @param y Base line.
 * @param w The room.
 * @param align 0: left, 1: centred, 2: right.
 */
static void draw_text(struct RastPort *rp, const char *s, WORD x, WORD y, WORD w, int align)
{
    struct TextExtent te;
    int n = strlen(s);
    if (!n || w < 1 || !(n = TextFit(rp, (STRPTR)s, n, &te, NULL, 1, w, 32767))) return;
    Move(rp, x + (w - te.te_Width) * align / 2, y);
    Text(rp, (STRPTR)s, n);
}

/**
 * @brief Draw the list into "work", note its area as overlay and show it.
 * @param v The view.
 * @param l The list.
 * @param title The game with its options.
 * @param scored The game counts points.
 * @param mark Index of the result to highlight, -1: none.
 * @return FALSE if the table is too small for it.
 */
static BOOL draw_panel(struct GameView *v, const struct ScoreList *l, const char *title, BOOL scored, int mark)
{
    static struct Panel p;
    struct RastPort *rp;
    UWORD *pens = v->dri ? v->dri->dri_Pens : NULL;
    WORD th = v->bh - v->status_h, fh = v->scr->RastPort.Font->tf_YSize, row = fh + 1;
    WORD w, h, x0, y0, x1, y1, x, y, tw, bl = v->scr->RastPort.Font->tf_Baseline;
    int rows = l->n ? l->n : 1, first = 0, i, c;
    LONG text = pens ? pens[TEXTPEN] : 1, high = pens ? pens[HIGHLIGHTTEXTPEN] : 2;

    if (!v->work || v->bw < 100 || th < 5 * row + 24) return FALSE;
    rp = v->wlayer->rp;
    w = fill_cells(&p, v, l, scored, v->bw - 8 - 2 * PAD);
    /* title, game, last line; more when the table has the room */
    tw = text_width(v->scr, title);
    if (tw > w) w = tw;
    tw = text_width(v->scr, S(MSG_SCORES_CLOSE));
    if (tw > w) w = tw;
    if (w > v->bw - 8 - 2 * PAD) w = v->bw - 8 - 2 * PAD;
    /* two titles, heading, rows, last line and the space around them */
    h = (4 + rows) * row + 24;
    if (h > th) {
        rows = (th - 24) / row - 4;
        if (rows < 1) rows = 1;
        h = (4 + rows) * row + 24;
        if (mark >= rows) first = mark - rows + 1;
    }
    x0 = (v->bw - w) / 2 - PAD;
    y0 = h < th ? (th - h) / 2 : 0;
    x1 = x0 + w + 2 * PAD - 1;
    y1 = y0 + h - 1;

    SetFont(rp, v->scr->RastPort.Font);
    SetDrMd(rp, JAM1);
    SetAPen(rp, pens ? pens[BACKGROUNDPEN] : 0);
    RectFill(rp, x0, y0, x1, y1);
    SetAPen(rp, pens ? pens[SHINEPEN] : 2);
    Move(rp, x0, y1);
    Draw(rp, x0, y0);
    Draw(rp, x1, y0);
    SetAPen(rp, pens ? pens[SHADOWPEN] : 1);
    Draw(rp, x1, y1);
    Draw(rp, x0, y1);

    x = x0 + PAD;
    y = y0 + 4;
    SetAPen(rp, high);
    draw_text(rp, S(MSG_SCORES_TITLE), x, y + bl, w, 1);
    y += row;
    SetAPen(rp, text);
    draw_text(rp, title, x, y + bl, w, 1);
    y += row + 6;
    if (!l->n) draw_text(rp, S(MSG_SCORES_NONE), x, y + row + bl, w, 1);
    else
        for (i = 0; i <= rows; i++) {
            int k = i ? first + i : 0;      /* row of the cells */
            WORD cx = x;
            LONG pen = i ? text : high;
            if (i && k == mark + 1) {
                SetAPen(rp, pens ? pens[FILLPEN] : 3);
                RectFill(rp, x0 + 3, y, x1 - 3, y + row - 1);
                pen = pens ? pens[FILLTEXTPEN] : 1;
            }
            SetAPen(rp, pen);
            for (c = 0; c < NCOLS; c++) {
                WORD cw = p.width[c];
                if (!cw) continue;
                if (c == COL_NAME) {
                    /* the spare room goes to the names */
                    WORD rest = 0;
                    int j;
                    for (j = COL_NAME + 1; j < NCOLS; j++)
                        if (p.width[j]) rest += p.width[j] + GAP;
                    cw = x + w - rest - cx;
                }
                draw_text(rp, p.cell[k][c], cx, y + bl, cw, c == COL_NAME ? 0 : 2);
                cx += cw + GAP;
            }
            y += row;
            if (!i) {
                SetAPen(rp, pens ? pens[SHADOWPEN] : 1);
                Move(rp, x, y);
                Draw(rp, x + w - 1, y);
                y += 3;
            }
        }
    SetAPen(rp, text);
    draw_text(rp, S(MSG_SCORES_CLOSE), x, y1 - 4 - fh + bl, w, 1);

    v->overlay.x0 = x0;
    v->overlay.y0 = y0;
    v->overlay.x1 = x1;
    v->overlay.y1 = y1;
    BltBitMapRastPort(v->work, x0, y0, v->win->RPort, v->win->BorderLeft + x0, v->win->BorderTop + y0,
                      x1 - x0 + 1, y1 - y0 + 1, 0xc0);
    return TRUE;
}

BOOL scorewin_show(struct GameView *v, const struct ScoreList *l, const char *title, BOOL scored, int mark)
{
    struct MsgPort *port = v->win->UserPort;
    BOOL done = FALSE, user = TRUE;

    view_reset(v);              /* no selection or hint under it */
    view_redraw(v);
    if (!draw_panel(v, l, title, scored, mark)) {
        DisplayBeep(v->scr);
        return TRUE;
    }
    while (!done) {
        struct IntuiMessage *m;
        if (Wait(1UL << port->mp_SigBit | SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) {
            SetSignal(SIGBREAKF_CTRL_C, SIGBREAKF_CTRL_C);      /* for the event loop */
            user = FALSE;
            break;
        }
        while (!done && (m = (struct IntuiMessage *)port->mp_MsgList.lh_Head)->ExecMessage.mn_Node.ln_Succ) {
            ULONG class = m->Class;
            UWORD code = m->Code, qual = m->Qualifier;
            if (class == IDCMP_CLOSEWINDOW || (class == IDCMP_MENUPICK && code != MENUNULL)) {
                /* leave it for the event loop, and wake that up again */
                SetSignal(1UL << port->mp_SigBit, 1UL << port->mp_SigBit);
                user = FALSE;
                done = TRUE;
                break;
            }
            GetMsg(port);
            ReplyMsg((struct Message *)m);
            switch (class) {
            case IDCMP_MOUSEBUTTONS:
                if (code == SELECTDOWN) done = TRUE;
                break;
            case IDCMP_RAWKEY:
                /* a key going down: no qualifiers or wheel, and not the
                 * Return still held from the name window                 */
                if (code < 0x60 && !(qual & IEQUALIFIER_REPEAT)) done = TRUE;
                break;
            case IDCMP_REFRESHWINDOW:
                view_refresh(v);
                /* it may have made new buffers, which lack the list */
                if (v->overlay.x1 < v->overlay.x0) done = !draw_panel(v, l, title, scored, mark);
                break;
            case IDCMP_NEWSIZE:
            case IDCMP_CHANGEWINDOW:
                view_newsize(v);
                done = !draw_panel(v, l, title, scored, mark);
                break;
            }
        }
    }
    view_redraw(v);
    return user;
}
