/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

/* Lightweight freestanding RGB565 graphics, 5x7 font, and math helpers for KCApps. */
#ifndef KCAPP_GFX_H
#define KCAPP_GFX_H
#ifdef __wasm__
#include "kcapp_client.h"
#else
#include "kcapp.h"
#endif
#include <stddef.h>
#include <stdint.h>

#define KC_RGB565(r, g, b) \
    ((uint16_t)((((uint32_t)(r) & 0xF8u) << 8) | (((uint32_t)(g) & 0xFCu) << 3) | ((uint32_t)(b) >> 3)))

enum {
    COL_BG      = KC_RGB565(12, 16, 24),
    COL_PANEL   = KC_RGB565(20, 26, 38),
    COL_EDGE    = KC_RGB565(46, 58, 78),
    COL_GRID    = KC_RGB565(32, 42, 58),
    COL_TEXT    = KC_RGB565(232, 238, 248),
    COL_DIM     = KC_RGB565(138, 152, 176),
    COL_ACCENT  = KC_RGB565(236, 92, 152),
    COL_CYAN    = KC_RGB565(64, 216, 244),
    COL_GREEN   = KC_RGB565(72, 224, 132),
    COL_YELLOW  = KC_RGB565(248, 206, 72),
    COL_ORANGE  = KC_RGB565(248, 144, 64),
    COL_RED     = KC_RGB565(244, 84, 92)
};

#if defined(__GNUC__) || defined(__clang__)
#define KC_NOINLINE __attribute__((noinline, unused))
#else
#define KC_NOINLINE
#endif

/* Freestanding math helpers (deterministic on wasm32-freestanding and native host). */
static const double KC_PI = 3.14159265358979323846;
static const double KC_TWO_PI = 6.28318530717958647692;
static const double KC_DEG2RAD = 0.01745329251994329577;
static const double KC_RAD2DEG = 57.2957795130823208768;

static inline double kc_fabs(double x) {
#ifdef __wasm__
    return __builtin_fabs(x);
#else
    return x < 0.0 ? -x : x;
#endif
}
static inline double kc_floor(double x) {
#ifdef __wasm__
    return __builtin_floor(x);
#else
    int64_t i = (int64_t)x;
    return (double)i > x ? (double)(i - 1) : (double)i;
#endif
}
static KC_NOINLINE double kc_fmod(double x, double y) {
    return y == 0.0 ? 0.0 : x - kc_floor(x / y) * y;
}
static inline double kc_sqrt(double x) {
    if (x <= 0.0)
        return 0.0;
#ifdef __wasm__
    return __builtin_sqrt(x);
#else
    double g = x > 1.0 ? x * 0.5 : 1.0;
    for (int i = 0; i < 24; i++)
        g = 0.5 * (g + x / g);
    return g;
#endif
}
static inline float kc_sqrtf(float x) {
    if (x <= 0.0f)
        return 0.0f;
#ifdef __wasm__
    return __builtin_sqrtf(x);
#else
    return (float)kc_sqrt((double)x);
#endif
}
static KC_NOINLINE double kc_sin(double x) {
    x = kc_fmod(x + KC_PI, KC_TWO_PI);
    if (x < 0.0)
        x += KC_TWO_PI;
    x -= KC_PI;
    if (x > KC_PI * 0.5)
        x = KC_PI - x;
    else if (x < -KC_PI * 0.5)
        x = -KC_PI - x;
    double x2 = x * x;
    double term = x, sum = x;
    for (int k = 1; k <= 8; k++) {
        term = -term * x2 / (double)((2 * k) * (2 * k + 1));
        sum += term;
    }
    return sum;
}
static KC_NOINLINE double kc_cos(double x) { return kc_sin(x + KC_PI * 0.5); }
static KC_NOINLINE double kc_atan(double z) {
    int neg = z < 0.0;
    if (neg)
        z = -z;
    int inv = z > 1.0;
    if (inv)
        z = 1.0 / z;
    /* Reduce further to |u| <= tan(pi/12) ~ 0.268 for fast, accurate convergence. */
    int shifted = 0;
    const double sq3 = 1.7320508075688772935;
    if (z > 0.2679491924311227) {
        z = (z * sq3 - 1.0) / (sq3 + z);
        shifted = 1;
    }
    double z2 = z * z;
    double term = z, sum = z;
    for (int k = 1; k <= 9; k++) {
        term = -term * z2;
        sum += term / (double)(2 * k + 1);
    }
    if (shifted)
        sum += KC_PI / 6.0;
    if (inv)
        sum = KC_PI * 0.5 - sum;
    return neg ? -sum : sum;
}
static KC_NOINLINE double kc_atan2(double y, double x) {
    if (x > 0.0)
        return kc_atan(y / x);
    if (x < 0.0)
        return y >= 0.0 ? kc_atan(y / x) + KC_PI : kc_atan(y / x) - KC_PI;
    return y > 0.0 ? KC_PI * 0.5 : y < 0.0 ? -KC_PI * 0.5 : 0.0;
}
static KC_NOINLINE double kc_asin(double x) {
    if (x >= 1.0)
        return KC_PI * 0.5;
    if (x <= -1.0)
        return -KC_PI * 0.5;
    return kc_atan2(x, kc_sqrt(1.0 - x * x));
}
static KC_NOINLINE float kc_log10f(float x) {
    if (x <= 1e-20f)
        return -20.0f;
    union {
        float f;
        uint32_t u;
    } v = {x};
    int exp2 = (int)((v.u >> 23) & 0xffu) - 127;
    v.u = (v.u & 0x007fffffu) | 0x3f800000u; /* mantissa in [1, 2) */
    float m = v.f;
    float y = (m - 1.0f) / (m + 1.0f);
    float y2 = y * y;
    float ln_m = 2.0f * y * (1.0f + y2 * (1.0f / 3.0f + y2 * (1.0f / 5.0f + y2 / 7.0f)));
    return ((float)exp2 * 0.69314718f + ln_m) * 0.43429448f;
}

