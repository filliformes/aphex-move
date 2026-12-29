#!/usr/bin/env python3
"""esp_sim.py - reference for the MS-20 EXTERNAL SIGNAL PROCESSOR (board KLM-129) and the MS-10 external input.
Filliformes, MIT. Needs numpy only.    python -I esp_sim.py    (about a minute) prints every number quoted in docs/circuits/esp.md

Reference   exact AC formulas, a nodal op-amp simulation of the input amplifier, a transistor-level simulation of the one-shot,
            and the whole chain at 176.4 kHz with exact pulse edges.
Recipe      class Esp + amp(): the discrete model proposed for the C code (amplifier 88.2 kHz, everything else 44.1 kHz).
Volts are real volts at the drawn node. Rails +15 / -15 V.
"""
import math, sys, time
import numpy as np

FS, FR = 44100.0, 176400.0
VREF = 1.5                                   # volts at the SIGNAL IN jack for a line-in sample of 1.0 (3 Vpp)
RAIL = 13.5                                  # 4558 and TL081 output limit
VT = 0.02585
R51, R53, R50, R49 = 2200.0, 1e6, 1e4, 2.2e5
C17, C16, C15 = 100e-12, 1e-6, 1e-6
WT = 2 * np.pi * 3e6                         # 4558 gain-bandwidth
K8 = None                                    # V per Hz of the VCOs at 8', set below
db = lambda v: 20 * np.log10(np.abs(v))

def analog(v, H, fs):
    """pass v through the exact analogue response H(f), by FFT with room for the tail"""
    n = len(v); m = 1 << int(math.ceil(math.log2(n + 0.25 * fs))); f = np.fft.rfftfreq(m, 1 / fs); f[0] = 1e-9
    return np.fft.irfft(np.fft.rfft(v, m) * H(f), m)[:n]

