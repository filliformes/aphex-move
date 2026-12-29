# External signal processor (MS-20 board KLM-129) and external input (MS-10)

Filliformes, 2026-12-29. Every number marked [sim] is printed by `python -I tools/circuits/esp_sim.py` (numpy only, about 40 s).

**In one paragraph.** The sound is amplified (0 to 74 dB, hard clipping at 13.5 V), then split. One branch goes to a peak follower and a trigger. The other goes through a 2-pole low cut and a 4-pole high cut into a
zero-crossing detector. **Every** crossing, up and down, fires a pulse of fixed width. The average of the pulses is a voltage proportional to Hz. The averaging filter is ganged with LOW CUT. So the pitch voltage is exact on
average, 1 to 12 ms late, rippled at twice the input frequency, fooled into octaves by strong harmonics, and it **falls to 0 V within some 30 ms when the sound stops**. It does not hold.

## 1. Sources

| Source | Used for |
|---|---|
| MS-20 service manual, page 5, lower half (KLM-129) | the whole circuit |
| MS-20, page 4 (KLM-127) | keyboard divider, VCO scale resistors, EXT SIG IN |
| MS-20, page 2 (specifications), page 8 (parts list) | printed ranges, part counts |
| MS-10 service manual, page 6 (right half of the diagram), pages 2 and 8 | external input |

Not in the manual: a board drawing of KLM-129, and any adjustment text for its two trimmers VR1 and VR2 (MS-20 pages 9 and 10 cover the VCOs, the keyboard and the filters only).

| Fact | Value | Tag |
|---|---|---|
| Input level, printed limits | processor input 0 dB max; EXT SIG IN 3 Vpp max | [read] |
| LOW CUT, HIGH CUT | 50 to 2500 Hz, 100 to 5000 Hz | [read] |
| CV OUT, ENV OUT, TRIG OUT | 0 to 8.4 V, 0 to 5 V, +5 V falling to ground | [read] |
| Two lamps: peak and trigger | TR5 circuit = peak, IC1b output = trigger | [read] |
| Keyboard volts for the top C | 8.386 V = 1046.5 Hz at 8', so 8.013 mV/Hz. The printed 8.4 V of CV OUT is this same note | [derived], the pitch section finds the same |
| 4558 and TL081 output limit | 13.5 V | [unsure], +-0.5 V |
| Set SIGNAL LEVEL so that the peak lamp lights on the loudest sounds | search extract of a user guide; the page itself refused access | [claimed] |

**Three points that are easy to get wrong.** (1) The six inverters of IC4 are in **series**, not in parallel: they square up the pulse. (2) The two trigger capacitors come from a comparator and from its inverse, so there are
**two pulses per cycle**. (3) The fourth comparator (pins 10, 11, 3) compares nothing: its inputs sit on the two rails, so its output is always low. It copies the low level of the one-shot's comparator, to keep the pulse width stable.

## 2. Inventory, MS-20 KLM-129

"model" = in the recipe; "lumped" = inside the named constant; "none" = left out, with the number.

