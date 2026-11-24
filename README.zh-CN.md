# KC908 外部应用 SDK · ABI 1

[English](README.md) · [实机性能测试与复现方法](BENCHMARKS.md)

将编译出的 `.kcapp` 复制到 SD 卡根目录的 `apps/`，从自制系统 Home 的「应用」启动。三套 SDK 共用 `kc.call`，输出缓冲区由应用持有。返回值为字节数，控制操作成功返回 0。读取未就绪返回 −11，缓冲区过小返回 −105。一次最多传输 32768 字节。RGB565、FFT、IQ 和音频包的头部与数据连续存放，多字节字段使用小端。

SDK 压缩包的 `apps/` 含六个基础示例、六个实机测试应用及其媒体素材，`SHA256SUMS` 包含每个文件的摘要。以下命令均从解压后的 SDK 根目录开始。

## C / C++

在自己的 C 或 C++ 工程中，将 SDK 的 `c/` 目录加入编译器的头文件搜索路径。`kcapp_client.h` 提供类型化调用，底层 ABI 在 `kcapp.h`，LVGL 9 的显示适配器在 `kcapp_lvgl.h`。导出 `KC_MAIN void kc_main(void)`。可以用 Clang 加 wasm-ld，或使用 Zig 0.13 的 `zig cc -target wasm32-freestanding`。

```sh
clang --target=wasm32-unknown-unknown -Oz -nostdlib -Wl,--no-entry -Ic c/examples/receiver.c -o receiver.kcapp
clang --target=wasm32-unknown-unknown -Oz -nostdlib -Wl,--no-entry -Ic c/examples/shift_exit.c -o shift-exit.kcapp
```

`c/examples/modes.c` 可用同一条 C 命令构建，逐项显示本机对 0–18 各模式的配置返回值。`c/examples/receiver.c` 依次获取 FFT、IQ 和 FM 音频。

## Go

安装 Go、TinyGo 和 Binaryen（`wasm-opt`）。实测工具为 Go 1.26.4、TinyGo 0.41.1 和 Binaryen 125。独立项目用 `go mod edit -require=kc908.dev/kcapp@v0.0.0 -replace=kc908.dev/kcapp=/path/to/sdk/go` 引用本地模块。程序使用正常的 `package main` 和 `func main()`。构建器保留 TinyGo 的堆和包初始化，将其入口导出为 `kc_main`。

```sh
cd go
python build_app.py -o display.kcapp ./examples/display
```

该目标使用 TinyGo 的运行时和标准库子集。默认分配器为 leaking，长时间运行的应用可复用帧缓冲和工作区，减少持续分配。

构建器支持 `--tinygo` 指定工具路径。Binaryen 未加入 PATH 时，用 `WASMOPT` 指定其可执行文件。目标是 `wasm-unknown`，应用使用 `kcapp.ReadMillis` 计时。图形示例启动后显示红绿蓝三个方块，旋钮或按键切回控制台并显示板型、事件和时间。ENTER 退出。

## Rust

独立应用在 Cargo.toml 的 `[dependencies]` 下写 `kcapp = { path = "/path/to/sdk/rust" }`，使用 `#![no_std]`、`#[unsafe(no_mangle)] pub extern "C" fn kc_main()` 和自己的 panic handler。内置解调示例可直接用 Cargo 构建。PowerShell 中环境变量写成 `$env:RUSTFLAGS='-C target-cpu=mvp'`。

```sh
rustup target add wasm32-unknown-unknown
cd rust
RUSTFLAGS='-C target-cpu=mvp' cargo build --release --target wasm32-unknown-unknown --example decoders
cp target/wasm32-unknown-unknown/release/examples/decoders.wasm decoders.kcapp
```

## 可选的应用名称、作者和版本

编译出的 Wasm 可以直接安装。三个字段均可独立省略。没有名称时，列表与运行页显示文件名。作者和版本只在提供时显示于列表右侧。超长内容按列宽省略。

```sh
python app_name.py my.kcapp --name "频谱记录仪" --author "北方实验室" --version "1.2.0"
python app_name.py my.kcapp --version "1.3.0-rc1"
python app_name.py my.kcapp --author ""
```

