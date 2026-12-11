# MPCe pad pressure

## Hardware

MPCe pads on Gen 2 sense strike velocity, pressure and finger X/Y. The MPC uses position, displacement and quadrant information for internal drum articulations, 8 × 8 pad banks and MPCe Q-Link mode. Gen 1 pads sense strike and pressure without X/Y. In controller mode, the documented Gen 1 pad setting selects channel or poly pressure. The Key 61 keybed sends channel aftertouch.

*Hardware references: MPC Live III / MPC XL User Guide v3.10.1, pp. 4, 11, 13, 22, 63–64, 72, 225, 234, 337, 350, 380. MPC Standalone OS User Guide v3.10.1, pp. 7, 62, 333, 369, 479. MPC 3.6, 3.7 and 3.10 release notes.*

## Host messages

On the tested XL, notes and velocity reach the plugin track on MIDI channel 1. With **Full Level** off, each held pad sends polyphonic pressure (`0xA0`). With **Full Level** on, velocity is fixed and no pressure arrives. The plugin did not receive X/Y, CC 74, pitch bend, channel pressure or MPE channel rotation from MPCe pad gestures. See [m-124](../measurements/README.md#m-124) for the recording conditions, rate and counts.

Use **Full Level / Set Level** and check **Preferences > General > Enable Pads User Level By Default** if pressure is absent. Calibrate **Pad Threshold**, **Pad Sensitivity** and **Pad Curve** under **Preferences > Hardware** using the **Velocity & Aftertouch** meters. Curve A is linear, B through D exponential. Turn on **Record Pad Aftertouch Events** in **Preferences > Sequencer** to record pressure. Enable **Use Aftertouch** in Pad Perform when needed.

Use [MPE settings](en/master-and-voice.md#tuning--mpe-side) for an external MPE controller. MPCe pads on the tested plugin track use the pressure settings below.

*Host setup reference: MPC Live III / MPC XL User Guide v3.10.1, pp. 63–66, 83, 389. The **Record Pad XY Events** switch applies to internal drum tracks.*

## Using pad pressure

For a preset-specific response, [add a modulation route](en/modulation.md#making-a-route) from **Poly Aftertouch** to a target such as Filter 1 Cutoff or Oscillator Frame. This source is unipolar. A voice destination responds to pressure on its own note. See the [slot controls](en/mod-matrix.md#the-slot-page-more) for auxiliary scaling, curves and slew. The [factory sounds guide](factory-sounds.md) describes the pressure response of individual factory programs.

For every sound, turn on **PAD PRESS** on the Master **VOICES** block (default off) and set **PAD %** (0–100%, default 35%). This layer uses polyphonic pressure only. It adds a smoothed, per-voice cutoff offset to Filter 1, up to 36 semitones at full depth and pressure with a 12 ms time constant. If an active matrix route already sends Poly Aftertouch to Filter 1 Cutoff, the extra offset is suppressed. A project stores both controls as `mpcPadPressure` and `mpcPadPressureAmount`; preset changes keep them. See [shell settings](../../shell-mpc/pad_pressure.h) and [voice processing](../../core/engine/voice/voice.cpp).

## Patch starting points

Set each modulation source below to **Poly Aftertouch** and adjust the amounts to suit the patch.

| Patch | Starting settings | Pressure targets |
| --- | --- | --- |
| Bass | Saw, one voice, 24 dB low-pass at 350 Hz and 15% resonance, amp ADSR 0 ms / 450 ms / 40% / 120 ms | Filter 1 Resonance +45%, Distortion Drive +30% |
| Lead | Vocal or saw wavetable, five unison voices at 10% detune, 12 dB low-pass at 1.2 kHz | Filter 1 Cutoff +50%, Osc 1 Unison Detune +35%, Osc 1 Morph Amount +40% |
| Pad | Brightening wavetable at its first frame, Ladder low-pass at 900 Hz, Reverb decay 4.5 s and mix 20% | Osc 1 Frame +60%, Reverb Mix +35% |
| Pluck | Triangle or pulse, 24 dB low-pass at 600 Hz, amp ADSR 0 ms / 160 ms / 0% / 100 ms | Env 1 Decay +50%, Filter 1 Cutoff +40% |
| Echo | Delay at 3/16, feedback 30%, mix 40%. Route a 1.5 Hz sine LFO to pitch or delay offset in one slot. | Delay Feedback +55%, LFO 1 Rate +45%, depth of the LFO slot +40% |
