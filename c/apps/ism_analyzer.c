/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

/* KCApp: 433/315/868/915 MHz ISM OOK/FSK Signal Analyzer & Decoder
 * Showcases: KC_RX_CONFIG(demod=0), KC_IQ_WAIT (buffered raw IQ), KC_FFT,
 *            KC_WALLTIME, KC_STORE_*, RGB565 logic/envelope scope + histogram, USB3 KC_CONSOLE.
 */
#include "ism_decode.h"

typedef struct {
    uint32_t magic;
    uint32_t band_ix;
    int32_t fine_hz;
    uint32_t thresh_mode;
} ism_cfg_store;

#define ISM_CFG_MAGIC 0x49534d31u

static const struct {
    const char *label;
    uint32_t hz;
} BANDS[] = {
    {"433.92 MHz", 433920000u},
    {"315.00 MHz", 315000000u},
    {"868.35 MHz", 868350000u},
    {"915.00 MHz", 915000000u}
};
enum { BAND_COUNT = sizeof(BANDS) / sizeof(BANDS[0]), LOG_ROWS = 4 };

static kc_iq_frame iq_frame;
static kc_fft_frame fft_frame;
static kc_store_read_buf store_rbuf;
static kc_store_write_packet store_wpkt;
static ism_decoder dec;
static ism_packet history[LOG_ROWS];
static unsigned hist_count;
static float frozen_env[ISM_SCOPE_LEN];
static uint8_t frozen_bit[ISM_SCOPE_LEN];
static unsigned frozen_len;

static KC_NOINLINE void copy_name(char dst[KC_STORE_NAME_MAX], const char *src) {
    for (unsigned i = 0; i < KC_STORE_NAME_MAX; i++) dst[i] = 0;
    for (unsigned i = 0; src[i] && i + 1 < KC_STORE_NAME_MAX; i++) dst[i] = src[i];
}

static KC_NOINLINE void format_packet(const ism_packet *p, char *out, uint32_t cap) {
    kc_strbuf s;
    sb_init(&s, out, cap);
    if (p->proto == ISM_PROTO_EV1527) {
        sb_str(&s, "EV1527 ADDR=0x");
        sb_hex(&s, (p->code_lo >> 4) & 0xfffffu, 5);
        sb_str(&s, " KEY=0x");
        sb_hex(&s, p->code_lo & 0xfu, 1);
        sb_str(&s, " T=");
        sb_u64(&s, p->unit_us, 1, '0');
        sb_str(&s, "us x");
        sb_u64(&s, p->repeat_count, 1, '0');
    } else if (p->proto == ISM_PROTO_NEXUS) {
        sb_str(&s, "NEXUS CH");
        sb_u64(&s, p->channel, 1, '0');
        sb_str(&s, " T=");
        sb_fixed(&s, (double)p->temp_deci_c * 0.1, 1);
        sb_str(&s, "C RH=");
        sb_u64(&s, p->humidity_pct, 1, '0');
        sb_str(&s, "% ");
        sb_str(&s, p->battery_ok ? "BATT:OK" : "BATT:LO");
    } else {
        sb_str(&s, "OOK ");
        sb_u64(&s, p->bits, 1, '0');
        sb_str(&s, "b 0x");
        sb_hex(&s, p->code_lo, 8);
        sb_str(&s, " T=");
        sb_u64(&s, p->unit_us, 1, '0');
        sb_str(&s, "us x");
        sb_u64(&s, p->repeat_count, 1, '0');
    }
}

static KC_NOINLINE void save_cfg(unsigned band_ix, int32_t fine_hz, unsigned thresh_mode) {
    ism_cfg_store cfg = {ISM_CFG_MAGIC, band_ix, fine_hz, thresh_mode};
    copy_name(store_wpkt.header.name, "cfg.bin");
    store_wpkt.header.offset = 0;
    store_wpkt.header.size = sizeof(cfg);
    store_wpkt.header.flags = KC_STORE_WRITE_TRUNC;
    store_wpkt.header.reserved = 0;
    const uint8_t *p = (const uint8_t *)&cfg;
    for (unsigned i = 0; i < sizeof(cfg); i++) store_wpkt.data[i] = p[i];
    kc_store_write(&store_wpkt);
}

