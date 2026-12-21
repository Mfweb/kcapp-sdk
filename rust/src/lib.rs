// Copyright (c) 2026 Mfweb
// SPDX-License-Identifier: MIT

#![no_std]
//! KC908 ABI 1. Reads return a byte count or negative errno. Use header.count
//! to select the valid samples after a successful frame read.
use core::{mem::size_of, ptr};

pub const WIDTH: usize = 800;
pub const HEIGHT: usize = 454;
pub const AGAIN: i32 = -11;
pub const PACKET_MAX: usize = 32768;

pub const KEY_MASK_EVENT: u32 = 0xf000;
pub const KEY_MASK_CODE: u32 = 0x00ff;
pub const KEY_EV_PRESS: u32 = 0x8000;
pub const KEY_EV_LONG: u32 = 0x4000;
pub const KEY_EV_REPEAT: u32 = 0x2000;
pub const KEY_EV_RELEASE: u32 = 0x1000;
pub const KEY_CODE_PTT: u32 = 0x0044;
pub const KEY_CFG_RELEASE: u32 = 1;
#[link(wasm_import_module = "kc")]
unsafe extern "C" {
    fn call(op: i32, data: *mut u8, size: u32) -> i32;
}
#[repr(C)]
#[derive(Default, Copy, Clone)]
pub struct Info {
    pub abi: u32,
    pub width: u32,
    pub height: u32,
    pub board: u32,
}
#[repr(C)]
#[derive(Default, Copy, Clone)]
pub struct Key {
    pub code: u32,
    pub delta: i32,
}
#[repr(C)]
#[derive(Default, Copy, Clone)]
pub struct KeyState {
    pub held_lo: u64,
    pub held_hi: u64,
    pub ptt: u32,
    pub flags: u32,
}
impl KeyState {
    pub fn is_held(&self, code: u32) -> bool {
        let base = code & KEY_MASK_CODE;
        if base == 0 || base >= 128 {
            return false;
        }
        if base < 64 {
            ((self.held_lo >> base) & 1) != 0
        } else {
            ((self.held_hi >> (base - 64)) & 1) != 0
        }
    }
}
#[repr(C)]
#[derive(Default, Copy, Clone)]
pub struct Rx {
    pub center: u64,
    pub span: u32,
    pub port: u32,
    pub demod: u32,
    pub lowpass: u32,
    pub rbw: u32,
    pub bandwidth: u32,
}
#[repr(C)]
#[derive(Default, Copy, Clone)]
pub struct Rect {
    pub x: u16,
    pub y: u16,
    pub w: u16,
    pub h: u16,
}
#[repr(C)]
#[derive(Default, Copy, Clone)]
pub struct Block {
    pub sequence: u32,
    pub rate: u32,
    pub mode: u32,
    pub count: u32,
    pub center: u64,
}
#[repr(C)]
#[derive(Default, Copy, Clone)]
pub struct Spectrum {
    pub sequence: u32,
    pub count: u32,
    pub first_hz: i64,
    pub last_hz: i64,
}
#[repr(C)]
#[derive(Default, Copy, Clone)]
pub struct Aircraft {
    pub icao: u32,
    pub flags: u32,
    pub latitude_e5: i32,
    pub longitude_e5: i32,
}
#[repr(C)]
#[derive(Default, Copy, Clone)]
pub struct Fix {
    pub latitude_e7: i32,
    pub longitude_e7: i32,
    pub msl_cm: i32,
    pub pdop_centi: u16,
    pub used: u8,
    pub flags: u8,
}
#[repr(C)]
pub struct FFTFrame {
    pub header: Spectrum,
    pub bins: [f32; 4096],
}
#[repr(C)]
pub struct IQFrame {
    pub header: Block,
    pub samples: [[i32; 2]; 2000],
}
#[repr(C)]
pub struct DualIQFrame {
    pub header: Block,
    pub samples: [[i32; 4]; 1000],
}
#[repr(C)]
pub struct AudioFrame {
    pub header: Block,
    pub samples: [f32; 2000],
}
#[repr(C)]
pub struct PixelPacket {
    pub rect: Rect,
    pub data: [u16; (PACKET_MAX - 8) / 2],
}
fn read<T>(op: i32, out: &mut T) -> i32 {
    unsafe { call(op, ptr::from_mut(out).cast(), size_of::<T>() as u32) }
}
pub fn info(out: &mut Info) -> i32 {
    read(1, out)
}
pub fn millis(out: &mut u32) -> i32 {
    read(2, out)
}
pub fn key(out: &mut Key) -> i32 {
    read(3, out)
}
pub fn key_config(flags: u32) -> i32 {
    write(50, &flags)
}
pub fn key_state(out: &mut KeyState) -> i32 {
    read(51, out)
}
pub fn fft(out: &mut FFTFrame) -> i32 {
    read(9, out)
}
pub fn iq(out: &mut IQFrame) -> i32 {
    read(10, out)
}
pub fn wait_iq(out: &mut IQFrame) -> i32 {
    read(27, out)
}
pub fn dual_iq(out: &mut DualIQFrame) -> i32 {
    read(10, out)
}
pub fn wait_dual_iq(out: &mut DualIQFrame) -> i32 {
    read(27, out)
}
pub fn audio(out: &mut AudioFrame) -> i32 {
    read(11, out)
}
pub fn gps(out: &mut Fix) -> i32 {
    read(13, out)
}
pub fn console(text: &str) -> i32 {
    unsafe { call(4, text.as_ptr().cast_mut(), text.len() as u32) }
}
pub fn screen(mut mode: u32) -> i32 {
    read(5, &mut mode)
}
pub fn pixels(p: &PixelPacket) -> i32 {
    let n = usize::from(p.rect.w) * usize::from(p.rect.h);
    if n > p.data.len() {
        return -22;
    }
    unsafe {
        call(
            6,
            ptr::from_ref(p).cast::<u8>().cast_mut(),
            (8 + n * 2) as u32,
        )
    }
}
pub fn configure(rx: &Rx) -> i32 {
    unsafe {
        call(
            7,
            ptr::from_ref(rx).cast::<u8>().cast_mut(),
            size_of::<Rx>() as u32,
        )
    }
}
pub fn stop() -> i32 {
    unsafe { call(8, ptr::null_mut(), 0) }
}
pub fn adsb(out: &mut [Aircraft]) -> i32 {
    if out.len() > PACKET_MAX / size_of::<Aircraft>() {
        return -22;
    }
    unsafe {
        call(
            12,
            out.as_mut_ptr().cast(),
            core::mem::size_of_val(out) as u32,
        )
    }
}
#[repr(C)]
#[derive(Default)]
pub struct Source {
    pub hz: u64,
    pub dbm: i32,
    pub port: u32,
    pub modulation: u32,
    pub tone_hz: u32,
    pub mod_value: u32,
    pub iq_swap: u32,
}
#[repr(C)]
#[derive(Default)]
pub struct SourceStatus {
    pub hz: u64,
    pub dbm: i32,
    pub max_dbm: i32,
    pub flags: u32,
    pub modulation: u32,
    pub load_percent: u32,
    pub play_percent: u32,
}
#[repr(C)]
pub struct Slice {
    pub start_cs: u32,
    pub end_cs: u32,
}
#[repr(C)]
pub struct FmData {
    pub source: u32,
    pub deviation: u32,
    pub gain_percent: u32,
    pub bitrate: u32,
    pub sstv_mode: u32,
    pub callsign: [u8; 16],
    pub destination: [u8; 16],
    pub path: [u8; 80],
    pub information: [u8; 257],
    pub reserved: [u8; 3],
}
#[repr(C)]
pub struct IqFile {
    pub slice: Slice,
    pub asset: [u8; 48],
}
#[repr(C)]
pub struct FmFile {
    pub fm: FmData,
    pub asset: [u8; 48],
}
pub fn source_iq_file(s: &IqFile) -> i32 {
    write(20, s)
}
pub fn source_fm_file(f: &FmFile) -> i32 {
    write(21, f)
}
pub const SPEAKER: u32 = 1;
pub const BOARD_MIC: u32 = 2;
pub const HAND_MIC: u32 = 3;
pub const SOUND_RATE: u32 = 32000;
fn write<T>(op: i32, val: &T) -> i32 {
    unsafe {
        call(
            op,
            ptr::from_ref(val).cast::<u8>().cast_mut(),
            size_of::<T>() as u32,
        )
    }
}
pub fn configure_source(s: &Source) -> i32 {
    write(16, s)
}
pub fn source_status(s: &mut SourceStatus) -> i32 {
    read(17, s)
}
pub fn source_output(on: bool) -> i32 {
    write(18, &(on as u32))
}
pub fn source_stop() -> i32 {
    unsafe { call(19, ptr::null_mut(), 0) }
}
pub fn source_iq_slice(s: &Slice) -> i32 {
    write(20, s)
}
pub fn source_fm_data(s: &FmData) -> i32 {
    write(21, s)
}
pub fn sound_open(mode: u32) -> i32 {
    write(22, &mode)
}
pub fn speaker_write(p: &[f32]) -> i32 {
    if p.is_empty() || p.len() > 2000 {
        return -22;
    }
    unsafe {
        call(
            23,
            p.as_ptr().cast::<u8>().cast_mut(),
            core::mem::size_of_val(p) as u32,
        )
    }
}
pub fn mic_read(p: &mut [f32]) -> i32 {
    if p.is_empty() || p.len() > 2000 {
        return -22;
    }
    unsafe { call(24, p.as_mut_ptr().cast(), core::mem::size_of_val(p) as u32) }
}
pub fn sound_close() -> i32 {
    unsafe { call(25, ptr::null_mut(), 0) }
}
pub fn sound_drain() -> i32 {
    unsafe { call(26, ptr::null_mut(), 0) }
}
pub fn demod_text(out: &mut [u8]) -> i32 {
    unsafe { call(15, out.as_mut_ptr(), out.len() as u32) }
}
pub const SENSOR_HEADING: u32 = 1;
pub const SENSOR_TILT: u32 = 2;
pub const SENSOR_MAG: u32 = 4;
pub const SENSOR_ENV: u32 = 8;
pub const SENSOR_THERMAL: u32 = 16;

