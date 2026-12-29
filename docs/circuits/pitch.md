# Pitch: keyboard, portamento, CV inputs, exponential pairs, saw cores

One section of the MS-20 / MS-10 study for Aphex: from the key contacts to the saws at nodes 10 and 11.
Reference numbers: `tools/circuits/pitch_sim.py` (labels A1 to K1 below are its output lines; 45 to 65 s, or `fast` for the closed forms only).

Tags: [read] on the drawing or in the manual, [derived] computed from drawn values, [sim] transistor-level simulation, [claimed] a specification or a third party, [unsure].

**Limit of the evidence.** No real unit was measured. The simulation uses drawn values, but transistor and diode parameters are assumptions. The recipe's constants were fitted to that same simulation, so
"recipe against simulation" proves the simplification, not the machine. Two observations agree with it without proving it: the top key at 8' comes out within 1.3 % of 1046.5 Hz before any trim,
and R202, a late addition to the board, cuts the worst scale error from -9.4 to -5.5 cents, where the service manual allows ±10 (line B1): a good reason for it to exist.

## 1. Sources

| Source | Pages used (PDF page) |
|---|---|
| Korg MS-20 service manual, boards KLM-127 and KLM-128A | 2 specification, 4 diagram, 6 board, 8 parts, 9 calibration |
| Korg MS-10 service manual, boards KLM-126B and KLM-130A | 5 and 6 diagram, 8 parts, 10 calibration. Crisp: used to settle MS-20 values |
| 2SA564 reissue data sheet (Foshan Blue Rocket, 2016) | Cob 3.5 pF, rank S 260 to 520, VEBO 5 to 7 V |
| 2SK30ATM (Toshiba), seen through a search summary only | GR 2.6 to 6.5 mA, O 0.6 to 1.4 mA, Crss 2.6 pF, Ciss 8.2 pF, gate leakage 1 nA maximum |
| J. Pekonen, thesis, Aalto 2014, eq. 3.2 | the 4-point step kernel, through the house notes |

Not found: data sheets of the 2SC1583 and 2SC1685, any schematic of the MS-20 mini or MS-20 Kit (sync and FM switches).

## 2. Facts

| Fact | Value | Tag |
|---|---|---|
| Keyboard | resistor ladder between keys, +15 V fed to the pressed key: **the highest key wins** | [read] |
| KBD CV, keys C1 C2 C3 C4 | 1.0485, 2.0965, 4.1941, 8.3883 V: 1 octave = twice the voltage | [derived] A1 |
| Pitch of the 37 keys at 8' | 130.8 to 1046.5 Hz (MIDI 48 to 84) | [derived] |
| Trigger | one gate for "any key down". Overlapped keys do **not** retrigger | [read] |
| Saw node inside the core | falls in a straight line from 13.80 V to 7.36..7.45 V, then jumps up | [sim] G1 |
| Flyback, 10 to 90 % | 0.36 µs (VCO 1), 0.18 µs (VCO 2) | [sim] |
| Nodes 10 and 11 | falling saw, +2.92 to -2.90 V (5.83 Vpp); +2.95 to -2.92 V (5.87 Vpp) | [derived] E1 |
| FREQ and TOTAL inputs, knob at 10 | 1.178 octave per volt at 27 °C, positive = up | [derived] C1 |
| MASTER TUNE | ±212 cents. The specification says ±100 | [derived] against [claimed] |
| VCO 2 PITCH | ±1338 cents, not quite linear. The specification says ±1 octave | [derived] C4 |
| Portamento | time constant 0.2 to 440 ms. The specification of a later model says 10 s maximum | [derived] against [claimed] |
| Calibration tolerance | C keys ±2 cents at 8', ±10 cents on the other scales, rail ripple 2 mVpp | [read] |

## 3. Inventory

Verdicts: **model** (own line in the recipe), **lumped** (inside the named constant), **none** (with the number that proves it).

### MS-20

