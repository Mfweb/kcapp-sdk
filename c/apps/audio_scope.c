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
enum {
    BLOCK = 2 * AUDIO_FFT_N,
    PLOT_X = 20, PLOT_W = 760,
    WAVE_MID = 102, SPEC_BASE = 298,
    PIXELS_PER_PACKET = (KC_PACKET_MAX - sizeof(kc_app_rect)) / sizeof(uint16_t),
    BLOCKS_PER_FRAME = 2
};

static kc_audio_frame rx_pcm;
static float mic_buf[KC_SOUND_MAX_FRAMES];
static float pcm[2][BLOCK], dec2[AUDIO_FFT_N];
static unsigned writing, filled;
static int16_t wave_y[PLOT_W], spec_y[PLOT_W], next_y[PLOT_W];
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

/* Each KC_PIXELS call waits for the UI. Keep the background on screen and
 * pack changed trace segments into as few bounded rectangles as possible. */
static void flush_rect(int x, int y, int w, int h) {
    kc_pkt.rect = (kc_app_rect){x, y, w, h};
    for (int j = 0; j < h; j++) {
        const uint16_t *row = kc_fb + (y + j) * KC_WIDTH + x;
        for (int i = 0; i < w; i++)
            kc_pkt.data[j * w + i] = row[i];
    }
    kc_pixels(&kc_pkt);
}

static void draw_keys(unsigned src) {
    gfx_softkeys(src == SRC_RX ? "F1 SRC:RX" : src == SRC_BOARD_MIC ? "F1 SRC:MIC" : "F1 SRC:HND",
                 "F2 TX DTMF", "F3 TX CW", "F4 SAVE LOG", "F5 EXIT");
}

static void draw_background(unsigned src) {
    gfx_clear(COL_BG);
    gfx_fill(0, 0, KC_WIDTH, 28, COL_PANEL);
    gfx_fill(0, 28, KC_WIDTH, 1, COL_EDGE);
    gfx_text(10, 7, "AUDIO / CW / DTMF SCOPE", COL_GREEN, 2);
    gfx_fill(12, 36, 776, 132, COL_PANEL);
    gfx_rect(12, 36, 776, 132, COL_EDGE);
    gfx_line(13, WAVE_MID, 786, WAVE_MID, COL_GRID);
    gfx_text(20, 41, "TIME-DOMAIN WAVEFORM (RISING-EDGE TRIGGER)", COL_DIM, 1);
    gfx_fill(12, 176, 776, 128, COL_PANEL);
    gfx_rect(12, 176, 776, 128, COL_EDGE);
    gfx_text(20, 181, "AUDIO SPECTRUM (0 - 8 kHz)   [YELLOW=CW PITCH]", COL_DIM, 1);
    gfx_fill(12, 312, 776, 100, COL_PANEL);
    gfx_rect(12, 312, 776, 100, COL_EDGE);
    for (int x = 0; x < PLOT_W; x++) {
        wave_y[x] = WAVE_MID;
        spec_y[x] = SPEC_BASE;
        gfx_px(PLOT_X + x, WAVE_MID, COL_GREEN);
        gfx_px(PLOT_X + x, SPEC_BASE, COL_CYAN);
    }
    draw_keys(src);
    gfx_flush();
}

/* A changed vertex affects both adjacent line segments, including their
 * previous extents. Split at a shared vertex so no column is left stale. */
static KC_NOINLINE void draw_trace(int16_t *last, uint16_t color) {
    int left = -1, right = 0, top = 0, bottom = 0;
    for (int x = 1; x < PLOT_W; x++) {
        int a = last[x - 1], b = last[x], c = next_y[x - 1], d = next_y[x];
        gfx_line(PLOT_X + x - 1, c, PLOT_X + x, d, color);
        last[x - 1] = c;
        if (a == c && b == d)
            continue;
        int lo = a < b ? a : b, hi = a > b ? a : b;
        if (c < lo) lo = c;
        if (d < lo) lo = d;
        if (c > hi) hi = c;
        if (d > hi) hi = d;
        int y0 = lo < top ? lo : top, y1 = hi > bottom ? hi : bottom;
        if (left >= 0 && (x - left + 1) * (y1 - y0 + 1) > PIXELS_PER_PACKET) {
            flush_rect(PLOT_X + left, top, right - left + 1, bottom - top + 1);
            left = -1;
        }
        top = left < 0 ? lo : y0;
        bottom = left < 0 ? hi : y1;
        if (left < 0) left = x - 1;
        right = x;
    }
    last[PLOT_W - 1] = next_y[PLOT_W - 1];
    if (left >= 0)
        flush_rect(PLOT_X + left, top, right - left + 1, bottom - top + 1);
}

