# Vocal Chops

[Cookbook](README.md) · Intermediate · [Download the preset](assets/vocal-chops.sbpreset)

Isolate a vowel from a five-second vocal and turn it into a playable stab.

Start with **PRESET → Init**. Route Osc A to **F1**. Turn Filter 1 on, choose **Analog → 24 dB** and keep **ENV 1** on. You’ll need the [factory samples](../factory-content.md#factory-samples).

[![Sample region limits and edge fade](../controls/images/osc-sample-region.jpg)](../controls/osc-sample-region.md)

## Build the sound

1. Choose **Osc A → SAMPLE**. In **PLUGIN CONTENT**, load the factory file **voice_sweep_aeiou.wav**. Hold a note long enough to hear the changing vowels.
2. Open **SLICE** and set **SLICES** to **OFF**. Tap **REGION** in the header and choose **LOOP → ONE-SHOT**. Set the region **START** to 0% and **END** to 20%. Set **FADE** to 4 ms to soften the cut edges.
3. Set **Env 1** to 5 ms attack, 300 ms decay, 0 dB sustain and 40 ms release. Play short notes around MIDI 48, then hold one for longer than a second.
4. For a different vowel, move END to 60% first and then START to 40%. Fine-tune the edges by ear. Return START to 0% before resetting END to 20%.

## What you should hear

Each note should begin with the same short vowel instead of playing through the entire phrase. The region settings leave the original WAV intact.

For a rhythmic alternative, load **drum_loop_120bpm.wav**, open **SLICE**, choose **SLICES → AUTO** and **PLAY → ONE SLICE**, and adjust THRESHOLD until individual hits separate.

[Sample region](../controls/osc-sample-region.md) · [Slice controls](../controls/osc-sample-slice.md)

[Cookbook](README.md) · [User manual](../README.md) · [Next · Granular Atmosphere](granular-atmosphere.md)
