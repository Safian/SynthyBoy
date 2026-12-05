# Phase Distortion Resonance

- **Pack path**: `Digital/pd_resonance` (256 frames)
- **Scan**: A sine with a falling window whose frequency is swept 1 to 16 cycles per period: the resonant filter sweep of phase distortion synthesis.
- **Method**: `pd`; moving parameters: `pd.amount`: 1 -> 16; post: `limit=300`, `level=rms`.
- **Practical note**: High modulation index or sync ratio expands upper harmonics; `post.limit` caps aliasing near Nyquist.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
