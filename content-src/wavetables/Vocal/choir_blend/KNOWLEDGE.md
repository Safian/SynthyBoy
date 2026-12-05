# Choir Blend

- **Pack path**: `Vocal/choir_blend` (256 frames)
- **Scan**: Men, women and children sing the vowel sequence ah, aw, oo, eh, ee, ah together (scattered phases, level matched mix) at 175 Hz.
- **Method**: `mix` -> `formant` -> `formant` -> `formant`; moving parameters: `formant.pos`: 0 -> 5; `formant.pos`: 0 -> 5; `formant.pos`: 0 -> 5; post: `limit=250`, `level=rms`.
- **Practical note**: Formant peaks are tuned around `f0=175` Hz (`men`); playing far from that pitch shifts vowel character.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
