# KC908 应用 SDK（ABI 1）

[English](README.md) · [性能基准测试](BENCHMARKS.md)

面向 **KC908 / KTOS** 的独立 WebAssembly v1 应用开发包，支持使用 **C、C++、Go（TinyGo）或 Rust** 编写应用，无需 WASI 运行时。将编译得到的 `.kcapp` 文件复制到 SD 卡 `apps/` 目录，即可在 KC908 主界面 **Home → 应用（Apps）** 中启动运行。

## 分支说明

| 分支 | 对应 KTOS 固件 | 说明 |
|---|---|---|
| `main` | **已发布** KTOS 固件 | 主线稳定分支，与当前已发布的 KTOS 固件版本保持兼容。 |
| `dev` | **未发布** KTOS 固件 | 开发分支，用于跟进尚未发布的 KTOS 固件新增 ABI 与 SDK 更新。 |

## 快速构建第一个应用

以下命令均在 SDK 根目录执行。

### C / C++

需要安装 Clang 与 `wasm-ld`（或使用 `zig cc -target wasm32-freestanding`）。在工程中将 SDK 的 `c/` 目录加入头文件搜索路径：`c/kcapp.h` 定义底层 ABI，`c/kcapp_client.h` 提供强类型内联封装，`c/kcapp_lvgl.h` 提供 LVGL 9 分块 RGB565 显示适配。应用入口统一导出为 `KC_MAIN void kc_main(void)`。

```sh
clang --target=wasm32-unknown-unknown -Oz -nostdlib -Wl,--no-entry -Ic c/examples/hello.c -o hello.kcapp
```

### Go（TinyGo）

需要安装 Go（1.24+）、TinyGo 和 Binaryen（`wasm-opt`）。应用使用标准的 `package main` 与 `func main()`，构建脚本会自动保留 TinyGo 运行时初始化并导出 `kc_main`。

```sh
(cd go && python build_app.py -o ../display.kcapp ./examples/display)
```

可通过 `--tinygo` 指定 TinyGo 路径，若 `wasm-opt` 不在 `PATH` 中可通过环境变量 `WASMOPT` 指定。独立 Go 工程可通过 `go mod edit -require=kc908.dev/kcapp@v0.0.0 -replace=kc908.dev/kcapp=/path/to/kcapp-sdk/go` 引用本地 SDK。由于 TinyGo 在该目标上默认使用 leaking 分配器，长时间运行的应用建议复用缓冲区。

### Rust

需要安装 Rust 及 `wasm32-unknown-unknown` 编译目标。应用使用 `#![no_std]` 并导出 `kc_main`。独立工程在 `Cargo.toml` 的 `[dependencies]` 下添加 `kcapp = { path = "/path/to/kcapp-sdk/rust" }`。

```sh
rustup target add wasm32-unknown-unknown
(cd rust && RUSTFLAGS='-C target-cpu=mvp' cargo build --release --target wasm32-unknown-unknown --example decoders)
cp rust/target/wasm32-unknown-unknown/release/examples/decoders.wasm decoders.kcapp
```

在 Windows PowerShell 中，运行 `cargo` 前先设置 `$env:RUSTFLAGS = '-C target-cpu=mvp'`。

## 可选应用元数据（`app_name.py`）

编译得到的 `.kcapp` 可直接运行（未设置名称时列表默认显示文件名）。使用 `app_name.py` 可为任意语言编译出的模块写入或修改 Wasm 自定义段元数据：

```sh
python app_name.py hello.kcapp --name "频谱记录仪" --author "北方实验室" --version "1.2.0"
python app_name.py hello.kcapp --type demod --demod-category analog
python app_name.py hello.kcapp --author ""
```

未指定的字段保持原值，传入空字符串可清除对应字段。使用 `-o output.kcapp` 可另存而不改动原文件，也可使用简化位置参数 `python app_name.py hello.kcapp "频谱记录仪"` 仅修改名称。修改元数据会改变模块哈希，下次启动时会重新触发编译缓存。

