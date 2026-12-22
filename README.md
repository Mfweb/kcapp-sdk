# KC908 App SDK

> **Branch note (`dev`):** `main` tracks the currently released KTOS firmware. This `dev` branch documents and prepares SDK additions for upcoming firmware releases (some behaviors noted below require unreleased development firmware).

Build an app in C, C++, Go or Rust, copy its WebAssembly module to `apps/` on the SD card, then open **Home → Apps** on the KC908. The SDK provides ABI 1 bindings for the display, keys, receiver, signal source and audio. [简体中文](README.zh-CN.md) · [Device benchmarks](BENCHMARKS.md)

## Build your first app

The C example prints a greeting and exits when you press Enter. Run this from the SDK root with Clang and `wasm-ld` installed.

```sh
clang --target=wasm32-unknown-unknown -Oz -nostdlib -Wl,--no-entry -Ic c/examples/hello.c -o hello.kcapp
```

You can also use `zig cc -target wasm32-freestanding` with the same optimization and linker flags. In your own C or C++ project, add the SDK's `c/` directory to the compiler include path. Include `kcapp_client.h` for typed calls and export your entry point as `KC_MAIN void kc_main(void)`. C++ can use the same headers and a freestanding toolchain. For an LVGL 9 display, use `kcapp_lvgl.h` with a partial RGB565 draw buffer.

**Go.** Install Go, TinyGo and Binaryen. The sample uses a regular `package main`. From the SDK root, build it with the following command.

```sh
(cd go && python build_app.py -o ../display.kcapp ./examples/display)
```

The build helper accepts `--tinygo`. Set `WASMOPT` if `wasm-opt` is outside your PATH. In a separate Go project, require `kc908.dev/kcapp v0.0.0` and replace it with the local SDK's `go/` directory. Reuse buffers in long-running apps, since TinyGo's default allocator for this target retains allocations.

**Rust.** Install `wasm32-unknown-unknown` with rustup. The example uses `#![no_std]` and exports `kc_main`. In your own crate, add a path dependency on the SDK's `rust/` directory.

```sh
rustup target add wasm32-unknown-unknown
(cd rust && RUSTFLAGS='-C target-cpu=mvp' cargo build --release --target wasm32-unknown-unknown --example decoders)
cp rust/target/wasm32-unknown-unknown/release/examples/decoders.wasm decoders.kcapp
```

On PowerShell set `$env:RUSTFLAGS = '-C target-cpu=mvp'` before running Cargo.

## Optional app metadata

A freshly built module can be installed as is. The list uses the filename when there is no display name. It shows the author and version at the right only when supplied. You can set any combination after compiling, in any language.

```sh
python app_name.py hello.kcapp --name "Spectrum Notes" --author "North Lab" --version "1.2.0"
python app_name.py hello.kcapp --version "1.3.0-rc1"
python app_name.py hello.kcapp --author ""
```

Edits preserve omitted fields. An empty string removes that field. Use `-o other.kcapp` to keep the input file, or the original positional form `python app_name.py hello.kcapp "Spectrum Notes"` to change only the name.

| Field | Wasm custom section | Maximum UTF-8 bytes |
|---|---|---:|
| Display name | `kcapp.title` | 95 |
| Author | `kcapp.author` | 63 |
| Version | `kcapp.version` | 31 |
| App type | `kcapp.type` (`app` or `demod`) | 15 |
| Demod category | `kcapp.demod.category` (`analog`, `voice`, `broadcast`, `nav`) | 15 |

A section's payload after its section name is the UTF-8 text, with no trailing NUL. Version is display text and accepts values such as `2026.11` or `v1.0-beta`. The SDK checks lengths, leading/trailing ASCII spaces and control characters. Earlier firmware with display-name support can still read the title. A metadata edit changes the module's content and may trigger compilation on its next launch.

## Using the device

Select an app with the knob, then press Enter or F1. F2 rescans the card. On first launch of an uncached app, the host asks whether to compile optimized native code (cached for future launches) or run directly via the Fast Interpreter. Return from `kc_main` or call the SDK exit function to finish. While the app is running, the entire bottom FN area and F1–F5 keys belong to the app; holding physical Shift for five seconds always forces exit.

