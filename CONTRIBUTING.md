# Contributing to SynthyBoy

Contributions to the engine, MPC interface, testing and documentation are welcome. Use [GitHub Issues](https://github.com/Safian/SynthyBoyVST/issues) for bugs and feature requests. Search existing issues first. Include the MPC model, MPC OS and SynthyBoy version, steps to reproduce and, for sound issues, a small test project or `.sbpreset`.

## License

By submitting a pull request, you agree to license the contribution under [AGPL-3.0-or-later](LICENSE). See the [factory content license](docs/usermanual/factory-content.md#license) for shipped assets.

## Build and test

Native development needs Git, CMake 3.22+, Ninja, a C++17 compiler and Python 3.

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset quick
```

For a single native target use `scripts/core-test.sh TARGET... [-- REGEX]`. For cross-compilation, see the [MPC build guide](docs/MPC.md#build).

For script tests, use a Python 3.13 virtual environment and install the test dependencies before configuring CMake.

```sh
python3 -m pip install --only-binary=:all: -r scripts/tests/requirements.txt
python3 scripts/tests/run_py_test.py test_<name>.py
```

For testing on your own MPC, see the [hardware UI test guide](scripts/xl-ui-test/README.md).

The pixel comparisons use the [CI container](.github/workflows/ci.yml) to reproduce the font rasterization of the committed reference artwork. The native button font helper selects the basic FreeType layout explicitly, independently of optional RAQM support.

## Pull requests

- Keep changes focused. Follow the [architecture](docs/ARCHITECTURE.md) and [project rules](AGENTS.md).
- Update the matching documentation with the behavior it describes. Leave generated build artifacts and local paths out of commits.
- Run the checks for the affected layer and include results in the pull request. For UI work, follow the [hardware photo and UI closure workflow](.agents/skills/mpc-screen-photo/SKILL.md).
