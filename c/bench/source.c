/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

#include "report.h"
/* Connect a 50-ohm dummy load to PORT1 before pressing Enter to authorize one pulse. */
KC_MAIN void kc_main(void) {
    kc_app_source s = {.hz = 100000000, .dbm = -80, .port = 1};
    kc_app_source_status st = {0};
    unsigned ready = 0;
    for (unsigned mode = 0; mode < 5; mode++) {
        s.modulation = mode;
        s.tone_hz = 1000;
        s.mod_value = mode == 1 ? 30 : mode == 3 ? 90 : 2000;
        int e = kc_source_config(&s);
        unsigned t = ms();
        while (!e && ms() - t < 5000) {
            if (kc_source_status(&st) == sizeof(st) && (st.flags & KC_SRC_READY) &&
                st.modulation == mode) {
                ready |= 1u << mode;
                break;
            }
        }
    }
    value("CW AM FM PM IQ ready mask ", ready);
    s.modulation = 0;
    int e = kc_source_config(&s);
    unsigned t = ms();
    while (!e && ms() - t < 5000) {
        if (kc_source_status(&st) == sizeof(st) && (st.flags & KC_SRC_READY))
            break;
    }
    if (e || !(st.flags & KC_SRC_READY)) {
        kc_source_stop();
        done();
    }
    out("PORT1 50 ohm load: ENTER for -80 dBm CW pulse\n", 46);
    kc_app_key k;
    while (kc_key(&k) != sizeof(k) || k.code != 0x801f) {
    }
    t = ms();
    e = kc_source_output(1);
    unsigned seen = 0;
    while (!e && ms() - t < 180) {
        if (kc_source_status(&st) == sizeof(st) && (st.flags & KC_SRC_OUTPUT))
            seen = 1;
    }
    int off = kc_source_output(0);
    unsigned elapsed = ms() - t;
    t = ms();
    while (!off && ms() - t < 1500) {
        if (kc_source_status(&st) == sizeof(st) && (st.flags & KC_SRC_READY) &&
            !(st.flags & KC_SRC_OUTPUT))
            break;
    }
    int stopped = kc_source_stop();
    value("gate on errno ", e < 0 ? -e : 0);
    value("gate observed on ", seen);
    value("off requested ms ", elapsed);
    value("gate off errno ", off < 0 ? -off : 0);
    value("gate observed off ", !(st.flags & KC_SRC_OUTPUT));
    value("source stop errno ", stopped < 0 ? -stopped : 0);
    done();
}
