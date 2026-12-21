# Reloaded Asato

**English** · [Português (Brasil)](README.pt-BR.md)

A standalone guitar app for Windows 11 x64 and Apple Silicon Macs. Reloaded brings three amplifiers, cabinets, pedals, EQ, delay, reverb and live utilities into one window. The interface starts in English. Use **EN / PT** to switch languages and save your preference.

## How Reloaded Asato started

Reloaded Asato began at EV Games AI as a study of how Mateus Asato’s tones respond to touch, with Archetype: Mateus Asato as the starting point. We began with the audio chain, from the amps through delay and reverb, then brought it together in a Mac guitar app with its own visual design, presets, MIDI and session recall. The release notes describe the scenarios used to compare against the original audio.

## The rig behind the reference

Mateus described his starting point as an amp with clean headroom, two overdrives, delay and reverb. In 2023, he named the Matchless DC30 and Suhr Badger 35 among his stage amps and the Bogner Shiva 20th Anniversary for recording. He also mentioned his preference for single-coil pickups. That combination helps explain the range from articulate cleans and spacious chords to light crunch and sustained leads.

## What you can play in Reloaded

The **D30** covers responsive cleans and edge-of-breakup sounds. The **Star** goes from a fuller clean to crunch, while the **Vishnu** adds gain and sustain for leads. Compression, two drives and modulation sit before the amps. Echo and reverb come after them. Position the cabinet microphones, load your own IR or choose one of 219 presets.

![Reloaded amplifier with the preset selector and Play button](docs/screenshots/amp.png)

![Reloaded cabinet with independent microphone controls](docs/screenshots/cabinet.png)

## Play

Download the ZIP for your platform. On Windows, extract the entire archive and open **Reloaded Standalone.exe** alongside its `Resources` folder. On Apple Silicon with macOS 27.2 or later, extract and open **Reloaded Standalone.app**. [Downloads](https://github.com/evgames-ai/reloaded-asato/releases)

1. Connect your guitar to an audio interface and set up monitoring.
2. Open **Reloaded Standalone** and click **Play**. If a device needs to be selected, open **Audio and MIDI**.
3. Select a sound from the preset menu. Use **Mute** to stop monitoring.

The three amp icons select Clean, Crunch and Lead. The cabinet can follow the selected amp or keep its own selection. The app saves your tone, input/output settings and MIDI mappings between sessions.

## Build from source

- **Windows x64** · Run `python scripts/build-windows.py` with the Visual Studio C++ x64 tools and a Windows SDK. The ZIP and checksum are written to `build/asato-windows-x64/dist/`.
- **macOS ARM64** · Run `bash scripts/build-macos.sh` on Apple Silicon with the macOS 27.2 SDK. The ZIP and checksum are written to `build/asato-macos-arm64/dist/`.

Install CMake 3.25 or later, Ninja and Python 3.9 or later for either build.

Both GitHub Actions workflows build Release, run ten CTests and verify the **281 XML files**, including **219 presets**, in the checkout and the package. The checks cover editing and learning MIDI mappings with synthetic events. The Windows workflow also opens the extracted app and exercises Play, Mute and session restore with synthetic audio. [Build and validation](docs/distribution.md) · [v0.1.3 release notes](docs/releases/v0.1.3.md)

## Intellectual Property & Clean-Room Disclaimer

 This project is an **independent, clean-room implementation** built entirely from scratch using publicly available academic research, standard DSP mathematics, and open-source libraries under permissive licenses (e.g., MIT, Apache-2.0, BSD).

 - **No Reverse Engineering:** No proprietary binaries, plugins, firmware, or executables from third-party vendors were decompiled, disassembled, or inspected during the development of this software.
 - **Original Assets Only:** All neural network weights, impulse responses (IRs), DSP algorithms, and UI assets included in this repository were originally created, trained on user-owned hardware, or sourced from explicitly permitted open datasets.
 - **Trademarks:** All product names, brands, and company names mentioned for functional comparison or compatibility purposes are the property of their respective owners. Their mention does not imply any affiliation, endorsement, or sponsorship.
