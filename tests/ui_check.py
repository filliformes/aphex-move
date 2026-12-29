"""ui_check.py: the menus written in aphex.c and in module.json agree, and every enum list matches the C tables. Run from the repo. Author: Filliformes, MIT"""
import re, json
c = open('src/dsp/aphex.c', encoding='utf8').read(); m = json.load(open('src/module.json', encoding='utf8'))['capabilities']
a = c.index('"{\\"modes\\":null'); b = c.index(');', a)
C = json.loads(''.join(re.findall(r'"((?:[^"\\]|\\.)*)"', c[a:b])).replace('\\"', '"'))['levels']; J = m['ui_hierarchy']['levels']
P = {x['key']: x for x in m['chain_params']}; bad = 0
for k in C:
    for f in ('knobs', 'params'):
        if C[k][f] != J[k][f]: print('FAIL menu', k, f); bad += 1
    for q in C[k]['params'] + C[k]['knobs']:
        if isinstance(q, str) and q not in P: print('FAIL no chain_param', q); bad += 1
T = {n: re.findall(r'"([^"]*)"', s) for n, s in re.findall(r'static const char \*(\w+)\[\w+\]\s*=\s*\{(.*?)\};', c, re.S)}
E = dict(engine='ENGINE_NAMES', keys='KEYS_NAMES', bass='BASS_NAMES', noise_color='NOISE_NAMES', esp_pitch_mode='ESP_PITCH_MODES', filter_mode='FILT_MODE_NAMES', filter_rev='FILT_REV_NAMES', v1_wave='V1_WAVE_NAMES', v2_wave='V2_WAVE_NAMES',
         v1_pitch='V1_SCALE_NAMES', v2_pitch='V2_SCALE_NAMES', pb_kbd_cv='PB_JACK_NAMES_KBD', pb_total='PB_JACK_NAMES_TOTAL', pb_freq='PB_JACK_NAMES_FREQ', pb_hpf_cv='PB_JACK_NAMES_HPF', pb_lpf_cv='PB_JACK_NAMES_LPF',
         pb_vca_in='PB_JACK_NAMES_VCA', pb_pwm_in='PB_JACK_NAMES_PWM', pb_ext_sig='PB_JACK_NAMES_EXTSIG', pb_vco2_cv='PB_JACK_NAMES_VCO2CV', pb_eg1_trig='PB_JACK_NAMES_EG1TRIG', pb_eg12_trig='PB_JACK_NAMES_EG12TRIG', preset='PRESET_NAMES')
for k, n in E.items():
    if P[k]['options'] != T[n]: print('FAIL enum', k, P[k]['options'], T[n]); bad += 1
print('FAILED' if bad else 'menus and %d enums agree' % len(E)); raise SystemExit(bad > 0)
