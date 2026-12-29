/* common_check.c - proves the base of ms_common.h. Author: Filliformes, MIT */
#include <stdio.h>
#include "../src/dsp/ms20/ms_common.h"
static int fails;
static void line(const char *n, double got, double lo, double hi) { int ok = got >= lo && got <= hi; fails += !ok; printf("%s %-46s %12.6g   [%g .. %g]\n", ok ? "ok  " : "FAIL", n, got, lo, hi); }
static double amp(double f, int up) {          /* gain of the decimator (or interpolator image) at f, in dB */
    ms_hb_t h; memset(&h, 0, sizeof h); double re = 0, im = 0, w = 2 * M_PI * f / 88200.0; int N = 44100;
    if (!up) { double g = f < 22050 ? f : 44100 - f; double wo = 2 * M_PI * g / 44100.0;
        for (int n = -8000; n < N; n++) { float a = (float)sin(w * (2 * n)), b = (float)sin(w * (2 * n + 1)), y = ms_hb_down(&h, a, b); if (n >= 0) { re += y * cos(wo * n); im += y * sin(wo * n); } }
        return 20 * log10(2 * sqrt(re * re + im * im) / N + 1e-12); }
    double wi = 2 * M_PI * f / 44100.0, wm = 2 * M_PI * (44100 - f) / 88200.0;
    for (int n = -8000; n < N; n++) { float a, b; ms_hb_up(&h, (float)sin(wi * n), &a, &b); if (n >= 0) { re += a * cos(wm * 2 * n) + b * cos(wm * (2 * n + 1)); im += a * sin(wm * 2 * n) + b * sin(wm * (2 * n + 1)); } }
    return 20 * log10(sqrt(re * re + im * im) / N + 1e-12);
}
int main(void) {
    double e = 0, l = 0, t = 0; for (double x = -40; x < 40; x += 0.00137) { double r = fabs(ms_exp((float)x) / exp((double)(float)x) - 1); if (r > e) e = r; }
    for (double x = 1e-6; x < 1e6; x *= 1.0007) { double r = fabs(ms_log2((float)x) - log2((double)(float)x)); if (r > l) l = r; }
    for (double x = -12; x < 12; x += 0.0011) { double r = fabs(ms_tanh((float)x) - tanh((double)(float)x)); if (r > t) t = r; }
    line("exp, worst relative error", e, 0, 6e-6); line("log2, worst error", l, 0, 6e-5); line("tanh, worst error", t, 0, 2e-6);
    line("decimator at 1 kHz, dB", amp(1000, 0), -0.01, 0.01); line("decimator at 19 kHz, dB", amp(19000, 0), -0.02, 0.02);
    line("decimator at 25 kHz (lands on 19.1), dB", amp(25000, 0), -200, -75); line("decimator at 43 kHz (lands on 1.1), dB", amp(43000, 0), -200, -75);
    line("interpolator image of 15 kHz, dB", amp(15000, 1), -200, -75);
    line("rail(20 V)", ms_rail(20, 12, 13.5f), 12, 13.5); line("rail(-5 V)", ms_rail(-5, 12, 13.5f), -5, -5);
    line("pot A at half", ms_pot_a(.5f), .16, .17); line("pot A inverse", ms_pot_a_inv(ms_pot_a(.83f)), .8299, .8301);
    line("pot C at half", ms_pot_c(.5f), .83, .84); line("bad(nan)", ms_bad(NAN) && ms_bad(INFINITY) && !ms_bad(1e30f), 1, 1);
    ms_rng_t r = { 7 }; double s = 0; for (int i = 0; i < 1000000; i++) { double g = ms_gauss(&r); s += g * g; } line("gauss rms", sqrt(s / 1e6), .99, 1.01);
    printf("%s\n", fails ? "FAILED" : "all passed"); return fails != 0;
}
