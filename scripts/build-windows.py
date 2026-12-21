#!/usr/bin/env python3
"""Build, test and package Reloaded Asato on Windows x64."""

import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
import platform
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "src"
JUCE_REVISION = "d60b7a78030661574a615b586d9325ba7a7fa7dd"
TEST_TARGETS = (
    "RecoveredProductViewTests", "NativeProductSurfaceTests",
    "RecoveredOfflineRender", "StandaloneRuntimeTests", "NativeMidiControllerTests",
    "MidiMappingsPanelTests", "NativeAudioAdapterTests", "NativeIRCacheTests", "RecoveredStateTests",
)
ARCHIVE = "Reloaded-Asato-Windows-x64.zip"
APP_FOLDER = "Reloaded Asato"


def run(*command):
    print(subprocess.list2cmdline([str(arg) for arg in command]), flush=True)
    subprocess.run(command, check=True)


def output(*command):
    return subprocess.check_output(command, text=True).strip()


def prepare_msvc():
    if os.environ.get("VSCMD_ARG_TGT_ARCH", "").lower() != "x64" or not shutil.which("cl"):
        installer = Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"))
        vswhere = installer / "Microsoft Visual Studio/Installer/vswhere.exe"
        if not vswhere.is_file():
            raise SystemExit("Install the Visual Studio C++ x64 tools or use its x64 Developer Command Prompt.")
        location = subprocess.check_output(
            [vswhere, "-latest", "-products", "*", "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
             "-property", "installationPath", "-utf8"], encoding="utf-8-sig"
        ).strip()
        devcmd = Path(location) / "Common7/Tools/VsDevCmd.bat"
        if not location or not devcmd.is_file():
            raise SystemExit("Visual Studio C++ x64 toolchain was not found.")
        print(f"Initializing MSVC x64 from {location}", flush=True)
        command = f'cmd.exe /d /u /s /c ""{devcmd}" -no_logo -arch=x64 -host_arch=x64 >nul && set"'
        settings = subprocess.check_output(command).decode("utf-16-le")
        os.environ.update(line.split("=", 1) for line in settings.splitlines()
                          if "=" in line and not line.startswith("="))
    sdk = os.environ.get("WindowsSDKVersion", "").strip("\\/")
    if os.environ.get("VSCMD_ARG_TGT_ARCH", "").lower() != "x64" or not shutil.which("cl") or not sdk:
        raise SystemExit("The x64 MSVC compiler and Windows SDK must be available.")
    return sdk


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


def validate_packaged_app(archive, checksum):
    with tempfile.TemporaryDirectory(prefix="Asato Windows validation ") as directory:
        root = Path(directory)
        with ZipFile(archive) as zip_file:
            zip_file.extractall(root)
        executable = root / APP_FOLDER / "Reloaded Standalone.exe"

        def run_flow(mode, report_dir, expected_steps):
            report_dir.mkdir(exist_ok=True)
            subprocess.run([executable, "--ui-smoke", "--ui-smoke-data-dir", report_dir,
                            "--ui-smoke-flow", mode], cwd=root, check=True, timeout=90)
            report = json.loads((report_dir / f"flow-{mode}.json").read_text(encoding="utf-8"))
            steps = report["steps"]
            if (not report["passed"] or [step["step"] for step in steps] != expected_steps
                    or any(not step["passed"] for step in steps)):
                raise SystemExit(f"The Windows package {mode} check did not complete.")
            for step in steps:
                if "client_snapshot" in step:
                    capture = report_dir / step["client_snapshot"]
                    filename = f'Asato-Windows-{step["step"].capitalize()}.png'
                    shutil.copy2(capture, archive.parent / filename)
                    step["client_snapshot"] = filename
                    step["sha256"] = sha256(capture.read_bytes()).hexdigest()
            return report

        identity = dict(archive=archive.name, archive_sha256=checksum, runner_os=platform.platform())
        preview = run_flow("package-preview", root / "Preview evidence", ["amplifier", "cabinet"])
        (archive.parent / "windows-preview.json").write_text(
            json.dumps({**preview, **identity}, indent=2) + "\n", encoding="utf-8")
        session_data = root / "Synthetic session evidence"
        audio = run_flow("package-audio", session_data,
                         ["bundled-default", "devices", "back-to-instrument", "play", "mute",
                          "preset-at-150-percent", "portuguese", "save-session"])
        restored = run_flow("package-restore", session_data, ["restore"])
        (archive.parent / "windows-smoke.json").write_text(
            json.dumps({**identity, "audio": audio, "restore": restored}, indent=2) + "\n",
            encoding="utf-8")


