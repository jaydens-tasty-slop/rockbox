/* The s3l and fxdemos demos on touch players, on lib/ui: full screen with
 * nothing on top. The finger drags, taps or swipes as the demo likes; Home's
 * and Back's edge swipes leave and open the menu. Included once by each demo,
 * through s3l_main.h or fx_main.h. Released under CC0.
 *
 * The texts of all of them are in s3l/lang. A demo defines TEXTS_FOR_ and its
 * name there; it has the texts of all and its own. DEMO_NAME, DEMO_HINT and
 * DEMO_HELP are each demo's. */
#include "lib/ui/ui.h"
#include "plugintexts/s3l.h"
#include "plugintexts/s3l_english.h"

struct touch_demo {
  char *const *about;           /* words as for display_text(), in English */
  int about_count;

  /* What the demo draws, enlarged evenly to the screen: the LCD's size or
   * half of it both ways */
  fb_data *canvas;
  int width, height;

  /* The demo's own menu entries. Optional. */
  int (*entries)(const char **labels);
  void (*chosen)(int entry);

  void (*start)(void);          /* whenever play starts or resumes. Optional. */
  void (*stop)(void);           /* the menu opens, or it leaves. Optional. */
  void (*frame)(int dt_ms);     /* onto the canvas, or a part: demo_redraw() */
  void (*draw_over)(void);      /* on the enlarged canvas. Optional. */

  void (*tap)(void);            /* these are optional too */
  void (*swipe)(int step);      /* sideways: 1 on to the next, -1 back */
  void (*drag)(int dx, int dy); /* by so many pixels of the LCD */
  bool stick;                   /* demo_stick() is used */
};

#define DEMO_MAX_ENTRIES 6

enum { DEMO_HZ = 30, DEMO_SWIPE = 40, DEMO_FINGER = 1 /* a target's id */ };

static const struct touch_demo *demo;
static bool demo_started, demo_playing;
static bool demo_redraw_asked;

static bool demo_finger_down;
static int demo_x, demo_y;                      /* where the finger is */
static int demo_start_x, demo_start_y;          /* and where it landed */

/* ---- the stick: a finger anywhere, pushed away from where it landed ---- */

enum { STICK_RADIUS = 36, STICK_DEAD = 10 };

enum { STICK_UP = 1, STICK_DOWN = 2, STICK_LEFT = 4, STICK_RIGHT = 8 };

/* The directions it is pushed in */
static inline unsigned demo_stick(void)
{
  int dx = demo_x - demo_start_x, dy = demo_y - demo_start_y;
  unsigned keys = 0;

  if (!demo_finger_down)
    return 0;
  if (abs(dx) > STICK_DEAD)
    keys |= dx < 0 ? STICK_LEFT : STICK_RIGHT;
  if (abs(dy) > STICK_DEAD)
    keys |= dy < 0 ? STICK_UP : STICK_DOWN;
  return keys;
}

static void demo_draw_stick(void)
{
  int dx = demo_x - demo_start_x, dy = demo_y - demo_start_y;

  dx = MAX(MIN(dx, STICK_RADIUS), -STICK_RADIUS);
  dy = MAX(MIN(dy, STICK_RADIUS), -STICK_RADIUS);
  ui_circle_alpha(demo_start_x, demo_start_y, STICK_RADIUS, 0x000000, 60);
  ui_circle_alpha(demo_start_x + dx, demo_start_y + dy, STICK_RADIUS / 2,
                  0xffffff, 150);
}

/* ---- drawing ---- */

/* Only these rows of the canvas have changed in this frame */
static inline void demo_redraw(int y, int rows)
{
  int scale = LCD_WIDTH / demo->width;

  demo_redraw_asked = true;
  if (rows > 0)
    ui_redraw_rect((struct rect){ 0, y * scale, LCD_WIDTH, rows * scale });
}

static void demo_draw_doubled(void)
{
  static fb_data line[LCD_WIDTH];

  for (int y = 0; y < demo->height; y++)
  {
    const fb_data *from = demo->canvas + y * demo->width;
    struct rect row = { 0, 2 * y, LCD_WIDTH, 1 };

    for (int x = 0; x < demo->width; x++)
      line[2 * x] = line[2 * x + 1] = from[x];
    ui_image(row, line, LCD_WIDTH);
    row.y++;
    ui_image(row, line, LCD_WIDTH);
  }
}

