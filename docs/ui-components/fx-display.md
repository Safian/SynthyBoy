# FxDisplay

> Bound to SynthyBoy's effect types: `fx_display.h` includes `synthyboy/fx_types.h` (`kFxTypeEq`, `kFxTypeCompressor`, `kFxTypeDelay`, `kFxTypeFilter`, `kFxTypeDistortion`, `kFxTypeReverb` ...). To reuse it, replace `kindOfType()` (the map from your effect type to a `Kind`) and the types the models know; the models themselves (`bandDb`, `compOut`, `shape` ...) are plain functions.

## What it is
The picture of what an effect does, from the parameters of the selected slot, drawn with thin smooth lines: the EQ frequency response, the compressor transfer curves, the echoes of a delay, the response of an FX filter, the waveshaper curve of a distortion (thick curve, dashed faint identity diagonal, and the area between them with a faint fill, so a curve at 0 dB drive still shows what it does). Effects without a display (and the splitters) get none: the editor gives their knobs the room. Every effect type of the pool now has one: `kindOfType()` maps all 13 (`Eq`, `Compressor`, `Delay`, `Filter`, `Distortion`, `Reverb`, `Chorus`, `Flanger`, `Phaser`, `HyperDim`, `Utility`, `Bode`, `Convolve`); the splitters map to `Kind::None`.

The eight new displays (Reverb, Chorus, Flanger, Phaser, HyperDim, Utility, Bode, Convolve) are parameter-driven sketches of what the parameters do (decay bars, voice taps, comb or notch response, detune fan, passband and width, harmonic shift lines, impulse-response envelope). Unlike the five models above they are NOT measured against the engine's output: how closely each shape follows the engine is UNSURE.

