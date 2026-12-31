/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "usage.h"
#include "lib/folder_walk.h"
#include "lib/ui/ui_texts.h"
#include "plugintexts/playerinfo.h"

const char *usage_kind_name(enum usage_kind kind)
{
    static const ui_text_id names[KIND_COUNT] = {
        [KIND_MUSIC] = PLAYERINFO_MUSIC,
        [KIND_PICTURES] = PLAYERINFO_PICTURES,
        [KIND_THEMES] = PLAYERINFO_THEMES, [KIND_FONTS] = PLAYERINFO_FONTS,
        [KIND_ROCKBOX] = PLAYERINFO_ROCKBOX,
        [KIND_OTHER] = PLAYERINFO_OTHER,
    };

    return ui_tr(names[kind]);
}

static const char *const format_names[FORMAT_COUNT] = {
    [FORMAT_MP3] = "MP3", [FORMAT_FLAC] = "FLAC",
    [FORMAT_VORBIS] = "Ogg Vorbis", [FORMAT_OPUS] = "Opus",
    [FORMAT_AAC] = "AAC", [FORMAT_WMA] = "WMA", [FORMAT_WAV] = "WAV, AIFF",
};

const char *music_format_name(enum music_format format)
{
    return format == FORMAT_REST ? ui_tr(PLAYERINFO_OTHER_MUSIC)
                                 : format_names[format];
}

/* ---- the largest folders ---- */

const char *largest_name(const struct largest *largest, int index)
{
    return largest->names + largest->folders[index].name;
}

static void drop_smallest(struct largest *largest)
{
    int name = largest->folders[--largest->count].name;
    int length = rb->strlen(largest->names + name) + 1;

    largest->names_used -= length;
    rb->memmove(largest->names + name, largest->names + name + length,
                largest->names_used - name);
    for (int i = 0; i < largest->count; i++)
        if (largest->folders[i].name > name)
            largest->folders[i].name -= length;
}

static void add_largest(struct largest *largest, const char *name,
                        struct usage_amount amount)
{
    int length = rb->strlen(name) + 1, place;

    while (largest->count == LARGEST_COUNT ||
           largest->names_used + length > LARGEST_NAMES_SIZE) {
        if (largest->folders[largest->count - 1].amount.bytes >= amount.bytes)
            return;
        drop_smallest(largest);
    }
    for (place = largest->count; place > 0; place--) {
        if (largest->folders[place - 1].amount.bytes >= amount.bytes)
            break;
        largest->folders[place] = largest->folders[place - 1];
    }
    largest->folders[place] = (struct largest_folder){
        .amount = amount, .name = largest->names_used,
    };
    rb->strcpy(largest->names + largest->names_used, name);
    largest->names_used += length;
    largest->count++;
}

/* ---- what a file is ---- */

enum file_type {
    TYPE_FIRST_FORMAT,          /* + enum music_format */
    TYPE_PICTURE = TYPE_FIRST_FORMAT + FORMAT_COUNT,
    TYPE_VIDEO, TYPE_PLAYLIST, TYPE_OTHER,
};

static const struct { const char *extensions; int type; } file_types[] = {
    { "mp3 mp2 mp1 mpa", FORMAT_MP3 },
    { "flac", FORMAT_FLAC },
    { "ogg oga", FORMAT_VORBIS },
    { "opus", FORMAT_OPUS },
    { "m4a m4b mp4 aac", FORMAT_AAC },
    { "wma wmv asf", FORMAT_WMA },
    { "wav aif aiff", FORMAT_WAV },
    { "ape mpc mp+ mpp wv tta spx ac3 a52 shn adx mod sid nsf nsfe spc sap "
      "mid midi vgm vgz gbs hes kss au snd vox w64 dsf dff rm ra ram oma "
      "aa3 at3 mka cmc tm8 rmt sgc", FORMAT_REST },
    { "jpg jpeg png bmp gif webp ppm tif tiff", TYPE_PICTURE },
    { "mpg mpeg avi mkv mov m2v webm m4v 3gp flv ts", TYPE_VIDEO },
    { "m3u m3u8", TYPE_PLAYLIST },
};

/* Is `word` one of the words in `list`? */
static bool is_in_list(const char *list, const char *word)
{
    int length = rb->strlen(word);

    while (*list) {
        const char *space = rb->strchr(list, ' ');
        int item_length = space ? space - list : (int)rb->strlen(list);

        if (item_length == length &&
            rb->strncasecmp(list, word, length) == 0)
            return true;
        if (!space)
            break;
        list = space + 1;
    }
    return false;
}

