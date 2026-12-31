/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "gallery_pictures.h"
#include "memory.h"

#define MOST_SHOTS  2000                /* older ones aren't listed */
#define LIST_SHARE  16                  /* of the memory, a 16th at most */
#define MOST_PLACES 3

/* Picture number i goes into place i % place_count, so the present one and
 * its two neighbours never take each other's */
static struct place {
    int index;                          /* -1: free */
    enum picture_state state;
    struct loaded_picture picture;      /* its pixels are here */
} places[MOST_PLACES];
static int place_count;

static struct shot *shots;
static int shot_count;
static int most_width, most_height;
static void *work;
static size_t work_size;

static void forget_pictures(void)
{
    for (int i = 0; i < MOST_PLACES; i++)
        places[i].index = -1;
}

bool gallery_open(int width, int height)
{
    size_t picture_bytes = ALIGN_UP(width * height * sizeof(fb_data), 32);
    size_t size;
    uint8_t *memory = memory_after(0, &size);
    int most_shots = MIN(size / LIST_SHARE / sizeof(*shots), MOST_SHOTS);
    size_t list_bytes = ALIGN_UP(most_shots * sizeof(*shots), 32);

    shots = (struct shot *)memory;
    shot_count = place_count = 0;
    forget_pictures();
    work_size = picture_bytes + PICTURE_WORK_SIZE;
    if (size < list_bytes + work_size)
        return false;
    most_width = width;
    most_height = height;
    memory += list_bytes;
    size -= list_bytes + work_size;
    while (place_count < MOST_PLACES && size >= picture_bytes) {
        places[place_count++].picture.pixels = (fb_data *)memory;
        memory += picture_bytes;
        size -= picture_bytes;
    }
    work = memory;
    if (place_count == 0)               /* it stays where it was made */
        places[place_count++].picture.pixels = work;
    shot_count = roll_list(shots, most_shots);
    return true;
}

int gallery_count(void)
{
    return shot_count;
}

const struct shot *gallery_shot(int index)
{
    return &shots[index];
}

enum picture_state gallery_picture(int index, struct loaded_picture *picture)
{
    const struct place *place;

    if (index < 0 || index >= shot_count)
        return PICTURE_WAITS;
    place = &places[index % place_count];
    if (place->index != index)
        return PICTURE_WAITS;
    *picture = place->picture;
    return place->state;
}

static bool load(int index, enum picture_detail detail)
{
    struct place *place = &places[index % place_count];
    struct loaded_picture picture;

    if (!picture_load(&shots[index], detail, most_width, most_height, work,
                      work_size, &picture))
        return false;
    memmove(place->picture.pixels, picture.pixels,
            picture.width * picture.height * sizeof(fb_data));
    place->picture.width = picture.width;
    place->picture.height = picture.height;
    return true;
}

/* true: it is better now */
static bool improve(int index)
{
    struct place *place = &places[index % place_count];

    if (place->index != index) {
        place->index = index;
        place->state = PICTURE_WAITS;
        if (load(index, PICTURE_ROUGH)) {
            place->state = PICTURE_IS_ROUGH;
            return true;
        }
    }
    if (place->state > PICTURE_IS_ROUGH)
        return false;
    /* a rough one is better than none */
    if (load(index, PICTURE_FINE))
        place->state = PICTURE_IS_READY;
    else if (place->state == PICTURE_WAITS || place->picture.pixels == work)
        place->state = PICTURE_IS_BAD;
    else
        place->state = PICTURE_IS_READY;
    return true;
}

bool gallery_load_next(int shown, int *index)
{
    static const int8_t order[MOST_PLACES] = { 0, 1, -1 };

    for (int i = 0; i < place_count; i++) {
        *index = shown + order[i];
        if (*index >= 0 && *index < shot_count && improve(*index))
            return true;
    }
    return false;
}

bool gallery_delete(int index)
{
    if (!roll_delete(&shots[index]))
        return false;
    shot_count--;
    memmove(shots + index, shots + index + 1,
            (shot_count - index) * sizeof(*shots));
    forget_pictures();                  /* they all have other numbers */
    return true;
}
