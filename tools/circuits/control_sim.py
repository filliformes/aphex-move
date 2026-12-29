"""control_sim.py - the slow half of the Korg MS-20 / MS-10: triggers, EG1, EG2, modulation generator, sample and hold,
MVCA, and what each control voltage does to pitch and cutoff.   (Filliformes, MIT)

    python -I control_sim.py          every reference number of docs/circuits/control.md, about one minute, 3 processes

Two models side by side:
  Net    the drawn circuit, node by node (resistors, capacitors, diodes, transistors, CMOS pairs), adaptive step: the reference;
  Eg2, Eg1, Mg   the recipe of the document, one update per 44.1 kHz sample: what the C code will do.
Values come from the service manuals (MS-20 pages 4 and 5, MS-10 pages 5 and 6). Needs numpy.
"""
import math, sys, time
import numpy as np
from concurrent.futures import ProcessPoolExecutor

VT, FS, RAIL = 0.02585, 44100.0, 13.5        # thermal voltage, host rate, 4558 output swing
RP = 100.0                                   # what is left of a pot at zero, ohm [unsure]
KN, VN, GN = 0.50e-3, 1.2, 0.7               # one N device of a 4007: fit of the MC14007UB typical curves; body effect [unsure]
KP, VP, GP = 0.55e-3, 1.0, 0.2               # one P device
HFE = 370.0                                  # 2SC1685 rank S [unsure]; 200 is tried too

def pot_a(x): return x / 3 if x < 0.6 else 0.2 + 2 * (x - 0.6)          # audio taper of the brief
def par(*r): return 1 / sum(1 / v for v in r)

