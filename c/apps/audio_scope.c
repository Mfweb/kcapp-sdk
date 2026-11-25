/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

/* KCApp: Baseband Audio / CW / DTMF Oscilloscope & Test Generator
 * Showcases: KC_AUDIO, KC_SOUND_OPEN (Board Mic / Hand Mic / Speaker), KC_MIC_READ,
 *            KC_SPEAKER_WRITE, KC_SOUND_DRAIN, KC_WALLTIME, KC_STORE_*, RGB565 UI, USB3 KC_CONSOLE.
 */
#include "audio_dsp.h"

enum { SRC_RX = 0, SRC_BOARD_MIC = 1, SRC_HAND_MIC = 2 };

static kc_audio_frame rx_pcm;
static float mic_buf[1024];
static float ring_pcm[1024];
static unsigned ring_fill;
static float fft_db[AUDIO_FFT_N / 2];
static audio_dtmf_state dtmf;
static audio_cw_state cw;
static kc_store_write_packet store_wpkt;

static KC_NOINLINE void copy_name(char dst[KC_STORE_NAME_MAX], const char *src) {
    for (unsigned i = 0; i < KC_STORE_NAME_MAX; i++) dst[i] = 0;
    for (unsigned i = 0; src[i] && i + 1 < KC_STORE_NAME_MAX; i++) dst[i] = src[i];
}

static KC_NOINLINE void stop_source(unsigned src) {
    if (src == SRC_RX)
        kc_rx_stop();
    else
        kc_sound_close();
}

static KC_NOINLINE int start_source(unsigned src, uint32_t rx_hz, uint32_t *port) {
    if (src == SRC_RX) {
        kc_app_rx rx = {.center = rx_hz, .span = 100000u, .port = *port,
                        .demod = 1, .lowpass = 8000u, .bandwidth = 12500u};
        int e = kc_rx_config(&rx);
        if (e != 0 && *port == 2) {
            rx.port = 1;
            e = kc_rx_config(&rx);
            if (!e) *port = 1;
        }
        return e;
    }
    return kc_sound_open(src == SRC_BOARD_MIC ? KC_SOUND_BOARD_MIC : KC_SOUND_HAND_MIC);
}

static KC_NOINLINE void play_samples(const float *buf, unsigned count) {
    unsigned off = 0;
    while (off < count) {
        unsigned n = count - off;
        if (n > 1000u) n = 1000u;
        int32_t r = kc_speaker_write(buf + off, n);
        if (r == 0)
            off += n;
        else if (r != -11)
            break;
    }
}

static KC_NOINLINE void play_tone_pair(float f1, float f2, unsigned ms) {
    static float block[1000];
    unsigned total = (KC_SOUND_RATE * ms) / 1000u;
    double p1 = 0.0, p2 = 0.0;
    double dp1 = KC_TWO_PI * (double)f1 / (double)KC_SOUND_RATE;
    double dp2 = KC_TWO_PI * (double)f2 / (double)KC_SOUND_RATE;
    unsigned done = 0;
    while (done < total) {
        unsigned n = total - done;
        if (n > 1000u) n = 1000u;
        for (unsigned i = 0; i < n; i++) {
            unsigned idx = done + i;
            float env = 1.0f;
            if (idx < 160u) env = (float)idx / 160.0f;
            else if (total - idx < 160u) env = (float)(total - idx) / 160.0f;
            float v = f2 > 0.0f
                          ? 0.28f * (float)(kc_sin(p1) + kc_sin(p2))
                          : 0.45f * (float)kc_sin(p1);
            block[i] = v * env;
            p1 += dp1;
            p2 += dp2;
        }
        play_samples(block, n);
        done += n;
    }
}

static KC_NOINLINE void play_silence(unsigned ms) {
    static float zeros[1000];
    unsigned total = (KC_SOUND_RATE * ms) / 1000u;
    unsigned done = 0;
    while (done < total) {
        unsigned n = total - done;
        if (n > 1000u) n = 1000u;
        play_samples(zeros, n);
        done += n;
    }
}

