/**
 * @file solitude.h
 * @brief Declarations shared by the Amiga modules of Solitude.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef SOLITUDE_H
#define SOLITUDE_H

#include <exec/types.h>

#include "strings.h"

/** Program name. */
#define APPNAME "Solitude"

/** Version number, shown in the window and screen title (raised only for a release). */
#define VERSION_NUMBER "1.0"

/** Version with date, for $VER and the About requester. */
#define VERSION_TEXT VERSION_NUMBER " (27.11.2026)"

/**
 * @brief Open the catalog in the user's language (locale.c).
 *
 * Without locale.library or a catalog the built-in English strings are used.
 */
void locale_open(void);

/**
 * @brief Language of the strings in use, as locale.library names it.
 * @return "english" for the built-in strings, else the catalog's language.
 */
const char *locale_language(void);

/** @brief Close the catalog and locale.library. */
void locale_close(void);

/**
 * @brief A string in the user's language.
 * @param id MSG_... from strings.h.
 * @return The string; valid until locale_close().
 */
const char *S(LONG id);

/**
 * @brief Format a string with %s and %ld (also %%) like RawDoFmt().
 *
 * Without stdio, so the Workbench start needs no console.
 *
 * @param[out] out The result, always terminated.
 * @param size Size of out.
 * @param fmt The format.
 * @param args The arguments in order: strings as pointers, numbers as LONG.
 */
void str_format(char *out, LONG size, const char *fmt, const LONG *args);

#endif