三项对应 Wasm 自定义段 `kcapp.title`、`kcapp.author`、`kcapp.version`，最多分别容纳 95、63、31 字节 UTF-8 文本。版本按原文显示。更新时省略的字段保留原值，显式传空字符串会清除字段。原有位置参数 `python app_name.py my.kcapp "频谱记录仪"` 仍可使用。默认原地写入，`-o` 可另存。更改元数据后，设备会在下次启动时检查新的内容摘要。

## 接口对照

| 输入或输出 | C | Go | Rust |
|---|---|---|---|
| ABI、屏幕尺寸和板型 | kc_info | ReadInfo | info |
| 单调毫秒计时（32 位回绕） | kc_millis | ReadMillis | millis |
| 按键、旋钮及有符号增量 | kc_key | ReadKey | key |
| UTF-8 控制台，每次最多 1024 字节 | kc_console | Console | console |
| 显示模式，0 控制台、1 图形 | kc_screen | Screen | screen |
| RGB565 矩形，原点为应用区左上角 | kc_pixels | Pixels | pixels |
| 设置射频及解调 | kc_rx_config | Configure | configure |
| 释放接收机并恢复设置 | kc_rx_stop | Stop | stop |
| FFT 头及 float32 dBm，每帧至多 4096 点 | kc_fft | ReadFFT | fft |
| 取最新 IQ 块，交织 int32 I/Q，每块至多 2000 对 | kc_iq | ReadIQ | iq |
| 等待并按顺序取下一块 IQ | kc_iq_wait | WaitIQ | wait_iq |
| 音频头及 float32 单声道 PCM | kc_audio | ReadAudio | audio |
| ADS-B 目标数组，每条 16 字节 | kc_adsb | ReadADSB | adsb |
| GPS 定位、精度和卫星数 | kc_gps | ReadGPS | gps |
| 立即结束前台应用 | kc_exit | Exit | exit |
| 数字解调状态文本，按返回长度截取 | kc_demod_text | DemodText | demod_text |
| 配置信号源或读取回读状态 | kc_source_config / kc_source_status | ConfigureSource / ReadSourceStatus | configure_source / source_status |
| 打开或关闭 RF 输出、释放信号源 | kc_source_output / kc_source_stop | SourceOutput / SourceStop | source_output / source_stop |
| 面板所选 IQ 文件分段、指定素材文件 | kc_source_iq_slice / kc_source_iq_file | SourceIQSlice / SourceIQFile | source_iq_slice / source_iq_file |
| FM 数据源、指定 SSTV 或语音文件 | kc_source_fm_data / kc_source_fm_file | SourceFMData / SourceFMFile | source_fm_data / source_fm_file |
| 打开声音端点、释放声音端点 | kc_sound_open / kc_sound_close | SoundOpen / SoundClose | sound_open / sound_close |
| 扬声器写入、等待播放队列排空 | kc_speaker_write / kc_sound_drain | SpeakerWrite / SoundDrain | speaker_write / sound_drain |
| 麦克风读取 | kc_mic_read | MicRead | mic_read |

连续解调时可循环调用 `kc_iq_wait`、`WaitIQ` 或 `wait_iq`。第一次调用开始订阅。队列有数据时立即返回最早的一块，队列为空时等待数据到达，约 250 ms 超时返回 `-11`。队列最多容纳 128 块，满时丢弃最早的一块。可用连续的 32 位无符号序号检查缺口，缓冲时长取决于实际每块采样数和采样率。重新调谐会清空队列。该接口需要支持缓冲 IQ 的固件。

射频频率、跨度、低通、RBW、带宽均以 Hz 为单位，端口取 1 或 2。解调模式 0 为原始 IQ，1–6 依次为 FM、AM、USB、LSB、CW、IQ，7–15 为 dPMR、DMR、PDT、NXDN-D、NXDN-VD、P25P1、YSF、D-STAR、TETRA，16 为 ADS-B，17 为 GPS L1。GPS 中心频率为 1575420000 Hz。可用模式取决于设备能力。FFT 用 `header.count` 截取，IQ 和音频用头部的 `count` 与 `rate`；ADS-B 成功返回 0 表示当前目标列表为空。GPS 经纬度单位为 10⁻⁷ 度，ADS-B 经纬度单位为 10⁻⁵ 度。应用可返回或主动调用退出函数，用户可按 F5 或长按物理 SHIFT 5 秒退出。

