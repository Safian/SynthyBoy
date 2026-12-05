# Whisper To Voiced

- **Pack path**: `Vocal/whisper_to_voiced` (256 frames)
- **Scan**: The vowel ah (men, 150 Hz): frame 0 is a whisper (formant shaped noise: random phases and amplitudes), the last frame the voiced pulse train; a level matched cross fade.
- **Method**: `mix` -> `formant` -> `formant`; moving parameters: `mix.g1`: 1 -> 0; `mix.g2`: 0 -> 1; post: `limit=250`, `level=rms`.
- **Practical note**: Formant peaks are tuned around `f0=150` Hz (`men`); playing far from that pitch shifts vowel character.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
