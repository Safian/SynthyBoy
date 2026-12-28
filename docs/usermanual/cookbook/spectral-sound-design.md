# Spectral Sound Design

[Cookbook](README.md) · Advanced · [Download the preset](assets/spectral-sound-design.sbpreset)

Hold one vowel in place and isolate the frequencies that give it its character.

Start with **PRESET → Init**. Route Osc A to **F1**. Turn Filter 1 on, choose **Analog → 24 dB** and keep **ENV 1** on. You’ll need the [factory samples](../factory-content.md#factory-samples).

[![Spectral band edges and filter mix](../controls/images/osc-spectral.jpg)](../controls/osc-spectral.md)

## Build the sound

1. Choose **Osc A → SPEC** and load **voice_sweep_aeiou.wav** from **PLUGIN CONTENT**. Wait for the spectrum to appear.
2. Open **SPECTRAL** and turn **PLAY HEAD → MANUAL** on. Return to the oscillator, set **POSITION** to 50% and hold a note around MIDI 48.
3. Open **SPECTRAL** again. Leave **FILTER TABLE → WAVETABLE** off. Set **BAND → LOW** to 300 Hz and **HIGH** to 3.5 kHz.
4. Compare with LOW at 20 Hz and HIGH at 20 kHz. Restore the narrower band, then sweep POSITION between 10% and 90% and return to 50%.

## What you should hear

At a fixed position, the vowel should sustain in place. The narrower band removes bass and high air. Sweeping the position changes the vowel colour without changing the played note.

If the sound vanishes, widen the band before turning up the volume. On Key 61, move the position slowly to hear the individual changes.

[Spectral page](../controls/osc-spectral.md) · [Spectral oscillator](../controls/osc-spectral-root.md)

[Cookbook](README.md) · [User manual](../README.md) · [Next · Generative Modulation](generative-modulation.md)