static KC_NOINLINE void play_dtmf_test(unsigned cur_src, uint32_t rx_hz, uint32_t *port) {
    stop_source(cur_src);
    if (kc_sound_open(KC_SOUND_SPEAKER) == 0) {
        static const float seq[5][2] = {
            {697.0f, 1209.0f}, /* 1 */
            {697.0f, 1336.0f}, /* 2 */
            {697.0f, 1477.0f}, /* 3 */
            {770.0f, 1209.0f}, /* 4 */
            {941.0f, 1477.0f}  /* # */
        };
        kc_log("[audio_scope] playing DTMF test 1234#\n");
        for (unsigned i = 0; i < 5; i++) {
            play_tone_pair(seq[i][0], seq[i][1], 90);
            play_silence(60);
        }
        while (kc_sound_drain() == -11) {}
        kc_sound_close();
    }
    start_source(cur_src, rx_hz, port);
}

static KC_NOINLINE void play_cw_beacon(unsigned cur_src, uint32_t rx_hz, uint32_t *port, float pitch_hz) {
    stop_source(cur_src);
    if (kc_sound_open(KC_SOUND_SPEAKER) == 0) {
        static const char *const seq[] = {
            "-.-.", "--.-", " ", "-..", ".", " ", "-.-", "-.-.", "----.", "-----", "---.."
        };
        kc_log("[audio_scope] playing CW beacon CQ DE KC908\n");
        unsigned dot = 65; /* ~18.5 WPM */
        for (unsigned i = 0; i < sizeof(seq) / sizeof(*seq); i++) {
            const char *m = seq[i];
            if (m[0] == ' ') {
                play_silence(dot * 4);
                continue;
            }
            for (; *m; m++) {
                play_tone_pair(pitch_hz, 0.0f, *m == '-' ? dot * 3 : dot);
                play_silence(dot);
            }
            play_silence(dot * 2);
        }
        while (kc_sound_drain() == -11) {}
        kc_sound_close();
    }
    start_source(cur_src, rx_hz, port);
}

static KC_NOINLINE void save_decode_log(void) {
    kc_app_walltime wt = {0};
    kc_walltime(&wt);
    char text[256];
    kc_strbuf s;
    sb_init(&s, text, sizeof(text));
    sb_i64(&s, wt.unix_sec);
    sb_str(&s, ",DTMF=");
    sb_str(&s, dtmf.len ? dtmf.history : "-");
    sb_str(&s, ",CW=");
    sb_str(&s, cw.text_len ? cw.text : "-");
    sb_ch(&s, '\n');
    copy_name(store_wpkt.header.name, "decode.log");
    store_wpkt.header.offset = 0;
    store_wpkt.header.size = s.len;
    store_wpkt.header.flags = KC_STORE_WRITE_APPEND;
    store_wpkt.header.reserved = 0;
    for (unsigned i = 0; i < s.len; i++) store_wpkt.data[i] = (uint8_t)text[i];
    kc_store_write(&store_wpkt);
    kc_log("[audio_scope] saved decode.log\n");
}

