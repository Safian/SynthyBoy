# LFO screen (`lfoScreen`, `lfoScreenTop`, `lfoScreenTop3`)

**Tabs:** LFO 1 .. LFO 10 (`lfo1` .. `lfo10`) and RND 1 .. RND 4 (`rnd1` .. `rnd4`); the view index is 1 .. 14 (RND m is 10 + m). They are the sub-tabs of two function keys (LFO: LFO 1 .. 8; `LFO 9`: LFO 9, LFO 10, RND 1 .. 4). Each tab holds its control layers, the markers, the instance picture, the header (title, WAVEFORM or STYLE dropdown, TARGETS button) and the sentinel. **Pictures:** `../../screens/lfo.jpg`, `rnd.jpg`.

## What it shows

- `lfoScreen`: the modulation editor and targets title and keyline (shared).
- `lfoScreenTop` holds `lfoNativeFullEditor` (1280 × 628) on a clear ground: the native window picture below it stands before the first curve arrives. That picture is gated to the PLAY layouts, since the shape editor has a larger canvas. Place the layer before the [page markers](../../dsp-knowledge/skin-host-behaviour.md) so the host can identify the view. Hide the entire layer for TARGETS and MODULATIONS. The tab header owns WAVEFORM or STYLE and TARGETS.
- `lfoScreenTop3`: the native keyboard (`native keyboard overlay`) for the shape name.

The LFO shape and the live cursor are drawn by the plugin. An LFO page (not RND) is one page: the curve (956x384, `curve_host_lfo.png`, `panel.window_pictures`) is always the editor canvas (Point tool); a PLAY | EDIT toggle in the top row (`lfo::kView`, PLAY 0 or EDIT 1) swaps the controls around it. MODE and PHASE share the same handles in both views. The host draws the number boxes and row faces as cell backgrounds. PLAY: right column TIMING radio (the switches SYNC and KEY; `LFO Timing`, the sync values 0 Hz, 1 SYNC, 2 KEY), MODE, HOST, KEY TRANSPOSE and TUNE, MOTION (DIRECTION and MONO). The bottom row contains RATE (one dial: hertz, or with SYNC the note of `core/include/synthyboy/notes.h`), PHASE, DELAY, RISE, SWING, STEREO and SMOOTH. EDIT: the canvas grows to 956x452 and writes the point count and the status text in its lower corners. Toolbar above it (PLAY, the seven tools, SHAPES, MORE, UNDO, REDO and the red trash that deletes the selected points). To its right MODE (`lfoEditTriggerButtons`, PHASE, BEND) or, while points are selected, MODULATE (`lfoEditTargetButtons`, SOURCE, AMOUNT, REMOVE: the `lfodetail` PointMod cells, published by `LfoUi::inlineMod`); in the outer column GRID (X, Y, SNAP) and CURVE (SMOOTH, LOOP HERE); under both KEEP LEVELS EQUAL (ENDS, LOOP). SELECTED POINT under the canvas holds POINT, TIME, LEVEL and CURVE or SCALE (name-value fields). The group captions are `lfoEditBlock_*` cells.

SHAPES and MORE show their levels in the shared host list (`nativeui::choicelist::ChoiceList`, `LfoUi::publishEditorList`); the editor stays the page beneath it, and the list closes through `LfoUi::closeOwnedList`. A save under an existing name is confirmed by a second OK on the keyboard.

The three groups of the PLAY state (TIMING, MODE, MOTION) carry a group header: the caption in the group caption style and a keyline under it that ends at the right edge of the group (`LFO 1 Native Group *`, `LFO 1 Native Timing Rule` / `Mode Rule` / `Motion Rule` in `lfoNativeFullEditor`; test `scripts/tests/test_group_page.py`).

## LFO and RND

RND (`rndNativeControls`) has the window (8 60 956 560) and two side columns: RATE, or TRANSPOSE and TUNE with KEY, SMOOTH and FADE IN above it; the switches SYNC and KEY of the LFO page, and the radios MODE and VOICES (`lfo::kRandomVoices`, `rlfoN.voices`: PER VOICE, STEREO, MONO). The style stands in the header. A timing edit is queued against the announced publication of the page. Its entire layer uses the same modulation-view exclusion gate as LFO. LFO and RND use the shared first empty row for ADD SOURCE and ADD TARGET. That row owns the popup’s `Show Overlay` action. The picker slots are internal. Shape editing, its labels and its keyboard are instantiated on LFO tabs only. Both families share the modulation editor and the per-source Q-Link binding. In the standard LFO, HOST is shown only in Free-run outside KEY sync and MONO only in the envelope and loop trigger modes (the engine ignores them otherwise, so they are not drawn and the Motion Q group has no MONO slot); FADE IN and DELAY stay editable in every mode and with SMOOTH on. A hidden field retains its parameter value. Point-modulation SOURCE includes NONE (index zero); ADD SOURCE retains its existing 69 choices without a NONE action. The shape COPY menu covers oscillators A–D.

