/* ms_engine.h - the whole MS-10 / MS-20, assembled from its circuit sections. Author: Filliformes. License: MIT.
 *
 *   ms_pitch.h    keyboard, portamento, both VCOs        ms_control.h  EG1, EG2, MG, sample and hold, MVCA, wheel
 *   ms_audio.h    waveshapers, ring, mixer, noise, VCAs  ms_esp.h      external signal processor
 *   ms_k35.h      filters of the first MS-20 and MS-10   ms_ota.h      filters of the later MS-20 (board KLM-307)
 *
 * This file owns three things and no circuit: what each Aphex knob means in volts, ohms, seconds and hertz (ms_engine_set), what each patch
 * jack carries in volts (ms_engine_jacks), and the order of the calls (ms_engine_render). REV.1 is the first machine (KORG35 filters, one
 * transistor as VCA), REV.2 the later one (OTA filters, a pair as VCA), MS-10 Mode the small one.
 *
 * Knob laws. Where the machine's own pot law would only make a value harder to dial, the Aphex law is kept: cutoff in Hz, levels and volume
 * linear in amplitude, times in seconds. Everything behind the knob is the circuit. */
#ifndef MS_ENGINE_H
#define MS_ENGINE_H

#include "ms_common.h"
#include "ms_pitch.h"
#include "ms_control.h"
#include "ms_audio.h"
#include "ms_k35.h"
#include "ms_ota.h"
#include "ms_esp.h"

/* Aphex's own values, as its parameters store them. All plain data: the engine compares two copies to see whether something moved */
typedef struct {
    int   ms10, rev, mode;                      /* mode: 0 HP+LP, 1 LP, 2 HP, 3 notch */
    float drive, volume, vel_amt, bright;       /* 0..1 */
    float mg_rate, mg_depth, mg_shape, mg_pw;   /* 0..1; mg_pw 0.5 = follows the shape, as on the machine */
    float glide;                                /* s */
    float master;                               /* semitones, +-1 */
    int   octave;
    int   keys;                                 /* 0 last note; 1 the machine: highest note, one trigger, glide freezes; 2 the same with its delays */
    float drift, v1_drift, v2_drift, thump;     /* 0..1 */
    uint32_t unit;                              /* which machine off the line: seeds the tolerances */
    int   v1_scale, v1_wave;
    float v1_fine, v1_pw, v1_pwm;
    int   v2_scale, v2_wave, v2_sync;
    float v2_fine, v2_detune, v2_pw, xmod;
    float mix1, mix2, sub, noise, mix_esp, fb;
    int   bass;                                 /* 0 full; 1 the machine: the volume pot moves the corner of C33, 17 to 55 Hz */
    int   noise_color;                          /* 0 white, 1 true pink, 2 the machine's pink */
    float vco_mg, vco_eg;                       /* -1..1, travel of the pots */
    float lpf_cut, lpf_reso, lpf_mg, lpf_eg, hpf_cut, hpf_reso, hpf_mg, hpf_eg, key_track;
    float e1_delay, e1_atk, e1_rel, e2_hold, e2_atk, e2_dcy, e2_sus, e2_rel;     /* s; e2_sus 0..1 */
    float sh_rate, sh_smooth, mw_mg, mw_filt;
    float esp_gain, esp_slew, esp_atk, esp_rel, esp_thr, esp_mix, esp_lo, esp_hi, esp_cv;
    int   esp_mode, esp_pol;                    /* mode: 0 off, 1 track, 2 quantized, 3 MS-20 */
    int   jack[11];                             /* as pb_jack[] in aphex.c */
} ms_patch_t;

enum { MS_J_KBD, MS_J_TOTAL, MS_J_FREQ, MS_J_HPF, MS_J_LPF, MS_J_VCA, MS_J_PWM, MS_J_EXT, MS_J_CV2, MS_J_TRIG1, MS_J_TRIG12, MS_J_N };

#define MS_LEVEL       3.5f         /* digital level at Volume 1: the factory presets come out as loud as in the old engine */
#define MS_KBD_C4      2.0971f      /* V, KBD CV of middle C */
#define MS_KT_LOG      1.06839f     /* log2 of it */

/* tolerances of one machine: normal numbers, drawn once from `unit` */
enum { MS_T_HPF, MS_T_LPF, MS_T_TRIM, MS_T_KNEE = MS_T_TRIM + 2, MS_T_E2A = MS_T_KNEE + 2, MS_T_E2D, MS_T_E2R, MS_T_HOLD, MS_T_E1D, MS_T_E1A, MS_T_E1R, MS_T_MG, MS_T_PEAK, MS_T_MGO, MS_T_BR, MS_T_GBW, MS_T_SLEW,
       MS_T_PW, MS_T_NARROW, MS_T_C35, MS_T_V1, MS_T_V2, MS_T_S1, MS_T_S2 = MS_T_S1 + 4, MS_T_KEY = MS_T_S2 + 4, MS_T_ESP = MS_T_KEY + 37, MS_T_N = MS_T_ESP + 9 };

