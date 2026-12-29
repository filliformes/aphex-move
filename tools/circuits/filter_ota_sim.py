#!/usr/bin/env python3
"""Reference simulation of the later MS-20 filters (Korg board KLM-307, LM13600), and the real-time recipe.

Part A  expo converter (Q2, X3, R32..R37): volts at the base node -> Iabc -> cutoff
Part B  device-level filters: OTA pairs, Darlington buffers with their pull-down, diode strings, coupling capacitors.
        The circuit is an explicit ODE in its capacitor voltages: no loop to solve, fourth-order Runge-Kutta.
Part C  the recipe for the C code, transcribed line by line (two midpoint Newton steps at 88.2 kHz)
Part D  the numbers quoted in docs/circuits/filter_ota.md

Run alone: prints every reference number (numpy only, about a minute).
    python -I tools/circuits/filter_ota_sim.py            all
    python -I tools/circuits/filter_ota_sim.py cv ac      only some groups: cv ac osc drive err alias misc
Filliformes, MIT.
"""
import sys, time
import numpy as np

# ---------------------------------------------------------------- parts (KLM-307 drawing; volts, ohms, farads)
VT = 0.02585
IS_D, N_D = 2.52e-9, 1.752            # 1S1555
C_INT = 2.2e-9                        # C1 C2 C4 C5
R10K, R220 = 10e3, 220.0
R30 = 10e3
R31T = 2.2e3 + 1.1e3                  # R31 + VR2 at mid travel (R12 + VR1 for the high-pass)
R29, RPOT, RPAR = 8.2e3, 10e3, 2.2e3  # R10 / R29, PEAK pot, 2.2k from its top to its wiper
R_VCA = 3.3e3 + 220.0                 # R38 + R39
C_CPL = 33e-6                         # C7, C11
BETA_BUF = 200.0
K1 = (1 / R10K) / (2 / R10K + 1 / R220)      # low-pass stage 1: two 10k and 220
K2 = R220 / (R10K + R220)                    # every other input: one 10k and 220
VS1, VS2 = 2 * VT / K1, 2 * VT / K2          # the pair's knee, seen from the 10k side: 2.45 and 2.40 V
FS = 88200.0
N_MIN, N_MAX = -15.65, 12.9            # range of the capacitor node less the rest drop (OTA output swing -14.4 / +14.2 V)


def pot(a):
    """PEAK pot at travel a: fraction of the filter output on the wiper, and the load of the chain."""
    up = (1 - a) * RPOT
    p = up * RPAR / (up + RPAR)
    r = R29 + p + a * RPOT
    return a * RPOT / r, r


# ================================================================ A. expo converter
B_PNP, RE_PNP = 350.0, 1.0
VOPMAX = 13.5
R33, R35, R37, R32 = 4.7e3, 470e3, 10e6, 2.2e3
VBIAS = -13.65                        # Iabc pin: two junctions above -15 V


def expo(vb, r36=8.2e3, vt=VT, beta=B_PNP, r32=R32, sat=True):
    """Iabc of ONE amplifier (A) for vb volts at the base of the reference transistor."""
    vb = np.atleast_1d(np.asarray(vb, float))
    iref = 15.0 / R35
    imax = (VOPMAX - 0.68) / R33                       # what X3 can push through R33
    if sat:
        imax = np.minimum(imax, (0.62 - VBIAS) / r36)  # Q2a saturates: emitter to pin through R36
    lo, hi = np.full(vb.shape, -80.0), np.full(vb.shape, 5.0)
    for _ in range(80):                                # bisection on ln(Ic)
        m = 0.5 * (lo + hi)
        ic = np.exp(m)
        f = vt * np.log(ic / iref) + ic / beta * r32 + ic * RE_PNP - (vb + iref / beta * 2.0e3 + iref * RE_PNP)
        hi = np.where(f > 0, m, hi)
        lo = np.where(f > 0, lo, m)
    ic = np.exp(0.5 * (lo + hi))
    ic = ic * imax / (ic ** 8 + imax ** 8) ** 0.125    # rounded corner at the ceiling
    return 0.5 * (ic + (0 - VBIAS) / R37)              # R37 leaks into the pins: the floor. Two amplifiers share.


def fc_of_i(i, vt=VT, kind='lp'):
    """geometric mean of the two poles, Hz (the pair's own input resistance included)."""
    gm = i / (2 * vt)
    rin = 1 / (1 + gm * 2 * 213.0 / 250.0 / 2)         # 213 ohm against 2 beta / gm, beta 250
    return gm * (np.sqrt(K1 * K2) if kind == 'lp' else K2) / (2 * np.pi * C_INT) * rin


def i_of_fc(fc, kind='lp'):
    return fc * 2 * np.pi * C_INT * 2 * VT / (np.sqrt(K1 * K2) if kind == 'lp' else K2)


# summing node of the new KLM-127: cutoff pot 270k, T.EXT 47k, EG2 47k, FC ADJ 1M, into 2.2k
def cv_node(cut=0.5, v_ext=0.0, a_ext=0.0, v_eg=0.0, a_eg=0.0, adj=0.5):
    def leg(v, rsrc, r):
        return v, rsrc + r
    legs = [leg(30 * cut - 15, 100e3 * cut * (1 - cut), 270e3),
            leg(v_ext * a_ext, 100e3 * a_ext * (1 - a_ext), 47e3),
            leg(v_eg * a_eg, 100e3 * a_eg * (1 - a_eg), 47e3),
            leg(30 * adj - 15, 100e3 * adj * (1 - adj), 1e6)]
    g = 1 / 2.2e3 + sum(1 / r for _, r in legs)
    return sum(v / r for v, r in legs) / g


# ================================================================ B. device level
_VP = np.linspace(-16, 16, 64001)
_CACHE = {}


