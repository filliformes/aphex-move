/* join_check.c - how ms_engine.h joins the sections: volts, octaves, triggers and loads that no section can check alone. Author: Filliformes, MIT */
#include <stdio.h>
#include "../src/dsp/ms20/ms_engine.h"
static int fails, lines;
static void line(const char *n, double got, double lo, double hi) { int ok = got >= lo && got <= hi; lines++; fails += !ok; printf("%s %-76s %12.6g   [%g .. %g]\n", ok ? "ok  " : "FAIL", n, got, lo, hi); }
static ms_engine_t e; static ms_patch_t p; static float o[128];
static void fresh(void) {
    memset(&p, 0, sizeof p); p.volume = .7f; p.mix1 = .7f; p.v1_wave = 1; p.v1_scale = 2; p.v2_scale = 1; p.v1_pw = p.v2_pw = p.mg_pw = p.mg_shape = .5f; p.lpf_cut = .6f; p.hpf_cut = 0; p.jack[MS_J_HPF] = p.jack[MS_J_LPF] = 1;
    p.e2_atk = .001f; p.e2_dcy = .1f; p.e2_sus = .5f; p.e2_rel = .02f; p.e1_atk = .001f; p.e1_rel = .02f; p.esp_gain = 1; p.esp_hi = 1; p.esp_cv = .5f; p.esp_mode = 3; p.esp_atk = .001f; p.esp_rel = .022f; p.esp_thr = .1f; p.esp_slew = .1f; p.unit = 1;
}
static void start(void) { ms_engine_init(&e, &p); for (int i = 0; i < 40; i++) ms_engine_render(&e, &p, 0, 0, 0, 0, o, 128); }
static double hz_of(double v) { return p.rev ? ms_ota_hz((float)v) : ms_k35_hz(MS_K35_KIND_LP, (float)v); }
/* cutoff of the low-pass in Hz, as the filter in use gets it, settled */
static double cutoff(double n24, double total) { return hz_of(e.cut_l + e.eg_l * n24 + e.mg_l * total + (e.kt > 1e-4f ? e.kt * (ms_log2(e.pitch.cv_out) - MS_KT_LOG) : 0)); }
static int attacks(int jack, int eg1, int held) {           /* MG pulse at 2.76 Hz in a trigger jack for 4 s */
    fresh(); p.mg_rate = log2f(2.76f / .05f) / log2f(800.f); p.jack[jack] = 5; start(); if (held) ms_engine_note_on(&e, 57, 100);
    int n = 0; double was = eg1 ? e.ctl.F : e.ctl.E;
    for (int i = 0; i < 4 * 44100; i++) { ms_engine_tick(&e, 0, 0, 0); double x = eg1 ? e.ctl.F : e.ctl.E; if (eg1 ? was > 5 && x <= 5 : was < 2.5 && x >= 2.5) n++; was = x; }
    return n;
}
int main(void) {
    char q[128];
    for (int rev = 0; rev < 2; rev++) {
        fresh(); p.rev = rev; p.lpf_eg = p.lpf_mg = .5f; p.lpf_cut = .5f; start();
        sprintf(q, "REV.%d LPF Cut 0.5: cutoff, Hz", rev + 1); line(q, cutoff(0, 0), 594, 606);
        sprintf(q, "REV.%d EG2 on the low-pass, octaves per volt of node 24 at full amount", rev + 1); line(q, log2(cutoff(1 * .98, 0) / cutoff(-1 * .98, 0)) / 2 / .5, rev ? 2.15 : 1.80, rev ? 2.30 : 1.87);
        sprintf(q, "REV.%d MG, octaves per volt at T.EXT", rev + 1); line(q, log2(cutoff(0, 1) / cutoff(0, -1)) / 2 / .5, rev ? 2.19 : 1.83, rev ? 2.34 : 1.92);
        p.key_track = 1; p.lpf_cut = .45f; start(); ms_engine_note_on(&e, 60, 100); ms_engine_render(&e, &p, 0, 0, 0, 0, o, 128); double a = cutoff(0, 0); ms_engine_note_off(&e, 60); ms_engine_note_on(&e, 72, 100); ms_engine_render(&e, &p, 0, 0, 0, 0, o, 128);
        sprintf(q, "REV.%d Key Track 1: octaves for an octave", rev + 1); line(q, log2(cutoff(0, 0) / a), rev ? .94 : .97, 1.01);          /* REV.2: 20 Hz of leak in R37 at the bottom, base current at the top */
    }
    line("MG pulse to EG 1+2 for 4 s, key up: attacks", attacks(MS_J_TRIG12, 0, 0), 10, 12);
    line("the same with a key held", attacks(MS_J_TRIG12, 0, 1), 10, 13);
    line("MG pulse to EG 1, key up", attacks(MS_J_TRIG1, 1, 0), 10, 12);
    line("the same with a key held", attacks(MS_J_TRIG1, 1, 1), 10, 13);
    for (int k = 0; k < 3; k++) {
        fresh(); p.keys = k; start(); ms_engine_note_on(&e, 57, 100); int n2 = 0, n1 = 0, i = 0; for (; i < 4000 && !(n1 && n2); i++) { ms_engine_tick(&e, 0, 0, 0); if (!n2 && e.ctl.E > 0) n2 = i; if (!n1 && e.ctl.F < 9.999) n1 = i; }
        sprintf(q, "Keys %d: EG1 opens after, ms", k); line(q, n1 / 44.1, k == 2 ? 8.2 : 0, k == 2 ? 8.6 : .1); sprintf(q, "Keys %d: EG2 rises after, ms", k); line(q, n2 / 44.1, k == 2 ? 15.2 : 0, k == 2 ? 15.8 : .1);
    }
    for (int m = 1; m <= 3; m += 2) for (int s = 0; s < 3; s++) {      /* 440 Hz into the line-in, CV in the keyboard's place: pitch of VCO 1 against 440 Hz x its scale */
        static const int S1[3] = { 2, 3, 1 }, S2[3] = { 1, 3, 0 }; static const double want[2][3] = { { 0, 0, 0 }, { 0, -17.7, 7.1 } };
        fresh(); p.esp_mode = m; p.jack[MS_J_KBD] = 1; p.v1_scale = S1[s]; p.v2_scale = S2[s]; ms_engine_init(&e, &p); static float in[128]; double ph = 0, c = 0; int n = 0; ms_engine_note_on(&e, 60, 100);
        for (int b = 0; b < 1000; b++) { for (int i = 0; i < 128; i++) { in[i] = .5f * (float)sin(ph); ph += 2 * M_PI * 440 / 44100; if (ph > 2 * M_PI) ph -= 2 * M_PI; } ms_engine_render(&e, &p, in, 0, 0, 0, o, 128); if (b > 500) { c += e.pitch.d1[1]; n++; } }
        double hz = c / n * 88200 / pow(2, S1[s] - 2); sprintf(q, "ESP CV, %s, scales %d %d: cents from unison", m == 3 ? "MS-20" : "Track", S1[s], S2[s]); line(q, 1200 * log2(hz / 440), want[m == 3][s] - 6, want[m == 3][s] + 6);
    }
    fresh(); p.rev = 0; p.vco_eg = 1; start(); ms_engine_note_on(&e, 57, 100); double at = e.co.eg_pitch; for (int i = 0; i < 100; i++) ms_engine_render(&e, &p, 0, 0, 0, 0, o, 128);
    line("EG1 on the pitch: volts at rest", at, -5.01, -4.99); line("EG1 on the pitch: volts while held", e.co.eg_pitch, -.01, .01);
    for (int k = 0; k < 2; k++) {                           /* 55 Hz saw, Volume 1: what the volume pot takes from the fundamental */
        static double lv[2]; fresh(); p.volume = 1; p.bass = k; p.lpf_cut = 1; p.e2_sus = 1; start(); ms_engine_note_on(&e, 33, 127); for (int i = 0; i < 300; i++) ms_engine_render(&e, &p, 0, 0, 0, 0, o, 128);
        double re = 0, im = 0; int n = 0; for (int b = 0; b < 1034; b++) { ms_engine_render(&e, &p, 0, 0, 0, 0, o, 128); for (int i = 0; i < 128 && n < 132300; i++, n++) { re += o[i] * cos(2 * M_PI * 55 * n / 44100); im += o[i] * sin(2 * M_PI * 55 * n / 44100); } }
        lv[k] = 10 * log10(re * re + im * im); if (k) line("Bass MS-20 against Full, Volume 1, at 55 Hz, dB", lv[1] - lv[0], -2.3, -1.7);
    }
    printf("%d lines, %s\n", lines, fails ? "FAILED" : "all passed"); return fails != 0;
}