/* Freestanding string formatting helpers (no libc snprintf required). */
typedef struct {
    char *buf;
    uint32_t cap, len;
} kc_strbuf;

static inline void sb_init(kc_strbuf *s, char *buf, uint32_t cap) {
    s->buf = buf;
    s->cap = cap;
    s->len = 0;
    if (cap)
        buf[0] = 0;
}
static inline void sb_ch(kc_strbuf *s, char c) {
    if (s->len + 1 < s->cap) {
        s->buf[s->len++] = c;
        s->buf[s->len] = 0;
    }
}
static KC_NOINLINE void sb_str(kc_strbuf *s, const char *p) {
    if (!p)
        return;
    while (*p)
        sb_ch(s, *p++);
}
static KC_NOINLINE void sb_u64(kc_strbuf *s, uint64_t v, unsigned min_digits, char pad) {
    char tmp[24];
    unsigned n = 0;
    do {
        tmp[n++] = (char)('0' + (v % 10u));
        v /= 10u;
    } while (v && n < sizeof(tmp));
    while (n < min_digits && n < sizeof(tmp))
        tmp[n++] = pad;
    while (n--)
        sb_ch(s, tmp[n]);
}
static KC_NOINLINE void sb_i64(kc_strbuf *s, int64_t v) {
    if (v < 0) {
        sb_ch(s, '-');
        sb_u64(s, (uint64_t)(-(v + 1)) + 1u, 1, '0');
    } else {
        sb_u64(s, (uint64_t)v, 1, '0');
    }
}
static KC_NOINLINE void sb_fixed(kc_strbuf *s, double v, unsigned decimals) {
    if (v < 0.0) {
        sb_ch(s, '-');
        v = -v;
    }
    uint64_t scale = 1;
    for (unsigned i = 0; i < decimals; i++)
        scale *= 10u;
    uint64_t scaled = (uint64_t)(v * (double)scale + 0.5);
    sb_u64(s, scaled / scale, 1, '0');
    if (decimals) {
        sb_ch(s, '.');
        sb_u64(s, scaled % scale, decimals, '0');
    }
}
static KC_NOINLINE void sb_hex(kc_strbuf *s, uint32_t v, unsigned digits) {
    static const char hex[] = "0123456789ABCDEF";
    for (unsigned i = digits; i > 0; i--)
        sb_ch(s, hex[(v >> ((i - 1) * 4)) & 0xfu]);
}

