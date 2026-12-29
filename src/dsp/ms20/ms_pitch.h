/* ms_pitch.h - keys, portamento, exponential inputs and the two saw cores of the MS-20 / MS-10.
 * Author: Filliformes. License: MIT. Recipe, part values and evidence: docs/circuits/pitch.md. MS-20 part numbers below, MS-10 ones
 * where the value differs.
 *
 *   ms_keys_on/off/tick   keyboard ladder (403, 427, 61.9k), R33 VR4 R34 R35 IC4a, "any key" comparator IC13a and clean gate IC13b;
 *                         option "real key timing": C21 Q16 C19 Q15 Q14 C18 (change detector), R84 R85 C17 R83, R31 C7
 *   ms_pitch_control      R30 VR10 C6 Q23 (portamento and hold), IC5 VR3, R46, J26 R207, J24, VR15 VR16 R43 R44 IC4b R40 R38 (exponential
 *                         inputs), VR11 R36 (MASTER TUNE), VR12 R55 (PITCH), VR1 VR6 (trims), the scale ladders and IC3 IC7 (current),
 *                         Q6 Q7 (exponential pairs), C2 C11 and the reset latches Q2-Q4 Q9-Q11 (period law), R15 (ceiling; R12 on the MS-10)
 *   ms_pitch_core         the ramps on C2 and C11, sync into the base of Q9, X-Mod into R47, followers Q1 Q12, coupling C1 R13 and C12 R61
 *   ms_step4              shared: 4-point band-limited step, for these saws and for every waveshaper fed by them
 *
 * Order, once per 44.1 kHz sample: ms_keys_tick, (envelopes, MG), ms_pitch_control, then ms_pitch_core(t, 0) and ms_pitch_core(t, 1),
 * each followed by the audio section reading t->v[0] and t->v[1] (ms_ramp_t). VCO 1's resets, v[0].tr <= 1, clock the sub-oscillator.
 *
 * Not modelled, on purpose: VCO 2's latch jamming above 18 kHz, pulling through the supply (under 0.1 cent), and in the key timing option the
 * 3 cent drop at release and contact bounce. */
#ifndef MS_PITCH_H
#define MS_PITCH_H

#include "ms_common.h"

/* ------------------------------------------------------------------------------------------------ band-limited step, 4 points
 * Kernel: Pekonen 2014 eq. 3.2. Three taps give back its treble loss: flat within 0.35 dB to 20 kHz.
 *   each sample: ms_step4(s, jump, d) for every jump since the last sample, d = samples elapsed since it (0..1);
 *                y = ms_step4_out(s, x), x = the plain waveform now. y is x MS_STEP4_LAG samples ago, without the aliases. */
#define MS_STEP4_LAG 3              /* against x, the value at the end of the sample. Against its start, 2: MS_SAW_LAT */
typedef struct { float a[4], y1, y2; } ms_step4_t;

static inline void ms_step4(ms_step4_t *s, float h, float d) {
    s->a[0] += h * (d * (0.00029f + d * (0.00737f + d * (0.00617f + d * 0.03871f))));
    s->a[1] += h * (0.05254f + d * (0.18783f + d * (0.22663f + d * (0.14955f - d * 0.11656f))));
    s->a[2] += h * (-0.5f + d * (0.62351f + d * (0.02409f + d * (-0.31670f + d * 0.11656f))));
    s->a[3] += h * (-0.05254f + d * (0.18839f + d * (-0.25816f + d * (0.16102f - d * 0.03871f))));
}
static inline float ms_step4_out(ms_step4_t *s, float x) {
    float y0 = s->a[0], y1 = s->y1, y = y1 + 0.275f * ((y1 - y0) + (y1 - s->y2));
    s->a[0] = s->a[1]; s->a[1] = s->a[2] + x; s->a[2] = s->a[3]; s->a[3] = 0.0f;
    s->y2 = y1; s->y1 = y0;
    return y;
}

/* ------------------------------------------------------------------------------------------------ keys
 * Events (ms_keys_on, _off, _all_off, _set) come between ticks and may use libm. The octave switch is not here: see ms_pitch_p. */
#define MS_KEYS_MAX 16
#define MS_KEY_TOP_V 8.3883f        /* KBD CV of the top C (MIDI 84 at 8'), calibrated: ladder, R33 + VR4 114.1k, R34 / R35, VR3 */
enum { MS_KEYS_LAST = 0, MS_KEYS_HIGH = 1 };

typedef struct {
    int   mode;           /* MS_KEYS_LAST: newest key, a trigger for each. MS_KEYS_HIGH: the machine, highest key, one trigger per "any key down" */
    int   real_timing;    /* 1: the machine's 8 ms of delays (section 6.5). 0: at once */
    float key_err[37];    /* cents: this unit's temperament, C1 to C4 (MIDI 48 to 84). Rms 0.9, zero at 0, 24 and 36; other octaves reuse it */
} ms_keys_p;

