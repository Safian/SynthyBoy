# Ring Mod Saw Glide

- **Pack path**: `Metallic/ring_mod_saw_glide` (256 frames)
- **Scan**: A 24 harmonic saw ring modulated by a sine gliding 0.5 to 12.5 harmonics (with a quarter of the dry saw kept): dense, inharmonic metal that resolves at the integer ratios.
- **Method**: `ring` -> `additive`; moving parameters: `ring.c`: 0.5 -> 12.5; post: `limit=300`, `level=rms`.
- **Practical note**: Inharmonic partials or non-integer carrier ratios create bell/metallic beating; higher notes benefit from the post harmonic limit.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