def _diode_table(r31t=R31T, nd=3, isd=IS_D, n=N_D, vt=VT):
    """voltage across R30 and the two strings, for a voltage vp at the + input of the resonance amplifier."""
    key = (r31t, nd, isd, n, vt)
    if key in _CACHE:
        return _CACHE[key]
    nv, i = nd * n * vt, _VP / r31t
    v = nv * np.arcsinh(i / (2 * isd))
    v = np.where(np.abs(v) < np.abs(i * R30), v, i * R30)
    for _ in range(25):
        f = v / R30 + 2 * isd * np.sinh(v / nv) - i
        v = v - f / (1 / R30 + 2 * isd * np.cosh(v / nv) / nv)
    _CACHE[key] = v
    return v


class Buffer:
    """Darlington follower of the LM13600 with its pull-down resistor, tabulated per case.
    n' = y + VT ln(Ie/Ie0) + VT ln((Iabc + Ie/beta)/(Iabc + Ie0/beta)): n' is the capacitor's node minus the rest drop."""
    N, STEP = 4801, 0.003

    def __init__(self, yc, iq, iabc, ideal=False):
        yc, iq, iabc = np.broadcast_arrays(np.asarray(yc, float), np.asarray(iq, float), np.asarray(iabc, float))
        self.lo = yc.reshape(-1) - 0.6
        n = self.lo[:, None] + self.STEP * np.arange(self.N)
        yc, iq, iabc = yc.reshape(-1, 1), iq.reshape(-1, 1), iabc.reshape(-1, 1)
        if ideal:
            y = np.maximum(n, yc)
        else:                                          # z + ln z + second junction = x, z = (y - yc)/VT
            c = -yc / VT
            x = (n - yc) / VT + np.log(c)
            z = np.where(x > 1, x - np.log(np.maximum(x, 1)), np.exp(np.minimum(x, 1)) / 1.7)
            for _ in range(7):
                e = iq * z / c / BETA_BUF
                f = z + np.log(z * (iabc + e) / (iabc + iq / BETA_BUF)) - x
                z = np.maximum(z - f / (1 + 1 / z + (iq / c / BETA_BUF) / (iabc + e)), 0.05 * z)
            self.residual = np.abs(f).max() * VT
            y = yc + VT * z
        self.t = y.reshape(-1)
        self.off = np.arange(y.shape[0]) * self.N

    def __call__(self, n):
        p = np.minimum(np.maximum(n - self.lo, 0.0) / self.STEP, self.N - 1.01)   # below lo the follower is off: y = yc
        i = p.astype(np.int64)
        p -= i
        i += self.off
        a = self.t.take(i)
        i += 1
        return a + p * (self.t.take(i) - a)


def loads(kind, a, r_pull=None, load=None):
    """resistances around the two followers: sink limits, conductances, rest currents"""
    pk, rchain = pot(a)
    lp = kind == 'lp'
    rp1, rp2 = r_pull if r_pull is not None else ((10e3, 10e3) if lp else (4.7e3, 4.7e3))
    load = (R_VCA if lp else R10K + 213.0) if load is None else load
    gac = 1 / load + 1 / rchain
    ka = K1 if lp else K2
    g1 = 1 / rp1 + (1 - ka) / R10K + 1 / (R10K + R220)
    g2 = 1 / rp2 + 1 / (R10K + R220) + gac
    return dict(pk=pk, gac=gac, ka=ka, vsa=2 * VT / ka, yc1=-15 / rp1 / g1 + 0 * pk, yc2=-15 / rp2 / g2,
                iq1=15 / rp1, iq2=15 / rp2, gg=gac / g2, gc=gac / C_CPL)


def bend(yc, iq, iabc):
    """follower y + A ln(1 + y/Y0) = n as y = a n + b n^2; A counts one junction, or two when Iabc is small"""
    e = iq / BETA_BUF
    aa, y0 = VT * (1 + e / (iabc + e)), -yc
    c = 1 / (1 + aa / y0)
    return c, c ** 3 * aa / (2 * y0 * y0)


