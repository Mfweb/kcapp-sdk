/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

/* Freestanding analog FM voice DSP for ham channels: raw IQ -> 32 kHz audio demodulator with
 * noise squelch and CTCSS detection, and 32 kHz mic audio -> baseband IQ modulator with CTCSS
 * and 1750 Hz tone burst. */
#ifndef KCAPP_NFM_DSP_H
#define KCAPP_NFM_DSP_H
#include "kcapp_gfx.h"
#include <stdint.h>

enum {
    NFM_AUDIO_RATE = 32000,
    NFM_SIN_BITS = 10,
    NFM_BOX_MAX = 64,
    NFM_IF_RATE = 64000,    /* the channel is decimated to at least this rate before filtering */
    NFM_CTCSS_COUNT = 50,
    NFM_CTCSS_RATE = 2000,  /* decimated rate for tone detection */
    NFM_CTCSS_BLOCK = 2000  /* 1 s Goertzel window, 1 Hz resolution */
};

/* Standard 50 CTCSS tones in tenths of a hertz. */
static const uint16_t NFM_CTCSS[NFM_CTCSS_COUNT] = {
    670, 693, 719, 744, 770, 797, 825, 854, 885, 915, 948, 974, 1000, 1035, 1072, 1109, 1148,
    1188, 1230, 1273, 1318, 1365, 1413, 1462, 1500, 1567, 1598, 1622, 1655, 1679, 1713, 1738,
    1773, 1799, 1835, 1862, 1899, 1928, 1966, 1995, 2035, 2065, 2107, 2181, 2257, 2291, 2336,
    2418, 2503, 2541};

static int16_t nfm_sin_tab[1u << NFM_SIN_BITS];
static float nfm_ctcss_coef[NFM_CTCSS_COUNT];
static int nfm_tables_ready;

static KC_NOINLINE void nfm_tables_init(void) {
    if (nfm_tables_ready)
        return;
    for (unsigned i = 0; i < (1u << NFM_SIN_BITS); i++)
        nfm_sin_tab[i] = (int16_t)(32767.0 * kc_sin(KC_TWO_PI * (double)i / (double)(1u << NFM_SIN_BITS)));
    for (unsigned t = 0; t < NFM_CTCSS_COUNT; t++)
        nfm_ctcss_coef[t] = (float)(2.0 * kc_cos(KC_TWO_PI * NFM_CTCSS[t] / 10.0 / NFM_CTCSS_RATE));
    nfm_tables_ready = 1;
}
static inline uint32_t nfm_phase_inc(double hz, double rate) {
    if (!(rate > 0.0) || !(hz == hz))
        return 0u;
    double turns = hz / rate;
    turns -= kc_floor(turns);
    if (!(turns >= 0.0) || turns >= 1.0)
        turns = 0.0;
    double scaled = turns * 4294967296.0;
    if (scaled >= 4294967296.0)
        return 0u;
    return (uint32_t)scaled;
}
static inline float nfm_sin(uint32_t phase) {
    return (float)nfm_sin_tab[phase >> (32 - NFM_SIN_BITS)] * (1.0f / 32767.0f);
}
static inline float nfm_cos(uint32_t phase) { return nfm_sin(phase + 0x40000000u); }
static inline float nfm_absf(float x) { return x < 0.0f ? -x : x; }

static inline float nfm_atan2f(float y, float x) {
    float ax = nfm_absf(x), ay = nfm_absf(y);
    float mx = ax > ay ? ax : ay, mn = ax > ay ? ay : ax;
    if (mx == 0.0f)
        return 0.0f;
    float a = mn / mx, s = a * a;
    float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
    if (ay > ax)
        r = 1.57079637f - r;
    if (x < 0.0f)
        r = 3.14159274f - r;
    return y < 0.0f ? -r : r;
}

static inline float nfm_db(float p) { return 10.0f * kc_log10f(p); }

/* ---- Demodulator --------------------------------------------------------------------- */

