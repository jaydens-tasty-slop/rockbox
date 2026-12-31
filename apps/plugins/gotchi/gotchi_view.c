/* Tamagotchi P1 screen drawing: the 32x16 dot matrix is drawn with a one pixel
 * gap between dots, the eight icons on a row above it with a selector arrow
 * over the active one. GPL-2.0-or-later, see LICENSE. */
#include "gotchi_view.h"
#include "icons.h"

#define COL_BG    0xb4c496
#define COL_INK   0x1c2418
#define COL_ICON  0x6c7c58

static void draw_icon(int n, int x, int y, int size)
{
    for (int r = 0; r < 9; r++) {
        const uint8_t *p = icon_bitmaps + n * 18 + r * 2;
        unsigned bits = p[0] | (p[1] << 8);
        for (int c = 0; c < 9; c++) {
            if (bits & (1u << c))
                gotchi_fill(x + c * size, y + r * size, size, size, COL_ICON);
        }
    }
}

static void draw_arrow(int x, int y, int size)
{
    for (int r = 0; r < 3; r++)
        gotchi_fill(x + (1 + r) * size, y + r * size, (5 - 2 * r) * size, size,
                    COL_INK);
}

void gotchi_draw(const struct tama_screen *s, const struct gotchi_layout *at)
{
    int dot = at->dot, icon = at->icon;

    gotchi_fill(at->x, at->y, VIEW_COLS * dot, at->h, COL_BG);
    for (int i = 0; i < VIEW_ICONS; i++) {
        int x = at->x + i * 4 * dot + (4 * dot - 9 * icon + 1) / 2;

        draw_icon(i, x, at->y + 10 * icon, icon);
        if (s->icon & (1u << i))
            draw_arrow(x + icon, at->y + 4 * icon, icon);
    }

    for (int y = 0; y < VIEW_ROWS; y++) {
        for (int x = 0; x < VIEW_COLS; x++) {
            if (s->row[y] & (1u << x))
                gotchi_fill(at->x + x * dot, at->y + 24 * icon + y * dot,
                            dot - 1, dot - 1, COL_INK);
        }
    }
}
