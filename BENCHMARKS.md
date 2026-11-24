# KC908 application benchmarks

These measurements were taken on a KC908 on 2026-11-24 through the public app interfaces. They describe the workloads in this SDK. [English guide](README.md) · [中文使用说明](README.zh-CN.md)

## Compute

Each of five paired runs used the same C source, the same device and the Clang front end from Zig 0.13 with `-O2`. Each pair ran a native reference followed by the cached AOT app. Times are elapsed milliseconds, including the app's clock calls. All three checksums matched in every pair.

| Workload | Native reference, five runs (ms) | App, five runs (ms) | Median native / app (ms) | App throughput relative to reference |
|---|---|---|---|---:|
| 12 million xorshift32 updates | 113, 115, 136, 138, 112 | 206, 199, 202, 199, 211 | 115 / 202 | 57% |
| 8,126,464 single-precision FIR multiply-accumulates | 125, 194, 222, 177, 150 | 137, 141, 128, 182, 135 | 177 / 137 | 129% |
| Repeated updates of a 1 MiB array, 128 MiB total logical reads and writes | 363, 292, 331, 277, 344 | 465, 446, 492, 412, 500 | 331 / 465 | 71% |

Relative throughput is median reference time divided by median app time. Reference code generation matters. A separate GCC build of the same FIR took 75, 64 and 64 ms. Use your own inner loop when estimating an application's performance. The expected integer, FIR and memory checksums are 2507640552, 4293409135 and 4223664128.

## Launch, display, receive and audio

| Measurement | Observed result |
|---|---|
| First launch, compute | 54.55 s, compared with 0.25 and 0.24 s on two cached launches |
| First launch, display / receive / source / sound / media | 29.99 / 48.48 / 50.19 / 72.91 / 74.47 s |
| 1,000 synchronous device-info calls | 10.628 s total, 10.63 ms per call on average |
| 800 × 400 RGB565 surface | 30 full frames in 6.874 s, or 4.36 submitted frames/s. Includes pixel generation and 600 tile submissions. Panel scanout rate was not measured. |
| FFT and IQ polled in the same 10.022 s window | 245 FFT frames (642,390 bins), 492,000 I/Q pairs. The app read 246 IQ blocks across a sequence span of 1,371. |
| FM demodulated PCM | 86,176 samples returned in 10.026 s. An earlier ten-second run returned 52,294. These counts measure what the app actually read through the latest-block API. |
| Built-in mic | 157,839 samples in 5.020 s, including startup. The hand-mic endpoint also returned samples. |
| Speaker | 96,000 mono samples written and playback drained in 3.040 s |

## Buffered IQ and live FM

On PORT2 at 94.1 MHz, a temporary Go app requested 180 kHz raw IQ bandwidth, decoded mono FM and submitted nominal 32 kHz PCM to the speaker while receiving. In 105.633 seconds the app consumed 11,120 IQ blocks with no sequence gaps and submitted 3,380,160 PCM frames. Peak occupancy was 13 of 128 IQ blocks. The playback device reported two underruns during the separate 99-second observation window. These counters measure IQ continuity and playback starvation separately.

The observed stream carried 2,000 I/Q pairs per block at about 210,526 pairs/s. At this rate 128 blocks cover about 1.22 seconds. To reproduce the measurement, compare successive unsigned block sequence numbers from the buffered IQ call, count accepted speaker frames, and record elapsed time. For a backlog test, pause consumption briefly and continue checking sequence numbers after resuming.

| Deliberate pause of the app | Peak IQ queue | Missing IQ blocks after resuming |
|---|---:|---:|
| About 0.54 s | 53 / 128 | 0 |
| About 1.55 s | 128 / 128 | 32 |

Playback resumed in both trials. The DAC exhausted its queued PCM once during each pause. IQ sequence counts refer to blocks delivered through the app interface.

## Run the workloads

From the SDK root, compile each desired file in `c/bench/` as a separate freestanding Wasm module. For example:

```sh
zig cc -target wasm32-freestanding -O2 -g0 -nostdlib -Wl,--no-entry c/bench/compute.c -o compute.kcapp
python c/bench/make_assets.py apps/assets
```

Put the modules under `apps/` on the SD card, alongside the `assets/` directory. Open a workload in Apps, read the counters, then press Enter to exit. Record first launch separately from subsequent runs.

| Source | Workload |
|---|---|
| [compute.c](c/bench/compute.c) | Integer, FIR and memory timing with checksums |
| [display.c](c/bench/display.c) | Synchronous calls and tiled full-screen updates |
| [receive.c](c/bench/receive.c) | Combined FFT/IQ polling, followed by a separate FM audio window |
| [sound.c](c/bench/sound.c) | Microphone sample count, peak level and speaker drain |
| [media.c](c/bench/media.c) | IQ slice loading and FM source configuration with RF output off |
| [source.c](c/bench/source.c) | Five modulation modes, followed by a user-triggered short 100 MHz CW pulse at a requested −80 dBm. Connect a 50 Ω dummy load to PORT1 before pressing Enter to enable the pulse. |

The signal-source run confirmed gate-on and gate-off readback. Absolute RF power and acoustic output level require separate measurement equipment.
