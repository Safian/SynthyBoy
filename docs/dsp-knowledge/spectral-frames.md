# Spectral regular frames

The frames a Spectral voice makes after its start, one per hop of 512 samples (the start: [spectral-start.md](spectral-start.md)).

## Facts

- **What a frame touches:** per channel, `shapeFrame` reads four arrays of 1025 floats of the analysis (the magnitudes of the two frames around the play head, the
  frequencies and the phases of the nearest one: 16 KB), the overlap add writes the whole ring of the voice (2048 floats, 8 KB) and the phase update the synthesis phases
  (1025 floats, 4 KB). The analysis of a sample is megabytes that a scanning voice walks through once. `source: core/spectral/src/spectral.cpp shapeFrame,
  renderChannelFast; core/spectral/include/synthyboy/spectral/spectral.h Analysis, SpectralVoice::Channel`
- **No prefetch of the next frame:** a hint to the processor for the memory above, one `process` call before the frame (`__builtin_prefetch` into the second level cache), won
  nothing on either device ([m-147](../measurements/README.md#m-147)): the Key 61 median was 1.6 % higher with it (ranges separated), on the XL the same (0.8 %,
  overlapping), the p99 the same on both; on the Mac the caches hold the whole test and its prefetchers follow the arrays on their own
  ([m-115](../measurements/README.md#m-115)). The gap between a frame in the engine and the same frame alone (228 against 155 us per frame on the A17) is not closed by a
  hint, so the voice has none.

- **The exact band read of imported plain tables uses no analysis:** `buildBandCycle` transforms the stored level 0 cycles of the two keys around the frame (two real transforms of 2048 points) and keeps no spectrum, so a plain imported table adds no spectrum memory and waits for no background build (the spectrum of `Wavetable::buildSpectrum ()` stays a spectral morph cost). Memory per voice and exact oscillator: the morph buffer, 32.8 KB ([m-465](../measurements/README.md#m-465)); see [antialiasing.md](antialiasing.md) "Imported plain tables: exact harmonic count".
