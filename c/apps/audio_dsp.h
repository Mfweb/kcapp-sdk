/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

/* Freestanding baseband Audio FFT, Goertzel DTMF decoder, adaptive CW decoder, and tone synth. */
#ifndef KCAPP_AUDIO_DSP_H
#define KCAPP_AUDIO_DSP_H
#include "kcapp_gfx.h"
#include <stdint.h>

enum {
    AUDIO_FFT_N = 256,
    AUDIO_DTMF_HISTORY = 40,
    AUDIO_CW_HISTORY = 64
};

/* Exact generalized Goertzel single-frequency power at target_hz over N samples at rate_hz. */
static KC_NOINLINE float audio_goertzel(const float *x, unsigned n, float rate_hz, float target_hz) {
    double w = KC_TWO_PI * (double)target_hz / (double)rate_hz;
    float coeff = 2.0f * (float)kc_cos(w);
    float q0 = 0.0f, q1 = 0.0f, q2 = 0.0f;
    for (unsigned i = 0; i < n; i++) {
        q0 = coeff * q1 - q2 + x[i];
        q2 = q1;
        q1 = q0;
    }
    return q1 * q1 + q2 * q2 - q1 * q2 * coeff;
}

/* Radix-2 256-point FFT (Hann windowed) returning 128 dBFS magnitude bins. */
static KC_NOINLINE void audio_fft256(const float *samples, float out_db[AUDIO_FFT_N / 2],
                                     float *out_peak_bin, float *out_rms_db) {
    float re[AUDIO_FFT_N], im[AUDIO_FFT_N];
    float sum_sq = 0.0f;
    for (unsigned i = 0; i < AUDIO_FFT_N; i++) {
        float s = samples[i];
        sum_sq += s * s;
        float win = 0.5f * (1.0f - (float)kc_cos(KC_TWO_PI * (double)i / (double)(AUDIO_FFT_N - 1)));
        re[i] = s * win;
        im[i] = 0.0f;
    }
    float rms = kc_sqrtf(sum_sq / (float)AUDIO_FFT_N);
    if (out_rms_db)
        *out_rms_db = 20.0f * kc_log10f(rms > 1e-6f ? rms : 1e-6f);

    /* Bit-reversal permutation. */
    for (unsigned i = 1, j = 0; i < AUDIO_FFT_N; i++) {
        unsigned bit = AUDIO_FFT_N >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j) {
            float tr = re[i]; re[i] = re[j]; re[j] = tr;
            float ti = im[i]; im[i] = im[j]; im[j] = ti;
        }
    }
    for (unsigned len = 2; len <= AUDIO_FFT_N; len <<= 1) {
        double ang = -KC_TWO_PI / (double)len;
        float wlen_r = (float)kc_cos(ang);
        float wlen_i = (float)kc_sin(ang);
        for (unsigned i = 0; i < AUDIO_FFT_N; i += len) {
            float wr = 1.0f, wi = 0.0f;
            for (unsigned j = 0; j < len / 2; j++) {
                unsigned u = i + j, v = u + len / 2;
                float vr = re[v] * wr - im[v] * wi;
                float vi = re[v] * wi + im[v] * wr;
                re[v] = re[u] - vr;
                im[v] = im[u] - vi;
                re[u] += vr;
                im[u] += vi;
                float nwr = wr * wlen_r - wi * wlen_i;
                wi = wr * wlen_i + wi * wlen_r;
                wr = nwr;
            }
        }
    }
    float best = -1e9f;
    unsigned best_i = 1;
    for (unsigned i = 0; i < AUDIO_FFT_N / 2; i++) {
        float mag = kc_sqrtf(re[i] * re[i] + im[i] * im[i]) / ((float)AUDIO_FFT_N * 0.25f);
        float db = 20.0f * kc_log10f(mag > 1e-6f ? mag : 1e-6f);
        out_db[i] = db;
        if (i >= 1 && db > best) {
            best = db;
            best_i = i;
        }
    }
    if (out_peak_bin) {
        float refined = (float)best_i;
        if (best_i > 1 && best_i + 1 < AUDIO_FFT_N / 2) {
            float a = out_db[best_i - 1], b = out_db[best_i], c = out_db[best_i + 1];
            float den = a - 2.0f * b + c;
            if (den < -1e-4f || den > 1e-4f)
                refined += 0.5f * (a - c) / den;
        }
        *out_peak_bin = refined;
    }
}

