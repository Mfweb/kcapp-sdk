/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

#include "kcapp_client.h"
static kc_fft_frame f;
static kc_iq_frame q;
static kc_audio_frame a;
static kc_pixel_packet p = {.rect = {3, 5, 2, 1}, .data = {0xf800, 31}};
KC_MAIN void kc_main(void) {
    kc_app_info info;
    kc_app_key key;
    uint32_t ms;
    kc_app_aircraft rows[2];
    kc_app_fix fix;
    char text[8];
    kc_app_rx rx = {5500000000ull, 100000, 2, 1, 7000, 2000, 12000};
    if (kc_info(&info) != 16 || info.board != 6 || kc_millis(&ms) != 4 || ms != 0xfffffff1 ||
        kc_key(&key) != 8 || key.delta != -3 || kc_console("SDK ✓", 7) || kc_screen(1) ||
        kc_pixels(&p) || kc_rx_config(&rx) || kc_rx_stop() || kc_fft(&f) != 28 ||
        f.bins[0] != -73.5f || kc_iq(&q) != 32 || kc_iq_wait(&q) != 32 || q.samples[0][1] != -1234567 ||
        kc_audio(&a) != 28 || a.samples[0] != 0.5f || kc_adsb(rows, 2) != 16 ||
        rows[0].longitude_e5 != -123456 || kc_gps(&fix) != 16 || fix.pdop_centi != 321 ||
        kc_demod_text(text, 8) != 1 || text[0] != 'D')
        __builtin_trap();
    kc_app_source src = {.hz=5000000000ull,.dbm=-80};
    kc_app_source_status status = {0};
    kc_app_slice slice = {.end_cs=50};
    kc_app_fm_data fm = {.information="A"};
    float sample=.25f;
    if (kc_source_config(&src) || kc_source_status(&status)!=32 || status.flags!=5 ||
        kc_source_output(1) || kc_source_stop() || kc_source_iq_slice(&slice) ||
        kc_source_fm_data(&fm) || kc_sound_open(KC_SOUND_BOARD_MIC) ||
        kc_speaker_write(&sample,1) || kc_mic_read(&sample,1)!=4 || sample!=-.125f ||
        kc_sound_close() || kc_sound_drain()) __builtin_trap();
    kc_app_iq_file iq_file={.asset="A"};
    kc_app_fm_file fm_file={.asset="B"};
    if (kc_source_iq_file(&iq_file) || kc_source_fm_file(&fm_file)) __builtin_trap();
    kc_app_sensors sen = {0};
    kc_app_walltime wt = {0};
    kc_app_store_entry entries[2];
    static kc_store_read_buf rbuf;
    static kc_store_write_packet wpkt = {.header = {.name = "cfg.bin", .size = 3, .flags = KC_STORE_WRITE_TRUNC},
                                         .data = {'O', 'K', '!'}};
    if (kc_sensors(&sen) != 72 || sen.flags != 9 || sen.heading_deg != 180.5f || sen.pressure_pa != 101325.0f ||
        kc_walltime(&wt) != 24 || wt.unix_sec != 1764000000ll || wt.tz_offset_sec != 28800 ||
        kc_store_list(entries, 2) != 56 || entries[0].size != 3 ||
        kc_store_write(&wpkt) != 0 ||
        kc_store_read(&rbuf, "cfg.bin", 0, 16) != 3 || rbuf.data[0] != 'O' || rbuf.data[2] != '!' ||
        kc_store_delete("cfg.bin") != 0)
        __builtin_trap();
    kc_exit();
}
