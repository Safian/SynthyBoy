# Comb Spectrum Slide

- **Pack path**: `Spectral/comb_spectrum_slide` (256 frames)
- **Scan**: A comb of period 6 harmonics, depth 90 %, slides across the spectrum of a gently falling series by one full period: the notches walk through the partials.
- **Method**: `additive`; moving parameters: `additive.comb_offset`: 0 -> 6; post: `limit=400`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
