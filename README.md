# KC908 App SDK (ABI 1)

[简体中文](README.zh-CN.md) · [Device Benchmarks](BENCHMARKS.md)

Freestanding WebAssembly v1 SDK for building **KC908 / KTOS** apps in **C, C++, Go (TinyGo), or Rust** with no WASI runtime required. Copy compiled `.kcapp` modules to `apps/` on the SD card and launch them from **Home → Apps** on the KC908.

## Branch Strategy

| Branch | Target KTOS Firmware | Notes |
|---|---|---|
| `main` | **Released** KTOS firmware | Mainline branch compatible with the latest published KTOS firmware release. |
| `dev` | **Unreleased** KTOS firmware | Active development branch tracking upcoming firmware ABI additions and SDK updates. |

## Build Your First App

All commands below run from the SDK root directory.

### C / C++

Requires Clang with `wasm-ld` (or `zig cc -target wasm32-freestanding`). Add the SDK's `c/` directory to your include path: `c/kcapp.h` defines the raw ABI, `c/kcapp_client.h` provides typed inline wrappers, and `c/kcapp_lvgl.h` adapts LVGL 9 partial RGB565 rendering. Export your entry point as `KC_MAIN void kc_main(void)`.

```sh
clang --target=wasm32-unknown-unknown -Oz -nostdlib -Wl,--no-entry -Ic c/examples/hello.c -o hello.kcapp
```

### Go (TinyGo)

Requires Go (1.24+), TinyGo, and Binaryen (`wasm-opt`). Apps use a standard `package main` and `func main()`; the helper script preserves TinyGo runtime initialization and exports `kc_main`.

```sh
(cd go && python build_app.py -o ../display.kcapp ./examples/display)
```

Pass `--tinygo` to specify a custom TinyGo binary or set `WASMOPT` if `wasm-opt` is outside `PATH`. In an external Go module, reference this SDK via `go mod edit -require=kc908.dev/kcapp@v0.0.0 -replace=kc908.dev/kcapp=/path/to/kcapp-sdk/go`. Reuse buffers in long-running apps because TinyGo's default allocator for this target is leaking.

### Rust

Requires Rust with the `wasm32-unknown-unknown` target. Apps use `#![no_std]` and export `kc_main`. In an external crate, add `kcapp = { path = "/path/to/kcapp-sdk/rust" }` under `[dependencies]`.

```sh
rustup target add wasm32-unknown-unknown
(cd rust && RUSTFLAGS='-C target-cpu=mvp' cargo build --release --target wasm32-unknown-unknown --example decoders)
cp rust/target/wasm32-unknown-unknown/release/examples/decoders.wasm decoders.kcapp
```

On Windows PowerShell, set `$env:RUSTFLAGS = '-C target-cpu=mvp'` before running `cargo`.

## Optional App Metadata (`app_name.py`)

Compiled `.kcapp` modules work immediately without metadata (the launcher displays the filename). Use `app_name.py` to attach or edit optional metadata stored in Wasm custom sections:

```sh
python app_name.py hello.kcapp --name "Spectrum Notes" --author "North Lab" --version "1.2.0"
python app_name.py hello.kcapp --type demod --demod-category analog
python app_name.py hello.kcapp --author ""
```

Omitted fields are preserved; passing an empty string clears that field. Use `-o output.kcapp` to keep the input file unchanged, or the shorthand `python app_name.py hello.kcapp "Spectrum Notes"` to set only the title. Editing metadata changes the module hash and triggers fresh compilation on the next launch.

| Field | Wasm Custom Section | Max UTF-8 Bytes |
|---|---|---:|
| Display name | `kcapp.title` | 95 |
| Author | `kcapp.author` | 63 |
| Version | `kcapp.version` | 31 |
| App type | `kcapp.type` (`app` or `demod`) | 15 |
| Demodulator category | `kcapp.demod.category` (`analog`, `voice`, `broadcast`, `nav`) | 15 |

## Running & Debugging on the KC908

