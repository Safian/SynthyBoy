# Delay

Add timed echoes or bounce a phrase between channels.

**FX → MAIN → + → Delay** · [Other racks](../en/fx.md#racks-and-slots)

![FX · Delay · Main on MPC](../../screens/fx_delay_main.jpg)

**Numbered controls** · [Main](../controls/fx-delay-main.md) · [Output](../controls/fx-delay-output.md)

## How it works

- **STYLE** routes repeats as Mono, Stereo, Ping pong, Mid ping pong or Tap→Delay. Only styles with two times show both left and right controls.
- **SYNC** ties **TIME L/R** to the tempo: note lengths from 4 bars to 1/64, each also dotted (**1/8D**) and as a triplet (**1/8T**). Off, they run from 1 to 501 ms.
- **FEEDBACK** recirculates repeats. Each pass goes through a band filter: **CUTOFF** sets its centre and **BANDWIDTH** its width. A narrow band thins the repeats out. **MIX** sets their balance against the original.
- **OUTPUT** multiplies the left and right times by 0.5 to 1.5 (**OFFSET L/R**). It also has **LEVEL** and **HQ** for higher-quality processing.

## What the graph shows

One row for the left channel (**L**) and one for the right (**R**). Each dot is an echo of a single click: left to right is time, a smaller and fainter dot is a quieter echo. The STYLE shows in the way the dots alternate between the rows. MIX and the band filter of the repeats are not in the picture.

Drag along a row to set its time while the effect runs free.

## Try it · Offbeat repeats at 174 BPM

1. Play short notes on the beat. Select Ping pong and turn SYNC on.
2. Set TIME L and TIME R to 1/8. Start with low FEEDBACK and MIX near 20%.
3. Leave a gap after two notes. Add a little FEEDBACK if the echo stops too soon.

**Listen for** — The first eighth-note repeat falls roughly 172 ms after the note. Further echoes move across the stereo field.

**Tip** — Try dotted eighths (1/8D) for a three-sixteenth rhythm. Leave space in the phrase before increasing feedback.

[All effects](../en/fx.md#the-16-effects) · [Reverb](reverb.md) · [User manual](../README.md)
