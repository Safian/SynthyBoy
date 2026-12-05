# Random Metal Morph

- **Pack path**: `Metallic/random_metal_morph` (256 frames)
- **Scan**: Six seeded random sets of 14 inharmonic partials (5th to 150th harmonic) cross faded one into the next: an anvil, a pipe, a can, each blending into the following.
- **Method**: `partials`; moving parameters: `partials.pos`: 0 -> 5; post: `limit=300`, `level=rms`.
- **Practical note**: Inharmonic partials or non-integer carrier ratios create bell/metallic beating; higher notes benefit from the post harmonic limit.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
