/***************************************************************************
*             __________               __   ___.
*   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
*   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
*   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
*   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
*                     \/            \/     \/    \/            \/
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

/* The on-screen game pad drawn at run time (pad_draw.h): moulded-plastic
 * controls as height fields, with integer-only drawing into the RGB565
 * framebuffer. Positions that can fall between pixels are in 1/16 px (P()).
 * Colours are 0xRRGGBB. */
#include "plugin.h"
#include "fixedpoint.h"
#include "pad_draw.h"

/* ---- drawing ----------------------------------------------------- */

#define FP 16
#define P(px) ((px) * FP)

struct gfx_clip { int x0, y0, x1, y1; };     /* x1, y1 exclusive */
static struct gfx_clip gfx_clip;
#define GFX_ROWS(j, a, b) \
    for (int j = MAX((a), gfx_clip.y0); j <= MIN((b), gfx_clip.y1 - 1); j++)
#define GFX_COLS(i, a, b) \
    for (int i = MAX((a), gfx_clip.x0); i <= MIN((b), gfx_clip.x1 - 1); i++)
/* true when columns A..B or rows C..D miss the clip: nothing to draw */
#define GFX_OUT(a, b, c, d) \
    ((b) < gfx_clip.x0 || (a) >= gfx_clip.x1 || (d) < gfx_clip.y0 || \
     (c) >= gfx_clip.y1)
/* the framebuffer (HAVE_LCD_PALETTE: a band of rows in RAM, below), for loops
 * that write rows themselves */
static fb_data *gfx_fb;
static ptrdiff_t gfx_stride;
static inline fb_data *gfx_at(int x, int y)
{
    return gfx_fb + y * gfx_stride + x;
}
static inline fb_data gfx_pack(unsigned col)
{
    return LCD_RGBPACK(col >> 16, (col >> 8) & 0xff, col & 0xff);
}


static void gfx_set_clip(int x, int y, int w, int h)
{
    gfx_clip.x0 = MAX(x, 0);
    gfx_clip.y0 = MAX(y, 0);
    gfx_clip.x1 = MIN(x + w, LCD_WIDTH);
    gfx_clip.y1 = MIN(y + h, LCD_HEIGHT);
}

static void gfx_no_clip(void)
{
    gfx_set_clip(0, 0, LCD_WIDTH, LCD_HEIGHT);
}

static void gfx_init(void)
{
#ifndef HAVE_LCD_PALETTE
    struct viewport *vp = rb->lcd_set_viewport(NULL);
    gfx_fb = vp->buffer->fb_ptr;
    gfx_stride = vp->buffer->stride;
#endif
    gfx_no_clip();
}

static inline int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

/* floor(sqrt(n)): Newton from above, from a power of two past the root */
static int gfx_isqrt(unsigned n)
{
    if (n < 2)
        return n;
    unsigned x = 1u << ((33 - __builtin_clz(n)) / 2);
    for (;;) {
        unsigned y = (x + n / x) / 2;
        if (y >= x)
            return x;
        x = y;
    }
}

static void gfx_save(fb_data *dst, int x, int y, int w, int h)
{
    for (int j = 0; j < h; j++)
        rb->memcpy(dst + j * w, gfx_fb + (y + j) * gfx_stride + x, w * sizeof(fb_data));
}

static void gfx_restore(const fb_data *src, int x, int y, int w, int h)
{
    for (int j = 0; j < h; j++)
        rb->memcpy(gfx_fb + (y + j) * gfx_stride + x, src + j * w, w * sizeof(fb_data));
}

static void gfx_blend(int x, int y, unsigned col, int a)
{
    if (a <= 0 || x < gfx_clip.x0 || y < gfx_clip.y0 || x >= gfx_clip.x1 ||
        y >= gfx_clip.y1)
        return;
    fb_data *p = gfx_fb + y * gfx_stride + x;
    int r = col >> 16, g = (col >> 8) & 0xff, b = col & 0xff;
    if (a < 255) {
        unsigned v = *p;
        int pr = RGB_UNPACK_RED(v), pg = RGB_UNPACK_GREEN(v),
            pb = RGB_UNPACK_BLUE(v);
        r = pr + ((r - pr) * a + 127) / 255;
        g = pg + ((g - pg) * a + 127) / 255;
        b = pb + ((b - pb) * a + 127) / 255;
    }
    *p = LCD_RGBPACK(r, g, b);
}

static inline void cover(int x, int y, unsigned col, int cov16, int alpha)
{
    if (cov16 > 0)
        gfx_blend(x, y, col, cov16 * alpha / 16);
}

static void gfx_rect(int x, int y, int w, int h, unsigned col, int alpha)
{
    if (alpha >= 255) {
        fb_data c = gfx_pack(col);
        int a = MAX(x, gfx_clip.x0), b = MIN(x + w, gfx_clip.x1);
        GFX_ROWS(j, y, y + h - 1)
            for (fb_data *p = gfx_at(a, j), *e = p + (b - a); p < e; p++)
                *p = c;
        return;
    }
    GFX_ROWS(j, y, y + h - 1)
        GFX_COLS(i, x, x + w - 1)
            gfx_blend(i, j, col, alpha);
}

static void gfx_disc(int cx, int cy, int r, unsigned col, int alpha)
{
    if (GFX_OUT((cx - r) / FP - 1, (cx + r) / FP + 1, (cy - r) / FP - 1,
                (cy + r) / FP + 1))
        return;
    /* the root only on the edge: none past r + 8, all within r - 8 */
    int out = (r + 8) * (r + 8), in = r > 7 ? (r - 7) * (r - 7) : 0;
    GFX_ROWS(j, (cy - r) / FP - 1, (cy + r) / FP + 1)
        GFX_COLS(i, (cx - r) / FP - 1, (cx + r) / FP + 1) {
            int dx = P(i) + 8 - cx, dy = P(j) + 8 - cy, n = dx * dx + dy * dy;
            if (n >= out)
                continue;
            cover(i, j, col, n < in ? 16 : clampi(r + 8 - gfx_isqrt(n), 0, 16),
                  alpha);
        }
}

