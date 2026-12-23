"""Decode nxlink PC samples using the link map from exactly the same build."""

import argparse
import bisect
import collections
import re
from pathlib import Path


def objects(lines):
    ranges = {}
    services = {}
    text = False
    for line in lines:
        if line.startswith(".text "):
            text = True
        elif text and line.startswith("."):
            break
        if not text:
            continue
        symbol = re.search(r" (0x[\da-f]+)\s+(svc\w+)$", line)
        if symbol:
            services[int(symbol[1], 16)] = symbol[2]
        match = re.search(r" (0x[\da-f]+)\s+(0x[\da-f]+) (.+\.o\)?)$", line)
        if match:
            start, size, obj = match.groups()
            addr = int(start, 16)
            if int(size, 16):
                ranges[addr] = addr + int(size, 16), Path(obj).name
    if not ranges:
        raise ValueError("No text section in link map")
    starts = sorted(ranges)

    def lookup(pc):
        i = bisect.bisect_right(starts, pc) - 1
        end, name = ranges[starts[i]]
        if i < 0 or pc >= end:
            return "unmapped"
        if name == "libnx.a(svc.o)" and starts[i] in services:
            return services[starts[i]]
        return name

    return lookup


def group(obj):
    if obj.startswith(("svcWait", "svcSleep", "svcArbitrateLock")):
        return "wait stubs"
    if obj.startswith("svc") or obj == "libnx.a(svc.o)":
        return "system calls"
    if obj.startswith("libdeko3d"):
        return "deko3d"
    if obj.startswith(("libvkdk", "vulkan_table.")):
        return "vkdk"
    if obj.startswith(
        (
            "java_",
            "jni.",
            "android_ndk.",
            "bionic_",
            "imports.",
            "libc_shim.",
            "linux_svc",
            "so_util.",
            "pthr.",
            "net_shim.",
            "vfs.",
            "vmem.",
            "opensles.",
            "media_ndk.",
        )
    ):
        return "compatibility"
    return "remaining NRO"


def decode(lines, lookup):
    pcs = collections.defaultdict(list)
    for line in lines:
        match = re.search(r"\[(pcs|cpu)\] (\d+) ([01]) (.*)", line)
        if not match:
            continue
        tag, window, thread, data = match.groups()
        key = window, thread
        if tag == "pcs":
            pcs[key].extend(int(v, 16) for v in data.split())
            continue
        fields = {k: int(v) for k, v in re.findall(r"(\w+)=(\d+)", data)}
        offsets = pcs.pop(key, [])
        if len(offsets) != fields["nro"]:
            raise ValueError(f"Incomplete PC packets for {key}")
        counts = collections.Counter(lookup(pc) for pc in offsets)
        yield window, thread, fields, counts


def report(rows):
    for index, name in enumerate(("Unity main", "Presenter")):
        total = collections.Counter()
        hits = collections.Counter()
        files = collections.Counter()
        for window, thread, fields, counts in rows:
            if int(thread) != index:
                continue
            total.update(fields)
            files.update(counts)
            for obj, n in counts.items():
                hits[group(obj)] += n
        if not total:
            continue
        hits.update({k: total[k] for k in ("unity", "il", "other")})
        n = hits.total()
        print(
            f"{name}, {total['frames']} frames, {n} samples, {total['missing']} missed"
        )
        if not n:
            continue
        ms = total["ns"] / total["frames"] / 1e6
        cpu = total["cpu"] / total["frames"] / 1e6
        print(
            f"  {ms:.2f} ms elapsed per present, scheduled CPU {cpu:.2f} ms (0 if unavailable)"
        )
        for label, count in hits.most_common():
            print(
                f"  {label:16} {100 * count / n:5.1f}%  {ms * count / n:5.2f} ms elapsed per present"
            )
        for obj, count in files.most_common(12):
            print(f"    {count:5} {obj}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("map", type=Path)
    parser.add_argument("--windows", action="store_true")
    parser.add_argument(
        "--select", nargs="+", help="aggregate just these CPU window IDs"
    )
    args = parser.parse_args()
    with args.map.open(errors="replace") as stream:
        lookup = objects(stream)
    with args.log.open(errors="replace") as stream:
        rows = list(decode(stream, lookup))
    if args.select:
        rows = [r for r in rows if r[0] in args.select]
        if set(args.select) != {r[0] for r in rows}:
            parser.error("Missing requested window")
    if not rows:
        parser.error("No gameplay samples")
    if args.windows:
        for window in dict.fromkeys(r[0] for r in rows):
            print("Window", window)
            report([r for r in rows if r[0] == window])
    else:
        report(rows)
