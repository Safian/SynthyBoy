# Diphthong Series

- **Pack path**: `Vocal/diphthong_series` (256 frames)
- **Scan**: Eight diphthongs of eight frames each (ah-ih, ah-oo, aw-ih, eh-ih, ee-oo, oo-ah, ae-aw, eh-ah), each gliding from its first to its second vowel; a stepped table, the jump between diphthongs is intended.
- **Method**: `formant`; moving parameters: `formant.pos`: keys(16 pts, linear); post: `limit=250`, `level=rms`.
- **Practical note**: Formant peaks are tuned around `f0=140` Hz (`men`); playing far from that pitch shifts vowel character.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
