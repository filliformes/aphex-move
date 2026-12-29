/* ms_control.h - the slow half of the MS-20 (KLM-127, KLM-128) and MS-10: triggers, EG1, EG2, modulation generator, sample and
 * hold, MVCA, wheel. Author: Filliformes. License: MIT.
 * Recipe, sources and doubts: docs/circuits/control.md. One tick per 44.1 kHz sample, everything in volts.
 *
 *   ms_control_p p; ms_control_default(&p); ... p.e2_attack = ms_ctl_ohm_attack(0.2f); ...
 *   ms_control_t t; ms_control_init(&t); ms_control_set(&t, &p);           set: again when a parameter moved, at most once per block
 *   ms_control_tick(&t, &in, &out);                                        per sample
 *   ms_control_snap(&t);                                                   after a preset load, or on waking from sleep: ends the glides
 *
 * Where the parts are (MS-20 numbers; MS-10 numbers in the recipe, section 5)
 *   ms_control_tick, key     R141 R88 R87 IC13a, R85 C17 R84 R83 IC13b (8.4 ms and hysteresis)
 *                    EG2     J27 Q22; one-shot C43 R191 R192 D28; HOLD VR34 C42 D30; IC23 logic; IC22 switches; VR33 R180 R179, VR32 R178,
 *                            VR30 into C40; end of attack Q21 R181 R176 R182; IC21 (node 23), IC20 (nodes 24, 25)
 *                    EG1     J20 Q20; DELAY VR27 R194 C39; IC19; VR28, VR29 R159 R160 into C38; IC18 (nodes 27, 28)
 *                    MG      IC14 C22, IC15 R149 R150, Q17 Q18 R151 R153, D14 R145 R146
 *                    S&H     R4 F1 C1, IC1, clock comparator IC2b R38 R13 R8 R6 R9
 *                    MVCA    R22 R25 D2 TR1 R26 R27, photocoupler, IC3
 *   ms_control_set           every pot above, SUSTAIN VR31 R169 R168, FREQ VR25 R147 R148, WAVE FORM VR26 R154, wheel;
 *                            MS-10: R124, D15 D16 VR17 R116 C34
 *   ms_ctl_vcf_octaves       R161 R78 R79 R91 R76 R95 R97, VR17 VR18 VR23 VR24, IC12: until the filter section has its own
 *
 * The outputs are the voltages at the nodes, without the load of what is plugged in: with both filter knobs connected node 24 gives
 * 0.980 of itself, the pitch output 0.993, the triangle into T.EXT 0.990. The next section owns these factors. */
#ifndef MS_CONTROL_H
#define MS_CONTROL_H

#include "ms_common.h"

#define MS_CTL_PEAK      5.27       /* V at C40 where Q21 ends the attack */
#define MS_CTL_VT1       1.55       /* V: under this the P switch of a 4007 has no gate voltage left */
#define MS_CTL_KP        0.55e-3    /* A/V2, the same switch */
#define MS_CTL_C40       6.8e-6     /* EG2 */
#define MS_CTL_C42       10.0e-6    /* HOLD */
#define MS_CTL_C39       6.8e-6     /* DELAY */
#define MS_CTL_C38       3.3e-6     /* EG1 */
#define MS_CTL_TRI       2.70       /* V, triangle: 13.5 x R149/R150 */
#define MS_CTL_PULSE     4.96f      /* V, pulse: (13.5 - D14) x R146/(R145+R146) */
#define MS_CTL_VON       8.02       /* V at C42 or C39 where two inverters with 1M and 10M around them switch (IC23, IC19), rising */
#define MS_CTL_VOFF      6.98       /* falling */
#define MS_CTL_SH_OPEN   4.69f      /* V at the S&H clock with nothing plugged in: R13/(R38+R13) x 15. It follows its input */
#define MS_CTL_VCA_SHUT  0.55       /* V at node 23 under which the VCA is silent (audio section) */
#define MS_CTL_GLIDE     882        /* samples: 20 ms for what a host step would make jump (Sustain, decay share, wheel) */

