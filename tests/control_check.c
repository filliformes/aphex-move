/* control_check.c - acceptance numbers of docs/circuits/control.md for ms_control.h. Author: Filliformes, MIT
 *   control_check            every line, exit code 1 on a failure
 *   control_check out.csv    also writes the signals that tools/circuits/control_compare.py puts beside the simulation
 * The denormal line only proves something without -ffast-math at the link (it would flush them): build once that way too. */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "../src/dsp/ms20/ms_control.h"

static int fails, total;
static void line(const char *n, double got, double lo, double hi) { int ok = got >= lo && got <= hi; fails += !ok; total++; printf("%s %-62s %12.6g   [%g .. %g]\n", ok ? "ok  " : "FAIL", n, got, lo, hi); }
static void near_(const char *n, double got, double want, double tol) { line(n, got, want - tol, want + tol); }
static void rel_(const char *n, double got, double want, double pc) { line(n, got, want * (1 - pc / 100), want * (1 + pc / 100)); }

typedef struct { ms_control_p p; ms_control_t t; ms_control_in in; ms_control_out o; long n; } rig;
static void rig_new(rig *r) { memset(r, 0, sizeof *r); ms_control_default(&r->p); ms_control_init(&r->t); r->in.sh_clock = MS_CTL_SH_OPEN; }
static void rig_set(rig *r) { ms_control_set(&r->t, &r->p); }
static void step(rig *r) { ms_control_tick(&r->t, &r->in, &r->o); r->in.new_key = 0; r->n++; }
static void run(rig *r, double sec) { for (long k = lround(sec * 44100); k > 0; k--) step(r); }
static void key(rig *r, int on) { r->in.key = on; r->in.new_key = on; }
#define MS(n) ((n) / 44.1)
/* seconds until cond, at most lim; the time of the last sample before the crossing plus the share of the step */
#define UNTIL(r, sig, lev, up, lim) ({ double a_ = (sig), b_ = a_, s_ = -1; for (long k_ = 0; k_ < (long)((lim) * 44100); k_++) { step(r); b_ = (sig); \
    if ((up) ? b_ >= (lev) : b_ <= (lev)) { s_ = (k_ + (b_ != a_ ? ((lev) - a_) / (b_ - a_) : 1.0)) / 44100.0; break; } a_ = b_; } s_; })

