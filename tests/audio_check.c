/* audio_check.c - acceptance of ms_audio.h against docs/circuits/audio.md, section 7. Author: Filliformes, MIT
 * With a file name as argument it also writes the signals that tools/circuits/audio_compare.py reads. */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "../src/dsp/ms20/ms_audio.h"
#include "../src/dsp/ms20/ms_pitch.h"
static int fails, lines;
static void line(const char *n, double got, double lo, double hi) { int ok = got >= lo && got <= hi; fails += !ok; lines++; printf("%s %-74s %12.6g   [%g .. %g]\n", ok ? "ok  " : "FAIL", n, got, lo, hi); }
static void tol(const char *n, double got, double want, double t) { line(n, got, want - t, want + t); }
static void pct(const char *n, double got, double want, double p) { line(n, got, want - fabs(want) * p / 100, want + fabs(want) * p / 100); }
static void info(const char *n, double got) { printf("     %-74s %12.6g\n", n, got); }
static double db(double r) { return 20 * log10(fabs(r) + 1e-30); }
static double now(void) { struct timespec a; clock_gettime(CLOCK_MONOTONIC, &a); return a.tv_sec + 1e-9 * a.tv_nsec; }
static const double PI2 = 6.283185307179586;
#define FS2 88200.0
#define NF 65536
static ms_audio_t T, T2;
static double X[4 * NF], Y[4 * NF];

/* ---------------------------------------------------------------- oscillators: a phase each, VCO 2 may be struck by VCO 1. Saw as in ms_pitch.h */
typedef struct { double p, d; ms_step4_t s; } osc;
static void osc_tick(osc *o, ms_ramp_t *r, float top, float pp, const ms_ramp_t *master) {
    double p = o->p, e = p + o->d; r->ph = (float)p; r->dph = (float)o->d; r->top = top; r->pp = pp; r->tr = 2; r->ph_tr = 0;
    if (master && master->tr <= 1) {
        double a = master->tr, q = p + o->d * a;
        if (q >= 1) { q -= 1; ms_step4(&o->s, pp, (float)(1 - (1 - p) / o->d)); }
        ms_step4(&o->s, (float)(pp * q), (float)(1 - a)); r->tr = (float)a; r->ph_tr = (float)q; e = o->d * (1 - a);
    } else if (e >= 1) { r->tr = (float)((1 - p) / o->d); r->ph_tr = 1; e -= 1; ms_step4(&o->s, pp, 1 - r->tr); }
    o->p = e; r->saw = ms_step4_out(&o->s, (float)(top - pp * e));
}
static osc O1, O2; static ms_ramp_t R1, R2; static int sync_on;
static void osc_set(double f1, double f2) { memset(&O1, 0, sizeof O1); O2 = O1; O1.d = f1 / FS2; O2.d = f2 / FS2; O2.p = 0.3; }
static void osc_both(void) { osc_tick(&O1, &R1, 2.913f, 5.826f, 0); osc_tick(&O2, &R2, 2.936f, 5.872f, sync_on ? &R1 : 0); }
static ms_audio_in IN = { 5, 0, 1, 0 };
static void mix_run(const ms_audio_p *p, double f1, double f2, double *o, int n) {      /* node 13 */
    ms_audio_init(&T, p); osc_set(f1, f2); int pre = 20000;
    for (int i = -pre; i < n; i++) { osc_both(); if (!(i & 1)) ms_audio_control(&T, &IN); float y = ms_audio_mix(&T, &R1, &R2, 0); if (i >= 0) o[i] = y; }
}
static double co(int k) { return k * FS2 / NF; }                /* frequencies that fit NF samples exactly */

/* ---------------------------------------------------------------- measures */
static double amp(const double *v, int n, double f) {
    double re = 0, im = 0, c = cos(PI2 * f / FS2), s = sin(PI2 * f / FS2), a = 1, b = 0;
    for (int i = 0; i < n; i++) { re += v[i] * a; im += v[i] * b; double t = a * c - b * s; b = a * s + b * c; a = t; }
    return 2 * sqrt(re * re + im * im) / n;
}
static double span(const double *v, int n) { double a = 1e9, b = -1e9; for (int i = 0; i < n; i++) { if (v[i] < a) a = v[i]; if (v[i] > b) b = v[i]; } return b - a; }
static double mean(const double *v, int n) { double s = 0; for (int i = 0; i < n; i++) s += v[i]; return s / n; }
static double rms(const double *v, int n) { double m = mean(v, n), s = 0; for (int i = 0; i < n; i++) s += (v[i] - m) * (v[i] - m); return sqrt(s / n); }
static double re_[NF], im_[NF];
static void fft(double *re, double *im, int n) {
    for (int i = 1, j = 0; i < n; i++) { int b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) { double t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; } }
    for (int l = 2; l <= n; l <<= 1) for (int k = 0; k < l / 2; k++) { double c = cos(PI2 * k / l), s = -sin(PI2 * k / l);
        for (int i = k; i < n; i += l) { double *a = re + i, *b = im + i, x = a[l / 2] * c - b[l / 2] * s, y = a[l / 2] * s + b[l / 2] * c; a[l / 2] = *a - x; b[l / 2] = *b - y; *a += x; *b += y; } }
}
/* energy that is not on a multiple of bin k0, 20 Hz to 18 kHz, against the energy that is. As split() in audio_sim.py */
static double alias(const double *v, int k0) {
    for (int i = 0; i < NF; i++) { re_[i] = v[i]; im_[i] = 0; }
    fft(re_, im_, NF); double on = 0, off = 0; int top = (int)(18000 / co(1));
    for (int k = 15; k < top; k++) { double e = re_[k] * re_[k] + im_[k] * im_[k]; if (k % k0) off += e; else on += e; }
    return 10 * log10(off / on + 1e-30);
}
static double psd[4];
static void spectrum(const double *v, int segs, const double *f, const double *half, int nf) {      /* mean power around f, per bin */
    for (int j = 0; j < nf; j++) psd[j] = 0;
    for (int s = 0; s < segs; s++) {
        for (int i = 0; i < NF; i++) { re_[i] = v[s * NF + i] * (0.5 - 0.5 * cos(PI2 * i / NF)); im_[i] = 0; }
        fft(re_, im_, NF);
        for (int j = 0; j < nf; j++) { double e = 0; int a = (int)((f[j] - half[j]) / co(1)), b = (int)((f[j] + half[j]) / co(1)); for (int k = a; k <= b; k++) e += re_[k] * re_[k] + im_[k] * im_[k]; psd[j] += e / (b - a + 1); }
    }
}
/* the VCA alone: a sine at node 18, steady envelope */
static double H[6];
static void vca_sine(const ms_audio_p *p, double f, double a, double env, double gain) {
    ms_audio_init(&T, p); ms_audio_in in = { (float)env, (float)gain, 1, 0 }; int n = 44100;
    for (int i = -44100 * 2; i < n; i++) { if (!(i & 1)) ms_audio_control(&T, &in); float y = ms_audio_vca(&T, (float)(a * sin(PI2 * f * (i + 88200 * 4) / FS2))); if (i >= 0) X[i] = y; }
    for (int h = 1; h < 6; h++) H[h] = amp(X, n, h * f);
}
/* ---------------------------------------------------------------- comparator, by brute force: 400 steps per sample, true tanh, same window */
static double ref_v, ref_a, ref_y1, ref_y2, ref_y3;
static double ref_comp(const ms_ramp_t *r, double vth) {
    const int M = 400; double S = 1e6 / FS2, K = PI2 * 3, A = 0, B = 0, cut[4] = { 0, 1, 1, 1 }, from[3] = { r->ph, 0, 0 }; int n = 1;
    if (r->tr <= 1) { if (r->ph_tr < r->ph) cut[n++] = r->tr * (1 - r->ph) / (1 - r->ph + r->ph_tr); cut[n++] = r->tr; }      /* own reset, then sync */
    for (int q = 0; q < n; q++) { double h = (cut[q + 1] - cut[q]) / M;
        for (int j = 0; j < M; j++) {
            double t = (j + 0.5) * h, p = from[q] + r->dph * t, u = ref_v; t += cut[q];
            ref_v += S * h * tanh(K * (vth - (r->top - r->pp * p))); ref_v = ref_v > 13.5 ? 13.5 : (ref_v < -13.5 ? -13.5 : ref_v);
            double m = 0.5 * (u + ref_v) * h; A += m * t; B += m * (1 - t);
        } }
    double y = ref_a + B; ref_a = A; double o = 7. / 6 * ref_y2 - (ref_y1 + ref_y3) / 12; ref_y3 = ref_y2; ref_y2 = ref_y1; ref_y1 = y; return o;
}
static double comp_error(double f1, double f2, double vth, int sync) {      /* worst difference on the pin of VCO 2's comparator, dB under 13.5 V */
    ms_comp_t c; osc_set(f1, f2); O2.p = 0.37; sync_on = sync; double w = 0; osc_both();
    ms_comp_start(&c, &R2, (float)vth); ref_v = c.v; ref_a = c.a; ref_y1 = ref_y2 = ref_y3 = c.v;
    for (int i = 0; i < 6000; i++) { osc_both(); double a = ms_comp_out(&c, ms_comp_tick(&c, &R2, (float)vth, 18.8495559f, 11.3378685f, 1, 0)), b = ref_comp(&R2, vth); if (i > 10 && fabs(a - b) > w) w = fabs(a - b); }
    sync_on = 0; return db(w / 13.5);
}

