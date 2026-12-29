/* ms_k35.h - the KORG35 filters: high-pass and low-pass of the first MS-20 (KLM-127), filter of the MS-10 (KLM-126).
 * Author: Filliformes. License: MIT. Recipe, part values and evidence: docs/circuits/filter_k35.md. High-pass / low-pass | MS-10 parts:
 *
 *   VR20 R91 VR7 R76, VR17 R78, VR18 R79, IC12a R93 R98 R96 / VR21 R129 VR8 R128, VR24 R130, VR23 R131, IC12b R94 R97 R95
 *     | R91 R90 R53 R54 and their pots, IC5 R52 R51 R49     knobs and jacks to pin 1                 ms_k35_pin
 *   inside IC9 / IC10 | IC16: 47k 680 470k Q1, with R105 R103 / R115 R112 | R55 R58
 *                                                           pin 1 to the current of the channel      ms_k35_q, ms_k35_init, ms_k35_control
 *   Q2 Q3 of the chip                                       the two variable "resistors"             ms_k35_step
 *   C15 C26 / C28 C29 | C13 C12                             the two capacitors of the filter         ms_k35_step, ms_k35_tick
 *   JFET, PNP, 10k, 820 of the chip; IC8b / IC11a | IC7 with R99 R101 / R117 R116 | R64 R63; D9 D10 / D20 D21 | D10 D11
 *                                                           follower, amplifier, limiter             ms_k35_init, ms_k35_amp
 *   C16 C14 / C31 C32 | C16 C19                             coupling capacitors, both in the loop    ms_k35_tick (c16, e)
 *   VR19 R92 / VR22 R127 | VR13 R62                         PEAK                                     ms_k35_kap, ms_k35_set
 *   R106 R107 C27 / R113 R111 C30 | R61 R60 C15             feedback divider and its lead            ms_k35_set, ms_k35_tick (lz)
 *   R100 R104 / R108 R109 | R57 R59                         input dividers                           ms_k35_set
 *   base junctions of Q2 Q3                                 thump                                    ms_k35_control
 *
 * Order. Once: ms_k35_init, ms_k35_set, ms_k35_control with the voltages at rest, ms_k35_reset. When a parameter changed, at most once per
 * block: ms_k35_set. Per 44.1 kHz sample: ms_k35_control, then ms_k35_tick twice.
 *
 * Both filters run together, one in each lane of a vector: lane 0 the high-pass, lane 1 the low-pass (or the MS-10). What costs time here is
 * the chain of operations that wait for each other, not their number, so two filters cost what one does. The low-pass hears the high-pass one
 * 88.2 kHz sample late, 11 us, outside of every loop. A filter that a mode does not use stays in its lane at rest: no signal, PEAK 0, its cutoff
 * still followed. It takes no time of its own and comes back from rest, not from where it was left.
 *
 * Voltages are in units of VT, the amplifier in units of its table. The capacitors are trapezoidal; their two voltages are solved together by
 * Newton, starting from a straight line through the last two samples. One pass, and a second one when the first moved by more than 0.8 mV.
 * About the shape of the code: everything that does not depend on y4, the last exponential to arrive, is worked out before it. */
#ifndef MS_K35_H
#define MS_K35_H

#include "ms_common.h"
#if defined(__aarch64__)
#include <arm_neon.h>
#endif

enum { MS_K35_SERIES = 0,           /* the MS-20: high-pass into low-pass, node 18 */
       MS_K35_LP,                   /* node 13 through the MS-10's 12k and 47 into the low-pass: one stage of diodes less, 2.2 dB more */
       MS_K35_HP,                   /* node 14 straight to the VCA */
       MS_K35_NOTCH,                /* side by side on node 13, 20k and 47 each; nodes 14 and 18 added */
       MS_K35_MS10,                 /* the MS-10. The input is then the voltage at pin 3 of the chip, R57 and R59 already passed */
       MS_K35_MODES };
enum { MS_K35_KIND_HP = 0, MS_K35_KIND_LP, MS_K35_KIND_MS10 };          /* for the helpers */

typedef struct {
    int   mode;           /* MS_K35_SERIES ... Modes cross-fade in 20 ms. To and from the MS-10 the input fades in, because its unit changes */
    float peak_h;         /* PEAK of the high-pass (VR19), travel 0..1. Sings from 0.724 */
    float peak_l;         /* PEAK of the low-pass (VR22) or of the MS-10 (VR13), travel 0..1 */
    float thump;          /* 0..1: what a cutoff sweep makes heard by itself. 1 = the machine, 27 mV for 7 octaves in 1 ms */
    float hiss;           /* 0..1: 1 = the machine, 175 uV rms from the low-pass, 500 at PEAK 6, more with the high-pass in front. 0 = none, and no time spent */
    /* this unit, neutral values in brackets */
    float tol_cut_h, tol_cut_l;       /* [0] octaves, everywhere: what the trims VR7 and VR8 left, +-0.05 */
    float tol_slope_h, tol_slope_l;   /* [1] octaves per volt around knob 5, 0.91..1.09: +-0.1 octave at knobs 4 and 6, +-0.5 at 0 and 10 */
    float tol_peak_h, tol_peak_l;     /* [1] loop gain (R99 R101 VR19, C26 against C15), 0.905..1.09: PEAK sings from 8.6..5.7 */
    float temp;                       /* [27] C, both filters: +31 cents per degree at knob 5, +54 at knob 0, +5 at knob 10, and less resonance */
} ms_k35_p;

/* ------------------------------------------------------------------------------------------------ two lanes
 * GCC and Clang vectors, on any processor. What they lack is NEON on AArch64 and plain C elsewhere, with the same results. */
typedef float   ms_k35_v  __attribute__((vector_size(8)));
typedef int32_t ms_k35_vi __attribute__((vector_size(8)));
#define MS_K35_V(h, l) ((ms_k35_v){ (h), (l) })

