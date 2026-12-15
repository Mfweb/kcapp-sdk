/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

/* Passive RADIO example. Change the center and port for the test signal. */
#include "kcapp_client.h"

static kc_app_modem_batch batch;

static uint32_t ticks(void) {
    uint32_t t = 0;
    kc_millis(&t);
    return t;
}

KC_MAIN void kc_main(void) {
    kc_app_modem_caps caps = {0};
    kc_app_rx rx = {
        .center = 438500000, .span = 1000000, .port = KC_PORT_P2, .demod = 1, .bandwidth = 300000};
    kc_app_modem_rx cfg = {.mode = KC_MODEM_DBPSK, .baud = 5000};
    if (kc_modem_caps(&caps) != sizeof(caps) || !(caps.rx_mask & (1u << cfg.mode))) {
        kc_console("RADIO modem unavailable\n", 24);
        return;
    }
    if (kc_rx_config(&rx) < 0) {
        kc_console("RX unavailable\n", 15);
        return;
    }
    uint32_t start = ticks();
    int rc;
    do {
        rc = kc_modem_config(&cfg);
    } while (rc == -11 && ticks() - start < 2000);

    unsigned used = 0;
    char bits[65];
    while (!rc && used < 64 && ticks() - start < 4000) {
        int bytes = kc_modem_read(&batch);
        if (bytes == -11)
            continue;
        if (bytes < (int)sizeof(batch.header) || batch.header.mode != KC_MODEM_DBPSK ||
            batch.header.epoch || batch.header.fifo_lost || batch.header.ingress_lost ||
            batch.header.software_lost)
            break;
        for (unsigned i = 0; i < batch.header.count && used < 64; i++)
            bits[used++] = '0' + ((batch.words[i] >> 26) & 1u);
    }
    if (used == 64) {
        bits[64] = '\n';
        kc_console(bits, sizeof(bits));
    } else {
        kc_console("No complete batch\n", 18);
    }
    kc_app_modem_rx off = {0};
    kc_modem_config(&off);
    kc_rx_stop();
}
