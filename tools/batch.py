#!/usr/bin/env python3
"""Batch-run seeded matches with the masim CLI and report the statistics.

    python3 tools/batch.py --masim build/masim --matches 1000 --out docs/batch

Splits the matches evenly over four match-ups (utility v flat both ways round, so home/away
can't skew the head-to-head, plus each brain against itself), runs them in parallel and writes:

    results.csv   one row per match
    summary.md    the headline numbers as Markdown
    report.html   charts + a table (open it in a browser)

Standard library only. Every match is seeded, so the same command gives the same report.
"""
from __future__ import annotations

import argparse
import concurrent.futures as cf
import csv
import html
import json
import os
import statistics
import subprocess
from pathlib import Path

MATCHUPS = [("utility", "flat"), ("flat", "utility"), ("utility", "utility"), ("flat", "flat")]
FIELDS = ["goals", "shots", "on_target", "passes", "pass_pct", "tackles", "possession"]


def play(masim: str, seed: int, home: str, away: str, ticks: int) -> dict:
    out = subprocess.run([masim, "--seed", str(seed), "--ticks", str(ticks), "--home", home, "--away", away],
                         capture_output=True, text=True, check=True).stdout
    return json.loads(out.strip().splitlines()[-1])


def side(r: dict, i: int) -> dict:
    """One team's numbers from a match result (i = 0 home, 1 away)."""
    o = 1 - i
    return {"brain": r["home"] if i == 0 else r["away"], "gf": r["goals"][i], "ga": r["goals"][o],
            **{k: r[k][i] for k in FIELDS if k != "goals"}}


def mean(xs) -> float:
    xs = list(xs)
    return statistics.fmean(xs) if xs else 0.0


# ------------------------------------------------------------------ charts (inline SVG)

def bar_path(x: float, y: float, w: float, base: float, r: float = 4.0) -> str:
    """A bar anchored to the baseline with rounded data-end corners."""
    h = base - y
    if h <= 0:
        return ""
    r = min(r, w / 2, h)
    return (f"M{x:.1f},{base:.1f}V{y + r:.1f}Q{x:.1f},{y:.1f} {x + r:.1f},{y:.1f}"
            f"H{x + w - r:.1f}Q{x + w:.1f},{y:.1f} {x + w:.1f},{y + r:.1f}V{base:.1f}Z")


def mini_chart(title: str, values: dict[str, float], fmt: str, top: float) -> str:
    """One small-multiple: a bar per brain, value labelled on the bar."""
    W, H, pad, base = 220, 190, 28, 160
    bw, gap = 56, 2
    x0 = (W - (2 * bw + gap)) / 2
    parts = [f'<figure class="mini"><figcaption>{html.escape(title)}</figcaption>'
             f'<svg viewBox="0 0 {W} {H}" role="img" aria-label="{html.escape(title)}">',
             f'<line class="axis" x1="{pad}" x2="{W - pad}" y1="{base}" y2="{base}"/>']
    for i, (brain, v) in enumerate(values.items()):
        x = x0 + i * (bw + gap)
        y = base - (v / top) * (base - 24) if top else base
        label = fmt.format(v)
        parts.append(f'<path class="s{i + 1}" d="{bar_path(x, y, bw, base)}"><title>{brain}: {label}</title></path>')
        parts.append(f'<text class="val" x="{x + bw / 2:.1f}" y="{y - 6:.1f}">{label}</text>')
        parts.append(f'<text class="tick" x="{x + bw / 2:.1f}" y="{base + 18}">{brain}</text>')
    parts.append("</svg></figure>")
    return "".join(parts)