typedef struct {
    ms_patch_t   p;
    ms_keys_t    keys;
    ms_pitch_t   pitch;
    ms_control_t ctl;
    ms_audio_t   audio;
    ms_k35_t     k35;
    ms_ota_t     ota;
    ms_esp_t     esp;
    ms_hb_t      down;
    ms_control_out co;
    ms_esp_out     eo;
    float tol[MS_T_N];
    int   use_esp, use_sh, use_noise, ready;
    /* cutoffs, in the unit of the filter in use (octaves at Q2's base, or volts at pin 1), and their slopes */
    float notch, cut_h, cut_l, cut_h_to, cut_l_to, kt, kt_to, eg_h, eg_l, mg_h, mg_l, mw, per_oct;
    float depth, depth_to, depth_mw, smooth;
    float level, level_to;
    float vel, vel_db;
    int   trig_btn, trig_hold, gate1, gate12, over1, over12;        /* over: the contact has taken the envelopes from the keyboard */
    float heat, heat_to, heat_set; int heat_n; ms_rng_t rng;                  /* slow walk of the temperature, K */
    float walk1, walk2, walk1_to, walk2_to;
    float bend;                                                     /* semitones */
    float fade;                                                     /* after a change of filter board: 0 to 1 in 10 ms */
    int   was_later, asleep, quiet, duck;
} ms_engine_t;

/* ------------------------------------------------------------------------------------------------ this machine */
static inline void ms_engine_unit(ms_engine_t *e, uint32_t unit) {
    ms_rng_t r; r.s = unit * 2654435761u ^ 0x5bd1e995u; if (!r.s) r.s = 1u;
    for (int i = 0; i < 8; i++) ms_rand(&r);
    for (int i = 0; i < MS_T_N; i++) e->tol[i] = ms_clamp(ms_gauss(&r), -2.0f, 2.0f);
}

/* ------------------------------------------------------------------------------------------------ knobs */
static inline float ms_engine_hz(float c) { return 20.0f * powf(900.0f, ms_clamp(c, 0.0f, 1.0f)); }                    /* the Aphex law: 20 Hz .. 18 kHz */
/* share of a pot's voltage for a level that is linear in amplitude: undoes ms_audio_lv, so that 0.5 is -6 dB of 1 */
static inline float ms_engine_level(float x, float Rs) {
    x = ms_clamp(x, 0.0f, 1.0f); if (x <= 0.0f || x >= 1.0f) return x;
    float want = x * ms_audio_lv(1.0f, Rs), a = 0.0f, b = 1.0f;
    for (int i = 0; i < 20; i++) { float m = 0.5f * (a + b); if (ms_audio_lv(m, Rs) < want) a = m; else b = m; }
    return 0.5f * (a + b);
}
/* the same for the volume pot of the first machine, whose wiper feeds the headphone amplifier (2350 ohm) */
static inline float ms_engine_volume(float x) {
    x = ms_clamp(x, 0.0f, 1.0f); if (x <= 0.0f || x >= 1.0f) return x;
    float a = 0.0f, b = 1.0f; const float top = 0.6554f;
    for (int i = 0; i < 20; i++) { float m = 0.5f * (a + b), r = 1e4f * m, lo = r * 2350.0f / (r + 2350.0f); if (lo / (11000.0f - r + lo) < x * top) a = m; else b = m; }
    return 0.5f * (a + b);
}

static inline int ms_engine_cv2(const ms_patch_t *p) { return p->jack[MS_J_CV2] != 0 && p->jack[MS_J_CV2] != 5; }             /* a plug in VCO 2 CV IN takes it off the keyboard line */
static inline int ms_engine_wants(const ms_patch_t *p, int esp) {                       /* does a jack carry the ESP (1), or noise and S&H (0) ? */
    const int *j = p->jack;
    if (esp) return j[MS_J_KBD] == 1 || j[MS_J_TOTAL] == 2 || j[MS_J_TOTAL] == 3 || j[MS_J_FREQ] == 2 || j[MS_J_HPF] == 2 || j[MS_J_LPF] == 2 || j[MS_J_VCA] == 2
                 || j[MS_J_PWM] == 7 || j[MS_J_EXT] == 1 || j[MS_J_EXT] == 8 || j[MS_J_CV2] == 1 || j[MS_J_TRIG1] == 2 || j[MS_J_TRIG12] == 2 || p->mix_esp > 0.0f;
    return j[MS_J_KBD] == 3 || j[MS_J_TOTAL] == 4 || j[MS_J_TOTAL] == 5 || j[MS_J_FREQ] == 4 || j[MS_J_FREQ] == 5 || j[MS_J_HPF] == 4 || j[MS_J_HPF] == 5 || j[MS_J_LPF] == 4
        || j[MS_J_LPF] == 5 || j[MS_J_VCA] == 4 || j[MS_J_VCA] == 5 || j[MS_J_PWM] == 5 || j[MS_J_PWM] == 6 || j[MS_J_CV2] == 3 || j[MS_J_CV2] == 4
        || j[MS_J_TRIG1] == 1 || j[MS_J_TRIG1] == 4 || j[MS_J_TRIG12] == 1 || j[MS_J_TRIG12] == 4;
}

