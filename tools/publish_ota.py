#!/usr/bin/env python3
"""Build a lightweight Godot 4 OTA .pck patch and upload it + manifest.json to Cloudflare R2."""
import argparse
import hashlib
import json
import subprocess
import sys
from pathlib import Path

PROJ_DIR = Path(__file__).resolve().parent.parent
GODOT_EXE = Path(r"C:\Users\machine\.gemini\antigravity\scratch\tools\godot4\Godot_v4.3-stable_win64_console.exe")
UPLOAD_R2 = Path(r"C:\Users\machine\.gemini\config\skills\r2-upload\scripts\upload_r2.py")
CDN_BASE = "https://img.jackeylove.me/wonderburg-ota"


def main() -> int:
    parser = argparse.ArgumentParser(description="Publish Wonderburg Mobile OTA patch to Cloudflare R2")
    parser.add_argument("version", help="Semantic version, e.g. 0.2.1")
    parser.add_argument("notes", nargs="?", default="常规热更新优化", help="Release notes")
    args = parser.parse_args()

    ota_dir = PROJ_DIR / "build" / "ota"
    ota_dir.mkdir(parents=True, exist_ok=True)
    pck_name = f"patch_{args.version}.pck"
    pck_path = ota_dir / pck_name
    manifest_path = ota_dir / "manifest.json"

    print(f"[1/3] Exporting OTA-Patch -> {pck_path}")
    cmd = [
        str(GODOT_EXE),
        "--headless",
        "--path",
        str(PROJ_DIR),
        "--export-pack",
        "OTA-Patch",
        f"build/ota/{pck_name}",
    ]
    res = subprocess.run(cmd, check=False)
    if res.returncode != 0 or not pck_path.exists():
        print("ERROR: Godot --export-pack failed", file=sys.stderr)
        return 1

    sha256 = hashlib.sha256(pck_path.read_bytes()).hexdigest()
    size_kb = pck_path.stat().st_size / 1024.0
    print(f"[2/3] Built {pck_name} ({size_kb:.1f} KB), sha256={sha256}")

    manifest = {
        "version": args.version,
        "pck_url": f"{CDN_BASE}/{pck_name}",
        "sha256": sha256,
        "size_bytes": pck_path.stat().st_size,
        "notes": args.notes,
    }
    manifest_path.write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding="utf-8")

    print("[3/3] Uploading to Cloudflare R2...")
    up_cmd = [
        sys.executable,
        str(UPLOAD_R2),
        "--prefix",
        "wonderburg-ota/",
        "--keep-name",
        str(pck_path),
        str(manifest_path),
    ]
    up_res = subprocess.run(up_cmd, check=False)
    if up_res.returncode != 0:
        print("ERROR: R2 upload failed", file=sys.stderr)
        return 1

    print(f"OTA Published: {CDN_BASE}/manifest.json -> v{args.version}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