typedef struct {
    /* read after ms_keys_tick() */
    float cv;             /* KBD CV before the portamento, volts */
    int   gate;           /* 1 while a key is down */
    int   new_key;        /* 1 for one sample: start the envelopes. May come while `gate` stays 1 */
    int   detached;       /* 1 for one sample: this key found none other down */
    int   run;            /* Q23 conducts: the portamento moves */
    int   note;           /* MIDI number of the key that plays, or played last */
    /* private */
    int   mode, real, n, trig, det, wait, trig_wait, clean;
    float target, slew, slew_k;
    float err[37];
    uint8_t held[MS_KEYS_MAX];      /* oldest first */
} ms_keys_t;

static inline float ms_keys_volts(const ms_keys_t *k, int note) {      /* 1 octave = twice the voltage; goes on outside the 37 keys */
    int i = note - 48; while (i < 0) i += 12; while (i > 36) i -= 12;
    return MS_KEY_TOP_V * exp2f((float)(note - 84) * (1.0f / 12.0f) + k->err[i] * (1.0f / 1200.0f));
}
/* How long Q23 stays closed after a change of dv volts at node 1 [sim], samples. C18 1 uF sets the long values */
static inline int ms_keys_wait(float dv) {
    static const float v[8] = { 0.1f, 0.2f, 0.6f, 0.9f, 1.8f, 3.5f, 7.1f, 12.4f };
    static const float up[8] = { 2.3f, 2.7f, 3.1f, 4.2f, 7.3f, 8.1f, 8.7f, 8.5f }, dn[8] = { 2.3f, 2.8f, 3.3f, 3.9f, 4.4f, 7.5f, 9.7f, 10.8f };
    const float *t = dv > 0.0f ? up : dn;
    float a = ms_clamp(fabsf(dv), v[0], v[7]); int i = 0;
    while (i < 6 && a > v[i + 1]) i++;
    return (int)(44.1f * (t[i] + (t[i + 1] - t[i]) * logf(a / v[i]) / logf(v[i + 1] / v[i])) + 0.5f);
}
#define MS_KEYS_REST_WAIT 379       /* 8.6 ms: the first key after silence */
#define MS_KEYS_GATE_UP   370       /* 8.4 ms: R84, R85, C17 in front of IC13b */
#define MS_KEYS_GATE_DOWN 373       /* 8.45 ms */

static inline void ms_keys_pick(ms_keys_t *k, int was_down) {
    if (!k->n) return;                                              /* none left: note and voltage stay */
    int note = k->held[k->n - 1];
    if (k->mode == MS_KEYS_HIGH) for (int i = 0; i < k->n; i++) if (k->held[i] > note) note = k->held[i];
    float old = k->target, cv = ms_keys_volts(k, note);
    k->note = note; k->target = cv;
    if (k->real) {
        int w = !was_down ? MS_KEYS_REST_WAIT : (cv != old ? ms_keys_wait(1.6885f * (cv - old)) : 0);      /* 1 + R34 / R35: volts at node 1 */
        if (w > k->wait) k->wait = w;
    }
}
static inline int ms_keys_drop(ms_keys_t *k, int note) {
    for (int i = 0; i < k->n; i++) if (k->held[i] == note) {
        for (k->n--; i < k->n; i++) k->held[i] = k->held[i + 1];
        return 1;
    }
    return 0;
}
static inline void ms_keys_on(ms_keys_t *k, int note) {
    if (note < 0 || note > 127) return;
    ms_keys_drop(k, note);                                          /* already down: its note-off was lost, so it was let go */
    int first = k->n == 0;
    if (k->n == MS_KEYS_MAX) ms_keys_drop(k, k->held[0]);
    k->held[k->n++] = (uint8_t)note;
    ms_keys_pick(k, !first);
    if (first || k->mode == MS_KEYS_LAST) k->trig = 1;
    if (first) k->det = 1;
}
static inline void ms_keys_off(ms_keys_t *k, int note) { if (ms_keys_drop(k, note)) ms_keys_pick(k, 1); }
static inline void ms_keys_all_off(ms_keys_t *k) { k->n = 0; }

