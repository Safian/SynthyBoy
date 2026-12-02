# Batch `skin1` Report (T-061, T-062, T-063, T-080)

## Ticket Status

- **T-080**: **DONE** (`a9c8d89d`)
  - Updated `schemas/skin-tui.schema.json` to require `version == 2` whenever `additionalInvalidatingHandles` is present.
  - Updated `check_handle_list_shape` in `scripts/validate_synthyboy_skin.py` to enforce `version == 2` when `additionalInvalidatingHandles` is present.
  - Added `test_additional_invalidating_handles_requires_version_2` in `scripts/tests/test_skin_alias_rules.py`.
  - Documented the rule in `docs/dsp-knowledge/skin-host-behaviour.md`.
  - Ran `mpc-expert index` (289 documents, 4305 chunks, 1 changed).
  - Removed T-080 from `TODO.md`.

- **T-063**: **DONE** (`3b6fffe1`)
  - Replaced `popup="fx editor choice menu"` default in `build_titled_selector` (`components/native/selector/selector.py`) with `popup=None`, which clears `actions` and appends a `ListOpen` `Button` (`TRANSPARENT_HIT`).
  - Removed T-063 from `TODO.md`.

- **T-061**: **NOT DONE** (left in `TODO.md`)
  - Reason: Requires XL hardware verification ("XL-verify `play_sub_pan_*` & reverb tile icon"), which cannot be performed in this offline environment.

- **T-062**: **NOT DONE (partial: `43dfde80`)** (left in `TODO.md`)
  - Completed: Removed dead `SYNTHYBOY_CONTROL_LOOK=flat` branches in `components/style.py` and removed 4 orphan PNGs in `components/native/meter/img/` (`mixer_meter_192_idle.png`, `mixer_meter_192_peak.png`, `mixer_meter_408_idle.png`, `mixer_meter_408_peak.png`).
  - Outstanding: `modNative_toggle_*` migration, `button.py` vs `tune.py` `shaded_box` alignment, `selector.py:1346` `dropdown_look`, and `level`/`pan` `catalog.json` 36/48/56 px & inactive variants.

## Checks Run

- `python3 scripts/sync-skin-from-components.py --check`: **PASS** (`sync-skin: skin matches the generators`)
- `python3 -m unittest scripts/tests/test_skin_alias_rules.py`: **PASS** (6 tests in 1.588s, `OK`)
- `mpc-expert index`: **PASS** (`documents: 289, chunks: 4305, changed: 1`)
