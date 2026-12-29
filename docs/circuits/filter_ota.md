# The later filters: board KLM-307, two LM13600 (Aphex "REV.2 OTA")

One section of the MS-20 study for Aphex: high-pass and low-pass of the later MS-20, from the mixer output (node 13) to the low-pass output (node 18).
Reference numbers: `tools/circuits/filter_ota_sim.py` (labels V, A, S, D, E, L, M below are its output lines; about 60 s, or name groups: `cv ac osc drive err alias misc`).

Tags: [read] on a drawing, [derived] computed from drawn values, [sim] device-level simulation, [claimed] a third party, [unsure].

**Limit of the evidence.** No real unit was measured. The recipe is compared with a simulation of the drawing, so "recipe against circuit" proves the simplification, not the machine.
One thing agrees with the machine without being fitted: with every trimmer in its middle and the drawn values, CUTOFF at 5 gives **495 Hz**. The service manual asks for 500 Hz there.

## 1. Sources

| Source | Used for |
|---|---|
| **Korg drawing of the KLM-307**, `machines.hyperreal.org/manufacturers/Korg/MS-synths/schematics/KLM-307.GIF` (viewed, 3247 x 2083, crisp) | **both** filters, the VCA, and every joint with the main board. It settles what the study leaves open |
| **Korg drawing "KLM-127 (new production)"**, same folder, `KLM-127.GIF` | the main board that goes with it. The mixer output runs straight to the KLM-307 |
| T. Stinchcombe, *A Study of the Korg MS10 & MS20 Filters*, 2006 / 2009, pages 5 to 12, 30 to 40 | the low-pass redrawn, transfer functions, the 6 dB high-pass |
| MS-20 service manual, PDF page 10 | both filters are set to 500 Hz, singing, CUTOFF 5, PEAK 10. Old production (KORG35) |
| R. Schmitz, `schmitzbits.de/ms20.html` | says the same of the high-pass: signal into the foot of the second capacitor, high-pass before low-pass |
| Photograph of a KLM-307A, `matrixsynth.com`, 2006-09 | LM13600N, 4558DV. Resistor colours are not readable |
| TI product text of the LM13700 | the LM13600's buffer input current, so its output level, moves with Iabc [claimed] |

The MS-10 never had this board as far as any source says: it only exists for the MS-20.

## 2. Facts

| Fact | Value | Tag |
|---|---|---|
| Input of the high-pass | node 13 **direct** into the foot of C2. No 20k / 47 ohm divider any more | [read] |
| Levels | everything runs near unity: node 13, 14 and 18 all carry about 1 V. The KORG35 filters run at 0.115 and 0.14 V per volt | [derived] |
| Between the filters | C11 33 uF, then R19 10k. No attenuator | [read] |
| Sign | high-pass keeps the sign, low-pass inverts | [derived] |
| Linearising diodes of the LM13600 (pins 2 and 15) | not drawn: **left open**, so the pair is a plain tanh | [read] |
| Pair's knee, seen from the 10k side | 2.45 V (low-pass, first stage), 2.40 V (the three others) | [derived] |
| Slopes | low-pass 12 dB per octave, high-pass **6** | [derived] A4 |
| High-pass | s(s + w) / (s² + (2 - K) w s + w²) | [derived] |
| Low-pass | -w² / (s² + (1.98 - K) w s + w²) | [derived] |
| K at PEAK 10, trimmer in the middle | 2.21 | [derived] A1 |
| Starts to sing at PEAK | 8.8 (low-pass), 8.9 (high-pass) | [derived] A2 |
| Singing level, PEAK 10 | **±1.02 V** at node 18, ±1.00 V at node 14 | [sim] S1 |
| Pitch when it sings | 14 cents under the pole at the threshold, **126 cents** under at PEAK 10 | [sim] S1 |
| **One-sided limit** (the follower cannot sink) | node 18: **-2.6 to -2.8 V** (PEAK 0 to 10), first stage -5.07 V; positive side about +13 V | [derived] |
| Cutoff law | 2.37 octaves per volt at EG2 and T.EXT | [derived] V3 |
| CUTOFF knob 0 to 10 | 28 Hz to 22 kHz | [derived] V2 |
| Floor, ceiling | 20.3 Hz (R37 alone), 25.6 kHz | [derived] V5 |

## 3. Inventory

M = modelled, L = lumped in a constant, N = none, with the number that proves it.

### 3.1 High-pass (left half of the KLM-307)

| Part | Value | Job | Verdict |
|---|---|---|---|
| IC1 (13 to 16, 1 to 5) | LM13600 | two transconductance amplifiers | M tanh, `g` |
| IC1 (7 to 10) | same chip | Darlington followers | M `ota_follow` |
| R1, R2 | 220 | feet of the first pair. R1's side has no signal: the "main input" is grounded | L `K2` = 0.02153 |
| R3, R8 | 10k | feedback of each stage | L `K2` |
| R5, R6, R7 | 10k, 220, 220 | input of the second pair | L `K2` |
| C1, C2 | 2.2 nF | integrators. C1's foot on the resonance amplifier, **C2's foot is the signal input** | M states q1, q2 |
| R4 | 4.7k | pull-down of follower 1: limit -7.8 V | M `yc1` (never reached) |
| R9 | printed "47K" | pull-down of follower 2 | M `yc2`, **read as 4.7k** [unsure], section 9 no. 1 |
| C11 | 33 uF | coupling, 0.8 Hz | M `vc` |
| R10, VR PEAK 10k B, 2.2k | 8.2k | resonance knob, on the main board | M `pk` |
| IC2 (1 to 3), R11, R12, VR1 | 4558, 10k, 2.2k + 2.2k | resonance amplifier, gain 3.3 to 5.5 | M table; bandwidth in `warp` |
| D1 to D6 | two strings of three | limiter | M table |
| Q1 (2SA798F), IC2 (5 to 7), R13 to R18, C3 | 2.2k, 4.7k, 2.2k, 470k, 8.2k, 10M, 1 nF | converter, same as the low-pass | M table |
| D7 | | keeps the emitters above -0.6 V when the op-amp starts or slams down | N: never conducts, emitters sit at +0.5 to +0.7 V |