typedef struct {
    /* configuration */
    uint32_t rate, deviation_hz, bandwidth_hz;
    float volume, squelch_db; /* squelch opens when noise_db < squelch_db; > 0 = always open */
    /* front end: mix to DC, integrate-and-dump by dec, then a box filter at if_rate */
    uint32_t nco, nco_inc, dec, dec_n, if_rate;
    float dc_i, dc_q, acc_i, acc_q;
    int invert;               /* conjugate input IQ (receiver with inverted spectrum) */
    float foff_hz;            /* mean discriminator frequency (carrier offset from channel) */
    float box_i[NFM_BOX_MAX], box_q[NFM_BOX_MAX], sum_i, sum_q;
    unsigned box_len, box_pos;
    float prev_i, prev_q, norm;
    /* resampler to 32 kHz (box-average over each output interval) */
    float res_pos, res_step, res_acc;
    unsigned res_n;
    /* audio chain at 32 kHz */
    float noise, deemph, lp1, lp2, hp_x, hp_y, gate;
    /* noise squelch: discriminator energy above the voice band, measured at if_rate */
    float nlp1, nlp2, nlp3, nk, nalpha;
    float power; /* channel power, arbitrary units */
    /* CTCSS detector */
    float ct_acc;
    unsigned ct_n, ct_count;
    float ct_q1[NFM_CTCSS_COUNT], ct_q2[NFM_CTCSS_COUNT];
    int ctcss_ix; /* detected tone index or -1 */
    int open;
} nfm_rx;

static KC_NOINLINE void nfm_rx_init(nfm_rx *d, uint32_t deviation_hz, uint32_t bandwidth_hz) {
    nfm_tables_init();
    uint8_t *z = (uint8_t *)d;
    for (size_t i = 0; i < sizeof(*d); i++)
        z[i] = 0;
    d->deviation_hz = deviation_hz ? deviation_hz : 2500u;
    d->bandwidth_hz = bandwidth_hz ? bandwidth_hz : 12000u;
    d->volume = 1.0f;
    d->squelch_db = -4.0f;
    d->noise = 1.0f;
    d->ctcss_ix = -1;
}

static KC_NOINLINE void nfm_rx_set_rate(nfm_rx *d, uint32_t rate) {
    d->rate = rate;
    d->dec = rate / NFM_IF_RATE ? rate / NFM_IF_RATE : 1u;
    d->dec_n = 0;
    d->acc_i = d->acc_q = 0.0f;
    d->if_rate = rate / d->dec;
    d->box_len = d->if_rate / d->bandwidth_hz;
    if (d->box_len < 1)
        d->box_len = 1;
    if (d->box_len > NFM_BOX_MAX)
        d->box_len = NFM_BOX_MAX;
    for (unsigned i = 0; i < NFM_BOX_MAX; i++)
        d->box_i[i] = d->box_q[i] = 0.0f;
    d->sum_i = d->sum_q = 0.0f;
    d->box_pos = 0;
    d->norm = (float)d->if_rate / (float)(KC_TWO_PI * d->deviation_hz);
    d->res_step = (float)NFM_AUDIO_RATE / (float)d->if_rate;
    /* Three one-pole low passes at ~12 kHz; x minus their output is the noise band above it,
     * which FM voice (deviation + audio < 8 kHz, plus clipping harmonics) leaves nearly empty. */
    float w = (float)(KC_TWO_PI * 12000.0) / (float)d->if_rate;
    d->nk = w / (1.0f + w);
    d->nalpha = 1.0f / (0.05f * (float)d->if_rate); /* 50 ms */
    if (d->res_step > 1.0f)
        d->res_step = 1.0f;
    d->res_pos = 0.0f;
    d->res_acc = 0.0f;
    d->res_n = 0;
}

static KC_NOINLINE void nfm_ctcss_step(nfm_rx *d, float x) {
    d->ct_acc += x;
    if (++d->ct_n < NFM_AUDIO_RATE / NFM_CTCSS_RATE)
        return;
    float v = d->ct_acc / (float)d->ct_n;
    d->ct_acc = 0.0f;
    d->ct_n = 0;
    for (unsigned t = 0; t < NFM_CTCSS_COUNT; t++) {
        float q0 = nfm_ctcss_coef[t] * d->ct_q1[t] - d->ct_q2[t] + v;
        d->ct_q2[t] = d->ct_q1[t];
        d->ct_q1[t] = q0;
    }
    if (++d->ct_count < NFM_CTCSS_BLOCK)
        return;
    d->ct_count = 0;
    float best = 0.0f, total = 0.0f;
    int best_ix = -1;
    for (unsigned t = 0; t < NFM_CTCSS_COUNT; t++) {
        float q1 = d->ct_q1[t], q2 = d->ct_q2[t];
        float p = q1 * q1 + q2 * q2 - nfm_ctcss_coef[t] * q1 * q2;
        total += p;
        if (p > best) {
            best = p;
            best_ix = (int)t;
        }
        d->ct_q1[t] = d->ct_q2[t] = 0.0f;
    }
    /* A real tone dominates; the 1 Hz bins of its neighbours leak only a little. */
    d->ctcss_ix = (d->open && best > 0.3f * total && best > 1e-4f * NFM_CTCSS_BLOCK * NFM_CTCSS_BLOCK)
                      ? best_ix
                      : -1;
}

