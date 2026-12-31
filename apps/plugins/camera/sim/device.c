/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A camera for the simulators. It looks at scene.c, makes its JPEG pictures
 * with jpeg_encoder.c, and has the troubles of a real one. These lines in
 * camera_sim.txt, next to the app's settings, change them:
 *
 *     missing 5        of 100 frames of a video, how many never come
 *     broken 5         ... and how many break off after a part
 *     late 40          a frame comes up to so many ms after it was taken
 *     fail_after 100   an error after so many frames (0: never)
 *     still_error 3    stills break off after so many pieces (0: never)
 *     quality 1        it heeds the quality
 *     sound 0          no microphone
 *     no_camera 1      no camera
 *     code 1           it looks at camera_code.grey, 240x296 bytes, 0 for
 *                      black, in the same folder: a QR code, say
 *     too_large 1      stills don't fit into the memory
 *     memory 48        KB that it needs besides plugins' and codecs' (8)
 *
 * It breaks what a real one breaks, and complains about an app that doesn't
 * keep to device.h. */
#include "../device.h"
#include "jpeg_encoder.h"
#include "scene.h"

#define SETTINGS_FILE   PLUGIN_APPS_DATA_DIR "/camera_sim.txt"
#define CODE_FILE       PLUGIN_APPS_DATA_DIR "/camera_code.grey"
#define CODE_WIDTH      240
#define CODE_HEIGHT     296
#define PREVIEW_HZ      15
#define WAKE_UP_TICKS   (HZ / 5)
#define PIECE_SIZE      16384
#define USUAL_QUALITY   70              /* if it doesn't heed another */
#define MOST_WIDTH      1280

static int missing, broken, late = 20, fail_after, still_error;
static int heeds_quality, with_sound = 1, no_camera;
static int memory_kib = 8;
static int with_code, too_large;

static const struct { const char *name; int *value; } options[] = {
    { "missing", &missing }, { "broken", &broken }, { "late", &late },
    { "fail_after", &fail_after }, { "still_error", &still_error },
    { "quality", &heeds_quality }, { "sound", &with_sound },
    { "no_camera", &no_camera }, { "memory", &memory_kib },
    { "code", &with_code }, { "too_large", &too_large },
};

static const struct camera_mode *open_mode;     /* NULL: closed */
static struct rect preview;
static long next_preview;

static struct {
    const struct camera_output *output;         /* NULL: no video */
    int quality;
    bool sound;
    long start, next;                           /* ticks */
    uint32_t samples;                           /* given so far */
    int frames;
} video;

static fb_data strip[MOST_WIDTH * JPEG_STRIP];
static uint8_t piece[PIECE_SIZE];
static uint8_t code[CODE_WIDTH * CODE_HEIGHT];

/* ---- options ---- */

static void use_option(const char *line)
{
    for (unsigned i = 0; i < ARRAYLEN(options); i++) {
        size_t length = rb->strlen(options[i].name);

        if (rb->strncmp(line, options[i].name, length) == 0 &&
            line[length] == ' ')
            *options[i].value = rb->atoi(line + length + 1);
    }
}

static void read_options(void)
{
    static bool done;
    char line[40];
    int file;

    if (done)
        return;
    done = true;
    file = rb->open(SETTINGS_FILE, O_RDONLY);
    if (file < 0)
        return;
    while (rb->read_line(file, line, sizeof(line)) > 0)
        use_option(line);
    rb->close(file);
}

static void read_code(void)
{
    int file = rb->open(CODE_FILE, O_RDONLY);

    with_code = file >= 0 &&
                rb->read(file, code, sizeof(code)) == sizeof(code);
    if (file >= 0)
        rb->close(file);
}

static bool happens(int percent)
{
    return rb->rand() % 100 < percent;
}

/* ---- what it can do ---- */

int camera_modes(enum camera_use use, const struct camera_mode **modes)
{
    static const struct camera_mode stills[] = {
        { 1280, 720, 0 }, { 640, 360, 0 }, { 640, 480, 0 }, { 320, 240, 0 },
    };
    static const struct camera_mode videos[] = {
        { 320, 180, 15 }, { 640, 360, 10 }, { 320, 240, 15 },
    };

    read_options();
    *modes = use == CAMERA_STILLS ? stills : videos;
    if (no_camera)
        return 0;
    return use == CAMERA_STILLS ? ARRAYLEN(stills) : ARRAYLEN(videos);
}