static void gfx_line(int x0, int y0, int x1, int y1, int w, unsigned col, int alpha)
{
    int dx = x1 - x0, dy = y1 - y0;
    long long l2 = (long long)dx * dx + (long long)dy * dy;
    int ext = w / 2 + 16;
    int xa = MIN(x0, x1) - ext, xb = MAX(x0, x1) + ext;
    int ya = MIN(y0, y1) - ext, yb = MAX(y0, y1) + ext;
    if (GFX_OUT(xa / FP - 1, xb / FP + 1, ya / FP - 1, yb / FP + 1))
        return;
    /* the root and the division only on the edge: d2 at or past k * k is
     * outside, below m * m all inside */
    long long k = w / 2 + 8, m = MAX(k - 15, 0);
    long long out = k * k * l2, in = m * m * l2;
    GFX_ROWS(j, ya / FP - 1, yb / FP + 1)
        GFX_COLS(i, xa / FP - 1, xb / FP + 1) {
            int px = P(i) + 8, py = P(j) + 8;
            int vx = px - x0, vy = py - y0;
            /* the panel in 1/16 px: these products fit 32 bits */
            int t = vx * dx + vy * dy;
            int d2;
            if (l2 == 0 || t <= 0)
                d2 = vx * vx + vy * vy;
            else if (t >= l2) {
                int ex = px - x1, ey = py - y1;
                d2 = ex * ex + ey * ey;
            } else {
                long long cr = vx * dy - vy * dx;
                long long c2 = cr * cr;
                if (c2 >= out)
                    continue;
                if (c2 < in) {
                    cover(i, j, col, 16, alpha);
                    continue;
                }
                d2 = (int)(c2 / l2);
            }
            if (d2 >= k * k)
                continue;
            if (d2 < m * m) {
                cover(i, j, col, 16, alpha);
                continue;
            }
            cover(i, j, col, clampi(w / 2 + 8 - gfx_isqrt(d2), 0, 16), alpha);
        }
}

static void gfx_tri(int x0, int y0, int x1, int y1, int x2, int y2,
             unsigned col, int alpha)
{
    int xs[3] = { x0, x1, x2 }, ys[3] = { y0, y1, y2 };
    /* orientation so that inside is positive */
    long long area = (long long)(x1 - x0) * (y2 - y0)
                     - (long long)(y1 - y0) * (x2 - x0);
    int sgn = area < 0 ? -1 : 1;
    int xa = MIN(x0, MIN(x1, x2)), xb = MAX(x0, MAX(x1, x2));
    int ya = MIN(y0, MIN(y1, y2)), yb = MAX(y0, MAX(y1, y2));
    if (GFX_OUT(xa / FP - 1, xb / FP + 1, ya / FP - 1, yb / FP + 1))
        return;
    int lens[3];
    for (int k = 0; k < 3; k++) {
        int ex = xs[(k + 1) % 3] - xs[k], ey = ys[(k + 1) % 3] - ys[k];
        lens[k] = gfx_isqrt(ex * ex + ey * ey);
    }
    if (!lens[0] && !lens[1] && !lens[2])
        return;                             /* a point */
    GFX_ROWS(j, ya / FP - 1, yb / FP + 1)
        GFX_COLS(i, xa / FP - 1, xb / FP + 1) {
            int px = P(i) + 8, py = P(j) + 8;
            int dmin = 8;                   /* 8 or more: all covered */
            for (int k = 0; k < 3; k++) {
                if (!lens[k])
                    continue;
                int ax = xs[k], ay = ys[k];
                int ex = xs[(k + 1) % 3] - ax, ey = ys[(k + 1) % 3] - ay;
                /* a few hundred 1/16 px a side: 32 bits hold it */
                int cr = sgn * (ex * (py - ay) - ey * (px - ax));
                /* the distance only near the edge: 8 px/16 or more
                 * outside is none, as far inside changes nothing */
                if (cr <= -8 * lens[k]) {
                    dmin = -8;
                    break;
                }
                if (cr < 8 * lens[k])
                    dmin = MIN(dmin, cr / lens[k]);
            }
            cover(i, j, col, clampi(8 + dmin, 0, 16), alpha);
        }
}

/* The on-screen game pad: moulded-plastic controls drawn at run time.
 *
 * Every control is a height field: a rounded rectangle (a disc is the
 * special case) or a cross, with a bevel at its edge and, for the round
 * keys, a shallow dish in the face. A pixel's brightness is the surface
 * normal against a light at the top left, so the lit edges face up and
 * left, the shaded ones down and right. Pressing a key sinks it; the
 * d-pad tilts as a plate: the pressed side is lower, darker and throws a
 * shorter shadow, the opposite side is higher and lighter. Integers only;
 * edges are anti-aliased from the signed distance. */

struct scheme {
    const char *name;
    unsigned body, well, dpad, ab, pill, quit, ink, led;
};

static const struct scheme schemes[PAD_SCHEMES] = {
    /* warm oat plastic, charcoal-brown d-pad, brick-red action keys */
    { "oat", 0xD9CDB0, 0xB6A787, 0x4B4440, 0xC6482C, 0x93896C, 0x6C5C4B,
      0x5A4B3B, 0x7A2A20 },
    /* deep slate-teal plastic, near-black d-pad, amber action keys */
    { "tidepool", 0x34464C, 0x172023, 0x2D3A40, 0xE0A62A, 0x4E7F83, 0x8A6A52,
      0xA9D0C8, 0x2E6A4C },
};

static const struct onscreen_pad_layout *L;

/* tenths of a millimetre to pixels */
static int mm(int t10)
{
    return (t10 * L->dpi + 127) / 254;
}

void pad_init(void)
{
    gfx_init();
    L = rb->onscreen_pad_layout();
}

const struct onscreen_pad_layout *pad_get(void)
{
    return L;
}

/* ---- light --------------------------------------------------------- */

/* brighten (l > 0, toward white) or darken (l < 0, toward black) a colour;
 * l is -255..255 */