## 信号源

先提交频率（Hz）、电平（整数 dBm）、面板端口、调制类型和参数。类型 0–4 依次为 CW、AM、FM、PM、IQ。调制音频率为 10 Hz–1 MHz，AM 深度用百分比，FM 频偏用 Hz，PM 相偏用度。IQ 支持 I/Q 交换。轮询状态等待 `flags & 1` 就绪，再打开输出。状态位依次为就绪 1、忙 2、已输出 4、IQ 已加载 8、已使用校准 16、错误 32。设备会回报当前电平和本频点上限。有效设置超出本机可用范围时，打开输出会返回错误。改参数前先关输出并等状态回读，退出时宿主释放射频资源。

IQ 片段起止单位为 0.01 秒，结束值 0 表示到文件末尾。IQ WAV 应为双声道 32 位 PCM 或浮点。FM 源 0–4 依次为内部音调、APRS、SSTV、麦克风和语音 WAV。FM 数据参数含频偏（500–10000 Hz）、增益（25–400%）、APRS 码率（1200/9600）、地址/路径/报文和 SSTV 模式（0–14）。无文件参数时使用面板事先选择的对应文件。带文件参数时传 `apps/assets/` 下单个文件名（含扩展名、最多 47 字节 UTF-8，以零结尾）。目前 IQ 和语音支持 WAV，SSTV 支持图片，具体可解码格式由本机引擎决定。

## 声音

声音端点 1 为扬声器，2 为机身麦克风，3 为手咪输入。每次打开一个端点，PCM 为标称 32000 Hz、单声道 float32，幅度范围 −1 到 +1，每次最多 2000 帧。读取返回字节数，成功写入返回 0，`-11` 表示稍后重试。最后一块播放数据后轮询 drain 到 0，再关闭。关闭或强退会释放硬件并丢弃未播放的数据。采集缓冲区最多留存最近 8192 帧。软件解调器可先配置原始 IQ，收到数据后再打开扬声器，一边取 IQ 一边写 32 kHz PCM。播放端暂满时保留待写 PCM 并重试；结束时关闭扬声器，再停止接收。设备的音频、射频收发共享硬件资源，占用冲突返回 `-16`。`kc_audio` 可继续读取接收机的解调 PCM。

## 实测性能

同一台 KC908 五轮配对测试中，整数、单精度 FIR 和 128 MiB 逻辑内存读写的 AOT 中位耗时分别为 **202、137、465 ms**，对应同源 Clang 原生参考的 **57%、129%、71%** 吞吐。计算示例首次启动 54.55 秒，缓存启动 0.24–0.25 秒。800×400 RGB565 全屏分块提交为 4.36 帧/秒，FFT 为 24.45 帧/秒。机身麦克风在 5.020 秒返回 157839 个样本，扬声器 96000 帧在 3.040 秒内排空。Go 实时 FM 解调在 94.1 MHz 连续处理 11120 个 IQ 块，105.633 秒内序号缺口为 0。应用暂停约 0.54 秒时仍无缺块，约 1.55 秒时缓冲溢出 32 块。正常播放的 99 秒观测窗口记录到 2 次 PCM 欠载。不同编译器、数据规模及读取方式会影响结果。[完整数据、指标口径与复现方法](BENCHMARKS.md)

## 实机测试应用

将 SDK 的 `apps/` 内容复制到 SD 卡同名目录，保留 `assets/` 子目录。Bench-compute 测整数、浮点 FIR 和内存，Bench-display 测宿主接口往返和全屏分块提交，Bench-receive 统计波形数据量，Bench-sound 测麦克风与扬声器，Bench-media 验证关闭输出时装载 IQ 与设置 FM 数据源。Bench-source 配置五种调制，并在用户按 ENTER 后请求一次 PORT1、100 MHz、−80 dBm 的短 CW 脉冲；进入该测试前将 PORT1 接至 50 Ω 假负载。各应用结束时按 ENTER 返回。
