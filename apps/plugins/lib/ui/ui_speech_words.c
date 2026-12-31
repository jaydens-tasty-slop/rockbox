/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A text as clips of Rockbox's voice file: numbers, times and dates in words,
 * phrases and words that english.lang has, and the rest spelled. The clips
 * wait here and go to the core a few at a time. */
#include "ui_internal.h"

#if UI_SPEECH
#include "lang.h"

/* The core keeps clips in a cache (32 KiB on the YP4) and drops the oldest
 * for the next, also one that still waits to be heard. So many always fit. */
#define CLIPS_AT_ONCE   8
#define CLIPS_A_NUMBER  3               /* "two hundred" "thirty" "four" */
#define START_TICKS     (HZ / 2)        /* until the first is surely heard */

#define MOST_WORDS      6               /* of a phrase */
#define MOST_SPELLED    40              /* letters of a text */
#define LARGEST_NUMBER  9999999         /* TALK_ID() has 24 bits */

#define MINUS_SIGN      "\xe2\x88\x92"

/* About half a minute; what is longer ends there */
static int32_t clips[80];
static int clip_count, next_clip;
static int given;                       /* clips the core has to say */
static long given_at;
static int spelled;
static bool is_foreign;                 /* spell all words */

static void add(int32_t clip)
{
    if (clip_count < (int)ARRAYLEN(clips))
        clips[clip_count++] = clip;
}

/* ---- words ---- */

unsigned ui_speech_hash(const char *text)
{
    unsigned hash = 2166136261u;

    while (*text)
        hash = (hash ^ (unsigned char)*text++) * 16777619u;
    return hash;
}

/* 20 bits of the words' hash, and an id, voice-only ones from 0x800 on */
#define CLIP(hash, id) \
    ((uint32_t)(hash) << 12 | ((id) > VOICEONLY_DELIMITER \
                               ? 0x800 + (id) - VOICEONLY_DELIMITER : (id)))
#ifdef HAVE_SPOKEN_WORDS
#define WORD(hash, id) CLIP(hash, id),
#else
#define WORD(hash, id)
#endif
static const uint32_t known[] = {
#include "ui_speech_clips.h"
};

/* The id of words with this hash, or -1 */
static int find_clip(unsigned hash)
{
    int low = 0, high = ARRAYLEN(known) - 1;

    hash >>= 12;
    while (low <= high) {
        int middle = (low + high) / 2;
        unsigned found = known[middle] >> 12;
        int id = known[middle] & 0xfff;

        if (found == hash)
            return id < 0x800 ? id : id - 0x800 + VOICEONLY_DELIMITER;
        if (found < hash)
            low = middle + 1;
        else
            high = middle - 1;
    }
    return -1;
}