### 3.2 Low-pass (right half)

| Part | Value | Job | Verdict |
|---|---|---|---|
| IC3 | LM13600 | as above | M |
| R19, R21, R22 | 10k, 220, 10k | input and feedback on the same pin: two 10k load the 220 | L `K1` = 0.02107, 2 % less than `K2`: the two poles are 37 cents apart |
| R20 | 220 | balances the bias current | N: at 0.87 mA the pair draws 2 uA each side, 0.4 mV, cancelled |
| R24 to R27 | 10k, 220, 220, 10k | second pair | L `K2` |
| C4, C5 | 2.2 nF | C4's foot on the resonance amplifier, C5's on ground | M |
| R23, R28 | 10k | pull-downs | M `yc1` -5.07 V, `yc2` |
| C7 | 33 uF | coupling, 1.8 Hz (R38 loads it) | M `vc` |
| R29, PEAK, 2.2k | 8.2k, 10k B | resonance knob | M `pk` |
| IC4 (1 to 3), R30, R31, VR2, D8 to D13 | 4558, 10k, 2.2k, 2.2k | resonance amplifier | M table |
| Q2 (2SA798F), IC4 (5 to 7) | | converter | M table |
| R32, R34 | 2.2k | base feet. **R32 carries Q2's base current: it bends the top of the scale** | M |
| R33 | 4.7k | emitter supply, 2.7 mA at most | M ceiling |
| R35 | 470k | reference 31.9 uA | M |
| R36 | printed "3.2K", 8.2k in the study | collector resistor: sets the ceiling | M 8.2k [unsure], no. 2 |
| R37 | 10M | leaks 1.37 uA into the two bias pins: **sets the floor** | M |
| C6 | 1 nF | loop capacitor of the converter | N: lag 10 us at 500 Hz, 55 us at 5 kHz, upward slew 96 kHz of cutoff per ms (V10). Matters only for audio-rate modulation of an open filter |
| D14 | | as D7 | N |

### 3.3 The VCA is on this board too

R38 3.3k, R39 220, Q3 and Q4 (two selected 2SC945), R40 100k, C8 10 uF, IC5, R41 100k, **C9 4.7 nF in series with R42 100k across R41**, C10 10 uF, R43 1k, D15, R44 330k / R45 240k (one is cut, by
transistor grade), R47 100k [unsure, "47K" is also written there], R48 1M. Modelled in `audio.md`, 5.11: the divider is 1/16 instead of 1/38, so the transistors see about 17 times the
early machine's signal, and C9 with R42 is a shelf: **+6 dB of bass** below 169 Hz, gone above 339 Hz [derived]. Node 18 goes into it unscaled, in volts;
it is a symmetric soft limiter, and the loudness match between the two revisions is one factor after it. In this file it only counts as the load R38 + R39 = 3.52k on node 18.

### 3.4 What the main board keeps and loses [read, from the two new drawings]

| Stays, on the KLM-127 | Gone from the KLM-127 |
|---|---|
| The four CV pots per filter and FC ADJ (1M). Their resistors change: **cutoff 470k to 270k, T.EXT and EG2 100k to 47k** | KORG35 IC9 and IC10 with C15, C26, C28, C29, R103, R105, R107, R111 to R113, R115, C27, C30 |
| Both PEAK pots with their 2.2k | the forward amplifiers and their diodes (R99, R106, C16, D9, D10; R116, R117, C31, D20, D21) |
| EXT CUTOFF jacks, EG2 (node 24), T.EXT follower | the cutoff amplifiers IC12, R93 to R98: **the pots now sum in 2.2k at the transistor's base** |
| The mixer up to node 13 | dividers R100 / R104 and R108 / R109; C14, C32 (now C11, C7); the VCA |

## 4. Stage map and volts

`x` = node 13. One VCO saw at 10 is ±0.97 V, two are ±1.94 V, white noise ±2.45 V (`audio.md`). The tests use 0.93, 1.87 and 6 V.

