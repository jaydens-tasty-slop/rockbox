/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "action_bar.h"

enum { ID_MAIN = 900, ID_SECOND };

void action_bar_draw(struct rect *area, const struct action_bar *bar)
{
    const char *main = ui_tr(bar->main.label);
    const char *second = ui_tr(bar->second.label);

    ui_key_hint(area, main, second);
#if UI_TOUCH
    struct rect buttons = ui_cut_buttons(area);

    ui_button(rect_column(buttons, 0, 2, ui_metrics.gap), second,
              bar->second.style, ID_SECOND);
    ui_button(rect_column(buttons, 1, 2, ui_metrics.gap), main,
              bar->main.style, ID_MAIN);
#endif
    rect_cut_bottom(area, ui_metrics.gap);
}

/* Select, with the focus on nothing. On a player worked by touch this is its
 * Play key. */
static bool is_main_key(const struct ui_event *event)
{
    return event->type == UI_KEY_SELECT && !ui_is_focused(ui_focus());
}

bool action_bar_event(const struct action_bar *bar,
                      const struct ui_event *event)
{
    bool activated = event->type == UI_ACTIVATE;

    if (is_main_key(event) || (activated && event->target == ID_MAIN))
        bar->main.run();
    else if (activated && event->target == ID_SECOND)
        bar->second.run();
    else if (ui_is_onward_press(event))
        bar->second.run();
    else
        return false;
    return true;
}
