# PWM Dual Phase

- **Pack path**: `Analog/pwm_dual_phase` (64 frames)
- **Scan**: Two opposite saws, the second a variable distance behind: the distance breathes 8 % to 50 % to 8 %, pulse to thin comb.
- **Method**: legacy(`pwm_dual_phase`); moving parameters: fixed or legacy-internal scan progression; post: `limit=400`, `level=rms`.
- **Practical note**: Hand-written legacy generator; kept bit-identical to the original factory table.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
