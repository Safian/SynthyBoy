# Gauss Formant Sweep

- **Pack path**: `Digital/gauss_formant_sweep` (256 frames)
- **Scan**: A gaussian windowed cosine burst once per cycle (a digital formant), its centre frequency swept 1.5 to 26 harmonics: a hard, nasal, vowel-less formant sweep.
- **Method**: `gaussformant`; moving parameters: `gaussformant.m`: 1.5 -> 26; post: `limit=300`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
