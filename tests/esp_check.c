/* esp_check.c - acceptance of ms_esp.h against docs/circuits/esp.md, section 6. Author: Filliformes, MIT
 * With a folder as argument it also writes the signals that tools/circuits/esp_compare.py reads. */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "../src/dsp/ms20/ms_esp.h"
#if defined(__SSE__)
#include <xmmintrin.h>
#endif
#define N_(a) ((int)(sizeof(a) / sizeof((a)[0])))
static int fails, lines;
static void line(const char *n, double got, double lo, double hi) { int ok = got >= lo && got <= hi; fails += !ok; lines++; printf("%s %-66s %12.6g   [%g .. %g]\n", ok ? "ok  " : "FAIL", n, got, lo, hi); }
static void tol(const char *n, double got, double want, double t) { line(n, got, want - t, want + t); }
static void info(const char *n, double got) { printf("     %-66s %12.6g\n", n, got); }
static double db(double r) { return 20 * log10(fabs(r) + 1e-30); }
static double cents(double a, double b) { return 1200 * log2(fmax(a, 1e-6) / b); }
static const double PI2 = 6.283185307179586;

/* ---------------------------------------------------------------- run a signal through the header */
#define MAXN 90000
typedef struct { int n; float in[MAXN], a0[MAXN], a1[MAXN], y[MAXN], c[MAXN], cv[MAXN], env[MAXN], p0[MAXN], p1[MAXN]; signed char on[MAXN]; } rec;
static rec R; static ms_esp_t T;
static void run_on(ms_esp_t *t, rec *r) {
    for (int i = 0; i < r->n; i++) {
        ms_esp_out o; ms_esp_tick(t, r->in[i], &o);
        r->a0[i] = o.amp[0]; r->a1[i] = o.amp[1]; r->y[i] = o.filter / MS_ESP_FILTOUT; r->cv[i] = o.cv; r->c[i] = o.cv / t->cvg; r->env[i] = o.env; r->on[i] = (signed char)o.on; r->p0[i] = o.pin3[0]; r->p1[i] = o.pin3[1];
    }
}
static void run(const ms_esp_p *p) { ms_esp_init(&T); ms_esp_set(&T, p); run_on(&T, &R); }
static void sine(double f, double dbfs, double dur) { R.n = (int)(MS_FS * dur); for (int i = 0; i < R.n; i++) R.in[i] = (float)(pow(10, dbfs / 20) * sin(PI2 * f * i / MS_FS)); }
/* amplitude of the component at f, second half. The amplifier is read on the mean of its two samples, as in the reference */
static double amp1(const float *a, const float *b, double g, double f) {
    double re = 0, im = 0; int k = R.n / 2;
    for (int i = k; i < R.n; i++) { double v = (b ? 0.5 * (a[i] + b[i]) : a[i]) * g; re += v * cos(PI2 * f * i / MS_FS); im += v * sin(PI2 * f * i / MS_FS); }
    return 2 * sqrt(re * re + im * im) / (R.n - k);
}
static double mean(const float *v, int a, int b) { double s = 0; for (int i = a; i < b; i++) s += v[i]; return s / (b - a); }
static double top(const float *v, int a, int b) { double m = -1e30; for (int i = a; i < b; i++) if (v[i] > m) m = v[i]; return m; }
static double bot(const float *v, int a, int b) { double m = 1e30; for (int i = a; i < b; i++) if (v[i] < m) m = v[i]; return m; }

/* ---------------------------------------------------------------- spectrum: worst line that is not a harmonic of f0 */
static void fft(double *re, double *im, int n) {
    for (int i = 1, j = 0; i < n; i++) { int b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) { double t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; } }
    for (int l = 2; l <= n; l <<= 1) for (int i = 0; i < n; i += l) for (int k = 0; k < l / 2; k++) {
        double c = cos(PI2 * k / l), s = -sin(PI2 * k / l), *a = re + i + k, *b = im + i + k, x = a[l / 2] * c - b[l / 2] * s, y = a[l / 2] * s + b[l / 2] * c;
        a[l / 2] = *a - x; b[l / 2] = *b - y; *a += x; *b += y; }
}
static double alias(const double *v, int n, double fs, double f0, double fmax) {
    static double re[65536], im[65536]; double all = 0, bad = 0;
    for (int i = 0; i < n; i++) { double w = 0.42 - 0.5 * cos(PI2 * i / (n - 1)) + 0.08 * cos(2 * PI2 * i / (n - 1)); re[i] = v[i] * w; im[i] = 0; }
    fft(re, im, n);
    for (int k = 0; k < n / 2; k++) { double f = k * fs / n, a = hypot(re[k], im[k]), d = fabs(f - f0 * floor(f / f0 + 0.5)); if (a > all) all = a; if (f > 50 && f < fmax && d >= 40 && a > bad) bad = a; }
    return db(bad / all);
}
static double alias_amp(double level, double f0, double vpk, int ms10) {      /* the amplifier alone, fed at 88.2 kHz */
    static double v[32768]; ms_esp_p p = ms_esp_default(); p.level = (float)level; p.ms10 = ms10; ms_esp_init(&T); ms_esp_set(&T, &p);
    for (int i = -8000; i < 32768; i++) { float u = (float)(vpk * sin(PI2 * f0 * i / MS_FS2)), y = ms10 ? ms_esp_amp10(&T, u) : ms_esp_amp(&T, u); if (i >= 0) v[i] = y; }
    return alias(v, 32768, MS_FS2, f0, 15000);
}
static double alias_all(double level, double f0, double fsdb, int ms10) {     /* from the line-in, half-band included */
    static double v[32768]; ms_esp_p p = ms_esp_default(); p.level = (float)level; p.ms10 = ms10; ms_esp_init(&T); ms_esp_set(&T, &p);
    for (int i = -4000; i < 16384; i++) { ms_esp_out o; ms_esp_tick(&T, (float)(pow(10, fsdb / 20) * sin(PI2 * f0 * i / MS_FS)), &o); if (i >= 0) { v[2 * i] = ms10 ? o.pin3[0] : o.amp[0]; v[2 * i + 1] = ms10 ? o.pin3[1] : o.amp[1]; } }
    return alias(v, 32768, MS_FS2, f0, 15000);
}

