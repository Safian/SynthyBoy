# Vowel Cycle Children

- **Pack path**: `Vocal/vowel_cycle_children` (256 frames)
- **Scan**: The vowel triangle walked in eight steps (ee, ih, eh, ae, ah, aw, uh-oo, oo) with the average formants of children (Peterson and Barney 1952), voice at 262 Hz; best range about an octave around that pitch.
- **Method**: `formant`; moving parameters: `formant.pos`: 0 -> 7; post: `limit=250`, `level=rms`.
- **Practical note**: Formant peaks are tuned around `f0=262.0` Hz (`children`); playing far from that pitch shifts vowel character.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
