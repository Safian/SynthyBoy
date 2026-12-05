# Octave Saw Stack

- **Pack path**: `Analog/octave_saw_stack` (256 frames)
- **Scan**: A saw to which a saw an octave up and one two octaves up are added (the 2x weight 0 to 1, the 4x weight 0 to 0.8): the layered octaves of an organ-like analog stack; transpose down for a sub-octave blend.
- **Method**: `classic`; moving parameters: `classic.oct2`: 0 -> 1; `classic.oct4`: 0 -> 0.8; post: `limit=400`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