static void draw_wave(const float *samples) {
    unsigned trig = 0;
    for (unsigned i = 1; i < AUDIO_FFT_N; i++) {
        if (samples[i - 1] <= 0.0f && samples[i] > 0.0f) {
            trig = i;
            break;
        }
    }
    gfx_fill(PLOT_X, 52, PLOT_W, 113, COL_PANEL);
    gfx_fill(PLOT_X, WAVE_MID, PLOT_W, 1, COL_GRID);
    for (unsigned x = 0; x < PLOT_W; x++) {
        unsigned idx = trig + x * AUDIO_FFT_N / PLOT_W;
        int y = WAVE_MID - (int)(samples[idx] * 56.0f);
        next_y[x] = y < 52 ? 52 : y > 164 ? 164 : y;
    }
    draw_trace(wave_y, COL_GREEN);
}

static void draw_spectrum(float rate) {
    static int old_marker = -1;
    gfx_fill(PLOT_X, 192, PLOT_W, 109, COL_PANEL);
    int marker = (int)(cw.pitch_hz * PLOT_W / (rate * 0.25f));
    if (marker < 0 || marker >= PLOT_W) marker = -1;
    if (marker >= 0)
        gfx_fill(PLOT_X + marker, 192, 1, 109, COL_YELLOW);
    for (unsigned x = 0; x < PLOT_W; x++) {
        unsigned bin = x * (AUDIO_FFT_N / 2) / PLOT_W;
        int y = SPEC_BASE - (int)((fft_db[bin] + 95.0f) * 104.0f / 95.0f);
        next_y[x] = y < 194 ? 194 : y > SPEC_BASE ? SPEC_BASE : y;
    }
    draw_trace(spec_y, COL_CYAN);
    if (marker != old_marker) {
        if (old_marker >= 0) flush_rect(PLOT_X + old_marker, 192, 1, 109);
        if (marker >= 0) flush_rect(PLOT_X + marker, 192, 1, 109);
        old_marker = marker;
    }
}

static void update_text(int x, int y, const char *text, char *last, uint16_t color, int scale) {
    unsigned i = 0;
    while (text[i] && text[i] == last[i]) i++;
    if (text[i] == last[i]) return;
    while (text[i]) {
        last[i] = text[i];
        i++;
    }
    last[i] = 0;
    int w = KC_WIDTH - x - 20, h = 7 * scale;
    gfx_fill(x, y, w, h, COL_PANEL);
    gfx_text(x, y, text, color, scale);
    flush_rect(x, y, w, h);
}

static void draw_readings(const char *status, float rms_db, float peak_hz) {
    static char header[64], digits[64], morse[64];
    char text[64];
    kc_strbuf sb;
    sb_init(&sb, text, sizeof(text));
    sb_str(&sb, status);
    sb_str(&sb, "  RMS:");
    sb_fixed(&sb, rms_db, 1);
    sb_str(&sb, "dB  PK:");
    sb_fixed(&sb, peak_hz, 0);
    sb_str(&sb, "Hz");
    update_text(410, 10, text, header, COL_CYAN, 1);

    sb_init(&sb, text, sizeof(text));
    sb_str(&sb, "DTMF: ");
    sb_str(&sb, dtmf.len ? dtmf.history : "(listening 697-1633 Hz)");
    update_text(22, 330, text, digits, COL_YELLOW, 2);

    sb_init(&sb, text, sizeof(text));
    sb_str(&sb, "CW ");
    sb_u64(&sb, (uint64_t)(1200.0f / (cw.dot_ms > 10.0f ? cw.dot_ms : 60.0f)), 1, '0');
    sb_str(&sb, "WPM @");
    sb_u64(&sb, (uint64_t)cw.pitch_hz, 1, '0');
    sb_str(&sb, "Hz: ");
    unsigned room = sizeof(text) - 1 - sb.len;
    unsigned skip = cw.text_len > room ? cw.text_len - room : 0;
    sb_str(&sb, cw.text_len ? cw.text + skip : "(listening)");
    update_text(22, 368, text, morse, COL_TEXT, 2);
}

/* Keep decoding every block. The display uses the most recent complete
 * block even when the next read ends partway through a new one. */
