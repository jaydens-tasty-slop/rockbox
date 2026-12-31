/* Terrario platform layer: display, keys, heap. See tr_gint.h. */
#include "tr_gint.h"
#ifdef HAVE_ONSCREEN_PAD
#include "lib/pad_keys.h"
#include "lib/shade_scale.h"
#endif

#undef memset
#undef memcpy
#undef strlen
#undef strncpy
#undef strcmp

#define TR_Y ((LCD_HEIGHT - TR_H) / 2)

/* ------------------------------------------------------------- heap -- */

#define HEAP_SIZE 16384
#define HEAP_ALIGN 8

struct blk { uint32_t size; uint32_t used; }; /* size includes the header */

static uint8_t heap[HEAP_SIZE] __attribute__((aligned(HEAP_ALIGN)));
static bool heap_ready;

static void heap_init(void)
{
  struct blk *b = (struct blk *)heap;
  b->size = HEAP_SIZE;
  b->used = 0;
  heap_ready = true;
}

void *tr_malloc(size_t n)
{
  if (!heap_ready)
    heap_init();
  size_t need = (sizeof(struct blk) + n + HEAP_ALIGN - 1) & ~(size_t)(HEAP_ALIGN - 1);
  for (uint8_t *p = heap; p < heap + HEAP_SIZE;)
  {
    struct blk *b = (struct blk *)p;
    if (!b->used && b->size >= need)
    {
      if (b->size >= need + sizeof(struct blk) + HEAP_ALIGN)
      {
        struct blk *rest = (struct blk *)(p + need);
        rest->size = b->size - need;
        rest->used = 0;
        b->size = need;
      }
      b->used = 1;
      return p + sizeof(struct blk);
    }
    p += b->size;
  }
  return NULL;
}

void tr_free(void *ptr)
{
  if (!ptr)
    return;
  struct blk *b = (struct blk *)((uint8_t *)ptr - sizeof(struct blk));
  b->used = 0;
  /* merge with following free blocks */
  for (uint8_t *p = (uint8_t *)b + b->size; p < heap + HEAP_SIZE;)
  {
    struct blk *n = (struct blk *)p;
    if (n->used)
      break;
    b->size += n->size;
    p = (uint8_t *)b + b->size;
  }
}

void *tr_realloc(void *ptr, size_t n)
{
  if (!ptr)
    return tr_malloc(n);
  struct blk *b = (struct blk *)((uint8_t *)ptr - sizeof(struct blk));
  size_t have = b->size - sizeof(struct blk);
  if (n <= have)
    return ptr;
  void *q = tr_malloc(n);
  if (!q)
    return NULL;
  rb->memcpy(q, ptr, have);
  tr_free(ptr);
  return q;
}

int tr_heap_used(void)
{
  int used = 0;
  if (!heap_ready)
    return 0;
  for (uint8_t *p = heap; p < heap + HEAP_SIZE; p += ((struct blk *)p)->size)
    if (((struct blk *)p)->used)
      used += ((struct blk *)p)->size;
  return used;
}

static uint32_t rng = 12345;

void tr_srand(unsigned seed) { rng = seed ? seed : 1; }

int tr_rand(void)
{
  rng ^= rng << 13;
  rng ^= rng >> 17;
  rng ^= rng << 5;
  return (int)(rng & 0x7fffffff);
}

/* ---------------------------------------------------------- display -- */

static uint8_t vram[TR_H][TR_W];

static const struct { const char *name; uint16_t c[4]; } palettes[] = {
  { "Grey",     { 0xffff, 0xad55, 0x5aeb, 0x0000 } },
  { "Daylight", { 0xdf7f, 0x8d4c, 0x4a69, 0x0841 } },
  { "LCD",      { 0xcf2a, 0x9dc7, 0x5ba4, 0x1ae3 } },
};
static fb_data pal[4];

int tr_palette_count(void) { return ARRAYLEN(palettes); }
const char *tr_palette_name(int which) { return palettes[which].name; }

