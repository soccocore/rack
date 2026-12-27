"""Plots of the R8.2 Strings diagnostics. Usage: python strings_plots_r82.py <diagnostics-dir> <plots-dir>
Needs numpy and matplotlib. Reads only the CSV and WAV files written by strings-diagnostics."""
import csv
import os
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

SRC, OUT = sys.argv[1], sys.argv[2]
os.makedirs(OUT, exist_ok=True)
STRINGS = ["C", "G", "D", "A"]
COLORS = {"C": "#1f4e5f", "G": "#2a9d8f", "D": "#e9a23b", "A": "#c8553d"}
plt.rcParams.update({"font.size": 9, "axes.spines.top": False, "axes.spines.right": False, "axes.grid": True, "grid.alpha": .25, "figure.dpi": 130})


def rows(name):
    p = os.path.join(SRC, name)
    if not os.path.exists(p):
        return []
    with open(p, newline="") as f:
        return list(csv.DictReader(f))


def num(r, key):
    try:
        return float(r[key])
    except (ValueError, TypeError):
        return float("nan")


def save(fig, name):
    fig.tight_layout()
    fig.savefig(os.path.join(OUT, name))
    plt.close(fig)
    print("wrote", name)


def med(data, x, y, **match):
    pick = [r for r in data if all(r[k] == v for k, v in match.items())]
    xs = sorted({num(r, x) for r in pick})
    return np.array(xs), np.array([np.nanmedian([num(r, y) for r in pick if num(r, x) == v]) for v in xs])


def position():
    d = rows("position_sweep.csv")
    if not d:
        return
    panels = [("slips_per_period", "slips per period", "log"), ("fundamental_share", "fundamental re whole sound, dB", None), ("upper_share", "share above the 8th partial", None),
              ("centroid_over_f0", "spectral centroid / fundamental", "log"), ("level_dBA", "level re ordinario, dB(A)", None), ("force_N", "bow force, N", None)]
    fig, ax = plt.subplots(2, 3, figsize=(12, 6.6))
    for a, (key, label, scale) in zip(ax.flat, panels):
        for s in STRINGS:
            for rng, style in (("ELEC", ":"), ("CONT", "-")):
                x, y = med(d, "technique", key, condition="automatic", range=rng, string=s)
                if key == "level_dBA":
                    y = y - y[np.argmin(abs(x))]
                if key == "fundamental_share":
                    y = 10. * np.log10(np.maximum(y, 1e-6))
                a.plot(x, y, style, color=COLORS[s], lw=1.6 if style == "-" else 1., label=s if style == "-" else None)
        if scale:
            a.set_yscale(scale)
        a.axvspan(-.45, .42, color="#999", alpha=.13, lw=0)
        a.set_xlabel("technique")
        a.set_title(label)
    ax[0, 0].legend(title="string", ncol=2)
    fig.suptitle("POSITION as a technique: -1 extreme sul tasto, 0 ordinario, +1 molto sul ponticello\nmedians of three notes per string; shaded: reach of CLASS, solid: CONT, dotted: ELEC", fontsize=11)
    save(fig, "position_continuum.png")

    old = rows("position_r811.csv")
    fig, ax = plt.subplots(1, 3, figsize=(12, 3.6))
    low, high = [r for r in old if num(r, "hz") < 125], [r for r in old if num(r, "hz") >= 125]
    for a, key, label in zip(ax, ["fundamental_share", "upper_share", "centroid_over_f0"], ["share of the fundamental", "share above the 8th partial", "centroid / fundamental"]):
        for part, c, n in ((low, "#777", "C2-B2"), (high, "#bbb", "D3-F#4")):
            xs = sorted({num(r, "knob") for r in part})
            a.plot(xs, [np.nanmedian([num(r, key) for r in part if num(r, "knob") == x]) for x in xs], "--", color=c, label="R8.1.1 " + n)
        for part, c, n in ((("C", "G"), "#1f4e5f", "C, G strings"), (("D", "A"), "#c8553d", "D, A strings")):
            pick = [r for r in d if r["condition"] == "automatic" and r["range"] == "CONT" and r["string"] in part]
            xs = sorted({num(r, "knob") for r in pick})
            a.plot(xs, [np.nanmedian([num(r, key) for r in pick if num(r, "knob") == x]) for x in xs], color=c, label="R8.2 CONT " + n)
        a.set_xlabel("POSITION knob")
        a.set_title(label)
    ax[2].set_yscale("log")
    ax[0].legend(fontsize=7.5)
    save(fig, "position_r811_vs_r82.png")

    conditions = ["automatic", "adaptation 0", "adaptation 1", "force x0.6", "force x1.6", "speed x0.5", "speed x2", "hair 2 mm", "hair 16 mm", "position replaced"]
    fig, ax = plt.subplots(2, 5, figsize=(14, 5.4), sharex=True, sharey=True)
    for a, c in zip(ax.flat, conditions):
        for s in STRINGS:
            x, y = med(d, "technique", "upper_share", condition=c, range="CONT", string=s)
            a.plot(x, y, color=COLORS[s], label=s)
        a.set_title(c)
    ax[0, 0].legend(ncol=2, title="string")
    fig.suptitle("Share of energy above the 8th partial against technique (CONT) under different conditions")
    save(fig, "position_conditions.png")


