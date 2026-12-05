# Bit Reduced Sine

- **Pack path**: `Digital/bit_reduced_sine` (256 frames)
- **Scan**: A sine with a little saw, quantised to fewer and fewer bits (about 10 down to 1.8): smooth tone to a stepped, gritty one.
- **Method**: `shape` -> `classic`; moving parameters: `shape.bits`: 10 -> 1.8 (curve p=0.8); post: `limit=300`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
