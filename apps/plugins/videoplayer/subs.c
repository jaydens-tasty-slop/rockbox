/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Video player captions. Text files are read a cue at a time and sought
 * by bisection, so they take no memory however long they are; a file's
 * own text track is read along with the video.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/
#include "plugin.h"
#include "subs.h"

#define MAX_FILES       4
#define FILE_NAME_LEN   80
#define CUE_TEXT        320
#define LINE_LEN        200
#define CUE_MS          3000    /* a track's cue that does not say */
#define READ_AHEAD      (64 * 1024)     /* past the video, in the file */

struct cue {
    bool valid;
    uint32_t start, end;
    char text[CUE_TEXT];
};

static struct movie *movie;
static const struct stream *video;
static int track_fd;
static int ntracks;
static int8_t tracks[MAX_TRACKS];       /* choice -> movie track */
static char folder[MAX_PATH];
static int nfiles;
static char files[MAX_FILES][FILE_NAME_LEN];
static int base_len;                    /* of the movie's name, w/o suffix */
static int selected = -1;
static int file_fd = -1;
static struct stream text_stream;
static struct cue cues[2];
static struct cue *current = &cues[0], *upcoming = &cues[1];

/* ---- cue text ---- */

static bool valid_utf8(const unsigned char *text)
{
    while (*text)
    {
        int more = *text < 0x80 ? 0 : (*text & 0xe0) == 0xc0 ? 1 :
                (*text & 0xf0) == 0xe0 ? 2 : (*text & 0xf8) == 0xf0 ? 3 : -1;
        if (more < 0)
            return false;
        text++;
        while (more--)
            if ((*text++ & 0xc0) != 0x80)
                return false;
    }
    return true;
}

static const struct { const char *name; char c; } entities[] = {
    { "amp;", '&' }, { "lt;", '<' }, { "gt;", '>' }, { "quot;", '"' },
    { "apos;", '\'' }, { "#39;", '\'' }, { "nbsp;", ' ' },
};

/* What `next` starts with that is not plain text: a tag (SRT, VTT) or an
 * override (ASS), an entity, an ASS escape. Returns its length, 0 if there is
 * none; *letter: what it stands for, 0: nothing. */
static int markup(const char *next, char *letter)
{
    *letter = '\0';
    if (*next == '<' || *next == '{')
    {
        const char *close = rb->strchr(next, *next == '<' ? '>' : '}');
        return close ? close + 1 - next : 0;
    }
    if (*next == '\\' && (next[1] == 'N' || next[1] == 'n' || next[1] == 'h'))
    {
        *letter = next[1] == 'h' ? ' ' : '\n';
        return 2;
    }
    for (unsigned i = 0; *next == '&' && i < ARRAYLEN(entities); i++)
    {
        const int len = rb->strlen(entities[i].name);
        if (!rb->strncmp(next + 1, entities[i].name, len))
        {
            *letter = entities[i].c;
            return len + 1;
        }
    }
    return 0;
}

/* A Windows-1252 letter above ASCII as UTF-8. Returns the end of it. */
static char *add_latin(char *end, unsigned char letter)
{
    static const char cp1252[] = "\x91'\x92'\x93\"\x94\"\x96-\x97-";
    const char *match = rb->strchr(cp1252, letter);

    if (match)
        *end++ = match[1];
    else if (letter >= 0xa0)
        end = (char *)rb->utf8encode(letter, (unsigned char *)end);
    return end;
}

/* Add a line of text to the cue: markup dropped or decoded, and
 * Windows-1252 made UTF-8 if it is not UTF-8 already */
static void cue_add(struct cue *cue, const char *line)
{
    const bool is_latin = !valid_utf8((const unsigned char *)line);
    char *end = cue->text + rb->strlen(cue->text);

    if (end > cue->text && end < cue->text + CUE_TEXT - 1)
        *end++ = '\n';
    while (*line && end < cue->text + CUE_TEXT - 4)
    {
        char letter;
        const int len = markup(line, &letter);
        if (len)
        {
            line += len;
            if (letter)
                *end++ = letter;
        }
        else if (is_latin && (unsigned char)*line >= 0x80)
            end = add_latin(end, *line++);
        else
            *end++ = *line++;
    }
    *end = '\0';
}

/* ---- text files ---- */

