/* ms_audio.h - waveshapers, ring modulator, mixer, noise, VCA and output stage of the MS-20 (early and later) and MS-10.
 * Author: Filliformes. License: MIT. Recipe, part values and acceptance numbers: docs/circuits/audio.md. Early MS-20 part numbers first,
 * MS-10 ones after the bar, the later MS-20's (board KLM-307) after the second one.
 *
 *   R10 R11 VR9 R12 IC2a | R48 R70 R83 VR11 R78 R79 IC6a    PW threshold, comparator of VCO 1       ms_comp_tick, ms_comp_move
 *   IC6a R69 R70 SW-4                                       comparator of VCO 2                     the same
 *   D1 R3 D8 R68 IC1 R65 R66 R67                            RING: XOR of the two comparators        ms_audio_ring
 *   D2 D3 R5 R8 R9 IC2b R6 R7 | D12 D13 R84-R86 R82 R76     triangle                                ms_audio_tri, ms_audio_fold
 *   TR3 TR2 C6 C7 VR3 IC4a, R35 R28 C2 IC4b | R92-R100      white and "pink" noise                  ms_audio_hiss
 *   SW-1 R4 R1 R2, SW-4 R62-R64, VR13 VR14 R75 R77 R90      switches, level pots, summing           ms_audio_lv, ms_audio_set
 *   J13 R73 IC8a | R57 R59 R56 SW-2                         mixer                                   ms_audio_mix
 *   R123 R121 Q19 R124 or R126 | R88 R71 TR9 R68 or R69 | R38 R39 Q3 Q4 R44 or R45 R47 R48
 *                                                           VCA curve                               ms_vca_row, ms_vca2_table.h
 *   R125 R122 D22 R120 C35 | R87 R72 D9 R66 C20 | D15 R40 C8     envelope, INITIAL GAIN, coupling   ms_audio_control, ms_audio_vca
 *   R118 C34 IC11b | R67 C18 IC7b | R41 R42 C9 IC5          current to voltage                      ms_audio_control, ms_audio_vca
 *   C33 R119 volume R42 R47 | R65 C17 volume | C10 R43      output                                  ms_audio_out
 *   R41 R45 IC5 | IC5a VR8 R50 R47                          PHONES (SIGNAL OUT) into EXT SIG IN     ms_audio_feedback
 * Not in the machine: sub-oscillator, noise pot, Drive (R73 made variable), true pink, velocity, the flags marked "playing" below.
 *
 * Order. Once: ms_audio_init. When a parameter changed, at most once per block: ms_audio_set, and ms_audio_build if t->todo is not 0.
 * Per 44.1 kHz sample: ms_audio_control, then twice { saw cores; n13 = ms_audio_mix; n18 = the filters; y = ms_audio_vca(n18);
 * out = ms_audio_out(y) }, then the decimator. Everything is in volts; MS_AUDIO_FS20 and _FS10 say how many make a digital 1.0.
 *
 * Every source leaves in time with the saw of ms_pitch.h (MS_SAW_LAT, 2 samples). A source nobody hears is not computed. */
#ifndef MS_AUDIO_H
#define MS_AUDIO_H

#include "ms_common.h"
#include "ms_vca2_table.h"

#define MS_COLD static __attribute__((noinline, unused))

/* four floats at once (GCC and Clang): gcc -O2 does not find these loops by itself */
typedef float ms_v4 __attribute__((vector_size(16)));
static inline ms_v4 ms_ld4(const float *p) { ms_v4 v; memcpy(&v, p, 16); return v; }
static inline void ms_st4(float *p, ms_v4 v) { memcpy(p, &v, 16); }
static inline void ms_mix4(float *o, const float *a, const float *b, float f) { ms_v4 x = ms_ld4(a); ms_st4(o, x + f * (ms_ld4(b) - x)); }       /* a + f (b - a) */

enum { MS_M20 = 0, MS_M10 = 1, MS_M20L = 2, MS_MACHINES };                  /* early MS-20 (KLM-127), MS-10 (KLM-126), later MS-20 (KLM-307) */
enum { MS_W1_TRI = 0, MS_W1_SAW, MS_W1_PULSE, MS_W1_NOISE };                /* SW-1, SW-2 on the MS-10 */
enum { MS_W2_SAW = 0, MS_W2_SQUARE, MS_W2_NARROW, MS_W2_RING };             /* SW-4 */
enum { MS_NOISE_WHITE = 0, MS_NOISE_PINK, MS_NOISE_TRUE_PINK };             /* flat; the machine's, 6 dB per octave; 3 dB per octave */

#define MS_AUDIO_FS20  2.624f       /* volts at SIGNAL OUT for a digital 1.0: 4 V at IC11b, volume 10 */
#define MS_AUDIO_FS10  9.091f       /* MS-10: 10 V at IC7b */
#define MS_VCA2_MATCH 0.204f        /* times SIGNAL OUT of the later MS-20: as loud as the early one for the same knobs (-13.8 dB). For the engine */
#define MS_VTH2        2.70492f     /* V, R69 22k and R70 100k from +15 V: the narrow pulse of VCO 2 */

typedef struct {
    int   machine;        /* MS_M20, MS_M10, MS_M20L. All tables are kept: switching costs nothing */
    int   wave1;          /* MS_W1_... */
    int   wave2;          /* MS_W2_...; the MS-10 has no VCO 2 */
    float pw;             /* PW (VR9; VR11), travel 0..1: width 50 % down to nothing at 0.835 (MS-10 0.823) */
    int   pwm_jack;       /* MS-10: 1 = a cable in EXT PWM, in->pwm replaces the fixed 2.095 V and PW is its depth. 0: in->pwm adds to the threshold */
    float vth2;           /* V, threshold of the narrow pulse: MS_VTH2 = the machine, 4.2 %. Width w: 2.936 (1 - 2 w) */
    float mix1, mix2;     /* VCO 1 LEVEL (VR13), VCO 2 LEVEL (VR14), travel 0..1. The MS-10 has none: see mixer10 */
    float mix_sub;        /* sub-oscillator, travel 0..1 of an extra 100kA pot */
    float mix_noise;      /* noise, travel 0..1 of an extra 100kA pot */
    int   noise_color;    /* MS_NOISE_..., for mix_noise. SW-1 always takes white */
    int   noise_jacks;    /* 1 = keep t->white and t->pink running (volts at J19, J25) even if the mixer does not use them */
    float drive;          /* gain of IC8a: 1 = the machine (R73 100k), 10 = R73 1M. MS-10: gain in front of R57 */
    float fb;             /* PHONES into EXT SIG IN, 0..1 linear (MS-20); travel of LEVEL (VR8) with SIGNAL OUT in it (MS-10) */
    float volume;         /* volume pot, travel 0..1, linear track */
    /* playing against machine */
    int   bass_lock;      /* 1: C33 keeps the corner it has at volume 7, 27.6 Hz. 0: the machine, 17 to 55 Hz with the volume. Later one: C10, 2.8 Hz */
    float thump;          /* 0..1: base current that reaches the output. 1 = the machine */
    float bright;         /* 0 = the machine, output pole at 6.3 kHz when open. 1 = 18 kHz. The later machine has 30 kHz: no effect */
    int   mixer10;        /* MS-10: 0 = the machine, VCO always at full level. 1 = mix1 works */
    int   level_hold;     /* 1: the loudness that `br` brings is taken off at the volume pot. 0: raw */
    /* this unit, neutral values in brackets */
    float br;             /* [4.5] reverse gain of Q19, 3..6.5: level -3.2 to +2.6 dB. Changing it asks for ms_audio_build */
    int   rank;           /* [0] the one base resistor that the grade of Q19 orders: 0 = R126 680k | R68 470k, 1 = R124 1M | R69 680k. 1 with br 6.4
                           * is as loud as 0 with 4.5. The later machine keeps R45, 240k */
    float temp;           /* [27] C, of Q19: 2.1 mV of envelope per degree */
    float tol_gbw;        /* [1] gain-bandwidth of the 4558s, 0.75..1.25: output pole 5.5..7.1 kHz */
    float tol_slew;       /* [1] slew rate of the 4558s, 0.5..1.5 */
    float tol_pw;         /* [1] threshold of VCO 1, 0.95..1.07: the pulse ends at 0.88..0.78 of the knob */
    float tol_vth2;       /* [0] V, on vth2, +-0.12: narrow pulse of 2..6 % */
    float tol_c35;        /* [1] C35, 0.7..1.4 */
} ms_audio_p;