#if LCD_PIXELFORMAT == RGB565SWAPPED
#define PIX(c) ((fb_data)((((c) >> 8) | ((c) << 8)) & 0xffff))
#else
#define PIX(c) ((fb_data)(c))
#endif

#ifdef HAVE_ONSCREEN_PAD
static void unpack565(uint16_t c, unsigned char rgb[3])
{
  rgb[0] = (c >> 11) << 3;
  rgb[1] = ((c >> 5) & 63) << 2;
  rgb[2] = (c & 31) << 3;
}
#endif

void tr_set_palette(int which)
{
#ifdef HAVE_ONSCREEN_PAD
  unsigned char paper[3], ink[3];
  unpack565(palettes[which].c[C_WHITE], paper);
  unpack565(palettes[which].c[C_BLACK], ink);
  shade_scale_init(TR_W, TR_H, 0, TR_VIEW_Y, TR_VIEW_W, TR_VIEW_H);
  shade_scale_colors(ink, paper);
  /* the hotbar in the picture's greys, which are mixed from the two */
  for (int i = C_WHITE; i <= C_BLACK; i++)
    pal[i] = FB_RGBPACK((paper[0] * (C_BLACK - i) + ink[0] * i) / C_BLACK,
                        (paper[1] * (C_BLACK - i) + ink[1] * i) / C_BLACK,
                        (paper[2] * (C_BLACK - i) + ink[2] * i) / C_BLACK);
#else
  for (int i = 0; i < 4; i++)
    pal[i] = PIX(palettes[which].c[i]);
#endif
}

void dclear(int color)
{
  rb->memset(vram, color, sizeof vram);
}

#ifdef HAVE_ONSCREEN_PAD
static void vram_row(int y, uint8_t *levels)
{
  for (int x = 0; x < TR_W; x++)
    levels[x] = vram[y][x] * SHADE_LEVELS / C_BLACK;
}

void dupdate(void)
{
  shade_scale_draw(vram_row);
}

void tr_show_hotbar(void)
{
  static fb_data row[TR_HOTBAR_W * TR_HOTBAR_ZOOM];
  const int height = TR_HOTBAR_H * TR_HOTBAR_ZOOM;
  const int left = (LCD_WIDTH - TR_HOTBAR_W * TR_HOTBAR_ZOOM) / 2;
  for (int y = 0; y < height; y++)
  {
    for (int x = 0; x < (int)ARRAYLEN(row); x++)
      row[x] = pal[vram[y / TR_HOTBAR_ZOOM][x / TR_HOTBAR_ZOOM]];
    rb->lcd_bitmap(row, left, TR_HOTBAR_Y + y, ARRAYLEN(row), 1);
  }
  rb->lcd_update_rect(left, TR_HOTBAR_Y, ARRAYLEN(row), height);
}
#else
void dupdate(void)
{
  struct frame_buffer_t *buf = (*rb->screens[SCREEN_MAIN]->current_viewport)->buffer;
  fb_data *fb = buf->fb_ptr + TR_Y * buf->stride;
  for (int y = 0; y < TR_H; y++, fb += buf->stride)
    for (int x = 0; x < TR_W; x++)
      fb[x] = pal[vram[y][x]];
  rb->lcd_update_rect(0, TR_Y, TR_W, TR_H);
}
#endif

void dpixel(int x, int y, int color)
{
  if ((unsigned)x < TR_W && (unsigned)y < TR_H && color >= 0)
    vram[y][x] = color;
}

void dline(int x1, int y1, int x2, int y2, int color)
{
  int dx = abs(x2 - x1), dy = -abs(y2 - y1), sx = x1 < x2 ? 1 : -1, sy = y1 < y2 ? 1 : -1;
  int err = dx + dy;
  while (true)
  {
    dpixel(x1, y1, color);
    if (x1 == x2 && y1 == y2)
      break;
    int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x1 += sx; }
    if (e2 <= dx) { err += dx; y1 += sy; }
  }
}