#if defined(__aarch64__)
static inline ms_k35_v  ms_k35_min(ms_k35_v a, ms_k35_v b) { return (ms_k35_v)vminnm_f32((float32x2_t)a, (float32x2_t)b); }
static inline ms_k35_v  ms_k35_max(ms_k35_v a, ms_k35_v b) { return (ms_k35_v)vmaxnm_f32((float32x2_t)a, (float32x2_t)b); }
static inline ms_k35_v  ms_k35_abs(ms_k35_v a) { return (ms_k35_v)vabs_f32((float32x2_t)a); }
static inline ms_k35_v  ms_k35_rint(ms_k35_v a) { return (ms_k35_v)vrndn_f32((float32x2_t)a); }
static inline ms_k35_v  ms_k35_flt(ms_k35_vi a) { return (ms_k35_v)vcvt_f32_s32((int32x2_t)a); }
static inline ms_k35_vi ms_k35_int(ms_k35_v a) { return (ms_k35_vi)vcvt_s32_f32((float32x2_t)a); }
static inline float     ms_k35_top(ms_k35_v a) { return vmaxv_f32((float32x2_t)a); }
static inline float     ms_k35_sum(ms_k35_v a) { return vaddv_f32((float32x2_t)a); }
/* a + b c and a - b c, never taken apart by the compiler: the order of the sums is what makes the chain short */
static inline ms_k35_v  ms_k35_mla(ms_k35_v a, ms_k35_v b, ms_k35_v c) { return (ms_k35_v)vfma_f32((float32x2_t)a, (float32x2_t)b, (float32x2_t)c); }
static inline ms_k35_v  ms_k35_mls(ms_k35_v a, ms_k35_v b, ms_k35_v c) { return (ms_k35_v)vfms_f32((float32x2_t)a, (float32x2_t)b, (float32x2_t)c); }
#else
static inline ms_k35_v  ms_k35_min(ms_k35_v a, ms_k35_v b) { return MS_K35_V(ms_min(a[0], b[0]), ms_min(a[1], b[1])); }
static inline ms_k35_v  ms_k35_max(ms_k35_v a, ms_k35_v b) { return MS_K35_V(ms_max(a[0], b[0]), ms_max(a[1], b[1])); }
static inline ms_k35_v  ms_k35_abs(ms_k35_v a) { return (ms_k35_v)((ms_k35_vi)a & (ms_k35_vi){ 0x7fffffff, 0x7fffffff }); }
static inline ms_k35_vi ms_k35_int(ms_k35_v a) { return (ms_k35_vi){ (int32_t)a[0], (int32_t)a[1] }; }
static inline ms_k35_v  ms_k35_flt(ms_k35_vi a) { return MS_K35_V((float)a[0], (float)a[1]); }
static inline ms_k35_v  ms_k35_rint(ms_k35_v a) {
    ms_k35_vi half = ((ms_k35_vi)a & (ms_k35_vi){ INT32_MIN, INT32_MIN }) | (ms_k35_vi){ 0x3f000000, 0x3f000000 };
    return ms_k35_flt(ms_k35_int(a + (ms_k35_v)half));
}
static inline float     ms_k35_top(ms_k35_v a) { return ms_max(a[0], a[1]); }
static inline float     ms_k35_sum(ms_k35_v a) { return a[0] + a[1]; }
static inline ms_k35_v  ms_k35_mla(ms_k35_v a, ms_k35_v b, ms_k35_v c) { return a + b * c; }
static inline ms_k35_v  ms_k35_mls(ms_k35_v a, ms_k35_v b, ms_k35_v c) { return a - b * c; }
#endif
static inline ms_k35_v ms_k35_lim(ms_k35_v a, float l) { return ms_k35_min(ms_k35_max(a, MS_K35_V(-l, -l)), MS_K35_V(l, l)); }

/* 2^x, relative error 3e-6, for |x| < 120; 2^0 is 1 exactly. c: the four coefficients, from ms_k35_t.c (the tick loads them faster than literals) */
static const double ms_k35_ec[4] = { 0.693124193, 0.240240986, 0.0559064259, 0.00958285324 };
static inline ms_k35_v ms_k35_exp2(ms_k35_v x, const ms_k35_v *c) {
    ms_k35_v n = ms_k35_rint(x), f = x - n, f2 = f * f, one = { 1.0f, 1.0f };
    ms_k35_v p = ms_k35_mla(ms_k35_mla(one, f, c[0]), f2, ms_k35_mla(ms_k35_mla(c[1], f, c[2]), f2, c[3]));
    return (ms_k35_v)((ms_k35_vi)p + (ms_k35_int(n) << 23));
}

/* ------------------------------------------------------------------------------------------------ the parts */
#define MS_K35_BF     206.7                                             /* 2SC1623 */
#define MS_K35_BR     4.21                                              /* its reverse gain: the first uncertainty of the recipe */
#define MS_K35_I0     31.006e-6                                         /* A: (15 V - 0.43 V) / 470k */
#define MS_K35_C5     1e-9                                              /* F: C15 / C28 | C13, node 5 */
#define MS_K35_C4     3.3e-9                                            /* F: C26 / C29 | C12, node 4 */
#define MS_K35_GB     1.0806                                            /* follower: 1 + 820 / 10k, less 0.1 % */
#define MS_K35_GAM    106.8569                                          /* pi x 3 MHz (4558) / 88.2 kHz */
#define MS_K35_IS     2.52e-9                                           /* A, 1S1555 taken as a 1N4148 */
#define MS_K35_ND     1.752
#define MS_K35_RF     270e3                                             /* R99 / R117 | R64 */
#define MS_K35_RG     4.7e3                                             /* R101 / R116 | R63 */
#define MS_K35_BQ     (1.0 + 1.0 / MS_K35_BF)
#define MS_K35_CS     (2.0 + 1.0 / MS_K35_BF + 1.0 / MS_K35_BR)
#define MS_K35_CR     (MS_K35_C5 / MS_K35_C4)
#define MS_K35_EPS    0.1234                                            /* R107 // R106, 212 ohm, in series with C26: x 3.3 nF x 2 x 88.2 kHz */
#define MS_K35_E1     (1.0 + MS_K35_EPS)
#define MS_K35_R4     (1.0 + MS_K35_BR / MS_K35_BF)
#define MS_K35_R5     (MS_K35_BR / MS_K35_BF)
#define MS_K35_J5     0.010f                                            /* base charge into node 5 and node 4: 10 pF on 1 nF, 14 pF on 3.3 nF */
#define MS_K35_J4     0.00424f
#define MS_K35_Y4     (1.0 / (MS_K35_CS - 1.0 / MS_K35_BQ))             /* e^(-V/VT) of nodes 4 and 5 at rest */
#define MS_K35_Y5     (MS_K35_Y4 / MS_K35_BQ)
#define MS_K35_B0     0.220887f                                         /* the same as voltages: 5.7 and 5.8 mV */
#define MS_K35_A0     0.225713f
#define MS_K35_RX     880.03                                            /* ohm at node X: 47k // (680 + 220 // 15k) */
#define MS_K35_TRIM_H 0.3441f                                           /* VR7, VR8 | trim: 500 Hz singing at knob 5, PEAK 10 (manual, page 10) */
#define MS_K35_TRIM_L 0.3453f
#define MS_K35_TRIM10 0.3513f
#define MS_K35_VPO    0.957f                                            /* V at pin 1 for an octave, true up to 1 kHz */
#define MS_K35_V5     (-0.822f)                                         /* V at pin 1 with the knob at 5 */

