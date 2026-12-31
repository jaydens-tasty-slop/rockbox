/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Where pictures go on the screen, on the PC: sizes from 1x1 to
 * 720x576, one after the other as in a file whose size keeps changing, in
 * every rotation and picture size. The screen is a heap block of just its
 * size, so the sanitizer sees any pixel put outside it. On a palette screen
 * its pixels are not packed here: that is the LCD driver's.
 *
 *     picture_test            every 101st size
 *     picture_test SECONDS    the others too, as far as it gets: all of them
 *                             in three minutes
 *     picture_test table      prints what common sizes come to
 *     picture_test layouts    prints where every size goes, for a diff of
 *                             two versions of video.c: a sum of all of them
 *                             and each SIZE_STEPth in full */
#include <stdlib.h>
#include <time.h>
#include "../video.c"

#ifndef VIDEO_ZOOM      /* (one picture size then, the shrunk one's) */
enum picture_size { PICTURE_FILL, PICTURE_FIT, PICTURE_ORIGINAL };
#define video_set_picture_size(size)    ((void)(size))
#define PICTURE_SIZES 1
#else
#define PICTURE_SIZES 3
#endif
#define ROTATIONS 3

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            printf("line %d: %dx%d codec %d rotation %d size %d zoom %d: %s\n", \
                   __LINE__, src_w, src_h, vid->codec, rot_pref, now_size, \
                   zoom, #condition); \
            exit(1); \
        } \
    } while (0)

static struct frame_buffer_t screen;
static struct viewport screen_viewport = { &screen };
static enum picture_size now_size;

static struct viewport *set_viewport(struct viewport *vp)
{
    (void)vp;
    return &screen_viewport;
}

#ifdef HAVE_LCD_PALETTE
/* The LCD driver, but without its clipping: nothing should need it. (A
 * picture so thin that shrinking leaves no width draws nothing, there too.) */
static void clear_display(void)
{
    memset(screen.fb_ptr, 0, LCD_WIDTH * LCD_HEIGHT * sizeof(fb_data));
}

static void bitmap_part(const fb_data *src, int src_x, int src_y, int stride,
                        int x, int y, int width, int height)
{
    CHECK(x >= 0 && width >= 0 && x + width <= LCD_WIDTH);
    CHECK(y >= 0 && height >= 0 && y + height <= LCD_HEIGHT);
    for (int row = 0; row < height; row++)
        memcpy(screen.fb_ptr + (y + row) * LCD_WIDTH + x,
               src + (src_y + row) * stride + src_x, width * sizeof(fb_data));
}

static void bitmap(const fb_data *src, int x, int y, int width, int height)
{
    bitmap_part(src, 0, 0, width, x, y, width, height);
}

#endif
static const struct plugin_api api = {
    .lcd_set_viewport = set_viewport,
    .memset = memset,
    .snprintf = snprintf,
#ifdef HAVE_LCD_PALETTE
    .lcd_clear_display = clear_display,
    .lcd_bitmap = bitmap,
    .lcd_bitmap_part = bitmap_part,
#endif
};
const struct plugin_api *rb = &api;

/* ---- decoders that draw a pattern: no pixel black, neighbours differ ---- */

static int next_w, next_h;
static bool corners_only;

static fb_data pattern(int x, int y)
{
    return 1 + (x * 31 + y * 1009) % 65521;
}

/* Part of a picture row, as a decoder draws it */
static void draw_piece(const struct video_target *t, int x, int y, int width)
{
    for (int i = x; i < x + width; i++)
        put_pixel(t->row0 + i * t->dx + y * t->dy,
                  pattern(i + t->crop_x, y + t->crop_y), t->pair);
    video_put_row(x, y, width);
}

/* In pieces of up to 16 pixels, as JPEG's blocks come */
static bool draw_pattern(video_layout_fn *layout_fn)
{
    const struct video_target *t = layout_fn(next_w, next_h);
    int step_x = corners_only ? MAX(t->disp_w - 1, 1) : 16;
    int step_y = corners_only ? MAX(t->disp_h - 1, 1) : 1;

    for (int y = 0; y < t->disp_h; y += step_y)
        for (int x = 0; x < t->disp_w; x += step_x)
            draw_piece(t, x, y, corners_only ? 1 : MIN(16, t->disp_w - x));
    return true;
}

