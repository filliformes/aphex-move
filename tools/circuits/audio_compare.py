"""audio_compare.py - ms_audio.h beside the reference simulation. (Filliformes, MIT)

    tests/audio_check out.csv ; python -I tools/circuits/audio_compare.py out.csv        about 40 s, 4 processes

Curves: the C's polynomial against the drawn transistors, solved in full. Notes: the whole VCA against the circuit in time (0.5 us steps), 1 ms
attack, 4 ms release, 0.5 V at node 18 (1 V on the later machine). Comparators and triangle: harmonics against the fine simulation.
"""
import importlib.util, math, os, sys
import numpy as np
from concurrent.futures import ProcessPoolExecutor

def load():
    s = importlib.util.spec_from_file_location("audio_sim", os.path.join(os.path.dirname(os.path.abspath(__file__)), "audio_sim.py"))
    m = importlib.util.module_from_spec(s); sys.modules["audio_sim"] = m; s.loader.exec_module(m); return m

NAMES = ("early MS-20", "MS-10", "later MS-20"); NOTES = ("thump, 1 ms attack", "200 Hz", "2 kHz", "thump, instant gate", "40 Hz square, no envelope")
def job(a):
    m, f = a; s = load(); amp = 1. if m == 2 else .5; note = lambda t: 5 * (1 - math.exp(-t / .001)) if t < .02 else 5 * math.exp(-(t - .02) / .004)
    env = (lambda t: 5. if t < .02 else 0.) if f == 3 else (lambda t: 5.) if f == 4 else note; hz = (0, 200, 2000, 0, 40)[f]
    v = (lambda t: (3. if m == 2 else .5) * (1 if math.sin(2 * math.pi * 40 * t) >= 0 else -1)) if f == 4 else (lambda t: amp * math.sin(2 * math.pi * hz * t))
    return s.later_ref(s.Later(), v, env, .045) if m == 2 else s.vca_ref(s.Machine(m == 1), v, env, .045)

def main(path):
    s = load(); data = {}
    with open(path) as f:
        for l in f: c, _, v = l.split(","); data.setdefault(c, []).append(float(v))
    data = {k: np.array(v) for k, v in data.items()}; dB = lambda x: 20 * math.log10(max(x, 1e-30)); x = np.linspace(-1, 1, 81)
    with ProcessPoolExecutor(4) as ex: ref = dict(zip([(m, f) for m in range(3) for f in range(5)], ex.map(job, [(m, f) for m in range(3) for f in range(5)])))
    print("curve against the transistors, worst error in dB under the peak, node 18 within +-1 V (+-2 V on the later machine)")
    for m in range(3):
        o = []
        for k in sorted(k for k in data if k.startswith("curve%d_" % m)):
            g = float(k.split("_")[1]); e = s.pair(s.Later(), 2 * x / 16, g)[0] if m == 2 else s.bjt(s.Machine(m == 1), x, g)[0]
            o.append("%.2f V %.0f" % (g, dB(np.abs(data[k] - e).max() / np.abs(e).max())))
        print("  %-12s " % NAMES[m] + ", ".join(o))
    print("whole VCA in time: peak of the circuit, worst error as it comes, then after removing a fixed delay")
    for (m, f), (t, y) in ref.items():
        z = data["note%d_%d" % (m, f)]; tt = (np.arange(len(z)) + 1) / s.FS; k = slice(40, -9); e = [(np.sqrt(np.mean((np.interp(tt + d * 1e-6, t, y) - z)[k] ** 2)), np.abs((np.interp(tt + d * 1e-6, t, y) - z)[k]).max(), d) for d in np.arange(-15, 16, .5)]
        r0 = np.abs((np.interp(tt, t, y) - z)[k]).max(); r, w, d = min(e); p = np.abs(y).max()
        print("  %-12s %-26s peak %6.3f V   error %.4f V (%.0f dB)   after %+.1f us: %.4f V (%.0f dB), rms %.0f dB" % (NAMES[m], NOTES[f], p, r0, dB(r0 / p), -d, w, dB(w / p), dB(r / np.sqrt(np.mean(y ** 2)))))
    print("comparator: harmonics under 15 kHz against 2e-8 s steps, those above 3 % of the largest")
    for f, th in ((116, 0.), (440, 0.), (1660, 0.), (3728, 0.), (440, 2.6), (1660, 2.6)):
        z = data["comp%d_%g" % (f, th)]; Y = np.abs(np.fft.rfft(z)) / len(z) * 2; st = int(round(f * len(z) / s.FS)); n = int(15000 / f); h = Y[st:st * n + 1:st]; q = s.harm(s.comp_ref(f, th), len(h)); k = q > q.max() * .03
        print("  %4d Hz, threshold %.1f V: within %.3f dB" % (f, th, np.abs(20 * np.log10(h / q))[k].max()))
    z = data["tri440"]; Y = np.abs(np.fft.rfft(z)) / len(z) * 2; ph = (np.arange(4096) + .5) / 4096; q = s.harm(s.tri_out(s.A * (1 - 2 * ph)), 10) * s.level(1., 1e5 / 11); h = Y[110:1101:110]
    print("triangle 440 Hz, harmonics 1 to 10 against the drawn circuit: " + " ".join("%+.2f" % v for v in 20 * np.log10(h / q)) + " dB")

if __name__ == "__main__": main(sys.argv[1])