void drect(int x1, int y1, int x2, int y2, int color)
{
  if (x1 > x2) swap(x1, x2);
  if (y1 > y2) swap(y1, y2);
  x1 = max(x1, 0); y1 = max(y1, 0);
  x2 = min(x2, TR_W - 1); y2 = min(y2, TR_H - 1);
  for (int y = y1; y <= y2; y++)
    for (int x = x1; x <= x2; x++)
      vram[y][x] = color;
}

void drect_border(int x1, int y1, int x2, int y2, int fill, int bw, int bc)
{
  drect(x1, y1, x2, y2, bc);
  drect(x1 + bw, y1 + bw, x2 - bw, y2 - bw, fill);
}

/* font: fixed 5x6 glyphs, 6 px advance, 7 px line pitch */
extern const unsigned char tr_font_glyphs[96][6];
#define GLYPH_W 6
#define GLYPH_H 6

void dsize(const char *s, const font_t *f, int *w, int *h)
{
  (void)f;
  int n = 0, best = 0;
  for (; *s; s++)
  {
    if (*s == '\n')
      n = 0;
    else
      best = max(best, ++n);
  }
  if (w) *w = best * GLYPH_W;
  if (h) *h = GLYPH_H;
}

static void draw_text(int x, int y, int fg, int bg, const char *s)
{
  int w;
  dsize(s, NULL, &w, NULL);
  if (bg >= 0)
    drect(x, y, x + w - 1, y + GLYPH_H, bg);
  for (int cx = x; *s; s++)
  {
    unsigned c = (unsigned char)*s;
    if (c == '\n')
    {
      cx = x;
      y += GLYPH_H + 1;
      continue;
    }
    if (c >= 32 && c < 128)
      for (int gy = 0; gy < 6; gy++)
        for (int gx = 0; gx < 5; gx++)
          if (tr_font_glyphs[c - 32][gy] & (0x10 >> gx))
            dpixel(cx + gx, y + gy, fg);
    cx += GLYPH_W;
  }
}

void dtext_opt(int x, int y, int fg, int bg, int ha, int va, const char *s)
{
  int w, h;
  dsize(s, NULL, &w, &h);
  if (ha == DTEXT_CENTER) x -= w / 2;
  else if (ha == DTEXT_RIGHT) x -= w;
  if (va == DTEXT_MIDDLE) y -= h / 2;
  else if (va == DTEXT_BOTTOM) y -= h;
  draw_text(x, y, fg, bg, s);
}

void dtext(int x, int y, int fg, const char *s)
{
  draw_text(x, y, fg, C_NONE, s);
}

void dprint_opt(int x, int y, int fg, int bg, int ha, int va, const char *fmt, ...)
{
  char buf[64];
  va_list ap;
  va_start(ap, fmt);
  rb->vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  dtext_opt(x, y, fg, bg, ha, va, buf);
}

void dprint(int x, int y, int fg, const char *fmt, ...)
{
  char buf[64];
  va_list ap;
  va_start(ap, fmt);
  rb->vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  dtext(x, y, fg, buf);
}

/* ---------------------------------------------------------- sprites -- */

static int sprite_fd = -1;
static uint8_t *pool;
static size_t pool_size, pool_used;

bool tr_sprites_open(const char *path)
{
  size_t sz;
  sprite_fd = rb->open(path, O_RDONLY);
  if (sprite_fd < 0)
    return false;
  pool = rb->plugin_get_buffer(&sz);
  pool_size = sz;
  pool_used = 0;
  return pool != NULL;
}

void tr_sprites_close(void)
{
  if (sprite_fd >= 0)
    rb->close(sprite_fd);
  sprite_fd = -1;
}

/* Sheets are read from the card on first use; when the pool is full all are
 * dropped and re-read as needed. */
static const uint8_t *image_data(bopti_image_t *img)
{
  if (img->data)
    return img->data;
  if (pool_used + img->len > pool_size)
  {
    for (int i = 0; i < tr_num_images; i++)
      tr_all_images[i]->data = NULL;
    pool_used = 0;
  }
  uint8_t *p = pool + pool_used;
  rb->lseek(sprite_fd, img->off, SEEK_SET);
  if (rb->read(sprite_fd, p, img->len) != (ssize_t)img->len)
    rb->memset(p, 0, img->len);
  pool_used += (img->len + 3) & ~3u;
  img->data = p;
  return p;
}

