"""Measure simulation progress over wall time, including slow partial frame windows."""

import argparse
import math
import re
from collections import defaultdict
from pathlib import Path
from statistics import median


def visibility(lines):
    """Keep the initial pileup separate from steady equipped combat."""
    groups = defaultdict(list)
    elapsed = 0
    equipped = 0
    for line in lines:
        if "[kit] complete=" in line or "[kit] maxed=" in line:
            elapsed = 0
            equipped = 40 if "maxed=1" in line else 10 if "complete=1" in line else 0
        elif "[step] mode=3" in line:
            interval = re.search(r"wall=([\d.]+)", line)
            if interval:
                elapsed += float(interval[1])
        elif "[screen]" in line and equipped and elapsed >= 10:
            row = {k: int(v) for k, v in re.findall(r"(\w+)=(-?\d+)", line)}
            if not {"level", "live", "buffer", "sampled", "visible"} <= row.keys():
                continue
            if (row["level"] == equipped and row["sampled"] == row["buffer"]
                    and 0 <= row["visible"] <= row["sampled"] and row["live"] >= 0):
                groups[equipped].append(row)
    for level, samples in sorted(groups.items()):
        shown = sorted(r["visible"] for r in samples)
        p90 = shown[math.ceil(.9 * len(shown)) - 1]
        yield (f"Level {level} weapons, {len(shown)} samples, "
               f"median live {median(r['live'] for r in samples):g}, "
               f"visible median {median(shown):g}, p90 {p90}, peak {shown[-1]}")


def summarize(lines):
    phases = defaultdict(list)
    previous = None
    equipped = False
    comparison = None
    walls = False
    blocks = defaultdict(list)
    last_block = -1
    for line in lines:
        if "[comparison] walls" in line:
            walls = True
        change = re.search(r"\[phase\] block=(\d+) native=([01])", line)
        if change:
            last_block, comparison = map(int, change.groups())
            previous = None  # drop samples that straddle a solver switch
            continue
        if "[frames]" in line and "play=0 " in line:
            previous = None
        if "[kit] complete=" in line:
            equipped = "[kit] complete=1" in line
            previous = None  # exclude the interval containing the inventory grant
        if "[step] mode=" not in line:
            continue
        row = dict(re.findall(r"(\w+)=([-\d.]+)", line.split("[step]")[-1]))
        if not {"wall", "game", "updates", "ticks", "peak", "mode", "enemies"} <= row.keys():
            previous = None
            continue
        current = int(row["enemies"])
        # Counts are sampled at interval boundaries. Exclude the initial ramp.
        if int(row["mode"]) == 3 and not equipped:
            continue
        if previous is not None:
            values = {k: float(v) for k, v in row.items()}
            if min(previous, current) >= 295:
                if comparison is None:
                    phases[int(row["mode"])].append(values)
                else:
                    blocks[last_block].append((comparison, values))
            if int(row["mode"]) == 3:
                phases[4].append(values)
        previous = current
    # Block K is complete only after the marker for K+1 arrives.
    # Require data from all four blocks and the intended ABBA ordering.
    for start in range(0, last_block - 3, 4):
        group = [blocks[i] for i in range(start, start + 4)]
        if all(rows and rows[0][0] == expected
               for rows, expected in zip(group, (1, 0, 0, 1))):
            for rows in group:
                for native, values in rows:
                    phases[5 + native].append(values)
    labels = ("Normal", "One tick", "Restored", "Equipped", "Equipped all counts",
              "Fresh wall checks" if walls else "Unity contacts",
              "Cached wall checks" if walls else "Native crowd")
    for mode, name in enumerate(labels):
        rows = phases[mode]
        if not rows:
            continue
        def total(field):
            return sum(r[field] for r in rows)

        wall, updates = total("wall"), total("updates")
        if wall <= 0 or updates <= 0:
            continue
        yield (
            f"{name}: {wall:.2f} s, {updates:.0f} player loops, "
            f"{1000 * wall / updates:.2f} ms/loop, "
            f"{total('ticks') / updates:.2f} ticks/loop "
            f"(peak {max(r['peak'] for r in rows):.0f}), "
            f"{total('game') / wall:.3f} game s/wall s"
        )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    with args.log.open(errors="replace") as stream:
        rows = list(summarize(stream))
        stream.seek(0)
        rows.extend(visibility(stream))
    if not rows:
        parser.error("No complete near-cap or equipped intervals")
    print("\n".join(rows))
