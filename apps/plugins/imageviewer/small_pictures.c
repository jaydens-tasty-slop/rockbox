/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "small_pictures.h"

#define ALIGNMENT sizeof(long)

static struct
{
    unsigned char *start, *end;
    unsigned char *next;                /* what is free */
    fb_data *finished[SMALL_PICTURE_SIZES];
} pictures;

static void forget_all(void)
{
    rb->memset(pictures.finished, 0, sizeof(pictures.finished));
    pictures.next = pictures.start;
}

void small_pictures_start(void *memory, size_t size)
{
    pictures.start = (unsigned char *)ALIGN_UP((uintptr_t)memory, ALIGNMENT);
    pictures.end = (unsigned char *)memory + size;
    forget_all();
}

size_t small_pictures_memory(void)
{
    return pictures.end > pictures.start ? pictures.end - pictures.start : 0;
}

int small_picture_index(int divisor)
{
    int index = 0;
    while (divisor >>= 1)
        index++;
    return index;
}

fb_data *small_picture_find(int divisor)
{
    return pictures.finished[small_picture_index(divisor)];
}

void *small_picture_room(size_t size)
{
    if (size > small_pictures_memory())
        return NULL;
    if (pictures.next > pictures.end || size > (size_t)(pictures.end - pictures.next))
        forget_all();
    return pictures.next;
}

void small_picture_keep(int divisor, int width, int height)
{
    pictures.finished[small_picture_index(divisor)] = (fb_data *)pictures.next;
    pictures.next += ALIGN_UP((size_t)width * height * FB_DATA_SZ, ALIGNMENT);
}

void small_picture_draw(struct image_info *info, int x, int y, int width, int height)
{
    rb->lcd_bitmap_part(info->data, info->x + x, info->y + y,
                        STRIDE(SCREEN_MAIN, info->width, info->height),
                        x + MAX(0, (LCD_WIDTH - info->width) / 2),
                        y + MAX(0, (LCD_HEIGHT - info->height) / 2), width, height);
}
