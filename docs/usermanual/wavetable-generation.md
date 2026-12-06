# How SynthyBoy wavetables are made

A wavetable is an ordered set of single-cycle waveforms. The played note sets how fast the cycle repeats. **WT POS** selects a point along the set, so moving it changes the waveform while the note plays.

## What shapes a scan

| Method | What changes across the frames |
| --- | --- |
| Additive synthesis and spectral shaping | The level or phase of individual harmonics. Changing their levels reshapes the spectrum. Changing their relative phases can change the waveform even when the harmonic levels stay fixed. |
| Pulse width, oscillator sync and waveshaping | The duty cycle, the reset ratio or the amount of distortion. These controls redistribute energy between harmonics. |
| Frequency modulation | The modulation depth or frequency ratio. Depth changes the strength of the sidebands, and the ratio changes where they fall. |
| Formants, modal synthesis and noise | Formants move resonances that suggest vowels. Modal recipes shift or mix resonances that suggest struck objects. Noise recipes shape the spectrum or density of a seeded texture. |

Most factory recipes evaluate their changing parameters at evenly spaced positions along the scan. The renderer removes DC, limits upper harmonics and applies the recipe's level setting. The default RMS setting aims for even signal energy across frames and reduces the gain when a frame would exceed its peak ceiling. Equal RMS can still sound louder or quieter as the spectrum changes. Recipes that call a dedicated generator follow that generator's own processing. [Recipe renderer](../../scripts/wavetable_lib.py)

## What the generation checks showed

- **Factory tables need enough change for STACK.** The pack generator compares five evenly spaced curves from the encoded waveform. If every pair is too similar, it reports and skips that table and continues packaging the others. The display makes its own comparison at the same positions after applying the oscillator settings. [Pack generator](../../script/gen-content-pack.py) · [Display contract](../ui-components/display.md#the-two-wave-views-and-the-switch-animation)
- **More frames give a finer scan.** A jump caused by a parameter changing abruptly can survive a denser render. Some factory scans still tripped the lab's jump check when rendered at higher frame density. The checker compares scans on a common position grid so adding frames alone does not lower the penalty for abrupt changes. [Lab scoring](../../scripts/wavetable-lab.py) · [Factory follow-up](../../TODO.md)
- **Look at the scan between its endpoints.** A useful scan can return to its starting sound. The lab checks the largest excursion anywhere along the scan and the largest step between sampled positions. Its duplicate check compares spectral trajectories in both directions. [Scan metrics](../../scripts/wavetable_lib.py) · [Lab scoring](../../scripts/wavetable-lab.py)
- **Listen across the intended pitch range.** The amount of energy in upper harmonics helps flag candidates for review. Actual playback depends on the note and oscillator settings. The lab previews a slow scan at several pitches and as a chord so changes in brightness, level and motion can be compared by ear. [Lab previews](../CONTENT-PACKS.md#the-wavetable-lab)

For a specific factory wavetable, open its folder in the [recipe catalogue](../../script/src/wavetables/). Its knowledge note describes that scan and its usage guide shows how to render it.