Every model is the engine's (FX screen review 2026-11-26):
- EQ: `bandDb (band, EqBand, f, law, fs)` is the response of the engine's equalizer (`core/engine-own/fx/fx_eq.h`) in both laws: STATE VARIABLE (the trapezoidal section, exactly the analog section at s = j tan (pi f / fs) / tan (pi fc / fs), Q = 0.5 + 15.5 r^3, the shelf / bell weights from A = 10^(gain / 20)) and COOKBOOK (Q = 0.4 + 1.7417 r^3 for a shelf, 0.1 + 18.9053 r^4 for the others). Measured against the engine's impulse response: within 0.05 dB for every mode. A band's dot stands at its gain in a gain mode (shelf, peak) and on the curve otherwise.
- Compressor: `compOut (band, x, mode, mix)`: the upward stage under the lower threshold (lowerRatio of the distance), the downward stage above the upper one (upperRatio of it; both at once where the thresholds cross), Limit: the ceiling at the upper threshold, then the make-up gain and the linear dry / wet mix; thresholds clamped to -120 .. +12 dB like the engine. The axis is the PEAK of a steady tone: the limiter holds the peak, and the envelope of the Compress mode (a mean square with a faster attack than release) holds a 1 kHz sine 2.4 dB above its RMS at the default times (measured; an RMS axis was 0.7 to 1.5 dB off). Measured: within 0.36 dB (Compress and Limit, one band, -60 to -3 dB).
- Reverb (`drawReverb`, `ReverbState`): about 18 to 34 vertical decay bars (count grows with `size`) sloping down exponentially from left to right. The pre-delay (`reverb.predelay`) leaves the left part silent (up to 34 % of the width), the slope follows `reverb.decay` on a log scale and gets steeper with a deeper damp (`reverb.high_shelf_gain`), the bar height follows `reverb.mix`. It is the one display with its own frame: no title line, an inset dark rounded ground with a keyline (the effect's title is in the panel header); the plot is the frame inset by 12 px (left, right) and 14 / 12 px (top, bottom). A sketch, not an impulse response: UNSURE against the engine.
- Delay: `delayEchoes (state, span, out)`: the echoes of a click on both inputs through the engine's network of the style (Mono and Stereo: each line into itself; Ping pong: the right input and line into the left line, the left input and the fed back left line into the right one; Mid ping pong: the mono sum into the right line, the right line into the left one, whose time is the sum of both; Tap -> delay: the tap of the mono sum feeds a delay that repeats itself, both on both outputs), the times scaled by OFFSET L / R. Measured: every echo of the five styles in time, side and strength (the loop band wide open), and no other.

## Header and types
`shell-mpc/ui/fx_display.h`: `FxDisplay`, `FxDisplay::Kind { None, Eq, Compressor, Delay, Filter, Distortion, Reverb, Chorus, Flanger, Phaser, HyperDim, Utility, Bode, Convolve }`, `EqBand`, `EqState`, `CompBand`, `CompState`, `DelayState`, `FilterState`, `DistState`, `ReverbState`, `ChorusState`, `FlangerState`, `PhaserState`, `HyperDimState`, `UtilityState`, `BodeState`, `ConvolveState`.

## State fields
Public members of `FxDisplay`:
| Member | Content (defaults) |
|---|---|
| `kind` | `Kind::None` |
| `eq` | `EqState { low, mid, mid2, high, law 0, sampleRate 48000 }`, each `EqBand { used true, mode 0, freq 1000, gainDb 0, resonance 30 }` |
| `comp` | `CompState { band[3], bands 0 (multiband), activeBand 1, mode 0 (Compress / Limit / Peak), mix 1 }`, `CompBand { lowerThr -40, upperThr -20, lowerRatio 0, upperRatio 0.5, gainDb 0 }` |
| `delay` | `DelayState { timeMs1 300, timeMs2 300, feedback 0.4, style 1, offsetL 1, offsetR 1 }` (0 mono, 1 stereo, 2 ping pong, 3 mid ping pong, 4 tap to delay) |
| `filter` | `FilterState { db (const float*), n, cutoffHz 1000 }` (dB at 20 Hz to 20 kHz, log axis) |
| `dist` | `DistState { type, driveDb, mix 1, inLevel -1 }` (`inLevel` < 0 = not known) |
| `reverb` | `ReverbState { predelayMs 0, decayMs 1500, dampDb -1, size 0.5, mix 0.25 }` |
| `chorus` | `ChorusState { voices 4, rateHz 0.4, depth 0.5, feedback 0.4, delay1Ms 2, delay2Ms 8, cutoffHz 260, spread 1, mix 0.5 }` |
| `flanger` | `FlangerState { centerHz 330, depth 0.5, feedback 0.5, phaseDeg 120, mix 0.5 }` |
| `phaser` | `PhaserState { centerHz 2000, depthSt 24, depth2St 0, blend 0.5, feedback 0.5, phaseDeg 120, mix 0.5 }` |
| `hyperDim` | `HyperDimState { unison 4, detune 0.5, hyperMix 0.5, dimSize 0.5, dimMix 0 }` |
| `utility` | `UtilityState { width 1, pan 0, hpfHz 20, lpfHz 20000, monoFreqHz 120, mix 1, monoBass, polL, polR }` |
| `bode` | `BodeState { shift 0, rangeHz 100, dir 1, balance 0, feedback 0, mix 0.5 }` |
| `convolve` | `ConvolveState { predelayMs 0, attackMs 0, decay 1, size 0.5, tone 0, damp 0, mix 0.3 }` |
| `title` | `char[24]` |
Set the kind with `setKind (kind, name)` or `setKindFromType (fxType)` (uses `kindOfType`). Static helpers: `bandDb (band, EqBand, f, law, fs)`, `compOut (CompBand, x, mode, mix)`, `delayLines (DelayState, left, right)`, `delayEchoes (DelayState, spanMs, Echo*)`, `shape (type, driveDb, x)`; `kPoints` 192, `kMaxEchoes` 48.

## Size
`minSize()` 200 x 120. On the redesigned FX screen the editor gives it ONE fixed aperture of 292 x 248 px in the effect panel (`FxEditorModel::displayRect_`, `fx_editor_model.h`; skin token `fx_panel.display_rect` 236 72 292 248 inside the panel; the model's absolute y of 350 versus the panel's 168 + 72 is not reconciled in this page: UNSURE, check on the skin). The older stacked / side layouts below are what `fxl::Layout` still describes. In the stacked layout the editor gave it `fxl::Layout::displayH` (160, 176 or 220 px) under the header. Larger: more plot room. Every effect with a display had `fxl::Layout::side`: the display stands at the LEFT over the whole page height (628 x 412 px on the full page, 628 x 348 under the panel tabs) and the controls at the right; a panel whose rows do not fit keeps the stacked layout. The compressor draws one plot per band on a wide strip and one square plot with the bands' numbers at its left on the side page.

## Touch and knob behaviour
None (a state in, a picture out). The knobs around it edit the values.

## Q-Link
Not a Q member.

## Options and variants
Kinds as above. Drawing paths: Reverb has its own framed plot; Chorus, HyperDim, Bode and Convolve draw into a `compact` rect (inset 14 px, title line on top); Eq, Compressor, Delay, Filter, Distortion, Flanger, Phaser and Utility use `plotRect()` (44 px left for the dB / Hz labels). The Flanger and Phaser draw a comb / notch response from their centre, depth, feedback and phase; the Utility draws the HPF / LPF passband above a width and pan bar. The compressor draws three bands in three colours in the multiband case. Draw Distortion input-level marks with `drawLive(sb)` after the page’s cached cells. The transfer curve stays in `draw(sb)`.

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
`FxEditorModel::display` (`shell-mpc/overlay/fx_editor_model.h`), filled in `shell-mpc/overlay/fx_ui.h` (`plainOfKey` reads the descriptor keys such as `reverb.predelay`, `chorus.rate`). It draws inside the FX effect panel ([fx_panel.md](fx_panel.md), [screens/fx.md](screens/fx.md)). It draws in one `ui::Cell`, so the overlay can skip redraws while the parameters are static (plan 4.3; only the Distortion `drawLive` marks tick). Picture: `docs/screens/fx.jpg`.

## Limits and pitfalls
- The filter response comes from the engine: the owner computes it (`synthyboy::FilterResponse`) and passes `db`; it must stay valid during `draw`.
- A tempo-synced delay time must be turned into milliseconds by the owner.
- The EQ, compressor and delay models are this engine's (see above); with another engine, replace them, or the picture lies.
- The delay display leaves out the loop band pass and the soft limit of the feedback path: with a narrow loop band a bright sound decays faster than the dots show (the timing and the first echo stay exact).
- The compressor curve is static: the attack and release, and the crossovers of the multiband mode, are not in it.
