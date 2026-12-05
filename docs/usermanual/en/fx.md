# FX: effects, racks and splitters

Block and row names are checked against `shell-mpc/ui/fx_layout.h`; ranges, defaults and choice lists against `core/src/param_table.cpp`; device limits against `core/include/synthyboy/quality.h`.

## Racks and slots

<!-- numbered-control-links -->

**Control reference** · [FX rack](../controls/fx-rack.md) · [FX · Splitter L/M/H](../controls/fx-splitter.md)

<!-- /numbered-control-links -->

There are **ten racks**: **MAIN**, **BUS 1**, **BUS 2** and seven band racks inside the splitters. The engine has **16 effect slots** shared by all racks, so you can add up to 16 effects in any mix; the chain bar adds an effect only while a slot is free.

- **MAIN** processes the sound from the filters and the Mixer's "Effects only" routes.
- **BUS 1** and **BUS 2** are side paths fed by the B1 and B2 sends of the Mixer strips (see [Mixer](mixer.md)). Each has its own chain and goes to the destination set on its strip (Main, Direct, or the other bus).

**The chain bar** (top of the page) shows the effects in processing order as cards: the effect's name, its power switch and a tag with the rack (MAIN, B1, B2 or a band). Tap a card to select it, tap its power switch to turn it on or off, and drag it sideways to reorder. **+ ADD** adds an effect at the first free place. When the chain is empty, the page shows the gallery of the 16 effects; a tap on one adds it to the end of the Main rack.

