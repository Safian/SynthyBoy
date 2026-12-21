# AGENTS.md: the display layer of the MPC plugin (`shell-mpc/ui/`)

Native components and catalogue: `docs/ui-components/README.md` and `components/AGENTS.md`. Licence of every file here: AGPL-3.0-or-later (keep the header `// Copyright (C) 2026 Safian Szabolcs` and `// SPDX-License-Identifier: AGPL-3.0-or-later` on a new file).

## What lives here
Header-only C++17, namespace `synthyboy_mpc::ui`. It holds only what the host cannot draw (graphs, meters, curve and spectrum displays, animation, indicators) and the parameter / Q-Link model of the native cells. Every control is a native component (`components/native/<name>`).
- Contract and drawing: `core.h` (`Component`, `Pen`, `Cell`, `TapGesture`), `model.h` (`ControlModel`, `NumberFieldModel`, `ModInput`: the pure parameter / Q-Link model, no drawing), `theme.h` + `theme_loader.h` + `theme_json.h` (`Look`, three tables loaded once at plugin start from `Content/colors.json` + `Content/sizes.json`), `qgroup.h` (`QGroup`: the four values of one Q-Link set).
- Displays: `display.h` (oscillator), `lfo_display.h` (LFO), `env_graph.h` (`EnvGraph`, with `time_ruler.h`), `filter_display.h` (`FilterDisplay`), `fx_display.h` + `fx_layout.h` (effect pictures and the tables of the effect pages), `voice_grid.h`, `clip_hold.h`.
- Editors: `scalar_curve_editor.h` (NOTE / VELO curve), `pz_curve_editor.h` (PZ content curve), `shape_editor.h` + `lfo_model.h` (drawn LFO shape). The on-screen keyboard is the native component `components/native/keyboard` (no C++ keyboard).
- Data and layout contracts of the native cells: `binding.h`, `native_apertures.h`, `play_rows.h`, `macro_card_contract.h`, `master_native_layout.h`, `voice_native_layout.h`, `choice_names.h`, `content_name.h`, `lfo_names.h`.
- `ui.h` / `ui_generic.h`: umbrella includes.

## Rules that must hold
1. THE CONTRACT. A component takes a plain `state` struct, a `Rect` (`place`), the flags `setQ` / `setEnabled` and an opaque `setId`. It draws only inside its rectangle (`draw (gpu::SceneBuilder&)`), takes `touchDown / touchMove / touchUp / tick / turn / wheel`, and returns a `Change { kind, id, value, index }` (kind `None` = nothing).
2. Treat `state` as read-only. The page writes parameters and supplies fresh state each update. Store only transient gesture data locally.
3. TOUCH TARGETS are at least 56 px in the smaller direction. The Play LFO timing group uses wide compact rows to fit its three choices vertically. The Play SMOOTH switch is the short heading above its dial. Both are pinned by `scripts/tests/test_native_play_smooth.py`.
4. YELLOW (`theme::L().q`) is only for Q frames and chips. The accent colour is `flow[0]`.
5a. DEVICE RULE FOR Q GROUPS. The MPC XL keeps fixed hardware slots on pages of at most four groups, with no overlay bank frame. On four-knob devices a touch selects the bank. The active framed bank draws one outline and one unnumbered Q on its upper-left edge.
5b. Q-LINK VISUAL RULE. Keep numbered badges and dedicated number lanes out of components and previews. Preserve the hardware mappings and keep historical screenshots as evidence.
6. Q GROUPS. Use one bank frame for up to four adjacent members in reading order. A member never draws its own bank frame. `QGroup::check` must report zero offenders.
7. ONE CONTROL PER VALUE. Never show the same parameter twice on a page.
8. NO THIRD-PARTY PRODUCT NAMES in shown text. Names of choices that carry such a name go through `choice_names.h` (`shownChoice`, `shownLabel`).
9. CACHE CELLS. Each leaf draws in one `Cell` whose rectangle contains all its drawing. Start and end a cell in the default style and paint.
10. NO ALLOCATION, NO LOCKS, NO I/O in `draw`. The same state gives the same ops. `draw` is `const`.
11. TEXT MUST FIT ITS BOX: use `Pen::textCentered / textLeft / textRight` (they fit with an ellipsis).
12. THE THEME ONLY: every colour, size, line width and radius is a field of `theme::Look` (all three looks); no literal in a component. No glow on a line, value or text.
17. In curve windows, place existing native power and editor actions in the upper-left and upper-right corners respectively. Keep targets at least 56 px wide and tall and clear of handles and captions. Never invent activation parameters.
18. When off, dim affected controls and curves. Block touch, drag, wheel and Q-Link edits, including queued or stale gestures. Preserve values and restore editing on activation. Keep power, navigation, viewing and independent modules available.
19. Fix bindings in the native contract. Reserve overlays for graphs, spectra, live and modulation indicators, and non-rendering state and Q adapters.

## Where things are
- Library: `shell-mpc/ui/*.h`. Pages: `shell-mpc/overlay/*_ui.h` (one per tab; parameter binding rows, Q groups, the native bridge, the graph), `page_view.h` (hosts a page), `ui_bind.h` (binding helpers), `ui_stack.h`, `q_publish.h` (Q slots), `pages.h` (factory), `overlay_layout.json` (views).
- Tests: `shell-mpc/ui/tests/` (`ui_time_ruler_host`), `shell-mpc/overlay/tests/`.

## How changes are verified in this project
- The [alpha policy](../../AGENTS.md#build-and-check) applies during editing and integration.
- The matching documentation for this layer lives in [UI components](../../docs/ui-components/README.md).
