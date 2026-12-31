/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The ways to add accounts, and how the text file has to look. */
#include "authenticator.h"
#include "scan/scan.h"

enum { ID_FROM_FILE = 1, ID_FROM_PICTURE, ID_TYPE_IN, ID_SCAN };

#ifdef HAVE_SCANNER
#define FIRST_ID ID_SCAN
#define FILE_BUTTON UI_SECONDARY
#else
#define FIRST_ID ID_FROM_FILE
#define FILE_BUTTON UI_PRIMARY
#endif

/* The next way to add accounts, small enough that all have room */
static void draw_way(struct rect *area, int ways_left, const char *label,
                     enum ui_button_style style, int id)
{
    int height = (area->h + ui_metrics.gap) / ways_left - ui_metrics.gap;

    ui_button(rect_cut_top(area, MIN(height, ui_metrics.button)), label, style,
              id);
    rect_cut_top(area, ui_metrics.gap);
}

static void draw(void)
{
    static const char example[] = "otpauth://totp/Name?secret=ABCD2345";
    const char *explanation = ui_tr(AUTHENTICATOR_LINE_LOOK);
    struct rect area = ui_screen_area();
    int example_height;
    bool mirrored;

    ui_header(&area, ui_tr(LANG_ADD), true);
    rect_cut_top(&area, ui_metrics.gap / 2);
#ifdef HAVE_SCANNER
    draw_way(&area, 4, ui_tr(AUTHENTICATOR_SCAN), UI_PRIMARY, ID_SCAN);
#endif
    draw_way(&area, 3, ui_tr(AUTHENTICATOR_FROM_FILE), FILE_BUTTON,
             ID_FROM_FILE);
    draw_way(&area, 2, ui_tr(AUTHENTICATOR_FROM_PICTURE), UI_SECONDARY,
             ID_FROM_PICTURE);
    draw_way(&area, 1, ui_tr(AUTHENTICATOR_TYPE_IN), UI_SECONDARY, ID_TYPE_IN);

    /* the example matters more than what it is an example of */
    example_height = ui_text_wrapped_height(area.w, example);
    if (example_height + ui_text_wrapped_height(area.w, explanation) > area.h)
        explanation = ui_tr(AUTHENTICATOR_LINE_LOOK_SHORT);
    if (example_height + ui_text_wrapped_height(area.w, explanation) > area.h)
        return;
    rect_cut_top(&area, ui_text_wrapped(area, explanation, ui_colors.text_dim,
                                        UI_LEFT));
    mirrored = ui_mirror_pause();
    ui_text_wrapped(area, example, ui_colors.text, UI_LEFT);
    ui_mirror_resume(mirrored);
}

bool choose_file(char path[MAX_PATH])
{
    struct browse_context browse = {
        .dirfilter = SHOW_ALL,
        .flags = BROWSE_SELECTONLY | BROWSE_NO_CONTEXT_MENU,
        .icon = Icon_NOICON, .root = "/", .buf = path, .bufsize = MAX_PATH,
    };

    FOR_NB_SCREENS(i)
        rb->viewportmanager_theme_enable(i, true, NULL);
    rb->rockbox_browse(&browse);
    FOR_NB_SCREENS(i)
        rb->viewportmanager_theme_undo(i, false);
    ui_redraw();
    return browse.flags & BROWSE_SELECTED;
}

static bool event(const struct ui_event *event)
{
    static char path[MAX_PATH];

    if (plain_menu_event(ui_tr(AUTHENTICATOR_ADD), event))
        return true;
    if (event->type != UI_ACTIVATE)
        return false;
    if (accounts.state != ACCOUNTS_READY)
        was_saved(ACCOUNTS_READ_ONLY);
    else if (event->target == ID_TYPE_IN)
        edit_open_new();
#ifdef HAVE_SCANNER
    else if (event->target == ID_SCAN)
        scan_open();
#endif
    else if (choose_file(path)) {
        if (event->target == ID_FROM_PICTURE)
            picture_open(path);
        else
            import_open(path);
    }
    return true;
}

void add_open(void)
{
    static const struct ui_screen add_screen = {
        .name = "add", .draw = draw, .event = event,
    };

    ui_push(&add_screen);
    ui_set_focus(FIRST_ID);
}
