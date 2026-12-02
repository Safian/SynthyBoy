# Batch `envlfo` (B03: T-027, T-029) Report

## Tickets

- **T-027**: **NOT DONE** — `lfoEditToggle10` in `skin/defs_lfo.json` could not be converted because no shared On/Off Label definition exists in `skin/defs_common.json` (`components/native/on_off_label/` is a catalogue-only component, not in `components/native/skin-sync.json`), and `skin/defs_common.json` is outside B03's assigned files. Also requires device verification. Left in `TODO.md`.
- **T-029**: **NOT DONE** (code change committed at `a010bdb3`, device check open) — Updated `midY` in `shell-mpc/overlay/env_ui.h` (`layoutFull()`) from `top.bottom() + m` (8 px) to `top.bottom() + 4` (4 px, matching `shell-mpc/overlay/filter_geometry.h`). Left in `TODO.md` because Key 61 verification is required.

## Checks

- No C++ build, `ctest`, or full build run (per instructions).
- No skin JSON files were modified.
