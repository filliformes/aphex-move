/* ms_esp.h - external signal processor of the MS-20 (board KLM-129) and external input of the MS-10.
 * Author: Filliformes. License: MIT. Recipe, part values and acceptance numbers: docs/circuits/esp.md
 *
 * One call of ms_esp_tick per 44.1 kHz sample. The input is the line-in, 1.0 = 1.5 V at the jack (3 Vpp, the printed limit). Outputs are
 * volts at the drawn jacks. The amplifier runs at 88.2 kHz because it clips; the rest runs at 44.1 kHz.
 *
 * Parts and where they are
 *   J1 R51 VR7 R53 C17 C16 C15 R50 R49 IC7    SIGNAL LEVEL, two clipping stages      ms_esp_amp, ms_esp_rail, ms_esp_level
 *   R47 R46 J9                                AMP OUT divider                         MS_ESP_AMPOUT
 *   R55 R56 C12 C10 R52 R45 VR6ab IC6a        LOW CUT, 2 poles                        ms_esp_filter, ms_esp_cuts
 *   R44 R42 C8 C9 VR5 IC6b, R43 R41 C5 C7 IC5 HIGH CUT, 4 poles                       ms_esp_filter, ms_esp_cuts
 *   R39 R40 J17                               FILTER OUT divider                      MS_ESP_FILTOUT
 *   IC2a R28 R29 R30, IC2b                    comparator with hysteresis, inverter    ms_esp_count
 *   C4 C3 D2 D3 TR2 C2 R18 R23 IC2c IC2d VR2  one pulse of fixed width per crossing   ms_esp_count (MS_ESP_T)
 *   IC4 R37 R54 VR6cd C11 C6 IC3              0 / 15 V pulse and its average          ms_esp_count
 *   R36 VR4 R38 J18                           CV ADJUST                               ms_esp_cv_gain
 *   D4 R48 C1 R3 IC1a R11 R35 J29             peak follower, ENV OUT                  ms_esp_follow
 *   IC1b R19 R20 R21 VR3 R1 D1 R9 R34 J30     THRESHOLD, TRIG OUT                     ms_esp_follow
 *   MS-10: R47 VR8 R50 IC5a R56 R59           input amplifier into the filter         ms_esp_amp10
 * Not in the machine: the Track and Quantized converters (yin.h) in place of the comparator, the pulse and the average.
 *
 * Use: ms_esp_init once; ms_esp_set when something changed (at most once per block); ms_esp_tick per sample.
 * Before a pause call ms_esp_set with active = 0. The next set with active != 0 then starts like a machine just switched on, faded in over
 * 3 ms. If the engine simply stopped calling, it must call ms_esp_restart before the first new tick. */
#ifndef MS_ESP_H
#define MS_ESP_H

#include "ms_common.h"
#include "../yin.h"

/* what is listened to (field `active`) */
#define MS_ESP_USE_JACKS 1          /* any of AMP OUT, FILTER OUT, ENV OUT, TRIG OUT */
#define MS_ESP_USE_CV    2          /* CV OUT: the pitch converter runs */
/* pitch converters */
enum { MS_ESP_OFF = 0, MS_ESP_TRACK = 1, MS_ESP_QUANT = 2, MS_ESP_MS20 = 3 };

#define MS_ESP_VREF    1.5f                     /* volts at the jack for a line-in sample of 1.0 */
#define MS_ESP_VK      (MS_RAIL / 22.0f)        /* IC7b: input volts at which its output meets the rail (R49 / R50 = 22) */
#define MS_ESP_AMPOUT  (2.7f / 24.7f)           /* R47 22k, R46 2.7k */
#define MS_ESP_FILTOUT (2.7f / 12.7f)           /* R39 10k, R40 2.7k */
#define MS_ESP_VTU     (15.0f / 231.0f)         /* IC2a flips up: R28 10k, R29 220k, R30 1k */
#define MS_ESP_VTD     (-14.85f / 221.0f)       /* and back */
#define MS_ESP_T       291.6077e-6f             /* pulse width, s: C2, R18, R23, R27, R32, R17, R24, R25, VR2 at 75k */
#define MS_ESP_VPH     (30.0f * MS_ESP_T)       /* volts per Hz at IC3: two pulses of 15 V per cycle */
#define MS_ESP_VCOHZ   8.013489e-3f             /* volts per Hz that the VCOs want at 8' */
#define MS_ESP_TRIGHI  4.97f                    /* TRIG OUT at rest */
#define MS_ESP_PIN3    (47.0f / 4747.0f)        /* MS-10: R56 4.7k into R59 47 */
#define MS_ESP_NTAB    440
#define MS_ESP_CTL     32                       /* samples between two coefficient updates while a knob glides */