typedef struct {
    float env;            /* V at node 23, EG2: 0..5.4 */
    float gain;           /* V at INITIAL GAIN (J22), 0..5, 0 = nothing plugged. The higher of the two wins */
    float vel;            /* 0..1, share of the envelope above its 0.5 V threshold: 1 = the machine, 0.46 = -6 dB, 0.22 = -12 dB */
    float pwm;            /* V added to the threshold of VCO 1 (range of the knob 3.49 V), or volts at EXT PWM */
} ms_audio_in;

/* ------------------------------------------------------------------------------------------------ the machines */
typedef struct {
    float Ra, Rb;         /* divider in front of the collector, ohms: R123 8.2k, R121 220 | R88 3.3k, R71 220 | R38 3.3k, R39 220 */
    float Rp[2];          /* base resistor by rank: R126 680k, R124 1M | R68 470k, R69 680k | R45 240k */
    float Rf, Cf;         /* R118 180k, C34 100p | R67 150k, C18 100p | in the treble R41 with R42, no capacitor */
    float Ce;             /* C35 | C20 | C8, 10u; behind it R120 | R66 | R40, 100k */
    float Co, Rw;         /* C33 1u | C17 1u | C10 10u; load on the wiper of the volume pot: R42 with R47 of the KLM-128 | none */
    float vpw, kpw;       /* threshold at PW 10, volts on the scale of the saw; share of the saw that reaches the comparator */
    int   mixer;          /* 1: node 13, summed by IC8a and inverted. 0: pin 3 of the KORG35 */
} ms_machine_t;
static const ms_machine_t ms_machine[MS_MACHINES] = {
    { 8200.0f, 220.0f, { 680e3f, 1e6f },   180e3f, 100e-12f, 10e-6f, 1e-6f,  2350.0f, 3.4893f, 1.0f,         1 },
    { 3300.0f, 220.0f, { 470e3f, 680e3f }, 150e3f, 100e-12f, 10e-6f, 1e-6f,  0.0f,    3.5430f, 0.591304348f, 0 },
    { 3300.0f, 220.0f, { 240e3f, 240e3f }, 50e3f,  0.0f,     10e-6f, 10e-6f, 2350.0f, 3.4893f, 1.0f,         1 },
};
#define MS_VCA_VB   (1.0f / 1.1f)   /* R125 100k, R122 1M | R87, R72 | R47, R48: open voltage per volt of envelope, behind 90.9k */
#define MS_VCA_BF   350.0           /* 2SC945 class K */
#define MS_VCA_IS   7e-14
#define MS_VCA_EARLY 2              /* machines whose table is built here */
#define MS_VCA_ROWS 45              /* 0.25 to 7 V of envelope: close together where the transistor opens, far apart where it is nearly linear */
#define MS_VCA_5V   40              /* row of 5 V */
#define MS_VCA_N    8               /* coefficients per row */

/* Per switch position: source impedance and volts per unit, unloaded, at the switch; then volts per unit at pin 3 of the MS-10 */
typedef struct { float Rs, k, k10; } ms_source_t;
static const ms_source_t ms_src1[4] = {
    {   9090.91f, 0.909090909f, 2.64668e-3f },      /* R6 10k, R7 100k to +15 V | R82 4.7k, R76 56k, R57 12k, R59 47. Unit: volts of the fold */
    { 100000.0f,  1.0f,         8.53815e-4f },      /* R4 | R80 43k. Volts of the saw */
    {   6367.04f, 0.0636704f,   1.37408e-4f },      /* R2 100k, R1 6.8k | R81 330k. Volts at the pin of IC2a */
    {   1000.0f,  1.0f,         3.60236e-3f } };    /* R37 | R95. Volts of the noise */
static const ms_source_t ms_src2[4] = {
    { 100000.0f,  1.0f,       0 },                  /* R62, on the board, not on the drawing */
    {   6367.04f, 0.0636704f, 0 }, { 6367.04f, 0.0636704f, 0 },                 /* R63 100k, R64 6.8k */
    {   4098.03f, 1.307696f,  0 } };                /* R65 47k, R66 100k to -15 V, R67 4.7k. Unit: the logic level 0 or 1 */
#define MS_TRI_DC20 1.5f            /* R7 and R76: what the fold is taken from */
#define MS_TRI_DC10 1.25893f
#define MS_RING_DC  0.4699856f      /* +0.6931 and -0.6146 V */

/* From a source behind Rs to node 13, through a 100kA pot (VR13, VR14) at travel x and its 100k summing resistor */
static inline float ms_audio_lv(float x, float Rs) {
    float a = 1e5f * ms_pot_a(x), lo = a / (1.0f + 1e-5f * a);
    return lo / (Rs + 1e5f - a + lo);
}

/* ------------------------------------------------------------------------------------------------ state */
/* Band-limited step, 4 points (Pekonen 2014 eq. 3.2) and 3 taps for its treble: the one of ms_pitch.h, so the ring comes out in time with the saws */
typedef struct { float a[4], y1, y2; } ms_edge_t;
static inline void ms_edge(ms_edge_t *s, float h, float d) {                /* a jump of h, d samples ago (0..1) */
    s->a[0] += h * (d * (0.00029f + d * (0.00737f + d * (0.00617f + d * 0.03871f))));
    s->a[1] += h * (0.05254f + d * (0.18783f + d * (0.22663f + d * (0.14955f - d * 0.11656f))));
    s->a[2] += h * (-0.5f + d * (0.62351f + d * (0.02409f + d * (-0.31670f + d * 0.11656f))));
    s->a[3] += h * (-0.05254f + d * (0.18839f + d * (-0.25816f + d * (0.16102f - d * 0.03871f))));
}
static inline float ms_edge_out(ms_edge_t *s, float x) {                    /* x: the plain wave at the end of the sample */
    float y0 = s->a[0], y = 1.55f * s->y1 - 0.275f * (y0 + s->y2);
    s->a[0] = s->a[1]; s->a[1] = s->a[2] + x; s->a[2] = s->a[3]; s->a[3] = 0.0f;
    s->y2 = s->y1; s->y1 = y0;
    return y;
}
typedef struct {
    float v, a;           /* op-amp output, V; what the last sample leaves for this one */
    float y1, y2, y3;
    int   hi, nt;         /* gate input above 8.1 V; number of crossings in this sample, and their instants */
    float tt[4];
} ms_comp_t;

