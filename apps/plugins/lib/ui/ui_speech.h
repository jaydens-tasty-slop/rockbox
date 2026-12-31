/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Speech, for people who don't see the screen: on where Rockbox's own menus
 * speak (Settings > General Settings > Voice). The library says a screen's
 * title when it opens, and then what has the focus: the texts drawn in the
 * target, left to right and top to bottom. An app adds what isn't text with
 * the calls below. They cost nothing in a build without voice, and their
 * texts are not even made while nobody listens. */
#ifndef PLUGIN_UI_SPEECH_H
#define PLUGIN_UI_SPEECH_H

#include "plugin.h"
#include "ui_rect.h"

#ifdef HAVE_NO_VOICE
#define UI_SPEECH 0
#else
#define UI_SPEECH 1
#endif

/* ui_name(): the screen as a whole, for "Say the screen" in the app's menu */
#define UI_ID_SCREEN (-3)

/* In draw(): what a target is called, said in place of the texts drawn in it.
 * For what is a picture ("Dice, 3 and 5") or a sign ("sine"). A slider's,
 * a wheel's or a switch's own value still follows. */
#define ui_name(id, text) \
    do { if (UI_SPEECH && ui_speech_asks(id)) ui_speech_name(text); } while (0)

/* In draw(): what is drawn in r is a picture or a sign that means this. It is
 * said where a text drawn there would be: "times" in "2 x 3". */
#define ui_spoken(r, text) \
    do { if (ui_is_read()) ui_speech_text(r, text); } while (0)

/* In draw(): the button or row in r is switched on or off, which only its
 * colour or a tick shows. Said after its text. */
#define ui_spoken_state(r, on) \
    do { if (ui_is_read()) ui_speech_state(r, on); } while (0)

/* In draw(): true when it draws for speech, with nothing on the screen. To
 * give a text whole that is drawn in parts. Also in what ui_say() works out. */
#define ui_is_read() (UI_SPEECH && ui_speech_reads())

/* Is it on? To spare the work of a text for ui_say() */
#define ui_speaks() (UI_SPEECH && ui_speech_is_on())

/* In draw(), before what is drawn in r: its texts are a result, and are said
 * when a key changes one of them, though they don't have the focus. At most
 * eight on a screen; one for each thing that changes by itself. */
#define ui_say_changes(r) \
    do { if (UI_SPEECH) ui_speech_changes(r); } while (0)

/* In an event, a tick or a poll: something happened that the focus doesn't
 * show, a result or a refusal. If the event moves the focus too, only this is
 * said. ui_toast() and ui_confirm() do it themselves. `text` is worked out
 * while ui_tr() gives what is to be spoken: a function that makes it is called
 * here, not before. */
#define ui_say(text) \
    do { \
        if (ui_speaks()) { \
            ui_speech_wants_text(); \
            ui_speech_say(text); \
        } \
    } while (0)

/* In a tick or a poll: what ui_say_changes() watches may have changed, though
 * no key was pressed */
#define ui_say_results() \
    do { if (UI_SPEECH) ui_speech_look(false); } while (0)

/* ui_say() before work that keeps ui_run()'s loop waiting */
#define ui_say_now(text) \
    do { \
        if (ui_speaks()) { \
            ui_speech_wants_text(); \
            ui_speech_say_now(text); \
        } \
    } while (0)

/* Is something being said? An app that listens to the microphone should not
 * listen to that. */
#define ui_is_speaking() (UI_SPEECH && ui_speech_goes_on())

/* Texts like "7:30" that follow are times of day; at first, and after
 * `false`, they are lengths: 7 minutes 30 seconds. After a date in the same
 * text one is a time of day anyway. */
#define ui_say_times_of_day(yes) \
    do { if (UI_SPEECH) ui_speech_times_of_day(yes); } while (0)

/* What was said last leaves the memory: it may have been a password */
#define ui_forget_said() \
    do { if (UI_SPEECH) ui_speech_wipe(); } while (0)

/* Behind the macros */
bool ui_speech_is_on(void);
void ui_speech_wipe(void);
bool ui_speech_asks(int id);
void ui_speech_name(const char *text);
void ui_speech_say(const char *text);
void ui_speech_wants_text(void);
void ui_speech_say_now(const char *text);
bool ui_speech_reads(void);
bool ui_speech_goes_on(void);
void ui_speech_state(struct rect r, bool on);
void ui_speech_changes(struct rect r);
void ui_speech_look(bool settle);
bool ui_speech_text(struct rect r, const char *text);
void ui_speech_times_of_day(bool yes);

#endif
