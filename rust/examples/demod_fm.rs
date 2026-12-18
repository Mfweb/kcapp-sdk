// Copyright (c) 2026 Mfweb
// SPDX-License-Identifier: MIT

#![no_std]
#![no_main]

use core::fmt::{self, Write};
use core::ptr::addr_of_mut;
use kcapp::{
    self as kc, Caps, DemodConfig, DemodEvent, DemodState, IQFrame, Menu, Overlay, PixelPacket,
    Rect, Source,
};

const OV_W: u16 = 520;
const OV_H: u16 = 256;
const BODY_W: usize = (OV_W - 2) as usize; // 518
const BODY_H: usize = (OV_H - 28 - 2) as usize; // 226
const STRIP_H: usize = 30;
const SOUND_MAX_FRAMES: usize = 2000;
const PCM_PENDING_CAP: usize = 4096;

const BW_TABLE: [u32; 4] = [12_000, 50_000, 150_000, 200_000];
const GAIN_TABLE: [f32; 3] = [1.0, 2.0, 4.0];
const SQL_TABLE: [i32; 4] = [-2000, -850, -700, -550]; // dBm x10

static mut IQ_BUF: IQFrame = IQFrame {
    header: kc::Block {
        sequence: 0,
        rate: 0,
        mode: 0,
        count: 0,
        center: 0,
    },
    samples: [[0; 2]; 2000],
};

static mut PIX_PKT: PixelPacket = PixelPacket {
    rect: Rect {
        x: 0,
        y: 0,
        w: 0,
        h: 0,
    },
    data: [0; (kc::PACKET_MAX - 8) / 2],
};

static mut PCM_OUT: [f32; 2000] = [0.0; 2000];
static mut PCM_PENDING: [f32; PCM_PENDING_CAP] = [0.0; PCM_PENDING_CAP];
static mut SCOPE_WAVE: [f32; BODY_W] = [0.0; BODY_W];
static mut MODU_MENU: Menu = Menu {
    target: kc::MENU_TARGET_MODU,
    count: 0,
    items: [kc::MenuItem {
        id: 0,
        kind: 0,
        flags: 0,
        option_count: 0,
        selected: 0,
        reserved: [0; 3],
        label: [0; kc::MENU_LABEL_MAX],
        options: [[0; kc::MENU_VALUE_MAX]; kc::MENU_MAX_OPTIONS],
    }; kc::MENU_MAX_ITEMS],
};
static mut AF_MENU: Menu = Menu {
    target: kc::MENU_TARGET_AF,
    count: 0,
    items: [kc::MenuItem {
        id: 0,
        kind: 0,
        flags: 0,
        option_count: 0,
        selected: 0,
        reserved: [0; 3],
        label: [0; kc::MENU_LABEL_MAX],
        options: [[0; kc::MENU_VALUE_MAX]; kc::MENU_MAX_OPTIONS],
    }; kc::MENU_MAX_ITEMS],
};

struct BufWriter<'a> {
    buf: &'a mut [u8],
    len: usize,
}

impl<'a> BufWriter<'a> {
    fn new(buf: &'a mut [u8]) -> Self {
        Self { buf, len: 0 }
    }
    fn as_str(&self) -> &str {
        core::str::from_utf8(&self.buf[..self.len]).unwrap_or("")
    }
}

impl<'a> Write for BufWriter<'a> {
    fn write_str(&mut self, s: &str) -> fmt::Result {
        let b = s.as_bytes();
        let avail = self.buf.len().saturating_sub(self.len + 1);
        let n = b.len().min(avail);
        self.buf[self.len..self.len + n].copy_from_slice(&b[..n]);
        self.len += n;
        self.buf[self.len] = 0;
        Ok(())
    }
}

fn copy_cstr(dst: &mut [u8], s: &str) {
    dst.fill(0);
    let b = s.as_bytes();
    let n = b.len().min(dst.len().saturating_sub(1));
    dst[..n].copy_from_slice(&b[..n]);
}

#[inline]
fn rgb565(r: u8, g: u8, b: u8) -> u16 {
    (((r as u16) & 0xf8) << 8) | (((g as u16) & 0xfc) << 3) | ((b as u16) >> 3)
}