#define MS_K35_LOG2E  1.44269504088896341
#define MS_K35_FMAX   60e3                                              /* Hz, end of the cutoff */
#define MS_K35_AN     1024                                              /* cells of the amplifier table. The tick counts on 10 bits */
#define MS_K35_AR     447.5                                             /* half its range, in VT */
#define MS_K35_CN     256                                               /* cells of the cutoff table, over -13.5..13.5 V */
#define MS_K35_GLIDE  0.007f                                            /* s: time constant of the knobs, 95 % of the way in 20 ms */
#define MS_K35_GLIDE_N 4939                                             /* 16 of them, then the glide stops */
#define MS_K35_AGAIN  0.03f                                             /* VT: a move that asks for a second pass */

/* gliding values: share of node 14 / 18 that comes back, the filter of C27 (3), C14, C14 with C16, input weights (node 5, pin 3, node 14 to pin 3),
 * output weights, volts of a capacitor to the table, the same / log2 e */
enum { MS_K35_KAP, MS_K35_FB0, MS_K35_FB1, MS_K35_FA1, MS_K35_K14, MS_K35_KP, MS_K35_X5, MS_K35_X3, MS_K35_S3, MS_K35_OUT, MS_K35_K1, MS_K35_KS, MS_K35_GN };
/* constants of the tick: the exponential (4), log2 e x E1, log2 e x EPS, R4, R5, -log2 e, C16 (2) */
enum { MS_K35_C_LE1 = 4, MS_K35_C_LEPS, MS_K35_C_R4, MS_K35_C_R5, MS_K35_C_L, MS_K35_C_C16, MS_K35_C_E16, MS_K35_CNUM };

typedef struct {
    ms_k35_v a, ap, b, bp;            /* voltages on C15 and C26: last solution, and where the next search starts */
    ms_k35_v s5, s4;                  /* their trapezoidal memories */
    ms_k35_v c16, q16;                /* C16, and its current, applied one sample later (0.004 dB) */
    ms_k35_v e;                       /* C16 minus C14 */
    ms_k35_v lz;                      /* C27 */
    ms_k35_v o;                       /* node 14 and node 18 */
    ms_k35_v g, gb, ge, gc, gs, b2, qy, vth, kc, ks, kl;                /* from pin 1 and PEAK, per 44.1 kHz sample */
    ms_k35_v c[MS_K35_CNUM], k[MS_K35_GN];
    ms_k35_v h;                       /* the 4558 as an integrator. The last value of a tick and the first one the next tick waits for: it stands
                                       * here, beside values that are not read, so that the compiler does not load it in a pair with another */
    ms_k35_v n5, n4a, n4b, no;        /* hiss */
    uint32_t rng[4];
    int   noisy, moving, fresh, m10;
    float cg[4], j5, j4, volt, vmax;  /* BQ, E1, C15/C26, CS C15/C26; thump; o in volts; highest input */
    ms_k35_v pa, po, pb, vk, cap;     /* pin 1 to the table: slope and offset; base node; scale of the DC of pin 3 and of the cap on the feedback */
    ms_k35_v kt[MS_K35_GN];           /* where the gliding values go */
    float gk;
    ms_k35_p p;
    float amp[MS_K35_AN][2];          /* op-amp and diodes, cell by cell: P = [0] + [1] x r */
    float cvt[2][MS_K35_CN + 2][5];   /* MS-20, MS-10: g, log2 Q, base node, DC of pin 3, cap on the feedback */
} ms_k35_t;

/* ------------------------------------------------------------------------------------------------ pin 1 and the cutoff (libm) */
static inline double ms_k35_wf(void) { return sqrt(MS_K35_Y4 * MS_K35_Y5 * (MS_K35_BQ * MS_K35_CS - 1.0) / (MS_K35_C5 * MS_K35_C4)) / (2.0 * M_PI * MS_VT); }   /* Hz per ampere */
static inline double ms_k35_base(void) { return 1.0 / MS_K35_BR + (1.0 / MS_K35_BF + 1.0 / MS_K35_BR) * MS_K35_Y4 + MS_K35_Y5 / MS_K35_BF; }
static inline double ms_k35_ix(int m10) { return (m10 ? -12.795 : -12.909) * (220.0 / 15220.0) / 896.82; }          /* A: R105 R103, from the chip's -12.9 V */
/* Volts at pin 1 to the share q that Q1 takes of the 31 uA. The channel gets Z = I0 / (q + base), and the cutoff is wf x Z */
static inline double ms_k35_q(double v1, int m10) {
    const double B = ms_k35_base(), R = MS_K35_RX * MS_K35_I0, vx = (v1 / 47e3 + ms_k35_ix(m10)) * MS_K35_RX, c = log(1.0 / MS_K35_BR + 1.0 / (MS_K35_BF + 1.0));
    double w = c - (vx + 0.5 * R) / MS_VT;
    for (int n = 0; n < 12; n++) {
        double q = exp(w), d = (MS_VT * (w - c) + vx + R * q / (q + B)) / (MS_VT + R * B * q / ((q + B) * (q + B)));
        w -= d; if (fabs(d) < 1e-9) break;
    }
    return exp(w);
}
/* Cutoff of the quiet filter in Hz from the volts at pin 1. Singing at PEAK 10 it is 47 cents lower. kind: MS_K35_KIND_... */
static inline float ms_k35_hz(int kind, float v1) { return (float)(ms_k35_wf() * MS_K35_I0 / (ms_k35_q(v1, kind == MS_K35_KIND_MS10) + ms_k35_base())); }
/* and back, 1 Hz to 60 kHz */
static inline float ms_k35_volts(int kind, float hz) {
    double Z = (hz < 1.0f ? 1.0 : (hz > MS_K35_FMAX ? MS_K35_FMAX : hz)) / ms_k35_wf(), B = ms_k35_base(), q = MS_K35_I0 / Z - B;
    double vx = -MS_VT * log(q / (1.0 / MS_K35_BR + 1.0 / (MS_K35_BF + 1.0))) - MS_K35_RX * (MS_K35_I0 - B * Z);
    return (float)((vx / MS_K35_RX - ms_k35_ix(kind == MS_K35_KIND_MS10)) * 47e3);
}