static inline void ms_keys_set(ms_keys_t *k, const ms_keys_p *p) {  /* a held note follows a change of mode, without a trigger */
    for (int i = 0; i < 37; i++) k->err[i] = ms_bad(p->key_err[i]) ? 0.0f : ms_clamp(p->key_err[i], -100.0f, 100.0f);
    k->mode = p->mode == MS_KEYS_HIGH ? MS_KEYS_HIGH : MS_KEYS_LAST;
    k->real = p->real_timing != 0;
    if (!k->real) { k->wait = k->trig_wait = k->clean = 0; k->slew = 0.0f; }
    if (k->n) ms_keys_pick(k, 1); else k->target = ms_keys_volts(k, k->note);
}
static inline void ms_keys_defaults(ms_keys_p *p) { memset(p, 0, sizeof *p); p->mode = MS_KEYS_HIGH; }
static inline void ms_keys_init(ms_keys_t *k) {
    ms_keys_p p; ms_keys_defaults(&p);
    memset(k, 0, sizeof *k); k->note = 60; k->slew_k = expf(-MS_DT / 0.30e-3f);     /* R31 10M and C7 100p opening Q23, on top of the 0.2 ms of C6; fitted to lines K1 */
    ms_keys_set(k, &p); k->cv = k->target;
}
static inline void ms_keys_tick_real(ms_keys_t *k) {
    int down = k->n > 0;
    k->new_key = k->detached = 0;
    if (down != k->gate) {                                          /* a gap, or a tap, shorter than the delay leaves no trace */
        if (++k->clean >= (down ? MS_KEYS_GATE_UP : MS_KEYS_GATE_DOWN)) { k->gate = k->new_key = down; k->clean = k->trig_wait = 0; }
    } else k->clean = 0;
    if (k->trig && k->mode == MS_KEYS_LAST && k->gate && !k->new_key) k->trig_wait = MS_KEYS_GATE_UP;      /* not in the machine */
    k->trig = 0;
    if (k->trig_wait && --k->trig_wait == 0) k->new_key = k->gate;
    if (k->wait) {
        k->run = 0;
        if (--k->wait == 0) k->slew = k->cv - k->target;
        return;
    }
    k->slew *= k->slew_k; if (fabsf(k->slew) < 1e-7f) k->slew = 0.0f;
    k->cv = k->target + k->slew; k->run = down; k->detached = k->det; k->det = 0;
}
static inline void ms_keys_tick(ms_keys_t *k) {                     /* once per 44.1 kHz sample */
    if (MS_UNLIKELY(k->real)) { ms_keys_tick_real(k); return; }
    k->new_key = k->trig; k->detached = k->det;
    k->gate = k->run = (k->n > 0) | k->trig;                        /* a key pressed and let go between two ticks still counts */
    k->trig = k->det = 0;
    k->cv = k->target;
}

/* ------------------------------------------------------------------------------------------------ pitch: parameters */
enum { MS_KBD_KEYS = 0, MS_KBD_JACK = 1, MS_KBD_OPEN = 2 };

typedef struct {
    int   ms10;           /* 1: MS-10. VCO 2, sync and X-Mod are absent */
    /* panel */
    int   scale1;         /* 0..3 = 32' 16' 8' 4' (SW-2) */
    int   scale2;         /* 0..3 = 16' 8' 4' 2' (SW-3) */
    float master;         /* cents, both VCOs. Machine +-212 (VR11); accepted +-1200 */
    float pitch1;         /* semitones on VCO 1. The MS-10's PITCH, ms_pitch_knob_ms10(); 0 on an MS-20. +-24 */
    float pitch2;         /* semitones on VCO 2: PITCH, ms_pitch_knob(). Machine +-13.4; +-24 is an extension */
    float mg, eg;         /* travel of MG/T.EXT (VR15, TOTAL jack) and EG1/EXT (VR16, FREQ jack), 0..1. Below 0: inverted, an extension */
    float porta;          /* seconds, time constant of the portamento: ms_porta_tau(travel). Machine 0.0002..0.44; accepted to 10 */
    /* jacks */
    int   kbd;            /* J26 KBD CV IN: MS_KBD_KEYS, MS_KBD_JACK (in->kbd replaces the keyboard), MS_KBD_OPEN (nothing there: 11.8 Hz) */
    int   cv2;            /* J24 VCO 2 CV IN: 1 = in->cv2 replaces the above for VCO 2 */
    /* extensions */
    int   octave;         /* -3..3, on the scale current: CV OUT stays on the key */
    float detune2;        /* semitones on VCO 2, +-2, through VR6 */
    float bend;           /* semitones on both, +-24, through the FREQ input */
    int   sync;           /* VCO 1's reset restarts VCO 2 */
    float xmod;           /* 0..1: node 10 into the exponential input of VCO 2, +-1.08 octaves at 1 */
    /* playing against machine */
    int   freeze;         /* 1: the machine, a glide stops where it is when no key is down. 0: it goes on */
    int   jump;           /* 0: the machine, a detached note glides from the held voltage. 1: it jumps if in->silent */
    int   xmod_comp;      /* 1: takes away the rise of the mean pitch under X-Mod. 0: raw, +157 cents at full */
    /* this unit, neutral at 0 (27 C, factors at 1) */
    float t1, t2;         /* degrees C of each exponential pair and core. 27 neutral */
    float base1, base2;   /* volts added on the base of Q6, Q7: 17.92 mV = 1 octave. For the exaggerated drift, +-0.2 */
    float err1, err2;     /* cents: what is left on the trims VR1, VR6 */
    float vos1, vos2;     /* volts at the current sources, on top of the calibrated VR2, VR5: moves low keys */
    float scale_err1[4], scale_err2[4];     /* cents per position, rms 0.5; the manual accepts 10 */
    float mg_gain, eg_gain;                 /* factors, +-5 % (R43, R44). 1 neutral */
    float leak;           /* amperes out of C6 with the key up: 50e-12 typical, 1e-9 worst. 0 neutral */
} ms_pitch_p;

