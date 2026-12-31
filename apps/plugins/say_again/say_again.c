/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Say Again: Obbo listens, says it again in a funny voice, and likes being
 * tickled. mind.c decides what it does, talk.c listens and speaks, obbo.c
 * draws it; this file has the switches. */
#include "say_again.h"
#include "groove.h"
#include "mind.h"
#include "saved.h"
#include "sim_ear.h"
#include "plugintexts/say_again_english.h"

const ui_text_id voice_names[VOICES] = {
    [VOICE_SQUEAKY] = SAY_AGAIN_SQUEAKY, [VOICE_GIANT] = SAY_AGAIN_GIANT,
    [VOICE_ROBOT] = SAY_AGAIN_ROBOT, [VOICE_WOBBLY] = SAY_AGAIN_WOBBLY,
    [VOICE_REVERSE] = SAY_AGAIN_REVERSE, [VOICE_CAVE] = SAY_AGAIN_CAVE,
    [VOICE_TRIO] = SAY_AGAIN_TRIO, [VOICE_MIXED] = SAY_AGAIN_MIXED,
};

bool app_is_listening(void)
{
    return talk_state() != TALK_OFF;
}

#if HAVE_EAR

void app_listen(void)
{
    if (app_is_listening())
        return;
    if (saved.may_listen && !music_is_playing())
        app_start_listening();
    else
        ui_push(&ask_screen);
}

void app_start_listening(void)
{
    saved.may_listen = 1;
    saved.listens = talk_start();
    if (!saved.listens)
        ui_toast(ui_tr(SAY_AGAIN_NO_MEMORY));
    ui_redraw();
}

void app_be_quiet(void)
{
    saved.listens = 0;
    talk_stop(true);
    ui_redraw();
}

void app_set_voice(enum voice voice)
{
    saved.voice = voice;
    talk_repeat(voice);
    ui_redraw();
}

void app_keep_phrase(void)
{
    talk_keep();
    ui_redraw();
}

static void report_kept_phrase(void)
{
    static char text[64];

    switch (talk_keep_result()) {
    case KEEP_DONE:
        rb->snprintf(text, sizeof(text), ui_tr(SAY_AGAIN_SAVED_AS),
                     keep_name());
        ui_toast(text);
        mind_do(ACT_PROUD, *rb->current_tick);
        break;
    case KEEP_FAILED:
        ui_toast(ui_tr(SAY_AGAIN_NOT_SAVED));
        break;
    default:
        break;
    }
}

#else

void app_listen(void)
{
}

static void report_kept_phrase(void)
{
}
#endif

void app_tick(void)
{
    talk_tick(*rb->current_tick);
    report_kept_phrase();
}

/* ---- the menu ---- */

enum menu_entry { ENTRY_LISTEN, ENTRY_VOICE, ENTRY_KEEP, ENTRY_HEARING, ENTRIES };

#if HAVE_EAR
static void choose_voice(void)
{
    const char *names[VOICES];
    int chosen;

    ui_tr_all(names, voice_names, VOICES);
    chosen = ui_choose(ui_tr(SAY_AGAIN_VOICE), names, VOICES, saved.voice);

    if (chosen >= 0)
        app_set_voice(chosen);
}

static void choose_hearing(void)
{
    const char *const names[SENSITIVITIES] = {
        [HEARS_LITTLE] = ui_tr(SAY_AGAIN_ONLY_LOUD),
        [HEARS_NORMAL] = ui_tr(LANG_NORMAL),
        [HEARS_MUCH] = ui_tr(SAY_AGAIN_QUIET_TOO),
    };
    int chosen = ui_choose(ui_tr(SAY_AGAIN_HEARING), names, SENSITIVITIES,
                           saved.sensitivity);

    if (chosen < 0)
        return;
    saved.sensitivity = chosen;
    phrase_set_sensitivity(chosen);
}

/* Only what can be done now; ids[] says what each line is */
static int list_entries(const char *names[ENTRIES], enum menu_entry ids[ENTRIES])
{
    int count = 0;

    ids[count] = ENTRY_LISTEN;
    names[count++] = ui_tr(app_is_listening() ? SAY_AGAIN_BE_QUIET
                                              : SAY_AGAIN_LISTEN_TO_ME);
    ids[count] = ENTRY_VOICE;
    names[count++] = ui_tr(SAY_AGAIN_VOICE);
    if (talk_has_phrase()) {
        ids[count] = ENTRY_KEEP;
        names[count++] = ui_tr(SAY_AGAIN_KEEP_THIS);
    }
    ids[count] = ENTRY_HEARING;
    names[count++] = ui_tr(SAY_AGAIN_HEARING);
    return count;
}

static void choose_entry(enum menu_entry entry)
{
    switch (entry) {
    case ENTRY_LISTEN:
        if (app_is_listening())
            app_be_quiet();
        else
            app_listen();
        break;
    case ENTRY_VOICE:
        choose_voice();
        break;
    case ENTRY_HEARING:
        choose_hearing();
        break;
    default:
        app_keep_phrase();
        break;
    }
}
#else
static int list_entries(const char *names[ENTRIES], enum menu_entry ids[ENTRIES])
{
    (void)names;
    (void)ids;
    return 0;
}

static void choose_entry(enum menu_entry entry)
{
    (void)entry;
}
#endif

void app_open_menu(void)
{
    const char *names[ENTRIES];
    enum menu_entry ids[ENTRIES];

    talk_pause();
    const struct ui_app_menu menu = {
        .title = ui_tr(SAY_AGAIN_NAME), .entries = names,
        .count = list_entries(names, ids),
        .help = ui_tr(HAVE_EAR ? SAY_AGAIN_HELP : SAY_AGAIN_NO_EAR_HELP),
#ifdef HAVE_SHARED_CODEC_PLUGIN_BUFFER  /* no music beside a plugin */
        .help_part = "",
#else
        .help_part = ui_tr(HAVE_EAR ? SAY_AGAIN_LISTENING_HELP
                                    : SAY_AGAIN_DANCES_HELP),
#endif
        .about = ui_tr(SAY_AGAIN_ABOUT), .no_playback = true,
    };
    int chosen = ui_app_menu(&menu);
    talk_resume();
    if (chosen >= 0)
        choose_entry(ids[chosen]);
}

/* ---- */

static void leave(enum plugin_status status)
{
    saved_store();
    talk_stop(status != PLUGIN_USB_CONNECTED && status != PLUGIN_POWEROFF);
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app app = {
        .name = "say again", .first = &play_screen, .leave = leave,
        .own_backlight = true, .texts = &say_again_texts,
    };

    (void)parameter;
    ui_texts_load(app.texts);
#if defined(SIMULATOR) && HAVE_EAR
    sim_play_music();
#endif
    saved_load();
    rb->srand(*rb->current_tick);
    mind_start(*rb->current_tick);
#if HAVE_EAR
    if (saved.listens && saved.may_listen && !music_is_playing())
        app_start_listening();
#endif
    mind_do(ACT_WAVE, *rb->current_tick);
    return ui_run(&app);
}
