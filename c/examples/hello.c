/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

#include "kcapp.h"

KC_MAIN void kc_main(void) {
    static const char hello[] = "Hello from KC908. Press ENTER to exit.\n";
    kc_call(KC_CONSOLE, (void *)hello, sizeof(hello) - 1);
    for (;;) {
        kc_app_key key;
        if (kc_call(KC_KEY, &key, sizeof(key)) == sizeof(key) && key.code == 0x801f)
            kc_exit();
    }
}
