# Your First Bass

[Cookbook](README.md) · Beginner · [Download the preset](assets/first-bass.sbpreset)

Turn a bright saw into a short bass with a clear attack.

Start with **PRESET → Init**. Route Osc A to **F1**. Turn Filter 1 on, choose **Analog → 24 dB** and keep **ENV 1** on.

[![Envelope stages and level controls](../controls/images/env.jpg)](../controls/env.md)

## Build the sound

1. Open **Osc → Osc A**. Tap the sound name, go back to the type list and choose **WAVE → Saw**. Keep **VOICES** at 1. Play MIDI note 36 and listen to the buzz.
2. In **Filter 1**, set **CUTOFF** to 650 Hz and **RESO** to 15. Hold the same note. The low-pass filter takes the edge off the saw.
3. Open **Env 1**. Turn **BEATS** off. Set **ATTACK** to 5 ms, **DECAY** to 300 ms, **SUSTAIN** to -14 dB and **RELEASE** to 90 ms.
4. Play three short notes, then hold the fourth for two beats. Compare how much of each note survives the decay.

## What you should hear

The first part of the note should stand out above a quieter sustained body. Lifting the key leaves only a brief tail.

Raise SUSTAIN to 0 dB as a comparison. The level now stays high even with the same decay time. Return to -14 dB to bring back the accent.

[Envelope stages](../en/envelopes.md) · [Filter controls](../controls/filter.md)

[Cookbook](README.md) · [User manual](../README.md) · [Next · Classic Sub Bass](classic-sub-bass.md)