/* [hh:]mm:ss[,.]mmm */
static bool parse_time(const char **text, uint32_t *ms)
{
    const char *next = *text;
    uint32_t part[3];
    int parts = 0, digits = 0;
    uint32_t fraction = 0;

    while (*next == ' ' || *next == '\t')
        next++;
    for (;;)
    {
        if (*next < '0' || *next > '9')
            return false;
        uint32_t number = 0;
        while (*next >= '0' && *next <= '9')
            number = number * 10 + (*next++ - '0');
        part[parts++] = number;
        if (*next != ':' || parts == 3)
            break;
        next++;
    }
    if (parts < 2)
        return false;
    if (*next == ',' || *next == '.')
    {
        for (next++; *next >= '0' && *next <= '9'; next++)
            if (digits < 3)
            {
                fraction = fraction * 10 + (*next - '0');
                digits++;
            }
    }
    for (; digits < 3; digits++)
        fraction *= 10;
    uint32_t seconds = parts == 3 ? part[0] * 3600 + part[1] * 60 + part[2]
                          : part[0] * 60 + part[1];
    *ms = seconds * 1000 + fraction;
    *text = next;
    return true;
}

/* A "start --> end" line */
static bool timing_line(const char *line, uint32_t *start, uint32_t *end)
{
    const char *arrow = rb->strstr(line, "-->");
    const char *next = line;
    if (!arrow || !parse_time(&next, start))
        return false;
    next = arrow + 3;
    return parse_time(&next, end);
}

static bool file_cue(struct cue *cue)
{
    char line[LINE_LEN];

    cue->valid = false;
    do
        if (rb->read_line(file_fd, line, sizeof(line)) <= 0)
            return false;
    while (!timing_line(line, &cue->start, &cue->end));
    cue->text[0] = '\0';
    while (rb->read_line(file_fd, line, sizeof(line)) > 0)
    {
        const char *text = line;
        while (*text == ' ' || *text == '\t')
            text++;
        if (!*text)
            break;
        cue_add(cue, line);
    }
    cue->valid = true;
    return true;
}

/* To pos, then the start of the next line */
static void file_to(off_t pos)
{
    char line[LINE_LEN];
    rb->lseek(file_fd, pos, SEEK_SET);
    if (pos)
        rb->read_line(file_fd, line, sizeof(line));
}

/* The start of the first cue after pos */
static bool start_after(off_t pos, uint32_t *ms)
{
    char line[LINE_LEN];
    uint32_t end;

    file_to(pos);
    for (int i = 0; i < 32; i++)
    {
        if (rb->read_line(file_fd, line, sizeof(line)) <= 0)
            return false;
        if (timing_line(line, ms, &end))
            return true;
    }
    return false;
}

static void file_seek(uint32_t ms)
{
    off_t low = 0, high = rb->ffilesize(file_fd);

    /* lo: the first cue after it starts no later than ms */
    while (high - low > 2048)
    {
        off_t mid = low + (high - low) / 2;
        uint32_t start;
        if (start_after(mid, &start) && start <= ms)
            low = mid;
        else
            high = mid;
    }
    file_to(low);
    current->valid = false;
    while (file_cue(upcoming) && upcoming->start <= ms)
    {
        struct cue *was = current;
        current = upcoming;
        upcoming = was;
    }
}

/* ---- the movie's own tracks ---- */

/* The text in a packet's data (len bytes, then a 0), NULL if there is none */
static char *packet_text(char *data, int32_t len)
{
    switch (movie->tracks[text_stream.track].text)
    {
    case SC_TX3G:   /* a 16-bit length first */
        if (len < 2)
            return NULL;
        data[MIN(len, 2 + demux_rd16be((uint8_t *)data))] = '\0';
        return data + 2;
    case SC_ASS:    /* ReadOrder, Layer, Style, Name, MarginL, MarginR,
                       MarginV, Effect, Text */
        for (int i = 0; i < 8 && data; i++)
        {
            data = rb->strchr(data, ',');
            if (data)
                data++;
        }
        return data;
    default:
        return data;
    }
}

static bool track_cue(struct cue *cue)
{
    char data[CUE_TEXT];
    struct packet packet;

    cue->valid = false;
    text_stream.limit = movie->ops->tell(video) + READ_AHEAD;
    while (movie->ops->next(movie, &text_stream, &packet))
    {
        const int32_t len = demux_read(&text_stream, data,
                                       MIN(packet.size, sizeof(data) - 1));
        demux_skip(&text_stream);
        if (len <= 0)
            continue;
        data[len] = '\0';
        char *text = packet_text(data, len);
        if (!text)
            continue;
        cue->start = packet.ms;
        cue->end = packet.ms + (packet.dur_ms ? packet.dur_ms : CUE_MS);
        cue->text[0] = '\0';
        /* a line at a time, for the encoding check */
        for (char *line = text, *next; line; line = next)
        {
            next = rb->strchr(line, '\n');
            if (next)
                *next++ = '\0';
            if (*line && *line != '\r')
                cue_add(cue, line);
        }
        cue->valid = true;
        return true;
    }
    return false;
}

/* ---- choices ---- */

