<p align="center">
  <img src="docs/assets/synthyboy-banner.svg" alt="SynthyBoy — wavetable synthesizer for Akai MPC" width="100%">
</p>

<p align="center">
  <a href="docs/usermanual/README.md"><b>User Manual</b></a> ·
  <a href="docs/usermanual/INSTALL.md">Installation</a> ·
  <a href="docs/usermanual/en/introduction.md">User Guide (EN)</a> ·
  <a href="docs/PERFORMANCE.md">Measurements</a> ·
  <a href="#building-from-source">Build</a> ·
  <a href="#license">License</a>
</p>

---

SynthyBoy is a wavetable synthesizer for standalone Akai MPC hardware. It runs on its own C++17 DSP engine and a native touch interface built for the MPC screen.

**Status:** version `0.1.0`, in active development.
**Hardware:** MPC XL (`aarch64`) and MPC Key 61 (`armv7`).

![SynthyBoy PLAY page on the MPC](docs/screens/play.jpg)

## Why it exists

The MPC's own controls cannot show the plugin's live drawings, so waveforms and curves need their own display. SynthyBoy draws its pages on a separate display layer, and the goal is richer animated interfaces: live waveforms, smooth curves and visual feedback while you play.

The plugin's pages are drawn on the device's graphics hardware where that is possible. An official GPU-backed drawing surface for plugins would make this possible without the workarounds the plugin uses today; if you are interested in that, the project is a good place to start the conversation.

## What is in the box

- **Synthesis engine.** Voice management, oscillators (wavetable, sample, granular, spectral and multisample), envelopes and LFOs, a modulation matrix, filters and effects. Each part is described in [docs/engine-spec](docs/engine-spec/README.md).
- **2,637 parameters**, all listed in the [parameter reference](docs/PARAMETERS.md).
- **Factory content**, released under CC0-1.0 (see [factory content](docs/usermanual/factory-content.md)):

| Preset category | Presets |
| :--- | ---: |
| Bass | 34 |
| Lead | 37 |
| Pad | 40 |
| Pluck | 23 |
| Keys | 29 |
| FX | 21 |
| **Total** | **184** |

Also included: 86 factory wavetables, 12 factory samples, 3 multisample instruments and 3 impulse responses.

## Install

Download the release archive that matches your hardware, then follow the [installation guide](docs/usermanual/INSTALL.md):

- `armv7`: MPC Key 61
- `aarch64`: MPC XL

## User manual

Everything for users lives in the manual: [docs/usermanual/README.md](docs/usermanual/README.md). It is written in English.

## Building from source

**Requirements:** CMake 3.22 or newer, a C++17 compiler and Git. The examples below use Ninja.

Core engine and tests:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

MPC plugin: `./scripts/build-mpc.sh`. It needs the MPC plugin SDK; see [docs/MPC.md](docs/MPC.md) for the SDK path, cross-compilation and packaging.

| CMake option | Default | Meaning |
| :--- | :--- | :--- |
| `SYNTHYBOY_BUILD_TESTS` | `ON` | Build the core tests (CTest) |
| `SYNTHYBOY_BUILD_MPC_SHELL` | `OFF` | Build the MPC plugin shell; needs `MPC_SDK_DIR` |
| `MPC_SDK_DIR` | empty | Path to the MPC plugin SDK |

## Developer documentation

- [Architecture](docs/ARCHITECTURE.md) and [engine overview](core/engine-own/README.md)
- [Engine specification](docs/engine-spec/README.md)
- [Parameters](docs/PARAMETERS.md) and [performance](docs/PERFORMANCE.md)
- [MPC build and hardware notes](docs/MPC.md)
- [UI component catalogue](docs/ui-components/README.md)

## Feedback and bug reports

Report bugs, crashes, audio glitches, or hardware UI issues on [GitHub Issues](../../issues).

- Include your MPC model (Key 61 or XL), firmware version, SynthyBoy version, and steps to reproduce.
- Attach a `.sbpreset` or minimal test project if the issue is preset- or sound-specific.
- Feature requests and workflow suggestions are welcome in [GitHub Issues](../../issues) as well; please check existing open issues first.

## License

Copyright (C) 2026 Safian Szabolcs.
Licensed under the GNU Affero General Public License v3.0 or later (`AGPL-3.0-or-later`). See [LICENSE](LICENSE).

Third-party notices: [THIRD_PARTY.md](THIRD_PARTY.md) and [NOTICE](NOTICE).

*VST is a registered trademark of Steinberg Media Technologies GmbH.*
