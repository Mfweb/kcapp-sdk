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
        f.bins[0] != -73.5f || kc_iq(&q) != 32 || kc_iq_wait(&q) != 32 ||
        q.samples[0][1] != -1234567 || kc_audio(&a) != 28 || a.samples[0] != 0.5f ||
        kc_adsb(rows, 2) != 16 || rows[0].longitude_e5 != -123456 || kc_gps(&fix) != 16 ||
        fix.pdop_centi != 321 || kc_demod_text(text, 8) != 1 || text[0] != 'D')
        __builtin_trap();
    kc_app_source src = {.hz = 5000000000ull, .dbm = -80};
    kc_app_source_status status = {0};
    kc_app_slice slice = {.end_cs = 50};
    kc_app_fm_data fm = {.information = "A"};
    float sample = .25f;
    if (kc_source_config(&src) || kc_source_status(&status) != 32 || status.flags != 5 ||
        kc_source_output(1) || kc_source_stop() || kc_source_iq_slice(&slice) ||
        kc_source_fm_data(&fm) || kc_sound_open(KC_SOUND_BOARD_MIC) ||
        kc_speaker_write(&sample, 1) || kc_mic_read(&sample, 1) != 4 || sample != -.125f ||
        kc_sound_close() || kc_sound_drain())
        __builtin_trap();
    kc_app_iq_file iq_file = {.asset = "A"};
    kc_app_fm_file fm_file = {.asset = "B"};
    if (kc_source_iq_file(&iq_file) || kc_source_fm_file(&fm_file))
        __builtin_trap();
    kc_app_sensors sen = {0};
    kc_app_walltime wt = {0};
    kc_app_store_entry entries[2];
    static kc_store_read_buf rbuf;
    static kc_store_write_packet wpkt = {
        .header = {.name = "cfg.bin", .size = 3, .flags = KC_STORE_WRITE_TRUNC},
        .data = {'O', 'K', '!'}};
    if (kc_sensors(&sen) != 72 || sen.flags != 9 || sen.heading_deg != 180.5f ||
        sen.pressure_pa != 101325.0f || kc_walltime(&wt) != 24 || wt.unix_sec != 1764000000ll ||
        wt.tz_offset_sec != 28800 || kc_store_list(entries, 2) != 56 || entries[0].size != 3 ||
        kc_store_write(&wpkt) != 0 || kc_store_read(&rbuf, "cfg.bin", 0, 16) != 3 ||
        rbuf.data[0] != 'O' || rbuf.data[2] != '!' || kc_store_delete("cfg.bin") != 0)
        __builtin_trap();
    kc_app_drm_status drm_st = {0};
    kc_app_drm_service drm_svcs[2];
    kc_app_drm_text drm_txt = {0};
    kc_app_drm_config drm_cfg = {
        .mask = KC_APP_DRM_CFG_SERVICE | KC_APP_DRM_CFG_PROFILE | KC_APP_DRM_CFG_STEREO |
                KC_APP_DRM_CFG_IQ_INVERT,
        .service_index = 1,
        .profile_mode = KC_APP_DRM_PROFILE_DRM30_20K,
        .stereo_enable = 1,
        .iq_invert_mode = KC_APP_DRM_IQ_INVERT,
    };
    if (kc_drm_status(&drm_st) != 88 || drm_st.state != 3 || drm_st.lock_flags != 63 ||
        drm_st.snr_db_x10 != 195 || drm_st.cfo_hz_x10 != -125 || drm_st.tuned_hz != 9650000ull ||
        kc_drm_services(drm_svcs, 2) != 52 || drm_svcs[0].service_id != 0x123456u ||
        drm_svcs[0].bitrate_100bps != 212 || drm_svcs[0].label[0] != 'C' ||
        kc_drm_text(&drm_txt) != 140 || drm_txt.text_rev != 4 || drm_txt.flags != 1 ||
        drm_txt.text[0] != 'D' || kc_drm_config(&drm_cfg) != 0)
        __builtin_trap();
    kc_app_caps caps = {0};
    static kc_tx_iq_packet txiq = {
        .header = {.sample_rate_hz = 250000,
                   .count = 2,
                   .flags = KC_TX_IQ_FLAG_LOOP | KC_TX_IQ_FLAG_RESET},
        .samples = {{16384, -8192}, {-16384, 8192}},
    };
    if (kc_caps(&caps) != 96 || caps.rx_port_mask != 3 || caps.tx_port_mask != 3 ||
        caps.flags != 31 || caps.tx_iq_max_samples != 4096 || caps.rx_max_hz[1] != 18600000000ull ||
        caps.dual_tx_min_hz != 1000000001ull || caps.dual_tx_max_hz != 6000000000ull ||
        kc_tx_iq_write(&txiq) != 2)
        __builtin_trap();
    kc_app_modem_caps mc;
    kc_app_modem_rx cfg = {KC_MODEM_4FSK, 5000, 0, -20, 600};
    kc_app_modem_batch batch;
    uint32_t words[] = {0, 0xffffffff};
    if (kc_modem_caps(&mc) != 16 || mc.clock_hz != 40000000 || kc_modem_config(&cfg) ||
        kc_modem_read(&batch) != 36 || batch.header.count != 2 || batch.words[0] ||
        batch.words[1] != 0x80000001u || kc_modem_load(words, 2) || kc_modem_load(words, 0) != -22)
        __builtin_trap();
    kc_app_key_state ks = {0};
    if (kc_key_config(KC_KEY_CFG_RELEASE) != 0 || kc_key_state(&ks) != 24 ||
        !kc_key_is_held(&ks, 0x8004u) || !kc_key_is_held(&ks, KC_KEY_CODE_PTT) || ks.ptt != 1u ||
        ks.flags != KC_KEY_CFG_RELEASE)
        __builtin_trap();
    kc_exit();
}
