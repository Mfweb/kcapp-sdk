/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

/* Freestanding 433/315 MHz ISM OOK/ASK envelope detector & protocol decoder. */
#ifndef KCAPP_ISM_DECODE_H
#define KCAPP_ISM_DECODE_H
#include "kcapp_gfx.h"
#include <stdint.h>

enum {
    ISM_PROTO_UNKNOWN = 0,
    ISM_PROTO_EV1527  = 1, /* EV1527 / PT2262 24-bit fixed-code remote */
    ISM_PROTO_NEXUS   = 2  /* 36-bit 433 MHz Nexus/Prologue weather sensor */
};

typedef struct {
    uint32_t proto;
    uint32_t bits;
    uint32_t code_hi;       /* top bits for >32-bit frames */
    uint32_t code_lo;       /* 24-bit EV1527 or low 32 bits */
    uint32_t unit_us;       /* estimated base pulse width T in us */
    int32_t temp_deci_c;    /* Nexus temperature * 10 */
    uint32_t humidity_pct;  /* Nexus humidity % */
    uint32_t channel;       /* Nexus channel 1..3 */
    uint32_t battery_ok;
    uint32_t repeat_count;
    int64_t unix_sec;
} ism_packet;

enum {
    ISM_MAX_PULSES = 256,
    ISM_HIST_BINS = 40,     /* 0..4000 us in 100 us bins */
    ISM_SCOPE_LEN = 360
};

typedef struct {
    uint32_t high_us[ISM_MAX_PULSES];
    uint32_t low_us[ISM_MAX_PULSES];
    unsigned pulse_count;
    uint32_t hist_high[ISM_HIST_BINS];
    uint32_t hist_low[ISM_HIST_BINS];
    float scope_env[ISM_SCOPE_LEN];
    uint8_t scope_bit[ISM_SCOPE_LEN];
    unsigned scope_len;
    float dc_i, dc_q;
    float noise_floor, peak_env;
    float manual_thresh;    /* 0 = auto adaptive threshold */
    uint8_t state;          /* 0=low, 1=high */
    uint8_t seeded;
    uint32_t run_samples;
    uint32_t pending_high_us;
    uint32_t sample_rate;
    uint32_t total_packets;
    ism_packet last_packet;
    int has_new_packet;
} ism_decoder;

static KC_NOINLINE void ism_init(ism_decoder *d, uint32_t sample_rate) {
    uint8_t *p = (uint8_t *)d;
    for (size_t i = 0; i < sizeof(*d); i++)
        p[i] = 0;
    d->sample_rate = sample_rate ? sample_rate : 100000u;
}

static KC_NOINLINE int ism_try_ev1527(const uint32_t *hi, const uint32_t *lo, unsigned n,
                                      ism_packet *out) {
    if (n < 24 || n > 26)
        return 0;
    /* Find short and long pulse averages across all 24 high pulses and 23 inter-bit low gaps
     * (lo[23] commonly merges with the long inter-frame sync gap). */
    uint32_t min_p = 0xffffffffu, max_p = 0;
    for (unsigned i = 0; i < 24; i++) {
        if (hi[i] < min_p) min_p = hi[i];
        if (hi[i] > max_p) max_p = hi[i];
        if (i < 23 || lo[i] < 3000u) {
            if (lo[i] < min_p) min_p = lo[i];
            if (lo[i] > max_p) max_p = lo[i];
        }
    }
    if (min_p < 120 || max_p < min_p * 2 || max_p > min_p * 6)
        return 0;
    uint32_t mid = (min_p + max_p) / 2u;
    uint32_t code = 0;
    uint32_t unit_sum = 0, unit_cnt = 0;
    for (unsigned i = 0; i < 24; i++) {
        int h_long = hi[i] > mid;
        if (i < 23 || lo[i] < 3000u) {
            int l_long = lo[i] > mid;
            if (h_long == l_long)
                return 0; /* EV1527/PT2262 symbols are always (short,long)='0' or (long,short)='1' */
            uint32_t s = h_long ? lo[i] : hi[i];
            uint32_t l = h_long ? hi[i] : lo[i];
            if (l < s * 2u || l > s * 5u)
                return 0;
            unit_sum += s;
            unit_cnt++;
        } else if (!h_long) {
            unit_sum += hi[i];
            unit_cnt++;
        }
        code = (code << 1) | (uint32_t)(h_long ? 1u : 0u);
    }
    out->proto = ISM_PROTO_EV1527;
    out->bits = 24;
    out->code_hi = 0;
    out->code_lo = code;
    out->unit_us = unit_cnt ? unit_sum / unit_cnt : min_p;
    return 1;
}

