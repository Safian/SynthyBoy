# Distortion

Add harmonics with clipping, folding or signal reduction.

**FX → MAIN → + → Distortion** · [Other racks](../en/fx.md#racks-and-slots)

![FX Distortion on MPC](../../screens/fx.jpg)

**Numbered controls** · [Main](../controls/fx.md) · [Filter](../controls/fx-distortion-filter.md)

## How it works

- **TYPE** sets how peaks are reshaped. **DRIVE** pushes the signal into it, from 0 to 100%. **Overdrive** adds **STAGES**, which puts up to 16 equal stages in a row. Watch the live input indication as you play.
- **FILTER ORDER** places the internal filter before or after processing. None hides **CUTOFF**, **RESO**, **BLEND** and **KEY TRACK**.
- **MIX** brings the dry sound back into the processed tone. **LEVEL** adjusts the final output.

## What the graph shows

The curve shows what comes out for every level that goes in. Left to right is the input, bottom to top is the output, with silence in the middle. The dashed diagonal is an unchanged signal: the further the curve bends away from it, the stronger the distortion. A flat end means clipping, a wave means folding.

While you play, two dots mark how far the sound currently reaches into the curve. The filter is not in the picture. Drag up or down to set DRIVE.

## Try it · Give a bass more presence

1. Start with a low sustained note and reduce monitoring volume. Leave FILTER ORDER at None.
2. Raise DRIVE from 0 to about 25% and blend from dry toward half wet. Lower LEVEL to match the bypassed note.
3. Choose Post and sweep CUTOFF. Switch to Pre at the same setting and compare.

**Listen for** — Post shapes the harmonics after they form. Pre changes which frequencies drive the distortion, so the texture changes with the filter.

**Tip** — To keep a clean fundamental, put Distortion in the high rack of a two-band splitter.

[All effects](../en/fx.md#the-16-effects) · [Splitter L/H](splitter-lh.md) · [User manual](../README.md)