static KC_NOINLINE void save_log(void) {
    if (!hist_count)
        return;
    char text[512];
    kc_strbuf s;
    sb_init(&s, text, sizeof(text));
    for (unsigned i = 0; i < hist_count; i++) {
        char line[100];
        format_packet(&history[i], line, sizeof(line));
        sb_i64(&s, history[i].unix_sec);
        sb_ch(&s, ',');
        sb_str(&s, line);
        sb_ch(&s, '\n');
    }
    copy_name(store_wpkt.header.name, "captures.log");
    store_wpkt.header.offset = 0;
    store_wpkt.header.size = s.len;
    store_wpkt.header.flags = KC_STORE_WRITE_APPEND;
    store_wpkt.header.reserved = 0;
    for (unsigned i = 0; i < s.len; i++) store_wpkt.data[i] = (uint8_t)text[i];
    kc_store_write(&store_wpkt);
}

static KC_NOINLINE void tune_ism(uint32_t hz, uint32_t *port) {
    kc_app_rx rx = {.center = hz, .span = 200000u, .port = *port, .demod = 0, .bandwidth = 100000u};
    if (kc_rx_config(&rx) != 0 && *port == 2) {
        rx.port = 1;
        if (kc_rx_config(&rx) == 0)
            *port = 1;
    }
}

