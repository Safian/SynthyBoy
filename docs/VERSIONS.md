# SynthyBoy release stages

## Stages

| Version | Stage | Parameters, presets and projects |
|---|---|---|
| 0.5.x–0.8.x | alpha | Everything may change between versions. |
| 0.9 | public beta | Small corrections are still possible. |
| 1.0 | release | The parameters are fixed. Later versions keep them. |

## 0.9.0 public beta

SynthyBoy is in public beta. Small corrections are still possible before the 1.0 parameter freeze. To participate, see [Contributing](../CONTRIBUTING.md).

### New in 0.9.0

- **ARP / SEQ**: a new page with an arpeggiator, a pattern editor and a step sequencer. Each step has pitch, velocity, length, offset, chance, random and strum. [Arpeggiator and sequencer](usermanual/en/arp-seq.md)
- **Factory sounds**: 70 sounds made for this engine in 12 groups, most of them drum and bass: sub, reese, wobble, neuro and midbass, then leads, arps, plucks, keys, pads, risers and effects. All of them react to pad pressure. The PRESET list shows them by group. [Factory sounds](usermanual/factory-sounds.md)
- **Engine**: filters, warps, effects (including smoothed Bode Frequency Shifter parameters) and the granular and spectral oscillators follow measured references much more closely.
- **Oscillators**: the granular type has its own grouped WARP list and each oscillator mode filters its WARP choices; samples have a file tempo.
- **Effects**: Convolve loads impulse files from the plugin content, an SD card or a USB drive. The Chorus filter works as low pass or high pass.
- **Modulation**: envelopes have start and end levels, a drawn LFO keeps the offset of a point modulation, Macros track `VIA` (`SCALED BY`) routes, and a random LFO can run the same for all voices.
- **LFO Shape Editor**: Dual-Curve display shows the raw editable shape under the live processed curve (phase, swing, direction, smooth, stereo) with live voice cursors following the processed curve.
- **Tempo**: every synced rate and delay time runs through straight, dotted and triplet notes in one row, with a SYNC switch. SWING moves the arpeggiator and the sequencer together.
- **Installers**: an update keeps your own wavetables and LFO shapes.
- **Screens**: the Master, Tuning, Voice, FX, Noise and Filter pages are rebuilt with one kind of control for each kind of value. A control without effect stays in its place and is dimmed. Native full-screen dial/list popups update overlay-backed controls live.
- **Display**: the curves no longer flicker while a project loads or a page changes.
- **Hardware**: the cursor goes through every page from top to bottom, and the Q-Links show their group with the frame of the MPC.

### Known limitation on MPC Key 61

Dense chords with fast parameter changes can leave less CPU headroom for other tracks and effects. The [installed Key 61 build](measurements/README.md#m-1162) exceeded the plugin CPU target. The single-core stress test met the deadline with [one instance](measurements/README.md#m-1156) and missed it with [two](measurements/README.md#m-1158) or [four](measurements/README.md#m-1160).

In four-track playback with fast pan automation, internal stereo recordings on [Key 61](measurements/README.md#m-1164) and [XL](measurements/README.md#m-1165) contained no silent or repeated audio blocks. These recordings exclude the physical outputs. Check your busiest passage with the other tracks playing. If you hear crackles, try reducing polyphony or bypassing one of the voice filters.

### Known issues

- MPC Key 61: once, after work with the Studio and SynthyBoyEQ plugins, the curves stayed empty when SynthyBoy was loaded again. Installing the package again brought them back.
- MPC Key 61: the old and the new page can overlap for a moment when ARP SETUP or the Noise page opens.
- MPC One: a player reported flickering envelope curves, slow page changes and dropouts with dense granular sounds in an earlier version. This model is untested. Please [report](https://github.com/Safian/SynthyBoy/issues) what you see.

### Presets and projects

The host index order groups related controls. Saved automation lanes and Q-Link assignments from earlier alpha builds can address different controls. Start with a new project for 0.9.0.

During the 0.9 public beta, small corrections are still possible before the 1.0 parameter freeze. Keep the exact version of SynthyBoy you used if you reopen saved test presets or MPC projects.

SynthyBoy is provided as is, without warranty. The developers disclaim liability for loss or damage arising from its use under the terms of the license. [License, sections 15 and 16](../LICENSE).