typedef struct {
    int   ms10;             /* 1 = MS-10: R124 in the release, diode MG, and the pitch EG knob gets node 24 (no EG1 on that machine) */
    int   key_delay;        /* 1 = the machine's dead times: 8.4 ms (key detector), then 7.07 ms more for EG2 (one-shot). 0 = none */
    int   one_shot;         /* 1 = only the 7.07 ms before each EG2 attack (C43), when the keys already come late from ms_keys_p.real_timing. key_delay includes it */
    int   single_trigger;   /* 1 = the machine: legato gives no new trigger, `new_key` is ignored. 0 = every `new_key` starts again */
    /* EG2. Pots in ohm, 0 .. 2M or 1M on the panel, 0 .. 5M accepted; see ms_ctl_ohm_*() for seconds */
    float e2_attack, e2_decay, e2_release, e2_hold;
    float e2_sustain;       /* 0 .. 1 */
    int   comfort_sustain;  /* 0 = the pot VR31: 0 .. 4.93 V, silent under about 0.11. 1 = 0.55 + 4.38 x value, held level = 20 log(value) */
    /* EG1, ohm, 0 .. 2M on the panel */
    float e1_delay, e1_attack, e1_release;
    /* modulation generator */
    float mg_freq;          /* travel of FREQ, 0 .. 1; -0.005 .. 2.2 accepted (slower and faster than the panel). ms_ctl_mg_travel(Hz) */
    float mg_shape;         /* WAVE FORM: share of the cycle that falls. 0 rising saw, 0.5 triangle, 1 falling saw */
    float mg_pulse;         /* < 0 = the machine: the pulse is high while the triangle falls. 0.01 .. 0.99 = its own high share, from the top */
    /* sample and hold */
    float sh_rate;          /* Hz, internal clock (not on the machine), 0.01 .. 100. 0 = the clock jack `sh_clock` */
    float sh_width;         /* s, how long the internal clock follows the input; 0.0005 = the fast edge of the MG at 20 Hz, 7 time constants */
    float sh_smooth;        /* s, 0 .. 0.05: a capacitor behind R7. The hold itself stays exact (not on the machine) */
    /* MVCA and wheel */
    int   mvca_open;        /* 1 = nothing in the control jack: EG1 OUT drives it. 0 = `mvca_ctl` */
    float wheel;            /* -1 .. 1; exactly 0 V within +-0.03, +-5 V at the ends */
    /* this unit. Factors: 1 = nominal. Spread, rms: recipe section 8. C40 is common to the first three (12 % of their 16 to 18 %) */
    float tol_e2_attack, tol_e2_decay, tol_e2_release, tol_e2_hold;      /* 0.18, 0.16, 0.16, 0.24 */
    float tol_e1_delay, tol_e1_attack, tol_e1_release;                   /* 0.24, 0.16, 0.16; C38 common to the last two */
    float tol_oneshot;      /* 0.72 .. 1.32 */
    float tol_sustain;      /* 0.036 */
    float tol_mg_rate;      /* 0.13 */
    float peak_offset;      /* V, 0 = nominal, 0.19 rms; -3.4 mV/K */
    float mg_offset;        /* V, op-amp offset of IC14, +-0.005: only the lean at the slowest rates */
} ms_control_p;

typedef struct {
    int   key;              /* key contact: 1 while any key is down */
    int   new_key;          /* 1 for one sample at each new note, legato or not */
    int   gate1;            /* EG1 TRIG IN (J20) closed: EG1 only, no key detector in the way */
    int   gate12;           /* EXT TRIG IN (J27) closed, or the momentary switch: both */
    int   plug1;            /* 1 = a plug in J20: its switch takes EG1 off the keyboard and off J27, only gate1 drives it. For J27 pass key = 0 */
    float sh_in;            /* V, J2 */
    float sh_clock;         /* V, J5; MS_CTL_SH_OPEN when open. Follows above 1.36 V */
    float mvca_in;          /* V, J10 */
    float mvca_ctl;         /* V, J15 */
} ms_control_in;

typedef struct {
    float n23;              /* V, EG2 to the VCA: 0 .. 5.41 */
    float n24;              /* V, EG2 to the filters: E minus the Sustain wiper. -4.93 .. 5.4, 0 while held */
    float n25;              /* V, its inverse */
    float eg_pitch;         /* V, what EG1/EXT of the pitch gets: -5 .. 0 (MS-10: node 24) */
    float eg1;              /* V, EG1 OUT: 0 .. 5 */
    float eg1_rev;          /* V, REV OUT: 5 .. 0 */
    float tri;              /* V, +-2.70 */
    float pulse;            /* V, 0 or 4.96 */
    float sh;               /* V */
    float mvca;             /* V, mvca_in x mvca_gain */
    float mvca_gain;        /* 1 at a control of 5 V */
    float wheel;            /* V, -5 .. 5 */
    int   trig;             /* TRIG OUT: a key or EXT TRIG IN (after the key detector) */
    int   gate2, gate1;     /* EG2 not in release (Hold included); EG1 open */
    int   rest;             /* 1 = no key, no gate, C40 and C38 within 1 mV of rest: the engine may stop calling the tick */
} ms_control_out;

typedef struct { double c0, a, b; } ms_ctl_psw;     /* a P switch of the 4007 that charges a capacitor */