/* One 32 kHz sample of normalised discriminator output (1.0 = full deviation). */
static KC_NOINLINE float nfm_audio_step(nfm_rx *d, float x) {
    float ndb = nfm_db(d->noise);
    int want = d->squelch_db > 0.0f || ndb < d->squelch_db;
    if (want != d->open && (want || ndb > d->squelch_db + 2.0f)) /* 2 dB hysteresis to close */
        d->open = want;
    nfm_ctcss_step(d, x);
    /* 750 us de-emphasis, 3 kHz low pass, 300 Hz high pass (removes CTCSS). */
    d->deemph += (x - d->deemph) * 0.0408f;
    d->lp1 += (d->deemph - d->lp1) * 0.45f;
    d->lp2 += (d->lp1 - d->lp2) * 0.45f;
    float hp = 0.9428f * (d->hp_y + d->lp2 - d->hp_x);
    d->hp_x = d->lp2;
    d->hp_y = hp;
    d->gate += ((d->open ? 1.0f : 0.0f) - d->gate) * 0.01f;
    float y = hp * d->volume * d->gate * 6.0f;
    return y > 1.0f ? 1.0f : y < -1.0f ? -1.0f : y;
}

/* Demodulate raw int32 IQ into 32 kHz audio. offset_hz = channel - block center.
 * Returns the number of audio samples written (at most max). */
static KC_NOINLINE unsigned nfm_rx_feed(nfm_rx *d, const int32_t (*iq)[2], unsigned n, uint32_t rate,
                                        int32_t offset_hz, float *audio, unsigned max) {
    if (!rate)
        return 0;
    if (rate != d->rate)
        nfm_rx_set_rate(d, rate);
    d->nco_inc = nfm_phase_inc(-(double)offset_hz, (double)rate);
    unsigned out = 0;
    float pw = 0.0f;
    unsigned npw = 0;
    /* Remove the receiver's DC spur with a block mean (before mixing, it sits off channel). */
    if (n) {
        float mi = 0.0f, mq = 0.0f;
        for (unsigned i = 0; i < n; i++) {
            mi += (float)iq[i][0];
            mq += (float)iq[i][1];
        }
        d->dc_i += (mi / (float)n - d->dc_i) * 0.25f;
        d->dc_q += (mq / (float)n - d->dc_q) * 0.25f;
    }
    const float qs = d->invert ? -1.0f : 1.0f;
    for (unsigned i = 0; i < n; i++) {
        float xi = (float)iq[i][0] - d->dc_i, xq = ((float)iq[i][1] - d->dc_q) * qs;
        float co = nfm_cos(d->nco), si = nfm_sin(d->nco);
        d->nco += d->nco_inc;
        d->acc_i += xi * co - xq * si;
        d->acc_q += xi * si + xq * co;
        if (++d->dec_n < d->dec)
            continue;
        d->dec_n = 0;
        float yi = d->acc_i, yq = d->acc_q;
        d->acc_i = d->acc_q = 0.0f;

        unsigned p = d->box_pos;
        d->sum_i += yi - d->box_i[p];
        d->sum_q += yq - d->box_q[p];
        d->box_i[p] = yi;
        d->box_q[p] = yq;
        if (++d->box_pos >= d->box_len) {
            d->box_pos = 0;
            float sum_i = 0.0f, sum_q = 0.0f;
            for (unsigned k = 0; k < d->box_len; k++) {
                sum_i += d->box_i[k];
                sum_q += d->box_q[k];
            }
            d->sum_i = sum_i;
            d->sum_q = sum_q;
        }
        float fi = d->sum_i, fq = d->sum_q;
        pw += fi * fi + fq * fq;
        npw++;
        float x = nfm_atan2f(fq * d->prev_i - fi * d->prev_q, fi * d->prev_i + fq * d->prev_q) * d->norm;
        d->foff_hz += (x * (float)d->deviation_hz - d->foff_hz) * 0.001f;
        {
            float xc = x > 4.0f ? 4.0f : x < -4.0f ? -4.0f : x;
            d->nlp1 += (xc - d->nlp1) * d->nk;
            d->nlp2 += (d->nlp1 - d->nlp2) * d->nk;
            d->nlp3 += (d->nlp2 - d->nlp3) * d->nk;
            float hf = xc - d->nlp3;
            d->noise += (hf * hf - d->noise) * d->nalpha;
        }
        d->prev_i = fi;
        d->prev_q = fq;
        d->res_acc += x;
        d->res_n++;
        d->res_pos += d->res_step;
        if (d->res_pos >= 1.0f) {
            d->res_pos -= 1.0f;
            float v = d->res_acc / (float)d->res_n;
            d->res_acc = 0.0f;
            d->res_n = 0;
            if (v > 4.0f)
                v = 4.0f;
            else if (v < -4.0f)
                v = -4.0f;
            float out_s = nfm_audio_step(d, v);
            if (out < max)
                audio[out++] = out_s;
        }
    }
    if (npw) {
        float scale = 1.0f / ((float)(d->box_len * d->dec) * (float)(d->box_len * d->dec));
        d->power += (pw * scale / (float)npw - d->power) * 0.3f;
    }
    return out;
}