pub const TIME_VALID: u32 = 1;
pub const TIME_TZ_VALID: u32 = 2;
pub const TIME_GPS_LOCKED: u32 = 4;

pub const STORE_NAME_MAX: usize = 48;
pub const STORE_MAX_FILES: usize = 32;
pub const STORE_FILE_MAX: usize = 262144;
pub const STORE_QUOTA_MAX: usize = 2097152;
pub const STORE_CHUNK_MAX: usize = 16384;
pub const STORE_WRITE_TRUNC: u32 = 1;
pub const STORE_WRITE_APPEND: u32 = 2;

pub const DEMOD_DRM: u32 = 19;
pub const DRM_MAX_SERVICES: usize = 4;
pub const DRM_LABEL_MAX: usize = 40;
pub const DRM_TEXT_MAX: usize = 132;
pub const DRM_ACTIVE_NONE: u8 = 0xff;
pub const DRM_SNR_INVALID: i16 = -32768;
pub const DRM_LOCK_TIME: u8 = 1;
pub const DRM_LOCK_FRAME: u8 = 2;
pub const DRM_LOCK_FAC: u8 = 4;
pub const DRM_LOCK_SDC: u8 = 8;
pub const DRM_LOCK_MSC: u8 = 16;
pub const DRM_LOCK_AUDIO: u8 = 32;
pub const DRM_LOCK_MUTED_CRC: u8 = 64;
pub const DRM_LOCK_OVERLOAD: u8 = 128;
pub const DRM_PROFILE_AUTO: u8 = 0;
pub const DRM_PROFILE_DRM30_10K: u8 = 1;
pub const DRM_PROFILE_DRM30_20K: u8 = 2;
pub const DRM_PROFILE_DRMP_100K: u8 = 3;
pub const DRM_IQ_AUTO: u8 = 0;
pub const DRM_IQ_NORMAL: u8 = 1;
pub const DRM_IQ_INVERT: u8 = 2;
pub const DRM_SVC_AUDIO: u8 = 1;
pub const DRM_SVC_DATA: u8 = 2;
pub const DRM_SVC_HAS_TEXT: u8 = 4;
pub const DRM_SVC_STEREO: u8 = 8;
pub const DRM_TEXT_VALID: u8 = 1;
pub const DRM_CFG_SERVICE: u32 = 1;
pub const DRM_CFG_PROFILE: u32 = 2;
pub const DRM_CFG_STEREO: u32 = 4;
pub const DRM_CFG_IQ_INVERT: u32 = 8;
pub const DRM_CFG_RESET: u32 = 16;