/* Always start from ms_esp_default() and change fields: the tolerances must not be 0 */
typedef struct {
    int   active;         /* sum of MS_ESP_USE_..., 0 = nothing of this board is patched */
    int   ms10;           /* 1 = also run the MS-10 input amplifier (output `pin3`). The board above keeps working if `active` says so */
    int   pitch_mode;     /* MS_ESP_OFF, _TRACK, _QUANT, _MS20 */
    int   trig_inv;       /* 0 = the machine (0 V while there is sound), 1 = through an inverter */
    float level;          /* SIGNAL LEVEL (VR7; VR8 on the MS-10), pot travel 0..1 */
    float lo_cut;         /* LOW CUT (VR6), travel 0..1 = 47 .. 2411 Hz; it also sets the averager */
    float hi_cut;         /* HIGH CUT (VR5), travel 0..1 = 104 .. 5305 Hz */
    float cv_adjust;      /* CV ADJUST (VR4), travel 0..1; ms_esp_unison() gives the travel that is in tune */
    float cv_load;        /* ohms hanging on CV OUT: the VCO scale resistors in parallel, 133k with both at 8' */
    float threshold;      /* THRESHOLD (VR3), travel 0..1; never fires above 0.95 */
    float lag;            /* factor on the averager's time (C11, C6), 0.05..20, 1 = the machine; Track and Quantized: 11.3 ms x lag */
    float env_atk;        /* s, 0.0001..2; 0.001 = the machine (R48 x C1) */
    float env_rel;        /* s, 0.0005..10; 0.022 = the machine (R3 x C1) */
    /* tolerances of this unit, all factors, 1 = nominal (spread: recipe section 7) */
    float tol_rc_lo;      /* C12, C10 with R52, R45: +-10 % and +-5 % */
    float tol_pot_lo;     /* VR6 track: +-20 % (all four gangs) */
    float tol_rc_hi;      /* C8, C9, C5, C7 with R41..R44 */
    float tol_pot_hi;     /* VR5 track */
    float tol_avg;        /* C11, C6: +-10 % */
    float tol_pulse;      /* pulse width after VR2 was set: volts per Hz of the MS-20 converter only */
    float tol_c1;         /* C1: +-20 %, attack and release */
    float tol_thr;        /* trigger thresholds: +-5 % */
    float tol_c17;        /* C17: +-10 % */
} ms_esp_p;

typedef struct {
    float amp[2];         /* AMP OUT, V, two samples at 88.2 kHz (older first), at most 1.476 V. Source 2.4k */
    float filter;         /* FILTER OUT, V. Source 2.1k */
    float cv;             /* CV OUT, V, with `cv_load` connected */
    float env;            /* ENV OUT, 0 .. 6.75 V. Source 1.35k */
    float trig;           /* TRIG OUT, 0 or 4.97 V; the falling edge is the MS-20 trigger (trig_inv = 0) */
    int   on;             /* 1 while the sound is above the threshold, whatever trig_inv says */
    float pin3[2];        /* MS-10: V to add at pin 3 of the KORG35, 88.2 kHz, at most 0.134 V; 0 when ms10 = 0 */
} ms_esp_out;