class Device:
    """low-pass (kind 'lp') or high-pass ('hp') of the board. All arguments may be arrays: one entry per case."""

    def __init__(self, kind, iabc, a, r_pull=None, r31t=R31T, tanh_on=True, diodes=True, ideal_buf=False, load=None):
        iabc, a = np.broadcast_arrays(np.atleast_1d(np.asarray(iabc, float)), np.atleast_1d(np.asarray(a, float)))
        self.i, self.tanh_on, self.diodes, self.r31t, self.lp = iabc, tanh_on, diodes, r31t, kind == 'lp'
        self.__dict__.update(loads(kind, a, r_pull, load))
        self.b1 = Buffer(self.yc1, self.iq1, iabc, ideal_buf)
        self.b2 = Buffer(self.yc2, self.iq2, iabc, ideal_buf)
        self.vd = _diode_table(r31t)
        self.w = iabc / C_INT
        self.iva, self.ivb = 1 / self.vsa, 1 / VS2
        n = iabc.size
        self.q1, self.q2, self.vc = np.zeros(n), np.zeros(n), np.zeros(n)

    def fb(self, w):
        vp = self.pk * w
        if not self.diodes:
            return vp * (1 + R30 / self.r31t)
        p = vp * 2000.0 + 32000.0
        i = p.astype(np.int64)
        p -= i
        a = self.vd.take(i)
        i += 1
        return vp + a + p * (self.vd.take(i) - a)

    def rhs(self, q1, q2, vc, x):
        d = vc * self.gg                              # the coupling capacitor's charge moves the sink limit
        y2 = self.b2((q2 if self.lp else q2 + x) - d) + d
        w = y2 - vc
        y1 = self.b1(q1 + self.fb(w))
        d1 = (x + y1 if self.lp else y1) * self.iva
        d2 = (y1 - y2) * self.ivb
        if self.tanh_on:
            d1, d2 = np.tanh(d1), np.tanh(d2)
        return -self.w * d1, self.w * d2, w * self.gc, y1, y2

    def run(self, x, fs, keep=2, probe=False):
        """x: (steps, cases) sampled at 2*fs (mid points needed by RK4). Returns y2 (and y1) at fs."""
        h = 1.0 / np.asarray(fs, float)
        n = (x.shape[0] - 1) // 2
        out = np.empty((n, self.q1.size))
        o1 = np.empty_like(out) if probe else None
        q1, q2, vc = self.q1, self.q2, self.vc
        for k in range(n):
            xa, xb, xc = x[2 * k], x[2 * k + 1], x[2 * k + 2]
            a1, a2, a3, y1, y2 = self.rhs(q1, q2, vc, xa)
            out[k] = y2
            if probe:
                o1[k] = y1
            b1, b2, b3, _, _ = self.rhs(q1 + 0.5 * h * a1, q2 + 0.5 * h * a2, vc + 0.5 * h * a3, xb)
            c1, c2, c3, _, _ = self.rhs(q1 + 0.5 * h * b1, q2 + 0.5 * h * b2, vc + 0.5 * h * b3, xb)
            d1, d2, d3, _, _ = self.rhs(q1 + h * c1, q2 + h * c2, vc + h * c3, xc)
            q1 = q1 + h / 6 * (a1 + 2 * b1 + 2 * c1 + d1)
            q2 = q2 + h / 6 * (a2 + 2 * b2 + 2 * c2 + d2)
            vc = vc + h / 6 * (a3 + 2 * b3 + 2 * c3 + d3)
            u = 0.0 if self.lp else xc
            q2 = np.minimum(np.maximum(q2, N_MIN - u), N_MAX - u)   # the OTA runs out of swing: end of the wind-up
            q1 = np.minimum(np.maximum(q1, N_MIN), N_MAX)
        self.q1, self.q2, self.vc = q1, q2, vc
        return (out, o1) if probe else out


# ================================================================ C. the recipe for the C code, 88.2 kHz
TAB_N, TAB_MAX = 512, 3.2
FC_TOP = 24000.0                       # highest cutoff handed to tan()


def make_table(r31t=R31T):
    """vd(|vp|): 513 points over 0..3.2 V at the + input of the resonance amplifier."""
    v = _diode_table(r31t)
    return np.interp(np.linspace(0, TAB_MAX, TAB_N + 1), _VP, v)


def tanh_r(x):
    """rational tanh (odd, 5th over 4th degree), clamped: value, and 1 - value^2 as slope. Error below 0.05 %."""
    x = np.minimum(np.maximum(x, -3.6), 3.6)
    x2 = x * x
    t = x * (945.0 + x2 * (105.0 + x2)) / (945.0 + x2 * (420.0 + 15.0 * x2))
    return t, 1.0 - t * t


class Recipe:
    def __init__(self, kind, fc, a, steps=2, r31t=R31T, r_pull=None, order=2, warm=True, tanh='rat', cal=False):
        fc, a = np.broadcast_arrays(np.atleast_1d(np.asarray(fc, float)), np.atleast_1d(np.asarray(a, float)))
        self.lp, self.steps, self.order, self.warm, self.tanh = kind == 'lp', steps, order, warm, tanh
        g = np.tan(np.pi * np.minimum(warp(fc) if cal else fc, FC_TOP) / FS)
        r = np.sqrt(K1 / K2)
        self.g1, self.g2 = (g * r, g / r) if self.lp else (g, g)
        self.__dict__.update(loads(kind, a, r_pull))
        self.kc = self.gc / FS
        i = i_of_fc(fc, kind)
        self.c1, self.c2 = bend(self.yc1, self.iq1, i), bend(self.yc2, self.iq2, i)
        self.v0 = VT * np.log(i + self.iq1 / BETA_BUF)
        self.tab = make_table(r31t)
        n = fc.size
        self.q1, self.q2, self.vc, self.xp = np.zeros(n), np.zeros(n), np.zeros(n), np.zeros(n)
        self.d1, self.d2 = np.zeros(n), np.zeros(n)

    def thump(self, fc_new):
        """cutoff moves: the first junction of each follower follows Iabc, the capacitors do not (LM13600)"""
        i, k = i_of_fc(np.asarray(fc_new, float), 'lp' if self.lp else 'hp'), self.iq1 / BETA_BUF
        v0 = VT * np.log(i + k)
        d = v0 - self.v0
        self.v0 = v0
        self.q1, self.q2 = self.q1 - d, self.q2 - d

    def follow(self, n, yc, c):
        """emitter follower: loses a little gain, bends, and cannot sink. Value and slope."""
        if self.order == 0:
            y, b = n, 1.0
        elif self.order == 1:
            y, b = c[0] * n, c[0]
        else:
            y, b = n * (c[0] + c[1] * n), c[0] + 2 * c[1] * n
        on = y > yc
        return np.where(on, y, yc), b * on

    def fb(self, w):
        vp = self.pk * w
        s = np.abs(vp) * (TAB_N / TAB_MAX)
        i = np.minimum(s, TAB_N - 1).astype(np.int64)  # last cell also serves as the extrapolation
        t0, t1 = self.tab[i], self.tab[i + 1]
        dv = t1 - t0
        v = t0 + (s - i) * dv
        return vp + np.where(vp < 0, -v, v), self.pk * (1 + dv * (TAB_N / TAB_MAX))

    def th(self, v, vs):
        if self.tanh == 'rat':
            t, s = tanh_r(v / vs)
            return vs * t, s
        t = np.tanh(v / vs)
        return vs * t, 1 - t * t

    def tick(self, x):
        xm = 0.5 * (x + self.xp)
        self.xp = x
        q1, q2, vc, g1, g2 = self.q1, self.q2, self.vc, self.g1, self.g2
        m1, m2 = (q1 + self.d1, q2 + self.d2) if self.warm else (q1, q2)
        dl = vc * self.gg
        yc2 = self.yc2 + dl
        for _ in range(self.steps):
            y2, b2 = self.follow(m2 if self.lp else m2 + xm, yc2, self.c2)
            f, fp = self.fb(y2 - vc)
            y1, b1 = self.follow(m1 + f, self.yc1, self.c1)
            i1, t1 = self.th(xm + y1 if self.lp else y1, self.vsa)
            i2, t2 = self.th(y1 - y2, VS2)
            r1 = q1 - m1 - g1 * i1
            r2 = q2 - m2 + g2 * i2
            a, e = g1 * t1 * b1, g2 * t2
            fb2 = fp * b2
            j11, j12, j21, j22 = 1 + a, a * fb2, e * b1, 1 + e * (b2 - b1 * fb2)
            det = j11 * j22 + j12 * j21
            inv = 1.0 / np.maximum(det, 0.25)
            m1 = m1 + (r1 * j22 - j12 * r2) * inv
            m2 = m2 + (j11 * r2 + j21 * r1) * inv
        self.d1, self.d2 = m1 - q1, m2 - q2
        self.q1 = np.minimum(np.maximum(2 * m1 - q1, N_MIN), N_MAX)
        self.q2 = np.minimum(np.maximum(2 * m2 - q2, N_MIN), N_MAX)
        y2, _ = self.follow(self.q2 if self.lp else self.q2 + x, yc2, self.c2)
        self.vc = vc + self.kc * (y2 - vc)
        return y2

    def run(self, x):
        out = np.empty_like(x)
        for k in range(x.shape[0]):
            out[k] = self.tick(x[k])
        return out


