/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2007 Copyright Kévin Ferrare based on work by Pierre Delore
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/

#include "plugin.h"

/* Touch players with the plugin UI library: tap to spin (at the end) */
#if defined(HAVE_TOUCHSCREEN) && defined(HAVE_MODERN_PLUGINS)
#define NATIVE_TOUCH
#include "lib/ui/ui.h"
#include "plugintexts/jackpot.h"
#include "plugintexts/jackpot_english.h"
#else
#include "lib/pluginlib_actions.h"
#include "lib/picture.h"
#include "lib/pluginlib_exit.h"
#endif

#define NB_PICTURES 9
#define NB_SLOTS 3

#ifdef NATIVE_TOUCH
#define PICTURE_ROTATION_STEPS 64
#else

#if (CONFIG_KEYPAD == IPOD_1G2G_PAD) \
    || (CONFIG_KEYPAD == IPOD_3G_PAD) \
    || (CONFIG_KEYPAD == IPOD_4G_PAD)
#define JACKPOT_QUIT PLA_UP
#define JACKPOT_PLAY PLA_SELECT
#elif CONFIG_KEYPAD == YP3_PAD   /* Left is PLA_LEFT: PLA_CANCEL never fires */
/* a long Select quits, so a turn starts on the release: started on the
 * press, its animation outlasted the hold and the quit never came */
#define JACKPOT_QUIT PLA_EXIT
#define JACKPOT_PLAY PLA_SELECT_REL
#else
#define JACKPOT_QUIT PLA_CANCEL
#define JACKPOT_PLAY PLA_SELECT
#endif

const struct button_mapping* plugin_contexts[]={pla_main_ctx};

#define PICTURE_HEIGHT (BMPHEIGHT_jackpot_slots/(NB_PICTURES+1))
#if NB_SCREENS==1
#define PICTURE_ROTATION_STEPS PICTURE_HEIGHT
#else
#define REMOTE_PICTURE_HEIGHT (BMPHEIGHT_jackpot_slots_remote/(NB_PICTURES+1))
#define PICTURE_ROTATION_STEPS REMOTE_PICTURE_HEIGHT
#endif

/* FIXME: would be nice to have better graphics ... */
#include "pluginbitmaps/jackpot_slots.h"
#if NB_SCREENS==2
#include "pluginbitmaps/jackpot_slots_remote.h"
#endif

const struct picture jackpot_pictures[]={
    {jackpot_slots, BMPWIDTH_jackpot_slots, BMPHEIGHT_jackpot_slots, 
            PICTURE_HEIGHT},
#if NB_SCREENS==2
    {jackpot_slots_remote,BMPWIDTH_jackpot_slots_remote, 
            BMPHEIGHT_jackpot_slots_remote, REMOTE_PICTURE_HEIGHT}
#endif
};

#define SLEEP_TIME (HZ/200)
#endif /* !NATIVE_TOUCH */

struct jackpot
{
    /* A slot can display "NB_PICTURES" pictures
       A picture is moving up, it can take PICTURE_ROTATION_STEPS
       to move a single picture completely.
       So values in slot_state are comprised between
       0 and NB_PICTURES*PICTURE_ROTATION_STEPS
     */
    int slot_state[NB_SLOTS];
    /*
       The real state of the picture in pixels on each screen
       Different from slot_state because of the synchronised
       rotation between different sized bitmaps on remote and main screen
     */
    int state_y[NB_SCREENS][NB_SLOTS];
    int money;
};

static void jackpot_init(struct jackpot* game)
{
    game->money=20;
    for(int i=0;i<NB_SLOTS;i++){
        game->slot_state[i]=(rb->rand()%NB_PICTURES)*PICTURE_ROTATION_STEPS;
        FOR_NB_SCREENS(j)
            game->state_y[j][i]=-1;
    }
}