/* ITU-T DTMF detector over one frame (~20-32 ms). Returns '0'..'9','A'..'D','*','#' or 0. */
static KC_NOINLINE char audio_detect_dtmf_frame(const float *x, unsigned n, float rate_hz) {
    static const float row_f[4] = {697.0f, 770.0f, 852.0f, 941.0f};
    static const float col_f[4] = {1209.0f, 1336.0f, 1477.0f, 1633.0f};
    static const char map[4][4] = {
        {'1', '2', '3', 'A'},
        {'4', '5', '6', 'B'},
        {'7', '8', '9', 'C'},
        {'*', '0', '#', 'D'}
    };
    float total_e = 0.0f;
    for (unsigned i = 0; i < n; i++)
        total_e += x[i] * x[i];
    if (total_e < 1e-4f * (float)n)
        return 0;

    float rp[4], cp[4];
    int ri = 0, ci = 0;
    float r_max = 0.0f, r_sec = 0.0f, c_max = 0.0f, c_sec = 0.0f;
    for (int i = 0; i < 4; i++) {
        rp[i] = audio_goertzel(x, n, rate_hz, row_f[i]);
        if (rp[i] > r_max) { r_sec = r_max; r_max = rp[i]; ri = i; }
        else if (rp[i] > r_sec) { r_sec = rp[i]; }
        cp[i] = audio_goertzel(x, n, rate_hz, col_f[i]);
        if (cp[i] > c_max) { c_sec = c_max; c_max = cp[i]; ci = i; }
        else if (cp[i] > c_sec) { c_sec = cp[i]; }
    }
    /* Strong spectral dominance over other DTMF bins + twist within 12 dB + harmonic check. */
    if (r_max < r_sec * 6.0f || c_max < c_sec * 6.0f)
        return 0;
    if (r_max > c_max * 16.0f || c_max > r_max * 16.0f)
        return 0;
    float norm = (r_max + c_max) / ((float)n * 0.5f * total_e);
    if (norm < 0.35f)
        return 0;
    float r2 = audio_goertzel(x, n, rate_hz, row_f[ri] * 2.0f);
    float c2 = audio_goertzel(x, n, rate_hz, col_f[ci] * 2.0f);
    if (r2 > r_max * 0.45f || c2 > c_max * 0.45f)
        return 0;
    return map[ri][ci];
}

typedef struct {
    char history[AUDIO_DTMF_HISTORY + 1];
    unsigned len;
    char candidate;
    unsigned streak;
    char latched;
    unsigned silence_frames;
} audio_dtmf_state;

static KC_NOINLINE void audio_dtmf_step(audio_dtmf_state *s, const float *x, unsigned n, float rate_hz) {
    char d = audio_detect_dtmf_frame(x, n, rate_hz);
    if (!d) {
        s->candidate = 0;
        s->streak = 0;
        if (++s->silence_frames >= 2)
            s->latched = 0;
        return;
    }
    s->silence_frames = 0;
    if (d == s->candidate)
        s->streak++;
    else {
        s->candidate = d;
        s->streak = 1;
    }
    if (s->streak >= 2 && d != s->latched) {
        s->latched = d;
        if (s->len >= AUDIO_DTMF_HISTORY) {
            for (unsigned i = 1; i < AUDIO_DTMF_HISTORY; i++)
                s->history[i - 1] = s->history[i];
            s->len = AUDIO_DTMF_HISTORY - 1;
        }
        s->history[s->len++] = d;
        s->history[s->len] = 0;
    }
}

/* Adaptive CW / Morse decoder. */
typedef struct {
    float pitch_hz;
    float dot_ms;
    float noise_p;
    float sig_p;
    uint8_t key_down;
    float state_ms;
    char sym[8];
    unsigned sym_len;
    char text[AUDIO_CW_HISTORY + 1];
    unsigned text_len;
    uint8_t word_spaced;
} audio_cw_state;

