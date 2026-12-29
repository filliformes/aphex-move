/* pitch_check.c - proves ms_pitch.h against the acceptance numbers of docs/circuits/pitch.md, section 9. Author: Filliformes, MIT
 *   pitch_check [file.csv]      the file, if asked, feeds tools/circuits/pitch_compare.py */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "../src/dsp/ms20/ms_pitch.h"

static int fails;
static void line(const char *n, double got, double lo, double hi) { int ok = got >= lo && got <= hi; fails += !ok; printf("%s %-66s %12.6g   [%g .. %g]\n", ok ? "ok  " : "FAIL", n, got, lo, hi); }
static void near_(const char *n, double got, double want, double tol) { line(n, got, want - tol, want + tol); }
static double cents(double a, double b) { return 1200 * log2(a / b); }

/* ---------------------------------------------------------------- one instrument */
typedef struct { ms_keys_t k; ms_keys_p kp; ms_pitch_t t; ms_pitch_p p; ms_pitch_in in; } rig;
static void rig_init(rig *r) { memset(r, 0, sizeof *r); ms_keys_defaults(&r->kp); ms_keys_init(&r->k); ms_pitch_defaults(&r->p); ms_pitch_init(&r->t); }
static void set(rig *r) { ms_keys_set(&r->k, &r->kp); ms_pitch_set(&r->t, &r->p); }
static void tick(rig *r) { ms_keys_tick(&r->k); ms_pitch_control(&r->t, &r->k, &r->in); }
static void run(rig *r, int n) { while (n--) { tick(r); ms_pitch_core(&r->t, 0); ms_pitch_core(&r->t, 1); } }
/* pitch from the first and last full reset in n samples, Hz */
static double hz(rig *r, int v, int n) {
    double a = -1, b = 0; long c = 0;
    for (long i = 0; i < 2L * n; i++) {
        if (!(i & 1)) tick(r);
        ms_pitch_core(&r->t, (int)(i & 1));
        if (r->t.v[v].tr <= 1) { double z = (double)i + r->t.v[v].tr; if (a < 0) a = z; else c++; b = z; }
    }
    return c ? (double)c * MS_FS2 / (b - a) : 0;
}
static double tone(rig *r, int v, int note) { ms_keys_all_off(&r->k); ms_keys_on(&r->k, note); set(r); run(r, 8000); return hz(r, v, 44100); }
static double midi(double n) { return 440 * pow(2, (n - 69) / 12); }

/* ---------------------------------------------------------------- spectrum: Kaiser window, as in the simulation */
#define NF 32768
static double re[NF], im[NF], mag[NF / 2 + 1];
static double bessel(double x) { double s = 1, t = 1; for (int k = 1; k < 80; k++) { t *= x / (2 * k) * x / (2 * k); s += t; } return s; }
static void spectrum(const float *y) {
    for (int i = 0; i < NF; i++) { double z = 2.0 * i / (NF - 1) - 1; re[i] = y[i] * bessel(20 * sqrt(fmax(0, 1 - z * z))) / bessel(20); im[i] = 0; }
    for (int i = 1, j = 0; i < NF; i++) { int b = NF >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) { double q = re[i]; re[i] = re[j]; re[j] = q; } }
    for (int l = 2; l <= NF; l <<= 1) for (int k = 0; k < l / 2; k++) {
        double c = cos(-2 * M_PI * k / l), s = sin(-2 * M_PI * k / l);
        for (int i = k; i < NF; i += l) { int j = i + l / 2; double a = re[j] * c - im[j] * s, b = re[j] * s + im[j] * c; re[j] = re[i] - a; im[j] = im[i] - b; re[i] += a; im[i] += b; }
    }
    for (int i = 0; i <= NF / 2; i++) mag[i] = hypot(re[i], im[i]);
}
static double peak(double f) { double m = 0, w = (double)MS_FS2 / NF; for (int i = 0; i <= NF / 2; i++) if (fabs(i * w - f) < 6 * w && mag[i] > m) m = mag[i]; return m; }
static double alias(const float *y, double f0) {     /* worst line under 20 kHz off the harmonics of f0, dB under the strongest of the first three */
    spectrum(y); double w = (double)MS_FS2 / NF, bad = 0, top = 0;
    for (int h = 1; h < 4; h++) top = fmax(top, peak(h * f0));
    for (int i = 0; i * w < 20000; i++) { double f = i * w, d = fabs(f - f0 * floor(f / f0 + .5)); if (d > 14 * w && mag[i] > bad) bad = mag[i]; }
    return 20 * log10(bad / top);
}
static float wav[NF], wav2[NF];
/* a comparator placed on the straight ramp a VCO reports: high while the share fallen is over w. Proves that ms_ramp_t is enough for the waveshapers */
static void seg(ms_step4_t *s, double pa, double ta, double pb, double tb, double w) {     /* from pa, ta samples before the end, to pb at tb */
    if (pa <= w && pb > w) ms_step4(s, 1, (float)(ta + (tb - ta) * (w - pa) / (pb - pa)));
}
static float pulse(ms_step4_t *s, const ms_ramp_t *v, double w) {
    double p = v->ph, t = 1, end = v->ph + v->dph;
    if (v->tr <= 1) {
        if (v->ph_tr < v->ph) { double h = 1 - v->tr * (1 - p) / (1 - p + v->ph_tr); seg(s, p, t, 1, h, w); ms_step4(s, -1, (float)h); p = 0; t = h; }     /* its own reset, just before the sync */
        seg(s, p, t, v->ph_tr, 1 - v->tr, w); if (v->ph_tr > w) ms_step4(s, -1, 1 - v->tr);
        p = 0; t = 1 - v->tr; end = t * v->dph;
    }
    seg(s, p, t, end, 0, w);
    return ms_step4_out(s, end > w ? 1.0f : 0.0f);
}
static double after(const ms_ramp_t *v) { return v->tr <= 1 ? (1 - v->tr) * v->dph : v->ph + v->dph; }        /* where the next sample must start */
static double sag(const ms_ramp_t *v) { return .5 * v->pp - v->top; }

