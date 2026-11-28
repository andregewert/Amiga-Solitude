/**
 * @file help.c
 * @brief Help: MultiView shows the AmigaGuide file Solitude.guide next to
 *        the program.
 *
 * MultiView is started asynchronously from a Shell of its own (SystemTags()
 * with SYS_Asynch, input NIL:, which the system closes when it ends), as
 * TinyDev starts its help viewer. MultiView does not know PROGDIR:, so the
 * guide is given by its full path.
 *
 * A Shell started with SystemTags() copies the path of the caller's CLI.
 * Started from the Workbench Solitude has none, so the Shell would find
 * MultiView (SYS:Utilities) only in C: or the current drawer. So a copy of
 * a path goes along with NP_Path: that of Solitude's own CLI from the
 * Shell, otherwise that of the Workbench process, which LoadWB gave the
 * path of the Startup-Sequence. The copy is a chain of nodes
 * { BPTR next; BPTR lock; } allocated with AllocVec() as dos.library does,
 * so the Shell frees it like its own. (Taken from TinyDev's cmdpath.c.)
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>

#include <proto/exec.h>
#include <proto/dos.h>

#include "solitude.h"
#include "settings.h"
#include "help.h"

/** File name of the guide, next to the program. */
#define GUIDE "Solitude.guide"

/** A node of a CLI's path list (cli_CommandDir). */
struct PathNode {
    BPTR next;      /**< the next node (BPTR), 0 at the end */
    BPTR lock;      /**< a lock on the drawer */
};

/**
 * @brief Find the path list of a process's CLI.
 * @param p The process, or NULL.
 * @return The first node (BPTR), or 0 if it has no CLI or no path.
 */
static BPTR cli_path(struct Process *p)
{
    struct CommandLineInterface *cli;
    if (!p || p->pr_Task.tc_Node.ln_Type != NT_PROCESS) return 0;
    if (!(cli = (struct CommandLineInterface *)BADDR(p->pr_CLI))) return 0;
    return cli->cli_CommandDir;
}

/**
 * @brief Copy a path list.
 * @param src The first node (BPTR) of the list.
 * @return The copy (BPTR), 0 if the list is empty or on failure.
 */
static BPTR copy_list(BPTR src)
{
    BPTR first = 0, *link = &first;
    while (src) {
        struct PathNode *from = (struct PathNode *)BADDR(src), *node;
        BPTR lock = DupLock(from->lock);
        if (!lock || !(node = (struct PathNode *)AllocVec(sizeof(struct PathNode), MEMF_PUBLIC))) {
            if (lock) UnLock(lock);
            break;
        }
        node->next = 0;
        node->lock = lock;
        *link = MKBADDR(node);
        link = &node->next;
        src = from->next;
    }
    return first;
}

/**
 * @brief A copy of the command path for the Shell: our CLI's or the Workbench's.
 * @return The copy (BPTR), 0 if there is none; freed by the Shell, or with
 *         free_path() if it could not be started.
 */
static BPTR copy_path(void)
{
    BPTR path;
    struct Process *self = (struct Process *)FindTask(NULL);
    if (cli_path(self)) return copy_list(cli_path(self));
    /* DupLock() may break the Forbid(); the Workbench's path list does not
       change while it runs, it is set once by LoadWB */
    Forbid();
    path = copy_list(cli_path((struct Process *)FindTask((STRPTR)"Workbench")));
    Permit();
    return path;
}

/**
 * @brief Free a path list made by copy_path().
 * @param path Its first node (BPTR), or 0.
 */
static void free_path(BPTR path)
{
    while (path) {
        struct PathNode *node = (struct PathNode *)BADDR(path);
        path = node->next;
        UnLock(node->lock);
        FreeVec(node);
    }
}

BOOL help_show(const char *pubscreen)
{
    /* static: path buffers are too large for the stack */
    static char guide[PATHLEN], command[2 * PATHLEN + 64];
    BPTR lock, in, path;
    LONG args[2];

    if (!NameFromLock(GetProgramDir(), (STRPTR)guide, sizeof(guide)) ||
        !AddPart((STRPTR)guide, (STRPTR)GUIDE, sizeof(guide)))
        return FALSE;
    if (!(lock = Lock((STRPTR)guide, ACCESS_READ))) return FALSE;
    UnLock(lock);

    args[0] = (LONG)guide;
    args[1] = (LONG)pubscreen;
    str_format(command, sizeof(command),
               pubscreen && pubscreen[0] ? "MultiView \"%s\" PUBSCREEN \"%s\"" : "MultiView \"%s\"", args);

    if (!(in = Open((STRPTR)"NIL:", MODE_OLDFILE))) return FALSE;
    path = copy_path();
    /* asynchronous: the system closes the input and frees the path when
       MultiView ends */
    if (SystemTags((STRPTR)command, SYS_Input, (ULONG)in, SYS_Output, 0, SYS_Asynch, TRUE,
                   path ? NP_Path : TAG_IGNORE, (ULONG)path, TAG_DONE) == -1) {
        Close(in);
        free_path(path);
        return FALSE;
    }
    return TRUE;
}
