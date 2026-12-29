"""classic_null.py OLD.so NEW.so : the Classic engine of the new module must give the samples of the old one, for every factory preset, both through the
Engine switch and through a patch saved by the old module. Both builds need the same fixed drift seed. Author: Filliformes, MIT"""
import sys, json, subprocess, os, numpy as np
from rig import *
opts = [c for c in json.load(open(os.environ.get('MJ', '/w/src/module.json'), encoding='utf8'))['capabilities']['chain_params'] if c['key'] == 'preset'][0]['options']
def play(s):
    t = np.arange(3 * FS) / FS; s.audio_in = .25 * (2 * ((t * 220) % 1) - 1); s._pos = 0
    out = [s.render(8)]
    for n in (45, 57): s.on(n, 100); out.append(s.render(170)); s.off(n); out.append(s.render(60))
    return np.concatenate(out)[:, 0]
if len(sys.argv) > 3:                       # child: one process per variant (file statics)
    so, how, out = sys.argv[1:4]; r = []
    st = json.load(open(out + '.states')) if how == 'state' else None
    save = {}
    for p in opts:
        s = Synth(so)
        if how == 'switch': s.set('engine', 'Classic')
        if how == 'state': s.set('state', st[p])
        else: s.set('preset', p)
        if how == 'old': save[p] = s.get('state')
        r.append(play(s))
    np.save(out, np.array(r))
    if how == 'old': json.dump(save, open('/tmp/st.npy.states', 'w'))
else:
    old, new = sys.argv[1:3]; run = lambda *a: subprocess.check_call([sys.executable, __file__, *a])
    run(old, 'old', '/tmp/old.npy'); run(new, 'switch', '/tmp/sw.npy'); run(new, 'state', '/tmp/st.npy')
    A = np.load('/tmp/old.npy'); bad = 0
    for how, f in (('Engine switch', '/tmp/sw.npy'), ('old saved patch', '/tmp/st.npy')):
        B = np.load(f); d = [float(np.abs(a - b).max()) for a, b in zip(A, B)]; w = [(p, x) for p, x in zip(opts, d) if x > 0]
        bad += len(w); print('%s: %d of %d presets bit identical' % (how, len(opts) - len(w), len(opts)), w[:6])
    raise SystemExit(bad > 0)
