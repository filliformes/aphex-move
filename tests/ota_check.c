/* ota_check.c - acceptance numbers of docs/circuits/filter_ota.md for ms_ota.h. Author: Filliformes, MIT
 *   ota_check            every line, exit code 1 on a failure
 *   ota_check out.csv    also writes the signals that tools/circuits/ota_compare.py puts beside the simulation
 * The denormal line only proves something without -ffast-math at the link (it would flush them): build once that way too. */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "../src/dsp/ms20/ms_ota.h"

static int fails, total;
static void line(const char *n, double got, double lo, double hi) { int ok = got >= lo && got <= hi; fails += !ok; total++; printf("%s %-66s %12.6g   [%g .. %g]\n", ok ? "ok  " : "FAIL", n, got, lo, hi); }
static void near_(const char *n, double got, double want, double tol) { line(n, got, want - tol, want + tol); }

#define FS2 88200.0
#define DB(x) (20.0 * log10(fabs(x) + 1e-300))
#define NMAX 400000
static ms_ota_t T;
static ms_ota_p P;
static double Y[NMAX];
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + 1e-9 * t.tv_nsec; }

typedef enum { ZERO, SINE, SAW, SQUARE } wave;
static double saw110[800];
static void mk_saw(void) { for (int i = 0; i < 800; i++) { double y = 0; for (int h = 1; h <= 181; h++) y -= sin(2 * M_PI * h * i / 800.0) / h; saw110[i] = y * 2 / M_PI; } }     /* 110.25 Hz, +-1, to 20 kHz, climbing: the polarity of node 13, as in the sim */
static double in_(wave w, double f, double a, int n) {
    switch (w) { case SINE: return a * sin(2 * M_PI * f * n / FS2); case SAW: return a * saw110[n % 800]; case SQUARE: return a * (sin(2 * M_PI * f * n / FS2 + 1e-9) > 0 ? 1 : -1); default: return 0; }
}
/* n samples of 88.2 kHz into Y. kick: volts for the first pair of samples, to start a singing filter */
static void start(int mode, double peak_hp, double peak_lp) { ms_ota_default(&P); P.mode = mode; P.peak_hp = (float)peak_hp; P.peak_lp = (float)peak_lp; P.noise = 0; ms_ota_init(&T, &P); }
static void go(double hz_hp, double hz_lp, wave w, double f, double a, double kick, int n) {
    const float uh = ms_ota_u((float)hz_hp), ul = ms_ota_u((float)hz_lp);
    for (int i = 0; i < n; i += 2) { float x[2] = { (float)in_(w, f, a, i), (float)in_(w, f, a, i + 1) }, y[2]; if (!i) { x[0] += (float)kick; x[1] += (float)kick; } ms_ota_tick(&T, x, uh, ul, y); Y[i] = y[0]; Y[i + 1] = y[1]; }
}
static double tone(double f, int from, int n) {     /* amplitude of f, flat over whole cycles */
    double c = 0, s = 0, w = 0; for (int i = 0; i < n; i++) { double h = 0.42 - 0.5 * cos(2 * M_PI * (i + .5) / n) + 0.08 * cos(4 * M_PI * (i + .5) / n); c += h * Y[from + i] * cos(2 * M_PI * f * i / FS2); s += h * Y[from + i] * sin(2 * M_PI * f * i / FS2); w += h; }
    return 2 * sqrt(c * c + s * s) / w;
}
static double hz(int from, int n) { double t0 = 0, t1 = 0; int k = 0; for (int i = from; i + 1 < from + n; i++) if (Y[i] < 0 && Y[i + 1] >= 0) { double t = i - Y[i] / (Y[i + 1] - Y[i]); if (!k++) t0 = t; t1 = t; } return k < 3 ? 0 : (k - 1) / (t1 - t0) * FS2; }
static double top(int from, int n) { double m = -1e9; for (int i = from; i < from + n; i++) if (Y[i] > m) m = Y[i]; return m; }
static double low(int from, int n) { double m = 1e9; for (int i = from; i < from + n; i++) if (Y[i] < m) m = Y[i]; return m; }
/* sine through one filter: gain in dB of harmonic h against the input */
static double gain(int mode, double fc, double peak, double f, double a) { start(mode, peak, peak); go(fc, fc, SINE, f, a, 0, 176400); return DB(tone(f, 88200, 88200) / a); }
static double harm(double f, int h) { return DB(tone(h * f, 88200, 88200) / tone(f, 88200, 88200)); }
static double cents(double a, double b) { return 1200 * log2(a / b); }
static double oct(double u) { return ms_ota_hz((float)u); }