| Parts | Value | Job | Verdict |
|---|---|---|---|
| Keyboard ladder: 403 x 18, 427 x 18, 61.9k x 18 | 1 % metal film | equal-tempered divider | model: `cv_key`. Ideal parts err by -0.5 to +0.2 cents (A2). The parts list shows 17 of the 61.9k, the drawing needs 18 [unsure] |
| last 403 (ordinary part) | | top key to node 1 | lumped, `cv_key` |
| 6.8k at the lowest key | | ends the ladder | none: the pressed key is tied to +15 V, nothing to its left can move the output (0 cents) |
| R33 68k, VR4 100k | | octave trim, 47 cents over 3 octaves | lumped, `cv_key` (calibrated: 46.1k) |
| R34 2.94k, R35 4.27k, IC4a (4558) | | divide by 1.6885, buffer | lumped, `cv_key` |
| R30 680, VR10 2M A | | portamento | model |
| Q23 2SK30A-GR | on about 225 ohms | hold gate | model (hold); its resistance lumped in 905 ohms |
| R31 10M, C7 100p | 1.1 ms | gate opens slowly | lumped, key timing table (option) |
| C6 0.22 µF polypropylene | | portamento and memory | model |
| IC5 CA3140, VR3 10k, R32 1k | | buffer, offset trim (low keys) | lumped, `cv_key` (+3.1 mV) |
| R46 100 | | output of KBD CV | model: one factor. Changing one VCO's scale pulls the other by 1.5 cents at most (B3) |
| R207 22M | | small current when the jack is open | none with the keyboard (0.11 cents). With "None" in the jack it leaves the VCOs at 11.8 Hz (11.4 in line B4, which leaves out the calibrated offset of IC3) |
| J26, J33, J24 | | CV IN 1+2, CV OUT, CV IN 2 | model: J24 **replaces** the keyboard for VCO 2, it does not add |
| R25, R27, R26, R24, R23 to R20, SW-2 | 8 x 100k, 0.1 % | VCO 1 scale: 100k (4'), 200k, 400k, 800k (32') | model |
| R41, R54, R52, R53, R48 to R51, SW-3 | same | VCO 2 scale: 100k (2') to 800k (16') | model |
| R201 1k, R203 220k, R202 10M; R204, R205, R206 | | +6.79 nA into the summing node | model |
| IC3, IC7 TL081; VR2, VR5 10k; R29, R42 2.2k | | current source loop, low trim | model (offset). Output limit -13.5 V: 1.28 mA in all |
| C5, C8 100p with R28, R45 10k | | loop speed | none: 1 to 6 µs up to +2.2 octaves, 17 µs at +4 |
| D5, D6 | | clamp when the CV goes negative | model: current is never below 0 |
| Q6, Q7 2SC1583 | matched pair | exponential ratio | model, plus 1.0 ohm of base resistance |
| R18 100, R19 470k, VR1 | ±214 cents | VCO 1 high trim | lumped, `TRIM1` |
| R47 100, R56 470k, VR6 | ±214 cents | VCO 2 high trim | lumped, `TRIM2` |
| R55 75k, VR12 100k B (the diagram prints VR2 by mistake, the board says VR12) | | PITCH | model |
| R71 10k, R72 100k, IC6b, J4 | | TOTAL buffer | none: bias current moves it under 1 mV, 1 cent |
| VR15, VR16 100k A; R43, R44 100k; J6 | | FREQ amounts | model, wiper loading included |
| R36 10M, VR11 | | MASTER TUNE | model |
| R39 110k, R37 33k, IC4b, R40 5.11k, R38 100 | | sum, x -1.1, divide by 52.1 | lumped, 1.1783 octave per volt. Clips at 14.5 octaves: never |
| Q5, Q8 2SK30A-O | | cascode: hides the saw from the pair | lumped: ramp straight, see G1 |
| R15, R59 10k | | isolates the core, sets the ceiling | model as a clamp: 26 kHz (VCO 1), out of range |
| C2 6200p, C11 3000p, polystyrene | | the ramp | model |
| R17, R16, R57, R58 427 | | threshold at half the rail | lumped, `S0` |
| Q2 to Q4, D4; Q9 to Q11, D7 | | reset latch; Q2 cancels the threshold's temperature drift | lumped, period law |
| C3, C10 0.1 µF; C4, C9 10 µF | | local supply | none: under 0.1 cent (section 7) |
| Q1, Q12 2SK30A-GR; R14, R60 10k | | follower, gain 0.915 | lumped, 5.83 and 5.87 Vpp. Bend 30 mV at mid ramp (0.5 %), under 0.001 dB on any harmonic |
| +18 V line on the followers' drains | unregulated | | none: about 3 mV per volt of ripple, near -68 dB for 0.8 Vpp [unsure] |
| C1, C12 10 µF; R13, R61 10k | 1.69 Hz | coupling | model |
| R141 100k, R87 1k, R88 33k, IC13a | 0.44 V | "any key down" comparator | model (logic) |
| R85, R84 1M, C17 0.01, R83 10M, IC13b | 8.4 ms | clean gate | model, option |
| D11, R82 4.3k, R81 2.7k, J32 | | TRIG OUT: 4.94 V at rest, 0 V with a key down | model (logic) |
| R89, LED 2; R80 | | lamp; feed to the EG section | none; other section |
| C21 0.001, R142 68k, R143 3.3M, C20 22p, R140 6.8k, Q16, C19 0.022, R139 100k, Q15, Q14, R135, R137 100k, C18 1 µF, R136, R138 47k, D12, D13 | | detects **any** change of key and closes Q23 for some ms | lumped, key timing table (option) |
| R86 47k, one unnumbered diode, Q13, R133 100k, R134 4.7k, R132 6.8k | gate at about -5 V | closes Q23 when no key is down | model (hold) |