The header button uses only `kLfoTargetsAction`. Its request expires when the announced LFO or RND page changes. ADD TARGET opens the shared drawer at the destination groups. A group opens its destinations without creating a route. A leaf adds a route from the current LFO or RND. The picker's binding revision identifies the editor that opened the list, including while the host popup covers the page.

TIMING, MODE, MOTION and FADE IN each have one instance across Hz, SYNC and KEY (layout steps 1–3). In Point Mod the state order groups unavailable AMOUNT steps 0–2 (no points, no modulation, mixed sources) and editable steps 3–4 (assigned, mixed amounts). REMOVE is available from step 2. REMOVE is the trash beside AMOUNT. OFFSET (−150 .. 150 %, `ContentModRef::offset`) follows the gates of AMOUNT; both show `-` while the selected points differ. KEEP LEVELS EQUAL stands in the row of SELECTED POINT. Disabled REMOVE and AMOUNT share the same non-interactive image and label styling.

## Definitions

`skin/defs_lfo.json` contains both tab families.

## Data

Blocks: `kLfoBase` (per-LFO values), `kLfoEditor` (`lfoeditor::kView`, `kValues`, `kAvailability`, `kScale`; `shell-mpc/native_lfo_editor.h`), `kLfoDetail` (`native_lfo_detail.h`), `kLfoPick` (`native_lfo_pick.h`), `kLfoTargetsAction`, `kModTargets`, the text lines `kNativeText` / `kDrawText`, the keyboard handles `kTextEdit` (`native_text_entry.h`), the field cells `native_lfo_controls.h`. The screen's handles are the same for all 14 tabs.

## Tab exit and page loading

`LfoUi::leftTab` clears clip tickets, cancels eligible previews, flushes pending local shape edits, closes the keyboard and resets the toggle to PLAY. Then `hideNativeTargets` hides targets, and `publishNativeEditor/Detail` and `setNativeLfoState({})` reset the layout to 0 (no read-only cache on tab exit yet). A layout change, including a visible-to-visible switch between LFO and RND, calls `requestNativeControlNames()`; the name refresh follows in the next display tick.

## Q groups

LFO, PLAY state (at most four groups of four, hidden controls close up): RATE (RATE, PHASE, DELAY, RISE), TIMING (Hz / SYNC / KEY, MODE; with key follow also TRANSPOSE and TUNE), MOTION (DIRECTION, MONO, SWING, STEREO), SHAPE (shape, SMOOTH, its time). EDIT state: EDIT (POINT, TIME, LEVEL, CURVE), GRID (X, Y, SNAP), MODE (MODE, PHASE, BEND) or MODULATE (MODULATE, AMOUNT). SMOOTH is a bottom-row cell like RATE: its dial cell has no caption (`play_nameless` variant of `level.skin_labelled_dial_variants`), the SMOOTH switch stands where the other cells show their caption. SYNC and KEY are two switches over one parameter with the steps Hz, SYNC, KEY (`lfoSyncButtons`, a `switches` row of `button.skin_radio_rows`: every switch has one button per step, gated by `Selected<step>`; the lit one writes 0). MODE is a radio column (`lfoModeButtons`), DIRECTION is a radio column (`lfoDirectionButtons`); SWING and STEREO use the `font_value` variant (caption and value in the value font). RND: RATE (RATE, or TRANSPOSE and TUNE; SMOOTH; FADE IN), TIMING (TIMING, MODE), VOICES (one radio), STYLE. The targets and modulations pages: one group per row.

## C++ owners

`shell-mpc/overlay/lfo_ui.h`, `lfo_layout.h`, `lfo_shape_files.h`, `native_marker_covers.h`; `native_lfo_controls.h`, `native_lfo_editor.h`, `native_lfo_detail.h`, `native_lfo_pick.h`.

The existing MORE → COPY menu also offers [native clip import](../../usermanual/en/lfos.md) through the instance’s asynchronous worker; the editor consumes only a matching ticket in the unchanged LFO/preset/shape context.
