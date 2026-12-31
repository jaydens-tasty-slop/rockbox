/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "lib/ui/ui.h"
#include "picture.h"
#include "picture_draw.h"

#define MAX_LEVELS      8

/* A decoder keeps a picture at 1/1, 1/2, 1/4 ... of its size. */
static int largest_divisor(enum image_type type)
{
    return type == IMAGE_PNG || type == IMAGE_JPEG ? 64 : 8;
}

struct level
{
    int divisor;                        /* of the decoded picture used */
    int width, height;                  /* as shown */
};

static struct
{
    enum picture_state state;
    char path[MAX_PATH];
    int offset, size;                   /* 0: the whole file */
    enum image_type file_type;          /* unknown: look in the file */
    bool loaded;
    enum image_type type;               /* of the decoder in memory */
    const struct image_decoder *decoder;
    struct image_info info;
    int frame;
    struct level levels[MAX_LEVELS];
    int level_count;
    int level;
    int center_x, center_y;             /* in thousandths of the picture */
} picture = { .type = IMAGE_UNKNOWN };

static struct
{
    unsigned char *start;
    size_t size;
    bool from_music;
} memory;

static const struct imgview_settings decoder_settings = { .hide_info = true };
static picture_progress_function report;

static void on_progress(int current, int total);

static struct imgdec_api decoder_api = {
    .settings = &decoder_settings,
#ifdef USE_PLUG_BUF
    .plug_buf = true,
#endif
    .cb_progress = on_progress,
};

static void on_progress(int current, int total)
{
    static long next_report;
    long now = *rb->current_tick;

    if (report && (!total || !TIME_BEFORE(now, next_report)))
    {
        next_report = now + HZ / 50;
        decoder_api.stop = report(total ? (int64_t)current * 1000 / total : 0);
    }
    rb->yield();
}

/* ---- Small facts ---------------------------------------------------------------- */

enum picture_state picture_state(void) { return picture.state; }
int picture_width(void) { return picture.info.x_size; }
int picture_height(void) { return picture.info.y_size; }
int picture_zoom(void) { return picture.level; }
int picture_zoom_levels(void) { return picture.level_count; }
bool picture_uses_music_memory(void) { return memory.from_music; }

/* ---- Memory --------------------------------------------------------------------- */

static void use_music_memory(void)
{
    size_t size = 0;
    void *start = rb->plugin_get_audio_buffer(&size);

    if (!start)
        return;
    memory.start = start;
    memory.size = size;
    memory.from_music = true;
#ifdef USE_PLUG_BUF
    decoder_api.plug_buf = false;
#endif
}

/* The decoder goes to the end of the plugin's memory. The picture gets what is
 * left there, or all of the music's memory. */
static bool prepare_decoder(enum image_type type)
{
    struct loader_info loader = { .type = type, .iv = &decoder_api };

    if (picture.type == type && picture.decoder)
        return true;
    loader.buffer = ui_plugin_memory(&loader.size);
    picture.decoder = loader.buffer ? load_decoder(&loader) : NULL;
    picture.type = picture.decoder ? type : IMAGE_UNKNOWN;
    if (!memory.from_music)
    {
        memory.start = loader.buffer;
        memory.size = loader.size;
    }
    return picture.decoder;
}

void picture_stop_music(void)
{
    rb->audio_stop();
    use_music_memory();
    picture.state = memory.from_music ? PICTURE_WORKING : PICTURE_TOO_LARGE;
}

/* ---- Zoom levels ------------------------------------------------------------------ */

static int smallest_divisor(int available)
{
    int divisor = largest_divisor(picture.type);

    if (picture.decoder->img_mem(divisor) > available)
        return 0;
    while (divisor > 1 && picture.decoder->img_mem(divisor / 2) <= available)
        divisor /= 2;
    return divisor;
}

static bool can_decode(int divisor, int smallest)
{
    if (picture.info.x_size < divisor || picture.info.y_size < divisor)
        return false;                   /* nothing would be left of it */
    return (smallest && divisor >= smallest)
        || (divisor == 1 && picture.decoder->unscaled_avail);
}

static struct level fitting_size(void)
{
    int width = picture.info.x_size, height = picture.info.y_size;

