"""filter_k35_compare.py - the C of ms_k35.h against the simulation of filter_k35_sim.py (Filliformes, MIT). About a minute, 4 processes.

    tests/k35_check out.csv ; python -I tools/circuits/filter_k35_compare.py out.csv

Three driven patches through both filters (saw of 110.25 Hz, 1, 2 and 5 V peak at node 13), harmonic by harmonic up to 10 kHz, against the
full circuit at 352.8 kHz and against the recipe; then both filters singing at PEAK 10, against the recipe."""
import csv, math, os, sys, time
import numpy as np
from multiprocessing import Pool
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import filter_k35_sim as s

FS, F0, R = 88200, 110.25, 4
PATCH = ((1, .4, .4, .5, .6), (2, .5, .5, .4, .8), (5, .5, .6, .6, .7))            # V peak, knob and PEAK of the high-pass, of the low-pass
def cases(p): return ('hp', float(s.pin1(p[1], .3441)), p[2]), ('lp', float(s.pin1(p[3], .3453)), p[4])
def circuit(a):
    p, n = a; v = s.saw(F0, 2*p[0], n*R, FS*R)[:, None]; h, l = cases(p); y = s.Full([h]).run(v, FS*R); z = s.Full([l]).run(y, FS*R); return y[::R, 0], z[::R, 0]
def recipe(a):
    p, x = a; h, l = cases(p); y = s.Recipe([h]).run(x[:, None]); return y[:, 0], s.Recipe([l]).run(y)[:, 0]
def spec(y): return s.harm(y, FS, F0, 3, int(1e4/F0))
def show(name, c, ref):
    m = len(c)//2; A, B = spec(ref), spec(c); d = s.db(B/A); top = s.db(A/A.max())
    lo, hi = np.abs(d[top > -40]), np.abs(d[(top > -70) & (top <= -40)])
    print("  %-34s time signal %6.1f dB; harmonics over -40 dB: worst %.2f, rms %.2f dB (%2d); -40 to -70 dB: worst %.2f dB (%2d)" % (name, s.db((c - ref)[m:].std()/ref[m:].std()), lo.max(), math.sqrt((lo**2).mean()), len(lo), hi.max() if len(hi) else 0, len(hi)))

if __name__ == "__main__":
    t0 = time.time(); D = {}
    for r in csv.reader(open(sys.argv[1])): D.setdefault(int(r[0]), []).append([float(x) for x in r[2:]])
    D = {k: np.array(v) for k, v in D.items()}; n = 4000                      # 5 cycles
    for k in range(3): D[k] = D[k][:n + 1]
    with Pool(4) as P:
        full, rec = P.map_async(circuit, [(p, n) for p in PATCH]), P.map(recipe, [(p, D[k][:n, 0]) for k, p in enumerate(PATCH)])
        for k, (p, f, r) in enumerate(zip(PATCH, full.get(), rec)):
            print("saw of %g V peak, high-pass knob %g PEAK %g, low-pass knob %g PEAK %g" % ((p[0],) + tuple(10*x for x in p[1:]))); c = D[k]
            for i, node in ((0, "node 14"), (1, "node 18")):
                y = c[i:n + i, 1 + i]                                # the C hears node 14 one sample late in its low-pass
                show(node + ", C against the circuit", y, f[i]); show(node + ", recipe against the circuit", r[i], f[i]); show(node + ", C against the recipe", y, r[i])
    n = len(D[3]); z = np.zeros((n, 6)); z[:5] = 1.; Y = s.Recipe([('hp' if k < 3 else 'lp', D[3 + k][0, 0], 1.) for k in range(6)]).run(z); h = n//2
    for k in range(6):
        c = D[3 + k][:, 1 if k < 3 else 2]; a, b = s.pitch(c[h:], FS), s.pitch(Y[h:, k], FS)
        print("singing, %s-pass, pin 1 at %6.3f V: C %7.1f Hz, recipe %7.1f Hz, %+.1f cents; top %.4f / %.4f V, bottom %.4f / %.4f V" % ("high" if k < 3 else "low ", D[3 + k][0, 0], a, b, 1200*math.log2(a/b), c[h:].max(), Y[h:, k].max(), c[h:].min(), Y[h:, k].min()))
    print("%.0f s" % (time.time() - t0))
