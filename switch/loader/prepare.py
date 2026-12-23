"""Use the Android launcher's own Linux Steam import code on the build host."""

import hashlib
import pathlib
import runpy
import shutil
import subprocess
import sys
import tempfile
import zipfile

root = pathlib.Path(__file__).resolve().parents[2]
apk, steam, jar, output = (pathlib.Path(x).resolve() for x in sys.argv[1:])
if output.exists():
    raise SystemExit("Use a new OBB path")
if (
    hashlib.sha256(jar.read_bytes()).hexdigest()
    != "518080049ba83181914419d11a25d9bc9833a2d729b6a6e7469fa52851356da8"
):
    raise SystemExit("Expected org.json:json:20180813")
helper = runpy.run_path(str(root / "tools/check-dual-research-launcher.py"))
jdk = pathlib.Path(shutil.which("javac")).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix="openbonk-import-") as tmp:
    work = pathlib.Path(tmp)
    classes = work / "classes"
    classes.mkdir()
    with zipfile.ZipFile(apk) as archive:
        for info, name in helper["diagnostic_entries"](archive):
            target = work / "assets/openbonk-diagnostic" / name
            target.parent.mkdir(parents=True, exist_ok=True)
            with archive.open(info) as src, target.open("xb") as dst:
                shutil.copyfileobj(src, dst)
    subprocess.run(
        [
            sys.executable,
            root / "tools/build-etc2-quality-jni.py",
            "--target",
            "host",
            "--java-home",
            jdk,
            "--output",
            work / "libopenbonk_texture.so",
        ],
        check=True,
    )
    subprocess.run(
        [
            jdk / "bin/javac",
            "--release",
            "8",
            "-cp",
            jar,
            "-d",
            classes,
            *helper["sources"](),
            root / "switch/loader/Prepare.java",
        ],
        check=True,
    )
    subprocess.run(
        [
            jdk / "bin/java",
            "-Djava.library.path=" + tmp,
            "-cp",
            f"{classes}:{jar}",
            "com.megabonk.launcher.Prepare",
            work / "assets",
            work / "cache",
            steam,
            work / "main.obb",
        ],
        check=True,
    )
    shutil.move(work / "main.obb", output)