| Stage | Equation | Volts, one saw | Where it stops being clean |
|---|---|---|---|
| HP 1 | q1' = -w T(y1), y1 = q1 + F(y2) | y1 up to ±1.5 V when singing | 2.4 V, tanh |
| HP 2 | q2' = w T(y1 - y2), y2 = q2 + x (node 14) | -1.7 / +0.2 V at 1 kHz: a saw's jump passes whole | sink limit -6.3 to -6.9 V |
| LP 1 | q1' = -w1 T(x + y1), y1 = q1 + F(y2) | ±0.9 V | 2.45 V tanh, sink limit -5.07 V |
| LP 2 | q2' = w2 T(y1 - y2), y2 = q2 (node 18) | -0.9 / +0.8 V | sink limit -2.6 to -2.8 V |
| Resonance amplifier | F = v + d(v), v = pk y2; d/10k + 2 Is sinh(d / 3nVT) = v/3.3k | ±1.9 V when singing | d bends from 0.8 V, stays near 1.4 to 1.7 V |

q = voltage of an integrator capacitor less the rest drop of its follower (two junctions, about 1.25 V). w = Iabc k / (2 VT C). Every capacitor current is explicit once the capacitor voltages are known:
no loop to solve, which is why the reference is plain Runge-Kutta.

**What each nonlinearity does**

1. **Diode strings, in the feedback only.** Past d = 1.4 V the amplifier's gain falls from 4 toward 1. They set the singing level. Diode spread hardly matters: d follows ln(i).
2. **The pairs** saturate on the *difference* across a stage. Far under the cutoff that difference is small: a passband sine of 0.93 V has H3 at -97 dB (D1). At the cutoff -56 dB, and a loud signal
   slows the filter down: this is where the 126 cents come from.
3. **The followers.** Each can only push. R28 pulls 1.5 mA into 2 k of load, so node 18 stops at -2.6 to -2.8 V. **The capacitor does not stop**: it runs on toward -15 V, and must climb back before
   the output moves. 200 Hz square, cutoff 1 kHz, time to return through zero: 0.29 ms at 1 V, 0.36 at 2.5 V, **1.24 ms at 4 V, 2.0 ms at 8 V** (M2). A loud wave is not only cut, its lower half gets longer.
   A 6 V sine has H2 at -9 dB. So the later filter does make even harmonics, but only when driven past 2.8 V: stock levels stay under, except noise, or two VCOs with an external signal.
4. **The follower's junctions.** The rest drop follows Iabc by 18 mV per octave, so a cutoff step moves the output before any signal: 100 Hz to 3 kHz gives -74 mV (PEAK 3) to -120 mV (PEAK 8), 18 to
   22 dB under a saw (M1). A tick under a sample-and-hold or a square MG. Its current also bends the follower: H2 at -56 dB in a singing low-pass.

**PEAK pot.** The 2.2k from the top to the wiper makes it fast at first, then flat. K at 0, 1, 2 .. 10: 0, 0.37, 0.68, 0.94, 1.17, 1.37, 1.55, 1.71, 1.87, 2.03, 2.21.
Peak of the low-pass at PEAK 5, 7, 8.5: +4.5, +11, +26 dB; high-pass +7, +13.5, +27 dB (A4, same within 0.7 dB from 100 Hz to 10 kHz).
Trimmers VR1, VR2: with 0 ohm it sings from 5.4 at ±1.32 V, with 1.45k from 9.7 at ±0.84 V, with 2.2k never (A2, M5). They must have been set by ear.

**Cutoff, Hz, knob 0 to 10** (V2): 28, 39, 66, 127, 257, 537, 1142, 2462, 5348, 11509, 22489. These are the quiet filter's poles; singing at PEAK 10 it is 500 Hz at knob 5.
The top bends by base current in R32 (-0.13 octave at 3 kHz, -0.3 at 9 kHz) and stops when Q2 saturates.

**Temperature**, +10 K at knob 1, 3, 5, 7, 9: +33, +14, -62, -145, -205 cents. Nothing compensates it. **Unit to unit** after FC ADJ: 170 cents rms at knob 2 and 8, 4 % rms on EG and MG depth (V7, V8).

**Noise** at node 18: 11 to 20 uV rms, PEAK 0; 33 to 54 uV at PEAK 7: about -90 dB under one saw [derived, ±3 dB] (M3).

## 5. Early or late: what a listener hears

KORG35 column: measured here, same signals, on the working model of the reader of that section (2026-12-29). `filter_k35.md` wins if it differs.

| | KORG35 | KLM-307 |
|---|---|---|
| Passband sine, one VCO's level, H3 | **-37 dB** | **-97 dB** |
| same, two VCOs | -24 dB, 1.5 dB squashed | -78 dB, not squashed |
| Even harmonics at that level | H2 -40 dB, everywhere | H2 -72 dB |
| Driven to 6 V | soft on both sides, -7 dB: levels off | hard on one side at -2.8 V, and sticks |
| Starts to sing at PEAK | between 7 and 8 | 8.8 |
| Resonance at PEAK 5, at the cutoff, small signal | +9.6 dB over the passband | +4 dB |
| Singing against one saw | +5 dB louder than the saw | +0.8 dB |
| Singing, + against - | 0.235 / 0.261 V, 10 % lopsided | equal within 0.5 % |
| Pitch fall from the threshold to PEAK 10 | 70 cents | 112 cents |
| Noise under one saw, low-pass open | about -57 dB [derived: two amplifiers of 49 and 58 times on millivolts] | about -90 dB |

In one line: the early one colours everything at all levels; the late one is a clean filter with a rounded resonance, until it is pushed over 2.8 V, and then it breaks on one side.

## 6. Recipe

