/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What a module says of itself. The names of its samples are often where its
 * author wrote a message, so they are shown one below the other, as they
 * were written. */
#include "module.h"

static bool write_song(char *text, size_t size)
{
    char title[TITLE_SIZE];

    text[0] = '\0';
    clean_text(title, sizeof(title), module->songname ? module->songname : "",
               TITLE_SIZE, false);
    if (title[0])
        add_text(text, size, "%s\n", title);
    if (module->modtype)
        add_text(text, size, "%s\n", module->modtype);
    add_count(text, size, TUNES_CHANNELS, module->numchn);
    add_text(text, size, "\n");
    add_counts(text, size, TUNES_POSITIONS_AND_PATTERNS,
               TUNES_POSITIONS, module->numpos,
               TUNES_PATTERNS, module->numpat);
    add_text(text, size, "\n");
    if (module->flags & UF_INST) {
        add_count(text, size, TUNES_INSTRUMENTS, module->numins);
        add_text(text, size, "\n");
    }
    add_count(text, size, TUNES_SAMPLES, module->numsmp);
    return true;
}

/* true: at least one has a name */
static bool write_names(char *text, size_t size, int count,
                        const char *(*name_of)(int index))
{
    bool any = false;
    char name[64];

    text[0] = '\0';
    for (int i = 0; i < count; i++) {
        const char *raw = name_of(i);

        clean_text(name, sizeof(name), raw ? raw : "", sizeof(name), false);
        any = any || name[0];
        add_text(text, size, i ? "\n%02d  %s" : "%02d  %s", i + 1, name);
    }
    return any;
}

static const char *sample_name(int index)
{
    return module->samples[index].samplename;
}

static const char *instrument_name(int index)
{
    return module->instruments[index].insname;
}

static bool write_samples(char *text, size_t size)
{
    return module->samples &&
           write_names(text, size, module->numsmp, sample_name);
}

static bool write_instruments(char *text, size_t size)
{
    return (module->flags & UF_INST) && module->instruments &&
           write_names(text, size, module->numins, instrument_name);
}

static bool write_message(char *text, size_t size)
{
    if (!module->comment)
        return false;
    clean_text(text, size, module->comment, size, true);
    return text[0] != '\0';
}

const struct text_page module_pages[] = {
    { TUNES_PAGE_SONG, write_song },
    { TUNES_PAGE_SAMPLES, write_samples },
    { TUNES_PAGE_INSTRUMENTS, write_instruments },
    { TUNES_PAGE_TEXT, write_message },
};
const int module_page_count = ARRAYLEN(module_pages);