# ------------------------------------------------------------------ the drawn circuit
class Net:
    """Nodal analysis, backward Euler by step doubling (second order after extrapolation), Newton with junction limiting."""
    def __init__(s): s.n = {"0": 0}; s.R, s.C, s.V, s.D, s.Q, s.M, s.B = [], [], [], [], [], [], []; s.t = 0.0; s.x = None; s.ready = False
    def N(s, a): return s.n.setdefault(a, len(s.n))
    def r(s, a, b, v): s.R.append([s.N(a), s.N(b), v])
    def c(s, a, b, v): s.C.append([s.N(a), s.N(b), v])
    def v(s, a, f): s.V.append([s.N(a), f])
    def d(s, a, k, Is=2.52e-9, n=1.752): s.D.append((s.N(a), s.N(k), Is, n * VT))
    def q(s, c, b, e, bf=HFE, Is=1e-14, br=5.0): s.Q.append((s.N(c), s.N(b), s.N(e), Is, bf, br))
    def m(s, d, g, so, b, p, K, Vt, gam=0.0): s.M.append((s.N(d), s.N(g), s.N(so), s.N(b), -1.0 if p else 1.0, K, Vt, gam))
    def buf(s, i, o, gain=1.0): s.B.append((s.N(i), s.N(o), gain))
    def inv(s, i, o): s.m(o, i, "0", "0", 0, .45e-3, 1.2); s.m(o, i, "vdd", "vdd", 1, .45e-3, 1.2)       # one 4069 inverter
    def build(s):
        S = s.S = len(s.n) + len(s.V) + len(s.B); NN = s.NN = len(s.n)
        s.x = np.zeros(S) if s.x is None else s.x
        G = np.zeros((S, S)); s.Cm = np.zeros((S, S))
        def g(A, a, b, y): A[a, a] += y; A[b, b] += y; A[a, b] -= y; A[b, a] -= y
        for a, b, v in s.R: g(G, a, b, 1 / v)
        for a, b, v in s.C: g(s.Cm, a, b, v)
        for i in range(NN): G[i, i] += 1e-12
        for k, (a, _) in enumerate(s.V): G[a, NN + k] += 1; G[NN + k, a] += 1
        for k, (i, o, A) in enumerate(s.B): r = NN + len(s.V) + k; G[o, r] += 1; G[r, o] += 1; G[r, i] -= A
        s.G = G
        I = lambda L, k: np.array([q[k] for q in L], int); F = lambda L, k: np.array([q[k] for q in L], float)
        s.da, s.dk, s.dI, s.dv = I(s.D, 0), I(s.D, 1), F(s.D, 2), F(s.D, 3)
        s.qc, s.qb, s.qe, s.qI, s.qf, s.qr = I(s.Q, 0), I(s.Q, 1), I(s.Q, 2), F(s.Q, 3), F(s.Q, 4), F(s.Q, 5)
        s.md, s.mg, s.ms, s.mb = (I(s.M, k) for k in range(4)); s.mp, s.mK, s.mV, s.mG = (F(s.M, k) for k in range(4, 8))
        a, k, c, b, e = s.da, s.dk, s.qc, s.qb, s.qe
        s.idx = np.concatenate([a*S+a, k*S+k, a*S+k, k*S+a, c*S+b, c*S+e, c*S+c, b*S+b, b*S+e, b*S+c, e*S+b, e*S+e, e*S+c])
        s.bdx = np.concatenate([a, k, c, b, e]); s.jI = np.concatenate([s.dI, s.qI, s.qI])
        s.jn = np.concatenate([s.dv, 0*s.qI + VT, 0*s.qI + VT]); s.jc = s.jn * np.log(s.jn / (1.414 * s.jI)); s.jv = np.zeros(len(s.jI)); s.ready = True
    def solve(s, x0, t, h):
        S = s.S; A0 = s.G + s.Cm / h; b0 = s.Cm @ x0 / h; nd, nq = len(s.da), len(s.qc)
        for k, (a, f) in enumerate(s.V): b0[s.NN + k] = f(t) if callable(f) else f
        x = x0.copy(); vo = s.jv
        for it in range(150):
            v = np.concatenate([x[s.da] - x[s.dk], x[s.qb] - x[s.qe], x[s.qb] - x[s.qc]])
            big = (v > s.jc) & (np.abs(v - vo) > 2 * s.jn)
            if big.any():
                arg = 1 + (v - vo) / s.jn
                w = np.where(vo > 0, np.where(arg > 0, vo + s.jn * np.log(np.maximum(arg, 1e-9)), s.jc), s.jn * np.log(np.maximum(v / s.jn, 1e-9)))
                v = np.where(big, w, v)
            vo = v; e = np.exp(np.minimum(v / s.jn, 80)); y = s.dI * e[:nd] / s.dv + 1e-12; ie = s.dI * (e[:nd] - 1) - y * v[:nd]
            ee, ec, vbe, vbc = e[nd:nd+nq], e[nd+nq:], v[nd:nd+nq], v[nd+nq:]; I, bf, br = s.qI, s.qf, s.qr
            c1, c2 = I * ee / VT + 1e-13, -(I * ec / VT + 1e-13) * (1 + 1 / br); b1, b2 = c1 / bf, (I * ec / VT + 1e-13) / br
            ic = I * (ee - 1) - I * (ec - 1) * (1 + 1 / br) - c1 * vbe - c2 * vbc; ib = I * (ee - 1) / bf + I * (ec - 1) / br - b1 * vbe - b2 * vbc
            W = [y, y, -y, -y, c1 + c2, -c1, -c2, b1 + b2, -b1, -b2, -(c1 + c2 + b1 + b2), c1 + b1, c2 + b2]; J = [-ie, ie, -ic, -ib, ic + ib]
            sw = s.mp * (x[s.md] - x[s.ms]) < 0; D = np.where(sw, s.ms, s.md); So = np.where(sw, s.md, s.ms); g, p, K = s.mg, s.mp, s.mK
            vgs = p * (x[g] - x[So]); vds = p * (x[D] - x[So]); vsb = np.maximum(p * (x[So] - x[s.mb]), 0.0)
            ov = np.maximum(vgs - s.mV - s.mG * (np.sqrt(.7 + vsb) - .83666), 0.0); vd = np.minimum(vds, ov); lam = 1 + .01 * vds
            core = K * (ov * vd - .5 * vd * vd); gm = K * vd * lam; gd = K * (ov - vd) * lam + .01 * core + 1e-12
            q = p * core * lam - (gm * (x[g] - x[So]) + gd * (x[D] - x[So]))
            idx = np.concatenate([s.idx, D*S+g, D*S+So, D*S+D, So*S+g, So*S+So, So*S+D]); W = np.concatenate(W + [gm, -gm-gd, gd, -gm, gm+gd, -gd])
            A = A0 + np.bincount(idx, W, S * S).reshape(S, S); b = b0 + np.bincount(np.concatenate([s.bdx, D, So]), np.concatenate(J + [-q, q]), S)
            A[0, :] = 0; A[:, 0] = 0; A[0, 0] = 1; b[0] = 0
            try: xn = np.linalg.solve(A, b)
            except np.linalg.LinAlgError: return x0, False
            m = np.max(np.abs(xn[:s.NN] - x[:s.NN]))
            if not m < 1e6: return x0, False
            x = xn if (m < 3 or it < 7) and it < 50 else x + min(1.0, 3 / m) * (.5 if it >= 50 else 1.0) * (xn - x)
            if m < 2e-6: s.jv = vo; return x, True
        s.jv = vo; return x, False
    def run(s, tend, probe, tol=5e-3, h0=1e-6, stop=None):
        if not s.ready: s.build()
        idx = [s.n[p] for p in probe]; T, Y, h = [s.t], [s.x[idx]], h0; ca = np.array([c[0] for c in s.C]); cb = np.array([c[1] for c in s.C])
        while s.t < tend - 1e-12:
            h = min(h, tend - s.t); jv = s.jv.copy()
            x1, o1 = s.solve(s.x, s.t + h, h); xa, o2 = s.solve(s.x, s.t + h / 2, h / 2); x2, o3 = s.solve(xa, s.t + h, h / 2)
            d = x2 - x1; err = np.max(np.abs(d[ca] - d[cb])); ok = o1 and o2 and o3 and err < 1e6
            if (err > tol or not ok) and h > 1e-9: s.jv = jv; h *= .25 if not ok else max(.2, .8 * math.sqrt(tol / err)); continue
            s.x = 2 * x2 - x1; s.t += h; T.append(s.t); Y.append(s.x[idx]); h *= min(3.0, .8 * math.sqrt(tol / max(err, 1e-9)))
            if stop and stop(s.x, s.n): break
        return np.array(T), np.array(Y)