#[inline]
fn fast_sqrt(x: f32) -> f32 {
    if x <= 0.0 {
        return 0.0;
    }
    // Single Newton-Raphson step from IEEE-754 half-exponent seed is plenty for AM envelope.
    let i = x.to_bits();
    let mut y = f32::from_bits(0x1fbd_1df5 + (i >> 1));
    y = 0.5 * (y + x / y);
    0.5 * (y + x / y)
}

#[inline]
fn fast_atan2(y: f32, x: f32) -> f32 {
    const PI: f32 = core::f32::consts::PI;
    const HALF_PI: f32 = core::f32::consts::FRAC_PI_2;
    let ax = if x < 0.0 { -x } else { x };
    let ay = if y < 0.0 { -y } else { y };
    let mn = if ax < ay { ax } else { ay };
    let mx = if ax > ay { ax } else { ay };
    if mx <= 1e-18 {
        return 0.0;
    }
    let a = mn / mx;
    let s = a * a;
    let mut r = ((-0.046_496_474 * s + 0.159_314_22) * s - 0.327_622_76) * s * a + a;
    if ay > ax {
        r = HALF_PI - r;
    }
    if x < 0.0 {
        r = PI - r;
    }
    if y < 0.0 {
        r = -r;
    }
    r
}

#[inline]
fn soft_limit(x: f32) -> f32 {
    let a = if x < 0.0 { -x } else { x };
    x / (1.0 + a)
}

struct TxProbeResult {
    caps_tx_mask: u32,
    src_cfg: i32,
    src_out: i32,
    src_stop: i32,
    modem_tx: i32,
    all_blocked: bool,
}

fn run_tx_guard_probe() -> TxProbeResult {
    let mut c = Caps::default();
    let _ = kc::caps(&mut c);
    let src = Source {
        hz: 100_000_000,
        dbm: -40,
        port: kc::PORT_P1,
        modulation: kc::MOD_CW,
        ..Source::default()
    };
    let rc_cfg = kc::configure_source(&src);
    let rc_out = kc::source_output(true);
    let rc_stop = kc::source_stop();
    let words = [0x1234_5678u32; 2];
    let rc_modem = kc::modem_load(&words);
    let blocked =
        c.tx_port_mask == 0 && rc_cfg == -1 && rc_out == -1 && rc_stop == -1 && rc_modem == -1;
    TxProbeResult {
        caps_tx_mask: c.tx_port_mask,
        src_cfg: rc_cfg,
        src_out: rc_out,
        src_stop: rc_stop,
        modem_tx: rc_modem,
        all_blocked: blocked,
    }
}

struct AppState {
    detector: usize,   // 0 = FM, 1 = AM
    bw_idx: usize,     // 0..3 -> 12k, 50k, 150k, 200k
    deemph_idx: usize, // 0 = 50us, 1 = 75us, 2 = Off
    gain_idx: usize,   // 0..2 -> 0dB, +6dB, +12dB
    sql_idx: usize,    // 0..3 -> Off, -85, -70, -55 dBm
    hold: bool,
    text_mode: bool,
    overlay_open: bool,
    speaker_open: bool,
    iq_blocks: u32,
    pcm_frames: u32,
    spk_eagain: u32,
    spk_reopens: u32,
    spk_err: i32,
    pending_head: usize,
    pending_len: usize,
    last_rate: u32,
    last_evt_kind: u32,
    last_evt_id: u32,
    last_evt_val: i32,
    last_touch_x: i32,
    last_touch_y: i32,
    prev_i: f32,
    prev_q: f32,
    fm_dc: f32,
    deemph_y: f32,
    am_dc: f32,
    resamp_phase: f32,
    scope_pos: usize,
    audio_rms: f32,
    last_cfg_dbm: i32,
    last_chrome_hz: u64,
    tx_probe: TxProbeResult,
}

