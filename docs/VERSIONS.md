# SynthyBoy release stages

## 0.5.0 alpha

The current release stage is experimental alpha. To participate, see [Contributing](../CONTRIBUTING.md).

### Fixes in 0.5.0

- Convolve processes the full length of long minimum-phase impulse responses and crossfades between prepared responses.
- Oscillator cycle copies respect the destination size. Pending wavetable loads retain their data while content changes.
- The editor tracks touch releases separately for each contact. Device profile detection uses nonblocking reads.

### Known limitation on MPC Key 61

Dense chords with fast parameter changes can leave less CPU headroom for other tracks and effects. The [installed Key 61 build](measurements/README.md#m-1162) exceeded the plugin CPU target. The single-core stress test met the deadline with [one instance](measurements/README.md#m-1156) and missed it with [two](measurements/README.md#m-1158) or [four](measurements/README.md#m-1160).

In four-track playback with fast pan automation, internal stereo recordings on [Key 61](measurements/README.md#m-1164) and [XL](measurements/README.md#m-1165) contained no silent or repeated audio blocks. These recordings exclude the physical outputs. Check your busiest passage with the other tracks playing. If you hear crackles, try reducing polyphony or bypassing one of the voice filters.

### Presets and projects

The host index order groups related controls. Saved automation lanes and Q-Link assignments from earlier alpha builds can address different controls. Start with a new project for this build.

Use the same version of SynthyBoy to reopen presets and MPC projects saved during the alpha. In a later version, a preset may fail to load, a project may sound or behave incorrectly, or the MPC project file may become unusable.

**We recommend against saving MPC projects that contain SynthyBoy during the alpha.** Try it in a disposable session. If you save a test preset, keep the exact version of SynthyBoy you used.

SynthyBoy is provided as is, without warranty. The developers disclaim liability for loss or damage arising from its use under the terms of the license. [License, sections 15 and 16](../LICENSE).