Rate **88.2 kHz**, both filters. States in volts. Method: implicit midpoint (equal to the trapezoid on small signals), Newton on the two capacitor voltages, started from the last step's movement.
**One Newton step when g <= 0.18 (5 kHz), two above.** This fixed count is enough: a third changes nothing (0.1 cent).

### 6.1 Once

```c
/* resonance amplifier + diode strings: d(v) for v = 0 .. 3.2 V, 513 points. Offline or at start-up, doubles. */
for (int n = 0; n <= 512; n++) {
    double v = n / 160.0, i = v / 3300.0, nv = 3 * 1.752 * 0.02585, Is = 2.52e-9;
    double d = fmin(nv * asinh(i / (2 * Is)), i * 1e4);
    for (int k = 0; k < 25; k++)
        d -= (d / 1e4 + 2 * Is * sinh(d / nv) - i) / (1 / 1e4 + 2 * Is * cosh(d / nv) / nv);
    ota_vd[n] = (float)d;
}
```
Check: d(0.1, 0.3, 0.5, 1, 2, 3.2 V) = 0.3028, 0.8913, 1.2555, 1.4968, 1.6406, 1.7208.

**Cutoff table**, index U = octaves at Q2's base, **-12** to +9, 32 cells per octave, linear reading (0.1 cent). (An earlier version stopped at -9: there Q2 still gives 60 nA and the floor comes out at 21.3 Hz, not 20.3.)
It comes out of the inverse, without iteration: walk ic from 7 nA to 5 mA,
```
U    = log2(ic / 31.9e-6) + (ic - 31.9e-6) * (2200/350 + 1) / 0.017918
ic'  = ic * 1.740e-3 / (ic^8 + 1.740e-3^8)^(1/8)          Q2 saturates
Iabc = (ic' + 1.365e-6) / 2                               R37: the floor
fc   = 29.8e6 * Iabc / (1 + 16.5 * Iabc)                  Hz
f'   = fc * (1 - fc/830e3 - 0.0081 * (fc/1e4)^2)          4558 bandwidth, and the bilinear pull on a singing filter
g    = tan(pi * min(f', 24e3) / 88200)
v0   = 0.02585 * ln(Iabc + 7.5e-6)                        low-pass; 16e-6 for the high-pass
```

### 6.2 Per block (or while PEAK moves)

`a` = PEAK, 0 to 1.
```
up = (1-a)*10k;  p = up*2.2k/(up+2.2k);  Rc = 8.2k + p + a*10k;  pk = a*10k/Rc;  pt = 160*pk
                     low-pass                                    high-pass
Gac                  1/3520 + 1/Rc                               1/10213 + 1/Rc
G2                   1/10k + 1/10220 + Gac                       1/4.7k + 1/10220 + Gac
yc2                  -1.5e-3 / G2                                -3.191e-3 / G2
yc1                  -5.072                                      -7.813
gg = Gac/G2;  kc = Gac / (33e-6 * 88200)
A = 0.02585 * (1 + e/(Iabc + e)),  e = 7.5e-6 (low-pass), 16e-6 (high-pass)        Iabc of this block
a1 = 1/(1 - A/yc1);  b1 = a1^3 * A / (2 yc1^2);     a2, b2 the same with yc2
```

### 6.3 Per sample (compiled and run: section 7)