typedef struct {
    ms_esp_p p;
    int   ready, moving, ctl;
    float level, lo, hi, cvg, cvg_to;                       /* gliding values */
    ms_hb_t up;
    float fade, fade10;
    /* amplifier: K = J17 / (gF + G17), W = J16 / G16, X = J15 / G15, all in volts */
    float cA, cD, cK, egU, k1, k2, q2, dg1, dg2;
    float gU, gA, ie, S, m1, D2, k1h, k2h, q2h;             /* IC7a on its rail */
    float K, W, X, r1;
    float g10, k10, y10;                                    /* MS-10 */
    /* filters */
    float lk, lg, lgn, la, i1, i2, hG, z[4];
    /* MS-20 converter */
    float aG, T, left, yp, q[2]; int st;
    /* Track, Quantized */
    float kt, target, held; int have, heard, ypos, ycnt, yk; float ysum;
    /* follower and trigger */
    float KA, KR, c1, thu, thd; int on;
    float tab[MS_ESP_NTAB];                                 /* A through D4 + R48, 1/32 V apart */
    float ybuf[2048], ylin[1536], ycmndf[512];              /* YIN: 16 KB, no allocation */
} ms_esp_t;

/* ------------------------------------------------------------------------------------------------ parameters */
static inline float ms_esp_tan(float x) { float q = x * x; return x * (945.0f - 105.0f * q + q * q) / (945.0f - 420.0f * q + 15.0f * q * q); }  /* 1e-8 up to 0.5 */

/* R36 470, VR4 10k A, R38 1k: volts at J18 per volt at IC3, into a load */
static inline float ms_esp_cv_gain(float travel, float load) {
    float w = 1e4f * ms_pot_a(travel), a = 1000.0f + w, b = 10470.0f - w;
    return a * load / ((a + b) * load + a * b);
}
/* Travel of CV ADJUST at which a VCO at 8' sounds in unison with the input, for every converter (0.979 with 133k) */
static inline float ms_esp_unison(float load) {
    float a = 0.0f, b = 1.0f;
    for (int i = 0; i < 24; i++) { float m = 0.5f * (a + b); if (ms_esp_cv_gain(m, load) * MS_ESP_VPH < MS_ESP_VCOHZ) a = m; else b = m; }
    return b;
}
static inline ms_esp_p ms_esp_default(void) {
    ms_esp_p p; memset(&p, 0, sizeof p);
    p.active = MS_ESP_USE_JACKS | MS_ESP_USE_CV; p.pitch_mode = MS_ESP_MS20;
    p.level = 0.5f; p.hi_cut = 1.0f; p.threshold = 0.1f; p.lag = 1.0f; p.env_atk = 0.001f; p.env_rel = 0.022f;
    p.cv_load = 133333.0f; p.cv_adjust = ms_esp_unison(p.cv_load);
    p.tol_rc_lo = p.tol_pot_lo = p.tol_rc_hi = p.tol_pot_hi = p.tol_avg = p.tol_pulse = p.tol_c1 = p.tol_thr = p.tol_c17 = 1.0f;
    return p;
}

