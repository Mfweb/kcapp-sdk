/*
 * Copyright (c) 2026 Mfweb <h@i2s.io>
 * Created: 2026-11-24
 * SPDX-License-Identifier: MIT
 */

#ifndef KCAPP_H
#define KCAPP_H
#include <stdint.h>
/* ABI 1: little endian, one foreground application. Export void kc_main(void).
 * All calls return bytes produced or a negative Linux errno. No WASI required. */
enum kc_app_op {
    KC_INFO = 1,
    KC_MILLIS,
    KC_KEY,
    KC_CONSOLE,
    KC_SCREEN,
    KC_PIXELS,
    KC_RX_CONFIG,
    KC_RX_STOP,
    KC_FFT,
    KC_IQ,
    KC_AUDIO,
    KC_ADSB,
    KC_GPS,
    KC_EXIT,
    KC_DEMOD_TEXT,
    KC_SOURCE_CONFIG,
    KC_SOURCE_STATUS,
    KC_SOURCE_OUTPUT,
    KC_SOURCE_STOP,
    KC_SOURCE_IQ_SLICE,
    KC_SOURCE_FM_DATA,
    KC_SOUND_OPEN,
    KC_SPEAKER_WRITE,
    KC_MIC_READ,
    KC_SOUND_CLOSE,
    KC_SOUND_DRAIN,
    KC_IQ_WAIT,
    KC_SENSORS,
    KC_WALLTIME,
    KC_STORE_LIST,
    KC_STORE_READ,
    KC_STORE_WRITE,
    KC_STORE_DELETE,
    KC_DRM_STATUS,
    KC_DRM_SERVICES,
    KC_DRM_TEXT,
    KC_DRM_CONFIG,
    KC_CAPS,
    KC_TX_IQ_WRITE,
    KC_MODEM_CAPS,
    KC_MODEM_RX_CONFIG,
    KC_MODEM_READ,
    KC_MODEM_TX_LOAD,
    KC_DEMOD_STATE,
    KC_DEMOD_CONFIG,
    KC_DEMOD_MENU_SET,
    KC_DEMOD_OVERLAY,
    KC_DEMOD_EVENT,
    KC_DEMOD_OVERLAY_TEXT,
    KC_KEY_CONFIG,
    KC_KEY_STATE
};
enum { KC_WIDTH = 800, KC_HEIGHT = 454, KC_PACKET_MAX = 32768 };
enum { KC_PORT_P1 = 1, KC_PORT_P2 = 2, KC_PORT_BOTH = 3 };
enum {
    KC_MOD_CW = 0,
    KC_MOD_AM = 1,
    KC_MOD_FM = 2,
    KC_MOD_PM = 3,
    KC_MOD_IQ_FILE = 4,
    KC_MOD_TX_IQ = 5,
    KC_MOD_BPSK = 6,
    KC_MOD_DBPSK = 7
};

/* RADIO hardware modem. RX modes are independent of source modulation IDs. */
enum {
    KC_MODEM_OFF,
    KC_MODEM_OOK,
    KC_MODEM_2FSK,
    KC_MODEM_4FSK,
    KC_MODEM_DBPSK,
    KC_MODEM_DQPSK,
    KC_MODEM_BPSK,
    KC_MODEM_QPSK
};
enum { KC_MODEM_WEAK = 1, KC_MODEM_MAX_WORDS = 256, KC_MODEM_MAX_RX_WORDS = 4096 };
typedef struct {
    uint32_t version, clock_hz, rx_mask, tx_mask; /* bit n = RX mode or source ID n */
} kc_app_modem_caps;
/* Configure single-port FM RX first. mode=0 restores the normal FM plan.
 * OOK: low/high magnitude. FSK: signed center and outer threshold (4FSK).
 * PSK: thresholds zero. WEAK applies only to BPSK and DBPSK. */
typedef struct {
    uint32_t mode, baud, flags;
    int32_t low;
    uint32_t high;
} kc_app_modem_rx;
/* READ returns sizeof(header) + count*4 bytes, including valid zero words.
 * Larger READ buffers can hold up to KC_MODEM_MAX_RX_WORDS after the header.
 * Loss counters are relative to this run. Resynchronize on any change or new epoch.
 * TX: source.tone_hz = baud, mod_value = iq_swap = 0. TX_LOAD accepts
 * 1..256 cyclic uint32_t words, LSB first. Only SOURCE_OUTPUT arms RF. */