bool mjpeg_init(void) { return true; }
bool mjpeg_decode(const uint8_t *data, uint32_t size, video_layout_fn *layout_fn)
{
    (void)data; (void)size;
    return draw_pattern(layout_fn);
}
bool mpeg_init(const uint8_t *extra, int extra_len, int width, int height)
{
    (void)extra; (void)extra_len; (void)width; (void)height;
    return true;
}
void mpeg_reset(void) { }
void mpeg_feed(const uint8_t *data, uint32_t size, uint32_t ms)
{
    (void)data; (void)size; (void)ms;
}
bool mpeg_next(video_layout_fn *layout_fn, bool show, uint32_t *ms)
{
    *ms = 0;
    return !show || draw_pattern(layout_fn);
}
bool mpeg_redraw(video_layout_fn *layout_fn) { return draw_pattern(layout_fn); }

/* ---- checks ---- */

static void check_geometry(void)
{
    const struct video_target *t = &target;

    CHECK(t->disp_w >= 0 && t->disp_w * zoom <= canvas.w);
    CHECK(t->disp_h >= 0 && t->disp_h * zoom <= canvas.h);
    CHECK(t->crop_x >= 0 && t->crop_x + t->disp_w <= out_w);
    CHECK(t->crop_y >= 0 && t->crop_y + t->disp_h <= out_h);
    /* as much lost on one side as on the other */
    CHECK(abs(out_w - t->disp_w - 2 * t->crop_x) <= 1);
    CHECK(abs(out_h - t->disp_h - 2 * t->crop_y) <= 1);
    if (now_size == PICTURE_ORIGINAL)
        CHECK(zoom == 1);
    if (zoom == 1)
        return;
    CHECK(t->shift == 0 && out_w == src_w && out_h == src_h);
    if (now_size == PICTURE_FIT)
        CHECK(t->disp_w == src_w && t->disp_h == src_h);
    else
        CHECK(t->disp_w * t->disp_h * 4 > src_w * src_h * 3);
}

/* A canvas pixel on the screen, worked out apart from video.c's own way */
static fb_data screen_pixel(int x, int y)
{
    int column = x, row = y;

    if (turned && rot_pref == ROTATE_CW)
    {
        column = LCD_WIDTH - 1 - y;
        row = x;
    }
    else if (turned)
    {
        column = y;
        row = LCD_HEIGHT - 1 - x;
    }
    return screen.fb_ptr[row * LCD_WIDTH + column];
}

/* Every screen pixel: the picture pixel its place says, or black */
static void check_pixels(void)
{
    const struct video_target *t = &target;
    int left = (canvas.w - t->disp_w * zoom) / 2;
    int top = (canvas.h - t->disp_h * zoom) / 2;

    for (int y = 0; y < canvas.h; y++)
        for (int x = 0; x < canvas.w; x++)
        {
            fb_data seen = screen_pixel(x, y);
            bool inside = x >= left && x < left + t->disp_w * zoom &&
                          y >= top && y < top + t->disp_h * zoom;
            fb_data expected = !inside ? 0 :
                pattern(t->crop_x + (x - left) / zoom,
                        t->crop_y + (y - top) / zoom);
            CHECK(seen == expected);
        }
}

#ifdef VIDEO_KEEP_BARS
/* A redraw between two bars: on a black screen only the rows between show
 * the picture; refused, nothing does */
static bool check_between(int bar_top, int bar_bottom)
{
    const struct video_target *t = &target;
    int left = (canvas.w - t->disp_w * zoom) / 2;

    memset(screen.fb_ptr, 0, LCD_WIDTH * LCD_HEIGHT * sizeof(fb_data));
    bool drew = video_redraw_between(bar_top, bar_bottom);
    for (int y = 0; y < canvas.h; y++)
        for (int x = 0; x < canvas.w; x++)
        {
            bool picture = drew && y >= bar_top && y < canvas.h - bar_bottom;
            CHECK(screen_pixel(x, y) == (!picture ? 0 :
                  pattern(t->crop_x + (x - left) / zoom, t->crop_y + y / zoom)));
        }
    return drew;
}
#endif

static void show(int w, int h)
{
    next_w = w;
    next_h = h;
    if (vid->codec == VC_MPEG)
        video_redraw();
    else
        video_decode(NULL, 0);
}

#define WIDEST  720
#define HIGHEST 576
#define SIZE_STEP 101