/* Keys and pitch: also called while the bender moves and, every 93 ms, for the slow walk */
MS_COLD void ms_engine_set_pitch(ms_engine_t *e) {
    const ms_patch_t *p = &e->p; const float *z = e->tol, u = ms_min(2.0f * ms_clamp(p->drift, 0.0f, 1.0f), 1.0f);
    ms_keys_p kp; ms_keys_defaults(&kp);
    kp.mode = p->keys ? MS_KEYS_HIGH : MS_KEYS_LAST; kp.real_timing = p->keys == 2;
    for (int i = 0; i < 37; i++) kp.key_err[i] = 0.9f * u * z[MS_T_KEY + i];
    ms_keys_set(&e->keys, &kp);

    ms_pitch_p q; ms_pitch_defaults(&q);
    q.ms10 = p->ms10; q.scale1 = p->v1_scale; q.scale2 = p->v2_scale; q.octave = p->octave;
    q.master = 100.0f * p->master; q.pitch1 = p->v1_fine; q.pitch2 = p->v2_fine; q.detune2 = p->v2_detune;
    q.mg = p->vco_mg; q.eg = p->vco_eg;
    q.porta = p->glide > 0.001f ? p->glide * (1.0f / 3.0f) : 0.0002f;                       /* the time shown = 95 % of the way */
    q.kbd = p->jack[MS_J_KBD] == 0 ? MS_KBD_KEYS : (p->jack[MS_J_KBD] == 5 ? MS_KBD_OPEN : MS_KBD_JACK);
    q.cv2 = ms_engine_cv2(p);
    q.sync = p->v2_sync; q.xmod = p->xmod;
    q.freeze = p->keys != 0; q.jump = p->keys == 0;
    q.t1 = 27.0f + e->heat + e->walk1; q.t2 = 27.0f + e->heat + e->walk2;
    /* the machine hardly drifts: the V1 / V2 trims add a slow walk on the bases, up to 12 cents rms at 1, an exaggeration */
    q.base1 = e->walk1 * p->v1_drift * 0.18e-3f; q.base2 = e->walk2 * p->v2_drift * 0.18e-3f;
    q.bend = e->bend;
    q.err1 = 1.5f * u * z[MS_T_V1]; q.err2 = 1.5f * u * z[MS_T_V2];
    for (int i = 0; i < 4; i++) { q.scale_err1[i] = 0.5f * u * z[MS_T_S1 + i]; q.scale_err2[i] = 0.5f * u * z[MS_T_S2 + i]; }
    ms_pitch_set(&e->pitch, &q);
}

