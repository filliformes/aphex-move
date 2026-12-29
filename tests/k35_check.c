/* k35_check.c - proves ms_k35.h against the acceptance numbers of docs/circuits/filter_k35.md, section 7. Author: Filliformes, MIT
 *   k35_check [file.csv]        the file, if asked, feeds tools/circuits/filter_k35_compare.py */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "../src/dsp/ms20/ms_k35.h"

static int fails;
static void line(const char *n, double got, double lo, double hi) { int ok = got >= lo && got <= hi; fails += !ok; printf("%s %-78s %11.6g   [%g .. %g]\n", ok ? "ok  " : "FAIL", n, got, lo, hi); }
static void near_(const char *n, double got, double want, double tol) { line(n, got, want - tol, want + tol); }
static void pct(const char *n, double got, double want, double p) { double d = fabs(want) * p / 100; line(n, got, want - d, want + d); }
static double cents(double a, double b) { return 1200 * log2(a / b); }
static double db(double x) { return 20 * log10(fabs(x) + 1e-30); }
static double now(void) { struct timespec s; clock_gettime(CLOCK_MONOTONIC, &s); return s.tv_sec * 1e9 + s.tv_nsec; }

/* ---------------------------------------------------------------- one filter bank */
#define NMAX (1 << 18)
static ms_k35_t T; static ms_k35_p P;
static float in[NMAX], y14[NMAX], y18[NMAX], out[NMAX];
static const double A14 = 12047.0 / 2247.0;                    /* LP mode hears node 13 through 12k: this much more there is 1 V at node 14 */
static const double A10 = 47.0 / 12047.0;                      /* MS-10: node 10 of the switch to pin 3 */
static void start(int mode, double ph, double pl, double vh, double vl) {
    P.mode = mode; P.peak_h = (float)ph; P.peak_l = (float)pl;
    ms_k35_init(&T); ms_k35_set(&T, &P); ms_k35_control(&T, (float)vh, (float)vl); ms_k35_reset(&T);
}
static double Vh, Vl;                                          /* volts at pin 1 while run() runs */
static void run(int n) { for (int i = 0; i < n; i++) { if (!(i & 1)) ms_k35_control(&T, (float)Vh, (float)Vl); out[i] = ms_k35_tick(&T, in[i]); y14[i] = ms_k35_node(&T, 0); y18[i] = ms_k35_node(&T, 1); } }
static void go(int mode, double ph, double pl, double vh, double vl, int n) { Vh = vh; Vl = vl; start(mode, ph, pl, vh, vl); run(n); }
static double knob_h(double x) { return ms_k35_pin(MS_K35_KIND_HP, (float)x, 0, 0).k0; }
static double knob_l(double x) { return ms_k35_pin(MS_K35_KIND_LP, (float)x, 0, 0).k0; }
static double knob_m(double x) { return ms_k35_pin(MS_K35_KIND_MS10, (float)x, 0, 0).k0; }
/* ---------------------------------------------------------------- signals and measures, as in the simulation */
static void sine(double f, double a, int n) { for (int i = 0; i < n; i++) in[i] = (float)(a * sin(2 * M_PI * f * i / 88200)); }
static void quiet(int n) { memset(in, 0, (size_t)n * sizeof *in); }
static void saw(double f, double vpp, int n) { int K = (int)(20000 / f); for (int i = 0; i < n; i++) { double s = 0; for (int k = 1; k <= K; k++) s += sin(2 * M_PI * f * k * i / 88200) / k; in[i] = (float)(vpp / M_PI * s); } }
static double harm(const float *y, int n, double f, int cyc, int h) {         /* amplitude of harmonic h over the last cyc cycles, Hann window */
    int m = (int)floor(cyc * 88200 / f + .5); double re = 0, im = 0, w = 0; y += n - m;
    for (int i = 0; i < m; i++) { double q = .5 - .5 * cos(2 * M_PI * i / (m - 1)), p = 2 * M_PI * f * h * i / 88200; w += q; re += y[i] * q * cos(p); im += y[i] * q * sin(p); }
    return 2 * hypot(re, im) / w;
}
static double sd(const float *y, int a, int b) { double s = 0, q = 0; for (int i = a; i < b; i++) s += y[i]; s /= b - a; for (int i = a; i < b; i++) q += (y[i] - s) * (y[i] - s); return sqrt(q / (b - a)); }
static double top(const float *y, int a, int b) { double m = -1e9; for (int i = a; i < b; i++) m = fmax(m, y[i]); return m; }
static double low(const float *y, int a, int b) { double m = 1e9; for (int i = a; i < b; i++) m = fmin(m, y[i]); return m; }
static double pitch(const float *y, int a, int b) {
    double m = 0, z0 = -1, z1 = 0; int c = 0; for (int i = a; i < b; i++) m += y[i]; m /= b - a;
    for (int i = a; i < b - 1; i++) if (y[i] < m && y[i + 1] >= m) { double z = i + (m - y[i]) / (y[i + 1] - y[i]); if (z0 < 0) z0 = z; else c++; z1 = z; }
    return c > 2 ? 88200 * c / (z1 - z0) : 0;
}
static double gain(int mode, double ph, double pl, double vh, double vl, double f, double a, const float *y) {     /* one sine from rest, dB re its volts at node 13 */
    int n = (int)((.25 + 8 / f) * 88200) & ~1; sine(f, a, n); go(mode, ph, pl, vh, vl, n); return db(harm(y, n, f, 8, 1) / a);
}
static double gl(double pk, double v, double f, double a) { return gain(MS_K35_LP, 0, pk, -6.6, v, f, a * A14, y18) + db(A14); }          /* node 14 to 18 */
static double gh(double pk, double v, double f, double a) { return gain(MS_K35_SERIES, pk, 0, v, -6.6, f, a, y14); }                      /* node 13 to 14 */
#define NF 32768
static double re[NF], im[NF], mag[NF / 2 + 1];
static void fft(void) {
    for (int i = 1, j = 0; i < NF; i++) { int b = NF >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) { double q = re[i]; re[i] = re[j]; re[j] = q; } }
    for (int l = 2; l <= NF; l <<= 1) for (int k = 0; k < l / 2; k++) {
        double c = cos(-2 * M_PI * k / l), s = sin(-2 * M_PI * k / l);
        for (int i = k; i < NF; i += l) { int j = i + l / 2; double a = re[j] * c - im[j] * s, b = re[j] * s + im[j] * c; re[j] = re[i] - a; im[j] = im[i] - b; re[i] += a; im[i] += b; }
    }
    for (int i = 0; i <= NF / 2; i++) mag[i] = hypot(re[i], im[i]);
}
static double band(const float *y, int seg) {                  /* volts rms from 20 Hz to 20 kHz */
    double s = 0, w = 88200.0 / NF; for (int g = 0; g < seg; g++) { for (int i = 0; i < NF; i++) { re[i] = y[g * NF + i]; im[i] = 0; } fft(); for (int i = 0; i <= NF / 2; i++) if (i * w > 20 && i * w < 20000) s += 2 * mag[i] * mag[i]; }
    return sqrt(s / seg) / NF;
}
static double alias(const float *y, double f) {                /* strongest line under 16 kHz that is no harmonic, dB under the strongest of all */
    double w = 88200.0 / NF, m = 0, b = 0;
    for (int i = 0; i < NF; i++) { double z = 2 * M_PI * i / (NF - 1); re[i] = y[i] * (.42 - .5 * cos(z) + .08 * cos(2 * z)); im[i] = 0; } fft();
    for (int i = 0; i * w < 16000; i++) { double q = i * w, d = fabs(q / f - floor(q / f + .5)) * f; if (mag[i] > m) m = mag[i]; if (q > 30 && d > 25 && mag[i] > b) b = mag[i]; }
    return db(b / m);
}
static uint32_t seed = 12345;
static double rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed / 4294967296.0; }