static unsigned lit(unsigned c, int l)
{
    int r = c >> 16, g = (c >> 8) & 255, b = c & 255;
    if (l >= 0) {
        l = MIN(l, 255);
        r += (255 - r) * l * 3 / 1024 + l / 6;
        g += (255 - g) * l * 3 / 1024 + l / 6;
        b += (255 - b) * l * 3 / 1024 + l / 6;
        r = MIN(r, 255);
        g = MIN(g, 255);
        b = MIN(b, 255);
    } else {
        l = MIN(-l, 255);
        r -= r * l * 3 / 1024;
        g -= g * l * 3 / 1024;
        b -= b * l * 3 / 1024;
    }
    return (r << 16) | (g << 8) | b;
}

static unsigned darken(unsigned c, int pct)
{
    int r = c >> 16, g = (c >> 8) & 255, b = c & 255;
    r = r * (100 - pct) / 100;
    g = g * (100 - pct) / 100;
    b = b * (100 - pct) / 100;
    return (r << 16) | (g << 8) | b;
}

/* ---- shapes -------------------------------------------------------- */

/* a rounded rectangle, 1/16 px; hw = hh = r is a disc */
struct rr { int cx, cy, hw, hh, r; };

struct shape {
    struct rr a, b;
    bool two;               /* the union of a and b: the d-pad's cross */
};

/* depth inside the outline (1/16 px, negative outside) and the outward
 * direction (1/256). The caller uses the depth only between LO and HI:
 * one known to be at or past either comes back as that bound, the
 * direction unset, without the root. */
static int rr_eval(const struct rr *s, int px, int py, int *gx, int *gy,
                   int lo, int hi)
{
    int u = px - s->cx, v = py - s->cy;
    int qx = abs(u) - (s->hw - s->r), qy = abs(v) - (s->hh - s->r);
    int sx = u < 0 ? -1 : 1, sy = v < 0 ? -1 : 1;
    if (qx > 0 && qy > 0) {
        /* max(qx, qy) <= len <= qx + qy */
        if (s->r - MAX(qx, qy) <= lo)
            return lo;
        if (s->r - qx - qy >= hi)
            return hi;
        int len = gfx_isqrt(qx * qx + qy * qy);
        *gx = sx * qx * 256 / len;
        *gy = sy * qy * 256 / len;
        return s->r - len;
    }
    if (qx > qy) {
        *gx = sx * 256;
        *gy = 0;
        return s->r - qx;
    }
    *gx = 0;
    *gy = sy * 256;
    return s->r - qy;
}

static int shape_eval(const struct shape *s, int px, int py, int *gx, int *gy,
                      int lo, int hi)
{
    int d = rr_eval(&s->a, px, py, gx, gy, lo, hi);
    if (s->two && d < hi) {
        int g2x, g2y, d2 = rr_eval(&s->b, px, py, &g2x, &g2y, lo, hi);
        if (d2 > d) {
            d = d2;
            *gx = g2x;
            *gy = g2y;
        }
    }
    return d;
}

/* The columns of row PY (1/16 px, a pixel centre) where S's depth is T or
 * more, *X0..*X1 (none: *X0 > *X1): exactly the pixels rr_eval() gives T
 * or more, one root a row instead of one a pixel. On the straight edges
 * the depth is r - qx, at the corners r - isqrt(qx^2 + qy^2), and never
 * more than r - qy. */
static int rr_ext(const struct rr *s, int py, int t)
{
    int qy = abs(py - s->cy) - (s->hh - s->r), k = s->r - t;
    if (qy > k)
        return -1;
    int q = qy > 0 ? gfx_isqrt((k + 1) * (k + 1) - 1 - qy * qy) : k;
    return s->hw - s->r + q;            /* |px - cx| <= this; < 0: none */
}

/* the columns whose centres lie in LO..HI (1/16 px) */
static void cols(int lo, int hi, int *x0, int *x1)
{
    *x0 = -((8 - lo) >> 4);             /* ceil((lo - 8) / 16) */
    *x1 = (hi - 8) >> 4;
}

static void shape_span(const struct shape *s, int py, int t, int *x0, int *x1)
{
    int e = rr_ext(&s->a, py, t), cx = s->a.cx;
    if (s->two) {
        /* the cross: both arms on one centre, so the union is one span */
        e = MAX(e, rr_ext(&s->b, py, t));
    }
    if (e < 0) {
        *x0 = 1;
        *x1 = 0;
    } else
        cols(cx - e, cx + e, x0, x1);
}

/* the d-pad's cross, while it is drawn on top: the parts and shadows under
 * it leave out its solid pixels, which it paints over */
static const struct shape *occ;

static void occ_span(int py, int *x0, int *x1)
{
    if (occ)
        shape_span(occ, py, 8, x0, x1);
    else {
        *x0 = 1;
        *x1 = 0;
    }
}

static struct shape disc_shape(int cx, int cy, int r)
{
    struct shape s = { { P(cx), P(cy), P(r), P(r), P(r) }, { 0 }, false };
    return s;
}

static struct shape pill_shape(int cx, int cy, int w, int h)
{
    struct shape s = { { P(cx), P(cy), P(w) / 2, P(h) / 2, P(h) / 2 }, { 0 },
                       false };
    return s;
}

static void shape_bbox(const struct shape *s, int *x0, int *y0, int *x1, int *y1)
{
    *x0 = (s->a.cx - s->a.hw) / FP - 1;
    *x1 = (s->a.cx + s->a.hw) / FP + 2;
    *y0 = (s->a.cy - s->a.hh) / FP - 1;
    *y1 = (s->a.cy + s->a.hh) / FP + 2;
    if (s->two) {
        *x0 = MIN(*x0, (s->b.cx - s->b.hw) / FP - 1);
        *x1 = MAX(*x1, (s->b.cx + s->b.hw) / FP + 2);
        *y0 = MIN(*y0, (s->b.cy - s->b.hh) / FP - 1);
        *y1 = MAX(*y1, (s->b.cy + s->b.hh) / FP + 2);
    }
}

