# Audio path: waveshapers, ring modulator, mixer, noise, VCA, output

One section of the MS-20 / MS-10 study for Aphex: everything the sound crosses, except the saw cores (`pitch.md`) and the two filters.
Reference numbers: `tools/circuits/audio_sim.py` (numpy only, 45 to 55 s). C code: `src/dsp/ms20/ms_audio.h`, proved by `tests/audio_check.c` and `tools/circuits/audio_compare.py`.

Tags: [read] on the drawing or in a manual, [derived] computed from drawn values, [sim] simulated, [claimed] a specification or a third party, [unsure].

**Limit of the evidence.** No real unit was measured. "Recipe against reference" proves the simplification, not the machine. The two weakest numbers are the reverse gain of one transistor (level of the VCA)
and the gain-bandwidth of the 4558 (treble of the output).

## 1. Sources

| Source | Pages (PDF page) |
|---|---|
| Korg MS-20 service manual, KLM-127 and KLM-128 | 4 and 5 diagrams, 6 board, 8 parts, 9 and 10 calibration |
| Korg MS-10 service manual, KLM-126 | 5 and 6 diagram, 8 parts. Crisp, same VCA |
| NEC data sheet 2SC945, D17117JJ2V0DS, 2004 | table and curves: hFE classes, VBE, capacitances, **saturation voltage** |
| MS-20 owner's manual, seen through text recognition | PW "virtually disappears" near full clockwise; signal out 2 Vpp; EXT SIG IN 3 Vpp max; noise 5 Vpp [claimed] |
| A repair thread (electro-music, 2009) | an MS-20 with R126 broken was "very low", fixed by a new R126 [claimed] |

Not found: a SPICE model of the 2SC945, any oscilloscope picture of an MS-20.

## 2. Facts

| Fact | Value | Tag |
|---|---|---|
| Saw at nodes 10 and 11 | falling, +2.924 / -2.902 V and +2.954 / -2.918 V | [sim] `pitch.md` |
| VCO 1 pulse threshold | 0.0035 V to 3.489 V. The saw tops at 2.92 V: **the pulse is gone at 0.835 of the knob** (0.78 to 0.88 between units) | [derived], agrees with the owner's manual |
| 4558 as a comparator | 27 V at 1 V/us: 27 us per edge. The edge on the slope of the saw is slower: 37 us at 440 Hz, 95 us at 55 Hz | [sim] |
| Triangle | one diode drop is lost (0.42 V): **flat, rounded top for 14 % of the cycle, sharp bottom**; 2nd harmonic -27 dB; DC | [sim] |
| VCO 2 narrow pulse | threshold 2.705 V, 0.25 V under the top of the saw: **4.2 % wide**, 2 to 6 % between units | [derived], [unsure] |
| RING position | XOR of two **pulses**: VCO 1 at its PW knob, whatever its wave switch says, and VCO 2 square at 50 % | [read] |
| R62 | on the board (page 6), **missing from the diagram**: the 100k in series with VCO 2's saw, twin of R4 | [read] / value [derived] |
| Mixer | inverting, gain 1, clean: 3.4 V at most against 13.5 V of rail | [derived] |
| Levels at node 13, knob at 10 | saw 0.97, triangle 0.96, pulse 0.76, ring 0.60, **white noise 2.45** V peak | [derived] |
| "Pink" noise | one pole at 33 Hz: it falls 6 dB per octave over the whole audio band. Brown, not pink | [read] |
| VCA | Q19 is a **resistor made of a saturated transistor**, fed with base current | [derived] |
| 2SC945 class K | hFE 300 to 600 (not 200) | [read] NEC |
| Reverse gain | 2.3 to 3.1 for a part of hFE 200, from the saturation curves; about 4.5 for class K (range 3 to 6.5) | [derived] |
| VCA gain at 5 V of envelope | 3.55 = +11.0 dB (8.4 to 13.4 with this resistor); MS-10 9.2 | [sim] |
| VCA threshold | -35 dB at 0.50 V, -50 dB at 0.40 V, -77 dB at 0.30 V | [sim] |
| VCA distortion | almost pure **2nd harmonic**, proportional to level: -32 dB at 0.15 V, -21 dB at 0.5 V of node 18 | [sim] |
| Output treble | C34 alone would give 8.84 kHz. The 4558 runs at a noise gain of 137: the pole falls to **6.3 kHz when the VCA is open** and returns to 8.8 kHz as it closes | [sim] |
| Output bass | C35 12 Hz when open, 1.6 Hz at low gain; C33 28 Hz at volume 7, **55 Hz at volume 10** | [derived] |
| One VCO at 10, volume 10 | 0.75 Vpp; two VCOs 1.5 Vpp; Korg prints 2 Vpp | [derived] / [claimed] |

R123 reads 8.2k: its first digit has no notch on the right, unlike every 6 of the sheet. 6.2k would give +2.3 dB.

## 3. Inventory

M = computed in the recipe, L = inside a named constant, N = no effect, with the number.

### MS-20, KLM-127

| Part | Value | Job | Verdict |
|---|---|---|---|
| R10, R11, VR9, R12 | 300k, 100k, 1MB, 1k | PW threshold | M `vth1` |
| IC2a | 1/2 4558 | comparator, saw on the minus input | M `comp_tick` |
| R2, R1 | 100k, 6.8k | pulse divider, +-0.860 V behind 6.37k | L |
| R4 | 100k | saw to the switch | L in `lv()` |
| D2, R8, R9, IC2b | 1S1555, 100k, 100k, 4558 | positive half, inverted | M `trit` |
| D3, R5 | 1S1555, 100k | negative half, straight | M `trit` |
| R8 (5 %) against R9 (1 %) | | the two slopes differ by up to 5 %: a small saw, -26 dB, inside the triangle | optional unit constant |
| R6, R7 | 10k, 100k to +15 V | level, +1.36 V of DC, 9.1k | L |
| SW-1 | 4 positions | triangle, saw, pulse, white noise | M |
| R61, C12, Q12 | | follower of node 11 | `pitch.md` |
| IC6a, R70, R69 | 4558, 100k, 22k | comparator, 2.705 V | M |
| R63, R64 | 100k, 6.8k | pulse divider | L |
| R62 | 100k, not drawn | saw to the switch | L |
| SW-4 | 2 x 4 | ring, narrow pulse, square, saw. Its second half grounds the threshold in **square and ring** | M |
| D1, R3, D8, R68 | 1S1555, 100k | cut the negative half for the gates | L: threshold 7.5 + 0.6 V at the op-amp |
| IC1 | 4011 | four NANDs as one XOR. Supply pins not drawn; +15 V and ground, since the diodes remove the negative half [derived] | M `ring_tick` |
| R65, R66, R67 | 47k, 100k to -15 V, 4.7k | +0.693 / -0.615 V behind 4.1k | L |
| VR13, VR14 | 100kA | levels. VR14 looks like "B", but the parts list has exactly eight 100kA for eight places | M `lv()` |
| R75, R77, R90, R73 | 100k | summing, gain -1 | L |
| J13 | | EXT SIG IN, grounded when empty | M |
| R74 | 33k | bias balance | N: about 3 mV of DC at node 13, blocked by C15 |
| IC8a | 1/2 4558 | sum. Output impedance under 1 ohm, +-13.5 V, 1 V/us | M: only the clamp |
| C32 | 33 u | node 18 | N: 2.7 Hz at most, -0.04 dB at 30 Hz |
| R123, R121 | 8.2k, 220 | divider 0.0261, 214 ohm. **Loads node 18 with 8.42k** | M `k`, `Rs` |
| Q19 | 2SC945(L)K selected | variable resistor | M table |
| R126 or R124 | 680k or 1M | base resistor. **Only one is fitted**, by the grade of Q19 (table at the foot of page 4): orange or yellow takes R126, green or blue takes R124 [read]. With R125: 770.9k or 1090.9k | L `Rbt` |
| R125, R122 | 100k, 1M | envelope x 0.909, 91k | L |
| D22, J22 | 1S1555 | INITIAL GAIN: a **diode**, so the higher of the two voltages wins | M `veg` |
| R120, C35 | 100k, 10 u | emitter to ground, coupling | M `v35` |
| R118, C34, IC11b | 180k, 100 p, 4558 | current to voltage | M |
| C33, R119, volume | 1 u, 1k, 10k | output | M |
| J35 | | SIGNAL OUT | |
| Q19 junctions | 8 and 19 pF | | N: 300 kHz when open, leak -75 dB at 10 kHz when shut |
| Hiss of IC11b | 10 nV per root Hz x 137 | | N: -75 dB under a full note, and it shuts with the VCA |