- **On-device launcher**: Copy `.kcapp` files to `apps/` on the SD card and open **Home → Apps**. Select an app with the knob and press **Enter** or **F1** (**F2** rescans the card). On first launch of an uncached app, choose between AOT native compilation (cached for subsequent launches) or direct execution via the Fast Interpreter. While running, the app owns the entire 800 × 454 area including the bottom FN bar and **F1–F5**; holding physical **Shift** for 5 seconds always forces exit.
- **USB3 upload & console tailing**: When KTOS USB3 MCP mode is active, `ktos-mcp` can upload, launch, stop, and stream `KC_CONSOLE` output (available in both console and graphics modes):

```sh
ktos-mcp --app-upload sat_tracker.kcapp --app-run --app-tail
ktos-mcp --app-stop
```

The same operations are exposed as MCP tools: `app_list`, `app_scan`, `app_upload`, `app_remove`, `app_launch`, `app_stop`, and `app_console`.

## ABI 1 Reference

All three language bindings call the single Wasm import `kc.call(op, ptr, len)`. Structures use fixed-width little-endian fields, with a maximum transfer size of **32,768 bytes** per call. Reads return byte count produced, control calls return `0`, and errors return negative Linux `errno` values (commonly `-11` `-EAGAIN`, `-16` `-EBUSY`, `-34` `-ERANGE`, `-105` `-ENOBUFS`, `-1` `-EPERM`).

Source bindings: [c/kcapp.h](c/kcapp.h) · [c/kcapp_client.h](c/kcapp_client.h) · [go/kcapp.go](go/kcapp.go) · [rust/src/lib.rs](rust/src/lib.rs)

| Opcode(s) | Purpose | C (`kcapp_client.h`) | Go (`kcapp.go`) | Rust (`lib.rs`) |
|---|---|---|---|---|
| 1 | ABI version, display size, and board ID | `kc_info` | `ReadInfo` | `info` |
| 2 | Monotonic millisecond clock (32-bit wrap) | `kc_millis` | `ReadMillis` | `millis` |
| 3 | Key events and signed knob deltas | `kc_key` | `ReadKey` | `key` |
| 4 | UTF-8 console output (≤ 1024 B/call) | `kc_console` | `Console` | `console` |
| 5 | Display mode (`0` console, `1` RGB565) | `kc_screen` | `Screen` | `screen` |
| 6 | Submit RGB565 rectangle (`800 × 454` surface) | `kc_pixels` | `Pixels` | `pixels` |
| 7–8 | Configure / release receiver | `kc_rx_config` / `kc_rx_stop` | `Configure` / `Stop` | `configure` / `stop` |
| 9 | Read calibrated FFT bins (float32 dBm, ≤ 4096) | `kc_fft` | `ReadFFT` | `fft` |
| 10, 27 | Latest or blocking buffered IQ (single / dual port) | `kc_iq`, `kc_iq_wait`, `kc_dual_iq`, `kc_dual_iq_wait` | `ReadIQ`, `WaitIQ`, `ReadDualIQ`, `WaitDualIQ` | `iq`, `wait_iq`, `dual_iq`, `wait_dual_iq` |
| 11 | Demodulated mono float32 PCM audio | `kc_audio` | `ReadAudio` | `audio` |
| 12 | ADS-B aircraft target list (16 B/entry) | `kc_adsb` | `ReadADSB` | `adsb` |
| 13 | GPS fix, PDOP, and satellite count | `kc_gps` | `ReadGPS` | `gps` |
| 14 | Exit application immediately | `kc_exit` | `Exit` | `exit` |
| 15 | Digital demodulator status text | `kc_demod_text` | `DemodText` | `demod_text` |
| 16–19 | Signal source config, status, RF output, stop | `kc_source_config`, `kc_source_status`, `kc_source_output`, `kc_source_stop` | `ConfigureSource`, `ReadSourceStatus`, `SourceOutput`, `SourceStop` | `configure_source`, `source_status`, `source_output`, `source_stop` |
| 20–21 | Source IQ slice / asset & FM data / asset | `kc_source_iq_slice`, `kc_source_iq_file`, `kc_source_fm_data`, `kc_source_fm_file` | `SourceIQSlice`, `SourceIQFile`, `SourceFMData`, `SourceFMFile` | `source_iq_slice`, `source_iq_file`, `source_fm_data`, `source_fm_file` |
| 22–26 | Sound endpoint open/close, speaker write/drain, mic read | `kc_sound_open`, `kc_sound_close`, `kc_speaker_write`, `kc_sound_drain`, `kc_mic_read` | `SoundOpen`, `SoundClose`, `SpeakerWrite`, `SoundDrain`, `MicRead` | `sound_open`, `sound_close`, `speaker_write`, `sound_drain`, `mic_read` |
| 28 | Read-only sensors (compass, tilt, mag, baro, temps) | `kc_sensors` | `ReadSensors` | `sensors` |
| 29 | Read-only UTC wall clock & local timezone offset | `kc_walltime` | `ReadWallTime` | `walltime` |
| 30–33 | Sandboxed per-app storage list / read / write / delete | `kc_store_list`, `kc_store_read`, `kc_store_write`, `kc_store_delete` | `StoreList`, `StoreRead`, `StoreWrite`, `StoreDelete` | `store_list`, `store_read`, `store_write`, `store_delete` |
| 34–37 | DRM30 / DRM+ status, services, text, config | `kc_drm_status`, `kc_drm_services`, `kc_drm_text`, `kc_drm_config` | `ReadDRMStatus`, `ReadDRMServices`, `ReadDRMText`, `DRMConfigure` | `drm_status`, `drm_services`, `drm_text`, `drm_config` |
| 38 | Query RF port, frequency range & duplex capabilities | `kc_caps` | `ReadCaps` | `caps` |
| 39 | Live baseband TX IQ streaming / cyclic AWG write | `kc_tx_iq_write` | `TxIQWrite` | `tx_iq_write` |
| 40–43 | RADIO hardware modem caps, RX config/read, TX load | `kc_modem_caps`, `kc_modem_config`, `kc_modem_read`, `kc_modem_load` | `ReadModemCaps`, `ModemConfigure`, `ModemRead`, `ModemLoad` | `modem_caps`, `modem_config`, `modem_read`, `modem_load` |
| 44–49 | Receiver-hosted demodulator state, config, menus, overlay, events | `kc_demod_state`, `kc_demod_config`, `kc_demod_menu_set`, `kc_demod_overlay`, `kc_demod_event`, `kc_demod_overlay_text` | `ReadDemodState`, `DemodConfigure`, `DemodMenuSet`, `DemodOverlay`, `ReadDemodEvent`, `DemodOverlayText` | `demod_state`, `demod_config`, `demod_menu_set`, `demod_overlay`, `demod_event`, `demod_overlay_text` |
| 50–51 | Key event flags (`0x10xx` release) & live held-key / PTTx state | `kc_key_config`, `kc_key_state` | `KeyConfig`, `ReadKeyState` | `key_config`, `key_state` |

