/**
 * @file colorwin.c
 * @brief The colour window (table and selection frame): three sliders and
 *        a preview (GadTools).
 *
 * Sliders instead of colorwheel.gadget: the wheel needs many free pens and
 * looks poor on screens with 8 to 64 colours, sliders work everywhere. The
 * layout follows the screen font. The preview obtains a pen for each new
 * colour (and releases the previous one), as the table does.
 *
 * The game window is blocked with an empty requester and the busy pointer;
 * its refresh and size messages are handled meanwhile, so it stays intact
 * when the colour window is moved over it.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <exec/types.h>
#include <intuition/intuition.h>
#include <intuition/gadgetclass.h>
#include <libraries/gadtools.h>
#include <graphics/text.h>

#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/gadtools.h>

#include "solitude.h"
#include "colorwin.h"

/** Gadget IDs. */
enum { GID_RED, GID_GREEN, GID_BLUE, GID_OK, GID_DEFAULT, GID_CANCEL };

/** State of the open window. */
struct ColorWin {
    struct Window *win;         /**< the window */
    struct Gadget *glist;       /**< its gadgets */
    struct Gadget *slider[3];   /**< red, green, blue */
    APTR visual;                /**< GadTools visual info */
    ULONG rgb;                  /**< the colour shown */
    LONG pen;                   /**< pen of the preview */
    BOOL own;                   /**< pen was obtained */
    WORD px;                    /**< preview box, window coordinates */
    WORD py;                    /**< preview box */
    WORD pw;                    /**< preview box */
    WORD ph;                    /**< preview box */
};

/**
 * @brief Width of a text in the screen font.
 * @param scr The screen.
 * @param s The text.
 * @return The width in pixels.
 */
static WORD text_width(struct Screen *scr, const char *s)
{
    const char *e = s;
    while (*e) e++;
    return TextLength(&scr->RastPort, (STRPTR)s, e - s);
}

/**
 * @brief Draw the preview in the current colour.
 * @param cw The window state.
 */
static void draw_preview(struct ColorWin *cw)
{
    struct Screen *scr = cw->win->WScreen;
    struct RastPort *rp = cw->win->RPort;
    if (cw->own) ReleasePen(scr->ViewPort.ColorMap, cw->pen);
    cw->pen = view_obtain_colour(scr, cw->rgb, &cw->own);
    DrawBevelBox(rp, cw->px, cw->py, cw->pw, cw->ph, GT_VisualInfo, (ULONG)cw->visual,
                 GTBB_Recessed, TRUE, TAG_END);
    SetAPen(rp, cw->pen);
    RectFill(rp, cw->px + 2, cw->py + 1, cw->px + cw->pw - 3, cw->py + cw->ph - 2);
}

/**
 * @brief Set the sliders to a colour and show it.
 * @param cw The window state.
 * @param rgb The colour.
 */
static void set_colour(struct ColorWin *cw, ULONG rgb)
{
    int i;
    cw->rgb = rgb;
    for (i = 0; i < 3; i++)
        GT_SetGadgetAttrs(cw->slider[i], cw->win, NULL, GTSL_Level, (rgb >> (16 - 8 * i)) & 0xff, TAG_END);
    draw_preview(cw);
}

/**
 * @brief Create the gadgets and compute the window size.
 * @param cw The window state (visual set).
 * @param scr The screen.
 * @param[out] w Inner width.
 * @param[out] h Inner height.
 * @return TRUE on success.
 */
static BOOL make_gadgets(struct ColorWin *cw, struct Screen *scr, WORD *w, WORD *h)
{
    static const LONG labels[3] = { MSG_COLOUR_RED, MSG_COLOUR_GREEN, MSG_COLOUR_BLUE };
    static const LONG buttons[3] = { MSG_OK, MSG_DEFAULT, MSG_CANCEL };
    struct NewGadget ng;
    struct Gadget *gad;
    WORD fh = scr->RastPort.Font->tf_YSize, row = fh + 6, m = 8, gap = 4;
    WORD ox = scr->WBorLeft, oy = scr->WBorTop + fh + 1;
    WORD labw = 0, levw = text_width(scr, "255") + 8, sw = 160, bw = 0, bh = fh + 6, i;

    for (i = 0; i < 3; i++) {
        WORD t = text_width(scr, S(labels[i]));
        if (t > labw) labw = t;
        t = text_width(scr, S(buttons[i])) + 24;
        if (t > bw) bw = t;
    }
    cw->pw = 3 * row + 2 * gap;
    cw->ph = cw->pw;
    *w = m + labw + 8 + sw + levw + 12 + cw->pw + m;
    if (*w < 3 * bw + 4 * m) *w = 3 * bw + 4 * m;
    *h = m + 3 * row + 2 * gap + m + bh + m;
    cw->px = ox + *w - m - cw->pw;
    cw->py = oy + m;

    if (!(gad = CreateContext(&cw->glist))) return FALSE;
    ng.ng_TextAttr = scr->Font;
    ng.ng_VisualInfo = cw->visual;
    ng.ng_UserData = NULL;
    for (i = 0; i < 3; i++) {
        ng.ng_LeftEdge = ox + m + labw + 8;
        ng.ng_TopEdge = oy + m + i * (row + gap);
        ng.ng_Width = sw;
        ng.ng_Height = row;
        ng.ng_GadgetText = (STRPTR)S(labels[i]);
        ng.ng_GadgetID = GID_RED + i;
        ng.ng_Flags = PLACETEXT_LEFT;
        gad = cw->slider[i] = CreateGadget(SLIDER_KIND, gad, &ng,
                                           GTSL_Min, 0, GTSL_Max, 255,
                                           GTSL_Level, (cw->rgb >> (16 - 8 * i)) & 0xff,
                                           GTSL_MaxLevelLen, 3,
                                           GTSL_LevelFormat, (ULONG)"%3ld",
                                           GTSL_LevelPlace, PLACETEXT_RIGHT,
                                           GA_RelVerify, TRUE,
                                           TAG_END);
    }
    for (i = 0; i < 3; i++) {
        ng.ng_LeftEdge = ox + (i == 0 ? m : i == 1 ? (*w - bw) / 2 : *w - m - bw);
        ng.ng_TopEdge = oy + *h - m - bh;
        ng.ng_Width = bw;
        ng.ng_Height = bh;
        ng.ng_GadgetText = (STRPTR)S(buttons[i]);
        ng.ng_GadgetID = GID_OK + i;
        ng.ng_Flags = PLACETEXT_IN;
        gad = CreateGadget(BUTTON_KIND, gad, &ng, TAG_END);
    }
    return gad != NULL;
}