struct part {
    struct shape sh;
    unsigned base;
    int bw;             /* bevel width, 1/16 px */
    int dish;           /* face dish, lit units; > 0 concave */
    bool invert;        /* a hole: the lit side flips */
    int dark;           /* darkening, percent */
    int tx, ty;         /* tilt toward the pressed side, 1/256 (d-pad) */
    int R;              /* half extent for the tilt, 1/16 px */
    int ccx, ccy;       /* centre of the dish and the tilt, 1/16 px */
};

/* the bevel's share of the light: strongest at the edge, none past bw */
static int bevel_lit(int d, int bw, int gx, int gy)
{
    if (d >= bw)
        return 0;
    if (d < 0)
        d = 0;
    int slope = 256 - 256 * d / bw;
    int l = -(gx + gy) * 181 / 256;      /* n . L, -256..256 */
    l = l * slope / 256;
    l = l * 105 / 256;
    if (d < 20)
        l -= 36 * (20 - d) / 20;         /* the rim closes into shade */
    return l;
}

/* a part's colour at (px, py), its bevel giving light L */
static unsigned part_colour(const struct part *p, int px, int py, int l)
{
    /* the last colour worked out: a tilted face's repeats along a row */
    static unsigned m_base, m_c;
    static int m_l = INT_MIN, m_dark;
    if (p->dish) {
        int u = px - p->ccx, v = py - p->ccy;
        l += p->dish * clampi((u + v) * 181 / p->R, -256, 256) / 256;
    }
    int dark = p->dark;
    if (p->tx || p->ty) {
        int u = px - p->ccx, v = py - p->ccy;
        /* signed height along the tilt: + the pressed side */
        int depth = clampi((u * p->tx + v * p->ty) / p->R, -256, 256);
        l -= depth * 95 / 256;
        l -= (p->tx + p->ty) * 181 / 256 * 34 / 256;
        if (depth > 0)
            dark += depth * 14 / 256;
    }
    if (l == m_l && dark == m_dark && p->base == m_base)
        return m_c;
    unsigned c = lit(p->base, l);
    if (dark)
        c = darken(c, dark);
    m_l = l, m_dark = dark, m_base = p->base, m_c = c;
    return c;
}

static void part_draw(const struct part *p)
{
    int x0, y0, x1, y1;
    shape_bbox(&p->sh, &x0, &y0, &x1, &y1);
    if (GFX_OUT(x0, x1, y0, y1))
        return;
    x0 = MAX(x0, gfx_clip.x0);
    x1 = MIN(x1, gfx_clip.x1 - 1);
    /* coverage is none at -8 and full at 8, the bevel none past bw: each
     * row is worked out per pixel only in its edge band, the inside is
     * the face's colour */
    int hi = MAX(p->bw, 8);
    bool flat = !p->dish && !p->tx && !p->ty;
    fb_data face = gfx_pack(part_colour(p, 0, 0, 0));
    GFX_ROWS(j, y0, y1) {
        int py = P(j) + 8, a, b, ia, ib, ca, cb;
        shape_span(&p->sh, py, -7, &a, &b);
        shape_span(&p->sh, py, hi, &ia, &ib);
        occ_span(py, &ca, &cb);
        fb_data *row = gfx_at(0, j);
        for (int i = MAX(a, x0); i <= MIN(b, x1); i++) {
            if (i >= ca && i <= cb) {
                i = cb;
                continue;
            }
            int px = P(i) + 8;
            if (i >= ia && i <= ib) {
                row[i] = flat ? face : gfx_pack(part_colour(p, px, py, 0));
                continue;
            }
            int gx = 0, gy = 0;
            int d = shape_eval(&p->sh, px, py, &gx, &gy, -8, hi);
            int cov = clampi(8 + d, 0, 16);
            if (!cov)
                continue;
            int l = bevel_lit(d, p->bw, gx, gy);
            if (p->invert)
                l = -l;
            unsigned c = part_colour(p, px, py, l);
            if (cov == 16)
                row[i] = gfx_pack(c);
            else
                gfx_blend(i, j, c, cov * 255 / 16);
        }
    }
}

/* the shadow the shape throws down and right; (ox, oy) in 1/16 px,
 * scaled along the d-pad's tilt: smaller on the pressed side */
static void shadow(const struct part *p, int ox, int oy, int blur, int strength)
{
    int x0, y0, x1, y1;
    shape_bbox(&p->sh, &x0, &y0, &x1, &y1);
    int ex = abs(ox) * 3 / 2 / FP + blur / FP + 2;
    int ey = abs(oy) * 3 / 2 / FP + blur / FP + 2;
    if (GFX_OUT(x0, x1 + ex, y0, y1 + ey))
        return;
    /* the offset's range: the tilt scales it by 136..376 / 256 */
    bool tilt = p->tx || p->ty;
    int s0 = tilt ? 136 : 256, s1 = tilt ? 376 : 256;
    int dx0 = MIN(ox * s0 / 256, ox * s1 / 256), dx1 = MAX(ox * s0 / 256, ox * s1 / 256);
    int dy0 = MIN(oy * s0 / 256, oy * s1 / 256), dy1 = MAX(oy * s0 / 256, oy * s1 / 256);
    GFX_ROWS(j, y0, y1 + ey) {
        /* the columns any offset in range can shade: the shape's widest
         * row among those the offsets reach, moved by them */
        int py = P(j) + 8, e = -1;
        const struct rr *rs[2] = { &p->sh.a, &p->sh.b };
        for (int k = 0; k < (p->sh.two ? 2 : 1); k++) {
            int yc = clampi(rs[k]->cy, py - dy1, py - dy0);
            e = MAX(e, rr_ext(rs[k], yc, 1 - blur));
        }
        if (e < 0)
            continue;
        int sa, sb, ca, cb;
        cols(p->sh.a.cx - e + dx0, p->sh.a.cx + e + dx1, &sa, &sb);
        occ_span(py, &ca, &cb);
        GFX_COLS(i, MAX(sa, x0), MIN(sb, x1 + ex)) {
            if (i >= ca && i <= cb) {
                i = cb;
                continue;
            }
            int px = P(i) + 8, gx, gy;
            int s = 256;
            if (p->tx || p->ty) {
                int u = px - p->ccx, v = py - p->ccy;
                int depth = clampi((u * p->tx + v * p->ty) / p->R, -256, 256);
                s = 256 - depth * 120 / 256;
            }
            int d = shape_eval(&p->sh, px - ox * s / 256, py - oy * s / 256,
                               &gx, &gy, -blur, blur);
            int a = clampi((d + blur) * 255 / (2 * blur), 0, 255);
            if (a)
                gfx_blend(i, j, 0x000000, a * strength / 255);
        }
    }
}