enum { MS_CTL_REL, MS_CTL_ATT, MS_CTL_DEC };

typedef struct {
    /* slow states: in float the longest EG1 release would stop at 9.86 V */
    double E, H, F, D, tri;                     /* C40, C42, C38 (10 V at rest, 0 open), C39, C22 */
    double S, share, wheel, gS, gshare, gwheel; /* gliding, and their step per sample */
    double tS, tshare, twheel;                  /* where they go */
    ms_ctl_psw att, rel;
    double peak, kd, kr, kh, Ht, kdis, kon, koff, Vt, w, ka;
    double df, dr, pl_fall, pl_rise;
    float k, kk;                                /* C17 and its coefficient */
    float sh, shs, ksh, ksm, gm, target, ctl;
    uint32_t sh_ph, sh_inc, sh_wid;
    int glide, fresh, os, n_os, stage, det, tr2, gate, gate1, hi, ph;
    int key_delay, one_shot, retrig, ms10, sh_int, mvca_open;
} ms_control_t;

/* ---- knob side, libm allowed ------------------------------------------------------------------------------------------------ */

static inline double ms_ctl_lim(float x, double lo, double hi) { return ms_bad(x) || x < lo ? lo : (x > hi ? hi : x); }
static inline double ms_ctl_par(double a, double b) { return a * b / (a + b); }
static inline double ms_ctl_kexp(double R, double C) { return -expm1(-1.0 / ((double)MS_FS * R * C)); }      /* exact step of an RC */

/* P switch (IC22 pins 11/12/10, IC19): its gate sits at 0 V, so it lives on the capacitor's own voltage. Overdrive ov, current
 * (A - ov)/R with ov = (sqrt(q0 + rk^2 u^2) - 1)/rk: constant under 1.55 V, then an exponential. Folded into v + c0 - sqrt(a + b u^2). */
static inline void ms_ctl_psw_set(ms_ctl_psw *p, double top, double R, double C) {
    double rk = R * MS_CTL_KP, A = top - MS_CTL_VT1, g = 1.0 / ((double)MS_FS * R * C), c = g / rk;
    p->c0 = g * A + c; p->a = c * c * (1.0 + 2.0 * rk * A); p->b = g * g;
}
static inline double ms_ctl_psw_step(const ms_ctl_psw *p, double v) {
    double u = v > MS_CTL_VT1 ? v - MS_CTL_VT1 : 0.0;
    return v + p->c0 - sqrt(p->a + p->b * u * u);
}
/* seconds from 0 V to `to` through that switch */
static inline double ms_ctl_psw_seconds(double top, double R, double C, double to) {
    double rk = R * MS_CTL_KP, A = top - MS_CTL_VT1, q0 = 1.0 + 2.0 * rk * A, h = (to - MS_CTL_VT1) / 16.0, s = 0.0;
    for (int i = 0; i <= 16; i++) {
        double u = rk * h * i, y = 1.0 / (A - (sqrt(q0 + u * u) - 1.0) / rk);
        s += y * (i == 0 || i == 16 ? 1.0 : (i & 1 ? 4.0 : 2.0)); if (i == 0) s += 3.0 * MS_CTL_VT1 / h * y;
    }
    return R * C * s * h / 3.0;
}
static inline double ms_ctl_peak(double ra) { return MS_CTL_PEAK + 0.23e-3 * 3.60 / ((828.0 + ra) * MS_CTL_C40); }  /* Q21 and C41 answer 0.23 ms late */
static inline double ms_ctl_rw(double x) { return ms_ctl_par(1e4 * x, 1e4 * (1.0 - x) + 1658.6); }                  /* source of the VR31 wiper, R169 || R168 = 1658.6 */
static inline double ms_ctl_sus(double x) { return 5.7857 * 1e4 * x / 11658.6 * 2e5 / (2e5 + ms_ctl_rw(x)); }       /* V; loaded by R177 + R173 */