static double grows(int mode, double fc, double peak) { start(mode, peak, peak); go(fc, fc, ZERO, 0, 0, 1e-4, 132300); double a = 0, b = 0; for (int i = 0; i < 22050; i++) { a += Y[44100 + i] * Y[44100 + i]; b += Y[110000 + i] * Y[110000 + i]; } return b / 22050 > 1e-4 ? 1 : log(b / a); }
static double threshold(int mode, double fc) { double lo = 0.8, hi = 0.95; for (int i = 0; i < 12; i++) { double m = .5 * (lo + hi); if (grows(mode, fc, m) > 0) hi = m; else lo = m; } return 10 * hi; }

/* row 23: third-octave levels of the circuit (filter_ota_sim.py, Device), low-pass 1 kHz, PEAK 8, saw 0.93 V. dB, from 90 Hz up */
static const double ota_bands[22] = { 47.65, -120, 45.34, 42.16, 40.86, 39.36, 41.13, 39.83, 40.53, 39.76, 38.11, 33.86, 29.79, 25.23, 15.93, 2.51, 3.03, 0.32, -9.96, -11.33, -17.58, -21.82 };
static void bands(const double *y, double *lv) {     /* 1600 samples, Hann, as `third` in the sim */
    double e[22] = { 0 }; for (int k = 1; k < 300; k++) { double f = k * FS2 / 1600, c = 0, s = 0; int j = (int)floor(3 * log2(f / 90)); if (f < 90 || j > 21) continue; for (int i = 0; i < 1600; i++) { double h = .5 - .5 * cos(2 * M_PI * i / 1599); c += h * y[i] * cos(2 * M_PI * k * i / 1600); s += h * y[i] * sin(2 * M_PI * k * i / 1600); } e[j] += c * c + s * s; }
    for (int j = 0; j < 22; j++) lv[j] = 10 * log10(e[j] + 1e-12);
}

