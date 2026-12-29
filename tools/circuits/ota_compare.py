"""ota_compare.py - ms_ota.h beside the reference simulation. (Filliformes, MIT)

    tests/ota_check out.csv ; python -I ota_compare.py out.csv        about 20 s, 3 processes

Saws and audio-rate cutoff: "C - recipe.py" is the C against the recipe's own steps in Python (two Newton steps, always); "C - circuit" and
"recipe.py - circuit" are each against the drawn circuit, solved by Runge-Kutta. Error dB = rms of the difference below the signal, then the
worst third octave. The circuit file has no op-amp lag: here it is put in as the cutoff shift it causes, fc (1 - fc / 830 kHz).
"""
import importlib.util, os, sys
import numpy as np
from concurrent.futures import ProcessPoolExecutor

def load():
    s = importlib.util.spec_from_file_location("filter_ota_sim", os.path.join(os.path.dirname(os.path.abspath(__file__)), "filter_ota_sim.py"))
    m = importlib.util.module_from_spec(s); sys.modules["filter_ota_sim"] = m; s.loader.exec_module(m); return m
SAW = dict(lp=[(120, .5, .93), (1000, 0, .93), (1000, .8, .93), (1000, .8, 1.87), (1000, .5, 6), (3000, .8, .93), (8000, .5, .93), (12000, .8, 1.87)], hp=[(120, .8, .93), (1000, .5, .93), (1000, .8, 1.87), (1000, .5, 6), (5000, .5, .93)])
NAME = dict(lp="lp_120_5 lp_1000_0 lp_1000_8 lp_1000_8_2 lp_1000_5_6 lp_3000_8 lp_8000_5 lp_12000_8".split(), hp="hp_120_8 hp_1000_5 hp_1000_8 hp_1000_5_6 hp_5000_5".split())
LAG = lambda f: f * (1 - f / 830e3)

def saws(k):
    m = load(); per, o = 800, 2; b = -m.saw(m.FS / per, 1., per * o * 2, m.FS * o * 2)[:, 0]; fc, a, v = np.array(SAW[k], float).T
    x = np.concatenate([np.tile(b, 5), b[:1]])[:, None] * v
    return m.Device(k, m.i_of_fc(LAG(fc), k), a).run(x, m.FS * o)[::o][-1600:], m.Recipe(k, fc, a, cal=True).run(x[::2 * o][:4000])[-1600:]
def sing(k):
    m = load(); fc, a = [v.ravel() for v in np.meshgrid([500., 2000, 6000, 10000], [.9, .95, 1.], indexing="ij")]
    D = m.Device(k, m.i_of_fc(fc, k), a); D.q2 = np.tile([.72, .9, 1.01], 4); y = D.run(np.zeros((2 * 40 * 70 + 1, 12)), fc * 40)[-800:]
    return fc, a, m.cents(m.osc_freq(y, fc * 40), fc) + m.cents(LAG(fc), fc), y.max(0)
def mod(k):
    m = load(); per, n, o = 800, 4000, 4; b = -m.saw(m.FS / per, 1., per * o * 2, m.FS * o * 2)[:, 0]; x = np.concatenate([np.tile(b, 5), b[:1]])[:, None] * np.full(2, .93)
    fm, dep = np.array([110.25, 1000.]), np.array([1.5, 1.]); f = lambda t: 1000 * 2 ** (dep * np.sin(2 * np.pi * fm * t))
    D = m.Device(k, np.full(2, m.i_of_fc(1000., k)), np.full(2, .5)); e = D.iq1 / m.BETA_BUF; h = 1 / (m.FS * o); s = m.VT * np.log(m.i_of_fc(1000., k) + e); out = np.empty((n * o, 2))
    for i in range(n * o):
        I = m.i_of_fc(LAG(f((i + .5) * h)), k); v = m.VT * np.log(I + e); D.w = I / m.C_INT; D.q1 = D.q1 - (v - s); D.q2 = D.q2 - (v - s); s = v; out[i] = D.run(x[2 * i:2 * i + 3], m.FS * o)[0]
    return out[::o][-1600:]

def main(path):
    m = load(); d = {}
    with open(path) as f:
        next(f)
        for l in f: c, _, v = l.split(","); d.setdefault(c, []).append(float(v))
    with ProcessPoolExecutor(3) as ex:
        jobs = {(j.__name__, k): ex.submit(j, k) for j in (mod, saws, sing) for k in ("lp", "hp")}
        S, G, M = [{k: jobs[n, k].result() for k in ("lp", "hp")} for n in ("saws", "sing", "mod")]
    db = lambda p, q: 20 * np.log10(np.std(p - q) / np.std(q) + 1e-12)
    print("saw 110 Hz        C - recipe.py    C - circuit          recipe.py - circuit")
    for k in ("lp", "hp"):
        for j, c in enumerate(NAME[k]):
            y, (u, r) = np.array(d[c]), (S[k][0][:, j], S[k][1][:, j]); print("%-16s %8.1f dB %10.1f dB %5.2f dB %10.1f dB %5.2f dB" % (c, db(y, r), db(y, u), m.third(y, u), db(r, u), m.third(r, u)))
    print("cutoff moved at audio rate, saw 0.93 V, PEAK 5: C - circuit")
    for k in ("lp", "hp"):
        for j, fm in enumerate((110, 1000)): y = np.array(d["%s_mod_%d" % (k, fm)]); print("%-16s %36.1f dB %5.2f dB" % ("%s_mod_%d" % (k, fm), db(y, M[k][:, j]), m.third(y, M[k][:, j])))
    print("singing: cents from the pole, C and circuit; volts, C and circuit")
    for k in ("lp", "hp"):
        for fc, a, c, v in zip(*G[k]): q = d["%s_sing_%g_%g" % (k, fc, a)]; print("%s %6.0f Hz PEAK %4.1f  %8.1f %8.1f (%+.1f)   %.3f %.3f (%+.1f %%)" % (k, fc, 10 * a, q[0], c, q[0] - c, q[1], v, 100 * (q[1] / v - 1)))

if __name__ == "__main__": main(sys.argv[1])
