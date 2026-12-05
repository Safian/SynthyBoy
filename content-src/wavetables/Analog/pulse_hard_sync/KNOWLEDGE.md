# Pulse Hard Sync

- **Pack path**: `Analog/pulse_hard_sync` (256 frames)
- **Scan**: A synced square slave from 1 to 10 times the master: a pulse that grows a bright edge.
- **Method**: `sync`; moving parameters: `sync.ratio`: 1 -> 10; post: `limit=360`, `level=rms`.
- **Practical note**: High modulation index or sync ratio expands upper harmonics; `post.limit` caps aliasing near Nyquist.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