```c
#define OTA_VS1 2.4534f            /* 2 VT / 0.021073 : low-pass, first pair */
#define OTA_VS2 2.4017f            /* 2 VT / 0.021526 : the other three      */
#define OTA_TN  512
#define OTA_TS  160.0f
typedef struct { float q1, q2, d1, d2, xp, vc, v0; } ota_state;                /* zero = silent */
typedef struct { float pk, pt, kc, gg, yc1, yc2, a1, b1, a2, b2; } ota_coef;

static inline float ota_tanh(float x, float *s) {                              /* within 0.0013 of tanh */
    x = x < -3.6f ? -3.6f : (x > 3.6f ? 3.6f : x);
    float x2 = x * x;
    float t = x * (945.0f + x2 * (105.0f + x2)) / (945.0f + x2 * (420.0f + 15.0f * x2));
    *s = 1.0f - t * t;
    return t;
}
static inline float ota_follow(float n, float yc, float a, float b, float *s) { /* emitter follower: bends, cannot sink */
    float bn = b * n, y = n * (a + bn);
    if (y > yc) { *s = a + 2.0f * bn; return y; }
    *s = 0.0f; return yc;
}
static inline float ota_reso(float w, const ota_coef *k, float *s) {           /* node after C7/C11 -> foot of C1/C4 */
    float v = k->pk * w, u = fabsf(v) * OTA_TS;
    int i = (int)u; if (i > OTA_TN - 1) i = OTA_TN - 1;                        /* last cell also extrapolates */
    float t0 = ota_vd[i], dv = ota_vd[i + 1] - t0, r = t0 + (u - (float)i) * dv;
    *s = k->pk + k->pt * dv;
    return v + (v < 0.0f ? -r : r);
}
static inline float ota_clip(float q) { return q < -15.65f ? -15.65f : (q > 12.9f ? 12.9f : q); }  /* OTA output swing */

/* when g changes, before the tick: the followers' rest drop moves, the capacitors do not */
static inline void ota_shift(ota_state *z, float v0) { float d = v0 - z->v0; z->v0 = v0; z->q1 -= d; z->q2 -= d; }

/* node 14 -> node 18 (inverts). steps = g > 0.18f ? 2 : 1 */
static inline float ota_lp(ota_state *z, float x, float g, const ota_coef *k, int steps) {
    const float g1 = g * 0.98940f, g2 = g * 1.01071f, q1 = z->q1, q2 = z->q2, vc = z->vc;
    const float xm = 0.5f * (x + z->xp), yc2 = k->yc2 + k->gg * vc;
    float m1 = q1 + z->d1, m2 = q2 + z->d2, s;
    z->xp = x;
    do {
        float b1, b2, h, t1, t2;
        float y2 = ota_follow(m2, yc2, k->a2, k->b2, &b2);
        float f  = ota_reso(y2 - vc, k, &h);
        float y1 = ota_follow(m1 + f, k->yc1, k->a1, k->b1, &b1);
        float i1 = OTA_VS1 * ota_tanh((xm + y1) * (1.0f / OTA_VS1), &t1);
        float i2 = OTA_VS2 * ota_tanh((y1 - y2) * (1.0f / OTA_VS2), &t2);
        float r1 = q1 - m1 - g1 * i1, r2 = q2 - m2 + g2 * i2;
        float a = g1 * t1 * b1, e = g2 * t2;
        h *= b2;
        float j11 = 1.0f + a, j12 = a * h, j21 = e * b1, j22 = 1.0f + e * (b2 - b1 * h);
        float det = j11 * j22 + j12 * j21, inv = 1.0f / (det > 0.25f ? det : 0.25f);
        m1 += (r1 * j22 - j12 * r2) * inv;
        m2 += (j11 * r2 + j21 * r1) * inv;
    } while (--steps);
    z->d1 = m1 - q1; z->d2 = m2 - q2;
    z->q1 = ota_clip(q1 + 2.0f * z->d1) + 1e-15f;          /* 1e-15: no denormals in silence */
    z->q2 = ota_clip(q2 + 2.0f * z->d2) + 1e-15f;
    float y = ota_follow(z->q2, yc2, k->a2, k->b2, &s);
    z->vc = vc + k->kc * (y - vc);                         /* C7 */
    return y;
}

/* node 13 -> node 14 (does not invert). Same, with four differences marked */
static inline float ota_hp(ota_state *z, float x, float g, const ota_coef *k, int steps) {
    const float q1 = z->q1, q2 = z->q2, vc = z->vc;                                  /* 1: g for both stages */
    const float xm = 0.5f * (x + z->xp), yc2 = k->yc2 + k->gg * vc;
    float m1 = q1 + z->d1, m2 = q2 + z->d2, s;
    z->xp = x;
    do {
        float b1, b2, h, t1, t2;
        float y2 = ota_follow(m2 + xm, yc2, k->a2, k->b2, &b2);                      /* 2: signal in the foot of C2 */
        float f  = ota_reso(y2 - vc, k, &h);
        float y1 = ota_follow(m1 + f, k->yc1, k->a1, k->b1, &b1);
        float i1 = OTA_VS2 * ota_tanh(y1 * (1.0f / OTA_VS2), &t1);                   /* 3: first input grounded */
        float i2 = OTA_VS2 * ota_tanh((y1 - y2) * (1.0f / OTA_VS2), &t2);
        float r1 = q1 - m1 - g * i1, r2 = q2 - m2 + g * i2;
        float a = g * t1 * b1, e = g * t2;
        h *= b2;
        float j11 = 1.0f + a, j12 = a * h, j21 = e * b1, j22 = 1.0f + e * (b2 - b1 * h);
        float det = j11 * j22 + j12 * j21, inv = 1.0f / (det > 0.25f ? det : 0.25f);
        m1 += (r1 * j22 - j12 * r2) * inv;
        m2 += (j11 * r2 + j21 * r1) * inv;
    } while (--steps);
    z->d1 = m1 - q1; z->d2 = m2 - q2;
    z->q1 = ota_clip(q1 + 2.0f * z->d1) + 1e-15f;
    z->q2 = ota_clip(q2 + 2.0f * z->d2) + 1e-15f;
    float y = ota_follow(z->q2 + x, yc2, k->a2, k->b2, &s);                          /* 4: and at the output */
    if (y > 12.9f) y = 12.9f;
    z->vc = vc + k->kc * (y - vc);                         /* C11 */
    return y;
}
```

**Order per 88.2 kHz sample**: `g`, `v0` (table read each 44.1 kHz sample, straight line between); `ota_shift`; `y14 = ota_hp(x)`; `y18 = ota_lp(y14 - vc_hp)` (C11 sits between them; feeding `y14` is within
0.8 Hz of it); then the VCA. A singing filter needs noise or a first signal to start: 20 uV rms of white noise on `x` is the circuit's own.

**Guard.** det = (1 + g t1)(1 + g t2) - F' g t2 for followers in their straight part. It can only come near 0 above 12 kHz with the first pair saturated and the second not; the floor of 0.25 shortens the
step, the residual stays exact. No NaN test needed: every branch is bounded.

**The open point of the skill page** (pitch drifts 30 to 40 cents because the stage-1 gain is a sample late) **is solved**: both pairs, the limiter and the followers are linearised at the same point of the same
sample. Drift of the singing pitch against the circuit, 500 Hz to 4 kHz: 1.2 cents, to 10 kHz: 0.6 at PEAK 10, 9 at PEAK 9.

