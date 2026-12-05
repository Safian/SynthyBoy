# Tract Length Sweep

- **Pack path**: `Vocal/tract_length_sweep` (256 frames)
- **Scan**: The vowel ah with all formants scaled 0.6 to 1.7: a giant to a chipmunk (the vocal tract length), pitch fixed at 150 Hz.
- **Method**: `formant`; moving parameters: `formant.shift`: 0.6 -> 1.7; post: `limit=250`, `level=rms`.
- **Practical note**: Formant peaks are tuned around `f0=150` Hz (`men`); playing far from that pitch shifts vowel character.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
