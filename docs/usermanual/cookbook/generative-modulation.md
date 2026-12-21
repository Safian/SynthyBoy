# Generative Modulation

[Cookbook](README.md) · Advanced · [Download the preset](assets/generative-modulation.sbpreset)

Combine a repeating wave with a slowly wandering filter to make a held note evolve.

Start with **PRESET → Init**. Route Osc A to **F1**. Turn Filter 1 on, choose **Analog → 24 dB** and keep **ENV 1** on.

[![Random LFO style and timing controls](../controls/images/rnd.jpg)](../controls/rnd.md)

## Build the sound

1. Choose **Osc A → WAVE → Saw to Square** at **FRAME** 50%. Set **Filter 1** cutoff to 1.4 kHz and resonance to 15. Use **Env 1** attack 100 ms, decay 400 ms, sustain 100% and release 500 ms.
2. On the second LFO tab, choose **RND 1**. Set **STYLE** to **PERLIN**, **SYNC** to **HZ**, **RATE** to 0.37 Hz and mode to **Free-run**.
3. Use **RND 1 → TARGETS → ADD TARGET** to route it to **Filter 1 Cutoff** at **+15% BI**. Hold one note and listen for changes in brightness.
4. Set **LFO 1** to **SINE**, **HZ**, **0.13 Hz**, **Free-run**. Add **Osc 1 Frame** as its target at **+35% BI**. Sustain a note for at least 16 seconds.

## What you should hear

The wavetable motion repeats about every 7.7 seconds. The random cutoff changes colour each pass differently. The pitch stays under your fingers.

Turn the RND 1 route off in **MOD → ALL** to hear the repeating cycle alone. Re-enable it and halve its depth if the random changes dominate.

[Random LFO controls](../controls/rnd.md) · [Modulation](../en/modulation.md)

[Cookbook](README.md) · [User manual](../README.md) · [Next · Macro Performance System](macro-performance-system.md)