/* ---------------------------------------------------------------- the five sounds of section 3.6 */
static double F0[MAXN];
static const double vph[40] = { 0.537877, 1.48717, 5.032004, 3.655978, 0.591128, 2.720037, 3.008442, 1.00316, 4.613145, 0.71386, 2.456913, 3.245128, 2.704344, 3.685095, 4.633621, 6.005358, 1.784783, 4.072876, 4.372236, 1.838286,
    0.009358, 6.113331, 1.87396, 1.971832, 5.599946, 3.674823, 2.959825, 4.85618, 0.190573, 4.439741, 2.350251, 0.570555, 4.14794, 5.849593, 1.301161, 3.956966, 1.872464, 4.658232, 4.535195, 1.373533 };
enum { SWEEP, SAW, VOICE, PLUCK, DRUM };
static void sound(int s, double dbfs) {
    static const double dur[] = { 2, 1, 1, 1.5, 0.6 }; static double v[MAXN]; double ph = 0, pk = 0; int n = R.n = (int)(MS_FS * dur[s]); ms_rng_t r = { 5 };
    for (int i = 0; i < n; i++) {
        double t = i / MS_FS, y = 0, f = 110;
        if (s == SWEEP) f = 60 * pow(25, t / 2); else if (s == SAW) f = 220 * pow(2, 50 / 1200. * sin(PI2 * 5.5 * t)); else if (s == VOICE) f = 150 * pow(2, 20 / 1200. * sin(PI2 * 5 * t)); else if (s == DRUM) f = 55 + 125 * exp(-t / 0.03);
        ph += PI2 * f / MS_FS; F0[i] = f;
        if (s == SWEEP) y = sin(ph);
        else if (s == SAW) { for (int k = 1; k < 82; k++) if (k * f < 18000) y += sin(k * ph) / k; }
        else if (s == VOICE) { for (int k = 1; k <= 40; k++) { double q = 150. * k, a = (k == 2 ? 3 * (1 + 4 * exp(-pow((150. - 700) / 150, 2)) + 2.5 * exp(-pow((150. - 1200) / 150, 2))) : (1 + 4 * exp(-pow((q - 700) / 150, 2)) + 2.5 * exp(-pow((q - 1200) / 150, 2))) / k); y += a * sin(k * ph + vph[k - 1]); }
            y *= fmin(t / 0.05, 1) * fmin((1 - t) / 0.1, 1); }
        else if (s == PLUCK) { for (int k = 1; k < 80; k++) y += sin(PI2 / 2 * k / 7) / k * exp(-6.9 * t * (1 + 0.12 * k) / 3) * cos(PI2 * k * 110 * sqrt((1 + 1e-4 * k * k) / 1.0001) * t); y *= fmin(t / 0.001, 1); }
        else y = sin(ph) * exp(-t / 0.12) + 0.35 * ms_gauss(&r) * exp(-t / 0.008);
        v[i] = y; if (fabs(y) > pk) pk = fabs(y);
    }
    for (int i = 0; i < n; i++) R.in[i] = (float)(v[i] / pk * pow(10, dbfs / 20));
}
static int cmp(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }
static double SM[MAXN];
static double judge(double f0) {                         /* median error in cents, ripple removed by a mean over one period */
    static double e[MAXN]; int n = (int)(MS_FS / f0 + 0.5), m = 0; double s = 0;
    for (int i = 0; i < R.n; i++) { s += R.c[i]; if (i >= n) s -= R.c[i - n]; int k = i - n / 2; if (k >= 0) SM[k] = s / n / MS_ESP_VPH; }
    for (int i = R.n / 4; i < R.n * 4 / 5; i++) e[m++] = cents(SM[i], F0[i]);
    qsort(e, (size_t)m, sizeof *e, cmp); return e[m / 2];
}
static double lag_ms(void) {
    int a = R.n / 4, b = R.n * 4 / 5, best = 0; double top_ = -2, ma = 0, mb = 0;
    for (int i = a; i < b; i++) { ma += log2(fmax(SM[i], 1)); mb += log2(F0[i]); } ma /= b - a; mb /= b - a;
    for (int k = 0; k < (int)(0.03 * MS_FS); k++) { double xy = 0, xx = 0, yy = 0; for (int i = a; i + k < b; i++) { double x = log2(fmax(SM[i + k], 1)) - ma, y = log2(F0[i]) - mb; xy += x * y; xx += x * x; yy += y * y; } xy /= sqrt(xx * yy); if (xy > top_) { top_ = xy; best = k; } }
    return best / MS_FS * 1e3;
}

