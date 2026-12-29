# Control: triggers, envelopes, modulation generator, sample and hold

The slow half of the Korg MS-20 (boards KLM-127 and KLM-128) and MS-10, from the drawn parts to a recipe that can be typed in. Reference program: `tools/circuits/control_sim.py`
(about 40 s, prints every number marked [sim]). In C: `src/dsp/ms20/ms_control.h`, proved by `tests/control_check.c` and `tools/circuits/control_compare.py`. Author: Filliformes.

Tags: [read] on the drawing, [derived] calculated, [sim] from the simulation of the drawn circuit, [claimed] printed by someone and not checked, [unsure].

## 1. Sources

| Document | Used for |
|---|---|
| MS-20 service manual, page 4 (KLM-127), page 5 (KLM-128, KLM-129), page 6 and 7 (boards), page 8 (parts list), 10 (calibration) | everything MS-20. KLM-128 board is revision C |
| MS-10 service manual, pages 5 and 6 (diagram), 8 (parts list) | MS-10, and blurred MS-20 values: the envelope is the same circuit |
| Korg's published MS-20 specification (repeated for the MS-20 mini on korg.com) | printed times, levels, 2 octaves per volt [claimed] |
| MC14007UB and MC14069UB data sheets (onsemi) | switch resistance, inverter current |
| T. Stinchcombe, *A Study of the Korg MS10 & MS20 Filters*, 2006 | volts to octaves inside the KORG35 |

## 2. The answers first

1. **HOLD comes after the key, not before the attack.** It keeps the gate on after the key is released (0 to about 17 s, printed 20 s). A short tap still gets its whole attack and decay. It never delays the start.
2. **EG2 starts about 15 ms after the key, EG1 about 8 ms after.** 8.4 ms come from the key detector (R85, C17). EG2 loses 7 ms more: at each new key a one-shot (C43, R191, R192) forces *release* before the attack.
   That empties the capacitor when Release is short (a clean restart), and does nothing audible when Release is long.
3. **Legato gives no new trigger.** The detector only sees "some key is down". A gap under 8.4 ms is not seen either.
4. The attack aims at 8.87 V and is cut at 5.27 V: nearly a straight line. EG2's decay and release and EG1's attack are true exponentials, down to their exact target; EG1's release is one too after the ramp of point 5. **No clamp diode, no residual voltage.**
5. **The start of a slow rise is a straight ramp**, because the P switch of the 4007 has no gate voltage below about 1.5 V. One square root models it exactly.
6. The filter copy of EG2 is `EG2 - Sustain`. **The CUTOFF knob is therefore the cutoff of the held note, always.** At rest the filter sits below the knob by the Sustain voltage.
7. With a short Decay, the decay current lifts the Sustain wiper itself. The filter envelope then falls by up to 65 % in 0.2 ms: a spike, then a tail.
8. EG1 rests at -5 V and tops at 0 V: with EG1 on the pitch, **the held note is in tune** and the rest is flat.
9. One WAVE FORM knob sets triangle shape and pulse width together. The pulse is high while the triangle **falls**. At the slowest rate the triangle leans, 40 % falling and 60 % rising, because of the JFET gate current.
10. The "sample and hold" is a **track and hold**: it follows its input while the clock is above 1.36 V and freezes below.

## 3. Facts

| Fact | Value | Tag |
|---|---|---|
| Key detector compares with | 15 x 1k/34k = 0.441 V; output 13.5 V without a key, -13.5 V with | [read] [derived] |
| Detector delay, on and off | 8.40 ms (tau 9.17 ms, thresholds +-1.35 V) | [derived] |
| TRIG OUT | 5 V to 0 V when a key is down (a "S-trigger") | [read] |
| Trigger jacks | anything pulled below 2.8 V is a key down; EXT TRIG IN drives both EGs, EG1 TRIG IN only EG1; a plug disconnects the keyboard | [read] [sim] |
| One-shot before EG2 | 7.07 ms; 5.1 to 9.3 ms from unit to unit | [sim] |
| HOLD at zero | 2.4 ms after the trigger ends (the 4069 needs that long to charge 10 uF) | [sim] |
| EG2 attack source | 15 V through 470 and 680 ohm: 8.870 V, 278 ohm | [read] |
| EG2 peak | 5.27 V slow attack, 5.41 V fastest; R181 43k, R176 150k, R182 100k and the base of Q21 | [sim] |
| Sustain | 0 to 4.93 V, linear (4.3k, 2.7k across the 10k pot) | [derived] |
| EG1 capacitor | 10 V at rest, 0 V when open (inverted) | [read] |
| EG1 outputs | REV OUT +5 to 0; to pitch -5 to 0; EG1 OUT and MVCA 0 to +5 | [read] [derived] |
| Filter EG2/EXT and MG/T.EXT | 1.89 octaves per volt at the jack, 1.86 from inside; printed 2. MS-10: 2.18 | [derived] / [claimed] |
| Pitch EG1/EXT and MG/T.EXT | 1.18 octaves per volt | [derived] |
| MG | 0.09 to 20.1 Hz, linear in the knob; +-2.70 V triangle, 0 to 4.96 V pulse | [sim] |

## 4. Stage map