/* ---------------------------------------------------------------- 1 to 7: singing */
static void sing(const char *n, int kind, double v, double pk, double hz, double c, double hi, double lo, double h2, double h3, double tol) {
    char s[100]; int N = (int)(.24 * 88200) & ~1; const float *y = kind == 0 ? y14 : y18; quiet(N);
    for (int i = 0; i < 5; i++) in[i] = (float)(kind == 0 ? 1 : kind == 1 ? A14 : A10);
    go(kind == 0 ? MS_K35_SERIES : kind == 1 ? MS_K35_LP : MS_K35_MS10, kind ? 0 : pk, kind ? pk : 0, kind ? -6.6 : v, kind ? v : -6.6, N);
    double p = pitch(y, N / 2, N); snprintf(s, sizeof s, "%s: %.1f Hz, against %.1f, cents", n, p, hz); near_(s, cents(p, hz), 0, c);
    if (hi) { snprintf(s, sizeof s, "%s: top, V", n); pct(s, top(y, N / 2, N), hi, 2); snprintf(s, sizeof s, "%s: bottom, V", n); pct(s, low(y, N / 2, N), lo, 2); }
    if (h2) { int q = (int)(p * .1); double a = harm(y, N, p, q, 1); snprintf(s, sizeof s, "%s: H2, dB", n); near_(s, db(harm(y, N, p, q, 2) / a), h2, tol); snprintf(s, sizeof s, "%s: H3, dB", n); near_(s, db(harm(y, N, p, q, 3) / a), h3, tol); }
}
static double left(int kind, double pk, double v) {            /* one sample of 5 mV at node 14 (0.1 V at node 13 for the high-pass): volts rms after 0.7 s */
    int n = 70560; quiet(n); in[0] = (float)(kind ? 5e-3 * A14 : .1); go(kind ? MS_K35_LP : MS_K35_SERIES, kind ? 0 : pk, kind ? pk : 0, kind ? -6.6 : v, kind ? v : -6.6, n);
    return sd(kind ? y18 : y14, n - 8820, n);
}
static double search3(int hp, double plateau) {                /* -3 dB point */
    double a = 100, b = 2000; for (int i = 0; i < 14; i++) { double f = sqrt(a * b), g = hp ? gh(0, knob_h(.5), f, .05) : gl(0, knob_l(.5), f, .005); if ((g > plateau - 3) == hp) b = f; else a = f; } return sqrt(a * b);
}
static double peak_h(int hp, double pk) { double m = -99; for (int i = 0; i < 40; i++) { double f = 380 * pow(640. / 380, i / 39.0); m = fmax(m, hp ? gh(pk, knob_h(.5), f, .02) : gl(pk, knob_l(.5), f, .001)); } return m; }
static double thump(int hp, float amount) {
    int n = 2646; P.thump = amount; start(hp ? MS_K35_HP : MS_K35_LP, 0, 0, -4, -4);
    for (int i = 0; i < n; i++) { double t = i / 88200. - 2e-3, v = -4 + 7 * fmin(fmax(t / 1e-3, 0), 1); if (!(i & 1)) ms_k35_control(&T, (float)v, (float)v); out[i] = ms_k35_tick(&T, 0); }
    P.thump = 1; double a = top(out, 0, n), b = low(out, 0, n); return 1e3 * (a > -b ? a : b);
}
static double thresh(int kind, double v) { double a = .3, b = 1; for (int i = 0; i < 9; i++) { double m = .5 * (a + b); if (left(kind, m, v) > 5e-4) b = m; else a = m; } return 5 * (a + b); }        /* PEAK 0..10 */
static double notch(double vh, double vl) {                    /* depth under the plateau */
    double m = 99, p = gain(MS_K35_NOTCH, 0, 0, vh, vl, 8000, .02, out); for (int i = 0; i < 30; i++) m = fmin(m, gain(MS_K35_NOTCH, 0, 0, vh, vl, 150 * pow(16, i / 29.), .02, out)); return p - m;
}
static int denormal(void) {                                    /* any state smaller than a float can hold well */
    static uint32_t u[offsetof(ms_k35_t, rng) / 4]; int c = 0; memcpy(u, &T, sizeof u); for (size_t i = 0; i < sizeof u / 4; i++) c += !(u[i] & 0x7f800000u) && (u[i] & 0x7fffffu); return c;
}
static double speed(int n, double ph, double pl, double vh, double vl) {           /* ns per 44.1 kHz sample, best of 8. The input is in in[] */
    double b = 1e18; float s = 0; for (int r = 0; r < 8; r++) { start(MS_K35_SERIES, ph, pl, vh, vl); double t = now(); for (int i = 0; i < n; i += 2) { ms_k35_control(&T, (float)vh, (float)vl); s += ms_k35_tick(&T, in[i]); s += ms_k35_tick(&T, in[i + 1]); } t = now() - t; if (t < b) b = t; }
    out[0] = s; return b / (n / 2);
}
/* cutoff steps of 44.1 kHz against a cutoff that moves at every 88.2 kHz sample: difference in dB, 0 to 20 kHz */
static double steps(int square) {
    static float ref[NMAX], bend[NMAX]; int n = 4 * NF; saw(110.25, 2, n); start(MS_K35_SERIES, 0, .6, -6.6, -2);
    for (int r = 0; r < 2; r++) {
        start(MS_K35_SERIES, 0, .6, -6.6, -2);
        for (int i = 0; i < n; i++) {
            double t = fmod((i - .5 * r + 4410) / 88200., .05), v = square ? (t < .025 ? 1.5 : -1.5) : -2 + 5 * (t < 1e-3 ? t / 1e-3 : exp(-(t - 1e-3) / .012));
            if (r || !(i & 1)) ms_k35_control(&T, -6.6f, (float)v);
            (r ? bend : ref)[i] = ms_k35_tick(&T, in[i]);
        }
    }
    for (int i = 0; i < n; i++) bend[i] -= ref[i];
    return db(band(bend, 4) / band(ref, 4));
}
static void csv(const char *path);