def resample(v, up, down):
    """change of rate by FFT, band-limited to the lower rate (both ends of v are silent or padded)"""
    pad = 256 * down; w = np.concatenate([np.zeros(pad), v, np.zeros(pad + (-(len(v) + 2 * pad)) % (2 * down))]); n = len(w); m = n * up // down
    Y = np.fft.rfft(w); k = min(n, m) // 2; Z = np.zeros(m // 2 + 1, complex); Z[:k] = Y[:k]
    return (np.fft.irfft(Z, m) * m / n)[pad * up // down:][:-(-len(v) * up // down)]

def wA(x):
    """audio taper: two straight lines"""
    return x / 3 if x <= 0.6 else 0.2 + 2 * (x - 0.6)

def cut_pot(knob): return 1e5 * wA(1 - knob)          # C taper used as a rheostat: LOW CUT and HIGH CUT, 100k down to 0

# ---------------------------------------------------------------- 1. input amplifier IC7
def amp_H(f, x):
    """exact small-signal gain jack -> IC7b output (node of the AMP OUT divider), knob x"""
    s = 2j * np.pi * np.asarray(f, float); RU = max(x * 1e6, 100.); Ra = R51 + (1 - x) * 1e6
    c = C17 + (1 / R53 + 1 / RU + 1 / Ra) / WT; t = C15 * R50
    vn = -1 / Ra / ((1 / R53 + s * c) * (1 + 1 / (s * C16 * RU) + (C15 / C16) / (1 + s * t)) + 1 / RU)
    return vn * s * t / (1 + s * t) * -R49 / R50

def amp(vin, x, fs, adaa=False, slew=0.0):
    """IC7a + IC7b, trapezoidal, closed form, both op-amp rails. This is the recipe (run it at 88200) and, at 176400, the reference."""
    T = 1 / fs; gU = 1 / max(x * 1e6, 100.); gA = 1 / (R51 + (1 - x) * 1e6); gF = 1 / R53
    c17 = C17 + (gF + gU + gA) / WT
    if adaa:                                                     # ADAA averages two samples: give back what it and the bilinear map take, exact at 8 kHz
        w = 2 * np.pi * 8e3; tau = c17 / (gF + gU); c17 *= math.sqrt(max((math.cos(w * T / 2) ** 2 * (1 + (w * tau) ** 2) - 1) / (math.tan(w * T / 2) / (w * T / 2)) ** 2, 1e-4)) / (w * tau)
    G17 = 2 * c17 / T; G16 = 2 * C16 / T; iG15 = T / (2 * C15); G15 = 1 / iG15
    e = 1 / (gF + G17); D = 1 / (gU + G16 * (1 + e * gU)); Q = D + iG15
    g1, g2 = 1 / R50, 1 / (R50 + R49); k1, k2 = 1 / (1 + Q * g1), 1 / (1 + Q * g2)
    S = 1 / (gA + gU + gF + G17); m1 = S * gU; D2 = 1 / (G16 + gU * (1 - m1)); Q2 = D2 + iG15
    VK = RAIL * R50 / R49; J16 = J15 = J17 = 0.0; r1 = F1 = y1 = 0.0; dv = slew / fs
    out = np.empty(len(vin))
    for n, u in enumerate(vin.tolist()):
        s = e * (J17 - u * gA); a = D * (G16 * s - J16); P = a - J15 * iG15; vr = P * k1; q = Q; d = D; ka, kb = k1, k2; m = 0.0; hard = False
        for _ in (0, 1):
            if vr > VK: vr = (P - q * RAIL * g2) * kb; i = (vr + RAIL) * g2; vb = -RAIL
            elif vr < -VK: vr = (P + q * RAIL * g2) * kb; i = (vr - RAIL) * g2; vb = RAIL
            else: i = vr * g1; vb = vr * -22.0
            vn = a - d * i
            if hard: m = m0 + m1 * vn; break
            va = s - e * gU * vn
            if -RAIL <= va <= RAIL: break
            hard = True; va = RAIL if va > 0 else -RAIL          # IC7a on its rail: its minus input leaves ground
            m0 = S * (u * gA + va * (gF + G17) - J17); d = D2; q = Q2; a = D2 * (G16 * va - J16 + gU * m0)
            P = a - J15 * iG15; ka = 1 / (1 + Q2 * g1); kb = 1 / (1 + Q2 * g2); vr = P * ka
        J17 = 2 * G17 * (va - m) - J17; J16 = 2 * G16 * (va - vn) - J16; J15 = 2 * G15 * (vn - vr) - J15
        if adaa:
            F = 0.5 * vr * vr if abs(vr) < VK else VK * abs(vr) - 0.5 * VK * VK; h = vr - r1
            vb = -22.0 * ((F - F1) / h if abs(h) > 1e-3 else max(-VK, min(VK, 0.5 * (vr + r1)))); r1, F1 = vr, F
        if slew: vb = y1 + max(-dv, min(dv, vb - y1)); y1 = vb
        out[n] = vb
    return out

def amp_nodal(vin, x, fs):
    """independent check: six nodes, two op-amps with one pole and tanh rails, trapezoidal, Newton"""
    T = 1 / fs; Ra = R51 + (1 - x) * 1e6; RU = max(x * 1e6, 100.); N = 6            # m a n r q b
    G = np.zeros((N, N)); 
    def add(M, i, j, g):
        for p in (i, j):
            if p >= 0: M[p, p] += g
        if i >= 0 and j >= 0: M[i, j] -= g; M[j, i] -= g
    for i, j, r in ((0, -1, Ra), (0, 2, RU), (0, 1, R53), (3, 4, R50), (4, 5, R49)): add(G, i, j, 1 / r)
    caps = [(0, 1, C17), (1, 2, C16), (2, 3, C15)]; J = [0.0] * 3
    for i, j, c in caps: add(G, i, j, 2 * c / T)
    v = np.zeros(N); st = [0.0, 0.0]; ops = ((1, 0), (5, 4)); out = np.empty(len(vin))
    for k, u in enumerate(vin):
        b = np.zeros(N); b[0] = u / Ra
        for c, (i, j, _) in enumerate(caps): b[i] += J[c]; b[j] -= J[c]
        for _ in range(40):
            A = G.copy(); r = b.copy()
            for o, (no, nm) in enumerate(ops):
                X = st[o] - T * WT * v[nm]; X = max(-60., min(60., X)); th = math.tanh(X / RAIL); df = max((1 - th * th) * T * WT, 1e-9)
                A[no, :] = 0; A[no, no] = 1; A[no, nm] = df; r[no] = RAIL * th + df * v[nm]
            w = np.linalg.solve(A, r); dx = abs(w - v).max(); v = w
            if dx < 1e-6: break
        for o, (no, nm) in enumerate(ops): st[o] = max(-2.5 * RAIL, min(2.5 * RAIL, st[o] - T * WT * v[nm]))
        for c, (i, j, C) in enumerate(caps): J[c] = 4 * C / T * (v[i] - v[j]) - J[c]
        out[k] = v[5]
    return out

# ---------------------------------------------------------------- 2. band-pass
RS, KD = 680 * 1000 / 1680.0, 1000 / 1680.0            # R55, R56 seen from C12

def lowcut_H(f, knob):
    R = 2000 + cut_pot(knob); w = 2j * np.pi * np.asarray(f, float) * 33e-9 * R; r = RS / R
    return KD * w * w / ((1 + r) * w * w + (2 + r) * w + 1)

def highcut_H(f, knob): return 1 / (1 + 2j * np.pi * np.asarray(f, float) * 15e-9 * (2000 + cut_pot(knob))) ** 4

def bandpass(v, lo, hi, fs=FR): return analog(v, lambda f: lowcut_H(f, lo) * highcut_H(f, hi), fs)

# ---------------------------------------------------------------- 3. frequency to voltage
VTU, VTD = 15 * 221 / 231 / 221, -14.85 / 221          # comparator 1: R28 10k pull-up, R29 220k, R30 1k

def oneshot(vr2, vol=0.15, vce=0.05, hold=8e-6, C2=12e-9, R18=2.2e5, R23=2.2e4, Rpu=14.7e3, R24=1e5, R25=1e5, R17=2.2e6):
    """pulse width by algebra: the resistor network is linear, one capacitor. Returns T, threshold, final voltage, time constant."""
    M = np.array([[1 / Rpu + 1 / R23 + 1 / R24, -1 / R24], [-1 / R24, 1 / R17 + 1 / R24 + 1 / (R25 + vr2)]])
    p = [np.linalg.solve(M, [15 / Rpu + v / R23, 15 / R17 + (vol - 15) / (R25 + vr2)]) for v in (0.0, 1.0)]
    dP, dT = p[1] - p[0]; a = (15 / R18 + p[0][0] / R23) / C2; b = (1 / R18 + (1 - dP) / R23) / C2
    vth = p[0][1] / (1 - dT); return hold + math.log((a / b + 15 - vce) / (a / b - vth)) / b, vth, a / b, 1 / b

def oneshot_transistor(vr2, c2_start=-12.27, h=1e-7, dur=450e-6, bf=200., br=5., Is=1e-14, vol=0.15, Cp=220e-12):
    """the same with C4, D, R14, R16, R10 and TR2 (Ebers-Moll), rising edge of a comparator at t = 0. Volts above the -15 V rail."""
    g = 1 / np.array([1e4, 2.2e4, 4.7e4, 1e4, 2.2e5, 2.2e4, 14.7e3, 1e5, 2.2e6, 1e5 + vr2]); g1, g13, g14, g10, g18, g23, gpu, g24, g17, g25 = g
    ex = lambda q: math.exp(q) if q < 60 else math.exp(60) * (q - 59); nvt = 1.752 * VT; Isd = 2.52e-9
    x = np.array([vol, 0., 0., 0., c2_start + 15, vol, .8]); qk = x[0] - x[1]; vc = x[4]; hi = True; t_on = clamp = 0.0
    for i in range(int(dur / h)):
        for _ in range(60):
            p, k, d, b, c, P, T = x; ed = ex((k - d) / nvt); gd = Isd * ed / nvt + 1e-12; idd = Isd * (ed - 1)
            ee, ec = ex(b / VT), ex((b - c) / VT); gf, gr = Is * ee / VT, Is * ec / VT; If, Ir = Is * (ee - 1), Is * (ec - 1)
            gc = Cp / h; icp = gc * (p - k - qk); J = np.zeros((7, 7))
            f = np.array([(p - 30) * g1 + icp, k * g13 - icp + idd, (d - b) * g14 - idd, (b - d) * g14 + b * g10 + If / bf + Ir / br,
                          (c - 30) * g18 + (c - P) * g23 + 12e-9 / h * (c - vc) + If - Ir * (1 + 1 / br),
                          (P - 30) * gpu + (P - c) * g23 + (P - T) * g24 if hi else P - vol, (T - 30) * g17 + (T - P) * g24 + (T - vol) * g25])
            J[0, 0] = g1 + gc; J[0, 1] = J[1, 0] = -gc; J[1, 1] = g13 + gc + gd; J[1, 2] = J[2, 1] = -gd; J[2, 2] = g14 + gd; J[2, 3] = J[3, 2] = -g14
            J[3, 3] = g14 + g10 + gf / bf + gr / br; J[3, 4] = -gr / br; J[4, 4] = g18 + g23 + 12e-9 / h + gr * (1 + 1 / br); J[4, 3] = gf - gr * (1 + 1 / br); J[4, 5] = -g23
            if hi: J[5, 5] = gpu + g23 + g24; J[5, 4] = -g23; J[5, 6] = -g24
            else: J[5, 5] = 1
            J[6, 6] = g17 + g24 + g25; J[6, 5] = -g24
            dx = np.linalg.solve(J, -f); m = max(abs(dx[3]), abs(dx[2] - dx[1]) / 2); x = x + dx * (1. if m < .1 else max(.1 / m, .02))
            if abs(dx).max() < 1e-7: break
        qk = x[0] - x[1]; vc = x[4]; hi = x[4] < x[6]
        if hi: t_on = (i + 1) * h
        if x[4] < 0.15: clamp = (i + 1) * h
    return t_on, clamp

VR2 = 7.5e4                                            # factory trimmer, see the doc
PULSE = oneshot(VR2)[0]
VPH = 2 * 15.0 * PULSE                                 # volts per Hz at IC3
KBD_TOP = 15 * (1 / (1 / 118e3 + 1 / 7210)) / (1 / (1 / 118e3 + 1 / 7210) + 403) * 4270 / 7210
K8 = KBD_TOP / 1046.5

def edges(v, fs):
    """switching times (s) of comparator 1 with hysteresis"""
    up = np.flatnonzero((v[:-1] < VTU) & (v[1:] >= VTU)); dn = np.flatnonzero((v[:-1] > VTD) & (v[1:] <= VTD))
    ev = sorted([(i + (VTU - v[i]) / (v[i + 1] - v[i]), 1) for i in up] + [(i + (VTD - v[i]) / (v[i + 1] - v[i]), 0) for i in dn])
    st, out = 0, []
    for t, s in ev:
        if s != st: out.append(t / fs); st = s
    return np.array(out)

def pulses(ed, n, fs, T=None):
    """part of each sample during which the retriggerable one-shot is high"""
    T = T or PULSE; u = np.zeros(n); seg = []
    for t in ed:
        if seg and t <= seg[-1][1]: seg[-1][1] = t + T
        else: seg.append([t, t + T])
    for a, b in seg:
        a *= fs; b *= fs; i, j = int(a), int(b)
        if i >= n: break
        if i == j: u[i] += b - a
        else:
            u[i] += i + 1 - a; u[i + 1:min(j, n)] += 1
            if j < n: u[j] += b - j
    return u

def averager(u, lo, fs, Ro=300.):
    """R37, R54, two gangs of VR6, C11, C6, IC3; Ro = output resistance of the 4069"""
    P = cut_pot(lo); r1, r2, C = 1e4 + Ro + P, 1e4 + P, 56e-9
    return np.clip(analog(15 * u, lambda f: 1 / ((2j * np.pi * f * C) ** 2 * r1 * r2 + 2j * np.pi * f * C * (r1 + r2) + 1), fs), 0, RAIL)

def cv_adjust(x, RL=None):
    """VR4 10k A + R38 1k behind R36 470: jack volts per IC3 volt, and the wiper's source resistance"""
    w = 1e4 * wA(x); lo, hi = 1000 + w, 470 + 1e4 - w; g = lo / (lo + hi); rs = lo * hi / (lo + hi); return g * (RL / (RL + rs) if RL else 1), rs

# ---------------------------------------------------------------- 4. envelope follower, trigger, peak LED
def d4r48(u):
    """current through 1S1555 + 1k for a total drop u"""
    u = np.asarray(u, float); i = np.maximum((u - .6) / 1e3, 1e-9)
    for _ in range(60):
        f = 1.752 * VT * np.log1p(i / 2.52e-9) + 1e3 * i - u; i = np.maximum(i - f / (1.752 * VT / (i + 2.52e-9) + 1e3), 0)
    return i
_G = d4r48(np.arange(0, 30, 1e-3)).tolist()

def follower(vb, fs, C1=1e-6, R3=2.2e4):
    """C1 volts"""
    vc, h, o = 0.0, 1 / (fs * C1), np.empty(len(vb))
    for n, v in enumerate(vb.tolist()):
        d = v - vc; vc += h * ((_G[int(d * 1000)] if d > 0 else 0.0) - vc / R3); o[n] = vc
    return o

def thresholds(x):
    """volts at IC1a's output (twice C1) where IC1b flips: sound on, sound off"""
    lo, hi = 820 + 1e4 * x, 680 + 1e4 * (1 - x); rs = lo * hi / (lo + hi); b = (3300 + rs) / (103300 + rs)
    vw = 15 * lo / 11500; return vw * (1 - b) + 13.5 * b, vw * (1 - b) - 13.5 * b

def gate(c1, x, fs):
    up, dn = thresholds(x); e = np.minimum(2 * c1, RAIL); st, ev = 0, []
    for i in np.flatnonzero((e > up) | (e < dn)):
        if st == 0 and e[i] > up: st = 1; ev.append((i / fs, 1))
        elif st == 1 and e[i] < dn: st = 0; ev.append((i / fs, 0))
    return ev

# ---------------------------------------------------------------- 5. the recipe
class Esp:
    """One call per 44.1 kHz sample, written as the C code would be. Input: IC7b volts (mean of the two 88.2 kHz steps of amp())."""
    def __init__(s, lo, hi, thr, atk=1e-3, rel=22e-3, T=None):
        R = 2000 + cut_pot(lo); r = RS / R; q = math.sqrt(1 + r)
        s.g = math.tan(0.5 / (FS * 33e-9 * R * q)); s.k = (2 + r) / q; s.gn = KD / (1 + r); s.a1 = 1 / (1 + s.g * (s.g + s.k)); s.i1 = s.i2 = 0.0
        g = math.tan(0.5 / (FS * 15e-9 * (2000 + cut_pot(hi)))); s.Gh = g / (1 + g); s.z = [0.0] * 4
        g = math.tan(0.5 / (FS * 56e-9 * (10150 + cut_pot(lo)))); s.Ga = g / (1 + g); s.q = [0.0, 0.0]
        s.T = (T or PULSE) * FS; s.left = 0.0; s.st = 0; s.vp = 0.0
        s.vc = 0.0; s.kc = 1 / (FS * 1e-6) * 1e-3 / atk; s.kr = 1 / (FS * rel); s.up, s.dn = thresholds(thr); s.on = 0
        s.tab = d4r48(np.arange(0, 29, 1 / 32)).tolist()                                     # 928 floats
    def step(s, vb):
        x = vb * s.gn; y = (x - s.i2 - (s.g + s.k) * s.i1) * s.a1; v1 = s.g * y + s.i1; v2 = s.g * v1 + s.i2
        s.i1 = 2 * v1 - s.i1; s.i2 = 2 * v2 - s.i2                                           # LOW CUT, high-pass output y
        for j in range(4): d = (y - s.z[j]) * s.Gh; y = d + s.z[j]; s.z[j] = y + d           # HIGH CUT
        t = -1.0                                                                             # comparator: where in this sample?
        if s.st == 0 and y >= VTU: t = (VTU - s.vp) / (y - s.vp); s.st = 1
        elif s.st == 1 and y <= VTD: t = (VTD - s.vp) / (y - s.vp); s.st = 0
        if t >= 0: t = min(max(t, 0.0), 1.0); high = min(s.left, t) + 1 - t; s.left = s.T - (1 - t)
        else: high = min(s.left, 1.0); s.left = max(s.left - 1, 0.0)
        s.vp = y; c = 15 * high
        for j in range(2): d = (c - s.q[j]) * s.Ga; c = d + s.q[j]; s.q[j] = c + d           # averager
        d = vb - s.vc; i = 0.0
        if d > 0: f = d * 32; n = int(f); i = s.tab[n] + (f - n) * (s.tab[n + 1] - s.tab[n])
        s.vc += i * s.kc - s.vc * s.kr; e2 = min(2 * s.vc, RAIL)
        s.on = int(e2 >= s.dn) if s.on else int(e2 > s.up)
        return y, min(c, RAIL), 0.5 * e2, s.on

def recipe(x44, level, lo, hi, thr=0.1, **k):
    vb = amp(resample(x44 * VREF, 2, 1), level, 2 * FS, adaa=True); vb = 0.5 * (vb[0::2] + vb[1::2])
    e = Esp(lo, hi, thr, **k); return vb, np.array([e.step(v) for v in vb.tolist()])

# ---------------------------------------------------------------- 6. test signals
def tone(f0, amps, fs, ph=None):
    p = 2 * np.pi * np.cumsum(f0) / fs; y = np.zeros(len(f0))
    for k, a in enumerate(amps, 1):
        if a: y += a * (k * f0 < 18000) * np.sin(k * p + (0 if ph is None else ph[k - 1]))
    return y

def signals(fs=FR):
    T = lambda d: np.arange(int(fs * d)) / fs; S = {}
    t = T(2.0); f = 60 * (1500 / 60) ** (t / 2.0); S['sweep'] = (tone(f, [1.], fs), f)
    t = T(1.0); f = 220 * 2 ** (50 / 1200 * np.sin(2 * np.pi * 5.5 * t)); S['saw'] = (tone(f, [1 / k for k in range(1, 82)], fs), f)
    f = 150 * 2 ** (20 / 1200 * np.sin(2 * np.pi * 5 * t)); k = np.arange(1, 41); q = 150. * k
    a = (1 / k) * (1 + 4 * np.exp(-((q - 700) / 150) ** 2) + 2.5 * np.exp(-((q - 1200) / 150) ** 2)); a[1] = 3 * a[0]
    S['voice'] = (tone(f, a, fs, np.random.default_rng(3).uniform(0, 6.28, 40)) * np.minimum(t / .05, 1) * np.minimum((1 - t) / .1, 1), f)
    t = T(1.5); y = np.zeros(len(t))
    for n in range(1, 80):
        fn = n * 110 * math.sqrt((1 + 1e-4 * n * n) / 1.0001); y += math.sin(math.pi * n / 7) / n * np.exp(-6.9 * t * (1 + .12 * n) / 3) * np.cos(2 * np.pi * fn * t)
    S['pluck'] = (y * np.minimum(t / .001, 1), np.full(len(t), 110.))
    t = T(0.6); f = 55 + 125 * np.exp(-t / .03); m = int(round(fs / FS)); nz = resample(np.random.default_rng(2).standard_normal(len(t) // m + 1), m, 1)[:len(t)]
    S['drum'] = (np.sin(2 * np.pi * np.cumsum(f) / fs) * np.exp(-t / .12) + .35 * nz * np.exp(-t / .008), f)
    return {k: (y / abs(y).max(), f) for k, (y, f) in S.items()}

cents = lambda a, b: 1200 * np.log2(np.maximum(a, 1e-3) / b)

def judge(cv, f0, fs):
    """error in cents after removing the ripple, ripple pp, time to a first right reading, end of tracking"""
    hz = cv / VPH; n = int(round(fs / np.median(f0))); sm = np.convolve(hz, np.ones(n) / n, 'same'); c = cents(sm, f0); raw = cents(hz, f0)
    good = np.abs(c) < 50; k = int(.02 * fs)                                  # a reading counts when it stays right for 20 ms
    e = np.flatnonzero(np.diff(np.concatenate([[0], good, [0]]))); g = [a for a, b in zip(e[::2], e[1::2]) if b - a >= k]
    return sm, c, raw, good, g

def lag_ms(sm, f0, fs):
    a, b = np.log2(np.maximum(sm, 1)), np.log2(f0); s = slice(int(.25 * len(a)), int(.8 * len(a))); a = a[s] - a[s].mean(); b = b[s] - b[s].mean()
    return max(range(0, int(.03 * fs), 4), key=lambda k: np.dot(a[k:], b[:len(b) - k]) / math.sqrt(np.dot(a[k:], a[k:]) * np.dot(b[:len(b) - k], b[:len(b) - k]))) / fs * 1e3

# ---------------------------------------------------------------- print everything
def main():
    t0 = time.time(); P = print
    f = np.logspace(.5, 4.6, 6000); edge = lambda H, lowside: f[np.flatnonzero(H > H.max() / 2 ** .5)[0 if lowside else -1]]
    P("== 1. SIGNAL LEVEL (jack to amplifier output)"); P(" knob  gain  dB   -3 dB low  high Hz   sine at the jack that clips (Vpk, dBFS)   lights the LED   just moves the comparator (100 Hz-1 kHz band)")
    for x in (.05, .1, .25, .4, .5, .6, .75, .9, .95, 1):
        H = abs(amp_H(f, x)); m = H.max(); P(" %.2f %7.2f %5.1f   %5.1f %7.0f     %.4f %6.1f      %6.1f     %6.1f dBFS" % (x, m, db(m), edge(H, 1), edge(H, 0), RAIL / m, db(RAIL / m / VREF), db(6.9 / m / VREF), db(.0672 / KD / m / VREF)))
    P(" outputs: AMP OUT x %.4f (source %.0f ohm), max %.2f Vpk;  FILTER OUT x %.4f of IC5, max %.2f Vpk (%.0f ohm)" % (2.7 / 24.7, 22e3 * 2.7 / 24.7, RAIL * 2.7 / 24.7, 2.7 / 12.7, RAIL * KD * 2.7 / 12.7, 1e4 * 2.7 / 12.7))
    for x in (.1, .25, .5, .75, 1.):
        for fs, ad in ((2 * FS, True), (FR, False)):
            imp = np.zeros(int(fs * .4)); imp[0] = 1e-6; Y = np.fft.rfft(amp(imp, x, fs, adaa=ad)) / 1e-6
            P("  amp() at %.1f kHz%s, knob %.2f: error to the exact curve " % (fs / 1e3, ", ADAA, C17 matched" if ad else "", x) + " ".join("%g Hz %+.2f dB" % (q, db(Y[int(round(q * .4))]) - db(amp_H(q, x))) for q in (30, 1000, 5000, 7500, 10000, 12500, 15000)))
    tt = np.arange(int(FR * .05)) / FR; sh = (np.sin(2 * np.pi * 200 * tt) + .5 * np.sin(4 * np.pi * 200 * tt + 1)) * np.minimum(tt / 1e-4, 1); half = len(tt) // 2
    for x, A in ((.5, 1.5), (1., .5)):
        a, b = amp(A * sh, x, FR), amp_nodal(A * sh, x, FR); P("  overload, knob %.1f, %.1f Vpk, uneven wave: share of time positive: input %.3f, amp() %.3f, nodal %.3f; rms difference %.2f V of 13.5" % (x, A, (sh[half:] > 0).mean(), (a[half:] > 0).mean(), (b[half:] > 0).mean(), np.sqrt(np.mean((a[half:] - b[half:]) ** 2))))
    def alias(y, fs, f0):
        y = y[len(y) // 4:]; Y = abs(np.fft.rfft(y * np.blackman(len(y)))); q = np.fft.rfftfreq(len(y), 1 / fs); har = np.min(abs(q[:, None] - f0 * np.arange(40)), axis=1) < 40; return db(Y[(q > 50) & (q < 15000) & ~har].max() / Y.max())
    for fs, ad in ((FS, 0), (2 * FS, 0), (2 * FS, 1)):
        t = np.arange(int(fs * .3)) / fs; P("  1234.5 Hz sine 15 dB over the clip, %.1f kHz%s: worst alias under 15 kHz %.0f dB" % (fs / 1e3, " + ADAA" if ad else "", alias(amp(5.6 * np.sin(2 * np.pi * 1234.5 * t), .5, fs, adaa=bool(ad)), fs, 1234.5)))
    t = np.arange(int(FR * .2)) / FR; s = tone(np.full(len(t), 220.), [1 / k for k in range(1, 82)], FR); s /= abs(s).max(); Y = [abs(np.fft.rfft(amp(VREF * s, .75, FR, slew=q)[len(t) // 2:])) for q in (0., 1e6)]; q = np.fft.rfftfreq(len(t) - len(t) // 2, 1 / FR)
    for a, b in ((2000, 5000), (5000, 10000), (10000, 18000)): m = (q > a) & (q < b); P("  slew limit 1 V/us, full-scale saw at knob 0.75, %d-%d Hz: %+.2f dB" % (a, b, 10 * np.log10(np.sum(Y[1][m] ** 2) / np.sum(Y[0][m] ** 2))))

    P("== 2. LOW CUT, HIGH CUT, averager"); P(" knob  R     LOW CUT: RC  -3 dB  passband dB    HIGH CUT: RC  -3 dB    averager: RC Hz  lag ms   octave fall ms   first reading within 50 cents ms")
    for x in (0, .1, .25, .5, .75, .9, 1):
        R = 2000 + cut_pot(x); L, H = abs(lowcut_H(f, x)), abs(highcut_H(f, x)); tau = 56e-9 * (10150 + cut_pot(x))
        root = lambda y: min(np.arange(0, 12, .001), key=lambda q: abs((1 + q) * math.exp(-q) - y))
        P(" %.2f %6.0f    %6.0f %6.0f   %5.2f        %6.0f %6.0f         %6.1f %6.2f     %5.1f        %5.1f" % (x, R, 1 / (2 * np.pi * 33e-9 * R), edge(L, 1), db(L.max() / KD), 1 / (2 * np.pi * 15e-9 * R), edge(H, 0), 1 / (2 * np.pi * tau), 2e3 * tau, 1e3 * tau * root(.5), 1e3 * tau * root(1 - 2 ** (-50 / 1200))))

    P("== 3. one-shot"); 
    for v in (0, 5e4, 7.5e4, 1e5):
        T, vth, vinf, tau = oneshot(v); P("  VR2 %6.0f: T %.1f us, threshold %.2f V, tau %.1f us, IC3 %.3f mV/Hz, jack at most %.3f, all-high above %.0f Hz" % (v, T * 1e6, vth, tau * 1e6, 30e3 * T, 30e3 * T * 11 / 11.47, .5 / T))
    for v, bf, c in ((5e4, 200, -12.27), (7.5e4, 200, -12.27), (7.5e4, 100, -12.27), (7.5e4, 400, -5.)):
        a, b = oneshot_transistor(v, bf=bf, c2_start=c); P("  transistor level, VR2 %.0f, hFE %d, C2 from %.1f V: T %.1f us, TR2 holds C2 down for %.1f us" % (v, bf, c, a * 1e6, b * 1e6))
    P("  comparator thresholds %+.1f / %+.1f mV; keyboard top C %.3f V, VCO at 8': %.3f mV/Hz" % (1e3 * VTU, 1e3 * VTD, KBD_TOP, 1e3 * K8))
    for n1, r1, n2, r2 in (("8'", 2e5, "8'", 4e5), ("4'", 1e5, "2'", 1e5), ("32'", 8e5, "16'", 8e5)):
        RL = r1 * r2 / (r1 + r2); g = [cv_adjust(x, RL)[0] * VPH / K8 for x in np.linspace(0, 1, 1001)]; i = next((i for i, q in enumerate(g) if q >= 1), None)
        P("  CV ADJUST into VCO1 %s + VCO2 %s (%.0fk): %+.0f to %+.0f cents from 8' unison, unison at travel %s, load at that point %+.0f cents" % (n1, n2, RL / 1e3, 1200 * np.log2(g[0]), 1200 * np.log2(g[-1]), "%.3f" % (i / 1000) if i else "none", 1200 * np.log2(cv_adjust(i / 1000 if i else 1, RL)[0] / cv_adjust(i / 1000 if i else 1)[0])))
    P("  steady ripple of the CV, cents peak to peak (even wave), and mean error"); P("   Hz    " + "".join("LOW CUT %-8g" % x for x in (0, .25, .5, .75, 1)))
    for q in (55, 110, 220, 440, 880, 1400, 1800):
        row = []
        for x in (0, .25, .5, .75, 1):
            n = int(FR * .25); c = averager(pulses(np.arange(0, .25, .5 / q), n, FR), x, FR)[n // 2:]; w = c[-int(round(4 * FR / q)):]
            row.append("%5.0f (%+.0f)" % (cents(w.max(), max(w.min(), 1e-3)) if w.min() > 1e-3 else 9999, cents(w.mean() / VPH, q)))
        P("  %5d  " % q + "".join("%-16s" % r for r in row))

    P("== 4. envelope follower and trigger"); 
    for A in (1, 2, 4, 7, 10, 13.5):
        r = []
        for q in (100., 440.):
            t = np.arange(int(FR * .15)) / FR; e = follower(A * np.sin(2 * np.pi * q * t), FR); s = e[-int(FR / q):]; r.append("%g Hz: C1 %.2f V peak, ripple %.0f %%, 90 %% after %.1f ms" % (q, s.max(), 100 * (1 - s.min() / s.max()), 1e3 * np.argmax(e > .9 * s.max()) / FR))
        P("  sine %.1f Vpk at the amplifier   " % A + "   ".join(r))
    P("  release: %.1f ms per time constant, ENV OUT = C1 volts, at most %.2f V; LED starts at ENV OUT %.2f V, full at %.2f V" % (22, RAIL / 2, .5 * (.6 + 1e5 * 15.6 / 1.5e5), .5 * (.6 + 1e5 * (15.6 / 1.5e5 + 13 / 2700 / 200))))
    t = np.arange(int(FR * .1)) / FR; s = np.sin(2 * np.pi * 300 * t); H5 = abs(amp_H(300, .5))
    for x in (0, .1, .25, .5, .75, .9, 1):
        u, d = thresholds(x); a, b = .3, 40.
        for _ in range(10):
            m = (a * b) ** .5
            if 2 * follower(m * s, FR).max() > u: b = m
            else: a = m
        P("  THRESHOLD %.2f: on %.2f V, off %.2f V (IC1a) = ENV %.2f / %.2f; a 300 Hz sine of %.2f Vpk at the amplifier, %.1f dBFS at SIGNAL LEVEL 0.5%s" % (x, u, d, u / 2, d / 2, m, db(m / H5 / VREF), "  -> never fires (IC1a stops at 13.5 V)" if u > RAIL else ""))

    P("== 5. five sounds, peak -12 dBFS, SIGNAL LEVEL 0.5: reference, then recipe minus reference")
    S = signals(); keep = {}
    for name, (x, f0) in S.items():
        vb = amp(x * .25 * VREF, .5, FR); c1 = follower(vb, FR); ev = gate(c1, .1, FR); on = np.flatnonzero(abs(x) > .01)[0] / FR
        P(" %s: amplifier %.1f Vpk; trigger %s" % (name, abs(vb).max(), " ".join("%s %.1f ms" % ("on" if s else "off", 1e3 * (t - on)) for t, s in ev[:4])))
        for lo, hi in dict(sweep=((0, 1), (.3, .6)), saw=((0, 1), (.3, .6), (.6, 1)), voice=((0, 1), (0, .5), (0, .25), (0, 0)), pluck=((0, 1), (0, .3), (.2, .2)), drum=((0, 1), (0, .3)))[name]:
            v = bandpass(vb, lo, hi); ed = edges(v, FR); cv = averager(pulses(ed, len(v), FR), lo, FR); sm, c, raw, good, g = judge(cv, f0, FR); w = int(FR / np.median(f0)); live = cv > .2
            mid = slice(int(.25 * len(c)), int(.8 * len(c))) if name in ('sweep', 'saw', 'voice') else slice(int(.03 * FR), max(int(ed[-1] * FR) if len(ed) else 0, int(.03 * FR) + w * 2))
            rr = raw[mid]; rip = np.median([np.ptp(rr[i:i + w]) for i in range(0, max(len(rr) - w, 1), w)]); hold = g[0] / FR - on if len(g) else float('nan')
            text = "  LOW %.2f HIGH %.2f: median error %+6.0f cents, within 50 cents for %3.0f %% of the time, ripple %4.0f cents pp, settled after %5.1f ms, last edge after %.2f s" % (lo, hi, np.median(c[mid]), 100 * good[mid].mean(), min(rip, 9999), 1e3 * hold, ed[-1] - on if len(ed) else 0)
            if len(ed) == 0: text = "  LOW %.2f HIGH %.2f: the comparator never moves (%.0f mV peak at IC5 where it needs %.0f), CV stays at 0 V" % (lo, hi, 1e3 * np.percentile(v[mid], 99.8), 1e3 * VTU)
            if name == 'saw': text += ", lag %.1f ms" % lag_ms(sm, f0, FR)
            P(text); keep[(name, lo, hi)] = cv
        lo, hi = dict(voice=(0, .25), pluck=(0, .3)).get(name, (0, 1)); cv = keep[(name, lo, hi)]
        x44 = resample(x, 1, 4); r44, o = recipe(x44 * .25, .5, lo, hi); n = min(len(o), len(cv) // 4); a, b = cv[2::4][:n], o[:n, 1]; ok = a > .3
        d = cents(b[ok], a[ok]); en = np.minimum(c1[2::4][:n], RAIL / 2); de = db((o[:n, 2] + .02) / (en + .02)); tr = np.flatnonzero(np.diff(o[:, 3], prepend=0)) / FS
        P("    recipe: CV %+.2f cents median, %.1f cents at the 95th percentile; envelope %.2f dB rms, %.2f worst; trigger %s ms" % (np.median(d), np.percentile(abs(d), 95), np.sqrt(np.mean(de ** 2)), abs(de).max(), " ".join("%+.2f" % (1e3 * (q - t)) for q, (t, _) in zip(tr, ev[:4]))))
    P("  how strong may a second harmonic be at the comparator before it counts double? (ratio h2/h1, all phases)")
    p = np.arange(0, 1, 1 / 2000) * 2 * np.pi; first = {}
    for r in np.arange(.3, 1.6, .05):
        n = [np.count_nonzero(np.diff(np.append(w, w[0]))) for w in (np.sign(np.sin(p + .0007) + r * np.sin(2 * p + ph)) for ph in np.linspace(0, 2 * np.pi, 49))]
        for k, q in (("first phase", max(n) > 2), ("every phase", min(n) > 2)):
            if q and k not in first: first[k] = r
    P("   " + ", ".join("%s %.2f" % kv for kv in first.items()))

    P("== 6. MS-10 external input (IC5a): R47 4.7k, VR8 1M, R50 1M, C11 10u, R56 4.7k into R59 47 ohm")
    for x in (.1, .25, .5, .75, .9, 1):
        RU = max(x * 1e6, 1.); g = 1 / (1 / RU + 1e-6) / (4700 + (1 - x) * 1e6); k = 47 / 4747.; P("  LEVEL %.2f: gain %.2f (%.1f dB), a full-scale sine puts %.2f mV at the filter input (KORG35 pin 3), clips at %.2f Vpk" % (x, g, db(g), 1e3 * min(g * VREF, RAIL) * k, RAIL / g))
    P("  ceiling %.0f mV; the VCO's pulse arrives at the same node with %.2f mV" % (1e3 * RAIL * 47 / 4747, 1e3 * RAIL * 47 / (330e3 + 12e3 + 47)))

    P("== 7. present Aphex, Track mode: esp_pitch_smoothed moves once per block of 128, by 0.001 + 0.01 * slew")
    for s in (0, .1, .2, 1): 
        k = .001 + .01 * s; P("  slew %.1f: time constant %.2f s; after an octave leap within 50 cents in %.1f s (per sample it would be %.0f ms)" % (s, 128 / FS / -math.log(1 - k), 128 / FS * math.log(50 / 1200) / math.log(1 - k), 1e3 / FS * math.log(50 / 1200) / math.log(1 - k)))
    P("== 8. spread and temperature")
    rng = np.random.default_rng(0); n = 4000; rc = (1 + rng.uniform(-.1, .1, n)); pot = 1 + rng.uniform(-.2, .2, n); r5 = 1 + rng.uniform(-.05, .05, n)
    for name, r0 in (("bottom", 1e5), ("middle", 1e5 * wA(.5)), ("top", 0.)): s = 1200 * np.log2((2000 + r0) / (2000 * r5 + r0 * pot) / rc); P("  LOW / HIGH CUT corner at the %s of the knob: +- %.0f cents (2 sigma)" % (name, 2 * s.std()))
    T0 = oneshot(VR2)[0]; T1 = oneshot(VR2, C2=12e-9 * (1 - 120e-6 * 10), R18=2.2e5 * (1 - 250e-6 * 10), R23=2.2e4 * (1 - 250e-6 * 10), Rpu=14.7e3 * (1 - 250e-6 * 10), R24=1e5 * (1 - 250e-6 * 10), R25=1e5 * (1 - 250e-6 * 10))[0]
    P("  pulse width for +10 C (styrol -120, carbon film -250 ppm/C): %+.1f cents" % (1200 * np.log2(T1 / T0)))
    P("== 9. acceptance: the recipe itself (amp() at 88.2 kHz with ADAA, class Esp at 44.1 kHz)")
    def sine(q, dbfs, dur=.3): t = np.arange(int(FS * dur)) / FS; return 10 ** (dbfs / 20) * np.sin(2 * np.pi * q * t)
    amp1 = lambda y, q: 2 * abs(np.mean(y[len(y) // 2:] * np.exp(-2j * np.pi * q * np.arange(len(y) // 2, len(y)) / FS)))
    for q, l, x in ((1000, -40, .5), (50, -40, .5), (5000, -40, .5), (1000, -40, .25), (1000, -90, 1.)):
        vb, _ = recipe(sine(q, l, .4), x, 0, 1); P("  amplifier: %d Hz at %d dBFS, SIGNAL LEVEL %.2f: %.4f Vpk (exact %.4f)" % (q, l, x, amp1(vb, q), VREF * 10 ** (l / 20) * abs(amp_H(q, x))))
    for q, lo, hi in ((47.3, 0, 1), (300, 0, 1), (568.4, 0, .5), (1000, 1, 1), (3000, 0, 1)):
        vb, o = recipe(sine(q, -30, .6), .5, lo, hi); P("  band-pass: %g Hz, LOW %.1f HIGH %.1f: %.2f dB from amplifier to IC5 (exact %.2f)" % (q, lo, hi, db(amp1(o[:, 0], q) / amp1(vb, q)), db(abs(lowcut_H(q, lo) * highcut_H(q, hi)))))
    for q, lo in ((110, 0), (220, 0), (440, 0), (440, .5), (1400, 0), (1800, 0)):
        _, o = recipe(sine(q, -12), .5, lo, 1); c = o[-int(round(10 * FS / q)):, 1]; P("  CV: %d Hz sine, LOW %.1f: IC3 %.4f V mean, ripple %.1f cents pp" % (q, lo, c.mean(), cents(c.max(), c.min())))
    x = sine(220, -12, .5); x[int(.25 * FS):] = sine(440, -12, .5)[int(.25 * FS):]; x[int(.4 * FS):] = 0; _, o = recipe(x, .5, 0, 1); c = np.convolve(o[:, 1], np.ones(100) / 100, 'same') / VPH
    P("  220 to 440 Hz, LOW 0: half way (330 Hz) after %.1f ms, 418 Hz after %.1f ms; sound off: 220 Hz after %.1f ms, 22 Hz after %.1f ms" % tuple(1e3 * v for v in (np.argmax(c[11025:] > 330) / FS, np.argmax(c[11025:] > 418) / FS, np.argmax(c[17640:] < 220) / FS, np.argmax(c[17640:] < 22) / FS)))
    for l in (-46.5, -45.): _, o = recipe(sine(300, l), .5, 0, 1); P("  300 Hz at %.1f dBFS: CV %.3f V" % (l, o[-2000:, 1].mean()))
    x = sine(100, -12, .4); x[int(.3 * FS):] = 0; _, o = recipe(x, .5, 0, 1, .1); e = o[:, 2]; w = e[int(.28 * FS):int(.3 * FS)]; a = np.argmax(e[int(.3 * FS):] < .8 * w.max()) + int(.3 * FS); b = np.argmax(e[a:] < e[a] / math.e)
    P("  ENV OUT: 100 Hz at -12 dBFS: %.2f V peak, %.2f V trough; release time constant %.1f ms" % (w.max(), w.min(), 1e3 * b / FS))
    P("done in %.0f s" % (time.time() - t0))

if __name__ == "__main__": main()
