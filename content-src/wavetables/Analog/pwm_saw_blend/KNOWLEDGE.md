# PWM Saw Blend

- **Pack path**: `Analog/pwm_saw_blend` (64 frames)
- **Scan**: A pulse whose width sweeps 50 % to 4 % while a saw fades in under it: the width modulated saw of string machines.
- **Method**: legacy(`pwm_saw_blend`); moving parameters: fixed or legacy-internal scan progression; post: `limit=400`, `level=rms`.
- **Practical note**: Hand-written legacy generator; kept bit-identical to the original factory table.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
