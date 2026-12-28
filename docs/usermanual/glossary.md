# Glossary

[Manual](README.md) · [Look up a control](controls/functions.md) · [Signal flow](signal-flow.md)

## Sound and pitch

- **Cent** — One hundredth of a semitone. Tune two oscillators a few cents apart to hear a slow beating sound.
- **Detune** — Pitch separation between copies of a sound. Start small to add thickness without losing the note.
- **Frame** — One waveform in a wavetable. Moving through frames changes tone while the same key is held.
- **Grain** — A short piece of recorded audio. Overlapping grains can turn a short recording into a sustained texture.
- **Oscillator** — A sound source. [A–D](en/oscillators.md) can each use a waveform or recorded material.
- **Polyphony** — The number of notes that can sound at once. A note in its release stage can still occupy a voice.
- **Unison** — Several copies of one oscillator within a note. More copies can sound wider and use more processing power. [Device limits](quality-and-devices.md)
- **Wavetable** — A sequence of single-cycle waveforms. [Load a table](factory-content.md#wavetables) and sweep FRAME to hear its range.

## Tone and routing

- **Bus** — A shared signal path. Send two sources to one bus when you want them to share an effect.
- **Cutoff** — The frequency around which a filter changes the sound. Lower it on a low-pass filter to soften bright harmonics.
- **Dry / wet** — The original and processed signals. MIX balances them.
- **Impulse response (IR)** — A recording of how a space or device responds to a short impulse. [Convolve](effects/convolve.md) applies that response to your sound.
- **Resonance** — Emphasis near the cutoff on a resonant filter. Sweep the cutoff slowly to hear the peak move.
- **Send** — A level control for a separate path from a [mixer strip](en/mixer.md) to a bus.
- **Splitter** — Divides a signal into frequency bands or mid and side components so you can process them independently.

## Movement and playing

- **Aftertouch** — Pressure after the initial strike. Channel pressure affects the channel. Polyphonic pressure addresses individual notes. [Pad pressure](mpce-pads.md)
- **Arpeggiator** — Plays the notes of a held chord one after another. [ARP](en/arp-seq.md#arp) sets the order.
- **Bipolar (BI) / unipolar (UNI)** — A bipolar signal moves either side of zero. A unipolar signal moves from zero in one direction. Negative depth reverses the movement.
- **DAHDSR** — Delay, attack, hold, decay, sustain and release. Sustain sets a level, the other stages set times. [Envelopes](en/envelopes.md)
- **Depth / amount** — How far a modulation source moves its target. The sign sets the direction.
- **LFO** — Low-frequency oscillator. Use a slow one for evolving tone or sync it to the beat for rhythmic movement. [LFOs](en/lfos.md)
- **Macro** — One control that moves several parameters, each with its own depth. [Make a macro](en/play-and-macros.md#assign-a-macro)
- **MPE** — MIDI Polyphonic Expression. A compatible controller can send pitch or expression separately for different notes. [MPE settings](en/master-and-voice.md#tuning--mpe-side)
- **Q-Link** — An MPC hardware knob assigned to the current controls. [Find the active bank](en/controls.md#q-link-knobs)
- **Route** — A link from a modulation source to a destination. Inspect or change it in the [Mod matrix](en/mod-matrix.md).
- **Step sequencer** — Plays a stored pattern of notes, moved to the key you hold. [SEQ](en/arp-seq.md#seq) edits it.
- **Velocity** — The strength of the initial note strike. To hear the difference from pressure, strike a pad gently and then press harder without retriggering it.