def cross(t, y, level, up=True, t0=-1e9):
    for i in range(1, len(t)):
        if t[i] >= t0 and ((y[i-1] < level <= y[i]) if up else (y[i-1] > level >= y[i])):
            return t[i-1] + (level - y[i-1]) / (y[i] - y[i-1]) * (t[i] - t[i-1])
    return float("nan")

PROBE = ["E", "n39", "F", "p8", "gg", "p10", "c20", "n61"]
def envelopes(att=0., dec=0., sus=1., rel=0., hold=0., dly=0., at1=0., rl1=0., bf=HFE, ms10=False):
    """Trigger input, both envelope generators. Pots in ohm, sustain as travel 0..1. MS-20 part numbers in the document."""
    n = Net(); n.v("vdd", 15.); n.v("vee", -15.); n.v("trg", 0.)
    n.r("trg", "n22", 100e3); n.d("a2", "n22"); n.r("vdd", "a2", 220e3); n.d("a2", "b2"); n.r("b2", "q22b", 100e3); n.r("q22b", "0", 33e3)
    n.q("p1", "q22b", "0", bf); n.r("vdd", "p1", 10e3); n.inv("p1", "p2")
    n.r("p2", "n35", hold + RP); n.d("n35", "p2"); n.c("n35", "0", 10e-6); n.r("n35", "p3", 1e6); n.r("p3", "p6", 10e6); n.c("p3", "0", 5e-12)
    n.inv("p3", "p4"); n.r("p4", "p5", 100e3); n.c("p5", "0", 5e-12); n.inv("p5", "p6"); n.inv("p6", "p8")
    n.c("p1", "k1", 22e-9); n.r("k1", "0", 1e6); n.d("k1", "p13"); n.r("p13", "0", 1e6); n.c("p13", "0", 5e-12); n.inv("p13", "p12"); n.d("p5", "p12")
    n.r("E", "rl", rel + RP + (470. if ms10 else 0.)); n.m("rl", "p6", "0", "0", 0, KN, VN, GN)
    n.c("cx", "p8", 3.3e-9); n.d("cx", "p8"); n.r("q21c", "cx", 47e3); n.r("cx", "p11", 100e3); n.c("p11", "0", 5e-12); n.inv("p11", "p10")
    n.r("vdd", "q21c", 100e3); n.q("q21c", "q21b", "0", bf); n.r("Eb", "q21b", 43e3); n.r("q21b", "vee", 150e3); n.r("p10", "q21b", 100e3)
    n.r("vdd", "n36", 470.); n.r("n36", "0", 680.); n.r("n36", "s37", att + RP); n.m("E", "p10", "s37", "vdd", 1, KP, VP, GP)
    n.m("E", "p10", "m9", "0", 0, KN, VN, GN); n.m("m9", "p8", "m4", "0", 0, KN, VN, GN); n.r("m4", "n39", 1e3 + dec + RP)
    n.r("vdd", "n40", 4.3e3); n.r("n40", "0", 2.7e3); n.r("n40", "n39", (1 - sus) * 10e3 + 1.); n.r("n39", "0", sus * 10e3 + 1.); n.r("n39", "0", 200e3)
    n.c("E", "0", 6.8e-6); n.buf("E", "Eb")
    n.d("a1", "n22"); n.r("vdd", "a1", 220e3); n.d("a1", "b1"); n.r("b1", "q20b", 100e3); n.r("q20b", "0", 33e3)
    n.q("c20", "q20b", "0", bf); n.r("vdd", "c20", 2.2e3); n.r("c20", "n61", dly + RP); n.d("n61", "c20"); n.r("n61", "cd", 3.3e3); n.c("cd", "0", 6.8e-6)
    n.r("n61", "g1", 1e6); n.r("g1", "gg", 10e6); n.c("g1", "0", 5e-12); n.inv("g1", "ia"); n.inv("ia", "gg")
    n.r("vdd", "n46", 1e3); n.r("n46", "0", 2e3); n.r("n46", "s47", rl1 + RP); n.m("F", "gg", "s47", "vdd", 1, KP, VP, GP)
    n.m("F", "gg", "s45", "0", 0, KN, VN, GN); n.r("s45", "0", at1 + RP); n.c("F", "0", 3.3e-6)
    return n

def play(n, events, tend, tol=5e-3):
    """events: (time, key down?). The trigger comparator slews 27 V at 1 V/us; key = its low state."""
    st = dict(a=RAIL, b=RAIL, t=-1e9)
    def f(t):
        d = (t - st["t"]) * 1e6
        return st["b"] if d >= abs(st["b"] - st["a"]) else st["a"] + math.copysign(d, st["b"] - st["a"])
    n.V[2][1] = f; n.t = -3.0; n.run(0.0, PROBE, tol=.02, h0=1e-8); T, Y = [], []
    ev = [(t, -RAIL if k else RAIL) for t, k in events] + [(tend, None)]
    for i in range(len(ev) - 1):
        st.update(a=st["b"], b=ev[i][1], t=ev[i][0]); t, y = n.run(ev[i+1][0], PROBE, tol=tol, h0=1e-7); T.append(t); Y.append(y)
    T, Y = np.concatenate(T), np.concatenate(Y); return T, {p: Y[:, i] for i, p in enumerate(PROBE)}

