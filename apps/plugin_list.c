/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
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
#include <stdio.h>
#include <string.h>
#include "system.h"
#include "dir.h"
#include "file.h"
#include "filetypes.h"
#include "core_alloc.h"
#include "lang.h"
#include "language.h"
#include "lcd.h"
#include "misc.h"
#include "pathfuncs.h"
#include "rbpaths.h"
#include "settings.h"
#include "string-extra.h"
#include "plugin_info.h"
#include "plugin_list.h"

#define NAMES_EXT       ".plugins"
#define RECENT_FILE     ROCKBOX_DIR "/recent_plugins.txt"
#define RECENT_PATH_MAX 80      /* a longer path isn't remembered */

/* An entry's name is a path if the plugin is in another folder: the recent
 * ones, and those that a folder shares (plugin_list_add_shared()). */

/* entry->time_write: the shown name's offset in the name buffer, or 0; and
 * whether the icon is the folder's, which FOLDER_SLOT then has, or isn't
 * shown (FEW_SLOTS). While the names are read: a folder has a plugin's
 * files. */
#define NAME_OFFSET(e)  ((e)->time_write & \
                         ~(FOLDER_ICON | NO_ICON | PLUGINS_DATA))
#define FOLDER_ICON     0x80000000u
#define NO_ICON         0x40000000u
#define PLUGINS_DATA    0x20000000u
#define FOLDER_SLOT     0
#define FEW_SLOTS       2       /* the folder's, and one to read into */

#ifdef HAVE_LCD_COLOR
/* an icon read from its .rock */
struct slot {
    int16_t item;               /* -1: free */
    bool found;                 /* false: the plugin has no icon */
    struct plugin_icon icon;    /* only the bytes its size needs */
};
#endif

static struct {
    int dir_name;               /* in the name buffer; 0: none */
    int slots;                  /* the first one in the name buffer */
    int count;
    int px;
    int x;                      /* of the icon in its cell */
} plugin_list;

static char *name_buffer(struct tree_context *c)
{
    return core_get_data(c->cache.name_buffer_handle);
}

/* The rows by a hash of their names, for the names files' lines: a folder has
 * hundreds of either. The table is at the end of the name buffer while the
 * names are read. */
#define NAME_BUCKETS    128

struct name_table {
    int16_t first[NAME_BUCKETS];    /* a row, or -1 */
    int16_t next[];                 /* the row after that one, or -1 */
};

struct names_loading {
    struct tree_context *c;
    struct name_table *table;
    int used;                   /* of the name buffer */
    int size;                   /* what names may use of it */
};

static const char *base_name(const char *path)
{
    const char *base = strrchr(path, '/');
    return base ? base + 1 : path;
}

/* of a names file's key or a file's name, without its extension */
static unsigned name_bucket(const char *name)
{
    unsigned hash = 0;
    while (*name && *name != '.' && *name != '/')
        hash = hash * 31 + (unsigned char)*name++;
    return hash % NAME_BUCKETS;
}

/* does the names file's key ("clock", or "arduboy/" for a folder) stand for
 * this file name or path? */
static bool key_matches(const char *key, const char *name, bool is_dir)
{
    const char *base = base_name(name);
    size_t len = strlen(key);

    if (is_dir)
        return key[len - 1] == '/' && strlen(base) == len - 1 &&
               !strncmp(key, base, len - 1);
    return !strncmp(key, base, len) && base[len] == '.';
}

/* is this the folder in which the plugin that the key stands for keeps its
 * files (terrario/ next to terrario.rock)? */
static bool is_data_folder(const char *key, const struct entry *e)
{
    return (e->attr & ATTR_DIRECTORY) && !strcmp(key, base_name(e->name));
}

/* A line is key=name, or key=name,keys for a plugin made for keys, which the
 * byte before the name records. A folder without a name (tamagotchi/=) has a
 * plugin's files, too. */