fn register_menus(app: &AppState) {
    unsafe {
        let m = &mut *addr_of_mut!(MODU_MENU);
        m.target = kc::MENU_TARGET_MODU;
        m.count = 3;

        m.items[0].id = 1;
        m.items[0].kind = kc::MENU_ITEM_CHOICE;
        m.items[0].flags = 0;
        m.items[0].option_count = 2;
        m.items[0].selected = app.detector as u8;
        copy_cstr(&mut m.items[0].label, "Detector");
        copy_cstr(&mut m.items[0].options[0], "FM");
        copy_cstr(&mut m.items[0].options[1], "AM");

        m.items[1].id = 2;
        m.items[1].kind = kc::MENU_ITEM_CHOICE;
        m.items[1].flags = 0;
        m.items[1].option_count = 4;
        m.items[1].selected = app.bw_idx as u8;
        copy_cstr(&mut m.items[1].label, "IF Width");
        copy_cstr(&mut m.items[1].options[0], "12 kHz");
        copy_cstr(&mut m.items[1].options[1], "50 kHz");
        copy_cstr(&mut m.items[1].options[2], "150 kHz");
        copy_cstr(&mut m.items[1].options[3], "200 kHz");

        m.items[2].id = 3;
        m.items[2].kind = kc::MENU_ITEM_CHOICE;
        m.items[2].flags = 0;
        m.items[2].option_count = 3;
        m.items[2].selected = app.deemph_idx as u8;
        copy_cstr(&mut m.items[2].label, "De-Emph");
        copy_cstr(&mut m.items[2].options[0], "50 us");
        copy_cstr(&mut m.items[2].options[1], "75 us");
        copy_cstr(&mut m.items[2].options[2], "Off");
        let _ = kc::demod_menu_set(m);

        let a = &mut *addr_of_mut!(AF_MENU);
        a.target = kc::MENU_TARGET_AF;
        a.count = 4;

        a.items[0].id = 10;
        a.items[0].kind = kc::MENU_ITEM_CHOICE;
        a.items[0].flags = 0;
        a.items[0].option_count = 3;
        a.items[0].selected = app.gain_idx as u8;
        copy_cstr(&mut a.items[0].label, "Audio Gain");
        copy_cstr(&mut a.items[0].options[0], "0 dB");
        copy_cstr(&mut a.items[0].options[1], "+6 dB");
        copy_cstr(&mut a.items[0].options[2], "+12 dB");

        a.items[1].id = 11;
        a.items[1].kind = kc::MENU_ITEM_CHOICE;
        a.items[1].flags = 0;
        a.items[1].option_count = 4;
        a.items[1].selected = app.sql_idx as u8;
        copy_cstr(&mut a.items[1].label, "Squelch");
        copy_cstr(&mut a.items[1].options[0], "Off");
        copy_cstr(&mut a.items[1].options[1], "-85 dBm");
        copy_cstr(&mut a.items[1].options[2], "-70 dBm");
        copy_cstr(&mut a.items[1].options[3], "-55 dBm");

        a.items[2].id = 12;
        a.items[2].kind = kc::MENU_ITEM_OVERLAY;
        a.items[2].flags = 0;
        a.items[2].option_count = 0;
        a.items[2].selected = 0;
        copy_cstr(&mut a.items[2].label, "Live Scope");

        a.items[3].id = 13;
        a.items[3].kind = kc::MENU_ITEM_ACTION;
        a.items[3].flags = 0;
        a.items[3].option_count = 1;
        a.items[3].selected = 0;
        copy_cstr(&mut a.items[3].label, "TX Guard");
        copy_cstr(
            &mut a.items[3].options[0],
            if app.tx_probe.all_blocked {
                "Blocked"
            } else {
                "Check"
            },
        );
        let _ = kc::demod_menu_set(a);
    }
}

fn apply_config(app: &AppState, st: &DemodState) {
    let mut cfg = DemodConfig::default();
    cfg.mask = kc::DEMOD_CFG_BANDWIDTH | kc::DEMOD_CFG_STATUS | kc::DEMOD_CFG_BW_DISPLAY;
    cfg.bandwidth_hz = BW_TABLE[app.bw_idx];
    cfg.bw_display = 1;
    let mut w = BufWriter::new(&mut cfg.status_text);
    let det = if app.detector == 0 { "FM" } else { "AM" };
    let tx = if app.tx_probe.all_blocked {
        "TX:OFF"
    } else {
        "TX:ERR"
    };
    let dbm_i = st.signal_dbm_x10 / 10;
    let dbm_f = (st.signal_dbm_x10 % 10).abs();
    let _ = write!(
        w,
        "{} {}k {} {}.{}dBm",
        det,
        BW_TABLE[app.bw_idx] / 1000,
        tx,
        dbm_i,
        dbm_f
    );
    let _ = kc::demod_config(&cfg);
}

