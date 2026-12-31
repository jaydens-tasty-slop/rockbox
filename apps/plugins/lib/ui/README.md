# The plugin UI library

For apps and games that draw their own screens, on players with keys
(128x160, 240x296) and with touch (240x320). `#include "lib/ui/ui.h"`.
`apps/plugins/ui_gallery.c` shows every widget; `clockapp/` is a whole app.

| Header | What it has |
|---|---|
| `ui_rect.h` | rectangles, and cutting the screen up into them |
| `ui_corners.h` | keeping clear of a panel's rounded corners |
| `ui_theme.h` | colours and sizes by role |
| `ui_draw.h` | shapes, text, large numerals, icons, images |
| `ui_screen.h` | screens, events, targets and the focus, redrawing |
| `ui_widgets.h` | header, buttons, tiles, lists, wheels, sliders, rulers, menus |
| `ui_overlay.h` | controls that slide in over a picture and go away again |
| `ui_anim.h` | values that move over time |
| `ui_job.h` | the screen of work that takes a while, with a Stop button |
| `ui_files.h` | saving files so that a power cut loses nothing |
| `ui_saved.h` | the same for a struct that an app keeps; never saves defaults over what it couldn't read |
| `ui_format.h` | lengths, times of day and sizes as text, in the player's language |
| `ui_texts.h`, `ui_date.h` | texts and dates in the player's language |
| `ui_path.h` | the names in a file's path |
| `ui_utf8.h` | cutting a text at a whole letter, and what else is asked of one |
| `ui_numbers.h` | clamping, square root, days in a month |
| `ui_speech.h` | what is said for those who can't see the screen |

Look here before you write a helper: if two apps need it, it belongs here. What
an app works out without a screen can use `ui_format.h`, `ui_path.h` and
`ui_numbers.h` too, also in its tests on a PC.

## An app

    static int count;

    enum { ID_ADD = 1 };

    static void counter_draw(void)
    {
        struct rect area = ui_screen_area();
        char digits[12];

        ui_header(&area, "Counter", false);
        ui_key_hint(&area, "Add", NULL);
        ui_button(rect_cut_bottom(&area, ui_metrics.button), "Add",
                  UI_PRIMARY, ID_ADD);

        rb->snprintf(digits, sizeof(digits), "%d", count);
        ui_digits(rect_centered(area, area.w, area.h / 3), digits,
                  ui_colors.text, UI_CENTER);
    }

    static bool counter_event(const struct ui_event *event)
    {
        if (event->type != UI_ACTIVATE)
            return false;
        count++;
        return true;
    }

    static const struct ui_screen counter_screen = {
        .name = "counter", .draw = counter_draw, .event = counter_event,
    };

    enum plugin_status plugin_start(const void *parameter)
    {
        static const struct ui_app counter = {
            .name = "counter", .first = &counter_screen,
        };

        (void)parameter;
        return ui_run(&counter);
    }

This works by touch, with keys and with a game controller, follows the theme,
and leaves on Back, Home and USB, because `ui_run()` does those.

On a player with a rounded panel (`HAVE_PLUGIN_CANVAS`) plugins have a smaller
screen inside the corners. The library keeps clear of them itself, so an app
gets the whole panel: add its folder, or its `.c` file's name, to
`apps/plugins/FULL_PANEL`.

## A new app, start to finish

1. **Folder.** Copy the smallest app like yours, say `waveview/`: `SOURCES`
   lists its files, `waveview.make` names the .rock. Add the folder to
   `apps/plugins/SUBDIRS`, where `HAVE_MODERN_PLUGINS` is asked for, and to
   `apps/plugins/FULL_PANEL` if `ui_run()` draws all of it. Then run `make dep`
   in the build folder (also after adding or removing a source).
2. **Where it shows.** A line in `CATEGORIES` puts it in a folder of the
   Plugins list, and one in `PLUGIN_INFO` gives it its name there and says
   that it works by touch. Its icon is three pictures in `icons/`, named after
   the .rock: `NAME.12.bmp`, `NAME.16.bmp`, `NAME.24.bmp`.
3. **Name.** `.name` in `struct ui_app` is a short one for the log. People see
   the title in `ui_header()` and in `ui_app_menu()`: use the one in
   `PLUGIN_INFO`.
4. **Screens.** One file each, as in "An app" above. Every app has
   `ui_app_menu()` with a help text that says what isn't on the screen.
