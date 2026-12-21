# Build and validate Reloaded Asato

[Português (Brasil)](distribution.pt-BR.md) · [README](../README.md)

## Windows x64

Windows 11 x64 is the target for the portable download. Extract the complete ZIP and open `Reloaded Standalone.exe` in the `Reloaded Asato` folder. Keep `Resources` beside the executable. Connect the interface, open **Audio and MIDI** if you need to select an input or output, and click **Play** to monitor.

The source build needs the Visual Studio C++ x64 tools, a Windows SDK, CMake 3.25 or later, Ninja and Python 3.9 or later. Run from the repository root.

```powershell
python scripts/build-windows.py
```

Find `Reloaded-Asato-Windows-x64.zip` and its `.sha256` file in `build/asato-windows-x64/dist/`. In the download folder, compare the hash below with the supplied checksum.

```powershell
Get-FileHash .\Reloaded-Asato-Windows-x64.zip -Algorithm SHA256
```

GitHub Actions uses Windows Server 2025 x64 to compile the app and open it from the extracted ZIP with fresh app settings. The package report ties the amplifier and cabinet captures, listening controls and session restore to the archive hash. Windows 11 desktop acceptance and testing with physical devices remain pending. [Windows workflow](../.github/workflows/windows.yml)

## macOS ARM64

Use Apple Silicon, macOS 27.2 or later, the macOS 27.2 SDK, CMake 3.25 or later, Ninja and Python 3.9 or later.

```sh
bash scripts/build-macos.sh
```

GitHub Actions builds with Xcode 27.2 on Apple Silicon. [macOS workflow](../.github/workflows/macos.yml)

The script writes the ZIP containing the ad hoc signed app and its checksum to `build/asato-macos-arm64/dist/`. Verify the download and extract `Reloaded Standalone.app`.

```sh
shasum -a 256 -c Reloaded-Asato-macOS-arm64.zip.sha256
```

## Automated checks

Both builds pin JUCE 9.0.5 to the same revision and verify the unmodified dependency checkout. The ten CTests cover state and preset roundtrip, audio routing and monitoring, the product interface, offline WAV rendering, MIDI and custom IRs. The MIDI cases exercise queued edits, applying and relearning a selected route, cancelling a lesson and restoring the map. The manifest covers 219 presets, 52 model and interface XMLs, and 10 top bar, cabinet and microphone XMLs. Actions records ZIP checksums, JUnit reports and the MIDI case results for both platforms. [Release notes and evidence scope](releases/v0.1.3.md)
