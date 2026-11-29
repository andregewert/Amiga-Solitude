/**
 * @file sound.c
 * @brief Sound effects with audio.device (see sound.h).
 *
 * The samples are IFF 8SVX files made by tools/mksounds.py: one-shot,
 * uncompressed, 8 bit. Each file is read whole into chip memory and its
 * BODY played from there (IFF chunks start at even offsets, so the data
 * is word aligned as Paula needs it).
 *
 * One channel, any of the four, is allocated with ADIOF_NOWAIT at a low
 * priority (SOUND_PRI) on the first sound and kept; another program with
 * a higher priority may steal it. A write on a stolen channel comes back
 * with ADIOERR_NOALLOCATION, and the next sound allocates again. Writes
 * are sent with BeginIO(), not SendIO(), which would clear ADIOF_PERVOL.
 *
 * Paula only notices that the DMA of a channel was switched off if it
 * stays off for at least two sample periods (Hardware Reference Manual).
 * audio.device stops the DMA when a write ends or is aborted and starts
 * it again for the next one; on a fast CPU (PiStorm) both can follow
 * within microseconds, and the new sound may then be lost. So a sound
 * that follows one still playing, or one that ended less than a tick ago,
 * waits a tick first (play_guard()).
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <exec/io.h>
#include <devices/audio.h>
#include <dos/dos.h>

#include <proto/exec.h>
#include <proto/dos.h>
#include <clib/alib_protos.h>

#include <string.h>

#include "sound.h"

/** An IFF chunk id from four characters. */
#define ID(a, b, c, d) (((ULONG)(a) << 24) | ((ULONG)(b) << 16) | ((ULONG)(c) << 8) | (ULONG)(d))

/** Priority of the channel: low, every ordinary player may take it. */
#define SOUND_PRI (-50)

/** Volume of the sounds (0-64); the samples are normalised. */
#define SOUND_VOLUME 64

/** Largest sample file read. */
#define MAXFILE 65536

/** Longest sample audio.device plays in one write (bytes). */
#define MAXSAMPLE 131072

/** A loaded sound. */
struct Sample {
    UBYTE *file;        /**< the whole file in chip memory (AllocVec), NULL: none */
    BYTE *data;         /**< the samples inside it */
    ULONG len;          /**< their number, even */
    UWORD period;       /**< Paula period for the sample rate */
};

/** File names in PROGDIR:Sounds, in the order of #SoundId. */
static const char *const names[SND_COUNT] = { "Pick", "Place", "Foundation", "Deal", "DealMany", "Shuffle", "Win" };

/** @name State */
/** @{ */
static struct Sample samples[SND_COUNT];   /**< the sounds */
static BOOL loaded;                         /**< load_all() has run */
static BOOL enabled;                        /**< sounds are on */
static struct MsgPort *port;                /**< reply port of both requests */
static struct IOAudio *alloc;               /**< opens the device, allocates the channel */
static struct IOAudio *wr;                  /**< plays (CMD_WRITE) */
static BOOL dev_open;                       /**< audio.device is open */
static BOOL allocated;                      /**< a channel is ours (as far as we know) */
static BOOL pending;                        /**< wr is out */
static ULONG end_tick;                      /**< tick (ticks()) after which the last sound has surely ended */
/** @} */

/**
 * @brief Read an unsigned big-endian long.
 * @param p The bytes.
 * @return The value.
 */
static ULONG be32(const UBYTE *p)
{
    return ((ULONG)p[0] << 24) | ((ULONG)p[1] << 16) | ((ULONG)p[2] << 8) | p[3];
}

/**
 * @brief Load one 8SVX file into chip memory.
 * @param s The sample to fill (left empty on failure).
 * @param name File name without path and extension.
 */
static void load_sample(struct Sample *s, const char *name)
{
    char path[64];
    UBYTE *f;
    ULONG pos, size, oneshot = 0, rate = 0;
    LONG n;
    BPTR fh;

    strcpy(path, "PROGDIR:Sounds/");
    strcat(path, name);
    strcat(path, ".8svx");
    if (!(fh = Open((STRPTR)path, MODE_OLDFILE))) return;
    Seek(fh, 0, OFFSET_END);
    n = Seek(fh, 0, OFFSET_BEGINNING);
    if (n < 12 || n > MAXFILE || !(f = AllocVec(n, MEMF_CHIP))) {
        Close(fh);
        return;
    }
    size = Read(fh, f, n) == n ? (ULONG)n : 0;
    Close(fh);
    if (size < 12 || be32(f) != ID('F', 'O', 'R', 'M') || be32(f + 8) != ID('8', 'S', 'V', 'X')) {
        FreeVec(f);
        return;
    }
    /* chunks at even offsets; VHDR before BODY */
    for (pos = 12; pos + 8 <= size;) {
        ULONG id = be32(f + pos), len = be32(f + pos + 4);
        if (len > size - pos - 8) break;
        if (id == ID('V', 'H', 'D', 'R') && len >= 20) {
            if (f[pos + 8 + 15]) break;             /* compressed: not ours */
            oneshot = be32(f + pos + 8);
            rate = ((ULONG)f[pos + 8 + 12] << 8) | f[pos + 8 + 13];
        } else if (id == ID('B', 'O', 'D', 'Y') && rate) {
            ULONG clock = SysBase->ex_EClockFrequency * 5;     /* 3546895 PAL, 3579545 NTSC */
            ULONG period = (clock + rate / 2) / rate;
            if (oneshot && oneshot < len) len = oneshot;
            if (len > MAXSAMPLE) len = MAXSAMPLE;
            len &= ~1UL;
            if (len < 2) break;
            s->file = f;
            s->data = (BYTE *)(f + pos + 8);
            s->len = len;
            s->period = period < 124 ? 124 : period > 65535 ? 65535 : (UWORD)period;
            return;
        }
        pos += 8 + ((len + 1) & ~1UL);
    }
    FreeVec(f);
}