static int load_name(int count, char *line, void *param)
{
    struct names_loading *l = param;
    struct entry *entries = tree_get_entries(l->c);
    char *buf = name_buffer(l->c);
    char *name = strchr(line, '=');
    (void)count;

    if (!name || name == line)
        return 0;
    *name++ = '\0';
    char *input = strchr(name, ',');
    if (input)
        *input++ = '\0';
    bool keys = input && !strcmp(input, "keys");
    int size = strlen(name) + 2;
    if (l->used + size > l->size)
        return -1;

    bool wanted = false;
    for (int i = l->table->first[name_bucket(line)]; i >= 0;
         i = l->table->next[i])
    {
        struct entry *e = &entries[i];
        if (!key_matches(line, e->name, e->attr & ATTR_DIRECTORY))
        {
            if (is_data_folder(line, e))
                e->time_write |= PLUGINS_DATA;
            continue;
        }
        if (!*name)
            e->time_write |= PLUGINS_DATA;
        else if (NAME_OFFSET(e))    /* translated */
            buf[NAME_OFFSET(e) - 1] = keys;
        else
        {
            e->time_write = l->used + 1;
            wanted = true;
        }
    }
    if (!plugin_list.dir_name && *name && name[-2] == '/' &&
        key_matches(line, l->c->currdir, true))
    {
        plugin_list.dir_name = l->used + 1;
        wanted = true;
    }
    if (wanted)
    {
        buf[l->used] = keys;
        strcpy(buf + l->used + 1, name);
        l->used += size;
    }
    return 0;
}

/* add the names in one language's file for the items that have none yet */
static void read_lang_names(const char *lang,
                            int (*take)(int count, char *line, void *param),
                            void *param)
{
    char line[MAX_PATH];
    int fd;

    snprintf(line, sizeof(line), LANG_DIR "/%s" NAMES_EXT, lang);
    fd = open(line, O_RDONLY);
    if (fd < 0)
        return;
    fast_readline(fd, line, sizeof(line), param, take);
    close(fd);
}

/* the language's, then the English ones */
static void read_names(int (*take)(int count, char *line, void *param),
                       void *param)
{
    const char *lang = (const char *)global_settings.lang_file;

    if (lang[0] && strcmp(lang, "english"))
        read_lang_names(lang, take, param);
    read_lang_names("english", take, param);
}

struct sharing
{
    struct tree_context *c;
    const char *folder;         /* the current one, as the lines have it */
    int count;                  /* of the rows */
    int used;                   /* of the name buffer */
};

/* +games=bluetooth/btpong.rock: the plugin is listed in games, too */
static int add_shared(int count, char *line, void *param)
{
    struct sharing *s = param;
    const struct tree_cache *cache = &s->c->cache;
    char *plugin = strchr(line, '=');
    (void)count;

    if (*line != '+' || !plugin)
        return -1;      /* they are the file's first lines */
    *plugin++ = '\0';
    if (strcmp(line + 1, s->folder) || s->count >= cache->max_entries)
        return 0;
    char *path = name_buffer(s->c) + s->used;
    int room = cache->name_buffer_size - s->used;
    int len = snprintf(path, room, PLUGIN_DIR "/%s", plugin);
    if (len >= room || !file_exists(path))
        return 0;
    struct entry *e = &tree_get_entries(s->c)[s->count++];
    memset(e, 0, sizeof(*e));
    e->attr = FILE_ATTR_ROCK;
    e->name = path;
    s->used += len + 1;
    return 0;
}

int plugin_list_add_shared(struct tree_context *c, int n, int *used)
{
    struct sharing s = { .c = c, .count = n, .used = *used };
    char line[MAX_PATH];

    if (strncmp(c->currdir, PLUGIN_DIR "/", sizeof(PLUGIN_DIR)))
        return n;
    s.folder = c->currdir + sizeof(PLUGIN_DIR);
    /* English only: it comes with the plugins, whatever the language is */
    int fd = open(LANG_DIR "/english" NAMES_EXT, O_RDONLY);
    if (fd < 0)
        return n;
    fast_readline(fd, line, sizeof(line), &s, add_shared);
    close(fd);
    *used = s.used;
    return s.count;
}