static void acceptance(void) {
    rig r; double a, b, c;
    /* 1-3: the machine's dead times */
    rig_new(&r); r.p.key_delay = 1; rig_set(&r); run(&r, 0.1); key(&r, 1); int n = 0; while (!r.o.trig && n < 9999) { step(&r); n++; }
    near_("1  key delay on: key to trig, on (ms)", MS(n), 8.40, 0.05);
    int m = 0; while (r.t.E == 0 && m < 9999) { step(&r); m++; }
    near_("3  key delay on: trig to the first rise of E (ms)", MS(m), 7.08, 0.05);
    run(&r, 0.2); r.in.key = 0; n = 0; while (r.o.trig && n < 9999) { step(&r); n++; }
    near_("1  key delay on: key to trig, off (ms)", MS(n), 8.40, 0.05);
    for (int single = 0; single < 2; single++) {
        rig_new(&r); r.p.key_delay = 1; r.p.single_trigger = single; r.p.e2_sustain = .3f; rig_set(&r); key(&r, 1); run(&r, .3); r.in.key = 0; a = r.t.E; int trigs = 0, last = 1; b = 0;
        for (int i = 0; i < 4410; i++) { if (i == 220) key(&r, 1); step(&r); trigs += r.o.trig && !last; last = r.o.trig; if (r.t.E > b) b = r.t.E; }
        if (single) line("2  key delay on: a 5 ms gap, new triggers", trigs + (b > a + .01), 0, 0);
        else near_("2b same, single trigger off: `new_key` starts again, peak (V)", b, 5.42, .03);
    }
    /* 4 */
    rig_new(&r); rig_set(&r); run(&r, .05); key(&r, 1); int e = 0, f = 0; for (int i = 1; i < 50; i++) { step(&r); if (!e && r.t.E > 0) e = i; if (!f && r.t.F < 10) f = i; }
    line("4  key delay off: sample where E rises", e, 1, 1); line("4  key delay off: sample where F moves", f, 1, 1);
    /* 5, 6 */
    rig_new(&r); r.p.e2_sustain = .5f; rig_set(&r); run(&r, .05); near_("14 filter copy, Sustain 5: rest (V)", r.o.n24, -2.446, .02); key(&r, 1);
    a = 1e3 * UNTIL(&r, r.t.E, .55, 1, 1); near_("5  all zero: E passes 0.55 V (ms)", a, .57, .1);
    double top = 0, pk = 0; n = lround(a * 44.1); int at = 0; double v[60]; int dec = -1;
    for (int i = 1; i < 2000; i++) { step(&r); if (r.t.E > pk) { pk = r.t.E; at = n + i; } if (r.o.n24 > top) top = r.o.n24; if (dec < 0 && r.t.stage == MS_CTL_DEC) dec = 0; else if (dec >= 0 && dec < 59) v[++dec] = r.o.n24; }
    near_("6  all zero: rise to the peak (ms)", MS(at), 6.0, .3); near_("6  all zero: peak (V)", pk, 5.41, .03); near_("14 filter copy, Sustain 5: top (V)", top, 2.96, .02);
    near_("15 filter copy, Decay 0, 0.3 ms after the peak (V)", v[13], 1.05, .1);
    run(&r, 1); near_("9  Sustain 5, settled (V)", r.t.E, 2.446, .01); near_("14 filter copy, Sustain 5: settled (V)", r.o.n24, 0, .02);
    near_("10 Release 0: after Hold 0, 2.45 V to 0.55 V (ms)", (r.in.key = 0, UNTIL(&r, (double)-r.t.gate, 0, 1, 1), 1e3 * UNTIL(&r, r.t.E, .55, 0, 1)), 2.5, .3);
    rig_new(&r); r.p.ms10 = 1; r.p.e2_sustain = .5f; rig_set(&r); key(&r, 1); run(&r, 1); r.in.key = 0;
    near_("10 same, MS-10 (ms)", (UNTIL(&r, (double)-r.t.gate, 0, 1, 1), 1e3 * UNTIL(&r, r.t.E, .55, 0, 1)), 7.3, .3);
    rig_new(&r); rig_set(&r); key(&r, 1); run(&r, 1); near_("9  Sustain 10, settled (V)", r.t.E, 4.928, .01);
    /* 7 */
    rig_new(&r); r.p.e2_attack = 200e3f; rig_set(&r); key(&r, 1); a = UNTIL(&r, r.t.E, 1.0, 1, 3); b = a + UNTIL(&r, r.t.E, 2.7, 1, 3); c = b + UNTIL(&r, (double)(r.t.stage == MS_CTL_DEC), 1, 1, 3);
    rel_("7  Attack 200k: 1.0 V after (s)", a, .196, 1); rel_("7  Attack 200k: 2.7 V after (s)", b, .540, 1); rel_("7  Attack 200k: peak after (s)", c, 1.278, 1); near_("7  Attack 200k: peak (V)", r.t.E, 5.27, .02);
    /* 8, 11 */
    rig_new(&r); r.p.e2_decay = 100e3f; r.p.e2_sustain = .5f; rig_set(&r); key(&r, 1); UNTIL(&r, (double)(r.t.stage == MS_CTL_DEC), 1, 1, 3); a = r.t.E; b = r.t.S;
    rel_("8  Decay 100k, Sustain 5: 1/e of peak - S after (s)", UNTIL(&r, r.t.E, b + (a - b) / M_E, 0, 3), .710, 1);
    rig_new(&r); r.p.e2_release = 50e3f; rig_set(&r); key(&r, 1); run(&r, .5); r.in.key = 0; UNTIL(&r, r.t.E, 2.70, 0, 3); rel_("11 Release 50k, 2.70 V to 0.55 V (s)", UNTIL(&r, r.t.E, .55, 0, 3), .545, 1);
    /* 12, 13 */
    for (int kd = 0; kd < 2; kd++) {
        rig_new(&r); r.p.key_delay = kd; r.p.e2_hold = 50e3f; rig_set(&r); key(&r, 1); run(&r, .1); r.in.key = 0; if (kd) while (r.o.trig) step(&r);
        rel_(kd ? "12 Hold 50k: trig off to release (s), key delay on" : "12 Hold 50k: trig off to release (s)", UNTIL(&r, (double)-r.t.gate, 0, 1, 2), .38, 4);
    }
    rig_new(&r); r.p.e2_hold = ms_ctl_ohm_hold(1); r.p.e2_attack = 50e3f; r.p.e2_decay = 20e3f; r.p.e2_sustain = .5f; rig_set(&r); key(&r, 1); pk = 0; double held = 0; n = 0;
    for (int i = 0; i < 3 * 44100; i++) { if (i == 2205) r.in.key = 0; step(&r); if (r.t.E > pk) pk = r.t.E; if (r.t.gate) { n = i; held = r.t.E; } }
    rel_("13 50 ms tap, Hold 1 s: release at (s)", n / 44100., 1.05, 1); near_("13 same: peak reached (V)", pk, 5.27, .03); near_("13 same: decayed to Sustain (V)", held, 2.446, .05);
    /* 16 - 19 */
    rig_new(&r); rig_set(&r); run(&r, .5); near_("16 EG1 pitch output, rest (V)", r.o.eg_pitch, -5, .005); key(&r, 1); run(&r, .5); near_("16 EG1 pitch output, open (V)", r.o.eg_pitch, 0, .005);
    rig_new(&r); r.p.e1_delay = 20e3f; rig_set(&r); run(&r, .1); key(&r, 1); rel_("17 EG1 delay 20k, first key (ms)", 1e3 * UNTIL(&r, (double)r.t.gate1, 1, 1, 1), 107, 3);
    rig_new(&r); r.p.e1_attack = r.p.e1_release = 100e3f; rig_set(&r); key(&r, 1); rel_("18 EG1 attack 100k, F 10 to 1 V (s)", UNTIL(&r, -r.t.F, -1, 1, 3), .762, 1);
    run(&r, 6); r.in.key = 0; a = r.t.F; rel_("18 EG1 release 100k, F 0 to 5 V (s)", UNTIL(&r, r.t.F, 5, 1, 3), .241, 1); line("18 same: F when open (V)", a, 0, 1e-3);
    rig_new(&r); r.p.e1_release = 2e6f; rig_set(&r); key(&r, 1); run(&r, .1); r.in.key = 0; run(&r, 60); near_("19 EG1 longest release after 60 s (mV from -5 V)", 1e3 * (r.o.eg_pitch + 5), 0, 1);
    /* 20 - 24: the MG, timed at the turning points through the levels */
    struct { double x, p; int ms10; } mc[] = { { .5, .5, 0 }, { 0, .5, 0 }, { 1, 0, 0 }, { 0, .5, 1 }, { .5, .5, 1 }, { 1, .5, 1 } };
    double F[6], R[6], hi = -9, lo = 9, pmax = 0, pmin = 9; int wrong = 0;
    for (int i = 0; i < 6; i++) {
        rig_new(&r); r.p.mg_freq = mc[i].x; r.p.mg_shape = mc[i].p; r.p.ms10 = mc[i].ms10; rig_set(&r); double t0 = 0, tf = 0, tr = 0, lt = 0; int c0 = 0, h0 = 0;
        while (c0 < 21 && r.n < 44100 * 40) { step(&r); double T = r.o.tri; if (T > hi) hi = T; if (T < lo) lo = T; if (r.o.pulse > pmax) pmax = r.o.pulse; if (r.o.pulse < pmin) pmin = r.o.pulse;
            if (r.t.hi != h0) { double back = r.t.hi ? (2.7 - T) / r.t.df : (T + 2.7) / r.t.dr, now = r.n - back; if (c0++) { if (h0) tf += now - lt; else tr += now - lt; if (c0 == 3 && mc[i].x == 0 && !mc[i].ms10) break; } else t0 = now; lt = now; h0 = r.t.hi; }
            else if (r.n > 50 && (T < lt) == 0 && fabs(r.o.pulse - (h0 ? 4.96 : 0)) > 1e-4) wrong++; }
        (void)t0; int cyc = c0 / 2 > 0 ? c0 / 2 : 1; F[i] = tf / cyc / 44100; R[i] = tr / cyc / 44100;
    }
    rel_("20 MG x 0.5, shape 0.5 (Hz)", 1 / (F[0] + R[0]), 10.07, .5); rel_("20 same: falling share", F[0] / (F[0] + R[0]), .499, .5);
    rel_("21 MG x 0: falls (s)", F[1], 4.39, 1); rel_("21 MG x 0: rises (s)", R[1], 6.69, 1); rel_("22 MG x 1, shape 0 (Hz)", 1 / (F[2] + R[2]), 20.07, 1); rel_("22 same: fast edge (ms)", 1e3 * F[2], .51, 1);
    near_("23 triangle, top (V)", hi, 2.7, .01); near_("23 triangle, bottom (V)", lo, -2.7, .01); near_("23 pulse, high (V)", pmax, 4.96, .01); near_("23 pulse, low (V)", pmin, 0, .01); line("23 samples where the pulse is not high = falling", wrong, 0, 0);
    rel_("24 MS-10 MG at 0 (Hz)", 1 / (F[3] + R[3]), .441, 1); rel_("24 MS-10 MG at 0.5 (Hz)", 1 / (F[4] + R[4]), 10.89, 1); rel_("24 MS-10 MG at 1 (Hz)", 1 / (F[5] + R[5]), 22.5, 1);
    /* 25, 26 */
    rig_new(&r); rig_set(&r); run(&r, .01); r.in.sh_in = 5; near_("25 S&H, clock high: 63 % after (us)", 1e6 * UNTIL(&r, (double)r.o.sh, 5 * .632, 1, 1), 69, 22.7);
    run(&r, .01); r.in.sh_clock = 0; r.in.sh_in = -5; a = r.o.sh; run(&r, 10); line("25 S&H, clock low 10 s: movement (V)", fabs(r.o.sh - a), 0, 1e-6);
    r.in.sh_clock = 1.30f; run(&r, .01); a = fabs(r.o.sh - a); r.in.sh_clock = 1.40f; run(&r, .01); line("25 S&H threshold between 1.30 and 1.40 V", a < 1e-6 && fabs(r.o.sh + 5) < .01, 1, 1);
    rel_("26 filter, octaves per volt of node 24", ms_ctl_vcf_octaves(1, 1, 0, 0, 0), 1.86, 1); rel_("26 same, MS-10", ms_ctl_vcf_octaves(1, 1, 0, 0, 1), 2.16, 1);
}