fn update_overlay_chrome(app: &AppState, st: &DemodState, force_visible: bool) {
    let mut ov = Overlay::default();
    ov.w = OV_W;
    ov.h = OV_H;
    ov.flags = if force_visible {
        kc::OVERLAY_FLAG_VISIBLE
    } else {
        kc::OVERLAY_FLAG_UPDATE_ONLY
    };
    if !app.text_mode {
        ov.flags |= kc::OVERLAY_FLAG_GRAPHICS;
    }
    copy_cstr(&mut ov.title, "FM/AM Custom Demod");
    {
        let mut sw = BufWriter::new(&mut ov.status);
        let mhz = st.demod_hz / 1_000_000;
        let khz = (st.demod_hz % 1_000_000) / 1_000;
        let det = if app.detector == 0 { "FM" } else { "AM" };
        let tx = if app.tx_probe.all_blocked {
            "EPERM"
        } else {
            "ERR"
        };
        let _ = write!(sw, "{}.{:03}M {} TX:{}", mhz, khz, det, tx);
    }
    copy_cstr(&mut ov.soft[0], if app.hold { "Resume" } else { "Hold" });
    copy_cstr(
        &mut ov.soft[1],
        if app.detector == 0 {
            "Mode: FM"
        } else {
            "Mode: AM"
        },
    );
    copy_cstr(&mut ov.soft[2], "TX Test");
    copy_cstr(
        &mut ov.soft[3],
        if app.text_mode { "Scope" } else { "Text" },
    );
    let _ = kc::demod_overlay(&ov);
}

fn render_overlay_text(app: &AppState, st: &DemodState) {
    let mut buf = [0u8; 768];
    let mut w = BufWriter::new(&mut buf);
    let mhz = st.demod_hz / 1_000_000;
    let khz = (st.demod_hz % 1_000_000) / 1_000;
    let det = if app.detector == 0 { "FM" } else { "AM" };
    let de = match app.deemph_idx {
        0 => "50 us",
        1 => "75 us",
        _ => "Off",
    };
    let gain = match app.gain_idx {
        0 => "0 dB",
        1 => "+6 dB",
        _ => "+12 dB",
    };
    let dbm_i = st.signal_dbm_x10 / 10;
    let dbm_f = (st.signal_dbm_x10 % 10).abs();
    let _ = writeln!(
        w,
        "Freq: {}.{:03} MHz (P{})   Sig: {}.{} dBm",
        mhz, khz, st.port, dbm_i, dbm_f
    );
    let _ = writeln!(
        w,
        "Mode: {}   IF BW: {} kHz   IQ Rate: {} Hz",
        det,
        BW_TABLE[app.bw_idx] / 1000,
        app.last_rate
    );
    let _ = writeln!(
        w,
        "De-Emph: {}   Gain: {}   Hold: {}",
        de,
        gain,
        if app.hold { "ON" } else { "OFF" }
    );
    let _ = writeln!(
        w,
        "Stream: {} IQ / {} PCM (Spk={} ag={} ro={} err={})",
        app.iq_blocks,
        app.pcm_frames,
        if app.speaker_open { "ON" } else { "OFF" },
        app.spk_eagain,
        app.spk_reopens,
        app.spk_err
    );
    let _ = writeln!(
        w,
        "TX Guard: {} (tx_mask={} cfg={} out={} stop={} mdm={})",
        if app.tx_probe.all_blocked {
            "PASS"
        } else {
            "FAIL"
        },
        app.tx_probe.caps_tx_mask,
        app.tx_probe.src_cfg,
        app.tx_probe.src_out,
        app.tx_probe.src_stop,
        app.tx_probe.modem_tx
    );
    let _ = write!(
        w,
        "Last Evt: k={} id={} v={}   Touch: ({},{})",
        app.last_evt_kind, app.last_evt_id, app.last_evt_val, app.last_touch_x, app.last_touch_y
    );
    let _ = kc::demod_overlay_text(w.as_str());
}

