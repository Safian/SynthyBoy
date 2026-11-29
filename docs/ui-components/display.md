# Oscillator display and LFO display (display.h, lfo_display.h)

## What it is
The pictures of an oscillator (a wave, a wavetable stack, unison voices, a sample band with loop range and grain window, noise) and of an LFO (one cycle, the lead-in of rise and delay, the trace of a random LFO). They are FUNCTIONS over a plain data struct, not `Component` classes: no touch, no state of their own, nothing that knows an engine. Use them for the display rectangle of a page. Also `display::drawModule` for the small envelope and LFO panels of the compact view.

## Header and types
`shell-mpc/ui/display.h`, namespace `synthyboy_mpc::ui::display`: `Data`, `Module`, `draw`, `drawLive`, `drawModule`, `drawModuleLive`, helpers `stopsOf`, `cycleCrop`, `smoothCycle`, `framesDiffer`, `noiseShape`.
`shell-mpc/ui/lfo_display.h`, namespace `synthyboy_mpc::ui::lfodisplay`: `Data`, `draw`, `drawLive`, `plotRect`, `stripRect`, `leadWidth`, `hasLeadStrip`, `rowOf`, `colOf`, `restPath`.

## State fields: display::Data
| Field | Meaning | Default |
|---|---|---|
| `kind` | `None, Wave, MinMax, Spectrum, Message, Noise` | `None` |
| `cycle`, `cycleMax`, `n` | wave: `n` samples of one period (-1 to 1); MinMax: lower and upper row; Spectrum: dB values | null, 0 |
| `stack[kMaxStack = 32]`, `numStack`, `fall[kMaxStack]`, `numFall`, `pos` | wavetable frames of the STACK view (`stack`, `Detail::stackFrames`) and of the WATERFALL view (`fall`, `Detail::stackFrames3d`) at i / (num - 1), and the current position 0 to 1; the owner fills only the set of a view that is shown (2D: none) | none |
| `voices`, `detune`, `blend` | unison hairlines around the current wave (drawn in 2D and STACK, faded out as the waterfall comes in; omitted in the WATERFALL so depth layers remain clear) | 1, 0, 0 |
| `loopOn`, `loopStart`, `loopEnd`, `grain`, `grainPos`, `grainSize`, `playhead` | sample and granular marks (`playhead` < 0 = unknown) | false, 0, 1, false, 0, 0, -1 |
| `heads[kMaxHeads = 8]`, `numGrainsLive`, `liveGrainPos[32]`, `liveGrainLife[32]`, `phases[8]`, `noiseHead` | live read-outs of the engine (all optional, < 0 = none) | none |
| `spectrum`, `numSpectrum` | the faint spectrum under a wave (magnitudes 0 to 1) | null |
| `colour` | the instance colour `0xRRGGBB` | `0x2ee6f0` |
| `message` | text for `Kind::Message` | "" |
| `noiseColour`, `dim` | noise picture 0 (white) to 8; `dim` = source switched off (a veil and an OFF tag) | 0, false |
| `stackWeight`, `fallWeight` | the blend of the three wave views (`Kind::Wave`), 0 to 1 each: both 0 = **2D** (the current wave only), `stackWeight` 1 = **STACK** (the table's frames stacked with a vertical offset and fade), `fallWeight` 1 = **WATERFALL** (perspective 3D). Between 0 and 1 they are the frames of a view switch (below). A view's weight has no effect when its frames are not given or do not differ from the current wave | 0, 0 |
| `area` | the plot area the picture is drawn in, edge to edge (the Play page: `playrows::plotRect (display)`, below the header band that holds the power button and the route choice); empty = the display rectangle with its 8 px margin (the full screens and pages) | empty |

`display::Module`: `rect`, `plot`, `env` (true = envelope), `highlighted`, `title`, `v` (n values 0 to 1), `n`, `dot` (< 0 = none).
`lfodisplay::Data`: `kind { None, Shape, Random }`, `y`, `n` (one cycle, -1 to 1), `delayShare`, `riseShare`, `gridX`, `gridY`, `loopX`, `phase`, `envelope`, `numCursors`, `cx[]`, `cy[]`, `trace`, `traceN`, `traceHasSignal`, `traceMarkerCached`, `style` (0 to 4), `label`, `dim`, `area`, `editing`. A display whose `area` is not empty (`isCompact`: the Play page's third, whose owner sets `area = playrows::plotRect (display)`; empty = the whole rectangle, as the full page and the shape editor draw) is the Play-page form: `plotRect` is `area` (the lead-in strip is the top of it), `stripRect` lies in it; the full page and the shape editor (`editing`) keep their rectangle.

## Size
The Play page's displays have a header band at the top (`playrows::kBandH`, 72 px) with the header controls in it; the picture is drawn below it (`display::Data::area`, `lfodisplay::plotRect` of the Play page, `EnvGraph::plotArea`), so no curve runs under a header control. The functions take the rectangle: `display::draw (sb, rect, data, cached = true)`. No minimum is enforced; the pages give them the display rectangle (`playrows::displayRect (third)`, 292 px high on the Play page).

## Touch and knob behaviour
`display::draw` itself has no touch. On the standalone OSC tab root page (`shell-mpc/overlay/osc_page.h`), when the oscillator is a multi-frame wavetable (`Kind::wavetable`, not `Sub`, and `framesDiffer` is true), the overlay draws a 56 x 56 px touch target in the bottom-right corner of `osc_.displayRect()` (`{ r.right() - 56, r.bottom() - 56, 56, 56 }`) with a theme-token pill. The pill names the NEXT view of the cycle (`OscDisplay::waveViewName (waveViewNext (view))`, fitted by `Pen::textCentered`): `\"STACK\"` in 2D, `\"3D\"` in STACK, `\"2D\"` in the waterfall. Tapping it (Down + Up inside the rect, cancelled if moved > 6 px) steps `IInstanceView::tabView(kTabViewWaveView)` (chunk-saved `mpcTabView.waveView`, default `0`) through `OscDisplay::kWaveViewCycle = { 0, 1, 2 }` (2D, STACK, WATERFALL; the ONE place that defines the order, so a different pick is a one-line change) and forces an immediate display recompute; per rule 18, this viewing toggle stays operable when the oscillator is off. The Play page's compact oscillator view (`PlayView`) uses the same `OscDisplay` and draws the shared view, without a toggle.

## The three wave views and the switch animation
- **2D** (`waveView` 0): ONLY the current wave: the ground, the grid, the main curve with its fill and glow, the discontinuity line, the unison hairlines (they belong to the current wave) and the live read-outs. No frame of the table is drawn and none is computed (`OscDisplay` keeps `stackFrameCount () == fallFrameCount () == 0`; only on a change of the table does it compute `OscDisplay::kProbeFrames` = 5 frames to know whether the table has frames that differ, which keeps the toggle shown; they are never drawn).
- **STACK** (`waveView` 1): the old stacked picture: `Detail::stackFrames` frames (7 full / 3 reduced) behind the current wave over the same x range with a vertical offset and a fade, the frames near `pos` lit. `Detail::stackFrames` is used by this view only.
- **WATERFALL** (`waveView` 2): the perspective waterfall below. The highlight (`lit`) and the current wave's depth follow `d.pos`, so moving the position moves it through the depth.
- **Switch animation**: a change of the view moves the two weights from where they are to the new view's (`weight = lerp (old, new, smoothstep (t / wave3dSwitchMs))`, token `wave3dSwitchMs`, 220 ms, in all three looks and `components/sizes.json`). A frame of a view is drawn between the 2D place of the current wave (weight 0: collapsed onto it, invisible, alpha 0) and its own place (weight 1): x, width, baseline and amplitude interpolate, its fill and line alpha are multiplied by the weight; the current wave itself moves from the 2D place (full width, centred) to its depth place with `fallWeight`; the floor rails fade with `fallWeight`, the unison hairlines with `1 - fallWeight`. The weights of a switch during a switch continue from where the picture is, so any two views animate into each other (STACK to WATERFALL: the stack collapses while the waterfall opens). `OscDisplay` computes the frames the blend needs when the switch starts (they are needed from the first animated picture), drops the frames of a view that has faded out when the animation ends, draws the data hot (not cached) and reports a change on every update while it runs, so the page asks for a picture each frame (the page's scene hash follows the moving geometry); after it the data is cached again once it has settled. A display that was not updated for 500 ms (`kStaleMs`: its page was not on screen) adopts a changed view without animating. Nothing is allocated in `draw`: the frame buffers are resized in `update`.

## Q-Link
Not applicable.

## Options and variants
- `cached` true: the data is a cached cell (drawn again only when the data changes); false: drawn with the picture each time (a display whose data changes every picture, a knob dragged along a wavetable position).
- `drawLive (sb, rect, data)` draws the live readouts over `draw`. When the RND trace settles, `traceMarkerCached` folds its last marker into the cached trace. `traceHasSignal` keeps a real flat trace visible in place of the resting style illustration.
- Level of detail (`theme::D()`): "full" has 7 STACK frames (`stackFrames`) / 24 WATERFALL frames (`stackFrames3d`), 6 unison hairlines, spectrum and glow; "reduced" has 3 STACK frames / 12 WATERFALL frames, 2 unison hairlines, no spectrum, no glow. The 2D view has no frames at either level.
- 3D waterfall Look tokens (`theme::Look` in `theme.h` / `components/sizes.json`, loaded at startup by `theme_loader.h`): `wave3dDepthX` (0.22), `wave3dDepthY` (0.38), `wave3dShrink` (0.55), `wave3dFillAlpha` (38), `wave3dFillAlphaBack` (14), `wave3dLineAlpha` (200), `wave3dLineAlphaBack` (60), and for the animated switch between the views `wave3dSwitchMs` (220). Frame `i` (0 = back, `N - 1` = front) projects with depth `z = (N - 1 - i) / (N - 1)` and scale `s = 1 - z * (1 - wave3dShrink)`, shifting right by `z * wave3dDepthX * iw` and rising by `z * wave3dDepthY * plotHeight` from a baseline sized so top of back frame and bottom of front frame stay inside the plot rect. Two thin `T.grid` floor side rails connect front and back baseline corners; `d.cycle` is drawn at its interpolated depth `z = 1 - d.pos` with `glowLine`, and neighbouring frames light up by `lit`. Unison hairlines are omitted in the waterfall; back frames are decimated to <= 256 points if `m > 512`.
- A new display kind: add a `Kind` and a case in `draw`.

## Minimal example
```cpp
display::Data d;
d.kind = display::Data::Kind::Wave;
d.cycle = cycleSamples;  d.n = 256;          // owner's array, one period
d.colour = theme::instanceColour (1);
display::draw (sb, displayRect, d);          // the block and the curve
display::drawLive (sb, displayRect, d);      // read heads and grains, if any

lfodisplay::Data l;
l.kind = lfodisplay::Data::Kind::Shape;
l.y = shapeSamples;  l.n = 128;
lfodisplay::draw (sb, lfoRect, l);
```

## Used on
`shell-mpc/overlay/osc_display.h` (builds `display::Data` from the engine's cycle), `osc_ui.h`, `play_view.h` and `lfo_ui.h` (`lfodisplay::Data`). The picture sits in `OscillatorCompact::displayRect()`, `OscillatorFullScreen::displayRect()`, `LfoCompact::displayRect()`, `LfoFullScreen::displayRect()` (the Play thirds and the Osc and LFO tabs). Pictures: `docs/screens/osc_a.jpg`, `osc-type-sample.png`, `lfo.png`.

## Limits and pitfalls
- The pointers in `Data` are the owner's: they must stay valid during `draw`.
- A display draws its own block (gradient, keyline, grid) as a cell of its own.
- What the display does not show because the data is not there: the real playing position of a sample, the real positions and times of grains.
- No glow on lines, values or text; the only light is a faint back glow behind a display (`Look::backGlow`).