void dimage(int x, int y, bopti_image_t *img)
{
  dsubimage(x, y, img, 0, 0, img->w, img->h, DIMAGE_NONE);
}

void dsubimage(int x, int y, bopti_image_t *img, int left, int top, int w, int h, int flags)
{
  (void)flags;
  const uint8_t *grey = image_data(img);
  const uint8_t *mask = grey + ((img->w * img->h + 3) >> 2);
  int sx0 = 0, sy0 = 0;

  if (x < 0) { sx0 = -x; }
  if (y < 0) { sy0 = -y; }
  int sx1 = min(w, TR_W - x), sy1 = min(h, TR_H - y);
  for (int sy = sy0; sy < sy1; sy++)
  {
    uint8_t *row = vram[y + sy];
    int i = (top + sy) * img->w + left;
    for (int sx = sx0; sx < sx1; sx++)
    {
      int p = i + sx;
      if (img->mask && (mask[p >> 3] & (1 << (p & 7))))
        continue;
      row[x + sx] = (grey[p >> 2] >> ((p & 3) * 2)) & 3;
    }
  }
}

/* ------------------------------------------------------------- keys -- */

bool tr_usb;

static key_event_t queue[8];
static int queued;

static void enqueue(int type, int key)
{
  if (queued < (int)ARRAYLEN(queue))
    queue[queued++] = (key_event_t){ .type = type, .key = key };
}

#ifndef HAVE_ONSCREEN_PAD
#define DIRS (BUTTON_UP | BUTTON_DOWN | BUTTON_LEFT | BUTTON_RIGHT)
#ifdef TS17_LARK
/* The TS17 can't hold SELECT with a direction (one ladder reads one key):
 * vol+, which it can, makes SELECT's chords there */
#define SEL_KEYS (BUTTON_SELECT | BUTTON_VOL_UP)
#else
#define SEL_KEYS BUTTON_SELECT
#endif

static struct
{
  unsigned held;      /* buttons held now */
#ifdef HAVE_PAD_BUTTONS
  unsigned pad;       /* controller buttons held now */
#endif
#ifdef HAVE_GAME_KEYS
  bool aiming;        /* the directions move the cursor: the centre switches */
#endif
  bool sel_used;      /* SELECT chorded with a direction since pressed */
  bool down_rep;      /* DOWN held past the first repeat */
  bool down_chord;    /* DOWN pressed while SELECT held */
  long pause_start;   /* tick SELECT+UP were both held since, 0 = not held */
} in;

/* SELECT+UP also moves the cursor up, so the pause menu needs a long hold. */
#define PAUSE_TICKS HZ

static void post(int type, int key)
{
#ifdef HAVE_PAD_BUTTONS
  if (key == KEY_8 && (in.pad & BUTTON_PAD_L1))
    return; /* L1 held: the d-pad aims the cursor, no jump */
#endif
#ifdef HAVE_GAME_KEYS
  if (key == KEY_OPTN && in.aiming)
    return;
#endif
  enqueue(type, key);
}

void tr_input_reset(void)
{
  rb->button_clear_queue();
  in.held = 0;
#ifdef HAVE_PAD_BUTTONS
  in.pad = 0;
#endif
  in.sel_used = in.down_rep = in.down_chord = false;
  in.pause_start = 0;
  queued = 0;
}

/* Gameplay events. Called once per frame: LEFT/RIGHT walk, UP jumps, a DOWN
 * tap opens the game menu (inventory, crafting) and a held DOWN drops through platforms; SELECT
 * uses the held item (and interacts on press), SELECT+direction moves the
 * cursor. Holding SELECT+UP for 1000 ms opens the pause menu (on the TS17
 * vol+ makes the chords and a tap of on/off opens it). */
