/* ms_ota.h - high-pass and low-pass of the later MS-20: board KLM-307, two LM13600 ("REV.2 OTA"). From the mixer (node 13) to
 * node 14 and node 18. Author: Filliformes. License: MIT.
 * Recipe, sources and doubts: docs/circuits/filter_ota.md. Volts everywhere. Control at 44.1 kHz, audio at 88.2 kHz.
 *
 *   ms_ota_p p; ms_ota_default(&p); p.peak_lp = 0.7f; ...
 *   ms_ota_t t; ms_ota_init(&t, &p);                      once: fills the tables (libm, a few ms on the Move). 20 kB
 *   ms_ota_set(&t, &p);                                   when a parameter moved, at most once per block. Glides are inside
 *   u_lp = ms_ota_u_cut(knob) + ms_ota_u_volt(eg2, w) ... cutoff in octaves at the base of Q2, summed by the engine
 *   ms_ota_tick(&t, x, u_hp, u_lp, y);                    per 44.1 kHz sample: two samples in, two out.
 *                                                         The cutoffs belong to the second of the two
 *
 * Where the parts are
 *   ms_ota_step   IC1, IC3 pairs (tanh), their feet R1 R2 R3 R5 to R8, R19 R21 R22 R24 to R27, integrators C1 C2 C4 C5;
 *                 Darlington followers with R4, R9, R23, R28; resonance amplifiers IC2, IC4 with D1 to D6, D8 to D13 (table);
 *                 coupling C11, C7
 *   ms_ota_slow   PEAK pots with R10, R29 and their 2.2k; loads R38 R39; bend and sink limit of the followers
 *   ms_ota_init   converter Q1, Q2 with R13 to R18, R32 to R37 (table over the octaves), diode strings
 *   ms_ota_u_*    knobs: CUTOFF 270k, FC ADJ 1M, T.EXT and EG2 47k, all into 2.2k
 *
 * How it is solved. Both filters are the same pair of equations, so they run side by side in a two-lane vector { high-pass, low-pass }.
 * Implicit midpoint, one Newton step from a predicted point: the inverse of the last sample is applied to what has moved since. That
 * prediction is worth a Newton step and costs no nonlinear function, so one step does what took two. A second step runs only
 * when the first one moved a voltage by more than MS_OTA_AGAIN (a saw's jump into an open filter, hard drive, loud noise).
 * What limits the speed is the chain of results that wait for each other, not the number of operations: that is why sums are
 * written in a fixed order (MS_OTA_FIRST) and the fractions N / D stay undivided.
 * In series the low-pass hears the high-pass one 44.1 kHz sample later (23 us). In the notch both hear the same sample.
 *
 * Mode changes are cross-fades of 10 ms between mix weights. A filter that the mode does not use keeps running on silence, so it
 * comes back at rest: its lane costs nothing. */
#ifndef MS_OTA_H
#define MS_OTA_H

#include "ms_common.h"

#define MS_OTA_R9      4.7e3        /* ohm, pull-down of node 14. The drawing prints "47K"; its twin R4 is 4.7k and R9 carries the heavier
                                     * load. With 47k node 14 would clip at -1.0 V, H2 at -15 dB for two oscillators (recipe, 9 no. 1) */
#define MS_OTA_QMAX    12.9f        /* V, a capacitor's range less the rest drop: the pair's pin swings from -14.4 to +14.2 V */
#define MS_OTA_QMIN    (-15.65f)
#define MS_OTA_HALF    (0.5f * (MS_OTA_QMAX - MS_OTA_QMIN))
#define MS_OTA_K1      0.0210728    /* low-pass, first pair: (1/10k) / (2/10k + 1/220). R19 R21 R22 */
#define MS_OTA_K2      0.0215264    /* the three other pairs: 220 / 10220 */
#define MS_OTA_IREF    31.9e-6      /* A, R17 and R35 470k */
#define MS_OTA_TRIM    0.12f        /* octaves, FC ADJ: 537 Hz with the knob at 5, which sings at 500 Hz with PEAK at 10 (service manual) */
#define MS_OTA_UMIN    (-12.0f)     /* octaves, range of the converter table */
#define MS_OTA_UMAX    9.0f
#define MS_OTA_UN      672          /* 32 cells per octave */
#define MS_OTA_DN      1024         /* resonance table, 160 cells per volt, -3.2 .. 3.2 V */
#define MS_OTA_AGAIN   0.3f         /* V, see above */
#define MS_OTA_HARD    4            /* samples: after such a step the careful path stays on for that long */
#define MS_OTA_SLOW    32           /* samples at 44.1 kHz between two updates of the slow coefficients */
#define MS_OTA_PGLIDE  28           /* of those updates: PEAK takes 20 ms */
#define MS_OTA_MGLIDE  441          /* samples: a mode change takes 10 ms */

enum { MS_OTA_HPLP, MS_OTA_LP, MS_OTA_HP, MS_OTA_NOTCH };

