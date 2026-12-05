# Triangle Fold

- **Pack path**: `Analog/triangle_fold` (256 frames)
- **Scan**: A triangle through a folder, the gain 1 to 7.5: triangle, then folded humps appear (the west coast fold on a smooth source).
- **Method**: `shape` -> `classic`; moving parameters: `shape.drive`: 1 -> 7.5; post: `limit=400`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