static int type_of_file(const char *name)
{
    const char *dot = rb->strrchr(name, '.');

    /* what a Mac leaves beside a file has the file's extension */
    if (!dot || name[0] == '.')
        return TYPE_OTHER;
    for (unsigned i = 0; i < ARRAYLEN(file_types); i++)
        if (is_in_list(file_types[i].extensions, dot + 1))
            return file_types[i].type;
    return TYPE_OTHER;
}

static enum usage_kind kind_of_type(int type)
{
    if (type < TYPE_FIRST_FORMAT + FORMAT_COUNT)
        return KIND_MUSIC;
    return type == TYPE_PICTURE ? KIND_PICTURES : KIND_OTHER;
}

/* Folders whose whole content is of one kind, inner ones first */
static const struct { const char *path; enum usage_kind kind; } places[] = {
    { ROCKBOX_DIR "/themes",    KIND_THEMES },
    { ROCKBOX_DIR "/wps",       KIND_THEMES },
    { ROCKBOX_DIR "/backdrops", KIND_THEMES },
    { ROCKBOX_DIR "/icons",     KIND_THEMES },
    { ROCKBOX_DIR "/fonts",     KIND_FONTS },
    { ROCKBOX_DIR,              KIND_ROCKBOX },
};

static bool is_inside(const char *path, const char *folder)
{
    int length = rb->strlen(folder);

    return rb->strncasecmp(path, folder, length) == 0 &&
           (path[length] == '/' || path[length] == '\0');
}

/* KIND_COUNT: anywhere else, so it depends on the file */
static enum usage_kind kind_of_place(const char *path)
{
    for (unsigned i = 0; i < ARRAYLEN(places); i++)
        if (is_inside(path, places[i].path))
            return places[i].kind;
    return KIND_COUNT;
}

/* ---- counting ---- */

static struct folder_usage *folder;
static struct usage *usage;
static struct usage_amount child;       /* the folder in `folder` we are in */

/* Of the folder being read; forgotten when the walk goes to another */
static bool place_known;
static enum usage_kind place_kind;
static int files_in_folder;

static void add(struct usage_amount *amount, uint64_t bytes)
{
    amount->files++;
    amount->bytes += bytes;
}

static void folder_changed(void)
{
    place_known = false;
    files_in_folder = 0;
}

bool usage_start(const char *path, struct folder_usage *the_folder,
                 struct usage *the_usage)
{
    folder = the_folder;
    usage = the_usage;
    rb->memset(folder, 0, sizeof(*folder));
    if (usage)
        rb->memset(usage, 0, sizeof(*usage));
    folder_changed();
    return walk_start(&shared_walk, path);
}

void usage_stop(void)
{
    walk_stop(&shared_walk);
}

const char *usage_place(void)
{
    return shared_walk.path;
}

static void count_kind(void)
{
    int type = type_of_file(shared_walk.name);

    if (!place_known) {
        place_kind = kind_of_place(shared_walk.path);
        place_known = true;
    }
    enum usage_kind kind = place_kind != KIND_COUNT ? place_kind
                                                    : kind_of_type(type);

    add(&usage->kinds[kind], shared_walk.bytes);
    if (kind == KIND_MUSIC)
        add(&usage->formats[type - TYPE_FIRST_FORMAT], shared_walk.bytes);
    usage->videos += type == TYPE_VIDEO;
    usage->playlists += type == TYPE_PLAYLIST;
    files_in_folder++;
    usage->most_files = MAX(usage->most_files, files_in_folder);
}

static void found_file(void)
{
    add(&folder->all, shared_walk.bytes);
    add(shared_walk.depth == 0 ? &folder->here : &child, shared_walk.bytes);
    if (usage)
        count_kind();
}

static void entered_folder(void)
{
    if (shared_walk.depth == 1)
        child = (struct usage_amount){ 0, 0 };
    folder_changed();
    if (usage)
        usage->folders++;
}

bool usage_step(void)
{
    switch (walk_next(&shared_walk)) {
    case WALK_FILE:
        found_file();
        return true;
    case WALK_ENTER:
        entered_folder();
        return true;
    case WALK_LEAVE:
        if (shared_walk.depth == 1)
            add_largest(&folder->largest, shared_walk.name, child);
        folder_changed();
        return true;
    case WALK_DONE:
        if (usage)
            usage->not_counted = shared_walk.too_long + shared_walk.unreadable;
        return false;
    default:
        return true;
    }
}