/* Everything that depends on a knob. Called when the patch changed, and every 32 blocks for the slow walk. Uses libm */
MS_COLD void ms_engine_set(ms_engine_t *e) {
    const ms_patch_t *p = &e->p; const float *z = e->tol;
    /* Drift: how far this unit is from a calibrated one (all of it from 0.5 up), and how much it wanders */
    const float d = ms_clamp(p->drift, 0.0f, 1.0f), u = ms_min(2.0f * d, 1.0f);

    ms_engine_set_pitch(e);

    e->use_noise = ms_engine_wants(p, 0); e->use_esp = ms_engine_wants(p, 1);
    ms_control_p c; ms_control_default(&c);
    c.ms10 = p->ms10; c.key_delay = 0; c.single_trigger = 0; c.comfort_sustain = 1;         /* the keys section already gives the machine's triggers, and the 8.4 ms of its detector */
    c.one_shot = p->keys == 2;
    c.e2_attack = ms_ctl_ohm_attack(p->e2_atk); c.e2_sustain = p->e2_sus;
    c.e2_decay = ms_ctl_ohm_decay(p->e2_dcy, ms_ctl_sustain_travel(p->e2_sus, 1)); c.e2_release = ms_ctl_ohm_release(p->e2_rel, p->ms10);
    c.e2_hold = p->e2_hold > 0.003f ? ms_ctl_ohm_hold(p->e2_hold) : 0.0f;
    c.e1_delay = ms_ctl_ohm_delay(p->e1_delay); c.e1_attack = ms_ctl_ohm_eg1_attack(p->e1_atk); c.e1_release = ms_ctl_ohm_eg1_release(p->e1_rel);
    c.mg_freq = ms_ctl_mg_travel(0.05f * powf(800.0f, ms_clamp(p->mg_rate, 0.0f, 1.0f)), p->ms10);
    c.mg_shape = p->mg_shape; c.mg_pulse = fabsf(p->mg_pw - 0.5f) < 0.005f ? -1.0f : 1.0f - p->mg_pw;
    c.sh_rate = 0.05f * powf(400.0f, ms_clamp(p->sh_rate, 0.0f, 1.0f)); c.sh_smooth = 0.05f * ms_clamp(p->sh_smooth, 0.0f, 1.0f);
#define MS_F(i, s) ms_exp2(1.4427f * (s) * u * z[i])                                         /* a factor of rms s */
    c.tol_e2_attack = MS_F(MS_T_E2A, 0.18f); c.tol_e2_decay = MS_F(MS_T_E2D, 0.16f); c.tol_e2_release = MS_F(MS_T_E2R, 0.16f); c.tol_e2_hold = MS_F(MS_T_HOLD, 0.24f);
    c.tol_e1_delay = MS_F(MS_T_E1D, 0.24f); c.tol_e1_attack = MS_F(MS_T_E1A, 0.16f); c.tol_e1_release = MS_F(MS_T_E1R, 0.16f); c.tol_mg_rate = MS_F(MS_T_MG, 0.13f);
    c.peak_offset = 0.19f * u * z[MS_T_PEAK]; c.mg_offset = 0.003f * u * z[MS_T_MGO];
    ms_control_set(&e->ctl, &c);

    const int later = p->rev && !p->ms10;
    ms_audio_p a = ms_audio_default();
    a.machine = p->ms10 ? MS_M10 : (later ? MS_M20L : MS_M20);
    a.wave1 = p->v1_wave; a.wave2 = p->v2_wave;
    float w = ms_clamp(ms_min(p->v1_pw, 1.0f - p->v1_pw), 0.0f, 0.5f);                       /* 0.5 = square; 0.05 and 0.95 = the end, where the pulse vanishes */
    a.pw = (w <= 0.0505f ? 3.3f : 2.915f * (1.0f - 2.0f * w)) / (p->ms10 ? 3.5430f : 3.4893f);
    a.vth2 = fabsf(p->v2_pw - 0.5f) < 0.005f ? MS_VTH2 : 2.935f * (1.0f - 2.0f * ms_clamp(ms_min(p->v2_pw, 1.0f - p->v2_pw), 0.02f, 0.5f));
    static const float Rs1[4] = { 9090.91f, 100000.0f, 6367.04f, 1000.0f }, Rs2[4] = { 100000.0f, 6367.04f, 6367.04f, 4098.03f };
    a.mix1 = ms_engine_level(p->mix1, Rs1[p->v1_wave & 3]); a.mix2 = p->ms10 ? 0.0f : ms_engine_level(p->mix2, Rs2[p->v2_wave & 3]);
    a.mix_sub = ms_engine_level(p->sub, 6367.04f); a.mix_noise = ms_engine_level(p->noise * 0.62f, 1000.0f);        /* noise is 4 dB hotter than a saw on the machine */
    a.noise_color = p->noise_color == 1 ? MS_NOISE_TRUE_PINK : (p->noise_color == 2 ? MS_NOISE_PINK : MS_NOISE_WHITE);
    a.noise_jacks = e->use_noise; a.mixer10 = 1;
    a.drive = ms_exp2(3.32193f * ms_clamp(p->drive, 0.0f, 1.0f)); a.fb = ms_clamp(p->fb, 0.0f, 1.0f);              /* 1 .. 10 */
    a.volume = p->ms10 ? p->volume : ms_engine_volume(p->volume);
    a.bass_lock = !p->bass; a.thump = p->thump; a.bright = p->bright;
    a.br = ms_clamp(4.5f * MS_F(MS_T_BR, 0.15f), 3.0f, 6.5f); a.temp = 27.0f + e->heat;
    a.tol_gbw = MS_F(MS_T_GBW, 0.1f); a.tol_slew = MS_F(MS_T_SLEW, 0.15f); a.tol_pw = 1.0f + 0.025f * u * z[MS_T_PW]; a.tol_vth2 = 0.05f * u * z[MS_T_NARROW]; a.tol_c35 = MS_F(MS_T_C35, 0.12f);
    ms_audio_set(&e->audio, &a);
    const float level_was = e->level_to;
    e->level_to = MS_LEVEL * (p->ms10 ? 1.0f / MS_AUDIO_FS10 : (later ? MS_VCA2_MATCH / MS_AUDIO_FS20 : 1.0f / MS_AUDIO_FS20));
    if (e->ready && level_was != e->level_to) { e->level = e->level_to; ms_audio_discharge(&e->audio); memset(&e->down, 0, sizeof e->down); }      /* another machine; ms_engine_render has faded out */

    /* filters. Unit to unit: the scale turns around knob 5 */
    float lo = 1.0f - p->hpf_cut; lo *= lo; lo *= lo;                                         /* the high-pass goes down to 8 Hz, as on the machine: at 20 it would thin the bass */
    float hh = ms_engine_hz(p->hpf_cut) - 12.0f * lo * lo, hl = ms_engine_hz(p->lpf_cut), kh = 5.0f * (2.0f * p->hpf_cut - 1.0f) / 3.0f, kl = 5.0f * (2.0f * p->lpf_cut - 1.0f) / 3.0f;
    const float depth = 4.9f * ms_clamp(p->mw_filt, 0.0f, 1.0f) / 5.0f;                       /* octaves per volt of the wheel */
    if (later) {
        ms_ota_p f; ms_ota_default(&f);
        f.mode = p->mode; f.peak_hp = p->hpf_reso; f.peak_lp = p->lpf_reso; f.thump = p->thump;
        f.tol_hp = 0.14f * u * z[MS_T_HPF] * kh; f.tol_lp = 0.14f * u * z[MS_T_LPF] * kl; f.temp = e->heat;
        ms_ota_set(&e->ota, &f);
        e->per_oct = 1.0f; e->cut_h_to = ms_ota_u(hh); e->cut_l_to = ms_ota_u(hl);
        e->eg_h = 2.368f * p->hpf_eg; e->eg_l = 2.368f * p->lpf_eg; e->mg_h = 2.368f * p->hpf_mg; e->mg_l = 2.368f * p->lpf_mg;
    } else {
        ms_k35_p f = ms_k35_default();
        f.mode = p->ms10 ? MS_K35_MS10 : p->mode; f.peak_h = p->hpf_reso; f.peak_l = p->lpf_reso; f.thump = p->thump; f.hiss = u;
        f.tol_slope_h = 1.0f + 0.045f * u * z[MS_T_HPF]; f.tol_slope_l = 1.0f + 0.045f * u * z[MS_T_LPF]; f.tol_cut_h = 0.03f * u * z[MS_T_TRIM]; f.tol_cut_l = 0.03f * u * z[MS_T_TRIM + 1];
        f.tol_peak_h = 1.0f + 0.02f * u * z[MS_T_KNEE]; f.tol_peak_l = 1.0f + 0.02f * u * z[MS_T_KNEE + 1]; f.temp = 27.0f + e->heat;
        ms_k35_set(&e->k35, &f);
        e->per_oct = MS_K35_VPO; e->cut_h_to = ms_k35_volts(MS_K35_KIND_HP, hh); e->cut_l_to = ms_k35_volts(p->ms10 ? MS_K35_KIND_MS10 : MS_K35_KIND_LP, hl);
        const float k = (p->ms10 ? 2.18f : 1.89f) * MS_K35_VPO;                             /* octaves per volt at EG2/EXT and MG/T.EXT, to volts at pin 1 */
        e->eg_h = k * p->hpf_eg; e->eg_l = k * p->lpf_eg; e->mg_h = k * p->hpf_mg; e->mg_l = k * p->lpf_mg;
    }
    e->notch = 4.0f * p->hpf_cut * e->per_oct;
    if (e->ready && later != e->was_later) {                                                  /* another board: its cutoffs have another unit, and it was not running */
        e->was_later = later; e->cut_h = e->cut_h_to; e->cut_l = e->cut_l_to; e->kt = p->key_track * e->per_oct; e->fade = 0.0f;
        if (later) { ms_ota_clear(&e->ota); ms_ota_p f; ms_ota_default(&f); f.mode = p->mode; f.peak_hp = p->hpf_reso; f.peak_lp = p->lpf_reso; f.thump = p->thump; f.temp = e->heat; ms_ota_set(&e->ota, &f); }
        else { ms_k35_control(&e->k35, e->cut_h, e->cut_l); ms_k35_reset(&e->k35); }
    }
    e->mw = depth * e->per_oct; e->kt_to = p->key_track * e->per_oct;
    e->depth_to = ms_clamp(p->mg_depth, 0.0f, 1.0f); e->depth_mw = p->mw_mg * 0.2f;

    ms_esp_p x = ms_esp_default();
    x.active = e->use_esp ? MS_ESP_USE_JACKS | (p->jack[MS_J_KBD] == 1 || p->jack[MS_J_TOTAL] == 2 || p->jack[MS_J_CV2] == 1 ? MS_ESP_USE_CV : 0) : 0;
    x.ms10 = p->ms10 && x.active; x.pitch_mode = p->esp_mode; x.trig_inv = p->esp_pol;
    x.level = 0.5f * p->esp_gain; x.lo_cut = p->esp_lo; x.hi_cut = p->esp_hi; x.threshold = p->esp_thr;
    /* CV OUT has 820 ohm behind it and the scale resistors in front: another scale moves the pitch by up to 18 cents, on the machine. Track and Quantized stay in tune */
    const float r1 = 800e3f / (float)(1 << p->v1_scale), r2 = 800e3f / (float)(1 << p->v2_scale);
    x.cv_load = p->jack[MS_J_KBD] != 1 || p->ms10 ? (p->jack[MS_J_KBD] == 1 ? r1 : r2) : (ms_engine_cv2(p) ? r1 : r1 * r2 / (r1 + r2));
    float un = ms_esp_unison(p->esp_mode == 3 ? 133333.0f : x.cv_load), cv = ms_clamp(p->esp_cv, 0.0f, 1.0f); x.cv_adjust = cv <= 0.5f ? 2.0f * cv * un : un + (2.0f * cv - 1.0f) * (1.0f - un);
    x.lag = powf(10.0f, p->esp_slew - 0.1f); x.env_atk = p->esp_atk; x.env_rel = p->esp_rel;
    x.tol_rc_lo = MS_F(MS_T_ESP, 0.05f); x.tol_pot_lo = MS_F(MS_T_ESP + 1, 0.1f); x.tol_rc_hi = MS_F(MS_T_ESP + 2, 0.05f); x.tol_pot_hi = MS_F(MS_T_ESP + 3, 0.1f);
    x.tol_avg = MS_F(MS_T_ESP + 4, 0.05f); x.tol_c1 = MS_F(MS_T_ESP + 5, 0.1f); x.tol_thr = MS_F(MS_T_ESP + 6, 0.025f); x.tol_c17 = MS_F(MS_T_ESP + 7, 0.05f);
#undef MS_F
    ms_esp_set(&e->esp, &x);

    if (!e->ready) {                                                                         /* first call: nothing to glide from */
        e->cut_h = e->cut_h_to; e->cut_l = e->cut_l_to; e->kt = e->kt_to; e->depth = e->depth_to; e->level = e->level_to; e->ready = 1; e->was_later = later;
        ms_k35_control(&e->k35, e->cut_h, e->cut_l); ms_k35_reset(&e->k35);
        ms_control_snap(&e->ctl);
    }
}

