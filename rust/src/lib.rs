#![no_std]
//! KC908 ABI 1. Reads return a byte count or negative errno. Use header.count
//! to select the valid samples after a successful frame read.
use core::{mem::size_of, ptr};

pub const WIDTH: usize = 800;
pub const HEIGHT: usize = 400;
pub const AGAIN: i32 = -11;
pub const PACKET_MAX: usize = 32768;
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
pub fn fft(out: &mut FFTFrame) -> i32 {
    read(9, out)
}
pub fn iq(out: &mut IQFrame) -> i32 {
    read(10, out)
}
pub fn wait_iq(out: &mut IQFrame) -> i32 {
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
pub fn exit() -> ! {
    unsafe {
        call(14, ptr::null_mut(), 0);
    }
    core::arch::wasm32::unreachable()
}
