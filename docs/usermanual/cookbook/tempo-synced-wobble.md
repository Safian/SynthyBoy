# Tempo-Synced Wobble

[Cookbook](README.md) · Intermediate · [Download the preset](assets/tempo-synced-wobble.sbpreset)

Make a filter open twice per beat, then double the rate.

Start with **PRESET → Init**. Route Osc A to **F1**. Turn Filter 1 on, choose **Analog → 24 dB** and keep **ENV 1** on.

[![LFO timing, waveform and target controls](../controls/images/lfo.jpg)](../controls/lfo.md)

## Build the sound

1. Set the MPC project to **174 BPM**. Choose **Osc A → WAVE → Saw**, one voice. Set **Filter 1** cutoff to 350 Hz and resonance to 25.
2. Open **LFO 1**. Choose **TRI**, **TIMING → BPM**, **DIVISION → 1/8** and **MODE → Retrigger**. Leave DELAY and FADE IN at zero.
3. Tap **TARGETS → ADD TARGET → Filter 1 → Filter 1 Cutoff**. Set depth to **+30%**, choose **UNI** and keep the route on.
4. Start playback and hold a low note for a bar of 4/4. Try **1/16** for the next bar, then return to **1/8**.

## What you should hear

The brightness should rise and fall eight times in the first bar, then sixteen in the next. At 174 BPM each eighth-note cycle takes about 172 ms.

If the sweep is missing, check **MOD → ALL** for the active cutoff route and confirm Osc A feeds F1. To make each note start at a different point in the cycle, try Free-run.

[LFO controls](../controls/lfo.md) · [Making a route](../en/modulation.md)

[Cookbook](README.md) · [User manual](../README.md) · [Next · Vocal Chops](vocal-chops.md)
