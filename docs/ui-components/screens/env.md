# Env screen (`envScreen`, `envScreenTop`)

Env 1–6 (`env1`–`env6`) select the envelope by view index. Each tab places the two shared screen layers, markers, instance picture, sentinel and `Env <n> Header`. Its FIT action (`hdrFitButton`, `kEnvFields + env::Fit`) restores full graph zoom. TARGETS opens the shared editor. [Screen](../../screens/env.jpg).

## What it shows

- `envScreen` contains the shared modulation editor and `envNativeFullFields` (1280 × 628). ADSR holds Attack, Decay, Sustain and Release. SHAPE holds three curve cells. LEVEL holds Start and End. TIME holds Delay, Hold and the stacked BEATS and RETRIG switches.
- `panel.group_pages` generates the captions and keylines (`Env Native Caption 1..4` and `Env Native Rule 1..4`). Groups are 32 px apart (`kBlockGap`).
- `envScreenTop` shows up to three target dots with labels and a remaining count. ADD opens the shared picker. The plugin draws the [envelope and live position](../env-graph.md).

## Definitions

`skin/defs_env.json` defines `envNativeDial`, `envNativeCurve`, the BEATS and RETRIG ActiveText cells, `envNativeFullFields`, `envScreen`, `envScreenTop` and `envHeader`. `hdrTargetsButton` lives in `defs_common.json`.

## Data

Blocks of `shell-mpc/native_ui_params.h`: `kEnvView` (the shown envelope), `kEnvFields` (`shell-mpc/native_env_controls.h`: the value of every cell), `kModTargets` (the targets pages), `kNativeText`/`kDrawText` (tags and captions). The shown envelope is bound by the view index of the tab; the screen's handles are the same for all six tabs. The Play page keeps its own envelope selection (see [play.md](play.md)).

## Tab exit and page loading

On leaving the tab (`EnvUi::leftTab`) the targets and modulations pages and the list are hidden, and `suspendNativeEnvEditor()` suspends the cell bank (`shell-mpc/native_env_bank.h`, `nativeui::env::Bank`): `kEnvView`, the cell values and the tag texts stay readable, no host write is applied until the next publish renews the input revisions (page-load pattern rule 6). Before the first visit and after every program or chunk restore, `prepareEnvPresentation` (`synthyboy_mpc_native_report.inc`) publishes the bank of the envelope shown last, Env 1 at first, and suspends it (rule 7): the dials, which all wait for `kEnvView`, are on the screen with the page. On the display thread, `nativeEnvPoll` reports values before `kEnvView` and invokes `requestNativeControlNames()`; the name refresh follows in the next display tick, and all requests of one tick are one refresh, also during rapid Env taps.

## Q groups

ADSR, SHAPE, LEVEL, TIME: `EnvUi::publishQGroup`.

The graph's FREE zoom is stored in the displayed time unit and converted when BEATS changes. Preset, envelope and unit changes cancel the graph's captured gesture; the owner rejects graph edits belonging to an earlier state or time domain. See the [graph contract](../env-graph.md).

## C++ owners

`shell-mpc/overlay/env_ui.h` (`EnvUi`: Q banks, geometry, native bridge, detail pages; it also serves the compact envelope view of the Play page, see [play.md](play.md)), `shell-mpc/overlay/mod_rows_page.h`, `shell-mpc/overlay/mod_rows_controller.h` (the one page logic of the targets and modulations pages: context, add list, row cells, touch on a row; shared with the Filter, LFO and Osc pages) and `shell-mpc/overlay/native_mod_targets_ui.h` (targets), `shell-mpc/native_mod_targets.h` (the targets handles), `shell-mpc/native_env_controls.h` (the cell handles; `kEnvFields + env::TagCount` is the read-only count of the shown target tags, 0..3 as k/3, which gates the tag dots with `RangedEnabling/k/3/4/` on that handle), `shell-mpc/native_env_bank.h` (the suspendable cell bank).
