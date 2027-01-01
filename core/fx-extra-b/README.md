# Bode and Convolve

Real-time frequency shifting and partitioned impulse-response processing.

## Modules

### 1. Bode Frequency Shifter (`synthyboy::fx::Bode`)
Single-sideband frequency shifter: an all-pass pair ([bode_allpass.h](bode_allpass.h)), two bands, a feedback loop with delay and an all-pass blur. The latency is the 11 samples (at 48 kHz) of the pair; the dry part waits for it. What every parameter means and the measured laws: [bode.md](../../docs/dsp-knowledge/bode.md). `retrig()` restarts the carrier.

### 2. Convolve Convolution Reverb (`synthyboy::fx::Convolve`)
Zero-latency non-uniform partitioned FFT convolution reverb: a direct FIR head and [FFT tail stages](conv_plan.h). The parameters are documented in [convolve.h](convolve.h), the impulse shaping and the knob laws in [convolve.md](../../docs/dsp-knowledge/convolve.md).

### 3. Radix-2 FFT (`synthyboy::fx::Radix2FFT`)
Standalone in-place complex and real Cooley-Tukey Radix-2 FFT with pre-computed bit-reversal and twiddle tables. Completely zero allocations during audio processing.
