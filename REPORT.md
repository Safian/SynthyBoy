# Batch B10 Docs Report

- **T-091**: DONE (`377ef817`) — Updated `.agents/skills/akai-mpc-ssh-deploy/SKILL.md:35` and `docs/MPC.md:687` to use `--arch arm32` / `--arch arm64` for dev/worker builds and reserve `--arch all` for RC/release.
- **T-096**: DONE (`ea92300f`) — Verified `content/factory-wavetables/` has 86 wavetable files (`Analog` 26, `Digital` 12, `Metallic` 12, `Noise` 12, `Spectral` 12, `Vocal` 12) and updated `docs/usermanual/INSTALL.md:31`. (`docs/release/CHANGELOG-draft.md` does not exist in this worktree.)
- **T-106**: DONE (`f7735c75`) — Verified `content/presets/*/*.sbpreset` has 184 files (`Bass` 34, `FX` 21, `Keys` 29, `Lead` 37, `Pad` 40, `Pluck` 23) and documented the breakdown in `docs/usermanual/factory-sounds.md:5`.
- **T-107**: DONE (`2e28ab52`) — Removed unverified preset `%` values from `docs/usermanual/mpce-pads.md` §6 while preserving preset names, behavior descriptions, and `docs/MPC.md` citation.
- **T-108**: DONE (`1c4d759c`) — Added `m-043`, `m-044`, `m-045` to `docs/measurements/measurements.csv`, regenerated `docs/measurements/README.md` via `python3 scripts/build-measurements.py`, and updated `docs/dsp-knowledge/platform-key61.md:10-12` to reference them.
- **T-098**: NOT DONE — Stale `.archive/`-moved path references span 159 files including C++ source/test/bench/tool/Python files outside this docs-only batch's assigned file scope; left `T-098` in `TODO.md` untouched.

## Checks
- `python3 scripts/build-measurements.py`: passed (`wrote 45 rows to docs/measurements/README.md`).
- `python3 scripts/sync-skin-from-components.py --check`: passed (exit code 0).