/* ---- Modulator ----------------------------------------------------------------------- */

typedef struct {
    uint32_t deviation_hz, ctcss_x10;
    float mic_gain;
    uint32_t phase, tone_phase, tone_inc, burst_phase, burst_inc;
    float phase_scale;
    float hp_x, hp_y, pre_x, lp1, lp2;
    unsigned burst_left; /* samples of 1750 Hz burst still to send */
    float level;         /* audio peak meter 0..1 */
} nfm_tx;

static KC_NOINLINE void nfm_tx_init(nfm_tx *m, uint32_t deviation_hz, uint32_t ctcss_x10, float mic_gain) {
    nfm_tables_init();
    uint8_t *z = (uint8_t *)m;
    for (size_t i = 0; i < sizeof(*m); i++)
        z[i] = 0;
    m->deviation_hz = deviation_hz;
    m->ctcss_x10 = ctcss_x10;
    m->mic_gain = mic_gain;
    m->tone_inc = (uint32_t)((double)ctcss_x10 / 10.0 * 4294967296.0 / NFM_AUDIO_RATE);
    m->burst_inc = (uint32_t)(1750.0 * 4294967296.0 / NFM_AUDIO_RATE);
    m->phase_scale = 4294967296.0f / (float)NFM_AUDIO_RATE;
}

static inline void nfm_tx_burst(nfm_tx *m, unsigned ms) { m->burst_left = NFM_AUDIO_RATE / 1000u * ms; }

/* 32 kHz mic samples (or NULL for silence) -> int16 IQ pairs at 32 kS/s. */
static KC_NOINLINE void nfm_tx_mod(nfm_tx *m, const float *mic, unsigned n, int16_t (*out)[2], int32_t amp) {
    for (unsigned i = 0; i < n; i++) {
        float x = mic ? mic[i] * m->mic_gain : 0.0f;
        /* 300 Hz high pass, 750 us pre-emphasis, soft clip, 3 kHz low pass. */
        float hp = 0.9428f * (m->hp_y + x - m->hp_x);
        m->hp_x = x;
        m->hp_y = hp;
        float pre = (hp - 0.959f * m->pre_x) * 4.0f;
        m->pre_x = hp;
        if (pre > 1.0f)
            pre = 1.0f;
        else if (pre < -1.0f)
            pre = -1.0f;
        m->lp1 += (pre - m->lp1) * 0.45f;
        m->lp2 += (m->lp1 - m->lp2) * 0.45f;
        float a = m->lp2;
        if (m->burst_left) {
            m->burst_left--;
            a = 0.7f * nfm_sin(m->burst_phase);
            m->burst_phase += m->burst_inc;
        }
        float lv = nfm_absf(a);
        m->level += (lv > m->level ? 0.2f : 0.0005f) * (lv - m->level);
        float f = a * 0.85f * (float)m->deviation_hz;
        if (m->ctcss_x10) {
            f += 0.15f * (float)m->deviation_hz * nfm_sin(m->tone_phase);
            m->tone_phase += m->tone_inc;
        }
        float dp = f * m->phase_scale;
        if (!(dp > -2147483648.0f))
            dp = (dp == dp) ? -2147483648.0f : 0.0f;
        else if (dp > 2147483520.0f)
            dp = 2147483520.0f;
        m->phase += (uint32_t)(int32_t)dp;
        out[i][0] = (int16_t)(nfm_cos(m->phase) * (float)amp);
        out[i][1] = (int16_t)(nfm_sin(m->phase) * (float)amp);
    }
}
#endif
