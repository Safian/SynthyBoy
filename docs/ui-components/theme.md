# Theme (theme.h)

## What it is
`Look` groups colours, gradients, line widths, typography, radii and spacing. `Detail` controls rendering complexity.

## Header and types
`shell-mpc/ui/theme.h`, namespace `synthyboy_mpc::ui::theme`. Storage for `kNativeCanvas`, `kPageTitleSize`, `kLook1` (`"neon"`, populated from the active package palette), plus `kDetailFull`, `kDetailReduced`. `shell-mpc/ui/theme_loader.h` + `shell-mpc/ui/theme_json.h` load the values once at plugin start from `Content/colors.json` + `Content/sizes.json`.

## Token source and loading

The tokens live only in `components/colors.json` and `components/sizes.json`. `components/colors.json` owns `surface.canvas` and the `theme.<look>.<field>[.<index>]` RGB values; `components/sizes.json` owns `font.page_title` and the `theme.<look>` metric tables. Both files are shipped in `Content/` of the MPC package and read once when the plugin starts (on the instance-creating thread, before any drawing). A package without them or missing any required token is rejected by `scripts/validate_synthyboy_skin.py`, and missing or incomplete files fail plugin instance creation without fallback defaults. Fixed background PNG assets are not rewritten in the reference skin.

## Neon and Studio skin packages

All five packages use the layout in `skin/`. `components/style.py` resolves the palette overrides in `components/colors.json` before drawing the controls. The rotary face remains stationary under the host pointer.

| Variant | Appearance |
|---|---|
| `neon` | Graphite, cyan and violet rings, bevelled encoders, metallic faders, dark LED meters |
| `neon-light` | Silver aluminium with dark captions and saturated signals |
| `studio` | Warm metal and phosphor meters |
| `ebony` | Studio base with dark wood grain on rotary faces |
| `porcelain` | Neon Light base with ivory ceramic faces and cobalt accents |

The distributable ZIPs (`Neon.zip`, `Neon-Light.zip`, `Studio.zip`,
`Ebony.zip`, `Porcelain.zip`) live in `mpc-package/skins/`.
`active-skin.txt` in that directory selects the default archive for MPC builds;
the selected skin is Studio. Only that archive's native skin files and palette
are staged on the MPC, never the ZIPs or selection file.

Generate all archives into a new output directory:

```sh
python3 scripts/build-studio-skin.py --all --zip build/skin-archives
```

A picture that no component generates is recoloured by the nearest token, which breaks gradients: register it with its component (`components/native/skin-sync.json`).

Omit `--zip` for the `.skin` extension (the archive format is identical).
Replace the distributable ZIPs only after all new archives pass.
For a single archive use `--variant neon` or
`--variant neon-light`, `--variant studio`, `--variant ebony` or
`--variant porcelain` and an output filename.

The script regenerates registered components in a temporary copy, checks the
generator result, retints Studio's remaining artwork, and removes unreferenced
staged pictures. It validates layouts, palette roles, the functional UI contract,
the Q-Link map, hardware detector pictures and archive checksums. An unresolved
functional change fails the build rather than being silently repaired.
All archives must pass before the output directory is published; the checkout
and existing archives are not modified. The Studio palette supplies the default
GPU look through the existing `theme.neon` token slots in the package.

