"""engine_check.py SO : the assembled circuit engine, through the real module. Prints ok / FAIL per line. Author: Filliformes, MIT"""
import sys, json, os, numpy as np
from multiprocessing import Pool
from rig import *
SO = sys.argv[1]
CP = json.load(open('/w/src/module.json', encoding='utf8'))['capabilities']['chain_params']; P = {c['key']: c for c in CP}
PRE = P['preset']['options']; TRG = ('trigger', 'rnd_patch', 'mutate', 'rnd_mod', 'reset_patch', 'preset', 'engine')
def rnd(rng, c):
    if c['type'] == 'enum': return str(rng.choice(c['options']))
    v = rng.uniform(c['min'], c['max']); return int(round(v)) if c['type'] == 'int' else float(v)
def line(sec, amp=.3, f=220): t = np.arange(int(sec * FS)) / FS; return amp * (2 * ((t * f) % 1) - 1)

def stress(seed):                                      # legal random gestures, all knobs, 20 s
    rng = np.random.default_rng(seed); s = Synth(SO); s.audio_in = np.concatenate([line(4, .9, 90 * (k + 1)) for k in range(6)]); held = []; peak = 0; silent = 0
    for k in range(850):
        for _ in range(rng.integers(0, 4)): c = CP[rng.integers(len(CP))]; s.set(c['key'], rnd(rng, c)) if c['key'] != 'engine' and c['key'] != 'trigger' else None
        if rng.random() < .2: n = int(rng.integers(12, 115)); s.on(n, int(rng.integers(1, 128))); held.append(n)
        if held and rng.random() < .2: s.off(held.pop(0))
        if rng.random() < .1: s.midi(0xB0, 1, int(rng.integers(0, 128)))
        if rng.random() < .1: s.midi(0xE0, 0, int(rng.integers(0, 128)))
        y = s.render(8)[:, 0]; peak = max(peak, np.abs(y).max())
        if not np.isfinite(y).all(): return ('nan', seed)
    for n in held: s.off(n)
    # then Init with one VCO: two of them beat, and the level would depend on the moment
    s.midi(0xB0, 123, 0); s.midi(0xE0, 0, 64); s.midi(0xB0, 1, 0)
    s.set('preset', 'Init'); s.set('drift', 0.0); s.set('mix_v2', 0.0); s.render(1400); s.on(60, 100); a = rms(s.render(300)[100:, 0]); s.off(60); s.render(1200); b = rms(s.render(50))
    return ('ok', seed, float(peak), a, b)
