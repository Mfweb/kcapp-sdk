# KC908 App SDK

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

A section's payload after its section name is the UTF-8 text, with no trailing NUL. Version is display text and accepts values such as `2026.11` or `v1.0-beta`. The SDK checks lengths, leading/trailing ASCII spaces and control characters. Earlier firmware with display-name support can still read the title. A metadata edit changes the module's content and may trigger compilation on its next launch.

## Using the device

Select an app with the knob, then press Enter or F1. F2 rescans the card. The first launch compiles the app on the device. Later launches use the cached result while the module and runtime match. Return from `kc_main` or call the SDK exit function to finish. F5 exits the app, and holding physical Shift for five seconds also works when the app is unresponsive.

| API group | What an app can do |
|---|---|
| System and input | Read the board type, display dimensions, monotonic milliseconds, key codes and signed knob movement. |
| Display | Write UTF-8 console text or submit RGB565 rectangles to an 800 × 400 surface. |
| Receiver | Configure tuning, span, bandwidth, port and demodulation. Read FFT bins, integer I/Q pairs, decoded PCM, digital status text, ADS-B targets and GPS fixes when available. Release the receiver when finished. |
| Signal source | Configure CW, AM, FM, PM or IQ. Read back readiness, level and gate state. Load an IQ slice or choose a supported FM data source. Enable output explicitly after checking readiness. |
| Audio | Open the speaker, built-in microphone or hand-mic input. Transfer mono float32 PCM at a nominal 32 kHz, up to 2,000 frames per call. Drain playback before closing. |

ABI 1 uses little-endian values. Successful reads return bytes, control calls return zero, and failures return a negative error code. Common results are `-11` for data pending, `-16` for a busy device and `-105` for insufficient buffer space. FFT and the nonblocking IQ read deliver the latest available block. Speaker and microphone share hardware, so close one endpoint before opening another. Named IQ, voice and SSTV assets are single filenames under `apps/assets/`. [C bindings](c/kcapp_client.h) · [Go bindings](go/kcapp.go) · [Rust bindings](rust/src/lib.rs)

For continuous DSP, configure raw IQ and call C `kc_iq_wait`, Go `WaitIQ`, or Rust `wait_iq` in a loop. The first wait subscribes. A wait returns the oldest queued block or sleeps until a block arrives. A wait that times out after about 250 ms returns `-11`. The queue holds 128 blocks and discards the oldest on overflow. Check consecutive sequence numbers (modulo 2³²) for gaps. The block count and sample rate determine the buffered duration. Retuning resets the queue. This call requires firmware with buffered IQ support.

To play a software demodulator live, configure raw IQ first, then open the speaker once IQ is arriving. Submit mono PCM at 32 kHz while continuing to consume IQ and retain unwritten audio for retry. Close the speaker and stop the receiver when done.

## Examples and performance

The source tree includes console, receiver and graphics examples, plus six workloads under [c/bench/](c/bench/). To run the supplied SDK ZIP examples, copy its `apps/` directory to the SD card. To generate assets for a source build, use `python c/bench/make_assets.py apps/assets`.

On one KC908, five paired runs gave median AOT times of **202 ms** for 12 million integer updates, **137 ms** for a single-precision FIR and **465 ms** for 128 MiB of logical memory traffic. The display test submitted **4.36 full frames/s**, and the receiver app collected **24.45 FFT frames/s**. The compute example took **54.55 s** to launch cold and **0.24–0.25 s** from cache. The benchmark report describes workloads, reference builds, data delivery and audio results. [Measurements and reproduction](BENCHMARKS.md)

Run `python tests/test_metadata.py` for metadata checks. With the three language toolchains and Node.js installed, `python tests/abi/run.py` builds all three ABI clients and checks the data layouts for all 27 operations.