static KC_NOINLINE void render_ism_ui(unsigned band_ix, int32_t fine_hz, unsigned thresh_mode,
                                      int hold, int has_fft, const char *banner) {
    gfx_clear(COL_BG);
    gfx_fill(0, 0, KC_WIDTH, 28, COL_PANEL);
    gfx_fill(0, 28, KC_WIDTH, 1, COL_EDGE);
    gfx_text(10, 7, "ISM OOK ANALYZER", COL_ORANGE, 2);

    char hdr[96];
    kc_strbuf sb;
    sb_init(&sb, hdr, sizeof(hdr));
    sb_fixed(&sb, (double)((int64_t)BANDS[band_ix].hz + fine_hz) / 1e6, 3);
    sb_str(&sb, " MHz  PKTS:");
    sb_u64(&sb, dec.total_packets, 1, '0');
    sb_str(&sb, hold ? "  [HOLD]" : "  [RUN]");
    gfx_text(380, 10, hdr, hold ? COL_YELLOW : COL_GREEN, 1);

    const int sx = 12, sy = 36, sw = 776, sh = 132;
    gfx_fill(sx, sy, sw, sh, COL_PANEL);
    gfx_rect(sx, sy, sw, sh, COL_EDGE);
    gfx_text(sx + 8, sy + 5, "OOK ENVELOPE & LOGIC SLICER", COL_DIM, 1);
    if (frozen_len > 2) {
        float peak = 1.0f;
        for (unsigned i = 0; i < frozen_len; i++)
            if (frozen_env[i] > peak) peak = frozen_env[i];
        int prev_ey = sy + sh - 10, prev_by = sy + sh - 14;
        for (int px = 0; px < sw - 16; px++) {
            unsigned idx = (unsigned)px * frozen_len / (unsigned)(sw - 16);
            int ey = sy + sh - 10 - (int)(frozen_env[idx] / peak * (float)(sh - 30));
            int by = frozen_bit[idx] ? (sy + 26) : (sy + sh - 14);
            if (px > 0) {
                gfx_line(sx + 8 + px - 1, prev_ey, sx + 8 + px, ey, COL_CYAN);
                gfx_line(sx + 8 + px - 1, prev_by, sx + 8 + px, by, COL_GREEN);
            }
            prev_ey = ey;
            prev_by = by;
        }
    } else {
        gfx_text(sx + 250, sy + 62, "WAITING FOR OOK BURST...", COL_DIM, 1);
    }

    const int fx = 12, fy = 176, fw = 380, fh = 128;
    gfx_fill(fx, fy, fw, fh, COL_PANEL);
    gfx_rect(fx, fy, fw, fh, COL_EDGE);
    gfx_text(fx + 8, fy + 5, "LIVE RF SPECTRUM (200 kHz)", COL_DIM, 1);
    if (has_fft && fft_frame.header.count > 2) {
        unsigned n = fft_frame.header.count;
        int prev_y = fy + fh - 6;
        for (int px = 0; px < fw - 12; px++) {
            unsigned bi = (unsigned)px * n / (unsigned)(fw - 12);
            int py = fy + fh - 6 - (int)((fft_frame.bins[bi] + 130.0f) * (float)(fh - 24) / 95.0f);
            if (py < fy + 18) py = fy + 18;
            if (py > fy + fh - 6) py = fy + fh - 6;
            if (px > 0) gfx_line(fx + 6 + px - 1, prev_y, fx + 6 + px, py, COL_ACCENT);
            prev_y = py;
        }
    }

    const int hx = 400, hy = 176, hw = 388, hh = 128;
    gfx_fill(hx, hy, hw, hh, COL_PANEL);
    gfx_rect(hx, hy, hw, hh, COL_EDGE);
    gfx_text(hx + 8, hy + 5, "PULSE WIDTH HISTOGRAM (0-4 ms)", COL_DIM, 1);
    uint32_t hmax = 1;
    for (unsigned i = 0; i < ISM_HIST_BINS; i++) {
        if (dec.hist_high[i] > hmax) hmax = dec.hist_high[i];
        if (dec.hist_low[i] > hmax) hmax = dec.hist_low[i];
    }
    for (unsigned i = 0; i < ISM_HIST_BINS; i++) {
        int bx = hx + 12 + (int)i * 9;
        int bh = (int)(dec.hist_high[i] * (uint32_t)(hh - 28) / hmax);
        int bl = (int)(dec.hist_low[i] * (uint32_t)(hh - 28) / hmax);
        if (bh > 0) gfx_fill(bx, hy + hh - 8 - bh, 4, bh, COL_YELLOW);
        if (bl > 0) gfx_fill(bx + 4, hy + hh - 8 - bl, 4, bl, COL_ORANGE);
    }

    gfx_fill(12, 312, 776, 100, COL_PANEL);
    gfx_rect(12, 312, 776, 100, COL_EDGE);
    if (!hist_count) {
        gfx_text(22, 354, banner, COL_DIM, 1);
    } else {
        for (unsigned i = 0; i < hist_count; i++) {
            char line[112];
            format_packet(&history[i], line, sizeof(line));
            gfx_text(22, 322 + (int)i * 22, line, i == 0 ? COL_GREEN : COL_TEXT, 1);
        }
    }

    const char *thr_lbl = thresh_mode == 0 ? "F3 THR:AUTO"
                        : thresh_mode == 1 ? "F3 THR:LOW"
                        : thresh_mode == 2 ? "F3 THR:MED"
                                           : "F3 THR:HI";
    gfx_softkeys("F1 BAND", hold ? "F2 RUN" : "F2 HOLD", thr_lbl, "F4 SAVE LOG", "F5 EXIT");
    gfx_flush();
}

