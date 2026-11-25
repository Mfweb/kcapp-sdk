/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

/* KCApp: Satellite Pass & Live Doppler Tracker
 * Showcases: KC_WALLTIME, KC_SENSORS (compass/tilt/env), KC_GPS, KC_STORE_*,
 *            KC_RX_CONFIG (live Doppler tracking), KC_FFT, RGB565 graphics, USB3 KC_CONSOLE.
 */
#include "sat_math.h"

typedef struct {
    uint32_t magic;
    int32_t lat_e5;
    int32_t lon_e5;
    int32_t alt_m;
    uint32_t sat_index;
} sat_qth_store;

#define QTH_MAGIC 0x53415431u

/* Built-in LEO amateur & weather satellite catalog (epoch 2026-11-24T00:00:00Z = 1795478400). */
static const sat_orbit SATS[] = {
    {"ISS FM-RPTR", "FM",  437800000u, 1, 15000u, 1795478400.0, 51.641,  48.2, 0.0005, 112.0,  25.0, 15.4981},
    {"ISS APRS",    "FM",  145825000u, 1, 15000u, 1795478400.0, 51.641,  48.2, 0.0005, 112.0,  25.0, 15.4981},
    {"SO-50",       "FM",  436795000u, 1, 15000u, 1795478400.0, 64.558, 195.4, 0.0068,  44.0, 190.0, 14.7623},
    {"AO-91",       "FM",  145960000u, 1, 15000u, 1795478400.0, 97.652, 275.1, 0.0241, 210.0, 310.0, 14.7810},
    {"NOAA-19 APT", "FM",  137100000u, 1, 40000u, 1795478400.0, 99.180, 310.5, 0.0013,  95.0, 140.0, 14.1246},
    {"CAS-4A",      "USB", 145870000u, 3,  3000u, 1795478400.0, 43.012, 130.7, 0.0011, 280.0,  75.0, 15.1060}
};
enum { SAT_COUNT = sizeof(SATS) / sizeof(SATS[0]) };

static kc_fft_frame fft_frame;
static kc_store_read_buf store_rbuf;
static kc_store_write_packet store_wpkt;

static KC_NOINLINE void copy_name(char dst[KC_STORE_NAME_MAX], const char *src) {
    for (unsigned i = 0; i < KC_STORE_NAME_MAX; i++)
        dst[i] = 0;
    for (unsigned i = 0; src[i] && i + 1 < KC_STORE_NAME_MAX; i++)
        dst[i] = src[i];
}

static KC_NOINLINE void fmt_hms(kc_strbuf *s, int64_t sec) {
    int64_t day = sec % 86400;
    if (day < 0)
        day += 86400;
    sb_u64(s, (uint64_t)(day / 3600), 2, '0');
    sb_ch(s, ':');
    sb_u64(s, (uint64_t)((day / 60) % 60), 2, '0');
    sb_ch(s, ':');
    sb_u64(s, (uint64_t)(day % 60), 2, '0');
}

static KC_NOINLINE void save_qth(double lat, double lon, double alt_m, unsigned sat_ix) {
    sat_qth_store cfg = {
        .magic = QTH_MAGIC,
        .lat_e5 = (int32_t)(lat * 100000.0),
        .lon_e5 = (int32_t)(lon * 100000.0),
        .alt_m = (int32_t)alt_m,
        .sat_index = sat_ix
    };
    copy_name(store_wpkt.header.name, "qth.bin");
    store_wpkt.header.offset = 0;
    store_wpkt.header.size = sizeof(cfg);
    store_wpkt.header.flags = KC_STORE_WRITE_TRUNC;
    store_wpkt.header.reserved = 0;
    const uint8_t *p = (const uint8_t *)&cfg;
    for (unsigned i = 0; i < sizeof(cfg); i++)
        store_wpkt.data[i] = p[i];
    kc_store_write(&store_wpkt);
}

