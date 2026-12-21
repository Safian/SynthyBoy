# Bode

Add a fixed frequency offset for slow beating or metallic echoes.

**FX → MAIN → + → Bode** · [Other racks](../en/fx.md#racks-and-slots)

![FX · Bode · Shift on MPC](../../screens/fx_bode_shift.jpg)

**Numbered controls** · [Shift](../controls/fx-bode-shift.md) · [Delay](../controls/fx-bode-delay.md)

## How it works

- **RANGE** sets the span of **SHIFT**. Every partial moves by the same number of hertz, so larger offsets change harmonic relationships. **DIRECTION** and **BALANCE** control the shifted branches.
- **FEEDBACK** sends the shifted result around again. Choose free **DELAY** or a synced **DIVISION**. **BLUR** softens the effect.
- **MONO IN** combines the channels before processing. **WIDTH** controls stereo spread. **RETRIG** restarts the shifting oscillator. Use **MIX** and **LEVEL** to balance the result.

## Try it · Turn a bell into a moving texture

1. Start with FEEDBACK down. Choose a narrow RANGE, a small nonzero SHIFT and a mix near halfway.
2. Play a sustained note and increase SHIFT until the beating becomes obvious.
3. Try a synced eighth-note delay and gradually add FEEDBACK. Leave space between notes.

**Listen for** — Each pass through the feedback path shifts the sound again. Repeats drift away from the original tuning.

**Tip** — If the bass loses its pitch centre, process the upper band only.

[All effects](../en/fx.md#the-16-effects) · [Splitter L/H](splitter-lh.md) · [User manual](../README.md)
