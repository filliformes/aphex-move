# The KORG35 filters: high-pass and low-pass of the first MS-20, filter of the MS-10 (Aphex "REV.1 KORG-35")

One section of the MS-20 / MS-10 study for Aphex: from the mixer output (node 13) to the high-pass output (node 14) and the low-pass output (node 18), with the control amplifiers of both cutoffs.
Reference numbers: `tools/circuits/filter_k35_sim.py` (numpy only, about 60 s). The later board with the LM13600 is in `filter_ota.md`.

Tags: [read] on a drawing, [derived] computed from drawn values, [sim] transistor-level simulation of the drawing, [claimed] a third party, [unsure].

**Limit of the evidence.** No real unit was measured. The circuit was simulated from the drawing, and "recipe against circuit" proves the simplification, not the machine. Four constants come from no Korg document: the reverse gain of the transistors in the chip, their junction
capacitances, the gain-bandwidth of the 4558, and the curve of the 1S1555. Section 9 says what each one moves.

## 1. Sources

| Source | Pages (PDF page) |
|---|---|
| Korg MS-20 service manual, first board KLM-127 | 4 diagram, 6 board, 8 parts, 10 calibration |
| Korg MS-10 service manual, KLM-126 | 6 diagram, 8 parts, 11 calibration. Crisp scan |
| T. Stinchcombe, *A Study of the Korg MS10 & MS20 Filters*, 2006 / 2009 | 5 (inside of the chip), 11 to 30 (control, asymmetry), 39 and 40 (the high-pass is 6 dB) |

The inside of the chip is Korg's own disclosure of 2000, as redrawn by Stinchcombe. Not found: a data sheet of the 2SK94 with numbers, a full model of the 2SC1623.

## 2. Facts

| Fact | Value | Tag |
|---|---|---|
| The two "resistors" of the filter | Q2 and Q3, saturated and upside down. The current through each is **a difference of two exponentials of the node voltages**, not a resistor | [derived] |
| Who sets their current | 31 uA from +15 V through 470k, shared by three bases. Q1 takes nearly all of it; Q2 and Q3 get what Q1 leaves | [read] |
| Signal at the transistors | node 13 / 426 (high-pass), node 14 / 47.8 (low-pass): one saw is +-2.3 mV and +-3 mV. VT is 26 mV | [derived] |
| Cutoff follows the wave | proportional to e^(-V/VT): +10 mV at the channel lowers it 0.56 octave. The resonance itself swings +-6 to +-15 mV there | [derived] |
| Gain after the network | JFET + PNP 1.081 (not 1), op-amp 58.4; the diodes at rest take 3 %: 61.4 in all | [sim] |
| Diode pair | in the **forward** path, one 1S1555 each way: everything that passes is bent, resonant or not | [read] |
| Loop | high-pass and low-pass share it: sings when K > 1.684, K = 2.32 x wiper of PEAK | [derived] |
| PEAK where it starts to sing | **7.24** of 10 from knob 3 to 7; 7.9 at knob 1; 6.5 at knob 9; 4.7 at knob 10 | [sim] |
| Singing level, PEAK 10 | **+0.235 / -0.262 V** at node 14 or 18; H2 -24 dB, H3 -17 dB | [sim] |
| Plateau, small signal | high-pass -16.85 dB (13 to 14), low-pass +2.1 dB (14 to 18), MS-10 -12.55 dB | [sim] |
| High-pass | s (s + 1.10 w) / (s2 + d w s + w2): **6 dB per octave below the cutoff, no shelf**; a second zero just at the cutoff | [derived], [sim] 6.1, 6.0, 5.9 dB |
| Low-pass | w2 / (s2 + d w s + w2): 12 dB per octave, **bass does not drop with PEAK** | [derived] |
| Damping | d = (1.684 - K) / 0.616: 2.73 at PEAK 0, so -3 dB falls at **0.44 of the cutoff** (low-pass) and 1.85 times it (high-pass) | [derived], [sim] |
| CUTOFF knob | 7.9 Hz to 26 kHz, 11.7 octaves; printed 50 Hz to 15 kHz = knob 2.1 to 9.3 | [sim] / [claimed] |
| EG2/EXT and MG/T.EXT at 10 | 1.85 octaves per volt (printed 2). MS-10 2.12 | [sim] / [claimed] |
| Coupling between the two filters | one way only, through 2.2k / 47 | [derived] |

## 3. Inventory

M = computed in the recipe, L = inside a named constant, N = no effect, with the number.

### Inside the KORG35 (IC9, IC10, IC16)

| Part | Value | Job | Verdict |
|---|---|---|---|
| 47k, 680 | pins 1 and 2 to node X | control voltage divided by 53 | M `Rx`, control table |
| 470k | base node to +15 V | the 31 uA | M `I0`. The base moves 0.1 V over the range: 0.5 %, N (8 cents) |
| Q1 2SC1623 | works as its base-collector diode, emitter not drawn connected | takes the spare current | M `Q`. Tying its emitter would only move the trim |
| Q2, Q3 2SC1623 | reverse-saturated | the variable "resistors" | M, `y3 y4 y5`, `BQ CS R4K R5K` |
| JFET 2SK94, 10k, 10k | follower | reads the capacitor | L `GB`. Four JFETs from 1 mA / -0.6 V to 12 mA / -3 V: gain 1.0803 to 1.0806 |
| PNP 2SA812, 820 | closes the follower's loop | adds 820 / 10k = 8 % of gain | L `GB`. DC at pin 7: +1.9 V, held by C16 and C14 |
| Junctions | about 4 pF base-collector, 10 pF base-emitter [unsure] | **the thump**; load on the capacitors | M (two lines); the load is 22 cents, constant, N after the trim |

### MS-20 high-pass

