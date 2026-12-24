"""Compare stock, experimental and Unity Profile replays by 120-frame window."""

import argparse
import re
from collections import Counter
from pathlib import Path
from statistics import mean


def read_run(lines):
    frames, counts = {}, Counter()
    for line in lines:
        if "[frames]" in line and "play=1 " in line:
            row = {k: float(v) for k, v in re.findall(r"(\w+)=(-?[\d.]+)", line.split("[frames]")[-1])}
            if row.get("n") == 120 and row.get("window", 0) > 0:
                window = int(row["window"])
                if window in frames:
                    raise ValueError(f"duplicate window {window}")
                frames[window] = row
        elif "[stock]" in line:
            values = {k: int(v) for k, v in re.findall(r"(\w+)=(\d+)", line.split("[stock]")[-1])}
            if "live" in values:
                counts["peak_sampled_live"] = max(counts["peak_sampled_live"], values.pop("live"))
            counts.update(values)
    if not frames:
        raise ValueError("no complete gameplay windows")
    return frames, counts


def summarize(rows, windows):
    def avg(key):
        return mean(rows[w][key] for w in windows)

    return (1000 / avg("mean_ms"), avg("mean_ms"), avg("gpu_ms"), avg("draws"), avg("enemies"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", nargs="+", type=Path)
    args = parser.parse_args()
    runs = {}
    for path in args.logs:
        with path.open(errors="replace") as log:
            rows, counts = read_run(log)
        runs[path] = rows
        print(path.name, len(rows), "windows", dict(counts))
    windows = sorted(set.intersection(*(set(rows) for rows in runs.values())))
    if not windows:
        parser.error("no shared windows")
    if len({rows[w]["gpu_hz"] for rows in runs.values() for w in windows}) != 1:
        parser.error("GPU clock mismatch")
    for label, subset in [("All matched", windows), ("Second half", windows[len(windows) // 2:])]:
        print(f"{label} ({len(subset) * 120} frames, windows {subset[0]}–{subset[-1]})")
        print("Log                     FPS     ms  GPU ms   draws  enemies")
        for path, rows in runs.items():
            fps, ms, gpu, draws, enemies = summarize(rows, subset)
            print(f"{path.name:20} {fps:6.2f} {ms:6.2f} {gpu:7.2f} {draws:7.1f} {enemies:8.1f}")


if __name__ == "__main__":
    main()
