/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "report.h"
#include "battery.h"
#include "hardware.h"
#include "saved.h"
#include "settings_report.h"
#include "lib/ui/ui_texts.h"

/* What the report has no numbers for yet */
static const char not_counted[] = "Not counted yet: open it in My Player.\n";

static void write_hardware(int fd)
{
    static char text[256];

    for (int fact = 0; fact < FACT_COUNT; fact++)
        if (hardware_value(fact, text, sizeof(text))[0])
            rb->fdprintf(fd, "%s: %s\n", hardware_label(fact), text);
}

static void write_battery(int fd)
{
    struct battery_reading reading = battery_read();
    char text[BATTERY_TEXT];

    rb->fdprintf(fd, "Level: %d%%\nVoltage: %d mV\nState: %s\n",
                 reading.percent, reading.millivolts,
                 battery_describe(text, sizeof(text), &reading));
    rb->fdprintf(fd, "In use since the last charge: %s\n",
                 format_rough_duration(text, sizeof(text),
                                       rb->global_status->runtime));
    rb->fdprintf(fd, "Longest on one charge: %s\n",
                 format_rough_duration(text, sizeof(text),
                                       rb->global_status->topruntime));
}

static void write_amount(int fd, const char *name,
                         const struct usage_amount *amount)
{
    char text[16];

    if (amount->files)
        rb->fdprintf(fd, "%s: %s in %u files\n", name,
                     ui_format_bytes(text, sizeof(text), amount->bytes),
                     (unsigned)amount->files);
}

static void write_storage(int fd)
{
    const struct usage *usage = &saved.usage;

    if (!saved.has_usage) {
        rb->fdprintf(fd, "%s", not_counted);
        return;
    }
    write_amount(fd, "All", &usage->root.all);
    for (int i = 0; i < KIND_COUNT; i++)
        write_amount(fd, usage_kind_name(i), &usage->kinds[i]);
    for (int i = 0; i < FORMAT_COUNT; i++)
        write_amount(fd, music_format_name(i), &usage->formats[i]);
    rb->fdprintf(fd, "Folders: %d\nPlaylists: %d\nMost files in one folder: "
                 "%d\n", usage->folders, usage->playlists, usage->most_files);
}

static void write_listening(int fd)
{
    const struct listening *listening = &saved.listening;
    char text[32];

    if (!saved.has_listening) {
        rb->fdprintf(fd, "%s", not_counted);
        return;
    }
    rb->fdprintf(fd, "Tracks: %d\nArtists: %d\nAlbums: %d\nMusic: %s\n",
                 listening->tracks, listening->artists, listening->albums,
                 format_rough_duration(text, sizeof(text),
                                       listening->music_seconds));
    rb->fdprintf(fd, "Plays: %u\nPlayed for: %s\n",
                 (unsigned)listening->plays,
                 format_rough_duration(text, sizeof(text),
                                       listening->played_seconds));
}

/* Where Rockbox looks for things on this player */
static void write_folders(int fd)
{
    static const struct { const char *name, *path; } folders[] = {
        { "Rockbox", ROCKBOX_DIR }, { "Plugins", PLUGIN_DIR },
        { "Codecs", CODECS_DIR }, { "Themes", THEME_DIR },
        { "While playing screens", WPS_DIR }, { "Fonts", FONT_DIR },
        { "Icons", ICON_DIR }, { "Backdrops", BACKDROP_DIR },
        { "Equalizer presets", EQS_DIR },
    };

    for (unsigned i = 0; i < ARRAYLEN(folders); i++)
        rb->fdprintf(fd, "%s: %s\n", folders[i].name, folders[i].path);
}

static const struct { const char *title; void (*write)(int fd); } parts[] = {
    { "This player", write_hardware },
    { "Battery", write_battery },
    { "Storage", write_storage },
    { "Listening", write_listening },
    { "Folders", write_folders },
    { "Settings that were changed, and all sound settings",
      settings_report_write },
};

bool report_save(void)
{
    int fd = rb->open(REPORT_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);

    if (fd < 0)
        return false;
    /* it is for those who help: what it shares with the screens too */
    ui_texts_use_english(true);
    rb->fdprintf(fd, "My Player\n");
    for (unsigned i = 0; i < ARRAYLEN(parts); i++) {
        rb->fdprintf(fd, "\n%s\n----------\n", parts[i].title);
        parts[i].write(fd);
    }
    ui_texts_use_english(false);
    return rb->close(fd) == 0;
}