KC_MAIN void kc_main(void) {
    kc_screen(1);
    kc_log("[ism_analyzer] started\n");

    unsigned band_ix = 0, thresh_mode = 0;
    int32_t fine_hz = 0;
    uint32_t port = 2;
    int hold = 0, has_fft = 0;
    char banner[64] = "LISTENING (RAW IQ)";

    if (kc_store_read(&store_rbuf, "cfg.bin", 0, sizeof(ism_cfg_store)) == (int32_t)sizeof(ism_cfg_store)) {
        ism_cfg_store cfg;
        uint8_t *dst = (uint8_t *)&cfg;
        for (unsigned i = 0; i < sizeof(cfg); i++) dst[i] = store_rbuf.data[i];
        if (cfg.magic == ISM_CFG_MAGIC && cfg.band_ix < BAND_COUNT) {
            band_ix = cfg.band_ix;
            fine_hz = cfg.fine_hz;
            thresh_mode = cfg.thresh_mode % 4u;
        }
    }

    ism_init(&dec, 100000u);
    tune_ism((uint32_t)((int64_t)BANDS[band_ix].hz + fine_hz), &port);
    uint32_t last_draw = 0;

    for (;;) {
        kc_app_key key;
        while (kc_key(&key) == (int32_t)sizeof(key)) {
            if (key.code == 0x8005) {
                save_cfg(band_ix, fine_hz, thresh_mode);
                kc_rx_stop();
                kc_exit();
            } else if (key.code == 0x8001) { /* F1: Cycle ISM band */
                band_ix = (band_ix + 1u) % BAND_COUNT;
                fine_hz = 0;
                tune_ism(BANDS[band_ix].hz, &port);
                save_cfg(band_ix, fine_hz, thresh_mode);
            } else if (key.code == 0x8002) { /* F2: Hold / Run */
                hold = !hold;
            } else if (key.code == 0x8003) { /* F3: Threshold mode */
                thresh_mode = (thresh_mode + 1u) % 4u;
                dec.manual_thresh = thresh_mode == 0 ? 0.0f
                                  : thresh_mode == 1 ? 8000.0f
                                  : thresh_mode == 2 ? 25000.0f
                                                     : 80000.0f;
            } else if (key.code == 0x8004) { /* F4: Save captured frames */
                save_cfg(band_ix, fine_hz, thresh_mode);
                save_log();
                kc_strbuf sb;
                sb_init(&sb, banner, sizeof(banner));
                sb_str(&sb, "SAVED captures.log");
            } else if (key.code == 0x801f) { /* ENTER: Clear history & histogram */
                hist_count = 0;
                frozen_len = 0;
                for (unsigned i = 0; i < ISM_HIST_BINS; i++)
                    dec.hist_high[i] = dec.hist_low[i] = 0;
            } else if (key.code == 0x10000) {
                fine_hz += key.delta * 10000;
                if (fine_hz < -500000) fine_hz = -500000;
                if (fine_hz > 500000) fine_hz = 500000;
                tune_ism((uint32_t)((int64_t)BANDS[band_ix].hz + fine_hz), &port);
            }
        }

        if (!hold) {
            kc_app_walltime wt = {0};
            kc_walltime(&wt);
            int32_t iq_bytes = kc_iq_wait(&iq_frame);
            if (iq_bytes > (int32_t)sizeof(kc_app_block) && iq_frame.header.count > 0) {
                unsigned before_len = dec.scope_len;
                ism_feed_iq(&dec, iq_frame.samples, iq_frame.header.count,
                            iq_frame.header.rate, wt.unix_sec);
                if (dec.scope_len > before_len && dec.scope_len > 20) {
                    frozen_len = dec.scope_len;
                    for (unsigned i = 0; i < frozen_len; i++) {
                        frozen_env[i] = dec.scope_env[i];
                        frozen_bit[i] = dec.scope_bit[i];
                    }
                }
                if (dec.has_new_packet) {
                    dec.has_new_packet = 0;
                    if (hist_count &&
                        history[0].proto == dec.last_packet.proto &&
                        history[0].code_lo == dec.last_packet.code_lo &&
                        history[0].bits == dec.last_packet.bits) {
                        history[0] = dec.last_packet;
                    } else {
                        for (int i = LOG_ROWS - 1; i > 0; i--)
                            history[i] = history[i - 1];
                        history[0] = dec.last_packet;
                        if (hist_count < LOG_ROWS) hist_count++;
                    }
                    char line[128];
                    format_packet(&dec.last_packet, line, sizeof(line));
                    kc_log("[ism] ");
                    kc_log(line);
                    kc_log("\n");
                }
            }
            if (kc_fft(&fft_frame) > (int32_t)sizeof(kc_app_fft))
                has_fft = 1;
        }

        uint32_t now_ms = kc_now_ms();
        if (now_ms - last_draw < 120u)
            continue;
        last_draw = now_ms;

        render_ism_ui(band_ix, fine_hz, thresh_mode, hold, has_fft, banner);
    }
}