5. **Saving.** Save with the library's helper for files, so that a power cut
   leaves the old file or the new one, and never write one yourself.
6. **Tests.** What it works out gets a test that runs on a PC, in
   `NAME/tests/`; `testing/tests.make` says how.
   `make -C apps/plugins/NAME/tests test` runs it.
7. **Try it** in simulators, one with keys (`yp3`) and one with touch
   (`ts28`), light and dark, with a large font too, and give it a line in
   `tools/ui_speech_walk.py`. `arb PLAYER try-apps` (auto-rockbox) then opens
   it many times on an emulated player, presses random keys and damages its
   files.

`ui_log("saved %d", count)` writes a line to the simulator's output and to a
dev build's log, and is nothing in a normal build. The library logs the
screens, the events and the limits below by itself.

A simulator started with `UI_CHECK=1` in its environment draws the whole
screen again after each frame that was drawn in parts, and logs "old picture
on NAME: x,y WxH" where the two differ: something changed there, and nobody
called `ui_redraw_rect()` for it.

## Limits

Past them nothing crashes, but something is missing on the screen. Dev builds
and the simulator then log a line that begins with "limit:".

| What | How many | Past that |
|---|---|---|
| Screens open at once, `ui_push()` | 8 | the new one doesn't open |
| Entries of `ui_choose()` | 24 | the rest is left out. Longer lists are a screen with a `ui_list` |
| An app's entries in `ui_app_menu()` | 18, and 19 without speech | the same |
| `ui_toast()` | 63 bytes, so 31 letters of Russian or 21 of Thai | the end is cut, at a whole letter |
| A line of `ui_text()` too wide for its room | 96 bytes before the "..." | the "..." is missing |
| Targets on a screen | 64 | the later ones can't be tapped or focused |
| `ui_use_colors()` | 20 | the rest gets the nearest colour there is |
| Help and About | about 1000 characters, 200 words | the end is cut |

A question's `ui_confirm_name()` shortens the name by itself.

## How it works

**Drawing is a function of the state.** `draw()` draws the whole screen from
the app's variables and changes none of them. It can run at any time, more
than once for a frame, and clipped to a part of the screen. Read the clock
through `ui_now()` in it, not `current_tick`.

**Events change the state.** A handler returns true if it used the event, and
the screen is redrawn. To redraw less, call `ui_redraw_rect()` for what
changed, `ui_set_focus_only()` if nothing but the focus moved, and
`ui_scroll_rect()` for a map that is dragged: it moves what is on the screen.
Nothing in a handler waits: long work is done in pieces from `tick()`. Work
that can't be cut up, as a computer player's thinking, asks
`ui_interrupted()` now and then and ends when it is true.

**One event for every kind of player.** Anything that can be tapped is a
target, and a target is also what the focus moves between with keys. Both
arrive as `UI_ACTIVATE` with the target's id. Most screens need no other key
or touch event.

**Back.** With keys, Left moves the focus within a row and goes back once
nothing is further left. On a screen with `.grid` (a keypad, a board) the row
wraps, and Left held for a second goes back; say so in the app's help. A screen that uses Left for
something of its own must leave another way out, and show it.

**Unsaved changes.** Best is to save as the user goes. An app that can't asks
before they are lost: the screen when it gets `UI_KEY_BACK`, and `may_leave()`
in `struct ui_app` before Home, Now Playing and Quit. USB and switching off
don't wait for an answer.

**Games.** Two flags of a screen that is played in real time: `.diagonals`
where Up and Left can be down together (Up+Left is Home elsewhere), and
`.game_keys` for two buttons, `UI_KEY_A` and `UI_KEY_B`. They are a game
controller's A and B, and Menu and Back on the YP4 and M7, where the centre
held for 0.7 s gives `UI_KEY_BACK`. The other players have no such keys: what
A and B do there needs a key or a target too.

**Rockbox's own screens.** Menus, questions and the keyboard return when they
are done, and neither `poll()` nor `tick()` runs meanwhile. An app that may
need the screen then, as an alarm does, calls `ui_close_menus_when()`.

**Layout by cutting.** Start from `ui_screen_area()` and cut strips off it.
Sizes come from `ui_metrics`, which follow the panel's density and the user's
font. No coordinate is a number in the code. What is in `ui_screen_area()`, a
header or the key hints is clear of rounded corners (YP4); for the rest see
`ui_corners.h`.

