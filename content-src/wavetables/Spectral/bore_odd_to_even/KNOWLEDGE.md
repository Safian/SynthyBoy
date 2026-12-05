# Bore Odd To Even

- **Pack path**: `Spectral/bore_odd_to_even` (256 frames)
- **Scan**: A cross fade from odd harmonics only (a cylindrical reed) to the full series (a conical bore), level matched: clarinet colour to saxophone colour.
- **Method**: `mix` -> `additive` -> `additive`; moving parameters: `mix.g1`: 1 -> 0; `mix.g2`: 0 -> 1; post: `limit=400`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