```
keys -> IC13 comparator -> C17 (8.4 ms) -> TRIG OUT, EXT TRIG IN --+--> Q22 -> one-shot C43 (7 ms) and HOLD C42 -> IC23 logic -> IC22 switches -> C40 -> IC21 -> node 23 (VCA, 0 to 5.4 V)
                                                                   |                                                             Sustain wiper -> IC20 -> node 24 (VCF) = E - n39, node 25 = n39 - E
                                                                   +--> EG1 TRIG IN -> Q20 -> DELAY C39 -> IC19 -> C38 (10 to 0 V) -> IC18 -> node 28 (/2), node 27 (x -0.75) -> KLM-128
IC14 integrator + IC15 Schmitt -> node 30 triangle -> T.EXT jack -> IC6 -> three MG/T.EXT knobs;  node 29 pulse
```

**EG2 logic** [read, checked by sim]. Trigger off: C42 is charged, IC23 pin 6 is high: release switch on, decay switch off, attack latch reset through D26. Trigger on: pin 8 rises, C41 passes the edge to pin 11, pin 10 falls:
the P switch charges C40. Q21 watches C40: at 5.27 V it turns on, pin 10 rises and stays up (R182 holds the latch): two N switches in series connect C40 to the Sustain wiper through DECAY.

| Situation | What happens |
|---|---|
| Key shorter than the attack, Hold 0 | release from the level reached |
| Same, with Hold | the attack goes on during Hold |
| Fast repeat, Release 0 | 7 ms of release first: C40 falls to 1.6 %, then a new attack |
| Fast repeat, Release above about 2 on the knob | C40 keeps 98 % or more: the attack restarts from the present level |
| New key during Hold | one-shot, then a new attack |
| All times at zero | starts at 7.1 ms after the trigger, 0.55 V at 7.7 ms, peak at 13.1 ms, then falls to Sustain with 10 to 30 ms (see below), release 1.7 ms |
| EG1 with a key shorter than Delay | nothing at all |
| EG1 repeat after a short gap | C39 has 22 ms to empty (R194 3.3k): the second delay is shorter when the gap is under 50 ms |

**Times** [sim, recipe], audio taper of the brief (15 to 17 % at mid travel [unsure], so the middle columns are the weak ones).

| Knob | 0 | 2.5 | 5 | 7.5 | 10 | printed |
|---|---|---|---|---|---|---|
| EG2 attack, 0 V to peak (s) | 0.0062 | 1.07 | 2.12 | 6.31 | 12.6 | 10 |
| EG2 decay tau, Sustain at 5 (s) | 0.030 | 0.60 | 1.16 | 3.43 | 6.83 | 10 |
| EG2 release tau (s) | 0.0017 | 0.57 | 1.14 | 3.40 | 6.80 | 10 |
| release until the VCA shuts, from 4.93 V (s) | 0.0037 | 1.25 | 2.49 | 7.46 | 14.9 | 10 |
| EG2 hold (s) | 0.0024 | 1.25 | 2.51 | 7.76 | 16.4 | 20 |
| EG1 delay (s) | 0 | 0.87 | 1.75 | 5.40 | 11.4 | 10 |
| EG1 attack tau (s), 90 % = 2.3 tau | 0.0010 | 0.55 | 1.10 | 3.30 | 6.60 | 10 |
| EG1 release tau (s) | 0.0034 | 0.55 | 1.10 | 3.30 | 6.60 | 10 |
| Sustain (V) | 0 | 1.23 | 2.45 | 3.67 | 4.93 | 0 to 5 |

The printed "10 s" is 1.5 tau for decay and release. Even at zero, Decay is not instant: 1k, two switches and the resistance of the Sustain wiper itself (2.86k at mid travel, 0 at Sustain 0) give 10 to 30 ms.

**Modulation generator.** Q17 and Q18 are JFETs (2SK30A-O), not transistors and not diodes: current-direction switches driven by the two halves of IC15 through 10M. Each connects one half of VR26 (1M linear).
Falling time uses one half, rising time the other: their sum is constant, so shape does not change the rate (within 0.3 % at 10 Hz; at the slowest setting 0.075 to 0.113 Hz).
R154 (8.2k) limits the fast edge to 0.6 to 1.3 % of the cycle: 0.5 ms at 20 Hz, about 0.1 s at the slowest rate. The rate is linear: 5 Hz at 2.5, 10 Hz at 5, so all slow rates sit in the first millimetres.
R147 keeps the wiper under 11.1 V, so that the closed JFET keeps 2.4 V of reverse bias.

**What the voltages do, knobs at 10** [derived], in octaves from the CUTOFF knob:

| Sustain knob | at rest | at the peak | held | VCA when held | Aphex today, VCA |
|---|---|---|---|---|---|
| 0 | 0 | +9.8 | 0 | silent | silent |
| 1 | -0.9 | +8.9 | 0 | **silent** | -20.0 dB |
| 2 | -1.8 | +8.0 | 0 | -20.1 dB | -14.0 dB |
| 3 | -2.7 | +7.1 | 0 | -13.5 dB | -10.5 dB |
| 5 | -4.5 | +5.2 | 0 | -7.3 dB | -6.0 dB |
| 7 | -6.4 | +3.4 | 0 | -3.7 dB | -3.1 dB |
| 10 | -9.1 | +0.6 | 0 | 0 dB | 0 dB |

(VCA level taken as proportional to E - 0.55 V: R125 100k, R122 1M and one base-emitter junction. The audio section decides the exact law.) EG1/EXT at 10 on the pitch: -5.85 octaves at rest, 0 when open. MG/T.EXT at 10: +-3.18 octaves of pitch, +-5.1 octaves of cutoff.

**What a player hears when Sustain is lowered.** The filter envelope keeps its size (5.3 V from rest to peak) and slides up: less darkness before and after the note, more pluck above it. The held cutoff does not move. The held level falls,
and under about 1.1 on the knob the VCA is shut: silence. If Sustain is lowered during a held note, the filter jumps up at once and comes back with the Decay time.

