/* Shared Rockbox glue for the small3dlib / tinyphysicsengine demos: a
 * software framebuffer (s3l_size.h), status strip, start/pause menu and input. Released
 * under CC0.
 *
 * A demo defines S3LRB_NAME, S3LRB_HINT (status strip hint), S3LRB_HELP and
 * S3LRB_ABOUT (word lists for display_text), optionally S3LRB_SETTINGS (a
 * void function(void) shown as "Settings" in the menu), and implements
 *   static void demo_init(void);
 *   static void demo_frame(unsigned keys, int dt_ms);
 * demo_frame renders into s3lrb_fb (via s3lrb_set_pixel) and handles input;
 * keys holds the S3LRB_KEY_* bits held this frame.
 * Holding SELECT+UP for S3LRB_MENU_MS (default 500; demos that use the
 * chord in play define 1000) opens the menu; below that, the chord is hidden
 * from demo_frame.
 *
 * Touch players (S3LRB_TOUCH) have demo_touch.h instead: the demo defines
 * S3LRB_TOUCH_DEMO, the members of struct touch_demo it uses, and TEXTS_FOR_
 * and its name in lang/. keys then are the stick's directions, if it uses
 * that. */
#include "plugin.h"
#include "s3l_size.h"
#ifdef S3LRB_TOUCH
#include "lib/demo_touch.h"
#define S3LRB_KEY_UP STICK_UP
#define S3LRB_KEY_DOWN STICK_DOWN
#define S3LRB_KEY_LEFT STICK_LEFT
#define S3LRB_KEY_RIGHT STICK_RIGHT
#define S3LRB_KEY_SELECT 0
#else
#define S3LRB_KEY_UP BUTTON_UP
#define S3LRB_KEY_DOWN BUTTON_DOWN
#define S3LRB_KEY_LEFT BUTTON_LEFT
#define S3LRB_KEY_RIGHT BUTTON_RIGHT
#define S3LRB_KEY_SELECT BUTTON_SELECT
#include "lib/display_text.h"
#include "lib/key_words.h"
#include "lib/helper.h"
#include "lib/playback_control.h"
#include "lib/hint_strip.h"
#endif

#if LCD_PIXELFORMAT == RGB565SWAPPED
#define S3LRB_FROM565(c) ((fb_data)((((c) >> 8) | ((c) << 8)) & 0xffff))
#elif LCD_PIXELFORMAT == RGB565
#define S3LRB_FROM565(c) ((fb_data)(c))
#else
#define S3LRB_FROM565(c) FB_RGBPACK((((c) >> 11) << 3), ((((c) >> 5) & 63) << 2), (((c) & 31) << 3))
#endif

static fb_data s3lrb_fb[S3LRB_W * S3LRB_H];

static inline void s3lrb_set_pixel(int x, int y, uint8_t r, uint8_t g, uint8_t b)
{
  s3lrb_fb[y * S3LRB_W + x] = FB_RGBPACK(r, g, b);
}

static void demo_init(void);
static void demo_frame(unsigned keys, int dt_ms);

#ifdef S3LRB_TOUCH

static void s3lrb_frame(int dt_ms)
{
  demo_frame(demo_stick(), dt_ms);
}

#define S3LRB_PLUGIN_START \
  enum plugin_status plugin_start(const void *parameter) \
  { \
    static char *const about[] = { S3LRB_ABOUT, "", "small3dlib and", \
      "tinyphysicsengine by", "drummyfish, CC0." }; \
    static const struct touch_demo touch = { \
      .about = about, .about_count = ARRAYLEN(about), \
      .canvas = s3lrb_fb, .width = S3LRB_W, .height = S3LRB_H, \
      .frame = s3lrb_frame, S3LRB_TOUCH_DEMO \
    }; \
    (void)parameter; \
    demo_init(); \
    return demo_run(&touch); \
  }

#else /* the keys */