typedef struct {
    float total;          /* volts at the TOTAL jack (MG by default), +-15 */
    float freq;           /* volts at the FREQ jack (EG 1 by default), +-15 */
    float kbd;            /* volts at KBD CV IN, used with p.kbd = MS_KBD_JACK */
    float cv2;            /* volts at VCO 2 CV IN, used with p.cv2 = 1 */
    int   silent;         /* 1 while the voice cannot be heard: see p.jump. Pass 1 always to make every detached note jump */
} ms_pitch_in;

/* What a VCO gives to the waveshapers is ms_ramp_t (ms_common.h), one per VCO and per 88.2 kHz sample. Notes on its fields:
 *   volts at a share x of the ramp: top - pp * x. That is node 10 or 11.
 *   next ph = ph + dph without a reset, (1 - tr) * dph after one, exactly: a comparator that follows it never misses an edge. With X-Mod the
 *   slope changes inside the sample where VCO 1 resets: dph is then the mean slope, or the slope after the reset if there is one.
 *   own reset and sync in one sample: tr and ph_tr tell the sync, which is the later. The own one shows as ph_tr < ph (never true otherwise), and
 *   came at tr * (1 - ph) / (1 - ph + ph_tr).
 *   `saw` is the node MS_SAW_LAT samples before `ph`: saw[n] = top - pp * ph[n - MS_SAW_LAT]. A waveshaper that calls ms_step4(s, jump, 1 - tr)
 *   and ms_step4_out(s, its value at the END of the sample) comes out in time with it. */
#define MS_SAW_LAT  2
#define MS_SAW1_VPP 5.83f           /* Q1 2SK30A, gain 0.915 */
#define MS_SAW2_VPP 5.87f           /* Q12 */

/* One VCO. The constants of the tick live beside its coefficients: read from here they cost a third of what the compiler spends building them */
typedef struct {
    float s0, a, b, k, t, imax, lmax;       /* period law: S = s0 + L (a + b L), L = log2(I / 42 uA) up to lmax; k = C fs2; t = reset time x fs2 */
    float top, rb, e1, e2, e3, e4;          /* op-amp limit, uA; base resistance; 2^x, worst error 0.006 cent */
    float g, vos, ioff;                     /* uA per volt, volts, uA */
    float i, l, v;                          /* the current asked, uA, and log2(i / 42), for the voltage v */
} ms_vco_c;
enum { MS_PG_O1, MS_PG_O2, MS_PG_MG, MS_PG_EG, MS_PG_XM, MS_PG_N };
#define MS_PITCH_GLIDE   0.010f     /* s: time constant of the knobs, no stairs while turning and no audible slide */
#define MS_PITCH_GLIDE_N 7056       /* 16 of them, then the glide stops */

typedef struct {
    ms_ramp_t v[2];       /* read after each ms_pitch_core() */
    float cv_out;         /* KBD CV OUT, volts, after the portamento */
    /* private */
    float d, cv;                                            /* C6: distance still to go, and the voltage it goes to */
    float gt[MS_PG_N], gd[MS_PG_N], g[MS_PG_N], gk; int moving;
    float kt1, kt2, pk, load, vopen, leak;
    ms_vco_c c1, c2;
    float um, d1[2], d2[2], u2[2];                          /* octaves from the two jacks; slopes and octaves for the two halves of the sample */
    ms_step4_t s1, s2;
    float p1, p2, hp1, hp2, khp, xd, xo;                    /* ramps at the end of the last sample; charge of C1, C12 */
    int   ms10, kbd, cv2, sync, xon, keep, jump, tick, fresh, dirty;
} ms_pitch_t;