static bool is_letter(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static bool is_digit(char c)
{
    return c >= '0' && c <= '9';
}

static bool is_in_word(char c)
{
    return is_letter(c) || is_digit(c) || c == '\'';
}

static char lower(char c)
{
    return c >= 'A' && c <= 'Z' ? c + 'a' - 'A' : c;
}

static void spell(const char *word, const char *end)
{
    int length = end - word;

    if (spelled > 0 && (spelled + length > MOST_SPELLED ||
                        clip_count + length > (int)ARRAYLEN(clips))) {
        spelled = MOST_SPELLED; /* half a word would say nothing */
        return;
    }
    for (; word < end && spelled < MOST_SPELLED; word++, spelled++) {
        if (is_letter(*word))
            add(VOICE_CHAR_A + lower(*word) - 'a');
        else if (is_digit(*word))
            add(VOICE_ZERO + *word - '0');
    }
    add(VOICE_PAUSE);
}

/* The clip of the longest phrase that `text` begins with, or -1. *after is
 * what comes after it. */
static int find_phrase(const char *text, const char **after)
{
    unsigned hash = 2166136261u;
    int phrase = -1;

    for (int words = 0; words < MOST_WORDS && is_letter(*text); words++) {
        for (; is_in_word(*text); text++)
            hash = (hash ^ (unsigned char)lower(*text)) * 16777619u;

        int clip = find_clip(hash);
        if (clip >= 0) {
            phrase = clip;
            *after = text;
        }
        if (*text != ' ' && *text != '-')
            break;
        text++;
        hash = (hash ^ ' ') * 16777619u;
    }
    return phrase;
}

/* A clip of Rockbox's own, whatever the text for it is in this language */
#define ID_MARK '\x1f'

const char *ui_speech_id(int id)
{
    static char marks[32][4];
    static unsigned next;
    char *mark = marks[next++ % ARRAYLEN(marks)];

    mark[0] = ID_MARK;
    mark[1] = 0x40 | id >> 6;
    mark[2] = 0x40 | (id & 0x3f);
    return mark;
}

/* Returns what comes after the mark, or NULL if it isn't a good one: a file's
 * name can have any bytes */
static const char *say_id(const char *text)
{
    if (text[0] != ID_MARK || (text[1] & 0xc0) != 0x40 ||
        (text[2] & 0xc0) != 0x40)
        return NULL;

    int id = (text[1] & 0x3f) << 6 | (text[2] & 0x3f);
    if (id >= LANG_LAST_INDEX_IN_ARRAY)
        return NULL;
    add(id);
    return text + 3;
}

/* A phrase, else one word, spelled. Returns what comes after it. */
static const char *say_words(const char *text)
{
    const char *after = text;
    int phrase = is_foreign ? -1 : find_phrase(text, &after);

    if (phrase >= 0) {
        add(phrase);
        return after;
    }
    while (is_in_word(*after) && !is_digit(*after))
        after++;                /* d20: "d", and then a number */
    spell(text, after);
    return after;
}

/* Signs, by the words for them, and one clip to say where english.lang has no
 * such words: "2 x 3" is soon said, "2 T I M E S 3" is not */
static const struct { char sign[4]; const char *words; int short_clip; }
signs[] = {
    { "%", "percent", VOICE_PERCENT }, { "=", "equals", 0 },
    { "#", "sharp", 0 }, { "&", "and", 0 }, { "^", "power", 0 },
    { "\xc3\x97", "times", VOICE_CHAR_X },
    { "\xc3\xb7", "divided by", VOICE_CHAR_SLASH },
    { "\xc2\xb1", "plus or minus", VOICE_PLUS },
    { "\xc2\xb0", "degrees", 0 }, { "\xc2\xb2", "squared", 0 },
    { "\xc2\xb3", "cubed", 0 }, { "\xce\xa9", "ohms", 0 },
    { "\xcf\x80", "pi", 0 }, { "\xe2\x88\x9a", "root", 0 },
    { MINUS_SIGN, "minus", VOICE_MINUS }, { "+", "plus", VOICE_PLUS },
};

static void say_phrase(const char *words, int short_clip)
{
    int clip = find_clip(ui_speech_hash(words));

    if (clip < 0)
        clip = short_clip;
    if (clip > 0)
        add(clip);
    else
        while (*words)
            words = *words == ' ' ? words + 1 : say_words(words);
}

/* Returns what comes after the sign, or NULL if it isn't one */
static const char *say_sign(const char *text)
{
    for (int i = 0; i < (int)ARRAYLEN(signs); i++) {
        int length = rb->strlen(signs[i].sign);

        if (rb->strncmp(text, signs[i].sign, length))
            continue;
        say_phrase(signs[i].words, signs[i].short_clip);
        return text + length;
    }
    return NULL;
}

/* ---- numbers, times and dates ---- */

static const char *skip_digits(const char *text)
{
    while (is_digit(*text))
        text++;
    return text;
}

/* `count` digits, then no other */
static bool has_digits(const char *text, int count)
{
    return skip_digits(text) == text + count;
}

static void say_digits(const char *text, const char *end)
{
    for (; text < end; text++)
        if (is_digit(*text))
            add(VOICE_ZERO + *text - '0');
}

static void say_value(int value, int unit)
{
    add(TALK_ID(value, unit));
}

/* 07: "oh seven" */
static void say_two_digits(int value)
{
    if (value < 10)
        add(VOICE_OH);
    say_value(value, UNIT_INT);
}

/* As talk_time() does. With a 12 hour clock AM or PM follows as text. */
static void say_time_of_day(int hour, int minute)
{
    bool is_24_hours = rb->global_settings->timeformat == 0;

    if (is_24_hours)
        say_two_digits(hour);
    else
        say_value(hour, UNIT_INT);
    if (minute > 0)
        say_two_digits(minute);
    else if (is_24_hours) {
        add(VOICE_HUNDRED);
        add(VOICE_HOURS);
    } else
        add(VOICE_OCLOCK);
}

static void say_length(int hours, int minutes, int seconds, const char *tenths)
{
    bool has_tenth = tenths[0] == '.' && is_digit(tenths[1]);

    if (hours)
        say_value(hours, UNIT_HOUR);
    if (minutes)
        say_value(minutes, UNIT_MIN);
    if (has_tenth)
        add(TALK_ID_DECIMAL(seconds * 10 + tenths[1] - '0', 1, UNIT_SEC));
    else if (seconds || (!hours && !minutes))
        say_value(seconds, UNIT_SEC);
}

/* 7:30, 1:07:30, 0:07.5 */
static const char *say_time(const char *text, bool of_day)
{
    int parts[3] = { 0, 0, 0 }, count = 0;

    while (count < 3) {
        parts[count++] = rb->atoi(text);
        text = skip_digits(text);
        if (text[0] != ':' || !has_digits(text + 1, 2))
            break;
        text++;
    }
    if (of_day)
        say_time_of_day(parts[0], parts[1]);
    else if (count == 3)
        say_length(parts[0], parts[1], parts[2], text);
    else
        say_length(0, parts[0], parts[1], text);
    return *text == '.' ? skip_digits(text + 1) : text;
}

/* 2026-12-23 */
static bool is_date(const char *text)
{
    return has_digits(text, 4) && text[4] == '-' && has_digits(text + 5, 2) &&
           text[7] == '-' && has_digits(text + 8, 2);
}

static const char *say_date(const char *text)
{
    int month = rb->atoi(text + 5);

    if (month >= 1 && month <= 12)
        add(LANG_MONTH_JANUARY + month - 1);
    say_value(rb->atoi(text + 8), UNIT_INT);
    say_value(rb->atoi(text), UNIT_DATEYEAR);
    return text + 10;
}

/* 5 min, 10s: with the word for it. 1st, 2nd and 3rd are just the numbers.
 * Returns what comes after it, or NULL. */
static const char *say_value_with_unit(int value, int decimals,
                                       const char *text)
{
    static const struct { char name[4]; signed char unit; } units[] = {
        { "min", UNIT_MIN }, { "h", UNIT_HOUR }, { "s", UNIT_SEC },
        { "sec", UNIT_SEC }, { "ms", UNIT_MS }, { "Hz", UNIT_HERTZ },
        { "kHz", UNIT_KHZ }, { "MB", UNIT_MB }, { "%", UNIT_PERCENT },
        { "st", UNIT_INT }, { "nd", UNIT_INT }, { "rd", UNIT_INT },
        { "th", UNIT_INT },
    };

    if (*text == ' ')
        text++;
    for (int i = 0; i < (int)ARRAYLEN(units); i++) {
        int length = rb->strlen(units[i].name);

        if (rb->strncmp(text, units[i].name, length) ||
            is_in_word(text[length]))
            continue;
        add(TALK_ID_DECIMAL(value, decimals, units[i].unit));
        return text + length;
    }
    return NULL;
}

/* `text` is ".5 MB" after an 11 */
static const char *say_decimal_with_unit(int value, const char *text)
{
    const char *end = text + 1;
    int decimals = 0;

    if (*text != '.')
        return NULL;
    for (; is_digit(*end) && value < LARGEST_NUMBER / 10; end++, decimals++)
        value = value * 10 + *end - '0';
    return decimals ? say_value_with_unit(value, decimals, end) : NULL;
}

/* 1234, 1,234 and 12.5; long ones and 007 by their digits */
static const char *say_plain_number(const char *text)
{
    const char *end = skip_digits(text), *after_unit;
    int value = rb->atoi(text);

    if (end - text > 7 || (*text == '0' && end - text > 1)) {
        say_digits(text, end);
    } else {
        while (end[0] == ',' && has_digits(end + 1, 3) &&
               value <= LARGEST_NUMBER / 1000) {
            value = value * 1000 + rb->atoi(end + 1);
            end += 4;
        }
        after_unit = say_value_with_unit(value, 0, end);
        if (!after_unit)
            after_unit = say_decimal_with_unit(value, end);
        if (after_unit)
            return after_unit;
        say_value(value, UNIT_INT);
    }
    if (end[0] == '.' && is_digit(end[1])) {
        text = end + 1;
        end = skip_digits(text);
        add(LANG_POINT);
        say_digits(text, end);
    }
    return end;
}

static const char *say_number(const char *text, bool of_day)
{
    const char *end = skip_digits(text);

    if (*end == ':' && has_digits(end + 1, 2))
        return say_time(text, of_day);
    if (is_date(text))
        return say_date(text);
    return say_plain_number(text);
}

/* ---- a text ---- */

/* Returns the number after a minus or a plus, or NULL */
static const char *say_plus_or_minus(const char *text)
{
    int length = *text == '-' || *text == '+' ? 1
               : !rb->strncmp(text, MINUS_SIGN, 3) ? 3 : 0;

    if (length == 0 || !is_digit(text[length]))
        return NULL;
    add(*text == '+' ? VOICE_PLUS : VOICE_MINUS);
    return text + length;
}

static const char *say_part(const char *text, bool of_day)
{
    const char *after;

    if (is_letter(*text))
        return say_words(text);
    if (is_digit(*text))
        return say_number(text, of_day);
    if ((after = say_id(text)) || (after = say_plus_or_minus(text)) ||
        (after = say_sign(text)))
        return after;
    if (*text == '/' && is_digit(text[1]))
        add(VOICE_CHAR_SLASH);
    else if (rb->strchr(".;\n", *text))
        add(VOICE_PAUSE);
    return text + 1;
}

/* For tools/ui_speech_log.py, which turns the ids into words */
static void log_clips(int first)
{
#ifdef SIMULATOR
    rb->debugf("app: clips");
    for (int i = first; i < clip_count; i++)
        rb->debugf(" %ld", (long)clips[i]);
    rb->debugf("\n");
#else
    (void)first;
#endif
}

/* Then 7:30 is a time of day: "23 December 7:30", "2026-12-23 07:30". What
 * comes after that is a length again: a video's. */
static bool has_date(int first)
{
    for (int i = first; i < clip_count; i++)
        if (clips[i] >= LANG_MONTH_JANUARY &&
            clips[i] < LANG_MONTH_JANUARY + 12)
            return true;
    return false;
}

static bool is_time(const char *text)
{
    return is_digit(*text) && *skip_digits(text) == ':';
}

void ui_speak(const char *text, bool of_day)
{
    int first = clip_count;
    int date_from = first;              /* a date after this has no time yet */

    spelled = 0;
    if (text[0] == '.' && !text[1])         /* a key, not a full stop */
        add(LANG_POINT);
    while (*text) {
        bool had_time = is_time(text);

        text = say_part(text, of_day || has_date(date_from));
        if (had_time)
            date_from = clip_count;
    }
    if (clip_count == first)
        return;
    add(VOICE_PAUSE);
    log_clips(first);
}

/* ---- to the core ---- */

static bool is_number(int32_t clip)
{
    return (uint32_t)clip >> DECIMAL_SHIFT;
}

static bool core_speaks(void)
{
    return TIME_BEFORE(*rb->current_tick, given_at + START_TICKS) ||
           rb->mixer_channel_status(PCM_MIXER_CHAN_VOICE) != CHANNEL_STOPPED;
}

bool ui_speech_goes_on(void)
{
    return ui_speech_is_on() && (clip_count > 0 || core_speaks());
}

/* May the core have another? It gets some, says them, and gets the next */
static bool is_core_ready(void)
{
    if (given < CLIPS_AT_ONCE)
        return true;
    if (core_speaks())
        return false;
    given = 0;
    return true;
}

static void give_clip(void)
{
    int32_t clip = clips[next_clip++];

    rb->talk_id(clip, true);
    given += is_number(clip) ? CLIPS_A_NUMBER : 1;
    given_at = *rb->current_tick;
    if (next_clip == clip_count)
        next_clip = clip_count = 0;
}

/* One at a time: reading it from the card takes some milliseconds, and a key
 * may be waiting */
void ui_speak_next(void)
{
    if (clip_count > 0 && is_core_ready())
        give_clip();
}

int ui_speak_wait(void)
{
    if (clip_count == 0)
        return -1;
    return given < CLIPS_AT_ONCE ? 0 : HZ / 20;
}

void ui_speak_now(const char *text)
{
    ui_speak_cut();
    ui_speak(text, false);
    while (clip_count > 0 && given < 2 * CLIPS_AT_ONCE)
        give_clip();
    next_clip = clip_count = 0;
}

void ui_speak_shown_now(const char *text)
{
    const char *spoken = ui_spoken_text(text);

    is_foreign = !spoken && ui_texts_are_translated();
    ui_speak_now(spoken ? spoken : text);
    is_foreign = false;
}

void ui_speak_cut(void)
{
    next_clip = clip_count = given = 0;
    if (ui_speech_is_on())
        rb->talk_shutup();
}

#endif /* UI_SPEECH */
