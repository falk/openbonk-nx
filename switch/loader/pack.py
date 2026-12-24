"""Pack the game uncompressed for local use by the NRO.

pack.py RUNTIME.apk [PREPARED.obb] NEW.apk: a Unity build that already contains
the game data needs no OBB.
"""

import pathlib
import shutil
import sys
import zipfile

if len(sys.argv) not in (3, 4):
    raise SystemExit(__doc__)
*sources, dest = map(pathlib.Path, sys.argv[1:])
archives = [zipfile.ZipFile(path) for path in sources]
if len(archives) == 2 and archives[1].read("unity_obb_guid") != archives[0].read("assets/unity_obb_guid"):
    raise SystemExit("APK and OBB GUID mismatch")
with zipfile.ZipFile(dest, "x", compression=zipfile.ZIP_STORED) as out:
    for src in archives:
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