/* Compact 5x7 ASCII font (characters 32..126), column-major 5 bytes per glyph. */
static const uint8_t kc_font5x7[95][5] = {
    {0x00,0x00,0x00,0x00,0x00},{0x00,0x00,0x5f,0x00,0x00},{0x00,0x07,0x00,0x07,0x00},
    {0x14,0x7f,0x14,0x7f,0x14},{0x24,0x2a,0x7f,0x2a,0x12},{0x23,0x13,0x08,0x64,0x62},
    {0x36,0x49,0x55,0x22,0x50},{0x00,0x05,0x03,0x00,0x00},{0x00,0x1c,0x22,0x41,0x00},
    {0x00,0x41,0x22,0x1c,0x00},{0x14,0x08,0x3e,0x08,0x14},{0x08,0x08,0x3e,0x08,0x08},
    {0x00,0x50,0x30,0x00,0x00},{0x08,0x08,0x08,0x08,0x08},{0x00,0x60,0x60,0x00,0x00},
    {0x20,0x10,0x08,0x04,0x02},{0x3e,0x51,0x49,0x45,0x3e},{0x00,0x42,0x7f,0x40,0x00},
    {0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4b,0x31},{0x18,0x14,0x12,0x7f,0x10},
    {0x27,0x45,0x45,0x45,0x39},{0x3c,0x4a,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36},{0x06,0x49,0x49,0x29,0x1e},{0x00,0x36,0x36,0x00,0x00},
    {0x00,0x56,0x36,0x00,0x00},{0x08,0x14,0x22,0x41,0x00},{0x14,0x14,0x14,0x14,0x14},
    {0x00,0x41,0x22,0x14,0x08},{0x02,0x01,0x51,0x09,0x06},{0x32,0x49,0x79,0x41,0x3e},
    {0x7e,0x11,0x11,0x11,0x7e},{0x7f,0x49,0x49,0x49,0x36},{0x3e,0x41,0x41,0x41,0x22},
    {0x7f,0x41,0x41,0x22,0x1c},{0x7f,0x49,0x49,0x49,0x41},{0x7f,0x09,0x09,0x09,0x01},
    {0x3e,0x41,0x49,0x49,0x7a},{0x7f,0x08,0x08,0x08,0x7f},{0x00,0x41,0x7f,0x41,0x00},
    {0x20,0x40,0x41,0x3f,0x01},{0x7f,0x08,0x14,0x22,0x41},{0x7f,0x40,0x40,0x40,0x40},
    {0x7f,0x02,0x0c,0x02,0x7f},{0x7f,0x04,0x08,0x10,0x7f},{0x3e,0x41,0x41,0x41,0x3e},
    {0x7f,0x09,0x09,0x09,0x06},{0x3e,0x41,0x51,0x21,0x5e},{0x7f,0x09,0x19,0x29,0x46},
    {0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7f,0x01,0x01},{0x3f,0x40,0x40,0x40,0x3f},
    {0x1f,0x20,0x40,0x20,0x1f},{0x3f,0x40,0x38,0x40,0x3f},{0x63,0x14,0x08,0x14,0x63},
    {0x07,0x08,0x70,0x08,0x07},{0x61,0x51,0x49,0x45,0x43},{0x00,0x7f,0x41,0x41,0x00},
    {0x02,0x04,0x08,0x10,0x20},{0x00,0x41,0x41,0x7f,0x00},{0x04,0x02,0x01,0x02,0x04},
    {0x40,0x40,0x40,0x40,0x40},{0x00,0x01,0x02,0x04,0x00},{0x20,0x54,0x54,0x54,0x78},
    {0x7f,0x48,0x44,0x44,0x38},{0x38,0x44,0x44,0x44,0x20},{0x38,0x44,0x44,0x48,0x7f},
    {0x38,0x54,0x54,0x54,0x18},{0x08,0x7e,0x09,0x01,0x02},{0x0c,0x52,0x52,0x52,0x3e},
    {0x7f,0x08,0x04,0x04,0x78},{0x00,0x44,0x7d,0x40,0x00},{0x20,0x40,0x44,0x3d,0x00},
    {0x7f,0x10,0x28,0x44,0x00},{0x00,0x41,0x7f,0x40,0x00},{0x7c,0x04,0x18,0x04,0x78},
    {0x7c,0x08,0x04,0x04,0x78},{0x38,0x44,0x44,0x44,0x38},{0x7c,0x14,0x14,0x14,0x08},
    {0x08,0x14,0x14,0x18,0x7c},{0x7c,0x08,0x04,0x04,0x08},{0x48,0x54,0x54,0x54,0x20},
    {0x04,0x3f,0x44,0x40,0x20},{0x3c,0x40,0x40,0x20,0x7c},{0x1c,0x20,0x40,0x20,0x1c},
    {0x3c,0x40,0x30,0x40,0x3c},{0x44,0x28,0x10,0x28,0x44},{0x0c,0x50,0x50,0x50,0x3c},
    {0x44,0x64,0x54,0x4c,0x44},{0x00,0x08,0x36,0x41,0x00},{0x00,0x00,0x7f,0x00,0x00},
    {0x00,0x41,0x36,0x08,0x00},{0x08,0x04,0x08,0x10,0x08}
};

#ifdef __wasm__
static uint16_t kc_fb[KC_WIDTH * KC_HEIGHT];
static kc_pixel_packet kc_pkt;