int camera_sound_rate(void)
{
    read_options();
    return with_sound ? SCENE_SOUND_RATE : 0;
}

bool camera_has_quality(enum camera_use use)
{
    (void)use;
    read_options();
    return heeds_quality;
}

size_t camera_memory(void)
{
    read_options();
    return memory_kib * 1024;
}

enum camera_result camera_open(enum camera_use use,
                               const struct camera_mode *mode, void *memory)
{
    (void)use;
    read_options();
    if (no_camera)
        return CAMERA_MISSING;
    if (with_code)
        read_code();
    /* the app has to cope with whatever is left in there */
    memset(memory, 0xa5, camera_memory());
    open_mode = mode;
    preview = (struct rect){ 0, 0, 0, 0 };
    next_preview = *rb->current_tick + WAKE_UP_TICKS;
    video.output = NULL;
    return CAMERA_OK;
}

void camera_close(void)
{
    open_mode = NULL;
    video.output = NULL;
}

/* The app doesn't keep to device.h: a player would hang, or worse */
static void complain(const char *about)
{
    rb->debugf("camera: BROKEN RULE: %s\n", about);
    rb->splashf(HZ, "Camera: %s", about);
}

void camera_preview(struct rect area)
{
    if (!rect_is_empty(area) && (area.x != 0 || area.w != LCD_WIDTH ||
                                 area.y < 0 || rect_bottom(area) > LCD_HEIGHT))
        complain("the preview isn't as wide as the screen");
    preview = area;
}

static int milliseconds_at(long tick)
{
    return tick * (1000 / HZ);
}

/* ---- pictures ---- */

/* A row of what it sees now */
static void see_row(fb_data *pixels, int y, int width, int height)
{
    /* as large as fits, the middle of it */
    int scale = MAX(width * 256 / CODE_WIDTH, height * 256 / CODE_HEIGHT);
    int left = (CODE_WIDTH - width * 256 / scale) / 2;
    int top = (CODE_HEIGHT - height * 256 / scale) / 2;
    const uint8_t *row = code + (top + y * 256 / scale) * CODE_WIDTH;

    if (!with_code) {
        scene_row(pixels, y, width, height, milliseconds_at(*rb->current_tick));
        return;
    }
    for (int x = 0; x < width; x++) {
        int grey = row[left + x * 256 / scale];
        pixels[x] = FB_RGBPACK(grey, grey, grey);
    }
}

/* A player's preview may need the memory of a plugin that isn't an overlay
 * (arena.h): what is there is gone */
static void spoil_arena(void)
{
    size_t size;
    void *arena = rb->plugin_get_buffer(&size);

    rb->memset(arena, 0xa5, size);
}

static void write_preview(void)
{
    spoil_arena();
    for (int y = 0; y < preview.h; y++) {
        see_row(strip, y, preview.w, preview.h);
        rb->lcd_bitmap(strip, preview.x, preview.y + y, preview.w, 1);
    }
}

static bool encode(int width, int height, int quality, long tick,
                   struct jpeg_output *output)
{
    const struct jpeg_picture picture = { width, height, quality };
    struct jpeg_encoder encoder;

    jpeg_begin(&encoder, output, &picture);
    for (int y = 0; y < height && !output->failed; y += JPEG_STRIP) {
        for (int row = 0; row < JPEG_STRIP && y + row < height; row++)
            scene_row(strip + row * width, y + row, width, height,
                      milliseconds_at(tick));
        jpeg_add_rows(&encoder, strip, width, JPEG_STRIP);
    }
    return jpeg_end(&encoder);
}

/* The pieces of one picture on their way to the app */
static struct {
    struct jpeg_output output;
    const struct camera_output *app;
    size_t bytes;
    int pieces, most_pieces;            /* it breaks off after so many */
    bool stopped;                       /* by the app */
} sending;

static bool send_piece(struct jpeg_output *output)
{
    if (sending.most_pieces && sending.pieces == sending.most_pieces)
        return false;
    sending.stopped = !sending.app->piece(sending.app->context,
                                          output->buffer, output->used);
    sending.bytes += output->used;
    sending.pieces++;
    output->used = 0;
    return !sending.stopped;
}

