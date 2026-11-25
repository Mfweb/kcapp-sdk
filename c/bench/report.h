/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

#ifndef KC_BENCH_REPORT_H
#define KC_BENCH_REPORT_H
#include <stdint.h>
#ifdef KC_BENCH_NATIVE
#include <stdio.h>
#include <time.h>
#define KC_MAIN
static uint32_t ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000u + ts.tv_nsec / 1000000;
}
static void out(const char *p, unsigned n) {
    fwrite(p, 1, n, stdout);
}
static void done(void) {}
#else
#include "../kcapp_client.h"
static uint32_t ms(void) {
    uint32_t t = 0;
    kc_millis(&t);
    return t;
}
static void out(const char *p, unsigned n) {
    kc_console(p, n);
}
static void done(void) {
    kc_app_key k;
    for (;;)
        if (kc_key(&k) == 8 && k.code == 0x801f)
            kc_exit();
}
#endif
static void value(const char *label, uint32_t v) {
    char b[12];
    unsigned i = sizeof(b), n = 0;
    while (label[n])
        ++n;
    out(label, n);
    b[--i] = '\n';
    do {
        b[--i] = '0' + v % 10;
        v /= 10;
    } while (v);
    out(b + i, sizeof(b) - i);
}
#endif