static void behaviour(void) {
    rig r; double a, b;
    /* legato, both states of single_trigger, both of key_delay */
    for (int kd = 0; kd < 2; kd++) for (int s = 0; s < 2; s++) {
        rig_new(&r); r.p.key_delay = kd; r.p.single_trigger = s; r.p.e2_sustain = .3f; r.p.e1_delay = 20e3f; r.p.e1_release = 0; rig_set(&r); key(&r, 1); run(&r, 1); r.in.new_key = 1; a = 0; b = 10; double lowest = 9;
        for (int i = 0; i < 4410; i++) { step(&r); if (r.t.E > a) a = r.t.E; if (r.t.E < lowest) lowest = r.t.E; if (i < 2000 && 10 - r.t.F < b) b = 10 - r.t.F; }
        char q[80]; sprintf(q, "legato, key delay %d, single trigger %d: peak (V)", kd, s); near_(q, a, s ? r.t.S : kd ? 5.42 : 5.42, .03);
        if (!s) { sprintf(q, "   same: EG1 delay starts again, F closes to (V)"); near_(q, 10 - b, 10, .1); sprintf(q, "   same: E before the attack (V)"); near_(q, lowest, kd ? .02 : 1.47, .03); }
    }
    rig_new(&r); r.p.e2_hold = 100e3f; r.p.e2_sustain = .4f; r.p.single_trigger = 1; rig_set(&r); key(&r, 1); run(&r, .3); r.in.key = 0; run(&r, .2); r.in.key = 1; a = 0; for (int i = 0; i < 2000; i++) { step(&r); if (r.t.E > a) a = r.t.E; }
    near_("new key during Hold: new attack, no new_key needed (V)", a, 5.42, .03);
    rig_new(&r); r.p.e2_attack = 100e3f; r.p.e2_hold = 0; rig_set(&r); key(&r, 1); run(&r, .1); a = r.t.E; r.in.key = 0; b = 0; int n = 0; while (r.t.gate && n < 9999) { step(&r); n++; if (r.t.E > b) b = r.t.E; }
    near_("key shorter than the attack, Hold 0: release starts after (ms)", MS(n), 2.36, .05); line("   same: E when it lets go, from (V) at the end of the key", b, a, a * 1.025); run(&r, .01); line("   same: and falls at once (V)", r.t.E, 0, .1);
    rig_new(&r); r.p.e2_release = 100e3f; rig_set(&r); key(&r, 1); run(&r, .2); r.in.key = 0; run(&r, .1); a = r.t.E; key(&r, 1); step(&r); near_("repeat on a sounding note: step of E (V)", r.t.E - a, 0, .03);
    rig_new(&r); r.p.key_delay = 1; r.p.e2_release = 68e3f; rig_set(&r); key(&r, 1); run(&r, .2); r.in.key = 0; run(&r, .03); a = r.t.E; key(&r, 1); b = 9; for (int i = 0; i < 900; i++) { step(&r); if (r.t.E < b) b = r.t.E; } line("repeat, key delay on, Release 68k: C40 keeps (%)", 100 * b / a, 95, 99);
    /* external gates */
    rig_new(&r); rig_set(&r); r.in.gate1 = 1; run(&r, .1); line("EG1 TRIG IN: opens EG1 only", r.o.gate1 && !r.o.gate2 && r.t.E == 0 && r.t.F < .01, 1, 1);
    rig_new(&r); r.p.key_delay = 1; rig_set(&r); r.in.gate12 = 1; run(&r, .1); line("EXT TRIG IN: opens both", r.o.gate1 && r.o.gate2 && r.t.E > 4.9, 1, 1);
    rig_new(&r); r.p.key_delay = 1; rig_set(&r); run(&r, .1); r.in.gate12 = 1; n = 0; while (r.t.E == 0) { step(&r); n++; } near_("EXT TRIG IN, key delay on: only the one-shot (ms)", MS(n), 7.1, .05);
    rig_new(&r); r.p.one_shot = 1; rig_set(&r); run(&r, .1); key(&r, 1); n = 0; while (r.t.E == 0) { step(&r); n++; } near_("one_shot without key_delay: key to the first rise of E (ms)", MS(n), 7.1, .05);
    rig_new(&r); rig_set(&r); key(&r, 1); r.in.plug1 = 1; run(&r, .1); line("a plug in EG1 TRIG IN: the key opens EG2 only", !r.o.gate1 && r.o.gate2 && r.t.F > 9.99, 1, 1);
    rig_new(&r); r.p.e1_delay = 100e3f; rig_set(&r); key(&r, 1); run(&r, .2); r.in.key = 0; run(&r, .5); line("EG1, key shorter than Delay: movement (V)", 10 - r.t.F, 0, 0);
    /* MS-10 routing, both sustain laws */
    rig_new(&r); r.p.ms10 = 1; r.p.e2_sustain = .4f; rig_set(&r); key(&r, 1); run(&r, .004); line("MS-10: the pitch gets node 24", fabs(r.o.eg_pitch - r.o.n24) < 1e-6 && r.o.n24 > .2, 1, 1);
    double sv[] = { 0, .1, .2, .5, 1 };
    for (int i = 0; i < 5; i++) { char q[80]; rig_new(&r); r.p.comfort_sustain = 1; r.p.e2_sustain = sv[i]; rig_set(&r); key(&r, 1); run(&r, 1); sprintf(q, "comfort Sustain %.1f: held (V)", sv[i]); near_(q, r.t.E, sv[i] > 0 ? .55 + 4.38 * sv[i] : 0, .003);
        r.p.comfort_sustain = 0; rig_set(&r); run(&r, 1); sprintf(q, "faithful Sustain %.1f: held (V)", sv[i]); near_(q, r.t.E, ms_ctl_sus(sv[i]), .001); }
    /* seconds to ohm, played */
    double T[] = { .02, .1, 1, 5 };
    for (int i = 0; i < 4; i++) {
        char q[80]; rig_new(&r); r.p.e2_attack = ms_ctl_ohm_attack(T[i]); rig_set(&r); key(&r, 1); a = UNTIL(&r, (double)(r.t.stage == MS_CTL_DEC), 1, 1, 9); sprintf(q, "helper: attack %.2f s, played", T[i]); rel_(q, a, T[i], 1);
        rig_new(&r); r.p.e2_hold = ms_ctl_ohm_hold(T[i]); rig_set(&r); key(&r, 1); run(&r, .1); r.in.key = 0; a = UNTIL(&r, (double)-r.t.gate, 0, 1, 9); sprintf(q, "helper: hold %.2f s, played", T[i]); rel_(q, a, T[i], 1);
        rig_new(&r); r.p.e1_delay = ms_ctl_ohm_delay(T[i]); rig_set(&r); run(&r, .01); key(&r, 1); a = UNTIL(&r, (double)r.t.gate1, 1, 1, 9); sprintf(q, "helper: EG1 delay %.2f s, played", T[i]); rel_(q, a, T[i], 1);
        rig_new(&r); r.p.e1_release = ms_ctl_ohm_eg1_release(T[i]); r.p.e1_attack = ms_ctl_ohm_eg1_attack(T[i]); rig_set(&r); key(&r, 1); a = UNTIL(&r, -r.t.F, -1, 1, 9); sprintf(q, "helper: EG1 attack %.2f s to 90 %%, played", T[i]); rel_(q, a, T[i], 1);
        run(&r, 6 * T[i] + .1); r.in.key = 0; a = UNTIL(&r, r.t.F, 9, 1, 9); sprintf(q, "helper: EG1 release %.2f s to 90 %%, played", T[i]); rel_(q, a, T[i], 1.5);
        rig_new(&r); r.p.e2_sustain = 1; r.p.e2_release = ms_ctl_ohm_release(T[i], i & 1); r.p.ms10 = i & 1; rig_set(&r); key(&r, 1); run(&r, 1); r.in.key = 0; UNTIL(&r, (double)-r.t.gate, 0, 1, 1); a = UNTIL(&r, r.t.E, .55, 0, 9); sprintf(q, "helper: release %.2f s until the VCA shuts, played", T[i]); rel_(q, a, T[i], 1);
        rig_new(&r); r.p.e2_sustain = .5f; r.p.e2_decay = ms_ctl_ohm_decay(T[i], .5f); rig_set(&r); key(&r, 1); UNTIL(&r, (double)(r.t.stage == MS_CTL_DEC), 1, 1, 3); b = r.t.S + .1 * (r.t.E - r.t.S); a = UNTIL(&r, r.t.E, b, 0, 9);
        sprintf(q, "helper: decay %.2f s, 90 %% of the way, played", T[i]); if (i) rel_(q, a, T[i], 1); else line(q, a, .06, .08);           /* 0.07 s is the shortest at Sustain 5 */
    }
    for (int ms10 = 0; ms10 < 2; ms10++) for (int i = 0; i < 4; i++) { double hz[] = { .05, .5, 8, 40 }; char q[80]; rig_new(&r); r.p.ms10 = ms10; r.p.mg_freq = ms_ctl_mg_travel(hz[i], ms10); rig_set(&r); sprintf(q, "helper: MG %.2f Hz, MS-%d0", hz[i], 2 - ms10); rel_(q, 44100 / (5.4 / r.t.df + 5.4 / r.t.dr), hz[i], .5); }
    /* the pulse with its own width: high share, starts at the top, at three shapes */
    for (int i = 0; i < 9; i++) {
        double w[] = { .1, .5, .9 }, p[] = { 0, .5, 1 }; char q[80]; rig_new(&r); r.p.mg_freq = .5; r.p.mg_shape = p[i / 3]; r.p.mg_pulse = w[i % 3]; rig_set(&r); run(&r, .5); double s = 0; long N = 0; int rises = 0, last = 1; double at = 0;
        long P = lround((5.4 / r.t.df + 5.4 / r.t.dr) * 8); for (; N < P; N++) { step(&r); s += r.o.pulse; int h = r.o.pulse > 2.48; if (h && !last) { rises++; at = r.o.tri; } last = h; }
        sprintf(q, "MG pulse %.1f, shape %.1f: high share", w[i % 3], p[i / 3]); near_(q, s / N / 4.96, w[i % 3], .003); if (i % 3 == 1) { sprintf(q, "   same: triangle where it rises (V)"); near_(q, at, 2.7, .35); (void)rises; }
    }
    /* internal clock */
    rig_new(&r); r.p.sh_rate = 7; rig_set(&r); ms_rng_t g = { 5 }; int moves = 0, was = 0, still = 0; float last = 0; double ss = 0;
    for (int i = 0; i < 441000; i++) { r.in.sh_in = 2 * ms_white(&g); step(&r); int mv = r.o.sh != last; if (mv && !was) { moves++; ss += last * last; } still += !mv; was = mv; last = r.o.sh; }
    line("S&H internal clock 7 Hz: steps in 10 s", moves, 69, 71); near_("   same: share of time frozen", still / 441000., 1 - 7 * 22 / 44100., .002);
    rig_new(&r); r.p.sh_rate = 2; r.p.sh_smooth = .05f; rig_set(&r); r.in.sh_in = 3; near_("S&H smoothing 50 ms: 63 % after (ms)", 1e3 * UNTIL(&r, (double)r.o.sh, 3 * .632, 1, 1), 50, 1);
    /* MVCA */
    rig_new(&r); r.p.mvca_open = 0; rig_set(&r); r.in.mvca_ctl = 5; r.in.mvca_in = 2; run(&r, .1); near_("MVCA at 5 V: gain", r.o.mvca_gain, 1, .01); near_("MVCA at 5 V: 2 V gives (V)", r.o.mvca, 2, .02);
    r.in.mvca_ctl = 0; near_("MVCA fades with (ms)", 1e3 * UNTIL(&r, (double)r.o.mvca_gain, .368, 0, 1), 60, 1); r.in.mvca_ctl = 2.6f; run(&r, 2); near_("MVCA at 2.6 V: gain = (0.5023)^0.9", r.o.mvca_gain, pow(.9 * 2.4 / 4.3, .9), .001);
    rig_new(&r); r.p.e1_delay = ms_ctl_ohm_delay(.3f); rig_set(&r); r.in.mvca_in = 2.7f; key(&r, 1); run(&r, .25); a = r.o.mvca; run(&r, .25); line("open MVCA control: vibrato comes in after the EG1 delay", a < .001 && r.o.mvca > 2.5, 1, 1);
    /* wheel, glides */
    rig_new(&r); rig_set(&r); double wx[] = { -1, -.029, 0, .029, 1 }, wv[] = { -5, 0, 0, 0, 5 }; for (int i = 0; i < 5; i++) { char q[60]; r.p.wheel = wx[i]; rig_set(&r); run(&r, .021); sprintf(q, "wheel at %.3f (V)", wx[i]); near_(q, r.o.wheel, wv[i], i == 0 || i == 4 ? 1e-5 : 0); }
    rig_new(&r); r.p.e2_sustain = 1; rig_set(&r); key(&r, 1); run(&r, 1); r.p.e2_sustain = 0; r.p.wheel = 1; rig_set(&r); a = b = 0; float n0 = r.o.n24, w0 = r.o.wheel; for (int i = 0; i < 1000; i++) { step(&r); a = fmax(a, fabs(r.o.n24 - n0)); b = fmax(b, fabs(r.o.wheel - w0)); n0 = r.o.n24; w0 = r.o.wheel; }
    line("Sustain 10 to 0 in one step: largest step of node 24 (V)", a, 0, .0065); line("wheel 0 to 1 in one step: largest step (V)", b, 0, .0065);
    /* every parameter jumps while a note is held: no output steps by more than the fastest thing the circuit does */
    rig_new(&r); r.p.e2_sustain = .5f; r.p.mg_freq = .3f; rig_set(&r); key(&r, 1); run(&r, 1); a = b = 0; n0 = r.o.n24; w0 = r.o.tri; double pi = r.o.eg_pitch, dp = 0;
    for (int i = 0; i < 40000; i++) { if (i % 2000 == 0) { int o = (i / 2000) & 1; r.p.e2_attack = r.p.e2_decay = r.p.e2_release = r.p.e2_hold = o * 3e5f; r.p.e1_attack = r.p.e1_release = o * 2e5f; r.p.mg_shape = .2 + .4 * o; r.p.mg_freq = .3 + .5 * o; rig_set(&r); } step(&r);
        a = fmax(a, fabs(r.o.n24 - n0)); b = fmax(b, fabs(r.o.tri - w0)); dp = fmax(dp, fabs(r.o.eg_pitch - pi)); n0 = r.o.n24; w0 = r.o.tri; pi = r.o.eg_pitch; }
    line("held note, all pots jump: largest step of node 24 (V)", a, 0, .001); line("   same: triangle (V)", b, 0, .025); line("   same: EG1 on the pitch (V)", dp, 0, .001);
    /* tolerances: each factor moves its own time only */
    double base[6], moved[6];
    for (int k = -1; k < 6; k++) {
        double q[6]; rig_new(&r); r.p.e2_attack = 3e4f; r.p.e2_decay = r.p.e2_release = 2e4f; r.p.e2_hold = 2e4f; r.p.e2_sustain = .5f; r.p.e1_delay = 2e4f; r.p.e1_attack = r.p.e1_release = 2e4f; float *z[] = { &r.p.tol_e2_attack, &r.p.tol_e2_decay, &r.p.tol_e2_release, &r.p.tol_e2_hold, &r.p.tol_e1_delay, &r.p.tol_mg_rate };
        if (k >= 0) *z[k] = 1.3f;
        rig_set(&r); run(&r, .1); key(&r, 1); q[4] = 0; int d1 = 0; a = 0; while (r.t.stage != MS_CTL_DEC) { step(&r); a++; if (!d1 && r.t.gate1) { d1 = 1; q[4] = a; } } q[0] = a; b = r.t.E;
        q[1] = UNTIL(&r, r.t.E, r.t.S + (b - r.t.S) / M_E, 0, 3); run(&r, 2); r.in.key = 0; q[3] = UNTIL(&r, (double)-r.t.gate, 0, 1, 3); q[2] = UNTIL(&r, r.t.E, .5, 0, 3); q[5] = r.t.df + r.t.dr;
        if (k < 0) memcpy(base, q, sizeof q); else { double cross_ = 0; moved[k] = q[k] / base[k]; for (int i = 0; i < 6; i++) if (i != k) cross_ = fmax(cross_, fabs(q[i] / base[i] - 1)); char s[80]; const char *nm[] = { "attack", "decay", "release", "hold", "delay", "MG rate" }; sprintf(s, "tolerance 1.3 on %s: its time or rate", nm[k]); rel_(s, moved[k], 1.3, 1.5); sprintf(s, "   same: the others move by"); line(s, cross_, 0, .002); }
    }
    rig_new(&r); r.p.peak_offset = .19f; r.p.tol_sustain = 1.036f; r.p.tol_oneshot = 1.3f; r.p.key_delay = 1; r.p.e2_attack = 2e5f; rig_set(&r); r.in.gate12 = 1; n = 0; while (r.t.E == 0) { step(&r); n++; } while (r.t.stage != MS_CTL_DEC) step(&r);
    near_("tolerance: peak + 0.19 V", r.t.E, 5.46, .005); near_("tolerance: one-shot x 1.3 (ms)", MS(n), 9.2, .05); run(&r, 2); near_("tolerance: Sustain x 1.036 (V)", r.t.E, 5.106, .01);
    for (int i = 0; i < 2; i++) { rig_new(&r); r.p.mg_freq = 0; r.p.mg_offset = i ? .005f : -.005f; rig_set(&r); near_(i ? "MG offset +5 mV, slowest: falling share" : "MG offset -5 mV, slowest: falling share", (1 / r.t.df) / (1 / r.t.df + 1 / r.t.dr), i ? .44 : .35, .006); }
    /* rest */
    rig_new(&r); rig_set(&r); step(&r); line("rest at power-on", r.o.rest, 1, 1); key(&r, 1); int bad = 0; for (int i = 0; i < 20000; i++) { step(&r); bad += r.o.rest; } r.in.key = 0; n = 0; while (!r.o.rest && n < 441000) { step(&r); n++; if (r.o.rest && (r.t.gate || r.t.E > .001)) bad++; }
    line("rest never claimed while a key is down or E moves", bad, 0, 0); line("rest after the key, all times at zero (ms)", MS(n), 10, 40);
    rig_new(&r); r.p.key_delay = 1; rig_set(&r); run(&r, .1); r.in.key = 1; step(&r); line("rest ends with the key contact, before the trigger", r.o.rest, 0, 0);
    r.in.key = 0; run(&r, 1); line("a 1-sample contact with key delay on: no trigger, rest again", r.o.rest && r.t.E == 0, 1, 1);
}

