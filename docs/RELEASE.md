# Releasing SynthyBoy

See the [release stage and project compatibility](VERSIONS.md) for user expectations.

## Product versioning

The product version has ONE source: `<version>major.minor.patch.build</version>` in `mpc-package/version.xml`. CMake (project VERSION, build number), `scripts/product_version.py`, `scripts/build-mpc.sh` (writes `version` and `build` into the built `plugin.json`) and `scripts/package-mpc-release.py` read that file. The VST2 integer version follows the formula major multiplied by 1000 plus minor multiplied by 100 plus patch multiplied by 10 plus the build number, meaning version 0.1.0 build 1 evaluates to 101. State and packs have independent versions. See [state format](ARCHITECTURE.md#42-state-and-preset-format) and [content packs](CONTENT-PACKS.md).

## Release package for the MPC

The release rules require TWO archives, both with the display overlay enabled:
* **armv7**: for MPC Key 61 and all other 32-bit ARM standalone devices (MPC One, One+, MPC Live, Live II, MPC X, X SE, Key 37, Force).
* **aarch64**: for MPC XL and MPC Live III (64-bit ARM / Gen2).

During development and testing, build only for the architecture of the device being worked on (`--arch arm32` for Key 61, `--arch arm64` for XL). Both architectures are built together only for a release or a release candidate.

The two packaging tools produce different archives:
1. **Open MPC release tool (`tools/release.py` from Open MPC)**: packages portable community release archives (`SynthyBoy-<version>-mpc-armv7.zip` and `SynthyBoy-<version>-mpc-aarch64.zip`) with device-side `install.sh` / `uninstall.sh`, `INSTALL.md`, catalog manifest (`mpc-plugin.json`), and self-contained `portable/Safian - VST - SynthyBoy/` plugin directory. Checked on mock artifacts by `scripts/tests/test_open_mpc_release.py` (skipped when the SDK is not available).
2. **Standalone Akai MPC packager (`scripts/package-mpc-release.py`)**: packages built standalone plugin folder(s) directly into two native release archives for extraction to `VST2 Plugins/` on internal drive, SD card, or USB storage:
   - `SynthyBoy-MPC-<version>-armv7.zip`
   - `SynthyBoy-MPC-<version>-aarch64.zip`

### Packaging with the Open MPC release tool

Follow the [Open MPC workflow](https://open-mpc.github.io/workflow.html). Stage each architecture separately using the single-architecture package folder from the native archive. Keep the matching GPU helper and manifest entry in each folder, and exclude the other architecture's binary and helper. Supply the catalog entry XML for that architecture with the permanent SynthyBoy plugin identity.

Set `stage` to the extracted plugin folder, `open_mpc_tools` to the Open MPC tools directory, `entry` to the entry XML, and `version` to the release version. Use `binary=synthyboy-arm32.so` for armv7 or `binary=synthyboy-arm64.so` for aarch64:

```sh
python3 "$open_mpc_tools/release.py" --so "$stage/VST/$binary" --skin "$stage" \
  --entry "$entry" --version "$version" --repo Safian/SynthyBoy \
  --license AGPL-3.0-or-later --so-path "VST/$binary" -o dist/
```

Check each resulting ZIP with `tools/catalog_check.py ARCHIVE --catalog --expect-id synthyboy --expect-repo Safian/SynthyBoy`. Both archives and the registry entry use the same catalog ID. Record the SHA-256 of each ZIP. Smoke-test installation, sound, preset loading, page and Q-Link input, project reopen and uninstall on each target before publishing. Record only the checked combinations of plugin version, device and firmware in `tested.json` at the public repository root.

### Packaging with package-mpc-release.py

From a clean source revision with the MPC SDK configured:

```sh
scripts/release-candidate.sh --source-url https://github.com/Safian/SynthyBoy
```

This checks the merged tree, builds both architectures, and runs `scripts/package-mpc-release.py`. To package an already built plugin folder, pass it with `--plugin-dir` along with `--out` and `--source-url`; `--arch all|armv7|aarch64` selects which archive to make.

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

The included `INSTALL.txt` gives the [installation procedure](usermanual/INSTALL.md), release source URL and license.

## MPC Plugin Program Presets (.xpl)

The Akai MPC host stores instrument preset files in its proprietary Plugin Program (`.xpl`) format under the user preset directory (`MPC Documents/Plugin Presets/Instruments/Safian - VST - SynthyBoy/`) and within the plugin package folder itself (`Presets/NNN-<Category>-<Name>.xpl`).

On the MPC XL, programmatically generated `.xpl` preset files placed directly in the package directory (`<package>/Presets/`) have been verified to appear in and load from the host's **Sounds** browser without manual saving on the device.

### Package integration

The package includes the prepared browser set from `content/browser-presets/` in `Presets/`. Files use the name `NNN-<Category>-<Name>.xpl`. Restart the MPC application after replacing the set to refresh the Sounds browser.

> [!NOTE]
> **Checked on the Key 61:** a set written with the XL path (`/nvme/VST2 Plugins/.../synthyboy-arm64.so`) shows its list and loads its presets on the Key 61, so one shared set serves both. Not verified: the shared set on the MPC XL itself after a package install.

For optional skins, follow the [theme archive workflow](ui-components/theme.md#neon-and-studio-skin-packages).
