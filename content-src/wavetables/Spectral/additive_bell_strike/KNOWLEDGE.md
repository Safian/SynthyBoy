# Bell Strike

- **Pack path**: `Spectral/additive_bell_strike` (64 frames)
- **Scan**: Additive bell partials (a hum, a prime, a tierce, a nominal cluster) whose high members fade as the frames go on.
- **Method**: legacy(`additive_bell_strike`); moving parameters: fixed or legacy-internal scan progression; post: `limit=400`, `level=rms`.
- **Practical note**: Hand-written legacy generator; kept bit-identical to the original factory table.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
