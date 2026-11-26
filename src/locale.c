/**
 * @file locale.c
 * @brief Translations through locale.library, string formatting.
 *
 * The built-in strings are English (src/strings.h, made from
 * catalogs/Solitaire.cd). OpenCatalog() looks for Solitaire.catalog in
 * PROGDIR:Catalogs/\<language\>/ and LOCALE:Catalogs/\<language\>/.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <exec/types.h>
#include <libraries/locale.h>

#include <proto/exec.h>
#include <proto/locale.h>

/** Makes strings.h define the built-in strings here. */
#define SOLITAIRE_STRINGS
#include "solitaire.h"

/** Catalog version: raise it with the .ct files when strings are removed or reordered. */
#define CATALOG_VERSION 1

/** locale.library, opened by locale_open() (initialised: no auto-open). */
struct LocaleBase *LocaleBase = NULL;

/** The catalog, NULL for the built-in strings. */
static struct Catalog *catalog;

void locale_open(void)
{
    if (!(LocaleBase = (struct LocaleBase *)OpenLibrary((STRPTR)"locale.library", 38))) return;
    catalog = OpenCatalog(NULL, (STRPTR)"Solitaire.catalog",
                          OC_BuiltInLanguage, (ULONG)"english",
                          OC_Version, CATALOG_VERSION,
                          TAG_DONE);
}

const char *locale_language(void)
{
    return catalog && catalog->cat_Language ? (const char *)catalog->cat_Language : "english";
}

void locale_close(void)
{
    if (LocaleBase) {
        CloseCatalog(catalog);
        CloseLibrary((struct Library *)LocaleBase);
    }
    catalog = NULL;
    LocaleBase = NULL;
}

const char *S(LONG id)
{
    const char *builtin = id >= 0 && id < MSG_COUNT ? msg_builtin[id] : "";
    if (!catalog) return builtin;
    return (const char *)GetCatalogStr(catalog, id, (STRPTR)builtin);
}

void str_format(char *out, LONG size, const char *fmt, const LONG *args)
{
    LONG k = 0;
    while (*fmt && k < size - 1) {
        if (*fmt != '%') {
            out[k++] = *fmt++;
            continue;
        }
        fmt++;
        if (*fmt == 's') {
            const char *s = (const char *)*args++;
            fmt++;
            while (s && *s && k < size - 1) out[k++] = *s++;
        } else if (*fmt == 'l' || *fmt == 'd') {
            char digits[12];
            LONG v = *args++, d = 0;
            ULONG u = v < 0 ? -v : v;
            if (*fmt == 'l') fmt++;
            if (*fmt == 'd') fmt++;
            do digits[d++] = '0' + u % 10; while ((u /= 10) && d < 11);
            if (v < 0 && k < size - 1) out[k++] = '-';
            while (d && k < size - 1) out[k++] = digits[--d];
        } else if (*fmt) {
            out[k++] = *fmt++;
        }
    }
    out[k] = 0;
}
