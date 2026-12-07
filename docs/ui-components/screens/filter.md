# Filter screens: Filter 1 / Filter 2 (`filterScreen`, `filterScreenTop`) and the Note / Velo curve screens

## Filter 1 and Filter 2

**Tabs:** Filter 1 (`filter1`), Filter 2 (`filter2`); the view index is the filter number. Each tab holds `Screen` (`filterScreen`), `Screen Top` (`filterScreenTop`), the markers, the instance picture, the caption `Native Caption filter<n> 1` (1084 412 184 20) and the sentinel. **Picture:** `../../screens/filter.jpg`.

**Shows.** `filterScreen`: the modulation editor and targets title (shared), `filterNativeEditorSurface` (0 0 1280 628: power (header row), MODEL, STYLE, OUT, the dials CUTOFF, RESO, DRIVE, MIX, KEYTRACK, the ENV 1 button, VAR, COMB, BLEND (two places: the fourth place of TRACK, or the first place of OUT with the Comb model), the FORMANT dials X, Y, TRANSPOSE, F RESO, SPREAD, CLEAN, each with an `off` twin per filter), the filter chain selector `filterNativeChain` (Parallel, F1 to F2, F2 to F1), the F1 + F2 dual-view button and the PZ toolbars and the `Edit PZ Curve` button. `filterScreenTop`: the title (`Filter Native Title` / `Off`), the four block labels (MAIN, TRACK, OUT, FORMANT; each with an active twin), and the PZ title and hint. Choice and target/source lists open in the list panel (`nativeListPanel`; AGENTS.md). The response display is drawn by the plugin ([../filter-display.md](../filter-display.md)).

**Variants.** The filter model decides which controls apply: the Formant model shows the FORMANT dials, the Comb model the COMB dial in the fourth place of TRACK (BLEND stands first in OUT then; every other model has BLEND in that place); the VAR dial is the formant RESONANCE under the Formant model. The F1 + F2 view shows both filters' curves; the PZ curve editor applies to the selected filter.

**Definitions.** `skin/defs_filter.json` (22: `filterNativeChain`, `filterNativePzToolbar`, `filterNativeModel`, `filterNativeStyle`, the dial twins, `filterNativeEditorSurface`, `filterScreen`, `filterScreenTop`; four unused view/scalar chooser definitions were deleted).

**Data (blocks of `native_ui_params.h`).** `kFilterBase` (the view), `kFilterValueBase` (28 value slots, `FilterSlot` in `shell-mpc/native_filter_controls.h`), `kFilterIndicatorBase` (one indicator: the dual-response toggle), `kFilterChainMenu` (the routing menu), `kPzAction` / `kPzSource` / `kPzAvailability` (PZ editor), `kModTargets`, `kNativeText`. Handles are the same for both tabs; the bound filter is the view index. Retired control IDs in C++: `kClose`, `kView`, `kExpand`, `kScalarView` (`filter_ui.h:67-73`).

**Tab exit and page loading.** On `leftTab` (`shell-mpc/overlay/filter_ui.h:335-344`), `hideNativeControls()` resets `kFilterBase = 0`, `clearNativeTexts()` clears line strings, and targets, modulations, and the PZ toolbar are hidden. There is no read-only display cache on exit yet. `enteringLayout` in `synthyboy_mpc.cpp:2169` protects `0 -> >0` entry with `kNativePaintWindowMs = 150 ms`.

**Q groups.** MAIN [CUTOFF, RESO, DRIVE, MIX], TRACK [KEYTRACK, ENV 1, VAR (Formant: RESONANCE), BLEND], OUT [ROUTING, MODEL, STYLE] and FORMANT [X, Y, TRANSPOSE, SPREAD]. With the Comb model TRACK is [KEYTRACK, ENV 1, VAR, COMB] and OUT is [BLEND, ROUTING, MODEL, STYLE]: BLEND then stands first in OUT with its own Q frame around the BLEND dial. On a four-knob device a touch on a member selects its group and the active group draws its frame (`FilterGeometry::qFrame`); OUT draws a frame only while it holds the BLEND dial (its other members are the ROUTING readout and the header MODEL and STYLE cells). The XL has no drawn frame; its Q-Links follow the same membership (`FilterUi::qMember`).

**BLEND in the skin.** One BLEND dial per model class, each with its F1 and F2 off twin and gated by the model of the selected filter like COMB: `Filter Native Blend 0` (models 0 to 5) and `Filter Native Blend 7` (models 7 to 26) at the fourth place of TRACK (714 444), `Filter Native Blend 6` (the Comb model) at the first place of OUT (822 444). The C++ cell is `cell (FilterBlend)` in `filter_geometry.h`, at the same two places.

## Filter header

The Filter 1 / 2 header row (title, POWER, chain, F1 + F2, MODEL, STYLE, CLEAN) is in the skin (`filterHeader` in `skin/defs_filter.json`). One STYLE selector reads the selected filter model and lists its available styles. A single-style model displays its style as a passive label. When the selected filter is off, the passive readout uses that filter’s own model and saved style.

## Note and Velo

**Tabs:** Note (`filternote`), Velo (`filtervelo`): one tab body each, not instances of `filterScreen`; the view index 3 / 4 is the curve source. **Picture:** none.

**Shows.** The title and the INIT / UNDO / DEL POINT row are the hand-kept header (instances `Note Header` / `Velo Header`, `curveHeader*` in `defs_mod.json`). The modulation editor and targets title (shared), `filterNativeGlide` (874 82 396 36; read-only GLIDE chip), `filterNativeCurveSurface` (`defs_mod.json`: the curve editor controls), the block labels (`Curve Native Block 0/1`), and the "USED BY" list of up to four destinations with dots, names and amounts and a "more" and an empty line (`Curve Native Used *`). Target picking opens the list panel (`nativeListPanel`). The curve canvas is drawn by the plugin (`scalar-curve-editor`, [../scalar-curve-editor.md](../scalar-curve-editor.md)).

**Q groups.** EDIT [POINT, X, Y, CURVE]; LEGATO AND GRID [LEGATO, GRID X, GRID Y, SNAP].

## C++ owners

`shell-mpc/overlay/filter_ui.h` (rows of both filters, Q banks, native bridge, PZ and curve editors), `filter_geometry.h`, `scalar_curve_ui.h`, `mod_rows_page.h`, `native_mod_targets_ui.h`; `shell-mpc/native_filter_controls.h`, `shell-mpc/filter_curve_edits.h`; `shell-mpc/ui/filter_display.h`, `pz_curve_editor.h`, `scalar_curve_editor.h`.