static KC_NOINLINE void append_pass_log(int64_t unix_sec, const sat_orbit *sat, const sat_look *lk) {
    char line[160];
    kc_strbuf s;
    sb_init(&s, line, sizeof(line));
    sb_i64(&s, unix_sec);
    sb_ch(&s, ',');
    sb_str(&s, sat->name);
    sb_str(&s, ",az=");
    sb_fixed(&s, lk->az_deg, 1);
    sb_str(&s, ",el=");
    sb_fixed(&s, lk->el_deg, 1);
    sb_str(&s, ",doppler=");
    sb_i64(&s, (int64_t)lk->doppler_hz);
    sb_ch(&s, '\n');

    copy_name(store_wpkt.header.name, "passes.csv");
    store_wpkt.header.offset = 0;
    store_wpkt.header.size = s.len;
    store_wpkt.header.flags = KC_STORE_WRITE_APPEND;
    store_wpkt.header.reserved = 0;
    for (unsigned i = 0; i < s.len; i++)
        store_wpkt.data[i] = (uint8_t)line[i];
    kc_store_write(&store_wpkt);
    kc_log(line);
}

static KC_NOINLINE void polar_xy(int cx, int cy, int r, double az_deg, double el_deg, int *ox, int *oy) {
    double e = el_deg < 0.0 ? 0.0 : el_deg > 90.0 ? 90.0 : el_deg;
    double rad = (90.0 - e) / 90.0 * (double)r;
    double a = az_deg * KC_DEG2RAD;
    *ox = cx + (int)(rad * kc_sin(a));
    *oy = cy - (int)(rad * kc_cos(a));
}

static KC_NOINLINE void render_skyplot(const sat_pass *pass, const sat_look *lk,
                                       const kc_app_sensors *sen) {
    const int cx = 185, cy = 224, rad = 158;
    gfx_fill(12, 36, 348, 376, COL_PANEL);
    gfx_rect(12, 36, 348, 376, COL_EDGE);
    gfx_circle(cx, cy, rad, COL_EDGE);
    gfx_circle(cx, cy, (rad * 2) / 3, COL_GRID);
    gfx_circle(cx, cy, rad / 3, COL_GRID);
    gfx_line(cx - rad, cy, cx + rad, cy, COL_GRID);
    gfx_line(cx, cy - rad, cx, cy + rad, COL_GRID);
    gfx_text(cx - 3, cy - rad - 12, "N", COL_ACCENT, 1);
    gfx_text(cx + rad + 5, cy - 3, "E", COL_DIM, 1);
    gfx_text(cx - 3, cy + rad + 5, "S", COL_DIM, 1);
    gfx_text(cx - rad - 11, cy - 3, "W", COL_DIM, 1);

    if (pass->valid && pass->track_count >= 2) {
        for (unsigned i = 1; i < pass->track_count; i++) {
            int x0, y0, x1, y1;
            polar_xy(cx, cy, rad, pass->track_az[i - 1], pass->track_el[i - 1], &x0, &y0);
            polar_xy(cx, cy, rad, pass->track_az[i], pass->track_el[i], &x1, &y1);
            gfx_line(x0, y0, x1, y1, COL_CYAN);
        }
        int ax, ay, lx, ly;
        polar_xy(cx, cy, rad, pass->track_az[0], pass->track_el[0], &ax, &ay);
        polar_xy(cx, cy, rad, pass->track_az[pass->track_count - 1],
                 pass->track_el[pass->track_count - 1], &lx, &ly);
        gfx_disc(ax, ay, 3, COL_GREEN);
        gfx_disc(lx, ly, 3, COL_RED);
    }

    if (sen->flags & KC_SENSOR_HEADING) {
        int hx, hy;
        polar_xy(cx, cy, rad, sen->heading_deg, 0.0, &hx, &hy);
        gfx_line(cx, cy, hx, hy, COL_GREEN);
        gfx_disc(hx, hy, 3, COL_GREEN);
    }

    int sx, sy;
    polar_xy(cx, cy, rad, lk->az_deg, lk->el_deg, &sx, &sy);
    gfx_disc(sx, sy, 5, lk->el_deg >= 0.0 ? COL_YELLOW : COL_DIM);
    gfx_circle(sx, sy, 8, lk->el_deg >= 0.0 ? COL_ACCENT : COL_GRID);
}