/* ---- lettering ------------------------------------------------------ */

/* Strokes on a 12 x 16 grid; (-1,-1) lifts the pen, (-2,-2) ends. */
static const signed char g_A[] = { 0,16, 6,0, 12,16, -1,-1, 2,11, 10,11, -2,-2 };
static const signed char g_B[] = { 0,0, 0,16, -1,-1, 0,0, 8,0, 11,2, 11,6, 8,8,
                                   0,8, -1,-1, 8,8, 12,10, 12,14, 9,16, 0,16,
                                   -2,-2 };
static const signed char g_C[] = { 12,3, 9,0, 3,0, 0,3, 0,13, 3,16, 9,16, 12,13,
                                   -2,-2 };
static const signed char g_E[] = { 12,0, 0,0, 0,16, 12,16, -1,-1, 0,8, 9,8,
                                   -2,-2 };
static const signed char g_H[] = { 0,0, 0,16, -1,-1, 12,0, 12,16, -1,-1, 0,8,
                                   12,8, -2,-2 };
static const signed char g_I[] = { 6,0, 6,16, -2,-2 };
static const signed char g_L[] = { 0,0, 0,16, 12,16, -2,-2 };
static const signed char g_M[] = { 0,16, 0,0, 6,9, 12,0, 12,16, -2,-2 };
static const signed char g_O[] = { 3,0, 9,0, 12,3, 12,13, 9,16, 3,16, 0,13, 0,3,
                                   3,0, -2,-2 };
static const signed char g_Q[] = { 3,0, 9,0, 12,3, 12,13, 9,16, 3,16, 0,13, 0,3,
                                   3,0, -1,-1, 7,11, 12,17, -2,-2 };
static const signed char g_R[] = { 0,16, 0,0, 8,0, 11,2, 11,6, 8,8, 0,8, -1,-1,
                                   7,8, 12,16, -2,-2 };
static const signed char g_S[] = { 12,3, 9,0, 3,0, 0,3, 0,5, 3,8, 9,8, 12,11,
                                   12,13, 9,16, 3,16, 0,13, -2,-2 };
static const signed char g_T[] = { 0,0, 12,0, -1,-1, 6,0, 6,16, -2,-2 };
static const signed char g_U[] = { 0,0, 0,13, 3,16, 9,16, 12,13, 12,0, -2,-2 };
static const signed char g_X[] = { 0,0, 12,16, -1,-1, 12,0, 0,16, -2,-2 };

static const signed char *glyph(char c)
{
    switch (c) {
    case 'A': return g_A; case 'B': return g_B; case 'C': return g_C;
    case 'E': return g_E; case 'H': return g_H; case 'I': return g_I;
    case 'L': return g_L; case 'M': return g_M; case 'O': return g_O;
    case 'Q': return g_Q; case 'R': return g_R; case 'S': return g_S;
    case 'T': return g_T; case 'U': return g_U; case 'X': return g_X;
    }
    return NULL;
}

static int text_width(const char *s, int cap)
{
    int n = rb->strlen(s);
    return n * cap * 55 / 100 + (n - 1) * cap * 28 / 100;
}

static void glyph_draw(const signed char *g, int left16, int top16, int gw16,
                       int ch16, int sw, unsigned col, int alpha)
{
    int lx = 0, ly = 0;
    bool pen = false;
    for (; g[0] != -2; g += 2) {
        if (g[0] == -1) {
            pen = false;
            continue;
        }
        int x = left16 + g[0] * gw16 / 12, y = top16 + g[1] * ch16 / 16;
        if (pen)
            gfx_line(lx, ly, x, y, sw, col, alpha);
        else
            gfx_disc(x, y, sw / 2, col, alpha);
        lx = x;
        ly = y;
        pen = true;
    }
}

/* centred at (cx, cy), cap height `cap` px; printed with a light edge below
 * right so it reads as moulded into the plastic */
static void text_draw(const char *s, int cx, int cy, int cap, unsigned ink,
                      unsigned edge)
{
    int w = text_width(s, cap);
    int left = cx - w / 2;
    /* its strokes and their light edge stay within a cap of the box */
    if (GFX_OUT(left - cap, left + w + cap, cy - cap, cy + cap))
        return;
    int sw = MAX(16, cap * 192 / 100);
    int gw = cap * 55 / 100, adv = cap * 83 / 100;
    for (int pass = 0; pass < 2; pass++) {
        int off = pass == 0 ? 12 : 0;    /* the light edge, 0.75 px lower */
        for (int i = 0; s[i]; i++) {
            const signed char *g = glyph(s[i]);
            if (g)
                glyph_draw(g, P(left + i * adv) + off, P(cy - cap / 2) + off,
                           P(gw), P(cap), sw, pass == 0 ? edge : ink,
                           pass == 0 ? 200 : 255);
        }
    }
}

/* ---- drawing the pad ------------------------------------------------ */

/* The slight slopes of the body and of a key's face take many shades of one
 * colour; a palette has none to spare, and they are flat there */
#ifdef HAVE_LCD_PALETTE
#define BODY_SLOPE  0
#define KEY_DISH    0
#else
#define BODY_SLOPE  38
#define KEY_DISH    30
#endif
#define KEY_PRESSED_DARK 12             /* percent */

static int sink_px(void)
{
    return (2 * L->dpi + 80) / 160;
}