void tr_input_frame(void)
{
  int ev;
  while ((ev = rb->button_get(false)) != BUTTON_NONE)
  {
    unsigned b = ev & ~(BUTTON_REPEAT | BUTTON_REL);
    bool rel = ev & BUTTON_REL, rep = ev & BUTTON_REPEAT;

    if (ev == SYS_POWEROFF)
      continue; /* SELECT is the power key; held SELECT is gameplay */
#ifdef HAVE_PAD_BUTTONS
    if (!rel && !rep)
    {
      /* controller: A uses the item, B jumps, Y game menu, Options/PS pause menu */
      int pk = b == BUTTON_PAD_A ? KEY_9 : b == BUTTON_PAD_B ? KEY_8
               : b == BUTTON_PAD_Y ? KEY_OPTN
               : (b == BUTTON_PAD_MENU || b == BUTTON_PAD_HOME) ? KEY_MENU
               : KEY_NONE;
      if (pk != KEY_NONE)
      {
        post(KEYEV_DOWN, pk);
        continue;
      }
    }
#endif
#ifdef HAVE_GAME_KEYS
    if (b == BUTTON_SELECT)
    {
      if (!rel && !rep)
        in.aiming = !in.aiming;
      continue;
    }
#endif
    if (ev & (BUTTON_UP | BUTTON_DOWN | BUTTON_LEFT | BUTTON_RIGHT | BUTTON_SELECT))
    {
      if (b == BUTTON_DOWN)
      {
        if (rel)
        {
          if (!in.down_rep && !in.down_chord && !(in.held & SEL_KEYS))
            post(KEYEV_DOWN, KEY_OPTN);
          in.down_rep = in.down_chord = false;
        }
        else if (rep)
          in.down_rep = true;
        else if (in.held & SEL_KEYS)
          in.down_chord = true;
      }
      if (!rel && !rep)
      {
        if (b == BUTTON_UP && !(in.held & SEL_KEYS))
          post(KEYEV_DOWN, KEY_8);
        if (b == BUTTON_SELECT)
          post(KEYEV_DOWN, KEY_9);
        in.held |= b;
      }
      else if (rel)
        in.held &= ~b;
      continue;
    }
    if (rb->default_event_handler(ev) == SYS_USB_CONNECTED)
      tr_usb = true;
  }
  in.held = rb->button_status() & (DIRS | SEL_KEYS);
#ifdef HAVE_PAD_BUTTONS
  in.pad = rb->button_status() & BUTTON_PAD_ALL;
#endif
#ifdef HAVE_GAME_KEYS
  in.held &= ~BUTTON_SELECT;
  if (in.aiming)
    in.pad |= BUTTON_PAD_L1;
#endif
#ifdef TS17_LARK
  /* Ring chords can't be pressed on the TS17: a tap of on/off opens the
   * menu */
#define MENU_KEYS BUTTON_POWER
#define MENU_TICKS 0
  in.held |= rb->button_status() & BUTTON_POWER;
#else
#define MENU_KEYS (BUTTON_SELECT | BUTTON_UP)
#define MENU_TICKS PAUSE_TICKS
#endif
  if ((in.held & MENU_KEYS) == MENU_KEYS)
  {
    if (!in.pause_start)
      in.pause_start = *rb->current_tick;
    else if (TIME_AFTER(*rb->current_tick, in.pause_start + MENU_TICKS))
    {
      in.pause_start = 0;
      post(KEYEV_DOWN, KEY_MENU);
    }
  }
  else
    in.pause_start = 0;
}

bool keydown(int key)
{
  bool sel = in.held & SEL_KEYS;
#ifdef HAVE_PAD_BUTTONS
  /* L1 is SELECT's chord: the d-pad aims the cursor; A holds the item, B jumps */
  if (in.pad & BUTTON_PAD_L1)
    sel = true;
  if ((key == KEY_7 && (in.pad & BUTTON_PAD_A)) || (key == KEY_8 && (in.pad & BUTTON_PAD_B)))
    return true;
#endif
#ifdef HAVE_GAME_KEYS
  if (key == KEY_7)
    return false;       /* Menu alone, not the switch */
#endif
  switch (key)
  {
    case KEY_4: return (in.held & BUTTON_LEFT) && !sel;
    case KEY_6: return (in.held & BUTTON_RIGHT) && !sel;
    case KEY_8: return (in.held & BUTTON_UP) && !sel;
    case KEY_2: return (in.held & BUTTON_DOWN) && in.down_rep && !sel;
    case KEY_7: return sel;
    case KEY_LEFT: return sel && (in.held & BUTTON_LEFT);
    case KEY_RIGHT: return sel && (in.held & BUTTON_RIGHT);
    case KEY_UP: return sel && (in.held & BUTTON_UP);
    case KEY_DOWN: return sel && (in.held & BUTTON_DOWN);
    default: return false;
  }
}

