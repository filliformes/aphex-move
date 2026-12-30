"""ui_pages.py : the pages of Aphex, in one place. Writes them into src/module.json and into get_param("ui_hierarchy") of src/dsp/aphex.c, which must agree.
Also writes src/dsp/ui_params.h, the text of get_param("chain_params"): left to itself the host rebuilds that list and drops short names, buttons and pictures.
The host shows one page per level, 8 knobs in two rows of 4, in this order, and does not wrap: what is played most comes first. A level with more than 8
parameters spills onto a half-empty second page, so none has. Run from the repo, then tests/ui_check.py. Author: Filliformes, MIT"""
import json, re
PAGES = [   # level, title, first row, second row
 ('root',     'Aphex',      'lpf_cut lpf_reso lpf_eg lpf_mg',                 'hpf_cut hpf_reso drive volume'),
 ('env',      'Envelopes',  'e2_atk e2_dcy e2_sus e2_rel',                    'e1_atk e1_rel e1_delay e2_hold'),
 ('vcos',     'VCO 1+2',    'v1_wave v1_pitch v1_pw mix_v1',                  'v2_wave v2_pitch v2_fine mix_v2'),
 ('mixer',    'Mix + Sync', 'mix_sub mix_noise noise_color mix_fb',           'v2_sync x_mod_amt v2_detune v2_pw'),
 ('mg',       'Modulation', 'mg_freq mg_depth mg_shape mg_pw',                'vco_mg vco_eg hpf_mg hpf_eg'),
 ('patch',    'Patch',      'preset rnd_patch mutate reset_patch',            'engine filter_rev ms10_mode trigger'),
 ('play',     'Play',       'portamento octave master_tune keys',             'vel_amt mw_mg mw_filt key_track'),
 ('patchbay', 'Patchbay',   'pb_lpf_cv pb_hpf_cv pb_total pb_freq',           'pb_vca_in pb_kbd_cv pb_vco2_cv pb_ext_sig'),
 ('jacks',    'Trig + S&H', 'pb_eg12_trig pb_eg1_trig pb_pwm_in v1_pwm_depth', 'sh_rate sh_smooth filter_mode rnd_mod'),
 ('esp',      'ESP',        'esp_in_gain esp_lo_cut esp_hi_cut mix_esp',      'esp_pitch_mode esp_cv_adj esp_pitch_slew esp_threshold'),
 ('esp2',     'ESP Follow', 'esp_env_atk esp_env_rel esp_gate_pol esp_aud_mix', ''),
 ('unit',     'Machine',    'drift v1_drift v2_drift',                        'thump bright bass'),
]
NAMES = dict(v1_wave='Wave 1', v2_wave='Wave 2', v1_pw='PW 1', v2_pw='PW 2', v2_fine='Pitch 2', mix_v1='Level 1', mix_v2='Level 2', vco_mg='MG>Pitch', vco_eg='EG1>Pitch', filter_mode='Filt Mode',
             x_mod_amt='X-Mod', mix_esp='ESP Lvl', vel_amt='Vel>Amp', mw_mg='MW>MG', mw_filt='MW>Filt', reset_patch='Reset', engine='Engine', filter_rev='Filt Rev', esp_env_atk='Fol Atk', esp_env_rel='Fol Rel')
# words for the cell, which holds about six letters. The full name stays in the header and in the lists
SHORT = dict(lpf_cut='LP Cut', lpf_reso='LP Peak', lpf_eg='LP EG', lpf_mg='LP MG', hpf_cut='HP Cut', hpf_reso='HP Peak', hpf_eg='HP EG', hpf_mg='HP MG', volume='Volume', e1_delay='E1 Dly', e2_hold='E2 Hold',
             v2_fine='Pitch 2', mg_freq='MG Frq', mg_depth='MG Dpt', mg_shape='MG Shp', mg_pw='MG PW', vco_mg='MG>VCO', vco_eg='EG1>VCO', v1_pwm_depth='PWM Dp', sh_rate='S&H Rt', rnd_patch='Random', mutate='Mutate', reset_patch='Reset',
             filter_rev='Filter', ms10_mode='MS-10', trigger='Trig', portamento='Glide', master_tune='Tune', vel_amt='Vel', mw_mg='W>MG', mw_filt='W>Filt', key_track='KeyTrk', pb_lpf_cv='LPF', pb_hpf_cv='HPF', pb_total='T.EXT',
             pb_freq='VCO', pb_vca_in='VCA', pb_kbd_cv='KBD', pb_vco2_cv='VCO 2', pb_ext_sig='Ext', pb_eg12_trig='EG1+2', pb_eg1_trig='EG1', pb_pwm_in='PWM In', rnd_mod='Rnd Jk', filter_mode='F.Mode', sh_smooth='S&H Sm', esp_in_gain='Level',
             mix_esp='To Mix', esp_pitch_mode='Track', esp_cv_adj='CV Adj', esp_pitch_slew='Slew', esp_threshold='Thresh', esp_env_atk='Attack', esp_env_rel='Release', esp_gate_pol='Gate', esp_aud_mix='Out Lvl', v1_drift='VCO 1', v2_drift='VCO 2')
