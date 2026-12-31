/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stddef.h>
#include "tempo_file.h"

#define FIXED_ONE   65536               /* 16.16 */
#define MAX_TOKENS  5
#define MAX_BARS    100000
#define MAX_GAIN    (4 * FULL_GAIN)

const char default_pattern[MAX_BEATS + 1] =
    "Xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx";

/* ---- characters and numbers ---- */

static bool is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static bool is_digit(char c)
{
    return c >= '0' && c <= '9';
}

static char *find(char *text, char wanted)
{
    for (; *text; text++)
        if (*text == wanted)
            return text;
    return NULL;
}

/* The number at *text, which moves past it; -1: there is none. Too large a
 * number gives `max`. */
static int read_number(const char **text, int max)
{
    int number = 0;

    if (!is_digit(**text))
        return -1;
    for (; is_digit(**text); (*text)++) {
        number = number * 10 + (**text - '0');
        if (number > max)
            number = max;
    }
    return number;
}

/* The same with a fraction, in 16.16 */
static int64_t read_fraction(const char **text, int max)
{
    int whole = read_number(text, max);
    int64_t value = (int64_t)(whole < 0 ? 0 : whole) * FIXED_ONE;

    if (**text != '.')
        return whole < 0 ? -1 : value;
    (*text)++;
    if (whole < 0 && !is_digit(**text))
        return -1;
    for (int64_t digit = FIXED_ONE; is_digit(**text); (*text)++) {
        digit = digit / 10;
        value += (**text - '0') * digit;
    }
    return value;
}

/* ---- the fields of a line ---- */

static bool parse_meter(const char *token, struct part *part)
{
    int beats = read_number(&token, MAX_BEATS + 1);

    if (beats < 1 || beats > MAX_BEATS || *token++ != '/')
        return false;
    int unit = read_number(&token, 65);
    if (unit < 1 || unit > 64 || *token)
        return false;
    part->beats = beats;
    part->unit = unit;
    return true;
}

static bool is_tempo(int number)
{
    return number >= MIN_TEMPO && number <= MAX_TEMPO;
}

/* What follows the second tempo of "90-150": how much it changes in a bar,
 * without a sign, 16.16; -1: not understood */
static int64_t change_in_a_bar(const char *token, const struct part *part)
{
    int difference = part->end_tempo - part->tempo;
    char kind = *token++;

    if (kind == '\0') {
        if (part->bars == 0)
            return 0;
        difference = difference < 0 ? -difference : difference;
        return (int64_t)difference * FIXED_ONE / part->bars;
    }
    int64_t amount = read_fraction(&token, MAX_TEMPO);
    if (*token || amount < 0)
        return -1;
    if (kind == '*')
        return amount;
    /* bars for one more: a tiny number would be a jump */
    if (kind == '/' && amount >= FIXED_ONE / 1000)
        return (int64_t)FIXED_ONE * FIXED_ONE / amount;
    return -1;
}

static bool parse_tempo_change(const char *token, struct part *part)
{
    int end_tempo = read_number(&token, MAX_TEMPO + 1);

    if (!is_tempo(end_tempo))
        return false;
    part->end_tempo = end_tempo;

    int64_t in_a_bar = change_in_a_bar(token, part);
    if (in_a_bar < 0)
        return false;
    int64_t in_a_quarter = in_a_bar * part->unit / (4 * part->beats);
    if (in_a_quarter > INT32_MAX)
        in_a_quarter = INT32_MAX;
    part->acceleration = end_tempo < part->tempo ? -in_a_quarter
                                                 : in_a_quarter;
    return true;
}

/* A tempo for every beat of the part, from the start of the token */
static enum tempo_error parse_beat_tempos(struct track *track,
                                          const char *token,
                                          struct part *part)
{
    int64_t count = (int64_t)part->beats * part->bars;
    uint16_t *tempos = &track->tempos[track->tempos_used];

    if (count == 0)
        return TEMPO_BAD_TEMPO;
    if (count > TRACK_TEMPOS - track->tempos_used)
        return TEMPO_TOO_LONG;
    for (int i = 0; i < count; i++) {
        int tempo = read_number(&token, MAX_TEMPO + 1);
        if (!is_tempo(tempo) || (*token != ',' && i + 1 < count))
            return TEMPO_BAD_TEMPO;
        tempos[i] = tempo;
        token++;
    }
    track->tempos_used += count;
    part->beat_tempos = tempos;
    return TEMPO_OK;
}

static enum tempo_error parse_tempo(struct track *track, const char *token,
                                    struct part *part)
{
    const char *start = token;
    int tempo = read_number(&token, MAX_TEMPO + 1);

    if (!is_tempo(tempo))
        return TEMPO_BAD_TEMPO;
    part->tempo = part->end_tempo = tempo;
    if (*token == '\0')
        return TEMPO_OK;
    if (*token == ',')
        return parse_beat_tempos(track, start, part);
    if (*token == '-' && parse_tempo_change(token + 1, part))
        return TEMPO_OK;
    return TEMPO_BAD_TEMPO;
}

