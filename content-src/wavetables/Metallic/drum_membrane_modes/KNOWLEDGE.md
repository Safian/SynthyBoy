# Drum Membrane Modes

- **Pack path**: `Metallic/drum_membrane_modes` (256 frames)
- **Scan**: The modes of an ideal circular membrane (1, 1.59, 2.14, 2.30, 2.65 ...) with the fundamental walking from harmonic 2 to 10: a tom to a metallic tambourine-like drum.
- **Method**: `partials`; moving parameters: `partials.scale`: 2 -> 10; post: `limit=300`, `level=rms`.
- **Practical note**: Inharmonic partials or non-integer carrier ratios create bell/metallic beating; higher notes benefit from the post harmonic limit.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