static double sec(void) { struct timespec q; clock_gettime(CLOCK_MONOTONIC, &q); return (double)q.tv_sec + 1e-9 * (double)q.tv_nsec; }
static double cost(rig *r, float mg) {      /* mg: volts of a slow ramp on TOTAL, 0 = a steady note */
    set(r); run(r, 8000); double b = 1e9; float x = 0;
    for (int k = 0; k < 5; k++) { double a = sec(); for (int i = 0; i < 88200; i++) { x += 1e-4f; if (x > 1) x -= 2; r->in.total = mg * x; run(r, 1); } b = fmin(b, sec() - a); }
    return b / 88200 * 1e9;
}

static void tuning(FILE *f) {
    rig r; rig_init(&r); double a, b, c;
    near_("1  VCO 1, 8', MIDI 48, cents from 130.81 Hz", cents(tone(&r, 0, 48), 130.81), 0, 1);
    near_("1  VCO 1, 8', MIDI 60, cents from 261.4 Hz", cents(tone(&r, 0, 60), 261.4), 0, 1);
    near_("1  VCO 1, 8', MIDI 84, cents from 1046.5 Hz", cents(tone(&r, 0, 84), 1046.5), 0, 1);
    r.p.scale1 = 0; near_("2  VCO 1, 32', MIDI 60, cents", cents(tone(&r, 0, 60), midi(60) / 4), -5, 1.5);
    r.p.scale1 = 3; near_("3  VCO 1, 4', MIDI 48, cents", cents(tone(&r, 0, 48), midi(48) * 2), 1.6, 1);
    r.p.scale1 = 2; r.p.scale2 = 0; near_("4  VCO 2, 16', MIDI 60, cents", cents(tone(&r, 1, 60), midi(60) / 2), -2.5, 1.5);
    r.p.scale2 = 3; near_("5  VCO 2, 2', MIDI 84, cents", cents(tone(&r, 1, 84), midi(84) * 4), -0.8, 1);
    r.p.scale2 = 1; r.p.scale1 = 3; a = tone(&r, 0, 84);
    r.p.base1 = 0.01792f; near_("6  4' top key, +17.92 mV on the base, cents from the octave", cents(tone(&r, 0, 84), a) - 1200, -6.6, 2);
    r.p.base1 = 0.040f; near_("7  same, +40 mV, cents from 2.23 octaves", cents(tone(&r, 0, 84), a) - 1200 * .040 / (.02585 * M_LN2), -26, 4);
    r.p.base1 = -0.080f; near_("8  same, -80 mV, cents from -4.46 octaves", cents(tone(&r, 0, 84), a) + 1200 * .080 / (.02585 * M_LN2), -5, 2);
    r.p.base1 = 0; r.p.scale1 = 2; a = tone(&r, 0, 60); b = tone(&r, 1, 60);
    r.in.freq = 1; r.p.eg = 1; near_("9  +1 V at FREQ, knob at 10, cents", cents(tone(&r, 0, 60), a), 1414, 5);
    r.p.eg = .5f; near_("10 +1 V at FREQ, knob at 5, cents", cents(tone(&r, 0, 60), a), 207, 5);
    r.p.eg = -1; near_("   knob at -10 (extension), cents", cents(tone(&r, 0, 60), a), -1414, 5); r.p.eg = 0;
    r.in.total = -1; r.p.mg = 1; near_("   -1 V at TOTAL, knob at 10, VCO 2, cents", cents(tone(&r, 1, 60), b), -1414, 5); r.p.mg = 0;
    r.p.pitch2 = ms_pitch_knob(1); near_("11 PITCH at the top, cents", cents(tone(&r, 1, 60), b), 1338, 10);
    r.p.pitch2 = ms_pitch_knob(0); near_("11 PITCH at the bottom, cents", cents(tone(&r, 1, 60), b), -1338, 10);
    r.p.pitch2 = ms_pitch_knob(.25f); near_("12 PITCH at a quarter, cents", cents(tone(&r, 1, 60), b), -535, 5);
    r.p.pitch2 = 24; near_("   PITCH extended to +24 semitones, cents", cents(tone(&r, 1, 60), b), 2400, 8);
    r.p.pitch2 = 7; a = tone(&r, 1, 60); r.p.t2 = 37; c = tone(&r, 1, 60); r.p.pitch2 = 0; double z = tone(&r, 1, 60);
    near_("24 a fifth on PITCH, Q7 +10 C, cents lost by the interval", cents(c, a) - cents(z, b), -23, 2);
    near_("24 the core alone, +10 C, cents", cents(z, b), -3.5, 2); r.p.t2 = 27;
    r.p.octave = 1; near_("   octave +1, VCO 2, cents from the octave", cents(tone(&r, 1, 60), b) - 1200, 0.9, 1); r.p.octave = 0;
    r.p.bend = 2; near_("   bend +2 semitones, cents", cents(tone(&r, 1, 60), b), 200, 1); r.p.bend = 0;
    r.p.detune2 = .5f; near_("   detune +0.5 semitone, cents", cents(tone(&r, 1, 60), b), 50, .5); r.p.detune2 = 0;
    r.p.master = 100; near_("   master tune +100 cents", cents(tone(&r, 1, 60), b), 100, .5); r.p.master = 0;
    r.p.scale_err2[1] = 3; r.p.err2 = 2; r.kp.key_err[12] = 1; near_("   scale +3, trim +2, key +1 cents", cents(tone(&r, 1, 60), b), 6, .2); r.p.scale_err2[1] = r.p.err2 = 0; r.kp.key_err[12] = 0;
    /* VCO 2 CV IN and KBD CV IN */
    a = tone(&r, 0, 60); r.p.cv2 = 1; r.in.cv2 = 4.1941f; near_("   J24 at 4.194 V: VCO 2 leaves the keyboard for C3, cents", cents(tone(&r, 1, 60), midi(72)), 0, 2.5);
    near_("   ... and VCO 1 stays, cents", cents(hz(&r, 0, 44100), a), 0.4, .3);
    r.in.cv2 = -2; line("   J24 at -2 V stops VCO 2, Hz", tone(&r, 1, 60), 0, .01); r.p.cv2 = 0;
    r.p.kbd = MS_KBD_JACK; r.in.kbd = 2.0971f; near_("   J26 at the voltage of C2, cents", cents(tone(&r, 0, 84), a), 0.8, 1);
    r.p.kbd = MS_KBD_OPEN; near_("   J26 empty, Hz", tone(&r, 0, 84), 11.8, .3); r.p.kbd = MS_KBD_KEYS;
    /* 25 */
    r.p.detune2 = -(float)(cents(b, a) - .3) / 100; tone(&r, 0, 60); double lo = 9, hi = -9, ph = 0, last = r.t.v[1].ph - r.t.v[0].ph;
    for (int i = 0; i < 44100 * 60; i++) { run(&r, 1); double q = r.t.v[1].ph - r.t.v[0].ph, dq = q - last; dq -= floor(dq + .5); ph += dq; last = q; if (i % 441000 == 440999) { double v = ph; ph = 0; lo = fmin(lo, v); hi = fmax(hi, v); } }
    near_("25 detuned by 0.3 cent: turns of beat in 10 s, slowest", lo, 10 * 261.4 * (pow(2, .3 / 1200) - 1), .05);
    near_("25 ... and fastest: no lock", hi, 10 * 261.4 * (pow(2, .3 / 1200) - 1), .05);
    /* MS-10 */
    rig_init(&r); r.p.ms10 = 1; r.p.scale1 = 3; r.p.base1 = .080f; near_("23 MS-10, 4' top key, +80 mV, cents from 8.3 kHz", cents(tone(&r, 0, 84), 8300), 0, 30);
    r.p.base1 = 0; r.p.scale1 = 2; a = tone(&r, 0, 60); near_("   MS-10, 8', MIDI 60, cents", cents(a, midi(60)), -1.5, 1);
    r.p.scale1 = 0; near_("   MS-10, 32', MIDI 48, cents", cents(tone(&r, 0, 48), midi(48) / 4), -9, 1.5); r.p.scale1 = 2;
    double kn[6] = { .51, .55, .6, .75, 1, 0 }, want[6] = { 13, 115, 251, 667, 1379, -1379 };
    for (int i = 0; i < 6; i++) { char s[80]; sprintf(s, "   MS-10 PITCH at travel %.2f, base voltage in cents", kn[i]); near_(s, 100 * ms_pitch_knob_ms10((float)kn[i]), want[i], 1); }
    r.p.pitch1 = ms_pitch_knob_ms10(1); near_("   ... and the pitch it gives at the top, core included, cents", cents(tone(&r, 0, 60), a), 1379, 10);
    line("   MS-10: VCO 2 is silent, volts", fabsf(r.t.v[1].saw) + fabsf(r.t.v[1].top) + (r.t.v[1].tr <= 1), 0, 0);
    double prev = 0, jump = 0; r.p.pitch1 = 0; r.p.scale1 = 3; r.p.base1 = .020f; tone(&r, 0, 84); for (int i = 0; i < 200; i++) { r.p.base1 = .020f + i * 1e-4f; set(&r); r.t.moving = 1; run(&r, 2); double q = r.t.v[0].dph; if (i) jump = fmax(jump, fabs(cents(q, prev) - 0)); prev = q; }
    line("   MS-10 ceiling comes in without a step: worst cents per 6.7 cents", jump, 0, 7);
    if (f) {
        rig_init(&r);
        for (int v = 0; v < 2; v++) for (int s = 0; s < 4; s++) for (int n = 48; n <= 84; n += 3) { r.p.scale1 = v ? 2 : s; r.p.scale2 = v ? s : 1; fprintf(f, "tune,%d,%d,%d,%.9g\n", v, s, n, tone(&r, v, n)); }
        r.p.scale1 = 3; r.p.scale2 = 3; for (int m = 0; m < 2; m++) { r.p.ms10 = m; for (int i = -16; i <= 20; i++) { r.p.base1 = r.p.base2 = .005f * i; for (int v = 0; v < 2 - m; v++) fprintf(f, "base,%d,%d,%.9g,%.9g\n", m, v, r.p.base1, tone(&r, v, 84)); } }
    }
}

