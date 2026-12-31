/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "save_results.h"
#include "paths.h"
#include "results.h"
#include "lib/ui/ui_job.h"
#include "lib/ui/ui.h"
#include "plugintexts/filetools.h"

#define DEFAULT_FOLDER "/Playlists"

static char path[MAX_PATH];
static int file = -1;
static int next, songs;
static bool failed;

/* A name that is free: "Found 001.m3u8" */
static bool create(void)
{
    const char *folder =
        (const char *)rb->global_settings->playlist_catalog_dir;

    if (*folder == '\0')
        folder = DEFAULT_FOLDER;
    if (!rb->dir_exists(folder))
        rb->mkdir(folder);
    if (!rb->create_numbered_filename(path, folder, "Found ", ".m3u8", 3
                                      IF_CNFN_NUM_(, NULL)))
        return false;
    file = rb->open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    return file >= 0;
}

static bool save_step(void)
{
    const struct result *result = results_get(next);

    if (next >= results_count() || failed)
        return false;
    next++;
    if (result && result->kind == KIND_MUSIC) {
        failed = rb->fdprintf(file, "%s\n", result->path) <= 0;
        songs++;
    }
    return true;
}

static void save_status(struct ui_job_status *status)
{
    status->permille = next * 1000 / MAX(results_count(), 1);
    status->count = songs;
    status->unit = ui_plural(FILES_UNIT_SONGS, songs);
    status->place = path_name(path);
}

static void save_finish(bool complete)
{
    static char text[MAX_PATH + 48];

    rb->close(file);
    file = -1;
    if (!complete || failed || songs == 0)
        rb->remove(path);               /* this file is our own */
    if (!complete)
        return;
    rb->snprintf(text, sizeof(text), ui_tr(FILES_SAVED), path);
    ui_toast(failed ? ui_tr(FILES_CARD_FULL)
             : songs == 0 ? ui_tr(FILES_NO_SONGS_IN_LIST) : text);
}

void save_results(void)
{
    static struct ui_job job = {
        .step = save_step, .status = save_status,
        .finish = save_finish,
    };

    job.title = ui_tr(FILES_SAVING);
    next = songs = 0;
    failed = false;
    if (create())
        ui_job_run(&job);
    else
        ui_toast(ui_tr(FILES_CARD_NOT_WRITTEN));
}