| Part | Value | Job | Verdict |
|---|---|---|---|
| R100, R104 | 20k, 47 | input divider, node 58 | M `div`. The 47 ohm in series with C15: 0.8 % at 15 kHz, N |
| C15 | 1 nF | node 5 capacitor, **carries the input** | M state `s5` |
| C26 | 3.3 nF | node 4 capacitor, carries the feedback | M state `s4` |
| pin 3 | grounded | | M `y3 = 1` |
| R107, R106 | 220 (underlined on the drawing), 5.6k | feedback divider, 1/26.5 | M `kap`; 212 ohm in series with C26: M `EPS` (3.6 % at 15 kHz) |
| C27 | 1 nF across R106 | lifts the feedback above 28 kHz; **it cancels the lag of the op-amp** | M state `lz`. Alone it would raise 7.6 kHz by 46 %, the op-amp alone lower it by 15 % |
| IC8b | 1/2 4558 | gain | M state `so`: at gain 58 it only reaches 51 kHz. Slew rate: 0.07 V/us used of 1, N |
| R99, R101 | 270k, **4.7k [derived]** | gain 58.4 | M in the table. The digits of R101 are lost in the scan, only "K" is left. Its twins R116 and R63 are 4.7k, and 1k would sing from PEAK 0.7 |
| C16 | 10 uF | gain falls to 1 under 3.4 Hz | M state `c16` |
| D9, D10 | 1S1555 | limiter | M in the table |
| C14 | 33 uF | 3 Hz with its load | M state `c14` |
| VR19, R92 | 10kB, 2.2k wiper to top | PEAK. The resistor bends the law: half travel gives 0.64 | M `k35_peak` |
| R108, R109 | 2.2k, 47 | into the low-pass | M `div` |
| R110, C25 | 470, 220 uF | negative rail of **both** chips, -12.9 V | N as a path between them: 0.02 cent at 100 Hz, 2.5 cents if one cutoff goes from end to end. The DC is in the table |
| R105, R103 | 15k, 220 | -0.185 V under pin 2 | M control table |
| IC12a, R93, R98, R96 | 100k, 4.7k, 10k | control amplifier, x 22.3 | M `pin1`. 135 kHz, 8 us for the largest step: N |
| VR20, R91 | 100kB from +15 to -15 V, 470k | CUTOFF | M |
| VR17, R78, J14 | 100kA, 100k | EG2/EXT, normally from node 24 | M |
| VR18, R79 | 100kA, 100k | MG/T.EXT | M |
| VR7, R76 | 100kB trim, 1M | 500 Hz, +-2.8 octaves | M constant 0.3441 |

### MS-20 low-pass: the same with these numbers

| Part | Value | Difference |
|---|---|---|
| input | R108 / R109 into **pin 3** | M `y3`; 46 ohm x base current gives up to 1.4 mV DC: M `vth` |
| C28, C29 | 1 nF to ground, 3.3 nF | `s5` carries no input |
| R111, R113, C30 | 220, 5.6k, 1 nF | as R107, R106, C27 |
| IC11a, R117, R116, C31, D20, D21, C32 | 270k, 4.7k, 10 uF, 33 uF | as IC8b and its parts |
| VR22, R127 | 10kB, 2.2k | as VR19, R92 |
| R115, R112 | 15k, 220 | as R105, R103 |
| IC12b, R94, R97, R95 | 100k, 4.7k, 10k | as IC12a |
| VR21 R129, VR24 R130 J21, VR23 R131, VR8 R128 | same values | trim constant 0.3453 |
| load on node 18 | 8.2k + 220 of the VCA | L `load` |

### MS-10 (IC16, IC7, IC5)

R57 12k / R59 47 into pin 3 (R56 4.7k of the external input adds 1 % of load: N, 0.08 dB). C13 1 nF, C12 3.3 nF, R60 220, R61 5.6k, C15 1 nF, R64 270k, R63 4.7k, C16 10 uF, D10, D11, C19 33 uF, VR13 10kB, R62 2.2k, R55 15k, R58 220,
all as the MS-20 low-pass. R89 1k and C14 10 uF: -12.8 V. Load R88 3.3k + R71 220. Control: IC5 with R52 100k, R51 **470**, R49 **1k**: a gain of 214 after ten times less signal; R53, R54 100k, R91 470k, R90 1M. Trim 0.3513.
The offset of that 4558 is also multiplied by 214 (1 mV = 0.2 octave), which the trim absorbs.

## 4. What the circuit does

```
HIGH-PASS  node 13 -> 20k / 47 -> C15 -> node 5          pin 3 to ground
LOW-PASS   node 14 -> 2.2k / 47 -> pin 3                 C28 from node 5 to ground
both       pin 3 --Q2-- node 4 --Q3-- node 5 -> JFET + PNP x 1.08 -> op-amp x 58 with the diodes across 270k -> 33 uF -> node 14 / 18
           node 14 / 18 -> PEAK wiper -> C27 // 5.6k over 220 -> C26 -> node 4
```

**The two channel currents.** With y = e^(-V/VT) at pin 3, node 4 and node 5, and Z the current of the chip [derived, Ebers-Moll, exact]:

    into node 5:  Z (BQ y5 - y4)            into node 4:  Z (CS y4 - y3 - y5)
    Z = I0 / (Q + (y3 + 1.02 y4 + 0.02 y5) / BR)        Q = share of Q1, set by pin 1

In y the network is linear; in volts it is not. That one line holds the asymmetry, the even harmonics, the cutoff that moves with the wave, and the loading of stage 1 by stage 2.
At rest the nodes sit at +5.7 mV whatever the cutoff (0.22 VT, from BR), so a cutoff sweep does **not** thump by itself.

**Cutoff.** f0 = 0.0784 x Z / (VT C15) (0.80 x 1.12 / 1.82 / 2 pi). Pin 1 gives 1.045 octaves per volt low down. As Z grows Q1 loses current, twice: less to share and less drop in its 880 ohm.
The steps shorten: the cutoff is 0.025 octave below the straight line at 2 kHz, 0.05 at 4 kHz, 0.10 at 8 kHz, 0.20 at 15 kHz, 0.38 at 27 kHz; the end is near 210 kHz. At the bottom nothing bends down to 3 Hz.

| Knob | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| Pin 1, V | -6.60 | -5.36 | -4.17 | -3.03 | -1.92 | -0.82 | 0.28 | 1.39 | 2.53 | 3.71 | 4.95 |
| f0 quiet, Hz | 7.9 | 19 | 45 | 104 | 232 | 514 | 1133 | 2504 | 5553 | 12.2k | 26.2k |
| MS-10, Hz | 4 | 12 | 31 | 81 | 205 | 513 | 1276 | 3176 | 7875 | 19.0k | 42k |