### MS-10: differences only

Same circuit, other numbers (MS-20 number in brackets). Everything not listed is the same part and verdict.

| MS-10 parts | Difference |
|---|---|
| Ladder, 32 keys F to C: 427 first, then 403; shunts on odd keys | lowest F 1.396 V, top C 8.385 V (A3) |
| R17, VR1, R24, R23, IC1a, R22, VR7, F2, R25, C5, C4, IC3, VR5, R14, R101, 22M (R33 to R46, R207) | same values. 0.0047 µF on IC3's supply pins: none, it only decouples |
| R74, R2, R3, R1, R4 to R7, SW-1; C2, IC4, VR4, R13, R11, D2 (IC3 group) | scale 4', 8', 16', 32'. **No 6.79 nA**: -9 cents at 32' instead of -2 |
| TR4 (Q6): bases swapped, one grounded | same law, tuning all goes through IC1b |
| VR10, R15 (MG); VR9, R16 (EG or jack); R18, R19, R10, R8 | same 1.178 octave per volt |
| R9 10M, VR2 | high trim, ±212 cents, before IC1b |
| **VR6 PITCH, R20 1.5M, R21 10M, D3, D4** | ±1379 cents with a flat spot at the centre: about half slope over the first 1 % of travel |
| **R12 33k** (10k), F1, C1 6200p | pitch ceiling **8.3 kHz** [sim] |
| R73, R75, TR1 to TR3, D1, C21, C22 | same latch |
| F3, R77 10k, C23, R78 4.7k + R79 6.8k | follower load 11.5k, corner 1.35 Hz |
| C7, R37, R44, C8, TR6, R45, C9, R46, TR7, TR8, R42, R43, C10, R40, R41, D6, D7, D5, R31, TR5, R30, R26, R27, R33, R38, R39, IC2, R32, C6, R35, R34, D8, R29, R28, R36 | same trigger detector, same values. One lamp only in the machine, not here |

## 4. Stage map

| Stage | Law | Range |
|---|---|---|
| Ladder, IC4a | `cv = 8.3883 * 2^((key - 84)/12)` V, highest key down | 1.05 to 8.39 V |
| Portamento, hold | `C6 dv/dt = (cv - v)/(905 + 2M w(x))` with a key down, frozen without | 0.2 to 440 ms |
| Current source | `I1 = (v - vos)/R + 6.79 nA`, R = 100k to 800k | 1.3 to 84 µA |
| Exponential pair | `I = I1 * 2^u`, `u` = sum of base voltages / 17.92 mV | up to about 1 mA |
| Core | period `= C S(I)/I + t`, S near 6.4 V | about 1 Hz to 26 kHz |
| Follower, coupling | x 0.915, high-pass 1.69 Hz | 5.83 Vpp |

**Where the nonlinearities sit.** Volts to hertz is linear, so tracking has no temperature error. Only modulation, MASTER TUNE and PITCH pass through the exponential.
The core is nearly perfect: `S` moves by 1 % from 1.3 to 336 µA, because the threshold falls slowly at low current while the reset time costs more at high current.

**Extremes.** Going up, the law loses 6 cents at +1 octave above the 4' top key, 26 cents at 9.8 kHz, 83 cents at 20.6 kHz, then stops at 26 kHz (R15). The MS-10 follows to about 6 kHz and stops at 8.3 kHz (R12).
Going down it holds to 20 Hz (-16 cents after 6.7 octaves). VCO 2 can jam: above some current its latch never opens and the oscillator stops until the pitch drops.
That happened at 18 to 103 kHz depending on the assumed transistors, so above hearing: not modelled.

## 5. The questions, answered

