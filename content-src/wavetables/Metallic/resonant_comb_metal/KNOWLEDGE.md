# Resonant Comb Metal

- **Pack path**: `Metallic/resonant_comb_metal` (256 frames)
- **Scan**: A falling saw spectrum through a resonant (feedback) comb, delay 0.03 to 0.4 of the cycle, feedback 0.9, phases scattered: sharp ringing peaks that drift like a flanged cymbal.
- **Method**: `spec` -> `additive`; moving parameters: `spec.rcomb_d`: 0.03 -> 0.4; post: `limit=300`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
