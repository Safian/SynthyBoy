# DSP knowledge (SynthyBoy engine)

Read the topic that covers your DSP, real-time, memory or display change.

## How the pages are written

- Cite the [measurement record](../measurements/README.md), repository test or opened reference that supports each claim.
- Use published literature and standards for external DSP evidence. List the source in [references](sources.md) with the relevant chapter or section.
- Record each measurement in the [CSV](../measurements/measurements.csv), with device, condition, method and evidence. Cite the row in topic pages. Use the [measurement protocol](measurement.md) for device comparisons.
- State the current contract and its evidence. Keep untested hypotheses in internal work notes and update the affected topic with behavior changes.

## Topics

| File | Area |
|---|---|
| [measurement.md](measurement.md) | How to measure on the devices (A/B/A, drift, spread) and on the Mac; what a number is worth |
| [platform-key61.md](platform-key61.md) | MPC Key 61 / XL CPU, memory, cores, what is fast and slow on the Cortex-A17 |
| [arm-denormals.md](arm-denormals.md) | ARM32 (`FPSCR.FZ`) and AArch64 (`FPCR.FZ`) denormal protection in the MPC shell and verification status |
| [vector-paths.md](vector-paths.md) | Every NEON path of the engine: its scalar reference, the bit-identity test, status; the compiled-code check for fused multiply-add and estimates |
| [mpc-display.md](mpc-display.md) | The MPC host's display pipeline (DRM planes, commits), page-loading latency, metadata debounce, and our overlay |
| [native-text-entry.md](native-text-entry.md) | Native text keyboard design, factory text keyboard, XL numeric input and verified host string-setter gate |
| [skin-host-behaviour.md](skin-host-behaviour.md) | How the host treats our skin: list selection and closing, a skin change that froze the host, tab backgrounds, importFiles (measured on the Key 61) |
| [mpc-host-scripting.md](mpc-host-scripting.md) | The host's embedded Lua API (Q-Link Touch / Rotate / SetPosition), device scripts, control surface; fact sheet, not a release path |
| [spectral-start.md](spectral-start.md) | Note-on spikes of the Spectral oscillator and the start ledger |
| [spectral-frames.md](spectral-frames.md) | The regular frames of a Spectral voice: what a frame touches, why there is no prefetch |
| [antialiasing.md](antialiasing.md) | ADAA, oversampling, band limits: what each bought, measured |
| [noise.md](noise.md) | The noise source: the colours and their constants at any sample rate |
| [filters.md](filters.md) | Diode / ladder filters: solvers, cost, accuracy |
| [fx-modulation.md](fx-modulation.md) | Useful continuous FX modulation destinations and stable stored route numbers |
| [fx-budget.md](fx-budget.md) | The FX cost budget of a tier: per-instance costs on the Key 61, the budget number, the admission rule |
| [voice-control.md](voice-control.md) | Voice sequence/random/scaling execution and target-mask scope |
| [preset-swap.md](preset-swap.md) | The preset change: staged values, the 8 ms ramp, the swap and what it restores |
| [testing.md](testing.md) | Test recipes that catch real defects; bit-identity; checksums |
| [sources.md](sources.md) | The opened literature, with what each source is used for |
