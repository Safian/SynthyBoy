# Filter catalogue

The library has 85 filter types in five families. [Names, families, Var labels and the styles of every model](src/filter_types.cpp) are in one table there; this page says what runs behind them. The laws and measurements are in the [DSP filter facts](../../docs/dsp-knowledge/filters.md).

| Family | Types | Contents |
|---|---|---|
| Normal | 18 | Transistor ladder low passes (6, 12, 18, 24 dB) and state variable low, high, band, peak and notch types |
| Multi | 21 | Twelve pairs of two stages in series (Var: the frequency of the second), `LH 6`, and four morphs (Var: the response) in 12 and 24 dB |
| Flanges | 9 | Comb, flanger and phaser with a low pass, a high pass or both on the loop (Var: its corner or width) |
| Misc | 26 | EQ shelves and bell, ring modulators, sample and hold, combs, all-passes, small reverb, formants, band reject, distorted combs and character low passes |
| New | 11 | Wasp style, DJ mixer, diffusor, ladder variants, PZ SVF, Comb 2 and two multimode state variable types |

## What renders a type

`FilterUnit` ([filter_unit.h](../engine/voice/filter_unit.h)) asks the classes in this order. The first one that covers the type runs it.

| Class | Types |
|---|---|
| [`StageFilter`](include/synthyboy/filters/stage_filter.h) | All of Normal and Multi; all EQ types; `Bandreject`, `Add Bass`, `German LP`; `New Wsp`, `DJ Mixer Xfer`, `MG Ladder`, `Acid Ladder`, `EMS Ladder`, `MG Dirty`, `Exp MM`, `Exp BPF` |
| [`LoopFilter`](include/synthyboy/filters/loop_filter.h) | All of Flanges |
| [`SpaceFilter`](include/synthyboy/filters/space_filter.h) | `Combs`, `Allpasses`, `Reverb`, `Comb 2`, `Diffusor`, `Formant-I`, `Formant-II`, `Formant-III`, `Ring Mod`, `Ring Mod x2`, `SampHold`, `SampHold-`, the four `Dist.Comb` types, `French LP`, `Scream LP`, `Scream BP`, `K35`, `PZ SVF` (four drawn graphs of eight pole and zero pairs, blended on an X / Y pad: [`pole_zero.h`](include/synthyboy/filters/pole_zero.h)) |

They run voice filters at twice the sample rate below 64 kHz and the filter effect at the rate of the host. The controls they share:

- **Cutoff:** 8.18 Hz to 22.1 kHz on a logarithmic knob.
- **Drive:** a gain of 1 to 16. The shapes that saturate do so behind it. Clean moves the start of the saturation up by 24 dB.
- **Var:** the label in the table names it. A type with a null label has no Var control.
- **Mix:** the wet part.

Models 0 to 7 are the classic filters of [`ClassicFilter`](../engine/voice/classic_filters.h), outside this library.

No type allocates memory while it renders. The delay lines use memory that the caller attaches.
