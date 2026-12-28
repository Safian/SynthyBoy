# SynthyBoy release stages

## Stages

| Version | Stage | Parameters, presets and projects |
|---|---|---|
| 0.5.x–0.8.x | alpha | Everything may change between versions. |
| 0.9 | public beta | Small corrections are still possible. |
| 1.0 | release | The parameters are fixed. Later versions keep them. |

## 0.5.9 alpha

SynthyBoy is an experimental alpha. To participate, see [Contributing](../CONTRIBUTING.md).

### New in 0.5.9

- **ARP / SEQ**: a new page with an arpeggiator, a pattern editor and a step sequencer. Each step has pitch, velocity, length, offset, chance, random and strum. [Arpeggiator and sequencer](usermanual/en/arp-seq.md)
- **Factory sounds**: 40 new sounds made for this engine, most of them drum and bass: growls, wobbles, horns, neuro basses. All of them react to pad pressure. [Factory sounds](usermanual/factory-sounds.md)
- **Engine**: filters, warps, effects and the granular and spectral oscillators follow measured references much more closely. Sounds from 0.5.1 can sound different.
- **Oscillators**: the granular type has its own WARP page with both warps. Samples have a file tempo.
- **Effects**: Convolve loads impulse files from the plugin content, an SD card or a USB drive. The Chorus filter works as low pass or high pass.
- **Modulation**: envelopes have start and end levels, a drawn LFO keeps the offset of a point modulation, a random LFO can run the same for all voices.
- **Screens**: the Master, Tuning, Voice, FX, Noise and Filter pages are rebuilt with one kind of control for each kind of value. A control without effect stays in its place and is dimmed.
- **Display**: the curves no longer flicker while a project loads or a page changes.
- **Hardware**: the cursor goes through every page from top to bottom, and the Q-Links show their group with the frame of the MPC.

### Known limitation on MPC Key 61

Dense chords with fast parameter changes can leave less CPU headroom for other tracks and effects. The [installed Key 61 build](measurements/README.md#m-1162) exceeded the plugin CPU target. The single-core stress test met the deadline with [one instance](measurements/README.md#m-1156) and missed it with [two](measurements/README.md#m-1158) or [four](measurements/README.md#m-1160).

In four-track playback with fast pan automation, internal stereo recordings on [Key 61](measurements/README.md#m-1164) and [XL](measurements/README.md#m-1165) contained no silent or repeated audio blocks. These recordings exclude the physical outputs. Check your busiest passage with the other tracks playing. If you hear crackles, try reducing polyphony or bypassing one of the voice filters.

### Presets and projects

The host index order groups related controls. Saved automation lanes and Q-Link assignments from earlier alpha builds can address different controls. Start with a new project for this build.

Use the same version of SynthyBoy to reopen presets and MPC projects saved during the alpha. In a later version, a preset may fail to load, a project may sound or behave incorrectly, or the MPC project file may become unusable.

**We recommend against saving MPC projects that contain SynthyBoy during the alpha.** Try it in a disposable session. If you save a test preset, keep the exact version of SynthyBoy you used.

SynthyBoy is provided as is, without warranty. The developers disclaim liability for loss or damage arising from its use under the terms of the license. [License, sections 15 and 16](../LICENSE).
