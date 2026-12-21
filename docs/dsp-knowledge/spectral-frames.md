# Spectral regular frames

After [note start](spectral-start.md), each voice renders one frame per 512-sample hop.

## Facts

- Pitch shifts move an entire peak region by the rounded displacement of its measured partial. The [placement kernel](../../core/spectral/include/synthyboy/spectral/kernels.h) uses the instantaneous frequency within half a bin of the detected peak and otherwise falls back to its bin centre. This keeps high transpositions aligned with the scaled synthesis phase and prevents a hop-rate sideband from dominating an off-bin sinusoid.

- Per channel, [shapeFrame](../../core/spectral/src/spectral.cpp) reads the two adjacent magnitude arrays and the nearest frequency and phase arrays (4 × 1025 floats, about 16 KiB). Overlap-add writes 2048 floats (8 KiB), and phase updates write 1025 floats (about 4 KiB). A scan traverses megabytes of [analysis data](../../core/spectral/include/synthyboy/spectral/spectral.h).
- **Prefetch:** the voice uses demand loads. An explicit next-frame prefetch did not help [on the devices](../measurements/README.md#m-147) or [on Mac](../measurements/README.md#m-115).