**Splitters and band racks.** A splitter (L/H, L/M/H or M/S) divides the sound into bands, and each band has its own chain. On the splitter page, one lane per band shows a tile (the band's name and range, its effect count, BYPASS or SPLITTER OFF) and the band's cards. A tap on a card, the tile or + ADD opens the band; a BACK card returns one level, and the title shows the path, for example "MAIN CHAIN > SPLITTER L/M/H > MID BAND". An effect lives in one place at a time, so a type already in the chain or another band is not offered.

## Effect pages

<!-- numbered-control-links -->

**Control reference** · [FX Distortion](../controls/fx.md)

<!-- /numbered-control-links -->

Every effect has one table page, laid out in rows of four cells, with one row per block and one Q group per row (see [Controls](controls.md)). The header holds the power switch, the place and name, the **RACK** stepper, a **PAGE n / m** stepper if the effect needs more rows than fit, and **REMOVE**.

- A knob shows the parameter's name and value; whole numbers are number fields; switches are LED switches; short lists show all their choices as an LED list, and longer lists are steppers with a popup.
- A control that does not apply in the current state shares its cell with the one that does (for example RATE or DIVISION, switched by SYNC), or is hidden and the rows close up. To confirm on the device: the exact hide and dim rules per effect.

## Device limits

The **MPC XL** runs all 16 effects without a chain budget. The **MPC Key 61** (and other Gen 1 models) also enables all 16 effects, limited to about 35 percent of its FX processing budget in chain order; effects beyond the budget are bypassed while keeping their settings in the preset. **Reverb, Flanger, Hyper/Dimension, Bode, and Convolve** are still under performance testing on Gen 1 hardware. See [Quality and devices](../quality-and-devices.md).

## The 16 effects

<!-- numbered-control-links -->

**Control reference** · [FX · Chorus](../controls/fx-chorus.md) · [FX · Compressor · Main](../controls/fx-compressor-main.md) · [FX · Compressor · Bands](../controls/fx-compressor-bands.md) · [FX · Compressor · Upward](../controls/fx-compressor-upward.md) · [FX · Delay · Main](../controls/fx-delay-main.md) · [FX · Delay · Output](../controls/fx-delay-output.md) · [FX · Distortion · Filter enabled](../controls/fx-distortion-filter.md) · [FX · EQ · Main](../controls/fx-eq-main.md) · [FX · EQ · Tone](../controls/fx-eq-tone.md) · [FX · EQ · Mid 2](../controls/fx-eq-mid-2.md) · [FX · FX Filter · Main](../controls/fx-fx-filter-main.md) · [FX · FX Filter · Shape](../controls/fx-fx-filter-shape.md) · [FX · Flanger](../controls/fx-flanger.md) · [FX · Phaser](../controls/fx-phaser.md) · [FX · Reverb · Main](../controls/fx-reverb-main.md) · [FX · Reverb · Tone](../controls/fx-reverb-tone.md) · [FX · Reverb · Mod](../controls/fx-reverb-mod.md) · [FX · Hyper/Dimension](../controls/fx-hyper-dimension.md) · [FX · Utility](../controls/fx-utility.md) · [FX · Bode · Shift](../controls/fx-bode-shift.md) · [FX · Bode · Delay](../controls/fx-bode-delay.md) · [FX · Convolve · Main](../controls/fx-convolve-main.md) · [FX · Convolve · Tail](../controls/fx-convolve-tail.md) · [FX · Splitter L/H](../controls/fx-splitter-l-h.md) · [FX · Splitter L/M/H · Bypass](../controls/fx-splitter-bypass.md) · [FX · Splitter M/S](../controls/fx-splitter-m-s.md)

<!-- /numbered-control-links -->

Block names are as shown on the screen.

1. **Chorus** thickens the sound with delayed copies whose delay is moved by a slow modulation. Blocks: MODULATION (RATE 0.02 .. 8 Hz, or DIVISION with SYNC; DEPTH; FEEDBACK -95 .. +95), VOICES & MIX (VOICES 1 .. 4, DELAY 1 and DELAY 2 1 .. 20 ms, MIX), FILTER & OUT (CUTOFF, SPREAD, LEVEL).
2. **Compressor** evens out loud and quiet parts. Modes: Compress, Limit and Peak. Bands: Multiband, Low band, High band or Single band. Blocks: COMPRESSOR (MIX, ATTACK, RELEASE, BANDS); BAND (a band selector, then MODE, THRESH, RATIO, LEVEL of that band); GAINS & XOVER (the gains and the crossover frequencies); UPWARD (the low and mid thresholds and ratios). LIMITER LATENCY COMP is shown in Limit mode.
3. **Delay** repeats the sound as echoes. Blocks: TIME (SYNC: Free (Hz), Tempo, Tempo dotted, Tempo triplet; TIME or DIVISION; a second time only for the styles that use two times; STYLE: Mono, Stereo, Ping pong, Mid ping pong, Tap->Delay); FEEDBACK & MIX (FEEDBACK, CUTOFF, SPREAD, MIX); OUTPUT (OFFSET L, OFFSET R, LEVEL, HQ = high quality).
4. **Distortion** adds harmonics by clipping, folding or reducing the signal. Blocks: DISTORTION (TYPE, DRIVE -30 .. +30 dB, MIX, LEVEL); FILTER (FILTER ORDER: None, Pre, Post; CUTOFF, RESONANCE, and BLEND while the filter is on); TRACK (the key tracking of the filter).
5. **EQ** is a tone control with three bands and an optional second middle band. Blocks: LOW & MID (the low band's MODE, CUTOFF and GAIN -24 .. +24 dB, and the mid band); HIGH & OUT (the high band and LEVEL); RESONANCE; MID 2 (Off, Peak, Notch). **BAND SHAPE** chooses State variable or Biquad, the two ways the bands are calculated.
6. **FX Filter** is a filter on the whole signal, with the same models as the voice filters. Blocks: FILTER (MODEL, STYLE, CUTOFF, RESONANCE); DRIVE & SHAPE (DRIVE, MIX, BLEND, KEY TRACK); OUTPUT (PAN, LEVEL, VAR, CLEAN); FORMANT (X, Y, RESONANCE, SPREAD and TRANSPOSE with the formant model).
7. **Flanger** sweeps a very short delay with feedback. Blocks: MODULATION (RATE 0.04 .. 4 Hz or DIVISION, SYNC, DEPTH, CENTER 20 .. 16000 Hz); FEEDBACK & OUT (FEEDBACK -100 .. +100, PHASE, MIX, LEVEL).
8. **Phaser** sweeps notches through the sound. Blocks: MODULATION (RATE 0.04 .. 4 Hz or DIVISION, SYNC, DEPTH, CENTER); FEEDBACK & OUT (FEEDBACK, PHASE, MIX, LEVEL); SWEEP (DEPTH 2, BLEND).
9. **Reverb** adds the space of a room or hall. Its table page has four rows: REVERB (MIX, SIZE, DECAY 20 .. 30000 ms, PRE-DELAY, and the ALGORITHM choice: Dense, Plate, Hall, Vintage, Nitrous, Basin); MIX & SPACE; INPUT & LOW; DIFFUSION & MOD. ROOM is shown only in Nitrous, FEEDBACK only in Nitrous and Basin. **FORCE ON** (in the tone panel) exempts the reverb from the Gen 1 35% FX budget; it is stored with the preset and costs processing power. To confirm on the device: which of the diffusion and damping controls each algorithm shows.
10. **Hyper/Dimension.** Hyper thickens the sound with detuned copies (RATE 0.05 .. 10 Hz, UNISON 0 .. 7). Dimension widens the stereo picture. Blocks: HYPER (RATE, UNISON, DETUNE, RETRIGGER); DIMENSION (DIM SIZE, DIM MIX, HYPER MIX, LEVEL).
11. **Utility** holds the housekeeping: polarity, stereo width, pan and filters. Blocks: STEREO & FILTERS (WIDTH 0 .. 200 percent, the low and high filters HPF and LPF, MONO BASS with its FREQUENCY 20 .. 500 Hz); MONO & MIX; POLARITY (L, R).
12. **Bode** shifts all frequencies of the sound by a fixed amount, a frequency shifter, with delay and feedback. Blocks: SHIFT (SHIFT, RANGE, DIRECTION, BALANCE); FEEDBACK & MIX; DELAY (DELAY or DIVISION, SYNC); STEREO (WIDTH, MONO INPUT, RETRIGGER).
13. **Convolve** gives the sound the character of a recorded space by convolving it with an impulse response. Blocks: IMPULSE (IR: None or Preset IR; SIZE; TONE; PRE-DELAY); ENVELOPE (ATTACK, DECAY, MIX, SCALING); TAIL (SYNC, MIN PHASE, DAMP, IR GAIN); OUTPUT (LEVEL). **SCALING** is Relative (size and decay relative to the impulse) or Seconds (absolute times).
14. **Splitter L/H**, 15. **Splitter L/M/H**, 16. **Splitter M/S** divide the sound into bands. L/H has SPLIT FREQUENCY and a bypass switch per band; L/M/H has LOW and HIGH SPLIT and the bypass switches of its three bands; M/S splits into the middle (what both channels share) and the sides, with its own bypass and LEVEL.

To confirm on the device: the display of each effect (the EQ and compressor curves, the delay taps, the FX filter response, the distortion transfer curve), and whether the curves are drawn from the settings or from the sound.
