"""filter_k35_sim.py - the KORG35 filters of the MS-20 (high-pass, low-pass) and of the MS-10. Filliformes, MIT.

Reference numbers for docs/circuits/filter_k35.md. Run alone: python -I filter_k35_sim.py  (numpy only, 60 to 80 s)

1  Full: every resistor, capacitor, transistor, JFET, diode and op-amp of the drawing, 17 nodes, trapezoid + Newton.
2  law(): pin 1 volts -> cutoff, from the current split between Q1, Q2 and Q3.
3  tick(): the recipe of the doc, line by line, in float32 at 88.2 kHz.
4  the two compared, then the acceptance numbers.
Constants that nobody has measured on a real chip: BR (reverse gain of the 2SC1623), the junction capacitances, the GBW of the 4558.
"""
import math, time
import numpy as np

VT, BF, BR = 0.02585, 206.7, 4.21                      # 2SC1623: Stinchcombe's model
ISD, ND = 2.52e-9, 1.752                               # 1S1555, taken as 1N4148
GBW, SLEW = 3e6, 1e6                                   # 4558
CBC, CBE = 4e-12, 10e-12                               # junction capacitances, [unsure]
R_IN = {'hp': 20e3, 'lp': 2.2e3, 'ms10': 12e3}         # R100, R108, R57, each into 47 ohm
R_LOAD = {'hp': 2247., 'lp': 8420., 'ms10': 3520.}     # what hangs on node 14 / 18 / 10
KINDS = ('hp', 'lp', 'ms10')