static KC_NOINLINE void audio_cw_init(audio_cw_state *s, float pitch_hz) {
    uint8_t *p = (uint8_t *)s;
    for (size_t i = 0; i < sizeof(*s); i++)
        p[i] = 0;
    s->pitch_hz = pitch_hz > 200.0f ? pitch_hz : 700.0f;
    s->dot_ms = 60.0f; /* ~20 WPM default */
    s->noise_p = 1e-4f;
    s->word_spaced = 1;
}

static KC_NOINLINE char audio_morse_lookup(const char *code) {
    static const struct { const char *m; char c; } table[] = {
        {".-",'A'},{"-...",'B'},{"-.-.",'C'},{"-..",'D'},{".",'E'},{"..-.",'F'},
        {"--.",'G'},{"....",'H'},{"..",'I'},{".---",'J'},{"-.-",'K'},{".-..",'L'},
        {"--",'M'},{"-.",'N'},{"---",'O'},{".--.",'P'},{"--.-",'Q'},{".-.",'R'},
        {"...",'S'},{"-",'T'},{"..-",'U'},{"...-",'V'},{".--",'W'},{"-..-",'X'},
        {"-.--",'Y'},{"--..",'Z'},{"-----",'0'},{".----",'1'},{"..---",'2'},
        {"...--",'3'},{"....-",'4'},{".....",'5'},{"-....",'6'},{"--...",'7'},
        {"---..",'8'},{"----.",'9'},{"-..-.",'/'},{"..--..",'?'},{".-.-.-",'.'},
        {"--..--",','},{"-...-",'='}
    };
    for (unsigned i = 0; i < sizeof(table) / sizeof(*table); i++) {
        const char *a = code, *b = table[i].m;
        while (*a && *b && *a == *b) { a++; b++; }
        if (!*a && !*b)
            return table[i].c;
    }
    return '?';
}

static KC_NOINLINE void audio_cw_emit(audio_cw_state *s, char c) {
    if (s->text_len >= AUDIO_CW_HISTORY) {
        for (unsigned i = 1; i < AUDIO_CW_HISTORY; i++)
            s->text[i - 1] = s->text[i];
        s->text_len = AUDIO_CW_HISTORY - 1;
    }
    s->text[s->text_len++] = c;
    s->text[s->text_len] = 0;
}

static KC_NOINLINE void audio_cw_step(audio_cw_state *s, const float *x, unsigned n, float rate_hz) {
    float pwr = audio_goertzel(x, n, rate_hz, s->pitch_hz) / ((float)n * (float)n);
    float block_ms = 1000.0f * (float)n / rate_hz;

    if (pwr > s->sig_p)
        s->sig_p = pwr;
    else
        s->sig_p *= 0.992f;
    if (pwr < s->noise_p)
        s->noise_p += (pwr - s->noise_p) * 0.1f;
    else
        s->noise_p += (pwr - s->noise_p) * 0.005f;

    float thr = s->noise_p + (s->sig_p - s->noise_p) * 0.30f;
    if (thr < 0.002f)
        thr = 0.002f;
    uint8_t down = s->key_down ? (pwr > thr * 0.7f) : (pwr > thr * 1.2f);

    if (down == s->key_down) {
        s->state_ms += block_ms;
        if (!down) {
            if (s->sym_len && s->state_ms >= s->dot_ms * 2.1f) {
                s->sym[s->sym_len] = 0;
                audio_cw_emit(s, audio_morse_lookup(s->sym));
                s->sym_len = 0;
                s->word_spaced = 0;
            }
            if (!s->word_spaced && s->state_ms >= s->dot_ms * 5.8f) {
                audio_cw_emit(s, ' ');
                s->word_spaced = 1;
            }
        }
    } else {
        if (s->key_down && s->state_ms >= 18.0f && s->state_ms <= 600.0f) {
            int dash = s->state_ms >= s->dot_ms * 1.95f;
            float est_dot = dash ? s->state_ms / 3.0f : s->state_ms;
            if (est_dot >= 30.0f && est_dot <= 160.0f)
                s->dot_ms = s->dot_ms * 0.85f + est_dot * 0.15f;
            if (s->sym_len < 7)
                s->sym[s->sym_len++] = dash ? '-' : '.';
        }
        s->key_down = down;
        s->state_ms = block_ms;
    }
}
#endif