/* ------------------------------------------------------------------------------------------------ pitch: knobs and set */
static inline float ms_porta_tau(float x) { return (905.0f + 2.0e6f * ms_pot_a(x)) * 0.22e-6f; }       /* R30 680 + Q23 225, VR10, C6 */
static inline float ms_mod_wiper(float x) { float w = ms_pot_a(fabsf(x)), y = w / (1.0f + w * (1.0f - w)); return x < 0.0f ? -y : y; }     /* VR15 into R43, 100k each */
/* PITCH of the MS-20, travel 0..1 -> semitones: VR12 100k between the rails, through R55 75k into 100 ohms */
static inline float ms_pitch_knob(float x) { x = ms_clamp(x, 0.0f, 1.0f); return 12.0f * 1.1147f * (2.0f * x - 1.0f) * 75.1f / (75.1f + 100.0f * x * (1.0f - x)); }
/* PITCH of the MS-10: VR6 100k, R20 1.5M in series with R21 10M across D3 and D4: a flat spot at the centre */
static inline float ms_pitch_knob_ms10(float x) {
    x = ms_clamp(x, 0.0f, 1.0f);
    float vt = 15.0f * fabsf(2.0f * x - 1.0f), rs = 1.5e6f + 1e5f * x * (1.0f - x), nv = 1.752f * MS_VT;
    float m = nv * asinhf(vt / (2.0f * 2.52e-9f * rs));             /* above the answer, then Newton comes down on it */
    for (int i = 0; i < 6; i++) {
        float s = sinhf(m / nv), c = sqrtf(1.0f + s * s);
        m -= (m + rs * (m * 1e-7f + 2.0f * 2.52e-9f * s) - vt) / (1.0f + rs * (1e-7f + 2.0f * 2.52e-9f * c / nv));
    }
    float st = 12.0f * (vt - m) / rs * 110e3f * (100.0f / 5210.0f) / (MS_VT * 0.693147181f);
    return x < 0.5f ? -st : st;
}

static inline void ms_pitch_defaults(ms_pitch_p *p) {               /* the machine, calibrated, 8' and 8', everything at rest */
    memset(p, 0, sizeof *p);
    p->scale1 = 2; p->scale2 = 1; p->freeze = 1; p->xmod_comp = 1; p->porta = 0.0002f; p->t1 = p->t2 = 27.0f; p->mg_gain = p->eg_gain = 1.0f;
}
static inline float ms_pitch_ok(float x, float lo, float hi, float neutral) { return ms_bad(x) ? neutral : ms_clamp(x, lo, hi); }
static inline int ms_pitch_int(int x, int lo, int hi) { return x < lo ? lo : (x > hi ? hi : x); }