static int jackpot_get_result(struct jackpot* game)
{
    int i=NB_SLOTS-1;
    int multiple=1;
    int result=0;
    for(;i>=0;i--)
    {
        result+=game->slot_state[i]*multiple/PICTURE_ROTATION_STEPS;
        multiple*=10;
    }
    return(result);
}

/* What pays: a picture's number for each digit, the best first */
static const struct payout { short result, gain; } payouts[] = {
    { 111, 20 }, {   0, 15 }, { 333, 10 }, { 222, 8 }, { 555, 5 },
    { 777,  4 }, { 251,  4 }, { 510,  4 }, { 686, 3 }, { 585, 3 },
    { 282,  3 }, { 484,  3 }, { 787,  2 }, { 383, 2 }, {  80, 2 },
};

static int jackpot_get_gain(struct jackpot* game)
{
    int result=jackpot_get_result(game);
    for(unsigned i=0;i<ARRAYLEN(payouts);i++)
        if(payouts[i].result==result)
            return(payouts[i].gain);
    return(0);
}

/* Pay for a turn and choose how many steps each slot turns; returns their
 * sum, 0 without money */
static int jackpot_start_turn(struct jackpot* game, int nb_turns[NB_SLOTS])
{
    int total=0;
    if(game->money<=0)
        return(0);
    game->money--;
    for(int i=0;i<NB_SLOTS;i++)
    {
        nb_turns[i]=(rb->rand()%15+5)*PICTURE_ROTATION_STEPS;
        total+=nb_turns[i];
    }
    return(total);
}

#ifndef NATIVE_TOUCH

/*Call when the program exit*/
static void jackpot_exit(void)
{
}

static void jackpot_display_slot_machine(struct jackpot* game, struct screen* display)
{
    char str[20];
    int i;
    bool changes=false;
    const struct picture* picture= &(jackpot_pictures[display->screen_type]);
    int pos_x=(display->getwidth()-NB_SLOTS*(picture->width+1))/2;
    int pos_y=(display->getheight()-(picture->slide_height))/2;
    for(i=0;i<NB_SLOTS;i++)
    {
        int state_y=
                (picture->slide_height*game->slot_state[i])/PICTURE_ROTATION_STEPS;
        int previous_state_y=game->state_y[display->screen_type][i];
        if(state_y==previous_state_y)
            continue;/*no need to update the picture
                       as it's the same as previous displayed one*/
        changes=true;
        game->state_y[display->screen_type][i]=state_y;
        vertical_picture_draw_part(display, picture, state_y, pos_x, pos_y);
        pos_x+=(picture->width+1);
    }
    if(changes){
        rb->snprintf(str,sizeof(str),"money : $%d", game->money);
        display->puts(0, 0, str);
        display->update();
    }
}


static void jackpot_info_message(struct screen* display, char* message)
{
    int xpos, ypos;
    int message_height, message_width;
    display->getstringsize(message, &message_width, &message_height);
    xpos=(display->getwidth()-message_width)/2;
    ypos=display->getheight()-message_height;
    rb->screen_clear_area(display, 0, ypos, display->getwidth(),
                          message_height);
    display->putsxy(xpos,ypos,message);
    display->update();
}

static void jackpot_print_turn_result(struct jackpot* game,
                               int gain, struct screen* display)
{
    char str[20];
    if (gain==0)
    {
        jackpot_info_message(display, "None ...");
        if (game->money<=0)
            jackpot_info_message(display, "You lose...STOP to quit");
    }
    else
    {
        rb->snprintf(str,sizeof(str),"You win %d$",gain);
        jackpot_info_message(display, str);
    }
    display->update();
}

