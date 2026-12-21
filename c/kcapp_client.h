/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

#ifndef KCAPP_CLIENT_H
#define KCAPP_CLIENT_H
#include "kcapp.h"

typedef struct {
    kc_app_fft header;
    float bins[4096];
} kc_fft_frame;
typedef struct {
    kc_app_block header;
    int32_t samples[2000][2];
} kc_iq_frame;
typedef struct {
    kc_app_block header;
    int32_t samples[1000][4]; /* [P1_I, P1_Q, P2_I, P2_Q] when RX port == KC_PORT_BOTH */
} kc_dual_iq_frame;
typedef struct {
    kc_app_tx_iq header;
    int16_t samples[KC_TX_IQ_MAX_SAMPLES][2];
} kc_tx_iq_packet;
typedef struct {
    kc_app_block header;
    float samples[2000];
} kc_audio_frame;
typedef struct {
    kc_app_rect rect;
    uint16_t data[(KC_PACKET_MAX - 8) / 2];
} kc_pixel_packet;

#ifndef KC_MODEM_CLIENT_DEFINED
#define KC_MODEM_CLIENT_DEFINED
static inline int32_t kc_modem_caps(kc_app_modem_caps *out) {
    return kc_call(KC_MODEM_CAPS, out, sizeof(*out));
}
static inline int32_t kc_modem_config(const kc_app_modem_rx *cfg) {
    return kc_call(KC_MODEM_RX_CONFIG, (void *)cfg, sizeof(*cfg));
}
static inline int32_t kc_modem_read(kc_app_modem_batch *out) {
    return kc_call(KC_MODEM_READ, out, sizeof(*out));
}
static inline int32_t kc_modem_load(const uint32_t *words, uint32_t count) {
    if (!words || !count || count > KC_MODEM_MAX_WORDS)
        return -22;
    return kc_call(KC_MODEM_TX_LOAD, (void *)words, count * 4u);
}
#endif