### 6.4 Cost

Counted on the C above, a division as one: 86 operations per Newton step + 22 per sample. **108 per 88.2 kHz sample up to 5 kHz, 194 above** (the brief aims at 150). Two divisions per step for the tanh, one for the solve.
On the PC, busy: 120 and 210 ns per sample. **Not measured on the Move**; at one operation per 1.2 cycles, 22 and 40 us per filter and block of 128 [unsure].
Section 6.6 says how this was brought down.

### 6.5 MS-10

| | MS-20, later board | MS-10 mode with REV.2 |
|---|---|---|
| Existed | yes | **no**: an Aphex invention |
| Path | node 13, high-pass, low-pass | node 13, low-pass. Skip `ota_hp` and its cost |
| Everything else | | same constants |

### 6.6 What `ms_ota.h` does differently, and why

The code of 6.3 is the reference. The header solves the same equations with less work:

| Change | Effect |
|---|---|
| Both filters side by side in a two-lane vector { high-pass, low-pass }; in series the low-pass hears the high-pass one 44.1 kHz sample later | one chain of results instead of two |
| First guess: the inverse of the last step applied to what has moved since (capacitors, input, rest drop), instead of the last movement again | worth a whole Newton step, without a nonlinear function: 20 to 60 dB closer to the exact solution than one step of 6.3 |
| So **one** step at every cutoff. A second only when the first moved a voltage by more than 0.3 V: a saw's jump into an open filter, loud noise, hard drive | the high-pass no longer breaks at 12 kHz with one step. Against the exact solution: -38 dB at worst (21 kHz, PEAK 8.5, where the recipe itself is at 0 dB), typically -80 |
| tanh kept as a fraction N / D; its slope is (D² - N²) / D²; each equation multiplied by its own D² | one division a step instead of three |
| Followers fitted at 0 and +-0.8 V instead of slope and bend at 0 | same cost, up to 6 dB closer to the circuit |
| High-pass: the pair's swing limit acts on q2 + x, as in the sim | only in extreme drive |