typedef struct {
    int   ms10;             /* 1 = low-pass alone, whatever the mode. The MS-10 never had this board: same constants */
    int   mode;             /* MS_OTA_HPLP = the machine. LP, HP, NOTCH (node 14 minus node 18) are not on it */
    float peak_hp, peak_lp; /* travel of PEAK, 0 .. 1. Sings from 0.88 (low-pass), 0.89 (high-pass) */
    float thump;            /* 0 .. 1: share of the step that a cutoff jump leaves in the followers. 1 = the circuit, -32 mV for 2 octaves */
    float noise;            /* V rms at the input of each filter; 20e-6 = the circuit. A singing filter needs it to start */
    /* this unit */
    float tol_hp, tol_lp;   /* octaves, 0 = nominal: error of FC ADJ and scale at the working point, 0.14 rms at knob 2 and 8 */
    float amount_hp, amount_lp;     /* factor on all octaves, 1 = nominal, 0.04 rms */
    float temp;             /* kelvin over 27 C, -25 .. 40. Common to both: +10 K gives +33, +14, -62, -145, -205 cents at knob 1 3 5 7 9 */
} ms_ota_p;

/* ---- two lanes: { high-pass, low-pass } ------------------------------------------------------------------------------------- */
#if defined(__aarch64__) && defined(__ARM_NEON)
#include <arm_neon.h>
typedef float32x2_t ms_ota_f2;
static inline ms_ota_f2 ms_ota_max(ms_ota_f2 a, ms_ota_f2 b) { return vmax_f32(a, b); }
static inline ms_ota_f2 ms_ota_min(ms_ota_f2 a, ms_ota_f2 b) { return vmin_f32(a, b); }
static inline ms_ota_f2 ms_ota_abs(ms_ota_f2 a) { return vabs_f32(a); }
static inline ms_ota_f2 ms_ota_if_gt(ms_ota_f2 a, ms_ota_f2 b, ms_ota_f2 v) { return vreinterpret_f32_u32(vand_u32(vcgt_f32(a, b), vreinterpret_u32_f32(v))); }
static inline ms_ota_f2 ms_ota_lane0(ms_ota_f2 v) { return vreinterpret_f32_u64(vand_u64(vreinterpret_u64_f32(v), vdup_n_u64(0xffffffffu))); }
static inline ms_ota_f2 ms_ota_lane1(ms_ota_f2 v) { return vreinterpret_f32_u64(vand_u64(vreinterpret_u64_f32(v), vdup_n_u64(0xffffffff00000000u))); }
static inline float ms_ota_top(ms_ota_f2 v) { return vmaxv_f32(v); }
static inline float ms_ota_sum(ms_ota_f2 v) { return vaddv_f32(v); }
/* reads { a, b } pairs of floats, one per lane, at (int)u held in 0 .. last (a power of two less one) */
static inline void ms_ota_look(const float *tab, uint32_t last, ms_ota_f2 u, ms_ota_f2 *a, ms_ota_f2 *b) {
    uint32x2_t i = vmin_u32(vcvt_u32_f32(u), vdup_n_u32(last));
    float32x2_t e0 = vld1_f32(tab + 2 * (size_t)vget_lane_u32(i, 0)), e1 = vld1_f32(tab + 2 * (size_t)vget_lane_u32(i, 1));
    *a = vtrn1_f32(e0, e1); *b = vtrn2_f32(e0, e1);
}
#else
typedef float ms_ota_f2 __attribute__((vector_size(8)));           /* plain C with the vectors of gcc and clang: any machine */
typedef int32_t ms_ota_i2 __attribute__((vector_size(8)));
static inline ms_ota_f2 ms_ota_pick(ms_ota_i2 m, ms_ota_f2 a, ms_ota_f2 b) { return (ms_ota_f2)(((ms_ota_i2)a & m) | ((ms_ota_i2)b & ~m)); }
static inline ms_ota_f2 ms_ota_max(ms_ota_f2 a, ms_ota_f2 b) { return ms_ota_pick(a > b, a, b); }
static inline ms_ota_f2 ms_ota_min(ms_ota_f2 a, ms_ota_f2 b) { return ms_ota_pick(a < b, a, b); }
static inline ms_ota_f2 ms_ota_abs(ms_ota_f2 a) { return (ms_ota_f2)((ms_ota_i2)a & 0x7fffffff); }
static inline ms_ota_f2 ms_ota_if_gt(ms_ota_f2 a, ms_ota_f2 b, ms_ota_f2 v) { return (ms_ota_f2)((ms_ota_i2)v & (a > b)); }
static inline ms_ota_f2 ms_ota_lane0(ms_ota_f2 v) { const ms_ota_i2 m = { -1, 0 }; return (ms_ota_f2)((ms_ota_i2)v & m); }
static inline ms_ota_f2 ms_ota_lane1(ms_ota_f2 v) { const ms_ota_i2 m = { 0, -1 }; return (ms_ota_f2)((ms_ota_i2)v & m); }
static inline float ms_ota_top(ms_ota_f2 v) { return ms_max(v[0], v[1]); }
static inline float ms_ota_sum(ms_ota_f2 v) { return v[0] + v[1]; }
static inline void ms_ota_look(const float *tab, uint32_t last, ms_ota_f2 u, ms_ota_f2 *a, ms_ota_f2 *b) {
    const uint32_t i = (uint32_t)(int32_t)ms_clamp(u[0], 0.0f, (float)last) & last, j = (uint32_t)(int32_t)ms_clamp(u[1], 0.0f, (float)last) & last;
    const ms_ota_f2 p = { tab[2 * i], tab[2 * j] }, q = { tab[2 * i + 1], tab[2 * j + 1] };
    *a = p; *b = q;
}
#endif
/* a sum in the order it is written: -ffast-math would hang the late term under the early ones and make the loop slower */
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 12
#define MS_OTA_FIRST(x) __builtin_assoc_barrier(x)
#else
#define MS_OTA_FIRST(x) (x)
#endif
static inline ms_ota_f2 ms_ota_two(float hp, float lp) { ms_ota_f2 v = { hp, lp }; return v; }
static inline ms_ota_f2 ms_ota_both(float a) { return ms_ota_two(a, a); }