/* A turn; true if the player quit during its animation */
static bool jackpot_play_turn(struct jackpot* game)
{
    /* How many pattern? */
    int nb_turns[NB_SLOTS];
    int gain,turns_remaining=jackpot_start_turn(game, nb_turns);
    if(turns_remaining==0)
        return false;
    FOR_NB_SCREENS(d)
    {
        rb->screens[d]->clear_display();
        jackpot_info_message(rb->screens[d],"Good luck");
    }
    /* Jackpot Animation */
    while(turns_remaining>0)
    {
        for(int i=0;i<NB_SLOTS;i++)
        {
            if(nb_turns[i]>0)
            {
                nb_turns[i]--;
                game->slot_state[i]++;
                if(game->slot_state[i]>=PICTURE_ROTATION_STEPS*NB_PICTURES)
                    game->slot_state[i]=0;
                turns_remaining--;
            }
        }
        FOR_NB_SCREENS(d)
            jackpot_display_slot_machine(game, rb->screens[d]);
        rb->sleep(SLEEP_TIME);
#if CONFIG_KEYPAD == YP3_PAD
        /* the animation's whole-screen updates take seconds on this LCD,
         * longer than a quitting hold */
        int action = pluginlib_getaction(TIMEOUT_NOBLOCK, plugin_contexts,
                                         ARRAYLEN(plugin_contexts));
        if (action == JACKPOT_QUIT)
            return true;
        exit_on_usb(action);
#endif
    }
    gain=jackpot_get_gain(game);
    if(gain!=0)
        game->money+=gain;
    FOR_NB_SCREENS(d)
        jackpot_print_turn_result(game, gain, rb->screens[d]);
    return false;
}

enum plugin_status plugin_start(const void* parameter)
{
    int action;
    struct jackpot game;
    (void)parameter;
    atexit(jackpot_exit);

    jackpot_init(&game);

    FOR_NB_SCREENS(i){
        rb->screens[i]->clear_display();
        jackpot_display_slot_machine(&game, rb->screens[i]);
    }
    /*Empty the event queue*/
    rb->button_clear_queue();
    while (true)
    {
        action = pluginlib_getaction(TIMEOUT_BLOCK,
                                plugin_contexts, ARRAYLEN(plugin_contexts));
        switch ( action )
        {
            case JACKPOT_QUIT:
                return PLUGIN_OK;
            case JACKPOT_PLAY:
                if (jackpot_play_turn(&game))
                    return PLUGIN_OK;
                break;

            default:
                exit_on_usb(action);
                break;
        }
    }
    return PLUGIN_OK;
}

#else /* NATIVE_TOUCH */

enum { ID_SPIN = 1 };

enum {
    CHECK_HZ = 20,                      /* have the slots stopped? */
    TICKS_PER_PICTURE = HZ / 8,         /* of a turning slot, on average */
    PAYOUT_COLUMNS = 3, PAYOUT_ROWS = 5,
    PAYOUT_HEIGHT = 18,                 /* a row's */
};

static struct jackpot game;
static struct ui_anim turning[NB_SLOTS];        /* steps still to go */
static bool spinning;
static int last_gain = -1;                      /* -1: no turn yet */

/* ---- the pictures ---- */

/* A picture is thick lines with round ends in a 100 x 100 box, drawn in
 * order; one without a length is a disc. All are original drawings. */
struct piece { unsigned char x0, y0, x1, y1, width; ui_color color; };

#ifdef HAVE_LCD_PALETTE                 /* few colours: some do for two */
#define BROWN   NAVY
#define PAPER   WHITE
#define FRAME   YELLOW
#define DASH    NAVY
#else
#define BROWN   0x7A4E2B
#define PAPER   0xFBF6EA                /* what the pictures are printed on */
#define FRAME   0xC79A3A
#define DASH    0xC9C0AE
#endif
#define RED     0xD23B3B
#define NAVY    0x2F4468
#define BLUE    0x2F86C8
#define YELLOW  0xE9A81E
#define GREEN   0x4C9A48
#define PURPLE  0x8650B4
#define WHITE   0xFFFFFF