**Movement.** Start a `ui_anim` in the handler, read it in `draw()`, and call
`ui_animate()` with the rectangle that moves while it runs.

**Lists on a panel that scrolls.** With `HAVE_PLUGIN_VSCROLL` the panel itself
moves the rows of a `ui_list()` under the finger and in a coast, and only what
comes in is drawn. A row's text is then only drawn anew when the row comes into
view or is asked for: where rows get theirs late, call `ui_list_redraw_rows()`.
A list with something else beside or over its rows is drawn whole.

**In the dark.** A while after its light the display goes off itself (the
"Sleep" setting). Until it is back nothing is drawn, and then the whole screen
once, before the light. Keys, `tick()`, `poll()` and speech go on, so what has
to happen belongs there and not in `draw()`, which may not be called for hours.
What is looked at without a key stays on: `keep_awake` for a screen that is
always watched (a stopwatch), `ui_keep_awake(ticks)` for an app that is read,
until so long after the last key.

**Locked.** On players whose Power key locks with the screen out no key or touch
comes to the app then, and the rest goes on as in the dark: a timer, a match
with another player, work on files. A game played against time has
`UI_PAUSES_LOCKED(ui_always, NULL)` as its screen's last member, and its
`tick()` stops. If it keeps times of its own, a function `resumed(ticks)` in
place of NULL moves them on.

**Saving files.** `ui_files.h`, which any plugin can use, also without a
screen of the library's. Whenever the power goes, the old file or the new one
is there, complete:

    ui_file_recover(path);                      /* at the start, before reading */
    if (ui_file_save(path, &data, sizeof(data)) != UI_FILE_SAVED)
        ui_toast_long("Couldn't save");

A file that isn't in memory as a whole goes in pieces: `ui_file_begin()`,
`ui_file_write()` as often as needed, `ui_file_finish(true)`, or `false` to
give up. `ui_file_check()` gives a file's size and checksum, to see later
whether a computer has changed it.

- The copy beside the file ends in `.saving`. In a folder of the user's, call
  `ui_file_recover()` for each file whose copy is there.
- `UI_FILE_HALF_SAVED` isn't `UI_FILE_NOT_SAVED`: the card failed halfway, and
  `ui_file_recover()` will complete the new file, unless the card lost the
  copy too. Until then don't read it, don't undo in another file what belongs
  to this save, and tell the user to look again.
- A card with a fault, such as a bad sector in the folder, may never tell
  whether a save was cut off. `ui_file_try_recover()` says `UI_FILE_UNSURE`
  then: show the file, so that nobody loses what is in it, with "The card has a
  fault. Nothing can be changed.", and write nothing. With
  `UI_FILE_INCOMPLETE` don't show it, and say that a computer can repair the
  card; the next start then completes the file.
- `rb->file_exists()` says "no" too when the card fails for a moment. Ask
  `ui_file_is_missing()` before you start a new file or an empty list.
- It needs room for the file twice, and writes it twice: not for large files
  that change often.
- It has at most two files open at once. Close yours before
  `ui_file_finish()`, and open the old one after `ui_file_begin()`: a YP3 has
  8 for everything. If none is left it isn't saved, and the old file stays.
- Don't put a file in the place of another with `rb->rename()`. A cut in it
  can leave two files of one name, and the next save goes to only one.

**Outside `ui_run()`.** A game that draws its own screen can still have a
button of the library's: `ui_draw_once()`.

**Few colours.** The YP3-T28M's framebuffer holds 16 or 32 colours at a
time (`LCD_PALETTE_COLORS`, with `HAVE_LCD_PALETTE`), and the library then
draws in strips of 24 rows (`ui_bands.c`; fewer with `UI_STRIP_ROWS()`). An app works there unchanged if it keeps to this:

- `draw()` runs once for each strip, 14 times for a whole screen. Work out
  lists and results in the handler or `tick()`, not in `draw()`. Only a text
  with a few values in it is made there, in the player's language.
- Draw only with `ui_draw.h` and the widgets. `rb->lcd_*` calls and the
  framebuffer's address don't reach the strip: what they draw never shows.
  `tools/ui_draw_check.py BUILD` finds them in every app in ten seconds; BUILD
  is a build folder of a player with few colours.
