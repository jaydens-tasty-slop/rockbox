/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Making the pictures of all albums in one go, awake until done. */
#include "pages.h"
#include "maker.h"

static void all_draw(void)
{
    struct rect area = ui_screen_area();
    int seen = maker_albums_seen(), count = MAX(album_count(), 1);
    char text[48];

    ui_header(&area, ui_tr(COVERS_ALL_PICTURES), false);
    if (maker_state() == MAKER_CARD_FULL) {
        ui_message(area, UI_ICON_FILE, ui_tr(COVERS_CARD_FULL),
                   ui_tr(COVERS_OTHERS_COLOURED));
        return;
    }
    if (maker_lacks_memory()) {
        ui_message(area, UI_ICON_NOTE, ui_tr(COVERS_NO_MEMORY),
                   ui_tr(COVERS_FREE_MEMORY));
        return;
    }
    if (maker_state() == MAKER_DONE) {
        ui_message(area, UI_ICON_CHECK, ui_tr(COVERS_ALL_READY), "");
        return;
    }
    rb->snprintf(text, sizeof(text), "%d/%d", seen, count);
    bool has_note = area.h >= 7 * ui_metrics.text;      /* room for it */
    struct rect middle = rect_centered(area, area.w, (has_note ? 7 : 3) *
                                                     ui_metrics.text);
    ui_text(rect_cut_top(&middle, 2 * ui_metrics.text), text, ui_colors.text,
            UI_CENTER);
    ui_progress(rect_cut_top(&middle, ui_metrics.gap), seen * 1000 / count,
                ui_colors.accent);
    rect_cut_top(&middle, ui_metrics.gap);
    if (has_note)
        ui_text_wrapped(middle, ui_tr(COVERS_YOU_CAN_LEAVE),
                        ui_colors.text_dim, UI_CENTER);
}

static void all_tick(void)
{
    maker_pause(false);
    ui_redraw();
}

void all_pictures_open(void)
{
    static const struct ui_screen screen = {
        .name = "all pictures", .draw = all_draw, .event = menu_event,
        .tick = all_tick, .tick_hz = 2, .keep_awake = true,
    };

    maker_make_all();
    ui_push(&screen);
}
