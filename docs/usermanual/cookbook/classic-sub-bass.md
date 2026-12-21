# Classic Sub Bass

[Cookbook](README.md) · Beginner · [Download the preset](assets/classic-sub-bass.sbpreset)

Make a steady low fundamental that follows the bottom note of a chord.

Start with **PRESET → Init**. Route Osc A to **F1**. Turn Filter 1 on, choose **Analog → 24 dB** and keep **ENV 1** on.

[![SUB waveform and oscillator MONO switch](../controls/images/sub.jpg)](../controls/sub.md)

## Build the sound

1. Choose **Osc A → SUB → Sine**. Keep **OCT** at 0. Leave the other oscillators silent.
2. Turn on **MONO** on the SUB page. This selects the lowest held note for this oscillator.
3. In **Env 1**, use **ATTACK** 10 ms, **DECAY** 250 ms, **SUSTAIN** 100% and **RELEASE** 80 ms.
4. Play A at MIDI note 45, then add the A an octave below it (33). Lift the lower key while holding the higher one.

## What you should hear

The pitch moves to the lower A, then back up. You should hear a single rounded tone without the buzz of a saw.

If the low note disappears on small speakers, compare one octave higher at the same volume. Try Triangle for more audible upper harmonics.

[SUB controls](../controls/sub.md) · [Voice settings](../en/master-and-voice.md)

[Cookbook](README.md) · [User manual](../README.md) · [Next · Super Saw Lead](super-saw-lead.md)
