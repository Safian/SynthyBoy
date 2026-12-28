# 08 · Effects and splitters

Open **FX** to process the main sound or a separate bus. [Choose an effect by ear](#the-16-effects) or [set up a band rack](#fx-lists-and-band-navigation).

## Racks and slots

![FX rack on MPC](../../screens/fx_rack.jpg)

[Rack controls](../controls/fx-rack.md) · [Three-band layout](../controls/fx-splitter.md)

- **MAIN** receives sources routed to Effects and filters routed to Effects only. On the [Mixer](mixer.md), check the MAIN **FX** switch. A source sent directly to the output skips this chain.
- **BUS 1** and **BUS 2** receive the **B1** and **B2** sends from source and filter strips. Set each return to Main, Direct or the other bus.
- These three racks share **24 ordinary effect slots**. You can use the same type more than once. The three splitters have seven band racks between them. Effects in a band use the same 24 slots.

**Try a parallel echo.** Route Osc A to Filter 1 and Filter 1 to Effects only. Put [Delay](../effects/delay.md) on BUS 1 with MIX fully wet and low feedback. Route the bus to Main. Slowly raise B1 on Filter 1. The original note stays in place as echoes come up behind it.

## Effect pages

Tap a card in the chain to edit it. Large effects have tabs such as MAIN, TONE and MOD. Q-Link groups can span tabs. When you sync an effect, its RATE, DELAY, TIME or PRE-DELAY dial shows note values. [See the Distortion screen](../controls/fx.md).

- Tap **power** to compare the sound with and without processing. While bypassed, an effect keeps its settings and modulation routes. Its controls and Q-Links are disabled.
- Use the **arrows** to change the order. Try [Distortion](../effects/distortion.md) before and after Delay to hear how the repeats change. For chains longer than eight cards, select an outer card to scroll.
- Use **trash** to remove an effect. Deleting a pool effect also removes its [modulation routes](modulation.md).
- EQ, Compressor, Delay, FX Filter and Distortion have a graph that you can drag. It is drawn from the settings, not from the sound; Distortion also shows the live input level. The page of the effect says what its graph shows. Splitters show a row for each band.

## FX lists and band navigation

1. **Add** — Choose MAIN, BUS 1 or BUS 2 and tap **+**. Page through the list and tap a type to append it. When all slots are occupied, an unused splitter may still be available.
2. **Move** — Select a card, open **RACK** and choose a destination. Moving keeps settings and modulation. Effects can move into the bands of a splitter too, splitters between the three top-level racks.
3. **Edit a band** — Tap **+** in the row of a band to choose an effect, a band tile to open its chain, or an effect to open its controls. Tap **< SPLITTER** to return.

## Device limits

If a card shows **CPU LIMIT - BYPASSED**, the device skipped that effect. Try moving it earlier or bypassing another effect. See [Key 61 effect limits](../quality-and-devices.md#heavy-effects-on-gen-1-mpc-key-61).

## The 16 effects

Select a name for a walkthrough. The links underneath open numbered controls.

**[Chorus](../effects/chorus.md)** — Thicken a single sound with gently moving copies.\
[Controls](../controls/fx-chorus.md)

**[Compressor](../effects/compressor.md)** — Control peaks or bring out quiet details in selected frequency ranges.\
[Main](../controls/fx-compressor-main.md) · [Band](../controls/fx-compressor-bands.md)

**[Delay](../effects/delay.md)** — Add timed echoes or bounce a phrase between channels.\
[Main](../controls/fx-delay-main.md) · [Output](../controls/fx-delay-output.md)

**[Distortion](../effects/distortion.md)** — Add harmonics with clipping, folding or signal reduction.\
[Main](../controls/fx.md) · [Filter](../controls/fx-distortion-filter.md)

**[EQ](../effects/eq.md)** — Shape bass, midrange and treble with an optional fourth band.\
[Main](../controls/fx-eq-main.md) · [Tone](../controls/fx-eq-tone.md) · [Mid 2](../controls/fx-eq-mid-2.md)

**[FX Filter](../effects/fx-filter.md)** — Sweep the combined sound at a chosen point in an effect rack.\
[Main](../controls/fx-fx-filter-main.md) · [Formant](../controls/fx-fx-filter-formant.md) · [Shape](../controls/fx-fx-filter-shape.md)

**[Flanger](../effects/flanger.md)** — Sweep a metallic comb of peaks and dips through a bright sound.\
[Controls](../controls/fx-flanger.md)

**[Phaser](../effects/phaser.md)** — Move a series of hollow-sounding notches through a chord.\
[Controls](../controls/fx-phaser.md)

**[Reverb](../effects/reverb.md)** — Place a sound in a simulated space with a controllable tail.\
[Main](../controls/fx-reverb-main.md) · [Mod](../controls/fx-reverb-mod.md)

**[Hyper/Dimension](../effects/hyper-dimension.md)** — Build a detuned ensemble and widen its stereo image.\
[Controls](../controls/fx-hyper-dimension.md)

**[Utility](../effects/utility.md)** — Set width, centre low frequencies and correct channel polarity.\
[Controls](../controls/fx-utility.md)

**[Bode](../effects/bode.md)** — Add a fixed frequency offset for slow beating or metallic echoes.\
[Shift](../controls/fx-bode-shift.md) · [Delay](../controls/fx-bode-delay.md)

**[Convolve](../effects/convolve.md)** — Apply a cabinet, plate or room sound using an impulse response.\
[Main](../controls/fx-convolve-main.md) · [Tail](../controls/fx-convolve-tail.md)

**[Splitter L/H](../effects/splitter-lh.md)** — Separate the low end from the upper harmonics at one crossover.\
[Controls](../controls/fx-splitter-l-h.md)

**[Splitter L/M/H](../effects/splitter-lmh.md)** — Process lows, mids and highs independently using two crossovers.\
[Controls](../controls/fx-splitter.md)

**[Splitter M/S](../effects/splitter-ms.md)** — Process the stereo centre separately from differences between channels.\
[Controls](../controls/fx-splitter-m-s.md)

[Mixer](mixer.md) · [Modulation](modulation.md) · [User manual](../README.md)