| Part | Value | Job | Verdict |
|---|---|---|---|
| J1, R51 | 2.2k | input resistor, sets the 74 dB maximum | model (`gA`) |
| VR7 | 1M B | SIGNAL LEVEL: one part in series with the input, the other part is the feedback | model (`gA`, `gU`) |
| R53 | 1M | DC feedback of IC7a; halves the gain at the top of the knob | model (`gF`) |
| C17 | 100 pF | treble roll-off, from 33 kHz down to 2.6 kHz as the knob rises | model (`c17`) |
| C16, C15 | 1 uF each | coupling; low corner 17 to 23 Hz | model |
| R50, R49 | 10k, 220k | second stage, gain -22 | model |
| IC7 (4558), bandwidth | 3 MHz | moves the top corner from 3.2 to 2.6 kHz at full level | lumped in `c17` |
| IC7, rails | 13.5 V | both halves clip | model |
| IC7, slew | 1 V/us | full-scale saw at knob 0.75: -0.05 dB (2-5 kHz), -0.2 dB (5-10 kHz), -0.8 dB (10-18 kHz) | optional, one clamp |
| R47, R46, J9 | 22k, 2.7k | AMP OUT: x 0.1093, source 2.4k, never more than 1.48 Vpk (= the printed 3 Vpp) | model |
| R55, R56 | 680, 1k | divider into the low cut: x 0.595, source 405 ohm | model (`gn`, `r`) |
| C12, C10, R52, R45, VR6 (2 gangs), IC6a | 33 nF, 2k, 100k C | LOW CUT, two poles, Q 0.5 | model |
| R44, R42, C8, C9, VR5 (2 gangs), IC6b | 2k, 15 nF, 100k C | HIGH CUT, first pair | model |
| R43, R41, C5, C7, VR5 (2 gangs), IC5 | 2k, 15 nF, 100k C | HIGH CUT, second pair | model |
| R39, R40, J17 | 10k, 2.7k | FILTER OUT: x 0.2126, source 2.1k, at most 1.71 Vpk | model |
| R33 | 10k | comparator input resistor | none: 250 nA of input current gives 2.5 mV, 4 % of the threshold |
| IC2a, R28, R29, R30 | 339, 10k, 220k, 1k | comparator 1, thresholds +64.9 / -67.2 mV | model |
| IC2b, R31 | 339, 10k | inverts comparator 1 | none: a few us of delay, the same for every pulse |
| C4, C3, R15, R13, D2, D3, R14, R12, R10 | 220 pF, 22k, 47k, 10k | each rising edge gives TR2 a base pulse | lumped in T: 9.2 us hold [sim] |
| TR2 | 2SC1685 | empties C2 | lumped in T: 0.2 us between hFE 100 and 400 |
| C2 | 12000 pF styrol | timing capacitor | model (T) |
| R18, R23, R27, R32 | 220k, 22k, 10k, 4.7k | charge C2. The R27/R32 tap gives 5.4 V low, 11 V or more high, around the 4069's threshold | model (T) |
| IC2c, R17, R24, R25, VR2 | 339, 2.2M, 100k, 100k, 100k B | one-shot, trimmed by VR2 | model (T) |
| IC2d, R26 | 339, 15k | copy of the low level, see above | lumped in T (0.15 V) |
| IC4 | 4069, six in series | 0 or 15 V pulse, supply +15 V and ground | model (15 V) |
| R37, R54, VR6 (2 gangs), C11, C6, IC3 | 10k, 100k C, 56 nF | averager, two poles, Q 0.5, 26 to 280 Hz with LOW CUT | model |
| IC4 output resistance | about 300 ohm | in series with R37 | lumped (`10150`) |
| VR1, R22 | 10k, 4.7k | zero trim of IC3 | none once trimmed: 1 mV = 0.11 Hz |
| R36, VR4, R38, J18 | 470, 10k A, 1k | CV ADJUST | model |
| D4, R48, C1, R3 | 1S1555, 1k, 1 uF, 22k | peak follower | model |
| IC1a, R4, R2 | 4558, 100k, 100k | x 2, stops at 13.5 V | model |
| R11, R35, J29 | 2.7k each | ENV OUT, x 0.5, source 1.35k | model |
| IC1b, R19, R21, R20, VR3, R1 | 4558, 100k, 3.3k, 680, 10k B, 820 | trigger comparator and THRESHOLD | model |
| D1, R9, R34, J30 | 4.3k, 2.7k | TRIG OUT: 4.97 V at rest, 0 V while the sound is above threshold | model (gate) |
| R8, LED | 4.7k | trigger lamp | none: 6 mA, no path back to the sound |
| R5, R6, TR5, R7, LED | 100k, 150k, 2.7k | peak lamp: starts at ENV OUT 5.5 V, full at 6.7 V, about 7 Vpk at the amplifier | none (could feed a meter) |
| C13, C14 | 100 uF | supply decoupling | none: rails regulated, ripple under 2 mV |
| IC5, second half | not connected | spare | none |

Parts list: 220 pF x 2, 12000 pF styrol x 1, uPC339 x 1, printed pots 10k A, 10k B and 1M B x 1 each all agree. The list shows **one** four-gang 100k C where the drawing needs two.

### MS-10 external input

| Part | Value | Job | Verdict |
|---|---|---|---|
| R47, VR8, R50, IC5a | 4.7k, 1M B, 1M, 4558 | LEVEL, up to 40.5 dB, inverting, clips at 13.5 V | model |
| C11 | 10 uF | coupling, 3.4 Hz | none: -0.1 dB at 20 Hz |
| R56, R59 | 4.7k, 47 ohm | straight into pin 3 of the KORG35: x 0.0099 | model |
| R57 | 12k | brings the VCO to the same point | belongs to the filter section |

The MS-10 has **no** band-pass, pitch converter, follower or trigger for the external sound.

## 3. Stage map

### 3.1 SIGNAL LEVEL
Input current through R51 and the lower part of VR7; feedback through the upper part (after C16) and R53. Gain = 22 x (R_up || 1M) / (2.2k + R_low). Two inversions, so AMP OUT has the polarity of the input. [sim]

| Knob | Gain | -3 dB band | Clips with a sine of (1.0 = 1.5 V) | Weakest sine that moves the pitch comparator |
|---|---|---|---|---|
| 0.1 | 6.9 dB | 17 Hz - 17.4 kHz | +12.2 dBFS | -29 dBFS |
| 0.25 | 15.3 dB | 19 Hz - 8.0 kHz | +3.8 dBFS | -38 dBFS |
| **0.5** | **23.2 dB** | 21 Hz - 4.8 kHz | **-4.1 dBFS** | -46 dBFS |
| 0.75 | 31.4 dB | 22 Hz - 3.8 kHz | -12.3 dBFS | -54 dBFS |
| 0.9 | 40.1 dB | 23 Hz - 3.4 kHz | -21 dBFS | -63 dBFS |
| 1.0 | 73.9 dB | 23 Hz - 2.6 kHz | -55 dBFS | -96 dBFS |

