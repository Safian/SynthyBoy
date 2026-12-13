# LFO screen (`lfoScreen`, `lfoScreenTop`, `lfoScreenTop2`, `lfoScreenTop3`)

**Tabs:** LFO 1 .. LFO 10 (`lfo1` .. `lfo10`) and RND 1 .. RND 4 (`rnd1` .. `rnd4`); the view index is 1 .. 14 (RND m is 10 + m). They are the sub-tabs of two function keys (LFO: LFO 1 .. 8; `LFO 9`: LFO 9, LFO 10, RND 1 .. 4). Each tab holds its control layers, the markers, the instance picture, the header (title, WAVEFORM or STYLE dropdown, TARGETS button) and the sentinel. **Pictures:** `../../screens/lfo.jpg`, `rnd.jpg`.

## What it shows

- `lfoScreen`: the modulation editor and targets title and keyline (shared).
- `lfoScreenTop`: stands in the tab list before the page markers in paint order (its `lfoNativeFullEditor` has an opaque background; after the markers it hides them and the plugin reports no view, see `docs/dsp-knowledge/skin-host-behaviour.md`). The entire opaque layer is gated off while the shared TARGETS / MODULATIONS editor is active, not just its child controls. `lfoNativeFullEditor` (0 0 1280 628; the top row WAVEFORM / STYLE / TARGETS is the tab's Header instance): the field groups of the LFO (rate, timing HZ / BPM / KEY, phase, delay, mode, motion, key follow, shape), the shape editor controls (BACK, the seven tools, SHAPES, MORE, UNDO, REDO, DELETE, MOD, SNAP, LOOP, SMOOTH, CYCLE LINK, LOOP LINK, POINT, X, Y, CURVE, SCALE, GRID X, GRID Y, PHASE, BEND ALL, MODE) and the detail rows of a point modulation.
- `lfoScreenTop2`: the text lines of the editor (selected, hint, grid, trigger, info, status, marker hint, point modulation summary).
- `lfoScreenTop3`: `lfoNativePicks` (ADD SOURCE and ADD TARGET, using the configured list container) and the native keyboard (`native keyboard overlay`) for the shape name.

The LFO shape and the live cursor are drawn by the plugin; the top row is the Header (no selector cell in the editor).

## LFO and RND

RND uses `rndNativeControls` for RATE, HZ / BPM / KEY, STEREO, MODE and KEY FOLLOW. Its entire opaque layer uses the same modulation-view exclusion gate as LFO. Its `rndScreenTop3` holds the same ADD SOURCE and ADD TARGET openers used by LFO. Shape editing, its labels and its keyboard are instantiated on LFO tabs only. Both families share the modulation editor and the per-source Q-Link binding.

ADD TARGET opens the shared drawer at the destination groups. A group opens its destinations without creating a route. A leaf adds a route from the current LFO or RND. The picker's binding revision identifies the editor that opened the list, including while the host popup covers the page.

## Definitions

`skin/defs_lfo.json` contains both tab families.

## Data

Blocks: `kLfoBase` (per-LFO values), `kLfoEditor` (`lfoeditor::kView`, `kValues`, `kAvailability`, `kScale`; `shell-mpc/native_lfo_editor.h`), `kLfoDetail` (`native_lfo_detail.h`), `kLfoPick` (`native_lfo_pick.h`), `kLfoTargetsAction`, `kModTargets`, the text lines `kNativeText` / `kDrawText`, the keyboard handles `kTextEdit` (`native_text_entry.h`), the field cells `native_lfo_controls.h`. The screen's handles are the same for all 14 tabs.

## Tab exit and page loading

On leaving the tab (`LfoUi::leftTab`, `shell-mpc/overlay/lfo_ui.h:1076-1088`), `hideNativeTargets` hides targets, and `publishNativeEditor/Detail` and `setNativeLfoState({})` reset the layout to 0 (no read-only cache on tab exit yet). On the display thread, `switchingLfoLayout` (`synthyboy_mpc.cpp:2171-2174`) protects visible-to-visible switches between LFO and RND with `kNativePaintWindowMs = 150 ms`.

## Q groups

LFO: RATE, TIMING, MOTION, KEY FOLLOW (key follow sync only), SHAPE (SMOOTH, HOST). The SMOOTH switch uses the standard medium caption beside the TIME dial. RND: RANDOM (style grid, RATE, HZ / BPM / KEY, STEREO) and TRIGGER (MODE), KEY FOLLOW. Shape editor: EDIT, GRID, TRIGGER (MODE, PHASE, BEND ALL). The targets and modulations pages: one group per row.

## C++ owners

`shell-mpc/overlay/lfo_ui.h`, `lfo_layout.h`, `lfo_shape_files.h`, `native_marker_covers.h`; `native_lfo_controls.h`, `native_lfo_editor.h`, `native_lfo_detail.h`, `native_lfo_pick.h`. Retired unreferenced members (`9fc32b0b`): `kSyncTrip/kSyncDot/kHostPick`, `playCells`, `playDots`, `selector_`, `scan_`, `isSourceAssigned`, `compactBlock`, `gridOf`, `nativeDetailFields_`, `kStyleLast`.