| API group | What an app can do |
|---|---|
| System and input | Read the board type, display dimensions, monotonic milliseconds, key codes and signed knob movement. |
| Display | Write UTF-8 console text or submit RGB565 rectangles to an 800 × 454 surface (including the bottom FN bar area). |
| Receiver | Configure tuning, span, bandwidth, port (1=P1, 2=P2, or 3=P1+P2 coherent dual RX with `demod=0` on bidirectional boards) and demodulation (including DRM30/DRM+ `demod=19`). Read FFT bins, integer I/Q pairs (or interleaved `[P1_I,P1_Q,P2_I,P2_Q]` quads), decoded PCM, digital status text, ADS-B targets, GPS fixes and DRM status/services/text/configuration (`KC_DRM_*`) when available. Release the receiver when finished. |
| Signal source & duplex | Query RF port/duplex capabilities (`KC_CAPS`). Configure CW, AM, FM, PM, IQ file, or real-time baseband TX IQ (`KC_MOD_TX_IQ = 5` via `KC_TX_IQ_WRITE` streaming/AWG loop). Supports full-duplex concurrent RX + TX on opposite ports (P1 TX + P2 RX on unidirectional boards; either direction on bidirectional boards), coherent dual-port TX (`port = 3`, 1–6 GHz direct band on bidirectional boards), and concurrent microphone capture (`KC_SOUND_BOARD_MIC` / `KC_SOUND_HAND_MIC`) + live TX IQ (`KC_MOD_TX_IQ`) on custom FPGA firmware. For `KC_SOURCE_FM_DATA`, `bitrate` (`1200`/`9600`) is required only for `TX_APRS` (`source = 1`); non-APRS FM sources accept `bitrate = 0`. |
| Audio | Open the speaker, built-in microphone or hand-mic input. Transfer mono float32 PCM at a nominal 32 kHz, up to 2,000 frames per call. Drain playback before closing. Built-in/hand mic can coexist with live TX IQ (`KC_MOD_TX_IQ`) in either open/start order. |
| Sensors & clock | Read-only magnetic heading, tilt/accelerometer, magnetometer, barometric pressure, altitude, temperatures (`KC_SENSORS`), and UTC wall-clock + timezone offset (`KC_WALLTIME`). |
| Sandboxed storage | Isolated per-app persistent directory `apps/data/<app>/` with flat ASCII leaf names, 256 KiB max per file, 32 files / 2 MiB max per app, atomic writes via `kc_sd_lease` off the UI thread, and zero direct filesystem access in the unprivileged Wasm worker. |
| USB3 debugging | Upload verified WebAssembly v1 `.kcapp` modules (<= 4 MiB), launch/stop inside the standard sandbox, and tail guest `KC_CONSOLE` output (works in graphics mode too) via `ktos-mcp` (`app_upload`, `app_launch`, `app_stop`, `app_console`, or `-app-upload -app-run -app-tail`). |

ABI 1 uses little-endian values. Successful reads return bytes, control calls return zero, and failures return a negative error code. Common results are `-11` for data pending, `-16` for a busy device and `-105` for insufficient buffer space. FFT and the nonblocking IQ read deliver the latest available block. Speaker and microphone share hardware, so close one endpoint before opening another. Named IQ, voice and SSTV assets are single filenames under `apps/assets/`. [C bindings](c/kcapp_client.h) · [Go bindings](go/kcapp.go) · [Rust bindings](rust/src/lib.rs)

For continuous DSP, configure raw IQ and call C `kc_iq_wait`, Go `WaitIQ`, or Rust `wait_iq` in a loop. The first wait subscribes. A wait returns the oldest queued block or sleeps until a block arrives. A wait that times out after about 250 ms returns `-11`. The queue holds 128 blocks and discards the oldest on overflow. Check consecutive sequence numbers (modulo 2³²) for gaps. The block count and sample rate determine the buffered duration. Retuning resets the queue. This call requires firmware with buffered IQ support.