/* At most once per block. Uses libm. Everything that would step is glided (MS_PITCH_GLIDE), except scale, octave and switches. */
static inline void ms_pitch_set(ms_pitch_t *t, const ms_pitch_p *p) {
    /* R 800k to 100k, S = I T / C, reset time; current in uA. VCO 1: C2 6200p. VCO 2: C11 3000p. MS-10: C1 6200p, and no R202 */
#define MS_VCO_EXP 1300.0f, 3.868e-5f, 0.693032121f, 0.241379764f, 0.0520323688f, 0.013555747f      /* IC3, IC7 stop at -13.5 V over 10k; 1 ohm in Q6, Q7 */
    static const ms_vco_c v1 = { 6.3760f, -6.311e-3f, 1.4521e-3f, 546.84f, 0.03978f, 1000.0f, 4.5734f, MS_VCO_EXP, 0, -4.174e-3f, 6.79e-3f, 0, 0, 0 };
    static const ms_vco_c v2 = { 6.4278f, -4.381e-3f, 1.2911e-3f, 264.60f, 0.02717f, 500.0f, 3.5734f, MS_VCO_EXP, 0, -3.060e-3f, 6.79e-3f, 0, 0, 0 };
    int s1 = ms_pitch_int(p->scale1, 0, 3), s2 = ms_pitch_int(p->scale2, 0, 3);
    float g1 = 1.25f * (float)(1 << s1), g2 = 1.25f * (float)(1 << s2), oct = (float)ms_pitch_int(p->octave, -3, 3);
    t->ms10 = p->ms10 != 0; t->kbd = ms_pitch_int(p->kbd, 0, 2); t->cv2 = p->cv2 != 0; t->sync = p->sync != 0;
    float tau = ms_pitch_ok(p->porta, 0.0002f, 10.0f, 0.0002f);
    t->keep = !p->freeze || tau < 0.0005f; t->jump = p->jump != 0;  /* knob at 0: the shortest tap still arrives */
    t->c1 = v1; t->c2 = v2;
    if (t->ms10) { t->c1.vos = -5.534e-3f; t->c1.ioff = 0.0f; g2 = 0.0f; }
    t->c1.vos += ms_pitch_ok(p->vos1, -0.1f, 0.1f, 0.0f); t->c2.vos += ms_pitch_ok(p->vos2, -0.1f, 0.1f, 0.0f);
    /* R46 100 ohms (R101) carries both ladders; R207 22M alone when nothing is plugged into J26 */
    float gs = g1 + (t->cv2 ? 0.0f : g2);
    t->load = t->kbd == MS_KBD_KEYS ? 1.0f - 1e-4f * gs : 1.0f; t->vopen = 15.0f / (1.0f + 22.0f * gs);
    t->c1.g = g1 * exp2f(oct + ms_pitch_ok(p->scale_err1[s1], -200.0f, 200.0f, 0.0f) / 1200.0f);
    t->c2.g = 1.25f * (float)(1 << s2) * exp2f(oct + ms_pitch_ok(p->scale_err2[s2], -200.0f, 200.0f, 0.0f) / 1200.0f);
    /* exponential inputs, octaves. A base voltage is worth 300 / T of its value at 27 C; the core drifts by -0.35 cents per degree */
    float a1 = ms_pitch_ok(p->t1, -20.0f, 100.0f, 27.0f) - 27.0f, a2 = ms_pitch_ok(p->t2, -20.0f, 100.0f, 27.0f) - 27.0f;
    t->kt1 = 300.0f / (300.0f + a1); t->kt2 = 300.0f / (300.0f + a2);
    float both = ms_pitch_ok(p->master, -1200.0f, 1200.0f, 0.0f) / 1200.0f + ms_pitch_ok(p->bend, -24.0f, 24.0f, 0.0f) / 12.0f;
    const float voct = 1.0f / (MS_VT * 0.693147181f);
    t->gt[MS_PG_O1] = (t->ms10 ? -0.0193f : -0.0190f) - 0.35f / 1200.0f * a1        /* VR1, and what the core left it to do */
        + t->kt1 * (both + ms_pitch_ok(p->pitch1, -24.0f, 24.0f, 0.0f) / 12.0f + ms_pitch_ok(p->err1, -200.0f, 200.0f, 0.0f) / 1200.0f + ms_pitch_ok(p->base1, -0.2f, 0.2f, 0.0f) * voct);
    t->gt[MS_PG_O2] = -0.0535f - 0.35f / 1200.0f * a2                               /* VR6 */
        + t->kt2 * (both + (ms_pitch_ok(p->pitch2, -24.0f, 24.0f, 0.0f) + ms_pitch_ok(p->detune2, -2.0f, 2.0f, 0.0f)) / 12.0f + ms_pitch_ok(p->err2, -200.0f, 200.0f, 0.0f) / 1200.0f
        + ms_pitch_ok(p->base2, -0.2f, 0.2f, 0.0f) * voct);
    /* 1.1783 octave per volt: x 1.1 (R39 110k over 100k), / 52.1 (R40 5.11k into R38 100), / 17.92 mV per octave */
    t->gt[MS_PG_MG] = 1.1783f * ms_pitch_ok(p->mg_gain, 0.5f, 1.5f, 1.0f) * ms_mod_wiper(ms_pitch_ok(p->mg, -1.0f, 1.0f, 0.0f));
    t->gt[MS_PG_EG] = 1.1783f * ms_pitch_ok(p->eg_gain, 0.5f, 1.5f, 1.0f) * ms_mod_wiper(ms_pitch_ok(p->eg, -1.0f, 1.0f, 0.0f));
    t->gt[MS_PG_XM] = 1.0772f * ms_pitch_ok(p->xmod, 0.0f, 1.0f, 0.0f);             /* 2.915 V through 15k into R47 100 */
    t->xo = p->xmod_comp ? 1.0f : 0.0f;
    float move = 0.0f;
    for (int i = 0; i < MS_PG_N; i++) {
        t->gd[i] = t->fresh ? 0.0f : t->g[i] - t->gt[i];
        t->g[i] = t->gt[i] + t->gd[i]; move += fabsf(t->gd[i]);
    }
    if (move > 0.0f) t->moving = MS_PITCH_GLIDE_N;
    t->fresh = 0; t->dirty = 1; t->xon = !t->ms10 && t->g[MS_PG_XM] > 1e-5f;
    t->v[0].pp = MS_SAW1_VPP; t->v[1].pp = MS_SAW2_VPP;
    if (t->ms10) { memset(&t->v[1], 0, sizeof t->v[1]); t->v[1].tr = 2.0f; memset(&t->s2, 0, sizeof t->s2); t->hp2 = 0.0f; }
    t->gk = expf(-MS_DT / MS_PITCH_GLIDE);
    t->pk = expf(-MS_DT / tau);
    t->leak = ms_pitch_ok(p->leak, 0.0f, 1e-8f, 0.0f) / 0.22e-6f * (1024.0f * MS_DT);       /* C6; volts per 1024 samples */
    t->khp = t->ms10 ? 9.6e-5f : 1.205e-4f;                                         /* C1 10u into 9.4k; C23 into 11.5k */
}
static inline void ms_pitch_init(ms_pitch_t *t) {
    ms_pitch_p p; ms_pitch_defaults(&p);
    memset(t, 0, sizeof *t); t->fresh = 1; t->cv = 0.25f * MS_KEY_TOP_V;
    ms_pitch_set(t, &p); t->p2 = 0.5f; t->v[0].tr = t->v[1].tr = 2.0f;           /* the phases are never reset again: the oscillators run free */
}