/* SIGNAL LEVEL. Trapezoidal capacitors, solved by hand: no iteration, every denominator is a sum of positive terms */
static inline void ms_esp_level(ms_esp_t *t) {
    const float gF = 1e-6f, g1 = 1e-4f, g2 = 1.0f / 230000.0f;                       /* R53; R50; R50 + R49 */
    const float G16 = 2e-6f * MS_FS2, iG15 = 1.0f / (2e-6f * MS_FS2);                /* C16, C15 */
    float x = t->level, gU = 1.0f / ms_max(x * 1e6f, 100.0f), gA = 1.0f / (2200.0f + (1.0f - x) * 1e6f);   /* VR7; R51 */
    float c = 100e-12f * t->p.tol_c17 + (gF + gU + gA) * 5.30516477e-8f;              /* C17, and IC7's 3 MHz as a capacitor */
    float wt = 50265.4825f * c / (gF + gU);                                          /* treble match at 8 kHz: ms_esp_clip averages two samples */
    c *= sqrtf(ms_max((0.920976542f * (1.0f + wt * wt) - 1.0f) * (1.0f / 1.05673213f), 1e-4f)) / wt;   /* cos^2 q, (tan q / q)^2, q = 0.28495 */
    float G17 = 2.0f * c * MS_FS2, ie = gF + G17, e = 1.0f / ie, cK = 2.0f * G17 * e;
    float D = 1.0f / (gU + G16 * (1.0f + e * gU)), Q = D + iG15;
    if (t->cK > 0.0f) t->K *= cK / t->cK;                                            /* C17 keeps its voltage */
    t->cA = e * gA; t->cD = D * G16; t->cK = cK; t->egU = e * gU; t->dg1 = D * g1; t->dg2 = D * g2;
    t->k1 = 1.0f / (1.0f + Q * g1); t->k2 = 1.0f / (1.0f + Q * g2); t->q2 = Q * g2;
    t->gU = gU; t->gA = gA; t->ie = ie; t->S = 1.0f / (gA + gU + ie); t->m1 = t->S * gU;
    t->D2 = 1.0f / (G16 + gU * (1.0f - t->m1)); Q = t->D2 + iG15;
    t->k1h = 1.0f / (1.0f + Q * g1); t->k2h = 1.0f / (1.0f + Q * g2); t->q2h = Q * g2;
    if (t->p.ms10) {                                                                 /* VR8 1M B, R50 1M, R47 4.7k */
        float g = 1.0f / ((gU + gF) * (4700.0f + (1.0f - x) * 1e6f));
        /* ms_esp_clip takes 0.56 dB at 10 kHz; IC5's 3 MHz would take (f / fc)^2. Pre-emphasis k makes up the difference */
        float f = (1.0f + g) * (1.0f / 300.0f), R = 1.0f / (0.878384f * (1.0f + f * f)), A = R - 1.0f, B = 1.0f - 0.756768f * R;
        float k = ms_min(A / (B + sqrtf(ms_max(B * B - A * A, 0.0f))), 0.6f);
        t->k10 = k; t->g10 = g * (1.0f + k);
    }
}
static inline void ms_esp_cuts(ms_esp_t *t) {
    float pl = 1e5f * ms_pot_a(1.0f - t->lo) * t->p.tol_pot_lo, ph = 1e5f * ms_pot_a(1.0f - t->hi) * t->p.tol_pot_hi;   /* 100k C pots */
    float R = 2000.0f + pl, r = 404.7619f / R, q = sqrtf(1.0f + r);                  /* R52, R45; R55 || R56 */
    float g = ms_esp_tan(0.5f / (MS_FS * 33e-9f * t->p.tol_rc_lo * R * q)), k = (2.0f + r) / q;   /* C12, C10 */
    t->lg = g; t->lk = g + k; t->la = 1.0f / (1.0f + g * (g + k)); t->lgn = (1000.0f / 1680.0f) / (1.0f + r);
    g = ms_esp_tan(0.5f / (MS_FS * 15e-9f * t->p.tol_rc_hi * (2000.0f + ph))); t->hG = g / (1.0f + g);        /* C8, C9, C5, C7 */
    g = ms_esp_tan(0.5f / (MS_FS * 56e-9f * t->p.tol_avg * (10150.0f + pl) * t->p.lag)); t->aG = g / (1.0f + g);   /* C11, C6; R37, R54, IC4 */
}
/* Knobs glide exponentially, 5 ms (95 % in 15 ms), one step per 32 samples; when they have arrived nothing is computed any more */
static __attribute__((noinline, unused)) void ms_esp_glide(ms_esp_t *t) {
    const float c = 0.13508f;                                                        /* 1 - exp(-32 / (44100 x 0.005)) */
    float to[4], *v[4]; int still = 1, m = 0;
    to[0] = t->p.level; to[1] = t->p.lo_cut; to[2] = t->p.hi_cut; to[3] = t->cvg_to;
    v[0] = &t->level; v[1] = &t->lo; v[2] = &t->hi; v[3] = &t->cvg;
    for (int i = 0; i < 4; i++) {
        float d = to[i] - *v[i]; if (d == 0.0f) continue;
        m |= 1 << i;
        if (fabsf(d) < 2e-5f) *v[i] = to[i]; else { *v[i] += c * d; still = 0; }
    }
    if (m & 1) ms_esp_level(t);
    if (m & 6) ms_esp_cuts(t);
    if (still) t->moving = 0;
}

