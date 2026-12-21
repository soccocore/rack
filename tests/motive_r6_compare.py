"""Summarise the matched-seed R5c / R6 comparison CSVs into markdown tables.

usage: python motive_r6_compare.py <r5c.csv> <r6.csv> <summary.md>
"""
import csv
import math
import sys


def load(path):
    with open(path, newline="") as f:
        return list(csv.DictReader(f))


def mean(rows, key, where=None):
    values = [float(r[key]) for r in rows if (where is None or where(r)) and float(r[key]) >= 0]
    return sum(values) / len(values) if values else float("nan")


def quantile(values, q):
    values = sorted(values)
    if not values:
        return float("nan")
    k = min(len(values) - 1, max(0, int(math.ceil(q * len(values))) - 1))
    return values[k]


def fmt(x, digits=3):
    return "–" if x != x else f"{x:.{digits}f}"


def table(title, header, lines):
    out = [f"### {title}", "", "| " + " | ".join(header) + " |", "|" + "---|" * len(header)]
    out += ["| " + " | ".join(line) + " |" for line in lines]
    return "\n".join(out) + "\n"


def main():
    a, b = load(sys.argv[1]), load(sys.argv[2])
    out = ["# Matched-seed comparison: R5c baseline vs R6", "",
           f"{len(a)} committed motives per revision; identical settings and engine seeds.",
           "All measures are computed from the written result by `tests/motive_r6_comparison.cpp`.", ""]

    overall = [
        ("Pitch: range used (fraction of Range)", "range_use"),
        ("Pitch: mean |interval| (degrees)", "mean_interval"),
        ("Pitch: interval entropy", "interval_entropy"),
        ("Pitch: repeated-note fraction", "repeats"),
        ("Pitch: longest repeated-pitch run", "max_run"),
        ("Pitch: two-note oscillation rate", "oscillation"),
        ("Pitch: recurring 4-note shapes (identity)", "recurrence"),
        ("Pitch: recurring shapes containing a leap", "characteristic"),
        ("Pitch: distinct pitches / attacks", "distinct_pitch"),
        ("Pitch: highest pitch occurs once", "climax_unique"),
        ("Pitch: leaps followed by contrary step", "leap_recovery"),
        ("Pitch/rhythm: leaps landing on heavier note", "leaps_on_heavy"),
        ("Pitch/rhythm: short notes moving by step", "steps_on_short"),
        ("  (base rate: all notes moving by step)", "steps_all"),
        ("  (base rate: any interval landing on heavier note)", "heavier_all"),
        ("Pitch: mean Tenney height / 12", "tension"),
        ("Rhythm: R5b overall complexity", "r5b_overall"),
        ("Rhythm: subdivision indigestibility per onset", "subdivision"),
        ("Rhythm: tuplet-note fraction", "tuplet_notes"),
        ("Rhythm: awkward units (e.g. 7/40)", "awkward_units"),
        ("Rhythm: distinct written durations", "distinct_durations"),
        ("Rhythm: metric alignment", "alignment"),
        ("Rhythm: written silence fraction", "silence"),
        ("Notation: layouts with proportional segments", None),
        ("Notation: crowded notehead pairs", "crowded"),
        ("Notation: major collisions", "collisions"),
        ("Variation distance at +0 V", "distance_mid"),
        ("Variation distance at +8 V", "distance_high"),
    ]
    lines = []
    for label, key in overall:
        if key is None:
            x = sum(1 for r in a if int(r["proportional"]) > 0) / len(a)
            y = sum(1 for r in b if int(r["proportional"]) > 0) / len(b)
        else:
            x, y = mean(a, key), mean(b, key)
        lines.append([label, fmt(x), fmt(y)])
    out.append(table("Pooled means", ["Measure", "R5c", "R6"], lines))

    def by(level_key, levels, measures, title, label):
        header = [label] + [f"{m} R5c / R6" for m, _ in measures]
        rows = []
        for level in levels:
            cells = [str(level)]
            for _, key in measures:
                w = lambda r, lv=level: float(r[level_key]) == lv
                cells.append(f"{fmt(mean(a, key, w))} / {fmt(mean(b, key, w))}")
            rows.append(cells)
        out.append(table(title, header, rows))

    by("complexity", [-10, -6, -2, 2, 6, 10],
       [("R5b overall", "r5b_overall"), ("subdivision", "subdivision"), ("tuplets", "tuplet_notes"),
        ("distinct durations", "distinct_durations"), ("attacks", "attacks")],
       "Rhythm by Complexity", "Complexity (V)")
    by("complexity", [-10, -6, -2, 2, 6, 10],
       [("|interval|", "mean_interval"), ("tension", "tension"), ("range use", "range_use"),
        ("repeats", "repeats"), ("leap shapes recurring", "characteristic")],
       "Pitch by Complexity", "Complexity (V)")
    by("complexity", [-10, -6, -2, 2, 6, 10],
       [("shortustep", "steps_on_short"), ("leap?heavy", "leaps_on_heavy"), ("leap recovery", "leap_recovery"),
        ("unique high", "climax_unique")],
       "Pitch?rhythm coordination by Complexity", "Complexity (V)")
    by("space", [0, 0.3, 0.7],
       [("silence", "silence"), ("rests", "rests"), ("proportional", "proportional")],
       "Silence by Space", "Space")
    by("attachment", [0, 0.5, 1],
       [("alignment", "alignment"), ("beat onsets", "beat_onsets"), ("crowded", "crowded")],
       "Metre by Metric Attachment", "Attachment")
    by("density", [-8, -3, 2, 7],
       [("attacks", "attacks"), ("distinct durations", "distinct_durations"), ("shortest", "shortest")],
       "Density", "Density (V)")

    timing = []
    for key, label in [("compose_us", "Compose (reset), µs"), ("play_mid_us", "PLAY at 0 V, µs"),
                       ("play_independent_us", "PLAY at +10 V, µs")]:
        for name, rows in [("R5c", a), ("R6", b)]:
            values = [float(r[key]) for r in rows]
            timing.append([label, name, fmt(sum(values) / len(values), 1), fmt(quantile(values, .5), 1),
                           fmt(quantile(values, .95), 1), fmt(quantile(values, .99), 1), fmt(max(values), 1)])
    out.append(table("Timing (single process, this machine)", ["Operation", "Revision", "Mean", "p50", "p95", "p99", "Max"], timing))
    with open(sys.argv[3], "w", encoding="utf-8") as f:
        f.write("\n".join(out))
    print("\n".join(out))


if __name__ == "__main__":
    main()