/* The control amplifier. Once per block; then per sample: volts at pin 1 = k0 + ke x (volts at EG2/EXT) + km x (volts at MG/T.EXT).
 * cut: CUTOFF, travel 0..1. we, wm: share of the track under the wiper of EG2/EXT and MG/T.EXT, which is ms_pot_a(travel). The pots load the
 * summing point, as on the machine: turning up an unused one moves the cutoff, -17 cents at knob 5. The machine has no negative amounts: turn
 * the voltage round. Wheel and key tracking are not on the machine: add volts to k0, MS_K35_VPO per octave. */
typedef struct { float k0, ke, km; } ms_k35_pin_t;
static inline ms_k35_pin_t ms_k35_pin(int kind, float cut, float we, float wm) {
    const int m10 = kind == MS_K35_KIND_MS10; const float tr = m10 ? MS_K35_TRIM10 : (kind == MS_K35_KIND_LP ? MS_K35_TRIM_L : MS_K35_TRIM_H);
    cut = ms_clamp(cut, 0.0f, 1.0f); we = ms_clamp(we, 0.0f, 1.0f); wm = ms_clamp(wm, 0.0f, 1.0f);
    float te = (1.0f - we) * 1e5f + 1e3f, be = we * 1e5f, ge = 1.0f / (1e5f + te * be / (te + be));     /* VR17 R78 / VR24 R130 | R53 */
    float tm = (1.0f - wm) * 1e5f + 1e3f, bm = wm * 1e5f, gm = 1.0f / (1e5f + tm * bm / (tm + bm));     /* VR18 R79 / VR23 R131 | R54 */
    float gc = 1.0f / (470e3f + 1e5f * cut * (1.0f - cut)), gt = 1.0f / (1e6f + 1e5f * tr * (1.0f - tr));                   /* R91 R76 / R129 R128 | R91 R90 */
    float S = (m10 ? 1.0f + 1e5f / 470.0f : 1.0f + 1e5f / 4.7e3f) / ((m10 ? 1e-3f : 1e-4f) + ge + gm + gc + gt);            /* R93 R98 R96 / R94 R97 R95 | R52 R51 R49 */
    ms_k35_pin_t r = { S * ((30.0f * cut - 15.0f) * gc + (30.0f * tr - 15.0f) * gt), S * ge * be / (te + be), S * gm * bm / (tm + bm) };
    return r;
}

/* PEAK travel to the share of the output that reaches C26. VR19 10kB with R92 2.2k from wiper to top, loaded by R106 + R107 */
static inline double ms_k35_kap(double x, double *up, double *dn) {
    double u = fmax(1e4 * (1.0 - x), 0.1), d = fmax(1e4 * x, 0.1);
    *up = u * 2200.0 / (u + 2200.0); *dn = d * 5820.0 / (d + 5820.0);
    return *dn / (*up + *dn) * (220.0 / 5820.0);
}
/* PEAK travel with the small-signal damping of Aphex's old filter at its K (0..2.1): for the presets made with it */
static inline float ms_k35_peak_from_k(float K) {
    double want = 0.0378 * (0.195 + 0.2656 * ms_clamp(K, 0.0f, 2.5f)), lo = 0.0, hi = 1.0, u, d;
    for (int i = 0; i < 24; i++) { double m = 0.5 * (lo + hi); if (ms_k35_kap(m, &u, &d) < want) lo = m; else hi = m; }
    return (float)(0.5 * (lo + hi));
}