typedef struct {
    ms_ota_f2 q1, q2;               /* V, integrator capacitors less the rest drop of their follower (high-pass: q2 plus the input) */
    ms_ota_f2 n1, n2;               /* V, the same in the middle of the last step */
    ms_ota_f2 p11, p12, p21, p22, px1, px2; /* inverse of the last step; what its input did through it */
    ms_ota_f2 vc, vp, v0;           /* C11 and C7, now and one step ago; rest drop now in q1, q2 */
    ms_ota_f2 c1, c2, xl, xp;       /* what the last step was solved with; last input */
} ms_ota_core;

typedef struct {
    ms_ota_f2 pk, dpk;              /* share of node 14 / 18 that reaches the resonance amplifier, and its ramp */
    ms_ota_f2 kc, gg;               /* C11, C7: coefficient, and their pull on the sink limit */
    ms_ota_f2 yc1, yc2, a1, b1, a2, b2;     /* followers: lowest output, y = n (a + b n) */
} ms_ota_coef;

/* one pair's tanh, scaled to volts */
typedef struct { ms_ota_f2 lim, lim2, n0, n1, n2, d0, d1; } ms_ota_pair;
/* fixed numbers of a step. In the state, not static: one address instead of twenty */
typedef struct { ms_ota_pair p1, p2; ms_ota_f2 r1, r2, vs1, vs2, one, half, det, cell, mid, far, swing; } ms_ota_const;

typedef struct { float g, v[2], up2; } ms_ota_cell;     /* tan of the cutoff; rest drop, high-pass and low-pass; U that gives 4 times the Hz */

typedef struct {
    ms_ota_core z;
    ms_ota_coef k;
    ms_ota_const c;
    ms_ota_f2 g, v0;                /* at the last control sample */
    ms_ota_f2 off, amt;             /* octaves, factor: tolerances and temperature */
    ms_ota_f2 in, ser, out;         /* mix: share of node 13 and of node 14 in the input of each filter; weight of node 14 and 18 in the output */
    ms_ota_f2 din, dser, dout, in_to, ser_to, out_to;
    float hp[2];                    /* node 14 behind C11, last control sample */
    float gk, thump, nz;            /* temperature on the transconductance; noise per step of a 16-bit number */
    float peak[2], peak_to[2], dpeak[2];
    int peak_n, mix_n, cnt, fresh, mode, hard;      /* hard: samples left on the careful path */
    double r9;                      /* MS_OTA_R9; a test may change it between init and the first set */
    ms_rng_t rng;
    float vd[2 * MS_OTA_DN];        /* resonance amplifier with its diodes, straight pieces F(v) = A + D v: pairs { A, D } */
    ms_ota_cell cv[MS_OTA_UN + 2];
} ms_ota_t;

/* ---- knob side, libm allowed ------------------------------------------------------------------------------------------------ */

/* CUTOFF, travel 0 .. 1 of a 100k B pot between the rails, 270k into 2.2k: octaves. 27.5 Hz .. 22.5 kHz */
static inline float ms_ota_u_cut(float c) { c = ms_clamp(c, 0.0f, 1.0f); return 111.2f * (30.0f * c - 15.0f) / (270.0f + 100.0f * c * (1.0f - c)) + MS_OTA_TRIM; }
/* and back: the travel that gives U, held in 0 .. 1 */
static inline float ms_ota_cut_u(float u) {
    double r = (u - MS_OTA_TRIM) / 111.2, a = -100.0 * r, b = 100.0 * r - 30.0, c = 270.0 * r + 15.0;      /* a c^2 + b c + c0 = 0 */
    double x = fabs(a) < 1e-9 ? -c / b : 2.0 * c / (-b + sqrt(b * b - 4.0 * a * c));
    return x < 0.0 ? 0.0f : (x > 1.0 ? 1.0f : (float)x);
}
/* octaves for `v` volts at EG2/EXT or MG/T.EXT, share w (0 .. 1, or -1 .. 1 as a feature) of the 100k pot. The machine's pots are audio
 * taper: w = ms_pot_a(travel). Cheap enough for every sample when the factor is kept: ms_ota_u_volt(1, w) x v */
static inline float ms_ota_u_volt(float v, float w) { float a = fabsf(w); return 2.368f * v * w / (1.0f + 2.13f * a * (1.0f - a)); }

/* collector current of Q2 -> octaves at its base. R32 carries the base current: the top bends */
static inline double ms_ota_ic_u(double ic) { return log2(ic / MS_OTA_IREF) + (ic - MS_OTA_IREF) * (2200.0 / 350.0 + 1.0) / 0.017918; }
static inline double ms_ota_u_ic(double u) {
    double l = log(MS_OTA_IREF) + (u > 0 ? 0 : u * M_LN2);                              /* Newton on ln(ic), from below the root */
    for (int k = 0; k < 40; k++) { double ic = exp(l), f = ms_ota_ic_u(ic) - u, d = 1.0 / M_LN2 + ic * (2200.0 / 350.0 + 1.0) / 0.017918, s = f / d; l -= s; if (fabs(s) < 1e-13) break; }
    return exp(l);
}
static inline double ms_ota_ic_iabc(double ic) { return 0.5 * (ic * 1.740e-3 / pow(pow(ic, 8) + pow(1.740e-3, 8), 0.125) + 1.365e-6); }   /* Q2 saturates; R37 */
/* transconductance over C1, C2, C4, C5 (2.2 nF): sqrt(K1 K2) / (4 pi VT C), less the pair's own input current. The high-pass is 18 cents
 * higher for the same current: FC ADJ takes that away */