/* ---------------------------------------------------------------- acceptance lines of the recipe */
static void acceptance(void) {
    ms_esp_p d = ms_esp_default(), p; char s[96]; const double iA = 1 / MS_ESP_AMPOUT;
    static const struct { double f, l, x, v, t; } A[] = { { 1000, -40, .5, .2138, .1 }, { 50, -40, .5, .2012, .1 }, { 5000, -40, .5, .1509, .3 }, { 1000, -40, .25, .0869, .1 }, { 1000, -90, 1, .2203, .2 } };
    for (int i = 0; i < N_(A); i++) { p = d; p.level = (float)A[i].x; sine(A[i].f, A[i].l, .4); run(&p); snprintf(s, sizeof s, "%d amplifier %g Hz, %g dBFS, level %g: dB from %.4f V", i + 1, A[i].f, A[i].l, A[i].x, A[i].v); tol(s, db(amp1(R.a0, R.a1, iA, A[i].f) / A[i].v), 0, A[i].t); }
    double w0 = 0, w1 = 0; for (int i = 0; i < 6; i++) { static const double x[] = { .5, .6, .75, .9, .97, 1 }; p = d; p.level = (float)x[i]; sine(300, 0, .2); run(&p); double m = fmax(top(R.a0, 4410, R.n), -bot(R.a1, 4410, R.n)); if (!i || m < w0) w0 = m; if (m > w1) w1 = m; }
    tol("6 overload, level 0.5 to 1: smallest peak at AMP OUT, V", w0, 1.476, .01476); tol("6 overload, level 0.5 to 1: largest peak at AMP OUT, V", w1, 1.476, .01476); tol("6 the same at IC7b, V", w1 * iA, 13.5, .135);
    /* duty: 1.5 (sin + 0.5 sin) V at the jack */
    for (int half = 0; half < 2; half++) { p = d; if (half) p.level = 1; double a = half ? 0.5 : 1.5; R.n = 44100; for (int i = 0; i < R.n; i++) { double t = i / MS_FS; R.in[i] = (float)(a / MS_ESP_VREF * (sin(PI2 * 200 * t) + .5 * sin(PI2 * 400 * t + 1)) * fmin(t / 1e-4, 1)); } run(&p);
        int c = 0; for (int i = 22050; i < 44100; i++) c += (R.a0[i] > 0) + (R.a1[i] > 0); tol(half ? "7b the same, level 1, 0.5 V, both op-amps on their rails (reference 60.6), %" : "7 uneven wave over the clip: time above zero, %", 100. * c / 44100, half ? 60.6 : 58.0, .5); }
    line("8 alias, 1234.5 Hz 5.6 Vpk, amplifier fed at 88.2 kHz, dB", alias_amp(.5, 1234.5, 5.6, 0), -200, -70);
    line("8b the same from the line-in, half-band included, dB", alias_all(.5, 1234.5, db(5.6 / 1.5), 0), -200, -70);
    static const double al[][3] = { { .75, 1234.5, 1.5 }, { 1, 1234.5, 1.5 }, { 1, 3021, 1.5 }, { 1, 5003, 1.5 } };
    for (int i = 0; i < N_(al); i++) { snprintf(s, sizeof s, "alias from the line-in, level %g, %g Hz, %g Vpk, dB", al[i][0], al[i][1], al[i][2]); info(s, alias_all(al[i][0], al[i][1], db(al[i][2] / 1.5), 0)); }
    static const struct { double f, lo, hi, v, t; } B[] = { { 47.3, 0, 1, -10.5, .2 }, { 300, 0, 1, -4.8, .1 }, { 568.4, 0, .5, -16.64, .1 }, { 1000, 1, 1, -22.06, .2 } };
    for (int i = 0; i < N_(B); i++) { p = d; p.lo_cut = (float)B[i].lo; p.hi_cut = (float)B[i].hi; sine(B[i].f, -30, .6); run(&p); snprintf(s, sizeof s, "%d amplifier to IC5, %g Hz, LOW %g HIGH %g, dB", 9 + i, B[i].f, B[i].lo, B[i].hi); tol(s, db(amp1(R.y, 0, 1, B[i].f) / amp1(R.a0, R.a1, iA, B[i].f)), B[i].v, B[i].t); }
    static const struct { double f, lo, v, r; } C[] = { { 220, 0, 1.9246, 26 }, { 440, 0, 3.8492, 5.5 }, { 1400, 0, 12.2475, 0 }, { 1800, 0, 13.5, 0 }, { 110, 0, 0.9623, 109 }, { 440, .5, 3.8492, 91 } };
    for (int i = 0; i < N_(C); i++) { p = d; p.lo_cut = (float)C[i].lo; sine(C[i].f, -12, .3); run(&p); int a = R.n - (int)(10 * MS_FS / C[i].f + .5);
        snprintf(s, sizeof s, "%d IC3 mean, %g Hz, LOW %g: %% from %g V", i == 3 ? 14 : 13, C[i].f, C[i].lo, C[i].v); tol(s, 100 * (mean(R.c, a, R.n) / C[i].v - 1), 0, .1);
        if (C[i].r > 0) { snprintf(s, sizeof s, "%d CV ripple, %g Hz, LOW %g, cents pp", C[i].lo > 0 ? 16 : 15, C[i].f, C[i].lo); tol(s, cents(top(R.c, a, R.n), bot(R.c, a, R.n)), C[i].r, .05 * C[i].r); } }
    R.n = 22050; for (int i = 0; i < R.n; i++) R.in[i] = i < 11025 ? (float)(.251189 * sin(PI2 * 220 * i / MS_FS)) : i < 17640 ? (float)(.251189 * sin(PI2 * 440 * i / MS_FS)) : 0; run(&d);
    { int i; for (i = 0; i < R.n - 50; i++) SM[i] = i < 50 ? 0 : mean(R.c, i - 50, i + 50) / MS_ESP_VPH; int n = R.n - 50;
      for (i = 11025; i < n && SM[i] <= 330; i++) {} tol("17 step 220 to 440 Hz: reaches 330 Hz after, ms", (i - 11025) / 44.1, 10.9, 1.5); for (; i < n && SM[i] <= 418; i++) {} tol("17 418 Hz after, ms", (i - 11025) / 44.1, 24.5, 1.5);
      for (i = 17640; i < n && SM[i] >= 220; i++) {} tol("18 440 Hz stops: down to 220 Hz after, ms", (i - 17640) / 44.1, 11.2, 1.5); for (; i < n && SM[i] >= 22; i++) {} tol("18 22 Hz after, ms", (i - 17640) / 44.1, 30.1, 1.5); }
    sine(300, -46.5, .3); run(&d); line("19 IC3, 300 Hz at -46.5 dBFS, V", mean(R.c, R.n - 2000, R.n), 0, 1e-9);
    sine(300, -45, .3); run(&d); tol("19 IC3, 300 Hz at -45 dBFS, V", mean(R.c, R.n - 2205, R.n), 2.625, .005 * 2.625);
    sine(100, -12, .4); for (int i = 13230; i < R.n; i++) R.in[i] = 0; run(&d); tol("20 ENV OUT, 100 Hz at -12 dBFS, peak, V", top(R.env, 12348, 13230), 4.16, .0832); tol("20 trough, V", bot(R.env, 12348, 13230), 2.92, .0584);
    { int a = 13230, b; double m = .8 * top(R.env, 12348, 13230); while (R.env[a] >= m) a++; for (b = a; R.env[b] >= R.env[a] / 2.718281828; b++) {} tol("21 ENV OUT release to 1/e, ms", (b - a) / 44.1, 22, .5); }
    static const struct { double x, u, d; } G[] = { { .1, 1.44, .82 }, { .5, 3.97, 3.18 } };
    for (int i = 0; i < 2; i++) { p = d; p.threshold = (float)G[i].x; R.n = 88200; for (int k = 0; k < R.n; k++) R.in[k] = (float)(.6 * fmin(k / 44100., 2 - k / 44100.) * sin(PI2 * 2000 * k / MS_FS)); run(&p);
        int k = 0; while (k < R.n && !R.on[k]) k++; snprintf(s, sizeof s, "22 trigger on, THRESHOLD %g, V at ENV OUT", G[i].x); tol(s, R.env[k], G[i].u, .01 * G[i].u); while (k < R.n && R.on[k]) k++; snprintf(s, sizeof s, "22 trigger off, THRESHOLD %g, V at ENV OUT", G[i].x); tol(s, R.env[k], G[i].d, .01 * G[i].d); }
    { double k = MS_ESP_VPH / MS_ESP_VCOHZ; tol("23 CV ADJUST at 0, cents from unison", 1200 * log2(ms_esp_cv_gain(0, 133333) * k), -4084, 5); tol("23 CV ADJUST at 1, cents from unison", 1200 * log2(ms_esp_cv_gain(1, 133333) * k), 74, 5); tol("23 travel for unison", ms_esp_unison(133333), .979, .002);
      sine(440, -12, .3); run(&d); tol("23 440 Hz with CV ADJUST at unison: cents at the jack", cents(mean(R.cv, R.n - 4410, R.n) / MS_ESP_VCOHZ, 440), 0, 2); }
    sound(VOICE, -12); run(&d); tol("24 voice, HIGH 1: error, cents", judge(150), 1201, 5); p = d; p.hi_cut = .25f; run(&p); tol("24 voice, HIGH 0.25: error, cents", judge(150), 1, 5);
    sound(SAW, -12); run(&d); judge(220); tol("25 saw with vibrato, LOW 0: lag, ms", lag_ms(), 12.7, 1); p = d; p.lo_cut = .3f; p.hi_cut = .6f; run(&p); judge(220); tol("25 the same, LOW 0.3, HIGH 0.6, ms", lag_ms(), 7.1, 1);
    p = d; p.ms10 = 1; p.active = 0; sine(1000, -50, .3); run(&p); tol("26 MS-10 input, travel 0.5, dB", db(amp1(R.p0, 0, 1 / MS_ESP_PIN3 / MS_ESP_VREF, 1000)) + 50, -3.6, .1); p.level = 1; run(&p); tol("26 MS-10 input, travel 1, dB", db(amp1(R.p0, 0, 1 / MS_ESP_PIN3 / MS_ESP_VREF, 1000)) + 50, 40.5, .1);
}

