# Filter screens: Filter 1 / Filter 2 (`filterScreen`) and the Note / Velo curve screens

## Filter 1 and Filter 2

**Tabs:** Filter 1 (`filter1`), Filter 2 (`filter2`); the view index is the filter number. Each tab holds the window frame, `Screen` (`filterScreen`), the markers, the instance picture, the sentinel and the off veil. **Picture:** `../../screens/filter.jpg`.

**Shows.** `filterScreen` contains the shared modulation editor, `filterNativeEditorSurface` (1280 × 628), the header, PZ toolbars and Edit PZ Curve action. The chain dropdown shows the routing of the two filters (Parallel, F1 to F2, F2 to F1); it is one setting for both tabs. The page stands on the page grid: the response window (8 60 1264 338) and under it the groups MAIN, SHAPE, TRACK and OUT, each a caption with a keyline (`filterBlock_*`). The plugin draws the [response display](../filter-display.md).

**Variants.** F1 + F2 shows both curves and supports editing each active cutoff handle without switching tabs. Formant hides the dual selector and splits the display into an XY pad and read-only formant response. The PZ editor targets only its bound filter. Each toolbar button has its own binary host action. See the Q groups and model gates below for dial assignments.

**Definitions.** `skin/defs_filter.json` (including `filterNativeChain`, `filterNativePzToolbar`, `filterNativeStyle`, the dial twins, `filterNativeEditorSurface`, `filterScreen`).

**Data (blocks of `native_ui_params.h`).** `kFilterBase` (the Filter tabs: 1 or 2), `kCurveView` (the NOTE and VELO tabs: 3 or 4), `kFilterValueBase` (28 value slots, `FilterSlot` in `shell-mpc/native_filter_controls.h`), `kFilterOut` (the five read-only OUT labels), `kFilterFamily` (ordinary, Comb and Formant), `kFilterIndicatorBase` (the dual-response indicator), `kFilterDualAvailable` (the dual-response visibility gate), `kFilterChainMenu` (the routing menu), `kPzAction` / `kPzActionExtra` / `kPzSource` / `kPzAvailability` (PZ editor), `kModTargets`, `kNativeText`. Handles are the same for both tabs; the bound filter is the view index.

**Tab exit and page loading.** On `leftTab` (`shell-mpc/overlay/filter_ui.h`) the targets, the modulations and the PZ toolbar are hidden and `suspendNativeFilter()` suspends the bank: both views, the values and the texts stay readable, so the host paints the next visit whole. The Filter and the NOTE / VELO tabs write only their own slots. `FilterUi::prepareSnapshot()` fills both after a load. Filter 1 and 2 share their slots: a switch between them shows the other filter's values for a few frames. A layout change calls `requestNativeControlNames()`; the name refresh follows in the next display tick.

**Q groups.** One bank per visible group: MAIN [CUTOFF, RESO, MIX, DRIVE], SHAPE [BLEND, VAR] (Comb: [BLEND, COMB]), TRACK [KEYTRACK, ENV 1], OUT [ROUTING, MODEL, STYLE]. Formant: FORMANT [X, Y, TRANSPOSE, SPREAD], MAIN [F RESO, MIX], OUT. The host draws the frame of the active bank on a four-knob device (`page.q_zones` in `components/sizes.json`). Both devices follow the same membership (`FilterUi::qMember`). A dial the style does not read is dimmed in its place and has no knob (`filters::filterUses`).

**Model gating.** The selected model drives a single three-state family handle. A dial the selected model and style do not read (`filters::filterUses`, see [filters](../../dsp-knowledge/filters.md)) stays in its place, dim, without touch, focus and knob (`nativeui::ignored`). CUTOFF, RESO, DRIVE, MIX, KEYTRACK, ENV 1 and VAR share one control per position across ordinary and Comb layouts. KEYTRACK and ENV 1 stand on the page of every model. In Comb mode COMB takes the place of VAR. The physical CUTOFF and RESO cells follow Formant X and Y in Formant mode. The two Formant axis handles are read-only caption values, and the X caption also selects the two-frame response background. Touch tracking uses the physical slot to block a gesture across a model change. Q-Link and modulation still follow the logical parameter. The PZ editor displays its source handle as a single title. The read-only ENV 1 and CLEAN controls use the same selected-filter handles as their active twins. ROUTING and ENV 1 dim while the way of the signal makes them pointless (`shell-mpc/overlay/signal_rules.h`); STYLE of a model with one style has no knob.