enum { MS_AG_V1, MS_AG_V2, MS_AG_SUB, MS_AG_NOISE, MS_AG_FB, MS_AG_DRIVE, MS_AG_PW, MS_AG_PW2, MS_AG_VOL, MS_AG_POLE, MS_AG_THUMP,
       MS_AG_TRIM, MS_AG_N };       /* 12: ms_audio_glide takes them by four */
enum { MS_AU_TRI = 1, MS_AU_SAW1 = 2, MS_AU_PULSE1 = 4, MS_AU_NOISE1 = 8, MS_AU_SAW2 = 16, MS_AU_PULSE2 = 32, MS_AU_RING = 64, MS_AU_SUB = 128,
       MS_AU_NOISE = 256, MS_AU_FB = 512, MS_AU_WHITE = 1024, MS_AU_PINK = 2048, MS_AU_TRUE = 4096, MS_AU_COMP1 = 8192, MS_AU_COMP2 = 16384 };
#define MS_AUDIO_GLIDE   0.007f     /* s: time constant of the knobs, 95 % of the way in 20 ms */
#define MS_AUDIO_GLIDE_N 4939       /* 16 of them, then the glide stops */

typedef struct {
    float white, pink;    /* V at J19 and J25, when they run (noise in use, or noise_jacks) */
    int   shut;           /* 1 while the VCA lets nothing through (envelope under 0.25 V, -95 dB) */
    int   todo;           /* rows of the VCA table still to build: see ms_audio_build */
    /* private */
    ms_audio_p p;
    int   m, use, cold, fresh, moving, swap, swap_out;
    float g[MS_AG_N], gt[MS_AG_N], gk;
    float vth1, vth2, K1, K2, S;                                /* comparators: volts to units of tanh, volts per sample */
    ms_comp_t c1, c2, sub; float to;                            /* sub: rail it goes to */
    float d1, d2;                                               /* triangle, two samples of delay */
    ms_edge_t ring;
    ms_rng_t rng; float n_s, n_lo, pk[4];
    float tri0, last, off;
    float ik, Rf, c[12], i0, ez, v35z, g0, G, v35, k35, s, s9, y1, v6, vel, x_veg, i_a, i_b, tau0, tau1;    /* VCA */
    float c33, h33, c_out, gout, u, out, off_out;
    float fold[129];                                            /* 1/40 V apart */
    float tab[MS_VCA_EARLY][MS_VCA_ROWS][MS_VCA_N];
} ms_audio_t;

/* ------------------------------------------------------------------------------------------------ VCA table */
/* Where the rows are, volts of envelope; and the same turned round, for the control path */
static inline double ms_vca_row_volts(int r) { return r < 24 ? 0.25 + r / 32.0 : (r < 32 ? 1.0 + (r - 24) / 8.0 : (r < 36 ? 2.0 + (r - 32) / 4.0 : 3.0 + (r - 36) / 2.0)); }
static inline float ms_vca_row_at(float v) { return v < 1.0f ? (v - 0.25f) * 32.0f : (v < 2.0f ? 16.0f + 8.0f * v : (v < 3.0f ? 24.0f + 4.0f * v : 30.0f + 2.0f * v)); }

/* Q19 in saturation, seen as a resistor. For a collector-emitter voltage u VT and an open base voltage vb: Newton for the base, then the voltage x
 * at the divider and the current i into C35. Double, libm. */
static inline double ms_vca_point(double Rs, double Rb, double br, double vb, double u, double *i) {
    const double vt = MS_VT; double E = exp(u), K = Rb * MS_VCA_IS * (1.0 / br + E / MS_VCA_BF), z = (vb - vt * u) / vt, z2 = log((vb + 0.2) / K);
    if (z2 < z) z = z2;
    if (z < -20.0) z = -20.0;
    for (int n = 0; n < 40; n++) {                              /* K e^z + VT (u + z) = vb: convex, so it always arrives */
        double e = K * exp(z), d = (e + vt * (u + z) - vb) / (e + vt); z -= d;
        if (fabs(d) < 1e-9) break;
    }
    double q = MS_VCA_IS * exp(z);
    *i = q * (E * (1.0 + 1.0 / MS_VCA_BF) - 1.0);
    return vt * u + Rs * q * (E - 1.0 - 1.0 / br);
}
/* One row: the polynomial of degree 7 through 8 points, in X = volts at node 18 minus (volts on C35 / k), over -1..1 V. Amperes. */
MS_COLD void ms_vca_row(const ms_machine_t *m, int rank, double br, int row, float *out) {
    const double k = m->Rb / (m->Ra + m->Rb), Rs = m->Ra * k, Rb = m->Rp[rank != 0] + 1e6 / 11.0, vb = ms_vca_row_volts(row) / 1.1;
    double end[2], X[MS_VCA_N], d[MS_VCA_N], p[MS_VCA_N] = { 0 };
    for (int s = 0; s < 2; s++) {                               /* u at both ends, secant */
        double to = s ? k : -k, a = 0.0, i, xa = ms_vca_point(Rs, Rb, br, vb, a, &i), b = to / MS_VT;
        for (int n = 0; n < 12; n++) {
            double xb = ms_vca_point(Rs, Rb, br, vb, b, &i); if (fabs(xb - to) < 1e-3 * k) break;
            double c = b - (xb - to) * (b - a) / (xb - xa); a = b; xa = xb; b = c;
        }
        end[s] = b;
    }
    for (int j = 0; j < MS_VCA_N; j++) {
        double u = 0.5 * (end[0] + end[1]) + 0.5 * (end[1] - end[0]) * cos(3.14159265358979 * (j + 0.5) / MS_VCA_N);
        X[j] = ms_vca_point(Rs, Rb, br, vb, u, &d[j]) / k;
    }
    for (int i = 1; i < MS_VCA_N; i++) for (int j = MS_VCA_N - 1; j >= i; j--) d[j] = (d[j] - d[j - 1]) / (X[j] - X[j - i]);      /* divided differences */
    for (int j = MS_VCA_N - 1; j >= 0; j--) { for (int i = MS_VCA_N - 1; i > 0; i--) p[i] = p[i - 1] - X[j] * p[i]; p[0] = d[j] - X[j] * p[0]; }      /* to powers of X */
    for (int i = 0; i < MS_VCA_N; i++) out[i] = (float)p[i];
}
static inline float ms_vca_open(const ms_machine_t *m, int rank, double br) {           /* small-signal gain at 5 V of envelope, early machines */
    float c[MS_VCA_N]; ms_vca_row(m, rank, br, MS_VCA_5V, c); return c[1] * m->Rf;
}
/* Up to `rows` rows of the two early tables, the machine in use first; returns what is left (0 = done). A row replaces the old one at once, so
 * a change of `br` spread over some blocks is a glide, never a jump. 4 rows per block are plenty. */