/* ------------------------------------------------------------------------------------------------ start */
static inline ms_k35_p ms_k35_default(void) {
    ms_k35_p p; memset(&p, 0, sizeof p);
    p.thump = 1.0f; p.tol_slope_h = p.tol_slope_l = p.tol_peak_h = p.tol_peak_l = 1.0f; p.temp = 27.0f;
    return p;
}
/* Both filters at rest at the present cutoff: capacitors charged, which is not zero */
static inline void ms_k35_reset(ms_k35_t *t) {
    const ms_k35_v z = { 0.0f, 0.0f }, dc = t->vth * (float)(-1.0 / MS_K35_LOG2E);
    t->a = t->ap = t->s5 = MS_K35_A0 + dc; t->b = t->bp = t->s4 = MS_K35_B0 + dc;
    t->h = t->e = t->lz = t->o = t->q16 = z; t->c16 = t->k[MS_K35_K1] * t->a;
}
/* The tables live in the struct (19 kB) because they take 0.25 ms to make on a PC: not worth a generated file */
static __attribute__((noinline, unused)) void ms_k35_init(ms_k35_t *t) {
    memset(t, 0, sizeof *t); t->fresh = 1;
    for (int i = 0; i < 4; i++) t->rng[i] = 0x9E3779B9u * (uint32_t)(2 * i + 1);
    /* The 4558 obeys O + GAM m(O) = R, with m the voltage at its inverting input. With u the voltage across the diodes:
     * u + K sinh(u / nd) = X, O = u + m. So amplifier, gain, bandwidth and diodes are one curve of R. P = 2 O / AR, r = R / AR */
    const double gam = MS_K35_GAM, gg = (1.0 + gam) * MS_K35_RG / MS_K35_RF, K = 2.0 * MS_K35_RF * MS_K35_IS / MS_VT * gg / (1.0 + gg), nd = MS_K35_ND, w = 2.0 / MS_K35_AN;
    double y[3] = { 0.0, 0.0, 0.0 }, prev = 0.0;
    for (int i = -1; i <= MS_K35_AN + 1; i++) {
        double r = w * i - 1.0, X = fabs(r) * MS_K35_AR / (1.0 + gg), u = fmin(X, nd * log(2.0 * X / K + 1.0));
        for (int n = 0; n < 30; n++) { double s = K * sinh(u / nd), d = (u + s - X) / (1.0 + sqrt(K * K + s * s) / nd); u -= d; if (fabs(d) < 1e-12) break; }
        y[0] = y[1]; y[1] = y[2]; y[2] = 2.0 * (r + gam / MS_K35_AR * (r < 0.0 ? -u : u)) / (1.0 + gam);
        if (i < 1) continue;
        double P = y[1] - (y[2] - 2.0 * y[1] + y[0]) / 12.0;            /* nodes moved off the curve, so that the straight pieces are right on average */
        if (i > 1) { float *c = t->amp[i - 2]; double d = (P - prev) / w; c[1] = (float)d; c[0] = (float)(P - d * (r - w)) + MS_TINY; }     /* TINY: no denormals in silence */
        prev = P;
    }
    const double wf = ms_k35_wf(), B = ms_k35_base();
    for (int m = 0; m < 2; m++) {
        const double top = ms_k35_volts(m ? MS_K35_KIND_MS10 : MS_K35_KIND_LP, (float)MS_K35_FMAX), r3 = m ? 46.8 : 46.02;                  /* ohm at pin 3: R109 | R59 with the rest */
        for (int i = 0; i < MS_K35_CN + 2; i++) {
            double q = ms_k35_q(fmin(i * 27.0 / MS_K35_CN - 13.5, top), m), Z = MS_K35_I0 / (q + B), f = Z * wf;
            double th = M_PI * fmin(f, 40e3) / MS_FS2, fade = fmin(fmax((24e3 - f) / 12e3, 0.0), 1.0);                                      /* prewarp, let go from 12 to 24 kHz */
            double cap = f < 8e3 ? .0378 : f < 11e3 ? .0378 - .0070 * (f - 8e3) / 3e3 : f < 14e3 ? .0308 - .0023 * (f - 11e3) / 3e3 : fmax(.0285 - .0045 * (f - 14e3) / 16e3, .0240);
            float *r = t->cvt[m][i];
            r[0] = (float)(MS_K35_I0 * MS_K35_BR * 0.5 / MS_FS2 / MS_VT / MS_K35_C5 * (1.0 + (tan(th) / th - 1.0) * fade)); r[1] = (float)log2(MS_K35_BR * q);
            r[2] = (float)log(Z / 1e-14); r[3] = (float)(r3 * (MS_K35_I0 - q * Z) / MS_VT); r[4] = (float)cap;
        }
    }
    const double L = MS_K35_LOG2E, k16 = 1.0 / (MS_K35_RG * 10e-6 * MS_FS2 * gam);                                                        /* C16 / C31 | C16, 10 uF */
    const double c[MS_K35_CNUM] = { ms_k35_ec[0], ms_k35_ec[1], ms_k35_ec[2], ms_k35_ec[3], L * MS_K35_E1, L * MS_K35_EPS, MS_K35_R4, MS_K35_R5, -L, 0.5 * gam * k16, k16 };
    for (int i = 0; i < MS_K35_CNUM; i++) t->c[i] = MS_K35_V((float)c[i], (float)c[i]);
    t->cg[0] = (float)MS_K35_BQ; t->cg[1] = (float)MS_K35_E1; t->cg[2] = (float)MS_K35_CR; t->cg[3] = (float)(MS_K35_CR * MS_K35_CS);
    t->gk = ms_coef(MS_K35_GLIDE, MS_DT); t->p = ms_k35_default();
}

/* ------------------------------------------------------------------------------------------------ set */
static inline float ms_k35_ok(float x, float lo, float hi, float neutral) { return ms_bad(x) ? neutral : ms_clamp(x, lo, hi); }

/* At most once per block, libm. Knobs and modes glide (MS_K35_GLIDE). What temp, tol_cut and tol_slope do to the cutoff comes at once: move
 * temp in small steps, 0.05 degree is 1.5 cents */