### MS-20, KLM-128

| Part | Value | Job | Verdict |
|---|---|---|---|
| R31, C5 | 100k, 10 u | supply filter, 0.16 Hz | N |
| R32, TR3 | 1M, 2SC644R | base-emitter junction in breakdown, about 6 uA | L: level and band |
| C6 | 1 u | 25 Hz high-pass [unsure 7 to 34] | M |
| TR2, R33, C7, R34 | C1685, 2.2M, 47 p, 4.7k | amplifier x 77 at 0.92 mA; C7 with the junction sets the treble | L |
| C8, R36 | 10 u, 10k | 1.1 Hz | N |
| VR3, IC4a | 100k trim | set to 5 Vpp | L |
| R37 | 1k | white to jack and SW-1 | L, -0.17 dB |
| R35, R28, C2, IC4b | 6.8k, 220k, 22 n | gain -32.4, pole 32.9 Hz | M |
| R30, J19, J25 | 1k | jacks | N |
| R42, R47 | 4.7k | headphone inputs. **Together 2.35k on the wiper of the volume pot** | M |
| R41, R45, IC5 | 27k | gain -5.74, +-13.5 V | M in the feedback |
| R43, R48 | 220 | series | N into 100k: -0.02 dB |

### MS-10

| Part | Job | Verdict |
|---|---|---|
| R78, R79 (4.7k, 6.8k) | saw x 0.591 to the comparator | L |
| R48, R70, R83, VR11 (560k, 100k, 100k, 1MB) | threshold 0 to 2.095 V: gone at 0.823 of the knob. R83 is between the wiper and pin 3 and carries no current. The EXT PWM jack replaces the fixed 2.095 V | M |
| zigzag from wiper to pin 3, no value printed | | N: no current |
| IC6a, R81 (330k); R80 (43k); D13, D12, R85, R86, R84, IC6b, R82, R76 (4.7k, 56k to +15 V) | pulse, saw, triangle | M, L |
| SW-2, R57 (12k), R59 (47) | **no mixer, no level knob**: straight into the filter | M |
| IC5a, R50, VR8, R47 (1M, 1MB, 4.7k) | external input, gain 0 to -106 | M |
| C11, R56 (10 u, 4.7k) | 3.4 Hz | N |
| R99, R100, C28, TR13, C27, TR10, R98, C26, R97, C25, R96, VR23, IC8, R95, R93, R92, C24, R94 | noise no. 2: the MS-20's circuit, part for part | as above |
| F4, 1M, 15k, 10 u, 1M, 4.7k, 10 u, 10k, 2.2M, 2.2k, 20k, 220k, 22 n | noise no. 1 (first units): the thermal noise of a 1M resistor, x 1001 in one 4558 | see 4.5 |
| C19, R88, R71 (33 u, 3.3k, 220) | divider 0.0625, 206 ohm; loads node 10 with 3.52k | M |
| TR9, R68 or R69 (470k or 680k), R87, R72, D9 | same VCA, 37 % more base current. One resistor, as on the MS-20 [derived: same ratio, the manual has no table] | M |
| R66, C20, R67, C18, IC7b (100k, 10 u, 150k, 100 p) | | M |
| R65, C17, volume (1k, 1 u, 10kB) | 14.5 Hz, no headphone amplifier | M |

### MS-20, later board KLM-307 (VCA and output)

Source: Korg's drawing `KLM-307.GIF`, machines.hyperreal.org, viewed 2026-12-29. Crisp. The filters on that board are in `filter_ota.md`.

| Part | Value | Job | Verdict |
|---|---|---|---|
| C7 | 33 u | node 18 | N: 1.8 Hz with its loads |
| R38, R39 | 3.3k, 220 | divider 1/16, 206 ohm. Loads node 18 with 3.52k | M `k`, `Rs` |
| Q3 | 2SC945(L)K selected | passes the signal, collector on the divider, emitter on C8 | M table |
| Q4 | the same, same grade | base with Q3's base, emitter with Q3's emitter, **collector to ground** | M table |
| R44, R45 | 330k, 240k | base resistor. **One is cut**: grades orange and yellow keep 240k, green and blue keep 330k | L `Rbt` |
| R47 | 100k | from EG 2. "47K" is also written beside it: see 5.11 | L [unsure] |
| R48 | 1M | envelope x 0.909 | L |
| D15, INITIAL GAIN | 1S1555 | the higher voltage wins | M `veg` |
| R40, C8 | 100k, 10 u | emitter to ground, coupling | M `v8` |
| IC5, R41 | 4558, 100k | current to voltage. No capacitor across R41 | M |
| R42, C9 | 100k, 4.7 n | in parallel with R41 above 339 Hz: bass shelf | M `s9` |
| C10, R43 | 10 u, 1k | output, 5.5 Hz at volume 10 | M |
| volume, headphone amplifier | 10kB, KLM-128 | as on the early machine | M |

## 4. What the circuit does

### 4.1 Pulses
The saw jumps up, then falls. The op-amp is low while the saw is above the threshold: low first, for `0.5 (1 - vth/2.913)` of the period, then high. The mixer inverts.