static enum camera_result send_frame_picture(const struct camera_output *app,
                                             int quality, long tick,
                                             int most_pieces)
{
    memset(&sending, 0, sizeof(sending));
    sending.output = (struct jpeg_output){
        .buffer = piece, .size = sizeof(piece), .flush = send_piece
    };
    sending.app = app;
    sending.most_pieces = most_pieces;

    bool whole = encode(open_mode->width, open_mode->height, quality, tick,
                        &sending.output);
    if (sending.stopped ||
        !app->end(app->context, sending.bytes, whole))
        return CAMERA_STOPPED;
    return whole ? CAMERA_OK : CAMERA_FAILED;
}

/* ---- stills ---- */

/* As the SL6806 does it: the picture is made in the arena and in most of the
 * framebuffer, and it is handed over from there, in this order. The app gets
 * the header first, from somewhere else. */
#define PLACES 5

static const struct { bool in_arena; size_t start, size; } places[PLACES] = {
    { true,  0x10000, 0x8000 },         /* 0x8d0000 */
    { false, 0x1b000, 0x7b00 },         /* 0x8b8000 */
    { false, 0x13000, 0x8000 },         /* 0x8b0000 */
    { false, 0x0b000, 0x8000 },         /* 0x8a8000 */
    { false, 0x03000, 0x8000 },         /* 0x8a0000 */
};

static struct {
    uint8_t jpeg[PLACES * 0x8000];
    const uint8_t *pieces[1 + PLACES];  /* the header and the others */
    size_t lengths[1 + PLACES];
    int count;
} still;

static uint8_t *framebuffer(void)
{
    return (uint8_t *)rb->lcd_set_viewport(NULL)->buffer->fb_ptr;
}

/* NULL: this simulator's player has no such place */
static uint8_t *place(int index)
{
    size_t size, end = places[index].start + places[index].size;
    uint8_t *arena = rb->plugin_get_buffer(&size);

    if (places[index].in_arena)
        return end <= size ? arena + places[index].start : NULL;
    return end <= FRAMEBUFFER_SIZE ? framebuffer() + places[index].start
                                   : NULL;
}

/* Of all that the app must leave alone */
static uint32_t lent_sum(void)
{
    size_t size;
    void *arena = rb->plugin_get_buffer(&size);

    return rb->crc_32(framebuffer(), FRAMEBUFFER_SIZE,
                      rb->crc_32(arena, size, 0xffffffff));
}

static void spoil_for_still(void)
{
    int top = LCD_HEIGHT / 12;

    spoil_arena();
    rb->lcd_set_foreground(LCD_RGBPACK(255, 0, 255));
    rb->lcd_fillrect(0, top, LCD_WIDTH, LCD_HEIGHT - top);
    rb->lcd_set_foreground(LCD_WHITE);
}

/* Up to where the picture's own data begin */
static size_t header_length(const uint8_t *jpeg)
{
    size_t at = 2;
    bool is_last;

    do {
        is_last = jpeg[at + 1] == 0xda;
        at += 2 + (jpeg[at + 2] << 8 | jpeg[at + 3]);
    } while (!is_last);
    return at;
}

/* Any lengths, odd ones too. false: it is too large. */
static bool lay_out_still(size_t size)
{
    size_t room = 0, done = header_length(still.jpeg);

    still.pieces[0] = still.jpeg;
    still.lengths[0] = done;
    still.count = 1;
    for (int i = 0; i < PLACES; i++)
        room += places[i].size;
    for (int i = 0; i < PLACES && done < size; i++) {
        size_t rest = size - done, most = MIN(rest, places[i].size), least;
        uint8_t *to = place(i);

        room -= places[i].size;
        least = rest > room ? rest - room : 1;
        if (least > most)
            return false;
        size_t length = least + rb->rand() % (most - least + 1);
        if (length < most)
            length |= 1;
        if (to)
            memcpy(to, still.jpeg + done, length);
        still.pieces[still.count] = to ? to : still.jpeg + done;
        still.lengths[still.count++] = length;
        done += length;
    }
    return done == size;
}

static enum camera_result send_still(const struct camera_output *app)
{
    uint32_t sum = lent_sum();
    size_t bytes = 0;
    int broken_in = 0;
    bool whole = true, wanted = true;

