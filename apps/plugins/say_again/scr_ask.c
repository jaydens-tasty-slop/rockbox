/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Asked before the microphone is used for the first time, and whenever that
 * would stop the music. */
#include "say_again.h"
#include "groove.h"

#if HAVE_EAR

enum { ID_NO = 1, ID_YES };

static void ask_draw(void)
{
    struct rect area = ui_screen_area(), buttons;
    bool music = music_is_playing();

    ui_header(&area, ui_tr(SAY_AGAIN_LISTEN), false);
    ui_key_hint_if_room(&area, ui_tr(SAY_AGAIN_CHOOSE));
    rect_cut_bottom(&area, UI_TOUCH ? 0 : ui_metrics.gap);
    buttons = ui_cut_buttons(&area);
    struct rect no = rect_column(buttons, 0, 2, ui_metrics.gap);
    struct rect yes = rect_column(buttons, 1, 2, ui_metrics.gap);
    bool roomy = ui_text_width(ui_tr(SAY_AGAIN_NOT_NOW)) + 2 * 4 <= no.w &&
                 ui_text_width(ui_tr(SAY_AGAIN_LISTEN)) + 2 * 4 <= yes.w;

    ui_button(no, ui_tr(roomy ? SAY_AGAIN_NOT_NOW : LANG_SET_BOOL_NO),
              UI_SECONDARY, ID_NO);
    ui_button(yes, ui_tr(roomy ? SAY_AGAIN_LISTEN : LANG_SET_BOOL_YES),
              UI_PRIMARY, ID_YES);

    rect_cut_bottom(&area, ui_metrics.gap);
    /* with large letters there is just room for it all */
    if (area.h > ui_metrics.text * 10)
        rect_cut_top(&area, area.h / 6);
    int used = ui_text_wrapped(area, ui_tr(music ? SAY_AGAIN_STOP_MUSIC
                                                 : SAY_AGAIN_USE_MICROPHONE),
                               ui_colors.text, UI_CENTER);
    rect_cut_top(&area, used + ui_metrics.gap);
    ui_text_wrapped(area, ui_tr(ui_has_large_font() && !ui_is_read()
                                ? SAY_AGAIN_NOTHING_SAVED
                                : SAY_AGAIN_WHAT_IT_DOES),
                    ui_colors.text_dim, UI_CENTER);
}

static void ask_enter(void)
{
    ui_set_focus(ID_YES);
}

static bool ask_event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE)
        return false;
    ui_pop();
    if (event->target == ID_YES)
        app_start_listening();
    return true;
}

const struct ui_screen ask_screen = {
    .name = "ask", .enter = ask_enter, .draw = ask_draw, .event = ask_event,
};
#endif