static void acceptance(void) {
    char b[99]; double c;
    static const double k1[5] = { 0, .2, .5, .8, 1 }, f1[5] = { 27.5, 66.4, 537, 5350, 22500 };
    for (int i = 0; i < 5; i++) { sprintf(b, "1  cutoff, knob %g (Hz)", 10 * k1[i]); near_(b, oct(ms_ota_u_cut((float)k1[i])), f1[i], .01 * f1[i]); }
    near_("2  lowest cutoff, all CV down (Hz)", oct(-30), 20.3, .5);
    c = oct(ms_ota_u_cut(.5f)); near_("3  EG2 at 1, +1 V (octaves)", log2(oct(ms_ota_u_cut(.5f) + ms_ota_u_volt(1, 1)) / c), 2.27, .03); near_("3  EG2 at 1, -1 V (octaves)", log2(oct(ms_ota_u_cut(.5f) + ms_ota_u_volt(-1, 1)) / c), -2.15, .03);
    near_("4  LP 500 Hz, 10 mV, PEAK 0, at fc (dB)", gain(MS_OTA_LP, 500, 0, 500, .01), -6.1, .2); near_("4  same at fc/20 (dB)", gain(MS_OTA_LP, 500, 0, 25, .01), 0, .2); near_("4  same at 8 fc (dB)", gain(MS_OTA_LP, 500, 0, 4000, .01), -36.4, .2);
    near_("5  HP 500 Hz, 10 mV, PEAK 0, at fc (dB)", gain(MS_OTA_HP, 500, 0, 500, .01), -3.0, .2); near_("5  same at fc/8 (dB)", gain(MS_OTA_HP, 500, 0, 62.5, .01), -18.1, .2); near_("5  same at 20 fc (dB)", gain(MS_OTA_HP, 500, 0, 10000, .01), -.1, .2);
    static const double p6[3] = { .5, .7, .85 }, r6[3] = { .89, .97, .99 }, g6[3] = { 4.5, 11.0, 26.3 }, r7[3] = { 1.05, 1.01, 1.0 }, g7[3] = { 7.0, 13.6, 27.2 }, t6[3] = { .2, .3, 1 };
    for (int i = 0; i < 3; i++) for (int hp = 0; hp < 2; hp++) { double m = -99; for (int j = -3; j <= 3; j++) { double g = gain(hp ? MS_OTA_HP : MS_OTA_LP, 1000, p6[i], 1000 * (hp ? r7 : r6)[i] * (1 + .005 * j), .001); if (g > m) m = g; }
        sprintf(b, "%s peak of the %s, 1 mV, PEAK %g (dB)", hp ? "7 " : "6 ", hp ? "HP" : "LP", 10 * p6[i]); near_(b, m, (hp ? g7 : g6)[i], t6[i]); }
    near_("8  LP starts to sing at PEAK", threshold(MS_OTA_LP, 1000), 8.80, .05); near_("8  HP starts to sing at PEAK", threshold(MS_OTA_HP, 1000), 8.89, .05);
    static const double p9[3] = { .9, .95, 1 }, v9[2][3] = { { .75, .91, 1.02 }, { .70, .89, 1.00 } }, c1[2][3] = { { -72, -101, -127 }, { -62, -95, -122 } }, c4[3] = { -80, -109, -135 };
    for (int hp = 0; hp < 2; hp++) for (int i = 0; i < 3; i++) {
        start(hp ? MS_OTA_HP : MS_OTA_LP, p9[i], p9[i]); go(1000, 1000, ZERO, 0, 0, 1, 176400);
        sprintf(b, "%s %s sings at 1 kHz, PEAK %g (V)", hp ? "10" : "9 ", hp ? "HP" : "LP", 10 * p9[i]); near_(b, top(88200, 88200), v9[hp][i], .01 * v9[hp][i]);
        sprintf(b, "%s same, from the pole (cents)", hp ? "13" : "11"); near_(b, cents(hz(88200, 88200), 1000), c1[hp][i], 2);
        if (!hp && i == 2) { double f = hz(88200, 88200); near_("14 same, H3 (dB)", harm(f, 3), -28, 1); near_("14 same, H2 (dB)", harm(f, 2), -55, 3); }
    }
    for (int i = 0; i < 3; i++) { start(MS_OTA_LP, 0, p9[i]); go(1000, 4000, ZERO, 0, 0, 1, 176400); sprintf(b, "12 LP sings at 4 kHz, PEAK %g, from the pole (cents)", 10 * p9[i]); near_(b, cents(hz(88200, 88200), 4000), c4[i], 3); }
    gain(MS_OTA_LP, 1000, 0, 100, .93); line("15 LP 1 kHz, PEAK 0, 100 Hz at 0.93 V: H3 (dB)", harm(100, 3), -200, -90);
    c = gain(MS_OTA_LP, 1000, 0, 100, .01);
    for (int q = 0; q < 2; q++) {        /* C7 needs 88 ms to take its charge: right after the start, and settled */
        const int from = q ? 88200 : 882, n = q ? 88200 : 4410; const char *w = q ? "settled" : "first 60 ms";
        gain(MS_OTA_LP, 1000, 0, 100, 3); sprintf(b, "16 same at 3 V, %s: H2 (dB)", w); near_(b, DB(tone(200, from, n) / tone(100, from, n)), q ? -26.9 : -28, 1); sprintf(b, "16 same at 3 V, %s: H3 (dB)", w); near_(b, DB(tone(300, from, n) / tone(100, from, n)), q ? -26.1 : -27, 1);
        gain(MS_OTA_LP, 1000, 0, 100, 6); sprintf(b, "17 same at 6 V, %s: level against 10 mV (dB)", w); near_(b, DB(tone(100, from, n) / 6) - c, q ? -2.9 : -2.5, .3); sprintf(b, "17 same at 6 V, %s: H2 (dB)", w); near_(b, DB(tone(200, from, n) / tone(100, from, n)), q ? -8.3 : -9, 1);
    }
    c = gain(MS_OTA_LP, 1000, .5, 1000, .01); near_("18 LP at fc, PEAK 5, 0.93 V against 10 mV (dB)", gain(MS_OTA_LP, 1000, .5, 1000, .93) - c, -1.6, .2); near_("18 same, 1.87 V (dB)", gain(MS_OTA_LP, 1000, .5, 1000, 1.87) - c, -4.6, .2);
    for (int i = 0; i < 2; i++) { start(MS_OTA_LP, 0, i); go(1000, 1000, SAW, 0, 6, 0, 8000); sprintf(b, "19 LP, 6 V saw, PEAK %d: lowest output (V)", 10 * i); line(b, low(4000, 4000), -3.1, -2.6); }
    for (int i = 0; i < 2; i++) { start(MS_OTA_LP, 0, 0); go(1000, 1000, SQUARE, 200, i ? 4 : 1, 0, 882); int n = 662; while (Y[n] <= 0 && n < 881) n++; sprintf(b, "20 LP, 200 Hz square, %d V: back through 0 after (ms)", i ? 4 : 1); near_(b, (n - 661.5 - Y[n] / (Y[n] - Y[n - 1])) / 88.2, i ? 1.24 : .28, .03); }
    for (int i = 0; i < 2; i++) { start(MS_OTA_LP, 0, i ? .8 : .3); go(300, 300, ZERO, 0, 0, 0, 200); go(1200, 1200, ZERO, 0, 0, 0, 1000); c = low(0, 1000); sprintf(b, "21 LP, cutoff step 300 to 1200 Hz, PEAK %d (mV)", i ? 8 : 3); near_(b, 1e3 * c, i ? -52 : -32, 3); }
    P.thump = 0; ms_ota_init(&T, &P); go(300, 300, ZERO, 0, 0, 0, 200); go(1200, 1200, ZERO, 0, 0, 0, 1000); near_("21 same, thump 0 (mV)", 1e3 * low(0, 1000), 0, .001);
    P.thump = .5f; ms_ota_init(&T, &P); go(300, 300, ZERO, 0, 0, 0, 200); go(1200, 1200, ZERO, 0, 0, 0, 1000); near_("21 same, thump 0.5 (mV)", 1e3 * low(0, 1000), .5e3 * c, .05e3 * -c);
    gain(MS_OTA_HP, 1000, .85, 1000, .93); near_("22 HP at fc, PEAK 8.5, 0.93 V: H3 (dB)", harm(1000, 3), -27, 1);
    start(MS_OTA_LP, 0, .8); go(1000, 1000, SAW, 0, .93, 0, 4000); double lv[22], mx = -99; bands(Y + 2400, lv); c = 0; for (int j = 0; j < 22; j++) if (ota_bands[j] > mx) mx = ota_bands[j];
    for (int j = 0; j < 22; j++) if (ota_bands[j] > mx - 40 && fabs(lv[j] - ota_bands[j]) > c) c = fabs(lv[j] - ota_bands[j]);
    line("23 LP 1 kHz, PEAK 8, saw 0.93 V: worst third octave (dB)", c, 0, .3);
    line("24 notch, LP 500 Hz, HP 2 kHz, PEAK 0, 50 mV at 700 Hz (dB)", (start(MS_OTA_NOTCH, 0, 0), go(2000, 500, SINE, 700, .05, 0, 176400), DB(tone(700, 88200, 88200) / .05)), -200, -40);
}