static inline int32_t kc_info(kc_app_info *out) {
    return kc_call(KC_INFO, out, sizeof(*out));
}
static inline int32_t kc_millis(uint32_t *out) {
    return kc_call(KC_MILLIS, out, sizeof(*out));
}
static inline int32_t kc_key(kc_app_key *out) {
    return kc_call(KC_KEY, out, sizeof(*out));
}
static inline int32_t kc_key_config(uint32_t flags) {
    return kc_call(KC_KEY_CONFIG, &flags, sizeof(flags));
}
static inline int32_t kc_key_state(kc_app_key_state *out) {
    return kc_call(KC_KEY_STATE, out, sizeof(*out));
}
static inline int kc_key_is_held(const kc_app_key_state *st, uint32_t code) {
    uint32_t base = code & KC_KEY_MASK_CODE;
    if (!st || !base || base >= 128u)
        return 0;
    return base < 64u ? (int)((st->held_lo >> base) & 1u)
                      : (int)((st->held_hi >> (base - 64u)) & 1u);
}
static inline int32_t kc_fft(kc_fft_frame *out) {
    return kc_call(KC_FFT, out, sizeof(*out));
}
static inline int32_t kc_iq(kc_iq_frame *out) {
    return kc_call(KC_IQ, out, sizeof(*out));
}
/* Wait up to 250 ms for the next buffered IQ block. */
static inline int32_t kc_iq_wait(kc_iq_frame *out) {
    return kc_call(KC_IQ_WAIT, out, sizeof(*out));
}
static inline int32_t kc_dual_iq(kc_dual_iq_frame *out) {
    return kc_call(KC_IQ, out, sizeof(*out));
}
static inline int32_t kc_dual_iq_wait(kc_dual_iq_frame *out) {
    return kc_call(KC_IQ_WAIT, out, sizeof(*out));
}
static inline int32_t kc_audio(kc_audio_frame *out) {
    return kc_call(KC_AUDIO, out, sizeof(*out));
}
static inline int32_t kc_gps(kc_app_fix *out) {
    return kc_call(KC_GPS, out, sizeof(*out));
}
static inline int32_t kc_console(const char *text, uint32_t bytes) {
    return kc_call(KC_CONSOLE, (void *)text, bytes);
}
static inline int32_t kc_screen(uint32_t mode) {
    return kc_call(KC_SCREEN, &mode, sizeof(mode));
}
static inline int32_t kc_pixels(const kc_pixel_packet *packet) {
    uint32_t n = (uint32_t)packet->rect.w * packet->rect.h;
    if (n > (KC_PACKET_MAX - 8) / 2)
        return -22;
    return kc_call(KC_PIXELS, (void *)packet, 8 + n * 2);
}
static inline int32_t kc_rx_config(const kc_app_rx *rx) {
    return kc_call(KC_RX_CONFIG, (void *)rx, sizeof(*rx));
}
static inline int32_t kc_source_config(const kc_app_source *s) {
    return kc_call(KC_SOURCE_CONFIG, (void *)s, sizeof(*s));
}
static inline int32_t kc_source_status(kc_app_source_status *s) {
    return kc_call(KC_SOURCE_STATUS, s, sizeof(*s));
}
static inline int32_t kc_source_output(uint32_t on) {
    return kc_call(KC_SOURCE_OUTPUT, &on, 4);
}
static inline int32_t kc_source_stop(void) {
    return kc_call(KC_SOURCE_STOP, 0, 0);
}
static inline int32_t kc_source_iq_slice(const kc_app_slice *s) {
    return kc_call(KC_SOURCE_IQ_SLICE, (void *)s, sizeof(*s));
}
static inline int32_t kc_source_fm_data(const kc_app_fm_data *f) {
    return kc_call(KC_SOURCE_FM_DATA, (void *)f, sizeof(*f));
}
static inline int32_t kc_source_iq_file(const kc_app_iq_file *p) {
    return kc_call(KC_SOURCE_IQ_SLICE, (void *)p, sizeof(*p));
}
static inline int32_t kc_source_fm_file(const kc_app_fm_file *p) {
    return kc_call(KC_SOURCE_FM_DATA, (void *)p, sizeof(*p));
}
static inline int32_t kc_sound_open(uint32_t mode) {
    return kc_call(KC_SOUND_OPEN, &mode, 4);
}
static inline int32_t kc_speaker_write(const float *p, uint32_t frames) {
    return frames <= KC_SOUND_MAX_FRAMES ? kc_call(KC_SPEAKER_WRITE, (void *)p, frames * 4) : -22;
}
static inline int32_t kc_mic_read(float *p, uint32_t frames) {
    return frames <= KC_SOUND_MAX_FRAMES ? kc_call(KC_MIC_READ, p, frames * 4) : -22;
}
static inline int32_t kc_sound_close(void) {
    return kc_call(KC_SOUND_CLOSE, 0, 0);
}
static inline int32_t kc_sound_drain(void) {
    return kc_call(KC_SOUND_DRAIN, 0, 0);
}
static inline int32_t kc_rx_stop(void) {
    return kc_call(KC_RX_STOP, (void *)0, 0);
}
static inline int32_t kc_adsb(kc_app_aircraft *rows, uint32_t capacity) {
    if (capacity > KC_PACKET_MAX / sizeof(*rows))
        return -22;
    return kc_call(KC_ADSB, rows, capacity * sizeof(*rows));
}
static inline int32_t kc_demod_text(char *text, uint32_t bytes) {
    return kc_call(KC_DEMOD_TEXT, text, bytes);
}
static inline int32_t kc_sensors(kc_app_sensors *out) {
    return kc_call(KC_SENSORS, out, sizeof(*out));
}
static inline int32_t kc_walltime(kc_app_walltime *out) {
    return kc_call(KC_WALLTIME, out, sizeof(*out));
}
typedef union {
    kc_app_store_read request;
    uint8_t data[KC_STORE_CHUNK_MAX];
} kc_store_read_buf;
typedef struct {
    kc_app_store_write header;
    uint8_t data[KC_STORE_CHUNK_MAX];
} kc_store_write_packet;
static inline int32_t kc_store_list(kc_app_store_entry *entries, uint32_t capacity) {
    if (capacity > KC_STORE_MAX_FILES)
        return -22;
    return kc_call(KC_STORE_LIST, entries, capacity * sizeof(*entries));
}
static inline int32_t kc_store_read(kc_store_read_buf *buf, const char *name, uint32_t offset,
                                    uint32_t max_bytes) {
    if (!buf || !name || max_bytes > KC_STORE_CHUNK_MAX)
        return -22;
    for (uint32_t i = 0; i < KC_STORE_NAME_MAX; i++)
        buf->request.name[i] = 0;
    uint32_t len = 0;
    while (name[len] && len < KC_STORE_NAME_MAX) {
        buf->request.name[len] = name[len];
        len++;
    }
    if (!len || len >= KC_STORE_NAME_MAX)
        return -22;
    buf->request.offset = offset;
    buf->request.max_bytes = max_bytes;
    uint32_t cap = max_bytes < sizeof(kc_app_store_read) ? sizeof(kc_app_store_read) : max_bytes;
    return kc_call(KC_STORE_READ, buf, cap);
}
static inline int32_t kc_store_write(const kc_store_write_packet *packet) {
    if (!packet || packet->header.size > KC_STORE_CHUNK_MAX)
        return -22;
    return kc_call(KC_STORE_WRITE, (void *)packet, sizeof(packet->header) + packet->header.size);
}
static inline int32_t kc_store_delete(const char *name) {
    if (!name)
        return -22;
    char buf[KC_STORE_NAME_MAX];
    for (uint32_t i = 0; i < KC_STORE_NAME_MAX; i++)
        buf[i] = 0;
    uint32_t len = 0;
    while (name[len] && len < KC_STORE_NAME_MAX) {
        buf[len] = name[len];
        len++;
    }
    if (!len || len >= KC_STORE_NAME_MAX)
        return -22;
    return kc_call(KC_STORE_DELETE, buf, sizeof(buf));
}
static inline int32_t kc_drm_status(kc_app_drm_status *out) {
    return kc_call(KC_DRM_STATUS, out, sizeof(*out));
}
static inline int32_t kc_drm_services(kc_app_drm_service *rows, uint32_t capacity) {
    if (capacity > KC_APP_DRM_MAX_SERVICES)
        return -22;
    return kc_call(KC_DRM_SERVICES, rows, capacity * sizeof(*rows));
}
static inline int32_t kc_drm_text(kc_app_drm_text *out) {
    return kc_call(KC_DRM_TEXT, out, sizeof(*out));
}
static inline int32_t kc_drm_config(const kc_app_drm_config *cfg) {
    return kc_call(KC_DRM_CONFIG, (void *)cfg, sizeof(*cfg));
}
static inline int32_t kc_caps(kc_app_caps *out) {
    return kc_call(KC_CAPS, out, sizeof(*out));
}
static inline int32_t kc_tx_iq_write(const kc_tx_iq_packet *packet) {
    if (!packet || packet->header.count > KC_TX_IQ_MAX_SAMPLES)
        return -22;
    return kc_call(KC_TX_IQ_WRITE, (void *)packet,
                   sizeof(packet->header) + packet->header.count * 4u);
}
static inline int32_t kc_demod_state(kc_app_demod_state *out) {
    return kc_call(KC_DEMOD_STATE, out, sizeof(*out));
}
static inline int32_t kc_demod_config(const kc_app_demod_config *cfg) {
    return kc_call(KC_DEMOD_CONFIG, (void *)cfg, sizeof(*cfg));
}
static inline int32_t kc_demod_menu_set(const kc_app_menu *menu) {
    if (!menu || menu->count > KC_MENU_MAX_ITEMS)
        return -22;
    return kc_call(KC_DEMOD_MENU_SET, (void *)menu,
                   8u + menu->count * (uint32_t)sizeof(kc_app_menu_item));
}
static inline int32_t kc_demod_overlay(const kc_app_overlay *ov) {
    return kc_call(KC_DEMOD_OVERLAY, (void *)ov, sizeof(*ov));
}
static inline int32_t kc_demod_event(kc_app_demod_event *out) {
    return kc_call(KC_DEMOD_EVENT, out, sizeof(*out));
}
static inline int32_t kc_demod_overlay_text(const char *text, uint32_t bytes) {
    if (bytes > KC_OVERLAY_TEXT_MAX)
        return -22;
    return kc_call(KC_DEMOD_OVERLAY_TEXT, (void *)text, bytes);
}
#endif
