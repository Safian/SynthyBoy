# SynthyBoy release stages

## Stages

| Version | Stage | Parameters, presets and projects |
|---|---|---|
| 0.5.x–0.8.x | alpha | Everything may change between versions. |
| 0.9 | public beta | Small corrections are still possible. |
| 1.0 | release | The parameters are fixed. Later versions keep them. |

## 0.9.0 public beta

SynthyBoy is in public beta. Small corrections are still possible before the 1.0 parameter freeze. To participate, see [Contributing](../CONTRIBUTING.md).

### New in 0.9.3

- **Spectral**: voices that play higher or lower than their sample are closer to the reference in level and width, also several octaves down. LOW and HIGH at the end of their range no longer cut anything. A Spectral sound can change by a few tenths of a dB, more on very low notes.
- **MPC Key 61 effects**: Reverb, Hyper and Bode count with their measured cost, so longer effect chains play in full. Dentist Says Ahh, CyberShark and CyberShark Frenzy play all their effects.
- **Updates**: a copy installed by hand from the release ZIP now gets update offers in the Open MPC Plugin Manager.

### New in 0.9.2

- **Touch on the Key 61**: a touch right after loading or after a page change is no longer lost.
- **Noise and Mixer**: Noise has a key range (LOW, HIGH), and the Mixer a level for the Direct Out.
- **Filters**: the Phase filters are no longer silent at the top cutoff as an effect, and the high passes no longer let bass through there. The FX Filter reaches 22 kHz. The saturation of the filters and the tuning of Combs, Comb 2 and Dist.Comb follow the measured reference more closely.
- **CPU**: an oscillator, the Combs filter and a moving Reverb filter need less, with the same sound.
- **Grains**: looped grains turn round at the loop markers.
- **Spectral**: unison voices no longer cancel each other, so the sound is fuller and wider.
- **Clip player**: the Static mode repeats while the key is held.
- **Modulation**: a path LFO also moves by its Y output, and there are more random LFOs and retrigger inputs. They serve imported sounds and have no page of their own.

### New in 0.9.1

- **Page changes**: Noise, Filter, NOTE / VELO, RND and the first visit of every page open whole, without the controls of the page before.
- **Mixer**: the S and M buttons and the FX button of MAIN work by touch again.
- **Display**: the curves no longer stay empty after many restarts of the MPC application. The plugin removes the picture files that earlier runs left behind.
- **Filters**: Diode and Reverb need less CPU, with the same sound.
- **Samples and grains**: no step in brightness where a note plays just above the root key. Looped grains (Loop Grains) start at the right level.
- **LFO display**: the curve shows only the shape of the cycle.
- **Random LFOs**: FADE IN has a dial and a Q-Link.
- **Sub**: a modulation of TUNE bends the pitch of a Sub oscillator.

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

- MPC One: a player reported flickering envelope curves, slow page changes and dropouts with dense granular sounds in an earlier version. This model is untested. Please [report](https://github.com/Safian/SynthyBoy/issues) what you see.

### Presets and projects

The host index order groups related controls. Saved automation lanes and Q-Link assignments from earlier alpha builds can address different controls. Start with a new project when you come from an alpha build. Projects saved with 0.9.0 keep their assignments.

During the 0.9 public beta, small corrections are still possible before the 1.0 parameter freeze. Keep the exact version of SynthyBoy you used if you reopen saved test presets or MPC projects.

SynthyBoy is provided as is, without warranty. The developers disclaim liability for loss or damage arising from its use under the terms of the license. [License, sections 15 and 16](../LICENSE).