- The last tenth of the travel adds 34 dB. **The amplifier gets darker as it gets louder.**
- IC7b always clips first, 22 times earlier than IC7a. With a full-scale input IC7a follows only above knob 0.95.
- While IC7b is on its rail its input draws 23 times less current, so C15 stops following the average of the wave. An uneven wave (above zero 61.6 % of the time) comes out at 58.0 % at knob 0.5. A plain clipper misses this. The recipe has it, almost free.

### 3.2 LOW CUT and HIGH CUT
With R = 2k + pot, both are chains of equal poles (Q = 0.5, no peak): low cut `w^2/(1+w)^2`, high cut `1/(1+w)^4`. The C tapers, used as rheostats, make the frequency rise almost evenly. [sim]

| Knob | R | LOW CUT: RC / -3 dB | HIGH CUT: RC / -3 dB |
|---|---|---|---|
| 0 | 102k | 47 / 73 Hz | 104 / 45 Hz |
| 0.25 | 52k | 93 / 144 | 204 / 89 |
| 0.5 | 18.7k | 258 / 398 | 568 / 247 |
| 0.75 | 10.3k | 467 / 712 | 1027 / 446 |
| 1 | 2k | 2411 / 3424 | 5305 / 2307 |

The printed ranges are the RC corners, where the high cut is already at **-12 dB**. Fully open, FILTER OUT is -3 dB at 2.3 kHz. At the top of LOW CUT the 405 ohm source costs 1.6 dB more.

### 3.3 Pitch to voltage, step by step
1. Comparator 1 flips when IC5 passes +65 mV, and back at -67 mV. IC2b makes the opposite signal.
2. Whichever of the two rises sends a spike through 220 pF. TR2 empties C2 to -15 V and holds it for 9 us.
3. C2 charges with a time constant of 370 us. IC2c's output is high until C2 meets its threshold. **T = 291.6 us** with VR2 at three quarters (195 to 319 us over its travel). Algebra and transistor-level simulation agree to 0.1 us.
4. A new spike during the pulse restarts it (retriggerable).
5. IC4 turns this into 0 / 15 V. Average = 15 V x 2 pulses x T x f = **8.748 mV per Hz** at IC3.
6. The averager smooths. IC3 stops at 13.5 V.

**Range.** A straight line from 0 to 1543 Hz (13.5 V). Pulses merge at 1715 Hz. Above, the voltage stays put: 1800 Hz reads 267 cents flat. An uneven wave reaches the end earlier, when its shorter half lasts less than T.

**Into the VCOs.** They want 8.013 mV/Hz at 8' and are linear in volts, so one setting of CV ADJUST tracks every octave: the mean error is 0 cents. Unison at 8' needs the knob almost at its end (travel 0.98); the end is +74 cents, the
bottom -4084 cents. At 4' the VCO sounds an octave above the input, at 16' an octave below. The pot has up to 3k of source resistance and node 3 is a load of 50k to 400k, so changing the scales moves the tuning by 4 to 25 cents.

**Lag and ripple follow LOW CUT.** [sim]

| LOW CUT | Lag | Within 50 cents after a start | Falls an octave after a stop | Ripple at 110 / 220 / 440 / 880 Hz (cents, peak to peak) |
|---|---|---|---|---|
| 0 | 12.3 ms | 33 ms | 10.4 ms | 109 / 26 / 5 / 1 |
| 0.25 | 6.7 ms | 18 ms | 5.7 ms | 360 / 85 / 18 / 3 |
| 0.5 | 3.0 ms | 8 ms | 2.5 ms | 1668 / 420 / 91 / 15 |
| 0.75 | 2.1 ms | 6 ms | 1.7 ms | 3196 / 859 / 191 / 32 |
| 1 | 1.1 ms | 3 ms | 1.0 ms | 8094 / 2552 / 613 / 104 |

The ripple is audio-rate FM at twice the input pitch: the buzz in the tracked note. If the two halves of the wave are unequal there is also FM at the input pitch, and much more of it: the 220 Hz saw at LOW CUT 0.6 gives 1770 cents.

**Octave errors.** A second harmonic at the comparator can double the count from 0.55 times the fundamental, depending on phase, and always does from 1.0 times. HIGH CUT is the cure, and it costs level.

**When the sound stops** the last pulse ends and the voltage falls: one octave in 10 ms, to a tenth in 30 ms (LOW CUT 0). The VCO dives, so the player closes the VCA with ENV OUT or the trigger.

### 3.4 Follower and trigger
- Taken **before** LOW and HIGH CUT. Positive half-waves only.
- Time constant 1 ms while the diode conducts: 90 % after 1 to 4 cycles for a normal level. Release 22 ms. Ripple 30 % at 100 Hz, 8 % at 440 Hz. ENV OUT = C1's voltage (4 Vpk at the amplifier gives 3.0 V at 100 Hz, 2.7 V at 440 Hz), never above 6.75 V.
- Trigger, in volts at ENV OUT, with the 300 Hz sine that fires it at SIGNAL LEVEL 0.5: [sim]