/* seconds a pot setting gives: attack 0 V to the peak; Hold from the end of the trigger; Delay from the trigger */
static inline double ms_ctl_sec_attack(double r) { return ms_ctl_psw_seconds(8.8696, 378.0 + r, MS_CTL_C40, ms_ctl_peak(r)); }
static inline double ms_ctl_sec_hold(double r) {
    r += 309.0; double tau = ms_ctl_par(r, 11e6) * MS_CTL_C42, Ht = 15.0 * 11e6 / (11e6 + r);
    return tau * log((Ht - 0.4 * exp(-0.2 / tau)) / (Ht - MS_CTL_VON));                      /* what D30 left in C42 after a note of 0.2 s */
}
static inline double ms_ctl_sec_delay(double r) {
    double ru = 2300.0 + r, rt = ms_ctl_par(ru, 11e6), Vt = 15.0 * 11e6 / (11e6 + ru), q = (Vt - MS_CTL_VON) * (rt + 3300.0) / rt / (Vt - 0.15);
    return q >= 1.0 ? 0.0 : -(rt + 3300.0) * MS_CTL_C39 * log(q);
}
static inline double ms_ctl_sec_eg1_release(double r) { return ms_ctl_psw_seconds(10.0, 767.0 + r, MS_CTL_C38, 9.0); }
/* the pot that gives T seconds: secant from a first guess, 0 when the machine cannot be that fast */
static inline float ms_ctl_solve(double (*f)(double), double T, double r) {
    if (T <= f(0.0)) return 0.0f;
    if (r < 0.0) r = 0.0;
    double r1 = r * 1.02 + 200.0, y = f(r) - T, y1 = f(r1) - T;
    for (int i = 0; i < 6 && fabs(y1) > 1e-5 * T && y1 != y; i++) {
        double r2 = r1 - y1 * (r1 - r) / (y1 - y); if (r2 < 0.0) r2 = 0.5 * r1;
        r = r1; y = y1; r1 = r2; y1 = f(r2) - T;
    }
    return (float)r1;
}
/* Seconds to ohm. What the seconds mean is what a player hears: */
static inline float ms_ctl_ohm_attack(float s) { double T = ms_ctl_lim(s, 0, 30); return ms_ctl_solve(ms_ctl_sec_attack, T, T / 6.30e-6 - 1700.0); }                /* start to peak, 6.2 ms at least */
static inline float ms_ctl_ohm_hold(float s)   { double T = ms_ctl_lim(s, 0, 30); return ms_ctl_solve(ms_ctl_sec_hold, T, 1e7 * (sqrt(1.0 + 0.2 * T / 7.62) - 1.0)); }        /* after the key, 2.4 ms at least */
static inline float ms_ctl_ohm_delay(float s)  { double T = ms_ctl_lim(s, 0, 20); return ms_ctl_solve(ms_ctl_sec_delay, T, 1e7 * (sqrt(1.0 + 0.2 * T / 5.15) - 1.0) - 800.0); } /* before EG1 opens */
static inline float ms_ctl_ohm_decay(float s, float travel) {        /* 90 % of the way from peak to Sustain. travel: ms_ctl_sustain_travel() */
    double r = ms_ctl_lim(s, 0, 60) / (2.3026 * MS_CTL_C40) - 1550.0 - ms_ctl_rw(ms_ctl_lim(travel, 0, 1)); return r > 0.0 ? (float)r : 0.0f;
}
static inline float ms_ctl_ohm_release(float s, int ms10) {          /* from full level to a shut VCA: ln(4.93/0.55) = 2.193 */
    double r = ms_ctl_lim(s, 0, 60) / (2.193 * MS_CTL_C40) - (ms10 ? 720.0 : 250.0); return r > 0.0 ? (float)r : 0.0f;
}
static inline float ms_ctl_ohm_eg1_attack(float s) {                 /* 90 % open */
    double r = ms_ctl_lim(s, 0, 60) / (2.3026 * MS_CTL_C38) - 310.0; return r > 0.0 ? (float)r : 0.0f;
}
static inline float ms_ctl_ohm_eg1_release(float s) { double T = ms_ctl_lim(s, 0, 60); return ms_ctl_solve(ms_ctl_sec_eg1_release, T, T / (2.3 * MS_CTL_C38) - 1017.0); }        /* 90 % closed */
/* Sustain value 0..1 to the travel of VR31. Comfort: 0.55 V + 4.38 V x value, so the held level follows 20 log(value) */
static inline float ms_ctl_sustain_travel(float value, int comfort) {
    double v = ms_ctl_lim(value, 0, 1); if (!comfort || v <= 0.0) return (float)v;
    double want = MS_CTL_VCA_SHUT + 4.38 * v, x = want / 4.9626;
    for (int i = 0; i < 4; i++) x = want / 4.9626 * (1.0 + ms_ctl_rw(x < 1.0 ? x : 1.0) / 2e5);
    return x < 1.0 ? (float)x : 1.0f;
}
/* MG: Hz (at the triangle shape) to the FREQ travel. Under 0 or over 1 is out of the panel's reach; clamp it to be faithful */
static inline double ms_ctl_mg_rl(double x) { x = x < 0.0 ? 0.0 : (x > 1.0 ? 1.0 : x); return ms_ctl_par(2200.0 + 1e4 * (1.0 - x), 47.0 + 1e4 * x) + 8200.0; } /* R147 VR25 R148, R154 */
#define MS_CTL_NVT 0.0452892                                                                      /* 1.752 x VT of a small-signal diode, Is 2.52 nA */
#define MS_CTL_VB10 0.59537                                                                       /* V on D15 at the bottom of VR16 */
static inline double ms_ctl_mg10_vd(double i) { return MS_CTL_NVT * log1p(i / 2.52e-9); }          /* D16 */
static inline float ms_ctl_mg_travel(float hz, int ms10) {
    double f = ms_ctl_lim(hz, 0.02, 60), x = 0.5;
    for (int n = 0; n < 4; n++) {
        if (ms10) { double i = 10.8e-6 * f, c = x < 0.0 ? 0.0 : (x > 1.0 ? 1.0 : x); x = (i * (53300.0 + 1e4 * c * (1.0 - c)) + ms_ctl_mg10_vd(i) - MS_CTL_VB10) / (13.5 - MS_CTL_VB10); }
        else { double Rl = ms_ctl_mg_rl(x), a = 1.3e-6 * Rl, kf = f * 1.08e-6 * (Rl + 400.0 + 5e5); x = (0.5 * (kf + sqrt(kf * kf + 4.0 * a * a)) * 12247.0 / 13.5 - 47.0) / 1e4; }
    }
    return (float)x;
}
/* MS-10 MG: current through R and one diode from the wiper voltage. Newton in the diode voltage, from above: never overshoots */
static inline double ms_ctl_mg10_i(double Vw, double R) {
    double u = log1p(Vw / (R * 2.52e-9)), v = Vw / MS_CTL_NVT; if (v < u) u = v;
    for (int n = 0; n < 12; n++) { double e = 2.52e-9 * exp(u), d = ((e - 2.52e-9) * R + MS_CTL_NVT * u - Vw) / (e * R + MS_CTL_NVT); u -= d; if (d < 1e-9) break; }
    return 2.52e-9 * expm1(u);
}
/* Octaves of cutoff for a voltage at node 24 and one at the T.EXT follower, wipers w_eg and w_mg 0..1, wiper loading included */
static inline double ms_ctl_vcf_octaves(double v_eg, double w_eg, double v_mg, double w_mg, int ms10) {
    double rs = ms10 ? 1e3 : 1e4, g = ms10 ? 1.0 + 100.0 / 0.47 : 1.0 + 100.0 / 4.7;                  /* R95, R97 with R93 */
    double re = 1e5 + w_eg * (1.0 - w_eg) * 1e5, rm = 1e5 + w_mg * (1.0 - w_mg) * 1e5, load = ms10 ? 1e5 : 5e4, r2 = 680.0 + ms_ctl_par(15e3, 220.0);
    double i = v_eg * load / (load + 1e3) * w_eg / re + v_mg * w_mg / rm, y = 1.0 / re + 1.0 / rm + 1.0 / 495e3 + 1.0 / 1025e3 + 1.0 / rs;
    return i / y * g * r2 / (47e3 + r2) / (0.02585 * 0.693147181);
}