def build_app(build, juce, jobs, sdk, commit):
    if not (juce / ".git").exists():
        run("git", "clone", "--depth", "1", "--branch", "9.0.5",
            "https://github.com/juce-framework/JUCE.git", juce)
    if (output("git", "-C", juce, "rev-parse", "HEAD") != JUCE_REVISION
            or output("git", "-C", juce, "status", "--porcelain")):
        raise SystemExit("Use the pinned, unmodified JUCE 9.0.5 checkout.")

    verify = SOURCE / "script/verify_asato_resources.py"
    run(sys.executable, verify, SOURCE / "resources/reconstruction")
    run("cmake", "-S", SOURCE, "-B", build, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
        f"-DJUCE_DIR={juce}", "-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded$<$<CONFIG:Debug>:Debug>",
        f"-DRECONSTRUCTION_PYTHON={sys.executable}", "-DRELOADED_UI_SMOKE_FLOWS=ON")
    run("cmake", "--build", build, "--config", "Release", "--parallel", str(jobs),
        "--target", "ReloadedStandalone")
    archive, checksum = package(build, verify)
    validate_packaged_app(archive, checksum)
    compiler_file = max(build.glob("CMakeFiles/*/CMakeCXXCompiler.cmake"),
                        key=lambda path: path.stat().st_mtime)
    compiler = compiler_file.read_text(encoding="utf-8")
    identity = {
        "commit": commit,
        "juce_revision": JUCE_REVISION,
        "runner_os": platform.platform(),
        "architecture": "x64",
        "configuration": "Release",
        "cmake": output("cmake", "--version").splitlines()[0],
        "compiler": re.search(r'set\(CMAKE_CXX_COMPILER_ID "([^"]+)"\)', compiler).group(1),
        "compiler_version": re.search(r'set\(CMAKE_CXX_COMPILER_VERSION "([^"]+)"\)', compiler).group(1),
        "windows_sdk": sdk,
        "archive": archive.name,
        "sha256": checksum,
        "xmls_verified": 281,
    }
    (archive.parent / "windows-build.json").write_text(json.dumps(identity, indent=2) + "\n", encoding="utf-8")
    print(f"Built and opened package at {archive}")


def test_app(build, jobs, commit):
    dist = build / "dist"
    identity = json.loads((dist / "windows-build.json").read_text(encoding="utf-8"))
    package_hash = sha256((dist / ARCHIVE).read_bytes()).hexdigest()
    if identity["commit"] != commit or identity["sha256"] != package_hash:
        raise SystemExit("The package and test stage must use the same checkout and archive.")
    run("cmake", "--build", build, "--config", "Release", "--parallel", str(jobs),
        "--target", *TEST_TARGETS)
    run(sys.executable, SOURCE / "script/run_asato_release_tests.py", build, "--config", "Release")
    runtime = json.loads((build / "runtime-test-results.json").read_text(encoding="utf-8"))
    if (not runtime["passed"] or runtime["factory_presets_supported"] != 219
            or runtime["factory_fixed_route_snapshot_transitions"] != 436
            or not 0.0 < runtime["factory_fixed_route_output_peak"] <= 1.0
            or runtime["factory_nonfinite_samples"] != 0):
        raise SystemExit("Windows factory-preset and monitoring results do not qualify.")
    print(f"Validated package at {dist / ARCHIVE}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build/asato-windows-x64")
    parser.add_argument("--juce-dir", type=Path)
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--stage", choices=("all", "app", "tests"), default="all")
    args = parser.parse_args()
    if platform.system() != "Windows" or platform.machine().lower() not in ("amd64", "x86_64"):
        raise SystemExit("This build must run on Windows x64.")
    if args.jobs < 1:
        parser.error("--jobs must be at least one")
    sdk = prepare_msvc()
    build = args.build_dir.resolve()
    build.mkdir(parents=True, exist_ok=True)
    if shutil.disk_usage(build).free < 2 * 1024**3:
        raise SystemExit("The build needs at least 2 GiB of free space.")
    commit = output("git", "-C", ROOT, "rev-parse", "HEAD")
    if args.stage != "tests":
        juce = args.juce_dir.resolve() if args.juce_dir else build / "juce"
        build_app(build, juce, args.jobs, sdk, commit)
    if args.stage != "app":
        test_app(build, args.jobs, commit)


if __name__ == "__main__":
    main()