def regimes():
    d = [r for r in rows("regime_map.csv") if num(r, "speed_m_s") == .15]
    if not d:
        return
    fig, ax = plt.subplots(1, 4, figsize=(14, 4.1), sharey=True)
    for a, s in zip(ax, STRINGS):
        pick = [r for r in d if r["string"] == s]
        betas, phis = sorted({num(r, "beta") for r in pick}), sorted({num(r, "force_over_schelleng_max") for r in pick})
        z = np.array([[np.nanmedian([num(r, "slips_per_period") for r in pick if num(r, "beta") == b and num(r, "force_over_schelleng_max") == p]) for b in betas] for p in phis])
        m = a.pcolormesh(range(len(betas) + 1), range(len(phis) + 1), np.log2(np.clip(z, .25, 32)), cmap="viridis", vmin=-1, vmax=4.5)
        a.set_xticks(np.arange(len(betas)) + .5, ["%.3g" % b for b in betas], rotation=60)
        a.set_yticks(np.arange(len(phis)) + .5, ["%.2f" % p for p in phis])
        for i in range(len(phis)):
            for j in range(len(betas)):
                a.text(j + .5, i + .5, "%.0f" % z[i, j] if z[i, j] >= 9.5 else "%.1f" % z[i, j], ha="center", va="center", fontsize=5.6, color="white" if z[i, j] < 6 else "black")
        a.set_title(s + " string")
        a.set_xlabel("contact point beta (bridge at the left)")
        a.grid(False)
    ax[0].set_ylabel("bow force / Schelleng maximum")
    fig.suptitle("Slips per period, instrument alone, constant gesture at 0.15 m/s (1 = ordinary Helmholtz motion)")
    save(fig, "regime_map.png")


def tuning():
    d = rows("tuning_audit.csv")
    if not d:
        return
    groups = []
    for r in d:
        if r["group"] not in groups:
            groups.append(r["group"])
    fig, ax = plt.subplots(1, 2, figsize=(13, 4.4), gridspec_kw={"width_ratios": [1.4, 1]})
    pick = [r for r in d if r["group"] == "equal temperament"]
    x = [num(r, "hz") for r in pick]
    ax[0].plot(x, [num(r, "r811_acoustic_error_cents") for r in pick], "o--", ms=3, color="#999", label="R8.1.1")
    ax[0].plot(x, [num(r, "bowed_error_0.15_0.5s_cents") for r in pick], ".", ms=5, color="#e9a23b", label="R8.2, 0.15 to 0.5 s after the attack")
    ax[0].plot(x, [num(r, "acoustic_error_settled_cents") for r in pick], "o-", ms=3, color="#1f4e5f", label="R8.2, settled (3 to 5 s)")
    ax[0].set_xscale("log")
    ax[0].set_ylim(-8, 8)
    ax[0].set_xlabel("requested pitch, Hz")
    ax[0].set_ylabel("sounding pitch error, cents")
    ax[0].set_title("Sustained notes C2 to C6, Automatic, humanization off")
    ax[0].legend()
    mean = lambda g, k: np.nanmean([abs(num(r, k)) for r in d if r["group"] == g])
    y = np.arange(len(groups))
    ax[1].barh(y + .2, [mean(g, "r811_acoustic_error_cents") for g in groups], .38, color="#bbb", label="R8.1.1")
    ax[1].barh(y - .2, [mean(g, "acoustic_error_settled_cents") for g in groups], .38, color="#1f4e5f", label="R8.2")
    ax[1].set_yticks(y, groups)
    ax[1].invert_yaxis()
    ax[1].set_xlabel("mean |error|, cents (acoustic, settled)")
    ax[1].legend()
    save(fig, "tuning.png")