static void shape(FILE *f) {
    rig r; rig_init(&r); tone(&r, 0, 60);
    static float ph[2][4]; double e[2] = { 0, 0 }, sy[2] = { 0, 0 }, sx[2] = { 0, 0 }, sxx[2] = { 0, 0 }, sxy[2] = { 0, 0 }; long n[2] = { 0, 0 };
    for (long i = 0; i < 88200; i++) {
        if (!(i & 1)) tick(&r);
        ms_pitch_core(&r.t, (int)(i & 1));
        for (int v = 0; v < 2; v++) {
            const ms_ramp_t *a = &r.t.v[v]; ph[v][i & 3] = a->ph; double p = ph[v][(i - MS_SAW_LAT) & 3];
            if (i > 8 && p > .05 && p < .95) { e[v] = fmax(e[v], fabs(a->saw - (a->top - a->pp * p))); double y = a->saw + sag(a); sx[v] += p; sy[v] += y; sxx[v] += p * p; sxy[v] += p * y; n[v]++; }
        }
    }
    near_("13 node 10, MIDI 60, falling: volts per turn", -(n[0] * sxy[0] - sx[0] * sy[0]) / (n[0] * sxx[0] - sx[0] * sx[0]), 5.83, .058);
    near_("14 node 11, volts per turn", -(n[1] * sxy[1] - sx[1] * sy[1]) / (n[1] * sxx[1] - sx[1] * sx[1]), 5.87, .058);
    line("   saw[n] = top - pp ph[n - MS_SAW_LAT]: worst volts", fmax(e[0], e[1]), 0, .0005);
    r.p.scale1 = 0; r.p.scale2 = 0; tone(&r, 0, 48); double h0 = 0, hm = 0, h1 = 0; long c = 0;
    for (long i = 0; i < 88200; i++) { if (!(i & 1)) tick(&r); ms_pitch_core(&r.t, (int)(i & 1)); const ms_ramp_t *a = &r.t.v[0]; if (a->tr <= 1) { h0 += sag(a); c++; } else if (a->ph < .5f && a->ph + a->dph >= .5f) hm += sag(a); }
    h1 = h0 / c; near_("15 sag at mid ramp, 32.7 Hz, % of the swing", 100 * fabs(hm / c - h1) / 5.83, 4.1, .4);
    /* spectra */
    rig_init(&r); r.p.bend = -.768f; double fr = tone(&r, 0, 84); for (int i = 0; i < NF; i++) { if (!(i & 1)) tick(&r); ms_pitch_core(&r.t, i & 1); wav[i] = r.t.v[0].saw; }
    spectrum(wav); double p1 = peak(fr); char s[80];
    for (int h = 5; h <= 15; h += 5) { sprintf(s, "16 harmonic %d of a %.0f Hz saw against 1/n, dB", h, fr); near_(s, 20 * log10(peak(h * fr) * h / p1), 0, .4); }
    r.p.bend = 0; r.p.scale1 = 3; r.p.scale2 = 2;
    for (int o = 0; o < 2; o++) for (int v = 0; v < 2; v++) {
        r.p.octave = o; fr = tone(&r, v, 84); for (int i = 0; i < NF; i++) { if (!(i & 1)) tick(&r); ms_pitch_core(&r.t, i & 1); wav[i] = r.t.v[v].saw; }
        sprintf(s, "17 worst alias, VCO %d at %.0f Hz, dB", v + 1, fr); line(s, alias(wav, fr), -200, -80);
    }
    for (int m = 0; m < 4; m++) {        /* sync alone, sync with X-Mod, then a pulse from the reported pieces, both ways */
        static ms_step4_t ps, sub; memset(&ps, 0, sizeof ps); memset(&sub, 0, sizeof sub); int q = 0;
        rig_init(&r); r.p.sync = 1; r.p.xmod = m & 1 ? 1 : 0; r.p.scale2 = 1; r.p.pitch2 = 17; fr = tone(&r, 0, 84);
        for (int i = 0; i < NF; i++) { if (!(i & 1)) tick(&r); ms_pitch_core(&r.t, i & 1); wav[i] = m < 2 ? r.t.v[1].saw : pulse(&ps, &r.t.v[1], .37);
            if (r.t.v[0].tr <= 1) { q = !q; ms_step4(&sub, q ? 5.8f : -5.8f, 1 - r.t.v[0].tr); } wav2[i] = ms_step4_out(&sub, q ? 2.9f : -2.9f); }
        const char *nm[4] = { "18 VCO 2 at 2794 Hz synced to 1047 Hz, worst alias, dB", "   ... with full X-Mod", "   a pulse placed on ms_ramp_t, synced, worst alias, dB", "   ... with full X-Mod" };
        line(nm[m], alias(wav, fr), -200, m & 1 ? -60 : -78);
        if (!m) line("   sub-oscillator from VCO 1's resets, worst alias, dB", alias(wav2, fr / 2), -200, -80);
    }
    /* sync: where and when */
    rig_init(&r); r.p.sync = 1; r.p.pitch2 = 5; tone(&r, 0, 60); double w1 = 0, w2 = 0; int ns = 0, nr = 0;
    for (int i = 0; i < 44100; i++) { if (!(i & 1)) tick(&r); ms_pitch_core(&r.t, i & 1); const ms_ramp_t *a = &r.t.v[0], *b = &r.t.v[1]; if (a->tr <= 1) { nr++; ns += b->tr == a->tr; w1 = fmax(w1, fabs(b->tr - a->tr)); w2 = fmax(w2, fabs(r.t.p2 - (1 - a->tr) * b->dph)); } }
    line("   sync: resets of VCO 1 that VCO 2 missed", nr - ns, 0, 0); line("   sync: same instant, and back to the top", fmax(w1, w2), 0, 1e-6);
    /* X-Mod: mean pitch */
    rig_init(&r); r.p.scale1 = 0; r.p.scale2 = 2; double a0 = tone(&r, 1, 60); r.p.xmod = 1; near_("   X-Mod at full, compensated: mean pitch moves by, cents", cents(tone(&r, 1, 60), a0), 0, 4);
    r.p.xmod_comp = 0; near_("   X-Mod at full, raw: mean pitch moves by, cents", cents(tone(&r, 1, 60), a0), 157, 5);
    double mn = 9, mx = 0; for (int i = 0; i < 44100; i++) { run(&r, 1); mn = fmin(mn, r.t.v[1].dph); mx = fmax(mx, r.t.v[1].dph); } near_("   X-Mod depth, octaves from foot to top", log2(mx / mn), 2.15, .05);
    if (f) {
        rig_init(&r); r.p.scale1 = 3; r.p.scale2 = 2; r.p.pitch2 = 5.3f; tone(&r, 0, 79); r.t.p1 = .1234f; r.t.p2 = .377f; memset(&r.t.s1, 0, sizeof r.t.s1); memset(&r.t.s2, 0, sizeof r.t.s2);
        for (int m = 0; m < 2; m++) {
            r.t.sync = m; if (m) { r.t.p1 = .1234f; r.t.p2 = .377f; memset(&r.t.s2, 0, sizeof r.t.s2); memset(&r.t.s1, 0, sizeof r.t.s1); }
            for (int i = 0; i < 8192; i++) { if (!(i & 1)) tick(&r); ms_pitch_core(&r.t, i & 1); fprintf(f, "%s,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g\n", m ? "sync" : "saw", r.t.d1[1], r.t.d2[1], r.t.v[0].saw + r.t.hp1, r.t.v[1].saw + r.t.hp2, r.t.v[0].ph, r.t.v[1].ph); }
        }
        rig_init(&r); r.p.scale1 = 2; r.p.scale2 = 3; tone(&r, 0, 72); r.p.xmod = .8f; tone(&r, 0, 72);
        for (int i = 0; i < 8192; i++) { if (!(i & 1)) tick(&r); ms_pitch_core(&r.t, i & 1); const ms_ramp_t *a = &r.t.v[0], *b = &r.t.v[1]; fprintf(f, "xmod,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g\n", r.t.d1[1], r.t.c2.i, r.t.u2[1], r.t.xd, a->ph, b->ph, sag(a), b->tr, b->dph); }
    }
}