static const struct piece heart[] = {
    { 33, 38, 50, 64, 34, RED }, { 67, 38, 50, 64, 34, RED },
    { 30, 33, 30, 33, 9, WHITE },
};
static const struct piece spade[] = {
    { 50, 50, 50, 82, 9, NAVY }, { 38, 85, 62, 85, 9, NAVY },
    { 50, 32, 33, 57, 30, NAVY }, { 50, 32, 67, 57, 30, NAVY },
};
static const struct piece gem[] = {
    { 50, 24, 26, 50, 16, BLUE }, { 26, 50, 50, 78, 16, BLUE },
    { 50, 78, 74, 50, 16, BLUE }, { 74, 50, 50, 24, 16, BLUE },
    { 50, 40, 50, 60, 34, BLUE }, { 40, 40, 50, 30, 6, WHITE },
};
static const struct piece flower[] = {
    { 50, 26, 50, 26, 28, YELLOW }, { 73, 43, 73, 43, 28, YELLOW },
    { 64, 70, 64, 70, 28, YELLOW }, { 36, 70, 36, 70, 28, YELLOW },
    { 27, 43, 27, 43, 28, YELLOW }, { 50, 50, 50, 50, 26, BROWN },
};
static const struct piece apple[] = {
    { 38, 58, 40, 64, 42, GREEN }, { 62, 58, 60, 64, 42, GREEN },
    { 50, 40, 54, 20, 6, BROWN }, { 62, 25, 72, 20, 12, GREEN },
    { 32, 50, 30, 56, 7, WHITE },
};
static const struct piece plane[] = {
    { 50, 22, 50, 78, 14, BLUE }, { 50, 42, 18, 56, 11, BLUE },
    { 50, 42, 82, 56, 11, BLUE }, { 50, 76, 34, 84, 8, BLUE },
    { 50, 76, 66, 84, 8, BLUE }, { 50, 28, 50, 28, 7, WHITE },
};
static const struct piece person[] = {
    { 50, 24, 50, 24, 22, BROWN }, { 50, 44, 50, 58, 16, RED },
    { 50, 44, 28, 56, 8, RED }, { 50, 44, 72, 56, 8, RED },
    { 48, 60, 38, 84, 9, NAVY }, { 52, 60, 62, 84, 9, NAVY },
};
static const struct piece block[] = {
    { 34, 34, 66, 34, 24, PURPLE }, { 34, 42, 66, 42, 24, PURPLE },
    { 34, 50, 66, 50, 24, PURPLE }, { 34, 58, 66, 58, 24, PURPLE },
    { 34, 66, 66, 66, 24, PURPLE }, { 32, 30, 48, 30, 6, WHITE },
};
/* the empty picture still has to be told from a missing one */
static const struct piece blank[] = {
    { 34, 50, 66, 50, 6, DASH },
};

static const struct picture_art {
    const struct piece *pieces;
    int count;
} pictures[NB_PICTURES] = {
#define ART(pieces) { pieces, ARRAYLEN(pieces) }
    ART(heart), ART(spade), ART(gem), ART(flower), ART(apple), ART(plane),
    ART(person), ART(block), ART(blank),
#undef ART
};

/* For players with few colours at a time, the largest areas first */
static void share_colors(void)
{
    static const ui_color colors[] = {
        PAPER, FRAME, BLUE, RED, NAVY, GREEN, PURPLE, YELLOW, BROWN,
    };

    ui_use_colors(colors, ARRAYLEN(colors));
}

/* A place in the 100 x 100 box, in 1/16 px */
static int in_box(int start, int size, int percent)
{
    return UI_SUBPIXELS(start) + UI_SUBPIXELS(size) * percent / 100;
}

static void draw_picture(struct rect r, int picture)
{
    const struct picture_art *art = &pictures[picture];

    if (!ui_visible(r))
        return;
    for (int i = 0; i < art->count; i++) {
        const struct piece *piece = &art->pieces[i];
        ui_line_sub(in_box(r.x, r.w, piece->x0), in_box(r.y, r.h, piece->y0),
                    in_box(r.x, r.w, piece->x1), in_box(r.y, r.h, piece->y1),
                    UI_SUBPIXELS(r.w) * piece->width / 100, piece->color,
                    255);
    }
}