1. **Does the held pitch droop?** Hardly. 50 pA of leakage gives -0.38 cents/s at the lowest key, -0.05 at the highest; the data sheet's worst case (1 nA) gives -7.5 and -0.9 (D3).
   At the instant of release it drops by 3.2 cents at C1 and 0.2 at C4 [sim], because IC4a falls before Q23 has closed.
2. **Portamento.** 440 ms time constant at most; three octaves up take 2.5 s to be within 5 cents, three octaves down 3.4 s (D2). It is **exponential in volts, so in hertz**: going up, half the musical interval is passed after 133 ms, going
   down after 591 ms. **Releasing the key freezes the glide where it is.** The next key glides from there, detached or not.
3. **Overlapped keys.** High-note priority. Releasing the top key returns to the lower one, without retrigger. The change waits 2.8 ms for a semitone and up to 11 ms for three octaves [sim]. A gap shorter than 8.4 ms between two keys gives no new trigger.
4. **Order of events on a key press.** The envelopes start 8.4 ms after the contact and the pitch arrives at 8 to 9 ms, settled by 10 to 12 ms: the first 1 to 3 ms of a note still carry the old pitch [sim].
5. **Tuning after calibration** (cents at C1 C2 C3 C4, then the worst key) [sim + derived] B1:

| | 32' | 16' | 8' | 4' | 2' |
|---|---|---|---|---|---|
| VCO 1 | -2.2 -5.5 -4.5 -2.9, worst -5.5 | -1.7 -3.5 -2.3 -1.0, worst -3.5 | 0 -1.5 -0.6 0, worst -1.5 | +1.6 -0.2 0 -0.5, worst +1.6 | |
| VCO 2 | | +0.4 -2.8 -2.3 -1.2, worst -2.9 | 0 -1.7 -0.8 0, worst -1.7 | +0.9 -0.4 +0.2 +0.3, worst +0.9 | +1.7 +0.1 +0.1 -1.0, worst +1.7 |

6. **Saw shape.** Straight falling ramp, one clean step up. At 88.2 kHz (11.3 µs per sample) a 0.36 µs flyback is an ideal step. The only visible defect is C1: a sag of 4.1 % of the swing at 32.7 Hz, 1.0 % at 130.8 Hz (E2).
7. **Soft locking between the VCOs.** None from the drawn supply network: a reset moves the other oscillator by 0.05 µs or less, **under 0.1 cent**, even with 6 ohms in the 10 µF capacitors (I1). Wiring on the board is not modelled.

## 6. Recipe

Volts, seconds, µA. `fs2 = 88200`. Control runs per 44.1 kHz sample, the cores at 88.2 kHz with `dt` interpolated between two control samples.

### 6.1 Keys (event code)

```c
/* held[]: all keys down. note = MIDI number at 8', without the octave switch */
if (any key down) note = highest(held);     /* none left: keep note and cv_key. Option "Last": the newest key, as today */
gate = any key down;                        /* EG trigger only on the 0 -> 1 edge; option "Multi": every note */
cv_key = 8.3883f * exp2f((note - 84) / 12.0f) * exp2f(key_err[note] / 1200.0f);
```
Outside the 37 keys the same law continues (an extension: the real CV ends at 8.39 V). `key_err` is the unit's own temperament, section 8.

### 6.2 Control, per 44.1 kHz sample

```c
/* portamento and hold. The state is the distance d still to go, not the voltage */
tau = (905.0f + 2.0e6f * w(x)) * 0.22e-6f;        k = expf(-1 / (tau * 44100));     /* when the knob moves */
/* on a new key: d += old cv_key - new cv_key */
if (gate) d *= k;                                 /* key up: frozen */
vcv = cv_key + d;                                 /* optional leak, 50 pA: d -= 6.6e-7f once per block with the key up */

/* exponential inputs, in octaves; v8 = TOTAL jack, v6 = FREQ jack, volts */
u  = kT * 1.1783f * (v8 * wl(x_mg) + v6 * wl(x_eg));      /* kT = 300 / T */
u += kT * master_cents / 1200;                            /* knob: +-212 cents */
u1 = u - 0.0190f;                                         /* TRIM1 */
u2 = u - 0.0535f + kT * pitch_oct(x_pitch) + kT * detune / 12;    /* TRIM2 */
```
- **Do not write `vcv += g (cv_key - vcv)` in float32**: at 440 ms and 8.4 V the steps fall under the last bit and the glide stops 1.9 cents short (B6). The form above has no such floor, on one condition: change `d` **only when the key changes**.
  Written every sample, `-ffast-math` regroups `d += old - new` as `(d + old) - new` and the same 1.9 cents come back (measured on the C).
