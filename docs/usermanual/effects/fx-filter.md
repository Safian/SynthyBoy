# FX Filter

Sweep the combined sound at a chosen point in an effect rack.

**FX → MAIN → + → FX Filter** · [Other racks](../en/fx.md#racks-and-slots)

![FX · FX Filter · Main on MPC](../../screens/fx_fx_filter_main.jpg)

**Numbered controls** · [Main](../controls/fx-fx-filter-main.md) · [Formant](../controls/fx-fx-filter-formant.md) · [Shape](../controls/fx-fx-filter-shape.md)

## How it works

- Choose a model and style under **STYLE**. **CUTOFF** sets the frequency and **RESO** emphasizes the surrounding range. **DRIVE**, **BLEND**, **KEY TRACK** and **COMB OFF** depend on the style.
- Formant replaces the usual cutoff controls with **FORMANT X/Y**, **F. TRANS**, **F. SPREAD** and **F. RESO**. These move, transpose, separate and sharpen the vowel peaks.
- **MIX** sets the filtered proportion. **SHAPE** offers **LEVEL**, **PAN**, **CLEAN** and, on models that use it, **VAR**.

The panel hides DRIVE and VAR when the selected algorithm does not use them. Their Q-Link slots stay empty. If you switch racks or change the filter mode during a drag, release and start a new drag on the new graph.

## What the graph shows

The curve shows which frequencies pass, from 20 Hz on the left to 20 kHz on the right. Where it drops, the sound is removed. A peak is the resonance.

Drag sideways to set CUTOFF and up or down to set RESO. In Formant mode the graph cannot be dragged.

## Try it · Make a chord speak

1. Hold a bright saw chord. Choose a vowel set in Formant and turn MIX up.
2. Move FORMANT X slowly across its range. Repeat with FORMANT Y at a different position.
3. Increase F. RESO gradually, then back off if any vowel becomes piercing.

**Listen for** — The entire chord changes vowel together. Put Delay before the filter to hear existing echoes follow the same movement.

**Tip** — Use the oscillator-path filters when you need to shape sources before they reach the rack.

[All effects](../en/fx.md#the-16-effects) · [Voice filters](../en/filters.md) · [User manual](../README.md)