| 字段 | Wasm 自定义段名 | 最大 UTF-8 字节数 |
|---|---|---:|
| 显示名称 | `kcapp.title` | 95 |
| 作者 | `kcapp.author` | 63 |
| 版本 | `kcapp.version` | 31 |
| 应用类型 | `kcapp.type`（`app` 或 `demod`） | 15 |
| 解调器分类 | `kcapp.demod.category`（`analog`、`voice`、`broadcast`、`nav`） | 15 |

## 设备运行与调试

- **机内启动**：将 `.kcapp` 复制到 SD 卡 `apps/` 目录，打开 **Home → 应用（Apps）**，旋转旋钮选择应用并按 **Enter** 或 **F1** 启动（**F2** 重新扫描 SD 卡）。首次运行未缓存的应用时，可选择 AOT 本地编译（缓存供后续秒开）或通过快速解释器直接运行。运行期间应用独占整个 800 × 454 画面（含底部 FN 栏与 **F1–F5** 按键），长按实体 **Shift** 键 5 秒始终可强制退出。
- **USB3 远程上传与日志**：在 KTOS USB3 MCP 模式下，可通过 `ktos-mcp` 一键上传、启停并实时拉取 `KC_CONSOLE` 调试输出（控制台与图形模式下均有效）：

```sh
ktos-mcp --app-upload sat_tracker.kcapp --app-run --app-tail
ktos-mcp --app-stop
```

在 MCP 客户端中同样可直接调用 `app_list`、`app_scan`、`app_upload`、`app_remove`、`app_launch`、`app_stop` 与 `app_console`。

## ABI 1 接口对照

三种语言绑定均通过单一 Wasm 导入函数 `kc.call(op, ptr, len)` 与宿主通信。所有结构体均采用定宽小端布局，单次调用最大传输 **32,768 字节**。读取类调用成功时返回写入的字节数，控制类调用成功返回 `0`，失败返回负 Linux `errno`（常见如 `-11` `-EAGAIN`、`-16` `-EBUSY`、`-34` `-ERANGE`、`-105` `-ENOBUFS`、`-1` `-EPERM`）。

绑定源码：[c/kcapp.h](c/kcapp.h) · [c/kcapp_client.h](c/kcapp_client.h) · [go/kcapp.go](go/kcapp.go) · [rust/src/lib.rs](rust/src/lib.rs)

