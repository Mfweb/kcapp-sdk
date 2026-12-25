/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

/* KCApp: Ham radio memory channels (zones, memories, spectrum, FM voice RX/TX)
 * Showcases: KC_RX_CONFIG(demod=0) + KC_IQ_WAIT software FM demodulation with noise squelch and
 *            CTCSS detection, KC_SPEAKER_WRITE live audio, KC_MIC_READ + software FM modulation
 *            streamed through KC_SOURCE_CONFIG(KC_MOD_TX_IQ) / KC_TX_IQ_WRITE, KC_FFT, KC_CAPS,
 *            KC_STORE_* channel import and settings.
 *
 * Channel list: SD apps/data/<app>/memories.csv, one memory per line:
 *   zone,name,rx_hz,tx_hz,ctcss_tx_x10,ctcss_rx_x10,mode      (mode FM or NFM)
 * tx_hz 0 = simplex, "-" = receive only. Zone names are cut to 7 characters. The built-in
 * defaults used without a memories.csv are receive only.
 * Lines starting with '#' are comments; "# callsign XX0XX" sets the header callsign.
 */
#include "nfm_dsp.h"

/* Voice TX prefers software FM (CTCSS, 1750 Hz) streamed through live TX IQ with the mic open.
 * Firmware 1.5.0 (KC908V) keeps the TX IQ source busy (-16) while the mic is open, so the first
 * failure switches to the firmware's own FM modulator with the mic as its data source (no CTCSS)
 * for the rest of the session. Build with -DTX_IQ_VOICE=0 to always use the firmware FM path. */
#ifndef TX_IQ_VOICE
#define TX_IQ_VOICE 1
#endif

#define CFG_MAGIC 0x484d4532u /* bumped when defaults change meaning */

enum {
    MAX_ZONES = 16,
    MAX_CHANNELS = 512,
    NAME_MAX = 16,
    ZONE_MAX = 8,
    RX_SPAN = 100000,
    RX_IF_HZ = 25000,
    TX_AMPLITUDE = 22000,
    TX_TIMEOUT_MS = 180000,
    AUDIO_RING = 16384,
    AUDIO_PREBUFFER = 3200, /* 100 ms before the speaker starts */
    LIST_ROWS = 16
};

typedef struct {
    char name[NAME_MAX];
    uint32_t rx_lo, rx_hi, tx_lo, tx_hi;
    uint16_t ctcss_tx, ctcss_rx; /* tenths of a hertz, 0 = none */
    uint8_t zone, nfm, rx_only;
} memory;

typedef struct {
    char label[ZONE_MAX];
    uint16_t first, count;
} zone;

enum { K_CHANNEL, K_ZONE, K_VOLUME, K_SQUELCH, K_POWER, K_MIC, K_MICSRC, K_PORTS, K_SCAN, K_COUNT };
static const char *const KNOB_NAMES[K_COUNT] = {"CHANNEL", "ZONE", "VOLUME", "SQUELCH", "TX POWER",
                                                "MIC GAIN", "MIC", "PORTS", "SCAN"};
enum { SCAN_OFF, SCAN_ZONE, SCAN_ALL, SCAN_MODES };
static const char *const SCAN_NAMES[SCAN_MODES] = {"OFF", "THIS ZONE", "ALL ZONES"};
enum { SCAN_SETTLE = 4000 /* 125 ms of fresh audio */, SCAN_TIMEOUT_MS = 1000, SCAN_HANG_MS = 2500 };
static const uint8_t PORT_COMBOS[4][2] = {{2, 1}, {1, 1}, {2, 2}, {1, 2}}; /* {rx, tx} */

typedef struct {
    uint32_t magic, zone, chan, volume, port_combo, mic_hand;
    int32_t squelch_db, dbm, mic_gain;
} hm_cfg;

static memory mems[MAX_CHANNELS];
static zone zones[MAX_ZONES];
static unsigned mem_count, zone_count;
static char callsign[16] = "";

static kc_iq_frame iq_frame;
static kc_fft_frame fft_frame;
static kc_tx_iq_packet tx_pkt;
static kc_store_read_buf store_rbuf;
static kc_store_write_packet store_wpkt;
static kc_app_caps caps;
static nfm_rx demod;
static nfm_tx mod;
static hm_cfg cfg;
static float ring[AUDIO_RING];
static float scratch[2048];
static float mic_buf[1000];
static unsigned ring_rd, ring_wr, ring_fill;

static int have_caps, has_fft, rx_on, speaker_on, transmitting, reverse, monitor, knob;
static int scan_mode, scan_hit, ptt_hold;
static uint32_t ptt_last_ms;
static uint32_t scan_ms, scan_quiet_ms, scan_mark;
static int32_t rx_if = RX_IF_HZ;
static uint32_t rx_rate, tx_start_ms, tx_written, tx_base_ms, tx_status_ms;
static float smeter_dbm = -140.0f;
static char status[96] = "";
/* Debug counters, reported on KC_CONSOLE every 2 s (read over USB with app_console). */
static struct {
    uint32_t iq_blocks, iq_gaps, iq_seq, audio_out, spk_frames, spk_busy, fft_ok, loops, draw_ms, dsp_ms;
    int32_t iq_err, spk_err, snd_err, rx_err;
} dbg;
static uint16_t status_col = COL_DIM;

static KC_NOINLINE void str_copy(char *dst, const char *src, unsigned cap) {
    unsigned i = 0;
    for (; src[i] && i + 1 < cap; i++)
        dst[i] = src[i];
    dst[i] = 0;
}
static KC_NOINLINE int str_eq(const char *a, const char *b) {
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}
static KC_NOINLINE void copy_name(char dst[KC_STORE_NAME_MAX], const char *src) {
    for (unsigned i = 0; i < KC_STORE_NAME_MAX; i++)
        dst[i] = 0;
    for (unsigned i = 0; src[i] && i + 1 < KC_STORE_NAME_MAX; i++)
        dst[i] = src[i];
}
static KC_NOINLINE void set_status(const char *s, uint16_t col) {
    str_copy(status, s, sizeof(status));
    status_col = col;
}

static inline uint64_t mem_rx(const memory *m) { return ((uint64_t)m->rx_hi << 32) | m->rx_lo; }
static inline uint64_t mem_tx(const memory *m) { return ((uint64_t)m->tx_hi << 32) | m->tx_lo; }
static inline memory *cur(void) { return &mems[zones[cfg.zone].first + cfg.chan]; }
static inline uint64_t listen_hz(void) { return reverse ? mem_tx(cur()) : mem_rx(cur()); }
static inline uint64_t talk_hz(void) { return reverse ? mem_rx(cur()) : mem_tx(cur()); }
static inline uint32_t rx_port(void) { return PORT_COMBOS[cfg.port_combo][0]; }
static inline uint32_t tx_port(void) { return PORT_COMBOS[cfg.port_combo][1]; }

/* ---- memories.csv import ------------------------------------------------------------- */

static KC_NOINLINE uint64_t parse_u64(const char *s) {
    uint64_t v = 0;
    while (*s >= '0' && *s <= '9')
        v = v * 10u + (uint64_t)(*s++ - '0');
    return v;
}

/* tx == 0 means simplex; rx_only forbids TX on the channel. */
static KC_NOINLINE void add_memory(const char *zlabel, const char *name, uint64_t rx, uint64_t tx,
                                   unsigned ct_tx, unsigned ct_rx, int nfm, int rx_only) {
    if (mem_count >= MAX_CHANNELS || !rx)
        return;
    char label[ZONE_MAX]; /* compare as stored, or long zone names never match */
    str_copy(label, zlabel, ZONE_MAX);
    unsigned z = 0;
    while (z < zone_count && !str_eq(zones[z].label, label))
        z++;
    if (z == zone_count) {
        if (zone_count >= MAX_ZONES)
            return;
        str_copy(zones[z].label, label, ZONE_MAX);
        zones[z].count = 0;
        zone_count++;
    }
    memory *m = &mems[mem_count++];
    str_copy(m->name, name, NAME_MAX);
    m->rx_lo = (uint32_t)rx;
    m->rx_hi = (uint32_t)(rx >> 32);
    if (!tx)
        tx = rx;
    m->tx_lo = (uint32_t)tx;
    m->tx_hi = (uint32_t)(tx >> 32);
    m->ctcss_tx = (uint16_t)ct_tx;
    m->ctcss_rx = (uint16_t)ct_rx;
    m->zone = (uint8_t)z;
    m->nfm = (uint8_t)nfm;
    m->rx_only = (uint8_t)rx_only;
    zones[z].count++;
}

