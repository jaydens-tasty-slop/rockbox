/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The drawing functions that all games share never write outside the screen
 * buffer, wherever they are asked to draw: random calls, address checks. */
#define HOST_NO_MAIN
#include "host.cpp"
#include <Arduboy2.h>
#include <ArduboyFX.h>
#include <Sprites.h>
#include <SpritesB.h>
#include <Tinyfont.h>
#define ARDBITMAP_SBUF Arduboy2Base::sBuffer
#include <ArdBitmap.h>

static const long CALLS = 1500000;
static const int FX_PICTURES = 32, FX_SPACE = 16384;
static const int FAR = 400;     /* a line to a place further off takes long */

static Arduboy2 arduboy;
static ArdBitmap<WIDTH, HEIGHT> ardbitmap;
static Tinyfont tinyfont(Arduboy2::sBuffer, WIDTH, HEIGHT);
/* room for three pictures of 255x255 with masks, before and after too */
static uint8_t memory[3 * 65536];
static uint8_t *const picture = memory + 65536;

void setup() {}
void loop() {}

static int between(int low, int high)
{
    return low + (int)(host_random() % (high - low + 1));
}

static int16_t place(int size)
{
    switch (host_random() % 6) {
    case 0: return between(-300, 300);
    case 1: return between(-32768, 32767);
    case 2: return between(size - 10, size + 2);
    default: return between(-40, size + 8);
    }
}

static int16_t near_place(int size)
{
    int16_t at = place(size);
    return at < -FAR || at > FAR ? at % FAR : at;
}

static void draw(int what)
{
    int16_t x = place(WIDTH), y = place(HEIGHT);
    int16_t x0 = near_place(WIDTH), y0 = near_place(HEIGHT);
    int16_t x1 = near_place(WIDTH), y1 = near_place(HEIGHT);
    int16_t x2 = near_place(WIDTH), y2 = near_place(HEIGHT);
    bool large = host_random() % 4 == 0;
    uint8_t w = between(1, large ? 255 : 64), h = between(1, large ? 255 : 40);
    uint8_t radius = between(0, large ? 255 : 20);
    uint8_t color = host_random() % 3, frame = host_random() % 3;
    uint8_t align = host_random() % 16, mirror = host_random() % 2;
    picture[0] = w;
    picture[1] = h;
    switch (what) {
    case 0: arduboy.drawPixel(x, y, color); break;
    case 1: arduboy.drawCircle(x, y, radius, color); break;
    case 2: arduboy.fillCircle(x, y, radius, color); break;
    case 3: arduboy.drawLine(x0, y0, x1, y1, color); break;
    case 4: arduboy.drawRect(x, y, w, h, color); break;
    case 5: arduboy.fillRect(x0, y, w, h, color); break;
    case 6: arduboy.drawFastHLine(x, y, w, color); break;
    case 7: arduboy.drawFastVLine(x, y, h, color); break;
    case 8: arduboy.drawRoundRect(x, y, w, h, radius, color); break;
    case 9: arduboy.fillRoundRect(x0, y, w, h, radius, color); break;
    case 10: arduboy.fillTriangle(x0, y0, x1, y1, x2, y2, color); break;
    case 11: arduboy.drawBitmap(x, y, picture, w, h, color); break;
    case 12: arduboy.drawSlowXYBitmap(x, y, picture, w, h, color); break;
    case 13: Sprites::drawOverwrite(x, y, picture, frame); break;
    case 14: Sprites::drawSelfMasked(x, y, picture, frame); break;
    case 15: Sprites::drawErase(x, y, picture, frame); break;
    case 16: Sprites::drawPlusMask(x, y, picture, frame); break;
    case 17: Sprites::drawExternalMask(x, y, picture, picture, frame, 0); break;
    case 18: SpritesB::drawOverwrite(x, y, picture, frame); break;
    case 19: SpritesB::drawPlusMask(x, y, picture, frame); break;
    case 20: SpritesB::drawExternalMask(x, y, picture, picture, frame, 0); break;
    case 21:
        tinyfont.setTextColor(color);
        tinyfont.printChar(between(32, 126), x, y);
        break;
    case 22:
        arduboy.setTextSize(between(1, 4));
        arduboy.setCursor(x, y);
        arduboy.write((uint8_t)host_random());
        break;
    case 23: ardbitmap.drawBitmap(x, y, picture, w, h, color, align, mirror); break;
    case 24:
        h = (h & 0xf8) | 8;
        ardbitmap.drawBitmapResized(x, y, picture, w, h, color, align, mirror,
                                    between(20, 100) / 100.0f);
        break;
    case 25:
        FX::drawBitmap(x, y, host_random() % FX_PICTURES * FX_SPACE, frame,
                       host_random() % 64);
        break;
    }
}

/* An FX data file: pictures of random size, each with its size before it */
static void make_fx_file(const char *name)
{
    FILE *file = fopen(name, "wb");
    if (!file)
        exit(2);
    for (int i = 0; i < FX_PICTURES; i++) {
        int w = between(1, 300), h = between(1, 120);
        uint8_t size[4] = { (uint8_t)(w >> 8), (uint8_t)w, 0, (uint8_t)h };
        fseek(file, i * FX_SPACE, SEEK_SET);
        fwrite(size, 1, sizeof(size), file);
        fwrite(memory, 1, FX_SPACE - sizeof(size), file);
    }
    fclose(file);
    host_data = name;
}

int main()
{
    host_end_ms = ~0ul;
    for (unsigned i = 0; i < sizeof(memory); i++)
        memory[i] = host_random();
    make_fx_file("fxdata.bin");
    for (long call = 0; call < CALLS; call++)
        draw(call % 26);
    return 0;
}
