# Crackle Pulses

- **Pack path**: `Noise/crackle_pulses` (256 frames)
- **Scan**: Three clicks per cycle growing to 64 clicks (seeded positions, signs and a short decay tail): a few ticks become a crackling, then a dense rattle.
- **Method**: `clicks`; moving parameters: `clicks.count`: 3 -> 64 (curve p=1.2); post: `limit=320`, `level=rms`.
- **Practical note**: Transient or noise-spectrum table; RMS normalization keeps frame levels even across the scan.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
