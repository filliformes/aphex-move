"""pitch_compare.py - the C of ms_pitch.h against the simulation of pitch_sim.py (Filliformes, MIT). Under a minute, 4 processes.

    tests/pitch_check out.csv ; python -I tools/circuits/pitch_compare.py out.csv
"""
import csv, math, os, sys, time
import numpy as np
from multiprocessing import Pool
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pitch_sim as s

VOS, TRIM, IOFF = {0: -4.174e-3, 1: -3.060e-3, 10: -5.534e-3}, {0: -.0190, 1: -.0535, 10: -.0193}, {0: 6.79e-9, 1: 6.79e-9, 10: 0.}
CAP, LAW, OCT = (s.C2, s.C11), (s.PL1, s.PL2), s.VT0*s.LN2
def bus(v, scale, ms10=0):                                   # KBD CV behind R46, other VCO at 8'
    return 1 - 100*(2**scale/8e5 + (0 if ms10 else (1/4e5 if v == 0 else 1/2e5)))
def law(I, v, ms10=0):
    a = s.f_of_I(min(I, 1e-3 if v == 0 else 5e-4), CAP[v], LAW[v])
    if ms10 and I > 230e-6: Rx = 33450.; z = min(I*Rx, 14.34); a = min(a, 1/(s.C2*(14.34 - z)/I + Rx*s.C2*math.log(z/8.02) + .4e-6))
    return a
def current(I1, u): I = min(I1*2**u, 1.3e-3); return I*(1 - (I - I1)*s.R_BASE/s.VT0)
def show(name, e, unit): e = np.abs(np.asarray(e)); print("%-78s worst %.3g %s, rms %.2g" % (name, e.max(), unit, math.sqrt((e**2).mean())))
def db(x, ref): return 20*math.log10(math.sqrt(np.mean(x**2))/math.sqrt(np.mean(ref**2)))

