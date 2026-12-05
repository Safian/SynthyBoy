# Overtone Duet

- **Pack path**: `Vocal/overtone_duet` (256 frames)
- **Scan**: Two narrow resonances over the same drone cross in opposite directions: one climbs from the 4th to the 20th partial while the other falls from the 20th to the 4th.
- **Method**: `mix` -> `additive` -> `additive`; moving parameters: `additive.peak_center`: 4 -> 20; `additive.peak_center`: 20 -> 4; post: `limit=400`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