- **The edges are not steps.** Against an ideal square, energy from 6 to 10 kHz is -2.4 dB at 55 Hz, -1.1 dB at 220 Hz, -0.7 dB at 1 kHz.
- **A pulse shorter than 27 us never reaches the rail.** VCO 1 fades out at the end of PW instead of switching off. VCO 2's narrow pulse keeps its 27 V up to about 1.3 kHz, then shrinks: 17.8 V at 2 kHz, 8.9 V at 4 kHz.
- The late start of the slow edge moves the duty by 0.3 to 0.6 %.

### 4.2 Triangle
Two half-wave paths with one diode each. The output follows `y + 0.0453 ln(1 + y / 252 uV) = |saw|`, inverted. Near the middle of the ramp nothing passes: at 0.3 V of saw only 0.056 V comes out.
Harmonics 2 to 7 against the fundamental: -27.3, -21.3, -32.0, -32.9, -35.9, -41.3 dB (ideal: none, -19.1, none, -28.0, none, -33.8). It is a duller triangle with even harmonics.

### 4.3 Ring modulator
- VCO 1's switch has **no effect** on RING. With VCO 1 on triangle, saw or noise, the ring still uses its hidden pulse.
- With PW at 0 both inputs are squares. With PW past 0.835 one input is constant: RING is then VCO 2's plain square.
- Rising edges arrive 21.6 us late, falling ones 5.4 us (slew of the op-amps up to 8.1 V). The gates themselves are fast: ring has sharper edges than the pulses.

### 4.4 Mixer
Gain from a source behind `Rs`, wiper `w`: `lo = (100k w) || 100k`, `lv = lo / (Rs + 100k (1 - w) + lo)`.

| Source | Volts, Rs | knob 10 | 7 | 5 |
|---|---|---|---|---|
| VCO 1 saw | 2.913, 100k | 0.971 | 0.441 | 0.211 |
| VCO 2 saw | 2.936, 100k | 0.979 | 0.445 | 0.212 |
| triangle | 1.135, 9.1k | 0.960 | 0.332 | 0.152 |
| pulse, square | 0.860, 6.37k | 0.762 | 0.259 | 0.118 |
| ring | 0.654, 4.1k | 0.604 | 0.202 | 0.092 |
| white noise (peak) | 2.5, 1k | 2.451 | 0.797 | 0.362 |

Knob 5 and 7 use the house audio taper [unsure]. **For the filters: node 13 is an ideal source with a clamp at +-13.5 V.** It never gets there without Drive.
MS-10, at the filter's pin 3: saw 2.49, pulse 1.86, triangle 3.30, noise 9.0 mV peak. Its external input clips at 134 mV, 35 dB above the saw: that is its famous overdrive.

### 4.5 Noise
The junction's resistance is unknown. With 2k, white runs from 25 Hz to 21 kHz and white and pink come out equal, as Korg prints (5 Vpp both). 300 ohm gives 96 kHz and pink 6 dB lower, 20k gives 8.2 kHz.
MS-10 noise no. 1 can be computed from nothing but the 1M resistor: 6.5 Vpp against the printed 5. The 4558 cuts it at 3 kHz: a dull rumble, 14 dB down at 15 kHz.
**For Aphex: circuit no. 2**, common to the MS-20 and the later MS-10. No. 1 could be a third colour.

### 4.6 The VCA
Base current enters Q19, both junctions conduct, and the path from collector to emitter becomes a resistor of about `VT / (Ib x reverse gain)`: 1.1k at 5 V. It sits between 214 ohm and the virtual ground of IC11b.
With `u` = collector minus emitter voltage over VT:

`I = Ib BR (e^u - 1) / (1 + (BR/BF) e^u)`

- **Not symmetric.** The current grows exponentially one way and saturates the other way. Only the 214 ohm straighten it. The 2nd harmonic stands 14 to 40 dB above the 3rd.

| Node 18, V peak | envelope 5 V: H2 / H3 | 1 V | MS-10, 5 V | MS-10, 1 V |
|---|---|---|---|---|
| 0.15 | -31.8 / -71.7 | -30.0 / -63.7 | -25.1 / -60.3 | -22.6 / -49.0 |
| 0.30 | -25.8 / -59.6 | -24.0 / -51.7 | -19.1 / -47.7 | -16.7 / -37.1 |
| 0.50 | -21.4 / -50.6 | -19.6 / -42.9 | -14.7 / -38.0 | -12.6 / -28.5 |
| 0.65 | -19.1 / -46.0 | -17.4 / -38.4 | -12.4 / -32.7 | -10.6 / -24.3 |

- **Distortion does not fade with the envelope.** It rises by 2 dB while the note dies, then falls back near the threshold: the level at the transistor stays the same.
- Gain against envelope:

| Envelope, V | 0.3 | 0.4 | 0.5 | 0.6 | 0.7 | 0.85 | 1 | 1.5 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| MS-20, dB re 5 V | -77 | -50 | -35.4 | -28.5 | -24.4 | -20.3 | -17.6 | -11.9 | -8.6 | -4.5 | -1.9 | 0 |
| MS-10 | -80 | -52 | -35.9 | -28.6 | -24.3 | -20.1 | -17.3 | -11.6 | -8.4 | -4.3 | -1.8 | 0 |

- **Closing.** With an exponential release the note is 40 dB down after 2.4 time constants, 60 dB after 2.6. A linear VCA needs 4.6 and 6.9. Notes end; they do not trail.
- **Thump.** The base current crosses the 214 ohm: with no signal, IC11b moves by -0.16 V on an instant attack, -0.13 V on 1 ms, and comes back in about 10 ms through C35. That is 7 % of a loud note. Closing makes +0.03 V or less.
- INITIAL GAIN at +5 V opens it 0.8 dB further than the envelope.
- Reverse gain moves the level, hardly the character: 2.6 gives -4.1 dB, 6 gives +2.0 dB; H2 changes by 2 dB each way when open, 0.4 dB at 1 V. Forward gain does not matter (200 to 600: 0.1 dB). That is why Korg selected the part.
- **What the two grades are for**: 680k with a reverse gain of 4.5 and 1M with 6.4 give the same 3.55 at 5 V. The larger resistor alone, with the same transistor: -2.6 dB (`audio_sim.py rank`).

### 4.7 Output
IC11b stays far from its rails: +2.0 / -2.5 V for 0.65 V at node 18. **There is no saturating output stage.** What colours the sound is the 2nd harmonic of Q19 and the moving treble pole.
Whole stage, open, volume 7, against 500 Hz: 30 Hz -3.3, 41 Hz -1.9, 60 Hz -1.0, 3 kHz -0.8, 5.6 kHz -2.5, 10 kHz -5.4, 15 kHz -8.2 dB.

| Volume | SIGNAL OUT / IC11b | bass corner | PHONES / IC11b | MS-10 |
|---|---|---|---|---|
| 10 | 0.656 | 54.8 Hz | 3.77 | 0.909, 14.5 Hz |
| 8.5 | 0.424 | 36.7 Hz | 2.44 | 0.773 |
| 7 | 0.305 | 27.6 Hz | 1.75 | 0.636 |
| 5 | 0.210 | 20.9 Hz | 1.21 | 0.455 |
| 3 | 0.141 | 17.1 Hz | 0.81 | 0.273 |