/* ------------------------------------------------------------------------------------------------ start, pause */
static inline void ms_esp_clear_cv(ms_esp_t *t) {
    t->left = t->yp = t->q[0] = t->q[1] = 0.0f; t->st = 0;
    t->target = t->held = t->ysum = 0.0f; t->have = t->heard = t->ypos = t->ycnt = t->yk = 0;
    memset(t->ybuf, 0, sizeof t->ybuf);
}
/* every capacitor empty, sound faded in over 3 ms; parameters and coefficients stay */
static inline void ms_esp_restart(ms_esp_t *t) {
    memset(&t->up, 0, sizeof t->up);
    t->K = t->W = t->X = t->r1 = t->y10 = t->fade = t->fade10 = 0.0f;
    t->i1 = t->i2 = t->z[0] = t->z[1] = t->z[2] = t->z[3] = 0.0f;
    t->c1 = 0.0f; t->on = 0;
    ms_esp_clear_cv(t);
}
static inline void ms_esp_init(ms_esp_t *t) {
    memset(t, 0, sizeof *t);
    for (int n = 1; n < MS_ESP_NTAB; n++) {                                          /* D4 1S1555 (n = 1.752, Is = 2.52 nA) and R48 1k */
        double u = n / 32.0, nv = 1.752 * 0.02585, is = 2.52e-9, i = u > 0.6 ? (u - 0.6) / 1e3 : 1e-9;
        for (int k = 0; k < 60; k++) { i -= (nv * log(1.0 + i / is) + 1e3 * i - u) / (nv / (i + is) + 1e3); if (i < 0.0) i = 0.0; }
        t->tab[n] = (float)i;
    }
    ms_esp_restart(t);
}
static inline void ms_esp_set(ms_esp_t *t, const ms_esp_p *np) {
    ms_esp_p o = t->p, *p = &t->p; *p = *np;
    p->level = ms_clamp(p->level, 0.0f, 1.0f); p->lo_cut = ms_clamp(p->lo_cut, 0.0f, 1.0f); p->hi_cut = ms_clamp(p->hi_cut, 0.0f, 1.0f);
    p->lag = ms_clamp(p->lag, 0.05f, 20.0f); p->cv_load = ms_max(p->cv_load, 1000.0f);
    float at = ms_clamp(p->env_atk, 1e-4f, 10.0f), rl = ms_clamp(p->env_rel, 5e-4f, 10.0f), x = ms_clamp(p->threshold, 0.0f, 1.0f);
    t->KA = 0.001f / (MS_FS * 1e-6f * p->tol_c1 * at); t->KR = 1.0f / (MS_FS * p->tol_c1 * rl);         /* C1; R48; R3 */
    float l = 820.0f + 1e4f * x, h = 680.0f + 1e4f * (1.0f - x), rs = l * h / 11500.0f;                /* R1, VR3, R20 */
    float b = (3300.0f + rs) / (103300.0f + rs), v = 15.0f * l / 11500.0f * (1.0f - b);                /* R21, R19 */
    t->thu = (v + MS_RAIL * b) * p->tol_thr; t->thd = (v - MS_RAIL * b) * p->tol_thr;
    t->T = MS_ESP_T * MS_FS * p->tol_pulse; t->kt = ms_min(0.002f / p->lag, 1.0f);
    t->cvg_to = ms_esp_cv_gain(p->cv_adjust, p->cv_load);

    int was = t->ready && (o.active || o.ms10);
    if (!was) ms_esp_restart(t);                                                      /* first use, or back from a pause */
    else if (p->active && !o.active) {                                                /* only the MS-10 amplifier was running: leave it alone */
        ms_hb_t u = t->up; float y = t->y10, f = t->fade10; ms_esp_restart(t); t->up = u; t->y10 = y; t->fade10 = f;
    }
    else if (p->pitch_mode != o.pitch_mode || (p->active & ~o.active & MS_ESP_USE_CV)) ms_esp_clear_cv(t);
    if (p->ms10 && !o.ms10) t->y10 = t->fade10 = 0.0f;
    if (!was) {
        t->level = p->level; t->lo = p->lo_cut; t->hi = p->hi_cut; t->cvg = t->cvg_to; t->cK = 0.0f; t->ready = 1; t->moving = 0;
        ms_esp_level(t); ms_esp_cuts(t);
    } else {
        t->moving = 1;
        if (p->ms10 != o.ms10 || p->tol_c17 != o.tol_c17) ms_esp_level(t);
        if (p->lag != o.lag || p->tol_rc_lo != o.tol_rc_lo || p->tol_pot_lo != o.tol_pot_lo || p->tol_rc_hi != o.tol_rc_hi
            || p->tol_pot_hi != o.tol_pot_hi || p->tol_avg != o.tol_avg) ms_esp_cuts(t);
    }
}