static double when(rig *r, double cv, int up, int max) { for (int i = 1; i <= max; i++) { run(r, 1); if (up ? r->t.cv_out >= cv : r->t.cv_out <= cv) return i / 44.1; } return -1; }
static void glide(FILE *f) {
    rig r; const double kb = 1 - 7.5e-4; double c1 = 1.04854, c4 = 8.3883; char s[96];      /* kb: R46 under both ladders at 8' */
    near_("   portamento knob at 10, time constant, ms", 1e3 * ms_porta_tau(1), 440.2, .5); near_("   ... at 0", 1e3 * ms_porta_tau(0), .2, .01);
    for (int up = 1; up >= 0; up--) {
        double a = up ? c1 : c4, b = up ? c4 : c1; rig_init(&r); ms_keys_on(&r.k, up ? 48 : 84); set(&r); run(&r, 20000); r.p.porta = ms_porta_tau(1); set(&r);
        ms_keys_on(&r.k, up ? 84 : 48); if (!up) ms_keys_off(&r.k, 84);
        rig q = r; sprintf(s, "19 glide of three octaves %s: half after, ms", up ? "up" : "down"); near_(s, when(&q, sqrt(a * b) * kb, up, 200000), up ? 133 : 591, up ? 4 : 17.7);
        q = r; sprintf(s, "20 same, within 5 cents after, s"); near_(s, 1e-3 * when(&q, b * kb * pow(2, (up ? -5 : 5) / 1200.), up, 400000), up ? 2.52 : 3.43, up ? .0756 : .103);
        if (f) { q = r; for (int i = 0; i < 100; i++) { run(&q, 1000); fprintf(f, "glide,%d,%d,%.9g\n", up, (i + 1) * 1000, q.t.cv_out / kb); } }
        run(&r, 9000); ms_keys_all_off(&r.k); rig m = r; double z = r.t.cv_out; run(&r, 44100); sprintf(s, "21 released in mid glide %s: moves in 1 s, cents", up ? "up" : "down"); line(s, fabs(cents(r.t.cv_out, z)), 0, 1);
        m.p.freeze = 0; set(&m); run(&m, 44100 * 5); sprintf(s, "   ... with `freeze` off it arrives, cents away"); line(s, fabs(cents(m.t.cv_out, b * kb)), 0, .1);
        m = r; m.p.leak = 50e-12f; set(&m); run(&m, 441000); if (!up) { sprintf(s, "   leak of 50 pA, mV per second"); near_(s, 100 * (r.t.cv_out - m.t.cv_out), .227, .01); }
        if (up) { m = r; ms_keys_on(&m.k, 60); z = m.t.cv_out; run(&m, 2); line("   detached note, machine: starts from the held voltage, cents", fabs(cents(m.t.cv_out, z)), 0, 1);
            m = r; m.p.jump = 1; set(&m); m.in.silent = 1; ms_keys_on(&m.k, 60); run(&m, 1); line("   detached note, `jump`, silent: on pitch at once, cents", fabs(cents(m.t.cv_out, 2.0971 * kb)), 0, .1);
            m = r; m.p.jump = 1; set(&m); ms_keys_on(&m.k, 60); run(&m, 1); line("   ... but glides while the voice still sounds, cents", fabs(cents(m.t.cv_out, z)), 0, 1);
            m = r; m.p.porta = 0; set(&m); ms_keys_on(&m.k, 60); ms_keys_off(&m.k, 60); run(&m, 200); line("   knob at 0, a tap inside one block still arrives, cents", fabs(cents(m.t.cv_out, 2.0971 * kb)), 0, .1); }
    }
    /* knobs */
    rig_init(&r); ms_keys_on(&r.k, 60); set(&r); run(&r, 9000); double d0 = r.t.d2[1], big = 0, last = d0; r.p.pitch2 = 12; set(&r); double t95 = 0;
    for (int i = 0; i < 9000; i++) { tick(&r); big = fmax(big, cents(r.t.d2[1], last)); last = r.t.d2[1]; if (!t95 && cents(last, d0) > 1140) t95 = i / 44.1; }
    line("   PITCH jumps by an octave: largest step, cents", big, 0, 3); near_("   ... 95 % there after, ms", t95, 30, 2);
}