| 操作码 | 功能说明 | C（`kcapp_client.h`） | Go（`kcapp.go`） | Rust（`lib.rs`） |
|---|---|---|---|---|
| 1 | 查询 ABI 版本、屏幕尺寸与板型 | `kc_info` | `ReadInfo` | `info` |
| 2 | 单调毫秒计时（32 位回绕） | `kc_millis` | `ReadMillis` | `millis` |
| 3 | 读取按键事件与有符号旋钮增量 | `kc_key` | `ReadKey` | `key` |
| 4 | UTF-8 控制台输出（单次 ≤ 1024 字节） | `kc_console` | `Console` | `console` |
| 5 | 切换显示模式（`0` 控制台、`1` RGB565 图形） | `kc_screen` | `Screen` | `screen` |
| 6 | 提交 RGB565 像素矩形（`800 × 454` 画布） | `kc_pixels` | `Pixels` | `pixels` |
| 7–8 | 配置 / 释放接收机 | `kc_rx_config` / `kc_rx_stop` | `Configure` / `Stop` | `configure` / `stop` |
| 9 | 读取校准 FFT 频谱（float32 dBm，至多 4096 点） | `kc_fft` | `ReadFFT` | `fft` |
| 10, 27 | 读取最新或阻塞缓冲 IQ（单端口 / 双端口相干） | `kc_iq`、`kc_iq_wait`、`kc_dual_iq`、`kc_dual_iq_wait` | `ReadIQ`、`WaitIQ`、`ReadDualIQ`、`WaitDualIQ` | `iq`、`wait_iq`、`dual_iq`、`wait_dual_iq` |
| 11 | 读取解调后的单声道 float32 PCM 音频 | `kc_audio` | `ReadAudio` | `audio` |
| 12 | 读取 ADS-B 航空目标数组（每条 16 字节） | `kc_adsb` | `ReadADSB` | `adsb` |
| 13 | 读取 GPS 定位、PDOP 与卫星数 | `kc_gps` | `ReadGPS` | `gps` |
| 14 | 立即结束前台应用 | `kc_exit` | `Exit` | `exit` |
| 15 | 读取数字解调器状态文本 | `kc_demod_text` | `DemodText` | `demod_text` |
| 16–19 | 信号源配置、状态回读、RF 输出开关与停机 | `kc_source_config`、`kc_source_status`、`kc_source_output`、`kc_source_stop` | `ConfigureSource`、`ReadSourceStatus`、`SourceOutput`、`SourceStop` | `configure_source`、`source_status`、`source_output`、`source_stop` |
| 20–21 | 信号源 IQ 片段/素材与 FM 数据/素材设置 | `kc_source_iq_slice`、`kc_source_iq_file`、`kc_source_fm_data`、`kc_source_fm_file` | `SourceIQSlice`、`SourceIQFile`、`SourceFMData`、`SourceFMFile` | `source_iq_slice`、`source_iq_file`、`source_fm_data`、`source_fm_file` |
| 22–26 | 声音端点开关、扬声器写入/排空与麦克风读取 | `kc_sound_open`、`kc_sound_close`、`kc_speaker_write`、`kc_sound_drain`、`kc_mic_read` | `SoundOpen`、`SoundClose`、`SpeakerWrite`、`SoundDrain`、`MicRead` | `sound_open`、`sound_close`、`speaker_write`、`sound_drain`、`mic_read` |
| 28 | 只读传感器（指南针、倾角、磁力计、气压、温度） | `kc_sensors` | `ReadSensors` | `sensors` |
| 29 | 只读 UTC 墙钟与本地时区偏移 | `kc_walltime` | `ReadWallTime` | `walltime` |
| 30–33 | 沙盒持久化存储列表 / 读取 / 写入 / 删除 | `kc_store_list`、`kc_store_read`、`kc_store_write`、`kc_store_delete` | `StoreList`、`StoreRead`、`StoreWrite`、`StoreDelete` | `store_list`、`store_read`、`store_write`、`store_delete` |
| 34–37 | DRM30 / DRM+ 状态、节目列表、文本与配置 | `kc_drm_status`、`kc_drm_services`、`kc_drm_text`、`kc_drm_config` | `ReadDRMStatus`、`ReadDRMServices`、`ReadDRMText`、`DRMConfigure` | `drm_status`、`drm_services`、`drm_text`、`drm_config` |
| 38 | 查询射频端口、频段范围与全双工/双通道能力 | `kc_caps` | `ReadCaps` | `caps` |
| 39 | 实时基带发射 IQ 写入（流式 / 循环 AWG） | `kc_tx_iq_write` | `TxIQWrite` | `tx_iq_write` |
| 40–43 | RADIO 硬件调制解调器能力、接收配置/读取与发射装载 | `kc_modem_caps`、`kc_modem_config`、`kc_modem_read`、`kc_modem_load` | `ReadModemCaps`、`ModemConfigure`、`ModemRead`、`ModemLoad` | `modem_caps`、`modem_config`、`modem_read`、`modem_load` |
| 44–49 | 接收机托管解调器状态、配置、菜单、悬浮窗与事件 | `kc_demod_state`、`kc_demod_config`、`kc_demod_menu_set`、`kc_demod_overlay`、`kc_demod_event`、`kc_demod_overlay_text` | `ReadDemodState`、`DemodConfigure`、`DemodMenuSet`、`DemodOverlay`、`ReadDemodEvent`、`DemodOverlayText` | `demod_state`、`demod_config`、`demod_menu_set`、`demod_overlay`、`demod_event`、`demod_overlay_text` |
| 50–51 | 按键事件模式（`0x10xx` 抬起）与实时按住键/PTTx 状态 | `kc_key_config`、`kc_key_state` | `KeyConfig`、`ReadKeyState` | `key_config`、`key_state` |