fn render_overlay_scope(app: &AppState, st: &DemodState) {
    let bg = rgb565(13, 16, 23);
    let grid = rgb565(32, 40, 56);
    let axis = rgb565(58, 72, 96);
    let wave_col = if app.hold {
        rgb565(223, 193, 134)
    } else if app.detector == 0 {
        rgb565(114, 200, 212)
    } else {
        rgb565(155, 203, 159)
    };
    let bar_bg = rgb565(24, 30, 42);
    let bar_fg = if app.tx_probe.all_blocked {
        rgb565(92, 214, 156)
    } else {
        rgb565(237, 121, 130)
    };
    let aud_fg = rgb565(235, 118, 165);

    // Signal level bar (top 18px) and audio RMS bar (bottom 14px), waveform in between.
    let sig_norm = ((st.signal_dbm_x10 + 1300).clamp(0, 1100) as usize * (BODY_W - 24)) / 1100;
    let aud_norm = ((app.audio_rms * 2.5).clamp(0.0, 1.0) * (BODY_W - 24) as f32) as usize;
    let wave_top: usize = 24;
    let wave_bot: usize = BODY_H - 22;
    let wave_mid: usize = (wave_top + wave_bot) / 2;
    let wave_amp: f32 = ((wave_bot - wave_top) / 2 - 4) as f32;

    let mut y0 = 0usize;
    while y0 < BODY_H {
        let h = STRIP_H.min(BODY_H - y0);
        unsafe {
            let pkt = &mut *addr_of_mut!(PIX_PKT);
            pkt.rect = Rect {
                x: 0,
                y: y0 as u16,
                w: BODY_W as u16,
                h: h as u16,
            };
            let px = &mut pkt.data[..BODY_W * h];
            for dy in 0..h {
                let y = y0 + dy;
                let row = &mut px[dy * BODY_W..(dy + 1) * BODY_W];
                if y >= 6 && y < 16 {
                    for x in 0..BODY_W {
                        row[x] = if x >= 12 && x < BODY_W - 12 {
                            if x - 12 < sig_norm {
                                bar_fg
                            } else {
                                bar_bg
                            }
                        } else {
                            bg
                        };
                    }
                } else if y >= BODY_H - 14 && y < BODY_H - 6 {
                    for x in 0..BODY_W {
                        row[x] = if x >= 12 && x < BODY_W - 12 {
                            if x - 12 < aud_norm {
                                aud_fg
                            } else {
                                bar_bg
                            }
                        } else {
                            bg
                        };
                    }
                } else {
                    let is_hgrid = y == wave_mid || y == wave_top || y == wave_bot;
                    let fill = if y == wave_mid {
                        axis
                    } else if is_hgrid {
                        grid
                    } else {
                        bg
                    };
                    row.fill(fill);
                    if y > wave_top && y < wave_bot {
                        let mut gx = 64usize;
                        while gx < BODY_W {
                            row[gx] = grid;
                            gx += 64;
                        }
                    }
                }
            }
            // Plot connected waveform trace inside this strip.
            let wave = &*addr_of_mut!(SCOPE_WAVE);
            let mut prev_y = wave_mid;
            for x in 0..BODY_W {
                let s = wave[x].clamp(-1.0, 1.0);
                let sy = ((wave_mid as f32) - s * wave_amp) as usize;
                let sy = sy.clamp(wave_top, wave_bot);
                let (lo, hi) = if x == 0 {
                    (sy, sy)
                } else if prev_y <= sy {
                    (prev_y, sy)
                } else {
                    (sy, prev_y)
                };
                for yy in lo..=hi {
                    if yy >= y0 && yy < y0 + h {
                        px[(yy - y0) * BODY_W + x] = wave_col;
                    }
                }
                prev_y = sy;
            }
            let _ = kc::pixels(pkt);
        }
        y0 += h;
    }
}

fn queue_pcm(app: &mut AppState, samples: &[f32]) {
    if samples.is_empty() {
        return;
    }
    let n = samples.len().min(PCM_PENDING_CAP);
    let src = &samples[samples.len() - n..];
    // Drop oldest buffered audio if the ring would overflow (e.g. during a retune pause).
    if app.pending_len + n > PCM_PENDING_CAP {
        let drop_n = app.pending_len + n - PCM_PENDING_CAP;
        app.pending_head = (app.pending_head + drop_n) % PCM_PENDING_CAP;
        app.pending_len -= drop_n;
    }
    unsafe {
        let ring = &mut *addr_of_mut!(PCM_PENDING);
        let tail = (app.pending_head + app.pending_len) % PCM_PENDING_CAP;
        let first = n.min(PCM_PENDING_CAP - tail);
        ring[tail..tail + first].copy_from_slice(&src[..first]);
        if first < n {
            ring[..n - first].copy_from_slice(&src[first..]);
        }
    }
    app.pending_len += n;
}

