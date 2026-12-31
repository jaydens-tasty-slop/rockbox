/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A language's file: what the tool writes the player reads, and nothing that
 * is damaged, cut or of other texts is used. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sample.h"
#include "ui_plural.h"

#define ENOUGH 4096
#define SAMPLE_COUNT (sample_texts.count)

static int failures;

static void check(bool right, const char *what)
{
    if (!right) {
        failures++;
        printf("FAILED %s\n", what);
    }
}

/* ---- a good file ---- */

static void check_text(const struct ui_texts_part *part, int id,
                       const char *wanted)
{
    const char *text = ui_texts_part_text(part, sample_index(id));

    if (wanted)
        check(text && !strcmp(text, wanted), wanted);
    else
        check(!text, "a text that is as in English is left out");
}

static void check_good_file(void)
{
    struct sample_file file = sample_load();
    const struct ui_texts_part *part = sample_read(&file, ENOUGH);

    check(part != NULL, "the tool's file is read");
    if (!part)
        return;
    check(part->count == SAMPLE_COUNT, "count");
    check(part->plural_rule == PLURAL_ONE_OTHER, "German's plural rule");
    check_text(part, SAMPLE_PLAIN, "Los");
    check_text(part, SAMPLE_SAME, NULL);
    check_text(part, SAMPLE_MISSING, NULL);
    check_text(part, SAMPLE_FORMAT, "%d von %s");
    check_text(part, SAMPLE_PERCENT, "%d%% von 100");
    check_text(part, SAMPLE_VALUES, "Von {2} das {1}.");
    check_text(part, SAMPLE_UMLAUT, "\xc3\x9c" "ber");
    check_text(part, SAMPLE_LAPS_ONE, "%d Runde");
    check_text(part, SAMPLE_LAPS_FEW, "%d Runden");
    check_text(part, SAMPLE_LAPS_OTHER, "%d Runden");
}

static void check_memory(void)
{
    struct sample_file file = sample_load();
    size_t needed = file.size - sizeof(struct ui_texts_file_header) -
                    sizeof(struct ui_texts_place);

    check(sample_read(&file, needed) != NULL, "just enough memory");
    check(!sample_read(&file, needed - 1), "a byte too little memory");
    check(!sample_read(&file, 0), "no memory");
}

/* ---- damage ---- */

static void check_cut_files(void)
{
    struct sample_file file = sample_load();

    while (file.size-- > 0)
        check(!sample_read(&file, ENOUGH), "a cut file");
}

/* Only the version, the number of apps, and the key and place in the index
 * can be changed without the checksum: none of that may be used either */
static void check_changed_bytes(void)
{
    const struct sample_file good = sample_load();

    for (size_t i = 0; i < good.size; i++) {
        struct sample_file file = good;
        file.bytes[i] ^= 0x11;
        const struct ui_texts_part *part = sample_read(&file, ENOUGH);
        check(!part || sample_texts_are_inside(part), "a changed byte");
        check(!part || (i >= 6 && i < 8), "a changed byte is noticed");
    }
}

/* A change that a wrong tool or a joker could make, with a right checksum */
enum change {
    OTHER_KEY, OTHER_COUNT, NO_SUCH_RULE, NO_NUL_AT_END, OFFSET_BEYOND,
    NO_TEXT_BYTES, TOO_MANY_TEXT_BYTES, CHANGES
};

static void make_change(struct sample_file *file, enum change change)
{
    struct ui_texts_part *part = sample_part(file);

    switch (change) {
    case OTHER_KEY:
        part->key++;
        break;
    case OTHER_COUNT:
        part->count--;
        break;
    case NO_SUCH_RULE:
        part->plural_rule = PLURAL_RULES;
        break;
    case NO_NUL_AT_END:
        file->bytes[file->size - 1] = 'x';
        break;
    case OFFSET_BEYOND:
        part->offsets[0] = part->text_bytes;
        break;
    case NO_TEXT_BYTES:
        part->text_bytes = 0;
        break;
    default:
        part->text_bytes++;
        break;
    }
}

static void check_wrong_parts(void)
{
    for (enum change change = 0; change < CHANGES; change++) {
        struct sample_file file = sample_load();
        char what[32];

        make_change(&file, change);
        sample_seal(&file);
        snprintf(what, sizeof(what), "wrong part %d", change);
        check(!sample_read(&file, ENOUGH), what);
    }
}

/* ---- conversions ---- */

/* The text put in place of one as long or longer */
static bool is_used(int id, const char *text)
{
    struct sample_file file = sample_load();
    struct ui_texts_part *part = sample_part(&file);
    char *place = (char *)ui_texts_part_text(part, sample_index(id));

    strcpy(place, text);
    sample_seal(&file);
    return sample_read(&file, ENOUGH) != NULL;
}

static void check_conversions(void)
{
    static const char *const wrong[] = {
        "%s von %d", "%d %d", "%d", "%d %s %s", "%s", "kein", "%ld %s",
        "%d %s %", "%5d %s", "%d %n", "%d %%", "%*d %s", "",
    };

    for (size_t i = 0; i < sizeof(wrong) / sizeof(wrong[0]); i++)
        check(!is_used(SAMPLE_FORMAT, wrong[i]), wrong[i]);
    check(is_used(SAMPLE_FORMAT, "%d: %s"), "%d: %s");
    check(!is_used(SAMPLE_PERCENT, "%d% aus"), "%d% aus");
    check(is_used(SAMPLE_PERCENT, "%d%% da"), "%d%% da");
    /* never given to printf */
    check(is_used(SAMPLE_PLAIN, "5%"), "5%");
}

int main(void)
{
    check_good_file();
    check_memory();
    check_cut_files();
    check_changed_bytes();
    check_wrong_parts();
    check_conversions();
    printf("texts: %d failed\n", failures);
    return failures != 0;
}
