"""Summarize complete windows of presented gameplay frames from one log."""

import argparse
import re
from pathlib import Path


def summarize(lines):
    windows = []
    for line in lines:
        if "[frames] 1280x720 play=1 " not in line:
            continue
        row = dict(re.findall(r"(\w+)=([0-9.]+)", line.split("[frames]")[-1]))
        if (
            not {
                "n",
                "mean_ms",
                "p95_ms",
                "max_ms",
                "over_budget",
                "draws",
                "gpu_ms",
                "fence_ms",
                "acquire_ms",
            }
            <= row.keys()
        ):
            continue
        windows.append({key: float(value) for key, value in row.items()})
    if not windows:
        return "No complete 1280×720 gameplay windows"
    n = sum(r["n"] for r in windows)

    def avg(field):
        return sum(r[field] * r["n"] for r in windows) / n

    rates = sorted({r.get("gpu_hz", 0) for r in windows})
    clocks = ", ".join(f"{r / 1e6:.1f} MHz" if r else "unknown" for r in rates)
    late = sum(r["over_budget"] for r in windows)
    return (
        f"{n:.0f} presents in {len(windows)} gameplay windows at 1280×720\n"
        f"{1000 / avg('mean_ms'):.2f} FPS, mean {avg('mean_ms'):.2f} ms, "
        f"{100 * late / n:.1f}% over 16.67 ms\n"
        f"Worst window p95 {max(r['p95_ms'] for r in windows):.2f} ms, "
        f"longest frame {max(r['max_ms'] for r in windows):.2f} ms\n"
        f"Mean draws {avg('draws'):.1f}, GPU {avg('gpu_ms'):.2f} ms, "
        f"fence {avg('fence_ms'):.2f} ms, acquire {avg('acquire_ms'):.2f} ms\n"
        f"Sampled GPU clocks {clocks}"
    )


def by_view(lines, field="far"):
    """Split an nxlink run at successful camera writes, omitting mixed windows."""
    marker = re.compile(r"\[view\] " + re.escape(field) + r"=([0-9.]+)")
    distance = None
    skip = False
    reports = []
    for line in lines:
        change = marker.search(line)
        if change:
            if reports:
                yield distance, summarize(reports)
            reports = []
            distance = change[1]
            skip = True
        elif "[frames] 1280x720 play=1 " in line and distance is not None:
            if not skip:
                reports.append(line)
            skip = False
    if reports:
        yield distance, summarize(reports)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    split = parser.add_mutually_exclusive_group()
    split.add_argument(
        "--by-view", action="store_true", help="split nxlink reports by far plane"
    )
    split.add_argument(
        "--by-depth",
        action="store_true",
        help="split nxlink reports by camera depth texture mode",
    )
    split.add_argument(
        "--by-objects",
        action="store_true",
        help="split reports by Object layer distance",
    )
    args = parser.parse_args()
    with args.log.open(errors="replace") as stream:
        if args.by_view or args.by_depth or args.by_objects:
            field, label = (
                ("depth", "Depth texture") if args.by_depth else ("far", "Far plane")
            )
            if args.by_objects:
                field, label = "objects", "Object distance"
            for distance, summary in by_view(stream, field):
                print(f"{label} {distance}\n{summary}\n")
        else:
            print(summarize(stream))