#[repr(C)]
#[derive(Default, Copy, Clone)]
pub struct Sensors {
    pub flags: u32,
    pub attitude_age_ms: u32,
    pub env_age_ms: u32,
    pub reserved: u32,
    pub heading_deg: f32,
    pub pitch_deg: f32,
    pub roll_deg: f32,
    pub pressure_pa: f32,
    pub altitude_m: f32,
    pub env_temp_c: f32,
    pub cpu_temp_c: f32,
    pub rfic_temp_c: f32,
    pub accel_g: [f32; 3],
    pub mag_ut: [f32; 3],
}
#[repr(C)]
#[derive(Default, Copy, Clone)]
pub struct WallTime {
    pub unix_sec: i64,
    pub nsec: u32,
    pub tz_offset_sec: i32,
    pub flags: u32,
    pub reserved: u32,
}
#[repr(C)]
#[derive(Copy, Clone)]
pub struct StoreEntry {
    pub name: [u8; STORE_NAME_MAX],
    pub size: u32,
    pub mtime_sec: u32,
}
impl Default for StoreEntry {
    fn default() -> Self {
        Self {
            name: [0; STORE_NAME_MAX],
            size: 0,
            mtime_sec: 0,
        }
    }
}
#[repr(C)]
#[derive(Copy, Clone)]
pub struct StoreReadRequest {
    pub name: [u8; STORE_NAME_MAX],
    pub offset: u32,
    pub max_bytes: u32,
}
#[repr(C)]
#[derive(Copy, Clone)]
pub struct StoreWriteHeader {
    pub name: [u8; STORE_NAME_MAX],
    pub offset: u32,
    pub size: u32,
    pub flags: u32,
    pub reserved: u32,
}
#[repr(C)]
pub struct StoreWritePacket {
    pub header: StoreWriteHeader,
    pub data: [u8; STORE_CHUNK_MAX],
}
pub fn sensors(out: &mut Sensors) -> i32 {
    read(28, out)
}
pub fn walltime(out: &mut WallTime) -> i32 {
    read(29, out)
}
pub fn store_list(out: &mut [StoreEntry]) -> i32 {
    if out.len() > STORE_MAX_FILES {
        return -22;
    }
    unsafe {
        call(
            30,
            out.as_mut_ptr().cast(),
            core::mem::size_of_val(out) as u32,
        )
    }
}
pub fn store_read(buf: &mut [u8], name: &str, offset: u32, max_bytes: u32) -> i32 {
    let nb = name.as_bytes();
    if nb.is_empty() || nb.len() >= STORE_NAME_MAX || (max_bytes as usize) > STORE_CHUNK_MAX {
        return -22;
    }
    let req_size = size_of::<StoreReadRequest>();
    let cap = if (max_bytes as usize) < req_size {
        req_size
    } else {
        max_bytes as usize
    };
    if buf.len() < cap {
        return -22;
    }
    let mut req = StoreReadRequest {
        name: [0; STORE_NAME_MAX],
        offset,
        max_bytes,
    };
    req.name[..nb.len()].copy_from_slice(nb);
    unsafe {
        ptr::write_unaligned(buf.as_mut_ptr().cast::<StoreReadRequest>(), req);
        call(31, buf.as_mut_ptr(), cap as u32)
    }
}
pub fn store_write(packet: &StoreWritePacket) -> i32 {
    if (packet.header.size as usize) > STORE_CHUNK_MAX {
        return -22;
    }
    unsafe {
        call(
            32,
            ptr::from_ref(packet).cast::<u8>().cast_mut(),
            (size_of::<StoreWriteHeader>() + packet.header.size as usize) as u32,
        )
    }
}
pub fn store_delete(name: &str) -> i32 {
    let nb = name.as_bytes();
    if nb.is_empty() || nb.len() >= STORE_NAME_MAX {
        return -22;
    }
    let mut buf = [0u8; STORE_NAME_MAX];
    buf[..nb.len()].copy_from_slice(nb);
    unsafe { call(33, buf.as_mut_ptr(), STORE_NAME_MAX as u32) }
}
#[repr(C)]
#[derive(Default, Copy, Clone)]
pub struct DrmStatus {
    pub state: u8,
    pub lock_flags: u8,
    pub robustness_mode: u8,
    pub spectrum_occ: u8,
    pub interleaver: u8,
    pub sdc_qam: u8,
    pub msc_qam: u8,
    pub protection_a: u8,
    pub protection_b: u8,
    pub profile_mode: u8,
    pub service_count: u8,
    pub active_service: u8,
    pub audio_codec: u8,
    pub audio_channels: u8,
    pub stereo: u8,
    pub iq_invert: u8,
    pub audio_rate_hz: u16,
    pub audio_bitrate_100bps: u16,
    pub snr_db_x10: i16,
    pub doppler_hz_x10: i16,
    pub cfo_hz_x10: i32,
    pub sro_ppm_x10: i32,
    pub iq_sample_rate_hz: u32,
    pub services_rev: u32,
    pub text_rev: u32,
    pub fac_ok: u32,
    pub fac_err: u32,
    pub sdc_ok: u32,
    pub sdc_err: u32,
    pub msc_ok: u32,
    pub msc_err: u32,
    pub audio_frames_ok: u32,
    pub audio_underruns: u32,
    pub iq_overruns: u32,
    pub tuned_hz: u64,
}
#[repr(C)]
#[derive(Copy, Clone)]
pub struct DrmService {
    pub service_id: u32,
    pub flags: u8,
    pub codec: u8,
    pub language: u8,
    pub pty: u8,
    pub bitrate_100bps: u16,
    pub reserved: u16,
    pub label: [u8; DRM_LABEL_MAX],
}
impl Default for DrmService {
    fn default() -> Self {
        Self {
            service_id: 0,
            flags: 0,
            codec: 0,
            language: 0,
            pty: 0,
            bitrate_100bps: 0,
            reserved: 0,
            label: [0; DRM_LABEL_MAX],
        }
    }
}
#[repr(C)]
#[derive(Copy, Clone)]
pub struct DrmText {
    pub text_rev: u32,
    pub service_index: u8,
    pub flags: u8,
    pub reserved: [u8; 2],
    pub text: [u8; DRM_TEXT_MAX],
}
impl Default for DrmText {
    fn default() -> Self {
        Self {
            text_rev: 0,
            service_index: 0,
            flags: 0,
            reserved: [0; 2],
            text: [0; DRM_TEXT_MAX],
        }
    }
}
#[repr(C)]
#[derive(Default, Copy, Clone)]
pub struct DrmConfig {
    pub mask: u32,
    pub service_index: u8,
    pub profile_mode: u8,
    pub stereo_enable: u8,
    pub iq_invert_mode: u8,
}
pub fn drm_status(out: &mut DrmStatus) -> i32 {
    read(34, out)
}
pub fn drm_services(out: &mut [DrmService]) -> i32 {
    if out.len() > DRM_MAX_SERVICES {
        return -22;
    }
    unsafe {
        call(
            35,
            out.as_mut_ptr().cast(),
            core::mem::size_of_val(out) as u32,
        )
    }
}
pub fn drm_text(out: &mut DrmText) -> i32 {
    read(36, out)
}
pub fn drm_config(cfg: &DrmConfig) -> i32 {
    write(37, cfg)
}
pub const PORT_P1: u32 = 1;
pub const PORT_P2: u32 = 2;
pub const PORT_BOTH: u32 = 3;