/* Not in the audio thread: fills the tables */
MS_COLD void ms_engine_init(ms_engine_t *e, const ms_patch_t *p) {
    memset(e, 0, sizeof *e);
    e->p = *p; e->fade = 1.0f; e->smooth = ms_coef(0.020f, MS_DT); e->vel = 1.0f; e->rng.s = p->unit | 1u;
    ms_engine_unit(e, p->unit);
    ms_keys_init(&e->keys); ms_pitch_init(&e->pitch); ms_control_init(&e->ctl); ms_audio_init(&e->audio, 0);
    ms_k35_init(&e->k35);
    { ms_ota_p f; ms_ota_default(&f); ms_ota_init(&e->ota, &f); }
    ms_esp_init(&e->esp);
    ms_engine_set(e);
}

/* Every state to rest; tables and knobs stay */
MS_COLD void ms_engine_reset(ms_engine_t *e) {
    ms_pitch_init(&e->pitch); ms_control_init(&e->ctl); ms_ota_clear(&e->ota); ms_k35_reset(&e->k35); ms_esp_restart(&e->esp);
    ms_audio_init(&e->audio, 0); memset(&e->down, 0, sizeof e->down); memset(&e->co, 0, sizeof e->co); memset(&e->eo, 0, sizeof e->eo);
    e->ready = 0; e->asleep = e->quiet = 0;
}