static void more(void) {
    char b[99]; double c, d;
    puts("-- knob side");
    d = 0; for (int i = 0; i <= 200; i++) { c = fabs(ms_ota_cut_u(ms_ota_u_cut(i / 200.f)) - i / 200.); if (c > d) d = c; } line("knob travel to octaves and back, worst error of travel", d, 0, 1e-5);
    d = 0; for (double f = 22; f < 24000; f *= 1.01) { c = fabs(cents(ms_ota_hz(ms_ota_u((float)f)), f)); if (c > d) d = c; } line("Hz to octaves and back, 22 Hz to 24 kHz, worst (cents)", d, 0, .5);
    start(MS_OTA_LP, 0, 0); d = 0; for (double u = -11.9; u < 6.4; u += .0137) { float x[2] = { 0, 0 }, y[2]; ms_ota_tick(&T, x, (float)u, (float)u, y); double f = oct(u); f *= 1 - f / 830e3 - .0081 * f * f * 1e-8; if (f > 24e3) f = 24e3; c = fabs(cents(T.g[1], tan(M_PI * f / FS2))); if (c > d) d = c; } line("cutoff table against the law, worst (cents)", d, 0, .15);
    static const double kn[5] = { .1, .3, .5, .7, .9 }, tw[5] = { 33, 14, -62, -145, -205 }; start(MS_OTA_LP, 0, 0);
    for (int i = 0; i < 5; i++) { float x[2] = { 0, 0 }, y[2], u = ms_ota_u_cut((float)kn[i]); double g[2]; for (int j = 0; j < 2; j++) { P.temp = j ? 10 : 0; ms_ota_set(&T, &P); ms_ota_tick(&T, x, u, u, y); g[j] = atan(T.g[1]); } sprintf(b, "+10 K, knob %g (cents)", 10 * kn[i]); near_(b, cents(g[1], g[0]), tw[i], 12); }
    P.temp = 0; P.tol_lp = .1f; P.amount_lp = 1.04f; ms_ota_set(&T, &P); { float x[2] = { 0, 0 }, y[2]; ms_ota_tick(&T, x, 2, 2, y); near_("tolerance: 0.1 octave and 4 % on U = 2, error against U = 2.18 (cents)", cents(T.g[1], tan(M_PI * ms_ota_hz(2.18f) * (1 - ms_ota_hz(2.18f) / 830e3 - .0081 * pow(ms_ota_hz(2.18f) / 1e4, 2)) / FS2)), 0, .2); }

    puts("-- R9: 4.7k as modelled, 47k as printed (recipe, 9 no. 1)");
    static const double h9[2][2] = { { -70, -64 }, { -38.6, -13.7 } };
    for (int r = 0; r < 2; r++) for (int i = 0; i < 2; i++) { start(MS_OTA_HP, 0, 0); T.r9 = r ? 47e3 : MS_OTA_R9; T.fresh = 1; ms_ota_set(&T, &P); go(30, 1000, SINE, 1000, i ? 1.87 : .93, 0, 176400); sprintf(b, "HP open, R9 %s, 1 kHz at %g V: H2 (dB)", r ? "47k" : "4.7k", i ? 1.87 : .93); near_(b, harm(1000, 2), h9[r][i], 1.5); }
    line("same, 47k: lowest output (V)", T.k.yc2[0], -1.05, -.95);

    puts("-- modes");
    for (int m = 0; m < 4; m++) {         /* from each mode to the next and back while a saw plays: no step larger than the signals' own */
        const int to = (m + 1) & 3; double j0 = 0, j1 = 0; ms_ota_default(&P); P.mode = m; P.peak_hp = .3f; P.peak_lp = .3f; ms_ota_init(&T, &P); go(300, 1000, SINE, 110.25, .93, 0, 40000);
        for (int i = 20000; i < 39999; i++) { c = fabs(Y[i + 1] - Y[i]); if (c > j0) j0 = c; } P.mode = to; ms_ota_set(&T, &P); go(300, 1000, SINE, 110.25, .93, 0, 40000); for (int i = 0; i < 20000; i++) { c = i ? fabs(Y[i] - Y[i - 1]) : 0; if (c > j1) j1 = c; } for (int i = 20000; i < 39999; i++) { c = fabs(Y[i + 1] - Y[i]); if (c > j0) j0 = c; }
        sprintf(b, "mode %d to %d: largest step against the steady signal's", m, to); line(b, j1 / j0, 0, 1.6);
    }
    start(MS_OTA_HPLP, 0, 0); P.ms10 = 1; ms_ota_init(&T, &P); go(5000, 1000, SINE, 100, .5, 0, 176400); near_("ms10: the high-pass is out of the way, 100 Hz (dB)", DB(tone(100, 88200, 88200) / .5), 0, .2);
    c = (start(MS_OTA_HPLP, 0, 0), go(1000, 1000, SINE, 1000, .01, 0, 176400), DB(tone(1000, 88200, 88200) / .01)); near_("in series, both at 1 kHz: HP + LP + load (dB)", c, gain(MS_OTA_HP, 1000, 0, 1000, .01) + gain(MS_OTA_LP, 1000, 0, 1000, .01), .05);
    { double w = -200; for (double f = 100; f < 2100; f *= 1.5) { start(MS_OTA_NOTCH, 0, 0); float ul = ms_ota_u((float)f), uh = ms_ota_u_notch(&T, ul); for (int i = 0; i < 88200; i += 2) { float x[2] = { (float)in_(SINE, 1.414 * f, .05, i), (float)in_(SINE, 1.414 * f, .05, i + 1) }, y[2]; ms_ota_tick(&T, x, uh, ul, y); Y[i] = y[0]; Y[i + 1] = y[1]; } c = DB(tone(1.414 * f, 44100, 44100) / .05); if (c > w) w = c; } line("notch locked two octaves apart, 100 Hz to 2 kHz, worst depth (dB)", w, -200, -35); }

    puts("-- glides, noise, extremes");
    start(MS_OTA_LP, 0, 0); go(1000, 1000, ZERO, 0, 0, 0, 2000); P.peak_lp = 1; ms_ota_set(&T, &P); int n = 0; while (T.k.pk[1] < .5494f && n < 88200) { go(1000, 1000, ZERO, 0, 0, 0, 2); n += 2; } near_("PEAK 0 to 10 arrives after (ms)", n / 88.2, 20.7, .8);
    ms_ota_default(&P); P.mode = MS_OTA_LP; P.peak_lp = 1; ms_ota_init(&T, &P); go(500, 500, ZERO, 0, 0, 0, NMAX); n = 0; while (fabs(Y[n]) < .5 && n < NMAX - 1) n++; line("PEAK 10, 500 Hz: the circuit's own noise makes it sing after (s)", n / FS2, .01, 1);
    P.peak_lp = 0; ms_ota_init(&T, &P); go(1000, 1000, ZERO, 0, 0, 0, 176400); d = 0; for (int i = 88200; i < 176400; i++) d += Y[i] * Y[i]; line("noise of node 18, PEAK 0, fc 1 kHz (uV rms)", 1e6 * sqrt(d / 88200), 2, 20);

    ms_rng_t R = { 11 }; double lo = 0, hi = 0; int bad = 0;                                   /* cutoff from floor to ceiling at every sample, PEAK 10, +-13.5 V, 20 s, every mode */
    start(MS_OTA_HPLP, 1, 1); P.noise = 20e-6f;
    for (int i = 0; i < 20 * 44100; i++) { if (i % 2205 == 0) { P.mode = i / 2205 & 3; ms_ota_set(&T, &P); } int sq = i / 37 & 1; float x[2] = { sq ? 13.5f : -13.5f, i & 4096 ? 13.5f * ms_white(&R) : (sq ? 13.5f : -13.5f) }, y[2]; ms_ota_tick(&T, x, ms_rand(&R) & 1 ? 9 : -12, ms_rand(&R) & 1 ? 9 : -12, y);
        for (int j = 0; j < 2; j++) { bad += ms_bad(y[j]); if (y[j] < lo) lo = y[j]; if (y[j] > hi) hi = y[j]; } }
    line("20 s of cutoff jumps each sample, PEAK 10, +-13.5 V: NaN", bad, 0, 0); line("same, lowest (V)", lo, -20.5, -2); line("same, highest (V)", hi, 2, 20.5);
    P.mode = MS_OTA_HPLP; P.peak_hp = P.peak_lp = 0; ms_ota_set(&T, &P); go(30, 5000, ZERO, 0, 0, 0, 176400); line("then silence: what is left after 2 s (V)", fabs(top(170000, 6000)) + fabs(low(170000, 6000)), 0, 1e-3);
    { union { uint32_t u; float f; } nan = { 0x7fc00000u }; float x[2] = { nan.f, nan.f }, y[2]; ms_ota_tick(&T, x, 0, 0, y); go(100, 1000, SINE, 200, .5, 0, 8000); bad = 0; for (int i = 64; i < 8000; i++) bad += ms_bad((float)Y[i]); line("one NaN at the input: NaN left after 0.7 ms", bad, 0, 0); line("same, the sound is back (V)", top(4000, 4000), .3, 1); }
    bad = 0; hi = 0; for (int q = 0; q < 20 * 44100 / 128; q++) {                              /* random legal parameters at every block, 20 s */
        P.mode = ms_rand(&R) & 3; P.ms10 = !(ms_rand(&R) & 15); P.peak_hp = .5f + .5f * ms_white(&R); P.peak_lp = .5f + .5f * ms_white(&R); P.thump = .5f + .5f * ms_white(&R); P.noise = 1e-5f + 1e-5f * ms_white(&R); P.tol_hp = .3f * ms_white(&R); P.tol_lp = .3f * ms_white(&R); P.amount_hp = 1 + .1f * ms_white(&R); P.amount_lp = 1 + .1f * ms_white(&R); P.temp = 25 * ms_white(&R);
        ms_ota_set(&T, &P); float uh = 14 * ms_white(&R), ul = 14 * ms_white(&R), am = 6 * ms_white(&R); for (int i = 0; i < 128; i++) { float x[2] = { am * ms_white(&R), am * ms_white(&R) }, y[2]; ms_ota_tick(&T, x, uh, ul, y); bad += ms_bad(y[0]) + ms_bad(y[1]); if (fabsf(y[0]) > hi) hi = fabsf(y[0]); } }
    line("20 s of random parameters: NaN", bad, 0, 0); line("same, largest output (V)", hi, 0, 25);

    puts("-- time");
    static const char *nm[4] = { "saw, HP 100 Hz, LP 1 kHz, PEAK 7", "same, LP 8 kHz", "noise of 6 V into open filters (worst)", "silence" }; double ns[4];
    for (int k = 0; k < 4; k++) { ms_ota_default(&P); P.peak_lp = .7f; ms_ota_init(&T, &P); float ul = ms_ota_u(k == 1 ? 8000 : (k == 2 ? 20000 : 1000)), uh = ms_ota_u(k == 2 ? 5000 : 100), sum = 0; double am = k == 3 ? 0 : (k == 2 ? 6 : .93), best = 1e9; static float X[1600]; for (int i = 0; i < 1600; i++) X[i] = (float)(am * (k == 2 ? ms_white(&R) : saw110[i % 800]));
        if (k == 3) { P.noise = 0; ms_ota_set(&T, &P); for (int i = 0; i < 10 * 44100; i++) { float x[2] = { i < 400 ? .5f : 0, 0 }, y[2]; ms_ota_tick(&T, x, uh, ul, y); } }          /* 10 s of nothing after a sound, noise off */
        for (int rep = 0; rep < 25; rep++) { double t0 = now(); for (int i = 0; i < 1600 * 10; i += 2) { float y[2]; ms_ota_tick(&T, X + i % 1600, uh, ul, y); sum += y[0]; } double t = (now() - t0) / 8000; if (t < best) best = t; }
        ns[k] = best * 1e9; printf("     %-39s %6.1f ns per 44.1 kHz sample, both filters   (%g)\n", nm[k], ns[k], sum * 0.); }
    line("25 silence costs no more than sound (ratio)", ns[3] / ns[0], 0, 1.25);
}