MS_COLD int ms_audio_build(ms_audio_t *t, int rows) {
    while (t->todo > 0 && rows-- > 0) {
        int i = MS_VCA_EARLY * MS_VCA_ROWS - t->todo, m = (i / MS_VCA_ROWS) ^ (t->m == MS_M10), j = i % MS_VCA_ROWS;
        ms_vca_row(&ms_machine[m], t->p.rank, t->p.br, j, t->tab[m][j]);
        t->todo--;
    }
    return t->todo;
}

/* ------------------------------------------------------------------------------------------------ set */
static inline ms_audio_p ms_audio_default(void) {               /* the early MS-20, one saw, everything else at rest */
    ms_audio_p p; memset(&p, 0, sizeof p);
    p.wave1 = MS_W1_SAW; p.vth2 = MS_VTH2; p.mix1 = 1.0f; p.drive = 1.0f; p.volume = 0.7f; p.bass_lock = 1; p.thump = 1.0f; p.level_hold = 1;
    p.br = 4.5f; p.temp = 27.0f; p.tol_gbw = p.tol_slew = p.tol_pw = p.tol_c35 = 1.0f;
    return p;
}
static inline float ms_audio_ok(float x, float lo, float hi, float neutral) { return ms_bad(x) ? neutral : ms_clamp(x, lo, hi); }
static inline int ms_audio_idx(int x, int n) { return x < 0 ? 0 : (x >= n ? n - 1 : x); }

static inline void ms_audio_derive(ms_audio_t *t) {             /* what follows the gliding values */
    const ms_machine_t *M = &ms_machine[t->m];
    float a = 1e4f * t->g[MS_AG_VOL], lo = M->Rw > 0.0f ? a / (1.0f + a * (1.0f / 2350.0f)) : a, tot = 11000.0f - a + lo, i = 1.0f / tot;        /* R119 | R65 | R43 1k */
    t->gout = lo * i * t->g[MS_AG_TRIM];
    t->h33 = t->c_out * (t->p.bass_lock && M->Rw > 0.0f ? 1.0f / 5759.36f : i);
}
static inline void ms_audio_sources(ms_audio_t *t) {            /* who is heard */
    const float e = 1e-6f; int u = 0, w1 = t->p.wave1, w2 = t->p.wave2;
#define MS_ON(i) (t->g[i] > e || t->gt[i] > e)
    if (MS_ON(MS_AG_V1)) u |= 1 << w1;                          /* the flags follow the order of the switches */
    if (MS_ON(MS_AG_V2)) u |= w2 == MS_W2_SAW ? MS_AU_SAW2 : (w2 == MS_W2_RING ? MS_AU_RING : MS_AU_PULSE2);
    if (MS_ON(MS_AG_SUB)) u |= MS_AU_SUB;
    if (MS_ON(MS_AG_NOISE)) u |= MS_AU_NOISE | (t->p.noise_color == MS_NOISE_PINK ? MS_AU_PINK : (t->p.noise_color == MS_NOISE_TRUE_PINK ? MS_AU_TRUE : 0));
    if (MS_ON(MS_AG_FB)) u |= MS_AU_FB;
#undef MS_ON
    if (t->p.noise_jacks) u |= MS_AU_PINK;
    if (u & (MS_AU_NOISE1 | MS_AU_NOISE | MS_AU_PINK)) u |= MS_AU_WHITE;
    if (u & (MS_AU_PULSE1 | MS_AU_RING)) u |= MS_AU_COMP1;      /* one comparator, two listeners */
    if (u & (MS_AU_PULSE2 | MS_AU_RING)) u |= MS_AU_COMP2;
    t->cold |= u & ~t->use; t->cold &= u; t->use = u;
}
MS_COLD void ms_audio_glide(ms_audio_t *t) {                    /* once per 44.1 kHz sample while a knob moves */
    if (--t->moving > 0) { for (int i = 0; i < MS_AG_N; i += 4) ms_mix4(t->g + i, t->g + i, t->gt + i, t->gk); }
    else { memcpy(t->g, t->gt, sizeof t->g); ms_audio_sources(t); }
    ms_audio_derive(t);
}

/* At most once per block; libm. Knobs glide (MS_AUDIO_GLIDE). A change of switch is as sudden as on the machine, without its click: the step
 * between the two waves dies away in 1 ms. */