- `w(x)` = audio taper: `x / 3` up to 0.6, then `0.2 + 2 (x - 0.6)` [unsure]. `wl = w / (1 + w (1 - w))`: the wiper is loaded by 100k.
- `pitch_oct(x) = 1.1147 * (2x - 1) * 75.1 / (75.1 + 100 x (1 - x))`.

```c
/* one VCO. G = 1000/R in uA per volt: 1.25 << s, s = 0 for the lowest scale (800k) to 3 (100k), times 2^octave */
v   = vcv * (1 - 1e-4f * (G1 + G2));              /* R46 */
I1  = (v - VOS) * G + 6.79e-3f;                   if (I1 < 1e-4f) I1 = 1e-4f;     /* D5, D6 */
I   = I1 * fast_exp2(u);                          if (I > 1300) I = 1300;         /* op-amp limit; keeps the next line positive */
I  *= 1 - (I - I1) * 3.868e-5f;                   /* 1 ohm in the bases */
if (I > IMAX) I = IMAX;
L   = log2a(I) - 5.3923f;                         /* log2(I / 42 uA) */
dt  = I / (K * (S0 + L * (A + B * L)) + T * I);   /* cycles per 88.2 kHz sample */
```

| | VOS | K = C fs2 | S0 | A | B | T = t fs2 | IMAX |
|---|---|---|---|---|---|---|---|
| VCO 1 | -4.174 mV | 546.84 | 6.3760 | -6.311e-3 | 1.4521e-3 | 0.03978 (0.451 µs) | 1000 |
| VCO 2 | -3.060 mV | 264.60 | 6.4278 | -4.381e-3 | 1.2911e-3 | 0.02717 (0.308 µs) | 500 |

`log2a(x)`: exponent bits + `m1 (1.3465 - 0.3465 m1)`, `m1` = mantissa - 1; its 0.008 octave error is worth 0.5 cent at most. Typed in float32, these lines reproduce the table of section 5 within 0.6 cent (B5).
`dt` never exceeds 0.3. No solver, no iteration, no table.

### 6.3 Saw cores, per 88.2 kHz sample

`p` = fraction of the ramp already fallen. Order: VCO 1, then VCO 2, then the filters.

```c
p1 += dt1; r1 = p1 >= 1;
if (r1) { p1 -= 1; e = p1 / dt1; step(acc1, 5.83f, e); }          /* e = samples since the reset, 0..1 */

if (sync && r1) {
    q = p2 + dt2 * (1 - e);                                       /* where VCO 2 stood at that instant */
    if (q >= 1) { q -= 1; step(acc2, 5.87f, min(q / dt2 + e, 1)); }
    step(acc2, 5.87f * q, e);  p2 = e * dt2;                      /* always back to the top of the ramp */
} else { p2 += dt2; if (p2 >= 1) { p2 -= 1; step(acc2, 5.87f, p2 / dt2); } }

acc[2] += VPP * (0.5f - p);  y0 = acc[0];  shift acc left by one, acc[3] = 0;
y  = 1.55f * y1 - 0.275f * (y0 + y2);  y2 = y1; y1 = y0;          /* gives back the kernel's treble loss */
hp += 1.205e-4f * (y - hp);  node = y - hp;                       /* C1 or C12: 94 ms */
```
`step(acc, h, d)` adds `h` times the 4-point residual at `d`:
`d(0.00029 + d(0.00737 + d(0.00617 + 0.03871 d)))`, `0.05254 + d(0.18783 + d(0.22663 + d(0.14955 - 0.11656 d)))`,
`-0.5 + d(0.62351 + d(0.02409 + d(-0.31670 + 0.11656 d)))`, `-0.05254 + d(0.18839 + d(-0.25816 + d(0.16102 - 0.03871 d)))`.

- Latency: 3 samples at 88.2 kHz, 34 µs, the same for both VCOs, against the ramp at the end of the sample. Against `ph` of `ms_ramp_t`, which is the ramp at its start, 2 samples: `MS_SAW_LAT`.
- **For the waveshaper section:** pass on the ramp, its slope, the reset instant and the level before a sync (`ms_ramp_t`: `ph`, `dph`, `tr` = 1 - `e`, `ph_tr`), not only the smoothed saw. Comparators and folds must be placed at their own exact time on the straight ramp, then get their own `step`. Add `-hp` to the ramp first:
  the sag moves the switching points at low notes.