/**
 * @brief Handle the messages of the game window while it is blocked.
 * @param v The game window.
 */
static void service_game(struct GameView *v)
{
    struct IntuiMessage *msg;
    while ((msg = (struct IntuiMessage *)GetMsg(v->win->UserPort))) {
        ULONG class = msg->Class;
        ReplyMsg((struct Message *)msg);
        if (class == IDCMP_REFRESHWINDOW) view_refresh(v);
        else if (class == IDCMP_NEWSIZE) view_newsize(v);
    }
}

BOOL colorwin_run(struct GameView *v, APTR visual, CONST_STRPTR title, ULONG *rgb, ULONG defrgb)
{
    struct ColorWin cw;
    struct Screen *scr = v->scr;
    struct Requester req;
    WORD w, h, left, top;
    BOOL done = FALSE, ok = FALSE;
    ULONG gamesig = 1UL << v->win->UserPort->mp_SigBit;

    cw.win = NULL;
    cw.glist = NULL;
    cw.visual = visual;
    cw.rgb = *rgb;
    cw.own = FALSE;
    cw.pen = 0;
    if (!make_gadgets(&cw, scr, &w, &h)) goto out;
    left = v->win->LeftEdge + (v->win->Width - w) / 2;
    top = v->win->TopEdge + v->win->BorderTop + 16;
    if (left < 0) left = 0;

    cw.win = OpenWindowTags(NULL,
                            WA_PubScreen, (ULONG)scr,
                            WA_Left, left,
                            WA_Top, top,
                            WA_InnerWidth, w,
                            WA_InnerHeight, h,
                            WA_Title, (ULONG)title,
                            WA_Gadgets, (ULONG)cw.glist,
                            WA_DragBar, TRUE,
                            WA_DepthGadget, TRUE,
                            WA_CloseGadget, TRUE,
                            WA_Activate, TRUE,
                            WA_SmartRefresh, TRUE,
                            WA_AutoAdjust, TRUE,
                            WA_IDCMP, SLIDERIDCMP | BUTTONIDCMP | IDCMP_CLOSEWINDOW |
                                      IDCMP_VANILLAKEY | IDCMP_REFRESHWINDOW,
                            TAG_END);
    if (!cw.win) goto out;
    GT_RefreshWindow(cw.win, NULL);
    draw_preview(&cw);

    InitRequester(&req);
    Request(&req, v->win);
    SetWindowPointer(v->win, WA_BusyPointer, TRUE, WA_PointerDelay, TRUE, TAG_END);

    while (!done) {
        struct IntuiMessage *msg;
        ULONG sig = Wait(1UL << cw.win->UserPort->mp_SigBit | gamesig);
        if (sig & gamesig) service_game(v);
        while (!done && (msg = GT_GetIMsg(cw.win->UserPort))) {
            ULONG class = msg->Class;
            UWORD code = msg->Code;
            struct Gadget *gad = (struct Gadget *)msg->IAddress;
            GT_ReplyIMsg(msg);
            switch (class) {
            case IDCMP_CLOSEWINDOW:
                done = TRUE;
                break;
            case IDCMP_REFRESHWINDOW:
                GT_BeginRefresh(cw.win);
                GT_EndRefresh(cw.win, TRUE);
                draw_preview(&cw);
                break;
            case IDCMP_VANILLAKEY:
                if (code == '\r') done = ok = TRUE;
                else if (code == 0x1b) done = TRUE;
                break;
            case IDCMP_MOUSEMOVE:
            case IDCMP_GADGETUP:
                if (!gad) break;
                switch (gad->GadgetID) {
                case GID_RED:
                case GID_GREEN:
                case GID_BLUE: {
                    int shift = 16 - 8 * (gad->GadgetID - GID_RED);
                    cw.rgb = (cw.rgb & ~(0xffUL << shift)) | ((ULONG)(code & 0xff) << shift);
                    draw_preview(&cw);
                    break;
                }
                case GID_OK:
                    done = ok = TRUE;
                    break;
                case GID_DEFAULT:
                    set_colour(&cw, defrgb);
                    break;
                case GID_CANCEL:
                    done = TRUE;
                    break;
                }
                break;
            }
        }
    }
    EndRequest(&req, v->win);
    SetWindowPointer(v->win, TAG_END);
    if (ok) *rgb = cw.rgb;

out:
    if (cw.win) CloseWindow(cw.win);
    if (cw.own) ReleasePen(scr->ViewPort.ColorMap, cw.pen);
    FreeGadgets(cw.glist);
    return ok;
}