static inline double ms_ota_iabc_hz(double i) { return 29.8e6 * i / (1.0 + 16.5 * i); }
/* cutoff (pole of the quiet filter) in Hz for U octaves, and back. 20.4 Hz .. 25.6 kHz */
static inline float ms_ota_hz(float u) { return (float)ms_ota_iabc_hz(ms_ota_ic_iabc(ms_ota_u_ic(ms_clamp(u, MS_OTA_UMIN, MS_OTA_UMAX)))); }
static inline float ms_ota_u(float hz) {
    double i = hz / (29.8e6 - 16.5 * hz), ic = 2.0 * i - 1.365e-6, m = 1.740e-3;
    if (ic >= m * 0.999) return MS_OTA_UMAX;
    if (ic <= 7.8e-9) return MS_OTA_UMIN;
    return ms_clamp((float)ms_ota_ic_u(ic * m / pow(pow(m, 8) - pow(ic, 8), 0.125)), MS_OTA_UMIN, MS_OTA_UMAX);
}

/* follower n = y + A ln(1 - y / yc) as y = n (a + b n), exact at y = 0 and +-0.8 V (or 3/4 of a nearer limit): 0 to 6 dB
 * closer to the circuit than its slope and bend at zero */
static inline void ms_ota_bend(float yc, float A, float *a, float *b) {
    const float m = ms_min(0.8f, -0.75f * yc), up = m + A * ms_ln(1.0f - m / yc), dn = m - A * ms_ln(1.0f + m / yc);
    *b = (m / up - m / dn) / (up + dn); *a = m / up - *b * up;
}

/* silence, at once. The next tick starts without a thump and the next set without a glide */
static inline void ms_ota_clear(ms_ota_t *t) { memset(&t->z, 0, sizeof t->z); t->hp[0] = t->hp[1] = 0.0f; t->hard = 0; t->fresh = 1; }

/* PEAK, bend and sink limit of the followers, for the present cutoff */
static inline void ms_ota_slow(ms_ota_t *t, int jump) {
    float pk[2], kc[2], gg[2], yc1[2], yc2[2], a1[2], b1[2], a2[2], b2[2];
    const ms_ota_f2 all = t->z.q1 + t->z.q2 + t->z.vc + t->z.n1 + t->z.n2;
    if (MS_UNLIKELY(ms_bad(all[0] + all[1]))) ms_ota_clear(t);                              /* only after a bad number at the input */
    if (t->peak_n) { t->peak_n--; for (int i = 0; i < 2; i++) t->peak[i] = t->peak_n ? t->peak[i] + t->dpeak[i] : t->peak_to[i]; }
    for (int i = 0; i < 2; i++) {
        const float a = t->peak[i], up = (1.0f - a) * 10e3f, p = up * 2.2e3f / (up + 2.2e3f), Rc = 8.2e3f + p + a * 10e3f;       /* R10, R29; 2.2k from the top to the wiper */
        const float rl = i ? 3520.0f : 10213.0f, r2 = i ? 10e3f : (float)t->r9, r1 = i ? 10e3f : 4.7e3f;       /* R38 + R39; R19 + 213. R28, R9. R23, R4 */
        const float Gac = 1.0f / rl + 1.0f / Rc, G2 = 1.0f / r2 + 1.0f / 10220.0f + Gac;
        const float x = ms_exp(t->v0[i] * (-1.0f / MS_VT)), e1 = 15.0f / 200.0f / r1, e2 = 15.0f / 200.0f / r2;
        const float A1 = MS_VT * (1.0f + e1 * x), A2 = e1 == e2 ? A1 : MS_VT * (1.0f + e2 / (1.0f / x - e1 + e2));      /* one junction, or two when Iabc is small */
        pk[i] = a * 10e3f / Rc; kc[i] = Gac * (1.0f / (33e-6f * MS_FS2)); gg[i] = Gac / G2;                             /* C11, C7 */
        yc1[i] = i ? -5.072f : -7.813f /* R23, R4 */; yc2[i] = -15.0f / r2 / G2;
        ms_ota_bend(yc1[i], A1, a1 + i, b1 + i); ms_ota_bend(yc2[i], A2, a2 + i, b2 + i);
    }
    ms_ota_coef *k = &t->k;
#define MS_OTA_LD(x) ms_ota_two(x[0], x[1])
    if (jump) k->pk = MS_OTA_LD(pk);
    k->dpk = (MS_OTA_LD(pk) - k->pk) * (0.5f / MS_OTA_SLOW);
    k->kc = MS_OTA_LD(kc); k->gg = MS_OTA_LD(gg); k->yc1 = MS_OTA_LD(yc1); k->yc2 = MS_OTA_LD(yc2);
    k->a1 = MS_OTA_LD(a1); k->b1 = MS_OTA_LD(b1); k->a2 = MS_OTA_LD(a2); k->b2 = MS_OTA_LD(b2);
#undef MS_OTA_LD
    t->cnt = MS_OTA_SLOW;
}