/* ------------------------------------------------------------------------------------------------ pitch: per sample */
/* D5, D6: the current never turns round. libm-free, and only called when the voltage moves */
static inline void ms_vco_volts(ms_vco_c *c, float v) {
    c->v = v; c->i = ms_clamp((v - c->vos) * c->g + c->ioff, 1e-4f, 1300.0f); c->l = ms_log2(c->i) - 5.3923f;
}
/* Octaves on the base to cycles per 88.2 kHz sample. The limits of ms_pitch_set() and of the jacks keep u within +-90 */
static inline float ms_vco_dt(const ms_vco_c *c, float u, int ms10) {
    int32_t n = (int32_t)(u + 128.0f); float f = u - (float)(n - 128);                          /* floor */
    union { int32_t i; float f; } w; w.i = (n - 1) << 23;
    float i = c->i * w.f * (1.0f + f * (c->e1 + f * (c->e2 + f * (c->e3 + f * c->e4))));
    i = ms_min(i, c->top);
    i = ms_min(i - i * (i - c->i) * c->rb, c->imax);                /* R15, R59 10k: 25 kHz */
    float l = ms_min(c->l + u, c->lmax);
    float per = c->k * (c->s0 + l * (c->a + c->b * l)) + c->t * i;  /* the latch: threshold sinks at low current, reset time costs at high */
    if (MS_UNLIKELY(ms10) && i > 230.0f) {                          /* R12 33k starves the core: ends at 8.3 kHz */
        float z = ms_min(i * 0.03345f, 14.34f);
        per = ms_max(per, c->k * (14.34f - z) + i * (18.292f * ms_ln(z * (1.0f / 8.02f)) + 0.03528f));
    }
    return i / per;                                                 /* 0.292 at most, by imax */
}
static inline float ms_pitch_jack(float x) { return MS_UNLIKELY(ms_bad(x)) ? 0.0f : ms_clamp(x, -15.0f, 15.0f); }

/* Once per 44.1 kHz sample, after ms_keys_tick */
static inline void ms_pitch_control(ms_pitch_t *t, const ms_keys_t *k, const ms_pitch_in *in) {
    int go = t->dirty; t->dirty = 0;                                /* set, or a knob still gliding */
    if (MS_UNLIKELY(t->moving)) {
        t->moving--; go = 1;
        for (int i = 0; i < MS_PG_N; i++) { t->gd[i] = t->moving ? t->gd[i] * t->gk : 0.0f; t->g[i] = t->gt[i] + t->gd[i]; }
        t->xon = !t->ms10 && t->g[MS_PG_XM] > 1e-5f;
    }
    /* C6 through R30, VR10 and Q23. The state is the distance still to go: float32 has no floor there, the glide always arrives. Only touch it
     * when the key changes: written every sample, -ffast-math regroups the sum as (d + cv) - cv and the floor is back, 2 cents short */
    if (MS_UNLIKELY(t->cv != k->cv)) { t->d += t->cv - k->cv; t->cv = k->cv; }
    if (MS_UNLIKELY(t->d != 0.0f)) {
        if (k->detached & t->jump & (in->silent != 0)) t->d = 0.0f;
        if (k->run | t->keep) { t->d *= t->pk; if (fabsf(t->d) < 1e-7f) t->d = 0.0f; }
    }
    if (MS_UNLIKELY(++t->tick >= 1024)) { t->tick = 0; if (!k->run && t->cv + t->d > t->leak) t->d -= t->leak; }       /* Q23, IC5 and the board */
    t->cv_out = (t->cv + t->d) * t->load;

    float b1 = t->cv_out;
    if (MS_UNLIKELY(t->kbd)) b1 = t->kbd == MS_KBD_JACK ? ms_pitch_jack(in->kbd) : t->vopen;
    float um = ms_pitch_jack(in->total) * t->g[MS_PG_MG] + ms_pitch_jack(in->freq) * t->g[MS_PG_EG];
    if (MS_UNLIKELY(go | (b1 != t->c1.v))) { ms_vco_volts(&t->c1, b1); go = 1; }
    if (!t->ms10) {
        float b2 = MS_UNLIKELY(t->cv2) ? ms_pitch_jack(in->cv2) : b1;
        if (MS_UNLIKELY(go | (b2 != t->c2.v))) { ms_vco_volts(&t->c2, b2); go = 1; }
    }
    t->d1[0] = t->d1[1]; t->d2[0] = t->d2[1]; t->u2[0] = t->u2[1];
    if (!(go | (um != t->um))) return;                              /* a steady note costs nothing more */
    t->um = um;
    float n1 = ms_vco_dt(&t->c1, t->g[MS_PG_O1] + t->kt1 * um, t->ms10);
    t->d1[0] = 0.5f * (n1 + t->d1[1]); t->d1[1] = n1;
    if (MS_UNLIKELY(t->ms10)) return;
    float u2 = t->g[MS_PG_O2] + t->kt2 * um;
    if (MS_UNLIKELY(t->xon)) {
        /* mean of 2^(x s) over the ramp is sinh(k) / k, k = x ln 2 : its log2, by series, comes off the pitch */
        float x = t->g[MS_PG_XM] * t->kt2, q = x * x * 0.480453014f;
        t->xd = x; u2 -= t->xo * q * (0.240449173f - q * (0.00801497f - q * 0.00050889f));
    } else { float n2 = ms_vco_dt(&t->c2, u2, 0); t->d2[0] = 0.5f * (n2 + t->d2[1]); t->d2[1] = n2; }
    t->u2[0] = 0.5f * (u2 + t->u2[1]); t->u2[1] = u2;
}

