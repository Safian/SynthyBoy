# Spectral regular frames

The frames a Spectral voice makes after its start, one per hop of 512 samples (the start: [spectral-start.md](spectral-start.md)).

## Facts

- **What a frame touches:** per channel, `shapeFrame` reads four arrays of 1025 floats of the analysis (the magnitudes of the two frames around the play head, the
  frequencies and the phases of the nearest one: 16 KB), the overlap add writes the whole ring of the voice (2048 floats, 8 KB) and the phase update the synthesis phases
  (1025 floats, 4 KB). The analysis of a sample is megabytes that a scanning voice walks through once. `source: core/spectral/src/spectral.cpp shapeFrame,
  renderChannelFast; core/spectral/include/synthyboy/spectral/spectral.h Analysis, SpectralVoice::Channel`
- **Prefetch:** the voice uses demand loads. An explicit next-frame prefetch did not help [on the devices](../measurements/README.md#m-147) or [on Mac](../measurements/README.md#m-115).