To play a software demodulator live, configure single-port raw IQ (`demod = 0`, `port = 1` or `2`) first, then open the speaker once IQ is arriving. Submit mono PCM at 32 kHz while continuing to consume IQ and retain unwritten audio for retry. On upcoming firmware (`dev` / next release), retuning while staying in single-port raw IQ keeps the companion speaker open transparently: `speaker_write` returns `-11` (`-EAGAIN`) and `sound_drain` returns `0` during the brief retune pause, and playback reopens automatically once IQ resumes (no manual close/reopen needed). Switching to `demod != 0` or `port = 3` while the companion speaker is open returns `-16` (`-EBUSY`); close the speaker first before leaving single-port raw IQ.

For software voice/CTCSS/digital TX on upcoming firmware (`dev` / next release), board mic (`2`) and hand mic (`3`) can run concurrently with live baseband TX IQ (`KC_MOD_TX_IQ = 5`) in either start/stop order, including multiple TX re-keys while the mic remains open. Non-live-IQ transmit modes (CW/AM/FM/PM/IQ file), standalone speaker playback, and full-duplex RX+TX remain mutually exclusive with microphone capture (`-16`). When using `KC_SOURCE_FM_DATA`, `bitrate` (`1200` or `9600`) is validated only for `TX_APRS` (`source = 1`); internal tone, SSTV, mic, and voice WAV sources accept `bitrate = 0`.

## RADIO FPGA modem

These calls need a matching development firmware and RADIO image. ABI 1 calls 1–39 keep their numbers. Query `kc_modem_caps` (40) before use. `clock_hz` is the effective sample clock. Bit *n* in `rx_mask` selects receive mode *n*. Bit *n* in `tx_mask` selects source modulation *n*. These masks describe hardware support. Port availability, calibration, ownership and output permissions still apply.

### Receive

[The passive C example](c/examples/modem_rx.c) prints 64 raw DBPSK decisions. Select a single RX port and configure the tuned receiver with `demod = 1` before calling `kc_modem_config` (41). This borrows the FM frontend. Use `mode = 0` to restore its normal channel filter. Retry `-EAGAIN` during tuning. Set unused fields to zero.

| Mode | Configuration | Raw 32-bit record |
|---|---|---|
| 1 OOK | 24-bit magnitude thresholds, low < high | Previous level in bit 24, saturated run length in bits 23–0 |
| 2 2FSK | Signed 16-bit center in low | Decision in bit 16, signed soft value in bits 15–0 |
| 3 4FSK | Same center, positive 16-bit outer threshold in high | Gray decision in bits 17–16, signed soft value in bits 15–0 |
| 4 DBPSK | Optional `KC_MODEM_WEAK` flag | Bit 26, signed real and imaginary values in bits 25–13 and 12–0 |
| 5 DQPSK | Default flags | Bits 27–26, same soft values as DBPSK |
| 6 BPSK | Optional `KC_MODEM_WEAK` flag | Bit 31, signed I and Q in bits 29–15 and 14–0 |
| 7 QPSK | Default flags | Bits 31–30, same soft values as BPSK |

`kc_modem_read` (42) returns a 28-byte header and up to 256 words. A header alone means the queue is empty. Zero is a valid record. A larger buffer passed to `kc_call(KC_MODEM_READ, ...)` can receive up to 4,096 words. Check `epoch`, `fifo_lost`, `ingress_lost` and `software_lost` on each read. Resynchronize after a change. A saturated FIFO loss count of 16,383 requires restarting the capture. Applications handle framing, carrier ambiguity and error correction.

### Transmit

Configure the existing signal source with `KC_MOD_BPSK` (6) or `KC_MOD_DBPSK` (7), baud in `tone_hz`, and zero in `mod_value` and `iq_swap`. Wait for `KC_SRC_READY`. Call `kc_modem_load(words, count)` (43) with 1–256 complete 32-bit words. The sequence repeats without padding, least significant bit first. Loading leaves RF off. Use the existing authorized `kc_source_output(1)` call to request output, check `kc_source_status` for `KC_SRC_OUTPUT` or errors, and always stop via `kc_source_stop()`. Reload before each start. Use opposite ports for simultaneous receive and transmit.