static KC_NOINLINE void parse_line(char *line) {
    if (line[0] == '#') {
        const char *key = "# callsign ";
        unsigned i = 0;
        while (key[i] && line[i] == key[i])
            i++;
        if (!key[i])
            str_copy(callsign, line + i, sizeof(callsign));
        return;
    }
    char *f[7];
    unsigned n = 0;
    f[n++] = line;
    for (char *p = line; *p && n < 7; p++)
        if (*p == ',') {
            *p = 0;
            f[n++] = p + 1;
        }
    if (n < 7 || str_eq(f[0], "zone"))
        return;
    add_memory(f[0], f[1], parse_u64(f[2]), parse_u64(f[3]), (unsigned)parse_u64(f[4]),
               (unsigned)parse_u64(f[5]), f[6][0] == 'N', f[3][0] == '-');
}

static KC_NOINLINE void load_memories(void) {
    static char line[160];
    unsigned len = 0;
    uint32_t off = 0;
    for (;;) {
        int32_t n = kc_store_read(&store_rbuf, "memories.csv", off, KC_STORE_CHUNK_MAX);
        if (n <= 0)
            break;
        for (int32_t i = 0; i < n; i++) {
            char c = (char)store_rbuf.data[i];
            if (c == '\n') {
                line[len] = 0;
                parse_line(line);
                len = 0;
            } else if (c != '\r' && len + 1 < sizeof(line)) {
                line[len++] = c;
            }
        }
        off += (uint32_t)n;
        if (n < KC_STORE_CHUNK_MAX)
            break;
    }
    if (len) {
        line[len] = 0;
        parse_line(line);
    }
    /* Group by zone in first-seen order (the import keeps each zone's own order). */
    static memory sorted[MAX_CHANNELS];
    unsigned k = 0;
    for (unsigned z = 0; z < zone_count; z++) {
        zones[z].first = (uint16_t)k;
        for (unsigned i = 0; i < mem_count; i++)
            if (mems[i].zone == z)
                sorted[k++] = mems[i];
    }
    for (unsigned i = 0; i < mem_count; i++)
        mems[i] = sorted[i];
    if (mem_count) {
        set_status("LOADED memories.csv", COL_GREEN);
        return;
    }
    /* Built-in defaults are receive only: TX needs channels the operator chose in memories.csv. */
    add_memory("SIMP", "V-CALL", 145500000u, 0, 0, 0, 0, 1);
    add_memory("SIMP", "U-CALL", 433500000u, 0, 0, 0, 0, 1);
    add_memory("PMR", "PMR 1", 446006250u, 0, 0, 0, 1, 1);
    add_memory("PMR", "PMR 8", 446093750u, 0, 0, 0, 1, 1);
    zones[0].first = 0;
    zones[1].first = 2;
    set_status("NO memories.csv IN APP DATA - USING DEFAULTS", COL_YELLOW);
}

static KC_NOINLINE void save_cfg(void) {
    copy_name(store_wpkt.header.name, "cfg.bin");
    store_wpkt.header.offset = 0;
    store_wpkt.header.size = sizeof(cfg);
    store_wpkt.header.flags = KC_STORE_WRITE_TRUNC;
    store_wpkt.header.reserved = 0;
    const uint8_t *p = (const uint8_t *)&cfg;
    for (unsigned i = 0; i < sizeof(cfg); i++)
        store_wpkt.data[i] = p[i];
    kc_store_write(&store_wpkt);
}

static KC_NOINLINE void load_cfg(void) {
    cfg = (hm_cfg){CFG_MAGIC, 0, 0, 60, 0, 1, -4, 0, 40};
    if (have_caps && (caps.flags & KC_CAP_BIDIRECTIONAL))
        cfg.port_combo = 1; /* one antenna on P1 for both directions */
    if (kc_store_read(&store_rbuf, "cfg.bin", 0, sizeof(hm_cfg)) == (int32_t)sizeof(hm_cfg)) {
        hm_cfg c;
        uint8_t *dst = (uint8_t *)&c;
        for (unsigned i = 0; i < sizeof(c); i++)
            dst[i] = store_rbuf.data[i];
        if (c.magic == CFG_MAGIC && c.volume <= 100 && c.port_combo < 4)
            cfg = c;
    }
    if (cfg.zone >= zone_count)
        cfg.zone = 0;
    if (cfg.chan >= zones[cfg.zone].count)
        cfg.chan = 0;
}

/* ---- Audio ---------------------------------------------------------------------------- */

static KC_NOINLINE void ring_push(const float *p, unsigned n) {
    for (unsigned i = 0; i < n; i++) {
        if (ring_fill == AUDIO_RING) { /* drop the oldest sample on overflow */
            ring_rd = (ring_rd + 1u) % AUDIO_RING;
            ring_fill--;
        }
        ring[ring_wr] = p[i];
        ring_wr = (ring_wr + 1u) % AUDIO_RING;
        ring_fill++;
    }
}

static KC_NOINLINE void speaker_pump(void) {
    if (transmitting)
        return;
    if (!speaker_on) {
        if (ring_fill < AUDIO_PREBUFFER)
            return;
        int32_t e = kc_sound_open(KC_SOUND_SPEAKER);
        if (e != 0) {
            dbg.snd_err = e;
            return;
        }
        speaker_on = 1;
    }
    while (ring_fill) {
        unsigned n = AUDIO_RING - ring_rd;
        if (n > ring_fill)
            n = ring_fill;
        if (n > 1000u)
            n = 1000u;
        int32_t r = kc_speaker_write(ring + ring_rd, n);
        if (r != 0) {
            if (r == -11) {
                dbg.spk_busy++;
            } else { /* the host dropped the speaker (e.g. after a retune): reopen later */
                dbg.spk_err = r;
                kc_sound_close();
                speaker_on = 0;
            }
            break;
        }
        dbg.spk_frames += n;
        ring_rd = (ring_rd + n) % AUDIO_RING;
        ring_fill -= n;
    }
}

static KC_NOINLINE void speaker_close(void) {
    if (speaker_on)
        kc_sound_close();
    speaker_on = 0;
    ring_rd = ring_wr = ring_fill = 0;
}

/* ---- Receiver ------------------------------------------------------------------------- */

static KC_NOINLINE void apply_audio_cfg(void) {
    demod.volume = (float)cfg.volume / 50.0f;
    demod.squelch_db = monitor ? 1.0f : (float)cfg.squelch_db;
}

static KC_NOINLINE void rx_tune(void) {
    const memory *m = cur();
    nfm_rx_init(&demod, m->nfm ? 2500u : 5000u, m->nfm ? 12000u : 16000u);
    apply_audio_cfg();
    /* Reconfiguring the receiver tears down the host audio path; reopen after new IQ arrives. */
    speaker_close();
    has_fft = 0;
    smeter_dbm = -140.0f;
    kc_app_rx r = {.center = listen_hz() + (uint64_t)(int64_t)rx_if, .span = RX_SPAN,
                   .port = rx_port(), .demod = 0, .bandwidth = RX_SPAN / 2};
    int e = kc_rx_config(&r);
    if (e != 0 && r.port == 2) {
        r.port = 1;
        e = kc_rx_config(&r);
    }
    rx_on = e == 0;
    dbg.rx_err = e;
    scan_mark = dbg.audio_out;
    if (!rx_on)
        set_status("RECEIVER CONFIGURE FAILED", COL_RED);
}