/* a string of events: +60 press, -60 release, 0 = all off. Returns note, triggers, gate */
static void play(rig *r, int gap, const int *e, int n, int *note, int *trg, int *gate) {
    for (int i = 0; i < n; i++) { if (e[i] > 0) ms_keys_on(&r->k, e[i]); else if (e[i] < 0) ms_keys_off(&r->k, -e[i]); else ms_keys_all_off(&r->k);
        trg[i] = 0; for (int j = 0; j < gap; j++) { ms_keys_tick(&r->k); trg[i] += r->k.new_key; } note[i] = r->k.note; gate[i] = r->k.gate; }
}
static void expect(const char *s, int mode, int real, int gap, const int *e, int n, const int *wn, const int *wt, const int *wg) {
    rig r; rig_init(&r); r.kp.mode = mode; r.kp.real_timing = real; set(&r); int a[32], b[32], c[32], bad = 0; play(&r, gap, e, n, a, b, c);
    for (int i = 0; i < n; i++) bad += (a[i] != wn[i]) + (b[i] != wt[i]) + (c[i] != wg[i]);
    line(s, bad, 0, 0); if (bad) for (int i = 0; i < n; i++) printf("       event %d: note %d (%d) triggers %d (%d) gate %d (%d)\n", e[i], a[i], wn[i], b[i], wt[i], c[i], wg[i]);
}
#define A(...) (const int[]){ __VA_ARGS__ }
static void keys(FILE *f) {
    for (int real = 0; real < 2; real++) { int g = real ? 1000 : 5; char s[96]; const char *w = real ? ", real timing" : "";
        sprintf(s, "22 HIGH: 60, +67, -67, -60%s: mistakes", w); expect(s, MS_KEYS_HIGH, real, g, A(60, 67, -67, -60), 4, A(60, 67, 60, 60), A(1, 0, 0, 0), A(1, 1, 1, 0));
        sprintf(s, "   HIGH: a lower key changes nothing%s", w); expect(s, MS_KEYS_HIGH, real, g, A(67, 60, -67, 72, -60, -72), 6, A(67, 67, 60, 72, 72, 72), A(1, 0, 0, 0, 0, 0), A(1, 1, 1, 1, 1, 0));
        sprintf(s, "   LAST: newest key, fall back without trigger%s", w); expect(s, MS_KEYS_LAST, real, g, A(60, 67, 62, -62, -67, 64, -60, -64), 8, A(60, 67, 62, 67, 60, 64, 64, 64), A(1, 1, 1, 0, 0, 1, 0, 0), A(1, 1, 1, 1, 1, 1, 1, 0));
    }
    expect("   a lost note-off: the same key again plays, one release frees it", MS_KEYS_HIGH, 0, 5, A(60, 60, -60, 60, 67, 60, 67, -67, -60, -60), 10, A(60, 60, 60, 60, 67, 67, 67, 60, 60, 60), A(1, 1, 0, 1, 0, 0, 0, 0, 0, 0), A(1, 1, 0, 1, 1, 1, 1, 1, 0, 0));
    expect("   all notes off, unknown releases, notes out of range", MS_KEYS_LAST, 0, 5, A(60, 64, 0, -64, -70, 200, 65, 0), 8, A(60, 64, 64, 64, 64, 64, 65, 65), A(1, 1, 0, 0, 0, 0, 1, 0), A(1, 1, 0, 0, 0, 0, 1, 0));
    rig r; rig_init(&r); r.kp.mode = MS_KEYS_LAST; set(&r); int bad = 0; for (int i = 0; i < 40; i++) { ms_keys_on(&r.k, 30 + i); ms_keys_tick(&r.k); } bad += r.k.n != 16; for (int i = 39; i > 24; i--) { ms_keys_off(&r.k, 30 + i); ms_keys_tick(&r.k); bad += r.k.note != 29 + i; } ms_keys_off(&r.k, 54); ms_keys_tick(&r.k); bad += r.k.gate;
    line("   40 keys down, 16 kept, the newest: mistakes", bad, 0, 0);
    ms_rng_t q = { 5 }; bad = 0; for (int i = 0; i < 300000; i++) { uint32_t z = ms_rand(&q); if (z & 1) ms_keys_on(&r.k, (int)((z >> 8) & 255) - 60); else ms_keys_off(&r.k, (int)((z >> 8) & 255) - 60); if ((z >> 20) == 7) ms_keys_all_off(&r.k); if ((z >> 20) < 3) { r.kp.mode ^= 1; r.kp.real_timing = (int)((z >> 3) & 1); set(&r); } ms_keys_tick(&r.k); bad += r.k.n < 0 || r.k.n > 16 || ms_bad(r.k.cv) || r.k.cv <= 0 || r.k.note < 0 || r.k.note > 127; }
    line("   300000 random events: broken states", bad, 0, 0);
    /* the machine's own timing */
    rig_init(&r); r.kp.real_timing = 1; set(&r); run(&r, 500); int t; ms_keys_on(&r.k, 72); for (t = 0; !r.k.new_key && t < 2000; t++) run(&r, 1); near_("   real timing: trigger after, ms", t / 44.1, 8.4, .1);
    r.kp.real_timing = 0; set(&r); r.kp.real_timing = 1; set(&r); run(&r, 2000); ms_keys_all_off(&r.k); for (t = 0; r.k.gate && t < 2000; t++) run(&r, 1); near_("   real timing: release after, ms", t / 44.1, 8.45, .1);
    struct { int a, b; double leaves, there; } o[4] = { { 48, 84, 8.6, 11.3 }, { 60, 61, 2.8, 3.5 }, { 60, 72, 8.1, 9.8 }, { 84, 48, 10.8, 13.5 } };      /* lines K1 */
    for (int i = 0; i < 4; i++) { rig_init(&r); r.kp.real_timing = 1; r.kp.mode = MS_KEYS_LAST; set(&r); ms_keys_on(&r.k, o[i].a); run(&r, 9000); if (!i) { ms_keys_all_off(&r.k); run(&r, 9000); } double v = r.t.cv_out, w = 0, st = 0; ms_keys_on(&r.k, o[i].b);
        for (t = 1; t < 2000; t++) { run(&r, 1); double c = r.t.cv_out, goal = r.k.target * r.t.load; if (!w && fabs(c - v) > .05 * fabs(goal - v)) w = t / 44.1; if (!st && fabs(cents(c, goal)) < 5) st = t / 44.1; }
        char s[96]; sprintf(s, "   real timing, %d to %d%s: pitch leaves after, ms", o[i].a, o[i].b, i ? " overlapped" : " from rest"); near_(s, w, o[i].leaves, .5); near_("   ... within 5 cents after, ms", st, o[i].there, .8); if (f) fprintf(f, "wait,%d,%d,%d,%.4g,%.4g\n", i > 0, o[i].a, o[i].b, w, st); }
    rig_init(&r); r.kp.real_timing = 1; set(&r); ms_keys_on(&r.k, 60); run(&r, 2000); int n = 0; ms_keys_off(&r.k, 60); for (t = 0; t < 88; t++) { run(&r, 1); n += r.k.new_key; } ms_keys_on(&r.k, 62); for (t = 0; t < 2000; t++) { run(&r, 1); n += r.k.new_key; }
    line("   real timing: triggers after a gap of 2 ms", n, 0, 0);
}