## Subsystems & Usage Notes

### Input & Key State

`kc_key` returns key event codes (`0x80xx` press, `0x40xx` long press, `0x20xx` repeat, and optional `0x10xx` release when enabled via `KC_KEY_CONFIG` with `KC_KEY_CFG_RELEASE`) along with signed rotary knob deltas (`code = 0x10000 + index`). Physical and virtual PTTx events report code `0x0044`. Call `KC_KEY_STATE` (`kc_key_state`) at any time for an authoritative live bitmask of currently held keys and PTTx state.

### Receiver, Buffered IQ & Demodulation

- **Ports & Modes**: Frequencies, span, lowpass, RBW, and bandwidth are in Hz. Port `1` selects P1, `2` selects P2, and `3` selects P1+P2 coherent dual RX (`demod = 0` on bidirectional models, delivering interleaved `[P1_I, P1_Q, P2_I, P2_Q]` int32 quads). Demod modes: `0` raw IQ, `1–6` FM/AM/USB/LSB/CW/IQ, `7–15` dPMR/DMR/PDT/NXDN-D/NXDN-VD/P25P1/YSF/D-STAR/TETRA, `16` ADS-B (lat/lon in 10⁻⁵ deg), `17` GPS L1 (1575.42 MHz, lat/lon in 10⁻⁷ deg), and `19` DRM30/DRM+ (bandwidth `0` auto, `10000`, `20000`, `100000` Hz; query/control via `KC_DRM_*`).
- **Buffered IQ**: For continuous DSP, configure raw IQ (`demod = 0`) and loop on `kc_iq_wait` / `WaitIQ` / `wait_iq`. The first call subscribes to a 128-block queue (oldest block dropped on overflow; ~250 ms timeout returns `-11`). Check unsigned 32-bit sequence numbers for gaps. Retuning resets the queue.