/* Consume one queued IQ block into the audio ring (waits up to 250 ms when none is queued). */
static KC_NOINLINE int rx_pump(void) {
    if (!rx_on)
        return 0;
    int32_t n = kc_iq_wait(&iq_frame);
    if (n <= (int32_t)sizeof(kc_app_block) || !iq_frame.header.count) {
        if (n < 0)
            dbg.iq_err = n;
        return 0;
    }
    if (dbg.iq_blocks && iq_frame.header.sequence != dbg.iq_seq + 1u)
        dbg.iq_gaps++;
    dbg.iq_seq = iq_frame.header.sequence;
    dbg.iq_blocks++;
    rx_rate = iq_frame.header.rate;
    if (rx_if && rx_rate < 4u * RX_IF_HZ) {
        rx_if = 0;
        rx_tune();
        return 0;
    }
    int64_t off = (int64_t)listen_hz() - (int64_t)iq_frame.header.center;
    if (rx_rate && (off > (int64_t)(rx_rate / 2u) || off < -(int64_t)(rx_rate / 2u)))
        return 1; /* stale block from before a channel retune */
    unsigned count = iq_frame.header.count > 2000u ? 2000u : iq_frame.header.count;
    uint32_t t0 = kc_now_ms();
    unsigned got = nfm_rx_feed(&demod, (const int32_t (*)[2])iq_frame.samples, count, rx_rate,
                               (int32_t)off, scratch, sizeof(scratch) / sizeof(scratch[0]));
    dbg.dsp_ms += kc_now_ms() - t0;
    dbg.audio_out += got;
    ring_push(scratch, got);
    speaker_pump();
    return 1;
}

static KC_NOINLINE void update_smeter(void) {
    if (!has_fft || fft_frame.header.count < 3)
        return;
    int64_t f0 = fft_frame.header.first_hz, f1 = fft_frame.header.last_hz;
    unsigned n = fft_frame.header.count;
    if (f1 <= f0)
        return;
    int64_t bw = cur()->nfm ? 6000 : 8000;
    int64_t a = ((int64_t)listen_hz() - bw - f0) * n / (f1 - f0);
    int64_t b = ((int64_t)listen_hz() + bw - f0) * n / (f1 - f0);
    if (a < 0)
        a = 0;
    if (b >= (int64_t)n)
        b = (int64_t)n - 1;
    float peak = -200.0f;
    for (int64_t i = a; i <= b; i++)
        if (fft_frame.bins[i] > peak)
            peak = fft_frame.bins[i];
    if (peak > -200.0f)
        smeter_dbm = peak;
}

/* ---- Transmitter ---------------------------------------------------------------------- */

static KC_NOINLINE void wait_ms(uint32_t ms) {
    uint32_t t = kc_now_ms();
    while (kc_now_ms() - t < ms) {
    }
}

static KC_NOINLINE int tx_write(unsigned count) {
    tx_pkt.header = (kc_app_tx_iq){NFM_AUDIO_RATE, count, tx_written ? 0u : KC_TX_IQ_FLAG_RESET, 0};
    uint32_t t = kc_now_ms();
    unsigned off = 0;
    while (off < count) {
        int32_t r = kc_tx_iq_write(&tx_pkt);
        if (r > 0) {
            if (!tx_written)
                tx_base_ms = kc_now_ms();
            unsigned used = (unsigned)r < count - off ? (unsigned)r : count - off;
            for (unsigned i = used; i < count - off; i++) {
                tx_pkt.samples[i - used][0] = tx_pkt.samples[i][0];
                tx_pkt.samples[i - used][1] = tx_pkt.samples[i][1];
            }
            off += used;
            tx_written += used;
            tx_pkt.header.count = count - off;
            tx_pkt.header.flags = 0;
        } else if ((r == 0 || r == -11 || r == -16) && kc_now_ms() - t < 300u) {
            wait_ms(2); /* FIFO full: back off instead of hammering the host */
            continue;
        } else {
            return r < 0 ? r : -11;
        }
    }
    return 0;
}

/* Configure the TX source, logging the outcome to KC_CONSOLE. -16 (busy) is retried for up to
 * 1 s (100 ms back-off) while the front end is released. */
static KC_NOINLINE int32_t tx_iq_source_config(kc_app_source *src, const char *tag) {
    uint32_t t0 = kc_now_ms();
    unsigned tries = 0;
    int32_t e;
    do {
        if (tries)
            wait_ms(100);
        e = kc_source_config(src);
        tries++;
    } while (e == -16 && tries < 10);
    char line[192];
    kc_strbuf s;
    sb_init(&s, line, sizeof(line));
    sb_str(&s, tag);
    sb_str(&s, " source_config hz=");
    sb_u64(&s, src->hz, 1, '0');
    sb_str(&s, " dbm=");
    sb_i64(&s, src->dbm);
    sb_str(&s, " port=");
    sb_u64(&s, src->port, 1, '0');
    sb_str(&s, " mod=");
    sb_u64(&s, src->modulation, 1, '0');
    sb_str(&s, " val=");
    sb_u64(&s, src->mod_value, 1, '0');
    sb_str(&s, " -> ");
    sb_i64(&s, e);
    sb_str(&s, " after ");
    sb_u64(&s, tries, 1, '0');
    sb_str(&s, " tries/");
    sb_u64(&s, kc_now_ms() - t0, 1, '0');
    sb_str(&s, "ms");
    kc_app_source_status st;
    int32_t sr = kc_source_status(&st);
    if (sr == (int32_t)sizeof(st)) {
        sb_str(&s, " status flags=0x");
        sb_hex(&s, st.flags, 2);
        sb_str(&s, " max=");
        sb_i64(&s, st.max_dbm);
        sb_str(&s, " mod=");
        sb_u64(&s, st.modulation, 1, '0');
    } else {
        sb_str(&s, " status -> ");
        sb_i64(&s, sr);
    }
    sb_ch(&s, '\n');
    kc_log(line);
    return e;
}

static KC_NOINLINE void tx_stop(const char *why, uint16_t col) {
    if (!transmitting)
        return;
    kc_source_output(0);
    kc_source_stop();
    kc_sound_close();
    transmitting = 0;
    set_status(why, col);
    rx_tune(); /* also restarts the speaker path the mic replaced */
}

/* Open the selected mic (hand mic falls back to the board mic), retrying while the sound device
 * is still being released by the speaker. Every attempt is logged to KC_CONSOLE. */
static KC_NOINLINE int32_t mic_open(void) {
    const uint32_t modes[2] = {cfg.mic_hand ? KC_SOUND_HAND_MIC : KC_SOUND_BOARD_MIC, KC_SOUND_BOARD_MIC};
    int32_t e = -19;
    for (unsigned m = 0; m < (cfg.mic_hand ? 2u : 1u); m++) {
        unsigned tries = 0;
        do {
            if (tries)
                wait_ms(100);
            e = kc_sound_open(modes[m]);
            tries++;
        } while ((e == -16 || e == -11) && tries < 10);
        char line[80];
        kc_strbuf s;
        sb_init(&s, line, sizeof(line));
        sb_str(&s, "[hm] sound_open mode=");
        sb_u64(&s, modes[m], 1, '0');
        sb_str(&s, " -> ");
        sb_i64(&s, e);
        sb_str(&s, " after ");
        sb_u64(&s, tries, 1, '0');
        sb_str(&s, " tries\n");
        kc_log(line);
        if (e == 0)
            return 0;
    }
    return e;
}

/* Firmware FM modulator fed by the mic: used when the mic and the live TX IQ source cannot be
 * held together. No CTCSS here (the firmware does the modulation); 1750 Hz uses the tone source. */
static int native_fm, tx_iq_voice = TX_IQ_VOICE;
static uint32_t burst_end_ms;

