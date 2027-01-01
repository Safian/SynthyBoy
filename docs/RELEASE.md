# Releasing SynthyBoy

See the [release stage and project compatibility](VERSIONS.md) for user expectations.

## Product versioning

`mpc-package/version.xml` defines the product version `major.minor.patch` for CMake, `scripts/product_version.py`, MPC packaging and the built manifest. The file itself spells it `major.minor.patch.0`, as the `version.xml` of Akai's SDK and of Open MPC plugins does; everywhere else (`plugin.json`, `mpc-plugin.json`, tags, the catalog) it has three parts. VST2 reports `major * 1000 + minor * 100 + patch * 10`. [State](ARCHITECTURE.md#42-state-and-preset-format) and [packs](CONTENT-PACKS.md) have independent versions.

Version lines: the main line (`develop`) carries the version that follows the last tag (`vMAJOR.MINOR.PATCH`). A side branch has the same version as the tag it left. A device build or a stamped screen photo names its source through the git revision printed with the version, not through the version number.

## Parameter freeze at 1.0

Until 1.0 parameters may be added, renamed, moved and removed without a compatibility path: engine keys, host order and native handles. The stages are in [VERSIONS](VERSIONS.md#stages). After any edit of `shell-mpc/host_list.inc` run `python3 scripts/host-list-lock.py renumber`; it moves the bindings of the skin and writes `shell-mpc/host_list.lock`.

Automation and Q-Link assignments store indices into that list. On the release branch of 1.0, before packaging, run once:

```sh
python3 scripts/host-list-lock.py release
```

The `# released N` line freezes the first N entries: `check` (`synthyboy_py_host_list_lock`) and `renumber` reject their removal, move or replacement, and new parameters are appended. Repeat the command on each later release.

## Release package for the MPC

The release rules require TWO archives, both with the display overlay enabled:
* **armv7**: for MPC Key 61 and all other 32-bit ARM standalone devices (MPC One, One+, MPC Live, Live II, MPC X, X SE, Key 37, Force).
* **aarch64**: for MPC XL and MPC Live III (64-bit ARM / Gen2).

During development and testing, build only for the architecture of the device being worked on (`--arch arm32` for Key 61, `--arch arm64` for XL). Both architectures are built together only for a release or a release candidate.

The two packaging tools produce different archives:
1. **Open MPC release tool (`tools/release.py` from Open MPC)**: packages portable community release archives (`SynthyBoy-<version>-mpc-armv7.zip` and `SynthyBoy-<version>-mpc-aarch64.zip`) with device-side `install.sh` / `uninstall.sh`, `INSTALL.md`, catalog manifest (`mpc-plugin.json`), and self-contained `portable/Safian - VST - SynthyBoy/` plugin directory. The optional full integration check requires `release.py` and `catalog_check.py` for the mock archive tests. It can find the shared Open MPC tools from a linked worktree. Set `OPEN_MPC_TOOLS_DIR` to use another Open MPC tools checkout.
2. **Standalone Akai MPC packager (`scripts/package-mpc-release.py`)**: packages built standalone plugin folder(s) directly into two native release archives for extraction to `VST2 Plugins/` on internal drive, SD card, or USB storage:
   - `SynthyBoy-MPC-<version>-armv7.zip`
   - `SynthyBoy-MPC-<version>-aarch64.zip`

### Packaging with the Open MPC release tool

Follow the [Open MPC workflow](https://open-mpc.github.io/workflow.html). [package-open-mpc.py](../scripts/package-open-mpc.py) repacks both native archives of a candidate, one architecture at a time, with the permanent SynthyBoy plugin identity. It runs `catalog_check.py` on each result and writes `SHA256SUMS` over all four archives:

```sh
python3 scripts/package-open-mpc.py --zips CANDIDATE/zips --out dist --tools "$open_mpc_tools"
```

Both archives and the registry entry use the same catalog ID. The portable manifest encodes the SynthyBoy FourCC as hex. The skin validator checks the portable identity against both manifests before interpreting that value as `SfSB`. Before publishing, run the installer and uninstaller on each target. Run [sound-check.py](../tools/sound-check/sound-check.py) on the aarch64 package. On the devices check sound, factory preset loading, page changes, Q-Link input, and saving and reopening a test project. Record the release CPU measurements in the [measurement register](measurements/README.md). Record the checked combinations of plugin version, device and firmware in `tested.json` at the public repository root.

### Catalog warnings

Check the minimum OS reported for each archive. The ARMv7 build linked against GLIBC 2.35 requires MPC OS 3.x. The catalog also flags these imports for review:

- [External modulation](../shell-mpc/external_matrix.h) uses a local Unix domain socket for the bridge.
- [Overlay transport](../shell-mpc/overlay/gpu/helper_transport_linux.h) launches the packaged GPU helper with `posix_spawn` and exchanges messages over a Unix domain socket pair. The [helper](../shell-mpc/overlay/gpu-helper/helper_messages.cpp) uses the inherited socket.
- The [graphics loader](../shell-mpc/overlay/gpu-helper/gl_api.h) opens EGL, GBM and GLESv2 on the device with `dlopen`.

### Packaging with package-mpc-release.py

From a clean source revision with the MPC SDK configured:

```sh
scripts/release-candidate.sh --source-url https://github.com/Safian/SynthyBoy
```

The candidate checks photo freshness once before starting either job. The full suite includes the slow parameter audit. The candidate script runs `scripts/check-merged.sh --full` (including native packaging tests and `shell-mpc/accept.py`) alongside both release builds. It packages both architectures when they pass, without installing, pushing or tagging. Use `--sequential` for a single build slot or `--skip-check` only after a successful full check at that commit. See [release-candidate.sh](../scripts/release-candidate.sh) for output, jobs, screen base and dirty-tree options.

For existing builds pass `--plugin-dir`, `--out`, `--source-url` and optionally `--arch all|armv7|aarch64` to `scripts/package-mpc-release.py`.

The packager refuses a plugin binary built with the developer log (`SYNTHYBOY_MPC_DEV_LOG=ON`); build the release with `scripts/build-mpc.sh --release`.

Every candidate, including `--skip-check`, requires a current host list lock (`python3 scripts/host-list-lock.py check`, from 1.0 on with `--require-frozen`) and fresh catalog photos (`python3 scripts/screen_freshness.py`) before building. Freeze the UI and parameter layout and finish device checks before capturing manual photos. Schedule the capture once, immediately before the final candidate check. For an authorized XL refresh follow [update-images](../.agents/skills/update-images/SKILL.md).

Each invocation prints its own `run.XXXXXXXX` directory under the output root. Use only the **zips** directory of that run after exit status 0. Both archives and checksum files move there together. A failed pack may leave partial files in the **.incomplete** directory. Previous runs remain untouched.

The release command supports macOS Bash 3.2 and uses the default skin archive unless you pass `--skin-archive FILE`.

The packager performs strict verification of the plugin folder before creating the archives:
* **Binaries**:
  - `armv7` requires `VST/synthyboy-arm32.so` and the executable `VST/synthyboy-overlay-gpu-arm32`. Both require ELF 32-bit ARM, machine 40, little-endian.
  - `aarch64` requires `VST/synthyboy-arm64.so` and the executable `VST/synthyboy-overlay-gpu-arm64`. Both require ELF 64-bit AArch64, machine 183, little-endian.
  - `--arch all`: requires both binaries.
* **Manifest & Metadata**: `plugin.json` must declare the matching binary (`file32` for armv7, `file64` for aarch64); the resulting archive includes a clean single-architecture `plugin.json` without dangling references. `version.xml` must exist.
* **Skins**: `Plugin Skins/` must contain `TUI.json` and `Q-Links.json`.
* **Preset order**: Run `python3 scripts/sync-browser-presets.py --lock` and commit `content/preset-order.txt`. It gives new presets their fixed places after the released ones. Never remove a released preset or move its line: projects store the position, and the PRESET field would show another name ([why](dsp-knowledge/skin-host-behaviour.md)).
* **Content**: Run `python3 scripts/check-xpl-set.py --release content` to check the fixed places and compare each browser state with its native preset, including the master gain. `Content/presets/`, every `Content/packs/<pack id>/` and `Presets/*.xpl` must be the content of `--content-root` (default: `content/` of the repository): the same `contentpack.json`, every listed file with its size and checksum, no unlisted file, and the browser presets of `browser-presets.sha256`. A folder built with `--xpl-presets off` is refused.
* **No other file**: a file outside the binaries named by `plugin.json`, the GPU helpers, `Plugin Skins/` (`.json`, `.png`), `Content/colors.json`, `Content/sizes.json`, `Content/screen-photo-build.json` and the checked content is refused.

On any verification failure, the script aborts with a descriptive error message and exit code 1.

Each native ZIP holds one top-level `Safian - VST - SynthyBoy/` folder including `INSTALL.txt`, `LICENSE` and `mpc-plugin.json` (catalog ID, version and architecture; the [Open MPC Plugin Manager](https://github.com/open-mpc/plugin-manager) offers an update to a hand-installed copy only when it can read its version there). Entries are sorted with fixed timestamps and no macOS metadata. Each ZIP has a `.sha256` sidecar.

The included `INSTALL.txt` gives the [installation procedure](usermanual/INSTALL.md), release source URL and license.

## Exporting the public source

Use `scripts/export-public-repo.py --ref COMMIT --out DIR` to export the selected Git commit. The script validates the staged files, links and index before creating the destination. Use `--check` without an output directory to verify a commit. Add `--init-git` when producing a new repository with one initial commit.

The export runs [check-public-links.py](../scripts/check-public-links.py): a link to the private repository, a dead external link or anchor, or a path missing from the published tree fails it (`--offline` leaves out the fetching and is for tests only). Release notes are not part of the tree: once the release tag is pushed, and before the release is published, run it on the public checkout with `python3 scripts/check-public-links.py --root PUBLIC_DIR --self Safian/SynthyBoy --extra NOTES.md`.

## MPC Plugin Program Presets (.xpl)

The Akai MPC host stores instrument preset files in its proprietary Plugin Program (`.xpl`) format under the user preset directory (`MPC Documents/Plugin Presets/Instruments/Safian - VST - SynthyBoy/`) and within the plugin package folder itself (`Presets/NNN-<Category>-<Name>.xpl`).

The MPC **Sounds** browser loads generated `.xpl` files placed in the package directory (`<package>/Presets/`) without a manual save on the device ([tile and engine check](measurements/README.md#m-822), [preset manifest](measurements/README.md#m-812)). One shared set serves the Key 61 and the XL.

### Package integration

Use the [shared Sounds browser set](MPC.md#package-layout). Restart the MPC application after replacement to refresh the browser.

For optional skins, follow the [theme archive workflow](ui-components/theme.md#neon-and-studio-skin-packages).