# ================================================================ helpers
def saw(f, amp, n, fs, top=20000.0, det=0.0):
    """band-limited falling saw, +-amp, f may be an array (one per case)"""
    f = np.atleast_1d(np.asarray(f, float))
    t = np.arange(n) / fs
    y = np.zeros((n, f.size))
    for j, fj in enumerate(f):
        for h in range(1, int(top / fj) + 1):
            y[:, j] += np.sin(2 * np.pi * fj * h * t) / h
    return y * (2 / np.pi) * amp


def tones(y, f, fs, nh):
    """amplitudes of harmonics 0..nh of f by least squares (columns = cases)"""
    t = np.arange(y.shape[0]) / fs
    c = [np.ones_like(t)]
    for h in range(1, nh + 1):
        c += [np.cos(2 * np.pi * f * h * t), np.sin(2 * np.pi * f * h * t)]
    a = np.linalg.lstsq(np.array(c).T, y, rcond=None)[0]
    return np.vstack([np.abs(a[:1]), np.hypot(a[1::2], a[2::2])])


def osc_freq(z, fs):
    out = []
    for s in z.T:
        s = s - s.mean()
        i = np.where((s[:-1] < 0) & (s[1:] >= 0))[0]
        if len(i) < 3 or np.ptp(s) < 0.02:
            out.append(np.nan)
            continue
        tt = i - s[i] / (s[i + 1] - s[i])
        out.append((len(tt) - 1) / (tt[-1] - tt[0]))
    return np.array(out) * np.asarray(fs)


# ================================================================ linear response of the drawn circuit
def slopes(kind, fc, a):
    """rest gains of the two followers"""
    d, i = loads(kind, a), i_of_fc(fc, kind)
    return bend(d['yc1'], d['iq1'], i)[0], bend(d['yc2'], d['iq2'], i)[0]


def H_lin(kind, fc, a, f, r31t=R31T, gbw=3e6, ideal=False):
    """small-signal gain at node 14 (hp) or 18 (lp), one array f per call; resonance amplifier with its bandwidth"""
    s = 2j * np.pi * np.asarray(f, float)
    pk, rch = pot(a)
    b1, b2 = (1.0, 1.0) if ideal else slopes(kind, fc, a)
    k = K1 if kind == 'lp' else K2
    w0 = 2 * np.pi * fc
    w1, w2 = (w0 * np.sqrt(K1 / K2), w0 * np.sqrt(K2 / K1)) if kind == 'lp' else (w0, w0)
    g0 = 1 + R30 / r31t
    gac = 1 / (R_VCA if kind == 'lp' else R10K + 213) + 1 / rch
    fb = pk * g0 / (1 + s * g0 / (2 * np.pi * gbw)) * s / (s + gac / C_CPL)
    A1 = b1 * fb / (1 + b1 * w1 / s)                   # y1 per y2
    A2 = (b2 * w2 / s) / (1 + b2 * w2 / s)             # y2 per y1
    if kind == 'lp':
        return A2 * (-(b1 * w1 / s) / (1 + b1 * w1 / s)) / (1 - A1 * A2)
    return b2 / (1 + b2 * w2 / s) / (1 - A1 * A2)


def threshold(kind, fc, r31t=R31T, gbw=3e6):
    """PEAK travel where the loop starts to sing, and the frequency there"""
    r = np.geomspace(0.8, 1.2, 4001)
    lo, hi = 0.0, 1.0
    def L(a):                                          # the loop's return at each frequency
        s = 2j * np.pi * fc * r
        pk, rch = pot(a)
        b1, b2 = slopes(kind, fc, a)
        w0 = 2 * np.pi * fc
        w1, w2 = (w0 * np.sqrt(K1 / K2), w0 * np.sqrt(K2 / K1)) if kind == 'lp' else (w0, w0)
        g0 = 1 + R30 / r31t
        gac = 1 / (R_VCA if kind == 'lp' else R10K + 213) + 1 / rch
        fb = pk * g0 / (1 + s * g0 / (2 * np.pi * gbw)) * s / (s + gac / C_CPL)
        v = b1 * fb / (1 + b1 * w1 / s) * (b2 * w2 / s) / (1 + b2 * w2 / s)
        i = np.argmin(np.abs(v.imag))
        return v.real[i], r[i]
    if L(1.0)[0] < 1:
        return np.nan, np.nan
    for _ in range(30):
        m = 0.5 * (lo + hi)
        if L(m)[0] > 1:
            hi = m
        else:
            lo = m
    return hi, L(hi)[1] * fc


