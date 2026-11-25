/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

#include "report.h"
static float pcm[2000];
KC_MAIN void kc_main(void) {
    int e = kc_sound_open(KC_SOUND_BOARD_MIC);
    value("mic open errno ", e < 0 ? -e : 0);
    unsigned frames = 0, nonzero = 0, start = ms();
    float peak = 0;
    while (!e && ms() - start < 5000) {
        int n = kc_mic_read(pcm, 2000);
        if (n == -11)
            continue;
        if (n < 0) {
            e = n;
            break;
        }
        frames += n / 4;
        for (int i = 0; i < n / 4; i++) {
            float x = pcm[i] < 0 ? -pcm[i] : pcm[i];
            if (x > 0)
                nonzero++;
            if (x > peak)
                peak = x;
        }
    }
    value("mic duration ms ", ms() - start);
    value("mic frames ", frames);
    value("nonzero frames ", nonzero);
    value("mic peak ppm ", (unsigned)(peak * 1000000));
    value("mic read errno ", e < 0 ? -e : 0);
    e = kc_sound_close();
    value("mic close errno ", e < 0 ? -e : 0);
    e = kc_sound_open(KC_SOUND_SPEAKER);
    value("speaker open errno ", e < 0 ? -e : 0);
    for (unsigned i = 0; i < 2000; i++) {
        int p = i % 40;
        pcm[i] = (p < 20 ? p - 10 : 30 - p) * .001f;
    }
    unsigned played = 0;
    start = ms();
    while (!e && played < 96000 && ms() - start < 6500) {
        int r = kc_speaker_write(pcm, 2000);
        if (r == -11 || r == -105)
            continue;
        if (r) {
            e = r;
            break;
        }
        played += 2000;
    }
    if (!e) {
        do {
            e = kc_sound_drain();
        } while (e == -11 && ms() - start < 8000);
    }
    value("speaker frames ", played);
    value("play and drain ms ", ms() - start);
    value("drain errno ", e < 0 ? -e : 0);
    e = kc_sound_close();
    value("speaker close errno ", e < 0 ? -e : 0);
    done();
}
