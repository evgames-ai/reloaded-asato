#!/usr/bin/env python3
"""Run the release tests and require a complete passing JUnit report."""

import argparse
from collections import Counter
from pathlib import Path
import subprocess
from xml.etree import ElementTree


TESTS = (
    "recovered-product-view",
    "native-product-surface",
    "recovered-offline-render",
    "recovered-state-roundtrip",
    "standalone-adapter",
    "native-midi-controller",
    "native-midi-queued-learn",
    "native-midi-mapping-edits",
    "native-host-stream",
    "native-custom-ir-files",
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build_dir", type=Path)
    parser.add_argument("--config")
    args = parser.parse_args()
    build = args.build_dir.resolve()
    junit = build / "asato-release-ctest.xml"
    junit.unlink(missing_ok=True)
    command = ["ctest", "--test-dir", str(build), "--no-tests=error", "--output-on-failure",
               "--output-junit", str(junit), "-R", "^(" + "|".join(TESTS) + ")$"]
    if args.config:
        command += ["-C", args.config]
    subprocess.run(command, check=True)

    cases = list(ElementTree.parse(junit).iter("testcase"))
    actual = Counter(case.get("name") for case in cases)
    if actual != Counter(TESTS) or any(
        case.get("status", "run") != "run"
        or {"failure", "error", "skipped"}.intersection(child.tag for child in case)
        for case in cases
    ):
        raise SystemExit(f"Release tests incomplete or failed. Expected {TESTS}, reported {dict(actual)}.")
    print(f"All {len(cases)} release tests passed.")


if __name__ == "__main__":
    main()