static inline void ms_ota_default(ms_ota_p *p) {
    memset(p, 0, sizeof *p);
    p->thump = 1.0f; p->noise = 20e-6f; p->amount_hp = p->amount_lp = 1.0f;
}

static inline void ms_ota_set(ms_ota_t *t, const ms_ota_p *p) {
    const float to[2] = { ms_clamp(p->peak_hp, 0.0f, 1.0f), ms_clamp(p->peak_lp, 0.0f, 1.0f) };
    if (to[0] != t->peak_to[0] || to[1] != t->peak_to[1]) {
        for (int i = 0; i < 2; i++) { t->peak_to[i] = to[i]; t->dpeak[i] = (to[i] - t->peak[i]) * (1.0f / MS_OTA_PGLIDE); }
        t->peak_n = MS_OTA_PGLIDE;
    }
    const int m = p->ms10 ? MS_OTA_LP : p->mode;
    const ms_ota_f2 in = ms_ota_two(m == MS_OTA_LP ? 0.0f : 1.0f, m == MS_OTA_LP || m == MS_OTA_NOTCH ? 1.0f : 0.0f), ser = ms_ota_two(0.0f, m == MS_OTA_HPLP ? 1.0f : 0.0f);
    const ms_ota_f2 out = m == MS_OTA_HP ? ms_ota_two(1.0f, 0.0f) : (m == MS_OTA_NOTCH ? ms_ota_two(1.0f, -1.0f) : ms_ota_two(0.0f, 1.0f));
    if (m != t->mode) {
        t->mode = m; t->in_to = in; t->ser_to = ser; t->out_to = out; t->mix_n = MS_OTA_MGLIDE;
        t->din = (in - t->in) * (1.0f / MS_OTA_MGLIDE); t->dser = (ser - t->ser) * (1.0f / MS_OTA_MGLIDE); t->dout = (out - t->out) * (1.0f / MS_OTA_MGLIDE);
    }
    /* heat: volts per octave grow with T (all octaves shrink), and gm = I / 2VT falls */
    const float kt = 300.0f / (300.0f + ms_clamp(p->temp, -25.0f, 40.0f));
    t->gk = kt - 1.0f;
    t->amt = ms_ota_two(p->amount_hp, p->amount_lp) * kt; t->off = ms_ota_two(p->tol_hp, p->tol_lp);
    t->thump = ms_clamp(p->thump, 0.0f, 1.0f);
    t->nz = ms_max(p->noise, 1e-7f) * (1.7320508f / 32768.0f);        /* never quite zero: it keeps every state out of the denormals */
    if (t->fresh) {                                                     /* first set after init or clear: nothing to glide from */
        t->peak[0] = to[0]; t->peak[1] = to[1]; t->peak_n = 0;
        t->in = in; t->ser = ser; t->out = out; t->mix_n = 0;
        ms_ota_slow(t, 1);
    }
}

/* tanh(u / v) = u (945 v^4 + 105 v^2 u^2 + u^4) / v / (945 v^4 + 420 v^2 u^2 + 15 u^4), within 0.0013 when held at 3.6 v. Divided by 15 */
static inline ms_ota_pair ms_ota_pair_of(float h, float l) {       /* knees of the high-pass's and the low-pass's pair, in volts */
    const ms_ota_f2 v = ms_ota_two(h, l), v2 = v * v;
    const ms_ota_pair p = { 3.6f * v, 12.96f * v2, 63.0f * v2 * v, 7.0f * v, 1.0f / 15.0f / v, 63.0f * v2 * v2, 28.0f * v2 };
    return p;
}

static inline void ms_ota_init(ms_ota_t *t, const ms_ota_p *p) {
    memset(t, 0, sizeof *t);
    const float v1 = (float)(2.0 * 0.02585 / MS_OTA_K1), v2 = (float)(2.0 * 0.02585 / MS_OTA_K2);       /* V, a pair's knee seen from the 10k side: 2.453, 2.402 */
    ms_ota_const *c = &t->c;
    c->p1 = ms_ota_pair_of(v2, v1); c->p2 = ms_ota_pair_of(v2, v2); c->vs1 = ms_ota_two(v2, v1); c->vs2 = ms_ota_both(v2);
    c->r1 = ms_ota_two(1.0f, 0.98940f); c->r2 = ms_ota_two(1.0f, 1.01071f);         /* the low-pass's two poles are 37 cents apart: R22 also loads its first pair */
    c->one = ms_ota_both(1.0f); c->half = ms_ota_both(0.5f); c->det = ms_ota_both(0.25f); c->cell = ms_ota_both(160.0f); c->mid = ms_ota_both((float)(MS_OTA_DN / 2));
    c->swing = ms_ota_both(0.5f * (MS_OTA_QMAX + MS_OTA_QMIN)); c->far = ms_ota_both(MS_OTA_HALF / MS_OTA_AGAIN);
    t->r9 = MS_OTA_R9; t->rng.s = 0x4b4c4d33u;
    /* resonance amplifier (R11 or R30 10k, R12 + VR1 or R31 + VR2 3.3k) with three 1S1555 each way: d/10k + 2 Is sinh(d / 3nVT) = v/3.3k */
    double d1 = 0.0;
    for (int n = 0; n <= MS_OTA_DN / 2; n++) {
        const double v = n / 160.0, i = v / 3300.0, nv = 3 * 1.752 * 0.02585, Is = 2.52e-9;
        double d = fmin(nv * asinh(i / (2 * Is)), i * 1e4);
        for (int k = 0; k < 25; k++) d -= (d / 1e4 + 2 * Is * sinh(d / nv) - i) / (1 / 1e4 + 2 * Is * cosh(d / nv) / nv);
        if (n) {
            const double s = (d - d1) * 160.0, o = d1 - s * (n - 1) / 160.0; float *up = t->vd + MS_OTA_DN + 2 * (n - 1), *dn = t->vd + MS_OTA_DN - 2 * n;
            up[0] = (float)o; dn[0] = (float)-o; up[1] = dn[1] = (float)(1.0 + s);
        }
        d1 = d;
    }
    /* converter: U -> collector current of Q2 -> Iabc -> cutoff. The two last terms: bandwidth of the 4558, and the pull of the bilinear map on a singing filter */
    for (int n = 0; n <= MS_OTA_UN + 1; n++) {
        const double u = MS_OTA_UMIN + ms_min((float)n, (float)MS_OTA_UN) / 32.0, i = ms_ota_ic_iabc(ms_ota_u_ic(u)), fc = ms_ota_iabc_hz(i), f = fc * (1.0 - fc / 830e3 - 0.0081 * (fc / 1e4) * (fc / 1e4));
        t->cv[n].g = (float)tan(M_PI * fmin(f, 24e3) / 88200.0);
        t->cv[n].v[0] = (float)(0.02585 * log(i + 15.0 / 200.0 / 4.7e3)); t->cv[n].v[1] = (float)(0.02585 * log(i + 15.0 / 200.0 / 10e3));
        t->cv[n].up2 = ms_ota_u((float)(4.0 * fc));
    }
    t->v0 = ms_ota_two(t->cv[MS_OTA_UN / 2].v[0], t->cv[MS_OTA_UN / 2].v[1]);
    t->fresh = 1;
    ms_ota_set(t, p);
    t->fresh = 1;
}

