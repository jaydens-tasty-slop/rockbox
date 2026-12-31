/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Photos and videos from a camera with every kind of trouble, on the PC:
 * "take_test FOLDER".
 *
 * The camera is in here: its pictures are random bytes between the right
 * first and last two. FOLDER is best in memory (/dev/shm). */
#include "card.h"
#include "avi_format.h"
#include "avi_repair.h"
#include "exif.h"
#include "photo.h"
#include "recorder.h"

#define RATE  15
#define SOUND 16000

static char path[512];
static uint8_t buffer[32768];
static struct avi_index video_index;
static const struct avi_memory memory = { buffer, sizeof(buffer),
                                          &video_index };
static uint8_t picture[70000];

static bool file_is_there(void)
{
    return access(path, F_OK) == 0;
}

static size_t make_picture(size_t size)
{
    for (size_t i = 0; i < size; i++)
        picture[i] = random_number(256);
    picture[0] = picture[size - 2] = 0xff;
    picture[1] = 0xd8;
    picture[size - 1] = 0xd9;
    return size;
}

/* ---- the camera ---- */

static struct {
    size_t picture_size, piece_size;
    long breaks_at;                     /* -1: never */
    bool is_too_large;                  /* a still, for its memory */
    const struct camera_output *video;
} camera;
static uint8_t thumbnail[EXIF_MOST_THUMBNAIL + 1];
static struct photo_order order = {
    .path = path, .quality = 80, .thumbnail = thumbnail, .buffer = buffer,
    .buffer_size = sizeof(buffer),
};

int camera_sound_rate(void)
{
    return SOUND;
}

/* The bytes in pieces. *whole: none are missing. false: the app stops. */
static bool send(const struct camera_output *output, bool *whole)
{
    size_t size = camera.picture_size;

    *whole = camera.breaks_at < 0;
    if (!*whole)
        size = MIN(size, (size_t)camera.breaks_at);
    for (size_t at = 0; at < size; at += camera.piece_size)
        if (!output->piece(output->context, picture + at,
                           MIN(camera.piece_size, size - at)))
            return false;
    return output->end(output->context, size, *whole);
}

enum camera_result camera_still(int quality, const struct camera_output *output)
{
    bool whole;

    (void)quality;
    if (camera.is_too_large)
        return CAMERA_TOO_LARGE;
    if (!send(output, &whole))
        return CAMERA_STOPPED;
    return whole ? CAMERA_OK : CAMERA_FAILED;
}

enum camera_result camera_video_begin(int quality, bool sound,
                                      const struct camera_output *output)
{
    (void)quality;
    (void)sound;
    camera.video = output;
    return CAMERA_OK;
}

void camera_video_end(void)
{
    camera.video = NULL;
}

/* ---- photos ---- */

static void check_photo(uint32_t size)
{
    int file = open(path, O_RDONLY);
    uint32_t place, found;
    static uint8_t bytes[200000];
    size_t rest = camera.picture_size - 2;

    CHECK(read(file, bytes, sizeof(bytes)) == (ssize_t)size);
    CHECK(bytes[0] == 0xff && bytes[1] == 0xd8);
    CHECK(!memcmp(bytes + size - rest, picture + 2, rest));
    bool wanted = order.thumbnail_size &&
                  order.thumbnail_size <= EXIF_MOST_THUMBNAIL;
    CHECK(exif_find_thumbnail(file, &place, &found) == wanted);
    if (wanted) {
        CHECK(found == order.thumbnail_size);
        CHECK(!memcmp(bytes + place, thumbnail, found));
        CHECK(place + found == size - rest);
    }
    close(file);
}

static void test_photos(void)
{
    static const size_t thumbnails[] = { 0, 1, 3000, EXIF_MOST_THUMBNAIL,
                                         EXIF_MOST_THUMBNAIL + 1 };
    struct tm taken = { .tm_year = 126, .tm_mon = 11, .tm_mday = 22 };
    int kept = 0, full = 0, failed = 0;
    uint32_t size;

    for (int i = 0; i < 6000; i++) {
        camera.picture_size = make_picture(4 + random_number(60000));
        order.thumbnail_size = thumbnails[i % ARRAYLEN(thumbnails)];
        order.taken = i % 2 ? &taken : NULL;
        /* the header can be cut anywhere, after its first byte too */
        camera.piece_size = i % 3 == 0 ? 1 + random_number(20000)
                            : i % 3 == 1 ? 1 + random_number(700) : 32768;
        camera.breaks_at = i % 7 ? -1 : (long)random_number(
                                            camera.picture_size);
        card_size = i % 4 ? (off_t)1 << 40 : (off_t)random_number(80000);
        enum photo_result result = photo_take(&order, &size);
        CHECK(file_is_there() == (result == PHOTO_TAKEN));
        CHECK(result != PHOTO_FAILED || camera.breaks_at >= 0);
        if (result == PHOTO_TAKEN) {
            CHECK(camera.breaks_at < 0);
            check_photo(size);
            kept++;
        } else
            *(result == PHOTO_CARD_FULL ? &full : &failed) += 1;
        remove(path);
    }
    /* what isn't a JPEG at all */
    make_picture(1000);
    picture[1] = 0;
    camera.breaks_at = -1;
    card_size = (off_t)1 << 40;
    CHECK(photo_take(&order, &size) == PHOTO_FAILED && !file_is_there());
    camera.is_too_large = true;
    CHECK(photo_take(&order, &size) == PHOTO_TOO_LARGE && !file_is_there());
    camera.is_too_large = false;
    printf("photos: %d kept, %d card full, %d broke off\n", kept, full,
           failed);
}