- Page 10 asks for 500 Hz **singing at PEAK 10**; the quiet cutoff is then 514 Hz, 47 cents higher.
- EG2/EXT and MG/T.EXT load the summing point: moving an unused one from 0 to 5 shifts the cutoff by +81 cents with CUTOFF at 10, -17 at 5, -138 at 0.
- KBD CV OUT patched into the cutoff: the voltage doubles per octave, the cutoff is exponential in it. With the knob set for one octave between C3 and C4, C1 to C2 moves the cutoff by a quarter of an octave.

**Small signal** [sim, full circuit; the script prints 8 cutoffs x 5 peaks]. The shape keeps to the cutoff from knob 3 to 8:

| PEAK | 0 | 3 | 5 | 6 | 7 |
|---|---|---|---|---|---|
| Low-pass, peak over the plateau, dB | none | 3.6 | 9.6 | 14.4 | 25 |
| High-pass | none | 6.9 | 13.2 | 18.1 | 30 |
| At knob 1: low-pass / high-pass | -5 / 0 | 0.7 / 6.8 | 5.7 / 11.9 | 9.4 / 15.2 | 16 / 21 |
| At knob 9: low-pass / high-pass | none | 3.5 / 8.2 | 11.7 / 16.4 | 21 / 25 | sings |

**Resonance.**
- Both amplifiers clip the signal **and** the feedback in the same diodes. A loud signal shuts the resonance. Low-pass, knob 6, PEAK 6, sine at node 14:

| V peak | 0.005 | 0.05 | 0.1 | 0.2 | 0.4 |
|---|---|---|---|---|---|
| Gain at the peak, dB | 15.4 | 10.1 | 6.5 | 2.4 | -1.9 |
| Where the peak is, Hz | 1197 | 1033 | 1033 | 892 | 495 |

- So it rings only where the wave crosses zero. At knob 7, PEAK 6.8: after a step to +-0.02 V it rings on and on, after +-0.1 V each swing is a third of the last, after +-0.2 V there is one overshoot and nothing more.
- The ring is lower on the positive side: 2208 against 2479 Hz (2 semitones) at +-0.1 V.
- Singing, PEAK 7.5 / 8 / 9 / 10: 0.09 / 0.15 / 0.21 / 0.26 V; from a 1 mV kick it takes 139 / 45 / 15 / 6 ms to arrive. From PEAK 8 to 10 the pitch **drops 79 cents** and the 3rd harmonic goes from -31 to -17 dB.
- C14 and C16 lie in the loop: they pull a low cutoff **up**, 2 % at 460 Hz, 12 to 15 % at 45 Hz, and at knob 1 they raise the threshold to 7.7 or 7.9.
- Near the top the lead of C27 wins over the op-amp: at knob 10 the filter sings from PEAK 4.7, at 28 to 40 kHz. Nobody hears it, but it feeds the diodes like a bias and softens them.

**Level.** Sine 110 Hz, high-pass at 0, low-pass at 10, both PEAK 0 [sim]. One VCO at 10 is 0.97 V peak at node 13, two are 1.94 V, white noise 2.45 V (`audio.md`).

| Node 13, V peak | 0.5 | 1.5 | 2.5 | 5 | 10 | 15 |
|---|---|---|---|---|---|---|
| Node 14, fundamental | 0.070 | 0.191 | 0.265 | 0.351 | 0.425 | 0.467 |
| Node 18, fundamental | 0.088 | 0.212 | 0.262 | 0.303 | 0.328 | 0.340 |
| H3 / H5 at node 18, dB | -41 / -77 | -21 / -44 | -16 / -28 | -12 / -20 | -11 / -17 | -11 / -16 |
| H2 at node 18, dB | -61 | -53 | -46 | -37 | -29 | -26 |

With the low-pass at knob 4 the channel itself bends: H2 -38, -32, -29 dB at 0.5, 1, 2 V of node 13. The knee of the diodes is 4 to 6 mV at the op-amp input, 0.2 V at its output. One oscillator is 2 Vpp at node 13, so a plain patch sits just under the knee; a second oscillator or Drive crosses it.

**Thump.** The base node moves with the cutoff and pushes charge through the junctions. From 50 Hz to 7.6 kHz in 1 ms with no signal: **+27 mV** at node 14 or 18, a tenth of a full sound; downwards -42 mV; 63 mV for an instant step.
Without the junctions 0.5 mV (high-pass) and 3 mV (low-pass, base current through 46 ohm). At PEAK 6 it rings: +77 / -45 mV. The size follows the junction capacitances, which are a guess within a factor of 2.

**Silence.** Node 18 carries 146 to 174 uV RMS of hiss at PEAK 0: half from the op-amp stage (white, **not** filtered: the amplifier comes after the filter), half from the channel, kT/C of 1 nF, which PEAK 6 raises to 500 or 770 uV.
That is -55 dB under one saw at 10, -46 to -42 dB at PEAK 6; the later board is more than 30 dB quieter (`filter_ota.md`). These are the low-pass alone. The high-pass's own hiss (146 uV at node 14, 551 at knob 6 PEAK 6) is
divided by 47.8 but then amplified 61 times like everything else, so an open low-pass lets it through: both filters at rest, knobs 0 and 10, give 211 uV; with the high-pass at knob 6 PEAK 6, 703 uV [sim].
A singing filter never stops: +-0.25 V stays at node 18 between notes, only the VCA hides it (`audio.md`: -80 dB at 0.3 V of envelope). A singing high-pass comes out of an open low-pass at the same level.

**Between units and with temperature** (4000 draws: resistors 5 %, film 10 %, BR x/÷ 2.3, all at two sigma, trimmed at knob 5) [derived]:
- cutoff 5 to 95 %: +-0.1 octave at knobs 4 and 6, +-0.2 at 3 and 7, +-0.3 at 2 and 8, +-0.5 at 0 and 10;
- the PEAK threshold: 5.7 to 8.6;
- temperature: +31 cents per degree at knob 5, +54 at knob 0, +5 at knob 10, for matched transistors; about 9 more if BR rises 0.5 % per degree [unsure]. The diodes conduct earlier when warm (Is +8.7 % per degree): at 17, 27, 37, 47 C the low-pass at knob 5 PEAK 10 sings at +0.272, 0.235, 0.195, 0.148 V and the threshold is 6.95, 7.24, 7.79, 8.63 [sim]. **There is no compensation at all**: a filter tuned to the keyboard is a semitone sharp after 3 degrees.

## 5. The recipe

