# SynthyBoy

**SynthyBoy** is a standalone wavetable synthesizer plugin (VST2) built specifically for Akai MPC hardware (**MPC XL**, **MPC Key 61**, and other standalone MPC units). Powered by an original, low-latency C++17 DSP engine and a native MPC touch interface, it brings deep wavetable synthesis, flexible modulation, and studio effects directly to your standalone workflow.

> **Status:** `v0.1.0` (Active Development) · Tested on **MPC XL** and **MPC Key 61**

![SynthyBoy Main Screen](docs/screens/main.jpg)

---

## Key Features

* **Wavetable & Sample Synthesis:** Dual wavetable oscillators with dual warp stages, custom wavetable rendering, and a dedicated sample/multisample oscillator.
* **Expressive Filters:** Multiple filter models including Scream, EMS Ladder, and Diffusor filters, with real-time visual frequency response.
* **Deep Modulation Matrix:** Flexible routing from LFOs (including custom user-drawn shapes), envelopes, macros, and **MPE** (polyphonic aftertouch & slide) to 2,600+ synthesis parameters.
* **Built-In FX & Mixer:** Dual insert filter/FX slots, send buses (B1/B2), Hyper/Dimension, Bode frequency shifter, stereo width utility, and a dedicated channel mixer.
* **Native MPC Experience:** Designed for standalone touchscreen ergonomics with full Q-Link hardware mapping and quality tiers (`Low` / `Medium` / `High`) tailored to your MPC's CPU.

---

## Factory Sound Library

SynthyBoy ships with **184 royalty-free (CC0) factory presets**, **72 wavetables**, **12 samples**, **3 multisample instruments**, and **3 impulse responses**.

| Category | Presets | Highlights |
| :--- | ---: | :--- |
| **Bass** | 34 | *Scream Filter Bass*, *EMS Squelch Bass*, *Custom Shape Wobble* |
| **Lead** | 37 | *Twin Warp Lead*, *MPE Pressure Lead* |
| **Pad** | 40 | *Diffusor Cloud Pad*, *Hyper Dimension Pad*, *Tri-Band Split Texture* |
| **Pluck** | 23 | *Aux Keyscale Pluck* |
| **Keys** | 29 | *Utility Width Keys*, *Just Intonation Keys* (A4 = 440 Hz) |
| **FX** | 21 | *Bode Shifter Drone* |

---

## Installation on Standalone MPC

1. **Download the matching build** for your hardware ([Release Guide](docs/RELEASE.md)):
   * **`aarch64`** — MPC XL (64-bit)
   * **`armv7`** — MPC Key 61 and other 32-bit standalone MPC models
2. **Copy the plugin folder** `Safian - VST - SynthyBoy` into the `VST2 Plugins` directory on your MPC's internal drive or SD/SSD storage.
3. **Rescan plugins** on your MPC (`Preferences > Plugins > Scan`) and load **SynthyBoy** on any Plugin track.

> For detailed setup, Q-Link mappings, and sound design tips, see the **[User Guide (EN)](docs/user-guide/SynthyBoy-MPC-User-Guide.md)**, **[Felhasználói kézikönyv (HU)](docs/user-guide/hu/SynthyBoy-MPC-felhasznaloi-kezikonyv.md)**, and **[Installation Guide](docs/user-guide/INSTALL.md)**.

---

## Documentation

* **Getting Started:** [Installation Guide](docs/user-guide/INSTALL.md) · [User Guide (EN)](docs/user-guide/SynthyBoy-MPC-User-Guide.md) · [Magyar kézikönyv (HU)](docs/user-guide/hu/SynthyBoy-MPC-felhasznaloi-kezikonyv.md)
* **Sound Library:** [Factory Presets](docs/user-guide/factory-sounds.md) · [Wavetables & Samples](docs/user-guide/factory-content.md)
* **Architecture & DSP:** [Engine Overview](core/engine-own/README.md) · [System Architecture](docs/ARCHITECTURE.md) · [Parameter Reference](docs/PARAMETERS.md) · [Benchmarks](docs/PERFORMANCE.md)
* **MPC Development:** [MPC Build & Hardware Notes](docs/MPC.md) · [UI Component Catalogue](docs/ui-components/README.md)

---

## Building from Source

**Requirements:** CMake `>= 3.22`, a C++17 compiler, Git (Ninja recommended), and `MPC_SDK_DIR` for the MPC VST2 shell.

### Build the MPC Plugin

```sh
./scripts/build-mpc.sh
```

See [docs/MPC.md](docs/MPC.md) for cross-compilation (`armv7` / `aarch64`) and packaging instructions.

### Build Core Engine & Run Tests

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

| CMake Option | Default | Description |
| :--- | :--- | :--- |
| `SYNTHYBOY_BUILD_MPC_SHELL` | `OFF` | Build the MPC VST2 shell (requires `MPC_SDK_DIR`) |
| `SYNTHYBOY_BUILD_TESTS` | `ON` | Build unit, real-time, thread, and fuzz tests |
| `SYNTHYBOY_DEFAULT_TIER` | `high` | Default DSP quality tier (`high`, `medium`, `low`) |

---

## License

Copyright (C) 2026 Safian Szabolcs.  
Licensed under the **GNU Affero General Public License v3.0 or later** (`AGPL-3.0-or-later`, see [LICENSE](LICENSE)).

Third-party notices: [THIRD_PARTY.md](THIRD_PARTY.md) · [NOTICE](NOTICE).  
*VST is a registered trademark of Steinberg Media Technologies GmbH.*
