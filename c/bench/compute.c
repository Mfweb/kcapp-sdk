/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

#include "report.h"
static uint32_t data[262144];
static volatile uint32_t result;
static float signal[1024], coeff[32];
KC_MAIN void kc_main(void) {
    uint32_t t = ms(), x = 123456789u;
    for (unsigned j = 0; j < 12000000; j++) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
    }
    result = x;
    value("12M xorshift (ms) ", ms() - t);
    value("PRNG checksum ", result);
    for (unsigned j = 0; j < 1024; j++)
        signal[j] = (int)(j % 31) - 15;
    for (unsigned j = 0; j < 32; j++)
        coeff[j] = (int)(j % 7) - 3;
    t = ms();
    float total = 0;
    for (unsigned k = 0; k < 256; k++) {
        signal[k] = (float)(k % 17);
        for (unsigned i = 0; i < 992; i++) {
            float a = 0;
            for (unsigned j = 0; j < 32; j++)
                a += signal[i + j] * coeff[j];
            total += a;
        }
    }
    result = (uint32_t)(int32_t)total;
    value("8.13M FIR MAC (ms) ", ms() - t);
    value("FIR checksum ", result);
    t = ms();
    for (unsigned k = 0; k < 64; k++)
        for (unsigned i = 0; i < 262144; i++)
            data[i] = (data[i] + i) ^ k;
    uint32_t elapsed = ms() - t;
    x = 0;
    for (unsigned i = 0; i < 262144; i++)
        x += data[i];
    value("128 MiB read+write (ms) ", elapsed);
    value("memory checksum ", x);
    done();
}
#ifdef KC_BENCH_NATIVE
int main(void) {
    kc_main();
    return 0;
}
#endif
