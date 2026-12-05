# Saw Soft Clip

- **Pack path**: `Analog/saw_soft_clip` (256 frames)
- **Scan**: A saw driven into a tanh soft clipper, the drive rising 0.5 to 14: saw to a rounded square-like overdrive.
- **Method**: `shape` -> `classic`; moving parameters: `shape.drive`: 0.5 -> 14 (curve p=1.5); post: `limit=400`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
