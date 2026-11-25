/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

#include "report.h"
static kc_pixel_packet p;
KC_MAIN void kc_main(void) {
    uint32_t t = ms();
    for (unsigned i = 0; i < 1000; i++) {
        kc_app_info info;
        if (kc_info(&info) != 16)
            return;
    }
    uint32_t ipc = ms() - t;
    if (kc_screen(1))
        return;
    t = ms();
    uint32_t frames = 0;
    for (; frames < 30; frames++) {
        for (unsigned y = 0; y < 400; y += 20) {
            p.rect = (kc_app_rect){0, y, 800, 20};
            for (unsigned i = 0; i < 16000; i++)
                p.data[i] = (uint16_t)((i + y * 83 + frames * 577) ^ ((i / 800) << 10));
            if (kc_pixels(&p))
                return;
        }
    }
    uint32_t render = ms() - t;
    kc_screen(0);
    value("1000 INFO round trips (ms) ", ipc);
    value("full frames submitted ", frames);
    value("600 RGB565 tiles (ms) ", render);
    done();
}