static KC_NOINLINE int ism_try_nexus(const uint32_t *hi, const uint32_t *lo, unsigned n,
                                     ism_packet *out) {
    if (n < 36 || n > 38)
        return 0;
    /* Nexus: constant ~500 us high pulse; low ~1000 us = 0, ~2000 us = 1. */
    uint64_t bits = 0;
    uint32_t h_sum = 0;
    for (unsigned i = 0; i < 36; i++) {
        if (hi[i] < 250 || hi[i] > 850)
            return 0;
        if (lo[i] < 650 || lo[i] > 2700)
            return 0;
        h_sum += hi[i];
        uint64_t bit = lo[i] >= 1450u ? 1ull : 0ull;
        bits = (bits << 1) | bit;
    }
    /* Nexus check nibble (bits 11..8) is always 0xF (1111). */
    if (((bits >> 8) & 0xfu) != 0xfu)
        return 0;
    uint32_t id = (uint32_t)((bits >> 28) & 0xffu);
    uint32_t batt = (uint32_t)((bits >> 27) & 1u);
    uint32_t ch = (uint32_t)(((bits >> 24) & 3u) + 1u);
    int32_t raw_t = (int32_t)((bits >> 12) & 0xfffu);
    if (raw_t & 0x800)
        raw_t |= ~0xfff; /* sign-extend 12-bit Celsius * 10 */
    uint32_t hum = (uint32_t)(bits & 0xffu);
    if (raw_t < -500 || raw_t > 800 || hum > 100)
        return 0;
    out->proto = ISM_PROTO_NEXUS;
    out->bits = 36;
    out->code_hi = (uint32_t)(bits >> 32);
    out->code_lo = (uint32_t)(bits & 0xffffffffu);
    out->unit_us = h_sum / 36u;
    out->temp_deci_c = raw_t;
    out->humidity_pct = hum;
    out->channel = ch;
    out->battery_ok = batt;
    (void)id;
    return 1;
}

static KC_NOINLINE void ism_flush_burst(ism_decoder *d, int64_t now_unix) {
    if (d->pulse_count < 16) {
        d->pulse_count = 0;
        return;
    }
    ism_packet pkt;
    uint8_t *z = (uint8_t *)&pkt;
    for (size_t i = 0; i < sizeof(pkt); i++)
        z[i] = 0;
    pkt.unix_sec = now_unix;
    int decoded = ism_try_ev1527(d->high_us, d->low_us, d->pulse_count, &pkt) ||
                  ism_try_nexus(d->high_us, d->low_us, d->pulse_count, &pkt);
    if (!decoded) {
        /* Fallback generic OOK summary: classify by median low pulse. */
        uint32_t sum_lo = 0, min_hi = 0xffffffffu;
        unsigned n = d->pulse_count > 32 ? 32 : d->pulse_count;
        for (unsigned i = 0; i < n; i++) {
            sum_lo += d->low_us[i];
            if (d->high_us[i] < min_hi)
                min_hi = d->high_us[i];
        }
        uint32_t thr = sum_lo / n;
        uint32_t bits = 0;
        for (unsigned i = 0; i < n; i++)
            bits = (bits << 1) | (uint32_t)(d->low_us[i] > thr ? 1u : 0u);
        pkt.proto = ISM_PROTO_UNKNOWN;
        pkt.bits = d->pulse_count;
        pkt.code_lo = bits;
        pkt.unit_us = min_hi;
    }
    if (d->total_packets && pkt.proto == d->last_packet.proto &&
        pkt.code_lo == d->last_packet.code_lo && pkt.code_hi == d->last_packet.code_hi &&
        pkt.bits == d->last_packet.bits) {
        pkt.repeat_count = d->last_packet.repeat_count + 1;
    } else {
        pkt.repeat_count = 1;
    }
    d->last_packet = pkt;
    d->total_packets++;
    d->has_new_packet = 1;
    d->pulse_count = 0;
}