## 子系统与使用说明

### 按键输入与实时状态

`kc_key` 返回按键事件码（`0x80xx` 按下、`0x40xx` 长按、`0x20xx` 连发，以及通过 `KC_KEY_CONFIG` 启用 `KC_KEY_CFG_RELEASE` 后的 `0x10xx` 抬起事件）及有符号旋钮增量（`code = 0x10000 + index`）。实体与虚拟 PTTx 的键码为 `0x0044`。调用 `KC_KEY_STATE`（`kc_key_state`）可随时读取当前实时按住键位图与 PTTx 状态。

### 接收机、缓冲 IQ 与解调

- **端口与模式**：频率、跨度、低通、RBW 与带宽单位均为 Hz。端口 `1` 为 P1、`2` 为 P2、`3` 为双向机型 P1+P2 相干双通道接收（仅 `demod = 0`，返回交织 `[P1_I, P1_Q, P2_I, P2_Q]` int32 四元组）。解调模式：`0` 原始 IQ、`1–6` 依次为 FM/AM/USB/LSB/CW/IQ、`7–15` 为 dPMR/DMR/PDT/NXDN-D/NXDN-VD/P25P1/YSF/D-STAR/TETRA、`16` 为 ADS-B（经纬度单位 10⁻⁵ 度）、`17` 为 GPS L1（1575.42 MHz，经纬度单位 10⁻⁷ 度）、`19` 为 DRM30/DRM+（带宽 `0` 自动、`10000`、`20000`、`100000` Hz，通过 `KC_DRM_*` 读取与控制）。
- **连续缓冲 IQ**：实时软件解调请配置原始 IQ（`demod = 0`）并循环调用 `kc_iq_wait` / `WaitIQ` / `wait_iq`。首次调用自动订阅 128 块队列（满时丢弃最早块，约 250 ms 超时返回 `-11`）。通过 32 位无符号序号检查缺块；重新调谐会清空队列。

### 信号源、全双工与实时 TX IQ

- 使用 `KC_CAPS`（`kc_caps`）查询 `rx_port_mask`、`tx_port_mask`、频段范围及能力标志（`KC_CAP_DUPLEX`、`KC_CAP_DUAL_RX`、`KC_CAP_DUAL_TX`、`KC_CAP_BIDIRECTIONAL`、`KC_CAP_TX_IQ`、`KC_CAP_HW_GPS_BLOCKS_P1`、`KC_CAP_SHARED_LOW_LO`）。
- **调制模式（`0–7`）**：CW、AM、FM、PM、IQ 文件、实时 TX IQ（`KC_MOD_TX_IQ = 5`）、BPSK（`6`）、DBPSK（`7`）。调用 `kc_source_config` 后需轮询 `kc_source_status` 等待 `KC_SRC_READY`，再通过 `kc_source_output(1)` 开启射频输出；改参数前先关输出，结束时务必调用 `kc_source_stop()`。
- **全双工与双端口相干发射**：异口同时收发支持任意启停顺序（单向端口机型支持 P1 发射 + P2 接收，双向端口机型支持双向任意组合）。当收发共用外置混频本振（`KC_CAP_SHARED_LOW_LO` 或频率高于 6 GHz）时，收发频差须在 ±25 MHz 以内（否则返回 `-ERANGE`）。双向端口机型支持 1–6 GHz 频段内 `port = 3` 双端口相干发射。
- **实时基带 TX IQ（`KC_MOD_TX_IQ = 5`）**：通过 `kc_tx_iq_write` 写入交织有符号 16 位 `[I, Q]` 样本，采样率 10 kS/s–2.5 MS/s，单次至多 4,096 组。默认连续流式播放（队列满返回 `-11`），设置 `KC_TX_IQ_FLAG_LOOP` 进入循环波形（AWG）模式，设置 `KC_TX_IQ_FLAG_RESET` 清空队列。
- **媒体素材**：`KC_SOURCE_IQ_SLICE` 与 `KC_SOURCE_FM_DATA` 可使用面板已选文件，或指定 SD 卡 `apps/assets/` 下的单个文件名（≤ 47 字节 UTF-8）。在 `KC_SOURCE_FM_DATA` 中，仅 APRS（`source = 1`）要求 `bitrate` 为 `1200` 或 `9600`，其他 FM 数据源允许传 `bitrate = 0`。