static __attribute__((noinline, unused)) void ms_k35_set(ms_k35_t *t, const ms_k35_p *q) {
    ms_k35_p p = *q; ms_k35_v *g = t->kt; const double half = 0.5 * MS_K35_AR, L = MS_K35_LOG2E;
    if (p.mode < 0 || p.mode >= MS_K35_MODES) p.mode = MS_K35_SERIES;
    const int m = p.mode, m10 = m == MS_K35_MS10, use_h = m != MS_K35_LP && !m10, use_l = m != MS_K35_HP;
    p.peak_h = ms_k35_ok(p.peak_h, 0.0f, 1.0f, 0.0f); p.peak_l = ms_k35_ok(p.peak_l, 0.0f, 1.0f, 0.0f); p.thump = ms_k35_ok(p.thump, 0.0f, 1.0f, 1.0f); p.hiss = ms_k35_ok(p.hiss, 0.0f, 4.0f, 0.0f);
    p.tol_cut_h = ms_k35_ok(p.tol_cut_h, -4.0f, 4.0f, 0.0f); p.tol_cut_l = ms_k35_ok(p.tol_cut_l, -4.0f, 4.0f, 0.0f); p.temp = ms_k35_ok(p.temp, 0.0f, 60.0f, 27.0f);
    p.tol_slope_h = ms_k35_ok(p.tol_slope_h, 0.5f, 1.5f, 1.0f); p.tol_slope_l = ms_k35_ok(p.tol_slope_l, 0.5f, 1.5f, 1.0f);
    p.tol_peak_h = ms_k35_ok(p.tol_peak_h, 0.5f, 1.25f, 1.0f); p.tol_peak_l = ms_k35_ok(p.tol_peak_l, 0.5f, 1.25f, 1.0f);

    /* Warmth. VT grows; the diodes leak 8.7 % more per degree, which takes a little gain at rest (loop) and lowers the knee: the table is
     * then used on a smaller scale, `lam`, fitted to the singing level of the full circuit */
    const double dt = p.temp - 27.0, T = 1.0 + dt / 300.0, vt = MS_VT * T, is = pow(T, 3.0 / MS_K35_ND - 1.0) * exp(1.11 / (MS_K35_ND * MS_VT) * (1.0 - 1.0 / T));
    const double lk = 2.0 * MS_K35_RF * MS_K35_IS / (MS_K35_ND * MS_VT), A = MS_K35_RF / MS_K35_RG;
    const double loop = (1.0 + A / (1.0 + lk * is)) / (1.0 + A / (1.0 + lk)), lam = exp(-(0.0188 + 0.0001 * dt) * dt);
    const double x[2] = { use_h ? p.peak_h : 0.0, use_l ? p.peak_l : 0.0 }, load[2] = { m == MS_K35_SERIES ? 2247.0 : 8420.0, m10 ? 3520.0 : 8420.0 };   /* R108 R109, or R123 R121 | R88 R71 */
    const float tp[2] = { p.tol_peak_h, p.tol_peak_l }, ts[2] = { p.tol_slope_h, p.tol_slope_l }, tc[2] = { p.tol_cut_h, p.tol_cut_l };
    for (int i = 0; i < 2; i++) {
        double up, dn, kap = ms_k35_kap(x[i], &up, &dn), d0 = fmax(1e4 * x[i], 0.1), th = up * d0 / (up + d0), n = up + dn, k = 2.0 * MS_FS2, w1 = 1.0 / 5.6e-6, w2 = w1 * (5820.0 + th) / (220.0 + th);
        g[MS_K35_KAP][i] = (float)(kap * tp[i] * loop * lam); t->cap[i] = (float)(lam * fmax(tp[i] * loop, 1.0));
        g[MS_K35_FB0][i] = (float)((1.0 + k / w1) / (1.0 + k / w2) * half * L); g[MS_K35_FB1][i] = (float)((1.0 - k / w1) / (1.0 + k / w2) * half * L);              /* C27 1 nF across R106 5.6k */
        g[MS_K35_FA1][i] = (float)((1.0 - k / w2) / (1.0 + k / w2));
        const double k14 = (n + load[i]) / (n * load[i] * 33e-6 * MS_FS2); g[MS_K35_K14][i] = (float)k14; g[MS_K35_KP][i] = (float)k14 + t->c[MS_K35_C_E16][i];            /* C14 / C32 | C19, 33 uF */
        g[MS_K35_K1][i] = (float)(MS_K35_GAM * MS_K35_GB / (lam * MS_K35_AR)); g[MS_K35_KS][i] = (float)(MS_K35_GAM * MS_K35_GB / (lam * MS_K35_AR * L));
        /* 1 V at pin 1 is 1254 cents; +31 cents per degree at knob 5, 1/300 less slope */
        const double cell = MS_K35_CN / 27.0, s = ts[i] * (1.0 - 0.0034 * dt);
        t->pa[i] = (float)(cell * s); t->po[i] = (float)(cell * (13.5 + MS_K35_V5 * (1.0 - s) + tc[i] * MS_K35_VPO + dt * 31.0 / 1254.0));
    }
    g[MS_K35_X5] = MS_K35_V((float)(use_h ? 47.0 / 20047.0 / vt : 0.0), 0.0f);                                                              /* R100 R104 */
    g[MS_K35_X3] = MS_K35_V(0.0f, (float)(-L / vt * (m == MS_K35_LP ? 47.0 / 12047.0 : m == MS_K35_NOTCH ? 47.0 / 20047.0 : m10 ? 1.0 : 0.0)));
    g[MS_K35_S3] = MS_K35_V(0.0f, (float)(m == MS_K35_SERIES ? -L * lam * half * 47.0 / 2247.0 : 0.0));                                     /* R108 R109 */
    t->volt = (float)(vt * lam * half); t->vmax = m10 ? 0.12f : 30.0f;                                                                      /* 30 V through R57 */
    g[MS_K35_OUT] = MS_K35_V(m == MS_K35_HP || m == MS_K35_NOTCH ? t->volt : 0.0f, use_l ? t->volt : 0.0f);
    t->j5 = MS_K35_J5 * p.thump; t->j4 = MS_K35_J4 * p.thump; t->vk = MS_K35_V(0.0f, (float)-L * p.thump); t->noisy = p.hiss > 0.0f;
    t->p = p;
    if (t->fresh == 1) { memcpy(t->k, t->kt, sizeof t->k); t->m10 = m10; t->moving = 0; return; }
    if (t->m10 != m10) { const ms_k35_v z = { 0.0f, 0.0f }; t->m10 = m10; t->k[MS_K35_X5] = t->k[MS_K35_X3] = t->k[MS_K35_S3] = z; t->fresh = 2; }
    t->moving = MS_K35_GLIDE_N;
}
static __attribute__((noinline, unused)) void ms_k35_glide(ms_k35_t *t) {
    if (--t->moving > 0) { for (int i = 0; i < MS_K35_GN; i++) t->k[i] += t->gk * (t->kt[i] - t->k[i]); }
    else memcpy(t->k, t->kt, sizeof t->k);
}