static unsigned consume(const float *in, unsigned count, float rate) {
    unsigned blocks = 0;
    for (unsigned i = 0; i < count; i++) {
        pcm[writing][filled++] = in[i];
        if (filled < BLOCK) continue;
        const float *block = pcm[writing];
        for (unsigned k = 0; k < AUDIO_FFT_N; k++)
            dec2[k] = 0.5f * (block[2 * k] + block[2 * k + 1]);
        audio_dtmf_step(&dtmf, dec2, AUDIO_FFT_N, rate * 0.5f);
        audio_cw_step(&cw, dec2, AUDIO_FFT_N / 2, rate * 0.5f);
        audio_cw_step(&cw, dec2 + AUDIO_FFT_N / 2, AUDIO_FFT_N / 2, rate * 0.5f);
        filled = 0;
        writing ^= 1u;
        blocks++;
    }
    return blocks;
}

static unsigned read_audio(unsigned src, float *rate) {
    if (src == SRC_RX) {
        int32_t n = kc_audio(&rx_pcm);
        if (n <= (int32_t)sizeof(kc_app_block)) return 0;
        if (rx_pcm.header.rate) *rate = (float)rx_pcm.header.rate;
        return consume(rx_pcm.samples, rx_pcm.header.count, *rate);
    }
    *rate = (float)KC_SOUND_RATE;
    unsigned blocks = 0;
    /* Up to one 8192-sample service queue per pass, then poll keys again. */
    for (unsigned i = 0; i < 5; i++) {
        int32_t bytes = kc_mic_read(mic_buf, KC_SOUND_MAX_FRAMES);
        if (bytes <= 0) break;
        unsigned n = (unsigned)bytes / sizeof(float);
        blocks += consume(mic_buf, n, *rate);
        if (n < KC_SOUND_MAX_FRAMES) break;
    }
    return blocks;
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
    const char *status = "BOARD MIC 32 kHz";
    unsigned pending = 0;
    int redraw = 1;
    draw_background(src);

    if (start_source(src, rx_hz, &port) != 0) {
        src = SRC_RX;
        status = start_source(src, rx_hz, &port) == 0 ? "RX FM AUDIO" : "INPUT ERROR";
        draw_keys(src);
        flush_rect(0, KC_HEIGHT - 33, 159, 33);
    }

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
                status = src == SRC_RX ? "RX FM AUDIO" :
                         src == SRC_BOARD_MIC ? "BOARD MIC 32 kHz" : "HAND MIC 32 kHz";
                if (start_source(src, rx_hz, &port) != 0) status = "INPUT ERROR";
                filled = pending = 0;
                rms_db = -120.0f;
                peak_hz = 0.0f;
                redraw = 1;
                draw_keys(src);
                flush_rect(0, KC_HEIGHT - 33, 159, 33);
            } else if (key.code == 0x8002) { /* F2: Play DTMF Test */
                play_dtmf_test(src, rx_hz, &port);
                filled = pending = 0;
            } else if (key.code == 0x8003) { /* F3: Play CW Beacon */
                play_cw_beacon(src, rx_hz, &port, cw.pitch_hz);
                filled = pending = 0;
            } else if (key.code == 0x8004) { /* F4: Save decoded log */
                save_decode_log();
                status = "SAVED decode.log";
                redraw = 1;
            } else if (key.code == 0x801f) { /* ENTER: Toggle knob target (CW pitch vs RX freq) */
                knob_rx = !knob_rx;
            } else if (key.code == 0x10000) {
                if (knob_rx && src == SRC_RX) {
                    rx_hz = (uint32_t)((int64_t)rx_hz + (int64_t)key.delta * 12500);
                    start_source(src, rx_hz, &port);
                    filled = pending = 0;
                } else {
                    cw.pitch_hz += (float)key.delta * 25.0f;
                    if (cw.pitch_hz < 400.0f) cw.pitch_hz = 400.0f;
                    if (cw.pitch_hz > 1400.0f) cw.pitch_hz = 1400.0f;
                }
            }
        }

        unsigned complete = read_audio(src, &sample_rate);
        if (complete) {
            pending += complete;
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

        /* Clock repaint from the audio stream, without a synchronous KC_MILLIS
         * request for every read. Never replay old frames after a slow paint. */
        if (!redraw && pending < BLOCKS_PER_FRAME) continue;
        if (pending) {
            float peak_bin;
            audio_fft256(dec2, fft_db, &peak_bin, &rms_db);
            peak_hz = peak_bin * sample_rate / (2.0f * AUDIO_FFT_N);
            draw_wave(pcm[writing ^ 1u]);
            draw_spectrum(sample_rate);
            pending = 0;
        }
        draw_readings(status, rms_db, peak_hz);
        redraw = 0;
    }
}