/* ------------------------------------------------------------------------------------------------ signal path */
/* Mean of a hard limit at +-L while its input moves from a to b in a straight line (first-order antiderivative anti-aliasing).
 * Written per case, so that no difference of two large numbers appears: safe when a and b are equal or meet at the corner. */
static inline float ms_esp_clip(float a, float b, float L) {
    float fa = fabsf(a), fb = fabsf(b);
    if (MS_LIKELY(ms_max(fa, fb) <= L)) return 0.5f * (a + b);
    if (fa > L && fb > L) return a * b > 0.0f ? (b > 0.0f ? L : -L) : L * (a + b) / fabsf(b - a);
    float o = fa > L ? a : b, i = fa > L ? b : a;                                     /* outside, inside */
    float s = o > 0.0f ? 1.0f : -1.0f, d = L - s * i;
    return s * (L - 0.5f * d * d / (s * (o - i)));
}
/* IC7a against its rail: its minus input leaves ground (m). Solves the same three capacitors with that output fixed */
static __attribute__((noinline, unused)) float ms_esp_rail(const ms_esp_t *t, float u, float *va, float *vn, float *vr) {
    const float G16 = 2e-6f * MS_FS2, g1 = 1e-4f, g2 = 1.0f / 230000.0f;
    float A = *va > 0.0f ? MS_RAIL : -MS_RAIL, m0 = t->S * (u * t->gA + (A - t->K) * t->ie);
    float a = t->D2 * (G16 * (A - t->W) + t->gU * m0), P = a - t->X, r = P * t->k1h, n;
    if (fabsf(r) > MS_ESP_VK) { float R = r > 0.0f ? MS_RAIL : -MS_RAIL; r = (P - R * t->q2h) * t->k2h; n = a - t->D2 * g2 * (r + R); }
    else n = a - t->D2 * g1 * r;
    *va = A; *vn = n; *vr = r;
    return m0 + t->m1 * n;
}
/* IC7a and IC7b, one 88.2 kHz step: volts at the jack -> volts at IC7b. Try both op-amps free, then IC7b on its rail, then IC7a: each case
 * is linear, so there is nothing to iterate */
