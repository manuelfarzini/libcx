#!/usr/bin/env python3
"""Plot raw libcx benchmark samples as a standalone SVG."""

import argparse
import csv
import re
from fnmatch import fnmatchcase
from html import escape
from math import ceil, floor, log10
from pathlib import Path
from statistics import mean


FIELDS = ("round", "position", "calls", "bytes", "elapsed_ns")
COLORS = ("#2563eb", "#60a5fa", "#c2410c", "#15803d", "#fb923c", "#9333ea",
          "#0e7490", "#be185d", "#a16207", "#6b7280", "#0d9488", "#db2777")
COPY_COLORS = dict(zip(("custom_1", "custom_2", "custom_3", "custom_4", "memmove", "previous_4"), COLORS))
COPY_COLORS["custom_5"] = "#be185d"
COPY_COLORS["balanced_5"] = "#0e7490"
COPY_COLORS["shift_4"] = "#4338ca"
COPY_COLORS["mem_copy"] = COPY_COLORS["shift_4"]
COPY_COLORS["custom"] = "#15803d"
OVERLAP_LABELS = {
    "overlap_original_order": "Shift by 8 B · original order",
    "overlap_grouped_by_slot_and_direction": "Shift by 8 B · grouped within slot and direction",
    "overlap_sorted_by_size": "Shift by 8 B · sorted by size",
    "overlap_only_192_bytes": "Shift by 8 B · always copy 192 B",
    "overlap_dst_lt": "Shift left by 1 B · bytes copied",
    "overlap_dst_gt": "Shift right by 1 B · bytes copied",
    "overlap_fixed_192_insert": "192 B · insert → · bytes per element",
    "overlap_fixed_192_remove": "192 B · remove ← · bytes per element",
}
WIDTH = 1200
PANEL_HEIGHT = 288


def read_workloads(path, pattern):
    workloads = {}
    with path.open(encoding="utf-8-sig", newline="") as file:
        rows = csv.DictReader(file)
        if not {"workload", "variant", *FIELDS}.issubset(rows.fieldnames or ()):
            raise ValueError("CSV is missing benchmark columns")
        for row in rows:
            workload = row["workload"]
            if not workload or not row["variant"]:
                raise ValueError(f"CSV line {rows.line_num}: missing workload or variant")
            if not fnmatchcase(workload, pattern):
                continue
            try:
                for field in FIELDS:
                    row[field] = int(row[field])
            except (TypeError, ValueError):
                raise ValueError(f"CSV line {rows.line_num}: expected integer fields") from None
            if row["calls"] == 0 or any(row[field] < 0 for field in FIELDS):
                raise ValueError(f"CSV line {rows.line_num}: invalid counters")
            workloads.setdefault(workload, []).append(row)

    if not workloads:
        raise ValueError(f"no workloads match {pattern!r}")
    for workload, samples in workloads.items():
        samples.sort(key=lambda row: (row["round"], row["position"]))
        if len({(row["round"], row["position"]) for row in samples}) != len(samples):
            raise ValueError(f"{workload}: duplicate round/position; plot one run per CSV")
    return workloads


def text(x, y, value, attrs=""):
    return f'<text x="{x:.2f}" y="{y:.2f}"{attrs}>{escape(str(value))}</text>'


def summarize(samples, throughput):
    batches = {}
    for row in samples:
        batches.setdefault(row["variant"], []).append(row)

    summaries = {}
    for variant, rows in batches.items():
        if throughput:
            if any(row["elapsed_ns"] == 0 for row in rows):
                raise ValueError("throughput is undefined for a zero-duration batch")
            values = [row["bytes"] / row["elapsed_ns"] for row in rows]
            mean = sum(row["bytes"] for row in rows) / sum(row["elapsed_ns"] for row in rows)
        else:
            values = [row["elapsed_ns"] / row["calls"] for row in rows]
            mean = sum(row["elapsed_ns"] for row in rows) / sum(row["calls"] for row in rows)
        summaries[variant] = (mean, min(values), max(values))
    return summaries