static KC_NOINLINE int32_t native_fm_data(uint32_t data_source, uint32_t dev) {
    /* The firmware validates every field, including the APRS bitrate (0 is rejected with -22),
     * so mirror the known-good bench values and fall back to its 3 kHz deviation. */
    const uint32_t devs[2] = {dev, 3000u};
    int32_t e = -22;
    for (unsigned i = 0; i < 2 && e != 0; i++) {
        kc_app_fm_data fm;
        uint8_t *z = (uint8_t *)&fm;
        for (unsigned k = 0; k < sizeof(fm); k++)
            z[k] = 0;
        fm.source = data_source; /* 0 = tone (tone_hz), 3 = mic */
        fm.deviation = devs[i];
        fm.gain_percent = 100;
        fm.bitrate = 1200;
        e = kc_source_fm_data(&fm);
        char line[80];
        kc_strbuf s;
        sb_init(&s, line, sizeof(line));
        sb_str(&s, "[hm] fm_data source=");
        sb_u64(&s, data_source, 1, '0');
        sb_str(&s, " dev=");
        sb_u64(&s, devs[i], 1, '0');
        sb_str(&s, " -> ");
        sb_i64(&s, e);
        sb_ch(&s, '\n');
        kc_log(line);
    }
    return e;
}

static KC_NOINLINE int wait_source_ready(uint32_t modulation) {
    kc_app_source_status st;
    uint32_t t = kc_now_ms();
    while (kc_now_ms() - t < 5000u) {
        if (kc_source_status(&st) == (int32_t)sizeof(st)) {
            if (st.flags & KC_SRC_ERROR)
                return 0;
            if ((st.flags & KC_SRC_READY) && st.modulation == modulation)
                return 1;
        }
        wait_ms(5);
    }
    return 0;
}

/* fm_data, retrying while the host is still finishing the output stop (-16, 100 ms back-off). */
static KC_NOINLINE int32_t native_fm_data_retry(uint32_t data_source, uint32_t dev) {
    int32_t e = native_fm_data(data_source, dev);
    for (unsigned tries = 1; e == -16 && tries < 10; tries++) {
        wait_ms(100);
        e = native_fm_data(data_source, dev);
    }
    return e;
}

/* The host rejects kc_source_fm_data while output is on (-16), so switching between the mic (3)
 * and the 1750 Hz tone (0) stops the output and waits for it to settle, reconfigures, then waits
 * for the host to confirm the new source (otherwise output(1) returns -EAGAIN) and re-enables. */
static KC_NOINLINE int native_fm_switch(uint32_t data_source) {
    uint32_t dev = cur()->nfm ? 2500u : 5000u;
    kc_source_output(0);
    kc_app_source_status st;
    uint32_t t = kc_now_ms();
    while (kc_now_ms() - t < 1000u && kc_source_status(&st) == (int32_t)sizeof(st) &&
           (st.flags & (KC_SRC_OUTPUT | KC_SRC_BUSY)))
        wait_ms(10);
    int32_t e = native_fm_data_retry(data_source, dev);
    if (e != 0 && data_source != 3)
        native_fm_data_retry(3, dev); /* tone rejected: keep talking on the mic */
    if (!wait_source_ready(KC_MOD_FM) || kc_source_output(1) != 0) {
        tx_stop("TX OUTPUT ENABLE FAILED", COL_RED);
        return 0;
    }
    return e == 0;
}

/* The calibrated limit is only known once a source is configured: if the requested power is above
 * it (kc_source_output would fail with -ERANGE), reconfigure at the limit for this transmission. */
static KC_NOINLINE int fit_tx_power(kc_app_source *src, uint32_t dev) {
    kc_app_source_status st;
    if (kc_source_status(&st) != (int32_t)sizeof(st) || src->dbm <= st.max_dbm)
        return 1;
    src->dbm = st.max_dbm;
    if (tx_iq_source_config(src, "[hm-pwr]") != 0)
        return 0;
    if (native_fm && native_fm_data(3, dev) != 0)
        return 0;
    return wait_source_ready(src->modulation);
}

static KC_NOINLINE void tx_start(void) {
    const memory *m = cur();
    uint64_t hz = talk_hz();
    uint32_t dev = m->nfm ? 2500u : 5000u;
    if (m->rx_only) {
        set_status("RECEIVE-ONLY CHANNEL", COL_YELLOW);
        return;
    }
    if (have_caps) {
        unsigned p = tx_port() - 1u;
        if (hz < caps.tx_min_hz[p] || hz > caps.tx_max_hz[p]) {
            set_status("TX FREQUENCY OUTSIDE THIS PORT'S RANGE", COL_RED);
            return;
        }
    }
    /* A running receiver keeps the sound device busy, so the mic cannot open (-16). */
    if (rx_on) {
        kc_rx_stop();
        rx_on = 0;
    }
    speaker_close();
    wait_ms(100);
    if (have_caps && !(caps.flags & KC_CAP_TX_IQ))
        tx_iq_voice = 0;
    transmitting = 1;
    native_fm = 0;
    int mic = 0;
    /* KC_MOD_TX_IQ: tone_hz = default IQ sample rate, mod_value = loop flag (0 = streaming). */
    kc_app_source src = {.hz = hz, .dbm = cfg.dbm, .port = tx_port(), .modulation = KC_MOD_TX_IQ,
                         .tone_hz = NFM_AUDIO_RATE};
    int32_t e = 0;
    int use_native = !tx_iq_voice;
    if (!use_native) {
        int32_t me = mic_open();
        if (me == 0) {
            mic = 1;
            e = tx_iq_source_config(&src, "[hm]");
            if (e == -16) {
                /* Firmware 1.5.0: mic and live TX IQ exclude each other (-EBUSY). */
                kc_log("[hm] mic + live TX IQ busy (-16): using firmware FM (no CTCSS) from now on\n");
                tx_iq_voice = 0;
                use_native = 1;
            } else if (e == -95 && !have_caps) {
                /* Older firmware without KC_CAPS / live TX IQ support. */
                kc_log("[hm] live TX IQ unsupported: using firmware FM (no CTCSS) from now on\n");
                tx_iq_voice = 0;
                use_native = 1;
            }
        } else {
            if (me == -95)
                tx_iq_voice = 0;
            use_native = 1;
        }
    }
    if (use_native) {
        /* The firmware's FM modulator with the mic as its audio source. */
        if (mic) {
            kc_source_stop();
            kc_sound_close();
            mic = 0;
        }
        native_fm = 1;
        src.modulation = KC_MOD_FM;
        src.mod_value = dev;
        src.tone_hz = 1750;
        e = tx_iq_source_config(&src, "[hm-fm]");
        if (e == 0) {
            e = native_fm_data(3, dev);
        }
    }
    const char *fail = 0;
    if (e != 0)
        fail = "TX SOURCE CONFIGURE FAILED (SEE CONSOLE)";
    else if (!wait_source_ready(native_fm ? KC_MOD_FM : KC_MOD_TX_IQ))
        fail = "TX SOURCE NOT READY";
    else if (!fit_tx_power(&src, dev))
        fail = "TX POWER LIMIT RECONFIGURE FAILED";
    if (!fail && !native_fm) {
        nfm_tx_init(&mod, dev, m->ctcss_tx, (float)cfg.mic_gain / 10.0f);
        tx_written = 0;
        /* Preload 125 ms (4000 samples @ 32 kHz) of carrier + CTCSS before enabling output so the
         * first DMA lap starts with valid IQ instead of zeros. */
        nfm_tx_mod(&mod, 0, 4000, tx_pkt.samples, TX_AMPLITUDE);
        if (tx_write(4000) != 0)
            fail = "TX IQ WRITE FAILED";
    }
    if (!fail && kc_source_output(1) != 0)
        fail = "TX OUTPUT ENABLE FAILED";
    if (fail) {
        tx_stop(fail, COL_RED);
        return;
    }
    tx_start_ms = kc_now_ms();
    tx_base_ms = tx_start_ms;
    tx_status_ms = tx_start_ms;
    burst_end_ms = 0;
    kc_log(native_fm ? "[hm] TX via firmware FM + mic\n" : "[hm] TX via live TX IQ + software FM\n");
    if (src.dbm < cfg.dbm) {
        char t[64];
        kc_strbuf s;
        sb_init(&s, t, sizeof(t));
        sb_str(&s, "TRANSMITTING - POWER LIMITED TO ");
        sb_i64(&s, src.dbm);
        sb_str(&s, " dBm ON THIS BAND");
        set_status(t, COL_RED);
    } else {
        set_status(native_fm ? "TRANSMITTING (FIRMWARE FM, NO CTCSS) - RELEASE F4 TO STOP, F3 1750 Hz"
                             : "TRANSMITTING - RELEASE F4 TO STOP, F3 FOR 1750 Hz",
                   COL_RED);
    }
}

