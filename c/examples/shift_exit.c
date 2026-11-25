/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

/* Exercise the host's physical SHIFT escape while guest code stops calling the API. */
#include "kcapp_client.h"
KC_MAIN void kc_main(void) {
    static const char instructions[] =
        "SHIFT exit test\nHold the physical SHIFT key for five seconds.\n";
    kc_console(instructions, sizeof(instructions) - 1);
    for (;;) {
        __asm__ volatile("" ::: "memory");
    }
}
