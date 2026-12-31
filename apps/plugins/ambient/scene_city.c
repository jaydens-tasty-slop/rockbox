/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A city by a river at night. People come home and go to bed, cars drive
 * along the bank, and it all shows in the water. */
#include "scene.h"

#define MAX_BUILDINGS 12
#define MAX_FLOORS    20
#define MAX_WINDOWS   7                 /* on a floor */
#define CARS          6
#define BANK          (LCD_HEIGHT * 76 / 100)
#define BANK_HEIGHT   SIZED(7)
#define FAR_BUILDINGS 14

struct building {
    int16_t x, width, height;           /* px */
    uint8_t floors, windows;
    uint8_t lit[MAX_FLOORS];            /* a bit for each window */
};
struct car { int x, speed; };           /* 1/16 px, and that a second */

struct city {
    struct building buildings[MAX_BUILDINGS];
    int16_t far_heights[FAR_BUILDINGS];
    struct car cars[CARS];
    int count, look, time;
};
SCENE_STATE(city);

static const struct {
    ui_color sky[3];
    ui_color far, wall, bank;
    ui_color windows[3];
} looks[] = {
    { { 0x141A3C, 0x54386C, 0xE08058 }, 0x4C3860, 0x141226, 0x0C0A16,
      { 0xFFC860, 0xFFE0A0, 0xFFA848 } },
    { { 0x02040C, 0x081024, 0x16264A }, 0x0E1830, 0x05080F, 0x04060C,
      { 0xFFC860, 0xFFE8B8, 0x9CC8FF } },
    { { 0x202C34, 0x3C4C54, 0x7C8484 }, 0x505C62, 0x242C32, 0x1A2024,
      { 0xFFD890, 0xFFE8C0, 0xE8F0F0 } },
};

/* ---- the buildings ---- */

static int window_pitch(void)  { return SIZED(9); }
static int floor_pitch(void)   { return SIZED(12); }
static int window_width(void)  { return MAX(SIZED(4), 2); }
static int window_height(void) { return MAX(SIZED(6), 3); }

static struct rect window_area(const struct building *building, int floor,
                               int window)
{
    int margin = (building->width - building->windows * window_pitch() +
                  window_pitch() - window_width()) / 2;

    return (struct rect){
        building->x + margin + window * window_pitch(),
        BANK - building->height + SIZED(8) + floor * floor_pitch(),
        window_width(), window_height()
    };
}

static ui_color window_color(int building, int floor, int window)
{
    /* most of them the first, warm one */
    static const uint8_t kinds[8] = { 0, 1, 0, 2, 0, 1, 0, 0 };
    int kind = kinds[(building * 5 + floor * 3 + window) & 7];

    return looks[city->look].windows[kind];
}

static void build(struct building *building, int x)
{
    int windows = random_between(3, UI_SMALL ? 5 : MAX_WINDOWS - 1);
    int floors = random_between(5, 11) + random_below(MAX_FLOORS - 11);

    *building = (struct building){
        .x = x, .width = windows * window_pitch() + SIZED(6),
        .windows = windows, .floors = floors,
        .height = floors * floor_pitch() + SIZED(10),
    };
    for (int i = 0; i < floors; i++)
        building->lit[i] = rb->rand() & rb->rand();
}

static void build_city(void)
{
    int x = -SIZED(12);

    while (x < LCD_WIDTH && city->count < MAX_BUILDINGS) {
        struct building *building = &city->buildings[city->count++];
        build(building, x);
        x += building->width + random_between(-SIZED(2), SIZED(10));
    }
    for (int i = 0; i < FAR_BUILDINGS; i++)
        city->far_heights[i] = LCD_HEIGHT * random_between(22, 60) / 100;
}

/* ---- what happens ---- */

static void switch_window(int index, int floor, int window)
{
    struct building *building = &city->buildings[index];

    building->lit[floor] ^= 1 << window;
    scene_changed(window_area(building, floor, window));
}

static void switch_random_window(void)
{
    int index = random_below(city->count);
    const struct building *building = &city->buildings[index];

    switch_window(index, random_below(building->floors),
                  random_below(building->windows));
}

static void start_car(struct car *car)
{
    bool goes_right = random_below(2);
    int speed = random_between(SIZED_SUB(22), SIZED_SUB(40));

    car->x = goes_right ? -SIZED_SUB(random_between(10, 200))
                        : UI_SUBPIXELS(LCD_WIDTH) +
                          SIZED_SUB(random_between(10, 200));
    car->speed = goes_right ? speed : -speed;
}

static void drive(struct car *car, int elapsed)
{
    int far_out = SIZED_SUB(220);

    car->x += car->speed * elapsed / HZ;
    if (car->x < -far_out || car->x > UI_SUBPIXELS(LCD_WIDTH) + far_out)
        start_car(car);
}

static void tick(int elapsed)
{
    city->time += elapsed;
    for (int i = 0; i < CARS; i++)
        drive(&city->cars[i], elapsed);
    if (happens_every(HZ, elapsed))
        switch_random_window();
    /* the bank and the river */
    scene_changed((struct rect){ 0, BANK, LCD_WIDTH, LCD_HEIGHT - BANK });
}

static void tell_colors(int look)
{
    const ui_color *sky = looks[look].sky, *windows = looks[look].windows;
    const ui_color colors[] = {
        looks[look].wall, sky[0], sky[1], sky[2], looks[look].far,
        windows[0], windows[1], windows[2], looks[look].bank,
        ui_mix(sky[1], sky[2], 50), ui_mix(sky[0], sky[1], 50),
        ui_mix(looks[look].wall, windows[0], 40), ui_mix(sky[2], 0, 55),
    };

    few_colors_choose(colors, ARRAYLEN(colors));
}