    for (int i = 0; i < still.count && whole && wanted; i++) {
        if (still_error && i == still_error) {
            whole = false;
            break;
        }
        wanted = app->piece(app->context, still.pieces[i], still.lengths[i]);
        bytes += still.lengths[i];
        if (!broken_in && lent_sum() != sum)
            broken_in = i + 1;
    }
    wanted = wanted && app->end(app->context, bytes, whole);
    if (broken_in || lent_sum() != sum) {
        rb->debugf("camera: piece %d of %d\n", broken_in, still.count);
        complain("lent memory was written to during a still");
    }
    return !wanted ? CAMERA_STOPPED : whole ? CAMERA_OK : CAMERA_FAILED;
}

enum camera_result camera_still(int quality,
                                const struct camera_output *output)
{
    struct jpeg_output jpeg = {
        .buffer = still.jpeg, .size = sizeof(still.jpeg)
    };

    if (!open_mode)
        return CAMERA_FAILED;
    if (!rect_is_empty(preview))
        complain("a still during the preview");
    spoil_for_still();
    if (too_large ||
        !encode(open_mode->width, open_mode->height,
                heeds_quality ? quality : USUAL_QUALITY, *rb->current_tick,
                &jpeg) ||
        !lay_out_still(jpeg.used))
        return CAMERA_TOO_LARGE;
    rb->debugf("camera: a still of %d bytes in %d pieces\n", (int)jpeg.used,
               still.count);
    return send_still(output);
}

/* ---- video ---- */

enum camera_result camera_video_begin(int quality, bool sound,
                                      const struct camera_output *output)
{
    if (!open_mode)
        return CAMERA_FAILED;
    video.output = output;
    video.quality = heeds_quality ? quality : USUAL_QUALITY;
    video.sound = sound && with_sound;
    video.start = video.next = *rb->current_tick;
    video.samples = video.frames = 0;
    return CAMERA_OK;
}

static bool send_sound(void)
{
    static int16_t samples[512];
    uint32_t first = milliseconds_at(video.start) * (SCENE_SOUND_RATE / 1000);
    uint32_t due = milliseconds_at(*rb->current_tick - video.start) *
                   (SCENE_SOUND_RATE / 1000);

    while (video.sound && video.samples + ARRAYLEN(samples) <= due) {
        int milliseconds = video.samples / (SCENE_SOUND_RATE / 1000);

        for (unsigned i = 0; i < ARRAYLEN(samples); i++)
            samples[i] = scene_sound(first + video.samples + i);
        video.samples += ARRAYLEN(samples);
        if (!video.output->sound(video.output->context, samples,
                                 ARRAYLEN(samples), milliseconds))
            return false;
    }
    return true;
}

static enum camera_result send_frame(void)
{
    int delay = late ? rb->rand() % (late * HZ / 1000 + 1) : 0;
    long taken = MAX(*rb->current_tick - delay, video.start);
    /* some are three times the size of others */
    int quality = MAX(video.quality - rb->rand() % 40, 10);
    enum camera_result result;

    if (happens(missing))
        return CAMERA_OK;
    if (!video.output->begin(video.output->context,
                             milliseconds_at(taken - video.start)))
        return CAMERA_STOPPED;
    result = send_frame_picture(video.output, quality, taken,
                                happens(broken) ? 1 : 0);
    return result == CAMERA_STOPPED ? CAMERA_STOPPED : CAMERA_OK;
}

static enum camera_result step_video(void)
{
    if (!send_sound())
        return CAMERA_STOPPED;
    if (TIME_BEFORE(*rb->current_tick, video.next))
        return CAMERA_OK;
    /* on the beat, and what is over is over */
    while (!TIME_BEFORE(*rb->current_tick, video.next))
        video.next = video.start + ++video.frames * HZ /
                                   open_mode->frames_per_second;
    if (fail_after && video.frames >= fail_after)
        return CAMERA_FAILED;
    return send_frame();
}

void camera_video_end(void)
{
    if (video.output)
        send_sound();
    video.output = NULL;
}

enum camera_result camera_step(bool *has_picture)
{
    enum camera_result result = CAMERA_OK;

    *has_picture = false;
    if (!open_mode)
        return CAMERA_FAILED;
    if (video.output)
        result = step_video();
    if (!rect_is_empty(preview) &&
        !TIME_BEFORE(*rb->current_tick, next_preview)) {
        write_preview();
        *has_picture = true;
        next_preview = *rb->current_tick + HZ / PREVIEW_HZ;
    }
    return result;
}
