# PWM Triple Stack

- **Pack path**: `Analog/pwm_triple_stack` (64 frames)
- **Scan**: Three pulse waves stacked, their widths walking apart from 50 % towards 6 % and 94 %: a PWM unison in one table.
- **Method**: legacy(`pwm_triple_stack`); moving parameters: fixed or legacy-internal scan progression; post: `limit=400`, `level=rms`.
- **Practical note**: Hand-written legacy generator; kept bit-identical to the original factory table.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