/* ---- per sample -------------------------------------------------------------------------------------------------------------- */

/* cutoff of the high-pass that sits exactly two octaves above the low-pass: with both PEAK at 0 the notch is then a true null, at 1.41
 * times the low-pass. Add the player's detune in octaves to the result */
static inline float ms_ota_u_notch(const ms_ota_t *t, float u_lp) {
    const float p = (ms_clamp(u_lp, MS_OTA_UMIN, MS_OTA_UMAX) - MS_OTA_UMIN) * 32.0f; const int i = (int)p; const ms_ota_cell *c = t->cv + i;
    return c[0].up2 + (p - (float)i) * (c[1].up2 - c[0].up2);
}

/* emitter follower: bends, and cannot sink. s = slope */
static inline __attribute__((always_inline)) ms_ota_f2 ms_ota_follow(ms_ota_f2 n, ms_ota_f2 yc, ms_ota_f2 a, ms_ota_f2 b, ms_ota_f2 *s) {
    const ms_ota_f2 bn = b * n, ab = a + bn, y = n * ab;
    *s = ms_ota_if_gt(y, yc, ab + bn);
    return ms_ota_max(y, yc);
}

/* tanh of a pair as a fraction N / D, not divided */
static inline __attribute__((always_inline)) void ms_ota_tanh(ms_ota_f2 u, const ms_ota_pair *k, ms_ota_f2 *N, ms_ota_f2 *D) {
    const ms_ota_f2 u2 = ms_ota_min(u * u, k->lim2), u4 = u2 * u2, uc = ms_ota_max(ms_ota_min(u, k->lim), -k->lim);
    *N = uc * (k->n0 + k->n1 * u2 + k->n2 * u4); *D = MS_OTA_FIRST(k->d0 + k->d1 * u2) + u4;
}

/* One Newton step on the middle of a sample, from the point n1, n2. The high-pass takes its input in the foot of C2, so its q2, n2 and c2
 * include it; the low-pass takes it in its first pair.
 *   q1' = -g T(y1 + x)     y1 = follow(q1 + F(y2 - vc))        F = resonance amplifier
 *   q2' = +g T(y1 - y2)    y2 = follow(q2)
 * With T = N / D its slope is (D^2 - N^2) / D^2. Each equation is multiplied by its own D^2: one division is left in the whole step. */
