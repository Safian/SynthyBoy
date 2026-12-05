# Phase Distortion Knee

- **Pack path**: `Digital/pd_knee` (256 frames)
- **Scan**: A cosine whose phase has a knee moved from the middle (0.5) to 0.04 of the cycle: sine to a pulse-like pinched wave.
- **Method**: `pd`; moving parameters: `pd.amount`: 0.5 -> 0.04 (curve p=0.9); post: `limit=300`, `level=rms`.
- **Practical note**: High modulation index or sync ratio expands upper harmonics; `post.limit` caps aliasing near Nyquist.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