**Why low sustain once muted held notes in Aphex.** The code used `2 x envelope - 1` for the filter: at 20 % sustain it pulled the held cutoff 60 % of the amount *below* the knob. The real circuit never does that: the held filter term is 0 V.
What the real circuit does have is the VCA threshold. So the faithful routing removes the old complaint in the filter and brings a smaller one in the VCA. Smallest options, both without a new knob:
- **filter**: add one entry `EG2 VCF` (node 24) at the **end** of the two lists `pb_lpf_cv` and `pb_hpf_cv`. The present entries `EG1` and `EG2` stay as they are ("opens only") and old patches load unchanged;
- **VCA**: map the parameter as `Sustain volts = 0.55 + 4.38 x e2_sus` for any value above 0. The held level then follows `20 log(e2_sus)` exactly as today. Faithful is `4.93 x e2_sus`.

## 5. Inventory

Verdicts: **M** modelled (where), **L** lumped (in which constant), **N** none (with the reason in numbers).

### MS-20, KLM-127
| Parts | Job | Verdict |
|---|---|---|
| R141 100k, R88 33k, R87 1k, IC13a 4558 | is a key down? | M `key` |
| R85 1M, C17 0.01 uF, R84 1M, R83 10M, IC13b | delay and hysteresis | M key delay (option) |
| D11, R82 4.3k, R81 2.7k, J32 | TRIG OUT, 5 V to 0 | L logic; N level: no Aphex output |
| R89 4.7k, LED2 | lamp | N 5.7 mA from an op-amp output, no path to a CV |
| R80 100k, J27, D31, D27, R193 220k, R187 100k, R186 33k, Q22, R185 10k | trigger input of EG2 | L threshold 2.8 V |
| IC23 (14069) | hold logic, latch; supply pins not drawn, 0 and +15 V assumed from its loads | M stages; L thresholds 8.0 and 7.0 V at C42 |
| VR34 2MA, C42 10 uF, D30, R190 1M, R188 10M | HOLD | M `H` |
| R189 100k, D29 | lets the one-shot win | M |
| C43 0.022 uF, R191 1M, D28, R192 1M | one-shot | M `os`, 7.07 ms |
| R180 470, R179 680, VR33 2MA | ATTACK source | M 8.870 V, 278 ohm |
| IC22 (14007): pins 11/12/10 P, 12/9/10 N, 5/4/3 N, 8/7/6 N; pins 1, 2, 13, 14 on +15 V | switches | M attack law; L 450 ohm (two N in decay), 150 ohm (release) |
| C40 6.8 uF tantalum | envelope | M `E` |
| IC21 TL081 | follower | N bias under 1 nA into 1M: under 1 mV; offset 3 to 15 mV: under 0.03 dB |
| VR30 1MA (drawn "VR31") | RELEASE | M |
| R178 1k, VR32 1MA | DECAY | M |
| VR31 10KB, R169 4.3k, R168 2.7k | SUSTAIN | M voltage and source resistance |
| R181 43k, R176 150k, R182 100k, Q21, R184 100k, R200 47k, R183 100k | end-of-attack comparator and latch | L 5.27 V, 0.23 ms late |
| C41 3300 pF, D26 | starts and resets the latch | L in the 0.23 ms; start 0.5 us: N |
| R177, R173, R171, R172 100k, R174, R175 10k, IC20 | E - n39 and its inverse | M |
| R161 1k, R170 1k, J23 | output resistors | L x0.980 with both filter knobs connected |
| J20, D24, D23, R156 220k, R157 100k, R158 33k, Q20, R155 2.2k | trigger input of EG1 | L threshold; see doubt 3 |
| VR27 2MA, R194 3.3k, C39 6.8 uF, D25, R167 1M, R166 10M, IC19 (14007) as two inverters | DELAY. R194 makes the zero position instant | M `D` |
| IC19 third pair, VR28 2MA, C38 3.3 uF | ATTACK, to 0 V | M `F`; L 210 ohm |
| R159 1k, R160 2k, VR29 2MA | RELEASE, to 10 V | M 10.00 V, 667 ohm |
| IC18 TL082, R164, R165 2.7k, J11 | buffer, REV OUT = F/2 | M |
| R163 20k, R162 15k | node 27 = -0.75 F | M |
| Q17, Q18 2SK30A-O, R151, R153 10M | direction switches | M; L 400 ohm, 1.3 uA of gate current |
| VR26 1MB, R154 8.2k, C22 0.1 uF, IC14 TL081 | shape, integrator | M |
| R149 20k, R150 100k, IC15 4558 | Schmitt trigger and inverter | M +-2.70 V |
| R147 2.2k, VR25 10KB, R148 (47 or 48 ohm) | FREQ | M |
| R152 4.7k, LED1 | lamp | N |
| R144 1k, J3 | triangle out, into R72 100k and a follower | L x0.990 |
| D14, R145 4.3k, R146 2.7k, J7 | pulse out | M 0 / 4.96 V |

