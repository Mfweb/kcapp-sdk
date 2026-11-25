/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

/* Read a raw spectrum and IQ block, then switch to FM and read decoded PCM. */
#include "kcapp_client.h"
static kc_fft_frame spectrum;
static kc_iq_frame iq;
static kc_audio_frame pcm;
static void number(const char *label, int32_t value) {
    unsigned len = 0;
    while (label[len])
        ++len;
    kc_console(label, len);
    char text[13];
    unsigned i = sizeof(text);
    text[--i] = '\n';
    uint32_t n = value < 0 ? 0u - (uint32_t)value : (uint32_t)value;
    do {
        text[--i] = '0' + n % 10;
        n /= 10;
    } while (n);
    if (value < 0)
        text[--i] = '-';
    kc_console(text + i, sizeof(text) - i);
}
static uint32_t ticks(void) {
    uint32_t t = 0;
    kc_millis(&t);
    return t;
}
KC_MAIN void kc_main(void) {
    kc_app_rx rx = {.center = 100000000, .span = 200000, .port = 2, .bandwidth = 100000};
    int raw = kc_rx_config(&rx);
    if (raw == -22) {
        rx.port = 1;
        raw = kc_rx_config(&rx);
    }
    number("Raw configure ", raw);
    int f = -11, q = -11, a = -11;
    uint32_t start = ticks();
    while (!raw && ticks() - start < 9000 && (f == -11 || q == -11)) {
        if (f == -11)
            f = kc_fft(&spectrum);
        if (q == -11)
            q = kc_iq(&iq);
    }
    number("FFT bytes ", f);
    if (f > 0)
        number("FFT bins ", spectrum.header.count);
    number("IQ bytes ", q);
    if (q > 0) {
        number("IQ pairs ", iq.header.count);
        number("IQ rate Hz ", iq.header.rate);
    }
    rx.demod = 1;
    rx.lowpass = 12000;
    rx.bandwidth = 100000;
    int fm = kc_rx_config(&rx);
    number("FM configure ", fm);
    start = ticks();
    while (!fm && a == -11 && ticks() - start < 9000)
        a = kc_audio(&pcm);
    number("Audio bytes ", a);
    if (a > 0) {
        number("PCM samples ", pcm.header.count);
        number("PCM rate Hz ", pcm.header.rate);
    }
    number("Receiver stop ", kc_rx_stop());
    kc_console("ENTER exits\n", 12);
    for (;;) {
        kc_app_key key;
        if (kc_key(&key) == 8 && key.code == 0x801f)
            kc_exit();
    }
}
