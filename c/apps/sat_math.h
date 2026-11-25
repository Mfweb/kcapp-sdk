/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 */

/* Freestanding Keplerian + J2 satellite propagator and Doppler calculator. */
#ifndef KCAPP_SAT_MATH_H
#define KCAPP_SAT_MATH_H
#include "kcapp_gfx.h"
#include <stdint.h>

typedef struct {
    const char *name;
    const char *mode_label;
    uint32_t rx_hz;          /* Nominal downlink Hz */
    uint32_t demod;          /* 1=FM, 3=USB, 4=LSB */
    uint32_t bw_hz;
    double epoch_unix;       /* Epoch UTC Unix seconds */
    double incl_deg;         /* Inclination (deg) */
    double raan_deg;         /* Right ascension of ascending node (deg) */
    double ecc;              /* Eccentricity */
    double argp_deg;         /* Argument of perigee (deg) */
    double mean_anom_deg;    /* Mean anomaly at epoch (deg) */
    double mean_motion_revd; /* Mean motion (rev/day) */
} sat_orbit;

typedef struct {
    double az_deg;           /* 0..360 deg, 0=N, 90=E */
    double el_deg;           /* -90..+90 deg */
    double range_km;         /* Slant range km */
    double range_rate_mps;   /* + receding, - approaching (m/s) */
    double doppler_hz;       /* Frequency shift on rx_hz (Hz) */
    double sub_lat_deg;      /* Sub-satellite latitude */
    double sub_lon_deg;      /* Sub-satellite longitude */
    double alt_km;           /* Satellite altitude above Earth sphere */
} sat_look;

typedef struct {
    int valid;
    int64_t aos_unix;
    int64_t tca_unix;
    int64_t los_unix;
    double max_el_deg;
    unsigned track_count;
    float track_az[48];
    float track_el[48];
} sat_pass;

/* GMST in radians from UTC Unix timestamp (accurate to ~0.01 deg over decades). */
static KC_NOINLINE double sat_gmst_rad(double unix_sec) {
    double jd = unix_sec / 86400.0 + 2440587.5;
    double d = jd - 2451545.0;
    double gmst_deg = 280.46061837 + 360.98564736629 * d;
    gmst_deg = kc_fmod(gmst_deg, 360.0);
    if (gmst_deg < 0.0)
        gmst_deg += 360.0;
    return gmst_deg * KC_DEG2RAD;
}

/* Propagate orbit to ECI position & velocity (km, km/s) with J2 secular RAAN/ArgP drift. */
static KC_NOINLINE void sat_eci_state(const sat_orbit *o, double unix_sec, double r_eci[3],
                                      double v_eci[3]) {
    const double MU = 398600.4418;  /* km^3/s^2 */
    const double RE = 6378.137;     /* km */
    const double J2 = 1.08262668e-3;

    double dt = unix_sec - o->epoch_unix;
    double n = o->mean_motion_revd * KC_TWO_PI / 86400.0; /* rad/s */
    /* Semi-major axis a = (MU / n^2)^(1/3) via Newton iteration. */
    double a3 = MU / (n * n);
    double a = 7000.0;
    for (int i = 0; i < 16; i++)
        a = (2.0 * a + a3 / (a * a)) / 3.0;

    double e = o->ecc;
    double incl = o->incl_deg * KC_DEG2RAD;
    double cos_i = kc_cos(incl), sin_i = kc_sin(incl);
    double p = a * (1.0 - e * e);
    double fac = 1.5 * J2 * (RE / p) * (RE / p) * n;
    double raan_dot = -fac * cos_i;
    double argp_dot = fac * (2.0 - 2.5 * sin_i * sin_i);

    double raan = o->raan_deg * KC_DEG2RAD + raan_dot * dt;
    double argp = o->argp_deg * KC_DEG2RAD + argp_dot * dt;
    double M = kc_fmod(o->mean_anom_deg * KC_DEG2RAD + n * dt, KC_TWO_PI);
    if (M < 0.0)
        M += KC_TWO_PI;

    /* Solve Kepler's equation E - e*sin(E) = M. */
    double E = M + e * kc_sin(M);
    for (int i = 0; i < 8; i++) {
        double f = E - e * kc_sin(E) - M;
        double fp = 1.0 - e * kc_cos(E);
        E -= f / fp;
    }
    double cosE = kc_cos(E), sinE = kc_sin(E);
    double r_mag = a * (1.0 - e * cosE);
    double x_orb = a * (cosE - e);
    double y_orb = a * kc_sqrt(1.0 - e * e) * sinE;
    double v_fac = kc_sqrt(MU * a) / r_mag;
    double vx_orb = -v_fac * sinE;
    double vy_orb = v_fac * kc_sqrt(1.0 - e * e) * cosE;

    double cO = kc_cos(raan), sO = kc_sin(raan);
    double cw = kc_cos(argp), sw = kc_sin(argp);
    double Px = cO * cw - sO * sw * cos_i;
    double Py = sO * cw + cO * sw * cos_i;
    double Pz = sw * sin_i;
    double Qx = -cO * sw - sO * cw * cos_i;
    double Qy = -sO * sw + cO * cw * cos_i;
    double Qz = cw * sin_i;

    r_eci[0] = Px * x_orb + Qx * y_orb;
    r_eci[1] = Py * x_orb + Qy * y_orb;
    r_eci[2] = Pz * x_orb + Qz * y_orb;
    v_eci[0] = Px * vx_orb + Qx * vy_orb;
    v_eci[1] = Py * vx_orb + Qy * vy_orb;
    v_eci[2] = Pz * vx_orb + Qz * vy_orb;
}

