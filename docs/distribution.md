# Build and validate on macOS

[Português (Brasil)](distribution.pt-BR.md) · [README](../README.md)

Run `bash scripts/build-macos.sh` from the checkout with CMake, Ninja, Python 3.9 or later and the macOS 27.2 SDK. The script obtains the build dependency at its pinned revision and verifies the checkout before use.

The workflow uses the [Xcode 27 Apple Silicon runner](https://github.com/actions/runner-images/blob/main/images/macos/xcode-27-arm64-Readme.md) and selects Xcode 27.2. It runs parameter and preset roundtrip, native audio, stream routing, UI, MIDI and custom IR tests. The manifest records the 219 presets, 52 model and UI XMLs, and 10 top bar, cabinet and microphone XMLs.

The local script places the ad hoc signed test ZIP and SHA-256 in `build/asato-macos-arm64/dist/`. GitHub Actions reports the tests and checksum for the generated package. Physical audio and MIDI checks and first opening on another Mac remain outside this validation.

To prepare a public installer with the standard Finder opening flow, use Developer ID signing and Apple notarization. [Apple's notarization documentation](https://developer.apple.com/documentation/security/notarizing-macos-software-before-distribution)