static int find_name(int count, char *line, void *param)
{
    struct plugin_names *names = param;
    char *name = strchr(line, '=');
    (void)count;

    if (!name)
        return 0;
    *name++ = '\0';
    name[strcspn(name, ",")] = '\0';
    int size = strlen(name) + 1;
    for (int i = 0; i < names->count; i++)
    {
        if (names->start[i] || strcmp(line, base_name(names->get_path(i))) ||
            names->used + size > (int)sizeof(names->text))
            continue;
        strcpy(names->text + names->used, name);
        names->start[i] = names->used;
        names->used += size;
        names->missing--;
    }
    return names->missing ? 0 : -1;
}

void plugin_names_find(struct plugin_names *names,
                       const char *(*get_path)(int item), int count)
{
    memset(names, 0, sizeof(*names));
    names->get_path = get_path;
    names->count = names->missing = MIN(count, PLUGIN_NAMES_MAX);
    names->used = 1;
    read_names(find_name, names);
}

const char *plugin_names_get(const struct plugin_names *names, int item)
{
    return item < names->count && names->start[item] ?
           names->text + names->start[item] : NULL;
}

/* a folder with more files than this is listed without looking at the rest */
#define SEARCH_FILES    100

static bool is_plugin(const char *name)
{
    int type = filetype_get_attr(name) & FILE_ATTR_MASK;
    return type == FILE_ATTR_ROCK || type == FILE_ATTR_LUA ||
           type == FILE_ATTR_OPX;
}

/* false: certainly none. One with folders in it may. */
static bool may_have_plugins(const char *path)
{
    DIR *dir = opendir(path);
    struct dirent *entry;
    int files_left = SEARCH_FILES;
    bool found = false;

    if (!dir)
        return true;
    while (!found && (entry = readdir(dir)))
    {
        unsigned attr = dir_get_info(dir, entry).attribute;
        if (entry->d_name[0] == '.' || (attr & (ATTR_HIDDEN | ATTR_VOLUME_ID)))
            continue;   /* never listed */
        found = --files_left < 0 || (attr & ATTR_DIRECTORY) ||
                is_plugin(entry->d_name);
    }
    closedir(dir);
    return found;
}

/* The names' files tell the package's collections of plugins from the folders
 * of plugins' files; others are looked into. */
static bool is_listed(struct tree_context *c, const struct entry *e)
{
    char path[MAX_PATH];

    if (!(e->attr & ATTR_DIRECTORY) || NAME_OFFSET(e))
        return true;
    if (e->time_write & PLUGINS_DATA)
        return false;
    return path_append(path, c->currdir, e->name, sizeof(path)) >=
               sizeof(path) ||
           may_have_plugins(path);
}

#ifdef HAVE_LCD_COLOR    /* the icons are in colour */
static size_t slot_size(void)
{
    return ALIGN_UP(offsetof(struct slot, icon) +
                    PLUGIN_ICON_BYTES(plugin_list.px), 4);
}

static struct slot *get_slot(int i)
{
    return (struct slot *)(name_buffer(tree_get_context()) +
                           plugin_list.slots + i * slot_size());
}

/* the rest of the name buffer holds icons. If it can't hold half a screenful,
 * they would be read again and again: then only the folder's is shown. A folder
 * as full as that tends to be a collection, whose plugins share one. */
static void init_slots(struct tree_context *c, int used)
{
    static const uint8_t sizes[] = PLUGIN_ICON_SIZES;
    int cell = MIN(get_icon_width(SCREEN_MAIN), get_icon_height(SCREEN_MAIN));

    plugin_list.px = 0;
    plugin_list.count = 0;
    for (unsigned i = 0; i < ARRAYLEN(sizes); i++)
        if (sizes[i] <= cell)
            plugin_list.px = sizes[i];
    if (!plugin_list.px)
        return;     /* a theme of tiny icons keeps to its own */
    plugin_list.x = get_icon_centre(Icon_Plugin) - plugin_list.px / 2;
    plugin_list.x = MAX(MIN(plugin_list.x, get_icon_width(SCREEN_MAIN) -
                            plugin_list.px), 0);

    plugin_list.slots = ALIGN_UP(used, 4);
    int count = (c->cache.name_buffer_size - plugin_list.slots) /
                (int)slot_size();
    if (count < FEW_SLOTS)
        return;
    if (count <= LCD_HEIGHT / plugin_list.px / 2)
        count = FEW_SLOTS;
    plugin_list.count = MIN(count, 2 * LCD_HEIGHT / plugin_list.px);
    for (int i = 0; i < plugin_list.count; i++)
        get_slot(i)->item = -1;
}
#endif