static KC_NOINLINE void render_telemetry(const sat_orbit *sat, const sat_pass *pass,
                                         const sat_look *lk, const kc_app_sensors *sen,
                                         int64_t eval_unix, uint32_t tuned_hz,
                                         double obs_lat, double obs_lon,
                                         int rx_track, int gps_mode, int has_fft,
                                         const char *status_msg) {
    gfx_fill(368, 36, 420, 376, COL_PANEL);
    gfx_rect(368, 36, 420, 376, COL_EDGE);
    gfx_text(382, 46, sat->name, COL_TEXT, 2);
    gfx_text(670, 48, sat->mode_label, COL_ACCENT, 2);

    char row[96];
    kc_strbuf r;
    sb_init(&r, row, sizeof(row));
    sb_str(&r, "AZ "); sb_fixed(&r, lk->az_deg, 1);
    sb_str(&r, " deg   EL "); sb_fixed(&r, lk->el_deg, 1);
    sb_str(&r, " deg");
    gfx_text(382, 74, row, lk->el_deg >= 0.0 ? COL_GREEN : COL_TEXT, 1);

    sb_init(&r, row, sizeof(row));
    sb_str(&r, "RNG "); sb_fixed(&r, lk->range_km, 0);
    sb_str(&r, " km  ALT "); sb_fixed(&r, lk->alt_km, 0);
    sb_str(&r, " km  DOP ");
    if (lk->doppler_hz >= 0.0) sb_ch(&r, '+');
    sb_i64(&r, (int64_t)lk->doppler_hz);
    sb_str(&r, " Hz");
    gfx_text(382, 92, row, COL_CYAN, 1);

    sb_init(&r, row, sizeof(row));
    sb_str(&r, "RX ");
    sb_fixed(&r, (double)tuned_hz / 1e6, 6);
    sb_str(&r, " MHz  [");
    sb_str(&r, gps_mode ? "GPS FIX..." : rx_track ? "TRACK ON" : "TRACK OFF");
    sb_ch(&r, ']');
    gfx_text(382, 110, row, rx_track ? COL_YELLOW : COL_DIM, 1);

    sb_init(&r, row, sizeof(row));
    if (pass->valid) {
        int64_t dt_aos = pass->aos_unix - eval_unix;
        if (dt_aos > 0) {
            sb_str(&r, "NEXT AOS ");
            fmt_hms(&r, pass->aos_unix);
            sb_str(&r, " (in ");
            sb_i64(&r, dt_aos / 60);
            sb_str(&r, "m) MAX ");
            sb_fixed(&r, pass->max_el_deg, 0);
            sb_str(&r, "d");
        } else {
            sb_str(&r, "PASS ACTIVE! LOS ");
            fmt_hms(&r, pass->los_unix);
            sb_str(&r, " MAX ");
            sb_fixed(&r, pass->max_el_deg, 0);
            sb_str(&r, "d");
        }
    } else {
        sb_str(&r, "NO PASS IN 24H");
    }
    gfx_text(382, 130, row, pass->valid && pass->aos_unix <= eval_unix ? COL_GREEN : COL_TEXT, 1);

    sb_init(&r, row, sizeof(row));
    sb_str(&r, "HDG ");
    if (sen->flags & KC_SENSOR_HEADING) {
        sb_fixed(&r, sen->heading_deg, 0);
        double err = lk->az_deg - (double)sen->heading_deg;
        while (err > 180.0) err -= 360.0;
        while (err < -180.0) err += 360.0;
        sb_str(&r, kc_fabs(err) < 8.0 ? " [ALIGNED]" : err > 0.0 ? " [TURN R]" : " [TURN L]");
    } else {
        sb_str(&r, "--");
    }
    if (sen->flags & KC_SENSOR_TILT) {
        sb_str(&r, "  PITCH ");
        sb_fixed(&r, sen->pitch_deg, 0);
    }
    gfx_text(382, 150, row, COL_GREEN, 1);

    sb_init(&r, row, sizeof(row));
    sb_str(&r, "QTH ");
    sb_fixed(&r, obs_lat, 3);
    sb_ch(&r, ',');
    sb_fixed(&r, obs_lon, 3);
    if (sen->flags & KC_SENSOR_ENV) {
        sb_str(&r, "  ");
        sb_fixed(&r, sen->env_temp_c, 1);
        sb_str(&r, "C ");
        sb_fixed(&r, sen->pressure_pa / 100.0, 0);
        sb_str(&r, "hPa");
    }
    gfx_text(382, 168, row, COL_DIM, 1);

    const int fx = 382, fy = 194, fw = 392, fh = 180;
    gfx_fill(fx, fy, fw, fh, COL_BG);
    gfx_rect(fx, fy, fw, fh, COL_EDGE);
    gfx_line(fx + fw / 2, fy + 1, fx + fw / 2, fy + fh - 2, COL_GRID);
    if (has_fft && fft_frame.header.count > 2) {
        unsigned n = fft_frame.header.count;
        int prev_y = fy + fh - 2;
        for (int px = 0; px < fw; px++) {
            unsigned bi = (unsigned)px * n / (unsigned)fw;
            float db = fft_frame.bins[bi];
            int py = fy + fh - 2 - (int)((db + 130.0f) * (float)(fh - 6) / 90.0f);
            if (py < fy + 2) py = fy + 2;
            if (py > fy + fh - 2) py = fy + fh - 2;
            if (px > 0)
                gfx_line(fx + px - 1, prev_y, fx + px, py, COL_CYAN);
            prev_y = py;
        }
    } else {
        gfx_text(fx + 90, fy + 84, "PRESS F2 FOR LIVE DOPPLER RX", COL_DIM, 1);
    }

    gfx_text(382, 386, status_msg, COL_YELLOW, 1);
}

