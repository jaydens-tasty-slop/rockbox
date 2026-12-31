/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The settings, as a list. A tap changes what has two values, and asks for
 * the rest. */
#include "camera.h"
#include "live.h"
#include "saved.h"

#define MOST_CHOICES 12
#define VALUE_TEXT   16

struct setting {
    const char *name;
    enum camera_use use;
    void (*value)(char text[VALUE_TEXT], const struct setting *setting);
    void (*change)(const struct setting *setting);
};

static const char *const quality_names[QUALITIES] = {
    "Small files", "Normal", "Best",
};

/* ---- the values ---- */

static void size_text(char text[VALUE_TEXT], const struct camera_mode *mode)
{
    if (mode)
        rb->snprintf(text, VALUE_TEXT, "%d x %d", mode->width, mode->height);
    else
        rb->strcpy(text, "-");
}

static void size_value(char text[VALUE_TEXT], const struct setting *setting)
{
    size_text(text, live_chosen_mode(setting->use));
}

static void change_size(const struct setting *setting)
{
    static char texts[MOST_CHOICES][VALUE_TEXT];
    const struct camera_mode *modes, *now = live_chosen_mode(setting->use);
    const char *names[MOST_CHOICES];
    int count = MIN(camera_modes(setting->use, &modes), MOST_CHOICES);

    if (!count)
        return;
    for (int i = 0; i < count; i++) {
        size_text(texts[i], &modes[i]);
        names[i] = texts[i];
    }
    int chosen = ui_choose(setting->name, names, count, now - modes);
    if (chosen < 0)
        return;
    saved.size[setting->use].width = modes[chosen].width;
    saved.size[setting->use].height = modes[chosen].height;
}

static void quality_value(char text[VALUE_TEXT], const struct setting *setting)
{
    rb->strlcpy(text, quality_names[saved.quality[setting->use]], VALUE_TEXT);
}

static void change_quality(const struct setting *setting)
{
    int chosen = ui_choose(setting->name, quality_names, QUALITIES,
                           saved.quality[setting->use]);

    if (chosen >= 0)
        saved.quality[setting->use] = chosen;
}

static void timer_value(char text[VALUE_TEXT], const struct setting *setting)
{
    (void)setting;
    if (saved.timer_seconds)
        rb->snprintf(text, VALUE_TEXT, "%d s", saved.timer_seconds);
    else
        rb->strcpy(text, "Off");
}

static void change_timer(const struct setting *setting)
{
    static const char *const names[] = { "Off", "3 seconds", "10 seconds" };
    static const uint8_t seconds[] = { 0, 3, 10 };
    int chosen = ui_choose(setting->name, names, ARRAYLEN(names),
                           saved.timer_seconds == 0 ? 0
                           : saved.timer_seconds == 3 ? 1 : 2);

    if (chosen >= 0)
        saved.timer_seconds = seconds[chosen];
}

static void sound_value(char text[VALUE_TEXT], const struct setting *setting)
{
    (void)setting;
    rb->strcpy(text, !camera_sound_rate() ? "None" : saved.sound ? "On"
                                                                 : "Off");
}

static void change_sound(const struct setting *setting)
{
    (void)setting;
    saved.sound = !saved.sound;
}

static void thirds_value(char text[VALUE_TEXT], const struct setting *setting)
{
    (void)setting;
    rb->strcpy(text, saved.thirds ? "On" : "Off");
}

static void change_thirds(const struct setting *setting)
{
    (void)setting;
    saved.thirds = !saved.thirds;
}

static void more_value(char text[VALUE_TEXT], const struct setting *setting)
{
    (void)setting;
    text[0] = '\0';
}

static void open_more(const struct setting *setting)
{
    (void)setting;
    camera_menu("Camera");
}

static const struct setting settings[] = {
    { "Self-timer", CAMERA_STILLS, timer_value, change_timer },
    { "Photo size", CAMERA_STILLS, size_value, change_size },
    { "Photo quality", CAMERA_STILLS, quality_value, change_quality },
    { "Video size", CAMERA_VIDEO, size_value, change_size },
    { "Video quality", CAMERA_VIDEO, quality_value, change_quality },
    { "Video sound", CAMERA_VIDEO, sound_value, change_sound },
    { "Marks at thirds", CAMERA_STILLS, thirds_value, change_thirds },
    { "Help and more", CAMERA_STILLS, more_value, open_more },
};

/* ---- the screen ---- */

static uint8_t shown[ARRAYLEN(settings)];       /* the numbers of those */

static bool is_offered(const struct setting *setting)
{
    return setting->change != change_quality ||
           camera_has_quality(setting->use);
}

static void draw_setting(struct rect r, int index, bool focused)
{
    char value[VALUE_TEXT];

    (void)focused;
    const struct setting *setting = &settings[shown[index]];
    setting->value(value, setting);
    ui_list_row(r, UI_ICON_NONE, setting->name, value);
}

static struct ui_list list = {
    .draw_row = draw_setting, .first_id = 1,
};

static void enter(void)
{
    list.count = 0;
    for (unsigned i = 0; i < ARRAYLEN(settings); i++)
        if (is_offered(&settings[i]))
            shown[list.count++] = i;
}

static void draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, "Camera settings", false);
    ui_key_hint_if_room(&area, "Change");
    ui_list(area, &list);
}

static bool event(const struct ui_event *event)
{
    if (ui_list_event(&list, event))
        return true;
    if (event->type != UI_ACTIVATE)
        return false;
    const struct setting *setting = &settings[shown[event->target -
                                                    list.first_id]];
    setting->change(setting);
    return true;
}

const struct ui_screen settings_screen = {
    .name = "settings", .enter = enter, .draw = draw, .event = event,
};