def sympathetic():
    d = rows("sympathetic_trace.csv")
    if not d:
        return
    fig, ax = plt.subplots(1, 2, figsize=(12, 3.8), sharey=True)
    for a, k in zip(ax, ["natural", "suppressed"]):
        pick = [r for r in d if r["setting"] == k]
        t = [num(r, "time_s") for r in pick]
        for s in STRINGS:
            a.semilogy(t, [max(1e-12, num(r, "energy_%s_J" % s)) for r in pick], color=COLORS[s], label=s)
        a.axvline(3, color="k", lw=.6)
        a.set_title("unplayed strings " + k)
        a.set_xlabel("s (bow leaves at 3 s)")
    ax[0].set_ylabel("vibrational energy, J")
    ax[0].set_ylim(1e-10, 1e-2)
    ax[0].legend(title="string", ncol=2)
    fig.suptitle("G2 bowed on the stopped C string: the open G answers through the bridge")
    save(fig, "sympathetic.png")


def crossing():
    d = rows("crossing_trace.csv")
    if not d:
        return
    t = [num(r, "time_ms") for r in d]
    fig, ax = plt.subplots(3, 1, figsize=(8, 6.6), sharex=True)
    for s in "GDA":
        ax[0].plot(t, [num(r, "force_%s_N" % s) for r in d], color=COLORS[s], label=s)
        ax[1].semilogy(t, [max(1e-9, num(r, "energy_%s_J" % s)) for r in d], color=COLORS[s])
    ax[2].plot(t, [num(r, "hz_D") for r in d], color=COLORS["D"])
    ax[2].plot(t, [num(r, "hz_A") for r in d], color=COLORS["A"])
    ax[0].set_ylabel("bow force, N")
    ax[1].set_ylabel("string energy, J")
    ax[2].set_ylabel("frequency set by\nthe finger, Hz")
    ax[2].set_xlabel("ms after the request")
    ax[0].legend(title="string")
    fig.suptitle("Legato crossing F#3 (D string) to B3 (A string): one bow, two strings, no slide")
    save(fig, "crossing.png")


def inclination():
    d = rows("inclination.csv")
    if not d:
        return
    fig, ax = plt.subplots(1, 4, figsize=(14, 3.4), sharex=True)
    for a, f in zip(ax, sorted({num(r, "force_N") for r in d})):
        pick = [r for r in d if num(r, "force_N") == f]
        for s in STRINGS:
            a.plot([num(r, "inclination_strings") for r in pick], [num(r, "force_%s_N" % s) for r in pick], color=COLORS[s], label=s)
        a.set_title("total bow force %g N" % f)
        a.set_xlabel("inclination (0 C, 1 G, 2 D, 3 A)")
    ax[0].set_ylabel("force on each string, N")
    ax[0].legend(ncol=2)
    save(fig, "inclination.png")


def strings_and_bridge():
    """Two measurements on one real cello against the model: decay of open strings, bridge mobility."""
    d, b = rows("open_string_q.csv"), rows("bridge_admittance.csv")
    if not d or not b:
        return
    data = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "docs", "Strings", "data")
    read = lambda n: list(csv.DictReader(line for line in open(os.path.join(data, n)) if not line.startswith("#")))
    fig, ax = plt.subplots(1, 3, figsize=(13, 4))
    for a, s in zip(ax, "CD"):
        real = [r for r in read("cello_open_string_q.csv") if r["string"] == s and num(r, "hz") < 13 * num(d[0 if s == "C" else 24], "hz")]
        a.semilogy([num(r, "hz") for r in real], [num(r, "q") for r in real], "ko", label="measured (Mansour et al. 2016)", ms=4)
        pick = [r for r in d if r["string"] == s]
        a.semilogy([num(r, "hz") for r in pick], [num(r, "Q_R8.2") for r in pick], "-", marker=".", color=COLORS[s], label="R8.2")
        a.semilogy([num(r, "hz") for r in pick], [num(r, "Q_R8.1.1") for r in pick], ":", color="gray", label="R8.1.1")
        a.set_title("Q of the partials of the open %s string" % s)
        a.set_xlabel("Hz")
        a.legend()
    real = read("cello_bridge_admittance.csv")
    ax[2].loglog([num(r, "hz") for r in real], [num(r, "abs_admittance_s_per_kg") for r in real], color="k", lw=.8, label="measured (same cello)")
    ax[2].loglog([num(r, "hz") for r in b], [num(r, "mean") for r in b], color="#c8553d", label="R8.2 (20 modes)")
    ax[2].set_xlim(80, 7000)
    ax[2].set_ylim(1e-3, .15)
    ax[2].set_title("Bridge admittance, s/kg")
    ax[2].set_xlabel("Hz")
    ax[2].legend()
    save(fig, "strings_and_bridge.png")