MS_COLD void ms_audio_set(ms_audio_t *t, const ms_audio_p *q) {
    ms_audio_p p = *q; const ms_audio_p *o = &t->p;
    p.machine = ms_audio_idx(p.machine, MS_MACHINES); p.wave1 = ms_audio_idx(p.wave1, 4); p.wave2 = ms_audio_idx(p.wave2, 4);
    p.noise_color = ms_audio_idx(p.noise_color, 3);
    p.br = ms_audio_ok(p.br, 1.0f, 10.0f, 4.5f); p.drive = ms_audio_ok(p.drive, 0.0f, 10.0f, 1.0f); p.volume = ms_audio_ok(p.volume, 0.0f, 1.0f, 0.7f);
    p.rank = p.rank != 0; p.pw = ms_audio_ok(p.pw, 0.0f, 1.0f, 0.0f); p.fb = ms_audio_ok(p.fb, 0.0f, 1.0f, 0.0f);
    const ms_machine_t *M = &ms_machine[p.machine]; int ms10 = !M->mixer;
    int moved = t->fresh || p.machine != o->machine, w1 = moved || p.wave1 != o->wave1, w2 = moved || p.wave2 != o->wave2;
    if (!t->fresh) { if (moved) t->swap_out = 1; else t->swap |= w1 || w2 || p.noise_color != o->noise_color; }
    int other = t->fresh || p.br != o->br || p.rank != o->rank;
    if (other || (t->todo && moved)) t->todo = MS_VCA_EARLY * MS_VCA_ROWS;              /* or start again, with the machine now in use */
    if (other || moved || p.level_hold != o->level_hold)
        t->gt[MS_AG_TRIM] = p.machine == MS_M20L ? (p.level_hold ? 1.0f : powf(p.br / 4.5f, 0.82f))      /* its table is fixed: -3.0 to +2.5 dB */
                                                 : (p.level_hold ? ms_vca_open(M, 0, 4.5) / ms_vca_open(M, p.rank, p.br) : 1.0f);
    t->p = p; t->m = p.machine;

    const ms_source_t *a = &ms_src1[p.wave1], *b = &ms_src2[p.wave2], *n = &ms_src1[MS_W1_NOISE], *c = &ms_src1[MS_W1_PULSE];
    float x1 = ms_audio_ok(p.mix1, 0.0f, 1.0f, 0.0f), x2 = ms_audio_ok(p.mix2, 0.0f, 1.0f, 0.0f);
    float xs = ms_audio_ok(p.mix_sub, 0.0f, 1.0f, 0.0f), xn = ms_audio_ok(p.mix_noise, 0.0f, 1.0f, 0.0f);
    float *g = t->gt;
    if (!ms10) {
        g[MS_AG_V1] = ms_audio_lv(x1, a->Rs) * a->k; g[MS_AG_V2] = ms_audio_lv(x2, b->Rs) * b->k;
        g[MS_AG_SUB] = ms_audio_lv(xs, c->Rs) * c->k; g[MS_AG_NOISE] = ms_audio_lv(xn, n->Rs);
        g[MS_AG_FB] = p.fb; g[MS_AG_PW] = M->vpw * (1e6f * p.pw + 1e3f) / 1.001e6f;                                 /* VR9 1M, R12 1k */
    } else {                                                    /* extra pots: the curve of the MS-20's, up to the MS-10's own level */
        g[MS_AG_V1] = a->k10 * (p.mixer10 ? ms_audio_lv(x1, a->Rs) / ms_audio_lv(1.0f, a->Rs) : 1.0f); g[MS_AG_V2] = 0.0f;
        g[MS_AG_SUB] = c->k10 * ms_audio_lv(xs, c->Rs) / ms_audio_lv(1.0f, c->Rs); g[MS_AG_NOISE] = n->k10 * ms_audio_lv(xn, n->Rs) / ms_audio_lv(1.0f, n->Rs);
        g[MS_AG_FB] = p.fb > 0.0f ? 1e6f * p.fb / (1.0f + p.fb) / (4700.0f + 1e6f * (1.0f - p.fb)) : 0.0f;          /* VR8, R50 1M, R47 4.7k */
        g[MS_AG_PW] = p.pwm_jack ? 1.6912f * p.pw : M->vpw * p.pw;
    }
    g[MS_AG_PW] *= ms_audio_ok(p.tol_pw, 0.5f, 1.5f, 1.0f);
    g[MS_AG_PW2] = p.wave2 == MS_W2_NARROW ? ms_audio_ok(p.vth2, -4.0f, 4.0f, MS_VTH2) + ms_audio_ok(p.tol_vth2, -1.0f, 1.0f, 0.0f) : 0.0f;
    g[MS_AG_DRIVE] = p.drive; g[MS_AG_VOL] = p.volume; g[MS_AG_THUMP] = ms_audio_ok(p.thump, 0.0f, 1.0f, 1.0f);
    g[MS_AG_POLE] = p.machine == MS_M20L ? 1.0f : exp2f((ms10 ? -1.37186f : -1.51437f) * ms_audio_ok(p.bright, 0.0f, 1.0f, 0.0f));     /* 18 kHz over 6.955 or 6.301 */
    if (w1) t->g[MS_AG_V1] = g[MS_AG_V1];                       /* the unit changes with the wave: no glide */
    if (w2) { t->g[MS_AG_V2] = g[MS_AG_V2]; t->g[MS_AG_PW2] = g[MS_AG_PW2]; }
    if (moved) memcpy(t->g, g, sizeof t->g);
    int glide = 0; for (int i = 0; i < MS_AG_N; i++) glide |= t->g[i] != g[i];
    if (glide) t->moving = MS_AUDIO_GLIDE_N;

    float gbw = ms_audio_ok(p.tol_gbw, 0.5f, 2.0f, 1.0f), slew = ms_audio_ok(p.tol_slew, 0.2f, 3.0f, 1.0f);
    t->S = 1e6f * MS_DT2 * slew; t->K2 = 6.28318531f * 3.0f * gbw / slew; t->K1 = t->K2 * M->kpw;                   /* 4558: 1 V/us, 3 MHz */
    t->tri0 = ms10 ? MS_TRI_DC10 : MS_TRI_DC20;
    t->ik = (M->Ra + M->Rb) / M->Rb; t->Rf = M->Rf; t->c_out = MS_DT2 / M->Co; t->k35 = MS_DT2 / (M->Ce * ms_audio_ok(p.tol_c35, 0.3f, 3.0f, 1.0f));
    t->x_veg = 0.0021f * (ms_audio_ok(p.temp, -20.0f, 100.0f, 27.0f) - 27.0f);
    /* INITIAL GAIN through D22 | D9 | D15: 0.5 V in the diode, base at 0.55 V, base resistor without R125 */
    t->i_a = (M->Rp[p.rank] + 1e6f / 11.0f) / (M->Rp[p.rank] * MS_VCA_VB); t->i_b = 0.5f * t->i_a + 0.55f * (t->i_a - 1.1f);
    t->tau1 = 2.0f * MS_FS2 / (6.28318531f * 3e6f * gbw); t->tau0 = 2.0f * MS_FS2 * M->Rf * M->Cf + t->tau1;       /* C34; and the 4558 at its noise gain */
    t->g0 = MS_FS2 / (6.28318531f * 3e6f * gbw);
    t->gk = 1.0f - expf(-MS_DT / MS_AUDIO_GLIDE);
    if (!t->moving) memcpy(t->g, g, sizeof t->g);
    t->fresh = 0; ms_audio_sources(t); ms_audio_derive(t);
}
/* p = 0: defaults. Builds the two early tables: call it outside the audio thread */
MS_COLD void ms_audio_init(ms_audio_t *t, const ms_audio_p *p) {
    ms_audio_p d = ms_audio_default(); memset(t, 0, sizeof *t);
    t->fresh = 1; t->vel = 1.0f; t->rng.s = 0x2545F491u; t->c1.v = t->c2.v = t->sub.v = t->to = MS_RAIL; t->cold = MS_AU_SUB;
    for (int k = 0; k <= 128; k++) {                            /* one diode drop: y + n VT ln(1 + y / (100k Is)) = u */
        double u = k * 0.025, y = u > 0.4 ? u - 0.4 : u * 1e-3;
        for (int n = 0; n < 40; n++) { double f = y + 0.0452892 * log1p(y / 2.52e-4) - u; y -= f / (1.0 + 0.0452892 / (y + 2.52e-4)); if (y < 0.0) y = 0.0; }
        t->fold[k] = (float)y;
    }
    ms_audio_set(t, p ? p : &d);
    ms_audio_build(t, t->todo);
}

/* ------------------------------------------------------------------------------------------------ comparators
 * A 4558 without feedback is an integrator: dv/dt = S tanh(x), x = K (threshold - saw), held by the rails. On a straight ramp x grows by kx per
 * sample and v moves by S / kx times the change of ln cosh x: exact. The sample is cut where something happens (reset, rail, x = 0) and,
 * around x = 0, every half unit of x or so. Output = the exact wave under a triangular window of two samples: that is the anti-aliasing. */
static inline float ms_lncosh(float x) {                        /* absolute error 6e-5 to |x| = 4, 3e-4 above */
    float a = fabsf(x); if (a > 4.0f) return a - 0.693147181f;
    float q = a * a;
    return q * (0.5f + q * (0.13130762f + q * 0.0048413146f)) / (1.0f + q * (0.429167622f + q * (0.0370645895f + q * 0.000298895744f)));
}
static inline float ms_lncosh_inv(float l) {                    /* x >= 0 */
    if (l > 4.0f) return l + 0.693147181f;
    if (l < 0.02f) { l = ms_max(l, 0.0f); return sqrtf(2.0f * l) * (1.0f + l * (1.0f / 6.0f)); }
    float e = ms_exp(l); return ms_ln(e + sqrtf(e * e - 1.0f));
}
#define MS_GATE_V 8.1f              /* a 4011 flips at 7.5 V, behind the 0.6 V of D1, D8 */

