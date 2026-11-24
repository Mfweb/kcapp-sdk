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
    float samples[2000];
} kc_audio_frame;
typedef struct {
    kc_app_rect rect;
    uint16_t data[(KC_PACKET_MAX - 8) / 2];
} kc_pixel_packet;

static inline int32_t kc_info(kc_app_info *out) {
    return kc_call(KC_INFO, out, sizeof(*out));
}
static inline int32_t kc_millis(uint32_t *out) {
    return kc_call(KC_MILLIS, out, sizeof(*out));
}
static inline int32_t kc_key(kc_app_key *out) {
    return kc_call(KC_KEY, out, sizeof(*out));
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
#endif