| THRESHOLD | on | off | sine |
|---|---|---|---|
| 0 | 0.78 V | 0.25 V | -23.3 dBFS |
| 0.1 | 1.44 | 0.82 | -19.3 |
| 0.25 | 2.41 | 1.69 | -15.7 |
| 0.5 | 3.97 | 3.18 | -11.9 |
| 0.75 | 5.50 | 4.78 | -9.4 |
| above 0.95 | - | - | never fires: IC1a stops first |

- Delay from sound to trigger: 0.7 ms (saw), 1.8 ms (drum), 9 ms (soft pluck). From 4 V at ENV OUT it takes 35 ms of silence to re-arm (THRESHOLD 0.1): faster repeats do not retrigger.

### 3.5 The external sound itself
It is **not** connected to the synth. The player patches AMP OUT or FILTER OUT into EXT SIG IN (100k into the mixer, like a VCO). Both outputs are divided to about 3 Vpp when the amplifier clips, the printed limit of that jack.
On the MS-10 the sound goes straight to the filter: up to 134 mV, where the VCO's pulse brings 1.9 mV. It can hit the KORG35 37 dB harder than the VCO does.

### 3.6 Five test sounds
Peaks at -12 dBFS, SIGNAL LEVEL 0.5. Error = median after removing the ripple. [sim]

| Sound | LOW / HIGH | Error, cents | Within 50 cents | Lag or settling | Ripple, cents pp |
|---|---|---|---|---|---|
| Sine sweep, 60 to 1500 Hz in 2 s | 0 / 1 | -35, all of it lag | 100 % | - | 11 |
| | 0.3 / 0.6 | -18 | 100 % | - | 54 |
| Saw 220 Hz, vibrato +-50 cents at 5.5 Hz | 0 / 1 | 0 | 100 % | lag 12.7 ms | 43 |
| | 0.3 / 0.6 | 0 | 100 % | lag 7.1 ms | 207 |
| | 0.6 / 1 | 0 | 100 % | lag 3.1 ms | 1770 |
| Voice-like, 150 Hz, second harmonic 3 x the first | 0 / 1 and 0 / 0.5 | **+1201: an octave up** | 0 % | - | 48, 34 |
| | 0 / 0.25 | +1 | 100 % | settles in 45 ms | 112 |
| | 0 / 0 | **no voltage at all**: 54 mV at IC5, 65 needed | - | - | - |
| Plucked string, 110 Hz | 0 / 1 | +1200, right only after 0.72 s | 30 % | - | 256 |
| | 0 / 0.3 | -2 | 100 % | settles in 30 ms, lost at 0.75 s | 206 |
| Drum, 180 to 55 Hz plus noise | 0 / 1 | -2 | 64 %, from 30 ms on | trigger on 1.8 ms, off 65 ms | 447 |

## 4. The recipe

### 4.1 Rates and levels
- **1.0 of line-in = 1.5 V at the jack** (3 Vpp, the printed limit). A 0 dBm sine is then -2.7 dBFS. At the default level (travel 0.5) the peak lamp starts at -10 dBFS and clipping at -4 dBFS: loud passages light it.
- Amplifier at **88.2 kHz**, because it clips and feeds the 2x audio path. Worst alias below 15 kHz for a sine 15 dB over the clip: -42 dB at 44.1 kHz, -57 dB at 88.2, **-74 dB at 88.2 with ADAA**. A full-scale sine of 1.2 kHz stays under -70 dB up to knob 0.95. At knob 1 (+74 dB) with a full-scale sine IC7a clips too, and its edges are not smoothed: -53 dB at 1.2 kHz, -40 at 3 kHz, -28 at 5 kHz. Two half steps per sample would give -51, -43, -39, and the slew limit as a plain clamp makes it worse (-39, -30, -26), so neither is used. Raise the line-in to 88.2 kHz with the half-band of the audio path.
- Everything else at **44.1 kHz per sample**, on the mean of two amplifier samples. Against the 176.4 kHz reference, on all five sounds: CV within 0.6 cents (median) and 4 cents (95 % of samples), envelope 0.04 dB rms (1.1 dB for an instant at an attack), trigger 0.05 ms. The comparators need no more.
- **Sub-sample edges.** T is 12.86 samples; rounding it to 13 is +19 cents. Keep T and the crossing time fractional, and feed the averager the *part* of the sample that is high. Without the fractional crossing time the ripple at 987 Hz rises from 0.6 to 1.5 cents.

