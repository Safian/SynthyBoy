# Pulse Stack Spread

- **Pack path**: `Analog/pulse_stack_spread` (256 frames)
- **Scan**: Three stacked pulses whose widths spread apart from one 40 % pulse to a wide fan.
- **Method**: `pulse`; moving parameters: `pulse.width_spread`: 0 -> 0.35; post: `limit=360`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
