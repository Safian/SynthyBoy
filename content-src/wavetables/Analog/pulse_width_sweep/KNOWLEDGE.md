# Pulse Width Sweep

- **Pack path**: `Analog/pulse_width_sweep` (256 frames)
- **Scan**: A plain pulse whose width narrows from 50 % (square) to 5 % (thin reedy pulse).
- **Method**: `pulse`; moving parameters: `pulse.width`: 0.5 -> 0.05; post: `limit=400`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