# ------------------------------------------------------------------ 1. the full circuit
class Full:
    N = ['IN', 'P3', 'X', 'P2', 'B', 'N4', 'N5', 'D', 'S', 'P7', 'M', 'O', 'CR', 'N14', 'W', 'F', 'VN']
    def __init__(s, cases, br=BR, cj=0.0, temp=1.0, **over):
        """cases: list of (kind, volts at pin 1, PEAK travel 0..1). cj scales the junction capacitances, one number or one per case."""
        p = dict(R99=270e3, R101=4.7e3, C16=10e-6, C14=33e-6, C15=1e-9, C26=3.3e-9, C27=1e-9, R106=5.6e3, R107=220., gbw=GBW, isd=ISD); p.update(over)
        s.n = n = len(s.N); s.ix = ix = {k: i for i, k in enumerate(s.N)}; s.K = K = len(cases)
        s.br, s.vt, s.nvd, s.isd, s.gbw = br, VT*temp, ND*VT*temp, p['isd'], p['gbw']
        s.G, s.C, s.b0, s.x = np.zeros((K, n, n)), np.zeros((K, n, n)), np.zeros((K, n)), np.zeros((K, n))
        s.rin = np.array([R_IN[c[0]] for c in cases]); s.v1 = np.array([c[1] for c in cases], float); s.pk = np.array([c[2] for c in cases], float)
        for k, (kind, v1, pk) in enumerate(cases):
            G, C, b = s.G[k], s.C[k], s.b0[k]
            def two(A, a, d, g):
                a, d = ix.get(a, -1), ix.get(d, -1)
                if a >= 0: A[a, a] += g
                if d >= 0: A[d, d] += g
                if a >= 0 and d >= 0: A[a, d] -= g; A[d, a] -= g
            r = lambda a, d, R: two(G, a, d, 1/R)
            c = lambda a, d, F: two(C, a, d, F)
            def rail(a, V, R): r(a, '0', R); b[ix[a]] += V/R
            r('IN', '0', 47.); r('IN', '0', R_IN[kind])
            if kind == 'hp': r('P3', '0', .1); c('N5', 'IN', p['C15'])          # pin 3 grounded, signal under the second capacitor
            else: r('P3', 'IN', .1); c('N5', '0', p['C15'])
            rail('X', v1, 47e3); r('X', 'P2', 680.); r('P2', '0', 220.); r('P2', 'VN', 15e3)
            if kind == 'ms10': rail('VN', -15., 1e3); c('VN', '0', 10e-6)
            else: rail('VN', -15., 940.); c('VN', '0', 110e-6)                  # R110, C25 shared by two equal chips
            rail('B', 15., 470e3); rail('D', 15., 10e3); r('S', 'VN', 10e3); r('S', 'P7', 820.)
            r('M', 'O', p['R99']); c('M', 'CR', p['C16']); r('CR', '0', p['R101']); c('O', 'N14', p['C14']); r('N14', '0', R_LOAD[kind])
            r('N14', 'W', max((1 - pk)*1e4, .1)); r('N14', 'W', 2.2e3); r('W', '0', max(pk*1e4, .1))
            r('W', 'F', p['R106']); c('W', 'F', p['C27']); r('F', '0', p['R107']); c('N4', 'F', p['C26'])
            j = cj if np.isscalar(cj) else cj[k]
            c('B', 'X', j*CBC); c('B', 'P3', j*CBC); c('B', 'N4', j*(CBC + CBE)); c('B', 'N5', j*CBE)
            o = ix['O']; G[o, :] = 0; C[o, :] = 0; C[o, o] = 1e-6              # the op-amp output is an integrator, not a node with loads
            G += 1e-13*np.eye(n)
        for k, v in dict(X=-.17, B=.4, D=14.4, S=1., P7=2.2, M=2.2, O=2.2, VN=-12.8).items(): s.x[:, ix[k]] = v
        for _ in range(400):                                                   # operating point
            I, J = s.dev(s.x); R = np.einsum('kij,kj->ki', s.G, s.x) + I - s.b0
            dx = np.linalg.solve(s.G + J + 1e-15*np.eye(n), R[..., None])[..., 0]
            s.x -= dx*np.minimum(1, .05/np.maximum(np.abs(dx[:, [ix['B'], ix['D'], ix['M'], ix['O']]]).max(1), 1e-12))[:, None]
            if np.abs(dx).max() < 1e-10: break
        s.h = np.zeros_like(s.x)
    def dev(s, x):
        """currents leaving each node through the devices, and their slopes"""
        i, vt, br = s.ix, s.vt, s.br; I, J = np.zeros((s.K, s.n)), np.zeros((s.K, s.n, s.n)); e = lambda v: np.exp(np.minimum(v, 60.))
        B, Is = i['B'], 1e-14
        k = 1/br + 1/(BF + 1); ec = e((x[:, B] - x[:, i['X']])/vt); c, g = k*Is*(ec - 1), k*Is*ec/vt; X = i['X']            # Q1, emitter open
        I[:, B] += c; I[:, X] -= c; J[:, B, B] += g; J[:, B, X] -= g; J[:, X, B] -= g; J[:, X, X] += g
        for C, E in ((i['P3'], i['N4']), (i['N4'], i['N5'])):                                                               # Q2, Q3: Ebers-Moll, transport form
            ee, ec = Is*e((x[:, B] - x[:, E])/vt), Is*e((x[:, B] - x[:, C])/vt); a = 1 + 1/br
            ic, ib = ee - ec*a + Is/br, ee/BF + ec/br - Is/BF - Is/br
            I[:, C] += ic; I[:, B] += ib; I[:, E] -= ic + ib
            for n, de, dc in ((C, ee, -ec*a), (B, ee/BF, ec/br), (E, -ee*(1 + 1/BF), ec)):
                J[:, n, B] += (de + dc)/vt; J[:, n, E] -= de/vt; J[:, n, C] -= dc/vt
        u = np.maximum(1 + x[:, i['N5']] - x[:, i['S']], 0); idr, gm = 3e-3*u*u, 6e-3*u                                     # JFET: 3 mA, -1 V. Any other gives the same gain
        for n, sg in ((i['D'], 1), (i['S'], -1)): I[:, n] += sg*idr; J[:, n, i['N5']] += sg*gm; J[:, n, i['S']] -= sg*gm
        ip = 1e-14*np.exp(np.minimum((15 - x[:, i['D']])/vt, 45)); P, D = i['P7'], i['D']                                   # 2SA812
        I[:, P] -= ip; J[:, P, D] += ip/vt; I[:, D] -= ip/200; J[:, D, D] += ip/vt/200
        M, O = i['M'], i['O']; a = np.exp(np.clip((x[:, M] - x[:, O])/s.nvd, -60, 60)); g = s.isd*(a + 1/a)/s.nvd           # D9, D10
        I[:, M] += s.isd*(a - 1/a); J[:, M, M] += g; J[:, M, O] -= g
        w = 2*math.pi*s.gbw; th = np.tanh(w*(x[:, P] - x[:, M])/SLEW); g = 1e-6*w*(1 - th*th)                               # 4558: gain-bandwidth and slew rate
        I[:, O] -= 1e-6*SLEW*th; J[:, O, P] -= g; J[:, O, M] += g
        return I, J
    def ac(s, f, out='N14'):
        A = s.G + s.dev(s.x)[1]; H = np.empty((s.K, len(f)), complex); b = np.zeros((s.K, s.n, 1), complex); b[:, s.ix['IN'], 0] = 1/s.rin
        for j, q in enumerate(f): H[:, j] = np.linalg.solve(A + 2j*math.pi*q*s.C, b)[:, s.ix[out], 0]
        return H
    def pole(s):
        """(frequency, damping) of the resonant pair of each case. Eigenvalues of the pencil (A, C) through 1/s."""
        A = s.G + s.dev(s.x)[1]; out = []
        for k in range(s.K):
            m = np.linalg.eigvals(-np.linalg.solve(A[k], s.C[k])); p = 1/m[np.abs(m) > 1e-9]; p = p[p.imag > 1]
            p = p[np.argmax(p.real/np.abs(p))]; out.append((abs(p)/2/math.pi, -p.real/abs(p)))
        return np.array(out)
    def run(s, vin, fs, v1=None):
        """vin, v1: (steps, cases) volts at the driving node and at pin 1. Returns node 14 / 18, (steps, cases)"""
        A, Kh, i, Y = s.G + 2*fs*s.C, 2*fs*s.C, s.ix, np.empty(vin.shape); x, h, d = s.x, s.h, 0
        for t in range(len(vin)):
            r = s.b0 + h + np.einsum('kij,kj->ki', Kh, x); r[:, i['IN']] += vin[t]/s.rin
            if v1 is not None: r[:, i['X']] += (v1[t] - s.v1)/47e3
            x0, x = x, x.copy()
            for _ in range(20):
                I, J = s.dev(x); dx = np.linalg.solve(A + J, (np.einsum('kij,kj->ki', A, x) + I - r)[..., None])[..., 0]
                m = np.abs(dx).max(1); x -= dx*np.minimum(1, .1/np.maximum(m, 1e-12))[:, None]
                if m.max() < 1e-7: break
            h = np.einsum('kij,kj->ki', Kh, x - x0) - h; Y[t] = x[:, i['N14']]
        s.x, s.h = x, h
        return Y
    def noise(s, f, en=12e-9):
        """noise density at the output, V^2/Hz (adjoint method): resistors, shot noise of the channel, JFET, op-amp"""
        A = s.G + s.dev(s.x)[1]; kT, q, i, out = 1.38e-23*300, 1.602e-19, s.ix, np.zeros((s.K, len(f)))
        for k in range(s.K):
            x, pk = s.x[k], min(max(s.pk[k], 1e-4), 1 - 1e-4); e = lambda n: 1e-14*math.exp((x[i['B']] - x[i[n]])/VT); i3, i4, i5 = e('P3'), e('N4'), e('N5')
            src = [(a, b, 4*kT/R) for a, b, R in (('IN', '0', 47.), ('F', '0', 220.), ('F', 'W', 5.6e3), ('W', '0', pk*1e4), ('W', 'N14', (1 - pk)*1e4), ('W', 'N14', 2.2e3),
                   ('S', 'P7', 820.), ('S', 'VN', 1e4), ('D', '0', 1e4), ('CR', '0', 4.7e3), ('M', 'O', 270e3))]
            src += [('P3', 'N4', 2*q*(i3 + i4)), ('N4', 'N5', 2*q*(i4 + i5)), ('B', 'N4', 2*q*i4/s.br), ('B', 'P3', 2*q*i3/s.br), ('D', 'S', 4*kT*.67*.8e-3), ('P7', '0', 2*q*1.3e-3), ('D', '0', 2*q*6e-6)]
            for j, w in enumerate(2*math.pi*np.asarray(f)):
                z = np.linalg.solve((A[k] + 1j*w*s.C[k]).T, np.eye(s.n)[i['N14']]); z = np.append(z, 0); at = lambda n: z[i.get(n, -1)]
                out[k, j] = sum(abs(at(a) - at(b))**2*S for a, b, S in src) + abs(at('O')*1e-6*2*math.pi*s.gbw)**2*en**2
        return out

