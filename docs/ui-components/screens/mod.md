# Mod screen

**Tab:** Mod (`mod`, function key Mod): one tab body. **Picture:** `../../screens/mod.jpg`.

## What it shows

- **Matrix page**: the header (instance `Mod Header`, `modHeader*` in `defs_mod.json`: title, the mode switch ALL / BY SOURCE / BY DEST, count and ADD) and seven rows (`modNativeRowNormal`, or `modNativeRowScroll` with the scrollbar) with their column headers. SOURCE, TARGET and AMOUNT share one label each across both layouts. POLARITY and STATE move with the scrollbar. The Source Group and Target Group selectors are direct tab instances of the same `modHeaderGroupSource` component, with concrete `Data` / `ListOpen` bindings and mutually exclusive mode gates. They use the shared list container, as do row `SOURCE`, `TARGET` and slot-detail `AUX SOURCE`; a leaf row applies and ends the list.
- Every box of a row is 40 px high in its 56 px touch cell. The source and target cells are 220 and 288 px wide; their amount rail adjusts in the scrolling layout. The selected route number is highlighted and bypass dims the source, target, amount and polarity without disabling input.
- The live dot sits between SOURCE and TARGET in both matrix layouts. Its two-frame image reads the row’s `kModLive` handle. It lights when the enabled route’s live source and amount produce a modulation above the dead zone. The seven handles are checked during the Mod display poll and reported to the host only when their values change. [Key 61 poll measurement](../../measurements/README.md#m-677).
- **Slot page** (one slot; `mod_slot_controls` in `components/native/tabs/tabs.py`, places in `shell-mpc/ui/mod_slot_layout.h`): BACK, title, DELETE (first press arms CONFIRM?, second press deletes); SOURCE, TARGET and AMOUNT; POLARITY radios; ROUTE ON and STEREO; SCALED BY source, INVERT and the auxiliary CURVE; under the window the dials CURVE, DELAY, RISE and FALL. The auxiliary controls show while a source is chosen, STEREO for an internal target, a CURVE while no drawn curve replaces it (flags `kModDetailApplies`, 0 outside the page).
- **Panes** of the slot window (`shell-mpc/ui/mod_slot_display.h`, plugin-drawn): SHAPE, the output over the source value beside the straight line; TIME, a source step and the output after DELAY, RISE and FALL. The laws are `core/engine/matrix/mod_shape.h`.
- **Targets and modulations pages** (`nativeModulationEditor`, `nativeModulationRoute` in `defs_common.json`): BACK, title, count, pager and ADD in the header; six rows of name, depth bar, UNI / BI, ON and ×. A row that is off is dimmed; its depth and polarity take no touch and no Q-Link turn on Mod, Macros and Env.
- **Source board**. An empty matrix centres each row of shortcuts independently. The rows contain ENV 1–3, LFO 1–4, MACRO 1–4, WHEEL / VELO / AT / KEY, and PITCH / FIXED. `ALL SOURCES` (`modBoardAllSourcesOpener`, handle `kModBoardControl + 1`) opens the shared list. Once a slot is in use, the first entry in its source list opens `TARGETS OF <source>` (`shell-mpc/overlay/mod_ui.h`, `showTargets`).
- The modulation editor and targets keyline (shared), the texts (count, detail title, empty lines).

## Definitions

`skin/defs_mod.json` (30: `modNative_*` controls, `modNativeRowNormal`, `modNativeRowScroll`, `modHeader*`, `curveEditNumber_140x56`, `filterNativeCurveSurface`), and the picker rows and the modulation editor in `defs_common.json`. The view is gated by `kModView` (`mod::View`: Hidden, Matrix, MatrixScroll, DetailDelay, DetailBeats).

## Page-loading / suspend

`ModUi::leftTab` calls `suspendNative` to disarm touch, wheel and Q input, drop gestures, renew bank revisions, hide the full frame and clear the targets modal. It clears `nativeModBoard` only for an open shared picker (`kPageList`, `ListGate`). Matrix, navigation, detail, quick-add and Mod text remain readable without clearing other pages’ text. The navigation opener ignores events while suspended. On return `ModUi::update` drains pending writes before rearming and republishing.

## Data


Blocks of `shell-mpc/native_ui_params.h`: `kModView`, `kModRows`, `kModFields`, `kModNavigation`, `kModDetailControl` (`moddetail`), `kModBoardControl` (`modboard`), `kModTargets`, `kNativeText`. The slots are the engine parameters `modNN.*` (64 slots).

A target in an effect slot (`fxiNN.pNN`) is named after the effect the slot holds (`Distortion Drive`; the second EQ in chain order is `EQ 2 ...`), and the target lists leave out the values an empty slot or its effect does not have: `shell-mpc/overlay/fx_slot_names.h`.

The shared TARGETS editor binds external slots even though their engine destination is NONE. Captions are produced by the same destination-label helper for every source page, and reflect armed, off, busy and cycle-blocked status. The ADD opener and its hit area are gated by free slot capacity in both TARGETS and MODULATIONS. All remove actions use the same scalar and content reset as the matrix.

## Q groups

Matrix: four groups, [ROW, SOURCE, TARGET, AMOUNT] of the selected slot, [UNI / BI, ON / OFF, AUX SOURCE], and the two next visible rows as [SOURCE, TARGET, AMOUNT, UNI / BI] (`q_publish_mod.h`). Slot page: ROUTE, SHAPE, TIME, SCALED BY. Targets list: one group per row.

## C++ owners

`shell-mpc/overlay/mod_ui.h`, `mod_model.h`, `mod_rows_page.h`, `mod_rows_loader.h` (the one loader of its rows), `native_mod_targets_ui.h`, `q_publish_mod.h`; `shell-mpc/native_mod_controls.h`, `native_mod_targets.h`.

**External MPC targets:** the existing native target list gains a hierarchical track/type/pad/parameter branch for supported control-rate sources. Its rows are supplied by the optional bridge catalog and explicitly identified local SynthyBoy endpoints; the same popup/panel and navigation handles are used, with no skin asset or new host parameter. External destinations use a reserved NONE engine destination plus `StateContent.externalTargets`; native row text, detail title and the source target list identify the external destination and whether it is armed, busy or cycle-blocked. The BY DEST filter includes EXTERNAL MPC. The external detail binds the supported auxiliary sources, their power, main power, rise/fall and note-relative delay; stereo remains disabled. See the [external modulation contract](../../usermanual/en/modulation.md#external-mpc-destinations).