/* ---- videos ---- */

/* Shares of 100 */
struct trouble { int missing, broken, late_ms, sound_gap; };

static bool give_sound(int *given, int milliseconds, int gap)
{
    static int16_t samples[512];
    int due = milliseconds * (SOUND / 1000);

    while (*given + (int)ARRAYLEN(samples) <= due) {
        if ((int)random_number(1000) < gap)
            *given += SOUND;            /* a second of it is lost */
        else if (!camera.video->sound(camera.video->context, samples,
                                      ARRAYLEN(samples),
                                      *given / (SOUND / 1000)))
            return false;
        *given += ARRAYLEN(samples);
    }
    return true;
}

static bool give_frame(int milliseconds, const struct trouble *trouble)
{
    bool whole;

    if ((int)random_number(100) < trouble->missing)
        return true;
    milliseconds -= random_number(trouble->late_ms + 1);
    camera.picture_size = make_picture(100 + random_number(20000));
    camera.piece_size = 16384;
    camera.breaks_at = (int)random_number(100) < trouble->broken
                     ? (long)random_number(camera.picture_size) : -1;
    return camera.video->begin(camera.video->context,
                               MAX(milliseconds, 0)) &&
           send(camera.video, &whole);
}

/* Records for so many seconds, or until something is full. Returns how many
 * seconds it was. */
static int record(int seconds, const struct trouble *trouble,
                  enum recorder_end *end)
{
    int sound = 0, frame;

    for (frame = 0; frame < seconds * RATE; frame++) {
        int milliseconds = frame * 1000 / RATE;
        bool goes_on = give_sound(&sound, milliseconds, trouble->sound_gap) &&
                       give_frame(milliseconds, trouble);
        test_tick = milliseconds / 10;
        *end = recorder_check();
        CHECK(goes_on || *end != RECORDER_GOES_ON);
        if (*end != RECORDER_GOES_ON)
            break;
    }
    return frame / RATE;
}

static void check_video(int seconds, const struct trouble *trouble)
{
    struct avi_format format;
    uint32_t pictures;

    CHECK(avi_read_info(path, &format, &pictures));
    if (pictures == 0) {                /* its end isn't there: mend it */
        off_t before = card_size;
        card_size = (off_t)1 << 40;
        CHECK(avi_repair_all(path, &memory) == AVI_DONE);
        card_size = before;
        CHECK(avi_read_info(path, &format, &pictures));
    }
    /* as long as it took, to a fraction of a second */
    CHECK((int)pictures <= seconds * RATE + RATE + 3);
    /* the end is where the last picture was, if hardly any came */
    CHECK(trouble->missing > 50 ||
          (int)pictures >= seconds * RATE - RATE - 3);
}

static void test_videos(void)
{
    static const struct trouble troubles[] = {
        { 0, 0, 0, 0 }, { 30, 0, 0, 0 }, { 0, 30, 0, 0 }, { 0, 0, 150, 0 },
        { 0, 0, 0, 5 }, { 20, 20, 100, 5 }, { 95, 3, 60, 0 },
    };
    static const struct camera_mode mode = { 320, 180, RATE };
    int whole = 0, full = 0, empty = 0;

    for (int i = 0; i < 1400; i++) {
        enum recorder_end end = RECORDER_GOES_ON;
        const struct trouble *trouble = &troubles[i % ARRAYLEN(troubles)];
        bool small_card = i % 2;

        test_tick = 0;
        card_size = small_card ? (off_t)random_number(3000000) : (off_t)1 << 40;
        if (!recorder_start(path, &mode, 80, i % 3, 1 << 30, &memory)) {
            CHECK(small_card);
            remove(path);
            continue;
        }
        int seconds = record(1 + i % 20, trouble, &end);
        enum avi_result result = recorder_stop();
        CHECK(!recorder_is_on());
        CHECK(small_card || result == AVI_DONE || result == AVI_EMPTY);
        CHECK(file_is_there() == (result != AVI_EMPTY));
        if (result == AVI_EMPTY) {
            empty++;
            continue;
        }
        if (result != AVI_FAILED || seconds > 0)
            check_video(seconds, trouble);
        *(end == RECORDER_GOES_ON ? &whole : &full) += 1;
        remove(path);
    }
    printf("videos: %d whole, %d card full, %d empty\n", whole, full, empty);
}

/* The recorder stops before the card is full */
static void test_reserve(void)
{
    static const struct camera_mode mode = { 320, 180, RATE };
    static const struct trouble none;
    enum recorder_end end;

    test_tick = 0;
    card_size = (off_t)1 << 40;
    CHECK(!recorder_start(path, &mode, 80, true, 1024, &memory));
    CHECK(recorder_start(path, &mode, 80, true, 3 * 1024, &memory));
    record(1000, &none, &end);
    CHECK(end == RECORDER_CARD_FULL && recorder_stop() == AVI_DONE);
    CHECK(recorder_bytes() < 2200 * 1024);
    remove(path);
}

int main(int count, char **words)
{
    snprintf(path, sizeof(path), "%s/take", count > 1 ? words[1] : ".");
    memset(thumbnail, 0x5a, sizeof(thumbnail));
    test_photos();
    test_videos();
    test_reserve();
    puts("take: all good");
    return 0;
}
