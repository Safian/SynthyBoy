# Sync Sine Sweep

- **Pack path**: `Analog/sync_sine_sweep` (256 frames)
- **Scan**: Hard sync: a sine slave resets every cycle and its ratio rises 1 to 9; the classic searing formant sweep.
- **Method**: `sync`; moving parameters: `sync.ratio`: 1.0 -> 9.0; post: `limit=300`, `level=rms`.
- **Practical note**: High modulation index or sync ratio expands upper harmonics; `post.limit` caps aliasing near Nyquist.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