def warp(fc):
    """cutoff handed to tan(): bandwidth of the resonance amplifier, and the pull of the bilinear map on a large
    oscillation that sits 1.2 semitone under the pole. 0.2 cent at 1 kHz, 11 at 4 kHz, 35 at 10 kHz."""
    return fc * (1 - fc / 830e3 - 0.0081 * (fc / 1e4) ** 2)


def P(*a):
    print(*a)


def cents(a, b):
    return 1200 * np.log2(a / b)


# ================================================================ D. the numbers
def find_adj():
    """FC ADJ travel that makes the low-pass sing at 500 Hz with the knob at 5 and PEAK at 10 (service manual p. 10)"""
    lo, hi = 0.0, 1.0
    for _ in range(40):
        m = 0.5 * (lo + hi)
        if fc_of_i(expo(cv_node(.5, adj=m)))[0] < 500 * 2 ** (124 / 1200):
            lo = m
        else:
            hi = m
    return m


def grp_cv():
    P("\n== CV: volts at the base node -> Iabc -> cutoff (quiet filter; it sings 124 cents lower at PEAK 10) ==")
    adj = find_adj()
    P("V1 cutoff with every trimmer in the middle, knob 5: %.0f Hz; 500 Hz when singing needs FC ADJ at %.3f of its travel" % (fc_of_i(expo(cv_node(.5)))[0], adj))
    k = np.linspace(0, 1, 11)
    f = np.array([fc_of_i(expo(cv_node(c, adj=adj)))[0] for c in k])
    P("V2 knob 0..10, Hz: " + " ".join("%.0f" % v for v in f))
    P("   Aphex today    : " + " ".join("%.0f" % (20 * 900 ** c) for c in k))
    P("   difference, semitones (circuit - Aphex): " + " ".join("%+.1f" % (cents(a, 20 * 900 ** c) / 100) for a, c in zip(f, k)))
    d = (cv_node(.5, v_eg=1, a_eg=1.) - cv_node(.5)) / (VT * np.log(2))
    P("V3 ideal law: %.3f octaves per volt at EG2 or T.EXT with the pot at 10; cutoff knob +-%.2f octaves" % (d, (cv_node(1.) - cv_node(.5)) / (VT * np.log(2))))
    for nm, a in (("linear travel", np.array([.1, .25, .5, .75, 1.])),):
        w = np.where(a <= .6, a / 3, .2 + 2 * (a - .6))
        P("V4 EG2 pot (audio taper) at travel " + str(a) + ": octaves for 5 V " + " ".join("%.2f" % ((cv_node(.5, v_eg=5, a_eg=x) - cv_node(.5)) / (VT * np.log(2))) for x in w))
    lo, hi = expo(-.5)[0], expo(.5)[0]
    P("V5 floor %.2f uA = %.1f Hz (R37 alone); ceiling %.0f uA = %.1f kHz with R36 8.2k, %.1f kHz with 3.2k" % (lo * 1e6, fc_of_i(lo), hi * 1e6, fc_of_i(hi) / 1e3, fc_of_i(expo(.5, 3.2e3)[0]) / 1e3))
    v = np.array([0, .05, .08, .1, .12, .14, .16])
    a, b = fc_of_i(expo(v)), fc_of_i(expo(v, 3.2e3))
    P("V6 base node 0 50 80 100 120 140 160 mV: " + " ".join("%.0f" % x for x in a) + " Hz; ideal exponential " + " ".join("%.0f" % x for x in a[0] * 2 ** (v / VT / np.log(2))) + "; R36 3.2k " + " ".join("%.0f" % x for x in b))
    P("V7 temperature +10 K, cents, knob 1 3 5 7 9: " + " ".join("%+.0f" % cents(fc_of_i(expo(cv_node(c, adj=adj), vt=VT * 1.0336), vt=VT * 1.0336)[0], fc_of_i(expo(cv_node(c, adj=adj)))[0]) for c in (.1, .3, .5, .7, .9)))
    rng = np.random.default_rng(3)
    r = 1 + rng.uniform(-.05, .05, (4000, 3))          # 5 % resistors: 270k, 2.2k, 47k; FC ADJ set at knob 5
    scale = r[:, 1] / r[:, 0]
    P("V8 unit to unit after FC ADJ, 5 %% resistors: %.0f cents rms at knob 2 and 8; EG and MG depth %.1f %% rms" % (np.std(scale) * 1200 * abs(cv_node(.8)) / (VT * np.log(2)), 100 * np.std(r[:, 1] / r[:, 2])))
    g3 = 1 / 47e3 + 1e-6 + 1 / 2.2e3                   # the study's figure 23: 47k, 1M and 2.2k only
    v = np.linspace(-.2, .05, 2501)
    v0 = v[np.argmin(np.abs(fc_of_i(expo(v)) - 100))]
    P("V9 the study's fig. 23 (SPICE, 2N3906), 100 Hz plus 2.5 V into 47k: %.0f Hz here, 4400 there" % fc_of_i(expo(v0 + 2.5 / 47e3 / g3))[0])
    f = np.array([500., 1000, 5000, 10000])
    tau = 1e-9 * VT / (15 / R35) * (1 + R33 * (15 / R35 + 2 * i_of_fc(f)) / VT)
    P("V10 lag of the converter (C6, R33) at fc 500 1k 5k 10k: " + " ".join("%.0f" % (1e6 * x) for x in tau) + " us; slew upward %.0f kHz of cutoff per ms" % (fc_of_i(15 / R35 / 1e-9 / R33 / 2 * 1e-3) / 1e3))


