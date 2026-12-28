# Compressor

Control peaks or bring out quiet details in selected frequency ranges.

**FX → MAIN → + → Compressor** · [Other racks](../en/fx.md#racks-and-slots)

![FX · Compressor · Main on MPC](../../screens/fx_compressor_main.jpg)

**Numbered controls** · [Main](../controls/fx-compressor-main.md) · [Band](../controls/fx-compressor-bands.md)

## How it works

- **THRESHOLD** sets how much of the sound is held back: turn it up for more compression. **RATIO** sets how firmly, from 1:1 to **Limit** at the top. **MAKEUP** restores the loudness.
- **ATTACK** controls how quickly loud notes are reduced; with MULTIBAND on, **UPWARD** stands in its place. **RELEASE** determines recovery. Both range from 0.1 to 1000 ms. **MIX** blends in the original dynamics.
- **MULTIBAND** splits the sound into low, mid and high bands. **LOW XOVER** and **HIGH XOVER** set the borders. **UPWARD** raises quiet details in each band, which can also bring up background noise. **ALIGN DRY** keeps a partial MIX even at the band edges.
- The **BAND** page trims the band chosen with **BAND**: its **GAIN**, its share of THRESHOLD, RATIO and UPWARD, and **DEADBAND**, the untouched range between the two thresholds.

## What the graph shows

The curve shows the level that comes out for every level that goes in, both in dB, with 0 dB at the top right corner. The diagonal is an unchanged signal. Where the curve runs flatter than the diagonal, loud notes are held back. Where it lies above it, the sound is raised by MAKEUP or UPWARD.

The dot marks the threshold: drag it sideways to set THRESHOLD. With MULTIBAND on there is a curve for each band, and a second dot marks the lower threshold: drag that one to set DEADBAND.

## Try it · Keep a pluck’s attack

1. Loop a phrase with alternating strong and soft notes. Leave **MULTIBAND** off.
2. Set a moderate ratio, around 2:1, and raise THRESHOLD until loud notes settle.
3. Lengthen ATTACK until the initial click returns. Adjust RELEASE so gain recovers before the next note. Match LEVEL to bypass.

**Listen for** — More consistent body across the phrase, with the front of each pluck still distinct.

**Tip** — If a bass note makes the whole chord dip, choose **Multiband** and adjust LOW XOVER.

[All effects](../en/fx.md#the-16-effects) · [EQ](eq.md) · [User manual](../README.md)