### Signal Source, Full Duplex & Live TX IQ

- Query `KC_CAPS` (`kc_caps`) for `rx_port_mask`, `tx_port_mask`, frequency limits, and capability flags (`KC_CAP_DUPLEX`, `KC_CAP_DUAL_RX`, `KC_CAP_DUAL_TX`, `KC_CAP_BIDIRECTIONAL`, `KC_CAP_TX_IQ`, `KC_CAP_HW_GPS_BLOCKS_P1`, `KC_CAP_SHARED_LOW_LO`).
- **Modulations (`0–7`)**: CW, AM, FM, PM, IQ file, live TX IQ (`KC_MOD_TX_IQ = 5`), BPSK (`6`), DBPSK (`7`). After `kc_source_config`, poll `kc_source_status` until `KC_SRC_READY` before enabling RF with `kc_source_output(1)`. Disable output before reconfiguring and always stop via `kc_source_stop()`.
- **Full Duplex & Dual-Port TX**: Opposite-port RX + TX runs concurrently in either start order (P1 TX + P2 RX on unidirectional models; either direction on bidirectional models). When RX and TX share an external converter LO (`KC_CAP_SHARED_LOW_LO` or frequencies above 6 GHz), TX and RX must remain within ±25 MHz (`-ERANGE`). Coherent dual-port TX (`port = 3`) is available on bidirectional models across 1–6 GHz.
- **Live Baseband TX IQ (`KC_MOD_TX_IQ = 5`)**: Stream signed 16-bit interleaved `[I, Q]` pairs via `kc_tx_iq_write` at 10 kS/s–2.5 MS/s (up to 4,096 pairs per call). Default mode streams continuously (returning `-11` when the buffer is full); set `KC_TX_IQ_FLAG_LOOP` for cyclic AWG playback or `KC_TX_IQ_FLAG_RESET` to flush.
- **Media Assets**: `KC_SOURCE_IQ_SLICE` and `KC_SOURCE_FM_DATA` can either use the front-panel selection or pass a single filename under SD `apps/assets/` (≤ 47 UTF-8 bytes). For `KC_SOURCE_FM_DATA`, `bitrate` (`1200` or `9600`) is required only for APRS (`source = 1`); other FM sources accept `bitrate = 0`.

### Audio & Companion Modes

- Sound endpoints are `1` (speaker), `2` (built-in mic), and `3` (hand mic), using mono float32 PCM (`-1.0` to `+1.0`) at nominal **32 kHz** (up to 2,000 frames per call). Poll `kc_sound_drain` to `0` before closing the speaker.
- **Companion speaker with raw IQ**: Configure single-port raw IQ (`demod = 0`, `port = 1` or `2`), then open the speaker once IQ arrives. Retuning while staying in single-port raw IQ keeps the companion speaker open transparently (`kc_speaker_write` returns `-11` and `kc_sound_drain` returns `0` during the brief retune pause). Close the speaker before switching to `demod != 0` or `port = 3` (`-16`).
- **Mic + live TX IQ coexistence**: Built-in mic (`2`) and hand mic (`3`) can run concurrently with live TX IQ (`KC_MOD_TX_IQ = 5`) in either start/stop order, including repeated TX re-keys while the mic stays open. Other RF/audio combinations are mutually exclusive (`-16`).

### RADIO Hardware Modem (Opcodes 40–43)

Query `kc_modem_caps` (40) before use (`rx_mask` bits select RX modes `1–7`; `tx_mask` bits select source modulations `6–7`). Both RX and TX operate at **8 samples per symbol** for 1,000–62,500 Bd where `clock_hz / (8 * baud)` is an exact integer (RX requires an even divider in `8..16,384`; TX requires an integer divider in `64..16,384`; unsupported rates return `-ERANGE`).

- **Receive**: Configure single-port RX with `demod = 1`, call `kc_modem_config` (41), loop on `kc_modem_read` (42) (returns `28 + 4 * count` bytes; a 28-byte header alone means empty, and `0` is a valid record; up to 256 words with the default struct or up to 4,096 words with a larger `kc_call` buffer), and restore normal FM with `mode = 0` before `kc_rx_stop()`. Resynchronize if `epoch`, `fifo_lost`, `ingress_lost`, or `software_lost` changes; restart capture if `fifo_lost` saturates at `16,383`. See [c/examples/modem_rx.c](c/examples/modem_rx.c).

