# Neuro Bass

[Cookbook](README.md) · Advanced · [Download the preset](assets/neuro-bass.sbpreset)

Move wavetable shape and filter brightness together, then roughen the peaks.

Start with **PRESET → Init**. Route Osc A to **F1**. Turn Filter 1 on, choose **Analog → 24 dB** and keep **ENV 1** on.

[![Mod matrix routes and polarity](../controls/images/mod.jpg)](../controls/mod.md)

## Build the sound

1. Set the project to **174 BPM**. Choose **Osc A → WAVE → Saw to Square**. Set **FRAME** to 20%, **VOICES** to 3 and **DETUNE** to 14%.
2. In **Filter 1**, set **CUTOFF** to 450 Hz and **RESO** to 25. Set **LFO 1** to **TRI**, **BPM**, **1/8** and **Retrigger**.
3. Use **LFO 1 → TARGETS → ADD TARGET** twice. Set **Filter 1 Cutoff** to **+30% UNI** and **Osc 1 Frame** to **+55% UNI**. Play one low note and switch the frame route off and back on to hear its contribution.
4. In **FX → MAIN**, tap **+ → Distortion**. Choose **Soft clip**. Begin with **LEVEL** at −4 dB, then set **MIX** to 35% and **DRIVE** to +8 dB. Compare at matched listening levels.

## What you should hear

Each sweep changes the character of the wave as well as its brightness. The peaks should sound grittier with Distortion on.

If the bass loses its centre, try less detune first. To make alternate phrases contrast, change the LFO division to 1/16 for the final beat of every second bar.

[Mod matrix](../en/mod-matrix.md) · [Distortion](../controls/fx.md)

[Cookbook](README.md) · [User manual](../README.md) · [Next · Multiband Distortion](multiband-distortion.md)
