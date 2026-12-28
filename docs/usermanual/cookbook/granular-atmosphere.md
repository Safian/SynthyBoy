# Granular Atmosphere

[Cookbook](README.md) · Intermediate · [Download the preset](assets/granular-atmosphere.sbpreset)

Sustain one chord from a recording and move between harmonies by hand.

Start with **PRESET → Init**. Route Osc A to **F1**. Turn Filter 1 on, choose **Analog → 24 dB** and keep **ENV 1** on. You’ll need the [factory samples](../factory-content.md#factory-samples).

[![Grain density, length and manual position controls](../controls/images/osc-grain-engine.jpg)](../controls/osc-grain-engine.md)

## Build the sound

1. Choose **Osc A → GRAIN**. Load **chord_pad_sections.wav** from **PLUGIN CONTENT**. Use one unison voice.
2. Open **GRAIN**. Under DENSITY select **GRAINS** and set the **GRAINS** dial to 4. Under LENGTH choose **FREE**. Turn **PLAY HEAD → MANUAL** on.
3. Return to the main oscillator. Set **LENGTH** to 120 ms, **SCAN** to 12%, **PAN RAND** to 30% and **PITCH** randomness to 0 semitones.
4. Use **Env 1** attack 600 ms, decay 400 ms, sustain 0 dB and release 1,200 ms. Hold middle C. Move SCAN slowly from 12% to 37%, 62% and 87%, then back to 12%.

## What you should hear

Small overlapping pieces form a sustained chord. At the original pitch, the four positions sample Cmaj7, Am7, Fmaj7 and G6. Listen for the change in harmony without striking another key.

If the texture crackles on a busy project, use two overlapping grains and play a single note. The recording already contains a chord.

[Grain cloud](../controls/osc-grain-engine.md) · [Granular oscillator](../controls/osc-grain-root.md)

[Cookbook](README.md) · [User manual](../README.md) · [Next · Neuro Bass](neuro-bass.md)