WORDS = dict(engine=['Circuit', 'Classic'], filter_rev=['REV1', 'REV2'], filter_mode=['HP+LP', 'LP', 'HP', 'Notch'], keys=['Last', 'MS20', 'Slow'], esp_pitch_mode=['Off', 'Track', 'Quant', 'MS20'], noise_color=['White', 'Pink', 'MS20'])
GROUP = dict(e2_atk=('eg2', 'attack'), e2_dcy=('eg2', 'decay'), e2_sus=('eg2', 'sustain'), e2_rel=('eg2', 'release'), e1_atk=('eg1', 'attack'), e1_rel=('eg1', 'release'), lpf_cut=('lpf', 'cutoff'), lpf_reso=('lpf', 'resonance'),
             esp_env_atk=('fol', 'attack'), esp_env_rel=('fol', 'release'))      # drawn as one picture; the roles must stand side by side on a row
BUTTONS = 'rnd_patch mutate rnd_mod reset_patch trigger'.split()                 # fired, not turned
SAME = {'v2_xmod': 'the on / off view of x_mod_amt, kept for old patches'}      # on no page
def tree():
    L = {}
    for k, title, a, b in PAGES:
        q = (a + ' ' + b).split(); L[k] = dict(name=title, knobs=q, params=list(q))
    L['root']['params'] = [dict(level=k, label=t) for k, t, *_ in PAGES[1:]]
    return dict(modes=None, levels=L)
def c_text(t):
    out = ['            "{\\"modes\\":null,\\"levels\\":{"']; L = t['levels']; e = lambda s: s.replace('"', '\\"')
    for i, (k, v) in enumerate(L.items()):
        end = ',' if i < len(L) - 1 else '}}'; J = lambda x: e(json.dumps(x, separators=(',', ':'), ensure_ascii=False))
        out += ['              "\\"%s\\":{\\"name\\":%s,"' % (k, J(v['name'])), '                "\\"knobs\\":%s,"' % J(v['knobs']), '                "\\"params\\":%s}%s"' % (J(v['params']), end)]
    return '\n'.join(out)
def params(cp): return [{k: v for k, v in c.items() if k != 'description'} for c in cp]          # what the DSP serves: the file, less the descriptions
def params_h(cp):
    out = ['/* Written by tools/ui_pages.py from src/module.json: do not edit. The host asks for it as "chain_params". */', 'static const char APHEX_CHAIN_PARAMS[] =']; L = params(cp)
    for i, c in enumerate(L):
        s = json.dumps(c, separators=(',', ':'), ensure_ascii=False).replace('\\', '\\\\').replace('"', '\\"'); out.append('    "%s%s%s"' % ('[' if i == 0 else '', s, ',' if i < len(L) - 1 else ']'))
    return '\n'.join(out) + ';\n'
if __name__ == '__main__':
    t = tree(); used = [q for v in t['levels'].values() for q in v['knobs']]
    p = 'src/module.json'; m = open(p, encoding='utf8', newline='').read(); nl = '\r\n' if '\r\n' in m else '\n'; m = m.replace('\r\n', '\n')
    keys = [c['key'] for c in json.loads(m)['capabilities']['chain_params']]
    assert len(used) == len(set(used)) and set(used) | set(SAME) == set(keys), (set(keys) ^ set(used), [q for q in used if used.count(q) > 1])
    assert all(len(v['knobs']) <= 8 for v in t['levels'].values())
    J = lambda x: json.dumps(x, separators=(',', ':'), ensure_ascii=False); rows = []
    for k, v in t['levels'].items(): rows.append('        %s: {\n          "name": %s,\n          "knobs": %s,\n          "params": %s\n        }' % (J(k), J(v['name']), J(v['knobs']), J(v['params'])))
    a = m.index('    "ui_hierarchy": {'); b = m.index('    "chain_params": ['); m = m[:a] + '    "ui_hierarchy": {\n      "modes": null,\n      "levels": {\n' + ',\n'.join(rows) + '\n      }\n    },\n' + m[b:]
    for k, n in NAMES.items():
        m, c = re.subn(r'(\{"key":"%s","name":")[^"]*' % k, lambda r: r.group(1) + n, m); assert c == 1, k
    def extra(r):                                       # one chain_params entry per line: these fields go right behind the name
        k = r.group(1); s = r.group(0); s = re.sub(r',"(short_name|short_options|viz|access)":(\{[^}]*\}|\[[^\]]*\]|"[^"]*")', '', s); f = ''
        if k in SHORT: f += ',"short_name":' + J(SHORT[k])
        if k in WORDS: f += ',"short_options":' + J(WORDS[k])
        if k in GROUP: f += ',"viz":' + J(dict(group=GROUP[k][0], role=GROUP[k][1]))
        if k in BUTTONS: f += ',"access":"write"'
        return re.sub(r'("name":"[^"]*")', lambda q: q.group(1) + f, s, count=1)
    m = re.sub(r'\{"key":"(\w+)","name":[^\n]*', extra, m)
    for c in json.loads(m)['capabilities']['chain_params']:
        assert c['key'] not in WORDS or len(WORDS[c['key']]) == len(c['options']), c['key']
        for s in ('short_name', 'viz', 'access'): assert (s in c) == (c['key'] in dict(short_name=SHORT, viz=GROUP, access=BUTTONS)[s]), (c['key'], s)
    open(p, 'w', encoding='utf8', newline='').write(m.replace('\n', nl))
    open('src/dsp/ui_params.h', 'w', encoding='utf8', newline='\n').write(params_h(json.loads(m)['capabilities']['chain_params']))
    p = 'src/dsp/aphex.c'; s = open(p, encoding='utf8').read(); a = s.index('            "{\\"modes\\":null'); b = s.index(');', a)
    open(p, 'w', encoding='utf8', newline='\n').write(s[:a] + c_text(t) + s[b:])
    print('%d pages, %d parameters' % (len(PAGES), len(used)))