/* F3 while transmitting: 1 s of 1750 Hz repeater access tone. */
static KC_NOINLINE void tx_burst(void) {
    if (!native_fm)
        nfm_tx_burst(&mod, 1000);
    else if (!native_fm_switch(0))
        return;
    burst_end_ms = kc_now_ms() + 1000u;
}

static KC_NOINLINE void tx_pump(void) {
    if (!transmitting)
        return;
    uint32_t now = kc_now_ms();
    if (now - tx_start_ms > TX_TIMEOUT_MS) {
        tx_stop("TX TIMEOUT (180 s)", COL_YELLOW);
        return;
    }
    if (native_fm) {
        if (burst_end_ms && (int32_t)(now - burst_end_ms) >= 0) {
            burst_end_ms = 0;
            native_fm_switch(3);
            ptt_last_ms = kc_now_ms();
        }
        return;
    }
    if (burst_end_ms && (int32_t)(now - burst_end_ms) >= 0) {
        burst_end_ms = 0;
        ptt_last_ms = now;
    }
    if (now - tx_status_ms >= 200u) {
        tx_status_ms = now;
        kc_app_source_status st;
        if (kc_source_status(&st) == (int32_t)sizeof(st) && (st.flags & KC_SRC_ERROR)) {
            tx_stop("TX SOURCE ERROR", COL_RED);
            return;
        }
    }
    int32_t lead = (int32_t)tx_written - (int32_t)((now - tx_base_ms) * (NFM_AUDIO_RATE / 1000u));
    int32_t n = kc_mic_read(mic_buf, 1000);
    if (n > 0) {
        unsigned frames = (unsigned)n / 4u;
        if (lead < NFM_AUDIO_RATE / 2) { /* drop mic audio when more than 0.5 s is queued */
            nfm_tx_mod(&mod, mic_buf, frames, tx_pkt.samples, TX_AMPLITUDE);
            if (tx_write(frames) != 0)
                tx_stop("TX IQ WRITE FAILED", COL_RED);
        }
    } else if (n < 0 && n != -11) {
        tx_stop("MIC READ FAILED", COL_RED);
    } else if (lead < NFM_AUDIO_RATE / 25) { /* mic late: pad 10 ms of carrier to avoid underrun */
        nfm_tx_mod(&mod, 0, 320, tx_pkt.samples, TX_AMPLITUDE);
        if (tx_write(320) != 0)
            tx_stop("TX IQ WRITE FAILED", COL_RED);
    }
}

/* ---- Drawing -------------------------------------------------------------------------- */

static KC_NOINLINE int service(void) {
    if (transmitting) {
        tx_pump();
        return 1;
    }
    return rx_pump();
}

static KC_NOINLINE void flush_rows(int y0, int h) {
    int rx_ok = 1;
    for (int y = y0; y < y0 + h; y += 20) {
        uint16_t bh = (uint16_t)(y + 20 <= y0 + h ? 20 : y0 + h - y);
        kc_pkt.rect = (kc_app_rect){0, (uint16_t)y, KC_WIDTH, bh};
        const uint16_t *src = kc_fb + (uint32_t)y * KC_WIDTH;
        for (uint32_t i = 0; i < (uint32_t)KC_WIDTH * bh; i++)
            kc_pkt.data[i] = src[i];
        kc_pixels(&kc_pkt);
        if (transmitting)
            tx_pump();
        else if (rx_ok)
            rx_ok = rx_pump(); /* keep audio fed without stalling 250 ms per band if IQ stops */
    }
}

static KC_NOINLINE void sb_mhz(kc_strbuf *s, uint64_t hz) { sb_fixed(s, (double)hz / 1e6, 5); }

static KC_NOINLINE void sb_tone(kc_strbuf *s, unsigned x10) {
    if (!x10) {
        sb_str(s, "OFF");
        return;
    }
    sb_u64(s, x10 / 10u, 1, '0');
    sb_ch(s, '.');
    sb_u64(s, x10 % 10u, 1, '0');
}

static KC_NOINLINE void draw_header(void) {
    gfx_fill(0, 0, KC_WIDTH, 28, COL_PANEL);
    gfx_fill(0, 28, KC_WIDTH, 1, COL_EDGE);
    gfx_text(10, 7, "HAM MEMORY", COL_CYAN, 2);
    char h[64];
    kc_strbuf s;
    sb_init(&s, h, sizeof(h));
    sb_str(&s, callsign);
    gfx_text(140, 7, h, COL_YELLOW, 2);
    sb_init(&s, h, sizeof(h));
    sb_str(&s, zones[cfg.zone].label);
    sb_str(&s, "  CH ");
    sb_u64(&s, cfg.chan + 1u, 1, '0');
    sb_ch(&s, '/');
    sb_u64(&s, zones[cfg.zone].count, 1, '0');
    gfx_text(330, 7, h, COL_TEXT, 2);
    const char *st = transmitting ? "TX" : demod.open ? "BUSY" : "RX";
    gfx_fill(700, 3, 92, 22, transmitting ? COL_RED : demod.open ? COL_GREEN : COL_GRID);
    gfx_text(712, 7, st, transmitting || demod.open ? COL_BG : COL_DIM, 2);
}

static KC_NOINLINE void draw_lists(void) {
    gfx_fill(12, 36, 120, 250, COL_PANEL);
    gfx_rect(12, 36, 120, 250, knob == K_ZONE ? COL_ACCENT : COL_EDGE);
    gfx_text(20, 42, "ZONES", COL_DIM, 1);
    for (unsigned z = 0; z < zone_count && z < MAX_ZONES; z++) {
        int y = 58 + (int)z * 14;
        if (z == cfg.zone)
            gfx_fill(14, y - 3, 116, 13, COL_GRID);
        char row[24];
        kc_strbuf s;
        sb_init(&s, row, sizeof(row));
        sb_str(&s, zones[z].label);
        sb_ch(&s, ' ');
        sb_u64(&s, zones[z].count, 1, '0');
        gfx_text(20, y, row, z == cfg.zone ? COL_CYAN : COL_TEXT, 1);
    }

    gfx_fill(140, 36, 300, 250, COL_PANEL);
    gfx_rect(140, 36, 300, 250, knob == K_CHANNEL ? COL_ACCENT : COL_EDGE);
    gfx_text(148, 42, "MEMORIES", COL_DIM, 1);
    const zone *zn = &zones[cfg.zone];
    unsigned top = 0;
    if (zn->count > LIST_ROWS && cfg.chan >= LIST_ROWS / 2u) {
        top = cfg.chan - LIST_ROWS / 2u;
        if (top > (unsigned)zn->count - LIST_ROWS)
            top = (unsigned)zn->count - LIST_ROWS;
    }
    for (unsigned r = 0; r < LIST_ROWS && top + r < zn->count; r++) {
        unsigned i = top + r;
        const memory *m = &mems[zn->first + i];
        int y = 58 + (int)r * 14;
        if (i == cfg.chan)
            gfx_fill(142, y - 3, 296, 13, COL_GRID);
        char row[64];
        kc_strbuf s;
        sb_init(&s, row, sizeof(row));
        sb_u64(&s, i + 1u, 3, ' ');
        sb_ch(&s, ' ');
        sb_str(&s, m->name);
        do
            sb_ch(&s, ' ');
        while (s.len < 17);
        sb_mhz(&s, mem_rx(m));
        int64_t off = (int64_t)mem_tx(m) - (int64_t)mem_rx(m);
        sb_str(&s, off > 0 ? " +" : off < 0 ? " -" : "  ");
        sb_str(&s, m->ctcss_tx ? " T" : "");
        gfx_text(148, y, row, i == cfg.chan ? COL_CYAN : COL_TEXT, 1);
    }
}

static KC_NOINLINE void draw_knob_row(int f, int y, const char *value) {
    gfx_text(460, y, KNOB_NAMES[f], knob == f ? COL_ACCENT : COL_DIM, 1);
    gfx_text(540, y, value, knob == f ? COL_ACCENT : COL_TEXT, 1);
}