Two instances of `k35_tick` at **88.2 kHz**: high-pass, then low-pass. All states in units of VT. The capacitors are trapezoidal integrators; `a` and `b` are the two capacitor voltages, solved together by Newton.

| State | Real part |
|---|---|
| `s5`, `s4` | C15 / C28 and C26 / C29, trapezoidal memories |
| `so` | the 4558 as an integrator (its lag, and how the diodes speed it up) |
| `lz` | C27 |
| `c16`, `c14` | the two coupling capacitors, explicit (50 ms) |
| `a`, `b`, `pb` | last solution, last base voltage |

Against `sk_core` of samplesynth (same author, same Sallen-Key with 3:1 capacitors, threshold 5/3 against 1.684 here): kept, the two nodes solved together and the limiter in the forward path. Added, because the numbers above ask for it: exponential
channels with a shared current, the real diode curve, the op-amp's lag, C27, both coupling capacitors, the thump, a law from volts.

**Why the table works.** The op-amp obeys O + GAM m(O) = so + GAM (pin 7), m = voltage at its inverting input. The left side is one curve of O, so the op-amp, its gain, its bandwidth and the diode pair become **one table** of one number, exact at any level.

```c
#define FSE   88200.0f                      /* engine rate, 2 x 44100 */
#define VT    0.02585f                      /* all states are in units of VT */
#define BF    206.7f
#define BR    4.21f
#define I0    31.006e-6f                    /* (15 V - 0.43 V) / 470k */
#define GB    1.0806f                       /* JFET + PNP buffer: 1 + 820/10k, less 0.1 % */
#define GAM   106.8569f                     /* pi GBW / FSE, 4558 at 3 MHz */
#define BQ    1.0048379f                    /* 1 + 1/BF */
#define CS    2.2423676f                    /* 2 + 1/BF + 1/BR */
#define R4K   1.0203677f                    /* 1 + BR/BF */
#define R5K   0.0203677f                    /* BR/BF */
#define CR    0.3030303f                    /* C15/C26 = 1n / 3.3n */
#define EPS   0.1234f                       /* 212 ohm x 3.3 nF x 2 FSE */
#define E1    1.1234f                       /* 1 + EPS */
#define TN    2048
#define TR    895.0f                        /* half range of the amplifier table */
#define SW    (TN/(2.0f*TR))

typedef struct { float a, b, s5, s4, so, c16, c14, lz, pb; } k35_t;
typedef struct { float kap, b0, b1, a1, k14; } k35_peak_t;    /* from PEAK, once per block */
typedef struct { float g, Q, pb, km, vth; } k35_cv_t;         /* from pin 1, once per 44.1 kHz sample */
static float k35_amp[TN + 2], k35_cvt[3][257][5];             /* first index: 0 high-pass, 1 low-pass, 2 MS-10 */

static inline float ex8(float x) {          /* e^x for |x| < 8 */
    x *= 0.125f;
    x = 1.0f + x*(1.0f + x*(0.5f + x*(0.16666667f + x*0.041666667f)));
    x *= x; x *= x; return x*x;
}
static inline float clp(float x, float l) { return fminf(fmaxf(x, -l), l); }
static inline float lut(float R, float *d) {                  /* op-amp output for the table argument R */
    float x = R*SW + 0.5f*TN; int i = (int)fminf(fmaxf(x, 0.0f), TN - 1.0f);
    *d = k35_amp[i+1] - k35_amp[i]; return k35_amp[i] + *d*(x - (float)i);
}

/* in: volts at the driving node x div (below). hp: 1 high-pass, 0 low-pass and MS-10. Returns node 14 / 18 / 10 in VT: multiply by VT. */
static inline float k35_tick(k35_t *s, const k35_peak_t *p, const k35_cv_t *v, float in, int hp)
{
    const float u5 = hp ? in : 0.0f, y3 = hp ? 1.0f : ex8(clp(-in - v->vth, 8.0f));
    const float kb = fminf(p->kap, v->km), kc = kb*p->b0, ks = kc*(SW*GAM*GB), g = v->g;
    const float dp = v->pb - s->pb;  s->pb = v->pb;           /* the base node moved: charge through the junctions */
    s->s5 += 0.010f*dp;  s->s4 += 0.00424f*dp;
    const float rc = s->so + GAM*(GB*u5 - s->c16);
    const float c0 = kc*(s->c16 - s->c14) + s->lz - EPS*s->s4, s5 = s->s5, s4 = s->s4;
    float a = s->a, b = s->b, d, O, G5, G4, r5, r4, w, z, m11, m12, m21, m22, det, da, db;

    /* pass 1: from the last sample */
    O = lut(rc + GAM*GB*a, &d);
    const float p4 = E1*b + kc*O + c0;
    float y5 = ex8(clp(-a - u5, 8.0f)), y4 = ex8(clp(-p4, 8.0f));
    G5 = g/(v->Q + y3 + R4K*y4 + R5K*y5);  G4 = CR*G5;
    r5 = a - s5 - G5*(BQ*y5 - y4);         r4 = b - s4 - G4*(CS*y4 - y3 - y5);
    w = y4*ks*d;  z = E1*y4;
    m11 = 1.0f + G5*(BQ*y5 - w);  m12 = G5*z;  m21 = G4*(CS*w - y5);  m22 = 1.0f + G4*CS*z;
    det = 1.0f/fmaxf(m11*m22 + m12*m21, 0.1f);
    da = -(r5*m22 + r4*m12)*det;  db = (r5*m21 - r4*m11)*det;
    a += clp(da, 2.0f);  b += clp(db, 2.0f);

    /* pass 2, only if pass 1 moved: the exponentials by expansion, G5 kept */
    if (fabsf(da) + fabsf(db) > 0.03f) {
        O = lut(rc + GAM*GB*a, &d);
        const float q = clp(E1*b + kc*O + c0 - p4, 1.0f);  da = clp(da, 1.0f);
        y4 -= y4*q*(1.0f - 0.5f*q);  y5 -= y5*da*(1.0f - 0.5f*da);
        r5 = a - s5 - G5*(BQ*y5 - y4);         r4 = b - s4 - G4*(CS*y4 - y3 - y5);
        w = y4*ks*d;  z = E1*y4;
        m11 = 1.0f + G5*(BQ*y5 - w);  m12 = G5*z;  m21 = G4*(CS*w - y5);  m22 = 1.0f + G4*CS*z;
        det = 1.0f/fmaxf(m11*m22 + m12*m21, 0.1f);
        a = clp(a - clp((r5*m22 + r4*m12)*det, 2.0f), 12.0f);
        b = clp(b + clp((r5*m21 - r4*m11)*det, 2.0f), 12.0f);
    }

    /* output, then the states */
    const float R = rc + GAM*GB*a;  O = lut(R, &d);
    const float o = O + s->c16 - s->c14;
    s->a = a;  s->b = b;  s->s5 = 2.0f*a - s5;  s->s4 = 2.0f*b - s4;  s->so = 2.0f*O - s->so;
    s->c16 += (R - O)*2.2576e-6f;                             /* 1 / (R101 C16 FSE GAM) */
    s->lz = kb*o*p->b1 - p->a1*(kc*o + s->lz);                /* C27 */
    s->c14 += p->k14*o;
    return o;
}

/* start-up, once */
static void k35_init(void)
{
    const double gg = (1 + GAM)*4.7/270, K = 2*270e3*2.52e-9/VT*gg/(1 + gg);        /* op-amp + diode pair */
    for (int i = 0; i <= TN; i++) {
        double R = TR*(2.0*i/TN - 1), X = fabs(R)/(1 + gg), u = fmin(X, 1.752*log(2*X/K + 1));
        for (int n = 0; n < 60; n++) u -= (u + K*sinh(u/1.752) - X)/(1 + K/1.752*cosh(u/1.752));
        k35_amp[i] = (float)((R + GAM*(R < 0 ? -u : u))/(1 + GAM));
    }
    k35_amp[TN+1] = 2*k35_amp[TN] - k35_amp[TN-1];
    const double y4 = 1/(CS - 1/BQ), y5 = y4/BQ, c1 = 1/BR + 1/(BF + 1), Rx = 880.03;   /* 47k // (680 + 220 // 15k) */
    const double base = 1/BR + (1/BF + 1/BR)*y4 + y5/BF, wf = sqrt(y4*y5*(BQ*CS - 1)/(1e-9*3.3e-9))/(2*M_PI*VT);
    for (int kind = 0; kind < 3; kind++) {
        const double vn = kind == 2 ? -12.795 : -12.909, r3 = kind == 0 ? 0 : kind == 1 ? 46.02 : 46.8;
        double q = 0, Z = 0, i1 = I0, f0 = 0;
        for (int i = 0; i < 257; i++) {
            double vx = ((i*27.0/256 - 13.5)/47e3 + vn*220/15220/896.82)*Rx, qn, Zn, in = I0, fn;
            for (int n = 0; n < 60; n++) { qn = c1*exp(-(vx + Rx*in)/VT); Zn = I0/(qn + base); in = 0.5*in + 0.5*qn*Zn; }
            fn = Zn*wf;
            if (fn < 60e3) { q = qn; Z = Zn; i1 = in; f0 = fn; }                       /* ceiling: keep the last row below 60 kHz */
            double th = M_PI*fmin(f0, 40e3)/FSE, fade = fmin(fmax((24e3 - f0)/12e3, 0), 1);
            double km = f0 < 8e3 ? .0378 : f0 < 11e3 ? .0378 - .0070*(f0 - 8e3)/3e3 : f0 < 14e3 ? .0308 - .0023*(f0 - 11e3)/3e3 : fmax(.0285 - .0045*(f0 - 14e3)/16e3, .0240);
            float *t = k35_cvt[kind][i];
            t[0] = (float)(I0*BR*0.5/FSE/VT/1e-9*(1 + (tan(th)/th - 1)*fade));  t[1] = (float)log(BR*q);
            t[2] = (float)log(Z/1e-14);  t[3] = (float)km;  t[4] = (float)(r3*(I0 - i1)/VT);
        }
    }
}
static void k35_reset(k35_t *s, const k35_cv_t *v, int hp) {  /* voices start at rest, not at zero */
    float d = hp ? 0.0f : v->vth;
    s->a = s->s5 = 0.225713f + d;  s->b = s->s4 = 0.220887f + d;
    s->so = s->lz = 0.0f;  s->c16 = s->c14 = GB*s->a;  s->pb = v->pb;
}
/* per 44.1 kHz sample: v1 = volts at pin 1 */
static inline void k35_cv(k35_cv_t *c, int kind, float v1) {
    float x = fminf(fmaxf((v1 + 13.5f)*9.4814815f, 0.0f), 255.99f); int i = (int)x; float f = x - i;
    const float *t = k35_cvt[kind][i], *n = k35_cvt[kind][i+1];
    c->g = t[0] + f*(n[0] - t[0]);  c->Q = expf(t[1] + f*(n[1] - t[1]));       /* any fast exp good to 1e-4 */
    c->pb = t[2] + f*(n[2] - t[2]); c->km = t[3] + f*(n[3] - t[3]); c->vth = t[4] + f*(n[4] - t[4]);
}
/* per block: x = PEAK travel, load = 2247 (hp), 8420 (lp), 3520 (MS-10) ohm */
static void k35_peak(k35_peak_t *p, float x, float load) {
    float up = fmaxf(1e4f*(1 - x), 0.1f), d0 = fmaxf(1e4f*x, 0.1f), dn, rth, w2, k = 2*FSE, w1 = 1/5.6e-6f, rn;
    up = up*2200.0f/(up + 2200.0f);  dn = d0*5820.0f/(d0 + 5820.0f);  rth = up*d0/(up + d0);  rn = up + dn;
    w2 = w1*(5820.0f + rth)/(220.0f + rth);
    p->kap = dn/rn*(220.0f/5820.0f);
    p->b0 = (1 + k/w1)/(1 + k/w2);  p->b1 = (1 - k/w1)/(1 + k/w2);  p->a1 = (1 - k/w2)/(1 + k/w2);
    p->k14 = (rn + load)/(rn*load*33e-6f*FSE);
}
```