/* ------------------------------------------------------------------------------------------------ playing */
static inline void ms_engine_wake(ms_engine_t *e) { e->asleep = e->quiet = 0; }
static inline void ms_engine_note_on(ms_engine_t *e, int note, int vel) {
    /* the machine has no velocity: it scales the envelope voltage above the VCA's threshold. Same curve and floor as before, in dB */
    float v = 0.25f + 0.75f * sqrtf(ms_clamp((float)vel / 127.0f, 0.0f, 1.0f)), g = 1.0f - e->p.vel_amt * (1.0f - v);
    e->vel = powf(ms_clamp(g, 0.02f, 1.0f), 1.1f);
    ms_keys_on(&e->keys, note); ms_engine_wake(e);
}
static inline void ms_engine_note_off(ms_engine_t *e, int note) { ms_keys_off(&e->keys, note); }
static inline void ms_engine_trigger(ms_engine_t *e) { e->trig_btn = 2; e->trig_hold = 0; ms_engine_wake(e); }      /* the momentary switch in EXT TRIG IN */

static inline int ms_engine_contact(const ms_engine_t *e, int src, float wheel, int was) {   /* a source in a trigger jack: is the contact closed ? */
    float v = 0.0f;
    switch (src) {
        case 1: v = e->co.sh; break;                                                         /* S&H above 0 V */
        case 2: return e->eo.on != (e->p.esp_pol != 0);                                      /* ESP trigger */
        case 3: return wheel > (was ? 2.2f : 2.8f);
        case 4: v = e->audio.pink; break;
        case 5: return e->co.pulse < 2.5f;                                                   /* MG pulse: the machine triggers when it goes low */
        default: return 0;
    }
    return v > (was ? -0.1f : 0.1f);
}

/* EG1 TRIG IN and EXT TRIG IN. On the machine a plug takes the envelopes off the keyboard. Here a key still plays them, until the contact closes for the
 * first time during the note: from then on the contact alone drives them, as on the machine, and they repeat at its rate while the key is held */
MS_COLD void ms_engine_jacks(ms_engine_t *e, const int *j, float wheel, ms_control_in *ci) {
    const int was1 = e->gate1, was12 = e->gate12;
    e->gate1 = j[MS_J_TRIG1] ? ms_engine_contact(e, j[MS_J_TRIG1], wheel, was1) : 0; e->gate12 = j[MS_J_TRIG12] ? ms_engine_contact(e, j[MS_J_TRIG12], wheel, was12) : 0;
    if (e->keys.new_key || !e->keys.gate) e->over1 = e->over12 = 0;
    if (e->gate12 && !was12 && !e->over12 && e->keys.gate) { e->over12 = 1; ci->new_key = 1; }
    if (e->gate1 && !was1) e->over1 = 1;
    if (e->over12) ci->key = 0;
    ci->plug1 = e->over1 && e->keys.gate;
}

