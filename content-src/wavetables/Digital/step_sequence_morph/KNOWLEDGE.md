# Step Sequence Morph

- **Pack path**: `Digital/step_sequence_morph` (256 frames)
- **Scan**: Eight levels per cycle read like a step sequencer pattern that morphs through five random patterns (slewed corners): wave sequencing staircases.
- **Method**: `stepseq`; moving parameters: `stepseq.pos`: 0 -> 4; post: `limit=400`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