static KC_NOINLINE void render_audio_ui(unsigned src, float sample_rate, float rms_db,
                                        float peak_hz, const char *status) {
    gfx_clear(COL_BG);
    gfx_fill(0, 0, KC_WIDTH, 28, COL_PANEL);
    gfx_fill(0, 28, KC_WIDTH, 1, COL_EDGE);
    gfx_text(10, 7, "AUDIO / CW / DTMF SCOPE", COL_GREEN, 2);

    char hdr[96];
    kc_strbuf sb;
    sb_init(&sb, hdr, sizeof(hdr));
    sb_str(&sb, status);
    sb_str(&sb, "  RMS:");
    sb_fixed(&sb, rms_db, 1);
    sb_str(&sb, "dB  PK:");
    sb_fixed(&sb, peak_hz, 0);
    sb_str(&sb, "Hz");
    gfx_text(410, 10, hdr, COL_CYAN, 1);

    const int ox = 12, oy = 36, ow = 776, oh = 132;
    gfx_fill(ox, oy, ow, oh, COL_PANEL);
    gfx_rect(ox, oy, ow, oh, COL_EDGE);
    gfx_line(ox + 1, oy + oh / 2, ox + ow - 2, oy + oh / 2, COL_GRID);
    gfx_text(ox + 8, oy + 5, "TIME-DOMAIN WAVEFORM (RISING-EDGE TRIGGER)", COL_DIM, 1);
    unsigned trig = 0;
    for (unsigned i = 1; i < 256u; i++) {
        if (ring_pcm[i - 1] <= 0.0f && ring_pcm[i] > 0.01f) {
            trig = i;
            break;
        }
    }
    int prev_y = oy + oh / 2;
    for (int px = 0; px < ow - 16; px++) {
        unsigned idx = trig + (unsigned)px * 256u / (unsigned)(ow - 16);
        if (idx >= 512u) idx = 511u;
        int py = oy + oh / 2 - (int)(ring_pcm[idx] * (float)(oh / 2 - 10));
        if (py < oy + 16) py = oy + 16;
        if (py > oy + oh - 4) py = oy + oh - 4;
        if (px > 0) gfx_line(ox + 8 + px - 1, prev_y, ox + 8 + px, py, COL_GREEN);
        prev_y = py;
    }

    const int fx = 12, fy = 176, fw = 776, fh = 128;
    gfx_fill(fx, fy, fw, fh, COL_PANEL);
    gfx_rect(fx, fy, fw, fh, COL_EDGE);
    gfx_text(fx + 8, fy + 5, "AUDIO SPECTRUM (0 - 8 kHz)   [YELLOW=CW PITCH]", COL_DIM, 1);
    int cw_x = fx + 8 + (int)(cw.pitch_hz / (sample_rate * 0.25f) * (float)(fw - 16));
    if (cw_x > fx + 8 && cw_x < fx + fw - 8)
        gfx_line(cw_x, fy + 16, cw_x, fy + fh - 4, COL_YELLOW);
    int prev_sy = fy + fh - 6;
    for (int px = 0; px < fw - 16; px++) {
        unsigned bi = (unsigned)px * (AUDIO_FFT_N / 2u) / (unsigned)(fw - 16);
        int py = fy + fh - 6 - (int)((fft_db[bi] + 95.0f) * (float)(fh - 24) / 95.0f);
        if (py < fy + 18) py = fy + 18;
        if (py > fy + fh - 6) py = fy + fh - 6;
        if (px > 0) gfx_line(fx + 8 + px - 1, prev_sy, fx + 8 + px, py, COL_CYAN);
        prev_sy = py;
    }

    gfx_fill(12, 312, 776, 100, COL_PANEL);
    gfx_rect(12, 312, 776, 100, COL_EDGE);
    char line1[96], line2[96];
    sb_init(&sb, line1, sizeof(line1));
    sb_str(&sb, "DTMF: ");
    sb_str(&sb, dtmf.len ? dtmf.history : "(listening 697-1633 Hz)");
    gfx_text(22, 330, line1, COL_YELLOW, 2);

    sb_init(&sb, line2, sizeof(line2));
    sb_str(&sb, "CW ");
    sb_u64(&sb, (uint64_t)(1200.0f / (cw.dot_ms > 10.0f ? cw.dot_ms : 60.0f)), 1, '0');
    sb_str(&sb, "WPM @");
    sb_u64(&sb, (uint64_t)cw.pitch_hz, 1, '0');
    sb_str(&sb, "Hz: ");
    sb_str(&sb, cw.text_len ? cw.text : "(listening)");
    gfx_text(22, 368, line2, COL_TEXT, 2);

    gfx_softkeys(src == SRC_RX ? "F1 SRC:RX" : src == SRC_BOARD_MIC ? "F1 SRC:MIC" : "F1 SRC:HND",
                 "F2 TX DTMF", "F3 TX CW", "F4 SAVE LOG", "F5 EXIT");
    gfx_flush();
}

