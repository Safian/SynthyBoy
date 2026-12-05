# Bell Pitch Walk

- **Pack path**: `Metallic/bell_pitch_walk` (256 frames)
- **Scan**: A church-bell family of twelve partials (hum 0.5, prime, tierce 1.18, quint 1.5, nominal 2 ...) whose prime walks from the 2nd to the 12th harmonic: the bell grows from a dull clang to a bright shimmer.
- **Method**: `partials`; moving parameters: `partials.scale`: 2 -> 12; post: `limit=300`, `level=rms`.
- **Practical note**: Inharmonic partials or non-integer carrier ratios create bell/metallic beating; higher notes benefit from the post harmonic limit.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