# ------------------------------------------------------------------ the recipe, one update per sample
def pswitch(top, r, c, fs):
    """A P switch of the 4007 (gate at 0 V) feeds a capacitor from `top` through r. Its gate has only the capacitor's own voltage to work with:
    constant current below VT1 (about 1.55 V), then an exponential. Exact: ov = overdrive, i = (A - ov)/r."""
    a, rk = top - Eg2.VT1, r * KP
    return dict(A=a, q0=1 + 2 * rk * a, rk2=rk * rk, irk=1 / rk, g=1 / (fs * r * c))
def pstep(p, v):
    u = max(v - Eg2.VT1, 0.0); return v + p["g"] * (p["A"] - (math.sqrt(p["q0"] + p["rk2"] * u * u) - 1) * p["irk"])

class Eg2:
    """HOLD ATTACK DECAY SUSTAIN RELEASE. Pots in ohm. State: E (C40), H (C42), os (one-shot), stage."""
    REL, ATT, DEC = 0, 1, 2
    TOP, PK, OS, VT1 = 15 * 680 / 1150, 5.27, 7.07e-3, 1.55
    def __init__(s, att=0., dec=0., sus=1., rel=0., hold=0., ms10=False, fs=FS):
        s.sv = 15 * 2.7 / 7 * sus * 10e3 / (10e3 + par(4.3e3, 2.7e3)); rw = par(sus * 10e3 + 1, (1 - sus) * 10e3 + par(4.3e3, 2.7e3)); s.sv *= 200e3 / (200e3 + rw)
        ra, rd = 278 + RP + att, RP + 1000 + 450 + dec; rr = RP + 150 + rel + (470 if ms10 else 0); k = lambda r, c: 1 - math.exp(-1 / (fs * r * c))
        s.pa, s.kd, s.kr = pswitch(s.TOP, ra, 6.8e-6, fs), k(rd + rw, 6.8e-6), k(rr, 6.8e-6); s.share = rw / (rd + rw)
        s.peak = s.PK + 0.23e-3 * (s.TOP - s.PK) / ((ra + 450) * 6.8e-6)                    # the comparator Q21, R200, C41 answers 0.23 ms late
        rh = hold + RP + 209; s.kh, s.ht = k(par(rh, 11e6), 10e-6), 15 * 11e6 / (11e6 + rh); s.kd0 = k(2.3e-3, 1.0)
        s.E = 0.; s.H = 15.; s.os = 0; s.nos = int(round(s.OS * fs)); s.trig = False; s.gate = False; s.stage = s.REL; s.vcf = -s.sv
    def step(s, trig):
        if trig and not s.trig: s.os = s.nos
        if not trig: s.os = 0
        s.trig = trig; s.H += s.kd0 * (0 - s.H) if trig else s.kh * (s.ht - s.H)
        g = s.H < (8.0 if s.gate else 7.0)
        if s.os > 0: s.os -= 1; g = False
        if g and not s.gate: s.stage = s.ATT
        if not g: s.stage = s.REL
        s.gate = g; n39 = s.sv
        if s.stage == s.ATT:
            s.E = pstep(s.pa, s.E)
            if s.E >= s.peak: s.E = s.peak; s.stage = s.DEC
        elif s.stage == s.DEC: s.E += s.kd * (s.sv - s.E); n39 += s.share * (s.E - s.sv)
        else: s.E -= s.kr * s.E
        s.vcf = s.E - n39; return s.E

class Eg1:
    """DELAY ATTACK RELEASE. State: F (C38: 10 V at rest, 0 V when open), D (C39), gate."""
    def __init__(s, dly=0., att=0., rel=0., fs=FS):
        k = lambda r, c: 1 - math.exp(-1 / (fs * r * c)); s.ru = 2.2e3 + RP + dly; gl = 1 / 11e6
        s.vt = 15 / s.ru / (1 / s.ru + gl); s.rt = 1 / (1 / s.ru + gl); s.kon = k(s.rt + 3.3e3, 6.8e-6); s.koff = k(3.3e3, 6.8e-6); s.w = 3.3e3 / (s.rt + 3.3e3)
        s.ka, s.pr = k(RP + 210 + att, 3.3e-6), pswitch(10., 667 + RP + rel, 3.3e-6, fs); s.F = 10.; s.D = 0.15; s.gate = False
    def step(s, trig):
        s.D += s.kon * (s.vt - s.D) if trig else s.koff * (0.3 - s.D)
        v = s.D + (s.vt - s.D) * s.w if trig else 0.6
        s.gate = v > (7.0 if s.gate else 8.0)
        s.F = s.F - s.ka * s.F if s.gate else pstep(s.pr, s.F); return s.F

def hold_time(r):
    r += 309; return par(r, 11e6) * 1e-5 * math.log(1 / (1 - 8.0 / (15 * 11e6 / (11e6 + r))))