static inline float ms_esp_amp(ms_esp_t *t, float u) {
    float s = t->K - u * t->cA, a = t->cD * (s - t->W), P = a - t->X, vr = P * t->k1, vn, m = 0.0f;
    if (MS_LIKELY(fabsf(vr) <= MS_ESP_VK)) vn = a - t->dg1 * vr;
    else {                                                                           /* IC7b on a rail: R49 no longer feeds back, C15 sees 230k */
        float R = vr > 0.0f ? MS_RAIL : -MS_RAIL;
        vr = (P - R * t->q2) * t->k2; vn = a - t->dg2 * (vr + R);
    }
    float va = s - t->egU * vn;
    if (MS_UNLIKELY(fabsf(va) > MS_RAIL)) { float A = va, n, r; m = ms_esp_rail(t, u, &A, &n, &r); va = A; vn = n; vr = r; }   /* copies: keeps the usual path in registers */
    float w = va - vn, x = vn - vr;
    t->K = t->cK * (va - m) - t->K; t->W = w + w - t->W; t->X = x + x - t->X;
    float y = -22.0f * ms_esp_clip(t->r1, vr, MS_ESP_VK);
    t->r1 = vr;
    return y;
}
/* MS-10, IC5a: inverting, clips at 13.5 V, then R56 / R59 */
static inline float ms_esp_amp10(ms_esp_t *t, float u) {
    float y = u * t->g10 - t->k10 * t->y10, c = ms_esp_clip(t->y10, y, MS_RAIL);
    t->y10 = y;
    return -MS_ESP_PIN3 * c;
}
/* one real pole, trapezoidal: safe while its frequency moves */
static inline float ms_esp_pole(float *z, float x, float G) { float d = (x - *z) * G, y = d + *z; *z = y + d; return y; }
/* LOW CUT and HIGH CUT: volts at IC5 */
static inline float ms_esp_filter(ms_esp_t *t, float v) {
    float y = (v * t->lgn - t->i2 - t->lk * t->i1) * t->la, v1 = t->lg * y + t->i1, v2 = t->lg * v1 + t->i2;
    t->i1 = v1 + v1 - t->i1; t->i2 = v2 + v2 - t->i2;
    y = ms_esp_pole(&t->z[0], y + MS_TINY, t->hG); y = ms_esp_pole(&t->z[1], y, t->hG);
    y = ms_esp_pole(&t->z[2], y, t->hG); return ms_esp_pole(&t->z[3], y, t->hG);
}
/* MS-20 converter: volts at IC3. Crossings and pulse ends are timed inside the sample */
static inline float ms_esp_count(ms_esp_t *t, float y) {
    float high, c;
    if (MS_UNLIKELY(t->st ? y <= MS_ESP_VTD : y >= MS_ESP_VTU)) {                     /* a crossing (re)starts the pulse, up and down */
        float f = ms_clamp(((t->st ? MS_ESP_VTD : MS_ESP_VTU) - t->yp) / (y - t->yp), 0.0f, 1.0f);
        t->st = !t->st; high = ms_min(t->left, f) + 1.0f - f; t->left = t->T - (1.0f - f);
    } else { high = ms_min(t->left, 1.0f); t->left -= high; }
    t->yp = y; c = 15.0f * high + MS_TINY;                                            /* IC4 */
    return ms_esp_pole(&t->q[1], ms_esp_pole(&t->q[0], c, t->aG), t->aG);
}
/* Track and Quantized: one YIN search per 1024 samples, 64 lags every 128 samples, 86 Hz to 1.47 kHz. Holds the last pitch */
static __attribute__((noinline, unused)) void ms_esp_search(ms_esp_t *t) {
    int k = t->yk;
    if (k == 0) {
        float m = 0.0f;
        for (int j = 0; j < 1536; j++) t->ylin[j] = t->ybuf[(t->ypos - 1536 + j) & 2047];
        for (int j = 1024; j < 1536; j++) m = ms_max(m, fabsf(t->ylin[j]));           /* the last 11.6 ms: one period of 86 Hz */
        t->heard = m >= MS_ESP_VTU * MS_ESP_FILTOUT;                                  /* too weak for the machine's comparator: hold, or hiss would play */
    }
    if (t->heard) yin_slice(t->ylin, 1024, k ? k * 64 : 1, k * 64 + 64, &t->ysum, t->ycmndf);
    t->yk = (k + 1) & 7;
    if (k == 7 && t->heard) {
        float tau = 0.0f;
        if (yin_pick(30, 512, 0.15f, t->ycmndf, &tau) && tau > 0.0f) {
            float hz = MS_FS / tau;
            if (t->p.pitch_mode == MS_ESP_QUANT) {                                    /* nearest semitone of A4 = 440 Hz */
                float s = ms_log2(hz * (1.0f / 440.0f)) * 12.0f + 64.5f; hz = 440.0f * ms_exp2(((float)(int)s - 64.0f) * (1.0f / 12.0f));
            }
            t->target = ms_min(hz * MS_ESP_VPH, MS_RAIL);
            if (!t->have) { t->have = 1; t->held = t->target; }                       /* the first note does not glide up from 0 V */
        }
    }
}
static inline float ms_esp_track(ms_esp_t *t, float f) {
    t->ybuf[t->ypos] = f; t->ypos = (t->ypos + 1) & 2047;
    if (MS_UNLIKELY(++t->ycnt >= 128)) { t->ycnt = 0; ms_esp_search(t); }
    t->held += t->kt * (t->target - t->held);
    return t->held;
}
/* Peak follower (volts on C1) and trigger */
static inline void ms_esp_follow(ms_esp_t *t, float v) {
    float d = v - t->c1, c = t->c1 - t->c1 * t->KR + MS_TINY;
    if (d > 0.0f) { float f = d * 32.0f; int n = (int)f; const float *q = t->tab + n; c += (q[0] + (f - (float)n) * (q[1] - q[0])) * t->KA; }
    t->c1 = c;
    c = ms_min(c + c, MS_RAIL);                                                       /* IC1a */
    t->on = t->on ? c >= t->thd : c > t->thu;                                         /* IC1b */
}