static KC_NOINLINE void draw_detail(void) {
    const memory *m = cur();
    gfx_fill(448, 36, 340, 250, COL_PANEL);
    gfx_rect(448, 36, 340, 250, transmitting ? COL_RED : COL_EDGE);
    gfx_text(460, 44, m->name, COL_TEXT, 3);
    char t[64];
    kc_strbuf s;
    sb_init(&s, t, sizeof(t));
    sb_str(&s, reverse ? "REV " : "RX ");
    sb_mhz(&s, listen_hz());
    gfx_text(460, 72, t, transmitting ? COL_DIM : COL_GREEN, 2);
    sb_init(&s, t, sizeof(t));
    if (m->rx_only) {
        sb_str(&s, "TX RX ONLY");
    } else {
        sb_str(&s, "TX ");
        sb_mhz(&s, talk_hz());
        int64_t off = (int64_t)talk_hz() - (int64_t)listen_hz();
        if (off) {
            sb_str(&s, off > 0 ? "  +" : "  -");
            sb_fixed(&s, (double)(off > 0 ? off : -off) / 1e6, 3);
        }
    }
    gfx_text(460, 92, t, transmitting ? COL_RED : m->rx_only ? COL_DIM : COL_TEXT, 2);
    sb_init(&s, t, sizeof(t));
    sb_str(&s, m->nfm ? "NFM 12.5k" : "FM 25k");
    sb_str(&s, "   CTCSS TX ");
    sb_tone(&s, m->ctcss_tx);
    sb_str(&s, "  RX ");
    sb_tone(&s, m->ctcss_rx);
    gfx_text(460, 114, t, COL_DIM, 1);

    /* S-meter: VHF/UHF S9 = -93 dBm, 6 dB per S unit. */
    float su = (smeter_dbm + 147.0f) / 6.0f;
    int bars = su < 0.0f ? 0 : su > 15.0f ? 15 : (int)su;
    for (int i = 0; i < 15; i++)
        gfx_fill(460 + i * 20, 130, 17, 12, i < bars ? (i < 9 ? COL_GREEN : COL_RED) : COL_GRID);
    sb_init(&s, t, sizeof(t));
    if (su >= 1.0f && su <= 9.0f) {
        sb_ch(&s, 'S');
        sb_u64(&s, (uint64_t)su, 1, '0');
    } else if (su > 9.0f) {
        sb_str(&s, "S9+");
        sb_u64(&s, (uint64_t)((su - 9.0f) * 6.0f), 1, '0');
    } else {
        sb_str(&s, "S0");
    }
    sb_str(&s, "  ");
    sb_i64(&s, (int64_t)smeter_dbm);
    sb_str(&s, " dBm   NOISE ");
    sb_i64(&s, (int64_t)nfm_db(demod.noise));
    sb_str(&s, " dB");
    if (demod.ctcss_ix >= 0) {
        sb_str(&s, "   TONE ");
        sb_tone(&s, NFM_CTCSS[demod.ctcss_ix]);
    }
    gfx_text(460, 148, t, COL_TEXT, 1);
    if (m->ctcss_rx && demod.open && demod.ctcss_ix >= 0 && NFM_CTCSS[demod.ctcss_ix] != m->ctcss_rx)
        gfx_text(460, 160, "TONE DIFFERS FROM MEMORY", COL_YELLOW, 1);

    sb_init(&s, t, sizeof(t));
    sb_u64(&s, cfg.volume, 1, '0');
    sb_ch(&s, '%');
    draw_knob_row(K_VOLUME, 176, t);
    sb_init(&s, t, sizeof(t));
    if (monitor)
        sb_str(&s, "MONITOR (OPEN)");
    else {
        sb_i64(&s, cfg.squelch_db);
        sb_str(&s, " dB noise");
    }
    draw_knob_row(K_SQUELCH, 190, t);
    sb_init(&s, t, sizeof(t));
    sb_i64(&s, cfg.dbm);
    sb_str(&s, " dBm");
    draw_knob_row(K_POWER, 204, t);
    sb_init(&s, t, sizeof(t));
    sb_ch(&s, 'x');
    sb_fixed(&s, (double)cfg.mic_gain / 10.0, 1);
    draw_knob_row(K_MIC, 218, t);
    draw_knob_row(K_MICSRC, 232, cfg.mic_hand ? "HAND MIC" : "BOARD MIC");
    sb_init(&s, t, sizeof(t));
    sb_str(&s, "RX P");
    sb_u64(&s, rx_port(), 1, '0');
    sb_str(&s, " / TX P");
    sb_u64(&s, tx_port(), 1, '0');
    draw_knob_row(K_PORTS, 246, t);
    draw_knob_row(K_SCAN, 260, scan_mode ? (scan_hit ? "BUSY - HOLDING" : SCAN_NAMES[scan_mode])
                                         : SCAN_NAMES[SCAN_OFF]);
    if (transmitting) {
        int w = (int)(mod.level * 200.0f);
        gfx_fill(560, 274, 200, 8, COL_GRID);
        gfx_fill(560, 274, w > 200 ? 200 : w, 8, mod.level > 0.9f ? COL_RED : COL_YELLOW);
        sb_init(&s, t, sizeof(t));
        sb_str(&s, "TX ");
        sb_u64(&s, (kc_now_ms() - tx_start_ms) / 1000u, 1, '0');
        sb_str(&s, " s");
        gfx_text(460, 274, t, COL_RED, 1);
    } else {
        gfx_text(460, 274, "ENTER: KNOB TARGET", COL_DIM, 1);
    }
}

static KC_NOINLINE void draw_spectrum(void) {
    const int x = 12, y = 292, w = 776, h = 92;
    gfx_fill(x, y, w, h, COL_PANEL);
    gfx_rect(x, y, w, h, COL_EDGE);
    gfx_text(x + 8, y + 5, "SPECTRUM 100 kHz", COL_DIM, 1);
    if (!has_fft || fft_frame.header.count < 3)
        return;
    unsigned n = fft_frame.header.count;
    int64_t f0 = fft_frame.header.first_hz, f1 = fft_frame.header.last_hz;
    if (f1 <= f0)
        return;
    int64_t marks[2] = {(int64_t)listen_hz(), (int64_t)talk_hz()};
    int mark_count = cur()->rx_only ? 1 : 2;
    for (int k = 0; k < mark_count; k++) {
        int64_t mx = (marks[k] - f0) * (w - 12) / (f1 - f0);
        if (mx >= 0 && mx < w - 12)
            gfx_fill(x + 6 + (int)mx, y + 16, 1, h - 20, k ? COL_RED : COL_YELLOW);
    }
    /* Autoscale: the floor sits near the bottom, at least 40 dB of range above it. */
    float lo = 0.0f, hi = -300.0f;
    for (unsigned i = 0; i < n; i++) {
        if (!i || fft_frame.bins[i] < lo)
            lo = fft_frame.bins[i];
        if (fft_frame.bins[i] > hi)
            hi = fft_frame.bins[i];
    }
    lo -= 3.0f;
    hi = hi + 3.0f > lo + 40.0f ? hi + 3.0f : lo + 40.0f;
    char scale[32];
    kc_strbuf sb;
    sb_init(&sb, scale, sizeof(scale));
    sb_i64(&sb, (int64_t)hi);
    sb_str(&sb, " .. ");
    sb_i64(&sb, (int64_t)lo);
    sb_str(&sb, " dBm");
    gfx_text(x + w - 8 - (int)sb.len * 6, y + 5, scale, COL_DIM, 1);
    int prev = y + h - 6;
    for (int px = 0; px < w - 12; px++) {
        unsigned bi = (unsigned)px * n / (unsigned)(w - 12);
        int py = y + h - 6 - (int)((fft_frame.bins[bi] - lo) * (float)(h - 24) / (hi - lo));
        if (py < y + 18)
            py = y + 18;
        if (py > y + h - 6)
            py = y + h - 6;
        if (px)
            gfx_line(x + 6 + px - 1, prev, x + 6 + px, py, COL_ACCENT);
        prev = py;
    }
}