def free_strings():
    """Independent check: what open strings do to the bridge, on a real cello and in the model."""
    b, h = rows("bridge_free_strings.csv"), rows("held_notes.csv")
    if not b:
        return
    data = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "docs", "Strings", "data")
    read = lambda n: list(csv.DictReader(line for line in open(os.path.join(data, n)) if not line.startswith("#")))
    curve = lambda r, k="abs_admittance_s_per_kg": (np.array([num(x, "hz") for x in r]), np.array([num(x, k) for x in r]))
    free, damped = curve(read("cello_bridge_admittance_free.csv")), curve(read("cello_bridge_admittance.csv"))
    base = lambda f: np.exp(np.interp(np.log(f), np.log(damped[0]), np.log(damped[1])))
    model = curve(b, "free")
    fig, ax = plt.subplots(3, 1, figsize=(12, 9.5), height_ratios=[1, 1, .8])
    ax[0].loglog(*free, "k.-", lw=.4, ms=2, label="real cello, strings free (Mansour et al. 2016, Fig. 9a)")
    ax[0].loglog(*model, color="#c8553d", lw=1, label="R8.2, strings free")
    ax[0].set_ylabel("bridge admittance, s/kg")
    ax[0].set_ylim(1e-3, .3)
    ax[1].semilogx(free[0], 20 * np.log10(free[1] / base(free[0])), "k.", ms=3, label="real cello")
    ax[1].semilogx(model[0], 20 * np.log10(model[1] / curve(b, "damped")[1]), color="#c8553d", lw=1, label="R8.2")
    ax[1].set_ylabel("free re damped strings, dB")
    ax[1].set_ylim(-30, 20)
    for a in ax[:2]:
        a.set_xlim(100, 600)
        a.set_xticks([100, 130.8, 146.8, 196, 220, 261.6, 293.7, 330, 392, 440, 523], ["100", "C3", "D3", "G3", "A3", "C4", "D4", "E4", "G4", "A4", "C5"])
        a.minorticks_off()
        a.legend(loc="upper left")
    ax[0].set_title("Not fitted: every partial of an open string cuts a peak and a notch into the bridge")
    if h:
        x = np.arange(len(h))
        ax[2].bar(x - .2, [num(r, "spread_r811_dB") for r in h], .4, color="gray", label="R8.1.1")
        ax[2].bar(x + .2, [num(r, "spread_r82_dB") for r in h], .4, color="#c8553d", label="R8.2")
        ax[2].set_xticks(x, [r["note"] for r in h], fontsize=7)
        ax[2].set_ylabel("dB")
        ax[2].set_title("Held notes, default player: spread of the level over 8 s. Notes that meet an open string swell and fade")
        ax[2].legend()
    save(fig, "open_strings_check.png")


def starts():
    d, m = rows("note_starts.csv"), rows("start_map.csv")
    if not d or not m:
        return
    fig, ax = plt.subplots(1, 5, figsize=(16, 3.6))
    for a, s in zip(ax, STRINGS):
        pick = [r for r in m if r["string"] == s]
        x, y = sorted({num(r, "acceleration_m_s2") for r in pick}), sorted({num(r, "force_over_schelleng_max") for r in pick})
        z = np.array([[np.median([num(r, "periods_until_ordinary_motion_median") for r in pick if num(r, "acceleration_m_s2") == u and num(r, "force_over_schelleng_max") == v]) for u in x] for v in y])
        im = a.imshow(z, origin="lower", aspect="auto", cmap="viridis_r", vmin=5, vmax=60)
        a.set_xticks(range(len(x)), ["%g" % v for v in x], fontsize=7)
        a.set_yticks(range(len(y)), ["%g" % v for v in y])
        a.set_title(s + " string: periods")
        a.set_xlabel("bow acceleration, m/s²")
        a.grid(False)
    ax[0].set_ylabel("force / Schelleng maximum")
    fig.colorbar(im, ax=ax[3])
    for e, c in (("R8.1.1", "gray"), ("R8.2", "#c8553d")):
        pick = sorted((r for r in d if r["engine"] == e), key=lambda r: num(r, "hz"))
        ax[4].loglog([num(r, "hz") for r in pick], [num(r, "regular_after_ms_median") for r in pick], ".", color=c, label=e)
    ax[4].set_title("player from rest, ms")
    ax[4].set_xticks([70, 100, 200, 400], ["70", "100", "200", "400"])
    ax[4].set_yticks([20, 50, 100, 200], ["20", "50", "100", "200"])
    ax[4].minorticks_off()
    ax[4].set_xlabel("Hz")
    ax[4].legend()
    save(fig, "starts.png")