static KC_NOINLINE void gfx_clear(uint16_t col) {
    for (uint32_t i = 0; i < KC_WIDTH * KC_HEIGHT; i++)
        kc_fb[i] = col;
}
static inline void gfx_px(int x, int y, uint16_t col) {
    if (x >= 0 && x < KC_WIDTH && y >= 0 && y < KC_HEIGHT)
        kc_fb[y * KC_WIDTH + x] = col;
}
static KC_NOINLINE void gfx_fill(int x, int y, int w, int h, uint16_t col) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > KC_WIDTH) w = KC_WIDTH - x;
    if (y + h > KC_HEIGHT) h = KC_HEIGHT - y;
    for (int j = 0; j < h; j++) {
        uint16_t *row = kc_fb + (y + j) * KC_WIDTH + x;
        for (int i = 0; i < w; i++)
            row[i] = col;
    }
}
static KC_NOINLINE void gfx_rect(int x, int y, int w, int h, uint16_t col) {
    gfx_fill(x, y, w, 1, col);
    gfx_fill(x, y + h - 1, w, 1, col);
    gfx_fill(x, y, 1, h, col);
    gfx_fill(x + w - 1, y, 1, h, col);
}
static KC_NOINLINE void gfx_line(int x0, int y0, int x1, int y1, uint16_t col) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int sx = x0 < x1 ? 1 : -1;
    int dy = -(y1 > y0 ? y1 - y0 : y0 - y1);
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        gfx_px(x0, y0, col);
        if (x0 == x1 && y0 == y1)
            break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
static KC_NOINLINE void gfx_circle(int cx, int cy, int r, uint16_t col) {
    int x = r, y = 0, err = 1 - r;
    while (x >= y) {
        gfx_px(cx + x, cy + y, col); gfx_px(cx + y, cy + x, col);
        gfx_px(cx - y, cy + x, col); gfx_px(cx - x, cy + y, col);
        gfx_px(cx - x, cy - y, col); gfx_px(cx - y, cy - x, col);
        gfx_px(cx + y, cy - x, col); gfx_px(cx + x, cy - y, col);
        y++;
        if (err < 0)
            err += 2 * y + 1;
        else {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}
static KC_NOINLINE void gfx_disc(int cx, int cy, int r, uint16_t col) {
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++)
            if (dx * dx + dy * dy <= r * r)
                gfx_px(cx + dx, cy + dy, col);
}
static KC_NOINLINE void gfx_text(int x, int y, const char *s, uint16_t col, int scale) {
    if (!s || scale < 1)
        return;
    for (; *s; s++, x += 6 * scale) {
        unsigned c = (unsigned char)*s;
        if (c < 32 || c > 126)
            c = '?';
        const uint8_t *g = kc_font5x7[c - 32];
        for (int col_i = 0; col_i < 5; col_i++) {
            uint8_t bits = g[col_i];
            for (int row_i = 0; row_i < 7; row_i++) {
                if (bits & (1u << row_i))
                    gfx_fill(x + col_i * scale, y + row_i * scale, scale, scale, col);
            }
        }
    }
}
static KC_NOINLINE void gfx_softkeys(const char *k1, const char *k2, const char *k3,
                                     const char *k4, const char *k5) {
    const char *labels[5] = {k1, k2, k3, k4, k5};
    const int bar_h = 33;
    const int bar_y = KC_HEIGHT - bar_h;
    gfx_fill(0, bar_y - 1, KC_WIDTH, bar_h + 1, COL_BG);
    for (int i = 0; i < 5; i++) {
        int x = i * 160;
        gfx_fill(x, bar_y, 159, bar_h, COL_PANEL);
        gfx_rect(x, bar_y, 159, bar_h, i == 4 ? COL_RED : COL_EDGE);
        if (labels[i]) {
            int len = 0;
            while (labels[i][len])
                len++;
            int tw = len * 6;
            int tx = x + (159 - tw) / 2;
            if (tx < x + 4)
                tx = x + 4;
            gfx_text(tx, bar_y + 13, labels[i], i == 4 ? COL_RED : COL_TEXT, 1);
        }
    }
}
static KC_NOINLINE void gfx_flush(void) {
    const uint16_t band = 20; /* 800 * 20 * 2 = 32000 <= KC_PACKET_MAX - 8 */
    for (uint16_t y = 0; y < KC_HEIGHT; y += band) {
        uint16_t h = (uint16_t)(y + band <= KC_HEIGHT ? band : KC_HEIGHT - y);
        kc_pkt.rect = (kc_app_rect){0, y, KC_WIDTH, h};
        uint32_t count = (uint32_t)KC_WIDTH * h;
        const uint16_t *src = kc_fb + (uint32_t)y * KC_WIDTH;
        for (uint32_t i = 0; i < count; i++)
            kc_pkt.data[i] = src[i];
        kc_pixels(&kc_pkt);
    }
}
static KC_NOINLINE void kc_log(const char *s) {
    uint32_t n = 0;
    while (s[n] && n < 1024)
        n++;
    if (n)
        kc_console(s, n);
}
static KC_NOINLINE uint32_t kc_now_ms(void) {
    uint32_t t = 0;
    kc_millis(&t);
    return t;
}
#endif
#endif