- Each screen gets its own palette: first the roles of `ui_colors` that it
  draws with, then the soft edge of text, then the colours given to
  `ui_use_colors()`, then other soft edges. A colour with no place shows as the nearest that has
  one. `ui_image()` is dithered.
- Give your colours to `ui_use_colors()`, the most important first, a large
  area before a detail. With 32 all 20 it takes nearly always fit. With 16
  count on four; a screen that uses few roles has room for about ten.
- Redraw rectangles, not the screen, for what moves.
- An app can offer that look on other players too, for a picture that is nice
  so: `ui_dither_colors()`, then `ui_dither()` over what it has drawn.
- Plugins stop the music on that player: Now Playing leaves the app there.

## Languages

An app speaks the player's language. Its English is in `APP/lang/english.lang`,
translations are beside it (`deutsch.lang`), all in the format of the core's
language files; `lib/ui/lang/` has the library's own. An app that has no folder
`lang` stays in English, and nothing else changes for it.

    #include "lang.h"                       /* Rockbox's ids */
    #include "plugintexts/notes.h"          /* the app's */
    #include "plugintexts/notes_english.h"  /* in one file: the texts */

    static const struct ui_app notes = {
        .name = "notes", .first = &list_screen, .texts = &notes_texts,
    };

    ui_text(r, ui_tr(NOTES_EMPTY), ui_colors.text, UI_LEFT);
    ui_button(r, ui_tr(LANG_DELETE), UI_SECONDARY, ID_DELETE);

- **Rockbox's own text first.** Where one means the same, take it
  (`ui_tr(LANG_DELETE)`): people have translated it, and it has a voice clip.
  Look at what the translations say, too. "Resume" of a bookmark is "Play" in
  German. Take only ids that every player has.
- **Whole sentences**, never put together from pieces. One value:
  `rb->snprintf()` with a `%d` or `%s` in the text. More than one: `ui_format()`
  with `{1}` and `{2}`, which a language can put in its own order. A number of
  things: `ui_plural(NOTES_LINES, count)`.
- **Tables hold ids** (`ui_text_id`), and `ui_tr()` is called where the text is
  drawn. `ui_tr_all()` is for `ui_choose()` and the like.
- Make a text with values in `draw()`, not before: when the screen is read to be
  spoken, `ui_tr()` gives English there. In `ui_say()` make it inside the call.
- Dates: `ui_format_day()` and the others in `ui_date.h`. Not
  `"%s %d"` with the name of a month.
- Numbers: `ui_number_signs()` turns the point and the commas into the language's
  own signs, in `draw()`. A number that is kept or read again keeps the point.
- `desc:` tells a translator where the text stands and how long it can be. Think
  of a text a third longer than the English one. Where that can't fit, have a
  short form (`NOTES_HINT_SHORT`).
- `tools/lang_missing.py --check`, which every landing runs, fails for a text
  over the 63 bytes of `ui_toast()` in any language. It needs no mark: it finds
  the texts in the C, from each call back through variables, tables and
  parameters, and fails too for a call where it finds none. A number counts as 5
  bytes and a name as 12.
- The texts of the player's language are in the plugin buffer. An app that
  wants the rest takes it from `ui_plugin_memory()`, not from
  `rb->plugin_get_buffer()`.
- A player with a touchscreen can have another text than the one with keys:
  `touchscreen: "..."` on the line after `*: "..."`. With `*: none` the text and
  its id are only there with a touchscreen. No other name works, and the build
  stops at one.
- A plugin that is a single file, `sokoban.c`, has a folder of its own beside
  the others': `apps/plugins/lang/sokoban/english.lang`. The rest is the same:
  `plugintexts/sokoban.h`, `sokoban_texts`. A name that begins with a digit gets
  a `p` in C: `plugintexts/2048_english.h` has `p2048_texts`.
- A folder with several programs, such as Dice and Scoreboard, has one `lang`
  and one table for all of them.
- Plugins made of the same code, as the puzzles are, share a folder `lang`, and
  `user:` names those that have a text (`core`: all). `tools/plugin_texts.pl`
  says more.
- Any other difference between players is a text of its own, and an `#if` in the
  C takes its id. Only the paragraph that differs: every player holds the
  English of both. In a help it goes where `{1}` stands:

      .help = ui_tr(CLOCK_HELP),
      #ifdef HAVE_TOUCH_GESTURES
      .help_part = ui_tr(CLOCK_HELP_SWIPES),
      #else
      .help_part = ui_tr(CLOCK_HELP_ARROW),
      #endif

  An `#if` around a string in the C is not enough: no translator sees it.
