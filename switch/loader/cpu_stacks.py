"""Unwind "cpu_sample stacks" records and rank main-thread functions.

The console sends registers and code or stack pointers found on the stack.
Frame sizes come from the unwind tables in the exact libraries it ran, so no
symbols or frame pointers are needed. IL2CPP names come from global-metadata.
"""

import argparse
import bisect
import collections
import json
import re
import struct
import subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path


class Unwind:
    """CFA rule and return-address slot for each code range."""

    def __init__(self, path, base=0):
        self.starts, self.ends, self.rows = [], [], []
        out = subprocess.run(
            ["readelf", "--debug-dump=frames-interp", "-W", str(path)],
            stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, check=True,
        ).stdout
        items = []
        columns, rows = None, None
        for line in out.splitlines():
            head = re.search(r" FDE .*pc=([\da-f]+)\.\.([\da-f]+)", line)
            if head:
                rows = []
                items.append((int(head[1], 16) - base, int(head[2], 16) - base, rows))
                columns = None
            elif " CIE " in line:
                rows = None
            elif rows is not None and line.strip().startswith("LOC"):
                columns = line.split()
            elif rows is not None and columns and line.strip():
                row = dict(zip(columns, line.split()))
                rows.append((int(row["LOC"], 16) - base, row["CFA"], row.get("ra", "u"), row.get("x29", "u")))
        items.sort(key=lambda item: item[0])
        for start, end, rows in items:
            self.starts.append(start)
            self.ends.append(end)
            self.rows.append(rows)

    def find(self, pc):
        i = bisect.bisect_right(self.starts, pc) - 1
        if i < 0 or pc >= self.ends[i]:
            return None, None
        # A function whose frame never changes prints only its header.
        found = (pc, "sp+0", "u", "u")
        for row in self.rows[i]:
            if row[0] > pc:
                break
            found = row
        return self.starts[i], found


def il2cpp_names(library, metadata):
    """Map method addresses to names. Generic instantiations stay unnamed."""
    meta, elf = metadata.read_bytes(), library.read_bytes()
    magic, version = struct.unpack_from("<Ii", meta)
    if magic != 0xFAB11BAF or version != 29:
        raise ValueError(f"Unsupported metadata version {version}")
    header = struct.unpack_from("<62i", meta, 8)
    strings = header[4]
    methods, types, images = header[10], header[38], header[40]
    image_size = header[41]

    def string(offset):
        start = strings + offset
        return meta[start : meta.index(b"\0", start)].decode("utf-8", "replace")

    shoff = struct.unpack_from("<Q", elf, 40)[0]
    count = struct.unpack_from("<H", elf, 60)[0]
    sections = [struct.unpack_from("<IIQQQQIIQQ", elf, shoff + 64 * i) for i in range(count)]
    relocations = {}
    for section in sections:
        if section[1] == 4:
            for off, info, addend in struct.iter_unpack("<QQq", elf[section[4] : section[4] + section[5]]):
                if info & 0xFFFFFFFF == 1027:
                    relocations[off] = addend
    segments = [(s[3], s[4], s[5]) for s in sections if s[1] != 8 and s[3]]

    def data(address, size):
        for virtual, offset, length in segments:
            if virtual <= address < virtual + length:
                return elf[offset + address - virtual : offset + address - virtual + size]
        return b""

    by_target = collections.defaultdict(list)
    for offset, addend in relocations.items():
        by_target[addend].append(offset)
    names = {}
    for at in range(images, images + image_size, 40):
        fields = struct.unpack_from("<10i", meta, at)
        name = string(fields[0]).encode() + b"\0"
        module = None
        pos = elf.find(b"\0" + name)
        while pos >= 0 and module is None:
            for virtual, offset, length in segments:
                if offset <= pos + 1 < offset + length:
                    for ref in by_target.get(pos + 1 - offset + virtual, ()):
                        if ref + 16 in relocations:
                            module = ref
            pos = elf.find(b"\0" + name, pos + 1)
        if module is None:
            continue
        total = struct.unpack("<I", data(module + 8, 4))[0]
        table = relocations[module + 16]
        for index in range(fields[2], fields[2] + fields[3]):
            kind = types + index * 88
            type_name = string(struct.unpack_from("<i", meta, kind)[0])
            first = struct.unpack_from("<i", meta, kind + 36)[0]
            amount = struct.unpack_from("<H", meta, kind + 64)[0]
            for number in range(first, first + amount) if first >= 0 else ():
                method = methods + number * 32
                token = struct.unpack_from("<I", meta, method + 20)[0] & 0xFFFFFF
                address = relocations.get(table + 8 * (token - 1)) if 0 < token <= total else None
                if address:
                    names.setdefault(address, f"{type_name}.{string(struct.unpack_from('<i', meta, method)[0])}")
    return names


