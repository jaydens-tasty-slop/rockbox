/* Plugin entry point shared by all SAF games: start menu, input mapping,
 * display and persistent save memory. Include after the game's header, with
 * SAFRB_HELP (help text words, "" = newline; SAFRB_A etc. below name the keys)
 * and SAFRB_HINT (short key hint for the status strip) defined. Released under CC0. */
#include "lib/display_text.h"
#include "lib/key_words.h"
#include "lib/helper.h"
#include "lib/playback_control.h"
#include "lib/hint_strip.h"
#ifdef HAVE_ONSCREEN_PAD
#include "lib/pad_game.h"
#endif

#define FRAME_TICKS      (HZ / SAF_FPS)           /* 4 ticks at 100 Hz */
#ifdef HAVE_ONSCREEN_PAD
#define _RB_SCALE 3
#define _RB_VIEW_X ((LCD_WIDTH - _RB_SCALE * SAF_SCREEN_WIDTH) / 2)
#define _RB_VIEW_Y ((ONSCREEN_PAD_CANVAS_H - _RB_SCALE * SAF_SCREEN_HEIGHT) / 2)
/* for the games' help: the key that is the console's A, and its A, B and C
 * with the keys for them */
#define SAFRB_KEY_A "A"
#define SAFRB_A "A"
#define SAFRB_B "B"
#define SAFRB_C "Select (C)"
#define SAFRB_MENU_KEY "Start or the player's", "Power key held: menu.", "", \
  "Power sign on the", "pad: leave."
#else
#define _RB_SCALE 2
#define _RB_VIEW_X 0
#define _RB_VIEW_Y 0
#define DIR_MASK (BUTTON_UP | BUTTON_DOWN | BUTTON_LEFT | BUTTON_RIGHT)
#ifdef HAVE_GAME_KEYS
#define SAFRB_KEY_A "Menu"
#define SAFRB_A "Menu: A"
#define SAFRB_B "Back: B"
#define SAFRB_C "Center: C"
#define SAFRB_MENU_KEY "Hold Center: menu."
#define SAFRB_KEYS_HINT "|Menu=A Back=B Ctr=C|Hold Center=menu"
#else
#define SAFRB_KEY_A "SELECT"
#define SAFRB_A "SELECT: A"
#define SAFRB_B "SEL+LEFT/RIGHT: B"
#define SAFRB_C "SEL+DOWN: C"
#define SAFRB_MENU_KEY "Hold SEL+UP: menu."
#define SAFRB_KEYS_HINT "|Sel=A  Sel+Left/Right=B|Sel+Down=C|Hold Sel+Up=menu"
#endif
#endif

static fb_data _rb_palette[256];
static unsigned _rb_latched; /* presses seen since the last frame */
static bool _rb_usb, _rb_ended;

static void _rb_load_save(void)
{
  int fd = rb->open(_RB_SAVE_FILE, O_RDONLY);
  if (fd >= 0)
  {
    rb->read(fd, _rb_save, SAF_SAVE_SIZE);
    rb->close(fd);
  }
}