typedef struct { ms_ota_f2 n1, n2, q1, q2, p11, p12, p21, p22, px1, px2, far; } ms_ota_sol;      /* far: the longer of the two moves, MS_OTA_HALF = MS_OTA_AGAIN volts */
static inline __attribute__((always_inline)) ms_ota_sol ms_ota_newton(const ms_ota_coef *k, const ms_ota_const *c, const float *vd, ms_ota_f2 pk, ms_ota_f2 g, ms_ota_f2 dx, ms_ota_f2 xl, ms_ota_f2 vc, ms_ota_f2 yc2, ms_ota_f2 c1, ms_ota_f2 c2, ms_ota_f2 n1, ms_ota_f2 n2) {
    ms_ota_f2 b1, b2, A, D, N1, D1, N2, D2;
    /* the cell of the table is found without the bend of the follower: at most one cell off, on a line that goes on */
    ms_ota_look(vd, MS_OTA_DN - 1, c->mid + (ms_ota_max(k->a2 * n2, yc2) - vc) * (pk * c->cell), &A, &D);
    const ms_ota_f2 y2 = ms_ota_follow(n2, yc2, k->a2, k->b2, &b2), h = pk * D;
    const ms_ota_f2 y1 = ms_ota_follow(MS_OTA_FIRST(n1 + D * (pk * (y2 - vc))) + A, k->yc1, k->a1, k->b1, &b1);
    ms_ota_tanh(y1 + xl, &c->p1, &N1, &D1); ms_ota_tanh(y1 - y2, &c->p2, &N2, &D2);
    const ms_ota_f2 g1 = g * c->r1, g2 = g * c->r2, d1 = D1 * D1, d2 = D2 * D2, S1 = MS_OTA_FIRST(D1 - N1) * MS_OTA_FIRST(D1 + N1), S2 = MS_OTA_FIRST(D2 - N2) * MS_OTA_FIRST(D2 + N2);
    const ms_ota_f2 r1 = (c1 - n1) * d1 - (g1 * c->vs1 * D1) * N1, r2 = (c2 - n2) * d2 + (g2 * c->vs2 * D2) * N2;
    /* 2 x 2 system. a, E: slope of each stage; 1 - Hc: loop of the resonance. In plain slopes the determinant is (1 + a)(1 + E) - E (1 - Hc).
     * Only near 0 above 12 kHz, with the first pair saturated and the second not; its floor shortens the step, the residual stays exact */
    const ms_ota_f2 a = MS_OTA_FIRST(g1 * b1) * S1, e = MS_OTA_FIRST(g2 * b1) * S2, E = MS_OTA_FIRST(g2 * b2) * S2, Hc = c->one - b1 * h;
    const ms_ota_f2 dd = d1 * d2, j11 = d1 + a, j12 = a * (h * b2), j22 = d2 + E * Hc, jd = j11 * d2;
    const ms_ota_f2 inv = c->one / ms_ota_max(MS_OTA_FIRST(MS_OTA_FIRST(dd + a * d2) + E * MS_OTA_FIRST(a + d1 * Hc)), c->det * dd);
    const ms_ota_f2 u1 = MS_OTA_FIRST(r1 * j22 - j12 * r2), u2 = MS_OTA_FIRST(j11 * r2 + e * r1), gs = g1 * S1;
    const ms_ota_sol r = { n1 + u1 * inv, n2 + u2 * inv,
        MS_OTA_FIRST(n1 + n1 - c1) + MS_OTA_FIRST(u1 + u1) * inv, MS_OTA_FIRST(n2 + n2 - c2 + dx) + MS_OTA_FIRST(u2 + u2) * inv,         /* end of the step: twice the middle, less the start */
        MS_OTA_FIRST(j22 * d1) * inv, MS_OTA_FIRST(j12 * d2) * inv, MS_OTA_FIRST(e * d1) * inv, jd * inv, MS_OTA_FIRST(j22 * gs) * inv, MS_OTA_FIRST(e * gs) * inv,
        ms_ota_max(ms_ota_abs(u1), ms_ota_abs(u2)) * (inv * c->far) };
    return r;
}

/* One step of 11.3 us. x: volts into each filter; g: tan of each cutoff; dv: change of the rest drop. Returns node 14 and node 18.
 * *far over MS_OTA_HALF = the step was long, or a pair ran out of swing. With `care` a long step gets a second Newton step and the swing is
 * held; without, the result must then be thrown away */
static inline __attribute__((always_inline)) ms_ota_f2 ms_ota_step(ms_ota_core *z, const ms_ota_coef *k, const ms_ota_const *c, const float *vd, ms_ota_f2 pk, ms_ota_f2 x, ms_ota_f2 g, ms_ota_f2 dv, const int care, ms_ota_f2 *far) {
    const ms_ota_f2 dx = ms_ota_lane0(c->half * (x - z->xp)), xl = ms_ota_lane1(c->half * (x + z->xp)), q1 = z->q1, q2 = z->q2, vc = z->vc;
    const ms_ota_f2 yc2 = k->yc2 + k->gg * z->vp;                                           /* the charge of C7 moves the sink limit; a step late is as good */
    /* what has moved since the last step, through the inverse of the last step: the predicted middle of this one */
    const ms_ota_f2 e1 = q1 - MS_OTA_FIRST(z->c1 + dv), e2 = q2 - MS_OTA_FIRST(z->c2 + dv - dx), ex = xl - z->xl;
    const ms_ota_f2 n1 = MS_OTA_FIRST(MS_OTA_FIRST(z->n1 - z->px1 * ex) + z->p11 * e1) - z->p12 * e2, n2 = MS_OTA_FIRST(MS_OTA_FIRST(z->n2 - z->px2 * ex) + z->p21 * e1) + z->p22 * e2;
    const ms_ota_f2 c1 = q1 - dv, c2 = q2 + (dx - dv);
    ms_ota_sol r = ms_ota_newton(k, c, vd, pk, g, dx, xl, vc, yc2, c1, c2, n1, n2);
    *far = ms_ota_max(*far, ms_ota_max(r.far, ms_ota_max(ms_ota_abs(r.q1 - c->swing), ms_ota_abs(r.q2 - c->swing))));
    if (care) {
        if (ms_ota_top(r.far) > MS_OTA_HALF) r = ms_ota_newton(k, c, vd, pk, g, dx, xl, vc, yc2, c1, c2, r.n1, r.n2);
        const ms_ota_f2 hi = ms_ota_both(MS_OTA_QMAX), lo = ms_ota_both(MS_OTA_QMIN);
        r.q1 = ms_ota_max(ms_ota_min(r.q1, hi), lo); r.q2 = ms_ota_max(ms_ota_min(r.q2, hi), lo);
    }
    ms_ota_f2 s;
    const ms_ota_f2 y = ms_ota_follow(r.q2, yc2, k->a2, k->b2, &s);
    z->xp = x; z->xl = xl; z->c1 = c1; z->c2 = c2; z->n1 = r.n1; z->n2 = r.n2; z->q1 = r.q1; z->q2 = r.q2;
    z->p11 = r.p11; z->p12 = r.p12; z->p21 = r.p21; z->p22 = r.p22; z->px1 = r.px1; z->px2 = r.px2;
    z->vp = vc; z->vc = vc + k->kc * (y - vc);
    return y;
}