int plugin_list_load(struct tree_context *c, int n, int used)
{
    struct entry *entries = tree_get_entries(c);
    struct names_loading l = { .c = c, .used = used };

    plugin_list.dir_name = 0;
    for (int i = 0; i < n; i++)
        entries[i].time_write = 0;

    l.size = ALIGN_DOWN(c->cache.name_buffer_size -
                        (int)(sizeof(*l.table) + n * sizeof(int16_t)), 4);
    if (l.size > used)
    {
        l.table = (struct name_table *)(name_buffer(c) + l.size);
        memset(l.table->first, -1, sizeof(l.table->first));
        for (int i = n - 1; i >= 0; i--)
        {
            int16_t *first =
                &l.table->first[name_bucket(base_name(entries[i].name))];
            l.table->next[i] = *first;
            *first = i;
        }
        read_names(load_name, &l);
    }
#ifdef HAVE_LCD_COLOR
    init_slots(c, l.used);
#endif

    int listed = 0;
    for (int i = 0; i < n; i++)
    {
        if (!is_listed(c, &entries[i]))
        {
            c->dirsindir--;
            continue;
        }
        entries[listed] = entries[i];
        entries[listed++].time_write = NAME_OFFSET(&entries[i]);
    }
    return listed;
}

const char *plugin_list_name(struct tree_context *c, const struct entry *e)
{
    return NAME_OFFSET(e) ? name_buffer(c) + NAME_OFFSET(e) : NULL;
}

#ifdef HAVE_TOUCHSCREEN
bool plugin_list_wants_keys(struct tree_context *c, const struct entry *e)
{
    return NAME_OFFSET(e) && name_buffer(c)[NAME_OFFSET(e) - 1];
}
#endif

const char *plugin_list_dir_name(struct tree_context *c)
{
    return plugin_list.dir_name ? name_buffer(c) + plugin_list.dir_name : NULL;
}

#ifdef HAVE_LCD_COLOR
/* the item's slot, read in now if need be, in place of the item furthest
 * from it */
static const struct slot *item_slot(int item)
{
    struct tree_context *c = tree_get_context();
    struct entry *e = tree_get_entry_at(c, item);
    struct slot *slot = NULL;
    int furthest = -1;
    char path[MAX_PATH];

    if (!e || !plugin_list.count || (e->time_write & NO_ICON))
        return NULL;
    if (e->time_write & FOLDER_ICON)
        return get_slot(FOLDER_SLOT);
    for (int i = FOLDER_SLOT + 1; i < plugin_list.count; i++)
    {
        struct slot *s = get_slot(i);
        if (s->item == item)
            return s;
        int distance = s->item < 0 ? INT_MAX : abs(s->item - item);
        if (distance > furthest)
        {
            furthest = distance;
            slot = s;
        }
    }

    tree_lock_cache(c);
    if (e->name[0] == '/')
        strmemccpy(path, e->name, sizeof(path));
    else
        path_append(path, c->currdir, e->name, sizeof(path));
    slot->item = item;
    unsigned icons = plugin_info_read_icon(path, plugin_list.px, &slot->icon);
    slot->found = icons;
    /* a path is another folder's */
    if ((icons & PLUGIN_ICONS_FOLDER) && e->name[0] != '/')
    {
        memcpy(get_slot(FOLDER_SLOT), slot, slot_size());
        e->time_write |= FOLDER_ICON;
        slot->item = -1;
    }
    else if (plugin_list.count == FEW_SLOTS)
    {
        e->time_write |= NO_ICON;
        slot->found = false;
    }
    tree_unlock_cache(c);
    return slot;
}