/* wave: the volts are wanted. gate: the instants are wanted */
MS_COLD float ms_comp_move(ms_comp_t *s, const ms_ramp_t *r, float vth, float K, float S, int wave, int gate) {
    float kx = ms_max(K * r->pp * r->dph, 1e-3f), ik = 1.0f / kx, sk = S * ik, is = 1.0f / sk, dx = 0.5f + 0.1f * kx;
    float x0 = K * (vth - r->top), x = x0 + K * r->pp * r->ph, v = s->v, t = 0.0f, I = 0.0f, A = 0.0f, ev[2]; int n = 0;
    if (r->tr <= 1.0f) {
        if (MS_UNLIKELY(r->ph_tr < r->ph)) ev[n++] = r->tr * (1.0f - r->ph) / (1.0f - r->ph + r->ph_tr);      /* own reset, then sync */
        ev[n++] = r->tr;
    }
    for (int j = 0; j <= n; j++) {
        float te = j < n ? ev[j] : 1.0f;
        if (j) x = x0;
        for (int guard = 0; guard < 64 && te - t > 1e-6f; guard++) {
            float h = te - t, xe = x + kx * h;
            if (v >= MS_RAIL && x >= 0.0f) { I += MS_RAIL * h; A += MS_RAIL * h * (t + 0.5f * h); break; }
            if (v <= -MS_RAIL && x < 0.0f) {                    /* waits for the saw to cross */
                if (xe > 0.0f) { xe = 0.0f; h = -x * ik; }
                I -= MS_RAIL * h; A -= MS_RAIL * h * (t + 0.5f * h); t += h; x = xe; continue;
            }
            float to = x < -4.0f ? -4.0f : (x < 0.0f ? ms_min(x + dx, 0.0f) : (x < 4.0f ? x + dx : xe));
            if (xe > to) { xe = to; h = (xe - x) * ik; }
            float l0 = ms_lncosh(x), w = v + sk * (ms_lncosh(xe) - l0);
            if (w > MS_RAIL || w < -MS_RAIL) {
                float z = ms_lncosh_inv(l0 + ((w > 0.0f ? MS_RAIL : -MS_RAIL) - v) * is);
                w = w > 0.0f ? MS_RAIL : -MS_RAIL; xe = ms_clamp(x < 0.0f ? -z : z, x, xe); h = (xe - x) * ik;
            }
            if (gate && (w > MS_GATE_V) != (v > MS_GATE_V)) {
                float z = ms_lncosh_inv(l0 + (MS_GATE_V - v) * is); z = ((x < 0.0f ? -z : z) - x) * ik;
                if (s->nt < 4) { s->tt[s->nt++] = t + ms_clamp(z, 0.0f, h); s->hi ^= 1; }
            }
            if (wave) {                                         /* Simpson; exact on the straight parts */
                float m = v + sk * (ms_lncosh(x + 0.5f * kx * h) - l0), q = h * (1.0f / 6.0f), a = q * v, b = 4.0f * q * m, c = q * w;
                I += a + b + c; A += a * t + b * (t + 0.5f * h) + c * (t + h);
            }
            v = w; x = xe; t += h;
        }
        t = te;
    }
    float y = s->a + I - A; s->v = v; s->a = A;
    return y;
}
static inline float ms_comp_tick(ms_comp_t *s, const ms_ramp_t *r, float vth, float K, float S, int wave, int gate) {
    float d = vth - r->top + r->pp * r->ph;
    if (MS_LIKELY((r->tr > 1.0f) & (((s->v >= MS_RAIL) & (d >= 0.0f)) | ((s->v <= -MS_RAIL) & (d + r->pp * r->dph <= 0.0f))))) {
        float a = 0.5f * s->v, y = s->a + a; s->a = a; return y;
    }
    return ms_comp_move(s, r, vth, K, S, wave, gate);
}
/* Two samples of delay, and the treble that the triangular window takes (0.4 dB at 10 kHz) given back */
static inline float ms_comp_out(ms_comp_t *s, float y) {
    float o = (7.0f / 6.0f) * s->y2 - (1.0f / 12.0f) * (s->y1 + s->y3);
    s->y3 = s->y2; s->y2 = s->y1; s->y1 = y;
    return o;
}
MS_COLD void ms_comp_start(ms_comp_t *s, const ms_ramp_t *r, float vth) {               /* as if it had always been running */
    s->v = vth - r->top + r->pp * r->ph >= 0.0f ? MS_RAIL : -MS_RAIL; s->a = 0.5f * s->v; s->y1 = s->y2 = s->y3 = s->v; s->hi = s->v > 0.0f; s->nt = 0;
}