- Symbols, units such as "km", and the names of keys stay as they are.

**Arabic and Hebrew** are read from the right. While the app's own texts are in
such a language, the whole screen is mirrored: `rect_cut_left()` cuts at the
right, `rect_column()` counts from the right, `UI_LEFT` is where a line begins,
arrows and the focus follow. An app that takes its rectangles from these gets it
for nothing; one that reckons with `r.x` stays as it is. What isn't read stays
too, as other programs have it: digits and times, dials, keypads, boards,
graphs, what moves along a tape. Draw that between

    bool mirrored = ui_mirror_pause();
    ...
    ui_mirror_resume(mirrored);

and work out its places for a tap in the same way. Keys and swipes keep their
direction, so Left opens a row there and Right goes back: ask
`ui_onward_key()` and `ui_backward_key()` where Right and Left mean that, and
`ui_is_onward_press()` for what the bottom row says. `ui_onward()` turns the
distance of a slide or a swipe round. The
swipe that goes back stays at the left edge, where Rockbox has it. Its texts
name the keys the other way round: "Hold Right to leave".

A translation that a machine made says so at the top of the file. `~` before a
text means that it is the English one on purpose. After a change:

    perl tools/plugin_texts.pl check yp3 apps/plugins/notes/lang

lists what is missing, was translated from another text, or could do harm; the
build leaves such a text out. It packs all apps of a language in one file,
`.rockbox/langs/deutsch.apps`. A file that is missing, damaged or of another
version means English, and so does a Rockbox that shows English itself, whatever
language is set: its own texts may be missing.

**No memory.** A translation is read into what the plugin leaves free, at most
some 4 KB; without that much the app is in English. Where that can happen, now
on the T28M, YP4, M7 and D30 (`UI_WHOLE_ENGLISH`), it is in English as a whole, the library's
texts and Rockbox's own ids too: the build puts the English of those that are
in the app's source in the plugin. So give rb->splash() and the like
`ui_tr_id(LANG_WAIT)`, not `ID2P(LANG_WAIT)`. Only what Rockbox itself puts on
its screens stays in the player's language, as Yes and No under a question. One
that has no room on a player even for the loader, 1.6 KB, has `#define
TEXTS_STAY_ENGLISH` before it includes its `plugintexts/APP_english.h`, as
s3l/s3l_level.c for the T28M. It then has the functions of ui_only_english.h in
place of the library's files for all languages, 0.8 KB less in a dev build.

One that has no room for Arabic and Hebrew, whose files are the largest, includes
`lib/ui/ui_left_to_right.h` in one file. It is in English in those two and 0.7 KB
smaller, as Covers for the T28M.

**Does it fit?** The simulator's log has the texts on the screen,
`app: text ...`, and `app: cut ...` for one without enough room. With an empty
file `tryall` in the root of its card, every screen you go to is drawn once in
each language that has an `.apps` file and a `.lng` in `.rockbox/langs`, and the
log has `app: try espanol cut ...`. So go through an app once, in any
translation, and all of them are checked. Rockbox's own menus and
questions scroll or break their lines, and aren't.

The build warns of an app that has no room in memory for a language's texts, and
so is in English in it; `make plugin-texts-room` says it for what is built.

## Speech

Blind people use these players with Rockbox's voice menus. While those are on
(`talk_menu`), the library speaks: when a screen opens its title and what has
the focus; when the focus moves, the target's texts, left to right and top to
bottom; when a key changes the target's texts, what is new. It knows them from
`ui_text()` and the rest, so a screen of labelled buttons and rows needs
nothing. What an app has to add (`ui_speech.h` has them all):