**OUT labels.** One active and one dimmed presentation display DEST, BUS 1, BUS 2, LEVEL and PAN. Both use the same five read-only mirrors of the selected filter. Text and units are formatted by the original engine parameter. Neither presentation changes the automation targets. The test `filter_style_display_host` checks both filters and all model families.

## PZ curve editor

`filterNativePzToolbar` (`pz_page` in `components/native/button/button.py`, places from `shell-mpc/ui/pz_native_layout.h`) is the native page of the editor: the header with BACK, the title FILTER 1 DRAWING / FILTER 2 DRAWING, the hint TAP TO ADD A POINT, RESET, DELETE POINT and APPLY, and the window (8 60 1264 560) under it. DELETE POINT is dimmed while no deletable point is selected; APPLY is lit while the draft differs from the loaded drawing and dimmed otherwise. The plugin draws the tabs of the four graphs, the kind of the chosen point, the scales, the response and the points in the window (`shell-mpc/ui/pole_zero_editor.h`). The header cells are 56 high from y 10, below the view markers; their faces are 44 high.

## Filter header

The Filter 1 / 2 header row (title, POWER, chain, F1 + F2, STYLE, CLEAN) is in the skin (`filterHeader` in `skin/defs_filter.json`). The one STYLE dropdown (`filterNativeStyle`, 608 px wide from x 448, variant `header_group`) shows the style of the selected filter with the model as the caption at its left edge (alias `TypeName`, the model's display text; empty when the style carries the name of its model). Its list is the grouped choice list of `shell-mpc/filter_style_groups.h`: the models are the groups and the styles of the model are its rows, a model with one style is a final row of the first level; the chosen row writes the model and the style together (`applyChoiceSelection`). One opener covers both single- and multi-style models. When the selected filter is off, the passive cell uses the same model and style handles with read-only engine sources. The POWER button has a 56 × 56 target between the title and chain. The chain uses one opener for every routing.

## Note and Velo

The header names the input curve (NOTE CURVE or VELOCITY CURVE).

**Tabs:** Note (`filternote`), Velo (`filtervelo`): one tab body each, not instances of `filterScreen`; the view index 3 / 4 is the curve source. [Note](../../screens/note.jpg) and [Velo](../../screens/velo.jpg).

**Shows.** The title and the INIT / UNDO / trash (delete the point) / TARGETS row are the hand-kept header (the standard header cells at y 8, TARGETS at the right edge as on the LFO page) (instances `Note Header` / `Velo Header`, `curveHeader*` in `defs_mod.json`). The modulation editor and targets title (shared), the curve window (8 60 956 452), `Filter Native Glide *` (the glide time of the Master page as a number field, while LEGATO is on), `filterNativeCurveSurface` (`defs_mod.json`: the curve editor controls), the captions GLIDE, USED BY, POINT and GRID (`curveBlock_*`), and the "USED BY" list of up to four destinations with dots, names and amounts and a "more" and an empty line (`Curve Native Used *`). Each number box opens the number menu in the scalar editor domain. X stays between its immediate neighbours. The two endpoint X fields and the final bend are read-only. Target picking opens the shared choice list. The curve canvas is drawn by the plugin (`scalar-curve-editor`, [../scalar-curve-editor.md](../scalar-curve-editor.md)).

**Q groups.** EDIT [POINT, X, Y, CURVE]; LEGATO AND GRID [LEGATO, GRID X, GRID Y, SNAP].

## C++ owners

`shell-mpc/overlay/filter_ui.h` (rows of both filters, Q banks, native bridge, PZ and curve editors), `filter_geometry.h`, `scalar_curve_ui.h`, `mod_rows_page.h`, `mod_rows_controller.h` (the shared logic of its targets and modulations pages), `native_mod_targets_ui.h`; `shell-mpc/native_filter_controls.h`, `shell-mpc/filter_curve_edits.h`; `shell-mpc/ui/filter_display.h`, `pole_zero_editor.h`, `scalar_curve_editor.h`.