Both directions use 8 samples per symbol. For OOK, a run of 8 samples is one nominal symbol. Choose 1,000–62,500 Bd with an exact divider `clock_hz / (8 * baud)`. RX requires an even divider from 8 to 16,384. TX requires an integer from 64 to 16,384. At 40 MHz, 5,000 Bd gives 1,000 in each direction. Unsupported rates return `-ERANGE`.

| C / C++ | TinyGo | Rust |
|---|---|---|
| `kc_modem_caps` | `ReadModemCaps` | `modem_caps` |
| `kc_modem_config` | `ModemConfigure` | `modem_config` |
| `kc_modem_read` | `ModemRead` | `modem_read` |
| `kc_modem_load` | `ModemLoad` | `modem_load` |

## Receiver Demodulator Apps

Tag a `.kcapp` as a Receiver-hosted demodulator with `app_name.py --type demod --demod-category <analog|voice|broadcast|nav>`. Demodulator apps appear in both **Home → Apps** (with a `Demod` badge; opening them jumps to Receiver **MODU → Demod Mode** focused on the app) and the Receiver **Demod Mode** picker (with a `KCApp` marker).

While running inside Receiver mode, the live spectrum, waterfall, tuning, and S-meter keep running, and **all RF transmit operations are disabled by default** (returning `-EPERM` / `-1`, with TX capabilities masked to zero). Use opcodes 44–49 (`kc_demod_state`, `kc_demod_config`, `kc_demod_menu_set`, `kc_demod_overlay`, `kc_demod_event`, `kc_demod_overlay_text`) to read tuning/signal state, set IF bandwidth or source tap, customize the Receiver **MODU** and **AF** menus (up to 8 items each with value-list pickers, toggles, actions, or overlay triggers), and pop up a floating overlay window with RGB565 graphics or text plus custom **F1–F4** softkeys (**F5 is always reserved as Back**). See [rust/examples/demod_fm.rs](rust/examples/demod_fm.rs) for a complete working FM/AM demodulator example.

## Performance and tests

On one KC908, five paired runs gave median AOT times of **202 ms** for 12 million integer updates, **137 ms** for a single-precision FIR and **465 ms** for 128 MiB of logical memory traffic. The display test submitted **4.36 full frames/s**, and the receiver app collected **24.45 FFT frames/s**. The compute example took **54.55 s** to launch cold and **0.24–0.25 s** from cache. The benchmark report describes workloads, reference builds, data delivery and audio results. [Measurements and reproduction](BENCHMARKS.md)

Run `python tests/test_metadata.py` for metadata checks, and compile/run `tests/test_apps_dsp.c` for host-side DSP tests. With the three language toolchains and Node.js installed, `python tests/abi/run.py` builds all three ABI clients and checks the data layouts for all 43 operations.

## App Examples

Copy built `.kcapp` modules to `apps/` on the SD card to run them on the KC908 (prebuilt binaries for the three showcase apps are also placed in `dist/kcapps/` in the repository; to generate assets for a source build of `Bench-media`, run `python c/bench/make_assets.py apps/assets` and copy `assets/` alongside the apps).