The headphone amplifier clips when IC11b passes 3.6 V at volume 10: only a resonance does it.

### 4.8 PHONES into EXT SIG IN
Loop gain with the low-pass open and no resonance: +7.0 dB at volume 10, +0.4 at 7, -2.9 at 5, -6.3 at 3 (it needs the filters' small-signal gain, 0.168, from their drawn values). **Three inversions: the loop is negative**, so it does not
howl at once; it sings where the filters turn the phase, and resonance decides the note. Corners: C35, C33 and the filters' 33 uF at the bottom, the 6.3 kHz pole at the top. Clipping: the diodes of the filters first, then +-13.5 V.
MS-10, SIGNAL OUT into EXT SIG IN: only IC5a and IC7b invert (its filter does not), so this loop is **positive**. It howls at once.

## 5. The recipe

Volts, seconds, float32. `FS = 88200`. Order per 88.2 kHz sample: saws, comparators, ring or triangle, noise, mixer, [filters], VCA, output. Control once per 44.1 kHz sample.

### 5.1 What it needs from the saw cores
**Work from the phase, not from the smoothed saw voltage.** The band-limited saw overshoots and is smeared over 4 samples, so a comparator reading it switches at the wrong time. `ms_ramp_t` in `ms_common.h` carries this, filled by the pitch section: `ph` = the phase at the **start** of the sample,
`dph`, and `tr` = `1 - e` when the core was reset in this sample, 2 otherwise. A sync reset is the same thing. `top` = 2.915 or 2.935 minus the sag `hp`, `pp` = 5.83 or 5.87.

### 5.2 Comparator, with its slew rate as the anti-aliasing
**The C code does it better, in fewer steps** (`ms_comp_move`). On a straight ramp the input `x` of the `tanh` grows by `kx` per sample, so the output moves by exactly `S / kx` times the change of `ln cosh x`. The sample is cut only where something
happens: reset, rail (the inverse of `ln cosh` gives the instant), `x` = 0, and about every half unit of `x` around it. Straight parts cost one step. The ring modulator gets exact instants instead of 8 fractions, and its edges are true
steps with the 4-point kernel of the saws. Two samples of delay and a 3-tap filter put the pulses in time with the saw and give back the treble of the window.
Aliasing: square 1660 Hz -86 dB, 7 kHz -78; ring 1664 x 1248 Hz -90 dB, 7 x 5.25 kHz -90. Against 400 steps per sample: -70 to -94 dB. Cost at 7 kHz on the same PC: 9.5 ns against 22.5 for the code below, which stays here as the plain statement.

The op-amp is an integrator driven by `tanh`, clamped at the rails. It is run in 8 sub-steps, only while it moves (1 % of samples at 116 Hz, 13 % at 1660 Hz), and averaged with a triangular window over two samples. This code was compiled and tested.

```c
typedef struct { float v, a; } comp_t;                       /* start: v = 13.5, a = 6.75 */
static float comp_tick(comp_t *s, float ph, float dph, float tr, float top, float pp, float vth, float *lg)
{   /* lg: 8 logic fractions for the ring modulator, or 0. Returns volts at the op-amp pin, one sample late. */
    float d0 = vth - top + pp*ph, d1 = d0 + pp*dph, v = s->v, A = 0, B = 0, y;
    if (tr > 1.f && ((v == 13.5f && d0 >= 0 && d1 >= 0) || (v == -13.5f && d0 <= 0 && d1 <= 0))) {
        if (lg) for (int j = 0; j < 8; j++) lg[j] = v > 0;
        y = s->a + .5f*v;  s->a = .5f*v;  return y;
    }
    for (int j = 0; j < 8; j++) {
        float t0 = j*.125f, q = 0, l = 0, w[2] = { .125f, 0 };
        if (tr >= t0 && tr < t0 + .125f) { w[0] = tr - t0; w[1] = .125f - w[0]; }
        for (int k = 0; k < 2; k++) if (w[k] > 0) {
            float tm = k ? .5f*(t0 + .125f - tr) : t0 + .5f*w[0];               /* middle of this piece */
            float p  = k ? dph*tm : (tm < tr ? ph + dph*tm : dph*(tm - tr));
            float x  = 18.85f*(vth - top + pp*p), x2 = x*x, u = v, a = v, r;    /* 2 pi 3 MHz / (1 V/us) */
            r = (x > 3 ? 1.f : x < -3 ? -1.f : x*(27 + x2)/(27 + 9*x2)) * w[k]*11.338f;   /* 1 V/us for 1/88200 s */
            v = u + r;
            if (v > 13.5f)       { u = 13.5f - u;  v = 13.5f;  q += w[k]*13.5f - .5f*u*u/r*w[k]; }
            else if (v < -13.5f) { u = -13.5f - u; v = -13.5f; q -= w[k]*13.5f + .5f*u*u/r*w[k]; }
            else q += w[k]*.5f*(u + v);
            if (lg) { float lo = a < v ? a : v, hi = a < v ? v : a;             /* a = where this piece began */
                      l += 8*w[k]*(lo >= 8.1f ? 1.f : hi <= 8.1f ? 0.f : (hi - 8.1f)/(hi - lo)); }
        }
        A += q*(t0 + .0625f);  B += q*(.9375f - t0);  if (lg) lg[j] = l;
    }
    y = s->a + B;  s->v = v;  s->a = A;  return y;
}
static float ring_tick(float *mem, const float *l1, const float *l2)            /* IC1, then R65 to R67 */
{
    float A = 0, B = 0;
    for (int j = 0; j < 8; j++) { float x = l1[j] + l2[j] - 2*l1[j]*l2[j], t = j*.125f + .0625f; A += x*t; B += x*(1 - t); }
    float y = *mem + .125f*B;  *mem = .125f*A;  return -.6146f + 1.3077f*y;
}
```
Thresholds: `vth1 = 3.4893 * (1e6*w + 1e3) / 1.001e6`; `vth2 = 2.7049` for the narrow pulse, 0 for square and ring. Pulse at the switch: pin x 0.06367. The guard `v == 13.5f` works because the clamp writes that exact value.

### 5.3 Triangle
Table `trit[k] = y(k/40)`, k = 0..128, solution of `y + 0.04529 ln(1 + y/2.52e-4) = u` (Newton at start-up). Per sample: `u = |top' (1 - 2 p)|`, top' = 2.913, taken at the middle of the sample; if there is a reset, at the middle of each piece, weighted by its length. Linear
interpolation. Output `1.3636 - 0.9091 y`. The corner at the reset needs nothing more: aliasing -78 dB at 1664 Hz.

### 5.4 Noise
`n = ((r & 65535) + (r >> 16) - 65535) * 3.555e-5` from a 32-bit generator per 88.2 kHz sample. One TPT pole at 21 kHz (`G` = 0.482), minus one pole at 25 Hz (`1.78e-3`). That is **white**: 4.5 mV per root Hz, 0.66 V RMS.
**Pink**: `y += 2.344e-3 * (-32.35 * white - y)`: 0.79 V RMS.
**True pink**, not in the machine: four one-poles at 21.5, 165, 1063 and 7010 Hz plus the direct sound, 3 dB per octave within 0.1 dB, at the loudness of the other pink.

### 5.5 Mixer
`v13 = -(lv1*s1 + lv2*s2 + ext + extras)`, times Drive, clamped at +-13.5 V. `lv` from 4.4, once per block, smoothed 20 ms.

### 5.6 VCA
**One table per machine**: 45 rows of envelope (every 1/32 V from 0.25 to 1 V, 1/8 to 2 V, 1/4 to 3 V, 1/2 to 7 V: the current is nearly linear up there), each a polynomial of degree 7 in `X = v18 - v35 / k`, volts at node 18.

Constants MS-20: k 0.026128, Rs 214.25, Rf 180k, Rbt 770.9k (1090.9k for the other grade). MS-10: k 0.0625, Rs 206.25, Rf 150k, Rbt 560.9k (770.9k). Both: VT 0.02585, Is 7e-14, BF 350, BR 4.5.
For each row `vb = 0.90909 veg`, and for `u` = collector minus emitter over VT:
1. solve `K e^z + VT (u + z) = vb`, `K = Rbt Is (1/BR + e^u/BF)`, by Newton from `min((vb - VT u)/VT, ln((vb + 0.2)/K))`, not below -20. The function is convex: it always converges;
2. `q = Is e^z`; `x = VT u + Rs q (e^u - 1 - 1/BR)`; `i = q (e^u (1 + 1/BF) - 1)`;
3. find the two `u` where `x` = -k and +k (secant), take 8 Chebyshev points between them, and the polynomial through them by divided differences. Double.

```c
/* per 44.1 kHz sample */
if (vig > 0) veg = max(veg, 1.247f*vig - 0.704f);                 /* INITIAL GAIN through D22; MS-10: 1.313f, 0.773f; 1M: 1.200f, 0.655f */
c = row(veg - 1.1f*v35);                                          /* 8 coefficients, linear between two rows; 0 under 0.25 V */
tau = Rf*100e-12f + (1 + Rf*c1/k) * 5.305e-8f;                    /* C34, and 1 / (2 pi 3 MHz) times the noise gain */
g = tanf(0.5f/(FS*tau));  G = g/(1 + g);                          /* C: T = 2 FS tau, G = (15 T^2 - 1) / (15 T^3 - 6 T + 15 T^2 - 1) */
/* per 88.2 kHz sample */
X = clamp(v18 - v35/k, -1, 1);                                    /* the fit holds to +-1 V at node 18 */
i = poly(c, X) - 2*c2*X*v6/k - v35*1e-5f;
v35 += i * 1.13379f;                                              /* 1 / (88200 x 10 uF) */
w = (clamp(-Rf*i, -13.5f, 13.5f) - s)*G;  y = w + s;  s = y + w;
v6 = (y1 - y) * 4.6792e-3f;  y1 = y;                              /* what the 4558 leaves on its input: H2 of high notes */
```
The low-pass gives at most about 0.65 V. No division, no pole, no iteration per sample. The envelope needs no smoothing. (A first version used a rational curve of five coefficients: -47 dB on the MS-10, and a pole outside the clamp.)
Both tables take 0.14 ms on a PC; a few rows per block rebuild them while the machine plays.

### 5.7 Output
`lo = 1/(1/(1e4 vol) + 1/2350)` (MS-10: `lo = 1e4 vol`), `tot = 1e3 + 1e4 (1 - vol) + lo`, `h = 11.338/tot` with `tot` in ohms. Per sample `c33 += h (y - c33)`; `out = (y - c33) lo/tot`. MS-10: `tot` is always 11k.
Then down to 44.1 kHz. Digital scale: **full scale = 4 V at IC11b times the volume curve normalised to 1 at the top**. Then no limiter is needed for the MS-20 (0.65 of full scale for 0.65 V at node 18). The MS-10 needs a scale of 10 V (0.83). Only a clamped +-1 V with INITIAL GAIN at 5 V goes over: 1.04 and 1.30.

### 5.8 Initial state
`comp.v` 13.5, `comp.a` 6.75, ring memory 0.5, everything else 0. Nothing is reset at note-on. In the C, a source whose knob is at 0 stops; when it comes back its comparators start at the rail the ramp tells.

### 5.9 Cost, per 88.2 kHz sample
Measured on the C code. PC times are whole samples, control included; ARM instructions (Cortex-A72, gcc 12 -O2) are those of the usual path.

| Patch | PC, ns |
|---|---|
| one saw; MS-10; later MS-20 | 18; 18; 25 |
| triangle and saw | 18 |
| pulse and square, 110 Hz, 1760 Hz | 19, 24 |
| saw and ring, 440 Hz; ring at 7 kHz | 21; 33 |
| pulse, square and sub at 7 kHz | 35 |
| everything at once with FB | 31 |

| Part | ARM instructions |
|---|---|
| mixer with one saw, two saws, triangle, white noise | 12, 16, 40, 52 |
| one comparator at rest; the ring's gate and divider | 40; 25 |
| VCA early, later; output | 56, 88; 11 |
| control, per 44.1 kHz sample | about 115 |

So about 140 instructions per 88.2 kHz sample for a saw patch: 25 to 35 us per block of 128 on the Move [estimate, not measured there].
2x is needed: at 1x the VCA's 2nd harmonic of a 15 kHz partial folds. 4x brings nothing.

### 5.10 MS-10 differences
| | MS-20 | MS-10 |
|---|---|---|
| PW | `vth1 = 3.489 w` | `vth1 = 3.543 w` at the saw's scale; with the jack used, `1.691 V w` |
| Into the filter | node 13, then the high-pass | millivolts at pin 3, table in 4.4; levels fixed |
| External input | gain 1 | `(1M || 1M w) / (4.7k + 1M (1 - w))`, clamp +-13.5 V, x 0.0099 into pin 3 |
| VCA | 3.55, pole 6.3 kHz | 9.2, pole 7.0 kHz, twice the distortion |
| Volume | loaded by the headphone amplifier | straight line, 14.5 Hz |

### 5.11 The later VCA (KLM-307)

Numbers: `audio_sim.py later` (50 s). Same transistor values as above, both of one grade.

**What it is.** Q4 is not only there against the thump. With Q3 it makes a **differential pair used upside down**: common emitters, common base, the shared base current as the "tail". Q3's collector has the signal, Q4's has ground.

`I = BR Ib tanh(u / 2)`, `u` = signal at the divider over VT, bent a little by the 206 ohm.

So the curve is symmetric, and it has a **ceiling**: 2.7 V at IC5 in the treble, twice that in the bass, whatever comes in. The later machine's VCA is a soft limiter. The early one is a one-sided curve without a ceiling.

| Node 18, V peak | envelope 5 V: H2 / H3 | 2 V | 1 V | without Q4, 5 V |
|---|---|---|---|---|
| 0.2 | -50.5 / -52.0 | -48.0 / -48.6 | -42.2 / -47.8 | -25.3 / -79.9 |
| 0.5 | -42.7 / -36.2 | -40.4 / -33.1 | -34.6 / -32.5 | -17.6 / -61.9 |
| 1.0 (one saw) | -37.5 / **-24.7** | -35.5 / -22.5 | -29.5 / -22.2 | -12.5 / -47.0 |
| 2.0 | -35.0 / -15.7 | -32.2 / -14.8 | -25.4 / -15.2 | -8.9 / -35.2 |

(Static curve, above the shelf.) H2 depends on how well the two match: -31 to -58 dB at 0.5 V for +-20 % of reverse gain. In the bass C8 moves the pair off balance and H2 comes back: -14 dB for 1 V at 55 Hz.

| Envelope, V | 0.3 | 0.4 | 0.5 | 0.6 | 0.7 | 0.85 | 1 | 1.5 | 2 | 3 | 4 | 5 | 5.4 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| dB re 5 V | -78 | -50.8 | -35.5 | -28.4 | -24.2 | -20.1 | -17.3 | -11.7 | -8.4 | -4.4 | -1.8 | 0 | +0.6 |
| op-amp pole, kHz | | | 1239 | 710 | 480 | 318 | 236 | 126 | 86 | 53 | 38 | 30 | 28 |
| C8 corner, Hz | | | 0.5 | 1.0 | 1.7 | 2.7 | 3.7 | 7.3 | 10.8 | 17.7 | 24.5 | 31 | 34 |

- **Gain at 5 V**: 2.64 above the shelf, 5.3 below it. Grade 330k: +0.8 dB. Reverse gain 3 to 6.5 for the same resistor: -3.0 to +2.5 dB, which is what the two resistors are for.
- **Threshold and closing**: as on the early machine: -40 dB at 0.46 V, -60 dB at 0.36 V, 2.4 and 2.6 time constants after a release from 5 V.
- **Thump**: -0.085 V on an instant attack, -0.074 V on 1 ms. Without Q4 it would be -0.29 and -0.25 V. Under 4 % of a loud note.
- **Treble**: nothing but the 4558 at a noise gain of 99: 30 kHz when open. **The later machine is bright**: -1.3 dB at 15 kHz against -9 on the early one. It hardly moves with the envelope.
- **Shelf**: `-50k (1 + 1 / (1 + s / 169.3 Hz))`: +6 dB at the bottom, half of it near 240 Hz. With C8, a 41 Hz note at full gain keeps about +4 dB.
- **Clipping**: IC5 never reaches its rails (5.4 V at most). Node 18 at +13 or -2.8 V only pushes the pair to its ceiling.
- **Level**: one saw at 10, filters open, 220 Hz: 4.56 Vpp at IC5, 3.0 Vpp at SIGNAL OUT at volume 10, 1.4 at 7. The early machine: 0.74 and 0.34 Vpp. **The later one is 13.8 dB louder for the same knobs.**
- **PHONES into EXT SIG IN**: the later low-pass inverts, so the loop has four inversions: it is **positive**, about +20 dB (+26 in the bass) at volume 10. It howls at once, held by the pair's ceiling.
- **R47**: only one resistor is drawn there. "R47 100K" stands on its left, "47K" alone on its right; no R46 exists on the sheet. 100k kept, as on the early board. With 47k: +1.4 dB at 5 V, same character.
- Temperature: +-0.2 dB for 10 K when open.

**The recipe.** A curve that saturates on both sides, on an axis squeezed by `X = w / sqrt(1 + w^2)`, `w = v18 / 16 / (5 VT)`: there a polynomial of degree 11 fits within -72 dB from 0.5 V of envelope up, over everything node 18 can give (-2.8 to +13 V).
The 45 rows of 5.6, 12 coefficients and the conductance `gs` seen from C8 each: 2.3 kB (`ms_vca2_table.h`, made by `tools/circuits/vca2_table.py`). A plain table of 226 x 65 currents (59 kB) was no better: -62 dB at 0.5 V, -71 to -75 above, inside +-1.2 V.
C8's voltage multiplies the current: `(I0 + t) e^(-v8 / 1.08 VT) - I0`. **Take the true exponential**: C8 swings by 0.1 V under loud low notes, and a cubic series runs away there. C8 then recharges through the pair in a short spike (27 V in the
simulation without rails, for a 40 Hz square of 3 V), so IC5 does reach its rails for an instant: clamp at +-13.5 V.

