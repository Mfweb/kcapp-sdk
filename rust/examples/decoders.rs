// Copyright (c) 2026 Mfweb
// SPDX-License-Identifier: MIT

#![no_std]
#![no_main]
use core::fmt::{self, Write};
use kcapp::{self as kc, Aircraft, DrmStatus, Fix, Key, Rx};

struct Console;
impl Write for Console {
    fn write_str(&mut self, s: &str) -> fmt::Result {
        if kc::console(s) == 0 {
            Ok(())
        } else {
            Err(fmt::Error)
        }
    }
}
fn now() -> u32 {
    let mut t = 0;
    kc::millis(&mut t);
    t
}
#[unsafe(no_mangle)]
pub extern "C" fn kc_main() {
    let mut rx = Rx {
        center: 439_000_000,
        span: 200_000,
        port: 2,
        demod: 8,
        ..Rx::default()
    };
    let mut rows = [Aircraft::default(); 50];
    let mut fix = Fix::default();
    let mut drm = DrmStatus::default();
    let mut text = [0u8; 1024];
    for (mode, hz) in [
        (8, 439_000_000),
        (16, 1_090_000_000),
        (17, 1_575_420_000),
        (18, 1_575_420_000),
        (19, 9_650_000),
    ] {
        rx.demod = mode;
        rx.center = hz;
        let mut status = kc::configure(&rx);
        if status == -22 && mode != 18 {
            rx.port = 3 - rx.port;
            status = kc::configure(&rx);
        }
        let _ = writeln!(Console, "mode {} config {}", mode, status);
        if status == 0 && mode != 18 {
            let start = now();
            let result = loop {
                let n = match mode {
                    8 => kc::demod_text(&mut text),
                    16 => kc::adsb(&mut rows),
                    19 => kc::drm_status(&mut drm),
                    _ => kc::gps(&mut fix),
                };
                if n > 0 || (n < 0 && n != kc::AGAIN) || now().wrapping_sub(start) >= 6000 {
                    break n;
                }
            };
            let _ = writeln!(Console, "  result {} bytes", result);
            if mode == 8 && result > 0 {
                if let Ok(s) = core::str::from_utf8(&text[..result as usize]) {
                    let _ = writeln!(Console, "{}", s);
                }
            }
        }
    }
    let _ = writeln!(Console, "Stop {}. ENTER exits.", kc::stop());
    loop {
        let mut key = Key::default();
        if kc::key(&mut key) == 8 && key.code == 0x801f {
            kc::exit()
        }
    }
}
#[panic_handler]
fn panic(_: &core::panic::PanicInfo) -> ! {
    core::arch::wasm32::unreachable()
}