### MS-20, KLM-128
| Parts | Job | Verdict |
|---|---|---|
| R1 1k, R2 2k | EG1 to pitch, -5 to 0 V | M -F/2; L x0.993 (VR16 load) |
| R19 1k, R18 2k, J12 | EG1 OUT, 0 to +5 V | M 5 - F/2 |
| R20 10k, R21 20k | EG1 to the MVCA control (its normal connection) | M 5 - F/2; L 6.7k of source |
| J2, R10 100k, R5 10k, IC2a | S&H input, 0 V when open | M |
| R4 470, F1 2SK30A-GR, C1 0.1 uF | track and hold | M tau 69 us |
| R3 1M, D1 | gate return; open in 10 us | N 0.4 sample; pedestal 0.3 mV |
| IC1 CA3140, VR1 10KB, R11 1k, R7 1k, J8 | output buffer, trimmed offset | N 10 pA: 0.1 mV/s |
| J5, R38 220k, R13 100k, R8 10k, R6 10k, R9 1k, IC2b | clock comparator, 1.36 V; open jack = 4.69 V = follows | M |
| J10, R17 100k, R15 75k, R16 47k, IC3a, IC3b, R14 2.2k, VR2 22KB, R12 10k, R23 470, J16 | MVCA path: x -0.75, then feedback / cell, trimmed to 1 at +5 V | M gain |
| photocoupler, R24 1k | LED and CdS cell | M law [unsure] |
| J15, R22 10k, R25 100k, D2, TR1, R26 1k, R27 33k | 0.90 mA per volt above 0.2 V | M |
| wheel 10KB with a grounded centre tap, J28; momentary switch, J31 | -5 to +5 V, 0 at the centre; a contact to ground | M |
| C3, C4 100 uF | supply | N |

Parts used here but owned by other sections: R78, R130, R79, R131 100k, R91, R129 470k, R76, R128 1M, R95, R96 10k, R97, R98 4.7k, R93, R94 100k, IC12, VR17, VR18, VR23, VR24, VR15, VR16, R38 to R44.

### MS-10: the same envelope with other numbers
| MS-20 | MS-10 | Difference |
|---|---|---|
| R141, R88, R87, R85, C17, R84, R83, R80 | R33, R38, R39, R32, C6, R35, R34, R36 | none |
| D31, D27, R193, R187, R186, Q22, R185 | D14, D21, R128, R129, R133, TR12, R136 | none |
| VR34, C42, D30, R190, R188, R189, C43, R191, D28, R192, D29, IC23 | VR22, C37, D24, R137, R134, R135, C38, R138, D23, R139, D22, IC13 | none |
| R180, R179, VR33, C40, IC22, IC21 | R131, R132, VR21, C35, IC12, IC11 | none |
| VR30 alone | **R124 470 ohm** + VR18 1MA | shortest release tau 4.9 ms instead of 1.7 |
| R178, VR32, VR31, R169, R168 | R127, VR20, VR19, R119, R117 | none |
| R181, R176, R182, Q21, R184, R200, R183, C41, D26 | R122, R121, R125, TR11, R123, R126, R130, C36, D20 | none |
| R177, R173, R171, R172, R174, R175, R161, R170, IC20 | R120, R115, R118, R112, R114, R113, R110, R111, IC10 | the copy goes to the filter **and the pitch** |
| EG1, S&H, MVCA, T.EXT follower | not fitted | |
| MG | D15, D16 (diodes), VR17 100KB, R116 3.3k, C34 1 uF, IC9 4558, R105 20k, R106 100k, VR16 10KB, D18, D19, R107 1k, D17, R108 4.3k, R109 2.7k; R104, D29 lamp (N) | see 6.5 |

## 6. The recipe

One update per 44.1 kHz sample. Units: volts, ohms, farads. **Keep the five slow states (`E, H, F, D, tri`) in `double`**: in `float`, EG1's longest release stops at 9.86 V instead of 10 V (0.08 octave of pitch at full knob) [sim].