#ifdef TS17_LARK
/* Ring chords can't be pressed on the TS17: a tap of on/off opens the menu */
#undef S3LRB_MENU_MS
#define S3LRB_MENU_MS 1
#define S3LRB_MENU_KEYS BUTTON_POWER
#else
#ifndef S3LRB_MENU_MS
#define S3LRB_MENU_MS 500
#endif
#define S3LRB_MENU_KEYS (BUTTON_SELECT | BUTTON_UP)
#endif

static bool s3lrb_usb;
static int s3lrb_fps;

#ifdef S3LRB_SETTINGS
static void S3LRB_SETTINGS(void);
#endif

#define S3LRB_DIRS (BUTTON_UP | BUTTON_DOWN | BUTTON_LEFT | BUTTON_RIGHT)

static void s3lrb_draw_strip(void)
{
#ifdef TS17_LARK
  hint_strip_draw(S3LRB_HINT "|On/off=menu", S3LRB_H);
#else
  hint_strip_draw(S3LRB_HINT "|Hold Sel+Up=menu", S3LRB_H);
#endif
  rb->lcd_update();
}

static void s3lrb_draw_fps(void)
{
  rb->lcd_set_foreground(HINT_STRIP_FG);
  rb->lcd_set_background(LCD_BLACK);
  rb->lcd_setfont(FONT_SYSFIXED);
  rb->lcd_putsxyf(LCD_WIDTH - 36, LCD_HEIGHT - HINT_STRIP_LINE, "FPS %2d ", s3lrb_fps);
  rb->lcd_update_rect(LCD_WIDTH - 36, LCD_HEIGHT - HINT_STRIP_LINE, 36, HINT_STRIP_LINE);
}

static bool s3lrb_text(char **words, int count)
{
  if (display_text(count, words, NULL, NULL, true))
  {
    s3lrb_usb = true;
    return true;
  }
  return false;
}

/* Start menu, also the pause menu. Returns true to play, false to quit. */
static bool s3lrb_menu(bool started)
{
#ifdef S3LRB_SETTINGS
  MENUITEM_STRINGLIST(start_menu, S3LRB_NAME, NULL,
                      "Start", "Settings", "Help", "About", "Playback Control", "Quit");
  MENUITEM_STRINGLIST(pause_menu, S3LRB_NAME, NULL,
                      "Resume", "Settings", "Help", "About", "Playback Control", "Quit");
  const int skip = 0;
#else
  MENUITEM_STRINGLIST(start_menu, S3LRB_NAME, NULL,
                      "Start", "Help", "About", "Playback Control", "Quit");
  MENUITEM_STRINGLIST(pause_menu, S3LRB_NAME, NULL,
                      "Resume", "Help", "About", "Playback Control", "Quit");
  const int skip = 1; /* no Settings entry: shift to the full layout */
#endif
  static char *help[] = {
#ifdef TS17_LARK
    /* Ring and centre can't be chorded on the TS17: the Select functions
     * below are out of reach. */
    "On the TS17: a tap of", "on/off opens the", "menu. Select chords", "can't be pressed, so",
    "ignore them below.", "",
#endif
    S3LRB_HELP };
  static char *about[] = { S3LRB_ABOUT,
    "", "Rockbox port: YP3.", "small3dlib and", "tinyphysicsengine by", "drummyfish, CC0." };
  int sel = 0;
  /* the keys named as this board presses them (once: no-op after) */
  static char help_keys[256];
  menu_key_words_list(help, ARRAYLEN(help), help_keys, sizeof(help_keys));

  rb->lcd_set_viewport(NULL);
  rb->lcd_set_background(LCD_BLACK);
  rb->lcd_clear_display();

  while (true)
  {
    int r = plugin_do_menu(started ? &pause_menu : &start_menu, &sel, NULL, false);

    if (r == MENU_ATTACHED_USB)
    {
      s3lrb_usb = true;
      return false;
    }
    if (r == GO_TO_PREVIOUS) /* Back: to the game, or out if none runs */
      return started;
    if (r < 0)
      return false;
    if (r > 0)
      r += skip;

    switch (r)
    {
      case 0:
        return true;
      case 1:
#ifdef S3LRB_SETTINGS
        S3LRB_SETTINGS();
#endif
        break;
      case 2:
        if (s3lrb_text(help, ARRAYLEN(help)))
          return false;
        break;
      case 3:
        if (s3lrb_text(about, ARRAYLEN(about)))
          return false;
        break;
      case 4:
        playback_control(NULL);
        break;
      default:
        return false;
    }
  }
}