**Use.**
```c
/* start: k35_init(); knobs; then k35_cv() and k35_reset() for each filter */
/* per block, both filters: x = CUTOFF, we, wm = wiper ratio of EG2/EXT and MG/T.EXT (audio law applied), tr = 0.3441 hp, 0.3453 lp, 0.3513 MS-10 */
te = (1-we)*1e5f + 1e3f;  be = we*1e5f;  ge = 1/(1e5f + te*be/(te+be));      /* the same with wm for tm, bm, gm */
gc = 1/(470e3f + 1e5f*x*(1-x));  gt = 1/(1e6f + 1e5f*tr*(1-tr));
S  = 22.2766f/(1e-4f + ge + gm + gc + gt);                                   /* MS-10: 213.766f/(1e-3f + ...) */
k0 = S*((30*x-15)*gc + (30*tr-15)*gt);  kE = S*ge*be/(te+be);  kM = S*gm*bm/(tm+bm);
/* per 44.1 kHz sample: node 24 and the T.EXT follower in volts */
k35_cv(&cvh, 0, k0h + kEh*v24 + kMh*vmg);   k35_cv(&cvl, 1, k0l + kEl*v24 + kMl*vmg);   /* MS-10: kind 2 */
/* per 88.2 kHz sample, the same cv for both */
o14 = k35_tick(&hp, &ph, &cvh, v13*(47.0f/20047.0f/VT), 1);                  /* node 14 = VT*o14 */
o18 = k35_tick(&lp, &pl, &cvl, o14*(47.0f/2247.0f), 0);                      /* node 18 = VT*o18, to the VCA */
```
- PEAK: smooth `x` 20 ms, call `k35_peak` once per block, and glide `kap` per sample inside the block.
- **Noise, optional**, both filters: with three normal numbers n and `gq = sqrtf(g/(Q + 1.85f))`, before the solve: `s5 += 1.60e-4f*gq*n0; s4 += CR*gq*(1.65e-4f*n1 - 1.60e-4f*n0); rc += GAM*1.25e-4f*n2;`. Gives the hiss of section 4 within 10 %.
- **Thump**: the two lines with `dp`. Multiply them by 0 to remove it.