static bool is_text_file(const char *name)
{
    const char *dot = rb->strrchr(name, '.');
    return dot && (!rb->strcasecmp(dot, ".srt") ||
                   !rb->strcasecmp(dot, ".vtt"));
}

void subs_init(struct movie *its_movie, const struct stream *video_stream,
               const char *path, int fd)
{
    movie = its_movie;
    video = video_stream;
    track_fd = fd;
    selected = -1;
    ntracks = nfiles = 0;
    for (int i = 0; i < movie->ntracks && ntracks < MAX_TRACKS; i++)
        if (movie->tracks[i].type == TRACK_TEXT &&
            movie->tracks[i].supported)
            tracks[ntracks++] = i;

    /* name.srt, name.en.srt, name.vtt .. */
    const char *slash = rb->strrchr(path, '/');
    const char *name = slash ? slash + 1 : path;
    const char *dot = rb->strrchr(name, '.');
    base_len = dot ? dot - name : (int)rb->strlen(name);
    rb->strlcpy(folder, path, MIN((size_t)(name - path) + 1, sizeof(folder)));
    DIR *entries = rb->opendir(*folder ? folder : "/");
    if (!entries)
        return;
    struct dirent *entry;
    while (nfiles < MAX_FILES && (entry = rb->readdir(entries)))
    {
        if (!rb->strncasecmp(entry->d_name, name, base_len) &&
            entry->d_name[base_len] == '.' && is_text_file(entry->d_name) &&
            rb->strlen(entry->d_name) < FILE_NAME_LEN)
            rb->strlcpy(files[nfiles++], entry->d_name, FILE_NAME_LEN);
    }
    rb->closedir(entries);
}

void subs_close(void)
{
    if (file_fd >= 0)
        rb->close(file_fd);
    file_fd = -1;
    selected = -1;
}

int subs_count(void)
{
    return ntracks + nfiles;
}

void subs_label(int choice, char *buf, size_t size)
{
    if (choice < ntracks)
    {
        demux_track_label(&movie->tracks[tracks[choice]], buf, size);
        if (!*buf)
            rb->snprintf(buf, size, "Track %d", choice + 1);
        return;
    }
    /* name.en.srt: "en"; name.srt: "SRT" */
    const char *name = files[choice - ntracks];
    const char *ext = rb->strrchr(name, '.');
    int len = ext - (name + base_len + 1);
    if (len > 0)
        rb->snprintf(buf, size, "%.*s", len, name + base_len + 1);
    else
    {
        rb->snprintf(buf, size, "%s", ext + 1);
        for (char *letter = buf; *letter; letter++)
            if (*letter >= 'a' && *letter <= 'z')
                *letter -= 'a' - 'A';
    }
}

int subs_default(void)
{
    for (int i = 0; i < ntracks; i++)
        if (movie->tracks[tracks[i]].is_default)
            return i;
    /* a file next to the movie, else its first track */
    return nfiles ? ntracks : ntracks ? 0 : -1;
}

int subs_selected(void)
{
    return selected;
}

void subs_select(int choice, uint32_t ms)
{
    char path[MAX_PATH];

    subs_close();
    if (choice < 0 || choice >= subs_count())
        return;
    if (choice < ntracks)
        demux_stream_init(movie, &text_stream, track_fd, tracks[choice]);
    else
    {
        rb->snprintf(path, sizeof(path), "%s%s", folder,
                     files[choice - ntracks]);
        file_fd = rb->open(path, O_RDONLY);
        if (file_fd < 0)
            return;
    }
    selected = choice;
    if (choice < ntracks)
    {
        uint32_t at;
        movie->ops->seek(movie, NULL, NULL, &text_stream, ms, &at);
    }
    subs_seek(ms);
}

struct stream *subs_stream(void)
{
    return selected >= 0 && selected < ntracks ? &text_stream : NULL;
}

void subs_seek(uint32_t ms)
{
    current->valid = upcoming->valid = false;
    if (selected < 0)
        return;
    if (selected >= ntracks)
        file_seek(ms);
    else
    {
        /* the cues from about here on */
        while (track_cue(upcoming) && upcoming->end <= ms)
            ;
    }
}

const char *subs_at(uint32_t ms)
{
    if (selected < 0)
        return NULL;
    if (!upcoming->valid)
        selected < ntracks ? track_cue(upcoming) : file_cue(upcoming);
    while (upcoming->valid && upcoming->start <= ms)
    {
        struct cue *was = current;
        current = upcoming;
        upcoming = was;
        if (!(selected < ntracks ? track_cue(upcoming) : file_cue(upcoming)))
            upcoming->valid = false;
    }
    if (current->valid && ms >= current->start && ms < current->end &&
        current->text[0])
        return current->text;
    return NULL;
}
