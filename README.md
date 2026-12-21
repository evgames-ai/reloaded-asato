# Reloaded Asato

**English** · [Português (Brasil)](README.pt-BR.md)

A standalone guitar app for Apple Silicon Macs. Reloaded brings three amplifiers, cabinets, pedals, EQ, delay, reverb and live utilities into one window. The interface starts in English. Use **EN / PT** to switch languages and save your preference.

![Reloaded amplifier with the preset selector and Play button](docs/screenshots/amp.png)

![Reloaded cabinet with independent microphone controls](docs/screenshots/cabinet.png)

## Play

1. Connect your guitar to an audio interface and set up monitoring.
2. Open **Reloaded Standalone** and click **Play**. If a device needs to be selected, open **Audio and MIDI**.
3. Select a sound from the preset menu. Use **Mute** to stop monitoring.

The three amp icons select Clean, Crunch and Lead. The cabinet can follow the selected amp or keep its own selection. The app saves your tone, input/output settings and MIDI mappings between sessions.

## Build for macOS

Use Apple Silicon with macOS 27.2 or later, the macOS 27.2 SDK, CMake, Ninja and Python 3.9 or later.

```sh
bash scripts/build-macos.sh
```

The script compiles Release, runs six automated checks and writes a signed test ZIP and SHA-256 to `build/asato-macos-arm64/dist/`. It verifies all **281 XML files**, including **219 presets**, in the source tree, app and ZIP. GitHub Actions runs the same build on Xcode 27.2 and keeps the test report and checksum.

[Build and validation](docs/distribution.md) · [v0.1.0 release notes](docs/releases/v0.1.0.md)