if __name__ == "__main__":
    t0 = time.time(); R = {}
    for r in csv.reader(open(sys.argv[1])): R.setdefault(r[0], []).append([float(x) for x in r[1:]])
    e, w = [], []; VR4, off = s.cal_keyboard(); lad = s.ladder(VR4) + off
    for v, sc, n, f in R["tune"]:
        v, sc = int(v), int(sc); g = 2**sc/8e5; lo = 440*2**((n - 69)/12)*2**(sc - (2 if v == 0 else 1))
        for out, cv in ((e, 8.3883*2**((n - 84)/12)), (w, lad[int(n) - 48])):
            out.append(s.cents(f, law(current((cv*bus(v, sc) - VOS[v])*g + IOFF[v], TRIM[v]), v)))
    show("1 tuning, both VCOs, all scales and keys, against the closed form, same volts", e, "cent"); show("  ... against the simulated ladder with ideal parts (its own error is 0.5)", w, "cent")
    e = [[], []]; J = []; got = []
    for m, v, b, f in R["base"]:
        m, v = int(m), int(v); k = 10 if m else v; cv = 8.3883*(1 - 100*(1/1e5 + (0 if m else 1/1e5))) - VOS[k]; e[m].append(s.cents(f, law(current(cv/1e5 + IOFF[k], TRIM[k] + b/OCT), v, m)))
        if round(b*1e3) in ((-80, 20, 40, 100) if not m and v == 0 else (-40, 20) if v else (30, 40, 80)):
            # the simulation adds R202's 6.79 nA by itself: take it off for the MS-10
            J.append((s.job_vco, ("MS10" if m else "VCO%d" % (v + 1), cv - (6.79e-4 if m else 0), 1e5, b + TRIM[k]*OCT, CAP[v], 33e3 if m else 10e3))); got.append(f)
    show("2 base voltage -80 to +100 mV, 4' and 2' top key, against the closed form, MS-20", e[0], "cent"); show("  ... MS-10, with its ceiling", e[1], "cent")
    tau = s.C6*(905 + 2e6); show("3 glides C1 to C4 and back at 440 ms, against the exponential", [s.cents(c, (8.3883 - 7.33976*math.exp(-n/44100/tau)) if up else (1.04854 + 7.33976*math.exp(-n/44100/tau))) for up, n, c in R["glide"]], "cent")
    # saws, sample by sample: the reference oscillator in double, each sample started from the ph that the C reports, so that this is the shape
    # alone; the slow drift of a float32 phase is printed beside it
    for tag in ("saw", "sync"):
        a = np.array(R[tag]); d1, d2 = a[0, 0], a[0, 1]; n = len(a); y = np.zeros((2, n + 4)); drift = [0., 0.]
        def put(k, i, h, d):
            for j, q in enumerate(s.blep4(d)): y[k, i + j] += h*q
        for k in (0, 1): c = np.diff(a[:, 4 + k]); c -= np.floor(c); drift[k] = 1200*math.log2(c.mean()/(d1, d2)[k]) if tag == "saw" or k == 0 else 0.
        for i in range(n):
            p1, p2 = a[i, 4], a[i, 5]; p1 += d1; hit = p1 >= 1; e_ = 0.
            if hit: p1 -= 1; e_ = p1/d1; put(0, i, 5.83, e_)
            if hit and tag == "sync":
                q = p2 + d2*(1 - e_)
                if q >= 1: q -= 1; put(1, i, 5.87, min(q/d2 + e_, 1.))
                put(1, i, 5.87*q, e_); p2 = e_*d2
            else:
                p2 += d2
                if p2 >= 1: p2 -= 1; put(1, i, 5.87, p2/d2)
            y[0, i + 2] += 5.83*(.5 - p1); y[1, i + 2] += 5.87*(.5 - p2)
        for k in (0, 1):
            u = y[k, :n]; z = np.zeros(n); z[1:] = 1.55*u[:-1]; z[1:] -= .275*u[1:]; z[2:] -= .275*u[:-2]          # C: out[n] uses u[n], u[n-1], u[n-2]
            print("4 %-5s VCO %d at %.0f Hz: difference from the simulated oscillator %.0f dB, float32 phase off by %+.4f cent" % (tag, k + 1, (d1, d2)[k]*s.FS2, db((a[:, 2 + k] - z)[8:], z[8:]), drift[k]))
    # X-Mod: phase of VCO 2 against an integral with 2000 steps per sample
    a = np.array(R["xmod"]); d1, i2, u2, xd = a[0, :4]; M = 2000; t = (np.arange(M) + .5)/M; I = np.array([current(i2*1e-6, x) for x in np.linspace(u2 - xd - .1, u2 + xd + .1, 4001)]); F = np.array([law(x, 1) for x in I])/s.FS2; U = np.linspace(u2 - xd - .1, u2 + xd + .1, 4001)
    adv = np.array([np.interp(u2 + xd*(1 - 2*np.mod(p + d1*t, 1) - g*2/5.83), U, F).mean() for p, g in a[:, [4, 6]]]); c = np.diff(a[:, 5]); c -= np.floor(c); dphi = np.cumsum(c - adv[:-1])
    show("5 X-Mod 0.8, 1046 on 2093 Hz: advance per sample against a fine integral", 1200*np.log2(c/adv[:-1]), "cent"); print("  phase after %d samples: %+.5f turn, mean pitch %+.3f cent" % (len(c), dphi[-1], 1200*math.log2(c.sum()/adv[:-1].sum())))
    # transistors
    v = s.ladder(46.1e3)*7210/4270; W = R["wait"]; key = lambda x, r: [(0, 0.), (0, v[int(x) - 48])] if r else None; K = []
    for ov, x, y_, lv, st in W: K.append((s.job_key, ("%d to %d %s" % (x, y_, "overlapped" if ov else "from rest"), [(0, v[int(x) - 48] if ov else 0.), (0, v[int(y_) - 48])], v[int(x) - 48]*4270/7210, .02, 10.)))
    with Pool(4) as p: Q = p.map(s.run_job, J + K, chunksize=1)
    for f, q in zip(got, Q): print("6 %s base %+6.1f mV: C %8.1f Hz, transistors %8.1f Hz, %+.1f cents" % (q[0], q[3]*1e3, f, q[-1], s.cents(f, q[-1])))
    for (ov, x, y_, lv, st), q in zip(W, Q[len(J):]): print("7 real timing %-20s C leaves at %.1f, within 5 cents at %.1f ms; transistors: %s" % (q[0], lv, st, q[1]))
    print("done in %.0f s" % (time.time() - t0))
