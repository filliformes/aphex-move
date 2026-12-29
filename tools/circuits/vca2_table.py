"""vca2_table.py - writes src/dsp/ms20/ms_vca2_table.h, the VCA of the later MS-20 (board KLM-307, docs/circuits/audio.md 5.11).

    python -I tools/circuits/vca2_table.py            writes the header and prints the errors, 5 s, numpy only
    python -I tools/circuits/vca2_table.py check      prints the errors only

The curve of the pair Q3, Q4 is solved as pair_cur() of the document does. Each row, one envelope voltage, is a polynomial of degree 11 in
X = w / sqrt(1 + w^2), w = v18 / 16 / (5 VT): smooth, so no kinks, and it ends by itself on both sides. It holds from -3 to +13.5 V at node
18; the low-pass gives -2.8 to +13. Rows are close where the VCA opens and far apart where it is nearly linear. Filliformes, MIT.
"""
import os, sys
import numpy as np

VT, IS, BF, BR, RS, RBT = .02585, 7e-14, 350., 4.5, 206.25, 330909.1       # Q3, Q4; R38 with R39; R45 240k + R47 with R48
LH, DEG, LO, HI = 5 * VT, 11, -3 / 16., 13.5 / 16
VEG = np.concatenate([.25 + np.arange(24) / 32., 1 + np.arange(8) / 8., 2 + np.arange(4) / 4., 3 + np.arange(9) / 2.])      # ms_vca_row_volts()
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "src", "dsp", "ms20", "ms_vca2_table.h")

def current(vs, vbt, ve=0.):
    """current into C8 for the divided signal vs, the open voltage vbt behind the base resistor and the emitter node at ve"""
    lo, hi = np.minimum(vs, 0) - .001, np.maximum(vs, 0) + .02; e = np.exp(-ve / VT)
    for _ in range(48):                                                   # bisection on Q3's collector
        vc = .5 * (lo + hi); p = np.exp(-vc / VT); K = RBT * IS * (2 * e / BF + (1 + p) / BR); y = np.maximum(np.minimum(vbt / VT, np.log((vbt + .2) / K)), -20.)
        for _ in range(8): E = K * np.exp(y); y = y - (E + VT * y - vbt) / (E + VT)                    # Newton: base voltage over VT
        F = IS * np.exp(y); up = vc + RS * F * (e - p * (1 + 1 / BR)) > vs; hi, lo = np.where(up, vc, hi), np.where(up, lo, vc)
    return F * (2 * e * (1 + 1 / BF) - p - 1)

squeeze = lambda vs: vs / LH / np.sqrt(1 + (vs / LH) ** 2)
def row(veg):
    """12 coefficients, near-minimax, small currents weighted up; then the conductance seen from C8"""
    a, b, vbt = squeeze(LO), squeeze(HI), veg / 1.1; X = .5 * (a + b) + .5 * (b - a) * np.cos(np.pi * (np.arange(401) + .5) / 401)
    I = current(LH * X / np.sqrt(1 - X * X), vbt); u = 1 / (.12 * np.abs(I).max() + np.abs(I)); w = u.copy(); A = np.vander(X, DEG + 1, increasing=True)
    for _ in range(150):
        c = np.linalg.lstsq(A * w[:, None], I * w, rcond=None)[0]; e = np.abs(A @ c - I) * u; w *= (e / e.max() + .03) ** .2; w /= w.max()
    z = np.zeros(1); return np.append(c, (current(z, vbt, -1e-4) - current(z, vbt, 1e-4)) / 2e-4)

def check(T):
    v = np.concatenate([np.linspace(-2.8, 3, 581), np.linspace(3, 13, 101)]); X = squeeze(v / 16); dB = lambda x: 20 * np.log10(x)
    print("envelope: worst error of the curve, dB under its largest value, for node 18 at -2.8 to 13 V and within +-1.2 V; conductance, %")
    for g in (.4, .45, .5, .55, .61, .7, .8, .9, 1.03, 1.3, 1.62, 2.1, 2.6, 3.2, 3.75, 4.25, 5., 5.4, 6.25):
        k = np.searchsorted(VEG, g, side="right") - 1; f = (g - VEG[k]) / (VEG[k + 1] - VEG[k]); c = T[k] + f * (T[k + 1] - T[k]); I = current(v / 16, g / 1.1); e = np.abs(np.polyval(c[DEG::-1], X) - I); s = np.abs(v) <= 1.2
        z = np.zeros(1); G = (current(z, g / 1.1, -1e-4) - current(z, g / 1.1, 1e-4))[0] / 2e-4
        print("  %.2f V: %5.0f %5.0f   %+.2f" % (g, dB(e.max() / np.abs(I).max()), dB(e[s].max() / np.abs(I[s]).max()), 100 * (c[-1] / G - 1)))

def main():
    T = np.array([row(g) for g in VEG], dtype=np.float32); check(T.astype(float))
    if "check" in sys.argv[1:]: return
    num = lambda x: ("%.8ge0f" % x if x == int(x) else "%.8gf" % x).replace("0e0f", "0.0f")
    with open(OUT, "w", newline="\n") as f:
        f.write("/* ms_vca2_table.h - VCA of the later MS-20 (KLM-307): Q3 Q4 R38 R39 R45 R47 R48. Made by tools/circuits/vca2_table.py, do not edit.\n"
                " * One row per envelope voltage (ms_vca_row_volts in ms_audio.h): 12 coefficients of the current into C8, amperes, in powers of\n"
                " * X = w / sqrt(1 + w w), w = volts at node 18 / 16 / 0.12925; then the conductance seen from C8, siemens.\n"
                " * Author: Filliformes. License: MIT. */\n#ifndef MS_VCA2_TABLE_H\n#define MS_VCA2_TABLE_H\n\nstatic const float ms_vca2_table[%d][%d] = {\n" % T.shape)
        for g, r in zip(VEG, T):
            q = [num(float(x)) for x in r]; f.write("    /* %.5g V */\n    { %s,\n      %s,\n      %s },\n" % (g, ", ".join(q[:5]), ", ".join(q[5:9]), ", ".join(q[9:])))
        f.write("};\n\n#endif\n")
    print("%d rows of %d, %d bytes -> %s" % (T.shape + (T.nbytes, os.path.normpath(OUT))))

if __name__ == "__main__": main()