int main(int argc, char **argv) {
    char s[120]; P = ms_k35_default();
    if (argc > 1) { csv(argv[1]); return 0; }
    puts("-- acceptance");
    sing("1 high-pass, knob 5, PEAK 10", 0, -.828, 1, 499.5, 5, .235, -.263, -23.8, -16.8, .5);
    sing("2 low-pass, knob 5, PEAK 10", 1, -.822, 1, 499.5, 5, .234, -.262, -23.8, -16.8, .5);
    sing("3 MS-10, knob 5, PEAK 10", 2, -.911, 1, 499.6, 5, .234, -.263, -23.8, -16.8, .5);
    sing("4 low-pass, knob 3, PEAK 10", 1, -3.035, 1, 105.8, 5, 0, 0, 0, 0, 0);
    sing("5 low-pass, knob 5, PEAK 8", 1, -.822, .8, 522.8, 5, .137, -.148, -28.0, -31.4, 1);
    sing("6 low-pass, knob 7, PEAK 10", 1, 1.391, 1, 2508, 10, 0, 0, 0, 0, 0);
    sing("7 low-pass, knob 8, PEAK 8", 1, 2.531, .8, 5948, 20, 0, 0, 0, 0, 0);
    sing("7 low-pass, knob 8, PEAK 10", 1, 2.531, 1, 6031, 20, 0, 0, 0, 0, 0);
    line("8 PEAK 7.1, a kick of 5 mV: left after 0.7 s, V rms", left(1, .71, -.822), 0, 2e-5); line("8 PEAK 7.4, the same kick", left(1, .74, -.822), .04, .07);
    near_("9 plateau, node 13 to 14, dB", gh(0, knob_h(0), 2000, .02), -16.85, .1);
    near_("9 plateau, node 14 to 18, at 31 Hz as the reference, dB", gl(0, knob_l(1), 31.25, .001), 2.1, .1);
    near_("9 plateau, MS-10, dB", gain(MS_K35_MS10, 0, 0, 0, knob_m(1), 31.25, .005 * A10, y18) + db(A10), -12.55, .1);
    pct("10 low-pass, PEAK 0, -3 dB at, Hz", search3(0, gl(0, knob_l(.5), 33, .005)), 226, 3); pct("10 high-pass, PEAK 0, -3 dB at, Hz", search3(1, -16.85), 941, 3);
    static const double pk[3] = { .3, .5, .6 }, wl[3] = { 3.7, 9.7, 14.4 }, wh[3] = { 6.9, 13.2, 18.1 };
    for (int i = 0; i < 3; i++) { snprintf(s, sizeof s, "11 low-pass, peak at PEAK %.0f, dB", 10 * pk[i]); near_(s, peak_h(0, pk[i]) - 2.1, wl[i], .5); snprintf(s, sizeof s, "11 high-pass, peak at PEAK %.0f, dB", 10 * pk[i]); near_(s, peak_h(1, pk[i]) + 16.85, wh[i], .5); }
    double q[4]; for (int i = 0; i < 4; i++) q[i] = gh(0, knob_h(.7), 31.25 * (1 << i), .5);
    near_("12 high-pass slope from 31 Hz, dB per octave", q[1] - q[0], 6.1, .1); near_("12 ... from 62 Hz", q[2] - q[1], 6.0, .1); near_("12 ... from 125 Hz", q[3] - q[2], 5.9, .1);
    static const double lv[5] = { .5, 1, 2, 5, 10 }, w14[5] = { .0704, .136, .233, .351, .425 }, w18[5] = { .0889, .163, .243, .304, .329 }, wh3[5] = { -41.4, -27.9, -17.6, -12.3, -11.1 }, wh2[5] = { -37.8, -32.3, -28.7, -26.7, -25.4 };
    for (int i = 0; i < 5; i++) {
        const double f = 110.25; int n = 7938; sine(f, lv[i], n); go(MS_K35_SERIES, 0, 0, knob_h(0), knob_l(1), n);
        snprintf(s, sizeof s, "13 sine of %g V at node 13: node 14, V", lv[i]); pct(s, harm(y14, n, f, 5, 1), w14[i], 2); snprintf(s, sizeof s, "13 ... node 18, V"); pct(s, harm(y18, n, f, 5, 1), w18[i], 2);
        near_("14 ... H3 at node 18, dB", db(harm(y18, n, f, 5, 3) / harm(y18, n, f, 5, 1)), wh3[i], .5);
        go(MS_K35_SERIES, 0, 0, knob_h(0), knob_l(.4), n); near_("15 ... low-pass at knob 4, H2, dB", db(harm(y18, n, f, 5, 2) / harm(y18, n, f, 5, 1)), wh2[i], 1);
    }
    static const double a16[5] = { .005, .05, .1, .2, .4 }, w16[5] = { 15.4, 10.1, 6.5, 2.4, -1.9 };
    for (int i = 0; i < 5; i++) {
        double m = -99; int n = 4410; for (int k = 0; k < 9; k++) { double f = 1127 * pow(2, -1.4 + 1.7 * k / 8); sine(f, a16[i] * A14, n); go(MS_K35_LP, 0, .6, -6.6, knob_l(.6), n); m = fmax(m, db(harm(y18, n, f, (int)(.03 * f), 1) / a16[i])); }
        snprintf(s, sizeof s, "16 knob 6, PEAK 6, sine of %g V at node 14: highest gain, dB", a16[i]); near_(s, m, w16[i], .5);
    }
    static const double w17[2][5] = { { .156, .6, -4.5, -13.2, -18.2 }, { .161, -5.7, -17.2, -15.2, -21.2 } };
    for (int i = 0; i < 2; i++) {
        int n = 2116; saw(441, i ? .5 * A14 : 10, n); if (i) go(MS_K35_LP, 0, .7, -6.6, knob_l(.6), n); else go(MS_K35_SERIES, .6, 0, knob_h(.6), -6.6, n);
        const float *y = i ? y18 : y14; pct(i ? "18 low-pass knob 6 PEAK 7, saw of 0.5 Vpp at node 14, V rms" : "17 high-pass knob 6 PEAK 6, saw of 10 Vpp, V rms", sd(y, n / 2, n), w17[i][0], 2);
        for (int h = 2; h < 6; h++) { snprintf(s, sizeof s, "%d ... H%d, dB", 17 + i, h); near_(s, db(harm(y, n, 441, 5, h) / harm(y, n, 441, 5, 1)), w17[i][h - 1], .3); }
    }
    near_("19 thump, high-pass, pin 1 from -4 to 3 V in 1 ms, mV", thump(1, 1), 27, 1); near_("19 thump, low-pass, mV", thump(0, 1), 27, 1);
    static const double v20[5] = { -6, -2, 0, 2, 4 }, w20[5] = { 32656, 1803.5, 425.1, 101.3, 25.09 }, g20[5] = { 28.63, 28.63, 28.64, 28.81, 30.91 };
    for (int i = 0; i < 5; i++) { ms_k35_control(&T, 0, (float)v20[i]); snprintf(s, sizeof s, "20 pin 1 at %g V: Q", v20[i]); pct(s, T.qy[1], w20[i], .3); pct("20 ... g", T.g[1], g20[i], .3); }
    P.hiss = 1; quiet(NMAX); go(MS_K35_LP, 0, 0, -6.6, knob_l(.4), NMAX); pct("21 hiss of the low-pass at node 18, knob 4, PEAK 0, uV rms", 1e6 * band(y18 + NF, 7), 175, 15);
    go(MS_K35_LP, 0, .6, -6.6, knob_l(.4), NMAX); pct("21 ... PEAK 6", 1e6 * band(y18 + NF, 7), 500, 15);
    go(MS_K35_SERIES, 0, 0, -6.6, knob_l(1), NMAX); pct("21 hiss of both at node 18, knobs 0 and 10 (circuit 211 uV)", 1e6 * band(y18 + NF, 7), 211, 15); go(MS_K35_SERIES, .6, 0, knob_h(.6), knob_l(1), NMAX); pct("21 ... high-pass at knob 6, PEAK 6 (circuit 703 uV)", 1e6 * band(y18 + NF, 7), 703, 15); P.hiss = 0;
    saw(1244.5, 20, 65536); go(MS_K35_SERIES, 0, 0, -7, 4.95, 65536); line("22 saw of 1244.5 Hz, 20 Vpp: strongest alias under 16 kHz, dB", alias(y18 + 32768, 1244.5), -200, -51);
    double m = 0; int bad = 0; start(MS_K35_SERIES, 1, 1, 0, 0); for (long i = 0; i < 60 * 88200L; i++) { if (!(i & 31)) ms_k35_control(&T, (float)(27 * rnd() - 13.5), (float)(27 * rnd() - 13.5)); float y = ms_k35_tick(&T, (float)(27 * rnd() - 13.5)); bad |= ms_bad(y); m = fmax(m, fabs(y)); }
    line("23 noise of 27 Vpp, cutoffs anywhere every 32 samples, 60 s: highest V", bad ? 1e9 : m, .05, 1);

    puts("-- modes, helpers, tolerances");
    line("mode LP against series: louder by, dB", gain(MS_K35_LP, 0, 0, -6.6, 4.95, 440, .02, out) - gain(MS_K35_SERIES, 0, 0, -6.6, 4.95, 440, .02, out), 2.0, 2.4);
    line("mode HP: output is node 14, plateau, dB", gain(MS_K35_HP, 0, 0, -6.6, 0, 2000, .02, out), -16.95, -16.75);
    near_("notch, equal cutoffs, depth in dB", notch(-.822, -.822), 8, 1); near_("notch, high-pass one octave up", notch(.139, -.822), 13, 1.5); near_("notch, high-pass two octaves up", notch(1.1, -.822), 21, 2);
    static const double kn[5] = { 0, .3, .5, .8, 1 }, kl[5] = { 7.9, 104, 514, 5553, 26200 }, k10[5] = { 4, 81, 513, 7875, 42000 };
    for (int i = 0; i < 5; i++) { snprintf(s, sizeof s, "knob %g: low-pass at rest, Hz", 10 * kn[i]); pct(s, ms_k35_hz(MS_K35_KIND_LP, (float)knob_l(kn[i])), kl[i], 1); pct("... MS-10", ms_k35_hz(MS_K35_KIND_MS10, (float)knob_m(kn[i])), k10[i], i ? 1 : 12); }
    ms_k35_pin_t k = ms_k35_pin(MS_K35_KIND_LP, .5f, 1, 0), kt = ms_k35_pin(MS_K35_KIND_LP, .5f, 0, 1), km = ms_k35_pin(MS_K35_KIND_MS10, .5f, 1, 0);
    line("EG2/EXT at 10, octaves per volt", log2(ms_k35_hz(1, k.k0 + k.ke) / ms_k35_hz(1, k.k0)), 1.82, 1.86); line("MG/T.EXT at 10", log2(ms_k35_hz(1, kt.k0 + kt.km) / ms_k35_hz(1, kt.k0)), 1.82, 1.86); line("EG/EXT of the MS-10", log2(ms_k35_hz(2, km.k0 + km.ke) / ms_k35_hz(2, km.k0)), 2.10, 2.13);
    m = 0; for (double f = 10; f < 50000; f *= 1.3) for (int i = 0; i < 3; i++) m = fmax(m, fabs(cents(ms_k35_hz(i, ms_k35_volts(i, (float)f)), f))); line("Hz to volts and back, worst, cents", m, 0, .1);
    m = 0; for (double v = -7; v < 4.5; v += .0371) { ms_k35_control(&T, (float)v, (float)v); double f = 88200 * T.g[1] / ((T.qy[1] + MS_K35_BR * ms_k35_base())), g = ms_k35_hz(1, (float)v) * 28.6271 / 88200 / 28.6271; (void)f; (void)g; double Qx = MS_K35_BR * ms_k35_q(v, 0); m = fmax(m, fabs(1200 * log2((T.qy[1] + 2.2) / (Qx + 2.2)))); }
    line("cutoff table against the law, worst, cents", m, 0, .5);
    near_("old K of 1.99 (r = 1 without the boost): PEAK 0..10", 10 * ms_k35_peak_from_k(1.99f), 7.2, .15); near_("old K of 0: PEAK that gives a damping of 2", 10 * ms_k35_peak_from_k(0), .468, .01); line("old K of 2.1 sings, V rms", left(1, ms_k35_peak_from_k(2.1f), -.822), .03, .2); line("old K of 1.9 does not", left(1, ms_k35_peak_from_k(1.9f), -.822), 0, 1e-5);
    double t0 = thresh(1, -.822), h0 = thresh(0, -.828); near_("PEAK threshold, low-pass", t0, 7.24, .08); near_("PEAK threshold, high-pass", h0, 7.24, .08);
    P.tol_peak_l = .905f; near_("... loop gain x 0.905", thresh(1, -.822), 8.6, .15); P.tol_peak_l = 1.09f; near_("... loop gain x 1.09", thresh(1, -.822), 5.7, .15); P.tol_peak_l = 1;
    int n = (int)(.24 * 88200) & ~1; double f0[3], f1[3]; static const double vv[3] = { -3.03, -.822, 1.39 };
    for (int r = 0; r < 2; r++) { P.temp = r ? 37 : 27; for (int i = 0; i < 3; i++) { quiet(n); in[0] = in[1] = in[2] = (float)A14; go(MS_K35_LP, 0, 1, -6.6, vv[i], n); (r ? f1 : f0)[i] = pitch(y18, n / 2, n); if (i == 1) { snprintf(s, sizeof s, "%s C: singing at PEAK 10, top, V (circuit %s)", r ? "37" : "27", r ? "0.195" : "0.235"); pct(s, top(y18, n / 2, n), r ? .1947 : .235, 3); } } }
    near_("10 degrees warmer, knob 5: cents per degree", cents(f1[1], f0[1]) / 10, 32, 3); near_("... knob 3", cents(f1[0], f0[0]) / 10, 41, 3); near_("... knob 7", cents(f1[2], f0[2]) / 10, 22, 3);
    near_("... PEAK threshold (circuit 7.79)", thresh(1, -.822), 7.79, .1); P.temp = 17; near_("10 degrees colder (circuit 6.95)", thresh(1, -.822), 6.95, .1); P.temp = 27;
    P.tol_cut_l = 1; go(MS_K35_LP, 0, 1, -6.6, -.822, n); near_("tol_cut 1 octave: cents", cents(pitch(y18, n / 2, n), f0[1]), 1200, 25); P.tol_cut_l = 0;
    P.tol_slope_l = 1.09f; go(MS_K35_LP, 0, 1, -6.6, -.822, n); near_("tol_slope 1.09, knob 5: cents", cents(pitch(y18, n / 2, n), f0[1]), 0, 1); go(MS_K35_LP, 0, 1, -6.6, 1.39, n); near_("... knob 7", cents(pitch(y18, n / 2, n), f0[2]), 245, 15); P.tol_slope_l = 1;

    puts("-- playing flags, joins");
    line("thump 0: what is left, high-pass, mV", fabs(thump(1, 0)), 0, 1); line("thump 0: what is left, low-pass, mV", fabs(thump(0, 0)), 0, 1); near_("thump 0.5, mV", thump(1, .5f), 13.5, 1);
    P.hiss = .5f; quiet(NMAX); go(MS_K35_LP, 0, 0, -6.6, knob_l(.4), NMAX); pct("hiss 0.5, uV rms", 1e6 * band(y18 + NF, 7), 87, 15); P.hiss = 0;
    go(MS_K35_SERIES, 0, .6, -6.6, knob_l(.4), 65536); line("hiss 0: floor of the arithmetic at PEAK 6, uV rms", 1e6 * band(y18 + NF, 1), 0, 2);
    { double mx = 0; start(MS_K35_SERIES, 0, 0, -1, -1); for (int md = 1; md <= 16; md++) { P.mode = md % 5; ms_k35_set(&T, &P); for (int i = 0; i < 4410; i++) { double v = -1 + sin(md * 1.7 + i * 1e-3); (void)v; ms_k35_control(&T, -1, -1); mx = fmax(mx, fabs(ms_k35_tick(&T, 0))); mx = fmax(mx, fabs(ms_k35_tick(&T, 0))); } }
      line("through all the modes in silence: loudest, mV", 1e3 * mx, 0, .5); }
    { P.mode = 0; P.peak_h = 1; P.peak_l = 0; start(MS_K35_SERIES, 1, 0, -.8, 4); for (int i = 0; i < 44100; i++) { ms_k35_control(&T, -.8f, 4); ms_k35_tick(&T, i < 5); ms_k35_tick(&T, 0); }
      double a = 0, b = 0, c = 0, last = 0, st = 0, s0 = 0; for (int i = 0; i < 8820; i++) { if (!(i & 1)) ms_k35_control(&T, -.8f, 4); double y = ms_k35_tick(&T, 0); if (i) s0 = fmax(s0, fabs(y - last)); last = y; } P.mode = MS_K35_LP; ms_k35_set(&T, &P);
      for (int i = 0; i < 88200; i++) { ms_k35_control(&T, -.8f, 4); if (i == 22050) { P.mode = MS_K35_SERIES; ms_k35_set(&T, &P); } for (int j = 0; j < 2; j++) { double y = ms_k35_tick(&T, 0); st = fmax(st, fabs(y - last)); last = y; if (i > 11025 && i < 22050) a = fmax(a, fabs(ms_k35_node(&T, 0))); if (i >= 22050 && i < 23000) b = fmax(b, fabs(y)); if (i > 80000) c = fmax(c, fabs(y)); } }
      line("a singing high-pass put aside: it falls silent, mV", 1e3 * a, 0, 1); line("... and called back: first 20 ms, V", b, 0, .3); line("... it sings again, V", c, .2, .35); line("... largest step of a sample on the way, against the largest while it sings", st / s0, 0, 1.1); }
    { start(MS_K35_SERIES, 0, 0, -6.6, 4.95); double st = 0, last = 0; P.peak_h = 0; for (int i = 0; i < 88200; i++) { if (i == 44100) { P.peak_l = .7f; ms_k35_set(&T, &P); } ms_k35_control(&T, -6.6f, -.8f); double y = ms_k35_tick(&T, .3f); y = ms_k35_tick(&T, .3f); if (i > 44000) st = fmax(st, fabs(y - last)); last = y; } line("PEAK jumps from 0 to 7 on a steady voltage: largest step, mV", 1e3 * st, 0, .5); P.peak_l = 0; }
    line("cutoff held for two samples, 1 ms attack 5 V: difference, dB", steps(0), -200, -40); line("cutoff held for two samples, 20 Hz square 3 V: difference, dB", steps(1), -200, -40);

    puts("-- stress");
    { double mx = 0; bad = 0; start(MS_K35_SERIES, 1, 1, 0, 0); for (long i = 0; i < 20 * 44100L; i++) { float a = i & 1 ? 13.5f : -13.5f; ms_k35_control(&T, a, i & 2 ? a : -a); for (int j = 0; j < 2; j++) { float v = (i / 4410) & 1 ? (float)(27 * rnd() - 13.5) : ((i / (1 + i / 20000)) & 1 ? 13.5f : -13.5f), y = ms_k35_tick(&T, v); bad |= ms_bad(y); mx = fmax(mx, fabs(y)); } }
      line("pin 1 from end to end at every sample, PEAK 10, squares and noise, 20 s: V", bad ? 1e9 : mx, .05, 1); }
    { double mx = 0; bad = 0; start(0, 0, 0, 0, 0); double vh = 0, vl = 0, a = 1; for (long i = 0; i < 20 * 44100L; i++) {
        if (i % 128 == 0) { P.mode = (int)(5 * rnd()); P.peak_h = (float)rnd(); P.peak_l = (float)rnd(); P.thump = (float)rnd(); P.hiss = rnd() < .5 ? 0 : (float)rnd(); P.tol_cut_h = (float)(rnd() - .5); P.tol_cut_l = (float)(rnd() - .5); P.tol_slope_h = (float)(.91 + .18 * rnd()); P.tol_slope_l = (float)(.91 + .18 * rnd());
            P.tol_peak_h = (float)(.9 + .2 * rnd()); P.tol_peak_l = (float)(.9 + .2 * rnd()); P.temp = (float)(15 + 30 * rnd()); ms_k35_set(&T, &P); vh = 27 * rnd() - 13.5; vl = 27 * rnd() - 13.5; a = P.mode == MS_K35_MS10 ? .05 : 13.5 * rnd(); }
        ms_k35_control(&T, (float)vh, (float)vl); for (int j = 0; j < 2; j++) { float y = ms_k35_tick(&T, (float)(a * (2 * rnd() - 1))); bad |= ms_bad(y); mx = fmax(mx, fabs(y)); } }
      line("every parameter at random at every block, 20 s: V", bad ? 1e9 : mx, .05, 2); P = ms_k35_default(); }
    { double mx = 0; bad = 0; start(MS_K35_MS10, 0, 1, 0, 0); for (long i = 0; i < 5 * 88200L; i++) { if (!(i & 1)) ms_k35_control(&T, 0, (float)(27 * rnd() - 13.5)); float y = ms_k35_tick(&T, (float)(27 * rnd() - 13.5)); bad |= ms_bad(y); mx = fmax(mx, fabs(y)); }
      line("MS-10 given node 13 by mistake, 27 Vpp at pin 3, PEAK 10, 5 s: V", bad ? 1e9 : mx, .05, 2); }
    { union { uint32_t u; float f; } nan_, inf_; nan_.u = 0x7fc00000u; inf_.u = 0x7f800000u; start(0, .5, .5, 0, 0); ms_k35_tick(&T, nan_.f); ms_k35_control(&T, inf_.f, nan_.f); ms_k35_tick(&T, inf_.f); ms_k35_tick(&T, 1e30f); P.peak_h = nan_.f; ms_k35_set(&T, &P); P = ms_k35_default();
      T.s5[1] = nan_.f; T.a[0] = nan_.f; double mx = 0; bad = 0; for (int i = 0; i < 44100; i++) { ms_k35_control(&T, 0, 0); ms_k35_tick(&T, 0); float y = ms_k35_tick(&T, 0); if (i > 4) bad |= ms_bad(y); if (i > 40000) mx = fmax(mx, fabs(y)); }
      line("after NaN, infinity and a broken state: at rest again, uV", bad ? 1e9 : 1e6 * mx, 0, 20); }
    { quiet(88200); double t1 = 0, w = 0; int d = 0; start(0, .3, .6, -1, 1); for (int i = 0; i < 882000; i += 2) { if (i == 88200) t1 = now(); if (i == 176400) { t1 = now() - t1; } if (i == 882000 - 88200) w = now(); ms_k35_control(&T, -1, 1); ms_k35_tick(&T, 0); ms_k35_tick(&T, 0); if (i % 8820 == 0) d += denormal(); } w = now() - w;
      line("10 s of silence: denormal numbers seen", d, 0, 0); line("... time of the last second over the second one", w / t1, .6, 1.5); }
    puts("-- cost");
    { double a, b, c, d, e = 1e18; for (int i = 0; i < 5; i++) { double t = now(); ms_k35_init(&T); t = now() - t; if (t < e) e = t; }
      saw(110, 2, 32768); a = speed(32768, .4, .6, -1, .3); saw(3111, 10, 32768); b = speed(32768, .6, .6, 1.4, 3.7); quiet(32768); in[0] = 1; c = speed(32768, 0, 1, -6.6, 2.5); in[0] = 0; P.hiss = 1; saw(110, 2, 32768); d = speed(32768, .4, .6, -1, .3); P.hiss = 0;
      printf("     both filters, ns per 44.1 kHz sample on this machine: played saw %.0f, 3 kHz saw at 10 Vpp %.0f, singing at 6 kHz %.0f, with hiss %.0f. Tables %.2f ms, struct %zu bytes\n", a, b, c, d, e / 1e6, sizeof T); }
    printf("%s\n", fails ? "FAILED" : "all passed"); return fails != 0;
}

