/* ms_common.h - shared base of the MS-10 / MS-20 circuit model.
 * Author: Filliformes. License: MIT.
 *
 * The engine runs in volts: 1.0f is 1 V at the node drawn in the Korg service manuals. Recipes with every part value:
 * docs/circuits/<section>.md. Control paths run per sample at 44.1 kHz, the audio path at 88.2 kHz.
 * No allocation, no locks, no libm in the per-sample paths. */
#ifndef MS_COMMON_H
#define MS_COMMON_H

#include <math.h>
#include <stdint.h>
#include <string.h>

#define MS_FS     44100.0f          /* host and control rate */
#define MS_FS2    88200.0f          /* audio path */
#define MS_DT     (1.0f / MS_FS)
#define MS_DT2    (1.0f / MS_FS2)
#define MS_VT     0.02585f          /* thermal voltage, 27 C */
#define MS_VCC    15.0f
#define MS_VEE   (-15.0f)
#define MS_RAIL   13.5f             /* where a 4558 stops on +-15 V */
#define MS_TINY   1e-20f

#define MS_LIKELY(x)   __builtin_expect(!!(x), 1)
#define MS_UNLIKELY(x) __builtin_expect(!!(x), 0)

static inline float ms_clamp(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
static inline float ms_min(float a, float b) { return a < b ? a : b; }
static inline float ms_max(float a, float b) { return a > b ? a : b; }

/* survives -ffast-math: looks at the bits */
static inline int ms_bad(float x) {
    union { float f; uint32_t u; } v; v.f = x;
    return (v.u & 0x7f800000u) == 0x7f800000u;
}

/* 2^x, relative error 2.3e-7 + rounding. x is held in [-126, 126]. */
static inline float ms_exp2(float x) {
    x = ms_clamp(x, -126.0f, 126.0f);
    union { float f; int32_t i; } v;
    int32_t n = (int32_t)x; n -= (x < (float)n);
    float f = x - (float)n;
    float p = 1.0f + f * (0.693154729f + f * (0.240146534f + f * (0.0558359004f + f * (0.00898729849f + f * 0.00187537251f))));
    v.i = (n + 127) << 23;
    return p * v.f;
}
static inline float ms_exp(float x) { return ms_exp2(x * 1.44269504f); }

/* log2, absolute error under 1e-5 : for control paths */
static inline float ms_log2(float x) {
    union { float f; int32_t i; } v; v.f = x > 1e-30f ? x : 1e-30f;
    int32_t e = ((v.i >> 23) & 255) - 127;
    v.i = (v.i & 0x007fffff) | 0x3f800000;
    float m = v.f; if (m > 1.41421356f) { m *= 0.5f; e++; }
    float t = (m - 1.0f) / (m + 1.0f), t2 = t * t;
    return (float)e + t * (2.88539129f + t2 * (0.961470632f + t2 * (0.59897888f)));
}
static inline float ms_ln(float x) { return ms_log2(x) * 0.693147181f; }

static inline float ms_tanh(float x) {          /* exact to the exponential above, no early clipping, no overshoot */
    x = ms_clamp(x, -9.0f, 9.0f);
    float e = ms_exp2(x * 2.88539008f);
    return (e - 1.0f) / (e + 1.0f);
}
/* tanh(x)/x : the secant slope of a differential pair */
static inline float ms_tanhc(float x) {
    float a = x * x;
    return a < 1e-3f ? 1.0f - a * (1.0f / 3.0f) : ms_tanh(x) / x;
}

/* Op-amp output on +-15 V: straight up to `lin`, then a short bend into `lim`. Odd, monotonic, C1. */
static inline float ms_rail(float v, float lin, float lim) {
    float a = fabsf(v); if (MS_LIKELY(a <= lin)) return v;
    float w = lim - lin, d = a - lin, y = lin + w * d / (w + d);
    return v < 0.0f ? -y : y;
}

/* One-pole coefficient for a time constant in seconds */
static inline float ms_coef(float tau, float dt) { return tau <= 0.0f ? 1.0f : 1.0f - expf(-dt / tau); }

/* Panel pots: share of the track under the wiper for a travel x in 0..1. B is linear; A (audio) is two straight lines, 1/6 at half
 * travel; C is A turned round. */
static inline float ms_pot_a(float x) { x = ms_clamp(x, 0.0f, 1.0f); return x < 0.6f ? x * (1.0f / 3.0f) : 0.2f + 2.0f * (x - 0.6f); }
static inline float ms_pot_a_inv(float w) { w = ms_clamp(w, 0.0f, 1.0f); return w < 0.2f ? 3.0f * w : 0.6f + 0.5f * (w - 0.2f); }
static inline float ms_pot_c(float x) { return 1.0f - ms_pot_a(1.0f - x); }

/* Noise: xorshift, white in -1..1 */
typedef struct { uint32_t s; } ms_rng_t;
static inline uint32_t ms_rand(ms_rng_t *r) { uint32_t x = r->s ? r->s : 0x9E3779B9u; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return r->s = x; }
static inline float ms_white(ms_rng_t *r) { return (float)(int32_t)ms_rand(r) * 4.6566129e-10f; }
/* close to Gaussian, rms 1 */
static inline float ms_gauss(ms_rng_t *r) {
    float a = ms_white(r) + ms_white(r) + ms_white(r);
    return a;                                    /* sum of three uniforms of variance 1/3 */
}

/* What a saw core tells the waveshapers about one 88.2 kHz sample. The real ramp FALLS from `top` by `pp` volts, then jumps back up.
 * Comparators and folds are placed on this straight ramp, at their own exact time, never on the smoothed saw. */
typedef struct {
    float ph;     /* share of the ramp already fallen at the START of the sample, 0..1 (0 = just reset, at the top) */
    float dph;    /* how much of the ramp this sample covers if nothing resets it */
    float tr;     /* instant of the reset (own or by sync) inside the sample, 0..1; 2 = no reset in this sample */
    float ph_tr;  /* share fallen just before that reset (1 for its own reset, less for a sync reset); 0 when there is none */
    float top;    /* volts at the top of the ramp, minus the sag of the coupling capacitor (C1, C12) */
    float pp;     /* height of the ramp in volts */
    float saw;    /* finished band-limited saw at node 10 or 11, volts; its latency is given by the pitch section */
} ms_ramp_t;

/* 88.2 -> 44.1 kHz. Two paths of all-passes (elliptic half-band, 7 coefficients): flat to 19.5 kHz, -79 dB from 24.6 kHz. */
#define MS_HB_N 7
static const float ms_hb_c[MS_HB_N] = { 0.061330312f, 0.218286916f, 0.412658581f, 0.59520163f, 0.744016175f, 0.859695844f, 0.954705465f };
typedef struct { float x[MS_HB_N], y[MS_HB_N]; } ms_hb_t;
static inline float ms_hb_down(ms_hb_t *h, float first, float second) {
    /* `second` is the newer sample: it goes through the undelayed path */
    float in[2]; in[0] = second + MS_TINY; in[1] = first + MS_TINY;
    for (int i = 0; i < MS_HB_N; i++) {
        float *v = &in[i & 1], u = *v;
        float o = h->x[i] + ms_hb_c[i] * (u - h->y[i]);
        h->x[i] = u; h->y[i] = o; *v = o;
    }
    return 0.5f * (in[0] + in[1]);
}
/* 44.1 -> 88.2 kHz, the same filter turned round */
static inline void ms_hb_up(ms_hb_t *h, float x, float *first, float *second) {
    float in[2]; in[0] = in[1] = x + MS_TINY;
    for (int i = 0; i < MS_HB_N; i++) {
        float *v = &in[i & 1], u = *v;
        float o = h->x[i] + ms_hb_c[i] * (u - h->y[i]);
        h->x[i] = u; h->y[i] = o; *v = o;
    }
    *first = in[0]; *second = in[1];
}

#endif