pub const MOD_CW: u32 = 0;
pub const MOD_AM: u32 = 1;
pub const MOD_FM: u32 = 2;
pub const MOD_PM: u32 = 3;
pub const MOD_IQ_FILE: u32 = 4;
pub const MOD_TX_IQ: u32 = 5;

pub const SRC_READY: u32 = 1;
pub const SRC_BUSY: u32 = 2;
pub const SRC_OUTPUT: u32 = 4;
pub const SRC_IQ_LOADED: u32 = 8;
pub const SRC_CALIBRATED: u32 = 16;
pub const SRC_ERROR: u32 = 32;
pub const SRC_DUPLEX: u32 = 64;
pub const SRC_DUAL_PORT: u32 = 128;

pub const CAP_DUPLEX: u32 = 1;
pub const CAP_DUAL_RX: u32 = 2;
pub const CAP_DUAL_TX: u32 = 4;
pub const CAP_BIDIRECTIONAL: u32 = 8;
pub const CAP_TX_IQ: u32 = 16;
pub const CAP_HW_GPS_BLOCKS_P1: u32 = 32;
pub const CAP_SHARED_LOW_LO: u32 = 64;

pub const TX_IQ_MIN_RATE: u32 = 10000;
pub const TX_IQ_MAX_RATE: u32 = 2500000;
pub const TX_IQ_MAX_SAMPLES: usize = 4096;
pub const TX_IQ_FLAG_LOOP: u32 = 1;
pub const TX_IQ_FLAG_RESET: u32 = 2;

