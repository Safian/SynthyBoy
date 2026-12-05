# Sine Hard Sync

- **Pack path**: `Analog/sine_hard_sync` (256 frames)
- **Scan**: A hard synced sine whose slave runs from 1 to 8 times the master, with a fade window against clicks.
- **Method**: `sync`; moving parameters: `sync.ratio`: 1 -> 8; post: `limit=360`, `level=rms`.
- **Practical note**: High modulation index or sync ratio expands upper harmonics; `post.limit` caps aliasing near Nyquist.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
