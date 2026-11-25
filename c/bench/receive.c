/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

#include "report.h"
static kc_fft_frame spectrum;
static kc_iq_frame iq;
static kc_audio_frame pcm;
KC_MAIN void kc_main(void) {
    kc_app_rx rx = {.center = 100000000, .span = 200000, .port = 2, .bandwidth = 100000};
    if (kc_rx_config(&rx))
        return;
    uint32_t start = ms(), nf = 0, nb = 0, ni = 0, ns = 0, bytes = 0, first = 0, last = 0;
    while (ms() - start < 10000) {
        int n = kc_fft(&spectrum);
        if (n > 0) {
            ++nf;
            nb += spectrum.header.count;
            bytes += n;
        }
        n = kc_iq(&iq);
        if (n > 0) {
            if (!ni)
                first = iq.header.sequence;
            last = iq.header.sequence;
            ++ni;
            ns += iq.header.count;
            bytes += n;
        }
    }
    value("RX window (ms) ", ms() - start);
    value("FFT frames ", nf);
    value("FFT bins ", nb);
    value("IQ blocks ", ni);
    value("IQ pairs ", ns);
    value("IQ sequence span ", ni ? last - first + 1 : 0);
    value("delivered bytes ", bytes);
    rx.demod = 1;
    if (kc_rx_config(&rx))
        return;
    start = ms();
    unsigned blocks = 0, samples = 0;
    while (ms() - start < 10000)
        if (kc_audio(&pcm) > 0) {
            ++blocks;
            samples += pcm.header.count;
        }
    value("FM window (ms) ", ms() - start);
    value("PCM blocks ", blocks);
    value("PCM samples ", samples);
    kc_rx_stop();
    done();
}
