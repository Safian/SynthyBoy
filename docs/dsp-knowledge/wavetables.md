# Wavetable frames

Measured on factory tables of the reference with 2 to 36 frames; code: `core/src/wavetable_file.cpp`, `core/engine/osc/wt_osc.h`.

- **The digit after the frame size** in the `clm ` chunk of a WAV (`<!>2048 21000000`): 0 = the frames step, any other = they are crossfaded. Published readings call 1 a crossfade and 2 to 4 spectral morphs (sources.md, "clm chunk"); the reference plays all of them as the same linear mix of the samples ([m-1274](../measurements/README.md#m-1274)).
- **Crossfaded table:** 256 places. Frame q stands on place `1 + round (q 255 / (F - 1))`; place e between the frames on a and b has the share `(e - a + 1) / (b - a + 1)` of the later frame, so the first place after a frame moves two steps. The file reader expands the table once (`crossfadeWavetableFrames`), the player only steps through 256 frames.
- **Stepped table of F frames:** WT POS p (1 to 256) plays frame `ceil ((p - 1) F / 255) - 1`: a position exactly on a boundary still plays the frame before it.
- A table saved by the editor carries the digit 0.
- **Level:** a table that the player loads from a file (pack of the user folder) is scaled as a whole, so that the loudest sample over all frames is 1 (`scaleWavetableToPeak`; the source does so with files only). A table inside a preset or a content pack keeps its own level. The frames keep their levels among each other.