# ------------------------------------------------------------------ 2. the control voltage
def pin1(knob, trim, eg=0., weg=0., mg=0., wmg=0., ms10=False):
    """volts at pin 1. knob, trim: linear pots, 0..1. eg, mg: volts on top of the two modulation pots, weg, wmg: their wiper ratios (audio law done before)"""
    def leg(R, v, w): t = (1 - w)*1e5 + 1e3; b = w*1e5; g = 1/(R + t*b/(t + b)); return v*b/(t + b)*g, g
    def bip(R, x): g = 1/(R + 1e5*x*(1 - x)); return (30*x - 15)*g, g
    L = [leg(1e5, eg, weg), leg(1e5, mg, wmg), bip(470e3, knob), bip(1e6, trim)]
    foot, gain = (1e-3, 1 + 1e5/470) if ms10 else (1e-4, 1 + 1e5/4.7e3)
    return np.clip(gain*sum(a for a, _ in L)/(foot + sum(g for _, g in L)), -13.5, 13.5)

RX = 1/(1/47e3 + 1/(680 + 220*15e3/15220))
Y4 = 1/(2 + 1/BF + 1/BR - 1/(1 + 1/BF)); Y5 = Y4/(1 + 1/BF)                    # e^(-V/VT) of the two capacitor nodes at rest
I0 = 31.006e-6                                                                 # (15 V - base) / 470k
def law(v1, ms10=False):
    """pin 1 volts -> Q (current of Q1 against Q2 and Q3), channel current Z, quiet cutoff f0, current left in Q1"""
    v1 = np.asarray(v1, float); vn = -12.795 if ms10 else -12.909
    vx = (v1/47e3 + vn*220/15220/(680 + 216.82))*RX; c1 = 1/BR + 1/(BF + 1); base = 1/BR + (1/BF + 1/BR)*Y4 + Y5/BF; i1 = np.full_like(vx, I0)
    for _ in range(60):
        q = c1*np.exp(-(vx + RX*i1)/VT); Z = I0/(q + base); i1 = .5*i1 + .5*q*Z
    f0 = Z/VT*math.sqrt(Y4*Y5*((1 + 1/BF)*(2 + 1/BF + 1/BR) - 1)/(1e-9*3.3e-9))/2/math.pi
    return BR*q, Z, f0, i1