| Category | App / Package Name | Source Location | Language | Description |
|---|---|---|---|---|
| Showcase | Satellite Tracker (`sat_tracker.kcapp`) | [c/apps/sat_tracker.c](c/apps/sat_tracker.c) (`sat_math.h`, `kcapp_gfx.h`) | C | LEO amateur & weather satellite pass predictor with compass/tilt guidance, GPS, live Doppler receiver tuning, and sandboxed QTH persistence (`800 × 454` UI with custom FN bar). |
| Showcase | ISM Signal Analyzer (`ism_analyzer.kcapp`) | [c/apps/ism_analyzer.c](c/apps/ism_analyzer.c) (`ism_decode.h`, `kcapp_gfx.h`) | C | 433/315/868/915 MHz raw IQ (`kc_iq_wait`) envelope & logic scope, pulse-width histogram, OOK/EV1527/PT2262 decoder, capture freeze, and sandboxed packet logging. |
| Showcase | Audio / CW / DTMF Scope (`audio_scope.kcapp`) | [c/apps/audio_scope.c](c/apps/audio_scope.c) (`audio_dsp.h`, `kcapp_gfx.h`) | C | Switchable board-mic / hand-mic / FM RX audio input, live time-domain waveform & 8 kHz spectrum, DTMF/CW decoding, speaker test-tone generator, and log export. |
| Showcase | Ham Memory (`ham_memory.kcapp`) | [c/apps/ham_memory.c](c/apps/ham_memory.c) (`nfm_dsp.h`, `kcapp_gfx.h`) | C | Zone/memory channel browser loaded from SD `apps/data/<app>/memories.csv`, spectrum and S-meter, software FM/NFM receiver with noise squelch, CTCSS detection and live speaker audio, and FM voice TX while F4 is held (hold-only PTT; a tap never transmits) with repeater offsets and a 1750 Hz burst. TX power is limited to the band's calibrated maximum; built-in default channels are receive only (`tx_hz` `-` marks an RX-only memory). **Connect an antenna or a 50 Ω dummy load to the TX port before transmitting, and only transmit where you are licensed.** Voice is software FM with CTCSS streamed through live TX IQ while the mic is open (firmware with mic + TX IQ coexistence); on firmware 1.5.0, where the two exclude each other, the first PTT falls back to the firmware FM modulator with the mic as data source (no CTCSS) for the session (`-DTX_IQ_VOICE=0` always uses that path). Includes a channel scanner and USB console diagnostics. |
| Example | `00-C-Hello.kcapp` | [c/examples/hello.c](c/examples/hello.c) | C | Minimal console greeting; press ENTER to exit. |
| Example | `01-C-Receiver.kcapp` | [c/examples/receiver.c](c/examples/receiver.c) | C | Configures raw RX for FFT and IQ reads, then switches to FM to read decoded PCM. |
| Example | `02-Go-Display.kcapp` | [go/examples/display/main.go](go/examples/display/main.go) | Go | Draws three RGB565 bars, then switches to console on knob/key input to print board info, key events and elapsed time. |
| Example | `03-Rust-Decoders.kcapp` | [rust/examples/decoders.rs](rust/examples/decoders.rs) | Rust | Exercises DMR, ADS-B, GPS L1, DTMB and DRM receiver configurations and decoder readouts. |
| Example | `04-C-Shift-Exit.kcapp` | [c/examples/shift_exit.c](c/examples/shift_exit.c) | C | Spins without polling keys to test the host's 5-second physical SHIFT force-exit escape. |
| Example | `05-C-Modes.kcapp` | [c/examples/modes.c](c/examples/modes.c) | C | Probes receive configuration return codes across modes 0–19 on the current hardware. |
| Example | Rust minimal console | [rust/examples/hello.rs](rust/examples/hello.rs) | Rust | Minimal `#![no_std]` console example calling raw `kc.call`; press ENTER to exit. |
| Benchmark | `Bench-compute.kcapp` | [c/bench/compute.c](c/bench/compute.c) | C | Integer, single-precision FIR and 128 MiB logical memory throughput benchmark. |
| Benchmark | `Bench-display.kcapp` | [c/bench/display.c](c/bench/display.c) | C | Host call round-trip latency and full-frame RGB565 tile submission rate test. |
| Benchmark | `Bench-receive.kcapp` | [c/bench/receive.c](c/bench/receive.c) | C | Receiver FFT and IQ waveform throughput measurement. |
| Benchmark | `Bench-sound.kcapp` | [c/bench/sound.c](c/bench/sound.c) | C | Built-in microphone capture and speaker PCM playback/drain test. |
| Benchmark | `Bench-media.kcapp` | [c/bench/media.c](c/bench/media.c) | C | Verifies IQ asset loading and FM data-source setup with RF output disabled (requires `apps/assets/`). |
| Benchmark | `Bench-source.kcapp` | [c/bench/source.c](c/bench/source.c) | C | Configures all five modulations and requests a brief PORT1, 100 MHz, −80 dBm CW pulse on ENTER (**connect a 50 Ω dummy load to PORT1 before running**). |

> All benchmark apps return to the launcher on ENTER; the showcase apps exit cleanly via their bottom F5 button, and holding physical SHIFT for five seconds always forces exit from any running app.

## License

This project is licensed under the [MIT License](LICENSE).