def recipe(e, events, tend):
    N = int(tend * FS); y = np.zeros(N); z = np.zeros(N); ev = [(int(round(t * FS)), k) for t, k in events]; trig = False
    for i in range(N):
        for t, k in ev:
            if t == i: trig = k
        y[i] = e.step(trig); z[i] = e.vcf if isinstance(e, Eg2) else e.gate
    return (np.arange(N) + 1) / FS, y, z

def mg(x, p, ms10=False, vos=0.0, ig=1.3e-6):
    """x = FREQ travel, p = share of WAVE FORM track in the falling half. Returns seconds falling, seconds rising."""
    if ms10:
        def I(R):
            lo, hi = 1e-9, 1e-2
            def dv(i): return 1.752 * VT * math.log(i / 2.52e-9 + 1)
            i19 = (RAIL - .6) / 10e3; vb = dv(i19); vw = vb + x * (RAIL - vb); rw = 10e3 * x * (1 - x)
            for _ in range(80):
                m = math.sqrt(lo * hi); lo, hi = (m, hi) if m * (R + 3.3e3 + rw) + dv(m) < vw else (lo, m)
            return lo
        return 5.4e-6 / I(p * 100e3), 5.4e-6 / I((1 - p) * 100e3)
    v = RAIL * (47 + 10e3 * x) / 12247; rl = par(2.2e3 + (1 - x) * 10e3, 47 + 10e3 * x) + 8.2e3
    def I(sg, R): return (v + sg * (ig * rl - vos)) / (rl + 400 + R)
    return 5.4e-7 / I(1, p * 1e6), 5.4e-7 / I(-1, (1 - p) * 1e6)

def mg_net(x, p):
    """One full cycle of the drawn oscillator with its two JFET switches (2SK30A-O: 1 mA, -0.8 V)."""
    out = []
    for sg in (1, -1):
        n = Net(); n.v("cmp", sg * RAIL); n.v("inv", -sg * RAIL); n.r("cmp", "top", 2.2e3); n.r("top", "w", (1 - x) * 10e3 + .1); n.r("w", "bot", x * 10e3 + .1); n.r("bot", "0", 47.)
        n.r("w", "L", 8.2e3)
        for g, drv, e in (("g18", "cmp", "ef"), ("g17", "inv", "er")):
            n.r(drv, g, 10e6); n.m("L", g, e, "0", 0, 2e-3 / .64, -.8); n.d(g, "L", 1e-14, 1.); n.d(g, e, 1e-14, 1.)
        n.r("ef", "m", p * 1e6 + 1); n.r("er", "m", (1 - p) * 1e6 + 1); n.c("m", "o", 1e-7); n.buf("m", "o", -1e5)
        n.build(); n.x[n.n["o"]] = sg * 2.7; n.x[n.n["m"]] = -sg * 2.7e-5; o = n.n["o"]
        t, y = n.run(60., ["o"], tol=.02, stop=lambda X, _: X[o] * sg < -2.7); out.append(cross(t, y[:, 0], -sg * 2.7, sg < 0))
    return out

# ------------------------------------------------------------------ octaves per volt at the panel
def cutoff_oct(v_eg, w_eg=1.0, v_mg=0.0, w_mg=0.0, ms10=False, both=True):
    """Shift of cutoff in octaves for the voltage at node 24 (before R161) and at the T.EXT buffer. Wiper loading included."""
    rs, g1 = (1e3, 1 + 100 / .47) if ms10 else (10e3, 1 + 100 / 4.7)
    def node(ve, vm):
        re, rm = w_eg * (1 - w_eg) * 100e3, w_mg * (1 - w_mg) * 100e3; load = 100e3 / (1 if ms10 or not both else 2)
        ve = ve * load / (load + 1e3)
        i = [(ve * w_eg, 100e3 + re), (vm * w_mg, 100e3 + rm), (0., 470e3 + 25e3), (0., 1e6 + 25e3), (0., rs)]
        return sum(v / r for v, r in i) / sum(1 / r for _, r in i)
    r2 = 680 + par(15e3, 220.); return node(v_eg, v_mg) * g1 * r2 / (47e3 + r2) / (VT * math.log(2))

def pitch_oct(v, w): return v * w * 100e3 / (100e3 + w * (1 - w) * 100e3) * 1.1 * 100 / 5210 / (VT * math.log(2))

# ------------------------------------------------------------------ jobs for the worker processes
CASES = {
    "zero":    (dict(sus=.5), [(0, 1), (.15, 0)], .25),
    "hfe200":  (dict(sus=.5, bf=200.), [(0, 1), (.15, 0)], .25),
    "medium":  (dict(att=20e3, dec=50e3, sus=.4, rel=100e3, dly=20e3, at1=50e3, rl1=100e3), [(0, 1), (1., 0), (1.2, 1), (1.6, 0)], 2.2),
    "short":   (dict(att=100e3, dec=50e3, sus=.4, rel=20e3, at1=100e3), [(0, 1), (.2, 0)], .6),
    "hold":    (dict(att=20e3, dec=50e3, sus=.8, rel=20e3, hold=50e3, dly=50e3), [(0, 1), (.05, 0), (.25, 1), (.3, 0)], 1.4),
    "ms10":    (dict(sus=.5, ms10=True), [(0, 1), (.15, 0)], .25),
}
def job(name):
    a, ev, tend = CASES[name]; t, y = play(envelopes(**a), ev, tend); return name, t, y