def chart_panels(workloads, throughput, average_runs=False):
    runs = {}
    for name, samples in workloads.items():
        key = re.sub(r"_layout_[a-z0-9]+(?=_|$)|_seed[0-9]+$", "", name) if average_runs else name
        runs.setdefault(key, []).append(summarize(samples, throughput))

    families = {}
    primary = ("mixed_hot", "mixed_random", "mixed_overlap", "mixed_extended")
    for name in sorted(runs, key=lambda name: (not name.startswith("mixed_"), name not in primary)):
        group = runs[name]
        summaries = group[0]
        if average_runs:
            # Calibration can choose different batch sizes across layouts and seeds.
            # Give each run the same weight, regardless of its total number of calls.
            if any(run.keys() != summaries.keys() for run in group):
                raise ValueError(f"{name}: runs have different variants")
            summaries = {}
            for variant in group[0]:
                values = [run[variant][0] for run in group]
                summaries[variant] = (mean(values), min(values), max(values))
        family, _, suffix = name.rpartition("_")
        count = f"{len(group)} runs" if len(group) > 1 else "1 run"
        if suffix.endswith("B") and suffix[:-1].isdigit() and family:
            size = int(suffix[:-1])
            if size > 0 and size % (1024 * 1024) == 0:
                label = f"{size // (1024 * 1024)} MiB"
            elif size > 0 and size % 1024 == 0:
                label = f"{size // 1024} KiB"
            else:
                label = f"{size} B"
            if family in OVERLAP_LABELS:
                family = OVERLAP_LABELS[family]
            else:
                family = family.replace("dst_lt", "dst < src").replace("dst_gt", "dst > src")
                family = family.replace("inject_at_", "Insert → · ").replace("ordered_remove_", "Remove ← · ")
                family = family.replace("_", " ").capitalize()
            if average_runs:
                label += f" ({count})"
        elif average_runs:
            family = OVERLAP_LABELS.get(name, name.replace("_", " ").capitalize())
            label = count
        elif suffix.startswith("seed") and suffix[4:].isdigit() and family:
            family = family.replace("_", " ").capitalize()
            label = f"Seed {suffix[4:]}"
        else:
            family, label = "Workloads", name.replace("_", " ")
        families.setdefault(family, []).append((label, summaries))

    for family, groups in families.items():
        panel = []
        max_groups = min(5, max(1, 25 // len({v for _, values in groups for v in values})))
        smallest = largest = 0
        for label, summaries in groups:
            level = max(mean for mean, _, _ in summaries.values())
            # Keep short bars legible when adjacent sizes have very different means.
            if panel and (len(panel) == max_groups or max(largest, level) > 2.5 * min(smallest, level)):
                yield family, panel
                panel = []
            smallest = min(smallest, level) if panel else level
            largest = max(largest, level) if panel else level
            panel.append((label, summaries))
        yield family, panel


def axis_ticks(low, high):
    margin = max((high - low) * 0.12, high * 0.01, 0.001)
    low, high = max(0, low - margin), high + margin
    preferred = (high - low) / 5
    scale = 10 ** floor(log10(preferred))
    step = next(multiple * scale for multiple in (1, 2, 2.5, 5, 10)
                if multiple * scale >= preferred)
    return [i * step for i in range(floor(low / step), ceil(high / step) + 1)]


def percent_change(value, baseline):
    change = 100 * (value / baseline - 1)
    return f"{change:+.1f}%" if abs(change) >= 0.05 else "0.0%"


def shift_summary(parts, top, panels, colors, compare):
    # A panel can contain only a few widths. Recombine them before averaging.
    cases = {}
    for family, groups in panels:
        cases.setdefault(family, []).extend(summary for _, summary in groups)
    if len(cases) > 1:
        cases["All shifts"] = [s for rows in cases.values() for s in rows]
    baselines = compare[1:] if compare else []
    columns = len(colors) + len(baselines)
    step = (WIDTH - 290) / columns
    centered = ' text-anchor="middle"'
    parts.append(text(80, top + 16, "Mean ns/shift · equal weight per element width", ' class="heading"'))
    top += 41
    for col, variant in enumerate([*colors, *baselines]):
        x = 270 + step * (col + 0.5)
        name = variant if col < len(colors) else f"vs {variant}"
        parts.append(text(x, top, name, ' class="comparison"' + centered))
    if baselines:
        parts.append(text(270 + step * len(colors), top - 25, f"{compare[0]} latency change",
                          ' class="heading"'))
    for family, rows in cases.items():
        top += 24
        parts.append(text(80, top, family, ' class="best"' if family == "All shifts" else ""))
        values = {v: mean(s[v][0] for s in rows) for v in colors}
        best = min(values.values())
        for col, value in enumerate(values.values()):
            style = ' class="best"' if value == best else ""
            parts.append(text(270 + step * (col + 0.5), top, f"{value:.3f}", style + centered))
        for col, variant in enumerate(baselines, start=len(colors)):
            delta = percent_change(values[compare[0]], values[variant]) if values[variant] else "—"
            parts.append(text(270 + step * (col + 0.5), top, delta, centered))
    return top + 26


def render_svg(title, workloads, metric, compare=None, only_compared=False, average_runs=False,
               title_override=None):
    throughput = metric == "throughput"
    unit = "GB/s" if throughput else "ns/call"
    direction = "Higher is better" if throughput else "Lower is better"
    variants = dict.fromkeys(row["variant"] for rows in workloads.values() for row in rows)
    # Keep copy variants recognizable across the full suite and the before/after runs.
    reserved = {COPY_COLORS[name] for name in variants if name in COPY_COLORS}
    available = iter(color for color in COLORS if color not in reserved)
    colors = {name: COPY_COLORS[name] if name in COPY_COLORS else next(available, COLORS[i % len(COLORS)])
              for i, name in enumerate(variants)}
    if compare:
        if len(compare) < 2:
            raise ValueError("--compare requires a variant and at least one baseline")
        for variant in compare:
            if variant not in variants:
                raise ValueError(f"unknown comparison variant: {variant}")
    if only_compared:
        if not compare:
            raise ValueError("--only-compared requires --compare")
        # Keep each variant's original color, and scale the axes to the selected variants.
        colors = {name: color for name, color in colors.items() if name in compare}
        selected = {}
        for name, rows in workloads.items():
            if colors.keys() <= {row["variant"] for row in rows}:
                selected[name] = [row for row in rows if row["variant"] in colors]
        if not selected:
            raise ValueError("no workloads contain all comparison variants")
        workloads = selected
    panels = list(chart_panels(workloads, throughput, average_runs))
    shifts = [panel for panel in panels if panel[0].startswith(("Insert →", "Remove ←"))]
    quantity = "Mean payload throughput" if throughput else "Mean latency"
    if len(shifts) == len(panels):
        title = "Array shifts · one element right or left"
        if not throughput:
            quantity = "Mean shift latency"
    elif shifts:
        title = "Memory copy · candidate comparison"
    elif all(name.startswith("overlap_") for name in workloads):
        title = "Overlapping copies · order, repeated sizes and fixed 192 B shifts"
    elif "custom_5" in variants and all(name.startswith("mixed_") for name in workloads):
        title = "Memory copy · mixed workloads"
    if title_override:
        title = title_override
    ranges = "equal weight per run · whiskers: run mean min–max" if average_runs else "whiskers: batch min–max"
    muted = ' class="muted"'
    centered = ' text-anchor="middle"'
    parts = [
        '<style>text{font:13px Arial,sans-serif;fill:#222}'
        '.title{font-size:22px;font-weight:700}.heading{font-size:15px;font-weight:700}'
        '.muted{fill:#505050}.value{font-size:11px}.best{font-weight:700}'
        '.comparison{font-size:12px;fill:#444}'
        '.grid{stroke:#e6e6e6;fill:none}.axis{stroke:#444;fill:none}'
        '.whisker{stroke:#222;fill:none;stroke-width:.8}</style>',
        text(80, 36, title, ' class="title"'),
        text(80, 63, f"{quantity} ({unit}) — {direction}"
             + (" · shift sizes in bytes per element" if shifts else ""), ' class="heading"'),
        text(80, 84, f"Linear scale, zoomed per panel · {ranges} · bold: best mean",
             muted),
    ]
    legend_y = 108
    legend_x = 80
    for variant, color in colors.items():
        width = 46 + 8 * len(variant)
        if legend_x + width > WIDTH - 28:
            legend_x, legend_y = 80, legend_y + 22
        parts.append(f'<rect x="{legend_x}" y="{legend_y - 10}" width="16" height="10"'
                     f' fill="{color}"/>')
        parts.append(text(legend_x + 23, legend_y, variant))
        legend_x += width

    top = legend_y + 25
    if shifts and average_runs and not throughput:
        top = shift_summary(parts, top, shifts, colors, compare)
    # Pair narrow panels while keeping an independent linear scale for each one.
    second = False
    for panel_index, (family, groups) in enumerate(panels):
        pair = (not second and panel_index + 1 < len(panels)
                and ((len(colors) <= 5 and len(groups) <= 2 and len(panels[panel_index + 1][1]) <= 2)
                     or (len(colors) == 6 and len(groups) == len(panels[panel_index + 1][1]) == 1)))
        offset = WIDTH // 2 if second else 0
        left, right = offset + 80, (WIDTH // 2 if pair else WIDTH) - 28
        heading = f"{family} · {groups[0][0]}" if len(groups) == 1 else family
        parts.append(text(left, top + 15, heading, ' class="heading"'))
        upper, lower = top + 29, top + PANEL_HEIGHT - 32
        values = [value for _, summaries in groups for value in summaries.values()]
        ticks = axis_ticks(min(low for _, low, _ in values), max(high for _, _, high in values))
        origin = ticks[0]
        scale = (lower - upper) / (ticks[-1] - origin)
        for tick in ticks:
            y = lower - (tick - origin) * scale
            parts.append(f'<path class="grid" d="M {left} {y:.2f} H {right}"/>')
            parts.append(text(left - 9, y + 4, f"{tick:.4g}", ' text-anchor="end"'))
        axis_title_y = (upper + lower) / 2
        axis_title_x = offset + 18
        parts.append(text(axis_title_x, axis_title_y, unit,
                          f' transform="rotate(-90 {axis_title_x} {axis_title_y})"{centered}'))

        panel_variants = [name for name in colors if any(name in values for _, values in groups)]
        group_width = (right - left) / len(groups)
        bar_width = min(84 if len(groups) == 1 else 58, group_width * 0.83 / len(panel_variants))
        for index, (label, summaries) in enumerate(groups):
            midpoint = left + (index + 0.5) * group_width
            means = [mean for mean, _, _ in summaries.values()]
            best = max(means) if throughput else min(means)
            if len(groups) > 1:
                parts.append(text(midpoint, lower + 21, label, centered))
            if compare and compare[0] in summaries:
                candidate = compare[0]
                for row, baseline in enumerate(compare[1:]):
                    if baseline not in summaries or not summaries[baseline][0]:
                        continue
                    delta = percent_change(summaries[candidate][0], summaries[baseline][0])
                    parts.append(text(midpoint, lower + 39 + row * 18, f"{candidate} vs {baseline}: {delta}",
                                      f' class="comparison"{centered}'))
            for position, variant in enumerate(panel_variants):
                if variant not in summaries:
                    continue
                mean, low, high = summaries[variant]
                x = midpoint + (position - (len(panel_variants) - 1) / 2) * bar_width
                y, y_low, y_high = (lower - (value - origin) * scale
                                    for value in (mean, low, high))
                cap = min(7, bar_width / 5)
                color = colors[variant]
                if len(groups) == 1:
                    parts.append(text(x, lower + 21, variant, centered))
                tip = f"{variant} · {family} · {label}: {mean:.5g} {unit} [{low:.5g}..{high:.5g}]"
                parts.append(f'<rect x="{x - bar_width / 2:.2f}" y="{y:.2f}"'
                             f' width="{bar_width:.2f}" height="{lower - y:.2f}" fill="{color}">'
                             f'<title>{escape(tip)}</title></rect>')
                parts.append(f'<path class="whisker" d="M {x:.2f} {y_high:.2f} V {y_low:.2f}'
                             f' M {x - cap:.2f} {y_high:.2f} h {2 * cap:.2f}'
                             f' M {x - cap:.2f} {y_low:.2f} h {2 * cap:.2f}"/>')
                label_class = "value best" if mean == best else "value"
                parts.append(text(x, y_high - 5, f"{mean:.4g}", f' class="{label_class}"{centered}'))
        parts.append(f'<rect class="axis" x="{left}" y="{upper}" width="{right - left}"'
                     f' height="{lower - upper}"/>')
        if origin > 0:
            parts.append(f'<rect x="{left - 4}" y="{lower - 14}" width="8" height="13" fill="#fff"/>')
            parts.append(f'<path class="axis" d="M {left - 5} {lower - 10} l 10 -3'
                         f' M {left - 5} {lower - 4} l 10 -3"/>')
        second = pair
        if not pair:
            top += PANEL_HEIGHT + (18 * (len(compare) - 1) if compare else 0)

    return "\n".join([
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{WIDTH}" height="{top}"'
        f' viewBox="0 0 {WIDTH} {top}" role="img">',
        f"<title>{escape(title)}</title>",
        '<rect width="100%" height="100%" fill="#fff"/>',
        *parts,
        "</svg>",
        "",
    ])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv", type=Path, help="libcx benchmark CSV")
    parser.add_argument("svg", nargs="?", type=Path, help="output path (default: input with .svg)")
    parser.add_argument("--title", help="override the automatic chart title")
    parser.add_argument("--metric", choices=("latency", "throughput"), default="latency")
    parser.add_argument("--workload", default="*", help="workload name or glob pattern")
    parser.add_argument("--compare", nargs="+", metavar=("VARIANT", "BASELINE"),
                        help="show percent change against one or more baselines for each workload")
    parser.add_argument("--only-compared", action="store_true",
                        help="plot only the --compare variants in their shared workloads")
    parser.add_argument("--average-runs", action="store_true",
                        help="average run means across _layout_ID and _seedN workload labels")
    args = parser.parse_args()
    output = args.svg if args.svg is not None else args.csv.with_suffix(".svg")

    try:
        if args.csv.resolve() == output.resolve() or (output.exists() and output.samefile(args.csv)):
            raise ValueError("output must not overwrite the input CSV")
        workloads = read_workloads(args.csv, args.workload)
        title = args.csv.stem.replace("_", " ").capitalize()
        svg = render_svg(title, workloads, args.metric, args.compare, args.only_compared,
                         args.average_runs, args.title)
        output.write_text(svg, encoding="utf-8")
    except (OSError, ValueError, csv.Error) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")


if __name__ == "__main__":
    main()