def grp_ac():
    P("\n== AC: small signals (linear, op-amp 3 MHz) ==")
    P("A1 PEAK pot 0 1 2 .. 10, loop gain K: " + " ".join("%.2f" % (pot(x)[0] * (1 + R30 / R31T)) for x in np.linspace(0, 1, 11)) + "   (Aphex today: " + " ".join("%.2f" % (1.99 * x ** .5 + max(0, x - .95) * 2.2) for x in np.linspace(0, 1, 11)) + ")")
    for k in ('lp', 'hp'):
        P("A2 %s sings from PEAK %.2f; from %.2f / %.2f / never with the trimmer at 0 / 1.45k / 2.2k (R31 + VR2 = 2.2k, 3.65k, 4.4k)" % (k, 10 * threshold(k, 1000.)[0], 10 * threshold(k, 1000., 2.2e3)[0], 10 * threshold(k, 1000., 3.65e3)[0]))
        P("A3 %s pitch where it starts, cents from the pole, 100 1k 5k 10k: " % k + " ".join("%+.0f" % cents(threshold(k, f)[1], f) for f in (100., 1e3, 5e3, 1e4)) + "; without the 4558's lag " + " ".join("%+.0f" % cents(threshold(k, f, gbw=1e12)[1], f) for f in (100., 1e3, 5e3, 1e4)))
        r = np.geomspace(.05, 20, 4001)
        P("A4 %s peak gain dB at (ratio to fc), PEAK 0 2.5 5 7 8.5" % k)
        for fc in (50, 100, 250, 500, 1000, 2500, 5000, 10000.):
            o = []
            for a in (0, .25, .5, .7, .85):
                h = np.abs(H_lin(k, fc, a, fc * r))
                i = np.argmax(h)
                o.append("%5.1f (%.2f)" % (20 * np.log10(h[i]), r[i]) if a else "%5.1f at fc" % (20 * np.log10(np.abs(H_lin(k, fc, a, np.array([fc]))[0]))))
            P("   %6d  " % fc + "  ".join(o))
    fc = np.repeat([300, 1000, 5000, 10000.], 3)
    a = np.tile([0, .5, .8], 4)
    n = 4096
    for k in ('lp', 'hp'):
        x = np.zeros((n, 12))
        x[0] = 1e-4
        Y = np.abs(np.fft.rfft(Recipe(k, fc, a).run(x), axis=0)) / 1e-4
        fr = np.fft.rfftfreq(n, 1 / FS)
        m = (fr > 40) & (fr < 16000)
        t = lambda f: FS / np.pi * np.tan(np.pi * f / FS)
        e1 = []
        for j in range(12):
            h = np.abs(H_lin(k, t(fc[j]), a[j], t(fr[m]), gbw=1e12))
            e1.append(np.abs(20 * np.log10(Y[m, j] / h))[h > 0.01 * h.max()].max())
        e2 = [np.abs(20 * np.log10(Y[m, j] / np.abs(H_lin(k, fc[j], a[j], fr[m], gbw=1e12))))[fr[m] < min(1.5 * fc[j], 16000)].max() for j in range(12)]
        P("A5 %s recipe against the circuit: worst %.3f dB on the warped axis (down to -40 dB); on the plain axis below 1.5 fc, fc 300 1k 5k 10k: " % (k, max(e1)) + " ".join("%.2f" % max(e2[3 * j:3 * j + 3]) for j in range(4)) + " dB")


def grp_osc():
    P("\n== Self-oscillation: circuit (RK4, 40 steps per cycle, no op-amp lag) against recipe (88.2 kHz) ==")
    F, A = np.array([500., 1000, 2000, 4000, 7000, 10000, 14000]), np.array([.9, .95, 1.])
    fc, a = [v.ravel() for v in np.meshgrid(F, A, indexing='ij')]
    st = np.tile([.72, .9, 1.01], F.size)
    for k in ('lp', 'hp'):
        D = Device(k, i_of_fc(fc, k), a)
        D.q2 = st.copy()
        y, y1 = D.run(np.zeros((2 * 40 * 70 + 1, fc.size)), fc * 40, probe=True)
        z = y[-40 * 20:]
        f = cents(osc_freq(z, fc * 40), fc)
        h = tones_period(z[:, :], 40)
        o = []
        for cal, stp in ((False, 2), (True, 2), (False, 1)):
            R = Recipe(k, fc, a, cal=cal, steps=stp)
            R.q2 = st.copy()
            yr = R.run(np.zeros((6600, fc.size)))[-4400:]
            o += [cents(osc_freq(yr, FS), fc), yr.max(0)]
        lag = cents(1 / (1 + 2 * fc / 2 * 4.03 * .9 / 3e6), 1)
        P("S1 %s   fc PEAK | circuit: cents  +V    -V    y1 V  H2 dB H3 dB | recipe cents, V | with warp(): cents, wanted | one step: cents, V" % k)
        for j in range(fc.size):
            P("   %6d %4.1f | %7.1f %6.3f %6.3f %5.2f %5.0f %5.0f | %7.1f %5.3f | %7.1f %7.1f | %7.1f %5.3f" % (fc[j], 10 * a[j], f[j], z[:, j].max(), z[:, j].min(), y1[-800:, j].max(), h[1, j], h[2, j], o[0][j], o[1][j], o[2][j], f[j] + lag[j], o[4][j], o[5][j]))


def tones_period(z, per):
    """harmonics 1..5 in dB re the first, of an oscillation near `per` samples a cycle (refined by its own zero crossings)"""
    f = osc_freq(z, 1.0)
    out = np.zeros((5, z.shape[1]))
    for j in range(z.shape[1]):
        if np.isfinite(f[j]):
            t = tones(z[:, j:j + 1], f[j], 1.0, 5)[1:, 0]
            out[:, j] = 20 * np.log10(t / t[0] + 1e-9)
    return out


