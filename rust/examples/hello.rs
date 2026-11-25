// Copyright (c) 2026 Mfweb
// SPDX-License-Identifier: MIT

#![no_std]
#![no_main]

use core::panic::PanicInfo;

#[link(wasm_import_module = "kc")]
unsafe extern "C" {
    fn call(op: i32, data: *mut u8, capacity: u32) -> i32;
}

#[unsafe(no_mangle)]
pub extern "C" fn kc_main() {
    let mut message = *b"Hello from Rust. Press ENTER to exit.\n";
    unsafe { call(4, message.as_mut_ptr(), message.len() as u32) };
    loop {
        let mut key = [0_i32; 2];
        if unsafe { call(3, key.as_mut_ptr().cast(), 8) } == 8 && key[0] == 0x801f {
            unsafe { call(14, core::ptr::null_mut(), 0) };
            return;
        }
    }
}

#[panic_handler]
fn panic(_: &PanicInfo) -> ! {
    core::arch::wasm32::unreachable()
}