fn flush_speaker(app: &mut AppState) {
    if app.pending_len == 0 {
        return;
    }
    if !app.speaker_open {
        let rc = kc::sound_open(kc::SPEAKER);
        if rc == 0 {
            app.speaker_open = true;
            app.spk_err = 0;
        } else if rc == -16 {
            // Host still holds a stale speaker handle; recover cleanly instead of deadlocking.
            let _ = kc::sound_close();
            if kc::sound_open(kc::SPEAKER) == 0 {
                app.speaker_open = true;
                app.spk_err = 0;
            } else {
                app.spk_err = rc;
                return;
            }
        } else {
            if rc != -11 {
                app.spk_err = rc;
            }
            return;
        }
    }

    while app.pending_len > 0 {
        let max_chunk = SOUND_MAX_FRAMES.min(PCM_PENDING_CAP - app.pending_head);
        let chunk_len = app.pending_len.min(max_chunk);
        let wr = unsafe {
            let ring = &*addr_of_mut!(PCM_PENDING);
            kc::speaker_write(&ring[app.pending_head..app.pending_head + chunk_len])
        };
        if wr >= 0 {
            app.pending_head = (app.pending_head + chunk_len) % PCM_PENDING_CAP;
            app.pending_len -= chunk_len;
            app.pcm_frames = app.pcm_frames.wrapping_add(chunk_len as u32);
        } else if wr == -11 || wr == -105 {
            // -EAGAIN / -ENOBUFS: ring transiently full or retuning; keep handle open and retry.
            app.spk_eagain = app.spk_eagain.wrapping_add(1);
            break;
        } else if wr == -32 || wr == -19 {
            // -EPIPE / -ENODEV: host already closed sound_fd; reopen on next IQ block.
            app.speaker_open = false;
            app.spk_reopens = app.spk_reopens.wrapping_add(1);
            app.spk_err = wr;
            app.pending_head = 0;
            app.pending_len = 0;
            break;
        } else {
            let _ = kc::sound_close();
            app.speaker_open = false;
            app.spk_err = wr;
            app.pending_head = 0;
            app.pending_len = 0;
            break;
        }
    }
}

