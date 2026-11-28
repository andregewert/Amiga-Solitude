/**
 * @file numberwin.c
 * @brief The window "Game number": an integer field with OK and Cancel
 *        (GadTools).
 *
 * Built like the colour window (colorwin.c): the layout follows the
 * screen font, the game window is blocked with an empty requester and
 * the busy pointer, and view_service() keeps it intact meanwhile. The
 * field is activated at once, so the number can simply be typed.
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
#include "numberwin.h"

/** Gadget IDs. */
enum { GID_NUMBER, GID_OK, GID_CANCEL };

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
 * @brief Create the gadgets and compute the window size.
 * @param[out] glist The gadget list (free it with FreeGadgets()).
 * @param[out] field The integer field.
 * @param visual GadTools visual info.
 * @param scr The screen.
 * @param number The number shown.
 * @param[out] w Inner width.
 * @param[out] h Inner height.
 * @return TRUE on success.
 */
static BOOL make_gadgets(struct Gadget **glist, struct Gadget **field, APTR visual, struct Screen *scr,
                         ULONG number, WORD *w, WORD *h)
{
    struct NewGadget ng;
    struct Gadget *gad;
    WORD fh = scr->RastPort.Font->tf_YSize, m = 8, row = fh + 6;
    WORD ox = scr->WBorLeft, oy = scr->WBorTop + fh + 1;
    WORD labw = text_width(scr, S(MSG_NUMBER_LABEL)), fw = text_width(scr, "0000000") + 16;
    WORD bw = text_width(scr, S(MSG_OK)), t = text_width(scr, S(MSG_CANCEL));

    if (t > bw) bw = t;
    bw += 24;
    *w = m + labw + 8 + fw + m;
    if (*w < 2 * bw + 3 * m) *w = 2 * bw + 3 * m;
    *h = m + row + m + row + m;

    if (!(gad = CreateContext(glist))) return FALSE;
    ng.ng_TextAttr = scr->Font;
    ng.ng_VisualInfo = visual;
    ng.ng_UserData = NULL;
    ng.ng_LeftEdge = ox + *w - m - fw;
    ng.ng_TopEdge = oy + m;
    ng.ng_Width = fw;
    ng.ng_Height = row;
    ng.ng_GadgetText = (STRPTR)S(MSG_NUMBER_LABEL);
    ng.ng_GadgetID = GID_NUMBER;
    ng.ng_Flags = PLACETEXT_LEFT;
    gad = *field = CreateGadget(INTEGER_KIND, gad, &ng, GTIN_Number, number, GTIN_MaxChars, 7, TAG_END);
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

BOOL numberwin_run(struct GameView *v, APTR visual, ULONG *number, ULONG max)
{
    struct Screen *scr = v->scr;
    struct Window *win = NULL;
    struct Gadget *glist = NULL, *field = NULL;
    struct Requester req;
    WORD w, h, left;
    BOOL done = FALSE, ok = FALSE;
    ULONG gamesig = 1UL << v->win->UserPort->mp_SigBit;

    if (!make_gadgets(&glist, &field, visual, scr, *number, &w, &h)) goto out;
    left = v->win->LeftEdge + (v->win->Width - w) / 2;
    if (left < 0) left = 0;
    win = OpenWindowTags(NULL,
                         WA_PubScreen, (ULONG)scr,
                         WA_Left, left,
                         WA_Top, v->win->TopEdge + v->win->BorderTop + 16,
                         WA_InnerWidth, w,
                         WA_InnerHeight, h,
                         WA_Title, (ULONG)S(MSG_NUMBER_TITLE),
                         WA_Gadgets, (ULONG)glist,
                         WA_DragBar, TRUE,
                         WA_DepthGadget, TRUE,
                         WA_CloseGadget, TRUE,
                         WA_Activate, TRUE,
                         WA_SmartRefresh, TRUE,
                         WA_AutoAdjust, TRUE,
                         WA_IDCMP, INTEGERIDCMP | BUTTONIDCMP | IDCMP_CLOSEWINDOW |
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
                else if (gad->GadgetID == GID_NUMBER && (code == 0 || code == '\r'))
                    ok = TRUE;      /* Return in the field, not Tab or a click elsewhere */
                break;
            }
            if (ok && !done) {
                LONG n = 0;
                GT_GetGadgetAttrs(field, win, NULL, GTIN_Number, (ULONG)&n, TAG_END);
                if (n >= 1 && (ULONG)n <= max) {
                    *number = n;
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