static KC_NOINLINE void draw_status(void) {
    gfx_fill(12, 390, 776, 26, COL_PANEL);
    gfx_rect(12, 390, 776, 26, COL_EDGE);
    gfx_text(22, 399, status, status_col, 1);
}

static KC_NOINLINE void draw_softkeys(void) {
    gfx_softkeys("F1 ZONE >", monitor ? "F2 SQUELCH" : "F2 MONITOR",
                 transmitting ? "F3 1750 Hz" : reverse ? "F3 NORMAL" : "F3 REVERSE",
                 transmitting ? "F4 HELD" : cur()->rx_only ? "F4 RX ONLY" : "F4 HOLD PTT",
                 "F5 EXIT");
}

static KC_NOINLINE void render_all(void) {
    gfx_clear(COL_BG);
    draw_header();
    draw_lists();
    draw_detail();
    draw_spectrum();
    draw_status();
    draw_softkeys();
    flush_rows(0, KC_HEIGHT);
}

/* Scanner refresh: header and the top of the detail panel (name, frequencies, S-meter). */
static KC_NOINLINE void render_scan(void) {
    draw_header();
    draw_detail();
    draw_spectrum();
    flush_rows(0, 30);
    flush_rows(36, 120);
    flush_rows(292, 92);
}

/* Cheap periodic refresh: header, detail panel, spectrum and status only. */
static KC_NOINLINE void render_live(void) {
    draw_header();
    draw_detail();
    draw_spectrum();
    draw_status();
    flush_rows(0, 30);
    flush_rows(128, 292); /* from the S-meter bars (y 130) down through the spectrum */
}

/* ---- Input ---------------------------------------------------------------------------- */

static KC_NOINLINE void select_channel(int zone_delta, int chan_delta) {
    if (zone_delta) {
        cfg.zone = (uint32_t)(((int)cfg.zone + zone_delta % (int)zone_count + (int)zone_count) %
                              (int)zone_count);
        cfg.chan = 0;
    }
    int count = zones[cfg.zone].count;
    if (chan_delta && count)
        cfg.chan = (uint32_t)(((int)cfg.chan + chan_delta % count + count) % count);
    reverse = 0;
    ring_rd = ring_wr = ring_fill = 0;
    rx_tune();
}

static KC_NOINLINE void knob_turn(int d) {
    switch (knob) {
    case K_CHANNEL:
        if (!transmitting)
            select_channel(0, d);
        break;
    case K_ZONE:
        if (!transmitting)
            select_channel(d, 0);
        break;
    case K_VOLUME: {
        int v = (int)cfg.volume + d * 5;
        cfg.volume = (uint32_t)(v < 0 ? 0 : v > 100 ? 100 : v);
        break;
    }
    case K_SQUELCH:
        cfg.squelch_db += d;
        if (cfg.squelch_db < -40)
            cfg.squelch_db = -40;
        if (cfg.squelch_db > 0)
            cfg.squelch_db = 0;
        break;
    case K_POWER: {
        int32_t max = 20, v = cfg.dbm + d;
        kc_app_source_status st;
        if (kc_source_status(&st) == (int32_t)sizeof(st) && st.max_dbm > -100 && st.max_dbm < 40)
            max = st.max_dbm;
        if (cfg.dbm > max)
            v = max;
        cfg.dbm = v < -60 ? -60 : v > max ? max : v;
        break;
    }
    case K_MICSRC:
        if (!transmitting)
            cfg.mic_hand = !cfg.mic_hand;
        break;
    case K_MIC:
        cfg.mic_gain += d * 2;
        if (cfg.mic_gain < 2)
            cfg.mic_gain = 2;
        if (cfg.mic_gain > 100)
            cfg.mic_gain = 100;
        if (transmitting)
            mod.mic_gain = (float)cfg.mic_gain / 10.0f;
        break;
    case K_SCAN:
        if (!transmitting) {
            scan_mode = (scan_mode + (d > 0 ? 1 : SCAN_MODES - 1)) % SCAN_MODES;
            scan_hit = 0;
            scan_ms = kc_now_ms();
        }
        break;
    default:
        if (!transmitting) {
            cfg.port_combo = (cfg.port_combo + (d > 0 ? 1u : 3u)) % 4u;
            rx_tune();
        }
        break;
    }
    apply_audio_cfg();
}

static KC_NOINLINE void scan_log(const char *what) {
    char line[160];
    kc_strbuf s;
    sb_init(&s, line, sizeof(line));
    sb_str(&s, "[scan] ");
    sb_str(&s, what);
    sb_ch(&s, ' ');
    sb_str(&s, zones[cfg.zone].label);
    sb_ch(&s, '/');
    sb_str(&s, cur()->name);
    sb_ch(&s, ' ');
    sb_mhz(&s, listen_hz());
    sb_str(&s, " S=");
    sb_i64(&s, (int64_t)smeter_dbm);
    sb_str(&s, " noise=");
    sb_i64(&s, (int64_t)nfm_db(demod.noise));
    sb_str(&s, " tone=");
    sb_i64(&s, demod.ctcss_ix >= 0 ? NFM_CTCSS[demod.ctcss_ix] : 0);
    sb_str(&s, " want=");
    sb_u64(&s, cur()->ctcss_rx, 1, '0');
    sb_ch(&s, '\n');
    kc_log(line);
}

/* Step through memories until the squelch opens, hold while busy, resume after SCAN_HANG_MS. */
static KC_NOINLINE int scan_step(uint32_t now) {
    if (!scan_mode || transmitting || monitor)
        return 0;
    if (demod.open) {
        if (!scan_hit) {
            scan_hit = 1;
            scan_ms = now;
            scan_log("HIT");
        } else if (now - scan_ms > 1500u && scan_hit == 1) {
            scan_hit = 2; /* the CTCSS detector needs a full 1 s window */
            scan_log("TONE");
        }
        scan_quiet_ms = now;
        return 0;
    }
    if (scan_hit) {
        if (now - scan_quiet_ms < SCAN_HANG_MS)
            return 0;
        scan_log("END");
        scan_hit = 0;
    } else if (dbg.audio_out - scan_mark < SCAN_SETTLE && now - scan_ms < SCAN_TIMEOUT_MS) {
        return 0; /* the noise estimator needs fresh audio from the new channel */
    }
    scan_ms = now;
    if (scan_mode == SCAN_ALL && cfg.chan + 1u >= zones[cfg.zone].count) {
        select_channel(1, 0);
        if (cfg.zone == 0) {
            static uint32_t pass_start;
            char line[64];
            kc_strbuf s;
            sb_init(&s, line, sizeof(line));
            sb_str(&s, "[scan] pass complete in ");
            sb_u64(&s, now - pass_start, 1, '0');
            sb_str(&s, " ms\n");
            kc_log(line);
            pass_start = now;
        }
    } else {
        select_channel(0, 1);
    }
    return 1;
}

