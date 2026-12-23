#!/usr/bin/env python3
"""Assemble a Switch-stripped Unity workspace and build OpenBonk-Switch.apk.

Merges a local AssetRipper base project with this checkout's unity/OpenBonk
overlay, strips the 252 Android*Probe.cs files and Android diagnostic observers,
and invokes Unity 2023.2.22f1 in batch mode with OPENBONK_SWITCH enabled.
"""
import argparse
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parent.parent.parent
ASSEMBLER = ROOT / "tools" / "assemble-unity-workspace.py"
DEFAULT_UNITY = Path("/data/unity/editors/2023.2.22f1/Editor/Unity")

STRIP_EXACT = {
    "AndroidMinimapDiagnostic.cs",
    "AndroidEnemyDissolveObserver.cs",
    "AndroidGhostSaveObserver.cs",
    "AndroidResultsGlyphAudit.cs",
    "AndroidStandardMaterialExperiment.cs",
    "AndroidTouchControls.cs",
    "AndroidLauncherControlChoice.cs",
    "AndroidLauncherLocalizationImport.cs",
}


def strip_android_bloat(workspace: Path) -> int:
    scripts = workspace / "Assets" / "Scripts" / "Assembly-CSharp"
    removed = 0
    if not scripts.is_dir():
        return 0
    for path in list(scripts.iterdir()):
        name = path.name
        base = name[:-5] if name.endswith(".meta") else name
        if (base.startswith("Android") and base.endswith("Probe.cs")) or base in STRIP_EXACT:
            path.unlink()
            if not name.endswith(".meta"):
                removed += 1
    return removed


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base-project", required=True, type=Path, help="Reconstructed Unity base project")
    parser.add_argument("--workspace", type=Path, default=Path("/data/unity/workspace-switch"),
                        help="Output Unity workspace directory (must not exist unless --reuse-workspace)")
    parser.add_argument("--output-apk", type=Path, default=Path("/data/unity/OpenBonk-Switch.apk"),
                        help="Output APK path")
    parser.add_argument("--unity", type=Path, default=DEFAULT_UNITY, help="Path to Unity 2023.2.22f1 Editor binary")
    parser.add_argument("--reuse-workspace", action="store_true", help="Reuse existing workspace directory")
    parser.add_argument("--prepare-only", action="store_true", help="Assemble and strip workspace without building")
    args = parser.parse_args()

    if not args.reuse_workspace:
        if args.workspace.exists():
            parser.error(f"{args.workspace} already exists; pass --reuse-workspace, choose another path or remove it yourself")
        subprocess.run(
            [sys.executable, str(ASSEMBLER), "--base-project", str(args.base_project), "--output", str(args.workspace)],
            check=True,
        )
        removed = strip_android_bloat(args.workspace)
        print(f"[build_switch_apk] Stripped {removed} Android probe/observer/touch scripts from {args.workspace}")

    if args.prepare_only:
        return 0

    if not args.unity.is_file():
        print(f"Unity Editor not found at {args.unity}", file=sys.stderr)
        return 2

    env = os.environ.copy()
    env["OPENBONK_SWITCH_APK"] = str(args.output_apk.resolve())
    cmd = [
        str(args.unity),
        "-batchmode",
        "-quit",
        "-nographics",
        "-projectPath", str(args.workspace.resolve()),
        "-buildTarget", "Android",
        "-executeMethod", "SwitchBuild.BuildSwitchApk",
        "-logFile", "-",
    ]
    print("[build_switch_apk] Running:", " ".join(cmd))
    subprocess.run(cmd, env=env, check=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