static int bad_out(const ms_control_out *o, double *worst) {
    const float *f = &o->n23; int b = 0; for (int i = 0; i < 12; i++) { b |= ms_bad(f[i]); if (!ms_bad(f[i]) && fabsf(f[i]) > *worst) *worst = fabsf(f[i]); } return b;
}
static float rnd(ms_rng_t *g, float lo, float hi) { return lo + (hi - lo) * .5f * (1 + ms_white(g)); }
static void torture(void) {
    rig r; ms_rng_t g = { 99 }; int bad = 0; double worst = 0, nmax = 0, nmin = 0; rig_new(&r);
    for (int b = 0; b < 20 * 44100 / 128; b++) {
        ms_control_p *p = &r.p; float *ohm[] = { &p->e2_attack, &p->e2_decay, &p->e2_release, &p->e2_hold, &p->e1_delay, &p->e1_attack, &p->e1_release }; for (int i = 0; i < 7; i++) { float u = rnd(&g, 0, 1); *ohm[i] = 2e6f * u * u * u * u; }
        p->ms10 = ms_rand(&g) >> 30 == 0; p->key_delay = ms_rand(&g) >> 31; p->single_trigger = ms_rand(&g) >> 31; p->comfort_sustain = ms_rand(&g) >> 31; p->mvca_open = ms_rand(&g) >> 31; p->e2_sustain = rnd(&g, 0, 1);
        p->mg_freq = rnd(&g, -.005f, 2.2f); p->mg_shape = rnd(&g, 0, 1); p->mg_pulse = rnd(&g, -1, 1); p->sh_rate = rnd(&g, -5, 50); p->sh_smooth = rnd(&g, 0, .05f); p->wheel = rnd(&g, -1, 1);
        float *tol[] = { &p->tol_e2_attack, &p->tol_e2_decay, &p->tol_e2_release, &p->tol_e2_hold, &p->tol_e1_delay, &p->tol_e1_attack, &p->tol_e1_release, &p->tol_oneshot, &p->tol_mg_rate }; for (int i = 0; i < 9; i++) *tol[i] = rnd(&g, .6f, 1.6f);
        p->tol_sustain = rnd(&g, .9f, 1.1f); p->peak_offset = rnd(&g, -.5f, .5f); p->mg_offset = rnd(&g, -.005f, .005f); rig_set(&r);
        for (int i = 0; i < 128; i++) { uint32_t q = ms_rand(&g); if (!(q & 511)) key(&r, !r.in.key); if (!(q >> 9 & 1023)) r.in.gate1 ^= 1; if (!(q >> 19 & 1023)) r.in.gate12 ^= 1; r.in.sh_in = rnd(&g, -5, 5); r.in.sh_clock = rnd(&g, -5, 5); r.in.mvca_in = rnd(&g, -5, 5); r.in.mvca_ctl = rnd(&g, -5, 5); step(&r); bad += bad_out(&r.o, &worst); if (r.t.E > nmax) nmax = r.t.E; if (r.t.F < nmin) nmin = r.t.F; }
    }
    line("20 s of random parameters every block: bad samples", bad, 0, 0); line("   same: largest output (V)", worst, 0, 14); line("   same: highest E (V)", nmax, 0, 6.3); line("   same: lowest F (V)", nmin, 0, 0);
    /* absurd values, then back */
    float ex[] = { 1e30f, -1e30f, NAN, INFINITY, -INFINITY, 1e-40f }; bad = 0; worst = 0;
    for (int k = 0; k < 6; k++) { float *f = &r.p.e2_attack; rig q = r; f = &q.p.e2_attack; for (int i = 0; i < 4; i++) f[i] = ex[k]; q.p.e2_sustain = q.p.e1_delay = q.p.e1_attack = q.p.e1_release = q.p.mg_freq = q.p.mg_shape = q.p.mg_pulse = q.p.sh_rate = q.p.sh_width = q.p.sh_smooth = q.p.wheel = ex[k];
        q.p.tol_e2_attack = q.p.tol_e2_decay = q.p.tol_e2_release = q.p.tol_e2_hold = q.p.tol_e1_delay = q.p.tol_e1_attack = q.p.tol_e1_release = q.p.tol_oneshot = q.p.tol_sustain = q.p.tol_mg_rate = q.p.peak_offset = q.p.mg_offset = ex[k]; q.in.sh_in = q.in.sh_clock = q.in.mvca_in = q.in.mvca_ctl = ex[k];
        rig_set(&q); for (int i = 0; i < 44100; i++) { if (i % 3000 == 0) key(&q, !q.in.key); step(&q); bad += bad_out(&q.o, &worst); }
        ms_control_default(&q.p); q.p.e2_sustain = .5f; rig_set(&q); memset(&q.in, 0, sizeof q.in); q.in.sh_clock = MS_CTL_SH_OPEN; run(&q, 40); double off = fabs(q.o.n23) + fabs(q.o.sh) + fabs(q.o.mvca) + fabs(q.o.eg_pitch + 5) + fabs(q.o.n24 + 2.446) + !q.o.rest; if (off > .01) bad += 1000000; }
    line("absurd parameters and inputs: bad samples, or no recovery", bad, 0, 0); line("   same: largest output (V)", worst, 0, 14);
    /* nothing may crawl into denormals: a key held for 60 s at the fastest settings, then 60 s of silence */
    int den = 0; rig_new(&r); r.p.key_delay = 1; r.p.e2_sustain = 0; r.p.mvca_open = 1; rig_set(&r); r.in.sh_in = 1; key(&r, 1);
    for (int i = 0; i < 120 * 44100; i++) { if (i == 60 * 44100) { r.in.key = 0; r.in.sh_in = 0; } step(&r); double d[] = { r.t.E, r.t.H, r.t.F, r.t.D, r.t.tri }; float f[] = { r.t.k, r.t.sh, r.t.shs, r.t.gm }; for (int j = 0; j < 5; j++) den += d[j] != 0 && fabs(d[j]) < 1e-200; for (int j = 0; j < 4; j++) den += f[j] != 0 && fabsf(f[j]) < 1e-37f; }
    line("states that reach denormals in 2 minutes", den, 0, 0);
}