def histogram(title: str, counts: dict[str, list[int]], labels: list[str]) -> str:
    """Grouped bars: share of matches (%) by goals scored, one bar per brain."""
    W, H, left, base = 930, 280, 44, 240
    n = len(labels)
    group = (W - left - 16) / n
    bw, gap = min(26.0, (group - 14) / 2), 2
    total = {b: max(1, sum(c)) for b, c in counts.items()}
    top = max(100 * c / total[b] for b, cs in counts.items() for c in cs)
    top = (int(top / 10) + 1) * 10
    parts = [f'<svg viewBox="0 0 {W} {H}" role="img" aria-label="{html.escape(title)}">']
    for t in range(0, top + 1, 10 if top <= 60 else 20):
        y = base - t / top * (base - 16)
        parts.append(f'<line class="grid" x1="{left}" x2="{W - 16}" y1="{y:.1f}" y2="{y:.1f}"/>'
                     f'<text class="ytick" x="{left - 8}" y="{y + 4:.1f}">{t}%</text>')
    for g, lab in enumerate(labels):
        gx = left + g * group + (group - (2 * bw + gap)) / 2
        for i, (brain, cs) in enumerate(counts.items()):
            pct = 100 * cs[g] / total[brain]
            x = gx + i * (bw + gap)
            y = base - pct / top * (base - 16)
            parts.append(f'<path class="s{i + 1}" d="{bar_path(x, y, bw, base)}">'
                         f'<title>{brain}, {lab} goals: {pct:.0f}% of matches ({cs[g]})</title></path>')
            if pct >= 0.5:
                parts.append(f'<text class="val" x="{x + bw / 2:.1f}" y="{y - 6:.1f}">{pct:.0f}%</text>')
        parts.append(f'<text class="tick" x="{left + g * group + group / 2:.1f}" y="{base + 20}">{lab}</text>')
    parts.append(f'<line class="axis" x1="{left}" x2="{W - 16}" y1="{base}" y2="{base}"/></svg>')
    return "".join(parts)