/* the same with the oscillators of ms_pitch.h: sync, X-Mod, sagging tops, both VCOs, moving threshold */
static double real_error(double *lost) {
    static ms_pitch_t P; ms_keys_t K; ms_pitch_p pp; ms_pitch_in in = { 0, 0, 0, 0, 0 }; ms_comp_t c[2]; double w = 0; int edges = 0, resets = 0;
    static double sv[2][5]; ms_keys_init(&K); ms_pitch_init(&P); ms_pitch_defaults(&pp); pp.sync = 1; pp.xmod = 0.4f; pp.pitch2 = 9; pp.porta = 0.05f; ms_pitch_set(&P, &pp);
    for (int i = 0; i < 9000; i++) {
        if (i % 1500 == 0) ms_keys_on(&K, 40 + (i / 1500) * 12);
        in.total = (float)(1.5 * sin(PI2 * 5 * i / 44100)); ms_keys_tick(&K); ms_pitch_control(&P, &K, &in);
        for (int h = 0; h < 2; h++) { ms_pitch_core(&P, h);
            for (int v = 0; v < 2; v++) { double th = 1.2 * sin(PI2 * 3 * i / 44100 + v); const ms_ramp_t *r = &P.v[v];
                if (i == 0 && h == 0) { ms_comp_start(&c[v], r, (float)th); sv[v][0] = c[v].v; sv[v][1] = c[v].a; sv[v][2] = sv[v][3] = sv[v][4] = c[v].v; }
                double a = ms_comp_out(&c[v], ms_comp_tick(&c[v], r, (float)th, 18.8495559f, 11.3378685f, 1, 1)); edges += v == 0 ? c[v].nt : 0; c[v].nt = 0; resets += v == 0 && r->tr <= 1;
                ref_v = sv[v][0]; ref_a = sv[v][1]; ref_y1 = sv[v][2]; ref_y2 = sv[v][3]; ref_y3 = sv[v][4];
                double b = ref_comp(r, th); sv[v][0] = ref_v; sv[v][1] = ref_a; sv[v][2] = ref_y1; sv[v][3] = ref_y2; sv[v][4] = ref_y3;
                if (i > 10 && fabs(a - b) > w) w = fabs(a - b); } }
    }
    *lost = 2 * resets - edges; return db(w / 13.5);
}
/* the pair Q3, Q4 solved directly: pair_cur() of docs/circuits/audio.md 5.11 */
static double pair_cur(double vs, double vbt, double ve) {
    const double VT = .02585, Is = 7e-14, BF = 350, BR = 4.5, Rs = 206.25, Rbt = 330909.1; double lo = (vs < 0 ? vs : 0) - .001, hi = (vs > 0 ? vs : 0) + .02, e = exp(-ve / VT), q = 1, F = 0, y = 60;
    for (int n = 0; n < 40; n++) { double vc = .5 * (lo + hi); q = exp(-vc / VT); double K = Rbt * Is * (2 * e / BF + (1 + q) / BR), a = vbt / VT, b = log((vbt + .2) / K); y = a < b ? a : b; if (y < -20) y = -20;
        for (int k = 8; k; k--) { double E = K * exp(y); y -= (E + VT * y - vbt) / (E + VT); }
        F = Is * exp(y); if (vc + Rs * F * (e - q * (1 + 1 / BR)) > vs) hi = vc; else lo = vc; }
    return F * (2 * e * (1 + 1 / BF) - q - 1);
}
static double poly(const float *c, int n, double x) { double y = 0; while (n--) y = y * x + c[n]; return y; }

/* ---------------------------------------------------------------- files for audio_compare.py */
static FILE *csv;
static void out_row(const char *c, int i, double v) { fprintf(csv, "%s,%d,%.9g\n", c, i, v); }
static double env_note(double t) { return t < 0.02 ? 5 * (1 - exp(-t / 0.001)) : 5 * exp(-(t - 0.02) / 0.004); }
static void write_csv(const char *path) {
    csv = fopen(path, "w"); if (!csv) { printf("cannot write %s\n", path); exit(1); }
    static const float veg[8] = { 0.5f, 0.61f, 0.7f, 0.85f, 1.03f, 2.02f, 3.5f, 5.0f }; char n[64]; ms_audio_p p = ms_audio_default();
    for (int m = 0; m < MS_MACHINES; m++) { p.machine = m; ms_audio_init(&T, &p);
        for (int e = 0; e < 8; e++) { ms_audio_in in = { veg[e], 0, 1, 0 }; T.v35 = 0; ms_audio_control(&T, &in); snprintf(n, sizeof n, "curve%d_%.2f", m, veg[e]);
            for (int i = 0; i <= 80; i++) { double x = -1 + i / 40.0, w = x * 2 / 16 / (5 * MS_VT); out_row(n, i, m == MS_M20L ? poly(T.c, 12, w / sqrt(1 + w * w)) : poly(T.c, 8, x)); } }
        for (int f = 0; f < 5; f++) { static const double fq[5] = { 0, 200, 2000, -1, 40 }; ms_audio_init(&T, &p); snprintf(n, sizeof n, "note%d_%d", m, f);       /* thump, notes, instant gate */
            for (int i = 0; i < 3969; i++) { double t = (i + 1) / FS2; ms_audio_in in = { (float)(f == 4 ? 5 : f == 3 ? (t < 0.02 ? 5 : 0) : env_note(t)), 0, 1, 0 }; if (!(i & 1)) ms_audio_control(&T, &in);
                out_row(n, i, ms_audio_vca(&T, (float)(f == 4 ? (m == MS_M20L ? 3 : 0.5) * (sin(PI2 * 40 * t) >= 0 ? 1 : -1) : fq[f] > 0 ? (m == MS_M20L ? 1 : 0.5) * sin(PI2 * fq[f] * t) : 0))); } } }
    static const int cf[6] = { 116, 440, 1660, 3728, 440, 1660 }; p = ms_audio_default(); p.wave1 = MS_W1_PULSE;
    for (int c = 0; c < 6; c++) { ms_comp_t q; osc_set(cf[c], 1); osc_both(); float th = c > 3 ? 2.6f : 0; ms_comp_start(&q, &R1, th); snprintf(n, sizeof n, "comp%d_%g", cf[c], th);
        for (int i = 0; i < 44100; i++) { osc_both(); float y = ms_comp_out(&q, ms_comp_tick(&q, &R1, th, 18.8495559f, 11.3378685f, 1, 0)); if (i >= 22050) out_row(n, i - 22050, y); } }
    p.wave1 = MS_W1_TRI; mix_run(&p, 440, 1, X, 22050); for (int i = 0; i < 22050; i++) out_row("tri440", i, X[i]);
    fclose(csv);
}

