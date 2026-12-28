# Signal flow

**Where does the sound go?** Follow the solid turquoise arrows. **What makes a control move?** Follow the dashed orange arrows. This example sends a filtered sound to the main rack and a separate effects bus.

![Oscillators and noise feed the mixer and filters. A bus return and the filtered signal meet at Main FX before Master. A modulation route changes a filter parameter.](diagrams/audio.svg)

[Open the audio diagram](diagrams/audio.svg) · [Sources](en/oscillators.md) · [Mixer](en/mixer.md) · [Filters](en/filters.md) · [Effects](en/fx.md) · [Master](en/master-and-voice.md)

When you open either SVG directly in a browser, each block links to its chapter. In an image preview, use the links below the diagram.

## Trace a note

While it is switched on, the [arpeggiator or step sequencer](en/arp-seq.md) turns the keys you hold into the notes that start here. Keys outside **KEYS LOW** and **HIGH** go straight to the sound.

1. **Generate sound.** Oscillators A–D can each play a wavetable, multisample, sample, granular sound, spectrum or Sub waveform. Noise has its own strip.
2. **Choose a path.** On **Mix**, set A to **Filter 1**. On **Filter**, enable F1 and select **Parallel**. Lower the cutoff of a low-pass filter to soften a bright note.
3. **Add a second path.** Set F1 to **Effects only** and send part of F1 to BUS 1 with **B1**. Set BUS 1 to **Main**. Try the [delay send](en/mixer.md#try-a-delay-send) to hear both paths.
4. **Process the mix.** The main rack receives the filtered sound and the bus return. Add a splitter inside a rack to process low and high frequencies or mid and side separately. The bands recombine in the rack.
5. **Set the output.** Use MAIN level to trim the whole sound. Check the MPC track meter as well.

## Take a shortcut

| Goal | Mixer setting |
| --- | --- |
| Skip the filters and keep the main effects | Set the source destination to **Effects**. |
| Bypass the main effects | Choose **Direct Out**. The signal still follows master volume. |
| Hear only a bus return | Choose **None** on the sending strip. Raise B1 or B2 and check the bus destination. |
| Keep bright repeats while closing the filter | Send from the source strip instead of F1. The source send taps the signal before filtering. |

**Tip** — B1 and B2 work independently of the destination. If you hear effects after choosing Direct Out, lower both sends on that strip and let the tails fade.

## Move two controls together

![LFO 1 drives Macro 1, which raises Filter 1 cutoff and Osc A level at different depths.](diagrams/modulation.svg)

[Open the modulation diagram](diagrams/modulation.svg) · [LFOs](en/lfos.md) · [Macros](en/play-and-macros.md#macros) · [Mod matrix](en/mod-matrix.md) · [Making a route](en/modulation.md#making-a-route)

Start with a bright sustained sound on A through a low-pass Filter 1. Set cutoff near 600 Hz and A level near 40% so both controls have room to move.

1. On **Play → Macros**, set Macro 1 to zero. Add **Filter 1 Cutoff** at **+35% UNI** and **Osc A Level** at **+15% UNI** as its targets.
2. Turn Macro 1 up slowly. The sound should brighten and get a little louder. Return it to zero.
3. Set **LFO 1** to a sine wave at 1 Hz. Open **TARGETS → ADD TARGET** and select **Macros → Macro 1** at **+50% UNI**.
4. Hold a note. You should hear a pulse once per second. Turn the LFO route off in **MOD** to return to manual control.

This uses three modulation slots. The audio still follows the mixer destinations you chose.

[User manual](README.md) · [Oscillators and noise](en/oscillators.md)