/* ------------------------------------------------------------------------------------------------ per 44.1 kHz sample */
static __attribute__((noinline, unused)) void ms_k35_hiss(ms_k35_t *t) {
    for (int j = 0; j < 2; j++) {
        const float u = t->p.hiss * 1.7320508f, gq = sqrtf(t->g[j] / (t->qy[j] + 1.85f)) * u;       /* shot noise of the channel. 1.73: uniform numbers have an rms of 0.577 */
        t->n5[j] = 1.60e-4f * gq; t->n4a[j] = (float)MS_K35_CR * 1.65e-4f * gq; t->n4b[j] = (float)MS_K35_CR * 1.60e-4f * gq;
        t->no[j] = (float)(MS_K35_GAM / MS_K35_AR) * 1.25e-4f * u;                                  /* 4558, 12 nV per root Hz */
    }
}
/* v1h, v1l: volts at pin 1 of the high-pass and of the low-pass (or of the MS-10), +-13.5 */
static inline void ms_k35_control(ms_k35_t *t, float v1h, float v1l) {
    if (MS_UNLIKELY(ms_bad(v1h + v1l))) { if (ms_bad(v1h)) v1h = 0.0f; if (ms_bad(v1l)) v1l = 0.0f; }
    if (MS_UNLIKELY(ms_bad(t->a[0] + t->a[1]))) ms_k35_reset(t);
    if (MS_UNLIKELY(t->moving)) ms_k35_glide(t);
    const float top = MS_K35_CN - 0.01f; const ms_k35_v *k = t->k;
    ms_k35_v x = ms_k35_min(ms_k35_max(ms_k35_mla(t->po, MS_K35_V(v1h, v1l), t->pa), MS_K35_V(0.0f, 0.0f)), MS_K35_V(top, top));
    ms_k35_vi i = ms_k35_int(x); ms_k35_v f = x - ms_k35_flt(i);
    const float *h = t->cvt[0][i[0]], *l = t->cvt[t->m10][i[1]];
#define MS_K35_ROW(n) ms_k35_mla(MS_K35_V(h[n], l[n]), f, MS_K35_V(h[(n) + 5], l[(n) + 5]) - MS_K35_V(h[n], l[n]))
    ms_k35_v g = MS_K35_ROW(0), pb = MS_K35_ROW(2), dp = pb - t->pb, kb = ms_k35_min(k[MS_K35_KAP], MS_K35_ROW(4) * t->cap), kc = kb * k[MS_K35_FB0];
    t->qy = ms_k35_exp2(MS_K35_ROW(1), t->c); t->pb = pb; t->vth = MS_K35_ROW(3) * t->vk;
#undef MS_K35_ROW
    ms_k35_v gs = g * t->cg[3];
    t->g = g; t->gb = g * t->cg[0]; t->ge = g * t->cg[1]; t->gc = g * t->cg[2]; t->gs = gs; t->b2 = t->c[MS_K35_C_R4] + gs * t->cg[1];
    t->kc = kc; t->ks = kc * k[MS_K35_KS]; t->kl = kb * k[MS_K35_FB1] - k[MS_K35_FA1] * kc;
    if (MS_UNLIKELY(t->fresh)) { t->fresh = 0; return; }                /* the first call, or another machine: no charge moves */
    t->s5 += t->j5 * dp; t->s4 += t->j4 * dp;                           /* the base node moved: charge through the junctions of Q2 and Q3 */
    if (MS_UNLIKELY(t->noisy)) ms_k35_hiss(t);
}

/* ------------------------------------------------------------------------------------------------ per 88.2 kHz sample */
/* The 4558 with its diodes. r = argument, +-1 for +-447 VT, straight on beyond; P = output, in units of 224 VT; d = slope */
static inline ms_k35_v ms_k35_amp(const ms_k35_t *t, ms_k35_v r, ms_k35_v *d) {
#if defined(__aarch64__)
    int64_t i = vget_lane_s64(vreinterpret_s64_s32(vcvt_n_s32_f32((float32x2_t)r, 31)), 0);         /* the conversion holds both ends; the top 10 bits are the cell */
    const float (*m)[2] = t->amp + MS_K35_AN / 2;
    float32x2_t h = vld1_f32(m[(int64_t)((uint64_t)i << 32) >> 54]), l = vld1_f32(m[i >> 54]);
    *d = (ms_k35_v)vzip2_f32(h, l);
    return ms_k35_mla((ms_k35_v)vzip1_f32(h, l), *d, r);
#else
    const float n = MS_K35_AN / 2, *h = t->amp[(int)ms_clamp(r[0] * n + n, 0.0f, 2.0f * n - 1.0f)], *l = t->amp[(int)ms_clamp(r[1] * n + n, 0.0f, 2.0f * n - 1.0f)];
    *d = MS_K35_V(h[1], l[1]);
    return ms_k35_mla(MS_K35_V(h[0], l[0]), *d, r);
#endif
}

/* One Newton pass from the capacitor voltages a, b (r: the amplifier's argument at a). Both equations multiplied by D, so there is one division:
 *   node 5:   D (a - s5) = g (BQ y5 - y4)                     y = e^(-V/VT) at pin 3, node 4, node 5
 *   node 4:   D (b - s4) = g C15/C26 (CS y4 - y3 - y5)        D = Q + y3 + R4 y4 + R5 y5
 * y4 arrives last, behind the amplifier. Everything is therefore written as a polynomial in y4 whose coefficients are ready before it. The
 * matrix is exact except for the slope of D. Returns da = n5 / det, db = n4 / det, and D for the guard. */