static float rnd(ms_rng_t *q, float lo, float hi) { return lo + (hi - lo) * (.5f + .5f * ms_white(q)); }
static void abuse(void) {
    rig r; rig_init(&r); ms_rng_t q = { 99 }; double top = 0, vmax = 0, gap = 0, want[2] = { 0, 0 }; long bad = 0; int was10 = 0;
    for (int b = 0; b < 20 * 44100 / 128; b++) {
        uint32_t z = ms_rand(&q); if (z & 1) ms_keys_on(&r.k, (int)((z >> 8) & 127)); if (z & 6) ms_keys_off(&r.k, (int)((z >> 16) & 127));
        ms_pitch_p *p = &r.p; p->ms10 = (z >> 24) == 3; p->scale1 = (int)rnd(&q, 0, 3.99f); p->scale2 = (int)rnd(&q, 0, 3.99f); p->octave = (int)rnd(&q, -3.9f, 3.9f); p->master = rnd(&q, -212, 212); p->pitch1 = rnd(&q, -24, 24); p->pitch2 = rnd(&q, -24, 24);
        p->mg = rnd(&q, -1, 1); p->eg = rnd(&q, -1, 1); p->porta = rnd(&q, 0, .44f); p->kbd = (z >> 27) == 1 ? 1 : (z >> 27) == 2 ? 2 : 0; p->cv2 = (z >> 25 & 7) == 1; p->detune2 = rnd(&q, -1, 1); p->bend = rnd(&q, -12, 12); p->sync = z >> 9 & 1; p->xmod = z & 1024 ? rnd(&q, 0, 1) : 0;
        p->xmod_comp = z >> 11 & 1; p->freeze = z >> 12 & 1; p->jump = z >> 13 & 1; p->t1 = rnd(&q, 10, 45); p->t2 = rnd(&q, 10, 45); p->base1 = rnd(&q, -.01f, .01f); p->base2 = rnd(&q, -.01f, .01f); p->leak = rnd(&q, 0, 1e-9f); r.kp.mode = z >> 14 & 1; r.kp.real_timing = z >> 15 & 1;
        set(&r); float am = z & 65536 ? 15 : 2.5f;
        for (int i = 0; i < 128; i++) { r.in.total = am * ms_white(&q); r.in.freq = am * ms_white(&q); r.in.kbd = am * ms_white(&q); r.in.cv2 = am * ms_white(&q); r.in.silent = z >> 17 & 1; tick(&r);
            for (int h = 0; h < 2; h++) { ms_pitch_core(&r.t, h); for (int v = 0; v < 2; v++) { const ms_ramp_t *a = &r.t.v[v]; if (v && p->ms10) continue;
                bad += ms_bad(a->saw) || ms_bad(a->top) || ms_bad(a->ph) || a->ph < 0 || a->ph >= 1 || a->dph < 0 || a->tr < 0 || (a->tr > 1 && a->tr != 2) || a->ph_tr < 0 || a->ph_tr > 1;
                if ((b || i || h) && !(v && was10)) gap = fmax(gap, fabs(a->ph - want[v]));
                want[v] = after(a); top = fmax(top, a->dph); vmax = fmax(vmax, fabsf(a->saw)); } was10 = p->ms10; } }
    }
    line("20 s of random parameters: broken samples", (double)bad, 0, 0); line("   largest dt, cycles per sample", top, 0, .45); line("   largest saw, volts", vmax, 2, 9);
    line("   ph, dph and tr tell where the next sample starts: worst miss, turns", gap, 0, 1e-3);
    /* non-finite and absurd inputs, then recovery */
    rig_init(&r); double f1 = tone(&r, 0, 60), f2 = tone(&r, 1, 60); const float evil[6] = { NAN, INFINITY, -INFINITY, 1e38f, -1e38f, -0.0f }; ms_pitch_p clean = r.p; bad = 0;
    for (int i = 0; i < 60; i++) { r.p = clean; float x = evil[i % 6]; r.p.master = x; r.p.pitch1 = r.p.pitch2 = x; r.p.mg = r.p.eg = i & 1 ? x : 1; r.p.porta = x; r.p.detune2 = r.p.bend = x; r.p.xmod = i & 2 ? x : 1; r.p.t1 = r.p.t2 = x; r.p.base1 = r.p.base2 = x; r.p.err1 = r.p.vos2 = x; r.p.scale_err1[2] = x; r.p.mg_gain = x; r.p.leak = x; r.p.kbd = i % 3; r.p.cv2 = i & 1; r.p.scale1 = i * 1000 - 30000; r.p.octave = -r.p.scale1; r.kp.key_err[12] = x; r.p.sync = i & 1;
        set(&r); for (int j = 0; j < 500; j++) { r.in.total = evil[ms_rand(&q) % 6]; r.in.freq = evil[ms_rand(&q) % 6]; r.in.kbd = evil[ms_rand(&q) % 6]; r.in.cv2 = evil[ms_rand(&q) % 6]; run(&r, 1); for (int v = 0; v < 2; v++) bad += ms_bad(r.t.v[v].saw) || ms_bad(r.t.v[v].top) || ms_bad(r.t.d) || r.t.v[v].dph > .45f || r.t.v[v].ph < 0 || r.t.v[v].ph >= 1; } }
    line("NaN, infinities and 1e38 on every input: broken samples", (double)bad, 0, 0);
    r.p = clean; r.kp.key_err[12] = 0; memset(&r.in, 0, sizeof r.in); double b1 = tone(&r, 0, 60), b2 = hz(&r, 1, 44100); if (fabs(cents(b1, f1)) > .02) printf("       VCO 1 %g Hz, was %g; VCO 2 %g Hz, was %g; d %g cv %g run %d key %d\n", b1, f1, b2, f2, r.t.d, r.t.cv, r.k.run, r.k.note);
    line("   back in tune afterwards, cents", fmax(fabs(cents(b1, f1)), fabs(cents(b2, f2))), 0, .02);
    run(&r, 44100); line("   and centred: sag, volts", fabs(sag(&r.t.v[0])), 0, .05);
}