/* One 44.1 kHz sample. in: line-in, -1..1. ext: another audio source for EXT SIG IN, volts. wheel: 0..5 V */
static inline float ms_engine_tick(ms_engine_t *e, float in, float ext, float wheel) {
    const ms_patch_t *p = &e->p; const int *j = p->jack; ms_control_out *co = &e->co; ms_esp_out *eo = &e->eo;
    ms_keys_tick(&e->keys);
    if (e->use_esp) ms_esp_tick(&e->esp, in, eo);

    ms_control_in ci; memset(&ci, 0, sizeof ci);
    ci.key = e->keys.gate; ci.new_key = e->keys.new_key;
    if (MS_UNLIKELY(j[MS_J_TRIG1] | j[MS_J_TRIG12])) ms_engine_jacks(e, j, wheel, &ci); else e->gate1 = e->gate12 = e->over1 = e->over12 = 0;
    ci.gate1 = e->gate1; ci.gate12 = e->gate12;
    if (MS_UNLIKELY(e->trig_btn)) {                                                          /* closed until the decay has settled */
        if (e->trig_btn == 2) { e->trig_btn = 1; ci.new_key = 1; }
        ci.gate12 = 1;
        if (++e->trig_hold > 441 && ms_control_settled(&e->ctl)) e->trig_btn = 0;
    }
    ci.sh_in = e->audio.white; ci.sh_clock = 0.0f;
    ms_control_tick(&e->ctl, &ci, co);

    /* what the jacks carry, in volts */
    const float s = e->smooth;
    e->depth += s * (ms_min(e->depth_to + e->depth_mw * wheel, 1.0f) - e->depth);
    const float mg = co->tri * e->depth * 0.990f, sh = co->sh, pink = e->audio.pink;
    float total = mg, freq = co->eg_pitch * 0.993f, eg_h, eg_l;
    switch (j[MS_J_TOTAL]) { case 0: break; case 1: total = wheel; break; case 2: total = eo->cv; break; case 3: total = eo->env; break; case 4: total = sh; break;
        case 5: total = pink; break; case 6: total = co->eg1_rev; break; case 7: total = co->n25; break; default: total = 0.0f; }
    switch (j[MS_J_FREQ]) { case 0: break; case 1: freq = co->n24; break; case 2: freq = eo->env; break; case 3: freq = wheel; break; case 4: freq = sh; break;
        case 5: freq = pink; break; default: freq = 0.0f; }
    float env[2];
    for (int k = 0; k < 2; k++) switch (j[MS_J_HPF + k]) {                                   /* EXT CUTOFF FREQ: EG2 less its Sustain is what the machine has there */
        case 0: env[k] = p->ms10 ? co->n24 * 0.98f : co->eg1; break; case 1: env[k] = co->n24 * 0.98f; break; case 2: env[k] = eo->env; break; case 3: env[k] = wheel; break;
        case 4: env[k] = sh; break; case 5: env[k] = pink; break; case 7: env[k] = co->n23; break; default: env[k] = 0.0f; }
    eg_h = env[0]; eg_l = env[1];

    ms_pitch_in pi; pi.total = total; pi.freq = freq; pi.kbd = pi.cv2 = 0.0f; pi.silent = e->audio.shut;
    if (MS_UNLIKELY(j[MS_J_KBD])) switch (j[MS_J_KBD]) {                                     /* ESP CV is hertz per volt, as drawn. The others are Aphex's: octaves around middle C */
        case 1: pi.kbd = eo->cv; break; case 2: pi.kbd = MS_KBD_C4 * ms_exp2(0.4f * wheel); break; case 3: pi.kbd = MS_KBD_C4 * ms_exp2(0.8f * sh); break;
        case 4: pi.kbd = MS_KBD_C4 * (co->gate2 ? 2.0f : 1.0f); break; default: break; }
    if (MS_UNLIKELY(j[MS_J_CV2])) switch (j[MS_J_CV2]) {
        case 1: pi.cv2 = eo->cv; break; case 2: pi.cv2 = e->pitch.cv_out * ms_exp2(0.2f * wheel); break; case 3: pi.cv2 = e->pitch.cv_out * ms_exp2(0.4f * sh); break;
        case 4: pi.cv2 = e->pitch.cv_out * ms_exp2(0.4f * pink); break; default: break; }
    ms_pitch_control(&e->pitch, &e->keys, &pi);

    ms_audio_in ai; ai.env = co->n23; ai.vel = e->vel; ai.gain = 0.0f; ai.pwm = 0.0f;
    if (MS_UNLIKELY(j[MS_J_VCA])) switch (j[MS_J_VCA]) { case 1: ai.gain = wheel; break; case 2: ai.gain = eo->env; break; case 3: ai.gain = co->eg1; break; case 4: ai.gain = sh; break;
        case 5: ai.gain = pink; break; default: break; }
    if (MS_UNLIKELY(j[MS_J_PWM])) { float v = 0.0f; switch (j[MS_J_PWM]) { case 1: v = mg; break; case 2: v = (co->pulse - 2.48f) * e->depth; break; case 3: v = co->eg1 - 2.5f; break;
        case 4: v = co->n23 - 2.5f; break; case 5: v = sh; break; case 6: v = pink; break; case 7: v = eo->env - 2.5f; break; case 8: v = wheel - 2.5f; break; default: break; } ai.pwm = 0.65f * v; }
    if (MS_UNLIKELY(p->v1_pwm != 0.0f)) ai.pwm += p->v1_pwm * co->tri * e->depth * 0.86f;    /* +-0.4 of width at 1, as before */
    ms_audio_control(&e->audio, &ai);

    /* cutoffs */
    e->cut_h += s * (e->cut_h_to - e->cut_h); e->cut_l += s * (e->cut_l_to - e->cut_l); e->kt += s * (e->kt_to - e->kt);
    float kt = e->kt > 1e-4f ? e->kt * (ms_log2(e->pitch.cv_out) - MS_KT_LOG) : 0.0f, w = e->mw * wheel;
    float ch = e->cut_h + e->eg_h * eg_h + e->mg_h * total, cl = e->cut_l + e->eg_l * eg_l + e->mg_l * total + kt + w;

    /* the audio path, two samples at 88.2 kHz */
    if (MS_UNLIKELY(p->mode == 3 && !p->ms10))                                               /* notch: a true null with the high-pass two octaves up. HPF Cut moves it further, 0 to 4 octaves */
        ch = (p->rev ? ms_ota_u_notch(&e->ota, cl) : cl + 2.0f * e->per_oct) + e->notch + e->eg_h * eg_h + e->mg_h * (total * (p->hpf_mg != 0.0f));
    float x[2], y[2];
    for (int h = 0; h < 2; h++) {
        ms_pitch_core(&e->pitch, h);
        float v = ext;
        if (e->use_esp) {
            v += eo->amp[h] * (p->mix_esp + (j[MS_J_EXT] == 1 ? 1.0f : 0.0f)) * p->esp_mix;
            if (MS_UNLIKELY(j[MS_J_EXT] == 8)) v += eo->filter * p->esp_mix;                 /* FILTER OUT */
        }
        if (MS_UNLIKELY(j[MS_J_EXT] == 2)) v += e->audio.white;
        if (MS_UNLIKELY(p->ms10)) v = j[MS_J_EXT] == 1 && e->use_esp ? eo->pin3[h] * p->esp_mix : v * (47.0f / 4747.0f);    /* R56, R59 */
        x[h] = ms_audio_mix(&e->audio, &e->pitch.v[0], &e->pitch.v[1], v);
    }
    if (MS_UNLIKELY(j[MS_J_EXT] == 3)) { x[0] = ms_clamp(1.5f * x[0], -MS_RAIL, MS_RAIL); x[1] = ms_clamp(1.5f * x[1], -MS_RAIL, MS_RAIL); }      /* the mixer in its own input */
    if (p->rev && !p->ms10) ms_ota_tick(&e->ota, x, ch, cl, y);
    else { ms_k35_control(&e->k35, ch, cl); y[0] = ms_k35_tick(&e->k35, x[0]); y[1] = ms_k35_tick(&e->k35, x[1]); }
    if (MS_UNLIKELY(e->fade < 1.0f)) { e->fade = ms_min(e->fade + 1.0f / 441.0f, 1.0f); y[0] *= e->fade; y[1] *= e->fade; }
    y[0] = ms_audio_out(&e->audio, ms_audio_vca(&e->audio, y[0])); y[1] = ms_audio_out(&e->audio, ms_audio_vca(&e->audio, y[1]));
    e->level += s * (e->level_to - e->level);
    return ms_hb_down(&e->down, e->level * y[0], e->level * y[1]);                           /* before the decimator, whose memory must not change unit */
}