/* ---- the screen ---- */

struct layout {
    struct rect status, slots, payouts, button;
};

static struct layout make_layout(void)
{
    struct rect area = ui_screen_area();
    struct layout layout;

    rect_cut_top(&area, ui_metrics.header + ui_metrics.gap / 2);
    layout.button = ui_cut_buttons(&area);
    rect_cut_bottom(&area, ui_metrics.gap);
    layout.payouts = rect_cut_bottom(&area, PAYOUT_ROWS * PAYOUT_HEIGHT);
    rect_cut_bottom(&area, ui_metrics.gap);
    layout.status = rect_cut_top(&area, ui_metrics.text + ui_metrics.gap);
    layout.slots = area;
    return layout;
}

static void draw_status(struct rect r)
{
    char money[48], gain[48];
    const char *news = "";
    ui_color color = ui_colors.text_dim;

    rb->snprintf(money, sizeof(money),
                 ui_has_few_lines() ? "$%d" : ui_tr(JACKPOT_MONEY),
                 game.money);
    if (spinning)
        news = ui_tr(JACKPOT_GOOD_LUCK);
    else if (last_gain > 0) {
        rb->snprintf(gain, sizeof(gain), ui_tr(JACKPOT_YOU_WIN), last_gain);
        news = gain;
        color = ui_colors.positive;
    } else if (game.money == 0) {
        news = ui_tr(JACKPOT_NO_MONEY);
        color = ui_colors.negative;
    } else if (last_gain == 0)
        news = ui_tr(JACKPOT_NO_WIN);
    ui_text_pair(r, money, ui_colors.text, news, color);
}

/* The slot's window: the picture that is leaving and the next, which comes
 * up from below */
static void draw_slot(struct rect window, int slot)
{
    const int total = NB_PICTURES * PICTURE_ROTATION_STEPS;
    int state = (game.slot_state[slot] - ui_anim_value(&turning[slot]) +
                 3 * total) % total;
    int picture = state / PICTURE_ROTATION_STEPS;
    int up = state % PICTURE_ROTATION_STEPS * window.h /
             PICTURE_ROTATION_STEPS;
    int side = MIN(window.w, window.h) - 4;

    ui_fill_round(window, 6, PAPER);
    struct rect previous = ui_clip(rect_inset(window, 0, 2));
    struct rect place = rect_offset(rect_centered(window, side, side), 0, -up);
    draw_picture(place, picture);
    if (up)
        draw_picture(rect_offset(place, 0, window.h),
                     (picture + 1) % NB_PICTURES);
    ui_clip_restore(previous);
    if (ui_anim_running(&turning[slot]))
        ui_animate(window);
}

/* The place of a slot. They stand in the same order in every language. */
static struct rect slot_place(struct rect slots, int slot, int gap)
{
    bool mirrored = ui_mirror_pause();
    struct rect place = rect_column(slots, slot, NB_SLOTS, gap);

    ui_mirror_resume(mirrored);
    return place;
}

static struct rect slot_window(struct rect slots, int slot)
{
    return slot_place(rect_inset(slots, 6, 6), slot, 5);
}

static void draw_slots(struct rect r)
{
    ui_target(r, ID_SPIN);
    ui_fill_round(r, ui_metrics.radius, FRAME);
    for (int slot = 0; slot < NB_SLOTS; slot++)
        draw_slot(slot_window(r, slot), slot);
}

