# Reloaded Asato Windows x64 build plan

[Português (Brasil)](windows-build-plan.pt-BR.md) · [README](../README.md)

The first target is a portable **Windows 11 x64** standalone app with the Reloaded look, English as the default language, and the saved **EN / PT** preference. With a usable interface connected, the intended flow is to open the app, select a preset and click **Play**. **Audio and MIDI** provides device selection when needed. Physical guitar, interface and MIDI checks remain a validation debt.

## Port and package

1. Add a Windows build script and a separate GitHub Actions job on the `windows-2025` x64 runner. Keep the pinned JUCE 9.0.5 checkout and record the compiler, Windows SDK, CMake version and build configuration. Start with MSVC and select floating-point settings based on the DSP regressions. [GitHub runner reference](https://docs.github.com/en/actions/reference/runners/github-hosted-runners) · [MSVC floating-point options](https://learn.microsoft.com/en-us/cpp/build/reference/fp-specify-floating-point-behavior)
2. Qualify the Windows DSP profile and device setup through the app’s normal entry points. Review the platform-specific choices for amps, EQ, modulation and resampling, and exercise a synthetic input through the same audio callback used for monitoring. [Runtime parameter binding](../src/app/NativeParameterBinding.h) · [Signal path](../src/dsp/NativeSignalPath.cpp)
3. Stage the executable, interface materials, required runtime dependencies, font notices and `Resources/reconstruction` in a layout the app resolves relative to the executable. Reuse the existing XML manifest for the source tree, staged directory and Windows ZIP. Verify that the PCM and UI test fixtures run from a clean Git checkout. [Resource lookup](../src/app/Main.cpp) · [XML manifest](../src/resources/manifest.json)

## Acceptance

- **Clean build.** The Windows Actions job produces `Reloaded-Asato-Windows-x64.zip`, a SHA-256 file, a manifest verification result for **281 XMLs** and a JUnit report tied to the commit. The macOS build and test job passes on that commit too.
- **Eight tests pass.** Require `recovered-product-view`, `native-product-surface`, `recovered-offline-render`, `recovered-state-roundtrip`, `standalone-adapter`, `native-midi-controller`, `native-host-stream` and `native-custom-ir-files`. The preset sweep covers all **219 presets and 436 monitored transitions**, with finite samples and a maximum sample peak of **1.0 at unity gain**.
- **Fresh Windows session.** Extract the ZIP outside the source tree into a path containing spaces. Open the executable, load Default and exercise Play, Mute, device selection, a virtual or synthetic audio path, language switching and session restoration. Check preset selection and navigation at 100% and 150% display scaling. Verify custom IR loading and MIDI mapping in the automated tests. Record the Windows version, package hash and results.
- **PCM evidence.** Repeat the offline scenarios with identical inputs and verify deterministic PCM per Windows build. For bit-for-bit claims against a reference product, use matching, verified Windows reference captures. Record each case's sample rate, routing, block size and mismatches. The macOS ARM64 comparison applies to its archived reference. [Mac comparison and validation](releases/v0.1.0.md)

The Windows ZIP is ready for user validation when the clean build, tests and fresh-session check all pass with evidence tied to the same package.