### 4.2 Amplifier, per 88.2 kHz step
State `J17 J16 J15 r1 F1`, all 0. `x` = pot travel, `h = 1/88200`, `u` = jack volts.
```
gU = 1/max(x*1e6,100)   gA = 1/(2200+(1-x)*1e6)   gF = 1e-6   g1 = 1e-4   g2 = 1/230000   VK = 13.5/22
c17 = 100e-12 + (gF+gU+gA)/(2*pi*3e6)                    // C17 plus the op-amp's bandwidth
  w = 2*pi*8000;  tau = c17/(gF+gU);  q = w*h/2          // treble match: ADAA averages two samples
  c17 *= sqrt(max((cos(q)^2*(1+(w*tau)^2) - 1)/(tan(q)/q)^2, 1e-4))/(w*tau)
G17 = 2*c17/h   G16 = G15 = 2e-6/h
e = 1/(gF+G17)   D = 1/(gU+G16*(1+e*gU))   Q = D+1/G15   k1 = 1/(1+Q*g1)   k2 = 1/(1+Q*g2)

s = e*(J17 - u*gA);  a = D*(G16*s - J16);  P = a - J15/G15;  vr = P*k1
if      (vr >  VK) { vr = (P - Q*13.5*g2)*k2;  i = (vr+13.5)*g2; }         // IC7b on the low rail
else if (vr < -VK) { vr = (P + Q*13.5*g2)*k2;  i = (vr-13.5)*g2; }         // IC7b on the high rail
else                 i = vr*g1;
vn = a - D*i;  va = s - e*gU*vn;  m = 0
if (|va| > 13.5) { IC7a rail branch, below }
J17 = 2*G17*(va-m) - J17;  J16 = 2*G16*(va-vn) - J16;  J15 = 2*G15*(vn-vr) - J15
F  = |vr| < VK ? vr*vr/2 : VK*|vr| - VK*VK/2
vb = -22 * (|vr-r1| > 1e-3 ? (F-F1)/(vr-r1) : clamp((vr+r1)/2, -VK, VK));  r1 = vr;  F1 = F
```
IC7a rail branch: `va = +-13.5; S = 1/(gA+gU+gF+G17); m0 = S*(u*gA + va*(gF+G17) - J17); m1 = S*gU; D2 = 1/(G16+gU*(1-m1)); Q2 = D2+1/G15; a = D2*(G16*va - J16 + gU*m0)`, solve `vr` and `i` again with `D2`, `Q2`, then
`vn = a - D2*i; m = m0 + m1*vn`. No iteration anywhere. Every denominator is a sum of positive terms, so none can vanish.

In single precision, do not write the last line as `(F-F1)/(vr-r1)`: the difference of two large numbers gives 0.02 % of error and values above 13.5 V. Treat the cases apart: both samples inside, the mean; both beyond the same rail, the rail; one knee crossed (inside
point `i`, outside point `o`, sign `s` of `o`), `s*(VK - (VK-s*i)^2/(2*s*(o-i)))`; both knees crossed, `VK*(vr+r1)/|vr-r1|`. When the knob moves, `J17` is scaled so that C17 keeps its voltage.

Checked against a nodal simulation with real op-amps: 0.08 V rms of 13.5 at knob 0.5; 1.25 V at knob 1 with 0.5 Vpk (one sample of edge time). Treble error within 0.3 dB to 10 kHz, -0.9 dB at 12.5, -1.6 dB at 15.
`AMP_OUT = 0.1093*vb` (volts for node 12).

### 4.3 The rest, per 44.1 kHz sample
`fs = 44100`; `P(k) = 1e5*wA(1-k)`, `wA` = the audio taper; `v` = mean of the last two `vb`.
```
LOW CUT   R = 2000+P(lo); r = 404.76/R; q = sqrt(1+r); g = tan(0.5/(fs*33e-9*R*q)); k = (2+r)/q; gn = 0.5952/(1+r); a1 = 1/(1+g*(g+k))
          y = (v*gn - i2 - (g+k)*i1)*a1;  v1 = g*y+i1;  v2 = g*v1+i2;  i1 = 2*v1-i1;  i2 = 2*v2-i2
HIGH CUT  g = tan(0.5/(fs*15e-9*(2000+P(hi)))); G = g/(1+g)
          4 times: d = (y-z)*G;  y = d+z;  z = y+d                                    FILTER_OUT = 0.2126*y
EDGE      if      (!st && y >=  0.0649) { t = ( 0.0649-yp)/(y-yp); st = 1; }
          else if ( st && y <= -0.0672) { t = (-0.0672-yp)/(y-yp); st = 0; }          t clamped to 0..1;  yp = y
ONE-SHOT  T = 291.6e-6*fs = 12.860
          edge:    high = min(left,t) + 1-t;   left = T-(1-t)
          no edge: high = min(left,1);         left = max(left-1,0)
AVERAGER  g = tan(0.5/(fs*56e-9*(10150+P(lo)))); G = g/(1+g);  c = 15*high
          2 times: d = (c-q)*G;  c = d+q;  q = c+d                                    then c = min(c,13.5)
CV        a = 1000+1e4*wA(cv);  b = 470+1e4*(1-wA(cv));  Rs = a*b/(a+b);  V = c * a/(a+b) * RL/(RL+Rs)
FOLLOWER  d = v-c1;  i = d > 0 ? tab(d) : 0;  c1 += i*KA - c1*KR                      KA = 1/(fs*1e-6),  KR = 1/(fs*0.022)
          ENV_OUT = min(c1, 6.75)
TRIGGER   l = 820+1e4*x; h = 680+1e4*(1-x); rs = l*h/11500; b = (3300+rs)/(103300+rs)
          up = 15*l/11500*(1-b) + 13.5*b;   dn = 15*l/11500*(1-b) - 13.5*b
          e = min(2*c1,13.5);  on = on ? (e >= dn) : (e > up);  TRIG_OUT = on ? 0 : 4.97 V   (falling edge = trigger)
```
- `tab(d)`: current through D4 and R48. Solve `1.752*0.02585*ln(1+i/2.52e-9) + 1000*i = d` by Newton at start-up; 434 points, 1/32 V apart, straight lines between (`v` ends at 13.5 V and `c1` is never negative, so `d` stays under 13.5 V).
- `RL` = R(VCO 1) in parallel with R(VCO 2). VCO 1: 100k at 4', 200k at 8', 400k at 16', 800k at 32'. VCO 2: 100k at 2', and so on, an octave higher. VCO 2 leaves the sum when its own CV jack is used.
- Order: amplifier twice, then the lines above from top to bottom. Start and reset: every state 0.
- Knobs: smooth the travel over 10 ms, recompute coefficients every 32 samples, only while a knob moves. The filters are trapezoidal with real poles: safe under modulation.
- Guards: add 1e-15 V to `u` against denormals. The follower's explicit step is stable (largest `KA*di/dd` = 0.023).

