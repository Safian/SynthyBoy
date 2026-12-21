# LFO screen (`lfoScreen`, `lfoScreenTop`, `lfoScreenTop2`, `lfoScreenTop3`)

**Tabs:** LFO 1 .. LFO 10 (`lfo1` .. `lfo10`) and RND 1 .. RND 4 (`rnd1` .. `rnd4`); the view index is 1 .. 14 (RND m is 10 + m). They are the sub-tabs of two function keys (LFO: LFO 1 .. 8; `LFO 9`: LFO 9, LFO 10, RND 1 .. 4). Each tab holds its control layers, the markers, the instance picture, the header (title, WAVEFORM or STYLE dropdown, TARGETS button) and the sentinel. **Pictures:** `../../screens/lfo.jpg`, `rnd.jpg`.

## What it shows

- `lfoScreen`: the modulation editor and targets title and keyline (shared).
- `lfoScreenTop` holds the opaque `lfoNativeFullEditor` (1280 × 628). Place it before the [page markers](../../dsp-knowledge/skin-host-behaviour.md) so the host can identify the view. Hide the entire layer for TARGETS and MODULATIONS. The tab header owns WAVEFORM or STYLE and TARGETS.
- `lfoScreenTop2`: the text lines of the editor (selected, hint, grid, trigger, info, status, marker hint, point modulation summary).
- `lfoScreenTop3`: the native keyboard (`native keyboard overlay`) for the shape name.

The LFO shape and the live cursor are drawn by the plugin. An LFO page (not RND) is one page: the curve (956x364, `curve_host_lfo.png`, written by `scripts/curve-host-frame.py`) is always the editor canvas (Point tool); a PLAY | EDIT toggle in the top row (`lfo::kView`, PLAY 0 or EDIT 1) swaps the controls around it. MODE and PHASE share the same handles in both views. The host draws the number boxes and row faces as cell backgrounds. PLAY: right column TIMING radio (the Play LED radio with five rows: HZ, BPM, DOTTED, TRIPLET, KEY; `LFO Timing`, the sync values 0 .. 4), MODE, HOST, KEY TRANSPOSE and TUNE, MOTION (DIRECTION and MONO). The bottom row contains RATE or DIVISION, PHASE, DELAY, RISE, SWING, STEREO and SMOOTH. The editor uses the strip below the canvas for feedback. EDIT: top row the editor actions; the right column has two columns: on the left TRIGGER (the MODE radio column, PHASE, BEND ALL) or, while points are selected, MODULATION (MODULATE, SOURCE, AMOUNT, REMOVE: the `lfodetail` PointMod cells, published by `LfoUi::inlineMod`), on the right GRID (GRID X, GRID Y, SNAP) and LOOP, SHAPE SMOOTH and the two links; bottom row POINT, X, Y, CURVE (inline name-value cells). SHAPES, MORE and TARGETS each open a page with BACK.

The three radio groups of the PLAY state (TIMING, MODE, MOTION) carry a group header: the caption in the group caption style and a keyline under it that ends at the right edge of the group's radio (`LFO 1 Native Group *`, `LFO 1 Native Timing Rule` / `Mode Rule` / `Motion Rule` in `lfoNativeFullEditor`; test `scripts/tests/test_group_page.py`).

## LFO and RND

RND uses `rndNativeControls` for RATE, HZ / BPM / KEY, STEREO, MODE and KEY FOLLOW. The vertical LED group `rndTimingButtons` binds all three timing buttons to one `kRndTiming` radio. MODE has a separate caption above its dropdown. BPM lights for straight, dotted and triplet timing. Pressing the selected family preserves the current variant. Entering BPM from HZ or KEY selects straight timing. Returning to the current family before the next tick cancels an unconsumed timing edit for that publication. The five-value engine parameter still supplies the exact division suffix. A timing edit is queued against the announced publication of the RND page (`lfo_choice_list_host`). Its entire opaque layer uses the same modulation-view exclusion gate as LFO. LFO and RND use the shared first empty row for ADD SOURCE and ADD TARGET. That row owns the popup’s `Show Overlay` action. The picker slots are internal. Shape editing, its labels and its keyboard are instantiated on LFO tabs only. Both families share the modulation editor and the per-source Q-Link binding. In the standard LFO, HOST is shown only in Free-run outside KEY sync and MONO only in the envelope and loop trigger modes (the engine ignores them otherwise, so they are not drawn and the Motion Q group has no MONO slot); RISE (FADE IN) stays editable in every mode, because the engine applies it in Free-run too. A hidden field retains its parameter value. Point-modulation SOURCE includes NONE (index zero); ADD SOURCE retains its existing 69 choices without a NONE action. The shape COPY menu covers oscillators A–D.