static void timing(void) {
    const char *nm[] = { "resting", "held", "moving (attack, EG1 release)", "all features, random clock" }; double worst = 0;
    for (int k = 0; k < 4; k++) {
        rig r; rig_new(&r); r.p.mg_freq = .4f; if (k == 2) { r.p.e2_attack = 2e6f; r.p.e1_release = 2e6f; r.p.e1_delay = 5e6f; } if (k == 3) { r.p.sh_smooth = .02f; r.p.key_delay = 1; r.p.mvca_open = 0; r.p.mg_pulse = .3f; r.p.sh_rate = 5; }
        rig_set(&r); if (k) { if (k == 2) { r.in.gate1 = 1; r.p.e1_delay = 0; rig_set(&r); run(&r, .1); r.in.gate1 = 0; r.p.e1_delay = 5e6f; rig_set(&r); } key(&r, 1); run(&r, .5); }
        volatile float sink; float acc = 0; double best = 1e9; for (int j = 0; j < 7; j++) { struct timespec a, b; clock_gettime(CLOCK_MONOTONIC, &a); for (int i = 0; i < 88200; i++) { if (k == 3) { r.in.sh_in = (float)(i & 63); r.in.mvca_ctl = r.o.tri; r.in.mvca_in = r.o.tri; } ms_control_tick(&r.t, &r.in, &r.o); acc += r.o.n24 + r.o.tri; } clock_gettime(CLOCK_MONOTONIC, &b); double ns = ((b.tv_sec - a.tv_sec) * 1e9 + (b.tv_nsec - a.tv_nsec)) / 88200; if (ns < best) best = ns; } sink = acc; (void)sink;
        printf("     time, %-46s %8.2f ns per sample\n", nm[k], best); if (best > worst) worst = best;
    }
    rig r; rig_new(&r); struct timespec a, b; clock_gettime(CLOCK_MONOTONIC, &a); for (int i = 0; i < 20000; i++) { r.p.e2_sustain = (i & 1023) / 1024.f; r.p.ms10 = i & 1; rig_set(&r); } clock_gettime(CLOCK_MONOTONIC, &b); printf("     time, one ms_control_set %34.0f ns\n", ((b.tv_sec - a.tv_sec) * 1e9 + (b.tv_nsec - a.tv_nsec)) / 20000);
    clock_gettime(CLOCK_MONOTONIC, &a); volatile float z = 0; for (int i = 0; i < 5000; i++) { float s = .01f + i * .002f; z += ms_ctl_ohm_attack(s) + ms_ctl_ohm_hold(s) + ms_ctl_ohm_delay(s) + ms_ctl_ohm_eg1_release(s); } clock_gettime(CLOCK_MONOTONIC, &b); printf("     time, the four solved helpers together %20.0f ns\n", ((b.tv_sec - a.tv_sec) * 1e9 + (b.tv_nsec - a.tv_nsec)) / 5000);
#ifdef __SANITIZE_ADDRESS__
    double lim = 1000;
#else
    double lim = 60;
#endif
    line("time per sample, worst of these (ns, x86)", worst, 0, lim);
}