# ------------------------------------------------------------------ 3. the recipe, float32, vectorised over cases
F = np.float32
FSE = 88200.0
GAM = math.pi*GBW/FSE
GB, BQ, CS, R4K, R5K, CR, EPS = 1.0806, 1 + 1/BF, 2 + 1/BF + 1/BR, 1 + BR/BF, BR/BF, 1/3.3, 212*3.3e-9*2*FSE
E1, TN, TR = 1 + EPS, 2048, 895.0
GB, BQ, CS, R4K, R5K, CR, EPS, E1, GAMf = [F(v) for v in (GB, BQ, CS, R4K, R5K, CR, EPS, E1, GAM)]
SX, SW = F(TN/(2*TR)*GAM*1.0806), F(TN/(2*TR))
FMAX, KC = 60e3, ([0, 8e3, 11e3, 14e3, 30e3], [.0378, .0378, .0308, .0285, .0240])

def amp_table():
    """op-amp + diode pair: O + GAM m = R, m = R101 i(d), O = d + m, d + 2 R99 Is sinh(d/nVT) = 57.4 m. In units of VT."""
    gg = (1 + GAM)*4.7/270; K = 2*270e3*ISD/VT*gg/(1 + gg); R = np.linspace(-TR, TR, TN + 1); X = np.abs(R)/(1 + gg)
    u = np.minimum(X, ND*np.log(2*X/K + 1) + 1e-12); lo, hi = np.zeros_like(X), X.copy()
    for _ in range(100):
        f = u + K*np.sinh(u/ND) - X; hi = np.where(f > 0, u, hi); lo = np.where(f > 0, lo, u); n = u - f/(1 + K/ND*np.cosh(u/ND)); u = np.where((n >= lo) & (n <= hi), n, .5*(lo + hi))
    return ((R + GAM*np.sign(R)*u)/(1 + GAM)).astype(F)
AMP = amp_table()

def cv_table(ms10, lowpass):
    """257 rows over pin 1 = -13.5 .. 13.5 V: g, ln Q, base node, cap on the feedback, DC at pin 3"""
    v = np.linspace(-13.5, 13.5, 257); _, _, f0, _ = law(v, ms10); v = np.minimum(v, np.interp(FMAX, f0, v)); Q, Z, f0, i1 = law(v, ms10)
    th = math.pi*np.minimum(f0, 40e3)/FSE; pw = 1 + (np.tan(th)/th - 1)*np.clip((24e3 - f0)/12e3, 0, 1)
    r3 = (46.8 if ms10 else 46.02) if lowpass else 0.
    return np.stack([I0*BR*.5/FSE/VT/1e-9*pw, np.log(Q), np.log(Z/1e-14), np.interp(f0, *KC), r3*(I0 - i1)/VT], 1).astype(F)
CVT = {k: cv_table(k == 'ms10', k != 'hp') for k in KINDS}

def cv(kind, v1):
    x = np.clip((v1 + 13.5)*(256/27), 0, 255.999); i = x.astype(int); f = (x - i)[..., None]; t = CVT[kind]; y = t[i]*(1 - f) + t[i + 1]*f
    y[..., 1] = np.exp(y[..., 1]); return y.astype(F)

