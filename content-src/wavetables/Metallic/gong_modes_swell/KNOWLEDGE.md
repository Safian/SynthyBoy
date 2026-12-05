# Gong Modes Swell

- **Pack path**: `Metallic/gong_modes_swell` (256 frames)
- **Scan**: The thirteen modes of the factory gong sample around the 3rd harmonic; the upper modes swell from 45 % to full weight (bright^n): the bloom of a struck gong.
- **Method**: `partials`; moving parameters: `partials.bright`: 0.45 -> 1.0; post: `limit=300`, `level=rms`.
- **Practical note**: Inharmonic partials or non-integer carrier ratios create bell/metallic beating; higher notes benefit from the post harmonic limit.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
