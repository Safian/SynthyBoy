# Batch `accept` Report (T-084, T-103, T-104)

## Ticket Status

- **T-104**: **DONE** (`d8c345f90`)
  - Updated `CHECK_EQ (static_cast<int> (paramCount()), 2780)` -> `2784` in `core/tests/test_fxextra_keys.cpp:79` and removed the `T-104` line from `TODO.md`.
- **T-084**: **NOT DONE**
  - Requires updating `docs/screens/macros.jpg` (needs hardware device) and verifying `shell-mpc/accept.sh` runs green (forbidden by this run's no-C++-build / no-ctest constraint). Also `SYNTHYBOY_MPC_SPECTRUM` is still referenced in `shell-mpc/synthyboy_mpc.cpp` and `shell-mpc/tests/*.cpp`. Left `T-084` untouched in `TODO.md`.
- **T-103**: **NOT DONE**
  - Requires building and running `synthyboy_paramdump` (C++ binary) to regenerate `docs/params.json` and `docs/PARAMETERS.md`, which is forbidden by this run's no-C++-build constraint. Left `T-103` untouched in `TODO.md`.

## Checks Run

- `python3 scripts/sync-skin-from-components.py --check`: **PASS** (`sync-skin: skin matches the generators`, exit code 0).
- No C++ build or `ctest` was run, per instructions.