typedef struct { ms_k35_v n5, n4, det, D; } ms_k35_step_t;
static inline __attribute__((always_inline)) ms_k35_step_t ms_k35_step(const ms_k35_t *t, ms_k35_v a, ms_k35_v b, ms_k35_v r, ms_k35_v u5, ms_k35_v y3, ms_k35_v z4) {
    const ms_k35_v *c = t->c, R4 = c[MS_K35_C_R4], g = t->g, ge = t->ge, gs = t->gs, b2 = t->b2;
    ms_k35_step_t q; ms_k35_v d, P = ms_k35_amp(t, r, &d);
    ms_k35_v y5 = ms_k35_exp2(c[MS_K35_C_L] * (a + u5), c), y4 = ms_k35_exp2(ms_k35_mls(z4, t->kc, P), c);
    ms_k35_v e5 = a - t->s5, e4 = b - t->s4, D0 = ms_k35_mla(t->qy + y3, c[MS_K35_C_R5], y5), gy = t->gb * y5, A3 = t->gc * y5, dk = t->ks * d;
    /* rows of the matrix: A1 + B1 y4, ge y4 / B3 y4 - A3, D0 + b2 y4. Residuals: Q5 y4 - P5, P4 - Q4 y4 */
    ms_k35_v A1 = D0 + gy, B1 = ms_k35_mls(R4, g, dk), B3 = gs * dk;
    ms_k35_v P5 = ms_k35_mls(gy, D0, e5), Q5 = ms_k35_mla(g, R4, e5), P4 = ms_k35_mla(ms_k35_mla(A3, t->gc, y3), D0, e4), Q4 = ms_k35_mls(gs, R4, e4);
    ms_k35_v d1 = ms_k35_mls(ms_k35_mla(A1 * b2, D0, B1), ge, A3), d2 = ms_k35_mla(B1 * b2, ge, B3);
    ms_k35_v n1 = ms_k35_mls(ms_k35_mls(P5 * b2, Q5, D0), P4, ge), n2 = ms_k35_mls(Q4 * ge, Q5, b2);
    q.det = ms_k35_mla(A1 * D0, y4, ms_k35_mla(d1, y4, d2));
    q.n5 = ms_k35_mla(P5 * D0, y4, ms_k35_mla(n1, y4, n2));
    q.n4 = -ms_k35_mla(ms_k35_mls(P5, Q5, y4) * ms_k35_mls(-A3, -B3, y4), ms_k35_mls(P4, Q4, y4), ms_k35_mla(A1, B1, y4));
    q.D = ms_k35_mla(D0, R4, y4);
    return q;
}

/* v: volts at node 13 (MS-10: at pin 3). Returns volts at node 18 (high-pass alone: node 14; notch: their sum) */
static inline float ms_k35_tick(ms_k35_t *t, float v) {
    if (MS_UNLIKELY(ms_bad(v))) v = 0.0f;
    v = ms_clamp(v, -t->vmax, t->vmax);
    const ms_k35_v *c = t->c, *k = t->k; ms_k35_v noise = { 0.0f, 0.0f };
    if (MS_UNLIKELY(t->noisy)) {
        uint32_t *r = t->rng; for (int i = 0; i < 4; i++) { r[i] ^= r[i] << 13; r[i] ^= r[i] >> 17; r[i] ^= r[i] << 5; }
        const float q = 4.6566129e-10f; ms_k35_v n0 = q * ms_k35_flt((ms_k35_vi){ (int32_t)r[0], (int32_t)r[1] }), n1 = q * ms_k35_flt((ms_k35_vi){ (int32_t)r[2], (int32_t)r[3] });
        t->s5 += t->n5 * n0; t->s4 += t->n4a * n1 - t->n4b * n0; noise = t->no * MS_K35_V(n1[1], n0[0]);
    }
    const float o14 = t->o[0];
    ms_k35_v u5 = v * k[MS_K35_X5], y3 = ms_k35_exp2(ms_k35_mla(ms_k35_mla(t->vth, k[MS_K35_X3], MS_K35_V(v, v)), k[MS_K35_S3], MS_K35_V(o14, o14)), c);
    ms_k35_v a = t->ap, b = t->bp, r = t->h - ms_k35_mls(t->c16 - noise, k[MS_K35_K1], a + u5), d;
    ms_k35_v e = t->e, lz = t->lz, z4 = ms_k35_mls(ms_k35_mls(c[MS_K35_C_LEPS] * t->s4, c[MS_K35_C_LE1], b), t->kc, e) - lz;
    ms_k35_step_t q = ms_k35_step(t, a, b, r, u5, y3, z4);
    ms_k35_v da = q.n5 / q.det, db = q.n4 / q.det;
    if (MS_UNLIKELY(ms_k35_top(ms_k35_abs(da) + ms_k35_abs(db)) > MS_K35_AGAIN)) {                 /* it moved: once more, with the guards that only wild input needs */
        ms_k35_v i = 1.0f / ms_k35_max(q.det, 0.1f * q.D * q.D);
        da = ms_k35_lim(q.n5 * i, 2.0f); db = ms_k35_lim(q.n4 * i, 2.0f);
        a += da; b += db; r = ms_k35_mla(r, k[MS_K35_K1], da); z4 = ms_k35_mls(z4, c[MS_K35_C_LE1], db);
        q = ms_k35_step(t, a, b, r, u5, y3, z4);
        i = 1.0f / ms_k35_max(q.det, 0.1f * q.D * q.D);
        da = ms_k35_lim(a + ms_k35_lim(q.n5 * i, 2.0f), 12.0f) - a; db = ms_k35_lim(b + ms_k35_lim(q.n4 * i, 2.0f), 12.0f) - b;
    }
    r = ms_k35_mla(r, k[MS_K35_K1], da); a += da; b += db;
    ms_k35_v a2 = a + a, b2 = b + b, r2 = r + r, e1 = ms_k35_mla(ms_k35_mls(e, k[MS_K35_K14], e), c[MS_K35_C_E16], r2), lz1 = ms_k35_mls(t->kl * e, k[MS_K35_FA1], lz);
    ms_k35_v P = ms_k35_amp(t, r, &d);
    t->h = P - t->h; t->lz = ms_k35_mla(lz1, t->kl, P); t->e = ms_k35_mls(e1, k[MS_K35_KP], P);                       /* the loop of the next tick waits for these three */
    /* each trapezoid: new memory = 2 x solution - old memory */
    t->s5 = a2 - t->s5; t->s4 = b2 - t->s4; t->ap = ms_k35_lim(a2 - t->a, 14.0f); t->bp = ms_k35_lim(b2 - t->b, 14.0f); t->a = a; t->b = b;
    t->c16 = ms_k35_mla(t->c16, c[MS_K35_C_C16], t->q16); t->q16 = r2 - P;
    ms_k35_v o = P + e; t->o = o;
    return ms_k35_sum(o * k[MS_K35_OUT]);
}
/* Volts at node 14 (lane 0) or node 18 (lane 1) after a tick, for tests and meters */
static inline float ms_k35_node(const ms_k35_t *t, int lane) { return t->o[lane] * t->volt; }

#endif