typedef struct {
    uint32_t mode, baud, count, fifo_lost, ingress_lost, software_lost, epoch;
} kc_app_modem_header;
typedef struct {
    kc_app_modem_header header;
    uint32_t words[KC_MODEM_MAX_WORDS];
} kc_app_modem_batch;
typedef struct {
    uint32_t abi, width, height, board;
} kc_app_info;
/* demod 0=raw IQ and FFT, 1..15 receiver modes, 16=ADS-B, 17=GPS L1, 19=DRM.
 * center in Hz, span in Hz, RF input port (1=P1, 2=P2, 3=P1+P2 coherent dual RX
 * with demod=0). For DRM, bandwidth selects profile: 0=auto, 10000=DRM30 10k,
 * 20000=DRM30 20k, 100000=DRM+ 100k. */
typedef struct {
    uint64_t center;
    uint32_t span, port, demod, lowpass, rbw, bandwidth;
} kc_app_rx;
typedef struct {
    uint16_t x, y, w, h;
} kc_app_rect;
/* KC_IQ/KC_AUDIO: header then signed int32 I,Q pairs (or interleaved
 * [P1_I,P1_Q,P2_I,P2_Q] int32 quads when RX port=KC_PORT_BOTH), or float32 mono. */
typedef struct {
    uint32_t sequence, rate, mode, count;
    uint64_t center;
} kc_app_block;
/* KC_FFT: header then count float32 dBm bins, first_hz inclusive, last_hz exclusive. */
typedef struct {
    uint32_t sequence, count;
    int64_t first_hz, last_hz;
} kc_app_fft;
typedef struct {
    uint32_t icao, flags;
    int32_t latitude_e5, longitude_e5;
} kc_app_aircraft;
typedef struct {
    int32_t latitude_e7, longitude_e7, msl_cm;
    uint16_t pdop_centi;
    uint8_t used, flags;
} kc_app_fix;
enum {
    KC_KEY_MASK_EVENT = 0xf000u,
    KC_KEY_MASK_CODE = 0x00ffu,
    KC_KEY_EV_PRESS = 0x8000u,
    KC_KEY_EV_LONG = 0x4000u,
    KC_KEY_EV_REPEAT = 0x2000u,
    KC_KEY_EV_RELEASE = 0x1000u,
    KC_KEY_CODE_PTT = 0x0044u,
    KC_KEY_CFG_RELEASE = 1u
};
typedef struct {
    uint32_t code;
    int32_t delta;
} kc_app_key;
/* Live held-key snapshot returned by KC_KEY_STATE (opcode 51). */
typedef struct {
    uint64_t held_lo; /* Held key bitmask for codes 0..63 (bit k = key code k) */
    uint64_t held_hi; /* Held key bitmask for codes 64..127 (PTTx = 68 -> bit 4) */
    uint32_t ptt;     /* Authoritative physical/virtual PTTx state: 1 = held, 0 = released */
    uint32_t flags;   /* Active KC_KEY_CONFIG flags */
} kc_app_key_state;
typedef struct {
    uint64_t hz;
    int32_t dbm;
    uint32_t port, modulation, tone_hz, mod_value, iq_swap;
} kc_app_source;
typedef struct {
    uint64_t hz;
    int32_t dbm, max_dbm;
    uint32_t flags, modulation, load_percent, play_percent;
} kc_app_source_status;
enum {
    KC_SRC_READY = 1,
    KC_SRC_BUSY = 2,
    KC_SRC_OUTPUT = 4,
    KC_SRC_IQ_LOADED = 8,
    KC_SRC_CALIBRATED = 16,
    KC_SRC_ERROR = 32,
    KC_SRC_DUPLEX = 64,
    KC_SRC_DUAL_PORT = 128
};
typedef struct {
    uint32_t start_cs, end_cs;
} kc_app_slice;
/* Existing front-panel media selection. Source 0=tone, 1=APRS, 2=SSTV, 3=mic, 4=voice WAV. */
typedef struct {
    uint32_t source, deviation, gain_percent, bitrate, sstv_mode;
    char callsign[16], destination[16], path[80], information[257];
    uint8_t reserved[3];
} kc_app_fm_data;
/* Optional bounded leaf under apps/assets/ on the SD card. The short request selects front-panel
 * media. */