static void draw_body(const struct scheme *sc)
{
    int top = L->top, h = L->h - top;
    for (int y = top; y < L->h; y++) {
        int l = BODY_SLOPE * 20 / 38 - (y - top) * BODY_SLOPE / h;
        gfx_rect(0, y, L->w, 1, lit(sc->body, l), 255);
    }
    /* the lip where the body meets the canvas */
    gfx_rect(0, top, L->w, 1, lit(sc->body, -110), 255);
    gfx_rect(0, top + 1, L->w, 1, lit(sc->body, 90), 255);
    gfx_rect(0, top + 2, L->w, 1, lit(sc->body, 55), 255);
    gfx_rect(0, top + 3, L->w, 1, lit(sc->body, 25), 255);
}

/* a hole in the body: a dish seen from above, dark on its lit side */
static void draw_well(const struct scheme *sc, const struct shape *sh, int bw)
{
    struct part p = { *sh, sc->well, bw, 0, true, 0, 0, 0, 1, 0, 0 };
    part_draw(&p);
}

static struct part dpad_part(const struct scheme *sc, unsigned mask)
{
    int W = L->dpad_w, H = L->dpad_h;
    int arm = H * 34 / 100;
    int tx = ((mask & OSP_RIGHT) ? 1 : 0) - ((mask & OSP_LEFT) ? 1 : 0);
    int ty = ((mask & OSP_DOWN) ? 1 : 0) - ((mask & OSP_UP) ? 1 : 0);
    if (tx && ty) {
        tx *= 181;
        ty *= 181;
    } else {
        tx *= 256;
        ty *= 256;
    }
    struct part p;
    p.sh.a = (struct rr){ P(L->dpad_cx), P(L->dpad_cy), P(W) / 2, P(arm) / 2,
                          P(arm) / 5 };
    p.sh.b = (struct rr){ P(L->dpad_cx), P(L->dpad_cy), P(arm) / 2, P(H) / 2,
                          P(arm) / 5 };
    p.sh.two = true;
    p.base = sc->dpad;
    p.bw = P(H) * 7 / 100;
    p.dish = 0;
    p.invert = false;
    p.dark = 0;
    p.tx = tx;
    p.ty = ty;
    p.R = P(MAX(W, H)) / 2;
    p.ccx = P(L->dpad_cx);
    p.ccy = P(L->dpad_cy);
    return p;
}

static void draw_dpad(const struct scheme *sc, unsigned mask)
{
    /* a cross as wide as the room left of B, in a well of its shape */
    int W = L->dpad_w, H = L->dpad_h, wm = 3 + H / 40;
    struct shape well = pill_shape(L->dpad_cx, L->dpad_cy, W + 2 * wm,
                                   H + 2 * wm);
    struct part p = dpad_part(sc, mask);
    occ = &p.sh;
    draw_well(sc, &well, P(3));
    shadow(&p, sink_px() * 12, sink_px() * 20, P(1) + 8, 150);
    occ = NULL;
    part_draw(&p);
    /* arrows moulded into the arms; the pressed arm's slips with it */
    int ax = 0, ay = 0;
    if (p.tx || p.ty) {
        ax = p.tx > 0 ? 1 : p.tx < 0 ? -1 : 0;
        ay = p.ty > 0 ? 1 : p.ty < 0 ? -1 : 0;
    }
    /* each arrow as far from its arm's end as on a square cross */
    int t = H * 12 / 100;
    unsigned dk = lit(sc->dpad, -70), hi = lit(sc->dpad, 80);
    for (int k = 0; k < 4; k++) {
        static const int dxs[4] = { 0, 0, -1, 1 }, dys[4] = { -1, 1, 0, 0 };
        int fx = dxs[k], fy = dys[k];
        int far = (fx ? W : H) / 2 - H * 16 / 100, near = far - H * 12 / 100;
        int sx = 0, sy = 0;
        bool pr = (k == 0 && (mask & OSP_UP)) || (k == 1 && (mask & OSP_DOWN))
                  || (k == 2 && (mask & OSP_LEFT)) || (k == 3 && (mask & OSP_RIGHT));
        if (pr) {
            sx = ax;
            sy = ay;
        }
        int ex = L->dpad_cx * 16 + (fx * far + sx) * 16;
        int ey = L->dpad_cy * 16 + (fy * far + sy) * 16;
        int bx = L->dpad_cx * 16 + (fx * near + sx) * 16;
        int by = L->dpad_cy * 16 + (fy * near + sy) * 16;
        int px = -fy * t * 16, py = fx * t * 16;
        gfx_tri(ex + 12, ey + 12, bx + px + 12, by + py + 12, bx - px + 12,
                by - py + 12, hi, 190);
        gfx_tri(ex, ey, bx + px, by + py, bx - px, by - py, dk, 255);
    }
    /* the centre dimple */
    struct shape dim = disc_shape(L->dpad_cx, L->dpad_cy, H * 11 / 100);
    struct part dp = { dim, sc->dpad, P(H) * 5 / 100, 0, true, 0, 0, 0, 1, 0, 0 };
    part_draw(&dp);
}

/* a key in its well, with its shadow; the well and the shadow leave out
 * what the key covers */
static void key_draw(const struct scheme *sc, const struct shape *well,
                     int wbw, const struct part *p, bool down)
{
    int sk = sink_px();
    occ = &p->sh;
    draw_well(sc, well, wbw);
    if (down)
        shadow(p, sk * 3, sk * 4, P(1), 140);
    else
        shadow(p, sk * 12, sk * 20, P(1) + 8, 150);
    occ = NULL;
    part_draw(p);
}

/* a round key in a round well; the cap sinks when pressed */
static void draw_round(const struct scheme *sc, int cx, int cy, int d,
                       unsigned col, bool down)
{
    int r = d / 2, sk = sink_px(), wm = MAX(2, mm(4));
    struct shape well = disc_shape(cx, cy, r + wm);
    int oy = down ? sk : 0;
    struct part p;
    p.sh = disc_shape(cx, cy + oy, r);
    p.base = col;
    p.bw = P(d) * 11 / 100;
    p.dish = KEY_DISH;
    p.invert = false;
    p.dark = down ? KEY_PRESSED_DARK : 0;
    p.tx = p.ty = 0;
    p.R = P(r);
    p.ccx = P(cx);
    p.ccy = P(cy + oy);
    key_draw(sc, &well, P(wm), &p, down);
}

