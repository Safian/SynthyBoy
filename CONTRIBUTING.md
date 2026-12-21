# Contributing to SynthyBoy

Search [GitHub Issues](https://github.com/Safian/SynthyBoyVST/issues) before filing a bug or feature request. Include the MPC model, MPC OS and SynthyBoy version, steps to reproduce and, for sound issues, a small test project or `.sbpreset`.

## License

By submitting a pull request, you agree to license the contribution under [AGPL-3.0-or-later](LICENSE). See the [factory content license](docs/usermanual/factory-content.md#license) for shipped assets.

## Build and test

Run only the requested steps under the [alpha policy](AGENTS.md#build-and-check).

Native development needs Git, CMake 3.22+, Ninja, a C++17 compiler and Python 3.

```sh
cmake --preset dev
cmake --build --preset dev
```

Quick tests

```sh
ctest --preset quick
```

For a single native target use `scripts/core-test.sh TARGET... [-- REGEX]`. For cross-compilation, see the [MPC build guide](docs/MPC.md#build).

For script tests, use a Python 3.13 virtual environment and install the test dependencies before configuring CMake.

```sh
python3 -m pip install --only-binary=:all: -r scripts/tests/requirements.txt
python3 scripts/tests/run_py_test.py test_<name>.py
```

For testing on your own MPC, see the [hardware UI test guide](scripts/xl-ui-test/README.md).

For pixel comparisons, use the [CI container](.github/workflows/ci.yml) to match reference fonts. Native buttons use basic FreeType layout even with RAQM installed.

## MD cleaning tools

For a full cleanup, use the global `md-cleaning-tools` workflow. Keep one source per fact and verify every original section against its destination.

- `md-cut-sections --with NEWFILE FILE REGEX` replaces the first matching section and removes any further matches. Without `--with`, it removes all matches.
- [check-doc-links.py](scripts/check-doc-links.py) finds broken links and anchors. [check-doc-refs.py](scripts/check-doc-refs.py) finds stale paths and code references.

## Pull requests

- Keep changes focused. Follow the [architecture](docs/ARCHITECTURE.md) and [project rules](AGENTS.md).
- Update the matching documentation with the behavior it describes. Leave generated build artifacts and local paths out of commits.
- Describe the change and any checks actually requested and performed.
