/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

/* Native host unit tests for sat_tracker, ism_analyzer, audio_scope and ham_memory DSP/orbital cores. */
#include "sat_math.h"
#include "ism_decode.h"
#include "audio_dsp.h"
#include "nfm_dsp.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void test_sat_math(void) {
    /* Verify trig accuracy */
    assert(fabs(kc_sin(0.5) - sin(0.5)) < 1e-9);
    assert(fabs(kc_cos(1.2) - cos(1.2)) < 1e-9);
    assert(fabs(kc_atan2(1.0, -1.0) - atan2(1.0, -1.0)) < 1e-8);

    sat_orbit iss = {
        "ISS", "FM", 437800000u, 1, 15000u,
        1795478400.0, 51.641, 48.2, 0.0005, 112.0, 25.0, 15.4981
    };
    sat_pass pass;
    sat_predict_pass(&iss, 1795478400, 36.6512, 117.1201, 60.0, 86400, &pass);
    assert(pass.valid);
    assert(pass.aos_unix < pass.tca_unix && pass.tca_unix < pass.los_unix);
    assert(pass.max_el_deg > 1.0 && pass.max_el_deg <= 90.0);
    assert(pass.track_count == 36);

    sat_look before_tca, at_tca, after_tca;
    sat_compute_look(&iss, (double)(pass.aos_unix + 20), 36.6512, 117.1201, 60.0, &before_tca);
    sat_compute_look(&iss, (double)pass.tca_unix, 36.6512, 117.1201, 60.0, &at_tca);
    sat_compute_look(&iss, (double)(pass.los_unix - 20), 36.6512, 117.1201, 60.0, &after_tca);
    /* Approaching satellite MUST have positive Doppler, receding MUST have negative Doppler! */
    assert(before_tca.doppler_hz > 1000.0 && before_tca.doppler_hz < 12000.0);
    assert(fabs(at_tca.doppler_hz) < 1500.0);
    assert(after_tca.doppler_hz < -1000.0 && after_tca.doppler_hz > -12000.0);
    assert(at_tca.alt_km > 380.0 && at_tca.alt_km < 460.0);
    printf("sat_math PASS (max_el=%.1f deg, doppler +%.0f..%.0f Hz, alt=%.0f km)\n",
           pass.max_el_deg, before_tca.doppler_hz, after_tca.doppler_hz, at_tca.alt_km);
}

static void push_pulse(ism_decoder *d, int high, unsigned us, uint32_t rate) {
    unsigned n = (unsigned)((uint64_t)us * rate / 1000000ull);
    static int32_t iq[2048][2];
    while (n > 0) {
        unsigned chunk = n > 2048 ? 2048 : n;
        for (unsigned i = 0; i < chunk; i++) {
            double ang = (double)i * 0.25;
            double amp = high ? 120000.0 : 500.0;
            iq[i][0] = (int32_t)(amp * cos(ang));
            iq[i][1] = (int32_t)(amp * sin(ang));
        }
        ism_feed_iq(d, iq, chunk, rate, 1795478400);
        n -= chunk;
    }
}

static void test_ism_decode(void) {
    ism_decoder d;
    const uint32_t rate = 100000u;
    ism_init(&d, rate);
    push_pulse(&d, 0, 5000, rate);

    /* 1. Synthesize EV1527 24-bit packet: 0xA5C39F (T = 320 us, 3T = 960 us) */
    uint32_t expected_ev = 0xA5C39Fu;
    for (int b = 23; b >= 0; b--) {
        int bit = (expected_ev >> b) & 1;
        push_pulse(&d, 1, bit ? 960 : 320, rate);
        push_pulse(&d, 0, bit ? 320 : 960, rate);
    }
    push_pulse(&d, 0, 8000, rate);
    assert(d.has_new_packet);
    assert(d.last_packet.proto == ISM_PROTO_EV1527);
    assert(d.last_packet.bits == 24);
    assert(d.last_packet.code_lo == expected_ev);
    d.has_new_packet = 0;

    /* 2. Synthesize Nexus 36-bit weather sensor: ID=0x5A, Batt=1, Ch=2(bits=1), Temp=23.4C(234), 0xF, RH=58 */
    uint64_t nexus = ((uint64_t)0x5A << 28) | ((uint64_t)1 << 27) | ((uint64_t)1 << 24) |
                     ((uint64_t)234 << 12) | ((uint64_t)0xF << 8) | 58u;
    for (int b = 35; b >= 0; b--) {
        int bit = (int)((nexus >> b) & 1ull);
        push_pulse(&d, 1, 500, rate);
        push_pulse(&d, 0, bit ? 2000 : 1000, rate);
    }
    push_pulse(&d, 1, 500, rate); /* Trailing stop pulse before 4 ms sync gap (real Nexus wire framing) */
    push_pulse(&d, 0, 6000, rate);
    assert(d.has_new_packet);
    assert(d.last_packet.proto == ISM_PROTO_NEXUS);
    assert(d.last_packet.channel == 2 && d.last_packet.battery_ok == 1);
    assert(d.last_packet.temp_deci_c == 234 && d.last_packet.humidity_pct == 58);
    printf("ism_decode PASS (EV1527=0x%06X, NEXUS Ch%u %.1fC %u%%)\n",
           expected_ev, d.last_packet.channel, d.last_packet.temp_deci_c * 0.1,
           d.last_packet.humidity_pct);
}

