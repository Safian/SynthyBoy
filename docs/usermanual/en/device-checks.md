# Device checks

Chapter 11 of the [user guide](../SynthyBoy-MPC-User-Guide.md). These points are written from the code, the developer notes or rendered pictures, and have **not** been checked on a device, or not on both devices. Until they are, treat them as the design, not as a promise.

**Oscillators**
- The pictures of the sample, grain, spectral and multisample pages are renders with a test sample, not device pictures. Confirm the layout on both devices.
- What the AMOUNT control of the grain window sets, and whether the grain window page is still opened from it.
- What the Y AXIS choices (Level, Warp, Warp 2, density, ...) do on the grain and spectral pages.
- The oscillator options (fixed pitch, transpose snap, key fold, key warp, phase memory, phase legato) are tested in the engine on the host, not yet by ear on a device.
- On Sub: the MAP and TRACK states and the Q groups of the Sub page.
- The noise falls back to the generated noise when no sample file is loaded in Sample mode.

**Filters and FX**
- The Formant page (X, Y, TRANSPOSE, SPREAD and the formant pad) has no picture, and which control sets the formant resonance is not yet described.
- The combined F1+F2 curve and the note and velocity editors of the Filter tab.
- The display of each effect (the EQ and compressor curves, the delay taps, the FX filter response, the distortion transfer curve), and whether the curves are drawn from the settings or from the sound.
- The hide and dim rules of the effect pages, and the cost of FORCE ON on the Key 61.
- The meaning of the bypass switches of the splitters in the sound.

**Envelopes, LFOs and modulation**
- The RETRIG behaviour of an envelope, combined with the Legato switch of the Master page.
- The LFO editor's gestures and menus, the Q-Link layout of the editor, saved shape files and the point modulation.
- The long-press page layout and the colours of the depth tab.

**Q-Links, mouse, devices**
- The 16-knob Q-Link table on the XL: the knob-by-knob mapping, the names on the knob displays, and the stepped-target travel (one step per about 6 clicks, from a trial on the XL) are to be confirmed with the final build.
- The mouse on the XL: the pointer position and the wheel were not tried there. On the Key 61 the whole mouse chain was tested on the host only.
- The Key 61 Q-Link Status pop-up: with the option off the picture should be stable; the fix is tested on the host only.
- The standby dim: the dimmed picture and the wake-up touch are tested with the Key 61's measured values; the XL's dim values are not measured.
- The XL tab bar: how the ten tabs are reached with the < and > buttons.
- Where SynthyBoy appears in the plugin window (the developer notes say "External Plugins"; the manuals do not say).

**Presets and sound**
- The sound difference between the XL and the Key 61 on the factory presets is measured (levels, spectra), not judged by ear.
- Whether the busiest presets crackle on the Key 61 with eight held notes.
- What a device that is neither the Key 61 nor the XL gets (it is treated like the Key 61).
- How the PAD PRESS filter opening (default 35 percent) sounds on both devices.
- The Sounds browser steps and the export of a single program.

**To update when the UI changes**
- Screen captures live in `docs/screens/<screen>.jpg` and are refreshed from the device after a screen changes (see `AGENTS.md`, "Screen image library").
- Chapter 10 (pads): the table and the recipes depend on what the MPC sends to a plugin track; re-measure after a firmware update.
