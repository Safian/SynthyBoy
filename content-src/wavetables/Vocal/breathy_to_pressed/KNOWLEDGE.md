# Breathy To Pressed

- **Pack path**: `Vocal/breathy_to_pressed` (256 frames)
- **Scan**: One vowel (ah, men, 150 Hz) with the voice source changing: steep tilt, boosted fundamental and noise (breathy) to a flat tilt (pressed, shouted).
- **Method**: `formant`; moving parameters: `formant.tilt`: 2.6 -> 0.8; `formant.h1_boost_db`: 8 -> 0; `formant.breath`: 0.4 -> 0.0; post: `limit=250`, `level=rms`.
- **Practical note**: Formant peaks are tuned around `f0=150` Hz (`men`); playing far from that pitch shifts vowel character.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