def peak(x, kind):
    """PEAK travel -> kap, b0, b1, a1, k14"""
    up = max((1 - x)*1e4, .1); up = up*2.2e3/(up + 2.2e3); d0 = max(x*1e4, .1); dn = d0*5820/(d0 + 5820); w = dn/(up + dn)
    rth = up*d0/(up + d0); k = 2*FSE; w1 = 1/5.6e-6; w2 = w1*(5820 + rth)/(220 + rth); rn = up + dn; rl = R_LOAD[kind]
    return w*220/5820, (1 + k/w1)/(1 + k/w2), (1 - k/w1)/(1 + k/w2), (1 - k/w2)/(1 + k/w2), (rn + rl)/(rn*rl*33e-6*FSE)

def ex8(x):
    x = x*F(.125); x = F(1) + x*(F(1) + x*(F(.5) + x*(F(.16666667) + x*F(.041666667)))); x = x*x; x = x*x; return x*x
def clp(x, l): return np.minimum(np.maximum(x, F(-l)), F(l))
def lut(R):
    x = R*SW + F(.5*TN); i = np.minimum(np.maximum(x, F(0)), F(TN - 1)).astype(np.int32); t = AMP[i]; d = AMP[i + 1] - t; return t + d*(x - i.astype(F)), d

class Recipe:
    """one voice per case; cases as in Full"""
    def __init__(s, cases):
        s.cases = cases; s.hp = np.array([c[0] == 'hp' for c in cases]); s.p = [F(v) for v in np.array([peak(c[2], c[0]) for c in cases]).T]
        s.div = np.array([47/(47 + R_IN[c[0]])/VT for c in cases], F); s.v = np.stack([cv(c[0], np.float64(c[1])) for c in cases]); vth = s.v[:, 4]
        a, b = F(-math.log(Y5)) + vth, F(-math.log(Y4)) + vth; z = np.zeros(len(cases), F)
        s.a, s.b, s.s5, s.s4, s.so, s.c16, s.c14, s.lz, s.pb = a, b, a.copy(), b.copy(), z, GB*a, GB*a, z.copy(), s.v[:, 2].copy()
    def tick(s, vin, noise=None):
        kap, b0, b1, a1, k14 = s.p; g, Q, pb, km, vth = s.v.T; u = vin*s.div
        u5 = np.where(s.hp, u, F(0)); y3 = np.where(s.hp, F(1), ex8(clp(-u - vth, 8)))
        kb = np.minimum(kap, km); kc = kb*b0
        dp = pb - s.pb; s.pb = pb; s.s5 = s.s5 + F(.010)*dp; s.s4 = s.s4 + F(.00424)*dp
        rc = s.so + GAMf*(GB*u5 - s.c16)
        if noise is not None:                                                  # three unit normals per sample
            gq = np.sqrt(g/(Q + F(1.85))); s.s5 = s.s5 + F(1.60e-4)*gq*noise[0]; s.s4 = s.s4 + CR*gq*(F(1.65e-4)*noise[1] - F(1.60e-4)*noise[0]); rc = rc + GAMf*F(1.25e-4)*noise[2]
        c0 = kc*(s.c16 - s.c14) + s.lz - EPS*s.s4; qy = Q + y3; a, b = s.a, s.b
        # pass 1
        O, d = lut(rc + GAMf*GB*a); p4 = E1*b + kc*O + c0; y5, y4 = ex8(clp(-a - u5, 8)), ex8(clp(-p4, 8))
        G5 = g/(qy + R4K*y4 + R5K*y5); G4 = CR*G5
        def solve(a, b, y5, y4, d):
            r5, r4 = a - s.s5 - G5*(BQ*y5 - y4), b - s.s4 - G4*(CS*y4 - y3 - y5); w, z = y4*(kc*SX)*d, E1*y4
            m11, m12, m21, m22 = F(1) + G5*(BQ*y5 - w), G5*z, G4*(CS*w - y5), F(1) + G4*CS*z
            det = F(1)/np.maximum(m11*m22 + m12*m21, F(.1)); return -(r5*m22 + r4*m12)*det, (r5*m21 - r4*m11)*det
        da, db = solve(a, b, y5, y4, d); a = a + clp(da, 2); b = b + clp(db, 2); again = np.abs(da) + np.abs(db) > F(.03)
        # pass 2, only where pass 1 moved
        O, d = lut(rc + GAMf*GB*a); q = clp(E1*b + kc*O + c0 - p4, 1); da = clp(da, 1)
        y4 = y4 - y4*q*(F(1) - F(.5)*q); y5 = y5 - y5*da*(F(1) - F(.5)*da)
        da, db = solve(a, b, y5, y4, d); a = np.where(again, clp(a + clp(da, 2), 12), a); b = np.where(again, clp(b + clp(db, 2), 12), b)
        # output and states
        R = rc + GAMf*GB*a; O, _ = lut(R); o = O + s.c16 - s.c14
        s.a, s.b = a, b; s.s5 = F(2)*a - s.s5; s.s4 = F(2)*b - s.s4; s.so = F(2)*O - s.so; s.c16 = s.c16 + (R - O)*F(1/(4.7e-2*FSE*GAM))
        s.lz = kb*o*b1 - a1*(kc*o + s.lz); s.c14 = s.c14 + k14*o
        return o*F(VT)
    def run(s, vin, v1=None, seed=None):
        """vin (steps, cases) at 88.2 kHz; v1 the same, read every second sample"""
        Y = np.empty(vin.shape); vin = vin.astype(F); rng = None if seed is None else np.random.default_rng(seed)
        if v1 is not None: C = np.stack([cv(c[0], v1[::2, k]) for k, c in enumerate(s.cases)], 1)
        for t in range(len(vin)):
            if v1 is not None and t % 2 == 0: s.v = C[t//2]
            Y[t] = s.tick(vin[t], None if rng is None else rng.standard_normal((3, len(s.cases))).astype(F))
        return Y

# ------------------------------------------------------------------ helpers
def saw(f0, vpp, n, fs, fmax=20e3):
    t = np.arange(n)/fs; return vpp/math.pi*sum(np.sin(2*math.pi*f0*k*t)/k for k in range(1, int(fmax/f0) + 1))
def harm(y, fs, f0, cyc, nh):
    n = int(round(cyc*fs/f0)); y = y[-n:]; w = np.hanning(n); t = np.arange(n)/fs
    return np.array([2*abs(np.sum(y*w*np.exp(-2j*math.pi*f0*k*t)))/w.sum() for k in range(1, nh + 1)])
def pitch(y, fs):
    y = y - y.mean(); i = np.where((y[:-1] < 0) & (y[1:] >= 0))[0]
    if len(i) < 4: return 0.
    z = i - y[i]/(y[i + 1] - y[i]); return fs*(len(z) - 1)/(z[-1] - z[0])
db = lambda x: 20*np.log10(np.maximum(np.abs(x), 1e-12))
fmt = lambda v, f='%7.1f': ' '.join(f % x for x in v)

def threshold(kind, v1, **kw):
    """PEAK travel (0..10) where the damping reaches zero"""
    lo, hi = .2, .98
    for _ in range(12):
        m = np.linspace(lo, hi, 5); z = Full([(kind, v1, x) for x in m], **kw).pole()[:, 1]; k = int(np.argmax(z < 0)) if (z < 0).any() else 4; lo, hi = m[max(k - 1, 0)], m[k]
        if hi - lo < 1e-3: break
    return 5*(lo + hi)

def main():
    T0 = time.time(); head = lambda s: print('\n== %s   [%.0f s]' % (s, time.time() - T0))
    head('1. operating point, pin 1 at -0.8 V')
    f = Full([(k, -.8, 0.) for k in KINDS])
    for n in ('X', 'P2', 'B', 'N4', 'N5', 'S', 'P7', 'VN'): print('  %-3s' % n, fmt(f.x[:, f.ix[n]], '%9.5f'))

    head('2. control: trim for 500 Hz at knob 5, PEAK 10 (page 10), then the whole knob')
    TRIM = {'hp': .3441, 'lp': .3453, 'ms10': .3513}
    V = lambda kind, x, **k: float(pin1(x, TRIM[kind], ms10=kind == 'ms10', **k))
    xs = np.linspace(0, 1, 11)
    for kind in KINDS: print('  %-4s pin 1' % kind, fmt([V(kind, x) for x in xs], '%7.2f'), '\n       f0   ', fmt([law(V(kind, x), kind == 'ms10')[2] for x in xs], '%7.0f'))
    a = law(V('lp', .5))[2]
    print('  octaves per volt on EG2/EXT at 10:', fmt([math.log2(law(V('lp', .5, eg=v, weg=1.))[2]/a)/v for v in (-3, -1, 1, 3, 5)], '%.3f'), ' (at -3, -1, 1, 3, 5 V)  MS-10 %.3f' % math.log2(law(V('ms10', .5, eg=1, weg=1.), True)[2]/law(V('ms10', .5), True)[2]))
    print('  an unused EG2/EXT knob moved from 0 to 5, cutoff knob at 10: %+.0f cents' % (1200*math.log2(law(V('lp', 1., weg=.5))[2]/law(V('lp', 1.))[2])))
    kn = (.1, .3, .5, .7, .8, .9, 1.)
    for kind in KINDS: print('  %-4s PEAK threshold at knob 1 3 5 7 8 9 10:' % kind, fmt([threshold(kind, V(kind, x)) for x in kn], '%.2f'))
    print('  threshold at knob 5 with BR 2, 10; C26 +10 % and C15 -10 %; the reverse:', fmt([threshold('lp', V('lp', .5), **k) for k in (dict(br=2.), dict(br=10.), dict(C26=3.63e-9, C15=.9e-9), dict(C26=2.97e-9, C15=1.1e-9))], '%.2f'))
    t = [[Full([('lp', V('lp', x), .5)], temp=q, C27=1e-15, gbw=1e8, C14=1., C16=1.).pole()[0, 0] for q in (1, 308/298)] for x in (0, .5, 1)]
    print('  drift, knob 0 5 10: %s cents per degree' % fmt([120*math.log2(b/a) for a, b in t], '%.0f'))

    head('3. small signal, full circuit: 8 cutoffs x 5 peaks. -3 dB point, then the peak: Hz, dB over the plateau (-16.85 dB high-pass, +2.1 low-pass)')
    fr = np.logspace(1, 5, 161)
    for kind in ('hp', 'lp'):
        for x in (.1, .3, .4, .5, .6, .7, .8, .9):
            H = db(Full([(kind, V(kind, x), p) for p in (0, .3, .5, .6, .7)]).ac(fr)); row = '  %s knob %.0f f0 %6.0f |' % (kind, 10*x, law(V(kind, x))[2])
            for h in H:
                pl = 2.1 if kind == 'lp' else -16.85; k = np.argmax(h); lvl = h - pl + 3
                c = fr[np.argmax(lvl > 0)] if kind == 'hp' else fr[len(fr) - 1 - np.argmax(lvl[::-1] > 0)]; row += ' %6.0f %5.0f %4.1f |' % (c, fr[k], h[k] - pl)
            print(row)
    H = db(Full([('hp', V('hp', .7), 0.), ('lp', V('lp', .7), 0.), ('ms10', V('ms10', .7), 0.)]).ac(np.array([31.25, 62.5, 125, 250, 20000.])))
    print('  slope of the high-pass below f0: %s dB per octave. Plateau: hp %.2f, lp and ms10 at 31 Hz %.2f %.2f dB' % (fmt(np.diff(H[0, :4]), '%.2f'), H[0, 4], H[1, 0], H[2, 0]))

    head('4. noise of the full circuit at node 14 / 18, 20 Hz to 20 kHz')
    fn = np.logspace(math.log10(20), math.log10(20000), 60); cs = [('lp', V('lp', x), p) for x, p in ((0, 0), (.4, 0), (.8, 0), (.4, .6), (.8, .6))]
    N = Full(cs).noise(fn); nfull = 1e6*np.sqrt((.5*(N[:, 1:] + N[:, :-1])*np.diff(fn)).sum(1)); print('  knob/peak 0/0 4/0 8/0 4/6 8/6: %s uV rms' % fmt(nfull, '%.0f'))
    y = Recipe(cs).run(np.zeros((22000, 5)), seed=1)[4000:]; s = np.abs(np.fft.rfft(y, axis=0))**2; q = np.fft.rfftfreq(len(y), 1/FSE); m = (q > 20) & (q < 20e3)
    print('  recipe with its noise terms:   %s uV rms' % fmt(1e6*np.sqrt(2*s[m].sum(0))/len(y), '%.0f'))

    head('5. full circuit at 352.8 kHz against the recipe at 88.2 kHz, 24 ms')
    fs, R, f0 = 352800, 4, 441.; n = int(.024*FSE); nn = n*R
    cs = [('hp', V('hp', .0), .0), ('hp', V('hp', .6), .6), ('hp', V('hp', .7), 1.), ('lp', V('lp', .6), .0), ('lp', V('lp', .6), .7), ('lp', V('lp', .7), 1.), ('ms10', V('ms10', .6), .7), ('lp', -4., 0.), ('hp', -4., 0.)]
    nm = ['hp knob 0, saw 10 Vpp', 'hp knob 6 peak 6, saw 10 Vpp', 'hp knob 7 peak 10, kicked', 'lp knob 6 peak 0, saw 0.5 Vpp', 'lp knob 6 peak 7, saw 0.5 Vpp', 'lp knob 7 peak 10, kicked', 'ms10 knob 6 peak 7, saw 5 Vpp', 'lp silent, pin 1 -4 to 3 V in 1 ms', 'hp silent, same sweep']
    big = np.zeros((nn, 9)); s1 = saw(f0, 1., nn, fs); big[:, 0] = 10*s1; big[:, 1] = 10*s1; big[:, 3] = .5*s1; big[:, 4] = .5*s1; big[:, 6] = 5*s1; big[:40, 2] = 2.; big[:40, 5] = .3
    ramp = np.tile([c[1] for c in cs], (nn, 1)); ramp[:, 7] = ramp[:, 8] = -4 + 7*np.clip((np.arange(nn)/fs - 2e-3)/1e-3, 0, 1)
    ref = Full(cs, cj=[0]*7 + [1, 1]).run(big, fs, ramp)[::R]; rec = Recipe(cs).run(big[::R], ramp[::R]); h = n//2
    for k, name in enumerate(nm):
        a, b = ref[:, k], rec[:, k]
        if k in (2, 5): print('  %-36s %7.1f / %7.1f Hz (%+.0f cents), max %.3f / %.3f, min %.3f / %.3f V' % (name, pitch(a[h:], FSE), pitch(b[h:], FSE), 1200*math.log2(pitch(b[h:], FSE)/pitch(a[h:], FSE)), a[h:].max(), b[h:].max(), a[h:].min(), b[h:].min()))
        elif k >= 7: print('  %-36s thump %+.1f / %+.1f mV' % (name, 1e3*(a[np.argmax(abs(a))]), 1e3*b[np.argmax(abs(b))]))
        else:
            A, B = harm(a, FSE, f0, 5, 30), harm(b, FSE, f0, 5, 30); j = A > A.max()*1e-3
            print('  %-36s rms %.3f V, H2..H5 %s dB, difference %.1f dB, harmonics within %.2f dB (rms %.2f)' % (name, a[h:].std(), fmt(db(A[1:5]/A[0]), '%.1f'), db((a - b)[h:].std()/a[h:].std()), abs(db(B[j]/A[j])).max(), np.sqrt((db(B[j]/A[j])**2).mean())))

    head('6. acceptance numbers, from the recipe')
    n = int(.24*FSE); z = np.zeros((n, 8)); z[:5] = 1.
    cs = [('hp', V('hp', .5), 1.), ('lp', V('lp', .5), 1.), ('ms10', V('ms10', .5), 1.), ('lp', V('lp', .3), 1.), ('lp', V('lp', .5), .8), ('lp', V('lp', .7), 1.), ('lp', V('lp', .8), .8), ('lp', V('lp', .8), 1.)]
    y = Recipe(cs).run(z)
    for k, c in enumerate(cs):
        q = y[n//2:, k]; p = pitch(q, FSE); hh = db(harm(q, FSE, p, int(p*.1), 3)) if p > 0 else [0, 0, 0]
        print('  %-4s pin 1 %+.3f PEAK %4.1f: %7.1f Hz, %+.4f %+.4f V, H2 %.1f H3 %.1f dB' % (c[0], c[1], 10*c[2], p, q.max(), q.min(), hh[1] - hh[0], hh[2] - hh[0]))
    n = int(.09*FSE); f1 = 110.25; t = np.arange(n)/FSE; S = np.sin(2*math.pi*f1*t)
    amps = (1., 2., 4., 10., 20.); a = Recipe([('hp', V('hp', 0), 0.)]*5).run(S[:, None]*np.array(amps)/2); b = Recipe([('lp', V('lp', 1.), 0.)]*5).run(a); c = Recipe([('lp', V('lp', .4), 0.)]*5).run(a)
    print('  sine 110 Hz at node 13, knobs 0 / 10: volts peak at 13, H1 at 14, H1 at 18, H2 and H3 at 18, then H2 and H3 with the low-pass at knob 4')
    for k, v in enumerate(amps): A, B, C = [harm(q[:, k], FSE, f1, 5, 3) for q in (a, b, c)]; print('    %5.2f  %.4f  %.4f  %6.1f %6.1f   %6.1f %6.1f' % (v/2, A[0], B[0], db(B[1]/B[0]), db(B[2]/B[0]), db(C[1]/C[0]), db(C[2]/C[0])))
    lv = np.array([.005, .05, .1, .2, .4]); fs_ = 1127.*2**np.linspace(-1.4, .3, 9); best = []
    grid = [('lp', V('lp', .6), .6)]*(len(lv)*len(fs_)); L, Fq = np.repeat(lv, len(fs_)), np.tile(fs_, len(lv)); n = int(.05*FSE); y = Recipe(grid).run(L*np.sin(2*math.pi*Fq*np.arange(n)[:, None]/FSE))
    G = np.array([harm(y[:, k], FSE, Fq[k], int(.03*Fq[k]), 1)[0]/L[k] for k in range(len(grid))]).reshape(len(lv), -1); k = G.argmax(1)
    print('  the resonance gives way, knob 6 PEAK 6, sine of %s V at node 14: gain %s dB, at %s Hz' % (fmt(lv, '%.3f'), fmt(db(G.max(1)), '%.1f'), fmt(fs_[k], '%.0f')))

    head('done')

if __name__ == '__main__':
    main()