/* the two steps of a 44.1 kHz sample. Returns 0, and has changed nothing, when they need care and did not get it */
typedef struct { ms_ota_f2 xa, xb, ga, gb, sa, sb, v0; } ms_ota_job;
static inline __attribute__((always_inline)) int ms_ota_run(ms_ota_t *t, const ms_ota_job *j, float y[2], const int care) {
    ms_ota_core z = t->z;
    ms_ota_f2 far = ms_ota_both(0.0f);
    const ms_ota_f2 pa = t->k.pk + t->k.dpk, pb = pa + t->k.dpk, out = t->out;
    const ms_ota_f2 ya = ms_ota_step(&z, &t->k, &t->c, t->vd, pa, j->xa, j->ga, j->sa, care, &far);
    const float ha = ya[0] - z.vc[0];
    __asm__ volatile("" ::: "memory");          /* read the constants again: cheaper than keeping them on the stack */
    const ms_ota_f2 yb = ms_ota_step(&z, &t->k, &t->c, t->vd, pb, j->xb, j->gb, j->sb, care, &far);
    const int hard = ms_ota_top(far) > MS_OTA_HALF;
    if (care) t->hard = hard ? MS_OTA_HARD : t->hard - 1;
    else if (MS_UNLIKELY(hard)) return 0;
    z.v0 = j->v0;
    t->z = z; t->k.pk = pb; t->hp[0] = ha; t->hp[1] = yb[0] - z.vc[0];
    y[0] = ms_ota_sum(ya * out); y[1] = ms_ota_sum(yb * out);
    return 1;
}
/* not inlined, or its needs would crowd the registers of the usual path */
static __attribute__((noinline, unused)) void ms_ota_careful(ms_ota_t *t, const ms_ota_job *j, float y[2]) { ms_ota_run(t, j, y, 1); }

/* One 44.1 kHz sample. x: node 13 in volts, two 88.2 kHz samples. u_hp, u_lp: cutoffs in octaves. y: two samples of the mode's output:
 * node 18 (inverted), node 14, or node 14 minus node 18 */
static inline void ms_ota_tick(ms_ota_t *t, const float x[2], float u_hp, float u_lp, float y[2]) {
    if (MS_UNLIKELY(--t->cnt <= 0)) ms_ota_slow(t, 0);
    /* cutoff: table, straight line between its cells */
    const ms_ota_f2 u = ms_ota_two(u_hp, u_lp) * t->amt + t->off;
    const ms_ota_f2 p = (ms_ota_max(ms_ota_min(u, ms_ota_both(MS_OTA_UMAX)), ms_ota_both(MS_OTA_UMIN)) - MS_OTA_UMIN) * 32.0f;
    const int n0 = (int)p[0], n1 = (int)p[1];
    const ms_ota_f2 f = p - ms_ota_two((float)n0, (float)n1);
    const ms_ota_cell *ch = t->cv + n0, *cl = t->cv + n1;
    const ms_ota_f2 ga = ms_ota_two(ch[0].g, cl[0].g), va = ms_ota_two(ch[0].v[0], cl[0].v[1]);
    const ms_ota_f2 gq = ga + f * (ms_ota_two(ch[1].g, cl[1].g) - ga), v1 = va + f * (ms_ota_two(ch[1].v[0], cl[1].v[1]) - va);
    const ms_ota_f2 g1 = gq + t->gk * gq * (1.0f + 0.57f * gq * gq);                            /* heat */
    if (MS_UNLIKELY(t->fresh)) { t->g = g1; t->v0 = t->z.v0 = v1; ms_ota_slow(t, 1); t->fresh = 0; }
    if (MS_UNLIKELY(t->mix_n)) { t->in += t->din; t->ser += t->dser; t->out += t->dout; if (--t->mix_n == 0) { t->in = t->in_to; t->ser = t->ser_to; t->out = t->out_to; } }
    /* two steps, each with the cutoff of its own middle: a quarter and three quarters of the way between two control samples */
    const uint32_t r = ms_rand(&t->rng);
    const ms_ota_f2 dg = 0.25f * (g1 - t->g), dv = 0.25f * (v1 - t->v0), gm = t->g + dg, vm = t->v0 + dv, th = ms_ota_both(t->thump);
    const ms_ota_job j = { t->in * x[0] + t->ser * t->hp[0] + (float)(int16_t)r * t->nz, t->in * x[1] + t->ser * t->hp[1] + (float)((int32_t)r >> 16) * t->nz,
        gm, gm + 2.0f * dg, (vm - t->z.v0) * th, 2.0f * dv * th, vm + 2.0f * dv };
    t->g = g1; t->v0 = v1;
    if (MS_LIKELY(!t->hard) && MS_LIKELY(ms_ota_run(t, &j, y, 0))) return;
    const ms_ota_job jc = j;
    ms_ota_careful(t, &jc, y);
}

#endif