/* Blocking UI input: arrows move, SELECT tap = EXE, SELECT+UP = F2,
 * SELECT+LEFT/RIGHT = F5/F6 (previous/next tab), SELECT+DOWN = EXIT (on the
 * TS17 vol+ makes the chords and a tap of on/off is EXIT). */
key_event_t getkey_opt(int opts, volatile int *timeout)
{
  static bool sel;
  static bool used;
  key_event_t k = { KEYEV_DOWN, KEY_NONE };
  (void)opts;
  (void)timeout;

  while (true)
  {
    int ev = rb->button_get_w_tmo(HZ / 10);
    unsigned b = ev & ~(BUTTON_REPEAT | BUTTON_REL);
    bool rel = ev & BUTTON_REL, rep = ev & BUTTON_REPEAT;

    if (ev == BUTTON_NONE)
      continue;
#ifdef HAVE_PAD_BUTTONS
    if (!rel && !rep)
    {
      /* controller: A = EXE, B/Options/PS = EXIT, Y = F2, L1/R1 = F5/F6 */
      int pk = b == BUTTON_PAD_A ? KEY_EXE : b == BUTTON_PAD_Y ? KEY_F2
               : b == BUTTON_PAD_L1 ? KEY_F5 : b == BUTTON_PAD_R1 ? KEY_F6
               : (b == BUTTON_PAD_B || b == BUTTON_PAD_MENU || b == BUTTON_PAD_HOME)
                 ? KEY_EXIT : KEY_NONE;
      if (pk != KEY_NONE)
      {
        k.key = pk;
        return k;
      }
    }
#endif
    /* A press reports every button held (a direction with SELECT down comes
     * as SELECT|direction), a release the buttons let go */
    unsigned dir = b & DIRS;
    bool one_dir = dir == BUTTON_UP || dir == BUTTON_DOWN
                   || dir == BUTTON_LEFT || dir == BUTTON_RIGHT;
#ifdef TS17_LARK
    /* a tap of on/off leaves, on its release (held into play, it would open
     * the pause menu there); vol+ with a direction is SELECT's chord */
    if (b == BUTTON_POWER && rel)
    {
      k.key = KEY_EXIT;
      return k;
    }
    if (b == (BUTTON_VOL_UP | dir) && one_dir && !rel && !rep)
    {
      k.key = dir == BUTTON_UP ? KEY_F2 : dir == BUTTON_DOWN ? KEY_EXIT
              : dir == BUTTON_LEFT ? KEY_F5 : KEY_F6;
      return k;
    }
#endif
    if ((b & BUTTON_SELECT) && !(b & ~(BUTTON_SELECT | DIRS)))
    {
      if (rel)
      {
        bool tap = sel && !used && !dir;
        sel = used = false;
        if (tap)
        {
#ifdef HAVE_GAME_KEYS   /* Menu is that already */
          k.key = KEY_F6;
#else
          k.key = KEY_EXE;
#endif
          return k;
        }
      }
      else if (!dir)
      {
        if (!rep)
          sel = true, used = false;
      }
      else if (one_dir && !rep)
      {
        sel = used = true;
        k.key = dir == BUTTON_UP ? KEY_F2 : dir == BUTTON_DOWN ? KEY_EXIT
                : dir == BUTTON_LEFT ? KEY_F5 : KEY_F6;
        return k;
      }
      continue;
    }
    if (b == dir && one_dir && !rel)
    {
      k.key = dir == BUTTON_UP ? KEY_UP : dir == BUTTON_DOWN ? KEY_DOWN
              : dir == BUTTON_LEFT ? KEY_LEFT : KEY_RIGHT;
      return k;
    }
    if (rel)
      continue;
    if (rb->default_event_handler(ev) == SYS_USB_CONNECTED)
    {
      tr_usb = true;
      k.key = KEY_EXIT;
      return k;
    }
  }
}