/* ---------------------------------------------------------------- what the recipe asks for in words */
static void extras(void) {
    ms_esp_p d = ms_esp_default(), p; char s[96];
    /* MS-10 */
    p = d; p.ms10 = 1; p.active = 0; p.level = 1; sine(300, 0, .2); run(&p); tol("MS-10 input: ceiling at pin 3, V", top(R.p0, 4410, R.n), .13366, .0014);
    line("MS-10 input inverts: product with the input", mean(R.p0, 100, 160) * mean(R.in, 100, 160), -1, 0);
    sine(10000, -50, .3); run(&p); double hi = amp1(R.p0, R.p1, 1, 10000); sine(1000, -50, .3); run(&p); tol("MS-10 input, travel 1: 10 kHz against 1 kHz, dB (IC5a 3 MHz: -0.5)", db(hi / amp1(R.p0, R.p1, 1, 1000) / cos(PI2 * 10000 / MS_FS2 / 2)), -.5, .15);
    p.level = .5f; sine(10000, -50, .3); run(&p); hi = amp1(R.p0, R.p1, 1, 10000); sine(1000, -50, .3); run(&p); tol("MS-10 input, travel 0.5: 10 kHz against 1 kHz, dB", db(hi / amp1(R.p0, R.p1, 1, 1000) / cos(PI2 * 10000 / MS_FS2 / 2)), 0, .15);
    line("MS-10 input: alias, 1234.5 Hz 15 dB over the clip, dB", alias_amp(1, 1234.5, .127 * 5.62, 1), -200, -70);
    /* the other outputs do not know about the MS-10 amplifier */
    { static rec A; sound(PLUCK, -12); run(&d); A = R; p = d; p.ms10 = 1; run(&p); double e = 0; for (int i = 0; i < R.n; i++) e = fmax(e, fabs(R.a0[i] - A.a0[i]) + fabs(R.cv[i] - A.cv[i]) + fabs(R.env[i] - A.env[i])); line("ms10 = 1: largest change of AMP, CV and ENV OUT, V", e, 0, 0);
      p = d; p.active = MS_ESP_USE_JACKS; run(&p); e = 0; for (int i = 0; i < R.n; i++) e = fmax(e, fabs(R.a0[i] - A.a0[i]) + fabs(R.y[i] - A.y[i]) + fabs(R.env[i] - A.env[i])); line("CV not patched: largest change of the other outputs, V", e, 0, 0); line("CV not patched: largest CV, V", top(R.cv, 0, R.n), 0, 0);
      /* pause: loud sound, off, on again must equal a new instance */
      sine(80, 0, .5); p = d; p.level = 1; run(&p); ms_esp_p q = p; q.active = 0; ms_esp_set(&T, &q); ms_esp_out o; for (int i = 0; i < 5000; i++) ms_esp_tick(&T, 1, &o); line("active = 0: outputs, V", fabs(o.amp[0]) + fabs(o.cv) + fabs(o.env) + fabs(o.filter), 0, 0);
      sound(SAW, -12); ms_esp_set(&T, &d); run_on(&T, &R); A = R; run(&d); e = 0; for (int i = 0; i < R.n; i++) e = fmax(e, fabs(R.a0[i] - A.a0[i]) + fabs(R.cv[i] - A.cv[i]) + fabs(R.env[i] - A.env[i])); line("after a pause: largest difference from a new instance, V", e, 0, 0);
      ms_esp_restart(&T); run_on(&T, &R); e = 0; for (int i = 0; i < R.n; i++) e = fmax(e, fabs(R.a0[i] - A.a0[i]) + fabs(R.cv[i] - A.cv[i])); line("after ms_esp_restart: the same, V", e, 0, 0); }
    /* Track and Quantized */
    static const double tf[] = { 98, 220, 440, 1318.5 };
    for (int i = 0; i < N_(tf); i++) { p = d; p.pitch_mode = MS_ESP_TRACK; sine(tf[i], -12, .6); run(&p); snprintf(s, sizeof s, "Track, %g Hz sine: cents at the jack", tf[i]); tol(s, cents(mean(R.cv, R.n - 4410, R.n) / MS_ESP_VCOHZ, tf[i]), 0, 3); }
    p = d; p.pitch_mode = MS_ESP_TRACK; sound(VOICE, -12); run(&p); tol("Track, voice with a strong second harmonic: error, cents", judge(150), 0, 10); sound(PLUCK, -12); run(&p); tol("Track, plucked string: error, cents", judge(110), 0, 10);
    p = d; p.pitch_mode = MS_ESP_QUANT; sine(450, -12, .5); run(&p); tol("Quantized, 450 Hz: Hz at the jack", mean(R.cv, R.n - 4410, R.n) / MS_ESP_VCOHZ, 440, .3); sine(455, -12, .5); run(&p); tol("Quantized, 455 Hz: Hz at the jack", mean(R.cv, R.n - 4410, R.n) / MS_ESP_VCOHZ, 466.164, .3); sine(100, -12, .5); run(&p); tol("Quantized, 100 Hz: Hz at the jack", mean(R.cv, R.n - 4410, R.n) / MS_ESP_VCOHZ, 97.999, .1);
    p = d; p.pitch_mode = MS_ESP_TRACK; ms_rng_t r = { 3 }; sound(PLUCK, -12); for (int i = 0; i < R.n; i++) R.in[i] = i < 33075 ? R.in[i] : 0; R.n = 88200; for (int i = 66150; i < R.n; i++) R.in[i] = 0;
    run(&p); tol("Track holds after the sound stops: cents from 110 Hz, 1 s later", cents(R.cv[R.n - 1] / MS_ESP_VCOHZ, 110), 0, 10);
    static const double hc[] = { 1, .5, 0 }; for (int j = 0; j < 3; j++) { sine(220, -12, 2); for (int i = 0; i < R.n; i++) R.in[i] = (float)((i < 22050 ? R.in[i] : 0) + 1e-4 * ms_gauss(&r)); p.hi_cut = (float)hc[j]; run(&p); double e = 0; for (int i = 24000; i < R.n; i++) e = fmax(e, fabs(cents(R.cv[i] / MS_ESP_VCOHZ, 220))); snprintf(s, sizeof s, "Track, silence with hiss at -80 dBFS, HIGH %g: held pitch moves, cents", hc[j]); line(s, e, 0, 50); }
    p = d; p.pitch_mode = MS_ESP_TRACK; R.n = 44100; { double ph = 0; for (int i = 0; i < R.n; i++) { ph += PI2 * (i < 22050 ? 220 : 440) / MS_FS; R.in[i] = (float)(.25 * sin(ph)); } }
    static const double lg[] = { 1, 8 }; for (int j = 0; j < 2; j++) { p.lag = (float)lg[j]; run(&p); int a = 22050, b; while (R.cv[a] < R.cv[22049] * 1.02) a++; for (b = a; b < R.n && cents(R.cv[b] / MS_ESP_VCOHZ, 440) < -50; b++) {} snprintf(s, sizeof s, "Track, octave up, lag x %g: within 50 cents after detection, ms", lg[j]); tol(s, (b - a) / 44.1, 11.34 * lg[j] * log(.5 / .0285), 2.5 * lg[j]); snprintf(s, sizeof s, "Track, octave up, lag x %g: the whole delay, ms", lg[j]); info(s, (b - 22050) / 44.1); }
    p = d; p.pitch_mode = MS_ESP_OFF; sine(440, -12, .1); run(&p); line("pitch mode off: largest CV, V", top(R.cv, 0, R.n), 0, 0);
    /* parameters the machine does not have */
    p = d; p.lag = 4; sine(110, -12, .8); run(&p); info("MS-20 mode, lag x 4: ripple at 110 Hz, cents pp (109 at x 1)", cents(top(R.c, R.n - 4410, R.n), bot(R.c, R.n - 4410, R.n)));
    p = d; p.env_rel = .1f; sine(300, -12, .6); for (int i = 13230; i < R.n; i++) R.in[i] = 0; run(&p); { int a = 13400, b; for (b = a; b < R.n - 1 && R.env[b] >= R.env[a] / 2.718281828; b++) {} tol("env_rel 0.1 s: release to 1/e, ms", (b - a) / 44.1, 100, 2); }
    static const double at[] = { .001, .01 }; double tt[2]; for (int j = 0; j < 2; j++) { p = d; p.env_atk = (float)at[j]; p.env_rel = 10; sine(1000, -12, 1); run(&p); int b = 0; double m = .5 * R.env[R.n - 1]; while (R.env[b] < m) b++; tt[j] = b / 44.1; } info("env_atk 0.001 s: half way after, ms", tt[0]); info("env_atk 0.01 s: half way after, ms", tt[1]);
    p = d; p.trig_inv = 1; ms_esp_init(&T); ms_esp_set(&T, &p); ms_esp_out o; ms_esp_tick(&T, 0, &o); line("trig_inv = 1: TRIG OUT at rest, V", o.trig, 0, 0); for (int i = 0; i < 4410; i++) ms_esp_tick(&T, (float)(.5 * sin(PI2 * 300 * i / MS_FS)), &o); tol("trig_inv = 1: TRIG OUT with sound, V", o.trig, 4.97, 1e-5);
    p = d; p.threshold = 1; p.level = .9f; sine(300, 0, .3); run(&p); int c = 0; for (int i = 0; i < R.n; i++) c += R.on[i]; line("THRESHOLD 1 never fires: samples on", c, 0, 0);
    /* knob turned by an encoder: 0.4 to 0.6 in steps of 0.01 every 20 ms, 1 kHz sine: what appears between the harmonics */
    static double v[32768]; for (int q = 0; q < 2; q++) { p = d; p.level = .4f; ms_esp_init(&T); ms_esp_set(&T, &p); for (int i = 0; i < 16384; i++) { if (i % 896 == 0) { p.level = (float)fmin(.6, .4 + .01 * (i / 896)); ms_esp_set(&T, &p); if (q) { T.level = p.level; ms_esp_level(&T); } } ms_esp_tick(&T, (float)(.03 * sin(PI2 * 1000 * i / MS_FS)), &o); v[2 * i] = o.amp[0]; v[2 * i + 1] = o.amp[1]; }
        double w[32768]; memcpy(w, v, sizeof w); static double re[32768], im[32768]; for (int i = 0; i < 32768; i++) { re[i] = w[i] * (.42 - .5 * cos(PI2 * i / 32767) + .08 * cos(2 * PI2 * i / 32767)); im[i] = 0; } fft(re, im, 32768); double a = 0, b = 0; for (int k = 0; k < 7400; k++) { double m = re[k] * re[k] + im[k] * im[k], f = k * MS_FS2 / 32768; if (f > 1500) b += m; else a += m; } if (q) info("the same with steps not glided, dB", 10 * log10(b / a)); else line("SIGNAL LEVEL turned under a 1 kHz sine: zipper noise, dB", 10 * log10(b / a), -200, -65); }
}