**Solver.** Newton on two unknowns, warm start, one pass; a second pass only if the first moved by more than 0.03 (0.8 mV). That happens on 0 to 12 % of the samples of a driven sound and on most of them when the filter sings above 2 kHz.
The matrix is exact except for Z, kept from pass 1. Guards: determinant floor 0.1, steps of 2, voltages of 12, table index clamped (outside, the line continues: the diodes really leave a follower of gain 1).
With PEAK at 10 and the diodes at rest the determinant is at least 0.5 at every cutoff; the floor only acts on wild input. 1500 runs of one second (noise and squares up to 27 Vpp, cutoff jumping anywhere every 2 to 5000 samples): no NaN, output never above 0.8 V.

**Three deliberate departures**, all above 8 kHz: the prewarp fades out from 12 to 24 kHz (at PEAK 0 it would brighten the open filter by 1.4 dB); the feedback is capped by `km` from 8 kHz up, because a wave near 20 kHz has too few samples; the cutoff stops at 60 kHz.

| Recipe against the circuit | |
|---|---|
| Driven, PEAK 0 to 7, saws | harmonics within 0.35 dB, difference -39 to -53 dB |
| Low-pass response, PEAK 0 | 0.4 dB up to 12 kHz, 0.9 dB at 15 kHz, all knob positions |
| Singing pitch, PEAK 8 | 6 cents to 8 kHz, 12 at 12 kHz |
| Singing pitch, PEAK 10 | 8 cents to 4 kHz, 15 at 6 kHz, 30 at 9 kHz, 50 to 90 from 9.5 to 14 kHz |
| Above 15 kHz | the real tone is not followed |

**Rate** (saw through both filters, strongest wrong partial under 16 kHz, dB):

| | 44.1 kHz | 88.2 kHz | 176.4 kHz |
|---|---|---|---|
| 437 Hz, 5 Vpp | -46 to -62 | -70 or better | -74 |
| 1244 Hz, 20 Vpp | -36 to -41 | -53 to -55 | -71 |
| 3111 Hz, 20 Vpp | -30 to -33 | -45 to -47 | -70 |
| Singing at 8.7 kHz, PEAK 10 | +275 cents | +30 cents | +11 cents |

Stay at 88.2. 44.1 fails on both counts; 176.4 is a luxury for Drive at full.

**Cost.** 160 operations and 2 divisions per filter and sample, 78 and 1 more with the second pass (multiplies and adds counted apart). PC: 39 ns per call when idle, 90 to 155 under load. On the Move I expect 60 to 90 us per filter and block, **not measured**: the chain is serial, the
processor waits for results. Cure: run both filters in **two lanes of one NEON vector**, the low-pass taking the high-pass output of the previous sample. That is a delay of 11 us outside every loop, inaudible (done, below).
Control: about 30 operations per 44.1 kHz sample and filter. Tables 8 kB + 15 kB.

**What `ms_k35.h` does differently**, same equations, checked by `tests/k35_check.c` and `tools/circuits/filter_k35_compare.py`:
- Two lanes, as above. One filter alone costs the same as the pair, so the unused one rests in its lane (no signal, PEAK 0) instead of being skipped.
- Newton starts from the straight line through the last two samples, not from the last one. The second pass (still at 0.03) falls from 26 to 9 % of the samples on a saw of 1244 Hz at 20 Vpp, from 94 to 42 % on
  3111 Hz at 10 Vpp through resonant filters, and fast signals end 2 to 16 dB nearer to the converged solution. Singing at knob 7 PEAK 10 the converged equations give 2517.5 Hz, this code 2517.7, the listing above 2508.
- The nodes of the amplifier table are moved by 1/12 of their second difference, so that the straight pieces are right on average: about 10 dB less error on slow signals, for nothing. 1024 cells over +-447 VT, slope and origin side by side, last piece prolonged.
- Both equations multiplied by the current's denominator: one division instead of two. Everything is a polynomial in `y4`, the last exponential to arrive, with coefficients ready before it. Exponentials are 2^x with the exponent set by integer addition: 3e-6, no clamps.
- The current of C16 is applied one sample later (0.004 dB). Cutoff held for two samples of 88.2 kHz: -78 dB from a cutoff that moves at every sample on a 1 ms attack of 5 V, so nothing is interpolated.
- The cap `km` is multiplied by the tolerance of the loop gain when that is over 1.
- Temperature: pin 1 moves by 0.0247 V per degree with 1/300 less slope; the loop gain follows the leak of the diodes at rest; the knee shrinks by a factor fitted to the singing level of the full circuit, exp(-0.0188 dT - 0.0001 dT^2).