static KC_NOINLINE void dbg_report(void) {
    char line[256];
    kc_strbuf s;
    sb_init(&s, line, sizeof(line));
    sb_str(&s, "[hm] rx=");
    sb_u64(&s, (uint64_t)rx_on, 1, '0');
    sb_str(&s, " err=");
    sb_i64(&s, dbg.rx_err);
    sb_str(&s, " rate=");
    sb_u64(&s, rx_rate, 1, '0');
    sb_str(&s, " blk=");
    sb_u64(&s, dbg.iq_blocks, 1, '0');
    sb_str(&s, " gap=");
    sb_u64(&s, dbg.iq_gaps, 1, '0');
    sb_str(&s, " iqerr=");
    sb_i64(&s, dbg.iq_err);
    sb_str(&s, " aud=");
    sb_u64(&s, dbg.audio_out, 1, '0');
    sb_str(&s, " spk=");
    sb_u64(&s, (uint64_t)speaker_on, 1, '0');
    sb_ch(&s, '/');
    sb_u64(&s, dbg.spk_frames, 1, '0');
    sb_str(&s, " busy=");
    sb_u64(&s, dbg.spk_busy, 1, '0');
    sb_str(&s, " spkerr=");
    sb_i64(&s, dbg.spk_err);
    sb_str(&s, " snderr=");
    sb_i64(&s, dbg.snd_err);
    sb_str(&s, " ring=");
    sb_u64(&s, ring_fill, 1, '0');
    sb_str(&s, " noise=");
    sb_i64(&s, (int64_t)nfm_db(demod.noise));
    sb_str(&s, " open=");
    sb_u64(&s, (uint64_t)demod.open, 1, '0');
    sb_str(&s, " tone=");
    sb_i64(&s, demod.ctcss_ix >= 0 ? NFM_CTCSS[demod.ctcss_ix] : 0);
    sb_str(&s, " S=");
    sb_i64(&s, (int64_t)smeter_dbm);
    sb_str(&s, " pw=");
    sb_i64(&s, (int64_t)nfm_db(demod.power));
    sb_str(&s, " foff=");
    sb_i64(&s, (int64_t)demod.foff_hz);
    sb_str(&s, " ctr=");
    sb_i64(&s, (int64_t)iq_frame.header.center - (int64_t)listen_hz());
    sb_str(&s, " inv=");
    sb_u64(&s, (uint64_t)demod.invert, 1, '0');
    sb_str(&s, " dsp=");
    sb_u64(&s, dbg.dsp_ms, 1, '0');
    sb_str(&s, "ms fft=");
    sb_u64(&s, dbg.fft_ok, 1, '0');
    sb_str(&s, " loops=");
    sb_u64(&s, dbg.loops, 1, '0');
    sb_str(&s, " draw=");
    sb_u64(&s, dbg.draw_ms, 1, '0');
    sb_str(&s, "ms ch=");
    sb_str(&s, zones[cfg.zone].label);
    sb_ch(&s, '/');
    sb_str(&s, cur()->name);
    sb_ch(&s, '\n');
    kc_log(line);
}

static KC_NOINLINE void dbg_start(void) {
    char line[200];
    kc_strbuf s;
    sb_init(&s, line, sizeof(line));
    sb_str(&s, "[hm] mems=");
    sb_u64(&s, mem_count, 1, '0');
    sb_str(&s, " zones=");
    sb_u64(&s, zone_count, 1, '0');
    sb_str(&s, " call=");
    sb_str(&s, callsign);
    sb_str(&s, " caps=");
    sb_u64(&s, (uint64_t)have_caps, 1, '0');
    sb_str(&s, " flags=0x");
    sb_hex(&s, caps.flags, 2);
    sb_str(&s, " rxmask=");
    sb_u64(&s, caps.rx_port_mask, 1, '0');
    sb_str(&s, " txmask=");
    sb_u64(&s, caps.tx_port_mask, 1, '0');
    sb_str(&s, " ports=");
    sb_u64(&s, rx_port(), 1, '0');
    sb_ch(&s, '/');
    sb_u64(&s, tx_port(), 1, '0');
    sb_str(&s, " dbm=");
    sb_i64(&s, cfg.dbm);
    sb_str(&s, " status=");
    sb_str(&s, status);
    sb_ch(&s, '\n');
    kc_log(line);
}


KC_MAIN void kc_main(void) {
    kc_screen(1);
    kc_log("[ham_memory] started\n");
    nfm_tables_init();
    have_caps = kc_caps(&caps) == (int32_t)sizeof(caps);
    load_memories();
    load_cfg();
    if (cfg.dbm > 20) /* older builds stored 100 as "source maximum" */
        cfg.dbm = 0;
    rx_tune();
    dbg_start();
    render_all();
    uint32_t last_draw = kc_now_ms(), last_fft = 0, last_dbg = 0;

    for (;;) {
        kc_app_key key;
        int full = 0;
        while (kc_key(&key) == (int32_t)sizeof(key)) {
            int held = (key.code & 0xf000u) == 0x4000u || (key.code & 0xf000u) == 0x2000u;
            if (!held) /* held/repeat events (e.g. PTT) change nothing visible */
                full = 1;
            if ((key.code & 0xf000u) != 0x2000u) { /* skip held-key repeats */
                char kl[48];
                kc_strbuf ks;
                sb_init(&ks, kl, sizeof(kl));
                sb_str(&ks, "[hm] key 0x");
                sb_hex(&ks, key.code, 5);
                sb_ch(&ks, ' ');
                sb_i64(&ks, key.delta);
                sb_ch(&ks, '\n');
                kc_log(kl);
            }
            int is_press = (key.code & 0xf000u) == 0x8000u || (key.code & 0xffff0000u) == 0x10000u;
            if (is_press && scan_mode) { /* any key or knob stops the scanner */
                scan_mode = 0;
                scan_hit = 0;
                set_status("SCAN STOPPED", COL_DIM);
            }
            if (key.code == 0x8005) {
                if (transmitting)
                    tx_stop("", COL_DIM);
                speaker_close();
                kc_rx_stop();
                save_cfg();
                kc_exit();
            } else if (key.code == 0x8001) {
                if (!transmitting)
                    select_channel(1, 0);
            } else if (key.code == 0x8002) {
                monitor = !monitor;
                apply_audio_cfg();
            } else if (key.code == 0x8003) {
                if (transmitting) {
                    tx_burst();
                } else {
                    reverse = !reverse;
                    rx_tune();
                }
            } else if (key.code == 0x8004) {
                /* Hold-only PTT: a tap (or a touch aimed at F5) never transmits. Holding F4 sends
                 * 0x8004, 0x4004, then 0x2004 repeats and no release event, so TX starts on the
                 * held event and ends when the repeats stop. */
                if (transmitting)
                    tx_stop("TX ENDED", COL_DIM);
                else
                    set_status("HOLD F4 TO TRANSMIT", COL_DIM);
            } else if (key.code == 0x4004 || key.code == 0x2004) {
                if (!transmitting && key.code == 0x4004) {
                    tx_start();
                    save_cfg();
                    full = 1;
                }
                ptt_hold = transmitting;
                ptt_last_ms = kc_now_ms();
            } else if (key.code == 0x801f) {
                knob = (knob + 1) % K_COUNT;
            } else if ((key.code & 0xffff0000u) == 0x10000u) { /* any knob (main knob is 0x10002) */
                knob_turn(key.delta);
            }
        }

        /* The keypad tracks one held key, so F3 during a held F4 stops F4's repeats: TX stays up
         * through the 1750 Hz burst and the release timer restarts when the burst ends. */
        if (transmitting && ptt_hold && !burst_end_ms && kc_now_ms() - ptt_last_ms > 600u) {
            ptt_hold = 0;
            tx_stop("PTT RELEASED", COL_DIM);
            full = 1;
        }

        /* Keep the IQ queue, speaker and TX FIFO serviced for ~60 ms per pass. */
        uint32_t t0 = kc_now_ms();
        do {
            service();
        } while (kc_now_ms() - t0 < 60u);

        uint32_t now = kc_now_ms();
        static uint32_t last_retry;
        if (!rx_on && !transmitting && now - last_retry > 2000u) {
            last_retry = now; /* receiver not ready yet (e.g. right after boot): keep trying */
            if (!have_caps)
                have_caps = kc_caps(&caps) == (int32_t)sizeof(caps);
            rx_tune();
            if (rx_on)
                set_status("RECEIVER READY", COL_GREEN);
        }
        int scanned = scan_step(now);
        if (rx_on && now - last_fft > 150u) {
            last_fft = now;
            if (kc_fft(&fft_frame) > (int32_t)sizeof(kc_app_fft)) {
                dbg.fft_ok++;
                has_fft = 1;
                update_smeter();
            }
        }
        dbg.loops++;
        if (full || (scan_hit == 1 && now - scan_ms < 100u)) {
            render_all();
            dbg.draw_ms = kc_now_ms() - now;
            last_draw = now;
        } else if (scan_mode && !scan_hit) {
            if (scanned)
                render_scan();
        } else if (now - last_draw > 300u) {
            render_live();
            dbg.draw_ms = kc_now_ms() - now;
            last_draw = now;
        }
        if (now - last_dbg >= 15000u) {
            last_dbg = now;
            dbg_report();
        }
    }
}
