# Sine Shape Walk

- **Pack path**: `Analog/sine_shape_walk` (256 frames)
- **Scan**: Sine, triangle, saw and square in turn, cross faded smoothly.
- **Method**: `classic`; moving parameters: `classic.sine`: keys(3 pts, smooth); `classic.tri`: keys(4 pts, smooth); `classic.saw`: keys(4 pts, smooth); `classic.square`: keys(3 pts, smooth); post: `limit=360`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
