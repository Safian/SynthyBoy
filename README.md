<p align="center">
  <img src="docs/assets/synthyboy-banner.svg" alt="SynthyBoy — wavetable synthesizer for Akai MPC" width="100%">
</p>

<p align="center">
  <a href="docs/usermanual/README.md"><b>User Manual</b></a> ·
  <a href="docs/usermanual/skin-creation.md"><b>Make your own skin</b></a> ·
  <a href="docs/usermanual/INSTALL.md">Install</a> ·
  <a href="docs/usermanual/factory-sounds.md">Factory sounds</a> ·
  <a href="docs/usermanual/en/support.md">Help</a> ·
  <a href="#building-from-source">Build</a> ·
  <a href="#license">License</a>
</p>

---

SynthyBoy is a free, open-source wavetable synthesizer for standalone Akai MPC hardware. It has its own C++17 sound engine and a touch interface made for the MPC screen, with live waveforms, filter curves and envelopes you can see while you play.

![SynthyBoy PLAY page on the MPC](docs/screens/play.jpg)

## Highlights

- **Four oscillators** that play wavetables, multisamples, samples, grains or spectra, plus a sub oscillator and a noise source.
- **Two filters, six envelopes, fourteen LFOs, eight macros** and a modulation matrix that routes almost anything to anything.
- **Sixteen effects** with band splitters, for finishing a sound without leaving the plugin.
- **184 factory presets** and a library of wavetables, samples and impulse responses, all released under CC0-1.0.
- **Made for the MPC:** MPC XL and MPC Key 61, with pad pressure on the XL's expressive pads.

**Release status** · 0.1.0 is an experimental alpha. Read the [release stages and project compatibility notice](docs/VERSIONS.md) before trying it on your MPC.

## Make the interface your own

Don't let a plugin's original look dictate the way you create. Design a new skin for SynthyBoy or another compatible standalone MPC plugin, offer multiple visual identities for the same sound engine, or build a focused dashboard with the controls you use most on a track.

**[Create your own skin →](docs/usermanual/skin-creation.md)** — the manual skin workflow is available now. **Skin Studio: coming soon**, with tutorials for reskinning, alternative designs and personalized dashboards. Compatibility depends on the target plugin's exposed parameters and display capabilities.

## Get started

1. Download the release archive for your MPC (`aarch64` for the MPC XL, `armv7` for the MPC Key 61).
2. Follow the [installation guide](docs/usermanual/INSTALL.md).
3. Open the [user manual](docs/usermanual/README.md) and pick a [factory sound](docs/usermanual/factory-sounds.md) to start with.

## Building from source

You need CMake 3.22 or newer, a C++17 compiler and Git.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

The MPC plugin builds with `./scripts/build-mpc.sh` and needs the MPC plugin SDK; see [docs/MPC.md](docs/MPC.md) for the SDK path, cross-compilation and packaging.

## For developers

[Architecture](docs/ARCHITECTURE.md) · [parameters](docs/params.json) · [performance](docs/PERFORMANCE.md) · [MPC build and hardware notes](docs/MPC.md) · [UI components](docs/ui-components/README.md) · [agent instructions](AGENTS.md) and [project skills](.agents/skills) · [MPC device tools](tools/mpc-device/README.md)

## Feedback

Bug reports, feature ideas and workflow suggestions are welcome on [GitHub Issues](https://github.com/Safian/SynthyBoy/issues); please look through the open issues first. A useful report names your MPC model, its firmware version, the SynthyBoy version and the steps to reproduce the problem. For a sound-specific problem, attach the `.sbpreset` or a small test project.

## License

Copyright (C) 2026 Safian Szabolcs. Licensed under the GNU Affero General Public License v3.0 or later (`AGPL-3.0-or-later`); see [LICENSE](LICENSE). Third-party notices: [THIRD_PARTY.md](THIRD_PARTY.md) and [NOTICE](NOTICE).

*VST is a registered trademark of Steinberg Media Technologies GmbH.*