/* patch, sample, node 13, node 14, node 18: three driven saws of 110.25 Hz, 48 ms from rest, then the two filters alone at PEAK 10 */
static void csv(const char *path) {
    static const double c[3][5] = { { 1, .4, .4, .5, .6 }, { 2, .5, .5, .4, .8 }, { 5, .5, .6, .6, .7 } };     /* V peak, knob and PEAK of the high-pass, of the low-pass */
    FILE *f = fopen(path, "w"); if (!f) { perror(path); exit(2); }
    for (int k = 0; k < 3; k++) { int n = 4800; saw(110.25, 2 * c[k][0], n); go(MS_K35_SERIES, c[k][2], c[k][4], knob_h(c[k][1]), knob_l(c[k][3]), n); for (int i = 0; i < n; i++) fprintf(f, "%d,%d,%.9g,%.9g,%.9g\n", k, i, in[i], y14[i], y18[i]); }
    for (int k = 0; k < 6; k++) { static const double x[3] = { .3, .5, .7 }; int n = 10584; quiet(n); for (int i = 0; i < 5; i++) in[i] = (float)(k < 3 ? 1 : A14); double v = k < 3 ? knob_h(x[k % 3]) : knob_l(x[k % 3]); go(k < 3 ? MS_K35_SERIES : MS_K35_LP, k < 3, k >= 3, k < 3 ? v : -6.6, k < 3 ? -6.6 : v, n);
        for (int i = 0; i < n; i++) fprintf(f, "%d,%d,%.9g,%.9g,%.9g\n", 3 + k, i, v, y14[i], y18[i]); }
    fclose(f);
}