#[repr(C)]
#[derive(Default, Copy, Clone)]
pub struct Caps {
    pub rx_port_mask: u32,
    pub tx_port_mask: u32,
    pub flags: u32,
    pub tx_iq_max_samples: u32,
    pub rx_min_hz: [u64; 2],
    pub rx_max_hz: [u64; 2],
    pub tx_min_hz: [u64; 2],
    pub tx_max_hz: [u64; 2],
    pub dual_tx_min_hz: u64,
    pub dual_tx_max_hz: u64,
}
#[repr(C)]
#[derive(Default, Copy, Clone)]
pub struct TxIqHeader {
    pub sample_rate_hz: u32,
    pub count: u32,
    pub flags: u32,
    pub reserved: u32,
}
#[repr(C)]
pub struct TxIqPacket {
    pub header: TxIqHeader,
    pub samples: [[i16; 2]; TX_IQ_MAX_SAMPLES],
}
pub fn caps(out: &mut Caps) -> i32 {
    read(38, out)
}
pub fn tx_iq_write(packet: &TxIqPacket) -> i32 {
    if (packet.header.count as usize) > TX_IQ_MAX_SAMPLES {
        return -22;
    }
    unsafe {
        call(
            39,
            ptr::from_ref(packet).cast::<u8>().cast_mut(),
            (size_of::<TxIqHeader>() + (packet.header.count as usize) * 4) as u32,
        )
    }
}
pub const MOD_BPSK: u32 = 6;
pub const MOD_DBPSK: u32 = 7;
pub const MODEM_WEAK: u32 = 1;
pub const MODEM_MAX_WORDS: usize = 256;
pub const MODEM_OFF: u32 = 0;
pub const MODEM_OOK: u32 = 1;
pub const MODEM_2FSK: u32 = 2;
pub const MODEM_4FSK: u32 = 3;
pub const MODEM_DBPSK: u32 = 4;
pub const MODEM_DQPSK: u32 = 5;
pub const MODEM_BPSK: u32 = 6;
pub const MODEM_QPSK: u32 = 7;