**Feed it the later low-pass directly**, `y18` in volts, not times 0.141. The curve itself, solved:

```c
static double pair_cur(double vs, double vbt, double ve)                       /* not on the Move: the table is a file */
{
    const double VT = .02585, Is = 7e-14, BF = 350, BR = 4.5, Rs = 206.25, Rbt = 330909.1;
    double lo = (vs < 0 ? vs : 0) - .001, hi = (vs > 0 ? vs : 0) + .02, e = exp(-ve/VT), p = 1, F = 0, y = 60;
    for (int n = 0; n < 40; n++) {                                             /* bisection on Q3's collector */
        double vc = .5*(lo + hi);  p = exp(-vc/VT);
        double K = Rbt*Is*(2*e/BF + (1 + p)/BR), a = vbt/VT, b = log((vbt + .2)/K);  y = a < b ? a : b;  if (y < -20) y = -20;
        for (int k = 8; k; k--) { double E = K*exp(y);  y -= (E + VT*y - vbt)/(E + VT); }               /* base voltage / VT */
        F = Is*exp(y);  if (vc + Rs*F*(e - p*(1 + 1/BR)) > vs) hi = vc; else lo = vc;
    }
    return F*(2*e*(1 + 1/BF) - p - 1);
}
/* per 44.1 kHz sample */
c, gs = row(veg - 1.1f*v8);  I0 = gs*.027918f;  E = exp(-v8*35.819f);          /* 1.08 VT */
g = tan(106.86f/(1 + 5e4f*gs));  G = g/(1 + g);                                /* pi 3 MHz / 88200 over the noise gain, argument 1.4 at most */
/* per 88.2 kHz sample */
w = v18*.483559f;  t = poly(c, w/sqrtf(1 + w*w));
t = (I0 + t)*E*(1 + (v8_ctl - v8)*35.819f) - I0 - t*v6*35.819f - v8*1e-5f;     /* v8_ctl: v8 when E was taken */
v8 += t*1.13379f;                                                              /* C8 */
e = (t - s9)*5.9945e-3f;  lp = e + s9;  s9 = lp + e;                           /* C9: 169.3 Hz */
e = (clamp(-5e4f*(t + lp), -13.5f, 13.5f) - s)*G;  y = e + s;  s = y + e;
v6 = (y1 - y)*4.6792e-3f;  y1 = y;                                             /* pin 6 */
```
Grade 330k: `Rbt` 420909.1, `BR` 6.4. INITIAL GAIN: `veg = max(veg, 1.517 vig - 0.988)`; +5 V gives +2.1 dB.
Output: 5.7 with `h = 1.1338 / tot` (C10 is 10 uF). To sit at the early machine's level, multiply by 0.204 afterwards (`MS_VCA2_MATCH`): the difference is real, but a switch between the two revisions should not jump by 14 dB.
Against the circuit: gain within 1 % up to 1 kHz, 3 % at 4 kHz, 6 % at 15 kHz; H2 and H3 within 0.4 dB up to 1 kHz, H2 1.4 dB high at 4 kHz; thump exact to 1 mV.