static KC_NOINLINE void sat_compute_look(const sat_orbit *o, double unix_sec, double obs_lat_deg,
                                         double obs_lon_deg, double obs_alt_m, sat_look *out) {
    const double RE = 6378.137;
    const double F = 1.0 / 298.257223563;
    const double E2 = F * (2.0 - F);
    const double OMEGA_E = 7.2921150e-5; /* Earth rotation rad/s */
    const double C_MPS = 299792458.0;

    double r_eci[3], v_eci[3];
    sat_eci_state(o, unix_sec, r_eci, v_eci);

    double gmst = sat_gmst_rad(unix_sec);
    double cg = kc_cos(gmst), sg = kc_sin(gmst);
    double r_ecf[3] = {
        cg * r_eci[0] + sg * r_eci[1],
        -sg * r_eci[0] + cg * r_eci[1],
        r_eci[2]
    };
    /* Velocity in ECEF frame: R_z(gmst)*v_eci - omega x r_ecf */
    double v_rot[3] = {
        cg * v_eci[0] + sg * v_eci[1],
        -sg * v_eci[0] + cg * v_eci[1],
        v_eci[2]
    };
    double v_ecf[3] = {
        v_rot[0] + OMEGA_E * r_ecf[1],
        v_rot[1] - OMEGA_E * r_ecf[0],
        v_rot[2]
    };

    double r_sat = kc_sqrt(r_ecf[0] * r_ecf[0] + r_ecf[1] * r_ecf[1] + r_ecf[2] * r_ecf[2]);
    out->sub_lat_deg = kc_asin(r_ecf[2] / (r_sat > 1.0 ? r_sat : 1.0)) * KC_RAD2DEG;
    out->sub_lon_deg = kc_atan2(r_ecf[1], r_ecf[0]) * KC_RAD2DEG;
    out->alt_km = r_sat - 6371.0;

    double lat = obs_lat_deg * KC_DEG2RAD;
    double lon = obs_lon_deg * KC_DEG2RAD;
    double sLat = kc_sin(lat), cLat = kc_cos(lat);
    double sLon = kc_sin(lon), cLon = kc_cos(lon);
    double N = RE / kc_sqrt(1.0 - E2 * sLat * sLat);
    double alt_km = obs_alt_m * 0.001;
    double obs[3] = {
        (N + alt_km) * cLat * cLon,
        (N + alt_km) * cLat * sLon,
        (N * (1.0 - E2) + alt_km) * sLat
    };

    double d[3] = {r_ecf[0] - obs[0], r_ecf[1] - obs[1], r_ecf[2] - obs[2]};
    double east  = -sLon * d[0] + cLon * d[1];
    double north = -sLat * cLon * d[0] - sLat * sLon * d[1] + cLat * d[2];
    double up    =  cLat * cLon * d[0] + cLat * sLon * d[1] + sLat * d[2];

    double rng = kc_sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    double rr_kms = rng > 1e-6 ? (d[0] * v_ecf[0] + d[1] * v_ecf[1] + d[2] * v_ecf[2]) / rng : 0.0;

    double az = kc_atan2(east, north) * KC_RAD2DEG;
    if (az < 0.0)
        az += 360.0;
    double el = kc_asin(up / (rng > 1e-6 ? rng : 1.0)) * KC_RAD2DEG;

    out->az_deg = az;
    out->el_deg = el;
    out->range_km = rng;
    out->range_rate_mps = rr_kms * 1000.0;
    out->doppler_hz = -(double)o->rx_hz * (out->range_rate_mps / C_MPS);
}

