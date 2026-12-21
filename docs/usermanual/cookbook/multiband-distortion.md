# Multiband Distortion

[Cookbook](README.md) · Advanced · [Download the preset](assets/multiband-distortion.sbpreset)

Distort the middle of a bass while keeping the low band clean.

Start with **PRESET → Init**. Route Osc A to **F1**. Turn Filter 1 on, choose **Analog → 24 dB** and keep **ENV 1** on.

[![Three-band splitter, crossover controls and band lanes](../controls/images/fx-splitter.jpg)](../controls/fx-splitter.md)

## Build the sound

1. Choose **Osc A → WAVE → Saw**, one voice. Set **Filter 1** cutoff to 9 kHz. Make sure the F1 strip in **Mix** feeds **Effects only**.
2. In **FX → MAIN**, tap **+ → Splitter L/M/H**. On the Split page set **LOW SPLIT** to 160 Hz and **HIGH SPLIT** to 2.5 kHz.
3. Open the **Mid** lane. Check the header shows the middle band before using **+ → Distortion**. Leave Low and High empty.
4. Choose **Soft clip**. Set **LEVEL** to −6 dB, **MIX** to 50% and **DRIVE** to +12 dB. Toggle the Distortion power switch as you repeat a low bass line.

## What you should hear

The midrange should develop a rasp while the low fundamental stays out of the distortion input. Compare at similar output levels so louder does not automatically seem better.

If Distortion is missing from the band list, check the other bands for the fixed module. A regular MAIN rack slot cannot be dragged into a splitter band.

[Band navigation](../en/fx.md) · [Splitter controls](../controls/fx-splitter.md)

[Cookbook](README.md) · [User manual](../README.md) · [Next · Spectral Sound Design](spectral-sound-design.md)