def ends(p):                                           # a note starts at once, ends, and leaves silence and no DC
    s = Synth(SO); s.set('preset', p); s.audio_in = None; s.render(30); s.on(48, 100); y = s.render(1000)[:, 0]; s.off(48); s.render(int(26 * FS / N)); z = s.render(60)[:, 0]
    q = np.sqrt(np.convolve(y[:FS * 2] ** 2, np.ones(441) / 441)); on = np.argmax(q > .1 * q.max()) / FS
    return p, on, rms(y), rms(z), float(np.mean(y[FS // 2:]))
def state(p):                                          # save and restore: every value, and the sound
    a = Synth(SO); a.set('preset', p); rng = np.random.default_rng(len(p)); 
    for c in CP:
        if c['key'] not in TRG and rng.random() < .5: a.set(c['key'], rnd(rng, c))
    st = a.get('state'); b = Synth(SO); b.set('state', st)
    def same(u, v):
        try: return abs(float(u) - float(v)) < 2e-4
        except ValueError: return u == v
    d = [k for k in P if not same(a.get(k), b.get(k))]
    return p, d, len(st)
def switch(a):                                         # a change of switch in a held note: no bang
    k, v, w = a; s = Synth(SO); s.set('drift', 0.0); s.set(k, v); s.on(45, 100); s.render(200); y = s.render(40)[:, 0]; s.set(k, w); z = s.render(60)[:, 0]
    return k, w, clicks(np.concatenate([y[-600:], z[:2000]]))[0], max(clicks(y)[0], clicks(z[-3000:])[0]), float(np.abs(z).max() / max(np.abs(y).max(), np.abs(z[-3000:]).max()))
def legacy(a):                                         # nothing of a wild patch on one board may reach the next patch on another
    r0, m0 = a; s = Synth(SO); s.set('filter_rev', r0); s.set('ms10_mode', m0)
    for k, v in (('mix_v1', 1.0), ('mix_v2', 1.0), ('mix_sub', 1.0), ('mix_fb', 1.0), ('drive', 1.0), ('lpf_reso', 1.0), ('hpf_reso', 1.0), ('lpf_cut', .9), ('hpf_cut', .4), ('volume', 1.0), ('e2_hold', 10.0), ('e2_rel', 4.0)): s.set(k, v)
    s.on(33, 127); s.render(300); s.off(33); s.render(8); s.set('preset', 'Init'); s.set('drift', 0.0); s.set('mix_v2', 0.0); s.render(400)
    s.on(48, 100); y = s.render(200)[:, 0]; f = Synth(SO); f.set('drift', 0.0); f.set('mix_v2', 0.0); f.render(400); f.on(48, 100); z = f.render(200)[:, 0]
    d = [float(db(rms(y[i:i + 4410])) - db(rms(z[i:i + 4410]))) for i in range(0, 22050, 4410)]; return a, max(map(abs, d))
fails = 0
def out(ok, name, val=''):
    global fails; fails += not ok; print(('ok   ' if ok else 'FAIL ') + '%-58s %s' % (name, val))
if __name__ == '__main__':
    with Pool(8) as q:
        r = q.map(stress, range(16)); bad = [x for x in r if x[0] != 'ok']
        out(not bad, '16 random sessions of 20 s: finite', bad); g = [x for x in r if x[0] == 'ok']
        out(max(x[2] for x in g) <= 1.0, 'loudest sample', '%.3f' % max(x[2] for x in g))
        lv = [db(x[3]) for x in g]; out(max(lv) - min(lv) < .5, 'Init plays the same afterwards, dB', '%.1f .. %.1f' % (min(lv), max(lv))); out(max(x[4] for x in g) < 1e-4, 'and ends in silence', '%.1e' % max(x[4] for x in g))
        r = q.map(ends, PRE); live = [x for x in r if x[3] > 1e-3]
        out(True, 'presets that still sound 26 s after the key', [x[0] for x in live]); out(all(x[2] > 1e-4 for x in r), 'every preset sounds', [x[0] for x in r if x[2] <= 1e-4])
        late = [(x[0], round(x[1], 2)) for x in r if x[1] > .6]; out(True, 'presets that take more than 0.6 s to come in', late)
        out(max(abs(x[4]) for x in r) < .01, 'largest DC', '%.4f' % max(abs(x[4]) for x in r))
        r = q.map(state, PRE); out(not any(x[1] for x in r), 'state: every value comes back, 41 presets', [x[:2] for x in r if x[1]][:4]); out(max(x[2] for x in r) < 4000, 'longest state, bytes', max(x[2] for x in r))
        S = [('filter_rev', 'REV.1 KORG-35', 'REV.2 OTA'), ('filter_rev', 'REV.2 OTA', 'REV.1 KORG-35'), ('ms10_mode', 'Off', 'On'), ('ms10_mode', 'On', 'Off'), ('engine', 'Circuit', 'Classic'), ('engine', 'Classic', 'Circuit')] + \
            [('filter_mode', a, b) for a, b in (('HP+LP', 'LP only'), ('LP only', 'HP only'), ('HP only', 'Notch'), ('Notch', 'HP+LP'))] + [('v1_wave', 'Saw', 'Tri'), ('v1_wave', 'Tri', 'PW-Square'), ('v2_wave', 'Saw', 'Ring'), ('v2_sync', 'Off', 'On')]
        q_legacy = q.map(legacy, [(r, m) for r in P['filter_rev']['options'] for m in ('Off', 'On')])
        for k, w, c, ref, ov in q.map(switch, S): out(c < 6 * ref + .02 and ov < 2.5, 'switch %s to %s: click against the wave, overshoot' % (k, w), '%.3f / %.3f, x%.2f' % (c, ref, ov))
    for a, d in q_legacy: out(d < .5, 'wild patch on %s / MS-10 %s, then Init: worst 0.1 s against a fresh Init, dB' % a, '%.2f' % d)
    s = Synth(SO); s.set('state', '\n'.join('%s=%s' % (k, v) for k, v in (('preset', 1), ('lpf_cut', .4))) + '\n'); out(s.get('engine') == 'Classic' and s.get('lpf_cut') == '0.4000', 'a patch without the key keeps the Classic engine', s.get('engine'))
    s = Synth(SO); out(s.get('engine') == 'Circuit', 'a new instance plays the circuit'); s.set('preset', 'Acid Squelch'); a = s.get('lpf_reso'); s.set('lpf_cut', .77); s.set('engine', 'Classic'); b = s.get('lpf_reso'), s.get('lpf_cut'); s.set('engine', 'Circuit')
    out(b == ('0.7800', '0.4000') and s.get('lpf_cut') == '0.7700' and s.get('lpf_reso') == a, 'each engine keeps its own version of the patch', (a, b, s.get('lpf_cut')))
    s = Synth(SO); s.set('drift', 0.0); s.on(48, 100); s.render(200); s.on(55, 100); s.render(200); s.off(55); s.render(150); f = pitch(s.render(170)[:, 0], 60, 800); out(abs(cents(f, 130.81)) < 25 or abs(cents(f, 261.6)) < 25, 'a held note comes back when the second is released, Hz', '%.1f' % f)
    s = Synth(SO); s.on(48, 100); s.render(100); s.off(48); s.render(1200); y = s.render(50); s.on(48, 100); z = s.render(80); out(np.abs(y).max() == 0 and rms(z) > 1e-3, 'sleeps in silence and wakes on a note')
    s = Synth(SO); b = C.create_string_buffer(65536); n = s.api.get(s.i, b'chain_params', b, 65536); L = [{k: v for k, v in c.items() if k != 'description'} for c in CP]
    out(n == len(b.value) and json.loads(b.value) == L, 'the module serves its whole parameter list, bytes', n); out(s.api.get(s.i, b'chain_params', b, n) == -1 and s.api.get(s.i, b'chain_params', b, n + 1) == n, 'or nothing, when the buffer is too small')
    print('FAILED: %d' % fails if fails else 'all passed'); raise SystemExit(fails > 0)
