# Contributing to SynthyBoy

Thank you for your interest in contributing to SynthyBoy!

## License

SynthyBoy is licensed under the GNU Affero General Public License v3.0 or later (`AGPL-3.0-or-later`). See [LICENSE](LICENSE) for details. By submitting a pull request, you agree that your contributions will be licensed under `AGPL-3.0-or-later`.

Factory presets, wavetables, samples, and impulse responses are released under `CC0-1.0`.

## Building and Testing Locally

You need CMake 3.22+, a C++17 compiler, Git, and Python 3.

### C++ Core & Tests

```sh
cmake -B build-native -S . -DSYNTHYBOY_BUILD_TESTS=ON
cmake --build build-native --parallel
ctest --test-dir build-native -LE slow --output-on-failure
```

### Python Skin & Documentation Tests

```sh
python3 -m unittest scripts/tests/test_skin_package_validation.py scripts/tests/test_skin_label_overlap.py scripts/tests/test_docs_mpc.py
```

## Code Style & Architecture

- **DSP / UI separation:** Keep the audio engine (`core/`) strictly independent from the MPC UI shell (`shell-mpc/`).
- **C++17:** Follow existing formatting, naming, and header conventions in `core/` and `shell-mpc/`.
- **Public documentation:** Do not reference other commercial synthesizers by name; use general terms such as "similar synthesizers" or "classic analog / modern wavetable synths" where needed.

## Pull Request Checklist

- [ ] Changes are focused and scoped to the task.
- [ ] `core/` DSP and `shell-mpc/` UI remain cleanly separated.
- [ ] No generated build artifacts, temporary files, or local environment paths are committed.
- [ ] `ctest --test-dir build-native -LE slow --output-on-failure` passes.
- [ ] Relevant Python `unittest` checks pass.
