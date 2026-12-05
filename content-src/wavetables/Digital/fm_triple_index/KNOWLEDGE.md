# FM 3 To 1 Index

- **Pack path**: `Digital/fm_triple_index` (256 frames)
- **Scan**: FM with the modulator at 3 times the carrier, the index rising 0 to 8 (slow start): sine, hollow odd-ish tone, bright glassy FM.
- **Method**: `fm`; moving parameters: `fm.i1`: 0 -> 8 (curve p=1.3); post: `limit=400`, `level=rms`.
- **Practical note**: High modulation index or sync ratio expands upper harmonics; `post.limit` caps aliasing near Nyquist.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