### 6.1 Coefficients, only when a knob moves
```c
#define CTL_FS 44100.0
static inline double par2(double a, double b) { return a*b/(a+b); }
static inline double kexp(double R, double C) { return 1.0 - exp(-1.0/(CTL_FS*R*C)); }      /* exact exponential step */

/* P switch of a 4007 charging a capacitor from `top` through R: constant current under 1.55 V, then an exponential */
typedef struct { double A, q0, rk2, irk, g; } psw_t;
static void psw_set(psw_t *p, double top, double R, double C) {
    double rk = R*0.55e-3; p->A = top - 1.55; p->q0 = 1.0 + 2.0*rk*p->A; p->rk2 = rk*rk; p->irk = 1.0/rk; p->g = 1.0/(CTL_FS*R*C);
}
static inline double psw_step(const psw_t *p, double v) {
    double u = v > 1.55 ? v - 1.55 : 0.0;
    return v + p->g*(p->A - (sqrt(p->q0 + p->rk2*u*u) - 1.0)*p->irk);
}
```
Pots in ohms: `Ra` attack, `Rd` decay, `Rr` release, `Rh` hold, `x` sustain travel. 100 ohm is the end resistance of a pot [unsure].
```
EG2   rw = (10k x) || (10k (1-x) + 1658.6)          source resistance of the Sustain wiper
      S  = 5.7857 * 10k x / 11658.6 * 200k/(200k + rw)                     0 .. 4.928 V
      psw_set(att, 8.8696, 278 + 100 + Ra, 6.8u)
      peak = 5.27 + 0.23e-3 * 3.60 / ((828 + Ra) * 6.8u)                   5.41 V at the fastest, 5.27 V otherwise
      kd = kexp(1550 + Rd + rw, 6.8u);  share = rw/(1550 + Rd + rw);  kr = kexp(250 + Rr, 6.8u)      MS-10: 720 + Rr
      kh = kexp((Rh + 309) || 11M, 10u);  Ht = 15 * 11M/(11M + Rh + 309);  kdis = 1 - exp(-1/(FS * 2.3 ms))
EG1   ru = 2300 + Rdelay;  rt = ru || 11M;  Vt = 15 * 11M/(11M + ru);  w = 3300/(rt + 3300)
      kon = kexp(rt + 3300, 6.8u);  koff = kexp(3300, 6.8u);  ka = kexp(310 + Rattack, 3.3u);  psw_set(rel, 10.0, 767 + Rrelease, 3.3u)
```
### 6.2 Trigger, per sample
```c
/* key: 1 while any key is down. This is the key detector only: what comes in at the trigger jacks (and the Trigger button) enters after it */
if (key_delay) { k += 0.0024706*((key ? -12.375 : 12.375) + (trig ? -1.125 : 1.125) - k);    /* C17: tau 9.167 ms */
                 if (!trig && k < -1.35) trig = 1; else if (trig && k > 1.35) trig = 0; }
else { trig = key; k = key ? -13.5 : 13.5; }                     /* so that the option can be switched while a key is down */
trig2 = trig | gate12;   trig1 = trig2 | gate1;                  /* EG2; EG1. EXT TRIG IN drives both, EG1 TRIG IN only EG1 */
again = new_key && !single_trigger;                              /* comfort: a legato note starts again. The circuit does not */
```
### 6.3 EG2, per sample
```c
start = trig2 && (!was2 || again);  was2 = trig2;
os = !trig2 || !key_delay ? 0 : start ? 312 : os;                /* one-shot, 7.07 ms */
if (!trig2) H += kh*(Ht - H);                                    /* C42 fills through the pot */
else if (H > 0.4) H = key_delay ? H - kdis*H : 0.4;              /* D30 empties it to 0.4 V, or at once without dead time */
else if (H > 1e-3) H -= kh*H;                                    /* the pot does the rest */
int g = H < (gate ? 8.02 : 6.98);
if (os > 0) { os--; g = 0; }
if (g && (!gate || (start && !key_delay))) stage = ATT;          /* the second case: a new key during Hold, or a legato note */
if (!g) stage = REL;
gate = g; n39 = S;
switch (stage) {
case ATT: v = psw_step(&att, E); if (v < peak) E = v; else { E = max(E, peak); stage = DEC; } break;
case DEC: E += kd*(S - E); n39 = S + share*(E - S); if (E < 1e-6) E = 0.0; break;     /* stays here for the whole sustain */
case REL: E -= kr*E; if (E < 1e-6) E = 0.0; break; }
node23 = E;  node24 = E - n39;  node25 = n39 - E;
```
There is no separate sustain stage. Start: `E = 0, H = 15, stage = REL`. Never set `E` to zero on a new note. The floors on `E`, `H` and `F` matter: with short times and a held key these states reach denormal numbers within seconds.
The 0.4 V that D30 leaves in C42 is worth 3 % of the Hold time: 384 ms without it, 377 with it, 373 to 379 in the drawn circuit (it depends on how long the key was down).
### 6.4 EG1, per sample
```c
if (trig1 && again) D = 0.15;                                    /* comfort: every note has its whole Delay */
D += trig1 ? kon*(Vt - D) : (D > 0.45 ? koff : kon)*(0.15 - D);  /* C39: D25 and R194 to 0.45 V, then through the pot. Starts at 0.15 */
double v = trig1 ? D + (Vt - D)*w : 0.6;
gate1 = v > (gate1 ? 6.98 : 8.02);
F = gate1 ? F - ka*F : psw_step(&rel, F);                        /* C38: starts at 10. Floor: 0 under 1e-6; 10 above 9.99999 */
to_pitch = -0.5*F;  eg1_out = 5.0 - 0.5*F;  eg1_rev = 0.5*F;
```
### 6.5 Modulation generator
```c
/* when a knob moves. x = FREQ travel (or straight from Hz: V = 0.5497*f), p = share of the cycle that falls */
V  = 13.5*(47 + 1e4*x)/12247;   Rl = par2(2200 + 1e4*(1 - x), 47 + 1e4*x) + 8200;
df = (V + 1.3e-6*Rl)/(Rl + 400 + 1e6*p)    /(1e-7*FS);           /* volts per sample, falling */
dr = (V - 1.3e-6*Rl)/(Rl + 400 + 1e6*(1-p))/(1e-7*FS);
/* per sample; late = part of the sample after the turn, 0..1 */
if (hi) { tri -= df; if (tri <= -2.7) { late = (-2.7 - tri)/df; hi = 0; tri = -2.7 + late*dr; } }
else    { tri += dr; if (tri >=  2.7) { late = (tri - 2.7)/dr;  hi = 1; tri =  2.7 - late*df; } }
pulse = hi ? 4.96 : 0.0;                                         /* on the turning sample: weight the two levels by late */
```
MS-10: same loop, with C = 1 uF and currents through one diode. `Vb = 0.04529 ln(1 + (12.9/10k)/2.52n)` = 0.5954 V, `Vw = Vb + x (13.5 - Vb)`, `R = 3.3k + 10k x (1-x) + 100k p` (rising: `1-p`), then solve
`i R + 0.04529 ln(1 + i/2.52n) = Vw` (Newton in the diode voltage; repeating `i = (Vw - ...)/R` diverges for small currents); `df = i/(1e-6 FS)`. Range 0.44 to 22.5 Hz [sim]: it cannot go as slow as the MS-20. Fast edge 3 to 6 % of the cycle.
### 6.6 Sample and hold, MVCA, wheel
```c
if (clock > 1.36) sh += 0.2800*(in - sh);                        /* tau 69 us; follows, then freezes */
I = max(0, 0.90*(Vc - 0.2));                                     /* mA in the LED, clamp at Vc = 0 (D2) */
gm += (target(I/4.30) - gm)*(rising ? 1/(FS*0.008) : 1/(FS*0.060));   out = in*gm;      /* target(u) = u^0.9; all three numbers [unsure] */
```
Wheel: volts = +-5 at the ends, exactly 0 over a small centre zone (take 3 % of the travel [unsure]).

