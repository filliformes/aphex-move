"""control_compare.py - ms_control.h beside the reference simulation. (Filliformes, MIT)

    tests/control_check out.csv ; python -I control_compare.py out.csv        about 20 s, 3 processes

First column: against the recipe classes of control_sim.py, the same steps in Python. They agree to rounding, or to one sample at the
peak, but for Hold and Delay: there the C follows the drawn circuit more closely (8.02 V, and what D30 and D25 leave in C42 and C39).
Second column: against the drawn circuit, solved node by node.
"""
import importlib.util, math, os, sys
import numpy as np
from concurrent.futures import ProcessPoolExecutor

def load():
    s = importlib.util.spec_from_file_location("control_sim", os.path.join(os.path.dirname(os.path.abspath(__file__)), "control_sim.py"))
    m = importlib.util.module_from_spec(s); sys.modules["control_sim"] = m; s.loader.exec_module(m); return m
def job(name): return load().job(name)

def main(path):
    cs = load(); data = {}
    with open(path) as f:
        next(f)
        for l in f: c, i, a, b, d = l.split(","); data.setdefault(c, []).append((float(i), float(a), float(b), float(d)))
    names = [n for n in cs.CASES if n in data]
    with ProcessPoolExecutor(3) as ex: ref = {n: (t, y) for n, t, y in ex.map(job, names)}
    db = lambda e, r: 20 * math.log10(max(np.sqrt(np.mean(e * e)), 1e-15) / np.sqrt(np.mean(r * r)))
    print("case     signal   C - recipe.py: worst V      dB     C - drawn circuit: rms V   worst V      dB")
    for n in names:
        d = np.array(data[n]); i = d[:, 0].astype(int); a, ev, tend = cs.CASES[n]
        e = cs.Eg2(**{k: v for k, v in a.items() if k in ("att", "dec", "sus", "rel", "hold", "ms10")}); _, rE, rV = cs.recipe(e, ev, tend)
        _, rF, _ = cs.recipe(cs.Eg1(a.get("dly", 0.), a.get("at1", 0.), a.get("rl1", 0.)), ev, tend)
        t, y = ref[n]; lim = ev[1][0] + .1; pk = lambda tt, yy: 1e3 * tt[np.argmax(np.where(tt < lim, yy, 0))]; ts = (i + 1) / cs.FS; net = [np.interp(ts, t, q) for q in (y["E"], y["E"] - y["n39"], y["F"])]
        for k, (sig, r) in enumerate((("E", rE), ("VCF copy", rV), ("EG1", rF))):
            c = d[:, k + 1]; p, q = c - r[i], c - net[k]
            print("%-8s %-9s %18.2e %9.1f %23.4f %9.3f %8.1f" % (n, sig, np.max(np.abs(p)), db(p, r[i]), np.sqrt(np.mean(q * q)), np.max(np.abs(q)), db(q, net[k])))
        rel = lambda tt, yy, lev: 1e3 * (cs.cross(tt, yy, lev, False, ev[1][0]) - ev[1][0]); lev = .5 * np.interp(ev[1][0], t, y["E"])
        if lev == lev and not math.isnan(rel(ts, d[:, 1], lev)): print("         peak at %.2f ms, C %.2f; E at half its level %.2f ms after the first trigger ends, C %.2f" % (pk(t, y["E"]), pk(ts, d[:, 1]), rel(t, y["E"], lev), rel(ts, d[:, 1], lev)))
    X, S = (0, .25, .5, .75, 1.), (0., .3, .5, 1.)
    for m in (0, 1):
        w = 0.
        for i, a, b, _ in data["mg%d" % m]:
            r = cs.mg(X[int(i) // 10], S[int(i) % 10], bool(m)); w = max(w, abs(a / r[0] - 1), abs(b / r[1] - 1))
        print("MG %s: falling and rising times, worst of 20 settings %.4f %%  (%.2f cents)" % (("MS-20", "MS-10")[m], 100 * w, 1200 * math.log2(1 + w)))
    for x, p in ((0., .5), (.5, .5), (1., 0.)):
        a, b = cs.mg_net(x, p); c = [v for v in data["mg0"] if v[0] == X.index(x) * 10 + S.index(p)][0]
        print("MG drawn circuit, FREQ %.1f shape %.1f: cycle %.5g s, C %.5g s (%+.2f %%); falling %.5g, C %.5g" % (x, p, a + b, c[1] + c[2], 100 * ((c[1] + c[2]) / (a + b) - 1), a, c[1]))

if __name__ == "__main__": main(sys.argv[1])