static void test_audio_dsp(void) {
    /* 1. FFT peak frequency check on 1000 Hz tone at 16 kHz */
    float x[256], db[128], peak_bin = 0.0f, rms_db = 0.0f;
    for (unsigned i = 0; i < 256; i++)
        x[i] = 0.5f * sinf((float)(KC_TWO_PI * 1000.0 * i / 16000.0));
    audio_fft256(x, db, &peak_bin, &rms_db);
    float pk_hz = peak_bin * 16000.0f / 256.0f;
    assert(fabsf(pk_hz - 1000.0f) < 5.0f);
    assert(rms_db > -10.0f && rms_db < -8.0f);

    /* 2. DTMF Goertzel check across all 16 ITU-T symbols */
    static const float rf[4] = {697, 770, 852, 941};
    static const float cf[4] = {1209, 1336, 1477, 1633};
    audio_dtmf_state ds = {0};
    float zeros[256] = {0};
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            for (unsigned i = 0; i < 256; i++)
                x[i] = 0.35f * sinf((float)(KC_TWO_PI * rf[r] * i / 16000.0)) +
                       0.35f * sinf((float)(KC_TWO_PI * cf[c] * i / 16000.0));
            audio_dtmf_step(&ds, x, 256, 16000.0f);
            audio_dtmf_step(&ds, x, 256, 16000.0f);
            audio_dtmf_step(&ds, zeros, 256, 16000.0f);
            audio_dtmf_step(&ds, zeros, 256, 16000.0f);
        }
    }
    assert(!strcmp(ds.history, "123A456B789C*0#D"));

    /* 3. Adaptive CW Morse decoder check for "CQ KC908" at 700 Hz, 64 ms dot (~19 WPM) */
    audio_cw_state cw;
    audio_cw_init(&cw, 700.0f);
    const char *morse[] = {"-.-.", "--.-", " ", "-.-", "-.-.", "----.", "-----", "---.."};
    float blk[128];
    double phase = 0.0;
    double dp = KC_TWO_PI * 700.0 / 16000.0;
    for (unsigned m = 0; m < sizeof(morse) / sizeof(*morse); m++) {
        if (morse[m][0] == ' ') {
            for (int k = 0; k < 40; k++) audio_cw_step(&cw, zeros, 128, 16000.0f);
            continue;
        }
        for (const char *p = morse[m]; *p; p++) {
            int blocks = (*p == '-') ? 24 : 8; /* 8 * 8ms = 64ms dot, 192ms dash */
            for (int k = 0; k < blocks; k++) {
                for (unsigned i = 0; i < 128; i++) {
                    blk[i] = 0.5f * (float)sin(phase);
                    phase += dp;
                }
                audio_cw_step(&cw, blk, 128, 16000.0f);
            }
            for (int k = 0; k < 8; k++) audio_cw_step(&cw, zeros, 128, 16000.0f);
        }
        for (int k = 0; k < 20; k++) audio_cw_step(&cw, zeros, 128, 16000.0f);
    }
    for (int k = 0; k < 24; k++) audio_cw_step(&cw, zeros, 128, 16000.0f);
    assert(strstr(cw.text, "CQ KC908") != NULL);
    printf("audio_dsp PASS (FFT=%.1f Hz, DTMF=%s, CW='%s')\n", pk_hz, ds.history, cw.text);
}

/* Run 1.5 s of 32 kHz audio through nfm_tx, upsample to a 250 kS/s IQ stream 25 kHz off centre
 * with noise, and demodulate it. Returns the 1 kHz audio amplitude over the last 0.5 s. */