| On the screen | The call, all in `draw()` unless it says otherwise |
| --- | --- |
| A target that is a picture, or whose texts say too little alone: a die, a beat, "7:30" | `ui_name(ID, "3, Accent")`, after its `ui_target()` or button. It replaces the texts drawn in the target |
| A sign or a picture beside texts: a pin, a suit | `ui_spoken(r, "Bookmark")`, `r` where it is drawn |
| On or off by colour or a tick | `ui_spoken_state(r, on)`. `ui_toggle()` does it itself |
| A result somewhere else: the sum, the score | `ui_say_changes(r)` before drawing it. Said when a key changes it |
| The same when it changes by itself | `ui_say_results()` in `tick()`, when it is final |
| Something that shows nowhere, or a refusal | `ui_say("No")` in `event()` or `tick()`. `ui_toast()` and `ui_confirm()` speak themselves |
| `rb->splash()` with your own text | `ui_splash(ticks, text)`; a key or a tap ends it |
| A screen that is a picture: a dial, a page | `ui_name(UI_ID_SCREEN, "...")`: said for "Say the screen" in the menu, and when there is no focus |
| Clock times without a date | `ui_say_times_of_day(true)` before them; without it "7:30" is 7 minutes 30 |

- An icon button says its icon ("previous"). Name it if that isn't what it does.
- It is spoken in English while there is no other voice: the library knows the
  English of what `ui_tr()` gave, and says Rockbox's own texts by their id. What
  only speech needs, a `ui_name()`, stays English in the code.
- Few words, the thing first and then its value: "Volume, 40 percent". Not
  "button", not "selected", no instructions.
- Only words of Rockbox's voice file are spoken. `ui_speech_clips.h` has those
  that the apps use, and every other word is spelled, letter by letter. Run
  `tools/ui_speech_clips.py` after changing an app's texts; with `--missing`
  it lists what is spelled. Take a word that has a clip, "On" or "Remove",
  where it means the same. Write the text as a plain literal, or the tool
  doesn't see it.
- Some words are in the voice file for these texts alone: `VOICE_APPS_...` at the
  end of `english.lang`, "Undo", "Today", "the". Only players with
  `HAVE_SPOKEN_WORDS` have them; on others they are spelled. A word is worth one
  if several apps show it: it costs about 1.3 KB of voice file on the card and
  12 bytes of memory. Add the phrase after the others, in the same form, then
  run `tools/lang_gate_check.py` (every other player's language files stay the
  same) and `tools/ui_speech_clips.py`. The voice file has to be made again.
- **Never give a call what the screen hides**: a password, a key, a hidden
  code. Speech is heard by others.
- What changes all the time isn't said by itself: a running clock, a meter. It
  is said when a key asks.
- An app that listens to the microphone leaves out what comes in while
  `ui_is_speaking()`.
- `draw()` is run twice more, unseen, after a key: it must only draw. Draw
  every text that is on the screen, also with `ui_visible()` tests. Where a
  number is drawn in parts, draw it as one text when `ui_is_read()`.
- In a build without voice (`HAVE_NO_VOICE`) all of it is nothing. Helpers that
  only make words go between `#if UI_SPEECH` and `#endif`.

To check an app without ears: give it a line of keys in
`tools/ui_speech_walk.py` and run that. It lists what is said at each stop, the
spelled words in brackets, and fails if a stop says nothing or the same as the
one before, or spells a word that `tools/ui_speech_spelled.txt` doesn't have.
Those there are names, what the test card holds, and words without a clip that
were looked at; try another word before adding to it.

### The voice file

`tools/configure` with type `AV` for the same player and commit as the firmware,
then `make voice`: `english.voice` and `InvalidVoice_english.talk` go to
`/.rockbox/langs`. It has to be made again after every new text, and goes out
with its firmware: a clip is found by its number alone, so a file for other ids
would say wrong words. With `HAVE_SPOKEN_WORDS` a file therefore ends with a
hash of its ids and a CRC of its index. The player compares both when it opens
the file; if they don't fit, or the file was cut short, it says so once with
`InvalidVoice` and is silent. After USB it looks again. `make zip` and
`tools/yp3/release.sh` refuse such a pair, and so does `tools/voice_ids.py english.voice BUILD/lang_enum.h`.

### When texts get ids