static void draw_payout(struct rect r, const struct payout *payout)
{
    bool won = !spinning && last_gain > 0 &&
               jackpot_get_result(&game) == payout->result;
    char gain[4];
    struct rect strip = rect_cut_left(&r, NB_SLOTS * (r.h - 1));

    ui_fill_round(strip, 4, PAPER);
    for (int slot = 0, unit = 100; slot < NB_SLOTS; slot++, unit /= 10) {
        struct rect place = slot_place(strip, slot, 0);
        draw_picture(rect_centered(place, r.h - 1, r.h - 1),
                     payout->result / unit % 10);
    }
    rb->snprintf(gain, sizeof(gain), "%d", payout->gain);
    rect_cut_left(&r, 3);
    ui_digits(rect_centered(r, r.w, r.h * 2 / 3), gain,
              won ? ui_colors.positive : ui_colors.text, UI_LEFT);
}

static void draw_payouts(struct rect r)
{
    for (int i = 0; i < (int)ARRAYLEN(payouts); i++)
        draw_payout(rect_cell(r, i / PAYOUT_ROWS, PAYOUT_COLUMNS,
                              i % PAYOUT_ROWS, PAYOUT_ROWS, 2),
                    &payouts[i]);
}

static void game_draw(void)
{
    struct rect area = ui_screen_area();
    struct layout layout = make_layout();

    ui_header(&area, "Jackpot", true);
    draw_status(layout.status);
    draw_slots(layout.slots);
    draw_payouts(layout.payouts);
    ui_button(layout.button, ui_tr(game.money > 0 || spinning
                                   ? JACKPOT_SPIN : JACKPOT_NEW_GAME),
              spinning ? UI_SECONDARY : UI_PRIMARY, ID_SPIN);
}

/* ---- playing ---- */

static void new_game(void)
{
    jackpot_init(&game);
    spinning = false;
    last_gain = -1;
    memset(turning, 0, sizeof(turning));
    ui_set_tick_rate(0);
}

static void spin(void)
{
    const int total = NB_PICTURES * PICTURE_ROTATION_STEPS;
    int steps[NB_SLOTS];

    if (spinning)
        return;
    if (jackpot_start_turn(&game, steps) == 0) {
        new_game();
        return;
    }
    for (int slot = 0; slot < NB_SLOTS; slot++) {
        game.slot_state[slot] = (game.slot_state[slot] + steps[slot]) % total;
        ui_anim_start(&turning[slot], steps[slot], 0,
                      steps[slot] / PICTURE_ROTATION_STEPS * TICKS_PER_PICTURE,
                      UI_EASE_OUT);
    }
    spinning = true;
    ui_set_tick_rate(CHECK_HZ);
}

/* Only while the slots turn */
static void game_tick(void)
{
    for (int slot = 0; slot < NB_SLOTS; slot++)
        if (ui_anim_running(&turning[slot]))
            return;
    spinning = false;
    last_gain = jackpot_get_gain(&game);
    game.money += last_gain;
    ui_set_tick_rate(0);
    ui_redraw();
}

static void open_menu(void)
{
    const char *const entries[] = { ui_tr(JACKPOT_NEW_GAME) };
    const struct ui_app_menu menu = {
        .title = "Jackpot", .entries = entries,
        .count = ARRAYLEN(entries), .help = ui_tr(JACKPOT_HELP),
        .about = ui_tr(JACKPOT_ABOUT),
    };

    if (ui_app_menu(&menu) == 0)
        new_game();
}

static bool game_event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_ACTIVATE:
        spin();
        return true;
    case UI_KEY_MENU:
        open_menu();
        return true;
    default:
        return false;
    }
}

static const struct ui_screen game_screen = {
    .name = "game", .enter = share_colors, .draw = game_draw, .event = game_event,
    .tick = game_tick,
};

enum plugin_status plugin_start(const void* parameter)
{
    static const struct ui_app jackpot = {
        .name = "jackpot", .first = &game_screen, .texts = &jackpot_texts,
    };

    (void)parameter;
    jackpot_init(&game);
    return ui_run(&jackpot);
}

#endif /* NATIVE_TOUCH */