/* ---------------------------------------------------------------- robustness, cost */
static int subnormal(const void *v, size_t n) { const uint32_t *u = v; int c = 0; for (size_t i = 0; i < n / 4; i++) c += (u[i] & 0x7f800000u) == 0 && (u[i] & 0x007fffffu) != 0; return c; }
static void robust(void) {
    ms_rng_t r = { 11 }; ms_esp_p d = ms_esp_default(), p = d; ms_esp_init(&T); double worst = 0; int bad = 0;
#define U() (0.5f + 0.5f * ms_white(&r))
#define E() (ms_rand(&r) % 6 == 0 ? (float)(ms_rand(&r) & 1) : U())
    for (int b = 0; b < 20 * 44100 / 128; b++) {
        p.active = (int)(ms_rand(&r) % 4); p.ms10 = (int)(ms_rand(&r) & 1); p.pitch_mode = (int)(ms_rand(&r) & 3); p.trig_inv = (int)(ms_rand(&r) & 1); p.level = E(); p.lo_cut = E(); p.hi_cut = E(); p.cv_adjust = E(); p.threshold = E();
        if (b & 1) p.active = 3;
        p.cv_load = 5e4f + 8e5f * U(); p.lag = .05f + 20 * U() * U(); p.env_atk = 1e-4f + U() * U(); p.env_rel = 5e-4f + 2 * U() * U(); p.tol_rc_lo = p.tol_rc_hi = .85f + .3f * U(); p.tol_pot_lo = p.tol_pot_hi = .8f + .4f * U(); p.tol_avg = p.tol_c17 = .9f + .2f * U(); p.tol_pulse = .97f + .06f * U(); p.tol_c1 = .8f + .4f * U(); p.tol_thr = .95f + .1f * U();
        if (ms_rand(&r) % 9) ms_esp_set(&T, &p);
        int kind = (int)(ms_rand(&r) % 5); float a = E(), f = 20 + 15000 * U() * U();
        for (int i = 0; i < 128; i++) { ms_esp_out o; ms_esp_tick(&T, kind == 0 ? 0 : kind == 1 ? a * ms_white(&r) : kind == 2 ? (i & 8 ? a : -a) : kind == 3 ? a : a * (float)sin(PI2 * f * i / MS_FS), &o);
            float q[] = { o.amp[0], o.amp[1], o.filter, o.cv, o.env, o.trig, o.pin3[0] * 10, o.pin3[1] * 10 }; for (int k = 0; k < 8; k++) { bad += ms_bad(q[k]); worst = fmax(worst, fabs(q[k])); }
            bad += o.cv < 0 || o.env < 0 || o.env > 6.7501f || fabsf(o.amp[0]) > 1.4758f || fabsf(o.pin3[0]) > .1337f; }
    }
    line("20 s of random parameters every block: NaN or out of range", bad, 0, 0); line("the largest output, V", worst, 0, 13.5);
    ms_esp_init(&T); ms_esp_set(&T, &d); ms_esp_out o; static const float x[] = { 1e30f, -1e30f, INFINITY, NAN, 32768, -7 }; bad = 0; for (int i = 0; i < 6000; i++) { ms_esp_tick(&T, x[(i / 7) % 6], &o); bad += ms_bad(o.amp[0]) || ms_bad(o.cv) || ms_bad(o.env) || ms_bad(o.filter); }
    line("input of 1e30, infinity and NaN: bad outputs", bad, 0, 0); for (int i = 0; i < 44100; i++) ms_esp_tick(&T, 0, &o); line("1 s later: all outputs, V (C16 empties slowly: 1.7 mV in the reference)", fabs(o.amp[0]) + fabs(o.cv) + fabs(o.env) + fabs(o.filter), 0, 2e-3); for (int i = 0; i < 9 * 44100; i++) ms_esp_tick(&T, 0, &o); line("10 s later: all outputs, V", fabs(o.amp[0]) + fabs(o.cv) + fabs(o.env) + fabs(o.filter), 0, 1e-5);
    sine(1000, -40, .4); run_on(&T, &R); tol("and the gain is right again: dB from 0.2138 V", db(amp1(R.a0, R.a1, 1 / MS_ESP_AMPOUT, 1000) / .2138), 0, .1);
    int sub = 0; for (int m = 1; m < 4; m++) { p = d; p.pitch_mode = m; p.ms10 = 1; ms_esp_init(&T); ms_esp_set(&T, &p); for (int i = 0; i < 4410; i++) ms_esp_tick(&T, (float)sin(PI2 * 300 * i / MS_FS), &o); for (int i = 0; i < 441000; i++) { ms_esp_tick(&T, 0, &o); if (i % 997 == 0) sub += subnormal(&T.up, sizeof T.up) + subnormal(&T.K, 7 * 4) + subnormal(&T.lk, 10 * 4) + subnormal(&T.aG, 6 * 4) + subnormal(&T.c1, 4) + subnormal(T.ybuf, sizeof T.ybuf); } }
    line("10 s of silence after a loud sound: subnormal numbers in the state", sub, 0, 0);
}
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e9 + t.tv_nsec; }
static double cost(const ms_esp_p *p, int moving, double level) {
    static float in[4096]; ms_rng_t r = { 9 }; for (int i = 0; i < 4096; i++) in[i] = (float)(level * (sin(PI2 * 220 * i / MS_FS) + .1 * ms_white(&r))); ms_esp_p q = *p; ms_esp_init(&T); ms_esp_set(&T, &q); volatile float sink = 0; double best = 1e30;
    for (int k = 0; k < 7; k++) { double t = now(); float a = 0; for (int i = 0; i < 88064; i++) { if (moving && (i & 127) == 0) { q.level = .3f + .4f * ((i >> 7) & 1); q.lo_cut = q.level; ms_esp_set(&T, &q); } ms_esp_out o; ms_esp_tick(&T, in[i & 4095], &o); a += o.amp[0] + o.amp[1] + o.filter + o.cv + o.env + o.trig + o.pin3[0] + o.pin3[1]; } sink += a; t = (now() - t) / 88064; if (t < best) best = t; }
    return best;
}
static void timing(void) {
    ms_esp_p d = ms_esp_default(), p = d;
    line("cost, MS-20 mode, ns per 44.1 kHz sample", cost(&p, 0, .25), 0, 400); info("the same in silence", cost(&p, 0, 0)); info("the same, level 1, both op-amps clipping", (p.level = 1, cost(&p, 0, 1))); p = d; info("the same, two knobs always moving", cost(&p, 1, .25));
    p.active = 1; info("CV not patched", cost(&p, 0, .25)); p = d; p.pitch_mode = MS_ESP_TRACK; info("Track", cost(&p, 0, .25)); p = d; p.active = 0; p.ms10 = 1; info("MS-10 input only", cost(&p, 0, .25)); p.active = 3; info("MS-10 input and the whole board", cost(&p, 0, .25));
    line("size of the state, bytes", sizeof(ms_esp_t), 0, 32768);
}