| RX Mode | Configuration | Raw 32-bit Record (LSB = bit 0) |
|---|---|---|
| 1 OOK | 24-bit magnitude thresholds (`0 ≤ low < high`) | Bit 24: previous level; bits 23–0: saturated run length (samples) |
| 2 2FSK | Signed 16-bit center offset in `low` | Bit 16: decision; bits 15–0: signed soft value |
| 3 4FSK | Signed 16-bit center in `low`, positive outer threshold in `high` | Bits 17–16: Gray decision; bits 15–0: signed soft value |
| 4 DBPSK | Optional `KC_MODEM_WEAK` flag | Bit 26: decision; bits 25–13 & 12–0: signed real & imag |
| 5 DQPSK | `flags = 0` | Bits 27–26: decision; bits 25–13 & 12–0: signed real & imag |
| 6 BPSK | Optional `KC_MODEM_WEAK` flag | Bit 31: decision; bits 29–15 & 14–0: signed I & Q |
| 7 QPSK | `flags = 0` | Bits 31–30: decision; bits 29–15 & 14–0: signed I & Q |

- **Transmit**: Configure the signal source with `KC_MOD_BPSK` (6) or `KC_MOD_DBPSK` (7), `tone_hz = baud`, and `mod_value = iq_swap = 0`. Once `KC_SRC_READY`, call `kc_modem_load` (43) with 1–256 cyclic 32-bit words (transmitted LSB-first without padding). Loading does not enable RF; call `kc_source_output(1)` to transmit and `kc_source_stop()` when done.

### Receiver-Hosted Demodulator Apps (Opcodes 44–49)

Tag a `.kcapp` with `app_name.py --type demod --demod-category <analog|voice|broadcast|nav>` to integrate it directly into the Receiver's **MODU → Demod Mode** picker (it also appears in **Home → Apps** with a `Demod` badge). While hosted inside Receiver mode, the live spectrum, waterfall, tuning, and S-meter stay active and **all RF TX APIs are disabled (`-EPERM`)**. Use opcodes 44–49 to read tuning/signal state, set IF bandwidth or tap source, register custom **MODU** and **AF** menu items (up to 8 each), and open a floating graphics or text overlay with custom **F1–F4** softkeys (**F5 is reserved as Back**). See [rust/examples/demod_fm.rs](rust/examples/demod_fm.rs).

### Sensors, Clock & Sandboxed Storage

- **Sensors (`KC_SENSORS`)**: Read-only 72-byte telemetry struct with validity `flags` for magnetic heading, pitch/roll/3-axis acceleration, magnetometer, barometric pressure/altitude/ambient temperature, and CPU/RFIC temperatures.
- **Wall Clock (`KC_WALLTIME`)**: Read-only UTC Unix seconds/nanoseconds, local timezone offset in seconds, and clock/timezone/GPS-lock flags.
- **Sandboxed Storage (`KC_STORE_*`)**: Per-app persistent directory under SD `apps/data/<app>/` derived by the host from the `.kcapp` filename. Accepts flat safe ASCII leaf filenames only (≤ 47 bytes; no path separators, `..`, leading/trailing `.`, reserved names, or `.kcapp`/`.aot`/`.tmp`/`.part` extensions). Limits: 256 KiB per file, 32 files and 2 MiB total per app, 16 KiB max per read/write call, with atomic writes and strict per-app isolation.

## Examples, Benchmarks & Tests

Copy built `.kcapp` binaries to `apps/` on the SD card. For `c/bench/media.c`, generate test assets first with `python c/bench/make_assets.py apps/assets` and copy `assets/` alongside your apps.