/* ------------------------------------------------------------------------------------------------ sources */
/* IC1: four NANDs make an XOR. Fast gates, so its edges are steps at the instants found above */
static inline float ms_audio_ring(ms_audio_t *t) {
    ms_comp_t *a = &t->c1, *b = &t->c2; int now = a->hi ^ b->hi;
    if (MS_UNLIKELY(a->nt | b->nt)) {
        int i = 0, j = 0, q = now ^ ((a->nt + b->nt) & 1);      /* level at the start of the sample */
        while (i < a->nt || j < b->nt) {
            float x = j >= b->nt || (i < a->nt && a->tt[i] <= b->tt[j]) ? a->tt[i++] : b->tt[j++];
            q ^= 1; ms_edge(&t->ring, q ? 1.0f : -1.0f, 1.0f - x);
        }
        a->nt = b->nt = 0;
    }
    return ms_edge_out(&t->ring, (float)now);
}
static inline float ms_audio_fold(const ms_audio_t *t, float v) {           /* D2 or D3: the saw without its sign, less one diode drop */
    float u = ms_min(fabsf(v) * 40.0f, 127.99f); int k = (int)u;
    return t->fold[k] + (u - (float)k) * (t->fold[k + 1] - t->fold[k]);
}
static inline float ms_audio_tri(ms_audio_t *t, const ms_ramp_t *r) {
    float y;
    if (MS_LIKELY(r->tr > 1.0f)) y = ms_audio_fold(t, r->top - r->pp * (r->ph + 0.5f * r->dph));
    else {
        float a = r->tr, p = ms_min(r->ph + 0.5f * r->dph * a, 1.0f);
        y = a * ms_audio_fold(t, r->top - r->pp * p) + (1.0f - a) * ms_audio_fold(t, r->top - r->pp * 0.5f * r->dph * (1.0f - a));
    }
    float o = t->d2; t->d2 = t->d1; t->d1 = y;
    return t->tri0 - o;
}
static inline void ms_lin_piece(float *v, float to, float S, float t, float h, float *I, float *A) {       /* straight to a rail, then rest */
    float d = to - *v, w = fabsf(d) / S, e = ms_min(w, h), s = d < 0.0f ? -S : S, a = *v * e + 0.5f * s * e * e;
    *I += a; *A += a * t + e * e * (0.5f * *v + (1.0f / 3.0f) * s * e);
    if (w <= h) { float b = to * (h - e); *I += b; *A += b * (t + 0.5f * (h + e)); *v = to; } else *v += s * e;
}
static inline float ms_audio_sub(ms_audio_t *t, const ms_ramp_t *r) {       /* a flip-flop on VCO 1's reset, through a slewing 4558 */
    ms_comp_t *s = &t->sub;
    if (MS_LIKELY((r->tr > 1.0f) & (s->v == t->to))) { float a = 0.5f * s->v, y = s->a + a; s->a = a; return ms_comp_out(s, y); }
    float I = 0.0f, A = 0.0f, h = 0.0f;
    if (r->tr <= 1.0f) { h = r->tr; ms_lin_piece(&s->v, t->to, t->S, 0.0f, h, &I, &A); t->to = -t->to; }
    ms_lin_piece(&s->v, t->to, t->S, h, 1.0f - h, &I, &A);
    float y = s->a + I - A; s->a = A;
    return ms_comp_out(s, y);
}
/* White: 4.5 mV per root Hz from 25 Hz (C6) to 21 kHz (C7 with TR3), 0.66 V rms, 5 Vpp. Pink: IC4b, one pole at 33 Hz, 0.79 V rms */
static inline void ms_audio_hiss(ms_audio_t *t, int use) {
    uint32_t r = ms_rand(&t->rng);
    float n = (float)((int32_t)(r & 65535u) + (int32_t)(r >> 16) - 65535) * 3.555e-5f;
    float w = (n - t->n_s) * 0.482f, y = w + t->n_s; t->n_s = y + w;
    t->n_lo += 1.78e-3f * (y - t->n_lo); t->white = y - t->n_lo;
    if (use & MS_AU_PINK) t->pink += 2.344e-3f * (-32.35f * t->white - t->pink);       /* R35 6.8k, R28 220k, C2 22n */
}
static inline float ms_audio_true_pink(ms_audio_t *t) {         /* 3 dB per octave within 0.1 dB from 20 Hz to 20 kHz; 0.79 V rms, as the other pink */
    static const float a[4] = { 0.00153184f, 0.0116589f, 0.0729098f, 0.393101f };       /* 21.5, 165, 1063, 7010 Hz */
    float *k = t->pk, x = t->white;
    ms_v4 v = ms_ld4(k); v += ms_ld4(a) * (x - v); ms_st4(k, v);
    return 14.4462f * v[0] + 3.28074f * v[1] + 1.27730f * v[2] + 0.569598f * v[3] + 0.191118f * x;
}
MS_COLD void ms_audio_start(ms_audio_t *t, const ms_ramp_t *r1, const ms_ramp_t *r2) {  /* sources that come back */
    int c = t->cold; t->cold = 0;
    if (c & MS_AU_COMP1) ms_comp_start(&t->c1, r1, t->vth1);
    if ((c & MS_AU_COMP2) && r2) ms_comp_start(&t->c2, r2, t->vth2);
    if (c & MS_AU_PULSE1) t->c1.y1 = t->c1.y2 = t->c1.y3 = t->c1.v;                     /* the comparator itself may have been running for RING */
    if (c & MS_AU_PULSE2) t->c2.y1 = t->c2.y2 = t->c2.y3 = t->c2.v;
    if (c & MS_AU_RING) {
        ms_edge_t *s = &t->ring; t->c1.hi = t->c1.v > MS_GATE_V; t->c2.hi = t->c2.v > MS_GATE_V; t->c1.nt = t->c2.nt = 0;
        s->a[0] = s->a[1] = s->a[2] = s->y1 = s->y2 = (float)(t->c1.hi ^ t->c2.hi); s->a[3] = 0.0f;
    }
    if (c & MS_AU_TRI) t->d1 = t->d2 = ms_audio_fold(t, r1->top - r1->pp * r1->ph);
    if (c & MS_AU_SUB) { ms_comp_t *s = &t->sub; s->v = t->to; s->a = 0.5f * s->v; s->y1 = s->y2 = s->y3 = s->v; }
}

/* ------------------------------------------------------------------------------------------------ per sample */
/* Once per 44.1 kHz sample, before the two halves */
static inline void ms_audio_control(ms_audio_t *t, const ms_audio_in *in) {
    if (MS_UNLIKELY(t->moving)) ms_audio_glide(t);
    float env = in->env, gain = in->gain, vel = in->vel, pwm = in->pwm;
    if (MS_UNLIKELY(ms_bad(env + gain + vel + pwm))) {
        env = ms_bad(env) ? 0.0f : env; gain = ms_bad(gain) ? 0.0f : gain; vel = ms_bad(vel) ? 1.0f : vel; pwm = ms_bad(pwm) ? 0.0f : pwm;
    }

    pwm = ms_clamp(pwm, -15.0f, 15.0f);
    t->vth1 = ms_clamp(MS_UNLIKELY(t->m == MS_M10 && t->p.pwm_jack) ? t->g[MS_AG_PW] * pwm : t->g[MS_AG_PW] + pwm, -8.0f, 8.0f);
    t->vth2 = t->g[MS_AG_PW2];

    vel = ms_clamp(vel, 0.0f, 1.0f);
    if (t->shut) t->vel = vel; else t->vel += 7.5e-3f * (vel - t->vel);                 /* 3 ms, or at once if nothing sounds */
    if (env > 0.5f) env = 0.5f + (env - 0.5f) * t->vel;
    if (gain > 0.0f) env = ms_max(env, t->i_a * gain - t->i_b);                         /* a diode: the higher one wins */

    float u = ms_min(env + t->x_veg - 1.1f * t->v35, 6.999f), *c = t->c, gs;           /* C35 lifts the emitter */
    int later = t->m == MS_M20L;
    t->shut = u < 0.25f;
    if (t->shut) { for (int i = 0; i < 12; i++) c[i] = 0.0f; gs = 0.0f; }
    else {
        float q = ms_vca_row_at(u); int k = (int)q; float f = q - (float)k; const float *a, *b;
        if (!later) { a = t->tab[t->m][k]; b = a + MS_VCA_N; }
        else { a = ms_vca2_table[k]; b = a + 13; ms_mix4(c + 8, a + 8, b + 8, f); }
        ms_mix4(c, a, b, f); ms_mix4(c + 4, a + 4, b + 4, f);
        gs = later ? a[12] + f * (b[12] - a[12]) : c[1] * t->ik;
        c[0] *= t->g[MS_AG_THUMP];
    }
    if (later) { t->i0 = gs * (1.08f * MS_VT); t->v35z = t->v35; t->ez = ms_exp(ms_min(t->v35 * (-1.0f / (1.08f * MS_VT)), 4.0f)); }
    /* C34 with R118, plus the 4558 at a noise gain of 1 + R118 / source. T = 2 fs tau; G = g / (1 + g), g = tan(1 / T) */
    float T = ms_max((t->tau0 + t->tau1 * t->Rf * gs) * t->g[MS_AG_POLE], 0.714f), T2 = 15.0f * T * T, q = T2 - 1.0f;
    t->G = q / (T * (T2 - 6.0f) + q);
}

/* What a cable from PHONES brings to EXT SIG IN: volts at J13, or at pin 3 on the MS-10. Volume 10, whatever the knob says */
static inline float ms_audio_feedback(const ms_audio_t *t) {
    if (t->m != MS_M10) return ms_clamp(-3.7687f * t->u, -MS_RAIL, MS_RAIL) * t->g[MS_AG_FB];              /* 0.656 x R41 27k / R42 4.7k, KLM-128 */
    return ms_clamp(-0.909091f * t->u * t->g[MS_AG_FB], -MS_RAIL, MS_RAIL) * (47.0f / 4747.0f);            /* R56 4.7k, R59 47 */
}

