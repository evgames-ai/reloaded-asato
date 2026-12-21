#!/usr/bin/env python3
"""Build, test and package Reloaded Asato on Windows x64."""

import argparse
from hashlib import sha256
import json
from pathlib import Path
import platform
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from xml.etree import ElementTree
from zipfile import ZIP_DEFLATED, ZipFile


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "src"
JUCE_REVISION = "d60b7a78030661574a615b586d9325ba7a7fa7dd"
TARGETS = (
    "ReloadedStandalone", "RecoveredProductViewTests", "NativeProductSurfaceTests",
    "RecoveredOfflineRender", "StandaloneRuntimeTests", "NativeMidiControllerTests",
    "NativeAudioAdapterTests", "NativeIRCacheTests", "RecoveredStateTests",
)
ARCHIVE = "Reloaded-Asato-Windows-x64.zip"
APP_FOLDER = "Reloaded Asato"


def run(*command):
    print(subprocess.list2cmdline([str(arg) for arg in command]), flush=True)
    subprocess.run(command, check=True)


def output(*command):
    return subprocess.check_output(command, text=True).strip()


def verify_windows_executable(executable):
    with executable.open("rb") as stream:
        if stream.read(2) != b"MZ":
            raise SystemExit("The standalone app is missing its Windows executable header.")
        stream.seek(0x3c)
        offset = int.from_bytes(stream.read(4), "little")
        stream.seek(offset)
        if stream.read(4) != b"PE\0\0" or stream.read(2) != struct.pack("<H", 0x8664):
            raise SystemExit("The standalone app must be a Windows x64 executable.")


def package(build, verify):
    source_resources = SOURCE / "resources/reconstruction"
    executable = build / "ReloadedStandalone_artefacts/Release/Reloaded Standalone.exe"
    verify_windows_executable(executable)
    dist = build / "dist"
    dist.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".asato-package-", dir=dist) as directory:
        staging = Path(directory)
        app = staging / APP_FOLDER
        resources = app / "Resources/reconstruction"
        resources.mkdir(parents=True)
        shutil.copy2(executable, app)
        shutil.copytree(source_resources, resources, dirs_exist_ok=True)
        shutil.copytree(SOURCE / "assets/reloaded-materials", resources / "assets/reloaded-materials")
        font_licenses = app / "Resources/FontLicenses"
        font_licenses.mkdir()
        for notice in (SOURCE / "assets/fonts").glob("*-OFL.txt"):
            shutil.copy2(notice, font_licenses)
        run(sys.executable, verify, resources)

        archive = staging / ARCHIVE
        with ZipFile(archive, "w", ZIP_DEFLATED) as zip_file:
            for path in sorted(app.rglob("*")):
                if path.is_file():
                    zip_file.write(path, path.relative_to(staging).as_posix())
        run(sys.executable, verify, archive,
            "--zip-prefix", f"{APP_FOLDER}/Resources/reconstruction/")
        checksum = sha256(archive.read_bytes()).hexdigest()
        sidecar = staging / f"{ARCHIVE}.sha256"
        sidecar.write_bytes(f"{checksum}  {ARCHIVE}\n".encode("ascii"))
        archive.replace(dist / ARCHIVE)
        sidecar.replace(dist / sidecar.name)
    shutil.copy2(SOURCE / "resources/manifest.json", dist / "windows-xml-manifest.json")
    return dist / ARCHIVE, checksum


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build/asato-windows-x64")
    parser.add_argument("--juce-dir", type=Path)
    parser.add_argument("--jobs", type=int, default=2)
    args = parser.parse_args()
    if platform.system() != "Windows" or platform.machine().lower() not in ("amd64", "x86_64"):
        raise SystemExit("This build must run on Windows x64.")
    if args.jobs < 1:
        parser.error("--jobs must be at least one")
    build = args.build_dir.resolve()
    build.mkdir(parents=True, exist_ok=True)
    if shutil.disk_usage(build).free < 2 * 1024**3:
        raise SystemExit("The build needs at least 2 GiB of free space.")
    juce = args.juce_dir.resolve() if args.juce_dir else build / "juce"
    if not (juce / ".git").exists():
        run("git", "clone", "--depth", "1", "--branch", "9.0.5",
            "https://github.com/juce-framework/JUCE.git", juce)
    if (output("git", "-C", juce, "rev-parse", "HEAD") != JUCE_REVISION
            or output("git", "-C", juce, "status", "--porcelain")):
        raise SystemExit("Use the pinned, unmodified JUCE 9.0.5 checkout.")

    verify = SOURCE / "script/verify_asato_resources.py"
    run(sys.executable, verify, SOURCE / "resources/reconstruction")
    run("cmake", "-S", SOURCE, "-B", build, "-G", "Visual Studio 17 2022", "-A", "x64",
        f"-DJUCE_DIR={juce}", "-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded$<$<CONFIG:Debug>:Debug>",
        f"-DRECONSTRUCTION_PYTHON={sys.executable}", "-DRELOADED_UI_SMOKE_FLOWS=OFF")
    run("cmake", "--build", build, "--config", "Release", "--parallel", str(args.jobs),
        "--target", *TARGETS)
    run(sys.executable, SOURCE / "script/run_asato_release_tests.py", build, "--config", "Release")

    runtime = json.loads((build / "runtime-test-results.json").read_text(encoding="utf-8"))
    if (not runtime["passed"] or runtime["factory_presets_supported"] != 219
            or runtime["factory_fixed_route_snapshot_transitions"] != 436
            or runtime["factory_fixed_route_output_peak"] > 1.0
            or runtime["factory_nonfinite_samples"] != 0):
        raise SystemExit("Windows factory-preset and monitoring results do not qualify.")

    archive, checksum = package(build, verify)
    project = ElementTree.parse(build / "ReloadedStandalone.vcxproj")
    compiler_file = max(build.glob("CMakeFiles/*/CMakeCXXCompiler.cmake"),
                        key=lambda path: path.stat().st_mtime)
    compiler = compiler_file.read_text(encoding="utf-8")
    identity = {
        "commit": output("git", "-C", ROOT, "rev-parse", "HEAD"),
        "juce_revision": JUCE_REVISION,
        "runner_os": platform.platform(),
        "architecture": "x64",
        "configuration": "Release",
        "cmake": output("cmake", "--version").splitlines()[0],
        "compiler": re.search(r'set\(CMAKE_CXX_COMPILER_ID "([^"]+)"\)', compiler).group(1),
        "compiler_version": re.search(r'set\(CMAKE_CXX_COMPILER_VERSION "([^"]+)"\)', compiler).group(1),
        "windows_sdk": project.findtext(".//{*}WindowsTargetPlatformVersion"),
        "archive": archive.name,
        "sha256": checksum,
        "xmls_verified": 281,
    }
    (archive.parent / "windows-build.json").write_text(json.dumps(identity, indent=2) + "\n", encoding="utf-8")
    print(f"Validated package at {archive}")


if __name__ == "__main__":
    main()