## 6. Aphex parameters

| Parameter | Real part, and mapping |
|---|---|
| `v1_wave` | SW-1. Noise = white through VR13 |
| `v1_pw` 0.05 to 0.95 | VR9 travel 0 to 1 gives width 50 % to 0, silent above 0.835. To keep presets: `width = min(pw, 1 - pw)`, `vth1 = 2.913 (1 - 2 width)`. New: let 0.95 reach silence, as the machine does |
| `v1_pwm_depth`, `pb_pwm_in` | add volts to `vth1` (range 3.49 V). Threshold below 0 gives widths over 50 %: harmless |
| `v2_wave` | SW-4. `Pulse` = 4.2 % |
| `v2_pw` | no such knob. Its default of 0.5 makes `Pulse` a square today. Proposal: 0.5 means "as the machine", any other value sets `vth2` |
| `mix_v1`, `mix_v2` | VR13, VR14: `w` = audio taper, then `lv()`. To keep an old balance solve `lv(w) = old x lv(1)` |
| `noise_color` | white: node after IC4a. Pink: IC4b |
| `mix_noise` | feature: a second 100kA pot and 100k into pin 2 of IC8a |
| `mix_sub` | feature: a flip-flop on VCO 1's reset, +-13.5 V through a slewing op-amp and 100k / 6.8k, then a 100kA pot and 100k into pin 2. Full level 0.76 V, like a pulse |
| `drive` | feature: make R73 variable, 100k to 1M: gain 1 to 10 (`10^drive`) before the +-13.5 V clamp. It stays clean itself; the filters' diodes do the rest, from about 3.7 V at node 13. **No makeup gain**: the diodes hold the level |
| `mix_fb` | PHONES to EXT SIG IN: `ext = clamp(-3.77 (y - c33), 13.5) x w`, added inside the bracket of 5.5, whose own minus sign makes the third inversion. 3.77 is volume 10, so that FB does not follow Volume. The loop needs one sample of delay (11 us): 20 degrees at 5 kHz |
| `mix_esp`, `pb_ext_sig` | J13: gain 1. 0 dBFS = 1.5 V peak (as `esp.md`) |
| `pb_vca_in` | J22: 0 to 5 V, highest wins. Today it adds |
| `vel_amt`, velocity | the machine has none. Attach it to the base current, after the threshold: `veg' = min(veg, 0.5 + (veg - 0.5) v)`; v = 0.46 gives -6 dB, 0.22 gives -12 dB. Scaling the envelope itself would shorten soft notes |
| `volume` | the pot of 5.7. Knob 0.7 is -10.3 dB, not -3.1 |
| `drift` | per unit: BR 3 to 6.5 (level, hide it), output pole 5.5 to 7.1 kHz, PW end 0.78 to 0.88, narrow pulse 2 to 6 %, C35 8 to 17 Hz. Per 10 K: 0.2 dB when open, 1 dB at 0.7 V of envelope. **Nothing moves by itself**: the invented +-4 % VCA wander has no source here |

