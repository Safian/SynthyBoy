# Saw Stack Spread

- **Pack path**: `Analog/saw_stack_spread` (256 frames)
- **Scan**: Seven saws whose phases fan out from together to +-0.45 cycle: a single saw thins into a staircase and a comb, the supersaw look frozen in one cycle.
- **Method**: `classic`; moving parameters: `classic.stack_spread`: 0.0 -> 0.45; post: `limit=400`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