#[repr(C)]
#[derive(Default, Copy, Clone)]
pub struct ModemCaps {
    pub version: u32,
    pub clock_hz: u32,
    pub rx_mask: u32,
    pub tx_mask: u32,
}
#[repr(C)]
#[derive(Default, Copy, Clone)]
pub struct ModemRx {
    pub mode: u32,
    pub baud: u32,
    pub flags: u32,
    pub low: i32,
    pub high: u32,
}
#[repr(C)]
#[derive(Default, Copy, Clone)]
pub struct ModemHeader {
    pub mode: u32,
    pub baud: u32,
    pub count: u32,
    pub fifo_lost: u32,
    pub ingress_lost: u32,
    pub software_lost: u32,
    pub epoch: u32,
}
#[repr(C)]
pub struct ModemBatch {
    pub header: ModemHeader,
    pub words: [u32; MODEM_MAX_WORDS],
}
pub fn modem_caps(out: &mut ModemCaps) -> i32 {
    read(40, out)
}
pub fn modem_config(cfg: &ModemRx) -> i32 {
    write(41, cfg)
}
pub fn modem_read(out: &mut ModemBatch) -> i32 {
    read(42, out)
}
pub fn modem_load(words: &[u32]) -> i32 {
    if words.is_empty() || words.len() > MODEM_MAX_WORDS {
        return -22;
    }
    unsafe {
        call(
            43,
            words.as_ptr().cast::<u8>().cast_mut(),
            (words.len() * 4) as u32,
        )
    }
}