def walk(pc, lr, fp, words, tables):
    """Yield (module, function start, pc) from the sampled frame outward."""
    cfa = 0
    first = True
    for _ in range(64):
        module, address = pc
        table = tables.get(module)
        if not table:
            return
        lookup = address if first else address - 4
        start, row = table.find(lookup)
        yield module, start if start is not None else lookup, lookup
        if start is None:
            # Assembly stubs such as svc calls are leaves with no table.
            if not first:
                return
            pc, first = lr, False
            continue
        _, rule, ra, saved = row
        base = re.fullmatch(r"(\w+)([+-]\d+)", rule)
        if not base:
            return
        if base[1] == "sp":
            next_cfa = cfa + int(base[2])
        elif base[1] == "x29" and fp[0] == "s":
            next_cfa = fp[1] + int(base[2])
        else:
            return
        if ra.startswith("c"):
            pc = words.get(next_cfa + int(ra[1:]))
        elif first:
            pc = lr
        else:
            return
        if saved.startswith("c"):
            fp = words.get(next_cfa + int(saved[1:]), ("x", 0))
        if pc is None or next_cfa < cfa:
            return
        cfa, first = next_cfa, False


def word(text):
    return text[0], int(text[1:], 16)


def samples(lines, windows, tag="stk"):
    for line in lines:
        match = re.search(r"\[" + tag + r"\] (\d+) ([xuins][\da-f]+) ([xuins][\da-f]+) ([xuins][\da-f]+)( .*|$)", line)
        if match and (not windows or int(match[1]) in windows):
            stack = {}
            for item in match[5].split():
                # Another thread's report can land in the middle of a line.
                if not re.fullmatch(r"[\da-f]+:[uins][\da-f]+", item):
                    break
                slot, value = item.split(":")
                stack[int(slot, 16)] = word(value)
            yield int(match[1]), word(match[2]), word(match[3]), word(match[4]), stack


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("elf", type=Path, help="openbonk-unity.elf from the build that ran")
    parser.add_argument("libs", type=Path, help="folder with libunity.so and libil2cpp.so")
    parser.add_argument("metadata", type=Path)
    parser.add_argument("--unity-names", type=Path, help="JSON of libunity address to name")
    parser.add_argument("--select", nargs="+", type=int)
    parser.add_argument("--tag", default="stk", help="stk for the main thread, wk0 to wk2 for job workers")
    parser.add_argument("--top", type=int, default=40)
    parser.add_argument("--under", help="only stacks that contain this function name")
    args = parser.parse_args()
    with ThreadPoolExecutor() as pool:
        jobs = {
            "u": pool.submit(Unwind, args.libs / "libunity.so"),
            "i": pool.submit(Unwind, args.libs / "libil2cpp.so"),
            "n": pool.submit(Unwind, args.elf),
        }
        names = il2cpp_names(args.libs / "libil2cpp.so", args.metadata)
        tables = {key: job.result() for key, job in jobs.items()}
    unity = json.loads(args.unity_names.read_text()) if args.unity_names else {}
    symbols = {}
    for line in subprocess.run(["nm", str(args.elf)], stdout=subprocess.PIPE, text=True).stdout.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[1] in "tTwW":
            symbols[int(parts[0], 16)] = parts[2]
    ordered = sorted(symbols)

    def label(module, start):
        if module == "i":
            return names.get(start, f"il2cpp+{start:x}")
        if module == "u":
            return unity.get(f"{start:x}", f"unity+{start:x}")
        i = bisect.bisect_right(ordered, start) - 1
        return symbols[ordered[i]] if i >= 0 else f"nro+{start:x}"

    own, inclusive, edges = collections.Counter(), collections.Counter(), collections.Counter()
    total = 0
    depth = 0
    with args.log.open(errors="replace") as stream:
        for _, pc, lr, fp, stack in samples(stream, args.select, args.tag):
            frames = [label(m, s) for m, s, _ in walk(pc, lr, fp, stack, tables)]
            if not frames or args.under and args.under not in frames:
                continue
            total += 1
            depth += len(frames)
            own[frames[0]] += 1
            inclusive.update(set(frames))
            edges[" < ".join(frames[:6])] += 1
    if not total:
        parser.error("No stack samples")
    print(f"{total} samples, mean depth {depth / total:.1f}")
    for title, counter in (("Self", own), ("Inclusive", inclusive), ("Leaf paths", edges)):
        print(title)
        for name, n in counter.most_common(args.top):
            print(f"  {100 * n / total:5.1f}%  {name}")


if __name__ == "__main__":
    main()