/* neutral unit, everything at its fastest, comfort switches as decided: no dead time, every note triggers, the pot's own Sustain law */
static inline void ms_control_default(ms_control_p *p) {
    memset(p, 0, sizeof *p);
    p->e2_sustain = 1.0f; p->mg_freq = 0.5f; p->mg_shape = 0.5f; p->mg_pulse = -1.0f; p->sh_width = 0.0005f; p->mvca_open = 1;
    p->tol_e2_attack = p->tol_e2_decay = p->tol_e2_release = p->tol_e2_hold = p->tol_e1_delay = p->tol_e1_attack = p->tol_e1_release = 1.0f;
    p->tol_oneshot = p->tol_sustain = p->tol_mg_rate = 1.0f;
}

static inline void ms_control_init(ms_control_t *t) {
    memset(t, 0, sizeof *t);
    t->H = 15.0; t->F = 10.0; t->D = 0.15; t->k = 13.5f; t->stage = MS_CTL_REL; t->ctl = -1.0f; t->fresh = 1;
}

static inline void ms_control_snap(ms_control_t *t) { t->S = t->tS; t->share = t->tshare; t->wheel = t->twheel; t->glide = 0; }

static inline void ms_control_set(ms_control_t *t, const ms_control_p *p) {
    t->ms10 = p->ms10 != 0; t->key_delay = p->key_delay != 0; t->one_shot = (p->key_delay | p->one_shot) != 0; t->retrig = !p->single_trigger; t->mvca_open = p->mvca_open != 0;
    t->kk = 0.0024706f;                                                                      /* C17 on R85 || (R84 + R83): 9.167 ms */

    /* EG2 */
    double Ra = ms_ctl_lim(p->e2_attack, 0, 5e6), Rd = ms_ctl_lim(p->e2_decay, 0, 5e6), Rr = ms_ctl_lim(p->e2_release, 0, 5e6), Rh = ms_ctl_lim(p->e2_hold, 0, 5e6);
    double x = ms_ctl_sustain_travel(p->e2_sustain, p->comfort_sustain), rw = ms_ctl_rw(x), rd = 1550.0 + Rd + rw;      /* R178, two N switches, end of the pot */
    ms_ctl_psw_set(&t->att, 8.8696, 378.0 + Ra, MS_CTL_C40 * ms_ctl_lim(p->tol_e2_attack, 0.2, 5));                      /* R180, R179 */
    t->peak = ms_ctl_peak(Ra) + ms_ctl_lim(p->peak_offset, -1.0, 1.0);
    t->kd = ms_ctl_kexp(rd, MS_CTL_C40 * ms_ctl_lim(p->tol_e2_decay, 0.2, 5));
    t->kr = ms_ctl_kexp((t->ms10 ? 720.0 : 250.0) + Rr, MS_CTL_C40 * ms_ctl_lim(p->tol_e2_release, 0.2, 5));             /* MS-10: R124 */
    t->kh = ms_ctl_kexp(ms_ctl_par(Rh + 309.0, 11e6), MS_CTL_C42 * ms_ctl_lim(p->tol_e2_hold, 0.2, 5));                  /* R190 + R188 = 11M */
    t->Ht = 15.0 * 11e6 / (11e6 + Rh + 309.0); t->kdis = ms_ctl_kexp(2.3e-3, 1.0);                                       /* D30 and the 4069 */
    t->n_os = (int)(7.07e-3 * MS_FS * ms_ctl_lim(p->tol_oneshot, 0.2, 5) + 0.5);

    /* EG1 */
    double ru = 2300.0 + ms_ctl_lim(p->e1_delay, 0, 5e6), rt = ms_ctl_par(ru, 11e6), Cd = MS_CTL_C39 * ms_ctl_lim(p->tol_e1_delay, 0.2, 5);
    t->Vt = 15.0 * 11e6 / (11e6 + ru); t->w = 3300.0 / (rt + 3300.0);                                                    /* R194; R167 + R166 */
    t->kon = ms_ctl_kexp(rt + 3300.0, Cd); t->koff = ms_ctl_kexp(3300.0, Cd);
    t->ka = ms_ctl_kexp(310.0 + ms_ctl_lim(p->e1_attack, 0, 5e6), MS_CTL_C38 * ms_ctl_lim(p->tol_e1_attack, 0.2, 5));
    ms_ctl_psw_set(&t->rel, 10.0, 767.0 + ms_ctl_lim(p->e1_release, 0, 5e6), MS_CTL_C38 * ms_ctl_lim(p->tol_e1_release, 0.2, 5));   /* R159, R160 */

    /* MG: volts per sample, falling and rising */
    double fx = ms_ctl_lim(p->mg_freq, -0.05, 2.5), sh = ms_ctl_lim(p->mg_shape, 0, 1), vo = ms_ctl_lim(p->mg_offset, -0.02, 0.02), rate = ms_ctl_lim(p->tol_mg_rate, 0.2, 5);
    if (t->ms10) {                                                                           /* C34 1 uF, R116, VR17, D15, D16 */
        double c = fx < 0.0 ? 0.0 : (fx > 1.0 ? 1.0 : fx), Vw = MS_CTL_VB10 + (13.5 - MS_CTL_VB10) * fx, R = 3300.0 + 1e4 * c * (1.0 - c); if (Vw < 0.05) Vw = 0.05;
        t->df = rate * ms_ctl_mg10_i(Vw, R + 1e5 * sh) / (1e-6 * MS_FS); t->dr = rate * ms_ctl_mg10_i(Vw, R + 1e5 * (1.0 - sh)) / (1e-6 * MS_FS);
    } else {                                                                                 /* C22 0.1 uF, VR26, Q17/Q18 400 ohm and 1.3 uA of gate current */
        double V = 13.5 * (47.0 + 1e4 * fx) / 12247.0, Rl = ms_ctl_mg_rl(fx), a = 1.3e-6 * Rl - vo, f = V + a, r = V - a;
        if (f < 2e-3) f = 2e-3;                                                              /* beyond the panel only: never let it stop */
        if (r < 2e-3) r = 2e-3;
        t->df = rate * f / (Rl + 400.0 + 1e6 * sh) / (1e-7 * MS_FS); t->dr = rate * r / (Rl + 400.0 + 1e6 * (1.0 - sh)) / (1e-7 * MS_FS);
    }
    t->pl_fall = t->pl_rise = -9.0;                                                          /* the machine: high = falling */
    if (p->mg_pulse >= 0.0f) {                                                               /* a level on one of the two slopes where the pulse ends */
        double Tf = 2.0 * MS_CTL_TRI / t->df, h = ms_ctl_lim(p->mg_pulse, 0.01, 0.99) * (Tf + 2.0 * MS_CTL_TRI / t->dr);
        if (h < Tf) t->pl_fall = MS_CTL_TRI - t->df * h; else t->pl_rise = -MS_CTL_TRI + t->dr * (h - Tf);
    }

    /* sample and hold */
    double hz = ms_ctl_lim(p->sh_rate, 0, 100);
    t->sh_int = hz > 0.0; t->ksh = 0.2800f;                                                  /* R4 + F1 = 690 ohm on C1: 69 us */
    if (t->sh_int) { double w = hz * ms_ctl_lim(p->sh_width, 1.0 / MS_FS, 1.0); t->sh_inc = (uint32_t)(hz / MS_FS * 4294967296.0); t->sh_wid = w < 0.5 ? (uint32_t)(w * 4294967296.0) : 0x80000000u; }
    t->ksm = ms_coef((float)ms_ctl_lim(p->sh_smooth, 0, 1), MS_DT);

    /* what glides */
    double wh = ms_ctl_lim(p->wheel, -1, 1), S = ms_ctl_sus(x) * ms_ctl_lim(p->tol_sustain, 0.5, 1.5), share = rw / rd;
    if (ms_bad(p->wheel)) wh = 0.0;
    wh = fabs(wh) <= 0.03 ? 0.0 : (wh > 0.0 ? wh - 0.03 : wh + 0.03) * (5.0 / 0.97);
    if (S != t->tS || share != t->tshare || wh != t->twheel) {
        t->tS = S; t->tshare = share; t->twheel = wh; t->glide = MS_CTL_GLIDE;
        t->gS = (S - t->S) / MS_CTL_GLIDE; t->gshare = (share - t->share) / MS_CTL_GLIDE; t->gwheel = (wh - t->wheel) / MS_CTL_GLIDE;
    }
    if (t->fresh) { t->fresh = 0; ms_control_snap(t); }
}

