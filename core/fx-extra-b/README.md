# Bode and Convolve

Real-time frequency shifting and partitioned impulse-response processing.

## Modules

### 1. Bode Frequency Shifter (`synthyboy::fx::Bode`)
Hilbert-transform-based single-sideband frequency shifter with delay feedback loop and stereo sideband dispersion.
- **Controls:**
  - `monoInput`: Route mono input to the module.
  - `shift`: Pitch shift percentage (-1.0 to +1.0).
  - `range`: Shift range in Hertz (0.0 to 5000.0 Hz).
  - `dir`: Shift direction (-1.0 to +1.0). At center and full width the native path separates sidebands (left upper, right lower).
  - `width`: Stereo sideband spread (0.0 to 1.0).
  - `delay`: Delay time in seconds (0.0 to 2.0 s).
  - `bpm`: Delay tempo sync flag.
  - `tempoBpm`: Host tempo in BPM.
  - `delayBeats`: Delay duration in whole beats (e.g. 0.25 = 1/16th note).
  - `feedback`: Delay feedback into shifter (-0.95 to +0.95).
  - `balance`: Delay input mix between down- and up-shifted signals (-1.0 to +1.0).
  - `blur`: Modulation for chorus and wow/flutter effects (0.0 to 1.0).
  - `mix`: Wet/dry mix (0.0 to 1.0).
  - `level`: Output trim in decibels.
  - `retrig()`: Restart carrier oscillator phase.
- **DSP Architecture:**
  - Native mode uses a 129-tap Kaiser-windowed Hilbert FIR with 64 samples of latency and a matching dry delay. See [FIR response](../../docs/dsp-knowledge/fx-modulation.md#bode-hilbert-fir-and-equalizer-nyquist-precision).
  - Imported classic mode uses the [all-pass pair](bode_classic.h), rate-scaled dry delay and `outMix` (−1 lower to +1 upper).
  - Denormal protection and feedback clamping at ±8 in [bode.cpp](bode.cpp).

### 2. Convolve Convolution Reverb (`synthyboy::fx::Convolve`)
Zero-latency non-uniform partitioned FFT convolution reverb and impulse response processor.
- **Controls:**
  - `loadIr(data, frames, channels, irRate)`: Non-real-time impulse response loader supporting mono or stereo float buffers.
  - `size`: Time stretch / contract factor (0.25 to 4.0, classic law 0.1 to 10.0).
  - `tone`: 1-pole spectral tilt EQ (-1.0 to +1.0).
  - `minimumPhase` ($\phi$ MIN): Both laws use the entire shaped impulse. Classic responses and modern responses over 65,536 frames receive at least double-length padding. Shorter modern responses use the next fitting power of two.
  - `preDelay`: Pre-delay time in seconds (0.0 to 2.0 s).
  - `bpm`: Pre-delay tempo sync flag.
  - `tempoBpm`: Host tempo in BPM.
  - `preDelayBeats`: Pre-delay duration in whole beats.
  - `attack`: Fade-in duration in seconds.
  - `decay`: Shortening / exponential decay duration in seconds.
  - `damp`: High-frequency acoustic damping over time (0.0 to 1.0).
  - `irGain`: Impulse gain in decibels (-40.0 to +24.0 dB).
  - `mix`: Wet/dry mix (0.0 to 1.0).
  - `level`: Output trim in decibels.
- **DSP Architecture:**
  - True zero latency (`latency() == 0`).
  - Direct 128-sample FIR head and three [FFT tail stages](conv_plan.h) with 128, 1024 and 8192 samples per partition. The head uses contiguous history for SIMD.
  - IR Length Cap: `kMaxIrFrames = 524288` (~10.9 seconds at 48 kHz).
  - Sinc windowed resampler for sample rate conversion (`irRate` to `sampleRate`).
  - Bitwise block-size independence across block sizes 1, 64, and 512.

### 3. Radix-2 FFT (`synthyboy::fx::Radix2FFT`)
Standalone in-place complex and real Cooley-Tukey Radix-2 FFT with pre-computed bit-reversal and twiddle tables. Completely zero allocations during audio processing.

## Integration
In `core/CMakeLists.txt`:
```cmake
add_subdirectory(fx-extra-b)
```
Links `synthyboy_fx_extra_b`.
