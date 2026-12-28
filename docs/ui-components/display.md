# Oscillator display and LFO display (display.h, lfo_display.h)

## What it is
Stateless functions draw oscillator waves, wavetable stacks, unison voices, sample and grain ranges, noise, LFO cycles, lead-ins and random traces.

## Header and types
`shell-mpc/ui/display.h`, namespace `synthyboy_mpc::ui::display`: `Data`, `draw`, `drawLive`, helpers `stopsOf`, `cycleCrop`, `smoothCycle`, `framesDiffer`, `noiseShape`.
`shell-mpc/ui/lfo_display.h`, namespace `synthyboy_mpc::ui::lfodisplay`: `Data`, `draw`, `drawLive`, `plotRect`, `stripRect`, `leadWidth`, `hasLeadStrip`, `rowOf`, `colOf`, `restPath`.

## State fields: display::Data
| Field | Meaning | Default |
|---|---|---|
| `kind` | `None, Wave, MinMax, Spectrum, Message, Noise` | `None` |
| `cycle`, `cycleMax`, `n` | wave: `n` samples of one period (-1 to 1); MinMax: lower and upper row; Spectrum: dB values | null, 0 |
| `stack[kMaxStack = 32]`, `numStack`, `pos` | wavetable frames of the STACK view (`stack`, `Detail::stackFrames`) at i / (num - 1), and the current position 0 to 1; the owner fills the frames only while the STACK view is shown (2D: none) | none |
| `voices`, `detune`, `blend` | unison hairlines around the current wave (2D only; they fade out towards STACK) | 1, 0, 0 |
| `loopOn`, `loopStart`, `loopEnd`, `grain`, `grainPos`, `grainSize`, `playhead` | sample and granular marks (`playhead` < 0 = unknown) | false, 0, 1, false, 0, 0, -1 |
| `heads[kMaxHeads = 8]`, `numGrainsLive`, `liveGrainPos[32]`, `liveGrainLife[32]`, `phases[8]`, `noiseHead` | live read-outs of the engine (all optional, < 0 = none) | none |
| `colour` | the instance colour `0xRRGGBB` | `0x2ee6f0` |
| `message` | text for `Kind::Message` | "" |
| `noiseColour`, `dim` | noise picture 0 (white) to 8; `dim` = source switched off (a veil and an OFF tag) | 0, false |
| `stackWeight` | the blend of the two wave views (`Kind::Wave`), 0 to 1: 0 = **2D** (the current wave only), 1 = **STACK** (the table's frames as an axonometric row, the current wave at its position in it). Between 0 and 1 are the frames of a view switch (below). The weight has no effect when the frames are not given or do not differ from the current wave | 0 |
| `area` | the plot area the picture is drawn in, edge to edge (the Play page: `playrows::plotRect (display)`, below the header band that holds the power button and the route choice); empty = the display rectangle with its 8 px margin (the full screens and pages) | empty |

`lfodisplay::Data`: `kind { None, Shape, Random }`, `y`, `n` (one cycle, -1 to 1), `delayShare`, `riseShare`, `gridX`, `gridY`, `loopX`, `phase`, `envelope`, `numCursors`, `cx[]`, `cy[]`, `trace`, `traceN`, `traceHasSignal`, `traceMarkerCached`, `style` (0 to 4), `label`, `dim`, `area`, `editing`. A display whose `area` is not empty (`isCompact`: the Play page's third, whose owner sets `area = playrows::plotRect (display)`; empty = the whole rectangle, as the full page and the shape editor draw) is the Play-page form: `plotRect` is `area` (the lead-in strip is the top of it), `stripRect` lies in it; the full page and the shape editor (`editing`) keep their rectangle.

## Size
The Play page's displays have a header band at the top (`playrows::kBandH`, 72 px) with the header controls in it; the picture is drawn below it (`display::Data::area`, `lfodisplay::plotRect` of the Play page, `EnvGraph::plotArea`), so no curve runs under a header control. The functions take the rectangle: `display::draw (sb, rect, data, cached = true)`. No minimum is enforced; the pages give them the display rectangle (`playrows::displayRect (third)`, 292 px high on the Play page).

## Touch and knob behaviour
`display::draw` itself has no touch. On the standalone OSC tab root page (`shell-mpc/overlay/osc_page.h`), when the oscillator is a multi-frame wavetable (`Kind::wavetable`, not `Sub`, and `framesDiffer` is true), the host draws the wave view radio group (skin buttons `oscWaveViewButtons` and `oscWaveViewHit`, 2D and STACK, handle `kOscWaveView`) in the 56 px slot inside the bottom-right corner of `osc_.displayRect()` (`oscmodel::abcpage::waveViewSlot`, `kWaveViewInset` = 12 px from the frame); the plugin publishes `kOscWaveViewShown` (exact 0/1) for it. The plugin's picture stays out of the slot: `OscPageUi::draw` ends the plot area at the slot's top and passes only the two faces (`abcpage::waveViewFaces`, inside the frame) as `Data::nativeHole`, so the frame line and the ground run whole around the group and only the faces are left to the host. The host writes `kOscWaveView` into `IInstanceView::tabView(kTabViewWaveView)` (chunk-saved `mpcTabView.waveView`, default `0`) and the display follows it at the next update; the group remains a viewing control when the oscillator is off (rule 18). The Play page's compact oscillator view (`PlayView`) uses the same `OscDisplay` and draws the shared view, without buttons.

## The two wave views and the switch animation
- **2D** (`waveView` 0): the display shows the current wave, grid, unison traces and live read-outs. On a table or shape change in either view, `OscDisplay` compares five fixed probe curves with one another to determine whether STACK is available. WT POS controls the current curve and highlight. The probe curves are used only for the availability decision.
- **STACK** (`waveView` 1): `Detail::stackFrames` frames (7 full / 3 reduced) as an axonometric row: the first in front at the lower left, the last behind at the upper right (`kStackRise`, `kStackSkew`), all equally faint (`kStackAlpha`). The current wave is the only bright line. It stands at `pos` in the row and moves through it with WT POS. The whole row has one scale, so the frames keep their size and place while the current wave changes. STACK has no fill and no unison hairlines. `Detail::stackFrames` is used by this view only.
- **Switch animation**: a change of the view moves the weight from where it is to the new view's (`weight = lerp (old, new, smoothstep (t / waveViewSwitchMs))`, token `waveViewSwitchMs`, 220 ms). The frames are drawn between the 2D place of the current wave (weight 0: collapsed onto it, invisible, alpha 0) and their own place (weight 1): the current wave moves to its place in the row the same way. Offsets, width and amplitude interpolate, the alpha of the frames is multiplied by the weight. A switch during a switch continues from where the picture is. `OscDisplay` computes the frames the blend needs when the switch starts (they are needed from the first animated picture), drops them when the animation ends in 2D, draws the data hot (not cached) and reports a change on every update while it runs, so the page asks for a picture each frame (the page's scene hash follows the moving geometry); after it the data is cached again once it has settled. The display adopts the current view on page entry and animates only switches made on the page. Nothing is allocated in `draw`: the frame buffers are resized in `update`.

## Q-Link
Not applicable.

## Options and variants
- `cached` true: the data is a cached cell (drawn again only when the data changes); false: drawn with the picture each time (a display whose data changes every picture, a knob dragged along a wavetable position).
- `drawLive (sb, rect, data)` draws the live readouts over `draw`. When the RND trace settles, `traceMarkerCached` folds its last marker into the cached trace. `traceHasSignal` keeps a real flat trace visible in place of the resting style illustration.
- [Theme detail](theme.md#state-fields-struct-look) controls STACK frame count, unison hairlines and glow. 2D uses no stack frames.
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
`shell-mpc/overlay/osc_display.h` (builds `display::Data` from the engine's cycle), `osc_ui.h`, `play_view.h` and `lfo_ui.h` (`lfodisplay::Data`). It stands on the Play page and on the Osc and LFO tabs. Pictures: `docs/screens/osc.jpg`, `osc_sample_root.jpg`, `lfo.jpg`.

## Limits and pitfalls
- The pointers in `Data` are the owner's: they must stay valid during `draw`.
- A display draws its own block (gradient, keyline, grid) as a cell of its own.
- `OscDisplay` supplies live voice positions, grain positions and lifetimes when available. Skip missing heads and limit grain markers to `numGrainsLive`.
- No glow on lines, values or text; the only light is a faint back glow behind a display (`Look::backGlow`).
