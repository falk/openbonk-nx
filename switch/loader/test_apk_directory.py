"""Check APK setup I/O and extraction with the patched loader and synthetic data."""

import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path


LIB = "lib/arm64-v8a/"
METADATA = "assets/bin/Data/Managed/Metadata/global-metadata.dat"
BLOCK = 256 << 10


def build(source, work):
    executable = work / "apk_directory"
    subprocess.run(
        [
            "cc", "-O2", "-Itest_apk_directory", "-I", source, "test_apk_directory.c",
            source / "apk.c", source / "apkfile.c", source / "fs_cache.c",
            "-Wl,--wrap=fsFileRead,--wrap=fsFsOpenFile,--wrap=fsFileClose",
            "-lz", "-o", executable,
        ],
        check=True,
    )
    return executable


def fixture(apk, code=b"code", broken=None):
    # Three required libraries in the first block, a fourth in the middle,
    # and the ZIP directory in the last. Asset headers span all 17 blocks.
    with zipfile.ZipFile(apk, "w") as archive:
        archive.writestr(LIB + "libunity.so", b"unity")
        archive.writestr(LIB + "libil2cpp.so", code)
        archive.writestr(LIB + "libmegabonk_lua.so", b"lua")
        archive.writestr("assets/bin/Data/globalgamemanagers", b"settings")
        archive.writestr(METADATA, b"metadata")
        for i in range(16):
            if i == 8:
                archive.writestr(LIB + "extra.so", b"extra", zipfile.ZIP_DEFLATED)
                archive.writestr("lib/x86/unused.so", b"ignore")
                archive.writestr(LIB + "nested/unused.so", b"ignore")
            archive.writestr(f"assets/skip/{i}", bytes(BLOCK))
        archive.writestr("assets/last", bytes(100 << 10))
    if broken:
        # Leave the central directory intact. Reading this local header must fail.
        with apk.open("r+b") as f:
            f.seek(archive.getinfo(broken).header_offset)
            f.write(b"BAD!")


def check(executable, root):
    def run():
        return tuple(map(int, subprocess.check_output([executable], cwd=root).split()))

    libs = root / "internal/lib"
    libs.mkdir(parents=True)
    stamp = root / "internal/apk.stamp"
    apk = root / "OpenBonk.apk"
    fixture(apk)
    cold = run()
    assert cold[:3] == (0, 1, 3), cold
    expected = {"libunity.so": b"unity", "libil2cpp.so": b"code", "libmegabonk_lua.so": b"lua", "extra.so": b"extra"}
    assert {p.name: p.read_bytes() for p in libs.iterdir()} == expected
    warm = run()
    assert warm[:3] == (0, 0, 2), warm
    print(f"APK setup read {cold[2]} blocks on extraction and {warm[2]} on reuse out of 17")

    # The stamp tracks a same-size replacement, and an incomplete cache is rebuilt.
    fixture(apk, code=b"edit")
    assert run()[:3] == (0, 1, 3)
    assert (libs / "libil2cpp.so").read_bytes() == b"edit"
    (libs / "extra.so").unlink()
    assert run()[:3] == (0, 1, 3)
    assert (libs / "extra.so").read_bytes() == b"extra"

    # Reject malformed required files even on a hit. A broken additional
    # library on a rebuild must fail before replacing libraries or the stamp.
    saved = stamp.read_bytes()
    fixture(apk, code=b"edit", broken=METADATA)
    assert run()[:2] == (-1, 0)
    fixture(apk, broken=LIB + "extra.so")
    assert run()[:2] == (-1, 0)
    assert (libs / "libil2cpp.so").read_bytes() == b"edit"
    assert stamp.read_bytes() == saved


if __name__ == "__main__":
    source, work = (Path(arg).resolve() for arg in sys.argv[1:])
    with tempfile.TemporaryDirectory(dir=work) as tmp:
        check(build(source, work), Path(tmp))