static void draw_pill(const struct scheme *sc, int cx, int cy, bool down,
                      const char *label)
{
    int w = L->pill_w, h = L->pill_h, sk = sink_px(), wm = MAX(2, mm(4));
    struct shape well = pill_shape(cx, cy, w + 2 * wm, h + 2 * wm);
    int oy = down ? sk : 0;
    struct part p;
    p.sh = pill_shape(cx, cy + oy, w, h);
    p.base = sc->pill;
    p.bw = P(h) * 24 / 100;
    p.dish = 0;
    p.invert = false;
    p.dark = down ? 12 : 0;
    p.tx = p.ty = 0;
    p.R = P(h);
    p.ccx = P(cx);
    p.ccy = P(cy + oy);
    key_draw(sc, &well, P(wm), &p, down);
    text_draw(label, cx, cy + oy, h * 28 / 100 + 1, darken(sc->pill, 55),
              lit(sc->pill, 95));
}

static void pad_draw(int scheme, unsigned mask)
{
    const struct scheme *sc = &schemes[scheme];
    draw_body(sc);
    draw_dpad(sc, mask);
    draw_round(sc, L->a_cx, L->a_cy, L->d, sc->ab, mask & OSP_A);
    draw_round(sc, L->b_cx, L->b_cy, L->d, sc->ab, mask & OSP_B);
    int ly = L->a_cy + L->d / 2 + mm(3) + L->cap / 2 + 1;
    text_draw("A", L->a_cx, ly, L->cap, sc->ink, lit(sc->body, 90));
    ly = L->b_cy + L->d / 2 + mm(3) + L->cap / 2 + 1;
    text_draw("B", L->b_cx, ly, L->cap, sc->ink, lit(sc->body, 90));
    draw_pill(sc, L->sel_cx, L->sel_cy, mask & OSP_SELECT, "SELECT");
    draw_pill(sc, L->start_cx, L->start_cy, mask & OSP_START, "START");
    /* quit: a small dark round key marked with the power symbol, an
     * open ring and a bar through its gap; pressed in, a pressed-in
     * marking (a highlight below, the ink above) */
    draw_round(sc, L->q_cx, L->q_cy, L->q_d, sc->quit, mask & OSP_QUIT);
    int oy = (mask & OSP_QUIT) ? sink_px() : 0;
    int r = L->q_d * 22 / 100;
    unsigned xc = lit(sc->quit, -90), xh = lit(sc->quit, 90);
    int qx = P(L->q_cx), qy = P(L->q_cy + oy) + P(r) / 8;
    int w = MAX(P(1), P(L->q_d) / 11);
    for (int pass = 0; pass < 2; pass++) {
        int o = pass == 0 ? 12 : 0;
        unsigned c = pass == 0 ? xh : xc;
        /* the ring from 40 degrees right of the top round to 40 left */
        int px = 0, py = 0;
        for (int a = 40; a <= 320; a += 20) {
            int x = qx + P(r) * fp14_sin(a) / 16384;
            int y = qy - P(r) * fp14_cos(a) / 16384;
            if (a > 40)
                gfx_line(px + o, py + o, x + o, y + o, w, c, 255);
            px = x;
            py = y;
        }
        gfx_line(qx + o, qy - P(r) * 13 / 10 + o, qx + o, qy - P(r) / 6 + o,
                 w, c, 255);
    }
}

/* Draw one rectangle of the pad, or all of it */
#ifdef HAVE_LCD_PALETTE
/* The framebuffer's pixels are packed palette entries: the rectangle is
 * composed in full colour in a band of RAM, a strip of rows at a time, and
 * each strip goes to the framebuffer as the palette's nearest colours */
static fb_data band[LCD_WIDTH * 8];

static void draw_area(int scheme, unsigned mask, int x, int y, int w, int h)
{
    struct viewport *before = rb->lcd_set_viewport(NULL);
    struct viewport whole = *rb->lcd_set_viewport(NULL);
    int rows = LCD_WIDTH * 8 / w;

    whole.height = LCD_HEIGHT;          /* a game's canvas ends above the pad */
    rb->lcd_set_viewport(&whole);
    gfx_stride = w;
    for (int end = y + h; y < end; y += rows) {
        int n = MIN(rows, end - y);
        gfx_fb = (fb_data *)((uintptr_t)band - (y * w + x) * sizeof(fb_data));
        gfx_set_clip(x, y, w, n);
        pad_draw(scheme, mask);
        rb->lcd_bitmap(band, x, y, w, n);
    }
    rb->lcd_set_viewport(before);
    gfx_no_clip();
}

static void draw_all(int scheme, unsigned mask)
{
    draw_area(scheme, mask, 0, L->top, L->w, L->h - L->top);
}

/* The colours that carry the shapes: each material, lit and in shade, the
 * most needed first */
int pad_colors(int scheme, fb_data colors[PAD_COLORS])
{
    const struct scheme *sc = &schemes[scheme];
    const unsigned shades[] = {
        sc->body, sc->dpad, sc->ab, sc->pill, sc->well, sc->ink,
        lit(sc->dpad, -100), lit(sc->dpad, 80),
        darken(sc->ab, KEY_PRESSED_DARK), lit(sc->ab, 60), lit(sc->ab, -100),
        lit(sc->dpad, 40), lit(sc->dpad, 125),  /* the cross when tilted */
        sc->quit, lit(sc->pill, 95), lit(sc->pill, -110),
        lit(sc->body, 90), lit(sc->body, -110),
    };

    for (int i = 0; i < PAD_COLORS; i++)
        colors[i] = gfx_pack(shades[i]);
    return PAD_COLORS;
}
#else
static void draw_area(int scheme, unsigned mask, int x, int y, int w, int h)
{
    gfx_set_clip(x, y, w, h);
    pad_draw(scheme, mask);
    gfx_no_clip();
}

