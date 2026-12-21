# Reloaded Asato

**English** · [Português (Brasil)](README.pt-BR.md)

A standalone guitar app for Apple Silicon Macs. Reloaded brings three amplifiers, cabinets, pedals, EQ, delay, reverb and live utilities into one window. The interface starts in English. Use **EN / PT** to switch languages and save your preference.

## How Reloaded Asato started

Reloaded Asato began at EV Games AI as a study of how Mateus Asato’s tones respond to touch, with Archetype: Mateus Asato as the starting point. We began with the audio chain, from the amps through delay and reverb, then brought it together in a Mac guitar app with its own visual design, presets, MIDI and session recall. The release notes describe the scenarios used to compare against the original audio.

## The rig behind the reference

Mateus described his starting point as an amp with clean headroom, two overdrives, delay and reverb. In 2023, he named the Matchless DC30 and Suhr Badger 35 among his stage amps and the Bogner Shiva 20th Anniversary for recording. He also mentioned his preference for single-coil pickups. That combination helps explain the range from articulate cleans and spacious chords to light crunch and sustained leads.

## What you can play in Reloaded

The **D30** covers responsive cleans and edge-of-breakup sounds. The **Star** goes from a fuller clean to crunch, while the **Vishnu** adds gain and sustain for leads. Compression, two drives and modulation sit before the amps. Echo and reverb come after them. Position the cabinet microphones, load your own IR or choose one of 219 presets.

![Reloaded amplifier with the preset selector and Play button](docs/screenshots/amp.png)

![Reloaded cabinet with independent microphone controls](docs/screenshots/cabinet.png)

## Play

1. Connect your guitar to an audio interface and set up monitoring.
2. Open **Reloaded Standalone** and click **Play**. If a device needs to be selected, open **Audio and MIDI**.
3. Select a sound from the preset menu. Use **Mute** to stop monitoring.

The three amp icons select Clean, Crunch and Lead. The cabinet can follow the selected amp or keep its own selection. The app saves your tone, input/output settings and MIDI mappings between sessions.

## Build for macOS

Use Apple Silicon with macOS 27.2 or later, the macOS 27.2 SDK, CMake 3.25 or later, Ninja and Python 3.9 or later.

```sh
bash scripts/build-macos.sh
```

The script compiles Release, runs eight automated checks and writes a ZIP containing the ad hoc signed app and its SHA-256 checksum to `build/asato-macos-arm64/dist/`. It verifies all **281 XML files**, including **219 presets**, in the source tree, app and ZIP. GitHub Actions runs the same build on Xcode 27.2 and keeps the ZIP, test report and checksum.

[Build and validation](docs/distribution.md) · [v0.1.0 release notes](docs/releases/v0.1.0.md)

[Windows x64 build plan](docs/windows-build-plan.md)

---

> **Proposed wording quoted for editorial review.** The code records technical analysis of the reference software, and JUCE 9.0.5 is available under AGPLv3 or a commercial license. These facts differ from the clean-room and permissive-license assertions in the proposal. The proposal's claims about asset origin also require supporting evidence. [JUCE license terms](https://github.com/juce-framework/JUCE/blob/9.0.5/LICENSE.md)
>
> ## Intellectual Property & Clean-Room Disclaimer
>
> This project is an **independent, clean-room implementation** built entirely from scratch using publicly available academic research, standard DSP mathematics, and open-source libraries under permissive licenses (e.g., MIT, Apache-2.0, BSD).
>
> - **No Reverse Engineering:** No proprietary binaries, plugins, firmware, or executables from third-party vendors were decompiled, disassembled, or inspected during the development of this software.
> - **Original Assets Only:** All neural network weights, impulse responses (IRs), DSP algorithms, and UI assets included in this repository were originally created, trained on user-owned hardware, or sourced from explicitly permitted open datasets.
> - **Trademarks:** All product names, brands, and company names mentioned for functional comparison or compatibility purposes are the property of their respective owners. Their mention does not imply any affiliation, endorsement, or sponsorship.