static void _rb_store_save(void)
{
  if (!_rb_save_dirty)
    return;

  int fd = rb->open(_RB_SAVE_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
  if (fd >= 0)
  {
    rb->write(fd, _rb_save, SAF_SAVE_SIZE);
    rb->close(fd);
    _rb_save_dirty = false;
  }
}

static void _rb_draw_strip(void)
{
#ifdef HAVE_ONSCREEN_PAD
  rb->lcd_clear_display();
#elif defined(TS17_LARK)
  /* The game's hint names Select chords the TS17 can't press. */
  hint_strip_draw("Vol+=A  Ctr=B|Vol-=C|On/off=menu", 2 * SAF_SCREEN_HEIGHT);
#else
  hint_strip_draw(SAFRB_HINT SAFRB_KEYS_HINT, 2 * SAF_SCREEN_HEIGHT);
#endif
  rb->lcd_update();
}

static void _rb_present(void)
{
  static fb_data row[_RB_SCALE * SAF_SCREEN_WIDTH];
  const uint8_t *s = _rb_screen;

  for (int y = 0; y < SAF_SCREEN_HEIGHT; ++y)
  {
    for (int x = 0; x < SAF_SCREEN_WIDTH; ++x)
    {
      fb_data c = _rb_palette[*s++];
      for (int i = 0; i < _RB_SCALE; ++i)
        row[_RB_SCALE * x + i] = c;
    }
    for (int i = 0; i < _RB_SCALE; ++i)
      rb->lcd_bitmap(row, _RB_VIEW_X, _RB_VIEW_Y + _RB_SCALE * y + i,
                     _RB_SCALE * SAF_SCREEN_WIDTH, 1);
  }

  rb->lcd_update_rect(_RB_VIEW_X, _RB_VIEW_Y, _RB_SCALE * SAF_SCREEN_WIDTH,
                      _RB_SCALE * SAF_SCREEN_HEIGHT);
}

static void _rb_handle_event(int ev)
{
  if (ev == BUTTON_NONE)
    return;

#ifndef HAVE_ONSCREEN_PAD
  if (ev == SYS_POWEROFF)
    return; /* a held SELECT must not power off during play */
#endif

  if (!(ev & (BUTTON_REL | BUTTON_REPEAT)))
#ifdef HAVE_ONSCREEN_PAD
    _rb_latched |= IS_SYSEVENT(ev) ? 0 : ev;
#elif defined(TS17_LARK)
    _rb_latched |= ev & (DIR_MASK | BUTTON_SELECT | BUTTON_VOL_UP |
                         BUTTON_VOL_DOWN | BUTTON_POWER);
#else
    _rb_latched |= ev & (DIR_MASK | BUTTON_SELECT);
#endif

  if (rb->default_event_handler(ev) == SYS_USB_CONNECTED)
    _rb_usb = true;
}

#ifndef HAVE_ONSCREEN_PAD /* there the menu gets no key of the pad's, and Power
                           * may be held on, to switch off */
static void _rb_wait_release(void)
{
#ifdef TS17_LARK
  while (rb->button_status() & BUTTON_POWER)
#else
  while (rb->button_status() & (BUTTON_SELECT | BUTTON_UP))
#endif
    rb->sleep(HZ / 50);
  rb->button_clear_queue();
  _rb_latched = 0;
}
#endif

static bool _rb_run_menu(bool started)
{
  MENUITEM_STRINGLIST(start_menu, SAF_PROGRAM_NAME, NULL,
                      "Start", "Help", "About", "Playback Control", "Quit");
  MENUITEM_STRINGLIST(pause_menu, SAF_PROGRAM_NAME, NULL,
                      "Resume", "Help", "About", "Playback Control", "Restart", "Quit");
  static char *help[] = {
#ifdef TS17_LARK
    /* The game's help below names Select chords the TS17 can't press. */
    "On the TS17:", "Vol+ is A, the", "centre key is B,", "Vol- is C. A tap", "of on/off opens",
    "the menu. Ignore", "the Select chords", "below.", "",
#endif
    SAFRB_HELP };
  static char *about[] = { SAFRB_ABOUT,
    "", "Frontend: SAF for", "Rockbox, YP3 port", "(CC0).",
    "", "SAF by drummyfish,", "CC0. Rockbox is", "GPLv2+." };
  int sel = 0;
  /* the keys named as this board presses them (once: no-op after) */
  static char help_keys[256];
  menu_key_words_list(help, ARRAYLEN(help), help_keys, sizeof(help_keys));

  _rb_store_save();
  rb->lcd_set_viewport(NULL);
  rb->lcd_set_background(LCD_BLACK);
  rb->lcd_clear_display();

  while (true)
  {
    int r = plugin_do_menu(started ? &pause_menu : &start_menu, &sel, NULL, false);

    if (r == MENU_ATTACHED_USB)
    {
      _rb_usb = true;
      return false;
    }

    if (r == GO_TO_PREVIOUS) /* Back: to the game, or out if none runs */
      return started;
    switch (r)
    {
      case 0:
        return true;
      case 1:
        if (display_text(ARRAYLEN(help), help, NULL, NULL, true))
        {
          _rb_usb = true;
          return false;
        }
        break;
      case 2:
        if (display_text(ARRAYLEN(about), about, NULL, NULL, true))
        {
          _rb_usb = true;
          return false;
        }
        break;
      case 3:
        playback_control(NULL);
        break;
      case 4:
        if (started)
        {
          SAF_FE_init();
          return true;
        }
        return false;
      default:
        return false;
    }
  }
}

/* Start menu, also the pause menu. Returns true to play, false to quit. */
static bool _rb_menu(bool started)
{
#ifdef HAVE_ONSCREEN_PAD
  pad_full_ui_begin();
  bool play = _rb_run_menu(started);
  pad_full_ui_end();
  return play;
#else
  return _rb_run_menu(started);
#endif
}

#ifdef HAVE_ONSCREEN_PAD
/* The pad has a key for each of the console's buttons */
static bool _rb_read_keys(unsigned st)
{
  static const struct { uint8_t button; unsigned key; } map[] = {
    { SAF_BUTTON_UP, BUTTON_PAD_UP },
    { SAF_BUTTON_DOWN, BUTTON_PAD_DOWN },
    { SAF_BUTTON_LEFT, BUTTON_PAD_LEFT },
    { SAF_BUTTON_RIGHT, BUTTON_PAD_RIGHT },
    { SAF_BUTTON_A, BUTTON_PAD_A },
    { SAF_BUTTON_B, BUTTON_PAD_B },
    { SAF_BUTTON_C, BUTTON_PAD_Y },
  };

  for (unsigned i = 0; i < ARRAYLEN(map); ++i)
    _rb_buttons[map[i].button] = (st & map[i].key) != 0;
  return false;
}
#else
static struct
{
  bool sel_prev, combo; /* SELECT was down; it was used in a chord */
  int a_frames;         /* A stays pressed for these */
  long chord_since;     /* tick SELECT+UP went down, -1 if up */
} _rb_keys;

/* The game's buttons from the keys (st) held or pressed since the last frame;
 * returns true for the menu. */
static bool _rb_read_keys(unsigned st)
{
  bool sel = st & BUTTON_SELECT;
  bool up = st & BUTTON_UP, down = st & BUTTON_DOWN;
  bool left = st & BUTTON_LEFT, right = st & BUTTON_RIGHT;

  rb->memset(_rb_buttons, 0, sizeof(_rb_buttons));

#ifdef HAVE_GAME_KEYS
  /* Menu and Back are the pad's A and B below, the centre is C */
  if (sel)
    _rb_buttons[SAF_BUTTON_C] = 1;
  sel = false;
#elif defined(TS17_LARK)
  /* The TS17's ring and centre share one ladder, so no chord of them can
   * be pressed: a tap of on/off opens the menu, vol+ is A, the centre is
   * B and vol- is C. */
  if (st & BUTTON_POWER)
    return true;
  sel = false;
#endif

  /* Holding SELECT+UP for half a second opens the menu; the chord itself
   * is not passed to the game. */
  if (sel && up)
  {
    if (_rb_keys.chord_since < 0)
      _rb_keys.chord_since = *rb->current_tick;
    _rb_keys.combo = true;
    _rb_keys.sel_prev = true;
    return *rb->current_tick - _rb_keys.chord_since >= HZ / 2;
  }
  _rb_keys.chord_since = -1;

  if (sel)
  {
    if (!_rb_keys.sel_prev)
      _rb_keys.combo = false;
    if (down || left || right)
      _rb_keys.combo = true;
    /* SELECT+LEFT/RIGHT = B (also steer), SELECT+DOWN = C */
    _rb_buttons[SAF_BUTTON_B] = left || right;
    _rb_buttons[SAF_BUTTON_C] = down;
    _rb_buttons[SAF_BUTTON_LEFT] = left;
    _rb_buttons[SAF_BUTTON_RIGHT] = right;
  }
  else
  {
    if (_rb_keys.sel_prev && !_rb_keys.combo)
      _rb_keys.a_frames = 3; /* a tap acts on release, held long enough to be seen */
    _rb_buttons[SAF_BUTTON_UP] = up;
    _rb_buttons[SAF_BUTTON_DOWN] = down;
    _rb_buttons[SAF_BUTTON_LEFT] = left;
    _rb_buttons[SAF_BUTTON_RIGHT] = right;
  }
  _rb_keys.sel_prev = sel;

  if (_rb_keys.a_frames > 0)
  {
    _rb_buttons[SAF_BUTTON_A] = 1;
    _rb_keys.a_frames--;
  }
#ifdef TS17_LARK
  if (st & BUTTON_VOL_UP)
    _rb_buttons[SAF_BUTTON_A] = 1;
  if (st & BUTTON_SELECT)
    _rb_buttons[SAF_BUTTON_B] = 1;
  if (st & BUTTON_VOL_DOWN)
    _rb_buttons[SAF_BUTTON_C] = 1;
#endif

#ifdef HAVE_PAD_BUTTONS
  /* pad: A, B, X are the game's buttons A, B, C */
  if (st & BUTTON_PAD_A)
    _rb_buttons[SAF_BUTTON_A] = 1;
  if (st & BUTTON_PAD_B)
    _rb_buttons[SAF_BUTTON_B] = 1;
  if (st & BUTTON_PAD_X)
    _rb_buttons[SAF_BUTTON_C] = 1;
#endif
  return false;
}
#endif

/* Plays until the menu is requested (returns true) or the game/user quits
 * (returns false). */
static bool _rb_play(void)
{
  unsigned long next = *rb->current_tick + FRAME_TICKS;

  _rb_draw_strip();
  _rb_latched = 0;
#ifndef HAVE_ONSCREEN_PAD
  rb->memset(&_rb_keys, 0, sizeof(_rb_keys));
  _rb_keys.chord_since = -1;
#endif

  while (true)
  {
    long wait = next - *rb->current_tick;
    if (wait <= 0) /* late: the next frame counts from now, not from then */
      next = *rb->current_tick;
    rb->yield();
    do /* one look at the keys even when late */
    {
      _rb_handle_event(wait > 0 ? rb->button_get_w_tmo(wait)
                                : rb->button_get(false));
      if (_rb_usb)
        return false;
    }
    while ((wait = next - *rb->current_tick) > 0);
    next += FRAME_TICKS;

    unsigned st = rb->button_status() | _rb_latched;
    _rb_latched = 0;
    bool menu = _rb_read_keys(st);

#ifdef HAVE_PAD_BUTTONS
    /* Options opens the pause menu, PS leaves the game */
    if (st & BUTTON_PAD_MENU)
      menu = true;
    else if (st & BUTTON_PAD_HOME)
      return false;
#endif
    if (menu)
    {
      _rb_sound_stop();
#ifndef HAVE_ONSCREEN_PAD
      _rb_wait_release();
#endif
      return true;
    }

    bool running = SAF_FE_loop();
    _rb_present();
    if (!running)
    {
      _rb_ended = true; /* game over: back to the start menu */
      return true;
    }
  }
}

enum plugin_status plugin_start(const void *parameter)
{
  _SAF_UNUSED(parameter);

#ifdef HAVE_ONSCREEN_PAD
  if (!pad_game_begin(ONSCREEN_PAD_CANVAS_H))
    return PLUGIN_ERROR;
#endif

  for (int i = 0; i < 256; ++i)
  {
    uint8_t r, g, b;
    SAF_colorToRGB(i, &r, &g, &b);
    _rb_palette[i] = FB_RGBPACK(r, g, b);
  }

  _rb_load_save();
  _rb_sound_open();
  backlight_ignore_timeout();
  playback_control_init(NULL);
  SAF_FE_init();

  bool started = false;
  while (_rb_menu(started))
  {
    started = true;
    if (!_rb_play())
      break;
    if (_rb_ended)
    {
      _rb_ended = false;
      started = false;
      SAF_FE_init();
    }
  }

  _rb_store_save();
  _rb_sound_close();
  backlight_use_settings();
#ifdef HAVE_ONSCREEN_PAD
  pad_game_end();
#endif
  return _rb_usb ? PLUGIN_USB_CONNECTED : PLUGIN_OK;
}