Build or stage the selected skin with `scripts/build-mpc.sh --arch arm64`
(use `arm32` for Key 61). Override the selection with
`--skin-archive mpc-package/skins/Neon.zip`, or use `--skins skin`
to build the editable reference directly.
Add `--skin-only --xpl-presets off` to validate skin packaging without compiling.
The archive uses the current runtime palette. The [Studio installation gate](https://github.com/Safian/MPCSkinStudio/blob/main/docs/studio/delivery.md#deployment) requires the installed palette contract.

## State fields (struct Look)
| Group | Fields |
|---|---|
| name | `name` (`const char*`: `"neon"`) |
| surfaces | `bg0`, `bg1` (ground top, bottom), `panel0`, `panel1` (block fill), `keyline`, `keylineHi`, `track`, `grid` |
| ink | `text`, `textDim`, `textFaint`, `onBright`, `q` (the Q-Link group colour, yellow `0xffc23d` in all looks) |
| gradients and colours | `flow[4]` (the main signal gradient), `inst[5]` (Sub, A, B, C, Noise), `src[kNumSources = 8]` (env, lfo, velocity, key, wheel, pressure, macro, random), `env[2]`, `lfo[2]`, `filter[2]`, `negative` |
| strokes | `curve`, `curveHi`, `curveBack`, `hair`, `arcTrack`, `arcValue`, `arcMod` (fractions of the dial diameter), `frame` |
| light | `backGlow`, `afterglow` |
| type (pixels per em) | `fTitle` 28, `fValue` 24, `fLabel` 15, `fItem` 22, `fSmall` 12, `fMin` 9 |
| type faces | `faceTitle`, `faceValue`, `faceLabel`, `faceItem`, `faceSmall`: the weight of each size, `regular` or `bold`, the two faces of the UI font atlas (`sdf::Face`; the native labels use the host font in any of its styles). Every look: `bold`, except `faceSmall` `regular`. A text takes size and face from its token, e.g. `pen.textLeft (box, s, T.fSmall, col, T.fMin, T.faceSmall)`; a call without a face draws Bold. |
| shape | `rBlock`, `rControl`, `rChip`, `gap`, `pad` |
| wave view | `waveViewSwitchMs` |
Colours are `0xRRGGBB`; alpha is the drawing's business (`theme::rgba (rgb, a)` makes `0xRRGGBBAA`).

`Detail`: `name`, `stackFrames` (wavetable frames the STACK view shows behind the current one; the 2D view shows none), `unisonHairs`, `glow`, `afterglow`. "full" = 7, 6, true, true; "reduced" = 3, 2, false, false.

## Functions
| Function | Meaning |
|---|---|
| `L()` | the active `Look` (read on every draw) |
| `D()`, `detailLevel()`, `setDetail (n)` | the active detail; 1 = full, 2 = reduced |
| `sourceColour (name)` | colour of a modulation source by its short name (ENV, LFO, VEL, KEY, MOD, PRES, MAC, RND; unknown names get a stable colour of the table) |
| `instanceColour (i)` | 0 Sub, 1 A, 2 B, 3 C, 4 Noise |
| `mix (a, b, t)` | mixes two `0xRRGGBB` colours |

**The inactive look.** A component of a switched-off thing (an oscillator that is off) is drawn grey: `Component::setInactive (true)` (a composite hands it to its parts, `QGroup::setInactive` for its members). The pen then turns every colour into a grey of its own brightness at `Pen::kInactivePercent` (70) percent (`Pen::inactiveGrey (rgba)`); alpha stays. This changes paint only. The owner must also block edits to disabled parameters per [rule 18](../../shell-mpc/ui/AGENTS.md#rules-that-must-hold). `setEnabled (false)` dims by alpha. For example, displays that draw their own colours (the oscillator picture) call `Pen::inactiveGrey` on their instance colour.

Components read the look through `colour::` (core.h) or `theme::L()`; `Pen::look()` returns it.

## Size
Metrics come from `theme.<look>` in the shared size table.

## Touch and knob behaviour
Input guards belong to the owning page.

## Q-Link
`Look::q` is the only yellow. Use it for Q frames only (rule).

## Options and variants
A new type size is a new field in `Look`, not a literal in a component.

## Minimal example
```cpp
const theme::Look& T = theme::L();
pen.text (x, y, T.fValue, "VALUE", colour::rgba (T.text));
```
The overlay reads the detail from `/tmp/synthyboy-overlay-detail` once a second.

## Used on
Every component. `shell-mpc/overlay/page_view.h` uses `ui::theme::L()` for the ground of a page.

## Limits and pitfalls
- `g_look` and `g_detail` are plain global pointers, not atomics: set them from the thread that draws, or before drawing starts.
- Never write a colour literal in a component; add it to `theme.neon` in `components/colors.json`.