Solver: none, no iteration, no division per sample. The square root's argument is always at least 1. **Cost** [derived]: EG2 up to 20 operations and one root, EG1 the same, MG 6, the rest 15: under 80 per 44.1 kHz sample, an estimated 10 to 20 us per block
of 128. The section stays at 1x: nothing here is faster than the pulse edge (27 V at 1 V/us, about one sample).

**Accuracy of the recipe against the drawn circuit** [sim]: medium settings, E within 0.01 V, filter copy 0.006 V rms, EG1 0.017 V rms; all knobs at zero, E 0.02 V rms and peaks 0.24 ms apart (13.29 against 13.05 ms after the trigger); hold 377 ms against 373 to 379.

### 6.7 Where a click would appear
| Place | The real circuit | Do |
|---|---|---|
| Start of a note | 1.0 V/ms at the fastest, and the VCA needs 0.55 V to open: 0.6 ms of silence, then a 6 ms rise | the recipe already does it (0.022 V per sample). No extra smoothing |
| End of a note | tau 1.7 ms (MS-10 4.9 ms), 0.065 V per sample at most | same. The present 0.2 ms smoothing of the VCA can go |
| New note on a sounding one | continues from the present voltage | never zero `E` or `F` |
| Peak, Decay near 0, filter copy | a drop of up to 65 % in 0.2 ms: 3.5 octaves at full amount | it is real. The filter rounds it. Keep it |
| Sustain knob | continuous pot; the filter copy follows at once | host steps would be heard: glide `S`, `rw` over 20 ms |
| MG pulse and saw edges on the filter or pitch | 27 us; 0.5 ms at 20 Hz | weight the turning sample |
| S&H steps | 69 us, 3 samples | already in the recipe |

## 7. Aphex parameters

| Parameter | Map to the circuit | Ends, and what the knob cannot reach |
|---|---|---|
| `e2_atk` T | `Ra = max(0, T/6.30e-6 - 1700)` | true time to the peak: 6.2 ms at the least. Today the top comes after 3.04 T: multiply stored values by 3.04 to keep old patches as they sound |
| `e2_dcy` T | `Rd = max(0, T/(2.3 x 6.8u) - 1550 - rw)`: 90 % of the way after T | never under 10 to 30 ms |
| `e2_sus` | volts = 4.93 x value (faithful) or 0.55 + 4.38 x value (comfort) | |
| `e2_rel` T | `Rr = max(0, T/(2.2 x 6.8u) - 250)`: silent after T from full level | 3.7 ms at the least. A note held at a lower Sustain ends sooner |
| `e2_hold` T | `Rh = 1e7 (sqrt(1 + 0.2 T/7.62) - 1)` | **after** the key. 20 s needs 2.35M, above the 2M pot but inside its tolerance |
| `e1_delay` T | `Rdelay = max(0, 1e7 (sqrt(1 + 0.2 T/5.15) - 1) - 800)` | |
| `e1_atk`, `e1_rel` T | `R = max(0, T/(2.3 x 3.3u) - 310)`, `- 1017` | the machine reaches 90 % after T, and has no end stop |
| `mg_freq` | keep the present law in Hz, then `V = 0.5497 f` | the panel is linear, 0.1 to 20 Hz. Aphex goes from 0.05 to 40; 0.05 Hz needs V under the 52 mV of R148 |
| `mg_shape` | `p = mg_shape` (0 rising saw, 0.5 triangle, 1 falling saw) | clamp nothing: R154 is the limit |
| `mg_pw` | on the machine it **is** `mg_shape`: high share = p, wide with the falling saw, narrow with the rising saw | default: follow `mg_shape`. When moved away from 0.5, use it as a second VR26: pulse high for the first `1 - mg_pw` of the cycle, counted from the top of the triangle |
| `lpf_eg`, `hpf_eg` | share of the voltage that reaches the 100k resistor. 1.0 = 9.78 octaves from the held level to the peak at Sustain 0: the same as today's 9.81 | the panel pot has an audio taper; Aphex's linear amounts carry over unchanged |
| `lpf_mg`, `hpf_mg` | 1.0 = +-5.1 octaves; today +-9.81 | multiply stored amounts by 1.92 |
| `vco_mg`, `vco_eg` | 1.0 = 3.18 and 5.85 octaves; today 1 octave | with the audio taper and the 100k load, half the knob gives 0.9 octave of EG1. To keep old patches, divide stored amounts by 3.18 and 5.85, then undo the taper |
| `ms10_mode` | EG2 only, node 24 into filter and pitch, R124, the diode MG | today the MS-10 filter still listens to EG1 |

The formulas for `Ra`, `Rh`, `Rdelay` and the EG1 release are first guesses (`Ra` for 20 ms plays 17). `ms_ctl_ohm_*()` in the header solve the time laws of the recipe: played times within 0.2 % from 20 ms up. `ms_ctl_mg_travel(Hz)` does the same for the MG and
counts the gate current, which slows the lowest rates: `V = (kf + sqrt((kf)^2 + 4 a^2))/2`, `k = 1.08e-6 (Rl + 400 + 500k)`, `a = 1.3 uA x Rl`.

