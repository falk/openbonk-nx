"""Compare on/off blocks from a "build_swarm.sh lean" log.

Blocks alternate within one fight. Each "on" block is compared with the mean of
its nearest "off" blocks, which cancels slow changes in the number of enemies.
"""

import argparse
import math
import re
import statistics
from pathlib import Path

SERIES = {
    "wake": ("spin_us", ["ms", "main_cpu_ms", "sent", "skipped", "caught", "slept", "enemies"]),
    "dispatch": ("native", ["update_us", "fixed_us", "checks"]),
    "lean": ("native", ["ms", "map", "input_us", "fade_us", "fade_calls", "originals"]),
}


def blocks(lines, tag, switch):
    rows = []
    for line in lines:
        if f"[{tag}] {switch}=" in line:
            values = {k: float(v) for k, v in re.findall(r"(\w+)=(-?[\d.]+)", line.split(f"[{tag}]")[1])}
            rows.append((values[switch] > 0, values))
    return rows


def compare(rows, key):
    """Mean off, mean on, mean paired difference and its standard error."""
    off = [r[key] for on, r in rows if not on]
    on = [r[key] for on, r in rows if on]
    pairs = []
    for i, (is_on, row) in enumerate(rows):
        if not is_on:
            continue
        before = next((r[key] for o, r in reversed(rows[:i]) if not o), None)
        after = next((r[key] for o, r in rows[i + 1 :] if not o), None)
        if before is not None and after is not None:
            pairs.append(row[key] - (before + after) / 2)
    if len(pairs) < 2:
        return None
    error = statistics.stdev(pairs) / math.sqrt(len(pairs))
    return statistics.mean(off), statistics.mean(on), statistics.mean(pairs), error, len(pairs)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("--skip", type=int, default=1, help="blocks to drop at the start of each series")
    args = parser.parse_args()
    text = args.log.read_text(errors="replace")
    # Judge combat with the weapons granted, not the empty opening.
    start = text.find("[kit] complete=1")
    lines = text[max(start, 0) :].splitlines()
    for tag, (switch, keys) in SERIES.items():
        rows = blocks(lines, tag, switch)[args.skip :]
        print(f"{tag}: {len(rows)} blocks")
        for key in keys:
            result = compare(rows, key) if rows else None
            if result:
                off, on, change, error, count = result
                clear = "clear" if abs(change) > 2 * error else "within noise"
                print(f"  {key:12} off {off:9.3f}  on {on:9.3f}  change {change:+9.3f} ± {error:.3f}  n={count}  {clear}")


if __name__ == "__main__":
    main()