Cost for **both** filters, block of 128, on a model of the Cortex-A72 (its instruction trace, ARM's latency tables, 128-entry window; **not measured on the Move**):

| | code of 6.3 | `ms_ota.h` |
|---|---|---|
| under 5 kHz | 65 us | **35 us** |
| above 5 kHz | 126 us | **35 us** |
| worst case, second step always | 126 us | 55 us |

Singing pitch and level against the circuit: 0.3 cent and 0.3 % to 2 kHz, 3 cents and 2 % at 6 kHz, 1 (PEAK 10) to 10 cents (PEAK 9) and 6 % at 10 kHz: the same as 6.3.

## 7. Proof

| Test | Result |
|---|---|
| Small signals against the linear circuit, 300 Hz to 10 kHz, PEAK 0, 5, 8 | 0.05 dB on the warped axis; on the plain axis below 1.5 fc: 0.05 dB (1 kHz), 0.4 (5 kHz), 1.7 (10 kHz) (A5) |
| Saws at 0.93 and 1.87 V, PEAK 0 to 8, fc 120 Hz to 3 kHz | worst third-octave 0.25 dB, waveform error -45 to -76 dB (E1) |
| same, 8 kHz | 0.55 dB |
| Driven at 6 V, clipped and wound up | 0.05 to 1 dB; 1.9 dB at 120 Hz, PEAK 0 and 10 |
| Singing: pitch, level | 0.3 cent and 0.1 % to 2 kHz; 1.2 cents at 4 kHz; level +1 % at 4 kHz, +6 % at 10 kHz (S1) |
| Cutoff modulated ±1.5 octave at 110 Hz, ±1 octave at 1 kHz | -47 to -59 dB, 0.16 dB |
| Recipe in C, float32, against its Python transcription (the sim file) | -101 to -130 dB |
| 4 million samples, ±13.5 V squares and noise, cutoff jumping 20 Hz to 24 kHz every 32 samples, PEAK 10 | finite; between -6.9 and +13.1 V |
| Aliases of a 5 kHz sine, fc 10 kHz | none at PEAK 0; -66 dB (0.93 V), -54 dB (1.87 V), -34 dB (6 V) at PEAK 8.5 (L1) |

The C and modulation tests of this table ran in a scratch folder. The finished C is `src/dsp/ms20/ms_ota.h` (section 6.6), proved by `tests/ota_check.c` and `tools/circuits/ota_compare.py`. The other lines print from the sim file.

**What each piece is worth** (low-pass, 1.1 V saw, PEAK 8.5, fc 120 Hz to 1.2 kHz): followers as plain wires: -25 to -39 dB; with their gain only: -45 to -51; with gain and bend, as in the recipe: -48 to -54.

## 8. Aphex parameters

| Parameter | In this circuit | Note |
|---|---|---|
| `lpf_cut`, `hpf_cut` | travel c of a 100k B pot between ±15 V: U = 111.2 * (30c - 15) / (270 + 100 c(1-c)) + trim | with trim = +0.12 (537 Hz at c = 0.5). Against today's 20 * 900^c, in semitones at c = 0.1, 0.3, 0.5, 0.7, 0.9: 0, -3.4, -1.9, +0.9, +4 |
| `lpf_reso`, `hpf_reso` | travel a | K today is 1.99 sqrt(r): within 0.15 of the real pot from 0.3 up. But today nothing really sings below 0.97 |
| `lpf_eg`, `hpf_eg` | U += 2.368 * V * w / (1 + 2.13 w(1-w)), w = audio taper | V = node 24 of `control.md`. Full = 11.8 octaves for 5 V, today 9.8. **At half travel the real pot gives 1.5 octaves, today 4.9**: keep Aphex's straight knob, else every preset changes. Negative values: feature, the machine has none |
| `lpf_mg`, `hpf_mg` | same law, ±2.5 V of MG | ±5.9 octaves at full |
| `pb_lpf_cv`, `pb_hpf_cv` | EXT CUTOFF FREQ, normalled to **EG2** | Aphex's default is EG1 |
| `filter_rev` | 0 = KORG35, 1 = this file | see the level note below |
| `filter_mode` | the machine has HP into LP, nothing else | below |
| `ms10_mode` | low-pass only | 6.5 |
| drift | replaced by the temperature and unit figures of section 4: one offset per unit of ±170 cents times (knob - 5)/3, and a common slow drift of -18 cents per K at 5 kHz | |

**Features the machine lacks, and where they fit**

- **Drive**: R73 of the mixer made variable (as in `audio.md`): x times 1 to 10, clamp at ±13.5 V. Under 2.8 V it stays clean; above, one-sided clip and stretching. No tanh in front.
- **Key tracking**: add octaves to U, at the 2.2k node. 100 % = 1 octave per octave = 17.9 mV. On the real machine one patches KBD CV, which doubles per octave, into an exponential input: no true tracking.
- **Mod wheel to cutoff**: a voltage of 0 to +5 V through its own 47k into the same node: `mw_filt` = 1 is 11.8 octaves; today's 4.9 is a 113k resistor. Keep 4.9.
- **LP only**: R19 straight to node 13. **HP only**: node 14 to the VCA.
- **Notch**: node 14 minus node 18 (the low-pass inverts, so *minus* gives the in-phase sum Aphex has now). With equal cutoffs it is a 6 dB dip at PEAK 0 and flat at PEAK 5. **With the high-pass exactly two octaves above
  the low-pass it is a true null, at 1.41 times the low-pass cutoff** [derived], checked: -57 dB in the circuit (M4), -49 dB in the recipe. Proposal: in this mode lock HPF Cut to LPF Cut + 2 octaves and let the HPF knob detune it. At PEAK 5 the null is only -5.5 dB.

**Level note.** Node 18 goes unscaled, in volts, into the later VCA (`audio.md`, 5.11), which is a symmetric soft limiter. Node 18 is 7.1 times (17 dB) higher than on the early board: the loudness match between the two
revisions is one factor after the VCA.

**What the real machine does that the knobs cannot reach**: the trimmers VR1 and VR2 (a late MS-20 may sing from 5.4 on, or not at all).

## 9. Uncertain, with the size of the doubt

1. **R9, printed 47k, taken as 4.7k.** Its twin R4 is clearly 4.7k, and it carries the heavier load. With 47k node 14 would stop at -1.0 V: H2 at -39 dB for one VCO and **-14 dB for two**, always, with the
   high-pass open (D2, once C11 has settled: -38.6 and -13.7; D2 itself prints the first 10 ms, -39 and -15). Nobody describes the late machine that way. One look at a real board settles it (yellow, violet, red against orange). Constants if it is 47k: 1/47k in G2, 0.319e-3 in yc2, and e = 1.6e-6 in A for that follower.
2. R36 printed 3.2k, the study has 8.2k, R17 is 8.2k. Same scale under 10 kHz; ceiling 40 kHz instead of 25.6 (V5, V6).
3. Gain of Q2 (2SA798F), taken as 350: with 180 the scale is 0.12 octave lower at 5 kHz. The study's SPICE run gives 4400 Hz where this law gives 5390 (V9), 350 cents: other transistors, part of it unexplained.
4. The follower's bias inside the LM13600: that it follows Iabc is documented, the one-to-one ratio is assumed. It moves the thump only under 200 Hz.
5. Gain of the followers' transistors (200): touches the bend under 300 Hz. At 50 Hz the filter sings from PEAK 8.87 instead of 8.80, so the doubt is under 0.1 of a PEAK mark.
6. How far the capacitor runs below the clip: -14.4 V, a typical output swing recalled, not read. The reverse breakdown of the follower's junctions may stop it near -10 V: the stretching in point 3 of section 4 would be a third shorter.
7. LM13600 gain: data books allow -30 / +35 %. FC ADJ (±1.67 octaves) absorbs it.
8. The amplifier's and buffers' own bandwidth: only the 4558's is counted (-21 cents at 10 kHz). The LM13600 may add as much.
9. FC ADJ of the high-pass is drawn with + at both ends: a slip of the pen, read as + and -.
10. The audio taper of the MG and EG pots is the house law.

## 10. Acceptance numbers for the C code

Input in volts at node 13 (high-pass) or 14 (low-pass). Engine at 88.2 kHz.

| # | Measure | Value | Tolerance |
|---|---|---|---|
| 1 | Cutoff (pole) at c = 0, 0.2, 0.5, 0.8, 1 | 27.5, 66.4, 537, 5350, 22500 Hz | 1 % |
| 2 | Lowest cutoff, all CV down | 20.3 Hz | 0.5 Hz |
| 3 | EG2 at 1, +1 V, around 500 Hz | +2.27 octaves (-2.15 for -1 V: the floor) | 0.03 |
| 4 | Low-pass, fc 500 Hz, 10 mV, PEAK 0, gain at fc / at fc/20 / at 8 fc | -6.1 / 0 / -36.4 dB | 0.2 dB |
| 5 | High-pass, fc 500 Hz, 10 mV, PEAK 0, at fc / at fc/8 / at 20 fc | -3.0 / -18.1 / -0.1 dB | 0.2 dB |
| 6 | Low-pass peak, 1 mV, fc 1 kHz, PEAK 5, 7, 8.5 | +4.5, +11.0, +26.3 dB | 0.2, 0.3, 1 dB |
| 7 | High-pass peak, same | +7.0, +13.6, +27.2 dB | 0.2, 0.3, 1 dB |
| 8 | PEAK where it starts to sing, 1 kHz | LP 8.80, HP 8.89 | 0.05 |
| 9 | Singing level, 1 kHz, PEAK 9, 9.5, 10, node 18 | 0.75, 0.91, 1.02 V | 1 % |
| 10 | same, node 14 | 0.70, 0.89, 1.00 V | 1 % |
| 11 | Singing pitch from the pole, LP, PEAK 9, 9.5, 10, 1 kHz | -72, -101, -127 cents | 2 cents |
| 12 | same at 4 kHz | -80, -109, -135 cents | 3 cents |
| 13 | same, HP, 1 kHz | -62, -95, -122 cents | 2 cents |
| 14 | Singing, PEAK 10, 1 kHz, LP: H3, H2 | -28 dB, -55 dB | 1, 3 dB |
| 15 | LP, fc 1 kHz, PEAK 0, 100 Hz sine 0.93 V: H3 | under -90 dB | |
| 16 | same at 3 V: H2, H3 (the clip), first 60 ms | -28, -27 dB | 1 dB |
| 16b | settled: C7 takes 88 ms to charge, and moves the sink limit | -26.9, -26.1 dB | 1 dB |
| 17 | same at 6 V: level against 10 mV, H2, first 60 ms | -2.5, -9 dB | 0.3, 1 dB |
| 17b | settled | -2.9, -8.3 dB | 0.3, 1 dB |
| 18 | LP, 1 kHz sine at fc, PEAK 5, 0.93 and 1.87 V: gain against 10 mV | -1.6, -4.6 dB | 0.2 dB |
| 19 | LP, lowest output with 6 V, PEAK 0 and 10 | -2.6 to -3.1 V | |
| 20 | LP, 200 Hz square, fc 1 kHz: back through 0 at 1 V and 4 V | 0.28, 1.24 ms | 0.03 ms |
| 21 | Cutoff step 300 Hz to 1.2 kHz, silence, LP, PEAK 3 and 8 | -32, -52 mV | 3 mV |
| 22 | HP, fc 1 kHz, PEAK 8.5, 1 kHz sine 0.93 V: H3 | -27 dB | 1 dB |
| 23 | Third octaves against the sim, 110 Hz saw 0.93 V, fc 1 kHz, PEAK 8 | 0.1 dB | 0.3 dB |
| 24 | Notch, HP 2 kHz, LP 500 Hz, PEAK 0, 50 mV at 700 Hz: node 14 minus node 18 | under -40 dB | |
| 25 | Two seconds of silence after a note: time per sample | unchanged (no denormals) | |

For 11 to 13: with `f'` of section 6.1. Without it, 2 to 10 cents higher.

## 11. What the present code does differently, by how audible it is

`k35_ota.h`, `aphex.c`, commit 5381448.

1. **No one-sided clip, no stretching.** Drive is a symmetrical tanh before the filter: odd harmonics only. The circuit gives even ones: H2 at -28 dB at 3 V, -9 dB at 6 V.
2. **PEAK 8.8 to 9.5 does not sing.** Today K passes 2 only at 0.97. `whistle_lead` (0.92) would start to sing at about ±0.8 V; at 0.85 the peak is 26 dB, today 16. No other preset with this filter is above 0.70.
3. **Cutoff scale**: up to 3.4 semitones lower around c = 0.3, up to 4 higher around 0.9. The 22 presets of this filter move: remap `lpf_cut` on load to keep each cutoff in Hz.
4. **Shape of the limiter.** Today a tanh with a hard ceiling. In the circuit the amplifier's gain falls from 4 to 1, never to 0: a loud signal keeps feeding the resonance. Levels are arbitrary today, volts here. Size not measured.
5. Runs at 44.1 kHz: at fc 10 kHz the top octave falls faster, and driven peaks alias.
6. The singing pitch: no pair saturation in the model, so it stays on the knob. In the circuit it falls 1.1 semitone from PEAK 8.8 to 10: the whistle bends when you turn PEAK.
7. No thump on stepped cutoff; the floor and the bend at the top are missing.
8. The structure is right: since its repair the high-pass has the board's own transfer function, 6 dB per octave included.

**Where being faithful would hurt**: the audio taper of the EG and MG knobs (keep the straight one); the 170 cents of unit error and -18 cents per K (offer as drift, small by default); the thump (keep it, it is 20 dB down, but give it the
drift knob or an off switch); 194 operations with an open filter.
