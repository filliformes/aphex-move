"""audio_sim.py - reference simulation of the audio path of the Korg MS-20 and MS-10, filters and saw cores excepted.

Waveshapers, ring modulator, mixer, noise, single-transistor VCA, output stage. Prints the reference numbers quoted in
docs/circuits/audio.md, then runs the recipe written for the C code against the reference. Filliformes, MIT.

    python -I tools/circuits/audio_sim.py          about 40 s, numpy only
    python -I tools/circuits/audio_sim.py later    the VCA and output of the later MS-20, board KLM-307 (audio.md 5.11)
    python -I tools/circuits/audio_sim.py rank     the early VCA with each of its two possible base resistors (audio.md 4.6)

Component values: MS-20 service manual pages 4, 5, 6, 8; MS-10 service manual pages 5, 6, 8; NEC data sheet of the 2SC945
(D17117JJ2V0DS). Everything is in volts, ohms, farads, seconds. The class names say "ref" for the circuit, "rec" for the recipe.
"""
import math, sys, time
import numpy as np

T0 = time.time()
VT = 0.02585
DI, DN = 2.52e-9, 1.752 * VT                  # 1S1555, taken as a 1N4148 [assumption shared by all sections]
RAIL, SLEW, GBW = 13.5, 1e6, 3e6              # 4558
A, A2 = 2.913, 2.936                          # half the saw at nodes 10 and 11 (5.83 and 5.87 Vpp), from pitch_sim.py section E
TOP2 = 2.954                                  # top of VCO 2's saw above 0 V, same source
FS = 88200.0

def P(*a): print(*a, flush=True)
def H(s): P("\n== " + s + "  [%.0f s]" % (time.time() - T0))
def par(*r): return 1.0 / sum(1.0 / x for x in r)
def dB(x): return 20 * np.log10(np.maximum(np.abs(x), 1e-30))
def pot_a(x): return np.where(np.asarray(x) < .6, np.asarray(x) / 3, .2 + 2 * (np.asarray(x) - .6))

# ------------------------------------------------------------------------------------------------ static circuits
def level(w, Rs, R=100e3, Rin=100e3):
    """gain from a source of impedance Rs, through a pot of value R at wiper w, to node 13 (sign: the mixer inverts)"""
    lo = par(max(w * R, 1e-3), Rin); return lo / (Rs + (1 - w) * R + lo)

def rect(x, Rr=100e3):
    """triangle rectifier: |saw| loses one diode drop. Solves y + n*VT*ln(1 + y/(Rr*Is)) = |x|"""
    x = np.abs(np.asarray(x, float)); y = np.maximum(x - .4, x * 1e-3); e = Rr * DI
    for _ in range(40):
        f = y + DN * np.log1p(y / e) - x; y = np.maximum(y - f / (1 + DN / (y + e)), 0)
    return y

def tri_out(v10):                              # node after R6 (10k), R7 (100k to +15), unloaded
    return (-rect(v10) * 100e3 + 15 * 10e3) / 110e3

def ring_levels():
    G = 1 / 47e3 + 1 / 100e3 + 1 / 4.7e3
    return (15 / 47e3 - 15 / 100e3) / G, (-15 / 100e3) / G, 1 / G

class Machine:
    """the single-transistor VCA and its amplifier. One base resistor is fitted, by the grade of Q19: R126 680k (high=False) or R124 1M;
    MS-10 470k or 680k"""
    def __init__(s, ms10=False, BF=350., BR=4.5, Is=7e-14, T=1.0, gbw=GBW, high=False, tol=None):
        t = tol if tol is not None else np.ones(8)
        Ra, Rb, s.Rf, s.Rb = (3300., 220., 150e3, 680e3 if high else 470e3) if ms10 else (8200., 220., 180e3, 1e6 if high else 680e3)
        Ra *= t[0]; Rb *= t[1]; s.Rf *= t[2]
        s.k, s.Rs = Rb / (Ra + Rb), par(Ra, Rb)
        s.Rbt, s.kb = s.Rb * t[3] + par(100e3, 1e6), 1 / 1.1            # R125 and R122 seen from the envelope
        s.Re, s.Ce, s.Cf = 100e3, 10e-6 * t[4], 100e-12 * t[5]
        s.BF, s.BR, s.Is, s.vt, s.gbw, s.ms10 = BF, BR, Is, VT * T, gbw * t[6], ms10

def bjt(m, v18, veg, ve=0.0):
    """full Ebers-Moll solve (transport form, forward and reverse gain). Returns emitter current, collector current, base current"""
    v18, veg, ve = np.broadcast_arrays(np.asarray(v18, float), np.asarray(veg, float), np.asarray(ve, float)); vt = m.vt
    vs, vbt = m.k * v18, m.kb * veg; vc = .8 * vs + .2 * ve
    vb = np.minimum(vbt, ve + vt * np.log1p(np.maximum(vbt, 0) / m.Rbt * m.BR / m.Is))
    for _ in range(300):
        ef, er = np.exp(np.minimum((vb - ve) / vt, 60)), np.exp(np.minimum((vb - vc) / vt, 60))
        IF, IR, gf, gr = m.Is * (ef - 1), m.Is * (er - 1), m.Is * ef / vt, m.Is * er / vt
        ic, ib = IF - IR * (1 + 1 / m.BR), IF / m.BF + IR / m.BR
        f1, f2 = (vbt - vb) / m.Rbt - ib, (vs - vc) / m.Rs - ic
        a, b = -1 / m.Rbt - gf / m.BF - gr / m.BR, gr / m.BR
        c, d = -(gf - gr * (1 + 1 / m.BR)), -1 / m.Rs - gr * (1 + 1 / m.BR); D = a * d - b * c
        d1, d2 = -(d * f1 - b * f2) / D, -(a * f2 - c * f1) / D
        vb = vb + np.clip(d1, -.05, .05); vc = vc + np.clip(d2, -.05, .05)
        if np.max(np.abs(d1)) + np.max(np.abs(d2)) < 1e-13: break
    ef, er = np.exp((vb - ve) / vt), np.exp((vb - vc) / vt); IF, IR = m.Is * (ef - 1), m.Is * (er - 1)
    ic, ib = IF - IR * (1 + 1 / m.BR), IF / m.BF + IR / m.BR
    return ic + ib, ic, ib

def ve_rest(m, veg):
    lo, hi = np.full(np.shape(veg), -.02), np.full(np.shape(veg), .1)
    for _ in range(45):
        mid = (lo + hi) / 2; up = bjt(m, 0., veg, mid)[0] > mid / m.Re; lo, hi = np.where(up, mid, lo), np.where(up, hi, mid)
    return (lo + hi) / 2

def gain(m, veg):
    veg = np.asarray(veg, float); ve = ve_rest(m, veg); d = 1e-3
    return m.Rf * (bjt(m, d, veg, ve)[0] - bjt(m, -d, veg, ve)[0]) / (2 * d)

def pole(m, G):
    """output pole: C34 and R118 plus the finite gain-bandwidth of the 4558, whose noise gain is 1 + R118/(source)"""
    return 1 / (2 * math.pi * (m.Rf * m.Cf + (1 + G / m.k) / (2 * math.pi * m.gbw)))

def steady(m, amp, veg, N=256):
    """sine of peak amp volts at node 18, C35 settled: harmonics of the output"""
    x = amp * np.sin(2 * np.pi * np.arange(N) / N); ve = float(ve_rest(m, np.array(veg)))
    for _ in range(60):
        i0 = bjt(m, x, veg, ve)[0].mean(); r = i0 - ve / m.Re
        g = (bjt(m, x, veg, ve + 1e-6)[0].mean() - i0) / 1e-6 - 1 / m.Re; ve -= r / g
        if abs(r / g) < 1e-12: break
    y = -(bjt(m, x, veg, ve)[0] - ve / m.Re) * m.Rf; Y = np.abs(np.fft.rfft(y)) / N * 2
    return y, Y, ve