- **Which kernel.** Worst alias under 20 kHz at 2093 and 4186 Hz: naive -27 and -22 dB, 2-point -51 and -48, 4-point -83 and -84 (F1). The 2-point meets the listening rule for a bare saw, but not the -70 dB wanted in front of a driven filter. The dearer kernel only costs at resets.
- If X-Mod is on, `u2`, `I` and `dt2` are needed per 88.2 kHz sample. In the sample where VCO 1 resets, weight the two values by `1 - e` and `e`.

### 6.4 Initial state

`cv_key` 2.0965 V (middle C), `d` 0, `gate` 0, `p1` 0, `p2` 0.5, `acc`, `y1`, `y2`, `hp` 0. Never reset the phases at note-on: the machine's oscillators run free.

### 6.5 Option "Real key timing" (off by default)

Envelope trigger 8.4 ms after the first key, release 8.45 ms after the last. Pitch waits `th`, then follows with an extra 0.30 ms time constant
(fitted to the four arrival times of K1, worst error 0.7 ms; the 0.5 ms given here before arrived up to 1.4 ms late). `dV = 1.6885 |new cv - old cv|`:

| dV, volts | 0.1 | 0.2 | 0.6 | 0.9 | 1.8 | 3.5 | 7.1 | 12.4 |
|---|---|---|---|---|---|---|---|---|
| th up, ms | 2.3 | 2.7 | 3.1 | 4.2 | 7.3 | 8.1 | 8.7 | 8.5 |
| th down, ms | 2.3 | 2.8 | 3.3 | 3.9 | 4.4 | 7.5 | 9.7 | 10.8 |

From rest: 8.6 ms for any key. Interpolate on log dV. C18 (±20 %) moves the long values in proportion [unsure].

### 6.6 Cost

Measured on `ms_pitch.h`, both VCOs with the keys, per 44.1 kHz sample: 426 ARM instructions with the MG running (Cortex-A72 code, likely path, two divisions), plus 76 per
reset; on x86 12.5 ns for a steady note, 26 ns with the MG, 43 ns with sync and X-Mod. Not timed on the Move. `L` is taken as `log2(I1 / 42) + u`, held at its value for IMAX, so no logarithm runs
while only the modulation moves. The first estimate, counted by hand, was lower:

Control about 35 operations per VCO per 44.1 kHz sample; cores about 15 per VCO per 88.2 kHz sample, plus about 45 per reset. Both VCOs: near **70 operations per 88.2 kHz sample**, by estimate 12 to 18 µs per block of 128 on the Move.
X-Mod adds about 30 per 88.2 kHz sample.

### 6.7 MS-10 variant