### 音频与伴随模式

- 声音端点 `1` 为扬声器、`2` 为机身麦克风、`3` 为手咪输入，采用标称 **32 kHz** 单声道 float32 PCM（幅度 `-1.0` 至 `+1.0`，单次至多 2,000 帧）。播放完毕后轮询 `kc_sound_drain` 至 `0` 再关闭扬声器。
- **原始 IQ 伴随扬声器**：先配置单端口原始 IQ（`demod = 0`、`port = 1` 或 `2`），收到 IQ 后打开扬声器即可边收边播。保持在单端口原始 IQ 内重调谐时，伴随扬声器自动保活（短暂暂停期间 `kc_speaker_write` 返回 `-11`、`kc_sound_drain` 返回 `0`）；切出单端口原始 IQ（`demod != 0` 或 `port = 3`）前须先关闭扬声器（否则返回 `-16`）。
- **麦克风与实时 TX IQ 并发**：机身麦（`2`）或手咪（`3`）可与实时 TX IQ（`KC_MOD_TX_IQ = 5`）以任意启停顺序并发运行，包括保持开麦期间多次重发（re-key）。其余射频与音频组合互斥（返回 `-16`）。

### RADIO 硬件调制解调器（操作码 40–43）

使用前先调用 `kc_modem_caps`（40）查询硬件支持（`rx_mask` 位对应接收模式 `1–7`，`tx_mask` 位对应信号源调制 `6–7`）。收发两端均按**每符号 8 采样点**工作，符号率范围 1,000–62,500 Bd，要求 `clock_hz / (8 * baud)` 整除（接收分频须为 `8..16,384` 的偶数，发射分频须为 `64..16,384` 的整数，否则返回 `-ERANGE`）。

- **接收**：先以单端口配置 `demod = 1`，再调用 `kc_modem_config`（41）并循环调用 `kc_modem_read`（42）（返回 `28 + 4 * count` 字节；仅返回 28 字节头表示队列空，`0` 仍为有效记录；默认结构单次最多 256 字，通过 `kc_call` 传入大缓冲区单次最多 4,096 字），退出前设 `mode = 0` 恢复 FM 通道滤波器再调用 `kc_rx_stop()`。若 `epoch`、`fifo_lost`、`ingress_lost` 或 `software_lost` 变化请重新同步；`fifo_lost` 饱和至 `16,383` 时需重启采集。示例见 [c/examples/modem_rx.c](c/examples/modem_rx.c)。

| 接收模式 | 配置参数 | 32 位原始记录（最低位为 bit 0） |
|---|---|---|
| 1 OOK | 24 位幅度门限（`0 ≤ low < high`） | bit 24：前一电平；bit 23–0：饱和持续采样数 |
| 2 2FSK | `low` 为有符号 16 位中心偏置 | bit 16：判决；bit 15–0：有符号软值 |
| 3 4FSK | `low` 为中心偏置，`high` 为正外层门限 | bit 17–16：格雷码判决；bit 15–0：有符号软值 |
| 4 DBPSK | 可选 `KC_MODEM_WEAK` 标志 | bit 26：判决；bit 25–13、12–0：有符号实部/虚部 |
| 5 DQPSK | `flags = 0` | bit 27–26：判决；bit 25–13、12–0：有符号实部/虚部 |
| 6 BPSK | 可选 `KC_MODEM_WEAK` 标志 | bit 31：判决；bit 29–15、14–0：有符号 I/Q |
| 7 QPSK | `flags = 0` | bit 31–30：判决；bit 29–15、14–0：有符号 I/Q |