# ------------------------------------------------------------------------------------------------ references in time
def comp_ref(f, vth, h=2e-8, tres=1e-9, cycles=3):
    """4558 used as a comparator on the falling saw: an integrator driven by a tanh, clamped at the rails"""
    N = int(round(1 / (f * h))); h = 1 / (f * N); ph = np.arange(N) / N; r = tres * f
    s = np.where(ph < r, -A + 2 * A * ph / r, A - 2 * A * (ph - r) / (1 - r)); q = (SLEW * np.tanh(2 * math.pi * GBW * (vth - s) / SLEW) * h).tolist()
    v, out = -RAIL, [0.] * N
    for _ in range(cycles):
        for i in range(N):
            v += q[i]; v = RAIL if v > RAIL else (-RAIL if v < -RAIL else v); out[i] = v
    return np.array(out)

def harm(y, n): return np.abs(np.fft.rfft(y)[1:n + 1]) / len(y) * 2

def vca_ref(m, v18, veg, T, h=5e-7, rec=8):
    """transistor (scalar Newton), C35, C34, op-amp with finite bandwidth and rails; implicit Euler"""
    vt, Is, BF, BR, ex = m.vt, m.Is, m.BF, m.BR, math.exp; v35 = Vo = vf = vb = vc = V6 = 0.; n = int(T / h); out = np.zeros(n // rec); wu = 2 * math.pi * m.gbw
    for i in range(n):
        t = (i + 1) * h; vs = m.k * v18(t); vbt = m.kb * veg(t); ve = v35 + V6
        for _ in range(30):
            ef, er = ex(min((vb - ve) / vt, 50)), ex(min((vb - vc) / vt, 50)); IF, IR, gf, gr = Is * (ef - 1), Is * (er - 1), Is * ef / vt, Is * er / vt
            ic, ib = IF - IR * (1 + 1 / BR), IF / BF + IR / BR; f1, f2 = (vbt - vb) / m.Rbt - ib, (vs - vc) / m.Rs - ic
            a, b, c, d = -1 / m.Rbt - gf / BF - gr / BR, gr / BR, -(gf - gr * (1 + 1 / BR)), -1 / m.Rs - gr * (1 + 1 / BR); D = a * d - b * c
            d1, d2 = -(d * f1 - b * f2) / D, -(a * f2 - c * f1) / D; vb += max(-.05, min(.05, d1)); vc += max(-.05, min(.05, d2))
            if abs(d1) + abs(d2) < 1e-9: break
        i35 = ic + ib - ve / m.Re; v35 += h * i35 / m.Ce; vf = (vf + h * i35 / m.Cf) / (1 + h / (m.Rf * m.Cf))
        Vo = max(-RAIL, min(RAIL, (Vo - h * wu * vf) / (1 + h * wu))); V6 = .5 * V6 + .5 * (vf + Vo)
        if i % rec == 0: out[i // rec] = Vo
    return np.arange(len(out)) * rec * h + h, out

# ------------------------------------------------------------------------------------------------ the recipe for the C code
class CompRec:
    """one 4558 comparator at 88.2 kHz: 8 sub-steps, only while the output moves. Output = triangular average, one sample late"""
    def __init__(s): s.v, s.a, s.act = RAIL, RAIL / 2, 0
    def tick(s, ph, dph, vth, M=8, logic=None, a=A):
        e0, e1 = vth - a * (1 - 2 * ph), vth - a * (1 - 2 * (ph + dph))
        if ph + dph < 1 and ((s.v == RAIL and e0 >= 0 and e1 >= 0) or (s.v == -RAIL and e0 <= 0 and e1 <= 0)):
            if logic is not None: logic[:] = [1. if s.v > 0 else 0.] * M
            y = s.a + .5 * s.v; s.a = .5 * s.v; return y
        s.act += 1; hh = SLEW / (FS * M); d = dph / M; A1 = B1 = 0.; K = 2 * math.pi * GBW / SLEW
        for j in range(M):
            p0 = ph + j * d; p1 = p0 + d; q = lg = 0.
            parts = ((1 - .5 * (1 - p0), (1 - p0) / d), (.5 * (p1 - 1), (p1 - 1) / d)) if p0 < 1 <= p1 else (((p0 + .5 * d) % 1., 1.),)
            for p, w in parts:
                r = K * (vth - a * (1 - 2 * p)); r = (1. if r > 3 else -1. if r < -3 else r * (27 + r * r) / (27 + 9 * r * r)) * hh * w; u = s.v; v = u + r
                if v > RAIL: x = RAIL - u; v = RAIL; q += w * (RAIL - (.5 * x * x / r if r else 0))
                elif v < -RAIL: x = -RAIL - u; v = -RAIL; q += w * (-RAIL - (.5 * x * x / r if r else 0))
                else: q += w * .5 * (u + v)
                s.v = v
                if logic is not None:
                    lo, hi = (u, v) if u < v else (v, u); lg += w * (1. if lo >= 8.1 else 0. if hi <= 8.1 else (hi - 8.1) / (hi - lo))
            wj = (j + .5) / M; A1 += q * wj; B1 += q * (1 - wj)
            if logic is not None: logic[j] = lg
        y = s.a + B1 / M; s.a = A1 / M; return y

class RingRec:
    def __init__(s): s.a = 0.; s.hi, s.lo, _ = ring_levels()
    def tick(s, l1, l2):
        M = len(l1); A1 = B1 = 0.
        for j in range(M):
            x = l1[j] + l2[j] - 2 * l1[j] * l2[j]; w = (j + .5) / M; A1 += x * w; B1 += x * (1 - w)
        y = s.a + B1 / M; s.a = A1 / M; return s.lo + (s.hi - s.lo) * y

TRI_N = 128; TRI_MAX = 3.2; TRI = rect(np.arange(TRI_N + 1) * TRI_MAX / TRI_N)
def tri_rec(ph, dph, a=A):
    def y(p): u = abs(a * (1 - 2 * p)) * TRI_N / TRI_MAX; k = min(int(u), TRI_N - 1); return TRI[k] + (u - k) * (TRI[k + 1] - TRI[k])
    e = ph + dph
    if e < 1: z = y(ph + .5 * dph)
    else: f = (1 - ph) / dph; z = f * y(.5 * (ph + 1)) + (1 - f) * y(.5 * (e - 1))
    return (-z * 100e3 + 150e3) / 110e3

VSTEP = 1 / 32.; VMAX = 6.0
def vca_table(m, span=.75):
    """what the C code does once, when the instance is made: five points of the curve by a one-dimensional Newton, then a
    rational curve i = i0 + x*(g + p*x)/(1 + q*x + r*x*x), x = divided node-18 voltage minus C35's voltage"""
    n = int(VMAX / VSTEP) + 2; T = np.zeros((n, 5)); U = np.array([-.95, -.55, 0., .55, .95]) * span * m.k / m.vt; c = m.vt
    for i in range(n):
        vbt = m.kb * i * VSTEP; xs, ys = [], []
        for u in U:
            E = math.exp(u); K = m.Rbt * m.Is * (1 / m.BR + E / m.BF); y = max(min((vbt - c * u) / c, math.log((vbt + .2) / K)), -20.)
            for _ in range(40):                                          # K*e^y + VT*(u + y) = vbt, convex, from the right
                ey = math.exp(y); s = (K * ey + c * (u + y) - vbt) / (K * ey + c); y -= s
                if abs(s) < 1e-12: break
            q = m.Is * math.exp(y); xs.append(c * u + m.Rs * (q * (E - 1 - 1 / m.BR))); ys.append(q * (E * (1 + 1 / m.BF) - 1))
        x0 = xs[2]; sc = abs(U[4] * c); X = np.array([(xs[j]) / sc for j in (0, 1, 2, 3, 4)]); Y = np.array(ys); ys_ = max(np.abs(Y).max(), 1e-30); Y = Y / ys_
        # five unknowns i0,g',P,q,r with i(1+qx+rx2) = i0 + (g+i0 q)x + (p + i0 r)x2 ; solved as c0 + c1 x + c2 x2 - q x i - r x2 i = i
        M_ = np.stack([np.ones(5), X, X * X, -X * Y, -X * X * Y], 1); c0, c1, c2, q1, r1 = np.linalg.solve(M_, Y)
        T[i] = [c0 * ys_, (c1 - c0 * q1) * ys_ / sc, (c2 - c0 * r1) * ys_ / sc ** 2, q1 / sc, r1 / sc ** 2]
    return T

def curve(c, x): return c[0] + x * (c[1] + x * c[2]) / (1 + x * (c[3] + x * c[4]))

def vca_rec(m, tab, v18, veg, n, ctl=2):
    """v18, veg: arrays at 88.2 kHz. Returns IC11b's output. The curve is fitted for, and clamped to, +-1 V at node 18"""
    v35 = s = 0.; out = np.zeros(n); dt = 1 / FS; G = 0.
    for i in range(n):
        if i % ctl == 0:
            u = max(0., min(veg[i] - 1.1 * v35, VMAX)) / VSTEP; k = int(u); c = tab[k] + (u - k) * (tab[k + 1] - tab[k])
            tau = m.Rf * m.Cf + (1 + m.Rf * c[1]) / (2 * math.pi * m.gbw); g = math.tan(min(.5 * dt / tau, 1.4)); G = g / (1 + g)
        x = max(-m.k, min(m.k, m.k * v18[i] - v35)); ii = curve(c, x) - v35 / m.Re; v35 += dt / m.Ce * ii
        w = (max(-RAIL, min(RAIL, -m.Rf * ii)) - s) * G; y = w + s; s = y + w; out[i] = y
    return out

def split(y, unit_hz):
    """energy off the harmonics of unit_hz, below 18 kHz, relative to the harmonics"""
    N = len(y); Y = np.abs(np.fft.rfft(y)) / N * 2; k = np.arange(len(Y)); f = k * FS / N; st = int(round(unit_hz * N / FS)); on = (k % st == 0) & (k > 0) & (f < 18000); off = (k % st != 0) & (f < 18000) & (f > 20)
    return Y[on], 10 * np.log10((Y[off] ** 2).sum() / (Y[on] ** 2).sum() + 1e-30)

# ------------------------------------------------------------------------------------------------ report
def main():
    H("VCO 1 pulse: IC2a, VR9, R10-R12")
    v56 = 15 * par(100e3, 1001e3) / (300e3 + par(100e3, 1001e3)); th = lambda w: v56 * (w * 1e6 + 1e3) / 1001e3
    P("threshold %.4f V (PW 0) to %.3f V (PW 10); the pulse vanishes at travel %.3f for a %.2f V saw (%.3f to %.3f for +-0.15 V)" % (th(0), th(1), (A / v56 * 1001 - 1) / 1000, A, ((A - .15) / v56 * 1001 - 1) / 1000, ((A + .15) / v56 * 1001 - 1) / 1000))
    P("time low after each reset / period: " + ", ".join("PW %.1f: %.1f %%" % (10 * w, max(0, 50 * (1 - th(w) / A))) for w in (0, .2, .4, .6, .7, .75, .8, .83)))
    P("rail to rail at 1 V/us: %.0f us; the slow edge at 55 Hz: %.0f us, at 440 Hz: %.0f us" % ((2 * RAIL / SLEW * 1e6,) + tuple(edge(f) for f in (55, 440))))
    for f in (55, 220, 1000):
        a = comp_ref(f, 0., tres=1e-6, h=5e-8); n = int(18000 / f); N = len(a); id_ = harm(np.where(np.arange(N) < N / 2, -RAIL, RAIL), n); h = harm(a, n); fr = np.arange(1, n + 1) * f
        P("  square %4d Hz, energy against an ideal square: " % f + ", ".join("%d-%d kHz %+.2f dB" % (lo / 1e3, hi / 1e3, 10 * np.log10((h[k] ** 2).sum() / (id_[k] ** 2).sum())) for lo, hi in ((1000, 3000), (3000, 6000), (6000, 10000), (10000, 18000)) for k in [(fr >= lo) & (fr < hi)] if k.any()))

    H("VCO 1 triangle: IC2b, D2, D3, R5, R8, R9, R6, R7")
    y = rect(A); P("peak %.3f V under the pin, diode drop at the peak %.3f V; output %.3f to %.3f V (unloaded), centre %+.3f V" % (y, A - y, tri_out(A), tri_out(0), .5 * (tri_out(A) + tri_out(0))))
    P("rectifier output at |saw| = 0.1 0.2 0.3 0.4 0.6 1.0 V: " + " ".join("%.4f" % float(rect(v)) for v in (.1, .2, .3, .4, .6, 1.)))
    ph = (np.arange(4096) + .5) / 4096; w = tri_out(A * (1 - 2 * ph)); hh = harm(w, 9); it = harm(np.abs(1 - 2 * ph), 9)
    P("mean %+.3f V, time within 5 %% of the flat top: %.1f %% of the cycle; harmonics 1..7: " % (w.mean(), 100 * (rect(A * (1 - 2 * ph)) < .05 * y).mean()) + " ".join("%.1f" % x for x in dB(hh[:7] / hh[0])) + "  (ideal " + " ".join("%.1f" % x for x in np.maximum(dB(it[:7] / it[0]), -99)) + ")")

    H("VCO 2: IC6a, SW-4, R69, R70; ring modulator IC1")
    vt2 = 15 * 22 / 122.; P("threshold with the switch open (narrow pulse, saw) %.3f V, grounded (square, ring) 0 V" % vt2)
    P("narrow pulse width for a saw of " + ", ".join("%.2f V: %.1f %%" % (a, max(0, 50 * (1 - vt2 / a))) for a in (2.75, 2.85, 2.954, 3.05)))
    for f in (110, 440, 1000, 1500, 2000, 4000): r = comp_ref(f, A * (1 - 2 * .042), h=5e-8); P("  4.2 %% pulse at %4d Hz: swing %.1f V of 27" % (f, np.ptp(r)))
    hi, lo, z = ring_levels(); P("ring output %+.4f / %+.4f V, source %.0f ohm, swing %.3f Vpp, DC %+.3f V; gate threshold seen at the op-amp 7.5 + 0.6 V: %.1f us late rising, %.1f us falling" % (hi, lo, z, hi - lo, .5 * (hi + lo), 21.6, 5.4))

    H("Mixer: volts at node 13 (inverted), knob at 10, then 7 and 5")
    src = {"VCO1 saw": (A, 100e3), "VCO1 pulse": (RAIL * 6.8 / 106.8, par(100e3, 6.8e3)), "VCO1 triangle": ((tri_out(0) - tri_out(A)) / 2, par(10e3, 100e3)), "white noise 5 Vpp": (2.5, 1e3),
           "VCO2 saw (R62 100k)": (A2, 100e3), "VCO2 square": (RAIL * 6.8 / 106.8, par(100e3, 6.8e3)), "VCO2 ring": ((hi - lo) / 2, z), "EXT SIG IN 1 V": (1., 0.)}
    for n, (v, Rs) in src.items():
        g = [1.] * 3 if Rs == 0 else [level(float(pot_a(x)), Rs) for x in (1, .7, .5)]; P("  %-20s source %.3f V peak behind %6.0f ohm -> +-%.3f  %.3f  %.3f V" % ((n, v, Rs) + tuple(v * q for q in g)))
    P("largest sum of the three inputs with a 3 Vpp external signal: %.2f V, so IC8a (+-13.5 V) never clips" % (A * level(1, 1e5) * 2 + 1.5))

    P("  MS-10 has no mixer: millivolts peak at the filter's pin 3 (R59 = 47 ohm): saw %.2f, pulse %.2f, triangle %.2f, white noise %.2f; external input at full level, clipped: %.0f" % tuple(1e3 * v for v in (
        A * 47 / (55e3 + 47), RAIL * 47 / (342e3 + 47), float(rect(A)) * 56 / 60.7 / 2 * 47 / (12e3 + par(4.7e3, 56e3) + 47), 2.5 * 47 / (13e3 + 47), RAIL * 47 / 4747)))
    v44 = 15 * par(100e3, 1100e3) / (560e3 + par(100e3, 1100e3)); P("  MS-10 PW: threshold 0 to %.3f V against the saw x %.4f: the pulse vanishes at travel %.3f; EXT SIG IN amplifier: gain 0 to %.0f" % (v44 / 1.1, 6.8 / 11.5, A * 6.8 / 11.5 / (v44 / 1.1), par(1e6, 1e6) / 4.7e3))

    H("Reverse gain of the 2SC945 from the saturation curves of its data sheet")
    for ic, hfe, pts in ((1e-3, 200., ((10, .0400), (20, .0578), (50, .0839))), (1e-4, 185., ((10, .0426), (20, .0604), (50, .0886)))):
        P("  IC %.1f mA: " % (ic * 1e3) + ", ".join("IC/IB %d, VCE(sat) %.1f mV -> %.2f" % (b, v * 1e3, (b + 1) / (math.exp(v / .02569) * (1 - b / hfe) - 1)) for b, v in pts) + "  (part with hFE 200)")

    H("Noise")
    f = np.logspace(0, 5.3, 3000); s = 2j * np.pi * f
    Ib = 14.4 / (4.7e3 * 200 + 2.2e6); gm = 200 * Ib / VT; rpi = 200 / gm; YL = 1 / 4.7e3 + 1 / 10e3; Yf = 1 / 2.2e6 + s * 47e-12
    for Rj in (300, 1e3, 2e3, 5e3, 2e4):
        k = -(gm - Yf) / (YL + Yf); Ys = 1 / (Rj + 1 / (s * 1e-6)); W = k * Ys / (Ys + 1 / rpi + Yf * (1 - k)); K = 220 / 6.8 / (1 + s * 220e3 * .022e-6); a = np.abs(W); b = np.where(a > a.max() / 2 ** .5)[0]
        P("  MS-20, MS-10 no. 2: junction of %5d ohm -> white from %2.0f Hz to %5.0f Hz; pink / white RMS %.2f" % (Rj, f[b[0]], f[b[-1]], (np.trapezoid((a * np.abs(K)) ** 2, f) / np.trapezoid(a ** 2, f)) ** .5))
    P("  pink stage: gain %.1f (%.1f dB), pole %.1f Hz, unity at %.0f Hz: 6 dB per octave over the whole audio band" % (220 / 6.8, 20 * math.log10(220 / 6.8), 1 / (2 * math.pi * 220e3 * .022e-6), 1 / (2 * math.pi * 6.8e3 * .022e-6)))
    en = (4 * 1.38e-23 * 300 * 1e6) ** .5; Ib = 14.4 / (4.7e3 * 200 + 1e6); gm = 200 * Ib / VT; Av = gm / YL; Ri = par(200 / gm, 1e6 / (1 + Av)); N1 = en * .93 * Ri / (Ri + 670) * Av * 1001 / np.abs((1 + s * 1e6 * 10e-12) * (1 + 1j * f * 1001 / GBW) * (1 + 1 / (s * 10e-6 * 2200)))
    rms = np.trapezoid(N1 ** 2, f) ** .5; P("  MS-10 no. 1 from the Johnson noise of its 1M resistor alone: %.2f V RMS = %.1f Vpp (6.2 sigma; the drawing says 5 Vpp); the 4558 at a gain of 1001 cuts it at %.0f Hz" % (rms, 6.2 * rms, GBW / 1001))

    H("VCA: gain against envelope voltage (node 23), small signal, node 18 to IC11b")
    m20, m10 = Machine(), Machine(True); ve = np.array([.3, .4, .45, .5, .55, .6, .7, .85, 1, 1.5, 2, 2.5, 3, 4, 5.])
    P("  envelope V  " + " ".join("%7.2f" % v for v in ve))
    for nm, m in (("MS-20", m20), ("MS-10", m10)):
        g = gain(m, ve); P("  %s gain  " % nm + " ".join("%7.4f" % x for x in g)); P("     dB re 5 V " + " ".join("%7.1f" % x for x in dB(g / g[-1]))); P("     pole Hz   " + " ".join("%7.0f" % pole(m, x) for x in g))
    for br in (1, 2, 2.6, 4.5, 6, 10): P("  reverse gain %4.1f: MS-20 gain at 5 V %.2f (%+.1f dB), MS-10 %.2f" % (br, gain(Machine(BR=br), 5.), dB(gain(Machine(BR=br), 5.) / gain(m20, 5.)), gain(Machine(True, BR=br), 5.)))
    for bf in (200, 600): P("  forward gain %d: MS-20 gain at 5 V %.3f" % (bf, gain(Machine(BF=bf), 5.)))
    P("  Is x 0.5 and x 2: %.3f %.3f at 5 V, %.4f %.4f at 0.6 V" % tuple(float(gain(Machine(Is=7e-14 * q), v)) for v in (5., .6) for q in (.5, 2)))
    P("  the other base resistor (1M; 680k) with the same transistor: %.1f dB; %.1f dB on the MS-10" % (dB(gain(Machine(high=True), 5.) / gain(m20, 5.)), dB(gain(Machine(True, high=True), 5.) / gain(m10, 5.))))
    P("  INITIAL GAIN jack at +5 V: base fed through D22, base resistor %.0fk instead of %.0fk -> %+.1f dB over the envelope at 5 V" % (m20.Rb / 1e3, m20.Rbt / 1e3, dB(init_gain(m20) / gain(m20, 5.))))
    for lvl in (-20, -40, -60):
        v = np.interp(lvl, dB(gain(m20, np.linspace(.25, 5, 400)) / gain(m20, 5.)), np.linspace(.25, 5, 400)); P("  %d dB at %.2f V: exponential release from 5 V gets there after %.2f time constants (a linear VCA: %.2f)" % (lvl, v, math.log(5 / v), -lvl / 8.686))

    H("VCA: distortion of a sine, H2 / H3 in dB, and peaks at IC11b")
    for nm, m in (("MS-20", m20), ("MS-10", m10)):
        for amp in (.05, .15, .3, .5, .65):
            r = []
            for v in (5., 2., 1., .6): y, Y, _ = steady(m, amp, v); r.append("%5.1f /%6.1f (+%.3f %.3f)" % (dB(Y[2] / Y[1]), dB(Y[3] / Y[1]), y.max(), y.min()))
            P("  %s node 18 at %.2f V peak: env 5, 2, 1, 0.6 V: " % (nm, amp) + "; ".join(r))

    H("Output: C33, R119, 10k linear pot, headphone amplifier (two 4.7k inputs) on its wiper")
    for w in (1., .85, .7, .5, .3):
        lo_ = par(max(w * 1e4, 1), 2350.); tot = 1e3 + (1 - w) * 1e4 + lo_; l10 = w * 1e4 / 11e3
        P("  volume %.2f: MS-20 %.3f (%.1f dB), bass corner %.1f Hz; MS-10 %.3f, %.1f Hz; PHONES gain %.2f, clips when IC11b passes %.1f V" % (w, lo_ / tot, dB(lo_ / tot), 1 / (2 * math.pi * 1e-6 * tot), l10, 1 / (2 * math.pi * 1e-6 * 11e3), lo_ / tot * 27 / 4.7, RAIL / (lo_ / tot * 27 / 4.7)))
    g5 = float(gain(m20, 5.)); rce = 1 / (g5 / m20.k / m20.Rf); P("  C35 corner at full gain %.1f Hz (source %.0f ohm), at 1 V of envelope %.1f Hz" % (1 / (2 * math.pi * 1e-5 * rce), rce, 1 / (2 * math.pi * 1e-5 / (gain(m20, 1.) / m20.k / m20.Rf))))
    F = lambda f, G, w: (lambda t, r: 1 / abs(1 + 1 / (2j * math.pi * f * 1e-5 / (G / m20.k / m20.Rf))) / abs(1 + 1 / (2j * math.pi * f * 1e-6 * t)) / abs(1 + 1j * f / pole(m20, G)))(1e3 + (1 - w) * 1e4 + par(w * 1e4, 2350.), 0)
    P("  whole output stage, envelope 5 V, volume 0.7: " + ", ".join("%d Hz %+.1f dB" % (q, dB(F(q, g5, .7) / F(500, g5, .7))) for q in (30, 41, 60, 100, 1000, 3000, 5600, 10000, 15000)))

    H("Feedback: PHONES into EXT SIG IN, small signal, low-pass open, no resonance")
    filt = 47 / 20047 * (1 + 270 / 4.7) * 47 / 2247 * (1 + 270 / 4.7)
    P("  filters node 13 to 18: %.3f" % filt + "".join("; volume %.2f: loop %.2f (%+.1f dB)" % (w, q, dB(q)) for w in (1., .7, .5, .3) for q in [filt * gain(m20, 5.) * par(w * 1e4, 2350.) / (1e3 + (1 - w) * 1e4 + par(w * 1e4, 2350.)) * 27 / 4.7]) + "; inverting")
    P("  expected output: one VCO saw at 10: node 18 +-%.3f V, IC11b +-%.2f V, SIG OUT %.2f Vpp at volume 10 (Korg's sheet: 2 Vpp)" % (A * level(1, 1e5) * filt, A * level(1, 1e5) * filt * g5, 2 * A * level(1, 1e5) * filt * g5 * .655))

    H("Spread (150 units) and temperature")
    rng = np.random.default_rng(1); o = []
    for _ in range(150):
        t = 1 + np.concatenate([rng.uniform(-.05, .05, 4), rng.uniform(-.2, .2, 1), rng.uniform(-.1, .1, 1), rng.uniform(-.25, .25, 1), [0]]); m = Machine(BF=rng.uniform(300, 600), BR=math.exp(rng.uniform(math.log(3), math.log(6.5))), Is=7e-14 * math.exp(rng.normal(0, .25)), tol=t)
        g = gain(m, np.array([5., .8])); a = A * (1 + rng.uniform(-.04, .04)); o.append((dB(g[0]), dB(g[1] / g[0]), pole(m, g[0]), 1 / (2 * math.pi * m.Ce / (g[0] / m.k / m.Rf)), a / v56 * (1 + rng.uniform(-.05, .05))))
    o = np.array(o); q = np.percentile(o, [5, 50, 95], axis=0)
    for i, n in enumerate(("gain at 5 V, dB", "gain at 0.8 V re 5 V, dB", "output pole, Hz", "C35 corner, Hz", "PW travel where the pulse vanishes")): P("  %-34s 5 %% %.2f   median %.2f   95 %% %.2f" % (n, q[0, i], q[1, i], q[2, i]))
    for dT in (-10, 10):
        T = 1 + dT / 300.; vbe = VT * math.log(1e-5 / 7e-14) - .002 * dT; mt = Machine(BR=4.5 * (1 + .006 * dT), BF=350 * (1 + .006 * dT), Is=1e-5 * math.exp(-vbe / (VT * T)), T=T); P("  %+d K: gain at 5 V %+.2f dB, at 0.7 V %+.2f dB" % (dT, dB(gain(mt, 5.) / gain(m20, 5.)), dB(gain(mt, .7) / gain(m20, .7))))

    H("Recipe against reference: comparator (harmonic error under 12 kHz, aliasing) at 88.2 kHz")
    N = int(FS / 4)
    for f_, vth in ((116, 0.), (440, 0.), (1660, 0.), (3728, 0.), (440, 2.6), (1660, 2.6)):
        c = CompRec(); p, d, o = 0., f_ / FS, np.zeros(N)
        for _ in range(2):
            c.act = 0
            for i in range(N): o[i] = c.tick(p, d, vth); p += d; p -= p >= 1
        h, al = split(o, f_); r = harm(comp_ref(f_, vth), len(h)); fr = np.arange(1, len(h) + 1) * f_; e = dB(h / r / np.sinc(fr / FS) ** 2); k = (r > r.max() * .03) & (fr < 12000)
        P("  %4d Hz threshold %.1f V: harmonics within %.2f dB, aliasing %.0f dB, sub-steps run on %.0f %% of the samples" % (f_, vth, np.abs(e[k]).max(), al, 100. * c.act / N))
    N = int(FS / 8); c1, c2, rg = CompRec(), CompRec(), RingRec(); l1, l2 = [0.] * 8, [0.] * 8; p1, p2 = 0., .3; o = np.zeros(N); t = np.zeros(N)
    for _ in range(2):
        for i in range(N): c1.tick(p1, 1664 / FS, 1.0, logic=l1); c2.tick(p2, 1248 / FS, 0., logic=l2); o[i] = rg.tick(l1, l2); t[i] = tri_rec(p1, 1664 / FS); p1 = (p1 + 1664 / FS) % 1; p2 = (p2 + 1248 / FS) % 1
    P("  ring 1664 x 1248 Hz: aliasing %.0f dB;  triangle 1664 Hz: aliasing %.0f dB" % (split(o, 416)[1], split(t, 1664)[1]))
    q = (np.arange(N) * 1664 / FS) % 1 < .5; q2 = (np.arange(N) * 1248 / FS) % 1 < .5; P("  the same ring computed naively: %.0f dB" % split(np.where(q ^ q2, 1., -1.), 416)[1])

    H("Recipe against reference: VCA")
    for nm, m in (("MS-20", m20), ("MS-10", m10)):
        t0 = time.time(); tab = vca_table(m); v = np.linspace(-.65, .65, 131); r = []
        for vg in (.5, .61, .8, 1.03, 2.02, 3.5, 5.):
            u = vg / VSTEP; k = int(u); c = tab[k] + (u - k) * (tab[k + 1] - tab[k]); e = bjt(m, v, vg)[0]; z = curve(c, m.k * v); r.append("%.2f V %.0f dB" % (vg, dB(np.abs(z - e).max() / np.ptp(e))))
        P("  %s curve error over +-0.65 V: " % nm + ", ".join(r) + "; table %d x 5" % len(tab))
        if nm == "MS-20": keep = tab
        xx = m.k * np.linspace(-1, 1, 81)[None, :]; P("    smallest denominator over +-1 V at node 18: %.2f" % (1 + xx * (tab[:, 3:4] + xx * tab[:, 4:5])).min())
        for amp, vg in ((.3, 5.), (.5, 5.), (.5, 1.)):
            x = amp * np.sin(2 * np.pi * np.arange(256) / 256); a, b = harm(bjt(m, x, vg)[0], 5), harm(curve(tab[int(vg / VSTEP)], m.k * x), 5)
            P("    harmonics 2..5 at %.1f V peak, envelope %.0f V: circuit " % (amp, vg) + " ".join("%.1f" % q for q in dB(a[1:] / a[0])) + " dB, recipe " + " ".join("%.1f" % q for q in dB(b[1:] / b[0])))
    n = int(.045 * FS); tt = (np.arange(n) + 1) / FS; eg = lambda t: 5 * (1 - math.exp(-t / .001)) if t < .02 else 5 * math.exp(-(t - .02) / .004)
    for fq in (200, 2000):
        vin = lambda t: .5 * math.sin(2 * math.pi * fq * t); t, y = vca_ref(m20, vin, eg, .045); z = vca_rec(m20, keep, np.array([vin(q) for q in tt]), np.array([eg(q) for q in tt]), n)
        best = min((np.abs(np.interp(tt + s_ * 1e-6, t, y) - z)[40:-9].max(), s_) for s_ in np.arange(-12, 13, 1.)); P("  %d Hz at 0.5 V, 1 ms attack, 4 ms release: peak %.2f V, largest error %.4f V (%.0f dB) after removing a delay of %.0f us" % (fq, np.abs(y).max(), best[0], dB(best[0] / np.abs(y).max()), -best[1]))
    for nm, e_ in (("1 ms attack", eg), ("instant attack", lambda t: 5. if t < .02 else 0.)):
        t, y = vca_ref(m20, lambda t: 0., e_, .045); z = vca_rec(m20, keep, np.zeros(n), np.array([e_(q) for q in tt]), n); P("  thump with no signal, %s: %.3f to %+.3f V at IC11b, recipe %.3f to %+.3f V" % (nm, y.min(), y.max(), z.min(), z.max()))
    for f_ in (30, 1000, 5600, 12000):
        T = max(.006, 3. / f_) + .04; k = int(T * FS); tk = (np.arange(k) + 1) / FS; r = []
        for vg in (5., 1.):
            t, y = vca_ref(m20, lambda t: .1 * math.sin(2 * math.pi * f_ * t), lambda t: vg, T); z = vca_rec(m20, keep, .1 * np.sin(2 * np.pi * f_ * tk), np.full(k, vg), k); r += [fit_amp(t, y, f_), fit_amp(tk, z, f_)]
        P("  gain at %5d Hz: envelope 5 V %.3f, recipe %.3f; 1 V %.4f, recipe %.4f" % ((f_,) + tuple(r)))

def edge(f):
    """length of the slow edge: parabola until the input stage saturates, then the slew rate"""
    s = 2 * A * f * 1e-6; vs = SLEW / (2 * math.pi * GBW); t1 = vs / s; d1 = .5 * t1
    return (t1 + 2 * RAIL - d1) if d1 < 2 * RAIL else math.sqrt(4 * RAIL * vs / s)

def init_gain(m):
    r, k = m.Rbt, m.kb; m.Rbt, m.kb = m.Rb, 4.5 / 5; g = float(gain(m, 5.)); m.Rbt, m.kb = r, k; return g

def fit_amp(t, y, f):
    k = t > t[-1] - max(1, int(.005 * f)) / f; a = np.stack([np.sin(2 * np.pi * f * t[k]), np.cos(2 * np.pi * f * t[k]), np.ones(k.sum())], 1); c = np.linalg.lstsq(a, y[k], rcond=None)[0]
    return float(np.hypot(c[0], c[1]) / .1)

# ------------------------------------------------------------------------------------------------ later VCA, board KLM-307
class Later:
    """Q3 passes the signal (3.3k / 220), Q4 joins the same emitter node to ground with the same base; C8 into IC5"""
    def __init__(s, Rb=240e3, BR=4.5, q4=True, R47=100e3, BR4=None, BF=350., Is=7e-14):
        s.k, s.Rs, s.kb, s.Rb = 220 / 3520., par(3300., 220.), 1e6 / (1e6 + R47), Rb; s.Rbt = Rb + par(R47, 1e6)
        s.BR, s.BR4, s.BF, s.Is, s.vt, s.q4, s.gbw = BR, BR4 or BR, BF, Is, VT, 1. if q4 else 0., GBW

def pair(m, vs, veg, ve=0.):
    """vs = v18 / 16, ve = voltage of the emitter node. Returns the current into C8, and the base current"""
    vs, veg, ve = np.broadcast_arrays(np.asarray(vs, float), np.asarray(veg, float), np.asarray(ve, float)); c, Is, Q = m.vt, m.Is, m.q4; vbt = m.kb * veg
    vc = np.where(vs > ve, ve + .7 * (vs - ve), vs * .9); vb = np.minimum(vbt, np.minimum(vc, np.minimum(ve, 0)) + c * np.log1p(np.maximum(vbt, 0) / m.Rbt * m.BR / Is)); ex = lambda v: Is * np.exp(np.minimum(v / c, 60))
    for _ in range(600):
        F, R3, R4 = ex(vb - ve), ex(vb - vc), Q * ex(vb); ib = (F - Is) * (1 + Q) / m.BF + (R3 - Is) / m.BR + (R4 - Q * Is) / m.BR4; ic = F - R3 - (R3 - Is) / m.BR
        f1, f2 = (vbt - vb) / m.Rbt - ib, (vs - vc) / m.Rs - ic; a, b = -1 / m.Rbt - (F * (1 + Q) / m.BF + R3 / m.BR + R4 / m.BR4) / c, R3 / m.BR / c
        e, d = -(F - R3 * (1 + 1 / m.BR)) / c, -1 / m.Rs - R3 * (1 + 1 / m.BR) / c; D = a * d - b * e; d1, d2 = -(d * f1 - b * f2) / D, -(a * f2 - e * f1) / D
        vb = vb + np.clip(d1, -.03, .03); vc = vc + np.clip(d2, -.05, .05)
        if np.max(np.abs(d1)) + np.max(np.abs(d2)) < 1e-12: break
    F, R3, R4 = ex(vb - ve), ex(vb - vc), Q * ex(vb); ib = (F - Is) * (1 + Q) / m.BF + (R3 - Is) / m.BR + (R4 - Q * Is) / m.BR4
    return F - R3 - (R3 - Is) / m.BR + Q * F - R4 - (R4 - Q * Is) / m.BR4 + ib, ib

def slopes(m, veg):
    d = 1e-5; return (pair(m, d, veg)[0] - pair(m, -d, veg)[0]) / 2 / d, -(pair(m, 0., veg, d)[0] - pair(m, 0., veg, -d)[0]) / 2 / d

def later_ref(m, v18, veg, T, h=5e-7, rec=8):
    """both transistors (scalar Newton), C8, C9, op-amp with finite bandwidth: implicit Euler, emitter node and pin 6 solved together"""
    c, Is, Q, ex = m.vt, m.Is, m.q4, math.exp; vb = vc = v8 = v9 = Vo = V6 = 0.; n = int(T / h); out = np.zeros(n // rec); wh = 2 * math.pi * m.gbw * h; G = 2e-5; st = [0., 0.]
    def cur(vs, vbt, ve):
        vb, vc = st
        for _ in range(60):
            F, R3, R4 = Is * ex(min((vb - ve) / c, 50)), Is * ex(min((vb - vc) / c, 50)), Q * Is * ex(min(vb / c, 50)); ib = F * (1 + Q) / m.BF + R3 / m.BR + R4 / m.BR4; ic = F - R3 * (1 + 1 / m.BR)
            f1, f2 = (vbt - vb) / m.Rbt - ib, (vs - vc) / m.Rs - ic; a, b = -1 / m.Rbt - ib / c, R3 / m.BR / c; e, d = -ic / c, -1 / m.Rs - R3 * (1 + 1 / m.BR) / c; D = a * d - b * e
            d1, d2 = -(d * f1 - b * f2) / D, -(a * f2 - e * f1) / D; vb += max(-.03, min(.03, d1)); vc += max(-.05, min(.05, d2))
            if abs(d1) + abs(d2) < 1e-10: break
        st[0], st[1] = vb, vc; return F * (1 + Q) - R3 - R4 + F * (1 + Q) / m.BF - ve * 1e-5
    for i in range(n):
        t = (i + 1) * h; vs, vbt, k9 = m.k * v18(t), m.kb * veg(t), v9 * .5
        for _ in range(4):
            i0 = cur(vs, vbt, v8 + V6); s = (i0 - cur(vs, vbt, v8 + V6 + 1e-5)) / 1e-5; x = ((i0 + s * V6) / G + Vo + k9) / (1 + s / G + wh); dx = x - V6; V6 = x
            if abs(dx) < 1e-8: break
        i0 -= s * dx; Vo -= wh * V6; v9 += h / 4.7e-9 * (V6 - v9 - Vo) / 1e5; v8 += h * i0 / 1e-5
        if i % rec == 0: out[i // rec] = Vo
    return np.arange(len(out)) * rec * h + h, out

LN, LSTEP, LMAX, LH = 64, 1 / 32., 7.0, 3 * VT
def later_table(m):
    """rows of 65 currents over X = w / sqrt(1 + w^2), w = v18 / 16 / (3 VT), and the conductance seen from C8. By bisection on Q3's
    collector voltage, with a one-dimensional Newton for the base inside: slow, safe, done once"""
    n = int(LMAX / LSTEP) + 2; X = np.linspace(-1, 1, LN + 1); X[0], X[-1] = -.99999, .99999; vs = np.clip(LH * X / np.sqrt(1 - X * X), -.6, 1.); vg = np.arange(n) * LSTEP
    def solve(vs, vbt, ve):
        lo, hi = np.minimum(vs, 0) - .001, np.maximum(vs, 0) + .02; e = np.exp(-ve / m.vt); y = np.zeros(np.broadcast(vs, vbt).shape)
        for _ in range(45):
            vc = .5 * (lo + hi); p = np.exp(-np.maximum(vc, -1.) / m.vt); K = m.Rbt * m.Is * (e * 2 / m.BF + (1 + p) / m.BR); y = np.maximum(np.minimum(vbt / m.vt, np.log((vbt + .2) / K)), -20.)
            for _ in range(6): ey = np.exp(y); y = y - (K * ey + m.vt * y - vbt) / (K * ey + m.vt)          # base voltage / VT
            F = m.Is * np.exp(y); up = vc + m.Rs * F * (e - p * (1 + 1 / m.BR)) > vs; hi, lo = np.where(up, vc, hi), np.where(up, lo, vc)
        return F * (2 * e * (1 + 1 / m.BF) - p - 1)
    T = solve(vs[None, :], m.kb * vg[:, None], 0.); d = 1e-4; Gs = (solve(np.zeros(1), m.kb * vg[:, None], -d) - solve(np.zeros(1), m.kb * vg[:, None], d)) / (2 * d); return np.hstack([T, Gs])

def later_rec(m, tab, v18, veg, n):
    v8 = s9 = s = v6 = y1 = 0.; out = np.zeros(n); g9 = math.tan(math.pi * 169.31 / FS); g9 /= 1 + g9
    for i in range(n):
        if i % 2 == 0:
            u = max(0., min(veg[i] - 1.1 * v8, LMAX)) / LSTEP; k = int(u); f = u - k; Gs = tab[k, -1] + f * (tab[k + 1, -1] - tab[k, -1]); I0 = Gs * 1.08 * VT; g = math.tan(min(math.pi * m.gbw / (1 + 5e4 * Gs) / FS, 1.4)); G = g / (1 + g)
        w = m.k * v18[i] / LH; p = (w / math.sqrt(1 + w * w) + 1) * (LN / 2); j = int(p); q = p - j
        a = tab[k, j] + q * (tab[k, j + 1] - tab[k, j]); b = tab[k + 1, j] + q * (tab[k + 1, j + 1] - tab[k + 1, j]); t = a + f * (b - a)
        z = -v8 / (1.08 * VT); t += (I0 + t) * z * (1 + z * (.5 + z / 6)) - t * v6 / (1.08 * VT) - v8 * 1e-5; v8 += t / (FS * 1e-5)
        e = (t - s9) * g9; lp = e + s9; s9 = lp + e; e = (-5e4 * (t + lp) - s) * G; y = e + s; s = y + e; out[i] = y; v6 = (y1 - y) * FS / (2 * math.pi * m.gbw); y1 = y      # what is left on pin 6
    return out

def harms(t, y, f, n=5):
    k = t > t[-1] - max(1, int(.02 * f)) / f; a = np.stack([g(2 * np.pi * h * f * t[k]) for h in range(1, n + 1) for g in (np.sin, np.cos)] + [np.ones(k.sum())], 1); c = np.linalg.lstsq(a, y[k], rcond=None)[0]; return np.hypot(c[0:-1:2], c[1:-1:2])

def later():
    m, hi, no = Later(), Later(330e3, 6.4), Later(q4=False); ve = np.array([.3, .4, .5, .6, .7, .85, 1, 1.5, 2, 3, 4, 5, 5.4])
    H("KLM-307 VCA: small signal, node 18 to IC5, above the shelf (x 2 below it)"); P("  envelope V            " + " ".join("%6.2f" % v for v in ve))
    for nm, q in (("R45 240k, grade low ", m), ("R44 330k, grade high", hi), ("R47 = 47k           ", Later(R47=47e3)), ("Q4 removed          ", no)):
        g, Gs = slopes(q, ve); P("  %s " % nm + " ".join("%6.3f" % x for x in q.k * 5e4 * g)); P("      dB re 5 V         " + " ".join("%6.1f" % x for x in dB(g / g[11])))
        if q is not no: P("      op-amp pole, kHz  " + " ".join("%6.0f" % x for x in GBW / (1 + 5e4 * Gs) / 1e3)); P("      C8 corner, Hz     " + " ".join("%6.1f" % x for x in Gs / (2 * np.pi * 1e-5)))
    x = .5 * np.sin(2 * np.pi * np.arange(256) / 256)
    H("KLM-307 VCA: harmonics 2, 3, 5 of a sine above the shelf, with and without Q4")
    for a in (.1, .2, .5, 1., 2.):
        for nm, q in (("", m), (" no Q4", no)):
            r = []
            for v in (5., 2., 1., .6): y = pair(q, q.k * 2 * a * x, v)[0]; Y = harm(y, 5); r.append("%6.1f %6.1f %6.1f" % tuple(dB(Y[[1, 2, 4]] / Y[0])))
            P("  %.1f V peak, envelope 5 | 2 | 1 | 0.6 V: " % a + " | ".join(r) + nm)
    P("  most it can give at 5 V, treble: %+.2f V for -2.8 V, %+.2f V for +3 V, %+.2f V for +13 V at node 18 (twice that in the bass)" % tuple(-5e4 * pair(m, m.k * v, 5.)[0] for v in (-2.8, 3., 13.)))
    for nm, q in (("matched", m), ("Q4 with 10 % more reverse gain", Later(BR4=4.95))): y = harm(pair(q, q.k * x, 5.)[0], 3); P("  %s: H2 at 0.5 V %.1f dB, rest current x 50k %.3f V" % (nm, dB(y[1] / y[0]), 5e4 * pair(q, 0., 5.)[0]))
    P("  INITIAL GAIN: envelope equivalent = %.3f V - %.3f (240k), %.3f V - %.3f (330k)" % sum((((q.Rbt / q.Rb) / q.kb, ((q.Rbt / q.Rb) * 1.05 - .55) / q.kb) for q in (m, hi)), ()))
    for lvl in (-20, -40, -60): v = np.linspace(.25, 5, 400); g = slopes(m, v)[0]; u = np.interp(lvl, dB(g / g[-1]), v); P("  %d dB at %.2f V of envelope, after %.2f time constants of an exponential release from 5 V" % (lvl, u, math.log(5 / u)))
    H("KLM-307: time domain, circuit against recipe at 88.2 kHz"); tab = later_table(m); P("  table %d x %d" % tab.shape)
    v = np.linspace(-1.2, 1.2, 401)
    for vg in (.5, .8, 1.03, 2.02, 5.): u = vg / LSTEP; k = int(u); r = tab[k, :-1] + (u - k) * (tab[k + 1, :-1] - tab[k, :-1]); w = m.k * v / LH; e = pair(m, m.k * v, vg)[0]; P("    curve error over +-1.2 V at %.2f V: %.0f dB" % (vg, dB(np.abs(np.interp(w / np.sqrt(1 + w * w), np.linspace(-1, 1, LN + 1), r) - e).max() / np.abs(e).max())))
    five = lambda t: 5.; fast = lambda t: 5 * (1 - math.exp(-t / .001)) if t < .02 else 5 * math.exp(-(t - .02) / .004)
    for f, a, vg in ((30, .1, 5.), (100, .1, 5.), (1000, .1, 5.), (1000, .1, 1.), (5000, .1, 5.), (15000, .1, 5.), (55, 1., 5.), (200, .5, 5.), (200, 1., 5.), (1000, 1., 5.), (1000, 1., 1.), (4000, 1., 5.)):
        T = max(.08 if f < 300 else .05, 3. / f); n = int(T * FS); tk = (np.arange(n) + 1) / FS; t, y = later_ref(m, lambda t: a * math.sin(2 * math.pi * f * t), lambda t: vg, T, h=1e-6 if f < 3000 else 2.5e-7, rec=4); z = later_rec(m, tab, a * np.sin(2 * np.pi * f * tk), np.full(n, vg), n); p, q = harms(t, y, f), harms(tk, z, f)
        P("  %5d Hz %.1f V, envelope %.0f V: gain %.3f, recipe %.3f; H2 %.1f H3 %.1f, recipe H2 %.1f H3 %.1f dB" % (f, a, vg, p[0] / a, q[0] / a, *dB(p[1:3] / p[0]), *dB(q[1:3] / q[0])))
    n = int(.045 * FS); tk = (np.arange(n) + 1) / FS
    for nm, e in (("instant", lambda t: 5. if t < .02 else 0.), ("1 ms", fast)):
        t, y = later_ref(m, lambda t: 0., e, .045, h=1e-6); _, y2 = later_ref(no, lambda t: 0., e, .045, h=1e-6); z = later_rec(m, tab, np.zeros(n), np.array([e(q) for q in tk]), n)
        P("  thump, no signal, %s attack: %.3f to %+.3f V, recipe %.3f to %+.3f V; without Q4 %.3f to %+.3f V" % (nm, y.min(), y.max(), z.min(), z.max(), y2.min(), y2.max()))
    H("SIGNAL OUT, one VCO saw at 10, filters open, 220 Hz: later against early"); f = 220; n = int(.06 * FS); tk = (np.arange(n) + 1) / FS; sw = 1 - 2 * ((tk * f) % 1); k = tk > .06 - 5. / f
    e1 = Machine(); a = later_rec(m, tab, -.93 * sw, np.full(n, 5.), n)[k]; b = vca_rec(e1, vca_table(e1), .163 * sw, np.full(n, 5.), n)[k]
    for nm, y in (("later", a), ("early", b)): P("  %-34s IC output %.2f Vpp, %.3f V RMS; SIGNAL OUT at volume 10 / 7: %.2f / %.2f Vpp" % (nm, np.ptp(y), y.std(), .656 * np.ptp(y), .305 * np.ptp(y)))
    P("  later over early: %.1f dB. C10 and R43: 5.5 Hz at volume 10, 2.8 Hz at 7" % dB(a.std() / b.std()))

def rank():
    """page 4 of the service manual carries a table: Q19 graded orange or yellow takes R126 (680k) alone, green or blue takes R124 (1M) alone"""
    H("Early VCA with one base resistor"); ve = np.array([.3, .4, .5, .6, .7, .85, 1, 1.5, 2, 3, 4, 5.]); P("  envelope V                 " + " ".join("%6.2f" % v for v in ve))
    for nm, ms, hi, BR in (("MS-20 680k, reverse gain 4.5", 0, 0, 4.5), ("MS-20 1M,   reverse gain 6.4", 0, 1, 6.4), ("MS-10 470k, reverse gain 4.5", 1, 0, 4.5), ("MS-10 680k, reverse gain 6.4", 1, 1, 6.4)):
        m = Machine(bool(ms), BR=BR, high=bool(hi)); Rb = m.Rb; g = gain(m, ve); P("  %s: Rbt %.1fk" % (nm, m.Rbt / 1e3)); P("      gain                   " + " ".join("%6.3f" % x for x in g)); P("      dB re 5 V              " + " ".join("%6.1f" % x for x in dB(g / g[-1])))
        P("      output pole at 5, 1 V: %.0f, %.0f Hz; C35 corner %.1f Hz; INITIAL GAIN: %.3f V - %.3f" % (pole(m, g[-1]), pole(m, g[6]), g[-1] / m.k / m.Rf / (2 * math.pi * 1e-5), m.Rbt / Rb * 1.1, (m.Rbt / Rb * 1.05 - .55) * 1.1))
        for a in (.15, .3, .5, .65): P("      %.2f V peak: H2 / H3 " % a + "; ".join("%.1f / %.1f at %.0f V" % (dB(Y[2] / Y[1]), dB(Y[3] / Y[1]), v) for v in (5., 1.) for Y in [steady(m, a, v)[1]]) + "; peaks %+.2f %.2f V" % (lambda y: (y.max(), y.min()))(steady(m, a, 5.)[0]))
        n = 2000; tb = vca_table(m); P("      thump on an instant attack: %.3f V" % vca_rec(m, tb, np.zeros(n), np.full(n, 5.), n).min())
        tk = (np.arange(6000) + 1) / FS; P("      gain at 30, 1000, 5600 Hz for 0.1 V: " + ", ".join("%.3f" % fit_amp(tk, vca_rec(m, tb, .1 * np.sin(2 * np.pi * f * tk), np.full(6000, 5.), 6000), f) for f in (30, 1000, 5600)) + " (5 V); %.4f at 1 kHz (1 V)" % fit_amp(tk, vca_rec(m, tb, .1 * np.sin(2 * np.pi * 1000 * tk), np.full(6000, 1.), 6000), 1000))

if __name__ == "__main__":
    later() if "later" in sys.argv[1:] else rank() if "rank" in sys.argv[1:] else main(); P("\ndone in %.0f s" % (time.time() - T0))
