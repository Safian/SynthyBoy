# Pulse Width Narrow

- **Pack path**: `Analog/pulse_width_narrow` (256 frames)
- **Scan**: A pulse narrowing from a 50 % square to a thin 3 % pulse.
- **Method**: `pulse`; moving parameters: `pulse.width`: 0.5 -> 0.03 (curve p=0.7); post: `limit=360`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