/* Slow walk of the room and of the two pairs: new targets every few seconds, approached in 4 s. Once per block */
static inline void ms_engine_walk(ms_engine_t *e) {
    const float a = 0.0007f, d = ms_clamp(e->p.drift, 0.0f, 1.0f);
    if (--e->heat_n <= 0) {
        e->heat_n = 1700 + (int)(ms_rand(&e->rng) % 5200u);                                  /* 5 to 20 s */
        e->heat_to = 1.5f * d * ms_gauss(&e->rng); e->walk1_to = 2.5f * d * ms_gauss(&e->rng); e->walk2_to = 2.5f * d * ms_gauss(&e->rng);
    }
    e->heat += a * (e->heat_to - e->heat); e->walk1 += 2.0f * a * (e->walk1_to - e->walk1); e->walk2 += 2.0f * a * (e->walk2_to - e->walk2);
}

/* A block. `in` may be 0. `ext`: volts for EXT SIG IN, may be 0. Returns 1 when something may have sounded, 0 when the machine sleeps */
static inline int ms_engine_render(ms_engine_t *e, const ms_patch_t *p, const float *in, const float *ext, float wheel, float bend, float *out, int frames) {
    ms_patch_t hold;
    if (MS_UNLIKELY((p->rev != e->p.rev || p->ms10 != e->p.ms10) && !e->asleep && !e->duck)) { e->duck = 1; hold = e->p; p = &hold; }      /* another board: one block to fade out, then the change, then three to come back */
    else if (MS_UNLIKELY(e->duck)) e->duck++;
    int turn = memcmp(&e->p, p, sizeof *p) != 0;
    if (turn) { if (p->unit != e->p.unit) ms_engine_unit(e, p->unit); if (memcmp(&e->p.jack, &p->jack, sizeof p->jack) || p->mix_esp != e->p.mix_esp) ms_engine_wake(e); e->p = *p; }
    ms_engine_walk(e);
    if (turn || fabsf(e->heat - e->heat_set) > 0.04f) { e->bend = bend; e->heat_set = e->heat; ms_engine_set(e); }         /* the filters and the VCA follow the room by steps of 1 cent */
    else if (bend != e->bend || (e->p.drift > 0.0f && (e->heat_n & 31) == 0)) { e->bend = bend; ms_engine_set_pitch(e); }
    if (e->audio.todo) ms_audio_build(&e->audio, 4);

    /* asleep: keys or a contact wake it. The oscillators stop, which nobody can hear */
    if (e->asleep && !e->keys.n && !e->trig_btn) {
        memset(out, 0, sizeof(float) * (size_t)frames); return 0;
    }
    e->asleep = 0;
    for (int i = 0; i < frames; i++) out[i] = ms_engine_tick(e, in ? in[i] : 0.0f, ext ? ext[i] : 0.0f, wheel);

    if (MS_UNLIKELY(ms_bad(out[frames - 1]) || ms_bad(out[0]))) {                             /* cannot happen; if it does, one silent block instead of a dead synth */
        ms_patch_t keep = e->p; ms_engine_reset(e); e->p = keep; ms_engine_set(e); memset(out, 0, sizeof(float) * (size_t)frames);
    }
    if (MS_UNLIKELY(e->duck)) {
        const float n = 1.0f / (float)frames;
        for (int i = 0; i < frames; i++) { float g = e->duck == 1 ? 1.0f - (float)(i + 1) * n : ((float)(e->duck - 2) + (float)i * n) * (1.0f / 3.0f); out[i] *= g * g * (3.0f - 2.0f * g); }
        if (e->duck >= 4) e->duck = 0;
    }
    const int *j = e->p.jack;
    int still = e->co.rest && !e->trig_btn && ms_audio_rest(&e->audio) && !j[MS_J_VCA] && !j[MS_J_TRIG1] && !j[MS_J_TRIG12];
    e->quiet = still ? e->quiet + 1 : 0;
    if (e->quiet > 64) e->asleep = 1;                                                        /* 0.2 s */
    return 1;
}

#endif