/* One 44.1 kHz sample */
static inline void ms_esp_tick(ms_esp_t *t, float in, ms_esp_out *o) {
    if (MS_UNLIKELY(!(t->p.active | t->p.ms10))) { memset(o, 0, sizeof *o); o->trig = t->p.trig_inv ? 0.0f : MS_ESP_TRIGHI; return; }
    if (MS_UNLIKELY(--t->ctl <= 0)) { t->ctl = MS_ESP_CTL; if (t->moving) ms_esp_glide(t); }
    float u[2];
    if (MS_UNLIKELY(ms_bad(in))) in = 0.0f;
    ms_hb_up(&t->up, ms_clamp(in, -16.0f, 16.0f) * MS_ESP_VREF, &u[0], &u[1]);
    if (t->p.ms10) {
        float f = 1.0f;
        if (MS_UNLIKELY(t->fade10 < 1.0f)) { f = t->fade10; t->fade10 += 1.0f / 128.0f; }
        o->pin3[0] = ms_esp_amp10(t, u[0] * f); o->pin3[1] = ms_esp_amp10(t, u[1] * f);
        if (!t->p.active) { o->amp[0] = o->amp[1] = o->filter = o->cv = o->env = 0.0f; o->on = 0; o->trig = t->p.trig_inv ? 0.0f : MS_ESP_TRIGHI; return; }
    } else o->pin3[0] = o->pin3[1] = 0.0f;
    if (MS_UNLIKELY(t->fade < 1.0f)) { u[0] *= t->fade; u[1] *= t->fade; t->fade += 1.0f / 128.0f; }

    float v0 = ms_esp_amp(t, u[0] + 1e-15f), v1 = ms_esp_amp(t, u[1] + 1e-15f), v = 0.5f * (v0 + v1);
    o->amp[0] = v0 * MS_ESP_AMPOUT; o->amp[1] = v1 * MS_ESP_AMPOUT;
    float y = ms_esp_filter(t, v);
    o->filter = y * MS_ESP_FILTOUT;
    float c = 0.0f;
    if ((t->p.active & MS_ESP_USE_CV) && t->p.pitch_mode != MS_ESP_OFF)
        c = ms_min(t->p.pitch_mode == MS_ESP_MS20 ? ms_esp_count(t, y) : ms_esp_track(t, o->filter), MS_RAIL);   /* IC3 */
    o->cv = c * t->cvg;
    ms_esp_follow(t, v);
    o->env = ms_min(t->c1, 0.5f * MS_RAIL);
    o->on = t->on;
    o->trig = (t->on != 0) != (t->p.trig_inv != 0) ? 0.0f : MS_ESP_TRIGHI;
}

#endif