Out of the knobs' reach on the real machine: PW modulation (MS-20), pink noise in the mixer without a cable, the ring of anything but pulses.

## 7. Acceptance numbers for the C code

Filters bypassed; "node 18" is driven directly. BR 4.5.

| # | Test | Expected | Tolerance |
|---|---|---|---|
| 1 | VCO 1 saw, triangle, pulse at node 13, knob 10 | 1.94, 1.92, 1.52 Vpp | 2 % |
| 2 | Ring at node 13, knob 10 | 1.21 Vpp | 2 % |
| 3 | VCO 1 saw at knob 5 against 10 | -13.3 dB (pulse -16.2) | 0.3 dB |
| 4 | PW 0, 4, 7 of 10: width | 49.9, 26.0, 8.1 % | 0.5 |
| 5 | PW 8.5 | silence | -80 dB |
| 6 | Square 55 Hz, 6 to 10 kHz against an ideal square | -2.4 dB | 0.3 dB |
| 7 | VCO 2 narrow pulse, 440 Hz | 4.2 % | 0.4 |
| 8 | The same at 2 and 4 kHz, swing at the op-amp | 17.8, 8.9 V | 5 % |
| 9 | Triangle, harmonics 2, 3, 4 | -27.3, -21.3, -32.0 dB | 0.5 dB |
| 10 | Ring with VCO 1 on triangle, then on saw | identical | null |
| 11 | Ring with PW at 9 | square of VCO 2, harmonics to 2 kHz (above, the ring's edges are sharper: 4.3) | 0.3 dB |
| 12 | Aliasing under 18 kHz: square 1660 Hz; ring 1664 x 1248 Hz | -74; -55 dB or better (C: -86; -90) | 3 dB |
| 13 | White at 1, 10, 15 kHz | 0, -0.5, -1.3 dB | 0.5 dB |
| 14 | Pink at 100 Hz, 1 kHz, 10 kHz | +19.6, 0, -20.2 dB | 0.7 dB |
| 15 | VCA gain, 0.1 V at 1 kHz, envelope 5 V and 1 V | 3.51, 0.468 | 2 % |
| 16 | The same at 5.6 kHz | 2.65, 0.394 | 3 % |
| 17 | The same at 30 Hz, envelope 5 V | 3.30 | 3 % |
| 18 | Gain at 0.6 V and 0.4 V of envelope against 5 V | -28.5, -50.2 dB | 0.5, 2 dB |
| 19 | Sine 200 Hz, 0.5 V, envelope 5 V | H2 -21.4, H3 -50.5 dB | 0.3, 1 dB |
| 20 | The same at 1 V of envelope | H2 -19.7, H3 -43.0 dB | 0.3, 1 dB |
| 21 | Sine 0.65 V, 5 V: peaks | +1.99, -2.49 V | 2 % |
| 22 | Thump, no signal, instant attack / 1 ms attack | -0.163 / -0.132 V | 3 % |
| 23 | MS-10, envelope 5 V: gain at 1 kHz, 0.05 V; H2 of 200 Hz at 0.3 V | 9.03; -19.3 dB | 2 %; 0.5 dB |
| 24 | Volume 10, 7, 5: gain and corner | 0.656 at 55 Hz, 0.305 at 27.6, 0.210 at 20.9 | 1 % |
| 25 | INITIAL GAIN 5 V against envelope 5 V | +0.8 dB | 0.2 dB |

C code against circuit (`audio_compare.py`): curve within -74 dB on the MS-20 and -58 on the MS-10 over +-1 V from 0.7 V of envelope up, -62 and -57 at 0.61 V, half-way between two rows. Whole VCA with envelope: -53 dB at 200 Hz, -44 dB at 2 kHz; MS-10 -54 and
-38; later MS-20 -46 and -34, its worst error being a delay of 2 to 5 us. Harmonics of the pulses within 0.11 dB to 15 kHz, triangle within 0.04 dB.

### Later VCA (KLM-307, 5.11), node 18 driven directly, IC5's pin measured, grade 240k

| # | Test | Expected | Tolerance |
|---|---|---|---|
| 26 | Gain, 0.1 V at 1 kHz, envelope 5 V and 1 V | 2.67, 0.372 | 2 % |
| 27 | The same at 100 Hz and 30 Hz, 5 V | 4.44, 3.58 | 2 % |
| 28 | The same at 5 kHz and 15 kHz, 5 V | 2.54, 2.31 | 2 %, 8 % |
| 29 | Gain at 0.6 V and 0.4 V of envelope against 5 V, 1 kHz | -28.4, -50.8 dB | 0.5, 2 dB |
| 30 | Sine 1 kHz, 1 V, 5 V: gain, H2, H3 | 2.28; -36.6; -25.1 dB | 2 %; 1; 0.5 dB |
| 31 | The same at 1 V of envelope | 0.297; -29.7; -22.5 dB | 2 %; 0.5; 0.5 dB |
| 32 | Sine 200 Hz, 0.5 V, 5 V | 3.68; -31.1; -38.3 dB | 2 %; 1; 0.5 dB |
| 33 | Sine 55 Hz, 1 V, 5 V | 3.84; -14.2; -23.0 dB | 2 %; 0.5; 0.5 dB |
| 34 | Sine 4 kHz, 1 V, 5 V | 2.18; -26.9; -24.9 dB | 4 %; 2; 0.5 dB |
| 35 | Thump, no signal, instant / 1 ms attack | -0.085 / -0.074 V | 3 % |
| 36 | Table at 5 V x 50k, both ends: node 18 at -2.8, +3, +13 V | +2.83, -2.67, -2.68 V | 1 % |
| 37 | Falling or rising saw, 220 Hz, +-0.93 V, 5 V | 4.56 Vpp, 1.61 V RMS | 3 % |
| 38 | Envelope 0.46 V against 5 V | -40 dB | 1 dB |
| 39 | Volume 10 and 7: gain and corner | 0.656 at 5.5 Hz, 0.305 at 2.8 Hz | 1 % |
| 40 | INITIAL GAIN 5 V against envelope 5 V | +2.1 dB | 0.2 dB |

## 8. Uncertain

1. **Reverse gain of the selected transistor**: 3 to 6.5 over both grades. The factory gave each grade its own base resistor (R126 or R124), so finished machines differ by less; a wrong pairing costs 2.6 dB. The character hardly moves. A measurement of any class K 2SC945 would settle it.
2. **Gain-bandwidth of the uPC4558C**: 3 MHz typical, +-25 %: output pole 5.5 to 7.1 kHz. It also sets the slow edges.
3. **Narrow pulse of VCO 2**: a difference of two close voltages. 0.1 V on either side is 1.7 % of width. 2 to 6 %.
4. **Audio taper** of VR13, VR14: mid-travel uncertain by a factor of 2.
5. Noise bandwidth: 7 to 35 kHz. 21 kHz rests on Korg printing the same 5 Vpp for both colours.
6. R62 = 100k: from its twin and its place on the board, value not printed.
7. R123 = 8.2k: read from a blurred digit. 6.2k gives +2.3 dB and as much more H2.
8. Slew rate of the 4558: 0.5 to 1.5 V/us between makers. Pulses would be 1 dB duller or brighter at 10 kHz.
9. Reset blip of the triangle (IC2b sees the 0.4 us flyback): under -80 dB at 100 Hz by estimate, left out.
10. The test number of node 18 appears twice on the MS-20 sheets (low-pass output and INITIAL GAIN jack). Here it means the low-pass output.

## 9. What the present code does differently, most audible first

1. **Output treble.** The comment says 12 kHz; the one-pole used is -0.65 dB at 5.6 kHz and -1.6 dB at 10 kHz. The machine: -2.5 and -5.4 dB. Every preset becomes darker. **A choice of sound**: offer "MS-20 output" next to today's.
2. **Drive is never off.** A tanh sits before the filter, with a gain of 3.25 at Init: H3 is -18 dB for a 0.5 sine. The real mixer is clean; the growl belongs to the filters' diodes.
3. **RING** multiplies the two selected waves (saw by saw, even noise). The machine XORs two pulses. Ring presets change completely.
4. **VCA** is a clean multiplication. Missing: H2 of -32 to -19 dB, the threshold, the thump, distortion that stays when the note dies. The "V72 transformer" and the last tanh add only **odd** harmonics (H3 -29 dB for 0.5): the opposite colour. Remove both.
5. **`Pulse` on VCO 2** is a square at its default. The machine: 4.2 %, thin and nasal, quieter above 1.3 kHz.
6. **Pink** is true pink, 3 dB per octave. The machine: 6. Real white is also 1.2 dB louder than a saw at the same knob (2.9 with what lies above 20 kHz); today they are equal.
7. **Knob laws.** The mixer is linear today (0.5 = -6 dB; machine -13 to -16). Volume 0.7 is -3 dB (machine -10). Convert the presets as in section 6, or keep today's laws and only change the sources.
8. **End of a note.** The VCA shuts at about 0.45 V. With real exponential releases, notes stop at 2.4 to 2.6 time constants.
9. Triangle without its flat top; PW that stops at 5 % instead of fading out; pulse edges too fast (+0.7 to +2.4 dB from 6 to 10 kHz).
10. Bass: 5 Hz today, 12 Hz with 28 to 55 Hz in the machine. At volume 10 a low E loses 5 dB. **Faithful here hurts bass presets**: proposal, freeze the corner at the value of volume 7 (28 Hz).
    Done as the parameter `bass`: Full freezes it, MS-20 lets the pot move it. Aphex's Volume is linear in amplitude, so its 0.7 is 0.88 of the pot's travel: the machine is then at 39 Hz, and Full gives 1.2 dB more at 41 Hz than the machine, 2.8 dB at Volume 1.
11. `pb_vca_in` adds to the envelope; the machine takes the higher.
12. Feedback: +0.5 at most, in phase, taken after the limiter. The machine: up to 2.2 times, inverted.

Where faithful may displease: points 1, 7, 10, and the thump (-0.13 V on a 1 ms attack: 6 % of a loud note, audible on filtered bass). Keep it, with a constant to turn it down:
multiplying the table's `c0` by 0 to 1 scales the thump and changes nothing else (0 removes it).
