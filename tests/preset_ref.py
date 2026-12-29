"""preset_ref.py SO OUT.npz : level, brightness and band curves of every factory preset at three notes (2 s held, 1 s released).
Used to compare an engine with an earlier one, preset by preset. Author: Filliformes, MIT"""
import sys, json, numpy as np
from multiprocessing import Pool
from rig import *
so, out = sys.argv[1:3]
opts = [c for c in json.load(open('/w/src/module.json', encoding='utf8'))['capabilities']['chain_params'] if c['key'] == 'preset'][0]['options']
NOTES = (36, 48, 60)
edges = 20 * 2 ** (np.arange(0, 31) / 3.0)
def feat(x):
    H = 1024; n = len(x) // H; w = np.hanning(2 * H); F = np.fft.rfftfreq(2 * H, 1 / FS)
    P = np.array([np.abs(np.fft.rfft(x[k * H:(k + 2) * H] * w)) ** 2 for k in range(n - 1)]) / (H * H) + 1e-14
    return np.sqrt(P.sum(1)), (P * F).sum(1) / P.sum(1), np.array([[p[(F >= a) & (F < b)].sum() for a, b in zip(edges, edges[1:])] for p in P]).astype('f4')
def one(a):
    p, note = a; s = Synth(so); s.set('preset', p); t = np.arange(3 * FS) / FS
    s.audio_in = .25 * (2 * ((t * 220) % 1) - 1); s.render(40); s.on(note, 100); a = s.render(689); s.off(note); b = s.render(345)
    x = np.concatenate([a, b])[:, 0]; return feat(x)
if __name__ == '__main__':
    J = [(p, n) for p in opts for n in NOTES]
    with Pool(8) as q: R = q.map(one, J)
    np.savez_compressed(out, names=opts, notes=NOTES, rms=np.array([r[0] for r in R]), cen=np.array([r[1] for r in R]), bands=np.array([r[2] for r in R]))
    for i, p in enumerate(opts):
        r = R[i * 3 + 1]; print('%-18s C3 level %6.1f dB  centroid %6.0f Hz' % (p, db(rms(r[0][5:85])), np.median(r[1][5:85])))