    if (width <= LCD_WIDTH && height <= LCD_HEIGHT)
        return (struct level){ 1, width, height };
    if ((int64_t)width * LCD_HEIGHT > (int64_t)height * LCD_WIDTH)
        return (struct level){ 1, LCD_WIDTH, MAX(1, (int64_t)height * LCD_WIDTH / width) };
    return (struct level){ 1, MAX(1, (int64_t)width * LCD_HEIGHT / height), LCD_HEIGHT };
}

static void add_level(int divisor)
{
    picture.levels[picture.level_count++] = (struct level){
        divisor, picture.info.x_size / divisor, picture.info.y_size / divisor };
}

/* False if there is no memory for the picture at any size. */
static bool find_levels(int available)
{
    int smallest = smallest_divisor(available);
    struct level fit = fitting_size();

    picture.level = picture.level_count = 0;
    /* The smallest decoded picture that has a pixel for each on the screen,
     * or else the largest there can be. */
    int source = 0;
    for (int divisor = 1; divisor <= largest_divisor(picture.type); divisor *= 2)
        if (can_decode(divisor, smallest)
            && (!source || picture.info.x_size / divisor >= fit.width))
            source = divisor;
    if (!source)
        return false;
    fit.divisor = source;
    if (picture.info.x_size / source < fit.width)
        add_level(source);
    else
        picture.levels[picture.level_count++] = fit;

    /* A step should be worth a press: at least 1.4 times as large. */
    for (int divisor = largest_divisor(picture.type); divisor; divisor /= 2)
        if (can_decode(divisor, smallest)
            && (int64_t)(picture.info.x_size / divisor) * 10 >= (int64_t)fit.width * 14)
            add_level(divisor);
    return true;
}

/* ---- The part that shows -------------------------------------------------------- */

static int limited_start(int center, int size, int screen)
{
    return ui_clamp((int)((int64_t)center * size / 1000) - screen / 2, 0,
                    size - screen);
}

static void apply_view(void)
{
    picture.info.x = limited_start(picture.center_x, picture.info.width, LCD_WIDTH);
    picture.info.y = limited_start(picture.center_y, picture.info.height, LCD_HEIGHT);
}

static bool move_start(int *start, int by, int size, int screen)
{
    int before = *start;
    *start = ui_clamp(before + by, 0, size - screen);
    return *start != before;
}

bool picture_pan(int right, int down)
{
    struct image_info *info = &picture.info;

    if (picture.state != PICTURE_READY || !picture.level)
        return false;
    bool moved = move_start(&info->x, right, info->width, LCD_WIDTH);
    moved |= move_start(&info->y, down, info->height, LCD_HEIGHT);
    picture.center_x = (int64_t)(info->x + LCD_WIDTH / 2) * 1000 / info->width;
    picture.center_y = (int64_t)(info->y + LCD_HEIGHT / 2) * 1000 / info->height;
    return moved;
}

/* Where in the picture a point of the screen is, in thousandths. */
static int place_at(int point, int start, int size, int screen)
{
    int left = MAX(0, (screen - size) / 2);
    return ui_clamp((int64_t)(point - left + start) * 1000 / size, 0, 1000);
}

void picture_set_zoom(int level, int x, int y)
{
    const struct level *now = &picture.levels[picture.level];

    if (picture.state != PICTURE_READY || level < 0 || level >= picture.level_count)
        return;
    const struct level *next = &picture.levels[level];
    int start_x = picture.level ? picture.info.x : 0;
    int start_y = picture.level ? picture.info.y : 0;
    int place_x = place_at(x, start_x, now->width, LCD_WIDTH);
    int place_y = place_at(y, start_y, now->height, LCD_HEIGHT);

    picture.center_x = place_x + (LCD_WIDTH / 2 - x) * 1000 / next->width;
    picture.center_y = place_y + (LCD_HEIGHT / 2 - y) * 1000 / next->height;
    picture.level = level;
    picture.state = PICTURE_WORKING;
}

/* ---- Loading ---------------------------------------------------------------------- */

static void forget_picture(void)
{
    picture.loaded = false;
    picture.level = picture.level_count = picture.frame = 0;
    picture.center_x = picture.center_y = 500;
    rb->memset(&picture.info, 0, sizeof(picture.info));
}