static bool s3lrb_play(void)
{
  unsigned latched = 0;
#ifndef HAVE_GAME_KEYS
  unsigned long chord_since = 0;
#endif
  unsigned long last = *rb->current_tick, fps_t = last;
  int frames = 0;

  s3lrb_draw_strip();
  rb->button_clear_queue();
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
  rb->cpu_boost(true);
#endif

  while (true)
  {
    int ev;
    while ((ev = rb->button_get(false)) != BUTTON_NONE)
    {
      if (ev == SYS_POWEROFF)
        continue; /* a held SELECT must not power off during play */
      if (!(ev & BUTTON_REL))
        latched |= ev & (S3LRB_DIRS | BUTTON_SELECT);
      if (rb->default_event_handler(ev) == SYS_USB_CONNECTED)
        s3lrb_usb = true;
    }
    if (s3lrb_usb)
      break;

    unsigned keys = rb->button_status() | latched;
    latched = 0;
#ifdef HAVE_PAD_BUTTONS
    /* Options opens the menu, PS leaves */
    if (keys & BUTTON_PAD_HOME)
      break;
    if (keys & BUTTON_PAD_MENU)
    {
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
      rb->cpu_boost(false);
#endif
      rb->button_clear_queue();
      return true;
    }
#endif
#ifdef HAVE_GAME_KEYS   /* Menu can be held, the centre can't */
    if (keys & BUTTON_PAD_A)
      keys |= BUTTON_SELECT;
#else
    if ((keys & S3LRB_MENU_KEYS) == S3LRB_MENU_KEYS)
    {
      if (!chord_since)
        chord_since = *rb->current_tick ? *rb->current_tick : 1;
      else if ((*rb->current_tick - chord_since) * (1000 / HZ) >= S3LRB_MENU_MS)
      {
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
        rb->cpu_boost(false);
#endif
        rb->button_clear_queue();
        return true;
      }
#if S3LRB_MENU_MS <= 500
      keys &= ~S3LRB_MENU_KEYS;
#endif
    }
    else
      chord_since = 0;
#endif

    unsigned long now = *rb->current_tick;
    int dt = (int)(now - last) * (1000 / HZ);
    last = now;
    demo_frame(keys, dt < 10 ? 10 : (dt > 100 ? 100 : dt));

    rb->lcd_bitmap(s3lrb_fb, 0, 0, S3LRB_W, S3LRB_H);
    rb->lcd_update_rect(0, 0, S3LRB_W, S3LRB_H);

    frames++;
    if (now - fps_t >= HZ)
    {
      s3lrb_fps = frames * HZ / (int)(now - fps_t);
      frames = 0;
      fps_t = now;
      s3lrb_draw_fps();
    }
    rb->yield();
  }

#ifdef HAVE_ADJUSTABLE_CPU_FREQ
  rb->cpu_boost(false);
#endif
  return false;
}

enum plugin_status plugin_start(const void *parameter)
{
  (void)parameter;

  backlight_ignore_timeout();
  playback_control_init(NULL);
  demo_init();

  bool started = false;
  while (s3lrb_menu(started))
  {
    started = true;
    if (!s3lrb_play())
      break;
  }

  backlight_use_settings();
  return s3lrb_usb ? PLUGIN_USB_CONNECTED : PLUGIN_OK;
}
#define S3LRB_PLUGIN_START
#endif