| Both filters | listing above, scalar | `ms_k35.h` |
|---|---|---|
| PC, ns per 44.1 kHz sample, control included: played saw / 3 kHz at 10 Vpp / singing at 6 kHz | 157 / 237 / 218 | 88 / 122 / 151 |
| AArch64 instructions per 88.2 kHz sample, one pass (two passes) | 348 (446) | 245 (380) |
| Longest chain, cycles of a Cortex-A72 from ARM's tables, not measured | 340 (482) | 141 (273) |

With the control (140 instructions per 44.1 kHz sample) that makes about 28 us per block of 128 on 1.5 GHz, 50 if every sample needs its second pass. **Not measured on the Move.**

### MS-10 variant

| | MS-20 low-pass | MS-10 |
|---|---|---|
| Input | node 14 x 47/2247 | wave switch x 47/12047 |
| `kind`, load, trim | 1, 8420, 0.3453 | 2, 3520, 0.3513 |
| Pin 1 | 22.28, 10k | 213.8, 1k |
| Octaves per volt / per knob step | 1.85 / 1.14 | 2.12 / 1.32 |
| PEAK threshold at knob 9 | 6.5 | 5.5 |
| Voice | hiss, thump, singing level the same; no high-pass, so only one diode stage | |

## 6. Aphex parameters

| Parameter | Real part, and mapping |
|---|---|
| `lpf_cut`, `hpf_cut` 0..1 | VR21, VR20: `x` of section 5. 0.5 = 514 Hz (today 600), 0 = 8 Hz (today 20), 1 = 26 kHz (today 18). **To keep presets**: skip `x`, set the pin directly, `v1 = -0.822 + 0.957 log2(20 * 900^c / 514)`, right to 0.1 octave up to 8 kHz |
| `lpf_reso`, `hpf_reso` 0..1 | VR22, VR19: `x` of `k35_peak`. **To keep presets**: `kap = 0.0378 (0.195 + 0.2656 K)` with today's K = 1.99 r (+ 2.2 (r - 0.95) at the top): the same damping when quiet, sings from 0.977 as today. The machine sings from 0.724 |
| `lpf_eg`, `hpf_eg` | `we`; volts and signs in `control.md`. The machine has no negative amounts: use `we = |amount|` and flip the voltage |
| `lpf_mg`, `hpf_mg` | `wm`, same remark |
| `pb_lpf_cv`, `pb_hpf_cv` | J21, J14. **Drawn default: EG2 (node 24)**, not EG1 |
| `filter_rev` | REV.1 = this page, REV.2 = `filter_ota.md` |
| `ms10_mode` | the MS-10 column above, node 13 bypassed |
| `drift` | per unit: cutoff slope +-9 % around knob 5, PEAK threshold 5.7 to 8.6; warm-up: 31 cents per degree at knob 5 on both filters together, more low, less high. Nothing wanders by itself |

What the knobs cannot reach on the machine: PEAK between "off" and 2.73 of damping (no less), any drive but the VCO levels, a cutoff that tracks in tune.

**Aphex features that the machine does not have, and where they attach:**

| Feature | Proposal |
|---|---|
| `filter_mode` LP only | **the MS-10 path**: node 13 through 12k / 47 into pin 3 of IC10. Same low-pass, 2.2 dB louder than through the high-pass, one diode stage less |
| HP only | node 14 straight to R123 |
| Notch | both paths side by side, high-pass on 20k, low-pass on 20k / 47 (`div` 47/20047), summed at R123. **It is a notch only at low PEAK with the high-pass cutoff above the low-pass**: 8 dB deep at equal cutoffs, 13 dB one octave apart, 21 dB two octaves apart. Above PEAK 2 the peaks fill it |
| `key_track` | volts on pin 1: `v1 += 0.957 * octaves * amount`, true to 13 cents up to 1 kHz, 30 at 2 kHz, 125 at 8 kHz (the steps shorten, section 4). In parts: a linear keyboard voltage through its own 100k into R95 |
| `drive` | in the mixer, before R100, as `audio.md` proposes (R73). The diodes here do the rest: +20 dB over one saw gives +10 dB at node 14 and +6 at node 18. No other saturator, no makeup |
| `mw_filt` | a third modulation leg of 100k into R95 / R96: `v1 += 1.79 * volts * amount`. For today's 4.9 octaves at full wheel: 2.6 V |

## 7. Acceptance numbers for the C code

Volts at the node, pin 1 set directly, thump on, noise off. Singing: 0.24 s after a kick of 5 samples, last half. Sines (13 to 15): 90 ms from rest, last 5 cycles; 16: 50 ms, last 30. "PK" = PEAK travel.