**Cost.** Counted on the compiled header (`gcc -O2`, AArch64): about 385 instructions per 44.1 kHz sample in MS-20 mode, 100 of them in the half-band, 2 x 48 in the amplifier; 32 ns per sample on a desktop x86. Estimate 20 to 25 us per block on the Move
[derived, not measured there]. The YIN search (65 000 multiply-adds per block) does not run in this mode, nor in silence.

### 4.4 MS-10 variant

| Item | MS-20 | MS-10 |
|---|---|---|
| Input stage | IC7a and b as above | one inverting stage: `y = -clamp(u * Rp/(4700 + (1-x)*1e6), +-13.5)`, `Rp` = x*1M in parallel with 1M |
| Gain at travel 0.25 / 0.5 / 0.75 / 1 | 15 / 23 / 31 / 74 dB | -11.5 / -3.6 / +4.5 / +40.5 dB |
| Top corner | 33 to 2.6 kHz (C17) | no capacitor; the 4558's 3 MHz gives 28 kHz at travel 1 (-0.5 dB at 10 kHz), nothing to hear below 0.9 |
| Goes to | the player's cable | the filter input, x 0.0099, added to the VCO. Inverted |
| Band-pass, CV, ENV, TRIG | yes | none |

In the C header this stage has the same ADAA as IC7b (alias -72 dB, 15 dB over the clip). The averaging costs 0.56 dB at 10 kHz; a one-pole pre-emphasis gives it back, less what the 4558 loses.

## 5. Parameters

| Aphex | Machine | Proposed mapping | What each end gives |
|---|---|---|---|
| `esp_in_gain` 0..2 | VR7 | travel = value / 2 | 0: silence. 1.0 (default): 23 dB. 2: 74 dB, fuzz and noise |
| `esp_lo_cut` 0..1 | VR6 | travel; it also sets the averager | 47 Hz with 12 ms lag; 2411 Hz with 1 ms lag and heavy ripple |
| `esp_hi_cut` 0..1 | VR5 | travel | 104 Hz; 5305 Hz. Four poles |
| `esp_threshold` 0..1 | VR3 | travel | ENV 0.78 V; never. The default 0.1 fires at -19.3 dBFS, today at about -19 |
| `esp_cv_adj` 0..1 | VR4 | 0 to 0.5 = travel 0 to unison (0.98); 0.5 to 1 = unison to the end | -4084 cents; **in tune at the default 0.5**; +74 cents |
| `esp_pitch_mode` | - | add **"MS-20" as the fourth value**, so stored values keep their meaning | see below |
| `esp_aud_mix` 0..1 | none | a volume pot after AMP OUT | 1.0 = the machine |
| `mix_esp` 0..1 | none | a cable from AMP OUT to the mixer, with its own pot | 1.0 = a full 100k input |

**Features the machine does not have, and where they attach**

| Aphex | Attach as |
|---|---|
| `esp_pitch_slew` | scale C11 and C6 by 10^(slew - 0.1): the default 0.1 is the machine, 1.0 is eight times slower. Track and Quantized: one pole of 11.3 ms (what the present comment intends at 0.1) times the same factor, so that more slew is slower in every mode |
| `esp_env_atk` | scale R48: `KA = 22.68 * 0.001/atk`. 0.001 s is the machine |
| `esp_env_rel` | scale R3: `KR = 1/(fs*rel)`. 0.022 s is the machine |
| `esp_gate_pol` | "+" is the machine. "-" is an inverter on TRIG OUT, for which half of IC5 is free |
| Track, Quantized | another converter between FILTER OUT and the CV pot, into the same node (IC3) and with the **same 8.748 mV per Hz**, so that one position of CV ADJUST is in tune in every mode and the jack gives 8.013 mV per Hz there. Putting 8.013 mV/Hz *before* the pot, as an earlier version of this line said, can never be in tune: 147 cents flat at the unison position, 78 at the end of the pot |