def grp_drive():
    P("\n== Sines through the circuit, fc 1 kHz: gain change against 10 mV, H2, H3, DC ==")
    A = [.5, .93, 1.87, 3., 6.]
    for k, ratios in (('lp', (.1, .5, 1.)), ('hp', (10., 2., 1.))):
        for a in (0., .5, .85):
            cs = [(r, v) for r in ratios for v in [.01] + A]
            r, v = np.array(cs).T
            fs = 48000. if k == 'lp' else 240000.
            per = 480 if k == 'lp' else 240
            n = per * (6 if k == 'lp' else 12)
            t = np.arange(2 * n + 1)[:, None] / (2 * fs)
            y = Device(k, np.full(r.size, i_of_fc(1000., k)), np.full(r.size, a)).run(v * np.sin(2 * np.pi * 1000 * r * t), fs)[-2 * per:]
            Y = np.fft.rfft(y, axis=0) / per
            for q, rr in enumerate(ratios):
                b = int(round(2 * per * rr * 1000 / fs))
                js = range(q * 6, q * 6 + 6)
                g = [np.abs(Y[b, j]) / v[j] for j in js]
                P("D1 %s PEAK %.1f f/fc %-4g: " % (k, 10 * a, rr) + "; ".join("%.2f V %+.2f dB H2 %.0f H3 %.0f DC %+.2f" % (v[j], 20 * np.log10(g[i] / g[0]), 20 * np.log10(np.abs(Y[2 * b, j] / Y[b, j]) + 1e-9), 20 * np.log10(np.abs(Y[3 * b, j] / Y[b, j]) + 1e-9), Y[0, j].real / 2) for i, j in enumerate(js) if i))
    r = np.array([.93, 1.87, 3.])
    t = np.arange(2 * 2400 + 1)[:, None] / 480000.
    for nm, rp in (("4.7k", 4.7e3), ("47k", 47e3)):
        D = Device('hp', np.full(3, i_of_fc(30., 'hp')), np.zeros(3), r_pull=(4.7e3, rp))
        y = D.run(r * np.sin(2 * np.pi * 1000 * t), 240000.)[-480:]
        Y = np.abs(np.fft.rfft(y, axis=0))
        P("D2 high-pass wide open, R9 = %s: sink limit %.2f V; 1 kHz sine of .93 1.87 3 V: H2 " % (nm, D.yc2[0]) + " ".join("%.0f" % (20 * np.log10(Y[4, j] / Y[2, j])) for j in range(3)) + " dB")


def grp_err():
    P("\n== Recipe against circuit: 110 Hz saws in the polarity of node 13 (0.93 V one VCO, 1.87 V two, 6 V driven) ==")
    per, os_ = 800, 2
    f0 = FS / per
    base = -saw(f0, 1.0, per * os_ * 2, FS * os_ * 2)[:, 0]
    for k, FC, AA, VV, np_ in (('lp', (120, 300, 1000, 3000, 8000), (0, .5, .8, 1.), (.93, 1.87, 6.), 5), ('hp', (120, 1000, 5000), (0, .5, .8, 1.), (.93, 1.87, 6.), 4)):
        cs = [(f, a, v) for f in FC for a in AA for v in VV]
        fc, a, v = np.array(cs).T
        x = np.concatenate([np.tile(base, np_), base[:1]])[:, None] * v
        D = Device(k, i_of_fc(fc, k), a)
        y = D.run(x, FS * os_)[::os_]
        xr = x[::2 * os_][:per * np_]
        r2, r1 = Recipe(k, fc, a).run(xr), Recipe(k, fc, a, steps=1).run(xr)
        u, w, w1 = y[-2 * per:], r2[-2 * per:], r1[-2 * per:]
        P("E1 %s   fc PEAK  in | out max   min | error rms dB, worst third-octave dB | one step" % k)
        for j, c in enumerate(cs):
            rms = lambda q: 20 * np.log10(np.std(q[:, j] - u[:, j]) / np.std(u[:, j]))
            P("   %6d %4.1f %4.2f | %6.2f %6.2f | %6.1f %5.2f | %6.1f %5.2f" % (c[0], 10 * c[1], c[2], u[:, j].max(), u[:, j].min(), rms(w), third(w[:, j], u[:, j]), rms(w1), third(w1[:, j], u[:, j])))


def third(a, b):
    """largest difference of third-octave levels, 100 Hz to 16 kHz, bands within 40 dB of the loudest"""
    n = a.size
    fr, w = np.fft.rfftfreq(n, 1 / FS), np.hanning(n)
    pa, pb = np.abs(np.fft.rfft(a * w)) ** 2, np.abs(np.fft.rfft(b * w)) ** 2
    ed = 90 * 2 ** (np.arange(23) / 3)
    la, lb = [np.array([10 * np.log10(p[(fr >= l) & (fr < h)].sum() + 1e-12) for l, h in zip(ed[:-1], ed[1:])]) for p in (pa, pb)]
    return np.where(lb > lb.max() - 40, np.abs(la - lb), 0).max()


def grp_alias():
    P("\n== Aliasing of the recipe: 4.98 kHz sine, fc 10 kHz ==")
    n = 4410
    f = 249 * FS / n
    cs = [(k, a, v) for k in ('lp', 'hp') for a in (0., .85) for v in (.93, 1.87, 6.)]
    for k in ('lp', 'hp'):
        c = [q for q in cs if q[0] == k]
        v = np.array([q[2] for q in c])
        y = Recipe(k, 10000., np.array([q[1] for q in c])).run(v * np.sin(2 * np.pi * f * np.arange(n + 600) / FS)[:, None])[600:]
        Y = np.abs(np.fft.rfft(y, axis=0))
        fr = np.arange(Y.shape[0]) * FS / n
        idx = np.arange(Y.shape[0])
        bad = (idx % 249 != 0) & (fr < 18000) & (fr > 30)
        P("L1 %s PEAK/in: " % k + "; ".join("%.1f/%.2f V %.0f dB" % (10 * q[1], q[2], 20 * np.log10(Y[bad, j].max() / Y[249, j])) for j, q in enumerate(c)))