typedef struct {
    kc_app_slice slice;
    char asset[48];
} kc_app_iq_file;
typedef struct {
    kc_app_fm_data fm;
    char asset[48];
} kc_app_fm_file;
enum {
    KC_SOUND_SPEAKER = 1,
    KC_SOUND_BOARD_MIC = 2,
    KC_SOUND_HAND_MIC = 3,
    KC_SOUND_RATE = 32000,
    KC_SOUND_MAX_FRAMES = 2000
};
enum {
    KC_SENSOR_HEADING = 1,
    KC_SENSOR_TILT = 2,
    KC_SENSOR_MAG = 4,
    KC_SENSOR_ENV = 8,
    KC_SENSOR_THERMAL = 16
};
/* Read-only attitude and environment telemetry from the UI host. */
typedef struct {
    uint32_t flags, attitude_age_ms, env_age_ms, reserved;
    float heading_deg, pitch_deg, roll_deg;
    float pressure_pa, altitude_m, env_temp_c, cpu_temp_c, rfic_temp_c;
    float accel_g[3];
    float mag_ut[3];
} kc_app_sensors;
enum { KC_TIME_VALID = 1, KC_TIME_TZ_VALID = 2, KC_TIME_GPS_LOCKED = 4 };
/* Read-only UTC wall clock and configured local timezone offset. */
typedef struct {
    int64_t unix_sec;
    uint32_t nsec;
    int32_t tz_offset_sec;
    uint32_t flags, reserved;
} kc_app_walltime;
/* Sandboxed per-app persistent storage under SD apps/data/<app>/. Flat leaf names only. */
enum {
    KC_STORE_NAME_MAX = 48,
    KC_STORE_MAX_FILES = 32,
    KC_STORE_FILE_MAX = 262144,
    KC_STORE_QUOTA_MAX = 2097152,
    KC_STORE_CHUNK_MAX = 16384,
    KC_STORE_WRITE_TRUNC = 1,
    KC_STORE_WRITE_APPEND = 2
};
typedef struct {
    char name[KC_STORE_NAME_MAX];
    uint32_t size, mtime_sec;
} kc_app_store_entry;
typedef struct {
    char name[KC_STORE_NAME_MAX];
    uint32_t offset, max_bytes;
} kc_app_store_read;
typedef struct {
    char name[KC_STORE_NAME_MAX];
    uint32_t offset, size, flags, reserved;
} kc_app_store_write;
/* Digital Radio Mondiale (DRM30 / DRM+, demod = 19) telemetry and control. */
enum {
    KC_DEMOD_DRM = 19,
    KC_APP_DRM_MAX_SERVICES = 4,
    KC_APP_DRM_LABEL_MAX = 40,
    KC_APP_DRM_TEXT_MAX = 132,
    KC_APP_DRM_ACTIVE_NONE = 0xff,
    KC_APP_DRM_SNR_INVALID = -32768,
    KC_APP_DRM_LOCK_TIME = 1,
    KC_APP_DRM_LOCK_FRAME = 2,
    KC_APP_DRM_LOCK_FAC = 4,
    KC_APP_DRM_LOCK_SDC = 8,
    KC_APP_DRM_LOCK_MSC = 16,
    KC_APP_DRM_LOCK_AUDIO = 32,
    KC_APP_DRM_LOCK_MUTED_CRC = 64,
    KC_APP_DRM_LOCK_OVERLOAD = 128,
    KC_APP_DRM_PROFILE_AUTO = 0,
    KC_APP_DRM_PROFILE_DRM30_10K = 1,
    KC_APP_DRM_PROFILE_DRM30_20K = 2,
    KC_APP_DRM_PROFILE_DRMP_100K = 3,
    KC_APP_DRM_IQ_AUTO = 0,
    KC_APP_DRM_IQ_NORMAL = 1,
    KC_APP_DRM_IQ_INVERT = 2,
    KC_APP_DRM_SVC_AUDIO = 1,
    KC_APP_DRM_SVC_DATA = 2,
    KC_APP_DRM_SVC_HAS_TEXT = 4,
    KC_APP_DRM_SVC_STEREO = 8,
    KC_APP_DRM_TEXT_VALID = 1,
    KC_APP_DRM_CFG_SERVICE = 1,
    KC_APP_DRM_CFG_PROFILE = 2,
    KC_APP_DRM_CFG_STEREO = 4,
    KC_APP_DRM_CFG_IQ_INVERT = 8,
    KC_APP_DRM_CFG_RESET = 16
};
typedef struct {
    uint8_t state, lock_flags, robustness_mode, spectrum_occ;
    uint8_t interleaver, sdc_qam, msc_qam, protection_a;
    uint8_t protection_b, profile_mode, service_count, active_service;
    uint8_t audio_codec, audio_channels, stereo, iq_invert;
    uint16_t audio_rate_hz, audio_bitrate_100bps;
    int16_t snr_db_x10, doppler_hz_x10;
    int32_t cfo_hz_x10, sro_ppm_x10;
    uint32_t iq_sample_rate_hz, services_rev, text_rev;
    uint32_t fac_ok, fac_err, sdc_ok, sdc_err, msc_ok, msc_err;
    uint32_t audio_frames_ok, audio_underruns, iq_overruns;
    uint64_t tuned_hz;
} kc_app_drm_status;
typedef struct {
    uint32_t service_id;
    uint8_t flags, codec, language, pty;
    uint16_t bitrate_100bps, reserved;
    char label[KC_APP_DRM_LABEL_MAX];
} kc_app_drm_service;
typedef struct {
    uint32_t text_rev;
    uint8_t service_index, flags, reserved[2];
    char text[KC_APP_DRM_TEXT_MAX];
} kc_app_drm_text;
typedef struct {
    uint32_t mask;
    uint8_t service_index, profile_mode, stereo_enable, iq_invert_mode;
} kc_app_drm_config;
/* RF port and concurrent duplex capability snapshot returned by KC_CAPS. */
enum {
    KC_CAP_DUPLEX = 1,
    KC_CAP_DUAL_RX = 2,
    KC_CAP_DUAL_TX = 4,
    KC_CAP_BIDIRECTIONAL = 8,
    KC_CAP_TX_IQ = 16,
    KC_CAP_HW_GPS_BLOCKS_P1 = 32,
    KC_CAP_SHARED_LOW_LO = 64
};
typedef struct {
    uint32_t rx_port_mask, tx_port_mask, flags, tx_iq_max_samples;
    uint64_t rx_min_hz[2], rx_max_hz[2];
    uint64_t tx_min_hz[2], tx_max_hz[2];
    uint64_t dual_tx_min_hz, dual_tx_max_hz;
} kc_app_caps;
/* Real-time baseband TX IQ streaming and cyclic AWG playback (KC_MOD_TX_IQ = 5).
 * KC_TX_IQ_WRITE: header followed by count interleaved signed int16 [I,Q] pairs. */
