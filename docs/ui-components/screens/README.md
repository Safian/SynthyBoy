# Screen components of the SynthyBoy skin

One page per screen component. A screen component is what a tab (or a family of tabs) shows: it is built from the shared native components ([../README.md](../README.md)), defined once in `skin/defs_<family>.json` and instantiated by the tabs of `skin/TUI.json`. The skin has 37 tabs and 14 screen components: four repeat over several tabs, ten are one tab body each.

The repeating screens are ONE component each. The tab holds an instance (`Screen`, `Screen Top`, ...) plus the per-tab items (the marker squares, the instance picture, the captions, the background sentinel). The plugin binds the shown oscillator, envelope or LFO to the screen by the view index of the tab (`page::Input::instance`, `shell-mpc/overlay/overlay_layout.json`), so the screen's Parameter handles are the same for every tab of the family. `scripts/validate_synthyboy_skin.py` (`SCREEN_FAMILIES`) checks that each tab of a family holds its screen instances in order.

Lists: every choice and browser list opens inside the host's popup overlay (`nativeListOverlay` in `defs_common.json`: full-screen `MenuOverlay` + `Focus Lost`, 110 px host title bar above our 426 px drawer, ten `nativeListRow_426x62` rows (62 px, `y = 112 + 62*k`, `k 0..9`; a flat list shows ten items from row 0, a deeper level keeps row 0 for its back arrow and group name and shows nine) and one pager row (`PREVIOUS` / `NEXT`, `y 732`), deeper-level flag via `kListState` `Parameter 3985..3994`, current-row flags via `kListCurrent` `Parameter 4045..4051`; rows 8 and 9 sit in the appended `Parameter 4052..4059`, row 10 in `4060..4063` (the host title bar shows the open list's name: the plugin reports it as the name of `Parameter 3871`); see [AGENTS.md](../../../.agents/skills/synthyboy-skin-lists-ui/SKILL.md#lists-owner-2026-11-28-popup-decision-2026-11-29)). Tapping a final row applies the choice immediately while the popup stays open for auditioning; tapping beside the drawer closes it. Dropdown choice lists write `ListOpen` (`shell-mpc/native_choice_list.h`) alongside `Show Overlay`; Play drives the same `nativeListOverlay` cells via `kPlayList` ([play.md](play.md)), and screen browsers/target/source pickers run via `NativeListCells` / `OscUi` / `ModUi` kept active by `Controller::pumpPopupList` while `MenuOverlay` hides the display plane.

| Screen component | Tabs (view names) | Definitions file | Picture | Q groups (reading order) | Page |
|---|---|---|---|---|---|
| `oscScreen` + `oscScreenTop`, two forms | Osc A, Osc B, Osc C, Osc D (`osca`, `oscb`, `oscc`, `oscd`), Noise (`oscnoise`) | `defs_osc.json` | `osc_a.jpg`, `osc_b.jpg`, `osc_c.jpg`, `osc_d.jpg`, `noise.jpg` | Basic, then the blocks of the bottom band | [osc.md](osc.md) |
| `envScreen` + `envScreenTop` | Env 1 .. Env 6 (`env1` .. `env6`) | `defs_env.json` | `env.jpg` | ADSR, SHAPE, TIME | [env.md](env.md) |
| `lfoScreen` + `lfoScreenTop`, `Top2`, `Top3` | LFO 1 .. LFO 10 (`lfo1` .. `lfo10`), RND 1 .. RND 4 (`rnd1` .. `rnd4`) | `defs_lfo.json` | `lfo.jpg`, `rnd.jpg` | RATE, TIMING, MOTION, KEY FOLLOW, SHAPE; RANDOM, TRIGGER | [lfo.md](lfo.md) |
| `filterScreen` + `filterScreenTop` | Filter 1, Filter 2 (`filter1`, `filter2`) | `defs_filter.json` | `filter.jpg` | MAIN, TRACK, OUT, FORMANT | [filter.md](filter.md) |
| Note and Velo curve screens (tab bodies) | Note, Velo (`filternote`, `filtervelo`) | `defs_filter.json`, `defs_mod.json` | none | EDIT, LEGATO AND GRID | [filter.md](filter.md) |
| Play (tab body) | Play (`play1`) | `defs_play.json` | `play.jpg` | oscillator Basic, envelope ADSR, LFO RATE, a fourth group | [play.md](play.md) |
| Macros (tab body) | Macros (`macros`) | `defs_macro.json` | `macros.jpg` | MACROS 1-4, MACROS 5-8 | [macros.md](macros.md) |
| Mixer (tab body) | Mix (`mixer`) | `defs_mixer.json` | `mixer.jpg` | the ten LEVEL faders, banks of four | [mixer.md](mixer.md) |
| FX (tab body) | FX (`fx`) | `defs_fx.json` | `fx.jpg` | the rows of four values of the open effect | [fx.md](fx.md) |
| Mod (tab body) | Mod (`mod`) | `defs_mod.json` | `mod.jpg` | matrix groups, slot page, targets rows | [mod.md](mod.md) |
| Master (tab body) | Master (`master`) | `defs_master.json` | `master.jpg` | OUTPUT, PITCH, VOICES, GLIDE | [master.md](master.md) |
| Tuning (tab body) | Tuning (`tuning`) | `defs_tuning.json` | none | SCALE, TUNING, MPE, MPE Y | [master.md](master.md) |
| Voice (tab body) | Voice (`voice`) | `defs_voice.json` | `voice.jpg` | STEP, RANDOM, SCALING, TARGETS | [voice.md](voice.md) |

Pictures are `docs/screens/<name>.jpg` (relative to this folder: `../../screens/<name>.jpg`). Definitions used by several families (the modulation editor, the targets title and keyline, the compact Play dial family, the picker list rows) are in `defs_common.json`.

## What every page of this folder states

- **Handles by role**: the screen binds handles of the native-UI block of the plugin parameters, named by block (`kOscBase`, `kEnvFields`, ...) in `shell-mpc/native_ui_params.h`. The Parameter numbers in the skin are `2719 + block offset`; they move when a block grows, so the blocks are the stable names.
- **Q-Link mapping**: every tab maps Q-Link n to the proxy Q n (`skin/Q-Links.json`, 16 links, `Bank Direction "Row"`); the groups a page publishes into the 16 slots, and the rule, are in [../../MPC.md](../../MPC.md), "Q proxies and the display pages" (`shell-mpc/q_router.h`, `shell-mpc/overlay/q_publish.h`).
- **Gating and skin rules**: a control that applies only in some state is gated in the skin by `IndexedEnabling/<k>/<n>/Parameter <handle>` (use `IndexedEnabling/1/2/`, not `NonZero/`, for exact 0/1 handles); a control of a switched-off source has an `Off` (`NativeInactive`) twin or a translucent veil (`oscNativeOffVeil`). See [AGENTS.md](../../../.agents/skills/synthyboy-skin-lists-ui/SKILL.md#skin-rules-measured-on-the-device-2026-11-28) for the Key 61 handle-remapping, paint-order touch, and `skin-format.py` rules.
- **The page model**: the C++ files `shell-mpc/overlay/*_ui.h` and `*_model.h` hold the parameter rows, the Q tables, the geometry and the native bridge; the controls themselves are native components.
- **Page-loading and tab exit**: whether leaving the tab retains a read-only display cache (`suspend()`, e.g. Osc, Mod, Voice, Master) or tears down native handles on exit.
