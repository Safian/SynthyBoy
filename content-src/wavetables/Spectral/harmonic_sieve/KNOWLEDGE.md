# Harmonic Sieve

- **Pack path**: `Spectral/harmonic_sieve` (32 frames)
- **Scan**: A saw with only every n-th harmonic kept, n = 1 to 16, two frames each: octaves, fifths, ghost chords.
- **Method**: legacy(`harmonic_sieve`); moving parameters: fixed or legacy-internal scan progression; post: `limit=400`, `level=rms`.
- **Practical note**: Hand-written legacy generator; kept bit-identical to the original factory table.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
