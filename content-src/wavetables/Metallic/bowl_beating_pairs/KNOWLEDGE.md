# Bowl Beating Pairs

- **Pack path**: `Metallic/bowl_beating_pairs` (256 frames)
- **Scan**: Singing bowl modes (1, 2.7, 5.2, 8.4 ...) each split into a close pair whose spacing opens from 0 to 1.4 harmonics: the slow beating of a rubbed bowl becomes a wide chorus.
- **Method**: `partials`; moving parameters: `partials.pair_delta`: 0 -> 1.4; post: `limit=300`, `level=rms`.
- **Practical note**: Inharmonic partials or non-integer carrier ratios create bell/metallic beating; higher notes benefit from the post harmonic limit.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
