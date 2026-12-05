# Ring Mod Glide

- **Pack path**: `Metallic/ring_mod_glide` (256 frames)
- **Scan**: A sine with its octave, ring modulated by a sine whose ratio glides continuously from 1 to 9.5: the sum and difference lines slide through the spectrum (non-integer ratios give inharmonic clang).
- **Method**: `ring` -> `additive`; moving parameters: `ring.c`: 1.0 -> 9.5; post: `limit=300`, `level=rms`.
- **Practical note**: Inharmonic partials or non-integer carrier ratios create bell/metallic beating; higher notes benefit from the post harmonic limit.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
