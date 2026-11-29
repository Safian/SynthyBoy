# Env screen (`envScreen`, `envScreenTop`)

**Tabs:** Env 1 .. Env 6 (`env1` .. `env6`; the view index is the envelope number). Each tab holds `Screen` (`envScreen`), `Screen Top` (`envScreenTop`), the markers, the instance picture, the title header instance `Env <n> Header` (Header component, [../header.md](../header.md): title and the TARGETS button), and the sentinel (the three group captions ADSR / SHAPE / TIME are `Env Native Caption 1..3` inside `envNativeFullFields`, once). **Picture:** `../../screens/env.jpg`.

## What it shows

`envScreen`: the modulation editor and targets title (shared, `defs_common.json`) and `envNativeFullFields` (0 0 1280 628): the dials Attack, Decay, Sustain, Release, Delay, Hold, the three curve cells (attack, decay, release), the BEATS and RETRIG switches (the targets button is the Env header now). `envScreenTop`: the target tags (three tag dots and labels plus the "more" label, `Env Native Tag`). Target and source pickers (`ADD` in `nativeModulationEditor`) open in the shared `MenuOverlay` popup (`nativeListOverlay`; [AGENTS.md](../../../.agents/skills/synthyboy-skin-lists-ui/SKILL.md#lists-owner-2026-11-28-popup-decision-2026-11-29)). The envelope graph with the live position is drawn by the plugin (`env-graph`, [../env-graph.md](../env-graph.md)).

## Definitions

`skin/defs_env.json` (9: `envNativeDial`, `envNativeCurve`, `envNativeActiveText_BEATS_108x56`, `envNativeActiveText_RETRIG_108x56` (ActiveText component faces), `envNativeFullFields`, `envScreen`, `envScreenTop`, `envHeader`; the TARGETS button is `hdrTargetsButton` in `defs_common.json`). Replaced controls: `envNativeTargets`, the captions, and retired instance choosers (`envNativeSelectorDropdown`, `envNativeInstanceChoiceMenu`).

## Data

Blocks of `shell-mpc/native_ui_params.h`: `kEnvView` (the shown envelope), `kEnvFields` (`shell-mpc/native_env_controls.h`: the value of every cell), `kModTargets` (the targets pages), `kNativeText`/`kDrawText` (tags and captions). The shown envelope is bound by the view index of the tab; the screen's handles are the same for all six tabs. The Play page keeps its own envelope selection (see [play.md](play.md)).

## Tab exit and page loading

On leaving the tab (`EnvUi::leftTab`) the targets and modulations pages and the list are hidden, and `suspendNativeEnvEditor()` suspends the cell bank (`shell-mpc/native_env_bank.h`, `nativeui::env::Bank`): `kEnvView`, the cell values and the tag texts stay readable, no host write is applied until the next publish renews the input revisions (page-load pattern rule 6). `kEnvView` is in `enteringLayout`, so the first entry arms the 150 ms paint window. On the display thread, `nativeEnvPoll` reports values before `kEnvView` and invokes `requestNativeControlNames()`. Trailing-edge debounce (`ac8b3c34`) defers host-wide metadata refresh during rapid Env taps.

## Q groups

ADSR, SHAPE, TIME (three groups; Q 13 .. 16 stay empty): `EnvUi::publishQGroup`.

## C++ owners

`shell-mpc/overlay/env_ui.h` (`EnvUi`: Q banks, geometry, native bridge, detail pages; it also serves the compact envelope view of the Play page, see [play.md](play.md)), `shell-mpc/overlay/mod_rows_page.h` and `shell-mpc/overlay/native_mod_targets_ui.h` (targets), `shell-mpc/native_mod_targets.h` (the targets handles), `shell-mpc/native_env_controls.h` (the cell handles; `TagCount`, Parameter 2933, is the read-only count of the shown target tags, 0..3 as k/3, which gates the tag dots with `RangedEnabling/k/3/4/Parameter 2933`), `shell-mpc/native_env_bank.h` (the suspendable cell bank).
