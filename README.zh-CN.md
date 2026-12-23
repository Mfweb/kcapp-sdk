# KC908 外部应用 SDK · ABI 1

> **分支说明（`dev`）**：`main` 分支保持与当前已发布的线上 KTOS 固件一致；本 `dev` 分支用于维护面向下一版开发固件的 SDK 文档与增量特性（下文标注「开发版/下版固件」的能力需配合对应固件使用）。

[English](README.md) · [RADIO 硬件调制解调器](#radio-硬件调制解调器) · [实机性能测试与复现方法](BENCHMARKS.md)

将编译出的 `.kcapp` 复制到 SD 卡根目录的 `apps/`，从自制系统 Home 的「应用」启动。三套 SDK 共用 `kc.call`，输出缓冲区由应用持有。返回值为字节数，控制操作成功返回 0。读取未就绪返回 −11，缓冲区过小返回 −105。一次最多传输 32768 字节。RGB565、FFT、IQ 和音频包的头部与数据连续存放，多字节字段使用小端。

SDK 压缩包的 `apps/` 含六个基础示例、六个实机测试应用及其媒体素材，`SHA256SUMS` 包含每个文件的摘要。以下命令均从解压后的 SDK 根目录开始。

## C / C++

在自己的 C 或 C++ 工程中，将 SDK 的 `c/` 目录加入编译器的头文件搜索路径。`kcapp_client.h` 提供类型化调用，底层 ABI 在 `kcapp.h`，LVGL 9 的显示适配器在 `kcapp_lvgl.h`。导出 `KC_MAIN void kc_main(void)`。可以用 Clang 加 wasm-ld，或使用 Zig 0.13 的 `zig cc -target wasm32-freestanding`。

```sh
clang --target=wasm32-unknown-unknown -Oz -nostdlib -Wl,--no-entry -Ic c/examples/receiver.c -o receiver.kcapp
clang --target=wasm32-unknown-unknown -Oz -nostdlib -Wl,--no-entry -Ic c/examples/shift_exit.c -o shift-exit.kcapp
```

`c/examples/modes.c` 可用同一条 C 命令构建，逐项显示本机对 0–19 各模式的配置返回值。`c/examples/receiver.c` 依次获取 FFT、IQ 和 FM 音频。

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

三项对应 Wasm 自定义段 `kcapp.title`、`kcapp.author`、`kcapp.version`，最多分别容纳 95、63、31 字节 UTF-8 文本。另可通过 `--type demod --demod-category <analog|voice|broadcast|nav>` 写入静态类型段 `kcapp.type` 与解调器分类段 `kcapp.demod.category`（对应接收机解调菜单的 4 个分类）。版本按原文显示。更新时省略的字段保留原值，显式传空字符串会清除字段。原有位置参数 `python app_name.py my.kcapp "频谱记录仪"` 仍可使用。默认原地写入，`-o` 可另存。更改元数据后，设备会在下次启动时检查新的内容摘要。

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
| 只读传感器（指南针、倾角、气压、海拔、温度） | kc_sensors | ReadSensors | sensors |
| 只读墙钟（UTC 时间戳与本地时区偏移） | kc_walltime | ReadWallTime | walltime |
| 沙盒持久化目录列表 / 读 / 原子写 / 删除 | kc_store_list / kc_store_read / kc_store_write / kc_store_delete | StoreList / StoreRead / StoreWrite / StoreDelete | store_list / store_read / store_write / store_delete |
| DRM30 / DRM+ 状态、节目列表、文本与配置 | kc_drm_status / kc_drm_services / kc_drm_text / kc_drm_config | ReadDRMStatus / ReadDRMServices / ReadDRMText / DRMConfigure | drm_status / drm_services / drm_text / drm_config |
| 射频端口能力与全双工/双通道支持查询 | kc_caps | ReadCaps | caps |
| 实时基带发射 IQ 写入（流式 / 循环 AWG） | kc_tx_iq_write | TxIQWrite | tx_iq_write |
| 双通道相干接收 IQ 读取（`port = 3`） | kc_dual_iq / kc_dual_iq_wait | ReadDualIQ / WaitDualIQ | dual_iq / wait_dual_iq |
| 查询硬件调制解调器能力（40） | kc_modem_caps | ReadModemCaps | modem_caps |
| 配置或停止硬件解调（41） | kc_modem_config | ModemConfigure | modem_config |
| 读取硬件解调记录（42） | kc_modem_read | ModemRead | modem_read |
| 装载 BPSK / DBPSK 循环发射数据（43） | kc_modem_load | ModemLoad | modem_load |
| 读取接收机托管解调器状态（44） | kc_demod_state | ReadDemodState | demod_state |
| 配置解调器带宽、信号源与状态文本（45） | kc_demod_config | DemodConfigure | demod_config |
| 自定义接收机 MODU / AF 菜单与值列表（46） | kc_demod_menu_set | DemodMenuSet | demod_menu_set |
| 控制悬浮窗几何、模式及 F1–F4 软键（47，F5 固定返回） | kc_demod_overlay | DemodOverlay | demod_overlay |
| 读取菜单、F1–F4、悬浮窗、调谐与触摸事件（48） | kc_demod_event | ReadDemodEvent | demod_event |
| 更新文本悬浮窗内容（49） | kc_demod_overlay_text | DemodOverlayText | demod_overlay_text |

> 解调器类型（`kcapp.type = "demod"`）KCApp 会同时显示在应用列表（带「解调器」标识，点击跳转至接收机 `MODU -> 解调模式` 并聚焦该解调器）与接收机解调模式菜单（带 `KCApp` 特殊标识）；运行期间默认禁用全部发射能力与 TX 相关接口（返回 `-EPERM`），完整示例见 [rust/examples/demod_fm.rs](rust/examples/demod_fm.rs)。

## 传感器、墙钟与沙盒持久化存储

- **只读传感器（`KC_SENSORS`）**：返回 72 字节定长结构，按 `flags` 位掩码指示有效字段（bit0 磁航向、bit1 俯仰/横滚/三轴加速度、bit2 磁力计、bit3 气压/海拔/环境温度、bit4 CPU/RFIC 温度）。宿主仅在应用活跃读取期间按需轮询姿态。
- **只读墙钟（`KC_WALLTIME`）**：返回 UTC Unix 秒/纳秒与本地时区秒偏移；`flags` bit0 表示有效系统时钟、bit1 表示时区有效、bit2 表示软件 GPS 已锁星。
- **沙盒持久化目录（`apps/data/<应用目录>/`）**：目录名由宿主根据已启动的 `.kcapp` 文件名派生，客体不可指定路径或跨应用访问。仅支持单层安全 ASCII 文件名（最长 47 字节，禁止 `/`、`\`、`..`、首尾 `.`、DOS 保留名与 `.kcapp/.aot/.tmp/.part` 后缀）。单文件上限 256 KiB、单应用最多 32 个文件、总配额 2 MiB，单次读写上限 16 KiB。所有写入通过后台存储线程加 `kc_sd_lease` 与原子重命名落盘，不阻塞界面与射频，且不放松 Wasm 进程 `UID 64011` / `RLIMIT_FSIZE=0` 隔离。

## USB3 调试

设备处于自制系统 USB3 MCP 模式时，可使用 `ktos-mcp.exe` 命令行一键上传、启动并实时拉取应用通过 `KC_CONSOLE` 打印的调试日志（图形模式下同样记录到 8 KiB 调试环形缓冲区）：

```sh
ktos-mcp.exe -app-upload sat_tracker.kcapp -app-run -app-tail
ktos-mcp.exe -app-stop
```

在 MCP 客户端中也可直接调用 `app_list`、`app_scan`、`app_upload`、`app_remove`、`app_launch`、`app_stop`、`app_console`。

连续解调时可循环调用 `kc_iq_wait`、`WaitIQ` 或 `wait_iq`。第一次调用开始订阅。队列有数据时立即返回最早的一块，队列为空时等待数据到达，约 250 ms 超时返回 `-11`。队列最多容纳 128 块，满时丢弃最早的一块。可用连续的 32 位无符号序号检查缺口，缓冲时长取决于实际每块采样数和采样率。重新调谐会清空队列。该接口需要支持缓冲 IQ 的固件。

射频频率、跨度、低通、RBW、带宽均以 Hz 为单位，端口取 1（P1）、2（P2）或 3（双向端口机型 P1+P2 相干双通道接收，仅 `demod = 0`，返回交织 `[P1_I, P1_Q, P2_I, P2_Q]` int32 四元组，每块至多 1000 组）。解调模式 0 为原始 IQ，1–6 依次为 FM、AM、USB、LSB、CW、IQ，7–15 为 dPMR、DMR、PDT、NXDN-D、NXDN-VD、P25P1、YSF、D-STAR、TETRA，16 为 ADS-B，17 为 GPS L1，19 为 DRM（DRM30 / DRM+）。GPS 中心频率为 1575420000 Hz；DRM 模式下可使用 `bandwidth` 0（自动）、10000（DRM30 10 kHz）、20000（DRM30 20 kHz）或 100000（DRM+ 100 kHz），并通过 `KC_DRM_*` 读取锁相/SNR/节目/文本或切换节目与解调参数。可用模式取决于设备能力。FFT 用 `header.count` 截取，IQ 和音频用头部的 `count` 与 `rate`；ADS-B 成功返回 0 表示当前目标列表为空。GPS 经纬度单位为 10⁻⁷ 度，ADS-B 经纬度单位为 10⁻⁵ 度。应用可返回或主动调用退出函数；运行期间底部 FN 区域与 F1–F5 按键全部交由应用使用，宿主仅保留长按物理 SHIFT 5 秒强制退出。

## 信号源、双端口同时收发与实时 TX IQ

应用可通过 `KC_CAPS` 查询当前机型的收发端口掩码（`rx_port_mask` / `tx_port_mask`，bit0 = P1、bit1 = P2）、全双工/双发/双收能力标志及各端口频段范围：

- **全双工同时收发**：单向端口机型（U/V/W）允许 **P1 发射 + P2 接收**；双向端口机型（A/B）允许 **P1 发射 + P2 接收** 与 **P2 发射 + P1 接收**，支持先开 RX 再开 TX 或先开 TX 再开 RX，并可独立停止任一侧。当收发共用外置变频本振（如 V5/V6 的 ≤ 1 GHz 或任意机型 > 6 GHz）时，收发频率间隔需在 ±25 MHz 以内，否则返回 `-ERANGE`；同端口冲突返回 `-EBUSY`；KC908B 硬件 GPS 开启时拒绝 P1 发射（`-EPERM`）。
- **双端口相干发射（`port = 3`）**：仅双向端口机型支持，在 P1 与 P2 共享 AD9361 直连 TX 本振的 **1 GHz < f ≤ 6 GHz** 频段内同时驱动双端口输出同一基带信号，按端口各自独立应用发射校准表。
- **双端口相干接收（`port = 3`、`demod = 0`）**：仅双向端口机型支持，通过成对 ADC 采集同步输出 P1 与 P2 基带 IQ（与发射互斥）。
- **实时基带 TX IQ（`modulation = 5` / `KC_MOD_TX_IQ`）**：支持在全双工、单端口或双端口发射下通过 `KC_TX_IQ_WRITE` 写入有符号 16 位交织 `[I, Q]` 样本（采样率 10 kS/s–2.5 MS/s，单次最多 4096 样本）。默认连续流式播放（欠载静音、缓冲满返回 `-11`），设置 `KC_TX_IQ_FLAG_LOOP` 进入循环波形（AWG）模式，设置 `KC_TX_IQ_FLAG_RESET` 清空队列。
- **麦克风采集与实时 TX IQ 并发共存（开发版/下版固件）**：在自制 FPGA 固件上，机身麦克风（`2`）或手咪（`3`）可与实时 TX IQ（`KC_MOD_TX_IQ = 5`）并发工作，支持先开麦再发射、先发射再开麦，以及保持麦克风打开状态下多次重发（re-key），双方可独立启停而互不中断。非实时 TX IQ 发射（如 CW/AM/FM/PM/IQ 文件）、独立扬声器回放以及全双工 RX+TX 仍与麦克风采集互斥（返回 `-16`）。

配置信号源时先提交频率（Hz）、电平（整数 dBm）、面板端口（1/2/3）、调制类型和参数。类型 0–5 依次为 CW、AM、FM、PM、IQ 文件、实时 TX IQ。开发版另支持 6（BPSK）和 7（DBPSK），这两种模式用 `tone_hz` 指定符号率，输出前须先[装载发射数据](#bpsk-和-dbpsk-发射)。调制音频率为 10 Hz–1 MHz（实时 TX IQ 时 `tone_hz` 为默认基带采样率、`mod_value` 为循环标志 0/1），AM 深度用百分比，FM 频偏用 Hz，PM 相偏用度。轮询状态等待 `flags & 1` 就绪，再打开输出。状态位依次为就绪 1、忙 2、已输出 4、IQ 已加载 8、已使用校准 16、错误 32、全双工并发 64、双端口发射 128。设备会回报当前电平和本频点上限。有效设置超出本机可用范围时，打开输出会返回错误。改参数前先关输出并等状态回读，退出时宿主释放射频资源。

IQ 片段起止单位为 0.01 秒，结束值 0 表示到文件末尾。IQ WAV 应为双声道 32 位 PCM 或浮点。FM 源 0–4 依次为内部音调、APRS、SSTV、麦克风和语音 WAV。FM 数据参数含频偏（500–10000 Hz）、增益（25–400%）、APRS 码率（仅 `source = 1` APRS 要求 `1200`/`9600`，开发版/下版固件起其余非 APRS 源放行 `bitrate = 0` 且不改写 APRS 码率设置）、地址/路径/报文和 SSTV 模式（0–14）。无文件参数时使用面板事先选择的对应文件。带文件参数时传 `apps/assets/` 下单个文件名（含扩展名、最多 47 字节 UTF-8，以零结尾）。目前 IQ 和语音支持 WAV，SSTV 支持图片，具体可解码格式由本机引擎决定。

## RADIO 硬件调制解调器

配套的开发版固件和 RADIO FPGA 位流支持 **7 种硬件接收模式和 BPSK、DBPSK 两种发射模式**。应用可直接读取 FPGA 的判决和软值，自行处理帧同步、载波相位模糊和纠错。ABI 1 保留原有的 1–39 号调用，新增的 40–43 号调用见[接口对照](#接口对照)。

先用 `kc_modem_caps(&caps)` 查询能力。`rx_mask` 的第 n 位对应接收模式 `mode`，`tx_mask` 的第 n 位对应信号源调制类型 `modulation`。**收发编号分开定义**，例如 DBPSK 接收用 `KC_MODEM_DBPSK`（4），发射用 `KC_MOD_DBPSK`（7）。应用还需用 `kc_caps` 查询可用端口，实际输出受校准、资源占用和发射权限约束。

### 符号率

收发两端均按每个符号 8 个采样点工作。符号率范围为 1,000–62,500 Bd，有效采样时钟 `caps.clock_hz` 必须是 `8 × baud` 的整数倍。两者相除得到分频值，接收要求为 8–16,384 的偶数，发射要求为 64–16,384 的整数。例如在 40 MHz 时钟下，5,000 Bd 对应的收发分频值均为 1,000。无法精确分频时返回 `-ERANGE`。OOK 记录以采样点计时，8 个采样点对应一个标称符号。

### 接收与记录格式

[只接收的 C 示例](c/examples/modem_rx.c) 默认从 P2 接收 438.500 MHz、5,000 Bd 的 DBPSK 信号，向控制台打印 64 位原始判决。可按接线和信号修改 `rx.port`、`rx.center` 和 `cfg.baud`。在 SDK 根目录用 Zig 0.13 构建示例。

```sh
zig cc -target wasm32-freestanding -Oz -nostdlib "-Wl,--no-entry" -Ic c/examples/modem_rx.c -o modem_rx.kcapp
```

1. 用 `kc_rx_config(&rx)` 配置单个接收端口，设 `demod = 1` 以复用 FM 前端。
2. 用 `kc_modem_config(&cfg)` 设置 `mode`、`baud` 和下表中的参数，未使用的字段填零。调谐期间若返回 `-EAGAIN`（−11），稍后重试。
3. 循环调用 `kc_modem_read(&batch)`，按 `batch.header.count` 解析 `batch.words`。每条记录为 32 位，最低位编号为 0。
4. 结束时将 `mode` 设为 0 并再次调用 `kc_modem_config`，恢复 FM 通道滤波器。调用 `kc_rx_stop()` 释放接收机。

| 接收模式 | 配置参数 | 32 位原始记录 |
|---|---|---|
| 1 OOK | 24 位幅度门限，`0 ≤ low < high` | 位 24 为前一电平，位 23–0 为该电平持续的采样点数，达到上限后饱和 |
| 2 2FSK | `low` 为有符号 16 位中心偏置 | 位 16 为判决，位 15–0 为有符号软值 |
| 3 4FSK | `low` 同 2FSK，`high` 为 1–65,535 的外层门限 | 位 17–16 为格雷码判决，位 15–0 为有符号软值 |
| 4 DBPSK | 弱信号时可设 `flags = KC_MODEM_WEAK` | 位 26 为判决，位 25–13 和 12–0 分别为有符号实部、虚部 |
| 5 DQPSK | `flags = 0` | 位 27–26 为判决，软值同 DBPSK |
| 6 BPSK | 弱信号时可设 `flags = KC_MODEM_WEAK` | 位 31 为判决，位 29–15 和 14–0 分别为有符号 I、Q |
| 7 QPSK | `flags = 0` | 位 31–30 为判决，软值同 BPSK |

`kc_modem_read` 成功时返回 `28 + 4 × count` 字节。只返回 28 字节头部表示队列为空，**值为 0 的记录仍然有效**。标准缓冲区每次最多读取 256 条。通过 `kc_call(KC_MODEM_READ, ...)` 传入更大的缓冲区可一次读取至多 4,096 条。

每次读取都要检查头部的 `epoch`、`fifo_lost`、`ingress_lost` 和 `software_lost`。任一值变化时，应用应重新同步。若 `fifo_lost` 饱和至 16,383，应停止并重新启动采集。

### BPSK 和 DBPSK 发射

1. 调用 `kc_source_config(&source)` 配置信号源。将 `modulation` 设为 `KC_MOD_BPSK`（6）或 `KC_MOD_DBPSK`（7），`tone_hz` 填符号率，`mod_value` 和 `iq_swap` 均填 0。同时收发时使用不同端口。
2. 通过 `kc_source_status` 等待 `KC_SRC_READY`，再调用 `kc_modem_load(words, count)` 装载 1–256 个完整的 32 位字。硬件按数组顺序循环发送，每个字从最低位开始，字间不补位。每次启动前都要重新装载。
3. **装载数据不会开启射频输出。** 获得发射授权后，用 `kc_source_output(1)` 请求输出，再通过 `kc_source_status` 检查 `KC_SRC_OUTPUT` 和 `KC_SRC_ERROR`。正常结束或发生错误时均应调用 `kc_source_stop()`。

## 声音

声音端点 1 为扬声器，2 为机身麦克风，3 为手咪输入。每次打开一个端点，PCM 为标称 32000 Hz、单声道 float32，幅度范围 −1 到 +1，每次最多 2000 帧。读取返回字节数，成功写入返回 0，`-11` 表示稍后重试。最后一块播放数据后轮询 drain 到 0，再关闭。关闭或强退会释放硬件并丢弃未播放的数据。采集缓冲区最多留存最近 8192 帧。

软件解调器可先配置单口原始 IQ（`demod = 0`，端口 `1` 或 `2`），收到数据后再打开扬声器（伴随扬声器），一边取 IQ 一边写 32 kHz PCM。开发版/下版固件起，保持在单口原始 IQ 内调用 `kc_rx_config` 重调谐（切换频率、跨度或带宽等）时，后端会透明保活伴随扬声器而无需手动关闭重开：重调谐短暂暂停期间 `kc_speaker_write` 返回 `-11`（`-EAGAIN`）、`kc_sound_drain` 返回 `0`，原始 IQ 恢复后自动重开播放流并恢复正常写入（真实音频硬件故障仍返回 `-32` / `-EPIPE`）；若在伴随扬声器开启期间尝试切出单口原始 IQ（`demod != 0` 或双口 `port = 3`），会返回 `-16`（`-EBUSY`），需先关闭扬声器再切换模式。播放端暂满时保留待写 PCM 并重试；结束时关闭扬声器，再停止接收。除上述「单口原始 IQ + 伴随扬声器」与「麦克风 + 实时 TX IQ」组合外，设备的音频与射频收发共享硬件资源，占用冲突返回 `-16`。`kc_audio` 可继续读取接收机的解调 PCM。

## 实测性能

同一台 KC908 五轮配对测试中，整数、单精度 FIR 和 128 MiB 逻辑内存读写的 AOT 中位耗时分别为 **202、137、465 ms**，对应同源 Clang 原生参考的 **57%、129%、71%** 吞吐。计算示例首次启动 54.55 秒，缓存启动 0.24–0.25 秒。800×400 RGB565 全屏分块提交为 4.36 帧/秒，FFT 为 24.45 帧/秒。机身麦克风在 5.020 秒返回 157839 个样本，扬声器 96000 帧在 3.040 秒内排空。Go 实时 FM 解调在 94.1 MHz 连续处理 11120 个 IQ 块，105.633 秒内序号缺口为 0。应用暂停约 0.54 秒时仍无缺块，约 1.55 秒时缓冲溢出 32 块。正常播放的 99 秒观测窗口记录到 2 次 PCM 欠载。不同编译器、数据规模及读取方式会影响结果。[完整数据、指标口径与复现方法](BENCHMARKS.md)

## APP示例

SDK 源码树包含功能演示应用、三语言基础示例以及实机性能/硬件测试应用。将编译好的 `.kcapp` 复制到 SD 卡 `apps/` 目录即可运行（功能演示应用的预编译产物位于仓库 `dist/kcapps/`；如需运行媒体测试，请先执行 `python c/bench/make_assets.py apps/assets` 生成素材并随同 `assets/` 目录复制到 SD 卡）。

| 分类 | 应用 / 产物名 | 源码位置 | 语言 | 说明 |
|---|---|---|---|---|
| 功能演示 | 卫星追踪（`sat_tracker.kcapp`） | [c/apps/sat_tracker.c](c/apps/sat_tracker.c)（依赖 `sat_math.h`、`kcapp_gfx.h`） | C | LEO 业余/气象卫星星历预测、指南针/倾角引导、GPS 定位、实时多普勒自动调谐与沙盒保存 QTH 配置（`800 × 454` 图形界面 + 自绘底栏）。 |
| 功能演示 | ISM 信号分析（`ism_analyzer.kcapp`） | [c/apps/ism_analyzer.c](c/apps/ism_analyzer.c)（依赖 `ism_decode.h`、`kcapp_gfx.h`） | C | 433/315/868/915 MHz 原始 IQ（`kc_iq_wait`）实时包络/逻辑波形、脉冲直方图、OOK/EV1527/PT2262 解码、冻结抓包与沙盒日志记录。 |
| 功能演示 | 音频示波器（`audio_scope.kcapp`） | [c/apps/audio_scope.c](c/apps/audio_scope.c)（依赖 `audio_dsp.h`、`kcapp_gfx.h`） | C | 机身麦/手咪/FM 接收机三源切换、实时时域波形与 8 kHz 频谱、DTMF/CW 解码，支持扬声器发射 DTMF/CW 测试音与保存日志。 |
| 功能演示 | 业余无线电信道（`ham_memory.kcapp`） | [c/apps/ham_memory.c](c/apps/ham_memory.c)（依赖 `nfm_dsp.h`、`kcapp_gfx.h`） | C | 从 SD `apps/data/<app>/memories.csv` 读取分区/信道，频谱与 S 表，软件 FM/NFM 接收（噪声静噪、CTCSS 检测、扬声器实时播放），按住 F4 进行 FM 语音发射（仅按住发射，点按不会发射；中继差频、1750 Hz），发射功率限制在该频段校准的最大值，内置默认信道仅接收（`tx_hz` 填 `-` 表示仅接收信道）。**发射前请在发射端口连接天线或 50 Ω 假负载，并仅在持有执照的频段发射**；语音发射默认在麦克风打开时经实时 TX IQ 输出软件 FM（含 CTCSS，需支持麦克风与 TX IQ 并发的固件）；固件 1.5.0 中两者互斥（`-EBUSY`），首次 PTT 遇到互斥后本次运行改用固件 FM 调制器+麦克风数据源（无 CTCSS），`-DTX_IQ_VOICE=0` 始终使用该路径；含信道扫描。 |
| 基础示例 | `00-C-Hello.kcapp` | [c/examples/hello.c](c/examples/hello.c) | C | 最小控制台问候示例，按 ENTER 退出。 |
| 基础示例 | `01-C-Receiver.kcapp` | [c/examples/receiver.c](c/examples/receiver.c) | C | 接收机接口示例：依次配置并读取原始 FFT、IQ 与 FM 解调 PCM。 |
| 基础示例 | `02-Go-Display.kcapp` | [go/examples/display/main.go](go/examples/display/main.go) | Go | 图形与输入示例：绘制红绿蓝 RGB565 色块，旋钮或按键切回控制台打印板型、事件与耗时。 |
| 基础示例 | `03-Rust-Decoders.kcapp` | [rust/examples/decoders.rs](rust/examples/decoders.rs) | Rust | 数字解调器示例：依次验证 DMR、ADS-B、GPS L1、DTMB 与 DRM 配置及状态/数据读取。 |
| 基础示例 | `04-C-Shift-Exit.kcapp` | [c/examples/shift_exit.c](c/examples/shift_exit.c) | C | 死循环不响应常规按键，用于验证长按物理 SHIFT 5 秒宿主强制退出机制。 |
| 基础示例 | `05-C-Modes.kcapp` | [c/examples/modes.c](c/examples/modes.c) | C | 逐项探测本机对 0–19 全部接收解调模式的配置返回值。 |
| 源码示例 | `modem_rx.kcapp`（自行编译） | [c/examples/modem_rx.c](c/examples/modem_rx.c) | C | 查询 RADIO 硬件能力，读取 64 位 DBPSK 判决并检查丢失计数。[构建与运行](#接收与记录格式) |
| 基础示例 | Rust 最小控制台 | [rust/examples/hello.rs](rust/examples/hello.rs) | Rust | 直接调用底层 `kc.call` 的最小 `#![no_std]` 控制台示例，按 ENTER 退出。 |
| 实机测试 | `Bench-compute.kcapp` | [c/bench/compute.c](c/bench/compute.c) | C | CPU 整数、单精度 FIR 浮点与 128 MiB 逻辑内存吞吐基准测试。 |
| 实机测试 | `Bench-display.kcapp` | [c/bench/display.c](c/bench/display.c) | C | 宿主接口往返延迟与 RGB565 全屏分块提交帧率测试。 |
| 实机测试 | `Bench-receive.kcapp` | [c/bench/receive.c](c/bench/receive.c) | C | 接收机 FFT / IQ 波形采集数据量与吞吐统计。 |
| 实机测试 | `Bench-sound.kcapp` | [c/bench/sound.c](c/bench/sound.c) | C | 机身麦克风采样与扬声器 PCM 播放/排空测试。 |
| 实机测试 | `Bench-media.kcapp` | [c/bench/media.c](c/bench/media.c) | C | 信号源关输出状态下验证 IQ 素材装载与 FM 数据源设置（需搭配 `apps/assets/` 素材）。 |
| 实机测试 | `Bench-source.kcapp` | [c/bench/source.c](c/bench/source.c) | C | 配置 5 种调制，按 ENTER 后请求一次 PORT1、100 MHz、−80 dBm 短 CW 脉冲（**进入前请将 PORT1 接至 50 Ω 假负载**）。 |

> 上述实机测试应用在结束时均按 ENTER 返回应用列表；功能演示应用支持通过底部自绘 F5 键正常退出，所有应用运行中均可长按物理 SHIFT 5 秒强制退出。

## 许可证

本项目基于 [MIT 许可证](LICENSE) 开源。
