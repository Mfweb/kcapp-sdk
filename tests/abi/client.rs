// Copyright (c) 2026 Mfweb
// SPDX-License-Identifier: MIT

#![no_std]
use kcapp as k;
#[unsafe(no_mangle)]
pub extern "C" fn kc_main() {
    let mut info = k::Info::default();
    let mut key = k::Key::default();
    let mut ms = 0;
    let mut rows = [k::Aircraft::default(); 2];
    let mut fix = k::Fix::default();
    let mut text = [0; 8];
    let rx = k::Rx {
        center: 5500000000,
        span: 100000,
        port: 2,
        demod: 1,
        lowpass: 7000,
        rbw: 2000,
        bandwidth: 12000,
    };
    let mut p = k::PixelPacket {
        rect: k::Rect {
            x: 3,
            y: 5,
            w: 2,
            h: 1,
        },
        data: [0; (k::PACKET_MAX - 8) / 2],
    };
    p.data[..2].copy_from_slice(&[0xf800, 31]);
    let mut f = k::FFTFrame {
        header: k::Spectrum::default(),
        bins: [0.; 4096],
    };
    let mut q = k::IQFrame {
        header: k::Block::default(),
        samples: [[0; 2]; 2000],
    };
    let mut a = k::AudioFrame {
        header: k::Block::default(),
        samples: [0.; 2000],
    };
    assert!(
        k::info(&mut info) == 16
            && info.board == 6
            && k::millis(&mut ms) == 4
            && ms == 0xfffffff1
            && k::key(&mut key) == 8
            && key.delta == -3
            && k::console("SDK ✓") == 0
            && k::screen(1) == 0
            && k::pixels(&p) == 0
            && k::configure(&rx) == 0
            && k::stop() == 0
            && k::fft(&mut f) == 28
            && f.bins[0] == -73.5
            && k::iq(&mut q) == 32
            && k::wait_iq(&mut q) == 32
            && q.samples[0][1] == -1234567
            && k::audio(&mut a) == 28
            && a.samples[0] == 0.5
            && k::adsb(&mut rows) == 16
            && rows[0].longitude_e5 == -123456
            && k::gps(&mut fix) == 16
            && fix.pdop_centi == 321
            && k::demod_text(&mut text) == 1
            && text[0] == b'D'
    );
    let src = k::Source {
        hz: 5000000000,
        dbm: -80,
        ..Default::default()
    };
    let mut st = k::SourceStatus::default();
    let mut fm = k::FmData {
        source: 0,
        deviation: 0,
        gain_percent: 0,
        bitrate: 0,
        sstv_mode: 0,
        callsign: [0; 16],
        destination: [0; 16],
        path: [0; 80],
        information: [0; 257],
        reserved: [0; 3],
    };
    fm.information[0] = b'A';
    let mut pcm = [0.25];
    assert!(
        k::configure_source(&src) == 0
            && k::source_status(&mut st) == 32
            && st.flags == 5
            && k::source_output(true) == 0
            && k::source_stop() == 0
            && k::source_iq_slice(&k::Slice {
                start_cs: 0,
                end_cs: 50
            }) == 0
            && k::source_fm_data(&fm) == 0
            && k::sound_open(k::BOARD_MIC) == 0
            && k::speaker_write(&pcm) == 0
            && k::mic_read(&mut pcm) == 4
            && pcm[0] == -0.125
            && k::sound_close() == 0
            && k::sound_drain() == 0
    );
    let mut iq_file = k::IqFile {
        slice: k::Slice {
            start_cs: 0,
            end_cs: 0,
        },
        asset: [0; 48],
    };
    let mut fm_file = k::FmFile { fm, asset: [0; 48] };
    iq_file.asset[0] = b'A';
    fm_file.asset[0] = b'B';
    assert_eq!(k::source_iq_file(&iq_file), 0);
    assert_eq!(k::source_fm_file(&fm_file), 0);
    let mut sen = k::Sensors::default();
    let mut wt = k::WallTime::default();
    let mut entries = [k::StoreEntry::default(); 2];
    let mut wpkt = k::StoreWritePacket {
        header: k::StoreWriteHeader {
            name: [0; k::STORE_NAME_MAX],
            offset: 0,
            size: 3,
            flags: k::STORE_WRITE_TRUNC,
            reserved: 0,
        },
        data: [0; k::STORE_CHUNK_MAX],
    };
    wpkt.header.name[..7].copy_from_slice(b"cfg.bin");
    wpkt.data[..3].copy_from_slice(b"OK!");
    let mut rbuf = [0u8; 64];
    assert!(
        k::sensors(&mut sen) == 72
            && sen.flags == 9
            && sen.heading_deg == 180.5
            && sen.pressure_pa == 101325.0
            && k::walltime(&mut wt) == 24
            && wt.unix_sec == 1764000000
            && wt.tz_offset_sec == 28800
            && k::store_list(&mut entries) == 56
            && entries[0].size == 3
            && k::store_write(&wpkt) == 0
            && k::store_read(&mut rbuf, "cfg.bin", 0, 16) == 3
            && rbuf[0] == b'O'
            && rbuf[2] == b'!'
            && k::store_delete("cfg.bin") == 0
    );
    let mut drm_st = k::DrmStatus::default();
    let mut drm_svcs = [k::DrmService::default(); 2];
    let mut drm_txt = k::DrmText::default();
    let drm_cfg = k::DrmConfig {
        mask: k::DRM_CFG_SERVICE | k::DRM_CFG_PROFILE | k::DRM_CFG_STEREO | k::DRM_CFG_IQ_INVERT,
        service_index: 1,
        profile_mode: k::DRM_PROFILE_DRM30_20K,
        stereo_enable: 1,
        iq_invert_mode: k::DRM_IQ_INVERT,
    };
    assert!(
        k::drm_status(&mut drm_st) == 88
            && drm_st.state == 3
            && drm_st.lock_flags == 63
            && drm_st.snr_db_x10 == 195
            && drm_st.cfo_hz_x10 == -125
            && drm_st.tuned_hz == 9650000
            && k::drm_services(&mut drm_svcs) == 52
            && drm_svcs[0].service_id == 0x123456
            && drm_svcs[0].bitrate_100bps == 212
            && drm_svcs[0].label[0] == b'C'
            && k::drm_text(&mut drm_txt) == 140
            && drm_txt.text_rev == 4
            && drm_txt.flags == 1
            && drm_txt.text[0] == b'D'
            && k::drm_config(&drm_cfg) == 0
    );
    let mut caps = k::Caps::default();
    let mut txiq = k::TxIqPacket {
        header: k::TxIqHeader {
            sample_rate_hz: 250000,
            count: 2,
            flags: k::TX_IQ_FLAG_LOOP | k::TX_IQ_FLAG_RESET,
            reserved: 0,
        },
        samples: [[0; 2]; k::TX_IQ_MAX_SAMPLES],
    };
    txiq.samples[0] = [16384, -8192];
    txiq.samples[1] = [-16384, 8192];
    assert!(
        k::caps(&mut caps) == 96
            && caps.rx_port_mask == 3
            && caps.tx_port_mask == 3
            && caps.flags == 31
            && caps.tx_iq_max_samples == 4096
            && caps.rx_max_hz[1] == 18600000000
            && caps.dual_tx_min_hz == 1000000001
            && caps.dual_tx_max_hz == 6000000000
            && k::tx_iq_write(&txiq) == 2
    );
    let mut mc = k::ModemCaps::default();
    let cfg = k::ModemRx {
        mode: k::MODEM_4FSK,
        baud: 5000,
        flags: 0,
        low: -20,
        high: 600,
    };
    let mut batch = k::ModemBatch {
        header: k::ModemHeader::default(),
        words: [0; 256],
    };
    assert!(
        k::modem_caps(&mut mc) == 16
            && mc.clock_hz == 40000000
            && k::modem_config(&cfg) == 0
            && k::modem_read(&mut batch) == 36
            && batch.header.count == 2
            && batch.words[0] == 0
            && batch.words[1] == 0x80000001
            && k::modem_load(&[0, u32::MAX]) == 0
            && k::modem_load(&[]) == -22
    );
    let mut ks = k::KeyState::default();
    assert!(
        k::key_config(k::KEY_CFG_RELEASE) == 0
            && k::key_state(&mut ks) == 24
            && ks.is_held(0x8004)
            && ks.is_held(k::KEY_CODE_PTT)
            && ks.ptt == 1
            && ks.flags == k::KEY_CFG_RELEASE
    );
    k::exit()
}
#[panic_handler]
fn panic(_: &core::panic::PanicInfo) -> ! {
    core::arch::wasm32::unreachable()
}
