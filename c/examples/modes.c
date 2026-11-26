/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

/* Display the current board's configuration result for each receive mode. */
#include "kcapp_client.h"

static void line(unsigned mode, int status) {
    static const char *const names[] = {
        "Raw IQ", "FM",      "AM",    "USB", "LSB",    "CW",    "IQ",    "dPMR",   "DMR", "PDT",
        "NXDN-D", "NXDN-VD", "P25P1", "YSF", "D-STAR", "TETRA", "ADS-B", "GPS L1", "DTMB", "DRM"};
    const char *label = names[mode];
    unsigned len = 0;
    while (label[len])
        ++len;
    kc_console(label, len);
    char value[16];
    unsigned end = sizeof(value), i = end;
    value[--i] = mode % 2 || mode == 19 ? '\n' : '\t';
    uint32_t n = status < 0 ? 0u - (uint32_t)status : (uint32_t)status;
    do {
        value[--i] = '0' + n % 10;
        n /= 10;
    } while (n);
    if (status < 0)
        value[--i] = '-';
    value[--i] = ' ';
    kc_console(value + i, end - i);
}
KC_MAIN void kc_main(void) {
    kc_app_rx rx = {.center = 439000000, .span = 200000, .port = 2};
    for (unsigned m = 0; m <= 19; m++) {
        rx.demod = m;
        rx.center = m == 16 ? 1090000000u : m == 17 ? 1575420000u : m == 19 ? 9650000u : 439000000u;
        int status = kc_rx_config(&rx);
        if (m == 0 && status == -22) {
            rx.port = 1;
            status = kc_rx_config(&rx);
        }
        line(m, status);
        if (!status) {
            uint32_t start = 0, now = 0;
            kc_millis(&start);
            do {
                kc_millis(&now);
            } while (now - start < 750);
        }
    }
    kc_rx_stop();
    kc_console("ENTER exits\n", 12);
    for (;;) {
        kc_app_key k;
        if (kc_key(&k) == 8 && k.code == 0x801f)
            kc_exit();
    }
}