- **发射**：使用 `KC_MOD_BPSK`（6）或 `KC_MOD_DBPSK`（7）配置信号源，`tone_hz = baud`、`mod_value = iq_swap = 0`。等待 `KC_SRC_READY` 后调用 `kc_modem_load`（43）装载 1–256 个循环发送的 32 位字（低位先发、字间无填充）。装载不会开启射频输出，需通过 `kc_source_output(1)` 发射并在结束时调用 `kc_source_stop()`。

### 接收机托管解调器应用（操作码 44–49）

通过 `app_name.py --type demod --demod-category <analog|voice|broadcast|nav>` 标记的 `.kcapp` 会直接接入接收机 **MODU → 解调模式** 菜单（同时显示在 **Home → 应用** 中并带有解调器标识）。在接收机托管运行期间，实时频谱、瀑布图、调谐与 S 表保持工作，**所有发射接口默认禁用（返回 `-EPERM`）**。通过操作码 44–49 可读取调谐/信号状态、设置中频带宽或抽头源、注册自定义 **MODU / AF** 菜单项（各最多 8 项），并弹出带自定义 **F1–F4** 软键的图形/文本悬浮窗（**F5 固定保留为返回**）。完整示例见 [rust/examples/demod_fm.rs](rust/examples/demod_fm.rs)。

### 传感器、墙钟与沙盒存储

- **传感器（`KC_SENSORS`）**：只读 72 字节遥测结构，通过 `flags` 位掩码指示磁航向、俯仰/横滚/三轴加速度、磁力计、气压/海拔/环境温度及 CPU/RFIC 温度的有效性。
- **墙钟（`KC_WALLTIME`）**：只读 UTC Unix 秒/纳秒、本地时区秒偏移及有效/GPS 锁星标志。
- **沙盒持久化存储（`KC_STORE_*`）**：按 `.kcapp` 文件名隔离的独立持久化目录 `apps/data/<app>/`。仅允许单层安全 ASCII 文件名（≤ 47 字节，禁止路径分隔符、`..`、首尾 `.`、保留名以及 `.kcapp`/`.aot`/`.tmp`/`.part` 后缀）。配额上限：单文件 256 KiB、单应用 32 个文件与总计 2 MiB、单次读写 16 KiB，采用原子写入并严格隔离应用间与宿主文件系统访问。

## 示例、基准测试与单元测试

将编译出的 `.kcapp` 复制到 SD 卡 `apps/` 目录即可运行。如需运行 `c/bench/media.c`，请先执行 `python c/bench/make_assets.py apps/assets` 生成素材并将 `assets/` 一同复制到 SD 卡。