def main():
    t0 = time.time(); P = print
    P("== 1. Parts: one 4007 device against its data sheet (mA)")
    for vg, vd, ref in ((5, .4, 1.), (10, .5, 2.5), (15, 1.5, 10.), (10, 8., 18.)):
        o = vg - VN; v = min(vd, o); q = vg - VP; u = min(vd, q); P("   Vgs %2d Vds %.1f: N %.2f  P %.2f  sheet %.1f" % (vg, vd, KN*(o*v-v*v/2)*1e3, KP*(q*u-u*u/2)*1e3, ref))
    P("== 2. Key to trigger (IC13, R83-R88, C17)")
    tau = par(1e6, 11e6) * 1e-8; P("   compare level %.3f V; tau %.2f ms; delay on and off %.2f ms (a shorter gap or tap is ignored)" % (15/34, tau*1e3, tau*1e3*math.log((RAIL + RAIL*10/12)/(RAIL*10/12 - RAIL/10))))
    n = Net(); n.v("vdd", 15.); n.v("j", lambda t: 5 - t); n.d("a", "j"); n.r("vdd", "a", 220e3); n.d("a", "b"); n.r("b", "q", 100e3); n.r("q", "0", 33e3); n.q("c", "q", "0"); n.r("vdd", "c", 10e3); n.c("c", "0", 1e-12); n.build()
    for i in range(500):
        n.solve(n.x, i * .01, 1e3); x, _ = n.solve(n.x, i * .01, 1e3); n.x = x
        if x[n.n["c"]] > 7.5: P("   trigger jacks: a voltage below %.2f V is a key down" % (5 - i * .01)); break
    P("== 3. Envelopes: the drawn circuit, and the recipe beside it")
    with ProcessPoolExecutor(3) as ex: sim = {n: (t, y) for n, t, y in ex.map(job, CASES)}
    for name in CASES:
        a, ev, tend = CASES[name]; t, y = sim[name]; off = ev[1][0]; b = {k: v for k, v in a.items() if k in ("att", "dec", "sus", "rel", "hold", "ms10")}
        e = Eg2(**b); rt, rE, rV = recipe(e, ev, tend); f = Eg1(a.get("dly", 0.), a.get("at1", 0.), a.get("rl1", 0.)); _, rF, rG = recipe(f, ev, tend)
        E = np.interp(rt, t, y["E"]); V = np.interp(rt, t, y["E"] - y["n39"]); F = np.interp(rt, t, y["F"]); S = e.sv
        on, pk = cross(t, y["p8"], 7.5), t[np.argmax(y["E"][t < off + .1])] if name != "short" else t[np.argmax(y["E"])]
        P("   %-7s EG2 starts %.2f ms after the trigger, peak %.3f V at %.2f ms (recipe %.3f at %.2f), sustain %.3f V" % (name, on*1e3, y["E"].max(), pk*1e3, rE.max(), rt[np.argmax(rE)]*1e3, S))
        rels = cross(t, y["p8"], 7.5, False, off); g1 = cross(t, y["gg"], 7.5); g0 = cross(t, y["gg"], 7.5, False, off)
        P("           release starts %.2f ms after the trigger ends; EG1 opens at %.2f ms, closes %.2f ms after; Q20 at rest %.2f V" % ((rels-off)*1e3, g1*1e3, (g0-off)*1e3, y["c20"][0]))
        P("           recipe minus circuit, rms / worst: E %.3f / %.2f V   VCF copy %.3f / %.2f V   EG1 %.3f / %.2f V" % tuple(q for A, B in ((rE, E), (rV, V), (rF, F)) for q in (np.sqrt(np.mean((A-B)**2)), np.max(np.abs(A-B)))))
        if name in ("zero", "ms10"):
            P("           E falls to 0.55 V %.2f ms after the release starts" % ((cross(t, y["E"], .55, False, rels) - rels)*1e3))
        if name == "zero":
            i = np.searchsorted(t, pk + 3e-4); P("           VCF copy: top %.2f V, 0.3 ms later %.2f V (Sustain wiper lifted from %.2f to %.2f V)" % (np.max(y["E"]-y["n39"]), (y["E"]-y["n39"])[i], S, y["n39"][i]))
        if name == "medium":
            w = (t > 1.2) & (t < 1.215); P("           second key 0.2 s after the first: E %.2f V falls to %.2f V before the new attack" % (np.interp(1.2, t, y["E"]), y["E"][w].min()))
        if name == "medium":
            s1, r1 = cross(t, y["gg"], 7.5, True, 1.2), np.nonzero(np.diff(rG) > .5)[0]; P("           EG1 delay 20k: %.0f ms on the first key, %.0f ms on the second (recipe %.0f, %.0f)" % (g1*1e3, (s1-1.2)*1e3, rt[r1[0]]*1e3, (rt[r1[r1 > 1.1*FS][0]]-1.2)*1e3))
        if name == "hold": P("           hold 50k: %.0f ms from trigger end to release" % ((cross(t, y["p8"], 7.5, False, .3) - .3)*1e3) + " (recipe %.0f)" % (hold_time(50e3)*1e3))
    P("== 4. Knob tables (audio taper of the brief), in seconds")
    P("   knob            0       2.5      5       7.5      10      printed")
    X = (0, .25, .5, .75, 1.); row = lambda name, g, pr: P("   %-14s" % name + " ".join("%8.4g" % g(x) for x in X) + "   " + pr)
    C40 = 6.8e-6
    def attack(x):
        e = Eg2(att=2e6 * pot_a(x), fs=2000 / (6.8e-6 * (378 + 2e6 * pot_a(x)))); n = 0; v = 0.
        while v < e.peak: v = pstep(e.pa, v); n += 1
        return n / 2000 * 6.8e-6 * (378 + 2e6 * pot_a(x))
    row("EG2 attack", attack, "10   0 V to the peak")
    row("EG2 decay tau", lambda x: C40 * (1550 + 2856 + 1e6 * pot_a(x)), "10   Sustain at 5")
    row("EG2 release tau", lambda x: C40 * (250 + 1e6 * pot_a(x)), "10")
    row("  to VCA shut", lambda x: math.log(4.93 / .55) * C40 * (250 + 1e6 * pot_a(x)), "10   4.93 V to 0.55 V")
    row("EG2 hold", lambda x: hold_time(2e6 * pot_a(x)), "20")
    def dly(x):
        e = Eg1(2e6 * pot_a(x)); q = (e.vt - 8.0) / (1 - e.w) / (e.vt - .15); return max(0., -(e.rt + 3.3e3) * 6.8e-6 * math.log(min(q, 1.)))
    row("EG1 delay", dly, "10"); row("EG1 attack tau", lambda x: 3.3e-6 * (310 + 2e6 * pot_a(x)), "10   (90 % = 2.3 tau)"); row("EG1 release tau", lambda x: 3.3e-6 * (1017 + 2e6 * pot_a(x)), "10")
    P("   sustain volts " + " ".join("%8.3f" % Eg2(sus=x).sv for x in X) + "   0 to 5 V, linear")
    P("== 5. Modulation generator")
    P("   knob            0       2.5      5       7.5      10     (Hz)")
    for nm, m in (("MS-20", False), ("MS-10", True)):
        for p in (.5, 0., 1.): P("   %s shape %.1f " % (nm, p) + " ".join("%8.3f" % (1 / sum(mg(x, p, m))) for x in X) + "    falling share %.3f to %.3f" % tuple(mg(x, p, m)[0] / sum(mg(x, p, m)) for x in (0, 1)))
    for x, p in ((0., .5), (.5, .5), (1., 0.)):
        a, b = mg_net(x, p); c, d = mg(x, p); P("   drawn circuit, FREQ %.1f shape %.1f: falls %.4g s, rises %.4g s   recipe %.4g, %.4g" % (x, p, a, b, c, d))
    a = [mg(0., .5, vos=v) for v in (-5e-3, 5e-3)]; P("   slowest setting with -5 / +5 mV of op-amp offset: %.3f / %.3f Hz, falling share %.2f / %.2f" % tuple([1/sum(q) for q in a] + [q[0]/sum(q) for q in a]))
    P("   levels: triangle +-%.2f V, pulse 0 to %.2f V, high while the triangle falls" % (RAIL/5, (RAIL-.65)*2.7/7))
    P("== 6. Sample and hold")
    ron = 2. / (2 * 4.5e-3); P("   tracks above %.2f V, holds below; open jack %.2f V (tracks). tau %.0f us (%.0f Hz); droop below %.0f mV/s at 1 nA" % (15/11, 15*100/320, (470+ron)*.1, 1/(2*math.pi*(470+ron)*1e-7), 1e-9/1e-7*1e3))
    for bw in (10e3, 20e3): P("   white noise of %.0f kHz bandwidth: held steps are %.1f dB below the noise" % (bw/1e3, 10*math.log10(math.pi/2/(2*math.pi*(470+ron)*1e-7)/bw)))
    P("== 7. MVCA: LED current against the control voltage")
    for vc in (0, .5, 1, 2, 3, 5.):
        n = Net(); n.v("vdd", 15.); n.v("vee", -15.); n.v("c", vc); n.r("c", "b", 10e3); n.r("b", "0", 100e3); n.d("0", "b"); n.q("k", "b", "e"); n.r("e", "0", 1e3); n.r("e", "vee", 33e3); n.d("vdd", "l", 1e-18, 1.8); n.r("l", "k", 1e3); n.c("k", "0", 1e-12); n.build()
        for _ in range(4): n.x, _k = n.solve(n.x, 0, 1e3)
        P("   %.1f V: %.3f mA" % (vc, (n.x[n.n["l"]] - n.x[n.n["k"]])))
    P("== 8. What the voltages do, knobs at 10")
    P("   filter EG2/EXT: %.2f octaves per volt at the jack (MS-10 %.2f); printed 2; MG/T.EXT: +-%.2f octaves (MS-10 +-%.2f)" % (cutoff_oct(1.) * 1.02, cutoff_oct(1., ms10=True) * 1.01, cutoff_oct(0, 0., 2.7, 1.), cutoff_oct(0, 0., 2.7, 1., True)))
    P("   EG1/EXT to pitch: %.2f octaves per volt, rest %.2f octaves, top 0; MG to pitch +-%.2f octaves" % (pitch_oct(1, 1), pitch_oct(-5*.9934, 1), pitch_oct(2.7, 1)))
    P("   Sustain   at rest    peak   held (octaves from the CUTOFF knob)    VCA level when held, dB (gain ~ E - 0.55 V)   now in Aphex, dB")
    for s in (0, .1, .2, .3, .5, .7, 1.):
        v = Eg2(sus=s).sv; g = max(v - .55, 1e-9) / (4.93 - .55); P("   %4.0f     %6.2f   %+6.2f   0.00      %8s   %8s" % (s*10, cutoff_oct(-v), cutoff_oct(5.27 - v), "silent" if g < 1e-6 else "%.1f" % (20*math.log10(g)), "silent" if s == 0 else "%.1f" % (20*math.log10(s))))
    P("== 9. Spread between units (10 000 draws: resistors 5 %, tantalum 20 %, film 10 %, pots 20 %, CMOS threshold 6 to 9 V)")
    r = np.random.default_rng(1); M = 10000; U = lambda a: 1 + a * r.uniform(-1, 1, M); c40, c42, c38 = U(.2), U(.2), U(.2); vbe = .612 + .02 * r.uniform(-1, 1, M)
    top = 15 * 680*U(.05) / (680*U(.05) + 470*U(.05)); g1, g2, g3 = U(.05)/43e3, U(.05)/150e3, U(.05)/100e3; pk = (vbe * (g1+g2+g3) + 15*g2) / g1
    sv = 15 * par(2700., 1e4) * U(.05) / (par(2700., 1e4) * U(.05) + 4300 * U(.05)); at = np.log(top/(top-pk)) * c40 * U(.2); vth = r.uniform(6, 9, M); hd = c42 * U(.2) * np.log(15/(15-np.minimum(vth*1.1, 14.5)))
    q = lambda a: "%.0f %% rms, 95 %% within %+.0f to %+.0f %%" % (100*np.std(a)/np.mean(a), 100*(np.quantile(a, .025)/np.median(a)-1), 100*(np.quantile(a, .975)/np.median(a)-1))
    P("   attack time: " + q(at)); P("   decay, release, EG1 times: " + q(c40*U(.2))); P("   hold, delay: " + q(hd)); P("   MG rate: " + q(1/(U(.1)*U(.2)))); P("   peak %.2f V +- %.2f; sustain at 10 %.2f V +- %.2f (one sigma)" % (pk.mean(), pk.std(), sv.mean(), sv.std()))
    P("   temperature: peak -3.4 mV/K; octaves per volt -0.34 %/K; times about +0.05 %/K")
    P("   one-shot (dead time before EG2): %.1f, %.1f, %.1f ms for an inverter threshold of 9, 7.5, 6 V" % tuple(11*math.log(14.95/(v+.42)) for v in (9., 7.5, 6.)))
    P("== 10. Seconds to ohms (the maps of the recipe), checked with the recipe itself")
    for T in (.02, .1, 1., 5., 10.):
        ra = max(T / 6.30e-6 - 1700, 0.); e = Eg2(att=ra); n = 0; v = 0.
        while v < e.peak: v = pstep(e.pa, v); n += 1
        rh = max(10e6 * (math.sqrt(1 + .2 * T / 7.62) - 1), 0.); rd = max(10e6 * (math.sqrt(1 + .2 * T / 5.15) - 1) - 800, 0.); f = Eg1(rd); m = 0
        while not f.gate: f.step(True); m += 1
        P("   %5.2f s: attack %.0f ohm gives %.4f s; hold %.0f ohm gives %.3f s; delay %.0f ohm gives %.3f s" % (T, ra, n/FS, rh, hold_time(rh), rd, m/FS))
    for f in (.1, 1., 10., 20.):
        x = (f * .5497 / RAIL * 12247 - 47) / 10e3; P("   MG %.1f Hz: VR25 at %.4f gives %.3f Hz" % (f, x, 1/sum(mg(max(x, 0.), .5))))
    P("   release pot at 0: a new key empties C40 to %.1f %% before the attack; at 68k (tau 0.46 s) to %.1f %%" % (100*math.exp(-7.07/1.7), 100*math.exp(-7.07/464)))
    P("== 11. Aphex today (from src/dsp/aphex.c)")
    P("   attack reaches the top after 3.04 times the time shown; fresh note with E2 Hold h: silent for h seconds, then attack; released before h: no sound at all")
    P("   filter EG amount 1.0 = %.2f octaves, MG amount 1.0 = +-%.2f octaves, pitch amounts 1.0 = 1 octave; EG1 holds the pitch sharp by the full amount" % (math.log2(900), math.log2(900)))
    P("done in %.0f s" % (time.time() - t0))
if __name__ == "__main__": main()
