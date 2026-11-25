/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

#include "report.h"
static int ready(unsigned flags) {
    uint32_t t = ms();
    kc_app_source_status st;
    do {
        int r = kc_source_status(&st);
        if (r < 0)
            return r;
        if (st.flags & KC_SRC_ERROR)
            return -5;
        if ((st.flags & (flags | KC_SRC_READY)) == (flags | KC_SRC_READY))
            return 0;
    } while (ms() - t < 12000);
    return -110;
}
KC_MAIN void kc_main(void) {
    kc_app_source s = {.hz = 100000000, .dbm = -80, .port = 1, .modulation = 4};
    int e = kc_source_config(&s);
    if (!e)
        e = ready(0);
    kc_app_iq_file iq = {.slice = {0, 5}, .asset = "kc-bench-iq.wav"};
    if (!e)
        e = kc_source_iq_file(&iq);
    if (!e)
        e = ready(KC_SRC_IQ_LOADED);
    value("IQ slice load errno ", e < 0 ? -e : 0);
    s.modulation = 2;
    s.tone_hz = 1000;
    s.mod_value = 2000;
    e = kc_source_config(&s);
    if (!e)
        e = ready(0);
    kc_app_fm_file f = {.fm = {.deviation = 3000,
                               .gain_percent = 100,
                               .bitrate = 1200,
                               .callsign = "N0CALL",
                               .destination = "APRS",
                               .information = "KC908 bench"}};
    unsigned mask = 0;
    for (unsigned i = 0; !e && i < 5; i++) {
        f.fm.source = i;
        if (i == 2 || i == 4) {
            const char *leaf = i == 2 ? "kc-bench-sstv.bmp" : "kc-bench-voice.wav";
            unsigned j = 0;
            while ((f.asset[j] = leaf[j]))
                j++;
            e = kc_source_fm_file(&f);
        } else
            e = kc_source_fm_data(&f.fm);
        if (!e)
            e = ready(0);
        if (!e)
            mask |= 1u << i;
    }
    value("FM sources ready mask ", mask);
    value("FM config errno ", e < 0 ? -e : 0);
    kc_app_source_status st = {0};
    kc_source_status(&st);
    value("gate observed off ", !(st.flags & KC_SRC_OUTPUT));
    kc_source_stop();
    done();
}
