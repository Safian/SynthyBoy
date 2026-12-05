# LFO screen (`lfoScreen`, `lfoScreenTop`, `lfoScreenTop2`, `lfoScreenTop3`)

**Tabs:** LFO 1 .. LFO 10 (`lfo1` .. `lfo10`) and RND 1 .. RND 4 (`rnd1` .. `rnd4`); the view index is 1 .. 14 (RND m is 10 + m). They are the sub-tabs of two function keys (LFO: LFO 1 .. 8; `LFO 9`: LFO 9, LFO 10, RND 1 .. 4). Each tab holds the four screen instances in order, the markers, the instance picture, the header instance `<tab> Header` (hand-kept header: title, WAVEFORM / STYLE dropdown, TARGETS button) and the sentinel. **Pictures:** `../../screens/lfo.jpg`, `rnd.jpg`.

## What it shows

- `lfoScreen`: the modulation editor and targets title and keyline (shared).
- `lfoScreenTop`: stands in the tab list IN FRONT of the page markers (its `lfoNativeFullEditor` has an opaque background; behind the markers it hides them and the plugin reports no view, see `docs/dsp-knowledge/skin-host-behaviour.md`); `lfoNativeFullEditor` (0 0 1280 628; the top row WAVEFORM / STYLE / TARGETS is the tab's Header instance): the field groups of the LFO (rate, timing HZ / BPM / KEY, phase, delay, mode, motion, key follow, shape; the random LFO fields), the shape editor controls (BACK, the seven tools, SHAPES, MORE, UNDO, REDO, DELETE, MOD, SNAP, LOOP, SMOOTH, CYCLE LINK, LOOP LINK, POINT, X, Y, CURVE, SCALE, GRID X, GRID Y, PHASE, BEND ALL, MODE) and the detail rows of a point modulation.
- `lfoScreenTop2`: the text lines of the editor (selected, hint, grid, trigger, info, status, marker hint, point modulation summary).
- `lfoScreenTop3`: `lfoNativePicks` (ADD SOURCE, ADD TARGET group and the target lists, with choice pickers opening in `nativeListOverlay`; [AGENTS.md](../../../.agents/skills/synthyboy-skin-lists-ui/SKILL.md#lists-owner-2026-11-28-popup-decision-2026-11-29)) and the native keyboard (`native keyboard overlay`) for the shape name.

The LFO shape and the live cursor are drawn by the plugin; the top row is the Header (no selector cell in the editor).

## LFO and RND

One component. The bound LFO (1 .. 10) or random LFO (11 .. 14) decides which fields apply: the random LFO shows the style grid, RATE, HZ / BPM / KEY, STEREO and the trigger; the shape editor applies to the LFOs. Availability of the optional editor fields is a published handle set (`lfoeditor::kAvailability`).

## Definitions

`skin/defs_lfo.json` (97 definitions: `lfoNativeFullEditor`, `lfoScreen`, `lfoScreenTop*`, `lfoNativePicks`, `lfoHeader*`; unreferenced `lfoNativeInstanceDropdown` and `ChoiceMenu` definitions deleted in commit `9fc32b0b`).

## Data

Blocks: `kLfoBase` (per-LFO values), `kLfoEditor` (`lfoeditor::kView`, `kValues`, `kAvailability`, `kScale`; `shell-mpc/native_lfo_editor.h`), `kLfoDetail` (`native_lfo_detail.h`), `kLfoPick` (`native_lfo_pick.h`), `kLfoTargetsAction`, `kModTargets`, the text lines `kNativeText` / `kDrawText`, the keyboard handles `kTextEdit` (`native_text_entry.h`), the field cells `native_lfo_controls.h`. The screen's handles are the same for all 14 tabs.

## Tab exit and page loading

On leaving the tab (`LfoUi::leftTab`, `shell-mpc/overlay/lfo_ui.h:1076-1088`), `hideNativeTargets` hides targets, and `publishNativeEditor/Detail` and `setNativeLfoState({})` reset the layout to 0 (no read-only cache on tab exit yet). On the display thread, `switchingLfoLayout` (`synthyboy_mpc.cpp:2171-2174`) protects visible-to-visible switches between LFO and RND with `kNativePaintWindowMs = 150 ms`.

## Q groups

LFO: RATE, TIMING, MOTION, KEY FOLLOW (key follow sync only), SHAPE (SMOOTH, HOST). RND: RANDOM (style grid, RATE, HZ / BPM / KEY, STEREO) and TRIGGER (MODE), KEY FOLLOW. Shape editor: EDIT, GRID, TRIGGER (MODE, PHASE, BEND ALL). The targets and modulations pages: one group per row.

## C++ owners

`shell-mpc/overlay/lfo_ui.h`, `lfo_layout.h`, `lfo_shape_files.h`, `native_marker_covers.h`; `native_lfo_controls.h`, `native_lfo_editor.h`, `native_lfo_detail.h`, `native_lfo_pick.h`. Retired unreferenced members (`9fc32b0b`): `kSyncTrip/kSyncDot/kHostPick`, `playCells`, `playDots`, `selector_`, `scan_`, `isSourceAssigned`, `compactBlock`, `gridOf`, `nativeDetailFields_`, `kStyleLast`.
