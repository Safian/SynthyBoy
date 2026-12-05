# Saw Hard Sync

- **Pack path**: `Analog/saw_hard_sync` (256 frames)
- **Scan**: A synced saw slave from 1 to 12 times the master, with a fade window.
- **Method**: `sync`; moving parameters: `sync.ratio`: 1 -> 12; post: `limit=360`, `level=rms`.
- **Practical note**: High modulation index or sync ratio expands upper harmonics; `post.limit` caps aliasing near Nyquist.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
