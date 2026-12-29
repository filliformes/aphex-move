#!/usr/bin/env python3
"""esp_compare.py - src/dsp/ms20/ms_esp.h against esp_sim.py, same input samples.    Filliformes, MIT
    tests/esp_check <folder>      writes the signals (float32: line-in, two amplifier samples, IC5, IC3, ENV OUT, trigger)
    python -I tools/circuits/esp_compare.py <folder>
(a) the recipe in double precision, fed through the same half-band: what single precision and the rewriting cost
(b) the reference chain at 176.4 kHz: what the C code differs from the circuit"""
import importlib.util, os, sys, math
import numpy as np
sp = importlib.util.spec_from_file_location('esp_sim', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'esp_sim.py')); E = importlib.util.module_from_spec(sp); sp.loader.exec_module(E)
FS, FR, db = E.FS, E.FR, E.db
HB = [0.061330312, 0.218286916, 0.412658581, 0.59520163, 0.744016175, 0.859695844, 0.954705465]

def hb_up(x):
    """ms_hb_up, both all-pass chains, by FFT"""
    n = len(x); m = 1 << int(math.ceil(math.log2(n + 4096))); z = np.exp(-2j * np.pi * np.arange(m // 2 + 1) / m); X = np.fft.rfft(x, m); o = np.empty(2 * n)
    for k in (0, 1):
        H = np.ones(len(z), complex)
        for c in HB[k::2]: H = H * (c + z) / (1 + c * z)
        o[k::2] = np.fft.irfft(X * H, m)[:n]
    return o
def rms(v): return float(np.sqrt(np.mean(np.square(v))))
def align(a, b, reach=24):
    """shift of b (in its samples) that matches a best, with a parabola between samples"""
    s = slice(len(a) // 4, len(a) * 3 // 4); r = [np.dot(a[s], np.roll(b, k)[s]) for k in range(-reach, reach + 1)]; i = int(np.argmax(r)); return i - reach
def shift(v, k): return np.concatenate([np.zeros(k), v[:len(v) - k]]) if k >= 0 else np.concatenate([v[-k:], np.zeros(-k)])
def level(a, b): return db(rms(a - b) / (rms(b) + 1e-30))
def trig(v): return np.flatnonzero(np.diff(v, prepend=0))

d = sys.argv[1]; worst = [-999.] * 2; wc = [0.] * 2
print("                (a) against the recipe in double precision                      (b) against the reference at 176.4 kHz")
print("signal      AMP OUT dB   IC5 dB   IC3 cents med/95%%/max   ENV dB  trigger    AMP OUT dB (under 8 kHz)   IC3 cents med/95%   ENV dB rms   trigger ms")
for l in open(os.path.join(d, 'index.txt')):
    n, x, lo, hi, ms10 = l.split(); x, lo, hi, ms10 = float(x), float(lo), float(hi), int(ms10)
    D = np.fromfile(os.path.join(d, n + '.f32'), np.float32).reshape(-1, 7).astype(float); u = np.float32(D[:, 0]).astype(float) * E.VREF
    f = np.minimum(np.arange(len(u)) / 128., 1)                                          # the header fades a start in
    c88 = D[:, 1:3].reshape(-1); u88, u176 = hb_up(u) * np.repeat(f, 2), E.resample(u, 4, 1) * np.interp(np.arange(4 * len(u)) / 4 - 1.5, np.arange(len(u)), f)
    lp = lambda v, fs, fc=8000.: np.fft.irfft(np.fft.rfft(v) * (np.fft.rfftfreq(len(v), 1 / fs) < fc), len(v))
    if ms10:
        g = 1 / (1 / max(x * 1e6, 1.) + 1e-6) / (4700 + (1 - x) * 1e6); q = E.analog(u176, lambda f: g / (1 + 1j * f * (1 + g) / 3e6), FR); ref = -np.clip(q, -13.5, 13.5) * 47 / 4747
        A = lp(E.resample(c88, 2, 1)[:len(ref)], FR); B = lp(ref, FR); k = align(A, B); print("%-10s  MS-10 input into the filter, against the reference under 8 kHz: %.1f dB (clipped %.0f %% of the time)" % (n, level(A[2000:-2000], np.roll(B, k)[2000:-2000]), 100 * np.mean(abs(q) > 13.5))); continue
    vb = E.amp(u88, x, 2 * FS, adaa=True); m = 0.5 * (vb[0::2] + vb[1::2]); e = E.Esp(lo, hi, .1); o = np.array([e.step(v) for v in m.tolist()])
    ok = o[:, 1] > .3; ct = 1200 * np.log2(np.maximum(D[ok, 4], 1e-3) / o[ok, 1]) if ok.any() else np.zeros(1); ta, tb = trig(D[:, 6]), trig(o[:, 3])
    a = (level(c88, vb * 2.7 / 24.7), level(D[:, 3], o[:, 0]), np.median(ct), np.percentile(abs(ct), 95), abs(ct).max(), db((D[:, 5] + .02) / (o[:, 2] + .02)))
    vr = E.amp(u176, x, FR); c1 = E.follower(vr, FR); v = E.bandpass(vr, lo, hi); ed = E.edges(v, FR); cv = E.averager(E.pulses(ed, len(v), FR), lo, FR); en = np.minimum(c1, 6.75); ev = E.gate(c1, .1, FR)
    A = E.resample(c88, 2, 1)[:len(vr)]; B = vr * 2.7 / 24.7; k = align(lp(A, FR), lp(B, FR)); s = slice(2000, -2000); L8 = level(lp(A, FR)[s], np.roll(lp(B, FR), k)[s])
    j = k + 2; cvr = shift(cv, j)[2::4][:len(D)]; er = shift(en, j)[2::4][:len(D)]; ok = cvr > .3; cr = 1200 * np.log2(np.maximum(D[ok, 4], 1e-3) / cvr[ok]) if ok.any() else np.zeros(1); de = db((D[:, 5] + .02) / (er + .02))
    print("%-10s  %7.1f   %7.1f   %+6.3f %6.3f %7.3f   %7.4f  %s     %7.1f                    %+6.2f %6.2f        %6.3f       %s" % (n, a[0], a[1], a[2], a[3], a[4], abs(a[5]).max(), "same" if len(ta) == len(tb) and (ta == tb).all() else "%s / %s" % (ta[:4], tb[:4]), L8, np.median(cr), np.percentile(abs(cr), 95), rms(de), " ".join("%+.2f" % (1e3 * (p / FS - t - j / FR)) for p, (t, _) in zip(ta, ev[:4]))))
    worst[0] = max(worst[0], a[0]); wc[0] = max(wc[0], abs(a[4]))
    for lab, sel in (("", slice(len(D) // 4, None)),):
        P, Q = c88[len(c88) // 4:], vr[len(vr) // 4:]; print("            time above zero at the amplifier: C %.2f %%, reference %.2f %%, input %.2f %%" % (100 * np.mean(P > 0), 100 * np.mean(Q > 0), 100 * np.mean(u176[len(vr) // 4:] > 0)))
print("largest difference from the recipe in double precision: AMP OUT %.1f dB, IC3 %.3f cents" % (worst[0], wc[0]))

print("both op-amps on their rails, against the nodal simulation (six nodes, Newton, 4558 with its own bandwidth), 176.4 kHz:")
duty = lambda v: 100 * np.mean(v[len(v) // 3:] > 0)
for n, x in (("voicehot", .75), ("sawfuzz", 1.)):
    D = np.fromfile(os.path.join(d, n + '.f32'), np.float32).reshape(-1, 7).astype(float)[:2646]; u = D[:, 0] * E.VREF; f = np.minimum(np.arange(len(u)) / 128., 1)
    u176 = E.resample(u, 4, 1) * np.interp(np.arange(4 * len(u)) / 4 - 1.5, np.arange(len(u)), f); c = E.resample(D[:, 1:3].reshape(-1), 2, 1)[:len(u176)] * 24.7 / 2.7; w = E.amp_nodal(u176, x, FR); r = E.amp(u176, x, FR); k = align(c, w); s = slice(1200, -400)
    print("   %-9s level %.2f: rms difference C - nodal %.2f V, amp() at 176.4 kHz - nodal %.2f V, of 13.5; time above zero: C %.2f, amp() %.2f, nodal %.2f %%" % (n, x, rms(c[s] - np.roll(w, k)[s]), rms(r[s] - w[s]), duty(D[:, 1:3].reshape(-1)), duty(r), duty(w)))
def sh(fs, a, dur=1.): t = np.arange(int(fs * dur)) / fs; return a * (np.sin(2 * np.pi * 200 * t) + .5 * np.sin(4 * np.pi * 200 * t + 1)) * np.minimum(t / 1e-4, 1)
print("time above zero from 0.5 to 1 s, for lines 7 and 7b: " + "; ".join("level %g: %s" % (x, ", ".join("%.1f kHz %.2f %%" % (fs / 1e3, 100 * np.mean(E.amp(sh(fs, a), x, fs, adaa=ad)[int(fs / 2):] > 0)) for fs, ad in ((88200., True), (FR, False), (4 * 88200., False)))) for x, a in ((.5, 1.5), (1., .5))))