/* First of three calls per 88.2 kHz sample. r1, r2: the VCOs (r2 may be 0 on the MS-10). ext: volts at EXT SIG IN (J13), or for the MS-10
 * volts that the input amplifier brings to pin 3. Returns volts at node 13 (the mixer inverts), or at pin 3. */
static inline float ms_audio_mix(ms_audio_t *t, const ms_ramp_t *r1, const ms_ramp_t *r2, float ext) {
    int use = t->use; const float *g = t->g; float v = 0.0f, s = 0.0f;
    if (MS_UNLIKELY(t->cold)) ms_audio_start(t, r1, r2);
    if (use & MS_AU_COMP1) {                                    /* RING listens to VCO 1's comparator, whatever SW-1 says */
        float y = ms_comp_tick(&t->c1, r1, t->vth1, t->K1, t->S, use & MS_AU_PULSE1, use & MS_AU_RING);
        if (use & MS_AU_PULSE1) v = g[MS_AG_V1] * ms_comp_out(&t->c1, y);
    }
    if (use & MS_AU_COMP2) {
        float y = ms_comp_tick(&t->c2, r2, t->vth2, t->K2, t->S, use & MS_AU_PULSE2, use & MS_AU_RING);
        if (use & MS_AU_PULSE2) v += g[MS_AG_V2] * ms_comp_out(&t->c2, y);
        else v += g[MS_AG_V2] * (ms_audio_ring(t) - MS_RING_DC);
    }
    if (use & MS_AU_WHITE) {
        ms_audio_hiss(t, use);
        if (use & MS_AU_NOISE1) v += g[MS_AG_V1] * t->white;
        if (use & MS_AU_NOISE) v += g[MS_AG_NOISE] * (use & MS_AU_TRUE ? ms_audio_true_pink(t) : (t->p.noise_color ? t->pink : t->white));
    }
    if (use & MS_AU_SAW1) v += g[MS_AG_V1] * r1->saw;
    if (use & MS_AU_TRI) v += g[MS_AG_V1] * ms_audio_tri(t, r1);
    if (use & MS_AU_SAW2) v += g[MS_AG_V2] * r2->saw;
    if (use & MS_AU_SUB) v += g[MS_AG_SUB] * ms_audio_sub(t, r1);
    if (use & MS_AU_FB) s = ms_audio_feedback(t);
    if (MS_UNLIKELY(t->swap)) { t->swap = 0; t->off += t->last - v; }
    t->last = v;
    if (MS_UNLIKELY(t->off != 0.0f)) { v += t->off; t->off *= 0.9887f; if (fabsf(t->off) < 1e-7f) t->off = 0.0f; }       /* 1 ms */
    if (MS_UNLIKELY(ms_bad(ext))) ext = 0.0f;
    if (MS_LIKELY(t->m != MS_M10)) return ms_clamp((v + ext + s) * -g[MS_AG_DRIVE], -MS_RAIL, MS_RAIL);
    return ms_clamp(v * g[MS_AG_DRIVE], -0.133664f, 0.133664f) + ext + s;
}

/* Second call: node 18 (node 10 on the MS-10) in volts, straight from the low-pass of the same machine -> output of IC11b | IC7b | IC5 in volts */
static inline float ms_audio_vca(ms_audio_t *t, float v18) {
    const float *c = t->c; float i, a, w, y;
    if (MS_UNLIKELY(ms_bad(v18))) v18 = 0.0f;
    if (t->m != MS_M20L) {                                      /* one transistor, a resistor bent to one side */
        float x = ms_clamp(v18 - t->v35 * t->ik, -1.0f, 1.0f), x2 = x * x;              /* the low-pass gives 0.65 V at most */
        i = c[0] + x2 * (c[2] + x2 * (c[4] + x2 * c[6])) + x * (c[1] + x2 * (c[3] + x2 * (c[5] + x2 * c[7])));
        i -= t->v6 * t->ik * 2.0f * c[2] * x + t->v35 * 1e-5f;                          /* what the 4558 leaves on its input; R120 */
        a = ms_clamp(-t->Rf * i, -MS_RAIL, MS_RAIL);
    } else {                                                    /* Q3 and Q4, a differential pair upside down: a ceiling on both sides */
        float x = ms_clamp(v18, -3.0f, 13.5f) * (1.0f / (16.0f * 5.0f * MS_VT)); x *= 1.0f / sqrtf(1.0f + x * x);
        float x2 = x * x, e = t->ez * (1.0f + (t->v35z - t->v35) * (1.0f / (1.08f * MS_VT)));
        i = c[0] + x2 * (c[2] + x2 * (c[4] + x2 * (c[6] + x2 * (c[8] + x2 * c[10])))) + x * (c[1] + x2 * (c[3] + x2 * (c[5] + x2 * (c[7] + x2 * (c[9] + x2 * c[11])))));
        i = (t->i0 + i) * e - t->i0 - i * t->v6 * (1.0f / (1.08f * MS_VT)) - t->v35 * 1e-5f;       /* C8 at the emitters, IC5's input, R40 */
        w = (i - t->s9) * 5.9945e-3f; a = w + t->s9; t->s9 = a + w;                     /* C9 with R41 and R42: 169.3 Hz */
        a = ms_clamp(-5e4f * (i + a), -MS_RAIL, MS_RAIL);       /* reached only when C8 recharges after a large slow swing */
    }
    t->v35 += i * t->k35;
    w = (a - t->s) * t->G; y = w + t->s; t->s = y + w;
    t->v6 = (t->y1 - y) * t->g0; t->y1 = y;
    return y;
}

/* Third call: output of the VCA amplifier -> SIGNAL OUT, volts */
static inline float ms_audio_out(ms_audio_t *t, float y) {
    t->c33 += t->h33 * (y - t->c33); t->u = y - t->c33;
    float o = t->u * t->gout;
    if (MS_UNLIKELY(t->swap_out)) { t->swap_out = 0; t->off_out = t->out - o; }          /* another machine: no step at the output */
    t->out = o;
    if (MS_UNLIKELY(t->off_out != 0.0f)) { o += t->off_out; t->off_out *= 0.9977f; if (fabsf(t->off_out) < 1e-7f) t->off_out = 0.0f; }     /* 5 ms */
    return o;
}
/* Another board: the capacitors of its VCA and output (C35, C34, C33) have never seen the charge of the first one. For the engine, which fades out before
 * it changes boards. Without this, C8 of the later MS-20 left volts on C35 of the early one, and its VCA stayed shut for a third of a second */
static inline void ms_audio_discharge(ms_audio_t *t) {
    t->v35 = t->v6 = t->s = t->s9 = t->y1 = t->c33 = t->u = t->out = t->off_out = 0.0f; t->swap_out = 0;
}
/* 1 = shut, and the last note has left C33: the engine may stop calling this section until the envelope moves again */
static inline int ms_audio_rest(const ms_audio_t *t) { return t->shut && fabsf(t->u) < 1e-4f && t->off_out == 0.0f; }

#endif
