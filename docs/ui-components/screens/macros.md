# Macros screen

**Tab:** Macros (`macros`, function key Play, second sub-tab): one tab body. **Picture:** `../../screens/macros.jpg`.

## What it shows

- The eight macro cards in one bottom row (`macroCard`, 152 x 238: dial, value, target chips) with the card name and its underline (`macroNameLine`) under each.
- The targets page of a macro: the shared targets page of every source page (Env, LFO, Filter): the modulation editor `nativeModulationEditor` (owner `Macros`), the shared Labels `Native Targets Title / Count / Empty` and the keyline `Native Targets Keyline` (gated on `kTextGate` 0). ADD TARGET opens the shared two-level list (destination groups, then their parameters) inside the host popup `nativeListOverlay`: a parameter row adds the target at once and the list stays open with the row marked, a tap beside it closes ([AGENTS.md](../../../.agents/skills/synthyboy-skin-lists-ui/SKILL.md#lists-owner-2026-11-28-popup-decision-2026-11-29)). The native keyboard (`native keyboard overlay`) renames a macro. The sub pages are gated by the macro sub-page handle.

## Header

The title `MACROS` is the Header component (`Macro Header`, form `macroHeader`; [../header.md](../header.md)).

## Definitions

`skin/defs_macro.json` (4: `macroHeader` (the title, Header form), `macroCard`, `macroSubLevel`, `macroNameLine`); the list modal, the modulation editor and the keyline in `defs_common.json` and `defs_mod.json`.

## Data

Blocks of `shell-mpc/native_ui_params.h`: `kMacroText` (the eight card names; `nativetext::MacroLine`, three unused lines keep the later indices), `kMacroSubpage` (exactly 0 on the cards page, 1 while the targets, add-target list or keyboard is open), `kMacroTarget` (eight targets), `kModTargets` (the targets page through `NativeModTargets`), `kModBoardControl` + `kListState` (the list through `NativeListCells`), the shared `nativetext::TargetsTitle / TargetsCount / TargetsEmpty`, `kTextEdit` (keyboard context, key, text; `native_text_entry.h`), `kTextGate`. The macro parameters are `macro.1` .. `macro.8`.

## Tab exit and page loading

On leaving the tab (`MacroUi::leftTab`), `publishNativeMacroTargets(false)` disarms the card TARGETS buttons, the targets page (`NativeModTargets::hide`) and the list (`NativeListCells::hide`) are hidden, and `setUiFullOpen(false)` ensures Frame 24 is never asserted on exit. Macro card values, names (`kMacroText`), and subpage state (`kMacroSubpage = 0`) stay valid in host parameter memory.

## Q groups

MACROS 1-4 and MACROS 5-8 (the shown bank is the active one); the targets list: one group per row.

## C++ owners

`shell-mpc/overlay/macro_ui.h`, `macro_names.h`, `mod_rows_page.h` (`ModRowsPage`), `native_mod_targets_ui.h` (`NativeModTargets`), `native_list_cells.h` (`NativeListCells`); `shell-mpc/ui/macro_card_contract.h`, `shell-mpc/native_text.h`, `native_text_entry.h`, `native_mod_targets.h`. Retired unreferenced C++ symbols (`eec28436`): command rows, picker/target geometry helpers, `writeCell`, and unused `macro_card_contract` constants.
