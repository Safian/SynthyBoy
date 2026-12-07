# Limitations and troubleshooting

What SynthyBoy cannot do yet, how to fix common problems, and the points we would still like to see confirmed on more hardware.

For release status and project compatibility, see the [SynthyBoy release stages](../../VERSIONS.md).

## Known limitations

- **Experimental display layer.** The MPC does not let a plugin draw its own screens, so SynthyBoy draws its pages on a separate layer above the MPC's picture. A firmware update, a host pop-up over the page, or the MPC using the same layer can make the picture disappear for a while. The sound is not affected.
- **Key 61: the Q-Link Status pop-up.** When a Q-Link knob is touched, the Key 61 can show a pop-up on the right, which can make the picture flicker. Switch it off in the MPC's preferences.
- **One finger.** Only one finger is followed on the screen.
- **Stepped controls.** A Q-Link does not sweep a list or a switch from end to end; it moves one step per small turn (see [Controls](controls.md)).
- **Device limits.** The Key 61 plays fewer voices and limits total effect processing to a ~35% FX budget; **Reverb, Flanger, Hyper/Dimension, Bode, and Convolve** are under Gen 1 performance testing (see [Quality and devices](../quality-and-devices.md)).
- **Content files.** The content browser lists WAV and SFZ files. The factory wavetables are FLAC files that load from the factory content, not from the browser.
- **Pad pressure** needs the pad's Full Level to be off, and the plugin-wide pad-pressure switch ignores channel aftertouch (see [MPCe pads](../mpce-pads.md)).

## Troubleshooting

| Problem | What to check |
| :--- | :--- |
| The plugin is not in the browser | The folder must be named `Safian - VST - SynthyBoy` inside `VST2 Plugins` on the drive, and the MPC must run MPC OS 3.10.1 or later. Restart the MPC application after copying a plugin. See [Installation](../INSTALL.md). |
| The pages are missing or dark | The display layer can switch itself off for the rest of the session. Restart the MPC application. A host pop-up over the area also hides the pages. |
| The picture flickers (Key 61) | Switch off the Q-Link Status pop-up (see above). |
| Q-Link knobs change other parameters than the ones shown | The track still has the Q-Link assignment of an earlier version: insert the plugin on that track again. |
| A knob steps a list instead of sweeping | This is by design: a small turn moves a stepped value by one step (see [Controls](controls.md)). |
| The sound is thinner on the Key 61, or an effect is silent | The Key 61 plays fewer voices and unison voices, and later effects in a long chain can be bypassed by the ~35% FX budget (see [Quality and devices](../quality-and-devices.md)). |
| A control I expected is not on the page | It does not apply in the current state (for example FIXED PITCH while TRACK is on), so it is hidden or dim. |
| The mouse wheel does nothing on a button | A button takes no wheel step; the wheel steps the control under the pointer (see [Controls](controls.md)). |
| No sound | On the MPC: the track is a plugin track with SynthyBoy loaded, it is not muted, and its MIDI input and channel match what you play. In SynthyBoy, on the [Mixer](mixer.md) page: the strip's power is on, its destination is not None and its level is above minimum. |
| Clipping or distortion | Check the LIMIT switch on the Master page (see [Master and voice control](master-and-voice.md)). If it still distorts, lower the track or master level after the plugin. |
| The preset changed after reloading the project | The project stores the preset by name. If the name is no longer in the list, the saved sound stays (see [Presets](presets.md)). |

## Not yet verified on hardware

SynthyBoy was developed on an MPC Key 61 and an MPC XL. The points below work as described in tests but have not been confirmed on both devices, so treat them as the intended design. Reports from your MPC are welcome; see [Feedback](../../../README.md#feedback).

**Oscillators**
- The layout of the sample, grain, spectral and multisample pages on both devices.
- What the AMOUNT control of the grain window sets, and what the Y AXIS choices (Level, Warp, Warp 2, density) do on the grain and spectral pages.
- The oscillator options (fixed pitch, transpose snap, key fold, key warp, phase memory, phase legato) by ear.
- The MAP and TRACK states of the Sub oscillator.
- Noise falling back to generated noise when no sample file is loaded in Sample mode.

**Filters and effects**
- The Formant controls: X, Y, TRANSPOSE, SPREAD and which control sets the formant resonance.
- What the combined Filter 1 + Filter 2 curve and the Note and Velo editors show.
- The effect displays (EQ and compressor curves, delay taps, FX filter response, distortion curve), and whether they follow the settings or the sound.
- Which effect controls hide or dim, the cost of FORCE ON on the Key 61, and the meaning of the splitter bypass switches in the sound.

**Envelopes, LFOs and modulation**
- RETRIG of an envelope combined with the Legato switch of the Master page.
- The LFO editor's gestures and menus, saved shape files and point modulation.
- The long-press modulation page layout and the colours of the depth tab.

**Q-Links, mouse and devices**
- The knob-by-knob Q-Link mapping and knob names on the XL, and the stepped-control travel there.
- The mouse on the XL (pointer position and wheel), and on the Key 61 with the real MPC.
- The standby dim and the wake-up touch on the XL.
- How the ten tabs are reached on the XL with the < and > buttons.
- Where the plugin appears in the MPC's plugin window.

**Presets and sound**
- The difference between the XL and the Key 61 on the factory presets has been measured (levels, spectra) but not judged by ear.
- Whether the busiest presets crackle on the Key 61 with eight held notes.
- What a device that is neither the Key 61 nor the XL gets (it is treated like the Key 61).
- How the PAD PRESS filter opening (default 35 percent) sounds on both devices.
- The Sounds browser steps and exporting a single program as an `.xpl` file.

Back to the [manual index](../README.md).
