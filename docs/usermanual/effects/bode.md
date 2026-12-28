# Bode

Add a fixed frequency offset for slow beating or metallic echoes.

**FX → MAIN → + → Bode** · [Other racks](../en/fx.md#racks-and-slots)

![FX · Bode · Shift on MPC](../../screens/fx_bode_shift.jpg)

**Numbered controls** · [Shift](../controls/fx-bode-shift.md) · [Delay](../controls/fx-bode-delay.md)

## How it works

- **SHIFT** moves the sound up or down by a share of **RANGE** (0.1 to 5000 Hz). Every partial moves by the same number of hertz, so larger offsets change harmonic relationships. One band moves up and one down: **BANDS** balances them at the output and **BALANCE** in the feedback.
- **FEEDBACK** sends the shifted result around again. **DELAY** is free, or a note value with **SYNC**. **BLUR** smears the repeats.
- **MONO IN** combines the channels before processing. **WIDTH** spreads the two bands to the sides and **SWAP** exchanges the sides. **RETRIG** restarts the shifting oscillator. Use **MIX** and **LEVEL** to balance the result.

## Try it · Turn a bell into a moving texture

1. Start with FEEDBACK down. Choose a narrow RANGE, a small nonzero SHIFT and a mix near halfway.
2. Play a sustained note and increase SHIFT until the beating becomes obvious.
3. Try a synced eighth-note delay and gradually add FEEDBACK. Leave space between notes.

**Listen for** — Each pass through the feedback path shifts the sound again. Repeats drift away from the original tuning.

**Tip** — If the bass loses its pitch centre, process the upper band only.

[All effects](../en/fx.md#the-16-effects) · [Splitter L/H](splitter-lh.md) · [User manual](../README.md)