| # | Test | Expected | Tolerance |
|---|---|---|---|
| 1 | High-pass singing, pin 1 -0.828, PK 10 | 499.5 Hz; +0.235 / -0.263 V; H2 -23.8, H3 -16.8 dB | 5 cents, 2 %, 0.5 dB |
| 2 | Low-pass, -0.822, PK 10 | 499.5 Hz; +0.234 / -0.262 V | same |
| 3 | MS-10, -0.911, PK 10 | 499.6 Hz; +0.234 / -0.263 V | same |
| 4 | Low-pass, -3.035, PK 10 | 105.8 Hz | 5 cents |
| 5 | Low-pass, -0.822, PK 8 | 522.8 Hz; +0.137 / -0.148 V; H2 -28.0, H3 -31.4 dB | 5 cents, 2 %, 1 dB |
| 6 | Low-pass, +1.391, PK 10 | 2508 Hz (circuit 2503 to 2517, by step size; the equations above, converged: 2517.5) | 10 cents |
| 7 | Low-pass, +2.531, PK 8 and 10 | 5948 and 6031 Hz | 20 cents |
| 8 | Low-pass, -0.822, 5 mV kick | dies at PK 7.1, grows at PK 7.4 | |
| 9 | Small-signal plateau, knob 0 or 10 | 13 to 14: -16.85 dB at 2 kHz; at 31 Hz 14 to 18: +2.1 dB, MS-10 -12.55 dB (at 100 Hz the recipe gives +2.16 and -12.43, the circuit +2.11 and -12.50) | 0.1 dB |
| 10 | Knob 5, PK 0, -3 dB from the plateau, 5 mV at 14, 50 mV at 13 | low-pass 226 Hz, high-pass 941 Hz (circuit 944) | 3 % |
| 11 | Knob 5, PK 3 / 5 / 6, height of the peak over the plateau of row 9, sine of 1 mV at 14, 20 mV at 13 | low-pass 3.7 / 9.7 / 14.4 dB, high-pass 6.9 / 13.2 / 18.1 dB | 0.5 dB |
| 12 | High-pass knob 7, PK 0, sine of 0.5 V, 31.25 62.5 125 250 Hz (an impulse is too small for float32 here) | 6.1, 6.0, 5.9 dB per octave | 0.1 |
| 13 | Sine 110 Hz at node 13, 0.5 / 1 / 2 / 5 / 10 V, knobs 0 and 10 | node 14: 0.0704 0.136 0.233 0.351 0.425; node 18: 0.0889 0.163 0.243 0.304 0.329 V | 2 % |
| 14 | Same, H3 at node 18 | -41.4 -27.9 -17.6 -12.3 -11.1 dB | 0.5 dB |
| 15 | Same, low-pass at knob 4, H2 | -37.8 -32.3 -28.7 -26.7 -25.4 dB | 1 dB |
| 16 | The table "V peak / gain at the peak" of section 4 | 15.4 10.1 6.5 2.4 -1.9 dB | 0.5 dB |
| 17 | High-pass knob 6 PK 6, saw 441 Hz, 10 Vpp at 13 | 0.156 V RMS; H2 to H5 +0.6 -4.5 -13.2 -18.2 dB re H1 | 2 %, 0.3 dB |
| 18 | Low-pass knob 6 PK 7, saw 0.5 Vpp at 14 | 0.161 V RMS; -5.7 -17.2 -15.2 -21.2 dB | 2 %, 0.3 dB |
| 19 | No signal, pin 1 -4 to +3 V in 1 ms, PK 0 | +27 mV, both | 1 mV |
| 20 | `k35_cv`, kind 1, pin 1 = -6, -2, 0, 2, 4 V: `Q` (these are 12.1, 219, 928, 3842, 14715 Hz) | 32656, 1803.5, 425.1, 101.3, 25.09; `g` 28.63 28.63 28.64 28.81 30.91 | 0.3 % |
| 21 | Hiss at node 18, 20 Hz to 20 kHz, low-pass alone, knob 4, PK 0 and 6; then both, knobs 0 and 10; high-pass at knob 6 PK 6 | 175 and 500 uV RMS; 211; 703 | 15 % |
| 22 | Saw 1244.5 Hz, 20 Vpp, knobs 0 and 10, strongest inharmonic partial under 16 kHz | -53 dB | 2 dB |
| 23 | Random input 27 Vpp, pin 1 random every 32 samples, 60 s | finite, under 1 V | |

## 8. What the present code does differently, most audible first

`src/dsp/k35.h` and its use in `aphex.c`, at 44.1 kHz.

| # | Today | The machine |
|---|---|---|
| 1 | Only the feedback is bent (tanh, knee at 1.4): the passband stays clean at any level | everything goes through two diode stages. A sine as tall as one saw: H3 -28 dB, as two saws -18, with Drive -12 |
| 2 | Sings from PEAK 0.977, barely | from 0.724, strongly; at PEAK 0.5 the peak is 10 dB, today 0 |
| 3 | The resonance keeps its height until the feedback itself saturates | it shrinks with every volt of input: 15 dB to -2 dB |
| 4 | No even harmonics, no asymmetry, whatever `k35.h` says | cutoff and ringing follow the wave: H2 -30 dB, ring 2 semitones lower on the positive side |
| 5 | Level follows the input | +20 dB in, +11 dB out |
| 6 | PEAK 0: -3 dB at 0.64 of the cutoff; high-pass a plain pole at 1.0 | 0.44 and 1.85: a darker low-pass, a thinner high-pass at the same number |
| 7 | 9.8 octaves of knob | 11.7 |
| 8 | runs at 1x | the diode stages at 1x fold at -30 to -40 dB on loud high notes: 2x needed |
| 9 | Silent, no thump | hiss at -55 dB, thump at a tenth of full level |
| 10 | EG1 opens the filters by default | EG2, node 24 |

The high-pass loop itself is now right in the code (the third-order fault was repaired): same order as the drawing, second zero at 1.00 instead of 1.10 of the cutoff.

**Where being faithful would hurt playing, or change presets**
- Every REV.1 preset with a PEAK of 0.72 to 0.97 would start to sing: Acid Squelch, Acid Seq, Reso Bass, Lead Scream, Resonant Spike, Feedback Howl. Use the mapping of section 6 for old patches, the true knob for new ones.
- Loud patches lose their resonance. That is the sound, but Drive and PEAK then fight: today they add.
- The +31 cents per degree of drift ruins a filter played as an oscillator. Keep it on the `drift` knob, not on by default.
- Hiss and thump: true, and probably unwanted at full. Tie both to `drift` or to one "age" switch.
- Levels: node 18 is 0.09 to 0.34 V. All gain comes later (`audio.md`), do not normalise here.

## 9. Uncertain, with the size of the doubt

1. **BR = 4.21**, from a SPICE model quoted by Stinchcombe. BR 2 to 10 moves the PEAK threshold from 7.9 to 6.8. The cutoff would move by an octave each way, but the trim takes it back.
2. **1S1555 taken as a 1N4148.** A diode with four times the saturation current: singing at 0.16 V instead of 0.25, threshold 8.4. A quarter: 0.33 V, 6.9. This is the largest doubt on level and dirt.
3. **Junction capacitances** 4 and 10 pF: the thump scales with them, within a factor of 2.
4. **4558 at 3 MHz.** 2 or 4 MHz: threshold at knob 9 of 7.2 or 6.2, pitch there -14 or +10 %. Nothing under 3 kHz.
5. **R101**: digits lost in the scan, 4.7k by its twins and by the loop gain. Certain enough.
6. **C26 against C15**: 10 % each way moves the threshold from 5.9 to 8.4. That is real spread between units, not a doubt on the model.
7. Temperature law of BR, and matching of Q1 to Q3: a mismatch of 5 % moves the trim by 0.07 octave and the threshold by about 0.15.
8. Hiss: +-3 dB, from the noise of a 1970s 4558 (12 nV per root Hz assumed).
9. Junction leakage at the lowest cutoffs: 0.1 nA would shift the node by 1 mV at knob 0. Not modelled, and removed by C14.
10. Audio law of the four modulation pots: house law, 15 % at half travel.
11. Time on the Move: not measured, only counted (section 5).