bool plugin_list_draw_icon(struct screen *display, int x, int y, int height,
                           int item)
{
    const int px = plugin_list.px;
    fb_data palette[16];
    /* a row as lcd_bmp() takes it: pixels, then a 4-bit alpha channel */
    struct {
        fb_data pixels[PLUGIN_ICON_MAX];
        uint8_t alpha[PLUGIN_ICON_MAX / 2];
    } row;
    const struct slot *slot = item_slot(item);

    if (!slot || !slot->found)
        return false;

    struct bitmap bm = {
        .width = px,
        .height = 1,
        .format = FORMAT_NATIVE,
        .alpha_offset = offsetof(__typeof__(row), alpha),
        .data = (unsigned char *)&row,
    };
    const uint8_t (*rgba)[4] = slot->icon.palette;
    for (int i = 0; i < 16; i++)
        palette[i] = FB_RGBPACK(rgba[i][0], rgba[i][1], rgba[i][2]);

    x += plugin_list.x;
    y += (height - px) / 2;
    const uint8_t *src = slot->icon.pixels;
    for (int r = 0; r < px; r++)
    {
        for (int i = 0; i < px; i += 2, src++)
        {
            int left = *src & 15, right = *src >> 4;
            row.pixels[i] = palette[left];
            row.pixels[i + 1] = palette[right];
            /* 0 is opaque there */
            row.alpha[i / 2] = (15 - rgba[left][3] / 17) |
                               (15 - rgba[right][3] / 17) << 4;
        }
        display->bmp_part(&bm, 0, 0, x, y + r, px, 1);
    }
    return true;
}
#else
bool plugin_list_draw_icon(struct screen *display, int x, int y, int height,
                           int item)
{
    (void)display; (void)x; (void)y; (void)height; (void)item;
    return false;   /* the iconset's plugin icon */
}
#endif

/* the paths in RECENT_FILE; returns how many */
static int read_recent(char paths[PLUGIN_RECENT_MAX][RECENT_PATH_MAX])
{
    int n = 0;
    int fd = open(RECENT_FILE, O_RDONLY);

    if (fd < 0)
        return 0;
    while (n < PLUGIN_RECENT_MAX &&
           read_line(fd, paths[n], RECENT_PATH_MAX) > 0)
        n++;
    close(fd);
    return n;
}

static bool in_plugin_menu(const char *path)
{
    return strstr(path, PLUGIN_GAMES_DIR "/") == path ||
           strstr(path, PLUGIN_APPS_DIR "/") == path ||
#ifdef HAVE_MODERN_PLUGINS
           strstr(path, PLUGIN_BLUETOOTH_DIR "/") == path ||
#endif
           strstr(path, PLUGIN_DEMOS_DIR "/") == path;
}

void plugin_recent_add(const char *path)
{
    char paths[PLUGIN_RECENT_MAX][RECENT_PATH_MAX];

    if (!in_plugin_menu(path) || strlen(path) >= RECENT_PATH_MAX)
        return;
    int n = read_recent(paths);
    if (n && !strcmp(paths[0], path))
        return;
    int fd = open(RECENT_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0)
        return;
    fdprintf(fd, "%s\n", path);
    for (int i = 0, kept = 1; i < n && kept < PLUGIN_RECENT_MAX; i++)
    {
        if (!strcmp(paths[i], path))
            continue;
        fdprintf(fd, "%s\n", paths[i]);
        kept++;
    }
    close(fd);
}

int plugin_recent_load(struct tree_context *c)
{
    char paths[PLUGIN_RECENT_MAX][RECENT_PATH_MAX];
    int n = read_recent(paths), found = 0, used = 0;

    tree_lock_cache(c);
    struct entry *entries = tree_get_entries(c);
    for (int i = 0; i < n; i++)
    {
        if (!file_exists(paths[i]))
            continue;
        struct entry *e = &entries[found++];
        e->attr = 0;
        e->name = strcpy(name_buffer(c) + used, paths[i]);
        used += strlen(paths[i]) + 1;
    }
    plugin_list_load(c, found, used);
    tree_unlock_cache(c);
    return found;
}