def grp_misc():
    P("\n== Thump, wind-up, noise, notch, tolerances ==")
    # thump: Iabc steps, input grounded; the first junction of each follower shifts by VT ln
    for f1, f2 in ((100., 3000.), (3000., 100.), (300., 1200.)):
        o = []
        for k in ('lp', 'hp'):
            i1, i2 = i_of_fc(f1, k), i_of_fc(f2, k)
            D = Device(k, np.full(2, i2), np.array([.3, .8]))
            e1, e2 = D.iq1 / BETA_BUF, D.iq2 / BETA_BUF
            D.q1 = D.q1 - VT * np.log((i2 + e1) / (i1 + e1))
            D.q2 = D.q2 - VT * np.log((i2 + e2) / (i1 + e2))
            y = D.run(np.zeros((2 * 1200 + 1, 2)), 200e3)
            R = Recipe(k, np.full(2, f2), np.array([.3, .8]))
            R.v0 = VT * np.log(i1 + e1)
            R.thump(f2)
            z = R.run(np.zeros((500, 2)))
            pk = lambda u: 1e3 * u[np.argmax(np.abs(u), axis=0), [0, 1]]
            o.append("%s %+.0f mV at PEAK 3, %+.0f at PEAK 8 (recipe %+.0f, %+.0f)" % (k, *pk(y), *pk(z)))
        P("M1 cutoff steps from %d to %d Hz, no signal: " % (f1, f2) + "; ".join(o))
    # wind-up: square input, fc 1 kHz
    t = np.arange(2 * 4800 + 1) / 960e3
    sq = np.sign(np.sin(2 * np.pi * 200 * t + 1e-9))[:, None] * np.array([1., 2.5, 4., 8.])
    D = Device('lp', np.full(4, i_of_fc(1000.)), np.zeros(4))
    y = D.run(sq, 480e3)
    s = y[-2400:]
    z = Recipe('lp', np.full(4, 1000.), np.zeros(4)).run(np.sign(np.sin(2 * np.pi * 200 * np.arange(882) / FS + 1e-9))[:, None] * np.array([1., 2.5, 4., 8.]))[-441:]
    o = []
    for j, v in enumerate((1., 2.5, 4., 8.)):
        o.append("%.1f V: %.2f ms (recipe %.2f)" % (v, np.argmax(s[1200:, j] > 0) / 480., np.argmax(z[221:, j] > 0) / 88.2))
    P("M2 200 Hz square, fc 1 kHz: time for the output to climb back through 0 after the input lets go: " + ", ".join(o))
    # noise
    q, kT = 1.602e-19, 4.14e-21
    f = np.geomspace(20, 20000, 4000)
    for fc in (100., 1000., 10000.):
        i = i_of_fc(fc)
        en = np.sqrt(4 * q * i / (i / (2 * VT)) ** 2 + 4 * kT * 440) / K2     # pair and mirror shot noise, two 220 ohm, seen from the 10k side
        n = [en * np.sqrt(np.trapezoid(2 * np.abs(H_lin('lp', fc, a, f)) ** 2, f)) for a in (0., .7)]
        P("M3 low-pass noise, fc %d Hz: %.0f uV rms at PEAK 0, %.0f at PEAK 7 (one VCO saw is 540 mV rms: %.0f dB)" % (fc, 1e6 * n[0], 1e6 * n[1], 20 * np.log10(n[0] / .54)))
    # parallel sum
    r = np.geomspace(.02, 50, 4000)
    for sp in (1., 4., 16.):
        o = []
        for a in (0., .5):
            lp, hp = H_lin('lp', 1000 / np.sqrt(sp), a, 1000 * r), H_lin('hp', 1000 * np.sqrt(sp), a, 1000 * r)
            for nm, h in (("node 14 + node 18", hp + lp), ("node 14 - node 18", hp - lp)):
                d = 20 * np.log10(np.abs(h))
                o.append("%s PEAK %.0f: %.1f dB at %.0f Hz" % (nm, 10 * a, d.min(), 1000 * r[np.argmin(d)]))
        P("M4 parallel, cutoffs %gx apart: " % sp + "; ".join(o))
    # trimmer and diodes
    o = []
    for nm, kw in (("VR2 low 2.2k", dict(r31t=2.2e3)), ("drawn", {}), ("R31+VR2 3.65k", dict(r31t=3.65e3))):
        D = Device('lp', np.full(1, i_of_fc(1000.)), np.ones(1), **kw)
        D.q2 += .9
        z = D.run(np.zeros((2 * 40 * 60 + 1, 1)), 40000.)[-800:]
        o.append("%s %.2f / %.2f V %+.0f cents" % (nm, z.max(), z.min(), cents(osc_freq(z, 40000.)[0], 1000.)))
    P("M5 singing at PEAK 10, trimmer: " + "; ".join(o))
    vd = make_table()
    P("M6 table vd at vp = .1 .2 .3 .4 .5 .7 1 2 3.2 V: " + " ".join("%.4f" % vd[int(round(v * 160))] for v in (.1, .2, .3, .4, .5, .7, 1, 2, 3.2)))


if __name__ == '__main__':
    G = dict(cv=grp_cv, ac=grp_ac, osc=grp_osc, drive=grp_drive, err=grp_err, alias=grp_alias, misc=grp_misc)
    for g in (sys.argv[1:] or G):
        t0 = time.time()
        G[g]()
        P("[%s: %.1f s]" % (g, time.time() - t0))