/* Every SIZE_STEPth size, from the one with this number */
static void many_sizes(enum vcodec codec, int first_size)
{
    struct track track = { .video = { codec, 1, 1, false } };
    long pictures = 0, drawn_whole = 0;
    int largest = 1;

    for (int size = 0; size < PICTURE_SIZES; size++)
        for (int rotation = 0; rotation < ROTATIONS; rotation++)
        {
            now_size = size;
            video_set_picture_size(size);
            video_init(&track, NULL, 0, rotation);
            for (int i = first_size; i < WIDEST * HIGHEST; i += SIZE_STEP)
            {
                int w = 1 + i % WIDEST, h = 1 + i / WIDEST;

                /* all of it: when zoomed more than twice, else of some */
                corners_only = true;
                show(w, h);
                check_geometry();
                largest = MAX(largest, zoom);
                pictures++;
                if (zoom > 2 || (w * 7 + h) % (zoom == 2 ? 11 : 1009) == 0)
                {
                    corners_only = false;
                    video_clear();
                    show(w, h);
                    check_pixels();
                    drawn_whole++;
#ifdef VIDEO_KEEP_BARS
                    if (codec == VC_MPEG)
                        check_between(w % 49, h % 27);
#endif
                }
            }
            /* what a header can claim */
            static const int huge[][2] = {
                { 65535, 65535 }, { 65535, 1 }, { 1, 65535 }, { 4096, 4096 } };
            for (int i = 0; i < 4 && codec == VC_MJPEG; i++)
            {
                show(huge[i][0], huge[i][1]);
                check_geometry();
            }
        }
    video_close();
    printf("%dx%d codec %d: %ld pictures, %ld checked by the pixel, "
           "zoom up to %d\n", LCD_WIDTH, LCD_HEIGHT, codec, pictures,
           drawn_whole, largest);
}

#ifdef VIDEO_KEEP_BARS
/* Sizes that cover the screen (as far as bars go) must be drawn between
 * bars of the player's sizes, or the test above only sees refusals */
static void between_bars(void)
{
    static const int sizes[][2] = {
        { 160, 120 }, { 160, 128 }, { 320, 240 }, { 352, 288 } };
    struct track track = { .video = { VC_MPEG, 1, 1, false } };

    now_size = PICTURE_FILL;
    video_set_picture_size(PICTURE_FILL);
    corners_only = false;
    for (int rotation = 0; rotation < ROTATE_NEVER; rotation++)
        for (unsigned i = 0; i < sizeof(sizes) / sizeof(*sizes); i++)
        {
            video_init(&track, NULL, 0, rotation);
            show(sizes[i][0], sizes[i][1]);
            CHECK(check_between(48, 26));
            CHECK(check_between(0, 0));
            if (zoom == 2)
                CHECK(!check_between(47, 26));
            video_clear();      /* all of it is due */
            CHECK(!check_between(48, 26));
            video_close();
        }
    printf("%dx%d: drawn between bars\n", LCD_WIDTH, LCD_HEIGHT);
}
#endif

/* Uncompressed video goes through video.c's own drawing: some sizes, each
 * from a heap block of just the picture's size */
static void raw_sizes(void)
{
    struct track track = { .video = { VC_BGR24, 1, 1, true } };
    long pictures = 0;

    for (int size = 0; size < PICTURE_SIZES; size++)
        for (int rotation = 0; rotation < ROTATIONS; rotation++)
            for (int i = size + rotation; i < WIDEST * HIGHEST; i += 97)
            {
                int w = track.video.width = 1 + i % WIDEST;
                int h = track.video.height = 1 + i / WIDEST;
                uint32_t bytes = ((w * 3 + 3) & ~3) * h;
                uint8_t *data = calloc(bytes, 1);

                now_size = size;
                video_set_picture_size(size);
                video_init(&track, NULL, 0, rotation);
                CHECK(video_decode(data, bytes));
                check_geometry();
                video_close();
                free(data);
                pictures++;
            }
    printf("%dx%d raw: %ld pictures\n", LCD_WIDTH, LCD_HEIGHT, pictures);
}

