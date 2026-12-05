# Square Hard Sync

- **Pack path**: `Analog/square_hard_sync` (256 frames)
- **Scan**: A synced square slave from 1 to 12 times the master, with a Hann window for a smooth bright sweep.
- **Method**: `sync`; moving parameters: `sync.ratio`: 1 -> 12; post: `limit=360`, `level=rms`.
- **Practical note**: High modulation index or sync ratio expands upper harmonics; `post.limit` caps aliasing near Nyquist.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
