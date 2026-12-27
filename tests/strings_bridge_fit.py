"""Fit of the bridge modes used by src/strings_dsp.cpp (kBridge) to a measured cello.

    python tests/strings_bridge_fit.py

Reads docs/Strings/data/cello_bridge_admittance.csv (magnitude of the admittance at a string notch, read
from a published figure) and fits twenty modes with positive mobility:

    Y(f) = sum A (i f h / q) / (h^2 - f^2 + i f h / q)

Up to 700 Hz every detail is followed. Above 1.2 kHz, where modes overlap, only the level smoothed over a
third of an octave. The best of fourteen fits from slightly different starting points is kept and
compared with the table in the source. The fit knows nothing about decay times. As an independent test
the source table predicts the Q of the open C and D strings, which was measured on the same cello.

The source table came from the same fit on the curve before it was thinned to 1200 points. The two agree
within 5 % in frequency and mobility, except for one weak mode near 900 Hz.

Needs numpy and scipy. Takes two or three minutes.
"""
import os
import re

import numpy as np
from scipy.optimize import least_squares

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "..", "docs", "Strings", "data")

START = [(97.2, 33, .0156), (189.3, 45, .0708), (191, 38, .0419), (199.8, 21, .0388), (277.8, 16, .0045), (315.3, 35, .0452),
         (330.4, 50, .0107), (368.7, 36, .0356), (388, 27, .0459), (434.7, 41, .0878), (542.3, 18, .0324), (590, 30, .008),
         (646.8, 46, .021), (731, 7, .0198), (815, 30, .015), (853, 25, .0294), (965.6, 21, .0327), (1083, 5.8, .0269),
         (1720, 2.4, .0081), (2043.8, 3.4, .0163)]

# Strings: Hz, kg/m, EI (N m^2), and loss coefficients refitted to the points of Fig. 1 of the paper.
STRINGS = {"C": (65.406, 16.14e-3, 6.20e-4, 24.9e-5, .131, 9.57e-2), "D": (146.832, 3.31e-3, 2.48e-4, 46.3e-5, .196, 21.9e-2)}


def read(name):
    rows = [line.strip().split(",") for line in open(os.path.join(DATA, name)) if line.strip() and not line.startswith("#")]
    return rows[1:]


def admittance(p, f):
    h, q, a = np.exp(p[0::3]), np.exp(p[1::3]), np.exp(p[2::3])
    return sum(a[i] * (1j * f * h[i] / q[i]) / (h[i] ** 2 - f ** 2 + 1j * f * h[i] / q[i]) for i in range(len(h)))


def pack(rows):
    return np.array([v for r in rows for v in np.log(r)])


def pack(rows):
    return np.array([v for r in rows for v in np.log(r)])


def source_table():
    text = open(os.path.join(HERE, "..", "src", "strings_dsp.cpp"), encoding="utf-8").read()
    block = text[text.index("const BridgeMode kBridge["):]
    block = block[block.index("= {") + 3:block.index("};")]
    return pack([[float(v) for v in row.split(",")[:3]] for row in re.findall(r"\{([^{}]+)\}", block)])


def fit():
    rows = np.array(read("cello_bridge_admittance.csv"), float)
    f = np.geomspace(91., 6500., 1400)
    lf = np.log(f)
    y = np.exp(np.interp(lf, np.log(rows[:, 0]), np.log(rows[:, 1])))
    smooth = np.array([np.exp(np.mean(np.log(y[abs(lf - x) < .16]))) for x in lf])
    mix = np.clip((lf - np.log(700)) / np.log(1200 / 700), 0, 1)
    target = np.exp((1 - mix) * np.log(y) + mix * np.log(smooth))
    weight = np.where(f < 700, 1., np.where(f < 2500, .7, .4))
    best, rng = None, np.random.default_rng(1)
    for attempt in range(14):
        jitter = lambda width: np.exp(width * rng.normal() * (attempt > 0))
        start = [(h * jitter(.03), q * jitter(.3), a * jitter(.3)) for h, q, a in START]
        low = pack([(h * np.exp(-.25), .8, 1e-4) for h, q, a in start])
        high = pack([(h * np.exp(.25), 60., .4) for h, q, a in start])
        result = least_squares(lambda p: weight * (np.log(abs(admittance(p, f))) - np.log(target)), np.clip(pack(start), low + 1e-6, high - 1e-6),
                               bounds=(low, high), loss="soft_l1", f_scale=.3, max_nfev=400)
        if best is None or result.cost < best.cost:
            best = result
    return best.x, f, target


def intrinsic_q(name, f):
    f0, rho, ei, friction, air, bending = STRINGS[name]
    c = 2 * .69 * f0
    w = 2 * np.pi * f
    b = ei * (w / c) ** 2 / (rho * c * c)
    return 1. / np.minimum(1. / 150., (friction + air / w + bending * b) / (1 + b) + 1. / 1200.)


if __name__ == "__main__":
    p, f, target = fit()
    source = source_table()
    a, b = np.argsort(p[0::3]), np.argsort(source[0::3])
    print("              fit                        source")
    print("Hz       Q     mobility (s/kg)   Hz       Q     mobility")
    for i, j in zip(a, b):
        print("%7.1f %5.1f %.4f          %7.1f %5.1f %.4f" % (*np.exp(p[3 * i:3 * i + 3]), *np.exp(source[3 * j:3 * j + 3])))
    curves = [abs(admittance(x, f)) for x in (p, source)]
    print("\nband (Hz)      measured  fit     source  rms error of the source table")
    for lo, hi in ((90, 130), (130, 160), (160, 200), (200, 240), (240, 300), (300, 500), (500, 700), (700, 1200), (1200, 2500), (2500, 6500)):
        band = (f >= lo) & (f < hi)
        print("%5d-%-5d     %.4f    %.4f  %.4f  %2.0f %%" % (lo, hi, *(np.exp(np.log(y[band]).mean()) for y in (target, *curves)),
                                                              100 * np.sqrt(np.mean(np.log(curves[1][band] / target[band]) ** 2))))
    print("\nopen strings on the same cello: Q measured / predicted from the source table (first-order formula)")
    for name in STRINGS:
        f0, rho = STRINGS[name][:2]
        z = rho * 2 * .69 * f0
        line = []
        for s, hz, q in read("cello_open_string_q.csv"):
            if s == name and len(line) < 12:
                hz, n = float(hz), max(1, round(float(hz) / f0))
                predicted = 1 / (1 / intrinsic_q(name, hz) + 2 * z * admittance(source, np.array([hz])).real[0] / (np.pi * n))
                line.append("%s/%.0f" % (q, predicted))
        print(" ", name, " ".join(line))