| 分类 | 源码路径 | 语言 | 说明 |
|---|---|---|---|
| 功能演示 | [c/apps/sat_tracker.c](c/apps/sat_tracker.c) | C | LEO 业余/气象卫星过境预测，带指南针/倾角引导、GPS、实时多普勒调谐与沙盒 QTH 存储（`800 × 454` 界面）。 |
| 功能演示 | [c/apps/ism_analyzer.c](c/apps/ism_analyzer.c) | C | 315/433/868/915 MHz 缓冲 IQ（`kc_iq_wait`）包络/逻辑示波器、脉宽直方图、OOK/EV1527/PT2262 解码、冻结抓包与日志导出。 |
| 功能演示 | [c/apps/audio_scope.c](c/apps/audio_scope.c) | C | 机身麦/手咪/FM 接收机三源音频示波器，含实时波形、8 kHz 频谱、DTMF/CW 解码、测试音输出与日志导出。 |
| 功能演示 | [c/apps/ham_memory.c](c/apps/ham_memory.c) | C | 分区/记忆信道浏览（`memories.csv`）、频谱与 S 表、带静噪与 CTCSS 的软件 FM/NFM 接收、信道扫描及按住 F4 的 FM 语音发射（中继差频与 1750 Hz 突发音，**发射前请接天线或 50 Ω 假负载**）。 |
| 基础示例 | [c/examples/hello.c](c/examples/hello.c) | C | 最小控制台问候示例，按 Enter 退出。 |
| 基础示例 | [c/examples/receiver.c](c/examples/receiver.c) | C | 依次配置原始接收读取 FFT 与 IQ，随后切至 FM 读取解调 PCM。 |
| 基础示例 | [c/examples/modes.c](c/examples/modes.c) | C | 探测当前设备对 0–19 各接收解调模式的配置返回值。 |
| 基础示例 | [c/examples/shift_exit.c](c/examples/shift_exit.c) | C | 不轮询按键的循环示例，用于测试长按实体 Shift 5 秒强制退出。 |
| 基础示例 | [c/examples/modem_rx.c](c/examples/modem_rx.c) | C | 只接收 RADIO 硬件调制解调器示例，打印 64 位 DBPSK 判决与丢失计数。 |
| 基础示例 | [go/examples/display/main.go](go/examples/display/main.go) | Go | 绘制 RGB565 色块，旋钮或按键切回控制台打印设备信息与事件。 |
| 基础示例 | [rust/examples/hello.rs](rust/examples/hello.rs) | Rust | 直接调用底层 `kc.call` 的最小 `#![no_std]` 控制台示例。 |
| 基础示例 | [rust/examples/decoders.rs](rust/examples/decoders.rs) | Rust | 演示 DMR、ADS-B、GPS L1、DTMB 与 DRM 接收机配置及状态读取。 |
| 基础示例 | [rust/examples/demod_fm.rs](rust/examples/demod_fm.rs) | Rust | 完整的接收机托管 FM/AM 解调器扩展示例，含自定义菜单与悬浮窗。 |
| 基准测试 | [c/bench/compute.c](c/bench/compute.c) | C | 整数、单精度 FIR 与 128 MiB 逻辑内存吞吐基准测试。 |
| 基准测试 | [c/bench/display.c](c/bench/display.c) | C | 同步宿主调用延迟与全屏 RGB565 分块提交帧率测试。 |
| 基准测试 | [c/bench/receive.c](c/bench/receive.c) | C | 接收机 FFT、IQ 与 FM 音频轮询吞吐测试。 |
| 基准测试 | [c/bench/sound.c](c/bench/sound.c) | C | 机身麦克风采样与扬声器 PCM 播放/排空测试。 |
| 基准测试 | [c/bench/media.c](c/bench/media.c) | C | 关输出状态下验证 IQ 素材装载与 FM 数据源配置（需搭配 `apps/assets/`）。 |
| 基准测试 | [c/bench/source.c](c/bench/source.c) | C | 配置各调制模式，按 Enter 后触发 PORT1、100 MHz、−80 dBm 短 CW 脉冲（**运行前请将 PORT1 接至 50 Ω 假负载**）。 |

### 实测性能

在 KC908 五轮配对实测中，缓存 AOT 计算中位耗时分别为 **202 ms**（1200 万次整数更新）、**137 ms**（单精度 FIR）与 **465 ms**（128 MiB 逻辑内存读写）；全屏 RGB565 提交达 **4.36 帧/秒**，FFT 达 **24.45 帧/秒**，缓存启动仅需 **0.24–0.25 秒**（首次冷编译 54.55 秒）。完整数据与复现方法见 [BENCHMARKS.md](BENCHMARKS.md)。

### 运行主机侧测试

```sh
# 元数据 CLI 单元测试（仅需 Python）
python tests/test_metadata.py

# 功能演示应用 DSP / 轨道计算主机单元测试
cc -Ic/apps tests/test_apps_dsp.c -lm -o test_apps_dsp && ./test_apps_dsp

# 跨语言 ABI 字节布局测试（需 Clang/Zig、TinyGo、rustc、Node.js；校验 45 项 ABI 调用）
python tests/abi/run.py
```

## 许可证

本项目基于 [MIT License](LICENSE) 开源。