static float nfm_loopback(nfm_rx *d, int with_signal, float noise_amp, float *noise_db,
                          float tone_hz, float tone_amp) {
    static nfm_tx m;
    static int16_t tx[32][2];
    static int32_t blk[2000][2];
    static float audio[400];
    nfm_tx_init(&m, 2500, 885, 1.0f);
    nfm_rx_init(d, 2500, 12000);
    d->squelch_db = -4.0f;
    const uint32_t rate = 256000;
    double nco = 0.0, dn = KC_TWO_PI * -25000.0 / rate;
    uint32_t seed = 99u;
    unsigned fill = 0, t = 0, at = 0;
    double sin_acc = 0.0, cos_acc = 0.0;
    for (unsigned k = 0; k < 48000 / 32; k++) {
        float mic[32];
        for (unsigned i = 0; i < 32; i++, t++)
            mic[i] = tone_amp * (float)sin(KC_TWO_PI * tone_hz * t / 32000.0);
        nfm_tx_mod(&m, mic, 32, tx, 20000);
        for (unsigned i = 0; i < 32; i++)
            for (unsigned r = 0; r < 8; r++) { /* zero-order hold 32k -> 256k */
                double c = cos(nco), s = sin(nco);
                nco += dn;
                double si = with_signal ? tx[i][0] : 0.0, sq = with_signal ? tx[i][1] : 0.0;
                seed = seed * 1664525u + 1013904223u;
                double ni = ((int32_t)seed >> 8) / 8388608.0 * noise_amp;
                seed = seed * 1664525u + 1013904223u;
                double nq = ((int32_t)seed >> 8) / 8388608.0 * noise_amp;
                blk[fill][0] = (int32_t)((si * c - sq * s + ni) * 1000.0);
                blk[fill][1] = (int32_t)((si * s + sq * c + nq) * 1000.0);
                if (++fill == 2000) {
                    unsigned got = nfm_rx_feed(d, (const int32_t (*)[2])blk, fill, rate, -25000, audio, 400);
                    for (unsigned a = 0; a < got; a++) {
                        if (at >= 32000) {
                            double ph = KC_TWO_PI * 1000.0 * at / 32000.0;
                            sin_acc += audio[a] * sin(ph);
                            cos_acc += audio[a] * cos(ph);
                        }
                        at++;
                    }
                    fill = 0;
                }
            }
    }
    *noise_db = nfm_db(d->noise);
    return (float)(2.0 * sqrt(sin_acc * sin_acc + cos_acc * cos_acc) / 16000.0);
}

static void test_nfm(void) {
    static nfm_rx d;
    float sig_ndb, noise_ndb;
    float tone = nfm_loopback(&d, 1, 2000.0f, &sig_ndb, 1000.0f, 0.25f);
    int ct = d.ctcss_ix, open = d.open;
    float idle = nfm_loopback(&d, 0, 2000.0f, &noise_ndb, 1000.0f, 0.25f);
    int idle_open = d.open;
    /* Full-deviation 3 kHz audio must still read as a quiet (squelch open) channel. */
    float loud_ndb;
    nfm_loopback(&d, 1, 2000.0f, &loud_ndb, 3000.0f, 1.0f);
    int loud_open = d.open;
    printf("nfm: noise %.1f dB (1 kHz) / %.1f dB (3 kHz full dev) / %.1f dB (no signal)\n", sig_ndb,
           loud_ndb, noise_ndb);
    assert(loud_open && loud_ndb < -8.0f && noise_ndb > 2.0f);
    printf("nfm: 1 kHz amp %.3f (noise-only %.3f), noise %.1f dB vs %.1f dB, CTCSS %s\n", tone, idle,
           sig_ndb, noise_ndb, ct >= 0 ? "detected" : "none");
    assert(tone > 0.1f && idle < 0.01f);
    assert(open && !idle_open);
    assert(sig_ndb + 10.0f < noise_ndb);
    assert(ct >= 0 && NFM_CTCSS[ct] == 885);

    /* Guard against Wasm float-to-int traps on extreme retune offsets or high TX deviation. */
    static int32_t edge_iq[64][2];
    static float edge_aud[16];
    static int16_t edge_tx[16][2];
    static nfm_tx edge_m;
    nfm_rx_init(&d, 0, 0);
    assert(d.deviation_hz > 0 && d.bandwidth_hz > 0);
    assert(nfm_rx_feed(&d, (const int32_t (*)[2])edge_iq, 64, 0, 0, edge_aud, 16) == 0);
    (void)nfm_rx_feed(&d, (const int32_t (*)[2])edge_iq, 64, 256000, 300000000, edge_aud, 16);
    (void)nfm_rx_feed(&d, (const int32_t (*)[2])edge_iq, 64, 256000, -300000000, edge_aud, 16);
    nfm_tx_init(&edge_m, 50000, 885, 10.0f);
    float hot_mic[16];
    for (unsigned i = 0; i < 16; i++)
        hot_mic[i] = 1e6f;
    nfm_tx_mod(&edge_m, hot_mic, 16, edge_tx, 22000);
    for (unsigned i = 0; i < 16; i++)
        assert(edge_tx[i][0] >= -22000 && edge_tx[i][0] <= 22000 &&
               edge_tx[i][1] >= -22000 && edge_tx[i][1] <= 22000);

    printf("nfm_dsp PASS (CTCSS 88.5 Hz, squelch, 1 kHz audio)\n");
}

int main(void) {
    test_sat_math();
    test_ism_decode();
    test_audio_dsp();
    test_nfm();
    return 0;
}