/* Predict current or next pass within horizon_sec (default 24h) and sample polar track. */
static KC_NOINLINE void sat_predict_pass(const sat_orbit *o, int64_t now_unix, double obs_lat,
                                         double obs_lon, double obs_alt, int64_t horizon_sec,
                                         sat_pass *p) {
    p->valid = 0;
    p->track_count = 0;
    p->max_el_deg = -90.0;
    sat_look cur;
    sat_compute_look(o, (double)now_unix, obs_lat, obs_lon, obs_alt, &cur);

    int64_t t_start = now_unix;
    if (cur.el_deg > 0.0) {
        /* Already above horizon: walk back up to 20 min to find AOS. */
        int64_t t = now_unix;
        for (int i = 0; i < 120; i++) {
            sat_look prev;
            sat_compute_look(o, (double)(t - 10), obs_lat, obs_lon, obs_alt, &prev);
            if (prev.el_deg <= 0.0)
                break;
            t -= 10;
        }
        p->aos_unix = t;
        p->valid = 1;
    } else {
        int64_t step = 30;
        for (int64_t t = t_start; t < t_start + horizon_sec; t += step) {
            sat_look lk;
            sat_compute_look(o, (double)t, obs_lat, obs_lon, obs_alt, &lk);
            if (lk.el_deg > 0.0) {
                /* Refine AOS to ~2 s. */
                int64_t lo = t - step, hi = t;
                for (int b = 0; b < 5; b++) {
                    int64_t mid = (lo + hi) / 2;
                    sat_compute_look(o, (double)mid, obs_lat, obs_lon, obs_alt, &lk);
                    if (lk.el_deg > 0.0)
                        hi = mid;
                    else
                        lo = mid;
                }
                p->aos_unix = hi;
                p->valid = 1;
                break;
            }
        }
    }
    if (!p->valid)
        return;

    /* Find LOS & TCA (max elevation), bounded to 30 min per LEO pass. */
    p->tca_unix = p->aos_unix;
    p->los_unix = p->aos_unix;
    for (int64_t t = p->aos_unix; t <= p->aos_unix + 1800; t += 10) {
        sat_look lk;
        sat_compute_look(o, (double)t, obs_lat, obs_lon, obs_alt, &lk);
        if (lk.el_deg > p->max_el_deg) {
            p->max_el_deg = lk.el_deg;
            p->tca_unix = t;
        }
        if (t > p->aos_unix && lk.el_deg <= 0.0) {
            p->los_unix = t;
            break;
        }
        p->los_unix = t;
    }
    int64_t dur = p->los_unix - p->aos_unix;
    if (dur < 10)
        dur = 10;
    unsigned samples = 36;
    p->track_count = samples;
    for (unsigned i = 0; i < samples; i++) {
        double ts = (double)p->aos_unix + (double)dur * (double)i / (double)(samples - 1);
        sat_look lk;
        sat_compute_look(o, ts, obs_lat, obs_lon, obs_alt, &lk);
        p->track_az[i] = (float)lk.az_deg;
        p->track_el[i] = (float)(lk.el_deg < 0.0 ? 0.0 : lk.el_deg);
    }
}
#endif
