# FM Chain 1-2-3

- **Pack path**: `Digital/fm_chain_123` (256 frames)
- **Scan**: A three operator chain: carrier 1, modulator 2 (index 0 to 3) itself modulated by an operator at 3 (index 0 to 2.5): the sweep passes through brass-like and bell-like colours.
- **Method**: `fm`; moving parameters: `fm.i1`: 0 -> 3; `fm.i2`: 0 -> 2.5; post: `limit=300`, `level=rms`.
- **Practical note**: High modulation index or sync ratio expands upper harmonics; `post.limit` caps aliasing near Nyquist.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
