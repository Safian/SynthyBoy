# Bode Hilbert FIR and Equalizer Nyquist precision

## Facts (offline host measurements, 2026-12-02)

- **Bode Hilbert transformer (`core/fx-extra-b/bode.h`, `bode.cpp`):** Uses a 129-tap odd anti-symmetric FIR (`kHilbertTaps = 129`, fixed `kHilbertLatency = 64` samples verified by `test_own_fx.cpp` and `synthyboy_test_own_alias_dist_latency`). Switching `initHilbertFilter()` from Blackman ([m-059](../measurements/README.md#m-059)) to Kaiser (`beta = 4.5`, [m-060](../measurements/README.md#m-060)) narrows the sub-800 Hz transition band with zero extra runtime cost and no latency change, pulling -45 dBc+ opposite-sideband rejection down from ~800 Hz to 600 Hz while maintaining > 50 dBc image suppression above 600 Hz (`test: bode_hilbert_low_frequency_response`). Below ~500 Hz the finite 129-tap impulse length still produces roll-off and sideband leakage ([m-060](../measurements/README.md#m-060)).
- **Equalizer Nyquist behaviour (`core/engine-own/fx/fx_eq.h`):**
  - `designSvf` caches `R = 1 / Q` and `invDen` per control period via `svfKey` (not per sample). `law = 0` (SVF) stays linear and clean right up to `0.499 * sr` ([m-061](../measurements/README.md#m-061)).
  - `law = 1` (RBJ float32 DF2T biquad) stays clean up to `0.46 * sr` ([m-061](../measurements/README.md#m-061)) and shows no harmonic aliasing anywhere up to `0.499 * sr`; however, pushing `fc` into `0.499 * sr` narrows `(1 - a1 + a2)` so float32 DF2T state rounding noise concentrates around `fc` ([m-062](../measurements/README.md#m-062)). Both laws remain finite under alternating block jumps and smooth sweeps across Nyquist (`test: fx_t012_eq_nyquist_behavior`).

## Decisions

- Keep `kHilbertTaps = 129` (`kHilbertLatency = 64`) in Bode with Kaiser `beta = 4.5` rather than increasing FIR order or switching to IIR all-pass phase networks, which would break the 64-sample latency contract or add phase-dispersion/per-sample CPU on Key 61; document the remaining sub-500 Hz 129-tap roll-off in [m-060](../measurements/README.md#m-060).
- Keep `fx_eq.h` unchanged (`float32` SVF default `law = 0`, `float32` DF2T `law = 1`) rather than promoting `law = 1` state to scalar `double`, avoiding extra VFPv4 CPU cost on Key 61 and preserving EQ bit-identity; the high-band DF2T noise at `0.499 * sr` stays narrowband at `fc` (non-harmonic) and `law = 0` is clean throughout ([m-061](../measurements/README.md#m-061), [m-062](../measurements/README.md#m-062)).