#else /* HAVE_ONSCREEN_PAD */

bool tr_leave;

static struct
{
  unsigned down;  /* keys held, as the events so far left them */
  unsigned held;  /* and as they are in this frame */
  bool aiming;
  int touch_x, touch_y; /* a finger on the panel, or -1 */
} in = { .touch_x = -1 };

void tr_input_reset(void)
{
  rb->button_clear_queue();
  in.down = rb->button_status();
  in.held = 0;
  in.touch_x = -1;
  queued = 0;
}

/* The keys an event newly presses. A finger on the panel is one,
 * BUTTON_TOUCHSCREEN, and its place is noted. */
static unsigned pressed_keys(int ev)
{
  if (!(ev & BUTTON_REL) && (ev & BUTTON_TOUCHSCREEN))
  {
    intptr_t where = rb->button_get_data();
    in.touch_x = where >> 16;
    in.touch_y = where & 0xffff;
  }
  return pad_pressed(&in.down, ev);
}

bool tr_aiming(void)
{
  return in.aiming;
}

/* The picture's pixel under the finger; ROOM rows below it are its last */
static bool touched_pixel(int room, int *x, int *y)
{
  int row = in.touch_y - TR_VIEW_Y;
  if (in.touch_x < 0 || row < 0 || row >= TR_VIEW_H + room)
    return false;
  *x = in.touch_x * TR_W / TR_VIEW_W;
  *y = min(row * TR_H / TR_VIEW_H, TR_H - 1);
  return true;
}

bool tr_touched(int *x, int *y)
{
  return touched_pixel(0, x, y);
}

static int touched_hotbar_slot(void)
{
  int row = in.touch_y - TR_HOTBAR_Y;
  if (in.touch_x < 0 || row < 0 || row >= TR_HOTBAR_H * TR_HOTBAR_ZOOM)
    return -1;
  return in.touch_x * TR_HOTBAR_SLOTS / LCD_WIDTH;
}

/* Gameplay events. Called once per frame: the d-pad walks, jumps and drops
 * through platforms, or moves the cursor while aiming; A uses the held item
 * (and interacts on press), B jumps. A finger on the picture puts the cursor
 * there, one on the hotbar takes that slot. */
void tr_input_frame(void)
{
  int ev;
  while ((ev = rb->button_get(false)) != BUTTON_NONE)
  {
    if (rb->default_event_handler(ev) == SYS_USB_CONNECTED)
      tr_usb = true;
    if (IS_SYSEVENT(ev))
      continue;
    unsigned pressed = pressed_keys(ev);
    if (pressed & BUTTON_PAD_HOME)
      tr_leave = true;
    if (pressed & BUTTON_PAD_MENU)
      enqueue(KEYEV_DOWN, KEY_MENU);
    if (pressed & BUTTON_PAD_Y)
      in.aiming = !in.aiming;
    if (pressed & BUTTON_PAD_A)
      enqueue(KEYEV_DOWN, KEY_9);
    if ((pressed & BUTTON_PAD_B) || ((pressed & BUTTON_PAD_UP) && !in.aiming))
      enqueue(KEYEV_DOWN, KEY_8);
    if (pressed & BUTTON_TOUCHSCREEN)
    {
      int slot = touched_hotbar_slot();
      if (slot >= 0)
        enqueue(KEYEV_DOWN, KEY_F1 + slot);
    }
  }
  in.held = rb->button_status();
  in.down &= in.held;
  if (!(in.held & BUTTON_TOUCHSCREEN))
    in.touch_x = -1;
}

