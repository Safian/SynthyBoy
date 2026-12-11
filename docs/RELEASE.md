# Releasing SynthyBoy

How a release is cut and what is in it. SynthyBoy ships for standalone Akai MPC hardware only (see AGENTS.md). The [release stages](VERSIONS.md) describe what users can expect from each release.

## What a release contains

| Asset | Made by | Content |
|-------|---------|---------|
| Two MPC archives (armv7 and aarch64) | Open MPC release tool / `scripts/package-mpc-release.py`, see [Release package for the MPC](#release-package-for-the-mpc) | Each archive carries the matching plugin and display helper, the skin and the factory presets |

## Product versioning

The product version has ONE source: `<version>major.minor.patch.build</version>` in `mpc-package/version.xml`. CMake (project VERSION, build number), `scripts/product_version.py`, `scripts/build-mpc.sh` (writes `version` and `build` into the built `plugin.json`) and `scripts/package-mpc-release.py` read that file. The VST2 integer version follows the formula major multiplied by 1000 plus minor multiplied by 100 plus patch multiplied by 10 plus the build number, meaning version 0.1.0 build 1 evaluates to 101. The state document has its own format version. The loader rejects documents below the current state format and reads recognized fields from a newer document. Compatibility across alpha plugin releases is described in the [project compatibility notice](VERSIONS.md#presets-and-projects). The packs carry their own version field, and for the first release all of them are 0.1.0.

## Content packs

Each content pack contains a `contentpack.json` manifest and the files it lists. See [the pack schema](../schemas/contentpack.schema.json).

Today: `com.safian.synthyboy.factory-presets` (`content/presets`, CC0, 184 presets); `com.safian.synthyboy.factory-wavetables` (`content/factory-wavetables`) and `com.safian.synthyboy.factory-samples` (`content/factory-samples`, 12 samples, 3 instruments, 3 impulse responses) (CC0).

## Release package for the MPC

The release rules require TWO archives, both with the display overlay enabled:
* **armv7**: for MPC Key 61 and all other 32-bit ARM standalone devices (MPC One, One+, MPC Live, Live II, MPC X, X SE, Key 37, Force).
* **aarch64**: for MPC XL and MPC Live III (64-bit ARM / Gen2).

During development and testing, build only for the architecture of the device being worked on (`--arch arm32` for Key 61, `--arch arm64` for XL). Both architectures are built together only for a release or a release candidate.

Two release packaging workflows are supported and verified:
1. **Open MPC release tool (`tools/release.py` of the Open MPC SDK, not part of this repository)**: packages portable community release archives (`SynthyBoy-<version>-mpc-armv7.zip` and `SynthyBoy-<version>-mpc-aarch64.zip`) with device-side `install.sh` / `uninstall.sh`, `INSTALL.md`, catalog manifest (`mpc-plugin.json`), and self-contained `portable/Safian - VST - SynthyBoy/` plugin directory. Checked on mock artifacts by `scripts/tests/test_open_mpc_release.py` (skipped when the SDK is not available).
2. **Standalone Akai MPC packager (`scripts/package-mpc-release.py`)**: packages built standalone plugin folder(s) directly into two native release archives for extraction to `VST2 Plugins/` on internal drive, SD card, or USB storage:
   - `SynthyBoy-MPC-<version>-armv7.zip`
   - `SynthyBoy-MPC-<version>-aarch64.zip`

### Packaging with the Open MPC release tool

```bash
# 32-bit ARM (Key 61 and 32-bit devices)
python3 <open-mpc-sdk>/tools/release.py --so build/synthyboy-arm32.so --skin "build/Safian - VST - SynthyBoy" \
    --entry build/entry-arm32.xml --version <version> --so-path VST/synthyboy-arm32.so -o dist/

# 64-bit AArch64 (MPC XL)
python3 <open-mpc-sdk>/tools/release.py --so build/synthyboy-arm64.so --skin "build/Safian - VST - SynthyBoy" \
    --entry build/entry-arm64.xml --version <version> --so-path VST/synthyboy-arm64.so -o dist/
```

### Packaging with package-mpc-release.py

The standalone Akai MPC plugin folder built by `scripts/build-mpc.sh` (`build-mpc/Safian - VST - SynthyBoy/`) is packaged for release with `scripts/package-mpc-release.py` (`build-mpc.sh` builds the overlay and its GPU helper by default; the installer refuses a package without the helper):

```bash
# Package both architecture archives (default):
scripts/package-mpc-release.py --plugin-dir "build-mpc/Safian - VST - SynthyBoy" --out dist/ --source-url "https://github.com/Safian/SynthyBoy" --arch all

# Or package for a specific architecture:
scripts/package-mpc-release.py --plugin-dir "build-mpc/Safian - VST - SynthyBoy" --out dist/ --source-url "https://github.com/Safian/SynthyBoy" --arch armv7
scripts/package-mpc-release.py --plugin-dir "build-mpc/Safian - VST - SynthyBoy" --out dist/ --source-url "https://github.com/Safian/SynthyBoy" --arch aarch64
```

The packager performs strict verification of the plugin folder before creating the archives:
* **Binaries**:
  - `armv7`: 32-bit ARM shared library (`VST/synthyboy-arm32.so`) must exist and match ELF header requirements (ELF 32-bit ARM, machine 40, little-endian). If present, GPU helper `VST/synthyboy-overlay-gpu-arm32` must be 32-bit ARM ELF and executable.
  - `aarch64`: 64-bit AArch64 shared library (`VST/synthyboy-arm64.so`) must exist and match ELF header requirements (ELF 64-bit AArch64, machine 183, little-endian). If present, GPU helper `VST/synthyboy-overlay-gpu-arm64` must be 64-bit AArch64 ELF and executable.
  - `--arch all`: requires both binaries.
* **Manifest & Metadata**: `plugin.json` must declare the matching binary (`file32` for armv7, `file64` for aarch64); the resulting archive includes a clean single-architecture `plugin.json` without dangling references. `version.xml` must exist.
* **Skins**: `Plugin Skins/` must contain `TUI.json` and `Q-Links.json`.
* **Presets**: `Content/presets/` must contain at least 100 `*.sbpreset` files.

On any verification failure, the script aborts with a descriptive error message and exit code 1.

The output consists of `SynthyBoy-MPC-<version>-armv7.zip` and `SynthyBoy-MPC-<version>-aarch64.zip`, each holding exactly the single top-level plugin folder `Safian - VST - SynthyBoy/` with architecture-tailored `INSTALL.txt` and `LICENSE` included inside the folder. The archives are reproducible (sorted entries, fixed timestamps, macOS metadata files such as `._*` and `.DS_Store` excluded) and accompanied by `<zip>.sha256`.

`INSTALL.txt` explains installation to `VST2 Plugins` on an internal drive or external USB/SD storage, required MPC OS version (3.10.1 or later), enabling the enhancement switches under **Preferences → Enhancements (Beta)** (**Enable Enhancements** and **External Plugin Support**), how to load the instrument, removal, third-party plugin stability notes, the AGPL-3.0-or-later license and source repository URL, and the Akai / inMusic disclaimer.

## MPC Plugin Program Presets (.xpl)

The Akai MPC host stores instrument preset files in its proprietary Plugin Program (`.xpl`) format under the user preset directory (`MPC Documents/Plugin Presets/Instruments/Safian - VST - SynthyBoy/`) and within the plugin package folder itself (`Presets/NNN-<Category>-<Name>.xpl`).

On the MPC XL, programmatically generated `.xpl` preset files placed directly in the package directory (`<package>/Presets/`) have been verified to appear in and load from the host's **Sounds** browser without manual saving on the device.

### Package integration

The package includes the prepared browser set from `content/browser-presets/` in `Presets/`. Files use the name `NNN-<Category>-<Name>.xpl`. Restart the MPC application after replacing the set to refresh the Sounds browser.

> [!NOTE]
> **Checked on the Key 61:** a set written with the XL path (`/nvme/VST2 Plugins/.../synthyboy-arm64.so`) shows its list and loads its presets on the Key 61, so one shared set serves both. Not verified: the shared set on the MPC XL itself after a package install.



For an optional Skin Studio theme, select a verified archive using the
[theme archive workflow](ui-components/theme.md#neon-and-studio-skin-packages).