KC_MAIN void kc_main(void) {
    kc_app_info info = {0};
    kc_info(&info);
    kc_screen(1);
    kc_log("[sat_tracker] started\n");

    double obs_lat = 36.6512, obs_lon = 117.1201, obs_alt = 60.0;
    unsigned sat_ix = 0;

    if (kc_store_read(&store_rbuf, "qth.bin", 0, sizeof(sat_qth_store)) == (int32_t)sizeof(sat_qth_store)) {
        sat_qth_store cfg;
        uint8_t *dst = (uint8_t *)&cfg;
        for (unsigned i = 0; i < sizeof(cfg); i++)
            dst[i] = store_rbuf.data[i];
        if (cfg.magic == QTH_MAGIC && cfg.lat_e5 >= -9000000 && cfg.lat_e5 <= 9000000 &&
            cfg.lon_e5 >= -18000000 && cfg.lon_e5 <= 18000000) {
            obs_lat = (double)cfg.lat_e5 / 100000.0;
            obs_lon = (double)cfg.lon_e5 / 100000.0;
            obs_alt = (double)cfg.alt_m;
            if (cfg.sat_index < SAT_COUNT)
                sat_ix = cfg.sat_index;
            kc_log("[sat_tracker] loaded saved QTH from sandbox storage\n");
        }
    }

    int rx_track = 0, gps_mode = 0, pass_dirty = 1;
    uint32_t last_tuned_hz = 0;
    int64_t time_offset_sec = 0;
    uint32_t rx_port = 2;
    sat_pass pass = {0};
    kc_app_sensors sen = {0};
    kc_app_walltime wt = {0};
    int has_fft = 0;
    char status_msg[64] = "READY";
    uint32_t last_draw = 0, last_log = 0;

    for (;;) {
        kc_app_key key;
        while (kc_key(&key) == (int32_t)sizeof(key)) {
            if (key.code == 0x8005) {
                kc_rx_stop();
                kc_exit();
            } else if (key.code == 0x8001) { /* F1: Next Satellite */
                sat_ix = (sat_ix + 1u) % SAT_COUNT;
                pass_dirty = 1;
                last_tuned_hz = 0;
                save_qth(obs_lat, obs_lon, obs_alt, sat_ix);
            } else if (key.code == 0x8002) { /* F2: Live Doppler RX toggle */
                gps_mode = 0;
                rx_track = !rx_track;
                last_tuned_hz = 0;
                if (!rx_track) {
                    kc_rx_stop();
                    has_fft = 0;
                }
            } else if (key.code == 0x8003) { /* F3: Software GPS QTH Fix */
                rx_track = 0;
                gps_mode = !gps_mode;
                if (gps_mode) {
                    kc_app_rx grx = {.center = 1575420000ull, .span = 2000000u, .port = rx_port, .demod = 17};
                    if (kc_rx_config(&grx) != 0) {
                        grx.port = 1;
                        if (kc_rx_config(&grx) == 0)
                            rx_port = 1;
                        else
                            gps_mode = 0;
                    }
                } else {
                    kc_rx_stop();
                }
            } else if (key.code == 0x8004) { /* F4: Save QTH & Log */
                save_qth(obs_lat, obs_lon, obs_alt, sat_ix);
                sat_look lk;
                int64_t now_s = (wt.flags & KC_TIME_VALID) ? wt.unix_sec : (int64_t)SATS[sat_ix].epoch_unix;
                sat_compute_look(&SATS[sat_ix], (double)(now_s + time_offset_sec), obs_lat, obs_lon, obs_alt, &lk);
                append_pass_log(now_s + time_offset_sec, &SATS[sat_ix], &lk);
                kc_strbuf sb;
                sb_init(&sb, status_msg, sizeof(status_msg));
                sb_str(&sb, "SAVED qth.bin & passes.csv");
            } else if (key.code == 0x801f) { /* ENTER: Snap back to live NOW */
                time_offset_sec = 0;
                pass_dirty = 1;
            } else if (key.code == 0x10000) { /* Main knob: scrub time +/- 60s */
                time_offset_sec += (int64_t)key.delta * 60;
                pass_dirty = 1;
            } else if (key.code == 0x800b || key.code == 0x800c) {
                sat_ix = (sat_ix + (key.code == 0x800c ? 1u : SAT_COUNT - 1u)) % SAT_COUNT;
                pass_dirty = 1;
                last_tuned_hz = 0;
            }
        }

        uint32_t now_ms = kc_now_ms();
        if (now_ms - last_draw < 120u)
            continue;
        last_draw = now_ms;

        kc_sensors(&sen);
        kc_walltime(&wt);
        int64_t base_unix = (wt.flags & KC_TIME_VALID)
                                ? wt.unix_sec
                                : (int64_t)SATS[sat_ix].epoch_unix + (int64_t)(now_ms / 1000u);
        int64_t eval_unix = base_unix + time_offset_sec;

        if (gps_mode) {
            kc_app_fix fix;
            if (kc_gps(&fix) == (int32_t)sizeof(fix) && (fix.flags & 1u)) {
                obs_lat = (double)fix.latitude_e7 / 1e7;
                obs_lon = (double)fix.longitude_e7 / 1e7;
                obs_alt = (double)fix.msl_cm / 100.0;
                save_qth(obs_lat, obs_lon, obs_alt, sat_ix);
                gps_mode = 0;
                kc_rx_stop();
                pass_dirty = 1;
                kc_strbuf sb;
                sb_init(&sb, status_msg, sizeof(status_msg));
                sb_str(&sb, "GPS LOCK SAVED");
                kc_log("[sat_tracker] GPS fix acquired and saved\n");
            }
        }

        const sat_orbit *sat = &SATS[sat_ix];
        sat_look lk;
        sat_compute_look(sat, (double)eval_unix, obs_lat, obs_lon, obs_alt, &lk);
        if (pass_dirty || (pass.valid && eval_unix > pass.los_unix)) {
            sat_predict_pass(sat, eval_unix, obs_lat, obs_lon, obs_alt, 86400, &pass);
            pass_dirty = 0;
        }

        uint32_t tuned_hz = (uint32_t)((int64_t)sat->rx_hz + (int64_t)lk.doppler_hz);
        if (rx_track && !gps_mode) {
            int64_t diff = (int64_t)tuned_hz - (int64_t)last_tuned_hz;
            if (diff < 0) diff = -diff;
            if (!last_tuned_hz || diff >= 150) {
                kc_app_rx rx = {.center = tuned_hz, .span = 100000u, .port = rx_port,
                                .demod = sat->demod, .lowpass = 4000u, .bandwidth = sat->bw_hz};
                if (kc_rx_config(&rx) != 0 && rx_port == 2) {
                    rx.port = 1;
                    if (kc_rx_config(&rx) == 0)
                        rx_port = 1;
                }
                last_tuned_hz = tuned_hz;
            }
            if (kc_fft(&fft_frame) > (int32_t)sizeof(kc_app_fft))
                has_fft = 1;
        }

        if (now_ms - last_log >= 2000u) {
            last_log = now_ms;
            char lg[140];
            kc_strbuf sb;
            sb_init(&sb, lg, sizeof(lg));
            sb_str(&sb, "[sat] ");
            sb_str(&sb, sat->name);
            sb_str(&sb, " az=");
            sb_fixed(&sb, lk.az_deg, 1);
            sb_str(&sb, " el=");
            sb_fixed(&sb, lk.el_deg, 1);
            sb_str(&sb, " doppler=");
            sb_i64(&sb, (int64_t)lk.doppler_hz);
            sb_str(&sb, "Hz\n");
            kc_log(lg);
        }

        /* --- Render 800x454 RGB565 UI --- */
        gfx_clear(COL_BG);
        gfx_fill(0, 0, KC_WIDTH, 28, COL_PANEL);
        gfx_fill(0, 28, KC_WIDTH, 1, COL_EDGE);
        gfx_text(10, 7, "SAT DOPPLER TRACKER", COL_CYAN, 2);

        char clk[48];
        kc_strbuf cb;
        sb_init(&cb, clk, sizeof(clk));
        sb_str(&cb, (wt.flags & KC_TIME_VALID) ? "UTC " : "SIM ");
        fmt_hms(&cb, eval_unix);
        if (time_offset_sec) {
            sb_str(&cb, time_offset_sec > 0 ? " +" : " ");
            sb_i64(&cb, time_offset_sec / 60);
            sb_ch(&cb, 'm');
        }
        gfx_text(520, 10, clk, (wt.flags & KC_TIME_VALID) ? COL_GREEN : COL_YELLOW, 1);

        render_skyplot(&pass, &lk, &sen);
        render_telemetry(sat, &pass, &lk, &sen, eval_unix, tuned_hz, obs_lat, obs_lon,
                         rx_track, gps_mode, has_fft, status_msg);
        gfx_softkeys("F1 NEXT SAT", rx_track ? "F2 RX: ON" : "F2 RX: OFF",
                     gps_mode ? "F3 GPS: ON" : "F3 GPS QTH", "F4 SAVE LOG", "F5 EXIT");
        gfx_flush();
    }
}