static void draw_all(int scheme, unsigned mask)
{
    gfx_no_clip();
    pad_draw(scheme, mask);
}
#endif

/* ---- the cache: every state drawn once, a press is a copy ----------- */

/* The pad's area is cut into rectangles, one per control: in the small
 * keys' row Select, Start and the power key; below it the d-pad's part,
 * B and A. Each rectangle is drawn, clipped to it, once idle and once for
 * each state of its control (the d-pad: its four arms; a diagonal is
 * drawn when held); pad_show() copies in the states held. A shadow that
 * crosses into a neighbour's rectangle is drawn with the neighbour idle:
 * a pixel or two, and only while both are pressed. */
#if PLUGIN_BUFFER_SIZE >= 0x60000
#define CACHE_PX (LCD_WIDTH * LCD_HEIGHT * 5 / 4)
static fb_data cache[CACHE_PX];
#else
/* no room (the T28M's 64 KiB): each change is drawn, its regions alone */
#define CACHE_PX 0
static fb_data *const cache = NULL;
#endif

/* the d-pad's states, clockwise from up */
static const unsigned char dirs[8] = {
    OSP_UP, OSP_UP | OSP_RIGHT, OSP_RIGHT, OSP_DOWN | OSP_RIGHT,
    OSP_DOWN, OSP_DOWN | OSP_LEFT, OSP_LEFT, OSP_UP | OSP_LEFT,
};

struct region {
    short x, y, w, h;
    unsigned bits;          /* the control drawn here */
    int idle;               /* offsets into cache[] */
    int pressed[8];         /* one state; the d-pad's eight */
};
static struct region regions[6];
static int nregions;
static bool cached;
static int pad_scheme;
static unsigned shown;      /* what the panel shows, ~0: nothing yet */

static void region_add(int x0, int y0, int x1, int y1, unsigned bits)
{
    struct region *r = &regions[nregions++];
    r->x = x0;
    r->y = y0;
    r->w = x1 - x0;
    r->h = y1 - y0;
    r->bits = bits;
}

/* the cut */
static void regions_cut(void)
{
    const struct onscreen_pad_layout *l = L;
    nregions = 0;
    int top = l->top, h = l->h, rt = l->row_top;
    int xd = (l->dpad_cx + l->dpad_w / 2 + l->b_cx - l->d / 2) / 2;
    int xb = (l->a_cx + l->b_cx) / 2;
    int xs = (l->sel_cx + l->start_cx) / 2;
    int xq = (l->start_cx + l->pill_w / 2 + l->q_cx - l->q_d / 2) / 2;
    region_add(2 * l->sel_cx - xs, top, xs, rt, OSP_SELECT);
    region_add(xs, top, xq, rt, OSP_START);
    region_add(xq, top, l->w, rt, OSP_QUIT);
    region_add(0, rt, xd, h, OSP_DIRS);
    region_add(xd, rt, xb, h, OSP_B);
    region_add(xb, rt, l->w, h, OSP_A);
}

static void render(const struct region *r, unsigned mask, int at)
{
    gfx_set_clip(r->x, r->y, r->w, r->h);
    pad_draw(pad_scheme, mask);
    gfx_save(cache + at, r->x, r->y, r->w, r->h);
}

void pad_prepare(int scheme)
{
    pad_scheme = scheme;
    shown = ~0u;
    cached = false;
    regions_cut();
    int need = 0;
    for (int i = 0; i < nregions; i++) {
        int area = regions[i].w * regions[i].h;
        need += area * (regions[i].bits == OSP_DIRS ? 5 : 2);
    }
    if (need > CACHE_PX)
        return;                 /* drawn on each change instead */
    int at = 0;
    for (int i = 0; i < nregions; i++) {
        struct region *r = &regions[i];
        int area = r->w * r->h;
        r->idle = at;
        render(r, 0, at);
        at += area;
        if (r->bits == OSP_DIRS) {
            for (int k = 0; k < 8; k++) {
                r->pressed[k] = -1;
                if (k & 1)
                    continue;           /* a diagonal */
                r->pressed[k] = at;
                render(r, dirs[k], at);
                at += area;
            }
        } else {
            r->pressed[0] = at;
            render(r, r->bits, at);
            at += area;
        }
    }
    gfx_no_clip();
    cached = true;
}

/* the cached state of R for HELD, -1 for one drawn when held */
static int state_of(const struct region *r, unsigned held)
{
    unsigned m = held & r->bits;
    if (!m)
        return r->idle;
    if (r->bits != OSP_DIRS)
        return r->pressed[0];
    for (int k = 0; k < 8; k++)
        if (dirs[k] == m)
            return r->pressed[k];
    return -1;                  /* up and down at once: not a d-pad state */
}

bool pad_show(unsigned held, bool all)
{
    const struct onscreen_pad_layout *l = L;
    if (all)
        shown = ~0u;
    if (held == shown)
        return false;
    int x0 = l->w, x1 = 0, y0 = l->h, y1 = l->top;
    if (!nregions || shown == ~0u) {
        draw_all(pad_scheme, held);
        x0 = 0, x1 = l->w, y0 = l->top, y1 = l->h;
    } else {
        for (int i = 0; i < nregions; i++) {
            const struct region *r = &regions[i];
            if (!((held ^ shown) & r->bits))
                continue;
            int st = cached ? state_of(r, held) : -1;
            if (st >= 0)
                gfx_restore(cache + st, r->x, r->y, r->w, r->h);
            else {
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
                /* a few ms boosted, three times that not (the T28M) */
                rb->cpu_boost(true);
#endif
                draw_area(pad_scheme, held, r->x, r->y, r->w, r->h);
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
                rb->cpu_boost(false);
#endif
            }
            x0 = MIN(x0, r->x);
            x1 = MAX(x1, r->x + r->w);
            y0 = MIN(y0, r->y);
            y1 = MAX(y1, r->y + r->h);
        }
    }
    shown = held;
    if (x1 > x0)
        rb->lcd_update_rect(x0, y0, x1 - x0, y1 - y0);
    return true;
}