pub const DEMOD_CAT_ANALOG: u32 = 0;
pub const DEMOD_CAT_VOICE: u32 = 1;
pub const DEMOD_CAT_BROADCAST: u32 = 2;
pub const DEMOD_CAT_NAV: u32 = 3;

pub const DEMOD_FLAG_RUNNING: u32 = 1;
pub const DEMOD_FLAG_DEMOD_OFF: u32 = 2;
pub const DEMOD_FLAG_MUTED: u32 = 4;
pub const DEMOD_FLAG_OVERLAY_OPEN: u32 = 8;
pub const DEMOD_FLAG_SIGNAL_VALID: u32 = 16;
pub const DEMOD_FLAG_TX_DISABLED: u32 = 32;

pub const DEMOD_CFG_BANDWIDTH: u32 = 1;
pub const DEMOD_CFG_SOURCE: u32 = 2;
pub const DEMOD_CFG_STATUS: u32 = 4;
pub const DEMOD_CFG_BW_DISPLAY: u32 = 8;
pub const DEMOD_STATUS_MAX: usize = 96;

pub const MENU_TARGET_MODU: u32 = 0;
pub const MENU_TARGET_AF: u32 = 1;
pub const MENU_MAX_ITEMS: usize = 8;
pub const MENU_MAX_OPTIONS: usize = 12;
pub const MENU_LABEL_MAX: usize = 24;
pub const MENU_VALUE_MAX: usize = 20;
pub const MENU_ITEM_CHOICE: u8 = 0;
pub const MENU_ITEM_ACTION: u8 = 1;
pub const MENU_ITEM_OVERLAY: u8 = 2;
pub const MENU_FLAG_CYCLE: u8 = 1;

pub const OVERLAY_FLAG_VISIBLE: u32 = 1;
pub const OVERLAY_FLAG_UPDATE_ONLY: u32 = 2;
pub const OVERLAY_FLAG_GRAPHICS: u32 = 4;
pub const OVERLAY_TITLE_MAX: usize = 32;
pub const OVERLAY_STATUS_MAX: usize = 48;
pub const OVERLAY_SOFT_MAX: usize = 24;
pub const OVERLAY_TEXT_MAX: usize = 2048;

pub const DEMOD_EVT_MENU: u32 = 1;
pub const DEMOD_EVT_SOFTKEY: u32 = 2;
pub const DEMOD_EVT_OVERLAY: u32 = 3;
pub const DEMOD_EVT_TUNE: u32 = 4;
pub const DEMOD_EVT_TOUCH: u32 = 5;