/* ---------------------------------------------------------------- random parameters */
static uint32_t seed = 12345; static float rnd(void) { seed = seed * 1664525u + 1013904223u; return (float)(seed >> 8) / 16777216.0f; }
static ms_audio_p random_p(void) {
    ms_audio_p p = ms_audio_default(); p.machine = rnd() < 0.05f ? (int)(rnd() * MS_MACHINES) : T.p.machine; p.wave1 = (int)(rnd() * 4); p.wave2 = (int)(rnd() * 4); p.pw = rnd(); p.pwm_jack = rnd() < 0.3f; p.vth2 = 6 * rnd() - 3;
    p.mix1 = rnd() < 0.3f ? 0 : rnd(); p.mix2 = rnd() < 0.3f ? 0 : rnd(); p.mix_sub = rnd() < 0.5f ? 0 : rnd(); p.mix_noise = rnd() < 0.5f ? 0 : rnd(); p.noise_color = (int)(rnd() * 3); p.noise_jacks = rnd() < 0.2f;
    p.drive = 1 + 9 * rnd(); p.fb = rnd() < 0.5f ? 0 : rnd(); p.volume = rnd(); p.bass_lock = rnd() < 0.5f; p.thump = rnd(); p.bright = rnd(); p.mixer10 = rnd() < 0.5f; p.level_hold = rnd() < 0.5f;
    p.br = 3 + 3.5f * rnd(); p.rank = rnd() < 0.5f; p.temp = 10 + 40 * rnd(); p.tol_gbw = 0.75f + 0.5f * rnd(); p.tol_slew = 0.5f + rnd(); p.tol_pw = 0.95f + 0.12f * rnd(); p.tol_vth2 = 0.24f * rnd() - 0.12f; p.tol_c35 = 0.7f + 0.7f * rnd();
    return p;
}