| Item | Change |
|---|---|
| Keys | same law; lowest key is F (MIDI 41 at 8'), 32 keys |
| VCO 1 current | no `+ 6.79e-3`, and its own calibration: `VOS` = -5.534 mV, TRIM -0.0193. With the MS-20's -4.174 mV the low keys go flat |
| Ceiling | above I = 240 µA (6 kHz): `period = C (14.34 - z)/I + Rx C ln(z / 8.02) + 0.4 µs`, `z = min(I Rx, 14.34)`, `Rx` = 33.45k. Take **the longer** of this period and the general one: switching at 240 µA makes a step of 14 cents, and is 14 cents off there where the longer one is 1 cent off [sim]. Within 20 cents of the simulation; ends at 8.3 kHz |
| PITCH | law of line C5: ±1379 cents, 13 cents at 1 % of travel, 115 at 5 %, 251 at 10 %, 667 at 25 % |
| Coupling | corner 1.35 Hz: use 9.6e-5 |
| VCO 2, PITCH of VCO 2, J24 | absent |

## 7. Aphex parameters

| Parameter | Today | In this circuit |
|---|---|---|
| `portamento` 0..1 "s" | time constant = value / 3, at most 0.33 s | keep seconds and the same time constant: presets do not move. Full pot = 1.32 on that scale. Pot travel `x` solves `w(x) = 0.758 * value` |
| `master_tune` ±1 | ±100 cents | keep: the machine's knob reaches ±212, half of it is plenty |
| `octave` ±2 | shifts the note | attach at the scale ladder: `G * 2^octave`. Filter tracking and CV OUT then stay on the played key |
| `v1_pitch`, `v2_pitch` | exact octaves | `G`; gives the real few cents |
| `v2_fine` ±24 st | exact semitones | PITCH, node "base of Q7": real reach ±13.4 st. Keep ±24 as an extension, keep `kT` on it |
| `v2_detune` ±1 st | exact | same node, through VR6 |
| `vco_mg`, `vco_eg` -1..1 | ±1 octave, linear | `wl(x)` times real volts. MG ±2.5 V gives ±2.9 octaves, EG 1 at 5 V gives 5.9. Negative values do not exist on the panel: keep them as an inverted source |
| `pb_total`, `pb_freq` | sources of ±1 | sources in volts |
| `pb_kbd_cv` | "None" = middle C | "None" = 11.8 Hz (R207). A negative source stops the VCOs |
| `pb_vco2_cv` | adds octaves to VCO 2 | **replaces** the keyboard for VCO 2, in hertz per volt |
| pitch bend ±12 st | semitones | wheel, ±5 V [claimed], into FREQ at wiper 0.17: `u += bend / 12`. Unchanged |

**Aphex features that the drawing does not have**

| Feature | Proposed place |
|---|---|
| `v2_sync` | 100 pF and 100 ohms, through a buffer, from the base of Q4 to the base of **Q9**. VCO 2 then resets from any level to the top of its ramp (J1). Into the base of Q10 it fails above mid ramp, because Q11 clamps that node: a natural "soft sync" if ever wanted |
| `v2_xmod`, `x_mod_amt` | node 10 through 15k into the 100 ohms of R47, amount as a pot: ±1.08 octave at full, exponential. The mean pitch rises: +157 cents at full, by `1200 log2(sinh k / k)`, `k` = depth in octaves x 0.693. Subtract it to keep today's tuning |
| sub-oscillator | a flip-flop clocked by VCO 1's reset (`r1`), ±2.9 V, one `step` per flip at the same `e`, into the mixer by 100k like the saw |
| Glide after release | the machine freezes. Offer both |

## 8. Tolerance and temperature: what should replace the drift generator

| Quantity | Spread between calibrated units | Temperature |
|---|---|---|
| Pitch of a key | 0.9 cents rms, zero at C1, C3 and C4; a semitone step 0.5 rms; worst key of a unit 3.2 (B2) | |
| Scale switch | 0.5 cents rms from the ladder, on top of the table; the manual accepts ±10 | |
| Pitch, everything at rest | ±2 cents at the C keys | core -0.55 cents/°C [sim], polystyrene about +0.2 [claimed typical]: **-0.35 cents/°C**, nearly the same for both VCOs |
| Pitch of an interval made with PITCH | | **-1/300 of the interval per °C: -4 cents/°C for an octave, -2.3 for a fifth.** An interval made with SCALE does not move |
| Modulation depth | ±5 % (R43) | -0.33 % per °C |
| Saw level | 0.1 % | negligible |
| Supply | 20 cents/V, 2 mV of ripple = 0.04 cents | |

Proposed Drift: a temperature `T1`, `T2` for each pair (common slow walk of 3 °C rms at Drift = 1, plus 1 °C each, new targets every 5 to 20 s), used in `kT` and in `-0.35 cents/°C`. That is the machine, and it is **small**: about 1 cent, except on
intervals made with PITCH. If more life is wanted, add a slow walk of 45 µV rms (3 cents) on the bases, scaled by `v1_drift` and `v2_drift`, and say that it is an exaggeration. The present flutter, per-note detune and phase jitter have no counterpart here:
amplifier noise is worth about 0.01 cent by estimate. Seed the unit from a saved number.

## 9. Acceptance numbers for the C code

Defaults: 27 °C, drift 0, calibrated nominal unit, other scale at 8'.

| # | Test | Expected | Tolerance |
|---|---|---|---|
| 1 | VCO 1, 8', MIDI 48 / 60 / 84 | 130.81 / 261.4 / 1046.5 Hz | 1 cent |
| 2 | VCO 1, 32', MIDI 60 | 65.41 Hz - 5 cents | 1.5 cents |
| 3 | VCO 1, 4', MIDI 48 | 261.63 Hz + 1.6 cents | 1 cent |
| 4 | VCO 2, 16', MIDI 60 | 130.81 Hz - 2.5 cents | 1.5 cents |
| 5 | VCO 2, 2', MIDI 84 | 4186.0 Hz - 0.8 cents | 1 cent |
| 6 | VCO 1, 4' top key, +17.92 mV on the base (exactly 1 octave) | -6.6 cents from the octave | 2 cents |
| 7 | same, +40 mV (2.23 octaves) | -26 cents | 4 cents |
| 8 | same, -80 mV (-4.46 octaves) | -5 cents | 2 cents |
| 9 | +1 V at FREQ, knob at 10, VCO 1 8' MIDI 60 | +1414 cents | 5 cents |
| 10 | +1 V at FREQ, knob at 5 | +207 cents | 5 cents |
| 11 | PITCH at both ends | ±1338 cents | 10 cents |
| 12 | PITCH at a quarter of the travel | -535 cents | 5 cents |
| 13 | Node 10, 8' MIDI 60 | falling saw, 5.83 Vpp | 1 % |
| 14 | Node 11 | 5.87 Vpp | 1 % |
| 15 | Sag at mid ramp, 32.7 Hz | 4.1 % of the swing | 0.4 % |
| 16 | Harmonics 5, 10, 15 of a 1 kHz saw against 1/n | 0 dB | 0.4 dB |
| 17 | Worst alias under 20 kHz, 2093 and 4186 Hz | -80 dB or better | |
| 18 | VCO 2 at 2794 Hz synced to 1047 Hz, worst alias | -78 dB or better | |
| 19 | Glide MIDI 48 to 84, time constant 440 ms: half the interval | 133 ms up, 591 ms down | 3 % |
| 20 | Same, within 5 cents | 2.52 s up, 3.43 s down | 3 % |
| 21 | Key released in mid glide | pitch stays, under 1 cent in 1 s | |
| 22 | Hold MIDI 60, add 67, release 67 | 60, 67, 60; no second trigger | exact |
| 23 | MS-10, 4' top key, +80 mV on the base | 8.3 kHz | 30 cents |
| 24 | PITCH set a fifth up, +10 °C on Q7 | -23 cents, and -3.5 for the core | 2 cents |
| 25 | VCOs detuned by 0.3 cent | they beat, no lock | |

## 10. Uncertain

1. Transistors assumed. Gain, junction or saturation changes move the raw pitch by -20 to +8 cents (G2), well inside the ±214 cents of the trims, and the shape of the tracking curve by about 2 cents.
2. Base resistance of the 2SC1583: 0.5 to 1.5 ohm. Worth ±3 cents at 4 kHz, nothing below 1 kHz.
3. MASTER TUNE: R36 reads 10M on the drawing; ±100 cents would need about 21M. A factor of 2 on the knob.
4. Portamento "10 s": not reachable with 2M and 0.22 µF, both confirmed on the MS-10. Perhaps an older counting of "arrived".
5. Key timing: ±20 % with C18, and contact bounce is ignored.
6. Release drop of 3 cents: depends on the speed of IC4a and on the portamento pot's lowest resistance; 0 to 5 cents.
7. Audio taper of the pots: the house law. Mid travel is uncertain by a factor of 2, both ends are exact.
8. Scale switches: if they open between two positions, the VCO falls to its lowest scale for that instant, since the whole ladder stays connected. Contact type unknown.
9. MG and EG 1 levels come from the specification; the sections that own them decide.
10. Sync and FM of the later machines: schematics not available, the attachments above are proposals.

## 11. Aphex today against the machine, by audibility

1. **Modulation depth and law.** Full MG is ±1 octave, linear, against ±2.9 with an audio taper; EG 1 is 1 octave against 5.9. Being faithful **changes every preset** that uses `vco_mg` or `vco_eg`: convert by solving `1.1783 * V * wl(x) = old octaves`.
2. **Keys.** Aphex plays the last note, retriggers every note, and when the last key is released it releases the voice even if others are held. The machine plays the highest key, falls back to the next one, triggers once. High-note priority and
   no retrigger would **hurt playing on pads**: make it a mode. Falling back to a held key is worth having in both modes.
3. **Glide after release** goes on in Aphex and freezes in the machine; after silence Aphex jumps, the machine glides. The curve itself is already right: Aphex glides in hertz, as the circuit does.
4. **Hard sync and bright saws**: 2-point correction at 44.1 kHz, today near -38 dB of alias at 2 kHz (house figure), against -83 here.
5. **X-Mod** is a sine, ±50 % linear; from the real node it is a saw and exponential. Different sound, and presets with `v2_xmod` move.
6. **VCO 2 CV IN** adds in Aphex, replaces in the machine.
7. **Drift** at any setting adds fixed offsets of about ±5 cents per VCO that the machine's calibration removes, and lacks its one real drift, the PITCH intervals.
8. **Saw direction**: Aphex rises, nodes 10 and 11 fall. Inaudible alone; it matters for asymmetric clipping later and for phase against the other waves.
9. **Low notes**: no sag today (4 % at 32.7 Hz), which shifts pulse width and fold points.
10. **Latency**: the 8.4 ms of the real key circuit would be disliked at once. Off by default.