#[repr(C)]
#[derive(Default, Copy, Clone)]
pub struct DemodState {
    pub center_hz: u64,
    pub demod_hz: u64,
    pub span_hz: u32,
    pub bandwidth_hz: u32,
    pub port: u32,
    pub flags: u32,
    pub signal_dbm_x10: i32,
    pub volume_pct: u32,
    pub overlay_w: u16,
    pub overlay_h: u16,
    pub reserved: u32,
}
#[repr(C)]
#[derive(Copy, Clone)]
pub struct DemodConfig {
    pub mask: u32,
    pub bandwidth_hz: u32,
    pub source_mode: u32,
    pub bw_display: u32,
    pub status_text: [u8; DEMOD_STATUS_MAX],
}
impl Default for DemodConfig {
    fn default() -> Self {
        Self {
            mask: 0,
            bandwidth_hz: 0,
            source_mode: 0,
            bw_display: 0,
            status_text: [0; DEMOD_STATUS_MAX],
        }
    }
}
#[repr(C)]
#[derive(Copy, Clone)]
pub struct MenuItem {
    pub id: u8,
    pub kind: u8,
    pub flags: u8,
    pub option_count: u8,
    pub selected: u8,
    pub reserved: [u8; 3],
    pub label: [u8; MENU_LABEL_MAX],
    pub options: [[u8; MENU_VALUE_MAX]; MENU_MAX_OPTIONS],
}
impl Default for MenuItem {
    fn default() -> Self {
        Self {
            id: 0,
            kind: 0,
            flags: 0,
            option_count: 0,
            selected: 0,
            reserved: [0; 3],
            label: [0; MENU_LABEL_MAX],
            options: [[0; MENU_VALUE_MAX]; MENU_MAX_OPTIONS],
        }
    }
}
#[repr(C)]
#[derive(Copy, Clone)]
pub struct Menu {
    pub target: u32,
    pub count: u32,
    pub items: [MenuItem; MENU_MAX_ITEMS],
}
impl Default for Menu {
    fn default() -> Self {
        Self {
            target: 0,
            count: 0,
            items: [MenuItem::default(); MENU_MAX_ITEMS],
        }
    }
}
#[repr(C)]
#[derive(Copy, Clone)]
pub struct Overlay {
    pub flags: u32,
    pub x: u16,
    pub y: u16,
    pub w: u16,
    pub h: u16,
    pub title: [u8; OVERLAY_TITLE_MAX],
    pub status: [u8; OVERLAY_STATUS_MAX],
    pub soft: [[u8; OVERLAY_SOFT_MAX]; 4],
}
impl Default for Overlay {
    fn default() -> Self {
        Self {
            flags: 0,
            x: 0,
            y: 0,
            w: 0,
            h: 0,
            title: [0; OVERLAY_TITLE_MAX],
            status: [0; OVERLAY_STATUS_MAX],
            soft: [[0; OVERLAY_SOFT_MAX]; 4],
        }
    }
}
#[repr(C)]
#[derive(Default, Copy, Clone)]
pub struct DemodEvent {
    pub kind: u32,
    pub target: u32,
    pub item_id: u32,
    pub value: i32,
    pub extra: i32,
}
pub fn demod_state(out: &mut DemodState) -> i32 {
    read(44, out)
}
pub fn demod_config(cfg: &DemodConfig) -> i32 {
    write(45, cfg)
}
pub fn demod_menu_set(menu: &Menu) -> i32 {
    if (menu.count as usize) > MENU_MAX_ITEMS {
        return -22;
    }
    unsafe {
        call(
            46,
            ptr::from_ref(menu).cast::<u8>().cast_mut(),
            (8 + (menu.count as usize) * size_of::<MenuItem>()) as u32,
        )
    }
}
pub fn demod_overlay(ov: &Overlay) -> i32 {
    write(47, ov)
}
pub fn demod_event(out: &mut DemodEvent) -> i32 {
    read(48, out)
}
pub fn demod_overlay_text(text: &str) -> i32 {
    if text.len() > OVERLAY_TEXT_MAX {
        return -22;
    }
    unsafe { call(49, text.as_ptr().cast_mut(), text.len() as u32) }
}

pub fn exit() -> ! {
    unsafe {
        call(14, ptr::null_mut(), 0);
    }
    core::arch::wasm32::unreachable()
}