int main(int argc, char **argv) {
    FILE *f = argc > 1 ? fopen(argv[1], "w") : NULL; if (argc > 1 && !f) { perror(argv[1]); return 2; }
    tuning(f); shape(f); glide(f); keys(f); abuse(); if (f) fclose(f);
    rig r; rig_init(&r); ms_keys_on(&r.k, 60); r.p.mg = .5f; double z = cost(&r, 0), a = cost(&r, 2.5f); r.p.sync = 1; double b = cost(&r, 2.5f); r.p.xmod = .7f; double c = cost(&r, 2.5f);
    rig_init(&r); ms_keys_on(&r.k, 60); r.p.ms10 = 1; r.p.mg = .5f; double d = cost(&r, 2.5f);
    printf("     time per 44.1 kHz sample, keys + both VCOs: steady note %.1f ns, MG running %.1f, and sync %.1f, and X-Mod %.1f; MS-10 with MG %.1f\n", z, a, b, c, d);
    double e = sec(); for (int i = 0; i < 100000; i++) { r.p.master = (float)(i & 63); ms_pitch_set(&r.t, &r.p); } printf("     ms_pitch_set %.0f ns\n", (sec() - e) * 1e4);
    printf("%s\n", fails ? "FAILED" : "all passed"); return fails != 0;
}
