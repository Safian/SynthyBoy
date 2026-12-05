# Triangle To Saw

- **Pack path**: `Analog/triangle_to_saw` (256 frames)
- **Scan**: A cross fade, level matched, from a pure triangle (frame 0) to a saw (frame 63): the odd-only soft tone grows the even partials.
- **Method**: `mix` -> `classic` -> `classic`; moving parameters: `mix.g1`: 1 -> 0; `mix.g2`: 0 -> 1; post: `limit=400`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
