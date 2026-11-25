/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

#ifndef KCAPP_LVGL_H
#define KCAPP_LVGL_H
/* Guest-side LVGL 9 driver. Configure a partial RGB565 display and supply LVGL's tick. */
#include "kcapp.h"
#include "lvgl.h"
#include <string.h>
static inline void kc_lvgl_flush(lv_display_t *display, const lv_area_t *area, uint8_t *pixels) {
    static struct {
        kc_app_rect rect;
        uint16_t data[KC_WIDTH * 8];
    } batch;
    unsigned w = (unsigned)(area->x2 - area->x1 + 1), h = (unsigned)(area->y2 - area->y1 + 1);
    if (w && h && area->x1 >= 0 && area->y1 >= 0 && area->x2 < KC_WIDTH && area->y2 < KC_HEIGHT) {
        uint32_t stride = lv_draw_buf_width_to_stride(w, LV_COLOR_FORMAT_RGB565);
        for (unsigned y = 0; y < h;) {
            unsigned n = h - y > 8 ? 8 : h - y;
            batch.rect = (kc_app_rect){(uint16_t)area->x1, (uint16_t)(area->y1 + y), (uint16_t)w,
                                       (uint16_t)n};
            for (unsigned i = 0; i < n; i++)
                memcpy(batch.data + i * w, pixels + (i + y) * stride, w * 2);
            if (kc_call(KC_PIXELS, &batch, sizeof(kc_app_rect) + w * n * 2) < 0)
                break;
            y += n;
        }
    }
    lv_display_flush_ready(display);
}
static inline int kc_lvgl_attach(lv_display_t *display, void *draw_buffer, uint32_t bytes) {
    uint32_t mode = 1;
    int rc = kc_call(KC_SCREEN, &mode, sizeof(mode));
    if (rc < 0)
        return rc;
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, draw_buffer, NULL, bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, kc_lvgl_flush);
    return 0;
}
#endif