def ranges():
    d = rows("range_mapping.csv")
    if not d:
        return
    names = []
    for r in d:
        if r["parameter"] not in names:
            names.append(r["parameter"])
    fig, ax = plt.subplots(3, 6, figsize=(16, 7.6))
    for a, n in zip(ax.flat, names):
        pick = [r for r in d if r["parameter"] == n]
        k = [num(r, "knob") for r in pick]
        for key, c in (("ELEC", "#c8553d"), ("CONT", "#e9a23b"), ("CLASS", "#1f4e5f")):
            a.plot(k, [num(r, key) for r in pick], color=c, label=key)
        a.set_title(n, fontsize=9)
    ax[0, 0].legend(fontsize=7)
    fig.suptitle("Knob position to physical value (octaves for ratios; units in R82-PARAMETER-RANGES.md)")
    save(fig, "range_mapping.png")


def bench():
    d = [r for r in rows("benchmark.csv") if r["scenario"] != "memory"]
    if not d:
        return
    pick = [r for r in d if r["sample_rate"] == "48000" and r["instances"] == "1"]
    fig, ax = plt.subplots(1, 2, figsize=(13, 4.4), gridspec_kw={"width_ratios": [1.5, 1]})
    y = np.arange(len(pick))
    ax[0].barh(y, [num(r, "us_per_sample_per_instance_median") for r in pick], color=["#bbb" if r["engine"] == "R8.1.1" else "#1f4e5f" for r in pick])
    ax[0].set_yticks(y, [r["engine"] + "  " + r["scenario"] for r in pick], fontsize=7.5)
    ax[0].invert_yaxis()
    ax[0].set_xlabel("microseconds per sample, one instance, 48 kHz")
    for name in ("sustained note", "rapid string crossings, 8 per second", "everything modulated, ELEC"):
        q = [r for r in d if r["sample_rate"] == "48000" and r["engine"] == "R8.2" and r["scenario"] == name]
        ax[1].plot([num(r, "instances") for r in q], [num(r, "share_of_one_core_percent_median") for r in q], "o-", label=name)
    ax[1].set_xlabel("instances")
    ax[1].set_ylabel("percent of one core")
    ax[1].legend(fontsize=7.5)
    save(fig, "benchmark.png")


def spectrograms():
    folder = os.path.join(SRC, "listening", "F-sul-ponticello")
    if not os.path.isdir(folder):
        return
    import wave
    names = sorted(n for n in os.listdir(folder) if "continuum" in n.lower() and n.endswith(".wav"))[:4]
    if not names:
        return
    fig, ax = plt.subplots(len(names), 1, figsize=(12, 2.5 * len(names)), sharex=False)
    for a, n in zip(np.atleast_1d(ax), names):
        with wave.open(os.path.join(folder, n)) as w:
            raw = np.frombuffer(w.readframes(w.getnframes()), dtype=np.uint8).reshape(-1, 3).astype(np.int32)
            x = ((raw[:, 0] | (raw[:, 1] << 8) | (raw[:, 2] << 16)) << 8 >> 8) / 8388608.
            fs = w.getframerate()
        a.specgram(x + 1e-9 * np.random.randn(len(x)), NFFT=4096, Fs=fs, noverlap=3072, cmap="magma", vmin=-130, vmax=-40)
        a.set_ylim(0, 5000)
        a.set_title(n)
        a.set_ylabel("Hz")
        a.grid(False)
    save(fig, "ponticello_spectrograms.png")


for f in (strings_and_bridge, free_strings, position, regimes, starts, tuning, sympathetic, crossing, inclination, ranges, bench, spectrograms):
    f()