static void enter(int look)
{
    tell_colors(look);
    memset(city, 0, sizeof(*city));
    city->look = look;
    build_city();
    for (int i = 0; i < CARS; i++) {
        start_car(&city->cars[i]);
        city->cars[i].x = random_below(UI_SUBPIXELS(LCD_WIDTH));
    }
    canvas_gradient(0, BANK, looks[look].sky, 3);
    /* the river is the sky again, upside down and darker */
    const ui_color river[] = {
        ui_mix(looks[look].sky[2], 0, 55), ui_mix(looks[look].sky[1], 0, 60),
        ui_mix(looks[look].sky[0], 0, 40),
    };
    canvas_gradient(BANK, LCD_HEIGHT, river, 3);
}

/* ---- drawing ---- */

static void draw_far_buildings(void)
{
    int width = LCD_WIDTH / FAR_BUILDINGS + 1;

    for (int i = 0; i < FAR_BUILDINGS; i++)
        ui_fill((struct rect){ i * width, BANK - city->far_heights[i], width,
                               city->far_heights[i] }, looks[city->look].far);
}

static void draw_building(int index)
{
    const struct building *building = &city->buildings[index];
    struct rect wall = { building->x, BANK - building->height,
                         building->width, building->height };

    ui_fill(wall, looks[city->look].wall);
    if (!ui_visible(wall))
        return;
    for (int floor = 0; floor < building->floors; floor++)
        for (int window = 0; window < building->windows; window++)
            if (building->lit[floor] & 1 << window)
                ui_fill(window_area(building, floor, window),
                        window_color(index, floor, window));
}

/* What stands `height` over the bank shows this far below it */
static int mirrored_y(int height)
{
    return BANK + BANK_HEIGHT + height * 6 / 10;
}

/* The water moves what shows in it to and fro, more the nearer it is */
static int swayed(int x, int y)
{
    int near = 1 + (y - BANK) * 4 / (LCD_HEIGHT - BANK);

    return x + sine(y * 90 + city->time * 6) * near * SIZED(3) /
               (4 * SINE_ONE) +
           sine(y * 37 - city->time * 4) * near / (2 * SINE_ONE);
}

static void draw_mirrored(struct rect light, ui_color color)
{
    int top = mirrored_y(BANK - rect_bottom(light));
    int bottom = MIN(mirrored_y(BANK - light.y), LCD_HEIGHT);
    int faded = 150 * (LCD_HEIGHT - top) / (LCD_HEIGHT - BANK) + 30;

    for (int y = top; y < bottom; y++)
        ui_fill_alpha((struct rect){ swayed(light.x, y), y, light.w, 1 },
                      color, faded);
}

static void draw_mirrored_building(int index)
{
    const struct building *building = &city->buildings[index];

    ui_fill_alpha((struct rect){ building->x, BANK, building->width,
                                 mirrored_y(building->height) - BANK },
                  looks[city->look].wall, 150);
    for (int floor = 0; floor < building->floors; floor++)
        for (int window = 0; window < building->windows; window++) {
            struct rect light = window_area(building, floor, window);
            if (building->lit[floor] & 1 << window &&
                mirrored_y(BANK - rect_bottom(light)) < LCD_HEIGHT)
                draw_mirrored(light, window_color(index, floor, window));
        }
}

static void draw_car(const struct car *car)
{
    bool goes_right = car->speed > 0;
    int y = BANK + (goes_right ? BANK_HEIGHT * 2 / 3 : BANK_HEIGHT / 3);
    ui_color color = goes_right ? 0xFFF4D8 : 0xFF3820;
    struct rect lamp = { car->x / 16, y, MAX(SIZED(3), 2), MAX(SIZED(2), 1) };
    struct rect in_water = { lamp.x, BANK - SIZED(6), lamp.w, SIZED(8) };

    /* its glow is on the bank only */
    struct rect before = ui_clip((struct rect){ 0, BANK, LCD_WIDTH,
                                                BANK_HEIGHT });
    ui_circle_sub(car->x + 16, UI_SUBPIXELS(y) + 8, SIZED_SUB(5), color, 70);
    ui_clip_restore(before);
    ui_fill(lamp, color);
    draw_mirrored(in_water, color);
}

static void draw(void)
{
    canvas_draw();
    if (ui_visible((struct rect){ 0, 0, LCD_WIDTH, BANK })) {
        draw_far_buildings();
        for (int i = 0; i < city->count; i++)
            draw_building(i);
    }
    if (!ui_visible((struct rect){ 0, BANK, LCD_WIDTH, LCD_HEIGHT }))
        return;
    for (int i = 0; i < city->count; i++)
        draw_mirrored_building(i);
    ui_fill((struct rect){ 0, BANK, LCD_WIDTH, BANK_HEIGHT },
            looks[city->look].bank);
    for (int i = 0; i < CARS; i++)
        draw_car(&city->cars[i]);
}

/* A window that is touched goes on or off, or else one somewhere */
static void touch(int x, int y)
{
    for (int i = city->count - 1; i >= 0; i--) {
        const struct building *building = &city->buildings[i];
        struct rect first = window_area(building, 0, 0);
        int window = (x - first.x) / window_pitch();
        int floor = (y - first.y) / floor_pitch();

        if (x >= first.x && y >= first.y && window < building->windows &&
            floor < building->floors) {
            switch_window(i, floor, window);
            return;
        }
    }
    switch_random_window();
}

const struct scene city_scene = {
    .name = AMBIENT_CITY,
    .action = AMBIENT_WINDOW,
    .looks = { AMBIENT_DUSK, AMBIENT_MIDNIGHT, AMBIENT_MIST },
    .swatch = { 0x54386C, 0xFFC860 }, .frames_per_second = 10,
    .enter = enter, .tick = tick, .draw = draw, .touch = touch,
};
