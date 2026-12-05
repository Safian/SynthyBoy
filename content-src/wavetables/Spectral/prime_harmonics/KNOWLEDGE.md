# Prime Harmonics

- **Pack path**: `Spectral/prime_harmonics` (256 frames)
- **Scan**: Only prime-numbered harmonics (2 3 5 7 11 ...) plus the fundamental, more of them as the frames go on: an irregular, bell-ish spectrum that is still a pitch.
- **Method**: `additive`; moving parameters: `additive.count`: 2 -> 120; post: `limit=400`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
