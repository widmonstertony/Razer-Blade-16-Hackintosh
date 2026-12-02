#!/usr/bin/env python3
"""Assemble this hardware's EFI in a new local directory on macOS."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import plistlib
import secrets
import shutil
import subprocess
import sys
import tempfile
import urllib.request
import uuid
import zipfile
from contextlib import ExitStack

ROOT = Path(__file__).resolve().parent

def sha(data):
    return hashlib.sha256(data).hexdigest()

def checked(data, digest, name):
    if sha(data) != digest:
        raise ValueError(f"SHA-256 mismatch for {name}. No output was installed.")
    return data

def download(url, digest, cache):
    """A completed atomic cache entry can be safely reused by subsequent builds."""
    cached = cache / digest
    if cached.exists():
        return checked(cached.read_bytes(), digest, cached.name)
    print("Downloading", url.rsplit("/", 1)[-1], flush=True)
    req = urllib.request.Request(url, headers={"User-Agent": "Blade16-EFI-builder"})
    with urllib.request.urlopen(req, timeout=90) as response:
        data = checked(response.read(), digest, url)
    with tempfile.NamedTemporaryFile(dir=cache, delete=False) as tmp:
        tmp.write(data)
        tmp_name = tmp.name
    os.replace(tmp_name, cached)
    return data

def personalize(config_file, tool):
    pair = subprocess.check_output([str(tool), "-m", "MacBookPro16,2", "-n", "1"], text=True)
    serial, mlb = (s.strip() for s in pair.strip().split("|"))
    if not (serial.isalnum() and mlb.isalnum() and 10 <= len(serial) <= 12 and len(mlb) == 17):
        raise ValueError("macserial returned an unexpected identity format")
    config = plistlib.loads(config_file.read_bytes())
    mac = bytearray(secrets.token_bytes(6))
    mac[0] = (mac[0] | 2) & 0xfe
    config["PlatformInfo"]["Generic"].update(SystemSerialNumber=serial, MLB=mlb, ROM=bytes(mac), SystemUUID=str(uuid.uuid4()).upper())
    config_file.write_bytes(plistlib.dumps(config, sort_keys=False))

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=ROOT / "build" / "Blade16", help="new directory to create")
    parser.add_argument("--cache", type=Path, default=ROOT / ".cache", help="verified upstream archive cache")
    args = parser.parse_args()
    if sys.platform != "darwin":
        parser.error("Use macOS to run the bundled upstream macserial and ocvalidate tools.")
    if os.geteuid() == 0:
        parser.error("Run as your own user without sudo.")
    output = args.output.expanduser().resolve()
    if output.exists() or str(output).startswith("/Volumes/"):
        parser.error("Choose a new local folder. First build on local storage and copy to an empty USB EFI.")
    cache = args.cache.expanduser().resolve()
    output.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    cache.mkdir(mode=0o700, parents=True, exist_ok=True)
    manifest = json.loads((ROOT / "components.json").read_text())
    with tempfile.TemporaryDirectory(dir=output.parent) as stage, ExitStack() as closers:
        stage = Path(stage)
        tree = stage / "release"
        tree.mkdir(mode=0o700)
        archives = {}
        for rel, spec in manifest["files"].items():
            dst = tree / rel
            dst.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
            if spec.get("template"):
                data = (ROOT / "template" / rel).read_bytes()
            elif "raw" in spec:
                data = download(spec["raw"], spec["sha256"], cache)
            else:
                key = spec["archive"]
                if key not in archives:
                    desc = manifest["archives"][key]
                    download(desc["url"], desc["sha256"], cache)
                    archives[key] = closers.enter_context(zipfile.ZipFile(cache / desc["sha256"]))
                data = archives[key].read(spec["member"])
            dst.write_bytes(checked(data, spec["sha256"], rel))
            if rel.startswith("tools/") or "/MacOS/" in rel:
                dst.chmod(0o755)
        cfg = tree / "EFI/OC/config.plist"
        personalize(cfg, tree / "tools/macserial")
        subprocess.run([str(tree / "tools/ocvalidate"), str(cfg)], check=True)
        if output.exists():
            raise FileExistsError(output)
        tree.rename(output)
    print("Private EFI ready at", output / "EFI")
    print("Copy the EFI folder only to an empty EFI system partition on a spare installer USB.")
    print("Keep the generated identity private and retain it for future use.")

if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError, zipfile.BadZipFile) as exc:
        sys.exit(f"Build stopped: {exc}")