Today a text finds its clip by the hash of its English words, so speech works
only while the apps are in English. Once a text is an id (`LANG_DELETE`, or one
of the app's own), that changes:

- A text that is a core id is its clip. It needs no table and is said right in
  every language that has a voice file. Take a core id wherever one fits.
- An app's own text has no clip. Its English words, which stay in the plugin,
  are looked up as now. That gives clips by number, so a German voice file says
  them in German, but only for a text that is one clip as a whole: words put
  together one by one keep the English order. Such texts need a translation
  that is itself made of whole clips, or an entry of their own.
- `ui_text()` gets the words, not the id. `ui_tr()` therefore has to remember
  which id the text it gave came from (its address is enough), or speech can't
  tell. Text built with a format is matched by its parts.
- `VOICE_APPS_...` entries that are whole texts are better as `LANG_` ids then:
  one entry for the screen and the voice. The single words ("the", "in") are of
  use in English only.
- `tools/ui_speech_clips.py` reads string literals. It has to read the apps'
  `english.lang` instead.

## The look

One look, so that the apps feel like one set.

- **Quiet surfaces, one accent.** The background is plain. Things that belong
  together sit on a card. `accent` is for what is selected, focused or the
  main action, and there is one main action on a screen. `positive` is
  running or right; `negative` is stop, delete or wrong. Never tell two things
  apart by colour alone.
- **One large thing.** Each screen has one thing it is about (the time, the
  result, the page) and it is large. The rest is `text_dim` and small.
- **Room.** `ui_metrics.margin` at the edges and `gap` between things. A small
  screen shows less; it doesn't show the same in a smaller size.
- **A tight screen** (`UI_TIGHT`: large, but under 320 rows) has texts in a
  shorter form, `ui_line_that_fits()`; that function shortens nothing on other
  players. With touch (`UI_TIGHT_TOUCH`) the buttons
  keep a finger's height, so text gives way: `ui_text()` narrows a long one
  before it cuts it. `ui_is_crowded()` is that with a large font. Under the
  header there is room for four rows of `ui_metrics.target` and five things
  side by side, no more: put the rest on a second page or in the menu. What is
  typed can go beside Back (`ui_header_room()`). `ui_segments()` shows only
  the option that is selected, between two arrows, where a finger would cover
  more than one.
- **A large font** is for eyes that need it. The apps use the theme's font, so
  every screen has to work with 27 pixels on 128 x 160 and 35 on 240 x 320
  (`ui_has_large_font()`). The library makes a text narrower before it cuts
  it, puts a row's value under its label and shares a line out between two
  buttons (`ui_buttons_in()`, `ui_button_pair()`) or two texts
  (`ui_text_pair()`). Never draw two texts in one rectangle, one at the left
  and one at the right. On a small screen that leaves five lines
  (`ui_has_few_lines()`): drop the key's hint (`ui_key_hint_if_room()`), the
  picture and what is said elsewhere, never the main thing. In the simulator
  `tools/ui_fit_walk.py` lists the texts that don't fit. MicroCity and
  Rockcraft are ports: their names over the prices stay as they are.
- **Movement explains.** Things slide from where they came and settle in 0.15
  to 0.3 s (`UI_EASE_OUT`). `UI_EASE_BOUNCE` is for games and rewards. A
  screen at rest is still: it draws nothing and lets the player sleep.
- **Light and dark** both, always from `ui_colors`. An app's own colours (a
  game's pieces, a chart's series) are chosen for both and mixed with
  `ui_mix()`.
- **Words.** Short and plain, a capital only at the start: "Save as", "No
  laps yet". Buttons say what they do. Empty screens say what to do
  (`ui_message()`), and their title is enough by itself: where there is no room
  the icon goes, and then the detail as a whole.

## How the code reads

- Names are whole words: `row_height`, not `rh`. `x`, `y`, `w`, `h`, `i` and
  `r` for a rectangle are the only short ones. No macros for layout.
- A function does one thing and fits on a screen, about 40 lines at most.
  Loops nest two deep at most; the inside of a loop that is hard to follow is
  a function with a name.
- An app is in files by subject: the model (what it knows, no drawing), and a
  file for each screen. The model is plain C that can be tested on its own.
- Tables rather than long switches. `enum` ids, no bare numbers.
- Comments say why, or what a unit is. A comment that says what the next line
  does is a sign the line needs a better name.
- The state that is saved is one struct with a version. A file from another
  version, cut short or missing gives the defaults, never a crash.
- Bounds: every buffer has a size, every string is cut to it, and what comes
  from a file on the card is checked.

## Memory

A plugin has 64 KiB on the smallest player, code and data together, and 128
KiB on most. The stack is a few KiB: arrays over 256 bytes are `static`.
Bigger things come from `rb->plugin_get_buffer()` or, in an app with texts,
`ui_plugin_memory()` (set `uses_plugin_buffer`).
`rb->plugin_get_audio_buffer()` stops the music: only for an app that must.