CSS = """
.viz-root { color-scheme: light; --surface-1: #ffffff; --text-primary: #191919; --text-secondary: #666666;
  --grid: #ececec; --axis: #bdbdbd; --series-1: #257de0; --series-2: #f47230; }
@media (prefers-color-scheme: dark) { .viz-root { color-scheme: dark; --surface-1: #191919; --text-primary: #efefef;
  --text-secondary: #9c9c9c; --grid: #2c2c2c; --axis: #555555; --series-1: #338ced; --series-2: #e76624; } }
body { margin: 0; background: var(--surface-1); }
.viz-root { max-width: 980px; margin: 0 auto; padding: 32px 24px 48px; font: 15px/1.5 system-ui, sans-serif;
  color: var(--text-primary); background: var(--surface-1); }
h1 { font-size: 26px; margin: 0 0 4px; } h2 { font-size: 18px; margin: 36px 0 8px; }
p.sub { color: var(--text-secondary); margin: 0 0 20px; }
.legend { display: flex; gap: 18px; margin: 8px 0 4px; color: var(--text-secondary); font-size: 14px; }
.legend span::before { content: ""; display: inline-block; width: 12px; height: 12px; border-radius: 3px; margin-right: 6px; vertical-align: -1px; }
.legend .l1::before { background: var(--series-1); } .legend .l2::before { background: var(--series-2); }
.tiles { display: grid; grid-template-columns: repeat(auto-fit, minmax(170px, 1fr)); gap: 12px; margin: 8px 0; }
.tile { padding: 14px 16px; border: 1px solid var(--grid); border-radius: 10px; }
.tile b { display: block; font-size: 30px; line-height: 1.1; } .tile span { color: var(--text-secondary); font-size: 13px; }
.minis { display: grid; grid-template-columns: repeat(auto-fit, minmax(200px, 1fr)); gap: 8px; }
figure.mini { margin: 0; } figcaption { font-size: 14px; color: var(--text-secondary); text-align: center; }
svg { width: 100%; height: auto; display: block; }
svg .s1 { fill: var(--series-1); } svg .s2 { fill: var(--series-2); }
svg path:hover { opacity: .8; }
svg .axis { stroke: var(--axis); stroke-width: 1; } svg .grid { stroke: var(--grid); stroke-width: 1; }
svg text { fill: var(--text-secondary); font: 12px system-ui, sans-serif; }
svg .val { fill: var(--text-primary); font-weight: 600; text-anchor: middle; }
svg .tick { text-anchor: middle; } svg .ytick { text-anchor: end; }
table { border-collapse: collapse; width: 100%; font-size: 14px; font-variant-numeric: tabular-nums; }
th, td { padding: 6px 8px; border-bottom: 1px solid var(--grid); text-align: right; }
th:first-child, td:first-child { text-align: left; } th { color: var(--text-secondary); font-weight: 600; }
code { font-size: 13px; }
"""


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--masim", default="build/masim", help="path to the masim CLI")
    ap.add_argument("--matches", type=int, default=1000, help="total matches, split over the four match-ups")
    ap.add_argument("--minutes", type=int, default=10, help="match length in minutes of match time")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    ap.add_argument("--out", default="batch-out")
    a = ap.parse_args()

    per = max(1, a.matches // len(MATCHUPS))
    ticks = a.minutes * 60 * 60
    jobs = [(s, h, w) for (h, w) in MATCHUPS for s in range(1, per + 1)]
    with cf.ThreadPoolExecutor(a.jobs) as ex:
        results = list(ex.map(lambda j: play(a.masim, j[0], j[1], j[2], ticks), jobs))

    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    with open(out / "results.csv", "w", newline="") as f:
        w = csv.writer(f, lineterminator="\n")
        w.writerow(["seed", "home", "away", "hash"] + [f"{k}_{s}" for k in FIELDS for s in ("home", "away")])
        for r in results:
            w.writerow([r["seed"], r["home"], r["away"], r["hash"]] + [r[k][i] for k in FIELDS for i in (0, 1)])

    # head-to-head: utility v flat, both ways round
    h2h = [r for r in results if {r["home"], r["away"]} == {"utility", "flat"}]
    sides = {b: [side(r, i) for r in h2h for i in (0, 1) if (r["home"], r["away"])[i] == b] for b in ("utility", "flat")}
    u = sides["utility"]
    wins = sum(s["gf"] > s["ga"] for s in u)
    draws = sum(s["gf"] == s["ga"] for s in u)
    losses = len(u) - wins - draws
    avg = {b: {k: mean(s[k] for s in ss) for k in ("gf", "shots", "on_target", "pass_pct", "possession", "tackles", "passes")}
           for b, ss in sides.items()}
    mirror = {b: [side(r, i) for r in results if r["home"] == r["away"] == b for i in (0, 1)] for b in ("utility", "flat")}
    mavg = {b: {k: mean(s[k] for s in ss) for k in ("gf", "shots", "on_target", "pass_pct", "passes", "tackles")}
            for b, ss in mirror.items()}

    mins = a.minutes
    summary = [
        f"# Utility AI vs flat `decide()`: {len(results)} seeded matches\n",
        f"{per} matches per match-up, {mins} minutes of match time each. Head-to-head = utility v flat, home and away.\n",
        f"- Utility won **{100 * wins / len(u):.0f}%**, drew {100 * draws / len(u):.0f}%, lost {100 * losses / len(u):.0f}%"
        f" of {len(u)} head-to-head matches.",
        f"- Average score: utility **{avg['utility']['gf']:.2f}** – {avg['flat']['gf']:.2f} flat per {mins} minutes.\n",
        "| Head-to-head (per team, per match) | utility | flat |", "|---|---|---|",
        *[f"| {name} | {fmt.format(avg['utility'][k])} | {fmt.format(avg['flat'][k])} |" for name, k, fmt in [
            ("Goals", "gf", "{:.2f}"), ("Shots", "shots", "{:.1f}"), ("On target", "on_target", "{:.1f}"),
            ("Passes", "passes", "{:.0f}"), ("Pass completion", "pass_pct", "{:.1f}%"), ("Possession", "possession", "{:.1f}%"),
            ("Tackles won", "tackles", "{:.1f}")]],
        "", "| Against itself (per team, per match) | utility v utility | flat v flat |", "|---|---|---|",
        *[f"| {name} | {fmt.format(mavg['utility'][k])} | {fmt.format(mavg['flat'][k])} |" for name, k, fmt in [
            ("Goals", "gf", "{:.2f}"), ("Shots", "shots", "{:.1f}"), ("On target", "on_target", "{:.1f}"),
            ("Passes", "passes", "{:.0f}"), ("Pass completion", "pass_pct", "{:.1f}%"), ("Tackles won", "tackles", "{:.1f}")]],
        "",
    ]
    (out / "summary.md").write_text("\n".join(summary))

    # goals-per-match histogram (head-to-head), 5+ folded together
    labels = ["0", "1", "2", "3", "4", "5+"]
    counts = {b: [sum(min(s["gf"], 5) == g for s in ss) for g in range(6)] for b, ss in sides.items()}
    minis = "".join([
        mini_chart("Pass completion", {b: avg[b]["pass_pct"] for b in sides}, "{:.0f}%", 100),
        mini_chart("Possession", {b: avg[b]["possession"] for b in sides}, "{:.0f}%", 100),
        mini_chart(f"Shots per {mins} min", {b: avg[b]["shots"] for b in sides}, "{:.1f}", max(avg[b]["shots"] for b in sides) * 1.15),
        mini_chart(f"Goals per {mins} min", {b: avg[b]["gf"] for b in sides}, "{:.2f}", max(avg[b]["gf"] for b in sides) * 1.15),
    ])
    rows = "".join(f"<tr><td>{name}</td><td>{fmt.format(avg['utility'][k])}</td><td>{fmt.format(avg['flat'][k])}</td>"
                   f"<td>{fmt.format(mavg['utility'].get(k, 0))}</td><td>{fmt.format(mavg['flat'].get(k, 0))}</td></tr>"
                   for name, k, fmt in [("Goals", "gf", "{:.2f}"), ("Shots", "shots", "{:.1f}"), ("On target", "on_target", "{:.1f}"),
                                        ("Passes", "passes", "{:.0f}"), ("Pass completion %", "pass_pct", "{:.1f}"),
                                        ("Tackles won", "tackles", "{:.1f}")])
    page = f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Utility AI vs flat decide(): {len(results)} matches</title><style>{CSS}</style></head>
<body><main class="viz-root">
<h1>Utility AI vs flat <code>decide()</code></h1>
<p class="sub">{len(results)} seeded matches ({per} per match-up, {mins} minutes of match time each), from
<code>python3 tools/batch.py --matches {a.matches}</code>. Same seeds, same report.</p>
<div class="tiles">
  <div class="tile"><b>{100 * wins / len(u):.0f}%</b><span>head-to-head matches won by utility</span></div>
  <div class="tile"><b>{100 * draws / len(u):.0f}%</b><span>drawn</span></div>
  <div class="tile"><b>{100 * losses / len(u):.0f}%</b><span>won by flat</span></div>
  <div class="tile"><b>{avg['utility']['gf']:.2f} – {avg['flat']['gf']:.2f}</b><span>average score per {mins} minutes</span></div>
</div>
<h2>Head-to-head, per team and match</h2>
<div class="legend"><span class="l1">utility</span><span class="l2">flat</span></div>
<div class="minis">{minis}</div>
<h2>Goals scored per match (head-to-head)</h2>
<div class="legend"><span class="l1">utility</span><span class="l2">flat</span></div>
{histogram("Goals scored per match, share of matches", counts, labels)}
<h2>All numbers</h2>
<table><thead><tr><th>Per team, per match</th><th>utility (v flat)</th><th>flat (v utility)</th><th>utility v utility</th><th>flat v flat</th></tr></thead>
<tbody>{rows}</tbody></table>
</main></body></html>"""
    (out / "report.html").write_text(page)
    print("\n".join(summary))
    print(f"wrote {out}/results.csv, summary.md, report.html")


if __name__ == "__main__":
    main()