**Features the machine does not have, one place each**
| Feature | Attach |
|---|---|
| `sh_rate` | a second MG clock at the S&H clock jack, with a narrow pulse: then it samples, as today. R154 would allow 1 % of the cycle, but at 0.05 Hz that is 0.2 s of audible noise at every step: take 0.5 ms at every rate (the fast edge at 20 Hz, 7 time constants). Source: the white noise at the input jack |
| `sh_smooth` | a capacitor after R7, tau = 0 to 50 ms: the hold stays exact, only the output glides |
| `mg_depth`, `mw_mg` | the MVCA, between node 30 and the T.EXT jack: triangle only, not the pulse. Its control jack is normally connected to EG1: **that is the machine's own delayed vibrato**, and the place for the unused `mg_delay` |
| `mw_filt` | a fifth 100k into the summing node of IC12 (patching the real wheel would disconnect EG2) |
| `Wheel` in the jacks | 0 to +5 V for a mod wheel that rests at 0. Today `2 x wheel - 1` puts -100 % on the pitch or cutoff at rest |
| `Trigger` button | the momentary switch into EXT TRIG IN: closed until the decay has settled, then open. HOLD applies |
| `pb_eg1_trig`, `pb_eg12_trig` | a source above its threshold closes the contact. On the machine the keyboard is then disconnected; keep it connected, playing suffers otherwise. Worth adding: `MG Pulse`, which on the machine triggers when the pulse goes **low**, as the triangle starts to rise |
| velocity | on the VCA **after** its threshold: a scaled envelope voltage would shorten soft notes and mute the softest |

**In the assembled engine** (`ms_engine.h`, after an independent reading of the drawings, 2026-12-29; proved by `tests/join_check.c`)
- *Trigger jacks.* J20 and J27 are switched: a plug takes the envelopes off the keyboard. In Aphex a key still plays them until the contact closes for the first time during the note; from then on the contact alone drives them, so an MG pulse repeats the envelope while a key is held.
- *`keys` = MS-20 Slow.* The keys section gives the 8.4 ms of the detector, `one_shot` adds the 7 ms of C43 in front of EG2 only: EG1 opens after 8.4 ms, EG2 after 15.4.
- *Octaves per volt.* 1.89 at the jacks of the first MS-20 (2.18 on the MS-10). R161 is counted once, as the 0.98 on node 24.

## 8. Tolerance and temperature (to replace the invented envelope drift)

Resistors 5 %, tantalum 20 %, film 10 %, pots 20 %, inverter thresholds 6 to 9 V; 10 000 draws [sim].

| Quantity | Spread, rms | 95 % of units | Temperature |
|---|---|---|---|
| Attack time | 18 % | -30 to +42 % | +0.05 %/K [unsure] |
| Decay, release, EG1 times | 16 % | -28 to +35 % | same |
| Hold, delay | 24 % | -38 to +59 % | same |
| Peak | 0.19 V (0.3 dB) | | -3.4 mV/K |
| Sustain at 10 | 0.18 V (0.3 dB) | | under 0.01 %/K |
| MG rate | 13 % | -20 to +29 % | under 0.05 %/K |
| MG lean at the slowest rate | falling share 0.35 to 0.44 for 5 mV of offset | none left above 1 Hz | |
| Octaves per volt | about 6 % [derived] | | -0.34 %/K |

The two envelopes vary **independently** (own capacitors and pots). Aphex has one factor of 2.5 % rms for both. The times do not wander during a note.

## 9. Acceptance numbers for the C code

"key" = key contact, "trig" = output of 6.2. Pots in ohms so that no taper enters.

| # | Test | Expected | Tolerance |
|---|---|---|---|
| 1 | Key delay on: key to trig, on and off | 8.40 ms | 0.05 ms |
| 2 | Key delay on: a 5 ms gap between two keys | no new trigger | |
| 3 | Key delay on: trig to the first rise of E | 7.08 ms | 0.05 ms |
| 4 | Key delay off: key to the first rise of E and F | the same sample | |
| 5 | All zero, Sustain 5: E passes 0.55 V after the rise starts | 0.57 ms | 0.1 ms |
| 6 | All zero: rise to the peak; peak | 6.0 ms; 5.41 V | 0.3 ms; 0.03 V |
| 7 | Attack 200k: E at 1.0 V, 2.7 V, peak (from the rise) | 0.196, 0.540, 1.278 s; 5.27 V | 1 %; 0.02 V |
| 8 | Decay 100k, Sustain 5: time to 1/e of peak - S | 0.710 s | 1 % |
| 9 | Sustain 5 and 10, settled | 2.446, 4.928 V | 0.01 V |
| 10 | Release 0: from 2.45 V to 0.55 V (MS-10) | 2.5 ms (7.3 ms) | 0.3 ms |
| 11 | Release 50k, from 2.70 V to 0.55 V | 0.545 s | 1 % |
| 12 | Hold 50k: trig off to release | 0.38 s | 4 % |
| 13 | 50 ms tap, Hold for 1 s | release at 1.05 s, full attack and decay played | 1 % |
| 14 | Filter copy, Sustain 5: rest, settled, top | -2.446, 0.000, +2.96 V (attack 0) | 0.02 V |
| 15 | Same, Decay 0, 0.3 ms after the peak | 1.05 V | 0.1 V |
| 16 | EG1: rest, open (pitch output) | -5.000, 0.000 V | 0.005 V |
| 17 | EG1 delay 20k, first key | 107 ms | 3 % |
| 18 | EG1 attack 100k: F from 10 to 1 V; release 100k: F from 0 to 5 V | 0.762 s; 0.241 s | 1 % |
| 19 | EG1 longest release after 60 s, pitch output | within 1 mV of -5 V | |
| 20 | MG x = 0.5, p = 0.5 | 10.07 Hz; falling share 0.499 | 0.5 % |
| 21 | MG x = 0, p = 0.5 | falls 4.39 s, rises 6.69 s | 1 % |
| 22 | MG x = 1, p = 0 | 20.07 Hz, fast edge 0.51 ms | 1 % |
| 23 | MG levels | +-2.700 V; 0 / 4.96 V, pulse high while falling | 0.01 V |
| 24 | MS-10 MG at 0, 0.5, 1 | 0.441, 10.89, 22.5 Hz | 1 % |
| 25 | S&H: 5 V step at the input, clock high; clock low | 63 % in 69 us; frozen, no droop | 1 sample |
| 26 | Filter shift at EG2/EXT = 1: per volt of node 24 | 1.86 octaves (MS-10 2.16) | 1 % |

