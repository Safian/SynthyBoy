# Spectral regular frames

The frames a Spectral voice makes after its start, one per hop of 512 samples (the start: [spectral-start.md](spectral-start.md)).

## Facts

- **What a frame touches:** per channel, `shapeFrame` reads four arrays of 1025 floats of the analysis (the magnitudes of the two frames around the play head, the
  frequencies and the phases of the nearest one: 16 KB), the overlap add writes the whole ring of the voice (2048 floats, 8 KB) and the phase update the synthesis phases
  (1025 floats, 4 KB). The analysis of a sample is megabytes that a scanning voice walks through once. `source: core/spectral/src/spectral.cpp shapeFrame,
  renderChannelFast; core/spectral/include/synthyboy/spectral/spectral.h Analysis, SpectralVoice::Channel`
- **Prefetch one call ahead:** a voice knows at the end of a `process` call whether the next call of the same length ends the hop
  (`kHop - outPos_ < numFrames`), and its play head is already where that frame will read it. `SpectralVoice::prefetchNextFrame` then hints the memory above to the
  processor (`__builtin_prefetch`, one hint per 64 bytes, into the second level cache, the ring and the phases for writing). Not for the frames of a note start (their
  analysis frame was read by `noteOn`) and not while the ring drains. A hint has no effect on the output: the voice with it and without it (`setPrefetch (false)`) give
  the same bits. `test: core/spectral/tests/test_spectral.cpp spectral_the_prefetch_of_the_next_frame_does_not_change_the_output` (160 renders: mono and stereo, 8 block
  lengths from 1 to 1000, scan / loop / ping pong / one shot into the drain / moving manual position, with and without Smear: 0 differ).
- **Host time: no difference** ([m-115](../measurements/README.md#m-115)): the Mac's caches hold the whole test and its prefetchers follow the arrays on their own.
- **Device time: no gain** ([m-147](../measurements/README.md#m-147)): with the prefetch the Key 61 median is 1.6 % HIGHER (ranges separated), on the XL it is the same (0.8 %, overlapping), the p99 is the same on both. The gap between a frame in the engine and the same frame alone (228 against 155 us per frame on the A17) is not closed by the hint. The cache level of the hint (second level) was chosen by reasoning.

## Open

- Device A/B/A of the prefetch: a Spectral preset with scanning voices, `SpectralVoice::setPrefetch (false)` against the default. If it shows no gain
  on either device, the prefetch and its switch go.