KC_MAIN void kc_main(void) {
    kc_screen(1);
    kc_log("[audio_scope] started\n");
    audio_cw_init(&cw, 700.0f);

    unsigned src = SRC_BOARD_MIC;
    uint32_t rx_hz = 145000000u, port = 2;
    int knob_rx = 0;
    float sample_rate = (float)KC_SOUND_RATE;
    float rms_db = -90.0f, peak_hz = 0.0f;
    char status[48] = "BOARD MIC 32 kHz";

    if (start_source(src, rx_hz, &port) != 0) {
        src = SRC_RX;
        start_source(src, rx_hz, &port);
    }

    uint32_t last_draw = 0;
    unsigned prev_dtmf_len = 0, prev_cw_len = 0;

    for (;;) {
        kc_app_key key;
        while (kc_key(&key) == (int32_t)sizeof(key)) {
            if (key.code == 0x8005) {
                stop_source(src);
                kc_exit();
            } else if (key.code == 0x8001) { /* F1: Cycle audio source */
                stop_source(src);
                src = (src + 1u) % 3u;
                start_source(src, rx_hz, &port);
                kc_strbuf sb;
                sb_init(&sb, status, sizeof(status));
                sb_str(&sb, src == SRC_RX ? "RX FM AUDIO" : src == SRC_BOARD_MIC ? "BOARD MIC" : "HAND MIC");
            } else if (key.code == 0x8002) { /* F2: Play DTMF Test */
                play_dtmf_test(src, rx_hz, &port);
            } else if (key.code == 0x8003) { /* F3: Play CW Beacon */
                play_cw_beacon(src, rx_hz, &port, cw.pitch_hz);
            } else if (key.code == 0x8004) { /* F4: Save decoded log */
                save_decode_log();
                kc_strbuf sb;
                sb_init(&sb, status, sizeof(status));
                sb_str(&sb, "SAVED decode.log");
            } else if (key.code == 0x801f) { /* ENTER: Toggle knob target (CW pitch vs RX freq) */
                knob_rx = !knob_rx;
            } else if (key.code == 0x10000) {
                if (knob_rx && src == SRC_RX) {
                    rx_hz = (uint32_t)((int64_t)rx_hz + (int64_t)key.delta * 12500);
                    start_source(src, rx_hz, &port);
                } else {
                    cw.pitch_hz += (float)key.delta * 25.0f;
                    if (cw.pitch_hz < 400.0f) cw.pitch_hz = 400.0f;
                    if (cw.pitch_hz > 1400.0f) cw.pitch_hz = 1400.0f;
                }
            }
        }

        const float *in = 0;
        unsigned got = 0;
        if (src == SRC_RX) {
            int32_t n = kc_audio(&rx_pcm);
            if (n > (int32_t)sizeof(kc_app_block) && rx_pcm.header.count > 0) {
                in = rx_pcm.samples;
                got = rx_pcm.header.count;
                if (rx_pcm.header.rate)
                    sample_rate = (float)rx_pcm.header.rate;
            }
        } else {
            int32_t n = kc_mic_read(mic_buf, 512);
            if (n > 0) {
                in = mic_buf;
                got = (unsigned)n / 4u;
                sample_rate = (float)KC_SOUND_RATE;
            }
        }

        if (got > 0 && in) {
            for (unsigned i = 0; i < got; i++) {
                ring_pcm[ring_fill++] = in[i];
                if (ring_fill >= 512u) {
                    /* Decimate 2x (to 16 kHz) for 256-pt FFT (0..8 kHz) & Goertzel blocks. */
                    float dec2[256];
                    for (unsigned k = 0; k < 256u; k++)
                        dec2[k] = 0.5f * (ring_pcm[k * 2] + ring_pcm[k * 2 + 1]);
                    float rate2 = sample_rate * 0.5f;
                    float peak_bin = 0.0f;
                    audio_fft256(dec2, fft_db, &peak_bin, &rms_db);
                    peak_hz = peak_bin * rate2 / (float)AUDIO_FFT_N;
                    audio_dtmf_step(&dtmf, dec2, 256u, rate2);
                    audio_cw_step(&cw, dec2, 128u, rate2);
                    audio_cw_step(&cw, dec2 + 128, 128u, rate2);
                    ring_fill = 0;
                }
            }
            if (dtmf.len != prev_dtmf_len) {
                prev_dtmf_len = dtmf.len;
                kc_log("[dtmf] ");
                kc_log(dtmf.history);
                kc_log("\n");
            }
            if (cw.text_len != prev_cw_len) {
                prev_cw_len = cw.text_len;
                kc_log("[cw] ");
                kc_log(cw.text);
                kc_log("\n");
            }
        }

        uint32_t now_ms = kc_now_ms();
        if (now_ms - last_draw < 80u)
            continue;
        last_draw = now_ms;

        render_audio_ui(src, sample_rate, rms_db, peak_hz, status);
    }
}