enum {
    KC_TX_IQ_MIN_RATE = 10000,
    KC_TX_IQ_MAX_RATE = 2500000,
    KC_TX_IQ_MAX_SAMPLES = 4096,
    KC_TX_IQ_FLAG_LOOP = 1,
    KC_TX_IQ_FLAG_RESET = 2
};
typedef struct {
    uint32_t sample_rate_hz, count, flags, reserved;
} kc_app_tx_iq;
/* Receiver-hosted demodulator extension (kcapp.type = "demod", kcapp.demod.category =
 * analog|voice|broadcast|nav). TX functions are disabled and return -EPERM by default. */
enum {
    KC_DEMOD_CAT_ANALOG = 0,
    KC_DEMOD_CAT_VOICE = 1,
    KC_DEMOD_CAT_BROADCAST = 2,
    KC_DEMOD_CAT_NAV = 3
};
enum {
    KC_DEMOD_FLAG_RUNNING = 1,
    KC_DEMOD_FLAG_DEMOD_OFF = 2,
    KC_DEMOD_FLAG_MUTED = 4,
    KC_DEMOD_FLAG_OVERLAY_OPEN = 8,
    KC_DEMOD_FLAG_SIGNAL_VALID = 16,
    KC_DEMOD_FLAG_TX_DISABLED = 32
};
typedef struct {
    uint64_t center_hz, demod_hz;
    uint32_t span_hz, bandwidth_hz, port, flags;
    int32_t signal_dbm_x10;
    uint32_t volume_pct;
    uint16_t overlay_w, overlay_h;
    uint32_t reserved;
} kc_app_demod_state;
enum {
    KC_DEMOD_CFG_BANDWIDTH = 1,
    KC_DEMOD_CFG_SOURCE = 2,
    KC_DEMOD_CFG_STATUS = 4,
    KC_DEMOD_CFG_BW_DISPLAY = 8,
    KC_DEMOD_STATUS_MAX = 96
};
typedef struct {
    uint32_t mask, bandwidth_hz, source_mode, bw_display;
    char status_text[KC_DEMOD_STATUS_MAX];
} kc_app_demod_config;
enum {
    KC_MENU_TARGET_MODU = 0,
    KC_MENU_TARGET_AF = 1,
    KC_MENU_MAX_ITEMS = 8,
    KC_MENU_MAX_OPTIONS = 12,
    KC_MENU_LABEL_MAX = 24,
    KC_MENU_VALUE_MAX = 20,
    KC_MENU_ITEM_CHOICE = 0,
    KC_MENU_ITEM_ACTION = 1,
    KC_MENU_ITEM_OVERLAY = 2,
    KC_MENU_FLAG_CYCLE = 1
};
typedef struct {
    uint8_t id, kind, flags, option_count;
    uint8_t selected, reserved[3];
    char label[KC_MENU_LABEL_MAX];
    char options[KC_MENU_MAX_OPTIONS][KC_MENU_VALUE_MAX];
} kc_app_menu_item;
typedef struct {
    uint32_t target, count;
    kc_app_menu_item items[KC_MENU_MAX_ITEMS];
} kc_app_menu;
enum {
    KC_OVERLAY_FLAG_VISIBLE = 1,
    KC_OVERLAY_FLAG_UPDATE_ONLY = 2,
    KC_OVERLAY_FLAG_GRAPHICS = 4,
    KC_OVERLAY_TITLE_MAX = 32,
    KC_OVERLAY_STATUS_MAX = 48,
    KC_OVERLAY_SOFT_MAX = 24,
    KC_OVERLAY_TEXT_MAX = 2048
};
typedef struct {
    uint32_t flags;
    uint16_t x, y, w, h;
    char title[KC_OVERLAY_TITLE_MAX];
    char status[KC_OVERLAY_STATUS_MAX];
    char soft[4][KC_OVERLAY_SOFT_MAX]; /* F1..F4 labels; F5 is always reserved as Back. */
} kc_app_overlay;
enum {
    KC_DEMOD_EVT_MENU = 1,
    KC_DEMOD_EVT_SOFTKEY = 2,
    KC_DEMOD_EVT_OVERLAY = 3,
    KC_DEMOD_EVT_TUNE = 4,
    KC_DEMOD_EVT_TOUCH = 5
};
typedef struct {
    uint32_t kind, target, item_id;
    int32_t value, extra;
} kc_app_demod_event;
static inline int kc_app_writes(unsigned op) {
    return op == KC_CONSOLE || op == KC_SCREEN || op == KC_PIXELS || op == KC_RX_CONFIG ||
           op == KC_SOURCE_CONFIG || op == KC_SOURCE_OUTPUT || op == KC_SOURCE_IQ_SLICE ||
           op == KC_SOURCE_FM_DATA || op == KC_SOUND_OPEN || op == KC_SPEAKER_WRITE ||
           op == KC_STORE_READ || op == KC_STORE_WRITE || op == KC_STORE_DELETE ||
           op == KC_DRM_CONFIG || op == KC_TX_IQ_WRITE || op == KC_MODEM_RX_CONFIG ||
           op == KC_MODEM_TX_LOAD || op == KC_DEMOD_CONFIG || op == KC_DEMOD_MENU_SET ||
           op == KC_DEMOD_OVERLAY || op == KC_DEMOD_OVERLAY_TEXT || op == KC_KEY_CONFIG;
}
/* KC_SCREEN payload is uint32_t: 0 text, 1 RGB565. KC_KEY knob code = 0x10000 + index.
 * KC_KEY_CONFIG payload is uint32_t bitmask (KC_KEY_CFG_RELEASE enables 0x10xx key-up events). */
#ifdef __wasm__
#ifdef __cplusplus
extern "C" {
#endif
__attribute__((import_module("kc"), import_name("call"))) int32_t kc_call(int32_t op, void *data,
                                                                          uint32_t capacity);
#ifdef __cplusplus
}
#endif
__attribute__((noreturn)) static inline void kc_exit(void) {
    kc_call(KC_EXIT, (void *)0, 0);
    __builtin_trap();
    for (;;) {
    }
}
#ifdef __cplusplus
#define KC_MAIN extern "C" __attribute__((export_name("kc_main")))
#else
#define KC_MAIN __attribute__((export_name("kc_main")))
#endif
#endif
#endif