fn process_iq(app: &mut AppState, st: &DemodState, count: usize, rate: u32) {
    if count == 0 || rate == 0 {
        return;
    }
    app.iq_blocks = app.iq_blocks.wrapping_add(1);
    app.last_rate = rate;

    let muted = (st.flags & kc::DEMOD_FLAG_MUTED) != 0
        || (st.flags & kc::DEMOD_FLAG_DEMOD_OFF) != 0
        || (app.sql_idx > 0
            && (st.flags & kc::DEMOD_FLAG_SIGNAL_VALID) != 0
            && st.signal_dbm_x10 < SQL_TABLE[app.sql_idx]);

    let gain = GAIN_TABLE[app.gain_idx];
    let ratio = (rate as f32) / (kc::SOUND_RATE as f32);
    // Normalize atan2 phase step against half the selected IF bandwidth (e.g. +/-75 kHz for 150k WFM).
    let bw_hz = BW_TABLE[app.bw_idx] as f32;
    let fm_scale = ((rate as f32) / (core::f32::consts::PI * bw_hz)).clamp(0.25, 2.5);
    // 1-pole de-emphasis alpha at 32 kHz audio rate
    let de_alpha = match app.deemph_idx {
        0 => 0.465, // 50 us
        1 => 0.341, // 75 us
        _ => 1.0,   // off
    };

    let mut out_n = 0usize;
    let mut sum_sq = 0.0f32;
    let scale = 1.0f32 / 2147483648.0f32;

    unsafe {
        let iq = &(&(*addr_of_mut!(IQ_BUF)).samples)[..count];
        let pcm = &mut *addr_of_mut!(PCM_OUT);
        let scope = &mut *addr_of_mut!(SCOPE_WAVE);

        let mut acc = 0.0f32;
        let mut acc_n = 0u32;

        for s in iq {
            let fi = (s[0] as f32) * scale;
            let fq = (s[1] as f32) * scale;
            let raw = if app.detector == 0 {
                // Full-range quadrature FM discriminator: atan2(Im(z * conj(z_prev)), Re(z * conj(z_prev))).
                let re = fi * app.prev_i + fq * app.prev_q;
                let im = fq * app.prev_i - fi * app.prev_q;
                app.prev_i = fi;
                app.prev_q = fq;
                fast_atan2(im, re) * fm_scale
            } else {
                // AM envelope with simple 1-pole DC blocker and carrier-normalized AGC.
                let env = fast_sqrt(fi * fi + fq * fq);
                app.am_dc += 0.002 * (env - app.am_dc);
                (env - app.am_dc) / (app.am_dc + 1e-4) * 0.45
            };

            acc += raw;
            acc_n += 1;
            app.resamp_phase += 1.0;

            if app.resamp_phase >= ratio {
                app.resamp_phase -= ratio;
                let mut sample = if acc_n > 0 { acc / (acc_n as f32) } else { 0.0 };
                acc = 0.0;
                acc_n = 0;

                if app.detector == 0 {
                    // Remove any carrier tuning offset DC before de-emphasis and limiting.
                    app.fm_dc += 0.004 * (sample - app.fm_dc);
                    sample -= app.fm_dc;
                    if de_alpha < 1.0 {
                        app.deemph_y += de_alpha * (sample - app.deemph_y);
                        sample = app.deemph_y;
                    }
                }
                sample = soft_limit(sample * gain);
                if muted {
                    sample = 0.0;
                }
                if out_n < pcm.len() {
                    pcm[out_n] = sample;
                    out_n += 1;
                }
                sum_sq += sample * sample;
                if !app.hold {
                    scope[app.scope_pos] = sample;
                    app.scope_pos = (app.scope_pos + 1) % BODY_W;
                }
            }
        }

        if out_n > 0 {
            app.audio_rms = 0.8 * app.audio_rms + 0.2 * fast_sqrt(sum_sq / (out_n as f32));
            queue_pcm(app, &pcm[..out_n]);
            flush_speaker(app);
        }
    }
}

fn handle_events(app: &mut AppState, st: &DemodState) -> bool {
    let mut changed = false;
    let mut ev = DemodEvent::default();
    while kc::demod_event(&mut ev) == core::mem::size_of::<DemodEvent>() as i32 {
        app.last_evt_kind = ev.kind;
        app.last_evt_id = ev.item_id;
        app.last_evt_val = ev.value;
        match ev.kind {
            kc::DEMOD_EVT_MENU => {
                if ev.target == kc::MENU_TARGET_MODU {
                    match ev.item_id {
                        1 => {
                            app.detector = (ev.value as usize).min(1);
                            changed = true;
                        }
                        2 => {
                            app.bw_idx = (ev.value as usize).min(BW_TABLE.len() - 1);
                            changed = true;
                        }
                        3 => {
                            app.deemph_idx = (ev.value as usize).min(2);
                            changed = true;
                        }
                        _ => {}
                    }
                } else if ev.target == kc::MENU_TARGET_AF {
                    match ev.item_id {
                        10 => {
                            app.gain_idx = (ev.value as usize).min(GAIN_TABLE.len() - 1);
                            changed = true;
                        }
                        11 => {
                            app.sql_idx = (ev.value as usize).min(SQL_TABLE.len() - 1);
                            changed = true;
                        }
                        13 => {
                            app.tx_probe = run_tx_guard_probe();
                            changed = true;
                        }
                        _ => {}
                    }
                }
            }
            kc::DEMOD_EVT_SOFTKEY => match ev.item_id {
                0 => {
                    app.hold = !app.hold;
                    changed = true;
                }
                1 => {
                    app.detector ^= 1;
                    register_menus(app);
                    changed = true;
                }
                2 => {
                    app.tx_probe = run_tx_guard_probe();
                    register_menus(app);
                    changed = true;
                }
                3 => {
                    app.text_mode = !app.text_mode;
                    changed = true;
                }
                _ => {}
            },
            kc::DEMOD_EVT_OVERLAY => {
                app.overlay_open = ev.value != 0;
                changed = true;
            }
            kc::DEMOD_EVT_TOUCH => {
                app.last_touch_x = ev.value;
                app.last_touch_y = ev.extra;
                changed = true;
            }
            kc::DEMOD_EVT_TUNE => {
                changed = true;
            }
            _ => {}
        }
    }
    if changed {
        apply_config(app, st);
        update_overlay_chrome(app, st, false);
    }
    changed
}