void picture_open_inside(const char *path, int offset, int size, enum image_type type)
{
    rb->strlcpy(picture.path, path, sizeof(picture.path));
    picture.offset = offset;
    picture.size = size;
    picture.file_type = type;
    forget_picture();
    picture.state = PICTURE_WORKING;
}

void picture_open(const char *path)
{
    picture_open_inside(path, 0, 0, IMAGE_UNKNOWN);
}

static enum picture_state no_memory(void)
{
    return memory.from_music ? PICTURE_TOO_LARGE : PICTURE_NEEDS_MEMORY;
}

static enum picture_state load_as(enum image_type type)
{
    ssize_t available;

    if (type == IMAGE_UNKNOWN || !prepare_decoder(type))
        return PICTURE_FAILED;
    available = memory.size;
    int status = picture.decoder->load_image(picture.path, &picture.info, memory.start,
                                             &available, picture.offset, picture.size);
    if (status == PLUGIN_JPEG_PROGRESSIVE)
        return type == IMAGE_JPEG ? load_as(IMAGE_JPEG_PROGRESSIVE) : PICTURE_FAILED;
    if (status == PLUGIN_ABORT)
        return PICTURE_WORKING;
    if (status == PLUGIN_TOO_LARGE)
        return PICTURE_TOO_LARGE;
    if (status == PLUGIN_OUTOFMEM)
        return no_memory();
    if (status != PLUGIN_OK || picture.info.x_size <= 0 || picture.info.y_size <= 0)
        return PICTURE_FAILED;
    return find_levels(available) ? PICTURE_READY : no_memory();
}

static enum picture_state load(void)
{
    if (!memory.from_music && !rb->audio_status())
        use_music_memory();
    on_progress(0, 0);
    enum image_type type = picture.file_type;
    if (type == IMAGE_UNKNOWN)
        type = get_image_type(picture.path, true);
    enum picture_state state = load_as(type);
    picture.loaded = state == PICTURE_READY;
    return state;
}

/* Makes the decoder's picture for the zoom level and the frame. */
static enum picture_state decode(void)
{
    on_progress(0, 0);
    int status = picture.decoder->get_image(&picture.info, picture.frame,
                                            picture.levels[picture.level].divisor);
    if (status == PLUGIN_ABORT)
        return PICTURE_WORKING;
    if (status == PLUGIN_ERROR || picture.info.width <= 0 || picture.info.height <= 0)
        return PICTURE_FAILED;
    apply_view();
    return PICTURE_READY;
}

void picture_work(picture_progress_function progress)
{
    if (picture.state != PICTURE_WORKING)
        return;
    report = progress;
    decoder_api.stop = false;
    /* The progress is drawn meanwhile, by the state: there is no picture yet. */
    enum picture_state state = picture.loaded ? PICTURE_READY : load();
    if (state == PICTURE_READY)
        state = decode();
    picture.state = state;
    report = NULL;
}

void picture_close(void)
{
    forget_picture();
    picture.state = PICTURE_CLOSED;
    release_decoder();
    picture.decoder = NULL;
    picture.type = IMAGE_UNKNOWN;
    if (memory.from_music)
        rb->plugin_release_audio_buffer();
    memory.from_music = false;
#ifdef USE_PLUG_BUF
    decoder_api.plug_buf = true;
#endif
}

/* ---- Showing ------------------------------------------------------------------------ */

int picture_frame_delay(void)
{
    if (picture.state != PICTURE_READY || picture.info.frames_count < 2)
        return 0;
    return MAX(picture.info.delay, HZ / 20);
}

void picture_next_frame(void)
{
    picture.frame = (picture.frame + 1) % picture.info.frames_count;
    picture.state = decode();
}

void picture_draw(void)
{
    const struct level *level = &picture.levels[picture.level];

    if (picture.state != PICTURE_READY)
        return;
    if (picture.info.width > level->width || picture.info.height > level->height)
        picture_draw_fitted(picture.decoder, &picture.info, level->width, level->height);
    else
        picture_draw_plain(picture.decoder, &picture.info);
}