static bool is_pattern(const char *token)
{
    for (; *token; token++)
        if (*token != BEAT_ACCENT && *token != BEAT_NORMAL &&
            *token != BEAT_SILENT)
            return false;
    return true;
}

static bool parse_volume(const char *token, struct part *part)
{
    int64_t factor = read_fraction(&token, MAX_GAIN / FULL_GAIN);

    if (factor < 0 || *token)
        return false;
    int64_t gain = (factor * FULL_GAIN + FIXED_ONE / 2) / FIXED_ONE;
    part->gain = gain > MAX_GAIN ? MAX_GAIN : gain;
    return true;
}

/* ---- text that is kept ---- */

static int text_length(const char *text)
{
    int length = 0;

    while (text[length])
        length++;
    return length;
}

/* NULL: no room */
static const char *keep_text(struct track *track, const char *text)
{
    int size = text_length(text) + 1;
    char *copy = &track->text[track->text_used];

    if (size > TRACK_TEXT - track->text_used)
        return NULL;
    for (int i = 0; i < size; i++)
        copy[i] = text[i];
    track->text_used += size;
    return copy;
}

/* ---- a line ---- */

/* Cut a line into words up to a comment; returns how many there are */
static int split_line(char *line, char *tokens[MAX_TOKENS])
{
    int count = 0;

    while (count < MAX_TOKENS) {
        while (is_space(*line))
            *line++ = '\0';
        if (*line == '\0' || *line == '#')
            break;
        tokens[count++] = line;
        while (*line && !is_space(*line))
            line++;
    }
    *line = '\0';
    return count;
}

static enum tempo_error parse_pattern(struct track *track, const char *token,
                                      struct part *part)
{
    if (text_length(token) != part->beats)
        return TEMPO_BAD_PATTERN;
    part->pattern = keep_text(track, token);
    return part->pattern ? TEMPO_OK : TEMPO_TOO_LONG;
}

/* The fields after the bars. The meter comes first because the others depend
 * on it; it and the pattern are known by their form. */
static enum tempo_error parse_fields(struct track *track, char **tokens,
                                     int count, struct part *part)
{
    enum tempo_error error;
    int next = 0;

    if (find(tokens[0], '/') && !find(tokens[0], '-')) {
        if (!parse_meter(tokens[next++], part))
            return TEMPO_BAD_METER;
    }
    if (next == count)
        return TEMPO_MISSING;
    error = parse_tempo(track, tokens[next++], part);
    if (error == TEMPO_OK && next < count && is_pattern(tokens[next]))
        error = parse_pattern(track, tokens[next++], part);
    if (error == TEMPO_OK && next < count &&
        !parse_volume(tokens[next], part))
        error = TEMPO_BAD_VOLUME;
    return error;
}

static char *cut_label(char **line)
{
    char *label = *line, *colon = find(*line, ':');
    char *comment = find(*line, '#');

    if (!colon || (comment && comment < colon))
        return NULL;
    *colon = '\0';
    *line = colon + 1;
    return label;
}

static enum tempo_error parse_line(struct track *track, char *line)
{
    struct part part = {
        .label = "", .beats = 4, .unit = 4, .tempo_unit = 4,
        .gain = FULL_GAIN, .pattern = default_pattern,
    };
    char *tokens[MAX_TOKENS];
    char *label = cut_label(&line);
    int count = split_line(line, tokens);

    if (count == 0 && !label)
        return TEMPO_OK;                /* nothing on this line */
    if (count < 2)
        return TEMPO_MISSING;
    const char *bars_text = tokens[0];
    int bars = read_number(&bars_text, MAX_BARS);
    if (bars < 0 || *bars_text)
        return TEMPO_MISSING;
    part.bars = bars;
    if (track->part_count == MAX_PARTS)
        return TEMPO_TOO_LONG;
    if (label && !(part.label = keep_text(track, label)))
        return TEMPO_TOO_LONG;

    enum tempo_error error = parse_fields(track, tokens + 1, count - 1, &part);
    if (error == TEMPO_OK)
        track->parts[track->part_count++] = part;
    return error;
}

void track_add_line(struct track *track, char *line, int line_number)
{
    int text_used = track->text_used, tempos_used = track->tempos_used;

    while (is_space(*line))
        line++;
    enum tempo_error error = parse_line(track, line);
    if (error == TEMPO_OK)
        return;
    track->text_used = text_used;
    track->tempos_used = tempos_used;
    if (track->error_count++ == 0) {
        track->first_error = error;
        track->first_error_line = line_number;
    }
}

void track_clear(struct track *track)
{
    track->part_count = 0;
    track->first_error = TEMPO_OK;
    track->error_count = 0;
    track->text_used = 0;
    track->tempos_used = 0;
}