bool keydown(int key)
{
  switch (key)
  {
    case KEY_4: return (in.held & BUTTON_PAD_LEFT) && !in.aiming;
    case KEY_6: return (in.held & BUTTON_PAD_RIGHT) && !in.aiming;
    case KEY_8: return (in.held & BUTTON_PAD_B) || ((in.held & BUTTON_PAD_UP) && !in.aiming);
    case KEY_2: return (in.held & BUTTON_PAD_DOWN) && !in.aiming;
    case KEY_7: return in.held & BUTTON_PAD_A;
    case KEY_LEFT: return (in.held & BUTTON_PAD_LEFT) && in.aiming;
    case KEY_RIGHT: return (in.held & BUTTON_PAD_RIGHT) && in.aiming;
    case KEY_UP: return (in.held & BUTTON_PAD_UP) && in.aiming;
    case KEY_DOWN: return (in.held & BUTTON_PAD_DOWN) && in.aiming;
    default: return false;
  }
}

/* One of the directions held, turn about when there are two */
static int direction_key(unsigned keys)
{
  static bool vertical;
  int across = keys & BUTTON_PAD_LEFT ? KEY_LEFT : keys & BUTTON_PAD_RIGHT ? KEY_RIGHT : KEY_NONE;
  int along = keys & BUTTON_PAD_UP ? KEY_UP : keys & BUTTON_PAD_DOWN ? KEY_DOWN : KEY_NONE;
  vertical = !vertical;
  return along == KEY_NONE || (across != KEY_NONE && !vertical) ? across : along;
}

/* Blocking UI input: arrows move, A = EXE, B = EXIT, Select = F2, Start = F6
 * (next tab); a touch of the picture is KEY_TOUCH. */
key_event_t getkey_opt(int opts, volatile int *timeout)
{
  /* the inventory's cursor goes a pixel at a time: 50 a second while held */
  const bool glide = opts == GETKEY_REP_PROFILE;
  key_event_t k = { .type = KEYEV_DOWN, .key = KEY_NONE };
  (void)timeout;

  while (k.key == KEY_NONE)
  {
    int ev = rb->button_get_w_tmo(glide ? HZ / 50 : HZ / 10);
    if (ev == BUTTON_NONE)
    {
      in.down &= rb->button_status();
      if (glide)
        k.key = direction_key(in.down);
      continue;
    }
    if (rb->default_event_handler(ev) == SYS_USB_CONNECTED)
    {
      tr_usb = true;
      k.key = KEY_EXIT;
    }
    if (IS_SYSEVENT(ev))
      continue;
    unsigned pressed = pressed_keys(ev);
    if (pressed & BUTTON_PAD_HOME)
      tr_leave = true;
    if (pressed & (BUTTON_PAD_HOME | BUTTON_PAD_B))
      k.key = KEY_EXIT;
    else if (pressed & BUTTON_PAD_A)
      k.key = KEY_EXE;
    else if (pressed & BUTTON_PAD_Y)
      k.key = KEY_F2;
    else if (pressed & BUTTON_PAD_MENU)
      k.key = KEY_F6;
    else if ((pressed & BUTTON_TOUCHSCREEN)
             && touched_pixel(TR_HOTBAR_Y - TR_VIEW_Y - TR_VIEW_H, &k.x, &k.y))
      k.key = KEY_TOUCH;
    else
      k.key = direction_key(ev & BUTTON_REPEAT ? (unsigned)ev : pressed);
  }
  return k;
}
#endif /* HAVE_ONSCREEN_PAD */

key_event_t pollevent(void)
{
  key_event_t none = { KEYEV_NONE, KEY_NONE };
  if (!queued)
    return none;
  key_event_t k = queue[0];
  for (int i = 1; i < queued; i++)
    queue[i - 1] = queue[i];
  queued--;
  return k;
}

bool keydown_any(int key, ...)
{
  va_list ap;
  va_start(ap, key);
  bool r = false;
  for (; key && !r; key = va_arg(ap, int))
    r = keydown(key);
  va_end(ap);
  return r;
}

bool keydown_all(int key, ...)
{
  va_list ap;
  va_start(ap, key);
  bool r = true;
  for (; key && r; key = va_arg(ap, int))
    r = keydown(key);
  va_end(ap);
  return r;
}