The header button uses only `kLfoTargetsAction`. Its request expires when the announced LFO or RND page changes. ADD TARGET opens the shared drawer at the destination groups. A group opens its destinations without creating a route. A leaf adds a route from the current LFO or RND. The picker's binding revision identifies the editor that opened the list, including while the host popup covers the page.

TIMING, MODE, MOTION and FADE IN each have one instance across HZ, BPM and KEY (layout steps 1–3). In Point Mod the state order groups unavailable AMOUNT steps 0–2 (no points, no modulation, mixed sources) and editable steps 3–4 (assigned, mixed amounts). REMOVE is available from step 2. Disabled REMOVE and AMOUNT share the same non-interactive image and label styling.

## Definitions

`skin/defs_lfo.json` contains both tab families.

## Data

Blocks: `kLfoBase` (per-LFO values), `kLfoEditor` (`lfoeditor::kView`, `kValues`, `kAvailability`, `kScale`; `shell-mpc/native_lfo_editor.h`), `kLfoDetail` (`native_lfo_detail.h`), `kLfoPick` (`native_lfo_pick.h`), `kLfoTargetsAction`, `kModTargets`, the text lines `kNativeText` / `kDrawText`, the keyboard handles `kTextEdit` (`native_text_entry.h`), the field cells `native_lfo_controls.h`. The screen's handles are the same for all 14 tabs.

## Tab exit and page loading

`LfoUi::leftTab` clears clip tickets, cancels eligible previews, flushes pending local shape edits, closes the keyboard and resets the toggle to PLAY. Then `hideNativeTargets` hides targets, and `publishNativeEditor/Detail` and `setNativeLfoState({})` reset the layout to 0 (no read-only cache on tab exit yet). A layout change, including a visible-to-visible switch between LFO and RND, calls `requestNativeControlNames()`; the name refresh follows in the next display tick.

## Q groups

LFO, PLAY state (at most four groups of four, hidden controls close up): RATE (RATE or DIVISION, PHASE, DELAY, RISE), TIMING (HZ / BPM / DOTTED / TRIPLET / KEY, MODE; with key follow also TRANSPOSE and TUNE), MOTION (DIRECTION, MONO, SWING, STEREO), SHAPE (shape, SMOOTH, its time). EDIT state: EDIT (POINT, X, Y, CURVE), GRID (GRID X, GRID Y, SNAP), TRIGGER (MODE, PHASE, BEND ALL). SMOOTH is a bottom-row cell like RATE: its dial cell has no caption (`play_nameless` variant of `level.skin_labelled_dial_variants`), the SMOOTH switch stands where the other cells show their caption. TIMING and MODE are two radio columns (`lfoTimingButtons`, `lfoModeButtons`), DIRECTION is a radio column (`lfoDirectionButtons`); SWING and STEREO use the `font_value` variant (caption and value in the value font). RND: RANDOM (style grid, RATE, HZ / BPM / KEY, STEREO) and TRIGGER (MODE), KEY FOLLOW. The targets and modulations pages: one group per row.

## C++ owners

`shell-mpc/overlay/lfo_ui.h`, `lfo_layout.h`, `lfo_shape_files.h`, `native_marker_covers.h`; `native_lfo_controls.h`, `native_lfo_editor.h`, `native_lfo_detail.h`, `native_lfo_pick.h`.

The existing MORE → COPY menu also offers [native clip import](../../usermanual/en/lfos.md) through the instance’s asynchronous worker; the editor consumes only a matching ticket in the unchanged LFO/preset/shape context.
