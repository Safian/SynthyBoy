# Saw To Square

- **Pack path**: `Analog/saw_to_square` (256 frames)
- **Scan**: A saw morphs into a square: the saw weight falls as the square weight rises.
- **Method**: `classic`; moving parameters: `classic.saw`: 1 -> 0; `classic.square`: 0 -> 1; post: `limit=360`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