/* Twice per 44.1 kHz sample: half = 0, then 1 */
static inline void ms_pitch_core(ms_pitch_t *t, int half) {
    ms_ramp_t *a = &t->v[0], *b = &t->v[1];
    float d = t->d1[half], p0 = t->p1, p = p0 + d, e = 0.0f;        /* e: samples since the reset */
    int r = p >= 1.0f;
    a->ph = p0; a->dph = d; a->tr = 2.0f; a->ph_tr = 0.0f;
    if (MS_UNLIKELY(r)) { p -= 1.0f; e = ms_min(p / d, 1.0f); ms_step4(&t->s1, MS_SAW1_VPP, e); a->tr = 1.0f - e; a->ph_tr = 1.0f; }
    t->p1 = p;
    float y = ms_step4_out(&t->s1, MS_SAW1_VPP * (0.5f - p));
    float hp = t->hp1 + t->khp * (y - t->hp1); t->hp1 = hp; a->saw = y - hp; a->top = 0.5f * MS_SAW1_VPP - hp;
    if (MS_UNLIKELY(t->ms10)) return;

    float q0 = t->p2, q, da, db, tr = 2.0f, qr = 0.0f;              /* da: slope before VCO 1's reset, db: after it, or all along */
    if (MS_UNLIKELY(t->xon)) {                                      /* node 10 on the base of Q7, in units of its half swing, mean over the piece */
        float u = t->u2[half] - t->xd * t->hp1 * (2.0f / MS_SAW1_VPP);
        da = db = ms_vco_dt(&t->c2, u + t->xd * (r ? -p0 : 1.0f - p0 - p), 0);
        if (MS_UNLIKELY(r)) db = ms_vco_dt(&t->c2, u + t->xd * (1.0f - p), 0);
        t->d2[1] = db;
    } else da = db = t->d2[half];

    float dq = db;
    if (MS_UNLIKELY(r & (t->sync | t->xon))) {
        q = q0 + da * (1.0f - e);                                   /* where VCO 2 stands when VCO 1 strikes */
        if (!t->sync) dq = da + (db - da) * e;
        if (q >= 1.0f) {
            q -= 1.0f; float z = ms_min(e + q / da, 1.0f);
            ms_step4(&t->s2, MS_SAW2_VPP, z); tr = 1.0f - z; qr = 1.0f;
            if (!t->sync) dq = z > 1e-3f ? (q + db * e) / z : db;
        }
        if (t->sync) { ms_step4(&t->s2, MS_SAW2_VPP * q, e); tr = 1.0f - e; qr = q; q = 0.0f; }       /* 100 pF from the base of Q4 to the base of Q9: from any level to the top */
        q += db * e;
    } else q = q0 + db;
    if (MS_UNLIKELY(q >= 1.0f)) { q -= 1.0f; float z = ms_min(q / db, 1.0f); ms_step4(&t->s2, MS_SAW2_VPP, z); tr = 1.0f - z; qr = 1.0f; dq = db; }
    b->ph = q0; b->dph = dq; b->tr = tr; b->ph_tr = qr; t->p2 = q;
    y = ms_step4_out(&t->s2, MS_SAW2_VPP * (0.5f - q));
    hp = t->hp2 + t->khp * (y - t->hp2); t->hp2 = hp; b->saw = y - hp; b->top = 0.5f * MS_SAW2_VPP - hp;
}

#endif