/* ---------------------------------------------------------------- files for esp_compare.py : float32, 7 columns */
static void dump(const char *dir) {
    static const struct { const char *n; int s; double level, lo, hi, dbfs; int ms10; } S[] = { { "sweep", SWEEP, .5, 0, 1, -12, 0 }, { "sweep2", SWEEP, .5, .3, .6, -12, 0 }, { "saw", SAW, .5, 0, 1, -12, 0 }, { "saw2", SAW, .5, .6, 1, -12, 0 }, { "voice", VOICE, .5, 0, 1, -12, 0 }, { "voice2", VOICE, .5, 0, .25, -12, 0 },
        { "pluck", PLUCK, .5, 0, .3, -12, 0 }, { "drum", DRUM, .5, 0, 1, -12, 0 }, { "voicehot", VOICE, .75, .25, .5, 0, 0 }, { "sawfuzz", SAW, 1, 0, 1, 0, 0 }, { "saw10", SAW, .97, 0, 1, 0, 1 } };
    char f[1024]; snprintf(f, sizeof f, "%s/index.txt", dir); FILE *x = fopen(f, "w"); if (!x) { printf("cannot write to %s\n", dir); return; }
    for (int i = 0; i < N_(S); i++) { ms_esp_p p = ms_esp_default(); p.level = (float)S[i].level; p.lo_cut = (float)S[i].lo; p.hi_cut = (float)S[i].hi; p.ms10 = S[i].ms10; sound(S[i].s, S[i].dbfs); run(&p);
        fprintf(x, "%s %g %g %g %d\n", S[i].n, S[i].level, S[i].lo, S[i].hi, S[i].ms10); snprintf(f, sizeof f, "%s/%s.f32", dir, S[i].n); FILE *o = fopen(f, "wb"); if (!o) continue;
        for (int k = 0; k < R.n; k++) { float v[] = { R.in[k], (S[i].ms10 ? R.p0 : R.a0)[k], (S[i].ms10 ? R.p1 : R.a1)[k], R.y[k], R.c[k], R.env[k], R.on[k] }; fwrite(v, 4, 7, o); } fclose(o); }
    fclose(x);
}
int main(int argc, char **argv) {
#if defined(__SSE__)
    _mm_setcsr(_mm_getcsr() & ~0x8040u);                  /* no help from the processor against subnormals */
#endif
    acceptance(); extras(); robust(); timing(); if (argc > 1) dump(argv[1]);
    printf("%s: %d of %d\n", fails ? "FAILED" : "all passed", lines - fails, lines); return fails != 0;
}
