# Colour Tilt Sweep

- **Pack path**: `Noise/colour_tilt_sweep` (256 frames)
- **Scan**: One frozen noise spectrum whose tilt moves from -1 (blue, hissy) through white and pink to 2.2 (brown, rumbling): the colour of noise as a scan.
- **Method**: `noise`; moving parameters: `noise.tilt`: -1.0 -> 2.2; post: `limit=320`, `level=rms`.
- **Practical note**: Transient or noise-spectrum table; RMS normalization keeps frame levels even across the scan.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