/**
 * @brief The time in ticks (1/50 s) since 1978, from DateStamp().
 * @return The ticks (wraps after some 2.7 years, harmless here).
 */
static ULONG ticks(void)
{
    struct DateStamp ds;
    DateStamp(&ds);
    return ((ULONG)ds.ds_Days * 1440 + ds.ds_Minute) * TICKS_PER_SECOND * 60 + ds.ds_Tick;
}

/**
 * @brief Give Paula time to see the DMA of the last sound off.
 *
 * Waits one tick (Delay(1)) after aborting a sound, or when the last one
 * may have ended only just; a tick is far more than two sample periods.
 *
 * @param aborted A sound was cut off just now.
 */
static void play_guard(BOOL aborted)
{
    if (aborted || (LONG)(ticks() - end_tick) <= 0) Delay(1);
}

/** @brief Load all sounds, once. */
static void load_all(void)
{
    int i;
    if (loaded) return;
    loaded = TRUE;
    for (i = 0; i < SND_COUNT; i++) load_sample(&samples[i], names[i]);
}

/**
 * @brief Open audio.device without allocating a channel yet.
 * @return TRUE if it is open.
 */
static BOOL open_device(void)
{
    if (dev_open) return TRUE;
    if (!(port = CreateMsgPort())) return FALSE;
    alloc = (struct IOAudio *)CreateIORequest(port, sizeof(struct IOAudio));
    wr = (struct IOAudio *)CreateIORequest(port, sizeof(struct IOAudio));
    if (alloc && wr) {
        alloc->ioa_Request.io_Message.mn_Node.ln_Pri = SOUND_PRI;
        alloc->ioa_Data = NULL;
        alloc->ioa_Length = 0;                      /* no channel at OpenDevice() */
        if (OpenDevice((STRPTR)AUDIONAME, 0, (struct IORequest *)alloc, 0) == 0) {
            dev_open = TRUE;
            return TRUE;
        }
    }
    if (wr) DeleteIORequest((struct IORequest *)wr);
    if (alloc) DeleteIORequest((struct IORequest *)alloc);
    DeleteMsgPort(port);
    wr = alloc = NULL;
    port = NULL;
    return FALSE;
}

/** @brief Stop the sound playing and close the device (frees the channel). */
static void close_device(void)
{
    if (!dev_open) return;
    if (pending) {
        AbortIO((struct IORequest *)wr);
        WaitIO((struct IORequest *)wr);
        pending = FALSE;
    }
    CloseDevice((struct IORequest *)alloc);   /* gives the channel back */
    DeleteIORequest((struct IORequest *)wr);
    DeleteIORequest((struct IORequest *)alloc);
    DeleteMsgPort(port);
    wr = alloc = NULL;
    port = NULL;
    dev_open = allocated = FALSE;
}

/**
 * @brief Allocate any one channel, without waiting.
 * @return TRUE if one is ours.
 */
static BOOL allocate(void)
{
    static UBYTE map[] = { 1, 2, 4, 8 };
    if (allocated) return TRUE;
    alloc->ioa_Request.io_Command = ADCMD_ALLOCATE;
    alloc->ioa_Request.io_Flags = ADIOF_NOWAIT;
    alloc->ioa_Request.io_Message.mn_Node.ln_Pri = SOUND_PRI;
    alloc->ioa_Data = map;
    alloc->ioa_Length = sizeof(map);
    allocated = DoIO((struct IORequest *)alloc) == 0;
    return allocated;
}

void sound_enable(BOOL on)
{
    enabled = on;
    if (on) load_all();
    else close_device();
}

void sound_play(int id)
{
    struct Sample *s;

    if (!enabled || id < 0 || id >= SND_COUNT || !(s = &samples[id])->file) return;
    if (!open_device()) return;
    if (pending) {
        BOOL aborted = !CheckIO((struct IORequest *)wr);
        if (aborted) AbortIO((struct IORequest *)wr);
        WaitIO((struct IORequest *)wr);
        pending = FALSE;
        if (wr->ioa_Request.io_Error == ADIOERR_NOALLOCATION) allocated = FALSE;   /* stolen */
        play_guard(aborted);
    }
    if (!allocate()) return;
    wr->ioa_Request.io_Device = alloc->ioa_Request.io_Device;
    wr->ioa_Request.io_Unit = alloc->ioa_Request.io_Unit;
    wr->ioa_Request.io_Message.mn_Node.ln_Pri = SOUND_PRI;
    wr->ioa_AllocKey = alloc->ioa_AllocKey;
    wr->ioa_Request.io_Command = CMD_WRITE;
    wr->ioa_Request.io_Flags = ADIOF_PERVOL;
    wr->ioa_Data = (UBYTE *)s->data;
    wr->ioa_Length = s->len;
    wr->ioa_Period = s->period;
    wr->ioa_Volume = SOUND_VOLUME;
    wr->ioa_Cycles = 1;
    BeginIO((struct IORequest *)wr);
    pending = TRUE;
    /* its length in ticks, rounded up, and one tick to spare */
    {
        ULONG clock = SysBase->ex_EClockFrequency * 5;
        end_tick = ticks() + (s->len * s->period) / (clock / TICKS_PER_SECOND) + 2;
    }
}

void sound_close(void)
{
    int i;
    close_device();
    enabled = FALSE;
    for (i = 0; i < SND_COUNT; i++) {
        if (samples[i].file) FreeVec(samples[i].file);
        samples[i].file = NULL;
    }
    loaded = FALSE;
}
