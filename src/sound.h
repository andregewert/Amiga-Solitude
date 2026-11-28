/**
 * @file sound.h
 * @brief Sound effects: short 8SVX samples from PROGDIR:Sounds, played on
 *        one Paula channel with audio.device.
 *
 * Optional in every way: without audio.device, a free channel or a file
 * the program simply stays silent. The channel is held at a low priority,
 * so any other program that wants it takes it away.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef SOUND_H
#define SOUND_H

#include <exec/types.h>

/** The sound effects (files PROGDIR:Sounds/\<name\>.8svx). */
enum SoundId {
    SND_PICK,           /**< Pick: cards taken up (drag or selection) */
    SND_PLACE,          /**< Place: cards put on a pile, undo and redo */
    SND_FOUNDATION,     /**< Foundation: cards on a foundation (Pairs: removed) */
    SND_DEAL,           /**< Deal: the stock deals one card */
    SND_DEALMANY,       /**< DealMany: the stock deals several cards or is turned over */
    SND_SHUFFLE,        /**< Shuffle: a new deal (Gaps: a reshuffle) */
    SND_WIN,            /**< Win: the game is won */
    SND_COUNT           /**< number of sounds */
};

/**
 * @brief Switch the sounds on or off.
 *
 * On loads the samples (once) and opens audio.device; off stops a sound
 * that is playing and gives the channel back, the samples stay loaded.
 *
 * @param on TRUE for sounds.
 */
void sound_enable(BOOL on);

/**
 * @brief Play a sound, if sounds are on.
 *
 * Does not wait: a sound still playing is cut off by the new one, so
 * quick moves one after another (auto-move) give a short tick each.
 *
 * @param id #SoundId.
 */
void sound_play(int id);

/** @brief Stop the sound, close audio.device and free the samples. */
void sound_close(void);

#endif