## 10. Doubts, with their size

1. **Pot tapers**: 15 % at mid travel is an assumption. Another audio pot moves the middle of the time tables by up to a factor 2; the ends do not move. Aphex shows seconds, so it hardly matters.
2. **End resistance of the pots**, 100 ohm. At 1k the fastest attack is 10 ms and the shortest release 7 ms.
3. **Gain of Q20**. With hFE 290 or more (the usual range of rank S, from memory, not confirmed by a data sheet) Q20 saturates and EG1 closes at once. With 200, its collector rests at 5.2 V, EG1's release starts **30 ms late** [sim] and the delays are shorter [derived]. The recipe assumes the first.
4. **Threshold of the 14069** (6 to 9 V): the one-shot is 5.1 to 9.3 ms, hold and delay move by about 25 %.
5. **P switch under 1.5 V**: threshold and body effect come from typical curves and a student measurement. Size: 1 to 3 % of a slow attack time.
6. **Wheel**: the diagram connects its ends to +15 and -15 V; Korg prints +-5 V. No series resistor is on the board. Probably the wheel uses a third of the track. Used: +-5 V.
7. **R148** reads "48 ohm"; 47 is the standard value. 2 % on the slowest rate only. 470 is excluded: it would stop at 0.9 Hz, printed 0.1.
8. **Photocoupler**: no data sheet for the HTV P873-G35-201B. The two speeds and the 0.9 power are guesses. It only shapes how vibrato fades in.
9. **VCA threshold** 0.55 V: +-0.05 V, belongs to the audio section. It decides from which Sustain a held note is silent (10 to 12 %).
10. **Octaves per volt**: derived 1.89, printed 2; the filter section has the last word.
11. **Clock polarity of the S&H**: read from the comparator's pins (5 is +). A user test of a commercial emulation says the same: it holds while a key is down. Korg only prints "to ground".
12. **White noise into the S&H**: C1 follows only up to 2.3 kHz, so held steps are 4 to 7 dB smaller than the noise. The exact figure needs the noise bandwidth.

## 11. What the present code does differently, loudest first

1. **HOLD is on the wrong side.** `env2_step_hadsr` waits at 0 V before the attack. The four presets that use it (Endless Hold 20 s, Slow Evolution 8 s, Tape Hiss Drone 15 s, Modular Hum 18 s) stay silent that long, and make **no sound at all** if the key is released
   before. The faithful version starts at once and rings on after the key. The comments in `aphex.c` and `CLAUDE.md` that call this the MS-20's behaviour are wrong.
2. **The filter follows EG1, which has no decay.** With the Init amount of 0.6 the filter opens by 5.9 octaves and stays there until the key is released: no pluck, and EG2's Decay and Sustain do not touch the tone. On the machine it falls back to the knob.
   Being faithful changes **every** preset with an `lpf_eg` amount: brighter peak, darker hold.
3. **EG1 on the pitch holds the note sharp** by up to 1 octave (Sync Howl, Laser Zap, Stutter Glitch). The machine holds it in tune and rests flat.
4. **Decay and release are straight lines; attack lasts 3.04 times the time shown.** An exponential release is 13 dB down after 1.5 tau and ends at the VCA threshold. The old complaint about exponential releases that never end does not apply: the circuit has a real end.
5. **`Wheel` in the jacks sits at -100 % at rest.**
6. **MS-10 mode uses EG1 for the filter**, an envelope the MS-10 does not have, and none for the pitch.
7. **MG amounts**: 1.9 times too strong on the filters, 3.2 times too weak on the pitch.
8. **MG pulse**: high while the triangle rises (inverted), width separate from the shape. No fast-edge limit: the present saw jumps in one sample.
9. **Low sustain**: at 10 % Aphex still gives -20 dB, the machine nothing. Reso Bass and Techno Pulse (10 %) would lose their held level, FM Bass, Picked Bass and Vintage EP (15 to 20 %) 6 dB or more. Use the comfort map.
10. **Each legato note retriggers both envelopes.** The machine does not.
11. **S&H** takes an instant random value of uniform spread. The machine follows noise, then freezes.
12. **One tolerance factor of 2.5 %** for both envelopes, against 16 % each.
13. **No dead time.** The machine is 15.5 ms late on EG2 and 8.4 ms on EG1.

**Where being faithful hurts playing.** Item 13: keep the delay as an option, off; the switch also removes the one-shot, and both envelopes start together. Item 9: use the comfort map. Item 10: single trigger as an option, because pads and sequencers overlap notes.
Item 2 is the one real decision: it is the sound of the machine, and it moves the whole library.
