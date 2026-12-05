# Sync Saw Sweep

- **Pack path**: `Analog/sync_saw_sweep` (256 frames)
- **Scan**: Hard sync with a saw slave, ratio 1 to 7: a rougher, brighter sweep than the sine slave.
- **Method**: `sync`; moving parameters: `sync.ratio`: 1.0 -> 7.0; post: `limit=300`, `level=rms`.
- **Practical note**: High modulation index or sync ratio expands upper harmonics; `post.limit` caps aliasing near Nyquist.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
