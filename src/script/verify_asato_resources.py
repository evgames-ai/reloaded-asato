#!/usr/bin/env python3
"""Check that a source tree or app ships the exact release XML set."""

import argparse
from collections import Counter
from hashlib import sha256
import json
from pathlib import Path
from zipfile import ZipFile


def check_files(manifest, files):
    missing = sorted(manifest.keys() - files.keys())
    extra = sorted(files.keys() - manifest.keys())
    altered = sorted(name for name in manifest.keys() & files.keys() if manifest[name] != files[name])
    if missing or extra or altered:
        raise SystemExit(f"Resource manifest mismatch. Missing: {missing}. Extra: {extra}. Changed: {altered}.")
    counts = Counter(name.split("/", 1)[0] for name in files)
    expected_counts = {"presets": 219, "models": 52, "assets": 10}
    if counts != expected_counts:
        raise SystemExit(f"Wrong XML resource counts: {dict(counts)}")
    print("Verified 281 XML resources: 219 presets, 52 models, 10 interface assets.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("resource_tree_or_zip", type=Path)
    parser.add_argument("--zip-prefix", default="Reloaded Standalone.app/Contents/Resources/reconstruction/")
    args = parser.parse_args()
    manifest_path = Path(__file__).resolve().parents[1] / "resources" / "manifest.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))["files"]
    source = args.resource_tree_or_zip
    if source.is_dir():
        files = {p.relative_to(source).as_posix(): sha256(p.read_bytes()).hexdigest()
                 for p in source.rglob("*.xml") if p.is_file()}
    else:
        prefix = args.zip_prefix.rstrip("/") + "/"
        with ZipFile(source) as archive:
            names = [n for n in archive.namelist() if n.startswith(prefix) and n.endswith(".xml")]
            if len(names) != len(set(names)):
                raise SystemExit("The package contains duplicate XML paths.")
            files = {n.removeprefix(prefix): sha256(archive.read(n)).hexdigest() for n in names}
    check_files(manifest, files)


if __name__ == "__main__":
    main()
