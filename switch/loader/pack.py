"""Combine the launcher's prepared OBB and Unity runtime for local use by the NRO."""

import pathlib
import shutil
import sys
import zipfile

apk, obb, dest = map(pathlib.Path, sys.argv[1:])
with zipfile.ZipFile(apk) as runtime, zipfile.ZipFile(obb) as data:
    if data.read("unity_obb_guid") != runtime.read("assets/unity_obb_guid"):
        raise SystemExit("APK and OBB GUID mismatch")
    with zipfile.ZipFile(dest, "x", compression=zipfile.ZIP_STORED) as out:
        for src in (runtime, data):
            for entry in src.infolist():
                name = entry.filename
                if not name.startswith(
                    (
                        "assets/bin/Data/",
                        "assets/aa/",
                        "lib/arm64-v8a/",
                        "assets/ThirdPartyNotices/",
                    )
                ):
                    continue
                if ".." in name.split("/") or name in out.NameToInfo:
                    raise ValueError(name)
                with src.open(entry) as before, out.open(name, "w") as after:
                    shutil.copyfileobj(before, after, 1 << 20)
        print(len(out.namelist()), "runtime files")