static KC_NOINLINE void ism_feed_iq(ism_decoder *d, const int32_t (*iq)[2], unsigned count,
                                    uint32_t rate, int64_t now_unix) {
    if (rate)
        d->sample_rate = rate;
    uint32_t dec = d->sample_rate > 100000u ? d->sample_rate / 100000u : 1u;
    float eff_rate = (float)d->sample_rate / (float)dec;
    float us_per_step = 1e6f / (eff_rate > 1.0f ? eff_rate : 1.0f);

    for (unsigned i = 0; i < count; i += dec) {
        float fi = (float)iq[i][0];
        float fq = (float)iq[i][1];
        d->dc_i += (fi - d->dc_i) * 0.002f;
        d->dc_q += (fq - d->dc_q) * 0.002f;
        float di = fi - d->dc_i, dq = fq - d->dc_q;
        float env = kc_sqrtf(di * di + dq * dq);
        if (!d->seeded) {
            d->noise_floor = env > 1.0f ? env : 1.0f;
            d->peak_env = d->noise_floor;
            d->seeded = 1;
        }

        if (env > d->peak_env)
            d->peak_env = env;
        else
            d->peak_env *= 0.9995f;
        if (env < d->noise_floor)
            d->noise_floor += (env - d->noise_floor) * 0.05f;
        else
            d->noise_floor += (env - d->noise_floor) * 0.0004f;

        float thresh = d->manual_thresh > 0.0f
                           ? d->manual_thresh
                           : d->noise_floor + (d->peak_env - d->noise_floor) * 0.42f;
        if (thresh < d->noise_floor * 2.2f)
            thresh = d->noise_floor * 2.2f;
        float hi_th = thresh * 1.10f;
        float lo_th = thresh * 0.90f;

        uint8_t next = d->state;
        if (!d->state && env > hi_th)
            next = 1;
        else if (d->state && env < lo_th)
            next = 0;

        /* Capture scope trace during active burst. */
        if ((d->pulse_count > 0 || next) && d->scope_len < ISM_SCOPE_LEN) {
            if ((d->run_samples & 3u) == 0) {
                d->scope_env[d->scope_len] = env;
                d->scope_bit[d->scope_len] = next;
                d->scope_len++;
            }
        }

        if (next == d->state) {
            d->run_samples++;
            if (!d->state && d->pulse_count > 0) {
                uint32_t low_us = (uint32_t)((float)d->run_samples * us_per_step);
                if (low_us >= 3500u) {
                    /* Sync / inter-frame gap ends burst. */
                    if (d->pending_high_us && d->pulse_count < ISM_MAX_PULSES) {
                        d->high_us[d->pulse_count] = d->pending_high_us;
                        d->low_us[d->pulse_count] = low_us;
                        d->pulse_count++;
                        d->pending_high_us = 0;
                    }
                    ism_flush_burst(d, now_unix);
                    d->scope_len = 0;
                }
            }
        } else {
            uint32_t dur_us = (uint32_t)((float)d->run_samples * us_per_step);
            if (d->state) {
                /* High pulse ended. */
                if (dur_us >= 80u && dur_us < 12000u) {
                    d->pending_high_us = dur_us;
                    unsigned bin = dur_us / 100u;
                    if (bin < ISM_HIST_BINS)
                        d->hist_high[bin]++;
                } else {
                    d->pending_high_us = 0;
                }
            } else {
                /* Low gap ended. */
                if (d->pending_high_us && dur_us >= 80u && dur_us < 3500u) {
                    if (d->pulse_count < ISM_MAX_PULSES) {
                        d->high_us[d->pulse_count] = d->pending_high_us;
                        d->low_us[d->pulse_count] = dur_us;
                        d->pulse_count++;
                    }
                    unsigned bin = dur_us / 100u;
                    if (bin < ISM_HIST_BINS)
                        d->hist_low[bin]++;
                } else if (dur_us >= 3500u && d->pulse_count > 0) {
                    ism_flush_burst(d, now_unix);
                    d->scope_len = 0;
                }
                d->pending_high_us = 0;
            }
            d->state = next;
            d->run_samples = 1;
        }
    }
}
#endif
