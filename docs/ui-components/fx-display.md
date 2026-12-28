# FxDisplay

> Bound to SynthyBoy's effect types: `fx_display.h` includes `synthyboy/fx_types.h` (`kFxTypeEq`, `kFxTypeCompressor`, `kFxTypeDelay`, `kFxTypeFilter`, `kFxTypeDistortion` ...). To reuse it, replace `kindOfType()` (the map from your effect type to a `Kind`) and the types the models know; the models themselves (`bandDb`, `compOut`, `shape` ...) are plain functions.

## What it is
`kindOfType()` gives a graph to the five effects whose graph is a control: EQ, Compressor, Delay, FX Filter and Distortion can be dragged. The other effects and the splitters have `Kind::None`: a picture that cannot be changed only takes room and is easily read as a measurement. Distortion draws a thick waveshaper curve, a faint dashed identity diagonal and a fill between them so the transfer remains visible at 0 % drive.

The graphs are parameter-driven models, not live audio measurements. The Distortion curve comes from `core/include/synthyboy/fx_picture.h`, which calls the laws of the engine's own class. It shows the settled curve of a held level, with STAGES and the drawn X-Shaper curves.

Response-model details:
- EQ: `bandDb (band, EqBand, f, fs)` is the response of the biquad bands of `core/engine/fx/fx_eq.h` (Q = 0.4 + 1.7417 r^3 for a shelf, 0.1 + 18.9053 r^4 for the others). A band's dot stands at its gain in a gain mode (shelf, peak) and on the curve otherwise.
- Compressor: `compOut (CompState, band, x)` is the settled output level per band from `synthyboy/compressor_law.h` ([knobs and laws](../dsp-knowledge/compressor.md)): the downward slope above the threshold, up to 40 dB, the upward slope below the lower threshold with MULTIBAND on, the make-up gain and the linear dry / wet mix. `compThresholdAt` turns a dragged threshold back into the knob.
- Delay: `delayEchoes (state, span, out)` gives the echoes of a click on both inputs through the network of the style, with the times scaled by OFFSET L / R and the loop filter left out.

Graph drags belong to the selected effect, chain and control conditions at finger-down. Changes to the rack structure, selection, band or conditional selectors cancel a drag before another write. The Filter response updates on sample-rate changes. Formant keeps the response without the cutoff marker or graph edit. Drive and Var follow the [filter input rules](../dsp-knowledge/filters.md) in both the panel and Q-Link groups.

## Header and types
`shell-mpc/ui/fx_display.h`: `FxDisplay`, `FxDisplay::Kind { None, Eq, Compressor, Delay, Filter, Distortion }`, `EqBand`, `EqState`, `CompState`, `DelayState`, `FilterState`, `DistState`.

## State fields
Public members of `FxDisplay`:
| Member | Content (defaults) |
|---|---|
| `kind` | `Kind::None` |
| `eq` | `EqState { low, mid, mid2, high, sampleRate 48000 }`, each `EqBand { used true, mode 0, freq 1000, gainDb 0, resonance 30 }` |
| `comp` | `CompState { knobs, law, activeBand 1, mix 1 }`: the `CompressorKnobs` and the `CompressorLaw` made from them |
| `delay` | `DelayState { timeMs1 300, timeMs2 300, feedback 0.4, style 1, offsetL 1, offsetR 1 }` (0 mono, 1 stereo, 2 ping pong, 3 mid ping pong, 4 tap to delay) |
| `filter` | `FilterState { db (const float*), n, cutoffHz 1000, cutoffActive true }` (dB at 20 Hz to 20 kHz, log axis) |
| `dist` | `DistState { type 0, stages 1, drive 0.25, mix 1, inLevel -1, shaper[2] null, content }` (`inLevel` < 0 = not known; `content` keeps the X-Shaper curves alive) |
| `title` | `char[24]` |
Set the kind with `setKind (kind, name)` or `setKindFromType (fxType)` (uses `kindOfType`). Static helpers: `bandDb (band, EqBand, f, fs)`, `delayLines (DelayState, left, right)`, `delayEchoes (DelayState, spanMs, Echo*)`; `kPoints` 192, `kMaxDelayEchoes` (`fx_displays/delay.h`).

## Size
`minSize()` 200 x 120. The FX editor places the graph in the shared aperture described by [FX PANEL](fx_panel.md). Splitters use band lanes instead.

## Touch and knob behaviour
None (a state in, a picture out). The knobs around it edit the values.

## Q-Link
Not a Q member.

## Options and variants
Drawing paths: Reverb has its own framed plot; Chorus, HyperDim, Bode and Convolve draw into a `compact` rect (inset 14 px, title line on top); Eq, Compressor, Delay, Filter, Distortion, Flanger, Phaser and Utility use `plotRect()` (44 px left for the dB / Hz labels). Flanger and Phaser show bounded logarithmic magnitude. The compressor draws three bands in three colours in the multiband case. Draw Distortion input-level marks with `drawLive(sb)` after the page’s cached cells. The transfer curve stays in `draw(sb)`.

## Minimal example
```cpp
FxDisplay d;
d.place ({ 20, 200, 1240, 176 });
d.setKind (FxDisplay::Kind::Delay, "DELAY");
d.delay.timeMs1 = leftMs;  d.delay.timeMs2 = rightMs;   // tempo sync already turned into ms
d.delay.feedback = fb;     d.delay.style = style;
d.draw (sb);
```

## Used on
`FxEditorModel::display` (`shell-mpc/overlay/fx_editor_model.h`), filled in `shell-mpc/overlay/fx_ui.h` (`plainOfKey` reads the native controls; Convolve and the X-Shaper use the prepared content snapshot for the impulse duration and the drawn curves). It draws inside the FX effect panel ([fx_panel.md](fx_panel.md), [screens/fx.md](screens/fx.md)). It draws in one `ui::Cell`, so the overlay can skip redraws while the parameters are static (only the Distortion `drawLive` marks tick). Picture: `docs/screens/fx.jpg`.

## Limits and pitfalls
- The filter response comes from the engine: the owner computes it (`synthyboy::FilterResponse`) and passes `db`; it must stay valid during `draw`.
- A tempo-synced delay time must be turned into milliseconds by the owner.
- The EQ, compressor and delay models are this engine's (see above); with another engine, replace them, or the picture lies.
- The delay display leaves out the loop band pass and the soft limit of the feedback path: with a narrow loop band a bright sound decays faster than the dots show (the timing and the first echo stay exact).
- The compressor curve is static: the attack and release, and the crossovers of the multiband mode, are not in it.