**How the two trackers live together.** Same amplifier, filters, follower, trigger and jacks. Only the box between FILTER OUT and CV OUT changes.
- *MS-20*: fast, buzzing, falls when the sound stops, needs HIGH CUT set by hand.
- *Track / Quantized*: the right pitch whatever the harmonics, holds the last note, 86 Hz to 1.47 kHz. It listens only while FILTER OUT is loud enough for the machine's own comparator (65 mV at IC5, -46 dBFS at the default level); without that, hiss at -80 dBFS moves the held note by more than an octave when HIGH CUT is low. After an octave leap it is within 50 cents in some 90 ms, of which 57 are the search itself.

**Audio routing.** Let "ESP Audio" in `pb_ext_sig`, and `mix_esp`, be **AMP OUT**. At the default level its treble equals today's sound within 0.1 dB up to 10 kHz (one pole near 4.8 kHz against today's 5 kHz). Add "ESP Filter" (FILTER OUT) at the
**end** of the list. Giving FILTER OUT the old name would darken the presets by 8 dB at 5 kHz and 19 dB at 10 kHz.

**What the real machine's knobs cannot do:** separate the lag from LOW CUT, hold a pitch, lengthen the release, gate from the filtered sound.

## 6. Acceptance numbers for the C code
Program: `tests/esp_check.c` (all lines pass, 2026-12-29). Direct comparison with the simulation: `tools/circuits/esp_compare.py`.
Levels in dBFS at the line-in, 1.0 = 1.5 V. Unless stated: SIGNAL LEVEL travel 0.5, LOW 0, HIGH 1, THRESHOLD 0.1.