static void print_table(void)
{
    static const int sizes[][2] = {
        { 128, 96 }, { 160, 120 }, { 160, 128 }, { 128, 160 }, { 176, 144 },
        { 220, 176 }, { 240, 180 }, { 320, 240 }, { 320, 180 }, { 160, 90 },
        { 160, 68 }, { 192, 108 }, { 200, 112 }, { 120, 90 }, { 106, 80 },
        { 80, 60 }, { 64, 48 }, { 320, 80 }, { 352, 288 }, { 320, 256 } };
    static const char *const names[] = { "fill", "fit", "original" };
    struct track track = { .video = { VC_MJPEG, 1, 1, false } };

    for (unsigned i = 0; i < sizeof(sizes) / sizeof(*sizes); i++)
        for (int size = 0; size < PICTURE_SIZES; size++)
        {
            int w = sizes[i][0], h = sizes[i][1];
            printf("%dx%d %s", w, h, names[size]);
            for (int rotation = 0; rotation <= ROTATE_NEVER; rotation += 2)
            {
                video_set_picture_size(size);
                video_init(&track, NULL, 0, rotation);
                show(w, h);
                int cover_w = target.disp_w * zoom, cover_h = target.disp_h * zoom;
                char scale[8];
                snprintf(scale, sizeof(scale), target.shift ? "1/%d" : "%dx",
                         target.shift ? 1 << target.shift : zoom);
                printf(" | %s %s %dx%d, lost %d%%, screen %d%%",
                       turned ? "turned" : "upright", scale, cover_w, cover_h,
                       100 - 100 * target.disp_w * target.disp_h / (out_w * out_h),
                       100 * cover_w * cover_h / (LCD_WIDTH * LCD_HEIGHT));
            }
            printf("\n");
        }
}

/* What layout() decided, in full */
static int format_layout(char *text, size_t size)
{
    const struct video_target *t = &target;
    char description[48];

    video_describe(description, sizeof(description));
#ifdef HAVE_LCD_PALETTE
    int origin = 0, first_pixel = top * LCD_WIDTH + left;
#else
    int origin = canvas.origin - fb, first_pixel = t->row0 - fb;
#endif
    return snprintf(text, size,
                    "%dx%d turned %d canvas %d %d %d %dx%d out %dx%d zoom %d "
                    "at %d %d %d pair %d shift %d crop %d %d disp %dx%d %s\n",
                    src_w, src_h, turned, origin, canvas.dx, canvas.dy,
                    canvas.w, canvas.h, out_w, out_h, zoom, first_pixel,
                    t->dx, t->dy, t->pair, t->shift, t->crop_x, t->crop_y,
                    t->disp_w, t->disp_h, description);
}

static void print_layouts(void)
{
    static const enum vcodec codecs[] = { VC_MJPEG, VC_MPEG, VC_BGR24 };

    for (int run = 0; run < 3 * PICTURE_SIZES * ROTATIONS; run++)
    {
        const int size = run / 3 % PICTURE_SIZES;
        const int rotation = run / 3 / PICTURE_SIZES;
        struct track track = { .video = { codecs[run % 3], 1, 1, false } };
        uint64_t sum = 0;

        video_set_picture_size(size);
        video_init(&track, NULL, 0, rotation);
        printf("codec %d size %d rotation %d\n", track.video.codec, size, rotation);
        for (int i = 0; i < WIDEST * HIGHEST; i++)
        {
            char text[256];
            layout(1 + i % WIDEST, 1 + i / WIDEST);
            int length = format_layout(text, sizeof(text));
            for (int k = 0; k < length; k++)
                sum = (sum ^ (unsigned char)text[k]) * 0x100000001b3u;
            if (i % SIZE_STEP == 0)
                fputs(text, stdout);
        }
        printf("sum of all %016llx\n", (unsigned long long)sum);
        video_close();
    }
}

static void other_sizes(int seconds)
{
    time_t end = time(NULL) + seconds;
    int first = 1;

    for (; first < SIZE_STEP && time(NULL) < end; first++)
    {
        many_sizes(VC_MJPEG, first);
        many_sizes(VC_MPEG, first);
    }
    printf("%d of %d parts of all sizes\n", first, SIZE_STEP);
}

int main(int argc, char **argv)
{
    screen.fb_ptr = malloc(LCD_WIDTH * LCD_HEIGHT * sizeof(fb_data));
    if (argc > 1 && !strcmp(argv[1], "table"))
        print_table();
    else if (argc > 1 && !strcmp(argv[1], "layouts"))
        print_layouts();
    else
    {
        many_sizes(VC_MJPEG, 0);
        many_sizes(VC_MPEG, 0);
        raw_sizes();
#ifdef VIDEO_KEEP_BARS
        between_bars();
#endif
        if (argc > 1)
            other_sizes(atoi(argv[1]));
    }
    free(screen.fb_ptr);
    return 0;
}