/* what tools/circuits/ota_compare.py reads: case, index, volts */
static void csv(const char *path) {
    FILE *f = fopen(path, "w"); if (!f) { perror(path); exit(2); } fprintf(f, "case,i,v\n");
    static const struct { const char *n; int hp; double fc, pk, a; } C[] = { { "lp_120_5", 0, 120, .5, .93 }, { "lp_1000_0", 0, 1000, 0, .93 }, { "lp_1000_8", 0, 1000, .8, .93 }, { "lp_1000_8_2", 0, 1000, .8, 1.87 }, { "lp_1000_5_6", 0, 1000, .5, 6 }, { "lp_3000_8", 0, 3000, .8, .93 }, { "lp_8000_5", 0, 8000, .5, .93 }, { "lp_12000_8", 0, 12000, .8, 1.87 },
        { "hp_120_8", 1, 120, .8, .93 }, { "hp_1000_5", 1, 1000, .5, .93 }, { "hp_1000_8", 1, 1000, .8, 1.87 }, { "hp_1000_5_6", 1, 1000, .5, 6 }, { "hp_5000_5", 1, 5000, .5, .93 } };
    for (unsigned k = 0; k < sizeof C / sizeof *C; k++) { start(C[k].hp ? MS_OTA_HP : MS_OTA_LP, C[k].pk, C[k].pk); go(C[k].fc, C[k].fc, SAW, 0, C[k].a, 0, 4000); for (int i = 2400; i < 4000; i++) fprintf(f, "%s,%d,%.9g\n", C[k].n, i, Y[i]); }
    static const double fs[4] = { 500, 2000, 6000, 10000 }, ps[3] = { .9, .95, 1 };
    for (int hp = 0; hp < 2; hp++) for (int i = 0; i < 4; i++) for (int j = 0; j < 3; j++) { start(hp ? MS_OTA_HP : MS_OTA_LP, ps[j], ps[j]); go(fs[i], fs[i], ZERO, 0, 0, 1, 132300); fprintf(f, "%s_sing_%g_%g,0,%.9g\n%s_sing_%g_%g,1,%.9g\n", hp ? "hp" : "lp", fs[i], ps[j], cents(hz(88200, 44100), fs[i]), hp ? "hp" : "lp", fs[i], ps[j], top(88200, 44100)); }
    for (int hp = 0; hp < 2; hp++) for (int k = 0; k < 2; k++) {        /* cutoff at audio rate; the control sample belongs to the second audio sample */
        const double fm = k ? 1000 : 110.25, dep = k ? 1 : 1.5; start(hp ? MS_OTA_HP : MS_OTA_LP, .5, .5);
        for (int i = 0; i < 4000; i += 2) { float u = ms_ota_u((float)(1000 * pow(2, dep * sin(2 * M_PI * fm * (i + 1) / FS2)))), x[2] = { (float)(.93 * saw110[i % 800]), (float)(.93 * saw110[(i + 1) % 800]) }, y[2]; ms_ota_tick(&T, x, u, u, y); if (i >= 2400) for (int j = 0; j < 2; j++) fprintf(f, "%s_mod_%d,%d,%.9g\n", hp ? "hp" : "lp", (int)fm, i + j, y[j]); } }
    fclose(f);
}

int main(int argc, char **argv) {
    mk_saw(); if (argc > 1) csv(argv[1]);
    acceptance(); more();
    printf("%d of %d%s\n", total - fails, total, fails ? "   FAILED" : ", all passed");
    return fails != 0;
}
