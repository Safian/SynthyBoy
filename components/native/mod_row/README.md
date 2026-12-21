# ModRow Native Component

Host-native MPC compound component for modulation matrix rows.

## Public API (`mod_row.py`)

- `build_cell_definition(kind, width, height, *, image_name=None, skins_dir=None)`:
  Builds local component definitions for row cells:
  - `"bar"`: full 56 px high Slider input hitbox (`sliderType`: `TrackAndThumb`, `isBipolar`: `True`, touch target >= 56 px) with a 5 px bipolar rail, a 16 px round thumb and signed readout.
  - `"toggle"`: compact button for POLARITY (`UNI`/`BI`) and ROUTE (`ON`/`OFF`), single value label without repeated header.
  - `"list"` / `"group"`: shared Selector dropdown with centered value and chevron; a tap toggles Data and opens the host list popup (`nativeListOverlay`).
  - `"action"`: MORE action with an EDIT face (`mod_action_edit.png`).
- `build_mod_row_definition(skins_dir=None, *, layout="normal", row_type=None)`:
  Constructs the compound row definition containing all 6 interactive controls (`AMOUNT`, `POLARITY`, `ROUTE`, `SOURCE`, `TARGET`, `MORE`) with individual 56 px touch hitboxes. A two-frame image after SOURCE displays activity through the row's `Live` handle. A cell's `Caption` is bound to a plain alias (`caption_alias`: `CapAmount` ... `CapEdit`); the instance maps it to `WithName[...]/Parameter N`.
- `build_mod_row_definitions(skins_dir=None)`:
  Exports the canonical set of definitions required by ModRow compounds (`modNative_bar_*`, `modNative_toggle_*`, `modNative_list_*`, `modNative_action_*`, `modNativeRowNormal`, `modNativeRowScroll`).
- `build_mod_row_instance(name, row_idx, rect, *, row_type="modNativeRowNormal", ...)`:
  Creates an instance entry (with the `Cap*` `WithName[...]` remaps) binding the continuous amount value, route state, polarity, source and target navigation handles, and MORE action handle.
- `write_assets(dest_dir=IMG_DIR)`:
  Generates PNG assets for dropdown selectors, arrows, buttons, 56 px slider track/revealed/thumb art, the fullwidth catalogue row and its dimmed inactive look (`style.dim_artwork`). Stale PNGs of the folder are deleted first.
- `render_standalone_mod_row(...)`:
  Authentic offline renderer generating fullwidth (1280 px) row previews with zero right-edge clipping.

See the [Mod screen](../../../docs/ui-components/screens/mod.md) for row geometry, bypass state and the live activity dot.

## Verification & Limitations

- **Handle Independence**: 7 matrix row instances resolve their handles independently without cross-row collision.
- The native live dot shows activity only. A continuous deflection arc requires overlay drawing.
- Offline previews and Sketch adapters use synthetic fixtures. Hardware input forwarding requires device verification.
