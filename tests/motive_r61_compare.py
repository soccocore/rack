"""Summarise the R6 -> R6.1 engraving comparison written by motive_r61_engraving.cpp.

Usage: motive_r61_compare.py R6.csv R61.csv SUMMARY.md INDEX.html R6_SVG_DIR R61_SVG_DIR
Grid rows are paired by case name; only pairs with identical composition fingerprints are used
for the engraving comparison, so composition changes cannot masquerade as notation changes.
"""
import csv
import os
import sys

FIELDS = ["note_glyphs", "rest_glyphs", "ties", "dotted", "double_dotted", "proportional",
          "crowded", "major", "extended", "unnecessary_ties", "split_attacks", "split_rests",
          "out_of_bounds", "systems", "tuplets"]


def load(path):
    with open(path, newline="") as f:
        return {row["case"]: row for row in csv.DictReader(f)}


def total(rows, field):
    return sum(float(r[field]) for r in rows)


def percentile(values, p):
    values = sorted(values)
    return values[min(len(values) - 1, int(p * len(values)))] if values else 0.


def main():
    old_path, new_path, summary_path, index_path, old_svg, new_svg = sys.argv[1:7]
    old, new = load(old_path), load(new_path)
    grid = [name for name in old if old[name]["kind"] == "grid" and name in new]
    matched = [n for n in grid if old[n]["fingerprint"] == new[n]["fingerprint"]]
    changed = [n for n in grid if n not in matched]
    lines = ["# Otonal Motive R6 -> R6.1 engraving comparison", "",
             f"Composed grid: {len(grid)} layouts; {len(matched)} have identical compositions in both "
             f"revisions and are compared below. {len(changed)} differ because R6.1 removes written "
             "rests at low Complexity (section 2); they are summarised separately.", ""]

    def table(names, title):
        o = [old[n] for n in names]
        w = [new[n] for n in names]
        attacks = total(o, "attacks")
        lines.extend([f"## {title}", "", "| Measure | R6 | R6.1 |", "|---|---:|---:|"])
        lines.append(f"| Layouts | {len(o)} | {len(w)} |")
        lines.append(f"| Sounding attacks | {attacks:.0f} | {total(w, 'attacks'):.0f} |")
        lines.append(f"| Noteheads per attack | {total(o, 'note_glyphs') / attacks:.3f} | "
                     f"{total(w, 'note_glyphs') / max(1., total(w, 'attacks')):.3f} |")
        labels = {"ties": "Ties", "unnecessary_ties": "Attacks split although one symbol suffices",
                  "split_attacks": "Attacks drawn with more than one notehead",
                  "split_rests": "Rests drawn with more than one symbol",
                  "dotted": "Dotted values", "double_dotted": "Double-dotted values",
                  "proportional": "Proportional fallback segments",
                  "crowded": "Crowded notehead pairs", "major": "Major collisions",
                  "extended": "Extended collisions", "out_of_bounds": "Out-of-bounds glyphs",
                  "rest_glyphs": "Rest symbols", "systems": "Display rows (sum)",
                  "tuplets": "Tuplet brackets/numbers"}
        for field in ["ties", "unnecessary_ties", "split_attacks", "split_rests", "dotted",
                      "double_dotted", "rest_glyphs", "proportional", "crowded", "major",
                      "extended", "out_of_bounds", "systems", "tuplets"]:
            lines.append(f"| {labels[field]} | {total(o, field):.0f} | {total(w, field):.0f} |")
        for label, rows in (("R6", o), ("R6.1", w)):
            micros = [float(r["micros"]) for r in rows]
            lines.append(f"| Layout time {label} mean / p99 / worst (us) | "
                         f"{sum(micros) / len(micros):.1f} / {percentile(micros, .99):.1f} / {max(micros):.1f} | |")
        lines.append("")

    table(matched, "Identical compositions")
    by_complexity = {}
    for n in matched:
        by_complexity.setdefault(float(old[n]["complexity"]), []).append(n)
    lines.extend(["## Noteheads per attack and ties by Complexity (identical compositions)", "",
                  "| Complexity | Layouts | Noteheads/attack R6 | R6.1 | Ties R6 | R6.1 | Dotted+double R6 | R6.1 |",
                  "|---:|---:|---:|---:|---:|---:|---:|---:|"])
    for c in sorted(by_complexity):
        names = by_complexity[c]
        o = [old[n] for n in names]
        w = [new[n] for n in names]
        a = total(o, "attacks")
        lines.append(f"| {c:+.0f} V | {len(names)} | {total(o, 'note_glyphs') / a:.3f} | "
                     f"{total(w, 'note_glyphs') / a:.3f} | {total(o, 'ties'):.0f} | {total(w, 'ties'):.0f} | "
                     f"{total(o, 'dotted') + total(o, 'double_dotted'):.0f} | "
                     f"{total(w, 'dotted') + total(w, 'double_dotted'):.0f} |")
    lines.append("")
    if changed:
        table(changed, "Compositions changed by the low-Complexity rest rule (not a like-for-like comparison)")

    constructed = [n for n in old if old[n]["kind"] == "constructed" and n in new]
    lines.extend(["## Constructed durations", "",
                  "| Case | R6 symbols | R6.1 symbols | R6.1 dots |", "|---|---:|---:|---:|"])
    for n in constructed:
        o, w = old[n], new[n]
        symbols = lambda r: int(r["note_glyphs"]) + int(r["rest_glyphs"])
        dots = f"{w['dotted']} single, {w['double_dotted']} double"
        lines.append(f"| {n} | {symbols(o)} | {symbols(w)} | {dots} |")
    lines.append("")
    with open(summary_path, "w", encoding="utf-8") as f:
        f.write("\n".join(lines))

    svgs = sorted(set(os.listdir(old_svg)) & set(os.listdir(new_svg)))
    rel_old = os.path.relpath(old_svg, os.path.dirname(index_path) or ".").replace("\\", "/")
    rel_new = os.path.relpath(new_svg, os.path.dirname(index_path) or ".").replace("\\", "/")
    html = ["<!doctype html><meta charset='utf-8'><title>Motive R6 / R6.1 engraving</title>",
            "<style>body{font-family:sans-serif;margin:1em}td{vertical-align:top;padding:4px}"
            "img{width:420px;border:1px solid #ccc}</style>",
            "<h1>Otonal Motive engraving: R6 (left) and R6.1 (right)</h1><table>"]
    for name in svgs:
        html.append(f"<tr><td colspan=2><b>{name[:-4]}</b></td></tr><tr>"
                    f"<td><img src='{rel_old}/{name}'></td><td><img src='{rel_new}/{name}'></td></tr>")
    html.append("</table>")
    with open(index_path, "w", encoding="utf-8") as f:
        f.write("\n".join(html))


if __name__ == "__main__":
    main()