#[unsafe(no_mangle)]
pub extern "C" fn kc_main() {
    let mut app = AppState {
        detector: 0,
        bw_idx: 2, // 150 kHz WFM default
        deemph_idx: 0,
        gain_idx: 0,
        sql_idx: 0,
        hold: false,
        text_mode: false,
        overlay_open: true,
        speaker_open: false,
        iq_blocks: 0,
        pcm_frames: 0,
        spk_eagain: 0,
        spk_reopens: 0,
        spk_err: 0,
        pending_head: 0,
        pending_len: 0,
        last_rate: 0,
        last_evt_kind: 0,
        last_evt_id: 0,
        last_evt_val: 0,
        last_touch_x: -1,
        last_touch_y: -1,
        prev_i: 0.0,
        prev_q: 0.0,
        fm_dc: 0.0,
        deemph_y: 0.0,
        am_dc: 0.0,
        resamp_phase: 0.0,
        scope_pos: 0,
        audio_rms: 0.0,
        last_cfg_dbm: i32::MIN,
        last_chrome_hz: 0,
        tx_probe: run_tx_guard_probe(),
    };

    let mut st = DemodState::default();
    let _ = kc::demod_state(&mut st);

    apply_config(&app, &st);
    app.last_cfg_dbm = st.signal_dbm_x10;
    app.last_chrome_hz = st.demod_hz;
    register_menus(&app);
    update_overlay_chrome(&app, &st, true);
    app.speaker_open = kc::sound_open(kc::SPEAKER) == 0;

    let mut last_ui_ms: u32 = 0;
    let mut last_cfg_ms: u32 = 0;
    let mut poll_div: u32 = 0;

    loop {
        let n = unsafe { kc::wait_iq(&mut *addr_of_mut!(IQ_BUF)) };
        if n > 0 {
            let (cnt, rate) = unsafe {
                let h = (*addr_of_mut!(IQ_BUF)).header;
                (h.count as usize, h.rate)
            };
            process_iq(&mut app, &st, cnt.min(2000), rate);
        } else if app.pending_len > 0 {
            flush_speaker(&mut app);
        }

        // Poll UI state/events every ~45 ms (4 IQ blocks) or immediately on IQ timeout
        // instead of burning 3 extra synchronous IPC round-trips per 11.4 ms IQ block.
        poll_div = poll_div.wrapping_add(1);
        if n > 0 && (poll_div & 3) != 0 {
            continue;
        }

        let mut now: u32 = 0;
        let _ = kc::millis(&mut now);
        let _ = kc::demod_state(&mut st);
        app.overlay_open = (st.flags & kc::DEMOD_FLAG_OVERLAY_OPEN) != 0;

        let ev_changed = handle_events(&mut app, &st);
        if ev_changed {
            app.last_cfg_dbm = st.signal_dbm_x10;
            app.last_chrome_hz = st.demod_hz;
        }

        if now.wrapping_sub(last_cfg_ms) >= 500 {
            last_cfg_ms = now;
            if st.signal_dbm_x10 != app.last_cfg_dbm {
                app.last_cfg_dbm = st.signal_dbm_x10;
                apply_config(&app, &st);
            }
            if st.demod_hz != app.last_chrome_hz {
                app.last_chrome_hz = st.demod_hz;
                update_overlay_chrome(&app, &st, false);
            }
        }

        let ui_period = if app.text_mode { 200 } else { 150 };
        if app.overlay_open && (now.wrapping_sub(last_ui_ms) >= ui_period || ev_changed) {
            last_ui_ms = now;
            if app.text_mode {
                render_overlay_text(&app, &st);
            } else {
                render_overlay_scope(&app, &st);
            }
        }
    }
}

#[panic_handler]
fn panic(_: &core::panic::PanicInfo) -> ! {
    core::arch::wasm32::unreachable()
}