int main(int argc, char **argv) {
    if (argc > 1) { write_csv(argv[1]); return 0; }
    ms_audio_p d = ms_audio_default(), p; double a, b; char s[128];

    printf("-- section 7, waveshapers and mixer\n");
    int k110 = 82; double f110 = co(k110);
    p = d; mix_run(&p, f110, 1, X, NF); double saw10 = amp(X, NF, f110); pct("1  saw at node 13, knob 10, Vpp (fundamental x pi)", M_PI * saw10, 1.94, 2);
    p.wave1 = MS_W1_TRI; mix_run(&p, f110, 1, X, NF); pct("1  triangle, Vpp", span(X, NF), 1.92, 2);
    p.wave1 = MS_W1_PULSE; mix_run(&p, f110, 1, X, NF); double pul10 = amp(X, NF, f110); pct("1  pulse, Vpp (fundamental x pi/2)", M_PI / 2 * pul10, 1.52, 2);
    p = d; p.mix1 = 0; p.mix2 = 1; p.wave2 = MS_W2_RING; mix_run(&p, co(300), co(41), X, NF); pct("2  ring, Vpp (rms x 2)", 2 * rms(X, NF), 1.21, 2);
    p = d; p.mix1 = 0.5f; mix_run(&p, f110, 1, X, NF); tol("3  saw, knob 5 against 10, dB", db(amp(X, NF, f110) / saw10), -13.3, 0.3);
    p.wave1 = MS_W1_PULSE; mix_run(&p, f110, 1, X, NF); tol("3  pulse, knob 5 against 10, dB", db(amp(X, NF, f110) / pul10), -16.2, 0.3);
    static const float kn[3] = { 0, 0.4f, 0.7f }; static const double wd[3] = { 49.9, 26.0, 8.1 };
    for (int i = 0; i < 3; i++) { p = d; p.wave1 = MS_W1_PULSE; p.pw = kn[i]; mix_run(&p, co(25), 1, X, NF); snprintf(s, sizeof s, "4  PW %g of 10: width, %%", 10 * kn[i]); tol(s, 50 * (1 + mean(X, NF) / (0.7617 / 1.0)), wd[i], 0.5); }
    p.pw = 0.85f; mix_run(&p, f110, 1, X, NF); line("5  PW 8.5: what is left, dB against the pulse", db(span(X, NF) / 1.52), -300, -80);
    p = d; p.wave1 = MS_W1_PULSE; mix_run(&p, co(41), 1, X, NF); a = b = 0;
    for (int h = 1; h * co(41) < 10000; h++) if (h * co(41) >= 6000) { double e = amp(X, NF, h * co(41)), id = h & 1 ? 4 / M_PI / h * 0.7617 : 0; a += e * e; b += id * id; }
    tol("6  square 55 Hz, 6 to 10 kHz against an ideal square, dB", 10 * log10(a / b), -2.4, 0.3);
    p = d; p.mix1 = 0; p.mix2 = 1; p.wave2 = MS_W2_NARROW; osc_set(1, 440); ms_audio_init(&T, &p);
    mix_run(&p, 1, co(327), X, NF); tol("7  VCO 2 narrow pulse, 440 Hz: width, % (from the mean)", 50 * (1 + mean(X, NF) / 0.7617), 4.2, 0.4);
    static const double nf_[2] = { 2000.37, 4000.71 }, sw[2] = { 17.8, 8.9 };
    for (int j = 0; j < 2; j++) { ms_comp_t c; osc_set(1, nf_[j]); double lo = 99, vt = 2.936 * (1 - 2 * 0.042); osc_both(); ms_comp_start(&c, &R2, (float)vt);
        for (int i = 0; i < 400000; i++) { osc_both(); ms_comp_tick(&c, &R2, (float)vt, 18.8495559f, 11.3378685f, 1, 0); if (i > 1000 && c.v < lo) lo = c.v; }
        snprintf(s, sizeof s, "8  4.2 %% pulse at %.0f Hz, swing at the op-amp, V", nf_[j]); pct(s, 13.5 - lo, sw[j], 5); }
    p = d; p.wave1 = MS_W1_TRI; mix_run(&p, f110, 1, X, NF); a = amp(X, NF, f110);
    tol("9  triangle, harmonic 2, dB", db(amp(X, NF, 2 * f110) / a), -27.3, 0.5); tol("9  harmonic 3", db(amp(X, NF, 3 * f110) / a), -21.3, 0.5); tol("9  harmonic 4", db(amp(X, NF, 4 * f110) / a), -32.0, 0.5);
    p = d; p.mix2 = 1; p.wave2 = MS_W2_RING; p.mix1 = 0; p.pw = 0.3f; p.wave1 = MS_W1_TRI; mix_run(&p, 311, 207, X, NF); p.wave1 = MS_W1_SAW; mix_run(&p, 311, 207, Y, NF);
    a = 0; for (int i = 0; i < NF; i++) a = fmax(a, fabs(X[i] - Y[i])); line("10 ring with VCO 1 on triangle and on saw: difference, V", a, 0, 0);
    p.pw = 0.9f; mix_run(&p, co(231), co(154), X, NF); p.wave2 = MS_W2_SQUARE; mix_run(&p, co(231), co(154), Y, NF); a = 0;
    for (int h = 1; h < 12; h += 2) { double e = db(amp(X, NF, h * co(154)) / 0.6036 / (amp(Y, NF, h * co(154)) / 0.7617)); if (fabs(e) > fabs(a)) a = e; }
    tol("11 ring with PW at 9 against VCO 2's square, harmonics to 2.3 kHz, worst dB", a, 0, 0.3); line("11 and nothing of VCO 1 in it, dB", alias(X, 154), -300, -60);
    p = d; p.wave1 = MS_W1_PULSE; mix_run(&p, co(1233), 1, X, NF); line("12 aliasing under 18 kHz: square 1660 Hz, dB (recipe -74)", alias(X, 1233), -300, -71);
    p = d; p.mix1 = 0; p.mix2 = 1; p.wave2 = MS_W2_RING; p.pw = 0; mix_run(&p, co(4 * 309), co(3 * 309), X, NF); line("12 ring 1664 x 1248 Hz, dB (recipe -55)", alias(X, 309), -300, -52);
    static const double hz[4] = { 1000, 10000, 15000, 100 }, hw[4] = { 300, 1000, 1000, 40 };
    p = d; p.wave1 = MS_W1_NOISE; ms_audio_init(&T, &p); osc_set(1, 1); static double Z[24 * NF];
    for (int c = 0; c < 3; c++) {
        p = d; p.mix1 = c ? 0 : 1; p.wave1 = MS_W1_NOISE; p.mix_noise = c ? 1 : 0; p.noise_color = c; ms_audio_init(&T, &p);
        for (int i = -400000; i < 24 * NF; i++) { if (!(i & 1)) ms_audio_control(&T, &IN); float y = ms_audio_mix(&T, &R1, &R2, 0); if (i >= 0) Z[i] = y; }
        spectrum(Z, 24, hz, hw, 4); double r1 = 10 * log10(psd[1] / psd[0]), r2 = 10 * log10(psd[2] / psd[0]), r3 = 10 * log10(psd[3] / psd[0]);
        if (c == 0) { tol("13 white, 10 kHz against 1 kHz, dB", r1, -0.5, 0.5); tol("13 white, 15 kHz", r2, -1.3, 0.5); pct("   white at node 13, knob 10, V rms (0.66 x 0.98)", rms(Z, 24 * NF), 0.65, 3); }
        if (c == 1) { tol("14 the machine's pink, 100 Hz against 1 kHz, dB", r3, 19.6, 0.7); tol("14 the machine's pink, 10 kHz", r1, -20.2, 0.7); pct("   its level, V rms", rms(Z, 24 * NF), 0.775, 6); }
        if (c == 2) { tol("   true pink, 100 Hz against 1 kHz, dB", r3, 10, 0.5); tol("   true pink, 10 kHz (white's own -0.5 in it)", r1, -10.4, 0.5); pct("   its level, V rms", rms(Z, 24 * NF), 0.775, 6); }
    }

    printf("-- section 7, VCA and output\n");
    vca_sine(&d, 1000, 0.1, 5, 0); double g5 = H[1] / 0.1; pct("15 gain at 1 kHz, 0.1 V, envelope 5 V", g5, 3.51, 2); vca_sine(&d, 1000, 0.1, 1, 0); pct("15 envelope 1 V", H[1] / 0.1, 0.468, 2);
    vca_sine(&d, 5600, 0.1, 5, 0); pct("16 at 5.6 kHz, 5 V", H[1] / 0.1, 2.65, 3); vca_sine(&d, 5600, 0.1, 1, 0); pct("16 at 5.6 kHz, 1 V", H[1] / 0.1, 0.394, 3);
    vca_sine(&d, 30, 0.1, 5, 0); pct("17 at 30 Hz, 5 V", H[1] / 0.1, 3.30, 3);
    vca_sine(&d, 1000, 0.02, 5, 0); a = H[1]; vca_sine(&d, 1000, 0.02, 0.6, 0); tol("18 envelope 0.6 V against 5 V, dB", db(H[1] / a), -28.5, 0.5); vca_sine(&d, 1000, 0.02, 0.4, 0); tol("18 envelope 0.4 V, dB", db(H[1] / a), -50.2, 2);
    vca_sine(&d, 200, 0.5, 5, 0); tol("19 sine 200 Hz, 0.5 V, envelope 5 V: H2, dB", db(H[2] / H[1]), -21.4, 0.3); tol("19 H3", db(H[3] / H[1]), -50.5, 1);
    vca_sine(&d, 200, 0.5, 1, 0); tol("20 envelope 1 V: H2", db(H[2] / H[1]), -19.7, 0.3); tol("20 H3", db(H[3] / H[1]), -43.0, 1);
    vca_sine(&d, 200, 0.65, 5, 0); a = b = 0; for (int i = 0; i < 44100; i++) { a = fmax(a, X[i]); b = fmin(b, X[i]); } pct("21 sine 0.65 V: upper peak, V", a, 1.99, 2); pct("21 lower peak, V", b, -2.49, 2);
    for (int c = 0; c < 4; c++) {                               /* thump: instant, 1 ms; with the flag at 0 */
        p = d; p.thump = c < 2; ms_audio_init(&T, &p); a = 0;
        for (int i = 0; i < 1764; i++) { ms_audio_in in = { (float)(c & 1 ? 5 * (1 - exp(-(i + 1) / 88.2)) : 5), 0, 1, 0 }; if (!(i & 1)) ms_audio_control(&T, &in); a = fmin(a, ms_audio_vca(&T, 0)); }
        if (c < 2) pct(c ? "22 thump, 1 ms attack, V" : "22 thump, instant attack, V", a, c ? -0.132 : -0.163, 3); else tol(c == 3 ? "   thump = 0, 1 ms attack, V" : "   thump = 0, instant attack, V", a, 0, 1e-6);
    }
    p = d; p.machine = MS_M10; vca_sine(&p, 1000, 0.05, 5, 0); pct("23 MS-10, gain at 1 kHz, 0.05 V, envelope 5 V", H[1] / 0.05, 9.03, 2); vca_sine(&p, 200, 0.3, 5, 0); tol("23 MS-10, H2 of 200 Hz at 0.3 V, dB", db(H[2] / H[1]), -19.3, 0.5);
    static const float vo[3] = { 1, 0.7f, 0.5f }; static const double vg[3] = { 0.656, 0.305, 0.210 }, vf[3] = { 54.8, 27.6, 20.9 };
    for (int l = 0; l < 2; l++) for (int j = 0; j < 3; j++) {
        p = d; p.bass_lock = l; p.volume = vo[j]; double r[2]; for (int f = 0; f < 2; f++) { ms_audio_init(&T, &p); int n = 88200; for (int i = -n; i < n; i++) { float y = ms_audio_out(&T, (float)sin(PI2 * (f ? 30 : 3000) * (i + 2 * n) / FS2)); if (i >= 0) X[i] = y; } r[f] = amp(X, n, f ? 30 : 3000); }
        if (!l) { snprintf(s, sizeof s, "24 volume %g: gain", 10 * vo[j]); pct(s, r[0], vg[j], 1); }
        snprintf(s, sizeof s, "%s volume %g, bass_lock %d: corner, Hz", l ? "  " : "24", 10 * vo[j], l); pct(s, 30 * sqrt(r[0] * r[0] / (r[1] * r[1]) - 1), l ? 27.6 : vf[j], 1);
    }
    vca_sine(&d, 1000, 0.02, 5, 0); a = H[1]; vca_sine(&d, 1000, 0.02, 0, 5); tol("25 INITIAL GAIN 5 V against envelope 5 V, dB", db(H[1] / a), 0.8, 0.2);

    printf("-- section 7, later VCA (KLM-307)\n"); ms_audio_p L = d; L.machine = MS_M20L;
    vca_sine(&L, 1000, 0.1, 5, 0); double gl = H[1] / 0.1; pct("26 gain, 0.1 V at 1 kHz, envelope 5 V", gl, 2.67, 2); vca_sine(&L, 1000, 0.1, 1, 0); pct("26 envelope 1 V", H[1] / 0.1, 0.372, 2);
    vca_sine(&L, 100, 0.1, 5, 0); pct("27 at 100 Hz", H[1] / 0.1, 4.44, 2); vca_sine(&L, 30, 0.1, 5, 0); pct("27 at 30 Hz", H[1] / 0.1, 3.58, 2); vca_sine(&L, 5000, 0.1, 5, 0); pct("28 at 5 kHz", H[1] / 0.1, 2.54, 2); vca_sine(&L, 15000, 0.1, 5, 0); pct("28 at 15 kHz", H[1] / 0.1, 2.31, 8);
    vca_sine(&L, 1000, 0.1, 0.6, 0); tol("29 envelope 0.6 V against 5 V, dB", db(H[1] / 0.1 / gl), -28.4, 0.5); vca_sine(&L, 1000, 0.1, 0.4, 0); tol("29 envelope 0.4 V, dB", db(H[1] / 0.1 / gl), -50.8, 2);
    static const struct { const char *n; double f, a, e, g, h2, h3, tg, t2; } ls[] = { { "30 sine 1 kHz, 1 V, envelope 5 V", 1000, 1, 5, 2.28, -36.6, -25.1, 2, 1 }, { "31 the same at 1 V of envelope", 1000, 1, 1, 0.297, -29.7, -22.5, 2, 0.5 },
        { "32 sine 200 Hz, 0.5 V, 5 V", 200, 0.5, 5, 3.68, -31.1, -38.3, 2, 1 }, { "33 sine 55 Hz, 1 V, 5 V", 55, 1, 5, 3.84, -14.2, -23.0, 2, 0.5 }, { "34 sine 4 kHz, 1 V, 5 V", 4000, 1, 5, 2.18, -26.9, -24.9, 4, 2 } };
    for (int j = 0; j < 5; j++) { vca_sine(&L, ls[j].f, ls[j].a, ls[j].e, 0); snprintf(s, sizeof s, "%s: gain", ls[j].n); pct(s, H[1] / ls[j].a, ls[j].g, ls[j].tg); snprintf(s, sizeof s, "%.2s H2, dB", ls[j].n); tol(s, db(H[2] / H[1]), ls[j].h2, ls[j].t2); snprintf(s, sizeof s, "%.2s H3, dB", ls[j].n); tol(s, db(H[3] / H[1]), ls[j].h3, 0.5); }
    for (int c = 0; c < 2; c++) { ms_audio_init(&T, &L); a = 0; for (int i = 0; i < 1764; i++) { ms_audio_in in = { (float)(c ? 5 * (1 - exp(-(i + 1) / 88.2)) : 5), 0, 1, 0 }; if (!(i & 1)) ms_audio_control(&T, &in); a = fmin(a, ms_audio_vca(&T, 0)); } pct(c ? "35 thump, 1 ms attack, V" : "35 thump, instant attack, V", a, c ? -0.074 : -0.085, 3); }
    static const char *tn[3] = { "   thump when the gate closes at once, V: MS-20 (circuit +0.002)", "   MS-10 (+0.003)", "   later MS-20 (+0.001)" };
    for (int m = 0; m < 3; m++) { p = d; p.machine = m; ms_audio_init(&T, &p); a = b = 0; for (int i = 0; i < 6000; i++) { ms_audio_in in = { i < 1764 ? 5 : 0, 0, 1, 0 }; if (!(i & 1)) ms_audio_control(&T, &in); double y = ms_audio_vca(&T, 0); if (i > 1800) { a = fmax(a, y); b = fmin(b, y); } } line(tn[m], a - b, 0, 0.005); }
    static const double en[3] = { -2.8, 3, 13 }, ev[3] = { 2.83, -2.67, -2.68 }; for (int j = 0; j < 3; j++) { double w = en[j] / 16 / (5 * .02585); snprintf(s, sizeof s, "36 curve at 5 V x 50k, node 18 at %g V", en[j]); pct(s, -5e4 * poly(ms_vca2_table[MS_VCA_5V], 12, w / sqrt(1 + w * w)), ev[j], 1); }
    ms_audio_init(&T, &L); for (int i = -44100; i < 44100; i++) { if (!(i & 1)) ms_audio_control(&T, &IN); double q = (i + 44100) * 220 / FS2; float y = ms_audio_vca(&T, (float)(-0.93 * (1 - 2 * (q - floor(q))))); if (i >= 0) X[i] = y; }
    pct("37 saw 220 Hz, +-0.93 V: Vpp", span(X, 44100), 4.56, 3); pct("37 V rms", rms(X, 44100), 1.61, 3);
    vca_sine(&L, 1000, 0.1, 0.46, 0); tol("38 envelope 0.46 V against 5 V, dB", db(H[1] / 0.1 / gl), -40, 1);
    for (int l = 0; l < 2; l++) for (int j = 0; j < 2; j++) { p = L; p.bass_lock = l; p.volume = vo[j]; double q[2]; for (int f = 0; f < 2; f++) { ms_audio_init(&T, &p); int n = 88200; for (int i = -n; i < n; i++) { float y = ms_audio_out(&T, (float)sin(PI2 * (f ? 5 : 3000) * (i + 2 * n) / FS2)); if (i >= 0) X[i] = y; } q[f] = amp(X, n, f ? 5 : 3000); }
        if (!l) { snprintf(s, sizeof s, "39 volume %g: gain", 10 * vo[j]); pct(s, q[0], vg[j], 1); }
        snprintf(s, sizeof s, "%s volume %g, bass_lock %d: corner, Hz", l ? "  " : "39", 10 * vo[j], l); pct(s, 5 * sqrt(q[0] * q[0] / (q[1] * q[1]) - 1), l || j ? 2.76 : 5.48, 1); }
    vca_sine(&L, 1000, 0.02, 5, 0); a = H[1]; vca_sine(&L, 1000, 0.02, 0, 5); tol("40 INITIAL GAIN 5 V against envelope 5 V, dB", db(H[1] / a), 2.1, 0.2);
    { double w = 0, wg = 0; for (int q = 0; q < MS_VCA_ROWS; q += 4) { double vb = ms_vca_row_volts(q) / 1.1, top = 0, e = 0; for (int i = -28; i <= 130; i += 3) { double v = i / 10.0, x = v / 16 / (5 * .02585), I = pair_cur(v / 16, vb, 0); top = fmax(top, fabs(I)); e = fmax(e, fabs(I - poly(ms_vca2_table[q], 12, x / sqrt(1 + x * x)))); } if (q > 4) { w = fmax(w, e / top); wg = fmax(wg, fabs(ms_vca2_table[q][12] / ((pair_cur(0, vb, -1e-4) - pair_cur(0, vb, 1e-4)) / 2e-4) - 1)); } }
      line("   ms_vca2_table.h against pair_cur() of the document, 0.5 V and up, dB", db(w), -200, -70); line("   its conductances, worst relative error", wg, 0, 1e-3); }
    { static const double br[4] = { 3, 4.5, 5.5, 6.5 }; for (int m = 0; m < 2; m++) { double w = 0; for (int q = 0; q < 8; q++) for (int ro = 6; ro < MS_VCA_ROWS; ro++) { const ms_machine_t *M = &ms_machine[m]; float c[8]; ms_vca_row(M, q & 1, br[q >> 1], ro, c); double k = M->Rb / (M->Ra + M->Rb), top = 0, e = 0;
        for (double u = -1.1 * k / .02585; u < 8; u += 0.07) { double I, x = ms_vca_point(M->Ra * k, M->Rp[q & 1] + 1e6 / 11, br[q >> 1], ms_vca_row_volts(ro) / 1.1, u, &I) / k; if (fabs(x) > 1) continue; top = fmax(top, fabs(I)); e = fmax(e, fabs(I - poly(c, 8, x))); } w = fmax(w, e / top); }
        line(m ? "   MS-10 rows against the transistor, br 3 to 6.5, both ranks, dB" : "   early MS-20 rows against the transistor, br 3 to 6.5, both ranks, dB", db(w), -200, m ? -70 : -100); } }

    printf("-- comparators against brute force (400 steps between two events, true tanh)\n");
    line("55 Hz, threshold 0, worst error, dB under the rail", comp_error(10, 55, 0, 0), -300, -60); line("440 Hz, 2.6 V", comp_error(10, 440, 2.6, 0), -300, -60);
    line("1660 Hz, 1 V", comp_error(10, 1660, 1, 0), -300, -60); line("7040 Hz, 0 V", comp_error(10, 7040, 0, 0), -300, -60); line("16 kHz, -1 V", comp_error(10, 16000, -1, 0), -300, -60);
    line("struck by 1047 Hz, itself at 2794 Hz, 0 V", comp_error(1047, 2794, 0, 1), -300, -60); line("struck by 3100 Hz, itself at 11 kHz, 1.5 V", comp_error(3100, 11000, 1.5, 1), -300, -60);

    b = real_error(&a); line("oscillators of ms_pitch.h, sync + X-Mod + MG, thresholds moving: worst error", b, -300, -60); line("   and edges of VCO 1's comparator missed", a, -1, 1);

    printf("-- everything else\n");
    static const int hi_[4] = { 1555, 2770, 5201, 7801 }; for (int c = 0; c < 4; c++) { p = d; p.wave1 = MS_W1_PULSE; mix_run(&p, co(hi_[c]), 1, X, NF); snprintf(s, sizeof s, "square %.0f Hz, aliasing under 18 kHz, dB", co(hi_[c])); line(s, alias(X, hi_[c]), -300, -50); }
    p = d; p.mix1 = 0; p.mix2 = 1; p.wave2 = MS_W2_RING; mix_run(&p, co(4 * 1300), co(3 * 1300), X, NF); line("ring 7000 x 5250 Hz, aliasing, dB (recipe with 8 steps -63, 4 steps -51)", alias(X, 1300), -300, -51);
    p = d; p.wave1 = MS_W1_TRI; mix_run(&p, co(1236), 1, X, NF); line("triangle 1664 Hz, aliasing, dB (recipe -78)", alias(X, 1236), -300, -75);
    p = d; p.mix1 = 0; p.mix2 = 1; p.wave2 = MS_W2_SQUARE; sync_on = 1; mix_run(&p, co(778), co(2076), X, NF); sync_on = 0; line("square 2794 Hz struck by 1047 Hz, aliasing, dB", alias(X, 778), -300, -55);
    p = d; p.wave1 = MS_W1_PULSE; p.mix2 = 1; p.wave2 = MS_W2_SAW; mix_run(&p, f110, 1, X, NF);
    { double c1 = 0, s1 = 0, c2 = 0, s2 = 0; p.mix2 = 0; mix_run(&p, co(1000), 1, X, NF); p.wave1 = MS_W1_SAW; mix_run(&p, co(1000), 1, Y, NF);       /* phases of the fundamentals: square and saw fall together at the reset */
      for (int i = 0; i < NF; i++) { double w = PI2 * 1000 * i / NF; c1 += X[i] * cos(w); s1 += X[i] * sin(w); c2 += Y[i] * cos(w); s2 += Y[i] * sin(w); }
      double e = remainder(atan2(c1, s1) - atan2(c2, s2) + M_PI, PI2) / PI2 / co(1000) * 1e6; tol("pulse against saw, lateness, us (its slew: 15 us on average)", fabs(e), 15, 7); }
    p = d; p.mix1 = 0; p.mix_sub = 1; mix_run(&p, co(2 * k110), 1, X, NF); pct("sub: half the pitch, Vpp (fundamental x pi/2)", M_PI / 2 * amp(X, NF, f110), 1.52, 2); line("sub, 1660 Hz played, aliasing, dB", (mix_run(&p, co(2 * 617), 1, X, NF), alias(X, 617)), -300, -71);
    p = d; p.drive = 10; mix_run(&p, f110, 1, X, NF); pct("Drive 10 on one saw: Vpp (9.7 V each way, not yet at the rail)", M_PI * amp(X, NF, f110), 19.4, 2); p.mix2 = 1; mix_run(&p, f110, co(83), X, NF); line("Drive 10 on two saws: held by the rails, V", span(X, NF) / 2, 13.4999, 13.5001);
    p = d; p.machine = MS_M10; static const double pin3[4] = { 6.6, 4.98, 3.72, 0 }; static const char *wn[3] = { "triangle", "saw", "pulse" };
    for (int w = 0; w < 3; w++) { p.wave1 = w; mix_run(&p, f110, 1, X, NF); snprintf(s, sizeof s, "MS-10 pin 3, %s, mV pp", wn[w]); pct(s, 1e3 * (w == 0 ? span(X, NF) : amp(X, NF, f110) * (w == 1 ? M_PI : M_PI / 2)), pin3[w], 2); }
    p.wave1 = MS_W1_SAW; p.mix1 = 0; mix_run(&p, f110, 1, X, NF); pct("MS-10, VCO 1 LEVEL at 0, machine: still there, mV pp", 1e3 * M_PI * amp(X, NF, f110), 4.98, 2); p.mixer10 = 1; mix_run(&p, f110, 1, X, NF); line("MS-10, mixer10 = 1: silent, V", span(X, NF), 0, 0);
    p = d; p.machine = MS_M10; p.wave1 = MS_W1_PULSE; p.pw = 0.80f; mix_run(&p, f110, 1, X, NF); a = span(X, NF); p.pw = 0.84f; mix_run(&p, f110, 1, X, NF); line("MS-10 pulse ends between 0.80 and 0.84 of the knob (recipe 0.823)", a > 3e-3 && span(X, NF) < 1e-9, 1, 1);
    p.pw = 1; p.pwm_jack = 1; IN.pwm = 1.0f; mix_run(&p, co(25), 1, X, NF); IN.pwm = 0; tol("MS-10, 1 V in EXT PWM, PW 10: width, %", 50 * (1 - mean(X, NF) / 1.855e-3), 50 * (1 - 1.691 / 2.913), 0.5);

    /* flags and unit tolerances */
    p = d; p.bright = 1; vca_sine(&p, 1000, 0.02, 5, 0); a = H[1]; double fp = 18000; vca_sine(&p, fp, 0.02, 5, 0); tol("bright 1: 18 kHz against 1 kHz, dB", db(H[1] / a), -3.0, 0.4); p.bright = 0; vca_sine(&p, 1000, 0.02, 5, 0); a = H[1]; vca_sine(&p, fp, 0.02, 5, 0); info("bright 0: the same", db(H[1] / a));
    for (int m = 0; m < 3; m++) for (int c = 0; c < 2; c++) { double w = 0; for (int j = 0; j < 2; j++) { p = d; p.machine = m; p.br = j ? 6.5f : 3; p.level_hold = c; ms_audio_init(&T, &p); int n = 44100; for (int i = -n; i < n; i++) { if (!(i & 1)) ms_audio_control(&T, &IN); float y = ms_audio_out(&T, ms_audio_vca(&T, (float)(0.01 * sin(PI2 * 1000 * (i + n) / FS2)))); if (i >= 0) X[i] = y; } w = db(amp(X, n, 1000)) - w; }
        snprintf(s, sizeof s, "%s, br 6.5 against 3, level_hold %d, dB", m ? m == 2 ? "later MS-20" : "MS-10" : "MS-20", c); if (c) tol(s, w, 0, 0.4); else line(s, w, 4, 7); }
    vca_sine(&d, 1000, 0.02, 0.7, 0); a = H[1]; p = d; p.temp = 37; vca_sine(&p, 1000, 0.02, 0.7, 0); tol("10 K warmer at 0.7 V of envelope, dB (circuit +0.95 with 0.2 of level)", db(H[1] / a), 0.75, 0.15);
    static const float vv[2] = { 0.46f, 0.22f }; for (int j = 0; j < 2; j++) { ms_audio_init(&T, &d); ms_audio_in in = { 5, 0, vv[j], 0 }; for (int i = 0; i < 88200; i++) { if (!(i & 1)) ms_audio_control(&T, &in); float y = ms_audio_vca(&T, (float)(0.02 * sin(PI2 * 1000 * i / FS2))); if (i >= 44100) X[i - 44100] = y; } tol(j ? "velocity share 0.22, dB" : "velocity share 0.46, dB", db(amp(X, 44100, 1000) / 0.02 / g5), j ? -12 : -6, 0.4); }
    IN.vel = 1;

    p = d; p.br = 6.4f; p.rank = 1; p.level_hold = 0; vca_sine(&p, 1000, 0.1, 5, 0); pct("the other grade (R124 1M, br 6.4): the same gain", H[1] / 0.1, g5, 1);
    for (int m = 0; m < 3; m++) for (int c = 0; c < 2; c++) { p = d; p.machine = m; p.volume = 1; p.bass_lock = 0; ms_audio_init(&T, &p); a = 0; ms_audio_in in = { 5.41f, (float)(5 * c), 1, 0 };
        for (int i = 0; i < 88200; i++) { if (!(i & 1)) ms_audio_control(&T, &in); a = fmax(a, fabs(ms_audio_out(&T, ms_audio_vca(&T, (float)((m == 2 ? 13 : c ? 1 : 0.65) * sin(PI2 * 220 * i / FS2)))) * (m == 2 ? MS_VCA2_MATCH : 1) / (m == MS_M10 ? MS_AUDIO_FS10 : MS_AUDIO_FS20))); }
        static const char *nm[3] = { "MS-20, node 18 at 0.65 V, volume 10: share of a digital 1.0", "MS-10, the same", "later MS-20 driven to its ceiling, with its level factor" };
        if (!c) line(nm[m], a, 0.2, 1); else info(m == 2 ? "   and INITIAL GAIN at 5 V" : "   at 1 V, with INITIAL GAIN at 5 V", a); }
    { double e_[2]; for (int m = 0; m < 2; m++) { p = d; p.machine = m ? MS_M20L : MS_M20; ms_audio_init(&T, &p); for (int i = -44100; i < 44100; i++) { if (!(i & 1)) ms_audio_control(&T, &IN); double q = (i + 44100) * 220 / FS2; q -= floor(q); float y = ms_audio_vca(&T, (float)(m ? -0.93 * (1 - 2 * q) : 0.163 * (1 - 2 * q))); if (i >= 0) X[i] = y; } e_[m] = rms(X, 44100) * (m ? MS_VCA2_MATCH : 1); } tol("one saw, later against early with the level factor, dB", db(e_[1] / e_[0]), 0, 0.2); }

    /* feedback: sign and size of the loop, through a filter gain of 0.168 (MS-20) */
    for (int m = 0; m < 2; m++) { p = d; p.machine = m; p.mix1 = 0; p.mixer10 = 1; p.fb = 1; ms_audio_init(&T, &p); T.u = m ? 1e-6f : 0.01f; float v = ms_audio_mix(&T, &R1, &R2, 0); pct(m ? "FB on the MS-10: volts at pin 3 per volt at IC7b (inverted once)" : "FB: volts at node 13 per volt at IC11b (IC5 and IC8a: straight)", v / T.u, m ? -0.909091 * 106.38 * 0.0099 : 3.77, 1); }

    /* a table built a few rows at a time is the same table; the switch of machine costs nothing */
    p = d; p.br = 5.5f; ms_audio_init(&T, &d); ms_audio_set(&T, &p); int calls = 0; double worst; do { ms_audio_build(&T, 4); calls++; } while (T.todo); ms_audio_init(&T2, &p); line("table built 4 rows per block equals the one built at once", memcmp(T.tab, T2.tab, sizeof T.tab), 0, 0); info("blocks it takes", calls);
    p = d; ms_audio_init(&T, &p); p.machine = MS_M10; ms_audio_set(&T, &p); line("after a change of machine, rows to build", T.todo, 0, 0);
    ms_audio_init(&T, &d); osc_set(110, 1); double jump = 0, usual = 0, was = 0; for (int i = 0; i < 88200; i++) { osc_both(); if (i % 9000 == 8999) { p.machine = (T.m + 1) % 3; ms_audio_set(&T, &p); } if (!(i & 1)) ms_audio_control(&T, &IN); double y = ms_audio_mix(&T, &R1, &R2, 0); y = ms_audio_out(&T, ms_audio_vca(&T, (float)(T.m == MS_M10 ? y * 58.4 : (T.m == MS_M20L ? -0.95 : 0.168) * y))); if (i % 9000 == 8999) jump = fmax(jump, fabs(y - was)); else if (T.m == MS_M20) usual = fmax(usual, fabs(y - was)); was = y; }
    line("change of machine under a saw: step at the output, share of the saw's own", jump / usual, 0, 0.1);

    /* clicks */
    p = d; p.wave1 = MS_W1_SAW; ms_audio_init(&T, &p); osc_set(110, 1); float last = 0, big = 0, normal = 0;
    for (int i = 0; i < 88200; i++) { osc_both(); if (i % 1000 == 500 && i > 40000) { p.wave1 = p.wave1 == MS_W1_TRI ? MS_W1_PULSE : MS_W1_TRI; ms_audio_set(&T, &p); } if (!(i & 1)) ms_audio_control(&T, &IN); float y = ms_audio_mix(&T, &R1, &R2, 0); if (i > 100 && i < 40000) normal = fmaxf(normal, fabsf(y - last)); if (i >= 40000 && i % 1000 == 500) big = fmaxf(big, fabsf(y - last)); last = y; }
    line("change of wave: step at the switch against the saw's own, ratio", big / normal, 0, 0.35);
    ms_audio_init(&T, &d); osc_set(110, 1); big = 0; p = d; for (int i = 0; i < 88200; i++) { if (i == 44100) { p.volume = 0.2f; p.mix1 = 0.3f; p.drive = 4; ms_audio_set(&T, &p); } if (!(i & 1)) ms_audio_control(&T, &IN); R1.saw = 1; float y = ms_audio_out(&T, ms_audio_vca(&T, 0.1f * T.g[MS_AG_V1])); if (i > 44000) big = fmaxf(big, fabsf(y - last)); last = y; }
    line("three knobs jump at once: largest step in one sample, V", big, 0, 2e-3);
    ms_audio_init(&T, &d); p = d; p.volume = 1; ms_audio_set(&T, &p); int n20 = 0; while (T.g[MS_AG_VOL] < 0.7f + 0.95f * 0.3f) { ms_audio_control(&T, &IN); n20++; } tol("knob, time to 95 %, ms", n20 / 44.1, 21, 2);

    /* sources that are off do not run, and come back without a jump */
    p = d; p.mix1 = 0; ms_audio_init(&T, &p); { ms_audio_p q = d; q.mix1 = 0; q.mix2 = 1; q.wave2 = MS_W2_RING; mix_run(&q, 700, 500, X, NF); a = 0; for (int i = 0; i < NF; i++) a = fmax(a, fabs(X[i])); } ms_audio_init(&T, &p); line("nothing up in the mixer: sources running", T.use, 0, 0); p.wave2 = MS_W2_RING; ms_audio_set(&T, &p); osc_both(); ms_audio_mix(&T, &R1, &R2, 0); p.mix2 = 1; ms_audio_set(&T, &p); osc_set(700, 500); worst = 0; for (int i = 0; i < 2000; i++) { osc_both(); if (!(i & 1)) ms_audio_control(&T, &IN); float y = ms_audio_mix(&T, &R1, &R2, 0); if (fabsf(y) > worst) worst = fabsf(y); }
    line("ring brought up from 0: largest value in 23 ms against the steady one", worst / a, 0.8, 1.001);

    { double e = 0, during = 0; ms_audio_p q = d; q.mix1 = 0; q.mix2 = 1; q.wave2 = MS_W2_RING; q.wave1 = MS_W1_PULSE; ms_audio_init(&T, &q); q.wave2 = MS_W2_SQUARE; ms_audio_init(&T2, &q); osc_set(711, 503); static float o1[70000], o2[70000];
      for (int i = 0; i < 70000; i++) { osc_both(); if (i == 5000) { q.wave2 = MS_W2_RING; ms_audio_set(&T2, &q); } if (i == 9001) { q.mix1 = 0.5f; ms_audio_set(&T2, &q); } if (i == 30000) { q.mix1 = 0; ms_audio_set(&T2, &q); } if (i == 50001) { q.mix2 = 0; ms_audio_set(&T2, &q); } if (i == 62003) { q.mix2 = 1; ms_audio_set(&T2, &q); }
          if (!(i & 1)) { ms_audio_control(&T, &IN); ms_audio_control(&T2, &IN); } o1[i] = ms_audio_mix(&T, &R1, &R2, 0); o2[i] = ms_audio_mix(&T2, &R1, &R2, 0); }
      for (int i = 6500; i < 50000; i++) if (i < 9000 || i > 41000) e = fmax(e, fabs(o1[i] - o2[i])); else during = fmax(during, fabs(o2[i]));
      for (int i = 69900; i < 70000; i++) if (fabs(o1[i]) > 0.3) during = fmax(during, o1[i] * o2[i] > 0 ? 0 : 9);
      line("ring after a switch from square, then with VCO 1's pulse brought in and out: difference, V", e, 0, 1e-5); line("   and with the ring itself brought out and in: same sign, no excess", during, 0.5, 1.1); }

    /* 20 s of random parameters, a new set every block, oscillators from 1 Hz to 20 kHz with sync; the loop closed through the filter gain */
    ms_audio_init(&T, &d); osc_set(100, 150); int bad = 0; double top13 = 0, topo = 0; float fb18 = 0;
    for (int i = 0; i < 88200 * 20; i++) {
        if (i % 256 == 0) { ms_audio_p q = random_p(); ms_audio_set(&T, &q); if (T.todo) ms_audio_build(&T, 4); if (rnd() < 0.2f) { O1.d = pow(10, 4.3 * rnd()) / FS2; O2.d = pow(10, 4.3 * rnd()) / FS2; sync_on = rnd() < 0.5f; } IN.env = 5.4f * rnd(); IN.gain = rnd() < 0.8f ? 0 : 5 * rnd(); IN.vel = rnd(); IN.pwm = 3 * rnd() - 1.5f; }
        osc_both(); if (!(i & 1)) ms_audio_control(&T, &IN);
        float v = ms_audio_mix(&T, &R1, &R2, rnd() * 3 - 1.5f), o; fb18 += 0.3f * (v * (T.m == MS_M10 ? 58.4f : T.m == MS_M20L ? -6 : 0.168f) - fb18); o = ms_audio_out(&T, ms_audio_vca(&T, fb18));
        bad += ms_bad(v) || ms_bad(o); top13 = fmax(top13, fabs(v)); topo = fmax(topo, fabs(o));
    }
    sync_on = 0; line("20 s of random parameters: bad numbers", bad, 0, 0); line("largest volts at the mixer", top13, 0, 13.6); line("largest volts at SIGNAL OUT", topo, 0, 28);

    /* extreme input, then silence and recovery */
    ms_audio_init(&T, &d); IN = (ms_audio_in){ 5, 0, 1, 0 }; static const float ugly[4] = { NAN, INFINITY, -1e30f, 1e30f }; bad = 0;
    for (int i = 0; i < 8820; i++) { ms_audio_in in = { ugly[(i / 8) & 3], ugly[(i / 16) & 3], ugly[(i / 32) & 3], ugly[(i / 64) & 3] }; if (!(i & 1)) ms_audio_control(&T, &in); float v = ms_audio_mix(&T, &R1, &R2, ugly[i & 3]), o = ms_audio_out(&T, ms_audio_vca(&T, ugly[(i >> 1) & 3])); bad += ms_bad(v) || ms_bad(o); }
    line("NaN and infinities on every input: bad numbers out", bad, 0, 0); a = 0; int rest_at = -1;
    IN.env = 0; for (int i = 0; i < 88200 * 2; i++) { if (!(i & 1)) ms_audio_control(&T, &IN); float o = ms_audio_out(&T, ms_audio_vca(&T, 0)); if (i > 88200) a = fmax(a, fabs(o)); if (rest_at < 0 && ms_audio_rest(&T)) rest_at = i; }
    line("then silence, one second later, V (-100 dB under a digital 1.0)", a, 0, 2.6e-5); info("at rest after, ms", rest_at / 88.2); IN.env = 5; for (int i = 0; i < 44100 * 3; i++) { if (!(i & 1)) ms_audio_control(&T, &IN); float y = ms_audio_vca(&T, (float)(0.1 * sin(PI2 * 1000 * i / FS2))); if (i >= 88200) X[i - 88200] = y; } pct("and the gain is back", amp(X, 44100, 1000) / 0.1, g5, 0.1);

    /* time */
    printf("-- time, ns per 88.2 kHz sample, everything included but the test's oscillators (best of 7)\n"); static ms_ramp_t Q1[44100], Q2[44100]; volatile float sink = 0;
    struct { const char *n; int w1, w2; float m1, m2, sub, noise; int col; float fb, f; int m; } cs[] = {
        { "one saw", 1, 0, 1, 0, 0, 0, 0, 0, 110, 0 }, { "pulse + square, 110 Hz", 2, 1, 1, 1, 0, 0, 0, 0, 110, 0 }, { "pulse + square, 1760 Hz", 2, 1, 1, 1, 0, 0, 0, 0, 1760, 0 }, { "saw + ring, 440 Hz", 1, 3, 1, 1, 0, 0, 0, 0, 440, 0 }, { "ring, 7040 Hz", 1, 3, 0, 1, 0, 0, 0, 0, 7040, 0 },
        { "pulse + square + sub, 7040 Hz", 2, 1, 1, 1, 1, 0, 0, 0, 7040, 0 }, { "triangle + saw", 0, 0, 1, 1, 0, 0, 0, 0, 440, 0 }, { "saw + saw + true pink", 1, 0, 1, 1, 0, 1, 2, 0, 440, 0 }, { "all of it, with FB, 440 Hz", 2, 3, 1, 1, 1, 1, 1, 0.3f, 440, 0 }, { "one saw, MS-10", 1, 0, 1, 0, 0, 0, 0, 0, 110, 1 }, { "one saw, later MS-20", 1, 0, 1, 0, 0, 0, 0, 0, 110, 2 } };
    for (unsigned c = 0; c < sizeof cs / sizeof cs[0]; c++) {
        p = d; p.wave1 = cs[c].w1; p.wave2 = cs[c].w2; p.mix1 = cs[c].m1; p.mix2 = cs[c].m2; p.mix_sub = cs[c].sub; p.mix_noise = cs[c].noise; p.noise_color = cs[c].col; p.fb = cs[c].fb; p.pw = 0.29f; p.machine = cs[c].m; ms_audio_init(&T, &p); osc_set(cs[c].f, 0.75 * cs[c].f);
        for (int i = 0; i < 44100; i++) { osc_both(); Q1[i] = R1; Q2[i] = R2; } double best = 1e9; IN.env = 4;
        for (int r = 0; r < 7; r++) { double t0 = now(); float z = 0; for (int i = 0; i < 44100; i += 2) { ms_audio_control(&T, &IN); for (int j = 0; j < 2; j++) z += ms_audio_out(&T, ms_audio_vca(&T, 0.168f * ms_audio_mix(&T, &Q1[i + j], &Q2[i + j], 0))); } t0 = now() - t0; sink += z; if (t0 < best) best = t0; }
        info(cs[c].n, best * 1e9 / 44100);
    }
    { double t0 = now(); for (int i = 0; i < 20; i++) { T.todo = 2 * MS_VCA_ROWS; ms_audio_build(&T, 2 * MS_VCA_ROWS); } info("both early VCA tables, us", (now() - t0) * 1e6 / 20); info("4 rows, average, us", (now() - t0) * 1e6 / 20 / 22.5); }
    info("size of ms_audio_t, bytes", sizeof T);
    printf("%d lines, %d failed: %s\n", lines, fails, fails ? "FAILED" : "all passed"); return fails != 0;
}