/* the cases of control_sim.py. The key goes in at the trigger jack, as in the simulation, with the one-shot on */
static void csv(const char *path) {
    struct { const char *n; float att, dec, sus, rel, hold, dly, at1, rl1; int ms10; double ev[4], end; } C[] = {
        { "zero", 0, 0, .5f, 0, 0, 0, 0, 0, 0, { 0, .15, 9, 9 }, .25 }, { "medium", 20e3f, 50e3f, .4f, 100e3f, 0, 20e3f, 50e3f, 100e3f, 0, { 0, 1, 1.2, 1.6 }, 2.2 },
        { "short", 100e3f, 50e3f, .4f, 20e3f, 0, 0, 100e3f, 0, 0, { 0, .2, 9, 9 }, .6 }, { "hold", 20e3f, 50e3f, .8f, 20e3f, 50e3f, 50e3f, 0, 0, 0, { 0, .05, .25, .3 }, 1.4 }, { "ms10", 0, 0, .5f, 0, 0, 0, 0, 0, 1, { 0, .15, 9, 9 }, .25 } };
    FILE *f = fopen(path, "w"); if (!f) { printf("cannot write %s\n", path); fails++; return; }
    fprintf(f, "case,sample,E,vcf,F\n");
    for (unsigned c = 0; c < sizeof C / sizeof *C; c++) {
        rig r; rig_new(&r); r.p.key_delay = 1; r.p.e2_attack = C[c].att; r.p.e2_decay = C[c].dec; r.p.e2_sustain = C[c].sus; r.p.e2_release = C[c].rel; r.p.e2_hold = C[c].hold; r.p.e1_delay = C[c].dly; r.p.e1_attack = C[c].at1; r.p.e1_release = C[c].rl1; r.p.ms10 = C[c].ms10; rig_set(&r);
        long N = (long)(C[c].end * 44100); for (long i = 0; i < N; i++) { for (int e = 0; e < 4; e++) if (i == lround(C[c].ev[e] * 44100)) r.in.gate12 = !(e & 1); step(&r); if (i % 3 == 0) fprintf(f, "%s,%ld,%.9g,%.9g,%.9g\n", C[c].n, i, r.t.E, r.t.E - (r.t.stage == MS_CTL_DEC ? r.t.S + r.t.share * (r.t.E - r.t.S) : r.t.S), r.t.F); }
    }
    double X[] = { 0, .25, .5, .75, 1 }, S[] = { 0, .3, .5, 1 };
    for (int m = 0; m < 2; m++) for (int i = 0; i < 5; i++) for (int j = 0; j < 4; j++) { rig r; rig_new(&r); r.p.ms10 = m; r.p.mg_freq = X[i]; r.p.mg_shape = S[j]; rig_set(&r); fprintf(f, "mg%d,%d,%.9g,%.9g,0\n", m, i * 10 + j, 5.4 / r.t.df / 44100, 5.4 / r.t.dr / 44100); }
    fclose(f);
}

int main(int argc, char **argv) {
    acceptance(); behaviour(); torture(); timing(); if (argc > 1) csv(argv[1]);
    printf("%s: %d of %d\n", fails ? "FAILED" : "all passed", total - fails, total); return fails != 0;
}
