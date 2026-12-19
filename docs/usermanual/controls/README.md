# Screen controls

Match a picture's numbers to its control list. Pages without a picture use the editor layout. FX subpages share the [rack and effect header controls](fx-rack.md).

[Find a control by function](functions.md) · [User manual](../README.md)

| Screen | Picture |
| --- | --- |
| [Play](play.md) | Numbered panels |
| [Macros](macros.md) | Numbered image |
| [Macro Targets](macro-targets.md) | Numbered image |
| [Macro Target Groups](macro-target-groups.md) | Numbered image |
| [Macro Target Parameters](macro-target-parameters.md) | Numbered image |
| [Name Macro](macro-rename.md) | Numbered image |
| [Oscillator](osc.md) | Numbered image |
| [Sub oscillator type](sub.md) | Numbered image |
| [Noise](noise.md) | Numbered image |
| [Noise sample](noise-sample.md) | Numbered image |
| [Oscillator Setup](osc-setup.md) | Numbered image |
| [Envelopes](env.md) | Numbered image |
| [LFO](lfo.md) | Numbered image |
| [Random LFO](rnd.md) | Numbered image |
| [FX rack](fx-rack.md) | Numbered image |
| [FX Distortion](fx.md) | Numbered image |
| [FX · Splitter L/M/H](fx-splitter.md) | Numbered image |
| [Mixer](mixer.md) | Numbered image |
| [Filter 1, 2](filter.md) | Numbered image |
| [Filter · Formant](filter-formant.md) | Numbered image |
| [Filter · Comb](filter-comb.md) | Numbered image |
| [Filter · PZ SVF](filter-pz-svf.md) | Numbered image |
| [Filter · PZ curve editor](filter-pz-editor.md) | Numbered image |
| [Filter · F1+F2 view](filter-dual.md) | Numbered image |
| [Filter 2 · Off](filter-off.md) | Numbered image |
| [Note curve](note.md) | Numbered image |
| [Velocity curve](velo.md) | Numbered image |
| [Mod Matrix](mod.md) | Numbered image |
| [Master](master.md) | Numbered image |
| [Tuning](tuning.md) | Numbered image |
| [Voice](voice.md) | Numbered image |
| [Wavetable Frame Map](osc-map.md) | Numbered image |
| [Multisample Envelope](osc-multi-env.md) | Numbered image |
| [Sample Region](osc-sample-region.md) | Numbered image |
| [Sample Slices and Scan](osc-sample-slice.md) | Numbered image |
| [Grain Engine](osc-grain-engine.md) | Numbered image |
| [Grain Window](osc-grain-window.md) | Numbered image |
| [Spectral Filter](osc-spec-filter.md) | Numbered image |
| [Spectral Scan](osc-spec-scan.md) | Numbered image |
| [Multisample root](osc-multi-root.md) | Numbered image |
| [Sample root](osc-sample-root.md) | Numbered image |
| [Granular root](osc-grain-root.md) | Numbered image |
| [Spectral root](osc-spectral-root.md) | Numbered image |
| [LFO Shape Editor](lfo-shape-editor.md) | Numbered image |
| [LFO Point Modulation](lfo-point-modulation.md) | Numbered image |
| [FX · Chorus](fx-chorus.md) | Numbered image |
| [FX · Compressor · Main](fx-compressor-main.md) | Numbered image |
| [FX · Compressor · Bands](fx-compressor-bands.md) | Numbered image |
| [FX · Compressor · Upward](fx-compressor-upward.md) | Numbered image |
| [FX · Delay · Main](fx-delay-main.md) | Numbered image |
| [FX · Delay · Output](fx-delay-output.md) | Numbered image |
| [FX · Distortion · Filter enabled](fx-distortion-filter.md) | Numbered image |
| [FX · EQ · Main](fx-eq-main.md) | Numbered image |
| [FX · EQ · Tone](fx-eq-tone.md) | Numbered image |
| [FX · EQ · Mid 2](fx-eq-mid-2.md) | Numbered image |
| [FX · FX Filter · Main](fx-fx-filter-main.md) | Numbered image |
| [FX · FX Filter · Formant](fx-fx-filter-formant.md) | Hardware photo pending |
| [FX · FX Filter · Shape](fx-fx-filter-shape.md) | Numbered image |
| [FX · Flanger](fx-flanger.md) | Numbered image |
| [FX · Phaser](fx-phaser.md) | Numbered image |
| [FX · Reverb · Main](fx-reverb-main.md) | Numbered image |
| [FX · Reverb · Tone](fx-reverb-tone.md) | Numbered image |
| [FX · Reverb · Mod](fx-reverb-mod.md) | Numbered image |
| [FX · Hyper/Dimension](fx-hyper-dimension.md) | Numbered image |
| [FX · Utility](fx-utility.md) | Numbered image |
| [FX · Bode · Shift](fx-bode-shift.md) | Numbered image |
| [FX · Bode · Delay](fx-bode-delay.md) | Numbered image |
| [FX · Convolve · Main](fx-convolve-main.md) | Numbered image |
| [FX · Convolve · Tail](fx-convolve-tail.md) | Numbered image |
| [FX · Splitter L/H](fx-splitter-l-h.md) | Numbered image |
| [FX · Splitter L/M/H · Bypass](fx-splitter-bypass.md) | Numbered image |
| [FX · Splitter M/S](fx-splitter-m-s.md) | Numbered image |
| [Mod Matrix Slot](mod-slot.md) | Layout reference |
| [Mod Source Board](mod-source-board.md) | Layout reference |
| [Modulation Targets](mod-targets.md) | Numbered image |
| [Control Modulations](control-modulations.md) | Numbered image |

## Updating the reference

Edit `controls.json` and keep the original screenshots in the screen collection. The script updates the generated plates, screen lists and function links. Update the Play crop bounds and marker positions in the control data when the layout changes. The Play preparator uses the canonical Play photo for all three panels. It requires Python and Pillow.

`python3 scripts/build-control-reference.py`

[Control data](controls.json) · [Original screenshots](../../screens/) · [Capture evidence](../../../scripts/screen-catalog.json)