/* 1 once a held note has come down to its Sustain: when the Trigger button may let go */
static inline int ms_control_settled(const ms_control_t *t) { return t->stage == MS_CTL_DEC && fabs(t->E - t->S) < 0.02; }

/* ---- per sample ------------------------------------------------------------------------------------------------------------- */

static inline float ms_ctl_jack(float x) { return MS_UNLIKELY(ms_bad(x)) ? 0.0f : ms_clamp(x, -MS_RAIL, MS_RAIL); }

static inline void ms_control_tick(ms_control_t *t, const ms_control_in *in, ms_control_out *o) {
    if (MS_UNLIKELY(t->glide)) {
        if (--t->glide) { t->S += t->gS; t->share += t->gshare; t->wheel += t->gwheel; } else ms_control_snap(t);
    }

    /* key detector IC13 */
    int det = in->key != 0;
    if (t->key_delay) {
        t->k += t->kk * ((det ? -12.375f : 12.375f) + (t->det ? -1.125f : 1.125f) - t->k);
        det = t->det ? t->k <= 1.35f : t->k < -1.35f;
    } else t->k = det ? -13.5f : 13.5f;
    t->det = det;
    int tr2 = det | (in->gate12 != 0), tr1 = (in->plug1 ? 0 : tr2) | (in->gate1 != 0), again = (in->new_key != 0) & t->retrig;

    /* EG2: one-shot, Hold, logic of IC23 */
    int start = tr2 & ((t->tr2 == 0) | again), g; t->tr2 = tr2;
    if (tr2) {
        if (t->H > 0.4) t->H = t->one_shot ? t->H - t->kdis * t->H : 0.4;     /* D30 empties C42 to 0.4 V, the pot does the rest */
        else if (t->H > 1e-3) t->H -= t->kh * t->H;
        t->os = t->one_shot ? (start ? t->n_os : t->os) : 0;
        g = t->H < (t->gate ? MS_CTL_VON : MS_CTL_VOFF);
        if (t->os > 0) { t->os--; g = 0; }
    } else { t->os = 0; t->H += t->kh * (t->Ht - t->H); g = t->H < (t->gate ? MS_CTL_VON : MS_CTL_VOFF); }
    if (!g) t->stage = MS_CTL_REL;
    else if ((t->gate == 0) | (start & (t->one_shot == 0))) t->stage = MS_CTL_ATT;
    t->gate = g;

    /* C40. There is no sustain stage: the decay ends at the Sustain wiper and lifts it on its way */
    double E = t->E, S = t->S, n39 = S;
    if (t->stage == MS_CTL_DEC) { E += t->kd * (S - E); n39 = S + t->share * (E - S); if (E < 1e-6) E = 0.0; }
    else if (t->stage == MS_CTL_REL) { E -= t->kr * E; if (E < 1e-6) E = 0.0; }
    else { double e = ms_ctl_psw_step(&t->att, E); if (e < t->peak) E = e; else { if (E < t->peak) E = t->peak; t->stage = MS_CTL_DEC; } }
    t->E = E;
    float n24 = (float)(E - n39);
    o->n23 = (float)E; o->n24 = n24; o->n25 = -n24;

    /* EG1: C39, then C38 between 10 V and 0 */
    int g1 = 0; double F = t->F, D = t->D;
    if (tr1) { if (again) D = 0.15; D += t->kon * (t->Vt - D); g1 = D + (t->Vt - D) * t->w > (t->gate1 ? MS_CTL_VOFF : MS_CTL_VON); }
    else D += (D > 0.45 ? t->koff : t->kon) * (0.15 - D);                      /* D25 and R194 to 0.45 V, then through the pot */
    t->D = D; t->gate1 = g1;
    if (g1) { F -= t->ka * F; if (F < 1e-6) F = 0.0; }
    else if (F < 10.0) { F = ms_ctl_psw_step(&t->rel, F); if (F > 9.99999) F = 10.0; }
    t->F = F;
    float rev = 0.5f * (float)F, eg1 = 5.0f - rev;
    o->eg1_rev = rev; o->eg1 = eg1; o->eg_pitch = t->ms10 ? n24 : -rev;

    o->trig = tr2; o->gate2 = g; o->gate1 = g1;
    o->rest = !(tr1 | g | (in->key != 0)) & (E < 1e-3) & (F > 9.999) & (t->k > 12.0f);

    /* MG. late = part of this sample after the turn */
    double tri = t->tri, late = 0.0; int hi = t->hi, ph;
    if (hi) { tri -= t->df; if (MS_UNLIKELY(tri <= -MS_CTL_TRI)) { late = (-MS_CTL_TRI - tri) / t->df; hi = 0; tri = -MS_CTL_TRI + late * t->dr; } }
    else    { tri += t->dr; if (MS_UNLIKELY(tri >=  MS_CTL_TRI)) { late = (tri - MS_CTL_TRI) / t->dr;  hi = 1; tri =  MS_CTL_TRI - late * t->df; } }
    t->tri = tri; t->hi = hi; ph = hi ? tri > t->pl_fall : tri < t->pl_rise;
    float pulse = ph ? MS_CTL_PULSE : 0.0f;
    if (MS_UNLIKELY(ph != t->ph)) {                    /* the sample of an edge holds the two levels in proportion */
        if (!ph && hi) late = (t->pl_fall - tri) / t->df;
        else if (!ph && t->pl_rise > -MS_CTL_TRI) late = (tri - t->pl_rise) / t->dr;
        float l = ms_clamp((float)late, 0.0f, 1.0f); t->ph = ph; pulse = MS_CTL_PULSE * (ph ? l : 1.0f - l);
    }
    o->tri = (float)tri; o->pulse = pulse;

    /* track and hold: follows while the clock is above 15 x 1/11 V, then freezes */
    int track;
    if (t->sh_int) { t->sh_ph += t->sh_inc; track = t->sh_ph < t->sh_wid; } else track = in->sh_clock > 1.3636f;
    if (track) t->sh += t->ksh * (ms_ctl_jack(in->sh_in) - t->sh) + MS_TINY;
    t->shs += t->ksm * (t->sh - t->shs) + MS_TINY; o->sh = t->shs;

    /* MVCA: LED current 0.90 mA per volt above 0.2 V, cell gain (I/4.3 mA)^0.9, 8 ms up and 60 ms down [the recipe marks all three unsure] */
    float ctl = t->mvca_open ? eg1 : ms_ctl_jack(in->mvca_ctl);
    if (ctl != t->ctl) { t->ctl = ctl; t->target = ctl > 0.2f ? ms_exp2(0.9f * ms_log2((ctl - 0.2f) * (0.90f / 4.30f))) : 0.0f; }
    t->gm += (t->target - t->gm) * (t->target > t->gm ? 1.0f / (MS_FS * 0.008f) : 1.0f / (MS_FS * 0.060f)) + MS_TINY;
    o->mvca_gain = t->gm; o->mvca = ms_rail(ms_ctl_jack(in->mvca_in) * t->gm, 12.0f, MS_RAIL);

    o->wheel = (float)t->wheel;
}

#endif