| Category | Source | Language | Description |
|---|---|---|---|
| Showcase | [c/apps/sat_tracker.c](c/apps/sat_tracker.c) | C | LEO amateur & weather satellite pass predictor with compass/tilt guidance, GPS, live Doppler receiver tuning, and sandboxed QTH storage (`800 × 454` UI). |
| Showcase | [c/apps/ism_analyzer.c](c/apps/ism_analyzer.c) | C | 315/433/868/915 MHz buffered IQ (`kc_iq_wait`) envelope & logic scope, pulse-width histogram, OOK/EV1527/PT2262 decoder, freeze, and log export. |
| Showcase | [c/apps/audio_scope.c](c/apps/audio_scope.c) | C | Switchable board-mic / hand-mic / FM RX audio scope with live waveform, 8 kHz spectrum, DTMF/CW decoding, test-tone output, and log export. |
| Showcase | [c/apps/ham_memory.c](c/apps/ham_memory.c) | C | Zone/memory channel browser (`memories.csv`), spectrum and S-meter, software NFM/FM receiver with squelch and CTCSS, channel scanner, and hold-F4 FM voice TX with repeater offsets and 1750 Hz burst (**connect an antenna or 50 Ω dummy load before transmitting**). |
| Example | [c/examples/hello.c](c/examples/hello.c) | C | Minimal console greeting; press Enter to exit. |
| Example | [c/examples/receiver.c](c/examples/receiver.c) | C | Configures raw RX for FFT and IQ reads, then switches to FM for decoded PCM. |
| Example | [c/examples/modes.c](c/examples/modes.c) | C | Probes receiver configuration return codes across demod modes 0–19. |
| Example | [c/examples/shift_exit.c](c/examples/shift_exit.c) | C | Loops without polling keys to test the host's 5-second physical Shift force-exit. |
| Example | [c/examples/modem_rx.c](c/examples/modem_rx.c) | C | Passive RADIO hardware modem example reading 64 DBPSK decisions and loss counters. |
| Example | [go/examples/display/main.go](go/examples/display/main.go) | Go | Draws RGB565 bars, then switches to console on knob/key input to print device info and events. |
| Example | [rust/examples/hello.rs](rust/examples/hello.rs) | Rust | Minimal `#![no_std]` console app calling raw `kc.call`. |
| Example | [rust/examples/decoders.rs](rust/examples/decoders.rs) | Rust | Exercises DMR, ADS-B, GPS L1, DTMB, and DRM receiver configurations and readouts. |
| Example | [rust/examples/demod_fm.rs](rust/examples/demod_fm.rs) | Rust | Complete Receiver-hosted FM/AM demodulator extension with custom menus and floating overlay. |
| Benchmark | [c/bench/compute.c](c/bench/compute.c) | C | Integer, single-precision FIR, and 128 MiB memory throughput benchmark. |
| Benchmark | [c/bench/display.c](c/bench/display.c) | C | Synchronous host-call latency and tiled full-frame RGB565 submission rate test. |
| Benchmark | [c/bench/receive.c](c/bench/receive.c) | C | Receiver FFT, IQ, and FM audio polling throughput measurement. |
| Benchmark | [c/bench/sound.c](c/bench/sound.c) | C | Built-in microphone capture and speaker PCM playback/drain test. |
| Benchmark | [c/bench/media.c](c/bench/media.c) | C | IQ slice asset loading and FM data-source setup with RF output disabled (requires `apps/assets/`). |
| Benchmark | [c/bench/source.c](c/bench/source.c) | C | Configures modulations and triggers a brief PORT1, 100 MHz, −80 dBm CW pulse on Enter (**connect a 50 Ω dummy load to PORT1 before running**). |

### Benchmarks

Measured on a KC908 across five paired runs: median cached AOT compute times were **202 ms** (12M integer updates), **137 ms** (single-precision FIR), and **465 ms** (128 MiB memory traffic), with **4.36 full RGB565 frames/s** display submission, **24.45 FFT frames/s**, and **0.24–0.25 s** cached launch time (54.55 s cold compile). See [BENCHMARKS.md](BENCHMARKS.md) for full results and reproduction steps.

### Running Host Tests

```sh
# Metadata CLI unit tests (Python only)
python tests/test_metadata.py

# Host unit tests for showcase DSP / orbital math modules
cc -Ic/apps tests/test_apps_dsp.c -lm -o test_apps_dsp && ./test_apps_dsp

# Cross-language ABI byte-layout test (requires Clang/Zig, TinyGo, rustc, Node.js; verifies 45 ABI calls)
python tests/abi/run.py
```

## License

Released under the [MIT License](LICENSE).