static void demo_draw(void)
{
  struct rect screen = { 0, 0, LCD_WIDTH, LCD_HEIGHT };

  ui_target(screen, DEMO_FINGER);
  if (!demo_playing)
    return;
  if (demo->width == LCD_WIDTH)
    ui_image(screen, demo->canvas, demo->width);
  else
    demo_draw_doubled();
  if (demo->draw_over)
    demo->draw_over();
  if (demo->stick && demo_finger_down)
    demo_draw_stick();
}

static void demo_tick(void)
{
  static long last;
  long now = *rb->current_tick;
  int dt = (int)(now - last) * (1000 / HZ);

  if (!demo_playing)
    return;
  last = now;
  demo_redraw_asked = false;
  demo->frame(MAX(MIN(dt, 100), 10));
  if (!demo_redraw_asked)
    ui_redraw();
}

/* ---- the menu ---- */

/* The words of a text for display_text() as one for lib/ui */
static const char *demo_text(char *const *words, int count, char *text,
                             size_t size)
{
  text[0] = '\0';
  for (int i = 0; i < count; i++)
  {
    size_t length = rb->strlen(text);

    if (!words[i][0])
      rb->strlcat(text, "|", size);
    else
    {
      if (length > 0 && text[length - 1] != '|')
        rb->strlcat(text, " ", size);
      rb->strlcat(text, words[i], size);
    }
  }
  return text;
}

static void demo_stop(void)
{
  if (demo_playing && demo->stop)
    demo->stop();
  demo_playing = false;
  demo_finger_down = false;
}

static void demo_play(void)
{
  demo_playing = true;
  if (demo->start)
    demo->start();
  ui_set_tick_rate(DEMO_HZ);
  if (!demo_started)
    ui_toast(ui_tr(DEMO_HINT));
  demo_started = true;
  ui_redraw();
}

static void demo_menu(void)
{
  static char about[512];
  static int selected;
  int chosen;

  demo_stop();
  do
  {
    const char *entries[1 + DEMO_MAX_ENTRIES] = {
      ui_tr(demo_started ? DEMO_RESUME : DEMO_START)
    };
    int count = 1 + (demo->entries ? demo->entries(entries + 1) : 0);
    const struct ui_app_menu menu = {
      .title = ui_tr(DEMO_NAME), .entries = entries, .count = count,
      .selected = &selected,
      .help = ui_tr(DEMO_HELP),
      .about = demo_text(demo->about, demo->about_count, about, sizeof(about)),
    };

    chosen = ui_app_menu(&menu);
    if (chosen > 0)
      demo->chosen(chosen - 1);
  } while (chosen > 0);

  if (chosen < 0 && !demo_started)
    ui_quit();                  /* back from the start menu */
  else
    demo_play();
}

/* ---- the screen ---- */

static void demo_enter(void)
{
  if (!demo_started)
    demo_menu();
}

static void demo_dragged(const struct ui_event *event)
{
  if (demo->drag)
    demo->drag(event->x - demo_x, event->y - demo_y);
  demo_x = event->x;
  demo_y = event->y;
}

static void demo_released(const struct ui_event *event)
{
  int dx = event->x - event->start_x, dy = event->y - event->start_y;

  demo_finger_down = false;
  if (demo->swipe && abs(dx) > DEMO_SWIPE && abs(dx) > abs(dy))
    demo->swipe(dx < 0 ? 1 : -1);
}

static bool demo_event(const struct ui_event *event)
{
  switch (event->type)
  {
    case UI_KEY_BACK:
    case UI_KEY_MENU:
      demo_menu();
      return true;
    case UI_TOUCH_DOWN:
      demo_finger_down = true;
      demo_x = demo_start_x = event->x;
      demo_y = demo_start_y = event->y;
      return true;
    case UI_TOUCH_DRAG:
      demo_dragged(event);
      return true;
    case UI_TOUCH_UP:
      demo_released(event);
      return true;
    case UI_ACTIVATE:
      demo_finger_down = false;
      if (demo->tap)
        demo->tap();
      return true;
    case UI_ACTIVATE_LONG:
      return true;              /* a finger that rests */
    default:
      return false;
  }
}

static void demo_leave(enum plugin_status status)
{
  (void)status;
  demo_stop();
}

static enum plugin_status demo_run(const struct touch_demo *the_demo)
{
  static const struct ui_screen screen = {
    .name = "demo", .enter = demo_enter, .draw = demo_draw,
    .event = demo_event, .tick = demo_tick, .tick_hz = DEMO_HZ,
    .keep_awake = true, UI_PAUSES_LOCKED(ui_always, NULL)
  };
  static const struct ui_app app = {
    .name = "demo", .first = &screen, .leave = demo_leave,
    .uses_plugin_buffer = true, .texts = &s3l_texts,
  };

  demo = the_demo;
  return ui_run(&app);
}