| # | Measure | Value | Tolerance |
|---|---|---|---|
| 1 | Amplifier, 1 kHz at -40 dBFS | 0.2138 Vpk | 0.1 dB |
| 2 | same, 50 Hz | 0.2012 Vpk | 0.1 dB |
| 3 | same, 5 kHz | 0.1509 Vpk | 0.3 dB |
| 4 | Level 0.25, 1 kHz at -40 dBFS | 0.0869 Vpk | 0.1 dB |
| 5 | Level 1.0, 1 kHz at -90 dBFS | 0.2203 Vpk | 0.2 dB |
| 6 | Any overload: amplifier; AMP OUT | 13.5 V; 1.476 V | 1 % |
| 7 | `1.5*(sin(200 Hz) + 0.5*sin(400 Hz + 1 rad))` V at the jack: time above zero at the amplifier | 58.0 % (a plain clipper: 61.6 %) | 0.5 points |
| 8 | 1234.5 Hz, 5.6 Vpk at the jack: worst alias below 15 kHz | -74 dB | under -70 dB |
| 9 | Amplifier to IC5, 47.3 Hz | -10.5 dB | 0.2 dB |
| 10 | same, 300 Hz | -4.8 dB | 0.1 dB |
| 11 | same, 568.4 Hz, HIGH 0.5 | -16.64 dB | 0.1 dB |
| 12 | same, 1 kHz, LOW 1 | -22.06 dB | 0.2 dB |
| 13 | IC3 mean, 220 / 440 / 1400 Hz sine | 1.9246 / 3.8492 / 12.2475 V | 0.1 % (2 cents) |
| 14 | IC3 at 1800 Hz | 13.50 V | 0.1 % |
| 15 | CV ripple pp, 110 / 220 / 440 Hz | 109 / 26 / 5.5 cents | 5 % |
| 16 | CV ripple pp, 440 Hz, LOW 0.5 | 91 cents | 5 % |
| 17 | Step 220 to 440 Hz: reaches 330 Hz; 418 Hz | 10.9 ms; 24.5 ms | 1.5 ms |
| 18 | 440 Hz stops: down to 220 Hz; 22 Hz | 11.2 ms; 30.1 ms | 1.5 ms |
| 19 | IC3, 300 Hz at -46.5 dBFS; at -45.0 dBFS | 0 V; 2.625 V | exact; 0.5 % |
| 20 | ENV OUT, 100 Hz at -12 dBFS: peak; trough | 4.16 V; 2.92 V | 2 % |
| 21 | ENV OUT release, to 1/e | 22.0 ms | 0.5 ms |
| 22 | Trigger on / off in ENV OUT volts, THRESHOLD 0.1; 0.5 | 1.44 / 0.82; 3.97 / 3.18 V | 1 % |
| 23 | CV ADJUST pot at 0; at 1 (both VCOs at 8'), from unison | -4084; +74 cents | 5 cents |
| 24 | Voice-like test (3.6), HIGH 1; HIGH 0.25 | +1201; +1 cents | 5 cents |
| 25 | Saw with vibrato (3.6), LOW 0; LOW 0.3 with HIGH 0.6 | lag 12.7 ms; 7.1 ms | 1 ms |
| 26 | MS-10 input at travel 0.5; 1.0, small signal | -3.6 dB; +40.5 dB | 0.1 dB |

## 7. Spread and temperature

| Quantity | Unit to unit | With temperature |
|---|---|---|
| LOW and HIGH CUT corners (film 10 %, pot 20 %, resistors 5 %) | +-4.5 semitones at the bottom, +-4 in the middle, +-2 at the top (2 sigma) [sim] | a few cents per 10 C [derived] |
| Volts per Hz | trimmed by VR2, then by the player's knob | about -5 cents per 10 C (carbon film -250 ppm/C, styrol -120 ppm/C assumed) [sim] |
| Follower release (C1 +-20 %) | 18 to 26 ms | small |
| Trigger thresholds (resistors 5 %) | about +-5 % | small |
| Amplifier top corner (C17 +-10 %) | +-10 % | small |

These are fixed offsets, one set per machine. **Nothing here wanders** while playing: the ripple is the movement one hears.

## 8. What is uncertain
1. **VR2's factory setting.** No text found. Unison at 8' can only be reached with VR2 above 65k; 75k is a choice. Between 65k and 100k the end of CV ADJUST moves from +4 to +229 cents and the ceiling from 1607 to 1411 Hz. The default stays in tune in all cases.
2. **Volts at Move's line-in.** I found no published figure, and Move has its own input gain. 1.5 V is a design choice; +-6 dB only moves the knob.
3. **Tapers.** The house law puts LOW CUT 0.5 at 258 Hz. A real C curve could give 200 to 350 Hz (a guess, not measured).
4. **Supply of the 4069**: not drawn. +15 V and ground is derived: 30 V would exceed its rating, and the R27/R32 tap swings around 7.5 V.
5. **Low level of the 339**: 0.15 V assumed. 0.1 V more or less is 8 cents of CV, removed by VR2.
6. Op-amp rails 13.5 V: +-0.5 V is 0.3 dB of clip level and of ENV ceiling.
7. Labels hard to read, values clear: D3 (or D5), R15 (or R16), R54 (or R64).
8. Direction of the pots: clockwise = more level and higher frequency is assumed; it is not marked.

## 9. What the present code does differently, most audible first

| # | Today (`src/dsp/aphex.c`) | Machine | Heard as |
|---|---|---|---|
| 1 | **Track is very slow, and this is a fault.** In `update_esp`, `esp_pitch_smoothed` moves once per *block*, while its comment says per sample: time constant 1.45 s at the default slew. After an octave leap it takes 4.6 s to come within 50 cents. The knob is also backwards: more slew is faster | lag 1 to 12 ms | a melody becomes a slow glide. Applied per sample, as the comment intends, it would be 36 ms |
| 2 | the pitch holds when the sound stops | falls an octave in 10 ms, to a tenth in 30 | the dive at the end of a note |
| 3 | no ripple | 26 cents at 220 Hz, 109 at 110 Hz, far more with LOW CUT up | the buzz of the tracked voice |
| 4 | YIN rejects octave errors by design | jumps an octave with a strong second harmonic | yodelling; HIGH CUT becomes a playing control |
| 5 | gain x 0 to x 2, no clipping | up to 74 dB, hard clip, darker when louder | the preamp as a fuzz |
| 6 | follower 5 / 100 ms, full wave, ripple 1.6 % at 100 Hz | 1 / 22 ms, half wave, ripple 30 % | the filter follows consonants, and growls with the bass |
| 7 | follower and gate listen **after** Lo Cut and Hi Cut | before | today, tuning the tracker changes the gate |
| 8 | one-pole filters, 354 and 707 Hz at mid travel | two and four poles, 258 and 568 Hz | matters for the tracker and FILTER OUT |
| 9 | gate checked once per block (up to 2.9 ms late), hysteresis 3.1 dB everywhere | continuous; 4.9 dB at 0.1, 1.9 dB at 0.5 | tighter drum triggers |
| 10 | `esp_cv_adj` is declared -1..1 in `module.json`, but the code stops at 0 | - | the lower half of the knob does nothing |
| 11 | MS-10 Mode keeps the whole processor, and `CLAUDE.md` says the MS-10 had one | an input amplifier only | keep it as a convenience, correct the note |

**Where being faithful hurts playing or moves presets**
- *Level.* With the same `esp_in_gain`, the external sound is about 9 dB louder against the VCOs and clips from -4 dBFS. At 1.5 (Talk Box, ESP Mangler) it clips from -12 dBFS. For the loudness of today: 1.0 becomes 0.43, 1.2 becomes 0.51, 1.3 becomes 0.55, 1.5 becomes 0.62. This takes the VCO pulse as 0.81 V at the mixer; the mixer section has the final figure.
- *Envelope depth.* ENV OUT / 5 V gives 0.8 for a sine at -12 dBFS, where today's value is 0.23. Talk Box (LPF) and Audio Tracker (initial gain) open much further. The jack is 0 to +5 V; the present code turns it into -1..+1 for most jacks.
- *Follower times.* 1 / 22 ms makes bass notes growl. Keep the two parameters. Making 0.001 and 0.022 the defaults is a choice by ear; no preset sets them.
- *Pitch.* In MS-20 mode Vocal Harmonizer and Audio Tracker dive between notes and need HIGH CUT set for the voice. Suggested: leave them on Track, with fault 1 repaired, and show MS-20 mode in a new preset.
